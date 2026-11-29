#define MS_CLASS "RTC::SCTP::StreamResetHandler"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/SCTP/association/StreamResetHandler.hpp"
#include "Logger.hpp"
#include "RTC/SCTP/packet/Parameter.hpp"
#include <string>

namespace RTC
{
	namespace SCTP
	{
		/* Instance methods. */

		void StreamResetHandler::CurrentRequest::SetDeferred(bool isDeferred)
		{
			MS_TRACE();

			this->isDeferred = isDeferred;
		}

		StreamResetHandler::StreamResetHandler(
		  AssociationListenerDeferrer& associationListenerDeferrer,
		  SharedInterface* shared,
		  TransmissionControlBlockContextInterface* tcbContext,
		  DataTracker* dataTracker,
		  ReassemblyQueue* reassemblyQueue,
		  RetransmissionQueue* retransmissionQueue)
		  : associationListenerDeferrer(associationListenerDeferrer),
		    shared(shared),
		    tcbContext(tcbContext),
		    dataTracker(dataTracker),
		    reassemblyQueue(reassemblyQueue),
		    retransmissionQueue(retransmissionQueue),
		    reConfigTimer(this->shared->CreateBackoffTimer(
		      BackoffTimerHandleInterface::BackoffTimerHandleOptions{
		        .listener            = this,
		        .label               = "sctp-re-config",
		        .baseTimeoutMs       = 0,
		        .backoffAlgorithm    = BackoffTimerHandleInterface::BackoffAlgorithm::EXPONENTIAL,
		        .maxBackoffTimeoutMs = std::nullopt,
		        .maxRestarts         = std::nullopt })),
		    nextOutgoingReqSeqNbr(tcbContext->GetLocalInitialTsn()),
		    lastProcessedReqSeqNbr(
		      this->incomingReConfigRequestSnUnwrapper.Unwrap(tcbContext->GetRemoteInitialTsn() - 1)),
		    lastProcessedReqResult(ReconfigurationResponseParameter::Result::SUCCESS_NOTHING_TO_DO)
		{
			MS_TRACE();
		}

		StreamResetHandler::~StreamResetHandler()
		{
			MS_TRACE();
		}

		void StreamResetHandler::ResetStreams(std::span<const uint16_t> outgoingStreamIds)
		{
			MS_TRACE();

			for (const auto streamId : outgoingStreamIds)
			{
				this->retransmissionQueue->PrepareResetStream(streamId);
			}
		}

		bool StreamResetHandler::ShouldSendStreamResetRequest() const
		{
			MS_TRACE();

			// Only send stream resets if there are streams to reset and no current
			// ongoing request (there can only be one at a time).
			return !this->currentRequest.has_value() &&
			       this->retransmissionQueue->HasStreamsReadyToBeReset();
		}

		bool StreamResetHandler::AddStreamResetRequest(Packet* packet)
		{
			MS_TRACE();

			MS_ASSERT(ShouldSendStreamResetRequest(), "should not send a stream reset request");

			// The RE-CONFIG chunk carries an Outgoing SSN Reset Request parameter
			// with the streams to reset. It must fit in the packet before anything is
			// changed, since preparing the request already marks the streams as being
			// reset.
			const size_t reConfigChunkLength = ReConfigChunk::ComputeLengthFor(
			  OutgoingSsnResetRequestParameter::ComputeLengthFor(
			    this->retransmissionQueue->GetNumberOfStreamsReadyToBeReset()));

			if (reConfigChunkLength > packet->GetAvailableBufferLength())
			{
				// NOTE: Don't create a packet to measure this, since it would reuse the
				// buffer of the given one.
				const size_t reConfigPacketLength = Packet::ComputeLengthFor(reConfigChunkLength);

				// If it does not fit even in an empty packet it never will, so the reset
				// of those streams is cancelled.
				if (reConfigPacketLength > packet->GetBufferLength())
				{
					MS_WARN_TAG(
					  sctp,
					  "stream reset request too large to be sent, cancelling it [len:%zu, max len:%zu]",
					  reConfigPacketLength,
					  packet->GetBufferLength());

					const auto streamIds = this->retransmissionQueue->CancelResetStreams();

					this->associationListenerDeferrer.OnAssociationStreamsResetFailed(
					  streamIds, "stream reset request too large to be sent");
				}
				else
				{
					MS_WARN_TAG(
					  sctp,
					  "no room in the packet for the stream reset request [len:%zu, available len:%zu]",
					  reConfigChunkLength,
					  packet->GetAvailableBufferLength());
				}

				return false;
			}

			this->currentRequest.emplace(
			  this->retransmissionQueue->GetLastAssignedTsn(),
			  this->retransmissionQueue->BeginResetStreams());

			// NOTE: The timer takes milliseconds, so the RTO is truncated here.
			this->reConfigTimer->SetBaseTimeoutMs(this->tcbContext->GetCurrentRtoUs() / 1000);
			this->reConfigTimer->Start();

			AddReConfigChunk(packet);

			return true;
		}

