#ifndef MS_TEST_RTC_RTP_TYPES_HELPERS_HPP
#define MS_TEST_RTC_RTP_TYPES_HELPERS_HPP

#include "common.hpp"
#include "RTC/RTP/RtpTypes.hpp"
#include <string>
#include <variant>
#include <vector>

/**
 * Builders of the RTP types, which can only be created from their FlatBuffers
 * counterparts.
 */
namespace rtpTypesHelpers
{
	/**
	 * @param entries - Key and value of each parameter, in the order they are
	 *   given.
	 */
	RTC::RTP::Types::KeyValueParameters CreateKeyValueParameters(
	  const std::vector<std::pair<std::string, std::variant<int32_t, double, std::string>>>& entries);

	RTC::RTP::Types::RtpCodecParameters CreateRtpCodecParameters(
	  const std::string& mimeType, uint8_t payloadType, uint32_t clockRate);

	RTC::RTP::Types::RtpEncodingParameters CreateRtpEncodingParameters(uint32_t ssrc);

	RTC::RTP::Types::RtpEncodingParameters CreateRtpEncodingParameters(const std::string& scalabilityMode);

	RTC::RTP::Types::RtpParameters CreateRtpParameters(
	  const std::string& mid,
	  const std::vector<RTC::RTP::Types::RtpCodecParameters>& codecs,
	  const std::vector<RTC::RTP::Types::RtpEncodingParameters>& encodings,
	  const std::string& cname);
} // namespace rtpTypesHelpers

#endif
