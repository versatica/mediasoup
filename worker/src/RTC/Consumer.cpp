#define MS_CLASS "RTC::Consumer"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/Consumer.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "RTC/Consts.hpp"
#include "RTC/PipeProducerStreamManager.hpp"
#include "RTC/RTP/Codecs/Tools.hpp"
#include "RTC/RTP/PacketUtils.hpp"
#include "RTC/SimpleProducerStreamManager.hpp"
#include "RTC/SimulcastProducerStreamManager.hpp"
#include "RTC/SvcProducerStreamManager.hpp"
#ifdef MS_RTC_LOGGER_RTP
#include "RTC/RtcLogger/RtpPacket.hpp"
#endif
#include <limits> // std::numeric_limits

namespace RTC
{
	/* Static. */

	static constexpr size_t TargetLayerRetransmissionBufferSize{ 30 };

	/* Class methods. */

	void Consumer::StorePacketInTargetLayerRetransmissionBuffer(
	  RetransmissionBuffer& targetLayerRetransmissionBuffer,
	  RTC::RTP::Packet* packet,
	  std::shared_ptr<RTC::RTP::Packet>& sharedPacket)
	{
		MS_TRACE();

		MS_DEBUG_DEV(
		  "storing packet in target layer retransmission buffer [ssrc:%" PRIu32 ", seq:%" PRIu16
		  ", ts:%" PRIu32 "]",
		  packet->GetSsrc(),
		  packet->GetSequenceNumber(),
		  packet->GetTimestamp());

		// Store original packet into the buffer. Only clone once and only if
		// necessary.
		if (!sharedPacket)
		{
			sharedPacket = RTC::RTP::PacketUtils::ClonePacket(packet);
		}
		// Assert that the clone already made by another Consumer of the same
		// Producer is a clone of this very same packet.
		else
		{
			RTC::RTP::PacketUtils::AssertSamePacket(sharedPacket, packet);
		}

		targetLayerRetransmissionBuffer[packet->GetSequenceNumber()] = sharedPacket;

		if (targetLayerRetransmissionBuffer.size() > TargetLayerRetransmissionBufferSize)
		{
			targetLayerRetransmissionBuffer.erase(targetLayerRetransmissionBuffer.begin());
		}
	}

	/* Instance methods. */

