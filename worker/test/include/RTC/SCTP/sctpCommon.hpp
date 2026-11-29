#ifndef MS_TEST_RTC_SCTP_COMMON_HPP
#define MS_TEST_RTC_SCTP_COMMON_HPP

#include "common.hpp"
// NOTE: The macros below expand in the files that include this one, so the
// headers they need are re-exported to them.
// IWYU pragma: begin_exports
#include "MediaSoupErrors.hpp"
#include "RTC/SCTP/packet/Chunk.hpp"
#include "RTC/SCTP/packet/ErrorCause.hpp"
#include "RTC/SCTP/packet/Packet.hpp"
#include "RTC/SCTP/packet/Parameter.hpp"
#include "RTC/SCTP/packet/errorCauses/InvalidStreamIdentifierErrorCause.hpp"
#include "RTC/SCTP/packet/parameters/HeartbeatInfoParameter.hpp"
#include "Utils.hpp"
#include "test/include/testHelpers.hpp"
#include <catch2/catch_test_macros.hpp>
#include <vector>
// IWYU pragma: end_exports

namespace sctpCommon
{
	// NOTE: We need to declare them here with `extern` and then define them in
	// sctpCommon.cpp.
	// NOTE: Random size buffers because anyway we use `sizeof(XxxxBuffer)`.
	// NOTE: The `alignas(4)` must match the one in the definitions in
	// sctpCommon.cpp. Without it, the compiler may assume that these arrays have
	// a larger alignment (on x86_64 an array of 16 bytes or more is assumed to be
	// aligned to 16 bytes) and access them with aligned SIMD instructions (such
	// as `movaps`), which crash since the buffers are only guaranteed to be
	// aligned to 4 bytes.
	alignas(4) extern thread_local uint8_t FactoryBuffer[66661];
	alignas(4) extern thread_local uint8_t SerializeBuffer[66662];
	alignas(4) extern thread_local uint8_t CloneBuffer[66663];
	alignas(4) extern thread_local uint8_t DataBuffer[66664];
	alignas(4) extern thread_local uint8_t ThrowBuffer[66665];

	void ResetBuffers();
} // namespace sctpCommon

// NOLINTNEXTLINE(cppcoreguidelines-macro-usage)
#define CHECK_SCTP_PACKET(                                                                               \
  /*const RTC::SCTP::Packet**/ packet,                                                                   \
  /*const uint8_t**/ buffer,                                                                             \
  /*size_t*/ bufferLength,                                                                               \
  /*size_t*/ length,                                                                                     \
  /*uint16_t*/ sourcePort,                                                                               \
  /*uint16_t*/ destinationPort,                                                                          \
  /*uint32_t*/ verificationTag,                                                                          \
  /*uint32_t*/ checksum,                                                                                 \
  /*bool*/ hasValidCrc32cChecksum,                                                                       \
  /*size_t*/ chunksCount)                                                                                \
	do                                                                                                     \
	{                                                                                                      \
		REQUIRE(RTC::SCTP::Packet::IsSctp(buffer, length) == true);                                          \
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
		REQUIRE(Utils::Byte::IsPaddedTo4Bytes(packet->GetLength()) == true);                                 \
		REQUIRE(packet->GetSourcePort() == sourcePort);                                                      \
		REQUIRE(packet->GetDestinationPort() == destinationPort);                                            \
		REQUIRE(packet->GetVerificationTag() == verificationTag);                                            \
		REQUIRE(packet->ValidateCRC32cChecksum() == hasValidCrc32cChecksum);                                 \
		REQUIRE(packet->GetChecksum() == checksum);                                                          \
		REQUIRE(packet->GetChunksCount() == chunksCount);                                                    \
		REQUIRE(packet->HasChunks() == (chunksCount > 0));                                                   \
		REQUIRE(packet->GetChunkAt(chunksCount) == nullptr);                                                 \
                                                                                                         \
		REQUIRE_THROWS_AS(                                                                                   \
		  const_cast<RTC::SCTP::Packet*>(packet)->Serialize(sctpCommon::ThrowBuffer, length - 1),            \
		  MediaSoupError);                                                                                   \
		REQUIRE_THROWS_AS(packet->Clone(sctpCommon::ThrowBuffer, length - 1), MediaSoupError);               \
		REQUIRE(                                                                                             \
		  helpers::AreBuffersEqual(                                                                          \
		    packet->GetBuffer(), packet->GetBufferLength(), originalBuffer.data(), originalBuffer.size()) == \
		  true);                                                                                             \
	} while (false)

