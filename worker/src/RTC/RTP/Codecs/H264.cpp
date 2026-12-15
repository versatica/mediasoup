#define MS_CLASS "RTC::RTP::Codecs::H264"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/RTP/Codecs/H264.hpp"
#include "Logger.hpp"
#include "RTC/RTP/Codecs/DependencyDescriptorPayloadDescriptor.hpp"
#include "Utils.hpp"

namespace RTC
{
	namespace RTP
	{
		namespace Codecs
		{
			/* Class methods. */

			H264::PayloadDescriptor* H264::Parse(const uint8_t* data, size_t len)
			{
				MS_TRACE();

				auto* const payloadDescriptor = new PayloadDescriptor();

				payloadDescriptor->isKeyFrame = IsKeyFrame(data, len);

				return payloadDescriptor;
			}

			bool H264::IsKeyFrame(const uint8_t* data, size_t len)
			{
				MS_TRACE();

				if (len < 2)
				{
					MS_WARN_DEV("ignoring payload with length < 2");

					return false;
				}

				const uint8_t nal = *data & 0x1F;

				switch (nal)
				{
					// Single NAL unit packet.
					// SPS (sequence parameter set).
					case 7:
					{
						return true;
					}

					// Aggregation packet.
					// STAP-A.
					case 24:
					{
						size_t offset{ 1 };

						len -= 1;

						// Iterate NAL units.
						while (len >= 3)
						{
							const auto naluSize  = Utils::Byte::Get2Bytes(data, offset);
							const uint8_t subnal = *(data + offset + sizeof(naluSize)) & 0x1F;

							if (subnal == 7)
							{
								return true;
							}

							// Check if there is room for the indicated NAL unit size.
							if (len < (naluSize + sizeof(naluSize)))
							{
								break;
							}

							offset += naluSize + sizeof(naluSize);
							len -= naluSize + sizeof(naluSize);
						}

						break;
					}

					// Fragmentation unit.
					// FU-A, FU-B.
					case 28:
					case 29:
					{
						const uint8_t subnal   = *(data + 1) & 0x1F;
						const uint8_t startBit = *(data + 1) & 0x80;

						if (subnal == 7 && startBit == 128)
						{
							return true;
						}

						break;
					}

					default:;
				}

				return false;
			}

			bool H264::ProcessRtpPacket(
			  RTP::Packet* packet, Codecs::DependencyDescriptor::Context& dependencyDescriptorContext)
			{
				MS_TRACE();

				std::unique_ptr<DependencyDescriptorPayloadDescriptor> dependencyDescriptorPayloadDescriptor;

				if (packet->HasDependencyDescriptor())
				{
					dependencyDescriptorPayloadDescriptor.reset(
					  DependencyDescriptorPayloadDescriptor::Parse(packet, dependencyDescriptorContext));

					// The descriptor could not be parsed.
					if (!dependencyDescriptorPayloadDescriptor)
					{
						return false;
					}
				}

				// NOTE: The payload descriptor of the codec is also parsed, for the
				// Consumers that did not negotiate the Dependency Descriptor RTP header
				// extension.
				const auto* const data = packet->GetPayload();
				const auto len         = packet->GetPayloadLength();

				std::unique_ptr<PayloadDescriptor> payloadDescriptor{ H264::Parse(data, len) };

				if (dependencyDescriptorPayloadDescriptor)
				{
					// NOTE: What frame a packet belongs to, which layer it carries and
					// where a remote peer may be switched into another one is told by the
					// Dependency Descriptor alone, since H264 packets carry none of it.
					// The Consumers that did not negotiate the extension must filter
					// layers all the same, so it is taken along here.
					if (payloadDescriptor)
					{
						payloadDescriptor->hasDependencyDescriptor = true;
						payloadDescriptor->frameNumber   = dependencyDescriptorPayloadDescriptor->frameNumber;
						payloadDescriptor->temporalLayer = dependencyDescriptorPayloadDescriptor->temporalLayer;
						payloadDescriptor->endOfFrame    = dependencyDescriptorPayloadDescriptor->endOfFrame;
						payloadDescriptor->temporalLayerSwitchPoints =
						  dependencyDescriptorPayloadDescriptor->GetTemporalLayerSwitchPoints();
					}

					packet->SetDependencyDescriptorPayloadDescriptorHandler(
					  std::make_unique<DependencyDescriptorPayloadDescriptorHandler>(
					    std::move(dependencyDescriptorPayloadDescriptor)));
				}

				if (!payloadDescriptor)
				{
					return true;
				}

				packet->SetPayloadDescriptorHandler(
				  std::make_unique<PayloadDescriptorHandler>(std::move(payloadDescriptor)));

				return true;
			}

			/* Instance methods. */

