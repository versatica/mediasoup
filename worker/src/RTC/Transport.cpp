#define MS_CLASS "RTC::Transport"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/Transport.hpp"
#include "FbsConversions.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "RTC/Consts.hpp"
#include "RTC/DataConsumerTypes.hpp"
#include "RTC/DataProducerTypes.hpp"
#include "RTC/RTCP/packet/AnyPayloadSpecificFeedbackPacket.hpp"
#include "RTC/RTCP/packet/AnyTransportLayerFeedbackPacket.hpp"
#include "RTC/RTCP/packet/ByePacket.hpp"
#include "RTC/RTCP/packet/ExtendedReport.hpp"
#include "RTC/RTCP/packet/FirPacket.hpp"
#include "RTC/RTCP/packet/NackPacket.hpp"
#include "RTC/RTCP/packet/ReceiverReportPacket.hpp"
#include "RTC/RTCP/packet/RembPacket.hpp"
#include "RTC/RTCP/packet/SdesPacket.hpp"
#include "RTC/RTCP/packet/SenderReportPacket.hpp"
#include "RTC/RTCP/packet/TransportWideCcPacket.hpp"
#include "RTC/RTCP/packet/XrPacket.hpp"
#include "RTC/RTCP/packet/extendedReports/DlrrExtendedReport.hpp"
#include "RTC/RTCP/packet/extendedReports/RrtExtendedReport.hpp"
#include "RTC/RTP/RtpStreamSend.hpp"
#include "RTC/RTP/RtpTypes.hpp"
#include "RTC/SCTP/association/Association.hpp"
#include "RTC/SCTP/public/SctpOptions.hpp"
#include "RTC/SubchannelsCodec.hpp"
#include "Utils.hpp"
#include <FBS/RTC/RTP/RtpTypes.h>
#include <FBS/RTC/SCTP/SctpTypes.h>
#include <FBS/RTC/TransportTypes.h>
#include <flatbuffers/stl_emulation.h>
#include <flatbuffers/string.h>
#ifdef MS_RTC_LOGGER_RTP
#include "RTC/RtcLogger/RtpPacket.hpp"
#endif
#include <array>

namespace RTC
{
	/* Static. */

	// Buffer in which the RTCP compound packets to send are built.
	// NOTE: Every compound packet built in it is sent right away, before the
	// buffer is used again.
	alignas(4) static thread_local uint8_t RtcpCompoundPacketBuffer[RTC::Consts::OutgoingRtcpPacketMaxSize];
	// Highest bitrate the API may ask for (bps), which anything higher is brought
	// down to. A limit above what the bandwidth estimation deals in is not a
	// limit, and it also keeps `Types::BitrateInfinite` out of the estimators,
	// which reserve it to mean that there is no limit at all.
	static constexpr int64_t AbsoluteMaxBitrate{ RTC::Consts::BweMaxBitrate };
	// Lowest bitrate the API may ask for (bps). A limit below it is not a limit,
	// it is a way of sending nothing at all.
	static constexpr int64_t AbsoluteMinBitrate{ 30000 };
	// Bitrate the outgoing target starts at when the API does not say (bps).
	static constexpr int64_t DefaultInitialAvailableOutgoingBitrate{ 600000 };
#ifdef MS_RTC_LOGGER_SEND_BURST
	// How often the distribution of send bursts is printed.
	static constexpr int64_t SendBurstLogIntervalMs{ 5000 };
#endif

	/* Static methods for send callbacks. */

	static void onPacketDiscardedOnSend(
	  const std::weak_ptr<RTC::RTP::RtpStreamSend::DiscardedOnSend>& discardedOnSendWeakPtr,
	  size_t payloadLength)
	{
		MS_TRACE();

		const auto discardedOnSend = discardedOnSendWeakPtr.lock();

		// The stream may be gone by the time the packet fails to be sent.
		if (!discardedOnSend)
		{
			return;
		}

		discardedOnSend->packetsCount++;
		discardedOnSend->payloadBytes += payloadLength;
	}

	/* Instance methods. */

	Transport::Transport(
	  SharedInterface* shared,
	  const std::string& id,
	  RTC::Transport::Listener* listener,
	  const FBS::RTC::TransportOptions* options,
	  bool requireSctpStateCookieAuthentication,
	  size_t maxSubchannelsHeaderLen)
	  : id(id),
	    statsId("transport-" + id),
	    shared(shared),
	    listener(listener),
	    rtcpTimer(shared->CreateTimer(this, "transport-rtcp")),
	    enableBwe(options->enableBwe()),
	    direct(options->direct()),
	    recvRtpTransmission(shared, /*ignorePaddingOnlyPackets*/ false),
	    sendRtpTransmission(shared, /*ignorePaddingOnlyPackets*/ false),
	    recvRetransmittedRtpTransmission(shared, /*ignorePaddingOnlyPackets*/ false, 1000),
	    sendRetransmittedRtpTransmission(shared, /*ignorePaddingOnlyPackets*/ false, 1000),
	    sendRtpProbationTransmission(shared, /*ignorePaddingOnlyPackets*/ false, 100),
	    rttCalculator(this, shared),
	    rtcpSsrc(Utils::Crypto::GetRandomUInt<uint32_t>(0, 0xFFFFFFFF)),
	    rtcpCname(Utils::Crypto::GetRandomString(19)),
	    maxSendMessageSize(options->maxSendMessageSize()),
	    maxReceiveMessageSize(options->maxReceiveMessageSize()),
	    sctpPerStreamSendQueueLimit(options->sctpPerStreamSendQueueLimit())
#ifdef MS_RTC_LOGGER_SEND_BURST
	    ,
	    sendBurstLoggerTimer(shared->CreateTimer(this, "transport-send-burst"))
#endif
	{
		MS_TRACE();

#ifdef MS_RTC_LOGGER_SEND_BURST
		this->sendBurstLogger.transportId = this->id;

		this->sendBurstLoggerTimer->Start(SendBurstLogIntervalMs, SendBurstLogIntervalMs);
#endif

		// NOTE: The API gives unsigned 64 bits bitrates, so they are clamped here.
		if (this->enableBwe)
		{
			this->maxIncomingBitrate = AbsoluteMaxBitrate;
			this->minOutgoingBitrate = AbsoluteMinBitrate;
			this->maxOutgoingBitrate = AbsoluteMaxBitrate;

			if (const auto maxIncomingBitrate = options->maxIncomingBitrate(); maxIncomingBitrate.has_value())
			{
				this->maxIncomingBitrate =
				  static_cast<int64_t>(std::min<uint64_t>(maxIncomingBitrate.value(), AbsoluteMaxBitrate));
			}

			if (const auto minOutgoingBitrate = options->minOutgoingBitrate(); minOutgoingBitrate.has_value())
			{
				this->minOutgoingBitrate =
				  static_cast<int64_t>(std::min<uint64_t>(minOutgoingBitrate.value(), AbsoluteMaxBitrate));
			}

			if (const auto maxOutgoingBitrate = options->maxOutgoingBitrate(); maxOutgoingBitrate.has_value())
			{
				this->maxOutgoingBitrate =
				  static_cast<int64_t>(std::min<uint64_t>(maxOutgoingBitrate.value(), AbsoluteMaxBitrate));
			}

			this->initialAvailableOutgoingBitrate = DefaultInitialAvailableOutgoingBitrate;

			if (
			  const auto initialAvailableOutgoingBitrate = options->initialAvailableOutgoingBitrate();
			  initialAvailableOutgoingBitrate.has_value())
			{
				this->initialAvailableOutgoingBitrate = static_cast<int64_t>(
				  std::min<uint64_t>(initialAvailableOutgoingBitrate.value(), AbsoluteMaxBitrate));
			}

			MayFixBweBitrateLimits();
		}

		if (options->enableSctp())
		{
			if (this->direct)
			{
				MS_THROW_TYPE_ERROR("cannot enable SCTP in a direct Transport");
			}

			if (options->sctpMaxReceiverWindowBufferSize() < RTC::Consts::SctpReceiverWindowBufferMinSize)
			{
				MS_THROW_TYPE_ERROR(
				  "sctpMaxReceiverWindowBufferSize must be at least %zu",
				  RTC::Consts::SctpReceiverWindowBufferMinSize);
			}

			if (options->sctpSendBufferSize() == 0)
			{
				MS_THROW_TYPE_ERROR("sctpSendBufferSize must be greater than 0");
			}

			if (options->sctpPerStreamSendQueueLimit() == 0)
			{
				MS_THROW_TYPE_ERROR("sctpPerStreamSendQueueLimit must be greater than 0");
			}

			// A stream whose message is rejected because of its own queue limit must
			// have its buffered amount above its threshold. Otherwise it would never
			// get `OnAssociationStreamBufferedAmountLow()`.
			if (options->sctpDefaultStreamBufferedAmountLowThreshold() >= options->sctpPerStreamSendQueueLimit())
			{
				MS_THROW_TYPE_ERROR(
				  "sctpDefaultStreamBufferedAmountLowThreshold (%" PRIu32
				  ") must be lower than sctpPerStreamSendQueueLimit (%" PRIu32 ")",
				  options->sctpDefaultStreamBufferedAmountLowThreshold(),
				  options->sctpPerStreamSendQueueLimit());
			}

			// This may throw.
			const auto zeroChecksumAlternateErrorDetectionMethod =
			  FbsConversions::SctpZeroChecksumFromFbs(options->sctpZeroChecksum());

			const RTC::SCTP::SctpOptions sctpOptions = {
				.mtu                         = RTC::Consts::OutgoingSctpPacketMaxSize,
				.maxSendMessageSize          = this->maxSendMessageSize,
				.maxSendBufferSize           = options->sctpSendBufferSize(),
				.perStreamSendQueueLimit     = options->sctpPerStreamSendQueueLimit(),
				.maxReceiveMessageSize       = this->maxReceiveMessageSize,
				.maxMessageOverhead          = maxSubchannelsHeaderLen,
				.maxReceiverWindowBufferSize = options->sctpMaxReceiverWindowBufferSize(),
				.defaultStreamBufferedAmountLowThreshold =
				  options->sctpDefaultStreamBufferedAmountLowThreshold(),
				.totalBufferedAmountLowThreshold =
				  static_cast<size_t>(uint64_t{ options->sctpSendBufferSize() } * 9 / 10),
				.zeroChecksumAlternateErrorDetectionMethod = zeroChecksumAlternateErrorDetectionMethod,
				.requireAuthenticatedCookie                = requireSctpStateCookieAuthentication
			};

			this->sctpAssociation = std::make_unique<RTC::SCTP::Association>(
			  sctpOptions, this, this->shared, options->isDataChannel(), /*mayConnectOnReceivedSctpData*/ true);
		}
	}

	Transport::~Transport()
	{
		MS_TRACE();

		// NOTE: We don't close `this->sctpAssociation` here since the
		// `SetDestroying()` method has already been called by the Transport
		// subclass and it closed the SCTP association.
		//
		// NOTE: We cannot do it here in the destructor because here we are no longer
		// the Transport subclass but Transport parent (this is how the destruction
		// chain works in C++).
	}

	void Transport::CloseProducersAndConsumers()
	{
		MS_TRACE();

		// This method is called by the Router and must notify him about all Producers
		// and Consumers that we are gonna close.
		//
		// The caller is supposed to delete this Transport instance after calling
		// this method.

		// Close all Producers.
		for (const auto& [producerId, producer] : this->mapProducers)
		{
			// Notify the listener.
			this->listener->OnTransportProducerClosed(this, producer.get());
		}

		this->mapProducers.clear();

		// Delete all Consumers.
		for (const auto& [consumerId, consumer] : this->mapConsumers)
		{
			// Notify the listener.
			this->listener->OnTransportConsumerClosed(this, consumer.get());
		}

		this->mapConsumers.clear();
		this->mapSsrcConsumer.clear();
		this->mapRtxSsrcConsumer.clear();

		// Delete all DataProducers.
		for (const auto& [dataProducerId, dataProducer] : this->mapDataProducers)
		{
			// Notify the listener.
			this->listener->OnTransportDataProducerClosed(this, dataProducer.get());
		}

		this->mapDataProducers.clear();

		// Delete all DataConsumers.
		for (const auto& [dataConsumerId, dataConsumer] : this->mapDataConsumers)
		{
			// Notify the listener.
			this->listener->OnTransportDataConsumerClosed(this, dataConsumer.get());
		}

		this->mapDataConsumers.clear();
		this->mapSctpStreamIdDataConsumers.clear();
	}

	void Transport::ListenServerClosed()
	{
		MS_TRACE();

		// Ask our parent Router to close/delete us.
		this->listener->OnTransportListenServerClosed(this);
	}

