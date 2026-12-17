#define MS_CLASS "RTC::TransportTuple"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/TransportTuple.hpp"
#include "FbsConversions.hpp"
#include "Logger.hpp"
#include "Utils.hpp"
#include <ankerl/unordered_dense.h>
#include <cstring> // std::memcpy()

namespace RTC
{
	/* TupleKey instance methods. */

	TransportTuple::TupleKey::TupleKey(
	  RTC::TransportTypes::Protocol protocol,
	  const void* udpSocketOrTcpConnection,
	  const sockaddr* udpRemoteAddr)
	  : protocol(protocol),
	    udpSocketOrTcpConnection(udpSocketOrTcpConnection),
	    udpRemoteAddr(udpRemoteAddr)
	{
		MS_TRACE();
	}

	bool TransportTuple::TupleKey::operator==(const TupleKey& other) const noexcept
	{
		MS_TRACE();

		if (this->protocol != other.protocol)
		{
			return false;
		}

		switch (this->protocol)
		{
			// For UDP compare the remote address first (it discriminates faster) and then
			// the socket.
			case RTC::TransportTypes::Protocol::UDP:
			{
				return Utils::IP::CompareAddresses(this->udpRemoteAddr, other.udpRemoteAddr) &&
				       this->udpSocketOrTcpConnection == other.udpSocketOrTcpConnection;
			}

			// For TCP the connection pointer fully identifies the tuple.
			case RTC::TransportTypes::Protocol::TCP:
			{
				return this->udpSocketOrTcpConnection == other.udpSocketOrTcpConnection;
			}

				NO_DEFAULT();
		}
	}

	/* TupleKeyHash instance methods. */

	size_t TransportTuple::TupleKeyHash::operator()(const TupleKey& key) const noexcept
	{
		MS_TRACE();

		const auto protocolBits = static_cast<uint8_t>(key.protocol);

		size_t seed = 0;

		Utils::Crypto::HashCombine(seed, ankerl::unordered_dense::hash<uint8_t>{}(protocolBits));
		Utils::Crypto::HashCombine(
		  seed,
		  ankerl::unordered_dense::hash<uintptr_t>{}(
		    reinterpret_cast<uintptr_t>(key.udpSocketOrTcpConnection)));

		switch (key.protocol)
		{
			case RTC::TransportTypes::Protocol::UDP:
			{
				// For UDP also combine the remote address.
				const auto familyBits = static_cast<uint16_t>(key.udpRemoteAddr->sa_family);

				Utils::Crypto::HashCombine(seed, ankerl::unordered_dense::hash<uint16_t>{}(familyBits));

				switch (key.udpRemoteAddr->sa_family)
				{
					case AF_INET:
					{
						const auto* const remoteIn = reinterpret_cast<const sockaddr_in*>(key.udpRemoteAddr);

						Utils::Crypto::HashCombine(
						  seed, ankerl::unordered_dense::hash<uint32_t>{}(remoteIn->sin_addr.s_addr));
						Utils::Crypto::HashCombine(
						  seed, ankerl::unordered_dense::hash<uint16_t>{}(remoteIn->sin_port));

						break;
					}

					case AF_INET6:
					{
						const auto* const remoteIn6 = reinterpret_cast<const sockaddr_in6*>(key.udpRemoteAddr);
						const auto* const addr      = remoteIn6->sin6_addr.s6_addr;

						uint64_t hi;
						uint64_t lo;

						std::memcpy(std::addressof(hi), addr, sizeof(uint64_t));
						std::memcpy(std::addressof(lo), addr + sizeof(uint64_t), sizeof(uint64_t));

						Utils::Crypto::HashCombine(seed, ankerl::unordered_dense::hash<uint64_t>{}(hi));
						Utils::Crypto::HashCombine(seed, ankerl::unordered_dense::hash<uint64_t>{}(lo));
						Utils::Crypto::HashCombine(
						  seed, ankerl::unordered_dense::hash<uint16_t>{}(remoteIn6->sin6_port));

						break;
					}

					default:;
				}

				return seed;
			}

			case RTC::TransportTypes::Protocol::TCP:
			{
				// For TCP the connection pointer is enough.
				return seed;
			}

				NO_DEFAULT();
		}
	}

