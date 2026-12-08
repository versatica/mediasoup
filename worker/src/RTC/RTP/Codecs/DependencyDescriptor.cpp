#define MS_CLASS "RTC::RTP::Codecs::DependencyDescriptor"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/RTP/Codecs/DependencyDescriptor.hpp"
#include "Logger.hpp"
#include "RTC/Consts.hpp"
#include "RTC/RTP/Packet.hpp"
#include <bitset>
#include <cstring> // std::memset()
#include <limits>  // std::numeric_limits

namespace RTC
{
	namespace RTP
	{
		namespace Codecs
		{
			/* Static. */

			// Bit offset of the template dependency structure, that is, right after the
			// mandatory descriptor fields and the extended descriptor field flags.
			static constexpr uint32_t TemplateDependencyStructureOffset{ 29 };
			// Where a rewritten descriptor is built before being written into the packet.
			static thread_local uint8_t RewriteBuffer[Consts::TwoByteRtpExtensionMaxLength];

			/* Class variables. */

			const ankerl::unordered_dense::map<DependencyDescriptor::DecodeTargetIndication, std::string>
			  // NOLINTNEXTLINE(bugprone-throwing-static-initialization)
			  DependencyDescriptor::Dti2String = {
				  { DependencyDescriptor::DecodeTargetIndication::NOT_PRESENT, "-" },
				  { DependencyDescriptor::DecodeTargetIndication::DISCARDABLE, "D" },
				  { DependencyDescriptor::DecodeTargetIndication::SWITCH,      "S" },
				  { DependencyDescriptor::DecodeTargetIndication::REQUIRED,    "R" }
			};

			/* Class methods. */

			DependencyDescriptor* DependencyDescriptor::Parse(const uint8_t* data, size_t len, Context& context)
			{
				MS_TRACE();

				if (len < 3)
				{
					MS_WARN_DEV("ignoring payload with length < 3");

					return nullptr;
				}

				if (len > Consts::TwoByteRtpExtensionMaxLength)
				{
					MS_WARN_DEV("ignoring payload with length > %" PRIu8, Consts::TwoByteRtpExtensionMaxLength);

					return nullptr;
				}

				if (context.templateDependencyStructure == nullptr)
				{
					context.templateDependencyStructure = std::make_shared<TemplateDependencyStructure>();
				}

				auto dependencyDescriptor =
				  std::make_unique<DependencyDescriptor>(data, len, context.templateDependencyStructure);

				if (!dependencyDescriptor->ReadMandatoryDescriptorFields())
				{
					MS_WARN_DEV("failed to read mandatory fields");

					return nullptr;
				}

				if (len > 3 && !dependencyDescriptor->ReadExtendedDescriptorFields())
				{
					MS_WARN_DEV("failed to read extended fields");

					return nullptr;
				}

				if (!dependencyDescriptor->ReadFrameDependencyDefinition())
				{
					MS_WARN_DEV("failed to read frame dependency definition");

					return nullptr;
				}

				// Unwrap the frame number so that frames can be ordered despite the 16
				// bits of the field wrapping around.
				const auto unwrappedFrameNumber =
				  context.frameNumberUnwrapper.Unwrap(dependencyDescriptor->frameNumber);

				// Update the template dependency structure if needed.
				if (dependencyDescriptor->templateDependencyStructurePresent)
				{
					// A structure may only be given in the first packet of its frame.
					if (!dependencyDescriptor->startOfFrame)
					{
						MS_WARN_TAG(
						  codec, "template dependency structure in a packet that does not start its frame");

						return nullptr;
					}

					// A structure only counts if its frame is not older than the one that
					// brought the structure in use.
					if (
					  context.unwrappedStructureFrameNumber.has_value() &&
					  unwrappedFrameNumber < context.unwrappedStructureFrameNumber.value())
					{
						MS_DEBUG_DEV(
						  "ignoring a template dependency structure older than the one in use [frame:%" PRIi64
						  ", structure frame:%" PRIi64 "]",
						  unwrappedFrameNumber.GetValue(),
						  context.unwrappedStructureFrameNumber.value().GetValue());
					}
					else
					{
						context.templateDependencyStructure = dependencyDescriptor->templateDependencyStructure;
						context.unwrappedStructureFrameNumber = unwrappedFrameNumber;
					}
				}

				return dependencyDescriptor.release();
			}

			/* Instance methods. */

