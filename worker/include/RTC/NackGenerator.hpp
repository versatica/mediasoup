#ifndef MS_RTC_NACK_GENERATOR_HPP
#define MS_RTC_NACK_GENERATOR_HPP

#include "common.hpp"
#include "handles/TimerHandleInterface.hpp"
#include "RTC/RTP/Packet.hpp"
#include "RTC/SeqManager.hpp"
#include "SharedInterface.hpp"
#include <map>
#include <set>
#include <vector>

namespace RTC
{
	class NackGenerator : public TimerHandleInterface::Listener
	{
	private:
		static constexpr int64_t DefaultRttMs{ 100 };

	public:
		class Listener
		{
		public:
			virtual ~Listener() = default;

		public:
			virtual void OnNackGeneratorNackRequired(const std::vector<uint16_t>& seqNumbers) = 0;

			virtual void OnNackGeneratorKeyFrameRequired() = 0;
		};

	private:
		struct NackInfo
		{
			NackInfo(int64_t createdAtMs, uint16_t seq, uint16_t sendAtSeq)
			  : createdAtMs(createdAtMs), seq(seq), sendAtSeq(sendAtSeq)
			{
			}

			const int64_t createdAtMs;
			const uint16_t seq;
			const uint16_t sendAtSeq;
			int64_t sentAtMs{ 0 };
			uint8_t retries{ 0 };
		};

	private:
		enum class NackFilter : uint8_t
		{
			SEQ,
			TIME
		};

	public:
		NackGenerator(Listener* listener, SharedInterface* shared, int64_t sendNackDelayMs);

		~NackGenerator() override;

		/**
		 * @returns Whether this is a found nacked packet.
		 *
		 * @remarks
		 * - It also returns true if packet comes via RTX and contains a sequence
		 *   number higher than the highest seen.
		 */
		bool ReceivePacket(const RTC::RTP::Packet* packet, bool isRecovered);

		size_t GetNackListLength() const
		{
			return this->nackList.size();
		}

		/**
		 * Whether the packet with the given sequence number is being requested, or
		 * was requested and is no longer pending (so any copy of it that comes later
		 * is a retransmission).
		 */
		bool IsNacked(uint16_t seq) const
		{
			return this->nackList.contains(seq) || this->requestedList.contains(seq);
		}

		/**
		 * Whether the packet with the given sequence number was requested and
		 * already arrived, so any copy of it that comes later is a duplicate.
		 */
		bool IsRequestedAndReceived(uint16_t seq) const
		{
			const auto it = this->requestedList.find(seq);

			if (it == this->requestedList.end())
			{
				return false;
			}

			const auto& [requestedSeq, received] = *it;

			return received;
		}

		void UpdateRttMs(int64_t rttMs);

		void Reset();

		/**
		 * Same as `Reset()` but keeps the sequence numbers of the requested packets,
		 * so `IsNacked()` still returns true for a late retransmission of any of them.
		 */
		void Pause();

	private:
		void AddPacketsToNackList(uint16_t seqStart, uint16_t seqEnd);

		bool RemoveNackItemsUntilKeyFrame();

		std::vector<uint16_t> GetNackBatch(NackFilter filter);

		void MayRunTimer() const;

	public:
		// Pure virtual methods inherited from TimerHandleInterface::Listener.

		void OnTimer(TimerHandleInterface* timer) override;

	private:
		Listener* const listener;
		SharedInterface* const shared;
		const int64_t sendNackDelayMs;
		const std::unique_ptr<TimerHandleInterface> timer;
		std::map<uint16_t, NackInfo, RTC::SeqManager<uint16_t>::SeqLowerThan> nackList;
		std::set<uint16_t, RTC::SeqManager<uint16_t>::SeqLowerThan> keyFrameList;
		std::set<uint16_t, RTC::SeqManager<uint16_t>::SeqLowerThan> recoveredList;
		/**
		 * Requested packets that are no longer pending, each one with whether it
		 * arrived.
		 */
		std::map<uint16_t, bool, RTC::SeqManager<uint16_t>::SeqLowerThan> requestedList;
		bool started{ false };
		/**
		 * Seq number of last valid packet.
		 */
		uint16_t lastSeq{ 0 };
		int64_t rttMs{ NackGenerator::DefaultRttMs };
	};
} // namespace RTC

#endif
