#ifndef MS_RTC_DATA_PRODUCER_HPP
#define MS_RTC_DATA_PRODUCER_HPP

#include "common.hpp"
#include "channel/ChannelRequest.hpp"
#include "channel/ChannelSocket.hpp"
#include "RTC/DataProducerTypes.hpp"
#include "RTC/SCTP/public/Message.hpp"
#include "RTC/SCTP/public/SctpTypes.hpp"
#include "RTC/StatsCollector.hpp"
#include "SharedInterface.hpp"
#include <FBS/RTC/DataProducer.h>
#include <FBS/RTC/Transport.h>
#include <flatbuffers/buffer.h>
#include <flatbuffers/flatbuffer_builder.h>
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
			virtual void OnDataProducerPacketReceived(RTC::DataProducer* dataProducer, size_t len) = 0;

			virtual void OnDataProducerMessageReceived(
			  RTC::DataProducer* dataProducer,
			  RTC::SCTP::Message message,
			  const std::vector<uint16_t>& subchannels,
			  std::optional<uint16_t> requiredSubchannel,
			  std::optional<uint16_t> ignoredSubchannel) = 0;

			/**
			 * Obtains the current state of the SCTP association.
			 *
			 * @remarks
			 * - Only called for DataProducers of type SCTP.
			 */
			virtual RTC::SCTP::Types::AssociationState OnDataProducerNeedSctpState(
			  const RTC::DataProducer* dataProducer) const = 0;

			virtual void OnDataProducerPaused(RTC::DataProducer* dataProducer) = 0;

			virtual void OnDataProducerResumed(RTC::DataProducer* dataProducer) = 0;
		};

	public:
		DataProducer(
		  SharedInterface* shared,
		  const std::string& id,
		  size_t maxMessageSize,
		  RTC::DataProducer::Listener* listener,
		  const FBS::RTC::TransportProduceDataRequest* data);

		~DataProducer() override;

	public:
		flatbuffers::Offset<FBS::RTC::DataProducerDump> FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder) const;

		void FillBufferStats(
		  flatbuffers::FlatBufferBuilder& builder, RTC::StatsCollector& statsCollector) const;

		RTC::DataProducerTypes::Type GetType() const
		{
			return this->type;
		}

		/**
		 * SCTP stream parameters of the DataProducer.
		 *
		 * @remarks
		 * - Only valid in a DataProducer of type SCTP. Calling it in any other
		 *   aborts.
		 */
		const RTC::SCTP::Types::SctpStreamParameters& GetSctpStreamParameters() const;

		bool IsPaused() const
		{
			return this->paused;
		}

		void ReceiveMessage(
		  RTC::SCTP::Message message,
		  const std::vector<uint16_t>& subchannels,
		  std::optional<uint16_t> requiredSubchannel,
		  std::optional<uint16_t> ignoredSubchannel);

	public:
		// Methods inherited from Channel::ChannelSocket::RequestHandler.

		void HandleRequest(Channel::ChannelRequest* request) override;

	public:
		// Methods inherited from Channel::ChannelSocket::NotificationHandler.

		void HandleNotification(Channel::ChannelNotification* notification) override;

	public:
		const std::string id;

	private:
		SharedInterface* const shared;
		const size_t maxMessageSize;
		RTC::DataProducer::Listener* const listener;
		const RTC::DataProducerTypes::Type type;
		std::optional<RTC::SCTP::Types::SctpStreamParameters> sctpStreamParameters;
		const std::string label;
		const std::string protocol;
		bool paused;
		size_t messagesReceived{ 0 };
		size_t bytesReceived{ 0 };
	};
} // namespace RTC

#endif