			DependencyDescriptor::DependencyDescriptor(
			  const uint8_t* data,
			  size_t len,
			  std::shared_ptr<TemplateDependencyStructure> templateDependencyStructure)
			  : templateDependencyStructure(std::move(templateDependencyStructure)),
			    bitReader(data, len),
			    length(static_cast<uint8_t>(len))
			{
				MS_TRACE();
			}

			void DependencyDescriptor::Dump(int indentation) const
			{
				MS_TRACE();

				MS_DUMP_CLEAN(indentation, "<DependencyDescriptor>");
				MS_DUMP_CLEAN(indentation, "  startOfFrame: %s", this->startOfFrame ? "true" : "false");
				MS_DUMP_CLEAN(indentation, "  endOfFrame: %s", this->endOfFrame ? "true" : "false");
				MS_DUMP_CLEAN(indentation, "  frameDependencyTemplateId: %u", this->frameDependencyTemplateId);
				MS_DUMP_CLEAN(indentation, "  frameNumber: %u", this->frameNumber);
				MS_DUMP_CLEAN(indentation, "  templateId: %u", this->templateId);
				MS_DUMP_CLEAN(indentation, "  spatialLayer: %u", this->spatialLayer);
				MS_DUMP_CLEAN(indentation, "  temporalLayer: %u", this->temporalLayer);

				if (this->templateDependencyStructurePresent)
				{
					MS_DUMP_CLEAN(indentation + 1, "<TemplateDependencyStructure>");
					MS_DUMP_CLEAN(
					  indentation + 1, "  spatialLayers: %u", this->templateDependencyStructure->spatialLayers);
					MS_DUMP_CLEAN(
					  indentation + 1, "  temporalLayers: %u", this->templateDependencyStructure->temporalLayers);
					MS_DUMP_CLEAN(
					  indentation + 1,
					  "  templateIdOffset: %u",
					  this->templateDependencyStructure->templateIdOffset);
					MS_DUMP_CLEAN(
					  indentation + 1,
					  "  decodeTargetCount: %u",
					  this->templateDependencyStructure->decodeTargetCount);
					MS_DUMP_CLEAN(indentation + 2, "<TemplateLayers>");

					for (const auto& layer : this->templateDependencyStructure->templateLayers)
					{
						MS_DUMP_CLEAN(indentation + 3, "<FrameDependencyTemplate>");
						MS_DUMP_CLEAN(indentation + 3, "  spatialLayerId: %u", layer.spatialLayer);
						MS_DUMP_CLEAN(indentation + 3, "  temporalLayerId: %u", layer.temporalLayer);

						std::string dtis;

						for (const auto& dti : layer.decodeTargetIndications)
						{
							dtis += DependencyDescriptor::Dti2String.at(dti);
						}

						MS_DUMP_CLEAN(indentation + 3, "  decodeTargetIndications: %s", dtis.c_str());

						std::string fdiffs;

						for (const auto& fdiff : layer.frameDiffs)
						{
							if (!fdiffs.empty())
							{
								fdiffs += ',';
							}

							fdiffs += std::to_string(fdiff);
						}

						MS_DUMP_CLEAN(indentation + 3, "  frameDiffs: %s", fdiffs.c_str());

						std::string fdiffChains;

						for (const auto& fdiffChain : layer.frameDiffChains)
						{
							if (!fdiffChains.empty())
							{
								fdiffChains += ',';
							}

							fdiffChains += std::to_string(fdiffChain);
						}

						MS_DUMP_CLEAN(indentation + 3, "  frameDiffChains: %s", fdiffChains.c_str());
						MS_DUMP_CLEAN(indentation + 3, "</FrameDependencyTemplate>");
					}

					MS_DUMP_CLEAN(indentation + 2, "</TemplateLayers>");
					MS_DUMP_CLEAN(indentation + 1, "</TemplateDependencyStructure>");
				}

				if (this->activeDecodeTargetsBitmask.has_value())
				{
					MS_DUMP_CLEAN(
					  indentation + 1,
					  "activeDecodeTargetsBitmask: %s",
					  std::bitset<32>(this->activeDecodeTargetsBitmask.value()).to_string().c_str());
				}

				MS_DUMP_CLEAN(indentation, "</DependencyDescriptor>");
			}