		void StreamResetHandler::HandleReceivedReConfigChunk(const ReConfigChunk* receivedReConfigChunk)
		{
			MS_TRACE();

			if (!ValidateReceivedReConfigChunk(receivedReConfigChunk))
			{
				this->associationListenerDeferrer.OnAssociationError(
				  Types::ErrorKind::PARSE_FAILED, "invalid RE-CONFIG command received");

				return;
			}

			const auto packet         = this->tcbContext->CreatePacket();
			auto* const reConfigChunk = packet->BuildChunkInPlace<ReConfigChunk>();

			for (auto it = receivedReConfigChunk->ParametersBegin();
			     it != receivedReConfigChunk->ParametersEnd();
			     ++it)
			{
				const auto* parameter = *it;

				switch (parameter->GetType())
				{
					case Parameter::ParameterType::OUTGOING_SSN_RESET_REQUEST:
					{
						HandleReceivedOutgoingSsnResetRequestParameter(
						  reinterpret_cast<const OutgoingSsnResetRequestParameter*>(parameter), reConfigChunk);

						break;
					}

					case Parameter::ParameterType::INCOMING_SSN_RESET_REQUEST:
					{
						HandleReceivedIncomingSsnResetRequestParameter(
						  reinterpret_cast<const IncomingSsnResetRequestParameter*>(parameter), reConfigChunk);

						break;
					}

					case Parameter::ParameterType::RECONFIGURATION_RESPONSE:
					{
						HandleReceivedReconfigurationResponseParameter(
						  reinterpret_cast<const ReconfigurationResponseParameter*>(parameter));

						break;
					}

					default:;
				}
			}

			reConfigChunk->Consolidate();

			if (reConfigChunk->GetParametersCount() > 0)
			{
				this->tcbContext->SendPacket(packet.get());
			}
		}

		bool StreamResetHandler::MayLeaveDeferredReset()
		{
			MS_TRACE();

			if (!this->deferredIncomingRequest.has_value())
			{
				return false;
			}

			const auto& deferredIncomingRequestValue = this->deferredIncomingRequest.value();

			// https://tools.ietf.org/html/rfc6525#section-5.2.2
			//
			// "In this mode, any data arriving with a TSN larger than the Sender's
			// Last Assigned TSN for the affected stream(s) MUST be queued locally and
			// held until the cumulative acknowledgment point reaches the Sender's Last
			// Assigned TSN."
			//
			// So deferred reset processing must end as soon as the cumulative ack TSN
			// reaches the sender's last assigned TSN. Otherwise the queued data would
			// be held (and accounted for) until the peer decides to retransmit its
			// request, which it may never do.
			if (this->dataTracker->IsLaterThanCumulativeAckedTsn(deferredIncomingRequestValue.senderLastAssignedTsn))
			{
				return false;
			}

			MS_DEBUG_DEV(
			  "leaving deferred reset processing, sender last assigned tsn %" PRIu32 " reached",
			  deferredIncomingRequestValue.senderLastAssignedTsn);

			// Remember the request being performed here. The peer was told "in
			// progress" and will retry it with a new request sequence number, and that
			// retry must not reset the very same streams a second time.
			this->performedDeferredRequest = std::move(this->deferredIncomingRequest);

			this->deferredIncomingRequest = std::nullopt;

			// NOLINTNEXTLINE(bugprone-unchecked-optional-access)
			const auto& streamIds = this->performedDeferredRequest.value().streamIds;

			// https://tools.ietf.org/html/rfc6525#section-5.2.2
			//
			// E3) "If no stream numbers are listed in the parameter, then all incoming
			// streams MUST be reset to 0 as the next expected SSN. If specific stream
			// numbers are listed, then only these specific streams MUST be reset to 0,
			// and all other non-listed SSNs remain unchanged." E4: "Any queued TSNs
			// (queued at step E2) MUST now be released and processed normally."
			this->reassemblyQueue->ResetStreamsAndLeaveDeferredReset(streamIds);

			this->associationListenerDeferrer.OnAssociationInboundStreamsReset(streamIds);

			// The request has now been performed, so a retransmission of it must get
			// the final response rather than "in progress" again.
			this->lastProcessedReqResult = ReconfigurationResponseParameter::Result::SUCCESS_PERFORMED;

			return true;
		}

