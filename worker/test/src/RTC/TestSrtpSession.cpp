#include "common.hpp"
#include "RTC/SrtpSession.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>

SCENARIO("SRTP Session", "[srtp]")
{
	// RTP packet with a 12 bytes header (version 2, no padding, no extension, no
	// CSRC) followed by 8 bytes of payload.
	const std::array<uint8_t, 20> rtpPacket{ 0x80, 0x60, 0x00, 0x01, 0x00, 0x00, 0x00,
	                                         0x01, 0x11, 0x22, 0x33, 0x44, 0x01, 0x02,
	                                         0x03, 0x04, 0x05, 0x06, 0x07, 0x08 };

	// Concatenated master key and salt, long enough for every crypto suite.
	const std::array<uint8_t, 64> keyAndSalt{};

	// Checks that `GetRtpProtectTrailerLength()` is exactly what encrypting an
	// RTP packet adds to it.
	const auto checkRtpProtectTrailerLength =
	  [&rtpPacket, &keyAndSalt](RTC::SrtpSession::CryptoSuite cryptoSuite, size_t keyLen) -> void
	{
		RTC::SrtpSession srtpSession(
		  RTC::SrtpSession::Type::OUTBOUND, cryptoSuite, keyAndSalt.data(), keyLen);

		const uint8_t* data = rtpPacket.data();

		size_t len = rtpPacket.size();

		REQUIRE(srtpSession.GetRtpProtectTrailerLength() > 0);
		REQUIRE(srtpSession.EncryptRtp(std::addressof(data), std::addressof(len)));
		REQUIRE(len - rtpPacket.size() == srtpSession.GetRtpProtectTrailerLength());
	};

	SECTION("AES_CM_128_HMAC_SHA1_80 RTP protect trailer length matches the encrypted packet")
	{
		// 16 bytes of master key and 14 of master salt.
		checkRtpProtectTrailerLength(RTC::SrtpSession::CryptoSuite::AES_CM_128_HMAC_SHA1_80, 30);
	}

	SECTION("AES_CM_128_HMAC_SHA1_32 RTP protect trailer length matches the encrypted packet")
	{
		// 16 bytes of master key and 14 of master salt.
		checkRtpProtectTrailerLength(RTC::SrtpSession::CryptoSuite::AES_CM_128_HMAC_SHA1_32, 30);
	}

	SECTION("AEAD_AES_128_GCM RTP protect trailer length matches the encrypted packet")
	{
		// 16 bytes of master key and 12 of master salt.
		checkRtpProtectTrailerLength(RTC::SrtpSession::CryptoSuite::AEAD_AES_128_GCM, 28);
	}

	SECTION("AEAD_AES_256_GCM RTP protect trailer length matches the encrypted packet")
	{
		// 32 bytes of master key and 12 of master salt.
		checkRtpProtectTrailerLength(RTC::SrtpSession::CryptoSuite::AEAD_AES_256_GCM, 44);
	}
}
