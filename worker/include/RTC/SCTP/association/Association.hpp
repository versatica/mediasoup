#ifndef MS_RTC_SCTP_ASSOCIATION_HPP
#define MS_RTC_SCTP_ASSOCIATION_HPP

#include "common.hpp"
#include "handles/BackoffTimerHandleInterface.hpp"
#include "RTC/SCTP/association/AssociationListenerDeferrer.hpp"
#include "RTC/SCTP/association/NegotiatedCapabilities.hpp"
#include "RTC/SCTP/association/PacketSender.hpp"
#include "RTC/SCTP/association/StateCookie.hpp"
#include "RTC/SCTP/association/TransmissionControlBlock.hpp"
#include "RTC/SCTP/packet/Chunk.hpp"
#include "RTC/SCTP/packet/Packet.hpp"
#include "RTC/SCTP/packet/chunks/AbortAssociationChunk.hpp"
#include "RTC/SCTP/packet/chunks/AnyDataChunk.hpp"
#include "RTC/SCTP/packet/chunks/AnyForwardTsnChunk.hpp"
#include "RTC/SCTP/packet/chunks/AnyInitChunk.hpp"
#include "RTC/SCTP/packet/chunks/CookieAckChunk.hpp"
#include "RTC/SCTP/packet/chunks/CookieEchoChunk.hpp"
#include "RTC/SCTP/packet/chunks/DataChunk.hpp"
#include "RTC/SCTP/packet/chunks/ForwardTsnChunk.hpp"
#include "RTC/SCTP/packet/chunks/HeartbeatAckChunk.hpp"
#include "RTC/SCTP/packet/chunks/HeartbeatRequestChunk.hpp"
#include "RTC/SCTP/packet/chunks/IDataChunk.hpp"
#include "RTC/SCTP/packet/chunks/IForwardTsnChunk.hpp"
#include "RTC/SCTP/packet/chunks/InitAckChunk.hpp"
#include "RTC/SCTP/packet/chunks/InitChunk.hpp"
#include "RTC/SCTP/packet/chunks/OperationErrorChunk.hpp"
#include "RTC/SCTP/packet/chunks/ReConfigChunk.hpp"
#include "RTC/SCTP/packet/chunks/SackChunk.hpp"
#include "RTC/SCTP/packet/chunks/ShutdownAckChunk.hpp"
#include "RTC/SCTP/packet/chunks/ShutdownChunk.hpp"
#include "RTC/SCTP/packet/chunks/ShutdownCompleteChunk.hpp"
#include "RTC/SCTP/packet/chunks/UnknownChunk.hpp"
#include "RTC/SCTP/public/AssociationInterface.hpp"
#include "RTC/SCTP/public/AssociationListenerInterface.hpp"
#include "RTC/SCTP/public/AssociationMetrics.hpp"
#include "RTC/SCTP/public/Message.hpp"
#include "RTC/SCTP/public/SctpOptions.hpp"
#include "RTC/SCTP/public/SctpTypes.hpp"
#include "RTC/SCTP/tx/RoundRobinSendQueue.hpp"
#include "SharedInterface.hpp"
#include <FBS/sctpParameters.h>
#include <span>
#include <string_view>
#include <vector>

