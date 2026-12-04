#ifndef MS_RTC_SCTP_OUTSTANDING_DATA_HPP
#define MS_RTC_SCTP_OUTSTANDING_DATA_HPP

#include "common.hpp"
#include "RTC/SCTP/packet/Packet.hpp"
#include "RTC/SCTP/packet/UserData.hpp"
#include "RTC/SCTP/packet/chunks/ForwardTsnChunk.hpp"
#include "RTC/SCTP/packet/chunks/IForwardTsnChunk.hpp"
#include "RTC/SCTP/packet/chunks/SackChunk.hpp"
#include "RTC/SCTP/public/SctpTypes.hpp"
#include <deque>
#include <set>
#include <span>
#include <vector>
#ifdef MS_TEST
#include <ostream>
#endif

namespace RTC
{
	namespace SCTP
	{
		/**
		 * This class keeps track of outstanding data Chunks (sent, not yet acked)
		 * and handles acking, nacking, rescheduling and abandoning.
		 *
		 * Items are added to this queue as they are sent and will be removed when
		 * the peer acks them using the cumulative TSN ack.
		 */
		class OutstandingData
		{
#ifdef MS_TEST
		public:
			/**
			 * State for DATA Chunks (message fragments) in the queue.
			 *
			 * @remarks
			 * - Used in tests.
			 */
			enum class State : uint8_t
			{
				/**
				 * The chunk has been sent but not received yet (from the sender's point
				 * of view, as no SACK has been received yet that reference this chunk).
				 */
				IN_FLIGHT,
				/**
				 * A SACK has been received which explicitly marked this chunk as missing.
				 * It's now NACKED and may be retransmitted if NACKED enough times.
				 */
				NACKED,
				/**
				 * A chunk that will be retransmitted when possible.
				 */
				TO_BE_RETRANSMITTED,
				/**
				 * A SACK has been received which explicitly marked this chunk as
				 * received.
				 */
				ACKED,
				/**
				 * A chunk whose message has expired or has been retransmitted too many
				 * times (RFC3758). It will not be retransmitted anymore.
				 */
				ABANDONED
			};
#endif

		public:
			/**
			 * Contains variables scoped to a processing of an incoming SACK.
			 */
			struct AckInfo
			{
				explicit AckInfo(Types::UnwrappedTsn cumulativeTsnAck) : highestTsnAcked(cumulativeTsnAck)
				{
				}

				/**
				 * Bytes acked by increasing `cumulativeTsnAck` and `gapAckBlocks`.
				 */
				size_t bytesAcked{ 0 };

				/**
				 * Indicates if this SACK indicates that packet loss has occurred. Just
				 * because a packet is missing in the SACK doesn't necessarily mean that
				 * there is packet loss as that packet might be in-flight and received
				 * out-of-order. But when it has been reported missing consecutive
				 * times, it will eventually be considered "lost" and this will be set.
				 */
				bool hasPacketLoss{ false };

				/**
				 * Highest TSN Newly Acknowledged, an SCTP variable.
				 */
				Types::UnwrappedTsn highestTsnAcked;

				/**
				 * The set of lifecycle IDs that were acked using `cumulativeTsnAck`.
				 */
				std::vector<uint64_t> ackedLifecycleIds;

				/**
				 * The set of lifecycle IDs that were acked, but had been abandoned.
				 */
				std::vector<uint64_t> abandonedLifecycleIds;
			};

		private:
			/**
			 * A fragmented message's DATA Chunk while in the retransmission queue,
			 * and its associated metadata.
			 *
			 * @remarks
			 * - This data structure has been optimized for size, by ordering fields
			 *   to avoid unnecessary padding.
			 */
			class Item
			{
			public:
				enum class NackAction : uint8_t
				{
					NOTHING,
					RETRANSMIT,
					ABANDON
				};

			private:
				enum class Lifecycle : uint8_t
				{
					/**
					 * The chunk is alive (sent, received, etc).
					 */
					ACTIVE,
					/**
					 * The chunk is scheduled to be retransmitted, and will then
					 * transition to become active.
					 */
					TO_BE_RETRANSMITTED,
					/**
					 * The chunk has been abandoned. This is a terminal state.
					 */
					ABANDONED
				};

				enum class AckState : uint8_t
				{
					/**
					 * The chunk is in-flight.
					 */
					UNACKED,
					/**
					 * The chunk has been received and acknowledged.
					 */
					ACKED,
					/**
					 * The chunk has been nacked and is possibly lost.
					 */
					NACKED
				};

