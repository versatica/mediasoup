#define MS_CLASS "RTC::PlainTransport"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/PlainTransport.hpp"
#include "FbsConversions.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "RTC/Consts.hpp"
#include "RTC/PortManager.hpp"
#include "RTC/SCTP/packet/Packet.hpp"
#include "Settings.hpp"
#include "Utils.hpp"
#include <flatbuffers/flatbuffers.h>

namespace RTC
{
	/* Static. */

	// AES-HMAC: http://tools.ietf.org/html/rfc3711
	static constexpr size_t SrtpMasterKeyLength{ 16 };
	static constexpr size_t SrtpMasterSaltLength{ 14 };
	static constexpr size_t SrtpMasterLength{ SrtpMasterKeyLength + SrtpMasterSaltLength };
	// AES-GCM: http://tools.ietf.org/html/rfc7714
	static constexpr size_t SrtpAesGcm256MasterKeyLength{ 32 };
	static constexpr size_t SrtpAesGcm256MasterSaltLength{ 12 };
	static constexpr size_t SrtpAesGcm256MasterLength{ SrtpAesGcm256MasterKeyLength +
	                                                   SrtpAesGcm256MasterSaltLength };
	static constexpr size_t SrtpAesGcm128MasterKeyLength{ 16 };
	static constexpr size_t SrtpAesGcm128MasterSaltLength{ 12 };
	static constexpr size_t SrtpAesGcm128MasterLength{ SrtpAesGcm128MasterKeyLength +
	                                                   SrtpAesGcm128MasterSaltLength };

	/* Instance methods. */

