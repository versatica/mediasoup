#ifndef MS_RTC_PORT_MANAGER_HPP
#define MS_RTC_PORT_MANAGER_HPP

#include "common.hpp"
#include "RTC/TransportTypes.hpp"
#include "Utils.hpp"
#include <uv.h>
#include <ankerl/unordered_dense.h>
#include <ostream>
#include <string>
#include <vector>

namespace RTC
{
	class PortManager
	{
	public:
		enum class Protocol : uint8_t
		{
			UDP = 1,
			TCP
		};

	public:
		/**
		 * Opaque-ish key identifying one (protocol, bind address, port range)
		 * tuple. Issued by `Bind*()` and consumed by `Unbind()`. Callers store it as
		 * an opaque token. Equality and hashing are exact-tuple based, so distinct
		 * tuples never collide regardless of how close their numeric
		 * representations are.
		 */
		class PortRangeKey
		{
		private:
			friend class PortManager;
			friend struct PortRangeKeyHash;

		public:
			PortRangeKey() = default;

			PortRangeKey(
			  Protocol protocol, const sockaddr_storage& bindAddr, uint16_t minPort, uint16_t maxPort);

			bool operator==(const PortRangeKey& other) const noexcept;

			bool operator!=(const PortRangeKey& other) const noexcept
			{
				return !(*this == other);
			}

		public:
			Protocol GetProtocol() const
			{
				return this->protocol;
			}

			const sockaddr_storage& GetSockaddrStorage() const
			{
				return this->bindAddr;
			}

			uint16_t GetMinPort() const
			{
				return this->minPort;
			}

			uint16_t GetMaxPort() const
			{
				return this->maxPort;
			}

		private:
			Protocol protocol{ Protocol::UDP };
			sockaddr_storage bindAddr{};
			uint16_t minPort{ 0 };
			uint16_t maxPort{ 0 };
		};

	public:
		struct PortRangeKeyHash
		{
			/**
			 * Hash function. Uses `ankerl::unordered_dense` per-field hashes combined
			 * with the standard boost-style `hash_combine` seed mixer. We deliberately
			 * do NOT hash the raw `sockaddr_storage` bytes (padding is
			 * caller-controlled and would cause structurally-equal keys to hash
			 * differently). Instead we hash the same fields that `operator==`
			 * inspects.
			 */
			size_t operator()(const PortRangeKey& key) const noexcept;
		};

	private:
		struct PortRange
		{
			PortRange(uint16_t numPorts, uint16_t minPort) : ports(numPorts, false), minPort(minPort)
			{
			}

			std::vector<bool> ports;
			uint16_t minPort;
			uint16_t numUsedPorts{ 0 };
		};

	public:
		static void Dump(int indentation = 0);

		static uv_udp_t* BindUdp(std::string& ip, uint16_t port, const RTC::TransportTypes::SocketFlags& flags)
		{
			return reinterpret_cast<uv_udp_t*>(Bind(Protocol::UDP, ip, port, flags));
		}

		static uv_udp_t* BindUdp(
		  std::string& ip,
		  uint16_t minPort,
		  uint16_t maxPort,
		  const RTC::TransportTypes::SocketFlags& flags,
		  PortRangeKey& key)
		{
			return reinterpret_cast<uv_udp_t*>(Bind(Protocol::UDP, ip, minPort, maxPort, flags, key));
		}

		static uv_tcp_t* BindTcp(std::string& ip, uint16_t port, const RTC::TransportTypes::SocketFlags& flags)
		{
			return reinterpret_cast<uv_tcp_t*>(Bind(Protocol::TCP, ip, port, flags));
		}

		static uv_tcp_t* BindTcp(
		  std::string& ip,
		  uint16_t minPort,
		  uint16_t maxPort,
		  const RTC::TransportTypes::SocketFlags& flags,
		  PortRangeKey& key)
		{
			return reinterpret_cast<uv_tcp_t*>(Bind(Protocol::TCP, ip, minPort, maxPort, flags, key));
		}

		static void Unbind(const PortRangeKey& key, uint16_t port);

	private:
		static uv_handle_t* Bind(
		  Protocol protocol, std::string& ip, uint16_t port, const RTC::TransportTypes::SocketFlags& flags);

		static uv_handle_t* Bind(
		  Protocol protocol,
		  std::string& ip,
		  uint16_t minPort,
		  uint16_t maxPort,
		  const RTC::TransportTypes::SocketFlags& flags,
		  PortRangeKey& key);

		static PortRange& GetOrCreatePortRange(const PortRangeKey& key, uint16_t minPort, uint16_t maxPort);

		static uint8_t ConvertSocketFlags(
		  const RTC::TransportTypes::SocketFlags& flags, Protocol protocol, int family);

	private:
		static thread_local ankerl::unordered_dense::map<PortRangeKey, PortRange, PortRangeKeyHash> mapPortRanges;
	};

	/**
	 * For Catch2 to print it nicely.
	 */
	inline std::ostream& operator<<(std::ostream& os, const PortManager::PortRangeKey& k)
	{
		const std::string protocolStr = (k.GetProtocol() == PortManager::Protocol::UDP) ? "udp" : "tcp";

		int family;
		uint16_t port;
		std::string ip;

		Utils::IP::GetAddressInfo(
		  reinterpret_cast<const sockaddr*>(std::addressof(k.GetSockaddrStorage())), family, ip, port);

		return os << "{protocol:" << protocolStr << ", family:" << family << ", ip:" << ip
		          << ", minPort:" << k.GetMinPort() << ", maxPort:" << k.GetMaxPort() << "}";
	}
} // namespace RTC

#endif
