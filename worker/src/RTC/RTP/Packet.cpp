#define MS_CLASS "RTC::RTP::Packet"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/RTP/Packet.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "RTC/Consts.hpp"
#include <cstring> // std::memmove(), std::memset()
#include <limits>  // std::numeric_limits

namespace RTC
{
	namespace RTP
	{
		/* Class variables. */

		// NOLINTNEXTLINE(bugprone-throwing-static-initialization)
		thread_local uint32_t Packet::nextMediasoupPacketId{ Utils::Crypto::GetRandomUInt<uint32_t>(
			0, std::numeric_limits<uint32_t>::max() / 2) };

		/* Class methods. */

		bool Packet::IsRtp(const uint8_t* buffer, size_t bufferLength)
		{
			MS_TRACE();

			return (
			  bufferLength >= Packet::FixedHeaderMinLength &&
			  // @see RFC 7983.
			  (buffer[0] > 127 && buffer[0] < 192) &&
			  // RTP Version must be 2.
			  (uint32_t{ buffer[0] } >> 6) == 2);
		}

		Packet* Packet::Parse(const uint8_t* buffer, size_t packetLength, size_t bufferLength)
		{
			MS_TRACE();

			if (packetLength > bufferLength)
			{
				MS_THROW_TYPE_ERROR(
				  "packetLength (%zu bytes) cannot be bigger than bufferLength (%zu bytes)",
				  packetLength,
				  bufferLength);
			}

			if (!Packet::IsRtp(buffer, packetLength))
			{
				MS_WARN_TAG(rtp, "not a RTP packet");

				return nullptr;
			}

			auto* const packet = new Packet(const_cast<uint8_t*>(buffer), bufferLength);

			packet->SetLength(packetLength);

			if (!packet->Validate(/*storeExtensions*/ true))
			{
				delete packet;

				return nullptr;
			}

			return packet;
		}

		Packet* Packet::Parse(const uint8_t* buffer, size_t bufferLength)
		{
			MS_TRACE();

			if (!Packet::IsRtp(buffer, bufferLength))
			{
				MS_WARN_TAG(rtp, "not a RTP packet");

				return nullptr;
			}

			auto* const packet = new Packet(const_cast<uint8_t*>(buffer), bufferLength);

			packet->SetLength(bufferLength);

			if (!packet->Validate(/*storeExtensions*/ true))
			{
				delete packet;

				return nullptr;
			}

			return packet;
		}

		Packet* Packet::Factory(uint8_t* buffer, size_t bufferLength)
		{
			MS_TRACE();

			if (bufferLength < Packet::FixedHeaderMinLength)
			{
				MS_THROW_TYPE_ERROR("no space for fixed header");
			}

			auto* const packet      = new Packet(buffer, bufferLength);
			auto* const fixedHeader = packet->GetFixedHeaderPointer();

			fixedHeader->version        = 2;
			fixedHeader->padding        = 0;
			fixedHeader->extension      = 0;
			fixedHeader->csrcCount      = 0;
			fixedHeader->marker         = 0;
			fixedHeader->payloadType    = 0;
			fixedHeader->sequenceNumber = 0;
			fixedHeader->timestamp      = 0;
			fixedHeader->ssrc           = 0;

			// No need to invoke `SetLength()` since constructor invoked it with
			// minimum packet length.

			return packet;
		}

		uint32_t Packet::GetNextMediasoupPacketId()
		{
			MS_TRACE();

			return Packet::nextMediasoupPacketId++;
		}

		/* Instance methods. */

		Packet::Packet(uint8_t* buffer, size_t bufferLength) : Serializable(buffer, bufferLength)
		{
			MS_TRACE();

			SetLength(Packet::FixedHeaderMinLength);
		}

		Packet::~Packet()
		{
			MS_TRACE();
		}

