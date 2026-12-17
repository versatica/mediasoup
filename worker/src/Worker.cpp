#define MS_CLASS "Worker"
// #define MS_LOG_DEV_LEVEL 3

#include "Worker.hpp"
#include "DepLibUV.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "Settings.hpp"
#include <flatbuffers/string.h>
#include <uv.h>
#include <csignal> // SIGINT, SIGTERM
#include <vector>

/* Instance methods. */

Worker::Worker(Channel::ChannelSocket* channel, SharedInterface* shared)
  : channel(channel), shared(shared), signalHandle(std::make_unique<SignalHandle>(this))
{
	MS_TRACE();

	// Set us as Channel's listener.
	this->channel->SetListener(this);

	// Give the Channel the Shared instance.
	this->channel->SetShared(this->shared);

#ifdef MS_EXECUTABLE
	{
		// Add signals to handle.
		this->signalHandle->AddSignal(SIGINT, "INT");
		this->signalHandle->AddSignal(SIGTERM, "TERM");
	}
#endif

	// Tell the Node process that we are running.
	this->shared->GetChannelNotifier()->Emit(
	  std::to_string(Logger::Pid),
	  FBS::CreateWorkerRunningNotification(this->shared->GetChannelNotifier()->GetBufferBuilder()));

	MS_DEBUG_DEV("starting libuv loop");
	DepLibUV::RunLoop();
	MS_DEBUG_DEV("libuv loop ended");
}

Worker::~Worker()
{
	MS_TRACE();

	if (!this->closed)
	{
		Close();
	}
}

void Worker::Close()
{
	MS_TRACE();

	if (this->closed)
	{
		return;
	}

	this->closed = true;

	// Delete the SignalHandle.
	this->signalHandle.reset();

	// Delete all Routers.
	// NOTE: Must be done here, before deleting the WebRtcServers (which the
	// Routers may use) and before closing the Channel (since their destruction may
	// emit notifications).
	this->mapRouters.clear();

	// Delete all WebRtcServers.
	// NOTE: Must be done here, before closing the Channel.
	this->mapWebRtcServers.clear();

	// Close the Channel.
	this->channel->Close();
}

flatbuffers::Offset<FBS::WorkerDump> Worker::FillBuffer(flatbuffers::FlatBufferBuilder& builder) const
{
	MS_TRACE();

	// Add webRtcServerIds.
	std::vector<flatbuffers::Offset<flatbuffers::String>> webRtcServerIds;

	webRtcServerIds.reserve(this->mapWebRtcServers.size());

	for (const auto& kv : this->mapWebRtcServers)
	{
		const auto& webRtcServerId = kv.first;

		webRtcServerIds.push_back(builder.CreateString(webRtcServerId));
	}

	// Add routerIds.
	std::vector<flatbuffers::Offset<flatbuffers::String>> routerIds;

	routerIds.reserve(this->mapRouters.size());

	for (const auto& kv : this->mapRouters)
	{
		const auto& routerId = kv.first;

		routerIds.push_back(builder.CreateString(routerId));
	}

	// Add channelMessageHandlers.
	const flatbuffers::Offset<FBS::Channel::ChannelMessageRegistratorDump> channelMessageHandlers =
	  this->shared->GetChannelMessageRegistrator()->FillBuffer(builder);

	return FBS::CreateWorkerDumpDirect(
	  builder,
	  Logger::Pid,
	  std::addressof(webRtcServerIds),
	  std::addressof(routerIds),
	  channelMessageHandlers);
}

