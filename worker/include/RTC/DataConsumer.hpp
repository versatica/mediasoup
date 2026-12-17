#ifndef MS_RTC_DATA_CONSUMER_HPP
#define MS_RTC_DATA_CONSUMER_HPP

#include "common.hpp"
#include "channel/ChannelRequest.hpp"
#include "channel/ChannelSocket.hpp"
#include "handles/SendCallbacks.hpp"
#include "RTC/DataConsumerTypes.hpp"
#include "RTC/SCTP/public/Message.hpp"
#include "RTC/SCTP/public/SctpTypes.hpp"
#include "RTC/StatsCollector.hpp"
#include "SharedInterface.hpp"
#include <FBS/RTC/DataConsumer.h>
#include <FBS/RTC/Transport.h>
#include <flatbuffers/buffer.h>
#include <flatbuffers/flatbuffer_builder.h>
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

			/**
			 * Obtains the current state of the SCTP association.
			 *
			 * @remarks
			 * - Only called for DataConsumers of type SCTP.
			 */
			virtual RTC::SCTP::Types::AssociationState OnDataConsumerNeedSctpState(
			  const RTC::DataConsumer* dataConsumer) const = 0;

			virtual void OnDataConsumerSetBufferedAmountLowThreshold(
			  RTC::DataConsumer* dataConsumer, uint32_t bytes) const = 0;

			virtual void OnDataConsumerDataProducerClosed(RTC::DataConsumer* dataConsumer) = 0;
		};

	public:
		DataConsumer(
		  SharedInterface* shared,
		  const std::string& id,
		  const std::string& dataProducerId,
		  RTC::DataConsumer::Listener* listener,
		  const FBS::RTC::TransportConsumeDataRequest* data,
		  size_t maxMessageSize,
		  bool pipe);

		~DataConsumer() override;

	public:
		flatbuffers::Offset<FBS::RTC::DataConsumerDump> FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder) const;

		void FillBufferStats(
		  flatbuffers::FlatBufferBuilder& builder, RTC::StatsCollector& statsCollector) const;

		RTC::DataConsumerTypes::Type GetType() const
		{
			return this->type;
		}

		/**
		 * SCTP stream parameters of the DataConsumer.
		 *
		 * @remarks
		 * - Only valid in a DataConsumer of type SCTP. Calling it in any other
		 *   aborts.
		 */
		const RTC::SCTP::Types::SctpStreamParameters& GetSctpStreamParameters() const;

		bool IsActive() const
		{
			// It's active if DataConsumer and DataProducer are not paused and the SCTP
			// association (if any) is not closed.
			return (
			  (this->type == RTC::DataConsumerTypes::Type::DIRECT || !this->sctpAssociationClosed) &&
			  !this->paused && !this->dataProducerPaused && !this->dataProducerClosed);
		}

		bool IsPaused() const
		{
			return this->paused;
		}

		bool IsDataProducerPaused() const
		{
			return this->dataProducerPaused;
		}

		/**
		 * Whether a message was rejected because the SCTP send buffer was full and
		 * no 'bufferedamountlow' event has been emitted since then.
		 */
		bool IsWaitingForSctpBufferedAmountLow() const
		{
			return this->waitingForSctpBufferedAmountLow;
		}

		void DataProducerPaused();

		void DataProducerResumed();

		void SctpAssociationClosed();

		void SctpBufferedAmountLow(uint32_t bufferedAmount);

		void SctpSendBufferFull();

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

	public:
		// Methods inherited from Channel::ChannelSocket::RequestHandler.

		void HandleRequest(Channel::ChannelRequest* request) override;

	public:
		const std::string id;
		const std::string dataProducerId;

	private:
		SharedInterface* const shared;
		RTC::DataConsumer::Listener* const listener;
		const size_t maxMessageSize;
		const bool pipe;
		const RTC::DataConsumerTypes::Type type;
		std::optional<RTC::SCTP::Types::SctpStreamParameters> sctpStreamParameters;
		const std::string label;
		const std::string protocol;
		ankerl::unordered_dense::set<uint16_t> subchannels;
		bool sctpAssociationClosed{ false };
		bool waitingForSctpBufferedAmountLow{ false };
		bool paused;
		bool dataProducerPaused{ false };
		bool dataProducerClosed{ false };
		size_t messagesSent{ 0 };
		size_t bytesSent{ 0 };
	};
} // namespace RTC

#endif