	void Transport::HandleRequest(Channel::ChannelRequest* request)
	{
		MS_TRACE();

		switch (request->method)
		{
			case Channel::ChannelRequest::Method::TransportGetStats:
			{
				RTC::StatsCollector statsCollector;

				FillBufferStats(request->GetBufferBuilder(), statsCollector);

				const auto responseOffset = statsCollector.Finish(request->GetBufferBuilder());

				request->Accept(responseOffset);

				break;
			}

			case Channel::ChannelRequest::Method::TransportSetMaxIncomingBitrate:
			{
				const auto* const body =
				  request->data->body_as<FBS::RTC::TransportSetMaxIncomingBitrateRequest>();

				// NOTE: The API gives an unsigned 64 bits bitrate, so it is clamped here.
				const auto maxIncomingBitrate =
				  static_cast<int64_t>(std::min<uint64_t>(body->maxIncomingBitrate(), AbsoluteMaxBitrate));

				// NOTE: A zero lifts the cap rather than setting one.
				this->maxIncomingBitrate = maxIncomingBitrate != 0 ? maxIncomingBitrate : AbsoluteMaxBitrate;

				MayFixBweBitrateLimits();

				MS_DEBUG_TAG(bwe, "maximum incoming bitrate set to %" PRIi64, this->maxIncomingBitrate);

				request->Accept();

				if (this->receiverTransportCongestionController)
				{
					// The cap travels to the remote peer in a REMB, so a peer that did not
					// negotiate REMB cannot be told about it by any means.
					//
					// NOTE: There is nothing to lift if it was never applied.
					if (this->recvSupportsRemb)
					{
						this->receiverTransportCongestionController->SetMaxIncomingBitrate(
						  this->maxIncomingBitrate != AbsoluteMaxBitrate
						    ? std::optional<int64_t>(this->maxIncomingBitrate)
								: std::nullopt);
					}
					else if (this->maxIncomingBitrate != AbsoluteMaxBitrate)
					{
						MS_WARN_TAG(
						  bwe, "cannot apply maximum incoming bitrate since remote peer does not support REMB");
					}
				}

				break;
			}

			case Channel::ChannelRequest::Method::TransportSetMaxOutgoingBitrate:
			{
				const auto* const body =
				  request->data->body_as<FBS::RTC::TransportSetMaxOutgoingBitrateRequest>();

				// NOTE: The API gives an unsigned 64 bits bitrate, so it is clamped here.
				const auto bitrate =
				  static_cast<int64_t>(std::min<uint64_t>(body->maxOutgoingBitrate(), AbsoluteMaxBitrate));

				// NOTE: A zero lifts the cap rather than setting one.
				this->maxOutgoingBitrate = bitrate != 0 ? bitrate : AbsoluteMaxBitrate;

				MayFixBweBitrateLimits();

				MS_DEBUG_TAG(bwe, "maximum outgoing bitrate set to %" PRIi64, this->maxOutgoingBitrate);

				if (this->senderTransportCongestionController)
				{
					this->senderTransportCongestionController->SetBitrateLimits(
					  this->minOutgoingBitrate, this->maxOutgoingBitrate);
				}

				request->Accept();

				break;
			}

			case Channel::ChannelRequest::Method::TransportSetMinOutgoingBitrate:
			{
				const auto* const body =
				  request->data->body_as<FBS::RTC::TransportSetMinOutgoingBitrateRequest>();

				// NOTE: The API gives an unsigned 64 bits bitrate, so it is clamped here.
				const auto bitrate =
				  static_cast<int64_t>(std::min<uint64_t>(body->minOutgoingBitrate(), AbsoluteMaxBitrate));

				// NOTE: A zero lifts the floor rather than setting one.
				this->minOutgoingBitrate = bitrate != 0 ? bitrate : AbsoluteMinBitrate;

				MayFixBweBitrateLimits();

				MS_DEBUG_TAG(bwe, "minimum outgoing bitrate set to %" PRIi64, this->minOutgoingBitrate);

				if (this->senderTransportCongestionController)
				{
					this->senderTransportCongestionController->SetBitrateLimits(
					  this->minOutgoingBitrate, this->maxOutgoingBitrate);
				}

				request->Accept();

				break;
			}

			case Channel::ChannelRequest::Method::TransportProduce:
			{
				const auto* const body = request->data->body_as<FBS::RTC::TransportProduceRequest>();
				const auto producerId  = body->producerId()->str();

				CheckNoProducer(producerId, request->methodStr);

				// This may throw.
				auto producerUniquePtr = std::make_unique<RTC::Producer>(
				  this->shared, producerId, this->statsId, this, this->rtcpSsrc, body);

				auto* const producer = producerUniquePtr.get();

				// Insert the Producer into the RtpListener.
				// This may throw.
				this->rtpListener.AddProducer(producer);

				// Notify the listener.
				// This may throw if a Producer with same id already exists.
				try
				{
					this->listener->OnTransportNewProducer(this, producer);
				}
				catch (const MediaSoupError&)
				{
					this->rtpListener.RemoveProducer(producer);

					throw;
				}

				// Insert into the map.
				this->mapProducers[producerId] = std::move(producerUniquePtr);

				// Take this Producer into account for the capture time estimation of its
				// sender.
				{
					const auto& cname = producer->GetRtpParameters().rtcp.cname;

					this->mapCnameRemoteCaptureTimeEstimator[cname].UpdateSource(
					  producer->GetRtpExtensionMapping().absCaptureTime != 0);
				}

				MS_DEBUG_DEV("Producer created [producerId:%s]", producerId.c_str());

				// Take the transport related RTP header extensions of the Producer and
				// add them to the Transport.
				// NOTE: Producer::GetRtpExtensionMapping() returns the original
				// header extension ids of the Producer (and not their mapped values).
				const auto& producerRtpExtensionMapping = producer->GetRtpExtensionMapping();

				if (producerRtpExtensionMapping.mid != 0)
				{
					this->recvRtpExtensionMapping.mid = producerRtpExtensionMapping.mid;
				}

				if (producerRtpExtensionMapping.rid != 0)
				{
					this->recvRtpExtensionMapping.rid = producerRtpExtensionMapping.rid;
				}

				if (producerRtpExtensionMapping.rrid != 0)
				{
					this->recvRtpExtensionMapping.rrid = producerRtpExtensionMapping.rrid;
				}

				if (producerRtpExtensionMapping.absSendTime != 0)
				{
					this->recvRtpExtensionMapping.absSendTime = producerRtpExtensionMapping.absSendTime;
				}

				if (producerRtpExtensionMapping.transportWideCc01 != 0)
				{
					this->recvRtpExtensionMapping.transportWideCc01 =
					  producerRtpExtensionMapping.transportWideCc01;
				}

				if (producerRtpExtensionMapping.dependencyDescriptor != 0)
				{
					this->recvRtpExtensionMapping.dependencyDescriptor =
					  producerRtpExtensionMapping.dependencyDescriptor;
				}

				// NOTE: Not transport related, but needed here so that received packets carry
				// its id and `RtpStreamRecv` can read the extension off them.
				if (producerRtpExtensionMapping.absCaptureTime != 0)
				{
					this->recvRtpExtensionMapping.absCaptureTime = producerRtpExtensionMapping.absCaptureTime;
				}

				// NOTE: Not transport related either, but needed here so that
				// `RtpStreamRecv` can read the voice activity off received packets.
				if (producerRtpExtensionMapping.ssrcAudioLevel != 0)
				{
					this->recvRtpExtensionMapping.ssrcAudioLevel = producerRtpExtensionMapping.ssrcAudioLevel;
				}

				// Create status response.
				const auto responseOffset = FBS::RTC::CreateTransportProduceResponse(
				  request->GetBufferBuilder(), FbsConversions::RtpParametersTypeToFbs(producer->GetType()));

				request->Accept(responseOffset);

				if (!this->recvSupportsTransportCc)
				{
					this->recvSupportsTransportCc = producer->SupportsTransportCc();
				}

				if (!this->recvSupportsRemb)
				{
					this->recvSupportsRemb = producer->SupportsRemb();
				}

				// NOTE: A Transport that gets its first Producer while not yet connected
				// builds it in Transport::Connected() instead.
				const bool receiverControllerCreated = MayCreateReceiverTransportCongestionController();

				// The cap travels to the remote peer in a REMB, so it only becomes
				// applicable once a Producer brings REMB, which may well be this one.
				if (this->receiverTransportCongestionController && this->maxIncomingBitrate != AbsoluteMaxBitrate)
				{
					if (this->recvSupportsRemb)
					{
						this->receiverTransportCongestionController->SetMaxIncomingBitrate(
						  this->maxIncomingBitrate);
					}
					// NOTE: Only on the Producer that builds it, since every later one
					// would say the same thing again.
					else if (receiverControllerCreated)
					{
						MS_WARN_TAG(
						  bwe, "cannot apply maximum incoming bitrate since remote peer does not support REMB");
					}
				}

				break;
			}

			case Channel::ChannelRequest::Method::TransportConsume:
			{
				const auto* const body = request->data->body_as<FBS::RTC::TransportConsumeRequest>();
				const auto producerId  = body->producerId()->str();
				const auto consumerId  = body->consumerId()->str();

				CheckNoConsumer(consumerId, request->methodStr);

				// This may throw.
				auto consumerUniquePtr = std::make_unique<RTC::Consumer>(
				  this->shared, consumerId, this->statsId, producerId, this, body);

				auto* const consumer = consumerUniquePtr.get();

				// Notify the listener.
				// This may throw if no Producer is found.
				this->listener->OnTransportNewConsumer(this, consumer, producerId);

				// Insert into the maps.
				this->mapConsumers[consumerId] = std::move(consumerUniquePtr);

				for (const auto ssrc : consumer->GetMediaSsrcs())
				{
					this->mapSsrcConsumer[ssrc] = consumer;
				}

				for (const auto ssrc : consumer->GetRtxSsrcs())
				{
					this->mapRtxSsrcConsumer[ssrc] = consumer;
				}

				MS_DEBUG_DEV(
				  "Consumer created [consumerId:%s, producerId:%s]", consumerId.c_str(), producerId.c_str());

				flatbuffers::Offset<FBS::RTC::ConsumerLayers> preferredLayersOffset;

				const auto preferredLayers = consumer->GetPreferredLayers();

				if (preferredLayers.spatial > -1 && preferredLayers.temporal > -1)
				{
					preferredLayersOffset = FBS::RTC::CreateConsumerLayers(
					  request->GetBufferBuilder(),
					  static_cast<uint8_t>(preferredLayers.spatial),
					  static_cast<uint8_t>(preferredLayers.temporal));
				}

				const auto scoreOffset    = consumer->FillBufferScore(request->GetBufferBuilder());
				const auto responseOffset = FBS::RTC::CreateTransportConsumeResponse(
				  request->GetBufferBuilder(),
				  consumer->IsPaused(),
				  consumer->IsProducerPaused(),
				  scoreOffset,
				  preferredLayersOffset);

				request->Accept(responseOffset);

				if (!this->sendSupportsTransportCc)
				{
					this->sendSupportsTransportCc = consumer->SupportsTransportCc();
				}

				if (!this->sendSupportsRemb)
				{
					this->sendSupportsRemb = consumer->SupportsRemb();
				}

				// NOTE: A Transport that gets its first Consumer while not yet connected
				// builds it in Transport::Connected() instead.
				MayCreateOrUpdateSenderTransportCongestionController();

				// NOTE: When this very call is the one that built it, the loop inside it
				// has already told this Consumer, since it is in the map by now.
				if (this->senderTransportCongestionController)
				{
					consumer->SetBweManaged(true);
				}

				if (IsConnected())
				{
					consumer->TransportConnected();
				}

				// A Consumer that is already putting something out changes what there is
				// to give out. One created paused offers nothing yet, and asks on its own
				// when it is resumed.
				if (this->senderTransportCongestionController && consumer->IsActive())
				{
					DistributeAvailableOutgoingBitrate();
					ComputeOutgoingDesiredBitrate();
				}

				break;
			}

			case Channel::ChannelRequest::Method::TransportProduceData:
			{
				// Early check. The Transport must support SCTP or be direct.
				if (!this->sctpAssociation && !this->direct)
				{
					MS_THROW_ERROR("SCTP not enabled and not a direct Transport");
				}

				const auto* const body    = request->data->body_as<FBS::RTC::TransportProduceDataRequest>();
				const auto dataProducerId = body->dataProducerId()->str();

				// This may throw.
				CheckNoDataProducer(dataProducerId, request->methodStr);

				// This may throw.
				auto dataProducerUniquePtr = std::make_unique<RTC::DataProducer>(
				  this->shared, dataProducerId, this->maxReceiveMessageSize, this, body);

				auto* const dataProducer = dataProducerUniquePtr.get();

				// Verify the type of the DataProducer.
				switch (dataProducer->GetType())
				{
					case RTC::DataProducerTypes::Type::SCTP:
					{
						if (!this->sctpAssociation)
						{
							MS_THROW_TYPE_ERROR(
							  "cannot create a DataProducer of type 'sctp', SCTP not enabled in this Transport");
						}

						break;
					}

					case RTC::DataProducerTypes::Type::DIRECT:
					{
						if (!this->direct)
						{
							MS_THROW_TYPE_ERROR(
							  "cannot create a DataProducer of type 'direct', not a direct Transport");
						}

						break;
					}
				}

				if (dataProducer->GetType() == RTC::DataProducerTypes::Type::SCTP)
				{
					// Insert the DataProducer into the SctpListener.
					// This may throw.
					this->sctpListener.AddDataProducer(dataProducer);
				}

				// Notify the listener.
				// This may throw if a DataProducer with same id already exists.
				try
				{
					this->listener->OnTransportNewDataProducer(this, dataProducer);
				}
				catch (const MediaSoupError&)
				{
					if (dataProducer->GetType() == RTC::DataProducerTypes::Type::SCTP)
					{
						this->sctpListener.RemoveDataProducer(dataProducer);
					}

					throw;
				}

				// Insert into the map.
				this->mapDataProducers[dataProducerId] = std::move(dataProducerUniquePtr);

				MS_DEBUG_DEV("DataProducer created [dataProducerId:%s]", dataProducerId.c_str());

				const auto dumpOffset = dataProducer->FillBuffer(request->GetBufferBuilder());

				request->Accept(dumpOffset);

				if (dataProducer->GetType() == RTC::DataProducerTypes::Type::SCTP)
				{
					// Tell to the SCTP association.
					this->sctpAssociation->MayConnect();
				}

				break;
			}

			case Channel::ChannelRequest::Method::TransportConsumeData:
			{
				// Early check. The Transport must support SCTP or be direct.
				if (!this->sctpAssociation && !this->direct)
				{
					MS_THROW_ERROR("SCTP not enabled and not a direct Transport");
				}

				const auto* const body    = request->data->body_as<FBS::RTC::TransportConsumeDataRequest>();
				const auto dataProducerId = body->dataProducerId()->str();
				const auto dataConsumerId = body->dataConsumerId()->str();

				// This may throw.
				CheckNoDataConsumer(dataConsumerId, request->methodStr);

				// This may throw.
				auto dataConsumerUniquePtr = std::make_unique<RTC::DataConsumer>(
				  this->shared, dataConsumerId, dataProducerId, this, body, this->maxSendMessageSize, IsPipe());

				auto* const dataConsumer = dataConsumerUniquePtr.get();

				// Verify the type of the DataConsumer.
				switch (dataConsumer->GetType())
				{
					case RTC::DataConsumerTypes::Type::SCTP:
					{
						if (!this->sctpAssociation)
						{
							MS_THROW_TYPE_ERROR(
							  "cannot create a DataConsumer of type 'sctp', SCTP not enabled in this Transport");
						}

						// This may throw.
						CheckNoSctpDataConsumer(
						  dataConsumer->GetSctpStreamParameters().streamId, request->methodStr);

						break;
					}

					case RTC::DataConsumerTypes::Type::DIRECT:
					{
						if (!this->direct)
						{
							MS_THROW_TYPE_ERROR(
							  "cannot create a DataConsumer of type 'direct', not a direct Transport");
						}

						break;
					}
				}

				// Notify the listener.
				// This may throw if no DataProducer is found.
				this->listener->OnTransportNewDataConsumer(this, dataConsumer, dataProducerId);

				// Insert into the maps.
				this->mapDataConsumers[dataConsumerId] = std::move(dataConsumerUniquePtr);

				if (dataConsumer->GetType() == RTC::DataConsumerTypes::Type::SCTP)
				{
					this->mapSctpStreamIdDataConsumers[dataConsumer->GetSctpStreamParameters().streamId] =
					  dataConsumer;
				}

				MS_DEBUG_DEV(
				  "DataConsumer created [dataConsumerId:%s, dataProducerId:%s]",
				  dataConsumerId.c_str(),
				  dataProducerId.c_str());

				const auto dumpOffset = dataConsumer->FillBuffer(request->GetBufferBuilder());

				request->Accept(dumpOffset);

				if (dataConsumer->GetType() == RTC::DataConsumerTypes::Type::SCTP)
				{
					// Tell to the SCTP association.
					this->sctpAssociation->MayConnect();
				}

				break;
			}

			case Channel::ChannelRequest::Method::TransportEnableTraceEvent:
			{
				const auto* const body = request->data->body_as<FBS::RTC::TransportEnableTraceEventRequest>();

				// This may throw.
				this->traceEventTypes = FbsConversions::TransportTraceEventTypesFromFbs(body->events());

				request->Accept();

				break;
			}

			case Channel::ChannelRequest::Method::TransportCloseProducer:
			{
				const auto* const body = request->data->body_as<FBS::RTC::TransportCloseProducerRequest>();

				// This may throw.
				RTC::Producer* const producer =
				  AssertAndGetProducerById(body->producerId()->str(), request->methodStr);

				// Remove it from the map. The extracted entry also keeps the Producer
				// alive, so `producer` remains valid below, and deletes it when leaving
				// this block.
				const auto extractedProducer = this->mapProducers.extract(producer->id);

				// Remove it from the RtpListener.
				this->rtpListener.RemoveProducer(producer);

				// Remove the capture time estimator of its sender once its last Producer
				// is gone.
				{
					const auto& cname = producer->GetRtpParameters().rtcp.cname;

					const bool cnameStillInUse = std::ranges::any_of(
					  this->mapProducers,
					  [&cname](const std::pair<std::string, std::unique_ptr<RTC::Producer>>& kv) -> bool
					  {
						  const auto* const otherProducer = kv.second.get();

						  return otherProducer->GetRtpParameters().rtcp.cname == cname;
					  });

					if (!cnameStillInUse)
					{
						this->mapCnameRemoteCaptureTimeEstimator.erase(cname);
					}
				}

				// Tell the child class to clear associated SSRCs.
				for (const auto& [rtpStream, mappedSsrc] : producer->GetRtpStreams())
				{
					RecvStreamClosed(rtpStream->GetSsrc());

					if (this->receiverTransportCongestionController)
					{
						this->receiverTransportCongestionController->RemoveStream(rtpStream->GetSsrc());
					}

					if (const auto rtxSsrc = rtpStream->GetRtxSsrc(); rtxSsrc.has_value())
					{
						RecvStreamClosed(rtxSsrc.value());

						if (this->receiverTransportCongestionController)
						{
							this->receiverTransportCongestionController->RemoveStream(rtxSsrc.value());
						}
					}
				}

				// Notify the listener.
				this->listener->OnTransportProducerClosed(this, producer);

				MS_DEBUG_DEV("Producer closed [producerId:%s]", producer->id.c_str());

				request->Accept();

				break;
			}

			case Channel::ChannelRequest::Method::TransportCloseConsumer:
			{
				const auto* const body = request->data->body_as<FBS::RTC::TransportCloseConsumerRequest>();

				// This may throw.
				RTC::Consumer* const consumer =
				  AssertAndGetConsumerById(body->consumerId()->str(), request->methodStr);

				// Remove it from the maps. The extracted entry also keeps the Consumer
				// alive, so `consumer` remains valid below, and deletes it when leaving
				// this block.
				const auto extractedConsumer = this->mapConsumers.extract(consumer->id);

				for (const auto ssrc : consumer->GetMediaSsrcs())
				{
					this->mapSsrcConsumer.erase(ssrc);

					// Tell the child class to clear associated SSRCs.
					SendStreamClosed(ssrc);
				}

				for (const auto ssrc : consumer->GetRtxSsrcs())
				{
					this->mapRtxSsrcConsumer.erase(ssrc);

					// Tell the child class to clear associated SSRCs.
					SendStreamClosed(ssrc);
				}

				// Notify the listener.
				this->listener->OnTransportConsumerClosed(this, consumer);

				MS_DEBUG_DEV("Consumer closed [consumerId:%s]", consumer->id.c_str());

				request->Accept();

				// What this one was putting in the link goes to whoever can use it, and
				// what the remaining Consumers want is now less, which is an input of the
				// probing.
				if (this->senderTransportCongestionController)
				{
					DistributeAvailableOutgoingBitrate();
					ComputeOutgoingDesiredBitrate();
				}

				break;
			}

			case Channel::ChannelRequest::Method::TransportCloseDataProducer:
			{
				if (!this->sctpAssociation && !this->direct)
				{
					MS_THROW_ERROR("cannot close DataProducer, SCTP not enabled and not a direct Transport");
				}

				const auto* const body =
				  request->data->body_as<FBS::RTC::TransportCloseDataProducerRequest>();

				// This may throw.
				RTC::DataProducer* const dataProducer =
				  AssertAndGetDataProducerById(body->dataProducerId()->str(), request->methodStr);

				// Remove it from the map. The extracted entry also keeps the
				// DataProducer alive, so `dataProducer` remains valid below, and deletes
				// it when leaving this block.
				const auto extractedDataProducer = this->mapDataProducers.extract(dataProducer->id);

				if (dataProducer->GetType() == RTC::DataProducerTypes::Type::SCTP)
				{
					// Remove it from the SctpListener.
					this->sctpListener.RemoveDataProducer(dataProducer);
				}

				// https://datatracker.ietf.org/doc/html/rfc8831#section-6.7
				//
				// "Closing of a data channel MUST be signaled by resetting the corresponding
				// outgoing streams [RFC6525]. This means that if one side decides to close
				// the data channel, it resets the corresponding outgoing stream. When the
				// peer sees that an incoming stream was reset, it also resets its
				// corresponding outgoing stream."
				if (this->sctpAssociation && this->sctpAssociation->IsDataChannel())
				{
					this->sctpAssociation->ResetStreams(
					  std::array<uint16_t, 1>{ dataProducer->GetSctpStreamParameters().streamId });
				}

				// Notify the listener.
				this->listener->OnTransportDataProducerClosed(this, dataProducer);

				MS_DEBUG_DEV("DataProducer closed [dataProducerId:%s]", dataProducer->id.c_str());

				request->Accept();

				break;
			}

			case Channel::ChannelRequest::Method::TransportCloseDataConsumer:
			{
				if (!this->sctpAssociation && !this->direct)
				{
					MS_THROW_ERROR("cannot close DataConsumer, SCTP not enabled and not a direct Transport");
				}

				const auto* const body =
				  request->data->body_as<FBS::RTC::TransportCloseDataConsumerRequest>();

				// This may throw.
				RTC::DataConsumer* const dataConsumer =
				  AssertAndGetDataConsumerById(body->dataConsumerId()->str(), request->methodStr);

				// Remove it from the maps. The extracted entry also keeps the
				// DataConsumer alive, so `dataConsumer` remains valid below, and deletes
				// it when leaving this block.
				const auto extractedDataConsumer = this->mapDataConsumers.extract(dataConsumer->id);

				if (dataConsumer->GetType() == RTC::DataConsumerTypes::Type::SCTP)
				{
					this->mapSctpStreamIdDataConsumers.erase(dataConsumer->GetSctpStreamParameters().streamId);
				}

				if (this->sctpAssociation)
				{
					// NOTE: This must be called after removing data consumers from the maps,
					// otherwise if `OnAssociationStreamBufferedAmountLow()` was triggered it
					// would end up emitting an event associated to an already closed data
					// consumer.
					this->sctpAssociation->ResetStreams(
					  std::array<uint16_t, 1>{ dataConsumer->GetSctpStreamParameters().streamId });
				}

				// Notify the listener.
				this->listener->OnTransportDataConsumerClosed(this, dataConsumer);

				MS_DEBUG_DEV("DataConsumer closed [dataConsumerId:%s]", dataConsumer->id.c_str());

				request->Accept();

				break;
			}

			default:
			{
				MS_THROW_ERROR(
				  "unknown method '%.*s'",
				  static_cast<int>(request->methodStr.size()),
				  request->methodStr.data());
			}
		}
	}

