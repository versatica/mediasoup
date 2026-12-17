#define MS_CLASS "Channel::ChannelRequest"
// #define MS_LOG_DEV_LEVEL 3

#include "channel/ChannelRequest.hpp"
#include "channel/ChannelSocket.hpp"
#include "FbsConversions.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include <FBS/channel/ChannelSocket.h>

namespace Channel
{
	/* Class variables. */

	// NOLINTNEXTLINE(bugprone-throwing-static-initialization)
	thread_local flatbuffers::FlatBufferBuilder ChannelRequest::bufferBuilder{};

	/* Instance methods. */

	/**
	 * `request` contains the request flatbuffer.
	 */
	ChannelRequest::ChannelRequest(
	  Channel::ChannelSocket* channel, const FBS::Channel::ChannelRequest* request)
	  : channel(channel),
	    data(request),
	    id(request->id()),
	    method(request->body_type()),
	    methodStr(FbsConversions::ChannelRequestBodyToString(request->body_type())),
	    handlerId(request->handlerId()->str())
	{
		MS_TRACE();

		if (this->methodStr.empty())
		{
			Error("unknown method");

			MS_THROW_ERROR("unknown method '%" PRIu8 "'", static_cast<uint8_t>(this->method));
		}
	}

	void ChannelRequest::Accept()
	{
		MS_TRACE();

		MS_ASSERT(!this->replied, "request already replied");

		this->replied = true;

		auto& builder = ChannelRequest::bufferBuilder;

		const auto response = FBS::Channel::CreateChannelRequestResponse(builder, this->id);

		SendResponse(response);
	}

	void ChannelRequest::Error(const char* reason)
	{
		MS_TRACE();

		MS_ASSERT(!this->replied, "request already replied");

		this->replied = true;

		auto& builder = ChannelRequest::bufferBuilder;

		const auto error = FBS::Channel::CreateChannelRequestErrorDirect(
		  builder, FBS::Channel::ChannelRequestErrorType::GENERIC_ERROR, reason);
		const auto response = FBS::Channel::CreateChannelRequestResponse(
		  builder, this->id, FBS::Channel::ChannelRequestResponseBody::NONE, 0, error);

		SendResponse(response);
	}

	void ChannelRequest::TypeError(const char* reason)
	{
		MS_TRACE();

		MS_ASSERT(!this->replied, "request already replied");

		this->replied = true;

		auto& builder = ChannelRequest::bufferBuilder;

		const auto error = FBS::Channel::CreateChannelRequestErrorDirect(
		  builder, FBS::Channel::ChannelRequestErrorType::TYPE_ERROR, reason);
		const auto response = FBS::Channel::CreateChannelRequestResponse(
		  builder, this->id, FBS::Channel::ChannelRequestResponseBody::NONE, 0, error);

		SendResponse(response);
	}

	void ChannelRequest::NotFoundError(const char* reason)
	{
		MS_TRACE();

		MS_ASSERT(!this->replied, "request already replied");

		this->replied = true;

		auto& builder = ChannelRequest::bufferBuilder;

		const auto error = FBS::Channel::CreateChannelRequestErrorDirect(
		  builder, FBS::Channel::ChannelRequestErrorType::NOT_FOUND_ERROR, reason);
		const auto response = FBS::Channel::CreateChannelRequestResponse(
		  builder, this->id, FBS::Channel::ChannelRequestResponseBody::NONE, 0, error);

		SendResponse(response);
	}

	void ChannelRequest::Accept(
	  FBS::Channel::ChannelRequestResponseBody type, flatbuffers::Offset<void> body)
	{
		MS_TRACE();

		MS_ASSERT(!this->replied, "request already replied");

		this->replied = true;

		auto& builder = ChannelRequest::bufferBuilder;

		const auto response = FBS::Channel::CreateChannelRequestResponse(builder, this->id, type, body);

		SendResponse(response);
	}

	void ChannelRequest::Send(const uint8_t* buffer, size_t size) const
	{
		MS_TRACE();

		this->channel->Send(buffer, size);
	}

	void ChannelRequest::SendResponse(
	  const flatbuffers::Offset<FBS::Channel::ChannelRequestResponse>& response) const
	{
		MS_TRACE();

		auto& builder = ChannelRequest::bufferBuilder;

		const auto message = FBS::Channel::CreateChannelSocketMessage(
		  builder, FBS::Channel::ChannelSocketMessageBody::ChannelRequestResponse, response.Union());

		builder.FinishSizePrefixed(message);

		Send(builder.GetBufferPointer(), builder.GetSize());

		builder.Clear();
	}
} // namespace Channel
