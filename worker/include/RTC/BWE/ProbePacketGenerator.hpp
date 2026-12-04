#ifndef MS_RTC_BWE_PROBE_PACKET_GENERATOR_HPP
#define MS_RTC_BWE_PROBE_PACKET_GENERATOR_HPP

#include "common.hpp"
#include "RTC/RTP/Packet.hpp"
#include <array>

namespace RTC
{
	namespace BWE
	{
		/**
		 * Makes the RTP packets a probing burst is made of.
		 *
		 * A burst asks for a number of bytes to be put on the wire over a few
		 * milliseconds, and those bytes have to travel as RTP so that the receiver
		 * reports when each of them arrived. This turns the bytes into packets and
		 * hands them over one by one.
		 *
		 * What it produces is a stream of its own that carries nothing: a fixed SSRC
		 * the receiver has negotiated, a payload of zeroes that nothing decodes, and
		 * the header extensions that make the packets reportable. The only thing ever
		 * read back from them is when each one arrived.
		 */
		class ProbePacketGenerator
		{
		public:
			class Listener
			{
			public:
				virtual ~Listener() = default;

			public:
				/**
				 * A packet of the burst is ready.
				 *
				 * @remarks
				 * - The packet must be sent before returning, since the next one is
				 *   built over the very same instance.
				 * - It carries room for the abs-send-time and for the transport wide
				 *   sequence number but no value for either, so both have to be written
				 *   here.
				 * - Whoever measures the burst has to be told how much of it went out,
				 *   so the length of the packet is reported from here as well.
				 * - This must not destroy the `ProbePacketGenerator`, not even
				 *   indirectly. It goes on reading its own members after this returns.
				 */
				virtual void OnProbePacketGeneratorSendRtpPacket(
				  ProbePacketGenerator* probePacketGenerator, RTC::RTP::Packet* packet) = 0;
			};

#ifdef MS_TEST
		public:
#else
		private:
#endif
			/**
			 * Largest a packet of a burst may be (bytes), which leaves room below the
			 * MTU for the overhead that encrypting it adds on the way out.
			 */
			static constexpr size_t MaxPacketLength{ 1400 };

			/**
			 * Most bytes a single burst may be asked for (bytes), so 2.5 MB, which is
			 * 1 Gbps held for 20 ms.
			 *
			 * @remarks
			 * - A burst larger than this is taken as one that cannot be real, and
			 *   asking for it would have this handing packets over for a very long
			 *   while, all within a single iteration of the event loop.
			 * - Those two are the highest bitrate the bandwidth estimation deals in
			 *   and the longest time whoever asks for a burst leaves between two of
			 *   its shots, neither of which this can enforce.
			 */
			static constexpr size_t MaxGeneratePacketsSize{ 2500000 };

		public:
			explicit ProbePacketGenerator(Listener* listener);

			~ProbePacketGenerator() = default;

			/**
			 * NOTE: The packet is written over a buffer of this very instance, so one
			 * that was copied or moved would keep writing over the buffer of the one
			 * it came from.
			 */
			ProbePacketGenerator(const ProbePacketGenerator&) = delete;

			ProbePacketGenerator& operator=(const ProbePacketGenerator&) = delete;

			/**
			 * Smallest packet this can make (bytes), which is its header and its
			 * extensions and no payload at all.
			 */
			size_t GetMinPacketLength() const
			{
				return this->minPacketLength;
			}

			/**
			 * Hand over the packets that carry the given count of bytes.
			 *
			 * @param size - Bytes to carry.
			 * @param nowUs - Current time, which the RTP timestamp of the packets
			 *   follows.
			 *
			 * @remarks
			 * - What goes out is at least what was asked for, since a burst falling
			 *   short of the bytes it was meant to carry measures something else, and
			 *   the last packet can't be smaller than a header.
			 */
			void GeneratePackets(size_t size, int64_t nowUs);

		private:
			Listener* const listener;
			/**
			 * Bytes the packet is written over. It belongs to this instance rather
			 * than being shared, since the packet's header lives in it and the
			 * sequence number of the next packet is read back from there. The empty
			 * braces zero it, so the payload never carries whatever was in that
			 * memory before.
			 */
			alignas(4) std::array<uint8_t, MaxPacketLength> packetBuffer{};
			/**
			 * Length of the packet with no payload at all, so its header and its
			 * extensions.
			 */
			size_t minPacketLength;
			const std::unique_ptr<RTC::RTP::Packet> packet;
			/**
			 * RTP timestamp that time zero maps to.
			 */
			const uint32_t baseTimestamp;
			/**
			 * Clock ticks since time zero of the RTP timestamp of the last packet
			 * handed over.
			 */
			std::optional<int64_t> lastTimestampTicks;
		};
	} // namespace BWE
} // namespace RTC

#endif
