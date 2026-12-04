#ifndef MS_RTC_KEY_FRAME_REQUEST_MANAGER_HPP
#define MS_RTC_KEY_FRAME_REQUEST_MANAGER_HPP

#include "common.hpp"
#include "handles/TimerHandleInterface.hpp"
#include "SharedInterface.hpp"
#include <ankerl/unordered_dense.h>

namespace RTC
{
	class PendingKeyFrameInfo : public TimerHandleInterface::Listener
	{
	public:
		class Listener
		{
		public:
			virtual ~Listener() = default;

		public:
			virtual void OnKeyFrameRequestTimeout(PendingKeyFrameInfo* pendingKeyFrameInfo) = 0;
		};

	public:
		PendingKeyFrameInfo(Listener* listener, SharedInterface* shared, uint32_t ssrc);

		~PendingKeyFrameInfo() override;

		uint32_t GetSsrc() const
		{
			return this->ssrc;
		}

		void SetRetryOnTimeout(bool retryOnTimeout);

		bool IsRetryOnTimeoutEnabled() const
		{
			return this->retryOnTimeout;
		}

		void Restart()
		{
			this->timer->Restart();
		}

	public:
		// Pure virtual methods inherited from TimerHandleInterface::Listener.

		void OnTimer(TimerHandleInterface* timer) override;

	private:
		Listener* const listener;
		const uint32_t ssrc;
		const std::unique_ptr<TimerHandleInterface> timer;
		bool retryOnTimeout{ true };
	};

	class KeyFrameRequestDelayer : public TimerHandleInterface::Listener
	{
	public:
		class Listener
		{
		public:
			virtual ~Listener() = default;

		public:
			virtual void OnKeyFrameDelayTimeout(KeyFrameRequestDelayer* keyFrameRequestDelayer) = 0;
		};

	public:
		KeyFrameRequestDelayer(Listener* listener, SharedInterface* shared, uint32_t ssrc, int64_t delayMs);

		~KeyFrameRequestDelayer() override;

		uint32_t GetSsrc() const
		{
			return this->ssrc;
		}

		bool IsKeyFrameRequested() const
		{
			return this->keyFrameRequested;
		}

		void SetKeyFrameRequested(bool keyFrameRequested);

	public:
		// Pure virtual methods inherited from TimerHandleInterface::Listener.

		void OnTimer(TimerHandleInterface* timer) override;

	private:
		Listener* const listener;
		const uint32_t ssrc;
		const std::unique_ptr<TimerHandleInterface> timer;
		bool keyFrameRequested{ false };
	};

	class KeyFrameRequestManager : public PendingKeyFrameInfo::Listener,
	                               public KeyFrameRequestDelayer::Listener
	{
	public:
		class Listener
		{
		public:
			virtual ~Listener() = default;

		public:
			virtual void OnKeyFrameNeeded(KeyFrameRequestManager* keyFrameRequestManager, uint32_t ssrc) = 0;
		};

	public:
		KeyFrameRequestManager(Listener* listener, SharedInterface* shared, int64_t keyFrameRequestDelayMs);

		~KeyFrameRequestManager() override;

		void KeyFrameNeeded(uint32_t ssrc);

		void ForceKeyFrameNeeded(uint32_t ssrc);

		void KeyFrameReceived(uint32_t ssrc);

	public:
		// Pure virtual methods inherited from PendingKeyFrameInfo::Listener.

		void OnKeyFrameRequestTimeout(PendingKeyFrameInfo* pendingKeyFrameInfo) override;

	public:
		// Pure virtual methods inherited from KeyFrameRequestDelayer::Listener.

		void OnKeyFrameDelayTimeout(KeyFrameRequestDelayer* keyFrameRequestDelayer) override;

	private:
		Listener* const listener;
		SharedInterface* const shared;
		/**
		 * 0 means disabled.
		 */
		const int64_t keyFrameRequestDelayMs;
		ankerl::unordered_dense::map<uint32_t, std::unique_ptr<PendingKeyFrameInfo>> mapSsrcPendingKeyFrameInfo;
		ankerl::unordered_dense::map<uint32_t, std::unique_ptr<KeyFrameRequestDelayer>>
		  mapSsrcKeyFrameRequestDelayer;
	};
} // namespace RTC

#endif
