#define MS_CLASS "RTC::RtcLogger::SendBurst"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/RtcLogger/SendBurst.hpp"
#include "Logger.hpp"

namespace RTC
{
	namespace RtcLogger
	{
		/* Instance methods. */

		void SendBurst::Sent(uint64_t loopTimeMs, size_t length, bool isRetransmission, bool isProbation)
		{
			MS_TRACE();

			if (loopTimeMs != this->loopTimeMs)
			{
				CloseBurst();

				this->loopTimeMs = loopTimeMs;
			}

			this->packets++;
			this->bytes += length;

			if (isRetransmission)
			{
				this->retransmissions++;
			}

			if (isProbation)
			{
				this->probations++;
			}
		}

		void SendBurst::Log(uint64_t loopTimeMs)
		{
			MS_TRACE();

			// A burst in progress with an earlier loop time is already complete. One with
			// this very loop time may still grow, since other callbacks that see the same
			// loop time can send more packets after this one, so it is left open and goes
			// into the next log.
			if (loopTimeMs != this->loopTimeMs)
			{
				CloseBurst();
			}

			// Nothing has been sent since the last time, and a transport that sends
			// nothing has nothing to say.
			if (this->maxPackets == 0)
			{
				return;
			}

			std::string jsonStr;

			jsonStr += R"({"transportId": ")";
			jsonStr += this->transportId;
			jsonStr += R"(", "maxPackets": )";
			jsonStr += std::to_string(this->maxPackets);
			jsonStr += ", \"maxBytes\": ";
			jsonStr += std::to_string(this->maxBytes);
			jsonStr += ", \"bursts\": [";

			bool first{ true };

			for (const auto& [packets, counters] : this->bursts)
			{
				if (!first)
				{
					jsonStr += ", ";
				}

				first = false;

				jsonStr += "{\"packets\": ";
				jsonStr += std::to_string(packets);
				jsonStr += ", \"count\": ";
				jsonStr += std::to_string(counters.count);
				jsonStr += ", \"retransmissions\": ";
				jsonStr += std::to_string(counters.retransmissions);
				jsonStr += ", \"probations\": ";
				jsonStr += std::to_string(counters.probations);
				jsonStr += '}';
			}

			jsonStr += "]}";

			MS_DUMP_CLEAN(0, "%s", jsonStr.c_str());

			Clear();
		}

		void SendBurst::CloseBurst()
		{
			MS_TRACE();

			if (this->packets == 0)
			{
				return;
			}

			auto& counters = this->bursts[this->packets];

			counters.count++;
			counters.retransmissions += this->retransmissions;
			counters.probations += this->probations;

			this->maxPackets = std::max(this->maxPackets, this->packets);
			this->maxBytes   = std::max(this->maxBytes, this->bytes);

			this->packets         = 0;
			this->retransmissions = 0;
			this->probations      = 0;
			this->bytes           = 0;
		}

		void SendBurst::Clear()
		{
			MS_TRACE();

			this->bursts.clear();

			this->maxPackets = 0;
			this->maxBytes   = 0;
		}
	} // namespace RtcLogger
} // namespace RTC