	/* Instance methods. */

	TransportTuple::TransportTuple(
	  RTC::UdpSocket* udpSocket, const sockaddr* udpRemoteAddr, std::string_view statsId)
	  : statsId(statsId),
	    udpSocket(udpSocket),
	    udpRemoteAddr(const_cast<sockaddr*>(udpRemoteAddr)),
	    protocol(RTC::TransportTypes::Protocol::UDP),
	    tupleKey(RTC::TransportTypes::Protocol::UDP, udpSocket, udpRemoteAddr)
	{
		MS_TRACE();
	}

	TransportTuple::TransportTuple(RTC::TcpConnection* tcpConnection, std::string_view statsId)
	  : statsId(statsId),
	    tcpConnection(tcpConnection),
	    protocol(RTC::TransportTypes::Protocol::TCP),
	    tupleKey(RTC::TransportTypes::Protocol::TCP, tcpConnection, nullptr)
	{
		MS_TRACE();
	}

	TransportTuple::TransportTuple(const TransportTuple* tuple, std::string_view statsId)
	  : statsId(statsId),
	    udpSocket(tuple->udpSocket),
	    udpRemoteAddr(tuple->udpRemoteAddr),
	    tcpConnection(tuple->tcpConnection),
	    protocol(tuple->protocol)
	{
		MS_TRACE();

		if (this->protocol == RTC::TransportTypes::Protocol::UDP)
		{
			StoreUdpRemoteAddress();
		}
		else
		{
			this->tupleKey = TupleKey(this->protocol, this->tcpConnection, nullptr);
		}
	}

	void TransportTuple::Dump(int indentation) const
	{
		MS_TRACE();

		MS_DUMP_CLEAN(indentation, "<TransportTuple>");

		int family;
		std::string ip;
		uint16_t port;

		Utils::IP::GetAddressInfo(GetLocalAddress(), family, ip, port);

		MS_DUMP_CLEAN(indentation, "  localIp: %s", ip.c_str());
		MS_DUMP_CLEAN(indentation, "  localPort: %" PRIu16, port);

		Utils::IP::GetAddressInfo(GetRemoteAddress(), family, ip, port);

		MS_DUMP_CLEAN(indentation, "  remoteIp: %s", ip.c_str());
		MS_DUMP_CLEAN(indentation, "  remotePort: %" PRIu16, port);

		switch (GetProtocol())
		{
			case RTC::TransportTypes::Protocol::UDP:
			{
				MS_DUMP_CLEAN(indentation, "  protocol: udp");

				break;
			}

			case RTC::TransportTypes::Protocol::TCP:
			{
				MS_DUMP_CLEAN(indentation, "  protocol: tcp");

				break;
			}
		}

		MS_DUMP_CLEAN(indentation, "</TransportTuple>");
	}

	flatbuffers::Offset<FBS::RTC::TransportTuple> TransportTuple::FillBuffer(
	  flatbuffers::FlatBufferBuilder& builder) const
	{
		MS_TRACE();

		int family;
		std::string localIp;
		uint16_t localPort;

		Utils::IP::GetAddressInfo(GetLocalAddress(), family, localIp, localPort);

		std::string remoteIp;
		uint16_t remotePort;

		Utils::IP::GetAddressInfo(GetRemoteAddress(), family, remoteIp, remotePort);

		const auto protocol               = FbsConversions::TransportProtocolToFbs(GetProtocol());
		const auto& localAnnouncedAddress = GetLocalAnnouncedAddress();

		return FBS::RTC::CreateTransportTupleDirect(
		  builder,
		  (localAnnouncedAddress.empty() ? localIp : localAnnouncedAddress).c_str(),
		  localPort,
		  remoteIp.c_str(),
		  remotePort,
		  protocol);
	}

