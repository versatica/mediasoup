#ifndef MS_RTC_SCTP_DICTIONARIES_HPP
#define MS_RTC_SCTP_DICTIONARIES_HPP

#include "common.hpp"
#include <FBS/RTC/SCTP/sctpDictionaries.h>

namespace RTC
{
	namespace SCTP
	{
		class SctpStreamParameters
		{
		public:
			SctpStreamParameters() = default;

			explicit SctpStreamParameters(const FBS::RTC::SCTP::SctpStreamParameters* data);

			flatbuffers::Offset<FBS::RTC::SCTP::SctpStreamParameters> FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) const;

		public:
			uint16_t streamId{ 0 };
			bool ordered{ true };
			std::optional<uint16_t> maxPacketLifeTime;
			std::optional<uint16_t> maxRetransmits;
		};
	} // namespace SCTP
} // namespace RTC

#endif