		bool StreamResetHandler::ValidateReceivedReConfigChunk(const ReConfigChunk* receivedReConfigChunk) const
		{
			MS_TRACE();

			if (receivedReConfigChunk->GetParametersCount() == 1)
			{
				const auto* firstParameter = receivedReConfigChunk->GetParameterAt(0);

				if (
				  firstParameter->GetType() == Parameter::ParameterType::OUTGOING_SSN_RESET_REQUEST ||
				  firstParameter->GetType() == Parameter::ParameterType::INCOMING_SSN_RESET_REQUEST ||
				  firstParameter->GetType() == Parameter::ParameterType::SSN_TSN_RESET_REQUEST ||
				  firstParameter->GetType() == Parameter::ParameterType::ADD_OUTGOING_STREAMS_REQUEST ||
				  firstParameter->GetType() == Parameter::ParameterType::ADD_INCOMING_STREAMS_REQUEST ||
				  firstParameter->GetType() == Parameter::ParameterType::RECONFIGURATION_RESPONSE)
				{
					return true;
				}
			}
			else if (receivedReConfigChunk->GetParametersCount() == 2)
			{
				const auto* firstParameter  = receivedReConfigChunk->GetParameterAt(0);
				const auto* secondParameter = receivedReConfigChunk->GetParameterAt(1);

				if (
				  (firstParameter->GetType() == Parameter::ParameterType::OUTGOING_SSN_RESET_REQUEST &&
					 secondParameter->GetType() == Parameter::ParameterType::INCOMING_SSN_RESET_REQUEST) ||
				  (firstParameter->GetType() == Parameter::ParameterType::INCOMING_SSN_RESET_REQUEST &&
					 secondParameter->GetType() == Parameter::ParameterType::OUTGOING_SSN_RESET_REQUEST) ||
				  (firstParameter->GetType() == Parameter::ParameterType::ADD_OUTGOING_STREAMS_REQUEST &&
					 secondParameter->GetType() == Parameter::ParameterType::ADD_INCOMING_STREAMS_REQUEST) ||
				  (firstParameter->GetType() == Parameter::ParameterType::ADD_INCOMING_STREAMS_REQUEST &&
					 secondParameter->GetType() == Parameter::ParameterType::ADD_OUTGOING_STREAMS_REQUEST) ||
				  (firstParameter->GetType() == Parameter::ParameterType::RECONFIGURATION_RESPONSE &&
					 secondParameter->GetType() == Parameter::ParameterType::OUTGOING_SSN_RESET_REQUEST) ||
				  (firstParameter->GetType() == Parameter::ParameterType::OUTGOING_SSN_RESET_REQUEST &&
					 secondParameter->GetType() == Parameter::ParameterType::RECONFIGURATION_RESPONSE) ||
				  (firstParameter->GetType() == Parameter::ParameterType::RECONFIGURATION_RESPONSE &&
					 secondParameter->GetType() == Parameter::ParameterType::RECONFIGURATION_RESPONSE))
				{
					return true;
				}
			}

			MS_WARN_TAG(sctp, "invalid set of RE-CONFIG parameters");

			return false;
		}

