#ifndef MS_RTC_RTP_CODECS_VP8_HPP
#define MS_RTC_RTP_CODECS_VP8_HPP

#include "common.hpp"
#include "RTC/RTP/Codecs/DependencyDescriptor.hpp"
#include "RTC/RTP/Codecs/PayloadDescriptorHandler.hpp"
#include "RTC/RTP/Codecs/PictureIdUnwrapper.hpp"
#include "RTC/RTP/Packet.hpp"
#include "RTC/SeqManager.hpp"

/* RFC 7741
 * VP8 Payload Descriptor

  Single octet PictureID (M = 0)        Dual octet PictureID (M = 1)
  ==============================        ============================

      0 1 2 3 4 5 6 7                       0 1 2 3 4 5 6 7
     +-+-+-+-+-+-+-+-+                     +-+-+-+-+-+-+-+-+
     |X|R|N|S|R| PID | (REQUIRED)          |X|R|N|S|R| PID | (REQUIRED)
     +-+-+-+-+-+-+-+-+                     +-+-+-+-+-+-+-+-+
X:   |I|L|T|K| RSV   | (OPTIONAL)       X: |I|L|T|K| RSV   | (OPTIONAL)
     +-+-+-+-+-+-+-+-+                     +-+-+-+-+-+-+-+-+
I:   |M| PictureID   | (OPTIONAL)       I: |M| PictureID   | (OPTIONAL)
     +-+-+-+-+-+-+-+-+                     +-+-+-+-+-+-+-+-+
L:   |   TL0PICIDX   | (OPTIONAL)          |   PictureID   |
     +-+-+-+-+-+-+-+-+                     +-+-+-+-+-+-+-+-+
T/K: |TID|Y| KEYIDX  | (OPTIONAL)       L: |   TL0PICIDX   | (OPTIONAL)
     +-+-+-+-+-+-+-+-+                     +-+-+-+-+-+-+-+-+
                                      T/K: |TID|Y| KEYIDX  | (OPTIONAL)
                                           +-+-+-+-+-+-+-+-+
 */

namespace RTC
{
	namespace RTP
	{
		namespace Codecs
		{
			class VP8
			{
			private:
				/**
				 * Bits VP8 numbers its pictures with, which tells where they wrap.
				 */
				static constexpr uint8_t FrameIdLength{ 15 };

			public:
				struct PayloadDescriptor : public Codecs::PayloadDescriptor
				{
					struct EncodingData
					{
						uint16_t pictureId;
						uint8_t tl0PictureIndex;
					};

					struct Encoder : public Codecs::PayloadDescriptor::Encoder
					{
						explicit Encoder(EncodingData encodingData) : encodingData(encodingData)
						{
						}

						~Encoder() override = default;

						void Encode(uint8_t* data, const VP8::PayloadDescriptor* payloadDescriptor) const;

						const EncodingData encodingData;
					};

					// Pure virtual methods inherited from Codecs::PayloadDescriptor.

					~PayloadDescriptor() override = default;

					void Dump(int indentation = 0) const override;

					/**
					 * Rewrite the buffer with the given pictureId and tl0PictureIndex
					 * values.
					 *
					 * @remarks
					 * - The pictureId is always written with 15 bits, since
					 *   `ProcessRtpPacket()` widens a 7 bits field as soon as the packet is
					 *   parsed.
					 */
					void Encode(uint8_t* data, uint16_t pictureId, uint8_t tl0PictureIndex) const;

					void Restore(uint8_t* data) const;

					// Mandatory fields.

					uint8_t extended : 1 { 0 };
					uint8_t nonReference : 1 { 0 };
					uint8_t start : 1 { 0 };
					uint8_t partitionIndex : 4 { 0 };

					// Optional field flags.

					/**
					 * PictureID present.
					 */
					uint8_t i : 1 { 0 };
					/**
					 * TL0PICIDX present.
					 */
					uint8_t l : 1 { 0 };
					/**
					 * TID present.
					 */
					uint8_t t : 1 { 0 };
					/**
					 * KEYIDX present.
					 */
					uint8_t k : 1 { 0 };

					// Optional fields.

					uint16_t pictureId{ 0 };
					uint8_t tl0PictureIndex{ 0 };
					uint8_t tlIndex : 2 { 0 };
					uint8_t y : 1 { 0 };
					uint8_t keyIndex : 5 { 0 };

					// Parsed values.

					bool isKeyFrame{ false };
					bool hasPictureId{ false };
					/**
					 * Whether `pictureId` was originally represented with 15 bits rather
					 * than 7.
					 */
					bool hasTwoBytesPictureId{ false };
					bool hasTl0PictureIndex{ false };
					bool hasTlIndex{ false };
				};

			public:
				class EncodingContext : public Codecs::EncodingContext
				{
				public:
					explicit EncodingContext(const Codecs::EncodingContext::Params& params)
					  : Codecs::EncodingContext(params, VP8::FrameIdLength)
					{
					}

					~EncodingContext() override = default;

				public:
					RTC::SeqManager<uint16_t, VP8::FrameIdLength> pictureIdManager;
					RTC::SeqManager<uint8_t> tl0PictureIndexManager;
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

					void Encode(RTP::Packet* packet, Codecs::PayloadDescriptor::Encoder* encoder) override;

					void Restore(RTP::Packet* packet) override;

					uint8_t GetSpatialLayer() const override
					{
						return 0;
					}

					uint8_t GetTemporalLayer() const override
					{
						return this->payloadDescriptor->hasTlIndex ? this->payloadDescriptor->tlIndex : 0;
					}

					bool IsKeyFrame() const override
					{
						return this->payloadDescriptor->isKeyFrame;
					}

				private:
					const std::unique_ptr<VP8::PayloadDescriptor> payloadDescriptor;
				};

			public:
				static VP8::PayloadDescriptor* Parse(const uint8_t* data, size_t len);

				/**
				 * @param pictureIdUnwrapper - Unwrapper of the stream the packet
				 *   belongs to, which extends its pictureId into the 15 bits.
				 */
				[[nodiscard]] static bool ProcessRtpPacket(
				  RTP::Packet* packet,
				  Codecs::DependencyDescriptor::Context& dependencyDescriptorContext,
				  Codecs::PictureIdUnwrapper& pictureIdUnwrapper);
			};
		} // namespace Codecs
	} // namespace RTP
} // namespace RTC

#endif