			bool DependencyDescriptor::Rewrite(const RewriteParams& params, RTP::Packet* packet)
			{
				MS_TRACE();

				// Nothing to change, so the endpoint is given the descriptor just as it
				// was received, undoing a previous rewrite if any.
				if (
				  (!params.frameNumber.has_value() || params.frameNumber == this->frameNumber) &&
				  (!params.activeDecodeTargetsBitmask.has_value() ||
					 (this->activeDecodeTargetsPresent &&
					  this->activeDecodeTargetsBitmask == params.activeDecodeTargetsBitmask)))
				{
					Restore(packet);

					return true;
				}

				// NOTE: The buffer is reused across calls. `Write()` zeroes the bytes it
				// fills and only those are read back, so nothing is left over from a
				// previous one.
				auto len = Write(params, RewriteBuffer);

				// NOTE: Marked as rewritten only once it's written, since the packet
				// refuses a descriptor that doesn't fit and then keeps the one it had.
				if (len != 0 && packet->UpdateDependencyDescriptor(RewriteBuffer, len))
				{
					this->rewritten = true;

					return true;
				}

				// It did not fit, which only the active decode targets bitmask can cause
				// since everything else is rewritten in place. Drop it and keep the frame
				// numbers going on, which the endpoint needs to decode anything at all,
				// rather than lose both.
				if (
				  params.activeDecodeTargetsBitmask.has_value() && params.frameNumber.has_value() &&
				  params.frameNumber != this->frameNumber)
				{
					auto paramsWithoutBitmask = params;

					paramsWithoutBitmask.activeDecodeTargetsBitmask.reset();

					len = Write(paramsWithoutBitmask, RewriteBuffer);

					if (len != 0 && packet->UpdateDependencyDescriptor(RewriteBuffer, len))
					{
						MS_WARN_TAG(
						  codec,
						  "no room for the active decode targets bitmask, so only the frame numbers are rewritten");

						this->rewritten = true;

						return true;
					}
				}

				return false;
			}

			void DependencyDescriptor::Restore(RTP::Packet* packet)
			{
				MS_TRACE();

				// Never rewritten, so there is nothing to undo.
				if (!this->rewritten)
				{
					return;
				}

				// The RTP header extension is shrunk back to the received length, which
				// leaves the room the Producer made for the rewrite as padding behind
				// it. The next Consumer sharing this packet grows into that padding
				// again when it writes its own, possibly longer, descriptor.

				// NOTE: It stays marked as rewritten if it could not be written back,
				// since that's what the packet still carries.
				if (!packet->UpdateDependencyDescriptor(this->bitReader.GetData(), this->length))
				{
					return;
				}

				this->rewritten = false;
			}

			uint32_t DependencyDescriptor::GetDecodeTargetsBitmask(
			  uint8_t maxSpatialLayer, uint8_t maxTemporalLayer) const
			{
				MS_TRACE();

				const auto& decodeTargetLayers   = this->templateDependencyStructure->decodeTargetLayers;
				const auto forwardedDecodeTarget = GetDecodeTarget(maxSpatialLayer, maxTemporalLayer);

				uint32_t bitmask{ 0 };

				for (size_t decodeTarget{ 0 }; decodeTarget < decodeTargetLayers.size(); ++decodeTarget)
				{
					// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
					const auto& decodeTargetLayer = decodeTargetLayers[decodeTarget];

					if (decodeTargetLayer.spatialLayer > maxSpatialLayer || decodeTargetLayer.temporalLayer > maxTemporalLayer)
					{
						continue;
					}

					// NOTE: In full SVC every lower decode target needs a subset of the
					// frames of the higher ones, so all of them stay active. In K-SVC the
					// lower spatial layers are not needed and hence not sent, so their
					// decode targets are dropped from the bitmask.
					if (!IsDecodeTargetActive(decodeTarget, forwardedDecodeTarget))
					{
						continue;
					}

					bitmask |= (uint32_t{ 1 } << decodeTarget);
				}

				return bitmask;
			}

			uint8_t DependencyDescriptor::GetMaxLength() const
			{
				MS_TRACE();

				const auto bitCount = GetRewrittenBitCount(/*withActiveDecodeTargets*/ true);

				// The rewritten descriptor would not fit in the RTP header extension, so
				// `Write()` will refuse to produce it and the descriptor will be forwarded
				// just as it was received, telling the endpoint that decode targets being
				// filtered out are active.
				if (bitCount > Consts::TwoByteRtpExtensionMaxLength * 8)
				{
					MS_WARN_TAG(
					  codec,
					  "rewritten descriptor does not fit so it will be forwarded as received [bitCount:%" PRIu32
					  "]",
					  bitCount);

					return this->length;
				}

				// NOTE: The descriptor is bit packed and zero padded up to the next byte
				// boundary, hence the rounding up.
				return static_cast<uint8_t>((bitCount + 7) / 8);
			}

