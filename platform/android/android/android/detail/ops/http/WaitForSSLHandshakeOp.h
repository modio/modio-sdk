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
#include "modio/core/ModioErrorCode.h"
#include "modio/core/ModioServices.h"
#include "modio/detail/AsioWrapper.h"
#include "modio/detail/MbedtlsWrapper.h"
#include "modio/detail/ModioConstants.h"
#include "modio/timer/ModioTimer.h"
#include <memory>

namespace Modio
{
	namespace Detail
	{
#include <asio/yield.hpp>
		class WaitForSSLHandshakeOp
		{
		public:
			WaitForSSLHandshakeOp(std::shared_ptr<HttpRequestImplementation> Request,
								  std::weak_ptr<HttpSharedState> SharedState)
				: Request(Request),
				  SharedState(SharedState) {};

			template<typename CoroType>
			void operator()(CoroType& Self, Modio::ErrorCode ec = {})
			{
				int HandshakeStatus = 0;
				std::shared_ptr<HttpSharedState> PinnedState = SharedState.lock();
				if (PinnedState == nullptr || PinnedState->IsClosing())
				{
					Self.complete(Modio::make_error_code(Modio::GenericError::OperationCanceled));
					return;
				}
				reenter(CoroutineState)
				{
					while ((HandshakeStatus = mbedtls_ssl_handshake(&Request->SSLContext)))
					{
						if (HandshakeStatus == MBEDTLS_ERR_SSL_WANT_READ ||
							HandshakeStatus == MBEDTLS_ERR_SSL_WANT_WRITE)
						{
							StatusTimer.ExpiresAfter(Modio::Detail::Constants::Configuration::PollInterval);
							yield StatusTimer.WaitAsync(std::move(Self));
						}
						else
						{
							Modio::Detail::Logger().Log(Modio::LogLevel::Error, Modio::LogCategory::Http,
														"Error {} received when trying to establish SSL handshake",
														HandshakeStatus);
							if (HandshakeStatus == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED)
							{
								const uint32_t VerifyResult = mbedtls_ssl_get_verify_result(&Request->SSLContext);
								char VerifyInfo[512] = {};
								mbedtls_x509_crt_verify_info(VerifyInfo, sizeof(VerifyInfo), "", VerifyResult);
								Modio::Detail::Logger().Log(
									Modio::LogLevel::Error, Modio::LogCategory::Http,
									"TLS certificate verification failed (flags 0x{:x}) for {}: {}", VerifyResult,
									Request->Parameters.GetServerAddress(), VerifyInfo);
							}
							Self.complete(Modio::make_error_code(Modio::HttpError::CannotOpenConnection));
							return;
						}
					}

					{
						const uint32_t VerifyResult = mbedtls_ssl_get_verify_result(&Request->SSLContext);
						if (VerifyResult != 0)
						{
							char VerifyInfo[256] = {};
							mbedtls_x509_crt_verify_info(VerifyInfo, sizeof(VerifyInfo), "", VerifyResult);
							Modio::Detail::Logger().Log(Modio::LogLevel::Error, Modio::LogCategory::Http,
														"TLS certificate verification failed (flags 0x{:x}): {}",
														VerifyResult, VerifyInfo);
							Self.complete(Modio::make_error_code(Modio::HttpError::CannotOpenConnection));
							return;
						}
					}

					Self.complete({});
					return;
				}
			}

		private:
			ModioAsio::coroutine CoroutineState {};
			Modio::Detail::Timer StatusTimer {};
			std::shared_ptr<HttpRequestImplementation> Request {};
			std::weak_ptr<HttpSharedState> SharedState {};
		};

		template<typename SSLHandshakeCallback>
		auto WaitForSSLHandshakeAsync(std::shared_ptr<HttpRequestImplementation> Request,
									  std::weak_ptr<HttpSharedState> HttpState,
									  SSLHandshakeCallback&& OnHandshakeComplete)
		{
			return ModioAsio::async_compose<SSLHandshakeCallback, void(Modio::ErrorCode)>(
				WaitForSSLHandshakeOp(Request, HttpState), OnHandshakeComplete,
				Modio::Detail::Services::GetGlobalContext().get_executor());
		}
#include <asio/unyield.hpp>
	} // namespace Detail
} // namespace Modio