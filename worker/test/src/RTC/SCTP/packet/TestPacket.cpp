#include "common.hpp"
#include "MediaSoupErrors.hpp"
#include "RTC/SCTP/packet/Chunk.hpp"
#include "RTC/SCTP/packet/Packet.hpp"
#include "RTC/SCTP/packet/Parameter.hpp"
#include "RTC/SCTP/packet/chunks/DataChunk.hpp"
#include "RTC/SCTP/packet/chunks/HeartbeatAckChunk.hpp"
#include "RTC/SCTP/packet/chunks/HeartbeatRequestChunk.hpp"
#include "RTC/SCTP/packet/chunks/InitChunk.hpp"
#include "RTC/SCTP/packet/chunks/ShutdownCompleteChunk.hpp"
#include "RTC/SCTP/packet/chunks/UnknownChunk.hpp"
#include "RTC/SCTP/packet/parameters/CookiePreservativeParameter.hpp"
#include "RTC/SCTP/packet/parameters/ForwardTsnSupportedParameter.hpp"
#include "RTC/SCTP/packet/parameters/HeartbeatInfoParameter.hpp"
#include "RTC/SCTP/packet/parameters/IPv4AddressParameter.hpp"
#include "test/include/RTC/SCTP/sctpCommon.hpp"
#include "test/include/testHelpers.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstring> // std::memset()
#include <vector>