	void Transport::HandleNotification(Channel::ChannelNotification* notification)
	{
		MS_TRACE();

		MS_ERROR(
		  "unknown event '%.*s'",
		  static_cast<int>(notification->eventStr.size()),
		  notification->eventStr.data());
	}

	flatbuffers::Offset<FBS::RTC::TransportBaseDump> Transport::FillBufferBase(
	  flatbuffers::FlatBufferBuilder& builder) const
	{
		MS_TRACE();

		// Add producerIds.
		std::vector<flatbuffers::Offset<flatbuffers::String>> producerIds;

		for (const auto& [producerId, producer] : this->mapProducers)
		{
			producerIds.emplace_back(builder.CreateString(producerId));
		}

		// Add consumerIds.
		std::vector<flatbuffers::Offset<flatbuffers::String>> consumerIds;

		for (const auto& [consumerId, consumer] : this->mapConsumers)
		{
			consumerIds.emplace_back(builder.CreateString(consumerId));
		}

		// Add mapSsrcConsumerId.
		std::vector<flatbuffers::Offset<FBS::RTC::TransportSsrcConsumerEntry>> mapSsrcConsumerId;

		for (const auto& [ssrc, consumer] : this->mapSsrcConsumer)
		{
			mapSsrcConsumerId.emplace_back(
			  FBS::RTC::CreateTransportSsrcConsumerEntryDirect(builder, ssrc, consumer->id.c_str()));
		}

		// Add mapRtxSsrcConsumerId.
		std::vector<flatbuffers::Offset<FBS::RTC::TransportSsrcConsumerEntry>> mapRtxSsrcConsumerId;

		for (const auto& [ssrc, consumer] : this->mapRtxSsrcConsumer)
		{
			mapRtxSsrcConsumerId.emplace_back(
			  FBS::RTC::CreateTransportSsrcConsumerEntryDirect(builder, ssrc, consumer->id.c_str()));
		}

		// Add dataProducerIds.
		std::vector<flatbuffers::Offset<flatbuffers::String>> dataProducerIds;

		for (const auto& [dataProducerId, dataProducer] : this->mapDataProducers)
		{
			dataProducerIds.emplace_back(builder.CreateString(dataProducerId));
		}

		// Add dataConsumerIds.
		std::vector<flatbuffers::Offset<flatbuffers::String>> dataConsumerIds;

		for (const auto& [dataConsumerId, dataConsumer] : this->mapDataConsumers)
		{
			dataConsumerIds.emplace_back(builder.CreateString(dataConsumerId));
		}

		// Add recvRtpExtensionMapping. An id of 0 means that the extension is not
		// mapped, so it is not written.
		const auto extensionId = [](uint8_t id) -> flatbuffers::Optional<uint8_t>
		{
			return id != 0 ? flatbuffers::Optional<uint8_t>(id) : flatbuffers::nullopt;
		};
		const auto& mapping                = this->recvRtpExtensionMapping;
		const auto recvRtpExtensionMapping = FBS::RTC::RTP::Types::CreateExtensionMapping(
		  builder,
		  extensionId(mapping.mid),
		  extensionId(mapping.rid),
		  extensionId(mapping.rrid),
		  extensionId(mapping.absSendTime),
		  extensionId(mapping.transportWideCc01),
		  extensionId(mapping.ssrcAudioLevel),
		  extensionId(mapping.dependencyDescriptor),
		  extensionId(mapping.videoOrientation),
		  extensionId(mapping.absCaptureTime),
		  extensionId(mapping.playoutDelay),
		  extensionId(mapping.mediasoupPacketId));

		const auto rtpListenerOffset = this->rtpListener.FillBuffer(builder);

		flatbuffers::Offset<FBS::RTC::SCTP::Types::SctpParameters> sctpParameters;
		FBS::RTC::SCTP::Types::SctpState sctpState{ FBS::RTC::SCTP::Types::SctpState::NEW };
		flatbuffers::Offset<FBS::RTC::SCTP::Types::SctpNegotiatedCapabilities> sctpNegotiatedCapabilities;

		// Add sctpListener.
		flatbuffers::Offset<FBS::RTC::SctpListenerDump> sctpListener;

		if (this->sctpAssociation)
		{
			// Add sctpParameters.
			sctpParameters = this->sctpAssociation->FillBuffer(builder);

			// Add sctpState.
			sctpState = FbsConversions::SctpStateToFbs(this->sctpAssociation->GetAssociationState());

			// Add sctpNegotiatedCapabilities.
			sctpNegotiatedCapabilities = FBS::RTC::SCTP::Types::CreateSctpNegotiatedCapabilities(
			  builder,
			  this->sctpAssociation->GetNegotiatedMaxOutboundStreams(),
			  this->sctpAssociation->GetNegotiatedMaxInboundStreams());

			// Add sctpListener.
			sctpListener = this->sctpListener.FillBuffer(builder);
		}

		// Add traceEventTypes.
		const auto traceEventTypes = FbsConversions::TransportTraceEventTypesToFbs(this->traceEventTypes);

		return FBS::RTC::CreateTransportBaseDumpDirect(
		  builder,
		  this->id.c_str(),
		  this->direct,
		  std::addressof(producerIds),
		  std::addressof(consumerIds),
		  std::addressof(mapSsrcConsumerId),
		  std::addressof(mapRtxSsrcConsumerId),
		  std::addressof(dataProducerIds),
		  std::addressof(dataConsumerIds),
		  recvRtpExtensionMapping,
		  rtpListenerOffset,
		  this->maxSendMessageSize,
		  this->maxReceiveMessageSize,
		  sctpParameters,
		  this->sctpAssociation ? flatbuffers::Optional<FBS::RTC::SCTP::Types::SctpState>(sctpState)
			                      : flatbuffers::nullopt,
		  sctpNegotiatedCapabilities,
		  sctpListener,
		  std::addressof(traceEventTypes));
	}

	void Transport::FillBufferStats(
	  flatbuffers::FlatBufferBuilder& builder, RTC::StatsCollector& statsCollector)
	{
		MS_TRACE();

		const int64_t nowMs     = this->shared->GetTimeMs();
		const auto createString = [&builder](const std::optional<std::string_view>& value)
		  -> flatbuffers::Offset<flatbuffers::String>
		{
			if (!value.has_value())
			{
				return 0;
			}

			return builder.CreateString(value.value());
		};

		PerTransportStats perTransportStats;

		FillPerTransportStats(perTransportStats);

		// Add transport stats.
		const auto idOffset = builder.CreateString(this->statsId);
		const auto iceLocalUsernameFragmentOffset =
		  createString(perTransportStats.iceLocalUsernameFragment);
		const auto selectedTupleIdOffset = createString(perTransportStats.selectedTupleId);
		const auto dtlsRoleOffset        = createString(
		  perTransportStats.dtlsRole.has_value()
		    ? std::optional<std::string_view>(
		        RTC::DTLS::Types::DtlsRoleToStatsString(perTransportStats.dtlsRole.value()))
		    : std::nullopt);
		const auto tlsVersionOffset = createString(
		  perTransportStats.tlsVersion.has_value()
		    ? std::optional<std::string_view>(
		        RTC::DTLS::Types::DtlsVersionToString(perTransportStats.tlsVersion.value()))
		    : std::nullopt);
		const auto dtlsCipherOffset          = createString(perTransportStats.dtlsCipher);
		const auto tlsGroupOffset            = createString(perTransportStats.tlsGroup);
		const auto localCertificateIdOffset  = createString(perTransportStats.localCertificateId);
		const auto remoteCertificateIdOffset = createString(perTransportStats.remoteCertificateId);
		const auto srtpCipherOffset          = createString(
		  perTransportStats.srtpCipher.has_value()
		    ? std::optional<std::string_view>(RTC::SRTP::Types::SrtpCryptoSuiteToProtectionProfileString(
		        perTransportStats.srtpCipher.value()))
		    : std::nullopt);
		const auto availableIncomingBitrate =
		  this->receiverTransportCongestionController
		    ? this->receiverTransportCongestionController->GetAvailableBitrate()
		    : std::nullopt;
		const auto lastRttMs = this->rttCalculator.GetLastRttMs();

		const auto transportStatsOffset = FBS::RTC::CreateTransportStats(
		  builder,
		  /*id*/
		  idOffset,
		  /*timestamp*/
		  this->shared->GetTimeEpochMs(),
		  /*packetsReceived*/
		  this->packetsReceived,
		  /*packetsSent*/
		  this->packetsSent,
		  /*bytesReceived*/
		  this->recvTransmission.GetBytes(),
		  /*bytesSent*/
		  this->sendTransmission.GetBytes(),
		  /*recvBitrate*/
		  static_cast<uint64_t>(this->recvTransmission.GetRate(nowMs).value_or(0)),
		  /*sendBitrate*/
		  static_cast<uint64_t>(this->sendTransmission.GetRate(nowMs).value_or(0)),
		  /*rtpBytesReceived*/
		  this->recvRtpTransmission.GetBytes(),
		  /*rtpBytesSent*/
		  this->sendRtpTransmission.GetBytes(),
		  /*recvRtpBitrate*/
		  static_cast<uint64_t>(this->recvRtpTransmission.GetBitrate(nowMs).value_or(0)),
		  /*sendRtpBitrate*/
		  static_cast<uint64_t>(this->sendRtpTransmission.GetBitrate(nowMs).value_or(0)),
		  /*retransmittedRtpBytesReceived*/
		  this->recvRetransmittedRtpTransmission.GetBytes(),
		  /*retransmittedRtpBytesSent*/
		  this->sendRetransmittedRtpTransmission.GetBytes(),
		  /*recvRetransmittedRtpBitrate*/
		  static_cast<uint64_t>(this->recvRetransmittedRtpTransmission.GetBitrate(nowMs).value_or(0)),
		  /*sendRetransmittedRtpBitrate*/
		  static_cast<uint64_t>(this->sendRetransmittedRtpTransmission.GetBitrate(nowMs).value_or(0)),
		  /*probationRtpBytesSent*/
		  this->sendRtpProbationTransmission.GetBytes(),
		  /*sendProbationRtpBitrate*/
		  static_cast<uint64_t>(this->sendRtpProbationTransmission.GetBitrate(nowMs).value_or(0)),
		  /*availableOutgoingBitrate*/
		  this->senderTransportCongestionController
		    ? flatbuffers::Optional<uint64_t>(
		        static_cast<uint64_t>(this->senderTransportCongestionController->GetAvailableBitrate()))
		    : flatbuffers::nullopt,
		  /*availableIncomingBitrate*/
		  availableIncomingBitrate.has_value()
		    ? flatbuffers::Optional<uint64_t>(static_cast<uint64_t>(availableIncomingBitrate.value()))
		    : flatbuffers::nullopt,
		  /*roundTripTime*/
		  lastRttMs.has_value()
		    ? flatbuffers::Optional<double>(static_cast<double>(lastRttMs.value()) / 1000.0)
		    : flatbuffers::nullopt,
		  /*iceRole*/
		  perTransportStats.iceRole.has_value()
		    ? flatbuffers::Optional<FBS::RTC::ICE::Types::IceRole>(
		        FbsConversions::IceRoleToFbs(perTransportStats.iceRole.value()))
		    : flatbuffers::nullopt,
		  /*iceLocalUsernameFragment*/
		  iceLocalUsernameFragmentOffset,
		  /*iceState*/
		  perTransportStats.iceState.has_value()
		    ? flatbuffers::Optional<FBS::RTC::ICE::Types::IceState>(
		        FbsConversions::IceStateToFbs(perTransportStats.iceState.value()))
		    : flatbuffers::nullopt,
		  /*selectedTupleId*/
		  selectedTupleIdOffset,
		  /*selectedTupleChanges*/
		  perTransportStats.selectedTupleChanges,
		  /*dtlsState*/
		  perTransportStats.dtlsState.has_value()
		    ? flatbuffers::Optional<FBS::RTC::DTLS::Types::DtlsState>(
		        FbsConversions::DtlsStateToFbs(perTransportStats.dtlsState.value()))
		    : flatbuffers::nullopt,
		  /*dtlsRole*/
		  dtlsRoleOffset,
		  /*tlsVersion*/
		  tlsVersionOffset,
		  /*dtlsCipher*/
		  dtlsCipherOffset,
		  /*tlsGroup*/
		  tlsGroupOffset,
		  /*localCertificateId*/
		  localCertificateIdOffset,
		  /*remoteCertificateId*/
		  remoteCertificateIdOffset,
		  /*srtpCipher*/
		  srtpCipherOffset,
		  /*sctpState*/
		  this->sctpAssociation
		    ? flatbuffers::Optional<FBS::RTC::SCTP::Types::SctpState>(
		        FbsConversions::SctpStateToFbs(this->sctpAssociation->GetAssociationState()))
		    : flatbuffers::nullopt);

		statsCollector.Add(
		  builder, FBS::RTC::StatsCollectorStatsData::TransportStats, transportStatsOffset.Union());

		// Add sctp-transport stats, only while the SCTP association is connected.
		if (this->sctpAssociation && this->sctpAssociation->GetAssociationState() == RTC::SCTP::Types::AssociationState::CONNECTED)
		{
			const auto metrics = this->sctpAssociation->MakeMetrics();

			// NOTE: A connected SCTP association always has metrics.
			MS_ASSERT(metrics.has_value(), "connected SCTP association without metrics");

			const auto& metricsValue               = metrics.value();
			const std::string sctpTransportStatsId = "sctp-transport-" + this->id;
			const flatbuffers::Optional<double> smoothedRoundTripTime =
			  metricsValue.srttMs.has_value()
			    ? flatbuffers::Optional<double>(static_cast<double>(metricsValue.srttMs.value()) / 1000.0)
			    : flatbuffers::nullopt;

			const auto statsOffset = FBS::RTC::CreateSctpTransportStatsDirect(
			  builder,
			  /*id*/
			  sctpTransportStatsId.c_str(),
			  /*timestamp*/
			  this->shared->GetTimeEpochMs(),
			  /*transportId*/
			  this->statsId.c_str(),
			  /*state*/
			  FbsConversions::SctpStateToFbs(RTC::SCTP::Types::AssociationState::CONNECTED),
			  /*smoothedRoundTripTime*/
			  smoothedRoundTripTime,
			  /*congestionWindow*/
			  static_cast<uint64_t>(metricsValue.cwndBytes),
			  /*receiverWindow*/
			  metricsValue.peerRwndBytes,
			  /*mtu*/
			  static_cast<uint32_t>(RTC::Consts::OutgoingSctpPacketMaxSize),
			  /*unackData*/
			  static_cast<uint64_t>(metricsValue.unackDataCount),
			  /*packetsSent*/
			  metricsValue.txPacketsCount,
			  /*packetsReceived*/
			  metricsValue.rxPacketsCount,
			  /*messagesSent*/
			  metricsValue.txMessagesCount,
			  /*messagesReceived*/
			  metricsValue.rxMessagesCount,
			  /*retransmittedPacketsSent*/
			  metricsValue.rtxPacketsCount,
			  /*retransmittedBytesSent*/
			  metricsValue.rtxBytesCount);

			statsCollector.Add(
			  builder, FBS::RTC::StatsCollectorStatsData::SctpTransportStats, statsOffset.Union());
		}
	}

	void Transport::SetDestroying()
	{
		MS_TRACE();

		if (this->sctpAssociation)
		{
			// NOTE: We don't invoke `Shutdown()` but `Close()` in the SCTP association
			// because at this point we are closing everything and we won't have any
			// chance to complete the SCTP SHUTDOWN + SHUTDOWN_ACK + SHUTDOWN_COMPLETE
			// dance, so we invoke `Close()` which just sends a SCTP ABORT.
			this->sctpAssociation->Close();
		}

		this->isDestroying = true;
	}

