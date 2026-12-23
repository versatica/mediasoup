#ifndef MS_RTC_RTP_RTP_STREAM_SEND_HPP
#define MS_RTC_RTP_RTP_STREAM_SEND_HPP

#include "common.hpp"
#include "Utils/UnwrappedSequenceNumber.hpp"
#include "handles/TimerHandleInterface.hpp"
#include "RTC/RTCP/packet/AnyPayloadSpecificFeedbackPacket.hpp"
#include "RTC/RTCP/packet/AnyReportPacket.hpp"
#include "RTC/RTCP/packet/CompoundPacket.hpp"
#include "RTC/RTCP/packet/NackPacket.hpp"
#include "RTC/RTCP/packet/SdesPacket.hpp"
#include "RTC/RTP/Packet.hpp"
#include "RTC/RTP/RetransmissionBuffer.hpp"
#include "RTC/RTP/RtpRateCalculator.hpp"
#include "RTC/RTP/RtpStream.hpp"
#include "RTC/StatsCollector.hpp"
#include "SharedInterface.hpp"
#include "Utils.hpp"
#include <flatbuffers/flatbuffer_builder.h>
#include <ankerl/unordered_dense.h>
#include <deque>
#include <set>
#include <string>

namespace RTC
{
	namespace RTP
	{
		class RtpStreamSend : public RTP::RtpStream, public TimerHandleInterface::Listener
		{
		public:
			/**
			 * Maximum retransmission buffer size for video (ms).
			 */
			static constexpr int64_t MaxRetransmissionDelayForVideoMs{ 4000 };
			/**
			 * Maximum retransmission buffer size for audio (ms).
			 */
			static constexpr int64_t MaxRetransmissionDelayForAudioMs{ 2000 };
			/**
			 * How old the last packet sent may be for a Sender Report to still be generated
			 * (ms).
			 *
			 * @remarks
			 * - Above the interval between packets of any legitimate stream, including Opus
			 *   with a 120 ms ptime and screen sharing at 1 fps, so that it only triggers on
			 *   a stream that has really stopped sending.
			 */
			static constexpr int64_t MaxSenderReportReferenceAgeMs{ 2000 };
			/**
			 * How many sequence numbers that were never sent are remembered.
			 *
			 * @remarks
			 * - Only a Receiver Report drains them and a remote endpoint may stop
			 *   reporting, so this bounds what a stream whose reports never arrive can
			 *   hold on to.
			 * - What it has to cover is the sequence numbers skipped between two
			 *   Receiver Reports. Taking the 5 seconds that RFC 3550 gives as a report
			 *   interval and the 520 packets per second of a 5 Mbps video stream, this
			 *   is close to four seconds of such a stream skipped whole.
			 */
			static constexpr size_t MaxUnsentSeqNumbers{ 2000 };

		public:
			/**
			 * How many packets the remote endpoint missed and how many it should have
			 * got, over the time between the previous Receiver Report and this one,
			 * counting only what this link is answerable for.
			 */
			struct Loss
			{
				/**
				 * Packets lost, clamped between zero and the packets expected. A hole that a
				 * previous report already counted and that a late packet has filled in
				 * since may well be one the uplink of the sender lost and that was never
				 * charged to this link, so giving it back would tell about a path other
				 * than this one.
				 *
				 * @remarks
				 * - The RTX stream has no uplink, so its loss is not clamped at zero and
				 *   a negative value gives back a hole that a late packet filled in.
				 */
				int64_t lostPackets;
				/**
				 * Packets expected, which is what the sequence numbers of the interval
				 * covered once the ones that were never sent are taken out of it.
				 */
				int64_t expectedPackets;
			};

		public:
			/**
			 * What a Receiver Report says about the link, each part missing when the
			 * report carries nothing to work it out with.
			 */
			struct ReceiverReportResult
			{
				/**
				 * How many packets the remote endpoint missed and how many it should
				 * have got, or no value if this report measures no interval at all.
				 */
				std::optional<Loss> loss;
				/**
				 * Round trip time just measured (ms), or no value if this report refers
				 * to no Sender Report to measure it against.
				 */
				std::optional<float> rttMs;
			};

