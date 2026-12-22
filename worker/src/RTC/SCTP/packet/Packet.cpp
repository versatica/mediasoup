#define MS_CLASS "RTC::SCTP::Packet"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/SCTP/packet/Packet.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "RTC/SCTP/packet/chunks/AbortAssociationChunk.hpp"
#include "RTC/SCTP/packet/chunks/CookieAckChunk.hpp"
#include "RTC/SCTP/packet/chunks/CookieEchoChunk.hpp"
#include "RTC/SCTP/packet/chunks/DataChunk.hpp"
#include "RTC/SCTP/packet/chunks/ForwardTsnChunk.hpp"
#include "RTC/SCTP/packet/chunks/HeartbeatAckChunk.hpp"
#include "RTC/SCTP/packet/chunks/HeartbeatRequestChunk.hpp"
#include "RTC/SCTP/packet/chunks/IDataChunk.hpp"
#include "RTC/SCTP/packet/chunks/IForwardTsnChunk.hpp"
#include "RTC/SCTP/packet/chunks/InitAckChunk.hpp"
#include "RTC/SCTP/packet/chunks/InitChunk.hpp"
#include "RTC/SCTP/packet/chunks/OperationErrorChunk.hpp"
#include "RTC/SCTP/packet/chunks/ReConfigChunk.hpp"
#include "RTC/SCTP/packet/chunks/SackChunk.hpp"
#include "RTC/SCTP/packet/chunks/ShutdownAckChunk.hpp"
#include "RTC/SCTP/packet/chunks/ShutdownChunk.hpp"
#include "RTC/SCTP/packet/chunks/ShutdownCompleteChunk.hpp"
#include "RTC/SCTP/packet/chunks/UnknownChunk.hpp"
#include "Utils.hpp"

namespace RTC
{
	namespace SCTP
	{
		/* Class methods. */

		bool Packet::IsSctp(const uint8_t* /*buffer*/, size_t bufferLength)
		{
			MS_TRACE();

			return (
			  bufferLength >= Packet::CommonHeaderLength && Utils::Byte::IsPaddedTo4Bytes(bufferLength));
		}

