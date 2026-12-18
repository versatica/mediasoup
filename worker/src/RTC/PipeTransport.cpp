#define MS_CLASS "RTC::PipeTransport"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/PipeTransport.hpp"
#include "FbsConversions.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "RTC/Consts.hpp"
#include "RTC/PortManager.hpp"
#include "RTC/SCTP/packet/Packet.hpp"
#include "RTC/SubchannelsCodec.hpp"
#include "Settings.hpp"
#include "Utils.hpp"
#include <flatbuffers/flatbuffers.h>

namespace RTC
{
	/* Instance methods. */

	// NOLINTNEXTLINE(cppcoreguidelines-pro-type-member-init)
	PipeTransport::PipeTransport(
	  SharedInterface* shared,
	  const std::string& id,
	  RTC::Transport::Listener* listener,
	  const FBS::RTC::PipeTransportOptions* options)
	  // SCTP over PipeTransport is not protected by DTLS, so received State
	  // Cookies must be authenticated to prevent forgery (RFC 9260 section 5.1.3).
	  : RTC::Transport::Transport(
	      shared,
	      id,
	      listener,
	      options->base(),
	      /*requireSctpStateCookieAuthentication*/ true,
	      /*maxSubchannelsHeaderLen*/ RTC::SubchannelsCodec::MaxHeaderLen),
	    // This may throw.
	    listenInfo(FbsConversions::TransportListenInfoFromFbs(options->listenInfo())),
	    rtx(options->enableRtx())
	{
		MS_TRACE();

		if (this->listenInfo.protocol != RTC::TransportTypes::Protocol::UDP)
		{
			MS_THROW_TYPE_ERROR("unsupported listen protocol");
		}

		if (options->enableSrtp())
		{
			this->srtpKey       = Utils::Crypto::GetRandomString(PipeTransport::SrtpMasterLength);
			this->srtpKeyBase64 = Utils::String::Base64Encode(this->srtpKey);
		}

		if (this->listenInfo.portRange.min != 0 && this->listenInfo.portRange.max != 0)
		{
			RTC::PortManager::PortRangeKey portRangeKey;

			this->udpSocket = std::make_unique<RTC::UdpSocket>(
			  this,
			  this->shared,
			  this->listenInfo.ip,
			  this->listenInfo.announcedAddress,
			  this->listenInfo.portRange.min,
			  this->listenInfo.portRange.max,
			  this->listenInfo.flags,
			  portRangeKey);
		}
		else if (this->listenInfo.port != 0)
		{
			this->udpSocket = std::make_unique<RTC::UdpSocket>(
			  this,
			  this->shared,
			  this->listenInfo.ip,
			  this->listenInfo.announcedAddress,
			  this->listenInfo.port,
			  this->listenInfo.flags);
		}
		// NOTE: This is temporal to allow deprecated usage of worker port range.
		// In the future this should throw since `port` or `portRange` will be
		// required.
		else
		{
			RTC::PortManager::PortRangeKey portRangeKey;

			this->udpSocket = std::make_unique<RTC::UdpSocket>(
			  this,
			  this->shared,
			  this->listenInfo.ip,
			  this->listenInfo.announcedAddress,
			  Settings::configuration.rtcMinPort,
			  Settings::configuration.rtcMaxPort,
			  this->listenInfo.flags,
			  portRangeKey);
		}

		if (this->listenInfo.sendBufferSize != 0)
		{
			// NOTE: This may throw.
			this->udpSocket->SetSendBufferSize(this->listenInfo.sendBufferSize);
		}

		if (this->listenInfo.recvBufferSize != 0)
		{
			// NOTE: This may throw.
			this->udpSocket->SetRecvBufferSize(this->listenInfo.recvBufferSize);
		}

		MS_DEBUG_TAG(
		  info,
		  "UDP socket buffer sizes [send:%" PRIu32 ", recv:%" PRIu32 "]",
		  this->udpSocket->GetSendBufferSize(),
		  this->udpSocket->GetRecvBufferSize());

		// NOTE: This may throw.
		this->shared->GetChannelMessageRegistrator()->RegisterHandler(
		  this->id,
		  /*channelRequestHandler*/ this,
		  /*channelNotificationHandler*/ this);
	}

