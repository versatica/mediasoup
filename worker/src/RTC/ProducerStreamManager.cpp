#define MS_CLASS "RTC::ProducerStreamManager"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/ProducerStreamManager.hpp"
#include "Logger.hpp"

namespace RTC
{
	/* Instance methods. */

	ProducerStreamManager::ProducerStreamManager(
	  const std::vector<RTC::RTP::Types::RtpEncodingParameters>& consumableRtpEncodings,
	  const RTC::ConsumerTypes::VideoLayers& preferredLayers,
	  std::unique_ptr<RTC::RTP::Codecs::EncodingContext> encodingContext,
	  RTC::RTP::Types::MediaKind kind,
	  bool keyFrameSupported,
	  Listener* listener,
	  SharedInterface* shared)
	  : listener(listener),
	    shared(shared),
	    keyFrameSupported(keyFrameSupported),
	    kind(kind),
	    consumableRtpEncodings(consumableRtpEncodings),
	    encodingContext(std::move(encodingContext)),
	    preferredLayers(preferredLayers)
	{
		MS_TRACE();
	}

	void ProducerStreamManager::SetPreferredLayers(const RTC::ConsumerTypes::VideoLayers& layers)
	{
		MS_TRACE();

		this->preferredLayers = layers;
	}

	void ProducerStreamManager::ProducerSpatialLayerActivityChanged(
	  const RTC::RTP::RtpStreamRecv* /*rtpStream*/, uint8_t /*spatialLayer*/, bool /*isActive*/)
	{
		MS_TRACE();
	}

	void ProducerStreamManager::SetBweManaged(bool bweManaged)
	{
		MS_TRACE();

		this->bweManaged = bweManaged;
	}

	void ProducerStreamManager::MayChangeLayers()
	{
		MS_TRACE();

		RTC::ConsumerTypes::VideoLayers newTargetLayers;

		if (RecalculateTargetLayers(newTargetLayers))
		{
			// With an allocation running, which layers are actually run at is its
			// decision, so all this asks for is a round. Without one there is nobody to
			// ask, so what was worked out is applied here.
			if (this->bweManaged)
			{
				this->listener->OnProducerStreamManagerNeedBitrateChange();
			}
			else
			{
				UpdateTargetLayers(newTargetLayers.spatial, newTargetLayers.temporal);
			}
		}
	}

	std::optional<size_t> ProducerStreamManager::GetCurrentBitrateOption(
	  const std::vector<RTC::BWE::BitrateAllocator::Candidate::BitrateOption>& options) const
	{
		MS_TRACE();

		if (!this->bitrateAllocated)
		{
			return std::nullopt;
		}

		const auto targetLayers = GetTargetLayers();

		for (size_t idx{ 0 }; idx < options.size(); ++idx)
		{
			if (options.at(idx).layers == targetLayers)
			{
				return idx;
			}
		}

		return std::nullopt;
	}
} // namespace RTC
