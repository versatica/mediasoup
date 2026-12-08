#ifndef MS_RTC_PRODUCER_HPP
#define MS_RTC_PRODUCER_HPP

#include "common.hpp"
#include "channel/ChannelRequest.hpp"
#include "channel/ChannelSocket.hpp"
#include "RTC/KeyFrameRequestManager.hpp"
#include "RTC/RTCP/packet/Packet.hpp"
#include "RTC/RTCP/packet/SenderReportPacket.hpp"
#include "RTC/RTCP/packet/extendedReports/DlrrExtendedReport.hpp"
#include "RTC/RTP/ExtensionMapping.hpp"
#include "RTC/RTP/Packet.hpp"
#include "RTC/RTP/RtpStreamRecv.hpp"
#include "RTC/RTP/rtpDictionaries.hpp"
#include "SharedInterface.hpp"
#include "Utils.hpp"
#include <FBS/producer.h>
#include <FBS/transport.h>
#include <ankerl/unordered_dense.h>
#include <string>
#include <vector>

namespace RTC
{
	class Producer : public RTC::RTP::RtpStreamRecv::Listener,
	                 public RTC::KeyFrameRequestManager::Listener,
	                 public Channel::ChannelSocket::RequestHandler,
	                 public Channel::ChannelSocket::NotificationHandler
	{
	public:
		class Listener
		{
		public:
			virtual ~Listener() = default;

		public:
			virtual void OnProducerReceiveData(RTC::Producer* producer, size_t len) = 0;

			virtual void OnProducerReceiveRtpPacket(
			  RTC::Producer* producer, RTC::RTP::Packet* packet, int64_t receivedAtUs) = 0;

			virtual void OnProducerPaused(RTC::Producer* producer) = 0;

			virtual void OnProducerResumed(RTC::Producer* producer) = 0;

			virtual void OnProducerNewRtpStream(
			  RTC::Producer* producer, RTC::RTP::RtpStreamRecv* rtpStream, uint32_t mappedSsrc) = 0;

			virtual void OnProducerRtpStreamScore(
			  RTC::Producer* producer,
			  const RTC::RTP::RtpStreamRecv* rtpStream,
			  uint8_t score,
			  uint8_t previousScore) = 0;

			virtual void OnProducerRtcpSenderReport(
			  RTC::Producer* producer, const RTC::RTP::RtpStreamRecv* rtpStream, bool first) = 0;

			virtual void OnProducerSpatialLayerActivityChanged(
			  RTC::Producer* producer,
			  const RTC::RTP::RtpStreamRecv* rtpStream,
			  uint8_t spatialLayer,
			  bool isActive) = 0;

			virtual void OnProducerRtpPacketReceived(RTC::Producer* producer, RTC::RTP::Packet* packet) = 0;

			virtual void OnProducerSendRtcpPacket(RTC::Producer* producer, const RTC::RTCP::Packet* packet) = 0;

			/**
			 * Obtains the worst remote fraction lost of all the Consumers consuming the
			 * given mapped SSRC of this Producer.
			 */
			virtual uint8_t OnProducerNeedWorstRemoteFractionLost(
			  RTC::Producer* producer, uint32_t mappedSsrc) = 0;

			/**
			 * Capture instant of the given RTP timestamp of the given RTP stream, expressed
			 * in our own monotonic clock.
			 *
			 * @returns No value while the capture instant cannot be told yet.
			 */
			virtual std::optional<int64_t> OnProducerNeedLocalCaptureAtUs(
			  RTC::Producer* producer, const RTC::RTP::RtpStreamRecv* rtpStream, uint32_t ts) = 0;

			/**
			 * Offset between the wall clock of the sender of this Producer and our own
			 * monotonic one (us).
			 *
			 * @returns No value while the offset cannot be told yet.
			 */
			virtual std::optional<int64_t> OnProducerNeedRemoteClockOffsetUs(const RTC::Producer* producer) = 0;
		};

	private:
		struct RtpEncodingMapping
		{
			std::string rid;
			std::optional<uint32_t> ssrc;
			uint32_t mappedSsrc{ 0 };
		};

	private:
		struct RtpMapping
		{
			ankerl::unordered_dense::map<uint8_t, uint8_t> codecs;
			std::vector<RtpEncodingMapping> encodings;
		};

	private:
		struct VideoOrientation
		{
			bool camera{ false };
			bool flip{ false };
			uint16_t rotation{ 0 };
		};

	public:
		enum class ReceiveRtpPacketResult : uint8_t
		{
			/**
			 * No stream exists for this SSRC.
			 */
			STREAM_NOT_FOUND,
			MEDIA,
			RETRANSMISSION
		};

	private:
		struct TraceEventTypes
		{
			bool rtp{ false };
			bool keyframe{ false };
			bool nack{ false };
			bool pli{ false };
			bool fir{ false };
			bool sr{ false };
		};

	public:
		/**
		 * @param rtcpSsrc - SSRC of the RTCP the Transport sends on its own behalf,
		 *   which is the sender SSRC of the feedback about the RTP streams.
		 */
		Producer(
		  SharedInterface* shared,
		  const std::string& id,
		  RTC::Producer::Listener* listener,
		  uint32_t rtcpSsrc,
		  const FBS::Transport::ProduceRequest* data);

		~Producer() override;

	public:
		flatbuffers::Offset<FBS::Producer::DumpResponse> FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder) const;

