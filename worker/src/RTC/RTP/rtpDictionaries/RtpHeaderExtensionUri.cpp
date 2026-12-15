#define MS_CLASS "RTC::RTP::RtpHeaderExtensionUri"
// #define MS_LOG_DEV_LEVEL 3

#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "RTC/RTP/rtpDictionaries.hpp"

namespace RTC
{
	namespace RTP
	{
		/* Class methods. */

		RtpHeaderExtensionUri::Type RtpHeaderExtensionUri::TypeFromFbs(
		  FBS::RTC::RTP::RtpHeaderExtensionUriType uri)
		{
			MS_TRACE();

			switch (uri)
			{
				case FBS::RTC::RTP::RtpHeaderExtensionUriType::MID:
				{
					return RtpHeaderExtensionUri::Type::MID;
				}

				case FBS::RTC::RTP::RtpHeaderExtensionUriType::RTP_STREAM_ID:
				{
					return RtpHeaderExtensionUri::Type::RTP_STREAM_ID;
				}

				case FBS::RTC::RTP::RtpHeaderExtensionUriType::REPAIRED_RTP_STREAM_ID:
				{
					return RtpHeaderExtensionUri::Type::REPAIRED_RTP_STREAM_ID;
				}

				case FBS::RTC::RTP::RtpHeaderExtensionUriType::ABS_SEND_TIME:
				{
					return RtpHeaderExtensionUri::Type::ABS_SEND_TIME;
				}

				case FBS::RTC::RTP::RtpHeaderExtensionUriType::TRANSPORT_WIDE_CC_01:
				{
					return RtpHeaderExtensionUri::Type::TRANSPORT_WIDE_CC_01;
				}

				case FBS::RTC::RTP::RtpHeaderExtensionUriType::SSRC_AUDIO_LEVEL:
				{
					return RtpHeaderExtensionUri::Type::SSRC_AUDIO_LEVEL;
				}

				case FBS::RTC::RTP::RtpHeaderExtensionUriType::VIDEO_ORIENTATION:
				{
					return RtpHeaderExtensionUri::Type::VIDEO_ORIENTATION;
				}

				case FBS::RTC::RTP::RtpHeaderExtensionUriType::PLAYOUT_DELAY:
				{
					return RtpHeaderExtensionUri::Type::PLAYOUT_DELAY;
				}

				case FBS::RTC::RTP::RtpHeaderExtensionUriType::ABS_CAPTURE_TIME:
				{
					return RtpHeaderExtensionUri::Type::ABS_CAPTURE_TIME;
				}

				case FBS::RTC::RTP::RtpHeaderExtensionUriType::DEPENDENCY_DESCRIPTOR:
				{
					return RtpHeaderExtensionUri::Type::DEPENDENCY_DESCRIPTOR;
				}

				case FBS::RTC::RTP::RtpHeaderExtensionUriType::MEDIASOUP_PACKET_ID:
				{
					return RtpHeaderExtensionUri::Type::MEDIASOUP_PACKET_ID;
				}

				default:
				{
					MS_THROW_TYPE_ERROR(
					  "invalid RTP header extension URI [value:%" PRIu8 "]", static_cast<uint8_t>(uri));
				}
			}
		}

		FBS::RTC::RTP::RtpHeaderExtensionUriType RtpHeaderExtensionUri::TypeToFbs(
		  RtpHeaderExtensionUri::Type uri)
		{
			MS_TRACE();

			switch (uri)
			{
				case RtpHeaderExtensionUri::Type::MID:
				{
					return FBS::RTC::RTP::RtpHeaderExtensionUriType::MID;
				}

				case RtpHeaderExtensionUri::Type::RTP_STREAM_ID:
				{
					return FBS::RTC::RTP::RtpHeaderExtensionUriType::RTP_STREAM_ID;
				}

				case RtpHeaderExtensionUri::Type::REPAIRED_RTP_STREAM_ID:
				{
					return FBS::RTC::RTP::RtpHeaderExtensionUriType::REPAIRED_RTP_STREAM_ID;
				}

				case RtpHeaderExtensionUri::Type::ABS_SEND_TIME:
				{
					return FBS::RTC::RTP::RtpHeaderExtensionUriType::ABS_SEND_TIME;
				}

				case RtpHeaderExtensionUri::Type::TRANSPORT_WIDE_CC_01:
				{
					return FBS::RTC::RTP::RtpHeaderExtensionUriType::TRANSPORT_WIDE_CC_01;
				}

				case RtpHeaderExtensionUri::Type::SSRC_AUDIO_LEVEL:
				{
					return FBS::RTC::RTP::RtpHeaderExtensionUriType::SSRC_AUDIO_LEVEL;
				}

				case RtpHeaderExtensionUri::Type::DEPENDENCY_DESCRIPTOR:
				{
					return FBS::RTC::RTP::RtpHeaderExtensionUriType::DEPENDENCY_DESCRIPTOR;
				}

				case RtpHeaderExtensionUri::Type::VIDEO_ORIENTATION:
				{
					return FBS::RTC::RTP::RtpHeaderExtensionUriType::VIDEO_ORIENTATION;
				}

				case RtpHeaderExtensionUri::Type::ABS_CAPTURE_TIME:
				{
					return FBS::RTC::RTP::RtpHeaderExtensionUriType::ABS_CAPTURE_TIME;
				}

				case RtpHeaderExtensionUri::Type::PLAYOUT_DELAY:
				{
					return FBS::RTC::RTP::RtpHeaderExtensionUriType::PLAYOUT_DELAY;
				}

				case RtpHeaderExtensionUri::Type::MEDIASOUP_PACKET_ID:
				{
					return FBS::RTC::RTP::RtpHeaderExtensionUriType::MEDIASOUP_PACKET_ID;
				}

					NO_DEFAULT();
			}
		}
	} // namespace RTP
} // namespace RTC
