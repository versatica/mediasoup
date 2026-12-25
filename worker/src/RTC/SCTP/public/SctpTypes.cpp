#define MS_CLASS "RTC::SCTP::Types"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/SCTP/public/SctpTypes.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"

namespace RTC
{
	namespace SCTP
	{
		namespace Types
		{
			/* SctpStreamParameters instance methods. */

			SctpStreamParameters::SctpStreamParameters(const FBS::RTC::SCTP::Types::SctpStreamParameters* data)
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
				bool orderedGiven{ false };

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

			flatbuffers::Offset<FBS::RTC::SCTP::Types::SctpStreamParameters> SctpStreamParameters::FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) const
			{
				MS_TRACE();

				return FBS::RTC::SCTP::Types::CreateSctpStreamParameters(
				  builder, this->streamId, this->ordered, this->maxPacketLifeTime, this->maxRetransmits);
			}
		} // namespace Types
	} // namespace SCTP
} // namespace RTC
