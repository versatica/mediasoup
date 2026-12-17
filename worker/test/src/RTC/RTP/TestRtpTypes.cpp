#include "common.hpp"
#include "MediaSoupErrors.hpp"
#include "RTC/RTP/RtpTypes.hpp"
#include "test/include/RTC/RTP/rtpTypesHelpers.hpp"
#include <catch2/catch_test_macros.hpp>

SCENARIO("RTP Types", "[rtp][types]")
{
	SECTION("KeyValueParameters::Stringify() serializes the parameters in the order they were given")
	{
		const auto parameters = rtpTypesHelpers::CreateKeyValueParameters(
		  {
		    { "profile-level-id",   "42e01f"  },
		    { "packetization-mode", 1         },
		    { "qux",                ""        },
		    { "foo",                222.222   },
		    { "bar",                -5        },
		    { "baz",                0.1234567 }
    });

		REQUIRE(
		  parameters.Stringify() ==
		  "profile-level-id=42e01f;packetization-mode=1;qux=;foo=222.222;bar=-5;baz=0.1234567");
	}

	SECTION("KeyValueParameters::Stringify() returns an empty string if there are no parameters")
	{
		const RTC::RTP::Types::KeyValueParameters parameters;

		REQUIRE(parameters.Stringify().empty());
	}

	SECTION("RtpCodecParameters rejects clockRate 0")
	{
		REQUIRE_THROWS_AS(
		  rtpTypesHelpers::CreateRtpCodecParameters("video/VP8", /*payloadType*/ 96, /*clockRate*/ 0),
		  MediaSoupTypeError);
	}

	SECTION("RtpEncodingParameters parses scalabilityMode L1T3")
	{
		const auto encoding = rtpTypesHelpers::CreateRtpEncodingParameters("L1T3");

		REQUIRE(encoding.spatialLayers == 1);
		REQUIRE(encoding.temporalLayers == 3);
		REQUIRE(encoding.ksvc == false);
	}

	SECTION("RtpEncodingParameters parses scalabilityMode S1T3")
	{
		const auto encoding = rtpTypesHelpers::CreateRtpEncodingParameters("S1T3");

		REQUIRE(encoding.spatialLayers == 1);
		REQUIRE(encoding.temporalLayers == 3);
		REQUIRE(encoding.ksvc == false);
	}

	SECTION("RtpEncodingParameters parses scalabilityMode L3T2_KEY")
	{
		const auto encoding = rtpTypesHelpers::CreateRtpEncodingParameters("L3T2_KEY");

		REQUIRE(encoding.spatialLayers == 3);
		REQUIRE(encoding.temporalLayers == 2);
		REQUIRE(encoding.ksvc == true);
	}

	SECTION("RtpEncodingParameters parses scalabilityMode S2T3")
	{
		const auto encoding = rtpTypesHelpers::CreateRtpEncodingParameters("S2T3");

		REQUIRE(encoding.spatialLayers == 2);
		REQUIRE(encoding.temporalLayers == 3);
		REQUIRE(encoding.ksvc == false);
	}

	SECTION("RtpEncodingParameters rejects scalabilityMode foo")
	{
		REQUIRE_THROWS_AS(rtpTypesHelpers::CreateRtpEncodingParameters("foo"), MediaSoupTypeError);
	}

	SECTION("RtpEncodingParameters rejects scalabilityMode ''")
	{
		REQUIRE_THROWS_AS(rtpTypesHelpers::CreateRtpEncodingParameters(""), MediaSoupTypeError);
	}

	SECTION("RtpEncodingParameters rejects scalabilityMode S0T3")
	{
		REQUIRE_THROWS_AS(rtpTypesHelpers::CreateRtpEncodingParameters("S0T3"), MediaSoupTypeError);
	}

	SECTION("RtpEncodingParameters rejects scalabilityMode S1T0")
	{
		REQUIRE_THROWS_AS(rtpTypesHelpers::CreateRtpEncodingParameters("S1T0"), MediaSoupTypeError);
	}

	SECTION("RtpEncodingParameters parses scalabilityMode S20T3")
	{
		const auto encoding = rtpTypesHelpers::CreateRtpEncodingParameters("S20T3");

		REQUIRE(encoding.spatialLayers == 20);
		REQUIRE(encoding.temporalLayers == 3);
		REQUIRE(encoding.ksvc == false);
	}

	SECTION("RtpEncodingParameters rejects scalabilityMode S200T3")
	{
		REQUIRE_THROWS_AS(rtpTypesHelpers::CreateRtpEncodingParameters("S200T3"), MediaSoupTypeError);
	}
}
