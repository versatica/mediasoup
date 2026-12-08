#define MS_CLASS "RTC::SCTP::SupportedAddressTypesParameter"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/SCTP/packet/parameters/SupportedAddressTypesParameter.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"

namespace RTC
{
	namespace SCTP
	{
		/* Class methods. */

		SupportedAddressTypesParameter* SupportedAddressTypesParameter::Parse(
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

			if (parameterType != Parameter::ParameterType::SUPPORTED_ADDRESS_TYPES)
			{
				MS_WARN_DEV("invalid parameter type");

				return nullptr;
			}

			return SupportedAddressTypesParameter::ParseStrict(
			  buffer, bufferLength, parameterLength, padding);
		}

		SupportedAddressTypesParameter* SupportedAddressTypesParameter::Factory(
		  uint8_t* buffer, size_t bufferLength)
		{
			MS_TRACE();

			if (bufferLength < Parameter::ParameterHeaderLength)
			{
				MS_THROW_TYPE_ERROR("buffer too small");
			}

			auto* const parameter = new SupportedAddressTypesParameter(buffer, bufferLength);

			parameter->InitializeHeader(
			  Parameter::ParameterType::SUPPORTED_ADDRESS_TYPES, Parameter::ParameterHeaderLength);

			// No need to invoke `SetLength()` since parent constructor invoked it.

			return parameter;
		}

		SupportedAddressTypesParameter* SupportedAddressTypesParameter::ParseStrict(
		  const uint8_t* buffer, size_t bufferLength, uint16_t parameterLength, uint8_t padding)
		{
			MS_TRACE();

			auto* const parameter =
			  new SupportedAddressTypesParameter(const_cast<uint8_t*>(buffer), bufferLength);

			// Here we must validate that length field is even.
			if (parameter->GetLengthField() % 2 != 0)
			{
				MS_WARN_TAG(sctp, "wrong length value (not even)");

				delete parameter;

				return nullptr;
			}

			// Must always invoke `SetLength()` after constructing a `Serializable`
			// with not fixed length.
			parameter->SetLength(parameterLength + padding);

			return parameter;
		}

		/* Instance methods. */

		SupportedAddressTypesParameter::SupportedAddressTypesParameter(uint8_t* buffer, size_t bufferLength)
		  : Parameter(buffer, bufferLength)
		{
			MS_TRACE();

			SetLength(Parameter::ParameterHeaderLength);
		}

		SupportedAddressTypesParameter::~SupportedAddressTypesParameter()
		{
			MS_TRACE();
		}

		void SupportedAddressTypesParameter::Dump(int indentation) const
		{
			MS_TRACE();

			MS_DUMP_CLEAN(indentation, "<SCTP::SupportedAddressTypesParameter>");
			DumpCommon(indentation);
			MS_DUMP_CLEAN(indentation, "  number of address types: %" PRIu16, GetNumberOfAddressTypes());
			for (uint32_t idx{ 0 }; idx < GetNumberOfAddressTypes(); ++idx)
			{
				MS_DUMP_CLEAN(
				  indentation, "  - idx: %" PRIu32 ", address type: %" PRIu16, idx, GetAddressTypeAt(idx));
			}
			MS_DUMP_CLEAN(indentation, "</SCTP::SupportedAddressTypesParameter>");
		}

		SupportedAddressTypesParameter* SupportedAddressTypesParameter::Clone(
		  uint8_t* buffer, size_t bufferLength) const
		{
			MS_TRACE();

			auto* const clonedParameter = new SupportedAddressTypesParameter(buffer, bufferLength);

			CloneInto(clonedParameter);

			return clonedParameter;
		}

		void SupportedAddressTypesParameter::AddAddressType(uint16_t addressType)
		{
			MS_TRACE();

			// We must save previous count since `SetVariableLengthValueLength()` will
			// make `GetNumberOfAddressTypes()` return a different value.
			const auto previousNumberOfAddressTypes = GetNumberOfAddressTypes();

			// NOTE: This may throw.
			SetVariableLengthValueLength(GetVariableLengthValueLength() + 2);

			// Add the new address type.
			Utils::Byte::Set2Bytes(
			  GetVariableLengthValuePointer(), previousNumberOfAddressTypes * 2, addressType);
		}

		SupportedAddressTypesParameter* SupportedAddressTypesParameter::SoftClone(const uint8_t* buffer) const
		{
			MS_TRACE();

			auto* const softClonedParameter =
			  new SupportedAddressTypesParameter(const_cast<uint8_t*>(buffer), GetLength());

			SoftCloneInto(softClonedParameter);

			return softClonedParameter;
		}
	} // namespace SCTP
} // namespace RTC