		void Packet::Dump(int indentation) const
		{
			MS_TRACE();

			MS_DUMP_CLEAN(indentation, "<RTP::Packet>");

			MS_DUMP_CLEAN(indentation, "  length: %zu (buffer length: %zu)", GetLength(), GetBufferLength());
			MS_DUMP_CLEAN(indentation, "  sequence number: %" PRIu16, GetSequenceNumber());
			MS_DUMP_CLEAN(indentation, "  timestamp: %" PRIu32, GetTimestamp());
			MS_DUMP_CLEAN(indentation, "  marker: %s", HasMarker() ? "true" : "false");
			MS_DUMP_CLEAN(indentation, "  payload type: %" PRIu8, GetPayloadType());
			MS_DUMP_CLEAN(indentation, "  ssrc: %" PRIu32, GetSsrc());
			MS_DUMP_CLEAN(indentation, "  csrcs: %s", HasCsrcs() ? "true" : "false");

			if (HasHeaderExtension())
			{
				MS_DUMP_CLEAN(
				  indentation,
				  "  header extension: id:%" PRIu16 ", value length:%zu",
				  GetHeaderExtensionId(),
				  GetHeaderExtensionValueLength());
			}

			if (HasExtensions())
			{
				std::vector<std::string> extIds;
				std::string extIdsStr;

				if (HasOneByteExtensions())
				{
					for (const auto offset : this->oneByteExtensions)
					{
						if (offset == -1)
						{
							continue;
						}

						const auto* const extension =
						  reinterpret_cast<OneByteExtension*>(GetHeaderExtensionValue() + offset);

						extIds.push_back(
						  "{id:" + std::to_string(extension->id) +
						  ", len:" + std::to_string(extension->len + 1) + "}");
					}
				}
				else
				{
					extIds.reserve(this->twoByteExtensions.size());

					for (const auto& kv : this->twoByteExtensions)
					{
						const auto offset = kv.second;

						if (offset == -1)
						{
							continue;
						}

						const auto* const extension =
						  reinterpret_cast<TwoByteExtension*>(GetHeaderExtensionValue() + offset);

						extIds.push_back(
						  "{id:" + std::to_string(extension->id) + ", len:" + std::to_string(extension->len) +
						  "}");
					}
				}

				if (!extIds.empty())
				{
					for (const auto& extId : extIds)
					{
						if (!extIdsStr.empty())
						{
							extIdsStr += ", ";
						}

						extIdsStr += extId;
					}

					MS_DUMP_CLEAN(
					  indentation,
					  "  RFC5285 extensions (%s): %s",
					  HasOneByteExtensions() ? "One-Byte" : "Two-Byte",
					  extIdsStr.c_str());
				}

				MS_DUMP_CLEAN(indentation + 1, "<Extensions>");

				{
					std::string mid;

					if (ReadMid(mid))
					{
						MS_DUMP_CLEAN(
						  indentation + 1,
						  "  mid: id:%" PRIu8 ", value:'%s'",
						  this->extensionMapping.mid,
						  mid.c_str());
					}
				}

				{
					std::string rid;

					if (ReadRid(rid))
					{
						MS_DUMP_CLEAN(
						  indentation + 1,
						  "  rid: id:%" PRIu8 ", value:'%s'",
						  this->extensionMapping.rid,
						  rid.c_str());
					}
				}

				{
					std::string rrid;

					if (ReadRrid(rrid))
					{
						MS_DUMP_CLEAN(
						  indentation + 1,
						  "  rrid: id:%" PRIu8 ", value:'%s'",
						  this->extensionMapping.rrid,
						  rrid.c_str());
					}
				}

				{
					uint32_t absSendtime;

					if (ReadAbsSendTime(absSendtime))
					{
						MS_DUMP_CLEAN(
						  indentation + 1,
						  "  absSendTime: id:%" PRIu8 ", value:%" PRIu32,
						  this->extensionMapping.absSendTime,
						  absSendtime);
					}
				}

				{
					uint16_t wideSeqNumber{ 0 };

					if (ReadTransportWideCc01(wideSeqNumber))
					{
						MS_DUMP_CLEAN(
						  indentation + 1,
						  "  transportWideCc01: id:%" PRIu8 ", value:%" PRIu16,
						  this->extensionMapping.transportWideCc01,
						  wideSeqNumber);
					}
				}

				{
					uint8_t volume{ 0 };
					bool voice{ false };

					if (ReadSsrcAudioLevel(volume, voice))
					{
						MS_DUMP_CLEAN(
						  indentation + 1,
						  "  ssrcAudioLevel: id:%" PRIu8 ", volume:%" PRIu8 ", voice:%s",
						  this->extensionMapping.ssrcAudioLevel,
						  volume,
						  voice ? "true" : "false");
					}
				}

				{
					uint8_t extenLen;

					const uint8_t* const extenValue =
					  GetExtensionValue(this->extensionMapping.dependencyDescriptor, extenLen);

					if (extenValue)
					{
						MS_DUMP_CLEAN(
						  indentation + 1,
						  "  dependencyDescriptor: id:%" PRIu8 ", length:%" PRIu8,
						  this->extensionMapping.dependencyDescriptor,
						  extenLen);
					}
				}

				{
					bool camera{ false };
					bool flip{ false };
					uint16_t rotation{ 0 };

					if (ReadVideoOrientation(camera, flip, rotation))
					{
						MS_DUMP_CLEAN(
						  indentation + 1,
						  "  videoOrientation: id:%" PRIu8 ", camera:%s, flip:%s, rotation:%" PRIu16,
						  this->extensionMapping.videoOrientation,
						  camera ? "true" : "false",
						  flip ? "true" : "false",
						  rotation);
					}
				}

				{
					uint64_t absCaptureTimestamp{ 0 };
					int64_t estimatedCaptureClockOffset{ 0 };

					if (ReadAbsCaptureTime(absCaptureTimestamp, estimatedCaptureClockOffset))
					{
						MS_DUMP_CLEAN(
						  indentation + 1,
						  "  absCaptureTime: id:%" PRIu8 ", timestamp:%" PRIu64 ", clock offset:%" PRId64,
						  this->extensionMapping.absCaptureTime,
						  absCaptureTimestamp,
						  estimatedCaptureClockOffset);
					}
				}

				{
					uint16_t minDelay{ 0 };
					uint16_t maxDelay{ 0 };

					if (ReadPlayoutDelay(minDelay, maxDelay))
					{
						MS_DUMP_CLEAN(
						  indentation + 1,
						  "  playoutDelay: id:%" PRIu8 ", min delay:%" PRIu16 ", max delay:%" PRIu16,
						  this->extensionMapping.playoutDelay,
						  minDelay,
						  maxDelay);
					}
				}

				{
					uint32_t mediasoupPacketId{ 0 };

					if (ReadMediasoupPacketId(mediasoupPacketId))
					{
						MS_DUMP_CLEAN(
						  indentation + 1,
						  "  mediasoupPacketId: id:%" PRIu8 ", value:%" PRIu32,
						  this->extensionMapping.mediasoupPacketId,
						  mediasoupPacketId);
					}
				}

				MS_DUMP_CLEAN(indentation + 1, "</Extensions>");
			}

			MS_DUMP_CLEAN(indentation, "  payload length: %zu", GetPayloadLength());
			MS_DUMP_CLEAN(indentation, "  padding length: %" PRIu8, GetPaddingLength());
			MS_DUMP_CLEAN(indentation, "  padded to 4 bytes: %s", IsPaddedTo4Bytes() ? "yes" : "no");

			if (GetCaptureAtUs())
			{
				MS_DUMP_CLEAN(indentation, "  capture time (us): %" PRIi64, GetCaptureAtUs().value());
			}

			if (IsRtx())
			{
				MS_DUMP_CLEAN(indentation, "  RTX media ssrc: %" PRIu32, GetMediaSsrc());
			}

			if (this->payloadDescriptorHandler)
			{
				MS_DUMP_CLEAN(indentation + 1, "<PayloadDescriptorHandler>");

				MS_DUMP_CLEAN(indentation + 1, "  key frame: %s", IsKeyFrame() ? "true" : "false");
				MS_DUMP_CLEAN(indentation + 1, "  spatial layer: %" PRIu8, GetSpatialLayer());
				MS_DUMP_CLEAN(indentation + 1, "  temporal layer: %" PRIu8, GetTemporalLayer());
#ifdef MS_DUMP_RTP_PAYLOAD_DESCRIPTOR
				this->payloadDescriptorHandler->Dump(indentation + 2);
#endif
				MS_DUMP_CLEAN(indentation + 1, "</PayloadDescriptorHandler>");
			}

			MS_DUMP_CLEAN(indentation, "</RTP::Packet>");
		}

		Packet* Packet::Clone(uint8_t* buffer, size_t bufferLength) const
		{
			MS_TRACE();

			auto* const clonedPacket = new Packet(buffer, bufferLength);

			Serializable::CloneInto(clonedPacket);

			// Clone extension containers.
			clonedPacket->oneByteExtensions = this->oneByteExtensions;
			clonedPacket->twoByteExtensions = this->twoByteExtensions;

			// Clone extension ids.
			clonedPacket->extensionMapping = this->extensionMapping;

			// Clone capture time.
			clonedPacket->captureAtUs = this->captureAtUs;

			// Clone media SSRC.
			clonedPacket->mediaSsrc = this->mediaSsrc;

#ifdef MS_RTC_LOGGER_RTP
			// Clone logger.
			clonedPacket->logger = this->logger;
#endif

			// Share the payload descriptor handlers.
			//
			// NOTE: A handler holds no reference to the packet it was created for,
			// so it can be shared. `ProcessPayload()`, `EncodePayload()` and
			// `RestorePayload()` tell it which packet to act on.
			clonedPacket->payloadDescriptorHandler = this->payloadDescriptorHandler;
			clonedPacket->dependencyDescriptorPayloadDescriptorHandler =
			  this->dependencyDescriptorPayloadDescriptorHandler;

			return clonedPacket;
		}

		flatbuffers::Offset<FBS::RTC::RTP::PacketDump> Packet::FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder) const
		{
			MS_TRACE();

			// Add mid.
			std::string mid;

			ReadMid(mid);

			// Add rid.
			std::string rid;

			ReadRid(rid);

			// Add rrid.
			std::string rrid;

			ReadRrid(rrid);

			// Add wideSequenceNumber.
			std::optional<uint16_t> wideSequenceNumber;

			if (uint16_t value; ReadTransportWideCc01(value))
			{
				wideSequenceNumber = value;
			}

			// Add spatialLayer and temporalLayer, only known if the packet has a
			// payload descriptor.
			std::optional<uint8_t> spatialLayer;
			std::optional<uint8_t> temporalLayer;

			if (GetPayloadDescriptorHandler(true))
			{
				spatialLayer  = GetSpatialLayer();
				temporalLayer = GetTemporalLayer();
			}

			return FBS::RTC::RTP::CreatePacketDumpDirect(
			  builder,
			  GetPayloadType(),
			  GetSequenceNumber(),
			  GetTimestamp(),
			  HasMarker(),
			  GetSsrc(),
			  static_cast<uint32_t>(GetLength()),
			  static_cast<uint32_t>(GetPayloadLength()),
			  mid.empty() ? nullptr : mid.c_str(),
			  rid.empty() ? nullptr : rid.c_str(),
			  rrid.empty() ? nullptr : rrid.c_str(),
			  wideSequenceNumber,
			  IsKeyFrame(),
			  spatialLayer,
			  temporalLayer);
		}

