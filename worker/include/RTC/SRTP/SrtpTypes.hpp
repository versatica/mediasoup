#ifndef MS_RTC_SRTP_SRTP_TYPES_HPP
#define MS_RTC_SRTP_SRTP_TYPES_HPP

#include "common.hpp"
#include <string_view>

namespace RTC
{
	namespace SRTP
	{
		namespace Types
		{
			enum class SrtpCryptoSuite : uint8_t
			{
				AEAD_AES_256_GCM = 0,
				AEAD_AES_128_GCM,
				AES_CM_128_HMAC_SHA1_80,
				AES_CM_128_HMAC_SHA1_32
			};

			/**
			 * @returns The name of the DTLS-SRTP protection profile of the crypto
			 *   suite, as the `srtpCipher` stat of W3C.
			 *
			 * @see https://www.rfc-editor.org/rfc/rfc5764#section-4.1.2
			 * @see https://www.rfc-editor.org/rfc/rfc7714#section-14.2
			 */
			constexpr std::string_view SrtpCryptoSuiteToProtectionProfileString(SrtpCryptoSuite srtpCryptoSuite)
			{
				switch (srtpCryptoSuite)
				{
					case SrtpCryptoSuite::AEAD_AES_256_GCM:
					{
						return "SRTP_AEAD_AES_256_GCM";
					}

					case SrtpCryptoSuite::AEAD_AES_128_GCM:
					{
						return "SRTP_AEAD_AES_128_GCM";
					}

					case SrtpCryptoSuite::AES_CM_128_HMAC_SHA1_80:
					{
						return "SRTP_AES128_CM_HMAC_SHA1_80";
					}

					case SrtpCryptoSuite::AES_CM_128_HMAC_SHA1_32:
					{
						return "SRTP_AES128_CM_HMAC_SHA1_32";
					}

						NO_DEFAULT();
				}
			}
		} // namespace Types
	} // namespace SRTP
} // namespace RTC

#endif
