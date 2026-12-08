#define MS_CLASS "RTC::Producer"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/Producer.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "RTC/Consts.hpp"
#include "RTC/RTCP/packet/AnyPayloadSpecificFeedbackPacket.hpp"
#include "RTC/RTCP/packet/AnyTransportLayerFeedbackPacket.hpp"
#include "RTC/RTP/Codecs/RED.hpp"
#include "RTC/RTP/Codecs/Tools.hpp"
#ifdef MS_RTC_LOGGER_RTP
#include "RTC/RtcLogger/RtpPacket.hpp"
#endif
#include <cstring> // std::memcpy(), std::memset()

namespace RTC
{
	/* Static. */

	static constexpr size_t ProducerSendBufferSize{ 65536 };
	static constexpr int64_t SendNackDelayMs{ 10 };
	static thread_local uint8_t ProducerSendBuffer[ProducerSendBufferSize];
	static thread_local uint8_t RtpExtensionsBuffer[4096];
	static thread_local std::vector<RTC::RTP::Packet::Extension> RtpExtensions;

	/* Instance methods. */

	Producer::Producer(
	  SharedInterface* shared,
	  const std::string& id,
	  RTC::Producer::Listener* listener,
	  uint32_t rtcpSsrc,
	  const FBS::Transport::ProduceRequest* data)
	  : id(id),
	    shared(shared),
	    listener(listener),
	    rtcpSsrc(rtcpSsrc),
	    keyFrameRequestManager(
	      static_cast<RTC::RTP::Media::Kind>(data->kind()) == RTC::RTP::Media::Kind::VIDEO
	        ? std::make_unique<RTC::KeyFrameRequestManager>(this, shared, data->keyFrameRequestDelay())
					: nullptr),
	    kind(static_cast<RTC::RTP::Media::Kind>(data->kind())),
	    // This may throw.
	    rtpParameters(data->rtpParameters()),
	    paused(data->paused()),
	    enableMediasoupPacketIdHeaderExtension(data->enableMediasoupPacketIdHeaderExtension()),
	    maxRtcpIntervalMs(
	      this->kind == RTC::RTP::Media::Kind::AUDIO ? RTC::Consts::MaxAudioRtcpIntervalMs
				                                           : RTC::Consts::MaxVideoRtcpIntervalMs)
	{
		MS_TRACE();

		// Evaluate type.
		const auto type = RTC::RTP::RtpParameters::GetType(this->rtpParameters);

		if (!type.has_value())
		{
			MS_THROW_TYPE_ERROR("invalid RTP parameters");
		}

		this->type = type.value();

		// Reserve a slot in `rtpStreamByEncodingIdx` and `rtpStreamScores` vectors
		// for each RTP stream.
		this->rtpStreamByEncodingIdx.resize(this->rtpParameters.encodings.size(), nullptr);
		this->rtpStreamScores.resize(this->rtpParameters.encodings.size(), 0);

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		const auto& encoding         = this->rtpParameters.encodings[0];
		const auto* const mediaCodec = this->rtpParameters.GetCodecForEncoding(encoding);

		if (!RTC::RTP::Codecs::Tools::IsValidTypeForCodec(this->type, mediaCodec->mimeType))
		{
			MS_THROW_TYPE_ERROR(
			  "%s codec not supported for %s",
			  mediaCodec->mimeType.ToString().c_str(),
			  RTC::RTP::RtpParameters::GetTypeString(this->type).c_str());
		}

		for (const auto& codec : *data->rtpMapping()->codecs())
		{
			this->rtpMapping.codecs[codec->payloadType()] = codec->mappedPayloadType();
		}

		const auto* const encodings = data->rtpMapping()->encodings();

		this->rtpMapping.encodings.reserve(encodings->size());

		for (const auto& encoding : *encodings)
		{
			this->rtpMapping.encodings.emplace_back();

			auto& encodingMapping = this->rtpMapping.encodings.back();

			encodingMapping.ssrc = encoding->ssrc();

			// `rid` is optional.
			const bool hasRid =
			  flatbuffers::IsFieldPresent(encoding, FBS::RtpParameters::EncodingMapping::VT_RID);

			if (hasRid)
			{
				encodingMapping.rid = encoding->rid()->str();
			}

			// However `ssrc` or `rid` must be present (if more than 1 encoding).
			if (encodings->size() > 1 && !encoding->ssrc().has_value() && !hasRid)
			{
				MS_THROW_TYPE_ERROR("wrong entry in rtpMapping.encodings (missing ssrc or rid)");
			}

			// If there is no `mid` and a single encoding, `ssrc` or `rid` must be present.
			if (this->rtpParameters.mid.empty() && encodings->size() == 1 && !encoding->ssrc().has_value() && !hasRid)
			{
				MS_THROW_TYPE_ERROR(
				  "wrong entry in rtpMapping.encodings (missing ssrc or rid, or rtpParameters.mid)");
			}

			// `mappedSsrc` is mandatory.
			if (!encoding->mappedSsrc())
			{
				MS_THROW_TYPE_ERROR("wrong entry in rtpMapping.encodings (missing mappedSsrc)");
			}

			encodingMapping.mappedSsrc = encoding->mappedSsrc();
		}

		// The number of encodings in rtpParameters must match the number of encodings
		// in rtpMapping.
		if (this->rtpParameters.encodings.size() != this->rtpMapping.encodings.size())
		{
			MS_THROW_TYPE_ERROR("rtpParameters.encodings size does not match rtpMapping.encodings size");
		}

		// Look for a RED codec.
		for (const auto& codec : this->rtpParameters.codecs)
		{
			if (codec.mimeType.subtype != RTC::RTP::RtpCodecMimeType::Subtype::RED)
			{
				continue;
			}

			const auto it = this->rtpMapping.codecs.find(codec.payloadType);

			if (it == this->rtpMapping.codecs.end())
			{
				MS_THROW_TYPE_ERROR("RED codec payload type not present in rtpMapping.codecs");
			}

			this->redPayloadType       = codec.payloadType;
			this->mappedRedPayloadType = it->second;

			break;
		}

		// Fill RTP header extension ids.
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

		// NOTE: This may throw.
		this->shared->GetChannelMessageRegistrator()->RegisterHandler(
		  this->id,
		  /*channelRequestHandler*/ this,
		  /*channelNotificationHandler*/ this);
	}

	Producer::~Producer()
	{
		MS_TRACE();

		this->shared->GetChannelMessageRegistrator()->UnregisterHandler(this->id);
	}

