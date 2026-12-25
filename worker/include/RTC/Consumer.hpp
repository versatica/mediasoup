#ifndef MS_RTC_CONSUMER_HPP
#define MS_RTC_CONSUMER_HPP

#include "common.hpp"
#include "channel/ChannelRequest.hpp"
#include "channel/ChannelSocket.hpp"
#include "RTC/BWE/BitrateAllocator.hpp"
#include "RTC/ConsumerTypes.hpp"
#include "RTC/ProducerStreamManager.hpp"
#include "RTC/RTCP/packet/AnyPayloadSpecificFeedbackPacket.hpp"
#include "RTC/RTCP/packet/AnyReportPacket.hpp"
#include "RTC/RTCP/packet/NackPacket.hpp"
#include "RTC/RTP/Packet.hpp"
#include "RTC/RTP/RtpStreamRecv.hpp"
#include "RTC/RTP/RtpStreamSend.hpp"
#include "RTC/RTP/RtpTypes.hpp"
#include "RTC/SeqManager.hpp"
#include "RTC/StatsCollector.hpp"
#include "SharedInterface.hpp"
#include "Utils.hpp"
#include <FBS/RTC/Consumer.h>
#include <FBS/RTC/Transport.h>
#include <flatbuffers/buffer.h>
#include <flatbuffers/flatbuffer_builder.h>
#include <ankerl/unordered_dense.h>
#include <array>
#include <bitset>
#include <map>
#include <string>
#include <vector>

