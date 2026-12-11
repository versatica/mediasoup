#define MS_CLASS "RTC::RTP::RtpStream"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/RTP/RtpStream.hpp"
#include "Logger.hpp"
#include "Utils.hpp"
#include <cmath> // std::round()

namespace RTC
{
	namespace RTP
	{
		/* Static. */

		static constexpr size_t ScoreHistogramLength{ 24 };

		/* Instance methods. */

		RtpStream::RtpStream(
		  RTP::RtpStream::Listener* listener,
		  SharedInterface* shared,
		  const RTP::RtpStream::Params& params,
		  uint8_t initialScore)
		  : listener(listener), shared(shared), params(params), score(initialScore)
		{
			MS_TRACE();
		}

		RtpStream::~RtpStream()
		{
			MS_TRACE();
		}

		flatbuffers::Offset<FBS::RtpStream::Dump> RtpStream::FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder) const
		{
			MS_TRACE();

			// Add params.
			const auto params = this->params.FillBuffer(builder, this->rtx);

			return FBS::RtpStream::CreateDump(builder, params, this->score);
		}

		flatbuffers::Offset<FBS::RtpStream::Stats> RtpStream::FillBufferStats(
		  flatbuffers::FlatBufferBuilder& builder)
		{
			MS_TRACE();

			const int64_t nowMs  = this->shared->GetTimeMs();
			const auto mediaKind = this->params.mimeType.type == RTC::RTP::RtpCodecMimeType::Type::AUDIO
			                         ? FBS::RtpParameters::MediaKind::AUDIO
			                         : FBS::RtpParameters::MediaKind::VIDEO;

			const auto baseStats = FBS::RtpStream::CreateBaseStatsDirect(
			  builder,
			  static_cast<uint64_t>(nowMs),
			  this->params.ssrc,
			  mediaKind,
			  this->params.mimeType.ToString().c_str(),
			  this->packetsLost,
			  this->fractionLost,
			  static_cast<uint32_t>(this->jitter),
			  this->packetsDiscarded,
			  this->packetsRetransmitted,
			  this->packetsRepaired,
			  this->nackCount,
			  this->nackPacketCount,
			  this->pliCount,
			  this->firCount,
			  !this->params.rid.empty() ? this->params.rid.c_str() : nullptr,
			  this->rtx.has_value() ? flatbuffers::Optional<uint32_t>(this->rtx.value().ssrc)
				                      : flatbuffers::nullopt,
			  // TODO: Remove when new stats are done. RTX packets discarded are not
			  // known here anymore.
			  0,
			  this->rttMs,
			  this->score);

			return FBS::RtpStream::CreateStats(
			  builder, FBS::RtpStream::StatsData::BaseStats, baseStats.Union());
		}

		void RtpStream::SetRtx(uint8_t payloadType, uint32_t ssrc)
		{
			MS_TRACE();

			MS_ASSERT(!this->rtx.has_value(), "RTX already set");

			this->rtx = Rtx{ .ssrc = ssrc, .payloadType = payloadType };
		}

		RtpStream::ReceiveStreamPacketResult RtpStream::ReceiveStreamPacket(const RTP::Packet* packet)
		{
			MS_TRACE();

			const uint16_t seq = packet->GetSequenceNumber();

			// Whether this is the first packet of the stream, and the extended highest
			// sequence number before it, to tell whether it moves the stream forward.
			const bool isFirstPacket          = !this->started;
			const uint32_t prevExtendedMaxSeq = this->cycles + this->maxSeq;

			// If this is the first packet seen, initialize stuff.
			if (!this->started)
			{
				InitSeq(seq);

				this->started              = true;
				this->maxPacketTs          = packet->GetTimestamp();
				this->maxPacketAtUs        = this->shared->GetTimeUs();
				this->maxPacketCaptureAtUs = packet->GetCaptureAtUs();
			}

			// If not a valid packet ignore it.
			//
			// NOTE: A requested retransmission may be far older than the allowed
			// misorder, and it must neither be discarded nor taken as the start of a
			// restarted stream.
			if (!(IsRequestedRetransmission(packet) ? UpdateRecoveredSeq(packet) : UpdateSeq(packet)))
			{
				MS_WARN_TAG(
				  rtp,
				  "invalid packet [ssrc:%" PRIu32 ", seq:%" PRIu16 "]",
				  packet->GetSsrc(),
				  packet->GetSequenceNumber());

				return { .accepted = false };
			}

			// Update highest seen RTP timestamp.
			if (Utils::Number::IsHigherThan<uint32_t>(packet->GetTimestamp(), this->maxPacketTs))
			{
				this->maxPacketTs          = packet->GetTimestamp();
				this->maxPacketAtUs        = this->shared->GetTimeUs();
				this->maxPacketCaptureAtUs = packet->GetCaptureAtUs();
			}

			// Late packets (reordered or retransmitted) say nothing about the current
			// state of the stream.
			const bool movesStreamForward =
			  isFirstPacket || this->cycles + this->maxSeq != prevExtendedMaxSeq;

			// Store the voice activity just with packets that move the stream forward.
			if (movesStreamForward)
			{
				uint8_t volume{ 0 };
				bool voice{ false };

				if (packet->ReadSsrcAudioLevel(volume, voice))
				{
					this->lastVoiceActivityFlag = voice;
				}
			}

			return { .accepted = true, .movesStreamForward = movesStreamForward };
		}

