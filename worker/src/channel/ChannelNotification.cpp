#define MS_CLASS "Channel::ChannelNotification"
// #define MS_LOG_DEV_LEVEL 3

#include "channel/ChannelNotification.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include <ankerl/unordered_dense.h>

namespace Channel
{
	/* Static. */

	// NOLINTNEXTLINE(bugprone-throwing-static-initialization)
	static const ankerl::unordered_dense::map<FBS::Channel::ChannelNotificationBody, const char*>
	  Event2String = {
		  { FBS::Channel::ChannelNotificationBody::WorkerClose,       "worker.close"       },
		  { FBS::Channel::ChannelNotificationBody::TransportSendRtcp, "transport.sendRtcp" },
		  { FBS::Channel::ChannelNotificationBody::ProducerSend,      "producer.send"      },
		  { FBS::Channel::ChannelNotificationBody::DataProducerSend,  "dataProducer.send"  }
	};

	/* Instance methods. */

	ChannelNotification::ChannelNotification(
	  const FBS::Channel::ChannelNotification* notification, int64_t receivedAtUs)
	  : data(notification), receivedAtUs(receivedAtUs), handlerId(notification->handlerId()->str())
	{
		MS_TRACE();

		const auto eventCStrIt = Event2String.find(this->data->body_type());

		if (eventCStrIt == Event2String.end())
		{
			MS_THROW_ERROR("unknown event '%" PRIu8 "'", static_cast<uint8_t>(this->data->body_type()));
		}

		this->eventCStr = eventCStrIt->second;
	}
} // namespace Channel
