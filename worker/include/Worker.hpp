#ifndef MS_WORKER_HPP
#define MS_WORKER_HPP

#include "common.hpp"
#include "channel/ChannelRequest.hpp"
#include "channel/ChannelSocket.hpp"
#include "handles/SignalHandle.hpp"
#include "RTC/Router.hpp"
#include "RTC/WebRtcServer.hpp"
#include "SharedInterface.hpp"
#include <FBS/Worker.h>
#include <flatbuffers/buffer.h>
#include <flatbuffers/flatbuffer_builder.h>
#include <ankerl/unordered_dense.h>
#include <string>
#include <string_view>

class Worker : public Channel::ChannelSocket::Listener,
               public SignalHandle::Listener,
               public RTC::Router::Listener
{
public:
	Worker(Channel::ChannelSocket* channel, SharedInterface* shared);

	~Worker() override;

private:
	void Close();

	flatbuffers::Offset<FBS::WorkerDump> FillBuffer(flatbuffers::FlatBufferBuilder& builder) const;

	flatbuffers::Offset<FBS::WorkerGetResourceUsageResponse> FillBufferResourceUsage(
	  flatbuffers::FlatBufferBuilder& builder) const;

	RTC::WebRtcServer* AssertAndGetWebRtcServerById(
	  const std::string& webRtcServerId, std::string_view method) const;

	RTC::Router* AssertAndGetRouterById(const std::string& routerId, std::string_view method) const;

	void CheckNoWebRtcServer(const std::string& webRtcServerId, std::string_view method) const;

	void CheckNoRouter(const std::string& routerId, std::string_view method) const;

public:
	// Methods inherited from Channel::ChannelSocket::RequestHandler.

	void HandleRequest(Channel::ChannelRequest* request) override;

	void HandleNotification(Channel::ChannelNotification* notification) override;

public:
	// Methods inherited from Channel::ChannelSocket::Listener.

	void OnChannelClosed(Channel::ChannelSocket* channel) override;

public:
	// Methods inherited from SignalHandle::Listener.

	void OnSignal(SignalHandle* signalHandle, int signum) override;

public:
	// Pure virtual methods inherited from RTC::Router::Listener.

	RTC::WebRtcServer* OnRouterNeedWebRtcServer(
	  RTC::Router* router, const std::string& webRtcServerId) override;

private:
	Channel::ChannelSocket* const channel;
	SharedInterface* const shared;
	std::unique_ptr<SignalHandle> signalHandle;
	ankerl::unordered_dense::map<std::string, std::unique_ptr<RTC::WebRtcServer>> mapWebRtcServers;
	ankerl::unordered_dense::map<std::string, std::unique_ptr<RTC::Router>> mapRouters;
	bool closed{ false };
};

#endif