namespace RTC
{
	namespace SCTP
	{
		/**
		 * This is the implementation of the `AssociationInterface`.
		 */
		class Association : public AssociationInterface,
		                    public PacketSender::Listener,
		                    public BackoffTimerHandleInterface::Listener,
		                    public TransmissionControlBlockContextInterface::Listener
		{
		private:
			/**
			 * Length of the per-association random secret key used to authenticate the
			 * State Cookies we generate when `SctpOptions::requireAuthenticatedCookie`
			 * is enabled.
			 */
			static constexpr size_t StateCookieSecretLength{ 32 };

		public:
			/**
			 * Internal SCTP association state. This is different from the public SCTP
			 * association state (`SCTP::Types::AssociationState`).
			 */
			enum class State : uint8_t
			{
				NEW,
				CLOSED,
				COOKIE_WAIT,
				// NOTE: TCB is valid in these states:
				COOKIE_ECHOED,
				ESTABLISHED,
				SHUTDOWN_PENDING,
				SHUTDOWN_SENT,
				SHUTDOWN_RECEIVED,
				SHUTDOWN_ACK_SENT
			};

			/**
			 * Struct holding local verification tag and initial TSN between having
			 * sent the INIT chunk until the connection is established (there is no
			 * TCB in between).
			 *
			 * @remarks
			 * - This is how dcSCTP does, despite RFC 9260 states that the TCB should
			 *   also be created when an INIT chunk is sent.
			 */
			struct PreTransmissionControlBlock
			{
				uint32_t localVerificationTag{ 0 };
				uint32_t localInitialTsn{ 0 };
			};

			/**
			 * Metrics that are directly filled by the `Association` class.
			 *
			 * @remarks
			 * - This struct is a subset of the public `AssociationMetrics` struct.
			 */
			struct AssociationPrivateMetrics
			{
				uint64_t txPacketsCount{ 0 };
				uint64_t txMessagesCount{ 0 };
				uint64_t rxPacketsCount{ 0 };
				uint64_t rxMessagesCount{ 0 };
				Types::SctpImplementation peerImplementation{ Types::SctpImplementation::UNKNOWN };
				uint16_t negotiatedMaxOutboundStreams{ 0 };
				uint16_t negotiatedMaxInboundStreams{ 0 };
				bool usesPartialReliability{ false };
				bool usesMessageInterleaving{ false };
				bool usesReConfig{ false };
				bool usesZeroChecksum{ false };
			};

		public:
			static constexpr std::string_view StateToString(State state)
			{
				// NOTE: We cannot use MS_TRACE() here because clang in Linux will
				// complain about "read of non-constexpr variable 'configuration' is not
				// allowed in a constant expression".

				switch (state)
				{
					case State::NEW:
					{
						return "NEW";
					}

					case State::CLOSED:
					{
						return "CLOSED";
					}

					case State::COOKIE_WAIT:
					{
						return "COOKIE_WAIT";
					}

					case State::COOKIE_ECHOED:
					{
						return "COOKIE_ECHOED";
					}

					case State::ESTABLISHED:
					{
						return "ESTABLISHED";
					}

					case State::SHUTDOWN_PENDING:
					{
						return "SHUTDOWN_PENDING";
					}

					case State::SHUTDOWN_SENT:
					{
						return "SHUTDOWN_SENT";
					}

					case State::SHUTDOWN_RECEIVED:
					{
						return "SHUTDOWN_RECEIVED";
					}

					case State::SHUTDOWN_ACK_SENT:
					{
						return "SHUTDOWN_ACK_SENT";
					}

						NO_DEFAULT();
				}
			}

		public:
			/**
			 * @param mayConnectOnReceivedSctpData - Whether `MayConnect()` should be
			 *   called when SCTP data is received. This is always true in production
			 *   (the association auto-initiates the connection as soon as the
			 *   transport is ready or data arrives). It's only set to false in tests
			 *   that need a purely passive peer to mimic dcsctp's asymmetric
			 *   handshake.
			 */
			Association(
			  const SctpOptions& sctpOptions,
			  AssociationListenerInterface* listener,
			  SharedInterface* shared,
			  bool isDataChannel,
			  bool mayConnectOnReceivedSctpData);

			~Association() override;

		public:
			void Dump(int indentation = 0) const override;

			flatbuffers::Offset<FBS::SctpParameters::SctpParameters> FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) const override;

			Types::AssociationState GetAssociationState() const override;

			/**
			 * May invoke `Connect()` but only if the parent transport is ready for
			 * SCTP transmission (e.g. the `WebRtcTransport` has ICE and DTLS connected).
			 */
			void MayConnect() override;

			/**
			 * Initiate the SCTP association with the remote peer. It sends an INIT
			 * chunk.
			 *
			 * @remarks
			 * - The SCTP association must be in New state.
			 * - Despite this method is public, it's never invoked since `MayConnect()`
			 *   method is invoked instead.
			 */
			void Connect() override;