			uint8_t DependencyDescriptor::Write(const RewriteParams& params, uint8_t* buffer) const
			{
				MS_TRACE();

				const auto* data                   = this->bitReader.GetData();
				const bool withActiveDecodeTargets = params.activeDecodeTargetsBitmask.has_value();
				const uint32_t bitCount            = GetRewrittenBitCount(withActiveDecodeTargets);

				if (bitCount > Consts::TwoByteRtpExtensionMaxLength * 8)
				{
					MS_WARN_DEV("rewritten descriptor does not fit [bitCount:%" PRIu32 "]", bitCount);

					return 0;
				}

				const auto len = static_cast<uint8_t>((bitCount + 7) / 8);

				std::memset(buffer, 0, len);

				Utils::BitWriter writer(buffer, len);

				// Mandatory descriptor fields, with the frame number as told and the rest
				// just as they came.
				writer.PutBitRange(data, this->length, 0, 8);
				writer.PutBits(16, params.frameNumber.value_or(this->frameNumber));

				// Extended descriptor field flags, only written if the descriptor came
				// with them or the active decode targets bitmask needs them.
				if (this->extendedDescriptorFieldsPresent || withActiveDecodeTargets)
				{
					writer.PutBit(this->templateDependencyStructurePresent ? 1 : 0);
					writer.PutBit(withActiveDecodeTargets ? 1 : 0);
					writer.PutBit(this->customDecodeTargetIndicationsPresent ? 1 : 0);
					writer.PutBit(this->customFrameDiffsPresent ? 1 : 0);
					writer.PutBit(this->customChainsPresent ? 1 : 0);

					// Template dependency structure, unchanged.
					if (this->templateDependencyStructurePresent)
					{
						writer.PutBitRange(
						  data,
						  this->length,
						  TemplateDependencyStructureOffset,
						  this->templateDependencyStructureEndOffset);
					}

					if (withActiveDecodeTargets)
					{
						writer.PutBits(
						  this->templateDependencyStructure->decodeTargetCount,
						  params.activeDecodeTargetsBitmask.value());
					}
				}

				// Custom frame dependency fields, unchanged.
				writer.PutBitRange(
				  data,
				  this->length,
				  this->frameDependencyDefinitionOffset,
				  this->frameDependencyDefinitionEndOffset);

				MS_ASSERT(writer.GetOffset() == bitCount, "wrong number of written bits");

				return len;
			}

			bool DependencyDescriptor::IsSwitchPointForDecodeTarget(
			  uint8_t spatialLayer, uint8_t temporalLayer) const
			{
				MS_TRACE();

				const auto decodeTarget = GetDecodeTarget(spatialLayer, temporalLayer);
				const auto& decodeTargetIndications =
				  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
				  this->templateDependencyStructure->templateLayers[this->templateId].decodeTargetIndications;

				// The stream has no such decode target, so there is nothing to switch
				// into.
				if (decodeTarget >= decodeTargetIndications.size())
				{
					return false;
				}

				// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
				return decodeTargetIndications[decodeTarget] == DecodeTargetIndication::SWITCH;
			}

			bool DependencyDescriptor::IsSwitchPointForTemporalLayer(uint8_t temporalLayer) const
			{
				MS_TRACE();

				return IsSwitchPointForDecodeTarget(static_cast<uint8_t>(this->spatialLayer), temporalLayer);
			}