			void H264::PayloadDescriptor::Dump(int indentation) const
			{
				MS_TRACE();

				MS_DUMP_CLEAN(indentation, "<H264::PayloadDescriptor>");
				MS_DUMP_CLEAN(indentation, "  isKeyFrame: %s", this->isKeyFrame ? "true" : "false");
				MS_DUMP_CLEAN(
				  indentation,
				  "  hasDependencyDescriptor: %s",
				  this->hasDependencyDescriptor ? "true" : "false");
				MS_DUMP_CLEAN(indentation, "  frameNumber: %" PRIu16, this->frameNumber);
				MS_DUMP_CLEAN(indentation, "  temporalLayer: %" PRIu8, this->temporalLayer);
				MS_DUMP_CLEAN(indentation, "  endOfFrame: %s", this->endOfFrame ? "true" : "false");
				MS_DUMP_CLEAN(
				  indentation, "  temporalLayerSwitchPoints: %" PRIu8, this->temporalLayerSwitchPoints);
				MS_DUMP_CLEAN(indentation, "</H264::PayloadDescriptor>");
			}

			bool H264::PayloadDescriptor::IsSwitchPointForTemporalLayer(uint8_t temporalLayer) const
			{
				MS_TRACE();

				// A layer that no Dependency Descriptor can carry is one that no frame
				// can be switched into.
				if (temporalLayer >= DependencyDescriptor::MaxTemporalIds)
				{
					MS_WARN_DEV(
					  "temporal layer higher than the %" PRIu8
					  " a Dependency Descriptor can carry [temporalLayer:%" PRIu8 "]",
					  DependencyDescriptor::MaxTemporalIds,
					  temporalLayer);

					return false;
				}

				return (this->temporalLayerSwitchPoints & (uint32_t{ 1 } << temporalLayer)) != 0;
			}

			H264::PayloadDescriptorHandler::PayloadDescriptorHandler(
			  std::unique_ptr<H264::PayloadDescriptor> payloadDescriptor)
			  : payloadDescriptor(std::move(payloadDescriptor))
			{
				MS_TRACE();
			}

			bool H264::PayloadDescriptorHandler::Process(
			  Codecs::EncodingContext* encodingContext, RTP::Packet* /*packet*/, bool& /*marker*/)
			{
				MS_TRACE();

				auto* const context = static_cast<Codecs::H264::EncodingContext*>(encodingContext);

				MS_ASSERT(context->GetTargetTemporalLayer() >= 0, "target temporal layer cannot be -1");

				// H264 always has a single spatial layer (0).
				context->SetCurrentSpatialLayer(0);

				// Without a Dependency Descriptor the frames and the temporal layers of
				// the stream are unknown, so every packet goes out and the Consumer is
				// given the only layer there is.
				if (!this->payloadDescriptor->hasDependencyDescriptor)
				{
					context->SetCurrentTemporalLayer(0);

					return true;
				}

				const auto frameNumber         = this->payloadDescriptor->frameNumber;
				const auto packetTemporalLayer = this->payloadDescriptor->temporalLayer;

				// A reordered packet must be judged by the layer its frame was given
				// rather than by the current one, which may have changed since. Letting
				// it through on the new layer would forward a frame whose references
				// were dropped.
				//
				// NOTE: Not for a simulcast Consumer. There a stream switch brings frame
				// numbers of a different encoder, so they do not order against the ones
				// seen so far.
				const bool isOldPacket = !context->IsSimulcast() && context->IsOldFrameId(frameNumber);

				auto tmpTemporalLayer = isOldPacket ? context->GetTemporalLayerForFrameId(frameNumber)
				                                    : context->GetCurrentTemporalLayer();

				if (!isOldPacket)
				{
					context->UpdateMaxFrameId(frameNumber);
				}

				// Move the current temporal layer towards the target one. A reordered
				// packet takes no part in it, since it says nothing about what the
				// Consumer is being given now.
				if (!isOldPacket)
				{
					// Upgrade the current temporal layer if needed.
					//
					// NOTE: Only in a frame the Dependency Descriptor marks as a switch
					// point for the layer we move into, or in a key frame, which depends
					// on nothing and hence on nothing dropped. Otherwise we'd forward
					// frames that depend on frames we already dropped, which the endpoint
					// cannot decode.
					if (
					  context->GetTargetTemporalLayer() > tmpTemporalLayer &&
					  (this->payloadDescriptor->isKeyFrame ||
						 this->payloadDescriptor->IsSwitchPointForTemporalLayer(
					     static_cast<uint8_t>(context->GetTargetTemporalLayer()))))
					{
						tmpTemporalLayer = context->GetTargetTemporalLayer();
					}
					// Downgrade the current temporal layer if needed, at the end of a
					// frame of the target layer, so that the frame being forwarded is not
					// cut in half.
					else if (
					  context->GetTargetTemporalLayer() < tmpTemporalLayer &&
					  std::cmp_equal(packetTemporalLayer, context->GetTargetTemporalLayer()) &&
					  this->payloadDescriptor->endOfFrame)
					{
						tmpTemporalLayer = packetTemporalLayer;
					}
				}

				// Filter temporal layers higher than the current one.
				if (std::cmp_greater(packetTemporalLayer, tmpTemporalLayer))
				{
					return false;
				}

				// Take note of the layer change, along with the frame it happens at, so
				// that packets reordered across it are judged by the layer their own
				// frame was given.
				if (!isOldPacket && tmpTemporalLayer != context->GetCurrentTemporalLayer())
				{
					context->SetCurrentTemporalLayer(tmpTemporalLayer, frameNumber);
				}

				return true;
			}
		} // namespace Codecs
	} // namespace RTP
} // namespace RTC
