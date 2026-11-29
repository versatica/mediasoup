#ifndef MS_RTC_ICE_ICE_CANDIDATE_HPP
#define MS_RTC_ICE_ICE_CANDIDATE_HPP

#include "common.hpp"
#include "RTC/TcpServer.hpp"
#include "RTC/TransportTuple.hpp"
#include "RTC/UdpSocket.hpp"
#include <FBS/webRtcTransport.h>
#include <flatbuffers/flatbuffers.h>
#include <string>

namespace RTC
{
	namespace ICE
	{
		class IceCandidate
		{
		private:
			using Protocol = TransportTuple::Protocol;

		public:
			enum class CandidateType : uint8_t
			{
				HOST = 1
			};

		public:
			enum class TcpCandidateType : uint8_t
			{
				PASSIVE = 1
			};

		public:
			static CandidateType CandidateTypeFromFbs(FBS::WebRtcTransport::IceCandidateType type);
			static FBS::WebRtcTransport::IceCandidateType CandidateTypeToFbs(CandidateType type);
			static TcpCandidateType TcpCandidateTypeFromFbs(FBS::WebRtcTransport::IceCandidateTcpType type);
			static FBS::WebRtcTransport::IceCandidateTcpType TcpCandidateTypeToFbs(TcpCandidateType type);

		public:
			IceCandidate(const RTC::UdpSocket* udpSocket, uint32_t priority);

			IceCandidate(
			  const RTC::UdpSocket* udpSocket, uint32_t priority, const std::string& announcedAddress);

			IceCandidate(const RTC::TcpServer* tcpServer, uint32_t priority);

			IceCandidate(
			  const RTC::TcpServer* tcpServer, uint32_t priority, const std::string& announcedAddress);

			flatbuffers::Offset<FBS::WebRtcTransport::IceCandidate> FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) const;

		private:
			// Others.
			const std::string foundation;
			const uint32_t priority;
			const std::string address;
			const Protocol protocol;
			const uint16_t port;
			const CandidateType type{ CandidateType::HOST };
			const TcpCandidateType tcpType{ TcpCandidateType::PASSIVE };
		};
	} // namespace ICE
} // namespace RTC

#endif
