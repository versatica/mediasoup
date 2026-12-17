#ifndef MS_MOCKS_MOCK_CHANNEL_MESSAGE_REGISTRATOR_HPP
#define MS_MOCKS_MOCK_CHANNEL_MESSAGE_REGISTRATOR_HPP

#include "common.hpp"
#include "channel/ChannelMessageRegistratorInterface.hpp"
// TODO: We should have a `ChannelSocketInterface` class instead.
#include "channel/ChannelSocket.hpp"
#include <FBS/channel/ChannelMessageRegistrator.h>
#include <flatbuffers/buffer.h>
#include <flatbuffers/flatbuffer_builder.h>
#include <ankerl/unordered_dense.h>
#include <string>

namespace mocks
{
	namespace Channel
	{
		class MockChannelMessageRegistrator : public ::Channel::ChannelMessageRegistratorInterface
		{
		public:
			MockChannelMessageRegistrator();

			~MockChannelMessageRegistrator() override;

		public:
			flatbuffers::Offset<FBS::Channel::ChannelMessageRegistratorDump> FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) override;

			void RegisterHandler(
			  const std::string& id,
			  ::Channel::ChannelSocket::RequestHandler* channelRequestHandler,
			  ::Channel::ChannelSocket::NotificationHandler* channelNotificationHandler) override;

			void UnregisterHandler(const std::string& id) override;

			::Channel::ChannelSocket::RequestHandler* GetChannelRequestHandler(const std::string& id) override;

			::Channel::ChannelSocket::NotificationHandler* GetChannelNotificationHandler(
			  const std::string& id) override;

		private:
			ankerl::unordered_dense::map<std::string, ::Channel::ChannelSocket::RequestHandler*>
			  mapChannelRequestHandlers;
			ankerl::unordered_dense::map<std::string, ::Channel::ChannelSocket::NotificationHandler*>
			  mapChannelNotificationHandlers;
		};
	} // namespace Channel
} // namespace mocks

#endif