	Consumer::Consumer(
	  SharedInterface* shared,
	  const std::string& id,
	  const std::string& producerId,
	  RTC::Consumer::Listener* listener,
	  const FBS::Transport::ConsumeRequest* data)
	  : id(id),
	    producerId(producerId),
	    shared(shared),
	    listener(listener),
	    kind(static_cast<RTC::RTP::Media::Kind>(data->kind())),
	    // This may throw.
	    rtpParameters(data->rtpParameters()),
	    maxRtcpIntervalMs(
	      this->kind == RTC::RTP::Media::Kind::AUDIO ? RTC::Consts::MaxAudioRtcpIntervalMs
				                                           : RTC::Consts::MaxVideoRtcpIntervalMs),
	    pipe(data->type() == FBS::RtpParameters::Type::PIPE),
	    paused(data->paused())
	{
		MS_TRACE();

		if (this->rtpParameters.encodings.empty())
		{
			MS_THROW_TYPE_ERROR("empty rtpParameters.encodings");
		}

		// The MID is written in the MID RTP header extension of every packet sent,
		// which has room for a limited length.
		if (this->rtpParameters.mid.length() > RTC::Consts::MidRtpExtensionMaxLength)
		{
			MS_THROW_TYPE_ERROR(
			  "rtpParameters.mid too long [len:%zu, max len:%" PRIu8 "]",
			  this->rtpParameters.mid.length(),
			  RTC::Consts::MidRtpExtensionMaxLength);
		}

		// All encodings must have SSRCs.
		for (const auto& encoding : this->rtpParameters.encodings)
		{
			if (encoding.ssrc == 0)
			{
				MS_THROW_TYPE_ERROR("invalid encoding in rtpParameters (missing ssrc)");
			}
			else if (encoding.hasRtx && encoding.rtx.ssrc == 0)
			{
				MS_THROW_TYPE_ERROR("invalid encoding in rtpParameters (missing rtx.ssrc)");
			}
		}

		// A Consumer that is not a pipe one sends a single stream, so it cannot
		// have more than one encoding.
		if (!this->pipe && this->rtpParameters.encodings.size() != 1)
		{
			MS_THROW_TYPE_ERROR("rtpParameters.encodings must have a single encoding in non pipe Consumer");
		}

		if (data->consumableRtpEncodings()->size() == 0)
		{
			MS_THROW_TYPE_ERROR("empty consumableRtpEncodings");
		}

		this->consumableRtpEncodings.reserve(data->consumableRtpEncodings()->size());

		for (const auto* entry : *data->consumableRtpEncodings())
		{
			// This may throw due the constructor of RTC::RTP::RtpEncodingParameters.
			this->consumableRtpEncodings.emplace_back(entry);

			// Verify that it has ssrc field.
			const auto& encoding = this->consumableRtpEncodings.back();

			if (encoding.ssrc == 0)
			{
				MS_THROW_TYPE_ERROR("wrong encoding in consumableRtpEncodings (missing ssrc)");
			}
		}

		// Ensure there are as many encodings as consumable encodings for pipe.
		if (this->pipe && this->rtpParameters.encodings.size() != this->consumableRtpEncodings.size())
		{
			MS_THROW_TYPE_ERROR("number of rtpParameters.encodings and consumableRtpEncodings do not match");
		}

		// Fill RTP header extension ids and their mapped values.
		// This may throw.
		for (const auto& exten : this->rtpParameters.headerExtensions)
		{
			if (exten.id == 0)
			{
				MS_THROW_TYPE_ERROR("RTP extension id cannot be 0");
			}

			if (this->rtpExtensionMapping.mid == 0 && exten.type == RTC::RTP::RtpHeaderExtensionUri::Type::MID)
			{
				this->rtpExtensionMapping.mid = exten.id;
			}

			if (this->rtpExtensionMapping.rid == 0 && exten.type == RTC::RTP::RtpHeaderExtensionUri::Type::RTP_STREAM_ID)
			{
				this->rtpExtensionMapping.rid = exten.id;
			}

			if (this->rtpExtensionMapping.rrid == 0 && exten.type == RTC::RTP::RtpHeaderExtensionUri::Type::REPAIRED_RTP_STREAM_ID)
			{
				this->rtpExtensionMapping.rrid = exten.id;
			}

			if (this->rtpExtensionMapping.absSendTime == 0 && exten.type == RTC::RTP::RtpHeaderExtensionUri::Type::ABS_SEND_TIME)
			{
				this->rtpExtensionMapping.absSendTime = exten.id;
			}

			if (
			  this->rtpExtensionMapping.transportWideCc01 == 0 &&
			  exten.type == RTC::RTP::RtpHeaderExtensionUri::Type::TRANSPORT_WIDE_CC_01)
			{
				this->rtpExtensionMapping.transportWideCc01 = exten.id;
			}

			if (this->rtpExtensionMapping.ssrcAudioLevel == 0 && exten.type == RTC::RTP::RtpHeaderExtensionUri::Type::SSRC_AUDIO_LEVEL)
			{
				this->rtpExtensionMapping.ssrcAudioLevel = exten.id;
			}

			if (
			  this->rtpExtensionMapping.dependencyDescriptor == 0 &&
			  exten.type == RTC::RTP::RtpHeaderExtensionUri::Type::DEPENDENCY_DESCRIPTOR)
			{
				this->rtpExtensionMapping.dependencyDescriptor = exten.id;
			}

			if (this->rtpExtensionMapping.videoOrientation == 0 && exten.type == RTC::RTP::RtpHeaderExtensionUri::Type::VIDEO_ORIENTATION)
			{
				this->rtpExtensionMapping.videoOrientation = exten.id;
			}

			if (this->rtpExtensionMapping.absCaptureTime == 0 && exten.type == RTC::RTP::RtpHeaderExtensionUri::Type::ABS_CAPTURE_TIME)
			{
				this->rtpExtensionMapping.absCaptureTime = exten.id;
			}

			if (this->rtpExtensionMapping.playoutDelay == 0 && exten.type == RTC::RTP::RtpHeaderExtensionUri::Type::PLAYOUT_DELAY)
			{
				this->rtpExtensionMapping.playoutDelay = exten.id;
			}

			if (
			  this->rtpExtensionMapping.mediasoupPacketId == 0 &&
			  exten.type == RTC::RTP::RtpHeaderExtensionUri::Type::MEDIASOUP_PACKET_ID)
			{
				this->rtpExtensionMapping.mediasoupPacketId = exten.id;
			}
		}

		// Parse the optional per-Consumer egress rewrite mapping.
		//
		// When this mapping is present the packet on the wire will use the
		// "consumer" PTs and extension ids declared by the caller, while the
		// internal worker path continues to operate on the Producer-side
		// consumable PTs / canonical extension ids. The send path applies
		// `Packet::ApplyEgressRewrite` in `Consumer::SendRtpPacket`.
		if (data->consumerRtpMapping() != nullptr)
		{
			const auto* mapping = data->consumerRtpMapping();

			this->hasEgressRemap = true;

			for (const auto* entry : *mapping->codecs())
			{
				const uint8_t producerPt = entry->producerPayloadType();
				const uint8_t consumerPt = entry->consumerPayloadType();

				if (producerPt == 0u || producerPt >= 128u)
				{
					MS_THROW_TYPE_ERROR("invalid consumerRtpMapping codec (producer payload type out of range)");
				}

				if (consumerPt == 0u || consumerPt >= 128u)
				{
					MS_THROW_TYPE_ERROR("invalid consumerRtpMapping codec (consumer payload type out of range)");
				}

				this->egressPayloadTypeMap[producerPt] = consumerPt;
			}

			for (const auto* entry : *mapping->headerExtensions())
			{
				const uint8_t producerExtId = entry->producerExtId();
				const uint8_t consumerExtId = entry->consumerExtId();

				if (producerExtId == 0u || producerExtId >= 15u)
				{
					MS_THROW_TYPE_ERROR(
					  "invalid consumerRtpMapping header extension (producer ext id out of range)");
				}

				if (consumerExtId == 0u || consumerExtId >= 15u)
				{
					MS_THROW_TYPE_ERROR(
					  "invalid consumerRtpMapping header extension (consumer ext id out of range)");
				}

				this->egressHeaderExtensionIdMap[producerExtId] = consumerExtId;
			}

			// Build egressExtensionMapping by routing each non-zero id in
			// rtpExtensionMapping through the remap table. Fields without a
			// remap entry keep their original id (so the view stays consistent
			// for extensions the caller did not need to re-label).
			this->egressExtensionMapping = this->rtpExtensionMapping;

			auto remap = [this](uint8_t& id)
			{
				if (id != 0u && this->egressHeaderExtensionIdMap[id] != 0u)
				{
					id = this->egressHeaderExtensionIdMap[id];
				}
			};

			remap(this->egressExtensionMapping.mid);
			remap(this->egressExtensionMapping.rid);
			remap(this->egressExtensionMapping.rrid);
			remap(this->egressExtensionMapping.absSendTime);
			remap(this->egressExtensionMapping.transportWideCc01);
			remap(this->egressExtensionMapping.ssrcAudioLevel);
			remap(this->egressExtensionMapping.dependencyDescriptor);
			remap(this->egressExtensionMapping.videoOrientation);
			remap(this->egressExtensionMapping.absCaptureTime);
			remap(this->egressExtensionMapping.playoutDelay);
			remap(this->egressExtensionMapping.mediasoupPacketId);
		}

		// Fill supported codec payload types.
		//
		// In the legacy (no-remap) path, `rtpParameters.codecs[i].payloadType`
		// is the consumable PT (same space as the packet seen in SendRtpPacket
		// after Producer::MangleRtpPacket), so indexing the bitset by it is
		// correct.
		//
		// In the remap path, `rtpParameters.codecs[i].payloadType` holds the
		// *wire* PT, and the packet in SendRtpPacket still carries the
		// producer-side consumable PT. Iterate `egressPayloadTypeMap`
		// directly: a non-zero entry at index `producerPt` means the caller
		// declared an egress mapping for that consumable PT (media or RTX),
		// so that is the PT we must accept.
		if (this->hasEgressRemap)
		{
			for (size_t producerPt = 0u; producerPt < this->egressPayloadTypeMap.size(); ++producerPt)
			{
				if (this->egressPayloadTypeMap[producerPt] != 0u)
				{
					this->supportedCodecPayloadTypes[producerPt] = true;
				}
			}
		}
		else
		{
			for (const auto& codec : this->rtpParameters.codecs)
			{
				if (codec.mimeType.IsMediaCodec())
				{
					// NOTE: RTC::RTP::RtpCodecParameters constructor validates that payloadType
					// is <= 127.
					// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
					this->supportedCodecPayloadTypes[codec.payloadType] = true;
				}
			}
		}

		// Fill media SSRCs vector.
		for (const auto& encoding : this->rtpParameters.encodings)
		{
			this->mediaSsrcs.push_back(encoding.ssrc);
		}

		// Fill RTX SSRCs vector.
		for (const auto& encoding : this->rtpParameters.encodings)
		{
			if (encoding.hasRtx)
			{
				this->rtxSsrcs.push_back(encoding.rtx.ssrc);
			}
		}

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		const auto& encoding = this->rtpParameters.encodings[0];

		// Determine keyFrameSupported.
		const auto* const mediaCodec = this->rtpParameters.GetCodecForEncoding(encoding);
		const bool keyFrameSupported = RTC::RTP::Codecs::Tools::CanBeKeyFrame(mediaCodec->mimeType);

		// Build preferred layers from FBS data.
		RTC::ConsumerTypes::VideoLayers preferredLayers;

		// Derive the stream type from consumableRtpEncodings.
		if (this->pipe)
		{
			this->type = RTC::RTP::RtpParameters::Type::PIPE;
		}
		else if (this->consumableRtpEncodings.size() > 1)
		{
			this->type = RTC::RTP::RtpParameters::Type::SIMULCAST;
		}
		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		else if (this->consumableRtpEncodings[0].spatialLayers > 1 || this->consumableRtpEncodings[0].temporalLayers > 1)
		{
			// Single encoding with multiple layers is always SVC.
			this->type = RTC::RTP::RtpParameters::Type::SVC;
		}
		else
		{
			this->type = RTC::RTP::RtpParameters::Type::SIMPLE;
		}

		// Create the appropriate ProducerStreamManager subclass based on type.
		switch (this->type)
		{
			case RTC::RTP::RtpParameters::Type::SIMPLE:
			{
				// Ensure there is a single encoding.
				if (this->consumableRtpEncodings.size() != 1)
				{
					MS_THROW_TYPE_ERROR("invalid consumableRtpEncodings with size != 1");
				}

				// Create the encoding context for Opus (DTX filtering).
				std::unique_ptr<RTC::RTP::Codecs::EncodingContext> encodingContext;

				if (
				  mediaCodec->mimeType.type == RTC::RTP::RtpCodecMimeType::Type::AUDIO &&
				  (mediaCodec->mimeType.subtype == RTC::RTP::RtpCodecMimeType::Subtype::OPUS ||
					 mediaCodec->mimeType.subtype == RTC::RTP::RtpCodecMimeType::Subtype::MULTIOPUS))
				{
					const RTC::RTP::Codecs::EncodingContext::Params params{ .preferDependencyDescriptor =
					                                                          PrefersDependencyDescriptor() };

					encodingContext.reset(
					  RTC::RTP::Codecs::Tools::CreateEncodingContext(mediaCodec->mimeType, params));

					// ignoreDtx is set to false by default.
					encodingContext->SetIgnoreDtx(data->ignoreDtx());
				}

				this->producerStreamManager = std::make_unique<SimpleProducerStreamManager>(
				  this->consumableRtpEncodings,
				  preferredLayers,
				  std::move(encodingContext),
				  this->kind,
				  keyFrameSupported,
				  this,
				  this->shared);

				break;
			}

			case RTC::RTP::RtpParameters::Type::SIMULCAST:
			{
				// We allow a single encoding in simulcast (so we can enable temporal
				// layers with a single simulcast stream).

				// Ensure there are as many spatial layers as encodings.
				if (encoding.spatialLayers != this->consumableRtpEncodings.size())
				{
					MS_THROW_TYPE_ERROR(
					  "encoding.spatialLayers does not match number of consumableRtpEncodings");
				}

				// Set preferredLayers.
				if (flatbuffers::IsFieldPresent(data, FBS::Transport::ConsumeRequest::VT_PREFERREDLAYERS))
				{
					const auto* const fbsPreferredLayers = data->preferredLayers();

					preferredLayers.spatial = fbsPreferredLayers->spatialLayer();

					if (preferredLayers.spatial > encoding.spatialLayers - 1)
					{
						preferredLayers.spatial = static_cast<int16_t>(encoding.spatialLayers - 1);
					}

					if (
					  const auto preferredTemporalLayer = fbsPreferredLayers->temporalLayer();
					  preferredTemporalLayer.has_value())
					{
						preferredLayers.temporal = preferredTemporalLayer.value();

						if (preferredLayers.temporal > encoding.temporalLayers - 1)
						{
							preferredLayers.temporal = static_cast<int16_t>(encoding.temporalLayers - 1);
						}
					}
					else
					{
						preferredLayers.temporal = static_cast<int16_t>(encoding.temporalLayers - 1);
					}
				}
				else
				{
					// Initially set preferredSpatialLayer and preferredTemporalLayer
					// to the maximum value.
					preferredLayers.spatial  = static_cast<int16_t>(encoding.spatialLayers - 1);
					preferredLayers.temporal = static_cast<int16_t>(encoding.temporalLayers - 1);
				}

				// Create the encoding context.
				if (!RTC::RTP::Codecs::Tools::IsValidTypeForCodec(this->type, mediaCodec->mimeType))
				{
					MS_THROW_TYPE_ERROR(
					  "%s codec not supported for simulcast", mediaCodec->mimeType.ToString().c_str());
				}

				const RTC::RTP::Codecs::EncodingContext::Params params{
					.spatialLayers              = encoding.spatialLayers,
					.temporalLayers             = encoding.temporalLayers,
					.simulcast                  = true,
					.preferDependencyDescriptor = PrefersDependencyDescriptor()
				};

				std::unique_ptr<RTC::RTP::Codecs::EncodingContext> encodingContext(
				  RTC::RTP::Codecs::Tools::CreateEncodingContext(mediaCodec->mimeType, params));

				MS_ASSERT(encodingContext, "no encoding context for this codec");

				this->producerStreamManager = std::make_unique<SimulcastProducerStreamManager>(
				  this->consumableRtpEncodings,
				  preferredLayers,
				  std::move(encodingContext),
				  this->kind,
				  keyFrameSupported,
				  this,
				  this->shared);

				break;
			}

			case RTC::RTP::RtpParameters::Type::SVC:
			{
				// Ensure there is a single encoding.
				if (this->consumableRtpEncodings.size() != 1)
				{
					MS_THROW_TYPE_ERROR("invalid consumableRtpEncodings with size != 1");
				}

				// Ensure there are multiple spatial or temporal layers.
				if (encoding.spatialLayers < 2 && encoding.temporalLayers < 2)
				{
					MS_THROW_TYPE_ERROR("invalid number of layers");
				}

				// Set preferredLayers.
				if (flatbuffers::IsFieldPresent(data, FBS::Transport::ConsumeRequest::VT_PREFERREDLAYERS))
				{
					preferredLayers.spatial = data->preferredLayers()->spatialLayer();

					if (preferredLayers.spatial > encoding.spatialLayers - 1)
					{
						preferredLayers.spatial = static_cast<int16_t>(encoding.spatialLayers - 1);
					}

					// preferredTemporalLayer is optional.
					const auto preferredTemporalLayer = data->preferredLayers()->temporalLayer();

					if (preferredTemporalLayer.has_value())
					{
						preferredLayers.temporal = preferredTemporalLayer.value();

						if (preferredLayers.temporal > encoding.temporalLayers - 1)
						{
							preferredLayers.temporal = static_cast<int16_t>(encoding.temporalLayers - 1);
						}
					}
					else
					{
						preferredLayers.temporal = static_cast<int16_t>(encoding.temporalLayers - 1);
					}
				}
				else
				{
					// Initially set preferredSpatialLayer and preferredTemporalLayer
					// to the maximum value.
					preferredLayers.spatial  = static_cast<int16_t>(encoding.spatialLayers - 1);
					preferredLayers.temporal = static_cast<int16_t>(encoding.temporalLayers - 1);
				}

				// Create the encoding context.
				if (!RTC::RTP::Codecs::Tools::IsValidTypeForCodec(this->type, mediaCodec->mimeType))
				{
					MS_THROW_TYPE_ERROR(
					  "%s codec not supported for svc", mediaCodec->mimeType.ToString().c_str());
				}

				const RTC::RTP::Codecs::EncodingContext::Params params{
					.spatialLayers              = encoding.spatialLayers,
					.temporalLayers             = encoding.temporalLayers,
					.ksvc                       = encoding.ksvc,
					.preferDependencyDescriptor = PrefersDependencyDescriptor()
				};

				std::unique_ptr<RTC::RTP::Codecs::EncodingContext> encodingContext(
				  RTC::RTP::Codecs::Tools::CreateEncodingContext(mediaCodec->mimeType, params));

				MS_ASSERT(encodingContext, "no encoding context for this codec");

				this->producerStreamManager = std::make_unique<SvcProducerStreamManager>(
				  this->consumableRtpEncodings,
				  preferredLayers,
				  std::move(encodingContext),
				  this->kind,
				  keyFrameSupported,
				  this,
				  this->shared);

				break;
			}

			case RTC::RTP::RtpParameters::Type::PIPE:
			{
				// Pipe consumer: no layer management, N streams.
				this->producerStreamManager = std::make_unique<PipeProducerStreamManager>(
				  this->consumableRtpEncodings,
				  preferredLayers,
				  nullptr,
				  this->kind,
				  keyFrameSupported,
				  this,
				  this->shared);

				break;
			}

			default:
			{
				MS_THROW_TYPE_ERROR("invalid consumer type");
			}
		}

		// Create RtpStreamSend instances.
		CreateRtpStreams();

		// NOTE: This may throw.
		this->shared->GetChannelMessageRegistrator()->RegisterHandler(
		  this->id,
		  /*channelRequestHandler*/ this,
		  /*channelNotificationHandler*/ nullptr);
	}

