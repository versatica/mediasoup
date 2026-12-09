#define MS_CLASS "RTC::WebRtcTransport"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/WebRtcTransport.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "RTC/Consts.hpp"
#include "RTC/PortManager.hpp"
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

	/* Instance methods. */

	WebRtcTransport::WebRtcTransport(
	  SharedInterface* shared,
	  const std::string& id,
	  RTC::Transport::Listener* listener,
	  const FBS::WebRtcTransport::WebRtcTransportOptions* options)
	  // SCTP over WebRtcTransport runs within a DTLS session, so State Cookie
	  // authentication is not needed.
	  : RTC::Transport::Transport(
	      shared, id, listener, options->base(), /*requireSctpStateCookieAuthentication*/ false)
	{
		MS_TRACE();

		const auto* const listenIndividual = options->listen_as<FBS::WebRtcTransport::ListenIndividual>();
		const auto* const listenInfos = listenIndividual->listenInfos();

		uint16_t iceLocalPreferenceDecrement{ 0 };

		if (listenInfos->size() > RTC::Consts::MaxNumberOfTransportListenInfos)
		{
			MS_THROW_TYPE_ERROR(
			  "too many listenInfos [max:%zu]", RTC::Consts::MaxNumberOfTransportListenInfos);
		}

		// Multiply by 2 to preallocate space in case `exposeInternalIp` is set.
		this->iceCandidates.reserve(listenInfos->size() * 2);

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

			const uint16_t iceLocalPreference =
			  IceCandidateDefaultLocalPriority - iceLocalPreferenceDecrement;
			const uint32_t icePriority = generateIceCandidatePriority(iceLocalPreference);

			if (listenInfo->protocol() == FBS::Transport::Protocol::UDP)
			{
				std::unique_ptr<RTC::UdpSocket> udpSocketUniquePtr;

				if (listenInfo->portRange()->min() != 0 && listenInfo->portRange()->max() != 0)
				{
					RTC::PortManager::PortRangeKey portRangeKey;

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
					RTC::PortManager::PortRangeKey portRangeKey;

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

				this->udpSockets.push_back(std::move(udpSocketUniquePtr));

				if (announcedAddress.empty())
				{
					this->iceCandidates.emplace_back(udpSocket, icePriority);
				}
				else
				{
					this->iceCandidates.emplace_back(udpSocket, icePriority, announcedAddress);

					if (exposeInternalIp)
					{
						this->iceCandidates.emplace_back(udpSocket, icePriority - 1000);
					}
				}

				if (listenInfo->sendBufferSize() != 0)
				{
					// NOTE: This may throw.
					udpSocket->SetSendBufferSize(listenInfo->sendBufferSize());
				}

				if (listenInfo->recvBufferSize() != 0)
				{
					// NOTE: This may throw.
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

				this->tcpServers.push_back(std::move(tcpServerUniquePtr));

				if (announcedAddress.empty())
				{
					this->iceCandidates.emplace_back(tcpServer, icePriority);
				}
				else
				{
					this->iceCandidates.emplace_back(tcpServer, icePriority, announcedAddress);

					if (exposeInternalIp)
					{
						this->iceCandidates.emplace_back(tcpServer, icePriority - 1000);
					}
				}

				if (listenInfo->sendBufferSize() != 0)
				{
					// NOTE: This may throw.
					tcpServer->SetSendBufferSize(listenInfo->sendBufferSize());
				}

				if (listenInfo->recvBufferSize() != 0)
				{
					// NOTE: This may throw.
					tcpServer->SetRecvBufferSize(listenInfo->recvBufferSize());
				}

				MS_DEBUG_TAG(
				  info,
				  "TCP sockets buffer sizes [send:%" PRIu32 ", recv:%" PRIu32 "]",
				  tcpServer->GetSendBufferSize(),
				  tcpServer->GetRecvBufferSize());
			}

			// Decrement initial ICE local preference for next IP.
			iceLocalPreferenceDecrement += 100;
		}

		const auto iceConsentTimeoutSec = options->iceConsentTimeout();

		// Create a ICE server.
		this->iceServer = std::make_unique<RTC::ICE::IceServer>(
		  this,
		  this->shared,
		  Utils::Crypto::GetRandomString(32),
		  Utils::Crypto::GetRandomString(32),
		  iceConsentTimeoutSec);

		// Create a DTLS transport.
		this->dtlsTransport = std::make_unique<RTC::DtlsTransport>(this, this->shared);

		// NOTE: This may throw.
		this->shared->GetChannelMessageRegistrator()->RegisterHandler(
		  this->id,
		  /*channelRequestHandler*/ this,
		  /*channelNotificationHandler*/ this);
	}

	WebRtcTransport::WebRtcTransport(
	  SharedInterface* shared,
	  const std::string& id,
	  RTC::Transport::Listener* listener,
	  WebRtcTransportListener* webRtcTransportListener,
	  const std::vector<RTC::ICE::IceCandidate>& iceCandidates,
	  const FBS::WebRtcTransport::WebRtcTransportOptions* options)
	  // SCTP over WebRtcTransport runs within a DTLS session, so State Cookie
	  // authentication is not needed.
	  : RTC::Transport::Transport(
	      shared, id, listener, options->base(), /*requireSctpStateCookieAuthentication*/ false),
	    webRtcTransportListener(webRtcTransportListener),
	    iceCandidates(iceCandidates)
	{
		MS_TRACE();

		if (iceCandidates.empty())
		{
			MS_THROW_TYPE_ERROR("empty iceCandidates");
		}

		const auto iceConsentTimeoutSec = options->iceConsentTimeout();

		// Create a ICE server.
		this->iceServer = std::make_unique<RTC::ICE::IceServer>(
		  this,
		  this->shared,
		  Utils::Crypto::GetRandomString(32),
		  Utils::Crypto::GetRandomString(32),
		  iceConsentTimeoutSec);

		// Create a DTLS transport.
		this->dtlsTransport = std::make_unique<RTC::DtlsTransport>(this, this->shared);

		// NOTE: This may throw.
		this->shared->GetChannelMessageRegistrator()->RegisterHandler(
		  this->id,
		  /*channelRequestHandler*/ this,
		  /*channelNotificationHandler*/ this);

		// Notify the webRtcTransportListener.
		this->webRtcTransportListener->OnWebRtcTransportCreated(this);
	}

	WebRtcTransport::~WebRtcTransport()
	{
		MS_TRACE();

		// We need to tell the Transport parent class that we are about to destroy
		// the class instance. This is because child's destructor runs before
		// parent's destructor. See comment in `Transport::OnAssociationSendData()`.
		SetDestroying();

		this->shared->GetChannelMessageRegistrator()->UnregisterHandler(this->id);

		// Must delete the DTLS transport first since it will generate a DTLS alert
		// to be sent.
		this->dtlsTransport.reset();

		// Must delete the ICE server here, since it would otherwise be destroyed
		// after the UDP sockets and TCP servers, and its destructor notifies the
		// removal of every tuple, which closes the TCP connections owned by those
		// TCP servers.
		this->iceServer.reset();

		// Notify the webRtcTransportListener.
		if (this->webRtcTransportListener)
		{
			this->webRtcTransportListener->OnWebRtcTransportClosed(this);
		}
	}

	flatbuffers::Offset<FBS::WebRtcTransport::DumpResponse> WebRtcTransport::FillBuffer(
	  flatbuffers::FlatBufferBuilder& builder) const
	{
		MS_TRACE();

		// Add iceParameters.
		const auto iceParameters = FBS::WebRtcTransport::CreateIceParametersDirect(
		  builder,
		  this->iceServer->GetUsernameFragment().c_str(),
		  this->iceServer->GetPassword().c_str(),
		  true);

		std::vector<flatbuffers::Offset<FBS::WebRtcTransport::IceCandidate>> iceCandidates;

		iceCandidates.reserve(this->iceCandidates.size());

		for (const auto& iceCandidate : this->iceCandidates)
		{
			iceCandidates.emplace_back(iceCandidate.FillBuffer(builder));
		}

		// Add iceState.
		const auto iceState = RTC::ICE::IceServer::IceStateToFbs(this->iceServer->GetState());

		// Add iceSelectedTuple.
		flatbuffers::Offset<FBS::Transport::Tuple> iceSelectedTuple;

		if (this->iceServer->GetSelectedTuple())
		{
			iceSelectedTuple = this->iceServer->GetSelectedTuple()->FillBuffer(builder);
		}

		// Add dtlsParameters.fingerprints.
		std::vector<flatbuffers::Offset<FBS::WebRtcTransport::Fingerprint>> fingerprints;

		for (const auto& fingerprint : RTC::DtlsTransport::GetLocalFingerprints())
		{
			const auto algorithm = DtlsTransport::AlgorithmToFbs(fingerprint.algorithm);
			const auto& value    = fingerprint.value;

			fingerprints.emplace_back(
			  FBS::WebRtcTransport::CreateFingerprintDirect(builder, algorithm, value.c_str()));
		}

		// Add dtlsParameters.role.
		const auto dtlsRole  = DtlsTransport::RoleToFbs(this->dtlsRole);
		const auto dtlsState = DtlsTransport::StateToFbs(this->dtlsTransport->GetState());

		// Add base transport dump.
		const auto base = Transport::FillBufferBase(builder);

		// Add dtlsParameters.
		const auto dtlsParameters = FBS::WebRtcTransport::CreateDtlsParametersDirect(
		  builder, std::addressof(fingerprints), dtlsRole);

		return FBS::WebRtcTransport::CreateDumpResponseDirect(
		  builder,
		  base,
		  FBS::WebRtcTransport::IceRole::CONTROLLED,
		  iceParameters,
		  std::addressof(iceCandidates),
		  iceState,
		  iceSelectedTuple,
		  dtlsParameters,
		  dtlsState);
	}

	flatbuffers::Offset<FBS::WebRtcTransport::GetStatsResponse> WebRtcTransport::FillBufferStats(
	  flatbuffers::FlatBufferBuilder& builder)
	{
		MS_TRACE();

		// Add iceState.
		const auto iceState = RTC::ICE::IceServer::IceStateToFbs(this->iceServer->GetState());

		// Add iceSelectedTuple.
		flatbuffers::Offset<FBS::Transport::Tuple> iceSelectedTuple;

		if (this->iceServer->GetSelectedTuple())
		{
			iceSelectedTuple = this->iceServer->GetSelectedTuple()->FillBuffer(builder);
		}

		const auto dtlsState = DtlsTransport::StateToFbs(this->dtlsTransport->GetState());

		// Base Transport stats.
		const auto base = Transport::FillBufferStatsBase(builder);

		return FBS::WebRtcTransport::CreateGetStatsResponse(
		  builder,
		  base,
		  // iceRole (we are always "controlled").
		  FBS::WebRtcTransport::IceRole::CONTROLLED,
		  iceState,
		  iceSelectedTuple,
		  dtlsState);
	}

	void WebRtcTransport::HandleRequest(Channel::ChannelRequest* request)
	{
		MS_TRACE();

		switch (request->method)
		{
			case Channel::ChannelRequest::Method::TRANSPORT_GET_STATS:
			{
				const auto responseOffset = FillBufferStats(request->GetBufferBuilder());

				request->Accept(FBS::Response::Body::WebRtcTransport_GetStatsResponse, responseOffset);

				break;
			}

			case Channel::ChannelRequest::Method::TRANSPORT_DUMP:
			{
				const auto dumpOffset = FillBuffer(request->GetBufferBuilder());

				request->Accept(FBS::Response::Body::WebRtcTransport_DumpResponse, dumpOffset);

				break;
			}

			case Channel::ChannelRequest::Method::WEBRTCTRANSPORT_CONNECT:
			{
				// Ensure this method is not called twice.
				if (this->connectCalled)
				{
					MS_THROW_ERROR("connect() already called");
				}

				const auto* const body = request->data->body_as<FBS::WebRtcTransport::ConnectRequest>();
				const auto* const dtlsParameters = body->dtlsParameters();

				if (dtlsParameters->fingerprints()->size() == 0)
				{
					MS_THROW_TYPE_ERROR("empty dtlsParameters.fingerprints array");
				}

				// NOTE: Just take the first fingerprint.
				const auto* const fingerprint = dtlsParameters->fingerprints()->Get(0);
				const RTC::DtlsTransport::Fingerprint dtlsRemoteFingerprint{
					.algorithm = DtlsTransport::AlgorithmFromFbs(fingerprint->algorithm()),
					.value     = fingerprint->value()->str()
				};

				const RTC::DtlsTransport::Role dtlsRemoteRole =
				  RTC::DtlsTransport::RoleFromFbs(dtlsParameters->role());

				// Set local DTLS role.
				switch (dtlsRemoteRole)
				{
					case RTC::DtlsTransport::Role::CLIENT:
					{
						this->dtlsRole = RTC::DtlsTransport::Role::SERVER;

						break;
					}
					// If the peer has role "auto" we become "client" since we are ICE controlled.
					case RTC::DtlsTransport::Role::SERVER:
					case RTC::DtlsTransport::Role::AUTO:
					{
						this->dtlsRole = RTC::DtlsTransport::Role::CLIENT;

						break;
					}
				}

				this->connectCalled = true;

				// Pass the remote fingerprint to the DTLS transport.
				if (this->dtlsTransport->SetRemoteFingerprint(dtlsRemoteFingerprint))
				{
					// If everything is fine, we may run the DTLS transport if ready.
					MayRunDtlsTransport();
				}

				// Tell the caller about the selected local DTLS role.
				const auto dtlsLocalRole = DtlsTransport::RoleToFbs(this->dtlsRole);

				const auto responseOffset =
				  FBS::WebRtcTransport::CreateConnectResponse(request->GetBufferBuilder(), dtlsLocalRole);

				request->Accept(FBS::Response::Body::WebRtcTransport_ConnectResponse, responseOffset);

				break;
			}

			case Channel::ChannelRequest::Method::TRANSPORT_RESTART_ICE:
			{
				const std::string usernameFragment = Utils::Crypto::GetRandomString(32);
				const std::string password         = Utils::Crypto::GetRandomString(32);

				this->iceServer->RestartIce(usernameFragment, password);

				MS_DEBUG_DEV(
				  "WebRtcTransport ICE usernameFragment and password changed [id:%s]", this->id.c_str());

				// Reply with the updated ICE local parameters.
				const auto responseOffset = FBS::Transport::CreateRestartIceResponseDirect(
				  request->GetBufferBuilder(),
				  this->iceServer->GetUsernameFragment().c_str(),
				  this->iceServer->GetPassword().c_str(),
				  /*iceLite*/ true);

				request->Accept(FBS::Response::Body::Transport_RestartIceResponse, responseOffset);

				break;
			}

			default:
			{
				// Pass it to the parent class.
				RTC::Transport::HandleRequest(request);
			}
		}
	}

	void WebRtcTransport::HandleNotification(Channel::ChannelNotification* notification)
	{
		MS_TRACE();

		// Pass it to the parent class.
		RTC::Transport::HandleNotification(notification);
	}

	void WebRtcTransport::ProcessStunPacketFromWebRtcServer(
	  RTC::TransportTuple* tuple, const RTC::ICE::StunPacket* packet, int64_t /*receivedAtUs*/)
	{
		MS_TRACE();

		// Pass it to the IceServer.
		this->iceServer->ProcessStunPacket(packet, tuple);
	}

	void WebRtcTransport::ProcessNonStunPacketFromWebRtcServer(
	  RTC::TransportTuple* tuple, const uint8_t* data, size_t len, size_t bufferLen, int64_t receivedAtUs)
	{
		MS_TRACE();

		// Increase receive transmission.
		RTC::Transport::DataReceived(len);

		// Check if it's RTCP.
		if (RTC::RTCP::Packet::IsRtcp(data, len))
		{
			OnRtcpDataReceived(tuple, data, len, receivedAtUs);
		}
		// Check if it's RTP.
		else if (RTC::RTP::Packet::IsRtp(data, len))
		{
			OnRtpDataReceived(tuple, data, len, bufferLen, receivedAtUs);
		}
		// Check if it's DTLS.
		else if (RTC::DtlsTransport::IsDtls(data, len))
		{
			OnDtlsDataReceived(tuple, data, len, receivedAtUs);
		}
		else
		{
			MS_WARN_DEV("ignoring received packet of unknown type");
		}
	}

	void WebRtcTransport::RemoveTuple(RTC::TransportTuple* tuple)
	{
		MS_TRACE();

		this->iceServer->RemoveTuple(tuple);
	}

	bool WebRtcTransport::IsConnected() const
	{
		MS_TRACE();

		return (
		  (this->iceServer->GetState() == RTC::ICE::IceServer::IceState::CONNECTED ||
			 this->iceServer->GetState() == RTC::ICE::IceServer::IceState::COMPLETED) &&
		  this->dtlsTransport->GetState() == RTC::DtlsTransport::DtlsState::CONNECTED);
	}

	size_t WebRtcTransport::GetPacketOverhead() const
	{
		MS_TRACE();

		const auto* const tuple = this->iceServer->GetSelectedTuple();

		if (!tuple)
		{
			return 0;
		}

		size_t overhead = tuple->GetPacketOverhead();

		if (this->srtpSendSession)
		{
			overhead += this->srtpSendSession->GetRtpProtectTrailerLength();
		}

		return overhead;
	}

	void WebRtcTransport::MayRunDtlsTransport()
	{
		MS_TRACE();

		// Don't start DTLS handshake if ICE is not connected/completed.
		if (!this->iceServer->GetSelectedTuple())
		{
			return;
		}

		// Do nothing if we have the same local DTLS role as the DTLS transport.
		// NOTE: local role in DTLS transport can be NONE, but not ours.
		if (this->dtlsTransport->GetLocalRole() == this->dtlsRole)
		{
			return;
		}

		// Check our local DTLS role.
		switch (this->dtlsRole)
		{
			// If still 'auto' then transition to 'server' if ICE is 'connected' or
			// 'completed'.
			case RTC::DtlsTransport::Role::AUTO:
			{
				if (
				  this->iceServer->GetState() == RTC::ICE::IceServer::IceState::CONNECTED ||
				  this->iceServer->GetState() == RTC::ICE::IceServer::IceState::COMPLETED)
				{
					MS_DEBUG_TAG(
					  dtls, "transition from DTLS local role 'auto' to 'server' and running DTLS transport");

					this->dtlsRole = RTC::DtlsTransport::Role::SERVER;
					this->dtlsTransport->Run(RTC::DtlsTransport::Role::SERVER);
				}

				break;
			}

			// 'client' is only set if a 'connect' request was previously called with
			// remote DTLS role 'server'.
			//
			// If 'client' then wait for ICE to be 'completed' (got USE-CANDIDATE).
			//
			// NOTE: This is the theory, however let's be more flexible as told here:
			//   https://bugs.chromium.org/p/webrtc/issues/detail?id=3661
			case RTC::DtlsTransport::Role::CLIENT:
			{
				if (
				  this->iceServer->GetState() == RTC::ICE::IceServer::IceState::CONNECTED ||
				  this->iceServer->GetState() == RTC::ICE::IceServer::IceState::COMPLETED)
				{
					MS_DEBUG_TAG(dtls, "running DTLS transport in local role 'client'");

					this->dtlsTransport->Run(RTC::DtlsTransport::Role::CLIENT);
				}

				break;
			}

			// If 'server' then run the DTLS transport if ICE is 'connected' (not yet
			// USE-CANDIDATE) or 'completed'.
			case RTC::DtlsTransport::Role::SERVER:
			{
				if (
				  this->iceServer->GetState() == RTC::ICE::IceServer::IceState::CONNECTED ||
				  this->iceServer->GetState() == RTC::ICE::IceServer::IceState::COMPLETED)
				{
					MS_DEBUG_TAG(dtls, "running DTLS transport in local role 'server'");

					this->dtlsTransport->Run(RTC::DtlsTransport::Role::SERVER);
				}

				break;
			}
		}
	}

	void WebRtcTransport::SendRtpPacket(
	  RTC::Consumer* /*consumer*/, RTC::RTP::Packet* packet, onSendCallback cb)
	{
		MS_TRACE();

		if (!IsConnected())
		{
			if (cb)
			{
				cb(false);
			}

			return;
		}

		// Ensure there is sending SRTP session.
		if (!this->srtpSendSession)
		{
			MS_WARN_DEV("ignoring RTP packet due to non sending SRTP session");

			if (cb)
			{
				cb(false);
			}

			return;
		}

		const uint8_t* data = packet->GetBuffer();
		size_t len          = packet->GetLength();

		if (!this->srtpSendSession->EncryptRtp(std::addressof(data), std::addressof(len)))
		{
			if (cb)
			{
				cb(false);
			}

			return;
		}

		this->iceServer->GetSelectedTuple()->Send(data, len, std::move(cb));

		// Increase send transmission.
		RTC::Transport::DataSent(len);
	}

	void WebRtcTransport::SendRtcpPacket(const RTC::RTCP::Packet* packet)
	{
		MS_TRACE();

		if (!IsConnected())
		{
			return;
		}

		const uint8_t* data = packet->GetBuffer();
		size_t len          = packet->GetLength();

		// Ensure there is sending SRTP session.
		if (!this->srtpSendSession)
		{
			MS_WARN_DEV("ignoring RTCP packet due to non sending SRTP session");

			return;
		}

		if (!this->srtpSendSession->EncryptRtcp(std::addressof(data), std::addressof(len)))
		{
			return;
		}

		this->iceServer->GetSelectedTuple()->Send(data, len);

		// Increase send transmission.
		RTC::Transport::DataSent(len);
	}

	void WebRtcTransport::SendRtcpCompoundPacket(const RTC::RTCP::CompoundPacket* compoundPacket)
	{
		MS_TRACE();

		if (!IsConnected())
		{
			return;
		}

		const uint8_t* data = compoundPacket->GetBuffer();
		size_t len          = compoundPacket->GetLength();

		// Ensure there is sending SRTP session.
		if (!this->srtpSendSession)
		{
			MS_WARN_TAG(rtcp, "ignoring RTCP compound packet due to non sending SRTP session");

			return;
		}

		if (!this->srtpSendSession->EncryptRtcp(std::addressof(data), std::addressof(len)))
		{
			return;
		}

		this->iceServer->GetSelectedTuple()->Send(data, len);

		// Increase send transmission.
		RTC::Transport::DataSent(len);
	}

	void WebRtcTransport::SendMessage(
	  RTC::DataConsumer* dataConsumer, RTC::SCTP::Message message, onMessageQueuedCallback cb)
	{
		MS_TRACE();

		SendSctpMessage(dataConsumer, std::move(message), std::move(cb));
	}

	bool WebRtcTransport::SendData(const uint8_t* data, size_t len)
	{
		MS_TRACE();

		if (!IsConnected())
		{
			MS_WARN_TAG(sctp, "not connected, cannot send SCTP data");

			return false;
		}

		return this->dtlsTransport->SendApplicationData(data, len);
	}

	void WebRtcTransport::RecvStreamClosed(uint32_t ssrc)
	{
		MS_TRACE();

		if (this->srtpRecvSession)
		{
			this->srtpRecvSession->RemoveStream(ssrc);
		}
	}

	void WebRtcTransport::SendStreamClosed(uint32_t ssrc)
	{
		MS_TRACE();

		if (this->srtpSendSession)
		{
			this->srtpSendSession->RemoveStream(ssrc);
		}
	}

	void WebRtcTransport::OnPacketReceived(
	  RTC::TransportTuple* tuple, const uint8_t* data, size_t len, size_t bufferLen, int64_t receivedAtUs)
	{
		MS_TRACE();

		// Increase receive transmission.
		RTC::Transport::DataReceived(len);

		// Check if it's STUN.
		if (RTC::ICE::StunPacket::IsStun(data, len))
		{
			OnStunDataReceived(tuple, data, len, receivedAtUs);
		}
		// Check if it's RTCP.
		else if (RTC::RTCP::Packet::IsRtcp(data, len))
		{
			OnRtcpDataReceived(tuple, data, len, receivedAtUs);
		}
		// Check if it's RTP.
		else if (RTC::RTP::Packet::IsRtp(data, len))
		{
			OnRtpDataReceived(tuple, data, len, bufferLen, receivedAtUs);
		}
		// Check if it's DTLS.
		else if (RTC::DtlsTransport::IsDtls(data, len))
		{
			OnDtlsDataReceived(tuple, data, len, receivedAtUs);
		}
		else
		{
			MS_WARN_DEV("ignoring received packet of unknown type");
		}
	}

	void WebRtcTransport::OnStunDataReceived(
	  RTC::TransportTuple* tuple, const uint8_t* data, size_t len, int64_t /*receivedAtUs*/)
	{
		MS_TRACE();

		const std::unique_ptr<const RTC::ICE::StunPacket> packet{ RTC::ICE::StunPacket::Parse(data, len) };

		if (!packet)
		{
			MS_WARN_DEV("ignoring wrong STUN packet received");

			return;
		}

		// Pass it to the IceServer.
		this->iceServer->ProcessStunPacket(packet.get(), tuple);
	}

	void WebRtcTransport::OnDtlsDataReceived(
	  const RTC::TransportTuple* tuple, const uint8_t* data, size_t len, int64_t receivedAtUs)
	{
		MS_TRACE();

		// Ensure it comes from a valid tuple.
		if (!this->iceServer->IsValidTuple(tuple))
		{
			MS_WARN_TAG(dtls, "ignoring DTLS data coming from an invalid tuple");

			return;
		}

		// Check that DTLS status is 'connecting' or 'connected'.
		if (
		  this->dtlsTransport->GetState() == RTC::DtlsTransport::DtlsState::CONNECTING ||
		  this->dtlsTransport->GetState() == RTC::DtlsTransport::DtlsState::CONNECTED)
		{
			MS_DEBUG_DEV("DTLS data received, passing it to the DTLS transport");

			// Trick for clients performing aggressive ICE regardless we are ICE-Lite.
			// Only done if the data carried authenticated DTLS records, since the
			// source address of a valid tuple can be spoofed.
			if (this->dtlsTransport->ProcessDtlsData(data, len, receivedAtUs))
			{
				this->iceServer->MayForceSelectedTuple(tuple);
			}
		}
		else
		{
			MS_WARN_TAG(dtls, "Transport is not 'connecting' or 'connected', ignoring received DTLS data");

			return;
		}
	}

	void WebRtcTransport::OnRtpDataReceived(
	  RTC::TransportTuple* tuple, const uint8_t* data, size_t len, size_t bufferLen, int64_t receivedAtUs)
	{
		MS_TRACE();

		if (len > RTC::Consts::IncomingRtpPacketMaxSize)
		{
			MS_WARN_TAG(
			  rtp,
			  "ignoring RTP packet exceeding maximum size [len:%zu, max len:%zu]",
			  len,
			  RTC::Consts::IncomingRtpPacketMaxSize);

			return;
		}

		// Ensure DTLS is connected.
		if (this->dtlsTransport->GetState() != RTC::DtlsTransport::DtlsState::CONNECTED)
		{
			MS_DEBUG_2TAGS(dtls, rtp, "ignoring RTP packet while DTLS not connected");

			return;
		}

		// Ensure there is receiving SRTP session.
		if (!this->srtpRecvSession)
		{
			MS_DEBUG_TAG(srtp, "ignoring RTP packet due to non receiving SRTP session");

			return;
		}

		// Ensure it comes from a valid tuple.
		if (!this->iceServer->IsValidTuple(tuple))
		{
			MS_WARN_TAG(rtp, "ignoring RTP packet coming from an invalid tuple");

			return;
		}

		// Decrypt the SRTP packet.
		if (!this->srtpRecvSession->DecryptSrtp(const_cast<uint8_t*>(data), std::addressof(len)))
		{
			const std::unique_ptr<const RTC::RTP::Packet> packet{ RTC::RTP::Packet::Parse(
				data, len, bufferLen) };

			if (!packet)
			{
				MS_WARN_TAG(srtp, "DecryptSrtp() failed due to an invalid RTP packet");
			}
			else
			{
				MS_WARN_TAG(
				  srtp,
				  "DecryptSrtp() failed [ssrc:%" PRIu32 ", payloadType:%" PRIu8 ", seq:%" PRIu16 "]",
				  packet->GetSsrc(),
				  packet->GetPayloadType(),
				  packet->GetSequenceNumber());
			}

			return;
		}

		const std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Parse(data, len, bufferLen) };

		if (!packet)
		{
			MS_WARN_TAG(rtp, "received data is not a valid RTP packet");

			return;
		}

		// Trick for clients performing aggressive ICE regardless we are ICE-Lite.
		this->iceServer->MayForceSelectedTuple(tuple);

		// Pass the packet to the parent transport.
		RTC::Transport::ReceiveRtpPacket(packet.get(), receivedAtUs);
	}

	void WebRtcTransport::OnRtcpDataReceived(
	  RTC::TransportTuple* tuple, const uint8_t* data, size_t len, int64_t receivedAtUs)
	{
		MS_TRACE();

		if (len > RTC::Consts::IncomingRtcpPacketMaxSize)
		{
			MS_WARN_TAG(
			  rtcp,
			  "ignoring RTCP packet exceeding maximum size [len:%zu, max len:%zu]",
			  len,
			  RTC::Consts::IncomingRtcpPacketMaxSize);

			return;
		}

		// Ensure DTLS is connected.
		if (this->dtlsTransport->GetState() != RTC::DtlsTransport::DtlsState::CONNECTED)
		{
			MS_DEBUG_2TAGS(dtls, rtcp, "ignoring RTCP packet while DTLS not connected");

			return;
		}

		// Ensure there is receiving SRTP session.
		if (!this->srtpRecvSession)
		{
			MS_DEBUG_TAG(srtp, "ignoring RTCP packet due to non receiving SRTP session");

			return;
		}

		// Ensure it comes from a valid tuple.
		if (!this->iceServer->IsValidTuple(tuple))
		{
			MS_WARN_TAG(rtcp, "ignoring RTCP packet coming from an invalid tuple");

			return;
		}

		// Decrypt the SRTCP packet.
		if (!this->srtpRecvSession->DecryptSrtcp(const_cast<uint8_t*>(data), std::addressof(len)))
		{
			return;
		}

		const std::unique_ptr<RTC::RTCP::CompoundPacket> compoundPacket{ RTC::RTCP::CompoundPacket::Parse(
			data, len) };

		if (!compoundPacket)
		{
			MS_WARN_TAG(rtcp, "received data is not a valid RTCP compound or single packet");

			return;
		}

		// Trick for clients performing aggressive ICE regardless we are ICE-Lite.
		this->iceServer->MayForceSelectedTuple(tuple);

		// Pass the packet to the parent transport.
		RTC::Transport::ReceiveRtcpCompoundPacket(compoundPacket.get(), receivedAtUs);
	}

	void WebRtcTransport::OnUdpSocketPacketReceived(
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

	void WebRtcTransport::OnRtcTcpConnectionClosed(
	  RTC::TcpServer* /*tcpServer*/, RTC::TcpConnection* connection)
	{
		MS_TRACE();

		// In standalone WebRtcTransport (without WebRtcServer), the IceServer
		// destructor closes the TCP connections, which invokes this callback once
		// `iceServer` has already been reset.
		if (!this->iceServer)
		{
			return;
		}

		RTC::TransportTuple tuple(connection);

		this->iceServer->RemoveTuple(std::addressof(tuple));
	}

	void WebRtcTransport::OnTcpConnectionPacketReceived(
	  RTC::TcpConnection* connection, const uint8_t* data, size_t len, size_t bufferLen, int64_t receivedAtUs)
	{
		MS_TRACE();

		RTC::TransportTuple tuple(connection);

		OnPacketReceived(std::addressof(tuple), data, len, bufferLen, receivedAtUs);
	}

	void WebRtcTransport::OnIceServerSendStunPacket(
	  RTC::ICE::IceServer* /*iceServer*/,
	  const RTC::ICE::StunPacket* packet,
	  const RTC::TransportTuple* tuple)
	{
		MS_TRACE();

		// Send the STUN response over the same transport tuple.
		tuple->Send(packet->GetBuffer(), packet->GetLength());

		// Increase send transmission.
		RTC::Transport::DataSent(packet->GetLength());
	}

	void WebRtcTransport::OnIceServerLocalUsernameFragmentAdded(
	  RTC::ICE::IceServer* /*iceServer*/, const std::string& usernameFragment)
	{
		MS_TRACE();

		if (this->webRtcTransportListener)
		{
			this->webRtcTransportListener->OnWebRtcTransportLocalIceUsernameFragmentAdded(
			  this, usernameFragment);
		}
	}

	void WebRtcTransport::OnIceServerLocalUsernameFragmentRemoved(
	  RTC::ICE::IceServer* /*iceServer*/, const std::string& usernameFragment)
	{
		MS_TRACE();

		if (this->webRtcTransportListener)
		{
			this->webRtcTransportListener->OnWebRtcTransportLocalIceUsernameFragmentRemoved(
			  this, usernameFragment);
		}
	}

	void WebRtcTransport::OnIceServerTupleAdded(
	  RTC::ICE::IceServer* /*iceServer*/, RTC::TransportTuple* tuple)
	{
		MS_TRACE();

		// If this is a TCP tuple, validate its underlying TCP connection so it is
		// not closed.
		if (tuple->GetProtocol() == RTC::TransportTuple::Protocol::TCP)
		{
			tuple->ValidateTcpConnection();
		}

		if (this->webRtcTransportListener)
		{
			this->webRtcTransportListener->OnWebRtcTransportTransportTupleAdded(this, tuple);
		}
	}

	void WebRtcTransport::OnIceServerTupleRemoved(
	  RTC::ICE::IceServer* /*iceServer*/, RTC::TransportTuple* tuple)
	{
		MS_TRACE();

		if (this->webRtcTransportListener)
		{
			this->webRtcTransportListener->OnWebRtcTransportTransportTupleRemoved(this, tuple);
		}

		// If this is a TCP tuple, close its underlying TCP connection.
		if (tuple->GetProtocol() == RTC::TransportTuple::Protocol::TCP)
		{
			tuple->CloseTcpConnection();
		}
	}

	void WebRtcTransport::OnIceServerSelectedTuple(
	  RTC::ICE::IceServer* /*iceServer*/, const RTC::TransportTuple* /*tuple*/)
	{
		MS_TRACE();

		// RFC 5245 section 11.2 "Receiving Media":
		//
		// ICE implementations MUST be prepared to receive media on each component
		// on any candidates provided for that component.

		MS_DEBUG_TAG(ice, "ICE selected tuple");

		const auto tuple = this->iceServer->GetSelectedTuple()->FillBuffer(
		  this->shared->GetChannelNotifier()->GetBufferBuilder());

		const auto notification = FBS::WebRtcTransport::CreateIceSelectedTupleChangeNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(), tuple);

		this->shared->GetChannelNotifier()->Emit(
		  this->id,
		  FBS::Notification::Event::WEBRTCTRANSPORT_ICE_SELECTED_TUPLE_CHANGE,
		  FBS::Notification::Body::WebRtcTransport_IceSelectedTupleChangeNotification,
		  notification);

		// The selected tuple may change while connected, without going through
		// ICE disconnected, so the parent class must be told here.
		RTC::Transport::RouteChanged();
	}

	void WebRtcTransport::OnIceServerConnected(RTC::ICE::IceServer* /*iceServer*/)
	{
		MS_TRACE();

		MS_DEBUG_TAG(ice, "ICE connected");

		const auto iceStateChangeOffset = FBS::WebRtcTransport::CreateIceStateChangeNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(),
		  FBS::WebRtcTransport::IceState::CONNECTED);

		this->shared->GetChannelNotifier()->Emit(
		  this->id,
		  FBS::Notification::Event::WEBRTCTRANSPORT_ICE_STATE_CHANGE,
		  FBS::Notification::Body::WebRtcTransport_IceStateChangeNotification,
		  iceStateChangeOffset);

		// If ready, run the DTLS handler.
		MayRunDtlsTransport();

		// If DTLS was already connected, notify the parent class.
		if (this->dtlsTransport->GetState() == RTC::DtlsTransport::DtlsState::CONNECTED)
		{
			RTC::Transport::Connected();
		}
	}

	void WebRtcTransport::OnIceServerCompleted(RTC::ICE::IceServer* /*iceServer*/)
	{
		MS_TRACE();

		MS_DEBUG_TAG(ice, "ICE completed");

		const auto iceStateChangeOffset = FBS::WebRtcTransport::CreateIceStateChangeNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(),
		  FBS::WebRtcTransport::IceState::COMPLETED);

		this->shared->GetChannelNotifier()->Emit(
		  this->id,
		  FBS::Notification::Event::WEBRTCTRANSPORT_ICE_STATE_CHANGE,
		  FBS::Notification::Body::WebRtcTransport_IceStateChangeNotification,
		  iceStateChangeOffset);

		// If ready, run the DTLS handler.
		MayRunDtlsTransport();

		// If DTLS was already connected, notify the parent class.
		if (this->dtlsTransport->GetState() == RTC::DtlsTransport::DtlsState::CONNECTED)
		{
			RTC::Transport::Connected();
		}
	}

	void WebRtcTransport::OnIceServerDisconnected(RTC::ICE::IceServer* /*iceServer*/)
	{
		MS_TRACE();

		MS_DEBUG_TAG(ice, "ICE disconnected");

		const auto iceStateChangeOffset = FBS::WebRtcTransport::CreateIceStateChangeNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(),
		  FBS::WebRtcTransport::IceState::DISCONNECTED);

		this->shared->GetChannelNotifier()->Emit(
		  this->id,
		  FBS::Notification::Event::WEBRTCTRANSPORT_ICE_STATE_CHANGE,
		  FBS::Notification::Body::WebRtcTransport_IceStateChangeNotification,
		  iceStateChangeOffset);

		// If DTLS was already connected, notify the parent class.
		if (this->dtlsTransport->GetState() == RTC::DtlsTransport::DtlsState::CONNECTED)
		{
			RTC::Transport::Disconnected();
		}
	}

	void WebRtcTransport::OnDtlsTransportConnecting(RTC::DtlsTransport* /*dtlsTransport*/)
	{
		MS_TRACE();

		MS_DEBUG_TAG(dtls, "DTLS connecting");

		const auto dtlsStateChangeOffset = FBS::WebRtcTransport::CreateDtlsStateChangeNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(),
		  FBS::WebRtcTransport::DtlsState::CONNECTING);

		this->shared->GetChannelNotifier()->Emit(
		  this->id,
		  FBS::Notification::Event::WEBRTCTRANSPORT_DTLS_STATE_CHANGE,
		  FBS::Notification::Body::WebRtcTransport_DtlsStateChangeNotification,
		  dtlsStateChangeOffset);
	}

	void WebRtcTransport::OnDtlsTransportConnected(
	  RTC::DtlsTransport* dtlsTransport,
	  RTC::SrtpSession::CryptoSuite srtpCryptoSuite,
	  const uint8_t* srtpLocalKey,
	  size_t srtpLocalKeyLen,
	  const uint8_t* srtpRemoteKey,
	  size_t srtpRemoteKeyLen)
	{
		MS_TRACE();

		MS_DEBUG_TAG(dtls, "DTLS connected");

		// Close it if it was already set and update it.
		this->srtpSendSession.reset();
		this->srtpRecvSession.reset();

		try
		{
			this->srtpSendSession = std::make_unique<RTC::SrtpSession>(
			  RTC::SrtpSession::Type::OUTBOUND, srtpCryptoSuite, srtpLocalKey, srtpLocalKeyLen);
		}
		catch (const MediaSoupError& error)
		{
			MS_ERROR("error creating SRTP sending session: %s", error.what());
		}

		try
		{
			this->srtpRecvSession = std::make_unique<RTC::SrtpSession>(
			  RTC::SrtpSession::Type::INBOUND, srtpCryptoSuite, srtpRemoteKey, srtpRemoteKeyLen);

			const auto dtlsStateChangeOffset =
			  FBS::WebRtcTransport::CreateDtlsStateChangeNotificationDirect(
			    this->shared->GetChannelNotifier()->GetBufferBuilder(),
			    FBS::WebRtcTransport::DtlsState::CONNECTED,
			    // The DTLS transport only notifies the connection once the remote
			    // certificate has been validated, so it is set.
			    // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
			    dtlsTransport->GetRemoteCertificate().value().pem.c_str());

			this->shared->GetChannelNotifier()->Emit(
			  this->id,
			  FBS::Notification::Event::WEBRTCTRANSPORT_DTLS_STATE_CHANGE,
			  FBS::Notification::Body::WebRtcTransport_DtlsStateChangeNotification,
			  dtlsStateChangeOffset);

			// Tell the parent class.
			RTC::Transport::Connected();
		}
		catch (const MediaSoupError& error)
		{
			MS_ERROR("error creating SRTP receiving session: %s", error.what());

			this->srtpSendSession.reset();
		}
	}

	void WebRtcTransport::OnDtlsTransportFailed(RTC::DtlsTransport* /*dtlsTransport*/)
	{
		MS_TRACE();

		MS_WARN_TAG(dtls, "DTLS failed");

		const auto dtlsStateChangeOffset = FBS::WebRtcTransport::CreateDtlsStateChangeNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(),
		  FBS::WebRtcTransport::DtlsState::FAILED);

		this->shared->GetChannelNotifier()->Emit(
		  this->id,
		  FBS::Notification::Event::WEBRTCTRANSPORT_DTLS_STATE_CHANGE,
		  FBS::Notification::Body::WebRtcTransport_DtlsStateChangeNotification,
		  dtlsStateChangeOffset);
	}

	void WebRtcTransport::OnDtlsTransportClosed(RTC::DtlsTransport* /*dtlsTransport*/)
	{
		MS_TRACE();

		MS_WARN_TAG(dtls, "DTLS remotely closed");

		const auto dtlsStateChangeOffset = FBS::WebRtcTransport::CreateDtlsStateChangeNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(),
		  FBS::WebRtcTransport::DtlsState::CLOSED);

		this->shared->GetChannelNotifier()->Emit(
		  this->id,
		  FBS::Notification::Event::WEBRTCTRANSPORT_DTLS_STATE_CHANGE,
		  FBS::Notification::Body::WebRtcTransport_DtlsStateChangeNotification,
		  dtlsStateChangeOffset);

		// Tell the parent class.
		RTC::Transport::Disconnected();
	}

	void WebRtcTransport::OnDtlsTransportSendData(
	  RTC::DtlsTransport* /*dtlsTransport*/, const uint8_t* data, size_t len)
	{
		MS_TRACE();

		if (!this->iceServer->GetSelectedTuple())
		{
			MS_WARN_TAG(dtls, "no selected tuple set, cannot send DTLS packet");

			return;
		}

		this->iceServer->GetSelectedTuple()->Send(data, len);

		// Increase send transmission.
		RTC::Transport::DataSent(len);
	}

	void WebRtcTransport::OnDtlsTransportApplicationDataReceived(
	  RTC::DtlsTransport* /*dtlsTransport*/, const uint8_t* data, size_t len, int64_t receivedAtUs)
	{
		MS_TRACE();

		// Pass it to the parent transport.
		RTC::Transport::ReceiveSctpData(data, len, receivedAtUs);
	}
} // namespace RTC
