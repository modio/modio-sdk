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

#include "android/HttpSharedState.h"
#include "modio/core/ModioBuffer.h"
#include "modio/core/ModioErrorCode.h"
#include "modio/detail/AsioWrapper.h"
#include "modio/detail/FilesystemWrapper.h"
#include "modio/detail/MbedtlsWrapper.h"
#include "modio/file/ModioFile.h"
#include "modio/file/ModioFileService.h"
#include <memory>
#include <string>
#include <vector>

#include <asio/yield.hpp>
namespace Modio
{
	namespace Detail
	{
		class InitializeHttpOp
		{
		public:
			InitializeHttpOp(std::string UserAgentString, std::shared_ptr<Modio::Detail::HttpSharedState> SharedState)
				: SharedState(SharedState)
			{
				this->SharedState->UserAgentString = UserAgentString;
			}

			template<typename CoroType>
			void operator()(CoroType& Self, Modio::ErrorCode ec = {})
			{
				reenter(CoroutineState)
				{
					{
						Modio::ErrorCode TLSInitStatus = SharedState->Initialize();
						if (TLSInitStatus)
						{
							Self.complete(Modio::make_error_code(Modio::HttpError::HttpNotInitialized));
							return;
						}
					}

					std::vector<std::vector<unsigned char>> RootCertificates =
						Modio::Detail::AndroidContextService::Get().GetJavaClassModio()->GetSystemRootCertificates();

					mbedtls_x509_crt_init(&SharedState->CACertificates);

					std::size_t LoadedCount = 0;
					for (const std::vector<unsigned char>& Der : RootCertificates)
					{
						if (mbedtls_x509_crt_parse_der(&SharedState->CACertificates, Der.data(), Der.size()) == 0)
						{
							LoadedCount++;
						}
					}

					if (LoadedCount == 0)
					{
						Modio::Detail::Logger().Log(
							Modio::LogLevel::Error, Modio::LogCategory::Http,
							"Could not load any root certificates from the Android system trust store ({} supplied)",
							RootCertificates.size());
						Self.complete(Modio::make_error_code(Modio::HttpError::HttpNotInitialized));
						return;
					}

					Modio::Detail::Logger().Log(Modio::LogLevel::Info, Modio::LogCategory::Http,
												"Loaded {} of {} root certificates from the Android system trust store",
												LoadedCount, RootCertificates.size());
					mbedtls_ssl_conf_ca_chain(&SharedState->SSLConfiguration, &SharedState->CACertificates, nullptr);
					Self.complete({});
					return;
				}
			}

		private:
			ModioAsio::coroutine CoroutineState {};
			std::shared_ptr<HttpSharedState> SharedState {};
		};
	} // namespace Detail
} // namespace Modio

#include <asio/unyield.hpp>
