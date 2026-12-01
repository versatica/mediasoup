#include "common.hpp"
#include "RTC/Consts.hpp"
#include "RTC/RTP/Codecs/AV1.hpp"
#include "RTC/RTP/Codecs/DependencyDescriptor.hpp"
#include "RTC/RTP/Codecs/H264.hpp"
#include "RTC/RTP/Codecs/PictureIdUnwrapper.hpp"
#include "RTC/RTP/Codecs/VP8.hpp"
#include "RTC/RTP/Codecs/VP9.hpp"
#include "RTC/RTP/Packet.hpp"
#include "RTC/RTP/rtpDictionaries.hpp"
#include "Utils.hpp"
#include "test/include/RTC/RTP/rtpCommon.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstring> // std::memcmp(), std::memcpy(), std::memset()
#include <vector>

SCENARIO("Dependency Descriptor", "[rtp][codecs][dependency-descriptor]")
{
	constexpr uint8_t DependencyDescriptorId{ static_cast<uint8_t>(
		RTC::RTP::RtpHeaderExtensionUri::Type::DEPENDENCY_DESCRIPTOR) };

	// Creates a packet carrying the given descriptor in a Dependency Descriptor
	// RTP header extension `reservedLen` bytes long, which is the room the
	// Producer makes in it for the Consumers to rewrite the descriptor.
	const auto createPacket =
	  [](const uint8_t* data, uint8_t len, uint8_t reservedLen) -> std::unique_ptr<RTC::RTP::Packet>
	{
		std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Factory(
			rtpCommon::FactoryBuffer, sizeof(rtpCommon::FactoryBuffer)) };

		REQUIRE(packet);

		uint8_t value[RTC::Consts::TwoByteRtpExtensionMaxLength]{};

		std::memcpy(value, data, len);

		const std::vector<RTC::RTP::Packet::Extension> extensions{
			{ RTC::RTP::RtpHeaderExtensionUri::Type::DEPENDENCY_DESCRIPTOR,
			 DependencyDescriptorId, reservedLen,
			 value }
		};

		REQUIRE(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::Auto, extensions) == true);

		// As the Producer does, tell the length the descriptor really has and
		// leave the room made for it as padding behind it.
		REQUIRE(packet->UpdateDependencyDescriptor(data, len));

		return packet;
	};

	// The Dependency Descriptor the packet currently carries.
	const auto getDependencyDescriptor = [](const RTC::RTP::Packet* packet) -> std::vector<uint8_t>
	{
		uint8_t len;

		const uint8_t* const value = packet->GetExtensionValue(DependencyDescriptorId, len);

		REQUIRE(value);

		return { value, value + len };
	};

	SECTION("parse")
	{
		// Taken from https://issues.webrtc.org/issues/42225660.
		//
		// {
		//     "startOfFrame" : true,
		//     "endOfFrame" : false,
		//     "frameDependencyTemplateId" : 0,
		//     "frameNumber" : 303,
		//     "templateStructure": {
		//         "templateIdOffset" : 0,
		//         "templateInfo" : {
		//           "0" : {
		//             "spatialId" : 0,
		//             "temporalId" : 0,
		//             "dti" : [ "SWITCH", "SWITCH", "SWITCH" ],
		//             "fdiff" : [],
		//               "chains" : [0]
		//           },
		//           "1" : {
		//             "spatialId" : 0,
		//             "temporalId" : 0,
		//             "dti" : [ "SWITCH", "SWITCH", "SWITCH" ],
		//             "fdiff" : [4],
		//             "chains" : [4]
		//           },
		//           "2" : {
		//             "spatialId" : 0,
		//             "temporalId" : 1,
		//             "dti" : [ "NOT_PRESENT", "DISCARDABLE", "SWITCH" ],
		//             "fdiff" : [2],
		//             "chains" : [2]
		//           },
		//           "3" : {
		//             "spatialId" : 0,
		//             "temporalId" : 2,
		//             "dti" : [ "NOT_PRESENT", "NOT_PRESENT", "DISCARDABLE" ],
		//             "fdiff" : [1],
		//               "chains" : [1]
		//           },
		//           "4" : {
		//             "spatialId" : 0,
		//             "temporalId" : 2,
		//             "dti" : [ "NOT_PRESENT", "NOT_PRESENT", "DISCARDABLE" ],
		//             "fdiff" : [1],
		//             "chains" : [3]
		//           }
		//         },
		//         "decodeTargetInfo" : {
		//           "0" : { "protectedBy" : 0, "spatialId" : 0, "temporalId" : 0 },
		//           "1" : { "protectedBy" : 0, "spatialId" : 0, "temporalId" : 1 },
		//           "2" : { "protectedBy" : 0, "spatialId" : 0, "temporalId" : 2 }
		//         },
		//         "maxSpatialId" : 0,
		//         "maxTemporalId" : 2
		//         }
		// }

		// clang-format off
		const uint8_t data[] =
		{
			0x80, 0x01, 0x2F, 0x80, 0x02, 0x14, 0xEA, 0xA8,
			0x60, 0x41, 0x4D, 0x14, 0x10, 0x20, 0x84, 0x26
		};
		// clang-format on

		RTC::RTP::Codecs::DependencyDescriptor::Context dependencyDescriptorContext;

		const auto dependencyDescriptor = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(data, sizeof(data), dependencyDescriptorContext));

		REQUIRE(dependencyDescriptor);
		REQUIRE(dependencyDescriptor->startOfFrame == true);
		REQUIRE(dependencyDescriptor->endOfFrame == false);
		REQUIRE(dependencyDescriptor->frameDependencyTemplateId == 0);
		REQUIRE(dependencyDescriptor->frameNumber == 303);

		const auto& templateStructure = dependencyDescriptor->templateDependencyStructure;

		std::vector<RTC::RTP::Codecs::DependencyDescriptor::DecodeTargetIndication> dtis;
		std::vector<uint8_t> fdiffs;
		std::vector<uint8_t> fdiffChains;

		REQUIRE(templateStructure->templateLayers.size() == 5);

		// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(templateStructure->templateLayers[0].spatialLayer == 0);
		REQUIRE(templateStructure->templateLayers[0].temporalLayer == 0);
		// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

		dtis = { RTC::RTP::Codecs::DependencyDescriptor::DecodeTargetIndication::SWITCH,
		         RTC::RTP::Codecs::DependencyDescriptor::DecodeTargetIndication::SWITCH,
		         RTC::RTP::Codecs::DependencyDescriptor::DecodeTargetIndication::SWITCH };

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(templateStructure->templateLayers[0].decodeTargetIndications == dtis);

		fdiffs = {};

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(templateStructure->templateLayers[0].frameDiffs == fdiffs);

		fdiffChains = { 0 };

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(templateStructure->templateLayers[0].frameDiffChains == fdiffChains);

		// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(templateStructure->templateLayers[1].spatialLayer == 0);
		REQUIRE(templateStructure->templateLayers[1].temporalLayer == 0);
		// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

		dtis = { RTC::RTP::Codecs::DependencyDescriptor::DecodeTargetIndication::SWITCH,
		         RTC::RTP::Codecs::DependencyDescriptor::DecodeTargetIndication::SWITCH,
		         RTC::RTP::Codecs::DependencyDescriptor::DecodeTargetIndication::SWITCH };

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(templateStructure->templateLayers[1].decodeTargetIndications == dtis);

		fdiffs = { 4 };

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(templateStructure->templateLayers[1].frameDiffs == fdiffs);

		fdiffChains = { 4 };

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(templateStructure->templateLayers[1].frameDiffChains == fdiffChains);

		// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(templateStructure->templateLayers[2].spatialLayer == 0);
		REQUIRE(templateStructure->templateLayers[2].temporalLayer == 1);
		// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

		dtis = { RTC::RTP::Codecs::DependencyDescriptor::DecodeTargetIndication::NOT_PRESENT,
		         RTC::RTP::Codecs::DependencyDescriptor::DecodeTargetIndication::DISCARDABLE,
		         RTC::RTP::Codecs::DependencyDescriptor::DecodeTargetIndication::SWITCH };

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(templateStructure->templateLayers[2].decodeTargetIndications == dtis);

		fdiffs = { 2 };

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(templateStructure->templateLayers[2].frameDiffs == fdiffs);

		fdiffChains = { 2 };

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(templateStructure->templateLayers[2].frameDiffChains == fdiffChains);

		// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(templateStructure->templateLayers[3].spatialLayer == 0);
		REQUIRE(templateStructure->templateLayers[3].temporalLayer == 2);
		// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

		dtis = { RTC::RTP::Codecs::DependencyDescriptor::DecodeTargetIndication::NOT_PRESENT,
		         RTC::RTP::Codecs::DependencyDescriptor::DecodeTargetIndication::NOT_PRESENT,
		         RTC::RTP::Codecs::DependencyDescriptor::DecodeTargetIndication::DISCARDABLE };

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(templateStructure->templateLayers[3].decodeTargetIndications == dtis);

		fdiffs = { 1 };

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(templateStructure->templateLayers[3].frameDiffs == fdiffs);

		fdiffChains = { 1 };

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(templateStructure->templateLayers[3].frameDiffChains == fdiffChains);

		// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(templateStructure->templateLayers[4].spatialLayer == 0);
		REQUIRE(templateStructure->templateLayers[4].temporalLayer == 2);
		// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

		dtis = { RTC::RTP::Codecs::DependencyDescriptor::DecodeTargetIndication::NOT_PRESENT,
		         RTC::RTP::Codecs::DependencyDescriptor::DecodeTargetIndication::NOT_PRESENT,
		         RTC::RTP::Codecs::DependencyDescriptor::DecodeTargetIndication::DISCARDABLE };

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(templateStructure->templateLayers[4].decodeTargetIndications == dtis);

		fdiffs = { 1 };

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(templateStructure->templateLayers[4].frameDiffs == fdiffs);

		fdiffChains = { 3 };

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(templateStructure->templateLayers[4].frameDiffChains == fdiffChains);
	}

	// The decode target count is `dt_cnt_minus_one` plus one, so a descriptor
	// may declare up to 32 of them and the bitmask of every one being active is
	// built by shifting that many bits.
	SECTION("a structure declaring the highest decode target counts is parsed")
	{
		// Key frame carrying a template dependency structure with a single
		// template, whose decode target indications are all "switch", no frame
		// diffs and no chains.
		//
		// NOTE: The decode target count goes in the five bits right after the
		// first three bytes and the five extended descriptor field flags, that
		// is, in the low five bits of the fifth byte.

		// 31 decode targets, where the bitmask is the highest value an int holds.
		// clang-format off
		const uint8_t data31[] =
		{
			0xC0, 0x00, 0x00, 0x80,
			0x1E, 0xEA, 0xAA, 0xAA,
			0xAA, 0xAA, 0xAA, 0xAA,
			0xAA, 0x00
		};

		// 32 decode targets, where the bitmask takes every bit of it.
		const uint8_t data32[] =
		{
			0xC0, 0x00, 0x00, 0x80,
			0x1F, 0xEA, 0xAA, 0xAA,
			0xAA, 0xAA, 0xAA, 0xAA,
			0xAA, 0x80, 0x00
		};
		// clang-format on

		RTC::RTP::Codecs::DependencyDescriptor::Context context31;

		const auto descriptor31 = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(data31, sizeof(data31), context31));

		REQUIRE(descriptor31);
		REQUIRE(descriptor31->templateDependencyStructure->decodeTargetCount == 31);
		REQUIRE(descriptor31->activeDecodeTargetsBitmask == 0x7FFFFFFF);

		RTC::RTP::Codecs::DependencyDescriptor::Context context32;

		const auto descriptor32 = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(data32, sizeof(data32), context32));

		REQUIRE(descriptor32);
		REQUIRE(descriptor32->templateDependencyStructure->decodeTargetCount == 32);
		REQUIRE(descriptor32->activeDecodeTargetsBitmask == 0xFFFFFFFF);
	}

	// The templates of a structure are told one after another by a 2 bits
	// `next_layer_idc`, which says whether the next one is in the same layer, in
	// the next temporal one, in the next spatial one or that there is none. A
	// structure past the number of templates a template id can address, or past
	// the layer ids a frame can be given, is rejected rather than taken into use
	// for the frames that follow.
	SECTION("a structure past the template and layer limits is rejected")
	{
		// Builds a key frame descriptor whose template dependency structure
		// declares the templates told by the given `next_layer_idc` values, one
		// template per value. It has a single decode target, no frame diffs, no
		// chains and no render resolutions, so that nothing but the templates
		// takes room.
		const auto createStructure = [](const std::vector<uint8_t>& nextLayerIdcs) -> std::vector<uint8_t>
		{
			uint8_t buffer[RTC::Consts::TwoByteRtpExtensionMaxLength]{};

			Utils::BitWriter writer(buffer, sizeof(buffer));

			// Mandatory fields: start of frame, end of frame, template id and frame
			// number.
			writer.PutBits(1, 1);
			writer.PutBits(1, 1);
			writer.PutBits(6, 0);
			writer.PutBits(16, 0);

			// Extended descriptor field flags, with just the structure present.
			writer.PutBits(5, 0b10000);

			// Template id offset and decode target count minus one.
			writer.PutBits(6, 0);
			writer.PutBits(5, 0);

			for (const auto nextLayerIdc : nextLayerIdcs)
			{
				writer.PutBits(2, nextLayerIdc);
			}

			// Decode target indications, one per template, all of them "switch".
			for (size_t idx{ 0 }; idx < nextLayerIdcs.size(); ++idx)
			{
				writer.PutBits(2, 2);
			}

			// No frame diffs follow any template.
			for (size_t idx{ 0 }; idx < nextLayerIdcs.size(); ++idx)
			{
				writer.PutBits(1, 0);
			}

			// No chains, which takes a single bit with a single decode target, and
			// no render resolutions.
			writer.PutBits(1, 0);
			writer.PutBits(1, 0);

			const size_t len = (writer.GetOffset() + 7) / 8;

			return { buffer, buffer + len };
		};

		// The `next_layer_idc` values of `count` templates, the last of which tells
		// that there is no other one.
		const auto nextLayerIdcs = [](size_t count, uint8_t nextLayerIdc) -> std::vector<uint8_t>
		{
			REQUIRE(count > 0);

			std::vector<uint8_t> values(count, nextLayerIdc);

			values.back() = 3;

			return values;
		};

		const auto parse = [](const std::vector<uint8_t>& data) -> bool
		{
			RTC::RTP::Codecs::DependencyDescriptor::Context context;

			const auto descriptor = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
			  RTC::RTP::Codecs::DependencyDescriptor::Parse(data.data(), data.size(), context));

			return descriptor != nullptr;
		};

		// Every template in the same layer, so that only their number is at play.
		REQUIRE(parse(
		  createStructure(nextLayerIdcs(RTC::RTP::Codecs::DependencyDescriptor::MaxTemplates, 0))));
		REQUIRE(!parse(
		  createStructure(nextLayerIdcs(RTC::RTP::Codecs::DependencyDescriptor::MaxTemplates + 1, 0))));

		// A template per temporal layer, so that the last one has the highest id.
		REQUIRE(parse(
		  createStructure(nextLayerIdcs(RTC::RTP::Codecs::DependencyDescriptor::MaxTemporalIds, 1))));
		REQUIRE(!parse(createStructure(
		  nextLayerIdcs(RTC::RTP::Codecs::DependencyDescriptor::MaxTemporalIds + 1, 1))));

		// And the same per spatial layer.
		REQUIRE(parse(
		  createStructure(nextLayerIdcs(RTC::RTP::Codecs::DependencyDescriptor::MaxSpatialIds, 2))));
		REQUIRE(!parse(
		  createStructure(nextLayerIdcs(RTC::RTP::Codecs::DependencyDescriptor::MaxSpatialIds + 1, 2))));
	}

	SECTION("serialize")
	{
		// <DependencyDescriptor>
		// 	startOfFrame: true
		// 	endOfFrame: false
		// 	frameDependencyTemplateId: 0
		// 	frameNumber: 232
		// 	templateId: 0
		// 	temporalLayer: 0
		// 	spatialLayer: 0
		// 	<TemplateDependencyStructure>
		// 		spatialLayers: 0
		// 		temporalLayers: 1
		// 		templateIdOffset: 0
		// 		decodeTargetCount: 2
		// 		<TemplateLayers>
		// 		  <FrameDependencyTemplate>
		// 		    spatialLayerId: 0
		// 		    temporalLayerId: 0
		// 		    <DecodeTargetIndications> SS </DecodeTargetIndications>
		// 		    <FrameDiffs>  </FrameDiffs>
		// 		    <FrameDiffChains> 0 </FrameDiffChains>
		// 		  <FrameDependencyTemplate>
		// 		  <FrameDependencyTemplate>
		// 		    spatialLayerId: 0
		// 		    temporalLayerId: 0
		// 		    <DecodeTargetIndications> SS </DecodeTargetIndications>
		// 		    <FrameDiffs> 2 </FrameDiffs>
		// 		    <FrameDiffChains> 2 </FrameDiffChains>
		// 		  <FrameDependencyTemplate>
		// 		  <FrameDependencyTemplate>
		// 		    spatialLayerId: 0
		// 		    temporalLayerId: 1
		// 		    <DecodeTargetIndications> -D </DecodeTargetIndications>
		// 		    <FrameDiffs> 1 </FrameDiffs>
		// 		    <FrameDiffChains> 1 </FrameDiffChains>
		// 		  <FrameDependencyTemplate>
		// 		</TemplateLayers>
		// 		</TemplateDependencyStructure>
		// </DependencyDescriptor>
		//
		// clang-format off
		const uint8_t data1[] =
		{
			0x80, 0x00, 0xE8, 0x80,
			0x01, 0x1E, 0xA8, 0x51,
			0x41, 0x01, 0x0C, 0x13,
			0xFC, 0x0B, 0x3C
		};
		// clang-format on

		RTC::RTP::Codecs::DependencyDescriptor::Context dependencyDescriptorContext;

		auto dependencyDescriptor = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(
		    data1, sizeof(data1), dependencyDescriptorContext));

		REQUIRE(dependencyDescriptor);
		REQUIRE(dependencyDescriptor->frameNumber == 232);

		// clang-format off
		//  000000 4D 00 D8
		const uint8_t data2[] =
		{
			0x00, 0x00, 0xE8
		};
		// clang-format on

		dependencyDescriptor = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(
		    data2, sizeof(data2), dependencyDescriptorContext));

		REQUIRE(dependencyDescriptor);
		REQUIRE(dependencyDescriptor->frameNumber == 232);

		// Only decode targets 0 and 1 are kept, which is all of them here.
		const auto bitmask = dependencyDescriptor->GetDecodeTargetsBitmask(0, 1);

		// activeDecodeTargetsBitmask == 00000011
		REQUIRE(bitmask == 3);

		uint8_t buffer[RTC::Consts::TwoByteRtpExtensionMaxLength];

		const auto len = dependencyDescriptor->Write(
		  RTC::RTP::Codecs::DependencyDescriptor::RewriteParams{ .activeDecodeTargetsBitmask = bitmask },
		  buffer);

		REQUIRE(len > 0);

		// The descriptor as received must not have been touched.
		REQUIRE(dependencyDescriptor->frameNumber == 232);

		dependencyDescriptor = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(buffer, len, dependencyDescriptorContext));

		REQUIRE(dependencyDescriptor);
		REQUIRE(dependencyDescriptor->frameNumber == 232);
		REQUIRE(dependencyDescriptor->activeDecodeTargetsBitmask == 3);
	}

	// A single packet is shared by every Consumer of a Producer, so each of them
	// rewrites the descriptor, sends the packet and restores it for the next one.
	//
	// The RTP header extension holding it is sized once by the Producer, so
	// restoring it must leave the room the next Consumer needs.
	SECTION("restoring a rewritten descriptor leaves room for the next Consumer")
	{
		// Key frame carrying the template dependency structure of an L1T2 stream.
		// clang-format off
		const uint8_t keyFrameData[] =
		{
			0x80, 0x00, 0xE8, 0x80,
			0x01, 0x1E, 0xA8, 0x51,
			0x41, 0x01, 0x0C, 0x13,
			0xFC, 0x0B, 0x3C
		};

		// Mandatory fields only, so nothing tells about the active decode targets.
		const uint8_t deltaFrameData[] =
		{
			0x00, 0x00, 0xE8
		};
		// clang-format on

		RTC::RTP::Codecs::DependencyDescriptor::Context dependencyDescriptorContext;

		// NOTE: The key frame must be parsed first since it's what carries the
		// template dependency structure the delta frame below needs.
		const auto keyFrame = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(
		    keyFrameData, sizeof(keyFrameData), dependencyDescriptorContext));

		REQUIRE(keyFrame);

		const auto deltaFrame = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(
		    deltaFrameData, sizeof(deltaFrameData), dependencyDescriptorContext));

		REQUIRE(deltaFrame);

		// The descriptor grows once the active decode targets bitmask is written
		// into it, which is the room the Producer makes in the extension.
		const auto reservedLength = deltaFrame->GetMaxLength();

		REQUIRE(reservedLength > sizeof(deltaFrameData));

		const auto packet = createPacket(deltaFrameData, sizeof(deltaFrameData), reservedLength);

		// The packet tells the length the descriptor really has.
		REQUIRE(getDependencyDescriptor(packet.get()).size() == sizeof(deltaFrameData));

		// First Consumer, which just wants decode target 0, grows into the room.
		REQUIRE(deltaFrame->Rewrite(
		  RTC::RTP::Codecs::DependencyDescriptor::RewriteParams{
		    .activeDecodeTargetsBitmask = deltaFrame->GetDecodeTargetsBitmask(0, 0) },
		  packet.get()));
		REQUIRE(getDependencyDescriptor(packet.get()).size() == reservedLength);

		// Once it's sent the packet is restored for the next Consumer.
		deltaFrame->Restore(packet.get());

		const auto restored = getDependencyDescriptor(packet.get());

		// The descriptor is the received one again, at the length it really has.
		REQUIRE(restored.size() == sizeof(deltaFrameData));
		REQUIRE(std::memcmp(restored.data(), deltaFrameData, sizeof(deltaFrameData)) == 0);

		// And the next Consumer still grows into the room left behind it.
		REQUIRE(deltaFrame->Rewrite(
		  RTC::RTP::Codecs::DependencyDescriptor::RewriteParams{
		    .activeDecodeTargetsBitmask = deltaFrame->GetDecodeTargetsBitmask(0, 1) },
		  packet.get()));
		REQUIRE(getDependencyDescriptor(packet.get()).size() == reservedLength);

		const auto value = getDependencyDescriptor(packet.get());

		// And it's told so rather than being given the descriptor of the first one.
		const auto rewritten = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(
		    value.data(), value.size(), dependencyDescriptorContext));

		REQUIRE(rewritten);
		REQUIRE(rewritten->activeDecodeTargetsBitmask == 0b11);
	}

	// The rewritten descriptor is longer than the received one, so it only fits
	// if room was made for it in the RTP header extension.
	SECTION("a descriptor with no room for the bitmask is forwarded as received")
	{
		// clang-format off
		const uint8_t keyFrameData[] =
		{
			0x80, 0x00, 0xE8, 0x80,
			0x01, 0x1E, 0xA8, 0x51,
			0x41, 0x01, 0x0C, 0x13,
			0xFC, 0x0B, 0x3C
		};

		const uint8_t deltaFrameData[] =
		{
			0x00, 0x00, 0xE8
		};
		// clang-format on

		RTC::RTP::Codecs::DependencyDescriptor::Context dependencyDescriptorContext;

		const auto keyFrame = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(
		    keyFrameData, sizeof(keyFrameData), dependencyDescriptorContext));

		REQUIRE(keyFrame);

		const auto deltaFrame = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(
		    deltaFrameData, sizeof(deltaFrameData), dependencyDescriptorContext));

		REQUIRE(deltaFrame);

		REQUIRE(deltaFrame->GetMaxLength() > sizeof(deltaFrameData));

		// No room was made, so the extension is just as long as it came.
		const auto packet = createPacket(deltaFrameData, sizeof(deltaFrameData), sizeof(deltaFrameData));

		// So the rewritten descriptor doesn't fit and the received one is kept.
		REQUIRE(!deltaFrame->Rewrite(
		  RTC::RTP::Codecs::DependencyDescriptor::RewriteParams{
		    .activeDecodeTargetsBitmask = deltaFrame->GetDecodeTargetsBitmask(0, 0) },
		  packet.get()));
		REQUIRE(getDependencyDescriptor(packet.get()).size() == sizeof(deltaFrameData));

		// And since nothing was written there is nothing to undo either.
		deltaFrame->Restore(packet.get());

		const auto value = getDependencyDescriptor(packet.get());

		REQUIRE(value.size() == sizeof(deltaFrameData));
		REQUIRE(std::memcmp(value.data(), deltaFrameData, sizeof(deltaFrameData)) == 0);
	}

	// When the rewrite does not fit, one of the two has to go, and they are not
	// equally bad to lose: a frame number that goes back stalls the endpoint
	// until the next key frame, while a bitmask that is not written just leaves
	// it expecting the decode targets being filtered out and taking their
	// absence for loss.
	SECTION("the active decode targets are dropped rather than the whole rewrite")
	{
		// Key frame carrying the template dependency structure of an L1T2 stream,
		// and a delta frame numbered 232.
		// clang-format off
		const uint8_t keyFrameData[] =
		{
			0x80, 0x00, 0xE8, 0x80,
			0x01, 0x1E, 0xA8, 0x51,
			0x41, 0x01, 0x0C, 0x13,
			0xFC, 0x0B, 0x3C
		};

		const uint8_t deltaFrameData[] =
		{
			0x00, 0x00, 0xE8
		};
		// clang-format on

		RTC::RTP::Codecs::DependencyDescriptor::Context dependencyDescriptorContext;

		const auto keyFrame = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(
		    keyFrameData, sizeof(keyFrameData), dependencyDescriptorContext));

		REQUIRE(keyFrame);

		const auto deltaFrame = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(
		    deltaFrameData, sizeof(deltaFrameData), dependencyDescriptorContext));

		REQUIRE(deltaFrame);

		// No room was made, so only a descriptor as long as the one received fits.
		const auto packet = createPacket(deltaFrameData, sizeof(deltaFrameData), sizeof(deltaFrameData));

		REQUIRE(deltaFrame->GetMaxLength() > sizeof(deltaFrameData));

		// The bitmask does not fit, but moving the frames of this Consumer along
		// does, since the frame number is rewritten in place.
		REQUIRE(deltaFrame->Rewrite(
		  RTC::RTP::Codecs::DependencyDescriptor::RewriteParams{
		    .frameNumber                = 232 + 100,
		    .activeDecodeTargetsBitmask = deltaFrame->GetDecodeTargetsBitmask(0, 0) },
		  packet.get()));

		// So the descriptor is just as long as it came.
		REQUIRE(getDependencyDescriptor(packet.get()).size() == sizeof(deltaFrameData));

		const auto value = getDependencyDescriptor(packet.get());

		const auto forwarded = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(
		    value.data(), value.size(), dependencyDescriptorContext));

		REQUIRE(forwarded);

		// Carrying the frame number this Consumer is being given, and no word
		// about the active decode targets.
		REQUIRE(forwarded->frameNumber == 232 + 100);
		REQUIRE(!forwarded->activeDecodeTargetsBitmask.has_value());

		// And it is still undone for the next Consumer.
		deltaFrame->Restore(packet.get());

		const auto restored = getDependencyDescriptor(packet.get());

		REQUIRE(restored.size() == sizeof(deltaFrameData));
		REQUIRE(std::memcmp(restored.data(), deltaFrameData, sizeof(deltaFrameData)) == 0);
	}

	// Descriptors are rewritten long after being parsed, for instance when
	// retransmitted, and how they are written depends on the template dependency
	// structure they were parsed with.
	SECTION("a new template dependency structure leaves the previous one alone")
	{
		// Key frame carrying the template dependency structure of an L1T2 stream.
		// clang-format off
		const uint8_t keyFrameData[] =
		{
			0x80, 0x00, 0xE8, 0x80,
			0x01, 0x1E, 0xA8, 0x51,
			0x41, 0x01, 0x0C, 0x13,
			0xFC, 0x0B, 0x3C
		};
		// clang-format on

		RTC::RTP::Codecs::DependencyDescriptor::Context dependencyDescriptorContext;

		const auto first = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(
		    keyFrameData, sizeof(keyFrameData), dependencyDescriptorContext));

		REQUIRE(first);

		const auto* const firstStructure = first->templateDependencyStructure.get();

		REQUIRE(firstStructure == dependencyDescriptorContext.templateDependencyStructure.get());

		// A second key frame comes with its own structure.
		const auto second = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(
		    keyFrameData, sizeof(keyFrameData), dependencyDescriptorContext));

		REQUIRE(second);

		// Which is a brand new one, told apart from the previous one.
		REQUIRE(second->templateDependencyStructure.get() != firstStructure);
		REQUIRE(
		  dependencyDescriptorContext.templateDependencyStructure.get() ==
		  second->templateDependencyStructure.get());

		// And the first descriptor keeps the one it was parsed with alive.
		REQUIRE(first->templateDependencyStructure.get() == firstStructure);
		REQUIRE(first->templateDependencyStructure->decodeTargetCount == 2);
	}

	// A delta frame does not carry the template dependency structure, it is given
	// the one of the stream, so it is the case where the structure may be
	// replaced under a descriptor still in use. That happens whenever a key frame
	// arrives while earlier packets are still in a retransmission buffer, and
	// rewriting one of those reads the structure it was parsed with.
	SECTION("a delta frame keeps alive the structure it was given")
	{
		// Key frame carrying the template dependency structure of an L1T2 stream.
		// clang-format off
		const uint8_t keyFrameData[] =
		{
			0x80, 0x00, 0xE8, 0x80,
			0x01, 0x1E, 0xA8, 0x51,
			0x41, 0x01, 0x0C, 0x13,
			0xFC, 0x0B, 0x3C
		};

		// Mandatory fields only, so it depends on the structure above.
		const uint8_t deltaFrameData[] =
		{
			0x00, 0x00, 0xE8
		};
		// clang-format on

		RTC::RTP::Codecs::DependencyDescriptor::Context dependencyDescriptorContext;

		auto keyFrame = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(
		    keyFrameData, sizeof(keyFrameData), dependencyDescriptorContext));

		REQUIRE(keyFrame);

		// Watches the structure the key frame installed, without holding it.
		//
		// NOTE: Taken before the delta frame is parsed, since `Parse()` hands the
		// structure of every descriptor back to the stream, so afterwards this
		// would watch whatever the delta frame holds rather than what it was given.
		const std::weak_ptr<RTC::RTP::Codecs::DependencyDescriptor::TemplateDependencyStructure> watched{
			dependencyDescriptorContext.templateDependencyStructure
		};

		const auto* const installed = dependencyDescriptorContext.templateDependencyStructure.get();

		auto deltaFrame = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(
		    deltaFrameData, sizeof(deltaFrameData), dependencyDescriptorContext));

		REQUIRE(deltaFrame);

		// It is given the very structure of the stream rather than a copy of it.
		REQUIRE(deltaFrame->templateDependencyStructure.get() == installed);

		// The stream moves on to the structure of a new key frame, and the one in
		// use is dropped by everything but the descriptors parsed with it.
		keyFrame.reset();

		const auto newKeyFrame = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(
		    keyFrameData, sizeof(keyFrameData), dependencyDescriptorContext));

		REQUIRE(newKeyFrame);
		REQUIRE(dependencyDescriptorContext.templateDependencyStructure.get() != installed);

		// The delta frame is the only one left holding it, and still reads it.
		REQUIRE(!watched.expired());
		REQUIRE(deltaFrame->templateDependencyStructure.get() == installed);
		REQUIRE(deltaFrame->GetDecodeTargetsBitmask(0, 1) == 0b11);

		// And it goes away with the last descriptor parsed with it, not before.
		deltaFrame.reset();

		REQUIRE(watched.expired());
	}

	// The custom frame dependency fields are not parsed into any member of the
	// descriptor, just delimited, so rewriting it must copy them over verbatim.
	SECTION("custom decode target indications, frame diffs and chains are preserved")
	{
		// Key frame carrying the template dependency structure of an L1T2 stream,
		// which has 2 decode targets and 1 chain.
		// clang-format off
		const uint8_t keyFrameData[] =
		{
			0x80, 0x00, 0xE8, 0x80,
			0x01, 0x1E, 0xA8, 0x51,
			0x41, 0x01, 0x0C, 0x13,
			0xFC, 0x0B, 0x3C
		};
		// clang-format on

		// Delta frame of that stream carrying every custom frame dependency field,
		// which no capture at hand has:
		//
		//   start_of_frame:                1
		//   end_of_frame:                  1
		//   frame_dependency_template_id:  0
		//   frame_number:                  232
		//   extended field flags:          structure:0 bitmask:1 dtis:1 fdiffs:1 chains:1
		//   active_decode_targets_bitmask: 0b11
		//   custom dtis:                   switch, required
		//   custom frame diffs:            a single 4 bit one, 5
		//   custom chains:                 0xA5
		//
		// Which takes 51 bits, so the last 5 are zero padding.
		//
		// clang-format off
		const uint8_t deltaFrameData[] =
		{
			0xC0, 0x00, 0xE8, 0x7F,
			0x6A, 0x94, 0xA0
		};
		// clang-format on

		RTC::RTP::Codecs::DependencyDescriptor::Context dependencyDescriptorContext;

		const auto keyFrame = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(
		    keyFrameData, sizeof(keyFrameData), dependencyDescriptorContext));

		REQUIRE(keyFrame);
		REQUIRE(dependencyDescriptorContext.templateDependencyStructure->decodeTargetCount == 2);
		REQUIRE(dependencyDescriptorContext.templateDependencyStructure->chainCount == 1);

		const auto deltaFrame = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(
		    deltaFrameData, sizeof(deltaFrameData), dependencyDescriptorContext));

		REQUIRE(deltaFrame);
		REQUIRE(deltaFrame->frameNumber == 232);
		REQUIRE(deltaFrame->activeDecodeTargetsBitmask == 0b11);

		// Nothing grows, since the bitmask is already in there.
		REQUIRE(deltaFrame->GetMaxLength() == sizeof(deltaFrameData));

		uint8_t buffer[RTC::Consts::TwoByteRtpExtensionMaxLength];

		// Writing the very bitmask it came with must give the very same descriptor.
		auto len = deltaFrame->Write(
		  RTC::RTP::Codecs::DependencyDescriptor::RewriteParams{ .activeDecodeTargetsBitmask = 0b11 },
		  buffer);

		REQUIRE(len == sizeof(deltaFrameData));
		REQUIRE(std::memcmp(buffer, deltaFrameData, len) == 0);

		// And dropping a decode target must only change the bitmask, which lives
		// in the two bits that tell both descriptors apart.
		// clang-format off
		const uint8_t rewrittenData[] =
		{
			0xC0, 0x00, 0xE8, 0x7B,
			0x6A, 0x94, 0xA0
		};
		// clang-format on

		len = deltaFrame->Write(
		  RTC::RTP::Codecs::DependencyDescriptor::RewriteParams{ .activeDecodeTargetsBitmask = 0b01 },
		  buffer);

		REQUIRE(len == sizeof(rewrittenData));
		REQUIRE(std::memcmp(buffer, rewrittenData, len) == 0);

		// The rewritten descriptor is still a valid one.
		const auto rewritten = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(buffer, len, dependencyDescriptorContext));

		REQUIRE(rewritten);
		REQUIRE(rewritten->frameNumber == 232);
		REQUIRE(rewritten->activeDecodeTargetsBitmask == 0b01);
	}

	SECTION("rewriting a key frame keeps the template dependency structure")
	{
		// Key frame carrying the template dependency structure of an L1T2 stream.
		// clang-format off
		const uint8_t keyFrameData[] =
		{
			0x80, 0x00, 0xE8, 0x80,
			0x01, 0x1E, 0xA8, 0x51,
			0x41, 0x01, 0x0C, 0x13,
			0xFC, 0x0B, 0x3C
		};
		// clang-format on

		RTC::RTP::Codecs::DependencyDescriptor::Context dependencyDescriptorContext;

		const auto keyFrame = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(
		    keyFrameData, sizeof(keyFrameData), dependencyDescriptorContext));

		REQUIRE(keyFrame);
		REQUIRE(keyFrame->isKeyFrame);

		const auto structure = keyFrame->templateDependencyStructure;

		uint8_t buffer[RTC::Consts::TwoByteRtpExtensionMaxLength];

		// Only decode target 0 is kept.
		const auto len = keyFrame->Write(
		  RTC::RTP::Codecs::DependencyDescriptor::RewriteParams{ .activeDecodeTargetsBitmask = 0b01 },
		  buffer);

		REQUIRE(len != 0);
		REQUIRE(len == keyFrame->GetMaxLength());

		// The rewritten key frame must carry the very same structure, so that the
		// endpoint goes on resolving the templates of the frames that follow.
		RTC::RTP::Codecs::DependencyDescriptor::Context rewrittenStructure;

		const auto rewritten = std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
		  RTC::RTP::Codecs::DependencyDescriptor::Parse(buffer, len, rewrittenStructure));

		REQUIRE(rewritten);
		REQUIRE(rewritten->isKeyFrame);
		REQUIRE(rewritten->frameNumber == keyFrame->frameNumber);
		REQUIRE(rewritten->frameDependencyTemplateId == keyFrame->frameDependencyTemplateId);
		REQUIRE(rewritten->activeDecodeTargetsBitmask == 0b01);
		REQUIRE(rewritten->decodeTargetProtectedBy == keyFrame->decodeTargetProtectedBy);

		REQUIRE(rewrittenStructure.templateDependencyStructure->spatialLayers == structure->spatialLayers);
		REQUIRE(
		  rewrittenStructure.templateDependencyStructure->temporalLayers == structure->temporalLayers);
		REQUIRE(
		  rewrittenStructure.templateDependencyStructure->templateIdOffset == structure->templateIdOffset);
		REQUIRE(
		  rewrittenStructure.templateDependencyStructure->decodeTargetCount ==
		  structure->decodeTargetCount);
		REQUIRE(rewrittenStructure.templateDependencyStructure->chainCount == structure->chainCount);
		REQUIRE(
		  rewrittenStructure.templateDependencyStructure->templateLayers.size() ==
		  structure->templateLayers.size());

		for (size_t idx{ 0 }; idx < structure->templateLayers.size(); ++idx)
		{
			// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
			const auto& templateLayer = structure->templateLayers[idx];
			const auto& rewrittenTemplateLayer =
			  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
			  rewrittenStructure.templateDependencyStructure->templateLayers[idx];

			REQUIRE(rewrittenTemplateLayer.spatialLayer == templateLayer.spatialLayer);
			REQUIRE(rewrittenTemplateLayer.temporalLayer == templateLayer.temporalLayer);
			REQUIRE(rewrittenTemplateLayer.decodeTargetIndications == templateLayer.decodeTargetIndications);
			REQUIRE(rewrittenTemplateLayer.frameDiffs == templateLayer.frameDiffs);
			REQUIRE(rewrittenTemplateLayer.frameDiffChains == templateLayer.frameDiffChains);
		}
	}

	// A retransmitted or reordered packet of an old key frame carries the
	// structure that key frame came with. Taking it would leave every following
	// packet of the stream parsed with outdated templates, that is, with wrong
	// layers and wrong decode target indications, until the next key frame.
	SECTION("a template dependency structure older than the one in use is ignored")
	{
		// Key frame of an L1T2 stream, frame number 232.
		// clang-format off
		const uint8_t oldKeyFrame[] =
		{
			0x80, 0x00, 0xE8, 0x80,
			0x01, 0x1E, 0xA8, 0x51,
			0x41, 0x01, 0x0C, 0x13,
			0xFC, 0x0B, 0x3C
		};

		// The same one, frame number 242.
		const uint8_t newKeyFrame[] =
		{
			0x80, 0x00, 0xF2, 0x80,
			0x01, 0x1E, 0xA8, 0x51,
			0x41, 0x01, 0x0C, 0x13,
			0xFC, 0x0B, 0x3C
		};
		// clang-format on

		RTC::RTP::Codecs::DependencyDescriptor::Context dependencyDescriptorContext;

		const auto parse = [&dependencyDescriptorContext](
		                     const uint8_t* data,
		                     size_t len) -> std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>
		{
			return std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
			  RTC::RTP::Codecs::DependencyDescriptor::Parse(data, len, dependencyDescriptorContext));
		};

		REQUIRE(parse(oldKeyFrame, sizeof(oldKeyFrame)));

		const auto* const oldStructure = dependencyDescriptorContext.templateDependencyStructure.get();

		// A newer key frame hands its own structure over.
		REQUIRE(parse(newKeyFrame, sizeof(newKeyFrame)));

		const auto* const newStructure = dependencyDescriptorContext.templateDependencyStructure.get();

		REQUIRE(newStructure != oldStructure);

		// And the old key frame coming late does not, even though it is parsed
		// fine and the packet is still forwarded.
		REQUIRE(parse(oldKeyFrame, sizeof(oldKeyFrame)));
		REQUIRE(dependencyDescriptorContext.templateDependencyStructure.get() == newStructure);
	}

	// A structure may only be given in the first packet of its frame. A
	// descriptor that carries it anywhere else is not to be trusted, since its
	// own layers would be told by a structure the stream does not take into use,
	// so it is not parsed at all and the packet it came in is dropped.
	SECTION("a template dependency structure that does not start its frame is rejected")
	{
		// Key frame of an L1T2 stream, frame number 232.
		// clang-format off
		const uint8_t keyFrame[] =
		{
			0x80, 0x00, 0xE8, 0x80,
			0x01, 0x1E, 0xA8, 0x51,
			0x41, 0x01, 0x0C, 0x13,
			0xFC, 0x0B, 0x3C
		};

		// The same one, frame number 252, in a packet that does not start its frame.
		const uint8_t keyFrameNotStartOfFrame[] =
		{
			0x00, 0x00, 0xFC, 0x80,
			0x01, 0x1E, 0xA8, 0x51,
			0x41, 0x01, 0x0C, 0x13,
			0xFC, 0x0B, 0x3C
		};
		// clang-format on

		RTC::RTP::Codecs::DependencyDescriptor::Context dependencyDescriptorContext;

		const auto parse = [&dependencyDescriptorContext](
		                     const uint8_t* data,
		                     size_t len) -> std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>
		{
			return std::unique_ptr<RTC::RTP::Codecs::DependencyDescriptor>(
			  RTC::RTP::Codecs::DependencyDescriptor::Parse(data, len, dependencyDescriptorContext));
		};

		REQUIRE(parse(keyFrame, sizeof(keyFrame)));

		const auto* const structure = dependencyDescriptorContext.templateDependencyStructure.get();

		REQUIRE(!parse(keyFrameNotStartOfFrame, sizeof(keyFrameNotStartOfFrame)));

		// And the structure in use is left alone.
		REQUIRE(dependencyDescriptorContext.templateDependencyStructure.get() == structure);

		// So the codecs refuse the packet it came in, which is told apart from a
		// packet carrying no Dependency Descriptor at all. The ones that have a
		// payload descriptor of their own refuse it just the same, since a Consumer
		// given the extension would otherwise be sent a descriptor that nothing
		// rewrote, with the frame numbers of the Producer.
		RTC::RTP::Codecs::PictureIdUnwrapper pictureIdUnwrapper;

		const auto packet = createPacket(
		  keyFrameNotStartOfFrame,
		  sizeof(keyFrameNotStartOfFrame),
		  /*reservedLen*/ sizeof(keyFrameNotStartOfFrame));

		REQUIRE(!RTC::RTP::Codecs::AV1::ProcessRtpPacket(packet.get(), dependencyDescriptorContext));
		REQUIRE(!RTC::RTP::Codecs::H264::ProcessRtpPacket(packet.get(), dependencyDescriptorContext));
		REQUIRE(!RTC::RTP::Codecs::VP8::ProcessRtpPacket(
		  packet.get(), dependencyDescriptorContext, pictureIdUnwrapper));
		REQUIRE(!RTC::RTP::Codecs::VP9::ProcessRtpPacket(
		  packet.get(), dependencyDescriptorContext, pictureIdUnwrapper));

		// So the packet gets no payload descriptor of any kind.
		REQUIRE(packet->GetDependencyDescriptorMaxLength() == 0);
		REQUIRE(packet->IsKeyFrame() == false);
	}
}