		flatbuffers::Offset<FBS::Producer::GetStatsResponse> FillBufferStats(
		  flatbuffers::FlatBufferBuilder& builder);

		RTC::RTP::Media::Kind GetKind() const
		{
			return this->kind;
		}

		const RTC::RTP::RtpParameters& GetRtpParameters() const
		{
			return this->rtpParameters;
		}

		const RTC::RTP::ExtensionMapping& GetRtpExtensionMapping() const
		{
			return this->rtpExtensionMapping;
		}

		RTC::RTP::RtpParameters::Type GetType() const
		{
			return this->type;
		}

		/**
		 * Whether this Producer was negotiated with transport-cc, which takes both
		 * the RTP header extension and the RTCP feedback.
		 */
		bool SupportsTransportCc() const;

		/**
		 * Whether this Producer was negotiated with REMB, whose RTP header extension
		 * is abs-send-time.
		 */
		bool SupportsRemb() const;

		bool IsPaused() const
		{
			return this->paused;
		}

		const ankerl::unordered_dense::map<RTC::RTP::RtpStreamRecv*, uint32_t>& GetRtpStreams() const
		{
			return this->mapRtpStreamMappedSsrc;
		}

		/**
		 * @returns The mapped SSRC of every encoding of this Producer.
		 */
		std::vector<uint32_t> GetMappedSsrcs() const
		{
			std::vector<uint32_t> mappedSsrcs;

			mappedSsrcs.reserve(this->rtpMapping.encodings.size());

			for (const auto& encoding : this->rtpMapping.encodings)
			{
				mappedSsrcs.push_back(encoding.mappedSsrc);
			}

			return mappedSsrcs;
		}

		const std::vector<uint8_t>* GetRtpStreamScores() const
		{
			return std::addressof(this->rtpStreamScores);
		}

		/**
		 * Mapped payload type of the RED codec (as seen by Consumers), or 0 if this
		 * Producer doesn't have a RED codec.
		 */
		uint8_t GetMappedRedPayloadType() const
		{
			return this->mappedRedPayloadType;
		}

		ReceiveRtpPacketResult ReceiveRtpPacket(RTC::RTP::Packet* packet, int64_t receivedAtUs);

		void ReceiveRtcpSenderReportPacket(
		  const RTC::RTCP::SenderReportPacket* senderReportPacket, int64_t receivedAtUs);

		/**
		 * @param ssrc - SSRC that a received RTCP BYE announced as gone, of a RTP
		 *   stream or of its RTX stream.
		 */
		void ReceiveRtcpBye(uint32_t ssrc);

		/**
		 * @param ssrc - SSRC of the XR packet that carried the DLRR sub-block.
		 *
		 * @returns Round trip time just measured (ms), or no value if this DLRR
		 *   sub-block refers to no Receiver Reference Time to measure it against.
		 */
		std::optional<float> ReceiveRtcpDlrrSubBlock(
		  uint32_t ssrc, const RTC::RTCP::DlrrExtendedReport::SubBlock& subBlock, int64_t receivedAtUs);

		/**
		 * Tell the RTP streams of this Producer the round trip time of the
		 * Transport, which is what they wait for a requested retransmission.
		 */
		void UpdateRttMs(int64_t rttMs);

		/**
		 * Whether it is time for the RTP streams of this Producer to report in a
		 * RTCP compound packet.
		 */
		[[nodiscard]] bool IsRtcpDue(int64_t nowUs) const
		{
			const int64_t elapsedMs = Utils::Time::TimeUsToMs(nowUs - this->lastRtcpSentAtUs);

			return static_cast<float>(elapsedMs * 1.15) >= this->maxRtcpIntervalMs;
		}

		/**
		 * Record the instant at which the RTP streams of this Producer last
		 * reported in a RTCP compound packet.
		 */
		void SetRtcpSentAtUs(int64_t sentAtUs);

		void RequestKeyFrame(uint32_t mappedSsrc);

	public:
		// Methods inherited from Channel::ChannelSocket::RequestHandler.

		void HandleRequest(Channel::ChannelRequest* request) override;

	public:
		// Methods inherited from Channel::ChannelSocket::NotificationHandler.

		void HandleNotification(Channel::ChannelNotification* notification) override;

	private:
		RTC::RTP::RtpStreamRecv* GetRtpStream(const RTC::RTP::Packet* packet);

		RTC::RTP::RtpStreamRecv* CreateRtpStream(
		  const RTC::RTP::Packet* packet,
		  const RTC::RTP::RtpCodecParameters& mediaCodec,
		  size_t encodingIdx);

