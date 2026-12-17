#define MS_CLASS "RTC::RTCP::AnyPayloadSpecificFeedbackPacket"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/RTCP/packet/AnyPayloadSpecificFeedbackPacket.hpp"
#include "Logger.hpp"

namespace RTC
{
	namespace RTCP
	{
		/* Instance methods. */

		AnyPayloadSpecificFeedbackPacket::AnyPayloadSpecificFeedbackPacket(uint8_t* buffer, size_t bufferLength)
		  : AnyFeedbackPacket(buffer, bufferLength)
		{
			MS_TRACE();
		}
	} // namespace RTCP
} // namespace RTC