// NOLINTNEXTLINE(cppcoreguidelines-macro-usage)
#define CHECK_SCTP_CHUNK(                                                                              \
  /*const RTC::SCTP::Chunk**/ chunk,                                                                   \
  /*const uint8_t**/ buffer,                                                                           \
  /*size_t*/ bufferLength,                                                                             \
  /*size_t*/ length,                                                                                   \
  /*RTC::SCTP::Chunk::ChunkType*/ chunkType,                                                           \
  /*bool*/ unknownType,                                                                                \
  /*RTC::SCTP::Chunk::ActionForUnknownChunkType*/ actionForUnknownChunkType,                           \
  /*uint8_t*/ flags,                                                                                   \
  /*bool*/ canHaveParameters,                                                                          \
  /*size_t*/ parametersCount,                                                                          \
  /*bool*/ canHaveErrorCauses,                                                                         \
  /*size_t*/ errorCausesCount)                                                                         \
	do                                                                                                   \
	{                                                                                                    \
		REQUIRE(chunk);                                                                                    \
		REQUIRE(chunk->GetBuffer() != nullptr);                                                            \
                                                                                                       \
		const std::vector<uint8_t> originalBuffer(                                                         \
		  chunk->GetBuffer(), chunk->GetBuffer() + chunk->GetBufferLength());                              \
                                                                                                       \
		if (buffer)                                                                                        \
		{                                                                                                  \
			REQUIRE(chunk->GetBuffer() == buffer);                                                           \
		}                                                                                                  \
                                                                                                       \
		REQUIRE(chunk->GetBufferLength() != 0);                                                            \
		REQUIRE(chunk->GetBufferLength() == bufferLength);                                                 \
		REQUIRE(chunk->GetLength() != 0);                                                                  \
		REQUIRE(chunk->GetLength() == length);                                                             \
		REQUIRE(                                                                                           \
		  Utils::Byte::PadTo4Bytes(static_cast<size_t>(Utils::Byte::Get2Bytes(chunk->GetBuffer(), 2))) ==  \
		  length);                                                                                         \
		REQUIRE(chunk->GetAvailableBufferLength() == chunk->GetBufferLength() - chunk->GetLength());       \
		REQUIRE(Utils::Byte::IsPaddedTo4Bytes(chunk->GetLength()) == true);                                \
		REQUIRE(chunk->GetType() == chunkType);                                                            \
		REQUIRE(chunk->HasUnknownType() == unknownType);                                                   \
		REQUIRE(chunk->GetActionForUnknownChunkType() == actionForUnknownChunkType);                       \
		REQUIRE(chunk->GetFlags() == flags);                                                               \
		REQUIRE(chunk->CanHaveParameters() == canHaveParameters);                                          \
                                                                                                       \
		if (!canHaveParameters)                                                                            \
		{                                                                                                  \
			REQUIRE_THROWS_AS(                                                                               \
			  const_cast<RTC::SCTP::Chunk*>(reinterpret_cast<const RTC::SCTP::Chunk*>(chunk))                \
			    ->BuildParameterInPlace<RTC::SCTP::HeartbeatInfoParameter>(),                                \
			  MediaSoupError);                                                                               \
		}                                                                                                  \
                                                                                                       \
		REQUIRE(chunk->GetParametersCount() == parametersCount);                                           \
		REQUIRE(chunk->HasParameters() == (parametersCount > 0));                                          \
		REQUIRE(chunk->GetParameterAt(parametersCount) == nullptr);                                        \
		REQUIRE(chunk->CanHaveErrorCauses() == canHaveErrorCauses);                                        \
                                                                                                       \
		if (!canHaveErrorCauses)                                                                           \
		{                                                                                                  \
			REQUIRE_THROWS_AS(                                                                               \
			  const_cast<RTC::SCTP::Chunk*>(reinterpret_cast<const RTC::SCTP::Chunk*>(chunk))                \
			    ->BuildErrorCauseInPlace<RTC::SCTP::InvalidStreamIdentifierErrorCause>(),                    \
			  MediaSoupError);                                                                               \
		}                                                                                                  \
                                                                                                       \
		REQUIRE(chunk->GetErrorCausesCount() == errorCausesCount);                                         \
		REQUIRE(chunk->HasErrorCauses() == (errorCausesCount > 0));                                        \
		REQUIRE(chunk->GetErrorCauseAt(errorCausesCount) == nullptr);                                      \
                                                                                                       \
		REQUIRE_THROWS_AS(                                                                                 \
		  const_cast<RTC::SCTP::Chunk*>(reinterpret_cast<const RTC::SCTP::Chunk*>(chunk))                  \
		    ->Serialize(sctpCommon::ThrowBuffer, length - 1),                                              \
		  MediaSoupError);                                                                                 \
		REQUIRE_THROWS_AS(chunk->Clone(sctpCommon::ThrowBuffer, length - 1), MediaSoupError);              \
		REQUIRE(                                                                                           \
		  helpers::AreBuffersEqual(                                                                        \
		    chunk->GetBuffer(), chunk->GetBufferLength(), originalBuffer.data(), originalBuffer.size()) == \
		  true);                                                                                           \
	} while (false)

