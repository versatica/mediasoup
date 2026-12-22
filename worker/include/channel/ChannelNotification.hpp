#ifndef MS_CHANNEL_NOTIFICATION_HPP
#define MS_CHANNEL_NOTIFICATION_HPP

#include "common.hpp"
#include <FBS/channel/ChannelNotification.h>
#include <string>
#include <string_view>

namespace Channel
{
	class ChannelNotification
	{
	public:
		using Event = FBS::Channel::ChannelNotificationBody;

	public:
		ChannelNotification(const FBS::Channel::ChannelNotification* notification, int64_t receivedAtUs);

		~ChannelNotification() = default;

	public:
		const FBS::Channel::ChannelNotification* const data;
		const int64_t receivedAtUs;
		const std::string_view eventStr;
		const std::string handlerId;
	};
} // namespace Channel

#endif