	Consumer::~Consumer()
	{
		MS_TRACE();

		this->shared->GetChannelMessageRegistrator()->UnregisterHandler(this->id);
	}

	flatbuffers::Offset<FBS::Consumer::DumpResponse> Consumer::FillBuffer(
	  flatbuffers::FlatBufferBuilder& builder) const
	{
		MS_TRACE();

		// Call the base method.
		const auto base = FillBufferBase(builder);

		// Add rtpStreams.
		std::vector<flatbuffers::Offset<FBS::RtpStream::Dump>> rtpStreams;

		rtpStreams.reserve(this->rtpStreams.size());

		for (const auto& rtpStream : this->rtpStreams)
		{
			rtpStreams.emplace_back(rtpStream->FillBuffer(builder));
		}

		const auto targetLayers = this->producerStreamManager->GetTargetLayers();
		const auto dump         = FBS::Consumer::CreateConsumerDumpDirect(
		  builder,
		  base,
		  std::addressof(rtpStreams),
		  this->producerStreamManager->GetPreferredLayers().spatial,
		  targetLayers.spatial,
		  this->producerStreamManager->GetCurrentSpatialLayer(),
		  this->producerStreamManager->GetPreferredLayers().temporal,
		  targetLayers.temporal,
		  this->producerStreamManager->GetCurrentTemporalLayer());

		return FBS::Consumer::CreateDumpResponse(builder, dump);
	}

	flatbuffers::Offset<FBS::Consumer::BaseConsumerDump> Consumer::FillBufferBase(
	  flatbuffers::FlatBufferBuilder& builder) const
	{
		MS_TRACE();

		// Add rtpParameters.
		const auto rtpParametersOffset = this->rtpParameters.FillBuffer(builder);

		// Add consumableRtpEncodings.
		std::vector<flatbuffers::Offset<FBS::RtpParameters::RtpEncodingParameters>> consumableRtpEncodingsOffsets;

		consumableRtpEncodingsOffsets.reserve(this->consumableRtpEncodings.size());

		for (const auto& encoding : this->consumableRtpEncodings)
		{
			consumableRtpEncodingsOffsets.emplace_back(encoding.FillBuffer(builder));
		}

		// Add supportedCodecPayloadTypes.
		std::vector<uint8_t> supportedCodecPayloadTypesVector;

		for (size_t i{ 0 }; i < this->supportedCodecPayloadTypes.size(); ++i)
		{
			// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
			if (this->supportedCodecPayloadTypes[i])
			{
				supportedCodecPayloadTypesVector.push_back(static_cast<uint8_t>(i));
			}
		}

		// Add traceEventTypes.
		std::vector<FBS::Consumer::TraceEventType> traceEventTypesVector;

		if (this->traceEventTypes.rtp)
		{
			traceEventTypesVector.emplace_back(FBS::Consumer::TraceEventType::RTP);
		}
		if (this->traceEventTypes.keyframe)
		{
			traceEventTypesVector.emplace_back(FBS::Consumer::TraceEventType::KEYFRAME);
		}
		if (this->traceEventTypes.nack)
		{
			traceEventTypesVector.emplace_back(FBS::Consumer::TraceEventType::NACK);
		}
		if (this->traceEventTypes.pli)
		{
			traceEventTypesVector.emplace_back(FBS::Consumer::TraceEventType::PLI);
		}
		if (this->traceEventTypes.fir)
		{
			traceEventTypesVector.emplace_back(FBS::Consumer::TraceEventType::FIR);
		}

		return FBS::Consumer::CreateBaseConsumerDumpDirect(
		  builder,
		  this->id.c_str(),
		  RTC::RTP::RtpParameters::TypeToFbs(this->type),
		  this->producerId.c_str(),
		  this->kind == RTC::RTP::Media::Kind::AUDIO ? FBS::RtpParameters::MediaKind::AUDIO
			                                           : FBS::RtpParameters::MediaKind::VIDEO,
		  rtpParametersOffset,
		  std::addressof(consumableRtpEncodingsOffsets),
		  std::addressof(supportedCodecPayloadTypesVector),
		  std::addressof(traceEventTypesVector),
		  this->paused,
		  this->producerPaused,
		  this->priority);
	}

	flatbuffers::Offset<FBS::Consumer::GetStatsResponse> Consumer::FillBufferStats(
	  flatbuffers::FlatBufferBuilder& builder)
	{
		MS_TRACE();

		std::vector<flatbuffers::Offset<FBS::RtpStream::Stats>> rtpStreams;

		rtpStreams.reserve(this->rtpStreams.size());

		// Add stats of our send streams.
		for (const auto& rtpStream : this->rtpStreams)
		{
			rtpStreams.emplace_back(rtpStream->FillBufferStats(builder));
		}

		// Add stats of the recv streams being forwarded.
		const auto producerRtpStreams = this->producerStreamManager->GetProducerRtpStreams();

		for (auto* const producerRtpStream : producerRtpStreams)
		{
			rtpStreams.emplace_back(producerRtpStream->FillBufferStats(builder));
		}

		return FBS::Consumer::CreateGetStatsResponseDirect(builder, std::addressof(rtpStreams));
	}

