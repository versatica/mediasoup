#define MS_CLASS "RTC::DataProducer"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/DataProducer.hpp"
#include "FbsConversions.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include <flatbuffers/flatbuffers.h>

namespace RTC
{
	/* Instance methods. */

	DataProducer::DataProducer(
	  SharedInterface* shared,
	  const std::string& id,
	  size_t maxMessageSize,
	  RTC::DataProducer::Listener* listener,
	  const FBS::RTC::TransportProduceDataRequest* data)
	  : id(id),
	    shared(shared),
	    maxMessageSize(maxMessageSize),
	    listener(listener),
	    // This may throw.
	    type(FbsConversions::DataProducerTypeFromFbs(data->type())),
	    label(flatbuffers::GetString(data->label())),
	    protocol(flatbuffers::GetString(data->protocol())),
	    paused(data->paused())
	{
		MS_TRACE();

		if (this->type == RTC::DataProducerTypes::Type::SCTP)
		{
			if (!flatbuffers::IsFieldPresent(
			      data, FBS::RTC::TransportProduceDataRequest::VT_SCTPSTREAMPARAMETERS))
			{
				MS_THROW_TYPE_ERROR("missing sctpStreamParameters");
			}

			// This may throw.
			this->sctpStreamParameters.emplace(data->sctpStreamParameters());
		}

		// NOTE: This may throw.
		this->shared->GetChannelMessageRegistrator()->RegisterHandler(
		  this->id,
		  /*channelRequestHandler*/ this,
		  /*channelNotificationHandler*/ this);
	}

	DataProducer::~DataProducer()
	{
		MS_TRACE();

		this->shared->GetChannelMessageRegistrator()->UnregisterHandler(this->id);
	}

	flatbuffers::Offset<FBS::RTC::DataProducerDump> DataProducer::FillBuffer(
	  flatbuffers::FlatBufferBuilder& builder) const
	{
		MS_TRACE();

		flatbuffers::Offset<FBS::RTC::SCTP::Types::SctpStreamParameters> sctpStreamParametersOffset;

		// Add sctpStreamParameters.
		if (this->type == RTC::DataProducerTypes::Type::SCTP)
		{
			// NOLINTNEXTLINE(bugprone-unchecked-optional-access)
			sctpStreamParametersOffset = this->sctpStreamParameters.value().FillBuffer(builder);
		}

		return FBS::RTC::CreateDataProducerDumpDirect(
		  builder,
		  this->id.c_str(),
		  FbsConversions::DataProducerTypeToFbs(this->type),
		  sctpStreamParametersOffset,
		  this->label.c_str(),
		  this->protocol.c_str(),
		  this->paused);
	}

	void DataProducer::FillBufferStats(
	  flatbuffers::FlatBufferBuilder& builder, RTC::StatsCollector& statsCollector) const
	{
		MS_TRACE();

		const std::string statsId = "data-producer-" + this->id;

		flatbuffers::Optional<uint16_t> sctpStreamId{ flatbuffers::nullopt };
		flatbuffers::Optional<FBS::RTC::SCTP::Types::SctpState> sctpState{ flatbuffers::nullopt };

		if (this->type == RTC::DataProducerTypes::Type::SCTP)
		{
			// NOLINTNEXTLINE(bugprone-unchecked-optional-access)
			sctpStreamId = this->sctpStreamParameters.value().streamId;
			sctpState = FbsConversions::SctpStateToFbs(this->listener->OnDataProducerNeedSctpState(this));
		}

		const auto statsOffset = FBS::RTC::CreateDataProducerStatsDirect(
		  builder,
		  /*id*/
		  statsId.c_str(),
		  /*timestamp*/
		  this->shared->GetTimeEpochMs(),
		  /*label*/
		  this->label.c_str(),
		  /*protocol*/
		  this->protocol.c_str(),
		  /*sctpStreamId*/
		  sctpStreamId,
		  /*sctpState*/
		  sctpState,
		  /*messagesReceived*/
		  this->messagesReceived,
		  /*bytesReceived*/
		  this->bytesReceived);

		statsCollector.Add(
		  builder, FBS::RTC::StatsCollectorStatsData::DataProducerStats, statsOffset.Union());
	}

	const RTC::SCTP::Types::SctpStreamParameters& DataProducer::GetSctpStreamParameters() const
	{
		MS_TRACE();

		MS_ASSERT(this->type == RTC::DataProducerTypes::Type::SCTP, "DataProducer type is not SCTP");

		// NOLINTNEXTLINE(bugprone-unchecked-optional-access)
		return this->sctpStreamParameters.value();
	}

