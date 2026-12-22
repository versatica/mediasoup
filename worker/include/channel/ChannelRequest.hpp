#ifndef MS_CHANNEL_REQUEST_HPP
#define MS_CHANNEL_REQUEST_HPP

#include "common.hpp"
#include <FBS/channel/ChannelRequest.h>
#include <flatbuffers/buffer.h>
#include <flatbuffers/flatbuffer_builder.h>
#include <string>
#include <string_view>

namespace Channel
{
	// Avoid cyclic #include problem by declaring classes instead of including
	// the corresponding header files.
	class ChannelSocket;

	class ChannelRequest
	{
	public:
		using Method = FBS::Channel::ChannelRequestBody;

	public:
		static thread_local flatbuffers::FlatBufferBuilder bufferBuilder;

	public:
		ChannelRequest(Channel::ChannelSocket* channel, const FBS::Channel::ChannelRequest* request);

		~ChannelRequest() = default;

		flatbuffers::FlatBufferBuilder& GetBufferBuilder() const
		{
			return ChannelRequest::bufferBuilder;
		}

		void Accept();

		/**
		 * The type of the response body is deduced from `Body`.
		 */
		template<class Body>
		void Accept(const flatbuffers::Offset<Body>& body)
		{
			static_assert(
			  FBS::Channel::ChannelRequestResponseBodyTraits<Body>::enum_value !=
			    FBS::Channel::ChannelRequestResponseBody::NONE,
			  "Body is not a response body");

			Accept(FBS::Channel::ChannelRequestResponseBodyTraits<Body>::enum_value, body.Union());
		}

		void Error(const char* reason);

		void TypeError(const char* reason);

		void NotFoundError(const char* reason);

	private:
		void Accept(FBS::Channel::ChannelRequestResponseBody type, flatbuffers::Offset<void> body);

		void Send(const uint8_t* buffer, size_t size) const;

		void SendResponse(const flatbuffers::Offset<FBS::Channel::ChannelRequestResponse>& response) const;

	public:
		Channel::ChannelSocket* const channel;
		const FBS::Channel::ChannelRequest* const data;
		const uint32_t id;
		const Method method;
		const std::string_view methodStr;
		const std::string handlerId;
		bool replied{ false };
	};
} // namespace Channel

#endif
