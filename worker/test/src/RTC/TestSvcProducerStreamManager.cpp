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
#include "RTC/SvcProducerStreamManager.hpp"
#include "Utils.hpp"
#include "test/include/RTC/RTP/rtpCommon.hpp"
#include "test/include/RTC/RTP/rtpTypesHelpers.hpp"
#include "mocks/include/MockShared.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cmath> // std::trunc()
#include <vector>

SCENARIO("SvcProducerStreamManager", "[rtp][producerstreammanager][svc]")
{
	constexpr uint32_t MappedSsrc = 1234567890;

	// Milliseconds between the packets fed by `feedRtpStreamRecv()` and
	// `feedLayers()` below.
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
			this->needBitrateChangeCount++;
		}

		void OnProducerStreamManagerLayersChanged() override
		{
			this->layersChangedCount++;
		}

		void OnProducerStreamManagerClearRetransmissionBuffer() override
		{
		}

		void OnProducerStreamManagerScore() override
		{
		}

	public:
		bool isActive{ true };
		size_t keyFrameRequestCount{ 0 };
		uint32_t lastKeyFrameRequestedMappedSsrc{ 0 };
		size_t layersChangedCount{ 0 };
		size_t needBitrateChangeCount{ 0 };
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
	private:
		static RTC::RTP::Codecs::EncodingContext::Params BuildParams(
		  uint8_t spatialLayers, uint8_t temporalLayers, bool ksvc)
		{
			return { .spatialLayers = spatialLayers, .temporalLayers = temporalLayers, .ksvc = ksvc };
		}

	public:
		explicit MockEncodingContext(uint8_t spatialLayers = 3, uint8_t temporalLayers = 3, bool ksvc = false)
		  : RTC::RTP::Codecs::EncodingContext(
		      MockEncodingContext::BuildParams(spatialLayers, temporalLayers, ksvc),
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
		  RTC::RTP::Codecs::EncodingContext* context, RTC::RTP::Packet* /*packet*/, bool& /*marker*/) override
		{
			// Mimics a frame that moves the layers and may then be filtered out, which
			// is what a K-SVC switch point of a spatial layer below the forwarded one
			// does.
			if (this->temporalLayerToSet >= 0)
			{
				context->SetCurrentTemporalLayer(this->temporalLayerToSet);
			}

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
			return this->spatialLayer;
		}

		uint8_t GetTemporalLayer() const override
		{
			return this->temporalLayer;
		}

		bool IsKeyFrame() const override
		{
			return this->isKeyFrame;
		}

	public:
		uint8_t spatialLayer{ 0 };
		uint8_t temporalLayer{ 0 };
		bool isKeyFrame{ false };
		bool processResult{ true };
		/**
		 * Current temporal layer that `Process()` moves the context to, or -1 to
		 * leave it alone.
		 */
		int16_t temporalLayerToSet{ -1 };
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

	const auto createManager =
	  [&shared](
	    MockListener* listener,
	    RTC::ConsumerTypes::VideoLayers preferredLayers = { .spatial = 2, .temporal = 2 },
	    bool keyFrameSupported                          = true,
	    RTC::RTP::Types::MediaKind kind                 = RTC::RTP::Types::MediaKind::VIDEO,
	    std::unique_ptr<RTC::RTP::Codecs::EncodingContext> encodingContext =
	      nullptr) -> std::unique_ptr<RTC::SvcProducerStreamManager>
	{
		const std::vector<RTC::RTP::Types::RtpEncodingParameters> consumableRtpEncodings{
			rtpTypesHelpers::CreateRtpEncodingParameters(MappedSsrc)
		};

		if (!encodingContext)
		{
			encodingContext = std::make_unique<MockEncodingContext>();
		}

		auto manager = std::make_unique<RTC::SvcProducerStreamManager>(
		  consumableRtpEncodings,
		  preferredLayers,
		  std::move(encodingContext),
		  kind,
		  keyFrameSupported,
		  listener,
		  std::addressof(shared));

		// Every case below is written for a Transport that answers a bitrate round.
		manager->SetBweManaged(true);

		return manager;
	};

	const auto createRtpStreamRecv = [&streamRecvListener, &shared](
	                                   uint32_t ssrc,
	                                   uint8_t spatialLayers = 3,
	                                   uint8_t temporalLayers =
	                                     3) -> std::unique_ptr<RTC::RTP::RtpStreamRecv>
	{
		const RTC::RTP::RtpStream::Params params{ .ssrc     = ssrc,
		                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
			                                          RTC::RTP::Types::MediaKind::VIDEO,
			                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP9),
		                                          .clockRate      = 90000,
		                                          .spatialLayers  = spatialLayers,
		                                          .temporalLayers = temporalLayers };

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
	packet->SetTimestamp(1000);
	packet->SetPayloadLength(40);

	// Hands the manager that much bitrate and leaves it settled on the layers that
	// it pays for, which is what the bitrate allocation does to it.
	const auto allocateBitrate =
	  [](RTC::SvcProducerStreamManager* manager, int64_t bitrate, int64_t nowMs) -> void
	{
		const auto bitrateOptions = manager->GetBitrateOptions(nowMs);

		// The dearest point that fits, which is where the allocation leaves a
		// candidate that is the only one asking.
		size_t option{ 0 };

		for (size_t idx{ 0 }; idx < bitrateOptions.options.size(); ++idx)
		{
			if (bitrateOptions.options.at(idx).bitrate <= bitrate)
			{
				option = idx;
			}
		}

		manager->SetBitrateOption(bitrateOptions.options.at(option));
	};

	// Make the stream receive packets of the given layers in turn, so each of
	// them brings bitrate.
	const auto feedLayers = [&nowUs, &shared, &packet](
	                          RTC::RTP::RtpStreamRecv* rtpStream,
	                          const std::vector<RTC::ConsumerTypes::VideoLayers>& layers) -> void
	{
		auto ownedHandler = std::make_unique<MockPayloadDescriptorHandler>();

		auto* const handler = ownedHandler.get();

		packet->SetPayloadDescriptorHandler(std::move(ownedHandler));

		for (size_t idx{ 0 }; idx < 300; ++idx)
		{
			const auto& packetLayers = layers.at(idx % layers.size());

			handler->spatialLayer  = static_cast<uint8_t>(packetLayers.spatial);
			handler->temporalLayer = static_cast<uint8_t>(packetLayers.temporal);

			packet->SetSequenceNumber(static_cast<uint16_t>(packet->GetSequenceNumber() + 1));

			rtpStream->ReceivePacket(packet.get(), shared.GetTimeUs());

			nowUs += PacketSpacingMs * 1000;
		}
	};

	SECTION("SvcProducerStreamManager::ProcessRtpPacket() returns DROP when target spatial layer is -1")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		// Default target layers are -1,-1, so the packet must be dropped.
		packet->SetSequenceNumber(1);

		const auto result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 90000, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::DROP);
	}

	SECTION("SvcProducerStreamManager::ProcessRtpPacket() returns DROP when target temporal layer is -1")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		// Set only spatial, temporal stays -1.
		manager->UpdateTargetLayers(0, -1);

		packet->SetSequenceNumber(1);

		const auto result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 90000, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::DROP);
	}

	SECTION(
	  "SvcProducerStreamManager::ProcessRtpPacket() returns BUFFER when sync required and packet is not a keyframe")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->UpdateTargetLayers(0, 0);

		// In SVC, `syncRequired` is set by `OnTransportConnected()`/`OnResumed()`,
		// not by `UpdateTargetLayers()`. Trigger it explicitly.
		manager->OnTransportConnected();

		// Re-apply target since `MayChangeLayers()` may have reset it.
		manager->UpdateTargetLayers(0, 0);

		packet->SetSequenceNumber(1);

		const auto result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 90000, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::BUFFER);
	}

	SECTION(
	  "SvcProducerStreamManager::ProcessRtpPacket() returns FORWARD with isSyncPacket and sendBufferedPackets on keyframe sync")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->UpdateTargetLayers(0, 0);

		// `syncRequired` is only set by `OnTransportConnected()`/`OnResumed()` in SVC.
		manager->OnTransportConnected();

		// Re-apply target since `MayChangeLayers()` may have reset it.
		manager->UpdateTargetLayers(0, 0);

		const uint16_t seq{ 100 };

		packet->SetSequenceNumber(seq);

		// `packet->SetPayloadDescriptorHandler()` takes ownership.
		auto handler = std::make_unique<MockPayloadDescriptorHandler>();

		handler->isKeyFrame = true;

		packet->SetPayloadDescriptorHandler(std::move(handler));

		const auto result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 90000, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::FORWARD);
		REQUIRE(result.isSyncPacket == true);
		REQUIRE(result.syncSeqValue == seq - 1);
		REQUIRE(result.shouldSyncEncodingContext == true);
		REQUIRE(result.sendBufferedPackets == true);
	}

	SECTION(
	  "SvcProducerStreamManager::ProcessRtpPacket() always requires a keyframe for sync regardless of keyFrameSupported flag")
	{
		MockListener listener;

		// `keyFrameSupported` false has no effect in SVC, sync always needs a keyframe.
		const auto manager = createManager(
		  std::addressof(listener),
		  /*preferredLayers*/ { .spatial = 2, .temporal = 2 },
		  /*keyFrameSupported*/ false);
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->UpdateTargetLayers(0, 0);

		// `syncRequired` is only set by `OnTransportConnected()`/`OnResumed()` in SVC.
		manager->OnTransportConnected();

		// Re-apply target since `MayChangeLayers()` may have reset it.
		manager->UpdateTargetLayers(0, 0);

		// A non-keyframe must still be buffered even with `keyFrameSupported` false.
		packet->SetSequenceNumber(1);

		auto result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 90000, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::BUFFER);

		// Now a keyframe completes the sync.
		const uint16_t seq{ 100 };

		packet->SetSequenceNumber(seq);

		auto handler = std::make_unique<MockPayloadDescriptorHandler>();

		handler->isKeyFrame = true;

		packet->SetPayloadDescriptorHandler(std::move(handler));

		result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 90000, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::FORWARD);
		REQUIRE(result.isSyncPacket == true);
		REQUIRE(result.syncSeqValue == seq - 1);
		REQUIRE(result.tsOffset == 0);
		REQUIRE(result.sendBufferedPackets == true);
	}

	SECTION("SvcProducerStreamManager::ProcessRtpPacket() returns DROP for empty payload packets")
	{
		MockListener listener;

		const auto manager = createManager(
		  std::addressof(listener),
		  /*preferredLayers*/ { .spatial = 2, .temporal = 2 },
		  /*keyFrameSupported*/ false);
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->UpdateTargetLayers(0, 0);

		// Trigger sync via `OnTransportConnected()`, then re-apply target.
		manager->OnTransportConnected();
		manager->UpdateTargetLayers(0, 0);

		// Complete sync with a keyframe (SVC always requires keyframe for sync).
		auto handler = std::make_unique<MockPayloadDescriptorHandler>();

		handler->isKeyFrame = true;

		packet->SetSequenceNumber(1);
		packet->SetPayloadDescriptorHandler(std::move(handler));

		manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 90000, /*maxPacketTs*/ 0);

		// Now send a packet with empty payload.
		packet->SetSequenceNumber(2);
		packet->RemovePayload();

		const auto result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 90000, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::DROP);
	}

	SECTION(
	  "SvcProducerStreamManager::ProcessRtpPacket() returns DROP when Packet::ProcessPayload() fails")
	{
		MockListener listener;
		auto encodingContext = std::make_unique<MockEncodingContext>();

		const auto manager = createManager(
		  std::addressof(listener),
		  /*preferredLayers*/ { .spatial = 2, .temporal = 2 },
		  /*keyFrameSupported*/ false,
		  RTC::RTP::Types::MediaKind::VIDEO,
		  std::move(encodingContext));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->UpdateTargetLayers(0, 0);

		// Trigger sync via `OnTransportConnected()`, then re-apply target.
		manager->OnTransportConnected();
		manager->UpdateTargetLayers(0, 0);

		// Complete sync with a keyframe (SVC always requires keyframe for sync).
		auto handler = std::make_unique<MockPayloadDescriptorHandler>();

		handler->isKeyFrame = true;

		packet->SetSequenceNumber(1);
		packet->SetPayloadDescriptorHandler(std::move(handler));

		manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 90000, /*maxPacketTs*/ 0);

		// Set a handler whose `Process()` returns false.
		handler = std::make_unique<MockPayloadDescriptorHandler>();

		handler->processResult = false;

		packet->SetSequenceNumber(2);
		packet->SetPayloadDescriptorHandler(std::move(handler));

		const auto result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 90000, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::DROP);
	}

	// Layer switching watches every frame of the stream, so the layers may well
	// move in one that is not forwarded. In K-SVC the switch points of the decode
	// target being sent are frames of a lower spatial layer, which the Consumer
	// is never given, so a change made there must be reported all the same.
	SECTION(
	  "SvcProducerStreamManager::ProcessRtpPacket() reports a layer change made in a dropped packet")
	{
		MockListener listener;
		auto encodingContext = std::make_unique<MockEncodingContext>();

		const auto manager = createManager(
		  std::addressof(listener),
		  /*preferredLayers*/ { .spatial = 2, .temporal = 2 },
		  /*keyFrameSupported*/ false,
		  RTC::RTP::Types::MediaKind::VIDEO,
		  std::move(encodingContext));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->UpdateTargetLayers(0, 0);
		manager->OnTransportConnected();
		manager->UpdateTargetLayers(0, 0);

		auto handler = std::make_unique<MockPayloadDescriptorHandler>();

		handler->isKeyFrame = true;

		packet->SetSequenceNumber(1);
		packet->SetPayloadDescriptorHandler(std::move(handler));

		manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 90000, /*maxPacketTs*/ 0);

		// A frame that moves the temporal layer and is then filtered out.
		handler = std::make_unique<MockPayloadDescriptorHandler>();

		handler->processResult      = false;
		handler->temporalLayerToSet = 2;

		packet->SetSequenceNumber(2);
		packet->SetPayloadDescriptorHandler(std::move(handler));

		const auto result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 90000, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::DROP);
		REQUIRE(result.temporalLayerChanged);
	}

	SECTION("SvcProducerStreamManager::ProcessRtpPacket() returns FORWARD for normal packets after sync")
	{
		MockListener listener;

		const auto manager = createManager(
		  std::addressof(listener),
		  /*preferredLayers*/ { .spatial = 2, .temporal = 2 },
		  /*keyFrameSupported*/ false);
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->UpdateTargetLayers(0, 0);

		// Trigger sync via `OnTransportConnected()`, then re-apply target.
		manager->OnTransportConnected();
		manager->UpdateTargetLayers(0, 0);

		// Complete sync with a keyframe (SVC always requires keyframe for sync).
		auto handler = std::make_unique<MockPayloadDescriptorHandler>();

		handler->isKeyFrame = true;

		packet->SetSequenceNumber(1);
		packet->SetPayloadDescriptorHandler(std::move(handler));

		manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 90000, /*maxPacketTs*/ 0);

		// Send a second normal packet, which should be a plain FORWARD.
		packet->SetSequenceNumber(2);

		const auto result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 90000, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::FORWARD);
		REQUIRE(result.isSyncPacket == false);
		REQUIRE(result.sendBufferedPackets == false);
		REQUIRE(result.tsOffset == 0);
	}

	SECTION(
	  "SvcProducerStreamManager::ProcessRtpPacket() always sets tsOffset to 0 (SVC uses single stream)")
	{
		MockListener listener;

		const auto manager = createManager(
		  std::addressof(listener),
		  /*preferredLayers*/ { .spatial = 2, .temporal = 2 },
		  /*keyFrameSupported*/ false);
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->UpdateTargetLayers(0, 0);

		// Trigger sync, then re-apply target.
		manager->OnTransportConnected();
		manager->UpdateTargetLayers(0, 0);

		// Sync with a keyframe, which SVC always requires.
		auto handler = std::make_unique<MockPayloadDescriptorHandler>();

		handler->isKeyFrame = true;

		packet->SetSequenceNumber(1);
		packet->SetPayloadDescriptorHandler(std::move(handler));

		auto result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 90000, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::FORWARD);
		REQUIRE(result.tsOffset == 0);

		// Subsequent normal packets also have `tsOffset` 0.
		packet->SetSequenceNumber(2);

		result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 90000, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::FORWARD);
		REQUIRE(result.tsOffset == 0);
	}

	SECTION("SvcProducerStreamManager::UpdateTargetLayers() to -1 resets current and target layers")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->UpdateTargetLayers(1, 1);
		manager->GetEncodingContext()->SetCurrentSpatialLayer(1);

		// Reset.
		manager->UpdateTargetLayers(-1, -1);

		const auto targetLayers = manager->GetTargetLayers();

		REQUIRE(targetLayers.spatial == -1);
		REQUIRE(targetLayers.temporal == -1);
		REQUIRE(manager->GetCurrentSpatialLayer() == -1);
	}

	SECTION(
	  "SvcProducerStreamManager::UpdateTargetLayers() fires ProducerStreamManager::Listener::OnProducerStreamManagerLayersChanged() when setting -1")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		const auto countBefore = listener.layersChangedCount;

		manager->UpdateTargetLayers(-1, -1);

		REQUIRE(listener.layersChangedCount == countBefore + 1);
	}

	SECTION(
	  "SvcProducerStreamManager::UpdateTargetLayers() requests keyframe for full-SVC spatial upgrade")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		// Start at layer 0.
		manager->UpdateTargetLayers(0, 0);
		manager->GetEncodingContext()->SetCurrentSpatialLayer(0);

		const auto keyFrameRequestCountBefore = listener.keyFrameRequestCount;

		// Upgrade spatial: full-SVC requests a keyframe.
		manager->UpdateTargetLayers(1, 0);

		REQUIRE(listener.keyFrameRequestCount > keyFrameRequestCountBefore);
		REQUIRE(listener.lastKeyFrameRequestedMappedSsrc == MappedSsrc);
	}

	SECTION(
	  "SvcProducerStreamManager::GetProducerCurrentRtpStream() returns nullptr when current spatial layer is -1")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		// No target set yet, so the current spatial layer is -1.
		REQUIRE(manager->GetProducerCurrentRtpStream() == nullptr);
		REQUIRE(manager->GetCurrentSpatialLayer() == -1);
	}

	SECTION(
	  "SvcProducerStreamManager::GetProducerTargetRtpStream() returns nullptr when target spatial layer is -1")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		REQUIRE(manager->GetProducerTargetRtpStream() == nullptr);
	}

	SECTION(
	  "SvcProducerStreamManager::GetProducerTargetRtpStream() returns the producer stream after SvcProducerStreamManager::UpdateTargetLayers()")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->UpdateTargetLayers(0, 0);

		REQUIRE(manager->GetProducerTargetRtpStream() == rtpStream.get());
		REQUIRE(manager->GetTargetLayers().spatial == 0);
		REQUIRE(manager->GetTargetLayers().temporal == 0);
	}

	SECTION("SvcProducerStreamManager::IsActive() returns false when listener is not active")
	{
		MockListener listener;

		listener.isActive = false;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		REQUIRE(manager->IsActive() == false);
	}

	SECTION("SvcProducerStreamManager::IsActive() returns false when no producer stream is set")
	{
		MockListener listener;

		const auto manager = createManager(std::addressof(listener));

		// No `ProducerRtpStream()` call.
		REQUIRE(manager->IsActive() == false);
	}

	SECTION("SvcProducerStreamManager::RequestKeyFrame() always uses the single SVC mapped SSRC")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->UpdateTargetLayers(0, 0);

		listener.keyFrameRequestCount = 0;

		manager->RequestKeyFrame();

		REQUIRE(listener.keyFrameRequestCount == 1);
		REQUIRE(listener.lastKeyFrameRequestedMappedSsrc == MappedSsrc);
	}

	SECTION(
	  "SvcProducerStreamManager::RequestKeyFrameForTargetSpatialLayer() delegates to single-SSRC SvcProducerStreamManager::RequestKeyFrame()")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->UpdateTargetLayers(1, 0);

		listener.keyFrameRequestCount = 0;

		manager->RequestKeyFrameForTargetSpatialLayer();

		REQUIRE(listener.keyFrameRequestCount == 1);
		REQUIRE(listener.lastKeyFrameRequestedMappedSsrc == MappedSsrc);
	}

	SECTION(
	  "SvcProducerStreamManager::RequestKeyFrameForCurrentSpatialLayer() delegates to single-SSRC SvcProducerStreamManager::RequestKeyFrame()")
	{
		MockListener listener;

		const auto manager = createManager(
		  std::addressof(listener),
		  /*preferredLayers*/ { .spatial = 2, .temporal = 2 },
		  /*keyFrameSupported*/ false);
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->UpdateTargetLayers(0, 0);

		listener.keyFrameRequestCount = 0;

		manager->RequestKeyFrameForCurrentSpatialLayer();

		REQUIRE(listener.keyFrameRequestCount == 1);
		REQUIRE(listener.lastKeyFrameRequestedMappedSsrc == MappedSsrc);
	}

	SECTION("SvcProducerStreamManager::OnTransportConnected() sets syncRequired")
	{
		MockListener listener;

		const auto manager = createManager(
		  std::addressof(listener),
		  /*preferredLayers*/ { .spatial = 2, .temporal = 2 },
		  /*keyFrameSupported*/ false);
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->UpdateTargetLayers(0, 0);

		// First `OnTransportConnected()` to set `syncRequired`, then sync with a
		// keyframe.
		manager->OnTransportConnected();
		manager->UpdateTargetLayers(0, 0);

		auto handler = std::make_unique<MockPayloadDescriptorHandler>();

		handler->isKeyFrame = true;

		packet->SetSequenceNumber(1);
		packet->SetPayloadDescriptorHandler(std::move(handler));

		manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 90000, /*maxPacketTs*/ 0);

		// Verify synced: next normal packet is not a sync packet.
		packet->SetSequenceNumber(2);

		auto result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 90000, /*maxPacketTs*/ 0);

		REQUIRE(result.isSyncPacket == false);

		// Second `OnTransportConnected()`, which sets `syncRequired` again.
		manager->OnTransportConnected();

		// Re-set target because `MayChangeLayers()` may have reset it.
		manager->UpdateTargetLayers(0, 0);

		packet->SetSequenceNumber(3);

		result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 90000, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::FORWARD);
		REQUIRE(result.isSyncPacket == true);
	}

	SECTION("SvcProducerStreamManager::OnTransportConnected() does not request keyframe when not active")
	{
		MockListener listener;

		listener.isActive = false;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->SetBweManaged(false);
		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		feedRtpStreamRecv(rtpStream.get(), packet.get(), 100);

		rtpStream->ResetScore(/*score*/ 10, /*notify*/ false);

		manager->OnTransportConnected();

		REQUIRE(listener.keyFrameRequestCount == 0);
		REQUIRE(manager->GetTargetLayers().spatial == -1);
		REQUIRE(manager->GetTargetLayers().temporal == -1);
	}

	SECTION("SvcProducerStreamManager::OnTransportDisconnected() resets target and current layers to -1")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->UpdateTargetLayers(1, 1);
		manager->GetEncodingContext()->SetCurrentSpatialLayer(1);
		manager->OnTransportDisconnected();

		const auto targetLayers = manager->GetTargetLayers();

		REQUIRE(targetLayers.spatial == -1);
		REQUIRE(targetLayers.temporal == -1);
		REQUIRE(manager->GetCurrentSpatialLayer() == -1);
	}

	SECTION("SvcProducerStreamManager::OnPaused() resets target and current layers to -1")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->UpdateTargetLayers(2, 2);
		manager->GetEncodingContext()->SetCurrentSpatialLayer(2);
		manager->OnPaused();

		const auto targetLayers = manager->GetTargetLayers();

		REQUIRE(targetLayers.spatial == -1);
		REQUIRE(targetLayers.temporal == -1);
		REQUIRE(manager->GetCurrentSpatialLayer() == -1);
	}

	SECTION("SvcProducerStreamManager::OnResumed() sets syncRequired and requests keyframe when active")
	{
		MockListener listener;

		// Use preferred layer 0 so `RecalculateTargetLayers()` can find it with spatial
		// layer 0 bitrate.
		const auto manager =
		  createManager(std::addressof(listener), /*preferredLayers*/ { .spatial = 0, .temporal = 0 });
		const auto rtpStream = createRtpStreamRecv(MappedSsrc, /*spatialLayers*/ 1, /*temporalLayers*/ 1);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		// Feed packets so `GetSpatialLayerBitrate()` returns non-zero for layer 0.
		feedRtpStreamRecv(rtpStream.get(), packet.get(), 100);

		// Connect so `syncRequired` is set. With BWE managing it, the target layers
		// stay unset.
		manager->OnTransportConnected();

		// Disconnect: target and current reset to {-1,-1}.
		manager->OnTransportDisconnected();

		const auto keyFrameCountBefore = listener.keyFrameRequestCount;

		// `OnResumed()` sets `syncRequired` and asks for a bitrate round. Once it is
		// answered, the target goes from -1 to 0, which requests a keyframe.
		manager->OnResumed();

		// The target layers are not moved here but once bitrate is handed out, so
		// all this call does is ask for a new round.
		const int64_t nowMs = shared.GetTimeMs();

		allocateBitrate(manager.get(), /*bitrate*/ 1000000, nowMs);

		REQUIRE(listener.keyFrameRequestCount > keyFrameCountBefore);
		REQUIRE(listener.lastKeyFrameRequestedMappedSsrc == MappedSsrc);
	}

	SECTION("SvcProducerStreamManager::OnResumed() sets syncRequired: next packet is a sync packet")
	{
		MockListener listener;

		const auto manager = createManager(
		  std::addressof(listener),
		  /*preferredLayers*/ { .spatial = 2, .temporal = 2 },
		  /*keyFrameSupported*/ false);
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->UpdateTargetLayers(0, 0);

		// First sync via `OnTransportConnected()` and a keyframe.
		manager->OnTransportConnected();
		manager->UpdateTargetLayers(0, 0);

		auto handler = std::make_unique<MockPayloadDescriptorHandler>();

		handler->isKeyFrame = true;

		packet->SetSequenceNumber(1);
		packet->SetPayloadDescriptorHandler(std::move(handler));

		manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 90000, /*maxPacketTs*/ 0);

		// Verify synced: second normal packet is not a sync packet.
		packet->SetSequenceNumber(2);

		auto result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 90000, /*maxPacketTs*/ 0);

		REQUIRE(result.isSyncPacket == false);

		// Call `OnResumed()`, which sets `syncRequired` again.
		manager->OnResumed();

		// Re-set target since `MayChangeLayers()` may have reset it.
		manager->UpdateTargetLayers(0, 0);

		// SVC requires a keyframe to complete sync.
		handler = std::make_unique<MockPayloadDescriptorHandler>();

		handler->isKeyFrame = true;

		packet->SetSequenceNumber(3);
		packet->SetPayloadDescriptorHandler(std::move(handler));

		result = manager->ProcessRtpPacket(
		  packet.get(), /*lastSentPacketHasMarker*/ false, /*clockRate*/ 90000, /*maxPacketTs*/ 0);

		REQUIRE(result.type == RtpPacketProcessResult::Type::FORWARD);
		REQUIRE(result.isSyncPacket == true);
	}

	SECTION(
	  "SvcProducerStreamManager::ProducerNewRtpStream() updates the producer stream and fires score event")
	{
		MockListener listener;

		const auto manager = createManager(std::addressof(listener));

		auto rtpStream0 = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream0.get(), MappedSsrc);

		// `MockShared` indexes timers by label, so the stream being replaced must be
		// gone before creating the one replacing it.
		rtpStream0.reset();

		const auto rtpStream1 = createRtpStreamRecv(MappedSsrc);

		// Replace with a new stream.
		manager->ProducerNewRtpStream(rtpStream1.get(), MappedSsrc);

		// `GetProducerTargetRtpStream()` still returns the new stream when target is
		// set.
		manager->UpdateTargetLayers(0, 0);

		REQUIRE(manager->GetProducerTargetRtpStream() == rtpStream1.get());
	}

	SECTION(
	  "SvcProducerStreamManager::ProducerRtpStreamScore() triggers ProducerStreamManager::MayChangeLayers() when stream dies (score==0)")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);
		manager->UpdateTargetLayers(1, 1);

		const auto layersChangedBefore = listener.layersChangedCount;

		// Score drops to 0. `MayChangeLayers()` is called, `RecalculateTargetLayers()`
		// returns -1,-1 (no active stream) and `UpdateTargetLayers()` fires
		// `OnProducerStreamManagerLayersChanged()`.
		manager->ProducerRtpStreamScore(rtpStream.get(), /*score*/ 0, /*previousScore*/ 7);

		// The target layers are not moved here but once bitrate is handed out, and
		// a dead stream can be given none.
		REQUIRE(listener.needBitrateChangeCount > 0);

		const int64_t nowMs = shared.GetTimeMs();

		allocateBitrate(manager.get(), /*bitrate*/ 1000000, nowMs);

		REQUIRE(listener.layersChangedCount > layersChangedBefore);
		REQUIRE(manager->GetTargetLayers().spatial == -1);
	}

	SECTION(
	  "SvcProducerStreamManager::ProducerRtpStreamScore() triggers ProducerStreamManager::MayChangeLayers() when stream revives (previousScore==0)")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		// Bring the score to 0 first.
		manager->ProducerRtpStreamScore(rtpStream.get(), /*score*/ 0, /*previousScore*/ 7);

		// The stream brings bitrate and its score goes up.
		feedRtpStreamRecv(rtpStream.get(), packet.get(), 100);

		rtpStream->ResetScore(/*score*/ 7, /*notify*/ false);

		const auto needBitrateChangeCountBefore = listener.needBitrateChangeCount;

		manager->ProducerRtpStreamScore(rtpStream.get(), /*score*/ 7, /*previousScore*/ 0);

		REQUIRE(listener.needBitrateChangeCount > needBitrateChangeCountBefore);
	}

	SECTION(
	  "SvcProducerStreamManager::OnTransportConnected() computes target layers when not managed by BWE")
	{
		MockListener listener;
		auto encodingContext =
		  std::make_unique<MockEncodingContext>(/*spatialLayers*/ 1, /*temporalLayers*/ 1);

		const auto manager = createManager(
		  std::addressof(listener),
		  /*preferredLayers*/ { .spatial = 0, .temporal = 0 },
		  /*keyFrameSupported*/ true,
		  RTC::RTP::Types::MediaKind::VIDEO,
		  std::move(encodingContext));

		manager->SetBweManaged(false);

		const auto rtpStream = createRtpStreamRecv(MappedSsrc, /*spatialLayers*/ 1, /*temporalLayers*/ 1);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		// Feed packets so the stream has score and bitrate, without telling the
		// manager, which would make it compute target layers by itself.
		feedRtpStreamRecv(rtpStream.get(), packet.get(), 100);

		REQUIRE(manager->GetTargetLayers().spatial == -1);
		REQUIRE(manager->GetTargetLayers().temporal == -1);

		manager->OnTransportConnected();

		REQUIRE(manager->GetTargetLayers().spatial == 0);
		REQUIRE(manager->GetTargetLayers().temporal == 0);
		REQUIRE(listener.needBitrateChangeCount == 0);
	}

	SECTION(
	  "SvcProducerStreamManager::OnTransportConnected() leaves target layers to BWE when managed by it")
	{
		MockListener listener;
		auto encodingContext =
		  std::make_unique<MockEncodingContext>(/*spatialLayers*/ 1, /*temporalLayers*/ 1);

		const auto manager = createManager(
		  std::addressof(listener),
		  /*preferredLayers*/ { .spatial = 0, .temporal = 0 },
		  /*keyFrameSupported*/ true,
		  RTC::RTP::Types::MediaKind::VIDEO,
		  std::move(encodingContext));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc, /*spatialLayers*/ 1, /*temporalLayers*/ 1);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		feedRtpStreamRecv(rtpStream.get(), packet.get(), 100);

		manager->OnTransportConnected();

		REQUIRE(manager->GetTargetLayers().spatial == -1);
		REQUIRE(manager->GetTargetLayers().temporal == -1);
		REQUIRE(listener.needBitrateChangeCount == 0);
	}

	SECTION(
	  "SvcProducerStreamManager::GetBitrateOptions() offers only sending nothing when no producer stream is set")
	{
		MockListener listener;

		const auto manager        = createManager(std::addressof(listener));
		const auto bitrateOptions = manager->GetBitrateOptions(shared.GetTimeMs());

		REQUIRE(bitrateOptions.options.size() == 1);
		REQUIRE(bitrateOptions.options.at(0).bitrate == 0);
		REQUIRE(bitrateOptions.options.at(0).layers.spatial == -1);
		REQUIRE(bitrateOptions.options.at(0).layers.temporal == -1);
	}

	SECTION(
	  "SvcProducerStreamManager::GetBitrateOptions() offers only sending nothing when producer stream has score 0")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		// Score is 0 by default (no RTP received + inactivity check disabled).
		const auto bitrateOptions = manager->GetBitrateOptions(shared.GetTimeMs());

		REQUIRE(bitrateOptions.options.size() == 1);
		REQUIRE(bitrateOptions.options.at(0).bitrate == 0);
	}

	SECTION(
	  "SvcProducerStreamManager::GetBitrateOptions() reports no current option until a point has been given")
	{
		MockListener listener;
		auto encodingContext =
		  std::make_unique<MockEncodingContext>(/*spatialLayers*/ 1, /*temporalLayers*/ 1);

		const auto manager = createManager(
		  std::addressof(listener),
		  /*preferredLayers*/ { .spatial = 0, .temporal = 0 },
		  /*keyFrameSupported*/ true,
		  RTC::RTP::Types::MediaKind::VIDEO,
		  std::move(encodingContext));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc, /*spatialLayers*/ 1, /*temporalLayers*/ 1);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		// Feed packets so the stream has non-zero bitrate.
		feedRtpStreamRecv(rtpStream.get(), packet.get(), 100);

		const int64_t nowMs = shared.GetTimeMs();

		// Nothing has been given to it yet, so it is not climbing back to anything.
		const auto bitrateOptions = manager->GetBitrateOptions(nowMs);

		REQUIRE(bitrateOptions.options.size() == 2);
		REQUIRE(bitrateOptions.currentOption.has_value() == false);

		manager->SetBitrateOption(bitrateOptions.options.at(1));

		// Once given, it reports the point it was given.
		const auto newBitrateOptions = manager->GetBitrateOptions(nowMs);

		REQUIRE(newBitrateOptions.currentOption == 1);
		REQUIRE(manager->GetTargetLayers().spatial == 0);
		REQUIRE(manager->GetTargetLayers().temporal == 0);
	}

	SECTION(
	  "SvcProducerStreamManager::GetBitrateOptions() offers a point per layer up to the preferred ones")
	{
		MockListener listener;
		auto encodingContext =
		  std::make_unique<MockEncodingContext>(/*spatialLayers*/ 3, /*temporalLayers*/ 3);

		const auto manager = createManager(
		  std::addressof(listener),
		  /*preferredLayers*/ { .spatial = 1, .temporal = 1 },
		  /*keyFrameSupported*/ true,
		  RTC::RTP::Types::MediaKind::VIDEO,
		  std::move(encodingContext));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc, /*spatialLayers*/ 3, /*temporalLayers*/ 3);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		// Packets without a `PayloadDescriptorHandler` default to layers 0:0.
		feedRtpStreamRecv(rtpStream.get(), packet.get(), 100);

		// Only the layers 0:0 are arriving, so beyond sending nothing there is the
		// single point of running at them. Neither the temporal layers above the
		// preferred one nor the spatial layers that bring no bitrate are offered.
		const auto bitrateOptions = manager->GetBitrateOptions(shared.GetTimeMs());

		REQUIRE(bitrateOptions.options.size() == 2);
		REQUIRE(bitrateOptions.options.at(1).layers.spatial == 0);
		REQUIRE(bitrateOptions.options.at(1).layers.temporal == 0);
		REQUIRE(bitrateOptions.options.at(1).bitrate > 0);
	}

	SECTION(
	  "SvcProducerStreamManager::GetBitrateOptions() lowers the temporal layer only within the lowest spatial layer")
	{
		MockListener listener;

		const auto manager =
		  createManager(std::addressof(listener), /*preferredLayers*/ { .spatial = 2, .temporal = 2 });
		const auto rtpStream = createRtpStreamRecv(MappedSsrc, /*spatialLayers*/ 3, /*temporalLayers*/ 3);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		feedLayers(
		  rtpStream.get(),
		  {
		    { .spatial = 0, .temporal = 0 },
		    { .spatial = 0, .temporal = 1 },
		    { .spatial = 0, .temporal = 2 },
		    { .spatial = 1, .temporal = 0 },
		    { .spatial = 1, .temporal = 1 },
		    { .spatial = 1, .temporal = 2 },
		    { .spatial = 2, .temporal = 0 },
		    { .spatial = 2, .temporal = 1 },
		    { .spatial = 2, .temporal = 2 }
    });

		const auto bitrateOptions = manager->GetBitrateOptions(shared.GetTimeMs());

		// Beyond sending nothing, the temporal layers of the lowest spatial layer
		// and then the preferred temporal layer of each spatial layer above it.
		const std::vector<RTC::ConsumerTypes::VideoLayers> expectedLayers{
			{ .spatial = 0, .temporal = 0 },
			{ .spatial = 0, .temporal = 1 },
			{ .spatial = 0, .temporal = 2 },
			{ .spatial = 1, .temporal = 2 },
			{ .spatial = 2, .temporal = 2 }
		};

		REQUIRE(bitrateOptions.options.size() == expectedLayers.size() + 1);

		for (size_t idx{ 0 }; idx < expectedLayers.size(); ++idx)
		{
			const auto& layers = bitrateOptions.options.at(idx + 1).layers;

			REQUIRE(layers.spatial == expectedLayers.at(idx).spatial);
			REQUIRE(layers.temporal == expectedLayers.at(idx).temporal);
		}
	}

	SECTION(
	  "SvcProducerStreamManager::GetBitrateOptions() offers the highest arriving temporal layer of a spatial layer above the lowest one")
	{
		MockListener listener;

		const auto manager =
		  createManager(std::addressof(listener), /*preferredLayers*/ { .spatial = 2, .temporal = 2 });
		const auto rtpStream = createRtpStreamRecv(MappedSsrc, /*spatialLayers*/ 3, /*temporalLayers*/ 3);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		// Spatial layer 1 announces three temporal layers but the highest one does
		// not arrive.
		feedLayers(
		  rtpStream.get(),
		  {
		    { .spatial = 0, .temporal = 0 },
		    { .spatial = 0, .temporal = 1 },
		    { .spatial = 0, .temporal = 2 },
		    { .spatial = 1, .temporal = 0 },
		    { .spatial = 1, .temporal = 1 },
		    { .spatial = 2, .temporal = 0 },
		    { .spatial = 2, .temporal = 1 },
		    { .spatial = 2, .temporal = 2 }
    });

		const auto bitrateOptions = manager->GetBitrateOptions(shared.GetTimeMs());
		const std::vector<RTC::ConsumerTypes::VideoLayers> expectedLayers{
			{ .spatial = 0, .temporal = 0 },
			{ .spatial = 0, .temporal = 1 },
			{ .spatial = 0, .temporal = 2 },
			{ .spatial = 1, .temporal = 1 },
			{ .spatial = 2, .temporal = 2 }
		};

		REQUIRE(bitrateOptions.options.size() == expectedLayers.size() + 1);

		for (size_t idx{ 0 }; idx < expectedLayers.size(); ++idx)
		{
			const auto& layers = bitrateOptions.options.at(idx + 1).layers;

			REQUIRE(layers.spatial == expectedLayers.at(idx).spatial);
			REQUIRE(layers.temporal == expectedLayers.at(idx).temporal);
		}
	}

	SECTION("SvcProducerStreamManager::GetDesiredBitrate() returns 0 when no producer stream is set")
	{
		MockListener listener;

		const auto manager        = createManager(std::addressof(listener));
		const int64_t nowMs       = shared.GetTimeMs();
		const auto desiredBitrate = manager->GetDesiredBitrate(nowMs);

		REQUIRE(desiredBitrate == 0);
	}

	SECTION("SvcProducerStreamManager::GetDesiredBitrate() (full SVC) returns total stream bitrate")
	{
		MockListener listener;

		// Full SVC (`ksvc` false).
		auto encodingContext = std::make_unique<MockEncodingContext>(3, 3, /*ksvc*/ false);

		const auto manager = createManager(
		  std::addressof(listener),
		  /*preferredLayers*/ { .spatial = 2, .temporal = 2 },
		  /*keyFrameSupported*/ true,
		  RTC::RTP::Types::MediaKind::VIDEO,
		  std::move(encodingContext));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc, 3, 3);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		feedRtpStreamRecv(rtpStream.get(), packet.get(), 100);

		const int64_t nowMs       = shared.GetTimeMs();
		const auto streamBitrate  = rtpStream->GetBitrate(nowMs);
		const auto desiredBitrate = manager->GetDesiredBitrate(nowMs);

		REQUIRE(desiredBitrate == streamBitrate);
	}

	SECTION(
	  "SvcProducerStreamManager::GetDesiredBitrate() (K-SVC) returns the maximum spatial-layer bitrate")
	{
		MockListener listener;

		// K-SVC (`ksvc` true): `GetDesiredBitrate()` iterates per-layer bitrates.
		auto encodingContext = std::make_unique<MockEncodingContext>(3, 3, /*ksvc*/ true);

		const auto manager = createManager(
		  std::addressof(listener),
		  /*preferredLayers*/ { .spatial = 2, .temporal = 2 },
		  /*keyFrameSupported*/ true,
		  RTC::RTP::Types::MediaKind::VIDEO,
		  std::move(encodingContext));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc, 3, 3);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		// Feed packets so total stream bitrate > 0.
		feedRtpStreamRecv(rtpStream.get(), packet.get(), 100);

		const int64_t nowMs       = shared.GetTimeMs();
		const auto desiredBitrate = manager->GetDesiredBitrate(nowMs);

		// K-SVC returns the max per-spatial-layer bitrate, and every packet is of
		// spatial layer 0.
		REQUIRE(desiredBitrate == rtpStream->GetSpatialLayerBitrate(nowMs, 0));
		REQUIRE(desiredBitrate > 0);
	}

	SECTION(
	  "SvcProducerStreamManager::RecalculateTargetLayers() returns false when no producer stream is set")
	{
		MockListener listener;

		const auto manager = createManager(std::addressof(listener));

		RTC::ConsumerTypes::VideoLayers newTargetLayers;

		const bool changed = manager->RecalculateTargetLayers(newTargetLayers);

		// No change from initial -1,-1 target.
		REQUIRE(changed == false);
		REQUIRE(newTargetLayers.spatial == -1);
	}

	SECTION("SvcProducerStreamManager::RecalculateTargetLayers() resets layers when stream score is 0")
	{
		MockListener listener;

		const auto manager   = createManager(std::addressof(listener));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		// Score is 0 by default.
		RTC::ConsumerTypes::VideoLayers newTargetLayers;

		const auto changed = manager->RecalculateTargetLayers(newTargetLayers);

		REQUIRE(newTargetLayers.spatial == -1);
		REQUIRE(changed == false);
	}

	SECTION(
	  "K-SVC: SvcProducerStreamManager::UpdateTargetLayers() requests keyframe on any spatial layer change")
	{
		MockListener listener;
		auto encodingContext = std::make_unique<MockEncodingContext>(3, 3, /*ksvc*/ true);

		const auto manager = createManager(
		  std::addressof(listener),
		  /*preferredLayers*/ { .spatial = 2, .temporal = 2 },
		  /*keyFrameSupported*/ true,
		  RTC::RTP::Types::MediaKind::VIDEO,
		  std::move(encodingContext));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		// For K-SVC, even a downgrade should trigger a keyframe request.
		manager->UpdateTargetLayers(2, 0);
		manager->GetEncodingContext()->SetCurrentSpatialLayer(2);
		manager->GetEncodingContext()->SetCurrentTemporalLayer(0);

		const auto keyFrameRequestCountBefore = listener.keyFrameRequestCount;

		// Downgrade in K-SVC also requests a keyframe.
		manager->UpdateTargetLayers(0, 0);

		REQUIRE(listener.keyFrameRequestCount > keyFrameRequestCountBefore);
		REQUIRE(listener.lastKeyFrameRequestedMappedSsrc == MappedSsrc);
	}

	SECTION(
	  "Full SVC: SvcProducerStreamManager::UpdateTargetLayers() does NOT request keyframe on spatial downgrade")
	{
		MockListener listener;
		auto encodingContext = std::make_unique<MockEncodingContext>(3, 3, /*ksvc*/ false);

		const auto manager = createManager(
		  std::addressof(listener),
		  /*preferredLayers*/ { .spatial = 2, .temporal = 2 },
		  /*keyFrameSupported*/ true,
		  RTC::RTP::Types::MediaKind::VIDEO,
		  std::move(encodingContext));
		const auto rtpStream = createRtpStreamRecv(MappedSsrc);

		manager->ProducerRtpStream(rtpStream.get(), MappedSsrc);

		// Manually set target AND current spatial layer to 2 so that a downgrade
		// to 0 does not qualify as an upgrade (newTarget 0 < current 2).
		manager->UpdateTargetLayers(2, 0);
		manager->GetEncodingContext()->SetCurrentSpatialLayer(2);
		manager->GetEncodingContext()->SetCurrentTemporalLayer(0);

		// Reset counter after the initial upgrade keyframe request.
		listener.keyFrameRequestCount = 0;

		// Downgrade in full SVC: current(2) > new target(0), so no keyframe is requested.
		manager->UpdateTargetLayers(0, 0);

		REQUIRE(listener.keyFrameRequestCount == 0);
	}
}
