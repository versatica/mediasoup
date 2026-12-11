#define MS_CLASS "RTC::RTP::Codecs::Opus"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/RTP/Codecs/Opus.hpp"
#include "Logger.hpp"

namespace RTC
{
	namespace RTP
	{
		namespace Codecs
		{
			/* Class methods. */

			Opus::PayloadDescriptor* Opus::Parse(const uint8_t* data, size_t len)
			{
				MS_TRACE();

				if (len < 1)
				{
					MS_WARN_DEV("ignoring empty payload");

					return nullptr;
				}

				const uint8_t byte = data[0];

				auto payloadDescriptor = std::make_unique<PayloadDescriptor>();

				payloadDescriptor->stereo = (uint32_t{ byte } >> 2) & 0x01;
				payloadDescriptor->code   = byte & 0x03;

				switch (payloadDescriptor->code)
				{
					case 0:
					case 1:
					{
						// In code 0 and 1 packets, DTX is determined by total length = 1 (TOC
						// byte only).
						if (len == 1)
						{
							payloadDescriptor->isDtx = true;
						}

						break;
					}

					case 2:
					{
						// As per spec, a 1-byte code 2 packet is always invalid.
						if (len == 1)
						{
							MS_WARN_DEV("ignoring invalid payload (1)");

							return nullptr;
						}

						// In code 2 packets, DTX is determined by total length = 2 (TOC byte
						// only). Per spec, the only valid 2-byte code 2 packet is one where
						// the length of both frames is zero.
						if (len == 2)
						{
							payloadDescriptor->isDtx = true;
						}

						break;
					}

					case 3:
					{
						// As per spec, a 1-byte code 3 packet is always invalid.
						if (len == 1)
						{
							MS_WARN_DEV("ignoring invalid payload (2)");

							return nullptr;
						}

						// A code 3 packet can never be DTX.

						break;
					}

					default:;
				}

				return payloadDescriptor.release();
			}

			void Opus::ProcessRtpPacket(RTP::Packet* packet)
			{
				MS_TRACE();

				const auto* const data = packet->GetPayload();
				const auto len         = packet->GetPayloadLength();

				std::unique_ptr<PayloadDescriptor> payloadDescriptor{ Opus::Parse(data, len) };

				if (!payloadDescriptor)
				{
					return;
				}

				packet->SetPayloadDescriptorHandler(
				  std::make_unique<PayloadDescriptorHandler>(std::move(payloadDescriptor)));
			}

			/* Instance methods. */

			void Opus::PayloadDescriptor::Dump(int indentation) const
			{
				MS_TRACE();

				MS_DUMP_CLEAN(indentation, "<Opus::PayloadDescriptor>");
				MS_DUMP_CLEAN(indentation, "  stereo: %" PRIu8, this->stereo);
				MS_DUMP_CLEAN(indentation, "  code: %" PRIu8, this->code);
				MS_DUMP_CLEAN(indentation, "  is dtx: %s", this->isDtx ? "true" : "false");
				MS_DUMP_CLEAN(indentation, "</Opus::PayloadDescriptor>");
			}

			Opus::PayloadDescriptorHandler::PayloadDescriptorHandler(
			  std::unique_ptr<Opus::PayloadDescriptor> payloadDescriptor)
			  : payloadDescriptor(std::move(payloadDescriptor))
			{
				MS_TRACE();
			}

			bool Opus::PayloadDescriptorHandler::Process(
			  Codecs::EncodingContext* encodingContext, RTP::Packet* /*packet*/, bool& /*marker*/)
			{
				MS_TRACE();

				const auto* const context =
				  static_cast<const Codecs::Opus::EncodingContext*>(encodingContext);

				return !(this->payloadDescriptor->isDtx && context->IsDtxIgnored());
			}
		} // namespace Codecs
	} // namespace RTP
} // namespace RTC
