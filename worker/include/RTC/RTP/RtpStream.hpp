#ifndef MS_RTC_RTP_RTP_STREAM_HPP
#define MS_RTC_RTP_RTP_STREAM_HPP

#include "common.hpp"
#include "RTC/RTP/Packet.hpp"
#include "RTC/RTP/rtpDictionaries.hpp"
#include "SharedInterface.hpp"
#include <FBS/rtpStream.h>
#include <string>
#include <vector>

namespace RTC
{
	namespace RTP
	{
		class RtpStream
		{
		public:
			/**
			 * Largest jump forward in sequence number taken as a gap within the stream
			 * rather than as a restart of it.
			 */
			static constexpr uint16_t MaxDropout{ 3000 };
			/**
			 * How far back a sequence number may land for its packet to be taken as
			 * reordered rather than as a restart of the stream.
			 */
			static constexpr uint16_t MaxMisorder{ 1500 };
			/**
			 * Size of the RTP sequence number space, which is where it wraps around.
			 */
			static constexpr uint32_t RtpSeqMod{ uint32_t{ 1 } << 16 };

		protected:
			class Listener
			{
			public:
				virtual ~Listener() = default;

			public:
				virtual void OnRtpStreamScore(
				  RTP::RtpStream* rtpStream, uint8_t score, uint8_t previousScore) = 0;
			};

		public:
			/**
			 * RTX settings.
			 */
			struct Rtx
			{
				uint32_t ssrc;
				uint8_t payloadType;
			};

		public:
			struct Params
			{
				flatbuffers::Offset<FBS::RtpStream::Params> FillBuffer(
				  flatbuffers::FlatBufferBuilder& builder, const std::optional<Rtx>& rtx) const;

				size_t encodingIdx{ 0 };
				uint32_t ssrc{ 0 };
				uint8_t payloadType{ 0 };
				RTC::RTP::RtpCodecMimeType mimeType;
				uint32_t clockRate{ 0 };
				std::string rid;
				std::string cname;
				/**
				 * Sender SSRC of the RTCP feedback about this stream (NACK, PLI and FIR).
				 */
				uint32_t rtcpSenderSsrc{ 0 };
				bool useNack{ false };
				bool usePli{ false };
				bool useFir{ false };
				bool useInBandFec{ false };
				bool useDtx{ false };
				uint8_t spatialLayers{ 1 };
				uint8_t temporalLayers{ 1 };
				bool ksvc{ false };
			};

		public:
			/**
			 * Correspondence between wall clock and RTP timeline carried by an RTCP Sender
			 * Report.
			 */
			struct SenderReportMapping
			{
				/**
				 * NTP timestamp of the Sender Report (us).
				 */
				int64_t ntpUs;
				/**
				 * RTP timestamp the NTP timestamp above corresponds to.
				 */
				uint32_t ts;
			};

		public:
			struct ReceiveStreamPacketResult
			{
				/**
				 * Whether the packet was accepted by the stream.
				 */
				bool accepted{ false };
				/**
				 * Whether the packet moves the stream forward, that is, whether it is the
				 * first one or it raises the highest sequence number seen. Late packets
				 * (reordered or retransmitted) do not.
				 */
				bool movesStreamForward{ false };
			};

		public:
			RtpStream(
			  RTP::RtpStream::Listener* listener,
			  SharedInterface* shared,
			  const RTP::RtpStream::Params& params,
			  uint8_t initialScore);

			virtual ~RtpStream();

		public:
			virtual flatbuffers::Offset<FBS::RtpStream::Dump> FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) const;

			virtual flatbuffers::Offset<FBS::RtpStream::Stats> FillBufferStats(
			  flatbuffers::FlatBufferBuilder& builder);

			uint32_t GetEncodingIdx() const
			{
				return this->params.encodingIdx;
			}

			uint32_t GetSsrc() const
			{
				return this->params.ssrc;
			}

			uint8_t GetPayloadType() const
			{
				return this->params.payloadType;
			}

			const RTC::RTP::RtpCodecMimeType& GetMimeType() const
			{
				return this->params.mimeType;
			}