		void RtpStream::ResetScore(uint8_t score, bool notify)
		{
			MS_TRACE();

			this->scores.clear();

			if (this->score != score)
			{
				const auto previousScore = this->score;

				this->score = score;

				// Notify the listener.
				if (notify)
				{
					this->listener->OnRtpStreamScore(this, score, previousScore);
				}
			}
		}

		bool RtpStream::UpdateSeq(const RTP::Packet* packet)
		{
			MS_TRACE();

			const uint16_t seq    = packet->GetSequenceNumber();
			const uint16_t udelta = seq - this->maxSeq;

			// If the new packet sequence number is greater than the max seen but not
			// "so much bigger", accept it.
			// NOTE: `udelta` also handles the case of a new cycle, that is:
			//    maxSeq:65535, seq:0 => udelta:1
			if (udelta < RtpStream::MaxDropout)
			{
				// In order, with permissible gap.
				if (seq < this->maxSeq)
				{
					// Sequence number wrapped: count another 64K cycle.
					this->cycles += RtpStream::RtpSeqMod;
				}

				this->maxSeq = seq;

				// Timestamp moved backwards despite in-order sequence number. Likely
				// caused by prolonged Producer inactivity (e.g., overnight pause).
				if (Utils::Number::IsLowerThan<uint32_t>(packet->GetTimestamp(), this->maxPacketTs))
				{
					MS_DEBUG_TAG(
					  rtp,
					  "timestamp moved backwards, updating [ssrc:%" PRIu32 ", seq:%" PRIu16
					  ", old maxPacketTs:%" PRIu32 ", new maxPacketTs:%" PRIu32 "]",
					  packet->GetSsrc(),
					  packet->GetSequenceNumber(),
					  this->maxPacketTs,
					  packet->GetTimestamp());

					this->maxPacketTs          = packet->GetTimestamp();
					this->maxPacketAtUs        = this->shared->GetTimeUs();
					this->maxPacketCaptureAtUs = packet->GetCaptureAtUs();
				}
			}
			// Too old packet received (older than the allowed misorder).
			// Or too new packet (more than acceptable dropout).
			else if (udelta <= RtpStream::RtpSeqMod - RtpStream::MaxMisorder)
			{
				// The sequence number made a very large jump. If two sequential packets
				// arrive, accept the latter.
				if (seq == this->badSeq)
				{
					// Two sequential packets. Assume that the other side restarted without
					// telling us so just re-sync (i.e., pretend this was the first packet).
					MS_WARN_TAG(
					  rtp,
					  "too bad sequence number, re-syncing RTP [ssrc:%" PRIu32 ", seq:%" PRIu16 "]",
					  packet->GetSsrc(),
					  packet->GetSequenceNumber());

					// Keep counting the packets expected so far, so the jump in sequence
					// number is not taken as packets lost.
					this->expectedPacketsBeforeSeqReset = GetExpectedPackets();

					InitSeq(seq);

					this->maxPacketTs          = packet->GetTimestamp();
					this->maxPacketAtUs        = this->shared->GetTimeUs();
					this->maxPacketCaptureAtUs = packet->GetCaptureAtUs();

					// Notify the subclass about it.
					UserOnSequenceNumberReset();
				}
				else
				{
					MS_WARN_TAG(
					  rtp,
					  "bad sequence number, ignoring packet [ssrc:%" PRIu32 ", seq:%" PRIu16 "]",
					  packet->GetSsrc(),
					  packet->GetSequenceNumber());

					this->badSeq = (seq + 1U) & (RtpStream::RtpSeqMod - 1);

					// Packet discarded due to late or early arriving.
					this->packetsDiscarded++;

					return false;
				}
			}
			// Acceptable misorder.
			else
			{
				// Do nothing.
			}

			return true;
		}

