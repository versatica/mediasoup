#define MS_CLASS "RTC::SCTP::Message"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/SCTP/public/Message.hpp"
#include "Logger.hpp"

namespace RTC
{
	namespace SCTP
	{
		/* Instance methods. */

		Message::Message(uint16_t streamId, uint32_t ppid, std::vector<uint8_t> payload)
		  : streamId(streamId), ppid(ppid), payload(std::move(payload))
		{
			MS_TRACE();
		}

		Message::~Message()
		{
			MS_TRACE();
		}

		void Message::Dump(int indentation) const
		{
			MS_TRACE();

			MS_DUMP_CLEAN(indentation, "<SCTP::Message>");
			MS_DUMP_CLEAN(indentation, "  stream id: %" PRIu16, GetStreamId());
			MS_DUMP_CLEAN(indentation, "  ppid: %" PRIu32, GetPayloadProtocolId());
			MS_DUMP_CLEAN(indentation, "  payload length: %zu", GetPayloadLength());
			MS_DUMP_CLEAN(indentation, "</SCTP::Message>");
		}

		void Message::SetStreamId(uint16_t streamId)
		{
			MS_TRACE();

			this->streamId = streamId;
		}

		void Message::SetPayload(std::vector<uint8_t> payload)
		{
			MS_TRACE();

			this->payload = std::move(payload);
		}

		void Message::RemovePayloadFront(size_t len)
		{
			MS_TRACE();

			MS_ASSERT(
			  len <= this->payload.size(),
			  "len (%zu) is greater than payload length (%zu)",
			  len,
			  this->payload.size());

			this->payload.erase(this->payload.begin(), this->payload.begin() + len);
		}
	} // namespace SCTP
} // namespace RTC