			public:
				Item(
				  Types::UnwrappedTsn tsn,
				  uint32_t outgoingMessageId,
				  UserData data,
				  int64_t timeSentUs,
				  uint16_t maxRetransmissions,
				  int64_t expiresAtUs,
				  std::optional<uint64_t> lifecycleId);

				Item(const Item&) = delete;

				Item& operator=(const Item&) = delete;

			public:
				uint32_t GetOutgoingMessageId() const
				{
					return this->outgoingMessageId;
				}

				int64_t GetTimeSentUs() const
				{
					return this->timeSentUs;
				}

				const UserData& GetData() const
				{
					return this->data;
				}

				/**
				 * Acks an item.
				 */
				void Ack();

				/**
				 * Nacks an item. If it has been nacked enough times, or if
				 * `retransmitNow` is set, it might be marked for retransmission. If
				 * the item has reached its max retransmission value or has expired, it
				 * will instead be abandoned. The action performed is indicated as return
				 * value.
				 */
				NackAction Nack(int64_t nowUs, bool retransmitNow);

				/**
				 * Prepares the item to be retransmitted. Sets it as outstanding and
				 * clears all nack counters.
				 *
				 * @param nextTsn - The TSN that will be assigned to the next chunk sent
				 *   after this retransmission.
				 */
				void MarkAsRetransmitted(Types::UnwrappedTsn nextTsn);

				/**
				 * Indicates if a SACK is a valid miss indication for this chunk.
				 *
				 * A SACK can only be used as evidence that a retransmitted chunk was
				 * lost if the SACK was generated by the peer after the retransmission
				 * could have been received, which is when it newly acknowledges a chunk
				 * that was sent after the retransmission.
				 *
				 * This is only applied to retransmitted chunks, as the HTNA algorithm
				 * already guarantees it for the original transmission, except when in
				 * fast recovery and the cumulative TSN ack advances, where all missing
				 * chunks are to be counted.
				 *
				 * @see https://datatracker.ietf.org/doc/html/rfc9260#section-7.2.4
				 *
				 * @param highestTsnNewlyAcked - The highest TSN newly acknowledged by the
				 *   SACK.
				 */
				bool IsMissIndication(Types::UnwrappedTsn highestTsnNewlyAcked) const
				{
					return !HasBeenRetransmitted() || highestTsnNewlyAcked >= this->retransmissionBoundaryTsn;
				}

				/**
				 * Marks this item as abandoned.
				 */
				void Abandon();

				bool IsOutstanding() const
				{
					return this->ackState != AckState::ACKED && this->lifecycle == Lifecycle::ACTIVE;
				}

				bool IsAcked() const
				{
					return this->ackState == AckState::ACKED;
				}

				bool IsNacked() const
				{
					return this->ackState == AckState::NACKED;
				}

				bool IsAbandoned() const
				{
					return this->lifecycle == Lifecycle::ABANDONED;
				}

				/**
				 * Indicates if this chunk should be retransmitted.
				 */
				bool ShouldBeRetransmitted() const
				{
					return this->lifecycle == Lifecycle::TO_BE_RETRANSMITTED;
				}

				/**
				 * Indicates if this chunk has ever been retransmitted.
				 */
				bool HasBeenRetransmitted() const
				{
					return this->numRetransmissions > 0;
				}

				/**
				 * Given the current time, and the current state of this DATA chunk, it
				 * will indicate if it has expired (SCTP Partial Reliability Extension).
				 */
				bool HasExpired(int64_t nowUs) const
				{
					return (this->expiresAtUs != Types::ExpiresAtUsInfinite && this->expiresAtUs <= nowUs);
				}

				std::optional<uint64_t> GetLifecycleId() const
				{
					return this->lifecycleId;
				}

