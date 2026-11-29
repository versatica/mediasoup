#define MS_CLASS "RTC::RTCP::Packet"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/RTCP/packet/Packet.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include <cstring> // std::memmove()
#include <limits>  // std::numeric_limits

namespace RTC
{
	namespace RTCP
	{
		/* Static. */

		// NOLINTNEXTLINE(bugprone-throwing-static-initialization)
		static const std::string UnknownPacketType{ "UNKNOWN" };

		/* Class variables. */

		// clang-format off
		// NOLINTNEXTLINE(bugprone-throwing-static-initialization)
		const ankerl::unordered_dense::map<Packet::PacketType, std::string> Packet::PacketType2String =
		{
			{ Packet::PacketType::SR,    "SR"    },
			{ Packet::PacketType::RR,    "RR"    },
			{ Packet::PacketType::SDES,  "SDES"  },
			{ Packet::PacketType::BYE,   "BYE"   },
			{ Packet::PacketType::RTPFB, "RTPFB" },
			{ Packet::PacketType::PSFB,  "PSFB"  },
			{ Packet::PacketType::XR,    "XR"    }
		};
		// clang-format on

		/* Class methods. */

		bool Packet::IsRtcp(const uint8_t* buffer, size_t bufferLength)
		{
			MS_TRACE();

			return (
			  bufferLength >= Packet::CommonHeaderLength &&
			  // @see RFC 7983.
			  (buffer[0] > 127 && buffer[0] < 192) &&
			  // RTP Version must be 2.
			  (buffer[0] >> 6) == 2 &&
			  // RTCP packet types defined by IANA:
			  // http://www.iana.org/assignments/rtp-parameters/rtp-parameters.xhtml#rtp-parameters-4
			  // RFC 5761 (RTCP-mux) states this range for secure RTCP/RTP detection.
			  (buffer[1] >= 192 && buffer[1] <= 223));
		}

		const std::string& Packet::PacketTypeToString(PacketType packetType)
		{
			MS_TRACE();

			const auto it = Packet::PacketType2String.find(packetType);

			if (it == Packet::PacketType2String.end())
			{
				return UnknownPacketType;
			}

			const std::string& packetTypeString = it->second;

			return packetTypeString;
		}

		bool Packet::IsPacket(
		  const uint8_t* buffer,
		  size_t bufferLength,
		  PacketType& packetType,
		  size_t& packetLength,
		  uint8_t& padding)
		{
			MS_TRACE();

			if (!Packet::IsRtcp(buffer, bufferLength))
			{
				return false;
			}

			packetType   = static_cast<Packet::PacketType>(buffer[1]);
			packetLength = (static_cast<size_t>(Utils::Byte::Get2Bytes(buffer, 2)) + 1) * 4;

			if (bufferLength < packetLength)
			{
				MS_WARN_TAG(
				  rtcp,
				  "no space for announced packet length [packetType:%" PRIu8
				  " (%s), packetLength:%zu, bufferLength:%zu]",
				  static_cast<uint8_t>(packetType),
				  Packet::PacketTypeToString(packetType).c_str(),
				  packetLength,
				  bufferLength);

				return false;
			}

			// Padding bit not set.
			if ((buffer[0] & 0x20) == 0)
			{
				padding = 0;

				return true;
			}

			// The last byte of the packet indicates how many padding bytes must be
			// ignored, including itself.
			padding = Utils::Byte::Get1Byte(buffer, packetLength - 1);

			if (padding == 0)
			{
				MS_WARN_TAG(
				  rtcp,
				  "Padding bit set but padding length is 0 [packetType:%" PRIu8 " (%s)]",
				  static_cast<uint8_t>(packetType),
				  Packet::PacketTypeToString(packetType).c_str());

				return false;
			}
			else if (padding > packetLength - Packet::CommonHeaderLength)
			{
				MS_WARN_TAG(
				  rtcp,
				  "padding length greater than available length [packetType:%" PRIu8
				  " (%s), padding:%" PRIu8 ", packetLength:%zu]",
				  static_cast<uint8_t>(packetType),
				  Packet::PacketTypeToString(packetType).c_str(),
				  padding,
				  packetLength);

				return false;
			}

			return true;
		}

		/* Instance methods. */

		Packet::Packet(uint8_t* buffer, size_t bufferLength) : Serializable(buffer, bufferLength)
		{
			MS_TRACE();
		}

		Packet::~Packet()
		{
			MS_TRACE();
		}

