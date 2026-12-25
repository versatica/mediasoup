#ifndef MS_RTC_SCTP_ERROR_CAUSE_HPP
#define MS_RTC_SCTP_ERROR_CAUSE_HPP

#include "common.hpp"
#include "RTC/SCTP/packet/TLV.hpp"
#include <string>
#include <string_view>

namespace RTC
{
	namespace SCTP
	{
		/**
		 * SCTP Error Cause.
		 *
		 * @see RFC 9260.
		 *
		 *  0                   1                   2                   3
		 *  0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 * |          Cause Code           |         Cause Length          |
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 * /                  Cause-Specific Information                   /
		 * \                                                               \
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 *
		 * - Cause Code (16 bits).
		 * - Cause length (16 bits): Set to the size of the error cause in bytes,
		 *   including the Cause Code, Cause length, and Cause-Specific Information
		 *   fields (padding excluded).
		 * - Cause-Specific Information (variable length): This field carries the
		 *   details of the error condition.
		 * - Padding: Bytes of padding to make the error cause total length be
		 *   multiple of 4 bytes.
		 */

		// Forward declaration.
		class Chunk;

		class ErrorCause : public TLV
		{
			// We need that Chunk calls protected and private methods in this class.
			friend class Chunk;

		public:
			static constexpr size_t ErrorCauseHeaderLength{ 4 };

		public:
			/**
			 * Error Cause Code.
			 *
			 * @remarks
			 * - This field MUST be 2 bytes long.
			 */
			// NOLINTNEXTLINE(performance-enum-size)
			enum class ErrorCauseCode : uint16_t
			{
				INVALID_STREAM_IDENTIFIER                    = 0x0001,
				MISSING_MANDATORY_PARAMETER                  = 0x0002,
				STALE_COOKIE                                 = 0x0003,
				OUT_OF_RESOURCE                              = 0x0004,
				UNRESOLVABLE_ADDRESS                         = 0x0005,
				UNRECOGNIZED_CHUNK_TYPE                      = 0x0006,
				INVALID_MANDATORY_PARAMETER                  = 0x0007,
				UNRECOGNIZED_PARAMETERS                      = 0x0008,
				NO_USER_DATA                                 = 0x0009,
				COOKIE_RECEIVED_WHILE_SHUTTING_DOWN          = 0x000A,
				RESTART_OF_AN_ASSOCIATION_WITH_NEW_ADDRESSES = 0x000B,
				USER_INITIATED_ABORT                         = 0x000C,
				PROTOCOL_VIOLATION                           = 0x000D
			};

			/**
			 * Struct of an SCTP Error Cause Header.
			 *
			 * @remarks
			 * - This struct is guaranteed to be aligned to 2 bytes.
			 */
			struct ErrorCauseHeader
			{
				ErrorCauseCode code;
				/**
				 * The value of the error cause length field, which represents the
				 * total length of the error cause in bytes, including the Cause Code,
				 * Cause length and Cause-Specific Information fields. So if the
				 * Cause-Specific Information field is zero-length, the length field
				 * must be 4. The Cause length field does not count any padding.
				 */
				uint16_t length;
			};

		public:
			static constexpr std::string_view ErrorCauseCodeToString(ErrorCauseCode causeCode)
			{
				switch (causeCode)
				{
					case ErrorCauseCode::INVALID_STREAM_IDENTIFIER:
					{
						return "INVALID-STREAM-IDENTIFIER";
					}

					case ErrorCauseCode::MISSING_MANDATORY_PARAMETER:
					{
						return "MISSING-MANDATORY-PARAMETER";
					}

					case ErrorCauseCode::STALE_COOKIE:
					{
						return "STALE-COOKIE";
					}

					case ErrorCauseCode::OUT_OF_RESOURCE:
					{
						return "OUT-OF-RESOURCE";
					}

					case ErrorCauseCode::UNRESOLVABLE_ADDRESS:
					{
						return "UNRESOLVABLE-ADDRESS";
					}

					case ErrorCauseCode::UNRECOGNIZED_CHUNK_TYPE:
					{
						return "UNRECOGNIZED-CHUNK-TYPE";
					}

					case ErrorCauseCode::INVALID_MANDATORY_PARAMETER:
					{
						return "INVALID-MANDATORY-PARAMETER";
					}

					case ErrorCauseCode::UNRECOGNIZED_PARAMETERS:
					{
						return "UNRECOGNIZED-PARAMETERS";
					}

					case ErrorCauseCode::NO_USER_DATA:
					{
						return "NO-USER-DATA";
					}

					case ErrorCauseCode::COOKIE_RECEIVED_WHILE_SHUTTING_DOWN:
					{
						return "COOKIE-RECEIVED-WHILE-SHUTTING-DOWN";
					}

					case ErrorCauseCode::RESTART_OF_AN_ASSOCIATION_WITH_NEW_ADDRESSES:
					{
						return "RESTART-OF-AN-ASSOCIATION-WITH-NEW-ADDRESSES";
					}

					case ErrorCauseCode::USER_INITIATED_ABORT:
					{
						return "USER-INITIATED-ABORT";
					}

					case ErrorCauseCode::PROTOCOL_VIOLATION:
					{
						return "PROTOCOL-VIOLATION";
					}

					default:
					{
						return "UNKNOWN";
					}
				}
			}

