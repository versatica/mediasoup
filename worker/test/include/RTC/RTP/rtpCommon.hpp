#ifndef MS_TEST_RTC_RTP_COMMON_HPP
#define MS_TEST_RTC_RTP_COMMON_HPP

#include "common.hpp"
// NOTE: The macros below expand in the files that include this one, so the
// headers they need are re-exported to them.
// IWYU pragma: begin_exports
#include "MediaSoupErrors.hpp"
#include "RTC/RTP/Packet.hpp"
#include "test/include/testHelpers.hpp"
#include <catch2/catch_test_macros.hpp>
#include <vector>
// IWYU pragma: end_exports

namespace rtpCommon
{
	// NOTE: We need to declare them here with `extern` and then define them in
	// rtpCommon.cpp.
	// NOTE: Random size buffers because anyway we use `sizeof(XxxxBuffer)`.
	// NOTE: The `alignas(4)` must match the one in the definitions in
	// rtpCommon.cpp. Without it, the compiler may assume that these arrays have a
	// larger alignment (on x86_64 an array of 16 bytes or more is assumed to be
	// aligned to 16 bytes) and access them with aligned SIMD instructions (such
	// as `movaps`), which crash since the buffers are only guaranteed to be
	// aligned to 4 bytes.
	alignas(4) extern thread_local uint8_t FactoryBuffer[66661];
	alignas(4) extern thread_local uint8_t SerializeBuffer[66662];
	alignas(4) extern thread_local uint8_t CloneBuffer[66663];
	alignas(4) extern thread_local uint8_t DataBuffer[66664];
	alignas(4) extern thread_local uint8_t ThrowBuffer[66665];
	alignas(4) extern thread_local uint8_t ReadBuffer[66666];

	void ResetBuffers();
} // namespace rtpCommon