		void StreamResetHandler::AddReConfigChunk(Packet* packet)
		{
			MS_TRACE();

			// The `reqSeqNbr` will be empty if the request has never been sent before,
			// or if it was sent, but the sender responded "in progress", and then the
			// `reqSeqNbr` will be cleared to re-send with a new number. But if the
			// request is re-sent due to timeout (re-config timer expiring), the same
			// `reqSeqNbr` will be used.
			MS_ASSERT(this->currentRequest.has_value(), "currentRequest optional must have value");

			auto& currentRequestValue = this->currentRequest.value();

			if (!currentRequestValue.HasBeenSent())
			{
				currentRequestValue.PrepareToSend(this->nextOutgoingReqSeqNbr);
				this->nextOutgoingReqSeqNbr = this->nextOutgoingReqSeqNbr + 1;
			}

			auto* const reConfigChunk = packet->BuildChunkInPlace<ReConfigChunk>();
			auto* const outgoingSsnResetRequestParameter =
			  reConfigChunk->BuildParameterInPlace<OutgoingSsnResetRequestParameter>();

			outgoingSsnResetRequestParameter->SetReconfigurationRequestSequenceNumber(
			  currentRequestValue.GetReqSeqNbr());
			outgoingSsnResetRequestParameter->SetReconfigurationResponseSequenceNumber(
			  currentRequestValue.GetReqSeqNbr());
			outgoingSsnResetRequestParameter->SetSenderLastAssignedTsn(
			  currentRequestValue.GetSenderLastAssignedTsn());

			for (const auto streamId : currentRequestValue.GetStreamIds())
			{
				outgoingSsnResetRequestParameter->AddStreamId(streamId);
			}

			outgoingSsnResetRequestParameter->Consolidate();
			reConfigChunk->Consolidate();
		}

		StreamResetHandler::ReqSeqNbrValidationResult StreamResetHandler::ValidateReqSeqNbr(
		  StreamResetHandler::UnwrappedReConfigRequestSn reqSeqNbr) const
		{
			MS_TRACE();

			if (reqSeqNbr == this->lastProcessedReqSeqNbr)
			{
				return ReqSeqNbrValidationResult::RETRANSMISSION;
			}
			else if (reqSeqNbr != this->lastProcessedReqSeqNbr.GetNextValue())
			{
				// Too old, too new, from wrong association, etc.
				MS_WARN_TAG(sctp, "bad reqSeqNbr: %" PRIu32, reqSeqNbr.Wrap());

				return ReqSeqNbrValidationResult::BAD_SEQUENCE_NUMBER;
			}
			else
			{
				return ReqSeqNbrValidationResult::VALID;
			}
		}