	PlainTransport::PlainTransport(
	  SharedInterface* shared,
	  const std::string& id,
	  RTC::Transport::Listener* listener,
	  const FBS::RTC::PlainTransportOptions* options)
	  // SCTP over PlainTransport is not protected by DTLS, so received State
	  // Cookies must be authenticated to prevent forgery (RFC 9260 section 5.1.3).
	  : RTC::Transport::Transport(
	      shared,
	      id,
	      listener,
	      options->base(),
	      /*requireSctpStateCookieAuthentication*/ true,
	      /*maxSubchannelsHeaderLen*/ 0),
	    // This may throw.
	    listenInfo(FbsConversions::TransportListenInfoFromFbs(options->listenInfo())),
	    comedia(options->comedia())
	{
		MS_TRACE();

		// RTCP goes in its own socket if and only if `rtcpListenInfo` is given.
		const bool rtcpMux =
		  !flatbuffers::IsFieldPresent(options, FBS::RTC::PlainTransportOptions::VT_RTCPLISTENINFO);

		if (this->listenInfo.protocol != RTC::TransportTypes::Protocol::UDP)
		{
			MS_THROW_TYPE_ERROR("unsupported listen protocol");
		}

		if (!rtcpMux)
		{
			// This may throw.
			this->rtcpListenInfo = FbsConversions::TransportListenInfoFromFbs(options->rtcpListenInfo());

			if (this->rtcpListenInfo.protocol != RTC::TransportTypes::Protocol::UDP)
			{
				MS_THROW_TYPE_ERROR("unsupported RTCP listen protocol");
			}
		}

		if (options->enableSrtp())
		{
			const auto srtpCryptoSuite = options->srtpCryptoSuite();

			if (!srtpCryptoSuite.has_value())
			{
				MS_THROW_TYPE_ERROR("missing srtpCryptoSuite");
			}

			// NOTE: The SRTP crypto suite may change later on connect().
			this->srtpCryptoSuite = FbsConversions::SrtpCryptoSuiteFromFbs(srtpCryptoSuite.value());

			switch (this->srtpCryptoSuite)
			{
				case RTC::SRTP::Types::SrtpCryptoSuite::AEAD_AES_256_GCM:
				{
					this->srtpMasterLength = SrtpAesGcm256MasterLength;

					break;
				}

				case RTC::SRTP::Types::SrtpCryptoSuite::AEAD_AES_128_GCM:
				{
					this->srtpMasterLength = SrtpAesGcm128MasterLength;

					break;
				}

				case RTC::SRTP::Types::SrtpCryptoSuite::AES_CM_128_HMAC_SHA1_80:
				case RTC::SRTP::Types::SrtpCryptoSuite::AES_CM_128_HMAC_SHA1_32:
				{
					this->srtpMasterLength = SrtpMasterLength;

					break;
				}

				default:
				{
					MS_ABORT("unknown SRTP crypto suite");
				}
			}

			this->srtpKey       = Utils::Crypto::GetRandomString(this->srtpMasterLength);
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

		if (!rtcpMux)
		{
			if (this->rtcpListenInfo.portRange.min != 0 && this->rtcpListenInfo.portRange.max != 0)
			{
				RTC::PortManager::PortRangeKey portRangeKey;

				this->rtcpUdpSocket = std::make_unique<RTC::UdpSocket>(
				  this,
				  this->shared,
				  this->rtcpListenInfo.ip,
				  this->rtcpListenInfo.announcedAddress,
				  this->rtcpListenInfo.portRange.min,
				  this->rtcpListenInfo.portRange.max,
				  this->rtcpListenInfo.flags,
				  portRangeKey);
			}
			else if (this->rtcpListenInfo.port != 0)
			{
				this->rtcpUdpSocket = std::make_unique<RTC::UdpSocket>(
				  this,
				  this->shared,
				  this->rtcpListenInfo.ip,
				  this->rtcpListenInfo.announcedAddress,
				  this->rtcpListenInfo.port,
				  this->rtcpListenInfo.flags);
			}
			// NOTE: This is temporal to allow deprecated usage of worker port range.
			// In the future this should throw since `port` or `portRange` will be
			// required.
			else
			{
				RTC::PortManager::PortRangeKey portRangeKey;

				this->rtcpUdpSocket = std::make_unique<RTC::UdpSocket>(
				  this,
				  this->shared,
				  this->rtcpListenInfo.ip,
				  this->rtcpListenInfo.announcedAddress,
				  Settings::configuration.rtcMinPort,
				  Settings::configuration.rtcMaxPort,
				  this->rtcpListenInfo.flags,
				  portRangeKey);
			}

			if (this->rtcpListenInfo.sendBufferSize != 0)
			{
				// NOTE: This may throw.
				this->rtcpUdpSocket->SetSendBufferSize(this->rtcpListenInfo.sendBufferSize);
			}

			if (this->rtcpListenInfo.recvBufferSize != 0)
			{
				// NOTE: This may throw.
				this->rtcpUdpSocket->SetRecvBufferSize(this->rtcpListenInfo.recvBufferSize);
			}
		}

		// NOTE: This may throw.
		this->shared->GetChannelMessageRegistrator()->RegisterHandler(
		  this->id,
		  /*channelRequestHandler*/ this,
		  /*channelNotificationHandler*/ this);
	}

	PlainTransport::~PlainTransport()
	{
		MS_TRACE();

		// Tell the Transport parent class that we are about to destroy
		// the class instance.
		SetDestroying();

		this->shared->GetChannelMessageRegistrator()->UnregisterHandler(this->id);
	}

	flatbuffers::Offset<FBS::RTC::PlainTransportDump> PlainTransport::FillBuffer(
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

		// Add rtcpTuple.
		flatbuffers::Offset<FBS::RTC::TransportTuple> rtcpTuple;

		if (this->rtcpUdpSocket)
		{
			if (this->rtcpTuple)
			{
				rtcpTuple = this->rtcpTuple->FillBuffer(builder);
			}
			else
			{
				const std::string& localIp = this->rtcpListenInfo.announcedAddress.empty()
				                               ? this->rtcpUdpSocket->GetLocalIp()
				                               : this->rtcpListenInfo.announcedAddress;

				rtcpTuple = FBS::RTC::CreateTransportTupleDirect(
				  builder,
				  localIp.c_str(),
				  this->rtcpUdpSocket->GetLocalPort(),
				  /*remoteIp*/ nullptr,
				  /*remotePort*/ flatbuffers::nullopt,
				  FBS::RTC::TransportTypes::Protocol::UDP);
			}
		}

		// Add srtpParameters.
		flatbuffers::Offset<FBS::RTC::SRTP::Types::SrtpParameters> srtpParameters;

		if (HasSrtp())
		{
			srtpParameters = FBS::RTC::SRTP::Types::CreateSrtpParametersDirect(
			  builder,
			  FbsConversions::SrtpCryptoSuiteToFbs(this->srtpCryptoSuite),
			  this->srtpKeyBase64.c_str());
		}

		// Add base transport dump.
		const auto base = Transport::FillBufferBase(builder);

		return FBS::RTC::CreatePlainTransportDump(
		  builder,
		  base,
		  /*rtcpMux*/ !this->rtcpUdpSocket,
		  this->comedia,
		  tuple,
		  rtcpTuple,
		  srtpParameters);
	}

	void PlainTransport::HandleRequest(Channel::ChannelRequest* request)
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

			case Channel::ChannelRequest::Method::PlainTransportConnect:
			{
				// Ensure this method is not called twice.
				if (this->connectCalled)
				{
					MS_THROW_ERROR("connect() already called");
				}

				// In comedia mode a received packet may have already set the tuple and
				// connected the transport.
				const auto wasConnected = IsConnected();

				// Keep the current SRTP parameters to restore them if connect() fails.
				const auto previousSrtpCryptoSuite  = this->srtpCryptoSuite;
				const auto previousSrtpMasterLength = this->srtpMasterLength;
				const auto previousSrtpKey          = this->srtpKey;
				const auto previousSrtpKeyBase64    = this->srtpKeyBase64;

				try
				{
					const auto* const body = request->data->body_as<FBS::RTC::PlainTransportConnectRequest>();

					const bool srtpParametersPresent = flatbuffers::IsFieldPresent(
					  body, FBS::RTC::PlainTransportConnectRequest::VT_SRTPPARAMETERS);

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

						// Update our SRTP crypto suite with the one used by the remote.
						this->srtpCryptoSuite =
						  FbsConversions::SrtpCryptoSuiteFromFbs(srtpParameters->cryptoSuite());

						switch (this->srtpCryptoSuite)
						{
							case RTC::SRTP::Types::SrtpCryptoSuite::AEAD_AES_256_GCM:
							{
								this->srtpMasterLength = SrtpAesGcm256MasterLength;

								break;
							}

							case RTC::SRTP::Types::SrtpCryptoSuite::AEAD_AES_128_GCM:
							{
								this->srtpMasterLength = SrtpAesGcm128MasterLength;

								break;
							}

							case RTC::SRTP::Types::SrtpCryptoSuite::AES_CM_128_HMAC_SHA1_80:
							case RTC::SRTP::Types::SrtpCryptoSuite::AES_CM_128_HMAC_SHA1_32:
							{
								this->srtpMasterLength = SrtpMasterLength;

								break;
							}

							default:
							{
								MS_ABORT("unknown SRTP crypto suite");
							}
						}

						// If the SRTP crypto suite changed we must regenerate our SRTP key.
						if (this->srtpCryptoSuite != previousSrtpCryptoSuite)
						{
							this->srtpKey       = Utils::Crypto::GetRandomString(this->srtpMasterLength);
							this->srtpKeyBase64 = Utils::String::Base64Encode(this->srtpKey);
						}

						const std::string srtpKeyBase64 = srtpParameters->keyBase64()->str();

						size_t outLen;

						// This may throw.
						const uint8_t* const srtpKey = Utils::String::Base64Decode(srtpKeyBase64, outLen);

						if (outLen != this->srtpMasterLength)
						{
							MS_THROW_TYPE_ERROR("invalid decoded SRTP key length");
						}

						try
						{
							this->srtpSendSession = std::make_unique<RTC::SRTP::SrtpSession>(
							  RTC::SRTP::SrtpSession::Type::OUTBOUND,
							  this->srtpCryptoSuite,
							  reinterpret_cast<const uint8_t*>(this->srtpKey.c_str()),
							  this->srtpMasterLength);
						}
						catch (const MediaSoupError& error)
						{
							MS_THROW_ERROR("error creating SRTP sending session: %s", error.what());
						}

						try
						{
							this->srtpRecvSession = std::make_unique<RTC::SRTP::SrtpSession>(
							  RTC::SRTP::SrtpSession::Type::INBOUND,
							  this->srtpCryptoSuite,
							  srtpKey,
							  this->srtpMasterLength);
						}
						catch (const MediaSoupError& error)
						{
							MS_THROW_ERROR("error creating SRTP receiving session: %s", error.what());
						}
					}

					if (!this->comedia)
					{
						if (!flatbuffers::IsFieldPresent(body, FBS::RTC::PlainTransportConnectRequest::VT_IP))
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

						uint16_t rtcpPort{ 0 };

						if (body->rtcpPort().has_value())
						{
							if (!this->rtcpUdpSocket)
							{
								MS_THROW_TYPE_ERROR("cannot set rtcpPort if rtcpListenInfo was not given");
							}

							// NOLINTNEXTLINE(bugprone-unchecked-optional-access)
							rtcpPort = body->rtcpPort().value();
						}
						else
						{
							if (this->rtcpUdpSocket)
							{
								MS_THROW_TYPE_ERROR("missing rtcpPort (required if rtcpListenInfo was given)");
							}
						}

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

						if (this->rtcpUdpSocket)
						{
							switch (Utils::IP::GetFamily(ip))
							{
								case AF_INET:
								{
									const int err = uv_ip4_addr(
									  ip.c_str(),
									  static_cast<int>(rtcpPort),
									  reinterpret_cast<sockaddr_in*>(std::addressof(this->rtcpRemoteAddrStorage)));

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
									  static_cast<int>(rtcpPort),
									  reinterpret_cast<sockaddr_in6*>(std::addressof(this->rtcpRemoteAddrStorage)));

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

							// Create the RTCP tuple.
							this->rtcpTuple = std::make_unique<RTC::TransportTuple>(
							  this->rtcpUdpSocket.get(),
							  reinterpret_cast<sockaddr*>(std::addressof(this->rtcpRemoteAddrStorage)),
							  "tuple-rtcp-" + Utils::Crypto::GetRandomString(8));
						}
					}
				}
				catch (const MediaSoupError&)
				{
					// In comedia mode the tuples are not created here but set by received
					// packets, so keep them.
					if (!this->comedia)
					{
						this->tuple.reset();
						this->rtcpTuple.reset();
					}

					this->srtpSendSession.reset();
					this->srtpRecvSession.reset();

					this->srtpCryptoSuite  = previousSrtpCryptoSuite;
					this->srtpMasterLength = previousSrtpMasterLength;
					this->srtpKey          = previousSrtpKey;
					this->srtpKeyBase64    = previousSrtpKeyBase64;

					throw;
				}

				this->connectCalled = true;

				flatbuffers::Offset<FBS::RTC::TransportTuple> tupleOffset;
				flatbuffers::Offset<FBS::RTC::TransportTuple> rtcpTupleOffset;
				flatbuffers::Offset<FBS::RTC::SRTP::Types::SrtpParameters> srtpParametersOffset;

				if (this->tuple)
				{
					tupleOffset = this->tuple->FillBuffer(request->GetBufferBuilder());
				}

				if (this->rtcpUdpSocket && this->rtcpTuple)
				{
					rtcpTupleOffset = this->rtcpTuple->FillBuffer(request->GetBufferBuilder());
				}

				if (HasSrtp())
				{
					srtpParametersOffset = FBS::RTC::SRTP::Types::CreateSrtpParametersDirect(
					  request->GetBufferBuilder(),
					  FbsConversions::SrtpCryptoSuiteToFbs(this->srtpCryptoSuite),
					  this->srtpKeyBase64.c_str());
				}

				const auto responseOffset = FBS::RTC::CreatePlainTransportConnectResponse(
				  request->GetBufferBuilder(), tupleOffset, rtcpTupleOffset, srtpParametersOffset);

				request->Accept(responseOffset);

				// Assume we are connected (there is not much more we can do to know it)
				// and tell the parent class. In comedia mode the tuple is set later by a
				// received packet, which tells the parent class then.
				if (!wasConnected && IsConnected())
				{
					RTC::Transport::Connected();
				}
				// In comedia mode a received packet may have connected it already, so
				// the SRTP sending session just created changes the overhead of a path
				// already in use.
				else if (wasConnected && this->srtpSendSession)
				{
					RTC::Transport::PacketOverheadChanged();
				}

				break;
			}

			default:
			{
				// Pass it to the parent class.
				RTC::Transport::HandleRequest(request);
			}
		}
	}

	void PlainTransport::HandleNotification(Channel::ChannelNotification* notification)
	{
		MS_TRACE();

		// Pass it to the parent class.
		RTC::Transport::HandleNotification(notification);
	}

	void PlainTransport::FillBufferStats(
	  flatbuffers::FlatBufferBuilder& builder, RTC::StatsCollector& statsCollector)
	{
		MS_TRACE();

		// Call the parent method.
		RTC::Transport::FillBufferStats(builder, statsCollector);

		const int64_t nowMs = this->shared->GetTimeEpochMs();

		if (this->tuple)
		{
			this->tuple->FillBufferStats(
			  builder,
			  statsCollector,
			  nowMs,
			  this->statsId,
			  this->rtcpUdpSocket ? std::optional<bool>(false) : std::nullopt);
		}

		if (this->rtcpTuple)
		{
			this->rtcpTuple->FillBufferStats(builder, statsCollector, nowMs, this->statsId, true);
		}
	}

	bool PlainTransport::IsConnected() const
	{
		MS_TRACE();

		return this->tuple != nullptr;
	}

	size_t PlainTransport::GetPacketOverhead() const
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

	size_t PlainTransport::GetRecvRtpTrailerLength() const
	{
		MS_TRACE();

		if (!this->srtpRecvSession)
		{
			return 0;
		}

		return this->srtpRecvSession->GetRtpProtectTrailerLength();
	}

	size_t PlainTransport::GetSendRtpTrailerLength() const
	{
		MS_TRACE();

		if (!this->srtpSendSession)
		{
			return 0;
		}

		return this->srtpSendSession->GetRtpProtectTrailerLength();
	}

	void PlainTransport::FillPerTransportStats(PerTransportStats& perTransportStats) const
	{
		MS_TRACE();

		if (this->srtpSendSession)
		{
			perTransportStats.srtpCipher = this->srtpSendSession->GetCryptoSuite();
		}
	}

	bool PlainTransport::HasSrtp() const
	{
		MS_TRACE();

		return !this->srtpKey.empty();
	}

	bool PlainTransport::IsSrtpReady() const
	{
		MS_TRACE();

		return HasSrtp() && this->srtpSendSession && this->srtpRecvSession;
	}

	void PlainTransport::SendRtpPacket(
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

	void PlainTransport::SendRtcpPacket(const RTC::RTCP::Packet* packet)
	{
		MS_TRACE();

		if (!IsConnected())
		{
			return;
		}

		// Without RTCP-mux there is nowhere to send RTCP until the RTCP tuple is set.
		if (this->rtcpUdpSocket && !this->rtcpTuple)
		{
			return;
		}

		const uint8_t* data = packet->GetBuffer();
		size_t len          = packet->GetLength();

		if (HasSrtp() && !this->srtpSendSession->EncryptRtcp(std::addressof(data), std::addressof(len)))
		{
			return;
		}

		if (!this->rtcpUdpSocket)
		{
			this->tuple->Send(data, len);
		}
		else
		{
			this->rtcpTuple->Send(data, len);
		}

		// Increase send transmission.
		RTC::Transport::PacketSent(len);
	}

	void PlainTransport::SendRtcpCompoundPacket(const RTC::RTCP::CompoundPacket* compoundPacket)
	{
		MS_TRACE();

		if (!IsConnected())
		{
			return;
		}

		// Without RTCP-mux there is nowhere to send RTCP until the RTCP tuple is set.
		if (this->rtcpUdpSocket && !this->rtcpTuple)
		{
			return;
		}

		const uint8_t* data = compoundPacket->GetBuffer();
		size_t len          = compoundPacket->GetLength();

		if (HasSrtp() && !this->srtpSendSession->EncryptRtcp(std::addressof(data), std::addressof(len)))
		{
			return;
		}

		if (!this->rtcpUdpSocket)
		{
			this->tuple->Send(data, len);
		}
		else
		{
			this->rtcpTuple->Send(data, len);
		}

		// Increase send transmission.
		RTC::Transport::PacketSent(len);
	}

	void PlainTransport::SendMessage(
	  RTC::DataConsumer* dataConsumer, RTC::SCTP::Message message, onMessageQueuedCallback cb)
	{
		MS_TRACE();

		SendSctpMessage(dataConsumer, std::move(message), std::move(cb));
	}

	bool PlainTransport::SendData(const uint8_t* data, size_t len)
	{
		MS_TRACE();

		if (!IsConnected())
		{
			MS_WARN_TAG(sctp, "not connected, cannot send SCTP data");

			return false;
		}

		this->tuple->Send(data, len);

		// Increase send transmission.
		RTC::Transport::PacketSent(len);

		return true;
	}

	void PlainTransport::RecvStreamClosed(uint32_t ssrc)
	{
		MS_TRACE();

		if (this->srtpRecvSession)
		{
			this->srtpRecvSession->RemoveStream(ssrc);
		}
	}

	void PlainTransport::SendStreamClosed(uint32_t ssrc)
	{
		MS_TRACE();

		if (this->srtpSendSession)
		{
			this->srtpSendSession->RemoveStream(ssrc);
		}
	}

	void PlainTransport::OnPacketReceived(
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

	void PlainTransport::OnRtpDataReceived(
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

		if (HasSrtp() && !IsSrtpReady())
		{
			return;
		}

		// Verify the origin of the packet before decrypting it, so that a packet
		// coming from elsewhere never touches the SRTP state. A packet that may set
		// the RTP tuple in comedia mode is the exception. It must be decrypted
		// first, so that only an authenticated packet sets the tuple.
		if (this->tuple && !this->tuple->Compare(tuple))
		{
			MS_DEBUG_TAG(rtp, "ignoring RTP packet from unknown IP:port");

			return;
		}

		if (!this->tuple && !this->comedia)
		{
			MS_DEBUG_TAG(rtp, "ignoring RTP packet while not connected");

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

		// If not connected yet, comedia mode is set (checked above), so set the RTP
		// tuple and connect. `IsConnected()` is true once `this->tuple` is set.
		if (!IsConnected())
		{
			MS_DEBUG_TAG(rtp, "setting RTP tuple (comedia mode enabled)");

			this->tuple = std::make_unique<RTC::TransportTuple>(
			  tuple, "tuple-rtp-" + Utils::Crypto::GetRandomString(8));

			EmitTuple();

			RTC::Transport::Connected();
		}

		// Pass the packet to the parent transport.
		RTC::Transport::ReceiveRtpPacket(packet.get(), receivedAtUs);
	}

	void PlainTransport::OnRtcpDataReceived(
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

		if (HasSrtp() && !IsSrtpReady())
		{
			return;
		}

		// RTCP comes from the RTP tuple with RTCP-mux and from the RTCP tuple
		// otherwise.
		const auto& rtcpOriginTuple = this->rtcpUdpSocket ? this->rtcpTuple : this->tuple;

		// Verify the origin of the packet before decrypting it, as done for RTP. A
		// packet that may set the tuple in comedia mode is the exception. It must be
		// decrypted first, so that only an authenticated packet sets the tuple.
		if (rtcpOriginTuple && !rtcpOriginTuple->Compare(tuple))
		{
			MS_DEBUG_TAG(rtcp, "ignoring RTCP packet from unknown IP:port");

			return;
		}

		if (!rtcpOriginTuple && !this->comedia)
		{
			MS_DEBUG_TAG(rtcp, "ignoring RTCP packet while not connected");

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

		// If RTCP-mux is set and not connected yet, comedia mode is set (checked
		// above), so set the RTP tuple and connect. `IsConnected()` is true once
		// `this->tuple` is set.
		if (!this->rtcpUdpSocket && !IsConnected())
		{
			MS_DEBUG_TAG(rtp, "setting RTP tuple (comedia mode enabled)");

			this->tuple = std::make_unique<RTC::TransportTuple>(
			  tuple, "tuple-rtp-" + Utils::Crypto::GetRandomString(8));

			EmitTuple();

			RTC::Transport::Connected();
		}
		// Otherwise, if RTCP-mux is unset and we don't have a RTCP tuple yet,
		// comedia mode is set (checked above), so set it.
		else if (this->rtcpUdpSocket && !this->rtcpTuple)
		{
			MS_DEBUG_TAG(rtcp, "setting RTCP tuple (comedia mode enabled)");

			this->rtcpTuple = std::make_unique<RTC::TransportTuple>(
			  tuple, "tuple-rtcp-" + Utils::Crypto::GetRandomString(8));

			EmitRtcpTuple();
		}

		// Pass the packet to the parent transport.
		RTC::Transport::ReceiveRtcpCompoundPacket(compoundPacket.get(), receivedAtUs);
	}

	void PlainTransport::OnSctpDataReceived(
	  const RTC::TransportTuple* tuple, const uint8_t* data, size_t len, int64_t receivedAtUs)
	{
		MS_TRACE();

		if (HasSrtp() && !IsSrtpReady())
		{
			return;
		}

		// If not connected yet, check whether comedia mode is set, and if so set
		// the RTP tuple and connect. `IsConnected()` is true once `this->tuple` is
		// set.
		if (!IsConnected())
		{
			if (!this->comedia)
			{
				MS_DEBUG_TAG(sctp, "ignoring SCTP packet while not connected");

				return;
			}

			MS_DEBUG_TAG(sctp, "setting RTP/SCTP tuple (comedia mode enabled)");

			this->tuple = std::make_unique<RTC::TransportTuple>(
			  tuple, "tuple-rtp-" + Utils::Crypto::GetRandomString(8));

			EmitTuple();

			RTC::Transport::Connected();
		}
		// Otherwise, if RTP tuple is set, verify that it matches the origin
		// of the packet.
		else if (!this->tuple->Compare(tuple))
		{
			MS_DEBUG_TAG(sctp, "ignoring SCTP packet from unknown IP:port");

			return;
		}

		// Pass it to the parent transport.
		RTC::Transport::ReceiveSctpData(data, len, receivedAtUs);
	}

	void PlainTransport::EmitTuple() const
	{
		MS_TRACE();

		const auto tuple =
		  this->tuple->FillBuffer(this->shared->GetChannelNotifier()->GetBufferBuilder());
		const auto notification = FBS::RTC::CreatePlainTransportTupleNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(), tuple);

		this->shared->GetChannelNotifier()->Emit(this->id, notification);
	}

	void PlainTransport::EmitRtcpTuple() const
	{
		MS_TRACE();

		const auto rtcpTuple =
		  this->rtcpTuple->FillBuffer(this->shared->GetChannelNotifier()->GetBufferBuilder());
		const auto notification = FBS::RTC::CreatePlainTransportRtcpTupleNotification(
		  this->shared->GetChannelNotifier()->GetBufferBuilder(), rtcpTuple);

		this->shared->GetChannelNotifier()->Emit(this->id, notification);
	}

	void PlainTransport::OnUdpSocketPacketReceived(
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
