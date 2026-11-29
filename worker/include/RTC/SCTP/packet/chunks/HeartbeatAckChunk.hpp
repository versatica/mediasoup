#ifndef MS_RTC_SCTP_HEARTBEAT_ACK_CHUNK_HPP
#define MS_RTC_SCTP_HEARTBEAT_ACK_CHUNK_HPP

#include "common.hpp"
#include "RTC/SCTP/packet/Chunk.hpp"

namespace RTC
{
	namespace SCTP
	{
		/**
		 * SCTP Heartbeat Acknowledgement Chunk (HEARTBEAT-ACK) (5)
		 *
		 * @see RFC 9260.
		 *
		 *  0                   1                   2                   3
		 *  0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 * |   Type = 5    |  Chunk Flags  |     Heartbeat Ack Length      |
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 * \                                                               \
		 * /          Heartbeat Information TLV (Variable-Length)          /
		 * \                                                               \
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 *
		 * - Chunk type (8 bits): 5.
		 * - Flags (8 bits): All set to 0.
		 * - Length (16 bits).
		 * - Heartbeat Information (variable length).
		 *
		 * Mandatory variable-length Parameters:
		 * - Heartbeat Info (1), mandatory.
		 */

		class HeartbeatAckChunk : public Chunk
		{
			// We need that `Packet` calls protected and private methods in this class.
			friend class Packet;

		public:
			/**
			 * Parse a `HeartbeatAckChunk`.
			 *
			 * @remarks
			 * - `bufferLength` may exceed the exact length of the chunk.
			 */
			static HeartbeatAckChunk* Parse(const uint8_t* buffer, size_t bufferLength);

			/**
			 * Create a `HeartbeatAckChunk`.
			 *
			 * @remarks
			 * - `bufferLength` could be greater than the chunk real length.
			 */
			static HeartbeatAckChunk* Factory(uint8_t* buffer, size_t bufferLength);

			/**
			 * Length (in bytes) of a `HeartbeatAckChunk` carrying the given
			 * parameters.
			 *
			 * @param parametersLength - Sum of the lengths of the parameters the chunk
			 *   will carry, padding included.
			 */
			static size_t ComputeLengthFor(size_t parametersLength);

		private:
			/**
			 * Parse a `HeartbeatAckChunk`.
			 *
			 * @remarks
			 * - To be used only by `Packet::Parse()`.
			 */
			static HeartbeatAckChunk* ParseStrict(
			  const uint8_t* buffer, size_t bufferLength, uint16_t chunkLength, uint8_t padding);

		private:
			/**
			 * Only used by `Parse()`, `ParseStrict()` and `Factory()` static methods.
			 */
			HeartbeatAckChunk(uint8_t* buffer, size_t bufferLength);

		public:
			~HeartbeatAckChunk() override;

			void Dump(int indentation = 0) const final;

			HeartbeatAckChunk* Clone(uint8_t* buffer, size_t bufferLength) const final;

			bool CanHaveParameters() const final
			{
				return true;
			}

			bool CanHaveErrorCauses() const final
			{
				return false;
			}

		protected:
			HeartbeatAckChunk* SoftClone(const uint8_t* buffer) const final;
		};
	} // namespace SCTP
} // namespace RTC

#endif