			uint8_t DependencyDescriptor::GetTemporalLayerSwitchPoints() const
			{
				MS_TRACE();

				static_assert(
				  DependencyDescriptor::MaxTemporalIds <= std::numeric_limits<uint8_t>::digits,
				  "the returned mask must hold a bit per temporal layer id");

				const auto& decodeTargetLayers = this->templateDependencyStructure->decodeTargetLayers;
				const auto& decodeTargetIndications =
				  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
				  this->templateDependencyStructure->templateLayers[this->templateId].decodeTargetIndications;

				uint8_t switchPoints{ 0 };
				// Temporal layers whose decode target was already found, so that the
				// answer is the one of the first of them, which is the decode target
				// that `GetDecodeTarget()` resolves a layer to.
				uint8_t answered{ 0 };

				for (size_t decodeTarget{ 0 }; decodeTarget < decodeTargetLayers.size(); ++decodeTarget)
				{
					// The template of this frame says nothing about the decode targets
					// beyond this one.
					if (decodeTarget >= decodeTargetIndications.size())
					{
						break;
					}

					// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
					const auto& decodeTargetLayer = decodeTargetLayers[decodeTarget];

					// A decode target of another spatial layer is not one this frame can
					// be switched into, just as `IsSwitchPointForTemporalLayer()` only
					// asks about the spatial layer of this very frame.
					if (decodeTargetLayer.spatialLayer != this->spatialLayer)
					{
						continue;
					}

					const auto temporalLayerBit =
					  static_cast<uint8_t>(uint32_t{ 1 } << decodeTargetLayer.temporalLayer);

					if ((answered & temporalLayerBit) != 0)
					{
						continue;
					}

					answered |= temporalLayerBit;

					// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
					if (decodeTargetIndications[decodeTarget] == DecodeTargetIndication::SWITCH)
					{
						switchPoints |= temporalLayerBit;
					}
				}

				return switchPoints;
			}

			bool DependencyDescriptor::IsPresentInDecodeTarget(uint8_t spatialLayer, uint8_t temporalLayer) const
			{
				MS_TRACE();

				const auto decodeTarget = GetDecodeTarget(spatialLayer, temporalLayer);
				const auto& decodeTargetIndications =
				  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
				  this->templateDependencyStructure->templateLayers[this->templateId].decodeTargetIndications;

				// The stream has no such decode target, so nothing can be told about this
				// frame and it is kept.
				if (decodeTarget >= decodeTargetIndications.size())
				{
					return true;
				}

				// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
				return decodeTargetIndications[decodeTarget] != DecodeTargetIndication::NOT_PRESENT;
			}

			bool DependencyDescriptor::IsDecodeTargetActive(
			  uint8_t spatialLayer,
			  uint8_t temporalLayer,
			  uint8_t forwardedSpatialLayer,
			  uint8_t forwardedTemporalLayer) const
			{
				MS_TRACE();

				return IsDecodeTargetActive(
				  GetDecodeTarget(spatialLayer, temporalLayer),
				  GetDecodeTarget(forwardedSpatialLayer, forwardedTemporalLayer));
			}

			size_t DependencyDescriptor::GetDecodeTarget(uint8_t spatialLayer, uint8_t temporalLayer) const
			{
				MS_TRACE();

				const auto& decodeTargetLayers = this->templateDependencyStructure->decodeTargetLayers;

				for (size_t decodeTarget{ 0 }; decodeTarget < decodeTargetLayers.size(); ++decodeTarget)
				{
					// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
					const auto& decodeTargetLayer = decodeTargetLayers[decodeTarget];

					if (decodeTargetLayer.spatialLayer == spatialLayer && decodeTargetLayer.temporalLayer == temporalLayer)
					{
						return decodeTarget;
					}
				}

				return decodeTargetLayers.size();
			}

			bool DependencyDescriptor::IsDecodeTargetActive(
			  size_t decodeTarget, size_t forwardedDecodeTarget) const
			{
				MS_TRACE();

				const auto& templateLayers = this->templateDependencyStructure->templateLayers;

				// Nothing is known about a decode target the stream does not have, so no
				// decode target is dropped from the bitmask.
				if (forwardedDecodeTarget >= this->templateDependencyStructure->decodeTargetCount)
				{
					return true;
				}

				return std::ranges::all_of(
				  templateLayers,
				  [decodeTarget, forwardedDecodeTarget](const FrameDependencyTemplate& templateLayer) -> bool
				  {
					  const auto& decodeTargetIndications = templateLayer.decodeTargetIndications;

					  // Nothing is known about a decode target this template does not tell
					  // about, so it does not rule the given one out.
					  if (
					    decodeTarget >= decodeTargetIndications.size() ||
					    forwardedDecodeTarget >= decodeTargetIndications.size())
					  {
						  return true;
					  }

					  const bool needed =
					    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
					    decodeTargetIndications[decodeTarget] != DecodeTargetIndication::NOT_PRESENT;
					  const bool sent =
					    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
					    decodeTargetIndications[forwardedDecodeTarget] != DecodeTargetIndication::NOT_PRESENT;

					  return !needed || sent;
				  });
			}

