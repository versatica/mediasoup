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

				// NOTE: The temporal layer is taken from the Dependency Descriptor, since
				// H264 packets do not tell it and those Consumers must filter layers all
				// the same.
				uint8_t temporalLayer{ 0 };

				// NOTE: The payload descriptor of the codec is also parsed, for the
				// Consumers that did not negotiate the Dependency Descriptor RTP header
				// extension.
				if (packet->HasDependencyDescriptor())
				{
					std::unique_ptr<DependencyDescriptorPayloadDescriptor> dependencyDescriptorPayloadDescriptor{
						DependencyDescriptorPayloadDescriptor::Parse(packet, dependencyDescriptorContext)
					};

					// The descriptor could not be parsed.
					if (!dependencyDescriptorPayloadDescriptor)
					{
						return false;
					}

					temporalLayer = dependencyDescriptorPayloadDescriptor->temporalLayer;

					packet->SetDependencyDescriptorPayloadDescriptorHandler(
					  std::make_unique<DependencyDescriptorPayloadDescriptorHandler>(
					    std::move(dependencyDescriptorPayloadDescriptor)));
				}

				const auto* const data        = packet->GetPayload();
				const auto len                = packet->GetPayloadLength();
				auto* const payloadDescriptor = H264::Parse(data, len);

				if (!payloadDescriptor)
				{
					return true;
				}

				payloadDescriptor->temporalLayer = temporalLayer;

				packet->SetPayloadDescriptorHandler(
				  std::make_unique<PayloadDescriptorHandler>(payloadDescriptor));

				return true;
			}

			/* Instance methods. */

			void H264::PayloadDescriptor::Dump(int indentation) const
			{
				MS_TRACE();

				MS_DUMP_CLEAN(indentation, "<H264::PayloadDescriptor>");
				MS_DUMP_CLEAN(indentation, "  temporalLayer: %" PRIu8, this->temporalLayer);
				MS_DUMP_CLEAN(indentation, "  isKeyFrame: %s", this->isKeyFrame ? "true" : "false");
				MS_DUMP_CLEAN(indentation, "</H264::PayloadDescriptor>");
			}

			H264::PayloadDescriptorHandler::PayloadDescriptorHandler(H264::PayloadDescriptor* payloadDescriptor)
			  : payloadDescriptor(payloadDescriptor)
			{
				MS_TRACE();
			}

			bool H264::PayloadDescriptorHandler::Process(
			  Codecs::EncodingContext* encodingContext, RTP::Packet* /*packet*/, bool& /*marker*/)
			{
				MS_TRACE();

				auto* const context = static_cast<Codecs::H264::EncodingContext*>(encodingContext);

				MS_ASSERT(context->GetTargetTemporalLayer() >= 0, "target temporal layer cannot be -1");

				// Filter temporal layers higher than the target one.
				if (std::cmp_greater(this->payloadDescriptor->temporalLayer, context->GetTargetTemporalLayer()))
				{
					return false;
				}

				// H264 always has a single spatial layer (0).
				context->SetCurrentSpatialLayer(0);

				// Update/fix current temporal layer.
				if (std::cmp_greater(this->payloadDescriptor->temporalLayer, context->GetCurrentTemporalLayer()))
				{
					context->SetCurrentTemporalLayer(this->payloadDescriptor->temporalLayer);
				}

				if (context->GetCurrentTemporalLayer() > context->GetTargetTemporalLayer())
				{
					context->SetCurrentTemporalLayer(context->GetTargetTemporalLayer());
				}

				return true;
			}
		} // namespace Codecs
	} // namespace RTP
} // namespace RTC