SCENARIO("SCTP Packet", "[serializable][sctp][packet]")
{
	sctpCommon::ResetBuffers();

	SECTION("alignof() SCTP structs")
	{
		REQUIRE(alignof(RTC::SCTP::Packet::CommonHeader) == 4);
	}

	SECTION("Packet::Parse() without chunks succeeds")
	{
		// clang-format off
		alignas(4) uint8_t buffer[] =
		{
			// Source Port: 10000, Destination Port: 15999
			0x27, 0x10, 0x3E, 0x7F,
			// Verification Tag: 4294967285
			0xFF, 0xFF, 0xFF, 0xF5,
			// Checksum: 5
			0x00, 0x00, 0x00, 0x05
		};
		// clang-format on

		std::unique_ptr<RTC::SCTP::Packet> packet{ RTC::SCTP::Packet::Parse(buffer, sizeof(buffer)) };

		// NOTE: Obviously the Checksum CRC32C validation fails since Checksum is
		// totally random.
		CHECK_SCTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ buffer,
		  /*bufferLength*/ sizeof(buffer),
		  /*length*/ 12,
		  /*sourcePort*/ 10000,
		  /*destinationPort*/ 15999,
		  /*verificationTag*/ 4294967285,
		  /*checksum*/ 5,
		  /*hasValidCrc32cChecksum*/ false,
		  /*chunksCount*/ 0);

		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::DataChunk>() == nullptr);

		/* Serialize it. */

		packet->Serialize(sctpCommon::SerializeBuffer, sizeof(sctpCommon::SerializeBuffer));

		std::memset(buffer, 0x00, sizeof(buffer));

		CHECK_SCTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ sctpCommon::SerializeBuffer,
		  /*bufferLength*/ sizeof(sctpCommon::SerializeBuffer),
		  /*length*/ 12,
		  /*sourcePort*/ 10000,
		  /*destinationPort*/ 15999,
		  /*verificationTag*/ 4294967285,
		  /*checksum*/ 5,
		  /*hasValidCrc32cChecksum*/ false,
		  /*chunksCount*/ 0);

		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::DataChunk>() == nullptr);

		/* Insert CRC32C checksum. */

		packet->WriteCRC32cChecksum();

		CHECK_SCTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ sctpCommon::SerializeBuffer,
		  /*bufferLength*/ sizeof(sctpCommon::SerializeBuffer),
		  /*length*/ 12,
		  /*sourcePort*/ 10000,
		  /*destinationPort*/ 15999,
		  /*verificationTag*/ 4294967285,
		  /*checksum*/ 3098504256,
		  /*hasValidCrc32cChecksum*/ true,
		  /*chunksCount*/ 0);

		/* Clone it. */

		packet.reset(packet->Clone(sctpCommon::CloneBuffer, sizeof(sctpCommon::CloneBuffer)));

		std::memset(sctpCommon::SerializeBuffer, 0x00, sizeof(sctpCommon::SerializeBuffer));

		CHECK_SCTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ sctpCommon::CloneBuffer,
		  /*bufferLength*/ sizeof(sctpCommon::CloneBuffer),
		  /*length*/ 12,
		  /*sourcePort*/ 10000,
		  /*destinationPort*/ 15999,
		  /*verificationTag*/ 4294967285,
		  /*checksum*/ 3098504256,
		  /*hasValidCrc32cChecksum*/ true,
		  /*chunksCount*/ 0);

		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::DataChunk>() == nullptr);
	}

	SECTION("Packet::Parse() with chunks succeeds")
	{
		// clang-format off
		alignas(4) uint8_t buffer[] =
		{
			// Source Port: 10000, Destination Port: 15999
			0x27, 0x10, 0x3E, 0x7F,
			// Verification Tag: 4294967285
			0xFF, 0xFF, 0xFF, 0xF5,
			// Checksum: 5
			0x00, 0x00, 0x00, 0x05,
			// Chunk 1: Type:0 (DATA), I:1, U:0, B:1, E:1, Length: 18
			0x00, 0b00001011, 0x00, 0x12,
			// TSN: 0x11223344
			0x11, 0x22, 0x33, 0x44,
			// Stream Identifier S: 0xFF00, Stream Sequence Number n: 0x6677
			0xFF, 0x00, 0x66, 0x77,
			// Payload Protocol Identifier: 0x12341234
			0x12, 0x34, 0x12, 0x34,
			// User Data (2 bytes): 0xABCD, 2 bytes of padding
			0xAB, 0xCD, 0x00, 0x00,
			// Chunk 2: Type:0xEE (UNKNOWN), Flags:0b00001100, Length: 7
			0xEE, 0b00001100, 0x00, 0x07,
			// Unknown data: 0xAABBCC, 1 byte of padding
			0xAA, 0xBB, 0xCC, 0x00,
			// Chunk 3: Type:5 (HEARTBEAT-ACK), Flags:0b00000000, Length: 10
			// NOTE: Chunk length field must exclude padding of the last parameter.
			0x05, 0b00000000, 0x00, 0x0A,
			// Parameter 1: Type:1 (HEARTBEAT-INFO), Length: 6
			0x00, 0x01, 0x00, 0x06,
			// Heartbeat Information (2 bytes): 0x1122, 2 bytes of padding
			0x11, 0x22, 0x00, 0x00
		};
		// clang-format on

		std::unique_ptr<RTC::SCTP::Packet> packet{ RTC::SCTP::Packet::Parse(buffer, sizeof(buffer)) };

		CHECK_SCTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ buffer,
		  /*bufferLength*/ sizeof(buffer),
		  /*length*/ 52,
		  /*sourcePort*/ 10000,
		  /*destinationPort*/ 15999,
		  /*verificationTag*/ 4294967285,
		  /*checksum*/ 5,
		  /*hasValidCrc32cChecksum*/ false,
		  /*chunksCount*/ 3);

		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::DataChunk>() != nullptr);
		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::UnknownChunk>() != nullptr);
		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::HeartbeatAckChunk>() != nullptr);
		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::InitChunk>() == nullptr);
		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::HeartbeatRequestChunk>() == nullptr);
		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::ShutdownCompleteChunk>() == nullptr);

		const auto* chunk1 = static_cast<const RTC::SCTP::DataChunk*>(packet->GetChunkAt(0));

		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::DataChunk>() == chunk1);

		CHECK_SCTP_CHUNK(
		  /*chunk*/ chunk1,
		  /*buffer*/ nullptr,
		  /*bufferLength*/ 20,
		  /*length*/ 20,
		  /*chunkType*/ RTC::SCTP::Chunk::ChunkType::DATA,
		  /*unknownType*/ false,
		  /*actionForUnknownChunkType*/ RTC::SCTP::Chunk::ActionForUnknownChunkType::STOP,
		  /*flags*/ 0b00001011,
		  /*canHaveParameters*/ false,
		  /*parametersCount*/ 0,
		  /*canHaveErrorCauses*/ false,
		  /*errorCausesCount*/ 0);

		REQUIRE(chunk1->GetI() == true);
		REQUIRE(chunk1->GetU() == false);
		REQUIRE(chunk1->GetB() == true);
		REQUIRE(chunk1->GetE() == true);
		REQUIRE(chunk1->GetTsn() == 0x11223344);
		REQUIRE(chunk1->GetStreamId() == 0xFF00);
		REQUIRE(chunk1->GetStreamSequenceNumber() == 0x6677);
		REQUIRE(chunk1->GetPayloadProtocolId() == 0x12341234);
		REQUIRE(chunk1->HasUserDataPayload() == true);
		REQUIRE(chunk1->GetUserDataPayloadLength() == 2);
		REQUIRE(chunk1->GetUserDataPayload()[0] == 0xAB);
		REQUIRE(chunk1->GetUserDataPayload()[1] == 0xCD);

		const auto* chunk2 = static_cast<const RTC::SCTP::UnknownChunk*>(packet->GetChunkAt(1));

		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::UnknownChunk>() == chunk2);

		CHECK_SCTP_CHUNK(
		  /*chunk*/ chunk2,
		  /*buffer*/ nullptr,
		  /*bufferLength*/ 8,
		  /*length*/ 8,
		  // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
		  /*chunkType*/ static_cast<RTC::SCTP::Chunk::ChunkType>(0xEE),
		  /*unknownType*/ true,
		  /*actionForUnknownChunkType*/ RTC::SCTP::Chunk::ActionForUnknownChunkType::SKIP_AND_REPORT,
		  /*flags*/ 0b00001100,
		  /*canHaveParameters*/ false,
		  /*parametersCount*/ 0,
		  /*canHaveErrorCauses*/ false,
		  /*errorCausesCount*/ 0);

		REQUIRE(chunk2->HasUnknownValue() == true);
		REQUIRE(chunk2->GetUnknownValueLength() == 3);
		REQUIRE(chunk2->GetUnknownValue()[0] == 0xAA);
		REQUIRE(chunk2->GetUnknownValue()[1] == 0xBB);
		REQUIRE(chunk2->GetUnknownValue()[2] == 0xCC);
		// Padding.
		REQUIRE(chunk2->GetUnknownValue()[3] == 0x00);

		const auto* chunk3 = static_cast<const RTC::SCTP::HeartbeatAckChunk*>(packet->GetChunkAt(2));

		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::HeartbeatAckChunk>() == chunk3);

		CHECK_SCTP_CHUNK(
		  /*chunk*/ chunk3,
		  /*buffer*/ nullptr,
		  /*bufferLength*/ 12,
		  /*length*/ 12,
		  /*chunkType*/ RTC::SCTP::Chunk::ChunkType::HEARTBEAT_ACK,
		  /*unknownType*/ false,
		  /*actionForUnknownChunkType*/ RTC::SCTP::Chunk::ActionForUnknownChunkType::STOP,
		  /*flags*/ 0b00000000,
		  /*canHaveParameters*/ true,
		  /*parametersCount*/ 1,
		  /*canHaveErrorCauses*/ false,
		  /*errorCausesCount*/ 0);

		// NOLINTNEXTLINE(readability-identifier-naming)
		const auto* parameter3_1 =
		  static_cast<const RTC::SCTP::HeartbeatInfoParameter*>(chunk3->GetParameterAt(0));

		CHECK_SCTP_PARAMETER(
		  /*parameter*/ parameter3_1,
		  /*buffer*/ nullptr,
		  /*bufferLength*/ 8,
		  /*length*/ 8,
		  /*parameterType*/ RTC::SCTP::Parameter::ParameterType::HEARTBEAT_INFO,
		  /*unknownType*/ false,
		  /*actionForUnknownParameterType*/ RTC::SCTP::Parameter::ActionForUnknownParameterType::STOP);

		REQUIRE(parameter3_1->HasInfo() == true);
		REQUIRE(parameter3_1->GetInfoLength() == 2);
		REQUIRE(parameter3_1->GetInfo()[0] == 0x11);
		REQUIRE(parameter3_1->GetInfo()[1] == 0x22);
		// These should be padding.
		REQUIRE(parameter3_1->GetInfo()[2] == 0x00);
		REQUIRE(parameter3_1->GetInfo()[3] == 0x00);

		/* Serialize it. */

		packet->Serialize(sctpCommon::SerializeBuffer, sizeof(sctpCommon::SerializeBuffer));

		std::memset(buffer, 0x00, sizeof(buffer));

		CHECK_SCTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ sctpCommon::SerializeBuffer,
		  /*bufferLength*/ sizeof(sctpCommon::SerializeBuffer),
		  /*length*/ 52,
		  /*sourcePort*/ 10000,
		  /*destinationPort*/ 15999,
		  /*verificationTag*/ 4294967285,
		  /*checksum*/ 5,
		  /*hasValidCrc32cChecksum*/ false,
		  /*chunksCount*/ 3);

		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::DataChunk>() == chunk1);
		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::UnknownChunk>() == chunk2);
		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::HeartbeatAckChunk>() == chunk3);
		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::InitChunk>() == nullptr);
		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::HeartbeatRequestChunk>() == nullptr);
		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::ShutdownCompleteChunk>() == nullptr);

		chunk1 = static_cast<const RTC::SCTP::DataChunk*>(packet->GetChunkAt(0));

		CHECK_SCTP_CHUNK(
		  /*chunk*/ chunk1,
		  /*buffer*/ nullptr,
		  /*bufferLength*/ 20,
		  /*length*/ 20,
		  /*chunkType*/ RTC::SCTP::Chunk::ChunkType::DATA,
		  /*unknownType*/ false,
		  /*actionForUnknownChunkType*/ RTC::SCTP::Chunk::ActionForUnknownChunkType::STOP,
		  /*flags*/ 0b00001011,
		  /*canHaveParameters*/ false,
		  /*parametersCount*/ 0,
		  /*canHaveErrorCauses*/ false,
		  /*errorCausesCount*/ 0);

		REQUIRE(chunk1->GetI() == true);
		REQUIRE(chunk1->GetU() == false);
		REQUIRE(chunk1->GetB() == true);
		REQUIRE(chunk1->GetE() == true);
		REQUIRE(chunk1->GetTsn() == 0x11223344);
		REQUIRE(chunk1->GetStreamId() == 0xFF00);
		REQUIRE(chunk1->GetStreamSequenceNumber() == 0x6677);
		REQUIRE(chunk1->GetPayloadProtocolId() == 0x12341234);
		REQUIRE(chunk1->HasUserDataPayload() == true);
		REQUIRE(chunk1->GetUserDataPayloadLength() == 2);
		REQUIRE(chunk1->GetUserDataPayload()[0] == 0xAB);
		REQUIRE(chunk1->GetUserDataPayload()[1] == 0xCD);

		chunk2 = static_cast<const RTC::SCTP::UnknownChunk*>(packet->GetChunkAt(1));

		CHECK_SCTP_CHUNK(
		  /*chunk*/ chunk2,
		  /*buffer*/ nullptr,
		  /*bufferLength*/ 8,
		  /*length*/ 8,
		  // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
		  /*chunkType*/ static_cast<RTC::SCTP::Chunk::ChunkType>(0xEE),
		  /*unknownType*/ true,
		  /*actionForUnknownChunkType*/ RTC::SCTP::Chunk::ActionForUnknownChunkType::SKIP_AND_REPORT,
		  /*flags*/ 0b00001100,
		  /*canHaveParameters*/ false,
		  /*parametersCount*/ 0,
		  /*canHaveErrorCauses*/ false,
		  /*errorCausesCount*/ 0);

		REQUIRE(chunk2->HasUnknownValue() == true);
		REQUIRE(chunk2->GetUnknownValueLength() == 3);
		REQUIRE(chunk2->GetUnknownValue()[0] == 0xAA);
		REQUIRE(chunk2->GetUnknownValue()[1] == 0xBB);
		REQUIRE(chunk2->GetUnknownValue()[2] == 0xCC);
		// Padding.
		REQUIRE(chunk2->GetUnknownValue()[3] == 0x00);

		chunk3 = static_cast<const RTC::SCTP::HeartbeatAckChunk*>(packet->GetChunkAt(2));

		CHECK_SCTP_CHUNK(
		  /*chunk*/ chunk3,
		  /*buffer*/ nullptr,
		  /*bufferLength*/ 12,
		  /*length*/ 12,
		  /*chunkType*/ RTC::SCTP::Chunk::ChunkType::HEARTBEAT_ACK,
		  /*unknownType*/ false,
		  /*actionForUnknownChunkType*/ RTC::SCTP::Chunk::ActionForUnknownChunkType::STOP,
		  /*flags*/ 0b00000000,
		  /*canHaveParameters*/ true,
		  /*parametersCount*/ 1,
		  /*canHaveErrorCauses*/ false,
		  /*errorCausesCount*/ 0);

		parameter3_1 = static_cast<const RTC::SCTP::HeartbeatInfoParameter*>(chunk3->GetParameterAt(0));

		CHECK_SCTP_PARAMETER(
		  /*parameter*/ parameter3_1,
		  /*buffer*/ nullptr,
		  /*bufferLength*/ 8,
		  /*length*/ 8,
		  /*parameterType*/ RTC::SCTP::Parameter::ParameterType::HEARTBEAT_INFO,
		  /*unknownType*/ false,
		  /*actionForUnknownParameterType*/ RTC::SCTP::Parameter::ActionForUnknownParameterType::STOP);

		REQUIRE(parameter3_1->HasInfo() == true);
		REQUIRE(parameter3_1->GetInfoLength() == 2);
		REQUIRE(parameter3_1->GetInfo()[0] == 0x11);
		REQUIRE(parameter3_1->GetInfo()[1] == 0x22);
		// These should be padding.
		REQUIRE(parameter3_1->GetInfo()[2] == 0x00);
		REQUIRE(parameter3_1->GetInfo()[3] == 0x00);

		/* Clone it. */

		packet.reset(packet->Clone(sctpCommon::CloneBuffer, sizeof(sctpCommon::CloneBuffer)));

		std::memset(sctpCommon::SerializeBuffer, 0x00, sizeof(sctpCommon::SerializeBuffer));

		CHECK_SCTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ sctpCommon::CloneBuffer,
		  /*bufferLength*/ sizeof(sctpCommon::CloneBuffer),
		  /*length*/ 52,
		  /*sourcePort*/ 10000,
		  /*destinationPort*/ 15999,
		  /*verificationTag*/ 4294967285,
		  /*checksum*/ 5,
		  /*hasValidCrc32cChecksum*/ false,
		  /*chunksCount*/ 3);

		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::DataChunk>() != nullptr);
		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::UnknownChunk>() != nullptr);
		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::HeartbeatAckChunk>() != nullptr);
		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::InitChunk>() == nullptr);
		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::HeartbeatRequestChunk>() == nullptr);
		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::ShutdownCompleteChunk>() == nullptr);

		chunk1 = static_cast<const RTC::SCTP::DataChunk*>(packet->GetChunkAt(0));

		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::DataChunk>() == chunk1);

		CHECK_SCTP_CHUNK(
		  /*chunk*/ chunk1,
		  /*buffer*/ nullptr,
		  /*bufferLength*/ 20,
		  /*length*/ 20,
		  /*chunkType*/ RTC::SCTP::Chunk::ChunkType::DATA,
		  /*unknownType*/ false,
		  /*actionForUnknownChunkType*/ RTC::SCTP::Chunk::ActionForUnknownChunkType::STOP,
		  /*flags*/ 0b00001011,
		  /*canHaveParameters*/ false,
		  /*parametersCount*/ 0,
		  /*canHaveErrorCauses*/ false,
		  /*errorCausesCount*/ 0);

		REQUIRE(chunk1->GetI() == true);
		REQUIRE(chunk1->GetU() == false);
		REQUIRE(chunk1->GetB() == true);
		REQUIRE(chunk1->GetE() == true);
		REQUIRE(chunk1->GetTsn() == 0x11223344);
		REQUIRE(chunk1->GetStreamId() == 0xFF00);
		REQUIRE(chunk1->GetStreamSequenceNumber() == 0x6677);
		REQUIRE(chunk1->GetPayloadProtocolId() == 0x12341234);
		REQUIRE(chunk1->HasUserDataPayload() == true);
		REQUIRE(chunk1->GetUserDataPayloadLength() == 2);
		REQUIRE(chunk1->GetUserDataPayload()[0] == 0xAB);
		REQUIRE(chunk1->GetUserDataPayload()[1] == 0xCD);

		chunk2 = static_cast<const RTC::SCTP::UnknownChunk*>(packet->GetChunkAt(1));

		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::UnknownChunk>() == chunk2);

		CHECK_SCTP_CHUNK(
		  /*chunk*/ chunk2,
		  /*buffer*/ nullptr,
		  /*bufferLength*/ 8,
		  /*length*/ 8,
		  // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
		  /*chunkType*/ static_cast<RTC::SCTP::Chunk::ChunkType>(0xEE),
		  /*unknownType*/ true,
		  /*actionForUnknownChunkType*/ RTC::SCTP::Chunk::ActionForUnknownChunkType::SKIP_AND_REPORT,
		  /*flags*/ 0b00001100,
		  /*canHaveParameters*/ false,
		  /*parametersCount*/ 0,
		  /*canHaveErrorCauses*/ false,
		  /*errorCausesCount*/ 0);

		REQUIRE(chunk2->HasUnknownValue() == true);
		REQUIRE(chunk2->GetUnknownValueLength() == 3);
		REQUIRE(chunk2->GetUnknownValue()[0] == 0xAA);
		REQUIRE(chunk2->GetUnknownValue()[1] == 0xBB);
		REQUIRE(chunk2->GetUnknownValue()[2] == 0xCC);
		// Padding.
		REQUIRE(chunk2->GetUnknownValue()[3] == 0x00);

		chunk3 = static_cast<const RTC::SCTP::HeartbeatAckChunk*>(packet->GetChunkAt(2));

		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::HeartbeatAckChunk>() == chunk3);

		CHECK_SCTP_CHUNK(
		  /*chunk*/ chunk3,
		  /*buffer*/ nullptr,
		  /*bufferLength*/ 12,
		  /*length*/ 12,
		  /*chunkType*/ RTC::SCTP::Chunk::ChunkType::HEARTBEAT_ACK,
		  /*unknownType*/ false,
		  /*actionForUnknownChunkType*/ RTC::SCTP::Chunk::ActionForUnknownChunkType::STOP,
		  /*flags*/ 0b00000000,
		  /*canHaveParameters*/ true,
		  /*parametersCount*/ 1,
		  /*canHaveErrorCauses*/ false,
		  /*errorCausesCount*/ 0);

		parameter3_1 = static_cast<const RTC::SCTP::HeartbeatInfoParameter*>(chunk3->GetParameterAt(0));

		CHECK_SCTP_PARAMETER(
		  /*parameter*/ parameter3_1,
		  /*buffer*/ nullptr,
		  /*bufferLength*/ 8,
		  /*length*/ 8,
		  /*parameterType*/ RTC::SCTP::Parameter::ParameterType::HEARTBEAT_INFO,
		  /*unknownType*/ false,
		  /*actionForUnknownParameterType*/ RTC::SCTP::Parameter::ActionForUnknownParameterType::STOP);

		REQUIRE(parameter3_1->HasInfo() == true);
		REQUIRE(parameter3_1->GetInfoLength() == 2);
		REQUIRE(parameter3_1->GetInfo()[0] == 0x11);
		REQUIRE(parameter3_1->GetInfo()[1] == 0x22);
		// These should be padding.
		REQUIRE(parameter3_1->GetInfo()[2] == 0x00);
		REQUIRE(parameter3_1->GetInfo()[3] == 0x00);
	}

	SECTION("Packet::Factory() with chunks succeeds")
	{
		std::unique_ptr<RTC::SCTP::Packet> packet{ RTC::SCTP::Packet::Factory(
			sctpCommon::FactoryBuffer, sizeof(sctpCommon::FactoryBuffer)) };

		CHECK_SCTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ sctpCommon::FactoryBuffer,
		  /*bufferLength*/ sizeof(sctpCommon::FactoryBuffer),
		  /*length*/ 12,
		  /*sourcePort*/ 0,
		  /*destinationPort*/ 0,
		  /*verificationTag*/ 0,
		  /*checksum*/ 0,
		  /*hasValidCrc32cChecksum*/ false,
		  /*chunksCount*/ 0);

		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::InitChunk>() == nullptr);

		/* Modify the packet and add chunks. */

		packet->SetSourcePort(1000);
		packet->SetDestinationPort(6000);
		packet->SetVerificationTag(12345678);
		packet->SetChecksum(0);

		// Chunk 1: INIT, length: 20 bytes.
		auto* const chunk1 = packet->BuildChunkInPlace<RTC::SCTP::InitChunk>();

		chunk1->SetInitiateTag(87654321);
		chunk1->SetAdvertisedReceiverWindowCredit(12345678);
		chunk1->SetNumberOfOutboundStreams(11100);
		chunk1->SetNumberOfInboundStreams(22200);
		chunk1->SetInitialTsn(14141414);

		// Parameter 1.1: IPV4-ADDRESS, length: 8 bytes.
		// NOLINTNEXTLINE(readability-identifier-naming)
		auto* const parameter1_1 = chunk1->BuildParameterInPlace<RTC::SCTP::IPv4AddressParameter>();

		// 192.168.0.3 IPv4 in network order.
		const uint8_t ipBuffer[] = { 0xC0, 0xA8, 0x00, 0x03 };

		parameter1_1->SetIPv4Address(ipBuffer);
		parameter1_1->Consolidate();

		REQUIRE(chunk1->GetFirstParameterOfType<RTC::SCTP::IPv4AddressParameter>() == parameter1_1);

		// Parameter 1.2: COOKIE-PRESERVATIVE, length: 8 bytes.
		// NOLINTNEXTLINE(readability-identifier-naming)
		auto* const parameter1_2 =
		  chunk1->BuildParameterInPlace<RTC::SCTP::CookiePreservativeParameter>();

		parameter1_2->SetLifeSpanIncrement(987654321);
		parameter1_2->Consolidate();

		REQUIRE(chunk1->GetFirstParameterOfType<RTC::SCTP::CookiePreservativeParameter>() == parameter1_2);

		// Consolidate chunk 1 after consolidating its parameters 1.1 and 1.2.
		chunk1->Consolidate();

		REQUIRE(chunk1->GetFirstParameterOfType<RTC::SCTP::IPv4AddressParameter>() == parameter1_1);
		REQUIRE(chunk1->GetFirstParameterOfType<RTC::SCTP::CookiePreservativeParameter>() == parameter1_2);

		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::InitChunk>() == chunk1);

		// Chunk 2: HEARTBEAT-REQUEST, length: 4 bytes.
		auto* const chunk2 = packet->BuildChunkInPlace<RTC::SCTP::HeartbeatRequestChunk>();

		// Parameter 2.1: HEARTBEAT-INFO, length: 4 bytes.
		// NOLINTNEXTLINE(readability-identifier-naming)
		auto* const parameter2_1 = chunk2->BuildParameterInPlace<RTC::SCTP::HeartbeatInfoParameter>();

		// Parameter 2.1: Add 3 bytes of info + 1 byte of padding.
		parameter2_1->SetInfo(sctpCommon::DataBuffer, 3);
		parameter2_1->Consolidate();

		REQUIRE(chunk2->GetFirstParameterOfType<RTC::SCTP::HeartbeatInfoParameter>() == parameter2_1);

		std::memset(sctpCommon::DataBuffer, 0xFF, 3);

		// Consolidate the chunk after consolidating its parameters.
		chunk2->Consolidate();

		REQUIRE(chunk2->GetFirstParameterOfType<RTC::SCTP::HeartbeatInfoParameter>() == parameter2_1);

		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::HeartbeatRequestChunk>() == chunk2);

		// Insert CRC32C checksum.
		packet->WriteCRC32cChecksum();

		const auto crc32cChecksum = packet->GetChecksum();

		// Packet length must be:
		// - Packet header: 12
		// - Chunk 1: 20
		// - Parameter 1.1: 8
		// - Parameter 1.2: 8
		// - Chunk 2: 4
		// - Parameter 2.1: 4 + 3 + 1 = 8
		// - Total: 60

		CHECK_SCTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ sctpCommon::FactoryBuffer,
		  /*bufferLength*/ sizeof(sctpCommon::FactoryBuffer),
		  /*length*/ 60,
		  /*sourcePort*/ 1000,
		  /*destinationPort*/ 6000,
		  /*verificationTag*/ 12345678,
		  /*checksum*/ crc32cChecksum,
		  /*hasValidCrc32cChecksum*/ true,
		  /*chunksCount*/ 2);

		/* Serialize the packet. */

		packet->Serialize(sctpCommon::SerializeBuffer, packet->GetLength());

		std::memset(sctpCommon::FactoryBuffer, 0xAA, sizeof(sctpCommon::FactoryBuffer));

		CHECK_SCTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ sctpCommon::SerializeBuffer,
		  /*bufferLength*/ 60,
		  /*length*/ 60,
		  /*sourcePort*/ 1000,
		  /*destinationPort*/ 6000,
		  /*verificationTag*/ 12345678,
		  /*checksum*/ crc32cChecksum,
		  /*hasValidCrc32cChecksum*/ true,
		  /*chunksCount*/ 2);

		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::InitChunk>() == chunk1);
		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::HeartbeatRequestChunk>() == chunk2);

		/* Clone the packet. */

		packet.reset(packet->Clone(sctpCommon::CloneBuffer, packet->GetLength()));

		std::memset(sctpCommon::SerializeBuffer, 0x00, sizeof(sctpCommon::SerializeBuffer));

		const auto* const obtainedChunk1 =
		  static_cast<const RTC::SCTP::InitChunk*>(packet->GetChunkAt(0));

		// NOLINTNEXTLINE(readability-identifier-naming)
		const auto* const obtainedParameter1_1 =
		  static_cast<const RTC::SCTP::IPv4AddressParameter*>(obtainedChunk1->GetParameterAt(0));

		// NOLINTNEXTLINE(readability-identifier-naming)
		const auto* const obtainedParameter1_2 =
		  static_cast<const RTC::SCTP::CookiePreservativeParameter*>(obtainedChunk1->GetParameterAt(1));

		const auto* const obtainedChunk2 =
		  static_cast<const RTC::SCTP::HeartbeatRequestChunk*>(packet->GetChunkAt(1));

		// NOLINTNEXTLINE(readability-identifier-naming)
		const auto* const obtainedParameter2_1 =
		  static_cast<const RTC::SCTP::HeartbeatInfoParameter*>(obtainedChunk2->GetParameterAt(0));

		CHECK_SCTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ sctpCommon::CloneBuffer,
		  /*bufferLength*/ 60,
		  /*length*/ 60,
		  /*sourcePort*/ 1000,
		  /*destinationPort*/ 6000,
		  /*verificationTag*/ 12345678,
		  /*checksum*/ crc32cChecksum,
		  /*hasValidCrc32cChecksum*/ true,
		  /*chunksCount*/ 2);

		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::InitChunk>() == obtainedChunk1);
		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::HeartbeatRequestChunk>() == obtainedChunk2);

		CHECK_SCTP_CHUNK(
		  /*chunk*/ obtainedChunk1,
		  /*buffer*/ nullptr,
		  /*bufferLength*/ 20 + 8 + 8,
		  /*length*/ 20 + 8 + 8,
		  /*chunkType*/ RTC::SCTP::Chunk::ChunkType::INIT,
		  /*unknownType*/ false,
		  /*actionForUnknownChunkType*/ RTC::SCTP::Chunk::ActionForUnknownChunkType::STOP,
		  /*flags*/ 0b00000000,
		  /*canHaveParameters*/ true,
		  /*parametersCount*/ 2,
		  /*canHaveErrorCauses*/ false,
		  /*errorCausesCount*/ 0);

		REQUIRE(obtainedChunk1->GetInitiateTag() == 87654321);
		REQUIRE(obtainedChunk1->GetAdvertisedReceiverWindowCredit() == 12345678);
		REQUIRE(obtainedChunk1->GetNumberOfOutboundStreams() == 11100);
		REQUIRE(obtainedChunk1->GetNumberOfInboundStreams() == 22200);
		REQUIRE(obtainedChunk1->GetInitialTsn() == 14141414);

		CHECK_SCTP_PARAMETER(
		  /*parameter*/ obtainedParameter1_1,
		  /*buffer*/ nullptr,
		  /*bufferLength*/ 8,
		  /*length*/ 8,
		  /*parameterType*/ RTC::SCTP::Parameter::ParameterType::IPV4_ADDRESS,
		  /*unknownType*/ false,
		  /*actionForUnknownParameterType*/ RTC::SCTP::Parameter::ActionForUnknownParameterType::STOP);

		REQUIRE(obtainedParameter1_1->GetIPv4Address()[0] == 0xC0);
		REQUIRE(obtainedParameter1_1->GetIPv4Address()[1] == 0xA8);
		REQUIRE(obtainedParameter1_1->GetIPv4Address()[2] == 0x00);
		REQUIRE(obtainedParameter1_1->GetIPv4Address()[3] == 0x03);

		CHECK_SCTP_PARAMETER(
		  /*parameter*/ obtainedParameter1_2,
		  /*buffer*/ nullptr,
		  /*bufferLength*/ 8,
		  /*length*/ 8,
		  /*parameterType*/ RTC::SCTP::Parameter::ParameterType::COOKIE_PRESERVATIVE,
		  /*unknownType*/ false,
		  /*actionForUnknownParameterType*/ RTC::SCTP::Parameter::ActionForUnknownParameterType::STOP);

		REQUIRE(obtainedParameter1_2->GetLifeSpanIncrement() == 987654321);

		CHECK_SCTP_CHUNK(
		  /*chunk*/ obtainedChunk2,
		  /*buffer*/ nullptr,
		  /*bufferLength*/ 4 + 8,
		  /*length*/ 4 + 8,
		  /*chunkType*/ RTC::SCTP::Chunk::ChunkType::HEARTBEAT_REQUEST,
		  /*unknownType*/ false,
		  /*actionForUnknownChunkType*/ RTC::SCTP::Chunk::ActionForUnknownChunkType::STOP,
		  /*flags*/ 0b00000000,
		  /*canHaveParameters*/ true,
		  /*parametersCount*/ 1,
		  /*canHaveErrorCauses*/ false,
		  /*errorCausesCount*/ 0);

		CHECK_SCTP_PARAMETER(
		  /*parameter*/ obtainedParameter2_1,
		  /*buffer*/ nullptr,
		  /*bufferLength*/ 8,
		  /*length*/ 8,
		  /*parameterType*/ RTC::SCTP::Parameter::ParameterType::HEARTBEAT_INFO,
		  /*unknownType*/ false,
		  /*actionForUnknownParameterType*/ RTC::SCTP::Parameter::ActionForUnknownParameterType::STOP);

		REQUIRE(obtainedParameter2_1->HasInfo() == true);
		REQUIRE(obtainedParameter2_1->GetInfoLength() == 3);
		REQUIRE(obtainedParameter2_1->GetInfo()[0] == 0x00);
		REQUIRE(obtainedParameter2_1->GetInfo()[1] == 0x01);
		REQUIRE(obtainedParameter2_1->GetInfo()[2] == 0x02);
	}

	SECTION("Packet::Factory() using Packet::AddChunk() succeeds")
	{
		const std::unique_ptr<RTC::SCTP::Packet> packet{ RTC::SCTP::Packet::Factory(
			sctpCommon::FactoryBuffer, 1000) };

		packet->SetSourcePort(1);
		packet->SetDestinationPort(2);
		packet->SetVerificationTag(3);
		packet->SetChecksum(4);

		// 4 bytes chunk.
		const std::unique_ptr<RTC::SCTP::ShutdownCompleteChunk> chunk1{
			RTC::SCTP::ShutdownCompleteChunk::Factory(sctpCommon::FactoryBuffer + 1000, 1000)
		};

		chunk1->SetT(true);

		packet->AddChunk(chunk1.get());

		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::ShutdownCompleteChunk>() != nullptr);
		// NOTE: The stored chunk is not the same as the given one since it's
		// internally cloned.
		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::ShutdownCompleteChunk>() != chunk1.get());

		// Packet length must be:
		// - Packet header: 12
		// - Chunk 1: 4
		// - Total: 16

		CHECK_SCTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ sctpCommon::FactoryBuffer,
		  /*bufferLength*/ 1000,
		  /*length*/ 16,
		  /*sourcePort*/ 1,
		  /*destinationPort*/ 2,
		  /*verificationTag*/ 3,
		  /*checksum*/ 4,
		  /*hasValidCrc32cChecksum*/ false,
		  /*chunksCount*/ 1);

		const auto* const obtainedChunk1 =
		  static_cast<const RTC::SCTP::ShutdownCompleteChunk*>(packet->GetChunkAt(0));

		REQUIRE(packet->GetFirstChunkOfType<RTC::SCTP::ShutdownCompleteChunk>() == obtainedChunk1);

		CHECK_SCTP_CHUNK(
		  /*chunk*/ obtainedChunk1,
		  /*buffer*/ nullptr,
		  /*bufferLength*/ 4,
		  /*length*/ 4,
		  /*chunkType*/ RTC::SCTP::Chunk::ChunkType::SHUTDOWN_COMPLETE,
		  /*unknownType*/ false,
		  /*actionForUnknownChunkType*/ RTC::SCTP::Chunk::ActionForUnknownChunkType::STOP,
		  /*flags*/ 0b00000001,
		  /*canHaveParameters*/ false,
		  /*parametersCount*/ 0,
		  /*canHaveErrorCauses*/ false,
		  /*errorCausesCount*/ 0);

		REQUIRE(obtainedChunk1->GetT() == true);
	}

	SECTION("Packet::AddChunk() throws and leaves the Packet as it was")
	{
		const std::unique_ptr<RTC::SCTP::Packet> packet{ RTC::SCTP::Packet::Factory(
			sctpCommon::FactoryBuffer, 28) };

		// INIT chunk, length: 20 bytes, which exceeds the Packet buffer length.
		const std::unique_ptr<RTC::SCTP::InitChunk> chunk1{ RTC::SCTP::InitChunk::Factory(
			sctpCommon::FactoryBuffer + 1000, 1000) };

		const std::vector<uint8_t> originalBytesAfterHeader(
		  sctpCommon::FactoryBuffer + RTC::SCTP::Packet::CommonHeaderLength,
		  sctpCommon::FactoryBuffer + 32);

		REQUIRE_THROWS_AS(packet->AddChunk(chunk1.get()), MediaSoupTypeError);

		CHECK_SCTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ sctpCommon::FactoryBuffer,
		  /*bufferLength*/ 28,
		  /*length*/ 12,
		  /*sourcePort*/ 0,
		  /*destinationPort*/ 0,
		  /*verificationTag*/ 0,
		  /*checksum*/ 0,
		  /*hasValidCrc32cChecksum*/ false,
		  /*chunksCount*/ 0);

		// Nothing was written after the Packet header.
		REQUIRE(
		  helpers::AreBuffersEqual(
		    sctpCommon::FactoryBuffer + RTC::SCTP::Packet::CommonHeaderLength,
		    originalBytesAfterHeader.size(),
		    originalBytesAfterHeader.data(),
		    originalBytesAfterHeader.size()) == true);

		// INIT chunk, length: 20 bytes, which fits in the Packet buffer but has a
		// parameter being built in place within it (so it needs consolidation).
		const std::unique_ptr<RTC::SCTP::InitChunk> chunk2{ RTC::SCTP::InitChunk::Factory(
			sctpCommon::FactoryBuffer + 1000, 1000) };
		const auto* const parameter2 =
		  chunk2->BuildParameterInPlace<RTC::SCTP::CookiePreservativeParameter>();

		REQUIRE(chunk2->NeedsConsolidation() == true);

		const std::unique_ptr<RTC::SCTP::Packet> packet2{ RTC::SCTP::Packet::Factory(
			sctpCommon::FactoryBuffer + 2000, 1000) };

		REQUIRE_THROWS_AS(packet2->AddChunk(chunk2.get()), MediaSoupError);

		CHECK_SCTP_PACKET(
		  /*packet*/ packet2.get(),
		  /*buffer*/ sctpCommon::FactoryBuffer + 2000,
		  /*bufferLength*/ 1000,
		  /*length*/ 12,
		  /*sourcePort*/ 0,
		  /*destinationPort*/ 0,
		  /*verificationTag*/ 0,
		  /*checksum*/ 0,
		  /*hasValidCrc32cChecksum*/ false,
		  /*chunksCount*/ 0);

		parameter2->Discard();
	}

	SECTION("Packet::AddChunk() throws if the buffer of the chunk covers where it would be cloned")
	{
		// The chunk would be cloned at [212, 232).
		const std::unique_ptr<RTC::SCTP::Packet> packet{ RTC::SCTP::Packet::Factory(
			sctpCommon::FactoryBuffer + 200, 1000) };

		// The bytes of the chunk, [150, 170), don't overlap where it would be
		// cloned, but its buffer, [150, 2000), does.
		const std::unique_ptr<RTC::SCTP::InitChunk> chunk{ RTC::SCTP::InitChunk::Factory(
			sctpCommon::FactoryBuffer + 150, 1850) };

		REQUIRE_THROWS_AS(packet->AddChunk(chunk.get()), MediaSoupTypeError);

		CHECK_SCTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ sctpCommon::FactoryBuffer + 200,
		  /*bufferLength*/ 1000,
		  /*length*/ 12,
		  /*sourcePort*/ 0,
		  /*destinationPort*/ 0,
		  /*verificationTag*/ 0,
		  /*checksum*/ 0,
		  /*hasValidCrc32cChecksum*/ false,
		  /*chunksCount*/ 0);
	}

	SECTION("Packet::BuildChunkInPlace() throws if given chunk exceeds Packet buffer length")
	{
		const std::unique_ptr<RTC::SCTP::Packet> packet{ RTC::SCTP::Packet::Factory(
			sctpCommon::FactoryBuffer, 28) };

		CHECK_SCTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ sctpCommon::FactoryBuffer,
		  /*bufferLength*/ 28,
		  /*length*/ 12,
		  /*sourcePort*/ 0,
		  /*destinationPort*/ 0,
		  /*verificationTag*/ 0,
		  /*checksum*/ 0,
		  /*hasValidCrc32cChecksum*/ false,
		  /*chunksCount*/ 0);

		// Chunk 1: DATA, length: 16 bytes.
		auto* const chunk1 = packet->BuildChunkInPlace<RTC::SCTP::DataChunk>();

		// Adding user data 10 bytes, must throw.
		REQUIRE_THROWS_AS(chunk1->SetUserDataPayload(sctpCommon::DataBuffer, 10), MediaSoupError);

		chunk1->Discard();

		// Chunk 2: INIT, length: 20 bytes. Must throw.
		REQUIRE_THROWS_AS(packet->BuildChunkInPlace<RTC::SCTP::InitChunk>(), MediaSoupError);

		CHECK_SCTP_PACKET(
		  /*packet*/ packet.get(),
		  /*buffer*/ sctpCommon::FactoryBuffer,
		  /*bufferLength*/ 28,
		  /*length*/ 12,
		  /*sourcePort*/ 0,
		  /*destinationPort*/ 0,
		  /*verificationTag*/ 0,
		  /*checksum*/ 0,
		  /*hasValidCrc32cChecksum*/ false,
		  /*chunksCount*/ 0);
	}

	SECTION("Packet::BuildChunkInPlace() and Packet::AddChunk() throw if the Packet needs consolidation")
	{
		const std::unique_ptr<RTC::SCTP::Packet> packet{ RTC::SCTP::Packet::Factory(
			sctpCommon::FactoryBuffer, 1000) };

		REQUIRE(packet->NeedsConsolidation() == false);

		const auto* const chunk1 = packet->BuildChunkInPlace<RTC::SCTP::InitChunk>();

		REQUIRE(packet->NeedsConsolidation() == true);

		// We didn't call `chunk1->Consolidate()` yet so this must throw.
		REQUIRE_THROWS_AS(packet->BuildChunkInPlace<RTC::SCTP::ShutdownCompleteChunk>(), MediaSoupError);

		const std::unique_ptr<RTC::SCTP::ShutdownCompleteChunk> chunk2{
			RTC::SCTP::ShutdownCompleteChunk::Factory(
			  sctpCommon::FactoryBuffer + 1000, sizeof(sctpCommon::FactoryBuffer) - 1000)
		};

		// We didn't call `chunk1->Consolidate()` yet so this must throw.
		REQUIRE_THROWS_AS(packet->AddChunk(chunk2.get()), MediaSoupError);

		chunk1->Consolidate();

		REQUIRE(packet->NeedsConsolidation() == false);

		// This shouldn't throw now.
		const auto* const chunk3 = packet->BuildChunkInPlace<RTC::SCTP::ShutdownCompleteChunk>();

		REQUIRE(packet->NeedsConsolidation() == true);

		chunk3->Consolidate();

		REQUIRE(packet->NeedsConsolidation() == false);

		const std::unique_ptr<RTC::SCTP::ShutdownCompleteChunk> chunk4{
			RTC::SCTP::ShutdownCompleteChunk::Factory(
			  sctpCommon::FactoryBuffer + 1000, sizeof(sctpCommon::FactoryBuffer) - 1000)
		};

		// This shouldn't throw now.
		packet->AddChunk(chunk4.get());

		REQUIRE(packet->NeedsConsolidation() == false);
	}

	SECTION("Chunk::Discard() removes the chunk being built in place")
	{
		const std::unique_ptr<RTC::SCTP::Packet> packet{ RTC::SCTP::Packet::Factory(
			sctpCommon::FactoryBuffer, 1000) };

		const auto* const chunk1 = packet->BuildChunkInPlace<RTC::SCTP::ShutdownCompleteChunk>();

		chunk1->Consolidate();

		REQUIRE(packet->GetLength() == 16);
		REQUIRE(packet->GetChunksCount() == 1);

		auto* const chunk2 = packet->BuildChunkInPlace<RTC::SCTP::InitChunk>();

		// The Packet length doesn't include the chunk being built in place.
		REQUIRE(packet->GetLength() == 16);
		REQUIRE(chunk2->GetLength() == 20);
		REQUIRE(packet->NeedsConsolidation() == true);

		const auto* const parameter =
		  chunk2->BuildParameterInPlace<RTC::SCTP::ForwardTsnSupportedParameter>();

		// The chunk has an ongoing parameter so it cannot be discarded.
		REQUIRE_THROWS_AS(chunk2->Discard(), MediaSoupError);

		REQUIRE(packet->NeedsConsolidation() == true);

		parameter->Consolidate();

		// Now it can be discarded.
		chunk2->Discard();

		REQUIRE(packet->NeedsConsolidation() == false);
		REQUIRE(packet->GetLength() == 16);
		REQUIRE(packet->GetChunksCount() == 1);

		// Another chunk is built in the same place.
		const auto* const chunk3 = packet->BuildChunkInPlace<RTC::SCTP::ShutdownCompleteChunk>();

		REQUIRE(chunk3->GetBuffer() == packet->GetBuffer() + 16);

		chunk3->Consolidate();

		REQUIRE(packet->GetLength() == 20);
		REQUIRE(packet->GetChunksCount() == 2);
		REQUIRE(packet->GetChunkAt(1) == chunk3);

		// `Consolidate()` or `Discard()` can only be called once.
		REQUIRE_THROWS_AS(chunk3->Consolidate(), MediaSoupError);
		REQUIRE_THROWS_AS(chunk3->Discard(), MediaSoupError);
	}

	SECTION("Packet::ComputeLengthFor() succeeds")
	{
		REQUIRE(RTC::SCTP::Packet::ComputeLengthFor(0) == 12);

		const std::unique_ptr<RTC::SCTP::Packet> packet{ RTC::SCTP::Packet::Factory(
			sctpCommon::FactoryBuffer, sizeof(sctpCommon::FactoryBuffer)) };

		auto* const chunk = packet->BuildChunkInPlace<RTC::SCTP::DataChunk>();

		// A payload whose length is not a multiple of 4, so the chunk needs padding.
		chunk->SetUserDataPayload(sctpCommon::DataBuffer, 5);
		chunk->Consolidate();

		const size_t length =
		  RTC::SCTP::Packet::ComputeLengthFor(RTC::SCTP::DataChunk::ComputeLengthFor(5));

		REQUIRE(length == 36);
		REQUIRE(packet->GetLength() == length);
	}
}
