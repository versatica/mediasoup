#ifndef MS_RTC_RTP_LISTENER_HPP
#define MS_RTC_RTP_LISTENER_HPP

#include "common.hpp"
#include "RTC/Producer.hpp"
#include "RTC/RTP/Packet.hpp"
#include <FBS/RTC/RtpListener.h>
#include <flatbuffers/buffer.h>
#include <flatbuffers/flatbuffer_builder.h>
#include <ankerl/unordered_dense.h>
#include <string>

namespace RTC
{
	class RtpListener
	{
	public:
		flatbuffers::Offset<FBS::RTC::RtpListenerDump> FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder) const;

		void AddProducer(RTC::Producer* producer);

		void RemoveProducer(RTC::Producer* producer);

		/**
		 * Forget the given SSRC if it was learned from the MID or RID of a packet
		 * rather than declared in the encodings of its Producer.
		 */
		void RemoveSsrc(uint32_t ssrc);

		RTC::Producer* GetProducer(const RTC::RTP::Packet* packet);

		RTC::Producer* GetProducer(uint32_t ssrc) const;

	public:
		/**
		 * Table of SSRC / Producer pairs.
		 */
		ankerl::unordered_dense::map<uint32_t, RTC::Producer*> ssrcTable;
		/**
		 * Table of MID / Producer pairs.
		 */
		ankerl::unordered_dense::map<std::string, RTC::Producer*> midTable;
		/**
		 * Table of RID / Producer pairs.
		 */
		ankerl::unordered_dense::map<std::string, RTC::Producer*> ridTable;
	};
} // namespace RTC

#endif
