#ifdef MODIO_SEPARATE_COMPILATION
	#include "jni/JavaClassWrapperModio.h"
#endif
#include "jni/AndroidContextService.h"
#include "jni/JavaClassWrapper.h"
#include "jni/JavaHelpers.h"
#include "modio/core/ModioLogger.h"

namespace Modio
{
	namespace Detail
	{
		JavaClassWrapperModio::JavaClassWrapperModio(jobject Activity, bool bUseExternalStorageForMods)
			: JavaClassWrapper("com/modio/modiosdk/Modio", "(Landroid/app/Activity;Z)V", Activity,
							   bUseExternalStorageForMods)
		{
			JNIEnv* Env = Modio::Detail::AndroidContextService::Get().GetJavaEnv();
			if (Env == NULL)
			{
				Modio::Detail::Logger().Log(LogLevel::Error, LogCategory::Core, "Failed to get JNI environment");
				return;
			}

			if (Class == NULL)
			{
				Modio::Detail::Logger().Log(LogLevel::Error, LogCategory::Core,
											"Failed to find class: com/modio/modiosdk/Modio");
				return;
			}

			GetSystemRootCertificatesMethodId = Env->GetMethodID(Class, "getSystemRootCertificates", "()[[B");
			if (Modio::Detail::JavaExceptionHelper::CheckJavaException(Env) ||
				GetSystemRootCertificatesMethodId == NULL)
			{
				Modio::Detail::Logger().Log(LogLevel::Error, LogCategory::Core,
											"Failed to find method getSystemRootCertificates in class Modio");
				return;
			}
			GetInternalStoragePathMethodId =
				Env->GetMethodID(Class, "getInternalStorageDirectory", "()Ljava/lang/String;");
			if (Modio::Detail::JavaExceptionHelper::CheckJavaException(Env) || GetInternalStoragePathMethodId == NULL)
			{
				Modio::Detail::Logger().Log(LogLevel::Error, LogCategory::Core,
											"Failed to find method getInternalStorageDirectory in class Modio");
				return;
			}
			GetExternalStoragePathMethodId =
				Env->GetMethodID(Class, "getExternalStorageDirectory", "()Ljava/lang/String;");
			if (Modio::Detail::JavaExceptionHelper::CheckJavaException(Env) || GetExternalStoragePathMethodId == NULL)
			{
				Modio::Detail::Logger().Log(LogLevel::Error, LogCategory::Core,
											"Failed to find method getExternalStorageDirectory in class Modio");
				return;
			}
		}

		std::vector<std::vector<unsigned char>> JavaClassWrapperModio::GetSystemRootCertificates()
		{
			std::vector<std::vector<unsigned char>> Certificates;
			if (GetSystemRootCertificatesMethodId == NULL || Object == NULL)
			{
				return Certificates;
			}

			JNIEnv* Env = Modio::Detail::AndroidContextService::Get().GetJavaEnv();
			if (Env == NULL)
			{
				return Certificates;
			}

			jobjectArray CertificateArray =
				static_cast<jobjectArray>(Env->CallObjectMethod(Object, GetSystemRootCertificatesMethodId));
			if (Modio::Detail::JavaExceptionHelper::CheckJavaException(Env) || CertificateArray == NULL)
			{
				return Certificates;
			}

			const jsize CertificateCount = Env->GetArrayLength(CertificateArray);
			Certificates.reserve(static_cast<std::size_t>(CertificateCount));
			for (jsize Index = 0; Index < CertificateCount; ++Index)
			{
				jbyteArray Certificate = static_cast<jbyteArray>(Env->GetObjectArrayElement(CertificateArray, Index));
				if (Modio::Detail::JavaExceptionHelper::CheckJavaException(Env) || Certificate == NULL)
				{
					continue;
				}

				const jsize Length = Env->GetArrayLength(Certificate);
				std::vector<unsigned char> Der(static_cast<std::size_t>(Length));
				if (Length > 0)
				{
					Env->GetByteArrayRegion(Certificate, 0, Length, reinterpret_cast<jbyte*>(Der.data()));
				}
				Env->DeleteLocalRef(Certificate);

				if (Modio::Detail::JavaExceptionHelper::CheckJavaException(Env) || Der.empty())
				{
					continue;
				}
				Certificates.push_back(std::move(Der));
			}
			Env->DeleteLocalRef(CertificateArray);

			return Certificates;
		}

		std::string JavaClassWrapperModio::GetInternalStoragePath()
		{
			return CallStringMethod(GetInternalStoragePathMethodId);
		}

		std::string JavaClassWrapperModio::GetExternalStoragePath()
		{
			return CallStringMethod(GetExternalStoragePathMethodId);
		}
	} // namespace Detail
} // namespace Modio
