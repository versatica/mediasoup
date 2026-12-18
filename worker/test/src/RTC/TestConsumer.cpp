#include "common.hpp"
#include "MediaSoupErrors.hpp"
#include "RTC/Consumer.hpp"
#include "RTC/RTCP/packet/Packet.hpp"
#include "RTC/RTP/Codecs/PayloadDescriptorHandler.hpp"
#include "RTC/RTP/Packet.hpp"
#include "RTC/RTP/RtpStream.hpp"
#include "RTC/RTP/RtpStreamRecv.hpp"
#include "RTC/RTP/RtpStreamSend.hpp"
#include "RTC/RTP/RtpTypes.hpp"
#include "test/include/RTC/RTP/rtpCommon.hpp"
#include "test/include/RTC/RTP/rtpTypesHelpers.hpp"
#include "mocks/include/MockShared.hpp"
#include <FBS/RTC/RTP/RtpTypes.h>
#include <FBS/RTC/Transport.h>
#include <flatbuffers/buffer.h>
#include <flatbuffers/flatbuffer_builder.h>
#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vector>

namespace
{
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

	class ConsumerListener : public RTC::Consumer::Listener
	{
	public:
		void OnConsumerSendRtpPacket(
		  RTC::Consumer* /*consumer*/,
		  RTC::RTP::Packet* packet,
		  const std::shared_ptr<RTC::RTP::RtpStreamSend::DiscardedOnSend>& /*discardedOnSend*/) final
		{
			this->sent.push_back(packet->GetSequenceNumber());
		}

		void OnConsumerRetransmitRtpPacket(
		  RTC::Consumer* /*consumer*/,
		  RTC::RTP::Packet* /*packet*/,
		  const std::shared_ptr<RTC::RTP::RtpStreamSend::DiscardedOnSend>& /*discardedOnSend*/) final
		{
		}

		void OnConsumerKeyFrameRequested(RTC::Consumer* /*consumer*/, uint32_t /*mappedSsrc*/) final
		{
		}

		void OnConsumerNeedBitrateChange(RTC::Consumer* /*consumer*/) final
		{
		}

		void OnConsumerProducerClosed(RTC::Consumer* /*consumer*/) final
		{
		}

		/**
		 * Verifies that the given number of packets have been sent, and that the
		 * sequence numbers are consecutive.
		 */
		void Verify(size_t size) const
		{
			REQUIRE(this->sent.size() == size);

			if (this->sent.size() <= 1)
			{
				return;
			}

			// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
			uint16_t currentSeq = this->sent[0];

			for (auto it = std::next(this->sent.begin()); it != this->sent.end(); ++it)
			{
				REQUIRE(*it == currentSeq + 1);

				currentSeq = *it;
			}
		}

	private:
		std::vector<uint16_t> sent;
	};
} // namespace

