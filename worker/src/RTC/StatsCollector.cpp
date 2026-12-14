#define MS_CLASS "RTC::StatsCollector"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/StatsCollector.hpp"
#include "Logger.hpp"

namespace RTC
{
	/* Instance methods. */

	void StatsCollector::Add(
	  flatbuffers::FlatBufferBuilder& builder,
	  FBS::Stats::StatsData type,
	  flatbuffers::Offset<void> offset)
	{
		MS_TRACE();

		const auto it = std::ranges::upper_bound(this->stats, type, {}, &Item::type);

		this->stats.insert(it, { .type = type, .offset = FBS::Stats::CreateStats(builder, type, offset) });
	}

	flatbuffers::Offset<FBS::Stats::GetStatsResponse> StatsCollector::Finish(
	  flatbuffers::FlatBufferBuilder& builder) const
	{
		MS_TRACE();

		std::vector<flatbuffers::Offset<FBS::Stats::Stats>> offsets;

		offsets.reserve(this->stats.size());

		for (const auto& item : this->stats)
		{
			offsets.push_back(item.offset);
		}

		return FBS::Stats::CreateGetStatsResponseDirect(builder, std::addressof(offsets));
	}
} // namespace RTC
