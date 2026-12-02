#ifndef MS_TEST_RTC_ICE_COMMON_HPP
#define MS_TEST_RTC_ICE_COMMON_HPP

#include "common.hpp"
// NOTE: The macros below expand in the files that include this one, so the
// headers they need are re-exported to them.
// IWYU pragma: begin_exports
#include "MediaSoupErrors.hpp"
#include "RTC/ICE/StunPacket.hpp"
#include "Utils.hpp"
#include "test/include/testHelpers.hpp"
#include <catch2/catch_test_macros.hpp>
#include <string_view>
#include <vector>
// IWYU pragma: end_exports

namespace iceCommon
{
	// NOTE: We need to declare them here with `extern` and then define them in
	// iceCommon.cpp.
	// NOTE: Random size buffers because anyway we use `sizeof(XxxxBuffer)`.
	// NOTE: The `alignas(4)` must match the one in the definitions in
	// iceCommon.cpp. Without it, the compiler may assume that these arrays have a
	// larger alignment (on x86_64 an array of 16 bytes or more is assumed to be
	// aligned to 16 bytes) and access them with aligned SIMD instructions (such
	// as `movaps`), which crash since the buffers are only guaranteed to be
	// aligned to 4 bytes.
	alignas(4) extern thread_local uint8_t FactoryBuffer[66661];
	alignas(4) extern thread_local uint8_t ResponseFactoryBuffer[66661];
	alignas(4) extern thread_local uint8_t SerializeBuffer[66662];
	alignas(4) extern thread_local uint8_t CloneBuffer[66663];
	alignas(4) extern thread_local uint8_t DataBuffer[66664];
	alignas(4) extern thread_local uint8_t ThrowBuffer[66665];

	void ResetBuffers();
} // namespace iceCommon

