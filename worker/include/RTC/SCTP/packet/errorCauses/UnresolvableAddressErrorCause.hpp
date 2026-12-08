#ifndef MS_RTC_SCTP_UNRESOLVABLE_ADDRESS_ERROR_CAUSE_HPP
#define MS_RTC_SCTP_UNRESOLVABLE_ADDRESS_ERROR_CAUSE_HPP

#include "common.hpp"
#include "RTC/SCTP/packet/ErrorCause.hpp"

namespace RTC
{
	namespace SCTP
	{
		/**
		 * SCTP Unresolvable Address Error Cause (UNRESOLVABLE-ADDRESS) (5)
		 *
		 * @see RFC 9260.
		 *
		 *  0                   1                   2                   3
		 *  0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 * |        Cause Code = 5         |         Cause Length          |
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 * /                     Unresolvable Address                      /
		 * \                                                               \
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 */

		class UnresolvableAddressErrorCause : public ErrorCause
		{
			// We need that `Chunk` calls protected and private methods in this class.
			friend class Chunk;

		public:
			/**
			 * Parse an `UnresolvableAddressErrorCause`.
			 *
			 * @remarks
			 * - `bufferLength` may exceed the exact length of the error cause.
			 */
			static UnresolvableAddressErrorCause* Parse(const uint8_t* buffer, size_t bufferLength);

			/**
			 * Create an `UnresolvableAddressErrorCause`.
			 *
			 * @remarks
			 * - `bufferLength` could be greater than the error cause real length.
			 */
			static UnresolvableAddressErrorCause* Factory(uint8_t* buffer, size_t bufferLength);

		private:
			/**
			 * Parse an `UnresolvableAddressErrorCause`.
			 *
			 * @remarks
			 * - To be used only by `Chunk::ParseErrorCauses()`.
			 */
			static UnresolvableAddressErrorCause* ParseStrict(
			  const uint8_t* buffer, size_t bufferLength, uint16_t causeLength, uint8_t padding);

		private:
			/**
			 * Only used by `Parse()`, `ParseStrict()` and `Factory()` static methods.
			 */
			UnresolvableAddressErrorCause(uint8_t* buffer, size_t bufferLength);

		public:
			~UnresolvableAddressErrorCause() override;

			void Dump(int indentation = 0) const final;

			UnresolvableAddressErrorCause* Clone(uint8_t* buffer, size_t bufferLength) const final;

			bool HasUnresolvableAddress() const
			{
				return HasVariableLengthValue();
			}

			const uint8_t* GetUnresolvableAddress() const
			{
				return GetVariableLengthValue();
			}

			uint16_t GetUnresolvableAddressLength() const
			{
				return GetVariableLengthValueLength();
			}

			void SetUnresolvableAddress(const uint8_t* address, uint16_t addressLength);

		protected:
			UnresolvableAddressErrorCause* SoftClone(const uint8_t* buffer) const final;
		};
	} // namespace SCTP
} // namespace RTC

#endif
