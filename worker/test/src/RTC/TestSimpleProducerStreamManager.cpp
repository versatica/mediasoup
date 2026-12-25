#include "common.hpp"
#include "RTC/ConsumerTypes.hpp"
#include "RTC/ProducerStreamManager.hpp"
#include "RTC/RTCP/packet/Packet.hpp"
#include "RTC/RTP/Codecs/DependencyDescriptor.hpp"
#include "RTC/RTP/Codecs/PayloadDescriptorHandler.hpp"
#include "RTC/RTP/Packet.hpp"
#include "RTC/RTP/RtpStream.hpp"
#include "RTC/RTP/RtpStreamRecv.hpp"
#include "RTC/RTP/RtpTypes.hpp"
#include "RTC/SimpleProducerStreamManager.hpp"
#include "Utils.hpp"
#include "test/include/RTC/RTP/rtpCommon.hpp"
#include "test/include/RTC/RTP/rtpTypesHelpers.hpp"
#include "mocks/include/MockShared.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cmath> // std::trunc()
#include <vector>

SCENARIO("SimpleProducerStreamManager", "[rtp][producerstreammanager][simple]")
{
	constexpr uint32_t MappedSsrc = 1234567890;

	// Milliseconds between the packets fed by `feedRtpStreamRecv()` below.
	constexpr int64_t PacketSpacingMs{ 1 };

	using RtpPacketProcessResult = RTC::ProducerStreamManager::RtpPacketProcessResult;

	class MockListener : public RTC::ProducerStreamManager::Listener
	{
	public:
		bool IsActive() const override
		{
			return this->isActive;
		}

		void OnProducerStreamManagerKeyFrameRequested(uint32_t mappedSsrc) override
		{
			this->keyFrameRequestCount++;
			this->lastKeyFrameRequestedMappedSsrc = mappedSsrc;
		}

		void OnProducerStreamManagerNeedBitrateChange() override
		{
		}

		void OnProducerStreamManagerLayersChanged() override
		{
		}

		void OnProducerStreamManagerClearRetransmissionBuffer() override
		{
		}

		void OnProducerStreamManagerScore() override
		{
		}

	public:
		bool isActive{ true };
		uint32_t keyFrameRequestCount{ 0 };
		uint32_t lastKeyFrameRequestedMappedSsrc{ 0 };
	};

	class RtpStreamRecvListener : public RTC::RTP::RtpStreamRecv::Listener
	{
	public:
		void OnRtpStreamScore(
		  RTC::RTP::RtpStream* /*rtpStream*/, uint8_t /*score*/, uint8_t /*previousScore*/) override
		{
		}

		void OnRtpStreamSendRtcpPacket(
		  RTC::RTP::RtpStreamRecv* /*rtpStream*/, const RTC::RTCP::Packet* /*packet*/) override
		{
		}

		uint8_t OnRtpStreamNeedWorstRemoteFractionLost(RTC::RTP::RtpStreamRecv* /*rtpStream*/) override
		{
			return 0;
		}

		void OnRtpStreamSpatialLayerActivityChanged(
		  RTC::RTP::RtpStreamRecv* /*rtpStream*/, uint8_t /*spatialLayer*/, bool /*isActive*/) override
		{
		}

		void OnRtpStreamRestarted(
		  RTC::RTP::RtpStreamRecv* /*rtpStream*/, const RTC::RTP::Packet* /*packet*/) override
		{
		}

		void OnRtpStreamKeyFrameRequired(RTC::RTP::RtpStreamRecv* /*rtpStream*/) override
		{
		}
	};

	class MockEncodingContext : public RTC::RTP::Codecs::EncodingContext
	{
	public:
		MockEncodingContext()
		  : RTC::RTP::Codecs::EncodingContext(
		      RTC::RTP::Codecs::EncodingContext::Params{},
		      RTC::RTP::Codecs::DependencyDescriptor::FrameIdLength)
		{
		}
	};

	class MockPayloadDescriptorHandler : public RTC::RTP::Codecs::PayloadDescriptorHandler
	{
	public:
		MockPayloadDescriptorHandler() = default;

		~MockPayloadDescriptorHandler() override = default;

		void Dump(int /*indentation*/) const override
		{
		}

		bool Process(
		  RTC::RTP::Codecs::EncodingContext* /*context*/,
		  RTC::RTP::Packet* /*packet*/,
		  bool& /*marker*/) override
		{
			return this->processResult;
		}

		void Encode(
		  RTC::RTP::Packet* /*packet*/, RTC::RTP::Codecs::PayloadDescriptor::Encoder* /*encoder*/) override
		{
		}

		void Restore(RTC::RTP::Packet* /*packet*/) override
		{
		}

		uint8_t GetSpatialLayer() const override
		{
			return 0;
		}

		uint8_t GetTemporalLayer() const override
		{
			return 0;
		}

		bool IsKeyFrame() const override
		{
			return this->isKeyFrame;
		}

	public:
		bool isKeyFrame{ false };
		bool processResult{ true };
	};

	// `RtpStreamRecvListener` must outlive the `RtpStreamRecv`.
	RtpStreamRecvListener streamRecvListener;

	// Current time, which the helpers below move so that traffic spans a period
	// instead of happening all at once.
	int64_t nowUs{ 1000000000000 };

	mocks::MockShared shared(/*getTimeUs*/
	                         [&nowUs]() -> int64_t
	                         {
		                         return nowUs;
	                         });

	const auto createManager = [&shared](
	                             MockListener* listener,
	                             bool keyFrameSupported          = true,
	                             RTC::RTP::Types::MediaKind kind = RTC::RTP::Types::MediaKind::VIDEO,
	                             std::unique_ptr<RTC::RTP::Codecs::EncodingContext> encodingContext =
	                               nullptr) -> std::unique_ptr<RTC::SimpleProducerStreamManager>
	{
		const std::vector<RTC::RTP::Types::RtpEncodingParameters> consumableRtpEncodings{
			rtpTypesHelpers::CreateRtpEncodingParameters(MappedSsrc)
		};
		const RTC::ConsumerTypes::VideoLayers preferredLayers;

		return std::make_unique<RTC::SimpleProducerStreamManager>(
		  consumableRtpEncodings,
		  preferredLayers,
		  std::move(encodingContext),
		  kind,
		  keyFrameSupported,
		  listener,
		  std::addressof(shared));
	};

	const auto createRtpStreamRecv = [&streamRecvListener,
	                                  &shared]() -> std::unique_ptr<RTC::RTP::RtpStreamRecv>
	{
		const RTC::RTP::RtpStream::Params params{ .ssrc     = MappedSsrc,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
		                                          .clockRate = 90000 };

		return std::make_unique<RTC::RTP::RtpStreamRecv>(
		  std::addressof(streamRecvListener), std::addressof(shared), params, 0, false);
	};

	// Feed packets into the `RtpStreamRecv` so `GetBitrate()` returns non-zero. They
	// are spread in time because a bitrate is measured over the period its samples
	// span, and samples taken all at once span none.
	const auto feedRtpStreamRecv =
	  [&nowUs,
		 &shared](RTC::RTP::RtpStreamRecv* rtpStream, RTC::RTP::Packet* packet, uint16_t count) -> void
	{
		const auto firstSeq = static_cast<uint16_t>(packet->GetSequenceNumber() + 1);
		const auto lastSeq  = static_cast<uint16_t>(firstSeq + count);

		for (uint16_t seq = firstSeq; Utils::Number::IsLowerThan<uint16_t>(seq, lastSeq); ++seq)
		{
			if (seq != firstSeq)
			{
				nowUs += PacketSpacingMs * 1000;
			}

			packet->SetSequenceNumber(seq);

			rtpStream->ReceivePacket(packet, shared.GetTimeUs());
		}

		// The packets span the gaps between them plus the millisecond the first one
		// was taken in.
		const auto periodMs = static_cast<double>(((count - 1) * PacketSpacingMs) + 1);

		// bitrate (bps) = bytes * 8000 / periodMs, where the packet that starts the
		// period is left out of the bytes because the period does not cover the time
		// it took to arrive.
		const auto expectedBitrate = static_cast<int64_t>(std::trunc(
		  ((static_cast<double>(count - 1) * static_cast<double>(packet->GetLength()) * 8000.0) / periodMs) +
		  0.5));

		REQUIRE(rtpStream->GetBitrate(shared.GetTimeMs()) == expectedBitrate);
	};

	const std::unique_ptr<RTC::RTP::Packet> packet(
	  RTC::RTP::Packet::Factory(rtpCommon::FactoryBuffer, sizeof(rtpCommon::FactoryBuffer)));

	packet->SetPayloadType(1);
	packet->SetSsrc(MappedSsrc);
	packet->SetPayloadLength(40);

	SECTION(
	  "SimpleProducerStreamManager::ProcessRtpPacket() returns BUFFER when sync required and packet is not a keyframe")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv();

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->OnTransportConnected();

		const auto result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 0, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::BUFFER);
	}

	SECTION(
	  "SimpleProducerStreamManager::ProcessRtpPacket() returns FORWARD with sendBufferedPackets when syncing with a keyframe")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv();

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->OnTransportConnected();

		const uint16_t seq{ 100 };

		packet->SetSequenceNumber(seq);

		auto payloadDescriptorHandler = std::make_unique<MockPayloadDescriptorHandler>();

		payloadDescriptorHandler->isKeyFrame = true;

		packet->SetPayloadDescriptorHandler(std::move(payloadDescriptorHandler));

		const auto result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 0, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::FORWARD);
		REQUIRE(result.isSyncPacket == true);
		REQUIRE(result.syncSeqValue == seq - 1);
		REQUIRE(result.sendBufferedPackets == true);
	}

	SECTION("SimpleProducerStreamManager::ProcessRtpPacket() returns DROP for empty payload packets")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener), /*keyFrameSupported*/ false);
		const auto rtpStream = createRtpStreamRecv();

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->OnTransportConnected();

		packet->SetSequenceNumber(1);
		packet->RemovePayload();

		const auto result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 0, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::DROP);
	}

	SECTION(
	  "SimpleProducerStreamManager::ProcessRtpPacket() returns DROP when Packet::ProcessPayload() fails")
	{
		MockListener listener;
		auto encodingContext = std::make_unique<MockEncodingContext>();

		const auto manager = createManager(
		  std::addressof(listener),
		  /*keyFrameSupported*/ false,
		  RTC::RTP::Types::MediaKind::VIDEO,
		  std::move(encodingContext));
		const auto rtpStream = createRtpStreamRecv();

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->OnTransportConnected();

		packet->SetSequenceNumber(1);

		// Set a handler whose `Process()` returns false.
		auto handler = std::make_unique<MockPayloadDescriptorHandler>();

		handler->processResult = false;

		packet->SetPayloadDescriptorHandler(std::move(handler));

		const auto result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 0, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::DROP);
	}

	SECTION(
	  "SimpleProducerStreamManager::ProcessRtpPacket() returns FORWARD and completes sync when keyFrameSupported is false for the first packet")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener), /*keyFrameSupported*/ false);
		const auto rtpStream = createRtpStreamRecv();

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->OnTransportConnected();

		const uint16_t seq{ 100 };

		packet->SetSequenceNumber(seq);

		const auto result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 0, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::FORWARD);
		REQUIRE(result.isSyncPacket == true);
		REQUIRE(result.syncSeqValue == seq - 1);
		REQUIRE(result.sendBufferedPackets == false);
		REQUIRE(result.tsOffset == 0);
	}

	SECTION(
	  "SimpleProducerStreamManager::ProcessRtpPacket() returns FORWARD for normal packets after sync")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener), /*keyFrameSupported*/ false);
		const auto rtpStream = createRtpStreamRecv();

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->OnTransportConnected();

		// Complete sync with first packet.
		packet->SetSequenceNumber(1);

		manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 0, /*maxPacketTs*/ 0);

		// Send a second normal packet.
		packet->SetSequenceNumber(2);

		const auto result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 0, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::FORWARD);
		REQUIRE(result.isSyncPacket == false);
		REQUIRE(result.sendBufferedPackets == false);
		REQUIRE(result.tsOffset == 0);
	}

	SECTION("SimpleProducerStreamManager::OnTransportConnected() requests keyframe when active")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv();

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		// `OnTransportConnected()` should request a keyframe since the manager is
		// active.
		manager->OnTransportConnected();

		REQUIRE(listener.keyFrameRequestCount == 1);
		REQUIRE(listener.lastKeyFrameRequestedMappedSsrc == MappedSsrc);
	}

	SECTION(
	  "SimpleProducerStreamManager::OnTransportConnected() does not request keyframe when not active")
	{
		MockListener listener;

		listener.isActive = false;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv();

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->OnTransportConnected();

		REQUIRE(listener.keyFrameRequestCount == 0);
	}

	SECTION("SimpleProducerStreamManager::OnResumed() sets syncRequired and requests keyframe")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv();

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->OnTransportConnected();

		// Complete the sync that `OnTransportConnected()` requires.
		auto keyFrameHandler = std::make_unique<MockPayloadDescriptorHandler>();

		keyFrameHandler->isKeyFrame = true;

		packet->SetPayloadDescriptorHandler(std::move(keyFrameHandler));
		packet->SetSequenceNumber(1);

		REQUIRE(
		  manager
		    ->ProcessRtpPacket(
		      packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 0, /*maxPacketTs*/ 0)
		    .type == RtpPacketProcessResult::Type::FORWARD);

		const uint32_t keyFrameCount = listener.keyFrameRequestCount;

		// Call `OnResumed()`, which should set `syncRequired` and request a keyframe
		// again.
		manager->OnResumed();

		REQUIRE(listener.keyFrameRequestCount == keyFrameCount + 1);

		// Prove `syncRequired` was set: sending a non-keyframe returns BUFFER.
		packet->SetPayloadDescriptorHandler(std::make_unique<MockPayloadDescriptorHandler>());
		packet->SetSequenceNumber(2);

		const auto result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 0, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::BUFFER);
	}

	SECTION(
	  "SimpleProducerStreamManager::GetBitrateOptions() offers the single point of the Producer stream bitrate")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv();

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->OnTransportConnected();

		// Feed packets so the stream has non-zero bitrate.
		feedRtpStreamRecv(rtpStream.get(), packet.get(), 100);

		const int64_t nowMs      = shared.GetTimeMs();
		const auto streamBitrate = rtpStream->GetBitrate(nowMs);

		REQUIRE(streamBitrate > 0);

		const auto bitrateOptions = manager->GetBitrateOptions(nowMs);

		REQUIRE(bitrateOptions.options.size() == 1);
		REQUIRE(bitrateOptions.options.at(0).bitrate == streamBitrate);
		REQUIRE(bitrateOptions.currentOption == 0);
	}

	SECTION(
	  "SimpleProducerStreamManager::GetBitrateOptions() offers a point of 0 while no Producer stream has arrived")
	{
		MockListener listener;

		const auto manager        = createManager(std::addressof(listener));
		const auto bitrateOptions = manager->GetBitrateOptions(shared.GetTimeMs());

		REQUIRE(bitrateOptions.options.size() == 1);
		REQUIRE(bitrateOptions.options.at(0).bitrate == 0);
	}
}
