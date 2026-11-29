#define MS_CLASS "RTC::SCTP::StateCookieParameter"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/SCTP/packet/parameters/StateCookieParameter.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "RTC/SCTP/association/StateCookie.hpp"

namespace RTC
{
	namespace SCTP
	{
		/* Class methods. */

		StateCookieParameter* StateCookieParameter::Parse(const uint8_t* buffer, size_t bufferLength)
		{
			MS_TRACE();

			Parameter::ParameterType parameterType;
			uint16_t parameterLength;
			uint8_t padding;

			if (!Parameter::IsParameter(buffer, bufferLength, parameterType, parameterLength, padding))
			{
				return nullptr;
			}

			if (parameterType != Parameter::ParameterType::STATE_COOKIE)
			{
				MS_WARN_DEV("invalid parameter type");

				return nullptr;
			}

			return StateCookieParameter::ParseStrict(buffer, bufferLength, parameterLength, padding);
		}

		StateCookieParameter* StateCookieParameter::Factory(uint8_t* buffer, size_t bufferLength)
		{
			MS_TRACE();

			if (bufferLength < Parameter::ParameterHeaderLength)
			{
				MS_THROW_TYPE_ERROR("buffer too small");
			}

			auto* const parameter = new StateCookieParameter(buffer, bufferLength);

			parameter->InitializeHeader(
			  Parameter::ParameterType::STATE_COOKIE, Parameter::ParameterHeaderLength);

			// No need to invoke `SetLength()` since parent constructor invoked it.

			return parameter;
		}

		StateCookieParameter* StateCookieParameter::ParseStrict(
		  const uint8_t* buffer, size_t bufferLength, uint16_t parameterLength, uint8_t padding)
		{
			MS_TRACE();

			auto* const parameter = new StateCookieParameter(const_cast<uint8_t*>(buffer), bufferLength);

			// Must always invoke `SetLength()` after constructing a `Serializable`
			// with not fixed length.
			parameter->SetLength(parameterLength + padding);

			return parameter;
		}

		/* Instance methods. */

		StateCookieParameter::StateCookieParameter(uint8_t* buffer, size_t bufferLength)
		  : Parameter(buffer, bufferLength)
		{
			MS_TRACE();

			SetLength(Parameter::ParameterHeaderLength);
		}

		StateCookieParameter::~StateCookieParameter()
		{
			MS_TRACE();
		}

		void StateCookieParameter::Dump(int indentation) const
		{
			MS_TRACE();

			MS_DUMP_CLEAN(indentation, "<SCTP::StateCookieParameter>");
			DumpCommon(indentation);
			MS_DUMP_CLEAN(
			  indentation,
			  "  cookie length: %" PRIu16 " (has cookie: %s)",
			  GetCookieLength(),
			  HasCookie() ? "yes" : "no");
			MS_DUMP_CLEAN(indentation, "</SCTP::StateCookieParameter>");
		}

		StateCookieParameter* StateCookieParameter::Clone(uint8_t* buffer, size_t bufferLength) const
		{
			MS_TRACE();

			auto* const clonedParameter = new StateCookieParameter(buffer, bufferLength);

			CloneInto(clonedParameter);

			return clonedParameter;
		}

		void StateCookieParameter::SetCookie(const uint8_t* cookie, size_t cookieLength)
		{
			MS_TRACE();

			SetVariableLengthValue(cookie, cookieLength);
		}

		void StateCookieParameter::WriteStateCookieInPlace(
		  uint32_t localVerificationTag,
		  uint32_t remoteVerificationTag,
		  uint32_t localInitialTsn,
		  uint32_t remoteInitialTsn,
		  uint32_t remoteAdvertisedReceiverWindowCredit,
		  uint64_t tieTag,
		  const Capabilities& remoteCapabilities,
		  int64_t creationTimestampUs,
		  const uint8_t* macKey,
		  size_t macKeyLength)
		{
			MS_TRACE();

			// The buffer in which the `StateCookie` will be written starts at the
			// position of the cookie field in the `StateCookieParameter`.
			auto* const buffer = GetVariableLengthValuePointer();

			// The available buffer length is the total buffer length of the
			// `StateCookieParameter` minus its fixed header length (no matter there
			// was a cookie already in the parameter since we are overriding it
			// anyway).
			const size_t bufferLength = GetBufferLength() - Parameter::ParameterHeaderLength;

			StateCookie::Write(
			  buffer,
			  bufferLength,
			  localVerificationTag,
			  remoteVerificationTag,
			  localInitialTsn,
			  remoteInitialTsn,
			  remoteAdvertisedReceiverWindowCredit,
			  tieTag,
			  remoteCapabilities,
			  creationTimestampUs,
			  macKey,
			  macKeyLength);

			const size_t cookieLength = macKey != nullptr ? StateCookie::AuthenticatedStateCookieLength
			                                              : StateCookie::StateCookieLength;

			SetVariableLengthValueLength(cookieLength);
		}

		StateCookieParameter* StateCookieParameter::SoftClone(const uint8_t* buffer) const
		{
			MS_TRACE();

			auto* const softClonedParameter =
			  new StateCookieParameter(const_cast<uint8_t*>(buffer), GetLength());

			SoftCloneInto(softClonedParameter);

			return softClonedParameter;
		}
	} // namespace SCTP
} // namespace RTC