	flatbuffers::Offset<FBS::Consumer::ConsumerScore> Consumer::FillBufferScore(
	  flatbuffers::FlatBufferBuilder& builder) const
	{
		MS_TRACE();

		MS_ASSERT(this->producerRtpStreamScores, "producerRtpStreamScores not set");

		// NOTE: Hardcoded values in PipeTransport.
		if (this->pipe)
		{
			return FBS::Consumer::CreateConsumerScoreDirect(builder, 10, 10, this->producerRtpStreamScores);
		}

		const auto& [ssrc, rtpStream] = *this->mapSsrcRtpStream.begin();
		const auto* const producerCurrentRtpStream =
		  this->producerStreamManager->GetProducerCurrentRtpStream();

		uint8_t producerScore{ 0 };

		if (producerCurrentRtpStream)
		{
			producerScore = producerCurrentRtpStream->GetScore();
		}

		return FBS::Consumer::CreateConsumerScoreDirect(
		  builder, rtpStream->GetScore(), producerScore, this->producerRtpStreamScores);
	}

	void Consumer::HandleRequest(Channel::ChannelRequest* request)
	{
		MS_TRACE();

		switch (request->method)
		{
			case Channel::ChannelRequest::Method::CONSUMER_DUMP:
			{
				const auto dumpOffset = FillBuffer(request->GetBufferBuilder());

				request->Accept(FBS::Response::Body::Consumer_DumpResponse, dumpOffset);

				break;
			}

			case Channel::ChannelRequest::Method::CONSUMER_REQUEST_KEY_FRAME:
			{
				if (IsActive())
				{
					if (this->pipe)
					{
						if (this->kind == RTC::RTP::Media::Kind::VIDEO)
						{
							for (const auto& consumableRtpEncoding : this->consumableRtpEncodings)
							{
								const uint32_t mappedSsrc = consumableRtpEncoding.ssrc;

								this->listener->OnConsumerKeyFrameRequested(this, mappedSsrc);
							}
						}
					}
					else
					{
						this->producerStreamManager->RequestKeyFrame();
					}
				}

				request->Accept();

				break;
			}

			case Channel::ChannelRequest::Method::CONSUMER_SET_PREFERRED_LAYERS:
			{
				// Simple consumers and pipes have no layers concept.
				if (this->type == RTC::RTP::RtpParameters::Type::SIMPLE || this->pipe)
				{
					// Accept with empty preferred layers object.
					const auto responseOffset =
					  FBS::Consumer::CreateSetPreferredLayersResponse(request->GetBufferBuilder());

					request->Accept(FBS::Response::Body::Consumer_SetPreferredLayersResponse, responseOffset);

					break;
				}

				const auto& [ssrc, rtpStream]      = *this->mapSsrcRtpStream.begin();
				const auto previousPreferredLayers = this->producerStreamManager->GetPreferredLayers();
				const auto* const body = request->data->body_as<FBS::Consumer::SetPreferredLayersRequest>();
				const auto* const preferredLayers = body->preferredLayers();

				RTC::ConsumerTypes::VideoLayers newPreferredLayers;

				// Spatial layer.
				newPreferredLayers.spatial = preferredLayers->spatialLayer();

				if (newPreferredLayers.spatial > rtpStream->GetSpatialLayers() - 1)
				{
					newPreferredLayers.spatial = static_cast<int16_t>(rtpStream->GetSpatialLayers() - 1);
				}

				// preferredTemporalLayer is optional.
				auto preferredTemporalLayer = preferredLayers->temporalLayer();

				if (preferredTemporalLayer.has_value())
				{
					newPreferredLayers.temporal = preferredTemporalLayer.value();

					if (newPreferredLayers.temporal > rtpStream->GetTemporalLayers() - 1)
					{
						newPreferredLayers.temporal = static_cast<int16_t>(rtpStream->GetTemporalLayers() - 1);
					}
				}
				else
				{
					newPreferredLayers.temporal = static_cast<int16_t>(rtpStream->GetTemporalLayers() - 1);
				}

				this->producerStreamManager->SetPreferredLayers(newPreferredLayers);

				MS_DEBUG_DEV(
				  "preferred layers changed [spatial:%" PRIi16 ", temporal:%" PRIi16 ", consumerId:%s]",
				  newPreferredLayers.spatial,
				  newPreferredLayers.temporal,
				  this->id.c_str());

				preferredTemporalLayer = static_cast<uint8_t>(newPreferredLayers.temporal);

				const auto preferredLayersOffset = FBS::Consumer::CreateConsumerLayers(
				  request->GetBufferBuilder(),
				  static_cast<uint8_t>(newPreferredLayers.spatial),
				  preferredTemporalLayer);
				const auto responseOffset = FBS::Consumer::CreateSetPreferredLayersResponse(
				  request->GetBufferBuilder(), preferredLayersOffset);

				request->Accept(FBS::Response::Body::Consumer_SetPreferredLayersResponse, responseOffset);

				if (IsActive() && newPreferredLayers != previousPreferredLayers)
				{
					this->producerStreamManager->MayChangeLayers();
				}

				break;
			}

			case Channel::ChannelRequest::Method::CONSUMER_GET_STATS:
			{
				const auto responseOffset = FillBufferStats(request->GetBufferBuilder());

				request->Accept(FBS::Response::Body::Consumer_GetStatsResponse, responseOffset);

				break;
			}

			case Channel::ChannelRequest::Method::CONSUMER_PAUSE:
			{
				if (this->paused)
				{
					request->Accept();

					break;
				}

				const bool wasActive = IsActive();

				this->paused = true;

				MS_DEBUG_DEV("Consumer paused [consumerId:%s]", this->id.c_str());

				if (wasActive)
				{
					UserOnPaused();
				}

				request->Accept();

				break;
			}

			case Channel::ChannelRequest::Method::CONSUMER_RESUME:
			{
				if (!this->paused)
				{
					request->Accept();

					break;
				}

				this->paused = false;

				MS_DEBUG_DEV("Consumer resumed [consumerId:%s]", this->id.c_str());

				if (IsActive())
				{
					UserOnResumed();
				}

				request->Accept();

				break;
			}

			case Channel::ChannelRequest::Method::CONSUMER_SET_PRIORITY:
			{
				const auto* const body = request->data->body_as<FBS::Consumer::SetPriorityRequest>();

				if (body->priority() < 1)
				{
					MS_THROW_TYPE_ERROR("wrong priority (must be higher than 0)");
				}

				const uint8_t previousPriority = this->priority;

				this->priority = body->priority();

				const auto responseOffset =
				  FBS::Consumer::CreateSetPriorityResponse(request->GetBufferBuilder(), this->priority);

				request->Accept(FBS::Response::Body::Consumer_SetPriorityResponse, responseOffset);

				// The priority is the weight the bitrate allocation gives this one
				// against the others, so a new one is only worth anything once they are
				// weighed again.
				if (this->bweManaged && IsActive() && this->priority != previousPriority)
				{
					this->listener->OnConsumerNeedBitrateChange(this);
				}

				break;
			}

			case Channel::ChannelRequest::Method::CONSUMER_ENABLE_TRACE_EVENT:
			{
				const auto* const body = request->data->body_as<FBS::Consumer::EnableTraceEventRequest>();

				// Reset `traceEventTypes`.
				TraceEventTypes newTraceEventTypes;

				for (const auto& eventType : *body->events())
				{
					switch (eventType)
					{
						case FBS::Consumer::TraceEventType::KEYFRAME:
						{
							newTraceEventTypes.keyframe = true;

							break;
						}

						case FBS::Consumer::TraceEventType::FIR:
						{
							newTraceEventTypes.fir = true;

							break;
						}

						case FBS::Consumer::TraceEventType::NACK:
						{
							newTraceEventTypes.nack = true;

							break;
						}

						case FBS::Consumer::TraceEventType::PLI:
						{
							newTraceEventTypes.pli = true;

							break;
						}

						case FBS::Consumer::TraceEventType::RTP:
						{
							newTraceEventTypes.rtp = true;

							break;
						}
					}
				}

				this->traceEventTypes = newTraceEventTypes;

				request->Accept();

				break;
			}

			default:
			{
				MS_THROW_ERROR("unknown method '%s'", request->methodCStr);
			}
		}
	}

	bool Consumer::SupportsTransportCc() const
	{
		MS_TRACE();

		return this->rtpExtensionMapping.transportWideCc01 != 0 &&
		       std::ranges::any_of(
		         this->rtpParameters.codecs,
		         [](const RTC::RTP::RtpCodecParameters& codec) -> bool
		         {
			         return codec.HasRtcpFeedbackType("transport-cc");
		         });
	}

