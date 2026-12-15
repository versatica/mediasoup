#ifndef MS_RTC_SCTP_TRANSMISSION_CONTROL_BLOCK_HPP
#define MS_RTC_SCTP_TRANSMISSION_CONTROL_BLOCK_HPP

#include "common.hpp"
#include "handles/BackoffTimerHandleInterface.hpp"
#include "RTC/SCTP/association/AssociationListenerDeferrer.hpp"
#include "RTC/SCTP/association/HeartbeatHandler.hpp"
#include "RTC/SCTP/association/NegotiatedCapabilities.hpp"
#include "RTC/SCTP/association/PacketSender.hpp"
#include "RTC/SCTP/association/StreamResetHandler.hpp"
#include "RTC/SCTP/association/TransmissionControlBlockContextInterface.hpp"
#include "RTC/SCTP/packet/Packet.hpp"
#include "RTC/SCTP/public/SctpOptions.hpp"
#include "RTC/SCTP/rx/DataTracker.hpp"
#include "RTC/SCTP/rx/ReassemblyQueue.hpp"
#include "RTC/SCTP/tx/RetransmissionErrorCounter.hpp"
#include "RTC/SCTP/tx/RetransmissionQueue.hpp"
#include "RTC/SCTP/tx/RetransmissionTimeout.hpp"
#include "RTC/SCTP/tx/SendQueueInterface.hpp"
#include "SharedInterface.hpp"
#include <string_view>
#include <vector>

