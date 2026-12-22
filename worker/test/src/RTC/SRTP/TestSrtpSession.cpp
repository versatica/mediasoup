#include "common.hpp"
#include "RTC/SRTP/SrtpSession.hpp"
#include <catch2/catch_test_macros.hpp>
#include <vector>

SCENARIO("SRTP Session", "[srtp]")
{
	// RTP packet with a 12 bytes header (version 2, no padding, no extension, no
	// CSRC) followed by 8 bytes of payload.
	const std::vector<uint8_t> rtpPacket{ 0x80, 0x60, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x11, 0x22,
	                                      0x33, 0x44, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08 };

	// Concatenated master key and salt, long enough for every crypto suite.
	const std::vector<uint8_t> keyAndSalt(64, 0);

	// Checks that `GetRtpProtectTrailerLength()` is exactly what encrypting an
	// RTP packet adds to it.
	const auto checkRtpProtectTrailerLength =
	  [&rtpPacket, &keyAndSalt](RTC::SRTP::Types::SrtpCryptoSuite cryptoSuite, size_t keyLen) -> void
	{
		RTC::SRTP::SrtpSession srtpSession(
		  RTC::SRTP::SrtpSession::Type::OUTBOUND, cryptoSuite, keyAndSalt.data(), keyLen);

		const uint8_t* data = rtpPacket.data();

		size_t len = rtpPacket.size();

		REQUIRE(srtpSession.GetRtpProtectTrailerLength() > 0);
		REQUIRE(srtpSession.EncryptRtp(std::addressof(data), std::addressof(len)));
		REQUIRE(len - rtpPacket.size() == srtpSession.GetRtpProtectTrailerLength());
	};

	SECTION("AES_CM_128_HMAC_SHA1_80 RTP protect trailer length matches the encrypted packet")
	{
		// 16 bytes of master key and 14 of master salt.
		checkRtpProtectTrailerLength(RTC::SRTP::Types::SrtpCryptoSuite::AES_CM_128_HMAC_SHA1_80, 30);
	}

	SECTION("AES_CM_128_HMAC_SHA1_32 RTP protect trailer length matches the encrypted packet")
	{
		// 16 bytes of master key and 14 of master salt.
		checkRtpProtectTrailerLength(RTC::SRTP::Types::SrtpCryptoSuite::AES_CM_128_HMAC_SHA1_32, 30);
	}

	SECTION("AEAD_AES_128_GCM RTP protect trailer length matches the encrypted packet")
	{
		// 16 bytes of master key and 12 of master salt.
		checkRtpProtectTrailerLength(RTC::SRTP::Types::SrtpCryptoSuite::AEAD_AES_128_GCM, 28);
	}

	SECTION("AEAD_AES_256_GCM RTP protect trailer length matches the encrypted packet")
	{
		// 32 bytes of master key and 12 of master salt.
		checkRtpProtectTrailerLength(RTC::SRTP::Types::SrtpCryptoSuite::AEAD_AES_256_GCM, 44);
	}

	SECTION("SrtpSession::GetCryptoSuite() returns the crypto suite given to the constructor")
	{
		// Every crypto suite with the length of its master key and salt.
		const std::vector<std::pair<RTC::SRTP::Types::SrtpCryptoSuite, size_t>> cryptoSuites{
			{ RTC::SRTP::Types::SrtpCryptoSuite::AES_CM_128_HMAC_SHA1_80, 30 },
			{ RTC::SRTP::Types::SrtpCryptoSuite::AES_CM_128_HMAC_SHA1_32, 30 },
			{ RTC::SRTP::Types::SrtpCryptoSuite::AEAD_AES_128_GCM,        28 },
			{ RTC::SRTP::Types::SrtpCryptoSuite::AEAD_AES_256_GCM,        44 }
		};

		for (const auto& [cryptoSuite, keyLen] : cryptoSuites)
		{
			const RTC::SRTP::SrtpSession srtpSession(
			  RTC::SRTP::SrtpSession::Type::INBOUND, cryptoSuite, keyAndSalt.data(), keyLen);

			REQUIRE(srtpSession.GetCryptoSuite() == cryptoSuite);
		}
	}
}