	bool Consumer::SupportsRemb() const
	{
		MS_TRACE();

		return this->rtpExtensionMapping.absSendTime != 0 &&
		       std::ranges::any_of(
		         this->rtpParameters.codecs,
		         [](const RTC::RTP::RtpCodecParameters& codec) -> bool
		         {
			         return codec.HasRtcpFeedbackType("goog-remb");
		         });
	}

	void Consumer::TransportConnected()
	{
		MS_TRACE();

		if (this->transportConnected)
		{
			return;
		}

		this->transportConnected = true;

		MS_DEBUG_DEV("Transport connected [consumerId:%s]", this->id.c_str());

		UserOnTransportConnected();
	}

	void Consumer::TransportDisconnected()
	{
		MS_TRACE();

		if (!this->transportConnected)
		{
			return;
		}

		this->transportConnected = false;

		MS_DEBUG_DEV("Transport disconnected [consumerId:%s]", this->id.c_str());

		UserOnTransportDisconnected();
	}

	void Consumer::ProducerPaused()
	{
		MS_TRACE();

		if (this->producerPaused)
		{
			return;
		}

		const bool wasActive = IsActive();

		this->producerPaused = true;

		MS_DEBUG_DEV("Producer paused [consumerId:%s]", this->id.c_str());

		if (wasActive)
		{
			UserOnPaused();
		}

		this->shared->GetChannelNotifier()->Emit(
		  this->id, FBS::Notification::Event::CONSUMER_PRODUCER_PAUSE);
	}

	void Consumer::ProducerResumed()
	{
		MS_TRACE();

		if (!this->producerPaused)
		{
			return;
		}

		this->producerPaused = false;

		MS_DEBUG_DEV("Producer resumed [consumerId:%s]", this->id.c_str());

		if (IsActive())
		{
			UserOnResumed();
		}

		this->shared->GetChannelNotifier()->Emit(
		  this->id, FBS::Notification::Event::CONSUMER_PRODUCER_RESUME);
	}

	void Consumer::ProducerRtpStream(RTC::RTP::RtpStreamRecv* rtpStream, uint32_t mappedSsrc)
	{
		MS_TRACE();

		this->producerStreamManager->ProducerRtpStream(rtpStream, mappedSsrc);
	}

	void Consumer::ProducerNewRtpStream(RTC::RTP::RtpStreamRecv* rtpStream, uint32_t mappedSsrc)
	{
		MS_TRACE();

		this->producerStreamManager->ProducerNewRtpStream(rtpStream, mappedSsrc);
	}

	void Consumer::ProducerRtpStreamScores(const std::vector<uint8_t>* scores)
	{
		MS_TRACE();

		// This is gonna be a constant pointer.
		this->producerRtpStreamScores = scores;
	}

	void Consumer::ProducerRtpStreamScore(
	  const RTC::RTP::RtpStreamRecv* rtpStream, uint8_t score, uint8_t previousScore)
	{
		MS_TRACE();

		EmitScore();

		this->producerStreamManager->ProducerRtpStreamScore(rtpStream, score, previousScore);
	}

	void Consumer::ProducerRtcpSenderReport(const RTC::RTP::RtpStreamRecv* rtpStream, bool first)
	{
		MS_TRACE();

		this->producerStreamManager->ProducerRtcpSenderReport(rtpStream, first);
	}

	void Consumer::ProducerSpatialLayerActivityChanged(
	  const RTC::RTP::RtpStreamRecv* rtpStream, uint8_t spatialLayer, bool isActive)
	{
		MS_TRACE();

		this->producerStreamManager->ProducerSpatialLayerActivityChanged(
		  rtpStream, spatialLayer, isActive);
	}

	// The caller (Router) is supposed to proceed with the deletion of this Consumer
	// right after calling this method. Otherwise ugly things may happen.
	void Consumer::ProducerClosed()
	{
		MS_TRACE();

		this->producerClosed = true;

		MS_DEBUG_DEV("Producer closed [consumerId:%s]", this->id.c_str());

		this->shared->GetChannelNotifier()->Emit(
		  this->id, FBS::Notification::Event::CONSUMER_PRODUCER_CLOSE);

		this->listener->OnConsumerProducerClosed(this);
	}

	void Consumer::SetBweManaged(bool bweManaged)
	{
		MS_TRACE();

		this->bweManaged = bweManaged;

		this->producerStreamManager->SetBweManaged(bweManaged);
	}

	const std::string& Consumer::GetBitrateAllocationId() const
	{
		MS_TRACE();

		return this->id;
	}

	uint8_t Consumer::GetBitrateWeight() const
	{
		MS_TRACE();

		if (!IsActive())
		{
			return 0;
		}

		return this->priority;
	}

	RTC::BWE::BitrateAllocator::Candidate::BitrateOptions Consumer::GetBitrateOptions() const
	{
		MS_TRACE();

		// An inactive Consumer puts nothing out and has nowhere to go, so it takes
		// no bitrate and is left where it is.
		if (!IsActive())
		{
			return { .options = { { .bitrate = 0, .layers = {} } }, .currentOption = 0 };
		}

		const int64_t nowMs = this->shared->GetTimeMs();

		return this->producerStreamManager->GetBitrateOptions(nowMs);
	}

	void Consumer::SetBitrateOption(const RTC::BWE::BitrateAllocator::Candidate::BitrateOption& option)
	{
		MS_TRACE();

		MS_ASSERT(IsActive(), "should be active");

		this->producerStreamManager->SetBitrateOption(option);
	}

	int64_t Consumer::GetDesiredBitrate() const
	{
		MS_TRACE();

		if (!IsActive())
		{
			return 0;
		}

		const int64_t nowMs          = this->shared->GetTimeMs();
		const int64_t desiredBitrate = this->producerStreamManager->GetDesiredBitrate(nowMs);

		// If consumer.rtpParameters.encodings[0].maxBitrate was given and it's
		// greater than computed one, then use it.
		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		const auto maxBitrate = this->rtpParameters.encodings[0].maxBitrate;

		return std::max(maxBitrate, desiredBitrate);
	}

