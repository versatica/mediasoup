#define MS_CLASS "RTC::RTP::RetransmissionBuffer"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/RTP/RetransmissionBuffer.hpp"
#include "Logger.hpp"
#include "RTC/SeqManager.hpp"
#include "Utils.hpp"

namespace RTC
{
	namespace RTP
	{
		/* Class methods. */

		RetransmissionBuffer::Item RetransmissionBuffer::CreateItem(const RTP::Packet* packet, int64_t nowMs)
		{
			MS_TRACE();

			// Store some extra info into the item.
			//
			// NOTE: `sharedPacket` and `encoder` are left empty here. `Insert()`
			// returns the item so that the Consumer fills them right after, once
			// the packet has been restored to its original state.
			return Item{ .ssrc           = packet->GetSsrc(),
			             .sequenceNumber = packet->GetSequenceNumber(),
			             .timestamp      = packet->GetTimestamp(),
			             .marker         = packet->HasMarker(),
			             .storedAtMs     = nowMs };
		}

		/* Instance methods. */

		RetransmissionBuffer::RetransmissionBuffer(
		  uint16_t maxItems,
		  uint16_t absoluteMaxItems,
		  int64_t minRetentionMs,
		  int64_t maxRetransmissionDelayMs,
		  uint32_t clockRate)
		  : maxItems(maxItems),
		    absoluteMaxItems(absoluteMaxItems),
		    minRetentionMs(minRetentionMs),
		    maxRetransmissionDelayMs(maxRetransmissionDelayMs),
		    clockRate(clockRate)
		{
			MS_TRACE();

			MS_ASSERT(maxItems > 0, "maxItems must be greater than 0");
			MS_ASSERT(
			  absoluteMaxItems >= maxItems,
			  "absoluteMaxItems (%" PRIu16 ") must be equal or greater than maxItems (%" PRIu16 ")",
			  absoluteMaxItems,
			  maxItems);
		}

		void RetransmissionBuffer::Dump(int indentation) const
		{
			MS_TRACE();

			MS_DUMP_CLEAN(indentation, "<RetransmissionBuffer>");
			MS_DUMP_CLEAN(indentation, "  size: %zu", this->buffer.size());
			MS_DUMP_CLEAN(indentation, "  maxSize: %" PRIu16, this->maxItems);
			MS_DUMP_CLEAN(indentation, "  absoluteMaxSize: %" PRIu16, this->absoluteMaxItems);
			MS_DUMP_CLEAN(indentation, "  minRetention: %" PRIi64 " ms", this->minRetentionMs);

			if (!this->buffer.empty())
			{
				const auto* const oldestItem = GetOldest();
				const auto* const newestItem = GetNewest();

				MS_DUMP_CLEAN(
				  indentation,
				  "  oldest item [seq:%" PRIu16 ", timestamp:%" PRIu32 "]",
				  oldestItem->sequenceNumber,
				  oldestItem->timestamp);
				MS_DUMP_CLEAN(
				  indentation,
				  "  newest item [seq:%" PRIu16 ", timestamp:%" PRIu32 "]",
				  newestItem->sequenceNumber,
				  newestItem->timestamp);
				MS_DUMP_CLEAN(
				  indentation,
				  "  buffer window: %" PRIu64 "ms",
				  static_cast<uint64_t>(newestItem->timestamp - oldestItem->timestamp) * 1000 /
				    this->clockRate);
			}

			MS_DUMP_CLEAN(indentation, "</RetransmissionBuffer>");
		}

		RetransmissionBuffer::Item* RetransmissionBuffer::Get(uint16_t seq)
		{
			MS_TRACE();

			const auto* const oldestItem = GetOldest();

			if (!oldestItem)
			{
				return nullptr;
			}

			if (RTC::SeqManager<uint16_t>::IsSeqLowerThan(seq, oldestItem->sequenceNumber))
			{
				return nullptr;
			}

			const uint16_t idx = seq - oldestItem->sequenceNumber;

			if (static_cast<size_t>(idx) > this->buffer.size() - 1)
			{
				return nullptr;
			}

			auto& item = this->buffer.at(idx);

			// Blank slot.
			if (!item.has_value())
			{
				return nullptr;
			}

			return std::addressof(item.value());
		}