			bool DependencyDescriptor::ReadMandatoryDescriptorFields()
			{
				MS_TRACE();

				if (this->bitReader.GetLeftBits() < 24)
				{
					return false;
				}

				this->startOfFrame              = this->bitReader.GetBit();
				this->endOfFrame                = this->bitReader.GetBit();
				this->frameDependencyTemplateId = this->bitReader.GetBits(6);
				this->frameNumber               = this->bitReader.GetBits(16);

				return true;
			}

			bool DependencyDescriptor::ReadExtendedDescriptorFields()
			{
				MS_TRACE();

				if (this->bitReader.GetLeftBits() < 5)
				{
					return false;
				}

				this->extendedDescriptorFieldsPresent = true;

				this->templateDependencyStructurePresent   = this->bitReader.GetBit();
				this->activeDecodeTargetsPresent           = this->bitReader.GetBit();
				this->customDecodeTargetIndicationsPresent = this->bitReader.GetBit();
				this->customFrameDiffsPresent              = this->bitReader.GetBit();
				this->customChainsPresent                  = this->bitReader.GetBit();
				this->templateDependencyStructureEndOffset = this->bitReader.GetOffset();

				if (this->templateDependencyStructurePresent)
				{
					// Take a brand new structure rather than overwriting the one in use,
					// which descriptors already parsed with it keep referencing.
					//
					// Those may still be rewritten long after this point, for instance when
					// retransmitted, and the number of decode targets they write depends on
					// the structure they were parsed with.
					this->templateDependencyStructure = std::make_shared<TemplateDependencyStructure>();

					if (!ReadTemplateDependencyStructure())
					{
						return false;
					}

					this->templateDependencyStructureEndOffset = this->bitReader.GetOffset();

					// NOTE: Shift in 64 bits since the decode target count reaches 32 and
					// shifting a value by the width of its own type is undefined.
					this->activeDecodeTargetsBitmask = static_cast<uint32_t>(
					  (uint64_t{ 1 } << this->templateDependencyStructure->decodeTargetCount) - 1);
				}

				if (this->activeDecodeTargetsPresent)
				{
					if (this->bitReader.GetLeftBits() < this->templateDependencyStructure->decodeTargetCount)
					{
						return false;
					}

					this->activeDecodeTargetsBitmask =
					  this->bitReader.GetBits(this->templateDependencyStructure->decodeTargetCount);
				}

				return true;
			}

			bool DependencyDescriptor::ReadTemplateDependencyStructure()
			{
				MS_TRACE();

				if (this->bitReader.GetLeftBits() < 11)
				{
					return false;
				}

				this->templateDependencyStructure->templateIdOffset  = this->bitReader.GetBits(6);
				this->templateDependencyStructure->decodeTargetCount = this->bitReader.GetBits(5) + 1;

				if (!ReadTemplateLayers())
				{
					return false;
				}

				if (!ReadTemplateDecodeTargetIndications())
				{
					return false;
				}

				if (!ReadTemplateFrameDiffs())
				{
					return false;
				}

				if (!ReadTemplateFrameDiffChains())
				{
					return false;
				}

				ComputeDecodeTargetLayers();

				if (!ReadRenderResolutions())
				{
					return false;
				}

				return true;
			}

			bool DependencyDescriptor::ReadTemplateLayers()
			{
				MS_TRACE();

				uint8_t temporalId    = 0;
				uint8_t spatialId     = 0;
				uint32_t nextLayerIdc = 0;

				this->templateDependencyStructure->templateLayers.clear();

				// Set the key frame flag.
				this->isKeyFrame = true;

				do
				{
					if (this->templateDependencyStructure->templateLayers.size() == DependencyDescriptor::MaxTemplates)
					{
						MS_WARN_TAG(
						  codec,
						  "more templates than the %zu a structure may declare",
						  DependencyDescriptor::MaxTemplates);

						return false;
					}

					this->templateDependencyStructure->templateLayers.emplace_back(spatialId, temporalId);

					if (this->bitReader.GetLeftBits() < 2)
					{
						return false;
					}

					nextLayerIdc = this->bitReader.GetBits(2);

					// nextLayerIdc == 0, same spatialId and temporalId.
					if (nextLayerIdc == 1)
					{
						if (++temporalId == DependencyDescriptor::MaxTemporalIds)
						{
							MS_WARN_TAG(
							  codec,
							  "higher temporal layer id than the %" PRIu8 " a template may be given",
							  DependencyDescriptor::MaxTemporalIds);

							return false;
						}
					}
					else if (nextLayerIdc == 2)
					{
						temporalId = 0;

						if (++spatialId == DependencyDescriptor::MaxSpatialIds)
						{
							MS_WARN_TAG(
							  codec,
							  "higher spatial layer id than the %" PRIu8 " a template may be given",
							  DependencyDescriptor::MaxSpatialIds);

							return false;
						}
					}
				} while (nextLayerIdc != 3);

				this->templateDependencyStructure->spatialLayers  = spatialId;
				this->templateDependencyStructure->temporalLayers = temporalId;

				return true;
			}

