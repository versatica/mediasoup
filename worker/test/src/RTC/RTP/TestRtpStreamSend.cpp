#include "common.hpp"
#include "RTC/Consts.hpp"
#include "RTC/RTCP/packet/AnyPayloadSpecificFeedbackPacket.hpp"
#include "RTC/RTCP/packet/AnyReportPacket.hpp"
#include "RTC/RTCP/packet/CompoundPacket.hpp"
#include "RTC/RTCP/packet/NackPacket.hpp"
#include "RTC/RTCP/packet/Packet.hpp"
#include "RTC/RTCP/packet/SdesPacket.hpp"
#include "RTC/RTCP/packet/SenderReportPacket.hpp"
#include "RTC/RTP/Codecs/AV1.hpp"
#include "RTC/RTP/Codecs/DependencyDescriptor.hpp"
#include "RTC/RTP/Codecs/DependencyDescriptorPayloadDescriptor.hpp"
#include "RTC/RTP/Codecs/PayloadDescriptorHandler.hpp"
#include "RTC/RTP/Codecs/VP8.hpp"
#include "RTC/RTP/Packet.hpp"
#include "RTC/RTP/PacketUtils.hpp"
#include "RTC/RTP/RtpStream.hpp"
#include "RTC/RTP/RtpStreamSend.hpp"
#include "RTC/RTP/RtpTypes.hpp"
#include "test/include/RTC/RTCP/rtcpCommon.hpp"
#include "test/include/RTC/RTP/rtpCommon.hpp"
#include "mocks/include/MockShared.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstring> // std::memcpy()
#include <string>
#include <string_view>
#include <vector>

// #define PERFORMANCE_TEST 1

#ifdef PERFORMANCE_TEST
#include <chrono>
#include <iostream>
#endif