		RetransmissionBuffer::Item* RetransmissionBuffer::Insert(const RTP::Packet* packet, int64_t nowMs)
		{
			MS_TRACE();

			const auto ssrc      = packet->GetSsrc();
			const auto seq       = packet->GetSequenceNumber();
			const auto timestamp = packet->GetTimestamp();

			MS_DEBUG_DEV("packet [seq:%" PRIu16 ", timestamp:%" PRIu32 "]", seq, timestamp);

			Item* item{ nullptr };

			// Buffer is empty, so just insert new item.
			if (this->buffer.empty())
			{
				MS_DEBUG_DEV("buffer empty [seq:%" PRIu16 ", timestamp:%" PRIu32 "]", seq, timestamp);

				item = std::addressof(
				  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
				  this->buffer.emplace_back(RetransmissionBuffer::CreateItem(packet, nowMs)).value());

				return item;
			}

			const auto* oldestItem = GetOldest();
			const auto* newestItem = GetNewest();

			// Special case: Received packet has lower seq than newest packet in the
			// buffer, however its timestamp is higher. If so, clear the whole buffer.
			if (
			  RTC::SeqManager<uint16_t>::IsSeqLowerThan(seq, newestItem->sequenceNumber) &&
			  Utils::Number::IsHigherThan<uint32_t>(timestamp, newestItem->timestamp))
			{
				MS_WARN_TAG(
				  rtp,
				  "packet has lower seq but higher timestamp than newest packet in the buffer, emptying the buffer [ssrc:%" PRIu32
				  ", seq:%" PRIu16 ", timestamp:%" PRIu32 "]",
				  ssrc,
				  seq,
				  timestamp);

				Clear();

				item = std::addressof(
				  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
				  this->buffer.emplace_back(RetransmissionBuffer::CreateItem(packet, nowMs)).value());

				return item;
			}

			// Clear too old packets in the buffer.
			// NOTE: Here we must consider the case in which, due for example to huge
			// packet loss, received packet has higher timestamp but "older" seq number
			// than the newest packet in the buffer and, if so, use it to clear too old
			// packets rather than the newest packet in the buffer.
			const auto newestTimestamp =
			  Utils::Number::IsHigherThan<uint32_t>(timestamp, newestItem->timestamp)
			    ? timestamp
			    : newestItem->timestamp;

			// `ClearTooOldByTimestamp()` returns true if at least one packet has been
			// removed from the front.
			if (ClearTooOldByTimestamp(newestTimestamp))
			{
				// Buffer content has been modified so we must check it again.
				if (this->buffer.empty())
				{
					MS_WARN_TAG(
					  rtp,
					  "buffer empty after clearing too old packets [seq:%" PRIu16 ", timestamp:%" PRIu32 "]",
					  seq,
					  timestamp);

					item = std::addressof(
					  this->buffer.emplace_back(RetransmissionBuffer::CreateItem(packet, nowMs)).value());

					return item;
				}

				oldestItem = GetOldest();
				newestItem = GetNewest();
			}

			MS_ASSERT(oldestItem != nullptr, "oldest item doesn't exist");
			MS_ASSERT(newestItem != nullptr, "newest item doesn't exist");

			// Packet arrived in order (its seq is higher than seq of the newest stored
			// packet) so will become the newest one in the buffer.
			if (RTC::SeqManager<uint16_t>::IsSeqHigherThan(seq, newestItem->sequenceNumber))
			{
				MS_DEBUG_DEV("packet in order [seq:%" PRIu16 ", timestamp:%" PRIu32 "]", seq, timestamp);

				// Ensure that the timestamp of the packet is equal or higher than the
				// timestamp of the newest stored packet.
				if (Utils::Number::IsLowerThan<uint32_t>(timestamp, newestItem->timestamp))
				{
					// Special case: The timestamp went back further than the max
					// retransmission delay, so the stored packets belong to a timeline
					// that is over. If so, clear the whole buffer.
					if (IsTooOldTimestamp(timestamp, newestItem->timestamp))
					{
						MS_WARN_TAG(
						  rtp,
						  "packet has higher seq but much lower timestamp than newest packet in the buffer, emptying the buffer [ssrc:%" PRIu32
						  ", seq:%" PRIu16 ", timestamp:%" PRIu32 "]",
						  ssrc,
						  seq,
						  timestamp);

						Clear();

						item = std::addressof(
						  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
						  this->buffer.emplace_back(RetransmissionBuffer::CreateItem(packet, nowMs)).value());

						return item;
					}

					MS_WARN_TAG(
					  rtp,
					  "packet has higher seq but lower timestamp than newest packet in the buffer, discarding it [ssrc:%" PRIu32
					  ", seq:%" PRIu16 ", timestamp:%" PRIu32 "]",
					  ssrc,
					  seq,
					  timestamp);

					return nullptr;
				}

				// Calculate how many blank slots it would be necessary to add when
				// pushing new item to the back of the buffer.
				uint16_t numBlankSlots = seq - newestItem->sequenceNumber - 1;

				const size_t requiredSize = this->buffer.size() + numBlankSlots + 1;

				// We may have to remove oldest items. The buffer may exceed `maxItems`
				// as long as its oldest items were stored less than `minRetentionMs`
				// ago, but it never exceeds `absoluteMaxItems`.
				if (requiredSize > this->maxItems)
				{
					// Items that must be removed regardless of when they were stored.
					const size_t numItemsToRemove =
					  requiredSize > this->absoluteMaxItems ? requiredSize - this->absoluteMaxItems : 0;

					// If num of items to be removed exceed buffer size minus one (needed to
					// allocate current packet) then we must clear the entire buffer.
					if (numItemsToRemove > this->buffer.size() - 1)
					{
						MS_WARN_TAG(
						  rtp,
						  "packet has too high seq and forces buffer emptying [ssrc:%" PRIu32 ", seq:%" PRIu16
						  ", timestamp:%" PRIu32 "]",
						  ssrc,
						  seq,
						  timestamp);

						numBlankSlots = 0;

						Clear();
					}
					else
					{
						MS_DEBUG_DEV(
						  "calling RemoveOldest(%zu) [bufferSize:%zu, numBlankSlots:%" PRIu16
						  ", absoluteMaxItems:%" PRIu16 "]",
						  numItemsToRemove,
						  this->buffer.size(),
						  numBlankSlots,
						  this->absoluteMaxItems);

						RemoveOldest(numItemsToRemove);

						// While still exceeding `maxItems`, remove the oldest items stored
						// more than `minRetentionMs` ago.
						while (!this->buffer.empty() && this->buffer.size() + numBlankSlots + 1 > this->maxItems &&
						       nowMs - GetOldest()->storedAtMs > this->minRetentionMs)
						{
							RemoveOldest();
						}

						// If no item is left, the blank slots would become the oldest
						// elements of the buffer, which must always be an item.
						if (this->buffer.empty())
						{
							numBlankSlots = 0;
						}
					}
				}

				// Push blank slots to the back.
				for (uint16_t i{ 0 }; i < numBlankSlots; ++i)
				{
					this->buffer.emplace_back();
				}

				// Push the packet, which becomes the newest one in the buffer.
				item = std::addressof(
				  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
				  this->buffer.emplace_back(RetransmissionBuffer::CreateItem(packet, nowMs)).value());
			}
			// Packet arrived out order and its seq is less than seq of the oldest
			// stored packet, so will become the oldest one in the buffer.
			else if (RTC::SeqManager<uint16_t>::IsSeqLowerThan(seq, oldestItem->sequenceNumber))
			{
				MS_DEBUG_DEV(
				  "packet out of order and older than oldest packet in the buffer [seq:%" PRIu16
				  ", timestamp:%" PRIu32 "]",
				  seq,
				  timestamp);

				// Ensure that packet is not too old to be stored.
				if (IsTooOldTimestamp(timestamp, newestItem->timestamp))
				{
					MS_WARN_DEV(
					  "packet's timestamp too old, discarding it [seq:%" PRIu16 ", timestamp:%" PRIu32 "]",
					  seq,
					  timestamp);

					return nullptr;
				}

				// Ensure that the timestamp of the packet is equal or less than the
				// timestamp of the oldest stored packet.
				if (Utils::Number::IsHigherThan<uint32_t>(timestamp, oldestItem->timestamp))
				{
					MS_WARN_TAG(
					  rtp,
					  "packet has lower seq but higher timestamp than oldest packet in the buffer, discarding it [ssrc:%" PRIu32
					  ", seq:%" PRIu16 ", timestamp:%" PRIu32 "]",
					  ssrc,
					  seq,
					  timestamp);

					return nullptr;
				}

				// Calculate how many blank slots it would be necessary to add when
				// pushing new item to the front of the buffer.
				const uint16_t numBlankSlots = oldestItem->sequenceNumber - seq - 1;

				// If adding this packet (and needed blank slots) to the front makes the
				// buffer exceed its absolute max size, discard this packet. It is not
				// checked against `maxItems` since the packet is being stored right now,
				// so it could not be removed for exceeding it anyway.
				if (this->buffer.size() + numBlankSlots + 1 > this->absoluteMaxItems)
				{
					MS_WARN_TAG(
					  rtp,
					  "discarding received old packet to not exceed max buffer size [ssrc:%" PRIu32
					  ", seq:%" PRIu16 ", timestamp:%" PRIu32 "]",
					  ssrc,
					  seq,
					  timestamp);

					return nullptr;
				}

				// Push blank slots to the front.
				for (uint16_t i{ 0 }; i < numBlankSlots; ++i)
				{
					this->buffer.emplace_front();
				}

				// Insert the packet, which becomes the oldest one in the buffer.
				item = std::addressof(
				  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
				  this->buffer.emplace_front(RetransmissionBuffer::CreateItem(packet, nowMs)).value());
			}
			// Otherwise packet must be inserted between oldest and newest stored items
			// so there is already an allocated slot for it.
			else
			{
				MS_DEBUG_DEV(
				  "packet out of order and in between oldest and newest packets in the buffer [seq:%" PRIu16
				  ", timestamp:%" PRIu32 "]",
				  seq,
				  timestamp);

				// Let's check if an item already exist in same position. If so, assume
				// it's duplicated.
				if (Get(seq))
				{
					MS_DEBUG_DEV(
					  "packet already in the buffer, discarding [seq:%" PRIu16 ", timestamp:%" PRIu32 "]",
					  seq,
					  timestamp);

					return nullptr;
				}

				// `idx` is the intended position of the received packet in the buffer.
				const uint16_t idx = seq - oldestItem->sequenceNumber;

				// Validate that packet timestamp is equal or higher than the timestamp of
				// the immediate older packet (if any).
				for (int32_t idx2 = idx - 1; idx2 >= 0; --idx2)
				{
					const auto& olderItem = this->buffer.at(idx2);

					// Blank slot, continue.
					if (!olderItem.has_value())
					{
						continue;
					}

					// We are done.
					if (timestamp >= olderItem.value().timestamp)
					{
						break;
					}
					else
					{
						MS_WARN_TAG(
						  rtp,
						  "packet timestamp is lower than timestamp of immediate older packet in the buffer, discarding it [ssrc:%" PRIu32
						  ", seq:%" PRIu16 ", timestamp:%" PRIu32 "]",
						  ssrc,
						  seq,
						  timestamp);

						return nullptr;
					}
				}

				// Validate that packet timestamp is equal or less than the timestamp of
				// the immediate newer packet (if any).
				for (size_t idx2 = idx + 1; idx2 < this->buffer.size(); ++idx2)
				{
					const auto& newerItem = this->buffer.at(idx2);

					// Blank slot, continue.
					if (!newerItem.has_value())
					{
						continue;
					}

					// We are done.
					if (timestamp <= newerItem.value().timestamp)
					{
						break;
					}
					else
					{
						MS_WARN_TAG(
						  rtp,
						  "packet timestamp is higher than timestamp of immediate newer packet in the buffer, discarding it [ssrc:%" PRIu32
						  ", seq:%" PRIu16 ", timestamp:%" PRIu32 "]",
						  ssrc,
						  seq,
						  timestamp);

						return nullptr;
					}
				}

				// Store the packet.
				item = std::addressof(
				  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
				  this->buffer[idx].emplace(RetransmissionBuffer::CreateItem(packet, nowMs)));
			}

			MS_ASSERT(
			  this->buffer.size() <= this->absoluteMaxItems,
			  "buffer contains %zu items (more than %" PRIu16 " absolute max items)",
			  this->buffer.size(),
			  this->absoluteMaxItems);

			MS_ASSERT(item != nullptr, "inserted item doesn't exist");

			return item;
		}