	PipeTransport::~PipeTransport()
	{
		MS_TRACE();

		// Tell the Transport parent class that we are about to destroy
		// the class instance.
		SetDestroying();

		this->shared->GetChannelMessageRegistrator()->UnregisterHandler(this->id);
	}

	flatbuffers::Offset<FBS::RTC::PipeTransportDump> PipeTransport::FillBuffer(
	  flatbuffers::FlatBufferBuilder& builder) const
	{
		MS_TRACE();

		// Add tuple.
		flatbuffers::Offset<FBS::RTC::TransportTuple> tuple;

		if (this->tuple)
		{
			tuple = this->tuple->FillBuffer(builder);
		}
		else
		{
			const std::string& localIp = this->listenInfo.announcedAddress.empty()
			                               ? this->udpSocket->GetLocalIp()
			                               : this->listenInfo.announcedAddress;

			tuple = FBS::RTC::CreateTransportTupleDirect(
			  builder,
			  localIp.c_str(),
			  this->udpSocket->GetLocalPort(),
			  /*remoteIp*/ nullptr,
			  /*remotePort*/ flatbuffers::nullopt,
			  FBS::RTC::TransportTypes::Protocol::UDP);
		}

		// Add srtpParameters.
		flatbuffers::Offset<FBS::RTC::SRTP::Types::SrtpParameters> srtpParameters;

		if (HasSrtp())
		{
			srtpParameters = FBS::RTC::SRTP::Types::CreateSrtpParametersDirect(
			  builder,
			  FbsConversions::SrtpCryptoSuiteToFbs(PipeTransport::SrtpCryptoSuite),
			  this->srtpKeyBase64.c_str());
		}

		// Add base transport dump.
		const auto base = Transport::FillBufferBase(builder);

		return FBS::RTC::CreatePipeTransportDump(builder, base, tuple, this->rtx, srtpParameters);
	}

