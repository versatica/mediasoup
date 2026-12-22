#ifndef MS_RTC_SCTP_LISTENER_HPP
#define MS_RTC_SCTP_LISTENER_HPP

#include "common.hpp"
#include "RTC/DataProducer.hpp"
#include <FBS/RTC/SctpListener.h>
#include <flatbuffers/buffer.h>
#include <flatbuffers/flatbuffer_builder.h>
#include <ankerl/unordered_dense.h>

namespace RTC
{
	class SctpListener
	{
	public:
		flatbuffers::Offset<FBS::RTC::SctpListenerDump> FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder) const;

		void AddDataProducer(RTC::DataProducer* dataProducer);

		void RemoveDataProducer(RTC::DataProducer* dataProducer);

		RTC::DataProducer* GetDataProducer(uint16_t streamId) const;

	public:
		/**
		 * Table of streamId / DataProducer pairs.
		 */
		ankerl::unordered_dense::map<uint16_t, RTC::DataProducer*> streamIdTable;
	};
} // namespace RTC

#endif