		void Packet::SetPayloadType(uint8_t payloadType)
		{
			MS_TRACE();

			GetFixedHeaderPointer()->payloadType = payloadType;
		}

		void Packet::SetMarker(bool marker)
		{
			MS_TRACE();

			GetFixedHeaderPointer()->marker = marker;
		}

		void Packet::SetSequenceNumber(uint16_t seq)
		{
			MS_TRACE();

			GetFixedHeaderPointer()->sequenceNumber = htons(seq);
		}

		void Packet::SetTimestamp(uint32_t timestamp)
		{
			MS_TRACE();

			GetFixedHeaderPointer()->timestamp = htonl(timestamp);
		}

		void Packet::SetSsrc(uint32_t ssrc)
		{
			MS_TRACE();

			GetFixedHeaderPointer()->ssrc = htonl(ssrc);
		}

		void Packet::RemoveHeaderExtension()
		{
			MS_TRACE();

			if (!HasHeaderExtension())
			{
				return;
			}

			// Clear One-Byte and Two-Byte extensions.
			std::ranges::fill(this->oneByteExtensions, -1);
			this->twoByteExtensions.clear();

			const auto headerExtensionLength = GetHeaderExtensionLength();

			auto* const payload      = GetPayloadPointer();
			const auto payloadLength = GetPayloadLength();
			const auto paddingLength = GetPaddingLength();

			// Update packet length.
			// NOTE: This throws if given length is higher than buffer length.
			SetLength(GetLength() - headerExtensionLength);

			// Unset the header extension flag.
			GetFixedHeaderPointer()->extension = 0;

			// Shift the payload.
			std::memmove(payload - headerExtensionLength, payload, payloadLength + paddingLength);
		}

		bool Packet::SetExtensions(ExtensionsForm form, const std::vector<Extension>& extensions)
		{
			MS_TRACE();

			const auto hadHeaderExtension                 = HasHeaderExtension();
			const auto previousHeaderExtensionValueLength = GetHeaderExtensionValueLength();

			// If no explicit ExtensionsForm is given then select the best one based
			// on given extensions.
			if (form == ExtensionsForm::Auto)
			{
				uint8_t highestId{ 0 };
				uint8_t highestLen{ 0 };

				// A One-Byte extension cannot have length 0, while a Two-Byte one can.
				bool hasZeroLength{ false };

				for (const auto& extension : extensions)
				{
					highestId  = std::max(extension.id, highestId);
					highestLen = std::max(extension.len, highestLen);

					if (extension.len == 0)
					{
						hasZeroLength = true;
					}
				}

				form = highestId <= 14 && !hasZeroLength && highestLen > 0 &&
				           highestLen <= Consts::OneByteRtpExtensionMaxLength
				         ? ExtensionsForm::OneByte
				         : ExtensionsForm::TwoByte;

				MS_DEBUG_DEV(
				  "using %" PRIu8 " byte(s) extensions [highestId:%" PRIu8 ", highestLen:%" PRIu8 "]",
				  static_cast<uint8_t>(form),
				  highestId,
				  highestLen);
			}

			// Calculate total length required for all extensions (with padding if needed).
			size_t extensionsLength{ 0 };

			if (form == ExtensionsForm::OneByte)
			{
				for (const auto& extension : extensions)
				{
					if (extension.id == 0)
					{
						MS_THROW_TYPE_ERROR("invalid extension with id 0");
					}
					else if (extension.id > 14)
					{
						MS_THROW_TYPE_ERROR(
						  "invalid extension with id %" PRIu8 " > 14 when using One-Byte extensions",
						  extension.id);
					}
					else if (extension.len == 0)
					{
						MS_THROW_TYPE_ERROR(
						  "invalid extension with id %" PRIu8 " and length 0 when using One-Byte extensions",
						  extension.id);
					}
					else if (extension.len > Consts::OneByteRtpExtensionMaxLength)
					{
						MS_THROW_TYPE_ERROR(
						  "invalid extension with id %" PRIu8 " and length %" PRIu8
						  " when using One-Byte extensions",
						  extension.id,
						  extension.len);
					}

					extensionsLength += (1 + extension.len);
				}
			}
			else if (form == ExtensionsForm::TwoByte)
			{
				for (const auto& extension : extensions)
				{
					if (extension.id == 0)
					{
						MS_THROW_TYPE_ERROR("invalid extension with id 0");
					}

					extensionsLength += (2 + extension.len);
				}
			}

			const auto paddedExtensionsLength    = Utils::Byte::PadTo4Bytes(extensionsLength);
			const size_t extensionsPaddingLength = paddedExtensionsLength - extensionsLength;

			// Calculate the number of bytes to shift (may be negative if the packet
			// already had header extension).
			// NOTE: Must be signed (the shift is negative when the packet shrinks)
			// and wide enough for any header extension size. With int16_t a size
			// delta outside [-32768, 32767] (e.g. a received packet with a header
			// extension larger than 32 KB) wraps around and the packet would wrongly
			// be considered too big for its buffer.
			int64_t shift{ 0 };

			if (hadHeaderExtension)
			{
				shift = static_cast<int64_t>(paddedExtensionsLength) -
				        static_cast<int64_t>(previousHeaderExtensionValueLength);
			}
			else
			{
				shift = 4 + static_cast<int64_t>(paddedExtensionsLength);
			}

			// Check that the packet fits in its buffer before modifying anything.
			if (static_cast<int64_t>(GetLength()) + shift > static_cast<int64_t>(GetBufferLength()))
			{
				return false;
			}

			// Clear One-Byte and Two-Byte extensions.
			std::ranges::fill(this->oneByteExtensions, -1);
			this->twoByteExtensions.clear();

			// Reset extension ids.
			this->extensionMapping = {};

			// If One-Byte is requested and the packet already has One-Byte extensions,
			// keep the header extension id.
			if (form == ExtensionsForm::OneByte && HasOneByteExtensions())
			{
				// Nothing to do.
			}
			// If Two-Byte is requested and the packet already has Two-Byte extensions,
			// keep the header extension id.
			else if (form == ExtensionsForm::TwoByte && HasTwoByteExtensions())
			{
				// Nothing to do.
			}
			// Otherwise, if there is header extension of non matching form, modify its id.
			else if (hadHeaderExtension)
			{
				if (form == ExtensionsForm::OneByte)
				{
					GetHeaderExtensionPointer()->id = htons(0xBEDE);
				}
				else if (form == ExtensionsForm::TwoByte)
				{
					GetHeaderExtensionPointer()->id = htons(0b0001000000000000);
				}
			}

			auto* const payload      = GetPayloadPointer();
			const auto payloadLength = GetPayloadLength();
			const auto paddingLength = GetPaddingLength();

			if (hadHeaderExtension && shift != 0)
			{
				// Update packet length.
				SetLength(GetLength() + shift);

				// Update the header extension length.
				GetHeaderExtensionPointer()->len = htons(paddedExtensionsLength / 4);

				// Shift the payload.
				std::memmove(payload + shift, payload, payloadLength + paddingLength);
			}
			else if (!hadHeaderExtension)
			{
				// Update packet length.
				SetLength(GetLength() + shift);

				// Set the header extension flag.
				GetFixedHeaderPointer()->extension = 1;

				auto* const headerExtension = GetHeaderExtensionPointer();

				// Shift the payload.
				// NOTE: We need to move payload before code below, otherwise we would
				// override written bytes later.
				std::memmove(payload + shift, payload, payloadLength + paddingLength);

				// Set the header extension id.
				if (form == ExtensionsForm::OneByte)
				{
					headerExtension->id = htons(0xBEDE);
				}
				else if (form == ExtensionsForm::TwoByte)
				{
					headerExtension->id = htons(0b0001000000000000);
				}

				// Set the header extension length.
				headerExtension->len = htons(paddedExtensionsLength / 4);
			}

			uint8_t* const extensionsStart = GetHeaderExtensionValue();

			uint8_t* ptr = extensionsStart;

			if (form == ExtensionsForm::OneByte)
			{
				for (const auto& extension : extensions)
				{
					// Store the One-Byte extension offset in the array.
					// `-1` because we have 14 elements total 0..13 and `id` is in the
					// range 1..14.
					// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
					this->oneByteExtensions[extension.id - 1] = ptr - extensionsStart;

					*ptr = static_cast<uint8_t>(
					  (static_cast<uint32_t>(extension.id) << 4) | ((extension.len - 1U) & 0x0F));
					++ptr;
					std::memmove(ptr, extension.value, extension.len);
					ptr += extension.len;
				}
			}
			else if (form == ExtensionsForm::TwoByte)
			{
				for (const auto& extension : extensions)
				{
					// Store the Two-Byte extension offset in the map.
					this->twoByteExtensions[extension.id] = ptr - extensionsStart;

					*ptr = extension.id;
					++ptr;
					*ptr = extension.len;
					++ptr;
					std::memmove(ptr, extension.value, extension.len);
					ptr += extension.len;
				}
			}

			for (size_t i = 0; i < extensionsPaddingLength; ++i)
			{
				*ptr = 0;
				++ptr;
			}

			// Assign extension ids.
			for (const auto& extension : extensions)
			{
				switch (extension.type)
				{
					case RTC::RTP::Types::RtpHeaderExtensionUriType::MID:
					{
						this->extensionMapping.mid = extension.id;

						break;
					}

					case RTC::RTP::Types::RtpHeaderExtensionUriType::RTP_STREAM_ID:
					{
						this->extensionMapping.rid = extension.id;

						break;
					}

					case RTC::RTP::Types::RtpHeaderExtensionUriType::REPAIRED_RTP_STREAM_ID:
					{
						this->extensionMapping.rrid = extension.id;

						break;
					}

					case RTC::RTP::Types::RtpHeaderExtensionUriType::ABS_SEND_TIME:
					{
						this->extensionMapping.absSendTime = extension.id;

						break;
					}

					case RTC::RTP::Types::RtpHeaderExtensionUriType::TRANSPORT_WIDE_CC_01:
					{
						this->extensionMapping.transportWideCc01 = extension.id;

						break;
					}

					case RTC::RTP::Types::RtpHeaderExtensionUriType::SSRC_AUDIO_LEVEL:
					{
						this->extensionMapping.ssrcAudioLevel = extension.id;

						break;
					}

					case RTC::RTP::Types::RtpHeaderExtensionUriType::DEPENDENCY_DESCRIPTOR:
					{
						this->extensionMapping.dependencyDescriptor = extension.id;

						break;
					}

					case RTC::RTP::Types::RtpHeaderExtensionUriType::VIDEO_ORIENTATION:
					{
						this->extensionMapping.videoOrientation = extension.id;

						break;
					}

					case RTC::RTP::Types::RtpHeaderExtensionUriType::ABS_CAPTURE_TIME:
					{
						this->extensionMapping.absCaptureTime = extension.id;

						break;
					}

					case RTC::RTP::Types::RtpHeaderExtensionUriType::PLAYOUT_DELAY:
					{
						this->extensionMapping.playoutDelay = extension.id;

						break;
					}

					case RTC::RTP::Types::RtpHeaderExtensionUriType::MEDIASOUP_PACKET_ID:
					{
						this->extensionMapping.mediasoupPacketId = extension.id;

						break;
					}
				}
			}

			return true;
		}

