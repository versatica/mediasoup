#ifndef MS_RTC_SVC_PRODUCER_STREAM_MANAGER_HPP
#define MS_RTC_SVC_PRODUCER_STREAM_MANAGER_HPP

#include "common.hpp"
#include "RTC/ProducerStreamManager.hpp"
#include <vector>

namespace RTC
{
	class SvcProducerStreamManager : public ProducerStreamManager
	{
	public:
		SvcProducerStreamManager(
		  const std::vector<RTC::RTP::Types::RtpEncodingParameters>& consumableRtpEncodings,
		  const RTC::ConsumerTypes::VideoLayers& preferredLayers,
		  std::unique_ptr<RTC::RTP::Codecs::EncodingContext> encodingContext,
		  RTC::RTP::Types::MediaKind kind,
		  bool keyFrameSupported,
		  Listener* listener,
		  SharedInterface* shared);

	public:
		RTC::ConsumerTypes::VideoLayers GetTargetLayers() const override
		{
			return this->encodingContext->GetTargetLayers();
		}

		int16_t GetCurrentSpatialLayer() const override
		{
			return this->encodingContext->GetCurrentSpatialLayer();
		}

		int16_t GetCurrentTemporalLayer() const override
		{
			return this->encodingContext->GetCurrentTemporalLayer();
		}

		std::vector<RTC::RTP::RtpStreamRecv*> GetProducerRtpStreams() const override;

		RTC::RTP::RtpStreamRecv* GetProducerCurrentRtpStream() const override;

		RTC::RTP::RtpStreamRecv* GetProducerTargetRtpStream() const override;

		bool IsPacketForCurrentStream(const RTC::RTP::Packet* /*packet*/) const override
		{
			return true;
		}

		void ProducerRtpStream(RTC::RTP::RtpStreamRecv* rtpStream, uint32_t mappedSsrc) override;

		void ProducerNewRtpStream(RTC::RTP::RtpStreamRecv* rtpStream, uint32_t mappedSsrc) override;

		void ProducerRtpStreamScore(
		  const RTC::RTP::RtpStreamRecv* rtpStream, uint8_t score, uint8_t previousScore) override;

		void ProducerRtcpSenderReport(const RTC::RTP::RtpStreamRecv* rtpStream, bool first) override;

		void ProducerSpatialLayerActivityChanged(
		  const RTC::RTP::RtpStreamRecv* rtpStream, uint8_t spatialLayer, bool isActive) override;

		RTC::BWE::BitrateAllocator::Candidate::BitrateOptions GetBitrateOptions(int64_t nowMs) const override;

		void SetBitrateOption(const RTC::BWE::BitrateAllocator::Candidate::BitrateOption& option) override;

		int64_t GetDesiredBitrate(int64_t nowMs) const override;

		RtpPacketProcessResult ProcessRtpPacket(
		  RTC::RTP::Packet* packet,
		  bool lastSentPacketHasMarker,
		  uint32_t clockRate,
		  uint32_t maxPacketTs) override;

		void RequestKeyFrame() override;

		void RequestKeyFrameForTargetSpatialLayer() override;

		void RequestKeyFrameForCurrentSpatialLayer() override;

		void UpdateTargetLayers(int16_t newTargetSpatialLayer, int16_t newTargetTemporalLayer) override;

		bool RecalculateTargetLayers(RTC::ConsumerTypes::VideoLayers& newTargetLayers) const override;

		void OnTransportConnected() override;

		void OnTransportDisconnected() override;

		void OnPaused() override;

		void OnResumed() override;

#ifdef MS_TEST
	public:
#else
	protected:
#endif
		bool IsActive() const override;

	private:
		/**
		 * Producer RTP stream (single stream for SVC).
		 */
		RTC::RTP::RtpStreamRecv* producerRtpStream{ nullptr };
	};
} // namespace RTC

#endif