			/**
			 * Gracefully shuts down the association and sends all outstanding data.
			 * This is an asynchronous operation and `OnAssociationClosed()` will be
			 * called on success.
			 *
			 * @remarks
			 * - libwebrtc never calls the corresponding `DcSctpSocket::Shutdown()`
			 *   method due to a bug and hence we shouldn't either.
			 *
			 * @see https://issues.webrtc.org/issues/42222897
			 */
			void Shutdown() override;

			/**
			 * Closes the association non-gracefully. Will send ABORT if the connection
			 * is not already closed. No callbacks will be made after `Close()` has
			 * returned. However, before `Close()` returns, it may have called
			 * `OnAssociationClosed()` or `OnAssociationFailed()` callbacks.
			 */
			void Close() override;

			/**
			 * Retrieves the latest metrics. If the association is not fully connected,
			 * `std::nullopt` will be returned.
			 */
			std::optional<AssociationMetrics> MakeMetrics() const override;

			/**
			 * Returns the currently set priority for an outgoing stream. The initial
			 * value, when not set, is `SctpOptions::defaultStreamPriority`.
			 */
			uint16_t GetStreamPriority(uint16_t streamId) const override;

			/**
			 * Sets the priority of an outgoing stream. The initial value, when not
			 * set, is `SctpOptions::defaultStreamPriority`.
			 */
			void SetStreamPriority(uint16_t streamId, uint16_t priority) override;

			/**
			 * Sets the maximum size of sent messages. The initial value, when not
			 * set, is `SctpOptions::maxSendMessageSize`.
			 */
			void SetMaxSendMessageSize(size_t maxMessageSize) override;

			/**
			 * Returns the number of bytes of data currently queued to be sent in
			 * total.
			 */
			size_t GetTotalBufferedAmount() const override;

			/**
			 * Returns the number of bytes of data currently queued to be sent on a
			 * given stream.
			 */
			size_t GetStreamBufferedAmount(uint16_t streamId) const override;

			/**
			 * Returns the number of buffered outgoing bytes that is considered "low"
			 * for a given stream. See `SetStreamBufferedAmountLowThreshold()`.
			 */
			size_t GetStreamBufferedAmountLowThreshold(uint16_t streamId) const override;

			/**
			 * Specifies the number of bytes of buffered outgoing data that is
			 * considered "low" for a given stream, which will trigger
			 * `OnAssociationStreamBufferedAmountLow()` event. The default value is 0.
			 */
			void SetStreamBufferedAmountLowThreshold(uint16_t streamId, size_t bytes) override;

			/**
			 * Resetting streams is an asynchronous operation and the results will be
			 * notified using `OnAssociationStreamsResetPerformed()` on success and
			 * `OnAssociationStreamsResetFailed()` on failure.
			 *
			 * When it's known that the peer has reset its own outgoing streams,
			 * `OnAssociationInboundStreamsReset()` is called.
			 *
			 * Resetting streams can only be done on an established association that
			 * supports stream resetting. Calling this method on e.g. a closed SCTP
			 * association or streams that don't support resetting will not perform
			 * any operation.
			 *
			 * @remarks
			 * - Only outbound streams can be reset.
			 * - Resetting a stream will also remove all queued messages on those
			 *   streams, but will ensure that the currently sent message (if any) is
			 *   fully sent before closing the stream.
			 */
			Types::ResetStreamsStatus ResetStreams(std::span<const uint16_t> outboundStreamIds) override;

			/**
			 * Sends an SCTP message using the provided send options. Sending a message
			 * is an asynchronous operation, and the `OnAssociationError()` callback
			 * may be invoked to indicate any errors in sending the message.
			 *
			 * The association does not have to be established before calling this
			 * method. If it's called before there is an established association, the
			 * message will be queued.
			 *
			 * @remarks
			 * - Copy constructor is disabled and there is a move constructor. That's
			 *   why we don't pass a reference here. We could pass `Message&&` but that
			 *   opens the door to bugs.
			 */
			Types::SendMessageStatus SendMessage(
			  Message message, const SendMessageOptions& sendMessageOptions) override;

