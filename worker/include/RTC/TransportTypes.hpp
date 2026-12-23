#ifndef MS_RTC_TRANSPORT_TYPES_HPP
#define MS_RTC_TRANSPORT_TYPES_HPP

#include "common.hpp"
#include <string>

namespace RTC
{
	namespace TransportTypes
	{
		enum class Protocol : uint8_t
		{
			UDP = 1,
			TCP = 2
		};

		struct PortRange
		{
			uint16_t min{ 0 };
			uint16_t max{ 0 };
		};

		struct SocketFlags
		{
			bool ipv6Only{ false };
			bool udpReusePort{ false };
		};

		struct ListenInfo
		{
			Protocol protocol{ Protocol::UDP };
			std::string ip;
			std::string announcedAddress;
			bool exposeInternalIp{ false };
			uint16_t port{ 0 };
			PortRange portRange;
			SocketFlags flags;
			uint32_t sendBufferSize{ 0 };
			uint32_t recvBufferSize{ 0 };
			uint32_t tcpValidationTimeoutMs{ 0 };
		};

		struct TraceEventTypes
		{
			bool probation{ false };
			bool bwe{ false };
		};
	} // namespace TransportTypes
} // namespace RTC

#endif
