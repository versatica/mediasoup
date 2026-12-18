#ifndef MS_RTC_BWE_SENDER_TRANSPORT_CONGESTION_CONTROLLER_HPP
#define MS_RTC_BWE_SENDER_TRANSPORT_CONGESTION_CONTROLLER_HPP

#include "common.hpp"
#include "handles/TimerHandleInterface.hpp"
#include "RTC/BWE/AlrDetector.hpp"
#include "RTC/BWE/BweTypes.hpp"
#include "RTC/BWE/DelayBasedBwe.hpp"
#include "RTC/BWE/FeedbackAdapter.hpp"
#include "RTC/BWE/LossBasedController.hpp"
#include "RTC/BWE/ProbeBitrateEstimator.hpp"
#include "RTC/BWE/ProbeController.hpp"
#include "RTC/BWE/ProbingScheduler.hpp"
#include "RTC/BWE/RobustThroughputEstimator.hpp"
#include "RTC/BWE/SendPacketHistory.hpp"
#include "RTC/BWE/TargetRateController.hpp"
#include "RTC/Consts.hpp"
#include "RTC/RTCP/packet/AnyReportPacket.hpp"
#include "RTC/RTCP/packet/TransportWideCcPacket.hpp"
#include "RTC/RTP/Packet.hpp"
#include "RTC/RTP/RtpStream.hpp"
#include "RTC/RTP/RtpStreamSend.hpp"
#include "SharedInterface.hpp"
#include <vector>

