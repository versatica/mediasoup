#include "test/include/RTC/RTP/rtpTypesHelpers.hpp" // in worker/test/include/
#include <FBS/RTC/RTP/RtpTypes.h>
#include <flatbuffers/buffer.h>
#include <flatbuffers/flatbuffer_builder.h>
#include <flatbuffers/stl_emulation.h>

namespace rtpTypesHelpers
{
	RTC::RTP::Types::KeyValueParameters CreateKeyValueParameters(
	  const std::vector<std::pair<std::string, std::variant<int32_t, double, std::string>>>& entries)
	{
		flatbuffers::FlatBufferBuilder builder;
		std::vector<flatbuffers::Offset<FBS::RTC::RTP::Types::KeyValueParametersEntry>> fbsEntries;

		fbsEntries.reserve(entries.size());

		for (const auto& [key, value] : entries)
		{
			if (const auto* const integerValue = std::get_if<int32_t>(std::addressof(value)))
			{
				fbsEntries.emplace_back(
				  FBS::RTC::RTP::Types::CreateKeyValueParametersEntryDirect(
				    builder,
				    key.c_str(),
				    FBS::RTC::RTP::Types::KeyValueParametersValue::KeyValueParametersInteger,
				    FBS::RTC::RTP::Types::CreateKeyValueParametersInteger(builder, *integerValue).Union()));
			}
			else if (const auto* const doubleValue = std::get_if<double>(std::addressof(value)))
			{
				fbsEntries.emplace_back(
				  FBS::RTC::RTP::Types::CreateKeyValueParametersEntryDirect(
				    builder,
				    key.c_str(),
				    FBS::RTC::RTP::Types::KeyValueParametersValue::KeyValueParametersDouble,
				    FBS::RTC::RTP::Types::CreateKeyValueParametersDouble(builder, *doubleValue).Union()));
			}
			else
			{
				fbsEntries.emplace_back(
				  FBS::RTC::RTP::Types::CreateKeyValueParametersEntryDirect(
				    builder,
				    key.c_str(),
				    FBS::RTC::RTP::Types::KeyValueParametersValue::KeyValueParametersString,
				    FBS::RTC::RTP::Types::CreateKeyValueParametersStringDirect(
				      builder, std::get<std::string>(value).c_str())
				      .Union()));
			}
		}

		return RTC::RTP::Types::KeyValueParameters(
		  flatbuffers::GetMutableTemporaryPointer(builder, builder.CreateVector(fbsEntries)));
	}

	RTC::RTP::Types::RtpCodecParameters CreateRtpCodecParameters(
	  const std::string& mimeType, uint8_t payloadType, uint32_t clockRate)
	{
		flatbuffers::FlatBufferBuilder builder;

		builder.Finish(
		  FBS::RTC::RTP::Types::CreateRtpCodecParametersDirect(
		    builder, mimeType.c_str(), payloadType, clockRate));

		return RTC::RTP::Types::RtpCodecParameters(
		  flatbuffers::GetRoot<FBS::RTC::RTP::Types::RtpCodecParameters>(builder.GetBufferPointer()));
	}

	RTC::RTP::Types::RtpEncodingParameters CreateRtpEncodingParameters(uint32_t ssrc)
	{
		flatbuffers::FlatBufferBuilder builder;

		builder.Finish(FBS::RTC::RTP::Types::CreateRtpEncodingParametersDirect(builder, ssrc));

		return RTC::RTP::Types::RtpEncodingParameters(
		  flatbuffers::GetRoot<FBS::RTC::RTP::Types::RtpEncodingParameters>(builder.GetBufferPointer()));
	}

	RTC::RTP::Types::RtpEncodingParameters CreateRtpEncodingParameters(const std::string& scalabilityMode)
	{
		flatbuffers::FlatBufferBuilder builder;

		builder.Finish(
		  FBS::RTC::RTP::Types::CreateRtpEncodingParametersDirect(
		    builder,
		    /*ssrc*/ flatbuffers::nullopt,
		    /*rid*/ nullptr,
		    /*codecPayloadType*/ flatbuffers::nullopt,
		    /*rtx*/ 0,
		    /*dtx*/ false,
		    scalabilityMode.c_str()));

		return RTC::RTP::Types::RtpEncodingParameters(
		  flatbuffers::GetRoot<FBS::RTC::RTP::Types::RtpEncodingParameters>(builder.GetBufferPointer()));
	}

	RTC::RTP::Types::RtpParameters CreateRtpParameters(
	  const std::string& mid,
	  const std::vector<RTC::RTP::Types::RtpCodecParameters>& codecs,
	  const std::vector<RTC::RTP::Types::RtpEncodingParameters>& encodings,
	  const std::string& cname)
	{
		const std::vector<flatbuffers::Offset<FBS::RTC::RTP::Types::RtpHeaderExtensionParameters>>
		  fbsHeaderExtensions;

		flatbuffers::FlatBufferBuilder builder;
		std::vector<flatbuffers::Offset<FBS::RTC::RTP::Types::RtpCodecParameters>> fbsCodecs;
		std::vector<flatbuffers::Offset<FBS::RTC::RTP::Types::RtpEncodingParameters>> fbsEncodings;

		fbsCodecs.reserve(codecs.size());
		fbsEncodings.reserve(encodings.size());

		for (const auto& codec : codecs)
		{
			fbsCodecs.emplace_back(codec.FillBuffer(builder));
		}

		for (const auto& encoding : encodings)
		{
			fbsEncodings.emplace_back(encoding.FillBuffer(builder));
		}

		builder.Finish(
		  FBS::RTC::RTP::Types::CreateRtpParametersDirect(
		    builder,
		    mid.c_str(),
		    std::addressof(fbsCodecs),
		    std::addressof(fbsHeaderExtensions),
		    std::addressof(fbsEncodings),
		    FBS::RTC::RTP::Types::CreateRtcpParametersDirect(builder, cname.c_str())));

		return RTC::RTP::Types::RtpParameters(
		  flatbuffers::GetRoot<FBS::RTC::RTP::Types::RtpParameters>(builder.GetBufferPointer()));
	}
} // namespace rtpTypesHelpers
