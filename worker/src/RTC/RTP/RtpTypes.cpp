#define MS_CLASS "RTC::RTP::Types"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/RTP/RtpTypes.hpp"
#include "FbsConversions.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "RTC/RTP/Codecs/Tools.hpp"
#include "Utils.hpp"
#include <flatbuffers/flatbuffers.h>
#include <array>
#include <charconv> // std::to_chars()
#include <limits>   // std::numeric_limits

namespace RTC
{
	namespace RTP
	{
		namespace Types
		{
			/* Static. */

			static constexpr std::string_view AptString{ "apt" };

			/* KeyValueParameters instance methods. */

			KeyValueParameters::KeyValueParameters(
			  const flatbuffers::Vector<flatbuffers::Offset<FBS::RTC::RTP::Types::KeyValueParametersEntry>>* data)
			{
				MS_TRACE();

				for (const auto* parameter : *data)
				{
					const auto key = parameter->key()->str();

					switch (parameter->value_type())
					{
						case FBS::RTC::RTP::Types::KeyValueParametersValue::KeyValueParametersInteger:
						{
							this->mapKeyValues.emplace(
							  key, parameter->value_as_KeyValueParametersInteger()->value());

							break;
						}

						case FBS::RTC::RTP::Types::KeyValueParametersValue::KeyValueParametersDouble:
						{
							this->mapKeyValues.emplace(key, parameter->value_as_KeyValueParametersDouble()->value());

							break;
						}

						case FBS::RTC::RTP::Types::KeyValueParametersValue::KeyValueParametersString:
						{
							this->mapKeyValues.emplace(
							  key, parameter->value_as_KeyValueParametersString()->value()->str());

							break;
						}

						default:; // Just ignore other value types.
					}
				}
			}

			std::vector<flatbuffers::Offset<FBS::RTC::RTP::Types::KeyValueParametersEntry>> KeyValueParameters::FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) const
			{
				MS_TRACE();

				std::vector<flatbuffers::Offset<FBS::RTC::RTP::Types::KeyValueParametersEntry>> parameters;

				for (const auto& [key, value] : this->mapKeyValues)
				{
					if (const auto* integerValue = std::get_if<int32_t>(std::addressof(value)))
					{
						const auto valueOffset =
						  FBS::RTC::RTP::Types::CreateKeyValueParametersInteger(builder, *integerValue);

						parameters.emplace_back(
						  FBS::RTC::RTP::Types::CreateKeyValueParametersEntryDirect(
						    builder,
						    key.c_str(),
						    FBS::RTC::RTP::Types::KeyValueParametersValue::KeyValueParametersInteger,
						    valueOffset.Union()));
					}
					else if (const auto* doubleValue = std::get_if<double>(std::addressof(value)))
					{
						const auto valueOffset =
						  FBS::RTC::RTP::Types::CreateKeyValueParametersDouble(builder, *doubleValue);

						parameters.emplace_back(
						  FBS::RTC::RTP::Types::CreateKeyValueParametersEntryDirect(
						    builder,
						    key.c_str(),
						    FBS::RTC::RTP::Types::KeyValueParametersValue::KeyValueParametersDouble,
						    valueOffset.Union()));
					}
					else
					{
						const auto& stringValue = std::get<std::string>(value);
						const auto valueOffset  = FBS::RTC::RTP::Types::CreateKeyValueParametersStringDirect(
						  builder, stringValue.c_str());

						parameters.emplace_back(
						  FBS::RTC::RTP::Types::CreateKeyValueParametersEntryDirect(
						    builder,
						    key.c_str(),
						    FBS::RTC::RTP::Types::KeyValueParametersValue::KeyValueParametersString,
						    valueOffset.Union()));
					}
				}

				return parameters;
			}

			bool KeyValueParameters::HasInteger(std::string_view key) const
			{
				MS_TRACE();

				const auto it = this->mapKeyValues.find(key);

				if (it == this->mapKeyValues.end())
				{
					return false;
				}

				const auto& value = it->second;

				return std::holds_alternative<int32_t>(value);
			}