			/**
			 * Sends SCTP messages using the provided send options. Sending a message
			 * is an asynchronous operation, and the `OnAssociationError()` callback
			 * may be invoked to indicate any errors in sending a message.
			 *
			 * The association does not have to be established before calling this
			 * method. If it's called before there is an established association, the
			 * message will be queued.
			 *
			 * This has identical semantics to `SendMessage()`, except that it may
			 * coalesce many messages into a single SCTP packet if they would fit.
			 *
			 * @remarks
			 * - Same as in `SendMessage()`.
			 */
			std::vector<Types::SendMessageStatus> SendManyMessages(
			  std::span<Message> messages, const SendMessageOptions& sendMessageOptions) override;

			/**
			 * Receives SCTP data (hopefully an SCTP packet) from the remote peer.
			 */
			void ReceiveSctpData(const uint8_t* data, size_t len, int64_t receivedAtUs) override;

			/**
			 * Get negotiated max outbound streams. Returns 0 if the association is
			 * not yet connected.
			 */
			uint16_t GetNegotiatedMaxOutboundStreams() const override;

			/**
			 * Get negotiated max inbound streams. Returns 0 if the association is
			 * not yet connected.
			 */
			uint16_t GetNegotiatedMaxInboundStreams() const override;

			bool IsDataChannel() const override
			{
				return this->isDataChannel;
			}

		private:
			void InternalClose(Types::ErrorKind errorKind, std::string_view message);

			void SetState(State state, std::string_view message);

			/**
			 * Whether the association is in SHUTDOWN_PENDING, SHUTDOWN_SENT,
			 * SHUTDOWN_RECEIVED or SHUTDOWN_ACK_SENT state.
			 */
			bool IsShuttingDown() const
			{
				return (
				  this->state == State::SHUTDOWN_PENDING || this->state == State::SHUTDOWN_SENT ||
				  this->state == State::SHUTDOWN_RECEIVED || this->state == State::SHUTDOWN_ACK_SENT);
			}

			void AddCapabilitiesParametersToInitOrInitAckChunk(AnyInitChunk* chunk) const;

			void CreateTransmissionControlBlock(
			  uint32_t localVerificationTag,
			  uint32_t remoteVerificationTag,
			  uint32_t localInitialTsn,
			  uint32_t remoteInitialTsn,
			  uint32_t remoteAdvertisedReceiverWindowCredit,
			  uint64_t tieTag,
			  const NegotiatedCapabilities& negotiatedCapabilities);

			std::unique_ptr<Packet> CreatePacket() const;

			std::unique_ptr<Packet> CreatePacketWithVerificationTag(uint32_t verificationTag) const;

			void SendInitChunk();

			void SendShutdownChunk();

			void SendShutdownAckChunk();

			/**
			 * Reply to a COOKIE-ECHO chunk that would set up a new association while
			 * shutting down with an ERROR chunk with a "Cookie Received While
			 * Shutting Down" error cause (preceded by a SHUTDOWN ACK chunk in
			 * SHUTDOWN_ACK_SENT state).
			 *
			 * @param verificationTag - Verification Tag of the reply packet.
			 */
			void SendCookieReceivedWhileShuttingDown(uint32_t verificationTag);

			/**
			 * Sends SHUTDOWN or SHUTDOWN-ACK if the association is shutting down and
			 * if all outstanding data has been acknowledged.
			 */
			void MaySendShutdownOrShutdownAckChunk();

			/**
			 * If the association is shutting down, responds SHUTDOWN to any incoming
			 * DATA.
			 */
			void MaySendShutdownOnPacketReceived(const Packet* receivedPacket);

			/**
			 * If there are streams pending to be reset, send a request to reset them.
			 */
			void MaySendResetStreamsRequest();

			/**
			 * Called whenever data has been received, or the cumulative acknowledgment
			 * TSN has moved, that may result in delivering messages.
			 */
			void MayDeliverMessages();

			Types::SendMessageStatus InternalSendMessageCheck(
			  const Message& message, const SendMessageOptions& sendMessageOptions);

			[[nodiscard]] bool ValidateReceivedPacket(const Packet* receivedPacket);

			bool HandleReceivedChunk(
			  const Packet* receivedPacket, const Chunk* receivedChunk, int64_t receivedAtUs);

