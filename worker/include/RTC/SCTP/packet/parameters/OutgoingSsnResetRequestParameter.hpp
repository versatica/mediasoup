#ifndef MS_RTC_SCTP_OUTGOING_SSN_RESET_REQUEST_PARAMETER_HPP
#define MS_RTC_SCTP_OUTGOING_SSN_RESET_REQUEST_PARAMETER_HPP

#include "common.hpp"
#include "RTC/SCTP/packet/Parameter.hpp"
#include "Utils.hpp"
#include <vector>

namespace RTC
{
	namespace SCTP
	{
		/**
		 * SCTP Outgoing SSN Reset Request Parameter (OUTGOING-SSN-RESET-REQUEST)
		 * (13).
		 *
		 * @see RFC 6525.
		 *
		 *  0                   1                   2                   3
		 *  0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 * |     Parameter Type = 13       | Parameter Length = 16 + 2 * N |
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 * |           Re-configuration Request Sequence Number            |
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 * |           Re-configuration Response Sequence Number           |
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 * |                Sender's Last Assigned TSN                     |
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 * |  Stream Number 1 (optional)   |    Stream Number 2 (optional) |
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 * /                            ......                             /
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 * |  Stream Number N-1 (optional) |    Stream Number N (optional) |
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 */

		class OutgoingSsnResetRequestParameter : public Parameter
		{
			// We need that `Chunk` calls protected and private methods in this class.
			friend class Chunk;

		public:
			static constexpr size_t OutgoingSsnResetRequestParameterHeaderLength{ 16 };

		public:
			/**
			 * Parse an `OutgoingSsnResetRequestParameter`.
			 *
			 * @remarks
			 * - `bufferLength` may exceed the exact length of the parameter.
			 */
			static OutgoingSsnResetRequestParameter* Parse(const uint8_t* buffer, size_t bufferLength);

			/**
			 * Create an `OutgoingSsnResetRequestParameter`.
			 *
			 * @remarks
			 * - `bufferLength` could be greater than the parameter real length.
			 */
			static OutgoingSsnResetRequestParameter* Factory(uint8_t* buffer, size_t bufferLength);

			/**
			 * Length (in bytes) of an `OutgoingSsnResetRequestParameter` with the
			 * given number of stream identifiers, padding included.
			 */
			static size_t ComputeLengthFor(size_t numStreamIds);

		private:
			/**
			 * Parse an `OutgoingSsnResetRequestParameter`.
			 *
			 * @remarks
			 * - To be used only by `Chunk::ParseParameters()`.
			 */
			static OutgoingSsnResetRequestParameter* ParseStrict(
			  const uint8_t* buffer, size_t bufferLength, uint16_t parameterLength, uint8_t padding);

		private:
			/**
			 * Only used by `Parse()`, `ParseStrict()` and `Factory()` static methods.
			 */
			OutgoingSsnResetRequestParameter(uint8_t* buffer, size_t bufferLength);

		public:
			~OutgoingSsnResetRequestParameter() override;

			void Dump(int indentation = 0) const final;

			OutgoingSsnResetRequestParameter* Clone(uint8_t* buffer, size_t bufferLength) const final;

			uint32_t GetReconfigurationRequestSequenceNumber() const
			{
				return Utils::Byte::Get4Bytes(GetBuffer(), 4);
			}

			void SetReconfigurationRequestSequenceNumber(uint32_t value);

			uint32_t GetReconfigurationResponseSequenceNumber() const
			{
				return Utils::Byte::Get4Bytes(GetBuffer(), 8);
			}

			void SetReconfigurationResponseSequenceNumber(uint32_t value);

			uint32_t GetSenderLastAssignedTsn() const
			{
				return Utils::Byte::Get4Bytes(GetBuffer(), 12);
			}

			void SetSenderLastAssignedTsn(uint32_t value);

			std::vector<uint16_t> GetStreamIds() const;

			void AddStreamId(uint16_t streamId);

		protected:
			OutgoingSsnResetRequestParameter* SoftClone(const uint8_t* buffer) const final;

			/**
			 * We need to override this method since this chunk has a variable-length
			 * value and the fixed header doesn't have default length.
			 */
			size_t GetHeaderLength() const final
			{
				return OutgoingSsnResetRequestParameter::OutgoingSsnResetRequestParameterHeaderLength;
			}

		private:
			uint16_t GetNumberOfStreams() const
			{
				return GetVariableLengthValueLength() / 2;
			}

			uint16_t GetStreamAt(uint16_t idx) const
			{
				return Utils::Byte::Get2Bytes(GetVariableLengthValuePointer(), (idx * 2));
			}
		};
	} // namespace SCTP
} // namespace RTC

#endif