			uint32_t GetClockRate() const
			{
				return this->params.clockRate;
			}

			const std::string& GetRid() const
			{
				return this->params.rid;
			}

			const std::string& GetCname() const
			{
				return this->params.cname;
			}

			bool HasRtx() const
			{
				return this->rtx.has_value();
			}

			/**
			 * @remarks
			 * - It must be called once at most. A second call aborts.
			 */
			virtual void SetRtx(uint8_t payloadType, uint32_t ssrc);

			/**
			 * @returns No value if this stream has no RTX.
			 */
			std::optional<uint32_t> GetRtxSsrc() const
			{
				return this->rtx.has_value() ? std::optional<uint32_t>(this->rtx.value().ssrc) : std::nullopt;
			}

			/**
			 * @returns No value if this stream has no RTX.
			 */
			std::optional<uint8_t> GetRtxPayloadType() const
			{
				return this->rtx.has_value() ? std::optional<uint8_t>(this->rtx.value().payloadType)
				                             : std::nullopt;
			}

			uint8_t GetSpatialLayers() const
			{
				return this->params.spatialLayers;
			}

			bool HasDtx() const
			{
				return this->params.useDtx;
			}

			uint8_t GetTemporalLayers() const
			{
				return this->params.temporalLayers;
			}

			/**
			 * Whether the spatial layers only predict from each other on key frames,
			 * so each of them can be decoded without the ones below it.
			 */
			bool IsKSvc() const
			{
				return this->params.ksvc;
			}

			virtual ReceiveStreamPacketResult ReceiveStreamPacket(const RTP::Packet* packet);

			virtual void Pause() = 0;

			virtual void Resume() = 0;

			/**
			 * Bitrate of every spatial layer and every temporal layer.
			 */
			virtual int64_t GetBitrate(int64_t nowMs) = 0;

			void ResetScore(uint8_t score, bool notify);

			uint8_t GetFractionLost() const
			{
				return this->fractionLost;
			}

			int32_t GetPacketsLost() const
			{
				return this->packetsLost;
			}

			uint64_t GetPacketsDiscarded() const
			{
				return this->packetsDiscarded;
			}

			float GetLossPercentage() const
			{
				return static_cast<float>(this->fractionLost) * 100 / 256;
			}

			uint64_t GetPliCount() const
			{
				return this->pliCount;
			}

			uint64_t GetFirCount() const
			{
				return this->firCount;
			}

			/**
			 * Round trip time of this stream (ms), or no value while nothing has been
			 * measured.
			 */
			std::optional<float> GetRttMs() const
			{
				return this->rttMs;
			}

			uint32_t GetMaxPacketTs() const
			{
				return this->maxPacketTs;
			}

			/**
			 * Correspondence between wall clock and RTP timeline given by the last Sender
			 * Report.
			 *
			 * @returns No value if there has been no Sender Report yet.
			 */
			std::optional<RTP::RtpStream::SenderReportMapping> GetSenderReportMapping() const
			{
				return this->lastSenderReportMapping;
			}

			uint8_t GetScore() const
			{
				return this->score;
			}

		protected:
			bool UpdateSeq(const RTP::Packet* packet);

			/**
			 * Validates the sequence number of a requested retransmission, recovered
			 * by RTX or not. Unlike `UpdateSeq()`, it never changes the sequence
			 * number state nor restarts the stream, since it may be any requested
			 * packet, however old.
			 *
			 * @returns Whether the packet is valid, which it is unless it is too far
			 *   ahead of the highest sequence number seen.
			 */
			bool UpdateRecoveredSeq(const RTP::Packet* packet);

			/**
			 * Whether the given packet is a retransmission this stream requested, which
			 * is then validated as a packet recovered by RTX.
			 */
			virtual bool IsRequestedRetransmission(const RTP::Packet* /*packet*/) const
			{
				return false;
			}

			void UpdateScore(uint8_t score);

			void PacketRetransmitted(const RTP::Packet* packet);

			void PacketRepaired(const RTP::Packet* packet);

