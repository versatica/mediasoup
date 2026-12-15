#define MS_CLASS "RTC::DataConsumer"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/DataConsumer.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "RTC/SCTP/public/AssociationInterface.hpp"
#include "RTC/SubchannelsCodec.hpp"
#include <FBS/stats.h>

namespace RTC
{
	/* Static. */

	static const std::vector<uint16_t> EmptySubchannels;

	/* Instance methods. */

	DataConsumer::DataConsumer(
	  SharedInterface* shared,
	  const std::string& id,
	  const std::string& dataProducerId,
	  RTC::DataConsumer::Listener* listener,
	  const FBS::Transport::ConsumeDataRequest* data,
	  size_t maxMessageSize,
	  bool pipe)
	  : id(id),
	    dataProducerId(dataProducerId),
	    shared(shared),
	    listener(listener),
	    maxMessageSize(maxMessageSize),
	    pipe(pipe),
	    label(flatbuffers::GetString(data->label())),
	    protocol(flatbuffers::GetString(data->protocol())),
	    paused(data->paused())
	{
		MS_TRACE();

		switch (data->type())
		{
			case FBS::DataConsumer::Type::SCTP:
			{
				this->type = DataConsumer::Type::SCTP;

				break;
			}

			case FBS::DataConsumer::Type::DIRECT:
			{
				this->type = DataConsumer::Type::DIRECT;

				break;
			}

			default:
			{
				MS_THROW_TYPE_ERROR("invalid type");
			}
		}

		if (this->type == DataConsumer::Type::SCTP)
		{
			if (!flatbuffers::IsFieldPresent(
			      data, FBS::Transport::ConsumeDataRequest::VT_SCTPSTREAMPARAMETERS))
			{
				MS_THROW_TYPE_ERROR("missing sctpStreamParameters");
			}

			// This may throw.
			this->sctpStreamParameters = RTC::SCTP::SctpStreamParameters(data->sctpStreamParameters());
		}

		if (flatbuffers::IsFieldPresent(data, FBS::Transport::ConsumeDataRequest::VT_SUBCHANNELS))
		{
			for (const auto subchannel : *data->subchannels())
			{
				this->subchannels.insert(subchannel);
			}
		}

		// NOTE: This may throw.
		this->shared->GetChannelMessageRegistrator()->RegisterHandler(
		  this->id,
		  /*channelRequestHandler*/ this,
		  /*channelNotificationHandler*/ nullptr);
	}

	DataConsumer::~DataConsumer()
	{
		MS_TRACE();

		this->shared->GetChannelMessageRegistrator()->UnregisterHandler(this->id);
	}

	flatbuffers::Offset<FBS::DataConsumer::DumpResponse> DataConsumer::FillBuffer(
	  flatbuffers::FlatBufferBuilder& builder) const
	{
		MS_TRACE();

		flatbuffers::Offset<FBS::SctpParameters::SctpStreamParameters> sctpStreamParameters;

		// Add sctpStreamParameters.
		if (this->type == DataConsumer::Type::SCTP)
		{
			sctpStreamParameters = this->sctpStreamParameters.FillBuffer(builder);
		}

		std::vector<uint16_t> subchannels;

		subchannels.reserve(this->subchannels.size());

		for (const auto subchannel : this->subchannels)
		{
			subchannels.emplace_back(subchannel);
		}

		uint32_t bufferedAmount{ 0 };

		this->listener->OnDataConsumerNeedBufferedAmount(this, bufferedAmount);

		uint32_t bufferedAmountLowThreshold{ 0 };

		if (this->type == DataConsumer::Type::SCTP)
		{
			this->listener->OnDataConsumerNeedBufferedAmountLowThreshold(this, bufferedAmountLowThreshold);
		}

		return FBS::DataConsumer::CreateDumpResponseDirect(
		  builder,
		  this->id.c_str(),
		  this->dataProducerId.c_str(),
		  this->type == DataConsumer::Type::SCTP ? FBS::DataConsumer::Type::SCTP
			                                       : FBS::DataConsumer::Type::DIRECT,
		  sctpStreamParameters,
		  this->label.c_str(),
		  this->protocol.c_str(),
		  bufferedAmount,
		  bufferedAmountLowThreshold,
		  this->paused,
		  this->dataProducerPaused,
		  std::addressof(subchannels));
	}

