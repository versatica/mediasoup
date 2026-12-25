#define MS_CLASS "RTC::RtpListener"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/RtpListener.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include <vector>

namespace RTC
{
	/* Instance methods. */

	flatbuffers::Offset<FBS::RTC::RtpListenerDump> RtpListener::FillBuffer(
	  flatbuffers::FlatBufferBuilder& builder) const
	{
		MS_TRACE();

		// Add ssrcTable.
		std::vector<flatbuffers::Offset<FBS::RTC::RtpListenerSsrcEntry>> ssrcTable;

		for (const auto& [ssrc, producer] : this->ssrcTable)
		{
			ssrcTable.emplace_back(
			  FBS::RTC::CreateRtpListenerSsrcEntryDirect(builder, ssrc, producer->id.c_str()));
		}

		// Add midTable.
		std::vector<flatbuffers::Offset<FBS::RTC::RtpListenerMidEntry>> midTable;

		for (const auto& [mid, producer] : this->midTable)
		{
			midTable.emplace_back(
			  FBS::RTC::CreateRtpListenerMidEntryDirect(builder, mid.c_str(), producer->id.c_str()));
		}

		// Add ridTable.
		std::vector<flatbuffers::Offset<FBS::RTC::RtpListenerRidEntry>> ridTable;

		for (const auto& [rid, producer] : this->ridTable)
		{
			ridTable.emplace_back(
			  FBS::RTC::CreateRtpListenerRidEntryDirect(builder, rid.c_str(), producer->id.c_str()));
		}

		return FBS::RTC::CreateRtpListenerDumpDirect(
		  builder, std::addressof(ssrcTable), std::addressof(midTable), std::addressof(ridTable));
	}

	void RtpListener::AddProducer(RTC::Producer* producer)
	{
		MS_TRACE();

		const auto& rtpParameters = producer->GetRtpParameters();

		// Add entries into `ssrcTable`.
		for (const auto& encoding : rtpParameters.encodings)
		{
			// Check `encoding.ssrc`.
			if (encoding.ssrc.has_value())
			{
				const uint32_t ssrc = encoding.ssrc.value();

				if (!this->ssrcTable.contains(ssrc))
				{
					this->ssrcTable[ssrc] = producer;
				}
				else
				{
					RemoveProducer(producer);

					MS_THROW_ERROR("ssrc already exists in RTP listener [ssrc:%" PRIu32 "]", ssrc);
				}
			}

			// Check the `ssrc` of `encoding.rtx`.
			if (encoding.rtx.has_value() && encoding.rtx.value().ssrc != 0)
			{
				const uint32_t rtxSsrc = encoding.rtx.value().ssrc;

				if (!this->ssrcTable.contains(rtxSsrc))
				{
					this->ssrcTable[rtxSsrc] = producer;
				}
				else
				{
					RemoveProducer(producer);

					MS_THROW_ERROR("RTX ssrc already exists in RTP listener [ssrc:%" PRIu32 "]", rtxSsrc);
				}
			}
		}

		// Add entries into `midTable`.
		if (!rtpParameters.mid.empty())
		{
			const auto& mid = rtpParameters.mid;

			if (!this->midTable.contains(mid))
			{
				this->midTable[mid] = producer;
			}
			else
			{
				RemoveProducer(producer);

				MS_THROW_ERROR("MID already exists in RTP listener [mid:%s]", mid.c_str());
			}
		}

		// Add entries into `ridTable`.
		for (const auto& encoding : rtpParameters.encodings)
		{
			const auto& rid = encoding.rid;

			if (rid.empty())
			{
				continue;
			}

			if (!this->ridTable.contains(rid))
			{
				this->ridTable[rid] = producer;
			}
			// Just fail if no MID is given.
			else if (rtpParameters.mid.empty())
			{
				RemoveProducer(producer);

				MS_THROW_ERROR("RID already exists in RTP listener and no MID is given [rid:%s]", rid.c_str());
			}
		}
	}

	void RtpListener::RemoveProducer(RTC::Producer* producer)
	{
		MS_TRACE();

		// Remove from the listener tables all entries pointing to the Producer.

		for (auto it = this->ssrcTable.begin(); it != this->ssrcTable.end();)
		{
			const RTC::Producer* const tableProducer = it->second;

			if (tableProducer == producer)
			{
				it = this->ssrcTable.erase(it);
			}
			else
			{
				++it;
			}
		}

		for (auto it = this->midTable.begin(); it != this->midTable.end();)
		{
			const RTC::Producer* const tableProducer = it->second;

			if (tableProducer == producer)
			{
				it = this->midTable.erase(it);
			}
			else
			{
				++it;
			}
		}

		for (auto it = this->ridTable.begin(); it != this->ridTable.end();)
		{
			const RTC::Producer* const tableProducer = it->second;

			if (tableProducer == producer)
			{
				it = this->ridTable.erase(it);
			}
			else
			{
				++it;
			}
		}
	}

	void RtpListener::RemoveSsrc(uint32_t ssrc)
	{
		MS_TRACE();

		const auto it = this->ssrcTable.find(ssrc);

		if (it == this->ssrcTable.end())
		{
			return;
		}

		const RTC::Producer* const producer = it->second;

		// An SSRC declared in the encodings of the Producer stays, since nothing
		// else would lead to the Producer for it.
		for (const auto& encoding : producer->GetRtpParameters().encodings)
		{
			if (encoding.ssrc == ssrc || (encoding.rtx.has_value() && encoding.rtx.value().ssrc == ssrc))
			{
				return;
			}
		}

		this->ssrcTable.erase(it);
	}

	RTC::Producer* RtpListener::GetProducer(const RTC::RTP::Packet* packet)
	{
		MS_TRACE();

		// First lookup into the SSRC table.
		{
			const auto it = this->ssrcTable.find(packet->GetSsrc());

			if (it != this->ssrcTable.end())
			{
				auto* const producer = it->second;

				return producer;
			}
		}

		bool hasMid{ false };
		std::string mid;
		std::string rid;

		// Otherwise lookup into the MID table.
		if (packet->ReadMid(mid))
		{
			hasMid = true;

			const auto it = this->midTable.find(mid);

			if (it != this->midTable.end())
			{
				auto* const producer = it->second;

				// Fill `ssrcTable`.
				MS_DEBUG_DEV(
				  "inserting entry in ssrcTable [mid:%s, ssrc:%" PRIu32 ", producerId:%s]",
				  mid.c_str(),
				  packet->GetSsrc(),
				  producer->id.c_str());

				this->ssrcTable[packet->GetSsrc()] = producer;

				return producer;
			}
		}

		// Otherwise lookup into the RID table but only do it if the packet doesn't
		// have MID extension.
		if (!hasMid && packet->ReadRid(rid))
		{
			const auto it = this->ridTable.find(rid);

			if (it != this->ridTable.end())
			{
				auto* const producer = it->second;

				// Fill `ssrcTable`.
				MS_DEBUG_DEV(
				  "inserting entry in ssrcTable [rid:%s, ssrc:%" PRIu32 ", producerId:%s]",
				  rid.c_str(),
				  packet->GetSsrc(),
				  producer->id.c_str());

				this->ssrcTable[packet->GetSsrc()] = producer;

				return producer;
			}
		}

		return nullptr;
	}

	RTC::Producer* RtpListener::GetProducer(uint32_t ssrc) const
	{
		MS_TRACE();

		// Lookup into the SSRC table.
		const auto it = this->ssrcTable.find(ssrc);

		if (it != this->ssrcTable.end())
		{
			auto* const producer = it->second;

			return producer;
		}

		return nullptr;
	}
} // namespace RTC