	flatbuffers::Offset<FBS::Producer::DumpResponse> Producer::FillBuffer(
	  flatbuffers::FlatBufferBuilder& builder) const
	{
		MS_TRACE();

		// Add rtpParameters.
		const auto rtpParameters = this->rtpParameters.FillBuffer(builder);

		// Add rtpMapping.codecs.
		std::vector<flatbuffers::Offset<FBS::RtpParameters::CodecMapping>> codecs;

		for (const auto& [payloadType, mappedPayloadType] : this->rtpMapping.codecs)
		{
			codecs.emplace_back(
			  FBS::RtpParameters::CreateCodecMapping(builder, payloadType, mappedPayloadType));
		}

		// Add rtpMapping.encodings.
		std::vector<flatbuffers::Offset<FBS::RtpParameters::EncodingMapping>> encodings;

		encodings.reserve(this->rtpMapping.encodings.size());

		for (const auto& encodingMapping : this->rtpMapping.encodings)
		{
			encodings.emplace_back(
			  FBS::RtpParameters::CreateEncodingMappingDirect(
			    builder,
			    encodingMapping.rid.empty() ? nullptr : encodingMapping.rid.c_str(),
			    encodingMapping.ssrc,
			    encodingMapping.mappedSsrc));
		}

		// Build rtpMapping.
		const auto rtpMapping = FBS::RtpParameters::CreateRtpMappingDirect(
		  builder, std::addressof(codecs), std::addressof(encodings));

		// Add rtpStreams.
		std::vector<flatbuffers::Offset<FBS::RtpStream::Dump>> rtpStreams;

		for (const auto* rtpStream : this->rtpStreamByEncodingIdx)
		{
			if (!rtpStream)
			{
				continue;
			}

			rtpStreams.emplace_back(rtpStream->FillBuffer(builder));
		}

		// Add traceEventTypes.
		std::vector<FBS::Producer::TraceEventType> traceEventTypes;

		if (this->traceEventTypes.rtp)
		{
			traceEventTypes.emplace_back(FBS::Producer::TraceEventType::RTP);
		}
		if (this->traceEventTypes.keyframe)
		{
			traceEventTypes.emplace_back(FBS::Producer::TraceEventType::KEYFRAME);
		}
		if (this->traceEventTypes.nack)
		{
			traceEventTypes.emplace_back(FBS::Producer::TraceEventType::NACK);
		}
		if (this->traceEventTypes.pli)
		{
			traceEventTypes.emplace_back(FBS::Producer::TraceEventType::PLI);
		}
		if (this->traceEventTypes.fir)
		{
			traceEventTypes.emplace_back(FBS::Producer::TraceEventType::FIR);
		}
		if (this->traceEventTypes.sr)
		{
			traceEventTypes.emplace_back(FBS::Producer::TraceEventType::SR);
		}

		return FBS::Producer::CreateDumpResponseDirect(
		  builder,
		  this->id.c_str(),
		  this->kind == RTC::RTP::Media::Kind::AUDIO ? FBS::RtpParameters::MediaKind::AUDIO
			                                           : FBS::RtpParameters::MediaKind::VIDEO,
		  RTC::RTP::RtpParameters::TypeToFbs(this->type),
		  rtpParameters,
		  rtpMapping,
		  std::addressof(rtpStreams),
		  std::addressof(traceEventTypes),
		  this->paused);
	}

	flatbuffers::Offset<FBS::Producer::GetStatsResponse> Producer::FillBufferStats(
	  flatbuffers::FlatBufferBuilder& builder)
	{
		MS_TRACE();

		std::vector<flatbuffers::Offset<FBS::RtpStream::Stats>> rtpStreams;

		for (auto* const rtpStream : this->rtpStreamByEncodingIdx)
		{
			if (!rtpStream)
			{
				continue;
			}

			rtpStreams.emplace_back(rtpStream->FillBufferStats(builder));
		}

		return FBS::Producer::CreateGetStatsResponseDirect(builder, std::addressof(rtpStreams));
	}

