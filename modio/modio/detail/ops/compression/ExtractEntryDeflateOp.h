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

#include "modio/core/ModioBuffer.h"
#include "modio/core/ModioCoreTypes.h"
#include "modio/core/ModioStdTypes.h"
#include "modio/detail/AsioWrapper.h"
#include "modio/detail/HedleyWrapper.h"
#include "modio/detail/ModioObjectTrack.h"
#include "modio/detail/ModioProfiling.h"
#include "modio/detail/compression/zip/ArchiveFileImplementation.h"
#include "modio/detail/compression/zlib/inflate_stream.hpp"
#include "modio/detail/compression/zlib/zlib.hpp"
#include "modio/file/ModioFile.h"

#include <asio/yield.hpp>

MODIO_DIAGNOSTIC_PUSH
MODIO_ALLOW_DEPRECATED_SYMBOLS

namespace Modio
{
	namespace Detail
	{
		class ExtractEntryDeflateOp : public Modio::Detail::BaseOperation<ExtractEntryDeflateOp>
		{
			ExtractEntryDeflateOp& operator=(ExtractEntryDeflateOp&& Other) = delete;
			struct ExtractEntryImpl
			{
				Modio::Detail::File ArchiveFile;
				std::shared_ptr<ArchiveFileImplementation> ArchiveFileImpl {};
				ArchiveFileImplementation::ArchiveEntry EntryToExtract {};
				Modio::filesystem::path RootDirectoryToExtractTo {};
				Modio::Detail::DynamicBuffer FileData {};
				std::uintmax_t BytesProcessed {};
				std::uintmax_t BytesExtracted {};
				Modio::Detail::File DestinationFile;
				Modio::Optional<std::weak_ptr<Modio::ModProgressInfo>> ProgressInfo {};

				Modio::Detail::Zlib::inflate_stream ZStream {};
				Modio::Detail::Zlib::z_params ZState {};
				Modio::ErrorCode DeflateStatus {};
				Modio::Optional<Modio::Detail::Buffer> DecompressedData {};
			};

			Modio::StableStorage<ExtractEntryImpl> Impl {};
			ModioAsio::coroutine CoroutineState {};

		public:
			ExtractEntryDeflateOp(std::shared_ptr<ArchiveFileImplementation> ArchiveFileImpl,
								  ArchiveFileImplementation::ArchiveEntry EntryToExtract,
								  Modio::filesystem::path RootDirectoryToExtractTo,
								  Modio::Optional<std::weak_ptr<Modio::ModProgressInfo>> ProgressInfo)
			{
				Impl = std::make_shared<ExtractEntryImpl>(ExtractEntryImpl {
					Modio::Detail::File(ArchiveFileImpl->FilePath, Modio::Detail::FileMode::ReadOnly, false),
					ArchiveFileImpl, EntryToExtract, RootDirectoryToExtractTo, Modio::Detail::DynamicBuffer {}, 0u, 0u,
					Modio::Detail::File(RootDirectoryToExtractTo / EntryToExtract.FilePath,
										Modio::Detail::FileMode::ReadWrite, true),
					ProgressInfo,
					{},
					{},
					{},
					{}});
			}

			ExtractEntryDeflateOp(ExtractEntryDeflateOp&& Other)
				: Impl(std::move(Other.Impl)),
				  CoroutineState(std::move(Other.CoroutineState)) {}