		void RetransmissionBuffer::Clear()
		{
			MS_TRACE();

			this->buffer.clear();
		}

		bool RetransmissionBuffer::IsTooOld(const Item* item, int64_t nowMs) const
		{
			MS_TRACE();

			return nowMs - item->storedAtMs > this->maxRetransmissionDelayMs;
		}

		const RetransmissionBuffer::Item* RetransmissionBuffer::GetOldest() const
		{
			MS_TRACE();

			if (this->buffer.empty())
			{
				return nullptr;
			}

			// The oldest element is never a blank slot since `RemoveOldest()` removes
			// the blank slots left at the front and `Insert()` always adds an item
			// after the blank slots it adds to the front.
			// NOLINTNEXTLINE(bugprone-unchecked-optional-access)
			return std::addressof(this->buffer.front().value());
		}

		const RetransmissionBuffer::Item* RetransmissionBuffer::GetNewest() const
		{
			MS_TRACE();

			if (this->buffer.empty())
			{
				return nullptr;
			}

			// The newest element is never a blank slot since `Insert()` always adds an
			// item after the blank slots it adds to the back.
			// NOLINTNEXTLINE(bugprone-unchecked-optional-access)
			return std::addressof(this->buffer.back().value());
		}

		void RetransmissionBuffer::RemoveOldest()
		{
			MS_TRACE();

			if (this->buffer.empty())
			{
				return;
			}

			this->buffer.pop_front();

			MS_DEBUG_DEV("removed 1 item from the front");

			// Remove all blank slots from the beginning of the buffer.
			// NOTE: Calling front on an empty container is undefined.
			size_t numItemsRemoved{ 0 };

			while (!this->buffer.empty() && !this->buffer.front().has_value())
			{
				this->buffer.pop_front();

				++numItemsRemoved;
			}

			if (numItemsRemoved)
			{
				MS_DEBUG_DEV("removed %zu blank slots from the front", numItemsRemoved);
			}
		}

