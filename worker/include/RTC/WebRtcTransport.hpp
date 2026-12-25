#ifndef MS_RTC_WEBRTC_TRANSPORT_HPP
#define MS_RTC_WEBRTC_TRANSPORT_HPP

#include "common.hpp"
#include "handles/SendCallbacks.hpp"
#include "RTC/DTLS/DtlsTransport.hpp"
#include "RTC/ICE/IceCandidate.hpp"
#include "RTC/ICE/IceServer.hpp"
#include "RTC/ICE/StunPacket.hpp"
#include "RTC/RTCP/packet/CompoundPacket.hpp"
#include "RTC/RTCP/packet/Packet.hpp"
#include "RTC/SRTP/SrtpSession.hpp"
#include "RTC/StatsCollector.hpp"
#include "RTC/TcpConnection.hpp"
#include "RTC/TcpServer.hpp"
#include "RTC/Transport.hpp"
#include "RTC/TransportTuple.hpp"
#include "RTC/UdpSocket.hpp"
#include "SharedInterface.hpp"
#include <FBS/RTC/WebRtcTransport.h>
#include <flatbuffers/buffer.h>
#include <flatbuffers/flatbuffer_builder.h>
#include <uv.h>
#include <string>
#include <vector>

namespace RTC
{
	class WebRtcTransport : public RTC::Transport,
	                        public RTC::UdpSocket::Listener,
	                        public RTC::TcpServer::Listener,
	                        public RTC::TcpConnection::Listener,
	                        public RTC::ICE::IceServer::Listener,
	                        public RTC::DTLS::DtlsTransport::Listener
	{
	public:
		class WebRtcTransportListener
		{
		public:
			virtual ~WebRtcTransportListener() = default;

		public:
			virtual void OnWebRtcTransportCreated(RTC::WebRtcTransport* webRtcTransport) = 0;

			virtual void OnWebRtcTransportClosed(RTC::WebRtcTransport* webRtcTransport) = 0;

			virtual void OnWebRtcTransportLocalIceUsernameFragmentAdded(
			  RTC::WebRtcTransport* webRtcTransport, const std::string& usernameFragment) = 0;

			virtual void OnWebRtcTransportLocalIceUsernameFragmentRemoved(
			  RTC::WebRtcTransport* webRtcTransport, const std::string& usernameFragment) = 0;

			virtual void OnWebRtcTransportTransportTupleAdded(
			  RTC::WebRtcTransport* webRtcTransport, const RTC::TransportTuple* tuple) = 0;

			virtual void OnWebRtcTransportTransportTupleRemoved(
			  RTC::WebRtcTransport* webRtcTransport, const RTC::TransportTuple* tuple) = 0;
		};

	public:
		/**
		 * This constructor is used when the `WebRtcTransport` doesn't use a
		 * `WebRtcServer`.
		 */
		WebRtcTransport(
		  SharedInterface* shared,
		  const std::string& id,
		  RTC::Transport::Listener* listener,
		  const FBS::RTC::WebRtcTransportOptions* options);

		/**
		 * This constructor is used when the `WebRtcTransport` uses a `WebRtcServer`.
		 */
		WebRtcTransport(
		  SharedInterface* shared,
		  const std::string& id,
		  RTC::Transport::Listener* listener,
		  WebRtcTransportListener* webRtcTransportListener,
		  const std::vector<RTC::ICE::IceCandidate>& iceCandidates,
		  const FBS::RTC::WebRtcTransportOptions* options);

		~WebRtcTransport() override;

	public:
		flatbuffers::Offset<FBS::RTC::WebRtcTransportDump> FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder) const;

		void ProcessStunPacketFromWebRtcServer(
		  RTC::TransportTuple* tuple, const RTC::ICE::StunPacket* packet, int64_t receivedAtUs);

		void ProcessNonStunPacketFromWebRtcServer(
		  RTC::TransportTuple* tuple,
		  const uint8_t* data,
		  size_t len,
		  size_t bufferLen,
		  int64_t receivedAtUs);

		void RemoveTuple(RTC::TransportTuple* tuple);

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
			return true;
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