		void StreamResetHandler::HandleReceivedOutgoingSsnResetRequestParameter(
		  const OutgoingSsnResetRequestParameter* receivedOutgoingSsnResetRequestParameter,
		  ReConfigChunk* reConfigChunk)
		{
			MS_TRACE();

			const UnwrappedReConfigRequestSn requestSn = this->incomingReConfigRequestSnUnwrapper.Unwrap(
			  receivedOutgoingSsnResetRequestParameter->GetReconfigurationRequestSequenceNumber());
			const ReqSeqNbrValidationResult validationResult = ValidateReqSeqNbr(requestSn);

			if (validationResult == ReqSeqNbrValidationResult::BAD_SEQUENCE_NUMBER)
			{
				auto* const reconfigurationResponseParameter =
				  reConfigChunk->BuildParameterInPlace<ReconfigurationResponseParameter>();

				reconfigurationResponseParameter->SetReconfigurationResponseSequenceNumber(
				  receivedOutgoingSsnResetRequestParameter->GetReconfigurationRequestSequenceNumber());
				reconfigurationResponseParameter->SetResult(
				  ReconfigurationResponseParameter::Result::ERROR_BAD_SEQUENCE_NUMBER);

				reconfigurationResponseParameter->Consolidate();

				return;
			}

			// If this is a retransmission of a request that has already been finalized
			// (i.e., not "In Progress"), just send the previous final response.
			if (
			  validationResult == ReqSeqNbrValidationResult::RETRANSMISSION &&
			  this->lastProcessedReqResult != ReconfigurationResponseParameter::Result::IN_PROGRESS)
			{
				// The peer is getting the final result of this request, so there is no
				// longer a need to remember that it may have been performed when leaving
				// deferred reset processing.
				this->performedDeferredRequest = std::nullopt;

				auto* const reconfigurationResponseParameter =
				  reConfigChunk->BuildParameterInPlace<ReconfigurationResponseParameter>();

				reconfigurationResponseParameter->SetReconfigurationResponseSequenceNumber(
				  receivedOutgoingSsnResetRequestParameter->GetReconfigurationRequestSequenceNumber());
				reconfigurationResponseParameter->SetResult(this->lastProcessedReqResult);

				reconfigurationResponseParameter->Consolidate();

				return;
			}

			// At this point, the request is either brand new, a buggy client sending
			// a new SN after "In Progress", or a compliant client retransmitting an
			// "In Progress" request. In all cases, re-evaluate the state.
			this->lastProcessedReqSeqNbr = requestSn;

			// This very same request may have already been performed when the
			// cumulative ack TSN reached its sender's last assigned TSN. The peer was
			// told "in progress" and doesn't know it yet, so it retries it with a new
			// request sequence number. Resetting those streams again would set their
			// next expected SSN back to 0 after post reset data may have already been
			// received, so just reply the final result.
			const bool alreadyPerformed =
			  this->performedDeferredRequest.has_value() &&
			  this->performedDeferredRequest.value().senderLastAssignedTsn ==
			    receivedOutgoingSsnResetRequestParameter->GetSenderLastAssignedTsn() &&
			  this->performedDeferredRequest.value().streamIds ==
			    receivedOutgoingSsnResetRequestParameter->GetStreamIds();

			this->performedDeferredRequest = std::nullopt;

			if (alreadyPerformed)
			{
				// Set the result again rather than relying on the one stored when the
				// reset was performed, since a received incoming stream reset request
				// may have overwritten it in the meantime.
				this->lastProcessedReqResult = ReconfigurationResponseParameter::Result::SUCCESS_PERFORMED;

				MS_DEBUG_DEV(
				  "reset outgoing already performed when leaving deferred reset processing, sender last assigned tsn %" PRIu32,
				  receivedOutgoingSsnResetRequestParameter->GetSenderLastAssignedTsn());
			}
			else if (
			  this->dataTracker->IsLaterThanCumulativeAckedTsn(
			    receivedOutgoingSsnResetRequestParameter->GetSenderLastAssignedTsn()))
			{
				// https://datatracker.ietf.org/doc/html/rfc6525#section-5.2.2
				//
				// E2) "If the Sender's Last Assigned TSN is greater than the cumulative
				// acknowledgment point, then the endpoint MUST enter 'deferred reset
				// processing'."
				this->reassemblyQueue->EnterDeferredReset(
				  receivedOutgoingSsnResetRequestParameter->GetSenderLastAssignedTsn(),
				  receivedOutgoingSsnResetRequestParameter->GetStreamIds());

				// Remember the request so that deferred reset processing can end as soon
				// as the cumulative ack TSN reaches the sender's last assigned TSN,
				// without depending on the peer retransmitting its request.
				//
				// NOTE: Just like `ReassemblyQueue::EnterDeferredReset()` does, a new
				// request is ignored while already in deferred reset processing.
				if (!this->deferredIncomingRequest.has_value())
				{
					this->deferredIncomingRequest = DeferredIncomingRequest{
						.senderLastAssignedTsn =
						  receivedOutgoingSsnResetRequestParameter->GetSenderLastAssignedTsn(),
						.streamIds = receivedOutgoingSsnResetRequestParameter->GetStreamIds()
					};
				}

				// "If the endpoint enters 'deferred reset processing', it MUST put a
				// Re-configuration Response Parameter into a RE-CONFIG chunk indicating
				// 'In progress' and MUST send the RE-CONFIG chunk.
				this->lastProcessedReqResult = ReconfigurationResponseParameter::Result::IN_PROGRESS;

				MS_DEBUG_DEV(
				  "reset outgoing in progress, sender last assigned tsn %" PRIu32 " not yet reached",
				  receivedOutgoingSsnResetRequestParameter->GetSenderLastAssignedTsn());
			}
			else
			{
				// https://datatracker.ietf.org/doc/html/rfc6525#section-5.2.2
				//
				// E3) If no stream numbers are listed in the parameter, then all incoming
				// streams MUST be reset to 0 as the next expected SSN. If specific stream
				// numbers are listed, then only these specific streams MUST be reset to
				// 0, and all other non-listed SSNs remain unchanged. E4: Any queued TSNs
				// (queued at step E2) MUST now be released and processed normally.
				this->reassemblyQueue->ResetStreamsAndLeaveDeferredReset(
				  receivedOutgoingSsnResetRequestParameter->GetStreamIds());

				this->deferredIncomingRequest = std::nullopt;

				this->associationListenerDeferrer.OnAssociationInboundStreamsReset(
				  receivedOutgoingSsnResetRequestParameter->GetStreamIds());

				this->lastProcessedReqResult = ReconfigurationResponseParameter::Result::SUCCESS_PERFORMED;

				MS_DEBUG_DEV(
				  "reset outgoing performed, sender last assigned tsn %" PRIu32 " reached",
				  receivedOutgoingSsnResetRequestParameter->GetSenderLastAssignedTsn());
			}

			auto* const reconfigurationResponseParameter =
			  reConfigChunk->BuildParameterInPlace<ReconfigurationResponseParameter>();

			reconfigurationResponseParameter->SetReconfigurationResponseSequenceNumber(
			  receivedOutgoingSsnResetRequestParameter->GetReconfigurationRequestSequenceNumber());
			reconfigurationResponseParameter->SetResult(this->lastProcessedReqResult);

			reconfigurationResponseParameter->Consolidate();
		}