		void RetransmissionBuffer::RemoveOldest(size_t numItems)
		{
			MS_TRACE();

			MS_ASSERT(
			  numItems <= this->buffer.size(),
			  "attempting to remove more items than current buffer size [numItems:%zu, bufferSize:%zu]",
			  numItems,
			  this->buffer.size());

			const size_t intendedBufferSize = this->buffer.size() - numItems;

			while (this->buffer.size() > intendedBufferSize)
			{
				RemoveOldest();
			}
		}

		bool RetransmissionBuffer::ClearTooOldByTimestamp(uint32_t newestTimestamp)
		{
			MS_TRACE();

			const RetransmissionBuffer::Item* oldestItem{ nullptr };
			bool itemsRemoved{ false };

			// Go through all buffer items starting with the first and free all items
			// that contain too old packets.
			while ((oldestItem = GetOldest()))
			{
				if (IsTooOldTimestamp(oldestItem->timestamp, newestTimestamp))
				{
					RemoveOldest();

					itemsRemoved = true;
				}
				// If current oldest stored packet is not too old, exit the loop since we
				// know that packets stored after it are guaranteed to be newer.
				else
				{
					break;
				}
			}

			return itemsRemoved;
		}

		bool RetransmissionBuffer::IsTooOldTimestamp(uint32_t timestamp, uint32_t newestTimestamp) const
		{
			MS_TRACE();

			if (Utils::Number::IsHigherThan<uint32_t>(timestamp, newestTimestamp))
			{
				return false;
			}

			const int64_t diffTs = newestTimestamp - timestamp;

			return diffTs * 1000 / this->clockRate > this->maxRetransmissionDelayMs;
		}
	} // namespace RTP
} // namespace RTC