			bool DependencyDescriptor::ReadTemplateDecodeTargetIndications()
			{
				MS_TRACE();

				for (auto& templateLayer : this->templateDependencyStructure->templateLayers)
				{
					for (uint8_t dtIndex = 0; dtIndex < this->templateDependencyStructure->decodeTargetCount;
					     ++dtIndex)
					{
						if (this->bitReader.GetLeftBits() < 2)
						{
							return false;
						}

						templateLayer.decodeTargetIndications.push_back(
						  static_cast<DecodeTargetIndication>(this->bitReader.GetBits(2)));
					}
				}

				return true;
			}

			bool DependencyDescriptor::ReadTemplateFrameDiffs()
			{
				MS_TRACE();

				for (auto& templateLayer : this->templateDependencyStructure->templateLayers)
				{
					if (this->bitReader.GetLeftBits() < 1)
					{
						return false;
					}

					bool followsFlag = this->bitReader.GetBit();

					while (followsFlag)
					{
						if (this->bitReader.GetLeftBits() < 5)
						{
							return false;
						}

						const uint8_t fdiff = this->bitReader.GetBits(4) + 1;

						templateLayer.frameDiffs.push_back(fdiff);

						followsFlag = this->bitReader.GetBit();
					}
				}

				return true;
			}

			bool DependencyDescriptor::ReadTemplateFrameDiffChains()
			{
				MS_TRACE();

				const auto chainCount =
				  this->bitReader.ReadNs(this->templateDependencyStructure->decodeTargetCount + 1);

				if (!chainCount.has_value())
				{
					return false;
				}

				this->templateDependencyStructure->chainCount = chainCount.value();

				if (chainCount.value() == 0)
				{
					return true;
				}

				for (uint8_t dtIndex = 0; dtIndex < this->templateDependencyStructure->decodeTargetCount;
				     ++dtIndex)
				{
					const auto chain = this->bitReader.ReadNs(chainCount.value());

					if (!chain.has_value())
					{
						return false;
					}

					this->decodeTargetProtectedBy.push_back(chain.value());
				}

				for (auto& templateLayer : this->templateDependencyStructure->templateLayers)
				{
					for (uint32_t chainIndex = 0; chainIndex < chainCount.value(); ++chainIndex)
					{
						if (this->bitReader.GetLeftBits() < 4)
						{
							return false;
						}

						templateLayer.frameDiffChains.push_back(this->bitReader.GetBits(4));
					}
				}

				return true;
			}

			bool DependencyDescriptor::ReadRenderResolutions()
			{
				MS_TRACE();

				if (this->bitReader.GetLeftBits() < 1)
				{
					return false;
				}

				if (!this->bitReader.GetBit())
				{
					return true;
				}

				// Render width and height, 16 bits each, of every spatial layer.
				const uint32_t bitCount = (this->templateDependencyStructure->spatialLayers + 1) * 32;

				if (this->bitReader.GetLeftBits() < bitCount)
				{
					return false;
				}

				this->bitReader.SkipBits(bitCount);

				return true;
			}

