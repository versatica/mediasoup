#ifndef MS_RTC_RTP_CODECS_OPUS_HPP
#define MS_RTC_RTP_CODECS_OPUS_HPP

#include "common.hpp"
#include "RTC/RTP/Codecs/PayloadDescriptorHandler.hpp"
#include "RTC/RTP/Packet.hpp"

namespace RTC
{
	namespace RTP
	{
		namespace Codecs
		{
			class Opus
			{
			private:
				/**
				 * Bits Opus numbers its frames with. Audio numbers no frames at all,
				 * so it narrows the frame id space to nothing of its own.
				 */
				static constexpr uint8_t FrameIdLength{ 0 };

			public:
				struct PayloadDescriptor : public Codecs::PayloadDescriptor
				{
					// Pure virtual methods inherited from Codecs::PayloadDescriptor.

					~PayloadDescriptor() override = default;

					void Dump(int indentation = 0) const override;

					// Mandatory fields.

					uint8_t stereo : 1 { 0 };
					uint8_t code : 2 { 0 };

					// Parsed values.

					bool isDtx{ false };
				};

			public:
				class EncodingContext : public Codecs::EncodingContext
				{
				public:
					explicit EncodingContext(const Codecs::EncodingContext::Params& params)
					  : Codecs::EncodingContext(params, Opus::FrameIdLength)
					{
					}

					~EncodingContext() override = default;
				};

			public:
				class PayloadDescriptorHandler : public Codecs::PayloadDescriptorHandler
				{
				public:
					explicit PayloadDescriptorHandler(std::unique_ptr<PayloadDescriptor> payloadDescriptor);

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
						return 0;
					}

					bool IsKeyFrame() const override
					{
						return false;
					}

				private:
					const std::unique_ptr<PayloadDescriptor> payloadDescriptor;
				};

			public:
				static Opus::PayloadDescriptor* Parse(const uint8_t* data, size_t len);

				static void ProcessRtpPacket(RTP::Packet* packet);
			};
		} // namespace Codecs
	} // namespace RTP
} // namespace RTC

#endif