	void Producer::HandleRequest(Channel::ChannelRequest* request)
	{
		MS_TRACE();

		switch (request->method)
		{
			case Channel::ChannelRequest::Method::PRODUCER_DUMP:
			{
				const auto dumpOffset = FillBuffer(request->GetBufferBuilder());

				request->Accept(FBS::Response::Body::Producer_DumpResponse, dumpOffset);

				break;
			}

			case Channel::ChannelRequest::Method::PRODUCER_GET_STATS:
			{
				const auto responseOffset = FillBufferStats(request->GetBufferBuilder());

				request->Accept(FBS::Response::Body::Producer_GetStatsResponse, responseOffset);

				break;
			}

			case Channel::ChannelRequest::Method::PRODUCER_PAUSE:
			{
				if (this->paused)
				{
					request->Accept();

					break;
				}

				// Pause all streams.
				for (const auto& [ssrc, rtpStream] : this->mapSsrcRtpStream)
				{
					rtpStream->Pause();
				}

				this->paused = true;

				MS_DEBUG_DEV("Producer paused [producerId:%s]", this->id.c_str());

				this->listener->OnProducerPaused(this);

				request->Accept();

				break;
			}

			case Channel::ChannelRequest::Method::PRODUCER_RESUME:
			{
				if (!this->paused)
				{
					request->Accept();

					break;
				}

				// Resume all streams.
				for (const auto& [ssrc, rtpStream] : this->mapSsrcRtpStream)
				{
					rtpStream->Resume();
				}

				this->paused = false;

				MS_DEBUG_DEV("Producer resumed [producerId:%s]", this->id.c_str());

				this->listener->OnProducerResumed(this);

				if (this->keyFrameRequestManager)
				{
					MS_DEBUG_2TAGS(rtcp, rtx, "requesting forced key frame(s) after resumed");

					// Request a key frame for all streams.
					for (const auto& [ssrc, rtpStream] : this->mapSsrcRtpStream)
					{
						this->keyFrameRequestManager->ForceKeyFrameNeeded(ssrc);
					}
				}

				request->Accept();

				break;
			}

			case Channel::ChannelRequest::Method::PRODUCER_ENABLE_TRACE_EVENT:
			{
				const auto* const body = request->data->body_as<FBS::Producer::EnableTraceEventRequest>();

				// Reset `traceEventTypes`.
				TraceEventTypes newTraceEventTypes;

				for (const auto& type : *body->events())
				{
					switch (type)
					{
						case FBS::Producer::TraceEventType::KEYFRAME:
						{
							newTraceEventTypes.keyframe = true;

							break;
						}
						case FBS::Producer::TraceEventType::FIR:
						{
							newTraceEventTypes.fir = true;

							break;
						}
						case FBS::Producer::TraceEventType::NACK:
						{
							newTraceEventTypes.nack = true;

							break;
						}
						case FBS::Producer::TraceEventType::PLI:
						{
							newTraceEventTypes.pli = true;

							break;
						}
						case FBS::Producer::TraceEventType::RTP:
						{
							newTraceEventTypes.rtp = true;

							break;
						}
						case FBS::Producer::TraceEventType::SR:
						{
							newTraceEventTypes.sr = true;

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

	void Producer::HandleNotification(Channel::ChannelNotification* notification)
	{
		MS_TRACE();

		// NOTE: We want a switch here, as in every other notification handler.
		// NOLINTNEXTLINE(readability-trivial-switch)
		switch (notification->data->event())
		{
			case Channel::ChannelNotification::Event::PRODUCER_SEND:
			{
				const auto* const body = notification->data->body_as<FBS::Producer::SendNotification>();
				const size_t len       = body->data()->size();

				// Increase receive transmission.
				this->listener->OnProducerReceiveData(this, len);

				if (len > RTC::Consts::IncomingRtpPacketMaxSize)
				{
					MS_WARN_TAG(
					  rtp,
					  "ignoring RTP packet exceeding maximum size [len:%zu, max len:%zu]",
					  len,
					  RTC::Consts::IncomingRtpPacketMaxSize);

					break;
				}

				// Copy the received packet into this buffer so it can be expanded later.
				std::memcpy(ProducerSendBuffer, body->data()->data(), len);

				const std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Parse(
					ProducerSendBuffer, len, ProducerSendBufferSize) };

				if (!packet)
				{
					MS_WARN_TAG(rtp, "received data is not a valid RTP packet");

					break;
				}

				// Pass the packet to the parent transport.
				this->listener->OnProducerReceiveRtpPacket(this, packet.get(), notification->receivedAtUs);

				break;
			}

			default:
			{
				MS_ERROR("unknown event '%s'", notification->eventCStr);
			}
		}
	}

	bool Producer::SupportsTransportCc() const
	{
		MS_TRACE();

		return this->rtpExtensionMapping.transportWideCc01 != 0 &&
		       std::ranges::any_of(
		         this->rtpParameters.codecs,
		         [](const RTC::RTP::RtpCodecParameters& codec)
		         {
			         return codec.HasRtcpFeedbackType("transport-cc");
		         });
	}

	bool Producer::SupportsRemb() const
	{
		MS_TRACE();

		return this->rtpExtensionMapping.absSendTime != 0 &&
		       std::ranges::any_of(
		         this->rtpParameters.codecs,
		         [](const RTC::RTP::RtpCodecParameters& codec)
		         {
			         return codec.HasRtcpFeedbackType("goog-remb");
		         });
	}

	Producer::ReceiveRtpPacketResult Producer::ReceiveRtpPacket(
	  RTC::RTP::Packet* packet, int64_t receivedAtUs)
	{
		MS_TRACE();

#ifdef MS_RTC_LOGGER_RTP
		packet->logger.producerId = this->id;
#endif

		// Reset current packet.
		this->currentRtpPacket = nullptr;

		// Count number of RTP streams.
		const size_t numRtpStreamsBefore = this->mapSsrcRtpStream.size();

		auto* const rtpStream = GetRtpStream(packet);

		if (!rtpStream)
		{
			MS_WARN_TAG(rtp, "no stream found for received packet [ssrc:%" PRIu32 "]", packet->GetSsrc());

#ifdef MS_RTC_LOGGER_RTP
			packet->logger.Discarded(RTC::RtcLogger::RtpPacket::DiscardReason::RECV_RTP_STREAM_NOT_FOUND);
#endif

			return ReceiveRtpPacketResult::STREAM_NOT_FOUND;
		}

		const ReceiveRtpPacketResult result = packet->GetSsrc() == rtpStream->GetSsrc()
		                                        ? ReceiveRtpPacketResult::MEDIA
		                                        : ReceiveRtpPacketResult::RETRANSMISSION;
		const bool isRtx                    = result == ReceiveRtpPacketResult::RETRANSMISSION;

		// Highest RTP timestamp of the stream before this packet is processed, so that it
		// can be told afterwards whether this packet made it change.
		const auto previousMaxPacketTs = rtpStream->GetMaxPacketTs();

		// Media packet.
		if (packet->GetSsrc() == rtpStream->GetSsrc())
		{
			// Process the packet.
			if (!rtpStream->ReceivePacket(packet, receivedAtUs))
			{
				// May have to announce a new RTP stream to the listener.
				if (this->mapSsrcRtpStream.size() > numRtpStreamsBefore)
				{
					// Request a key frame for this stream since its first packet is lost,
					// even if it was a key frame.
					if (this->keyFrameRequestManager && !this->paused)
					{
						this->keyFrameRequestManager->ForceKeyFrameNeeded(packet->GetSsrc());
					}

					NotifyNewRtpStream(rtpStream);
				}

#ifdef MS_RTC_LOGGER_RTP
				packet->logger.Discarded(RTC::RtcLogger::RtpPacket::DiscardReason::RECV_RTP_STREAM_DISCARDED);
#endif

				return result;
			}
		}
		// RTX packet.
		else if (packet->GetSsrc() == rtpStream->GetRtxSsrc())
		{
			// Process the packet.
			if (!rtpStream->ReceiveRtxPacket(packet, receivedAtUs))
			{
#ifdef MS_RTC_LOGGER_RTP
				packet->logger.Discarded(
				  RTC::RtcLogger::RtpPacket::DiscardReason::RECV_RTP_RTX_STREAM_DISCARDED);
#endif

				return result;
			}
		}
		// Should not happen.
		else
		{
			MS_ABORT("found stream does not match received packet");
		}

		if (packet->IsKeyFrame())
		{
			MS_DEBUG_TAG(
			  rtp,
			  "key frame received [ssrc:%" PRIu32 ", seq:%" PRIu16 "]",
			  packet->GetSsrc(),
			  packet->GetSequenceNumber());

			// Tell the `keyFrameRequestManager`.
			if (this->keyFrameRequestManager)
			{
				this->keyFrameRequestManager->KeyFrameReceived(packet->GetSsrc());
			}
		}

		// May have to announce a new RTP stream to the listener.
		if (this->mapSsrcRtpStream.size() > numRtpStreamsBefore)
		{
			// Request a key frame for this stream since we may have lost the first packets
			// (do not do it if this is a key frame).
			if (this->keyFrameRequestManager && !this->paused && !packet->IsKeyFrame())
			{
				this->keyFrameRequestManager->ForceKeyFrameNeeded(packet->GetSsrc());
			}

			// Update current packet.
			this->currentRtpPacket = packet;

			NotifyNewRtpStream(rtpStream);

			// Reset current packet.
			this->currentRtpPacket = nullptr;
		}

		// If paused stop here.
		if (this->paused)
		{
			return result;
		}

		// May emit 'trace' event.
		EmitTraceEventRtpAndKeyFrameTypes(packet, isRtx);

		// Mangle the packet before providing the listener with it.
		if (!MangleRtpPacket(packet, rtpStream))
		{
			return result;
		}

		// Discard the packet if, once RTX encoded and protected with SRTP, it could
		// be larger than what the receiver accepts.
		if (packet->GetLength() + RTC::Consts::RtxOverhead + RTC::Consts::SrtpMaxOverhead > RTC::Consts::OutgoingRtpPacketMaxSize)
		{
			MS_WARN_TAG(
			  rtp,
			  "discarding RTP packet that would exceed maximum size once sent [ssrc:%" PRIu32
			  ", seq:%" PRIu16 ", len:%zu, max len:%zu]",
			  packet->GetSsrc(),
			  packet->GetSequenceNumber(),
			  packet->GetLength() + RTC::Consts::RtxOverhead + RTC::Consts::SrtpMaxOverhead,
			  RTC::Consts::OutgoingRtpPacketMaxSize);

			return result;
		}

		// Post-process the packet.
		PostProcessRtpPacket(
		  packet,
		  rtpStream,
		  /*maxPacketTsChanged*/ rtpStream->GetMaxPacketTs() != previousMaxPacketTs);

		this->listener->OnProducerRtpPacketReceived(this, packet);

		return result;
	}

	void Producer::ReceiveRtcpSenderReportPacket(
	  const RTC::RTCP::SenderReportPacket* senderReportPacket, int64_t receivedAtUs)
	{
		MS_TRACE();

		const uint32_t ssrc = senderReportPacket->GetSsrc();
		const auto it       = this->mapSsrcRtpStream.find(ssrc);

		if (it != this->mapSsrcRtpStream.end())
		{
			auto* const rtpStream = it->second.get();
			const bool first      = !rtpStream->GetSenderReportMapping().has_value();

			rtpStream->ReceiveRtcpSenderReportPacket(senderReportPacket, receivedAtUs);

			this->listener->OnProducerRtcpSenderReport(this, rtpStream, first);

			EmitTraceEventRtcpSenderReportType(senderReportPacket);

			return;
		}

		// If not found, check with RTX.
		const auto it2 = this->mapRtxSsrcRtpStream.find(ssrc);

		if (it2 != this->mapRtxSsrcRtpStream.end())
		{
			auto* const rtpStream = it2->second;

			rtpStream->ReceiveRtxRtcpSenderReportPacket(senderReportPacket, receivedAtUs);

			return;
		}

		MS_DEBUG_TAG(rtcp, "RtpStream not found [ssrc:%" PRIu32 "]", ssrc);
	}

	void Producer::ReceiveRtcpBye(uint32_t ssrc)
	{
		MS_TRACE();

		const auto it = this->mapSsrcRtpStream.find(ssrc);

		if (it != this->mapSsrcRtpStream.end())
		{
			auto* const rtpStream = it->second.get();

			rtpStream->ReceiveRtcpBye();

			return;
		}

		// If not found, check with RTX.
		const auto it2 = this->mapRtxSsrcRtpStream.find(ssrc);

		if (it2 != this->mapRtxSsrcRtpStream.end())
		{
			auto* const rtpStream = it2->second;

			rtpStream->ReceiveRtxRtcpBye();

			return;
		}

		MS_DEBUG_TAG(rtcp, "RtpStream not found [ssrc:%" PRIu32 "]", ssrc);
	}

	std::optional<float> Producer::ReceiveRtcpDlrrSubBlock(
	  uint32_t ssrc, const RTC::RTCP::DlrrExtendedReport::SubBlock& subBlock, int64_t receivedAtUs)
	{
		MS_TRACE();

		const auto it = this->mapSsrcRtpStream.find(ssrc);

		if (it == this->mapSsrcRtpStream.end())
		{
			MS_WARN_TAG(rtcp, "RtpStream not found [ssrc:%" PRIu32 "]", ssrc);

			return std::nullopt;
		}

		auto* const rtpStream = it->second.get();

		return rtpStream->ReceiveRtcpDlrrSubBlock(subBlock, receivedAtUs);
	}

	void Producer::UpdateRttMs(int64_t rttMs)
	{
		MS_TRACE();

		for (const auto& [ssrc, rtpStream] : this->mapSsrcRtpStream)
		{
			rtpStream->UpdateRttMs(rttMs);
		}
	}

	void Producer::SetRtcpSentAtUs(int64_t sentAtUs)
	{
		MS_TRACE();

		this->lastRtcpSentAtUs = sentAtUs;
	}

	void Producer::RequestKeyFrame(uint32_t mappedSsrc)
	{
		MS_TRACE();

		if (!this->keyFrameRequestManager || this->paused)
		{
			return;
		}

		const auto it = this->mapMappedSsrcSsrc.find(mappedSsrc);

		if (it == this->mapMappedSsrcSsrc.end())
		{
			MS_DEBUG_2TAGS(rtcp, rtx, "given mappedSsrc not found, ignoring");

			return;
		}

		const auto ssrc = it->second;

		// If the current RTP packet is a key frame for the given mapped SSRC do
		// nothing since we are gonna provide Consumers with the requested key frame
		// right now.
		//
		// NOTE: We know that this may only happen before calling `MangleRtpPacket()`
		// so the SSRC of the packet is still the original one and not the mapped one.
		if (
		  this->currentRtpPacket && this->currentRtpPacket->GetSsrc() == ssrc &&
		  this->currentRtpPacket->IsKeyFrame())
		{
			return;
		}

		this->keyFrameRequestManager->KeyFrameNeeded(ssrc);
	}

	RTC::RTP::RtpStreamRecv* Producer::GetRtpStream(const RTC::RTP::Packet* packet)
	{
		MS_TRACE();

		const uint32_t ssrc       = packet->GetSsrc();
		const uint8_t payloadType = packet->GetPayloadType();

		// If stream found in media ssrcs map, return it.
		{
			const auto it = this->mapSsrcRtpStream.find(ssrc);

			if (it != this->mapSsrcRtpStream.end())
			{
				auto* const rtpStream = it->second.get();

				return rtpStream;
			}
		}

		// If stream found in RTX ssrcs map, return it.
		{
			const auto it = this->mapRtxSsrcRtpStream.find(ssrc);

			if (it != this->mapRtxSsrcRtpStream.end())
			{
				auto* const rtpStream = it->second;

				return rtpStream;
			}
		}

		// Otherwise check our encodings and, if appropriate, create a new stream.

		// First, look for an encoding with matching media or RTX ssrc value.
		for (size_t i{ 0 }; i < this->rtpParameters.encodings.size(); ++i)
		{
			// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
			const auto& encoding         = this->rtpParameters.encodings[i];
			const auto* const mediaCodec = this->rtpParameters.GetCodecForEncoding(encoding);
			const auto* const rtxCodec   = this->rtpParameters.GetRtxCodecForEncoding(encoding);
			const bool isMediaPacket     = IsMediaPayloadType(*mediaCodec, payloadType);
			const bool isRtxPacket       = (rtxCodec && rtxCodec->payloadType == payloadType);

			if (isMediaPacket && encoding.ssrc != 0 && encoding.ssrc == ssrc)
			{
				// Ensure no stream was already created for this encoding (e.g. via RID
				// lookup with a different ssrc).
				// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
				if (this->rtpStreamByEncodingIdx[i])
				{
					MS_WARN_TAG(
					  rtp, "ignoring packet with ssrc of an encoding that already has a stream (ssrc lookup)");

					return nullptr;
				}

				auto* const rtpStream = CreateRtpStream(packet, *mediaCodec, i);

				return rtpStream;
			}
			else if (isRtxPacket && encoding.hasRtx && encoding.rtx.ssrc != 0 && encoding.rtx.ssrc == ssrc)
			{
				// NOTE: Look the stream up by encoding index, since it may have been
				// created via RID lookup with a ssrc other than the encoding one.
				// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
				auto* const rtpStream = this->rtpStreamByEncodingIdx[i];

				// Ignore if no stream has been created yet for the corresponding encoding.
				if (!rtpStream)
				{
					MS_DEBUG_2TAGS(rtp, rtx, "ignoring RTX packet for not yet created RtpStream (ssrc lookup)");

					return nullptr;
				}

				// Ensure no RTX ssrc was previously detected.
				if (rtpStream->HasRtx())
				{
					MS_DEBUG_2TAGS(rtp, rtx, "ignoring RTX packet with new ssrc (ssrc lookup)");

					return nullptr;
				}

				// Update the stream RTX data.
				rtpStream->SetRtx(payloadType, ssrc);

				// Insert the new RTX ssrc into the map.
				this->mapRtxSsrcRtpStream[ssrc] = rtpStream;

				return rtpStream;
			}
		}

		// If not found, look for an encoding matching the packet RID value.
		std::string rid;

		if (packet->ReadRid(rid))
		{
			for (size_t i{ 0 }; i < this->rtpParameters.encodings.size(); ++i)
			{
				// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
				const auto& encoding = this->rtpParameters.encodings[i];

				if (encoding.rid != rid)
				{
					continue;
				}

				const auto* const mediaCodec = this->rtpParameters.GetCodecForEncoding(encoding);
				const auto* const rtxCodec   = this->rtpParameters.GetRtxCodecForEncoding(encoding);
				const bool isMediaPacket     = IsMediaPayloadType(*mediaCodec, payloadType);
				const bool isRtxPacket       = (rtxCodec && rtxCodec->payloadType == payloadType);

				if (isMediaPacket)
				{
					// Ensure no other stream already exists with same RID.
					for (const auto& [streamSsrc, rtpStream] : this->mapSsrcRtpStream)
					{
						if (rtpStream->GetRid() == rid)
						{
							MS_WARN_TAG(
							  rtp, "ignoring packet with unknown ssrc but already handled RID (RID lookup)");

							return nullptr;
						}
					}

					auto* const rtpStream = CreateRtpStream(packet, *mediaCodec, i);

					return rtpStream;
				}
				else if (isRtxPacket)
				{
					// Ensure a stream already exists with same RID.
					for (const auto& [streamSsrc, rtpStream] : this->mapSsrcRtpStream)
					{
						if (rtpStream->GetRid() == rid)
						{
							// Ensure no RTX ssrc was previously detected.
							if (rtpStream->HasRtx())
							{
								MS_DEBUG_2TAGS(rtp, rtx, "ignoring RTX packet with new SSRC (RID lookup)");

								return nullptr;
							}

							// Update the stream RTX data.
							rtpStream->SetRtx(payloadType, ssrc);

							// Insert the new RTX ssrc into the map.
							this->mapRtxSsrcRtpStream[ssrc] = rtpStream.get();

							return rtpStream.get();
						}
					}

					MS_DEBUG_2TAGS(rtp, rtx, "ignoring RTX packet for not yet created RtpStream (RID lookup)");

					return nullptr;
				}
			}

			MS_WARN_TAG(rtp, "ignoring packet with unknown RID (RID lookup)");

			return nullptr;
		}

		// If not found, and there is a single encoding without ssrc and RID, this
		// may be the media or RTX stream.
		if (
		  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		  this->rtpParameters.encodings.size() == 1 && this->rtpParameters.encodings[0].ssrc == 0 &&
		  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		  this->rtpParameters.encodings[0].rid.empty())
		{
			// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
			const auto& encoding         = this->rtpParameters.encodings[0];
			const auto* const mediaCodec = this->rtpParameters.GetCodecForEncoding(encoding);
			const auto* const rtxCodec   = this->rtpParameters.GetRtxCodecForEncoding(encoding);
			const bool isMediaPacket     = IsMediaPayloadType(*mediaCodec, payloadType);
			const bool isRtxPacket       = (rtxCodec && rtxCodec->payloadType == payloadType);

			if (isMediaPacket)
			{
				// Ensure there is no other RTP stream already.
				if (!this->mapSsrcRtpStream.empty())
				{
					MS_WARN_TAG(
					  rtp,
					  "ignoring packet with unknown ssrc not matching the already existing stream (single RtpStream lookup)");

					return nullptr;
				}

				auto* const rtpStream = CreateRtpStream(packet, *mediaCodec, 0);

				return rtpStream;
			}
			else if (isRtxPacket)
			{
				// There must be already a media RTP stream.
				const auto it = this->mapSsrcRtpStream.begin();

				if (it == this->mapSsrcRtpStream.end())
				{
					MS_DEBUG_2TAGS(
					  rtp, rtx, "ignoring RTX packet for not yet created RtpStream (single stream lookup)");

					return nullptr;
				}

				auto* const rtpStream = it->second.get();

				// Ensure no RTX SSRC was previously detected.
				if (rtpStream->HasRtx())
				{
					MS_DEBUG_2TAGS(rtp, rtx, "ignoring RTX packet with new SSRC (single stream lookup)");

					return nullptr;
				}

				// Update the stream RTX data.
				rtpStream->SetRtx(payloadType, ssrc);

				// Insert the new RTX SSRC into the map.
				this->mapRtxSsrcRtpStream[ssrc] = rtpStream;

				return rtpStream;
			}
		}

		return nullptr;
	}

	RTC::RTP::RtpStreamRecv* Producer::CreateRtpStream(
	  const RTC::RTP::Packet* packet, const RTC::RTP::RtpCodecParameters& mediaCodec, size_t encodingIdx)
	{
		MS_TRACE();

		const uint32_t ssrc = packet->GetSsrc();

		MS_ASSERT(!this->mapSsrcRtpStream.contains(ssrc), "RtpStream with given SSRC already exists");
		MS_ASSERT(
		  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		  !this->rtpStreamByEncodingIdx[encodingIdx],
		  "RtpStream for given encoding index already exists");

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		const auto& encoding = this->rtpParameters.encodings[encodingIdx];
		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		const auto& encodingMapping = this->rtpMapping.encodings[encodingIdx];

		MS_DEBUG_TAG(
		  rtp,
		  "[encodingIdx:%zu, ssrc:%" PRIu32 ", rid:%s, payloadType:%" PRIu8 "]",
		  encodingIdx,
		  ssrc,
		  encoding.rid.c_str(),
		  mediaCodec.payloadType);

		// Set stream params.
		RTC::RTP::RtpStream::Params params{ .encodingIdx    = encodingIdx,
		                                    .ssrc           = ssrc,
		                                    .payloadType    = mediaCodec.payloadType,
		                                    .mimeType       = mediaCodec.mimeType,
		                                    .clockRate      = mediaCodec.clockRate,
		                                    .rid            = encoding.rid,
		                                    .cname          = this->rtpParameters.rtcp.cname,
		                                    .rtcpSenderSsrc = this->rtcpSsrc,
		                                    .spatialLayers  = encoding.spatialLayers,
		                                    .temporalLayers = encoding.temporalLayers,
		                                    .ksvc           = encoding.ksvc };

		// Check in band FEC in codec parameters.
		if (mediaCodec.parameters.HasInteger("useinbandfec") && mediaCodec.parameters.GetInteger("useinbandfec") == 1)
		{
			MS_DEBUG_TAG(rtcp, "in band FEC enabled");

			params.useInBandFec = true;
		}

		// Check DTX in codec parameters.
		if (mediaCodec.parameters.HasInteger("usedtx") && mediaCodec.parameters.GetInteger("usedtx") == 1)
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

		for (const auto& fb : mediaCodec.rtcpFeedback)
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

		// Only perform RTP inactivity check on simulcast and only if there are
		// more than 1 stream.
		const bool useRtpInactivityCheck = this->type == RTC::RTP::RtpParameters::Type::SIMULCAST &&
		                                   this->rtpMapping.encodings.size() > 1;

		// Create a RtpStreamRecv for receiving a media stream.
		auto rtpStreamUniquePtr = std::make_unique<RTC::RTP::RtpStreamRecv>(
		  this, this->shared, params, SendNackDelayMs, useRtpInactivityCheck);

		auto* const rtpStream = rtpStreamUniquePtr.get();

		// Insert into the maps.
		this->mapSsrcRtpStream[ssrc] = std::move(rtpStreamUniquePtr);
		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		this->rtpStreamByEncodingIdx[encodingIdx] = rtpStream;
		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		this->rtpStreamScores[encodingIdx] = rtpStream->GetScore();

		// Set the mapped SSRC.
		this->mapRtpStreamMappedSsrc[rtpStream]             = encodingMapping.mappedSsrc;
		this->mapMappedSsrcSsrc[encodingMapping.mappedSsrc] = ssrc;

		// If the Producer is paused tell it to the new RtpStreamRecv.
		if (this->paused)
		{
			rtpStream->Pause();
		}

		// Emit the first score event right now.
		EmitScore();

		return rtpStream;
	}

	void Producer::NotifyNewRtpStream(RTC::RTP::RtpStreamRecv* rtpStream)
	{
		MS_TRACE();

		const auto mappedSsrc = this->mapRtpStreamMappedSsrc.at(rtpStream);

		// Notify the listener.
		this->listener->OnProducerNewRtpStream(this, rtpStream, mappedSsrc);
	}

	bool Producer::IsMediaPayloadType(
	  const RTC::RTP::RtpCodecParameters& mediaCodec, uint8_t payloadType) const
	{
		MS_TRACE();

		// NOTE: RED packets carry media so they must also create RTP streams. Note
		// that endpoints may send all their packets as RED.
		return payloadType == mediaCodec.payloadType ||
		       (this->redPayloadType != 0 && payloadType == this->redPayloadType);
	}

	bool Producer::MangleRtpPacket(RTC::RTP::Packet* packet, RTC::RTP::RtpStreamRecv* rtpStream) const
	{
		MS_TRACE();

		// Mangle the payload type.
		{
			const uint8_t payloadType = packet->GetPayloadType();
			const auto it             = this->rtpMapping.codecs.find(payloadType);

			if (it == this->rtpMapping.codecs.end())
			{
				MS_WARN_TAG(rtp, "unknown payload type [payloadType:%" PRIu8 "]", payloadType);

				return false;
			}

			const uint8_t mappedPayloadType = it->second;

			// If this is a RED packet, also mangle the payload type of its blocks.
			// NOTE: Ignore padding-only packets (endpoints send them with the RED
			// payload type for bandwidth probing).
			const bool isRedPacket = this->redPayloadType != 0 && payloadType == this->redPayloadType &&
			                         packet->GetPayloadLength() > 0;

			if (
			  isRedPacket && !RTC::RTP::Codecs::RED::MapPayloadTypes(
			                   packet->GetPayload(), packet->GetPayloadLength(), this->rtpMapping.codecs))
			{
				MS_WARN_TAG(
				  rtp,
				  "invalid RED packet or unknown block payload type [payloadLength:%zu, paddingLength:%" PRIu8
				  "]",
				  packet->GetPayloadLength(),
				  packet->GetPaddingLength());

				return false;
			}

			// Process the RED packet at codec level (i.e. Opus DTX detection in its
			// primary block) so Consumers supporting RED can honor ignoreDtx.
			if (isRedPacket)
			{
				RTC::RTP::Codecs::RED::ProcessRtpPacket(packet, rtpStream->GetMimeType());
			}

			packet->SetPayloadType(mappedPayloadType);
		}

		// Mangle the SSRC.
		{
			const auto mappedSsrc = this->mapRtpStreamMappedSsrc.at(rtpStream);

			packet->SetSsrc(mappedSsrc);
		}

		// Mangle RTP header extensions.
		{
			// This happens just once.
			if (RtpExtensions.capacity() != 24)
			{
				RtpExtensions.reserve(24);
			}

			RtpExtensions.clear();

			uint8_t* extenValue;
			uint8_t extenLen;
			uint8_t* bufferPtr{ RtpExtensionsBuffer };
			const uint8_t* dependencyDescriptorValue{ nullptr };
			uint8_t dependencyDescriptorLen{ 0 };

			// Add urn:ietf:params:rtp-hdrext:sdes:mid.
			{
				extenLen = RTC::Consts::MidRtpExtensionMaxLength;

				RtpExtensions.emplace_back(
				  /*type*/ RTC::RTP::RtpHeaderExtensionUri::Type::MID,
				  /*id*/ static_cast<uint8_t>(RTC::RTP::RtpHeaderExtensionUri::Type::MID),
				  /*len*/ extenLen,
				  /*value*/ bufferPtr);

				bufferPtr += extenLen;
			}

			// Add http://www.ietf.org/id/draft-holmer-rmcat-transport-wide-cc-extensions-01.
			//
			// NOTE: Audio carries it too, since the BWE measures the downlink with
			// everything it sends.
			{
				extenLen = 2;

				// NOTE: Add value 0. The sending Transport will update it.
				const uint16_t wideSeqNumber{ 0 };

				Utils::Byte::Set2Bytes(bufferPtr, 0, wideSeqNumber);

				RtpExtensions.emplace_back(
				  /*type*/ RTC::RTP::RtpHeaderExtensionUri::Type::TRANSPORT_WIDE_CC_01,
				  /*id*/ static_cast<uint8_t>(RTC::RTP::RtpHeaderExtensionUri::Type::TRANSPORT_WIDE_CC_01),
				  /*len*/ extenLen,
				  /*value*/ bufferPtr);

				bufferPtr += extenLen;
			}

			// Proxy http://www.webrtc.org/experiments/rtp-hdrext/abs-capture-time.
			//
			// The capture timestamp is left untouched since it belongs to the clock of the
			// capture system, but the capture clock offset has to be rewritten. It tells the
			// offset between the clock of the capture system and the clock of whoever sends
			// the stream, and by forwarding the stream we become that sender:
			//
			//   capture NTP clock = sender NTP clock + capture clock offset
			//
			// @see https://datatracker.ietf.org/doc/html/draft-ietf-avtcore-abs-capture-time-00
			{
				extenValue = packet->GetExtensionValue(this->rtpExtensionMapping.absCaptureTime, extenLen);

				// NOTE: The extension value is 8 or 16 bytes long depending on whether it holds
				// the capture clock offset or not.
				if (extenValue && (extenLen == 8 || extenLen == 16))
				{
					// Offset between our own clock and the clock of the sender of this stream, in
					// the format the extension uses.
					//
					// NOTE: While it cannot be told yet, and it never can if the sender sends no
					// RTCP at all, both clocks are taken to be the same. Our own clock is real NTP
					// and so is the one of any sender that fills this extension, so no offset is
					// the most likely case rather than a wild guess.
					const auto remoteClockOffsetUs = this->listener->OnProducerNeedRemoteClockOffsetUs(this);
					const auto remoteClockOffsetQ32x32 =
					  Utils::Time::TimeUsToQ32x32(remoteClockOffsetUs.value_or(0));

					// NOTE: An offset that does not fit in the extension means a sender whose clock
					// is decades away from ours, and there is no value to write that would not be a
					// lie, so the extension is not forwarded.
					if (remoteClockOffsetQ32x32.has_value())
					{
						const auto absCaptureTimestamp = Utils::Byte::Get8Bytes(extenValue, 0);

						// Offset between the clock of the capture system and the clock of the sender
						// of this stream, as told by that sender. There is none when the extension
						// comes in its shortened form, which is what a sender that captures its own
						// media sends.
						const int64_t incomingCaptureClockOffset =
						  extenLen == 16 ? static_cast<int64_t>(Utils::Byte::Get8Bytes(extenValue, 8)) : 0;

						// NOTE: The estimator gives our own clock minus the one of the sender, so
						// subtracting it adds the offset of the sender against ours.
						const auto captureClockOffset = static_cast<int64_t>(
						  static_cast<uint64_t>(incomingCaptureClockOffset) -
						  static_cast<uint64_t>(remoteClockOffsetQ32x32.value()));

						// The extension is always forwarded in its extended form, since the capture
						// clock offset is always written.
						extenLen = 16;

						Utils::Byte::Set8Bytes(bufferPtr, 0, absCaptureTimestamp);
						Utils::Byte::Set8Bytes(bufferPtr, 8, static_cast<uint64_t>(captureClockOffset));

						RtpExtensions.emplace_back(
						  /*type*/ RTC::RTP::RtpHeaderExtensionUri::Type::ABS_CAPTURE_TIME,
						  /*id*/ static_cast<uint8_t>(RTC::RTP::RtpHeaderExtensionUri::Type::ABS_CAPTURE_TIME),
						  /*len*/ extenLen,
						  /*value*/ bufferPtr);

						bufferPtr += extenLen;
					}
				}
			}

			// Proxy http://www.webrtc.org/experiments/rtp-hdrext/playout-delay
			{
				extenValue = packet->GetExtensionValue(this->rtpExtensionMapping.playoutDelay, extenLen);

				if (extenValue && extenLen > 0)
				{
					std::memcpy(bufferPtr, extenValue, extenLen);

					RtpExtensions.emplace_back(
					  /*type*/ RTC::RTP::RtpHeaderExtensionUri::Type::PLAYOUT_DELAY,
					  /*id*/ static_cast<uint8_t>(RTC::RTP::RtpHeaderExtensionUri::Type::PLAYOUT_DELAY),
					  /*len*/ extenLen,
					  /*value*/ bufferPtr);

					bufferPtr += extenLen;
				}
			}

			// Add urn:mediasoup:params:rtp-hdrext:packet-id.
			//
			// Here if may happen that the packet ALREADY contains the header (if it comes
			// from another mediasoup Router in which it was added). If so, honor it.
			// Otherwise, if the flag `enableMediasoupPacketIdHeaderExtension` is set,
			// add it.
			{
				extenValue = packet->GetExtensionValue(this->rtpExtensionMapping.mediasoupPacketId, extenLen);

				if (extenValue && extenLen > 0)
				{
					std::memcpy(bufferPtr, extenValue, extenLen);

					RtpExtensions.emplace_back(
					  /*type*/ RTC::RTP::RtpHeaderExtensionUri::Type::MEDIASOUP_PACKET_ID,
					  /*id*/ static_cast<uint8_t>(RTC::RTP::RtpHeaderExtensionUri::Type::MEDIASOUP_PACKET_ID),
					  /*len*/ extenLen,
					  /*value*/ bufferPtr);

					bufferPtr += extenLen;
				}
				else if (this->enableMediasoupPacketIdHeaderExtension)
				{
					extenLen = 4;

					Utils::Byte::Set4Bytes(bufferPtr, 0, RTC::RTP::Packet::GetNextMediasoupPacketId());

					RtpExtensions.emplace_back(
					  /*type*/ RTC::RTP::RtpHeaderExtensionUri::Type::MEDIASOUP_PACKET_ID,
					  /*id*/ static_cast<uint8_t>(RTC::RTP::RtpHeaderExtensionUri::Type::MEDIASOUP_PACKET_ID),
					  /*len*/ extenLen,
					  /*value*/ bufferPtr);

					bufferPtr += extenLen;
				}
			}

			if (this->kind == RTC::RTP::Media::Kind::AUDIO)
			{
				// Proxy urn:ietf:params:rtp-hdrext:ssrc-audio-level.
				{
					extenValue = packet->GetExtensionValue(this->rtpExtensionMapping.ssrcAudioLevel, extenLen);

					if (extenValue && extenLen > 0)
					{
						std::memcpy(bufferPtr, extenValue, extenLen);

						RtpExtensions.emplace_back(
						  /*type*/ RTC::RTP::RtpHeaderExtensionUri::Type::SSRC_AUDIO_LEVEL,
						  /*id*/ static_cast<uint8_t>(RTC::RTP::RtpHeaderExtensionUri::Type::SSRC_AUDIO_LEVEL),
						  /*len*/ extenLen,
						  /*value*/ bufferPtr);

						// Not needed since this is the latest added extension.
						// bufferPtr += extenLen;
					}
				}
			}
			else if (this->kind == RTC::RTP::Media::Kind::VIDEO)
			{
				// Add http://www.webrtc.org/experiments/rtp-hdrext/abs-send-time.
				// NOTE: This is for REMB.
				{
					extenLen = 3;

					// NOTE: Add value 0. The sending Transport will update it.
					const uint32_t absSendTime{ 0 };

					Utils::Byte::Set3Bytes(bufferPtr, 0, absSendTime);

					RtpExtensions.emplace_back(
					  /*type*/ RTC::RTP::RtpHeaderExtensionUri::Type::ABS_SEND_TIME,
					  /*id*/ static_cast<uint8_t>(RTC::RTP::RtpHeaderExtensionUri::Type::ABS_SEND_TIME),
					  /*len*/ extenLen,
					  /*value*/ bufferPtr);

					bufferPtr += extenLen;
				}

				// Proxy https://aomediacodec.github.io/av1-rtp-spec/#dependency-descriptor-rtp-header-extension.
				{
					extenValue =
					  packet->GetExtensionValue(this->rtpExtensionMapping.dependencyDescriptor, extenLen);

					if (extenValue && extenLen > 0)
					{
						std::memcpy(bufferPtr, extenValue, extenLen);

						// Make room for the active decode targets bitmask that Consumers
						// filtering layers write into the descriptor, which may make it
						// longer than it came.
						//
						// NOTE: The extension is sized to hold the longest descriptor a
						// Consumer may write, but shrunk back to the received one below so
						// that the packet tells the length it really carries. The room
						// stays behind it as padding for `UpdateDependencyDescriptor()` to
						// grow into.
						const auto maxExtenLen = packet->GetDependencyDescriptorMaxLength();

						dependencyDescriptorValue = bufferPtr;
						dependencyDescriptorLen   = extenLen;

						if (maxExtenLen > extenLen)
						{
							std::memset(bufferPtr + extenLen, 0, maxExtenLen - extenLen);

							extenLen = maxExtenLen;
						}

						RtpExtensions.emplace_back(
						  /*type*/ RTC::RTP::RtpHeaderExtensionUri::Type::DEPENDENCY_DESCRIPTOR,
						  /*id*/ static_cast<uint8_t>(RTC::RTP::RtpHeaderExtensionUri::Type::DEPENDENCY_DESCRIPTOR),
						  /*len*/ extenLen,
						  /*value*/ bufferPtr);

						bufferPtr += extenLen;
					}
				}

				// Proxy urn:3gpp:video-orientation.
				{
					extenValue =
					  packet->GetExtensionValue(this->rtpExtensionMapping.videoOrientation, extenLen);

					if (extenValue && extenLen > 0)
					{
						std::memcpy(bufferPtr, extenValue, extenLen);

						RtpExtensions.emplace_back(
						  /*type*/ RTC::RTP::RtpHeaderExtensionUri::Type::VIDEO_ORIENTATION,
						  /*id*/ static_cast<uint8_t>(RTC::RTP::RtpHeaderExtensionUri::Type::VIDEO_ORIENTATION),
						  /*len*/ extenLen,
						  /*value*/ bufferPtr);

						// Not needed since this is the latest added extension.
						// bufferPtr += extenLen;
					}
				}
			}

			if (!packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::Auto, RtpExtensions))
			{
				MS_WARN_TAG(
				  rtp,
				  "no room in the packet for its header extensions, discarding it [ssrc:%" PRIu32
				  ", seq:%" PRIu16 ", len:%zu, buffer len:%zu]",
				  packet->GetSsrc(),
				  packet->GetSequenceNumber(),
				  packet->GetLength(),
				  packet->GetBufferLength());

				return false;
			}

			// Leave the room made for the Dependency Descriptor as padding.
			//
			// NOTE: After the check above, since the extensions it grows into are
			// only there once they have been set.
			if (dependencyDescriptorValue)
			{
				packet->UpdateDependencyDescriptor(dependencyDescriptorValue, dependencyDescriptorLen);
			}
		}

		return true;
	}

	void Producer::PostProcessRtpPacket(
	  RTC::RTP::Packet* packet, RTC::RTP::RtpStreamRecv* rtpStream, bool maxPacketTsChanged)
	{
		MS_TRACE();

		// Store the capture instant of the packet holding the highest RTP timestamp of its
		// stream, which is the one the Sender Reports we send are built upon.
		if (maxPacketTsChanged)
		{
			const auto captureAtUs =
			  this->listener->OnProducerNeedLocalCaptureAtUs(this, rtpStream, packet->GetTimestamp());

			if (captureAtUs.has_value())
			{
				packet->SetCaptureAtUs(captureAtUs.value());
			}
		}

		if (this->kind == RTC::RTP::Media::Kind::VIDEO)
		{
			bool camera{ false };
			bool flip{ false };
			uint16_t rotation{ 0 };

			// If video orientation was not yet detected or any value has changed,
			// emit event.
			if (
			  packet->ReadVideoOrientation(camera, flip, rotation) &&
			  (!this->videoOrientationDetected || camera != this->videoOrientation.camera ||
				 flip != this->videoOrientation.flip || rotation != this->videoOrientation.rotation))
			{
				this->videoOrientationDetected  = true;
				this->videoOrientation.camera   = camera;
				this->videoOrientation.flip     = flip;
				this->videoOrientation.rotation = rotation;

				const auto notification = FBS::Producer::CreateVideoOrientationChangeNotification(
				  this->shared->GetChannelNotifier()->GetBufferBuilder(),
				  this->videoOrientation.camera,
				  this->videoOrientation.flip,
				  this->videoOrientation.rotation);

				this->shared->GetChannelNotifier()->Emit(
				  this->id,
				  FBS::Notification::Event::PRODUCER_VIDEO_ORIENTATION_CHANGE,
				  FBS::Notification::Body::Producer_VideoOrientationChangeNotification,
				  notification);
			}
		}
	}

	void Producer::EmitScore() const
	{
		MS_TRACE();

		std::vector<flatbuffers::Offset<FBS::Producer::Score>> scores;

		for (const auto* rtpStream : this->rtpStreamByEncodingIdx)
		{
			if (!rtpStream)
			{
				continue;
			}

			scores.emplace_back(
			  FBS::Producer::CreateScoreDirect(
			    this->shared->GetChannelNotifier()->GetBufferBuilder(),
			    rtpStream->GetEncodingIdx(),
			    rtpStream->GetSsrc(),
			    !rtpStream->GetRid().empty() ? rtpStream->GetRid().c_str() : nullptr,
			    rtpStream->GetScore()));
		}

		const auto notification = FBS::Producer::CreateScoreNotificationDirect(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(), std::addressof(scores));

		this->shared->GetChannelNotifier()->Emit(
		  this->id,
		  FBS::Notification::Event::PRODUCER_SCORE,
		  FBS::Notification::Body::Producer_ScoreNotification,
		  notification);
	}

	void Producer::EmitTraceEventRtpAndKeyFrameTypes(const RTC::RTP::Packet* packet, bool isRtx) const
	{
		MS_TRACE();

		if (this->traceEventTypes.keyframe && packet->IsKeyFrame())
		{
			const auto rtpPacketDump =
			  packet->FillBuffer(this->shared->GetChannelNotifier()->GetBufferBuilder());
			const auto traceInfo = FBS::Producer::CreateKeyFrameTraceInfo(
			  this->shared->GetChannelNotifier()->GetBufferBuilder(), rtpPacketDump, isRtx);

			const auto notification = FBS::Producer::CreateTraceNotification(
			  this->shared->GetChannelNotifier()->GetBufferBuilder(),
			  FBS::Producer::TraceEventType::KEYFRAME,
			  static_cast<uint64_t>(this->shared->GetTimeMs()),
			  FBS::Common::TraceDirection::DIRECTION_IN,
			  FBS::Producer::TraceInfo::KeyFrameTraceInfo,
			  traceInfo.Union());

			EmitTraceEvent(notification);
		}
		else if (this->traceEventTypes.rtp)
		{
			const auto rtpPacketDump =
			  packet->FillBuffer(this->shared->GetChannelNotifier()->GetBufferBuilder());
			const auto traceInfo = FBS::Producer::CreateRtpTraceInfo(
			  this->shared->GetChannelNotifier()->GetBufferBuilder(), rtpPacketDump, isRtx);

			const auto notification = FBS::Producer::CreateTraceNotification(
			  this->shared->GetChannelNotifier()->GetBufferBuilder(),
			  FBS::Producer::TraceEventType::RTP,
			  static_cast<uint64_t>(this->shared->GetTimeMs()),
			  FBS::Common::TraceDirection::DIRECTION_IN,
			  FBS::Producer::TraceInfo::RtpTraceInfo,
			  traceInfo.Union());

			EmitTraceEvent(notification);
		}
	}

	void Producer::EmitTraceEventRtcpPliType(uint32_t ssrc) const
	{
		MS_TRACE();

		if (!this->traceEventTypes.pli)
		{
			return;
		}

		const auto traceInfo = FBS::Producer::CreatePliTraceInfo(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(), ssrc);

		const auto notification = FBS::Producer::CreateTraceNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(),
		  FBS::Producer::TraceEventType::PLI,
		  static_cast<uint64_t>(this->shared->GetTimeMs()),
		  FBS::Common::TraceDirection::DIRECTION_OUT,
		  FBS::Producer::TraceInfo::PliTraceInfo,
		  traceInfo.Union());

		EmitTraceEvent(notification);
	}

	void Producer::EmitTraceEventRtcpFirType(uint32_t ssrc) const
	{
		MS_TRACE();

		if (!this->traceEventTypes.fir)
		{
			return;
		}

		const auto traceInfo = FBS::Producer::CreateFirTraceInfo(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(), ssrc);

		const auto notification = FBS::Producer::CreateTraceNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(),
		  FBS::Producer::TraceEventType::FIR,
		  static_cast<uint64_t>(this->shared->GetTimeMs()),
		  FBS::Common::TraceDirection::DIRECTION_OUT,
		  FBS::Producer::TraceInfo::FirTraceInfo,
		  traceInfo.Union());

		EmitTraceEvent(notification);
	}

	void Producer::EmitTraceEventRtcpNackType() const
	{
		MS_TRACE();

		if (!this->traceEventTypes.nack)
		{
			return;
		}

		const auto notification = FBS::Producer::CreateTraceNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(),
		  FBS::Producer::TraceEventType::NACK,
		  static_cast<uint64_t>(this->shared->GetTimeMs()),
		  FBS::Common::TraceDirection::DIRECTION_OUT);

		EmitTraceEvent(notification);
	}

	void Producer::EmitTraceEventRtcpSenderReportType(
	  const RTC::RTCP::SenderReportPacket* senderReportPacket) const
	{
		MS_TRACE();

		if (!this->traceEventTypes.sr)
		{
			return;
		}

		const Utils::Time::Ntp ntp = senderReportPacket->GetNtp();

		const auto traceInfo = FBS::Producer::CreateSrTraceInfo(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(),
		  senderReportPacket->GetSsrc(),
		  ntp.seconds,
		  ntp.fractions,
		  senderReportPacket->GetRtpTimestamp(),
		  senderReportPacket->GetPacketCount(),
		  senderReportPacket->GetOctetCount());

		const auto notification = FBS::Producer::CreateTraceNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(),
		  FBS::Producer::TraceEventType::SR,
		  static_cast<uint64_t>(this->shared->GetTimeMs()),
		  FBS::Common::TraceDirection::DIRECTION_IN,
		  FBS::Producer::TraceInfo::SrTraceInfo,
		  traceInfo.Union());

		EmitTraceEvent(notification);
	}

