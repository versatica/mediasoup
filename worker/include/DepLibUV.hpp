#ifndef MS_DEP_LIBUV_HPP
#define MS_DEP_LIBUV_HPP

#include "common.hpp"
#include "Utils.hpp"
#include <uv.h>

class DepLibUV
{
public:
	static void ClassInit();

	static void ClassDestroy();

	static void PrintVersion();

	static void RunLoop();

	static uv_loop_t* GetLoop()
	{
		return DepLibUV::loop.get();
	}

	/**
	 * Current value of the monotonic clock (ms).
	 */
	static int64_t GetTimeMs()
	{
		return static_cast<int64_t>(uv_hrtime() / 1000000);
	}

	/**
	 * Current value of the monotonic clock (us).
	 */
	static int64_t GetTimeUs()
	{
		return static_cast<int64_t>(uv_hrtime() / 1000);
	}

	/**
	 * Current time since the Unix epoch (ms).
	 *
	 * @remarks
	 * - It is the monotonic clock plus the offset taken in `ClassInit()`, so it never
	 *   steps when the system clock is adjusted.
	 */
	static int64_t GetTimeEpochMs()
	{
		return Utils::Time::TimeUsToMs(DepLibUV::GetTimeUs() + DepLibUV::unixOffsetUs);
	}

	/**
	 * Loop time of the event loop (ms).
	 *
	 * @remarks
	 * - libuv refreshes it after polling for I/O and before running timers, and caches
	 *   it in between, so every caller in the same stretch gets the very same value no
	 *   matter how long the stretch takes. That is what tells two stretches apart,
	 *   which the clocks above cannot do.
	 */
	static uint64_t GetLoopTimeMs()
	{
		return uv_now(DepLibUV::GetLoop());
	}

	/**
	 * Offset between our own monotonic clock and the NTP epoch (us).
	 *
	 * @remarks
	 * - It is taken just once, in `ClassInit()`, so that the NTP timestamps we generate
	 *   never step when the system clock is adjusted. They just drift away from the real
	 *   wall clock as much as our monotonic clock does.
	 */
	static int64_t GetNtpOffsetUs()
	{
		return DepLibUV::ntpOffsetUs;
	}

private:
	static thread_local std::unique_ptr<uv_loop_t> loop;
	/**
	 * Distance from our own monotonic clock to the Unix epoch (us), taken at
	 * `ClassInit()`.
	 */
	static thread_local int64_t unixOffsetUs;
	/**
	 * Distance from our own monotonic clock to the NTP epoch (us), taken at
	 * `ClassInit()`.
	 */
	static thread_local int64_t ntpOffsetUs;
};

#endif