	// NOLINTNEXTLINE(misc-no-recursion)
	void Consumer::SendRtpPacket(RTC::RTP::Packet* packet, std::shared_ptr<RTC::RTP::Packet>& sharedPacket)
	{
		MS_TRACE();

#ifdef MS_RTC_LOGGER_RTP
		packet->logger.consumerId = this->id;
#endif

		// When this Consumer carries a per-Consumer egress PT / ext-id remap,
		// do NOT write to the Router's fan-out sharedPacket (which is shared
		// across all Consumers of the same Producer). A remap would otherwise
		// leak our wire PT / ext-id into every other Consumer's retransmission
		// buffer via the same underlying shared slot.
		//
		// Instead, use a per-call local shared packet: our RtpStreamSend
		// retransmission buffer will hold the wire-state clone exclusively,
		// while the Router's sharedPacket stays untouched (and the next
		// non-remap Consumer will keep benefiting from fan-out sharing).
		// Cost: one extra clone per packet per remap Consumer.
		std::shared_ptr<RTC::RTP::Packet> localSharedPacket;
		std::shared_ptr<RTC::RTP::Packet>& activeSharedPacket =
		  this->hasEgressRemap ? localSharedPacket : sharedPacket;

		RTC::RTP::RtpStreamSend* rtpStream;

		if (this->pipe)
		{
			const auto ssrc = this->mapMappedSsrcSsrc.at(packet->GetSsrc());

			rtpStream = this->mapSsrcRtpStream.at(ssrc);
		}
		else
		{
			const auto& [ssrc, firstRtpStream] = *this->mapSsrcRtpStream.begin();

			rtpStream = firstRtpStream;
		}

		auto* const rtpSeqManager = std::addressof(this->mapRtpStreamRtpSeqManager.at(rtpStream));
		auto* const targetLayerRetransmissionBuffer =
		  std::addressof(this->mapRtpStreamTargetLayerRetransmissionBuffer.at(rtpStream));

		if (!IsActive())
		{
			if (this->producerStreamManager->IsPacketForCurrentStream(packet))
			{
#ifdef MS_RTC_LOGGER_RTP
				packet->logger.Discarded(RTC::RtcLogger::RtpPacket::DiscardReason::CONSUMER_INACTIVE);
#endif

				rtpSeqManager->Drop(packet->GetSequenceNumber());
			}

			return;
		}

		const auto payloadType = packet->GetPayloadType();

		// NOTE: This may happen if this Consumer supports just some codecs of those
		// in the corresponding Producer.
		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		if (!this->supportedCodecPayloadTypes[payloadType])
		{
			if (this->producerStreamManager->IsPacketForCurrentStream(packet))
			{
				MS_WARN_DEV("payload type not supported [payloadType:%" PRIu8 "]", payloadType);

#ifdef MS_RTC_LOGGER_RTP
				packet->logger.Discarded(RTC::RtcLogger::RtpPacket::DiscardReason::UNSUPPORTED_PAYLOAD_TYPE);
#endif

				rtpSeqManager->Drop(packet->GetSequenceNumber());
			}

			return;
		}

		// Ask the ProducerStreamManager to process the packet.
		auto action = this->producerStreamManager->ProcessRtpPacket(
		  packet, this->lastSentPacketHasMarker, rtpStream->GetClockRate(), rtpStream->GetMaxPacketTs());

		switch (action.type)
		{
			case ProducerStreamManager::RtpPacketProcessResult::Type::DROP:
			{
				// The manager may have taken this packet as the sync one before
				// dropping it, so the sync must be applied anyway. Otherwise it would be
				// lost and the next forwarded packet would leave a gap.
				if (action.isSyncPacket)
				{
					rtpSeqManager->Sync(action.syncSeqValue);
				}

				rtpSeqManager->Drop(packet->GetSequenceNumber());

				// NOTE: The temporal layer may have changed in this very frame even
				// though it is not forwarded, so the change is emitted here too.
				if (action.temporalLayerChanged)
				{
					EmitLayersChange();
				}

				return;
			}

			case ProducerStreamManager::RtpPacketProcessResult::Type::SILENT_DROP:
			{
				// Don't account in seq manager.
				return;
			}

			case ProducerStreamManager::RtpPacketProcessResult::Type::BUFFER:
			{
				Consumer::StorePacketInTargetLayerRetransmissionBuffer(
				  *targetLayerRetransmissionBuffer, packet, activeSharedPacket);

				return;
			}

			case ProducerStreamManager::RtpPacketProcessResult::Type::FORWARD:
			{
				// Continue below.
				break;
			}
		}

		// Handle sync.
		if (action.isSyncPacket)
		{
			rtpSeqManager->Sync(action.syncSeqValue);
		}

		// Handle spatial layer switch.
		if (action.spatialLayerSwitched)
		{
			// Reset the score of our RtpStream to 10.
			rtpStream->ResetScore(10, /*notify*/ false);

			// Emit the layersChange event.
			EmitLayersChange();

			// Emit the score event.
			EmitScore();
		}

		// Handle temporal layer change.
		if (action.temporalLayerChanged)
		{
			EmitLayersChange();
		}

		// Update RTP seq number and timestamp based on offset.
		const uint32_t timestamp = packet->GetTimestamp() - action.tsOffset;

		uint16_t seq;

		// The sequence number was dropped before, so this packet is a duplicate or a
		// retransmission of a dropped one.
		if (!rtpSeqManager->Input(packet->GetSequenceNumber(), seq))
		{
			// `ProcessRtpPacket()` above may have rewritten the payload for this
			// Consumer, restore it.
			packet->RestorePayload(PrefersDependencyDescriptor());

#ifdef MS_RTC_LOGGER_RTP
			packet->logger.Discarded(RTC::RtcLogger::RtpPacket::DiscardReason::ALREADY_DROPPED_SEQ_NUMBER);
#endif

			return;
		}

		// Save original packet fields.
		const auto origSsrc      = packet->GetSsrc();
		const auto origSeq       = packet->GetSequenceNumber();
		const auto origTimestamp = packet->GetTimestamp();
		const bool origMarker    = packet->HasMarker();

		// Rewrite packet.
		// For pipe each stream has its own SSRC; for non-pipe always encodings[0].
		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		packet->SetSsrc(this->pipe ? rtpStream->GetSsrc() : this->rtpParameters.encodings[0].ssrc);
		packet->SetSequenceNumber(seq);
		packet->SetTimestamp(timestamp);
		packet->SetMarker(action.marker);

		// Per-Consumer egress PT / ext-id rewrite (no-op unless
		// ConsumeRequest carried a ConsumerRtpMapping). Must happen before
		// rtpStream->ReceivePacket so the RTX store observes the wire PT.
		RTC::RTP::Packet::EgressRewriteUndo egressUndo;
		const bool doEgressRemap = this->hasEgressRemap && this->egressPayloadTypeMap[payloadType] != 0u;

		if (doEgressRemap)
		{
			packet->ApplyEgressRewrite(
			  this->egressPayloadTypeMap[payloadType],
			  this->egressHeaderExtensionIdMap,
			  this->egressExtensionMapping,
			  egressUndo);
		}

#ifdef MS_RTC_LOGGER_RTP
		packet->logger.sendRtpTimestamp = timestamp;
		packet->logger.sendSeqNumber    = seq;
#endif

		if (action.isSyncPacket)
		{
			MS_DEBUG_TAG(
			  rtp,
			  "sending sync packet [ssrc:%" PRIu32 ", seq:%" PRIu16 ", ts:%" PRIu32
			  "] from original [ssrc:%" PRIu32 ", seq:%" PRIu16 ", ts:%" PRIu32 "]",
			  packet->GetSsrc(),
			  packet->GetSequenceNumber(),
			  packet->GetTimestamp(),
			  origSsrc,
			  origSeq,
			  origTimestamp);
		}

		const auto result = rtpStream->ReceivePacket(packet);

		if (result.accepted)
		{
			if (rtpSeqManager->GetMaxOutput() == packet->GetSequenceNumber())
			{
				this->lastSentPacketHasMarker = packet->HasMarker();
			}

			// Send the packet.
			this->listener->OnConsumerSendRtpPacket(this, packet);

			// May emit 'trace' event.
			EmitTraceEventRtpAndKeyFrameTypes(packet);
		}
		else
		{
			MS_WARN_TAG(
			  rtp,
			  "failed to send packet [ssrc:%" PRIu32 ", seq:%" PRIu16 ", ts:%" PRIu32
			  "] from original [ssrc:%" PRIu32 ", seq:%" PRIu16 ", ts:%" PRIu32 "]",
			  packet->GetSsrc(),
			  packet->GetSequenceNumber(),
			  packet->GetTimestamp(),
			  origSsrc,
			  origSeq,
			  origTimestamp);

#ifdef MS_RTC_LOGGER_RTP
			packet->logger.Discarded(RTC::RtcLogger::RtpPacket::DiscardReason::SEND_RTP_STREAM_DISCARDED);
#endif
		}

		// Restore packet fields.
		packet->SetSsrc(origSsrc);
		packet->SetSequenceNumber(origSeq);
		packet->SetTimestamp(origTimestamp);
		packet->SetMarker(origMarker);

		// Restore the original payload if needed.
		packet->RestorePayload(PrefersDependencyDescriptor());

		// If the packet was accepted and the info has been stored into
		// the retransmission buffer then we must hand a clone of it over to the
		// stream. Clone it only once only if needed.
		//
		// NOTE: This must happen here, once the packet has been restored above, so
		// that the clone holds the original packet and not the one rewritten for
		// this Consumer (the stream reapplies its own values and payload encoding on
		// every retransmission).
		//
		// For remap Consumers `activeSharedPacket` is a per-call local clone, so
		// the Router's fan-out sharedPacket is not polluted with our wire
		// PT / ext-ids: the clone happens while the packet still carries the
		// egress-remapped values (RevertEgressRewrite runs below).
		if (result.retransmissionBufferItem)
		{
			if (!activeSharedPacket)
			{
				activeSharedPacket = RTC::RTP::PacketUtils::ClonePacket(packet);
			}

			MS_ASSERT(
			  !result.retransmissionBufferItem->sharedPacket,
			  "retransmission buffer item already holds a packet [seq:%" PRIu16 "]",
			  result.retransmissionBufferItem->sequenceNumber);

			result.retransmissionBufferItem->sharedPacket = activeSharedPacket;

			// Along with the packet, the item is given how it was rewritten for this
			// Consumer, so that the stream reapplies the very same rewriting on every
			// retransmission.
			result.retransmissionBufferItem->encoder = std::move(action.encoder);
		}

		// Revert the egress remap on the packet so the next Consumer in the
		// Router fan-out (and any further logic in this Consumer that reads
		// the packet) sees the pristine Router-canonical PT / ext-id view.
		if (doEgressRemap)
		{
			packet->RevertEgressRewrite(egressUndo);
		}

		// If sent packet was the first packet of a key frame, let's send buffered
		// packets belonging to the same key frame that arrived earlier due to
		// packet misorder.
		if (action.sendBufferedPackets)
		{
			// NOTE: Only send buffered packets if the first packet containing the
			// key frame was sent.
			if (result.accepted)
			{
				for (auto& kv : *targetLayerRetransmissionBuffer)
				{
					auto& bufferedSharedPacket = kv.second;
					auto* const bufferedPacket = bufferedSharedPacket.get();

					if (RTC::SeqManager<uint16_t>::IsSeqHigherThan(bufferedPacket->GetSequenceNumber(), origSeq))
					{
						MS_DEBUG_DEV(
						  "sending packet buffered in the target layer retransmission buffer "
						  "[ssrc:%" PRIu32 ", seq:%" PRIu16 ", ts:%" PRIu32
						  "] after sending first packet of the key frame [ssrc:%" PRIu32 ", seq:%" PRIu16
						  ", ts:%" PRIu32 "]",
						  bufferedPacket->GetSsrc(),
						  bufferedPacket->GetSequenceNumber(),
						  bufferedPacket->GetTimestamp(),
						  packet->GetSsrc(),
						  packet->GetSequenceNumber(),
						  packet->GetTimestamp());

						SendRtpPacket(bufferedPacket, bufferedSharedPacket);

						// Be sure that the target layer retransmission buffer has not
						// been emptied as a result of sending this packet. If so, exit
						// the loop.
						if (targetLayerRetransmissionBuffer->empty())
						{
							MS_DEBUG_DEV(
							  "target layer retransmission buffer emptied while iterating "
							  "it, exiting the loop");

							break;
						}
					}
				}
			}

			targetLayerRetransmissionBuffer->clear();
		}
	}

