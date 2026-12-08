#define MS_CLASS "RTC::RTP::RtpRtxParameters"
// #define MS_LOG_DEV_LEVEL 3

#include "Logger.hpp"
#include "RTC/RTP/rtpDictionaries.hpp"

namespace RTC
{
	namespace RTP
	{
		/* Instance methods. */

		RtpRtxParameters::RtpRtxParameters(const FBS::RtpParameters::Rtx* data) : ssrc(data->ssrc())
		{
			MS_TRACE();
		}

		flatbuffers::Offset<FBS::RtpParameters::Rtx> RtpRtxParameters::FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder) const
		{
			MS_TRACE();

			return FBS::RtpParameters::CreateRtx(builder, this->ssrc);
		}
	} // namespace RTP
} // namespace RTC
