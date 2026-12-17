#ifndef MS_RTC_ICE_ICE_CANDIDATE_HPP
#define MS_RTC_ICE_ICE_CANDIDATE_HPP

#include "common.hpp"
#include "RTC/ICE/IceTypes.hpp"
#include "RTC/TcpServer.hpp"
#include "RTC/TransportTypes.hpp"
#include "RTC/UdpSocket.hpp"
#include <FBS/RTC/ICE/IceCandidate.h>
#include <flatbuffers/flatbuffers.h>
#include <string>

namespace RTC
{
	namespace ICE
	{
		class IceCandidate
		{
		public:
			IceCandidate(const RTC::UdpSocket* udpSocket, uint32_t priority);

			IceCandidate(
			  const RTC::UdpSocket* udpSocket, uint32_t priority, const std::string& announcedAddress);

			IceCandidate(const RTC::TcpServer* tcpServer, uint32_t priority);

			IceCandidate(
			  const RTC::TcpServer* tcpServer, uint32_t priority, const std::string& announcedAddress);

			flatbuffers::Offset<FBS::RTC::ICE::IceCandidate> FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) const;

		private:
			const std::string foundation;
			const uint32_t priority;
			const std::string address;
			const RTC::TransportTypes::Protocol protocol;
			const uint16_t port;
			const Types::IceCandidateType type{ Types::IceCandidateType::HOST };
			const Types::IceCandidateTcpType tcpType{ Types::IceCandidateTcpType::PASSIVE };
		};
	} // namespace ICE
} // namespace RTC

#endif
