#ifndef MS_RTC_RTP_CODECS_TOOLS_HPP
#define MS_RTC_RTP_CODECS_TOOLS_HPP

#include "common.hpp"
#include "RTC/RTP/Codecs/AV1.hpp"
#include "RTC/RTP/Codecs/H264.hpp"
#include "RTC/RTP/Codecs/Opus.hpp"
#include "RTC/RTP/Codecs/PayloadDescriptorHandler.hpp"
#include "RTC/RTP/Codecs/PictureIdUnwrapper.hpp"
#include "RTC/RTP/Codecs/VP8.hpp"
#include "RTC/RTP/Codecs/VP9.hpp"
#include "RTC/RTP/Packet.hpp"
#include "RTC/RTP/RtpTypes.hpp"

namespace RTC
{
	namespace RTP
	{
		namespace Codecs
		{
			class Tools
			{
			public:
				static bool CanBeKeyFrame(const RTC::RTP::Types::RtpCodecMimeType& mimeType)
				{
					// NOTE: We want a switch here, as in every other check per media type.
					// NOLINTNEXTLINE(readability-trivial-switch)
					switch (mimeType.GetType())
					{
						case RTC::RTP::Types::MediaKind::VIDEO:
						{
							switch (mimeType.GetSubtype())
							{
								case RTC::RTP::Types::RtpCodecMimeSubtype::VP8:
								case RTC::RTP::Types::RtpCodecMimeSubtype::VP9:
								case RTC::RTP::Types::RtpCodecMimeSubtype::H264:
								case RTC::RTP::Types::RtpCodecMimeSubtype::AV1:
								{
									return true;
								}

								default:
								{
									return false;
								}
							}
						}

						default:
						{
							return false;
						}
					}
				}

				/**
				 * @param dependencyDescriptorContext - Parsing context of the stream the
				 *   packet belongs to.
				 * @param pictureIdUnwrapper - Unwrapper of the stream the packet
				 *   belongs to, which extends its pictureId into the 15 bits.
				 * @returns Whether the packet was correctly processed.
				 *
				 * @remarks
				 * - It returns false if the Dependency Descriptor could not be parsed.
				 * - It returns false if the payload has no room for what the codec writes
				 *   into it.
				 * - Some codecs return false if they parse the payload and it is not
				 *   valid.
				 */
				[[nodiscard]] static bool ProcessRtpPacket(
				  RTP::Packet* packet,
				  const RTC::RTP::Types::RtpCodecMimeType& mimeType,
				  Codecs::DependencyDescriptor::Context& dependencyDescriptorContext,
				  Codecs::PictureIdUnwrapper& pictureIdUnwrapper)
				{
					switch (mimeType.GetType())
					{
						case RTC::RTP::Types::MediaKind::VIDEO:
						{
							switch (mimeType.GetSubtype())
							{
								case RTC::RTP::Types::RtpCodecMimeSubtype::VP8:
								{
									return Codecs::VP8::ProcessRtpPacket(
									  packet, dependencyDescriptorContext, pictureIdUnwrapper);
								}

								case RTC::RTP::Types::RtpCodecMimeSubtype::VP9:
								{
									return Codecs::VP9::ProcessRtpPacket(
									  packet, dependencyDescriptorContext, pictureIdUnwrapper);
								}

								case RTC::RTP::Types::RtpCodecMimeSubtype::H264:
								{
									return Codecs::H264::ProcessRtpPacket(packet, dependencyDescriptorContext);
								}

								case RTC::RTP::Types::RtpCodecMimeSubtype::AV1:
								{
									return Codecs::AV1::ProcessRtpPacket(packet, dependencyDescriptorContext);
								}

								default:;
							}

							break;
						}

						case RTC::RTP::Types::MediaKind::AUDIO:
						{
							switch (mimeType.GetSubtype())
							{
								case RTC::RTP::Types::RtpCodecMimeSubtype::OPUS:
								case RTC::RTP::Types::RtpCodecMimeSubtype::MULTIOPUS:
								{
									Codecs::Opus::ProcessRtpPacket(packet);

									break;
								}

								default:;
							}

							break;
						}

						default:;
					}

					return true;
				}