	void PipeTransport::HandleRequest(Channel::ChannelRequest* request)
	{
		MS_TRACE();

		switch (request->method)
		{
			case Channel::ChannelRequest::Method::TransportDump:
			{
				const auto dumpOffset = FillBuffer(request->GetBufferBuilder());

				request->Accept(dumpOffset);

				break;
			}

			case Channel::ChannelRequest::Method::PipeTransportConnect:
			{
				// Ensure this method is not called twice.
				if (this->tuple)
				{
					MS_THROW_ERROR("connect() already called");
				}

				try
				{
					const auto* const body = request->data->body_as<FBS::RTC::PipeTransportConnectRequest>();

					const bool srtpParametersPresent = flatbuffers::IsFieldPresent(
					  body, FBS::RTC::PipeTransportConnectRequest::VT_SRTPPARAMETERS);

					if (!HasSrtp() && srtpParametersPresent)
					{
						MS_THROW_TYPE_ERROR("invalid srtpParameters (SRTP not enabled)");
					}
					else if (HasSrtp())
					{
						if (!srtpParametersPresent)
						{
							MS_THROW_TYPE_ERROR("missing srtpParameters (SRTP enabled)");
						}

						const auto* const srtpParameters = body->srtpParameters();

						// NOTE: We just use AEAD_AES_256_GCM as SRTP crypto suite in
						// PipeTransport.
						if (
						  FbsConversions::SrtpCryptoSuiteFromFbs(srtpParameters->cryptoSuite()) !=
						  RTC::SRTP::Types::SrtpCryptoSuite::AEAD_AES_256_GCM)
						{
							MS_THROW_TYPE_ERROR("invalid/unsupported srtpParameters.cryptoSuite");
						}

						const std::string srtpKeyBase64 = srtpParameters->keyBase64()->str();

						size_t outLen;

						// This may throw.
						const uint8_t* const srtpKey = Utils::String::Base64Decode(srtpKeyBase64, outLen);

						if (outLen != PipeTransport::SrtpMasterLength)
						{
							MS_THROW_TYPE_ERROR("invalid decoded SRTP key length");
						}

						try
						{
							this->srtpSendSession = std::make_unique<RTC::SRTP::SrtpSession>(
							  RTC::SRTP::SrtpSession::Type::OUTBOUND,
							  PipeTransport::SrtpCryptoSuite,
							  reinterpret_cast<const uint8_t*>(this->srtpKey.c_str()),
							  PipeTransport::SrtpMasterLength);
						}
						catch (const MediaSoupError& error)
						{
							MS_THROW_ERROR("error creating SRTP sending session: %s", error.what());
						}

						try
						{
							this->srtpRecvSession = std::make_unique<RTC::SRTP::SrtpSession>(
							  RTC::SRTP::SrtpSession::Type::INBOUND,
							  PipeTransport::SrtpCryptoSuite,
							  srtpKey,
							  PipeTransport::SrtpMasterLength);
						}
						catch (const MediaSoupError& error)
						{
							MS_THROW_ERROR("error creating SRTP receiving session: %s", error.what());
						}
					}

					if (!flatbuffers::IsFieldPresent(body, FBS::RTC::PipeTransportConnectRequest::VT_IP))
					{
						MS_THROW_TYPE_ERROR("missing ip");
					}

					std::string ip = body->ip()->str();

					// This may throw.
					Utils::IP::NormalizeIp(ip);

					if (!body->port().has_value())
					{
						MS_THROW_TYPE_ERROR("missing port");
					}

					// NOLINTNEXTLINE(bugprone-unchecked-optional-access)
					const uint16_t port = body->port().value();

					switch (Utils::IP::GetFamily(ip))
					{
						case AF_INET:
						{
							const int err = uv_ip4_addr(
							  ip.c_str(),
							  static_cast<int>(port),
							  reinterpret_cast<sockaddr_in*>(std::addressof(this->remoteAddrStorage)));

							if (err != 0)
							{
								MS_THROW_ERROR("uv_ip4_addr() failed: %s", uv_strerror(err));
							}

							break;
						}

						case AF_INET6:
						{
							const int err = uv_ip6_addr(
							  ip.c_str(),
							  static_cast<int>(port),
							  reinterpret_cast<sockaddr_in6*>(std::addressof(this->remoteAddrStorage)));

							if (err != 0)
							{
								MS_THROW_ERROR("uv_ip6_addr() failed: %s", uv_strerror(err));
							}

							break;
						}

						default:
						{
							MS_THROW_ERROR("invalid IP '%s'", ip.c_str());
						}
					}

					// Create the tuple.
					this->tuple = std::make_unique<RTC::TransportTuple>(
					  this->udpSocket.get(),
					  reinterpret_cast<sockaddr*>(std::addressof(this->remoteAddrStorage)),
					  "tuple-rtp-" + Utils::Crypto::GetRandomString(8));
				}
				catch (const MediaSoupError&)
				{
					this->tuple.reset();
					this->srtpSendSession.reset();
					this->srtpRecvSession.reset();

					throw;
				}

				const auto tupleOffset = this->tuple->FillBuffer(request->GetBufferBuilder());
				const auto responseOffset =
				  FBS::RTC::CreatePipeTransportConnectResponse(request->GetBufferBuilder(), tupleOffset);

				request->Accept(responseOffset);

				// Assume we are connected (there is not much more we can do to know it)
				// and tell the parent class.
				RTC::Transport::Connected();

				break;
			}

			default:
			{
				// Pass it to the parent class.
				RTC::Transport::HandleRequest(request);
			}
		}
	}

	void PipeTransport::HandleNotification(Channel::ChannelNotification* notification)
	{
		MS_TRACE();

		// Pass it to the parent class.
		RTC::Transport::HandleNotification(notification);
	}

	void PipeTransport::FillBufferStats(
	  flatbuffers::FlatBufferBuilder& builder, RTC::StatsCollector& statsCollector)
	{
		MS_TRACE();

		// Call the parent method.
		RTC::Transport::FillBufferStats(builder, statsCollector);

		if (this->tuple)
		{
			this->tuple->FillBufferStats(
			  builder, statsCollector, this->shared->GetTimeEpochMs(), this->statsId, std::nullopt);
		}
	}

	bool PipeTransport::IsConnected() const
	{
		MS_TRACE();

		return this->tuple != nullptr;
	}

