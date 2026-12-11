#define MS_CLASS "RTC::RTP::Codecs::VP8"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/RTP/Codecs/VP8.hpp"
#include "Logger.hpp"
#include "RTC/RTP/Codecs/DependencyDescriptorPayloadDescriptor.hpp"
#include <cstring> // std::memcpy()

namespace RTC
{
	namespace RTP
	{
		namespace Codecs
		{
			/* Class methods. */

			VP8::PayloadDescriptor* VP8::Parse(const uint8_t* data, size_t len)
			{
				MS_TRACE();

				if (len < 1)
				{
					MS_WARN_DEV("ignoring empty payload");

					return nullptr;
				}

				auto payloadDescriptor = std::make_unique<PayloadDescriptor>();

				size_t offset{ 0 };
				uint8_t byte = data[offset];

				payloadDescriptor->extended       = (uint32_t{ byte } >> 7) & 0x01;
				payloadDescriptor->nonReference   = (uint32_t{ byte } >> 5) & 0x01;
				payloadDescriptor->start          = (uint32_t{ byte } >> 4) & 0x01;
				payloadDescriptor->partitionIndex = byte & 0x07;

				if (payloadDescriptor->extended)
				{
					if (len < ++offset + 1)
					{
						MS_WARN_DEV("ignoring invalid payload (2)");

						return nullptr;
					}

					byte = data[offset];

					payloadDescriptor->i = (uint32_t{ byte } >> 7) & 0x01;
					payloadDescriptor->l = (uint32_t{ byte } >> 6) & 0x01;
					payloadDescriptor->t = (uint32_t{ byte } >> 5) & 0x01;
					payloadDescriptor->k = (uint32_t{ byte } >> 4) & 0x01;
				}

				if (payloadDescriptor->i)
				{
					if (len < ++offset + 1)
					{
						MS_WARN_DEV("ignoring invalid payload (3)");

						return nullptr;
					}

					byte = data[offset];

					if ((byte & 0x80) != 0)
					{
						if (len < ++offset + 1)
						{
							MS_WARN_DEV("ignoring invalid payload (4)");

							return nullptr;
						}

						payloadDescriptor->hasTwoBytesPictureId = true;
						payloadDescriptor->pictureId            = (uint32_t{ byte } & 0x7F) << 8;
						payloadDescriptor->pictureId += data[offset];
					}
					else
					{
						payloadDescriptor->pictureId = byte & 0x7F;
					}

					payloadDescriptor->hasPictureId = true;
				}

				if (payloadDescriptor->l)
				{
					if (len < ++offset + 1)
					{
						MS_WARN_DEV("ignoring invalid payload (5)");

						return nullptr;
					}

					payloadDescriptor->hasTl0PictureIndex = true;
					payloadDescriptor->tl0PictureIndex    = data[offset];
				}

				if (payloadDescriptor->t || payloadDescriptor->k)
				{
					if (len < ++offset + 1)
					{
						MS_WARN_DEV("ignoring invalid payload (6)");

						return nullptr;
					}

					byte = data[offset];

					payloadDescriptor->hasTlIndex = true;
					payloadDescriptor->tlIndex    = (uint32_t{ byte } >> 6) & 0x03;
					payloadDescriptor->y          = (uint32_t{ byte } >> 5) & 0x01;
					payloadDescriptor->keyIndex   = byte & 0x1F;
				}

				if (
				  // NOLINTNEXTLINE(bugprone-inc-dec-in-conditions)
				  (len >= ++offset + 1) && payloadDescriptor->start &&
				  payloadDescriptor->partitionIndex == 0 && (!(data[offset] & 0x01)) // Inverse Keyframe bit.
				)
				{
					payloadDescriptor->isKeyFrame = true;
				}

				return payloadDescriptor.release();
			}

			bool VP8::ProcessRtpPacket(
			  RTP::Packet* packet,
			  Codecs::DependencyDescriptor::Context& dependencyDescriptorContext,
			  Codecs::PictureIdUnwrapper& pictureIdUnwrapper)
			{
				MS_TRACE();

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

					packet->SetDependencyDescriptorPayloadDescriptorHandler(
					  std::make_unique<DependencyDescriptorPayloadDescriptorHandler>(
					    std::move(dependencyDescriptorPayloadDescriptor)));
				}

				auto* const data = packet->GetPayload();
				const auto len   = packet->GetPayloadLength();