	void Transport::Connected()
	{
		MS_TRACE();

		// NOTE: This goes before telling the Consumers, since the round below needs
		// someone to say how much there is to give out.
		MayCreateOrUpdateSenderTransportCongestionController();
		MayCreateReceiverTransportCongestionController();

		// Tell all Consumers.
		for (const auto& [consumerId, consumer] : this->mapConsumers)
		{
			consumer->TransportConnected();
		}

		// A Consumer offers nothing until its transport is connected, so this is the
		// first instant there is anything to give out. It goes here, once they have all
		// been told, rather than in each Consumer as it is told: that would hand the
		// whole bitrate to the first one and take most of it back on the next round,
		// with a key frame requested on each turn.
		//
		// NOTE: There may be no controller, since a Transport that connects before its
		// first Consumer gets one in `HandleRequest()` instead.
		if (this->senderTransportCongestionController)
		{
			DistributeAvailableOutgoingBitrate();
			ComputeOutgoingDesiredBitrate();
		}

		// Start the RTCP timer.
		this->rtcpTimer->Start(RTC::Consts::MaxVideoRtcpIntervalMs / 2);

		// Tell the SctpAssociation.
		// NOTE: This must be the last step, since sending the SCTP INIT may make the
		// transport disconnect (`WebRtcTransport::OnDtlsTransportClosed()` calls
		// `Transport::Disconnected()` if the DTLS session fails while sending it),
		// which must undo everything done above.
		if (this->sctpAssociation)
		{
			this->sctpAssociation->MayConnect();
		}
	}

	void Transport::Disconnected()
	{
		MS_TRACE();

		// Tell all Consumers.
		for (const auto& [consumerId, consumer] : this->mapConsumers)
		{
			consumer->TransportDisconnected();
		}

		// Stop the RTCP timer.
		this->rtcpTimer->Stop();

		if (this->senderTransportCongestionController)
		{
			// NOTE: Telling it that the network is gone does not stop the probing by
			// itself, since the estimator keeps deciding whether a burst is due.
			this->senderTransportCongestionController->SetEnableProbing(false);
			this->senderTransportCongestionController->SetNetworkAvailable(false);
		}
	}

	void Transport::RouteChanged()
	{
		MS_TRACE();

		// NOTE: Before being connected there is no controller yet, and the one
		// created later takes the overhead of the path in use at that moment.
		if (this->senderTransportCongestionController)
		{
			// The new path may differ in IP version or in UDP vs TCP, and so in the
			// bytes each packet carries on top of its own length.
			this->senderTransportCongestionController->SetPacketOverhead(GetPacketOverhead());
		}
	}

	void Transport::PacketOverheadChanged()
	{
		MS_TRACE();

		// NOTE: Before being connected there is no controller yet, and the one
		// created later takes the overhead in use at that moment.
		if (this->senderTransportCongestionController)
		{
			this->senderTransportCongestionController->SetPacketOverhead(GetPacketOverhead());
		}
	}

	void Transport::PacketReceived(size_t len)
	{
		MS_TRACE();

		++this->packetsReceived;
		this->recvTransmission.Update(len, this->shared->GetTimeMs());
	}

	void Transport::PacketSent(size_t len)
	{
		MS_TRACE();

		++this->packetsSent;
		this->sendTransmission.Update(len, this->shared->GetTimeMs());
	}

	void Transport::ReceiveRtpPacket(RTC::RTP::Packet* packet, int64_t receivedAtUs)
	{
		MS_TRACE();

#ifdef MS_RTC_LOGGER_RTP
		packet->logger.timeMs           = Utils::Time::TimeUsToMs(receivedAtUs);
		packet->logger.recvTransportId  = this->id;
		packet->logger.recvRtpTimestamp = packet->GetTimestamp();
		packet->logger.recvSeqNumber    = packet->GetSequenceNumber();
#endif

		// Apply the Transport RTP header extension ids so the RTP listener can use
		// them.
		packet->SetExtensionMapping(this->recvRtpExtensionMapping);

		// Get the associated Producer.
		RTC::Producer* const producer = this->rtpListener.GetProducer(packet);

		// NOTE: Done before giving up on a packet with no Producer, since its
		// arrival still has to be reported back. A remote peer may well close a
		// Producer over a path of its own while its packets are still in flight,
		// and a hole in the transport-cc feedback would tell it that the link lost
		// them.
		if (this->receiverTransportCongestionController)
		{
			this->receiverTransportCongestionController->ReceiveRtpPacket(
			  packet,
			  producer ? std::optional<RTC::RTP::Types::MediaKind>(producer->GetKind()) : std::nullopt,
			  receivedAtUs);
		}

		if (!producer)
		{
#ifdef MS_RTC_LOGGER_RTP
			packet->logger.Discarded(RTC::RtcLogger::RtpPacket::DiscardReason::PRODUCER_NOT_FOUND);
#endif

			MS_WARN_TAG(
			  rtp,
			  "no suitable Producer for received RTP packet [ssrc:%" PRIu32 ", payloadType:%" PRIu8 "]",
			  packet->GetSsrc(),
			  packet->GetPayloadType());

			// Tell the child class to remove this SSRC.
			RecvStreamClosed(packet->GetSsrc());

			return;
		}

		// MS_DEBUG_DEV(
		//   "RTP packet received [ssrc:%" PRIu32 ", payloadType:%" PRIu8 ", producerId:%s]",
		//   packet->GetSsrc(),
		//   packet->GetPayloadType(),
		//   producer->id.c_str());

		// The Producer modifies the packet (RTX decoding, header extensions), so
		// the lengths it arrived with are taken before.
		const size_t packetLength  = packet->GetLength() + GetRecvRtpTrailerLength();
		const size_t payloadLength = packet->GetPayloadLength();

		// Pass the RTP packet to the corresponding Producer.
		const auto result = producer->ReceiveRtpPacket(packet, receivedAtUs);

		switch (result)
		{
			case RTC::Producer::ReceiveRtpPacketResult::MEDIA:
			{
				this->recvRtpTransmission.Update(packetLength, payloadLength);

				break;
			}

			case RTC::Producer::ReceiveRtpPacketResult::RETRANSMISSION:
			{
				this->recvRetransmittedRtpTransmission.Update(packetLength, payloadLength);

				break;
			}

			case RTC::Producer::ReceiveRtpPacketResult::STREAM_NOT_FOUND:
			{
				// Forget this SSRC if it was just learned from the MID or RID of the
				// packet, so that a peer cannot make the table grow without bound.
				this->rtpListener.RemoveSsrc(packet->GetSsrc());

				// Tell the child class to remove this SSRC.
				RecvStreamClosed(packet->GetSsrc());

				break;
			}
		}
	}

	void Transport::ReceiveRtpPacketFailedDecryption(const RTC::RTP::Packet* packet)
	{
		MS_TRACE();

		const uint32_t ssrc           = packet->GetSsrc();
		RTC::Producer* const producer = this->rtpListener.GetProducer(ssrc);

		if (!producer)
		{
			return;
		}

		producer->ReceiveRtpPacketFailedDecryption(ssrc);
	}

	void Transport::ReceiveRtcpCompoundPacket(
	  const RTC::RTCP::CompoundPacket* compoundPacket, int64_t receivedAtUs)
	{
		MS_TRACE();

		// Handle each RTCP packet.
		for (auto it = compoundPacket->PacketsBegin(); it != compoundPacket->PacketsEnd(); ++it)
		{
			const RTC::RTCP::Packet* const packet = *it;

			HandleRtcpPacket(packet, receivedAtUs);
		}
	}

	void Transport::ReceiveSctpData(const uint8_t* data, size_t len, int64_t receivedAtUs)
	{
		MS_TRACE();

		if (!this->sctpAssociation)
		{
			MS_DEBUG_TAG(sctp, "ignoring SCTP packet (SCTP not enabled)");

			return;
		}

		// Pass it to the SctpAssociation.
		this->sctpAssociation->ReceiveSctpData(data, len, receivedAtUs);
	}

	void Transport::SendSctpMessage(
	  RTC::DataConsumer* dataConsumer, RTC::SCTP::Message message, onMessageQueuedCallback cb)
	{
		MS_TRACE();

		// NOTE: The `message` must already have its `streamId` pointing to the same
		// as in the `dataConsumer` if its type is "sctp", or 0 otherwise.

		// NOTE: The thrown error is the answer here, so `cb` is deliberately not
		// invoked: whoever built it already replies to the channel request from
		// within it, and the caught error replies again, which would abort.
		if (!this->sctpAssociation)
		{
			MS_THROW_ERROR("SCTP not enabled");
		}

		const auto& sctpStreamParameters = dataConsumer->GetSctpStreamParameters();
		const RTC::SCTP::SendMessageOptions sendMessageOptions{
			.unordered = !sctpStreamParameters.ordered,
			.lifetimeMs =
			  sctpStreamParameters.ordered || !sctpStreamParameters.maxPacketLifeTime.has_value()
			    ? std::nullopt
			    : std::optional<int64_t>(sctpStreamParameters.maxPacketLifeTime.value()),
			.maxRetransmissions =
			  sctpStreamParameters.ordered ? std::nullopt : sctpStreamParameters.maxRetransmits
			// NOTE: We don't set `lifecyleId` in production.
		};

		const auto sendStatus =
		  this->sctpAssociation->SendMessage(std::move(message), sendMessageOptions);

		switch (sendStatus)
		{
			case RTC::SCTP::Types::SendMessageStatus::SUCCESS:
			{
				if (cb)
				{
					cb(true, /*isSendBufferFull*/ false);
				}

				break;
			}

			case RTC::SCTP::Types::SendMessageStatus::ERROR_RESOURCE_EXHAUSTION:
			{
				const auto sendStatusStringView = RTC::SCTP::Types::SendMessageStatusToString(sendStatus);

				MS_WARN_2TAGS(
				  sctp,
				  message,
				  "failed to send SCTP message [sendStatus:%.*s]",
				  static_cast<int>(sendStatusStringView.size()),
				  sendStatusStringView.data());

				if (cb)
				{
					cb(false, /*isSendBufferFull*/ true);
				}

				dataConsumer->SctpSendBufferFull();

				break;
			}

			default:
			{
				const auto sendStatusStringView = RTC::SCTP::Types::SendMessageStatusToString(sendStatus);

				MS_WARN_2TAGS(
				  sctp,
				  message,
				  "failed to send SCTP message [sendStatus:%.*s]",
				  static_cast<int>(sendStatusStringView.size()),
				  sendStatusStringView.data());

				if (cb)
				{
					cb(false, /*isSendBufferFull*/ false);
				}

				break;
			}
		}
	}

	RTC::Producer* Transport::AssertAndGetProducerById(
	  const std::string& producerId, std::string_view method) const
	{
		MS_TRACE();

		const auto it = this->mapProducers.find(producerId);

		if (it == this->mapProducers.end())
		{
			MS_THROW_NOT_FOUND_ERROR(
			  "Producer not found [method:%.*s]", static_cast<int>(method.size()), method.data());
		}

		auto* const producer = it->second.get();

		return producer;
	}

	RTC::Consumer* Transport::AssertAndGetConsumerById(
	  const std::string& consumerId, std::string_view method) const
	{
		MS_TRACE();

		const auto it = this->mapConsumers.find(consumerId);

		if (it == this->mapConsumers.end())
		{
			MS_THROW_NOT_FOUND_ERROR(
			  "Consumer not found [method:%.*s]", static_cast<int>(method.size()), method.data());
		}

		auto* const consumer = it->second.get();

		return consumer;
	}

	RTC::Consumer* Transport::GetConsumerByMediaSsrc(uint32_t ssrc) const
	{
		MS_TRACE();

		const auto mapSsrcConsumerIt = this->mapSsrcConsumer.find(ssrc);

		if (mapSsrcConsumerIt == this->mapSsrcConsumer.end())
		{
			return nullptr;
		}

		auto* const consumer = mapSsrcConsumerIt->second;

		return consumer;
	}

	RTC::Consumer* Transport::GetConsumerByRtxSsrc(uint32_t ssrc) const
	{
		MS_TRACE();

		const auto mapRtxSsrcConsumerIt = this->mapRtxSsrcConsumer.find(ssrc);

		if (mapRtxSsrcConsumerIt == this->mapRtxSsrcConsumer.end())
		{
			return nullptr;
		}

		auto* const consumer = mapRtxSsrcConsumerIt->second;

		return consumer;
	}

	RTC::DataProducer* Transport::AssertAndGetDataProducerById(
	  const std::string& dataProducerId, std::string_view method) const
	{
		MS_TRACE();

		const auto it = this->mapDataProducers.find(dataProducerId);

		if (it == this->mapDataProducers.end())
		{
			MS_THROW_NOT_FOUND_ERROR(
			  "DataProducer not found [method:%.*s]", static_cast<int>(method.size()), method.data());
		}

		auto* const dataProducer = it->second.get();

		return dataProducer;
	}

	RTC::DataConsumer* Transport::AssertAndGetDataConsumerById(
	  const std::string& dataConsumerId, std::string_view method) const
	{
		MS_TRACE();

		const auto it = this->mapDataConsumers.find(dataConsumerId);

		if (it == this->mapDataConsumers.end())
		{
			MS_THROW_NOT_FOUND_ERROR(
			  "DataConsumer not found [method:%.*s]", static_cast<int>(method.size()), method.data());
		}

		auto* const dataConsumer = it->second.get();

		return dataConsumer;
	}

	RTC::DataConsumer* Transport::GetSctpDataConsumerByStreamId(uint16_t streamId) const
	{
		MS_TRACE();

		const auto it = this->mapSctpStreamIdDataConsumers.find(streamId);

		if (it == this->mapSctpStreamIdDataConsumers.end())
		{
			return nullptr;
		}

		auto* const dataConsumer = it->second;

		return dataConsumer;
	}

	void Transport::CheckNoProducer(const std::string& producerId, std::string_view method) const
	{
		MS_TRACE();

		if (this->mapProducers.contains(producerId))
		{
			MS_THROW_ERROR(
			  "a Producer with same producerId already exists [method:%.*s]",
			  static_cast<int>(method.size()),
			  method.data());
		}
	}

	void Transport::CheckNoConsumer(const std::string& consumerId, std::string_view method) const
	{
		MS_TRACE();

		if (this->mapConsumers.contains(consumerId))
		{
			MS_THROW_ERROR(
			  "a Consumer with same consumerId already exists [method:%.*s]",
			  static_cast<int>(method.size()),
			  method.data());
		}
	}

	void Transport::CheckNoDataProducer(const std::string& dataProducerId, std::string_view method) const
	{
		MS_TRACE();

		if (this->mapDataProducers.contains(dataProducerId))
		{
			MS_THROW_ERROR(
			  "a DataProducer with same dataProducerId already exists [method:%.*s]",
			  static_cast<int>(method.size()),
			  method.data());
		}
	}

	void Transport::CheckNoDataConsumer(const std::string& dataConsumerId, std::string_view method) const
	{
		MS_TRACE();

		if (this->mapDataConsumers.contains(dataConsumerId))
		{
			MS_THROW_ERROR(
			  "a DataConsumer with same dataConsumerId already exists [method:%.*s]",
			  static_cast<int>(method.size()),
			  method.data());
		}
	}

	void Transport::CheckNoSctpDataConsumer(uint16_t streamId, std::string_view method) const
	{
		MS_TRACE();

		if (this->mapSctpStreamIdDataConsumers.contains(streamId))
		{
			MS_THROW_ERROR(
			  "an SCTP DataConsumer with same streamId %" PRIu16 " already exists [method:%.*s]",
			  streamId,
			  static_cast<int>(method.size()),
			  method.data());
		}
	}

