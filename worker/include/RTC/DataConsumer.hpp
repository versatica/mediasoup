#ifndef MS_RTC_DATA_CONSUMER_HPP
#define MS_RTC_DATA_CONSUMER_HPP

#include "common.hpp"
#include "Channel/ChannelRequest.hpp"
#include "Channel/ChannelSocket.hpp"
#include "handles/SendCallbacks.hpp"
#include "RTC/SCTP/public/Message.hpp"
#include "RTC/SCTP/sctpDictionaries.hpp"
#include "SharedInterface.hpp"
#include <FBS/dataConsumer.h>
#include <FBS/transport.h>
#include <ankerl/unordered_dense.h>
#include <string>
#include <vector>

namespace RTC
{
	class DataConsumer : public Channel::ChannelSocket::RequestHandler
	{
	public:
		class Listener
		{
		public:
			virtual ~Listener() = default;

		public:
			virtual void OnDataConsumerSendMessage(
			  RTC::DataConsumer* dataConsumer, RTC::SCTP::Message message, onMessageQueuedCallback cb) = 0;

			virtual void OnDataConsumerNeedBufferedAmount(
			  const RTC::DataConsumer* dataConsumer, uint32_t& bufferedAmount) const = 0;

			virtual void OnDataConsumerNeedBufferedAmountLowThreshold(
			  const RTC::DataConsumer* dataConsumer, uint32_t& bufferedAmountLowThreshold) const = 0;

			virtual void OnDataConsumerSetBufferedAmountLowThreshold(
			  RTC::DataConsumer* dataConsumer, uint32_t bytes) const = 0;

			virtual void OnDataConsumerDataProducerClosed(RTC::DataConsumer* dataConsumer) = 0;
		};

	public:
		enum class Type : uint8_t
		{
			SCTP = 0,
			DIRECT
		};

	public:
		DataConsumer(
		  SharedInterface* shared,
		  const std::string& id,
		  const std::string& dataProducerId,
		  RTC::DataConsumer::Listener* listener,
		  const FBS::Transport::ConsumeDataRequest* data,
		  size_t maxMessageSize,
		  bool pipe);

		~DataConsumer() override;

	public:
		flatbuffers::Offset<FBS::DataConsumer::DumpResponse> FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder) const;

		flatbuffers::Offset<FBS::DataConsumer::GetStatsResponse> FillBufferStats(
		  flatbuffers::FlatBufferBuilder& builder) const;

		Type GetType() const
		{
			return this->type;
		}

		const RTC::SCTP::SctpStreamParameters& GetSctpStreamParameters() const
		{
			return this->sctpStreamParameters;
		}

		bool IsActive() const
		{
			// It's active if DataConsumer and DataProducer are not paused and the SCTP
			// association (if any) is not closed.
			// clang-format off
			return (
				(this->type == DataConsumer::Type::DIRECT || !this->sctpAssociationClosed) &&
				!this->paused &&
				!this->dataProducerPaused &&
				!this->dataProducerClosed
			);
			// clang-format on
		}

		bool IsPaused() const
		{
			return this->paused;
		}

		bool IsDataProducerPaused() const
		{
			return this->dataProducerPaused;
		}

		void DataProducerPaused();

		void DataProducerResumed();

		void SctpAssociationClosed();

		void SctpBufferedAmountLow(uint32_t bufferedAmount) const;

		void SctpSendBufferFull() const;

		void DataProducerClosed();

		/**
		 * Verifies if given subchannels would allow a message to be delivered to
		 * the DataConsumer endpoint or not.
		 *
		 * @remarks
		 * - This method must be called before invoking `SendMessage()` if subchannels
		 *   are given to `SendMessage()`.
		 */
		[[nodiscard]] bool VerifySubchannels(
		  const std::vector<uint16_t>& subchannels,
		  std::optional<uint16_t> requiredSubchannel,
		  std::optional<uint16_t> ignoredSubchannel) const;

		bool SendMessage(
		  RTC::SCTP::Message message,
		  const std::vector<uint16_t>& subchannels,
		  std::optional<uint16_t> requiredSubchannel,
		  std::optional<uint16_t> ignoredSubchannel,
		  onMessageQueuedCallback cb = {});

		/* Methods inherited from Channel::ChannelSocket::RequestHandler. */
	public:
		void HandleRequest(Channel::ChannelRequest* request) override;

	public:
		// Passed by argument.
		const std::string id;
		const std::string dataProducerId;

	private:
		// Passed by argument.
		SharedInterface* const shared;
		RTC::DataConsumer::Listener* const listener;
		const size_t maxMessageSize;
		const bool pipe;
		// Others.
		Type type;
		RTC::SCTP::SctpStreamParameters sctpStreamParameters;
		const std::string label;
		const std::string protocol;
		ankerl::unordered_dense::set<uint16_t> subchannels;
		bool sctpAssociationClosed{ false };
		bool paused;
		bool dataProducerPaused{ false };
		bool dataProducerClosed{ false };
		size_t messagesSent{ 0 };
		size_t bytesSent{ 0 };
	};
} // namespace RTC

#endif
