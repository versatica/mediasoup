#define MS_CLASS "Channel::ChannelNotification"
// #define MS_LOG_DEV_LEVEL 3

#include "channel/ChannelNotification.hpp"
#include "FbsConversions.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"

namespace Channel
{
	/* Instance methods. */

	ChannelNotification::ChannelNotification(
	  const FBS::Channel::ChannelNotification* notification, int64_t receivedAtUs)
	  : data(notification),
	    receivedAtUs(receivedAtUs),
	    eventStr(FbsConversions::ChannelNotificationBodyToString(notification->body_type())),
	    handlerId(notification->handlerId()->str())
	{
		MS_TRACE();

		if (this->eventStr.empty())
		{
			MS_THROW_ERROR("unknown event '%" PRIu8 "'", static_cast<uint8_t>(this->data->body_type()));
		}
	}
} // namespace Channel