	void Transport::HandleRtcpPacket(const RTC::RTCP::Packet* packet, int64_t receivedAtUs)
	{
		MS_TRACE();

		switch (packet->GetType())
		{
			case RTC::RTCP::Packet::PacketType::RR:
			{
				const auto* const receiverReportPacket =
				  static_cast<const RTC::RTCP::ReceiverReportPacket*>(packet);

				HandleRtcpReportBlocks(receiverReportPacket, receivedAtUs);

				break;
			}

			case RTC::RTCP::Packet::PacketType::PSFB:
			{
				const auto* const feedback =
				  static_cast<const RTC::RTCP::AnyPayloadSpecificFeedbackPacket*>(packet);

				switch (feedback->GetMessageType())
				{
					case RTC::RTCP::AnyPayloadSpecificFeedbackPacket::MessageType::PLI:
					{
						auto* const consumer = GetConsumerByMediaSsrc(feedback->GetMediaSsrc());

						if (feedback->GetMediaSsrc() == RTC::Consts::BweProbeRtpSsrc)
						{
							break;
						}
						else if (!consumer)
						{
							MS_DEBUG_TAG(
							  rtcp,
							  "no Consumer found for received PLI feedback packet "
							  "[sender ssrc:%" PRIu32 ", media ssrc:%" PRIu32 "]",
							  feedback->GetSenderSsrc(),
							  feedback->GetMediaSsrc());

							break;
						}

						MS_DEBUG_TAG(
						  rtcp,
						  "PLI received, requesting key frame for Consumer "
						  "[sender ssrc:%" PRIu32 ", media ssrc:%" PRIu32 "]",
						  feedback->GetSenderSsrc(),
						  feedback->GetMediaSsrc());

						consumer->ReceiveRtcpKeyFrameRequest(
						  RTC::RTCP::AnyPayloadSpecificFeedbackPacket::MessageType::PLI,
						  feedback->GetMediaSsrc());

						break;
					}

					case RTC::RTCP::AnyPayloadSpecificFeedbackPacket::MessageType::FIR:
					{
						const auto* const firPacket = static_cast<const RTC::RTCP::FirPacket*>(feedback);

						// Must iterate FIR items.
						for (const auto& item : firPacket->GetItems())
						{
							auto* const consumer = GetConsumerByMediaSsrc(item.ssrc);

							if (item.ssrc == RTC::Consts::BweProbeRtpSsrc)
							{
								continue;
							}
							else if (!consumer)
							{
								MS_DEBUG_TAG(
								  rtcp,
								  "no Consumer found for received FIR feedback packet "
								  "[sender ssrc:%" PRIu32 ", media ssrc:%" PRIu32 ", item ssrc:%" PRIu32 "]",
								  feedback->GetSenderSsrc(),
								  feedback->GetMediaSsrc(),
								  item.ssrc);

								continue;
							}

							MS_DEBUG_TAG(
							  rtcp,
							  "FIR received, requesting key frame for Consumer "
							  "[sender ssrc:%" PRIu32 ", media ssrc:%" PRIu32 ", item ssrc:%" PRIu32 "]",
							  feedback->GetSenderSsrc(),
							  feedback->GetMediaSsrc(),
							  item.ssrc);

							consumer->ReceiveRtcpKeyFrameRequest(feedback->GetMessageType(), item.ssrc);
						}

						break;
					}

					case RTC::RTCP::AnyPayloadSpecificFeedbackPacket::MessageType::AFB:
					{
						if (RTC::RTCP::RembPacket::IsRemb(feedback->GetBuffer(), feedback->GetLength()))
						{
							if (this->sendSupportsRemb && this->senderTransportCongestionController)
							{
								const auto* const rembPacket = static_cast<const RTC::RTCP::RembPacket*>(feedback);

								this->senderTransportCongestionController->ReceiveEstimatedBitrate(
								  rembPacket->GetBitrate());
							}

							break;
						}
						else
						{
							MS_DEBUG_TAG(
							  rtcp,
							  "ignoring unsupported feedback PS AFB packet "
							  "[sender ssrc:%" PRIu32 ", media ssrc:%" PRIu32 "]",
							  feedback->GetSenderSsrc(),
							  feedback->GetMediaSsrc());

							break;
						}
					}

					default:
					{
						MS_DEBUG_TAG(
						  rtcp,
						  "ignoring unsupported feedback PS packet "
						  "[message type:%" PRIu8 ", sender ssrc:%" PRIu32 ", media ssrc:%" PRIu32 "]",
						  static_cast<uint8_t>(feedback->GetMessageType()),
						  feedback->GetSenderSsrc(),
						  feedback->GetMediaSsrc());
					}
				}

				break;
			}

			case RTC::RTCP::Packet::PacketType::RTPFB:
			{
				const auto* const feedback =
				  static_cast<const RTC::RTCP::AnyTransportLayerFeedbackPacket*>(packet);
				auto* const consumer = GetConsumerByMediaSsrc(feedback->GetMediaSsrc());

				// If no Consumer is found and this is neither a Transport Feedback nor a
				// feedback for the probation SSRC, ignore it.
				if (
				  !consumer &&
				  feedback->GetMessageType() != RTC::RTCP::AnyTransportLayerFeedbackPacket::MessageType::TCC &&
				  feedback->GetMediaSsrc() != RTC::Consts::BweProbeRtpSsrc)
				{
					MS_DEBUG_TAG(
					  rtcp,
					  "no Consumer found for received feedback packet "
					  "[sender ssrc:%" PRIu32 ", media ssrc:%" PRIu32 "]",
					  feedback->GetSenderSsrc(),
					  feedback->GetMediaSsrc());

					break;
				}

				switch (feedback->GetMessageType())
				{
					case RTC::RTCP::AnyTransportLayerFeedbackPacket::MessageType::NACK:
					{
						// NACKs for the probation SSRC are legitimate but ignored on purpose.
						if (!consumer)
						{
							break;
						}

						const auto* const nackPacket = static_cast<const RTC::RTCP::NackPacket*>(feedback);

						consumer->ReceiveRtcpNackPacket(nackPacket);

						break;
					}

					case RTC::RTCP::AnyTransportLayerFeedbackPacket::MessageType::TCC:
					{
						const auto* const transportWideCcPacket =
						  static_cast<const RTC::RTCP::TransportWideCcPacket*>(feedback);

						if (this->sendSupportsTransportCc && this->senderTransportCongestionController)
						{
							this->senderTransportCongestionController->ReceiveTransportWideCcFeedback(
							  transportWideCcPacket, receivedAtUs);
						}

						break;
					}

					default:
					{
						MS_DEBUG_TAG(
						  rtcp,
						  "ignoring unsupported feedback RTP packet "
						  "[message type:%" PRIu8 ", sender ssrc:%" PRIu32 ", media ssrc:%" PRIu32 "]",
						  static_cast<uint8_t>(feedback->GetMessageType()),
						  feedback->GetSenderSsrc(),
						  feedback->GetMediaSsrc());
					}
				}

				break;
			}

			case RTC::RTCP::Packet::PacketType::SR:
			{
				const auto* const senderReportPacket =
				  static_cast<const RTC::RTCP::SenderReportPacket*>(packet);
				auto* const producer = this->rtpListener.GetProducer(senderReportPacket->GetSsrc());

				if (!producer)
				{
					MS_DEBUG_TAG(
					  rtcp,
					  "no Producer found for received Sender Report [ssrc:%" PRIu32 "]",
					  senderReportPacket->GetSsrc());
				}
				else
				{
					producer->ReceiveRtcpSenderReportPacket(senderReportPacket, receivedAtUs);
				}

				// A Sender Report also carries report blocks about the streams we send,
				// same as a Receiver Report.
				if (senderReportPacket->GetNumberOfReportBlocks() > 0)
				{
					HandleRtcpReportBlocks(senderReportPacket, receivedAtUs);
				}

				break;
			}

			case RTC::RTCP::Packet::PacketType::SDES:
			{
				// According to RFC 3550 section 6.1 "a CNAME item MUST be included in
				// each compound RTCP packet". So this is true even for compound
				// packets sent by endpoints that are not sending any RTP stream to us
				// (thus chunks in such a SDES will have an SSCR does not match with
				// any Producer created in this Transport).
				// Therefore, and given that we do nothing with SDES, just ignore them.

				break;
			}

			case RTC::RTCP::Packet::PacketType::BYE:
			{
				const auto* const byePacket = static_cast<const RTC::RTCP::ByePacket*>(packet);

				for (const auto ssrc : byePacket->GetSsrcs())
				{
					// A source that leaves expects no answer to its Receiver Reference Time.
					this->receivedReceiverReferenceTimes.erase(ssrc);

					auto* const producer = this->rtpListener.GetProducer(ssrc);

					if (producer)
					{
						producer->ReceiveRtcpBye(ssrc);
					}
				}

				break;
			}

			case RTC::RTCP::Packet::PacketType::XR:
			{
				const auto* const xrPacket = static_cast<const RTC::RTCP::XrPacket*>(packet);

				for (auto it = xrPacket->ExtendedReportsBegin(); it != xrPacket->ExtendedReportsEnd(); ++it)
				{
					const RTC::RTCP::ExtendedReport* const extendedReport = *it;

					switch (extendedReport->GetType())
					{
						case RTC::RTCP::ExtendedReport::BlockType::DLRR:
						{
							const auto* const dlrrExtendedReport =
							  static_cast<const RTC::RTCP::DlrrExtendedReport*>(extendedReport);

							for (const RTC::RTCP::DlrrExtendedReport::SubBlock& subBlock :
							     dlrrExtendedReport->GetSubBlocks())
							{
								// Only a sub-block that answers a Receiver Reference Time sent by
								// this Transport is about this Transport.
								if (subBlock.ssrc != this->rtcpSsrc)
								{
									continue;
								}

								// The round trip is the one of the path to the remote endpoint,
								// whatever SSRC it sends the XR packet with.
								auto* const producer = this->rtpListener.GetProducer(xrPacket->GetSsrc());
								std::optional<float> rttMs;

								// The XR packet comes with the SSRC of a stream of a Producer, which
								// keeps the round trip time as measured on it.
								if (producer)
								{
									rttMs =
									  producer->ReceiveRtcpDlrrSubBlock(xrPacket->GetSsrc(), subBlock, receivedAtUs);
								}
								// Otherwise it comes with a SSRC that the remote endpoint only uses
								// for RTCP. If no Receiver Reference Time from this Transport has
								// reached the remote endpoint yet, there is nothing to measure.
								else if (subBlock.lastReceiverReport != 0)
								{
									const Utils::Time::Ntp ntp =
									  Utils::Time::TimeUsToNtp(receivedAtUs + this->shared->GetNtpOffsetUs());
									const uint32_t compactNtp = Utils::Time::NtpToCompactNtp(ntp);

									// NOTE: The subtraction wraps around along with the compact NTP
									// representation, which is what the conversion expects.
									rttMs = static_cast<float>(Utils::Time::CompactNtpRttToTimeUs(
									          compactNtp - subBlock.delaySinceLastReceiverReport -
									          subBlock.lastReceiverReport)) /
									        1000;
								}

								if (rttMs.has_value())
								{
									this->rttCalculator.AddRtt(
									  static_cast<int64_t>(rttMs.value()), Utils::Time::TimeUsToMs(receivedAtUs));
								}
							}

							break;
						}

						case RTC::RTCP::ExtendedReport::BlockType::RRT:
						{
							const auto* const rrtExtendedReport =
							  static_cast<const RTC::RTCP::RrtExtendedReport*>(extendedReport);
							const uint32_t ssrc = xrPacket->GetSsrc();

							if (
							  this->receivedReceiverReferenceTimes.size() >=
							    RTC::Consts::MaxNumberOfRtcpReceiverReferenceTimes &&
							  !this->receivedReceiverReferenceTimes.contains(ssrc))
							{
								MS_WARN_TAG(
								  rtcp,
								  "discarding received Receiver Reference Time, too many stored [ssrc:%" PRIu32 "]",
								  ssrc);

								break;
							}

							this->receivedReceiverReferenceTimes[ssrc] = ReceivedReceiverReferenceTime{
								.compactNtp   = Utils::Time::NtpToCompactNtp(rrtExtendedReport->GetNtp()),
								.receivedAtUs = receivedAtUs
							};

							break;
						}

						default:;
					}
				}

				break;
			}

			default:
			{
				MS_DEBUG_TAG(
				  rtcp,
				  "unhandled RTCP type received [type:%" PRIu8 "]",
				  static_cast<uint8_t>(packet->GetType()));
			}
		}
	}

	void Transport::HandleRtcpReportBlocks(
	  const RTC::RTCP::AnyReportPacket* reportPacket, int64_t receivedAtUs)
	{
		MS_TRACE();

		int64_t lostPackets{ 0 };
		int64_t expectedPackets{ 0 };

		for (const auto& reportBlock : reportPacket->GetReportBlocks())
		{
			auto* const consumer = GetConsumerByMediaSsrc(reportBlock.ssrc);

			if (consumer)
			{
				const auto receiverReportResult = consumer->ReceiveRtcpReportBlock(reportBlock, receivedAtUs);

				if (receiverReportResult.rttMs.has_value())
				{
					this->rttCalculator.AddRtt(
					  static_cast<int64_t>(receiverReportResult.rttMs.value()),
					  Utils::Time::TimeUsToMs(receivedAtUs));
				}

				if (receiverReportResult.loss.has_value())
				{
					const auto& lossValue = receiverReportResult.loss.value();

					lostPackets += lossValue.lostPackets;
					expectedPackets += lossValue.expectedPackets;
				}
			}
			// Special case for the RTP probator.
			else if (reportBlock.ssrc == RTC::Consts::BweProbeRtpSsrc)
			{
				if (this->senderTransportCongestionController)
				{
					const auto receiverReportResult =
					  this->senderTransportCongestionController->ReceiveProbatorRtcpReportBlock(
					    reportBlock, receivedAtUs);

					if (receiverReportResult.rttMs.has_value())
					{
						this->rttCalculator.AddRtt(
						  static_cast<int64_t>(receiverReportResult.rttMs.value()),
						  Utils::Time::TimeUsToMs(receivedAtUs));
					}

					if (receiverReportResult.loss.has_value())
					{
						const auto& lossValue = receiverReportResult.loss.value();

						lostPackets += lossValue.lostPackets;
						expectedPackets += lossValue.expectedPackets;
					}
				}
			}
			else
			{
				auto* const rtxConsumer = GetConsumerByRtxSsrc(reportBlock.ssrc);

				// Report block of the RTX stream of a Consumer.
				if (rtxConsumer)
				{
					const auto loss = rtxConsumer->ReceiveRtxRtcpReportBlock(reportBlock);

					if (loss.has_value())
					{
						const auto& lossValue = loss.value();

						lostPackets += lossValue.lostPackets;
						expectedPackets += lossValue.expectedPackets;
					}

					continue;
				}

				MS_DEBUG_TAG(
				  rtcp, "no Consumer found for received report block [ssrc:%" PRIu32 "]", reportBlock.ssrc);
			}
		}

		if (this->senderTransportCongestionController)
		{
			this->senderTransportCongestionController->ReceiveRtcpReceiverReport(
			  lostPackets, expectedPackets);
		}
	}

