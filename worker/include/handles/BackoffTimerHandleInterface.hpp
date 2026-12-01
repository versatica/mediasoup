#ifndef MS_BACKOFF_TIMER_HANDLE_INTERFACE_HPP
#define MS_BACKOFF_TIMER_HANDLE_INTERFACE_HPP

#include "common.hpp"
#include <limits> // std::numeric_limits
#include <string>

class BackoffTimerHandleInterface
{
public:
	/**
	 * Maximum value accepted for any timeout (ms).
	 */
	static constexpr int64_t MaxTimeoutMs{ std::numeric_limits<int64_t>::max() / 2 };

public:
	class Listener
	{
	public:
		virtual ~Listener() = default;

	public:
		/**
		 * Invoked on timeout expiration. The parent can modify the base
		 * timeout given as reference and affect the next timeout duration.
		 *
		 * @remarks
		 * - If the caller deletes this BackoffTimer instance within the callback
		 *   it must signal it by setting `stop` to true.
		 */
		virtual void OnBackoffTimer(
		  BackoffTimerHandleInterface* backoffTimer, int64_t& baseTimeoutMs, bool& stop) = 0;
	};

public:
	enum class BackoffAlgorithm : uint8_t
	{
		/**
		 * The base duration will be used for any restart.
		 */
		FIXED,
		/**
		 * An exponential backoff is used for restarts, with a 2x multiplier,
		 * meaning that every restart will use a duration that is twice as long as
		 * the previous.
		 */
		EXPONENTIAL
	};

public:
	struct BackoffTimerHandleOptions
	{
		/**
		 * Listener on which `OnBackoffTimer()` callback will be invoked.
		 */
		BackoffTimerHandleInterface::Listener* listener{ nullptr };
		/**
		 * Label.
		 */
		std::string label;
		/**
		 * Base timeout duration (ms).
		 */
		int64_t baseTimeoutMs;
		/**
		 * Backoff algorithm.
		 */
		BackoffAlgorithm backoffAlgorithm;
		/**
		 * Maximum duration of the backoff timeout (ms). If no value is given, no
		 * limit is set.
		 */
		std::optional<int64_t> maxBackoffTimeoutMs;
		/**
		 * Maximum number of restarts. If no value is given, it will restart
		 * forever until stopped.
		 */
		std::optional<size_t> maxRestarts;
	};

public:
	BackoffTimerHandleInterface() = default;

	BackoffTimerHandleInterface& operator=(const BackoffTimerHandleInterface&) = delete;

	BackoffTimerHandleInterface(const BackoffTimerHandleInterface&) = delete;

	virtual ~BackoffTimerHandleInterface() = default;

public:
	/**
	 * Start the BackoffTimer (if it's stopped) or restart it (if already
	 * running). It will reset the timeout count.
	 */
	virtual void Start() = 0;

	/**
	 * Stop the BackoffTimer. It will reset the timeout count.
	 */
	virtual void Stop() = 0;

	/**
	 * Set the base timeout duration. It will be applied after the next timeout
	 * and effective duration can be larger if backoff algorithm is exponential.
	 */
	virtual void SetBaseTimeoutMs(int64_t baseTimeoutMs) = 0;

	/**
	 * Whether the BackoffTimer is running. Useful to check if this BackoffTimer
	 * will timeout again within the `OnBackoffTimer()` callback.
	 */
	virtual bool IsRunning() const = 0;

	virtual const std::string& GetLabel() const = 0;

	/**
	 * Maximum number of restarts.
	 *
	 * @remarks
	 * - If `maxRestarts` was not given in the constructor, this method returns
	 *   `std::nullopt`.
	 */
	virtual std::optional<size_t> GetMaxRestarts() const = 0;

	/**
	 * Number of times the timer has expired.
	 */
	virtual size_t GetExpirationCount() const = 0;
};

#endif
