#ifndef MS_RTC_DATA_CONSUMER_TYPES_HPP
#define MS_RTC_DATA_CONSUMER_TYPES_HPP

#include "common.hpp"

namespace RTC
{
	namespace DataConsumerTypes
	{
		enum class Type : uint8_t
		{
			SCTP = 0,
			DIRECT
		};
	} // namespace DataConsumerTypes
} // namespace RTC

#endif
