#define MS_CLASS "RTC::WebRtcServer"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/WebRtcServer.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "RTC/Consts.hpp"
#include "Settings.hpp"
#include "Utils.hpp"

namespace RTC
{
	/* Static. */

	static constexpr uint16_t IceCandidateDefaultLocalPriority{ 10000 };

	// We just provide "host" candidates so type preference is fixed.
	static constexpr uint16_t IceTypePreference{ 64 };

	// We do not support non rtcp-mux so component is always 1.
	static constexpr uint16_t IceComponent{ 1 };

	// Time given to an accepted TCP connection to become an ICE tuple before it
	// is closed.
	static constexpr int64_t TcpConnectionValidationTimeoutMs{ 10000 };

	static uint32_t generateIceCandidatePriority(uint16_t localPreference)
	{
		MS_TRACE();

		// Recommended formula in RFC 8445 section 5.1.2.1:
		//   (2^24) * type preference + (2^8) * local preference + (2^0) * (256 - component ID).
		return (static_cast<uint32_t>(IceTypePreference) << 24) +
		       (static_cast<uint32_t>(localPreference) << 8) + (256 - IceComponent);
	}

	/* Class methods. */

	std::string WebRtcServer::GetLocalIceUsernameFragmentFromReceivedStunPacket(
	  const RTC::ICE::StunPacket* packet)
	{
		MS_TRACE();

		// Here we inspect the USERNAME attribute of a received STUN request and
		// extract its remote usernameFragment (the one given to our IceServer as
		// local usernameFragment) which is the first value in the attribute value
		// before the ":" symbol.

		std::string username{ packet->GetUsername() };
		const size_t colonPos = username.find(':');

		// If no colon is found just return the whole USERNAME attribute anyway.
		if (colonPos == std::string::npos)
		{
			return username;
		}

		return username.substr(0, colonPos);
	}

	/* Instance methods. */