	void Transport::SendRtcp(int64_t nowUs)
	{
		MS_TRACE();

		const auto ntp = Utils::Time::TimeUsToNtp(nowUs + this->shared->GetNtpOffsetUs());

		std::unique_ptr<RTC::RTCP::CompoundPacket> compoundPacket;

		// Send streams whose Sender Report is in the compound packet. Their SDES
		// chunks go in the SDES packet that follows the reports.
		std::vector<RTC::RTP::RtpStreamSend*> senderReportRtpStreams;

		// Length of the SDES chunks of those streams.
		size_t sdesChunksLength{ 0 };

		// Number of DLRR sub-blocks in the XR packet that follows the reports, one
		// per received Receiver Reference Time it answers.
		size_t numDlrrSubBlocks{ 0 };

		// Receiver Report packet being built, if any.
		RTC::RTCP::ReceiverReportPacket* receiverReportPacket{ nullptr };

		// Whether some report block is in a Receiver Report of the compound
		// packet, which makes the XR packet carry a Receiver Reference Time.
		bool hasReceiverReports{ false };

		// Whether there is a Receiver Report packet in the compound packet, even
		// one with no report block.
		bool hasReceiverReportPacket{ false };

		// Whether some Consumer or Producer is due to report. If so and there is
		// nothing to report, an empty Receiver Report goes out.
		bool rtcpDue{ false };

		// Length of the SDES chunk of this Transport, which goes in every compound
		// packet carrying a Receiver Report or an XR packet, since both are sent
		// with its RTCP SSRC.
		const size_t ownSdesChunkLength =
		  RTC::RTCP::SdesPacket::ComputeChunkLengthFor({ this->rtcpCname.size() });

		// Length of the SDES and XR packets that follow the reports in the
		// compound packet.
		const auto computeTrailingLength = [ownSdesChunkLength](
		                                     size_t chunksLength,
		                                     size_t numSenderReports,
		                                     size_t numSubBlocks,
		                                     bool withReceiverReports) -> size_t
		{
			const bool withXrPacket = withReceiverReports || numSubBlocks > 0;
			size_t trailingLength{ 0 };
			size_t extendedReportsLength{ 0 };

			if (numSenderReports > 0 || withXrPacket)
			{
				trailingLength += RTC::RTCP::SdesPacket::ComputeLengthFor(
				  chunksLength + (withXrPacket ? ownSdesChunkLength : 0));
			}

			if (numSubBlocks > 0)
			{
				extendedReportsLength += RTC::RTCP::DlrrExtendedReport::ComputeLengthFor(numSubBlocks);
			}

			if (withReceiverReports)
			{
				extendedReportsLength += RTC::RTCP::RrtExtendedReport::RrtExtendedReportLength;
			}

			if (extendedReportsLength > 0)
			{
				trailingLength += RTC::RTCP::XrPacket::ComputeLengthFor(extendedReportsLength);
			}

			return trailingLength;
		};

		// Start a new compound packet.
		const auto startCompoundPacket = [this,
		                                  &compoundPacket,
		                                  &senderReportRtpStreams,
		                                  &sdesChunksLength,
		                                  &numDlrrSubBlocks,
		                                  &hasReceiverReports,
		                                  &hasReceiverReportPacket]() -> void
		{
			compoundPacket.reset();
			compoundPacket.reset(
			  RTC::RTCP::CompoundPacket::Factory(
			    RtcpCompoundPacketBuffer, sizeof(RtcpCompoundPacketBuffer)));

			senderReportRtpStreams.clear();
			sdesChunksLength = 0;
			numDlrrSubBlocks = std::min(
			  this->receivedReceiverReferenceTimes.size(),
			  RTC::Consts::MaxRtcpDelaySinceLastReceiverReportSubBlocks);
			hasReceiverReports      = false;
			hasReceiverReportPacket = false;
		};

		// Consolidate the Receiver Report packet being built, if any.
		const auto consolidateReceiverReportPacket = [&receiverReportPacket]() -> void
		{
			if (!receiverReportPacket)
			{
				return;
			}

			receiverReportPacket->Consolidate();

			receiverReportPacket = nullptr;
		};

		// Add the SDES and XR packets that follow the reports and send the
		// compound packet, if it has any report.
		const auto sendCompoundPacket = [this,
		                                 &ntp,
		                                 nowUs,
		                                 ownSdesChunkLength,
		                                 &compoundPacket,
		                                 &senderReportRtpStreams,
		                                 &numDlrrSubBlocks,
		                                 &hasReceiverReports,
		                                 &hasReceiverReportPacket,
		                                 &consolidateReceiverReportPacket]() -> void
		{
			consolidateReceiverReportPacket();

			if (senderReportRtpStreams.empty() && !hasReceiverReportPacket)
			{
				return;
			}

			// The XR packet goes whenever there is a report block, whose Receiver
			// Reference Time it carries, or some DLRR sub-block to send.
			const bool withXrPacket = hasReceiverReports || numDlrrSubBlocks > 0;

			// The Receiver Report and XR packets are sent with the RTCP SSRC of this
			// Transport, whose CNAME must then be in the SDES packet.
			const bool withOwnSdesChunk = hasReceiverReportPacket || withXrPacket;

			if (!senderReportRtpStreams.empty() || withOwnSdesChunk)
			{
				auto* const sdesPacket = compoundPacket->BuildPacketInPlace<RTC::RTCP::SdesPacket>();

				if (withOwnSdesChunk)
				{
					MS_ASSERT(
					  sdesPacket->GetAvailableBufferLength() >= ownSdesChunkLength,
					  "SDES chunk does not fit in the RTCP compound packet");

					sdesPacket->AddChunk(this->rtcpSsrc);
					sdesPacket->AddItem(RTC::RTCP::SdesPacket::ItemType::CNAME, this->rtcpCname);
				}

				for (const auto* const rtpStream : senderReportRtpStreams)
				{
					const bool added = rtpStream->AddRtcpSdesChunk(sdesPacket);

					MS_ASSERT(added, "SDES chunk does not fit in the RTCP compound packet");
				}

				sdesPacket->Consolidate();
			}

			if (withXrPacket)
			{
				auto* const xrPacket = compoundPacket->BuildPacketInPlace<RTC::RTCP::XrPacket>();

				xrPacket->SetSsrc(this->rtcpSsrc);

				if (hasReceiverReports)
				{
					auto* const rrtExtendedReport =
					  xrPacket->BuildExtendedReportInPlace<RTC::RTCP::RrtExtendedReport>();

					rrtExtendedReport->SetNtp(ntp);
					rrtExtendedReport->Consolidate();
				}

				if (numDlrrSubBlocks > 0)
				{
					auto* const dlrrExtendedReport =
					  xrPacket->BuildExtendedReportInPlace<RTC::RTCP::DlrrExtendedReport>();

					// SSRCs whose received Receiver Reference Time is answered here, so it is
					// not answered again.
					std::vector<uint32_t> answeredSsrcs;

					answeredSsrcs.reserve(numDlrrSubBlocks);

					for (const auto& [ssrc, receivedReceiverReferenceTime] :
					     this->receivedReceiverReferenceTimes)
					{
						if (answeredSsrcs.size() == numDlrrSubBlocks)
						{
							break;
						}

						// Get delay in microseconds.
						const int64_t delayUs = nowUs - receivedReceiverReferenceTime.receivedAtUs;

						// Express delay in units of 1/65536 seconds.
						auto dlrr = static_cast<uint32_t>(static_cast<uint64_t>(delayUs / 1000000) << 16);

						dlrr |= static_cast<uint32_t>(((delayUs % 1000000) * 65536) / 1000000);

						MS_ASSERT(
						  dlrrExtendedReport->GetAvailableBufferLength() >=
						    RTC::RTCP::DlrrExtendedReport::SubBlockLength,
						  "DLRR sub-block does not fit in the RTCP compound packet");

						dlrrExtendedReport->AddSubBlock(
						  RTC::RTCP::DlrrExtendedReport::SubBlock{ .ssrc = ssrc,
							                                         .lastReceiverReport =
							                                           receivedReceiverReferenceTime.compactNtp,
							                                         .delaySinceLastReceiverReport = dlrr });

						answeredSsrcs.push_back(ssrc);
					}

					dlrrExtendedReport->Consolidate();

					for (const auto ssrc : answeredSsrcs)
					{
						this->receivedReceiverReferenceTimes.erase(ssrc);
					}
				}

				xrPacket->Consolidate();
			}

			SendRtcpCompoundPacket(compoundPacket.get());
		};

		// Add a report block about the given stream, or about its RTX stream, to
		// the Receiver Report packet being built, starting a new one if needed.
		const auto addReportBlock = [this,
		                             nowUs,
		                             &compoundPacket,
		                             &senderReportRtpStreams,
		                             &sdesChunksLength,
		                             &numDlrrSubBlocks,
		                             &receiverReportPacket,
		                             &hasReceiverReports,
		                             &hasReceiverReportPacket,
		                             &computeTrailingLength,
		                             &startCompoundPacket,
		                             &consolidateReceiverReportPacket,
		                             &sendCompoundPacket](
		                              RTC::RTP::RtpStreamRecv* rtpStream, bool rtx) -> void
		{
			if (receiverReportPacket && receiverReportPacket->GetNumberOfReportBlocks() == RTC::RTCP::AnyReportPacket::MaxReportBlocks)
			{
				consolidateReceiverReportPacket();
			}

			// The report block, the header of a new Receiver Report packet if none is
			// being built, and the packets that follow the reports.
			const size_t requiredLength =
			  RTC::RTCP::AnyReportPacket::ReportBlockLength +
			  (receiverReportPacket ? 0 : RTC::RTCP::ReceiverReportPacket::ComputeLengthFor(0)) +
			  computeTrailingLength(
			    sdesChunksLength,
			    senderReportRtpStreams.size(),
			    numDlrrSubBlocks,
			    /*withReceiverReports*/ true);
			const size_t availableBufferLength = receiverReportPacket
			                                       ? receiverReportPacket->GetAvailableBufferLength()
			                                       : compoundPacket->GetAvailableBufferLength();

			// NOTE: The SDES packet may already be full with the chunks of the
			// Sender Reports, and the first Receiver Report brings in the chunk of
			// this Transport.
			if (availableBufferLength < requiredLength || senderReportRtpStreams.size() == RTC::RTCP::SdesPacket::MaxChunks)
			{
				sendCompoundPacket();
				startCompoundPacket();
			}

			if (!receiverReportPacket)
			{
				receiverReportPacket = compoundPacket->BuildPacketInPlace<RTC::RTCP::ReceiverReportPacket>();

				receiverReportPacket->SetSsrc(this->rtcpSsrc);

				hasReceiverReportPacket = true;
			}

			const bool added = rtx ? rtpStream->AddRtxRtcpReportBlock(receiverReportPacket, nowUs)
			                       : rtpStream->AddRtcpReportBlock(receiverReportPacket, nowUs);

			MS_ASSERT(added, "report block does not fit in the RTCP compound packet");

			hasReceiverReports = true;
		};

		// Add a Sender Report about the given stream, starting a new compound
		// packet if needed.
		const auto addSenderReport = [nowUs,
		                              &compoundPacket,
		                              &senderReportRtpStreams,
		                              &sdesChunksLength,
		                              &numDlrrSubBlocks,
		                              &hasReceiverReports,
		                              &computeTrailingLength,
		                              &startCompoundPacket,
		                              &sendCompoundPacket](RTC::RTP::RtpStreamSend* rtpStream) -> void
		{
			const size_t sdesChunkLength = rtpStream->GetRtcpSdesChunkLength();

			// The Sender Report, and the packets that follow the reports with the
			// SDES chunk of this stream.
			const size_t requiredLength =
			  RTC::RTCP::SenderReportPacket::ComputeLengthFor(0) + computeTrailingLength(
			                                                         sdesChunksLength + sdesChunkLength,
			                                                         senderReportRtpStreams.size() + 1,
			                                                         numDlrrSubBlocks,
			                                                         hasReceiverReports);

			// The chunk of this Transport counts if the compound packet carries an XR
			// packet.
			const size_t numSdesChunks =
			  senderReportRtpStreams.size() + (hasReceiverReports || numDlrrSubBlocks > 0 ? 1 : 0);

			if (numSdesChunks == RTC::RTCP::SdesPacket::MaxChunks || compoundPacket->GetAvailableBufferLength() < requiredLength)
			{
				sendCompoundPacket();
				startCompoundPacket();
			}

			const bool added = rtpStream->AddRtcpSenderReportPacket(compoundPacket.get(), nowUs);

			MS_ASSERT(added, "Sender Report does not fit in the RTCP compound packet");

			senderReportRtpStreams.push_back(rtpStream);
			sdesChunksLength += sdesChunkLength;
		};

		startCompoundPacket();

		for (const auto& [consumerId, consumer] : this->mapConsumers)
		{
			if (!consumer->IsRtcpDue(nowUs))
			{
				continue;
			}

			rtcpDue = true;

			consumer->SetRtcpSentAtUs(nowUs);

			for (auto* const rtpStream : consumer->GetRtpStreams())
			{
				if (rtpStream->HasRtcpSenderReport(nowUs))
				{
					addSenderReport(rtpStream);
				}
			}
		}

		if (this->senderTransportCongestionController)
		{
			auto* const probatorRtpStream =
			  this->senderTransportCongestionController->GetProbatorRtpStream();

			if (probatorRtpStream->HasRtcpSenderReport(nowUs))
			{
				addSenderReport(probatorRtpStream);
			}
		}

		for (const auto& [producerId, producer] : this->mapProducers)
		{
			if (!producer->IsRtcpDue(nowUs))
			{
				continue;
			}

			rtcpDue = true;

			producer->SetRtcpSentAtUs(nowUs);

			for (const auto& [rtpStream, mappedSsrc] : producer->GetRtpStreams())
			{
				if (rtpStream->HasRtcpReportBlock(nowUs))
				{
					addReportBlock(rtpStream, /*rtx*/ false);
				}

				if (rtpStream->HasRtxRtcpReportBlock(nowUs))
				{
					addReportBlock(rtpStream, /*rtx*/ true);
				}
			}
		}

		// It is time to report but there is nothing to report on, so an empty
		// Receiver Report goes instead (RFC 3550 section 6.4.2).
		//
		// NOTE: A compound packet with nothing in it means that none was sent
		// before either, since a new one is only started to add something to it.
		if (rtcpDue && senderReportRtpStreams.empty() && !hasReceiverReportPacket)
		{
			receiverReportPacket = compoundPacket->BuildPacketInPlace<RTC::RTCP::ReceiverReportPacket>();

			receiverReportPacket->SetSsrc(this->rtcpSsrc);

			hasReceiverReportPacket = true;
		}

		sendCompoundPacket();
	}

	bool Transport::MayCreateOrUpdateSenderTransportCongestionController()
	{
		MS_TRACE();

		if (!this->enableBwe || !IsCongestionControlSupported() || !IsConnected() || this->mapConsumers.empty())
		{
			return false;
		}

		bool created{ false };

		// NOTE: Unlike the receiving side, this one does not wait for a Consumer that
		// negotiated anything in particular, since a peer that negotiated neither
		// mechanism still has its loss reported in the Receiver Reports and can still
		// be given a target out of it.
		if (!this->senderTransportCongestionController)
		{
			MS_DEBUG_TAG(bwe, "enabling SenderTransportCongestionController");

			this->senderTransportCongestionController =
			  std::make_shared<RTC::BWE::SenderTransportCongestionController>(
			    this,
			    this->shared,
			    RTC::BWE::SenderTransportCongestionController::SenderTransportCongestionControllerOptions{
			      .startBitrate = this->initialAvailableOutgoingBitrate,
			      .minBitrate   = this->minOutgoingBitrate,
			      .maxBitrate   = this->maxOutgoingBitrate });

			created = true;

			// From now on the Consumers ask for bitrate instead of helping themselves.
			for (const auto& [consumerId, consumer] : this->mapConsumers)
			{
				consumer->SetBweManaged(true);
			}
		}

		// NOTE: The path may be another one than the last time, so the packet
		// overhead is taken again.
		this->senderTransportCongestionController->SetPacketOverhead(GetPacketOverhead());

		// Only a peer that negotiated transport-cc reports on each packet, and every
		// packet carries room for the sequence number whatever was negotiated, so
		// this is the only thing that tells both cases apart.
		this->senderTransportCongestionController->SetTransportCcFeedbackSupported(
		  this->sendSupportsTransportCc);

		// Probing only makes sense towards a peer that measures what reaches it. One
		// that negotiated transport-cc reports on each packet of the burst, which is
		// what closes the cluster the burst was sent as. One that only negotiated
		// REMB works out a bitrate of its own out of the packets arriving, and that
		// bitrate is what the burst raises: without it the peer only ever measures
		// the media being sent, so its estimate can never say that more would fit.
		// NOTE: This goes before telling it that the network is available, which is
		// what starts the RTP probing.
		this->senderTransportCongestionController->SetEnableProbing(
		  this->sendSupportsTransportCc || this->sendSupportsRemb);

		this->senderTransportCongestionController->SetNetworkAvailable(true);

		return created;
	}

	bool Transport::MayCreateReceiverTransportCongestionController()
	{
		MS_TRACE();

		if (
		  !this->enableBwe || this->receiverTransportCongestionController ||
		  !IsCongestionControlSupported() || !IsConnected() ||
		  (!this->recvSupportsTransportCc && !this->recvSupportsRemb))
		{
			return false;
		}

		MS_DEBUG_TAG(bwe, "enabling ReceiverTransportCongestionController");

		this->receiverTransportCongestionController =
		  std::make_unique<RTC::BWE::ReceiverTransportCongestionController>(
		    this,
		    this->shared,
		    RTC::BWE::ReceiverTransportCongestionController::ReceiverTransportCongestionControllerOptions{
		      .rtcpSenderSsrc = this->rtcpSsrc });

		// The cap travels to the remote peer in a REMB, so it could not be applied
		// before this.
		if (this->maxIncomingBitrate != AbsoluteMaxBitrate && this->recvSupportsRemb)
		{
			this->receiverTransportCongestionController->SetMaxIncomingBitrate(this->maxIncomingBitrate);
		}

		return true;
	}

	void Transport::MayFixBweBitrateLimits()
	{
		MS_TRACE();

		this->maxIncomingBitrate =
		  std::clamp(this->maxIncomingBitrate, AbsoluteMinBitrate, AbsoluteMaxBitrate);
		this->minOutgoingBitrate =
		  std::clamp(this->minOutgoingBitrate, AbsoluteMinBitrate, AbsoluteMaxBitrate);
		this->maxOutgoingBitrate =
		  std::clamp(this->maxOutgoingBitrate, AbsoluteMinBitrate, AbsoluteMaxBitrate);

		if (this->maxOutgoingBitrate < this->minOutgoingBitrate)
		{
			MS_DEBUG_TAG(
			  bwe,
			  "raising maxOutgoingBitrate %" PRIi64 " to minOutgoingBitrate %" PRIi64,
			  this->maxOutgoingBitrate,
			  this->minOutgoingBitrate);

			this->maxOutgoingBitrate = this->minOutgoingBitrate;
		}

		const int64_t initialAvailableOutgoingBitrate = std::clamp(
		  this->initialAvailableOutgoingBitrate, this->minOutgoingBitrate, this->maxOutgoingBitrate);

		if (initialAvailableOutgoingBitrate != this->initialAvailableOutgoingBitrate)
		{
			MS_DEBUG_TAG(
			  bwe,
			  "moving initialAvailableOutgoingBitrate %" PRIi64 " to %" PRIi64,
			  this->initialAvailableOutgoingBitrate,
			  initialAvailableOutgoingBitrate);

			this->initialAvailableOutgoingBitrate = initialAvailableOutgoingBitrate;
		}
	}

	void Transport::DistributeAvailableOutgoingBitrate()
	{
		MS_TRACE();

		MS_ASSERT(this->senderTransportCongestionController, "no SenderTransportCongestionController");

		std::vector<RTC::BWE::BitrateAllocator::Candidate*> candidates;

		candidates.reserve(this->mapConsumers.size());

		for (const auto& [consumerId, consumer] : this->mapConsumers)
		{
			candidates.push_back(consumer.get());
		}

		const int64_t availableBitrate = this->senderTransportCongestionController->GetAvailableBitrate();

		MS_DEBUG_DEV("distributing available bitrate [availableBitrate:%" PRIi64 "]", availableBitrate);

		this->bitrateAllocator.Distribute(availableBitrate, candidates);
	}

	void Transport::ComputeOutgoingDesiredBitrate()
	{
		MS_TRACE();

		MS_ASSERT(this->senderTransportCongestionController, "no SenderTransportCongestionController");

		int64_t totalDesiredBitrate{ 0 };

		for (const auto& [consumerId, consumer] : this->mapConsumers)
		{
			totalDesiredBitrate += consumer->GetDesiredBitrate();
		}

		MS_DEBUG_DEV("total desired bitrate: %" PRIi64, totalDesiredBitrate);

		this->outgoingDesiredBitrate = totalDesiredBitrate;

		this->senderTransportCongestionController->SetDesiredBitrate(totalDesiredBitrate);
	}

	void Transport::EmitTraceEventProbationType(RTC::RTP::Packet* packet) const
	{
		MS_TRACE();

		if (!this->traceEventTypes.probation)
		{
			return;
		}

		const auto rtpPacketDump =
		  packet->FillBuffer(this->shared->GetChannelNotifier()->GetBufferBuilder());

		const auto traceInfo = FBS::RTC::CreateTransportProbationTraceInfo(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(), rtpPacketDump);

		const auto notification = FBS::RTC::CreateTransportTraceNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(),
		  FBS::RTC::TransportTypes::TraceEventType::PROBATION,
		  static_cast<uint64_t>(this->shared->GetTimeEpochMs()),
		  FBS::RTC::TransportTypes::TraceDirection::DIRECTION_OUT,
		  FBS::RTC::TransportTraceInfo::TransportProbationTraceInfo,
		  traceInfo.Union());