		void Packet::SetExtensionMapping(const Types::ExtensionMapping& extensionMapping)
		{
			MS_TRACE();

			// Reset extension ids.
			this->extensionMapping = extensionMapping;
		}

		size_t Packet::GetExtensionSize(const uint8_t* header) const
		{
			if (HasOneByteExtensions())
			{
				return sizeof(OneByteExtension) + reinterpret_cast<const OneByteExtension*>(header)->len + 1;
			}

			return sizeof(TwoByteExtension) + reinterpret_cast<const TwoByteExtension*>(header)->len;
		}

		void Packet::ApplyEgressRewrite(
		  uint8_t newPayloadType,
		  const std::array<uint8_t, 15>& extIdRemap,
		  const RTP::Types::ExtensionMapping& newExtensionMapping,
		  EgressRewriteUndo& undo)
		{
			MS_TRACE();

			undo.paddedBytes.clear();
			undo.origPayloadType      = GetFixedHeaderPointer()->payloadType;
			undo.origExtensionMapping = this->extensionMapping;

			GetFixedHeaderPointer()->payloadType = newPayloadType;
			this->extensionMapping               = newExtensionMapping;

			auto* const extensionsStart = GetHeaderExtensionValue();

			if (!extensionsStart)
			{
				return;
			}

			const auto rewrite = [this, &extIdRemap, &undo, extensionsStart](
			                       uint8_t id, ssize_t offset) -> uint8_t
			{
				// Two-byte extensions may have ids outside the remap table.
				if (id >= extIdRemap.size())
				{
					return id;
				}

				const auto newId = extIdRemap.at(id);

				if (newId == 0 || newId == id)
				{
					return id;
				}

				auto* const header = extensionsStart + offset;

				if (newId == PadExtensionId)
				{
					const auto size = GetExtensionSize(header);

					undo.paddedBytes.insert(undo.paddedBytes.end(), header, header + size);
					std::ranges::fill_n(header, size, uint8_t{ 0 });

					return 0;
				}

				if (HasOneByteExtensions())
				{
					reinterpret_cast<OneByteExtension*>(header)->id = newId;
				}
				else
				{
					*header = newId;
				}

				return newId;
			};

			if (HasOneByteExtensions())
			{
				// Read from the snapshot so swapped or chained ids keep their original offsets.
				undo.origOneByteExtensions = this->oneByteExtensions;

				std::ranges::fill(this->oneByteExtensions, -1);

				for (uint8_t oldId = 1; oldId <= 14; ++oldId)
				{
					const auto off = undo.origOneByteExtensions.at(oldId - 1);

					if (off == -1)
					{
						continue;
					}

					const auto newId = rewrite(oldId, off);

					if (newId != 0)
					{
						this->oneByteExtensions.at(newId - 1) = off;
					}
				}
			}
			else
			{
				undo.origTwoByteExtensions.clear();
				undo.origTwoByteExtensions.swap(this->twoByteExtensions);

				for (const auto& [oldId, off] : undo.origTwoByteExtensions)
				{
					const auto newId = rewrite(oldId, off);

					if (newId != 0)
					{
						this->twoByteExtensions[newId] = off;
					}
				}
			}
		}

		void Packet::RevertEgressRewrite(EgressRewriteUndo& undo)
		{
			MS_TRACE();

			GetFixedHeaderPointer()->payloadType = undo.origPayloadType;
			this->extensionMapping               = undo.origExtensionMapping;

			auto* const extensionsStart = GetHeaderExtensionValue();

			if (!extensionsStart)
			{
				return;
			}

			const auto oneByte = HasOneByteExtensions();
			const auto* saved  = undo.paddedBytes.data();

			// Both layouts are visited in the same id order as in `ApplyEgressRewrite()`.
			// Only padded entries lost their length and value. For all others restore
			// just the id, preserving any length changes made by `RestorePayload()`.
			const auto restore = [extensionsStart, oneByte, &saved, this](uint8_t id, ssize_t offset)
			{
				auto* const header = extensionsStart + offset;

				if (*header == 0)
				{
					const auto size = GetExtensionSize(saved);

					std::ranges::copy_n(saved, size, header);
					saved += size;
				}
				else if (oneByte)
				{
					reinterpret_cast<OneByteExtension*>(header)->id = id;
				}
				else
				{
					*header = id;
				}
			};

			if (oneByte)
			{
				this->oneByteExtensions = undo.origOneByteExtensions;

				for (uint8_t id{ 1 }; id <= 14; ++id)
				{
					const auto offset = this->oneByteExtensions.at(id - 1);

					if (offset != -1)
					{
						restore(id, offset);
					}
				}
			}
			else
			{
				this->twoByteExtensions = std::move(undo.origTwoByteExtensions);

				for (const auto& [id, offset] : this->twoByteExtensions)
				{
					restore(id, offset);
				}
			}
		}

