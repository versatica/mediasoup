#define MS_CLASS "RTC::SCTP::ReassemblyQueue"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/SCTP/rx/ReassemblyQueue.hpp"
#include "Logger.hpp"
#include "RTC/SCTP/rx/InterleavedReassemblyStreams.hpp"
#include "RTC/SCTP/rx/TraditionalReassemblyStreams.hpp"
#if MS_LOG_DEV_LEVEL == 3
#include <string>
#endif

namespace RTC
{
	namespace SCTP
	{
		/* Instance methods. */

		ReassemblyQueue::ReassemblyQueue(size_t maxLengthBytes, bool useMessageInterleaving)
		  : maxLengthBytes(maxLengthBytes),
		    watermarkBytes(
		      static_cast<size_t>(this->maxLengthBytes * ReassemblyQueue::HighWatermarkLimit)),
		    reassemblyStreams(CreateReassemblyStreams(
		      [this](std::span<const Types::UnwrappedTsn> tsns, Message message) -> void
		      {
			      AddReassembledMessage(tsns, std::move(message));
		      },
		      useMessageInterleaving))
		{
			MS_TRACE();
		}

		ReassemblyQueue::~ReassemblyQueue()
		{
			MS_TRACE();
		}

		void ReassemblyQueue::AddData(uint32_t tsn, UserData data)
		{
			MS_TRACE();

			MS_DEBUG_DEV(
			  "added data [tsn:%" PRIu32 ", streamId:%" PRIu16 ", mid:%" PRIu32 ", fsn:%" PRIu32
			  ", type:%s]",
			  tsn,
			  data.GetStreamId(),
			  data.GetMessageId(),
			  data.GetFragmentSequenceNumber(),
			  (data.IsBeginning() && data.IsEnd() ? "complete"
				 : data.IsBeginning()               ? "first"
				 : data.IsEnd()                     ? "last"
				                                    : "middle"));

			const Types::UnwrappedTsn unwrappedTsn = this->tsnUnwrapper.Unwrap(tsn);

			// If a stream reset has been received with a "sender's last assigned tsn"
			// in the future, the association is in "deferred reset processing" mode
			// and must buffer chunks until it's exited.
			if (
			  this->deferredResetStreams.has_value() &&
			  unwrappedTsn > this->deferredResetStreams.value().senderLastAssignedTsn &&
			  (this->deferredResetStreams.value().streamIds.empty() ||
				 this->deferredResetStreams.value().streamIds.contains(data.GetStreamId())))
			{
				MS_DEBUG_DEV(
				  "deferring chunk [tsn:%" PRIu32 ", streamId:%" PRIu16 "] until tsn %" PRIu32,
				  tsn,
				  data.GetStreamId(),
				  this->deferredResetStreams.value().senderLastAssignedTsn.Wrap());

				// https://tools.ietf.org/html/rfc6525#section-5.2.2
				//
				// "In this mode, any data arriving with a TSN larger than the Sender's
				// Last Assigned TSN for the affected stream(s) MUST be queued locally
				// and held until the cumulative acknowledgment point reaches the
				// Sender's Last Assigned TSN."

				this->queuedBytes += data.GetPayloadLength();

				// NOTE: We use C++20 so we don't support `std::move_only_function` and
				// hence we need to move UserData to a shared pointer. Otherwise it will
				// fail to compile because `std::function` doesn't accept move-only
				// callables and `UserData` has its copy constructor deleted, so the
				// resulting lambda is not copyable and `std::function` will reject it.
				const auto sharedData = std::make_shared<UserData>(std::move(data));

				this->deferredResetStreams.value().deferredActions.emplace_back(
				  [this, tsn, sharedData]() mutable -> void
				  {
					  this->queuedBytes -= sharedData->GetPayloadLength();

					  AddData(tsn, std::move(*sharedData));
				  });

				// TODO: SCTP: Once we upgrade to C++23, replace the above with:
				// this->deferredResetStreams.value().deferredActions.emplace_back(
				//   [this, tsn, data = std::move(data)]() mutable -> void
				//   {
				// 	  this->queuedBytes -= data.GetPayloadLength();

				// 	  AddData(tsn, std::move(data));
				//   });
			}
			else
			{
				this->queuedBytes += this->reassemblyStreams->AddData(unwrappedTsn, std::move(data));
			}

			// https://datatracker.ietf.org/doc/html/rfc9260#section-6.9
			//
			// "If the data receiver runs out of buffer space while still waiting for
			// more fragments to complete the reassembly of the message, it SHOULD
			// dispatch part of its inbound message through a partial delivery API
			// (see Section 11), freeing some of its receive buffer space so that the
			// rest of the message can be received."

			// TODO: dcsctp: Support EOR flag and partial delivery?

			AssertIsConsistent();
		}

		std::optional<Message> ReassemblyQueue::GetNextMessage()
		{
			MS_TRACE();

			if (this->reassembledMessages.empty())
			{
				return std::nullopt;
			}

			Message message = std::move(this->reassembledMessages.front());

			this->reassembledMessages.pop_front();
			this->queuedBytes -= message.GetPayloadLength();

			return message;
		}

