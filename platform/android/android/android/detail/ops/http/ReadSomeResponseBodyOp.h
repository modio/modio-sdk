/*
 *  Copyright (C) 2021 mod.io Pty Ltd. <https://mod.io>
 *
 *  This file is part of the mod.io SDK.
 *
 *  Distributed under the MIT License. (See accompanying file LICENSE or
 *   view online at <https://github.com/modio/modio-sdk/blob/main/LICENSE>)
 *
 */

#pragma once

#include "http/HttpRequestImplementation.h"
#include "android/HttpSharedState.h"
#include "android/detail/ops/http/SSLConnectionReadSomeOp.h"
#include "modio/core/ModioBuffer.h"
#include "modio/core/ModioErrorCode.h"
#include "modio/core/ModioLogger.h"
#include "modio/core/ModioServices.h"
#include "modio/detail/AsioWrapper.h"
#include "modio/detail/ModioStringHelpers.h"
#include "modio/detail/ModioProfiling.h"
#include <cstdlib>
#include <memory>
#include <vector>

namespace Modio
{
	namespace Detail
	{
#include <asio/yield.hpp>
		class ReadSomeResponseBodyOp
		{
			ModioAsio::coroutine CoroutineState {};
			std::shared_ptr<HttpRequestImplementation> Request {};
			std::weak_ptr<HttpSharedState> SharedState {};
			Modio::Detail::DynamicBuffer ResponseBuffer {};

		public:
			ReadSomeResponseBodyOp(std::shared_ptr<HttpRequestImplementation> Request,
								   Modio::Detail::DynamicBuffer ResponseBuffer,
								   std::weak_ptr<HttpSharedState> SharedState)
				: Request(Request),
				  SharedState(SharedState),
				  ResponseBuffer(ResponseBuffer)
			{}

			ReadSomeResponseBodyOp(ReadSomeResponseBodyOp&& Other)
				: CoroutineState(std::move(Other.CoroutineState)),
				  Request(std::move(Other.Request)),
				  SharedState(std::move(Other.SharedState)),
				  ResponseBuffer(std::move(Other.ResponseBuffer))
			{}

			template<typename CoroType>
			void operator()(CoroType& Self, Modio::ErrorCode ec = {}, std::size_t BytesLastRead = -1)
			{
				MODIO_PROFILE_SCOPE(ReadSomeResponseBody);
				std::shared_ptr<HttpSharedState> PinnedState = SharedState.lock();
				if (PinnedState == nullptr || PinnedState->IsClosing())
				{
					Self.complete(Modio::make_error_code(Modio::GenericError::OperationCanceled));
					return;
				}

				reenter(CoroutineState)
				{
					yield ModioAsio::post(Modio::Detail::Services::GetGlobalContext().get_executor(), std::move(Self));
					/*Modio::Detail::Logger().Log(Modio::LogLevel::Trace, Modio::LogCategory::Http,
												"Reading response body",
												Request->GetParameters().GetFormattedResourcePath());*/
					if (IsChunkedEncoding())
					{
						// Chunk framing can split across reads, so read until there is payload to return
						ResponseBuffer.Clear();
						Request->ResponseBodyReceivedLength = Request->ResponseDataBuffer.size();
						while (true)
						{
							if (Request->ResponseDataBuffer.size())
							{
								{
									Modio::ErrorCode ChunkError =
										HandleChunkedEncoding(Request->ResponseDataBuffer, ResponseBuffer);
									if (ChunkError)
									{
										// Final chunk is EndOfFile; payload decoded in this call is still delivered
										Self.complete(ChunkError);
										return;
									}
								}
								if (ResponseBuffer.size())
								{
									Self.complete({});
									return;
								}
							}

							yield SSLConnectionReadSomeAsync(Request, Request->ResponseDataBuffer, SharedState,
															 std::move(Self));
							if (ec)
							{
								Self.complete(ec);
								return;
							}
							Request->ResponseBodyReceivedLength += BytesLastRead;
						}
					}

					if (Request->ResponseDataBuffer.size())
					{
						Request->ResponseBodyReceivedLength = Request->ResponseDataBuffer.size();
						// Clear out the destination
						ResponseBuffer.Clear();
						// While we have any prebuffered response data from when we were looking for the response
						// headers, stuff that data into the response
						while (Modio::Optional<Buffer> PrebufferedResponseData =
								   Request->ResponseDataBuffer.TakeInternalBuffer())
						{
							ResponseBuffer.AppendBuffer(PrebufferedResponseData.take().value());
						}

						if (Request->ResponseBodyReceivedLength >= Request->GetContentLength().value_or(0))
						{
							Self.complete(Modio::make_error_code(Modio::GenericError::EndOfFile));
							return;
						}
						Self.complete({});
						return;
					}
					else
					{
						// Don't wait for content if none is expected
						if (Request->GetContentLength().value_or(0) == 0)
						{
							Self.complete(Modio::make_error_code(Modio::GenericError::EndOfFile));
							return;
						}

						yield SSLConnectionReadSomeAsync(Request, Request->ResponseDataBuffer, SharedState,
														 std::move(Self));

						if (ec)
						{
							Self.complete(ec);
							return;
						}
						else
						{
							Request->ResponseBodyReceivedLength += BytesLastRead;
							while (Modio::Optional<Buffer> PrebufferedResponseData =
									   Request->ResponseDataBuffer.TakeInternalBuffer())
							{
								ResponseBuffer.AppendBuffer(PrebufferedResponseData.take().value());
							}

							if (Request->ResponseBodyReceivedLength >= Request->GetContentLength().value_or(0))
							{
								Self.complete(Modio::make_error_code(Modio::GenericError::EndOfFile));
								return;
							}
							Self.complete({});
							return;
						}
					}
				}
			}

