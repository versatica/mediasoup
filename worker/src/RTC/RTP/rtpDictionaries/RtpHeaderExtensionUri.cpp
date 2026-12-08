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
		  FBS::RtpParameters::RtpHeaderExtensionUri uri)
		{
			MS_TRACE();

			switch (uri)
			{
				case FBS::RtpParameters::RtpHeaderExtensionUri::Mid:
				{
					return RtpHeaderExtensionUri::Type::MID;
				}

				case FBS::RtpParameters::RtpHeaderExtensionUri::RtpStreamId:
				{
					return RtpHeaderExtensionUri::Type::RTP_STREAM_ID;
				}

				case FBS::RtpParameters::RtpHeaderExtensionUri::RepairRtpStreamId:
				{
					return RtpHeaderExtensionUri::Type::REPAIRED_RTP_STREAM_ID;
				}

				case FBS::RtpParameters::RtpHeaderExtensionUri::AbsSendTime:
				{
					return RtpHeaderExtensionUri::Type::ABS_SEND_TIME;
				}

				case FBS::RtpParameters::RtpHeaderExtensionUri::TransportWideCcDraft01:
				{
					return RtpHeaderExtensionUri::Type::TRANSPORT_WIDE_CC_01;
				}

				case FBS::RtpParameters::RtpHeaderExtensionUri::SsrcAudioLevel:
				{
					return RtpHeaderExtensionUri::Type::SSRC_AUDIO_LEVEL;
				}

				case FBS::RtpParameters::RtpHeaderExtensionUri::VideoOrientation:
				{
					return RtpHeaderExtensionUri::Type::VIDEO_ORIENTATION;
				}

				case FBS::RtpParameters::RtpHeaderExtensionUri::PlayoutDelay:
				{
					return RtpHeaderExtensionUri::Type::PLAYOUT_DELAY;
				}

				case FBS::RtpParameters::RtpHeaderExtensionUri::AbsCaptureTime:
				{
					return RtpHeaderExtensionUri::Type::ABS_CAPTURE_TIME;
				}

				case FBS::RtpParameters::RtpHeaderExtensionUri::DependencyDescriptor:
				{
					return RtpHeaderExtensionUri::Type::DEPENDENCY_DESCRIPTOR;
				}

				case FBS::RtpParameters::RtpHeaderExtensionUri::MediasoupPacketId:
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

		FBS::RtpParameters::RtpHeaderExtensionUri RtpHeaderExtensionUri::TypeToFbs(
		  RtpHeaderExtensionUri::Type uri)
		{
			MS_TRACE();

			switch (uri)
			{
				case RtpHeaderExtensionUri::Type::MID:
				{
					return FBS::RtpParameters::RtpHeaderExtensionUri::Mid;
				}

				case RtpHeaderExtensionUri::Type::RTP_STREAM_ID:
				{
					return FBS::RtpParameters::RtpHeaderExtensionUri::RtpStreamId;
				}

				case RtpHeaderExtensionUri::Type::REPAIRED_RTP_STREAM_ID:
				{
					return FBS::RtpParameters::RtpHeaderExtensionUri::RepairRtpStreamId;
				}

				case RtpHeaderExtensionUri::Type::ABS_SEND_TIME:
				{
					return FBS::RtpParameters::RtpHeaderExtensionUri::AbsSendTime;
				}

				case RtpHeaderExtensionUri::Type::TRANSPORT_WIDE_CC_01:
				{
					return FBS::RtpParameters::RtpHeaderExtensionUri::TransportWideCcDraft01;
				}

				case RtpHeaderExtensionUri::Type::SSRC_AUDIO_LEVEL:
				{
					return FBS::RtpParameters::RtpHeaderExtensionUri::SsrcAudioLevel;
				}

				case RtpHeaderExtensionUri::Type::DEPENDENCY_DESCRIPTOR:
				{
					return FBS::RtpParameters::RtpHeaderExtensionUri::DependencyDescriptor;
				}

				case RtpHeaderExtensionUri::Type::VIDEO_ORIENTATION:
				{
					return FBS::RtpParameters::RtpHeaderExtensionUri::VideoOrientation;
				}

				case RtpHeaderExtensionUri::Type::ABS_CAPTURE_TIME:
				{
					return FBS::RtpParameters::RtpHeaderExtensionUri::AbsCaptureTime;
				}

				case RtpHeaderExtensionUri::Type::PLAYOUT_DELAY:
				{
					return FBS::RtpParameters::RtpHeaderExtensionUri::PlayoutDelay;
				}

				case RtpHeaderExtensionUri::Type::MEDIASOUP_PACKET_ID:
				{
					return FBS::RtpParameters::RtpHeaderExtensionUri::MediasoupPacketId;
				}

					NO_DEFAULT();
			}
		}
	} // namespace RTP
} // namespace RTC
