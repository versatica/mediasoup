#ifndef MS_RTC_CONSUMER_TYPES_HPP
#define MS_RTC_CONSUMER_TYPES_HPP

#include "common.hpp"

namespace RTC
{
	namespace ConsumerTypes
	{
		/**
		 * Spatial and temporal layers of a video stream.
		 */
		struct VideoLayers
		{
			bool operator==(const VideoLayers& other) const
			{
				return this->spatial == other.spatial && this->temporal == other.temporal;
			}

			/**
			 * Sets both layers to -1.
			 */
			void Reset();

			/**
			 * Spatial layer, -1 if none.
			 */
			int16_t spatial{ -1 };
			/**
			 * Temporal layer, -1 if none.
			 */
			int16_t temporal{ -1 };
		};

		struct TraceEventTypes
		{
			bool rtp{ false };
			bool keyframe{ false };
			bool nack{ false };
			bool pli{ false };
			bool fir{ false };
		};
	} // namespace ConsumerTypes
} // namespace RTC

#endif