			bool KeyValueParameters::HasZeroOrPositiveInteger(std::string_view key) const
			{
				MS_TRACE();

				const auto it = this->mapKeyValues.find(key);

				if (it == this->mapKeyValues.end())
				{
					return false;
				}

				const auto& value        = it->second;
				const auto* integerValue = std::get_if<int32_t>(std::addressof(value));

				return integerValue != nullptr && *integerValue >= 0;
			}

			bool KeyValueParameters::HasDouble(std::string_view key) const
			{
				MS_TRACE();

				const auto it = this->mapKeyValues.find(key);

				if (it == this->mapKeyValues.end())
				{
					return false;
				}

				const auto& value = it->second;

				return std::holds_alternative<double>(value);
			}

			bool KeyValueParameters::HasString(std::string_view key) const
			{
				MS_TRACE();

				const auto it = this->mapKeyValues.find(key);

				if (it == this->mapKeyValues.end())
				{
					return false;
				}

				const auto& value = it->second;

				return std::holds_alternative<std::string>(value);
			}

			int32_t KeyValueParameters::GetInteger(std::string_view key) const
			{
				MS_TRACE();

				const auto it = this->mapKeyValues.find(key);

				MS_ASSERT(
				  it != this->mapKeyValues.end(),
				  "key does not exist [key:%.*s]",
				  static_cast<int>(key.size()),
				  key.data());

				const auto& value        = it->second;
				const auto* integerValue = std::get_if<int32_t>(std::addressof(value));

				MS_ASSERT(
				  integerValue != nullptr,
				  "value is not an integer [key:%.*s]",
				  static_cast<int>(key.size()),
				  key.data());

				return *integerValue;
			}

			double KeyValueParameters::GetDouble(std::string_view key) const
			{
				MS_TRACE();

				const auto it = this->mapKeyValues.find(key);

				MS_ASSERT(
				  it != this->mapKeyValues.end(),
				  "key does not exist [key:%.*s]",
				  static_cast<int>(key.size()),
				  key.data());

				const auto& value       = it->second;
				const auto* doubleValue = std::get_if<double>(std::addressof(value));

				MS_ASSERT(
				  doubleValue != nullptr,
				  "value is not a double [key:%.*s]",
				  static_cast<int>(key.size()),
				  key.data());

				return *doubleValue;
			}

			const std::string& KeyValueParameters::GetString(std::string_view key) const
			{
				MS_TRACE();

				const auto it = this->mapKeyValues.find(key);

				MS_ASSERT(
				  it != this->mapKeyValues.end(),
				  "key does not exist [key:%.*s]",
				  static_cast<int>(key.size()),
				  key.data());

				const auto& value       = it->second;
				const auto* stringValue = std::get_if<std::string>(std::addressof(value));

				MS_ASSERT(
				  stringValue != nullptr,
				  "value is not a string [key:%.*s]",
				  static_cast<int>(key.size()),
				  key.data());

				return *stringValue;
			}

			std::string KeyValueParameters::Stringify() const
			{
				MS_TRACE();

				std::string str;

				for (const auto& [key, value] : this->mapKeyValues)
				{
					if (!str.empty())
					{
						str += ';';
					}

					str += key;
					str += '=';

					if (const auto* integerValue = std::get_if<int32_t>(std::addressof(value)))
					{
						str += std::to_string(*integerValue);
					}
					else if (const auto* doubleValue = std::get_if<double>(std::addressof(value)))
					{
						// The shortest representation of a double takes 24 characters at most.
						std::array<char, 32> buffer{};

						const auto result =
						  std::to_chars(buffer.data(), buffer.data() + buffer.size(), *doubleValue);

						str.append(buffer.data(), result.ptr);
					}
					else
					{
						str += std::get<std::string>(value);
					}
				}

				return str;
			}

			/* RtpCodecMimeType instance methods. */

			RtpCodecMimeType::RtpCodecMimeType(MediaKind type, RtpCodecMimeSubtype subtype)
			  : type(type), subtype(subtype)
			{
				MS_TRACE();
			}