		void MayRunDtlsTransport();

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
		  RTC::TransportTuple* tuple,
		  const uint8_t* data,
		  size_t len,
		  size_t bufferLen,
		  int64_t receivedAtUs);

		void OnStunDataReceived(
		  RTC::TransportTuple* tuple, const uint8_t* data, size_t len, int64_t receivedAtUs);

		void OnDtlsDataReceived(
		  const RTC::TransportTuple* tuple, const uint8_t* data, size_t len, int64_t receivedAtUs);

		void OnRtpDataReceived(
		  RTC::TransportTuple* tuple,
		  const uint8_t* data,
		  size_t len,
		  size_t bufferLen,
		  int64_t receivedAtUs);

		void OnRtcpDataReceived(
		  RTC::TransportTuple* tuple, const uint8_t* data, size_t len, int64_t receivedAtUs);

	public:
		// Pure virtual methods inherited from RTC::UdpSocket::Listener.

		void OnUdpSocketPacketReceived(
		  RTC::UdpSocket* socket,
		  const uint8_t* data,
		  size_t len,
		  size_t bufferLen,
		  const sockaddr* remoteAddr,
		  int64_t receivedAtUs) override;

	public:
		// Pure virtual methods inherited from RTC::TcpServer::Listener.

		void OnRtcTcpConnectionClosed(RTC::TcpServer* tcpServer, RTC::TcpConnection* connection) override;

	public:
		// Pure virtual methods inherited from RTC::TcpConnection::Listener.

		void OnTcpConnectionPacketReceived(
		  RTC::TcpConnection* connection,
		  const uint8_t* data,
		  size_t len,
		  size_t bufferLen,
		  int64_t receivedAtUs) override;

	public:
		// Pure virtual methods inherited from RTC::ICE::IceServer::Listener.

		void OnIceServerSendStunPacket(
		  RTC::ICE::IceServer* iceServer,
		  const RTC::ICE::StunPacket* packet,
		  const RTC::TransportTuple* tuple) override;

		void OnIceServerLocalUsernameFragmentAdded(
		  RTC::ICE::IceServer* iceServer, const std::string& usernameFragment) override;

		void OnIceServerLocalUsernameFragmentRemoved(
		  RTC::ICE::IceServer* iceServer, const std::string& usernameFragment) override;

		void OnIceServerTupleAdded(RTC::ICE::IceServer* iceServer, RTC::TransportTuple* tuple) override;

		void OnIceServerTupleRemoved(RTC::ICE::IceServer* iceServer, RTC::TransportTuple* tuple) override;

		void OnIceServerSelectedTuple(
		  RTC::ICE::IceServer* iceServer, const RTC::TransportTuple* tuple) override;

		void OnIceServerConnected(RTC::ICE::IceServer* iceServer) override;

		void OnIceServerCompleted(RTC::ICE::IceServer* iceServer) override;

		void OnIceServerDisconnected(RTC::ICE::IceServer* iceServer) override;

	public:
		// Pure virtual methods inherited from RTC::DTLS::DtlsTransport::Listener.

		void OnDtlsTransportConnecting(RTC::DTLS::DtlsTransport* dtlsTransport) override;

		void OnDtlsTransportConnected(
		  RTC::DTLS::DtlsTransport* dtlsTransport,
		  RTC::SRTP::Types::SrtpCryptoSuite srtpCryptoSuite,
		  const uint8_t* srtpLocalKey,
		  size_t srtpLocalKeyLen,
		  const uint8_t* srtpRemoteKey,
		  size_t srtpRemoteKeyLen) override;

		void OnDtlsTransportFailed(RTC::DTLS::DtlsTransport* dtlsTransport) override;

		void OnDtlsTransportClosed(RTC::DTLS::DtlsTransport* dtlsTransport) override;

		void OnDtlsTransportSendData(
		  RTC::DTLS::DtlsTransport* dtlsTransport, const uint8_t* data, size_t len) override;

		void OnDtlsTransportApplicationDataReceived(
		  RTC::DTLS::DtlsTransport* dtlsTransport,
		  const uint8_t* data,
		  size_t len,
		  int64_t receivedAtUs) override;

	private:
		WebRtcTransportListener* const webRtcTransportListener{ nullptr };
		std::unique_ptr<RTC::ICE::IceServer> iceServer;
		std::vector<std::unique_ptr<RTC::UdpSocket>> udpSockets;
		std::vector<std::unique_ptr<RTC::TcpServer>> tcpServers;
		std::unique_ptr<RTC::DTLS::DtlsTransport> dtlsTransport;
		std::unique_ptr<RTC::SRTP::SrtpSession> srtpRecvSession;
		std::unique_ptr<RTC::SRTP::SrtpSession> srtpSendSession;
		/**
		 * Whether the `WEBRTCTRANSPORT_CONNECT` request was successfully handled.
		 */
		bool connectCalled{ false };
		std::vector<RTC::ICE::IceCandidate> iceCandidates;
		RTC::DTLS::Types::DtlsRole dtlsRole{ RTC::DTLS::Types::DtlsRole::AUTO };
	};
} // namespace RTC

#endif
