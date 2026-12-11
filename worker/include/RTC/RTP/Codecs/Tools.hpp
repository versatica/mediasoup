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
#include "RTC/RTP/rtpDictionaries.hpp"

namespace RTC
{
	namespace RTP
	{
		namespace Codecs
		{
			class Tools
			{
			public:
				static bool CanBeKeyFrame(const RTC::RTP::RtpCodecMimeType& mimeType)
				{
					// NOTE: We want a switch here, as in every other check per media type.
					// NOLINTNEXTLINE(readability-trivial-switch)
					switch (mimeType.type)
					{
						case RTC::RTP::RtpCodecMimeType::Type::VIDEO:
						{
							switch (mimeType.subtype)
							{
								case RTC::RTP::RtpCodecMimeType::Subtype::VP8:
								case RTC::RTP::RtpCodecMimeType::Subtype::VP9:
								case RTC::RTP::RtpCodecMimeType::Subtype::H264:
								case RTC::RTP::RtpCodecMimeType::Subtype::AV1:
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
				  const RTC::RTP::RtpCodecMimeType& mimeType,
				  Codecs::DependencyDescriptor::Context& dependencyDescriptorContext,
				  Codecs::PictureIdUnwrapper& pictureIdUnwrapper)
				{
					switch (mimeType.type)
					{
						case RTC::RTP::RtpCodecMimeType::Type::VIDEO:
						{
							switch (mimeType.subtype)
							{
								case RTC::RTP::RtpCodecMimeType::Subtype::VP8:
								{
									return Codecs::VP8::ProcessRtpPacket(
									  packet, dependencyDescriptorContext, pictureIdUnwrapper);
								}

								case RTC::RTP::RtpCodecMimeType::Subtype::VP9:
								{
									return Codecs::VP9::ProcessRtpPacket(
									  packet, dependencyDescriptorContext, pictureIdUnwrapper);
								}

								case RTC::RTP::RtpCodecMimeType::Subtype::H264:
								{
									return Codecs::H264::ProcessRtpPacket(packet, dependencyDescriptorContext);
								}

								case RTC::RTP::RtpCodecMimeType::Subtype::AV1:
								{
									return Codecs::AV1::ProcessRtpPacket(packet, dependencyDescriptorContext);
								}

								default:;
							}

							break;
						}

						case RTC::RTP::RtpCodecMimeType::Type::AUDIO:
						{
							switch (mimeType.subtype)
							{
								case RTC::RTP::RtpCodecMimeType::Subtype::OPUS:
								case RTC::RTP::RtpCodecMimeType::Subtype::MULTIOPUS:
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
				  RTC::RTP::RtpParameters::Type type, const RTC::RTP::RtpCodecMimeType& mimeType)
				{
					switch (type)
					{
						case RTC::RTP::RtpParameters::Type::SIMPLE:
						{
							return true;
						}

						case RTC::RTP::RtpParameters::Type::SIMULCAST:
						{
							// NOTE: We want a switch here, as in every other check per media type.
							// NOLINTNEXTLINE(readability-trivial-switch)
							switch (mimeType.type)
							{
								case RTC::RTP::RtpCodecMimeType::Type::VIDEO:
								{
									switch (mimeType.subtype)
									{
										case RTC::RTP::RtpCodecMimeType::Subtype::VP8:
										case RTC::RTP::RtpCodecMimeType::Subtype::VP9:
										case RTC::RTP::RtpCodecMimeType::Subtype::H264:
										case RTC::RTP::RtpCodecMimeType::Subtype::AV1:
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

						case RTC::RTP::RtpParameters::Type::SVC:
						{
							// NOTE: We want a switch here, as in every other check per media type.
							// NOLINTNEXTLINE(readability-trivial-switch)
							switch (mimeType.type)
							{
								case RTC::RTP::RtpCodecMimeType::Type::VIDEO:
								{
									switch (mimeType.subtype)
									{
										case RTC::RTP::RtpCodecMimeType::Subtype::VP8:
										case RTC::RTP::RtpCodecMimeType::Subtype::VP9:
										case RTC::RTP::RtpCodecMimeType::Subtype::H264:
										case RTC::RTP::RtpCodecMimeType::Subtype::AV1:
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

						case RTC::RTP::RtpParameters::Type::PIPE:
						{
							return true;
						}

							NO_DEFAULT();
					}
				}

				static EncodingContext* CreateEncodingContext(
				  const RTC::RTP::RtpCodecMimeType& mimeType, const Codecs::EncodingContext::Params& params)
				{
					switch (mimeType.type)
					{
						case RTC::RTP::RtpCodecMimeType::Type::VIDEO:
						{
							switch (mimeType.subtype)
							{
								case RTC::RTP::RtpCodecMimeType::Subtype::VP8:
								{
									return new Codecs::VP8::EncodingContext(params);
								}

								case RTC::RTP::RtpCodecMimeType::Subtype::VP9:
								{
									return new Codecs::VP9::EncodingContext(params);
								}

								case RTC::RTP::RtpCodecMimeType::Subtype::AV1:
								{
									return new Codecs::AV1::EncodingContext(params);
								}

								case RTC::RTP::RtpCodecMimeType::Subtype::H264:
								{
									return new Codecs::H264::EncodingContext(params);
								}

								default:
								{
									return nullptr;
								}
							}
						}

						case RTC::RTP::RtpCodecMimeType::Type::AUDIO:
						{
							switch (mimeType.subtype)
							{
								case RTC::RTP::RtpCodecMimeType::Subtype::OPUS:
								case RTC::RTP::RtpCodecMimeType::Subtype::MULTIOPUS:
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