		void StreamResetHandler::HandleReceivedIncomingSsnResetRequestParameter(
		  const IncomingSsnResetRequestParameter* receivedIncomingSsnResetRequestParameter,
		  ReConfigChunk* reConfigChunk)
		{
			MS_TRACE();

			const UnwrappedReConfigRequestSn requestSn = this->incomingReConfigRequestSnUnwrapper.Unwrap(
			  receivedIncomingSsnResetRequestParameter->GetReconfigurationRequestSequenceNumber());
			const ReqSeqNbrValidationResult validationResult = ValidateReqSeqNbr(requestSn);

			if (validationResult == ReqSeqNbrValidationResult::VALID || validationResult == ReqSeqNbrValidationResult::RETRANSMISSION)
			{
				auto* const reconfigurationResponseParameter =
				  reConfigChunk->BuildParameterInPlace<ReconfigurationResponseParameter>();

				reconfigurationResponseParameter->SetReconfigurationResponseSequenceNumber(
				  receivedIncomingSsnResetRequestParameter->GetReconfigurationRequestSequenceNumber());
				reconfigurationResponseParameter->SetResult(
				  ReconfigurationResponseParameter::Result::SUCCESS_NOTHING_TO_DO);

				reconfigurationResponseParameter->Consolidate();

				this->lastProcessedReqSeqNbr = requestSn;
				this->lastProcessedReqResult =
				  ReconfigurationResponseParameter::Result::SUCCESS_NOTHING_TO_DO;
			}
			else
			{
				auto* const reconfigurationResponseParameter =
				  reConfigChunk->BuildParameterInPlace<ReconfigurationResponseParameter>();

				reconfigurationResponseParameter->SetReconfigurationResponseSequenceNumber(
				  receivedIncomingSsnResetRequestParameter->GetReconfigurationRequestSequenceNumber());
				reconfigurationResponseParameter->SetResult(
				  ReconfigurationResponseParameter::Result::ERROR_BAD_SEQUENCE_NUMBER);

				reconfigurationResponseParameter->Consolidate();
			}
		}