// NOLINTNEXTLINE(cppcoreguidelines-macro-usage)
#define CHECK_SCTP_PARAMETER(                                                                      \
  /*const RTC::SCTP::Parameter**/ parameter,                                                       \
  /*const uint8_t**/ buffer,                                                                       \
  /*size_t*/ bufferLength,                                                                         \
  /*size_t*/ length,                                                                               \
  /*RTC::SCTP::Parameter::ParameterType*/ parameterType,                                           \
  /*bool*/ unknownType,                                                                            \
  /*RTC::SCTP::Parameter::ActionForUnknownParameterType*/ actionForUnknownParameterType)           \
	do                                                                                               \
	{                                                                                                \
		REQUIRE(parameter);                                                                            \
		REQUIRE(parameter->GetBuffer() != nullptr);                                                    \
                                                                                                   \
		const std::vector<uint8_t> originalBuffer(                                                     \
		  parameter->GetBuffer(), parameter->GetBuffer() + parameter->GetBufferLength());              \
                                                                                                   \
		if (buffer)                                                                                    \
		{                                                                                              \
			REQUIRE(parameter->GetBuffer() == buffer);                                                   \
		}                                                                                              \
                                                                                                   \
		REQUIRE(parameter->GetBufferLength() != 0);                                                    \
		REQUIRE(parameter->GetBufferLength() == bufferLength);                                         \
		REQUIRE(parameter->GetLength() != 0);                                                          \
		REQUIRE(parameter->GetLength() == length);                                                     \
		REQUIRE(                                                                                       \
		  Utils::Byte::PadTo4Bytes(                                                                    \
		    static_cast<size_t>(Utils::Byte::Get2Bytes(parameter->GetBuffer(), 2))) == length);        \
		REQUIRE(                                                                                       \
		  parameter->GetAvailableBufferLength() ==                                                     \
		  parameter->GetBufferLength() - parameter->GetLength());                                      \
		REQUIRE(Utils::Byte::IsPaddedTo4Bytes(parameter->GetLength()) == true);                        \
		REQUIRE(parameter->GetType() == parameterType);                                                \
		REQUIRE(parameter->HasUnknownType() == unknownType);                                           \
		REQUIRE(parameter->GetActionForUnknownParameterType() == actionForUnknownParameterType);       \
                                                                                                   \
		REQUIRE_THROWS_AS(                                                                             \
		  const_cast<RTC::SCTP::Parameter*>(reinterpret_cast<const RTC::SCTP::Parameter*>(parameter))  \
		    ->Serialize(sctpCommon::ThrowBuffer, length - 1),                                          \
		  MediaSoupError);                                                                             \
		REQUIRE_THROWS_AS(parameter->Clone(sctpCommon::ThrowBuffer, length - 1), MediaSoupError);      \
		REQUIRE(                                                                                       \
		  helpers::AreBuffersEqual(                                                                    \
		    parameter->GetBuffer(),                                                                    \
		    parameter->GetBufferLength(),                                                              \
		    originalBuffer.data(),                                                                     \
		    originalBuffer.size()) == true);                                                           \
	} while (false)