		public:
			struct ReceivePacketResult
			{
				/**
				 * Whether the packet was accepted by the stream.
				 */
				bool accepted{ false };
				/**
				 * The retransmission buffer item the packet info was stored into, or
				 * nullptr if it was not stored (because the packet was discarded or
				 * because NACK is not enabled in this stream).
				 *
				 * @remarks
				 * - Its `sharedPacket` is still empty and must be filled by the caller
				 *   once the packet has been restored to its original state.
				 * - The item is owned by the retransmission buffer and is only valid
				 *   until the next call that may evict items from it, so the caller
				 *   must fill it right away.
				 */
				RTP::RetransmissionBuffer::Item* retransmissionBufferItem{ nullptr };
			};

		public:
			/**
			 * Retransmissions sent, whether in the RTX stream or in this stream when
			 * there is no RTX.
			 *
			 * @remarks
			 * - Unlike on reception, W3C counts retransmissions sent also when RTX is
			 *   not used, so they are counted here in both cases.
			 * - A retransmission sent in the RTX stream is counted as it goes out, so
			 *   its payload includes the original sequence number that RTX prepends
			 *   to it.
			 */
			struct Retransmissions
			{
				uint64_t packetsCount{ 0 };
				/**
				 * Payload bytes, leaving out RTP headers and padding.
				 */
				uint64_t payloadBytes{ 0 };
				/**
				 * RTP header and padding bytes.
				 */
				uint64_t headerBytes{ 0 };
			};

		public:
			/**
			 * Packets of this stream, retransmissions included, that the socket did not
			 * take when sending them.
			 *
			 * @remarks
			 * - The send callback of a packet may run once the stream is gone, so it
			 *   holds a weak reference to this.
			 */
			struct DiscardedOnSend
			{
				uint64_t packetsCount{ 0 };
				/**
				 * Payload bytes, leaving out RTP headers and padding.
				 */
				uint64_t payloadBytes{ 0 };
			};

		public:
			class Listener : public RTP::RtpStream::Listener
			{
			public:
				virtual void OnRtpStreamRetransmitRtpPacket(
				  RTP::RtpStreamSend* rtpStream, RTP::Packet* packet) = 0;
			};

		public:
			RtpStreamSend(
			  RTP::RtpStreamSend::Listener* listener,
			  SharedInterface* shared,
			  const RTP::RtpStream::Params& params,
			  const std::string& mid);

			~RtpStreamSend() override;

		public:
			void SetRtx(uint8_t payloadType, uint32_t ssrc) override;

			ReceivePacketResult ReceivePacket(const RTP::Packet* packet);

			void ReceiveRtcpNackPacket(const RTC::RTCP::NackPacket* nackPacket);

			void ReceiveRtcpKeyFrameRequest(
			  RTC::RTCP::AnyPayloadSpecificFeedbackPacket::MessageType messageType);

			/**
			 * @returns What this report block says about the link.
			 */
			ReceiverReportResult ReceiveRtcpReportBlock(
			  const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock, int64_t receivedAtUs);

			/**
			 * @returns What the RTX stream lost since the previous report block about
			 *   it, or no value if it measures nothing.
			 */
			std::optional<Loss> ReceiveRtxRtcpReportBlock(
			  const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock);

			/**
			 * Whether this stream has something recent enough to tell in a Sender
			 * Report. `AddRtcpSenderReportPacket()` adds nothing otherwise.
			 */
			[[nodiscard]] bool HasRtcpSenderReport(int64_t nowUs) const
			{
				if (this->mediaTransmissionCounter.GetPacketCount() == 0)
				{
					return false;
				}

				// A stream that stopped sending cannot tell where its RTP timeline is
				// now, and extrapolating would claim RTP timestamps of packets never
				// sent.
				return Utils::Time::TimeUsToMs(nowUs - this->maxPacketAtUs) <=
				       RtpStreamSend::MaxSenderReportReferenceAgeMs;
			}

			/**
			 * Add a Sender Report packet about this stream to the given compound
			 * packet.
			 *
			 * @returns Whether it was added, which does not happen when there is
			 *   nothing recent enough to report or when it does not fit in the
			 *   compound packet. In both cases the compound packet is left untouched.
			 */
			[[nodiscard]] bool AddRtcpSenderReportPacket(
			  RTC::RTCP::CompoundPacket* compoundPacket, int64_t nowUs);

