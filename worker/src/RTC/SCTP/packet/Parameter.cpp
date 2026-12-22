#define MS_CLASS "RTC::SCTP::Parameter"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/SCTP/packet/Parameter.hpp"
#include "Logger.hpp"
#include "Utils.hpp"

namespace RTC
{
	namespace SCTP
	{
		/* Class methods. */

		bool Parameter::IsParameter(
		  const uint8_t* buffer,
		  size_t bufferLength,
		  Parameter::ParameterType& parameterType,
		  uint16_t& parameterLength,
		  uint8_t& padding)
		{
			MS_TRACE();

			if (!TLV::IsTLV(buffer, bufferLength, parameterLength, padding))
			{
				return false;
			}

			parameterType = static_cast<Parameter::ParameterType>(Utils::Byte::Get2Bytes(buffer, 0));

			return true;
		}

		/* Instance methods. */

		Parameter::Parameter(uint8_t* buffer, size_t bufferLength) : TLV(buffer, bufferLength)
		{
			MS_TRACE();
		}

		Parameter::~Parameter()
		{
			MS_TRACE();
		}

		void Parameter::DumpCommon(int indentation) const
		{
			MS_TRACE();

			const auto typeStringView = Parameter::ParameterTypeToString(GetType());

			MS_DUMP_CLEAN(
			  indentation,
			  "  type: %" PRIu16 " (%.*s) (unknown: %s)",
			  static_cast<uint16_t>(GetType()),
			  static_cast<int>(typeStringView.size()),
			  typeStringView.data(),
			  HasUnknownType() ? "yes" : "no");
			TLV::DumpCommon(indentation);
		}

		void Parameter::SoftSerialize(const uint8_t* buffer)
		{
			MS_TRACE();

			SetBuffer(const_cast<uint8_t*>(buffer));
		}

		void Parameter::SoftCloneInto(Parameter* parameter) const
		{
			MS_TRACE();

			// Need to manually set `Serializable` length.
			parameter->SetLength(GetLength());
		}

		void Parameter::InitializeHeader(ParameterType parameterType, uint16_t length)
		{
			MS_TRACE();

			SetType(parameterType);
			InitializeTLVHeader(length);
		}
	} // namespace SCTP
} // namespace RTC
