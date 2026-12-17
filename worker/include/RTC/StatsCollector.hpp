#ifndef MS_RTC_STATS_COLLECTOR_HPP
#define MS_RTC_STATS_COLLECTOR_HPP

#include "common.hpp"
#include <FBS/RTC/StatsCollector.h>
#include <flatbuffers/buffer.h>
#include <flatbuffers/flatbuffer_builder.h>
#include <vector>

namespace RTC
{
	/**
	 * Collects the stats objects of a `getStats()` request, which one or several
	 * classes fill, and creates the response with them, ordered by type as in the
	 * `FBS.RTC.StatsCollectorStatsData` union.
	 */
	class StatsCollector
	{
	private:
		/**
		 * A stats object added.
		 */
		struct Item
		{
			FBS::RTC::StatsCollectorStatsData type{ FBS::RTC::StatsCollectorStatsData::NONE };
			flatbuffers::Offset<FBS::RTC::StatsCollectorStats> offset;
		};

	public:
		/**
		 * Adds a stats object after every one already added of its same type or of
		 * a type that goes before it.
		 *
		 * @param builder - Builder in which the stats object was created.
		 * @param type - Type of the stats object.
		 * @param offset - Offset of the stats object in the builder.
		 */
		void Add(
		  flatbuffers::FlatBufferBuilder& builder,
		  FBS::RTC::StatsCollectorStatsData type,
		  flatbuffers::Offset<void> offset);

		/**
		 * Creates the response with every stats object added.
		 */
		flatbuffers::Offset<FBS::RTC::StatsCollectorGetStatsResponse> Finish(
		  flatbuffers::FlatBufferBuilder& builder) const;

	private:
		std::vector<Item> stats;
	};
} // namespace RTC

#endif
