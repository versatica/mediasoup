#define MS_CLASS "RTC::SCTP::ReconfigurationResponseParameter"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/SCTP/packet/parameters/ReconfigurationResponseParameter.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"

namespace RTC
{
	namespace SCTP
	{
		/* Static. */

		// NOLINTNEXTLINE(bugprone-throwing-static-initialization)
		static const std::string UnknownResult{ "UNKNOWN" };

		/* Class variables. */

		const ankerl::unordered_dense::map<ReconfigurationResponseParameter::Result, std::string>
		  // NOLINTNEXTLINE(bugprone-throwing-static-initialization)
		  ReconfigurationResponseParameter::Result2String = {
			  { ReconfigurationResponseParameter::Result::SUCCESS_NOTHING_TO_DO,             "SUCCESS_NOTHING_TO_DO" },
			  { ReconfigurationResponseParameter::Result::SUCCESS_PERFORMED,                 "SUCCESS_PERFORMED"     },
			  { ReconfigurationResponseParameter::Result::DENIED,                            "DENIED"                },
			  { ReconfigurationResponseParameter::Result::ERROR_WRONG_SSN,                   "ERROR_WRONG_SSN"       },
			  { ReconfigurationResponseParameter::Result::ERROR_REQUEST_ALREADY_IN_PROGRESS,
				 "ERROR_REQUEST_ALREADY_IN_PROGRESS"                                                                   },
			  { ReconfigurationResponseParameter::Result::ERROR_BAD_SEQUENCE_NUMBER,
				 "ERROR_BAD_SEQUENCE_NUMBER"                                                                           },
			  { ReconfigurationResponseParameter::Result::IN_PROGRESS,                       "IN_PROGRESS"           }
		};

		/* Class methods. */

		ReconfigurationResponseParameter* ReconfigurationResponseParameter::Parse(
		  const uint8_t* buffer, size_t bufferLength)
		{
			MS_TRACE();

			Parameter::ParameterType parameterType;
			uint16_t parameterLength;
			uint8_t padding;

			if (!Parameter::IsParameter(buffer, bufferLength, parameterType, parameterLength, padding))
			{
				return nullptr;
			}

			if (parameterType != Parameter::ParameterType::RECONFIGURATION_RESPONSE)
			{
				MS_WARN_DEV("invalid parameter type");

				return nullptr;
			}

			return ReconfigurationResponseParameter::ParseStrict(
			  buffer, bufferLength, parameterLength, padding);
		}

		ReconfigurationResponseParameter* ReconfigurationResponseParameter::Factory(
		  uint8_t* buffer, size_t bufferLength)
		{
			MS_TRACE();

			if (bufferLength < ReconfigurationResponseParameter::ReconfigurationResponseParameterHeaderLength)
			{
				MS_THROW_TYPE_ERROR("buffer too small");
			}

			auto* const parameter = new ReconfigurationResponseParameter(buffer, bufferLength);

			parameter->InitializeHeader(
			  Parameter::ParameterType::RECONFIGURATION_RESPONSE,
			  ReconfigurationResponseParameter::ReconfigurationResponseParameterHeaderLength);

			// Must also initialize extra fields in the header.
			parameter->SetReconfigurationResponseSequenceNumber(0);
			parameter->SetResult(static_cast<Result>(0));

			// No need to invoke `SetLength()` since parent constructor invoked it.

			return parameter;
		}

		const std::string& ReconfigurationResponseParameter::ResultToString(
		  ReconfigurationResponseParameter::Result result)
		{
			MS_TRACE();

			const auto it = ReconfigurationResponseParameter::Result2String.find(result);

			if (it == ReconfigurationResponseParameter::Result2String.end())
			{
				return UnknownResult;
			}

			const std::string& resultString = it->second;

			return resultString;
		}

