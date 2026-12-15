#include "common.hpp"
#include "RTC/RTP/rtpDictionaries.hpp"
#include <FBS/RTC/RTP/rtpDictionaries.h>
#include <flatbuffers/flatbuffer_builder.h>
#include <catch2/catch_test_macros.hpp>
#include <vector>

SCENARIO("RTC::RTP::Parameters")
{
	SECTION("Parameters::Stringify() serializes the parameters in the order they were given")
	{
		RTC::RTP::Parameters parameters;
		flatbuffers::FlatBufferBuilder builder;
		std::vector<flatbuffers::Offset<FBS::RTC::RTP::ParametersEntry>> fbsParameters;

		fbsParameters.emplace_back(
		  FBS::RTC::RTP::CreateParametersEntryDirect(
		    builder,
		    "profile-level-id",
		    FBS::RTC::RTP::ParametersValue::ParametersString,
		    FBS::RTC::RTP::CreateParametersStringDirect(builder, "42e01f").Union()));
		fbsParameters.emplace_back(
		  FBS::RTC::RTP::CreateParametersEntryDirect(
		    builder,
		    "packetization-mode",
		    FBS::RTC::RTP::ParametersValue::ParametersInteger,
		    FBS::RTC::RTP::CreateParametersInteger(builder, 1).Union()));
		fbsParameters.emplace_back(
		  FBS::RTC::RTP::CreateParametersEntryDirect(
		    builder,
		    "foo",
		    FBS::RTC::RTP::ParametersValue::ParametersDouble,
		    FBS::RTC::RTP::CreateParametersDouble(builder, 222.222).Union()));
		fbsParameters.emplace_back(
		  FBS::RTC::RTP::CreateParametersEntryDirect(
		    builder,
		    "bar",
		    FBS::RTC::RTP::ParametersValue::ParametersInteger,
		    FBS::RTC::RTP::CreateParametersInteger(builder, -5).Union()));
		fbsParameters.emplace_back(
		  FBS::RTC::RTP::CreateParametersEntryDirect(
		    builder,
		    "baz",
		    FBS::RTC::RTP::ParametersValue::ParametersDouble,
		    FBS::RTC::RTP::CreateParametersDouble(builder, 0.1234567).Union()));

		parameters.Set(
		  flatbuffers::GetMutableTemporaryPointer(builder, builder.CreateVector(fbsParameters)));

		REQUIRE(
		  parameters.Stringify() ==
		  "profile-level-id=42e01f;packetization-mode=1;foo=222.222;bar=-5;baz=0.1234567");
	}

	SECTION("Parameters::Stringify() returns an empty string if there are no parameters")
	{
		const RTC::RTP::Parameters parameters;

		REQUIRE(parameters.Stringify().empty());
	}
}