			/**
			 * Add a SDES chunk with the CNAME of this stream to the given SDES packet.
			 *
			 * @returns Whether it was added, which does not happen when the packet
			 *   already has the most chunks it can count or when it does not fit. In
			 *   both cases the SDES packet is left untouched.
			 */
			[[nodiscard]] bool AddRtcpSdesChunk(RTC::RTCP::SdesPacket* sdesPacket) const;

			/**
			 * Length (in bytes) of the SDES chunk `AddRtcpSdesChunk()` adds.
			 */
			size_t GetRtcpSdesChunkLength() const;

			/**
			 * Adds the outbound-rtp stats object of this stream and, once a Receiver
			 * Report has been received, its remote-inbound-rtp stats object.
			 *
			 * @param timestamp - Time of the stats, in milliseconds since the Unix
			 *   epoch.
			 * @param transportStatsId - Id of the transport stats object of the
			 *   Transport the stream is sent on.
			 * @param codecStatsId - Id of the codec stats object of the stream.
			 * @param active - Whether the Consumer is sending the stream.
			 * @param scalabilityMode - Scalability mode of the encoding of the stream,
			 *   ignored in audio streams.
			 */
			void FillBufferStats(
			  flatbuffers::FlatBufferBuilder& builder,
			  RTC::StatsCollector& statsCollector,
			  int64_t timestamp,
			  const std::string& transportStatsId,
			  const std::string& codecStatsId,
			  bool active,
			  const std::string& scalabilityMode);

			void Pause() override;

			void Resume() override;

			/**
			 * Bitrate of everything that has been sent.
			 */
			int64_t GetBitrate(int64_t nowMs) override
			{
				return this->mediaTransmissionCounter.GetBitrate(nowMs).value_or(0);
			}

			/**
			 * Counters of the packets the socket did not take, for the send callbacks
			 * of the packets of this stream to hold a weak reference to.
			 */
			const std::shared_ptr<DiscardedOnSend>& GetDiscardedOnSend() const
			{
				return this->discardedOnSend;
			}

		private:
			/**
			 * Take pending retransmissions from the front of the queue and retransmit
			 * their packets until `MaxRetransmittedPacketsPerIteration` packets have
			 * been retransmitted or the queue is empty. Pending retransmissions whose
			 * packet is not retransmitted don't count.
			 *
			 * @remarks
			 * - If RTX is used the stored packet is RTX encoded now.
			 */
			void RetransmitPendingPackets();

			/**
			 * @param loss - What the latest Receiver Report measured, or no value if it
			 *   measured nothing.
			 */
			void UpdateScore(const std::optional<Loss>& loss);

			/**
			 * Take note of the sequence numbers that the packet just accepted leaves
			 * behind for good, or forget one that it fills in late.
			 */
			void UpdateUnsentSeqNumbers(uint16_t seq);

			/**
			 * Determine how much of what the Receiver Report reports as lost really
			 * was lost on the way to the remote endpoint, and take note of it.
			 *
			 * @returns What this link lost and what it was expected to deliver since
			 *   the previous Receiver Report, or no value if this one measures no
			 *   interval at all.
			 *
			 * @remarks
			 * - What it returns, and what it takes note of in `fractionLost` and
			 *   `packetsLost`, is clamped between zero and the packets expected, since none
			 *   of them may go backwards.
			 */
			std::optional<Loss> UpdateSendLoss(const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock);

			/**
			 * Forget everything measured over a numbering that is not in use anymore.
			 */
			void ResetSendLoss();

		protected:
			// Pure virtual methods inherited from RTP::RtpStream.

			void UserOnSequenceNumberReset() override;

		public:
			// Pure virtual methods inherited from TimerHandleInterface::Listener.

			void OnTimer(TimerHandleInterface* timer) override;

