#ifndef MS_RTC_DATA_PRODUCER_TYPES_HPP
#define MS_RTC_DATA_PRODUCER_TYPES_HPP

#include "common.hpp"

namespace RTC
{
	namespace DataProducerTypes
	{
		enum class Type : uint8_t
		{
			SCTP = 0,
			DIRECT
		};
	} // namespace DataProducerTypes
} // namespace RTC

#endif