			RtpCodecMimeType::RtpCodecMimeType(std::string_view mimeType)
			{
				MS_TRACE();

				const auto slashPos = mimeType.find('/');

				if (slashPos == std::string_view::npos || slashPos == 0 || slashPos == mimeType.length() - 1)
				{
					MS_THROW_TYPE_ERROR("wrong codec MIME");
				}

				std::string type(mimeType.substr(0, slashPos));
				std::string subtype(mimeType.substr(slashPos + 1));

				// Force lowercase names.
				Utils::String::ToLowerCase(type);
				Utils::String::ToLowerCase(subtype);

				// Set MIME type.
				{
					const auto typeValue = MediaKindFromString(type);

					if (!typeValue.has_value())
					{
						MS_THROW_TYPE_ERROR("unknown codec MIME type '%s'", type.c_str());
					}

					this->type = typeValue.value();
				}

				// Set MIME subtype.
				{
					const auto subtypeValue = RtpCodecMimeSubtypeFromString(subtype);

					if (!subtypeValue.has_value())
					{
						MS_THROW_TYPE_ERROR("unknown codec MIME subtype '%s'", subtype.c_str());
					}

					this->subtype = subtypeValue.value();
				}
			}

			std::string RtpCodecMimeType::ToString() const
			{
				MS_TRACE();

				return std::string(MediaKindToString(this->type)) + "/" +
				       std::string(RtpCodecMimeSubtypeToString(this->subtype));
			}

			/* RtcpFeedback instance methods. */

			RtcpFeedback::RtcpFeedback(const FBS::RTC::RTP::Types::RtcpFeedback* data)
			  : type(data->type()->str())
			{
				MS_TRACE();

				if (flatbuffers::IsFieldPresent(data, FBS::RTC::RTP::Types::RtcpFeedback::VT_PARAMETER))
				{
					this->parameter = data->parameter()->str();
				}
			}

			flatbuffers::Offset<FBS::RTC::RTP::Types::RtcpFeedback> RtcpFeedback::FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) const
			{
				MS_TRACE();

				return FBS::RTC::RTP::Types::CreateRtcpFeedbackDirect(
				  builder, this->type.c_str(), this->parameter.empty() ? nullptr : this->parameter.c_str());
			}

			/* RtpCodecParameters instance methods. */

			RtpCodecParameters::RtpCodecParameters(const FBS::RTC::RTP::Types::RtpCodecParameters* data)
			  : // This may throw.
			    mimeType(data->mimeType()->string_view()),
			    payloadType(data->payloadType()),
			    clockRate(data->clockRate()),
			    parameters(
			      flatbuffers::IsFieldPresent(data, FBS::RTC::RTP::Types::RtpCodecParameters::VT_PARAMETERS)
			        ? KeyValueParameters(data->parameters())
							: KeyValueParameters())
			{
				MS_TRACE();

				// The payload type field of the RTP header is 7 bits long.
				if (this->payloadType > 127)
				{
					MS_THROW_TYPE_ERROR("invalid payloadType %" PRIu8 " (greater than 127)", this->payloadType);
				}

				// The clock rate divides the RTP timestamps to turn them into time.
				if (this->clockRate == 0)
				{
					MS_THROW_TYPE_ERROR("invalid clockRate 0");
				}

				// `channels` is optional.
				if (const auto channels = data->channels(); channels.has_value())
				{
					this->channels = channels.value();
				}

				// `rtcpFeedback` is optional.
				if (flatbuffers::IsFieldPresent(data, FBS::RTC::RTP::Types::RtpCodecParameters::VT_RTCPFEEDBACK))
				{
					this->rtcpFeedback.reserve(data->rtcpFeedback()->size());

					for (const auto* entry : *data->rtcpFeedback())
					{
						this->rtcpFeedback.emplace_back(entry);
					}
				}

				// Validate codec.
				ValidateCodec();
			}

