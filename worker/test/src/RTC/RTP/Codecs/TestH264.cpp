#include "common.hpp"
#include "RTC/Consts.hpp"
#include "RTC/RTP/Codecs/DependencyDescriptor.hpp"
#include "RTC/RTP/Codecs/H264.hpp"
#include "RTC/RTP/Codecs/PayloadDescriptorHandler.hpp"
#include "RTC/RTP/Packet.hpp"
#include "RTC/RTP/rtpDictionaries.hpp"
#include "test/include/RTC/RTP/rtpCommon.hpp"
#include "test/include/testHelpers.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstring> // std::memcpy()
#include <vector>

SCENARIO("H264 payload descriptor", "[rtp][codecs][h264]")
{
	constexpr uint8_t DependencyDescriptorId{ static_cast<uint8_t>(
		RTC::RTP::RtpHeaderExtensionUri::Type::DEPENDENCY_DESCRIPTOR) };

	// Single NAL unit packet holding an SPS.
	// clang-format off
	static constexpr uint8_t KeyFramePayload[] =
	{
		0x07, 0x80, 0x11, 0x00
	};

	// Single NAL unit packet holding a non IDR slice.
	static constexpr uint8_t DeltaFramePayload[] =
	{
		0x01, 0x80, 0x11, 0x00
	};
	// clang-format on

	// Templates of the L1T2 stream the Dependency Descriptors below belong to,
	// one per temporal layer.
	constexpr uint8_t LowerLayerTemplate{ 1 };
	constexpr uint8_t UpperLayerTemplate{ 2 };

	// Creates an H264 packet carrying the given Dependency Descriptor in an RTP
	// header extension `reservedLen` bytes long, which is the room the Producer
	// makes in it for the Consumers to rewrite the descriptor.
	const auto createPacket = [](
	                            const uint8_t* dependencyDescriptor,
	                            uint8_t len,
	                            uint8_t reservedLen,
	                            bool keyFrame) -> std::unique_ptr<RTC::RTP::Packet>
	{
		std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Factory(
			rtpCommon::FactoryBuffer, sizeof(rtpCommon::FactoryBuffer)) };

		REQUIRE(packet);

		if (dependencyDescriptor)
		{
			uint8_t value[RTC::Consts::TwoByteRtpExtensionMaxLength]{};

			std::memcpy(value, dependencyDescriptor, len);

			const std::vector<RTC::RTP::Packet::Extension> extensions{
				{ RTC::RTP::RtpHeaderExtensionUri::Type::DEPENDENCY_DESCRIPTOR,
				 DependencyDescriptorId, reservedLen,
				 value }
			};

			REQUIRE(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::Auto, extensions) == true);

			// As the Producer does, tell the length the descriptor really has.
			REQUIRE(packet->UpdateDependencyDescriptor(dependencyDescriptor, len));
		}

		if (keyFrame)
		{
			packet->SetPayload(KeyFramePayload, sizeof(KeyFramePayload));
		}
		else
		{
			packet->SetPayload(DeltaFramePayload, sizeof(DeltaFramePayload));
		}

		return packet;
	};

	// Parses the template dependency structure of an L1T2 stream into the given
	// context. The descriptors of its delta frames are read with it.
	//
	// In that stream a frame of the lower temporal layer is a switch point for
	// both layers, while one of the upper layer is a switch point for neither.
	const auto parseStructure = [](RTC::RTP::Codecs::DependencyDescriptor::Context& context) -> void
	{
		// clang-format off
		const uint8_t keyFrameDescriptor[] =
		{
			0x80, 0x00, 0xE8, 0x80,
			0x01, 0x1E, 0xA8, 0x51,
			0x41, 0x01, 0x0C, 0x13,
			0xFC, 0x0B, 0x3C
		};
		// clang-format on

		const std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor> keyFrame{
			RTC::RTP::Codecs::DependencyDescriptor::Parse(
			  keyFrameDescriptor, sizeof(keyFrameDescriptor), context)
		};

		REQUIRE(keyFrame);
	};

	// Runs a frame of the given template through a Consumer that did not
	// negotiate the Dependency Descriptor and returns whether it is forwarded.
	// The template gives the frame its temporal layer. Several packets of one
	// frame share a frame number, the last one ending it.
	const auto processFrame =
	  [&createPacket](
	    RTC::RTP::Codecs::H264::EncodingContext& context,
	    RTC::RTP::Codecs::DependencyDescriptor::Context& dependencyDescriptorContext,
	    uint8_t templateId,
	    bool endOfFrame,
	    uint16_t frameNumber,
	    bool keyFrame) -> bool
	{
		// Mandatory fields only: start and end of frame, template id and frame
		// number.
		const uint8_t descriptor[] = { static_cast<uint8_t>(
		                                (endOfFrame ? uint32_t{ 0x40 } : uint32_t{ 0x00 }) | templateId),
		                               static_cast<uint8_t>(uint32_t{ frameNumber } >> 8),
		                               static_cast<uint8_t>(uint32_t{ frameNumber } & 0xFF) };

		const auto packet = createPacket(
		  descriptor, static_cast<uint8_t>(sizeof(descriptor)), /*reservedLen*/ 4, keyFrame);

		REQUIRE(RTC::RTP::Codecs::H264::ProcessRtpPacket(packet.get(), dependencyDescriptorContext));

		bool marker{ false };

		return packet->ProcessPayload(std::addressof(context), marker);
	};

	SECTION("parse payload descriptor")
	{
		// clang-format off
		const uint8_t originalBuffer[] =
		{
			0x07, 0x80, 0x11, 0x00
		};
		// clang-format on

		// Keep a copy of the original buffer for comparing.
		uint8_t buffer[4] = { 0 };

		std::memcpy(buffer, originalBuffer, sizeof(buffer));

		const std::unique_ptr<RTC::RTP::Codecs::H264::PayloadDescriptor> payloadDescriptor{
			RTC::RTP::Codecs::H264::Parse(buffer, sizeof(buffer))
		};

		REQUIRE(payloadDescriptor);
		REQUIRE(payloadDescriptor->isKeyFrame);
		REQUIRE(
		  helpers::AreBuffersEqual(buffer, sizeof(buffer), originalBuffer, sizeof(originalBuffer)) ==
		  true);
	}

	// The Dependency Descriptor tells the layers of the frame regardless of the
	// codec, and it must be rewritten for the layers each Consumer is given, so
	// it takes over whenever the packet carries one.
	SECTION("the Dependency Descriptor takes over when the packet carries one")
	{
		// Key frame carrying the template dependency structure of an L1T2 stream.
		// clang-format off
		const uint8_t keyFrameDescriptor[] =
		{
			0x80, 0x00, 0xE8, 0x80,
			0x01, 0x1E, 0xA8, 0x51,
			0x41, 0x01, 0x0C, 0x13,
			0xFC, 0x0B, 0x3C
		};

		// Mandatory fields only, so nothing tells about the active decode targets.
		const uint8_t deltaFrameDescriptor[] =
		{
			0x00, 0x00, 0xE8
		};
		// clang-format on

		RTC::RTP::Codecs::DependencyDescriptor::Context dependencyDescriptorContext;

		// NOTE: Taken apart from any packet, just to get the structure that the
		// delta frame below is parsed with.
		const std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor> keyFrame{
			RTC::RTP::Codecs::DependencyDescriptor::Parse(
			  keyFrameDescriptor, sizeof(keyFrameDescriptor), dependencyDescriptorContext)
		};

		REQUIRE(keyFrame);
		REQUIRE(dependencyDescriptorContext.templateDependencyStructure->decodeTargetCount == 2);

		// Room for the active decode targets bitmask the Consumer writes.
		const auto packet = createPacket(
		  deltaFrameDescriptor, sizeof(deltaFrameDescriptor), /*reservedLen*/ 4, /*keyFrame*/ true);

		REQUIRE(RTC::RTP::Codecs::H264::ProcessRtpPacket(packet.get(), dependencyDescriptorContext));

		// The H264 payload descriptor handler never reserves room for a rewritten
		// Dependency Descriptor, so a non zero length tells that the Dependency
		// Descriptor one took over.
		REQUIRE(packet->GetDependencyDescriptorMaxLength() > 0);
		REQUIRE(packet->GetSpatialLayer() == 0);
		REQUIRE(packet->GetTemporalLayer() == 0);

		// A Consumer that only wants the lowest temporal layer.
		const RTC::RTP::Codecs::EncodingContext::Params params{ .spatialLayers              = 1,
		                                                        .temporalLayers             = 2,
		                                                        .preferDependencyDescriptor = true };

		RTC::RTP::Codecs::H264::EncodingContext context(params);

		context.SetCurrentSpatialLayer(0);
		context.SetCurrentTemporalLayer(0);
		context.SetTargetSpatialLayer(0);
		context.SetTargetTemporalLayer(0);

		bool marker{ false };

		REQUIRE(packet->ProcessPayload(std::addressof(context), marker));

		// And it's told that only decode target 0 is active.
		std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor> forwarded;

		packet->ReadDependencyDescriptor(forwarded, dependencyDescriptorContext);

		REQUIRE(forwarded);
		REQUIRE(forwarded->activeDecodeTargetsBitmask == 0b01);
	}

	// Nothing but the Dependency Descriptor tells the temporal layer of an H264
	// packet, so a Consumer that did not negotiate the extension, and is hence
	// served by the payload descriptor of the codec, must be filtered with the
	// layer the descriptor carries all the same.
	SECTION("a Consumer that did not negotiate the Dependency Descriptor still filters layers")
	{
		// Key frame carrying the template dependency structure of an L1T2 stream.
		// clang-format off
		const uint8_t keyFrameDescriptor[] =
		{
			0x80, 0x00, 0xE8, 0x80,
			0x01, 0x1E, 0xA8, 0x51,
			0x41, 0x01, 0x0C, 0x13,
			0xFC, 0x0B, 0x3C
		};

		// Mandatory fields only, of the lowest temporal layer.
		const uint8_t lowerFrameDescriptor[] =
		{
			0x00, 0x00, 0xE8
		};

		// The same of the upper temporal layer.
		const uint8_t upperFrameDescriptor[] =
		{
			0x02, 0x00, 0xE9
		};
		// clang-format on

		RTC::RTP::Codecs::DependencyDescriptor::Context dependencyDescriptorContext;

		const std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor> keyFrame{
			RTC::RTP::Codecs::DependencyDescriptor::Parse(
			  keyFrameDescriptor, sizeof(keyFrameDescriptor), dependencyDescriptorContext)
		};

		REQUIRE(keyFrame);

		// The frames this test needs, one per temporal layer.
		const std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor> lowerFrame{
			RTC::RTP::Codecs::DependencyDescriptor::Parse(
			  lowerFrameDescriptor, sizeof(lowerFrameDescriptor), dependencyDescriptorContext)
		};

		REQUIRE(lowerFrame);
		REQUIRE(lowerFrame->temporalLayer == 0);

		const std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor> upperFrame{
			RTC::RTP::Codecs::DependencyDescriptor::Parse(
			  upperFrameDescriptor, sizeof(upperFrameDescriptor), dependencyDescriptorContext)
		};

		REQUIRE(upperFrame);
		REQUIRE(upperFrame->temporalLayer == 1);

		// A Consumer that did not negotiate the extension and only wants the
		// lowest temporal layer.
		const RTC::RTP::Codecs::EncodingContext::Params params{ .spatialLayers              = 1,
		                                                        .temporalLayers             = 2,
		                                                        .preferDependencyDescriptor = false };

		RTC::RTP::Codecs::H264::EncodingContext context(params);

		context.SetCurrentSpatialLayer(0);
		context.SetCurrentTemporalLayer(0);
		context.SetTargetSpatialLayer(0);
		context.SetTargetTemporalLayer(0);

		bool marker{ false };

		// The frame of the lowest temporal layer is forwarded.
		const auto lowerPacket = createPacket(
		  lowerFrameDescriptor, sizeof(lowerFrameDescriptor), /*reservedLen*/ 4, /*keyFrame*/ true);

		REQUIRE(RTC::RTP::Codecs::H264::ProcessRtpPacket(lowerPacket.get(), dependencyDescriptorContext));

		REQUIRE(lowerPacket->ProcessPayload(std::addressof(context), marker));

		// The one above it is not, which only the Dependency Descriptor tells.
		const auto upperPacket = createPacket(
		  upperFrameDescriptor, sizeof(upperFrameDescriptor), /*reservedLen*/ 4, /*keyFrame*/ true);

		REQUIRE(RTC::RTP::Codecs::H264::ProcessRtpPacket(upperPacket.get(), dependencyDescriptorContext));

		REQUIRE(!upperPacket->ProcessPayload(std::addressof(context), marker));
	}

	// A simulcast Consumer is given one of several streams, so its spatial layer
	// is chosen by the `ProducerStreamManager` when it picks the stream and the
	// target spatial layer of its encoding context is never set.
	SECTION("the Dependency Descriptor of a simulcast Consumer filters temporal layers only")
	{
		// clang-format off
		const uint8_t keyFrameDescriptor[] =
		{
			0x80, 0x00, 0xE8, 0x80,
			0x01, 0x1E, 0xA8, 0x51,
			0x41, 0x01, 0x0C, 0x13,
			0xFC, 0x0B, 0x3C
		};

		const uint8_t deltaFrameDescriptor[] =
		{
			0x00, 0x00, 0xE8
		};
		// clang-format on

		RTC::RTP::Codecs::DependencyDescriptor::Context dependencyDescriptorContext;

		const std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor> keyFrame{
			RTC::RTP::Codecs::DependencyDescriptor::Parse(
			  keyFrameDescriptor, sizeof(keyFrameDescriptor), dependencyDescriptorContext)
		};

		REQUIRE(keyFrame);

		const auto packet = createPacket(
		  deltaFrameDescriptor, sizeof(deltaFrameDescriptor), /*reservedLen*/ 4, /*keyFrame*/ true);

		REQUIRE(RTC::RTP::Codecs::H264::ProcessRtpPacket(packet.get(), dependencyDescriptorContext));

		const RTC::RTP::Codecs::EncodingContext::Params params{
			.spatialLayers = 1, .temporalLayers = 2, .simulcast = true, .preferDependencyDescriptor = true
		};

		RTC::RTP::Codecs::H264::EncodingContext context(params);

		// Just as `SimulcastProducerStreamManager` does: only the temporal layers
		// are given to the context, so the spatial ones are left at -1.
		context.SetTargetTemporalLayer(1);
		context.SetCurrentTemporalLayer(1);

		REQUIRE(context.GetTargetSpatialLayer() == -1);

		bool marker{ false };

		// It must be forwarded rather than aborting on the unset spatial layer.
		REQUIRE(packet->ProcessPayload(std::addressof(context), marker));

		// And every decode target of the stream is told active, since no spatial
		// layer is being filtered out.
		std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor> forwarded;

		packet->ReadDependencyDescriptor(forwarded, dependencyDescriptorContext);

		REQUIRE(forwarded);
		REQUIRE(forwarded->activeDecodeTargetsBitmask == 0b11);
	}

	SECTION("the Dependency Descriptor of a simulcast Consumer goes on across a stream switch")
	{
		constexpr uint16_t KeyFrameNumber{ 232 };

		// Key frame of an L1T2 stream, numbered 232.
		// clang-format off
		const uint8_t keyFrameDescriptor[] =
		{
			0x80, 0x00, 0xE8, 0x80,
			0x01, 0x1E, 0xA8, 0x51,
			0x41, 0x01, 0x0C, 0x13,
			0xFC, 0x0B, 0x3C
		};
		// clang-format on

		const RTC::RTP::Codecs::EncodingContext::Params params{
			.spatialLayers = 1, .temporalLayers = 2, .simulcast = true, .preferDependencyDescriptor = true
		};

		RTC::RTP::Codecs::H264::EncodingContext context(params);

		context.SetTargetTemporalLayer(1);
		context.SetCurrentTemporalLayer(1);

		// Each encoding of the Producer is parsed with a context of its own, as
		// `RtpStreamRecv` holds one per incoming SSRC. Replaying the same key frame
		// against a fresh one is a second encoder numbering its frames on its own.
		RTC::RTP::Codecs::DependencyDescriptor::Context streamA;
		RTC::RTP::Codecs::DependencyDescriptor::Context streamB;

		// Runs a key frame all the way through the packet, so that the handler is
		// chosen as it is for a real one, and gives back the frame number the
		// endpoint ends up being told.
		const auto forwardKeyFrame =
		  [&](RTC::RTP::Codecs::DependencyDescriptor::Context& streamContext) -> uint16_t
		{
			const auto packet = createPacket(
			  keyFrameDescriptor,
			  sizeof(keyFrameDescriptor),
			  /*reservedLen*/ sizeof(keyFrameDescriptor) + 1,
			  /*keyFrame*/ true);

			REQUIRE(RTC::RTP::Codecs::H264::ProcessRtpPacket(packet.get(), streamContext));

			bool marker{ false };

			REQUIRE(packet->ProcessPayload(std::addressof(context), marker));

			std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor> forwarded;

			// NOTE: Into a copy, since reading a key frame back parses its structure
			// again and would replace the one of the stream.
			auto readContext = streamContext;

			REQUIRE(packet->ReadDependencyDescriptor(forwarded, readContext));
			REQUIRE(forwarded);

			return forwarded->frameNumber;
		};

		context.SyncRequired();

		// The first stream is given as it comes.
		REQUIRE(forwardKeyFrame(streamA) == KeyFrameNumber);

		// And the one switched to, whose key frame would otherwise repeat a frame
		// number already given and be dropped by the endpoint for being older than
		// the one that brought the structure it holds, follows it instead.
		context.SyncRequired();

		REQUIRE(forwardKeyFrame(streamB) == KeyFrameNumber + 1);
	}

	SECTION("the temporal layer is only switched up where the Dependency Descriptor allows it")
	{
		RTC::RTP::Codecs::DependencyDescriptor::Context dependencyDescriptorContext;

		parseStructure(dependencyDescriptorContext);

		const RTC::RTP::Codecs::EncodingContext::Params params{ .spatialLayers              = 1,
		                                                        .temporalLayers             = 2,
		                                                        .preferDependencyDescriptor = false };

		RTC::RTP::Codecs::H264::EncodingContext context(params);

		context.SetCurrentSpatialLayer(0);
		context.SetCurrentTemporalLayer(0);
		context.SetTargetSpatialLayer(0);
		context.SetTargetTemporalLayer(0);

		// The upper temporal layer is not wanted yet.
		REQUIRE(!processFrame(
		  context, dependencyDescriptorContext, UpperLayerTemplate, true, 233, /*keyFrame*/ false));

		context.SetTargetTemporalLayer(1);

		// It is wanted now, but a frame of that very layer is no switch point for
		// it, so entering there would forward a frame that depends on the ones
		// dropped so far.
		REQUIRE(!processFrame(
		  context, dependencyDescriptorContext, UpperLayerTemplate, true, 234, /*keyFrame*/ false));
		REQUIRE(context.GetCurrentTemporalLayer() == 0);

		// A frame of the lower layer is a switch point for the upper one, so the
		// Consumer is moved into it there.
		REQUIRE(processFrame(
		  context, dependencyDescriptorContext, LowerLayerTemplate, true, 235, /*keyFrame*/ false));
		REQUIRE(context.GetCurrentTemporalLayer() == 1);

		REQUIRE(processFrame(
		  context, dependencyDescriptorContext, UpperLayerTemplate, true, 236, /*keyFrame*/ false));
	}

	SECTION("a key frame switches up to the target temporal layer on its own")
	{
		RTC::RTP::Codecs::DependencyDescriptor::Context dependencyDescriptorContext;

		parseStructure(dependencyDescriptorContext);

		const RTC::RTP::Codecs::EncodingContext::Params params{ .spatialLayers              = 1,
		                                                        .temporalLayers             = 2,
		                                                        .preferDependencyDescriptor = false };

		RTC::RTP::Codecs::H264::EncodingContext context(params);

		context.SetCurrentSpatialLayer(0);
		context.SetCurrentTemporalLayer(0);
		context.SetTargetSpatialLayer(0);
		context.SetTargetTemporalLayer(1);

		// A frame of the upper temporal layer is a switch point for no layer at
		// all, yet a key frame depends on nothing, so the Consumer moves into the
		// target layer there all the same. This is what a stream whose descriptor
		// never marks a switch point rests on.
		REQUIRE(processFrame(
		  context, dependencyDescriptorContext, UpperLayerTemplate, true, 233, /*keyFrame*/ true));
		REQUIRE(context.GetCurrentTemporalLayer() == 1);

		REQUIRE(processFrame(
		  context, dependencyDescriptorContext, UpperLayerTemplate, true, 234, /*keyFrame*/ false));
	}

	SECTION("a frame being forwarded is not cut in half when the target temporal layer drops")
	{
		RTC::RTP::Codecs::DependencyDescriptor::Context dependencyDescriptorContext;

		parseStructure(dependencyDescriptorContext);

		const RTC::RTP::Codecs::EncodingContext::Params params{ .spatialLayers              = 1,
		                                                        .temporalLayers             = 2,
		                                                        .preferDependencyDescriptor = false };

		RTC::RTP::Codecs::H264::EncodingContext context(params);

		context.SetCurrentSpatialLayer(0);
		context.SetCurrentTemporalLayer(1);
		context.SetTargetSpatialLayer(0);
		context.SetTargetTemporalLayer(1);

		// First packet of a frame of the upper temporal layer, which does not end
		// it.
		REQUIRE(processFrame(
		  context, dependencyDescriptorContext, UpperLayerTemplate, false, 233, /*keyFrame*/ false));

		// The bitrate allocation lowers the target in the middle of that frame.
		context.SetTargetTemporalLayer(0);

		// The rest of the frame must follow the packet already forwarded, since
		// the endpoint cannot decode half a frame and the rewritten sequence
		// numbers leave no gap telling it that something is missing.
		REQUIRE(processFrame(
		  context, dependencyDescriptorContext, UpperLayerTemplate, false, 233, /*keyFrame*/ false));
		REQUIRE(processFrame(
		  context, dependencyDescriptorContext, UpperLayerTemplate, true, 233, /*keyFrame*/ false));
		REQUIRE(context.GetCurrentTemporalLayer() == 1);

		// The layer only drops at the end of a frame of the target one.
		REQUIRE(processFrame(
		  context, dependencyDescriptorContext, LowerLayerTemplate, true, 234, /*keyFrame*/ false));
		REQUIRE(context.GetCurrentTemporalLayer() == 0);

		// And the upper layer is not forwarded any more.
		REQUIRE(!processFrame(
		  context, dependencyDescriptorContext, UpperLayerTemplate, true, 235, /*keyFrame*/ false));
	}

	SECTION("a reordered packet is judged by the temporal layer its own frame was given")
	{
		RTC::RTP::Codecs::DependencyDescriptor::Context dependencyDescriptorContext;

		parseStructure(dependencyDescriptorContext);

		const RTC::RTP::Codecs::EncodingContext::Params params{ .spatialLayers              = 1,
		                                                        .temporalLayers             = 2,
		                                                        .preferDependencyDescriptor = false };

		RTC::RTP::Codecs::H264::EncodingContext context(params);

		context.SetCurrentSpatialLayer(0);
		context.SetCurrentTemporalLayer(0);
		context.SetTargetSpatialLayer(0);
		context.SetTargetTemporalLayer(1);

		// Switched up into the upper temporal layer at a frame that allows it.
		REQUIRE(processFrame(
		  context, dependencyDescriptorContext, LowerLayerTemplate, true, 233, /*keyFrame*/ false));
		REQUIRE(context.GetCurrentTemporalLayer() == 1);

		REQUIRE(processFrame(
		  context, dependencyDescriptorContext, UpperLayerTemplate, true, 234, /*keyFrame*/ false));

		// And back down at the end of a frame of the lower one.
		context.SetTargetTemporalLayer(0);

		REQUIRE(processFrame(
		  context, dependencyDescriptorContext, LowerLayerTemplate, true, 235, /*keyFrame*/ false));
		REQUIRE(context.GetCurrentTemporalLayer() == 0);

		// A packet of a frame from before the change, which a retransmission or
		// the network may bring late, belongs to a frame that was being forwarded,
		// so it is forwarded too and moves nothing.
		REQUIRE(processFrame(
		  context, dependencyDescriptorContext, UpperLayerTemplate, true, 234, /*keyFrame*/ false));
		REQUIRE(context.GetCurrentTemporalLayer() == 0);
	}

	// Without a Dependency Descriptor the frames and the temporal layers of an
	// H264 stream are unknown, so there is nothing to filter and every packet
	// goes out.
	SECTION("a packet with no Dependency Descriptor is forwarded")
	{
		// NOTE: Not a key frame, which would be entered on its own.
		const auto packet = createPacket(nullptr, 0, 0, /*keyFrame*/ false);

		RTC::RTP::Codecs::DependencyDescriptor::Context dependencyDescriptorContext;

		REQUIRE(RTC::RTP::Codecs::H264::ProcessRtpPacket(packet.get(), dependencyDescriptorContext));

		const RTC::RTP::Codecs::EncodingContext::Params params{ .spatialLayers              = 1,
		                                                        .temporalLayers             = 2,
		                                                        .preferDependencyDescriptor = false };

		RTC::RTP::Codecs::H264::EncodingContext context(params);

		context.SetTargetSpatialLayer(0);
		context.SetTargetTemporalLayer(0);

		// The layers the Consumer is being given are not set yet, as before its
		// first packet.
		REQUIRE(context.GetCurrentTemporalLayer() == -1);

		bool marker{ false };

		REQUIRE(packet->ProcessPayload(std::addressof(context), marker));
		REQUIRE(context.GetCurrentSpatialLayer() == 0);
		REQUIRE(context.GetCurrentTemporalLayer() == 0);
	}

	SECTION("the H264 payload descriptor is used when there is no Dependency Descriptor")
	{
		const auto packet = createPacket(nullptr, 0, 0, /*keyFrame*/ true);

		RTC::RTP::Codecs::DependencyDescriptor::Context dependencyDescriptorContext;

		REQUIRE(RTC::RTP::Codecs::H264::ProcessRtpPacket(packet.get(), dependencyDescriptorContext));

		// No Dependency Descriptor to rewrite, and the key frame is told by the
		// NAL unit of the payload.
		REQUIRE(packet->GetDependencyDescriptorMaxLength() == 0);
		REQUIRE(packet->IsKeyFrame());
	}
}