	void Consumer::SetRtcpSentAtUs(int64_t sentAtUs)
	{
		MS_TRACE();

		this->lastRtcpSentAtUs = sentAtUs;
	}

	uint8_t Consumer::GetWorstRemoteFractionLost(uint32_t /*mappedSsrc*/) const
	{
		MS_TRACE();

		if (!IsActive())
		{
			return 0;
		}

		uint8_t worstRemoteFractionLost{ 0 };

		for (const auto& rtpStream : this->rtpStreams)
		{
			const auto fractionLost = rtpStream->GetFractionLost();

			worstRemoteFractionLost = std::max(fractionLost, worstRemoteFractionLost);
		}

		return worstRemoteFractionLost;
	}

	void Consumer::ReceiveRtcpNackPacket(const RTC::RTCP::NackPacket* nackPacket)
	{
		MS_TRACE();

		if (!IsActive())
		{
			return;
		}

		// May emit 'trace' event.
		EmitTraceEventRtcpNackType();

		RTC::RTP::RtpStreamSend* rtpStream;

		if (this->pipe)
		{
			const uint32_t ssrc = nackPacket->GetMediaSsrc();

			rtpStream = this->mapSsrcRtpStream.at(ssrc);
		}
		else
		{
			const auto& [ssrc, firstRtpStream] = *this->mapSsrcRtpStream.begin();

			rtpStream = firstRtpStream;
		}

		rtpStream->ReceiveRtcpNackPacket(nackPacket);
	}

	void Consumer::ReceiveRtcpKeyFrameRequest(
	  RTC::RTCP::AnyPayloadSpecificFeedbackPacket::MessageType messageType, uint32_t ssrc)
	{
		MS_TRACE();

		if (this->kind != RTC::RTP::Media::Kind::VIDEO)
		{
			return;
		}

		switch (messageType)
		{
			case RTC::RTCP::AnyPayloadSpecificFeedbackPacket::MessageType::PLI:
			{
				EmitTraceEventRtcpPliType(ssrc);

				break;
			}

			case RTC::RTCP::AnyPayloadSpecificFeedbackPacket::MessageType::FIR:
			{
				EmitTraceEventRtcpFirType(ssrc);

				break;
			}

			default:;
		}

		auto* const rtpStream = this->mapSsrcRtpStream.at(ssrc);

		rtpStream->ReceiveRtcpKeyFrameRequest(messageType);

		if (IsActive())
		{
			if (this->pipe)
			{
				for (const auto& consumableRtpEncoding : this->consumableRtpEncodings)
				{
					const uint32_t mappedSsrc = consumableRtpEncoding.ssrc;

					this->listener->OnConsumerKeyFrameRequested(this, mappedSsrc);
				}
			}
			else
			{
				this->producerStreamManager->RequestKeyFrameForCurrentSpatialLayer();
			}
		}
	}

	RTC::RTP::RtpStreamSend::ReceiverReportResult Consumer::ReceiveRtcpReportBlock(
	  const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock, int64_t receivedAtUs)
	{
		MS_TRACE();

		auto* const rtpStream = this->mapSsrcRtpStream.at(reportBlock.ssrc);

		return rtpStream->ReceiveRtcpReportBlock(reportBlock, receivedAtUs);
	}

	std::optional<RTC::RTP::RtpStreamSend::Loss> Consumer::ReceiveRtxRtcpReportBlock(
	  const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock)
	{
		MS_TRACE();

		for (const auto& rtpStream : this->rtpStreams)
		{
			if (rtpStream->HasRtx() && rtpStream->GetRtxSsrc() == reportBlock.ssrc)
			{
				return rtpStream->ReceiveRtxRtcpReportBlock(reportBlock);
			}
		}

		return std::nullopt;
	}

	int64_t Consumer::GetTransmissionRate(int64_t nowMs)
	{
		MS_TRACE();

		if (!IsActive())
		{
			return 0;
		}

		int64_t rate{ 0 };

		for (const auto& rtpStream : this->rtpStreams)
		{
			rate += rtpStream->GetBitrate(nowMs);
		}

		return rate;
	}

	std::optional<float> Consumer::GetRttMs() const
	{
		MS_TRACE();

		std::optional<float> rttMs;

		for (const auto& rtpStream : this->rtpStreams)
		{
			const std::optional<float> streamRttMs = rtpStream->GetRttMs();

			if (streamRttMs.has_value() && (!rttMs.has_value() || streamRttMs.value() > rttMs.value()))
			{
				rttMs = streamRttMs;
			}
		}

		return rttMs;
	}

	void Consumer::UserOnTransportConnected()
	{
		MS_TRACE();

		this->producerStreamManager->OnTransportConnected();
	}

	void Consumer::UserOnTransportDisconnected()
	{
		MS_TRACE();

		for (const auto& rtpStream : this->rtpStreams)
		{
			rtpStream->Pause();
		}

		for (auto& kv : this->mapRtpStreamTargetLayerRetransmissionBuffer)
		{
			auto& targetLayerRetransmissionBuffer = kv.second;

			targetLayerRetransmissionBuffer.clear();
		}

		this->producerStreamManager->OnTransportDisconnected();
	}

	void Consumer::UserOnPaused()
	{
		MS_TRACE();

		for (const auto& rtpStream : this->rtpStreams)
		{
			rtpStream->Pause();
		}

		for (auto& kv : this->mapRtpStreamTargetLayerRetransmissionBuffer)
		{
			auto& targetLayerRetransmissionBuffer = kv.second;

			targetLayerRetransmissionBuffer.clear();
		}

		this->producerStreamManager->OnPaused();
	}

	void Consumer::UserOnResumed()
	{
		MS_TRACE();

		this->producerStreamManager->OnResumed();
	}

	void Consumer::CreateRtpStreams()
	{
		MS_TRACE();

		// NOTE: For non-pipe consumers, all spatial layers are multiplexed through
		// a single RtpStreamSend (encodings[0]). Pipe consumers need one stream per
		// encoding. Here we know that SSRCs in Consumer's rtpParameters must be the
		// same as in the given consumableRtpEncodings.
		const size_t numStreams = this->pipe ? this->rtpParameters.encodings.size() : 1;

		for (size_t idx{ 0 }; idx < numStreams; ++idx)
		{
			// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
			const auto& encoding         = this->rtpParameters.encodings[idx];
			const auto* const mediaCodec = this->rtpParameters.GetCodecForEncoding(encoding);

			// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
			const auto& consumableEncoding = this->consumableRtpEncodings[idx];

			MS_DEBUG_TAG(
			  rtp, "[ssrc:%" PRIu32 ", payloadType:%" PRIu8 "]", encoding.ssrc, mediaCodec->payloadType);

			// Set stream params.
			RTC::RTP::RtpStream::Params params{ .encodingIdx    = idx,
			                                    .ssrc           = encoding.ssrc,
			                                    .payloadType    = mediaCodec->payloadType,
			                                    .mimeType       = mediaCodec->mimeType,
			                                    .clockRate      = mediaCodec->clockRate,
			                                    .cname          = this->rtpParameters.rtcp.cname,
			                                    .spatialLayers  = encoding.spatialLayers,
			                                    .temporalLayers = encoding.temporalLayers };

			// Check in band FEC in codec parameters.
			if (mediaCodec->parameters.HasInteger("useinbandfec") && mediaCodec->parameters.GetInteger("useinbandfec") == 1)
			{
				MS_DEBUG_TAG(rtp, "in band FEC enabled");

				params.useInBandFec = true;
			}

			// Check DTX in codec parameters.
			if (mediaCodec->parameters.HasInteger("usedtx") && mediaCodec->parameters.GetInteger("usedtx") == 1)
			{
				MS_DEBUG_TAG(rtp, "DTX enabled");

				params.useDtx = true;
			}

			// Check DTX in the encoding.
			if (encoding.dtx)
			{
				MS_DEBUG_TAG(rtp, "DTX enabled");

				params.useDtx = true;
			}

			for (const auto& fb : mediaCodec->rtcpFeedback)
			{
				if (!params.useNack && fb.type == "nack" && fb.parameter.empty())
				{
					MS_DEBUG_2TAGS(rtp, rtcp, "NACK supported");

					params.useNack = true;
				}
				else if (!params.usePli && fb.type == "nack" && fb.parameter == "pli")
				{
					MS_DEBUG_2TAGS(rtp, rtcp, "PLI supported");

					params.usePli = true;
				}
				else if (!params.useFir && fb.type == "ccm" && fb.parameter == "fir")
				{
					MS_DEBUG_2TAGS(rtp, rtcp, "FIR supported");

					params.useFir = true;
				}
			}

			auto rtpStreamUniquePtr = std::make_unique<RTC::RTP::RtpStreamSend>(
			  this, this->shared, params, this->rtpParameters.mid);

			auto* const rtpStream = rtpStreamUniquePtr.get();

			// If the Consumer is paused, tell the RtpStreamSend.
			if (IsPaused() || IsProducerPaused())
			{
				rtpStream->Pause();
			}

			const auto* const rtxCodec = this->rtpParameters.GetRtxCodecForEncoding(encoding);

			if (rtxCodec && encoding.hasRtx)
			{
				rtpStream->SetRtx(rtxCodec->payloadType, encoding.rtx.ssrc);
			}

			this->rtpStreams.push_back(std::move(rtpStreamUniquePtr));
			this->mapMappedSsrcSsrc[consumableEncoding.ssrc] = encoding.ssrc;
			this->mapSsrcRtpStream[encoding.ssrc]            = rtpStream;

			// Let's choose an initial output seq number between 1000 and 32768 to avoid
			// libsrtp bug:
			// https://github.com/versatica/mediasoup/issues/1437
			const auto initialOutputSeq =
			  Utils::Crypto::GetRandomUInt<uint16_t>(1000, std::numeric_limits<uint16_t>::max() / 2);

			this->mapRtpStreamRtpSeqManager[rtpStream] = RTC::SeqManager<uint16_t>(initialOutputSeq);

			this->mapRtpStreamTargetLayerRetransmissionBuffer[rtpStream];
		}
	}

