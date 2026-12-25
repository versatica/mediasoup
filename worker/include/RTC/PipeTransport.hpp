#ifndef MS_RTC_PIPE_TRANSPORT_HPP
#define MS_RTC_PIPE_TRANSPORT_HPP

#include "common.hpp"
#include "handles/SendCallbacks.hpp"
#include "RTC/RTCP/packet/CompoundPacket.hpp"
#include "RTC/RTCP/packet/Packet.hpp"
#include "RTC/SRTP/SrtpSession.hpp"
#include "RTC/StatsCollector.hpp"
#include "RTC/Transport.hpp"
#include "RTC/TransportTuple.hpp"
#include "RTC/TransportTypes.hpp"
#include "RTC/UdpSocket.hpp"
#include "SharedInterface.hpp"
#include <FBS/RTC/PipeTransport.h>
#include <flatbuffers/buffer.h>
#include <flatbuffers/flatbuffer_builder.h>
#include <uv.h>
#include <string>

namespace RTC
{
	class PipeTransport : public RTC::Transport, public RTC::UdpSocket::Listener
	{
	private:
		/**
		 * `PipeTransport` just allows AEAD_AES_256_GCM SRTP crypto suite.
		 */
		static constexpr RTC::SRTP::Types::SrtpCryptoSuite SrtpCryptoSuite{
			RTC::SRTP::Types::SrtpCryptoSuite::AEAD_AES_256_GCM
		};
		/**
		 * Master length of AEAD_AES_256_GCM.
		 */
		static constexpr size_t SrtpMasterLength{ 44 };

	public:
		PipeTransport(
		  SharedInterface* shared,
		  const std::string& id,
		  RTC::Transport::Listener* listener,
		  const FBS::RTC::PipeTransportOptions* options);

		~PipeTransport() override;

	public:
		flatbuffers::Offset<FBS::RTC::PipeTransportDump> FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder) const;

	public:
		// Methods inherited from Channel::ChannelSocket::RequestHandler.

		void HandleRequest(Channel::ChannelRequest* request) override;

	public:
		// Methods inherited from Channel::ChannelSocket::NotificationHandler.

		void HandleNotification(Channel::ChannelNotification* notification) override;

	protected:
		/**
		 * Adds the stats objects common to every transport and the ones of this
		 * transport.
		 */
		void FillBufferStats(
		  flatbuffers::FlatBufferBuilder& builder, RTC::StatsCollector& statsCollector) override;

	private:
		bool IsCongestionControlSupported() const override
		{
			return false;
		}

		bool IsPipe() const override
		{
			return true;
		}

		bool IsConnected() const override;

		size_t GetPacketOverhead() const override;

		size_t GetRecvRtpTrailerLength() const override;

		size_t GetSendRtpTrailerLength() const override;

		void FillPerTransportStats(PerTransportStats& perTransportStats) const override;

		bool HasSrtp() const;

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

		void OnPacketReceived(
		  const RTC::TransportTuple* tuple,
		  const uint8_t* data,
		  size_t len,
		  size_t bufferLen,
		  int64_t receivedAtUs);

		void OnRtpDataReceived(
		  const RTC::TransportTuple* tuple,
		  const uint8_t* data,
		  size_t len,
		  size_t bufferLen,
		  int64_t receivedAtUs);

		void OnRtcpDataReceived(
		  const RTC::TransportTuple* tuple, const uint8_t* data, size_t len, int64_t receivedAtUs);

		void OnSctpDataReceived(
		  const RTC::TransportTuple* tuple, const uint8_t* data, size_t len, int64_t receivedAtUs);

	public:
		// Pure virtual methods inherited from RTC::UdpSocket::Listener.

		void OnUdpSocketPacketReceived(
		  RTC::UdpSocket* socket,
		  const uint8_t* data,
		  size_t len,
		  size_t bufferLen,
		  const sockaddr* remoteAddr,
		  int64_t receivedAtUs) override;

	private:
		std::unique_ptr<RTC::UdpSocket> udpSocket;
		std::unique_ptr<RTC::TransportTuple> tuple;
		std::unique_ptr<RTC::SRTP::SrtpSession> srtpRecvSession;
		std::unique_ptr<RTC::SRTP::SrtpSession> srtpSendSession;
		RTC::TransportTypes::ListenInfo listenInfo;
		sockaddr_storage remoteAddrStorage{};
		const bool rtx;
		std::string srtpKey;
		std::string srtpKeyBase64;
	};
} // namespace RTC

#endif