				std::unique_ptr<PayloadDescriptor> payloadDescriptor{ VP8::Parse(data, len) };

				if (!payloadDescriptor)
				{
					// A padding only packet carries no payload descriptor. Any other packet
					// that has an unparseable one is not forwarded.
					return len == 0;
				}

				if (payloadDescriptor->hasPictureId)
				{
					// Extend the pictureId into the 15 bits, that is, carrying the cycles a 7
					// bits one has already wrapped.
					//
					// NOTE: The field is widened below, which hides the width the sender
					// used, so the extended value is written into it. A pipe Consumer does
					// not rewrite the pictureId, so the worker at the other end would
					// otherwise be given a 15 bits field holding a value that wraps every 128
					// pictures.
					const auto pictureId = pictureIdUnwrapper.Unwrap(
					  payloadDescriptor->pictureId, payloadDescriptor->hasTwoBytesPictureId);

					// Modify the RtpPacket payload in order to always have two byte
					// pictureId, which is what an extended one takes and what `Encode()`
					// writes into it.
					if (!payloadDescriptor->hasTwoBytesPictureId)
					{
						// Shift the RTP payload one byte from the beginning of the pictureId
						// field. The packet is not forwarded if it has no room for it, since
						// every Consumer writes a 15 bits pictureId into it from here on.
						if (!packet->ShiftPayload(2, 1))
						{
							return false;
						}

						// Set the two byte pictureId marker bit.
						data[2] = 0x80;
					}

					// Write the extended pictureId if it changed, which happens if a 7 bits
					// one has already wrapped or a sender has just widened it to 15 bits.
					if (pictureId != payloadDescriptor->pictureId)
					{
						payloadDescriptor->Encode(data, pictureId, payloadDescriptor->tl0PictureIndex);

						payloadDescriptor->pictureId = pictureId;
					}
				}

				// NOTE: Set once the packet carries what the descriptor says, so that a
				// packet that could not be widened is left with none.
				packet->SetPayloadDescriptorHandler(
				  std::make_unique<PayloadDescriptorHandler>(std::move(payloadDescriptor)));

				return true;
			}

			/* Instance methods. */

			void VP8::PayloadDescriptor::Dump(int indentation) const
			{
				MS_TRACE();

				MS_DUMP_CLEAN(indentation, "<VP8::PayloadDescriptor>");
				MS_DUMP_CLEAN(
				  indentation,
				  "  i:%" PRIu8 "|l:%" PRIu8 "|t:%" PRIu8 "|k:%" PRIu8,
				  this->i,
				  this->l,
				  this->t,
				  this->k);
				MS_DUMP_CLEAN(indentation, "  extended: %" PRIu8, this->extended);
				MS_DUMP_CLEAN(indentation, "  nonReference: %" PRIu8, this->nonReference);
				MS_DUMP_CLEAN(indentation, "  start: %" PRIu8, this->start);
				MS_DUMP_CLEAN(indentation, "  partitionIndex: %" PRIu8, this->partitionIndex);
				MS_DUMP_CLEAN(indentation, "  pictureId: %" PRIu16, this->pictureId);
				MS_DUMP_CLEAN(indentation, "  tl0PictureIndex: %" PRIu8, this->tl0PictureIndex);
				MS_DUMP_CLEAN(indentation, "  tlIndex: %" PRIu8, this->tlIndex);
				MS_DUMP_CLEAN(indentation, "  y: %" PRIu8, this->y);
				MS_DUMP_CLEAN(indentation, "  keyIndex: %" PRIu8, this->keyIndex);
				MS_DUMP_CLEAN(indentation, "  isKeyFrame: %s", this->isKeyFrame ? "true" : "false");
				MS_DUMP_CLEAN(indentation, "  hasPictureId: %s", this->hasPictureId ? "true" : "false");
				MS_DUMP_CLEAN(
				  indentation, "  hasTwoBytesPictureId: %s", this->hasTwoBytesPictureId ? "true" : "false");
				MS_DUMP_CLEAN(
				  indentation, "  hasTl0PictureIndex: %s", this->hasTl0PictureIndex ? "true" : "false");
				MS_DUMP_CLEAN(indentation, "  hasTlIndex: %s", this->hasTlIndex ? "true" : "false");
				MS_DUMP_CLEAN(indentation, "</VP8::PayloadDescriptor>");
			}