namespace RTC
{
	class Consumer : public Channel::ChannelSocket::RequestHandler,
	                 public RTC::RTP::RtpStreamSend::Listener,
	                 public RTC::BWE::BitrateAllocator::Candidate,
	                 public RTC::ProducerStreamManager::Listener
	{
	private:
		using RetransmissionBuffer =
		  std::map<uint16_t, std::shared_ptr<RTC::RTP::Packet>, RTC::SeqManager<uint16_t>::SeqLowerThan>;

	public:
		class Listener
		{
		public:
			virtual ~Listener() = default;

		public:
			/**
			 * @param discardedOnSend - Counters of the stream the packet belongs to,
			 *   for the send callback of the packet to hold a weak reference to.
			 */
			virtual void OnConsumerSendRtpPacket(
			  RTC::Consumer* consumer,
			  RTC::RTP::Packet* packet,
			  const std::shared_ptr<RTC::RTP::RtpStreamSend::DiscardedOnSend>& discardedOnSend) = 0;

			/**
			 * @param discardedOnSend - Counters of the stream the packet belongs to,
			 *   for the send callback of the packet to hold a weak reference to.
			 */
			virtual void OnConsumerRetransmitRtpPacket(
			  RTC::Consumer* consumer,
			  RTC::RTP::Packet* packet,
			  const std::shared_ptr<RTC::RTP::RtpStreamSend::DiscardedOnSend>& discardedOnSend) = 0;

			virtual void OnConsumerKeyFrameRequested(RTC::Consumer* consumer, uint32_t mappedSsrc) = 0;

			virtual void OnConsumerNeedBitrateChange(RTC::Consumer* consumer) = 0;

			virtual void OnConsumerProducerClosed(RTC::Consumer* consumer) = 0;
		};

	private:
		static void StorePacketInTargetLayerRetransmissionBuffer(
		  RetransmissionBuffer& targetLayerRetransmissionBuffer,
		  RTC::RTP::Packet* packet,
		  std::shared_ptr<RTC::RTP::Packet>& sharedPacket);

	public:
		Consumer(
		  SharedInterface* shared,
		  const std::string& id,
		  const std::string& transportStatsId,
		  const std::string& producerId,
		  RTC::Consumer::Listener* listener,
		  const FBS::RTC::TransportConsumeRequest* data);

		~Consumer() override;

		flatbuffers::Offset<FBS::RTC::ConsumerDump> FillBuffer(flatbuffers::FlatBufferBuilder& builder) const;

		void FillBufferStats(
		  flatbuffers::FlatBufferBuilder& builder, RTC::StatsCollector& statsCollector) const;

		flatbuffers::Offset<FBS::RTC::ConsumerScore> FillBufferScore(
		  flatbuffers::FlatBufferBuilder& builder) const;

		RTC::RTP::Types::MediaKind GetKind() const
		{
			return this->kind;
		}

		const RTC::RTP::Types::RtpParameters& GetRtpParameters() const
		{
			return this->rtpParameters;
		}

		const RTC::RTP::Types::ExtensionMapping& GetRtpExtensionMapping() const
		{
			return this->rtpExtensionMapping;
		}

		/**
		 * Whether this Consumer negotiated the Dependency Descriptor header
		 * extension. Only then is the payload descriptor made out of it
		 * used for this Consumer.
		 */
		bool PrefersDependencyDescriptor() const
		{
			return this->rtpExtensionMapping.dependencyDescriptor != 0;
		}

		RTC::RTP::Types::RtpParametersType GetType() const
		{
			return this->type;
		}

		/**
		 * Whether this Consumer was negotiated with transport-cc, which takes both
		 * the RTP header extension and the RTCP feedback.
		 */
		bool SupportsTransportCc() const;

		/**
		 * Whether this Consumer was negotiated with REMB, whose RTP header extension
		 * is abs-send-time.
		 */
		bool SupportsRemb() const;

		RTC::ConsumerTypes::VideoLayers GetPreferredLayers() const
		{
			return this->producerStreamManager->GetPreferredLayers();
		}

		const std::vector<uint32_t>& GetMediaSsrcs() const
		{
			return this->mediaSsrcs;
		}

		const std::vector<uint32_t>& GetRtxSsrcs() const
		{
			return this->rtxSsrcs;
		}

		const std::vector<RTC::RTP::Types::RtpEncodingParameters>& GetConsumableRtpEncodings() const
		{
			return this->consumableRtpEncodings;
		}

		std::vector<RTC::RTP::RtpStreamSend*> GetRtpStreams() const
		{
			std::vector<RTC::RTP::RtpStreamSend*> rtpStreams;

			rtpStreams.reserve(this->rtpStreams.size());

			for (const auto& rtpStream : this->rtpStreams)
			{
				rtpStreams.push_back(rtpStream.get());
			}

			return rtpStreams;
		}

		bool IsActive() const override
		{
			return (
			  this->transportConnected && !this->paused && !this->producerPaused && !this->producerClosed);
		}

		void TransportConnected();

		void TransportDisconnected();

		bool IsPaused() const
		{
			return this->paused;
		}

		bool IsProducerPaused() const
		{
			return this->producerPaused;
		}

		void ProducerPaused();

		void ProducerResumed();

		void ProducerRtpStream(RTC::RTP::RtpStreamRecv* rtpStream, uint32_t mappedSsrc);

		void ProducerNewRtpStream(RTC::RTP::RtpStreamRecv* rtpStream, uint32_t mappedSsrc);

		void ProducerRtpStreamScores(const std::vector<uint8_t>* scores);

		void ProducerRtpStreamScore(
		  const RTC::RTP::RtpStreamRecv* rtpStream, uint8_t score, uint8_t previousScore);

		void ProducerRtcpSenderReport(const RTC::RTP::RtpStreamRecv* rtpStream, bool first);

		void ProducerSpatialLayerActivityChanged(
		  const RTC::RTP::RtpStreamRecv* rtpStream, uint8_t spatialLayer, bool isActive);

		void ProducerClosed();

		/**
		 * Tell whether a bitrate allocation is running for this Transport, which is
		 * what decides whether this one asks for bitrate or helps itself.
		 *
		 * @remarks
		 * - While it is false there is nobody to answer a round, so nothing about
		 *   bitrate or layers is told to the Transport.
		 */
		void SetBweManaged(bool bweManaged);

		const std::string& GetBitrateAllocationId() const override;

		uint8_t GetBitrateWeight() const override;

		RTC::BWE::BitrateAllocator::Candidate::BitrateOptions GetBitrateOptions() const override;

		void SetBitrateOption(const RTC::BWE::BitrateAllocator::Candidate::BitrateOption& option) override;

		int64_t GetDesiredBitrate() const;

		void SendRtpPacket(RTC::RTP::Packet* packet, std::shared_ptr<RTC::RTP::Packet>& sharedPacket);

		/**
		 * Whether it is time for the RTP streams of this Consumer to report in a
		 * RTCP compound packet.
		 */
		[[nodiscard]] bool IsRtcpDue(int64_t nowUs) const
		{
			const int64_t elapsedMs = Utils::Time::TimeUsToMs(nowUs - this->lastRtcpSentAtUs);

			return static_cast<float>(elapsedMs * 1.15) >= this->maxRtcpIntervalMs;
		}

		/**
		 * Record the instant at which the RTP streams of this Consumer last
		 * reported in a RTCP compound packet.
		 */
		void SetRtcpSentAtUs(int64_t sentAtUs);

		/**
		 * Worst remote fraction lost among the RTP streams of this Consumer.
		 */
		uint8_t GetWorstRemoteFractionLost(uint32_t mappedSsrc) const;

		void ReceiveRtcpNackPacket(const RTC::RTCP::NackPacket* nackPacket);

		void ReceiveRtcpKeyFrameRequest(
		  RTC::RTCP::AnyPayloadSpecificFeedbackPacket::MessageType messageType, uint32_t ssrc);

		/**
		 * @returns What this report block says about the link to the remote
		 *   endpoint.
		 */
		RTC::RTP::RtpStreamSend::ReceiverReportResult ReceiveRtcpReportBlock(
		  const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock, int64_t receivedAtUs);

		/**
		 * @returns What the RTX stream lost since the previous report block about
		 *   it, or no value if it measures nothing.
		 */
		std::optional<RTC::RTP::RtpStreamSend::Loss> ReceiveRtxRtcpReportBlock(
		  const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock);

		int64_t GetTransmissionRate(int64_t nowMs);

		/**
		 * Longest round trip time measured on the RTP streams of this Consumer, or
		 * no value while none of them has measured any.
		 */
		std::optional<float> GetRttMs() const;

	public:
		// Methods inherited from Channel::ChannelSocket::RequestHandler.

		void HandleRequest(Channel::ChannelRequest* request) override;

	private:
		void UserOnTransportConnected();

		void UserOnTransportDisconnected();

		void UserOnPaused();

		void UserOnResumed();

	private:
		void CreateRtpStreams();

	private:
		void EmitScore() const;

		void EmitLayersChange() const;

		void EmitTraceEventRtpAndKeyFrameTypes(const RTC::RTP::Packet* packet, bool isRtx = false) const;

		void EmitTraceEventRtcpPliType(uint32_t ssrc) const;

		void EmitTraceEventRtcpFirType(uint32_t ssrc) const;

		void EmitTraceEventRtcpNackType() const;

		void EmitTraceEvent(
		  const flatbuffers::Offset<FBS::RTC::ConsumerTraceNotification>& notification) const;

	public:
		// Pure virtual methods inherited from RtpStreamSend::Listener.

		void OnRtpStreamScore(RTC::RTP::RtpStream* rtpStream, uint8_t score, uint8_t previousScore) override;

		void OnRtpStreamRetransmitRtpPacket(
		  RTC::RTP::RtpStreamSend* rtpStream, RTC::RTP::Packet* packet) override;

	public:
		// Pure virtual methods inherited from ProducerStreamManager::Listener.

		void OnProducerStreamManagerKeyFrameRequested(uint32_t mappedSsrc) override;

		void OnProducerStreamManagerNeedBitrateChange() override;

		void OnProducerStreamManagerLayersChanged() override;

		void OnProducerStreamManagerClearRetransmissionBuffer() override;

		void OnProducerStreamManagerScore() override;

	public:
		const std::string id;
		/**
		 * Id of the transport stats object of the Transport this Consumer belongs to.
		 */
		const std::string transportStatsId;
		const std::string producerId;

	private:
		SharedInterface* const shared;
		RTC::Consumer::Listener* const listener;
		const RTC::RTP::Types::MediaKind kind;
		const RTC::RTP::Types::RtpParameters rtpParameters;
		RTC::RTP::Types::RtpParametersType type;
		std::vector<RTC::RTP::Types::RtpEncodingParameters> consumableRtpEncodings;
		RTC::RTP::Types::ExtensionMapping rtpExtensionMapping;
		const std::vector<uint8_t>* producerRtpStreamScores{ nullptr };
		std::bitset<128> supportedCodecPayloadTypes;
		int64_t lastRtcpSentAtUs{ 0 };
		const int64_t maxRtcpIntervalMs;
		/**
		 * Whether a bitrate allocation is running for this Transport. While it is
		 * false nobody would answer a round, so this one is told nothing about
		 * bitrate and its manager applies the layers it works out.
		 */
		bool bweManaged{ false };
		uint8_t priority{ 1 };
		RTC::ConsumerTypes::TraceEventTypes traceEventTypes;

		// Per-Consumer egress rewrite state. Populated when the TransportConsumeRequest
		// carries a ConsumerRtpMapping, otherwise remains empty and the send
		// path behaves exactly as before (no rewrite).
		// egressPayloadTypeMap[producerPt] = wirePt, empty means no mapping.
		std::array<std::optional<uint8_t>, 128> egressPayloadTypeMap{};
		// Zero keeps the original id. `Packet::PadExtensionId` selects padding.
		// Index 0 is unused, indices 1..14 are meaningful for RFC 8285
		// one-byte extension ids.
		std::array<uint8_t, 15> egressHeaderExtensionIdMap{};

		const bool pipe;
		std::vector<std::unique_ptr<RTC::RTP::RtpStreamSend>> rtpStreams;
		ankerl::unordered_dense::map<uint32_t, uint32_t> mapMappedSsrcSsrc;
		ankerl::unordered_dense::map<uint32_t, RTC::RTP::RtpStreamSend*> mapSsrcRtpStream;
		ankerl::unordered_dense::map<RTC::RTP::RtpStreamSend*, RTC::SeqManager<uint16_t>> mapRtpStreamRtpSeqManager;
		/**
		 * Buffers to store packets that arrive earlier than the first packet of the
		 * video key frame.
		 */
		ankerl::unordered_dense::map<RTC::RTP::RtpStreamSend*, RetransmissionBuffer>
		  mapRtpStreamTargetLayerRetransmissionBuffer;
		std::vector<uint32_t> mediaSsrcs;
		std::vector<uint32_t> rtxSsrcs;
		bool transportConnected{ false };
		bool paused;
		bool producerPaused{ false };
		bool producerClosed{ false };
		bool lastSentPacketHasMarker{ false };
		std::unique_ptr<RTC::ProducerStreamManager> producerStreamManager;
	};
} // namespace RTC

#endif
