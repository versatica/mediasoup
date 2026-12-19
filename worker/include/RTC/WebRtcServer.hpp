#ifndef MS_RTC_WEBRTC_SERVER_HPP
#define MS_RTC_WEBRTC_SERVER_HPP

#include "common.hpp"
#include "channel/ChannelRequest.hpp"
#include "RTC/ICE/IceCandidate.hpp"
#include "RTC/ICE/StunPacket.hpp"
#include "RTC/TcpConnection.hpp"
#include "RTC/TcpServer.hpp"
#include "RTC/TransportTuple.hpp"
#include "RTC/UdpSocket.hpp"
#include "RTC/WebRtcTransport.hpp"
#include "SharedInterface.hpp"
#include <FBS/RTC/TransportTypes.h>
#include <FBS/RTC/WebRtcServer.h>
#include <flatbuffers/flatbuffers.h>
#include <uv.h>
#include <ankerl/unordered_dense.h>
#include <string>
#include <vector>

namespace RTC
{
	class WebRtcServer : public RTC::UdpSocket::Listener,
	                     public RTC::TcpServer::Listener,
	                     public RTC::TcpConnection::Listener,
	                     public RTC::WebRtcTransport::WebRtcTransportListener,
	                     public Channel::ChannelSocket::RequestHandler
	{
	private:
		struct UdpSocketOrTcpServer
		{
			/**
			 * Expose a constructor to use `std::vector::emplace_back()`.
			 */
			UdpSocketOrTcpServer(
			  std::unique_ptr<RTC::UdpSocket> udpSocket,
			  std::unique_ptr<RTC::TcpServer> tcpServer,
			  bool exposeInternalIp)
			  : udpSocket(std::move(udpSocket)),
			    tcpServer(std::move(tcpServer)),
			    exposeInternalIp(exposeInternalIp)
			{
			}

			std::unique_ptr<RTC::UdpSocket> udpSocket;
			std::unique_ptr<RTC::TcpServer> tcpServer;
			bool exposeInternalIp;
		};

	private:
		static std::string GetLocalIceUsernameFragmentFromReceivedStunPacket(
		  const RTC::ICE::StunPacket* packet);

	public:
		WebRtcServer(
		  SharedInterface* shared,
		  const std::string& id,
		  const flatbuffers::Vector<flatbuffers::Offset<FBS::RTC::TransportTypes::ListenInfo>>* listenInfos);

		~WebRtcServer() override;

	public:
		flatbuffers::Offset<FBS::RTC::WebRtcServerDump> FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder) const;

		std::vector<RTC::ICE::IceCandidate> GetIceCandidates(
		  bool enableUdp, bool enableTcp, bool preferUdp, bool preferTcp) const;

	public:
		// Methods inherited from Channel::ChannelSocket::RequestHandler.

		void HandleRequest(Channel::ChannelRequest* request) override;

	private:
		void OnPacketReceived(
		  RTC::TransportTuple* tuple,
		  const uint8_t* data,
		  size_t len,
		  size_t bufferLen,
		  int64_t receivedAtUs);

		void OnStunDataReceived(
		  RTC::TransportTuple* tuple, const uint8_t* data, size_t len, int64_t receivedAtUs);

		void OnNonStunDataReceived(
		  RTC::TransportTuple* tuple,
		  const uint8_t* data,
		  size_t len,
		  size_t bufferLen,
		  int64_t receivedAtUs);

	public:
		// Pure virtual methods inherited from RTC::WebRtcTransport::WebRtcTransportListener.

		void OnWebRtcTransportCreated(RTC::WebRtcTransport* webRtcTransport) override;

		void OnWebRtcTransportClosed(RTC::WebRtcTransport* webRtcTransport) override;

		void OnWebRtcTransportLocalIceUsernameFragmentAdded(
		  RTC::WebRtcTransport* webRtcTransport, const std::string& usernameFragment) override;

		void OnWebRtcTransportLocalIceUsernameFragmentRemoved(
		  RTC::WebRtcTransport* webRtcTransport, const std::string& usernameFragment) override;

		void OnWebRtcTransportTransportTupleAdded(
		  RTC::WebRtcTransport* webRtcTransport, const RTC::TransportTuple* tuple) override;

		void OnWebRtcTransportTransportTupleRemoved(
		  RTC::WebRtcTransport* webRtcTransport, const RTC::TransportTuple* tuple) override;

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
		const std::string id;

	private:
		SharedInterface* const shared;
		/**
		 * Vector of UdpSockets and TcpServers in the user given order.
		 */
		std::vector<UdpSocketOrTcpServer> udpSocketOrTcpServers;
		/**
		 * Set of WebRtcTransports.
		 */
		ankerl::unordered_dense::set<RTC::WebRtcTransport*> webRtcTransports;
		/**
		 * Map of WebRtcTransports indexed by local ICE usernameFragment.
		 */
		ankerl::unordered_dense::map<std::string, RTC::WebRtcTransport*> mapLocalIceUsernameFragmentWebRtcTransport;
		/**
		 * Map of WebRtcTransports indexed by TransportTuple::TupleKey.
		 */
		ankerl::unordered_dense::
		  map<RTC::TransportTuple::TupleKey, RTC::WebRtcTransport*, RTC::TransportTuple::TupleKeyHash>
		    mapTupleWebRtcTransport;
		/**
		 * Whether the destructor has been called.
		 */
		bool closing{ false };
	};
} // namespace RTC

#endif
