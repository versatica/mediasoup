#define MS_CLASS "RTC::RTP::RtpRateCalculator"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/RTP/RtpRateCalculator.hpp"
#include "Logger.hpp"

namespace RTC
{
	namespace RTP
	{
		/* Instance methods. */

		void RtpRateCalculator::Update(const RTC::RTP::Packet* packet, size_t trailerLength)
		{
			MS_TRACE();

			this->packets++;

			if (!this->ignorePaddingOnlyPackets || packet->GetPayloadLength() > 0)
			{
				this->rate.Update(packet->GetLength() + trailerLength, this->shared->GetTimeMs());
			}
		}
	} // namespace RTP
} // namespace RTC
