#ifndef MS_CHANNEL_MESSAGE_REGISTRATOR_HPP
#define MS_CHANNEL_MESSAGE_REGISTRATOR_HPP

#include "common.hpp"
#include "channel/ChannelMessageRegistratorInterface.hpp"
#include "channel/ChannelSocket.hpp"
#include <FBS/channel/ChannelMessageRegistrator.h>
#include <flatbuffers/buffer.h>
#include <flatbuffers/flatbuffer_builder.h>
#include <ankerl/unordered_dense.h>
#include <string>

namespace Channel
{
	class ChannelMessageRegistrator : public Channel::ChannelMessageRegistratorInterface
	{
	public:
		ChannelMessageRegistrator();

		~ChannelMessageRegistrator() override;

	public:
		flatbuffers::Offset<FBS::Channel::ChannelMessageRegistratorDump> FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder) override;

		void RegisterHandler(
		  const std::string& id,
		  ChannelSocket::RequestHandler* channelRequestHandler,
		  ChannelSocket::NotificationHandler* channelNotificationHandler) override;

		void UnregisterHandler(const std::string& id) override;

		ChannelSocket::RequestHandler* GetChannelRequestHandler(const std::string& id) override;

		ChannelSocket::NotificationHandler* GetChannelNotificationHandler(const std::string& id) override;

	private:
		ankerl::unordered_dense::map<std::string, ChannelSocket::RequestHandler*> mapChannelRequestHandlers;
		ankerl::unordered_dense::map<std::string, ChannelSocket::NotificationHandler*>
		  mapChannelNotificationHandlers;
	};
} // namespace Channel

#endif