		private:
			/**
			 * Packets sent at last interval for score calculation.
			 *
			 * NOTE: As wide as the counter it snapshots, which does not wrap, so that
			 * the difference against it stays exact however long the stream runs.
			 */
			uint64_t sentPriorScore{ 0 };
			/**
			 * Packets retransmitted at last interval for score calculation.
			 */
			uint64_t retransmittedPriorScore{ 0 };
			/**
			 * Packets repaired at last interval for score calculation.
			 */
			uint64_t repairedPriorScore{ 0 };
			const std::string mid;
			uint16_t rtxSeq{ 0 };
			RTC::RTP::RtpRateCalculator mediaTransmissionCounter;
			/**
			 * Payload bytes of the packets sent, leaving out RTP headers, padding and
			 * retransmissions.
			 */
			uint64_t payloadBytes{ 0 };
			/**
			 * RTP header and padding bytes of the same packets as `payloadBytes`.
			 */
			uint64_t headerBytes{ 0 };
			Retransmissions retransmissions;
			/**
			 * Packets retransmitted for the first time, since only the first
			 * retransmission of a packet repairs it.
			 */
			uint64_t packetsRepaired{ 0 };
			const std::shared_ptr<DiscardedOnSend> discardedOnSend{ std::make_shared<DiscardedOnSend>() };
			/**
			 * When the last packet was sent, whether a retransmission or not.
			 */
			std::optional<int64_t> lastPacketAtUs;
			/**
			 * Only created if NACK is enabled.
			 */
			const std::unique_ptr<RTP::RetransmissionBuffer> retransmissionBuffer;
			/**
			 * Sequence numbers requested by received NACKs and not retransmitted yet,
			 * in the order they were requested.
			 */
			std::deque<uint16_t> pendingRetransmissionsQueue;
			/**
			 * Same sequence numbers as in `pendingRetransmissionsQueue`, to tell
			 * whether a requested one is already pending.
			 */
			ankerl::unordered_dense::set<uint16_t> pendingRetransmissionsSet;
			/**
			 * Timer to retransmit the pending retransmissions spaced in time. Only
			 * created if NACK is enabled.
			 */
			const std::unique_ptr<TimerHandleInterface> retransmissionTimer;
			/**
			 * Unwraps the sequence numbers of what is sent, so that comparing them
			 * against the ones a Receiver Report names needs no wrapping arithmetic.
			 */
			Utils::UnwrappedSequenceNumber<uint16_t>::Unwrapper seqUnwrapper;
			/**
			 * Sequence numbers that were skipped and will never be sent, which is what
			 * the uplink of the Producer lost, unwrapped.
			 */
			std::set<int64_t> unsentSeqs;
			/**
			 * Highest sequence number sent so far, unwrapped.
			 */
			std::optional<int64_t> highestSentSeq;
			/**
			 * Highest sequence number the previous Receiver Report had seen, unwrapped
			 * into our own numbering, which is where the interval of the next one
			 * starts. Seeded one below the first sequence number sent, so that the
			 * first report measures from that one onwards.
			 */
			std::optional<int64_t> lastRrSeq;
			/**
			 * What the previous Receiver Report reported as lost in total. Left without
			 * a value when the numbering is reset, since the remote endpoint counts
			 * over the whole session and does not reset along with us, so the next
			 * report can only be taken as a new mark.
			 */
			std::optional<int32_t> lastRrTotalLost{ 0 };
			/**
			 * Packets the remote endpoint received, computed out of each Receiver Report
			 * as the packets expected minus the packets lost in its interval, both as
			 * `UpdateSendLoss()` counts them, so that it adds up with `packetsLost`.
			 */
			uint64_t remotePacketsReceived{ 0 };
			/**
			 * Report blocks about this stream received in Receiver Reports.
			 */
			uint64_t receiverReportsCount{ 0 };
			/**
			 * Same as `seqUnwrapper`, for the RTX packets sent.
			 */
			Utils::UnwrappedSequenceNumber<uint16_t>::Unwrapper rtxSeqUnwrapper;
			/**
			 * Same as `lastRrSeq`, for the RTX stream.
			 */
			std::optional<int64_t> lastRtxRrSeq;
			/**
			 * Cumulative number of packets lost in the last report block about the
			 * RTX stream.
			 */
			int32_t lastRtxRrTotalLost{ 0 };
		};
	} // namespace RTP
} // namespace RTC

#endif