		Packet* Packet::Parse(const uint8_t* buffer, size_t bufferLength)
		{
			MS_TRACE();

			if (!Packet::IsSctp(buffer, bufferLength))
			{
				MS_WARN_TAG(sctp, "not an SCTP packet");

				return nullptr;
			}

			auto* const packet = new Packet(const_cast<uint8_t*>(buffer), bufferLength);

			// Pointer that initially points to the given data buffer and is later
			// incremented to point to other parts of the packet.
			const auto* ptr = buffer;

			// Move to chunks.
			ptr = packet->GetChunksPointer();

			while (ptr < buffer + bufferLength)
			{
				// The remaining length in the buffer is the potential buffer length
				// of the chunk.
				const size_t chunkMaxBufferLength = bufferLength - (ptr - buffer);

				// Here we must anticipate the type of each chunk to use its appropriate
				// parser.
				Chunk::ChunkType chunkType;
				uint16_t chunkLength;
				uint8_t padding;

				if (!Chunk::IsChunk(ptr, chunkMaxBufferLength, chunkType, chunkLength, padding))
				{
					MS_WARN_TAG(sctp, "not an SCTP chunk");

					delete packet;

					return nullptr;
				}

				Chunk* chunk{ nullptr };

#if MS_LOG_DEV_LEVEL == 3
				const auto chunkTypeStringView = Chunk::ChunkTypeToString(chunkType);
#endif

				MS_DEBUG_DEV(
				  "parsing SCTP chunk [ptr:%zu, type:%" PRIu8 " (%.*s)]",
				  ptr - buffer,
				  static_cast<uint8_t>(chunkType),
				  static_cast<int>(chunkTypeStringView.size()),
				  chunkTypeStringView.data());

				switch (chunkType)
				{
					case Chunk::ChunkType::DATA:
					{
						chunk = DataChunk::ParseStrict(ptr, chunkLength + padding, chunkLength, padding);

						break;
					}

					case Chunk::ChunkType::INIT:
					{
						chunk = InitChunk::ParseStrict(ptr, chunkLength + padding, chunkLength, padding);

						break;
					}

					case Chunk::ChunkType::INIT_ACK:
					{
						chunk = InitAckChunk::ParseStrict(ptr, chunkLength + padding, chunkLength, padding);

						break;
					}

					case Chunk::ChunkType::SACK:
					{
						chunk = SackChunk::ParseStrict(ptr, chunkLength + padding, chunkLength, padding);

						break;
					}

					case Chunk::ChunkType::HEARTBEAT_REQUEST:
					{
						chunk =
						  HeartbeatRequestChunk::ParseStrict(ptr, chunkLength + padding, chunkLength, padding);

						break;
					}

					case Chunk::ChunkType::HEARTBEAT_ACK:
					{
						chunk = HeartbeatAckChunk::ParseStrict(ptr, chunkLength + padding, chunkLength, padding);

						break;
					}

					case Chunk::ChunkType::ABORT:
					{
						chunk =
						  AbortAssociationChunk::ParseStrict(ptr, chunkLength + padding, chunkLength, padding);

						break;
					}

					case Chunk::ChunkType::SHUTDOWN:
					{
						chunk = ShutdownChunk::ParseStrict(ptr, chunkLength + padding, chunkLength, padding);

						break;
					}

					case Chunk::ChunkType::SHUTDOWN_ACK:
					{
						chunk = ShutdownAckChunk::ParseStrict(ptr, chunkLength + padding, chunkLength, padding);

						break;
					}

					case Chunk::ChunkType::OPERATION_ERROR:
					{
						chunk =
						  OperationErrorChunk::ParseStrict(ptr, chunkLength + padding, chunkLength, padding);

						break;
					}

					case Chunk::ChunkType::COOKIE_ECHO:
					{
						chunk = CookieEchoChunk::ParseStrict(ptr, chunkLength + padding, chunkLength, padding);

						break;
					}

					case Chunk::ChunkType::COOKIE_ACK:
					{
						chunk = CookieAckChunk::ParseStrict(ptr, chunkLength + padding, chunkLength, padding);

						break;
					}

					case Chunk::ChunkType::SHUTDOWN_COMPLETE:
					{
						chunk =
						  ShutdownCompleteChunk::ParseStrict(ptr, chunkLength + padding, chunkLength, padding);

						break;
					}

					case Chunk::ChunkType::FORWARD_TSN:
					{
						chunk = ForwardTsnChunk::ParseStrict(ptr, chunkLength + padding, chunkLength, padding);

						break;
					}

					case Chunk::ChunkType::RE_CONFIG:
					{
						chunk = ReConfigChunk::ParseStrict(ptr, chunkLength + padding, chunkLength, padding);

						break;
					}

					case Chunk::ChunkType::I_DATA:
					{
						chunk = IDataChunk::ParseStrict(ptr, chunkLength + padding, chunkLength, padding);

						break;
					}

					case Chunk::ChunkType::I_FORWARD_TSN:
					{
						chunk = IForwardTsnChunk::ParseStrict(ptr, chunkLength + padding, chunkLength, padding);

						break;
					}

					default:
					{
						chunk = UnknownChunk::ParseStrict(ptr, chunkLength + padding, chunkLength, padding);
					}
				}

				if (!chunk)
				{
					delete packet;

					return nullptr;
				}

				packet->chunks.push_back(chunk);

				ptr += chunk->GetLength();
			}

			const size_t computedLength = ptr - buffer;

			// Ensure computed length matches the total given buffer length.
			if (computedLength != bufferLength)
			{
				MS_WARN_TAG(
				  sctp,
				  "computed length (%zu bytes) != buffer length (%zu bytes)",
				  computedLength,
				  bufferLength);

				delete packet;

				return nullptr;
			}

			// It's mandatory to call SetLength() once we are done and we know the
			// exact length of the packet.
			packet->SetLength(computedLength);

			return packet;
		}

		Packet* Packet::Factory(uint8_t* buffer, size_t bufferLength)
		{
			MS_TRACE();

			const size_t computedLength = Packet::CommonHeaderLength;

			// No space for common header.
			if (bufferLength < computedLength)
			{
				MS_THROW_TYPE_ERROR("no space for common header");
			}

			auto* const packet = new Packet(buffer, bufferLength);

			// Must initialize extra fields in the header.
			packet->SetSourcePort(0);
			packet->SetDestinationPort(0);
			packet->SetVerificationTag(0);
			packet->SetChecksum(0);

			// No need to invoke `SetLength()` since constructor invoked it with
			// minimum packet length.

			return packet;
		}

		size_t Packet::ComputeLengthFor(size_t chunksLength)
		{
			MS_TRACE();

			// The chunks go right after the common header, and each one is already
			// padded to 4 bytes.
			return Packet::CommonHeaderLength + chunksLength;
		}

		/* Instance methods. */

		Packet::Packet(uint8_t* buffer, size_t bufferLength) : Serializable(buffer, bufferLength)
		{
			MS_TRACE();

			SetLength(Packet::CommonHeaderLength);
		}

		Packet::~Packet()
		{
			MS_TRACE();

			for (const auto* chunk : this->chunks)
			{
				delete chunk;
			}
		}

		void Packet::Dump(int indentation) const
		{
			MS_TRACE();

			MS_DUMP_CLEAN(indentation, "<SCTP::Packet>");
			MS_DUMP_CLEAN(indentation, "  length: %zu (buffer length: %zu)", GetLength(), GetBufferLength());
			MS_DUMP_CLEAN(indentation, "  source port: %" PRIu16, GetSourcePort());
			MS_DUMP_CLEAN(indentation, "  destination port: %" PRIu16, GetDestinationPort());
			MS_DUMP_CLEAN(indentation, "  verification tag: %" PRIu32, GetVerificationTag());
			MS_DUMP_CLEAN(indentation, "  checksum: %" PRIu32, GetChecksum());
			MS_DUMP_CLEAN(indentation, "  chunks count: %zu", GetChunksCount());
			MS_DUMP_CLEAN(
			  indentation, "  needs consolidation of chunks: %s", NeedsConsolidation() ? "yes" : "no");
			for (const auto* chunk : this->chunks)
			{
				chunk->Dump(indentation + 1);
			}
			MS_DUMP_CLEAN(indentation, "</SCTP::Packet>");
		}

