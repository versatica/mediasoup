#define MS_CLASS "RTC::BWE::ProbePacketGenerator"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/BWE/ProbePacketGenerator.hpp"
#include "Logger.hpp"
#include "RTC/Consts.hpp"
#include "RTC/RTP/RtpTypes.hpp"
#include "Utils.hpp"
#include <cstring> // std::memcpy()
#include <vector>

namespace RTC
{
	namespace BWE
	{
		/* Static. */

		static constexpr size_t ExtensionsBufferLength{ 200 };
		alignas(4) static thread_local uint8_t ExtensionsBuffer[ExtensionsBufferLength];

		/* Instance methods. */

		ProbePacketGenerator::ProbePacketGenerator(Listener* listener)
		  : listener(listener),
		    packet(RTC::RTP::Packet::Factory(this->packetBuffer.data(), this->packetBuffer.size())),
		    baseTimestamp(Utils::Crypto::GetRandomUInt<uint32_t>(0, 4294967295))
		{
			MS_TRACE();

			this->packet->SetPayloadType(RTC::Consts::BweProbeRtpPayloadType);
			this->packet->SetSsrc(RTC::Consts::BweProbeRtpSsrc);
			this->packet->SetSequenceNumber(Utils::Crypto::GetRandomUInt<uint16_t>(0, 65535));

			// The extensions that make the packets reportable, so that the receiver
			// tells when each of them arrived.
			std::vector<RTC::RTP::Packet::Extension> extensions;
			uint8_t extenLen;
			uint8_t* bufferPtr{ ExtensionsBuffer };

			// urn:ietf:params:rtp-hdrext:sdes:mid.
			{
				extenLen = RTC::Consts::BweProbeRtpMid.size();

				extensions.emplace_back(
				  /*type*/ RTC::RTP::Types::RtpHeaderExtensionUriType::MID,
				  /*id*/ static_cast<uint8_t>(RTC::RTP::Types::RtpHeaderExtensionUriType::MID),
				  /*len*/ extenLen,
				  /*value*/ bufferPtr);

				std::memcpy(bufferPtr, RTC::Consts::BweProbeRtpMid.data(), extenLen);

				bufferPtr += extenLen;
			}

			// http://www.webrtc.org/experiments/rtp-hdrext/abs-send-time.
			//
			// NOTE: Just the id and the room for its value, which whoever sends the
			// packet fills in.
			{
				extenLen = 3;

				extensions.emplace_back(
				  /*type*/ RTC::RTP::Types::RtpHeaderExtensionUriType::ABS_SEND_TIME,
				  /*id*/ static_cast<uint8_t>(RTC::RTP::Types::RtpHeaderExtensionUriType::ABS_SEND_TIME),
				  /*len*/ extenLen,
				  /*value*/ bufferPtr);

				bufferPtr += extenLen;
			}

			// http://www.ietf.org/id/draft-holmer-rmcat-transport-wide-cc-extensions-01.
			//
			// NOTE: The same, and it's the one the arrival times come back in.
			{
				extenLen = 2;

				extensions.emplace_back(
				  /*type*/ RTC::RTP::Types::RtpHeaderExtensionUriType::TRANSPORT_WIDE_CC_01,
				  /*id*/ static_cast<uint8_t>(RTC::RTP::Types::RtpHeaderExtensionUriType::TRANSPORT_WIDE_CC_01),
				  /*len*/ extenLen,
				  /*value*/ bufferPtr);
			}

			const bool extensionsSet =
			  this->packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::OneByte, extensions);

			MS_ASSERT(extensionsSet, "no room in the packet buffer for the header extensions");

			this->minPacketLength = this->packet->GetLength();
		}

		void ProbePacketGenerator::GeneratePackets(size_t size, int64_t nowUs)
		{
			MS_TRACE();

			if (size > ProbePacketGenerator::MaxGeneratePacketsSize)
			{
				MS_WARN_TAG(
				  bwe,
				  "burst of more bytes than any real one could be, sending fewer [asked:%zu, sending:%zu]",
				  size,
				  ProbePacketGenerator::MaxGeneratePacketsSize);

				size = ProbePacketGenerator::MaxGeneratePacketsSize;
			}

			// The RTP timestamp follows the clock, so that the Sender Reports of the
			// stream, which extrapolate it from the last packet sent, never go
			// backwards.
			const int64_t nowTicks = (nowUs * (RTC::Consts::BweProbeRtpClockRate / 1000)) / 1000;

			size_t remaining{ size };

			while (remaining > 0)
			{
				// Packets handed over at the same instant still get RTP timestamps one
				// after another, so that they don't all claim to belong to the same
				// instant.
				const int64_t timestampTicks = this->lastTimestampTicks.has_value()
				                                 ? std::max(nowTicks, this->lastTimestampTicks.value() + 1)
				                                 : nowTicks;

				// A packet cannot be shorter than its own header, so the last one of a
				// burst overshoots rather than falling short.
				size_t length = std::clamp(
				  Utils::Byte::PadTo4Bytes(remaining),
				  this->minPacketLength,
				  ProbePacketGenerator::MaxPacketLength);

				this->lastTimestampTicks = timestampTicks;

				this->packet->SetSequenceNumber(this->packet->GetSequenceNumber() + 1);
				this->packet->SetTimestamp(static_cast<uint32_t>(this->baseTimestamp + timestampTicks));
				this->packet->SetPayloadLength(length - this->minPacketLength);

				// NOTE: The length is read back rather than assumed, since padding the
				// payload to 4 bytes may have made the packet longer than asked for.
				length = this->packet->GetLength();

				remaining -= std::min(remaining, length);

				this->listener->OnProbePacketGeneratorSendRtpPacket(this, this->packet.get());
			}
		}
	} // namespace BWE
} // namespace RTC