		void NotifyNewRtpStream(RTC::RTP::RtpStreamRecv* rtpStream);

		[[nodiscard]] bool IsMediaPayloadType(
		  const RTC::RTP::RtpCodecParameters& mediaCodec, uint8_t payloadType) const;

		[[nodiscard]] bool MangleRtpPacket(RTC::RTP::Packet* packet, RTC::RTP::RtpStreamRecv* rtpStream) const;

		/**
		 * @param maxPacketTsChanged - Whether this packet became the one holding the
		 * highest RTP timestamp of its RTP stream, which happens just for the first
		 * arriving packet of each frame.
		 *
		 * @remarks
		 * - Not "advanced": the stream also takes a packet as its new reference when its
		 *   RTP timestamp is lower, be it the very first packet, a timestamp moving
		 *   backwards after prolonged sender inactivity or a sequence number resync.
		 */
		void PostProcessRtpPacket(
		  RTC::RTP::Packet* packet, RTC::RTP::RtpStreamRecv* rtpStream, bool maxPacketTsChanged);

		void EmitScore() const;

		void EmitTraceEventRtpAndKeyFrameTypes(const RTC::RTP::Packet* packet, bool isRtx = false) const;

		void EmitTraceEventRtcpPliType(uint32_t ssrc) const;

		void EmitTraceEventRtcpFirType(uint32_t ssrc) const;

		void EmitTraceEventRtcpNackType() const;

		void EmitTraceEventRtcpSenderReportType(const RTC::RTCP::SenderReportPacket* senderReportPacket) const;

		void EmitTraceEvent(const flatbuffers::Offset<FBS::Producer::TraceNotification>& notification) const;

	public:
		// Pure virtual methods inherited from RTC::RTP::RtpStreamRecv::Listener.

		void OnRtpStreamScore(RTC::RTP::RtpStream* rtpStream, uint8_t score, uint8_t previousScore) override;

		void OnRtpStreamSendRtcpPacket(
		  RTC::RTP::RtpStreamRecv* rtpStream, const RTC::RTCP::Packet* packet) override;

		uint8_t OnRtpStreamNeedWorstRemoteFractionLost(RTC::RTP::RtpStreamRecv* rtpStream) override;

		void OnRtpStreamSpatialLayerActivityChanged(
		  RTC::RTP::RtpStreamRecv* rtpStream, uint8_t spatialLayer, bool isActive) override;

		void OnRtpStreamRestarted(RTC::RTP::RtpStreamRecv* rtpStream, const RTC::RTP::Packet* packet) override;

		void OnRtpStreamKeyFrameRequired(RTC::RTP::RtpStreamRecv* rtpStream) override;

	public:
		// Pure virtual methods inherited from RTC::KeyFrameRequestManager::Listener.

		void OnKeyFrameNeeded(RTC::KeyFrameRequestManager* keyFrameRequestManager, uint32_t ssrc) override;

	public:
		const std::string id;

	private:
		SharedInterface* const shared;
		RTC::Producer::Listener* const listener;
		const uint32_t rtcpSsrc;
		ankerl::unordered_dense::map<uint32_t, std::unique_ptr<RTC::RTP::RtpStreamRecv>> mapSsrcRtpStream;
		const std::unique_ptr<RTC::KeyFrameRequestManager> keyFrameRequestManager;
		const RTC::RTP::Media::Kind kind;
		const RTC::RTP::RtpParameters rtpParameters;
		RTC::RTP::RtpParameters::Type type;
		RtpMapping rtpMapping;
		// Payload type of the RED codec (if any) and its mapped value.
		uint8_t redPayloadType{ 0 };
		uint8_t mappedRedPayloadType{ 0 };
		std::vector<RTC::RTP::RtpStreamRecv*> rtpStreamByEncodingIdx;
		std::vector<uint8_t> rtpStreamScores;
		ankerl::unordered_dense::map<uint32_t, RTC::RTP::RtpStreamRecv*> mapRtxSsrcRtpStream;
		ankerl::unordered_dense::map<RTC::RTP::RtpStreamRecv*, uint32_t> mapRtpStreamMappedSsrc;
		ankerl::unordered_dense::map<uint32_t, uint32_t> mapMappedSsrcSsrc;
		RTC::RTP::ExtensionMapping rtpExtensionMapping;
		bool paused;
		const bool enableMediasoupPacketIdHeaderExtension;
		RTC::RTP::Packet* currentRtpPacket{ nullptr };
		/**
		 * Timestamp when last RTCP was sent.
		 */
		int64_t lastRtcpSentAtUs{ 0 };
		const int64_t maxRtcpIntervalMs;
		/**
		 * Video orientation.
		 */
		bool videoOrientationDetected{ false };
		VideoOrientation videoOrientation;
		TraceEventTypes traceEventTypes;
	};
} // namespace RTC

#endif