// NOLINTNEXTLINE(cppcoreguidelines-macro-usage)
#define CHECK_SCTP_ERROR_CAUSE(                                                                      \
  /*const RTC::SCTP::ErrorCause**/ errorCause,                                                       \
  /*const uint8_t**/ buffer,                                                                         \
  /*size_t*/ bufferLength,                                                                           \
  /*size_t*/ length,                                                                                 \
  /*RTC::SCTP::ErrorCause::ErrorCauseCode*/ causeCode,                                               \
  /*bool*/ unknownCode)                                                                              \
	do                                                                                                 \
	{                                                                                                  \
		REQUIRE(errorCause);                                                                             \
		REQUIRE(errorCause->GetBuffer() != nullptr);                                                     \
                                                                                                     \
		const std::vector<uint8_t> originalBuffer(                                                       \
		  errorCause->GetBuffer(), errorCause->GetBuffer() + errorCause->GetBufferLength());             \
                                                                                                     \
		if (buffer)                                                                                      \
		{                                                                                                \
			REQUIRE(errorCause->GetBuffer() == buffer);                                                    \
		}                                                                                                \
                                                                                                     \
		REQUIRE(errorCause->GetBufferLength() != 0);                                                     \
		REQUIRE(errorCause->GetBufferLength() == bufferLength);                                          \
		REQUIRE(errorCause->GetLength() != 0);                                                           \
		REQUIRE(errorCause->GetLength() == length);                                                      \
		REQUIRE(                                                                                         \
		  Utils::Byte::PadTo4Bytes(                                                                      \
		    static_cast<size_t>(Utils::Byte::Get2Bytes(errorCause->GetBuffer(), 2))) == length);         \
		REQUIRE(                                                                                         \
		  errorCause->GetAvailableBufferLength() ==                                                      \
		  errorCause->GetBufferLength() - errorCause->GetLength());                                      \
		REQUIRE(Utils::Byte::IsPaddedTo4Bytes(errorCause->GetLength()) == true);                         \
		REQUIRE(errorCause->GetCode() == causeCode);                                                     \
		REQUIRE(errorCause->HasUnknownCode() == unknownCode);                                            \
                                                                                                     \
		REQUIRE_THROWS_AS(                                                                               \
		  const_cast<RTC::SCTP::ErrorCause*>(reinterpret_cast<const RTC::SCTP::ErrorCause*>(errorCause)) \
		    ->Serialize(sctpCommon::ThrowBuffer, length - 1),                                            \
		  MediaSoupError);                                                                               \
		REQUIRE_THROWS_AS(errorCause->Clone(sctpCommon::ThrowBuffer, length - 1), MediaSoupError);       \
		REQUIRE(                                                                                         \
		  helpers::AreBuffersEqual(                                                                      \
		    errorCause->GetBuffer(),                                                                     \
		    errorCause->GetBufferLength(),                                                               \
		    originalBuffer.data(),                                                                       \
		    originalBuffer.size()) == true);                                                             \
	} while (false)

#endif
