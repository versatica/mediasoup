#define MS_CLASS "RTC::ICE::IceCandidate"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/ICE/IceCandidate.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"

namespace RTC
{
	namespace ICE
	{
		/* Class methods. */

		IceCandidate::CandidateType IceCandidate::CandidateTypeFromFbs(FBS::RTC::ICE::IceCandidateType type)
		{
			MS_TRACE();

			// NOTE: We want a switch here, as in every other enum conversion.
			// NOLINTNEXTLINE(readability-trivial-switch)
			switch (type)
			{
				case FBS::RTC::ICE::IceCandidateType::HOST:
				{
					return IceCandidate::CandidateType::HOST;
				}

				default:
				{
					MS_THROW_TYPE_ERROR(
					  "invalid ICE candidate type [value:%" PRIu8 "]", static_cast<uint8_t>(type));
				}
			}
		}

		FBS::RTC::ICE::IceCandidateType IceCandidate::CandidateTypeToFbs(IceCandidate::CandidateType type)
		{
			MS_TRACE();

			// NOTE: We want a switch here, as in every other enum conversion.
			// NOLINTNEXTLINE(readability-trivial-switch)
			switch (type)
			{
				case IceCandidate::CandidateType::HOST:
				{
					return FBS::RTC::ICE::IceCandidateType::HOST;
				}

					NO_DEFAULT();
			}
		}

		IceCandidate::TcpCandidateType IceCandidate::TcpCandidateTypeFromFbs(
		  FBS::RTC::ICE::IceCandidateTcpType type)
		{
			MS_TRACE();

			// NOTE: We want a switch here, as in every other enum conversion.
			// NOLINTNEXTLINE(readability-trivial-switch)
			switch (type)
			{
				case FBS::RTC::ICE::IceCandidateTcpType::PASSIVE:
				{
					return IceCandidate::TcpCandidateType::PASSIVE;
				}

				default:
				{
					MS_THROW_TYPE_ERROR(
					  "invalid ICE candidate TCP type [value:%" PRIu8 "]", static_cast<uint8_t>(type));
				}
			}
		}

		FBS::RTC::ICE::IceCandidateTcpType IceCandidate::TcpCandidateTypeToFbs(
		  IceCandidate::TcpCandidateType type)
		{
			MS_TRACE();

			// NOTE: We want a switch here, as in every other enum conversion.
			// NOLINTNEXTLINE(readability-trivial-switch)
			switch (type)
			{
				case IceCandidate::TcpCandidateType::PASSIVE:
				{
					return FBS::RTC::ICE::IceCandidateTcpType::PASSIVE;
				}

					NO_DEFAULT();
			}
		}

		/* Instance methods. */

		IceCandidate::IceCandidate(const RTC::UdpSocket* udpSocket, uint32_t priority)
		  : foundation("udpcandidate"),
		    priority(priority),
		    address(udpSocket->GetLocalIp()),
		    protocol(Protocol::UDP),
		    port(udpSocket->GetLocalPort())
		{
			MS_TRACE();
		}

		IceCandidate::IceCandidate(
		  const RTC::UdpSocket* udpSocket, uint32_t priority, const std::string& announcedAddress)
		  : foundation("udpcandidate"),
		    priority(priority),
		    address(announcedAddress),
		    protocol(Protocol::UDP),
		    port(udpSocket->GetLocalPort())
		{
			MS_TRACE();
		}

		IceCandidate::IceCandidate(const RTC::TcpServer* tcpServer, uint32_t priority)
		  : foundation("tcpcandidate"),
		    priority(priority),
		    address(tcpServer->GetLocalIp()),
		    protocol(Protocol::TCP),
		    port(tcpServer->GetLocalPort())
		{
			MS_TRACE();
		}

		IceCandidate::IceCandidate(
		  const RTC::TcpServer* tcpServer, uint32_t priority, const std::string& announcedAddress)
		  : foundation("tcpcandidate"),
		    priority(priority),
		    address(announcedAddress),
		    protocol(Protocol::TCP),
		    port(tcpServer->GetLocalPort())
		{
			MS_TRACE();
		}

		flatbuffers::Offset<FBS::RTC::ICE::IceCandidate> IceCandidate::FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder) const
		{
			MS_TRACE();

			const auto protocol = TransportTuple::ProtocolToFbs(this->protocol);
			const auto type     = CandidateTypeToFbs(this->type);

			flatbuffers::Optional<FBS::RTC::ICE::IceCandidateTcpType> tcpType;

			if (this->protocol == Protocol::TCP)
			{
				tcpType.emplace(TcpCandidateTypeToFbs(this->tcpType));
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
