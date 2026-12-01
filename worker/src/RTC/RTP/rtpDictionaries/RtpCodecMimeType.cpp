#define MS_CLASS "RTC::RTP::RtpCodecMimeType"
// #define MS_LOG_DEV_LEVEL 3

#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "RTC/RTP/rtpDictionaries.hpp"
#include "Utils.hpp"

namespace RTC
{
	namespace RTP
	{
		/* Class variables. */

		// NOLINTNEXTLINE(bugprone-throwing-static-initialization)
		const ankerl::unordered_dense::map<std::string, RtpCodecMimeType::Type> RtpCodecMimeType::String2Type = {
			{ "audio", RtpCodecMimeType::Type::AUDIO },
      { "video", RtpCodecMimeType::Type::VIDEO }
		};

		// NOLINTNEXTLINE(bugprone-throwing-static-initialization)
		const ankerl::unordered_dense::map<RtpCodecMimeType::Type, std::string> RtpCodecMimeType::Type2String = {
			{ RtpCodecMimeType::Type::AUDIO, "audio" },
      { RtpCodecMimeType::Type::VIDEO, "video" }
		};

		const ankerl::unordered_dense::map<std::string, RtpCodecMimeType::Subtype>
		  // NOLINTNEXTLINE(bugprone-throwing-static-initialization)
		  RtpCodecMimeType::String2Subtype = {
			  // Audio codecs:
			  { "opus",            RtpCodecMimeType::Subtype::OPUS            },
			  { "multiopus",       RtpCodecMimeType::Subtype::MULTIOPUS       },
			  { "pcma",            RtpCodecMimeType::Subtype::PCMA            },
			  { "pcmu",            RtpCodecMimeType::Subtype::PCMU            },
			  { "isac",            RtpCodecMimeType::Subtype::ISAC            },
			  { "g722",            RtpCodecMimeType::Subtype::G722            },
			  { "ilbc",            RtpCodecMimeType::Subtype::ILBC            },
			  { "silk",            RtpCodecMimeType::Subtype::SILK            },
			  // Video codecs:
			  { "vp8",             RtpCodecMimeType::Subtype::VP8             },
			  { "vp9",             RtpCodecMimeType::Subtype::VP9             },
			  { "h264",            RtpCodecMimeType::Subtype::H264            },
			  { "av1",             RtpCodecMimeType::Subtype::AV1             },
			  // Complementary codecs:
			  { "cn",              RtpCodecMimeType::Subtype::CN              },
			  { "telephone-event", RtpCodecMimeType::Subtype::TELEPHONE_EVENT },
			  // Feature codecs:
			  { "rtx",             RtpCodecMimeType::Subtype::RTX             },
			  { "ulpfec",          RtpCodecMimeType::Subtype::ULPFEC          },
			  { "flexfec",         RtpCodecMimeType::Subtype::FLEXFEC         },
			  { "x-ulpfecuc",      RtpCodecMimeType::Subtype::X_ULPFECUC      },
			  { "red",             RtpCodecMimeType::Subtype::RED             }
		};

		const ankerl::unordered_dense::map<RtpCodecMimeType::Subtype, std::string>
		  // NOLINTNEXTLINE(bugprone-throwing-static-initialization)
		  RtpCodecMimeType::Subtype2String = {
			  // Audio codecs:
			  { RtpCodecMimeType::Subtype::OPUS,            "opus"            },
			  { RtpCodecMimeType::Subtype::MULTIOPUS,       "multiopus"       },
			  { RtpCodecMimeType::Subtype::PCMA,            "PCMA"            },
			  { RtpCodecMimeType::Subtype::PCMU,            "PCMU"            },
			  { RtpCodecMimeType::Subtype::ISAC,            "ISAC"            },
			  { RtpCodecMimeType::Subtype::G722,            "G722"            },
			  { RtpCodecMimeType::Subtype::ILBC,            "iLBC"            },
			  { RtpCodecMimeType::Subtype::SILK,            "SILK"            },
			  // Video codecs:
			  { RtpCodecMimeType::Subtype::VP8,             "VP8"             },
			  { RtpCodecMimeType::Subtype::VP9,             "VP9"             },
			  { RtpCodecMimeType::Subtype::H264,            "H264"            },
			  { RtpCodecMimeType::Subtype::AV1,             "AV1"             },
			  // Complementary codecs:
			  { RtpCodecMimeType::Subtype::CN,              "CN"              },
			  { RtpCodecMimeType::Subtype::TELEPHONE_EVENT, "telephone-event" },
			  // Feature codecs:
			  { RtpCodecMimeType::Subtype::RTX,             "rtx"             },
			  { RtpCodecMimeType::Subtype::ULPFEC,          "ulpfec"          },
			  { RtpCodecMimeType::Subtype::FLEXFEC,         "flexfec"         },
			  { RtpCodecMimeType::Subtype::X_ULPFECUC,      "x-ulpfecuc"      },
			  { RtpCodecMimeType::Subtype::RED,             "red"             }
		};

		/* Instance methods. */

		void RtpCodecMimeType::SetMimeType(const std::string& mimeType)
		{
			MS_TRACE();

			const auto slashPos = mimeType.find('/');

			if (slashPos == std::string::npos || slashPos == 0 || slashPos == mimeType.length() - 1)
			{
				MS_THROW_TYPE_ERROR("wrong codec MIME");
			}

			std::string type    = mimeType.substr(0, slashPos);
			std::string subtype = mimeType.substr(slashPos + 1);

			// Force lowercase names.
			Utils::String::ToLowerCase(type);
			Utils::String::ToLowerCase(subtype);

			// Set MIME type.
			{
				const auto it = RtpCodecMimeType::String2Type.find(type);

				if (it == RtpCodecMimeType::String2Type.end())
				{
					MS_THROW_TYPE_ERROR("unknown codec MIME type '%s'", type.c_str());
				}

				const auto& [typeString, typeValue] = *it;

				this->type = typeValue;
			}

			// Set MIME subtype.
			{
				const auto it = RtpCodecMimeType::String2Subtype.find(subtype);

				if (it == RtpCodecMimeType::String2Subtype.end())
				{
					MS_THROW_TYPE_ERROR("unknown codec MIME subtype '%s'", subtype.c_str());
				}

				const auto& [subtypeString, subtypeValue] = *it;

				this->subtype = subtypeValue;
			}

			// Set `mimeType`.
			this->mimeType = RtpCodecMimeType::Type2String.at(this->type) + "/" +
			                 RtpCodecMimeType::Subtype2String.at(this->subtype);
		}

		void RtpCodecMimeType::UpdateMimeType()
		{
			MS_TRACE();

			// Set `mimeType`.
			this->mimeType = RtpCodecMimeType::Type2String.at(this->type) + "/" +
			                 RtpCodecMimeType::Subtype2String.at(this->subtype);
		}
	} // namespace RTP
} // namespace RTC