	void DataConsumer::FillBufferStats(
	  flatbuffers::FlatBufferBuilder& builder, RTC::StatsCollector& statsCollector) const
	{
		MS_TRACE();

		const std::string statsId = "data-consumer-" + this->id;

		flatbuffers::Optional<uint16_t> sctpStreamId{ flatbuffers::nullopt };
		flatbuffers::Optional<FBS::SctpAssociation::SctpState> sctpState{ flatbuffers::nullopt };
		uint32_t bufferedAmount{ 0 };

		if (this->type == DataConsumer::Type::SCTP)
		{
			sctpStreamId = this->sctpStreamParameters.streamId;
			sctpState    = RTC::SCTP::AssociationInterface::AssociationStateToFbs(
			  this->listener->OnDataConsumerNeedSctpState(this));
		}

		this->listener->OnDataConsumerNeedBufferedAmount(this, bufferedAmount);

		const auto statsOffset = FBS::Stats::CreateDataConsumerStatsDirect(
		  builder,
		  // id.
		  statsId.c_str(),
		  // timestamp.
		  this->shared->GetTimeEpochMs(),
		  // label.
		  this->label.c_str(),
		  // protocol.
		  this->protocol.c_str(),
		  // sctpStreamId.
		  sctpStreamId,
		  // sctpState.
		  sctpState,
		  // messagesSent.
		  this->messagesSent,
		  // bytesSent.
		  this->bytesSent,
		  // bufferedAmount.
		  bufferedAmount);

		statsCollector.Add(builder, FBS::Stats::StatsData::DataConsumerStats, statsOffset.Union());
	}

