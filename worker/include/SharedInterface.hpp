#ifndef MS_SHARED_INTERFACE_HPP
#define MS_SHARED_INTERFACE_HPP

#include "common.hpp"
#include "channel/ChannelMessageRegistratorInterface.hpp"
// TODO: We should have a ChannelNotifierInterface class instead.
#include "channel/ChannelNotifier.hpp"
#include "handles/BackoffTimerHandleInterface.hpp"
#include "handles/TimerHandleInterface.hpp"
#include <string>

class SharedInterface
{
public:
	virtual ~SharedInterface() = default;

public:
	/**
	 * @todo We should have a ChannelMessageRegistratorInterface class instead.
	 */
	virtual Channel::ChannelMessageRegistratorInterface* GetChannelMessageRegistrator() = 0;

	/**
	 * @todo We should have a ChannelNotifierInterface class instead.
	 */
	virtual Channel::ChannelNotifier* GetChannelNotifier() = 0;

	/**
	 * Creates a TimerHandle timer.
	 *
	 * @remarks
	 * - The caller is responsible for freeing it.
	 */
	virtual TimerHandleInterface* CreateTimer(
	  TimerHandleInterface::Listener* listener, std::string label) = 0;

	/**
	 * Creates a BackoffTimerHandle timer.
	 *
	 * @remarks
	 * - The caller is responsible for freeing it.
	 */
	virtual BackoffTimerHandleInterface* CreateBackoffTimer(
	  const BackoffTimerHandleInterface::BackoffTimerHandleOptions& options) = 0;

	/**
	 * Get current time in milliseconds.
	 */
	virtual int64_t GetTimeMs() = 0;

	/**
	 * Get current time in microseconds.
	 */
	virtual int64_t GetTimeUs() = 0;

	/**
	 * Get current time since the Unix epoch (ms).
	 */
	virtual int64_t GetTimeEpochMs() = 0;

	/**
	 * Get the time at which the current iteration of the event loop began (ms).
	 *
	 * @remarks
	 * - It stays the same throughout an iteration no matter how long it takes, so it is
	 *   what tells two iterations apart. The clocks above cannot, since they move while
	 *   the iteration runs.
	 */
	virtual uint64_t GetLoopTimeMs() = 0;

	/**
	 * Distance from the clock above to the NTP epoch (us), which is what has to be added
	 * to it to obtain the NTP timestamps of the RTCP we generate.
	 */
	virtual int64_t GetNtpOffsetUs() = 0;
};

#endif
