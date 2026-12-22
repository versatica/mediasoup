#ifndef MS_RTC_RTP_RTP_RATE_CALCULATOR_HPP
#define MS_RTC_RTP_RTP_RATE_CALCULATOR_HPP

#include "common.hpp"
#include "RTC/RateCalculator.hpp"
#include "SharedInterface.hpp"

namespace RTC
{
	namespace RTP
	{
		/**
		 * Packets, bytes and bitrate of RTP packets.
		 */
		class RtpRateCalculator
		{
		public:
			RtpRateCalculator(
			  SharedInterface* shared, bool ignorePaddingOnlyPackets, int64_t windowSizeMs = 2500)
			  : shared(shared), ignorePaddingOnlyPackets(ignorePaddingOnlyPackets), rate(windowSizeMs)
			{
			}

		public:
			/**
			 * @param packetLength - Length of the RTP packet, plus whatever the caller
			 *   wants counted with it, such as the SRTP authentication tag.
			 * @param payloadLength - Length of the payload of the RTP packet.
			 */
			void Update(size_t packetLength, size_t payloadLength);

			/**
			 * Bitrate (bps) of the RTP traffic within the window ending at `nowMs`,
			 * measured over the period that traffic actually spans.
			 *
			 * @returns No value while there is nothing to measure, which is any of: no
			 *   packet within the window, a period of a single millisecond, and a
			 *   single packet while the window has not filled.
			 */
			std::optional<int64_t> GetBitrate(int64_t nowMs)
			{
				return this->rate.GetRate(nowMs);
			}

			uint64_t GetPacketCount() const
			{
				return this->packets;
			}

			uint64_t GetBytes() const
			{
				return this->rate.GetBytes();
			}

		private:
			SharedInterface* const shared;
			/**
			 * Whether the size of padding only RTP packets should not be taken into
			 * account.
			 */
			const bool ignorePaddingOnlyPackets;
			RTC::RateCalculator rate;
			/**
			 * Total packets accounted for, which nothing bounds either.
			 */
			uint64_t packets{ 0 };
		};
	} // namespace RTP
} // namespace RTC

#endif