SCENARIO("RtpStreamSend", "[rtp][rtcp][nack][rtpstream][rtpstreamsend]")
{
	rtpCommon::ResetBuffers();

	// Id the AV1 section below gives to the Dependency Descriptor extension. It's
	// `static` because the local class `TestRtpStreamListener` uses it. A local
	// class can only read a non-static local variable of the enclosing function
	// as a plain value. Passing it by reference, for example to `REQUIRE()`,
	// would not compile.
	static constexpr uint8_t DependencyDescriptorId{ 12 };

	constexpr std::string_view RetransmissionTimerLabel{ "rtp-stream-send-retransmissions" };

	// Length of the slice of `rtpCommon::FactoryBuffer` each RTP packet is built
	// on, so that the packets alive at once in a section do not overlap.
	constexpr size_t RtpPacketBufferLength{ 1500 };

	class TestRtpStreamListener : public RTC::RTP::RtpStreamSend::Listener
	{
	public:
		void OnRtpStreamScore(
		  RTC::RTP::RtpStream* /*rtpStream*/, uint8_t /*score*/, uint8_t /*previousScore*/) override
		{
		}

		void OnRtpStreamRetransmitRtpPacket(
		  RTC::RTP::RtpStreamSend* /*rtpStream*/, RTC::RTP::Packet* packet) override
		{
			this->retransmittedPackets.push_back(packet);
			this->retransmittedSequenceNumbers.push_back(packet->GetSequenceNumber());

			// The packet is restored once it has been retransmitted, so whatever it
			// carries must be taken now rather than from the pointer above.
			uint8_t extenLen;

			const auto* const extenValue = packet->GetExtensionValue(DependencyDescriptorId, extenLen);

			if (extenValue)
			{
				this->retransmittedDependencyDescriptors.emplace_back(extenValue, extenValue + extenLen);
			}
			else
			{
				this->retransmittedDependencyDescriptors.emplace_back();
			}
		}

	public:
		std::vector<RTC::RTP::Packet*> retransmittedPackets;
		/**
		 * Sequence number each retransmitted packet was sent with.
		 */
		std::vector<uint16_t> retransmittedSequenceNumbers;
		/**
		 * Dependency Descriptor each retransmitted packet carried when it was sent.
		 */
		std::vector<std::vector<uint8_t>> retransmittedDependencyDescriptors;
	};

	// Build a RTP packet with no payload on the given slice of
	// `rtpCommon::FactoryBuffer`.
	const auto createRtpPacket =
	  [](size_t slice, uint16_t seq, uint32_t timestamp) -> std::unique_ptr<RTC::RTP::Packet>
	{
		REQUIRE((slice + 1) * RtpPacketBufferLength <= sizeof(rtpCommon::FactoryBuffer));

		std::unique_ptr<RTC::RTP::Packet> packet(
		  RTC::RTP::Packet::Factory(
		    rtpCommon::FactoryBuffer + (slice * RtpPacketBufferLength), RtpPacketBufferLength));

		REQUIRE(packet);

		packet->SetPayloadType(123);
		packet->SetSequenceNumber(seq);
		packet->SetTimestamp(timestamp);

		return packet;
	};

	const auto sendRtpPacket =
	  [](
	    // NOTE: clang-tidy suggests passing `streams` by reference but that's
	    // wrong because we create `streams` in place when calling this function.
	    // NOLINTNEXTLINE(performance-unnecessary-value-param)
	    std::vector<std::pair<RTC::RTP::RtpStreamSend*, uint32_t>> streams,
	    RTC::RTP::Packet* packet) -> void
	{
		std::shared_ptr<RTC::RTP::Packet> sharedPacket;

		for (const auto& [stream, ssrc] : streams)
		{
			const auto origSsrc = packet->GetSsrc();

			packet->SetSsrc(ssrc);

			const auto result = stream->ReceivePacket(packet);

			packet->SetSsrc(origSsrc);

			// NOTE: Here we must replicate the behaviour of `Consumer::sendRtpPacket()`
			// in which, if the packet has been stored, we hand a cloned packet (cloned
			// just once and shared by all streams) over to the stream.
			if (result.retransmissionBufferItem)
			{
				if (!sharedPacket)
				{
					sharedPacket = RTC::RTP::PacketUtils::ClonePacket(packet);
				}

				result.retransmissionBufferItem->sharedPacket = sharedPacket;
			}
		}
	};

	const auto checkRtxPacket =
	  [](const RTC::RTP::Packet* rtxPacket, const RTC::RTP::Packet* origPacket) -> void
	{
		REQUIRE(rtxPacket);
		REQUIRE(rtxPacket->GetSequenceNumber() == origPacket->GetSequenceNumber());
		REQUIRE(rtxPacket->GetTimestamp() == origPacket->GetTimestamp());
		REQUIRE(rtxPacket->HasMarker() == origPacket->HasMarker());
	};

	// Gives the Dependency Descriptor extension `room` spare bytes, as
	// `Producer::MangleRtpPacket()` does, so that Consumers filtering layers can
	// write the active decode targets bitmask into it.
	//
	// NOTE: Done before parsing since the descriptor keeps a pointer into the
	// extension, which `SetExtensions()` moves.
	const auto parseAV1RtpPacket =
	  [](
	    RTC::RTP::Packet* packet,
	    RTC::RTP::Codecs::DependencyDescriptor::Context& dependencyDescriptorContext,
	    uint8_t room = 8) -> void
	{
		uint8_t extenLen;

		const auto* const extenValue = packet->GetExtensionValue(DependencyDescriptorId, extenLen);

		REQUIRE(extenValue);

		if (room > 0)
		{
			// NOTE: Zero initialized, so the spare bytes are just zero padding for
			// Dependency Descriptor parsers.
			uint8_t value[RTC::Consts::TwoByteRtpExtensionMaxLength]{};

			std::memcpy(value, extenValue, extenLen);

			const std::vector<RTC::RTP::Packet::Extension> extensions{
				{ RTC::RTP::Types::RtpHeaderExtensionUriType::DEPENDENCY_DESCRIPTOR,
				 DependencyDescriptorId, static_cast<uint8_t>(extenLen + room),
				 value }
			};

			REQUIRE(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::Auto, extensions) == true);
		}

		std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor> dependencyDescriptor;

		packet->ReadDependencyDescriptor(dependencyDescriptor, dependencyDescriptorContext);

		REQUIRE(dependencyDescriptor);

		packet->SetPayloadDescriptorHandler(
		  std::make_unique<RTC::RTP::Codecs::DependencyDescriptorPayloadDescriptorHandler>(
		    std::make_unique<RTC::RTP::Codecs::DependencyDescriptorPayloadDescriptor>(
		      std::move(dependencyDescriptor))));
	};

	// Instant reported by the mocked clock, which sections move to let timers
	// expire.
	int64_t nowUs{ 1000 * 1000 };

	mocks::MockShared shared(/*getTimeUs*/
	                         [&nowUs]() -> int64_t
	                         {
		                         return nowUs;
	                         });

	// For sections with two streams using NACK, since the mocked Shared doesn't
	// allow two alive timers with the same label.
	mocks::MockShared shared2(/*getTimeUs*/
	                          [&nowUs]() -> int64_t
	                          {
		                          return nowUs;
	                          });

	// Move the clock to when the retransmission timer of the stream created with
	// the given Shared is due and let it expire. Answers whether it was running.
	const auto expireRetransmissionTimer =
	  [&nowUs, RetransmissionTimerLabel](mocks::MockShared& streamShared) -> bool
	{
		auto* const timer = streamShared.GetTimer(RetransmissionTimerLabel);

		REQUIRE(timer);

		if (!timer->IsActive())
		{
			return false;
		}

		nowUs = timer->GetExpiresAtMs() * 1000;

		REQUIRE(timer->EvaluateHasExpired());

		return true;
	};

	SECTION("receive NACK and get retransmitted packets")
	{
		// `packet1` [seq:21006, timestamp:1533790901]
		const auto packet1(createRtpPacket(0, 21006, 1533790901));

		// `packet2` [seq:21007, timestamp:1533790901]
		const auto packet2(createRtpPacket(1, 21007, 1533790901));

		packet2->SetMarker(true);

		// `packet3` [seq:21008, timestamp:1533793871]
		const auto packet3(createRtpPacket(2, 21008, 1533793871));

		// `packet4` [seq:21009, timestamp:1533793871]
		const auto packet4(createRtpPacket(3, 21009, 1533793871));

		// `packet5` [seq:21010, timestamp:1533796931]
		const auto packet5(createRtpPacket(4, 21010, 1533796931));

		packet5->SetMarker(true);

		// Create a RtpStreamSend instance.
		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000,
		                                          .useNack   = true };

		TestRtpStreamListener testRtpStreamListener;

		const auto stream = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

		// Receive all the packets (some of them not in order and/or duplicated).
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet1.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet3.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet2.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet3.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet4.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet5.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet5.get());

		// Create a NACK item that requests all the packets.
		const std::unique_ptr<RTC::RTCP::NackPacket> nackPacket(
		  RTC::RTCP::NackPacket::Factory(rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

		nackPacket->SetMediaSsrc(params.ssrc);
		nackPacket->AddItem(21006, 0b0000000000001111);

		REQUIRE(nackPacket->GetItems().at(0).packetId == 21006);
		REQUIRE(nackPacket->GetItems().at(0).lostPacketBitmask == 0b0000000000001111);

		stream->ReceiveRtcpNackPacket(nackPacket.get());

		// The first two requested packets are retransmitted right away.
		REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 2);

		// The rest are retransmitted up to two per expiration of the timer.
		REQUIRE(expireRetransmissionTimer(shared));
		REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 4);

		REQUIRE(expireRetransmissionTimer(shared));
		REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 5);

		// Nothing is left so the timer is not running anymore.
		REQUIRE(expireRetransmissionTimer(shared) == false);

		// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		const auto* const rtxPacket1 = testRtpStreamListener.retransmittedPackets[0];
		const auto* const rtxPacket2 = testRtpStreamListener.retransmittedPackets[1];
		const auto* const rtxPacket3 = testRtpStreamListener.retransmittedPackets[2];
		const auto* const rtxPacket4 = testRtpStreamListener.retransmittedPackets[3];
		const auto* const rtxPacket5 = testRtpStreamListener.retransmittedPackets[4];
		// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

		testRtpStreamListener.retransmittedPackets.clear();

		checkRtxPacket(rtxPacket1, packet1.get());
		checkRtxPacket(rtxPacket2, packet2.get());
		checkRtxPacket(rtxPacket3, packet3.get());
		checkRtxPacket(rtxPacket4, packet4.get());
		checkRtxPacket(rtxPacket5, packet5.get());
	}

	SECTION("receive NACK and get zero retransmitted packets if useNack is not set")
	{
		// `packet1` [seq:21006, timestamp:1533790901]
		const auto packet1(createRtpPacket(0, 21006, 1533790901));

		// `packet2` [seq:21007, timestamp:1533790901]
		const auto packet2(createRtpPacket(1, 21007, 1533790901));

		// `packet3` [seq:21008, timestamp:1533793871]
		const auto packet3(createRtpPacket(2, 21008, 1533793871));

		// `packet4` [seq:21009, timestamp:1533793871]
		const auto packet4(createRtpPacket(3, 21009, 1533793871));

		// `packet5` [seq:21010, timestamp:1533796931]
		const auto packet5(createRtpPacket(4, 21010, 1533796931));

		// Create a RtpStreamSend instance.
		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000,
		                                          .useNack   = false };

		TestRtpStreamListener testRtpStreamListener;

		const auto stream = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

		// Receive all the packets (some of them not in order and/or duplicated).
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet1.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet3.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet2.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet3.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet4.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet5.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet5.get());

		// Create a NACK item that requests all the packets.
		const std::unique_ptr<RTC::RTCP::NackPacket> nackPacket(
		  RTC::RTCP::NackPacket::Factory(rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

		nackPacket->SetMediaSsrc(params.ssrc);
		nackPacket->AddItem(21006, 0b0000000000001111);

		REQUIRE(nackPacket->GetItems().at(0).packetId == 21006);
		REQUIRE(nackPacket->GetItems().at(0).lostPacketBitmask == 0b0000000000001111);

		stream->ReceiveRtcpNackPacket(nackPacket.get());

		REQUIRE(testRtpStreamListener.retransmittedPackets.empty());

		// No retransmission timer is created without NACK.
		REQUIRE(shared.GetTimer(RetransmissionTimerLabel) == nullptr);
	}

	SECTION("receive NACK and get zero retransmitted packets for audio")
	{
		// `packet1` [seq:21006, timestamp:1533790901]
		const auto packet1(createRtpPacket(0, 21006, 1533790901));

		// `packet2` [seq:21007, timestamp:1533790901]
		const auto packet2(createRtpPacket(1, 21007, 1533790901));

		// `packet3` [seq:21008, timestamp:1533793871]
		const auto packet3(createRtpPacket(2, 21008, 1533793871));

		// `packet4` [seq:21009, timestamp:1533793871]
		const auto packet4(createRtpPacket(3, 21009, 1533793871));

		// `packet5` [seq:21010, timestamp:1533796931]
		const auto packet5(createRtpPacket(4, 21010, 1533796931));

		// Create a RtpStreamSend instance.
		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::AUDIO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::OPUS),
		                                          .clockRate = 90000,
		                                          .useNack   = false };

		TestRtpStreamListener testRtpStreamListener;

		const auto stream = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

		// Receive all the packets (some of them not in order and/or duplicated).
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet1.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet3.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet2.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet3.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet4.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet5.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet5.get());

		// Create a NACK item that requests all the packets.
		const std::unique_ptr<RTC::RTCP::NackPacket> nackPacket(
		  RTC::RTCP::NackPacket::Factory(rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

		nackPacket->SetMediaSsrc(params.ssrc);
		nackPacket->AddItem(21006, 0b0000000000001111);

		REQUIRE(nackPacket->GetItems().at(0).packetId == 21006);
		REQUIRE(nackPacket->GetItems().at(0).lostPacketBitmask == 0b0000000000001111);

		stream->ReceiveRtcpNackPacket(nackPacket.get());

		REQUIRE(testRtpStreamListener.retransmittedPackets.empty());
	}

	SECTION("receive NACK in different RtpStreamSend instances and get retransmitted packets")
	{
		// `packet1` [seq:21006, timestamp:1533790901]
		const auto packet1(createRtpPacket(0, 21006, 1533790901));

		// `packet2` [seq:21007, timestamp:1533790901]
		const auto packet2(createRtpPacket(1, 21007, 1533790901));

		// Create two RtpStreamSend instances.
		const std::string mid;
		const RTC::RTP::RtpStream::Params params1{ .ssrc     = 1111,
		                                           .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                           RTC::RTP::Types::MediaKind::VIDEO,
			                                           RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                           .clockRate = 90000,
		                                           .useNack   = true };
		const RTC::RTP::RtpStream::Params params2{ .ssrc     = 2222,
		                                           .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                           RTC::RTP::Types::MediaKind::VIDEO,
			                                           RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                           .clockRate = 90000,
		                                           .useNack   = true };

		TestRtpStreamListener testRtpStreamListener1;
		TestRtpStreamListener testRtpStreamListener2;

		const auto stream1 = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener1), std::addressof(shared), params1, mid);
		const auto stream2 = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener2), std::addressof(shared2), params2, mid);

		// Receive all the packets in both streams.
		sendRtpPacket(
		  {
		    { stream1.get(), params1.ssrc },
        { stream2.get(), params2.ssrc }
    },
		  packet1.get());
		sendRtpPacket(
		  {
		    { stream1.get(), params1.ssrc },
        { stream2.get(), params2.ssrc }
    },
		  packet2.get());

		// Create a NACK item that requests all the packets.
		const std::unique_ptr<RTC::RTCP::NackPacket> nackPacket(
		  RTC::RTCP::NackPacket::Factory(rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

		nackPacket->SetMediaSsrc(params1.ssrc);
		nackPacket->AddItem(21006, 0b0000000000000001);

		REQUIRE(nackPacket->GetItems().at(0).packetId == 21006);
		REQUIRE(nackPacket->GetItems().at(0).lostPacketBitmask == 0b0000000000000001);

		// Process the NACK packet on `stream1`.
		stream1->ReceiveRtcpNackPacket(nackPacket.get());

		REQUIRE(testRtpStreamListener1.retransmittedPackets.size() == 2);
		REQUIRE(expireRetransmissionTimer(shared) == false);

		// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		const auto* rtxPacket1 = testRtpStreamListener1.retransmittedPackets[0];
		const auto* rtxPacket2 = testRtpStreamListener1.retransmittedPackets[1];
		// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

		testRtpStreamListener1.retransmittedPackets.clear();

		checkRtxPacket(rtxPacket1, packet1.get());
		checkRtxPacket(rtxPacket2, packet2.get());

		// Process the NACK packet on `stream2`.
		stream2->ReceiveRtcpNackPacket(nackPacket.get());

		REQUIRE(testRtpStreamListener2.retransmittedPackets.size() == 2);
		REQUIRE(expireRetransmissionTimer(shared2) == false);

		// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		rtxPacket1 = testRtpStreamListener2.retransmittedPackets[0];
		rtxPacket2 = testRtpStreamListener2.retransmittedPackets[1];
		// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

		testRtpStreamListener2.retransmittedPackets.clear();

		checkRtxPacket(rtxPacket1, packet1.get());
		checkRtxPacket(rtxPacket2, packet2.get());
	}

	SECTION("retransmitted packets are correctly encoded [VP8]")
	{
		// VP8 payload descriptors with pictureId 1, 2 and 3.
		// clang-format off
		const uint8_t payload1[] =
		{
			0x80, 0xe0, 0x80, 0x01,
			0xe8, 0x40, 0x7a, 0xd8
		};
		const uint8_t payload2[] =
		{
			0x80, 0xe0, 0x80, 0x02,
			0xe9, 0x40, 0x7a, 0xd8
		};
		const uint8_t payload3[] =
		{
			0x80, 0xe0, 0x80, 0x03,
			0xea, 0x40, 0x7a, 0xd8
		};
		// clang-format on

		// `packet1` [seq:1, timestamp:1]
		const auto packet1(createRtpPacket(0, 1, 1));

		packet1->SetPayload(payload1, sizeof(payload1));

		// `packet2` [seq:2, timestamp:1]
		const auto packet2(createRtpPacket(1, 2, 1));

		packet2->SetPayload(payload2, sizeof(payload2));

		// `packet3` [seq:3, timestamp:1]
		const auto packet3(createRtpPacket(2, 3, 1));

		packet3->SetPayload(payload3, sizeof(payload3));

		// Create two RtpStreamSend instances.
		const std::string mid;
		const RTC::RTP::RtpStream::Params params1{ .ssrc     = 1111,
		                                           .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                           RTC::RTP::Types::MediaKind::VIDEO,
			                                           RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                           .clockRate = 90000,
		                                           .useNack   = true };
		const RTC::RTP::RtpStream::Params params2{ .ssrc     = 2222,
		                                           .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                           RTC::RTP::Types::MediaKind::VIDEO,
			                                           RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                           .clockRate = 90000,
		                                           .useNack   = true };

		TestRtpStreamListener testRtpStreamListener1;
		TestRtpStreamListener testRtpStreamListener2;

		const auto stream1 = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener1), std::addressof(shared), params1, mid);
		const auto stream2 = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener2), std::addressof(shared2), params2, mid);

		// Create two VP8 encoding contexts.
		const RTC::RTP::Codecs::EncodingContext::Params params{ .spatialLayers = 0, .temporalLayers = 3 };

		RTC::RTP::Codecs::VP8::EncodingContext context1(params);

		context1.SetCurrentTemporalLayer(3);
		context1.SetTargetTemporalLayer(3);

		RTC::RTP::Codecs::VP8::EncodingContext context2(params);

		context2.SetCurrentTemporalLayer(0);
		context2.SetTargetTemporalLayer(0);

		// Parse the first packet.
		std::unique_ptr<RTC::RTP::Codecs::VP8::PayloadDescriptor> payloadDescriptor1{
			RTC::RTP::Codecs::VP8::Parse(packet1->GetPayload(), packet1->GetPayloadLength())
		};

		REQUIRE(payloadDescriptor1);
		REQUIRE(payloadDescriptor1->pictureId == 1);

		auto ownedPayloadDescriptorHandler1 =
		  std::make_unique<RTC::RTP::Codecs::VP8::PayloadDescriptorHandler>(std::move(payloadDescriptor1));

		auto* const payloadDescriptorHandler1 = ownedPayloadDescriptorHandler1.get();

		packet1->SetPayloadDescriptorHandler(std::move(ownedPayloadDescriptorHandler1));

		bool marker = false;

		// Process the first packet with `context1`.
		auto forwarded =
		  payloadDescriptorHandler1->Process(std::addressof(context1), packet1.get(), marker);

		REQUIRE(forwarded);

		// Parse the second packet.
		std::unique_ptr<RTC::RTP::Codecs::VP8::PayloadDescriptor> payloadDescriptor2{
			RTC::RTP::Codecs::VP8::Parse(packet2->GetPayload(), packet2->GetPayloadLength())
		};

		REQUIRE(payloadDescriptor2);
		REQUIRE(payloadDescriptor2->pictureId == 2);

		auto ownedPayloadDescriptorHandler2 =
		  std::make_unique<RTC::RTP::Codecs::VP8::PayloadDescriptorHandler>(std::move(payloadDescriptor2));

		auto* const payloadDescriptorHandler2 = ownedPayloadDescriptorHandler2.get();

		packet2->SetPayloadDescriptorHandler(std::move(ownedPayloadDescriptorHandler2));

		// Process the second packet with `context1`.
		forwarded = payloadDescriptorHandler2->Process(std::addressof(context1), packet2.get(), marker);

		REQUIRE(forwarded);

		// Process the second packet for `context2`.
		forwarded = payloadDescriptorHandler2->Process(std::addressof(context2), packet2.get(), marker);

		// It must not be forwarded because the target temporal layer is 0.
		REQUIRE(!forwarded);

		// Parse the third packet.
		std::unique_ptr<RTC::RTP::Codecs::VP8::PayloadDescriptor> payloadDescriptor3{
			RTC::RTP::Codecs::VP8::Parse(packet3->GetPayload(), packet3->GetPayloadLength())
		};

		REQUIRE(payloadDescriptor3);
		REQUIRE(payloadDescriptor3->pictureId == 3);

		auto ownedPayloadDescriptorHandler3 =
		  std::make_unique<RTC::RTP::Codecs::VP8::PayloadDescriptorHandler>(std::move(payloadDescriptor3));

		auto* const payloadDescriptorHandler3 = ownedPayloadDescriptorHandler3.get();

		packet3->SetPayloadDescriptorHandler(std::move(ownedPayloadDescriptorHandler3));

		// Process the third packet for `context1`.
		forwarded = payloadDescriptorHandler3->Process(std::addressof(context1), packet3.get(), marker);

		REQUIRE(forwarded);

		// Receive the third packet in the first stream.
		sendRtpPacket(
		  {
		    { stream1.get(), params1.ssrc }
    },
		  packet3.get());

		// Update current/target temporal layers for `context2`.
		context2.SetCurrentTemporalLayer(3);
		context2.SetTargetTemporalLayer(3);

		forwarded = payloadDescriptorHandler3->Process(std::addressof(context2), packet3.get(), marker);

		REQUIRE(forwarded);

		// Receive the third packet in the second stream.
		sendRtpPacket(
		  {
		    { stream2.get(), params2.ssrc }
    },
		  packet3.get());

		// Create a NACK item that requests the third packet.
		const std::unique_ptr<RTC::RTCP::NackPacket> nackPacket(
		  RTC::RTCP::NackPacket::Factory(rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

		nackPacket->SetMediaSsrc(params1.ssrc);
		nackPacket->AddItem(3, 0b0000000000000000);

		REQUIRE(nackPacket->GetItems().at(0).packetId == 3);
		REQUIRE(nackPacket->GetItems().at(0).lostPacketBitmask == 0b0000000000000000);

		// Process the NACK packet on `stream1`.
		stream1->ReceiveRtcpNackPacket(nackPacket.get());

		REQUIRE(testRtpStreamListener1.retransmittedPackets.size() == 1);

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		const auto* packet = testRtpStreamListener1.retransmittedPackets[0];

		// Parse payload and check pictureId.
		const std::unique_ptr<RTC::RTP::Codecs::VP8::PayloadDescriptor> payloadDescriptor4(
		  RTC::RTP::Codecs::VP8::Parse(packet->GetPayload(), packet->GetPayloadLength()));

		REQUIRE(payloadDescriptor4);
		REQUIRE(payloadDescriptor4->pictureId == 3);

		// Process the NACK packet on `stream2`.
		stream2->ReceiveRtcpNackPacket(nackPacket.get());

		REQUIRE(testRtpStreamListener2.retransmittedPackets.size() == 1);

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		packet = testRtpStreamListener2.retransmittedPackets[0];

		// Parse payload and check pictureId.
		const std::unique_ptr<RTC::RTP::Codecs::VP8::PayloadDescriptor> payloadDescriptor5(
		  RTC::RTP::Codecs::VP8::Parse(packet->GetPayload(), packet->GetPayloadLength()));

		REQUIRE(payloadDescriptor5);
		REQUIRE(payloadDescriptor5->pictureId == 2);
	}

	SECTION("retransmitted packets are correctly encoded [AV1]")
	{
		// <DependencyDescriptor>
		//   startOfFrame: true
		//   endOfFrame: false
		//   frameDependencyTemplateId: 0
		//   frameNumber: 1
		//   templateId: 0
		//   spatialLayer: 0
		//   temporalLayer: 0
		//   <TemplateDependencyStructure>
		//   spatialLayers: 0
		//   temporalLayers: 1
		//   templateIdOffset: 0
		//   decodeTargetCount: 2
		//   <TemplateLayers>
		//     <FrameDependencyTemplate>
		//       spatialLayerId: 0
		//       temporalLayerId: 0
		//       <DecodeTargetIndications> SS </DecodeTargetIndications>
		//       <FrameDiffs>  </FrameDiffs>
		//       <FrameDiffChains> 0 </FrameDiffChains>
		//     <FrameDependencyTemplate>
		//     <FrameDependencyTemplate>
		//       spatialLayerId: 0
		//       temporalLayerId: 0
		//       <DecodeTargetIndications> SS </DecodeTargetIndications>
		//       <FrameDiffs> 2 </FrameDiffs>
		//       <FrameDiffChains> 2 </FrameDiffChains>
		//     </FrameDependencyTemplate>
		//     <FrameDependencyTemplate>
		//       spatialLayerId: 0
		//       temporalLayerId: 1
		//       <DecodeTargetIndications> -D </DecodeTargetIndications>
		//       <FrameDiffs> 1 </FrameDiffs>
		//       <FrameDiffChains> 1 </FrameDiffChains>
		//     </FrameDependencyTemplate>
		//     <FrameDependencyTemplate>
		//       spatialLayerId: 0
		//       temporalLayerId: 1
		//       <DecodeTargetIndications> -D </DecodeTargetIndications>
		//       <FrameDiffs> 1 </FrameDiffs>
		//       <FrameDiffChains> 1 </FrameDiffChains>
		//     </FrameDependencyTemplate>
		//   </TemplateLayers>
		//   </TemplateDependencyStructure>
		// </DependencyDescriptor>
		// clang-format off
		const uint8_t dependencyDescriptorValue1[] =
		{
			0x80, 0x00, 0x01, 0x80,
			0x01, 0x1E, 0xA8, 0x51,
			0x41, 0x01, 0x0C, 0x13,
			0xFC, 0x0B, 0x3C
		};

		// <DependencyDescriptor>
		//   startOfFrame: true
		//   endOfFrame: true
		//   frameDependencyTemplateId: 2
		//   frameNumber: 2
		//   templateId: 2
		//   temporalLayer: 1
		//   spatialLayer: 0
		// </DependencyDescriptor>
		const uint8_t dependencyDescriptorValue2[] =
		{
			0xC2, 0x00, 0x02
		};

		// <DependencyDescriptor>
		//   startOfFrame: false
		//   endOfFrame: true
		//   frameDependencyTemplateId: 0
		//   frameNumber: 3
		//   templateId: 0
		//   spatialLayer: 0
		//   temporalLayer: 0
		// </DependencyDescriptor>
		const uint8_t dependencyDescriptorValue3[] =
		{
			0x40, 0x00, 0x03
		};
		// clang-format on

		RTC::RTP::Types::ExtensionMapping extensionMapping{};

		extensionMapping.dependencyDescriptor = DependencyDescriptorId;

		// Write the given Dependency Descriptor into the packet as its only
		// extension.
		const auto setDependencyDescriptor =
		  [&extensionMapping](RTC::RTP::Packet* packet, const uint8_t* value, size_t len) -> void
		{
			const std::vector<RTC::RTP::Packet::Extension> extensions{
				{ RTC::RTP::Types::RtpHeaderExtensionUriType::DEPENDENCY_DESCRIPTOR,
				 DependencyDescriptorId, static_cast<uint8_t>(len),
				 value }
			};

			REQUIRE(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::OneByte, extensions) == true);

			packet->SetExtensionMapping(extensionMapping);
		};

		// `packet1` [seq:1, timestamp:1]
		const auto packet1(createRtpPacket(0, 1, 1));

		setDependencyDescriptor(
		  packet1.get(), dependencyDescriptorValue1, sizeof(dependencyDescriptorValue1));

		// `packet2` [seq:2, timestamp:1]
		const auto packet2(createRtpPacket(1, 2, 1));

		packet2->SetMarker(true);

		setDependencyDescriptor(
		  packet2.get(), dependencyDescriptorValue2, sizeof(dependencyDescriptorValue2));

		// `packet3` [seq:3, timestamp:1]
		const auto packet3(createRtpPacket(2, 3, 1));

		packet3->SetMarker(true);

		setDependencyDescriptor(
		  packet3.get(), dependencyDescriptorValue3, sizeof(dependencyDescriptorValue3));

		// Create two RtpStreamSend instances.
		const std::string mid;
		const RTC::RTP::RtpStream::Params params1{ .ssrc     = 1111,
		                                           .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                           RTC::RTP::Types::MediaKind::VIDEO,
			                                           RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                           .clockRate = 90000,
		                                           .useNack   = true };
		const RTC::RTP::RtpStream::Params params2{ .ssrc     = 2222,
		                                           .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                           RTC::RTP::Types::MediaKind::VIDEO,
			                                           RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                           .clockRate = 90000,
		                                           .useNack   = true };

		TestRtpStreamListener testRtpStreamListener1;
		TestRtpStreamListener testRtpStreamListener2;

		const auto stream1 = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener1), std::addressof(shared), params1, mid);
		const auto stream2 = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener2), std::addressof(shared2), params2, mid);

		// Create two AV1 encoding contexts.
		const RTC::RTP::Codecs::EncodingContext::Params params{ .spatialLayers = 1, .temporalLayers = 2 };

		RTC::RTP::Codecs::AV1::EncodingContext context1(params);

		context1.SetCurrentSpatialLayer(0);
		context1.SetCurrentTemporalLayer(0);
		context1.SetTargetSpatialLayer(0);
		context1.SetTargetTemporalLayer(0);

		RTC::RTP::Codecs::AV1::EncodingContext context2(params);

		context2.SetCurrentSpatialLayer(0);
		context2.SetCurrentTemporalLayer(0);
		context2.SetTargetSpatialLayer(0);
		context2.SetTargetTemporalLayer(1);

		RTC::RTP::Codecs::DependencyDescriptor::Context dependencyDescriptorContext;

		// Parse the first packet for the sake of having the template dependency
		// structure.
		parseAV1RtpPacket(packet1.get(), dependencyDescriptorContext);

		// Parse the second packet.
		parseAV1RtpPacket(packet2.get(), dependencyDescriptorContext);

		bool marker    = false;
		bool forwarded = false;

		// Process the second packet for `context1`.
		forwarded = packet2->ProcessPayload(std::addressof(context1), marker);

		REQUIRE(!forwarded);

		// Process the second packet with `context2`.
		//
		// NOTE: Not forwarded even though `context2` targets temporal layer 1, since
		// this frame is not a switch point for it (its decode target indications are
		// "-D"). The upgrade happens in `packet3` below, whose indications are "SS".
		forwarded = packet2->ProcessPayload(std::addressof(context2), marker);

		REQUIRE(!forwarded);
		REQUIRE(context2.GetCurrentSpatialLayer() == 0);
		REQUIRE(context2.GetCurrentTemporalLayer() == 0);

		// Parse the third packet.
		parseAV1RtpPacket(packet3.get(), dependencyDescriptorContext);

		// Process the third packet with `context1` and verify current spatial layers.
		forwarded = packet3->ProcessPayload(std::addressof(context1), marker);

		REQUIRE(forwarded);
		REQUIRE(context1.GetCurrentSpatialLayer() == 0);
		REQUIRE(context1.GetCurrentTemporalLayer() == 0);

		packet3->SetSsrc(params1.ssrc);

		// Whenever `packet3` is Nacked on `stream1`, it must always be set a
		// 00000001 (S0_T1) active decode target bitmask.
		const auto result = stream1->ReceivePacket(packet3.get());

		REQUIRE(result.accepted);
		REQUIRE(result.retransmissionBufferItem);

		const std::shared_ptr<RTC::RTP::Packet> sharedPacket =
		  RTC::RTP::PacketUtils::ClonePacket(packet3.get());

		result.retransmissionBufferItem->sharedPacket = sharedPacket;

		// As the Consumer does, hand the item how the packet was rewritten.
		result.retransmissionBufferItem->encoder = std::move(context1.encoder);

		// Process the third packet with `context2` and verify current spatial layers.
		forwarded = packet3->ProcessPayload(std::addressof(context2), marker);

		REQUIRE(forwarded);
		REQUIRE(context2.GetCurrentSpatialLayer() == 0);
		REQUIRE(context2.GetCurrentTemporalLayer() == 1);

		// The Dependency Descriptor rewritten for `context2` must land in `packet3`
		// itself, even though the clone handed over to `stream1` above shares its
		// payload descriptor handler.
		std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor> dependencyDescriptor2;

		packet3->ReadDependencyDescriptor(dependencyDescriptor2, dependencyDescriptorContext);

		REQUIRE(dependencyDescriptor2);
		REQUIRE(dependencyDescriptor2->activeDecodeTargetsBitmask == 0b0000000000000011);

		// And the clone must keep the one that was written for `context1`.
		std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor> dependencyDescriptor3;

		sharedPacket->ReadDependencyDescriptor(dependencyDescriptor3, dependencyDescriptorContext);

		REQUIRE(dependencyDescriptor3);
		REQUIRE(dependencyDescriptor3->activeDecodeTargetsBitmask == 0b0000000000000001);

		// The Consumer of `stream2` is then synced, as it is when its transport
		// reconnects or it is given another stream, which makes the frames it is
		// given follow the ones it already got rather than repeat them. Its
		// retransmissions must carry that numbering and not the one of `stream1`,
		// even though both share this packet and its payload descriptor handler.
		context2.SyncRequired();

		forwarded = packet3->ProcessPayload(std::addressof(context2), marker);

		REQUIRE(forwarded);

		packet3->SetSsrc(params2.ssrc);

		// Whenever `packet3` is Nacked on `stream2`, it must always be set a
		// 00000011 (S0_T1) active decode target bitmask.
		const auto result2 = stream2->ReceivePacket(packet3.get());

		if (result2.retransmissionBufferItem)
		{
			result2.retransmissionBufferItem->sharedPacket = sharedPacket;
			result2.retransmissionBufferItem->encoder      = std::move(context2.encoder);
		}

		// Create a NACK item that requests the third packet.
		const std::unique_ptr<RTC::RTCP::NackPacket> nackPacket(
		  RTC::RTCP::NackPacket::Factory(rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

		nackPacket->SetMediaSsrc(params1.ssrc);
		nackPacket->AddItem(3, 0b0000000000000000);

		REQUIRE(nackPacket->GetItems().at(0).packetId == 3);
		REQUIRE(nackPacket->GetItems().at(0).lostPacketBitmask == 0b0000000000000000);

		// Process the NACK packet on `stream1`.
		stream1->ReceiveRtcpNackPacket(nackPacket.get());

		REQUIRE(testRtpStreamListener1.retransmittedPackets.size() == 1);
		REQUIRE(testRtpStreamListener1.retransmittedDependencyDescriptors.size() == 1);

		// Parse the DD it was retransmitted with and check the bitmask.
		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		std::vector<uint8_t> sent = testRtpStreamListener1.retransmittedDependencyDescriptors[0];

		const auto dependencyDescriptor4 = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(
		    sent.data(), sent.size(), dependencyDescriptorContext));

		REQUIRE(dependencyDescriptor4);
		REQUIRE(dependencyDescriptor4->activeDecodeTargetsBitmask == 0b0000000000000001);

		// Process the NACK packet on `stream2`.
		stream2->ReceiveRtcpNackPacket(nackPacket.get());

		REQUIRE(testRtpStreamListener2.retransmittedPackets.size() == 1);
		REQUIRE(testRtpStreamListener2.retransmittedDependencyDescriptors.size() == 1);

		// Parse the DD it was retransmitted with and check the bitmask.
		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		sent = testRtpStreamListener2.retransmittedDependencyDescriptors[0];

		const auto dependencyDescriptor5 = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(
		    sent.data(), sent.size(), dependencyDescriptorContext));

		REQUIRE(dependencyDescriptor5);
		REQUIRE(dependencyDescriptor5->activeDecodeTargetsBitmask == 0b0000000000000011);

		// And each stream is given the frame number its own Consumer was left
		// with, the synced one being a frame ahead of the other.
		REQUIRE(dependencyDescriptor5->frameNumber == dependencyDescriptor4->frameNumber + 1);

		// And the clone is left with the descriptor as it was received, which is
		// 11 bytes long, rather than with the 4 bytes the rewritten one takes.
		uint8_t restoredLen;

		REQUIRE(sharedPacket->GetExtensionValue(DependencyDescriptorId, restoredLen));
		REQUIRE(restoredLen == 11);
	}

	SECTION("packets get retransmitted as long as they don't exceed MaxRetransmissionDelayForVideoMs")
	{
		const uint32_t clockRate = 90000;
		const uint32_t firstTs   = 1533790901;
		const uint32_t diffTs =
		  RTC::RTP::RtpStreamSend::MaxRetransmissionDelayForVideoMs * clockRate / 1000;
		const uint32_t secondTs = firstTs + diffTs;

		const auto packet1(createRtpPacket(0, 21006, firstTs));
		const auto packet2(createRtpPacket(1, 21007, secondTs - 1));

		// Create a RtpStreamSend instance.
		const std::string mid;
		const RTC::RTP::RtpStream::Params params1{ .ssrc     = 1111,
		                                           .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                           RTC::RTP::Types::MediaKind::VIDEO,
			                                           RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                           .clockRate = clockRate,
		                                           .useNack   = true };

		TestRtpStreamListener testRtpStreamListener;

		const auto stream = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params1, mid);

		// Receive all the packets.
		sendRtpPacket(
		  {
		    { stream.get(), params1.ssrc }
    },
		  packet1.get());
		sendRtpPacket(
		  {
		    { stream.get(), params1.ssrc }
    },
		  packet2.get());

		// Create a NACK item that requests all the packets.
		const std::unique_ptr<RTC::RTCP::NackPacket> nackPacket(
		  RTC::RTCP::NackPacket::Factory(rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

		nackPacket->SetMediaSsrc(params1.ssrc);
		nackPacket->AddItem(21006, 0b0000000000000001);

		REQUIRE(nackPacket->GetItems().at(0).packetId == 21006);
		REQUIRE(nackPacket->GetItems().at(0).lostPacketBitmask == 0b0000000000000001);

		// Process the NACK packet on `stream`.
		stream->ReceiveRtcpNackPacket(nackPacket.get());

		REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 2);
		REQUIRE(expireRetransmissionTimer(shared) == false);

		// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		const auto* const rtxPacket1 = testRtpStreamListener.retransmittedPackets[0];
		const auto* const rtxPacket2 = testRtpStreamListener.retransmittedPackets[1];
		// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

		testRtpStreamListener.retransmittedPackets.clear();

		checkRtxPacket(rtxPacket1, packet1.get());
		checkRtxPacket(rtxPacket2, packet2.get());
	}

	SECTION("packets don't get retransmitted if MaxRetransmissionDelayForVideoMs is exceeded")
	{
		const uint32_t clockRate = 90000;
		const uint32_t firstTs   = 1533790901;
		const uint32_t diffTs =
		  RTC::RTP::RtpStreamSend::MaxRetransmissionDelayForVideoMs * clockRate / 1000;

		// Make second packet arrive more than
		// `RtpStreamSend::MaxRetransmissionDelayForVideoMs` later.
		const uint32_t secondTs = firstTs + diffTs + 100;

		// Send a third packet so it will clean old packets from the buffer.
		const uint32_t thirdTs = firstTs + (2 * diffTs);

		const auto packet1(createRtpPacket(0, 21006, firstTs));
		const auto packet2(createRtpPacket(1, 21007, secondTs));
		const auto packet3(createRtpPacket(2, 21008, thirdTs));

		// Create a RtpStreamSend instance.
		const std::string mid;
		const RTC::RTP::RtpStream::Params params1{ .ssrc     = 1111,
		                                           .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                           RTC::RTP::Types::MediaKind::VIDEO,
			                                           RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                           .clockRate = clockRate,
		                                           .useNack   = true };

		TestRtpStreamListener testRtpStreamListener;

		const auto stream = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params1, mid);

		// Receive all the packets.
		sendRtpPacket(
		  {
		    { stream.get(), params1.ssrc }
    },
		  packet1.get());
		sendRtpPacket(
		  {
		    { stream.get(), params1.ssrc }
    },
		  packet2.get());
		sendRtpPacket(
		  {
		    { stream.get(), params1.ssrc }
    },
		  packet3.get());

		// Create a NACK item that requests all the packets.
		const std::unique_ptr<RTC::RTCP::NackPacket> nackPacket(
		  RTC::RTCP::NackPacket::Factory(rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

		nackPacket->SetMediaSsrc(params1.ssrc);
		nackPacket->AddItem(21006, 0b0000000000000001);

		REQUIRE(nackPacket->GetItems().at(0).packetId == 21006);
		REQUIRE(nackPacket->GetItems().at(0).lostPacketBitmask == 0b0000000000000001);

		// Process the NACK packet on `stream`.
		stream->ReceiveRtcpNackPacket(nackPacket.get());

		// The first requested packet is not stored anymore, which doesn't prevent
		// the second one from being retransmitted right away, so nothing is left.
		REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 1);
		REQUIRE(expireRetransmissionTimer(shared) == false);

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		const auto* const rtxPacket2 = testRtpStreamListener.retransmittedPackets[0];

		testRtpStreamListener.retransmittedPackets.clear();

		checkRtxPacket(rtxPacket2, packet2.get());
	}

	SECTION("packets get removed from the retransmission buffer if seq number of the stream is reset")
	{
		// This scenario reproduces the "too bad sequence number" and "bad sequence
		// number" scenarios in `RtpStream::UpdateSeq()`.
		const auto packet1(createRtpPacket(0, 50001, 1000001));
		const auto packet2(createRtpPacket(1, 50002, 1000002));

		// Third packet has bad sequence number (its seq is more than
		// `RtpStream::MaxDropout` = 3000 older than current max seq) and will be
		// dropped.
		const auto packet3(createRtpPacket(2, 40003, 1000003));

		// Fourth packet has seq = `badSeq` + 1 so will be accepted and will trigger a
		// stream reset.
		const auto packet4(createRtpPacket(3, 40004, 1000004));

		// Create a RtpStreamSend instance.
		const std::string mid;
		const RTC::RTP::RtpStream::Params params1{ .ssrc     = 1111,
		                                           .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                           RTC::RTP::Types::MediaKind::VIDEO,
			                                           RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                           .clockRate = 90000,
		                                           .useNack   = true };

		TestRtpStreamListener testRtpStreamListener;

		const auto stream = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params1, mid);

		sendRtpPacket(
		  {
		    { stream.get(), params1.ssrc }
    },
		  packet1.get());
		sendRtpPacket(
		  {
		    { stream.get(), params1.ssrc }
    },
		  packet2.get());
		sendRtpPacket(
		  {
		    { stream.get(), params1.ssrc }
    },
		  packet3.get());
		sendRtpPacket(
		  {
		    { stream.get(), params1.ssrc }
    },
		  packet4.get());

		// Create a NACK item that requests packets 1 and 2.
		const std::unique_ptr<RTC::RTCP::NackPacket> nackPacket2(
		  RTC::RTCP::NackPacket::Factory(rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

		nackPacket2->SetMediaSsrc(params1.ssrc);
		nackPacket2->AddItem(50001, 0b0000000000000001);

		// Process the NACK packet on `stream`.
		stream->ReceiveRtcpNackPacket(nackPacket2.get());

		REQUIRE(testRtpStreamListener.retransmittedPackets.empty());
	}

	SECTION("packets stored too long ago don't get retransmitted even if no newer packet arrived")
	{
		const auto packet1(createRtpPacket(0, 21006, 1533790901));
		const auto packet2(createRtpPacket(1, 21007, 1533790901));

		// Create a RtpStreamSend instance.
		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000,
		                                          .useNack   = true };

		TestRtpStreamListener testRtpStreamListener;

		const auto stream = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet1.get());

		// The second packet is stored 1 ms later.
		nowUs += 1000;

		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet2.get());

		// Move the clock so the first packet has been stored for longer than
		// `RtpStreamSend::MaxRetransmissionDelayForVideoMs` and the second one
		// exactly for that.
		nowUs += RTC::RTP::RtpStreamSend::MaxRetransmissionDelayForVideoMs * 1000;

		// Create a NACK item that requests both packets.
		const std::unique_ptr<RTC::RTCP::NackPacket> nackPacket(
		  RTC::RTCP::NackPacket::Factory(rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

		nackPacket->SetMediaSsrc(params.ssrc);
		nackPacket->AddItem(21006, 0b0000000000000001);

		stream->ReceiveRtcpNackPacket(nackPacket.get());

		// Only the second packet is retransmitted.
		REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 1);
		REQUIRE(expireRetransmissionTimer(shared) == false);

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		checkRtxPacket(testRtpStreamListener.retransmittedPackets[0], packet2.get());
	}

	SECTION("pending retransmissions not retransmitted don't count towards the limit per iteration")
	{
		const auto packet1(createRtpPacket(0, 21006, 1533790901));

		// No packet with seq 21007 is ever stored.
		const auto packet3(createRtpPacket(2, 21008, 1533790901));

		const auto packet4(createRtpPacket(3, 21009, 1533790901));

		// Create a RtpStreamSend instance.
		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000,
		                                          .useNack   = true };

		TestRtpStreamListener testRtpStreamListener;

		const auto stream = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet1.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet3.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet4.get());

		// Create a NACK item that requests seqs 21006 to 21009.
		const std::unique_ptr<RTC::RTCP::NackPacket> nackPacket(
		  RTC::RTCP::NackPacket::Factory(rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

		nackPacket->SetMediaSsrc(params.ssrc);
		nackPacket->AddItem(21006, 0b0000000000000111);

		stream->ReceiveRtcpNackPacket(nackPacket.get());

		// The missing 21007 doesn't count, so two packets are retransmitted right
		// away and the last one remains pending.
		REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 2);

		REQUIRE(expireRetransmissionTimer(shared));
		REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 3);

		REQUIRE(expireRetransmissionTimer(shared) == false);

		// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		checkRtxPacket(testRtpStreamListener.retransmittedPackets[0], packet1.get());
		checkRtxPacket(testRtpStreamListener.retransmittedPackets[1], packet3.get());
		checkRtxPacket(testRtpStreamListener.retransmittedPackets[2], packet4.get());
		// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
	}

	SECTION("packet requested again while pending is not queued twice")
	{
		const auto packet1(createRtpPacket(0, 21006, 1533790901));
		const auto packet2(createRtpPacket(1, 21007, 1533790901));
		const auto packet3(createRtpPacket(2, 21008, 1533790901));
		const auto packet4(createRtpPacket(3, 21009, 1533790901));

		// Create a RtpStreamSend instance.
		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000,
		                                          .useNack   = true };

		TestRtpStreamListener testRtpStreamListener;

		const auto stream = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet1.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet2.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet3.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet4.get());

		// Create a NACK item that requests all the packets.
		const std::unique_ptr<RTC::RTCP::NackPacket> nackPacket1(
		  RTC::RTCP::NackPacket::Factory(rtcpCommon::FactoryBuffer, 1000));

		nackPacket1->SetMediaSsrc(params.ssrc);
		nackPacket1->AddItem(21006, 0b0000000000000111);

		stream->ReceiveRtcpNackPacket(nackPacket1.get());

		// The first two packets are retransmitted right away and the other two
		// remain pending.
		REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 2);

		// Create a NACK item that requests the third packet, still pending.
		const std::unique_ptr<RTC::RTCP::NackPacket> nackPacket2(
		  RTC::RTCP::NackPacket::Factory(rtcpCommon::FactoryBuffer + 1000, 1000));

		nackPacket2->SetMediaSsrc(params.ssrc);
		nackPacket2->AddItem(21008, 0b0000000000000000);

		stream->ReceiveRtcpNackPacket(nackPacket2.get());

		// Nothing is retransmitted right away since an iteration is scheduled.
		REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 2);

		REQUIRE(expireRetransmissionTimer(shared));
		REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 4);

		// The second request of the third packet was not queued, so nothing is
		// left and the timer is not running anymore.
		REQUIRE(expireRetransmissionTimer(shared) == false);
		REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 4);

		// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		checkRtxPacket(testRtpStreamListener.retransmittedPackets[0], packet1.get());
		checkRtxPacket(testRtpStreamListener.retransmittedPackets[1], packet2.get());
		checkRtxPacket(testRtpStreamListener.retransmittedPackets[2], packet3.get());
		checkRtxPacket(testRtpStreamListener.retransmittedPackets[3], packet4.get());
		// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
	}

	SECTION("pausing the stream discards pending retransmissions")
	{
		const auto packet1(createRtpPacket(0, 21006, 1533790901));
		const auto packet2(createRtpPacket(1, 21007, 1533790901));
		const auto packet3(createRtpPacket(2, 21008, 1533790901));

		// Create a RtpStreamSend instance.
		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000,
		                                          .useNack   = true };

		TestRtpStreamListener testRtpStreamListener;

		const auto stream = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet1.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet2.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet3.get());

		// Create a NACK item that requests all the packets.
		const std::unique_ptr<RTC::RTCP::NackPacket> nackPacket(
		  RTC::RTCP::NackPacket::Factory(rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

		nackPacket->SetMediaSsrc(params.ssrc);
		nackPacket->AddItem(21006, 0b0000000000000011);

		stream->ReceiveRtcpNackPacket(nackPacket.get());

		REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 2);

		stream->Pause();

		// The timer is not running anymore and the third packet is never
		// retransmitted.
		REQUIRE(expireRetransmissionTimer(shared) == false);
		REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 2);
	}

	SECTION("resetting the seq number of the stream discards pending retransmissions")
	{
		const auto packet1(createRtpPacket(0, 50001, 1000001));
		const auto packet2(createRtpPacket(1, 50002, 1000002));
		const auto packet3(createRtpPacket(2, 50003, 1000003));

		// Fourth packet has bad sequence number (its seq is more than
		// `RtpStream::MaxDropout` = 3000 older than current max seq) and will be
		// dropped.
		const auto packet4(createRtpPacket(3, 40004, 1000004));

		// Fifth packet has seq = `badSeq` + 1 so will be accepted and will trigger a
		// stream reset.
		const auto packet5(createRtpPacket(4, 40005, 1000005));

		// Create a RtpStreamSend instance.
		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000,
		                                          .useNack   = true };

		TestRtpStreamListener testRtpStreamListener;

		const auto stream = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet1.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet2.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet3.get());

		// Create a NACK item that requests the first three packets.
		const std::unique_ptr<RTC::RTCP::NackPacket> nackPacket(
		  RTC::RTCP::NackPacket::Factory(rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

		nackPacket->SetMediaSsrc(params.ssrc);
		nackPacket->AddItem(50001, 0b0000000000000011);

		stream->ReceiveRtcpNackPacket(nackPacket.get());

		REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 2);

		// Reset the seq number of the stream while the third one is pending.
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet4.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet5.get());

		// The timer is not running anymore and the pending packet is never
		// retransmitted.
		REQUIRE(expireRetransmissionTimer(shared) == false);
		REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 2);
	}

	SECTION("packets requested by several NACK items are queued in order and only once")
	{
		const auto packet1(createRtpPacket(0, 21006, 1533790901));
		const auto packet2(createRtpPacket(1, 21007, 1533790901));
		const auto packet3(createRtpPacket(2, 21008, 1533790901));
		const auto packet4(createRtpPacket(3, 21009, 1533790901));
		const auto packet5(createRtpPacket(4, 21010, 1533790901));

		// Create a RtpStreamSend instance.
		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000,
		                                          .useNack   = true };

		TestRtpStreamListener testRtpStreamListener;

		const auto stream = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet1.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet2.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet3.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet4.get());
		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet5.get());

		// Create a NACK with a first item that requests packets 3, 4 and 5 and a
		// second one that requests packets 1 and 4.
		const std::unique_ptr<RTC::RTCP::NackPacket> nackPacket(
		  RTC::RTCP::NackPacket::Factory(rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

		nackPacket->SetMediaSsrc(params.ssrc);
		nackPacket->AddItem(21008, 0b0000000000000011);
		nackPacket->AddItem(21006, 0b0000000000000100);

		stream->ReceiveRtcpNackPacket(nackPacket.get());

		REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 2);

		REQUIRE(expireRetransmissionTimer(shared));
		REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 4);

		// Packet 4 was requested twice but queued once, so nothing is left.
		REQUIRE(expireRetransmissionTimer(shared) == false);

		// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		checkRtxPacket(testRtpStreamListener.retransmittedPackets[0], packet3.get());
		checkRtxPacket(testRtpStreamListener.retransmittedPackets[1], packet4.get());
		checkRtxPacket(testRtpStreamListener.retransmittedPackets[2], packet5.get());
		checkRtxPacket(testRtpStreamListener.retransmittedPackets[3], packet1.get());
		// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
	}

	SECTION("packet retransmitted in the last RTT is not retransmitted again")
	{
		// RTT assumed while no Receiver Report has told the real one.
		constexpr int64_t DefaultRttMs{ 100 };

		const auto packet1(createRtpPacket(0, 21006, 1533790901));

		// Create a RtpStreamSend instance.
		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000,
		                                          .useNack   = true };

		TestRtpStreamListener testRtpStreamListener;

		const auto stream = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

		sendRtpPacket(
		  {
		    { stream.get(), params.ssrc }
    },
		  packet1.get());

		// Create a NACK item that requests the packet.
		const std::unique_ptr<RTC::RTCP::NackPacket> nackPacket(
		  RTC::RTCP::NackPacket::Factory(rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

		nackPacket->SetMediaSsrc(params.ssrc);
		nackPacket->AddItem(21006, 0b0000000000000000);

		stream->ReceiveRtcpNackPacket(nackPacket.get());

		REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 1);

		// Right at the end of the RTT the packet is not retransmitted again.
		nowUs += DefaultRttMs * 1000;

		stream->ReceiveRtcpNackPacket(nackPacket.get());

		REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 1);
		REQUIRE(expireRetransmissionTimer(shared) == false);

		// Past the RTT it is.
		nowUs += 1000;

		stream->ReceiveRtcpNackPacket(nackPacket.get());

		REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 2);
		REQUIRE(expireRetransmissionTimer(shared) == false);
	}

	SECTION("duplicated packets are discarded")
	{
		const auto packet(createRtpPacket(0, 50001, 1000001));

		// Create a RtpStreamSend instance.
		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = packet->GetSsrc(),
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000,
		                                          .useNack   = true };

		TestRtpStreamListener testRtpStreamListener;

		const auto stream = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

		auto result = stream->ReceivePacket(packet.get());

		REQUIRE(result.accepted);
		REQUIRE(result.retransmissionBufferItem);

		result = stream->ReceivePacket(packet.get());

		REQUIRE(!result.accepted);
		REQUIRE(!result.retransmissionBufferItem);
	}

	SECTION("packets are not discarded a seq cycle after the timestamp goes back")
	{
		// Scenario based on https://github.com/versatica/mediasoup/issues/2000.
		const auto packet(createRtpPacket(0, 1000, 1000000000));

		// Create a RtpStreamSend instance.
		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = packet->GetSsrc(),
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000,
		                                          .useNack   = true };

		TestRtpStreamListener testRtpStreamListener;

		const auto stream = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

		// Packets stored before the timestamp goes back.
		for (uint16_t seq{ 1000 }; seq < 1010; ++seq)
		{
			packet->SetSequenceNumber(seq);
			packet->SetTimestamp(1000000000 + seq);

			const auto result = stream->ReceivePacket(packet.get());

			REQUIRE(result.accepted);
			REQUIRE(result.retransmissionBufferItem);
		}

		// The timestamp goes back much further than
		// `RtpStreamSend::MaxRetransmissionDelayForVideoMs` and then keeps growing
		// while the seq wraps around until it gets back to the seq of the first
		// packet.
		uint32_t timestamp{ 100000000 };

		for (uint16_t seq{ 1010 }; seq != 1000; ++seq)
		{
			packet->SetSequenceNumber(seq);
			packet->SetTimestamp(timestamp++);

			stream->ReceivePacket(packet.get());
		}

		packet->SetSequenceNumber(1000);
		packet->SetTimestamp(timestamp);

		const auto result = stream->ReceivePacket(packet.get());

		REQUIRE(result.accepted);
		REQUIRE(result.retransmissionBufferItem);
	}

	SECTION("Sender Report RTP timestamp is based on the capture instant when known")
	{
		// Instant reported by the mocked clock, and hence the one at which packets
		// are seen.
		constexpr int64_t PacketAtUs{ 1000 * 1000 };
		constexpr uint32_t PacketTs{ 1533790901 };

		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000 };

		TestRtpStreamListener testRtpStreamListener;

		// Without capture instant, the instant at which the packet was seen is used.
		{
			RTC::RTP::RtpStreamSend stream(
			  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

			const auto packet(createRtpPacket(0, 21006, PacketTs));

			sendRtpPacket(
			  {
			    { std::addressof(stream), params.ssrc }
      },
			  packet.get());

			const std::unique_ptr<RTC::RTCP::CompoundPacket> compoundPacket(
			  RTC::RTCP::CompoundPacket::Factory(
			    rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

			REQUIRE(stream.AddRtcpSenderReportPacket(compoundPacket.get(), PacketAtUs + 1000000));

			const auto* const report =
			  compoundPacket->GetFirstPacketOfType<RTC::RTCP::SenderReportPacket>();

			REQUIRE(report);
			REQUIRE(report->GetRtpTimestamp() == PacketTs + params.clockRate);
		}

		// With capture instant, the extra half second since it is accounted for.
		{
			RTC::RTP::RtpStreamSend stream(
			  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

			const auto packet(createRtpPacket(0, 21006, PacketTs));

			packet->SetCaptureAtUs(PacketAtUs - 500000);

			sendRtpPacket(
			  {
			    { std::addressof(stream), params.ssrc }
      },
			  packet.get());

			const std::unique_ptr<RTC::RTCP::CompoundPacket> compoundPacket(
			  RTC::RTCP::CompoundPacket::Factory(
			    rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

			REQUIRE(stream.AddRtcpSenderReportPacket(compoundPacket.get(), PacketAtUs + 1000000));

			const auto* const report =
			  compoundPacket->GetFirstPacketOfType<RTC::RTCP::SenderReportPacket>();

			REQUIRE(report);
			REQUIRE(report->GetRtpTimestamp() == PacketTs + ((1500 * params.clockRate) / 1000));
		}

		// A capture instant ahead of now, which the estimation may yield, does not
		// make the difference wrap around.
		{
			RTC::RTP::RtpStreamSend stream(
			  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

			const auto packet(createRtpPacket(0, 21006, PacketTs));

			packet->SetCaptureAtUs(PacketAtUs + 3000000);

			sendRtpPacket(
			  {
			    { std::addressof(stream), params.ssrc }
      },
			  packet.get());

			const std::unique_ptr<RTC::RTCP::CompoundPacket> compoundPacket(
			  RTC::RTCP::CompoundPacket::Factory(
			    rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

			REQUIRE(stream.AddRtcpSenderReportPacket(compoundPacket.get(), PacketAtUs + 1000000));

			const auto* const report =
			  compoundPacket->GetFirstPacketOfType<RTC::RTCP::SenderReportPacket>();

			REQUIRE(report);
			REQUIRE(report->GetRtpTimestamp() == PacketTs);
		}
	}

	SECTION("no Sender Report is generated once the stream has stopped sending")
	{
		// Instant reported by the mocked clock, and hence the one at which packets
		// are seen.
		constexpr int64_t PacketAtUs{ 1000 * 1000 };
		constexpr uint32_t PacketTs{ 1533790901 };

		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000 };

		TestRtpStreamListener testRtpStreamListener;

		RTC::RTP::RtpStreamSend stream(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

		// Nothing to report until a packet is sent.
		REQUIRE(!stream.HasRtcpSenderReport(PacketAtUs));

		const auto packet(createRtpPacket(0, 21006, PacketTs));

		sendRtpPacket(
		  {
		    { std::addressof(stream), params.ssrc }
    },
		  packet.get());

		const std::unique_ptr<RTC::RTCP::CompoundPacket> compoundPacket(
		  RTC::RTCP::CompoundPacket::Factory(
		    rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

		// Right at the limit the Sender Report is still generated.
		REQUIRE(stream.HasRtcpSenderReport(
		  PacketAtUs + (RTC::RTP::RtpStreamSend::MaxSenderReportReferenceAgeMs * 1000)));
		REQUIRE(stream.AddRtcpSenderReportPacket(
		  compoundPacket.get(),
		  PacketAtUs + (RTC::RTP::RtpStreamSend::MaxSenderReportReferenceAgeMs * 1000)));

		// Past the limit it is not.
		REQUIRE(!stream.HasRtcpSenderReport(
		  PacketAtUs + ((RTC::RTP::RtpStreamSend::MaxSenderReportReferenceAgeMs + 1) * 1000)));
		REQUIRE(!stream.AddRtcpSenderReportPacket(
		  compoundPacket.get(),
		  PacketAtUs + ((RTC::RTP::RtpStreamSend::MaxSenderReportReferenceAgeMs + 1) * 1000)));
		REQUIRE(compoundPacket->GetPacketsCount() == 1);
	}

	SECTION("no Sender Report is added to a compound packet without room for it")
	{
		// Instant reported by the mocked clock, and hence the one at which packets
		// are seen.
		constexpr int64_t PacketAtUs{ 1000 * 1000 };
		constexpr uint32_t PacketTs{ 1533790901 };

		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000 };

		TestRtpStreamListener testRtpStreamListener;

		RTC::RTP::RtpStreamSend stream(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

		const auto packet(createRtpPacket(0, 21006, PacketTs));

		sendRtpPacket(
		  {
		    { std::addressof(stream), params.ssrc }
    },
		  packet.get());

		// One byte short of a Sender Report.
		const std::unique_ptr<RTC::RTCP::CompoundPacket> compoundPacket(
		  RTC::RTCP::CompoundPacket::Factory(
		    rtcpCommon::FactoryBuffer, RTC::RTCP::SenderReportPacket::SenderReportHeaderLength - 1));

		REQUIRE(!stream.AddRtcpSenderReportPacket(compoundPacket.get(), PacketAtUs + 1000000));
		REQUIRE(compoundPacket->GetPacketsCount() == 0);
		REQUIRE(compoundPacket->GetLength() == 0);
		// Nothing was announced, so nothing is taken note of either.
		REQUIRE(!stream.GetSenderReportMapping().has_value());
	}

	SECTION("Sender Report octet count only counts payload bytes")
	{
		// Instant reported by the mocked clock, and hence the one at which packets
		// are seen.
		constexpr int64_t PacketAtUs{ 1000 * 1000 };
		constexpr uint32_t PacketTs{ 1533790901 };

		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000 };

		TestRtpStreamListener testRtpStreamListener;

		RTC::RTP::RtpStreamSend stream(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

		const auto payloadAndPaddingPacket(createRtpPacket(0, 21006, PacketTs));

		payloadAndPaddingPacket->SetPayload(rtpCommon::DataBuffer, 10);
		payloadAndPaddingPacket->SetPaddingLength(4);

		const auto payloadOnlyPacket(createRtpPacket(1, 21007, PacketTs));

		payloadOnlyPacket->SetPayload(rtpCommon::DataBuffer, 20);

		const auto paddingOnlyPacket(createRtpPacket(2, 21008, PacketTs));

		paddingOnlyPacket->SetPaddingLength(8);

		sendRtpPacket(
		  {
		    { std::addressof(stream), params.ssrc }
    },
		  payloadAndPaddingPacket.get());
		sendRtpPacket(
		  {
		    { std::addressof(stream), params.ssrc }
    },
		  payloadOnlyPacket.get());
		sendRtpPacket(
		  {
		    { std::addressof(stream), params.ssrc }
    },
		  paddingOnlyPacket.get());

		const std::unique_ptr<RTC::RTCP::CompoundPacket> compoundPacket(
		  RTC::RTCP::CompoundPacket::Factory(
		    rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

		REQUIRE(stream.AddRtcpSenderReportPacket(compoundPacket.get(), PacketAtUs + 1000000));

		const auto* const report = compoundPacket->GetFirstPacketOfType<RTC::RTCP::SenderReportPacket>();

		REQUIRE(report);
		REQUIRE(report->GetPacketCount() == 3);
		// RTP headers and padding are left out.
		REQUIRE(report->GetOctetCount() == 10 + 20);
	}

	SECTION(
	  "Sender Report counts the retransmissions sent in the media stream but not the ones sent in the RTX stream")
	{
		constexpr size_t PayloadLength{ 10 };

		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000,
		                                          .useNack   = true };

		TestRtpStreamListener testRtpStreamListener;

		// Forward a run of packets, each one with the same payload length.
		const auto sendPackets =
		  [&](RTC::RTP::RtpStreamSend& stream, uint16_t firstSeq, uint16_t lastSeq) -> void
		{
			for (uint16_t seq{ firstSeq }; seq <= lastSeq; ++seq)
			{
				const auto packet(createRtpPacket(0, seq, 1000));

				packet->SetPayload(rtpCommon::DataBuffer, PayloadLength);

				sendRtpPacket(
				  {
				    { std::addressof(stream), params.ssrc }
        },
				  packet.get());
			}
		};

		// Ask for the retransmission of the first two packets, which go right away
		// since they fit in a single iteration.
		const auto retransmitFirstTwoPackets = [&](RTC::RTP::RtpStreamSend& stream) -> void
		{
			const std::unique_ptr<RTC::RTCP::NackPacket> nackPacket(
			  RTC::RTCP::NackPacket::Factory(rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

			nackPacket->SetMediaSsrc(params.ssrc);
			nackPacket->AddItem(1, 0b0000000000000001);

			stream.ReceiveRtcpNackPacket(nackPacket.get());

			REQUIRE(expireRetransmissionTimer(shared2) == false);
			REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 2);

			testRtpStreamListener.retransmittedPackets.clear();
		};

		// Without RTX.
		{
			RTC::RTP::RtpStreamSend stream(
			  std::addressof(testRtpStreamListener), std::addressof(shared2), params, mid);

			sendPackets(stream, 1, 4);
			retransmitFirstTwoPackets(stream);

			const std::unique_ptr<RTC::RTCP::CompoundPacket> compoundPacket(
			  RTC::RTCP::CompoundPacket::Factory(
			    rtcpCommon::FactoryBuffer + 1000, sizeof(rtcpCommon::FactoryBuffer) - 1000));

			REQUIRE(stream.AddRtcpSenderReportPacket(compoundPacket.get(), nowUs));

			const auto* const report =
			  compoundPacket->GetFirstPacketOfType<RTC::RTCP::SenderReportPacket>();

			// The two retransmissions travel in the media stream, so they count.
			REQUIRE(report);
			REQUIRE(report->GetPacketCount() == 4 + 2);
			REQUIRE(report->GetOctetCount() == (4 + 2) * PayloadLength);
		}

		// With RTX.
		{
			RTC::RTP::RtpStreamSend stream(
			  std::addressof(testRtpStreamListener), std::addressof(shared2), params, mid);

			stream.SetRtx(96, 2222);

			sendPackets(stream, 1, 4);
			retransmitFirstTwoPackets(stream);

			const std::unique_ptr<RTC::RTCP::CompoundPacket> compoundPacket(
			  RTC::RTCP::CompoundPacket::Factory(
			    rtcpCommon::FactoryBuffer + 1000, sizeof(rtcpCommon::FactoryBuffer) - 1000));

			REQUIRE(stream.AddRtcpSenderReportPacket(compoundPacket.get(), nowUs));

			const auto* const report =
			  compoundPacket->GetFirstPacketOfType<RTC::RTCP::SenderReportPacket>();

			// The two retransmissions travel in the RTX stream, so they do not count.
			REQUIRE(report);
			REQUIRE(report->GetPacketCount() == 4);
			REQUIRE(report->GetOctetCount() == 4 * PayloadLength);
		}
	}

	SECTION("RTT is computed from Receiver Reports")
	{
		// The compact NTP representation has 16 bits of seconds, so it wraps around
		// every 65536 seconds.
		constexpr int64_t WrapUs{ 65536 * 1000000LL };

		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000 };

		TestRtpStreamListener testRtpStreamListener;

		RTC::RTP::RtpStreamSend stream(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

		const auto receiveReceiverReport =
		  [&](int64_t receivedAtUs, uint32_t lastSr, uint32_t dlsr) -> std::optional<float>
		{
			const RTC::RTCP::AnyReportPacket::ReportBlock reportBlock{
				.ssrc = params.ssrc, .lastSenderReport = lastSr, .delaySinceLastSenderReport = dlsr
			};

			const auto result = stream.ReceiveRtcpReportBlock(reportBlock, receivedAtUs);

			return result.rttMs;
		};

		// Nothing has been measured yet.
		REQUIRE(!stream.GetRttMs().has_value());

		// The Sender Report is sent 1 second before the wrap, the remote endpoint
		// answers it half a second later, and the Receiver Report arrives right at
		// the wrap.
		REQUIRE(receiveReceiverReport(WrapUs, 0xFFFF0000, 0x8000) == 500.0F);

		REQUIRE(stream.GetRttMs() == 500.0F);

		// No Sender Report was received by the remote endpoint yet, so nothing is
		// measured and the last RTT is kept.
		REQUIRE(receiveReceiverReport(WrapUs, 0, 0) == std::nullopt);

		REQUIRE(stream.GetRttMs() == 500.0F);

		// The remote endpoint answers the Sender Report right away.
		REQUIRE(receiveReceiverReport((10 * 1000000) + 500000, 0x000A0000, 0) == 500.0F);

		REQUIRE(stream.GetRttMs() == 500.0F);

		// A negative RTT yields 1 millisecond.
		REQUIRE(receiveReceiverReport(20 * 1000000, 0x00140000, 0x8000) == 1.0F);

		REQUIRE(stream.GetRttMs() == 1.0F);

		// So does a RTT too small to be true.
		REQUIRE(receiveReceiverReport(20 * 1000000, 0x0013FFFF, 0) == 1.0F);

		REQUIRE(stream.GetRttMs() == 1.0F);
	}

	SECTION("the loss of the uplink of the Producer is not counted as loss of this link")
	{
		// Sequence numbers skipped at once beyond the
		// `RtpStreamSend::MaxUnsentSeqNumbers` that can be remembered.
		constexpr int32_t ForgottenSeqNumbers{ 499 };

		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000 };

		TestRtpStreamListener testRtpStreamListener;

		RTC::RTP::RtpStreamSend stream(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

		// Forward a run of packets leaving out the given sequence numbers, which is
		// what a packet lost on the way from the Producer looks like: nothing is ever
		// sent for it, so the number is skipped.
		const auto sendPackets =
		  [&](uint16_t firstSeq, uint16_t lastSeq, const std::vector<uint16_t>& unsentSeqs) -> void
		{
			for (uint16_t seq{ firstSeq }; seq <= lastSeq; ++seq)
			{
				if (std::ranges::find(unsentSeqs, seq) != unsentSeqs.end())
				{
					continue;
				}

				const auto packet(createRtpPacket(0, seq, 1000));

				sendRtpPacket(
				  {
				    { std::addressof(stream), params.ssrc }
        },
				  packet.get());
			}
		};

		const auto receiveReceiverReport =
		  [&](uint32_t lastSeq, int32_t totalLost) -> std::optional<RTC::RTP::RtpStreamSend::Loss>
		{
			const RTC::RTCP::AnyReportPacket::ReportBlock reportBlock{ .ssrc               = params.ssrc,
			                                                           .totalLost          = totalLost,
			                                                           .extendedHighestSeq = lastSeq };

			const auto result = stream.ReceiveRtcpReportBlock(reportBlock, nowUs);

			return result.loss;
		};

		sendPackets(1, 10, {});

		// The first report measures from the first packet sent, and this one says
		// that everything arrived.
		const auto firstLoss = receiveReceiverReport(10, 0);

		REQUIRE(stream.GetFractionLost() == 0);
		REQUIRE(stream.GetPacketsLost() == 0);
		REQUIRE(stream.GetScore() == 10);
		REQUIRE(firstLoss.has_value());

		// NOLINTNEXTLINE(bugprone-unchecked-optional-access)
		const auto& firstLossValue = firstLoss.value();

		// The interval it covers is the whole run of packets sent so far, rather
		// than nothing at all.
		REQUIRE(firstLossValue.lostPackets == 0);
		REQUIRE(firstLossValue.expectedPackets == 10);

		// Ten more of which two never went out, and the remote endpoint reports
		// exactly those two as lost. Nothing was lost on the way to it, so neither
		// the reported loss nor the score may budge.
		sendPackets(11, 20, { 15, 16 });

		const auto unsentLoss = receiveReceiverReport(20, 2);

		REQUIRE(stream.GetFractionLost() == 0);
		REQUIRE(stream.GetPacketsLost() == 0);
		REQUIRE(stream.GetScore() == 10);
		REQUIRE(unsentLoss.has_value());

		// NOLINTNEXTLINE(bugprone-unchecked-optional-access)
		const auto& unsentLossValue = unsentLoss.value();

		// What is handed out leaves the two that never went out of both counts.
		REQUIRE(unsentLossValue.lostPackets == 0);
		REQUIRE(unsentLossValue.expectedPackets == 8);

		// And now one that never went out plus two that really were lost on the way:
		// of the ten sequence numbers of the interval nine were sent, and two of
		// those did not make it.
		sendPackets(21, 30, { 25 });

		receiveReceiverReport(30, 5);

		REQUIRE(stream.GetFractionLost() == (uint32_t{ 2 } << 8) / 9);
		REQUIRE(stream.GetPacketsLost() == 2);
		REQUIRE(stream.GetScore() < 10);

		// A packet that arrives late fills the hole it had left, so what the remote
		// endpoint reports for it is loss of this link after all.
		sendPackets(31, 40, { 35 });
		sendPackets(35, 35, {});

		receiveReceiverReport(40, 6);

		REQUIRE(stream.GetFractionLost() == (uint32_t{ 1 } << 8) / 10);
		REQUIRE(stream.GetPacketsLost() == 3);

		// A report that got reordered names a stretch of the stream that is already
		// settled, so it is left alone rather than counted a second time. Measuring
		// nothing is not the same as measuring a flawless interval, so the score is
		// left where it was instead of being handed a perfect one.
		const auto scoreBeforeReordered = stream.GetScore();

		REQUIRE(receiveReceiverReport(35, 100).has_value() == false);

		REQUIRE(stream.GetFractionLost() == (uint32_t{ 1 } << 8) / 10);
		REQUIRE(stream.GetPacketsLost() == 3);
		REQUIRE(stream.GetScore() == scoreBeforeReordered);

		// More sequence numbers skipped at once than can be remembered: only the most
		// recent `RtpStreamSend::MaxUnsentSeqNumbers` of them are, and the rest are
		// answered for as if this link had lost them.
		const auto farSeq = static_cast<uint16_t>(
		  42 + static_cast<int32_t>(RTC::RTP::RtpStreamSend::MaxUnsentSeqNumbers) + ForgottenSeqNumbers);

		sendPackets(41, 41, {});
		sendPackets(farSeq, farSeq, {});

		// The remote endpoint misses every single one of the skipped ones.
		receiveReceiverReport(farSeq, 6 + (farSeq - 42));

		// The interval is what was forgotten plus the two packets that did go out.
		REQUIRE(
		  stream.GetFractionLost() == (uint32_t{ ForgottenSeqNumbers } << 8) / (ForgottenSeqNumbers + 2));
		REQUIRE(stream.GetPacketsLost() == 3 + ForgottenSeqNumbers);

		// A jump in the sequence number larger than `RtpStream::MaxDropout` that the
		// next packet confirms is a reset of the numbering. It leaves the remote
		// endpoint counting over a numbering that is not ours anymore, so the next
		// report can only become the new mark. What was lost before it is still
		// lost, though.
		sendPackets(5998, 5999, {});

		REQUIRE(stream.GetFractionLost() == 0);
		REQUIRE(stream.GetPacketsLost() == 3 + ForgottenSeqNumbers);

		sendPackets(6000, 6009, {});

		const auto scoreBeforeReseed = stream.GetScore();

		// Whatever it has counted as lost so far says nothing about this numbering,
		// so it measures nothing and the score is not handed a flawless interval
		// either.
		REQUIRE(receiveReceiverReport(6009, 10000).has_value() == false);

		REQUIRE(stream.GetFractionLost() == 0);
		REQUIRE(stream.GetPacketsLost() == 3 + ForgottenSeqNumbers);
		REQUIRE(stream.GetScore() == scoreBeforeReseed);

		// And from that mark onwards it is measured again.
		sendPackets(6010, 6019, {});

		receiveReceiverReport(6019, 10002);

		REQUIRE(stream.GetFractionLost() == (uint32_t{ 2 } << 8) / 10);
		REQUIRE(stream.GetPacketsLost() == 5 + ForgottenSeqNumbers);

		// A pause stops measuring, since nothing is being sent, but the numbering goes
		// on where it was, so nothing else is forgotten.
		stream.Pause();

		REQUIRE(stream.GetFractionLost() == 0);
		REQUIRE(stream.GetPacketsLost() == 5 + ForgottenSeqNumbers);

		// Which is why what the remote endpoint reports once the stream resumes is a
		// difference against what it reported before the pause, and not its whole
		// count all over again.
		stream.Resume();

		sendPackets(6020, 6029, {});

		receiveReceiverReport(6029, 10003);

		REQUIRE(stream.GetFractionLost() == (uint32_t{ 1 } << 8) / 10);
		REQUIRE(stream.GetPacketsLost() == 6 + ForgottenSeqNumbers);

		// A report whose count of lost packets goes down is one where holes counted
		// before got filled in, which may well be packets the sender's uplink lost
		// and that were never charged to this link. So neither what is reported nor
		// what is handed out goes backwards, since otherwise the BWE would be told
		// about a path other than the one from us to the remote endpoint.
		sendPackets(6030, 6039, {});

		const auto duplicatesLoss = receiveReceiverReport(6039, 10001);

		REQUIRE(stream.GetFractionLost() == 0);
		REQUIRE(stream.GetPacketsLost() == 6 + ForgottenSeqNumbers);
		REQUIRE(duplicatesLoss.has_value());

		// NOLINTNEXTLINE(bugprone-unchecked-optional-access)
		const auto& duplicatesLossValue = duplicatesLoss.value();

		REQUIRE(duplicatesLossValue.lostPackets == 0);
		REQUIRE(duplicatesLossValue.expectedPackets == 10);
	}

	SECTION("a Receiver Report ahead of what was sent is ignored")
	{
		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000 };

		TestRtpStreamListener testRtpStreamListener;

		RTC::RTP::RtpStreamSend stream(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

		const auto sendPackets = [&](uint16_t firstSeq, uint16_t lastSeq) -> void
		{
			for (uint16_t seq{ firstSeq }; seq <= lastSeq; ++seq)
			{
				const auto packet(createRtpPacket(0, seq, 1000));

				sendRtpPacket(
				  {
				    { std::addressof(stream), params.ssrc }
        },
				  packet.get());
			}
		};

		const auto receiveReceiverReport =
		  [&](uint32_t lastSeq, int32_t totalLost) -> std::optional<RTC::RTP::RtpStreamSend::Loss>
		{
			const RTC::RTCP::AnyReportPacket::ReportBlock reportBlock{ .ssrc               = params.ssrc,
			                                                           .totalLost          = totalLost,
			                                                           .extendedHighestSeq = lastSeq };

			const auto result = stream.ReceiveRtcpReportBlock(reportBlock, nowUs);

			return result.loss;
		};

		sendPackets(1, 10);

		REQUIRE(receiveReceiverReport(10, 0).has_value());

		sendPackets(11, 20);

		// The remote endpoint cannot have seen a packet that was never sent, so the
		// report is broken and measures nothing.
		REQUIRE(receiveReceiverReport(5000, 0).has_value() == false);

		REQUIRE(stream.GetPacketsLost() == 0);

		// It leaves no mark either, so the next valid report is measured as usual.
		REQUIRE(receiveReceiverReport(20, 2).has_value());

		REQUIRE(stream.GetPacketsLost() == 2);
	}

	SECTION("repaired packets are discounted from the reported loss only when RTX is used")
	{
		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000,
		                                          .useNack   = true };

		TestRtpStreamListener testRtpStreamListener;

		// Forward a run of packets.
		const auto sendPackets =
		  [&](RTC::RTP::RtpStreamSend& stream, uint16_t firstSeq, uint16_t lastSeq) -> void
		{
			for (uint16_t seq{ firstSeq }; seq <= lastSeq; ++seq)
			{
				const auto packet(createRtpPacket(0, seq, 1000));

				sendRtpPacket(
				  {
				    { std::addressof(stream), params.ssrc }
        },
				  packet.get());
			}
		};

		const auto receiveReceiverReport =
		  [&](RTC::RTP::RtpStreamSend& stream, uint32_t lastSeq, int32_t totalLost) -> void
		{
			const RTC::RTCP::AnyReportPacket::ReportBlock reportBlock{ .ssrc               = params.ssrc,
			                                                           .totalLost          = totalLost,
			                                                           .extendedHighestSeq = lastSeq };

			stream.ReceiveRtcpReportBlock(reportBlock, nowUs);
		};

		// Without RTX.
		{
			RTC::RTP::RtpStreamSend stream(
			  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

			sendPackets(stream, 1, 10);

			// The remote endpoint misses the first eight packets and the first five of
			// them are retransmitted.
			const std::unique_ptr<RTC::RTCP::NackPacket> nackPacket(
			  RTC::RTCP::NackPacket::Factory(rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

			nackPacket->SetMediaSsrc(params.ssrc);
			nackPacket->AddItem(1, 0b0000000000001111);

			stream.ReceiveRtcpNackPacket(nackPacket.get());

			REQUIRE(expireRetransmissionTimer(shared));
			REQUIRE(expireRetransmissionTimer(shared));
			REQUIRE(expireRetransmissionTimer(shared) == false);
			REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 5);

			testRtpStreamListener.retransmittedPackets.clear();

			// The retransmissions travel as the very packets they repair, so the remote
			// endpoint counts them as received and reports only the three that never
			// made it. That is all this link lost, and nothing else may be discounted
			// from it: 3 lost out of 10 sent gives round(0.7^4 * 10) = 2.
			receiveReceiverReport(stream, 10, 3);

			REQUIRE(stream.GetScore() == 2);
		}

		// With RTX.
		{
			RTC::RTP::RtpStreamSend stream(
			  std::addressof(testRtpStreamListener), std::addressof(shared2), params, mid);

			stream.SetRtx(96, 2222);

			sendPackets(stream, 1, 10);

			// The remote endpoint misses the first three packets and all of them are
			// retransmitted.
			const std::unique_ptr<RTC::RTCP::NackPacket> nackPacket(
			  RTC::RTCP::NackPacket::Factory(rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

			nackPacket->SetMediaSsrc(params.ssrc);
			nackPacket->AddItem(1, 0b0000000000000011);

			stream.ReceiveRtcpNackPacket(nackPacket.get());

			REQUIRE(expireRetransmissionTimer(shared2));
			REQUIRE(expireRetransmissionTimer(shared2) == false);
			REQUIRE(testRtpStreamListener.retransmittedPackets.size() == 3);

			testRtpStreamListener.retransmittedPackets.clear();

			// The retransmissions travel in the RTX stream, so the remote endpoint keeps
			// counting the three packets as lost and the repair is discounted here: the
			// three repaired ones weigh (1 / 1.3)^4 each, which leaves 1 lost out of 10
			// sent and gives round(0.9^4 * 10) = 7.
			receiveReceiverReport(stream, 10, 3);

			REQUIRE(stream.GetScore() == 7);
		}
	}

	SECTION("the loss of the RTX stream is measured apart from the media")
	{
		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000,
		                                          .useNack   = true };

		TestRtpStreamListener testRtpStreamListener;

		RTC::RTP::RtpStreamSend stream(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

		stream.SetRtx(96, 2222);

		const auto receiveRtxReportBlock =
		  [&stream](uint32_t lastSeq, int32_t totalLost) -> std::optional<RTC::RTP::RtpStreamSend::Loss>
		{
			const RTC::RTCP::AnyReportPacket::ReportBlock reportBlock{ .ssrc               = 2222,
			                                                           .totalLost          = totalLost,
			                                                           .extendedHighestSeq = lastSeq };

			return stream.ReceiveRtxRtcpReportBlock(reportBlock);
		};

		// No RTX packet has been sent yet.
		REQUIRE(receiveRtxReportBlock(1000, 0).has_value() == false);

		for (uint16_t seq{ 1 }; seq <= 10; ++seq)
		{
			const auto packet(createRtpPacket(0, seq, 1000));

			sendRtpPacket(
			  {
			    { std::addressof(stream), params.ssrc }
      },
			  packet.get());
		}

		// The first five packets are retransmitted.
		const std::unique_ptr<RTC::RTCP::NackPacket> nackPacket(
		  RTC::RTCP::NackPacket::Factory(rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

		nackPacket->SetMediaSsrc(params.ssrc);
		nackPacket->AddItem(1, 0b0000000000001111);

		stream.ReceiveRtcpNackPacket(nackPacket.get());

		REQUIRE(expireRetransmissionTimer(shared));
		REQUIRE(expireRetransmissionTimer(shared));
		REQUIRE(expireRetransmissionTimer(shared) == false);
		REQUIRE(testRtpStreamListener.retransmittedSequenceNumbers.size() == 5);

		const uint16_t firstRtxSeq = testRtpStreamListener.retransmittedSequenceNumbers.front();
		const uint16_t lastRtxSeq  = testRtpStreamListener.retransmittedSequenceNumbers.back();

		REQUIRE(lastRtxSeq == static_cast<uint16_t>(firstRtxSeq + 4));

		// Two of the five RTX packets are lost.
		const auto loss = receiveRtxReportBlock(lastRtxSeq, 2);

		REQUIRE(loss.has_value());

		// NOLINTNEXTLINE(bugprone-unchecked-optional-access)
		const auto& lossValue = loss.value();

		REQUIRE(lossValue.lostPackets == 2);
		REQUIRE(lossValue.expectedPackets == 5);

		// None of it touches the media.
		REQUIRE(stream.GetFractionLost() == 0);
		REQUIRE(stream.GetPacketsLost() == 0);
		REQUIRE(stream.GetScore() == 10);

		// A report block that got reordered measures nothing.
		REQUIRE(receiveRtxReportBlock(firstRtxSeq, 1).has_value() == false);

		// The last five packets are retransmitted.
		const std::unique_ptr<RTC::RTCP::NackPacket> secondNackPacket(
		  RTC::RTCP::NackPacket::Factory(rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer)));

		secondNackPacket->SetMediaSsrc(params.ssrc);
		secondNackPacket->AddItem(6, 0b0000000000001111);

		stream.ReceiveRtcpNackPacket(secondNackPacket.get());

		REQUIRE(expireRetransmissionTimer(shared));
		REQUIRE(expireRetransmissionTimer(shared));
		REQUIRE(expireRetransmissionTimer(shared) == false);
		REQUIRE(testRtpStreamListener.retransmittedSequenceNumbers.size() == 10);

		const uint16_t secondLastRtxSeq = testRtpStreamListener.retransmittedSequenceNumbers.back();

		REQUIRE(secondLastRtxSeq == static_cast<uint16_t>(lastRtxSeq + 5));

		// None of the five new RTX packets is lost, and one of the two lost before
		// arrived late, so the RTX stream gives back one packet lost.
		const auto secondLoss = receiveRtxReportBlock(secondLastRtxSeq, 1);

		REQUIRE(secondLoss.has_value());

		// NOLINTNEXTLINE(bugprone-unchecked-optional-access)
		const auto& secondLossValue = secondLoss.value();

		REQUIRE(secondLossValue.lostPackets == -1);
		REQUIRE(secondLossValue.expectedPackets == 5);

		// A report block about no new RTX packet measures nothing, even if it tells
		// about some more loss.
		REQUIRE(receiveRtxReportBlock(secondLastRtxSeq, 3).has_value() == false);
	}

	SECTION("key frame requests are counted by type")
	{
		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000 };

		TestRtpStreamListener testRtpStreamListener;

		RTC::RTP::RtpStreamSend stream(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

		stream.ReceiveRtcpKeyFrameRequest(RTC::RTCP::AnyPayloadSpecificFeedbackPacket::MessageType::PLI);
		stream.ReceiveRtcpKeyFrameRequest(RTC::RTCP::AnyPayloadSpecificFeedbackPacket::MessageType::PLI);
		stream.ReceiveRtcpKeyFrameRequest(RTC::RTCP::AnyPayloadSpecificFeedbackPacket::MessageType::FIR);
		// Not a key frame request, so it counts as neither.
		stream.ReceiveRtcpKeyFrameRequest(RTC::RTCP::AnyPayloadSpecificFeedbackPacket::MessageType::AFB);

		REQUIRE(stream.GetPliCount() == 2);
		REQUIRE(stream.GetFirCount() == 1);
	}

	SECTION("SDES chunk carries the CNAME and takes the length it announces")
	{
		const std::string mid;
		const RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000,
		                                          .cname     = "test-cname" };

		TestRtpStreamListener testRtpStreamListener;

		const RTC::RTP::RtpStreamSend stream(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

		// SSRC (4), item type and length (2), "test-cname" (10) and the null octet
		// (1), padded to 4 bytes.
		REQUIRE(stream.GetRtcpSdesChunkLength() == 20);

		const std::unique_ptr<RTC::RTCP::SdesPacket> sdesPacket(
		  RTC::RTCP::SdesPacket::Factory(rtcpCommon::FactoryBuffer, 1000));

		const size_t lengthBefore = sdesPacket->GetLength();

		REQUIRE(stream.AddRtcpSdesChunk(sdesPacket.get()));
		REQUIRE(sdesPacket->GetLength() - lengthBefore == stream.GetRtcpSdesChunkLength());

		const auto items = sdesPacket->GetItems();

		REQUIRE(items.size() == 1);
		REQUIRE(items.at(0).ssrc == params.ssrc);
		REQUIRE(items.at(0).type == RTC::RTCP::SdesPacket::ItemType::CNAME);
		REQUIRE(items.at(0).value == "test-cname");

		// A SDES packet with no room for the whole chunk is left untouched.
		const std::unique_ptr<RTC::RTCP::SdesPacket> shortSdesPacket(
		  RTC::RTCP::SdesPacket::Factory(
		    rtcpCommon::FactoryBuffer + 1000,
		    RTC::RTCP::Packet::CommonHeaderLength + stream.GetRtcpSdesChunkLength() - 4));

		REQUIRE(!stream.AddRtcpSdesChunk(shortSdesPacket.get()));
		REQUIRE(shortSdesPacket->GetNumberOfChunks() == 0);
		REQUIRE(shortSdesPacket->GetLength() == RTC::RTCP::Packet::CommonHeaderLength);

		// So is a SDES packet that already has the most chunks it can count.
		const std::unique_ptr<RTC::RTCP::SdesPacket> fullSdesPacket(
		  RTC::RTCP::SdesPacket::Factory(rtcpCommon::FactoryBuffer + 2000, 1000));

		for (uint32_t ssrc{ 1 }; ssrc <= RTC::RTCP::SdesPacket::MaxChunks; ++ssrc)
		{
			fullSdesPacket->AddChunk(ssrc);
		}

		REQUIRE(!stream.AddRtcpSdesChunk(fullSdesPacket.get()));
		REQUIRE(fullSdesPacket->GetNumberOfChunks() == RTC::RTCP::SdesPacket::MaxChunks);
	}

#ifdef PERFORMANCE_TEST
	SECTION("performance")
	{
		// Create a RtpStreamSend instance.
		const std::string mid;

		TestRtpStreamListener testRtpStreamListener;
		RTC::RTP::RtpStream::Params params{ .ssrc     = 1111,
		                                    .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                    RTC::RTP::Types::MediaKind::VIDEO,
			                                    RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                    .clockRate = 90000,
		                                    .useNack   = true };

		const auto stream1 = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener), std::addressof(shared), params, mid);

		const size_t iterations = 10000000;

		auto start = std::chrono::system_clock::now();

		for (size_t i = 0; i < iterations; i++)
		{
			// Create packet.
			const auto packet(createRtpPacket(0, 21006, 1533790901));

			packet->SetSsrc(1111);

			const std::shared_ptr<RTC::RTP::Packet> sharedPacket =
			  RTC::RTP::PacketUtils::ClonePacket(packet.get());

			stream1->ReceivePacket(packet.get());
		}

		std::chrono::duration<double> dur = std::chrono::system_clock::now() - start;

		std::cout << "nullptr && initialized shared_ptr: \t" << dur.count() << " seconds" << std::endl;

		params.mimeType = RTC::RTP::Types::RtpCodecMimeType(
		  RTC::RTP::Types::MediaKind::AUDIO, RTC::RTP::Types::RtpCodecMimeSubtype::OPUS);

		const auto stream2 = std::make_unique<RTC::RTP::RtpStreamSend>(
		  std::addressof(testRtpStreamListener), std::addressof(shared2), params, mid);

		start = std::chrono::system_clock::now();

		for (size_t i = 0; i < iterations; i++)
		{
			const std::shared_ptr<RTC::RTP::Packet> sharedPacket{ nullptr };

			// Create packet.
			const auto packet(createRtpPacket(0, 21006, 1533790901));

			packet->SetSsrc(1111);

			stream2->ReceivePacket(packet.get());
		}

		dur = std::chrono::system_clock::now() - start;

		std::cout << "raw && empty shared_ptr duration: \t" << dur.count() << " seconds" << std::endl;
	}
#endif
}
