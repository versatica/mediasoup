#ifndef MS_RTC_RTP_RTX_STREAM_RECV_HPP
#define MS_RTC_RTP_RTX_STREAM_RECV_HPP

#include "common.hpp"
#include "RTC/Consts.hpp"
#include "RTC/RTCP/packet/ReceiverReportPacket.hpp"
#include "RTC/RTCP/packet/SenderReportPacket.hpp"
#include "RTC/RTP/Packet.hpp"
#include "RTC/RTP/rtpDictionaries.hpp"
#include "SharedInterface.hpp"
#include "Utils.hpp"
#include <FBS/RTC/RTP/RtxStreamRecv.h>
#include <string>

namespace RTC
{
	namespace RTP
	{
		class RtxStreamRecv
		{
		public:
			struct Params
			{
				flatbuffers::Offset<FBS::RTC::RTP::RtxStreamRecvParams> FillBuffer(
				  flatbuffers::FlatBufferBuilder& builder) const;

				uint32_t ssrc{ 0 };
				uint8_t payloadType{ 0 };
				RTC::RTP::RtpCodecMimeType mimeType;
				uint32_t clockRate{ 0 };
				std::string rrid;
				std::string cname;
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

		public:
			RtxStreamRecv(SharedInterface* shared, const RTP::RtxStreamRecv::Params& params);

			virtual ~RtxStreamRecv();

		public:
			flatbuffers::Offset<FBS::RTC::RTP::RtxStreamRecvDump> FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) const;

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

			const std::string& GetRrid() const
			{
				return this->params.rrid;
			}

			const std::string& GetCname() const
			{
				return this->params.cname;
			}

			uint8_t GetFractionLost() const
			{
				return this->fractionLost;
			}

			float GetLossPercentage() const
			{
				return static_cast<float>(this->fractionLost) * 100 / 256;
			}

			uint64_t GetPacketsCount() const
			{
				return this->packetsCount;
			}

			uint64_t GetPayloadBytes() const
			{
				return this->payloadBytes;
			}

			uint64_t GetHeaderBytes() const
			{
				return this->headerBytes;
			}

			uint64_t GetPacketsDiscarded() const
			{
				return this->packetsDiscarded;
			}

			bool ReceivePacket(const RTP::Packet* packet, int64_t receivedAtUs);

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

			void ReceiveRtcpSenderReportPacket(
			  const RTC::RTCP::SenderReportPacket* senderReportPacket, int64_t receivedAtUs);

			/**
			 * The sender of this stream announced with a RTCP BYE that it left, so
			 * nothing known about it is valid anymore and Receiver Reports stop
			 * carrying a report block about it.
			 *
			 * @remarks
			 * - No RTP packet of this stream is expected afterwards. If one arrives
			 *   anyway, Receiver Reports carry a report block about it again.
			 */
			void ReceiveRtcpBye();

		protected:
			bool UpdateSeq(const RTP::Packet* packet);

			uint32_t GetExpectedPackets() const
			{
				return this->expectedPacketsBeforeSeqReset + (this->cycles + this->maxSeq) - this->baseSeq +
				       1;
			}

		private:
			void InitSeq(uint16_t seq);

		protected:
			SharedInterface* const shared;
			const Params params;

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

			// Others.

			/**
			 * Highest timestamp seen.
			 */
			uint32_t maxPacketTs{ 0 };
			int32_t packetsLost{ 0 };
			uint8_t fractionLost{ 0 };

			// Counters never reset nor bounded, so as wide as their stats fields.

			uint64_t packetsCount{ 0 };
			/**
			 * Payload bytes of the same packets as `packetsCount`, leaving out RTP
			 * headers and padding, and including the original sequence number that
			 * RTX prepends to the payload.
			 */
			uint64_t payloadBytes{ 0 };
			/**
			 * RTP header and padding bytes of the same packets as `packetsCount`.
			 */
			uint64_t headerBytes{ 0 };
			uint64_t packetsDiscarded{ 0 };

		private:
			/**
			 * Whether at least a RTP packet has been received.
			 */
			bool started{ false };

			// Fields for generating Receiver Reports.

			/**
			 * Packets expected at last interval. As wide as `GetExpectedPackets()`,
			 * so that it follows the wrap of the sequence number.
			 */
			uint32_t expectedPrior{ 0 };
			/**
			 * Packets received at last interval. As wide as the counter it snapshots,
			 * which does not wrap, so that it stays exact however long the stream
			 * runs.
			 */
			uint64_t receivedPrior{ 0 };
			/**
			 * Timing data of the most recent Sender Report received.
			 */
			std::optional<SenderReportTiming> lastSenderReportTiming;
			int32_t reportedPacketsLost{ 0 };
			/**
			 * Local time at which the last valid RTP packet arrived.
			 */
			std::optional<int64_t> lastPacketAtUs;
		};
	} // namespace RTP
} // namespace RTC

#endif
