#ifndef MS_RTC_RTP_RTP_TYPES_HPP
#define MS_RTC_RTP_RTP_TYPES_HPP

#include "common.hpp"
#include "RTC/StatsCollector.hpp"
#include <FBS/RTC/RTP/RtpTypes.h>
#include <flatbuffers/buffer.h>
#include <flatbuffers/flatbuffer_builder.h>
#include <flatbuffers/vector.h>
#include <ankerl/unordered_dense.h>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace RTC
{
	namespace RTP
	{
		namespace Types
		{
			class KeyValueParameters
			{
			private:
				/**
				 * Hash that lets `mapKeyValues` be searched with a `std::string_view`
				 * without building a `std::string`.
				 */
				struct KeyHash
				{
					/**
					 * Makes `find()` accept a `std::string_view` (together with the
					 * `std::equal_to<>` comparator of `mapKeyValues`) instead of requiring a
					 * `std::string`.
					 */
					using is_transparent = void;
					/**
					 * Tells `ankerl::unordered_dense` that the hash already spreads its bits
					 * well, so it does not mix them again.
					 */
					using is_avalanching = void;

					uint64_t operator()(std::string_view key) const noexcept
					{
						return ankerl::unordered_dense::hash<std::string_view>{}(key);
					}
				};

			public:
				KeyValueParameters() = default;

				explicit KeyValueParameters(
				  const flatbuffers::Vector<flatbuffers::Offset<FBS::RTC::RTP::Types::KeyValueParametersEntry>>*
				    data);

				std::vector<flatbuffers::Offset<FBS::RTC::RTP::Types::KeyValueParametersEntry>> FillBuffer(
				  flatbuffers::FlatBufferBuilder& builder) const;

				bool HasInteger(std::string_view key) const;

				bool HasZeroOrPositiveInteger(std::string_view key) const;

				bool HasDouble(std::string_view key) const;

				bool HasString(std::string_view key) const;

				int32_t GetInteger(std::string_view key) const;

				double GetDouble(std::string_view key) const;

				const std::string& GetString(std::string_view key) const;

				/**
				 * Serializes all the parameters as `key=value` items separated by `;`, in
				 * the order they were given.
				 *
				 * @returns An empty string if there are no parameters.
				 */
				std::string Stringify() const;

			private:
				ankerl::unordered_dense::
				  map<std::string, std::variant<int32_t, double, std::string>, KeyHash, std::equal_to<>>
				    mapKeyValues;
			};

			enum class MediaKind : uint8_t
			{
				AUDIO,
				VIDEO
			};

			constexpr std::string_view MediaKindToString(MediaKind kind)
			{
				switch (kind)
				{
					case MediaKind::AUDIO:
					{
						return "audio";
					}

					case MediaKind::VIDEO:
					{
						return "video";
					}

						NO_DEFAULT();
				}
			}

			/**
			 * @remarks
			 * - `kindStringView` must be lowercase.
			 */
			constexpr std::optional<MediaKind> MediaKindFromString(std::string_view kindStringView)
			{
				if (kindStringView == "audio")
				{
					return MediaKind::AUDIO;
				}
				else if (kindStringView == "video")
				{
					return MediaKind::VIDEO;
				}
				else
				{
					return std::nullopt;
				}
			}

			// NOTE: Each group of codecs starts at its own hundred on purpose.
			// NOLINTNEXTLINE(readability-enum-initial-value)
			enum class RtpCodecMimeSubtype : uint16_t
			{
				// Audio codecs:
				OPUS = 100,
				// Multi-channel Opus.
				MULTIOPUS,
				PCMA,
				PCMU,
				ISAC,
				G722,
				ILBC,
				SILK,
				// Video codecs:
				VP8 = 200,
				VP9,
				H264,
				AV1,
				// Complementary codecs:
				CN = 300,
				TELEPHONE_EVENT,
				// Feature codecs:
				RTX = 400,
				ULPFEC,
				X_ULPFECUC,
				FLEXFEC,
				RED
			};

			constexpr std::string_view RtpCodecMimeSubtypeToString(RtpCodecMimeSubtype subtype)
			{
				switch (subtype)
				{
						// Audio codecs.

					case RtpCodecMimeSubtype::OPUS:
					{
						return "opus";
					}

					case RtpCodecMimeSubtype::MULTIOPUS:
					{
						return "multiopus";
					}

					case RtpCodecMimeSubtype::PCMA:
					{
						return "PCMA";
					}

					case RtpCodecMimeSubtype::PCMU:
					{
						return "PCMU";
					}

					case RtpCodecMimeSubtype::ISAC:
					{
						return "ISAC";
					}

					case RtpCodecMimeSubtype::G722:
					{
						return "G722";
					}

					case RtpCodecMimeSubtype::ILBC:
					{
						return "iLBC";
					}

					case RtpCodecMimeSubtype::SILK:
					{
						return "SILK";
					}

						// Video codecs.

					case RtpCodecMimeSubtype::VP8:
					{
						return "VP8";
					}

					case RtpCodecMimeSubtype::VP9:
					{
						return "VP9";
					}

					case RtpCodecMimeSubtype::H264:
					{
						return "H264";
					}

					case RtpCodecMimeSubtype::AV1:
					{
						return "AV1";
					}

						// Complementary codecs.

					case RtpCodecMimeSubtype::CN:
					{
						return "CN";
					}

					case RtpCodecMimeSubtype::TELEPHONE_EVENT:
					{
						return "telephone-event";
					}

						// Feature codecs.

					case RtpCodecMimeSubtype::RTX:
					{
						return "rtx";
					}

					case RtpCodecMimeSubtype::ULPFEC:
					{
						return "ulpfec";
					}

					case RtpCodecMimeSubtype::FLEXFEC:
					{
						return "flexfec";
					}

					case RtpCodecMimeSubtype::X_ULPFECUC:
					{
						return "x-ulpfecuc";
					}

					case RtpCodecMimeSubtype::RED:
					{
						return "red";
					}

						NO_DEFAULT();
				}
			}

			/**
			 * @remarks
			 * - `subtypeStringView` must be lowercase.
			 */
			constexpr std::optional<RtpCodecMimeSubtype> RtpCodecMimeSubtypeFromString(
			  std::string_view subtypeStringView)
			{
				// Audio codecs.
				if (subtypeStringView == "opus")
				{
					return RtpCodecMimeSubtype::OPUS;
				}
				else if (subtypeStringView == "multiopus")
				{
					return RtpCodecMimeSubtype::MULTIOPUS;
				}
				else if (subtypeStringView == "pcma")
				{
					return RtpCodecMimeSubtype::PCMA;
				}
				else if (subtypeStringView == "pcmu")
				{
					return RtpCodecMimeSubtype::PCMU;
				}
				else if (subtypeStringView == "isac")
				{
					return RtpCodecMimeSubtype::ISAC;
				}
				else if (subtypeStringView == "g722")
				{
					return RtpCodecMimeSubtype::G722;
				}
				else if (subtypeStringView == "ilbc")
				{
					return RtpCodecMimeSubtype::ILBC;
				}
				else if (subtypeStringView == "silk")
				{
					return RtpCodecMimeSubtype::SILK;
				}
				// Video codecs.
				else if (subtypeStringView == "vp8")
				{
					return RtpCodecMimeSubtype::VP8;
				}
				else if (subtypeStringView == "vp9")
				{
					return RtpCodecMimeSubtype::VP9;
				}
				else if (subtypeStringView == "h264")
				{
					return RtpCodecMimeSubtype::H264;
				}
				else if (subtypeStringView == "av1")
				{
					return RtpCodecMimeSubtype::AV1;
				}
				// Complementary codecs.
				else if (subtypeStringView == "cn")
				{
					return RtpCodecMimeSubtype::CN;
				}
				else if (subtypeStringView == "telephone-event")
				{
					return RtpCodecMimeSubtype::TELEPHONE_EVENT;
				}
				// Feature codecs.
				else if (subtypeStringView == "rtx")
				{
					return RtpCodecMimeSubtype::RTX;
				}
				else if (subtypeStringView == "ulpfec")
				{
					return RtpCodecMimeSubtype::ULPFEC;
				}
				else if (subtypeStringView == "flexfec")
				{
					return RtpCodecMimeSubtype::FLEXFEC;
				}
				else if (subtypeStringView == "x-ulpfecuc")
				{
					return RtpCodecMimeSubtype::X_ULPFECUC;
				}
				else if (subtypeStringView == "red")
				{
					return RtpCodecMimeSubtype::RED;
				}
				else
				{
					return std::nullopt;
				}
			}

			class RtpCodecMimeType
			{
			public:
				RtpCodecMimeType(MediaKind type, RtpCodecMimeSubtype subtype);

				/**
				 * @remarks
				 * - Throws if `mimeType` is not a known "type/subtype" MIME type. The
				 *   comparison is case insensitive.
				 */
				explicit RtpCodecMimeType(std::string_view mimeType);

				bool operator==(const RtpCodecMimeType& other) const = default;

				MediaKind GetType() const
				{
					return this->type;
				}

				RtpCodecMimeSubtype GetSubtype() const
				{
					return this->subtype;
				}

				std::string ToString() const;

				bool IsMediaCodec() const
				{
					return this->subtype >= RtpCodecMimeSubtype::OPUS &&
					       this->subtype < RtpCodecMimeSubtype::CN;
				}

				bool IsComplementaryCodec() const
				{
					return this->subtype >= RtpCodecMimeSubtype::CN && this->subtype < RtpCodecMimeSubtype::RTX;
				}

				bool IsFeatureCodec() const
				{
					return this->subtype >= RtpCodecMimeSubtype::RTX;
				}

			private:
				MediaKind type;
				RtpCodecMimeSubtype subtype;
			};

			enum class RtpHeaderExtensionUriType : uint8_t
			{
				MID                    = 1,
				RTP_STREAM_ID          = 2,
				REPAIRED_RTP_STREAM_ID = 3,
				ABS_SEND_TIME          = 4,
				TRANSPORT_WIDE_CC_01   = 5,
				SSRC_AUDIO_LEVEL       = 6,
				DEPENDENCY_DESCRIPTOR  = 7,
				VIDEO_ORIENTATION      = 8,
				ABS_CAPTURE_TIME       = 9,
				PLAYOUT_DELAY          = 10,
				MEDIASOUP_PACKET_ID    = 11
			};

			class RtcpFeedback
			{
			public:
				explicit RtcpFeedback(const FBS::RTC::RTP::Types::RtcpFeedback* data);

				flatbuffers::Offset<FBS::RTC::RTP::Types::RtcpFeedback> FillBuffer(
				  flatbuffers::FlatBufferBuilder& builder) const;

			public:
				std::string type;
				std::string parameter;
			};

			class RtpCodecParameters
			{
			public:
				explicit RtpCodecParameters(const FBS::RTC::RTP::Types::RtpCodecParameters* data);

				flatbuffers::Offset<FBS::RTC::RTP::Types::RtpCodecParameters> FillBuffer(
				  flatbuffers::FlatBufferBuilder& builder) const;

				/**
				 * Adds the codec stats object of this codec.
				 *
				 * @param timestamp - Time of the stats, in milliseconds since the Unix
				 *   epoch.
				 * @param transportStatsId - Id of the transport stats object of the
				 *   Transport the codec is used in.
				 * @param ownerId - Id of the Producer or Consumer that uses the codec.
				 *
				 * @returns The id of the codec stats object.
				 */
				std::string FillBufferStats(
				  flatbuffers::FlatBufferBuilder& builder,
				  RTC::StatsCollector& statsCollector,
				  int64_t timestamp,
				  const std::string& transportStatsId,
				  const std::string& ownerId) const;

				/**
				 * Whether this codec was negotiated with the given RTCP feedback type, such
				 * as 'transport-cc' or 'goog-remb'.
				 */
				bool HasRtcpFeedbackType(std::string_view type) const;

			private:
				void ValidateCodec() const;

			public:
				RtpCodecMimeType mimeType;
				uint8_t payloadType;
				uint32_t clockRate;
				uint8_t channels{ 1 };
				KeyValueParameters parameters;
				std::vector<RtcpFeedback> rtcpFeedback;
			};

			class RtpRtxParameters
			{
			public:
				explicit RtpRtxParameters(const FBS::RTC::RTP::Types::RtpRtxParameters* data);

				flatbuffers::Offset<FBS::RTC::RTP::Types::RtpRtxParameters> FillBuffer(
				  flatbuffers::FlatBufferBuilder& builder) const;

			public:
				uint32_t ssrc;
			};

			class RtpEncodingParameters
			{
			public:
				explicit RtpEncodingParameters(const FBS::RTC::RTP::Types::RtpEncodingParameters* data);

				flatbuffers::Offset<FBS::RTC::RTP::Types::RtpEncodingParameters> FillBuffer(
				  flatbuffers::FlatBufferBuilder& builder) const;

			public:
				std::optional<uint32_t> ssrc;
				std::string rid;
				std::optional<uint8_t> codecPayloadType;
				std::optional<RtpRtxParameters> rtx;
				std::optional<int64_t> maxBitrate;
				bool dtx;
				/**
				 * Scalability mode (e.g. 'L3T3_KEY').
				 *
				 * @see https://www.w3.org/TR/webrtc-svc/
				 */
				std::string scalabilityMode{ "S1T1" };
				/**
				 * Number of spatial layers given by `scalabilityMode`.
				 */
				uint8_t spatialLayers{ 1 };
				/**
				 * Number of temporal layers given by `scalabilityMode`.
				 */
				uint8_t temporalLayers{ 1 };
				/**
				 * Whether `scalabilityMode` is a K-SVC mode (it ends with '_KEY'), in
				 * which spatial layers only depend on each other on key frames.
				 */
				bool ksvc{ false };
			};

			class RtpHeaderExtensionParameters
			{
			public:
				explicit RtpHeaderExtensionParameters(
				  const FBS::RTC::RTP::Types::RtpHeaderExtensionParameters* data);

				flatbuffers::Offset<FBS::RTC::RTP::Types::RtpHeaderExtensionParameters> FillBuffer(
				  flatbuffers::FlatBufferBuilder& builder) const;

			public:
				RtpHeaderExtensionUriType type;
				uint8_t id;
				bool encrypt;
				KeyValueParameters parameters;
			};

			class RtcpParameters
			{
			public:
				explicit RtcpParameters(const FBS::RTC::RTP::Types::RtcpParameters* data);

				flatbuffers::Offset<FBS::RTC::RTP::Types::RtcpParameters> FillBuffer(
				  flatbuffers::FlatBufferBuilder& builder) const;

			public:
				std::string cname;
				bool reducedSize;
			};

			enum class RtpParametersType : uint8_t
			{
				SIMPLE,
				SIMULCAST,
				SVC,
				PIPE
			};

			constexpr std::string_view RtpParametersTypeToString(RtpParametersType type)
			{
				switch (type)
				{
					case RtpParametersType::SIMPLE:
					{
						return "simple";
					}

					case RtpParametersType::SIMULCAST:
					{
						return "simulcast";
					}

					case RtpParametersType::SVC:
					{
						return "svc";
					}

					case RtpParametersType::PIPE:
					{
						return "pipe";
					}

						NO_DEFAULT();
				}
			}

			class RtpParameters
			{
			public:
				explicit RtpParameters(const FBS::RTC::RTP::Types::RtpParameters* data);

				flatbuffers::Offset<FBS::RTC::RTP::Types::RtpParameters> FillBuffer(
				  flatbuffers::FlatBufferBuilder& builder) const;

				std::optional<RtpParametersType> GetType() const;

				const RtpCodecParameters& GetCodecForEncoding(const RtpEncodingParameters& encoding) const;

				const RtpCodecParameters* GetRtxCodecForEncoding(const RtpEncodingParameters& encoding) const;

			private:
				void ValidateCodecs();

				void ValidateEncodings();

			public:
				std::string mid;
				std::vector<RtpCodecParameters> codecs;
				std::vector<RtpEncodingParameters> encodings;
				std::vector<RtpHeaderExtensionParameters> headerExtensions;
				RtcpParameters rtcp;
				std::string msid;
			};

			/**
			 * Mapping of RTP extension types and their corresponding RTP extension
			 * ids. Some of these are shared by all Producers using the same Transport.
			 * Others are different for each Producer.
			 */
			struct ExtensionMapping
			{
				// 0 means no id.

				uint8_t mid{ 0 };
				uint8_t rid{ 0 };
				uint8_t rrid{ 0 };
				uint8_t absSendTime{ 0 };
				uint8_t transportWideCc01{ 0 };
				uint8_t ssrcAudioLevel{ 0 };
				uint8_t dependencyDescriptor{ 0 };
				uint8_t videoOrientation{ 0 };
				uint8_t absCaptureTime{ 0 };
				uint8_t playoutDelay{ 0 };
				uint8_t mediasoupPacketId{ 0 };
			};
		} // namespace Types
	} // namespace RTP
} // namespace RTC

#endif