		ReconfigurationResponseParameter* ReconfigurationResponseParameter::ParseStrict(
		  const uint8_t* buffer, size_t bufferLength, uint16_t parameterLength, uint8_t padding)
		{
			MS_TRACE();

			if (
			  parameterLength !=
			    ReconfigurationResponseParameter::ReconfigurationResponseParameterHeaderLength &&
			  parameterLength !=
			    ReconfigurationResponseParameter::ReconfigurationResponseParameterHeaderLengthWithOptionalFields)
			{
				MS_WARN_TAG(
				  sctp,
				  "ReconfigurationResponseParameter length field must be %zu or %zu",
				  ReconfigurationResponseParameter::ReconfigurationResponseParameterHeaderLength,
				  ReconfigurationResponseParameter::ReconfigurationResponseParameterHeaderLengthWithOptionalFields);

				return nullptr;
			}

			auto* const parameter =
			  new ReconfigurationResponseParameter(const_cast<uint8_t*>(buffer), bufferLength);

			// Must always invoke `SetLength()` after constructing a `Serializable`
			// with not fixed length.
			parameter->SetLength(parameterLength + padding);

			return parameter;
		}

		/* Instance methods. */

		ReconfigurationResponseParameter::ReconfigurationResponseParameter(uint8_t* buffer, size_t bufferLength)
		  : Parameter(buffer, bufferLength)
		{
			MS_TRACE();

			SetLength(ReconfigurationResponseParameter::ReconfigurationResponseParameterHeaderLength);
		}

		ReconfigurationResponseParameter::~ReconfigurationResponseParameter()
		{
			MS_TRACE();
		}

		void ReconfigurationResponseParameter::Dump(int indentation) const
		{
			MS_TRACE();

			MS_DUMP_CLEAN(indentation, "<SCTP::ReconfigurationResponseParameter>");
			DumpCommon(indentation);
			MS_DUMP_CLEAN(
			  indentation,
			  "  re-configuration response sequence number: %" PRIu32,
			  GetReconfigurationResponseSequenceNumber());
			MS_DUMP_CLEAN(
			  indentation,
			  "  result: %" PRIu32 " (%s)",
			  static_cast<uint32_t>(GetResult()),
			  ReconfigurationResponseParameter::ResultToString(GetResult()).c_str());
			MS_DUMP_CLEAN(indentation, "  has next tsns: %s", HasNextTsns() ? "yes" : "no");
			if (HasNextTsns())
			{
				MS_DUMP_CLEAN(indentation, "  sender next tsn: %" PRIu32, GetSenderNextTsn());
				MS_DUMP_CLEAN(indentation, "  receiver next tsn: %" PRIu32, GetReceiverNextTsn());
			}
			MS_DUMP_CLEAN(indentation, "</SCTP::ReconfigurationResponseParameter>");
		}

		ReconfigurationResponseParameter* ReconfigurationResponseParameter::Clone(
		  uint8_t* buffer, size_t bufferLength) const
		{
			MS_TRACE();

			auto* const clonedParameter = new ReconfigurationResponseParameter(buffer, bufferLength);

			CloneInto(clonedParameter);

			return clonedParameter;
		}

		void ReconfigurationResponseParameter::SetReconfigurationResponseSequenceNumber(uint32_t value)
		{
			MS_TRACE();

			Utils::Byte::Set4Bytes(const_cast<uint8_t*>(GetBuffer()), 4, value);
		}

		void ReconfigurationResponseParameter::SetResult(Result result)
		{
			MS_TRACE();

			Utils::Byte::Set4Bytes(const_cast<uint8_t*>(GetBuffer()), 8, static_cast<uint32_t>(result));
		}

		void ReconfigurationResponseParameter::SetNextTsns(uint32_t senderNextTsn, uint32_t receiverNextTsn)
		{
			MS_TRACE();

			if (!HasNextTsns())
			{
				// This may throw.
				SetVariableLengthValueLength(
				  ReconfigurationResponseParameter::ReconfigurationResponseParameterHeaderLengthWithOptionalFields -
				  ReconfigurationResponseParameter::ReconfigurationResponseParameterHeaderLength);
			}

			Utils::Byte::Set4Bytes(const_cast<uint8_t*>(GetBuffer()), 12, senderNextTsn);
			Utils::Byte::Set4Bytes(const_cast<uint8_t*>(GetBuffer()), 16, receiverNextTsn);
		}

		ReconfigurationResponseParameter* ReconfigurationResponseParameter::SoftClone(
		  const uint8_t* buffer) const
		{
			MS_TRACE();

			auto* const softClonedParameter =
			  new ReconfigurationResponseParameter(const_cast<uint8_t*>(buffer), GetLength());

			SoftCloneInto(softClonedParameter);

			return softClonedParameter;
		}
	} // namespace SCTP
} // namespace RTC
