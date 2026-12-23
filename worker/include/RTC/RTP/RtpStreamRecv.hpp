#ifndef MS_RTC_RTP_RTP_STREAM_RECV_HPP
#define MS_RTC_RTP_RTP_STREAM_RECV_HPP

#include "common.hpp"
#include "handles/TimerHandleInterface.hpp"
#include "RTC/Consts.hpp"
#include "RTC/NackGenerator.hpp"
#include "RTC/RTCP/packet/Packet.hpp"
#include "RTC/RTCP/packet/ReceiverReportPacket.hpp"
#include "RTC/RTCP/packet/SenderReportPacket.hpp"
#include "RTC/RTCP/packet/extendedReports/DlrrExtendedReport.hpp"
#include "RTC/RTP/Codecs/DependencyDescriptor.hpp"
#include "RTC/RTP/Codecs/PictureIdUnwrapper.hpp"
#include "RTC/RTP/Packet.hpp"
#include "RTC/RTP/RtpRateCalculator.hpp"
#include "RTC/RTP/RtpStream.hpp"
#include "RTC/RTP/RtxStreamRecv.hpp"
#include "RTC/StatsCollector.hpp"
#include "Utils.hpp"
#include <flatbuffers/flatbuffer_builder.h>
#include <string>
#include <vector>

