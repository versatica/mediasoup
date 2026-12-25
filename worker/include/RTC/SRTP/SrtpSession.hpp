#ifndef MS_RTC_SRTP_SRTP_SESSION_HPP
#define MS_RTC_SRTP_SRTP_SESSION_HPP

#include "common.hpp"
#include "RTC/SRTP/SrtpTypes.hpp"
#include <srtp.h>

namespace RTC
{
	namespace SRTP
	{
		class SrtpSession
		{
		public:
			enum class Type : uint8_t
			{
				INBOUND = 1,
				OUTBOUND
			};

		public:
			static void ClassInit();

		private:
			static void OnSrtpEvent(srtp_event_data_t* data);

		public:
			SrtpSession(Type type, Types::SrtpCryptoSuite cryptoSuite, const uint8_t* key, size_t keyLen);

			~SrtpSession();

		public:
			Types::SrtpCryptoSuite GetCryptoSuite() const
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
			const Types::SrtpCryptoSuite cryptoSuite;
			srtp_t session{ nullptr };
			size_t rtpProtectTrailerLength;
		};
	} // namespace SRTP
} // namespace RTC

#endif