			bool IsChunkedEncoding()
			{
				Modio::Optional<std::string> TransferEncoding = Request->GetHeaderValue("Transfer-Encoding");
				if (!TransferEncoding.has_value())
				{
					return false;
				}

				return Modio::Detail::String::MatchesCaseInsensitive(TransferEncoding.value(), "chunked");
			}

			/// @brief Decodes buffered chunked data into ParsedData. Incomplete framing is left in InChunkedData.
			/// @return EndOfFile after the zero-length chunk, InvalidResponse for malformed framing, otherwise success.
			/// Success with nothing appended means the caller must read more data.
			Modio::ErrorCode HandleChunkedEncoding(Modio::Detail::DynamicBuffer InChunkedData,
												   Modio::Detail::DynamicBuffer ParsedData)
			{
				// Do we have any unfiltered data left?
				while (InChunkedData.size())
				{
					// The CRLF after chunk data can arrive in a later read, so track how much is still owed
					if (Request->ChunkTrailerBytesRemaining > 0)
					{
						std::size_t NumBytesToSkip =
							std::min(InChunkedData.size(), Request->ChunkTrailerBytesRemaining);
						InChunkedData.consume(NumBytesToSkip);
						Request->ChunkTrailerBytesRemaining -= NumBytesToSkip;
						continue;
					}

					// If we were at a chunk boundary earlier
					if (Request->CurrentChunkSizeRemaining == 0)
					{
						// Search the first 1kb approx of our response
						Modio::Detail::Buffer SearchBuffer(std::min<std::size_t>(1000, InChunkedData.size()));
						Modio::Detail::BufferCopy(SearchBuffer, InChunkedData);
						// Hex size, optional chunk extensions, CRLF
						std::regex ChunkSizePattern("^([a-fA-F0-9]+)(;[^\r\n]*)?\r\n");
						std::cmatch ChunkSizeMatches;
						// if the buffer begins with a chunk header
						if (std::regex_search((const char*) SearchBuffer.begin(), (const char*) SearchBuffer.end(),
											  ChunkSizeMatches, ChunkSizePattern))
						{
							// extract the chunk size from the header
							std::string MatchString = ChunkSizeMatches[1].str();
							std::size_t ChunkSize = strtoull(MatchString.c_str(), nullptr, 16);
							// Advance/consume/skip past the chunk header so we're only copying actual response data
							std::size_t ChunkHeaderLength = ChunkSizeMatches[0].second - ChunkSizeMatches[0].first;
							InChunkedData.consume(ChunkHeaderLength);
							if (ChunkSize == 0)
							{
								// Final chunk. Trailers are only skipped if already buffered
								std::regex TrailerPattern("^([^\r\n]+\r\n)*\r\n");
								Modio::Detail::Buffer TrailerBuffer(std::min<std::size_t>(1000, InChunkedData.size()));
								Modio::Detail::BufferCopy(TrailerBuffer, InChunkedData);
								std::cmatch TrailerMatches;
								if (std::regex_search((const char*) TrailerBuffer.begin(),
													  (const char*) TrailerBuffer.end(), TrailerMatches,
													  TrailerPattern))
								{
									InChunkedData.consume(TrailerMatches[0].second - TrailerMatches[0].first);
								}
								return Modio::make_error_code(Modio::GenericError::EndOfFile);
							}
							Request->CurrentChunkSizeRemaining = ChunkSize;
						}
						else if (InChunkedData.size() >= 1000)
						{
							// The whole search window holds no header, so more data won't help
							return Modio::make_error_code(Modio::HttpError::InvalidResponse);
						}
						else
						{
							// Incomplete header, the caller must read more
							return {};
						}
					}
					// Either we have just calculated CurrentChunkSizeRemaining, or we already had some data remaining
					// in the current chunk. Copy as much as we can, either up to the chunk boundary or the maximum
					// available data, whichever is lower
					std::size_t NumBytesToCopy = std::min(InChunkedData.size(), Request->CurrentChunkSizeRemaining);
					Modio::Detail::Buffer AvailableData(NumBytesToCopy);
					Modio::Detail::BufferCopy(AvailableData, InChunkedData);
					ParsedData.AppendBuffer(std::move(AvailableData));
					InChunkedData.consume(NumBytesToCopy);
					Request->CurrentChunkSizeRemaining -= NumBytesToCopy;
					if (Request->CurrentChunkSizeRemaining == 0)
					{
						// The CRLF after the data may not have arrived yet
						Request->ChunkTrailerBytesRemaining = 2;
					}
				}
				return {};
			}
		};
#include <asio/unyield.hpp>
	} // namespace Detail
} // namespace Modio