		this->shared->GetChannelNotifier()->Emit(this->id, notification);
	}

	void Transport::EmitTraceEventBweType() const
	{
		MS_TRACE();

		if (!this->traceEventTypes.bwe)
		{
			return;
		}

		MS_ASSERT(this->senderTransportCongestionController, "no SenderTransportCongestionController");

		const auto traceInfo = FBS::RTC::CreateTransportBweTraceInfo(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(),
		  static_cast<uint64_t>(this->outgoingDesiredBitrate),
		  static_cast<uint64_t>(this->minOutgoingBitrate),
		  static_cast<uint64_t>(this->maxOutgoingBitrate),
		  static_cast<uint64_t>(this->senderTransportCongestionController->GetAvailableBitrate()));

		const auto notification = FBS::RTC::CreateTransportTraceNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(),
		  FBS::RTC::TransportTypes::TraceEventType::BWE,
		  static_cast<uint64_t>(this->shared->GetTimeEpochMs()),
		  FBS::RTC::TransportTypes::TraceDirection::DIRECTION_OUT,
		  FBS::RTC::TransportTraceInfo::TransportBweTraceInfo,
		  traceInfo.Union());

		this->shared->GetChannelNotifier()->Emit(this->id, notification);
	}

	void Transport::OnProducerPacketReceived(RTC::Producer* /*producer*/, size_t len)
	{
		MS_TRACE();

		PacketReceived(len);
	}

	void Transport::OnProducerReceiveRtpPacket(
	  RTC::Producer* /*producer*/, RTC::RTP::Packet* packet, int64_t receivedAtUs)
	{
		MS_TRACE();

		ReceiveRtpPacket(packet, receivedAtUs);
	}

	void Transport::OnProducerPaused(RTC::Producer* producer)
	{
		MS_TRACE();

		this->listener->OnTransportProducerPaused(this, producer);
	}

	void Transport::OnProducerResumed(RTC::Producer* producer)
	{
		MS_TRACE();

		this->listener->OnTransportProducerResumed(this, producer);
	}

	void Transport::OnProducerNewRtpStream(
	  RTC::Producer* producer, RTC::RTP::RtpStreamRecv* rtpStream, uint32_t mappedSsrc)
	{
		MS_TRACE();

		this->listener->OnTransportProducerNewRtpStream(this, producer, rtpStream, mappedSsrc);
	}

	void Transport::OnProducerRtpStreamScore(
	  RTC::Producer* producer,
	  const RTC::RTP::RtpStreamRecv* rtpStream,
	  uint8_t score,
	  uint8_t previousScore)
	{
		MS_TRACE();

		this->listener->OnTransportProducerRtpStreamScore(this, producer, rtpStream, score, previousScore);
	}

	void Transport::OnProducerRtcpSenderReport(
	  RTC::Producer* producer, const RTC::RTP::RtpStreamRecv* rtpStream, bool first)
	{
		MS_TRACE();

		// Feed the capture time estimator of the sender of this Producer.
		const auto it =
		  this->mapCnameRemoteCaptureTimeEstimator.find(producer->GetRtpParameters().rtcp.cname);

		if (it != this->mapCnameRemoteCaptureTimeEstimator.end())
		{
			auto& remoteCaptureTimeEstimator = it->second;

			remoteCaptureTimeEstimator.SenderReportReceived(rtpStream);
		}

		this->listener->OnTransportProducerRtcpSenderReport(this, producer, rtpStream, first);
	}

	void Transport::OnProducerSpatialLayerActivityChanged(
	  RTC::Producer* producer, const RTC::RTP::RtpStreamRecv* rtpStream, uint8_t spatialLayer, bool isActive)
	{
		MS_TRACE();

		this->listener->OnTransportProducerSpatialLayerActivityChanged(
		  this, producer, rtpStream, spatialLayer, isActive);
	}

	void Transport::OnProducerRtpPacketReceived(RTC::Producer* producer, RTC::RTP::Packet* packet)
	{
		MS_TRACE();

		this->listener->OnTransportProducerRtpPacketReceived(this, producer, packet);
	}

	void Transport::OnProducerSendRtcpPacket(RTC::Producer* /*producer*/, const RTC::RTCP::Packet* packet)
	{
		MS_TRACE();

		SendRtcpPacket(packet);
	}

	uint8_t Transport::OnProducerNeedWorstRemoteFractionLost(RTC::Producer* producer, uint32_t mappedSsrc)
	{
		MS_TRACE();

		return this->listener->OnTransportNeedWorstRemoteFractionLost(this, producer, mappedSsrc);
	}

	std::optional<int64_t> Transport::OnProducerNeedLocalCaptureAtUs(
	  RTC::Producer* producer, const RTC::RTP::RtpStreamRecv* rtpStream, uint32_t ts)
	{
		MS_TRACE();

		const auto it =
		  this->mapCnameRemoteCaptureTimeEstimator.find(producer->GetRtpParameters().rtcp.cname);

		if (it == this->mapCnameRemoteCaptureTimeEstimator.end())
		{
			return std::nullopt;
		}

		auto& remoteCaptureTimeEstimator = it->second;

		return remoteCaptureTimeEstimator.GetLocalCaptureAtUs(rtpStream, ts, this->shared->GetTimeUs());
	}

	std::optional<int64_t> Transport::OnProducerNeedRemoteClockOffsetUs(const RTC::Producer* producer)
	{
		MS_TRACE();

		const auto it =
		  this->mapCnameRemoteCaptureTimeEstimator.find(producer->GetRtpParameters().rtcp.cname);

		if (it == this->mapCnameRemoteCaptureTimeEstimator.end())
		{
			return std::nullopt;
		}

		const auto& remoteCaptureTimeEstimator = it->second;
		const auto clockOffsetUs               = remoteCaptureTimeEstimator.GetClockOffsetUs();

		if (!clockOffsetUs.has_value())
		{
			return std::nullopt;
		}

		// NOTE: The estimator gives the offset against our own monotonic clock, while what
		// a receiver reconstructs out of the Sender Reports we send is the clock we
		// announce, so the distance to the NTP epoch has to be taken into account. Both
		// terms are huge and their sum is small, so they are added as microseconds before
		// anything scales them up.
		return clockOffsetUs.value() + this->shared->GetNtpOffsetUs();
	}

	void Transport::OnConsumerSendRtpPacket(
	  RTC::Consumer* consumer,
	  RTC::RTP::Packet* packet,
	  const std::shared_ptr<RTC::RTP::RtpStreamSend::DiscardedOnSend>& discardedOnSend)
	{
		MS_TRACE();

#ifdef MS_RTC_LOGGER_RTP
		packet->logger.sendTransportId = this->id;
		packet->logger.Sent();
#endif

#ifdef MS_RTC_LOGGER_SEND_BURST
		this->sendBurstLogger.Sent(
		  this->shared->GetLoopTimeMs(),
		  packet->GetLength(),
		  /*isRetransmission*/ false,
		  /*isProbation*/ false);
#endif

		const size_t payloadLength = packet->GetPayloadLength();
		const std::weak_ptr<RTC::RTP::RtpStreamSend::DiscardedOnSend> discardedOnSendWeakPtr(
		  discardedOnSend);

		if (this->senderTransportCongestionController)
		{
			const auto sequenceNumber = this->senderTransportCongestionController->OnRtpPacketToBeSent(
			  packet, { .isAudio = consumer->GetKind() == RTC::RTP::Types::MediaKind::AUDIO });

			const size_t packetLength = packet->GetLength();

			// NOTE: The socket written to may not belong to this Transport and may
			// outlive it, in which case the send callback runs once this Transport is
			// gone, so it must hold nothing of it. Same in every other send callback.
			const std::weak_ptr<RTC::BWE::SenderTransportCongestionController>
			  senderTransportCongestionControllerWeakPtr(this->senderTransportCongestionController);

			auto* const shared = this->shared;

			SendRtpPacket(
			  consumer,
			  packet,
			  [senderTransportCongestionControllerWeakPtr,
				 shared,
				 sequenceNumber,
				 packetLength,
				 discardedOnSendWeakPtr,
				 payloadLength](SendResult result) -> void
			  {
				  if (result == SendResult::SENT)
				  {
					  const auto senderTransportCongestionController =
					    senderTransportCongestionControllerWeakPtr.lock();

					  if (senderTransportCongestionController)
					  {
						  senderTransportCongestionController->OnRtpPacketSent(
						    sequenceNumber, packetLength, shared->GetTimeUs());
					  }
				  }
				  else if (result == SendResult::SOCKET_FAILED)
				  {
					  onPacketDiscardedOnSend(discardedOnSendWeakPtr, payloadLength);
				  }
			  });
		}
		else
		{
			SendRtpPacket(
			  consumer,
			  packet,
			  [discardedOnSendWeakPtr, payloadLength](SendResult result) -> void
			  {
				  if (result == SendResult::SOCKET_FAILED)
				  {
					  onPacketDiscardedOnSend(discardedOnSendWeakPtr, payloadLength);
				  }
			  });
		}

		this->sendRtpTransmission.Update(
		  packet->GetLength() + GetSendRtpTrailerLength(), packet->GetPayloadLength());
	}

	void Transport::OnConsumerRetransmitRtpPacket(
	  RTC::Consumer* consumer,
	  RTC::RTP::Packet* packet,
	  const std::shared_ptr<RTC::RTP::RtpStreamSend::DiscardedOnSend>& discardedOnSend)
	{
		MS_TRACE();

#ifdef MS_RTC_LOGGER_SEND_BURST
		this->sendBurstLogger.Sent(
		  this->shared->GetLoopTimeMs(),
		  packet->GetLength(),
		  /*isRetransmission*/ true,
		  /*isProbation*/ false);
#endif

		const size_t payloadLength = packet->GetPayloadLength();
		const std::weak_ptr<RTC::RTP::RtpStreamSend::DiscardedOnSend> discardedOnSendWeakPtr(
		  discardedOnSend);

		if (this->senderTransportCongestionController)
		{
			// NOTE: The media SSRC is the packet one unless it goes out over RTX,
			// which is how a retransmission without RTX is told apart.
			const auto sequenceNumber = this->senderTransportCongestionController->OnRtpPacketToBeSent(
			  packet,
			  { .isAudio          = consumer->GetKind() == RTC::RTP::Types::MediaKind::AUDIO,
				  .isRetransmission = true,
				  .originalSsrc     = packet->GetMediaSsrc() });

			const size_t packetLength = packet->GetLength();

			const std::weak_ptr<RTC::BWE::SenderTransportCongestionController>
			  senderTransportCongestionControllerWeakPtr(this->senderTransportCongestionController);

			auto* const shared = this->shared;

			SendRtpPacket(
			  consumer,
			  packet,
			  [senderTransportCongestionControllerWeakPtr,
				 shared,
				 sequenceNumber,
				 packetLength,
				 discardedOnSendWeakPtr,
				 payloadLength](SendResult result) -> void
			  {
				  if (result == SendResult::SENT)
				  {
					  const auto senderTransportCongestionController =
					    senderTransportCongestionControllerWeakPtr.lock();

					  if (senderTransportCongestionController)
					  {
						  senderTransportCongestionController->OnRtpPacketSent(
						    sequenceNumber, packetLength, shared->GetTimeUs());
					  }
				  }
				  else if (result == SendResult::SOCKET_FAILED)
				  {
					  onPacketDiscardedOnSend(discardedOnSendWeakPtr, payloadLength);
				  }
			  });
		}
		else
		{
			SendRtpPacket(
			  consumer,
			  packet,
			  [discardedOnSendWeakPtr, payloadLength](SendResult result) -> void
			  {
				  if (result == SendResult::SOCKET_FAILED)
				  {
					  onPacketDiscardedOnSend(discardedOnSendWeakPtr, payloadLength);
				  }
			  });
		}

		this->sendRetransmittedRtpTransmission.Update(
		  packet->GetLength() + GetSendRtpTrailerLength(), packet->GetPayloadLength());
	}

	void Transport::OnConsumerKeyFrameRequested(RTC::Consumer* consumer, uint32_t mappedSsrc)
	{
		MS_TRACE();

		if (!IsConnected())
		{
			MS_WARN_TAG(rtcp, "ignoring key frame request (transport not connected)");

			return;
		}

		this->listener->OnTransportConsumerKeyFrameRequested(this, consumer, mappedSsrc);
	}

	void Transport::OnConsumerNeedBitrateChange(RTC::Consumer* /*consumer*/)
	{
		MS_TRACE();

		if (this->senderTransportCongestionController)
		{
			DistributeAvailableOutgoingBitrate();
			ComputeOutgoingDesiredBitrate();
		}
	}

	void Transport::OnConsumerProducerClosed(RTC::Consumer* consumer)
	{
		MS_TRACE();

		// Remove it from the maps. The extracted entry also keeps the Consumer alive,
		// so `consumer` remains valid below, and deletes it when leaving this block.
		const auto extractedConsumer = this->mapConsumers.extract(consumer->id);

		for (const auto ssrc : consumer->GetMediaSsrcs())
		{
			this->mapSsrcConsumer.erase(ssrc);

			// Tell the child class to clear associated SSRCs.
			SendStreamClosed(ssrc);
		}

		for (const auto ssrc : consumer->GetRtxSsrcs())
		{
			this->mapRtxSsrcConsumer.erase(ssrc);

			// Tell the child class to clear associated SSRCs.
			SendStreamClosed(ssrc);
		}

		// Notify the listener.
		this->listener->OnTransportConsumerProducerClosed(this, consumer);

		MS_DEBUG_DEV("Consumer closed [consumerId:%s]", consumer->id.c_str());

		// What this one was putting in the link goes to whoever can use it, and what
		// the remaining Consumers want is now less, which is an input of the probing.
		if (this->senderTransportCongestionController)
		{
			DistributeAvailableOutgoingBitrate();
			ComputeOutgoingDesiredBitrate();
		}
	}

	void Transport::OnDataProducerPacketReceived(RTC::DataProducer* /*dataProducer*/, size_t len)
	{
		MS_TRACE();

		PacketReceived(len);
	}

	void Transport::OnDataProducerMessageReceived(
	  RTC::DataProducer* dataProducer,
	  RTC::SCTP::Message message,
	  const std::vector<uint16_t>& subchannels,
	  std::optional<uint16_t> requiredSubchannel,
	  std::optional<uint16_t> ignoredSubchannel)
	{
		MS_TRACE();

		this->listener->OnTransportDataProducerMessageReceived(
		  this, dataProducer, std::move(message), subchannels, requiredSubchannel, ignoredSubchannel);
	}

	RTC::SCTP::Types::AssociationState Transport::OnDataProducerNeedSctpState(
	  const RTC::DataProducer* /*dataProducer*/) const
	{
		MS_TRACE();

		MS_ASSERT(this->sctpAssociation, "no SCTP association");

		return this->sctpAssociation->GetAssociationState();
	}

	void Transport::OnDataProducerPaused(RTC::DataProducer* dataProducer)
	{
		MS_TRACE();

		this->listener->OnTransportDataProducerPaused(this, dataProducer);
	}

	void Transport::OnDataProducerResumed(RTC::DataProducer* dataProducer)
	{
		MS_TRACE();

		this->listener->OnTransportDataProducerResumed(this, dataProducer);
	}

	void Transport::OnDataConsumerSendMessage(
	  RTC::DataConsumer* dataConsumer, RTC::SCTP::Message message, onMessageQueuedCallback cb)
	{
		MS_TRACE();

		SendMessage(dataConsumer, std::move(message), std::move(cb));
	}

	void Transport::OnDataConsumerNeedBufferedAmount(
	  const RTC::DataConsumer* dataConsumer, uint32_t& bufferedAmount) const
	{
		MS_TRACE();

		if (this->sctpAssociation)
		{
			bufferedAmount = static_cast<uint32_t>(this->sctpAssociation->GetStreamBufferedAmount(
			  dataConsumer->GetSctpStreamParameters().streamId));
		}
		else
		{
			bufferedAmount = 0;
		}
	}

	void Transport::OnDataConsumerNeedBufferedAmountLowThreshold(
	  const RTC::DataConsumer* dataConsumer, uint32_t& bufferedAmountLowThreshold) const
	{
		MS_TRACE();

		if (this->sctpAssociation)
		{
			bufferedAmountLowThreshold =
			  static_cast<uint32_t>(this->sctpAssociation->GetStreamBufferedAmountLowThreshold(
			    dataConsumer->GetSctpStreamParameters().streamId));
		}
		else
		{
			bufferedAmountLowThreshold = 0;
		}
	}

	RTC::SCTP::Types::AssociationState Transport::OnDataConsumerNeedSctpState(
	  const RTC::DataConsumer* /*dataConsumer*/) const
	{
		MS_TRACE();

		MS_ASSERT(this->sctpAssociation, "no SCTP association");

		return this->sctpAssociation->GetAssociationState();
	}

	void Transport::OnDataConsumerSetBufferedAmountLowThreshold(
	  RTC::DataConsumer* dataConsumer, uint32_t bytes) const
	{
		MS_TRACE();

		MS_ASSERT(
		  dataConsumer->GetType() == RTC::DataConsumerTypes::Type::SCTP,
		  "DataConsumer must have type SCTP");

		// A stream whose message is rejected because of its own queue limit must
		// have its buffered amount above its threshold. Otherwise it would never
		// get `OnAssociationStreamBufferedAmountLow()`.
		if (bytes >= this->sctpPerStreamSendQueueLimit)
		{
			MS_THROW_TYPE_ERROR(
			  "threshold (%" PRIu32 ") must be lower than sctpPerStreamSendQueueLimit (%zu)",
			  bytes,
			  this->sctpPerStreamSendQueueLimit);
		}

		if (this->sctpAssociation)
		{
			this->sctpAssociation->SetStreamBufferedAmountLowThreshold(
			  dataConsumer->GetSctpStreamParameters().streamId, static_cast<size_t>(bytes));
		}
	}

	void Transport::OnDataConsumerDataProducerClosed(RTC::DataConsumer* dataConsumer)
	{
		MS_TRACE();

		// Remove it from the maps. The extracted entry also keeps the DataConsumer
		// alive, so `dataConsumer` remains valid below, and deletes it when leaving
		// this block.
		const auto extractedDataConsumer = this->mapDataConsumers.extract(dataConsumer->id);

		if (dataConsumer->GetType() == RTC::DataConsumerTypes::Type::SCTP)
		{
			this->mapSctpStreamIdDataConsumers.erase(dataConsumer->GetSctpStreamParameters().streamId);
		}

		// NOTE: This must be called after removing the data consumer from the maps,
		// otherwise if `OnAssociationStreamBufferedAmountLow()` was triggered it
		// would end up emitting an event associated to an already closed data
		// consumer.
		if (this->sctpAssociation)
		{
			this->sctpAssociation->ResetStreams(
			  std::array<uint16_t, 1>{ dataConsumer->GetSctpStreamParameters().streamId });
		}

		// Notify the listener.
		this->listener->OnTransportDataConsumerDataProducerClosed(this, dataConsumer);

		MS_DEBUG_DEV("DataConsumer closed [dataConsumerId:%s]", dataConsumer->id.c_str());
	}

	bool Transport::OnAssociationSendData(const uint8_t* data, size_t len)
	{
		MS_TRACE();

		// Ignore if destroying.
		// NOTE: This is because when the child class (i.e. WebRtcTransport) is deleted,
		// its destructor is called first and then the parent Transport's destructor,
		// and we would end here calling `SendData()` which is an abstract method.
		if (this->isDestroying)
		{
			MS_WARN_DEV("ignoring sending data because Transport is being destroyed");

			return false;
		}

		return SendData(data, len);
	}

	void Transport::OnAssociationConnecting()
	{
		MS_TRACE();

		const auto sctpStateChangeNotification = FBS::RTC::CreateTransportSctpStateChangeNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(),
		  FBS::RTC::SCTP::Types::SctpState::CONNECTING);

		this->shared->GetChannelNotifier()->Emit(this->id, sctpStateChangeNotification);
	}

	void Transport::OnAssociationConnected()
	{
		MS_TRACE();

		// Notify the upper layer.

		// First tell it about the SCTP negotiated capabilities.
		const auto sctpNegotiatedCapabilitiesOffset =
		  FBS::RTC::SCTP::Types::CreateSctpNegotiatedCapabilities(
		    this->shared->GetChannelNotifier()->GetBufferBuilder(),
		    this->sctpAssociation->GetNegotiatedMaxOutboundStreams(),
		    this->sctpAssociation->GetNegotiatedMaxInboundStreams());

		const auto sctpNegotiatedCapabilitiesNotification =
		  FBS::RTC::CreateTransportSctpNegotiatedCapabilitiesNotification(
		    this->shared->GetChannelNotifier()->GetBufferBuilder(), sctpNegotiatedCapabilitiesOffset);

		this->shared->GetChannelNotifier()->Emit(this->id, sctpNegotiatedCapabilitiesNotification);

		// Then announce "connected" SCTP state.
		const auto sctpStateChangeNotification = FBS::RTC::CreateTransportSctpStateChangeNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(),
		  FBS::RTC::SCTP::Types::SctpState::CONNECTED);

		this->shared->GetChannelNotifier()->Emit(this->id, sctpStateChangeNotification);