	void DataProducer::HandleRequest(Channel::ChannelRequest* request)
	{
		MS_TRACE();

		switch (request->method)
		{
			case Channel::ChannelRequest::Method::DataProducerDump:
			{
				const auto dumpOffset = FillBuffer(request->GetBufferBuilder());

				request->Accept(dumpOffset);

				break;
			}

			case Channel::ChannelRequest::Method::DataProducerGetStats:
			{
				RTC::StatsCollector statsCollector;

				FillBufferStats(request->GetBufferBuilder(), statsCollector);

				const auto responseOffset = statsCollector.Finish(request->GetBufferBuilder());

				request->Accept(responseOffset);

				break;
			}

			case Channel::ChannelRequest::Method::DataProducerPause:
			{
				if (this->paused)
				{
					request->Accept();

					break;
				}

				this->paused = true;

				MS_DEBUG_DEV("DataProducer paused [dataProducerId:%s]", this->id.c_str());

				this->listener->OnDataProducerPaused(this);

				request->Accept();

				break;
			}

			case Channel::ChannelRequest::Method::DataProducerResume:
			{
				if (!this->paused)
				{
					request->Accept();

					break;
				}

				this->paused = false;

				MS_DEBUG_DEV("DataProducer resumed [dataProducerId:%s]", this->id.c_str());

				this->listener->OnDataProducerResumed(this);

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

	void DataProducer::HandleNotification(Channel::ChannelNotification* notification)
	{
		MS_TRACE();

		// NOTE: We want a switch here, as in every other notification handler.
		// NOLINTNEXTLINE(readability-trivial-switch)
		switch (notification->data->body_type())
		{
			case Channel::ChannelNotification::Event::DataProducerSend:
			{
				const auto* const body =
				  notification->data->body_as<FBS::RTC::DataProducerSendNotification>();
				const uint8_t* const data = body->data()->Data();
				const size_t len          = body->data()->size();

				if (len > this->maxMessageSize)
				{
					MS_THROW_TYPE_ERROR(
					  "given message exceeds maxMessageSize value [maxMessageSize:%zu, len:%zu]",
					  this->maxMessageSize,
					  len);
				}

				std::vector<uint16_t> subchannels;

				if (flatbuffers::IsFieldPresent(body, FBS::RTC::DataProducerSendNotification::VT_SUBCHANNELS))
				{
					if (body->subchannels()->size() > 0xFFFF)
					{
						MS_THROW_TYPE_ERROR(
						  "too many subchannels [count:%" PRIu32 "]", body->subchannels()->size());
					}

					subchannels.reserve(body->subchannels()->size());

					for (const auto subchannel : *body->subchannels())
					{
						subchannels.emplace_back(subchannel);
					}
				}

				const std::optional<uint16_t> requiredSubchannel = body->requiredSubchannel();
				const std::optional<uint16_t> ignoredSubchannel  = body->ignoredSubchannel();
				const uint16_t streamId = this->type == RTC::DataProducerTypes::Type::SCTP
				                            // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
				                            ? this->sctpStreamParameters.value().streamId
				                            : 0;

				// NOTE: We are creating a copy of the data here, otherwise we cannot
				// move the message and pass its ownership to the SCTP stack.
				RTC::SCTP::Message message(streamId, body->ppid(), std::vector<uint8_t>(data, data + len));

				ReceiveMessage(std::move(message), subchannels, requiredSubchannel, ignoredSubchannel);

				// Increase receive transmission.
				this->listener->OnDataProducerPacketReceived(this, len);

				break;
			}

			default:
			{
				MS_ERROR(
				  "unknown event '%.*s'",
				  static_cast<int>(notification->eventStr.size()),
				  notification->eventStr.data());
			}
		}
	}

	void DataProducer::ReceiveMessage(
	  RTC::SCTP::Message message,
	  const std::vector<uint16_t>& subchannels,
	  std::optional<uint16_t> requiredSubchannel,
	  std::optional<uint16_t> ignoredSubchannel)
	{
		MS_TRACE();

		this->messagesReceived++;
		this->bytesReceived += message.GetPayloadLength();

		// If paused stop here.
		if (this->paused)
		{
			return;
		}

		this->listener->OnDataProducerMessageReceived(
		  this, std::move(message), subchannels, requiredSubchannel, ignoredSubchannel);
	}
} // namespace RTC
