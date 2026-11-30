/*
 *  Copyright (C) 2026 mod.io Pty Ltd. <https://mod.io>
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
#include "modio/core/ModioFilterParams.h"
#include "modio/detail/serialization/ModioGuideInfoSerialization.h"
#include "modio/detail/serialization/ModioGuideInfoListSerialization.h"
#include "modio/detail/ModioProfiling.h"
#include "modio/detail/ops/http/PerformRequestAndGetResponseOp.h"

#include <asio/yield.hpp>

namespace Modio
{
	namespace Detail
	{
		/// @brief Asynchronous operation that contacts the mod.io REST API and marshals the filtered results into
		/// public-facing data types
		class ListAllGuidesOp
		{
			Modio::Detail::DynamicBuffer ResponseBodyBuffer {};
			Modio::FilterParams Filter {};
			Modio::GameID GameID {};

			ModioAsio::coroutine CoroutineState {};

		public:
			ListAllGuidesOp(Modio::GameID GameID, FilterParams InFilter) : Filter(std::move(InFilter)), GameID(GameID) {}

			template<typename CoroType>
			void operator()(CoroType& Self, Modio::ErrorCode ec = {})
			{
				MODIO_PROFILE_SCOPE(ListAllMods);
				reenter(CoroutineState)
				{

						yield Modio::Detail::PerformRequestAndGetResponseAsync(
							ResponseBodyBuffer,
								Modio::Detail::GetGuidesRequest.SetGameID(GameID)
								.AppendQueryParameterMap(Filter.ToQueryParameters()),
							Modio::Detail::CachedResponse::Allow, std::move(Self));
					
					if (ec)
					{
						// Marshal all raw HTTP errors into generic RequestError
						// if (Modio::ErrorCodeMatches(ec, Modio::ErrorConditionTypes::RawHttpError)
						//{
						//	Self.complete(Modio::make_error_code(Modio::HttpError::InvalidResponse), {});
						//	return;
						//}
						Self.complete(ec, {});
						return;
					}

					{
						// Got the response OK, try to marshal to the expected type
						Modio::Optional<Modio::GuideInfoList> List =
							TryMarshalResponse<Modio::GuideInfoList>(ResponseBodyBuffer);
						// Marshalled OK
						if (List.has_value())
						{
							Self.complete(ec, std::move(List));
						}
						else
						{
							// Marshalling failed
							Self.complete(Modio::make_error_code(Modio::HttpError::InvalidResponse), {});
						}
						return;
					}
				}
			}
		};

		template<typename WrappedCallback>
		auto ListAllGuidesAsync(FilterParams Filter, WrappedCallback&& Callback)
		{
			return ModioAsio::async_compose<WrappedCallback, void(Modio::ErrorCode, Modio::Optional<Modio::GuideInfoList>)>(
				Modio::Detail::ListAllGuidesOp(Modio::Detail::SDKSessionData::CurrentGameID(), Filter), Callback,
				Modio::Detail::Services::GetGlobalContext().get_executor());
		}

	} // namespace Detail
} // namespace Modio
#include <asio/unyield.hpp>
