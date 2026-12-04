#ifndef MS_RTC_RTP_CODECS_H264_HPP
#define MS_RTC_RTP_CODECS_H264_HPP

#include "common.hpp"
#include "RTC/RTP/Codecs/DependencyDescriptor.hpp"
#include "RTC/RTP/Codecs/PayloadDescriptorHandler.hpp"
#include "RTC/RTP/Packet.hpp"

namespace RTC
{
	namespace RTP
	{
		namespace Codecs
		{
			class H264
			{
			private:
				/**
				 * Bits H264 numbers its frames with. It does not number them itself, so
				 * they are the ones the Dependency Descriptor gives.
				 */
				static constexpr uint8_t FrameIdLength{ DependencyDescriptor::FrameIdLength };

			public:
				struct PayloadDescriptor : public Codecs::PayloadDescriptor
				{
					// Pure virtual methods inherited from Codecs::PayloadDescriptor.

					~PayloadDescriptor() override = default;

					void Dump(int indentation = 0) const override;

					/**
					 * Whether decoding can start at this frame for the given temporal
					 * layer, which is what says where a remote peer may be switched up
					 * into it without being sent frames whose references it never got.
					 *
					 * @remarks
					 * - `DependencyDescriptor::MaxTemporalIds` is the most temporal layers
					 *   a Dependency Descriptor can carry, and the mask holds a bit for
					 *   each of them, so a higher one is never a switch point.
					 */
					bool IsSwitchPointForTemporalLayer(uint8_t temporalLayer) const;

					// Parsed values.

					bool isKeyFrame{ false };

					// Told by the Dependency Descriptor, which H264 packets do not carry.

					/**
					 * Whether the packet came with one at all. Without it nothing tells
					 * the frames of an H264 stream apart nor the layer each one belongs
					 * to, so nothing below means anything and nothing is filtered out.
					 */
					bool hasDependencyDescriptor{ false };
					/**
					 * Frame the packet belongs to, as the Dependency Descriptor numbers
					 * them.
					 */
					uint16_t frameNumber{ 0 };
					uint8_t temporalLayer{ 0 };
					/**
					 * Whether the packet is the last one of its frame, which is where the
					 * layers being forwarded may change without cutting a frame in half.
					 */
					bool endOfFrame{ false };
					/**
					 * Temporal layers that decoding can start at this frame for, one bit
					 * each. Read through `IsSwitchPointForTemporalLayer()`.
					 */
					uint8_t temporalLayerSwitchPoints{ 0 };
				};

			public:
				class EncodingContext : public Codecs::EncodingContext
				{
				public:
					explicit EncodingContext(const Codecs::EncodingContext::Params& params)
					  : Codecs::EncodingContext(params, H264::FrameIdLength)
					{
					}

					~EncodingContext() override = default;
				};

			public:
				class PayloadDescriptorHandler : public Codecs::PayloadDescriptorHandler
				{
				public:
					explicit PayloadDescriptorHandler(PayloadDescriptor* payloadDescriptor);

					~PayloadDescriptorHandler() override = default;

				public:
					void Dump(int indentation = 0) const override
					{
						this->payloadDescriptor->Dump(indentation);
					}

					bool Process(
					  Codecs::EncodingContext* encodingContext, RTP::Packet* packet, bool& marker) override;

					void Encode(RTP::Packet* packet, Codecs::PayloadDescriptor::Encoder* encoder) override
					{
					}

					void Restore(RTP::Packet* packet) override
					{
					}

					uint8_t GetSpatialLayer() const override
					{
						return 0;
					}

					uint8_t GetTemporalLayer() const override
					{
						return this->payloadDescriptor->temporalLayer;
					}

					bool IsKeyFrame() const override
					{
						return this->payloadDescriptor->isKeyFrame;
					}

				private:
					const std::unique_ptr<PayloadDescriptor> payloadDescriptor;
				};

			public:
				static H264::PayloadDescriptor* Parse(const uint8_t* data, size_t len);

				static bool IsKeyFrame(const uint8_t* data, size_t len);

				[[nodiscard]] static bool ProcessRtpPacket(
				  RTP::Packet* packet, Codecs::DependencyDescriptor::Context& dependencyDescriptorContext);
			};
		} // namespace Codecs
	} // namespace RTP
} // namespace RTC

#endif