	void Consumer::EmitScore() const
	{
		MS_TRACE();

		// Pipe consumers never emit score events: score is always a constant 10/10.
		if (this->pipe)
		{
			return;
		}

		const auto scoreOffset = FillBufferScore(this->shared->GetChannelNotifier()->GetBufferBuilder());
		const auto notificationOffset = FBS::Consumer::CreateScoreNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(), scoreOffset);

		this->shared->GetChannelNotifier()->Emit(
		  this->id,
		  FBS::Notification::Event::CONSUMER_SCORE,
		  FBS::Notification::Body::Consumer_ScoreNotification,
		  notificationOffset);
	}

	void Consumer::EmitLayersChange() const
	{
		MS_TRACE();

		MS_DEBUG_DEV(
		  "current layers changed to [spatial:%" PRIi16 ", temporal:%" PRIi16 ", consumerId:%s]",
		  this->producerStreamManager->GetCurrentSpatialLayer(),
		  this->producerStreamManager->GetCurrentTemporalLayer(),
		  this->id.c_str());

		flatbuffers::Offset<FBS::Consumer::ConsumerLayers> layersOffset;

		if (this->producerStreamManager->GetCurrentSpatialLayer() >= 0)
		{
			layersOffset = FBS::Consumer::CreateConsumerLayers(
			  this->shared->GetChannelNotifier()->GetBufferBuilder(),
			  static_cast<uint8_t>(this->producerStreamManager->GetCurrentSpatialLayer()),
			  static_cast<uint8_t>(this->producerStreamManager->GetCurrentTemporalLayer()));
		}

		const auto notificationOffset = FBS::Consumer::CreateLayersChangeNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(), layersOffset);

		this->shared->GetChannelNotifier()->Emit(
		  this->id,
		  FBS::Notification::Event::CONSUMER_LAYERS_CHANGE,
		  FBS::Notification::Body::Consumer_LayersChangeNotification,
		  notificationOffset);
	}

	void Consumer::EmitTraceEventRtpAndKeyFrameTypes(const RTC::RTP::Packet* packet, bool isRtx) const
	{
		MS_TRACE();

		if (this->traceEventTypes.keyframe && packet->IsKeyFrame())
		{
			const auto rtpPacketDump =
			  packet->FillBuffer(this->shared->GetChannelNotifier()->GetBufferBuilder());
			const auto traceInfo = FBS::Consumer::CreateKeyFrameTraceInfo(
			  this->shared->GetChannelNotifier()->GetBufferBuilder(), rtpPacketDump, isRtx);
			const auto notification = FBS::Consumer::CreateTraceNotification(
			  this->shared->GetChannelNotifier()->GetBufferBuilder(),
			  FBS::Consumer::TraceEventType::KEYFRAME,
			  static_cast<uint64_t>(this->shared->GetTimeMs()),
			  FBS::Common::TraceDirection::DIRECTION_OUT,
			  FBS::Consumer::TraceInfo::KeyFrameTraceInfo,
			  traceInfo.Union());

			EmitTraceEvent(notification);
		}
		else if (this->traceEventTypes.rtp)
		{
			const auto rtpPacketDump =
			  packet->FillBuffer(this->shared->GetChannelNotifier()->GetBufferBuilder());
			const auto traceInfo = FBS::Consumer::CreateRtpTraceInfo(
			  this->shared->GetChannelNotifier()->GetBufferBuilder(), rtpPacketDump, isRtx);
			const auto notification = FBS::Consumer::CreateTraceNotification(
			  this->shared->GetChannelNotifier()->GetBufferBuilder(),
			  FBS::Consumer::TraceEventType::RTP,
			  static_cast<uint64_t>(this->shared->GetTimeMs()),
			  FBS::Common::TraceDirection::DIRECTION_OUT,
			  FBS::Consumer::TraceInfo::RtpTraceInfo,
			  traceInfo.Union());

			EmitTraceEvent(notification);
		}
	}

	void Consumer::EmitTraceEventRtcpPliType(uint32_t ssrc) const
	{
		MS_TRACE();

		if (!this->traceEventTypes.pli)
		{
			return;
		}

		const auto traceInfo = FBS::Consumer::CreatePliTraceInfo(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(), ssrc);
		const auto notification = FBS::Consumer::CreateTraceNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(),
		  FBS::Consumer::TraceEventType::PLI,
		  static_cast<uint64_t>(this->shared->GetTimeMs()),
		  FBS::Common::TraceDirection::DIRECTION_IN,
		  FBS::Consumer::TraceInfo::PliTraceInfo,
		  traceInfo.Union());

		EmitTraceEvent(notification);
	}

	void Consumer::EmitTraceEventRtcpFirType(uint32_t ssrc) const
	{
		MS_TRACE();

		if (!this->traceEventTypes.fir)
		{
			return;
		}

		const auto traceInfo = FBS::Consumer::CreateFirTraceInfo(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(), ssrc);
		const auto notification = FBS::Consumer::CreateTraceNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(),
		  FBS::Consumer::TraceEventType::FIR,
		  static_cast<uint64_t>(this->shared->GetTimeMs()),
		  FBS::Common::TraceDirection::DIRECTION_IN,
		  FBS::Consumer::TraceInfo::FirTraceInfo,
		  traceInfo.Union());

		EmitTraceEvent(notification);
	}

	void Consumer::EmitTraceEventRtcpNackType() const
	{
		MS_TRACE();

		if (!this->traceEventTypes.nack)
		{
			return;
		}

		const auto notification = FBS::Consumer::CreateTraceNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(),
		  FBS::Consumer::TraceEventType::NACK,
		  static_cast<uint64_t>(this->shared->GetTimeMs()),
		  FBS::Common::TraceDirection::DIRECTION_IN);

		EmitTraceEvent(notification);
	}

	void Consumer::EmitTraceEvent(
	  const flatbuffers::Offset<FBS::Consumer::TraceNotification>& notification) const
	{
		MS_TRACE();

		this->shared->GetChannelNotifier()->Emit(
		  this->id,
		  FBS::Notification::Event::CONSUMER_TRACE,
		  FBS::Notification::Body::Consumer_TraceNotification,
		  notification);
	}

	void Consumer::OnRtpStreamScore(
	  RTC::RTP::RtpStream* /*rtpStream*/, uint8_t /*score*/, uint8_t /*previousScore*/)
	{
		MS_TRACE();

		// Emit the score event.
		EmitScore();
	}

	void Consumer::OnRtpStreamRetransmitRtpPacket(
	  RTC::RTP::RtpStreamSend* rtpStream, RTC::RTP::Packet* packet)
	{
		MS_TRACE();

		this->listener->OnConsumerRetransmitRtpPacket(this, packet);

		// May emit 'trace' event.
		EmitTraceEventRtpAndKeyFrameTypes(packet, rtpStream->HasRtx());
	}

	/* ProducerStreamManager::Listener methods. */

	void Consumer::OnProducerStreamManagerKeyFrameRequested(uint32_t mappedSsrc)
	{
		MS_TRACE();

		this->listener->OnConsumerKeyFrameRequested(this, mappedSsrc);
	}

	void Consumer::OnProducerStreamManagerNeedBitrateChange()
	{
		MS_TRACE();

		this->listener->OnConsumerNeedBitrateChange(this);
	}

	void Consumer::OnProducerStreamManagerLayersChanged()
	{
		MS_TRACE();

		EmitLayersChange();
	}

	void Consumer::OnProducerStreamManagerClearRetransmissionBuffer()
	{
		MS_TRACE();

		for (auto& kv : this->mapRtpStreamTargetLayerRetransmissionBuffer)
		{
			auto& targetLayerRetransmissionBuffer = kv.second;

			targetLayerRetransmissionBuffer.clear();
		}
	}

	void Consumer::OnProducerStreamManagerScore()
	{
		MS_TRACE();

		EmitScore();
	}
} // namespace RTC