	size_t PipeTransport::GetPacketOverhead() const
	{
		MS_TRACE();

		if (!this->tuple)
		{
			return 0;
		}

		size_t overhead = this->tuple->GetPacketOverhead();

		if (this->srtpSendSession)
		{
			overhead += this->srtpSendSession->GetRtpProtectTrailerLength();
		}

		return overhead;
	}

	size_t PipeTransport::GetRecvRtpTrailerLength() const
	{
		MS_TRACE();

		if (!this->srtpRecvSession)
		{
			return 0;
		}

		return this->srtpRecvSession->GetRtpProtectTrailerLength();
	}

	size_t PipeTransport::GetSendRtpTrailerLength() const
	{
		MS_TRACE();

		if (!this->srtpSendSession)
		{
			return 0;
		}

		return this->srtpSendSession->GetRtpProtectTrailerLength();
	}

	void PipeTransport::FillPerTransportStats(PerTransportStats& perTransportStats) const
	{
		MS_TRACE();

		if (this->srtpSendSession)
		{
			perTransportStats.srtpCipher = this->srtpSendSession->GetCryptoSuite();
		}
	}

	bool PipeTransport::HasSrtp() const
	{
		MS_TRACE();

		return !this->srtpKey.empty();
	}

	void PipeTransport::SendRtpPacket(
	  RTC::Consumer* /*consumer*/, RTC::RTP::Packet* packet, onSendCallback cb)
	{
		MS_TRACE();

		if (!IsConnected())
		{
			if (cb)
			{
				cb(SendResult::TRANSPORT_NOT_CONNECTED);
			}

			return;
		}

		const uint8_t* data = packet->GetBuffer();
		size_t len          = packet->GetLength();

		if (HasSrtp() && !this->srtpSendSession->EncryptRtp(std::addressof(data), std::addressof(len)))
		{
			if (cb)
			{
				cb(SendResult::ENCRYPTION_FAILED);
			}

			return;
		}

		this->tuple->Send(data, len, std::move(cb));

		// Increase send transmission.
		RTC::Transport::PacketSent(len);
	}

	void PipeTransport::SendRtcpPacket(const RTC::RTCP::Packet* packet)
	{
		MS_TRACE();

		if (!IsConnected())
		{
			return;
		}

		const uint8_t* data = packet->GetBuffer();
		size_t len          = packet->GetLength();

		if (HasSrtp() && !this->srtpSendSession->EncryptRtcp(std::addressof(data), std::addressof(len)))
		{
			return;
		}

		this->tuple->Send(data, len);

		// Increase send transmission.
		RTC::Transport::PacketSent(len);
	}

	void PipeTransport::SendRtcpCompoundPacket(const RTC::RTCP::CompoundPacket* compoundPacket)
	{
		MS_TRACE();

		if (!IsConnected())
		{
			return;
		}

		const uint8_t* data = compoundPacket->GetBuffer();
		size_t len          = compoundPacket->GetLength();

		if (HasSrtp() && !this->srtpSendSession->EncryptRtcp(std::addressof(data), std::addressof(len)))
		{
			return;
		}

		this->tuple->Send(data, len);

		// Increase send transmission.
		RTC::Transport::PacketSent(len);
	}

	void PipeTransport::SendMessage(
	  RTC::DataConsumer* dataConsumer, RTC::SCTP::Message message, onMessageQueuedCallback cb)
	{
		MS_TRACE();

		SendSctpMessage(dataConsumer, std::move(message), std::move(cb));
	}

	bool PipeTransport::SendData(const uint8_t* data, size_t len)
	{
		MS_TRACE();

		if (!IsConnected())
		{
			return false;
		}

		this->tuple->Send(data, len);

		// Increase send transmission.
		RTC::Transport::PacketSent(len);

		return true;
	}

	void PipeTransport::RecvStreamClosed(uint32_t ssrc)
	{
		MS_TRACE();

		if (this->srtpRecvSession)
		{
			this->srtpRecvSession->RemoveStream(ssrc);
		}
	}

	void PipeTransport::SendStreamClosed(uint32_t ssrc)
	{
		MS_TRACE();

		if (this->srtpSendSession)
		{
			this->srtpSendSession->RemoveStream(ssrc);
		}
	}