	WebRtcServer::WebRtcServer(
	  SharedInterface* shared,
	  const std::string& id,
	  const flatbuffers::Vector<flatbuffers::Offset<FBS::Transport::ListenInfo>>* listenInfos)
	  : id(id), shared(shared)
	{
		MS_TRACE();

		if (listenInfos->size() == 0)
		{
			MS_THROW_TYPE_ERROR("wrong listenInfos (empty array)");
		}

		if (listenInfos->size() > RTC::Consts::MaxNumberOfTransportListenInfos)
		{
			MS_THROW_TYPE_ERROR(
			  "too many listenInfos [max:%zu]", RTC::Consts::MaxNumberOfTransportListenInfos);
		}

		for (const auto* const listenInfo : *listenInfos)
		{
			auto ip = listenInfo->ip()->str();

			// This may throw.
			Utils::IP::NormalizeIp(ip);

			std::string announcedAddress;

			if (flatbuffers::IsFieldPresent(listenInfo, FBS::Transport::ListenInfo::VT_ANNOUNCEDADDRESS))
			{
				announcedAddress = listenInfo->announcedAddress()->str();
			}

			const bool exposeInternalIp = listenInfo->exposeInternalIp();

			RTC::Transport::SocketFlags flags;

			flags.ipv6Only     = listenInfo->flags()->ipv6Only();
			flags.udpReusePort = listenInfo->flags()->udpReusePort();

			if (listenInfo->protocol() == FBS::Transport::Protocol::UDP)
			{
				// This may throw.
				std::unique_ptr<RTC::UdpSocket> udpSocketUniquePtr;

				if (listenInfo->portRange()->min() != 0 && listenInfo->portRange()->max() != 0)
				{
					RTC::PortManager::PortRangeKey portRangeKey{};

					udpSocketUniquePtr = std::make_unique<RTC::UdpSocket>(
					  this,
					  this->shared,
					  ip,
					  announcedAddress,
					  listenInfo->portRange()->min(),
					  listenInfo->portRange()->max(),
					  flags,
					  portRangeKey);
				}
				else if (listenInfo->port() != 0)
				{
					udpSocketUniquePtr = std::make_unique<RTC::UdpSocket>(
					  this, this->shared, ip, announcedAddress, listenInfo->port(), flags);
				}
				// NOTE: This is temporal to allow deprecated usage of worker port range.
				// In the future this should throw since `port` or `portRange` will be
				// required.
				else
				{
					RTC::PortManager::PortRangeKey portRangeKey{};

					udpSocketUniquePtr = std::make_unique<RTC::UdpSocket>(
					  this,
					  this->shared,
					  ip,
					  announcedAddress,
					  Settings::configuration.rtcMinPort,
					  Settings::configuration.rtcMaxPort,
					  flags,
					  portRangeKey);
				}

				auto* const udpSocket = udpSocketUniquePtr.get();

				this->udpSocketOrTcpServers.emplace_back(
				  std::move(udpSocketUniquePtr), nullptr, exposeInternalIp);

				if (listenInfo->sendBufferSize() != 0)
				{
					udpSocket->SetSendBufferSize(listenInfo->sendBufferSize());
				}

				if (listenInfo->recvBufferSize() != 0)
				{
					udpSocket->SetRecvBufferSize(listenInfo->recvBufferSize());
				}

				MS_DEBUG_TAG(
				  info,
				  "UDP socket buffer sizes [send:%" PRIu32 ", recv:%" PRIu32 "]",
				  udpSocket->GetSendBufferSize(),
				  udpSocket->GetRecvBufferSize());
			}
			else if (listenInfo->protocol() == FBS::Transport::Protocol::TCP)
			{
				// This may throw.
				std::unique_ptr<RTC::TcpServer> tcpServerUniquePtr;

				if (listenInfo->portRange()->min() != 0 && listenInfo->portRange()->max() != 0)
				{
					RTC::PortManager::PortRangeKey portRangeKey{};

					tcpServerUniquePtr = std::make_unique<RTC::TcpServer>(
					  this,
					  this,
					  this->shared,
					  ip,
					  announcedAddress,
					  listenInfo->portRange()->min(),
					  listenInfo->portRange()->max(),
					  flags,
					  TcpConnectionValidationTimeoutMs,
					  portRangeKey);
				}
				else if (listenInfo->port() != 0)
				{
					tcpServerUniquePtr = std::make_unique<RTC::TcpServer>(
					  this,
					  this,
					  this->shared,
					  ip,
					  announcedAddress,
					  listenInfo->port(),
					  flags,
					  TcpConnectionValidationTimeoutMs);
				}
				// NOTE: This is temporal to allow deprecated usage of worker port range.
				// In the future this should throw since `port` or `portRange` will be
				// required.
				else
				{
					RTC::PortManager::PortRangeKey portRangeKey{};

					tcpServerUniquePtr = std::make_unique<RTC::TcpServer>(
					  this,
					  this,
					  this->shared,
					  ip,
					  announcedAddress,
					  Settings::configuration.rtcMinPort,
					  Settings::configuration.rtcMaxPort,
					  flags,
					  TcpConnectionValidationTimeoutMs,
					  portRangeKey);
				}

				auto* const tcpServer = tcpServerUniquePtr.get();

				this->udpSocketOrTcpServers.emplace_back(
				  nullptr, std::move(tcpServerUniquePtr), exposeInternalIp);

				if (listenInfo->sendBufferSize() != 0)
				{
					tcpServer->SetSendBufferSize(listenInfo->sendBufferSize());
				}

				if (listenInfo->recvBufferSize() != 0)
				{
					tcpServer->SetRecvBufferSize(listenInfo->recvBufferSize());
				}

				MS_DEBUG_TAG(
				  info,
				  "TCP server buffer sizes [send:%" PRIu32 ", recv:%" PRIu32 "]",
				  tcpServer->GetSendBufferSize(),
				  tcpServer->GetRecvBufferSize());
			}
		}

		// NOTE: This may throw.
		this->shared->GetChannelMessageRegistrator()->RegisterHandler(
		  this->id,
		  /*channelRequestHandler*/ this,
		  /*channelNotificationHandler*/ nullptr);
	}

	WebRtcServer::~WebRtcServer()
	{
		MS_TRACE();

		this->closing = true;

		this->shared->GetChannelMessageRegistrator()->UnregisterHandler(this->id);

		// NOTE: We need to close WebRtcTransports first since they may need to
		// send DTLS Close Alert so UDP sockets and TCP connections must remain
		// open.
		for (auto* const webRtcTransport : this->webRtcTransports)
		{
			webRtcTransport->ListenServerClosed();
		}
	}