namespace RTC
{
	namespace BWE
	{
		/**
		 * Everything the sending side of a transport does about congestion, which
		 * amounts to deciding how much may be sent towards the remote endpoint.
		 *
		 * It owns the whole control loop and is, along with its receiving
		 * counterpart, the only part of the module that the transport deals with.
		 * What comes in is what leaves this endpoint and what the remote one reports
		 * back about it; what comes out is a target bitrate, for whoever shares it
		 * among the streams being sent, and the packets of a probe when the link has
		 * to be measured beyond what the media alone can tell.
		 */
		class SenderTransportCongestionController : public ProbingScheduler::Listener,
		                                            public RTC::RTP::RtpStreamSend::Listener,
		                                            public TimerHandleInterface::Listener
		{
		public:
			class Listener
			{
			public:
				virtual ~Listener() = default;

			public:
				/**
				 * The bitrate that may be sent towards the remote endpoint changed
				 * (bps).
				 */
				virtual void OnSenderTransportCongestionControllerTargetBitrate(
				  SenderTransportCongestionController* senderTransportCongestionController,
				  int64_t targetBitrate) = 0;

				/**
				 * A packet of a probe is ready to go out.
				 *
				 * @param sequenceNumber - The one given to the packet, which has to be
				 *   given back through `OnRtpPacketSent()` once the packet has actually
				 *   left, just like for a packet of media. There is none when the remote
				 *   peer does not report on each packet, in which case nothing was taken
				 *   note of and only the bytes of the packet count.
				 *
				 * @remarks
				 * - The packet must be sent before returning, since the next one is
				 *   built over the very same instance.
				 */
				virtual void OnSenderTransportCongestionControllerSendRtpProbePacket(
				  SenderTransportCongestionController* senderTransportCongestionController,
				  RTC::RTP::Packet* packet,
				  std::optional<int64_t> sequenceNumber) = 0;
			};

			/**
			 * What a packet about to be sent cannot tell about itself.
			 */
			struct RtpPacketToBeSentOptions
			{
				/**
				 * Whether it belongs to an audio stream.
				 */
				bool isAudio{ false };
				/**
				 * Whether it is being sent again after having been reported lost.
				 */
				bool isRetransmission{ false };
				/**
				 * SSRC of the media stream it retransmits, whether it goes out over RTX
				 * or not. It has no value unless it is a retransmission.
				 */
				std::optional<uint32_t> originalSsrc;
			};

			struct SenderTransportCongestionControllerOptions
			{
				/**
				 * Bitrate the control loop starts from, before anything has been
				 * measured (bps). It only means something until the first feedback
				 * arrives, which is why it is given once and never changed: starting
				 * over would mean throwing away what has been learnt since.
				 */
				int64_t startBitrate{ 300000 };
				/**
				 * Least that may ever be estimated (bps). It exists so that the loop
				 * cannot drive its own estimate to nothing, which would be
				 * unrecoverable: with nothing to hand out, nothing is sent, so there is
				 * nothing to measure and no way back up.
				 */
				int64_t minBitrate{ RTC::Consts::BweMinBitrate };
				/**
				 * Most that may ever be estimated (bps), or `Types::BitrateInfinite` to
				 * let the link decide.
				 */
				int64_t maxBitrate{ Types::BitrateInfinite };
			};

		private:
			/**
			 * What a call leaves to be done once it is over, so that nothing of this
			 * class is half way through anything by the time the listener is told and
			 * calls back in.
			 */
			struct PendingUpdate
			{
				/**
				 * Bursts that were asked for, which are handed to the scheduler all at
				 * once.
				 */
				std::vector<Types::ProbeClusterConfig> probeClusterConfigs;
				/**
				 * Target the listener is to be told about, when something it reasons
				 * about turned out to have changed.
				 *
				 * @remarks
				 * - It is worked out where the call would have announced it, and only
				 *   handed over at the end, since what is reconsidered along the way
				 *   depends on the order the original does things in.
				 */
				std::optional<int64_t> targetBitrateToNotify;
			};

		public:
			SenderTransportCongestionController(
			  Listener* listener,
			  SharedInterface* shared,
			  SenderTransportCongestionControllerOptions options);

			~SenderTransportCongestionController() override = default;

			SenderTransportCongestionController(const SenderTransportCongestionController&) = delete;

			SenderTransportCongestionController& operator=(const SenderTransportCongestionController&) = delete;

			/**
			 * Tell whether the transport can carry anything at all.
			 *
			 * @remarks
			 * - The initial probing waits for it, so forgetting it leaves it undone.
			 */
			void SetNetworkAvailable(bool networkAvailable);

			/**
			 * Tell whether the probing may run, which only makes sense once the remote
			 * peer can measure a burst and report back on it.
			 *
			 * @remarks
			 * - While it is off no burst goes out, whatever the estimator decides.
			 */
			void SetEnableProbing(bool enableProbing);

			/**
			 * Tell whether the remote peer negotiated transport-cc, which is what
			 * decides whether a packet can be reported on at all.
			 *
			 * @remarks
			 * - The room for the sequence number travels in every packet whatever the
			 *   peer negotiated, so the packet itself does not tell this apart.
			 */
			void SetTransportCcFeedbackSupported(bool transportCcFeedbackSupported);

			/**
			 * Take note of a packet that is about to be sent, and write into it the
			 * transport wide sequence number and the abs-send-time that go on the
			 * wire with it.
			 *
			 * @returns The sequence number given to the packet, which has to be given
			 *   back once the packet has actually left, or no value when the packet
			 *   carries no room for it or the remote peer cannot report on it. Such a
			 *   packet is not taken note of and only its bytes count.
			 */
			std::optional<int64_t> OnRtpPacketToBeSent(
			  RTC::RTP::Packet* packet, const RtpPacketToBeSentOptions& options);

			/**
			 * Feed the confirmation that a packet left through the socket.
			 *
			 * @param sequenceNumber - What `OnRtpPacketToBeSent()` returned for it.
			 * @param packetLength - Length of the RTP packet (bytes), which is what is
			 *   counted when there is no sequence number to look it up by.
			 */
			void OnRtpPacketSent(std::optional<int64_t> sequenceNumber, size_t packetLength, int64_t sentAtUs);

			/**
			 * Feed a received transport wide cc feedback, which is what the delay
			 * based estimation is drawn from.
			 */
			void ReceiveTransportWideCcFeedback(
			  const RTC::RTCP::TransportWideCcPacket* feedback, int64_t receivedAtUs);

			/**
			 * Feed what the RTCP Receiver Reports of a received RTCP packet measured,
			 * added up over all the streams they report on, which is where the loss of
			 * what we send is taken from.
			 *
			 * @remarks
			 * - The loss is never negative nor above the packets expected, since it only
			 *   counts what was lost on the way from us to the remote endpoint and not
			 *   on the uplink of the sender of each stream.
			 */
			void ReceiveRtcpReceiverReport(int64_t lostPackets, int64_t expectedPackets);

			/**
			 * @returns What the RTP probator stream lost since the previous report
			 *   block about it, and the round trip time measured with it.
			 */
			RTC::RTP::RtpStreamSend::ReceiverReportResult ReceiveProbatorRtcpReportBlock(
			  const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock, int64_t receivedAtUs);

			/**
			 * Feed a received REMB, the bitrate the remote endpoint says it is willing
			 * to receive.
			 */
			void ReceiveEstimatedBitrate(int64_t bitrate);

			/**
			 * Feed the round trip time towards the remote endpoint.
			 */
			void OnRttUpdate(int64_t rttUs);

			/**
			 * Bound what may be estimated (bps). The bitrate to start from is not
			 * among these, since it only applies before anything has been measured.
			 */
			void SetBitrateLimits(int64_t minBitrate, int64_t maxBitrate);

			/**
			 * Feed the total bitrate that the streams being sent would like to have
			 * (bps). It tells whether there is any point in probing higher.
			 */
			void SetDesiredBitrate(int64_t desiredBitrate);

			/**
			 * Bytes that every packet carries on top of its own length once it's on
			 * the network.
			 */
			void SetPacketOverhead(size_t packetOverhead);

			/**
			 * Latest target bitrate (bps).
			 */
			int64_t GetAvailableBitrate() const
			{
				return this->targetRateController.GetTargetBitrate();
			}

			/**
			 * Stream the probing packets are sent on.
			 */
			RTC::RTP::RtpStreamSend* GetProbatorRtpStream()
			{
				return std::addressof(this->probatorRtpStream);
			}

		public:
			// Pure virtual methods inherited from ProbingScheduler::Listener.

			void OnProbingSchedulerSendRtpPacket(
			  ProbingScheduler* probingScheduler,
			  RTC::RTP::Packet* packet,
			  const Types::ProbeCluster& probeCluster) override;

		public:
			// Pure virtual methods inherited from RTC::RTP::RtpStreamSend::Listener.

			void OnRtpStreamScore(RTC::RTP::RtpStream* rtpStream, uint8_t score, uint8_t previousScore) override;

			void OnRtpStreamRetransmitRtpPacket(
			  RTC::RTP::RtpStreamSend* rtpStream, RTC::RTP::Packet* packet) override;

		public:
			// Pure virtual methods inherited from RTC::TimerHandleInterface::Listener.

			void OnTimer(TimerHandleInterface* timer) override;

		private:
			/**
			 * Take note of a packet about to be sent and write its extensions, which
			 * is the same work for a packet of media and for one of a probe.
			 *
			 * @remarks
			 * - The two extensions are written apart from each other, since they
			 *   answer to different estimations.
			 * - 'abs-send-time' goes on every packet that has room for it and is not
			 *   audio.
			 *
			 * @returns No value when the packet has no room for the transport wide
			 *   sequence number, in which case nothing is taken note of.
			 */
			std::optional<int64_t> AddRtpPacket(
			  RTC::RTP::Packet* packet,
			  const RtpPacketToBeSentOptions& options,
			  std::optional<Types::ProbeCluster> probeCluster);

			/**
			 * Run everything that depends on time having passed rather than on
			 * anything having arrived, which is where the target may rise and where
			 * probes are decided.
			 */
			void Process();

			/**
			 * Take note of the bursts that were asked for, which go out once the call
			 * that asked for them is over.
			 */
			void AddProbeClusters(const std::vector<Types::ProbeClusterConfig>& clusterConfigs);

			/**
			 * Do everything the call leaves pending: hand the bursts to the scheduler
			 * and tell the listener about the target, but only when something it
			 * reasons about actually changed.
			 *
			 * @remarks
			 * - It is the last thing done by every entry point that may leave something
			 *   pending, and the only place where anything of this leaves the class.
			 */
			void ApplyPendingUpdate();

			/**
			 * Reconsider the target and take note of it when the listener has to be
			 * told, which is what every path that may have moved it ends with.
			 */
			void MayNotifyTargetBitrate(int64_t nowUs);

			/**
			 * Bring the bounds into a range the pieces below accept and hand them
			 * down.
			 *
			 * @param applyStartBitrate - Whether the bitrate to start from is handed
			 *   down along with them. It only is the first time, since doing it again
			 *   would force the target back to it and throw away everything the delay
			 *   based path has learnt since.
			 */
			void ResetConstraints(int64_t nowUs, bool applyStartBitrate);

		private:
			Listener* const listener;
			SharedInterface* const shared;
			const std::unique_ptr<TimerHandleInterface> processTimer;
			SendPacketHistory sendPacketHistory;
			FeedbackAdapter feedbackAdapter;
			DelayBasedBwe delayBasedBwe;
			RobustThroughputEstimator acknowledgedBitrateEstimator;
			TargetRateController targetRateController;
			AlrDetector alrDetector;
			ProbeController probeController;
			ProbeBitrateEstimator probeBitrateEstimator;
			ProbingScheduler probingScheduler;
			/**
			 * Stream the probing packets are sent on.
			 */
			RTC::RTP::RtpStreamSend probatorRtpStream;
			/**
			 * Bytes that every packet carries on top of its own length once it's on
			 * the network. They are added to the size of each packet given to the
			 * rate control.
			 */
			size_t packetOverhead{ 0 };
			/**
			 * Bounds in force, already brought into a range the pieces below accept.
			 * The one to start from is kept because a change of the other two has to
			 * be handed down along with it, and it is raised to the minimum where it
			 * is used rather than here, so that it stays what was asked for.
			 */
			int64_t minBitrate;
			const int64_t startBitrate;
			int64_t maxBitrate;
			/**
			 * Whether the probing may run, which the transport tells out of what its
			 * remote endpoint can measure.
			 */
			bool enableProbing{ false };
			/**
			 * Whether the remote peer negotiated transport-cc. While it did not, no
			 * packet is taken note of, since none of them can ever be reported on.
			 */
			bool transportCcFeedbackSupported{ false };
			/**
			 * Whether anything has been sent and whether any transport-cc feedback has
			 * arrived, which tell apart a transport that is not being used from one
			 * whose remote endpoint does not report.
			 */
			bool firstPacketSent{ false };
			bool firstTransportFeedbackReceived{ false };
			/**
			 * Whether the sender was not filling the link when the latest feedback was
			 * handled, so that the instant it stopped being so can be told.
			 */
			bool previouslyInAlr{ false };
			/**
			 * What the listener was last told about, which is what tells whether there
			 * is anything new to tell.
			 */
			std::optional<int64_t> lastTargetBitrate;
			uint8_t lastFractionLost{ 0 };
			int64_t lastRttUs{ 0 };
			LossBasedController::State lastLossBasedState{ LossBasedController::State::DELAY_BASED_ESTIMATE };
			bool lastIsBandwidthLimited{ true };
			/**
			 * What the call being served leaves to be done once it is over.
			 */
			PendingUpdate pendingUpdate;
		};
	} // namespace BWE
} // namespace RTC

#endif