		bool Packet::ReadMid(std::string& mid) const
		{
			MS_TRACE();

			if (this->extensionMapping.mid == 0)
			{
				return false;
			}

			uint8_t extenLen;

			const uint8_t* const extenValue = GetExtensionValue(this->extensionMapping.mid, extenLen);

			if (!extenValue || extenLen == 0)
			{
				return false;
			}

			mid.assign(reinterpret_cast<const char*>(extenValue), static_cast<size_t>(extenLen));

			return true;
		}

		bool Packet::UpdateMid(const std::string& mid)
		{
			MS_TRACE();

			uint8_t extenLen;

			uint8_t* const extenValue = GetExtensionValue(this->extensionMapping.mid, extenLen);

			if (!extenValue)
			{
				return false;
			}

			const size_t midLen = mid.length();

			if (midLen == 0)
			{
				MS_WARN_TAG(rtp, "cannot set an empty MID value");

				return false;
			}

			// Here we assume that there is MidRtpExtensionMaxLength available bytes,
			// even if now they are padding bytes.
			if (midLen > RTC::Consts::MidRtpExtensionMaxLength)
			{
				MS_WARN_TAG(
				  rtp,
				  "not enough space for MID value [len:%zu, max len:%" PRIu8 ", mid:'%s']",
				  midLen,
				  RTC::Consts::MidRtpExtensionMaxLength,
				  mid.c_str());

				return false;
			}

			std::memcpy(extenValue, mid.c_str(), midLen);

			SetExtensionLength(this->extensionMapping.mid, midLen);

			return true;
		}

		bool Packet::ReadRid(std::string& rid) const
		{
			MS_TRACE();

			if (this->extensionMapping.rid == 0 && this->extensionMapping.rrid == 0)
			{
				return false;
			}

			// First try with the RID id then with the Repaired RID id.
			uint8_t extenLen;

			const uint8_t* extenValue = GetExtensionValue(this->extensionMapping.rid, extenLen);

			if (extenValue && extenLen > 0)
			{
				rid.assign(reinterpret_cast<const char*>(extenValue), static_cast<size_t>(extenLen));

				return true;
			}

			extenValue = GetExtensionValue(this->extensionMapping.rrid, extenLen);

			if (extenValue && extenLen > 0)
			{
				rid.assign(reinterpret_cast<const char*>(extenValue), static_cast<size_t>(extenLen));

				return true;
			}

			return false;
		}

		bool Packet::ReadRrid(std::string& rrid) const
		{
			MS_TRACE();

			if (this->extensionMapping.rrid == 0)
			{
				return false;
			}

			uint8_t extenLen;

			const uint8_t* const extenValue = GetExtensionValue(this->extensionMapping.rrid, extenLen);

			if (!extenValue || extenLen == 0)
			{
				return false;
			}

			rrid.assign(reinterpret_cast<const char*>(extenValue), static_cast<size_t>(extenLen));

			return true;
		}

		bool Packet::ReadAbsSendTime(uint32_t& absSendtime) const
		{
			MS_TRACE();

			if (this->extensionMapping.absSendTime == 0)
			{
				return false;
			}

			uint8_t extenLen;

			const uint8_t* const extenValue =
			  GetExtensionValue(this->extensionMapping.absSendTime, extenLen);

			if (!extenValue || extenLen != 3)
			{
				return false;
			}

			absSendtime = Utils::Byte::Get3Bytes(extenValue, 0);

			return true;
		}

		bool Packet::UpdateAbsSendTime(uint32_t absSendTime) const
		{
			MS_TRACE();

			uint8_t extenLen;

			uint8_t* const extenValue = GetExtensionValue(this->extensionMapping.absSendTime, extenLen);

			if (!extenValue)
			{
				return false;
			}

			if (extenLen != 3)
			{
				MS_WARN_TAG(rtp, "invalid abs-send-time extension length [len:%" PRIu8 "]", extenLen);

				return false;
			}

			Utils::Byte::Set3Bytes(extenValue, 0, absSendTime);

			return true;
		}

		bool Packet::ReadTransportWideCc01(uint16_t& wideSeqNumber) const
		{
			MS_TRACE();

			if (this->extensionMapping.transportWideCc01 == 0)
			{
				return false;
			}

			uint8_t extenLen;

			const uint8_t* const extenValue =
			  GetExtensionValue(this->extensionMapping.transportWideCc01, extenLen);

			if (!extenValue || extenLen != 2)
			{
				return false;
			}

			wideSeqNumber = Utils::Byte::Get2Bytes(extenValue, 0);

			return true;
		}

		bool Packet::UpdateTransportWideCc01(uint16_t wideSeqNumber) const
		{
			MS_TRACE();

			uint8_t extenLen;

			uint8_t* const extenValue =
			  GetExtensionValue(this->extensionMapping.transportWideCc01, extenLen);

			if (!extenValue)
			{
				return false;
			}

			if (extenLen != 2)
			{
				MS_WARN_TAG(rtp, "invalid transport-wide-cc extension length [len:%" PRIu8 "]", extenLen);

				return false;
			}

			Utils::Byte::Set2Bytes(extenValue, 0, wideSeqNumber);

			return true;
		}

		bool Packet::ReadSsrcAudioLevel(uint8_t& volume, bool& voice) const
		{
			MS_TRACE();

			if (this->extensionMapping.ssrcAudioLevel == 0)
			{
				return false;
			}

			uint8_t extenLen;

			const uint8_t* const extenValue =
			  GetExtensionValue(this->extensionMapping.ssrcAudioLevel, extenLen);

			if (!extenValue || extenLen != 1)
			{
				return false;
			}

			volume = Utils::Byte::Get1Byte(extenValue, 0);
			voice  = (volume & (1U << 7)) != 0;
			volume &= ~(1U << 7);

			return true;
		}

		bool Packet::ReadDependencyDescriptor(
		  std::unique_ptr<Codecs::DependencyDescriptor>& dependencyDescriptor,
		  Codecs::DependencyDescriptor::Context& dependencyDescriptorContext) const
		{
			MS_TRACE();

			if (this->extensionMapping.dependencyDescriptor == 0)
			{
				return false;
			}

			uint8_t extenLen;

			const uint8_t* const extenValue =
			  GetExtensionValue(this->extensionMapping.dependencyDescriptor, extenLen);

			auto* const value =
			  Codecs::DependencyDescriptor::Parse(extenValue, extenLen, dependencyDescriptorContext);

			if (!value)
			{
				return false;
			}

			dependencyDescriptor.reset(value);

			return true;
		}