	void TransportTuple::FillBufferStats(
	  flatbuffers::FlatBufferBuilder& builder,
	  RTC::StatsCollector& statsCollector,
	  int64_t timestamp,
	  const std::string& transportStatsId,
	  std::optional<bool> rtcp) const
	{
		MS_TRACE();

		int family;
		std::string localIp;
		uint16_t localPort;

		Utils::IP::GetAddressInfo(GetLocalAddress(), family, localIp, localPort);

		std::string remoteIp;
		uint16_t remotePort;

		Utils::IP::GetAddressInfo(GetRemoteAddress(), family, remoteIp, remotePort);

		const auto& localAnnouncedAddress = GetLocalAnnouncedAddress();

		const auto statsOffset = FBS::RTC::CreateTransportTupleStatsDirect(
		  builder,
		  /*id*/
		  this->statsId.c_str(),
		  /*timestamp*/
		  timestamp,
		  /*transportId*/
		  transportStatsId.c_str(),
		  /*localAddress*/
		  (localAnnouncedAddress.empty() ? localIp : localAnnouncedAddress).c_str(),
		  /*localPort*/
		  localPort,
		  /*remoteIp*/
		  remoteIp.c_str(),
		  /*remotePort*/
		  remotePort,
		  /*protocol*/
		  FbsConversions::TransportProtocolToFbs(GetProtocol()),
		  /*rtcp*/
		  rtcp);

		statsCollector.Add(
		  builder, FBS::RTC::StatsCollectorStatsData::TransportTupleStats, statsOffset.Union());
	}

	void TransportTuple::CloseTcpConnection()
	{
		MS_TRACE();

		if (this->protocol == RTC::TransportTypes::Protocol::UDP)
		{
			MS_ABORT("cannot delete a UDP socket");
		}

		this->tcpConnection->TriggerClose();
	}

	void TransportTuple::ValidateTcpConnection()
	{
		MS_TRACE();

		if (this->protocol == RTC::TransportTypes::Protocol::UDP)
		{
			MS_ABORT("cannot validate a UDP socket");
		}

		this->tcpConnection->Validate();
	}

	bool TransportTuple::Compare(const TransportTuple* tuple) const
	{
		MS_TRACE();

		if (this->protocol != tuple->protocol)
		{
			return false;
		}

		switch (this->protocol)
		{
			case RTC::TransportTypes::Protocol::UDP:
			{
				return (
				  this->udpSocket == tuple->udpSocket &&
				  Utils::IP::CompareAddresses(this->udpRemoteAddr, tuple->udpRemoteAddr));
			}

			case RTC::TransportTypes::Protocol::TCP:
			{
				return (this->tcpConnection == tuple->tcpConnection);
			}
		}

		return true;
	}

	void TransportTuple::Send(const uint8_t* data, size_t len, onSendCallback cb) const
	{
		MS_TRACE();

		if (this->protocol == RTC::TransportTypes::Protocol::UDP)
		{
			this->udpSocket->Send(data, len, this->udpRemoteAddr, std::move(cb));
		}
		else
		{
			this->tcpConnection->Send(data, len, std::move(cb));
		}
	}

	void TransportTuple::StoreUdpRemoteAddress()
	{
		MS_TRACE();

		// Clone the given address into our address storage and make the sockaddr
		// pointer point to it.
		this->udpRemoteAddrStorage = Utils::IP::CopyAddress(this->udpRemoteAddr);
		this->udpRemoteAddr = reinterpret_cast<sockaddr*>(std::addressof(this->udpRemoteAddrStorage));
		this->tupleKey      = TupleKey(this->protocol, this->udpSocket, this->udpRemoteAddr);
	}
} // namespace RTC
