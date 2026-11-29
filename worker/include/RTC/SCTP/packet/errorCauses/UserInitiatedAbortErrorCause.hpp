#ifndef MS_RTC_SCTP_USER_INITIATED_ABORT_ERROR_CAUSE_HPP
#define MS_RTC_SCTP_USER_INITIATED_ABORT_ERROR_CAUSE_HPP

#include "common.hpp"
#include "RTC/SCTP/packet/ErrorCause.hpp"
#include <string>
#include <string_view>

namespace RTC
{
	namespace SCTP
	{
		/**
		 * SCTP User-Initiated Abort Error Cause (USER-INITIATED-ABORT) (12)
		 *
		 * @see RFC 9260.
		 *
		 *  0                   1                   2                   3
		 *  0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 * |        Cause Code = 12        |         Cause Length          |
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 * /                   Upper Layer Abort Reason                    /
		 * \                                                               \
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 */

		class UserInitiatedAbortErrorCause : public ErrorCause
		{
			// We need that `Chunk` calls protected and private methods in this class.
			friend class Chunk;

		public:
			/**
			 * Parse a `UserInitiatedAbortErrorCause`.
			 *
			 * @remarks
			 * - `bufferLength` may exceed the exact length of the error cause.
			 */
			static UserInitiatedAbortErrorCause* Parse(const uint8_t* buffer, size_t bufferLength);

			/**
			 * Create a `UserInitiatedAbortErrorCause`.
			 *
			 * @remarks
			 * - `bufferLength` could be greater than the error cause real length.
			 */
			static UserInitiatedAbortErrorCause* Factory(uint8_t* buffer, size_t bufferLength);

		private:
			/**
			 * Parse a `UserInitiatedAbortErrorCause`.
			 *
			 * @remarks
			 * - To be used only by `Chunk::ParseErrorCauses()`.
			 */
			static UserInitiatedAbortErrorCause* ParseStrict(
			  const uint8_t* buffer, size_t bufferLength, uint16_t causeLength, uint8_t padding);

		private:
			/**
			 * Only used by `Parse()`, `ParseStrict()` and `Factory()` static methods.
			 */
			UserInitiatedAbortErrorCause(uint8_t* buffer, size_t bufferLength);

		public:
			~UserInitiatedAbortErrorCause() override;

			void Dump(int indentation = 0) const final;

			UserInitiatedAbortErrorCause* Clone(uint8_t* buffer, size_t bufferLength) const final;

			bool HasUpperLayerAbortReason() const
			{
				return HasVariableLengthValue();
			}

			std::string_view GetUpperLayerAbortReason() const
			{
				const auto* const value = GetVariableLengthValue();

				if (!value)
				{
					return {};
				}

				return { reinterpret_cast<const char*>(value), GetVariableLengthValueLength() };
			}

			/**
			 * @param reason - Upper layer abort reason to copy into the error cause.
			 *
			 * @remarks
			 * - The maximum length of `reason` is 65531, that is, 65535 (the maximum
			 *   value of the 16 bits Length field) minus
			 *   `ErrorCause::ErrorCauseHeaderLength`.
			 * - Throws `MediaSoupError` if `reason` is longer than that or if the
			 *   buffer has no room for it, and leaves the error cause untouched.
			 */
			void SetUpperLayerAbortReason(const std::string_view& reason);

		protected:
			UserInitiatedAbortErrorCause* SoftClone(const uint8_t* buffer) const final;

		private:
			std::string ContentToString() const final;
		};
	} // namespace SCTP
} // namespace RTC

#endif