	void DataConsumer::HandleRequest(Channel::ChannelRequest* request)
	{
		MS_TRACE();

		switch (request->method)
		{
			case Channel::ChannelRequest::Method::DATACONSUMER_DUMP:
			{
				const auto dumpOffset = FillBuffer(request->GetBufferBuilder());

				request->Accept(FBS::Response::Body::DataConsumer_DumpResponse, dumpOffset);

				break;
			}

			case Channel::ChannelRequest::Method::DATACONSUMER_GET_STATS:
			{
				RTC::StatsCollector statsCollector;

				FillBufferStats(request->GetBufferBuilder(), statsCollector);

				const auto responseOffset = statsCollector.Finish(request->GetBufferBuilder());

				request->Accept(FBS::Response::Body::Stats_GetStatsResponse, responseOffset);

				break;
			}

			case Channel::ChannelRequest::Method::DATACONSUMER_PAUSE:
			{
				if (this->paused)
				{
					request->Accept();

					break;
				}

				this->paused = true;

				MS_DEBUG_DEV("DataConsumer paused [dataConsumerId:%s]", this->id.c_str());

				request->Accept();

				break;
			}

			case Channel::ChannelRequest::Method::DATACONSUMER_RESUME:
			{
				if (!this->paused)
				{
					request->Accept();

					break;
				}

				this->paused = false;

				MS_DEBUG_DEV("DataConsumer resumed [dataConsumerId:%s]", this->id.c_str());

				request->Accept();

				break;
			}

			case Channel::ChannelRequest::Method::DATACONSUMER_GET_BUFFERED_AMOUNT:
			{
				if (GetType() != RTC::DataConsumer::Type::SCTP)
				{
					MS_THROW_TYPE_ERROR("invalid DataConsumer type");
				}

				uint32_t bufferedAmount{ 0 };

				this->listener->OnDataConsumerNeedBufferedAmount(this, bufferedAmount);

				const auto responseOffset = FBS::DataConsumer::CreateGetBufferedAmountResponse(
				  request->GetBufferBuilder(), bufferedAmount);

				request->Accept(FBS::Response::Body::DataConsumer_GetBufferedAmountResponse, responseOffset);

				break;
			}

			case Channel::ChannelRequest::Method::DATACONSUMER_SET_BUFFERED_AMOUNT_LOW_THRESHOLD:
			{
				if (GetType() != DataConsumer::Type::SCTP)
				{
					MS_THROW_TYPE_ERROR("invalid DataConsumer type");
				}

				const auto* const body =
				  request->data->body_as<FBS::DataConsumer::SetBufferedAmountLowThresholdRequest>();
				const uint32_t bufferedAmountLowThreshold = body->threshold();

				this->listener->OnDataConsumerSetBufferedAmountLowThreshold(this, bufferedAmountLowThreshold);

				request->Accept();

				break;
			}

			case Channel::ChannelRequest::Method::DATACONSUMER_SEND:
			{
				if (GetType() != RTC::DataConsumer::Type::SCTP)
				{
					MS_THROW_TYPE_ERROR("invalid DataConsumer type");
				}

				const auto* const body    = request->data->body_as<FBS::DataConsumer::SendRequest>();
				const uint8_t* const data = body->data()->Data();
				const size_t len          = body->data()->size();

				if (len > this->maxMessageSize)
				{
					MS_THROW_TYPE_ERROR(
					  "given message exceeds maxMessageSize value [maxMessageSize:%zu, len:%zu]",
					  this->maxMessageSize,
					  len);
				}

				// NOTE: Capturing `this` and `request` (by reference) is safe here because the
				// callback is always invoked synchronously within this same call stack (never
				// deferred).
				onMessageQueuedCallback cb(
				  [this, &request](bool queued, bool isSendBufferFull) -> void
				  {
					  if (queued)
					  {
						  uint32_t bufferedAmount{ 0 };

						  this->listener->OnDataConsumerNeedBufferedAmount(this, bufferedAmount);

						  const auto responseOffset =
						    FBS::DataConsumer::CreateSendResponse(request->GetBufferBuilder(), bufferedAmount);

						  request->Accept(FBS::Response::Body::DataConsumer_SendResponse, responseOffset);
					  }
					  else
					  {
						  request->Error(isSendBufferFull ? "sctpsendbufferfull" : "message send failed");
					  }
				  });

				const uint16_t streamId =
				  this->type == DataConsumer::Type::SCTP ? this->sctpStreamParameters.streamId : 0;

				// NOTE: We are creating a copy of the data here, otherwise we cannot
				// move the message and pass its ownership to the SCTP stack.
				RTC::SCTP::Message message(streamId, body->ppid(), std::vector<uint8_t>(data, data + len));

				SendMessage(std::move(message), EmptySubchannels, std::nullopt, std::nullopt, std::move(cb));

				break;
			}

			case Channel::ChannelRequest::Method::DATACONSUMER_SET_SUBCHANNELS:
			{
				const auto* const body = request->data->body_as<FBS::DataConsumer::SetSubchannelsRequest>();

				this->subchannels.clear();

				for (const auto subchannel : *body->subchannels())
				{
					this->subchannels.insert(subchannel);
				}

				std::vector<uint16_t> subchannels;

				subchannels.reserve(this->subchannels.size());

				for (const auto subchannel : this->subchannels)
				{
					subchannels.emplace_back(subchannel);
				}

				// Create response.
				const auto responseOffset = FBS::DataConsumer::CreateSetSubchannelsResponseDirect(
				  request->GetBufferBuilder(), std::addressof(subchannels));

				request->Accept(FBS::Response::Body::DataConsumer_SetSubchannelsResponse, responseOffset);

				break;
			}

			case Channel::ChannelRequest::Method::DATACONSUMER_ADD_SUBCHANNEL:
			{
				const auto* const body = request->data->body_as<FBS::DataConsumer::AddSubchannelRequest>();

				this->subchannels.insert(body->subchannel());

				std::vector<uint16_t> subchannels;

				subchannels.reserve(this->subchannels.size());

				for (const auto subchannel : this->subchannels)
				{
					subchannels.emplace_back(subchannel);
				}

				// Create response.
				const auto responseOffset = FBS::DataConsumer::CreateAddSubchannelResponseDirect(
				  request->GetBufferBuilder(), std::addressof(subchannels));

				request->Accept(FBS::Response::Body::DataConsumer_AddSubchannelResponse, responseOffset);

				break;
			}

			case Channel::ChannelRequest::Method::DATACONSUMER_REMOVE_SUBCHANNEL:
			{
				const auto* const body = request->data->body_as<FBS::DataConsumer::RemoveSubchannelRequest>();

				this->subchannels.erase(body->subchannel());

				std::vector<uint16_t> subchannels;

				subchannels.reserve(this->subchannels.size());

				for (const auto subchannel : this->subchannels)
				{
					subchannels.emplace_back(subchannel);
				}

				// Create response.
				const auto responseOffset = FBS::DataConsumer::CreateRemoveSubchannelResponseDirect(
				  request->GetBufferBuilder(), std::addressof(subchannels));

				request->Accept(FBS::Response::Body::DataConsumer_RemoveSubchannelResponse, responseOffset);

				break;
			}

			default:
			{
				MS_THROW_ERROR("unknown method '%s'", request->methodCStr);
			}
		}
	}

