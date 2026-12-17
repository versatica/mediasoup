#ifndef MS_RTC_RTCP_ANY_TRANSPORT_LAYER_FEEDBACK_PACKET_HPP
#define MS_RTC_RTCP_ANY_TRANSPORT_LAYER_FEEDBACK_PACKET_HPP

#include "common.hpp"
#include "RTC/RTCP/packet/AnyFeedbackPacket.hpp"
#include <string_view>

namespace RTC
{
	namespace RTCP
	{
		/**
		 * Base class for Transport Layer Feedback packets (RTPFB, 205).
		 *
		 * @see RFC 4585.
		 *
		 * The FMT field tells the type of the feedback message.
		 */
		class AnyTransportLayerFeedbackPacket : public AnyFeedbackPacket
		{
		public:
			/**
			 * Transport Layer Feedback message type (FMT field).
			 */
			enum class MessageType : uint8_t
			{
				NACK = 1,
				TCC  = 15
			};

		public:
			static constexpr std::string_view MessageTypeToString(MessageType messageType)
			{
				switch (messageType)
				{
					case MessageType::NACK:
					{
						return "NACK";
					}

					case MessageType::TCC:
					{
						return "TCC";
					}

					default:
					{
						return "UNKNOWN";
					}
				}
			}

		protected:
			AnyTransportLayerFeedbackPacket(uint8_t* buffer, size_t bufferLength);

		public:
			virtual MessageType GetMessageType() const final
			{
				return static_cast<MessageType>(GetCount());
			}

			/**
			 * False by default. UnknownTransportLayerFeedbackPacket class overrides
			 * this method to return true instead.
			 */
			virtual bool HasUnknownMessageType() const
			{
				return false;
			}
		};
	} // namespace RTCP
} // namespace RTC

#endif
