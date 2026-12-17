#ifndef MS_RTC_DIRECT_TRANSPORT_HPP
#define MS_RTC_DIRECT_TRANSPORT_HPP

#include "common.hpp"
#include "handles/SendCallbacks.hpp"
#include "RTC/RTCP/packet/CompoundPacket.hpp"
#include "RTC/RTCP/packet/Packet.hpp"
#include "RTC/Transport.hpp"
#include "SharedInterface.hpp"
#include <FBS/RTC/DirectTransport.h>
#include <flatbuffers/buffer.h>
#include <flatbuffers/flatbuffer_builder.h>
#include <string>

namespace RTC
{
	class DirectTransport : public RTC::Transport
	{
	public:
		DirectTransport(
		  SharedInterface* shared,
		  const std::string& id,
		  RTC::Transport::Listener* listener,
		  const FBS::RTC::DirectTransportOptions* options);

		~DirectTransport() override;

	public:
		flatbuffers::Offset<FBS::RTC::DirectTransportDump> FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder) const;

	private:
		bool IsCongestionControlSupported() const override
		{
			return false;
		}

		bool IsPipe() const override
		{
			return false;
		}

		bool IsConnected() const override;

		size_t GetPacketOverhead() const override;

		size_t GetRecvRtpTrailerLength() const override;

		size_t GetSendRtpTrailerLength() const override;

		void FillPerTransportStats(PerTransportStats& perTransportStats) const override;

		void SendRtpPacket(RTC::Consumer* consumer, RTC::RTP::Packet* packet, onSendCallback cb = {}) override;

		void SendRtcpPacket(const RTC::RTCP::Packet* packet) override;

		void SendRtcpCompoundPacket(const RTC::RTCP::CompoundPacket* compoundPacket) override;

		void SendMessage(
		  RTC::DataConsumer* dataConsumer,
		  RTC::SCTP::Message message,
		  onMessageQueuedCallback cb = {}) override;

		bool SendData(const uint8_t* data, size_t len) override;

		void RecvStreamClosed(uint32_t ssrc) override;

		void SendStreamClosed(uint32_t ssrc) override;

	public:
		// Methods inherited from Channel::ChannelSocket::RequestHandler.

		void HandleRequest(Channel::ChannelRequest* request) override;

	public:
		// Methods inherited from Channel::ChannelSocket::NotificationHandler.

		void HandleNotification(Channel::ChannelNotification* notification) override;
	};
} // namespace RTC

#endif
