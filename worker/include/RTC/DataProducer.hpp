#ifndef MS_RTC_DATA_PRODUCER_HPP
#define MS_RTC_DATA_PRODUCER_HPP

#include "common.hpp"
#include "Channel/ChannelRequest.hpp"
#include "Channel/ChannelSocket.hpp"
#include "RTC/SCTP/public/Message.hpp"
#include "RTC/SCTP/sctpDictionaries.hpp"
#include "SharedInterface.hpp"
#include <FBS/dataProducer.h>
#include <FBS/transport.h>
#include <string>
#include <vector>

namespace RTC
{
	class DataProducer : public Channel::ChannelSocket::RequestHandler,
	                     public Channel::ChannelSocket::NotificationHandler
	{
	public:
		class Listener
		{
		public:
			virtual ~Listener() = default;

		public:
			virtual void OnDataProducerReceiveData(RTC::DataProducer* dataProducer, size_t len) = 0;

			virtual void OnDataProducerMessageReceived(
			  RTC::DataProducer* dataProducer,
			  RTC::SCTP::Message message,
			  const std::vector<uint16_t>& subchannels,
			  std::optional<uint16_t> requiredSubchannel,
			  std::optional<uint16_t> ignoredSubchannel) = 0;

			virtual void OnDataProducerPaused(RTC::DataProducer* dataProducer) = 0;

			virtual void OnDataProducerResumed(RTC::DataProducer* dataProducer) = 0;
		};

	public:
		enum class Type : uint8_t
		{
			SCTP = 0,
			DIRECT
		};

	public:
		DataProducer(
		  SharedInterface* shared,
		  const std::string& id,
		  size_t maxMessageSize,
		  RTC::DataProducer::Listener* listener,
		  const FBS::Transport::ProduceDataRequest* data);

		~DataProducer() override;

	public:
		flatbuffers::Offset<FBS::DataProducer::DumpResponse> FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder) const;

		flatbuffers::Offset<FBS::DataProducer::GetStatsResponse> FillBufferStats(
		  flatbuffers::FlatBufferBuilder& builder) const;

		Type GetType() const
		{
			return this->type;
		}

		const RTC::SCTP::SctpStreamParameters& GetSctpStreamParameters() const
		{
			return this->sctpStreamParameters;
		}

		bool IsPaused() const
		{
			return this->paused;
		}

		void ReceiveMessage(
		  RTC::SCTP::Message message,
		  const std::vector<uint16_t>& subchannels,
		  std::optional<uint16_t> requiredSubchannel,
		  std::optional<uint16_t> ignoredSubchannel);

		/* Methods inherited from Channel::ChannelSocket::RequestHandler. */
	public:
		void HandleRequest(Channel::ChannelRequest* request) override;

		/* Methods inherited from Channel::ChannelSocket::NotificationHandler. */
	public:
		void HandleNotification(Channel::ChannelNotification* notification) override;

	public:
		// Passed by argument.
		const std::string id;

	private:
		// Passed by argument.
		SharedInterface* const shared;
		const size_t maxMessageSize;
		RTC::DataProducer::Listener* const listener;
		// Others.
		Type type;
		RTC::SCTP::SctpStreamParameters sctpStreamParameters;
		const std::string label;
		const std::string protocol;
		bool paused;
		size_t messagesReceived{ 0 };
		size_t bytesReceived{ 0 };
	};
} // namespace RTC

#endif
