#ifndef MS_RTC_SEQ_MANAGER_HPP
#define MS_RTC_SEQ_MANAGER_HPP

#include "common.hpp"
#include <limits> // std::numeric_limits
#include <vector>

namespace RTC
{
	// T is the base type (uint16_t, uint32_t, ...).
	// N is the max number of bits used in T.
	template<typename T, uint8_t N = 0>
	class SeqManager
	{
	public:
		static constexpr T MaxValue =
		  (N == 0) ? std::numeric_limits<T>::max() : static_cast<T>((uint64_t{ 1 } << N) - 1);

	public:
		struct SeqLowerThan
		{
			bool operator()(T lhs, T rhs) const;
		};

	public:
		struct SeqHigherThan
		{
			bool operator()(T lhs, T rhs) const;
		};

	public:
		static bool IsSeqHigherThan(T lhs, T rhs);

		static bool IsSeqLowerThan(T lhs, T rhs);

	private:
		/**
		 * Keep the bits of `value` that a sequence number of this manager holds.
		 *
		 * @remarks
		 * - Sequence arithmetic is done in `uint64_t` and brought back here, so that
		 *   no bitwise operation ever works on the `int` that a narrower `T` is
		 *   promoted to.
		 */
		static T Wrap(uint64_t value)
		{
			return static_cast<T>(value & uint64_t{ SeqManager::MaxValue });
		}

	public:
		SeqManager() = default;

		explicit SeqManager(T initialOutput);

	public:
		void Sync(T input);

		void Drop(T input);

		[[nodiscard]] bool Input(T input, T& output);

		T GetMaxInput() const;

		T GetMaxOutput() const;

	private:
		/**
		 * Insert `input` into `dropped`, in sorted order, if not present yet.
		 */
		void AddDropped(T input);

		/**
		 * Consume dropped inputs higher than `maxInput`, which belong to a previous
		 * cycle, accounting them in `base`.
		 *
		 * They are not erased as they expire. Erasing from the front of a vector
		 * shifts every remaining entry, and `dropped` holds up to half a sequence
		 * cycle, so that would mean a full window memmove per input. They are
		 * consumed by advancing `droppedStart` instead, and the consumed prefix is
		 * erased in one go once it is at least as large as the pending range, which
		 * makes removal O(1) amortized.
		 *
		 * This must always be called before `AddDropped()`.
		 */
		void ClearDropped();

		/**
		 * Number of dropped inputs held, excluding the already consumed prefix.
		 */
		size_t DroppedSize() const;

	private:
		/**
		 * Whether at least one input has been forwarded.
		 */
		bool started{ false };
		/**
		 * Offset added to every output once generated.
		 */
		T initialOutput{ 0 };
		/**
		 * Offset added to an input to generate its output, before discounting the
		 * pending dropped inputs below it.
		 */
		T base{ 0 };
		/**
		 * Highest output generated, before adding `initialOutput`.
		 */
		T maxOutput{ 0 };
		/**
		 * Highest input seen, whether forwarded or dropped.
		 */
		T maxInput{ 0 };
		/**
		 * Highest forwarded input. It is lower than `maxInput` when a higher input
		 * was dropped, possibly by more than half a cycle. It must then be raised
		 * along with `maxInput`: `IsSeqHigherThan()` can no longer see it behind.
		 */
		T maxForwarded{ 0 };
		/**
		 * Dropped inputs, sorted with `SeqLowerThan`.
		 */
		std::vector<T> dropped;
		/**
		 * Entries before this index are only waiting to be physically erased.
		 * See `ClearDropped()`.
		 */
		size_t droppedStart{ 0 };
	};
} // namespace RTC

#endif