flatbuffers::Offset<FBS::WorkerGetResourceUsageResponse> Worker::FillBufferResourceUsage(
  flatbuffers::FlatBufferBuilder& builder) const
{
	MS_TRACE();

	uv_rusage_t uvRusage{};

	const int err = uv_getrusage(std::addressof(uvRusage));

	if (err != 0)
	{
		MS_THROW_ERROR("uv_getrusage() failed: %s", uv_strerror(err));
	}

	return FBS::CreateWorkerGetResourceUsageResponse(
	  builder,
	  // Add `ru_utime` (`uv_timeval_t`, user CPU time used, converted to ms).
	  (uvRusage.ru_utime.tv_sec * static_cast<uint64_t>(1000)) + (uvRusage.ru_utime.tv_usec / 1000),
	  // Add `ru_stime` (`uv_timeval_t`, system CPU time used, converted to ms).
	  (uvRusage.ru_stime.tv_sec * static_cast<uint64_t>(1000)) + (uvRusage.ru_stime.tv_usec / 1000),
	  // Add `ru_maxrss` (`uint64_t`, maximum resident set size).
	  uvRusage.ru_maxrss,
	  // Add `ru_ixrss` (`uint64_t`, integral shared memory size).
	  uvRusage.ru_ixrss,
	  // Add `ru_idrss` (`uint64_t`, integral unshared data size).
	  uvRusage.ru_idrss,
	  // Add `ru_isrss` (`uint64_t`, integral unshared stack size).
	  uvRusage.ru_isrss,
	  // Add `ru_minflt` (`uint64_t`, page reclaims, soft page faults).
	  uvRusage.ru_minflt,
	  // Add `ru_majflt` (`uint64_t`, page faults, hard page faults).
	  uvRusage.ru_majflt,
	  // Add `ru_nswap` (`uint64_t`, swaps).
	  uvRusage.ru_nswap,
	  // Add `ru_inblock` (`uint64_t`, block input operations).
	  uvRusage.ru_inblock,
	  // Add `ru_oublock` (`uint64_t`, block output operations).
	  uvRusage.ru_oublock,
	  // Add `ru_msgsnd` (`uint64_t`, IPC messages sent).
	  uvRusage.ru_msgsnd,
	  // Add `ru_msgrcv` (`uint64_t`, IPC messages received).
	  uvRusage.ru_msgrcv,
	  // Add `ru_nsignals` (`uint64_t`, signals received).
	  uvRusage.ru_nsignals,
	  // Add `ru_nvcsw` (`uint64_t`, voluntary context switches).
	  uvRusage.ru_nvcsw,
	  // Add `ru_nivcsw` (`uint64_t`, involuntary context switches).
	  uvRusage.ru_nivcsw);
}

RTC::WebRtcServer* Worker::AssertAndGetWebRtcServerById(
  const std::string& webRtcServerId, std::string_view method) const
{
	MS_TRACE();

	const auto it = this->mapWebRtcServers.find(webRtcServerId);

	if (it == this->mapWebRtcServers.end())
	{
		MS_THROW_NOT_FOUND_ERROR(
		  "WebRtcServer not found [method:%.*s]", static_cast<int>(method.size()), method.data());
	}

	const auto& webRtcServer = it->second;

	return webRtcServer.get();
}

RTC::Router* Worker::AssertAndGetRouterById(const std::string& routerId, std::string_view method) const
{
	MS_TRACE();

	const auto it = this->mapRouters.find(routerId);

	if (it == this->mapRouters.end())
	{
		MS_THROW_NOT_FOUND_ERROR(
		  "Router not found [method:%.*s]", static_cast<int>(method.size()), method.data());
	}

	const auto& router = it->second;

	return router.get();
}

void Worker::CheckNoWebRtcServer(const std::string& webRtcServerId, std::string_view method) const
{
	MS_TRACE();

	if (this->mapWebRtcServers.contains(webRtcServerId))
	{
		MS_THROW_ERROR(
		  "a WebRtcServer with same webRtcServerId already exists [method:%.*s]",
		  static_cast<int>(method.size()),
		  method.data());
	}
}

void Worker::CheckNoRouter(const std::string& routerId, std::string_view method) const
{
	MS_TRACE();

	if (this->mapRouters.contains(routerId))
	{
		MS_THROW_ERROR(
		  "a Router with same routerId already exists [method:%.*s]",
		  static_cast<int>(method.size()),
		  method.data());
	}
}