			private:
				const uint32_t outgoingMessageId;
				/**
				 * The actual data to send/retransmit.
				 */
				const UserData data;
				/**
				 * When the packet was sent, and placed in this queue.
				 */
				const int64_t timeSentUs;
				/**
				 * If the message was sent with a maximum number of retransmissions,
				 * this is set to that number. The value zero (0) means that it will
				 * never be retransmitted.
				 */
				const uint16_t maxRetransmissions;
				/**
				 * At this exact microsecond, the item is considered expired. If the
				 * message is not to be expired, this is set to `ExpiresAtUsInfinite`.
				 */
				const int64_t expiresAtUs;
				/**
				 * An optional lifecycle id, which may only be set for the last
				 * fragment.
				 */
				const std::optional<uint64_t> lifecycleId;
				/**
				 * Indicates the life cycle status of this chunk.
				 */
				Lifecycle lifecycle{ Lifecycle::ACTIVE };
				/**
				 * Indicates the presence of this chunk, if it's in flight (UNACKED),
				 * has been received (ACKED) or is possibly lost (NACKED).
				 */
				AckState ackState{ AckState::UNACKED };
				/**
				 * The number of times the DATA chunk has been nacked (by having
				 * received a SACK which doesn't include it). Will be cleared on
				 * retransmissions.
				 */
				uint8_t nackCount{ 0 };
				/**
				 * The number of times the DATA chunk has been retransmitted.
				 */
				uint16_t numRetransmissions{ 0 };
				/**
				 * The value of `GetNextTsn()` at the time of the most recent
				 * transmission of this chunk, i.e. chunks with a TSN at or above this
				 * value were sent after it. Initially the chunk's own TSN + 1, updated
				 * on every retransmission. See `IsMissIndication()`.
				 */
				Types::UnwrappedTsn retransmissionBoundaryTsn;
			};

		public:
			OutstandingData(
			  bool useMessageInterleaving,
			  Types::UnwrappedTsn lastCumulativeTsnAck,
			  std::function<bool(uint16_t /*streamId*/, uint32_t /*outgoingMessageId*/)> discardFromSendQueue);

		public:
			AckInfo HandleSack(
			  int64_t nowUs,
			  Types::UnwrappedTsn cumulativeTsnAck,
			  std::span<const SackChunk::GapAckBlock> gapAckBlocks,
			  bool isInFastRecovery);

			/**
			 * Returns as many of the chunks that are eligible for fast retransmissions
			 * and that would fit in a single packet of `maxLength`. Any chunks
			 * encountered that have expired at `nowUs` are abandoned instead of being
			 * returned. The eligible chunks that didn't fit will be marked for
			 * (normal) retransmission and will not be returned if this method is
			 * called again.
			 */
			std::vector<std::pair<uint32_t /*tsn*/, UserData>> GetChunksToBeFastRetransmitted(
			  int64_t nowUs, size_t maxLength);

			/**
			 * Given `maxLength` of space left in a packet, returns the chunks that can
			 * be added to it. Any chunks encountered that have expired at `nowUs` are
			 * abandoned (along with all other fragments of the same message).
			 */
			std::vector<std::pair<uint32_t /*tsn*/, UserData>> GetChunksToBeRetransmitted(
			  int64_t nowUs, size_t maxLength);

			/**
			 * How many inflight bytes there are, as sent on the wire as packets.
			 */
			size_t GetUnackedPacketBytes() const
			{
				return this->unackedPacketBytes;
			}

			/**
			 * How many inflight bytes there are, counting only the payload.
			 */
			size_t GetUnackedPayloadBytes() const
			{
				return this->unackedPayloadBytes;
			}

			/**
			 * Returns the number of DATA chunks that are in-flight (not acked or
			 * nacked).
			 */
			size_t GetUnackedItems() const
			{
				return this->unackedItems;
			}

			/**
			 * Given the current time `nowUs`, expire and abandon outstanding (sent
			 * at least once) chunks that have a limited lifetime.
			 */
			void ExpireOutstandingChunks(int64_t nowUs);

			bool IsEmpty() const
			{
				return this->outstandingData.empty();
			}

			bool HasDataToBeFastRetransmitted() const
			{
				return !this->toBeFastRetransmitted.empty();
			}

			bool HasDataToBeRetransmitted() const
			{
				return !this->toBeRetransmitted.empty() || !this->toBeFastRetransmitted.empty();
			}

			Types::UnwrappedTsn GetLastCumulativeTsnAck() const
			{
				return this->lastCumulativeTsnAck;
			}

			Types::UnwrappedTsn GetNextTsn() const
			{
				return GetHighestOutstandingTsn().GetNextValue();
			}

			Types::UnwrappedTsn GetHighestOutstandingTsn() const;

			/**
			 * Schedules `data` to be sent, with the provided partial reliability
			 * parameters. Returns the TSN if the item was actually added and
			 * scheduled to be sent, and `std::nullopt` if it shouldn't be sent.
			 */
			std::optional<Types::UnwrappedTsn> Insert(
			  uint32_t outgoingMessageId,
			  const UserData& data,
			  int64_t timeSentUs,
			  uint16_t maxRetransmissions         = Types::MaxRetransmitsNoLimit,
			  int64_t expiresAtUs                 = Types::ExpiresAtUsInfinite,
			  std::optional<uint64_t> lifecycleId = std::nullopt);

