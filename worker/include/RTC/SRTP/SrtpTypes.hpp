#ifndef MS_RTC_SRTP_SRTP_TYPES_HPP
#define MS_RTC_SRTP_SRTP_TYPES_HPP

#include "common.hpp"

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
		} // namespace Types
	} // namespace SRTP
} // namespace RTC

#endif
