#define MS_CLASS "RTC::ConsumerTypes"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/ConsumerTypes.hpp"
#include "Logger.hpp"

namespace RTC
{
	namespace ConsumerTypes
	{
		/* VideoLayers instance methods. */

		bool VideoLayers::operator==(const VideoLayers& other) const
		{
			MS_TRACE();

			return this->spatial == other.spatial && this->temporal == other.temporal;
		}

		void VideoLayers::Reset()
		{
			MS_TRACE();

			this->spatial  = -1;
			this->temporal = -1;
		}
	} // namespace ConsumerTypes
} // namespace RTC