		bool RtpStream::UpdateRecoveredSeq(const RTP::Packet* packet)
		{
			MS_TRACE();

			const uint16_t seq    = packet->GetSequenceNumber();
			const uint16_t udelta = seq - this->maxSeq;

			// Ahead of the highest sequence number seen but not "so much bigger". It
			// leaves the sequence number state as it is, since that state only tells
			// about the packets received in the SSRC of the stream.
			if (udelta < RtpStream::MaxDropout)
			{
				return true;
			}

			// Behind the highest sequence number seen, however far. It leaves the
			// sequence number state as it is, and the `NackGenerator` tells whether it
			// was requested.
			if (udelta > RtpStream::RtpSeqMod / 2)
			{
				return true;
			}

			// Too far ahead to be any requested packet.
			this->packetsDiscarded++;

			return false;
		}

		void RtpStream::UpdateScore(uint8_t score)
		{
			MS_TRACE();

			// Add the score into the histogram.
			if (this->scores.size() == ScoreHistogramLength)
			{
				this->scores.erase(this->scores.begin());
			}

			const auto previousScore = this->score;

			// Compute new effective score taking into account entries in the histogram.
			this->scores.push_back(score);

			// Scoring mechanism is a weighted average.
			//
			// The more recent the score is, the more weight it has. The oldest score
			// has a weight of 1 and subsequent scores weight is increased by one
			// sequentially.
			//
			// Ie:
			// - scores: [1,2,3,4]
			// - this->scores = ((1) + (2+2) + (3+3+3) + (4+4+4+4)) / 10 = 2.8 => 3

			size_t weight{ 0 };
			size_t samples{ 0 };
			size_t totalScore{ 0 };

			for (const auto historyScore : this->scores)
			{
				weight++;
				samples += weight;
				totalScore += weight * historyScore;
			}

			// clang-tidy "thinks" that this can lead to division by zero but we are
			// smarter.
			// NOLINTNEXTLINE(clang-analyzer-core.DivideZero)
			this->score = static_cast<uint8_t>(std::round(static_cast<double>(totalScore) / samples));

			// Call the listener if the global score has changed.
			if (this->score != previousScore)
			{
				MS_DEBUG_TAG(
				  score,
				  "[added score:%" PRIu8 ", previous computed score:%" PRIu8 ", new computed score:%" PRIu8
				  "] (calling listener)",
				  score,
				  previousScore,
				  this->score);

				this->listener->OnRtpStreamScore(this, this->score, previousScore);
			}
			else
			{
#if MS_LOG_DEV_LEVEL == 3
				MS_DEBUG_TAG(
				  score,
				  "[added score:%" PRIu8 ", previous computed score:%" PRIu8 ", new computed score:%" PRIu8
				  "] (no change)",
				  score,
				  previousScore,
				  this->score);
#endif
			}
		}

		void RtpStream::PacketRetransmitted(const RTP::Packet* /*packet*/)
		{
			MS_TRACE();

			this->packetsRetransmitted++;
		}

		void RtpStream::PacketRepaired(const RTP::Packet* /*packet*/)
		{
			MS_TRACE();

			this->packetsRepaired++;
		}

		void RtpStream::InitSeq(uint16_t seq)
		{
			MS_TRACE();

			// Initialize/reset RTP counters.
			this->baseSeq = seq;
			this->maxSeq  = seq;
			// So seq == badSeq is false.
			this->badSeq = RtpStream::RtpSeqMod + 1;
			this->cycles = 0;
		}

		flatbuffers::Offset<FBS::RtpStream::Params> RtpStream::Params::FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder, const std::optional<Rtx>& rtx) const
		{
			MS_TRACE();

			return FBS::RtpStream::CreateParamsDirect(
			  builder,
			  this->encodingIdx,
			  this->ssrc,
			  this->payloadType,
			  this->mimeType.ToString().c_str(),
			  this->clockRate,
			  this->rid.c_str(),
			  this->cname.c_str(),
			  rtx.has_value() ? flatbuffers::Optional<uint32_t>(rtx.value().ssrc) : flatbuffers::nullopt,
			  rtx.has_value() ? flatbuffers::Optional<uint8_t>(rtx.value().payloadType)
				                : flatbuffers::nullopt,
			  this->useNack,
			  this->usePli,
			  this->useFir,
			  this->useInBandFec,
			  this->useDtx,
			  this->spatialLayers,
			  this->temporalLayers);
		}
	} // namespace RTP
} // namespace RTC
