#ifndef MS_RTC_SRTP_SESSION_HPP
#define MS_RTC_SRTP_SESSION_HPP

#include "common.hpp"
#include <FBS/srtpParameters.h>
#include <srtp.h>

namespace RTC
{
	class SrtpSession
	{
	public:
		enum class CryptoSuite : uint8_t
		{
			AEAD_AES_256_GCM = 0,
			AEAD_AES_128_GCM,
			AES_CM_128_HMAC_SHA1_80,
			AES_CM_128_HMAC_SHA1_32
		};

	public:
		enum class Type : uint8_t
		{
			INBOUND = 1,
			OUTBOUND
		};

	public:
		static void ClassInit();

		static FBS::SrtpParameters::SrtpCryptoSuite CryptoSuiteToFbs(CryptoSuite cryptoSuite);

		static CryptoSuite CryptoSuiteFromFbs(FBS::SrtpParameters::SrtpCryptoSuite cryptoSuite);

	private:
		static void OnSrtpEvent(srtp_event_data_t* data);

	public:
		SrtpSession(Type type, CryptoSuite cryptoSuite, const uint8_t* key, size_t keyLen);

		~SrtpSession();

	public:
		CryptoSuite GetCryptoSuite() const
		{
			return this->cryptoSuite;
		}

		/**
		 * Bytes that protecting an RTP packet adds to it (the authentication tag).
		 */
		size_t GetRtpProtectTrailerLength() const
		{
			return this->rtpProtectTrailerLength;
		}

		[[nodiscard]] bool EncryptRtp(const uint8_t** data, size_t* len);

		[[nodiscard]] bool DecryptSrtp(uint8_t* data, size_t* len);

		[[nodiscard]] bool EncryptRtcp(const uint8_t** data, size_t* len);

		[[nodiscard]] bool DecryptSrtcp(uint8_t* data, size_t* len);

		void RemoveStream(uint32_t ssrc)
		{
			srtp_stream_remove(this->session, htonl(ssrc));
		}

	private:
		const CryptoSuite cryptoSuite;
		srtp_t session{ nullptr };
		size_t rtpProtectTrailerLength;
	};
} // namespace RTC

#endif