			/**
			 * Nacks all outstanding data.
			 */
			void NackAll(int64_t nowUs);

			/**
			 * Adds a FORWARD-TSN chunk to the given packet and returns it, or returns
			 * `nullptr` without adding anything if it would be a rate limited
			 * duplicate or if it does not fit in the packet.
			 *
			 * @param rateLimitedTsn - The new cumulative TSN that must not be sent
			 *   again yet, or `std::nullopt` if no such TSN is being rate limited.
			 */
			const ForwardTsnChunk* AddForwardTsn(
			  Packet* packet, std::optional<uint32_t> rateLimitedTsn = std::nullopt) const;

			/**
			 * Adds an I-FORWARD-TSN chunk to the given packet and returns it, or
			 * returns `nullptr` without adding anything if it would be a rate limited
			 * duplicate or if it does not fit in the packet.
			 *
			 * @param rateLimitedTsn - The new cumulative TSN that must not be sent
			 *   again yet, or `std::nullopt` if no such TSN is being rate limited.
			 */
			const IForwardTsnChunk* AddIForwardTsn(
			  Packet* packet, std::optional<uint32_t> rateLimitedTsn = std::nullopt) const;

			/**
			 * Given the current time and a TSN, it returns the measured RTT between
			 * when the chunk was sent and now. It takes into account Karn's
			 * algorithm, so if the chunk has ever been retransmitted, it will return
			 * `std::nullopt`.
			 */
			std::optional<int64_t> MeasureRttUs(int64_t nowUs, Types::UnwrappedTsn tsn) const;

			/**
			 * Returns true if the next chunk that is not acked by the peer has been
			 * abandoned, which means that a FORWARD-TSN should be sent.
			 */
			bool ShouldSendForwardTsn() const;

			/**
			 * Called when an outgoing stream reset is sent, marking the last assigned
			 * TSN as a breakpoint that a FORWARD-TSN shouldn't cross.
			 */
			void BeginResetStreams();

#ifdef MS_TEST
			/**
			 * Returns the internal state of all queued chunks.
			 *
			 * @remarks
			 * - Used in tests.
			 */
			std::vector<std::pair<uint32_t /*tsn*/, State>> GetChunkStatesForTesting() const;
#endif

		private:
			/**
			 * Returns how large a chunk will be, serialized, carrying the data.
			 */
			size_t GetSerializedChunkLength(const UserData& data) const;

			Item& GetItem(Types::UnwrappedTsn tsn);

			const Item& GetItem(Types::UnwrappedTsn tsn) const;

			/**
			 * Given a `cumulativeTsnAck` from an incoming SACK, will remove those
			 * items in the retransmission queue up until this value and will update
			 * `ackInfo` by setting `this->lastCumulativeTsnAck`.
			 */
			void RemoveAcked(Types::UnwrappedTsn cumulativeTsnAck, AckInfo& ackInfo);

			/**
			 * Will mark the chunks covered by the `gapAckBlocks` from an incoming
			 * SACK as "acked" and update `ackInfo`.
			 */
			void AckGapBlocks(
			  Types::UnwrappedTsn cumulativeTsnAck,
			  std::span<const SackChunk::GapAckBlock> gapAckBlocks,
			  AckInfo& ackInfo);

			/**
			 * Mark chunks reported as "missing", as "nacked" or "to be retransmitted"
			 * depending how many times this has happened. Only packets up until
			 * `ackInfo.highestTsnAcked` (highest TSN newly acknowledged) are
			 * nacked/retransmitted. The method will set `ackInfo.hasPacketLoss`.
			 */
			void NackBetweenAckBlocks(
			  int64_t nowUs,
			  Types::UnwrappedTsn cumulativeTsnAck,
			  std::span<const SackChunk::GapAckBlock> gapAckBlocks,
			  bool isInFastRecovery,
			  bool cumulativeTsnAckedAdvanced,
			  AckInfo& ackInfo);

			/**
			 * Process the acknowledgement of the chunk referenced by `item` and
			 * updates state in `ackInfo` and the object's state.
			 */
			void AckChunk(AckInfo& ackInfo, Types::UnwrappedTsn tsn, Item& item);