// For debugging purposes.
#if MS_LOG_DEV_LEVEL == 3
		MS_DUMP("SCTP association connected:");
		this->sctpAssociation->Dump();
#endif
	}

	void Transport::OnAssociationFailed(RTC::SCTP::Types::ErrorKind errorKind, std::string_view errorMessage)
	{
		MS_TRACE();

		const auto errorKindStringView = RTC::SCTP::Types::ErrorKindToString(errorKind);

		if (errorKind == RTC::SCTP::Types::ErrorKind::SUCCESS || errorKind == RTC::SCTP::Types::ErrorKind::PEER_REPORTED)
		{
			MS_DEBUG_TAG(
			  sctp,
			  "SCTP association failed [errorKind:%.*s, message:%.*s]",
			  static_cast<int>(errorKindStringView.size()),
			  errorKindStringView.data(),
			  static_cast<int>(errorMessage.size()),
			  errorMessage.data());
		}
		else
		{
			MS_WARN_TAG(
			  sctp,
			  "SCTP association failed [errorKind:%.*s, message:%.*s]",
			  static_cast<int>(errorKindStringView.size()),
			  errorKindStringView.data(),
			  static_cast<int>(errorMessage.size()),
			  errorMessage.data());
		}

		// Tell all DataConsumers.
		for (const auto& [dataConsumerId, dataConsumer] : this->mapDataConsumers)
		{
			if (dataConsumer->GetType() == RTC::DataConsumerTypes::Type::SCTP)
			{
				dataConsumer->SctpAssociationClosed();
			}
		}

		const auto sctpStateChangeNotification = FBS::RTC::CreateTransportSctpStateChangeNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(),
		  FBS::RTC::SCTP::Types::SctpState::FAILED);

		this->shared->GetChannelNotifier()->Emit(this->id, sctpStateChangeNotification);
	}

	void Transport::OnAssociationClosed(RTC::SCTP::Types::ErrorKind errorKind, std::string_view errorMessage)
	{
		MS_TRACE();

		const auto errorKindStringView = RTC::SCTP::Types::ErrorKindToString(errorKind);

		if (errorKind == RTC::SCTP::Types::ErrorKind::SUCCESS || errorKind == RTC::SCTP::Types::ErrorKind::PEER_REPORTED)
		{
			MS_DEBUG_TAG(
			  sctp,
			  "SCTP association closed [errorKind:%.*s, message:%.*s]",
			  static_cast<int>(errorKindStringView.size()),
			  errorKindStringView.data(),
			  static_cast<int>(errorMessage.size()),
			  errorMessage.data());
		}
		else
		{
			MS_WARN_TAG(
			  sctp,
			  "SCTP association closed [errorKind:%.*s, message:%.*s]",
			  static_cast<int>(errorKindStringView.size()),
			  errorKindStringView.data(),
			  static_cast<int>(errorMessage.size()),
			  errorMessage.data());
		}

		// Tell all DataConsumers.
		for (const auto& [dataConsumerId, dataConsumer] : this->mapDataConsumers)
		{
			if (dataConsumer->GetType() == RTC::DataConsumerTypes::Type::SCTP)
			{
				dataConsumer->SctpAssociationClosed();
			}
		}

		const auto sctpStateChangeNotification = FBS::RTC::CreateTransportSctpStateChangeNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(),
		  FBS::RTC::SCTP::Types::SctpState::CLOSED);

		this->shared->GetChannelNotifier()->Emit(this->id, sctpStateChangeNotification);
	}

	void Transport::OnAssociationRestarted()
	{
		MS_TRACE();

		MS_DEBUG_TAG(sctp, "SCTP association restarted");
	}

	void Transport::OnAssociationError(RTC::SCTP::Types::ErrorKind errorKind, std::string_view errorMessage)
	{
		MS_TRACE();

		const auto errorKindStringView = RTC::SCTP::Types::ErrorKindToString(errorKind);

		MS_WARN_TAG(
		  sctp,
		  "SCTP association error [errorKind:%.*s, message:%.*s]",
		  static_cast<int>(errorKindStringView.size()),
		  errorKindStringView.data(),
		  static_cast<int>(errorMessage.size()),
		  errorMessage.data());
	}

	void Transport::OnAssociationMessageReceived(RTC::SCTP::Message message)
	{
		MS_TRACE();

		const uint16_t streamId = message.GetStreamId();

		RTC::DataProducer* const dataProducer = this->sctpListener.GetDataProducer(streamId);

		if (!dataProducer)
		{
			MS_WARN_2TAGS(
			  sctp,
			  message,
			  "no suitable DataProducer for received SCTP message [streamId:%" PRIu16 "]",
			  streamId);

			return;
		}

		// Pass the SCTP message to the corresponding DataProducer.
		try
		{
			std::vector<uint16_t> subchannels;
			std::optional<uint16_t> requiredSubchannel;
			std::optional<uint16_t> ignoredSubchannel;

			// When this is a pipe transport, the subchannels, required subchannel and
			// ignored subchannel may be encoded at the beginning of the message payload.
			if (IsPipe())
			{
				RTC::SubchannelsCodec::DecodeSubchannels(
				  message, subchannels, requiredSubchannel, ignoredSubchannel);

				// The SCTP association accepted the message with the encoded subchannels
				// header included. Now that the header (if any) has been removed, apply
				// the configured limit to the message payload itself.
				if (message.GetPayloadLength() > this->maxReceiveMessageSize)
				{
					MS_WARN_2TAGS(
					  sctp,
					  message,
					  "dropping too large received message [messageByteLength:%zu, maxReceiveMessageSize:%zu]",
					  message.GetPayloadLength(),
					  this->maxReceiveMessageSize);

					return;
				}
			}

			dataProducer->ReceiveMessage(
			  std::move(message), subchannels, requiredSubchannel, ignoredSubchannel);
		}
		catch (const std::exception& error)
		{
			MS_WARN_2TAGS(
			  sctp,
			  message,
			  "DataProducer::ReceiveMessage() failed for received SCTP message [streamId:%" PRIu16 "]: %s",
			  streamId,
			  error.what());
		}
	}

	void Transport::OnAssociationStreamsResetPerformed(std::span<const uint16_t> /*outboundStreamIds*/)
	{
		MS_TRACE();

		MS_DEBUG_DEV("SCTP association streams reset performed");
	}

	void Transport::OnAssociationStreamsResetFailed(
	  std::span<const uint16_t> /*outboundStreamIds*/, std::string_view errorMessage)
	{
		MS_TRACE();

		MS_WARN_TAG(
		  sctp,
		  "SCTP association streams reset failed [message:%.*s]",
		  static_cast<int>(errorMessage.size()),
		  errorMessage.data());
	}

	void Transport::OnAssociationInboundStreamsReset(std::span<const uint16_t> inboundStreamIds)
	{
		MS_TRACE();

		// https://datatracker.ietf.org/doc/html/rfc8831#section-6.7
		//
		// "Closing of a data channel MUST be signaled by resetting the corresponding
		// outgoing streams [RFC6525]. This means that if one side decides to close
		// the data channel, it resets the corresponding outgoing stream. When the
		// peer sees that an incoming stream was reset, it also resets its
		// corresponding outgoing stream."
		if (this->sctpAssociation->IsDataChannel())
		{
			std::vector<RTC::DataConsumer*> dataConsumersToClose;
			std::vector<uint16_t> streamsToReset;

			for (const auto streamId : inboundStreamIds)
			{
				// Ignore duplicated stream ids (the remote peer may send them), otherwise
				// the same DataConsumer would be closed twice.
				if (std::ranges::find(streamsToReset, streamId) != streamsToReset.end())
				{
					continue;
				}

				// Only reset the outgoing stream if there is a live DataConsumer
				// using it. If the DataChannel was closed by the app, the DataConsumer
				// will have already been closed and removed.
				const auto it = this->mapSctpStreamIdDataConsumers.find(streamId);

				if (it != this->mapSctpStreamIdDataConsumers.end())
				{
					auto* const dataConsumer = it->second;

					dataConsumersToClose.push_back(dataConsumer);
					streamsToReset.push_back(streamId);
				}
			}

			if (!dataConsumersToClose.empty())
			{
				for (auto* const dataConsumer : dataConsumersToClose)
				{
					// Remove it from the maps. The extracted entry also keeps the
					// DataConsumer alive, so `dataConsumer` remains valid below, and
					// deletes it when leaving this block.
					const auto extractedDataConsumer = this->mapDataConsumers.extract(dataConsumer->id);

					if (dataConsumer->GetType() == RTC::DataConsumerTypes::Type::SCTP)
					{
						this->mapSctpStreamIdDataConsumers.erase(dataConsumer->GetSctpStreamParameters().streamId);
					}

					// Notify the listener.
					this->listener->OnTransportDataConsumerClosed(this, dataConsumer);

					MS_DEBUG_DEV(
					  "SCTP DataConsumer closed via SCTP inbound stream reset [dataConsumerId:%s, streamId:%" PRIu16
					  "]",
					  dataConsumer->id.c_str(),
					  dataConsumer->GetSctpStreamParameters().streamId);
				}

				// NOTE: This must be called after removing data consumers from the maps,
				// otherwise if `OnAssociationStreamBufferedAmountLow()` was triggered it
				// would end up emitting an event associated to an already closed data
				// consumer.
				this->sctpAssociation->ResetStreams(streamsToReset);
			}
		}
	}

	void Transport::OnAssociationStreamBufferedAmountLow(uint16_t streamId)
	{
		MS_TRACE();

		auto* const dataConsumer = GetSctpDataConsumerByStreamId(streamId);

		if (!dataConsumer)
		{
			return;
		}

		dataConsumer->SctpBufferedAmountLow(this->sctpAssociation->GetStreamBufferedAmount(streamId));
	}

	void Transport::OnAssociationTotalBufferedAmountLow()
	{
		MS_TRACE();

		// A DataConsumer whose message was rejected because the send buffer was
		// full may never get `OnAssociationStreamBufferedAmountLow()` if other
		// streams were the ones filling the buffer. So tell it now that there is
		// room again, unless its own stream is still above its threshold, in which
		// case `OnAssociationStreamBufferedAmountLow()` will tell it later.
		for (const auto& [streamId, dataConsumer] : this->mapSctpStreamIdDataConsumers)
		{
			if (!dataConsumer->IsWaitingForSctpBufferedAmountLow())
			{
				continue;
			}

			const size_t bufferedAmount = this->sctpAssociation->GetStreamBufferedAmount(streamId);

			if (bufferedAmount > this->sctpAssociation->GetStreamBufferedAmountLowThreshold(streamId))
			{
				continue;
			}

			dataConsumer->SctpBufferedAmountLow(static_cast<uint32_t>(bufferedAmount));
		}
	}

	bool Transport::OnAssociationIsTransportReadyForSctp()
	{
		MS_TRACE();

		// We are ready for SCTP traffic if the transport is connected (e.g. the
		// WebRtcTransport has ICE and DTLS connected) and there is at least a
		// DataProducer or DataConsumer.
		//
		// NOTE: We don't want to start SCTP connection if there are no DataProducers
		// and DataConsumers because the peer (e.g. a browser) may have not started
		// its SCTP stack (e.g. no "m=application" media section in its SDP) so if we
		// initiate the SCTP connection it would fail after some time.
		return IsConnected() && (!this->mapDataProducers.empty() || !this->mapDataConsumers.empty());
	}

	void Transport::OnRttCalculatorRttUpdated(
	  RTC::RttCalculator* /*rttCalculator*/, int64_t avgRttMs, int64_t maxRttMs)
	{
		MS_TRACE();

		// Whatever stream it was measured on, it is the round trip time of the
		// path every stream received on this Transport goes through.
		for (const auto& [producerId, producer] : this->mapProducers)
		{
			producer->UpdateRttMs(maxRttMs);
		}

		if (this->senderTransportCongestionController)
		{
			this->senderTransportCongestionController->OnRttUpdate(avgRttMs * 1000);
		}

		if (this->receiverTransportCongestionController)
		{
			this->receiverTransportCongestionController->OnRttUpdate(avgRttMs * 1000);
		}
	}

	void Transport::OnSenderTransportCongestionControllerTargetBitrate(
	  RTC::BWE::SenderTransportCongestionController* /*senderTransportCongestionController*/,
	  int64_t targetBitrate)
	{
		MS_TRACE();

		MS_DEBUG_TAG(bwe, "outgoing available bitrate [targetBitrate:%" PRIi64 "]", targetBitrate);

		DistributeAvailableOutgoingBitrate();
		ComputeOutgoingDesiredBitrate();

		// May emit 'trace' event.
		EmitTraceEventBweType();
	}

	void Transport::OnSenderTransportCongestionControllerSendRtpProbePacket(
	  RTC::BWE::SenderTransportCongestionController* /*senderTransportCongestionController*/,
	  RTC::RTP::Packet* packet,
	  std::optional<int64_t> sequenceNumber)
	{
		MS_TRACE();

		// NOTE: The probe packet already carries both extensions written and comes
		// with the sequence number it was given, if any, so it must not be handed to
		// `OnRtpPacketToBeSent()` again.

#ifdef MS_RTC_LOGGER_SEND_BURST
		this->sendBurstLogger.Sent(
		  this->shared->GetLoopTimeMs(),
		  packet->GetLength(),
		  /*isRetransmission*/ false,
		  /*isProbation*/ true);
#endif

		// May emit 'trace' event.
		EmitTraceEventProbationType(packet);

		const size_t packetLength = packet->GetLength();

		const std::weak_ptr<RTC::BWE::SenderTransportCongestionController>
		  senderTransportCongestionControllerWeakPtr(this->senderTransportCongestionController);

		auto* const shared = this->shared;

		SendRtpPacket(
		  nullptr,
		  packet,
		  [senderTransportCongestionControllerWeakPtr, shared, sequenceNumber, packetLength](
		    SendResult result) -> void
		  {
			  if (result == SendResult::SENT)
			  {
				  const auto senderTransportCongestionController =
				    senderTransportCongestionControllerWeakPtr.lock();

				  if (senderTransportCongestionController)
				  {
					  senderTransportCongestionController->OnRtpPacketSent(
					    sequenceNumber, packetLength, shared->GetTimeUs());
				  }
			  }
		  });

		this->sendRtpProbationTransmission.Update(
		  packet->GetLength() + GetSendRtpTrailerLength(), packet->GetPayloadLength());

		MS_DEBUG_DEV(
		  "probation sent [seq:%" PRIu16 ", wideSeq:%" PRIi64 ", size:%zu, bitrate:%" PRIi64 "]",
		  packet->GetSequenceNumber(),
		  sequenceNumber.value_or(-1),
		  packet->GetLength(),
		  this->sendRtpProbationTransmission.GetBitrate(this->shared->GetTimeMs()).value_or(0));
	}

	void Transport::OnReceiverTransportCongestionControllerSendRtcpPacket(
	  RTC::BWE::ReceiverTransportCongestionController* /*receiverTransportCongestionController*/,
	  const RTC::RTCP::Packet* packet)
	{
		MS_TRACE();

		SendRtcpPacket(packet);
	}

	void Transport::OnTimer(TimerHandleInterface* timer)
	{
		MS_TRACE();

		// RTCP timer.
		if (timer == this->rtcpTimer.get())
		{
			SendRtcp(this->shared->GetTimeUs());

			// The interval between RTCP packets is varied randomly over the range
			// [1.0, 1.5] times the calculated interval to avoid unintended
			// synchronization of all participants.
			const int64_t intervalMs =
			  (RTC::Consts::MaxVideoRtcpIntervalMs * Utils::Crypto::GetRandomUInt<uint16_t>(10, 15)) / 10;

			this->rtcpTimer->Start(intervalMs);
		}
#ifdef MS_RTC_LOGGER_SEND_BURST
		else if (timer == this->sendBurstLoggerTimer.get())
		{
			this->sendBurstLogger.Log(this->shared->GetLoopTimeMs());
		}
#endif
	}
} // namespace RTC
