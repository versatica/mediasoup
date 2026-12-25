#ifndef MS_RTC_SCTP_ZERO_CHECKSUM_ACCEPTABLE_PARAMETER_HPP
#define MS_RTC_SCTP_ZERO_CHECKSUM_ACCEPTABLE_PARAMETER_HPP

#include "common.hpp"
#include "RTC/SCTP/packet/Parameter.hpp"
#include "Utils.hpp"
#include <string_view>

namespace RTC
{
	namespace SCTP
	{
		/**
		 * SCTP Zero Checksum Acceptable Parameter (ZERO-CHECKSUM-ACCEPTABLE)
		 * (32769).
		 *
		 * @see RFC 9653.
		 *
		 *  0                   1                   2                   3
		 *  0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 * |          Type = 0x8001        |          Length = 8           |
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 * |           Error Detection Method Identifier (EDMID)           |
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 */

		class ZeroChecksumAcceptableParameter : public Parameter
		{
			// We need that `Chunk` calls protected and private methods in this class.
			friend class Chunk;

		public:
			static constexpr size_t ZeroChecksumAcceptableParameterHeaderLength{ 8 };

		public:
			/**
			 * Zero Checksum Alternate Error Detection Method.
			 *
			 * @remarks
			 * - `TRUSTED_NETWORK` is not assigned by IANA. It's a mediasoup specific
			 *   method meant to be used between mediasoup endpoints only, when the
			 *   network path between them is trusted (such as localhost). Its value
			 *   is taken from the top of the range to minimize the chances of
			 *   colliding with a method assigned by IANA in the future.
			 */
			// NOLINTNEXTLINE(performance-enum-size)
			enum class AlternateErrorDetectionMethod : uint32_t
			{
				NONE            = 0x00000000,
				SCTP_OVER_DTLS  = 0x00000001,
				TRUSTED_NETWORK = 0xFFFFFFFE
			};

		public:
			/**
			 * Parse a `ZeroChecksumAcceptableParameter`.
			 *
			 * @remarks
			 * - `bufferLength` may exceed the exact length of the parameter.
			 */
			static ZeroChecksumAcceptableParameter* Parse(const uint8_t* buffer, size_t bufferLength);

			/**
			 * Create a `ZeroChecksumAcceptableParameter`.
			 *
			 * @remarks
			 * - `bufferLength` could be greater than the parameter real length.
			 */
			static ZeroChecksumAcceptableParameter* Factory(uint8_t* buffer, size_t bufferLength);

			static constexpr std::string_view AlternateErrorDetectionMethodToString(
			  AlternateErrorDetectionMethod alternateErrorDetectionMethod)
			{
				switch (alternateErrorDetectionMethod)
				{
					case AlternateErrorDetectionMethod::NONE:
					{
						return "NONE";
					}

					case AlternateErrorDetectionMethod::SCTP_OVER_DTLS:
					{
						return "SCTP_OVER_DTLS";
					}

					case AlternateErrorDetectionMethod::TRUSTED_NETWORK:
					{
						return "TRUSTED_NETWORK";
					}

					default:
					{
						return "UNKNOWN";
					}
				}
			}

		private:
			/**
			 * Parse a `ZeroChecksumAcceptableParameter`.
			 *
			 * @remarks
			 * - To be used only by `Chunk::ParseParameters()`.
			 */
			static ZeroChecksumAcceptableParameter* ParseStrict(
			  const uint8_t* buffer, size_t bufferLength, uint16_t parameterLength, uint8_t padding);

		private:
			/**
			 * Only used by `Parse()`, `ParseStrict()` and `Factory()` static methods.
			 */
			ZeroChecksumAcceptableParameter(uint8_t* buffer, size_t bufferLength);

		public:
			~ZeroChecksumAcceptableParameter() override;

			void Dump(int indentation = 0) const final;

			ZeroChecksumAcceptableParameter* Clone(uint8_t* buffer, size_t bufferLength) const final;

			AlternateErrorDetectionMethod GetAlternateErrorDetectionMethod() const
			{
				const auto method = Utils::Byte::Get4Bytes(GetBuffer(), 4);

				if (
				  method == static_cast<uint32_t>(AlternateErrorDetectionMethod::NONE) ||
				  method == static_cast<uint32_t>(AlternateErrorDetectionMethod::SCTP_OVER_DTLS) ||
				  method == static_cast<uint32_t>(AlternateErrorDetectionMethod::TRUSTED_NETWORK))
				{
					return static_cast<AlternateErrorDetectionMethod>(method);
				}
				else
				{
					return AlternateErrorDetectionMethod::NONE;
				}
			}

			void SetAlternateErrorDetectionMethod(AlternateErrorDetectionMethod alternateErrorDetectionMethod);

		protected:
			ZeroChecksumAcceptableParameter* SoftClone(const uint8_t* buffer) const final;

			/**
			 * We don't really need to override this method since this parameter
			 * doesn't have variable-length value (despite the fixed header doesn't
			 * have default length).
			 */
			size_t GetHeaderLength() const final
			{
				return ZeroChecksumAcceptableParameter::ZeroChecksumAcceptableParameterHeaderLength;
			}
		};
	} // namespace SCTP
} // namespace RTC

#endif