			void VP8::PayloadDescriptor::Encode(uint8_t* data, uint16_t pictureId, uint8_t tl0PictureIndex) const
			{
				MS_TRACE();

				if (data == nullptr)
				{
					MS_ABORT("data is nullptr");
				}

				// Nothing to do.
				if (!this->extended)
				{
					return;
				}

				data += 2;

				if (this->i)
				{
					const uint16_t netPictureId = htons(pictureId);

					std::memcpy(data, std::addressof(netPictureId), 2);
					data[0] |= 0x80;
					data += 2;
				}

				if (this->l)
				{
					*data = tl0PictureIndex;
				}
			}

			void VP8::PayloadDescriptor::Restore(uint8_t* data) const
			{
				MS_TRACE();

				if (this->hasPictureId && this->hasTl0PictureIndex)
				{
					Encode(data, this->pictureId, this->tl0PictureIndex);
				}
			}

			void VP8::PayloadDescriptor::Encoder::Encode(
			  uint8_t* data, const PayloadDescriptor* payloadDescriptor) const
			{
				MS_TRACE();

				payloadDescriptor->Encode(
				  data, this->encodingData.pictureId, this->encodingData.tl0PictureIndex);
			}

			VP8::PayloadDescriptorHandler::PayloadDescriptorHandler(
			  std::unique_ptr<VP8::PayloadDescriptor> payloadDescriptor)
			  : payloadDescriptor(std::move(payloadDescriptor))
			{
				MS_TRACE();
			}

