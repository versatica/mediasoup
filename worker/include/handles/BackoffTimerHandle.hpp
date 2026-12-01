#ifndef MS_BACKOFF_TIMER_HANDLE_HPP
#define MS_BACKOFF_TIMER_HANDLE_HPP

#include "common.hpp"
#include "handles/BackoffTimerHandleInterface.hpp"
#include "handles/TimerHandle.hpp"
#include "handles/TimerHandleInterface.hpp"
#include <string>

// Forward declaration.
class Shared;

class BackoffTimerHandle : public BackoffTimerHandleInterface, public TimerHandleInterface::Listener
{
	// Only `Shared` class can invoke the constructor.
	friend class Shared;

private:
	explicit BackoffTimerHandle(BackoffTimerHandleOptions options);

public:
	BackoffTimerHandle& operator=(const BackoffTimerHandle&) = delete;

	BackoffTimerHandle(const BackoffTimerHandle&) = delete;

	~BackoffTimerHandle() override;

public:
	/**
	 * Start the BackoffTimer (if it's stopped) or restart it (if already
	 * running). It will reset the timeout count.
	 */
	void Start() override;

	/**
	 * Stop the BackoffTimer. It will reset the timeout count.
	 */
	void Stop() override;

	/**
	 * Set the base timeout duration. It will be applied after the next timeout
	 * and effective duration can be larger if backoff algorithm is exponential.
	 */
	void SetBaseTimeoutMs(int64_t baseTimeoutMs) override;

	/**
	 * Whether the BackoffTimer is running. Useful to check if this BackoffTimer
	 * will timeout again within the `OnBackoffTimer()` callback.
	 */
	bool IsRunning() const override
	{
		return this->running;
	}

	const std::string& GetLabel() const override
	{
		return this->label;
	}

	/**
	 * Maximum number of restarts.
	 *
	 * @remarks
	 * - If `maxRestarts` was not given in the constructor, this method returns
	 *   `std::nullopt`.
	 */
	std::optional<size_t> GetMaxRestarts() const override
	{
		return this->maxRestarts;
	}

	/**
	 * Number of times the timer has expired.
	 */
	size_t GetExpirationCount() const override
	{
		return this->expirationCount;
	}

private:
	int64_t ComputeNextTimeoutMs() const;

public:
	// Pure virtual methods inherited from TimerHandleInterface::Listener.

	void OnTimer(TimerHandleInterface* timer) override;

private:
	// Passed by argument.

	BackoffTimerHandleInterface::Listener* const listener;
	const std::string label;
	int64_t baseTimeoutMs;
	const BackoffAlgorithm backoffAlgorithm;
	const std::optional<int64_t> maxBackoffTimeoutMs;
	const std::optional<size_t> maxRestarts;

	// Allocated by this.

	const std::unique_ptr<TimerHandle> timer;

	// Others.

	bool running{ false };
	size_t expirationCount{ 0 };
};

#endif