				static bool IsValidTypeForCodec(
				  RTC::RTP::Types::RtpParametersType type, const RTC::RTP::Types::RtpCodecMimeType& mimeType)
				{
					switch (type)
					{
						case RTC::RTP::Types::RtpParametersType::SIMPLE:
						{
							return true;
						}

						case RTC::RTP::Types::RtpParametersType::SIMULCAST:
						{
							// NOTE: We want a switch here, as in every other check per media type.
							// NOLINTNEXTLINE(readability-trivial-switch)
							switch (mimeType.GetType())
							{
								case RTC::RTP::Types::MediaKind::VIDEO:
								{
									switch (mimeType.GetSubtype())
									{
										case RTC::RTP::Types::RtpCodecMimeSubtype::VP8:
										case RTC::RTP::Types::RtpCodecMimeSubtype::VP9:
										case RTC::RTP::Types::RtpCodecMimeSubtype::H264:
										case RTC::RTP::Types::RtpCodecMimeSubtype::AV1:
										{
											return true;
										}

										default:
										{
											return false;
										}
									}
								}

								default:
								{
									return false;
								}
							}
						}

						case RTC::RTP::Types::RtpParametersType::SVC:
						{
							// NOTE: We want a switch here, as in every other check per media type.
							// NOLINTNEXTLINE(readability-trivial-switch)
							switch (mimeType.GetType())
							{
								case RTC::RTP::Types::MediaKind::VIDEO:
								{
									switch (mimeType.GetSubtype())
									{
										case RTC::RTP::Types::RtpCodecMimeSubtype::VP8:
										case RTC::RTP::Types::RtpCodecMimeSubtype::VP9:
										case RTC::RTP::Types::RtpCodecMimeSubtype::H264:
										case RTC::RTP::Types::RtpCodecMimeSubtype::AV1:
										{
											return true;
										}

										default:
										{
											return false;
										}
									}
								}

								default:
								{
									return false;
								}
							}
						}

						case RTC::RTP::Types::RtpParametersType::PIPE:
						{
							return true;
						}

							NO_DEFAULT();
					}
				}

				static EncodingContext* CreateEncodingContext(
				  const RTC::RTP::Types::RtpCodecMimeType& mimeType,
				  const Codecs::EncodingContext::Params& params)
				{
					switch (mimeType.GetType())
					{
						case RTC::RTP::Types::MediaKind::VIDEO:
						{
							switch (mimeType.GetSubtype())
							{
								case RTC::RTP::Types::RtpCodecMimeSubtype::VP8:
								{
									return new Codecs::VP8::EncodingContext(params);
								}

								case RTC::RTP::Types::RtpCodecMimeSubtype::VP9:
								{
									return new Codecs::VP9::EncodingContext(params);
								}

								case RTC::RTP::Types::RtpCodecMimeSubtype::AV1:
								{
									return new Codecs::AV1::EncodingContext(params);
								}

								case RTC::RTP::Types::RtpCodecMimeSubtype::H264:
								{
									return new Codecs::H264::EncodingContext(params);
								}

								default:
								{
									return nullptr;
								}
							}
						}

						case RTC::RTP::Types::MediaKind::AUDIO:
						{
							switch (mimeType.GetSubtype())
							{
								case RTC::RTP::Types::RtpCodecMimeSubtype::OPUS:
								case RTC::RTP::Types::RtpCodecMimeSubtype::MULTIOPUS:
								{
									return new Codecs::Opus::EncodingContext(params);
								}

								default:
								{
									return nullptr;
								}
							}
						}

						default:
						{
							return nullptr;
						}
					}
				}
			};
		} // namespace Codecs
	} // namespace RTP
} // namespace RTC

#endif