SCENARIO("Consumer with SimpleProducerStreamManager", "[rtp][consumer]")
{
	constexpr uint32_t Ssrc{ 1234567890 };
	constexpr uint8_t PayloadType{ 111 };
	// This is the size of the original packet.
	constexpr size_t OriginalPacketLength{ 16 };

	mocks::MockShared shared(/*getTimeUs*/
	                         []() -> int64_t
	                         {
		                         return 1000 * 1000;
	                         });

	const auto createConsumer = [&shared](
	                              ConsumerListener* listener,
	                              const std::string& consumerId,
	                              uint32_t numEncodings) -> std::unique_ptr<RTC::Consumer>
	{
		const auto codec =
		  rtpTypesHelpers::CreateRtpCodecParameters("audio/opus", PayloadType, /*clockRate*/ 48000);
		const auto encoding = rtpTypesHelpers::CreateRtpEncodingParameters(Ssrc);

		std::vector<RTC::RTP::Types::RtpEncodingParameters> encodings;

		encodings.reserve(numEncodings);

		for (uint32_t idx{ 0 }; idx < numEncodings; ++idx)
		{
			encodings.push_back(rtpTypesHelpers::CreateRtpEncodingParameters(Ssrc + idx));
		}

		const auto rtpParameters =
		  rtpTypesHelpers::CreateRtpParameters("mid", { codec }, encodings, "cname");

		flatbuffers::FlatBufferBuilder bufferBuilder;

		const auto consumerIdOffset    = bufferBuilder.CreateString(consumerId);
		const auto producerIdOffset    = bufferBuilder.CreateString("producerId");
		const auto rtpParametersOffset = rtpParameters.FillBuffer(bufferBuilder);
		const std::vector<flatbuffers::Offset<FBS::RTC::RTP::Types::RtpEncodingParameters>>
		  consumableEncodings{ encoding.FillBuffer(bufferBuilder) };
		const auto consumableEncodingsOffset = bufferBuilder.CreateVector(consumableEncodings);

		auto consumeRequestBuilder = FBS::RTC::TransportConsumeRequestBuilder(bufferBuilder);

		consumeRequestBuilder.add_consumerId(consumerIdOffset);
		consumeRequestBuilder.add_producerId(producerIdOffset);
		consumeRequestBuilder.add_kind(FBS::RTC::RTP::Types::MediaKind::AUDIO);
		consumeRequestBuilder.add_rtpParameters(rtpParametersOffset);
		consumeRequestBuilder.add_type(FBS::RTC::RTP::Types::RtpParametersType::SIMPLE);
		consumeRequestBuilder.add_consumableRtpEncodings(consumableEncodingsOffset);
		consumeRequestBuilder.add_paused(false);
		consumeRequestBuilder.add_ignoreDtx(false);

		bufferBuilder.Finish(consumeRequestBuilder.Finish());

		const auto* const consumeRequest =
		  flatbuffers::GetRoot<FBS::RTC::TransportConsumeRequest>(bufferBuilder.GetBufferPointer());

		return std::make_unique<RTC::Consumer>(
		  std::addressof(shared),
		  consumeRequest->consumerId()->str(),
		  "transportId",
		  consumeRequest->producerId()->str(),
		  listener,
		  consumeRequest);
	};

	const std::vector<uint8_t> scores{ 10 };

	RtpStreamRecvListener streamRecvListener;
	ConsumerListener listener;

	const auto consumer = createConsumer(std::addressof(listener), "consumerId", /*numEncodings*/ 1);
	const RTC::RTP::RtpStream::Params params{ .mimeType = RTC::RTP::Types::RtpCodecMimeType(
		                                          RTC::RTP::Types::MediaKind::AUDIO,
		                                          RTC::RTP::Types::RtpCodecMimeSubtype::OPUS) };
	const auto rtpStream = std::make_unique<RTC::RTP::RtpStreamRecv>(
	  std::addressof(streamRecvListener), std::addressof(shared), params, 0, false);

	consumer->ProducerRtpStreamScores(std::addressof(scores));

	// NOTE: mappedSsrc here MUST be 1234567890 (otherwise Consumer will crash).
	// This is guaranteed by Producer class, however here we must do it manually.
	consumer->ProducerNewRtpStream(rtpStream.get(), Ssrc);

	// TODO: We should NOT parse RTP packets for tests anymore. We should use
	// RTC::RTP::Packet::Factory() instead.
	// clang-format off
	alignas(4) uint8_t buffer[] =
	{
		0x80, 0x01, 0x00, 0x08,
		0x00, 0x00, 0x00, 0x04,
		0x49, 0x96, 0x02, 0xD2, // SSRC: 1234567890 (must be this exact value).
		// Payload (4 bytes).
		0xFF, 0xFF, 0xFF, 0xFF,
		// From here this is just buffer enough for the variable length payload so
		// when cloning the packet it doesn't read non allocated memory.
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF,
		0xFF, 0xFF, 0xFF, 0xFF
	};
	// clang-format on

	SECTION("RTP packets are not forwarded when the consumer is not active")
	{
		const std::unique_ptr<RTC::RTP::Packet> packet(
		  RTC::RTP::Packet::Parse(buffer, OriginalPacketLength + 64));
		std::shared_ptr<RTC::RTP::Packet> sharedPacket;

		packet->SetPayloadType(PayloadType);

		consumer->SendRtpPacket(packet.get(), sharedPacket);

		listener.Verify(0);
	}

	SECTION("RTP packets are not forwarded for unsupported payload types")
	{
		// Indicate that the transport is connected in order to activate the consumer.
		consumer->TransportConnected();

		const std::unique_ptr<RTC::RTP::Packet> packet(
		  RTC::RTP::Packet::Parse(buffer, OriginalPacketLength + 64));
		std::shared_ptr<RTC::RTP::Packet> sharedPacket;

		packet->SetPayloadType(PayloadType + 1);

		consumer->SendRtpPacket(packet.get(), sharedPacket);

		listener.Verify(0);
	}

	SECTION("RTP packets with empty payload are not forwarded")
	{
		// Indicate that the transport is connected in order to activate the consumer.
		consumer->TransportConnected();

		const std::unique_ptr<RTC::RTP::Packet> packet(
		  RTC::RTP::Packet::Parse(buffer, OriginalPacketLength + 64));
		std::shared_ptr<RTC::RTP::Packet> sharedPacket;

		packet->SetPayloadType(PayloadType);
		packet->RemovePayload();

		consumer->SendRtpPacket(packet.get(), sharedPacket);

		listener.Verify(0);
	}

	SECTION("outgoing RTP packets are forwarded with increased sequence number")
	{
		// Indicate that the transport is connected in order to activate the consumer.
		consumer->TransportConnected();

		const std::unique_ptr<RTC::RTP::Packet> packet(
		  RTC::RTP::Packet::Parse(buffer, OriginalPacketLength + 64));
		std::shared_ptr<RTC::RTP::Packet> sharedPacket;

		uint16_t seq{ 1 };

		// NOTE: The Router creates a new shared packet for every packet received
		// from the Producer, so we must reset it before every send (the Consumer
		// fills it with a clone of the packet if it stores it).
		packet->SetSequenceNumber(seq++);
		packet->SetPayloadType(PayloadType);

		consumer->SendRtpPacket(packet.get(), sharedPacket);

		packet->SetSequenceNumber(seq++);

		sharedPacket.reset();

		consumer->SendRtpPacket(packet.get(), sharedPacket);

		packet->SetSequenceNumber(seq++);

		sharedPacket.reset();

		consumer->SendRtpPacket(packet.get(), sharedPacket);

		packet->SetSequenceNumber(seq++);
		// Remove the payload so it won't be sent.
		packet->RemovePayload();

		sharedPacket.reset();

		consumer->SendRtpPacket(packet.get(), sharedPacket);

		listener.Verify(3);
	}

	SECTION("a packet whose sequence number was already dropped is not forwarded")
	{
		// Indicate that the transport is connected in order to activate the consumer.
		consumer->TransportConnected();

		const std::unique_ptr<RTC::RTP::Packet> packet(
		  RTC::RTP::Packet::Parse(buffer, OriginalPacketLength + 64));
		std::shared_ptr<RTC::RTP::Packet> sharedPacket;

		uint16_t seq{ 1 };

		for (; seq <= 3; ++seq)
		{
			packet->SetSequenceNumber(seq);
			packet->SetPayloadType(PayloadType);

			sharedPacket.reset();

			consumer->SendRtpPacket(packet.get(), sharedPacket);
		}

		// This sequence number is dropped, its payload type is not supported.
		packet->SetSequenceNumber(seq);
		packet->SetPayloadType(PayloadType + 1);

		sharedPacket.reset();

		consumer->SendRtpPacket(packet.get(), sharedPacket);

		// A duplicate of it arrives, now with a supported payload type. `Input()`
		// generates no output for an already dropped sequence number, so the packet
		// must not be forwarded with an unset one.
		packet->SetPayloadType(PayloadType);

		sharedPacket.reset();

		consumer->SendRtpPacket(packet.get(), sharedPacket);

		listener.Verify(3);
	}

	SECTION("a consumer that is not a pipe one rejects more than one encoding")
	{
		REQUIRE_THROWS_AS(
		  createConsumer(std::addressof(listener), "consumerId2", /*numEncodings*/ 2),
		  MediaSoupTypeError);
	}
}