			void HandleReceivedInitChunk(
			  const Packet* receivedPacket, const InitChunk* receivedInitChunk, int64_t receivedAtUs);

			void HandleReceivedInitAckChunk(
			  const Packet* receivedPacket, const InitAckChunk* receivedInitAckChunk, int64_t receivedAtUs);

			/**
			 * @returns false if the COOKIE-ECHO chunk is rejected, in which case the
			 *   chunks after it in the packet must not be processed (since the
			 *   Verification Tag of a packet starting with a COOKIE-ECHO chunk is not
			 *   validated).
			 */
			[[nodiscard]] bool HandleReceivedCookieEchoChunk(
			  const Packet* receivedPacket,
			  const CookieEchoChunk* receivedCookieEchoChunk,
			  int64_t receivedAtUs);

			bool HandleReceivedCookieEchoChunkWithTcb(
			  const Packet* receivedPacket, const StateCookie* cookie, int64_t receivedAtUs);

			void HandleReceivedCookieAckChunk(
			  const Packet* receivedPacket,
			  const CookieAckChunk* receivedCookieAckChunk,
			  int64_t receivedAtUs);

			void HandleReceivedShutdownChunk(
			  const Packet* receivedPacket, const ShutdownChunk* receivedShutdownChunk, int64_t receivedAtUs);

			void HandleReceivedShutdownAckChunk(
			  const Packet* receivedPacket,
			  const ShutdownAckChunk* receivedShutdownAckChunk,
			  int64_t receivedAtUs);

			void HandleReceivedShutdownCompleteChunk(
			  const Packet* receivedPacket,
			  const ShutdownCompleteChunk* receivedShutdownCompleteChunk,
			  int64_t receivedAtUs);

			void HandleReceivedOperationErrorChunk(
			  const Packet* receivedPacket,
			  const OperationErrorChunk* receivedOperationErrorChunk,
			  int64_t receivedAtUs);

			void HandleReceivedAbortAssociationChunk(
			  const Packet* receivedPacket,
			  const AbortAssociationChunk* receivedAbortAssociationChunk,
			  int64_t receivedAtUs);

			void HandleReceivedHeartbeatRequestChunk(
			  const Packet* receivedPacket,
			  const HeartbeatRequestChunk* receivedHeartbeatRequestChunk,
			  int64_t receivedAtUs);

			void HandleReceivedHeartbeatAckChunk(
			  const Packet* receivedPacket,
			  const HeartbeatAckChunk* receivedHeartbeatAckChunk,
			  int64_t receivedAtUs);

			void HandleReceivedReConfigChunk(
			  const Packet* receivedPacket, const ReConfigChunk* receivedReConfigChunk, int64_t receivedAtUs);

			void HandleReceivedForwardTsnChunk(
			  const Packet* receivedPacket,
			  const ForwardTsnChunk* receivedForwardTsnChunk,
			  int64_t receivedAtUs);

			void HandleReceivedIForwardTsnChunk(
			  const Packet* receivedPacket,
			  const IForwardTsnChunk* receivedIForwardTsnChunk,
			  int64_t receivedAtUs);

			void HandleReceivedAnyForwardTsnChunk(
			  const Packet* receivedPacket,
			  const AnyForwardTsnChunk* receivedAnyForwardTsnChunk,
			  int64_t receivedAtUs);

			void HandleReceivedDataChunk(
			  const Packet* receivedPacket, const DataChunk* receivedDataChunk, int64_t receivedAtUs);

			void HandleReceivedIDataChunk(
			  const Packet* receivedPacket, const IDataChunk* receivedIDataChunk, int64_t receivedAtUs);

			void HandleReceivedAnyDataChunk(
			  const Packet* receivedPacket, const AnyDataChunk* receivedAnyDataChunk, int64_t receivedAtUs);

			void HandleReceivedSackChunk(
			  const Packet* receivedPacket, const SackChunk* receivedSackChunk, int64_t receivedAtUs);

			bool HandleReceivedUnknownChunk(
			  const Packet* receivedPacket, const UnknownChunk* receivedUnknownChunk, int64_t receivedAtUs);