			bool DependencyDescriptor::ReadFrameDependencyDefinition()
			{
				MS_TRACE();

				const auto templateIndex = static_cast<uint8_t>(
				  (this->frameDependencyTemplateId + DependencyDescriptor::MaxTemplates -
					 this->templateDependencyStructure->templateIdOffset) %
				  DependencyDescriptor::MaxTemplates);

				if (this->templateDependencyStructure->templateLayers.size() <= templateIndex)
				{
					MS_WARN_TAG(codec, "invalid template index %u", templateIndex);

					return false;
				}

				this->templateId = templateIndex;

				// Retrieve spatial and temporal layers.
				const auto& templateLayer =
				  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
				  this->templateDependencyStructure->templateLayers[this->templateId];

				this->spatialLayer  = templateLayer.spatialLayer;
				this->temporalLayer = templateLayer.temporalLayer;

				// The custom frame dependency fields are not used, but they must be
				// delimited so that they can be copied over verbatim when rewriting.
				this->frameDependencyDefinitionOffset = this->bitReader.GetOffset();

				if (this->customDecodeTargetIndicationsPresent && !ReadFrameDecodeTargetIndications())
				{
					return false;
				}

				if (this->customFrameDiffsPresent && !ReadFrameDiffs())
				{
					return false;
				}

				if (this->customChainsPresent && !ReadFrameDiffChains())
				{
					return false;
				}

				this->frameDependencyDefinitionEndOffset = this->bitReader.GetOffset();

				return true;
			}

			bool DependencyDescriptor::ReadFrameDecodeTargetIndications()
			{
				MS_TRACE();

				const uint32_t bitCount = this->templateDependencyStructure->decodeTargetCount * 2;

				if (this->bitReader.GetLeftBits() < bitCount)
				{
					return false;
				}

				this->bitReader.SkipBits(bitCount);

				return true;
			}

			bool DependencyDescriptor::ReadFrameDiffs()
			{
				MS_TRACE();

				while (true)
				{
					if (this->bitReader.GetLeftBits() < 2)
					{
						return false;
					}

					const uint32_t nextFrameDiffSize = this->bitReader.GetBits(2);

					if (nextFrameDiffSize == 0)
					{
						return true;
					}

					if (this->bitReader.GetLeftBits() < 4 * nextFrameDiffSize)
					{
						return false;
					}

					this->bitReader.SkipBits(4 * nextFrameDiffSize);
				}
			}

			bool DependencyDescriptor::ReadFrameDiffChains()
			{
				MS_TRACE();

				const uint32_t bitCount = this->templateDependencyStructure->chainCount * 8;

				if (this->bitReader.GetLeftBits() < bitCount)
				{
					return false;
				}

				this->bitReader.SkipBits(bitCount);

				return true;
			}

			void DependencyDescriptor::ComputeDecodeTargetLayers() const
			{
				MS_TRACE();

				const auto& templateLayers = this->templateDependencyStructure->templateLayers;

				auto& decodeTargetLayers = this->templateDependencyStructure->decodeTargetLayers;

				decodeTargetLayers.clear();

				for (uint8_t dtIndex{ 0 }; dtIndex < this->templateDependencyStructure->decodeTargetCount;
				     ++dtIndex)
				{
					DecodeTargetLayer decodeTargetLayer;

					for (const auto& templateLayer : templateLayers)
					{
						// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
						if (templateLayer.decodeTargetIndications[dtIndex] != DecodeTargetIndication::NOT_PRESENT)
						{
							decodeTargetLayer.spatialLayer = std::max<uint8_t>(
							  decodeTargetLayer.spatialLayer, static_cast<uint8_t>(templateLayer.spatialLayer));
							decodeTargetLayer.temporalLayer = std::max<uint8_t>(
							  decodeTargetLayer.temporalLayer, static_cast<uint8_t>(templateLayer.temporalLayer));
						}
					}

					decodeTargetLayers.push_back(decodeTargetLayer);
				}
			}

			uint32_t DependencyDescriptor::GetRewrittenBitCount(bool withActiveDecodeTargets) const
			{
				MS_TRACE();

				// Mandatory descriptor fields.
				uint32_t bitCount{ 24 };

				// Extended descriptor field flags, which are only written if the
				// descriptor came with them or the bitmask needs them.
				if (this->extendedDescriptorFieldsPresent || withActiveDecodeTargets)
				{
					bitCount += 5;

					if (this->templateDependencyStructurePresent)
					{
						bitCount +=
						  this->templateDependencyStructureEndOffset - TemplateDependencyStructureOffset;
					}

					if (withActiveDecodeTargets)
					{
						bitCount += this->templateDependencyStructure->decodeTargetCount;
					}
				}

				// Custom frame dependency fields.
				bitCount += this->frameDependencyDefinitionEndOffset - this->frameDependencyDefinitionOffset;

				return bitCount;
			}
		} // namespace Codecs
	} // namespace RTP
} // namespace RTC
