#define MS_CLASS "RTC::RtcLogger::RtpPacket"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/RtcLogger/RtpPacket.hpp"
#include "Logger.hpp"

namespace RTC
{
	namespace RtcLogger
	{
		/* Instance methods. */

		void RtpPacket::Sent()
		{
			MS_TRACE();

			this->discarded = false;

			Log();
			Clear();
		}

		void RtpPacket::Discarded(DiscardReason discardReason)
		{
			MS_TRACE();

			this->discarded     = true;
			this->discardReason = discardReason;

			Log();
			Clear();
		}

		void RtpPacket::Log() const
		{
			MS_TRACE();

			std::string jsonStr;

			jsonStr += "{\"timeMs\": ";
			jsonStr += std::to_string(this->timeMs);

			if (!this->recvTransportId.empty())
			{
				jsonStr += R"(, "recvTransportId": ")";
				jsonStr += this->recvTransportId;
				jsonStr += '"';
			}
			if (!this->sendTransportId.empty())
			{
				jsonStr += R"(, "sendTransportId": ")";
				jsonStr += this->sendTransportId;
				jsonStr += '"';
			}
			if (!this->routerId.empty())
			{
				jsonStr += R"(, "routerId": ")";
				jsonStr += this->routerId;
				jsonStr += '"';
			}
			if (!this->producerId.empty())
			{
				jsonStr += R"(, "producerId": ")";
				jsonStr += this->producerId;
				jsonStr += '"';
			}
			if (!this->consumerId.empty())
			{
				jsonStr += R"(, "consumerId": ")";
				jsonStr += this->consumerId;
				jsonStr += '"';
			}

			jsonStr += ", \"recvRtpTimestamp\": ";
			jsonStr += std::to_string(this->recvRtpTimestamp);
			jsonStr += ", \"sendRtpTimestamp\": ";
			jsonStr += std::to_string(this->sendRtpTimestamp);
			jsonStr += ", \"recvSeqNumber\": ";
			jsonStr += std::to_string(this->recvSeqNumber);
			jsonStr += ", \"sendSeqNumber\": ";
			jsonStr += std::to_string(this->sendSeqNumber);
			jsonStr += ", \"discarded\": ";
			jsonStr += this->discarded ? "true" : "false";
			jsonStr += R"(, "discardReason": ")";
			jsonStr += RtpPacket::DiscardReasonToString(this->discardReason);
			jsonStr += "\"}";

			MS_DUMP_CLEAN(0, "%s", jsonStr.c_str());
		}

		void RtpPacket::Clear()
		{
			MS_TRACE();

			// The same received packet is logged once per Consumer it is handed to, and
			// timeMs, recvTransportId, routerId, producerId, recvRtpTimestamp and
			// recvSeqNumber are filled only once, before it is handed to any of them.
			// Resetting them here would leave them empty for every Consumer but the
			// first.
			this->sendTransportId  = {};
			this->consumerId       = {};
			this->sendRtpTimestamp = 0;
			this->sendSeqNumber    = 0;
			this->discarded        = false;
			this->discardReason    = DiscardReason::NONE;
		}
	} // namespace RtcLogger
} // namespace RTC