	void Producer::EmitTraceEvent(
	  const flatbuffers::Offset<FBS::Producer::TraceNotification>& notification) const
	{
		MS_TRACE();

		this->shared->GetChannelNotifier()->Emit(
		  this->id,
		  FBS::Notification::Event::PRODUCER_TRACE,
		  FBS::Notification::Body::Producer_TraceNotification,
		  notification);
	}

	void Producer::OnRtpStreamScore(RTC::RTP::RtpStream* rtpStream, uint8_t score, uint8_t previousScore)
	{
		MS_TRACE();

		// Update the vector of scores.
		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		this->rtpStreamScores[rtpStream->GetEncodingIdx()] = score;

		// Notify the listener.
		this->listener->OnProducerRtpStreamScore(
		  this, static_cast<RTC::RTP::RtpStreamRecv*>(rtpStream), score, previousScore);

		// Emit the score event.
		EmitScore();
	}

	void Producer::OnRtpStreamSendRtcpPacket(
	  RTC::RTP::RtpStreamRecv* /*rtpStream*/, const RTC::RTCP::Packet* packet)
	{
		MS_TRACE();

		switch (packet->GetType())
		{
			case RTC::RTCP::Packet::PacketType::PSFB:
			{
				const auto* const feedbackPacket =
				  static_cast<const RTC::RTCP::AnyPayloadSpecificFeedbackPacket*>(packet);

				switch (feedbackPacket->GetMessageType())
				{
					case RTC::RTCP::AnyPayloadSpecificFeedbackPacket::MessageType::PLI:
					{
						// May emit 'trace' event.
						EmitTraceEventRtcpPliType(feedbackPacket->GetMediaSsrc());

						break;
					}

					case RTC::RTCP::AnyPayloadSpecificFeedbackPacket::MessageType::FIR:
					{
						// May emit 'trace' event.
						EmitTraceEventRtcpFirType(feedbackPacket->GetMediaSsrc());

						break;
					}

					default:;
				}

				break;
			}

			case RTC::RTCP::Packet::PacketType::RTPFB:
			{
				const auto* const feedbackPacket =
				  static_cast<const RTC::RTCP::AnyTransportLayerFeedbackPacket*>(packet);

				// NOTE: We want a switch here to dispatch on the RTCP message type.
				// NOLINTNEXTLINE(readability-trivial-switch)
				switch (feedbackPacket->GetMessageType())
				{
					case RTC::RTCP::AnyTransportLayerFeedbackPacket::MessageType::NACK:
					{
						// May emit 'trace' event.
						EmitTraceEventRtcpNackType();

						break;
					}

					default:;
				}

				break;
			}

			default:;
		}

		// Notify the listener.
		this->listener->OnProducerSendRtcpPacket(this, packet);
	}