	flatbuffers::Offset<FBS::WebRtcServer::DumpResponse> WebRtcServer::FillBuffer(
	  flatbuffers::FlatBufferBuilder& builder) const
	{
		MS_TRACE();

		// Add udpSockets and tcpServers.
		std::vector<flatbuffers::Offset<FBS::WebRtcServer::IpPort>> udpSockets;
		std::vector<flatbuffers::Offset<FBS::WebRtcServer::IpPort>> tcpServers;

		for (const auto& item : this->udpSocketOrTcpServers)
		{
			if (item.udpSocket)
			{
				udpSockets.emplace_back(
				  FBS::WebRtcServer::CreateIpPortDirect(
				    builder, item.udpSocket->GetLocalIp().c_str(), item.udpSocket->GetLocalPort()));
			}
			else if (item.tcpServer)
			{
				tcpServers.emplace_back(
				  FBS::WebRtcServer::CreateIpPortDirect(
				    builder, item.tcpServer->GetLocalIp().c_str(), item.tcpServer->GetLocalPort()));
			}
		}

		// Add webRtcTransportIds.
		std::vector<flatbuffers::Offset<flatbuffers::String>> webRtcTransportIds;

		for (const auto* const webRtcTransport : this->webRtcTransports)
		{
			webRtcTransportIds.emplace_back(builder.CreateString(webRtcTransport->id));
		}

		// Add localIceUsernameFragments.
		std::vector<flatbuffers::Offset<FBS::WebRtcServer::IceUserNameFragment>> localIceUsernameFragments;

		for (const auto& [localIceUsernameFragment, webRtcTransport] :
		     this->mapLocalIceUsernameFragmentWebRtcTransport)
		{
			localIceUsernameFragments.emplace_back(
			  FBS::WebRtcServer::CreateIceUserNameFragmentDirect(
			    builder, localIceUsernameFragment.c_str(), webRtcTransport->id.c_str()));
		}

		return FBS::WebRtcServer::CreateDumpResponseDirect(
		  builder,
		  this->id.c_str(),
		  std::addressof(udpSockets),
		  std::addressof(tcpServers),
		  std::addressof(webRtcTransportIds),
		  std::addressof(localIceUsernameFragments));
	}

	std::vector<RTC::ICE::IceCandidate> WebRtcServer::GetIceCandidates(
	  bool enableUdp, bool enableTcp, bool preferUdp, bool preferTcp) const
	{
		MS_TRACE();

		std::vector<RTC::ICE::IceCandidate> iceCandidates;
		uint16_t iceLocalPreferenceDecrement{ 0 };

		// Optimistic preallocation which takes into account worst case (each
		// listening item has `exposeInternalIp` set to true).
		iceCandidates.reserve(this->udpSocketOrTcpServers.size() * 2);

		for (const auto& item : this->udpSocketOrTcpServers)
		{
			if (item.udpSocket && enableUdp)
			{
				uint16_t iceLocalPreference = IceCandidateDefaultLocalPriority - iceLocalPreferenceDecrement;

				if (preferUdp)
				{
					iceLocalPreference += 1000;
				}

				const uint32_t icePriority   = generateIceCandidatePriority(iceLocalPreference);
				const auto& announcedAddress = item.udpSocket->GetAnnouncedAddress();

				if (announcedAddress.empty())
				{
					iceCandidates.emplace_back(item.udpSocket.get(), icePriority);
				}
				else
				{
					iceCandidates.emplace_back(item.udpSocket.get(), icePriority, announcedAddress);

					if (item.exposeInternalIp)
					{
						iceCandidates.emplace_back(item.udpSocket.get(), icePriority - 1000);
					}
				}
			}
			else if (item.tcpServer && enableTcp)
			{
				uint16_t iceLocalPreference = IceCandidateDefaultLocalPriority - iceLocalPreferenceDecrement;

				if (preferTcp)
				{
					iceLocalPreference += 1000;
				}

				const uint32_t icePriority   = generateIceCandidatePriority(iceLocalPreference);
				const auto& announcedAddress = item.tcpServer->GetAnnouncedAddress();

				if (announcedAddress.empty())
				{
					iceCandidates.emplace_back(item.tcpServer.get(), icePriority);
				}
				else
				{
					iceCandidates.emplace_back(item.tcpServer.get(), icePriority, announcedAddress);

					if (item.exposeInternalIp)
					{
						iceCandidates.emplace_back(item.tcpServer.get(), icePriority - 1000);
					}
				}
			}

			// Decrement initial ICE local preference for next IP.
			iceLocalPreferenceDecrement += 100;
		}

		return iceCandidates;
	}