	void DataConsumer::DataProducerPaused()
	{
		MS_TRACE();

		if (this->dataProducerPaused)
		{
			return;
		}

		this->dataProducerPaused = true;

		MS_DEBUG_DEV("DataConsumer paused [dataConsumerId:%s]", this->id.c_str());

		this->shared->GetChannelNotifier()->Emit(
		  this->id, FBS::Notification::Event::DATACONSUMER_DATAPRODUCER_PAUSE);
	}

	void DataConsumer::DataProducerResumed()
	{
		MS_TRACE();

		if (!this->dataProducerPaused)
		{
			return;
		}

		this->dataProducerPaused = false;

		MS_DEBUG_DEV("DataConsumer resumed [dataConsumerId:%s]", this->id.c_str());

		this->shared->GetChannelNotifier()->Emit(
		  this->id, FBS::Notification::Event::DATACONSUMER_DATAPRODUCER_RESUME);
	}

	void DataConsumer::SctpAssociationClosed()
	{
		MS_TRACE();

		this->sctpAssociationClosed = true;
	}

	void DataConsumer::SctpBufferedAmountLow(uint32_t bufferedAmount)
	{
		MS_TRACE();

		this->waitingForSctpBufferedAmountLow = false;

		const auto bufferedAmountLowOffset = FBS::DataConsumer::CreateBufferedAmountLowNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(), bufferedAmount);

