#include "common.hpp"
#include "RTC/RTP/rtpDictionaries.hpp"
#include <FBS/rtpParameters.h>
#include <flatbuffers/flatbuffer_builder.h>
#include <catch2/catch_test_macros.hpp>
#include <vector>

SCENARIO("RTC::RTP::Parameters")
{
	SECTION("Parameters::Stringify() serializes the parameters in the order they were given")
	{
		RTC::RTP::Parameters parameters;
		flatbuffers::FlatBufferBuilder builder;
		std::vector<flatbuffers::Offset<FBS::RtpParameters::Parameter>> fbsParameters;

		fbsParameters.emplace_back(
		  FBS::RtpParameters::CreateParameterDirect(
		    builder,
		    "profile-level-id",
		    FBS::RtpParameters::Value::String,
		    FBS::RtpParameters::CreateStringDirect(builder, "42e01f").Union()));
		fbsParameters.emplace_back(
		  FBS::RtpParameters::CreateParameterDirect(
		    builder,
		    "packetization-mode",
		    FBS::RtpParameters::Value::Integer32,
		    FBS::RtpParameters::CreateInteger32(builder, 1).Union()));
		fbsParameters.emplace_back(
		  FBS::RtpParameters::CreateParameterDirect(
		    builder,
		    "foo",
		    FBS::RtpParameters::Value::Double,
		    FBS::RtpParameters::CreateDouble(builder, 222.222).Union()));
		fbsParameters.emplace_back(
		  FBS::RtpParameters::CreateParameterDirect(
		    builder,
		    "bar",
		    FBS::RtpParameters::Value::Integer32,
		    FBS::RtpParameters::CreateInteger32(builder, -5).Union()));
		fbsParameters.emplace_back(
		  FBS::RtpParameters::CreateParameterDirect(
		    builder,
		    "baz",
		    FBS::RtpParameters::Value::Double,
		    FBS::RtpParameters::CreateDouble(builder, 0.1234567).Union()));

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
