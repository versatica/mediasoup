#ifndef MS_MOCKS_MOCK_SHARED_HPP
#define MS_MOCKS_MOCK_SHARED_HPP

#include "common.hpp"
#include "channel/ChannelNotifier.hpp"
#include "channel/ChannelSocket.hpp"
#include "SharedInterface.hpp"
#include "Utils.hpp"
#include "mocks/include/channel/MockChannelMessageRegistrator.hpp"
#include "mocks/include/handles/MockBackoffTimerHandle.hpp"
#include "mocks/include/handles/MockTimerHandle.hpp"
#include <map>
#include <string>
#include <string_view>

namespace mocks
{
	class MockShared : public SharedInterface
	{
	public:
		explicit MockShared(std::function<int64_t()> getTimeUs);

		~MockShared() override = default;

	public:
		::Channel::ChannelMessageRegistratorInterface* GetChannelMessageRegistrator() override
		{
			return this->channelMessageRegistrator.get();
		}

		::Channel::ChannelNotifier* GetChannelNotifier() override
		{
			return this->channelNotifier.get();
		}

		TimerHandleInterface* CreateTimer(TimerHandleInterface::Listener* listener, std::string label) override;

		BackoffTimerHandleInterface* CreateBackoffTimer(
		  const BackoffTimerHandleInterface::BackoffTimerHandleOptions& options) override;

		int64_t GetTimeMs() override
		{
			return GetTimeUs() / 1000;
		}

		int64_t GetTimeUs() override
		{
			return this->getTimeUs();
		}

		/**
		 * @remarks
		 * - The Unix epoch is made to be the very clock given by argument, so that tests can
		 *   reason about a single set of values.
		 */
		int64_t GetTimeEpochMs() override
		{
			return Utils::Time::TimeUsToMs(GetTimeUs());
		}

		/**
		 * @remarks
		 * - There is no event loop here, and the clock given by argument only moves when the
		 *   test moves it, which is the very semantics of a time that stays put for the whole
		 *   iteration.
		 */
		uint64_t GetLoopTimeMs() override
		{
			return static_cast<uint64_t>(GetTimeMs());
		}

		/**
		 * @remarks
		 * - The NTP epoch is made to be the very clock given by argument, so that tests can
		 *   reason about a single set of values.
		 */
		int64_t GetNtpOffsetUs() override
		{
			return 0;
		}

	public:
		// Methods for testing.

		MockTimerHandle* GetTimer(const std::string_view label) const
		{
			const auto it = this->timers.find(std::string(label));

			if (it != this->timers.end())
			{
				auto* const timer = it->second;

				return timer;
			}
			else
			{
				return nullptr;
			}
		}

		MockBackoffTimerHandle* GetBackoffTimer(const std::string_view label) const
		{
			const auto it = this->backoffTimers.find(std::string(label));

			if (it != this->backoffTimers.end())
			{
				auto* const backoffTimer = it->second;

				return backoffTimer;
			}
			else
			{
				return nullptr;
			}
		}

	private:
		const std::function<int64_t()> getTimeUs;
		const std::unique_ptr<::Channel::ChannelSocket> channelSocket;
		const std::unique_ptr<mocks::Channel::MockChannelMessageRegistrator> channelMessageRegistrator;
		const std::unique_ptr<::Channel::ChannelNotifier> channelNotifier;
		std::map<std::string /*label*/, MockTimerHandle* /*timer*/> timers;
		std::map<std::string /*label*/, MockBackoffTimerHandle* /*backoffTimer*/> backoffTimers;
	};
} // namespace mocks

#endif
