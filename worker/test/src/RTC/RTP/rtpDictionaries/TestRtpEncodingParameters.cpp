#include "common.hpp"
#include "RTC/RTP/rtpDictionaries.hpp"
#include <FBS/RTC/RTP/rtpDictionaries.h>
#include <flatbuffers/flatbuffer_builder.h>
#include <catch2/catch_test_macros.hpp>
#include <string>

SCENARIO("RtpEncodingParameters scalabilityMode")
{
	// Builds `RTC::RTP::RtpEncodingParameters` from a FlatBuffers encoding carrying the
	// given scalability mode, which is what parses it.
	const auto parseScalabilityMode =
	  [](const std::string& scalabilityMode) -> RTC::RTP::RtpEncodingParameters
	{
		flatbuffers::FlatBufferBuilder builder;

		RTC::RTP::RtpEncodingParameters encoding;

		encoding.scalabilityMode = scalabilityMode;

		builder.Finish(encoding.FillBuffer(builder));

		return RTC::RTP::RtpEncodingParameters(
		  flatbuffers::GetRoot<FBS::RTC::RTP::RtpEncodingParameters>(builder.GetBufferPointer()));
	};

	SECTION("parse L1T3")
	{
		const auto encoding = parseScalabilityMode("L1T3");

		REQUIRE(encoding.spatialLayers == 1);
		REQUIRE(encoding.temporalLayers == 3);
		REQUIRE(encoding.ksvc == false);
	}

	SECTION("parse S1T3")
	{
		const auto encoding = parseScalabilityMode("S1T3");

		REQUIRE(encoding.spatialLayers == 1);
		REQUIRE(encoding.temporalLayers == 3);
		REQUIRE(encoding.ksvc == false);
	}

	SECTION("parse L3T2_KEY")
	{
		const auto encoding = parseScalabilityMode("L3T2_KEY");

		REQUIRE(encoding.spatialLayers == 3);
		REQUIRE(encoding.temporalLayers == 2);
		REQUIRE(encoding.ksvc == true);
	}

	SECTION("parse S2T3")
	{
		const auto encoding = parseScalabilityMode("S2T3");

		REQUIRE(encoding.spatialLayers == 2);
		REQUIRE(encoding.temporalLayers == 3);
		REQUIRE(encoding.ksvc == false);
	}

	SECTION("parse foo")
	{
		const auto encoding = parseScalabilityMode("foo");

		REQUIRE(encoding.spatialLayers == 1);
		REQUIRE(encoding.temporalLayers == 1);
		REQUIRE(encoding.ksvc == false);
	}

	SECTION("parse ''")
	{
		const auto encoding = parseScalabilityMode("");

		REQUIRE(encoding.spatialLayers == 1);
		REQUIRE(encoding.temporalLayers == 1);
		REQUIRE(encoding.ksvc == false);
	}

	SECTION("parse S0T3")
	{
		const auto encoding = parseScalabilityMode("S0T3");

		REQUIRE(encoding.spatialLayers == 1);
		REQUIRE(encoding.temporalLayers == 1);
		REQUIRE(encoding.ksvc == false);
	}

	SECTION("parse S1T0")
	{
		const auto encoding = parseScalabilityMode("S1T0");

		REQUIRE(encoding.spatialLayers == 1);
		REQUIRE(encoding.temporalLayers == 1);
		REQUIRE(encoding.ksvc == false);
	}

	SECTION("parse S20T3")
	{
		const auto encoding = parseScalabilityMode("S20T3");

		REQUIRE(encoding.spatialLayers == 20);
		REQUIRE(encoding.temporalLayers == 3);
		REQUIRE(encoding.ksvc == false);
	}

	SECTION("parse S200T3")
	{
		const auto encoding = parseScalabilityMode("S200T3");

		REQUIRE(encoding.spatialLayers == 1);
		REQUIRE(encoding.temporalLayers == 1);
		REQUIRE(encoding.ksvc == false);
	}
}