namespace RTC
{
	namespace RTP
	{
		class RtpStreamRecv : public RTP::RtpStream,
		                      public RTC::NackGenerator::Listener,
		                      public TimerHandleInterface::Listener
		{
		public:
			/**
			 * How far the RTP timestamp of a packet may be from the last received
			 * 'abs-capture-time' RTP header extension for its capture instant to still be
			 * interpolated from it (ms).
			 *
			 * @remarks
			 * - Same value libwebrtc uses in `AbsoluteCaptureTimeInterpolator`, which
			 *   pairs with senders emitting the extension at least once per second.
			 */
			static constexpr int64_t MaxAbsCaptureTimeInterpolationMs{ 5000 };
			/**
			 * How far the RTP timestamp of a packet may be from the last received RTCP
			 * Sender Report for its capture instant to still be interpolated from it (ms).
			 */
			static constexpr int64_t MaxSenderReportInterpolationMs{ 10000 };

		public:
			class Listener : public RTP::RtpStream::Listener
			{
			public:
				virtual void OnRtpStreamSendRtcpPacket(
				  RTP::RtpStreamRecv* rtpStream, const RTC::RTCP::Packet* packet) = 0;

				/**
				 * Obtains the worst remote fraction lost of all the `RtpStreamSend`
				 * streams consuming this `RtpStreamRecv`.
				 */
				virtual uint8_t OnRtpStreamNeedWorstRemoteFractionLost(RTP::RtpStreamRecv* rtpStream) = 0;

				/**
				 * A spatial layer of this stream started or stopped carrying traffic, so
				 * whoever chose a target layer out of them must choose again.
				 *
				 * @remarks
				 * - Only fired by streams with more than a spatial layer, which are those
				 *   of a SVC sender.
				 */
				virtual void OnRtpStreamSpatialLayerActivityChanged(
				  RTP::RtpStreamRecv* rtpStream, uint8_t spatialLayer, bool isActive) = 0;

				/**
				 * The sender restarted the stream, whose first packet was discarded on
				 * the way, so it may need a key frame.
				 *
				 * @param packet - Packet that made the stream restart, already
				 *   processed at codec level.
				 */
				virtual void OnRtpStreamRestarted(RTP::RtpStreamRecv* rtpStream, const RTP::Packet* packet) = 0;

				/**
				 * The stream lost more packets than NACK can request, so it needs a key
				 * frame.
				 */
				virtual void OnRtpStreamKeyFrameRequired(RTP::RtpStreamRecv* rtpStream) = 0;
			};

		public:
			class TransmissionCounter
			{
			public:
				TransmissionCounter(
				  SharedInterface* shared, uint8_t spatialLayers, uint8_t temporalLayers, int64_t windowSizeMs);

			public:
				void Update(const RTP::Packet* packet);

				/**
				 * Bitrate of every spatial layer and every temporal layer.
				 */
				int64_t GetBitrate(int64_t nowMs);

				/**
				 * Bitrate of the given spatial layer and of all the ones below it, in
				 * all of them up to the given temporal layer.
				 *
				 * @remarks
				 * - This is what a receiver gets when told to decode the given layers in
				 *   full SVC, where a frame of a lower spatial layer is dropped along
				 *   with the rest of its picture if its temporal layer is above the
				 *   given one.
				 *
				 * @returns Zero if the given layers are not being received.
				 */
				int64_t GetCumulativeBitrate(int64_t nowMs, uint8_t spatialLayer, uint8_t temporalLayer);

				/**
				 * Bitrate of every temporal layer of the given spatial layer.
				 */
				int64_t GetSpatialLayerBitrate(int64_t nowMs, uint8_t spatialLayer);

				/**
				 * Bitrate of the given temporal layer of the given spatial layer and of
				 * all the temporal layers below it.
				 *
				 * @remarks
				 * - This is what a receiver gets when told to decode the given layers in
				 *   K-SVC or in Simulcast, where a single spatial layer is forwarded.
				 */
				int64_t GetCumulativeTemporalLayerBitrate(
				  int64_t nowMs, uint8_t spatialLayer, uint8_t temporalLayer);

				/**
				 * Bitrate of the given temporal layer of the given spatial layer alone.
				 */
				int64_t GetTemporalLayerBitrate(int64_t nowMs, uint8_t spatialLayer, uint8_t temporalLayer);

				uint64_t GetPacketCount() const;

				uint64_t GetBytes() const;

			private:
				std::vector<std::vector<RTC::RTP::RtpRateCalculator>> spatialLayerCounters;
			};

		private:
			/**
			 * Data of a received RTCP Sender Report needed to report LSR and DLSR back in a
			 * Receiver Report.
			 */
			struct SenderReportTiming
			{
				/**
				 * Middle 32 bits out of 64 in the NTP timestamp of the Sender Report.
				 */
				uint32_t compactNtp;
				/**
				 * Local time at which the Sender Report arrived.
				 */
				int64_t receivedAtUs;
			};

			/**
			 * Capture instant carried by an 'abs-capture-time' RTP header extension, together
			 * with the RTP timestamp it refers to.
			 */
			struct AbsCaptureTime
			{
				/**
				 * RTP timestamp the capture instant below refers to.
				 */
				uint32_t ts;
				/**
				 * Capture instant in the remote sender's wall clock (us).
				 */
				int64_t ntpUs;
			};

		public:
			RtpStreamRecv(
			  RTP::RtpStreamRecv::Listener* listener,
			  SharedInterface* shared,
			  const RTP::RtpStream::Params& params,
			  int64_t sendNackDelayMs,
			  bool useRtpInactivityCheck);

			~RtpStreamRecv() override;

		public:
			/**
			 * Adds the inbound-rtp stats object of this stream and, once a Sender
			 * Report has been received, its remote-outbound-rtp stats object.
			 *
			 * @param timestamp - Time of the stats, in milliseconds since the Unix
			 *   epoch.
			 * @param transportStatsId - Id of the transport stats object of the
			 *   Transport the stream is received on.
			 * @param codecStatsId - Id of the codec stats object of the stream.
			 * @param mid - MID of the Producer, empty if it has none.
			 */
			void FillBufferStats(
			  flatbuffers::FlatBufferBuilder& builder,
			  RTC::StatsCollector& statsCollector,
			  int64_t timestamp,
			  const std::string& transportStatsId,
			  const std::string& codecStatsId,
			  const std::string& mid);

			void SetRtx(uint8_t payloadType, uint32_t ssrc) override;

			bool ReceivePacket(RTP::Packet* packet, int64_t receivedAtUs);

			bool ReceiveRtxPacket(RTP::Packet* packet, int64_t receivedAtUs);

			/**
			 * Count a SRTP packet of this stream, or of its RTX stream, that failed to
			 * be decrypted.
			 */
			void ReceivePacketFailedDecryption();

			/**
			 * Whether this stream has something to tell in a report block, which is
			 * what `AddRtcpReportBlock()` requires.
			 */
			[[nodiscard]] bool HasRtcpReportBlock(int64_t nowUs) const
			{
				// Nothing to report about if no RTP packet has been received yet, or if
				// none has been received for too long.
				return this->lastPacketAtUs.has_value() &&
				       Utils::Time::TimeUsToMs(nowUs - this->lastPacketAtUs.value()) <
				         RTC::Consts::RtcpReportBlockTimeoutMs;
			}

			/**
			 * Add a report block about this stream to the given Receiver Report
			 * packet.
			 *
			 * @returns Whether it was added, which does not happen when this stream
			 *   has received no RTP packet yet or none for
			 *   `RTC::Consts::RtcpReportBlockTimeoutMs`, when the packet already has
			 *   the most report blocks it can count or when it does not fit. In all
			 *   cases neither the packet nor this stream are touched.
			 */
			[[nodiscard]] bool AddRtcpReportBlock(
			  RTC::RTCP::ReceiverReportPacket* receiverReportPacket, int64_t nowUs);

			/**
			 * Whether the RTX stream of this stream has something to tell in a report
			 * block, which is what `AddRtxRtcpReportBlock()` requires.
			 */
			[[nodiscard]] bool HasRtxRtcpReportBlock(int64_t nowUs) const
			{
				return HasRtx() && this->rtxStream->HasRtcpReportBlock(nowUs);
			}

			/**
			 * Add a report block about the RTX stream of this stream to the given
			 * Receiver Report packet.
			 *
			 * @returns Whether it was added, which does not happen when this stream
			 *   has no RTX stream, when the RTX stream has received no RTP packet yet
			 *   or none for `RTC::Consts::RtcpReportBlockTimeoutMs`, when the packet
			 *   already has the most report blocks it can count or when it does not
			 *   fit. In all cases neither the packet nor the RTX stream are touched.
			 */
			[[nodiscard]] bool AddRtxRtcpReportBlock(
			  RTC::RTCP::ReceiverReportPacket* receiverReportPacket, int64_t nowUs);

			void ReceiveRtcpSenderReportPacket(
			  const RTC::RTCP::SenderReportPacket* senderReportPacket, int64_t receivedAtUs);

			void ReceiveRtxRtcpSenderReportPacket(
			  const RTC::RTCP::SenderReportPacket* senderReportPacket, int64_t receivedAtUs);

			/**
			 * The sender of this stream announced with a RTCP BYE that it left, so
			 * the stream becomes inactive with score 0, nothing known about the
			 * sender is valid anymore and Receiver Reports stop carrying a report
			 * block about it.
			 *
			 * @remarks
			 * - No RTP packet of this stream is expected afterwards. If one arrives
			 *   anyway, it activates the stream again as any RTP packet does.
			 */
			void ReceiveRtcpBye();

			/**
			 * Same as `ReceiveRtcpBye()`, for the RTX stream of this stream.
			 */
			void ReceiveRtxRtcpBye();

			/**
			 * @returns Round trip time just measured (ms), or no value if this DLRR
			 *   sub-block refers to no Receiver Reference Time to measure it against.
			 */
			std::optional<float> ReceiveRtcpDlrrSubBlock(
			  const RTC::RTCP::DlrrExtendedReport::SubBlock& subBlock, int64_t receivedAtUs);

			/**
			 * Tell this stream the round trip time of the Transport, which is what it
			 * waits for a requested retransmission.
			 */
			void UpdateRttMs(int64_t rttMs);

			/**
			 * Local time at which the last RTCP Sender Report arrived.
			 *
			 * @returns No value if no Sender Report has arrived yet.
			 */
			std::optional<int64_t> GetSenderReportReceivedAtUs() const
			{
				if (!this->lastSenderReportTiming.has_value())
				{
					return std::nullopt;
				}

				return this->lastSenderReportTiming.value().receivedAtUs;
			}

			/**
			 * Capture instant of the given RTP timestamp, expressed in the remote sender's
			 * wall clock, interpolated from the last received 'abs-capture-time' RTP header
			 * extension.
			 *
			 * @param ts - RTP timestamp whose capture instant is wanted.
			 *
			 * @returns No value if no such extension has been received, or if the given RTP
			 *   timestamp is too far away from the one it referred to.
			 */
			std::optional<int64_t> GetRemoteCaptureAtUsFromAbsCaptureTime(uint32_t ts) const;

			/**
			 * Whether the 'abs-capture-time' RTP header extension has ever been received
			 * on this stream.
			 *
			 * @remarks
			 * - It is not the same as being able to tell a capture instant from it, which
			 *   also depends on how far the wanted RTP timestamp falls from the one it
			 *   referred to.
			 */
			bool HasAbsCaptureTime() const
			{
				return this->lastAbsCaptureTime.has_value();
			}

			/**
			 * Capture instant of the given RTP timestamp, expressed in the remote sender's
			 * wall clock, interpolated from the last received RTCP Sender Report.
			 *
			 * @param ts - RTP timestamp whose capture instant is wanted.
			 *
			 * @returns No value if no Sender Report has been received, or if the given RTP
			 *   timestamp is too far away from the one it reported.
			 */
			std::optional<int64_t> GetRemoteCaptureAtUsFromSenderReport(uint32_t ts) const;

			void RequestKeyFrame();

			void Pause() override;

			void Resume() override;

			int64_t GetBitrate(int64_t nowMs) override
			{
				return this->transmissionCounter.GetBitrate(nowMs);
			}

			/**
			 * Bitrate of the given spatial layer and of all the ones below it, in all
			 * of them up to the given temporal layer.
			 *
			 * @remarks
			 * - This is what a receiver gets when told to decode the given layers in
			 *   full SVC, where a frame of a lower spatial layer is dropped along with
			 *   the rest of its picture if its temporal layer is above the given one.
			 *
			 * @returns Zero if the given layers are not being received.
			 */
			int64_t GetCumulativeBitrate(int64_t nowMs, uint8_t spatialLayer, uint8_t temporalLayer)
			{
				return this->transmissionCounter.GetCumulativeBitrate(nowMs, spatialLayer, temporalLayer);
			}

			/**
			 * Bitrate of every temporal layer of the given spatial layer.
			 */
			int64_t GetSpatialLayerBitrate(int64_t nowMs, uint8_t spatialLayer)
			{
				return this->transmissionCounter.GetSpatialLayerBitrate(nowMs, spatialLayer);
			}

			/**
			 * Bitrate of the given temporal layer of the given spatial layer and of all
			 * the temporal layers below it.
			 *
			 * @remarks
			 * - This is what a receiver gets when told to decode the given layers in
			 *   K-SVC or in Simulcast, where a single spatial layer is forwarded.
			 */
			int64_t GetCumulativeTemporalLayerBitrate(int64_t nowMs, uint8_t spatialLayer, uint8_t temporalLayer)
			{
				return this->transmissionCounter.GetCumulativeTemporalLayerBitrate(
				  nowMs, spatialLayer, temporalLayer);
			}

			/**
			 * Bitrate of the given temporal layer of the given spatial layer alone.
			 */
			int64_t GetTemporalLayerBitrate(int64_t nowMs, uint8_t spatialLayer, uint8_t temporalLayer)
			{
				return this->transmissionCounter.GetTemporalLayerBitrate(nowMs, spatialLayer, temporalLayer);
			}

			bool HasRtpInactivityCheckEnabled() const
			{
				return this->useRtpInactivityCheck;
			}

		private:
			void CalculateJitter(uint32_t rtpTimestamp, int64_t receivedAtUs);

			/**
			 * Whether the given packet, already accepted, is so far behind the highest
			 * sequence number seen that the streams of the Consumers would take it as
			 * invalid, so it is not forwarded.
			 */
			bool IsTooOldToForward(const RTP::Packet* packet) const;

			void UpdateScore();

			/**
			 * Interpolate the capture instant of `ts` from a reference pair, all of them
			 * expressed in the remote sender's wall clock.
			 *
			 * @param referenceNtpUs - Capture instant of `referenceTs`.
			 * @param referenceTs - RTP timestamp the reference instant refers to.
			 * @param ts - RTP timestamp whose capture instant is wanted.
			 * @param maxDistanceUs - How far `ts` may be from `referenceTs`.
			 */
			std::optional<int64_t> InterpolateRemoteCaptureAtUs(
			  int64_t referenceNtpUs, uint32_t referenceTs, uint32_t ts, int64_t maxDistanceUs) const;

		protected:
			// Pure virtual methods inherited from RTP::RtpStream.

			void UserOnSequenceNumberReset() override;

		protected:
			// Virtual methods inherited from RTP::RtpStream.

			bool IsRequestedRetransmission(const RTP::Packet* packet) const override;

		public:
			// Pure virtual methods inherited from TimerHandleInterface.

			void OnTimer(TimerHandleInterface* timer) override;

		public:
			// Pure virtual methods inherited from RTC::NackGenerator.

			void OnNackGeneratorNackRequired(const std::vector<uint16_t>& seqNumbers) override;

			void OnNackGeneratorKeyFrameRequired() override;

		private:
			const bool useRtpInactivityCheck;
			/**
			 * Packets expected at last interval.
			 *
			 * NOTE: As wide as `GetExpectedPackets()`, which wraps with the sequence
			 * number, so that the difference against it is taken in its own width.
			 */
			uint32_t expectedPrior{ 0 };
			/**
			 * Packets expected at last interval for score calculation.
			 */
			uint32_t expectedPriorScore{ 0 };
			/**
			 * Packets received at last interval.
			 *
			 * NOTE: As wide as the counter it snapshots, which does not wrap, so that
			 * the difference against it stays exact however long the stream runs.
			 */
			uint64_t receivedPrior{ 0 };
			/**
			 * Packets received at last interval for score calculation.
			 */
			uint64_t receivedPriorScore{ 0 };
			/**
			 * Packets retransmitted at last interval for score calculation.
			 */
			uint64_t retransmittedPriorScore{ 0 };
			/**
			 * Packets repaired at last interval for score calculation.
			 */
			uint64_t repairedPriorScore{ 0 };
			/**
			 * Timing data of the most recent Sender Report received.
			 */
			std::optional<SenderReportTiming> lastSenderReportTiming;
			/**
			 * Sender's packet count of the most recent Sender Report received.
			 */
			uint32_t lastSenderReportPacketCount{ 0 };
			/**
			 * Sender's octet count of the most recent Sender Report received.
			 */
			uint32_t lastSenderReportOctetCount{ 0 };
			/**
			 * Number of Sender Reports received.
			 */
			uint64_t senderReportsCount{ 0 };
			/**
			 * Local time at which the last valid RTP packet arrived.
			 */
			std::optional<int64_t> lastPacketAtUs;
			/**
			 * Most recent 'abs-capture-time' RTP header extension received.
			 */
			std::optional<AbsCaptureTime> lastAbsCaptureTime;
			/**
			 * Relative transit time for prev packet.
			 */
			int32_t transit{ 0 };
			uint8_t firSeqNumber{ 0 };
			int64_t reportedPacketsLost{ 0 };
			/**
			 * Only created if NACK is enabled.
			 */
			const std::unique_ptr<RTC::NackGenerator> nackGenerator;
			/**
			 * Only created by `SetRtx()`.
			 */
			std::unique_ptr<RTP::RtxStreamRecv> rtxStream;
			const std::unique_ptr<TimerHandleInterface> inactivityCheckPeriodicTimer;
			bool inactive{ false };
			/**
			 * Whether the packet being received made the stream restart.
			 */
			bool restarted{ false };
			const std::unique_ptr<TimerHandleInterface> spatialLayersActivityCheckPeriodicTimer;
			/**
			 * Whether each spatial layer was carrying traffic at the latest check.
			 * Empty unless this stream has more than a spatial layer.
			 */
			std::vector<bool> spatialLayersActivity;
			/**
			 * Media packets that are forwarded, each one counted once whether it
			 * arrives in the media stream or recovered by RTX, per spatial and temporal
			 * layer.
			 *
			 * @remarks
			 * - It measures the bitrate of the media of each layer, so a RTX packet
			 *   that recovers a packet already received is not counted again.
			 */
			TransmissionCounter transmissionCounter;
			/**
			 * Just valid media.
			 */
			RTC::RTP::RtpRateCalculator mediaTransmissionCounter;
			/**
			 * Payload bytes, leaving out RTP headers and padding, of every media packet
			 * whose sequence number is valid, whether it is forwarded or not.
			 *
			 * @remarks
			 * - RTX packets are counted by the RTX stream.
			 */
			uint64_t payloadBytes{ 0 };
			/**
			 * RTP header and padding bytes of the same packets as `payloadBytes`.
			 */
			uint64_t headerBytes{ 0 };
			/**
			 * SRTP packets of this stream, or of its RTX stream, that failed to be
			 * decrypted. They are not counted anywhere else.
			 */
			uint64_t packetsFailedDecryption{ 0 };
			/**
			 * Retransmissions received that can be forwarded. With RTX, every RTX
			 * packet whose original packet passes the checks. Without RTX, only the
			 * packets the `NackGenerator` had requested.
			 */
			uint64_t packetsRetransmitted{ 0 };
			/**
			 * Retransmissions received that recovered a packet not received before.
			 */
			uint64_t packetsRepaired{ 0 };
			/**
			 * Template dependency structure for Dependency Descriptor.
			 */
			RTP::Codecs::DependencyDescriptor::Context dependencyDescriptorContext;
			/**
			 * Extends the pictureIds of the codecs that carry one, so that a 7 bits
			 * sequence does not look like it goes back every 128 pictures.
			 */
			RTP::Codecs::PictureIdUnwrapper pictureIdUnwrapper;
		};
	} // namespace RTP
} // namespace RTC

#endif