	void PipeTransport::OnPacketReceived(
	  const RTC::TransportTuple* tuple,
	  const uint8_t* data,
	  size_t len,
	  size_t bufferLen,
	  int64_t receivedAtUs)
	{
		MS_TRACE();

		// Check if it's RTCP.
		if (RTC::RTCP::Packet::IsRtcp(data, len))
		{
			// Increase receive transmission.
			RTC::Transport::PacketReceived(len);

			OnRtcpDataReceived(tuple, data, len, receivedAtUs);
		}
		// Check if it's RTP.
		else if (RTC::RTP::Packet::IsRtp(data, len))
		{
			// Increase receive transmission.
			RTC::Transport::PacketReceived(len);

			OnRtpDataReceived(tuple, data, len, bufferLen, receivedAtUs);
		}
		// Check if it's SCTP.
		else if (RTC::SCTP::Packet::IsSctp(data, len))
		{
			// Increase receive transmission.
			RTC::Transport::PacketReceived(len);

			OnSctpDataReceived(tuple, data, len, receivedAtUs);
		}
		else
		{
			MS_WARN_DEV("ignoring received packet of unknown type");
		}
	}

	void PipeTransport::OnRtpDataReceived(
	  const RTC::TransportTuple* tuple,
	  const uint8_t* data,
	  size_t len,
	  size_t bufferLen,
	  int64_t receivedAtUs)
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

		if (!IsConnected())
		{
			return;
		}

		// Verify that the packet's tuple matches our tuple. It is done before
		// decrypting, so that a packet coming from elsewhere never touches the SRTP
		// state.
		if (!this->tuple->Compare(tuple))
		{
			MS_DEBUG_TAG(rtp, "ignoring RTP packet from unknown IP:port");

			return;
		}

		// Decrypt the SRTP packet.
		if (HasSrtp() && !this->srtpRecvSession->DecryptSrtp(const_cast<uint8_t*>(data), std::addressof(len)))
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

				RTC::Transport::ReceiveRtpPacketFailedDecryption(packet.get());
			}

			return;
		}

		const std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Parse(data, len, bufferLen) };

		if (!packet)
		{
			MS_WARN_TAG(rtp, "received data is not a valid RTP packet");

			return;
		}

		// Pass the packet to the parent transport.
		RTC::Transport::ReceiveRtpPacket(packet.get(), receivedAtUs);
	}

	void PipeTransport::OnRtcpDataReceived(
	  const RTC::TransportTuple* tuple, const uint8_t* data, size_t len, int64_t receivedAtUs)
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

		if (!IsConnected())
		{
			return;
		}

		// Verify that the packet's tuple matches our tuple. It is done before
		// decrypting, so that a packet coming from elsewhere never touches the SRTP
		// state.
		if (!this->tuple->Compare(tuple))
		{
			MS_DEBUG_TAG(rtcp, "ignoring RTCP packet from unknown IP:port");

			return;
		}

		// Decrypt the SRTCP packet.
		if (HasSrtp() && !this->srtpRecvSession->DecryptSrtcp(const_cast<uint8_t*>(data), std::addressof(len)))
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

		// Pass the packet to the parent transport.
		RTC::Transport::ReceiveRtcpCompoundPacket(compoundPacket.get(), receivedAtUs);
	}

	void PipeTransport::OnSctpDataReceived(
	  const RTC::TransportTuple* tuple, const uint8_t* data, size_t len, int64_t receivedAtUs)
	{
		MS_TRACE();

		if (!IsConnected())
		{
			return;
		}

		// Verify that the packet's tuple matches our tuple.
		if (!this->tuple->Compare(tuple))
		{
			MS_DEBUG_TAG(sctp, "ignoring SCTP packet from unknown IP:port");

			return;
		}

		// Pass it to the parent transport.
		RTC::Transport::ReceiveSctpData(data, len, receivedAtUs);
	}

	void PipeTransport::OnUdpSocketPacketReceived(
	  RTC::UdpSocket* socket,
	  const uint8_t* data,
	  size_t len,
	  size_t bufferLen,
	  const sockaddr* remoteAddr,
	  int64_t receivedAtUs)
	{
		MS_TRACE();

		const RTC::TransportTuple tuple(socket, remoteAddr);

		OnPacketReceived(std::addressof(tuple), data, len, bufferLen, receivedAtUs);
	}
} // namespace RTC