			/**
			 * Verifies the MAC and freshness of an authenticated State Cookie
			 * received in a COOKIE-ECHO chunk. Only called when
			 * `SctpOptions::requireAuthenticatedCookie` is enabled. A Stale Cookie
			 * ERROR chunk is sent to the peer if the cookie is stale.
			 *
			 * @returns `true` if the cookie is authentic and not stale, `false`
			 *   otherwise (in which case the COOKIE-ECHO must be discarded).
			 *
			 * @see RFC 9260 section 5.1.4.
			 */
			bool VerifyReceivedStateCookie(const StateCookie* cookie, int64_t receivedAtUs);

			void OnT1InitTimer(int64_t& baseTimeoutMs, bool& stop);

			void OnT1CookieTimer(int64_t& baseTimeoutMs, bool& stop);

			void OnT2ShutdownTimer(int64_t& baseTimeoutMs, bool& stop);

			template<typename... States>
			void AssertState(States... expectedStates) const;

			template<typename... States>
			void AssertNotState(States... unexpectedStates) const;

			/**
			 * @returns `true` if there is a TCB, and `false` otherwise (and reports an
			 *   error).
			 */
			[[nodiscard]] bool ValidateHasTcb();

			void AssertHasTcb() const;

			void AssertIsConsistent() const;

		public:
			// Pure virtual methods inherited from PacketSender::Listener.

			void OnPacketSenderPacketSent(PacketSender* packetSender, const Packet* packet, bool sent) override;

		public:
			// Pure virtual methods inherited from BackoffTimerHandleInterface::Listener.

			void OnBackoffTimer(
			  BackoffTimerHandleInterface* backoffTimer, int64_t& baseTimeoutMs, bool& stop) override;

		public:
			// Pure virtual methods inherited from TransmissionControlBlockContextInterface::Listener.

			void OnTransmissionControlBlockTooManyTxErrors() override;

		private:
			/**
			 * SCTP options given in the constructor.
			 */
			SctpOptions sctpOptions;
			/**
			 * Listener. It's an `AssociationListenerDeferrer` which implements
			 * `AssociationListenerInterface`.
			 */
			AssociationListenerDeferrer associationListenerDeferrer;
			SharedInterface* const shared;
			/**
			 * SCTP association internal state.
			 */
			State state{ State::NEW };
			/**
			 * Packet sender.
			 */
			PacketSender packetSender;
			/**
			 * The actual send queue implementation. As data can be sent before the
			 * connection is established, this component is not in the TCB.
			 */
			RoundRobinSendQueue sendQueue;
			/**
			 * To keep settings between sending of INIT chunk and establishment of
			 * the connection.
			 */
			PreTransmissionControlBlock preTcb;
			/**
			 * Once the SCTP association is established a Transmission Control Block
			 * is created.
			 */
			std::unique_ptr<TransmissionControlBlock> tcb;
			/**
			 * Private metrics.
			 */
			AssociationPrivateMetrics privateMetrics;
			/**
			 * T1-init timer.
			 */
			const std::unique_ptr<BackoffTimerHandleInterface> t1InitTimer;
			/**
			 * T1-cookie timer.
			 */
			const std::unique_ptr<BackoffTimerHandleInterface> t1CookieTimer;
			/**
			 * T2-shutdown timer.
			 */
			const std::unique_ptr<BackoffTimerHandleInterface> t2ShutdownTimer;
			/**
			 * Max SCTP packet length.
			 */
			const size_t maxPacketLength;
			/**
			 * Whether this is DataChannel based SCTP.
			 */
			const bool isDataChannel;
			/**
			 * Whether `MayConnect()` should be called when SCTP data is received.
			 * See the constructor for details.
			 */
			const bool mayConnectOnReceivedSctpData;
			/**
			 * Per-association random secret key used to authenticate the State Cookies
			 * we generate when `SctpOptions::requireAuthenticatedCookie` is enabled.
			 */
			uint8_t stateCookieSecret[Association::StateCookieSecretLength]{};
		};
	} // namespace SCTP
} // namespace RTC

#endif
