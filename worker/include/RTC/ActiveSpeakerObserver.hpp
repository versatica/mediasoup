#ifndef MS_RTC_ACTIVE_SPEAKER_OBSERVER_HPP
#define MS_RTC_ACTIVE_SPEAKER_OBSERVER_HPP

#include "common.hpp"
#include "handles/TimerHandleInterface.hpp"
#include "RTC/Producer.hpp"
#include "RTC/RTP/Packet.hpp"
#include "RTC/RtpObserver.hpp"
#include "SharedInterface.hpp"
#include <FBS/activeSpeakerObserver.h>
#include <ankerl/unordered_dense.h>
#include <string>
#include <vector>

namespace RTC
{
	/**
	 * Implementation of Dominant Speaker Identification for Multipoint
	 * Videoconferencing by Ilana Volfin and Israel Cohen. This implementation
	 * uses the RTP Audio Level extension from RFC-6464 for the input signal.
	 * This has been ported from DominantSpeakerIdentification.java in Jitsi:
	 * https://github.com/jitsi/jitsi-utils/blob/master/src/main/java/org/jitsi/utils/dsi/DominantSpeakerIdentification.java
	 */
	class ActiveSpeakerObserver : public RTC::RtpObserver, public TimerHandleInterface::Listener
	{
	private:
		static constexpr uint8_t RelativeSpeechActivitiesLen{ 3 };

	private:
		class Speaker
		{
		public:
			explicit Speaker(SharedInterface* shared);

		public:
			void EvalActivityScores();

			double GetActivityScore(uint8_t interval) const;

			void LevelChanged(uint32_t level, int64_t nowMs);

			void LevelTimedOut(int64_t nowMs);

		private:
			bool ComputeImmediates();

			bool ComputeLongs();

			bool ComputeMediums();

			void EvalImmediateActivityScore();

			void EvalMediumActivityScore();

			void EvalLongActivityScore();

			void UpdateMinLevel(uint8_t level);

		public:
			bool paused{ false };
			double immediateActivityScore;
			double mediumActivityScore;
			double longActivityScore;
			int64_t lastLevelChangeAtMs;

		private:
			uint8_t minLevel;
			uint8_t nextMinLevel;
			uint32_t nextMinLevelWindowLen{ 0 };
			std::vector<uint8_t> immediates;
			std::vector<uint8_t> mediums;
			std::vector<uint8_t> longs;
			std::vector<uint8_t> levels;
			size_t nextLevelIndex{ 0 };
		};

		class ProducerSpeaker
		{
		public:
			ProducerSpeaker(SharedInterface* shared, RTC::Producer* producer);

			~ProducerSpeaker();

		public:
			RTC::Producer* const producer;
			const std::unique_ptr<Speaker> speaker;
		};

	public:
		ActiveSpeakerObserver(
		  SharedInterface* shared,
		  const std::string& id,
		  RTC::RtpObserver::Listener* listener,
		  const FBS::ActiveSpeakerObserver::ActiveSpeakerObserverOptions* options);

		~ActiveSpeakerObserver() override;

	public:
		void AddProducer(RTC::Producer* producer) override;

		void RemoveProducer(RTC::Producer* producer) override;

		void ReceiveRtpPacket(RTC::Producer* producer, RTC::RTP::Packet* packet) override;

		void ProducerPaused(RTC::Producer* producer) override;

		void ProducerResumed(RTC::Producer* producer) override;

	protected:
		void Paused() override;

		void Resumed() override;

	private:
		void Update();

		bool CalculateActiveSpeaker();

		void TimeoutIdleLevels(int64_t nowMs);

	public:
		// Pure virtual methods inherited from TimerHandleInterface::Listener.

		void OnTimer(TimerHandleInterface* timer) override;

	private:
		double relativeSpeechActivities[ActiveSpeakerObserver::RelativeSpeechActivitiesLen]{};
		std::string dominantId;
		const std::unique_ptr<TimerHandleInterface> periodicTimer;
		const int64_t intervalMs;
		/**
		 * Map of ProducerSpeakers indexed by Producer id.
		 */
		ankerl::unordered_dense::map<std::string, std::unique_ptr<ProducerSpeaker>> mapProducerSpeakers;
		int64_t lastLevelIdleAtMs{ 0 };
	};
} // namespace RTC

#endif
