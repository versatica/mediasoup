#define MS_CLASS "RTC::RTP::RtcpFeedback"
// #define MS_LOG_DEV_LEVEL 3

#include "Logger.hpp"
#include "RTC/RTP/rtpDictionaries.hpp"

namespace RTC
{
	namespace RTP
	{
		/* Instance methods. */

		RtcpFeedback::RtcpFeedback(const FBS::RtpParameters::RtcpFeedback* data)
		  : type(data->type()->str())
		{
			MS_TRACE();

			if (flatbuffers::IsFieldPresent(data, FBS::RtpParameters::RtcpFeedback::VT_PARAMETER))
			{
				this->parameter = data->parameter()->str();
			}
		}

		flatbuffers::Offset<FBS::RtpParameters::RtcpFeedback> RtcpFeedback::FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder) const
		{
			MS_TRACE();

			return FBS::RtpParameters::CreateRtcpFeedbackDirect(
			  builder, this->type.c_str(), this->parameter.empty() ? nullptr : this->parameter.c_str());
		}
	} // namespace RTP
} // namespace RTC