	void WebRtcServer::HandleRequest(Channel::ChannelRequest* request)
	{
		MS_TRACE();

		// NOTE: We want a switch here, as in every other request handler.
		// NOLINTNEXTLINE(readability-trivial-switch)
		switch (request->method)
		{
			case Channel::ChannelRequest::Method::WEBRTCSERVER_DUMP:
			{
				const auto dumpOffset = FillBuffer(request->GetBufferBuilder());

				request->Accept(FBS::Response::Body::WebRtcServer_DumpResponse, dumpOffset);

				break;
			}

			default:
			{
				MS_THROW_ERROR("unknown method '%s'", request->methodCStr);
			}
		}
	}

	void WebRtcServer::OnPacketReceived(
	  RTC::TransportTuple* tuple, const uint8_t* data, size_t len, size_t bufferLen, int64_t receivedAtUs)
	{
		MS_TRACE();

		if (RTC::ICE::StunPacket::IsStun(data, len))
		{
			OnStunDataReceived(tuple, data, len, receivedAtUs);
		}
		else
		{
			OnNonStunDataReceived(tuple, data, len, bufferLen, receivedAtUs);
		}
	}

	void WebRtcServer::OnStunDataReceived(
	  RTC::TransportTuple* tuple, const uint8_t* data, size_t len, int64_t receivedAtUs)
	{
		MS_TRACE();

		const std::unique_ptr<const RTC::ICE::StunPacket> packet{ RTC::ICE::StunPacket::Parse(data, len) };

		if (!packet)
		{
			MS_WARN_TAG(ice, "ignoring wrong STUN packet received");

			return;
		}

		// First try doing lookup in the tuples table.
		const auto it1 = this->mapTupleWebRtcTransport.find(tuple->GetTupleKey());

		if (it1 != this->mapTupleWebRtcTransport.end())
		{
			auto* const webRtcTransport = it1->second;

			webRtcTransport->ProcessStunPacketFromWebRtcServer(tuple, packet.get(), receivedAtUs);

			return;
		}

		// Otherwise try to match the local ICE username fragment.
		const auto key = WebRtcServer::GetLocalIceUsernameFragmentFromReceivedStunPacket(packet.get());
		const auto it2 = this->mapLocalIceUsernameFragmentWebRtcTransport.find(key);

		if (it2 == this->mapLocalIceUsernameFragmentWebRtcTransport.end())
		{
			MS_WARN_TAG(ice, "ignoring received STUN packet with unknown remote ICE usernameFragment");

			return;
		}

		auto* const webRtcTransport = it2->second;

		webRtcTransport->ProcessStunPacketFromWebRtcServer(tuple, packet.get(), receivedAtUs);
	}

	void WebRtcServer::OnNonStunDataReceived(
	  RTC::TransportTuple* tuple, const uint8_t* data, size_t len, size_t bufferLen, int64_t receivedAtUs)
	{
		MS_TRACE();

		const auto it = this->mapTupleWebRtcTransport.find(tuple->GetTupleKey());

		if (it == this->mapTupleWebRtcTransport.end())
		{
			MS_WARN_TAG(ice, "ignoring received non STUN data from unknown tuple");

			return;
		}

		auto* const webRtcTransport = it->second;

		webRtcTransport->ProcessNonStunPacketFromWebRtcServer(tuple, data, len, bufferLen, receivedAtUs);
	}

	void WebRtcServer::OnWebRtcTransportCreated(RTC::WebRtcTransport* webRtcTransport)
	{
		MS_TRACE();

		MS_ASSERT(!this->webRtcTransports.contains(webRtcTransport), "WebRtcTransport already handled");

		this->webRtcTransports.insert(webRtcTransport);
	}