			/**
			 * Helper method to process an incoming nack of an item and perform the
			 * correct operations given the action indicated when nacking an item
			 * (e.g. retransmitting or abandoning). The return value indicate if an
			 * action was performed, meaning that packet loss was detected and acted
			 * upon. If `doFastRetransmit` is set and if the item has been nacked
			 * sufficiently many times so that it should be retransmitted, this will
			 * schedule it to be "fast retransmitted", i.e. retransmitted without
			 * regard to cwnd. This is done for losses detected by SACKs, but not for
			 * those detected by T3-rtx expiry.
			 *
			 * @remarks
			 * - Note that since nacking an item may result in it becoming abandoned,
			 *   which in turn could alter `this->outstandingData`, any iterators are
			 *   invalidated after having called this method.
			 */
			bool NackItem(int64_t nowUs, Types::UnwrappedTsn tsn, bool retransmitNow, bool doFastRetransmit);

			/**
			 * Given that a message fragment, `item` has been abandoned, abandon all
			 * other fragments that share the same message - both never-before-sent
			 * fragments that are still in the SendQueue and outstanding chunks.
			 */
			void AbandonAllFor(const OutstandingData::Item& item);

			/**
			 * Extracts chunks from `chunks` that can fit within `maxLength` bytes.
			 * Any chunk encountered that has expired at `nowUs` is abandoned along
			 * with all other fragments of its message.
			 */
			std::vector<std::pair<uint32_t /*tsn*/, UserData>> ExtractChunksThatCanFit(
			  int64_t nowUs, std::set<Types::UnwrappedTsn>& chunks, size_t maxLength);

			void AssertIsConsistent() const;

		private:
			/**
			 * Whether I-DATA chunks are used instead of DATA chunks.
			 */
			const bool useMessageInterleaving;
			/**
			 * The size of the data chunk (DATA/I-DATA) header that is used.
			 */
			const size_t dataChunkHeaderLength;
			/**
			 * The last cumulative TSN ack number.
			 */
			Types::UnwrappedTsn lastCumulativeTsnAck;
			/**
			 * Callback when to discard items from the send queue.
			 */
			const std::function<bool(uint16_t /*streamId*/, uint32_t /*outgoingMessageId*/)> discardFromSendQueue;
			/**
			 * Outstanding items. If non-empty, the first element has
			 * `TSN=this->lastCumulativeTsnAck + 1` and the following items are in
			 * strict increasing TSN order. The last item has
			 * `TSN=GetHighestOutstandingTsn()`.
			 */
			std::deque<Item> outstandingData;
			/**
			 * The number of bytes that are in-flight, counting only the payload.
			 */
			size_t unackedPayloadBytes{ 0 };
			/**
			 * The number of bytes that are in-flight, as sent on the wire (as
			 * packets).
			 */
			size_t unackedPacketBytes{ 0 };
			/**
			 * The number of DATA chunks that are in-flight (sent but not yet acked
			 * or nacked).
			 */
			size_t unackedItems{ 0 };
			/**
			 * Data chunks that are eligible for fast retransmission.
			 */
			std::set<Types::UnwrappedTsn> toBeFastRetransmitted;
			/**
			 * Data chunks that are to be retransmitted.
			 */
			std::set<Types::UnwrappedTsn> toBeRetransmitted;
			/**
			 * When a stream reset has begun, the "next TSN to assign" is added to
			 * this set, and removed when the cum-ack TSN reaches it. This is used
			 * to limit a FORWARD-TSN to reset streams past a "stream reset last
			 * assigned TSN".
			 * NOTE: dcsctp uses `webrtc::flat_set<UnwrappedTSN>` type which is more
			 * efficient in read operations.
			 */
			std::set<Types::UnwrappedTsn> streamResetBreakpointTsns;
		};

#ifdef MS_TEST
		/**
		 * For logging purposes in Catch2 tests.
		 */
		inline std::ostream& operator<<(std::ostream& os, OutstandingData::State state)
		{
			switch (state)
			{
				case OutstandingData::State::IN_FLIGHT:
				{
					return os << "IN_FLIGHT";
				}

				case OutstandingData::State::NACKED:
				{
					return os << "NACKED";
				}

				case OutstandingData::State::TO_BE_RETRANSMITTED:
				{
					return os << "TO_BE_RETRANSMITTED";
				}

				case OutstandingData::State::ACKED:
				{
					return os << "ACKED";
				}

				case OutstandingData::State::ABANDONED:
				{
					return os << "ABANDONED";
				}

				default:
				{
					return os << "UNKNOWN(" << static_cast<int>(state) << ")";
				}
			}
		}

		/**
		 * For Catch2 to print it nicely.
		 */
		inline std::ostream& operator<<(
		  std::ostream& os, const std::pair<uint32_t, OutstandingData::State>& s)
		{
			const auto& [tsn, state] = s;

			return os << "{tsn:" << tsn << ", state:" << state << "}";
		}
#endif
	} // namespace SCTP
} // namespace RTC

#endif
