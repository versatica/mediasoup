#define MS_CLASS "RTC::RTP::RtpEncodingParameters"
// #define MS_LOG_DEV_LEVEL 3

#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "RTC/RTP/rtpDictionaries.hpp"
#include <exception>
#include <limits> // std::numeric_limits
#include <regex>

namespace RTC
{
	namespace RTP
	{
		/* Static. */

		// NOLINTNEXTLINE(bugprone-throwing-static-initialization)
		static const std::regex ScalabilityModeRegex(
		  "^[LS]([1-9]\\d{0,1})T([1-9]\\d{0,1})(_KEY)?.*", std::regex_constants::ECMAScript);

		/* Instance methods. */

		RtpEncodingParameters::RtpEncodingParameters(const FBS::RtpParameters::RtpEncodingParameters* data)
		  : codecPayloadType(data->codecPayloadType()), dtx(data->dtx())
		{
			MS_TRACE();

			// `ssrc` is optional.
			if (const auto ssrc = data->ssrc(); ssrc.has_value())
			{
				this->ssrc = ssrc.value();
			}

			// `rid` is optional.
			if (flatbuffers::IsFieldPresent(data, FBS::RtpParameters::RtpEncodingParameters::VT_RID))
			{
				this->rid = data->rid()->str();
			}

			// `rtx` is optional.
			if (flatbuffers::IsFieldPresent(data, FBS::RtpParameters::RtpEncodingParameters::VT_RTX))
			{
				this->rtx    = RtpRtxParameters(data->rtx());
				this->hasRtx = true;
			}

			// `maxBitrate` is optional.
			if (const auto maxBitrate = data->maxBitrate(); maxBitrate.has_value())
			{
				// NOTE: The API gives an unsigned 64 bits bitrate, so it is clamped here.
				this->maxBitrate = static_cast<int64_t>(std::min<uint64_t>(
				  maxBitrate.value(), static_cast<uint64_t>(std::numeric_limits<int64_t>::max())));
			}

			// `scalabilityMode` is optional.
			if (flatbuffers::IsFieldPresent(data, FBS::RtpParameters::RtpEncodingParameters::VT_SCALABILITYMODE))
			{
				const std::string scalabilityMode = data->scalabilityMode()->str();

				std::smatch match;

				std::regex_match(scalabilityMode, match, ScalabilityModeRegex);

				if (!match.empty())
				{
					this->scalabilityMode = scalabilityMode;

					// NOTE: The regex always has these 3 groups when it matches.
					try
					{
						// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
						this->spatialLayers = static_cast<uint8_t>(std::stoul(match[1].str()));
						// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
						this->temporalLayers = static_cast<uint8_t>(std::stoul(match[2].str()));
						// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
						this->ksvc = match.size() >= 4 && match[3].str() == "_KEY";
					}
					catch (const std::exception& e)
					{
						MS_THROW_TYPE_ERROR("invalid scalabilityMode: %s", e.what());
					}
				}
			}
		}

		flatbuffers::Offset<FBS::RtpParameters::RtpEncodingParameters> RtpEncodingParameters::FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder) const
		{
			MS_TRACE();

			return FBS::RtpParameters::CreateRtpEncodingParametersDirect(
			  builder,
			  this->ssrc != 0 ? flatbuffers::Optional<uint32_t>(this->ssrc) : flatbuffers::nullopt,
			  !this->rid.empty() ? this->rid.c_str() : nullptr,
			  this->codecPayloadType,
			  this->hasRtx ? this->rtx.FillBuffer(builder) : 0,
			  this->dtx,
			  this->scalabilityMode.c_str(),
			  this->maxBitrate != 0
			    ? flatbuffers::Optional<uint64_t>(static_cast<uint64_t>(this->maxBitrate))
					: flatbuffers::nullopt);
		}
	} // namespace RTP
} // namespace RTC
