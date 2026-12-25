#include "common.hpp"
#include "RTC/PortManager.hpp"
#include "RTC/TransportTuple.hpp"
#include "RTC/TransportTypes.hpp"
#include "RTC/UdpSocket.hpp"
#include "mocks/include/MockShared.hpp"
#include <uv.h>
#include <catch2/catch_test_macros.hpp>
#include <stdexcept> // std::runtime_error
#include <string>

SCENARIO("TransportTuple", "[transporttuple]")
{
	class UdpSocketListener : public RTC::UdpSocket::Listener
	{
	public:
		void OnUdpSocketPacketReceived(
		  RTC::UdpSocket* /*socket*/,
		  const uint8_t* /*data*/,
		  size_t /*len*/,
		  size_t /*bufferLen*/,
		  const sockaddr* /*remoteAddr*/,
		  int64_t /*receivedAtUs*/) override
		{
		}
	};

	// NOTE: These outlive the sockets created below, which hold pointers to them.
	UdpSocketListener listener;
	mocks::MockShared shared(/*getTimeUs*/
	                         []() -> int64_t
	                         {
		                         return 1000 * 1000;
	                         });

	const auto makeUdpSocket =
	  [&listener,
		 &shared](std::string ip, uint16_t minPort, uint16_t maxPort) -> std::unique_ptr<RTC::UdpSocket>
	{
		const auto flags = RTC::TransportTypes::SocketFlags{ .ipv6Only = false, .udpReusePort = false };

		RTC::PortManager::PortRangeKey portRangeKey;

		return std::make_unique<RTC::UdpSocket>(
		  std::addressof(listener), std::addressof(shared), ip, "", minPort, maxPort, flags, portRangeKey);
	};

	const auto makeUdpSockAddr = [](int family, const std::string& ip, uint16_t port) -> sockaddr_storage
	{
		sockaddr_storage storage{};

		if (family == AF_INET)
		{
			auto* const addr = reinterpret_cast<sockaddr_in*>(std::addressof(storage));

			addr->sin_family = AF_INET;
			addr->sin_port   = htons(port);

			if (uv_inet_pton(AF_INET, ip.c_str(), std::addressof(addr->sin_addr)) != 0)
			{
				throw std::runtime_error("invalid IPv4 address");
			}
		}
		else if (family == AF_INET6)
		{
			auto* const addr6 = reinterpret_cast<sockaddr_in6*>(std::addressof(storage));

			addr6->sin6_family = AF_INET6;
			addr6->sin6_port   = htons(port);

			if (uv_inet_pton(AF_INET6, ip.c_str(), std::addressof(addr6->sin6_addr)) != 0)
			{
				throw std::runtime_error("invalid IPv6 address");
			}
		}
		else
		{
			throw std::runtime_error("invalid network family");
		}

		return storage;
	};

	// We can only make sure that if key1 == key2 then hash(key1) == hash(key2). The opposite is not
	// true since different keys may have the same hash.
	SECTION("2 tuples with same local and remote IP:port have the same hash")
	{
		const auto udpSocket      = makeUdpSocket("0.0.0.0", 10000, 50000);
		const auto udpRemoteAddr1 = makeUdpSockAddr(AF_INET, "1.2.3.4", 1234);
		const auto udpRemoteAddr2 = makeUdpSockAddr(AF_INET, "1.2.3.4", 1234);

		const RTC::TransportTuple udpTuple1(
		  udpSocket.get(), reinterpret_cast<const sockaddr*>(std::addressof(udpRemoteAddr1)));
		const RTC::TransportTuple udpTuple2(
		  udpSocket.get(), reinterpret_cast<const sockaddr*>(std::addressof(udpRemoteAddr2)));

		REQUIRE(
		  RTC::TransportTuple::TupleKeyHash{}(udpTuple1.GetTupleKey()) ==
		  RTC::TransportTuple::TupleKeyHash{}(udpTuple2.GetTupleKey()));
		REQUIRE(udpTuple1.GetTupleKey() == udpTuple2.GetTupleKey());
		REQUIRE(udpTuple1.Compare(std::addressof(udpTuple2)));
	}

	SECTION("2 tuples with same local IP:port, same remote IP and different remote port")
	{
		const auto udpSocket      = makeUdpSocket("0.0.0.0", 10000, 50000);
		const auto udpRemoteAddr1 = makeUdpSockAddr(AF_INET, "1.2.3.4", 10001);
		const auto udpRemoteAddr2 = makeUdpSockAddr(AF_INET, "1.2.3.4", 10002);

		const RTC::TransportTuple udpTuple1(
		  udpSocket.get(), reinterpret_cast<const sockaddr*>(std::addressof(udpRemoteAddr1)));
		const RTC::TransportTuple udpTuple2(
		  udpSocket.get(), reinterpret_cast<const sockaddr*>(std::addressof(udpRemoteAddr2)));

		REQUIRE(udpTuple1.GetTupleKey() != udpTuple2.GetTupleKey());
		REQUIRE(!udpTuple1.Compare(std::addressof(udpTuple2)));

		for (uint16_t remotePort{ 1 }; remotePort < 65535; ++remotePort)
		{
			// Skip if same port as the one in `udpRemoteAddr1`.
			if (remotePort == 10001)
			{
				continue;
			}

			const auto udpRemoteAddr3 = makeUdpSockAddr(AF_INET, "1.2.3.4", remotePort);

			const RTC::TransportTuple udpTuple3(
			  udpSocket.get(), reinterpret_cast<const sockaddr*>(std::addressof(udpRemoteAddr3)));

			REQUIRE(udpTuple1.GetTupleKey() != udpTuple3.GetTupleKey());
			REQUIRE(!udpTuple1.Compare(std::addressof(udpTuple3)));
		}
	}

	SECTION("2 tuples with same local IP:port, different remote IP and same remote port")
	{
		const auto udpSocket      = makeUdpSocket("0.0.0.0", 10000, 50000);
		const auto udpRemoteAddr1 = makeUdpSockAddr(AF_INET, "1.2.3.4", 10001);
		const auto udpRemoteAddr2 = makeUdpSockAddr(AF_INET, "1.2.3.5", 10001);

		const RTC::TransportTuple udpTuple1(
		  udpSocket.get(), reinterpret_cast<const sockaddr*>(std::addressof(udpRemoteAddr1)));
		const RTC::TransportTuple udpTuple2(
		  udpSocket.get(), reinterpret_cast<const sockaddr*>(std::addressof(udpRemoteAddr2)));

		REQUIRE(udpTuple1.GetTupleKey() != udpTuple2.GetTupleKey());
		REQUIRE(!udpTuple1.Compare(std::addressof(udpTuple2)));
	}

	SECTION("2 tuples with same remote IP:port, same local IP and different local port")
	{
		const auto udpSocket1     = makeUdpSocket("0.0.0.0", 10000, 20000);
		const auto udpSocket2     = makeUdpSocket("0.0.0.0", 30000, 40000);
		const auto udpRemoteAddr1 = makeUdpSockAddr(AF_INET, "5.4.3.2", 22222);
		const auto udpRemoteAddr2 = makeUdpSockAddr(AF_INET, "5.4.3.2", 22222);

		const RTC::TransportTuple udpTuple1(
		  udpSocket1.get(), reinterpret_cast<const sockaddr*>(std::addressof(udpRemoteAddr1)));
		const RTC::TransportTuple udpTuple2(
		  udpSocket2.get(), reinterpret_cast<const sockaddr*>(std::addressof(udpRemoteAddr2)));

		REQUIRE(udpTuple1.GetTupleKey() != udpTuple2.GetTupleKey());
		REQUIRE(!udpTuple1.Compare(std::addressof(udpTuple2)));
	}
}
