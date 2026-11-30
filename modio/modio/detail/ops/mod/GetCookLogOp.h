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
#include "modio/core/ModioLogger.h"
#include "modio/core/entities/ModioCookLog.h"
#include "modio/detail/ModioConstants.h"
#include "modio/detail/ModioProfiling.h"
#include "modio/detail/ModioSDKSessionData.h"
#include "modio/detail/ops/http/PerformRequestAndGetResponseOp.h"

#include <asio/yield.hpp>

namespace Modio
{
	namespace Detail
	{
     inline Modio::Optional<std::string> GetPlatformQueryValue(Modio::ModfilePlatform Platform)
		{
			switch (Platform)
			{
				case (Modio::ModfilePlatform::Windows):
					return std::string(Modio::Detail::Constants::PlatformNames::Windows);
				case (Modio::ModfilePlatform::Mac):
					return std::string(Modio::Detail::Constants::PlatformNames::Mac);
				case (Modio::ModfilePlatform::Linux):
					return std::string(Modio::Detail::Constants::PlatformNames::Linux);
				case (Modio::ModfilePlatform::Android):
					return std::string(Modio::Detail::Constants::PlatformNames::Android);
				case (Modio::ModfilePlatform::iOS):
					return std::string(Modio::Detail::Constants::PlatformNames::iOS);
				case (Modio::ModfilePlatform::XboxOne):
					return std::string(Modio::Detail::Constants::PlatformNames::XboxOne);
				case (Modio::ModfilePlatform::XboxSeriesX):
					return std::string(Modio::Detail::Constants::PlatformNames::XboxSeriesX);
				case (Modio::ModfilePlatform::PS4):
					return std::string(Modio::Detail::Constants::PlatformNames::PS4);
				case (Modio::ModfilePlatform::PS5):
					return std::string(Modio::Detail::Constants::PlatformNames::PS5);
				case (Modio::ModfilePlatform::Switch):
					return std::string(Modio::Detail::Constants::PlatformNames::Switch);
				case (Modio::ModfilePlatform::Oculus):
					return std::string(Modio::Detail::Constants::PlatformNames::Oculus);
				case (Modio::ModfilePlatform::Source):
					return std::string(Modio::Detail::Constants::PlatformNames::Source);
				case (Modio::ModfilePlatform::WindowsServer):
					return std::string(Modio::Detail::Constants::PlatformNames::WindowsServer);
				case (Modio::ModfilePlatform::LinuxServer):
					return std::string(Modio::Detail::Constants::PlatformNames::LinuxServer);
				case (Modio::ModfilePlatform::Switch2):
					return std::string(Modio::Detail::Constants::PlatformNames::Switch2);
				default:
					Modio::Detail::Logger().Log(LogLevel::Warning, LogCategory::Http,
												"Platform {} does not match any Modio::ModfilePlatform values. Unable "
                                             "to set the platform query parameter for the cook log request.",
												Platform);
					return {};
			}
		}

		/// @docinternal
		/// @brief Asynchronous operation that contacts the mod.io REST API and marshals the verbose cook log for a
		/// single cook job into public-facing data types
		class GetCookLogOp
		{
			Modio::Detail::DynamicBuffer ResponseBodyBuffer {};
			Modio::GameID GameID {};
			Modio::CookUuid CookUuid {};
			Modio::ModfilePlatform Platform {};

			ModioAsio::coroutine CoroutineState {};

		public:
			GetCookLogOp(Modio::GameID GameID, Modio::CookUuid CookUuid, Modio::ModfilePlatform Platform)
				: GameID(GameID),
				  CookUuid(std::move(CookUuid)),
				  Platform(Platform)
			{}

			template<typename CoroType>
			void operator()(CoroType& Self, Modio::ErrorCode ec = {})
			{
				MODIO_PROFILE_SCOPE(GetCookLog);
				reenter(CoroutineState)
				{
					{
						if (!GetPlatformQueryValue(Platform).has_value())
						{
							Self.complete(Modio::make_error_code(Modio::GenericError::BadParameter), {});
							return;
						}

						yield Modio::Detail::PerformRequestAndGetResponseAsync(
							ResponseBodyBuffer,
							Modio::Detail::GetCloudCookingCookLogsRequest.SetGameID(GameID)
								.SetCookID(CookUuid)
								.AddQueryParamRaw(Modio::Detail::Constants::QueryParamStrings::Platform,
												  GetPlatformQueryValue(Platform).value()),
							Modio::Detail::CachedResponse::Allow,
							std::move(Self));
					}

					if (ec)
					{
						Self.complete(ec, {});
						return;
					}

					{
						// The endpoint returns the log as application/octet-stream rather than JSON, so the raw
						// response body is the log itself
						Modio::Detail::Buffer LinearBuffer(ResponseBodyBuffer.size());
						Modio::Detail::BufferCopy(LinearBuffer, ResponseBodyBuffer);
						Self.complete({}, Modio::CookLog(std::string(LinearBuffer.begin(), LinearBuffer.end())));
						return;
					}
				}
			}
		};

		template<typename WrappedCallback>
		auto GetCookLogAsync(Modio::CookUuid CookUuid, Modio::ModfilePlatform Platform, WrappedCallback&& Callback)
		{
			return ModioAsio::async_compose<WrappedCallback,
											void(Modio::ErrorCode, Modio::Optional<Modio::CookLog>)>(
				Modio::Detail::GetCookLogOp(Modio::Detail::SDKSessionData::CurrentGameID(), std::move(CookUuid),
											Platform),
				Callback, Modio::Detail::Services::GetGlobalContext().get_executor());
		}

	} // namespace Detail
} // namespace Modio
#include <asio/unyield.hpp>