		void Packet::DumpCommon(int indentation) const
		{
			MS_TRACE();

			MS_DUMP_CLEAN(
			  indentation,
			  "  type: %" PRIu8 " (%s) (unknown: %s)",
			  static_cast<uint8_t>(GetType()),
			  Packet::PacketTypeToString(GetType()).c_str(),
			  HasUnknownType() ? "yes" : "no");
			MS_DUMP_CLEAN(indentation, "  length: %zu (buffer length: %zu)", GetLength(), GetBufferLength());
			MS_DUMP_CLEAN(indentation, "  count field: %" PRIu8, GetCount());
			MS_DUMP_CLEAN(indentation, "  padding length: %" PRIu8, GetPaddingLength());
		}

		void Packet::SoftSerialize(const uint8_t* buffer)
		{
			MS_TRACE();

			SetBuffer(const_cast<uint8_t*>(buffer));
		}

		void Packet::SoftCloneInto(Packet* packet) const
		{
			MS_TRACE();

			// Need to manually set Serializable length.
			packet->SetLength(GetLength());
		}

		void Packet::InitializeHeader(PacketType packetType, uint8_t count, size_t length)
		{
			MS_TRACE();

			auto* const commonHeader = GetCommonHeaderPointer();

			commonHeader->version    = 2;
			commonHeader->padding    = 0;
			commonHeader->count      = count;
			commonHeader->packetType = packetType;

			SetLengthField(length);
		}

		void Packet::SetCount(uint8_t count)
		{
			MS_TRACE();

			GetCommonHeaderPointer()->count = count;
		}

		void Packet::SetLengthField(size_t length)
		{
			MS_TRACE();

			if (length < Packet::CommonHeaderLength)
			{
				MS_THROW_TYPE_ERROR(
				  "length (%zu bytes) cannot be lower than %zu", length, Packet::CommonHeaderLength);
			}

			// The Length field is the length of the RTCP packet in 32-bit words minus
			// one, so the length must be multiple of 4 bytes.
			if (!Utils::Byte::IsPaddedTo4Bytes(length))
			{
				MS_THROW_TYPE_ERROR("length (%zu bytes) must be multiple of 4", length);
			}

			// The maximum representable packet length is (65535 + 1) * 4 bytes.
			if (length > (std::numeric_limits<uint16_t>::max() + 1) * 4)
			{
				MS_THROW_TYPE_ERROR("length (%zu bytes) cannot be greater than 262144", length);
			}

			Utils::Byte::Set2Bytes(const_cast<uint8_t*>(GetBuffer()), 2, (length / 4) - 1);
		}

		void Packet::SetVariableLengthValue(const uint8_t* value, size_t valueLength)
		{
			MS_TRACE();

			if (value == nullptr && valueLength > 0)
			{
				MS_THROW_TYPE_ERROR("value cannot be nullptr if valueLength is > 0");
			}

			// NOTE: This can throw.
			SetVariableLengthValueLength(valueLength);

			if (value)
			{
				std::memmove(GetVariableLengthValuePointer(), value, valueLength);
			}
		}

		void Packet::SetVariableLengthValueLength(size_t valueLength)
		{
			MS_TRACE();

			const size_t previousLength      = GetLength();
			const size_t previousLengthField = GetLengthFieldComputed();
			const size_t notPaddedLength     = Packet::CommonHeaderLength + valueLength;
			const size_t newLength           = Utils::Byte::PadTo4Bytes(notPaddedLength);
			const auto paddingLength         = static_cast<uint8_t>(newLength - notPaddedLength);

			try
			{
				// Let's call SetLength() on parent with the new computed length.
				// NOTE: If there is no space in the buffer for it, it will throw.
				SetLength(newLength);

				// Update length field.
				// NOTE: This will throw if computed value is too big.
				SetLengthField(newLength);
			}
			catch (const MediaSoupError&)
			{
				// Rollback.
				SetLength(previousLength);
				SetLengthField(previousLengthField);

				throw;
			}

			if (paddingLength > 0)
			{
				GetCommonHeaderPointer()->padding = 1;

				// Padding bytes are zero except the last one, which holds the padding
				// length.
				FillPadding(paddingLength);
				Utils::Byte::Set1Byte(const_cast<uint8_t*>(GetBuffer()), GetLength() - 1, paddingLength);
			}
			else
			{
				GetCommonHeaderPointer()->padding = 0;
			}
		}
	} // namespace RTCP
} // namespace RTC