		bool Packet::UpdateDependencyDescriptor(const uint8_t* data, size_t len)
		{
			MS_TRACE();

			uint8_t extenLen;

			uint8_t* const extenValue =
			  GetExtensionValue(this->extensionMapping.dependencyDescriptor, extenLen);

			if (!extenValue)
			{
				MS_WARN_TAG(rtp, "dependency descriptor not found");

				return false;
			}

			// NOTE: One-Byte extensions cannot tell a length of 0, so `SetExtensionLength()`
			// aborts on it rather than writing a length it cannot represent.
			if (len == 0)
			{
				MS_WARN_TAG(rtp, "cannot set an empty dependency descriptor");

				return false;
			}

			// A longer descriptor can only take the padding bytes that follow the
			// current one, if any, since the first byte of any other extension holds
			// its id and is therefore never 0.
			//
			// NOTE: Those bytes are left at 0 by `SetExtensionLength()`, which zeroes
			// whatever it releases when the extension is shrunk. That is what gives
			// the room back to the next Consumer once this descriptor is restored.
			if (len > extenLen)
			{
				const auto offset = static_cast<size_t>(extenValue - GetHeaderExtensionValue());

				// In One-Byte extensions the length field holds 1..16.
				const size_t maxLen = HasOneByteExtensions() ? Consts::OneByteRtpExtensionMaxLength
				                                             : Consts::TwoByteRtpExtensionMaxLength;

				bool fits = len <= maxLen && offset + len <= GetHeaderExtensionValueLength();

				for (size_t idx{ extenLen }; fits && idx < len; ++idx)
				{
					fits = extenValue[idx] == 0;
				}

				if (!fits)
				{
					MS_WARN_TAG(
					  rtp,
					  "not enough space for updated dependency descriptor [needed:%zu, available:%" PRIu8 "]",
					  len,
					  extenLen);

					return false;
				}
			}

			std::memcpy(extenValue, data, len);

			SetExtensionLength(this->extensionMapping.dependencyDescriptor, static_cast<uint8_t>(len));

			return true;
		}

		bool Packet::ReadVideoOrientation(bool& camera, bool& flip, uint16_t& rotation) const
		{
			MS_TRACE();

			if (this->extensionMapping.videoOrientation == 0)
			{
				return false;
			}

			uint8_t extenLen;

			const uint8_t* const extenValue =
			  GetExtensionValue(this->extensionMapping.videoOrientation, extenLen);

			if (!extenValue || extenLen != 1)
			{
				return false;
			}

			const uint8_t cvoByte       = Utils::Byte::Get1Byte(extenValue, 0);
			const uint8_t cameraValue   = ((cvoByte & 0b00001000U) >> 3);
			const uint8_t flipValue     = ((cvoByte & 0b00000100U) >> 2);
			const uint8_t rotationValue = (cvoByte & 0b00000011);

			camera = cameraValue != 0;
			flip   = flipValue != 0;

			// Using counter clockwise values.
			switch (rotationValue)
			{
				case 3:
				{
					rotation = 270;

					break;
				}

				case 2:
				{
					rotation = 180;

					break;
				}

				case 1:
				{
					rotation = 90;

					break;
				}

				default:
				{
					rotation = 0;
				}
			}

			return true;
		}

		bool Packet::ReadAbsCaptureTime(
		  uint64_t& absCaptureTimestamp, int64_t& estimatedCaptureClockOffset) const
		{
			MS_TRACE();

			if (this->extensionMapping.absCaptureTime == 0)
			{
				return false;
			}

			uint8_t extenLen;

			const uint8_t* const extenValue =
			  GetExtensionValue(this->extensionMapping.absCaptureTime, extenLen);

			// Extension value can be 8 or 16 bytes depending on whether it contains
			// estimated capture clock offset or not.
			//
			// @see https://datatracker.ietf.org/doc/html/draft-ietf-avtcore-abs-capture-time-00
			if (!extenValue || (extenLen != 8 && extenLen != 16))
			{
				return false;
			}

			absCaptureTimestamp = Utils::Byte::Get8Bytes(extenValue, 0);

			if (extenLen == 16)
			{
				estimatedCaptureClockOffset = static_cast<int64_t>(Utils::Byte::Get8Bytes(extenValue, 8));
			}
			else
			{
				estimatedCaptureClockOffset = 0;
			}

			return true;
		}

		bool Packet::UpdateAbsCaptureTime(uint64_t absCaptureTimestamp) const
		{
			MS_TRACE();

			uint8_t extenLen;

			uint8_t* const extenValue = GetExtensionValue(this->extensionMapping.absCaptureTime, extenLen);

			if (!extenValue)
			{
				return false;
			}

			// Extension value can be 8 or 16 bytes depending on whether it contains
			// estimated capture clock offset or not.
			if (extenLen != 8 && extenLen != 16)
			{
				MS_WARN_TAG(rtp, "invalid abs-capture-time extension length [len:%" PRIu8 "]", extenLen);

				return false;
			}

			Utils::Byte::Set8Bytes(extenValue, 0, absCaptureTimestamp);

			return true;
		}

		bool Packet::ReadPlayoutDelay(uint16_t& minDelay, uint16_t& maxDelay) const
		{
			MS_TRACE();

			if (this->extensionMapping.playoutDelay == 0)
			{
				return false;
			}

			uint8_t extenLen;

			const uint8_t* const extenValue =
			  GetExtensionValue(this->extensionMapping.playoutDelay, extenLen);

			if (extenLen != 3)
			{
				return false;
			}

			const uint32_t v = Utils::Byte::Get3Bytes(extenValue, 0);

			minDelay = v >> 12;
			maxDelay = v & 0xFFF;

			return true;
		}

		bool Packet::ReadMediasoupPacketId(uint32_t& mediasoupPacketId) const
		{
			MS_TRACE();

			if (this->extensionMapping.mediasoupPacketId == 0)
			{
				return false;
			}

			uint8_t extenLen;

			const uint8_t* const extenValue =
			  GetExtensionValue(this->extensionMapping.mediasoupPacketId, extenLen);

			if (extenLen != 4)
			{
				return false;
			}

			mediasoupPacketId = Utils::Byte::Get4Bytes(extenValue, 0);

			return true;
		}

		void Packet::SetPayload(const uint8_t* payload, size_t payloadLength)
		{
			MS_TRACE();

			if (!payload && payloadLength > 0)
			{
				MS_THROW_TYPE_ERROR("invalid payloadLength %zu without payload", payloadLength);
			}

			const auto previousLength        = GetLength();
			const auto previousPayloadLength = GetPayloadLength();
			const auto previousPaddingLength = GetPaddingLength();
			const auto newLength =
			  previousLength - previousPayloadLength - previousPaddingLength + payloadLength;

			// Set the new packet total length.
			// NOTE: This throws if given length is higher than buffer length.
			SetLength(newLength);

			// Unset padding flag.
			GetFixedHeaderPointer()->padding = 0;

			if (payload)
			{
				std::memmove(GetPayloadPointer(), payload, payloadLength);
			}
		}

		void Packet::SetPayloadLength(size_t payloadLength)
		{
			MS_TRACE();

			const auto previousLength        = GetLength();
			const auto previousPayloadLength = GetPayloadLength();
			const auto previousPaddingLength = GetPaddingLength();
			const auto newLength =
			  previousLength - previousPayloadLength - previousPaddingLength + payloadLength;

			// Set the new packet total length.
			// NOTE: This throws if given length is higher than buffer length.
			SetLength(newLength);

			// Unset padding flag.
			GetFixedHeaderPointer()->padding = 0;
		}

