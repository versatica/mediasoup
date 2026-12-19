#define MS_CLASS "RTC::SCTP::ErrorCause"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/SCTP/packet/ErrorCause.hpp"
#include "Logger.hpp"
#include "Utils.hpp"

namespace RTC
{
	namespace SCTP
	{
		/* Class methods. */

		bool ErrorCause::IsErrorCause(
		  const uint8_t* buffer,
		  size_t bufferLength,
		  ErrorCause::ErrorCauseCode& causeCode,
		  uint16_t& causeLength,
		  uint8_t& padding)
		{
			MS_TRACE();

			if (!TLV::IsTLV(buffer, bufferLength, causeLength, padding))
			{
				return false;
			}

			causeCode = static_cast<ErrorCause::ErrorCauseCode>(Utils::Byte::Get2Bytes(buffer, 0));

			return true;
		}

		/* Instance methods. */

		ErrorCause::ErrorCause(uint8_t* buffer, size_t bufferLength) : TLV(buffer, bufferLength)
		{
			MS_TRACE();
		}

		ErrorCause::~ErrorCause()
		{
			MS_TRACE();
		}

		void ErrorCause::DumpCommon(int indentation) const
		{
			MS_TRACE();

			const auto codeStringView = ErrorCause::ErrorCauseCodeToString(GetCode());

			MS_DUMP_CLEAN(
			  indentation,
			  "  code: %" PRIu16 " (%.*s) (unknown: %s)",
			  static_cast<uint16_t>(GetCode()),
			  static_cast<int>(codeStringView.size()),
			  codeStringView.data(),
			  HasUnknownCode() ? "yes" : "no");
			TLV::DumpCommon(indentation);
		}

		void ErrorCause::SoftSerialize(const uint8_t* buffer)
		{
			MS_TRACE();

			SetBuffer(const_cast<uint8_t*>(buffer));
		}

		void ErrorCause::SoftCloneInto(ErrorCause* errorCause) const
		{
			MS_TRACE();

			// Need to manually set `Serializable` length.
			errorCause->SetLength(GetLength());
		}

		void ErrorCause::InitializeHeader(ErrorCauseCode causeCode, uint16_t length)
		{
			MS_TRACE();

			SetCode(causeCode);
			InitializeTLVHeader(length);
		}
	} // namespace SCTP
} // namespace RTC
