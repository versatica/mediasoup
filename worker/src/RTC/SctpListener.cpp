#define MS_CLASS "RTC::SctpListener"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/SctpListener.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include <vector>

namespace RTC
{
	/* Instance methods. */

	flatbuffers::Offset<FBS::RTC::SctpListenerDump> SctpListener::FillBuffer(
	  flatbuffers::FlatBufferBuilder& builder) const
	{
		MS_TRACE();

		// Add streamIdTable.
		std::vector<flatbuffers::Offset<FBS::RTC::SctpListenerStreamIdEntry>> streamIdTable;

		for (const auto& [streamId, dataProducer] : this->streamIdTable)
		{
			streamIdTable.emplace_back(
			  FBS::RTC::CreateSctpListenerStreamIdEntryDirect(builder, streamId, dataProducer->id.c_str()));
		}

		return FBS::RTC::CreateSctpListenerDumpDirect(builder, std::addressof(streamIdTable));
	}

	void SctpListener::AddDataProducer(RTC::DataProducer* dataProducer)
	{
		MS_TRACE();

		const auto& sctpParameters = dataProducer->GetSctpStreamParameters();

		// Add entries into `streamIdTable`.
		const uint16_t streamId = sctpParameters.streamId;

		if (!this->streamIdTable.contains(streamId))
		{
			this->streamIdTable[streamId] = dataProducer;
		}
		else
		{
			MS_THROW_ERROR("streamId already exists in SCTP listener [streamId:%" PRIu16 "]", streamId);
		}
	}

	void SctpListener::RemoveDataProducer(RTC::DataProducer* dataProducer)
	{
		MS_TRACE();

		// Remove from the listener table all entries pointing to the DataProducer.
		for (auto it = this->streamIdTable.begin(); it != this->streamIdTable.end();)
		{
			const RTC::DataProducer* const tableDataProducer = it->second;

			if (tableDataProducer == dataProducer)
			{
				it = this->streamIdTable.erase(it);
			}
			else
			{
				++it;
			}
		}
	}

	RTC::DataProducer* SctpListener::GetDataProducer(uint16_t streamId) const
	{
		MS_TRACE();

		const auto it = this->streamIdTable.find(streamId);

		if (it != this->streamIdTable.end())
		{
			auto* const dataProducer = it->second;

			return dataProducer;
		}

		return nullptr;
	}
} // namespace RTC