	void WebRtcServer::OnWebRtcTransportClosed(RTC::WebRtcTransport* webRtcTransport)
	{
		MS_TRACE();

		const auto it = this->webRtcTransports.find(webRtcTransport);

		MS_ASSERT(it != this->webRtcTransports.end(), "WebRtcTransport not handled");

		// NOTE: If WebRtcServer is closing then do not remove the transport from
		// the set since it would modify the set while the WebRtcServer destructor
		// is iterating it.
		// See: https://github.com/versatica/mediasoup/pull/1369#issuecomment-2044672247
		if (!this->closing)
		{
			this->webRtcTransports.erase(it);
		}
	}

	void WebRtcServer::OnWebRtcTransportLocalIceUsernameFragmentAdded(
	  RTC::WebRtcTransport* webRtcTransport, const std::string& usernameFragment)
	{
		MS_TRACE();

		MS_ASSERT(
		  !this->mapLocalIceUsernameFragmentWebRtcTransport.contains(usernameFragment),
		  "local ICE username fragment already exists in the table");

		this->mapLocalIceUsernameFragmentWebRtcTransport[usernameFragment] = webRtcTransport;
	}

	void WebRtcServer::OnWebRtcTransportLocalIceUsernameFragmentRemoved(
	  RTC::WebRtcTransport* /*webRtcTransport*/, const std::string& usernameFragment)
	{
		MS_TRACE();

		const auto it = this->mapLocalIceUsernameFragmentWebRtcTransport.find(usernameFragment);

		MS_ASSERT(
		  it != this->mapLocalIceUsernameFragmentWebRtcTransport.end(),
		  "local ICE username fragment not found in the table");

		this->mapLocalIceUsernameFragmentWebRtcTransport.erase(it);
	}

	void WebRtcServer::OnWebRtcTransportTransportTupleAdded(
	  RTC::WebRtcTransport* webRtcTransport, const RTC::TransportTuple* tuple)
	{
		MS_TRACE();

		const auto& tupleKey = tuple->GetTupleKey();

		if (this->mapTupleWebRtcTransport.contains(tupleKey))
		{
			MS_WARN_TAG(ice, "tuple key already exists in the table");

			return;
		}

		this->mapTupleWebRtcTransport[tupleKey] = webRtcTransport;
	}

	void WebRtcServer::OnWebRtcTransportTransportTupleRemoved(
	  RTC::WebRtcTransport* /*webRtcTransport*/, const RTC::TransportTuple* tuple)
	{
		MS_TRACE();

		const auto it = this->mapTupleWebRtcTransport.find(tuple->GetTupleKey());

		if (it == this->mapTupleWebRtcTransport.end())
		{
			MS_DEBUG_TAG(ice, "tuple key not found in the table");

			return;
		}

		this->mapTupleWebRtcTransport.erase(it);
	}

	void WebRtcServer::OnUdpSocketPacketReceived(
	  RTC::UdpSocket* socket,
	  const uint8_t* data,
	  size_t len,
	  size_t bufferLen,
	  const sockaddr* remoteAddr,
	  int64_t receivedAtUs)
	{
		MS_TRACE();

		RTC::TransportTuple tuple(socket, remoteAddr);

		OnPacketReceived(std::addressof(tuple), data, len, bufferLen, receivedAtUs);
	}

	void WebRtcServer::OnRtcTcpConnectionClosed(RTC::TcpServer* /*tcpServer*/, RTC::TcpConnection* connection)
	{
		MS_TRACE();

		RTC::TransportTuple tuple(connection);

		// NOTE: We cannot assert whether this tuple is still in our
		// `mapTupleWebRtcTransport` because this event may be called after the tuple
		// was removed from it.

		const auto it = this->mapTupleWebRtcTransport.find(tuple.GetTupleKey());

		if (it == this->mapTupleWebRtcTransport.end())
		{
			return;
		}

		auto* const webRtcTransport = it->second;

		webRtcTransport->RemoveTuple(std::addressof(tuple));
	}

	void WebRtcServer::OnTcpConnectionPacketReceived(
	  RTC::TcpConnection* connection, const uint8_t* data, size_t len, size_t bufferLen, int64_t receivedAtUs)
	{
		MS_TRACE();

		RTC::TransportTuple tuple(connection);

		OnPacketReceived(std::addressof(tuple), data, len, bufferLen, receivedAtUs);
	}
} // namespace RTC
