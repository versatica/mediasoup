#ifndef MS_RTC_SCTP_COOKIE_ECHO_CHUNK_HPP
#define MS_RTC_SCTP_COOKIE_ECHO_CHUNK_HPP

#include "common.hpp"
#include "RTC/SCTP/packet/Chunk.hpp"

namespace RTC
{
	namespace SCTP
	{
		/**
		 * SCTP Cookie Echo Chunk (COOKIE-ECHO) (10).
		 *
		 * @see RFC 9260.
		 *
		 *  0                   1                   2                   3
		 *  0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 * |   Type = 10   |  Chunk Flags  |            Length             |
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 * /                            Cookie                             /
		 * \                                                               \
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 *
		 * - Chunk type (8 bits): 10.
		 * - Flags (8 bits): All set to 0.
		 * - Length (16 bits).
		 * - Cookie (variable length).
		 */

		class CookieEchoChunk : public Chunk
		{
			// We need that `Packet` calls protected and private methods in this class.
			friend class Packet;

		public:
			/**
			 * Parse a `CookieEchoChunk`.
			 *
			 * @remarks
			 * - `bufferLength` may exceed the exact length of the chunk.
			 */
			static CookieEchoChunk* Parse(const uint8_t* buffer, size_t bufferLength);

			/**
			 * Create a `CookieEchoChunk`.
			 *
			 * @remarks
			 * - `bufferLength` could be greater than the chunk real length.
			 */
			static CookieEchoChunk* Factory(uint8_t* buffer, size_t bufferLength);

			/**
			 * Length (in bytes) of a `CookieEchoChunk` carrying a cookie of the
			 * given length, padding included.
			 */
			static size_t ComputeLengthFor(size_t cookieLength);

		private:
			/**
			 * Parse a `CookieEchoChunk`.
			 *
			 * @remarks
			 * - To be used only by `Packet::Parse()`.
			 */
			static CookieEchoChunk* ParseStrict(
			  const uint8_t* buffer, size_t bufferLength, uint16_t chunkLength, uint8_t padding);

		private:
			/**
			 * Only used by `Parse()`, `ParseStrict()` and `Factory()` static methods.
			 */
			CookieEchoChunk(uint8_t* buffer, size_t bufferLength);

		public:
			~CookieEchoChunk() override;

			void Dump(int indentation = 0) const final;

			CookieEchoChunk* Clone(uint8_t* buffer, size_t bufferLength) const final;

			bool CanHaveParameters() const final
			{
				return false;
			}

			bool CanHaveErrorCauses() const final
			{
				return false;
			}

			bool HasCookie() const
			{
				return HasVariableLengthValue();
			}

			const uint8_t* GetCookie() const
			{
				return GetVariableLengthValue();
			}

			uint16_t GetCookieLength() const
			{
				return GetVariableLengthValueLength();
			}

			/**
			 * @param cookie - Cookie to copy into the chunk.
			 * @param cookieLength - Length of the cookie.
			 *
			 * @remarks
			 * - The maximum `cookieLength` is 65531, that is, 65535 (the maximum
			 *   value of the 16 bits Length field) minus `Chunk::ChunkHeaderLength`.
			 * - Throws `MediaSoupError` if `cookieLength` is bigger than that or if
			 *   the buffer has no room for it, and leaves the chunk untouched.
			 */
			void SetCookie(const uint8_t* cookie, size_t cookieLength);

		protected:
			CookieEchoChunk* SoftClone(const uint8_t* buffer) const final;
		};
	} // namespace SCTP
} // namespace RTC

#endif