		void Packet::Serialize(uint8_t* buffer, size_t bufferLength)
		{
			MS_TRACE();

			const auto* const previousBuffer = GetBuffer();

			// Invoke the parent method to copy the whole buffer.
			Serializable::Serialize(buffer, bufferLength);

			for (auto* chunk : this->chunks)
			{
				const size_t offset = chunk->GetBuffer() - previousBuffer;

				chunk->SoftSerialize(buffer + offset);
			}
		}

		Packet* Packet::Clone(uint8_t* buffer, size_t bufferLength) const
		{
			MS_TRACE();

			auto* const clonedPacket = new Packet(buffer, bufferLength);

			Serializable::CloneInto(clonedPacket);

			// Soft clone packet chunks into the given cloned packet.
			for (const auto* chunk : this->chunks)
			{
				const size_t offset = chunk->GetBuffer() - GetBuffer();

				auto* const softClonedChunk = chunk->SoftClone(buffer + offset);

				clonedPacket->chunks.push_back(softClonedChunk);
			}

			return clonedPacket;
		}

		void Packet::SetSourcePort(uint16_t sourcePort)
		{
			MS_TRACE();

			GetHeaderPointer()->sourcePort = htons(sourcePort);
		}

		void Packet::SetDestinationPort(uint16_t destinationPort)
		{
			MS_TRACE();

			GetHeaderPointer()->destinationPort = htons(destinationPort);
		}

		void Packet::SetVerificationTag(uint32_t verificationTag)
		{
			MS_TRACE();

			GetHeaderPointer()->verificationTag = htonl(verificationTag);
		}

		void Packet::SetChecksum(uint32_t checksum)
		{
			MS_TRACE();

			GetHeaderPointer()->checksum = htonl(checksum);
		}

		void Packet::AddChunk(const Chunk* chunk)
		{
			MS_TRACE();

			AssertDoesNotNeedConsolidation();

			const size_t previousLength = GetLength();

			// Update Serializable length.
			// NOTE: It may throw.
			SetLength(previousLength + chunk->GetLength());

			Chunk* clonedChunk{ nullptr };

			try
			{
				// Let's append the chunk at the end of existing chunks.
				// NOTE: It may throw if the given chunk needs consolidation or if its
				// buffer shares memory with the position where it would be cloned.
				clonedChunk =
				  chunk->Clone(const_cast<uint8_t*>(GetBuffer()) + previousLength, chunk->GetLength());
			}
			catch (const MediaSoupError&)
			{
				// Rollback.
				SetLength(previousLength);

				throw;
			}

			// Add the chunk to the list.
			this->chunks.push_back(clonedChunk);
		}

		void Packet::WriteCRC32cChecksum()
		{
			MS_TRACE();

			SetChecksum(0);

			const auto crc32c = Utils::Crypto::GetCRC32c(GetBuffer(), GetLength());

			SetChecksum(crc32c);
		}

		bool Packet::ValidateCRC32cChecksum() const
		{
			MS_TRACE();

			const auto crc32c = GetChecksum();

			// NOTE: Cannot use `SetChecksum()` because this is a `const` method.
			GetHeaderPointer()->checksum = 0;

			const auto computedCrc32c = Utils::Crypto::GetCRC32c(GetBuffer(), GetLength());

			GetHeaderPointer()->checksum = htonl(crc32c);

			return computedCrc32c == crc32c;
		}

		void Packet::HandleInPlaceChunk(Chunk* chunk)
		{
			MS_TRACE();

			SetNeedsConsolidation(true);

			// When the application completes the chunk it must call
			// `chunk->Consolidate()` or `chunk->Discard()` and that will trigger
			// this event.
			chunk->SetBuildInPlaceListener(
			  [this, chunk](bool consolidate) -> void
			  {
				  if (!consolidate)
				  {
					  SetNeedsConsolidation(false);

					  delete chunk;

					  return;
				  }

				  try
				  {
					  // Fix buffer length assigned to the chunk.
					  chunk->SetBufferLength(chunk->GetLength());

					  // Update packet length.
					  // NOTE: This will throw if there is no enough space in the packet
					  // buffer.
					  SetLength(GetLength() + chunk->GetLength());

					  // Add the chunk to the list.
					  this->chunks.push_back(chunk);

					  SetNeedsConsolidation(false);
				  }
				  catch (const MediaSoupError&)
				  {
					  SetNeedsConsolidation(false);

					  throw;
				  }
			  });
		}
	} // namespace SCTP
} // namespace RTC
