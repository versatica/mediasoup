#ifndef MS_CHANNEL_NOTIFIER_HPP
#define MS_CHANNEL_NOTIFIER_HPP

#include "common.hpp"
#include "channel/ChannelSocket.hpp"
#include <FBS/channel/ChannelNotification.h>
#include <FBS/channel/ChannelSocket.h>
#include <flatbuffers/buffer.h>
#include <flatbuffers/flatbuffer_builder.h>
#include <string>

namespace Channel
{
	class ChannelNotifier
	{
	public:
		explicit ChannelNotifier(Channel::ChannelSocket* channel);

	public:
		flatbuffers::FlatBufferBuilder& GetBufferBuilder()
		{
			return this->bufferBuilder;
		}

		/**
		 * The type of the notification body is deduced from `Body`.
		 */
		template<class Body>
		void Emit(const std::string& targetId, const flatbuffers::Offset<Body>& body)
		{
			static_assert(
			  FBS::Channel::ChannelNotificationBodyTraits<Body>::enum_value !=
			    FBS::Channel::ChannelNotificationBody::NONE,
			  "Body is not a notification body");

			auto& builder = this->bufferBuilder;

			const auto notification = FBS::Channel::CreateChannelNotificationDirect(
			  builder,
			  targetId.c_str(),
			  FBS::Channel::ChannelNotificationBodyTraits<Body>::enum_value,
			  body.Union());
			const auto message = FBS::Channel::CreateChannelSocketMessage(
			  builder, FBS::Channel::ChannelSocketMessageBody::ChannelNotification, notification.Union());

			builder.FinishSizePrefixed(message);

			this->channel->Send(builder.GetBufferPointer(), builder.GetSize());

			builder.Clear();
		}

	private:
		Channel::ChannelSocket* const channel;
		flatbuffers::FlatBufferBuilder bufferBuilder;
	};
} // namespace Channel

#endif