		bool Packet::ShiftPayload(size_t payloadOffset, int32_t delta)
		{
			MS_TRACE();

			if (delta == 0)
			{
				return true;
			}

			auto* const payload      = GetPayloadPointer();
			const auto payloadLength = GetPayloadLength();
			const auto absDelta      = delta < 0 ? static_cast<uint32_t>(-static_cast<int64_t>(delta))
			                                     : static_cast<uint32_t>(delta);

			if (payloadOffset >= payloadLength)
			{
				MS_WARN_TAG(
				  rtp, "payloadOffset (%zu) is bigger than payload length (%zu)", payloadOffset, payloadLength);

				return false;
			}

			if (delta < 0 && absDelta > (payloadLength - payloadOffset))
			{
				MS_WARN_TAG(rtp, "negative delta (%" PRIi32 ") too big", delta);

				return false;
			}

			// Length the packet takes once shifted, with the padding it is about to
			// lose already taken out of it.
			const auto strippedLength = GetLength() - GetPaddingLength();
			const auto newLength      = delta > 0 ? strippedLength + absDelta : strippedLength - absDelta;

			if (newLength > GetBufferLength())
			{
				MS_WARN_TAG(
				  rtp, "shifted payload does not fit [needed:%zu, buffer:%zu]", newLength, GetBufferLength());

				return false;
			}

			// Remove padding (if any).
			//
			// NOTE: Nothing below fails, since the length it leaves the packet with is
			// the one checked above.
			if (HasPadding())
			{
				SetPaddingLength(0);
			}

			SetLength(newLength);

			if (delta > 0)
			{
				std::memmove(
				  payload + payloadOffset + delta, payload + payloadOffset, payloadLength - payloadOffset);
			}
			else
			{
				std::memmove(
				  payload + payloadOffset,
				  payload + payloadOffset + absDelta,
				  payloadLength - payloadOffset - absDelta);
			}

			return true;
		}

		void Packet::SetPaddingLength(uint8_t paddingLength)
		{
			MS_TRACE();

			const auto previousLength        = GetLength();
			const auto previousPaddingLength = GetPaddingLength();
			const auto newLength             = previousLength - previousPaddingLength + paddingLength;

			// Set the new packet total length.
			// NOTE: This throws if given length is higher than buffer length.
			SetLength(newLength);

			if (paddingLength > 0)
			{
				GetFixedHeaderPointer()->padding = 1;

				Utils::Byte::Set1Byte(const_cast<uint8_t*>(GetBuffer()), GetLength() - 1, paddingLength);
			}
			else
			{
				GetFixedHeaderPointer()->padding = 0;
			}
		}

		void Packet::PadTo4Bytes()
		{
			MS_TRACE();

			const auto previousLength        = GetLength();
			const auto previousPaddingLength = GetPaddingLength();
			const auto newNotPaddedLength    = previousLength - previousPaddingLength;
			const auto newPaddedLength       = Utils::Byte::PadTo4Bytes(newNotPaddedLength);

			if (newPaddedLength == previousLength)
			{
				return;
			}

			// Set the new packet total length.
			// NOTE: This throws if given length is higher than buffer length.
			SetLength(newPaddedLength);

			const auto newPaddingLength = newPaddedLength - newNotPaddedLength;

			if (newPaddingLength > 0)
			{
				GetFixedHeaderPointer()->padding = 1;

				Utils::Byte::Set1Byte(const_cast<uint8_t*>(GetBuffer()), GetLength() - 1, newPaddingLength);
			}
			else
			{
				GetFixedHeaderPointer()->padding = 0;
			}
		}

		void Packet::RtxEncode(uint8_t payloadType, uint32_t ssrc, uint16_t seq)
		{
			MS_TRACE();

			// Remove padding (if any).
			if (HasPadding())
			{
				// NOTE: This must be called before `SetLength()` method below.
				SetPaddingLength(0);
			}

			// NOTE: Get the payload length before increasing the packet length,
			// otherwise the 2 bytes of the original sequence number would be
			// counted as payload and moved beyond the new end of the packet.
			const auto payloadLength = GetPayloadLength();

			// Update packet length.
			// NOTE: This throws if given length is higher than buffer length.
			SetLength(GetLength() + RTC::Consts::RtxOverhead);

			// Rewrite the payload type.
			SetPayloadType(payloadType);

			// Keep the SSRC of the media stream before overwriting it.
			this->mediaSsrc = GetSsrc();

			// Rewrite the SSRC.
			SetSsrc(ssrc);

			auto* const payload = GetPayloadPointer();

			// Write the original sequence number at the beginning of the payload.
			std::memmove(payload + RTC::Consts::RtxOverhead, payload, payloadLength);
			Utils::Byte::Set2Bytes(payload, 0, GetSequenceNumber());

			// Rewrite the sequence number.
			SetSequenceNumber(seq);
		}

		bool Packet::RtxDecode(uint8_t payloadType, uint32_t ssrc)
		{
			MS_TRACE();

			auto* const payload      = GetPayloadPointer();
			const auto payloadLength = GetPayloadLength();

			// NOTE: libwebrtc sends some RTX packets with no payload when the stream
			// is started. Just ignore them.
			if (payloadLength < RTC::Consts::RtxOverhead)
			{
				return false;
			}

			// Rewrite the payload type.
			SetPayloadType(payloadType);

			// Rewrite the sequence number.
			SetSequenceNumber(Utils::Byte::Get2Bytes(payload, 0));

			// Rewrite the SSRC.
			SetSsrc(ssrc);

			// It's not RTX encoded anymore.
			this->mediaSsrc.reset();

			// Shift the payload to its original place.
			std::memmove(
			  payload, payload + RTC::Consts::RtxOverhead, payloadLength - RTC::Consts::RtxOverhead);

			// Remove padding (if any).
			if (HasPadding())
			{
				// NOTE: This must be called before `SetLength()` method below.
				SetPaddingLength(0);
			}

			// Update packet length.
			SetLength(GetLength() - RTC::Consts::RtxOverhead);

			return true;
		}

		void Packet::SetPayloadDescriptorHandler(
		  std::unique_ptr<Codecs::PayloadDescriptorHandler> payloadDescriptorHandler)
		{
			MS_TRACE();

			this->payloadDescriptorHandler = std::move(payloadDescriptorHandler);
		}

		void Packet::SetDependencyDescriptorPayloadDescriptorHandler(
		  std::unique_ptr<Codecs::PayloadDescriptorHandler> payloadDescriptorHandler)
		{
			MS_TRACE();

			this->dependencyDescriptorPayloadDescriptorHandler = std::move(payloadDescriptorHandler);
		}

		Codecs::PayloadDescriptorHandler* Packet::GetPayloadDescriptorHandler(
		  bool preferDependencyDescriptor) const
		{
			MS_TRACE();

			if (preferDependencyDescriptor && this->dependencyDescriptorPayloadDescriptorHandler)
			{
				return this->dependencyDescriptorPayloadDescriptorHandler.get();
			}

			return this->payloadDescriptorHandler.get();
		}

		bool Packet::ProcessPayload(Codecs::EncodingContext* context, bool& marker)
		{
			MS_TRACE();

			auto* const payloadDescriptorHandler =
			  GetPayloadDescriptorHandler(context->PrefersDependencyDescriptor());

			if (!payloadDescriptorHandler)
			{
				return true;
			}

			return payloadDescriptorHandler->Process(context, this, marker);
		}

		void Packet::EncodePayload(Codecs::PayloadDescriptor::Encoder* encoder)
		{
			MS_TRACE();

			if (!encoder)
			{
				return;
			}

			auto* const payloadDescriptorHandler =
			  GetPayloadDescriptorHandler(encoder->preferDependencyDescriptor);

			if (!payloadDescriptorHandler)
			{
				return;
			}

			payloadDescriptorHandler->Encode(this, encoder);
		}

		void Packet::RestorePayload(bool preferDependencyDescriptor)
		{
			MS_TRACE();

			auto* const payloadDescriptorHandler = GetPayloadDescriptorHandler(preferDependencyDescriptor);

			if (!payloadDescriptorHandler)
			{
				return;
			}

			payloadDescriptorHandler->Restore(this);
		}

