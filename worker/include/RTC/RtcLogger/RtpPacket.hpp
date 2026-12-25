#ifndef MS_RTC_RTC_LOGGER_RTP_PACKET_HPP
#define MS_RTC_RTC_LOGGER_RTP_PACKET_HPP

#include "common.hpp"
#include <string>
#include <string_view>

namespace RTC
{
	namespace RtcLogger
	{
		class RtpPacket
		{
		public:
			enum class DiscardReason : uint8_t
			{
				NONE = 0,
				PRODUCER_NOT_FOUND,
				RECV_RTP_STREAM_NOT_FOUND,
				RECV_RTP_STREAM_DISCARDED,
				RECV_RTP_RTX_STREAM_DISCARDED,
				CONSUMER_INACTIVE,
				INVALID_TARGET_LAYER,
				UNSUPPORTED_PAYLOAD_TYPE,
				NOT_A_KEYFRAME,
				EMPTY_PAYLOAD,
				SPATIAL_LAYER_MISMATCH,
				PACKET_PREVIOUS_TO_SPATIAL_LAYER_SWITCH,
				DROPPED_BY_CODEC,
				TOO_HIGH_TIMESTAMP_EXTRA_NEEDED,
				ALREADY_DROPPED_SEQ_NUMBER,
				SEND_RTP_STREAM_DISCARDED
			};

		public:
			static constexpr std::string_view DiscardReasonToString(DiscardReason discardReason)
			{
				switch (discardReason)
				{
					case DiscardReason::NONE:
					{
						return "None";
					}

					case DiscardReason::PRODUCER_NOT_FOUND:
					{
						return "ProducerNotFound";
					}

					case DiscardReason::RECV_RTP_STREAM_NOT_FOUND:
					{
						return "RecvRtpStreamNotFound";
					}

					case DiscardReason::RECV_RTP_STREAM_DISCARDED:
					{
						return "RecvRtpStreamDiscarded";
					}

					case DiscardReason::RECV_RTP_RTX_STREAM_DISCARDED:
					{
						return "RecvRtpRtxStreamDiscarded";
					}

					case DiscardReason::CONSUMER_INACTIVE:
					{
						return "ConsumerInactive";
					}

					case DiscardReason::INVALID_TARGET_LAYER:
					{
						return "InvalidTargetLayer";
					}

					case DiscardReason::UNSUPPORTED_PAYLOAD_TYPE:
					{
						return "UnsupportedPayloadType";
					}

					case DiscardReason::NOT_A_KEYFRAME:
					{
						return "NotAKeyframe";
					}

					case DiscardReason::EMPTY_PAYLOAD:
					{
						return "EmptyPayload";
					}

					case DiscardReason::SPATIAL_LAYER_MISMATCH:
					{
						return "SpatialLayerMismatch";
					}

					case DiscardReason::PACKET_PREVIOUS_TO_SPATIAL_LAYER_SWITCH:
					{
						return "PacketPreviousToSpatialLayerSwitch";
					}

					case DiscardReason::DROPPED_BY_CODEC:
					{
						return "DroppedByCodec";
					}

					case DiscardReason::TOO_HIGH_TIMESTAMP_EXTRA_NEEDED:
					{
						return "TooHighTimestampExtraNeeded";
					}

					case DiscardReason::ALREADY_DROPPED_SEQ_NUMBER:
					{
						return "AlreadyDroppedSeqNumber";
					}

					case DiscardReason::SEND_RTP_STREAM_DISCARDED:
					{
						return "SendRtpStreamDiscarded";
					}

						NO_DEFAULT();
				}
			}

		public:
			RtpPacket() = default;

			~RtpPacket() = default;

			void Sent();

			void Discarded(DiscardReason discardReason);

		private:
			void Log() const;

			void Clear();

		public:
			int64_t timeMs{ 0 };
			std::string recvTransportId;
			std::string sendTransportId;
			std::string routerId;
			std::string producerId;
			std::string consumerId;
			uint32_t recvRtpTimestamp{ 0 };
			uint32_t sendRtpTimestamp{ 0 };
			uint16_t recvSeqNumber{ 0 };
			uint16_t sendSeqNumber{ 0 };
			bool discarded{ false };
			DiscardReason discardReason{ DiscardReason::NONE };
		};
	} // namespace RtcLogger
} // namespace RTC

#endif