namespace RTC
{
	namespace SCTP
	{
		/**
		 * The Transmission Control Block (TCB) represents an SCTP connection with
		 * a peer and holds all its state.
		 *
		 * @see https://datatracker.ietf.org/doc/html/rfc9260#section-14
		 */
		class TransmissionControlBlock : public TransmissionControlBlockContextInterface,
		                                 public RetransmissionQueue::Listener,
		                                 public BackoffTimerHandleInterface::Listener
		{
		public:
			TransmissionControlBlock(
			  TransmissionControlBlockContextInterface::Listener* listener,
			  AssociationListenerDeferrer& associationListenerDeferrer,
			  const SctpOptions& sctpOptions,
			  SharedInterface* shared,
			  SendQueueInterface& sendQueue,
			  PacketSender& packetSender,
			  uint32_t localVerificationTag,
			  uint32_t remoteVerificationTag,
			  uint32_t localInitialTsn,
			  uint32_t remoteInitialTsn,
			  uint32_t remoteAdvertisedReceiverWindowCredit,
			  uint64_t tieTag,
			  const NegotiatedCapabilities& negotiatedCapabilities,
			  size_t maxPacketLength,
			  std::function<bool()> isAssociationEstablished);

			~TransmissionControlBlock() override;

		public:
			void Dump(int indentation = 0) const;

			/**
			 * @remarks
			 * - Implements `TransmissionControlBlockContextInterface`.
			 */
			bool IsAssociationEstablished() const override
			{
				return this->isAssociationEstablished();
			}

			/**
			 * The value of the Initiate Tag field we put in our INIT or INIT-ACK
			 * chunk. Packets sent by the remote peer must include this value in
			 * their Verification Tag field.
			 */
			uint32_t GetLocalVerificationTag() const
			{
				return this->localVerificationTag;
			}

			/**
			 * The value of the Initiate Tag field the peer put in its INIT or
			 * INIT-ACK chunk. Packets sent by us to the peer must include this value
			 * in their Verification Tag field.
			 */
			uint32_t GetRemoteVerificationTag() const
			{
				return this->remoteVerificationTag;
			}

			/**
			 * The value of the Initial TSN field we put in our INIT or INIT-ACK
			 * chunk.
			 *
			 * @remarks
			 * - Implements `TransmissionControlBlockContextInterface`.
			 */
			uint32_t GetLocalInitialTsn() const override
			{
				return this->localInitialTsn;
			}

			/**
			 * The value of the Initial TSN field the peer put in its INIT or
			 * INIT-ACK chunk.
			 *
			 * @remarks
			 * - Implements `TransmissionControlBlockContextInterface`.
			 */
			uint32_t GetRemoteInitialTsn() const override
			{
				return this->remoteInitialTsn;
			}

			/**
			 * The value of the Advertised Receiver Window Credit field the peer put in
			 * its INIT or INIT-ACK chunk.
			 */
			uint32_t GetRemoteAdvertisedReceiverWindowCredit() const
			{
				return this->remoteAdvertisedReceiverWindowCredit;
			}

			/**
			 * Tie-Tag used as a nonce when connecting.
			 */
			uint64_t GetTieTag() const
			{
				return this->tieTag;
			}

			/**
			 * Negotiated association capabilities.
			 */
			const NegotiatedCapabilities& GetNegotiatedCapabilities() const
			{
				return this->negotiatedCapabilities;
			}

			/**
			 * @remarks
			 * - Implements `TransmissionControlBlockContextInterface`.
			 */
			void ObserveRttUs(int64_t rttUs) override;

			size_t GetCwnd() const
			{
				return this->retransmissionQueue.GetCwnd();
			}

			/**
			 * @remarks
			 * - Implements `TransmissionControlBlockContextInterface`.
			 */
			int64_t GetCurrentRtoUs() const override
			{
				return this->rto.GetRtoUs();
			}

			int64_t GetCurrentSrttUs() const
			{
				return this->rto.GetSrttUs();
			}

			bool HasRttMeasurement() const
			{
				return this->rto.HasRttMeasurement();
			}

			/**
			 * @remarks
			 * - Implements `TransmissionControlBlockContextInterface`.
			 */
			std::unique_ptr<Packet> CreatePacket() const override;

			std::unique_ptr<Packet> CreatePacketWithVerificationTag(uint32_t verificationTag) const;

			/**
			 * @remarks
			 * - Implements `TransmissionControlBlockContextInterface`.
			 */
			bool SendPacket(Packet* packet) override;

			DataTracker& GetDataTracker()
			{
				return this->dataTracker;
			}

			ReassemblyQueue& GetReassemblyQueue()
			{
				return this->reassemblyQueue;
			}

			RetransmissionQueue& GetRetransmissionQueue()
			{
				return this->retransmissionQueue;
			}

			StreamResetHandler& GetStreamResetHandler()
			{
				return this->streamResetHandler;
			}

			HeartbeatHandler& GetHeartbeatHandler()
			{
				return this->heartbeatHandler;
			}

			/**
			 * Will be set while the association is in COOKIE_ECHOED state. In this
			 * state, there can only be a single packet outstanding, and it must
			 * contain the COOKIE-ECHO chunk as the first chunk in that packet, until
			 * the COOKIE-ACK has been received, which will make the socket call
			 * `ClearRemoteStateCookie()`.
			 */
			void SetRemoteStateCookie(std::vector<uint8_t> remoteStateCookie);

			/**
			 * Called when the COOKIE-ACK chunk has been received, to allow further
			 * packets to be sent.
			 */
			void ClearRemoteStateCookie();

			bool HasRemoteStateCookie() const
			{
				return this->remoteStateCookie.has_value();
			}

			/**
			 * Sends a SACK chunk, if there is a need to.
			 */
			void MaySendSackChunk();

			/**
			 * May add a FORWARD-TSN or I-FORWARD-TSN chunk to the given packet if it
			 * is needed. One that advances the cumulative TSN is always added, while a
			 * duplicate of the last one sent is rate limited.
			 */
			void MayAddForwardTsnChunk(Packet* packet, int64_t nowUs);

			void MaySendFastRetransmit(int64_t nowUs);

			/**
			 * Creates and fills packets with control and DATA/I-DATA chunks, and sends
			 * them as much as can be allowed by the congestion control algorithm.
			 *
			 * @remarks
			 * - If `this->remoteStateCookie` is present, then only one packet will be
			 *   sent, with this chunk as the first chunk.
			 * - Cannot pass `addCookieAckChunk=true` if `this->remoteStateCookie` is
			 *   present (will throw).
			 */
			void SendBufferedPackets(int64_t nowUs, bool addCookieAckChunk = false);

			/**
			 * @remarks
			 * - Implements `TransmissionControlBlockContextInterface`.
			 */
			bool IncrementTxErrorCounter(std::string_view reason) override
			{
				const bool withinLimit = this->txErrorCounter.Increment(reason);

				if (!withinLimit)
				{
					// NOTE: This closes (and destroys) this TCB synchronously. It's safe to
					// do so from within a timer handler because the handler sets the
					// BackoffTimerHandle `stop` flag and doesn't touch any member
					// afterwards, so the (now destroyed) firing timer won't be accessed.
					this->listener->OnTransmissionControlBlockTooManyTxErrors();
				}

				// NOTE: `withinLimit` is a local, so this is safe even if `this` was
				// destroyed above.
				return withinLimit;
			}

			/**
			 * @remarks
			 * - Implements `TransmissionControlBlockContextInterface`.
			 */
			void ClearTxErrorCounter() override
			{
				this->txErrorCounter.Clear();
			}

			/**
			 * @remarks
			 * - Implements `TransmissionControlBlockContextInterface`.
			 */
			bool HasTooManyTxErrors() const override
			{
				return this->txErrorCounter.IsExhausted();
			}

		private:
			void OnT3RtxTimer(int64_t& baseTimeoutMs, bool& stop);

			void OnDelayedAckTimer(int64_t& baseTimeoutMs, bool& stop);

		public:
			// Pure virtual methods inherited from RetransmissionQueue::Listener.

			void OnRetransmissionQueueNewRttUs(int64_t newRttUs) override;

			void OnRetransmissionQueueClearRetransmissionCounter() override;

		public:
			// Pure virtual methods inherited from BackoffTimerHandleInterface::Listener.

			void OnBackoffTimer(
			  BackoffTimerHandleInterface* backoffTimer, int64_t& baseTimeoutMs, bool& stop) override;

		private:
			TransmissionControlBlockContextInterface::Listener* const listener;
			AssociationListenerDeferrer& associationListenerDeferrer;
			const SctpOptions sctpOptions;
			SharedInterface* const shared;
			PacketSender& packetSender;
			const uint32_t localVerificationTag;
			const uint32_t remoteVerificationTag;
			const uint32_t localInitialTsn;
			const uint32_t remoteInitialTsn;
			const uint32_t remoteAdvertisedReceiverWindowCredit;
			/**
			 * Nonce, used to detect reconnections.
			 */
			const uint64_t tieTag;
			const NegotiatedCapabilities negotiatedCapabilities;
			/**
			 * Max SCTP packet length.
			 */
			const size_t maxPacketLength;
			const std::function<bool()> isAssociationEstablished;
			/**
			 * The data retransmission timer.
			 */
			const std::unique_ptr<BackoffTimerHandleInterface> t3RtxTimer;
			/**
			 * Delayed ack timer, which triggers when acks should be sent (when
			 * delayed).
			 */
			const std::unique_ptr<BackoffTimerHandleInterface> delayedAckTimer;
			RetransmissionTimeout rto;
			RetransmissionErrorCounter txErrorCounter;
			DataTracker dataTracker;
			ReassemblyQueue reassemblyQueue;
			RetransmissionQueue retransmissionQueue;
			StreamResetHandler streamResetHandler;
			HeartbeatHandler heartbeatHandler;
			/**
			 * Rate limiting of duplicate FORWARD-TSN. A FORWARD-TSN with the same
			 * cumulative TSN as `lastSentForwardTsn` can be sent at or after this
			 * timestamp.
			 */
			int64_t limitForwardTsnUntilUs{ 0 };
			uint32_t lastSentForwardTsn{ this->localInitialTsn - 1 };
			/**
			 * Only valid when state is `State::COOKIE_ECHOED`. In this state, the
			 * association must wait for COOKIE-ACK to continue sending any packets (not
			 * including a COOKIE-ECHO). So if this state cookie is present, the
			 * `SendBufferedPackets()` method will always only send one packet, with
			 * a `CookieEchoChunk` containing this cookie as the first chunk in the
			 * packet.
			 */
			std::optional<std::vector<uint8_t>> remoteStateCookie;
		};
	} // namespace SCTP
} // namespace RTC

#endif
