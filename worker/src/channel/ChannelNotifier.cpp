#define MS_CLASS "Channel::ChannelNotifier"
// #define MS_LOG_DEV_LEVEL 3

#include "channel/ChannelNotifier.hpp"
#include "Logger.hpp"

namespace Channel
{
	/* Instance methods. */

	ChannelNotifier::ChannelNotifier(Channel::ChannelSocket* channel) : channel(channel)
	{
		MS_TRACE();
	}
} // namespace Channel