	uint8_t Producer::OnRtpStreamNeedWorstRemoteFractionLost(RTC::RTP::RtpStreamRecv* rtpStream)
	{
		MS_TRACE();

		const auto mappedSsrc = this->mapRtpStreamMappedSsrc.at(rtpStream);

		// Notify the listener.
		return this->listener->OnProducerNeedWorstRemoteFractionLost(this, mappedSsrc);
	}

	void Producer::OnRtpStreamSpatialLayerActivityChanged(
	  RTC::RTP::RtpStreamRecv* rtpStream, uint8_t spatialLayer, bool isActive)
	{
		MS_TRACE();

		// Notify the listener.
		this->listener->OnProducerSpatialLayerActivityChanged(this, rtpStream, spatialLayer, isActive);
	}

	void Producer::OnRtpStreamRestarted(RTC::RTP::RtpStreamRecv* rtpStream, const RTC::RTP::Packet* packet)
	{
		MS_TRACE();

		// Request a key frame for the restarted stream since its first packets were
		// lost (do not do it if this is a key frame).
		//
		// NOTE: Not forced, since a sender may make the stream restart again and
		// again, and a key frame already requested is enough.
		if (this->keyFrameRequestManager && !this->paused && !packet->IsKeyFrame())
		{
			this->keyFrameRequestManager->KeyFrameNeeded(rtpStream->GetSsrc());
		}
	}

	void Producer::OnRtpStreamKeyFrameRequired(RTC::RTP::RtpStreamRecv* rtpStream)
	{
		MS_TRACE();

		if (this->keyFrameRequestManager && !this->paused)
		{
			this->keyFrameRequestManager->KeyFrameNeeded(rtpStream->GetSsrc());
		}
	}

	void Producer::OnKeyFrameNeeded(RTC::KeyFrameRequestManager* /*keyFrameRequestManager*/, uint32_t ssrc)
	{
		MS_TRACE();

		const auto it = this->mapSsrcRtpStream.find(ssrc);

		if (it == this->mapSsrcRtpStream.end())
		{
			MS_WARN_2TAGS(rtcp, rtx, "no associated RtpStream found [ssrc:%" PRIu32 "]", ssrc);

			return;
		}

		auto* const rtpStream = it->second.get();

		rtpStream->RequestKeyFrame();
	}
} // namespace RTC
