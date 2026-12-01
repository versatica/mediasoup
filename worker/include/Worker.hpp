#ifndef MS_WORKER_HPP
#define MS_WORKER_HPP

#include "common.hpp"
#include "Channel/ChannelRequest.hpp"
#include "Channel/ChannelSocket.hpp"
#include "handles/SignalHandle.hpp"
#include "RTC/Router.hpp"
#include "RTC/WebRtcServer.hpp"
#include "SharedInterface.hpp"
#include <FBS/worker.h>
#include <flatbuffers/flatbuffer_builder.h>
#include <ankerl/unordered_dense.h>
#include <string>

class Worker : public Channel::ChannelSocket::Listener,
               public SignalHandle::Listener,
               public RTC::Router::Listener
{
public:
	Worker(Channel::ChannelSocket* channel, SharedInterface* shared);

	~Worker() override;

private:
	void Close();

	flatbuffers::Offset<FBS::Worker::DumpResponse> FillBuffer(flatbuffers::FlatBufferBuilder& builder) const;

	flatbuffers::Offset<FBS::Worker::ResourceUsageResponse> FillBufferResourceUsage(
	  flatbuffers::FlatBufferBuilder& builder) const;

	RTC::WebRtcServer* AssertAndGetWebRtcServerById(
	  const std::string& webRtcServerId, const std::string& method) const;

	RTC::Router* AssertAndGetRouterById(const std::string& routerId, const std::string& method) const;

	void CheckNoWebRtcServer(const std::string& webRtcServerId, const std::string& method) const;

	void CheckNoRouter(const std::string& routerId, const std::string& method) const;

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
	// Passed by argument.

	Channel::ChannelSocket* const channel;
	SharedInterface* const shared;

	// Allocated by this.

	std::unique_ptr<SignalHandle> signalHandle;
	ankerl::unordered_dense::map<std::string, std::unique_ptr<RTC::WebRtcServer>> mapWebRtcServers;
	ankerl::unordered_dense::map<std::string, std::unique_ptr<RTC::Router>> mapRouters;

	// Others.

	bool closed{ false };
	// TODO: Temporary, to make clang-tidy report a warning.
	void* tidyTest{ 0 };
};

#endif