			template<typename CoroType>
			void operator()(CoroType& Self, Modio::ErrorCode ec = {})
			{
				MODIO_PROFILE_SCOPE(ExtractEntryDeflate);

				reenter(CoroutineState)
				{
					Modio::Detail::Logger().Log(Modio::LogLevel::Detailed, Modio::LogCategory::Compression,
												"Extracting file {}",
												Modio::ToModioString(Impl->EntryToExtract.FilePath.u8string()));

					if (Impl->EntryToExtract.UncompressedSize == 0)
					{
						Modio::Detail::Logger().Log(Modio::LogLevel::Trace, Modio::LogCategory::Compression,
													"Zero length file in archive extracted successfully");

						// Close File Handle
						Impl.reset();
						Self.complete({});
						return;
					}

					// Set the initial position for reading
					Impl->ArchiveFile.Seek(Modio::FileOffset(Impl->EntryToExtract.FileOffset));

					while (Impl->BytesProcessed < Impl->EntryToExtract.CompressedSize)
					{
						// Don't try to read beyond the end of the compressed file, so make sure to read the minimum of
						// our read chunk size or the remaining bytes for the file entry

						yield Impl->ArchiveFile.ReadAsync(
							std::min<std::uintmax_t>(Impl->EntryToExtract.CompressedSize - Impl->BytesProcessed,
													 MODIO_BLOCK_WRITE_SIZE),
							Impl->FileData, std::move(Self));

						if (ec && ec != Modio::GenericError::EndOfFile)
						{
							Self.complete(ec);
							return;
						}

						// If the ec is "EndOfFile", the line below should reset its state in case it is used later on.
						ec = {};

						Impl->BytesProcessed += Impl->FileData.size();

						// Checking for size here means we can assume there will be an internal buffer to take from
						// filedata
						if (Impl->FileData.size() == 0)
						{
							Self.complete(Modio::make_error_code(Modio::FilesystemError::ReadError));
							return;
						}

						{
							auto FileDataBuffers = Impl->FileData.data();
							Impl->ZState.next_in = FileDataBuffers.begin()->data();
							Impl->ZState.avail_in = FileDataBuffers.begin()->size();
						}

						while (!Impl->DeflateStatus && Impl->ZState.avail_in > 0)
						{
							Impl->DecompressedData = Modio::Detail::Buffer(MODIO_BLOCK_WRITE_SIZE, 1024 * 4);
							Impl->ZState.next_out = Impl->DecompressedData->Data();
							Impl->ZState.avail_out = Impl->DecompressedData->GetSize();
							Impl->ZState.total_out = 0;

							Impl->ZStream.write(Impl->ZState, Modio::Detail::Zlib::Flush::none, Impl->DeflateStatus);
							if (!Impl->DeflateStatus || Impl->DeflateStatus == Modio::ZlibError::EndOfStream)
							{
								Impl->BytesExtracted += Impl->ZState.total_out;
								if (Impl->BytesExtracted > Impl->EntryToExtract.UncompressedSize)
								{
									Modio::Detail::Logger().Log(
										Modio::LogLevel::Error, Modio::LogCategory::Compression,
										"Error extracting file entry {} in Deflate. Attempting to write more bytes to "
										"disk than the uncompressed file header allows. Extracted file should be {} "
										"bytes in size",
										Impl->EntryToExtract.FilePath.string(), Impl->EntryToExtract.UncompressedSize);
									Self.complete(Modio::make_error_code(Modio::FilesystemError::WriteError));
									return;
								}

								// Copy the required range out of the pre-allocated buffer
								yield Impl->DestinationFile.WriteAsync(
									Impl->DecompressedData->CopyRange(0, Impl->ZState.total_out), std::move(Self));

								// Update progress on how much data we have written to disc
								if (Impl->ProgressInfo.has_value())
								{
									if (!Impl->ProgressInfo->expired())
									{
										auto Info = Impl->ProgressInfo->lock();
										IncrementCurrentProgress(*Info.get(), Modio::FileSize(Impl->ZState.total_out));
									}
									else
									{
										Self.complete(Modio::make_error_code(
											Modio::ModManagementError::InstallOrUpdateCancelled));
										return;
									}
								}
							}
							else
							{
								Modio::Detail::Logger().Log(Modio::LogLevel::Error, Modio::LogCategory::Compression,
															"Error extracting entry in Deflate: {}",
															Impl->DeflateStatus.message());
								Self.complete(Impl->DeflateStatus);
								return;
							}
						}
						// take the first chunk out of the dynamic buffer so that we effectively consume those bytes
						Modio::Optional<Modio::Detail::Buffer> Unused = Impl->FileData.TakeInternalBuffer();

						if (ec && ec != Modio::ZlibError::EndOfStream)
						{
							Self.complete(ec);
							return;
						}
					}
					Impl.reset();
					Self.complete(ec);
				}
			}
		};

	} // namespace Detail
} // namespace Modio

#include <asio/unyield.hpp>

MODIO_DIAGNOSTIC_POP