// NOLINTNEXTLINE(cppcoreguidelines-macro-usage)
#define CHECK_RTP_PACKET(                                                                                \
  /*const RTC::RTP::Packet**/ packet,                                                                    \
  /*const uint8_t**/ buffer,                                                                             \
  /*size_t*/ bufferLength,                                                                               \
  /*size_t*/ length,                                                                                     \
  /*uint8_t*/ payloadType,                                                                               \
  /*bool*/ hasMarker,                                                                                    \
  /*uint16_t*/ seqNumber,                                                                                \
  /*uint32_t*/ timestamp,                                                                                \
  /*uint32_t*/ ssrc,                                                                                     \
  /*bool*/ hasCsrcs,                                                                                     \
  /*bool*/ hasHeaderExtension,                                                                           \
  /*size_t*/ headerExtensionValueLength,                                                                 \
  /*bool*/ hasOneByteExtensions,                                                                         \
  /*bool*/ hasTwoByteExtensions,                                                                         \
  /*bool*/ hasPayload,                                                                                   \
  /*size_t*/ payloadLength,                                                                              \
  /*bool*/ hasPadding,                                                                                   \
  /*uint8_t*/ paddingLength)                                                                             \
	do                                                                                                     \
	{                                                                                                      \
		REQUIRE(RTC::RTP::Packet::IsRtp(buffer, length) == true);                                            \
		REQUIRE(packet);                                                                                     \
		REQUIRE(packet->GetBuffer() != nullptr);                                                             \
                                                                                                         \
		const std::vector<uint8_t> originalBuffer(                                                           \
		  packet->GetBuffer(), packet->GetBuffer() + packet->GetBufferLength());                             \
                                                                                                         \
		REQUIRE(packet->GetBuffer() == buffer);                                                              \
		REQUIRE(packet->GetBufferLength() != 0);                                                             \
		REQUIRE(packet->GetBufferLength() == bufferLength);                                                  \
		REQUIRE(packet->GetLength() != 0);                                                                   \
		REQUIRE(packet->GetLength() == length);                                                              \
		REQUIRE(packet->GetAvailableBufferLength() == packet->GetBufferLength() - packet->GetLength());      \
		REQUIRE(static_cast<uint32_t>(packet->GetVersion()) == 2);                                           \
		REQUIRE(static_cast<uint32_t>(packet->GetPayloadType()) == payloadType);                             \
		REQUIRE(packet->HasMarker() == hasMarker);                                                           \
		REQUIRE(packet->GetSequenceNumber() == seqNumber);                                                   \
		REQUIRE(packet->GetTimestamp() == timestamp);                                                        \
		REQUIRE(packet->GetSsrc() == ssrc);                                                                  \
		REQUIRE(packet->HasCsrcs() == hasCsrcs);                                                             \
		REQUIRE(packet->HasHeaderExtension() == hasHeaderExtension);                                         \
		REQUIRE(packet->GetHeaderExtensionValueLength() == headerExtensionValueLength);                      \
		REQUIRE(packet->HasExtensions() == (hasOneByteExtensions || hasTwoByteExtensions));                  \
		REQUIRE(packet->HasOneByteExtensions() == hasOneByteExtensions);                                     \
		REQUIRE(packet->HasTwoByteExtensions() == hasTwoByteExtensions);                                     \
                                                                                                         \
		if (!packet->HasHeaderExtension())                                                                   \
		{                                                                                                    \
			REQUIRE(packet->GetHeaderExtensionValueLength() == 0);                                             \
			REQUIRE(packet->HasExtensions() == false);                                                         \
			REQUIRE(packet->HasOneByteExtensions() == false);                                                  \
			REQUIRE(packet->HasTwoByteExtensions() == false);                                                  \
		}                                                                                                    \
                                                                                                         \
		REQUIRE(packet->HasPayload() == hasPayload);                                                         \
		REQUIRE(packet->GetPayloadLength() == payloadLength);                                                \
                                                                                                         \
		size_t realPayloadLength;                                                                            \
                                                                                                         \
		packet->GetPayload(realPayloadLength);                                                               \
                                                                                                         \
		REQUIRE(realPayloadLength == payloadLength);                                                         \
                                                                                                         \
		if (!packet->HasPayload())                                                                           \
		{                                                                                                    \
			REQUIRE(packet->GetPayload() == nullptr);                                                          \
			REQUIRE(packet->GetPayloadLength() == 0);                                                          \
			REQUIRE(packet->GetPayload(realPayloadLength) == nullptr);                                         \
			REQUIRE(realPayloadLength == 0);                                                                   \
		}                                                                                                    \
                                                                                                         \
		REQUIRE(packet->HasPadding() == hasPadding);                                                         \
		REQUIRE(static_cast<uint32_t>(packet->GetPaddingLength()) == paddingLength);                         \
                                                                                                         \
		if (!packet->HasPadding())                                                                           \
		{                                                                                                    \
			REQUIRE(static_cast<uint32_t>(packet->GetPaddingLength()) == 0);                                   \
		}                                                                                                    \
                                                                                                         \
		REQUIRE(packet->Validate(/*storeExtensions*/ false));                                                \
		REQUIRE_NOTHROW(packet->SetPayloadType(packet->GetPayloadType()));                                   \
		REQUIRE_NOTHROW(packet->SetMarker(packet->HasMarker()));                                             \
		REQUIRE_NOTHROW(packet->SetSequenceNumber(packet->GetSequenceNumber()));                             \
		REQUIRE_NOTHROW(packet->SetTimestamp(packet->GetTimestamp()));                                       \
		REQUIRE_NOTHROW(packet->SetSsrc(packet->GetSsrc()));                                                 \
                                                                                                         \
		if (!packet->HasHeaderExtension())                                                                   \
		{                                                                                                    \
			REQUIRE_NOTHROW(packet->RemoveHeaderExtension());                                                  \
		}                                                                                                    \
                                                                                                         \
		if (!hasPadding)                                                                                     \
		{                                                                                                    \
			REQUIRE_NOTHROW(packet->SetPayload(packet->GetPayload(), packet->GetPayloadLength()));             \
			REQUIRE(                                                                                           \
			  helpers::AreBuffersEqual(                                                                        \
			    packet->GetBuffer(),                                                                           \
			    packet->GetBufferLength(),                                                                     \
			    originalBuffer.data(),                                                                         \
			    originalBuffer.size()) == true);                                                               \
                                                                                                         \
			REQUIRE_NOTHROW(packet->SetPayloadLength(packet->GetPayloadLength()));                             \
			REQUIRE(                                                                                           \
			  helpers::AreBuffersEqual(                                                                        \
			    packet->GetBuffer(),                                                                           \
			    packet->GetBufferLength(),                                                                     \
			    originalBuffer.data(),                                                                         \
			    originalBuffer.size()) == true);                                                               \
		}                                                                                                    \
                                                                                                         \
		REQUIRE_THROWS_AS(                                                                                   \
		  packet->SetPayload(rtpCommon::DataBuffer, packet->GetBufferLength()), MediaSoupError);             \
		REQUIRE_THROWS_AS(packet->SetPayloadLength(packet->GetBufferLength()), MediaSoupError);              \
		REQUIRE_NOTHROW(packet->SetPaddingLength(packet->GetPaddingLength()));                               \
                                                                                                         \
		if (packet->IsPaddedTo4Bytes() && packet->GetPaddingLength() < 4)                                    \
		{                                                                                                    \
			REQUIRE_NOTHROW(packet->PadTo4Bytes());                                                            \
			REQUIRE(                                                                                           \
			  helpers::AreBuffersEqual(                                                                        \
			    packet->GetBuffer(),                                                                           \
			    packet->GetBufferLength(),                                                                     \
			    originalBuffer.data(),                                                                         \
			    originalBuffer.size()) == true);                                                               \
		}                                                                                                    \
                                                                                                         \
		REQUIRE_THROWS_AS(                                                                                   \
		  const_cast<RTC::RTP::Packet*>(packet)->Serialize(rtpCommon::ThrowBuffer, length - 1),              \
		  MediaSoupError);                                                                                   \
		REQUIRE_THROWS_AS(packet->Clone(rtpCommon::ThrowBuffer, length - 1), MediaSoupError);                \
		REQUIRE(packet->Validate(/*storeExtensions*/ false));                                                \
		REQUIRE(                                                                                             \
		  helpers::AreBuffersEqual(                                                                          \
		    packet->GetBuffer(), packet->GetBufferLength(), originalBuffer.data(), originalBuffer.size()) == \
		  true);                                                                                             \
	} while (false)

#endif