void Worker::HandleRequest(Channel::ChannelRequest* request)
{
	MS_TRACE();

	MS_DEBUG_DEV(
	  "Channel request received [method:%.*s, id:%" PRIu32 "]",
	  static_cast<int>(request->methodStr.size()),
	  request->methodStr.data(),
	  request->id);

	switch (request->method)
	{
		case Channel::ChannelRequest::Method::WorkerDump:
		{
			const auto dumpOffset = FillBuffer(request->GetBufferBuilder());

			request->Accept(dumpOffset);

			break;
		}

		case Channel::ChannelRequest::Method::WorkerGetResourceUsage:
		{
			const auto resourceUsageOffset = FillBufferResourceUsage(request->GetBufferBuilder());

			request->Accept(resourceUsageOffset);

			break;
		}

		case Channel::ChannelRequest::Method::WorkerUpdateSettings:
		{
			Settings::HandleRequest(request);

			break;
		}

		case Channel::ChannelRequest::Method::WorkerCreateWebRtcServer:
		{
			const auto* const body    = request->data->body_as<FBS::WorkerCreateWebRtcServerRequest>();
			const auto webRtcServerId = body->webRtcServerId()->str();

			CheckNoWebRtcServer(webRtcServerId, request->methodStr);

			this->mapWebRtcServers[webRtcServerId] =
			  std::make_unique<RTC::WebRtcServer>(this->shared, webRtcServerId, body->listenInfos());

			MS_DEBUG_DEV("WebRtcServer created [webRtcServerId:%s]", webRtcServerId.c_str());

			request->Accept();

			break;
		}

		case Channel::ChannelRequest::Method::WorkerCloseWebRtcServer:
		{
			const auto* const body    = request->data->body_as<FBS::WorkerCloseWebRtcServerRequest>();
			const auto webRtcServerId = body->webRtcServerId()->str();
			const auto* const webRtcServer =
			  AssertAndGetWebRtcServerById(webRtcServerId, request->methodStr);

			// Remove it from the map. The extracted entry also keeps the WebRtcServer
			// alive, so `webRtcServer` remains valid below, and deletes it when leaving
			// this block.
			const auto extractedWebRtcServer = this->mapWebRtcServers.extract(webRtcServer->id);

			MS_DEBUG_DEV("WebRtcServer closed [id:%s]", webRtcServer->id.c_str());

			request->Accept();

			break;
		}

		case Channel::ChannelRequest::Method::WorkerCreateRouter:
		{
			const auto* const body = request->data->body_as<FBS::WorkerCreateRouterRequest>();
			const auto routerId    = body->routerId()->str();

			CheckNoRouter(routerId, request->methodStr);

			this->mapRouters[routerId] = std::make_unique<RTC::Router>(this->shared, routerId, this);

			MS_DEBUG_DEV("Router created [routerId:%s]", routerId.c_str());

			request->Accept();

			break;
		}

		case Channel::ChannelRequest::Method::WorkerCloseRouter:
		{
			const auto* const body   = request->data->body_as<FBS::WorkerCloseRouterRequest>();
			const auto routerId      = body->routerId()->str();
			const auto* const router = AssertAndGetRouterById(routerId, request->methodStr);

			// Remove it from the map. The extracted entry also keeps the Router alive,
			// so `router` remains valid below, and deletes it when leaving this block.
			const auto extractedRouter = this->mapRouters.extract(router->id);

			MS_DEBUG_DEV("Router closed [id:%s]", router->id.c_str());

			request->Accept();

			break;
		}

		// Any other request must be delivered to the corresponding Router.
		default:
		{
			auto* const handler =
			  this->shared->GetChannelMessageRegistrator()->GetChannelRequestHandler(request->handlerId);

			if (!handler)
			{
				MS_THROW_NOT_FOUND_ERROR(
				  "Channel request handler with ID %s not found [method:%.*s]",
				  request->handlerId.c_str(),
				  static_cast<int>(request->methodStr.size()),
				  request->methodStr.data());
			}

			handler->HandleRequest(request);

			break;
		}
	}
}

void Worker::HandleNotification(Channel::ChannelNotification* notification)
{
	MS_TRACE();

	MS_DEBUG_DEV(
	  "Channel notification received [event:%.*s]",
	  static_cast<int>(notification->eventStr.size()),
	  notification->eventStr.data());

	// NOTE: We want a switch here, as in every other notification handler.
	// NOLINTNEXTLINE(readability-trivial-switch)
	switch (notification->data->body_type())
	{
		case Channel::ChannelNotification::Event::WorkerClose:
		{
			if (this->closed)
			{
				return;
			}

			MS_DEBUG_DEV("closing Worker");

			Close();

			break;
		}

		default:
		{
			auto* const handler =
			  this->shared->GetChannelMessageRegistrator()->GetChannelNotificationHandler(
			    notification->handlerId);

			if (handler == nullptr)
			{
				MS_THROW_NOT_FOUND_ERROR(
				  "Channel notification handler with ID %s not found", notification->handlerId.c_str());
			}

			handler->HandleNotification(notification);
		}
	}
}

void Worker::OnChannelClosed(Channel::ChannelSocket* /*socket*/)
{
	MS_TRACE_STD();

	// Only needed for executable, library user can close channel earlier and it
	// is fine.
#ifdef MS_EXECUTABLE
	// If the pipe is remotely closed it may mean that mediasoup Node process
	// abruptly died (SIGKILL?) so we must die.
	MS_ERROR_STD("channel remotely closed, closing myself");
#endif

	Close();
}

void Worker::OnSignal(SignalHandle* /*signalHandle*/, int signum)
{
	MS_TRACE();

	if (this->closed)
	{
		return;
	}

	switch (signum)
	{
		case SIGINT:
		case SIGTERM:
		{
			MS_DEBUG_DEV("%s signal received, closing myself", signum == SIGINT ? "INT" : "TERM");

			Close();

			break;
		}

		default:
		{
			MS_WARN_DEV("ignoring received non handled signal [signum:%d]", signum);
		}
	}
}

RTC::WebRtcServer* Worker::OnRouterNeedWebRtcServer(
  RTC::Router* /*router*/, const std::string& webRtcServerId)
{
	MS_TRACE();

	const auto it = this->mapWebRtcServers.find(webRtcServerId);

	if (it == this->mapWebRtcServers.end())
	{
		return nullptr;
	}

	const auto& webRtcServer = it->second;

	return webRtcServer.get();
}
