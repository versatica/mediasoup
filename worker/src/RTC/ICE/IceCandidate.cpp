#define MS_CLASS "RTC::ICE::IceCandidate"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/ICE/IceCandidate.hpp"
#include "FbsConversions.hpp"
#include "Logger.hpp"

namespace RTC
{
	namespace ICE
	{
		/* Instance methods. */

		IceCandidate::IceCandidate(const RTC::UdpSocket* udpSocket, uint32_t priority)
		  : foundation("udpcandidate"),
		    priority(priority),
		    address(udpSocket->GetLocalIp()),
		    protocol(RTC::TransportTypes::Protocol::UDP),
		    port(udpSocket->GetLocalPort())
		{
			MS_TRACE();
		}

		IceCandidate::IceCandidate(
		  const RTC::UdpSocket* udpSocket, uint32_t priority, const std::string& announcedAddress)
		  : foundation("udpcandidate"),
		    priority(priority),
		    address(announcedAddress),
		    protocol(RTC::TransportTypes::Protocol::UDP),
		    port(udpSocket->GetLocalPort())
		{
			MS_TRACE();
		}

		IceCandidate::IceCandidate(const RTC::TcpServer* tcpServer, uint32_t priority)
		  : foundation("tcpcandidate"),
		    priority(priority),
		    address(tcpServer->GetLocalIp()),
		    protocol(RTC::TransportTypes::Protocol::TCP),
		    port(tcpServer->GetLocalPort())
		{
			MS_TRACE();
		}

		IceCandidate::IceCandidate(
		  const RTC::TcpServer* tcpServer, uint32_t priority, const std::string& announcedAddress)
		  : foundation("tcpcandidate"),
		    priority(priority),
		    address(announcedAddress),
		    protocol(RTC::TransportTypes::Protocol::TCP),
		    port(tcpServer->GetLocalPort())
		{
			MS_TRACE();
		}

		flatbuffers::Offset<FBS::RTC::ICE::IceCandidate> IceCandidate::FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder) const
		{
			MS_TRACE();

			const auto protocol = FbsConversions::TransportProtocolToFbs(this->protocol);
			const auto type     = FbsConversions::IceCandidateTypeToFbs(this->type);

			flatbuffers::Optional<FBS::RTC::ICE::Types::IceCandidateTcpType> tcpType;

			if (this->protocol == RTC::TransportTypes::Protocol::TCP)
			{
				tcpType.emplace(FbsConversions::IceCandidateTcpTypeToFbs(this->tcpType));
			}

			return FBS::RTC::ICE::CreateIceCandidateDirect(
			  builder,
			  // foundation.
			  this->foundation.c_str(),
			  // priority.
			  this->priority,
			  // address.
			  this->address.c_str(),
			  // protocol.
			  protocol,
			  // port.
			  this->port,
			  // type.
			  type,
			  // tcpType.
			  tcpType);
		}
	} // namespace ICE
} // namespace RTC