		bool Packet::Validate(bool storeExtensions)
		{
			MS_TRACE();

			// Here we are at the beginning of the packet.
			const uint8_t* ptr = GetBuffer();

			if (GetVersion() != 2)
			{
				MS_WARN_TAG(rtp, "invalid packet, version must be 2");

				return false;
			}

			ptr += Packet::FixedHeaderMinLength;

			// Here we are at the beginning of the optional CSRC list.
			if (HasCsrcs())
			{
				const auto csrcsLength = GetCsrcsLength();

				if (GetLength() < static_cast<size_t>(ptr - GetBuffer()) + csrcsLength)
				{
					MS_WARN_TAG(rtp, "invalid packet, not enough space for the announced CSRC list");

					return false;
				}

				ptr += csrcsLength;
			}

			// Here we are at the beginning of the optional header extension.
			if (HasHeaderExtension())
			{
				// The header extension is at least 4 bytes.
				if (GetLength() < static_cast<size_t>(ptr - GetBuffer()) + 4)
				{
					MS_WARN_TAG(rtp, "invalid packet, not enough space for the announced header extension");

					return false;
				}

				const auto headerExtensionLength = GetHeaderExtensionLength();

				if (GetLength() < static_cast<size_t>(ptr - GetBuffer()) + headerExtensionLength)
				{
					MS_WARN_TAG(
					  rtp, "invalid packet, not enough space for the announced header extension value");

					return false;
				}

				if (!ParseExtensions(storeExtensions))
				{
					MS_WARN_TAG(rtp, "invalid packet, invalid extensions");

					return false;
				}

				ptr += headerExtensionLength;
			}

			// Here we are at the beginning of the optional payload.
			const auto payloadLength = GetPayloadLength();
			const auto paddingLength = GetPaddingLength();
			const auto availablePayloadAndPaddingLength = GetLength() - (GetPayloadPointer() - GetBuffer());

			if (payloadLength + paddingLength != availablePayloadAndPaddingLength)
			{
				MS_WARN_TAG(rtp, "invalid packet, not enough space for announced padding");

				return false;
			}

			if (HasPadding() && paddingLength == 0)
			{
				MS_WARN_TAG(rtp, "invalid packet, padding byte cannot be 0");

				return false;
			}

			ptr += availablePayloadAndPaddingLength;

			// Here we are at the end of the packet.
			MS_ASSERT(
			  static_cast<size_t>(ptr - GetBuffer()) == GetLength(),
			  "packet computed length does not match its assigned length");

			return true;
		}

		bool Packet::ParseExtensions(bool storeExtensions)
		{
			MS_TRACE();

			if (HasOneByteExtensions())
			{
				const uint8_t* const extensionsStart = GetHeaderExtensionValue();
				const uint8_t* const extensionsEnd   = extensionsStart + GetHeaderExtensionValueLength();
				const uint8_t* ptr                   = extensionsStart;

				// One-Byte extensions cannot have length 0.
				while (ptr < extensionsEnd)
				{
					const auto* const extension = reinterpret_cast<const OneByteExtension*>(ptr);
					const uint8_t id            = extension->id;

					// NOTE: In One-Byte extensions, announced value must be incremented
					// by 1.
					const size_t len = extension->len + 1;

					// id=0 means alignment.
					if (id == 0)
					{
						++ptr;
					}
					// id=15 in One-Byte extensions means "stop parsing here".
					else if (id == 15)
					{
						break;
					}
					// Valid extension id.
					else
					{
						if (ptr + 1 + len > extensionsEnd)
						{
							MS_WARN_TAG(
							  rtp,
							  "not enough space for the announced value of the One-Byte extension with id %" PRIu8,
							  id);

							return false;
						}

						if (storeExtensions)
						{
							// Store the One-Byte extension offset in the array.
							// `-1` because we have 14 elements total 0..13 and `id` is in the
							// range 1..14.
							// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
							this->oneByteExtensions[id - 1] = ptr - extensionsStart;
						}

						ptr += (1 + len);
					}

					// Counting padding bytes.
					while (ptr < extensionsEnd && *ptr == 0)
					{
						++ptr;
					}
				}

				return true;
			}
			else if (HasTwoByteExtensions())
			{
				const uint8_t* const extensionsStart = GetHeaderExtensionValue();
				const uint8_t* const extensionsEnd   = extensionsStart + GetHeaderExtensionValueLength();

				// `ptr` points to the extension id field (1 byte).
				// `ptr + 1` points to the length field (1 byte, can have value 0).
				const uint8_t* ptr = extensionsStart;

				// Two-Byte extensions can have length 0.
				while (ptr + 1 < extensionsEnd)
				{
					const auto* const extension = reinterpret_cast<const TwoByteExtension*>(ptr);
					const uint8_t id            = extension->id;
					const size_t len            = extension->len;

					// id=0 means alignment.
					if (id == 0)
					{
						++ptr;
					}
					// Valid extension id.
					else
					{
						if (ptr + 2 + len > extensionsEnd)
						{
							MS_WARN_TAG(
							  rtp,
							  "not enough space for the announced value of the Two-Byte extension with id %" PRIu8,
							  id);

							return false;
						}

						if (storeExtensions)
						{
							// Store the Two-Byte extension offset in the map.
							this->twoByteExtensions[id] = ptr - extensionsStart;
						}

						ptr += (2 + len);
					}

					// Counting padding bytes.
					while (ptr < extensionsEnd && *ptr == 0)
					{
						++ptr;
					}
				}

				return true;
			}
			// If there is no header extension or if there is but it doesn't conform
			// to RFC 8285 extensions, then this is ok.
			else
			{
				return true;
			}
		}

		void Packet::SetExtensionLength(uint8_t id, uint8_t len)
		{
			MS_TRACE();

			MS_ASSERT(id > 0, "id cannot be 0");

			if (HasOneByteExtensions())
			{
				// `-1` because we have 14 elements total 0..13 and `id` is in the
				// range 1..14.
				// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
				const auto offset = this->oneByteExtensions[id - 1];

				MS_ASSERT(offset != -1, "extension with id %" PRIu8 " not found", id);
				// In One-Byte extensions the length field holds the value length minus
				// 1, so 0 cannot be represented.
				MS_ASSERT(len > 0, "One-Byte extension with id %" PRIu8 " cannot have length 0", id);

				auto* const extension =
				  reinterpret_cast<OneByteExtension*>(GetHeaderExtensionValue() + offset);

				// In One-Byte extensions value length 0 means 1.
				const auto currentLen = extension->len + 1;

				// Fill with 0's if new length is smaller.
				//
				// NOTE: `UpdateDependencyDescriptor()` relies on this to tell the room it
				// may grow into from the extensions that follow.
				if (std::cmp_less(len, currentLen))
				{
					std::memset(extension->value + len, 0, currentLen - len);
				}

				extension->len = len - 1;
			}
			else if (HasTwoByteExtensions())
			{
				const auto it = this->twoByteExtensions.find(id);

				MS_ASSERT(it != this->twoByteExtensions.end(), "extension with id %" PRIu8 " not found", id);

				const auto offset = it->second;

				auto* const extension =
				  reinterpret_cast<TwoByteExtension*>(GetHeaderExtensionValue() + offset);

				const auto currentLen = extension->len;

				// Fill with 0's if new length is smaller.
				//
				// NOTE: `UpdateDependencyDescriptor()` relies on this to tell the room it
				// may grow into from the extensions that follow.
				if (len < currentLen)
				{
					std::memset(extension->value + len, 0, currentLen - len);
				}

				extension->len = len;
			}
		}

	} // namespace RTP
} // namespace RTC
