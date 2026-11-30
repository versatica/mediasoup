#define MS_CLASS "RTC::RtpObserver"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/RtpObserver.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include <FBS/rtpObserver.h>

namespace RTC
{
	/* Instance methods. */

	RtpObserver::RtpObserver(
	  SharedInterface* shared, const std::string& id, RTC::RtpObserver::Listener* listener)
	  : id(id), shared(shared), listener(listener)
	{
		MS_TRACE();
	}

	RtpObserver::~RtpObserver()
	{
		MS_TRACE();
	}

	void RtpObserver::Pause()
	{
		MS_TRACE();

		if (this->paused)
		{
			return;
		}

		this->paused = true;

		Paused();
	}

	void RtpObserver::Resume()
	{
		MS_TRACE();

		if (!this->paused)
		{
			return;
		}

		this->paused = false;

		Resumed();
	}

	void RtpObserver::HandleRequest(Channel::ChannelRequest* request)
	{
		MS_TRACE();

		switch (request->method)
		{
			case Channel::ChannelRequest::Method::RTPOBSERVER_PAUSE:
			{
				Pause();

				request->Accept();

				break;
			}

			case Channel::ChannelRequest::Method::RTPOBSERVER_RESUME:
			{
				Resume();

				request->Accept();

				break;
			}

			case Channel::ChannelRequest::Method::RTPOBSERVER_ADD_PRODUCER:
			{
				const auto* const body = request->data->body_as<FBS::RtpObserver::AddProducerRequest>();
				const auto producerId  = body->producerId()->str();

				RTC::Producer* const producer = this->listener->RtpObserverGetProducer(this, producerId);

				AddProducer(producer);

				this->listener->OnRtpObserverAddProducer(this, producer);

				request->Accept();

				break;
			}

			case Channel::ChannelRequest::Method::RTPOBSERVER_REMOVE_PRODUCER:
			{
				const auto* const body = request->data->body_as<FBS::RtpObserver::RemoveProducerRequest>();
				const auto producerId  = body->producerId()->str();

				RTC::Producer* const producer = this->listener->RtpObserverGetProducer(this, producerId);

				RemoveProducer(producer);

				// Remove from the map.
				this->listener->OnRtpObserverRemoveProducer(this, producer);

				request->Accept();

				break;
			}

			default:
			{
				MS_THROW_ERROR("unknown method '%s'", request->methodCStr);
			}
		}
	}
} // namespace RTC
