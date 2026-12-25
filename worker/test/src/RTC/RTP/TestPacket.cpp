#include "common.hpp"
#include "RTC/RTP/Packet.hpp"
#include "RTC/RTP/RtpTypes.hpp"
#include "RTC/Serializable.hpp"
#include "Utils.hpp"
#include "test/include/RTC/RTP/rtpCommon.hpp"
#include "test/include/testHelpers.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstring> // std::memcpy(), std::memset()
#include <string>
#include <vector>

SCENARIO("RTP Packet", "[serializable][rtp][packet]")
{
	rtpCommon::ResetBuffers();

	SECTION("alignof() RTP structs")
	{
		REQUIRE(alignof(RTC::RTP::Packet::FixedHeader) == 4);
		REQUIRE(alignof(RTC::RTP::Packet::HeaderExtension) == 2);
		REQUIRE(alignof(RTC::RTP::Packet::OneByteExtension) == 1);
		REQUIRE(alignof(RTC::RTP::Packet::TwoByteExtension) == 1);
	}

	SECTION("Packet::Parse() packet1.raw succeeds")
	{
		size_t bufferLength;

		if (!helpers::ReadBinaryFile(
		      "data/packet1.raw", rtpCommon::ReadBuffer, std::addressof(bufferLength)))
		{
			FAIL("cannot open file");
		}

		std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Parse(
			rtpCommon::ReadBuffer, bufferLength) };

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::ReadBuffer,
		  /*bufferLength*/ bufferLength,
		  /*length*/ bufferLength,
		  /*payloadType*/ 111,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 23617,
		  /*timestamp*/ 1660241882,
		  /*ssrc*/ 2674985186,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 4,
		  /*hasOneByteExtensions*/ true,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 34,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		/* Serialize it. */

		packet->Serialize(rtpCommon::SerializeBuffer, sizeof(rtpCommon::SerializeBuffer));

		std::memset(rtpCommon::ReadBuffer, 0xAA, sizeof(rtpCommon::ReadBuffer));

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::SerializeBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::SerializeBuffer),
		  /*length*/ bufferLength,
		  /*payloadType*/ 111,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 23617,
		  /*timestamp*/ 1660241882,
		  /*ssrc*/ 2674985186,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 4,
		  /*hasOneByteExtensions*/ true,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 34,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		/* Clone it. */

		packet.reset(packet->Clone(rtpCommon::CloneBuffer, sizeof(rtpCommon::CloneBuffer)));

		std::memset(rtpCommon::SerializeBuffer, 0xAA, sizeof(rtpCommon::SerializeBuffer));

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::CloneBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::CloneBuffer),
		  /*length*/ bufferLength,
		  /*payloadType*/ 111,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 23617,
		  /*timestamp*/ 1660241882,
		  /*ssrc*/ 2674985186,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 4,
		  /*hasOneByteExtensions*/ true,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 34,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		/* Set payload. */

		packet->SetPayload(rtpCommon::DataBuffer, 16);

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::CloneBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::CloneBuffer),
		  /*length*/ bufferLength - 34 + 16,
		  /*payloadType*/ 111,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 23617,
		  /*timestamp*/ 1660241882,
		  /*ssrc*/ 2674985186,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 4,
		  /*hasOneByteExtensions*/ true,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 16,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		REQUIRE(
		  helpers::AreBuffersEqual(
		    packet->GetPayload(), packet->GetPayloadLength(), rtpCommon::DataBuffer, 16) == true);
	}

	SECTION("Packet::Parse() packet2.raw succeeds")
	{
		size_t bufferLength;

		if (!helpers::ReadBinaryFile(
		      "data/packet2.raw", rtpCommon::ReadBuffer, std::addressof(bufferLength)))
		{
			FAIL("cannot open file");
		}

		std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Parse(
			rtpCommon::ReadBuffer, bufferLength) };

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::ReadBuffer,
		  /*bufferLength*/ bufferLength,
		  /*length*/ bufferLength,
		  /*payloadType*/ 100,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 28478,
		  /*timestamp*/ 172320136,
		  /*ssrc*/ 3316375386,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ false,
		  /*headerExtensionValueLength*/ 0,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 78,
		  /*hasPadding*/ true,
		  /*paddingLength*/ 149);

		/* Serialize it. */

		packet->Serialize(rtpCommon::SerializeBuffer, sizeof(rtpCommon::SerializeBuffer));

		std::memset(rtpCommon::ReadBuffer, 0xAA, sizeof(rtpCommon::ReadBuffer));

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::SerializeBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::SerializeBuffer),
		  /*length*/ bufferLength,
		  /*payloadType*/ 100,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 28478,
		  /*timestamp*/ 172320136,
		  /*ssrc*/ 3316375386,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ false,
		  /*headerExtensionValueLength*/ 0,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 78,
		  /*hasPadding*/ true,
		  /*paddingLength*/ 149);

		/* Clone it. */

		packet.reset(packet->Clone(rtpCommon::CloneBuffer, sizeof(rtpCommon::CloneBuffer)));

		std::memset(rtpCommon::SerializeBuffer, 0xAA, sizeof(rtpCommon::SerializeBuffer));

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::CloneBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::CloneBuffer),
		  /*length*/ bufferLength,
		  /*payloadType*/ 100,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 28478,
		  /*timestamp*/ 172320136,
		  /*ssrc*/ 3316375386,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ false,
		  /*headerExtensionValueLength*/ 0,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 78,
		  /*hasPadding*/ true,
		  /*paddingLength*/ 149);

		/* Set payload. */

		packet->SetPayload(rtpCommon::DataBuffer, 16);

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::CloneBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::CloneBuffer),
		  /*length*/ bufferLength - 78 + 16 - 149,
		  /*payloadType*/ 100,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 28478,
		  /*timestamp*/ 172320136,
		  /*ssrc*/ 3316375386,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ false,
		  /*headerExtensionValueLength*/ 0,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 16,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		REQUIRE(
		  helpers::AreBuffersEqual(
		    packet->GetPayload(), packet->GetPayloadLength(), rtpCommon::DataBuffer, 16) == true);
	}

	SECTION("Packet::Parse() packet3.raw succeeds")
	{
		size_t bufferLength;

		if (!helpers::ReadBinaryFile(
		      "data/packet3.raw", rtpCommon::ReadBuffer, std::addressof(bufferLength)))
		{
			FAIL("cannot open file");
		}

		std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Parse(
			rtpCommon::ReadBuffer, bufferLength) };

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::ReadBuffer,
		  /*bufferLength*/ bufferLength,
		  /*length*/ bufferLength,
		  /*payloadType*/ 111,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 19354,
		  /*timestamp*/ 863466045,
		  /*ssrc*/ 235797202,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 8,
		  /*hasOneByteExtensions*/ true,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 78,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		/* Serialize it. */

		packet->Serialize(rtpCommon::SerializeBuffer, sizeof(rtpCommon::SerializeBuffer));

		std::memset(rtpCommon::ReadBuffer, 0xAA, sizeof(rtpCommon::ReadBuffer));

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::SerializeBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::SerializeBuffer),
		  /*length*/ bufferLength,
		  /*payloadType*/ 111,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 19354,
		  /*timestamp*/ 863466045,
		  /*ssrc*/ 235797202,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 8,
		  /*hasOneByteExtensions*/ true,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 78,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		/* Clone it. */

		packet.reset(packet->Clone(rtpCommon::CloneBuffer, sizeof(rtpCommon::CloneBuffer)));

		std::memset(rtpCommon::SerializeBuffer, 0xAA, sizeof(rtpCommon::SerializeBuffer));

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::CloneBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::CloneBuffer),
		  /*length*/ bufferLength,
		  /*payloadType*/ 111,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 19354,
		  /*timestamp*/ 863466045,
		  /*ssrc*/ 235797202,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 8,
		  /*hasOneByteExtensions*/ true,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 78,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		/* Set payload. */

		packet->SetPayload(rtpCommon::DataBuffer, 16);

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::CloneBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::CloneBuffer),
		  /*length*/ bufferLength - 78 + 16,
		  /*payloadType*/ 111,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 19354,
		  /*timestamp*/ 863466045,
		  /*ssrc*/ 235797202,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 8,
		  /*hasOneByteExtensions*/ true,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 16,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		REQUIRE(
		  helpers::AreBuffersEqual(
		    packet->GetPayload(), packet->GetPayloadLength(), rtpCommon::DataBuffer, 16) == true);
	}

	SECTION("Packet::Parse() without extensions or payload succeeds")
	{
		// clang-format off
		alignas(4) uint8_t buffer[] =
		{
			0x80, 0x01, 0x00, 0x08,
			0x00, 0x00, 0x00, 0x04,
			0x00, 0x00, 0x00, 0x05
		};
		// clang-format on

		std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Parse(buffer, sizeof(buffer)) };

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ buffer,
		  /*bufferLength*/ sizeof(buffer),
		  /*length*/ sizeof(buffer),
		  /*payloadType*/ 1,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 8,
		  /*timestamp*/ 4,
		  /*ssrc*/ 5,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ false,
		  /*headerExtensionValueLength*/ 0,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ false,
		  /*payloadLength*/ 0,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		REQUIRE(packet->IsPaddedTo4Bytes() == true);

		/* Serialize it. */

		packet->Serialize(rtpCommon::SerializeBuffer, sizeof(rtpCommon::SerializeBuffer));

		std::memset(buffer, 0xAA, sizeof(buffer));

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::SerializeBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::SerializeBuffer),
		  /*length*/ sizeof(buffer),
		  /*payloadType*/ 1,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 8,
		  /*timestamp*/ 4,
		  /*ssrc*/ 5,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ false,
		  /*headerExtensionValueLength*/ 0,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ false,
		  /*payloadLength*/ 0,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		REQUIRE(packet->IsPaddedTo4Bytes() == true);

		/* Clone it. */

		packet.reset(packet->Clone(rtpCommon::CloneBuffer, sizeof(rtpCommon::CloneBuffer)));

		std::memset(rtpCommon::SerializeBuffer, 0xAA, sizeof(rtpCommon::SerializeBuffer));

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::CloneBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::CloneBuffer),
		  /*length*/ sizeof(buffer),
		  /*payloadType*/ 1,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 8,
		  /*timestamp*/ 4,
		  /*ssrc*/ 5,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ false,
		  /*headerExtensionValueLength*/ 0,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ false,
		  /*payloadLength*/ 0,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		REQUIRE(packet->IsPaddedTo4Bytes() == true);

		/* Set payload. */

		packet->SetPayload(rtpCommon::DataBuffer, 16);

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::CloneBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::CloneBuffer),
		  /*length*/ sizeof(buffer) + 16,
		  /*payloadType*/ 1,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 8,
		  /*timestamp*/ 4,
		  /*ssrc*/ 5,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ false,
		  /*headerExtensionValueLength*/ 0,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 16,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		REQUIRE(
		  helpers::AreBuffersEqual(
		    packet->GetPayload(), packet->GetPayloadLength(), rtpCommon::DataBuffer, 16) == true);
		REQUIRE(packet->IsPaddedTo4Bytes() == true);
	}

	SECTION("Packet::Parse() with One-Byte extensions succeeds")
	{
		// clang-format off
		alignas(4) uint8_t buffer[] =
		{
			0x90, 0x01, 0x00, 0x08,
			0x00, 0x00, 0x00, 0x04,
			0x00, 0x00, 0x00, 0x05,
			0xbe, 0xde, 0x00, 0x03, // Header extension
			0x10, 0xaa, 0x21, 0xbb, // - id: 1, len: 1
			0xff, 0x00, 0x00, 0x33, // - id: 2, len: 2
			0xff, 0xff, 0xff, 0xff, // - id: 3, len: 4
			0x12, 0x23
		};
		// clang-format on

		std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Parse(buffer, sizeof(buffer)) };

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ buffer,
		  /*bufferLength*/ sizeof(buffer),
		  /*length*/ sizeof(buffer),
		  /*payloadType*/ 1,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 8,
		  /*timestamp*/ 4,
		  /*ssrc*/ 5,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 12,
		  /*hasOneByteExtensions*/ true,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 2,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		const uint8_t* extensionValue;

		uint8_t extensionLen;

		REQUIRE(packet->HasExtension(1) == true);

		extensionValue = packet->GetExtensionValue(1, extensionLen);

		REQUIRE(extensionLen == 1);
		REQUIRE(helpers::AreBuffersEqual(extensionValue, 1, buffer + 17, 1) == true);

		REQUIRE(packet->HasExtension(2) == true);

		extensionValue = packet->GetExtensionValue(2, extensionLen);

		REQUIRE(extensionLen == 2);
		REQUIRE(helpers::AreBuffersEqual(extensionValue, 2, buffer + 19, 2) == true);

		REQUIRE(packet->HasExtension(3) == true);

		extensionValue = packet->GetExtensionValue(3, extensionLen);

		REQUIRE(extensionLen == 4);
		REQUIRE(helpers::AreBuffersEqual(extensionValue, 4, buffer + 24, 4) == true);

		REQUIRE(packet->HasExtension(4) == false);
		REQUIRE(packet->GetExtensionValue(4, extensionLen) == nullptr);

		REQUIRE(packet->IsPaddedTo4Bytes() == false);

		/* Serialize it. */

		packet->Serialize(rtpCommon::SerializeBuffer, sizeof(rtpCommon::SerializeBuffer));

		std::memset(buffer, 0xAA, sizeof(buffer));

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::SerializeBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::SerializeBuffer),
		  /*length*/ sizeof(buffer),
		  /*payloadType*/ 1,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 8,
		  /*timestamp*/ 4,
		  /*ssrc*/ 5,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 12,
		  /*hasOneByteExtensions*/ true,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 2,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		REQUIRE(packet->HasExtension(1) == true);

		extensionValue = packet->GetExtensionValue(1, extensionLen);

		REQUIRE(extensionLen == 1);
		REQUIRE(helpers::AreBuffersEqual(extensionValue, 1, rtpCommon::SerializeBuffer + 17, 1) == true);

		REQUIRE(packet->HasExtension(2) == true);

		extensionValue = packet->GetExtensionValue(2, extensionLen);

		REQUIRE(extensionLen == 2);
		REQUIRE(helpers::AreBuffersEqual(extensionValue, 2, rtpCommon::SerializeBuffer + 19, 2) == true);

		REQUIRE(packet->HasExtension(3) == true);

		extensionValue = packet->GetExtensionValue(3, extensionLen);

		REQUIRE(extensionLen == 4);
		REQUIRE(helpers::AreBuffersEqual(extensionValue, 4, rtpCommon::SerializeBuffer + 24, 4) == true);

		REQUIRE(packet->HasExtension(4) == false);
		REQUIRE(packet->GetExtensionValue(4, extensionLen) == nullptr);

		REQUIRE(packet->IsPaddedTo4Bytes() == false);

		/* Clone it. */

		packet.reset(packet->Clone(rtpCommon::CloneBuffer, sizeof(rtpCommon::CloneBuffer)));

		std::memset(rtpCommon::SerializeBuffer, 0xAA, sizeof(rtpCommon::SerializeBuffer));

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::CloneBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::CloneBuffer),
		  /*length*/ sizeof(buffer),
		  /*payloadType*/ 1,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 8,
		  /*timestamp*/ 4,
		  /*ssrc*/ 5,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 12,
		  /*hasOneByteExtensions*/ true,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 2,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		REQUIRE(packet->HasExtension(1) == true);

		extensionValue = packet->GetExtensionValue(1, extensionLen);

		REQUIRE(extensionLen == 1);
		REQUIRE(helpers::AreBuffersEqual(extensionValue, 1, rtpCommon::CloneBuffer + 17, 1) == true);

		REQUIRE(packet->HasExtension(2) == true);

		extensionValue = packet->GetExtensionValue(2, extensionLen);

		REQUIRE(extensionLen == 2);
		REQUIRE(helpers::AreBuffersEqual(extensionValue, 2, rtpCommon::CloneBuffer + 19, 2) == true);

		REQUIRE(packet->HasExtension(3) == true);

		extensionValue = packet->GetExtensionValue(3, extensionLen);

		REQUIRE(extensionLen == 4);
		REQUIRE(helpers::AreBuffersEqual(extensionValue, 4, rtpCommon::CloneBuffer + 24, 4) == true);

		REQUIRE(packet->HasExtension(4) == false);
		REQUIRE(packet->GetExtensionValue(4, extensionLen) == nullptr);

		REQUIRE(packet->IsPaddedTo4Bytes() == false);

		/* Set payload. */

		packet->SetPayload(rtpCommon::DataBuffer, 16);

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::CloneBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::CloneBuffer),
		  /*length*/ sizeof(buffer) - 2 + 16,
		  /*payloadType*/ 1,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 8,
		  /*timestamp*/ 4,
		  /*ssrc*/ 5,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 12,
		  /*hasOneByteExtensions*/ true,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 16,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		REQUIRE(
		  helpers::AreBuffersEqual(
		    packet->GetPayload(), packet->GetPayloadLength(), rtpCommon::DataBuffer, 16) == true);
		REQUIRE(packet->IsPaddedTo4Bytes() == true);
	}

	SECTION("Packet::Parse() with Two-Byte extensions succeeds")
	{
		// clang-format off
		alignas(4) uint8_t buffer[] =
		{
			0x90, 0x01, 0x00, 0x08,
			0x00, 0x00, 0x00, 0x04,
			0x00, 0x00, 0x00, 0x05,
			0x10, 0x00, 0x00, 0x04, // Header extension
			0x00, 0x00, 0x01, 0x00, // - id: 1, len: 0
			0x02, 0x01, 0x42, 0x00, // - id: 2, len: 1
			0x03, 0x02, 0x11, 0x22, // - id: 3, len: 2
			0x00, 0x00, 0x04, 0x00 // - id: 4, len: 0
		};
		// clang-format on

		std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Parse(buffer, sizeof(buffer)) };

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ buffer,
		  /*bufferLength*/ sizeof(buffer),
		  /*length*/ sizeof(buffer),
		  /*payloadType*/ 1,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 8,
		  /*timestamp*/ 4,
		  /*ssrc*/ 5,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 16,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ true,
		  /*hasPayload*/ false,
		  /*payloadLength*/ 0,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		const uint8_t* extensionValue;

		uint8_t extensionLen;

		REQUIRE(packet->HasExtension(1) == true);

		packet->GetExtensionValue(1, extensionLen);

		REQUIRE(extensionLen == 0);

		REQUIRE(packet->HasExtension(2) == true);

		extensionValue = packet->GetExtensionValue(2, extensionLen);

		REQUIRE(extensionLen == 1);
		REQUIRE(helpers::AreBuffersEqual(extensionValue, 1, buffer + 22, 1) == true);

		REQUIRE(packet->HasExtension(3) == true);

		extensionValue = packet->GetExtensionValue(3, extensionLen);

		REQUIRE(extensionLen == 2);
		REQUIRE(helpers::AreBuffersEqual(extensionValue, 2, buffer + 26, 2) == true);

		REQUIRE(packet->HasExtension(4) == true);

		packet->GetExtensionValue(4, extensionLen);

		REQUIRE(extensionLen == 0);

		REQUIRE(packet->HasExtension(5) == false);
		REQUIRE(packet->GetExtensionValue(5, extensionLen) == nullptr);

		REQUIRE(packet->IsPaddedTo4Bytes() == true);

		/* Serialize it. */

		packet->Serialize(rtpCommon::SerializeBuffer, sizeof(rtpCommon::SerializeBuffer));

		std::memset(buffer, 0xAA, sizeof(buffer));

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::SerializeBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::SerializeBuffer),
		  /*length*/ sizeof(buffer),
		  /*payloadType*/ 1,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 8,
		  /*timestamp*/ 4,
		  /*ssrc*/ 5,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 16,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ true,
		  /*hasPayload*/ false,
		  /*payloadLength*/ 0,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		REQUIRE(packet->HasExtension(1) == true);

		packet->GetExtensionValue(1, extensionLen);

		REQUIRE(extensionLen == 0);

		REQUIRE(packet->HasExtension(2) == true);

		extensionValue = packet->GetExtensionValue(2, extensionLen);

		REQUIRE(extensionLen == 1);
		REQUIRE(helpers::AreBuffersEqual(extensionValue, 1, rtpCommon::SerializeBuffer + 22, 1) == true);

		REQUIRE(packet->HasExtension(3) == true);

		extensionValue = packet->GetExtensionValue(3, extensionLen);

		REQUIRE(extensionLen == 2);
		REQUIRE(helpers::AreBuffersEqual(extensionValue, 2, rtpCommon::SerializeBuffer + 26, 2) == true);

		REQUIRE(packet->HasExtension(4) == true);

		packet->GetExtensionValue(4, extensionLen);

		REQUIRE(extensionLen == 0);

		REQUIRE(packet->HasExtension(5) == false);
		REQUIRE(packet->GetExtensionValue(5, extensionLen) == nullptr);

		REQUIRE(packet->IsPaddedTo4Bytes() == true);

		/* Clone it. */

		packet.reset(packet->Clone(rtpCommon::CloneBuffer, sizeof(rtpCommon::CloneBuffer)));

		std::memset(rtpCommon::SerializeBuffer, 0xAA, sizeof(rtpCommon::SerializeBuffer));

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::CloneBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::CloneBuffer),
		  /*length*/ sizeof(buffer),
		  /*payloadType*/ 1,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 8,
		  /*timestamp*/ 4,
		  /*ssrc*/ 5,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 16,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ true,
		  /*hasPayload*/ false,
		  /*payloadLength*/ 0,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		REQUIRE(packet->HasExtension(1) == true);

		packet->GetExtensionValue(1, extensionLen);

		REQUIRE(extensionLen == 0);

		REQUIRE(packet->HasExtension(2) == true);

		extensionValue = packet->GetExtensionValue(2, extensionLen);

		REQUIRE(extensionLen == 1);
		REQUIRE(helpers::AreBuffersEqual(extensionValue, 1, rtpCommon::CloneBuffer + 22, 1) == true);

		REQUIRE(packet->HasExtension(3) == true);

		extensionValue = packet->GetExtensionValue(3, extensionLen);

		REQUIRE(extensionLen == 2);
		REQUIRE(helpers::AreBuffersEqual(extensionValue, 2, rtpCommon::CloneBuffer + 26, 2) == true);

		REQUIRE(packet->HasExtension(4) == true);

		packet->GetExtensionValue(4, extensionLen);

		REQUIRE(extensionLen == 0);

		REQUIRE(packet->HasExtension(5) == false);
		REQUIRE(packet->GetExtensionValue(5, extensionLen) == nullptr);

		REQUIRE(packet->IsPaddedTo4Bytes() == true);

		/* Set payload. */

		packet->SetPayload(rtpCommon::DataBuffer, 15);

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::CloneBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::CloneBuffer),
		  /*length*/ sizeof(buffer) + 15,
		  /*payloadType*/ 1,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 8,
		  /*timestamp*/ 4,
		  /*ssrc*/ 5,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 16,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ true,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 15,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		REQUIRE(
		  helpers::AreBuffersEqual(
		    packet->GetPayload(), packet->GetPayloadLength(), rtpCommon::DataBuffer, 15) == true);
		REQUIRE(packet->IsPaddedTo4Bytes() == false);
	}

	SECTION("Packet::Parse() padding-only packet succeeds")
	{
		// clang-format off
		alignas(4) uint8_t buffer[] =
		{
			0xA0, 0x01, 0x00, 0x09,
			0x00, 0x00, 0x00, 0x05,
			0x00, 0x00, 0x00, 0x06,
			0x00, 0x00, 0x00, 0x00, // Padding (8 bytes)
			0x00, 0x00, 0x00, 0x08
		};
		// clang-format on

		std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Parse(buffer, sizeof(buffer)) };

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ buffer,
		  /*bufferLength*/ sizeof(buffer),
		  /*length*/ sizeof(buffer),
		  /*payloadType*/ 1,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 9,
		  /*timestamp*/ 5,
		  /*ssrc*/ 6,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ false,
		  /*headerExtensionValueLength*/ 0,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ false,
		  /*payloadLength*/ 0,
		  /*hasPadding*/ true,
		  /*paddingLength*/ 8);

		REQUIRE(packet->IsPaddedTo4Bytes() == true);

		/* Serialize it. */

		packet->Serialize(rtpCommon::SerializeBuffer, sizeof(rtpCommon::SerializeBuffer));

		std::memset(buffer, 0xAA, sizeof(buffer));

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::SerializeBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::SerializeBuffer),
		  /*length*/ sizeof(buffer),
		  /*payloadType*/ 1,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 9,
		  /*timestamp*/ 5,
		  /*ssrc*/ 6,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ false,
		  /*headerExtensionValueLength*/ 0,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ false,
		  /*payloadLength*/ 0,
		  /*hasPadding*/ true,
		  /*paddingLength*/ 8);

		REQUIRE(packet->IsPaddedTo4Bytes() == true);

		/* Clone it. */

		packet.reset(packet->Clone(rtpCommon::CloneBuffer, sizeof(rtpCommon::CloneBuffer)));

		std::memset(rtpCommon::SerializeBuffer, 0xAA, sizeof(rtpCommon::SerializeBuffer));

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::CloneBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::CloneBuffer),
		  /*length*/ sizeof(buffer),
		  /*payloadType*/ 1,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 9,
		  /*timestamp*/ 5,
		  /*ssrc*/ 6,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ false,
		  /*headerExtensionValueLength*/ 0,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ false,
		  /*payloadLength*/ 0,
		  /*hasPadding*/ true,
		  /*paddingLength*/ 8);

		REQUIRE(packet->IsPaddedTo4Bytes() == true);

		/* Set payload. */

		packet->SetPayload(rtpCommon::DataBuffer, 1);

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::CloneBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::CloneBuffer),
		  /*length*/ packet->GetLength(),
		  /*payloadType*/ 1,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 9,
		  /*timestamp*/ 5,
		  /*ssrc*/ 6,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ false,
		  /*headerExtensionValueLength*/ 0,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 1,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		REQUIRE(
		  helpers::AreBuffersEqual(
		    packet->GetPayload(), packet->GetPayloadLength(), rtpCommon::DataBuffer, 1) == true);
		REQUIRE(packet->IsPaddedTo4Bytes() == false);

		/* Pad to 4 bytes. */

		packet->PadTo4Bytes();

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::CloneBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::CloneBuffer),
		  /*length*/ packet->GetLength(),
		  /*payloadType*/ 1,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 9,
		  /*timestamp*/ 5,
		  /*ssrc*/ 6,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ false,
		  /*headerExtensionValueLength*/ 0,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 1,
		  /*hasPadding*/ true,
		  /*paddingLength*/ 3);

		REQUIRE(
		  helpers::AreBuffersEqual(
		    packet->GetPayload(), packet->GetPayloadLength(), rtpCommon::DataBuffer, 1) == true);
		REQUIRE(packet->IsPaddedTo4Bytes() == true);
	}

	SECTION("Packet::Parse() with wrong arguments fails")
	{
		// clang-format off
		alignas(4) const uint8_t buffer[] =
		{
			0x90, 0x01, 0x00, 0x08,
			0x00, 0x00, 0x00, 0x04,
			0x00, 0x00, 0x00, 0x05,
			0xbe, 0xde, 0x00, 0x03, // Header extension
			0x10, 0xaa, 0x21, 0xbb, // - id: 1, len: 1
			0xff, 0x00, 0x00, 0x33, // - id: 2, len: 2
			0xff, 0xff, 0xff, 0xff, // - id: 3, len: 4
			0x12, 0x23
		};
		// clang-format on

		std::unique_ptr<RTC::RTP::Packet> packet;

		// `bufferLength` is lower than `packetLength`.
		REQUIRE_THROWS_AS(
		  packet.reset(RTC::RTP::Packet::Parse(buffer, sizeof(buffer), sizeof(buffer) - 1)),
		  MediaSoupTypeError);
		REQUIRE(!packet);
	}

	SECTION("Packet::Factory() succeeds")
	{
		std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Factory(
			rtpCommon::FactoryBuffer, sizeof(rtpCommon::FactoryBuffer)) };

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::FactoryBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::FactoryBuffer),
		  /*length*/ RTC::RTP::Packet::FixedHeaderMinLength,
		  /*payloadType*/ 0,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 0,
		  /*timestamp*/ 0,
		  /*ssrc*/ 0,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ false,
		  /*headerExtensionValueLength*/ 0,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ false,
		  /*payloadLength*/ 0,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		REQUIRE(packet->IsPaddedTo4Bytes() == true);
		REQUIRE(packet->GetCaptureAtUs() == std::nullopt);

		packet->SetPayloadType(100);
		packet->SetMarker(true);
		packet->SetSequenceNumber(12345);
		packet->SetTimestamp(987654321);
		packet->SetSsrc(1234567890);
		packet->SetCaptureAtUs(99998888);

		REQUIRE(packet->GetCaptureAtUs() == 99998888);
		REQUIRE(packet->IsRtx() == false);
		REQUIRE(packet->GetMediaSsrc() == 1234567890);

		std::vector<RTC::RTP::Packet::Extension> extensions;

		// Extensions:
		//
		// Using One-Byte extensions:
		// - Header extension value length: 1 + 1 + 1 + 2 + 1 + 3 = 9 => 12 (padded)
		// - Header extension length: 4 + 12 = 16
		//
		// Using Two-Byte extensions:
		// - Header extension value length: 2 + 1 + 2 + 2 + 2 + 3 = 12
		// - Header extension length: 4 + 12 = 16
		//
		// Extension id 1.
		rtpCommon::DataBuffer[0] = 11;
		// Extension id 2.
		rtpCommon::DataBuffer[1] = 22;
		rtpCommon::DataBuffer[2] = 0xAA;
		// Extension id 14.
		rtpCommon::DataBuffer[3] = 14;
		rtpCommon::DataBuffer[4] = 0xBB;
		rtpCommon::DataBuffer[5] = 0xCC;

		extensions.emplace_back(
		  /*type*/ RTC::RTP::Types::RtpHeaderExtensionUriType::MID,
		  /*id*/ 1,
		  /*len*/ 1,
		  /*value*/ rtpCommon::DataBuffer + 0);

		extensions.emplace_back(
		  /*type*/ RTC::RTP::Types::RtpHeaderExtensionUriType::RTP_STREAM_ID,
		  /*id*/ 2,
		  /*len*/ 2,
		  /*value*/ rtpCommon::DataBuffer + 1);

		extensions.emplace_back(
		  /*type*/ RTC::RTP::Types::RtpHeaderExtensionUriType::REPAIRED_RTP_STREAM_ID,
		  /*id*/ 14,
		  /*len*/ 3,
		  /*value*/ rtpCommon::DataBuffer + 3);

		// Add One-Byte extensions.
		REQUIRE(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::OneByte, extensions) == true);

		packet->SetPayload(rtpCommon::DataBuffer, 10);
		packet->PadTo4Bytes(); // payload + padding = 12.

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::FactoryBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::FactoryBuffer),
		  /*length*/ RTC::RTP::Packet::FixedHeaderMinLength + 16 + 10 + 2,
		  /*payloadType*/ 100,
		  /*hasMarker*/ true,
		  /*seqNumber*/ 12345,
		  /*timestamp*/ 987654321,
		  /*ssrc*/ 1234567890,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 12,
		  /*hasOneByteExtensions*/ true,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 10,
		  /*hasPadding*/ true,
		  /*paddingLength*/ 2);

		const uint8_t* extensionValue;

		uint8_t extensionLen;

		REQUIRE(packet->HasExtension(1) == true);

		extensionValue = packet->GetExtensionValue(1, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[0]);
		REQUIRE(extensionLen == 1);

		REQUIRE(packet->HasExtension(2) == true);

		extensionValue = packet->GetExtensionValue(2, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[1]);
		REQUIRE(extensionValue[1] == rtpCommon::DataBuffer[2]);
		REQUIRE(extensionLen == 2);

		REQUIRE(packet->HasExtension(3) == false);

		REQUIRE(packet->HasExtension(14) == true);

		extensionValue = packet->GetExtensionValue(14, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[3]);
		REQUIRE(extensionValue[1] == rtpCommon::DataBuffer[4]);
		REQUIRE(extensionValue[2] == rtpCommon::DataBuffer[5]);
		REQUIRE(extensionLen == 3);

		REQUIRE(packet->IsPaddedTo4Bytes() == true);

		/* Serialize it. */

		packet->Serialize(rtpCommon::SerializeBuffer, sizeof(rtpCommon::SerializeBuffer));

		std::memset(rtpCommon::FactoryBuffer, 0xAA, sizeof(rtpCommon::FactoryBuffer));

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::SerializeBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::SerializeBuffer),
		  /*length*/ RTC::RTP::Packet::FixedHeaderMinLength + 16 + 10 + 2,
		  /*payloadType*/ 100,
		  /*hasMarker*/ true,
		  /*seqNumber*/ 12345,
		  /*timestamp*/ 987654321,
		  /*ssrc*/ 1234567890,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 12,
		  /*hasOneByteExtensions*/ true,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 10,
		  /*hasPadding*/ true,
		  /*paddingLength*/ 2);

		REQUIRE(packet->HasExtension(1) == true);

		extensionValue = packet->GetExtensionValue(1, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[0]);
		REQUIRE(extensionLen == 1);

		REQUIRE(packet->HasExtension(2) == true);

		extensionValue = packet->GetExtensionValue(2, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[1]);
		REQUIRE(extensionValue[1] == rtpCommon::DataBuffer[2]);
		REQUIRE(extensionLen == 2);

		REQUIRE(packet->HasExtension(3) == false);

		REQUIRE(packet->HasExtension(14) == true);

		extensionValue = packet->GetExtensionValue(14, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[3]);
		REQUIRE(extensionValue[1] == rtpCommon::DataBuffer[4]);
		REQUIRE(extensionValue[2] == rtpCommon::DataBuffer[5]);
		REQUIRE(extensionLen == 3);

		REQUIRE(packet->IsPaddedTo4Bytes() == true);
		REQUIRE(packet->GetCaptureAtUs() == 99998888);

		/* Clone it. */

		packet.reset(packet->Clone(rtpCommon::CloneBuffer, sizeof(rtpCommon::CloneBuffer)));

		std::memset(rtpCommon::SerializeBuffer, 0xAA, sizeof(rtpCommon::SerializeBuffer));

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::CloneBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::CloneBuffer),
		  /*length*/ RTC::RTP::Packet::FixedHeaderMinLength + 16 + 10 + 2,
		  /*payloadType*/ 100,
		  /*hasMarker*/ true,
		  /*seqNumber*/ 12345,
		  /*timestamp*/ 987654321,
		  /*ssrc*/ 1234567890,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 12,
		  /*hasOneByteExtensions*/ true,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 10,
		  /*hasPadding*/ true,
		  /*paddingLength*/ 2);

		REQUIRE(packet->HasExtension(1) == true);

		extensionValue = packet->GetExtensionValue(1, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[0]);
		REQUIRE(extensionLen == 1);

		REQUIRE(packet->HasExtension(2) == true);

		extensionValue = packet->GetExtensionValue(2, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[1]);
		REQUIRE(extensionValue[1] == rtpCommon::DataBuffer[2]);
		REQUIRE(extensionLen == 2);

		REQUIRE(packet->HasExtension(3) == false);

		REQUIRE(packet->HasExtension(14) == true);

		extensionValue = packet->GetExtensionValue(14, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[3]);
		REQUIRE(extensionValue[1] == rtpCommon::DataBuffer[4]);
		REQUIRE(extensionValue[2] == rtpCommon::DataBuffer[5]);
		REQUIRE(extensionLen == 3);

		REQUIRE(packet->IsPaddedTo4Bytes() == true);
		REQUIRE(packet->GetCaptureAtUs() == 99998888);

		/* Set payload. */

		packet->SetPayload(rtpCommon::DataBuffer, 1);

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::CloneBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::CloneBuffer),
		  /*length*/ RTC::RTP::Packet::FixedHeaderMinLength + 16 + 1,
		  /*payloadType*/ 100,
		  /*hasMarker*/ true,
		  /*seqNumber*/ 12345,
		  /*timestamp*/ 987654321,
		  /*ssrc*/ 1234567890,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 12,
		  /*hasOneByteExtensions*/ true,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 1,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		REQUIRE(packet->HasExtension(1) == true);

		extensionValue = packet->GetExtensionValue(1, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[0]);
		REQUIRE(extensionLen == 1);

		REQUIRE(packet->HasExtension(2) == true);

		extensionValue = packet->GetExtensionValue(2, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[1]);
		REQUIRE(extensionValue[1] == rtpCommon::DataBuffer[2]);
		REQUIRE(extensionLen == 2);

		REQUIRE(packet->HasExtension(3) == false);

		REQUIRE(packet->HasExtension(14) == true);

		extensionValue = packet->GetExtensionValue(14, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[3]);
		REQUIRE(extensionValue[1] == rtpCommon::DataBuffer[4]);
		REQUIRE(extensionValue[2] == rtpCommon::DataBuffer[5]);
		REQUIRE(extensionLen == 3);

		REQUIRE(
		  helpers::AreBuffersEqual(
		    packet->GetPayload(), packet->GetPayloadLength(), rtpCommon::DataBuffer, 1) == true);
		REQUIRE(packet->IsPaddedTo4Bytes() == false);

		/* Pad to 4 bytes. */

		packet->PadTo4Bytes();

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::CloneBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::CloneBuffer),
		  /*length*/ RTC::RTP::Packet::FixedHeaderMinLength + 16 + 1 + 3,
		  /*payloadType*/ 100,
		  /*hasMarker*/ true,
		  /*seqNumber*/ 12345,
		  /*timestamp*/ 987654321,
		  /*ssrc*/ 1234567890,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 12,
		  /*hasOneByteExtensions*/ true,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 1,
		  /*hasPadding*/ true,
		  /*paddingLength*/ 3);

		REQUIRE(packet->HasExtension(1) == true);

		extensionValue = packet->GetExtensionValue(1, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[0]);
		REQUIRE(extensionLen == 1);

		REQUIRE(packet->HasExtension(2) == true);

		extensionValue = packet->GetExtensionValue(2, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[1]);
		REQUIRE(extensionValue[1] == rtpCommon::DataBuffer[2]);
		REQUIRE(extensionLen == 2);

		REQUIRE(packet->HasExtension(3) == false);

		REQUIRE(packet->HasExtension(14) == true);

		extensionValue = packet->GetExtensionValue(14, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[3]);
		REQUIRE(extensionValue[1] == rtpCommon::DataBuffer[4]);
		REQUIRE(extensionValue[2] == rtpCommon::DataBuffer[5]);
		REQUIRE(extensionLen == 3);

		REQUIRE(
		  helpers::AreBuffersEqual(
		    packet->GetPayload(), packet->GetPayloadLength(), rtpCommon::DataBuffer, 1) == true);
		REQUIRE(packet->IsPaddedTo4Bytes() == true);

		/* Remove header extension. */

		packet->RemoveHeaderExtension();

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::CloneBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::CloneBuffer),
		  /*length*/ RTC::RTP::Packet::FixedHeaderMinLength + 1 + 3,
		  /*payloadType*/ 100,
		  /*hasMarker*/ true,
		  /*seqNumber*/ 12345,
		  /*timestamp*/ 987654321,
		  /*ssrc*/ 1234567890,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ false,
		  /*headerExtensionValueLength*/ 0,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 1,
		  /*hasPadding*/ true,
		  /*paddingLength*/ 3);

		REQUIRE(packet->HasExtension(1) == false);
		REQUIRE(packet->HasExtension(2) == false);
		REQUIRE(packet->HasExtension(3) == false);
		REQUIRE(packet->HasExtension(14) == false);

		REQUIRE(
		  helpers::AreBuffersEqual(
		    packet->GetPayload(), packet->GetPayloadLength(), rtpCommon::DataBuffer, 1) == true);
		REQUIRE(packet->IsPaddedTo4Bytes() == true);

		// Add Two-Byte extensions.
		REQUIRE(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::TwoByte, extensions) == true);

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::CloneBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::CloneBuffer),
		  /*length*/ RTC::RTP::Packet::FixedHeaderMinLength + 16 + 1 + 3,
		  /*payloadType*/ 100,
		  /*hasMarker*/ true,
		  /*seqNumber*/ 12345,
		  /*timestamp*/ 987654321,
		  /*ssrc*/ 1234567890,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 12,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ true,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 1,
		  /*hasPadding*/ true,
		  /*paddingLength*/ 3);

		REQUIRE(packet->HasExtension(1) == true);

		extensionValue = packet->GetExtensionValue(1, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[0]);
		REQUIRE(extensionLen == 1);

		REQUIRE(packet->HasExtension(2) == true);

		extensionValue = packet->GetExtensionValue(2, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[1]);
		REQUIRE(extensionValue[1] == rtpCommon::DataBuffer[2]);
		REQUIRE(extensionLen == 2);

		REQUIRE(packet->HasExtension(3) == false);

		REQUIRE(packet->HasExtension(14) == true);

		extensionValue = packet->GetExtensionValue(14, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[3]);
		REQUIRE(extensionValue[1] == rtpCommon::DataBuffer[4]);
		REQUIRE(extensionValue[2] == rtpCommon::DataBuffer[5]);
		REQUIRE(extensionLen == 3);

		REQUIRE(
		  helpers::AreBuffersEqual(
		    packet->GetPayload(), packet->GetPayloadLength(), rtpCommon::DataBuffer, 1) == true);
		REQUIRE(packet->IsPaddedTo4Bytes() == true);
	}

	SECTION("Packet::SetExtensions() with ExtensionsForm::Auto selects best type")
	{
		const std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Factory(
			rtpCommon::FactoryBuffer, sizeof(rtpCommon::FactoryBuffer)) };

		std::vector<RTC::RTP::Packet::Extension> extensions;

		// Can fit into One-Byte type extensions.
		extensions.assign(
		  {
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::MID,           1,  1,  rtpCommon::DataBuffer },
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::RTP_STREAM_ID, 14, 16, rtpCommon::DataBuffer }
    });

		REQUIRE(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::Auto, extensions) == true);
		REQUIRE(packet->HasOneByteExtensions());

		// Requires Two-Byte type extensions due to id > 14.
		extensions.assign(
		  {
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::ABS_SEND_TIME, 15, 2, rtpCommon::DataBuffer }
    });

		REQUIRE(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::Auto, extensions) == true);
		REQUIRE(packet->HasTwoByteExtensions());

		// Requires Two-Byte type extensions due to length 0.
		extensions.assign(
		  {
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::REPAIRED_RTP_STREAM_ID,
				 1, 0,
				 rtpCommon::DataBuffer }
    });

		REQUIRE(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::Auto, extensions) == true);
		REQUIRE(packet->HasTwoByteExtensions());

		// Requires Two-Byte type extensions due to length > 16.
		extensions.assign(
		  {
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::ABS_CAPTURE_TIME, 1, 17, rtpCommon::DataBuffer }
    });

		REQUIRE(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::Auto, extensions) == true);
		REQUIRE(packet->HasTwoByteExtensions());
	}

	SECTION("Packet::SetExtensions() with supported extensions succeeds")
	{
		const std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Factory(
			rtpCommon::FactoryBuffer, sizeof(rtpCommon::FactoryBuffer)) };
		const uint32_t absSendtime{ 12345678 };
		const uint16_t wideSeqNumber{ 5555 };
		const uint64_t absCaptureTimestamp{ 0x83AA7E8000000000 };
		const std::string mid{ "mid-€1" };
		const std::string rid{ "r1-ß" };

		std::vector<RTC::RTP::Packet::Extension> extensions;
		uint8_t absSendtimeValue[100]{};
		uint8_t wideSeqNumberValue[100]{};
		uint8_t absCaptureTimeValue[100]{};

		Utils::Byte::Set3Bytes(absSendtimeValue, 0, absSendtime);
		Utils::Byte::Set2Bytes(wideSeqNumberValue, 0, wideSeqNumber);
		Utils::Byte::Set8Bytes(absCaptureTimeValue, 0, absCaptureTimestamp);

		// clang-format off
		extensions.assign(
			{
				{
					RTC::RTP::Types::RtpHeaderExtensionUriType::MID,
					1,
					static_cast<uint8_t>(mid.size()),
					reinterpret_cast<const uint8_t*>(mid.data())
				},
				{
					RTC::RTP::Types::RtpHeaderExtensionUriType::RTP_STREAM_ID,
					2,
					static_cast<uint8_t>(rid.size()),
					reinterpret_cast<const uint8_t*>(rid.data())
				},
				{
					RTC::RTP::Types::RtpHeaderExtensionUriType::ABS_SEND_TIME,
					3,
					3,
					absSendtimeValue
				},
				{
					RTC::RTP::Types::RtpHeaderExtensionUriType::TRANSPORT_WIDE_CC_01,
					4,
					2,
					wideSeqNumberValue
				},
				{
					RTC::RTP::Types::RtpHeaderExtensionUriType::ABS_CAPTURE_TIME,
					5,
					8,
					absCaptureTimeValue
				}
			}
		);
		// clang-format on

		REQUIRE(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::OneByte, extensions) == true);

		REQUIRE(packet->HasOneByteExtensions());

		std::string readMid;
		std::string readRid;
		uint32_t readAbsSendtime;
		uint16_t readWideSeqNumber;
		uint64_t readAbsCaptureTimestamp;
		int64_t readEstimatedCaptureClockOffset;

		REQUIRE(packet->ReadMid(readMid));
		REQUIRE(readMid == mid);
		REQUIRE(packet->ReadRid(readRid));
		REQUIRE(readRid == rid);
		REQUIRE(packet->ReadAbsSendTime(readAbsSendtime));
		REQUIRE(readAbsSendtime == absSendtime);
		REQUIRE(packet->ReadTransportWideCc01(readWideSeqNumber));
		REQUIRE(readWideSeqNumber == wideSeqNumber);
		REQUIRE(packet->ReadAbsCaptureTime(readAbsCaptureTimestamp, readEstimatedCaptureClockOffset));
		REQUIRE(readAbsCaptureTimestamp == absCaptureTimestamp);

		const std::string newMid{ "mid-®2" };
		const int64_t newAbsSendtimeUs{ 999999250 };
		const uint16_t newWideSeqNumber{ 5556 };
		const uint64_t newAbsCaptureTimestamp{ 0x83AA7E8100000000 };

		REQUIRE(packet->UpdateMid(newMid));
		REQUIRE(packet->UpdateAbsSendTime(Utils::Time::TimeUsToAbsSendTime(newAbsSendtimeUs)));
		REQUIRE(packet->UpdateTransportWideCc01(newWideSeqNumber));
		REQUIRE(packet->UpdateAbsCaptureTime(newAbsCaptureTimestamp));

		REQUIRE(packet->ReadMid(readMid));
		REQUIRE(readMid == newMid);
		REQUIRE(packet->ReadRid(readRid));
		REQUIRE(readRid == rid);
		REQUIRE(packet->ReadAbsSendTime(readAbsSendtime));
		REQUIRE(readAbsSendtime == Utils::Time::TimeUsToAbsSendTime(newAbsSendtimeUs));
		REQUIRE(packet->ReadTransportWideCc01(readWideSeqNumber));
		REQUIRE(readWideSeqNumber == newWideSeqNumber);
		REQUIRE(packet->ReadAbsCaptureTime(readAbsCaptureTimestamp, readEstimatedCaptureClockOffset));
		REQUIRE(readAbsCaptureTimestamp == newAbsCaptureTimestamp);

		const std::unique_ptr<RTC::RTP::Packet> packet2{ RTC::RTP::Packet::Parse(
			packet->GetBuffer(), packet->GetLength()) };

		REQUIRE(packet2);
		REQUIRE(packet2->Validate(/*storeExtensions*/ false));

		packet2->Serialize(rtpCommon::SerializeBuffer, sizeof(rtpCommon::SerializeBuffer));

		const RTC::RTP::Types::ExtensionMapping extensionMapping{
			.mid = 1, .rid = 2, .absSendTime = 3, .transportWideCc01 = 4
		};

		packet2->SetExtensionMapping(extensionMapping);

		REQUIRE(packet2->HasOneByteExtensions());
		REQUIRE(packet2->ReadMid(readMid));
		REQUIRE(readMid == newMid);
		REQUIRE(packet2->ReadRid(readRid));
		REQUIRE(readRid == rid);
		REQUIRE(packet2->ReadAbsSendTime(readAbsSendtime));
		REQUIRE(readAbsSendtime == Utils::Time::TimeUsToAbsSendTime(newAbsSendtimeUs));
		REQUIRE(packet2->ReadTransportWideCc01(readWideSeqNumber));
		REQUIRE(readWideSeqNumber == newWideSeqNumber);
	}

	SECTION("Packet::ReadRid() and Packet::ReadRrid() read the RID and RRID extensions")
	{
		const RTC::RTP::Types::ExtensionMapping extensionMapping{ .rid = 1, .rrid = 2 };
		const std::string rid{ "r1" };
		const std::string rrid{ "r2" };

		std::string readRid;
		std::string readRrid;

		// Packet with just the RID extension.
		const std::unique_ptr<RTC::RTP::Packet> ridPacket{ RTC::RTP::Packet::Factory(
			rtpCommon::FactoryBuffer, sizeof(rtpCommon::FactoryBuffer)) };

		// clang-format off
		const std::vector<RTC::RTP::Packet::Extension> ridExtensions
		{
			{
				RTC::RTP::Types::RtpHeaderExtensionUriType::RTP_STREAM_ID,
				extensionMapping.rid,
				static_cast<uint8_t>(rid.size()),
				reinterpret_cast<const uint8_t*>(rid.data())
			}
		};
		// clang-format on

		REQUIRE(ridPacket->SetExtensions(RTC::RTP::Packet::ExtensionsForm::OneByte, ridExtensions));

		const std::unique_ptr<RTC::RTP::Packet> parsedRidPacket{ RTC::RTP::Packet::Parse(
			ridPacket->GetBuffer(), ridPacket->GetLength()) };

		REQUIRE(parsedRidPacket);

		parsedRidPacket->SetExtensionMapping(extensionMapping);

		REQUIRE(parsedRidPacket->ReadRid(readRid));
		REQUIRE(readRid == rid);
		REQUIRE(!parsedRidPacket->ReadRrid(readRrid));

		// Packet with just the RRID extension, as a RTX packet carries.
		const std::unique_ptr<RTC::RTP::Packet> rridPacket{ RTC::RTP::Packet::Factory(
			rtpCommon::CloneBuffer, sizeof(rtpCommon::CloneBuffer)) };

		// clang-format off
		const std::vector<RTC::RTP::Packet::Extension> rridExtensions
		{
			{
				RTC::RTP::Types::RtpHeaderExtensionUriType::REPAIRED_RTP_STREAM_ID,
				extensionMapping.rrid,
				static_cast<uint8_t>(rrid.size()),
				reinterpret_cast<const uint8_t*>(rrid.data())
			}
		};
		// clang-format on

		REQUIRE(rridPacket->SetExtensions(RTC::RTP::Packet::ExtensionsForm::OneByte, rridExtensions));

		const std::unique_ptr<RTC::RTP::Packet> parsedRridPacket{ RTC::RTP::Packet::Parse(
			rridPacket->GetBuffer(), rridPacket->GetLength()) };

		REQUIRE(parsedRridPacket);

		parsedRridPacket->SetExtensionMapping(extensionMapping);

		readRid.clear();
		readRrid.clear();

		// `ReadRid()` falls back to the RRID extension.
		REQUIRE(parsedRridPacket->ReadRid(readRid));
		REQUIRE(readRid == rrid);
		REQUIRE(parsedRridPacket->ReadRrid(readRrid));
		REQUIRE(readRrid == rrid);
	}

	SECTION("Packet::SetExtensions() fails if wrong extensions are given")
	{
		const std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Factory(
			rtpCommon::FactoryBuffer, sizeof(rtpCommon::FactoryBuffer)) };

		packet->SetPayload(rtpCommon::DataBuffer, 10);
		packet->PadTo4Bytes();

		const uint8_t* const d = rtpCommon::DataBuffer;

		std::vector<RTC::RTP::Packet::Extension> extensions;

		// Invalid extension id 0.
		extensions.assign(
		  {
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::MID,           0, 4, d },
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::RTP_STREAM_ID, 1, 1, d }
    });

		REQUIRE_THROWS_AS(
		  packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::OneByte, extensions),
		  MediaSoupTypeError);
		REQUIRE_THROWS_AS(
		  packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::TwoByte, extensions),
		  MediaSoupTypeError);

		// Invalid extension id > 14 in One-Byte.
		extensions.assign(
		  {
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::VIDEO_ORIENTATION, 15, 2, d },
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::MID,               6,  6, d },
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::SSRC_AUDIO_LEVEL,  7,  7, d }
    });

		REQUIRE_THROWS_AS(
		  packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::OneByte, extensions),
		  MediaSoupTypeError);
		REQUIRE_NOTHROW(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::TwoByte, extensions));

		// Invalid extension length 0 in One-Byte.
		extensions.assign(
		  {
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::MID,                    3, 0, d },
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::REPAIRED_RTP_STREAM_ID, 6, 6, d },
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::RTP_STREAM_ID,          7, 7, d },
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::SSRC_AUDIO_LEVEL,       8, 8, d }
    });

		REQUIRE_THROWS_AS(
		  packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::OneByte, extensions),
		  MediaSoupTypeError);
		REQUIRE_NOTHROW(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::TwoByte, extensions));

		// Invalid extension length > 16 in One-Byte.
		extensions.assign(
		  {
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::MEDIASOUP_PACKET_ID,   3,   17, d },
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::MID,                   6,   6,  d },
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::VIDEO_ORIENTATION,     7,   7,  d },
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::DEPENDENCY_DESCRIPTOR, 8,   8,  d },
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::PLAYOUT_DELAY,         9,   9,  d },
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::ABS_CAPTURE_TIME,      100, 10, d }
    });

		REQUIRE_THROWS_AS(
		  packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::OneByte, extensions),
		  MediaSoupTypeError);
		REQUIRE_NOTHROW(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::TwoByte, extensions));

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::FactoryBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::FactoryBuffer),
		  /*length*/ RTC::RTP::Packet::FixedHeaderMinLength + 4 + 72 + 10 + 2,
		  /*payloadType*/ 0,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 0,
		  /*timestamp*/ 0,
		  /*ssrc*/ 0,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 72,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ true,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 10,
		  /*hasPadding*/ true,
		  /*paddingLength*/ 2);

		const uint8_t* extensionValue;

		uint8_t extensionLen;

		REQUIRE(packet->HasExtension(3) == true);

		extensionValue = packet->GetExtensionValue(3, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[0]);
		REQUIRE(extensionLen == 17);

		REQUIRE(packet->HasExtension(1) == false);

		REQUIRE(packet->HasExtension(6) == true);

		extensionValue = packet->GetExtensionValue(6, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[0]);
		REQUIRE(extensionLen == 6);

		REQUIRE(packet->HasExtension(7) == true);

		extensionValue = packet->GetExtensionValue(7, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[0]);
		REQUIRE(extensionLen == 7);

		REQUIRE(packet->HasExtension(8) == true);

		extensionValue = packet->GetExtensionValue(8, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[0]);
		REQUIRE(extensionLen == 8);

		REQUIRE(packet->HasExtension(9) == true);

		extensionValue = packet->GetExtensionValue(9, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[0]);
		REQUIRE(extensionLen == 9);

		REQUIRE(packet->HasExtension(100) == true);

		extensionValue = packet->GetExtensionValue(100, extensionLen);

		REQUIRE(extensionValue[0] == rtpCommon::DataBuffer[0]);
		REQUIRE(extensionLen == 10);

		REQUIRE(packet->HasExtension(101) == false);

		REQUIRE(
		  helpers::AreBuffersEqual(
		    packet->GetPayload(), packet->GetPayloadLength(), rtpCommon::DataBuffer, 10) == true);
		REQUIRE(packet->IsPaddedTo4Bytes() == true);
	}

	SECTION("Packet::SetExtensions() does not truncate the payload shift")
	{
		// A received packet whose header extension is larger than 32 KB, re-written
		// with a small extension set (as `Producer::MangleRtpPacket()` does on every
		// inbound packet), must shrink correctly. Storing the shift in an `int16_t`
		// wraps the (large negative) size delta to a large positive value, so the
		// packet would not fit in its buffer and the extensions would not be set.
		constexpr size_t ExtensionValueLength{ 40000 };
		constexpr size_t PayloadLength{ 8 };
		constexpr size_t PacketLength{ 12 + 4 + ExtensionValueLength + PayloadLength };

		auto* const buffer = rtpCommon::FactoryBuffer;

		buffer[0] = 0b10010000; // Version 2, extension flag set.
		buffer[1] = 0b00000000; // Payload type 0, no marker.
		buffer[2] = 0x00;
		buffer[3] = 0x01;                                       // Sequence number.
		buffer[8] = buffer[9] = buffer[10] = buffer[11] = 0x01; // SSRC.

		// One-Byte header extension profile (0xBEDE) and its length in 32-bit words,
		// with an all-padding (zeroed) value.
		Utils::Byte::Set2Bytes(buffer, 12, 0xBEDE);
		Utils::Byte::Set2Bytes(buffer, 14, static_cast<uint16_t>(ExtensionValueLength / 4));
		std::memset(buffer + 16, 0, ExtensionValueLength);

		const std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Parse(
			buffer, PacketLength, sizeof(rtpCommon::FactoryBuffer)) };

		REQUIRE(packet);
		REQUIRE(packet->HasOneByteExtensions());

		std::vector<RTC::RTP::Packet::Extension> extensions;

		extensions.emplace_back(
		  RTC::RTP::Types::RtpHeaderExtensionUriType::MID, 1, 4, rtpCommon::DataBuffer);
		extensions.emplace_back(
		  RTC::RTP::Types::RtpHeaderExtensionUriType::RTP_STREAM_ID, 2, 4, rtpCommon::DataBuffer + 4);

		// Must shrink the packet.
		REQUIRE(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::OneByte, extensions) == true);

		// New length: 12 (fixed header) + 4 (ext header) + 12 (two 5-byte One-Byte
		// elements padded to 4) + 8 (payload) = 36.
		REQUIRE(packet->GetLength() == 36);
	}

	SECTION("Packet::SetExtensions() with ExtensionsForm::Auto accepts a zero length extension")
	{
		// A received packet with a Two-Byte header extension with a single
		// extension (id 2) whose value has length 0, which RFC 8285 allows.
		// clang-format off
		alignas(4) const uint8_t receivedBuffer[] =
		{
			0x90, 0x6F, 0x00, 0x01, // Version 2, extension flag set, payload type 111, sequence number 1.
			0x00, 0x00, 0x00, 0x01, // Timestamp.
			0x00, 0x00, 0x00, 0x01, // SSRC.
			0x10, 0x00, 0x00, 0x01, // Two-Byte header extension, length 1 (4 bytes).
			0x02, 0x00, 0x00, 0x00, // Extension id 2 with length 0, then padding.
			0x11, 0x22, 0x33, 0x44 // Payload.
		};
		// clang-format on

		std::memcpy(rtpCommon::FactoryBuffer, receivedBuffer, sizeof(receivedBuffer));

		const std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Parse(
			rtpCommon::FactoryBuffer, sizeof(receivedBuffer), sizeof(rtpCommon::FactoryBuffer)) };

		REQUIRE(packet);
		REQUIRE(packet->HasTwoByteExtensions() == true);

		uint8_t extenLen;

		const uint8_t* const extenValue = packet->GetExtensionValue(2, extenLen);

		REQUIRE(extenValue);
		REQUIRE(extenLen == 0);

		// Rewrite the extensions as a Producer does on every received packet: a MID
		// plus the received extension, copied as it came. A One-Byte extension
		// cannot have length 0, so this must use Two-Byte extensions.
		const uint8_t mid[]{ 'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h' };

		uint8_t audioLevel[16];
		std::vector<RTC::RTP::Packet::Extension> extensions;

		std::memcpy(audioLevel, extenValue, extenLen);

		extensions.emplace_back(
		  RTC::RTP::Types::RtpHeaderExtensionUriType::MID, 1, static_cast<uint8_t>(sizeof(mid)), mid);
		extensions.emplace_back(
		  RTC::RTP::Types::RtpHeaderExtensionUriType::SSRC_AUDIO_LEVEL, 2, extenLen, audioLevel);

		REQUIRE(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::Auto, extensions) == true);

		REQUIRE(packet->HasTwoByteExtensions() == true);
		REQUIRE(packet->HasExtension(1) == true);
		REQUIRE(packet->HasExtension(2) == true);
		REQUIRE(packet->GetExtensionValue(2, extenLen) != nullptr);
		REQUIRE(extenLen == 0);
		REQUIRE(packet->GetPayloadLength() == 4);
	}

	SECTION("Packet::SetExtensions() fails without modifying the packet if it does not fit")
	{
		// 12 (fixed header) + 10 (payload) = 22 bytes. Setting the extensions needs
		// 12 more: 4 (ext header) + 8 (one 5-byte One-Byte element padded to 4).
		// So a buffer of 33 bytes is one byte short.
		std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Factory(rtpCommon::FactoryBuffer, 33) };

		std::vector<RTC::RTP::Packet::Extension> extensions;

		extensions.emplace_back(
		  RTC::RTP::Types::RtpHeaderExtensionUriType::MID, 1, 4, rtpCommon::DataBuffer);

		packet->SetPayload(rtpCommon::DataBuffer, 10);

		REQUIRE(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::OneByte, extensions) == false);

		REQUIRE(packet->GetLength() == 22);
		REQUIRE(packet->HasHeaderExtension() == false);
		REQUIRE(
		  helpers::AreBuffersEqual(
		    packet->GetPayload(), packet->GetPayloadLength(), rtpCommon::DataBuffer, 10) == true);

		// A buffer of 34 bytes is exactly what it needs.
		packet.reset(RTC::RTP::Packet::Factory(rtpCommon::FactoryBuffer, 34));

		packet->SetPayload(rtpCommon::DataBuffer, 10);

		REQUIRE(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::OneByte, extensions) == true);

		REQUIRE(packet->GetLength() == 34);
		REQUIRE(packet->HasOneByteExtensions() == true);
		REQUIRE(packet->HasExtension(1) == true);

		// Two Two-Byte elements of 6 bytes take 12 bytes, 4 more than the current
		// header extension value, so they do not fit and the One-Byte extensions
		// already in the packet must remain untouched.
		extensions.emplace_back(
		  RTC::RTP::Types::RtpHeaderExtensionUriType::RTP_STREAM_ID, 2, 4, rtpCommon::DataBuffer + 4);

		REQUIRE(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::TwoByte, extensions) == false);

		REQUIRE(packet->GetLength() == 34);
		REQUIRE(packet->HasOneByteExtensions() == true);
		REQUIRE(packet->HasTwoByteExtensions() == false);
		REQUIRE(packet->HasExtension(1) == true);
		REQUIRE(packet->HasExtension(2) == false);

		uint8_t extensionLen;

		const uint8_t* const extensionValue = packet->GetExtensionValue(1, extensionLen);

		REQUIRE(extensionLen == 4);
		REQUIRE(helpers::AreBuffersEqual(extensionValue, extensionLen, rtpCommon::DataBuffer, 4) == true);
		REQUIRE(
		  helpers::AreBuffersEqual(
		    packet->GetPayload(), packet->GetPayloadLength(), rtpCommon::DataBuffer, 10) == true);
	}

	SECTION("Packet::SetPayload(), Packet::SetPayloadLength() and Packet::RemovePayload() succeed")
	{
		const std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Factory(
			rtpCommon::FactoryBuffer, sizeof(rtpCommon::FactoryBuffer)) };

		// clang-format off
		const uint8_t payload[] =
		{
			0x11, 0x22, 0x33, 0x44,
			0x55, 0x66, 0x77, 0x88,
			0x99, 0xAA
		};
		// clang-format on

		/* Set payload. */

		packet->SetPayload(payload, 10);
		packet->PadTo4Bytes();

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::FactoryBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::FactoryBuffer),
		  /*length*/ RTC::RTP::Packet::FixedHeaderMinLength + 10 + 2,
		  /*payloadType*/ 0,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 0,
		  /*timestamp*/ 0,
		  /*ssrc*/ 0,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ false,
		  /*headerExtensionValueLength*/ 0,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 10,
		  /*hasPadding*/ true,
		  /*paddingLength*/ 2);

		/* Set payload length. */

		packet->SetPayloadLength(501);

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::FactoryBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::FactoryBuffer),
		  /*length*/ RTC::RTP::Packet::FixedHeaderMinLength + 501,
		  /*payloadType*/ 0,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 0,
		  /*timestamp*/ 0,
		  /*ssrc*/ 0,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ false,
		  /*headerExtensionValueLength*/ 0,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 501,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		/* Remove payload. */

		// This method removes padding.
		packet->RemovePayload();

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::FactoryBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::FactoryBuffer),
		  /*length*/ RTC::RTP::Packet::FixedHeaderMinLength,
		  /*payloadType*/ 0,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 0,
		  /*timestamp*/ 0,
		  /*ssrc*/ 0,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ false,
		  /*headerExtensionValueLength*/ 0,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ false,
		  /*payloadLength*/ 0,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		// Invalid arguments.
		REQUIRE_THROWS_AS(packet->SetPayload(nullptr, 2), MediaSoupTypeError);
	}

	SECTION("Packet::ShiftPayload() succeeds")
	{
		const std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Factory(
			rtpCommon::FactoryBuffer, sizeof(rtpCommon::FactoryBuffer)) };

		packet->SetSsrc(12344321);

		// clang-format off
		const uint8_t payload[] =
		{
			0x11, 0x22, 0x33, 0x44,
			0x55, 0x66, 0x77, 0x88,
			0x99, 0xAA
		};
		// clang-format on

		packet->SetPayload(payload, 10);
		packet->PadTo4Bytes();

		std::vector<RTC::RTP::Packet::Extension> extensions;

		// One-Byte extensions:
		// - Header extension value length: 1 + 1 + 1 + 2 + 1 + 3 = 9 => 12 (padded)
		// - Header extension length: 4 + 12 = 16
		//
		// clang-format off
		const uint8_t extension1[] =
		{
			0x12
		};
		const uint8_t extension2[] =
		{
			0x34, 0x56
		};
		const uint8_t extension3[] =
		{
			0x78, 0x9A, 0xBC
		};
		// clang-format on

		extensions.assign(
		  {
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::MID,                  1, 1, extension1 },
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::ABS_SEND_TIME,        2, 2, extension2 },
		    { RTC::RTP::Types::RtpHeaderExtensionUriType::TRANSPORT_WIDE_CC_01, 3, 3, extension3 }
    });

		REQUIRE(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::OneByte, extensions) == true);

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::FactoryBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::FactoryBuffer),
		  /*length*/ RTC::RTP::Packet::FixedHeaderMinLength + 16 + 10 + 2,
		  /*payloadType*/ 0,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 0,
		  /*timestamp*/ 0,
		  /*ssrc*/ 12344321,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 12,
		  /*hasOneByteExtensions*/ true,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 10,
		  /*hasPadding*/ true,
		  /*paddingLength*/ 2);

		const uint8_t* extensionValue;

		uint8_t extensionLen;

		REQUIRE(packet->HasExtension(1) == true);

		extensionValue = packet->GetExtensionValue(1, extensionLen);

		REQUIRE(helpers::AreBuffersEqual(extensionValue, extensionLen, extension1, 1) == true);
		REQUIRE(extensionLen == 1);

		REQUIRE(packet->HasExtension(2) == true);

		extensionValue = packet->GetExtensionValue(2, extensionLen);

		REQUIRE(helpers::AreBuffersEqual(extensionValue, extensionLen, extension2, 2) == true);
		REQUIRE(extensionLen == 2);

		REQUIRE(packet->HasExtension(3) == true);

		extensionValue = packet->GetExtensionValue(3, extensionLen);

		REQUIRE(helpers::AreBuffersEqual(extensionValue, extensionLen, extension3, 3) == true);
		REQUIRE(extensionLen == 3);

		REQUIRE(
		  helpers::AreBuffersEqual(packet->GetPayload(), packet->GetPayloadLength(), payload, 10) == true);
		REQUIRE(packet->IsPaddedTo4Bytes() == true);

		/* Shift payload. */

		// This method removes padding.
		REQUIRE(packet->ShiftPayload(/*payloadOffset*/ 2, /*delta*/ 1));

		// Fill the new byte in the payload with 0XFF.
		packet->GetPayload()[2] = 0xFF;

		// clang-format off
		const uint8_t shiftedPayload[] =
		{
			0x11, 0x22, 0xFF, 0x33,
			0x44, 0x55, 0x66, 0x77,
			0x88, 0x99, 0xAA
		};
		// clang-format on

		REQUIRE(packet->Validate(/*storeExtensions*/ false));

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::FactoryBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::FactoryBuffer),
		  /*length*/ RTC::RTP::Packet::FixedHeaderMinLength + 16 + 10 + 1,
		  /*payloadType*/ 0,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 0,
		  /*timestamp*/ 0,
		  /*ssrc*/ 12344321,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 12,
		  /*hasOneByteExtensions*/ true,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 11,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		REQUIRE(packet->HasExtension(1) == true);

		extensionValue = packet->GetExtensionValue(1, extensionLen);

		REQUIRE(helpers::AreBuffersEqual(extensionValue, extensionLen, extension1, 1) == true);
		REQUIRE(extensionLen == 1);

		REQUIRE(packet->HasExtension(2) == true);

		extensionValue = packet->GetExtensionValue(2, extensionLen);

		REQUIRE(helpers::AreBuffersEqual(extensionValue, extensionLen, extension2, 2) == true);
		REQUIRE(extensionLen == 2);

		REQUIRE(packet->HasExtension(3) == true);

		extensionValue = packet->GetExtensionValue(3, extensionLen);

		REQUIRE(helpers::AreBuffersEqual(extensionValue, extensionLen, extension3, 3) == true);
		REQUIRE(extensionLen == 3);

		REQUIRE(
		  helpers::AreBuffersEqual(
		    packet->GetPayload(), packet->GetPayloadLength(), shiftedPayload, 11) == true);
		REQUIRE(packet->IsPaddedTo4Bytes() == false);

		// Reset the payload and padding.
		packet->SetPayload(payload, 10);
		packet->PadTo4Bytes();

		/* Unshift payload. */

		// This method removes padding.
		REQUIRE(packet->ShiftPayload(/*payloadOffset*/ 4, /*delta*/ -2));

		// clang-format off
		const uint8_t unshiftedPayload[] =
		{
			0x11, 0x22, 0x33, 0x44,
			0x77, 0x88, 0x99, 0xAA
		};
		// clang-format on

		REQUIRE(packet->Validate(/*storeExtensions*/ false));

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::FactoryBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::FactoryBuffer),
		  /*length*/ RTC::RTP::Packet::FixedHeaderMinLength + 16 + 10 - 2,
		  /*payloadType*/ 0,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 0,
		  /*timestamp*/ 0,
		  /*ssrc*/ 12344321,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ true,
		  /*headerExtensionValueLength*/ 12,
		  /*hasOneByteExtensions*/ true,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 8,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		REQUIRE(packet->HasExtension(1) == true);

		extensionValue = packet->GetExtensionValue(1, extensionLen);

		REQUIRE(helpers::AreBuffersEqual(extensionValue, extensionLen, extension1, 1) == true);
		REQUIRE(extensionLen == 1);

		REQUIRE(packet->HasExtension(2) == true);

		extensionValue = packet->GetExtensionValue(2, extensionLen);

		REQUIRE(helpers::AreBuffersEqual(extensionValue, extensionLen, extension2, 2) == true);
		REQUIRE(extensionLen == 2);

		REQUIRE(packet->HasExtension(3) == true);

		extensionValue = packet->GetExtensionValue(3, extensionLen);

		REQUIRE(helpers::AreBuffersEqual(extensionValue, extensionLen, extension3, 3) == true);
		REQUIRE(extensionLen == 3);

		REQUIRE(
		  helpers::AreBuffersEqual(
		    packet->GetPayload(), packet->GetPayloadLength(), unshiftedPayload, 8) == true);
		REQUIRE(packet->IsPaddedTo4Bytes() == true);

		// Reset the payload and padding.
		packet->SetPayload(payload, 10);
		packet->PadTo4Bytes();

		/* Shift and unshift (undo). */

		REQUIRE(packet->ShiftPayload(/*payloadOffset*/ 3, /*delta*/ 5));
		REQUIRE(packet->ShiftPayload(/*payloadOffset*/ 3, /*delta*/ -5));

		REQUIRE(
		  helpers::AreBuffersEqual(packet->GetPayload(), packet->GetPayloadLength(), payload, 10) == true);
	}

	SECTION("Packet::ShiftPayload() fails if wrong values are given")
	{
		const std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Factory(
			rtpCommon::FactoryBuffer, sizeof(rtpCommon::FactoryBuffer)) };

		// clang-format off
		const uint8_t payload[] =
		{
			0x11, 0x22, 0x33, 0x44,
			0x55, 0x66, 0x77, 0x88,
			0x99, 0xAA
		};
		// clang-format on

		packet->SetPayload(payload, 10);
		packet->PadTo4Bytes();

		const auto paddingLength = packet->GetPaddingLength();

		REQUIRE(paddingLength > 0);

		// `payloadOffset` higher or equal than payload length.
		REQUIRE(!packet->ShiftPayload(/*payloadOffset*/ 10, /*delta*/ 2));

		// `delta` too big.
		REQUIRE(!packet->ShiftPayload(/*payloadOffset*/ 2, /*delta*/ -9));

		// New computed payload length too big.
		REQUIRE(!packet->ShiftPayload(/*payloadOffset*/ 2, /*delta*/ packet->GetBufferLength()));

		// None of them touched the packet, not even to take its padding out.
		REQUIRE(
		  helpers::AreBuffersEqual(packet->GetPayload(), packet->GetPayloadLength(), payload, 10) == true);
		REQUIRE(packet->GetPaddingLength() == paddingLength);
	}

	SECTION("Packet::RtxEncode() and Packet::RtxDecode() succeed")
	{
		const std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Factory(
			rtpCommon::FactoryBuffer, sizeof(rtpCommon::FactoryBuffer)) };

		packet->SetPayloadType(100);
		packet->SetSequenceNumber(12345);
		packet->SetTimestamp(987654321);
		packet->SetSsrc(1234567890);

		// clang-format off
		const uint8_t payload[] =
		{
			0x11, 0x22, 0x33, 0x44,
			0x55, 0x66, 0x77, 0x88,
			0x99, 0xAA
		};
		// clang-format on

		packet->SetPayload(payload, 10);
		packet->PadTo4Bytes();

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::FactoryBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::FactoryBuffer),
		  /*length*/ RTC::RTP::Packet::FixedHeaderMinLength + 10 + 2,
		  /*payloadType*/ 100,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 12345,
		  /*timestamp*/ 987654321,
		  /*ssrc*/ 1234567890,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ false,
		  /*headerExtensionValueLength*/ 0,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 10,
		  /*hasPadding*/ true,
		  /*paddingLength*/ 2);

		REQUIRE(packet->IsPaddedTo4Bytes() == true);

		/* RTX encode. */

		// This method removes padding.
		packet->RtxEncode(/*payloadType*/ 111, /*ssrc*/ 999999, /*seq*/ 666);

		REQUIRE(packet->Validate(/*storeExtensions*/ false));

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::FactoryBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::FactoryBuffer),
		  /*length*/ RTC::RTP::Packet::FixedHeaderMinLength + 10 + 2,
		  /*payloadType*/ 111,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 666,
		  /*timestamp*/ 987654321,
		  /*ssrc*/ 999999,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ false,
		  /*headerExtensionValueLength*/ 0,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 12,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		REQUIRE(packet->IsPaddedTo4Bytes() == true);
		REQUIRE(packet->IsRtx() == true);
		REQUIRE(packet->GetMediaSsrc() == 1234567890);

		// A clone taken while RTX encoded keeps the media SSRC.
		const std::unique_ptr<RTC::RTP::Packet> clonedPacket{ packet->Clone(
			rtpCommon::CloneBuffer, sizeof(rtpCommon::CloneBuffer)) };

		REQUIRE(clonedPacket->GetSsrc() == 999999);
		REQUIRE(clonedPacket->IsRtx() == true);
		REQUIRE(clonedPacket->GetMediaSsrc() == 1234567890);

		/* RTX decode. */

		// This method removes padding.
		packet->RtxDecode(/*payloadType*/ 100, /*ssrc*/ 1234567890);

		REQUIRE(packet->Validate(/*storeExtensions*/ false));

		CHECK_RTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ rtpCommon::FactoryBuffer,
		  /*bufferLength*/ sizeof(rtpCommon::FactoryBuffer),
		  /*length*/ RTC::RTP::Packet::FixedHeaderMinLength + 10,
		  /*payloadType*/ 100,
		  /*hasMarker*/ false,
		  /*seqNumber*/ 12345,
		  /*timestamp*/ 987654321,
		  /*ssrc*/ 1234567890,
		  /*hasCsrcs*/ false,
		  /*hasHeaderExtension*/ false,
		  /*headerExtensionValueLength*/ 0,
		  /*hasOneByteExtensions*/ false,
		  /*hasTwoByteExtensions*/ false,
		  /*hasPayload*/ true,
		  /*payloadLength*/ 10,
		  /*hasPadding*/ false,
		  /*paddingLength*/ 0);

		REQUIRE(packet->IsPaddedTo4Bytes() == false);
		REQUIRE(packet->IsRtx() == false);
		REQUIRE(packet->GetMediaSsrc() == 1234567890);
	}

	SECTION("Packet::RtxDecode() of a packet received as RTX leaves it as not RTX")
	{
		const std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Factory(
			rtpCommon::FactoryBuffer, sizeof(rtpCommon::FactoryBuffer)) };

		// What arrives over RTX: the RTX payload type and SSRC, and the original
		// sequence number at the beginning of the payload.
		packet->SetPayloadType(111);
		packet->SetSequenceNumber(666);
		packet->SetSsrc(999999);

		// clang-format off
		const uint8_t payload[] =
		{
			0x30, 0x39,
			0x11, 0x22, 0x33, 0x44
		};
		// clang-format on

		packet->SetPayload(payload, 6);

		// Nothing in the packet itself says that it is RTX.
		REQUIRE(packet->IsRtx() == false);
		REQUIRE(packet->GetMediaSsrc() == 999999);

		REQUIRE(packet->RtxDecode(/*payloadType*/ 100, /*ssrc*/ 1234567890) == true);

		REQUIRE(packet->GetSsrc() == 1234567890);
		REQUIRE(packet->GetSequenceNumber() == 12345);
		REQUIRE(packet->IsRtx() == false);
		REQUIRE(packet->GetMediaSsrc() == 1234567890);
	}

	SECTION("Packet::RtxEncode() does not write beyond the new packet length")
	{
		const std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Factory(
			rtpCommon::FactoryBuffer, sizeof(rtpCommon::FactoryBuffer)) };

		// clang-format off
		const uint8_t payload[] =
		{
			0x11, 0x22, 0x33, 0x44,
			0x55, 0x66, 0x77, 0x88,
			0x99, 0xAA
		};
		// clang-format on

		packet->SetPayload(payload, 10);

		const auto length = packet->GetLength();

		REQUIRE(length == RTC::RTP::Packet::FixedHeaderMinLength + 10);

		// Bytes that will belong to the packet once RTX encoded, and canary bytes
		// right after them.
		rtpCommon::FactoryBuffer[length]     = 0x55;
		rtpCommon::FactoryBuffer[length + 1] = 0x55;
		rtpCommon::FactoryBuffer[length + 2] = 0xEE;
		rtpCommon::FactoryBuffer[length + 3] = 0xEE;

		packet->RtxEncode(/*payloadType*/ 111, /*ssrc*/ 999999, /*seq*/ 666);

		REQUIRE(packet->GetLength() == length + 2);
		REQUIRE(packet->GetPayloadLength() == 12);
		REQUIRE(rtpCommon::FactoryBuffer[length + 2] == 0xEE);
		REQUIRE(rtpCommon::FactoryBuffer[length + 3] == 0xEE);
		REQUIRE(helpers::AreBuffersEqual(packet->GetPayload() + 2, 10, payload, 10) == true);
	}

	SECTION("Packet::SetBufferReleasedListener() when Packet is destroyed succeeds")
	{
		std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Factory(
			rtpCommon::FactoryBuffer, sizeof(rtpCommon::FactoryBuffer)) };

		REQUIRE(packet);

		bool packetBufferReleased{ false };

		const RTC::Serializable::BufferReleasedListener packetBufferReleasedListener =
		  [&packetBufferReleased](
		    const RTC::Serializable* serializable, const uint8_t* serializableBuffer) -> void
		{
			if (serializable->GetBuffer() == rtpCommon::FactoryBuffer && serializable->GetBuffer() == serializableBuffer)
			{
				packetBufferReleased = true;
			}
		};

		packet->SetBufferReleasedListener(std::addressof(packetBufferReleasedListener));

		// If we destroy the packet it should invoke the listener.
		packet.reset();

		REQUIRE(packetBufferReleased == true);
	}

	SECTION("Packet::SetBufferReleasedListener() when Packet is serialized into another buffer succeeds")
	{
		const std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Factory(
			rtpCommon::FactoryBuffer, sizeof(rtpCommon::FactoryBuffer)) };

		REQUIRE(packet);

		bool packetBufferReleased{ false };

		const RTC::Serializable::BufferReleasedListener packetBufferReleasedListener =
		  [&packetBufferReleased](
		    const RTC::Serializable* serializable, const uint8_t* serializableBuffer) -> void
		{
			if (serializable->GetBuffer() == rtpCommon::FactoryBuffer && serializable->GetBuffer() == serializableBuffer)
			{
				packetBufferReleased = true;
			}
		};

		packet->SetBufferReleasedListener(std::addressof(packetBufferReleasedListener));

		// If we serialize the packet into another buffer it should invoke the
		// listener.
		packet->Serialize(rtpCommon::SerializeBuffer, sizeof(rtpCommon::SerializeBuffer));

		REQUIRE(packetBufferReleased == true);

		// NOTE: We need to unset the buffer released listener because once the
		// `unique_ptr` of the packet gets out of the scope, the packet will be
		// deallocated and will invoke the buffer released listener, which at
		// that time is already out of the scope (its lifetime ended) so it's
		// been destroyed.
		packet->SetBufferReleasedListener(nullptr);
	}

	SECTION("Packet::Clone() fails if the given buffer shares memory with the buffer of the packet")
	{
		// The packet takes 20 bytes at [100, 120) and its buffer, with its free
		// space, is [100, 150).
		const std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Factory(
			rtpCommon::FactoryBuffer + 100, 50) };

		const uint8_t payload[] = { 1, 2, 3, 4, 5, 6, 7, 8 };

		packet->SetSequenceNumber(7);
		packet->SetPayload(payload, sizeof(payload));

		REQUIRE(packet->GetLength() == 20);

		const std::vector<uint8_t> originalBytes(
		  packet->GetBuffer(), packet->GetBuffer() + packet->GetLength());

		// The bytes of the clone, [0, 20), don't overlap the ones of the packet,
		// but its buffer covers them, so growing the clone would overwrite them.
		REQUIRE_THROWS_AS(
		  std::unique_ptr<RTC::RTP::Packet>(packet->Clone(rtpCommon::FactoryBuffer, 200)),
		  MediaSoupTypeError);
		REQUIRE(
		  helpers::AreBuffersEqual(
		    packet->GetBuffer(), packet->GetLength(), originalBytes.data(), originalBytes.size()) == true);

		// The given buffer is within the free space of the packet, so growing the
		// packet would overwrite the clone.
		REQUIRE_THROWS_AS(
		  std::unique_ptr<RTC::RTP::Packet>(packet->Clone(rtpCommon::FactoryBuffer + 130, 70)),
		  MediaSoupTypeError);
		REQUIRE(
		  helpers::AreBuffersEqual(
		    packet->GetBuffer(), packet->GetLength(), originalBytes.data(), originalBytes.size()) == true);

		// Same buffer but without sharing memory.
		const std::unique_ptr<RTC::RTP::Packet> clonedPacket{ packet->Clone(
			rtpCommon::FactoryBuffer + 150, 50) };

		REQUIRE(
		  helpers::AreBuffersEqual(
		    clonedPacket->GetBuffer(),
		    clonedPacket->GetLength(),
		    originalBytes.data(),
		    originalBytes.size()) == true);
	}

	SECTION("Packet::ApplyEgressRewrite() and RevertEgressRewrite() on one-byte extensions")
	{
		// clang-format off
		alignas(4) uint8_t buffer[] =
		{
			0x90, 0x01, 0x00, 0x08,
			0x00, 0x00, 0x00, 0x04,
			0x00, 0x00, 0x00, 0x05,
			0xbe, 0xde, 0x00, 0x03, // Header Extension
			0x10, 0xaa, 0x21, 0xbb, // - id: 1, len: 1
			0xff, 0x00, 0x00, 0x33, // - id: 2, len: 2
			0xff, 0xff, 0xff, 0xff, // - id: 3, len: 4
			0x12, 0x23
		};
		// clang-format on

		alignas(4) uint8_t snapshotBefore[sizeof(buffer)];
		std::memcpy(snapshotBefore, buffer, sizeof(buffer));

		std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Parse(buffer, sizeof(buffer)) };

		REQUIRE(packet);
		REQUIRE(packet->HasOneByteExtensions());
		REQUIRE(packet->GetPayloadType() == 1);
		REQUIRE(packet->HasExtension(1));
		REQUIRE(packet->HasExtension(2));
		REQUIRE(packet->HasExtension(3));

		// Remap producer ids (1,2,3) -> wire ids (5,7,9), and PT 1 -> 97.
		std::array<uint8_t, 15> extIdRemap{};

		extIdRemap.at(1) = 5;
		extIdRemap.at(2) = 7;
		extIdRemap.at(3) = 9;

		RTC::RTP::Types::ExtensionMapping newExtensionMapping{};
		// For this unit test we do not care about which URI maps to which id;
		// ApplyEgressRewrite copies the struct wholesale into packet->
		// extensionMapping.
		newExtensionMapping.mid               = 5;
		newExtensionMapping.rid               = 7;
		newExtensionMapping.transportWideCc01 = 9;

		RTC::RTP::Packet::EgressRewriteUndo undo;

		packet->ApplyEgressRewrite(97, extIdRemap, newExtensionMapping, undo);

		// After remap the packet is in wire state.
		REQUIRE(packet->GetPayloadType() == 97);
		REQUIRE(packet->HasExtension(5));
		REQUIRE(packet->HasExtension(7));
		REQUIRE(packet->HasExtension(9));
		REQUIRE_FALSE(packet->HasExtension(1));
		REQUIRE_FALSE(packet->HasExtension(2));
		REQUIRE_FALSE(packet->HasExtension(3));

		uint8_t len;
		auto* val1 = packet->GetExtensionValue(5, len);
		REQUIRE(val1 != nullptr);
		REQUIRE(len == 1);
		REQUIRE(val1[0] == 0xaa);

		auto* val2 = packet->GetExtensionValue(7, len);
		REQUIRE(val2 != nullptr);
		REQUIRE(len == 2);

		auto* val3 = packet->GetExtensionValue(9, len);
		REQUIRE(val3 != nullptr);
		REQUIRE(len == 4);

		// Revert and check bit-for-bit equality.
		packet->RevertEgressRewrite(undo);

		REQUIRE(packet->GetPayloadType() == 1);
		REQUIRE(packet->HasExtension(1));
		REQUIRE(packet->HasExtension(2));
		REQUIRE(packet->HasExtension(3));
		REQUIRE_FALSE(packet->HasExtension(5));
		REQUIRE_FALSE(packet->HasExtension(7));
		REQUIRE_FALSE(packet->HasExtension(9));

		REQUIRE(std::memcmp(buffer, snapshotBefore, sizeof(buffer)) == 0);
	}

	SECTION("Packet::ApplyEgressRewrite() identity remap is a no-op")
	{
		// clang-format off
		alignas(4) uint8_t buffer[] =
		{
			0x90, 0x01, 0x00, 0x08,
			0x00, 0x00, 0x00, 0x04,
			0x00, 0x00, 0x00, 0x05,
			0xbe, 0xde, 0x00, 0x03,
			0x10, 0xaa, 0x21, 0xbb,
			0xff, 0x00, 0x00, 0x33,
			0xff, 0xff, 0xff, 0xff,
			0x12, 0x23
		};
		// clang-format on

		alignas(4) uint8_t snapshot[sizeof(buffer)];
		std::memcpy(snapshot, buffer, sizeof(buffer));

		std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Parse(buffer, sizeof(buffer)) };

		REQUIRE(packet);

		// All zeros: identity remap (no-op).
		const std::array<uint8_t, 15> extIdRemap{};
		const RTC::RTP::Types::ExtensionMapping newExtensionMapping{};

		RTC::RTP::Packet::EgressRewriteUndo undo;

		// Remap to same PT value with identity ext id remap.
		packet->ApplyEgressRewrite(1, extIdRemap, newExtensionMapping, undo);

		// Extension bytes must not have been touched since all remap entries
		// are 0.
		REQUIRE(std::memcmp(buffer + 16, snapshot + 16, sizeof(buffer) - 16) == 0);

		packet->RevertEgressRewrite(undo);
		REQUIRE(std::memcmp(buffer, snapshot, sizeof(buffer)) == 0);
	}

	SECTION("Packet::ApplyEgressRewrite() and RevertEgressRewrite() on two-byte extensions")
	{
		// clang-format off
		alignas(4) uint8_t buffer[] =
		{
			0x90, 0x01, 0x00, 0x08,
			0x00, 0x00, 0x00, 0x04,
			0x00, 0x00, 0x00, 0x05,
			0x10, 0x00, 0x00, 0x04, // Header Extension (Two-Bytes)
			0x00, 0x00, 0x01, 0x00, // - id: 1, len: 0
			0x02, 0x01, 0x42, 0x00, // - id: 2, len: 1
			0x03, 0x02, 0x11, 0x22, // - id: 3, len: 2
			0x00, 0x00, 0x04, 0x00  // - id: 4, len: 0
		};
		// clang-format on

		alignas(4) uint8_t snapshot[sizeof(buffer)];
		std::memcpy(snapshot, buffer, sizeof(buffer));

		std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Parse(buffer, sizeof(buffer)) };

		REQUIRE(packet);
		REQUIRE(packet->HasTwoByteExtensions());
		REQUIRE(packet->HasExtension(1));
		REQUIRE(packet->HasExtension(3));

		std::array<uint8_t, 15> extIdRemap{};

		extIdRemap.at(1) = 11;
		extIdRemap.at(3) = 13;

		const RTC::RTP::Types::ExtensionMapping newExtensionMapping{};

		RTC::RTP::Packet::EgressRewriteUndo undo;

		packet->ApplyEgressRewrite(42, extIdRemap, newExtensionMapping, undo);

		REQUIRE(packet->GetPayloadType() == 42);
		REQUIRE(packet->HasExtension(11));
		REQUIRE(packet->HasExtension(13));
		REQUIRE_FALSE(packet->HasExtension(1));
		REQUIRE_FALSE(packet->HasExtension(3));

		// Revert and assert bit-for-bit equality.
		packet->RevertEgressRewrite(undo);

		REQUIRE(std::memcmp(buffer, snapshot, sizeof(buffer)) == 0);
		REQUIRE(packet->HasExtension(1));
		REQUIRE(packet->HasExtension(3));
		REQUIRE_FALSE(packet->HasExtension(11));
		REQUIRE_FALSE(packet->HasExtension(13));
	}

	SECTION("Packet::ApplyEgressRewrite() with swapped one-byte extension ids")
	{
		// clang-format off
		alignas(4) uint8_t buffer[] =
		{
			0x90, 0x01, 0x00, 0x08,
			0x00, 0x00, 0x00, 0x04,
			0x00, 0x00, 0x00, 0x05,
			0xbe, 0xde, 0x00, 0x03, // Header Extension
			0x10, 0xaa, 0x21, 0xbb, // - id: 1, len: 1 / id: 2, len: 2
			0xff, 0x00, 0x00, 0x33, // - id: 2 (value), padding, id: 3, len: 4
			0xff, 0xff, 0xff, 0xff, // - id: 3 (value)
			0x12, 0x23
		};
		// clang-format on

		alignas(4) uint8_t snapshot[sizeof(buffer)];
		std::memcpy(snapshot, buffer, sizeof(buffer));

		std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Parse(buffer, sizeof(buffer)) };

		REQUIRE(packet);
		REQUIRE(packet->HasOneByteExtensions());
		REQUIRE(packet->HasExtension(1));
		REQUIRE(packet->HasExtension(2));
		REQUIRE(packet->HasExtension(3));

		// Cyclic remap 1 -> 2 -> 3 -> 1, where every destination id is also a
		// source id.
		std::array<uint8_t, 15> extIdRemap{};

		extIdRemap.at(1) = 2;
		extIdRemap.at(2) = 3;
		extIdRemap.at(3) = 1;

		const RTC::RTP::Types::ExtensionMapping newExtensionMapping{};

		RTC::RTP::Packet::EgressRewriteUndo undo;

		packet->ApplyEgressRewrite(97, extIdRemap, newExtensionMapping, undo);

		REQUIRE(packet->GetPayloadType() == 97);

		// The value of id 1 (len 1, 0xaa) must now be found under id 2, the
		// value of id 2 (len 2, 0xbb 0xff) under id 3 and the value of id 3
		// (len 4) under id 1.
		uint8_t len;
		auto* val = packet->GetExtensionValue(2, len);

		REQUIRE(val != nullptr);
		REQUIRE(len == 1);
		REQUIRE(val[0] == 0xaa);

		val = packet->GetExtensionValue(3, len);

		REQUIRE(val != nullptr);
		REQUIRE(len == 2);
		REQUIRE(val[0] == 0xbb);
		REQUIRE(val[1] == 0xff);

		val = packet->GetExtensionValue(1, len);

		REQUIRE(val != nullptr);
		REQUIRE(len == 4);

		// Revert and check bit-for-bit equality.
		packet->RevertEgressRewrite(undo);

		REQUIRE(packet->GetPayloadType() == 1);
		REQUIRE(std::memcmp(buffer, snapshot, sizeof(buffer)) == 0);

		val = packet->GetExtensionValue(1, len);

		REQUIRE(val != nullptr);
		REQUIRE(len == 1);
		REQUIRE(val[0] == 0xaa);

		val = packet->GetExtensionValue(2, len);

		REQUIRE(val != nullptr);
		REQUIRE(len == 2);

		val = packet->GetExtensionValue(3, len);

		REQUIRE(val != nullptr);
		REQUIRE(len == 4);
	}

	SECTION("Packet::ApplyEgressRewrite() keeps two-byte extension ids beyond the remap table")
	{
		// clang-format off
		alignas(4) uint8_t buffer[] =
		{
			0x90, 0x01, 0x00, 0x08,
			0x00, 0x00, 0x00, 0x04,
			0x00, 0x00, 0x00, 0x05,
			0x10, 0x00, 0x00, 0x03, // Header Extension (Two-Bytes)
			0x01, 0x02, 0xaa, 0xbb, // - id: 1, len: 2
			0x14, 0x01, 0xcc, 0x00, // - id: 20, len: 1
			0x05, 0x00, 0x00, 0x00, // - id: 5, len: 0
			0x12, 0x23
		};
		// clang-format on

		alignas(4) uint8_t snapshot[sizeof(buffer)];
		std::memcpy(snapshot, buffer, sizeof(buffer));

		std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Parse(buffer, sizeof(buffer)) };

		REQUIRE(packet);
		REQUIRE(packet->HasTwoByteExtensions());
		REQUIRE(packet->HasExtension(1));
		REQUIRE(packet->HasExtension(5));
		REQUIRE(packet->HasExtension(20));

		// Two-byte extension ids go up to 255 while the remap table only covers
		// ids 1..14, so id 20 has no entry and must be left untouched.
		std::array<uint8_t, 15> extIdRemap{};

		extIdRemap.at(1) = 11;
		extIdRemap.at(5) = 13;

		const RTC::RTP::Types::ExtensionMapping newExtensionMapping{};

		RTC::RTP::Packet::EgressRewriteUndo undo;

		packet->ApplyEgressRewrite(42, extIdRemap, newExtensionMapping, undo);

		REQUIRE(packet->GetPayloadType() == 42);
		REQUIRE(packet->HasExtension(11));
		REQUIRE(packet->HasExtension(13));
		REQUIRE(packet->HasExtension(20));
		REQUIRE_FALSE(packet->HasExtension(1));
		REQUIRE_FALSE(packet->HasExtension(5));

		uint8_t len;
		auto* val = packet->GetExtensionValue(20, len);

		REQUIRE(val != nullptr);
		REQUIRE(len == 1);
		REQUIRE(val[0] == 0xcc);

		// Revert and check bit-for-bit equality.
		packet->RevertEgressRewrite(undo);

		REQUIRE(std::memcmp(buffer, snapshot, sizeof(buffer)) == 0);
		REQUIRE(packet->HasExtension(1));
		REQUIRE(packet->HasExtension(5));
		REQUIRE(packet->HasExtension(20));
		REQUIRE_FALSE(packet->HasExtension(11));
		REQUIRE_FALSE(packet->HasExtension(13));
	}
}