// NOTE: String arguments may be "", hence the NOLINTs inside.
// NOLINTNEXTLINE(cppcoreguidelines-macro-usage)
#define CHECK_STUN_PACKET(                                                                               \
  /*const RTC::ICE::StunPacket**/ packet,                                                                \
  /*const uint8_t**/ buffer,                                                                             \
  /*size_t*/ bufferLength,                                                                               \
  /*size_t*/ length,                                                                                     \
  /*RTC::ICE::StunPacket::Class*/ klass,                                                                 \
  /*RTC::ICE::StunPacket::Method*/ method,                                                               \
  /*bool*/ hasUsername,                                                                                  \
  /*std::string_view*/ username,                                                                         \
  /*bool*/ hasPriority,                                                                                  \
  /*uint32_t*/ priority,                                                                                 \
  /*bool*/ hasIceControlling,                                                                            \
  /*uint64_t*/ iceControlling,                                                                           \
  /*bool*/ hasIceControlled,                                                                             \
  /*uint64_t*/ iceControlled,                                                                            \
  /*bool*/ hasUseCandidate,                                                                              \
  /*bool*/ hasNomination,                                                                                \
  /*uint32_t*/ nomination,                                                                               \
  /*bool*/ hasSoftware,                                                                                  \
  /*std::string_view*/ software,                                                                         \
  /*bool*/ hasXorMappedAddress,                                                                          \
  /*bool*/ hasErrorCode,                                                                                 \
  /*uint16_t*/ errorCode,                                                                                \
  /*std::string_view*/ errorReasonPhrase,                                                                \
  /*bool*/ hasMessageIntegrity,                                                                          \
  /*bool*/ hasFingerprint)                                                                               \
	do                                                                                                     \
	{                                                                                                      \
		REQUIRE(RTC::ICE::StunPacket::IsStun(buffer, length) == true);                                       \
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
		REQUIRE(                                                                                             \
		  static_cast<size_t>(Utils::Byte::Get2Bytes(packet->GetBuffer(), 2)) +                              \
		    RTC::ICE::StunPacket::FixedHeaderLength ==                                                       \
		  length);                                                                                           \
		REQUIRE(packet->GetAvailableBufferLength() == packet->GetBufferLength() - packet->GetLength());      \
		REQUIRE(Utils::Byte::IsPaddedTo4Bytes(packet->GetLength()) == true);                                 \
		REQUIRE(packet->GetClass() == klass);                                                                \
		REQUIRE(packet->GetMethod() == method);                                                              \
		REQUIRE(packet->HasAttribute(RTC::ICE::StunPacket::AttributeType::USERNAME) == hasUsername);         \
                                                                                                         \
		const std::string_view obtainedUsername = packet->GetUsername();                                     \
                                                                                                         \
		/* NOLINTNEXTLINE(readability-container-size-empty) */                                               \
		REQUIRE(obtainedUsername == username);                                                               \
		REQUIRE(packet->HasAttribute(RTC::ICE::StunPacket::AttributeType::PRIORITY) == hasPriority);         \
		REQUIRE(packet->GetPriority() == priority);                                                          \
		REQUIRE(                                                                                             \
		  packet->HasAttribute(RTC::ICE::StunPacket::AttributeType::ICE_CONTROLLING) ==                      \
		  hasIceControlling);                                                                                \
		REQUIRE(packet->GetIceControlling() == iceControlling);                                              \
		REQUIRE(                                                                                             \
		  packet->HasAttribute(RTC::ICE::StunPacket::AttributeType::ICE_CONTROLLED) == hasIceControlled);    \
		REQUIRE(packet->GetIceControlled() == iceControlled);                                                \
		REQUIRE(                                                                                             \
		  packet->HasAttribute(RTC::ICE::StunPacket::AttributeType::USE_CANDIDATE) == hasUseCandidate);      \
		REQUIRE(packet->HasAttribute(RTC::ICE::StunPacket::AttributeType::NOMINATION) == hasNomination);     \
		REQUIRE(packet->GetNomination() == nomination);                                                      \
		REQUIRE(packet->HasAttribute(RTC::ICE::StunPacket::AttributeType::SOFTWARE) == hasSoftware);         \
                                                                                                         \
		const std::string_view obtainedSoftware = packet->GetSoftware();                                     \
                                                                                                         \
		/* NOLINTNEXTLINE(readability-container-size-empty) */                                               \
		REQUIRE(obtainedSoftware == software);                                                               \
		REQUIRE(                                                                                             \
		  packet->HasAttribute(RTC::ICE::StunPacket::AttributeType::XOR_MAPPED_ADDRESS) ==                   \
		  hasXorMappedAddress);                                                                              \
		REQUIRE(packet->HasAttribute(RTC::ICE::StunPacket::AttributeType::ERROR_CODE) == hasErrorCode);      \
                                                                                                         \
		const RTC::ICE::StunPacket::ErrorCode obtainedErrorCode = packet->GetErrorCode();                    \
                                                                                                         \
		REQUIRE(obtainedErrorCode.code == errorCode);                                                        \
		/* NOLINTNEXTLINE(readability-container-size-empty) */                                               \
		REQUIRE(obtainedErrorCode.reasonPhrase == errorReasonPhrase);                                        \
		REQUIRE(                                                                                             \
		  packet->HasAttribute(RTC::ICE::StunPacket::AttributeType::MESSAGE_INTEGRITY) ==                    \
		  hasMessageIntegrity);                                                                              \
		REQUIRE(                                                                                             \
		  packet->HasAttribute(RTC::ICE::StunPacket::AttributeType::FINGERPRINT) == hasFingerprint);         \
                                                                                                         \
		if (hasMessageIntegrity || hasFingerprint)                                                           \
		{                                                                                                    \
			REQUIRE(packet->IsProtected());                                                                    \
			REQUIRE_THROWS_AS(packet->Protect(), MediaSoupError);                                              \
			REQUIRE_THROWS_AS(packet->Protect("isoiulkajdlkja"), MediaSoupError);                              \
			REQUIRE_THROWS_AS(packet->AddUsername("foo"), MediaSoupError);                                     \
		}                                                                                                    \
		else                                                                                                 \
		{                                                                                                    \
			REQUIRE(!packet->IsProtected());                                                                   \
		}                                                                                                    \
                                                                                                         \
		REQUIRE(                                                                                             \
		  std::ranges::any_of(                                                                               \
		    packet->GetTransactionId(),                                                                      \
		    packet->GetTransactionId() + RTC::ICE::StunPacket::TransactionIdLength,                          \
		    [](uint8_t b) -> bool                                                                            \
		    {                                                                                                \
			    return b != 0;                                                                                 \
		    }));                                                                                             \
		REQUIRE(packet->Validate(/*storeAttributes*/ false));                                                \
		REQUIRE(                                                                                             \
		  packet->CheckAuthentication("lalala-fooo-œæ€œæ€", "∫∂ƒ3487345345Ω∑©™ƒ™œ") !=                       \
		  RTC::ICE::StunPacket::AuthenticationResult::OK);                                                   \
		REQUIRE(                                                                                             \
		  packet->CheckAuthentication("kasjdhaksjhd") != RTC::ICE::StunPacket::AuthenticationResult::OK);    \
                                                                                                         \
		REQUIRE_THROWS_AS(                                                                                   \
		  const_cast<RTC::ICE::StunPacket*>(packet)->Serialize(iceCommon::ThrowBuffer, length - 1),          \
		  MediaSoupError);                                                                                   \
		REQUIRE_THROWS_AS(packet->Clone(iceCommon::ThrowBuffer, length - 1), MediaSoupError);                \
		REQUIRE(packet->Validate(/*storeAttributes*/ false));                                                \
		REQUIRE(                                                                                             \
		  helpers::AreBuffersEqual(                                                                          \
		    packet->GetBuffer(), packet->GetBufferLength(), originalBuffer.data(), originalBuffer.size()) == \
		  true);                                                                                             \
	} while (false)

#endif