		protected:
			/**
			 * Whether given buffer could be a valid error cause.
			 *
			 * @param buffer
			 * @param bufferLength - Can be greater than real error cause length.
			 * @param causeCode - If given buffer is a valid error cause then
			 *   `causeCode` is rewritten to parsed `ErrorCauseCode`.
			 * @param causeLength - If given buffer is a valid error cause then
			 *   `causeLength` is rewritten to the value of the Cause length field.
			 * @param padding - If given buffer is a valid error cause then `padding`
			 *   is rewritten to the number of padding bytes in the error cause (only
			 *   the necessary ones to make total length multiple of 4).
			 */
			static bool IsErrorCause(
			  const uint8_t* buffer,
			  size_t bufferLength,
			  ErrorCauseCode& causeCode,
			  uint16_t& causeLength,
			  uint8_t& padding);

		protected:
			/**
			 * Constructor is protected because we only want to create `ErrorCause`
			 * instances via `Parse()` and `Factory()` in subclasses.
			 */
			ErrorCause(uint8_t* buffer, size_t bufferLength);

		public:
			~ErrorCause() override;

			/**
			 * Must be overridden by each subclass.
			 */
			void Dump(int indentation = 0) const override = 0;

			/**
			 * Must be overridden by each subclass.
			 */
			ErrorCause* Clone(uint8_t* buffer, size_t bufferLength) const override = 0;

			virtual ErrorCauseCode GetCode() const final
			{
				// NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
				return static_cast<ErrorCauseCode>(ntohs(static_cast<uint16_t>(GetHeaderPointer()->code)));
			}

			/**
			 * False by default. `UnknownErrorCause` class overrides this method to
			 * return true instead.
			 */
			virtual bool HasUnknownCode() const
			{
				return false;
			}

			virtual std::string ToString() const final
			{
				// Get the custom content from the subclass.
				const auto contentToString = ContentToString();

				if (!contentToString.empty())
				{
					return std::string(ErrorCause::ErrorCauseCodeToString(GetCode())) + " (" +
					       std::to_string(static_cast<uint16_t>(GetCode())) + ") " + contentToString;
				}
				else
				{
					return std::string(ErrorCause::ErrorCauseCodeToString(GetCode())) + " (" +
					       std::to_string(static_cast<uint16_t>(GetCode())) + ")";
				}
			}

		protected:
			/**
			 * Subclasses must invoke this method within their `Dump()` method.
			 */
			void DumpCommon(int indentation) const final;

			virtual void SoftSerialize(const uint8_t* buffer) final;

			virtual ErrorCause* SoftClone(const uint8_t* buffer) const = 0;

			virtual void SoftCloneInto(ErrorCause* errorCause) const final;

			virtual void InitializeHeader(ErrorCauseCode causeCode, uint16_t length) final;

			/**
			 * Error Cause subclasses with header bigger than default one (4 bytes)
			 * must override this method and return their header length (excluding
			 * variable-length field considered "value").
			 */
			size_t GetHeaderLength() const override
			{
				return ErrorCause::ErrorCauseHeaderLength;
			}

		private:
			/**
			 * @remarks
			 * - Return ErrorCauseHeader* instead of const ErrorCauseHeader* since
			 *   we may want to modify its fields.
			 */
			virtual ErrorCauseHeader* GetHeaderPointer() const final
			{
				return reinterpret_cast<ErrorCauseHeader*>(const_cast<uint8_t*>(GetBuffer()));
			}

			virtual void SetCode(ErrorCauseCode causeCode) final
			{
				GetHeaderPointer()->code =
				  static_cast<ErrorCauseCode>(htons(static_cast<uint16_t>(causeCode)));
			}

			/**
			 * Subclasses can override this method.
			 */
			virtual std::string ContentToString() const
			{
				return "";
			}
		};
	} // namespace SCTP
} // namespace RTC

#endif