			uint32_t GetExpectedPackets() const
			{
				return this->expectedPacketsBeforeSeqReset + (this->cycles + this->maxSeq) - this->baseSeq +
				       1;
			}

		private:
			void InitSeq(uint16_t seq);

		protected:
			// Pure virtual method that must be implemented by the subclass.

			virtual void UserOnSequenceNumberReset() = 0;

		protected:
			RTP::RtpStream::Listener* const listener;
			SharedInterface* const shared;
			Params params;

			// Sequence number state, as in RFC 3550 appendix A.1.

			/**
			 * Highest seq. number seen.
			 */
			uint16_t maxSeq{ 0 };
			/**
			 * Shifted count of seq. number cycles.
			 */
			uint32_t cycles{ 0 };
			/**
			 * Base seq number.
			 */
			uint32_t baseSeq{ 0 };
			/**
			 * Packets expected before the last sequence number re-sync, so the count
			 * goes on across it.
			 *
			 * NOTE: As wide as `GetExpectedPackets()`, which wraps along with it.
			 */
			uint32_t expectedPacketsBeforeSeqReset{ 0 };
			/**
			 * Last 'bad' seq number + 1.
			 */
			uint32_t badSeq{ 0 };

			// Timestamps and loss.

			/**
			 * Highest timestamp seen.
			 */
			uint32_t maxPacketTs{ 0 };
			/**
			 * When the packet with highest timestamp was seen.
			 */
			int64_t maxPacketAtUs{ 0 };
			/**
			 * When the media in the packet with highest timestamp was captured, in our
			 * own monotonic clock.
			 *
			 * NOTE: Only meaningful in a send stream, whose packets arrive already
			 * carrying their capture instant. In a receive stream it is the Producer
			 * that tells it, once this class has already seen the packet, so it stays
			 * empty there.
			 */
			std::optional<int64_t> maxPacketCaptureAtUs;
			int32_t packetsLost{ 0 };
			uint8_t fractionLost{ 0 };
			/**
			 * Jitter in RTP timestamp units. As per spec it's kept as floating value
			 * although it's exposed as integer in the stats.
			 */
			float jitter{ 0.0F };

			// Counters never reset nor bounded, so as wide as their stats fields.

			uint64_t packetsDiscarded{ 0 };
			/**
			 * TODO: Remove when new stats are done.
			 */
			uint64_t packetsRetransmitted{ 0 };
			/**
			 * TODO: Remove when new stats are done.
			 */
			uint64_t packetsRepaired{ 0 };
			uint64_t nackCount{ 0 };
			uint64_t nackPacketCount{ 0 };
			uint64_t pliCount{ 0 };
			uint64_t firCount{ 0 };

			// Others.

			/**
			 * Packets repaired at last interval for score calculation.
			 */
			uint64_t repairedPriorScore{ 0 };
			/**
			 * Packets retransmitted at last interval for score calculation.
			 */
			uint64_t retransmittedPriorScore{ 0 };
			/**
			 * Correspondence between wall clock and RTP timeline given by the last
			 * Sender Report.
			 */
			std::optional<RTP::RtpStream::SenderReportMapping> lastSenderReportMapping;
			/**
			 * Round trip time measured on this stream (ms).
			 */
			std::optional<float> rttMs;
			/**
			 * Sum of all the round trip times measured on this stream (ms).
			 */
			double totalRttMs{ 0.0 };
			/**
			 * Number of round trip times measured on this stream.
			 */
			uint64_t rttMeasurementsCount{ 0 };
			/**
			 * V (voice activity) bit of the 'ssrc-audio-level' RTP header extension in
			 * the last valid RTP packet that carried it.
			 */
			std::optional<bool> lastVoiceActivityFlag;
			/**
			 * No value until `SetRtx()` is called.
			 */
			std::optional<Rtx> rtx;

		private:
			uint8_t score;
			std::vector<uint8_t> scores;
			/**
			 * Whether at least a RTP packet has been received.
			 */
			bool started{ false };
		};
	} // namespace RTP
} // namespace RTC

#endif
