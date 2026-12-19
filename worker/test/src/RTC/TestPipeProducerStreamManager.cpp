#include "common.hpp"
#include "DepLibUV.hpp"
#include "RTC/ConsumerTypes.hpp"
#include "RTC/PipeProducerStreamManager.hpp"
#include "RTC/ProducerStreamManager.hpp"
#include "RTC/RTP/Codecs/PayloadDescriptorHandler.hpp"
#include "RTC/RTP/Packet.hpp"
#include "RTC/RTP/RtpTypes.hpp"
#include "test/include/RTC/RTP/rtpCommon.hpp"
#include "test/include/RTC/RTP/rtpTypesHelpers.hpp"
#include "mocks/include/MockShared.hpp"
#include <catch2/catch_test_macros.hpp>
#include <vector>

SCENARIO("PipeProducerStreamManager", "[rtp][producerstreammanager][pipe]")
{
	constexpr uint32_t MappedSsrc0 = 1000;
	constexpr uint32_t MappedSsrc1 = 2000;
	constexpr uint32_t MappedSsrc2 = 3000;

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
			this->keyFrameRequestedSsrcs.push_back(mappedSsrc);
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
		std::vector<uint32_t> keyFrameRequestedSsrcs;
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
			return true;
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
	};

	mocks::MockShared shared(/*getTimeUs*/
	                         []() -> int64_t
	                         {
		                         return DepLibUV::GetTimeUs();
	                         });

	const auto createManager =
	  [&shared](
	    MockListener* listener,
	    const std::vector<uint32_t>& ssrcs,
	    bool keyFrameSupported = true,
	    RTC::RTP::Types::MediaKind kind =
	      RTC::RTP::Types::MediaKind::VIDEO) -> std::unique_ptr<RTC::PipeProducerStreamManager>
	{
		std::vector<RTC::RTP::Types::RtpEncodingParameters> consumableRtpEncodings;

		consumableRtpEncodings.reserve(ssrcs.size());

		for (const auto ssrc : ssrcs)
		{
			consumableRtpEncodings.push_back(rtpTypesHelpers::CreateRtpEncodingParameters(ssrc));
		}

		const RTC::ConsumerTypes::VideoLayers preferredLayers;

		return std::make_unique<RTC::PipeProducerStreamManager>(
		  consumableRtpEncodings,
		  preferredLayers,
		  nullptr,
		  kind,
		  keyFrameSupported,
		  listener,
		  std::addressof(shared));
	};

	const std::unique_ptr<RTC::RTP::Packet> packet(
	  RTC::RTP::Packet::Factory(rtpCommon::FactoryBuffer, sizeof(rtpCommon::FactoryBuffer)));

	packet->SetPayloadType(1);
	packet->SetSsrc(MappedSsrc0);
	packet->SetPayloadLength(40);

	SECTION("PipeProducerStreamManager::IsActive() returns listener state")
	{
		MockListener listener;

		const auto manager =
		  createManager(std::addressof(listener), { MappedSsrc0, MappedSsrc1, MappedSsrc2 });

		REQUIRE(manager->IsActive() == true);

		listener.isActive = false;

		REQUIRE(manager->IsActive() == false);
	}

	SECTION(
	  "PipeProducerStreamManager::ProcessRtpPacket() returns FORWARD with isSyncPacket on first packet after connect")
	{
		MockListener listener;

		const auto manager =
		  createManager(std::addressof(listener), { MappedSsrc0 }, /*keyFrameSupported*/ false);

		manager->OnTransportConnected();

		packet->SetSsrc(MappedSsrc0);
		packet->SetSequenceNumber(10);

		auto result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 0, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::FORWARD);
		REQUIRE(result.isSyncPacket == true);
		REQUIRE(result.syncSeqValue == 9);
		REQUIRE(result.tsOffset == 0);

		// Second packet forwards normally, no sync.
		packet->SetSequenceNumber(11);

		result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 0, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::FORWARD);
		REQUIRE(result.isSyncPacket == false);
	}

	SECTION(
	  "PipeProducerStreamManager::ProcessRtpPacket() returns BUFFER when sync required and packet is not a key frame")
	{
		MockListener listener;

		const auto manager =
		  createManager(std::addressof(listener), { MappedSsrc0, MappedSsrc1, MappedSsrc2 });

		manager->OnTransportConnected();

		packet->SetSsrc(MappedSsrc0);
		packet->SetSequenceNumber(10);

		const auto result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 0, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::BUFFER);
	}

	SECTION("PipeProducerStreamManager::ProcessRtpPacket() syncs independently per stream")
	{
		MockListener listener;

		const auto manager = createManager(
		  std::addressof(listener), { MappedSsrc0, MappedSsrc1 }, /*keyFrameSupported*/ false);

		manager->OnTransportConnected();

		// Sync stream 0.
		packet->SetSsrc(MappedSsrc0);
		packet->SetSequenceNumber(100);

		const auto result0 = manager->ProcessRtpPacket(packet.get(), false, 0, 0);

		REQUIRE(result0.type == RtpPacketProcessResult::Type::FORWARD);
		REQUIRE(result0.isSyncPacket == true);
		REQUIRE(result0.syncSeqValue == 99);

		// Stream 1 syncs independently.
		packet->SetSsrc(MappedSsrc1);
		packet->SetSequenceNumber(200);

		const auto result1 = manager->ProcessRtpPacket(packet.get(), false, 0, 0);

		REQUIRE(result1.type == RtpPacketProcessResult::Type::FORWARD);
		REQUIRE(result1.isSyncPacket == true);
		REQUIRE(result1.syncSeqValue == 199);

		// Stream 0 next packet is no longer a sync packet.
		packet->SetSsrc(MappedSsrc0);
		packet->SetSequenceNumber(101);

		const auto result2 = manager->ProcessRtpPacket(packet.get(), false, 0, 0);

		REQUIRE(result2.type == RtpPacketProcessResult::Type::FORWARD);
		REQUIRE(result2.isSyncPacket == false);
	}

	SECTION(
	  "PipeProducerStreamManager::ProcessRtpPacket() returns FORWARD with sendBufferedPackets on key frame sync")
	{
		MockListener listener;

		const auto manager =
		  createManager(std::addressof(listener), { MappedSsrc0, MappedSsrc1, MappedSsrc2 });

		manager->OnTransportConnected();

		packet->SetSsrc(MappedSsrc0);
		packet->SetSequenceNumber(50);

		auto handler = std::make_unique<MockPayloadDescriptorHandler>();

		handler->isKeyFrame = true;

		packet->SetPayloadDescriptorHandler(std::move(handler));

		const auto result = manager->ProcessRtpPacket(packet.get(), false, 0, 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::FORWARD);
		REQUIRE(result.isSyncPacket == true);
		REQUIRE(result.syncSeqValue == 49);
		REQUIRE(result.sendBufferedPackets == true);
	}

	SECTION("PipeProducerStreamManager::ProcessRtpPacket() returns DROP for empty payload packets")
	{
		MockListener listener;

		const auto manager =
		  createManager(std::addressof(listener), { MappedSsrc0 }, /*keyFrameSupported*/ false);

		manager->OnTransportConnected();

		// Complete sync first.
		packet->SetSsrc(MappedSsrc0);
		packet->SetSequenceNumber(1);

		manager->ProcessRtpPacket(packet.get(), false, 0, 0);

		// Padding-only packet.
		packet->SetSequenceNumber(2);
		packet->RemovePayload();

		const auto result = manager->ProcessRtpPacket(packet.get(), false, 0, 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::DROP);
	}

	SECTION("PipeProducerStreamManager::ProcessRtpPacket() preserves original marker bit")
	{
		MockListener listener;

		const auto manager =
		  createManager(std::addressof(listener), { MappedSsrc0 }, /*keyFrameSupported*/ false);

		manager->OnTransportConnected();

		packet->SetSsrc(MappedSsrc0);
		packet->SetSequenceNumber(1);
		packet->SetMarker(true);

		auto result = manager->ProcessRtpPacket(packet.get(), false, 0, 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::FORWARD);
		REQUIRE(result.marker == true);

		packet->SetSequenceNumber(2);
		packet->SetMarker(false);

		result = manager->ProcessRtpPacket(packet.get(), false, 0, 0);

		REQUIRE(result.marker == false);
	}

	SECTION(
	  "PipeProducerStreamManager::OnTransportConnected() sets sync required for all streams and requests key frames")
	{
		MockListener listener;

		const auto manager =
		  createManager(std::addressof(listener), { MappedSsrc0, MappedSsrc1, MappedSsrc2 });

		manager->OnTransportConnected();

		REQUIRE(listener.keyFrameRequestCount == 3);
		REQUIRE(
		  std::ranges::find(listener.keyFrameRequestedSsrcs, MappedSsrc0) !=
		  listener.keyFrameRequestedSsrcs.end());
		REQUIRE(
		  std::ranges::find(listener.keyFrameRequestedSsrcs, MappedSsrc1) !=
		  listener.keyFrameRequestedSsrcs.end());
		REQUIRE(
		  std::ranges::find(listener.keyFrameRequestedSsrcs, MappedSsrc2) !=
		  listener.keyFrameRequestedSsrcs.end());

		// All streams require a key frame before forwarding.
		packet->SetSequenceNumber(1);

		for (const auto ssrc : { MappedSsrc0, MappedSsrc1, MappedSsrc2 })
		{
			packet->SetSsrc(ssrc);

			const auto result = manager->ProcessRtpPacket(packet.get(), false, 0, 0);

			REQUIRE(result.type == RtpPacketProcessResult::Type::BUFFER);
		}
	}

	SECTION(
	  "PipeProducerStreamManager::OnTransportConnected() does not request key frames when not active")
	{
		MockListener listener;

		listener.isActive = false;

		const auto manager =
		  createManager(std::addressof(listener), { MappedSsrc0, MappedSsrc1, MappedSsrc2 });

		manager->OnTransportConnected();

		REQUIRE(listener.keyFrameRequestCount == 0);
	}

	SECTION("PipeProducerStreamManager::OnTransportConnected() does not request key frames for audio")
	{
		MockListener listener;

		const auto manager = createManager(
		  std::addressof(listener),
		  { MappedSsrc0 },
		  /*keyFrameSupported*/ false,
		  RTC::RTP::Types::MediaKind::AUDIO);

		manager->OnTransportConnected();

		REQUIRE(listener.keyFrameRequestCount == 0);
	}

	SECTION("PipeProducerStreamManager::OnTransportDisconnected() clears sync required for all streams")
	{
		MockListener listener;

		const auto manager = createManager(
		  std::addressof(listener), { MappedSsrc0, MappedSsrc1 }, /*keyFrameSupported*/ false);

		manager->OnTransportConnected();
		manager->OnTransportDisconnected();

		// Sync cleared, so packets are forwarded without waiting for a key frame.
		packet->SetSequenceNumber(1);

		for (const auto ssrc : { MappedSsrc0, MappedSsrc1 })
		{
			packet->SetSsrc(ssrc);

			const auto result = manager->ProcessRtpPacket(packet.get(), false, 0, 0);

			REQUIRE(result.type == RtpPacketProcessResult::Type::FORWARD);
			REQUIRE(result.isSyncPacket == false);
		}
	}

	SECTION("PipeProducerStreamManager::OnPaused() clears sync required for all streams")
	{
		MockListener listener;

		const auto manager =
		  createManager(std::addressof(listener), { MappedSsrc0 }, /*keyFrameSupported*/ false);

		manager->OnTransportConnected();
		manager->OnPaused();

		packet->SetSsrc(MappedSsrc0);
		packet->SetSequenceNumber(1);

		const auto result = manager->ProcessRtpPacket(packet.get(), false, 0, 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::FORWARD);
		REQUIRE(result.isSyncPacket == false);
	}

	SECTION(
	  "PipeProducerStreamManager::OnResumed() sets sync required and requests key frames for all streams")
	{
		MockListener listener;

		const auto manager = createManager(std::addressof(listener), { MappedSsrc0, MappedSsrc1 });

		manager->OnTransportConnected();
		manager->OnPaused();

		const uint32_t countBefore = listener.keyFrameRequestCount;

		manager->OnResumed();

		REQUIRE(listener.keyFrameRequestCount == countBefore + 2);

		// All streams need sync again.
		packet->SetSequenceNumber(1);

		for (const auto ssrc : { MappedSsrc0, MappedSsrc1 })
		{
			packet->SetSsrc(ssrc);

			const auto result = manager->ProcessRtpPacket(packet.get(), false, 0, 0);

			REQUIRE(result.type == RtpPacketProcessResult::Type::BUFFER);
		}
	}

	SECTION("PipeProducerStreamManager::RequestKeyFrame() requests for all video streams")
	{
		MockListener listener;

		const auto manager =
		  createManager(std::addressof(listener), { MappedSsrc0, MappedSsrc1, MappedSsrc2 });

		manager->RequestKeyFrame();

		REQUIRE(listener.keyFrameRequestCount == 3);
	}

	SECTION("PipeProducerStreamManager::RequestKeyFrame() is no-op for audio")
	{
		MockListener listener;

		const auto manager = createManager(
		  std::addressof(listener),
		  { MappedSsrc0 },
		  /*keyFrameSupported*/ false,
		  RTC::RTP::Types::MediaKind::AUDIO);

		manager->RequestKeyFrame();

		REQUIRE(listener.keyFrameRequestCount == 0);
	}

	SECTION("PipeProducerStreamManager::RecalculateTargetLayers() always returns false")
	{
		MockListener listener;

		const auto manager =
		  createManager(std::addressof(listener), { MappedSsrc0, MappedSsrc1, MappedSsrc2 });

		RTC::ConsumerTypes::VideoLayers newTargetLayers;

		REQUIRE(manager->RecalculateTargetLayers(newTargetLayers) == false);
	}

	SECTION(
	  "PipeProducerStreamManager::GetBitrateOptions() offers a single point of 0 while no Producer stream has arrived")
	{
		MockListener listener;

		const auto manager =
		  createManager(std::addressof(listener), { MappedSsrc0, MappedSsrc1, MappedSsrc2 });
		const auto bitrateOptions = manager->GetBitrateOptions(DepLibUV::GetTimeMs());

		REQUIRE(bitrateOptions.options.size() == 1);
		REQUIRE(bitrateOptions.options.at(0).bitrate == 0);
		REQUIRE(bitrateOptions.currentOption == 0);
	}
}