			bool VP8::PayloadDescriptorHandler::Process(
			  Codecs::EncodingContext* encodingContext, RTP::Packet* packet, bool& /*marker*/)
			{
				MS_TRACE();

				auto* const context = static_cast<Codecs::VP8::EncodingContext*>(encodingContext);

				MS_ASSERT(context->GetTargetTemporalLayer() >= 0, "target temporal layer cannot be -1");

				// Check if the payload should contain temporal layer info.
				if (context->GetTemporalLayers() > 1 && !this->payloadDescriptor->hasTlIndex)
				{
					MS_WARN_DEV("stream is supposed to have >1 temporal layers but does not have TlIndex field");
				}

				// NOTE: `ProcessRtpPacket()` already extended the pictureId into the 15
				// bits, so it is used as it comes from here on.

				// Check whether pictureId and tl0PictureIndex sync is required.
				if (
				  context->syncRequired && this->payloadDescriptor->hasPictureId &&
				  this->payloadDescriptor->hasTl0PictureIndex)
				{
					context->pictureIdManager.Sync(this->payloadDescriptor->pictureId - 1);
					context->tl0PictureIndexManager.Sync(this->payloadDescriptor->tl0PictureIndex - 1);

					context->syncRequired = false;
				}

				// VP8 always has a single spatial layer (0).
				context->SetCurrentSpatialLayer(0);

				// A stream that does not tell the temporal layer of its pictures has a
				// single one, so there is nothing to filter and nothing to move.
				if (!this->payloadDescriptor->hasTlIndex)
				{
					context->SetCurrentTemporalLayer(0);
				}
				else
				{
					// Where the packet stands with respect to the newest picture seen. The
					// layers only move at a picture never seen before, so a packet of the
					// newest one follows what was decided for it and a reordered one is
					// judged by the layer its own picture was given.
					const bool isNewPicture =
					  !this->payloadDescriptor->hasPictureId ||
					  RTC::SeqManager<uint16_t, VP8::FrameIdLength>::IsSeqHigherThan(
					    this->payloadDescriptor->pictureId, context->pictureIdManager.GetMaxInput());
					const bool isOldPicture =
					  this->payloadDescriptor->hasPictureId &&
					  RTC::SeqManager<uint16_t, VP8::FrameIdLength>::IsSeqLowerThan(
					    this->payloadDescriptor->pictureId, context->pictureIdManager.GetMaxInput());

					auto tmpTemporalLayer = context->GetCurrentTemporalLayer();

					// Move the current temporal layer towards the target one, which only a
					// picture never seen before does, so that what is decided holds for
					// every packet of the picture being forwarded.
					if (isNewPicture)
					{
						// Upgrade the current temporal layer if needed.
						//
						// NOTE: Only where nothing already dropped can be referenced. A
						// picture of the target layer marked as a layer sync point only
						// depends on the layers below it, which are being forwarded, and a
						// key frame refreshes every reference buffer, so it depends on
						// nothing at all. The key frame also covers the encoders that never
						// mark a layer sync point.
						if (
						  context->GetTargetTemporalLayer() > tmpTemporalLayer &&
						  (this->payloadDescriptor->isKeyFrame ||
							 (std::cmp_equal(this->payloadDescriptor->tlIndex, context->GetTargetTemporalLayer()) &&
							  this->payloadDescriptor->y)))
						{
							tmpTemporalLayer = context->GetTargetTemporalLayer();
						}
						// Downgrade the current temporal layer if needed.
						//
						// NOTE: In a picture of the target layer too, which is one that goes
						// out, so that the change is always taken note of on a packet the
						// Consumer is given and never on a dropped one.
						else if (
						  context->GetTargetTemporalLayer() < tmpTemporalLayer &&
						  std::cmp_equal(this->payloadDescriptor->tlIndex, context->GetTargetTemporalLayer()))
						{
							tmpTemporalLayer = context->GetTargetTemporalLayer();
						}
					}

					// Filter temporal layers higher than the current one. A picture goes out
					// whole or not at all, since the layer does not move within one.
					const int16_t temporalLayerForPicture =
					  isOldPicture ? context->GetTemporalLayerForFrameId(this->payloadDescriptor->pictureId)
						             : tmpTemporalLayer;

					if (std::cmp_greater(this->payloadDescriptor->tlIndex, temporalLayerForPicture))
					{
						// Take note that the picture is not forwarded, which drops the rest of
						// its packets too and keeps the pictureIds the endpoint is given
						// consecutive.
						if (isNewPicture && this->payloadDescriptor->hasPictureId)
						{
							context->pictureIdManager.Drop(this->payloadDescriptor->pictureId);

							if (this->payloadDescriptor->hasTl0PictureIndex && this->payloadDescriptor->tlIndex == 0)
							{
								context->tl0PictureIndexManager.Drop(this->payloadDescriptor->tl0PictureIndex);
							}
						}

						return false;
					}

					// Take note of the layer change, along with the picture it happens at, so
					// that packets reordered across it are judged by the layer their own
					// picture was given.
					if (tmpTemporalLayer != context->GetCurrentTemporalLayer())
					{
						context->SetCurrentTemporalLayer(tmpTemporalLayer, this->payloadDescriptor->pictureId);
					}
				}

				// Update pictureId and tl0PictureIndex values.
				uint16_t pictureId;
				uint8_t tl0PictureIndex;

				// Do not send a dropped pictureId.
				if (
				  this->payloadDescriptor->hasPictureId &&
				  !context->pictureIdManager.Input(this->payloadDescriptor->pictureId, pictureId))
				{
					return false;
				}

				// Do not send a dropped tl0PictureIndex.
				if (
				  this->payloadDescriptor->hasTl0PictureIndex &&
				  !context->tl0PictureIndexManager.Input(
				    this->payloadDescriptor->tl0PictureIndex, tl0PictureIndex))
				{
					return false;
				}

				if (this->payloadDescriptor->hasPictureId && this->payloadDescriptor->hasTl0PictureIndex)
				{
					this->payloadDescriptor->Encode(packet->GetPayload(), pictureId, tl0PictureIndex);

					// Leave the Consumer how this packet was rewritten for it.
					auto encoder =
					  std::make_unique<VP8::PayloadDescriptor::Encoder>(VP8::PayloadDescriptor::EncodingData{
					    .pictureId = pictureId, .tl0PictureIndex = tl0PictureIndex });

					encoder->preferDependencyDescriptor = context->PrefersDependencyDescriptor();

					context->encoder = std::move(encoder);
				}

				return true;
			}

			void VP8::PayloadDescriptorHandler::Encode(
			  RTP::Packet* packet, Codecs::PayloadDescriptor::Encoder* encoder)
			{
				MS_TRACE();

				const auto* const vp8Encoder = static_cast<const VP8::PayloadDescriptor::Encoder*>(encoder);

				vp8Encoder->Encode(packet->GetPayload(), this->payloadDescriptor.get());
			}

			void VP8::PayloadDescriptorHandler::Restore(RTP::Packet* packet)
			{
				MS_TRACE();

				if (this->payloadDescriptor->hasPictureId && this->payloadDescriptor->hasTl0PictureIndex)
				{
					this->payloadDescriptor->Restore(packet->GetPayload());
				}
			}
		} // namespace Codecs
	} // namespace RTP
} // namespace RTC