		void StreamResetHandler::HandleReceivedReconfigurationResponseParameter(
		  const ReconfigurationResponseParameter* receivedReconfigurationResponseParameter)
		{
			MS_TRACE();

			// An unknown result is a parse failure. The request is left as it is, so
			// the timer keeps running and retransmits it.
			if (receivedReconfigurationResponseParameter->HasUnknownResult())
			{
				MS_DEBUG_TAG(
				  sctp,
				  "invalid Reconfiguration Response result [result:%" PRIu32 "]",
				  static_cast<uint32_t>(receivedReconfigurationResponseParameter->GetResult()));

				this->associationListenerDeferrer.OnAssociationError(
				  Types::ErrorKind::PARSE_FAILED, "invalid Reconfiguration Response result");

				return;
			}

			if (
			  this->currentRequest.has_value() && this->currentRequest.value().HasBeenSent() &&
			  receivedReconfigurationResponseParameter->GetReconfigurationResponseSequenceNumber() ==
			    this->currentRequest.value().GetReqSeqNbr())
			{
				auto& currentRequestValue = this->currentRequest.value();

				this->reConfigTimer->Stop();

				switch (receivedReconfigurationResponseParameter->GetResult())
				{
					case ReconfigurationResponseParameter::Result::SUCCESS_NOTHING_TO_DO:
					case ReconfigurationResponseParameter::Result::SUCCESS_PERFORMED:
					{
						MS_DEBUG_DEV(
						  "reset stream success [reqSeqNbr:%" PRIu32 "]", currentRequestValue.GetReqSeqNbr());

						this->associationListenerDeferrer.OnAssociationStreamsResetPerformed(
						  currentRequestValue.GetStreamIds());

						this->currentRequest = std::nullopt;

						this->retransmissionQueue->CommitResetStreams();

						break;
					}

					case ReconfigurationResponseParameter::Result::IN_PROGRESS:
					{
						MS_DEBUG_DEV(
						  "reset stream still pending [reqSeqNbr:%" PRIu32 "]",
						  currentRequestValue.GetReqSeqNbr());

						// Force this request to be sent again, but with the same `reqSeqNbr`.
						currentRequestValue.SetDeferred(true);

						// NOTE: The timer takes milliseconds, so the RTO is truncated here.
						this->reConfigTimer->SetBaseTimeoutMs(this->tcbContext->GetCurrentRtoUs() / 1000);
						this->reConfigTimer->Start();

						break;
					}

					case ReconfigurationResponseParameter::Result::ERROR_REQUEST_ALREADY_IN_PROGRESS:
					case ReconfigurationResponseParameter::Result::DENIED:
					case ReconfigurationResponseParameter::Result::ERROR_WRONG_SSN:
					case ReconfigurationResponseParameter::Result::ERROR_BAD_SEQUENCE_NUMBER:
					{
						MS_WARN_TAG(
						  sctp,
						  "reset stream error [reqSeqNbr:%" PRIu32 ", result:%" PRIu32 " (%s)]",
						  currentRequestValue.GetReqSeqNbr(),
						  static_cast<uint32_t>(receivedReconfigurationResponseParameter->GetResult()),
						  ReconfigurationResponseParameter::ResultToString(
						    receivedReconfigurationResponseParameter->GetResult())
						    .c_str());

						this->associationListenerDeferrer.OnAssociationStreamsResetFailed(
						  currentRequestValue.GetStreamIds(),
						  ReconfigurationResponseParameter::ResultToString(
						    receivedReconfigurationResponseParameter->GetResult()));

						this->currentRequest = std::nullopt;

						this->retransmissionQueue->RollbackResetStreams();

						break;
					}
				}
			}
		}

		void StreamResetHandler::OnReConfigTimer(int64_t& baseTimeoutMs, bool& stop)
		{
			MS_TRACE();

			const auto maxRestarts = this->reConfigTimer->GetMaxRestarts();

			MS_DEBUG_TAG(
			  sctp,
			  "%s timer has expired [expirations:%zu, maxRestarts:%s]",
			  this->reConfigTimer->GetLabel().c_str(),
			  this->reConfigTimer->GetExpirationCount(),
			  maxRestarts.has_value() ? std::to_string(maxRestarts.value()).c_str() : "Infinite");

			// This is a top-level timer entry point (invoked by libuv outside any other
			// SCTP API call), so it must establish the deferrer scope itself, just like
			// `Association` does in its own timer handlers.
			const AssociationListenerDeferrer::ScopedDeferrer deferrer(this->associationListenerDeferrer);

			if (this->currentRequest.has_value() && this->currentRequest.value().HasBeenSent())
			{
				// The request was deferred (received "In Progress"). This is not a
				// timeout, but just time to retry.
				if (this->currentRequest.value().IsDeferred())
				{
					this->currentRequest.value().SetDeferred(false);
				}
				// There is an outstanding request, which timed out while waiting for a
				// response.
				else if (!this->tcbContext->IncrementTxErrorCounter("RECONFIG timeout"))
				{
					// `IncrementTxErrorCounter()` has closed (and destroyed) the TCB (and
					// hence this `StreamResetHandler` and its timer). Signal the firing timer
					// to stop and don't touch any member afterwards.
					stop = true;

					return;
				}
			}
			else
			{
				// There is no outstanding request, but there is a prepared one. This means
				// that the receiver has previously responded "in progress", which resulted
				// in retrying the request (but with a new `reqSeqNbr`) after a while.
			}

			const auto packet = this->tcbContext->CreatePacket();

			AddReConfigChunk(packet.get());

			this->tcbContext->SendPacket(packet.get());

			// NOTE: The timer takes milliseconds, so the RTO is truncated here.
			baseTimeoutMs = this->tcbContext->GetCurrentRtoUs() / 1000;
		}

		void StreamResetHandler::OnBackoffTimer(
		  BackoffTimerHandleInterface* backoffTimer, int64_t& baseTimeoutMs, bool& stop)
		{
			MS_TRACE();

			if (backoffTimer == this->reConfigTimer.get())
			{
				OnReConfigTimer(baseTimeoutMs, stop);
			}
		}
	} // namespace SCTP
} // namespace RTC
