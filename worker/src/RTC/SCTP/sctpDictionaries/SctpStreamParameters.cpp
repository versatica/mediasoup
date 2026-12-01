#define MS_CLASS "RTC::SCTP::SctpStreamParameters"
// #define MS_LOG_DEV_LEVEL 3

#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "RTC/SCTP/sctpDictionaries.hpp"

namespace RTC
{
	namespace SCTP
	{
		/* Instance methods. */

		SctpStreamParameters::SctpStreamParameters(const FBS::SctpParameters::SctpStreamParameters* data)
		  : streamId(data->streamId()),
		    maxPacketLifeTime(data->maxPacketLifeTime()),
		    maxRetransmits(data->maxRetransmits())
		{
			MS_TRACE();

			if (this->streamId > 65534)
			{
				MS_THROW_TYPE_ERROR("streamId must not be greater than 65534");
			}

			// `ordered` is optional.
			bool orderedGiven = false;

			if (const auto ordered = data->ordered(); ordered.has_value())
			{
				orderedGiven  = true;
				this->ordered = ordered.value();
			}

			if (this->maxPacketLifeTime.has_value() && this->maxRetransmits.has_value())
			{
				MS_THROW_TYPE_ERROR("cannot provide both maxPacketLifeTime and maxRetransmits");
			}

			if (
			  orderedGiven && this->ordered &&
			  (this->maxPacketLifeTime.has_value() || this->maxRetransmits.has_value()))
			{
				MS_THROW_TYPE_ERROR("cannot be ordered with maxPacketLifeTime or maxRetransmits");
			}
			else if (!orderedGiven && (this->maxPacketLifeTime.has_value() || this->maxRetransmits.has_value()))
			{
				this->ordered = false;
			}
		}

		flatbuffers::Offset<FBS::SctpParameters::SctpStreamParameters> SctpStreamParameters::FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder) const
		{
			MS_TRACE();

			return FBS::SctpParameters::CreateSctpStreamParameters(
			  builder, this->streamId, this->ordered, this->maxPacketLifeTime, this->maxRetransmits);
		}
	} // namespace SCTP
} // namespace RTC