			flatbuffers::Offset<FBS::RTC::RTP::Types::RtpCodecParameters> RtpCodecParameters::FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) const
			{
				MS_TRACE();

				const auto parameters = this->parameters.FillBuffer(builder);

				std::vector<flatbuffers::Offset<FBS::RTC::RTP::Types::RtcpFeedback>> rtcpFeedback;

				rtcpFeedback.reserve(this->rtcpFeedback.size());

				for (const auto& fb : this->rtcpFeedback)
				{
					rtcpFeedback.emplace_back(fb.FillBuffer(builder));
				}

				return FBS::RTC::RTP::Types::CreateRtpCodecParametersDirect(
				  builder,
				  this->mimeType.ToString().c_str(),
				  this->payloadType,
				  this->clockRate,
				  this->mimeType.GetType() == MediaKind::AUDIO
				    ? flatbuffers::Optional<uint8_t>(this->channels)
						: flatbuffers::nullopt,
				  std::addressof(parameters),
				  std::addressof(rtcpFeedback));
			}

			std::string RtpCodecParameters::FillBufferStats(
			  flatbuffers::FlatBufferBuilder& builder,
			  RTC::StatsCollector& statsCollector,
			  int64_t timestamp,
			  const std::string& transportStatsId,
			  const std::string& ownerId) const
			{
				MS_TRACE();

				const std::string statsId = "codec-" + std::to_string(this->payloadType) + "-" + ownerId;
				const std::string sdpFmtpLine = this->parameters.Stringify();

				const auto statsOffset = FBS::RTC::RTP::Types::CreateCodecStatsDirect(
				  builder,
				  /*id*/
				  statsId.c_str(),
				  /*timestamp*/
				  timestamp,
				  /*transportId*/
				  transportStatsId.c_str(),
				  /*payloadType*/
				  this->payloadType,
				  /*mimeType*/
				  this->mimeType.ToString().c_str(),
				  /*clockRate*/
				  this->clockRate,
				  /*channels*/
				  this->mimeType.GetType() == MediaKind::AUDIO
				    ? flatbuffers::Optional<uint8_t>(this->channels)
				    : flatbuffers::nullopt,
				  /*sdpFmtpLine*/
				  sdpFmtpLine.empty() ? nullptr : sdpFmtpLine.c_str());

				statsCollector.Add(
				  builder, FBS::RTC::StatsCollectorStatsData::CodecStats, statsOffset.Union());

				return statsId;
			}

			bool RtpCodecParameters::HasRtcpFeedbackType(std::string_view type) const
			{
				MS_TRACE();

				return std::ranges::any_of(
				  this->rtcpFeedback,
				  [type](const RtcpFeedback& fb) -> bool
				  {
					  return fb.type == type;
				  });
			}

			void RtpCodecParameters::ValidateCodec() const
			{
				MS_TRACE();

				// Check per MIME parameters.
				// NOTE: We want a switch here, as in every other check per codec.
				// NOLINTNEXTLINE(readability-trivial-switch)
				switch (this->mimeType.GetSubtype())
				{
					case RtpCodecMimeSubtype::RTX:
					{
						// A RTX codec must have 'apt' parameter.
						if (!this->parameters.HasZeroOrPositiveInteger(AptString))
						{
							MS_THROW_TYPE_ERROR("missing apt parameter in RTX codec");
						}

						break;
					}

					default:;
				}
			}

			/* RtpRtxParameters instance methods. */

			RtpRtxParameters::RtpRtxParameters(const FBS::RTC::RTP::Types::RtpRtxParameters* data)
			  : ssrc(data->ssrc())
			{
				MS_TRACE();
			}

			flatbuffers::Offset<FBS::RTC::RTP::Types::RtpRtxParameters> RtpRtxParameters::FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) const
			{
				MS_TRACE();

				return FBS::RTC::RTP::Types::CreateRtpRtxParameters(builder, this->ssrc);
			}

			/* RtpEncodingParameters instance methods. */

			RtpEncodingParameters::RtpEncodingParameters(const FBS::RTC::RTP::Types::RtpEncodingParameters* data)
			  : ssrc(data->ssrc()), codecPayloadType(data->codecPayloadType()), dtx(data->dtx())
			{
				MS_TRACE();

				// `rid` is optional.
				if (flatbuffers::IsFieldPresent(data, FBS::RTC::RTP::Types::RtpEncodingParameters::VT_RID))
				{
					this->rid = data->rid()->str();
				}

				// `rtx` is optional.
				if (flatbuffers::IsFieldPresent(data, FBS::RTC::RTP::Types::RtpEncodingParameters::VT_RTX))
				{
					this->rtx.emplace(data->rtx());
				}

				// `maxBitrate` is optional.
				if (const auto maxBitrate = data->maxBitrate(); maxBitrate.has_value())
				{
					// NOTE: The API gives an unsigned 64 bits bitrate, so it is clamped here.
					this->maxBitrate = static_cast<int64_t>(std::min<uint64_t>(
					  maxBitrate.value(), static_cast<uint64_t>(std::numeric_limits<int64_t>::max())));
				}

				// `scalabilityMode` is optional.
				if (flatbuffers::IsFieldPresent(data, FBS::RTC::RTP::Types::RtpEncodingParameters::VT_SCALABILITYMODE))
				{
					// Reads 1 or 2 decimal digits, the first one not 0, and moves `ptr`
					// past them.
					const auto readLayers = [](const char*& ptr, const char* end) -> std::optional<uint8_t>
					{
						if (ptr == end || *ptr < '1' || *ptr > '9')
						{
							return std::nullopt;
						}

						auto layers = static_cast<uint8_t>(*ptr - '0');

						++ptr;

						if (ptr != end && *ptr >= '0' && *ptr <= '9')
						{
							layers = static_cast<uint8_t>((layers * 10) + (*ptr - '0'));

							++ptr;
						}

						return layers;
					};

					const auto scalabilityMode = data->scalabilityMode()->string_view();
					const char* const end      = scalabilityMode.data() + scalabilityMode.size();
					const char* ptr            = scalabilityMode.data();

					// The format is "L" or "S", the number of spatial layers, "T", the
					// number of temporal layers and an optional "_KEY" suffix. Anything
					// after that is ignored.
					if (ptr == end || (*ptr != 'L' && *ptr != 'S'))
					{
						MS_THROW_TYPE_ERROR(
						  "invalid scalabilityMode '%.*s'",
						  static_cast<int>(scalabilityMode.size()),
						  scalabilityMode.data());
					}

					++ptr;

					const auto spatialLayers = readLayers(ptr, end);

					if (!spatialLayers.has_value() || ptr == end || *ptr != 'T')
					{
						MS_THROW_TYPE_ERROR(
						  "invalid scalabilityMode '%.*s'",
						  static_cast<int>(scalabilityMode.size()),
						  scalabilityMode.data());
					}

					++ptr;

					const auto temporalLayers = readLayers(ptr, end);

					if (!temporalLayers.has_value())
					{
						MS_THROW_TYPE_ERROR(
						  "invalid scalabilityMode '%.*s'",
						  static_cast<int>(scalabilityMode.size()),
						  scalabilityMode.data());
					}

					this->scalabilityMode = scalabilityMode;
					this->spatialLayers   = spatialLayers.value();
					this->temporalLayers  = temporalLayers.value();
					this->ksvc            = std::string_view(ptr, end).starts_with("_KEY");
				}
			}

			flatbuffers::Offset<FBS::RTC::RTP::Types::RtpEncodingParameters> RtpEncodingParameters::FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) const
			{
				MS_TRACE();

				return FBS::RTC::RTP::Types::CreateRtpEncodingParametersDirect(
				  builder,
				  this->ssrc,
				  !this->rid.empty() ? this->rid.c_str() : nullptr,
				  this->codecPayloadType,
				  this->rtx.has_value() ? this->rtx.value().FillBuffer(builder) : 0,
				  this->dtx,
				  this->scalabilityMode.c_str(),
				  this->maxBitrate.has_value()
				    ? flatbuffers::Optional<uint64_t>(static_cast<uint64_t>(this->maxBitrate.value()))
						: flatbuffers::nullopt);
			}

			/* RtpHeaderExtensionParameters instance methods. */

			RtpHeaderExtensionParameters::RtpHeaderExtensionParameters(
			  const FBS::RTC::RTP::Types::RtpHeaderExtensionParameters* data)
			  : // This may throw.
			    type(FbsConversions::RtpHeaderExtensionUriTypeFromFbs(data->uri())),
			    id(data->id()),
			    encrypt(data->encrypt()),
			    parameters(
			      flatbuffers::IsFieldPresent(
			        data, FBS::RTC::RTP::Types::RtpHeaderExtensionParameters::VT_PARAMETERS)
			        ? KeyValueParameters(data->parameters())
							: KeyValueParameters())
			{
				MS_TRACE();

				// Don't allow id 0.
				if (this->id == 0)
				{
					MS_THROW_TYPE_ERROR("invalid id 0");
				}
			}

			flatbuffers::Offset<FBS::RTC::RTP::Types::RtpHeaderExtensionParameters> RtpHeaderExtensionParameters::FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) const
			{
				MS_TRACE();

				const auto parameters = this->parameters.FillBuffer(builder);

				return FBS::RTC::RTP::Types::CreateRtpHeaderExtensionParametersDirect(
				  builder,
				  FbsConversions::RtpHeaderExtensionUriTypeToFbs(this->type),
				  this->id,
				  this->encrypt,
				  std::addressof(parameters));
			}

			/* RtcpParameters instance methods. */

			RtcpParameters::RtcpParameters(const FBS::RTC::RTP::Types::RtcpParameters* data)
			  : reducedSize(data->reducedSize())
			{
				MS_TRACE();

				// `cname` is mandatory. It is what identifies the streams that come from a same
				// sender, and hence share its clock, so media of a sender that comes with no CNAME
				// cannot be synchronized against the rest of the media of that same sender.
				if (!flatbuffers::IsFieldPresent(data, FBS::RTC::RTP::Types::RtcpParameters::VT_CNAME))
				{
					MS_THROW_TYPE_ERROR("missing cname");
				}

				this->cname = data->cname()->str();

				if (this->cname.empty())
				{
					MS_THROW_TYPE_ERROR("empty cname");
				}

				// The `cname` is sent in a SDES item, whose length field takes 8 bits.
				if (this->cname.size() > std::numeric_limits<uint8_t>::max())
				{
					MS_THROW_TYPE_ERROR(
					  "cname too long [len:%zu, max len:%zu]",
					  this->cname.size(),
					  static_cast<size_t>(std::numeric_limits<uint8_t>::max()));
				}
			}

			flatbuffers::Offset<FBS::RTC::RTP::Types::RtcpParameters> RtcpParameters::FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) const
			{
				MS_TRACE();

				return FBS::RTC::RTP::Types::CreateRtcpParametersDirect(
				  builder, this->cname.c_str(), this->reducedSize);
			}

			/* RtpParameters instance methods. */

			RtpParameters::RtpParameters(const FBS::RTC::RTP::Types::RtpParameters* data)
			  : // This may throw.
			    rtcp(data->rtcp())
			{
				MS_TRACE();

				// `mid` is optional.
				if (data->mid())
				{
					this->mid = data->mid()->str();
				}

				this->codecs.reserve(data->codecs()->size());

				for (const auto* entry : *data->codecs())
				{
					// This may throw due to the constructor of `RtpCodecParameters`.
					this->codecs.emplace_back(entry);
				}

				if (this->codecs.empty())
				{
					MS_THROW_TYPE_ERROR("empty codecs");
				}

				this->encodings.reserve(data->encodings()->size());

				for (const auto* entry : *data->encodings())
				{
					// This may throw due to the constructor of `RtpEncodingParameters`.
					this->encodings.emplace_back(entry);
				}

				if (this->encodings.empty())
				{
					MS_THROW_TYPE_ERROR("empty encodings");
				}

				this->headerExtensions.reserve(data->headerExtensions()->size());

				for (const auto* entry : *data->headerExtensions())
				{
					// This may throw due to the constructor of `RtpHeaderExtensionParameters`.
					this->headerExtensions.emplace_back(entry);
				}

				// `msid` is optional.
				if (data->msid())
				{
					this->msid = data->msid()->str();
				}

				// Validate RTP parameters.
				ValidateCodecs();
				ValidateEncodings();
			}

			flatbuffers::Offset<FBS::RTC::RTP::Types::RtpParameters> RtpParameters::FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) const
			{
				MS_TRACE();

				// Add codecs.
				std::vector<flatbuffers::Offset<FBS::RTC::RTP::Types::RtpCodecParameters>> codecs;

				codecs.reserve(this->codecs.size());

				for (const auto& codec : this->codecs)
				{
					codecs.emplace_back(codec.FillBuffer(builder));
				}

				// Add encodings.
				std::vector<flatbuffers::Offset<FBS::RTC::RTP::Types::RtpEncodingParameters>> encodings;

				encodings.reserve(this->encodings.size());

				for (const auto& encoding : this->encodings)
				{
					encodings.emplace_back(encoding.FillBuffer(builder));
				}

				// Add `headerExtensions`.
				std::vector<flatbuffers::Offset<FBS::RTC::RTP::Types::RtpHeaderExtensionParameters>> headerExtensions;

				headerExtensions.reserve(this->headerExtensions.size());

				for (const auto& headerExtension : this->headerExtensions)
				{
					headerExtensions.emplace_back(headerExtension.FillBuffer(builder));
				}

				// Add `rtcp`.
				const auto rtcp = this->rtcp.FillBuffer(builder);

				return FBS::RTC::RTP::Types::CreateRtpParametersDirect(
				  builder,
				  !this->mid.empty() ? this->mid.c_str() : nullptr,
				  std::addressof(codecs),
				  std::addressof(headerExtensions),
				  std::addressof(encodings),
				  rtcp,
				  !this->msid.empty() ? this->msid.c_str() : nullptr);
			}

			std::optional<RtpParametersType> RtpParameters::GetType() const
			{
				MS_TRACE();

				std::optional<RtpParametersType> type;

				if (this->encodings.size() == 1)
				{
					// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
					const auto& encoding   = this->encodings[0];
					const auto& mediaCodec = GetCodecForEncoding(encoding);

					if (encoding.spatialLayers > 1 || encoding.temporalLayers > 1)
					{
						if (RTC::RTP::Codecs::Tools::IsValidTypeForCodec(RtpParametersType::SVC, mediaCodec.mimeType))
						{
							type.emplace(RtpParametersType::SVC);
						}
						else if (
						  RTC::RTP::Codecs::Tools::IsValidTypeForCodec(
						    RtpParametersType::SIMULCAST, mediaCodec.mimeType))
						{
							type.emplace(RtpParametersType::SIMULCAST);
						}
					}
					else
					{
						type.emplace(RtpParametersType::SIMPLE);
					}
				}
				else if (this->encodings.size() > 1)
				{
					type.emplace(RtpParametersType::SIMULCAST);
				}

				return type;
			}

			const RtpCodecParameters& RtpParameters::GetCodecForEncoding(
			  const RtpEncodingParameters& encoding) const
			{
				MS_TRACE();

				// NOTE: `ValidateEncodings()` has already given every encoding a payload type.
				// NOLINTNEXTLINE(bugprone-unchecked-optional-access)
				const uint8_t payloadType = encoding.codecPayloadType.value();

				for (const auto& codec : this->codecs)
				{
					if (codec.payloadType == payloadType)
					{
						return codec;
					}
				}

				// This should never happen.
				MS_ABORT("no valid codec payload type for the given encoding");
			}

			const RtpCodecParameters* RtpParameters::GetRtxCodecForEncoding(
			  const RtpEncodingParameters& encoding) const
			{
				MS_TRACE();

				// NOTE: `ValidateEncodings()` has already given every encoding a payload type.
				// NOLINTNEXTLINE(bugprone-unchecked-optional-access)
				const uint8_t payloadType = encoding.codecPayloadType.value();

				for (const auto& codec : this->codecs)
				{
					// NOTE: Only RTX codecs are guaranteed to have an 'apt' parameter.
					if (codec.mimeType.GetSubtype() != RtpCodecMimeSubtype::RTX)
					{
						continue;
					}

					// NOTE: `RtpCodecParameters` already checked that 'apt' is zero or a
					// positive integer.
					const auto apt = static_cast<uint32_t>(codec.parameters.GetInteger(AptString));

					if (apt == payloadType)
					{
						return std::addressof(codec);
					}
				}

				return nullptr;
			}

			void RtpParameters::ValidateCodecs()
			{
				MS_TRACE();

				ankerl::unordered_dense::set<uint8_t> payloadTypes;

				for (const auto& codec : this->codecs)
				{
					const bool inserted = payloadTypes.insert(codec.payloadType).second;

					if (!inserted)
					{
						MS_THROW_TYPE_ERROR("duplicated payloadType");
					}

					// NOTE: We want a switch here, as in every other check per codec.
					// NOLINTNEXTLINE(readability-trivial-switch)
					switch (codec.mimeType.GetSubtype())
					{
						// A RTX codec must have 'apt' parameter pointing to a non RTX codec.
						case RtpCodecMimeSubtype::RTX:
						{
							// NOTE: `RtpCodecParameters` already checked that 'apt' is zero or a
							// positive integer.
							const auto apt = static_cast<uint32_t>(codec.parameters.GetInteger(AptString));

							const auto it = std::ranges::find_if(
							  this->codecs,
							  [apt](const RtpCodecParameters& otherCodec) -> bool
							  {
								  return otherCodec.payloadType == apt;
							  });

							if (it == this->codecs.end())
							{
								MS_THROW_TYPE_ERROR("apt in RTX codec points to a non existing codec");
							}

							const auto& otherCodec = *it;

							if (otherCodec.mimeType.GetSubtype() == RtpCodecMimeSubtype::RTX)
							{
								MS_THROW_TYPE_ERROR("apt in RTX codec points to a RTX codec");
							}
							else if (otherCodec.mimeType.GetSubtype() == RtpCodecMimeSubtype::ULPFEC)
							{
								MS_THROW_TYPE_ERROR("apt in RTX codec points to a ULPFEC codec");
							}
							else if (otherCodec.mimeType.GetSubtype() == RtpCodecMimeSubtype::FLEXFEC)
							{
								MS_THROW_TYPE_ERROR("apt in RTX codec points to a FLEXFEC codec");
							}

							break;
						}

						default:;
					}
				}
			}

			void RtpParameters::ValidateEncodings()
			{
				MS_TRACE();

				const auto firstMediaCodecIt = std::ranges::find_if(
				  this->codecs,
				  [](const RtpCodecParameters& codec) -> bool
				  {
					  return codec.mimeType.IsMediaCodec();
				  });

				if (firstMediaCodecIt == this->codecs.end())
				{
					MS_THROW_TYPE_ERROR("no media codecs found");
				}

				const auto& firstMediaCodec = *firstMediaCodecIt;

				// Iterate all the encodings, set the first `payloadType` in all of them with
				// `codecPayloadType` unset, and check that others point to a media codec.
				//
				// Also, don't allow multiple SVC spatial layers into an encoding if there
				// are more than one encoding (simulcast).
				for (auto& encoding : this->encodings)
				{
					if (encoding.spatialLayers > 1 && this->encodings.size() > 1)
					{
						MS_THROW_TYPE_ERROR(
						  "cannot use both simulcast and encodings with multiple SVC spatial layers");
					}

					if (!encoding.codecPayloadType.has_value())
					{
						encoding.codecPayloadType = firstMediaCodec.payloadType;
					}
					else
					{
						const auto it = std::ranges::find_if(
						  this->codecs,
						  [&encoding](const RtpCodecParameters& codec) -> bool
						  {
							  return codec.payloadType == encoding.codecPayloadType;
						  });

						if (it == this->codecs.end())
						{
							MS_THROW_TYPE_ERROR("unknown codecPayloadType");
						}

						const auto& codec = *it;

						// Must be a media codec.
						if (!codec.mimeType.IsMediaCodec())
						{
							MS_THROW_TYPE_ERROR("invalid codecPayloadType");
						}
					}
				}
			}
		} // namespace Types
	} // namespace RTP
} // namespace RTC