SCENARIO("Consumer with SvcProducerStreamManager", "[rtp][consumer]")
{
	constexpr uint32_t Ssrc{ 1234567890 };
	constexpr uint8_t VideoPayloadType{ 100 };
	constexpr uint32_t ClockRate{ 90000 };

	class MockPayloadDescriptorHandler : public RTC::RTP::Codecs::PayloadDescriptorHandler
	{
	public:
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

	// Current time, moved while feeding the Producer stream so that its bitrate
	// spans a period.
	int64_t nowUs{ 1000000000000 };

	mocks::MockShared mockShared(/*getTimeUs*/
	                             [&nowUs]() -> int64_t
	                             {
		                             return nowUs;
	                             });

	const std::vector<uint8_t> scores{ 10 };
	const RTC::RTP::RtpStream::Params params{ .ssrc     = Ssrc,
	                                          .mimeType = RTC::RTP::Types::RtpCodecMimeType(
		                                          RTC::RTP::Types::MediaKind::VIDEO,
		                                          RTC::RTP::Types::RtpCodecMimeSubtype::VP9),
	                                          .clockRate      = ClockRate,
	                                          .spatialLayers  = 1,
	                                          .temporalLayers = 3 };

	RtpStreamRecvListener streamRecvListener;
	ConsumerListener listener;

	const auto rtpStream = std::make_unique<RTC::RTP::RtpStreamRecv>(
	  std::addressof(streamRecvListener), std::addressof(mockShared), params, 0, false);

	const auto codec =
	  rtpTypesHelpers::CreateRtpCodecParameters("video/VP9", VideoPayloadType, ClockRate);

	auto encoding = rtpTypesHelpers::CreateRtpEncodingParameters(Ssrc);

	encoding.scalabilityMode = "L1T3";

	const auto rtpParameters =
	  rtpTypesHelpers::CreateRtpParameters("mid", { codec }, { encoding }, "cname");

	flatbuffers::FlatBufferBuilder bufferBuilder;

	const auto consumerIdOffset    = bufferBuilder.CreateString("consumerId");
	const auto producerIdOffset    = bufferBuilder.CreateString("producerId");
	const auto rtpParametersOffset = rtpParameters.FillBuffer(bufferBuilder);
	const std::vector<flatbuffers::Offset<FBS::RTC::RTP::Types::RtpEncodingParameters>> consumableEncodings{
		encoding.FillBuffer(bufferBuilder)
	};
	const auto consumableEncodingsOffset = bufferBuilder.CreateVector(consumableEncodings);

	auto consumeRequestBuilder = FBS::RTC::TransportConsumeRequestBuilder(bufferBuilder);

	consumeRequestBuilder.add_consumerId(consumerIdOffset);
	consumeRequestBuilder.add_producerId(producerIdOffset);
	consumeRequestBuilder.add_kind(FBS::RTC::RTP::Types::MediaKind::VIDEO);
	consumeRequestBuilder.add_rtpParameters(rtpParametersOffset);
	consumeRequestBuilder.add_type(FBS::RTC::RTP::Types::RtpParametersType::SVC);
	consumeRequestBuilder.add_consumableRtpEncodings(consumableEncodingsOffset);
	consumeRequestBuilder.add_paused(false);
	consumeRequestBuilder.add_ignoreDtx(false);

	bufferBuilder.Finish(consumeRequestBuilder.Finish());

	const auto* const consumeRequest =
	  flatbuffers::GetRoot<FBS::RTC::TransportConsumeRequest>(bufferBuilder.GetBufferPointer());

	const auto consumer = std::make_unique<RTC::Consumer>(
	  std::addressof(mockShared),
	  consumeRequest->consumerId()->str(),
	  "transportId",
	  consumeRequest->producerId()->str(),
	  std::addressof(listener),
	  consumeRequest);

	const std::unique_ptr<RTC::RTP::Packet> packet(
	  RTC::RTP::Packet::Factory(rtpCommon::FactoryBuffer, sizeof(rtpCommon::FactoryBuffer)));

	packet->SetPayloadType(VideoPayloadType);
	packet->SetSsrc(Ssrc);
	packet->SetTimestamp(1000);
	packet->SetPayloadLength(40);

	auto ownedHandler = std::make_unique<MockPayloadDescriptorHandler>();

	auto* const handler = ownedHandler.get();

	packet->SetPayloadDescriptorHandler(std::move(ownedHandler));

	std::shared_ptr<RTC::RTP::Packet> sharedPacket;

	const auto sendRtpPacket = [&consumer, &packet, handler, &sharedPacket](
	                             uint16_t seq, bool isKeyFrame, bool processResult) -> void
	{
		handler->isKeyFrame    = isKeyFrame;
		handler->processResult = processResult;

		packet->SetSequenceNumber(seq);

		// NOTE: The Router creates a new shared packet for every packet received
		// from the Producer.
		sharedPacket.reset();

		consumer->SendRtpPacket(packet.get(), sharedPacket);
	};

	// Make the Producer stream receive traffic, so the Consumer finds a layer with
	// bitrate to target once the transport connects.
	for (uint16_t seq{ 1 }; seq <= 100; ++seq)
	{
		packet->SetSequenceNumber(seq);

		rtpStream->ReceivePacket(packet.get(), mockShared.GetTimeUs());

		nowUs += 1000;
	}

	rtpStream->ResetScore(10, /*notify*/ false);

	consumer->ProducerRtpStreamScores(std::addressof(scores));
	consumer->ProducerNewRtpStream(rtpStream.get(), Ssrc);

	SECTION("the sequence number sync survives a sync key frame dropped by the codec")
	{
		consumer->TransportConnected();

		sendRtpPacket(1001, /*isKeyFrame*/ true, /*processResult*/ true);
		sendRtpPacket(1002, /*isKeyFrame*/ false, /*processResult*/ true);
		sendRtpPacket(1003, /*isKeyFrame*/ false, /*processResult*/ true);

		listener.Verify(3);

		// The reconnection requires a new sync.
		consumer->TransportDisconnected();
		consumer->TransportConnected();

		// Not a key frame, so it is buffered while waiting for the sync one.
		sendRtpPacket(1004, /*isKeyFrame*/ false, /*processResult*/ true);

		// The key frame that syncs is dropped by the codec.
		sendRtpPacket(1005, /*isKeyFrame*/ true, /*processResult*/ false);
		sendRtpPacket(1006, /*isKeyFrame*/ false, /*processResult*/ true);

		// The packet that follows the dropped one goes out right after the last
		// one sent before the reconnection.
		listener.Verify(4);
	}

	SECTION("a packet buffered before the sync key frame is sent after it across the sequence wrap")
	{
		consumer->TransportConnected();

		// Not a key frame, so it is buffered while waiting for the sync one.
		sendRtpPacket(0, /*isKeyFrame*/ false, /*processResult*/ true);

		// The sync key frame arrives later and comes right before it, across the
		// sequence wrap.
		sendRtpPacket(65535, /*isKeyFrame*/ true, /*processResult*/ true);

		listener.Verify(2);
	}
}
