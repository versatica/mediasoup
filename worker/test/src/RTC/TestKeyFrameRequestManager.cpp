#include "common.hpp"
#include "RTC/KeyFrameRequestManager.hpp"
#include "mocks/include/MockShared.hpp"
#include "mocks/include/handles/MockTimerHandle.hpp"
#include <catch2/catch_test_macros.hpp>
#include <string_view>

SCENARIO("KeyFrameRequestManager", "[rtp][keyframe]")
{
	constexpr uint32_t Ssrc{ 1111 };
	// Time after which a requested key frame is taken as not received.
	constexpr int64_t KeyFrameRetransmissionWaitMs{ 1000 };
	constexpr std::string_view PendingKeyFrameInfoTimerLabel{
		"key-frame-request-manager-pending-key-frame-info"
	};
	constexpr std::string_view KeyFrameRequestDelayerTimerLabel{
		"key-frame-request-manager-key-frame-request-delayer"
	};

	class TestKeyFrameRequestManagerListener : public RTC::KeyFrameRequestManager::Listener
	{
	public:
		void OnKeyFrameNeeded(RTC::KeyFrameRequestManager* /*keyFrameRequestManager*/, uint32_t /*ssrc*/) override
		{
			this->onKeyFrameNeededTimesCalled++;
		}

	public:
		size_t onKeyFrameNeededTimesCalled{ 0 };
	};

	TestKeyFrameRequestManagerListener listener;
	int64_t nowUs{ 1000 * 1000 };
	mocks::MockShared shared(/*getTimeUs*/
	                         [&nowUs]() -> int64_t
	                         {
		                         return nowUs;
	                         });

	// Moves the clock forward and fires the timer with the given label, which
	// must exist and expire by then.
	const auto expireTimer = [&nowUs, &shared](std::string_view label, int64_t elapsedMs) -> void
	{
		nowUs += elapsedMs * 1000;

		auto* const timer = shared.GetTimer(label);

		REQUIRE(timer != nullptr);
		REQUIRE(timer->EvaluateHasExpired());
	};

	SECTION("key frame requested once, not received on time")
	{
		RTC::KeyFrameRequestManager keyFrameRequestManager(
		  std::addressof(listener), std::addressof(shared), /*keyFrameRequestDelayMs*/ 0);

		keyFrameRequestManager.KeyFrameNeeded(Ssrc);

		REQUIRE(listener.onKeyFrameNeededTimesCalled == 1);

		// Retried once.
		expireTimer(PendingKeyFrameInfoTimerLabel, KeyFrameRetransmissionWaitMs);

		REQUIRE(listener.onKeyFrameNeededTimesCalled == 2);

		// Not requested again during the retry, so it is given up.
		expireTimer(PendingKeyFrameInfoTimerLabel, KeyFrameRetransmissionWaitMs);

		REQUIRE(listener.onKeyFrameNeededTimesCalled == 2);
		REQUIRE(shared.GetTimer(PendingKeyFrameInfoTimerLabel) == nullptr);
	}

	SECTION("key frame requested many times, not received on time")
	{
		RTC::KeyFrameRequestManager keyFrameRequestManager(
		  std::addressof(listener), std::addressof(shared), /*keyFrameRequestDelayMs*/ 0);

		keyFrameRequestManager.KeyFrameNeeded(Ssrc);
		keyFrameRequestManager.KeyFrameNeeded(Ssrc);
		keyFrameRequestManager.KeyFrameNeeded(Ssrc);
		keyFrameRequestManager.KeyFrameNeeded(Ssrc);

		REQUIRE(listener.onKeyFrameNeededTimesCalled == 1);

		// Retried once.
		expireTimer(PendingKeyFrameInfoTimerLabel, KeyFrameRetransmissionWaitMs);

		REQUIRE(listener.onKeyFrameNeededTimesCalled == 2);

		// Requested again during the retry, so it is retried once more.
		keyFrameRequestManager.KeyFrameNeeded(Ssrc);

		REQUIRE(listener.onKeyFrameNeededTimesCalled == 2);

		expireTimer(PendingKeyFrameInfoTimerLabel, KeyFrameRetransmissionWaitMs);

		REQUIRE(listener.onKeyFrameNeededTimesCalled == 3);
	}

	SECTION("key frame is received on time")
	{
		RTC::KeyFrameRequestManager keyFrameRequestManager(
		  std::addressof(listener), std::addressof(shared), /*keyFrameRequestDelayMs*/ 0);

		keyFrameRequestManager.KeyFrameNeeded(Ssrc);
		keyFrameRequestManager.KeyFrameReceived(Ssrc);

		REQUIRE(listener.onKeyFrameNeededTimesCalled == 1);
		REQUIRE(shared.GetTimer(PendingKeyFrameInfoTimerLabel) == nullptr);
	}

	SECTION("key frame is forced, not received on time")
	{
		RTC::KeyFrameRequestManager keyFrameRequestManager(
		  std::addressof(listener), std::addressof(shared), /*keyFrameRequestDelayMs*/ 0);

		keyFrameRequestManager.KeyFrameNeeded(Ssrc);
		keyFrameRequestManager.ForceKeyFrameNeeded(Ssrc);

		REQUIRE(listener.onKeyFrameNeededTimesCalled == 2);

		expireTimer(PendingKeyFrameInfoTimerLabel, KeyFrameRetransmissionWaitMs);

		REQUIRE(listener.onKeyFrameNeededTimesCalled == 3);
	}

	SECTION("key frame is forced, received on time")
	{
		RTC::KeyFrameRequestManager keyFrameRequestManager(
		  std::addressof(listener), std::addressof(shared), /*keyFrameRequestDelayMs*/ 0);

		keyFrameRequestManager.KeyFrameNeeded(Ssrc);
		keyFrameRequestManager.ForceKeyFrameNeeded(Ssrc);
		keyFrameRequestManager.KeyFrameReceived(Ssrc);

		REQUIRE(listener.onKeyFrameNeededTimesCalled == 2);
		REQUIRE(shared.GetTimer(PendingKeyFrameInfoTimerLabel) == nullptr);
	}

	SECTION("key frame requested many times within the delay, not received on time")
	{
		RTC::KeyFrameRequestManager keyFrameRequestManager(
		  std::addressof(listener), std::addressof(shared), /*keyFrameRequestDelayMs*/ 500);

		keyFrameRequestManager.KeyFrameNeeded(Ssrc);
		keyFrameRequestManager.KeyFrameNeeded(Ssrc);
		keyFrameRequestManager.KeyFrameNeeded(Ssrc);
		keyFrameRequestManager.KeyFrameNeeded(Ssrc);

		REQUIRE(listener.onKeyFrameNeededTimesCalled == 1);

		// The requests made within the delay are made again once it expires, but the
		// first one is still pending, so they just make it be retried.
		expireTimer(KeyFrameRequestDelayerTimerLabel, 500);

		REQUIRE(listener.onKeyFrameNeededTimesCalled == 1);

		expireTimer(PendingKeyFrameInfoTimerLabel, KeyFrameRetransmissionWaitMs - 500);

		REQUIRE(listener.onKeyFrameNeededTimesCalled == 2);
	}

	SECTION("key frame is forced within the delay, the delay starts again")
	{
		RTC::KeyFrameRequestManager keyFrameRequestManager(
		  std::addressof(listener), std::addressof(shared), /*keyFrameRequestDelayMs*/ 500);

		keyFrameRequestManager.KeyFrameNeeded(Ssrc);

		REQUIRE(listener.onKeyFrameNeededTimesCalled == 1);

		nowUs += 300 * 1000;

		keyFrameRequestManager.ForceKeyFrameNeeded(Ssrc);

		REQUIRE(listener.onKeyFrameNeededTimesCalled == 2);

		// Requested within the new delay, so it is not requested now.
		keyFrameRequestManager.KeyFrameNeeded(Ssrc);

		REQUIRE(listener.onKeyFrameNeededTimesCalled == 2);

		// The delay started again with the forced request, so it has not expired
		// when the first one would have.
		nowUs += 200 * 1000;

		auto* const keyFrameRequestDelayerTimer = shared.GetTimer(KeyFrameRequestDelayerTimerLabel);

		REQUIRE(keyFrameRequestDelayerTimer != nullptr);
		REQUIRE(!keyFrameRequestDelayerTimer->EvaluateHasExpired());

		expireTimer(KeyFrameRequestDelayerTimerLabel, 300);
	}
}
