#include "common.hpp"
#include "RTC/RTP/Packet.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>

SCENARIO("Consumer extension ID collides with an unmapped extension", "[rtp][packet]")
{
	alignas(4) std::array<uint8_t, 24> buffer{};
	size_t paddingSize{ 0 };

	SECTION("One-byte extensions")
	{
		buffer      = { 0x90, 0x60, 0, 1, 0,    0,    0,    1,    0,    0, 0, 1,
		                0xbe, 0xde, 0, 2, 0x40, 0xaa, 0x51, 0xbb, 0xcc, 0, 0, 0 };
		paddingSize = 2;
	}

	SECTION("Two-byte extensions")
	{
		buffer      = { 0x90, 0x60, 0, 1, 0, 0, 0,    1, 0, 0,    0,    1,
		                0x10, 0,    0, 2, 4, 1, 0xaa, 5, 2, 0xbb, 0xcc, 0 };
		paddingSize = 3;
	}

	const auto original = buffer;
	const std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Parse(
		buffer.data(), buffer.size()) };
	std::array<uint8_t, 15> remap{};
	RTC::RTP::Packet::EgressRewriteUndo undo;

	REQUIRE(packet);

	remap.at(4) = RTC::RTP::Packet::PadExtensionId;
	remap.at(5) = 4;

	packet->ApplyEgressRewrite(97, remap, {}, undo);

	for (size_t i{ 0 }; i < paddingSize; ++i)
	{
		REQUIRE(buffer.at(16 + i) == 0);
	}

	const std::unique_ptr<RTC::RTP::Packet> wire{ RTC::RTP::Packet::Parse(buffer.data(), buffer.size()) };
	
	REQUIRE(wire);
	REQUIRE(!wire->HasExtension(5));

	uint8_t len;
	const auto* const value = wire->GetExtensionValue(4, len);

	REQUIRE(value);
	REQUIRE(len == 2);
	REQUIRE(value[0] == 0xbb);
	REQUIRE(value[1] == 0xcc);

	packet->RevertEgressRewrite(undo);

	REQUIRE(buffer == original);
	REQUIRE(packet->HasExtension(4));
	REQUIRE(packet->HasExtension(5));
}
