#ifndef MS_RTC_PRODUCER_TYPES_HPP
#define MS_RTC_PRODUCER_TYPES_HPP

#include "common.hpp"

namespace RTC
{
	namespace ProducerTypes
	{
		struct TraceEventTypes
		{
			bool rtp{ false };
			bool keyframe{ false };
			bool nack{ false };
			bool pli{ false };
			bool fir{ false };
			bool sr{ false };
		};
	} // namespace ProducerTypes
} // namespace RTC

#endif