		this->shared->GetChannelNotifier()->Emit(
		  this->id,
		  FBS::Notification::Event::DATACONSUMER_BUFFERED_AMOUNT_LOW,
		  FBS::Notification::Body::DataConsumer_BufferedAmountLowNotification,
		  bufferedAmountLowOffset);
	}

	void DataConsumer::SctpSendBufferFull()
	{
		MS_TRACE();

		this->waitingForSctpBufferedAmountLow = true;

		this->shared->GetChannelNotifier()->Emit(
		  this->id, FBS::Notification::Event::DATACONSUMER_SCTP_SENDBUFFER_FULL);
	}

	// The caller (Router) is supposed to proceed with the deletion of this DataConsumer
	// right after calling this method. Otherwise ugly things may happen.
	void DataConsumer::DataProducerClosed()
	{
		MS_TRACE();

		this->dataProducerClosed = true;

		MS_DEBUG_DEV("DataConsumer closed [dataConsumerId:%s]", this->id.c_str());

		this->shared->GetChannelNotifier()->Emit(
		  this->id, FBS::Notification::Event::DATACONSUMER_DATAPRODUCER_CLOSE);

		this->listener->OnDataConsumerDataProducerClosed(this);
	}

	bool DataConsumer::VerifySubchannels(
	  const std::vector<uint16_t>& subchannels,
	  std::optional<uint16_t> requiredSubchannel,
	  std::optional<uint16_t> ignoredSubchannel) const
	{
		MS_TRACE();

		// Only verify subchannels if this is not a piped DataConsumer or if this
		// is a piped DataConsumer and it's subscribed to at least one subchannel.
		const bool verifySubchannels = !this->pipe || !this->subchannels.empty();

		if (!verifySubchannels)
		{
			return true;
		}

		// If a required subchannel is given, verify that this data consumer is
		// subscribed to it.
		if (requiredSubchannel.has_value() && !this->subchannels.contains(requiredSubchannel.value()))
		{
			return false;
		}

		// If an ignored subchannel is given, verify that this data consumer is
		// not subscribed to it, otherwise don't send this message to it.
		// NOTE: We don't check this in piped DataConsumers on purpose. Otherwise
		// a message generated by peer X and forwarded to all peers in another
		// host wouldn't pass this filter in the local PipeTransport.
		if (!this->pipe && ignoredSubchannel.has_value() && this->subchannels.contains(ignoredSubchannel.value()))
		{
			return false;
		}

		// If subchannels are given, verify that this data consumer is subscribed
		// to at least one of them.
		if (!subchannels.empty())
		{
			bool subchannelMatched{ false };

			for (const auto subchannel : subchannels)
			{
				if (this->subchannels.contains(subchannel))
				{
					subchannelMatched = true;

					break;
				}
			}

			if (!subchannelMatched)
			{
				return false;
			}
		}

		return true;
	}

	bool DataConsumer::SendMessage(
	  RTC::SCTP::Message message,
	  const std::vector<uint16_t>& subchannels,
	  std::optional<uint16_t> requiredSubchannel,
	  std::optional<uint16_t> ignoredSubchannel,
	  onMessageQueuedCallback cb)
	{
		MS_TRACE();

		if (!IsActive())
		{
			if (cb)
			{
				cb(false, /*isSendBufferFull*/ false);
			}

			return false;
		}

		// NOTE: Check the message size before encoding subchannels into the payload.
		// The encoded header is internal framing added for piped DataConsumers, so
		// it must not count against `maxMessageSize`.
		const size_t messageSize = message.GetPayloadLength();

		if (messageSize > this->maxMessageSize)
		{
			MS_WARN_TAG(
			  message,
			  "message exceeds maxMessageSize value [maxMessageSize:%zu, len:%zu]",
			  this->maxMessageSize,
			  messageSize);

			if (cb)
			{
				cb(false, /*isSendBufferFull*/ false);
			}

			return false;
		}

		// If this is a piped DataConsumer, encode given subchannels at the beginning
		// of the message payload so the receiving PipeTransport can decode them and
		// apply them to its own DataConsumers.
		if (this->pipe)
		{
			// Encode just those subchannels this DataConsumer is subscribed to.
			// Otherwise the receiving Router would deliver the message to
			// DataConsumers subscribed to subchannels that this pipe does not carry.
			const bool reduceSubchannels = !this->subchannels.empty();

			std::vector<uint16_t> reducedSubchannels;

			if (reduceSubchannels)
			{
				reducedSubchannels.reserve(subchannels.size());

				for (const auto subchannel : subchannels)
				{
					if (this->subchannels.contains(subchannel))
					{
						reducedSubchannels.push_back(subchannel);
					}
				}
			}

			RTC::SubchannelsCodec::EncodeSubchannels(
			  message,
			  reduceSubchannels ? reducedSubchannels : subchannels,
			  requiredSubchannel,
			  ignoredSubchannel);
		}

		this->messagesSent++;
		this->bytesSent += message.GetPayloadLength();

		this->listener->OnDataConsumerSendMessage(this, std::move(message), std::move(cb));

		return true;
	}
} // namespace RTC