		void ReassemblyQueue::HandleForwardTsn(
		  uint32_t newCumulativeTsn, std::span<const AnyForwardTsnChunk::SkippedStream> skippedStreams)
		{
			MS_TRACE();

			const Types::UnwrappedTsn tsn = this->tsnUnwrapper.Unwrap(newCumulativeTsn);

			if (this->deferredResetStreams.has_value() && tsn > this->deferredResetStreams.value().senderLastAssignedTsn)
			{
				MS_DEBUG_DEV("forward TSN to %" PRIu32 ", deferring", tsn.Wrap());

				this->queuedBytes += ForwardTsnCost(skippedStreams.size());

				// NOTE: This should not be needed but clang-tidy fails to understand
				// this optional was already checked above and nothing could unset it
				// in between.
				// NOLINTNEXTLINE(bugprone-unchecked-optional-access)
				this->deferredResetStreams.value().deferredActions.emplace_back(
				  [this,
					 newCumulativeTsn,
					 skippedStreams2 = std::vector<AnyForwardTsnChunk::SkippedStream>(
				     skippedStreams.begin(), skippedStreams.end())]() -> void
				  {
					  this->queuedBytes -= ForwardTsnCost(skippedStreams2.size());

					  HandleForwardTsn(newCumulativeTsn, skippedStreams2);
				  });

				AssertIsConsistent();

				return;
			}

			MS_DEBUG_DEV("forward TSN to %" PRIu32 ", performing", tsn.Wrap());

			this->queuedBytes -= this->reassemblyStreams->HandleForwardTsn(tsn, skippedStreams);

			AssertIsConsistent();
		}

		void ReassemblyQueue::ResetStreamsAndLeaveDeferredReset(std::span<const uint16_t> streamIds)
		{
			MS_TRACE();

#if MS_LOG_DEV_LEVEL == 3
			std::string streamIdList;

			for (const auto streamId : streamIds)
			{
				if (!streamIdList.empty())
				{
					streamIdList += ',';
				}

				streamIdList += std::to_string(streamId);
			}

			MS_DEBUG_DEV("resetting streams [streamIds:%s]", streamIdList.c_str());
#endif

			// https://tools.ietf.org/html/rfc6525#section-5.2.2
			//
			// "streams MUST be reset to 0 as the next expected SSN."
			this->reassemblyStreams->ResetStreams(streamIds);

			if (this->deferredResetStreams.has_value())
			{
				MS_DEBUG_DEV(
				  "leaving deferred reset processing, feeding back %zu actions",
				  this->deferredResetStreams.value().deferredActions.size());

				// https://tools.ietf.org/html/rfc6525#section-5.2.2
				//
				// "Any queued TSNs (queued at step E2) MUST now be released and
				// processed normally."
				const auto deferredActions = std::move(this->deferredResetStreams.value().deferredActions);

				this->deferredResetStreams = std::nullopt;

				for (const auto& action : deferredActions)
				{
					action();
				}
			}

			AssertIsConsistent();
		}

		void ReassemblyQueue::EnterDeferredReset(
		  uint32_t senderLastAssignedTsn, std::span<const uint16_t> streamIds)
		{
			MS_TRACE();

			if (!this->deferredResetStreams.has_value())
			{
				MS_DEBUG_DEV(
				  "entering deferred reset [senderLastAssignedTsn:%" PRIu32 "]", senderLastAssignedTsn);

				this->deferredResetStreams = std::make_optional<DeferredResetStreams>(
				  this->tsnUnwrapper.Unwrap(senderLastAssignedTsn),
				  std::set<uint16_t>(streamIds.begin(), streamIds.end()));
			}

			AssertIsConsistent();
		}

		std::unique_ptr<ReassemblyStreamsInterface> ReassemblyQueue::CreateReassemblyStreams(
		  ReassemblyStreamsInterface::OnAssembledMessage onAssembledMessage, bool useMessageInterleaving)
		{
			MS_TRACE();

			if (useMessageInterleaving)
			{
				return std::make_unique<InterleavedReassemblyStreams>(std::move(onAssembledMessage));
			}
			else
			{
				return std::make_unique<TraditionalReassemblyStreams>(std::move(onAssembledMessage));
			}
		}

		size_t ReassemblyQueue::ForwardTsnCost(size_t numStreams)
		{
			MS_TRACE();

			return (1 + numStreams) * 4;
		}

#if MS_LOG_DEV_LEVEL == 3
		void ReassemblyQueue::AddReassembledMessage(std::span<const Types::UnwrappedTsn> tsns, Message message)
#else
		void ReassemblyQueue::AddReassembledMessage(
		  std::span<const Types::UnwrappedTsn> /*tsns*/, Message message)
#endif
		{
			MS_TRACE();

#if MS_LOG_DEV_LEVEL == 3
			std::string tsnList;

			for (const auto tsn : tsns)
			{
				if (!tsnList.empty())
				{
					tsnList += ',';
				}

				tsnList += std::to_string(tsn.Wrap());
			}

			MS_DEBUG_DEV(
			  "reassembled message [ppid:%" PRIu32 ", payloadLength:%zu, tsns:%s]",
			  message.GetPayloadProtocolId(),
			  message.GetPayloadLength(),
			  tsnList.c_str());
#endif

			this->queuedBytes += message.GetPayloadLength();
			this->reassembledMessages.emplace_back(std::move(message));
		}

		void ReassemblyQueue::AssertIsConsistent() const
		{
			MS_TRACE();

			// Allow `queuedBytes` to be larger than `maxLengthBytes`, as it's not
			// actively enforced in this class. But in case it wraps around (becomes
			// negative, but as it's unsigned, that would wrap to very big), this
			// would trigger.
			MS_ASSERT(
			  this->queuedBytes <= 2 * this->maxLengthBytes,
			  "this->queuedBytes > 2 * this->maxLengthBytes");
		}
	} // namespace SCTP
} // namespace RTC
