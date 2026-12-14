#ifndef MS_RTC_RTP_RTP_DICTIONARIES_HPP
#define MS_RTC_RTP_RTP_DICTIONARIES_HPP

#include "common.hpp"
#include "RTC/StatsCollector.hpp"
#include <FBS/rtpParameters.h>
#include <ankerl/unordered_dense.h>
#include <string>
#include <string_view>
#include <vector>

namespace RTC
{
	namespace RTP
	{
		class Parameters
		{
		public:
			class Value
			{
			public:
				enum class Type : uint8_t
				{
					INTEGER = 1,
					DOUBLE,
					STRING
				};

			public:
				explicit Value(int32_t integerValue) : type(Type::INTEGER), integerValue(integerValue)
				{
				}

				explicit Value(double doubleValue) : type(Type::DOUBLE), doubleValue(doubleValue)
				{
				}

				explicit Value(const std::string& stringValue)
				  : type(Type::STRING), stringValue(stringValue)
				{
				}

				explicit Value(std::string&& stringValue)
				  : type(Type::STRING), stringValue(std::move(stringValue))
				{
				}

			public:
				Type type;
				int32_t integerValue{ 0 };
				double doubleValue{ 0.0 };
				std::string stringValue;
			};

		public:
			std::vector<flatbuffers::Offset<FBS::RtpParameters::Parameter>> FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) const;

			void Set(const flatbuffers::Vector<flatbuffers::Offset<FBS::RtpParameters::Parameter>>* data);

			bool HasInteger(const std::string& key) const;

			bool HasZeroOrPositiveInteger(const std::string& key) const;

			bool HasDouble(const std::string& key) const;

			bool HasString(const std::string& key) const;

			int32_t GetInteger(const std::string& key) const;

			double GetDouble(const std::string& key) const;

			const std::string& GetString(const std::string& key) const;

			/**
			 * Serializes all the parameters as `key=value` items separated by `;`, in
			 * the order they were given.
			 *
			 * @returns An empty string if there are no parameters.
			 */
			std::string Stringify() const;

		private:
			ankerl::unordered_dense::map<std::string, Value> mapKeyValues;
		};

		class Media
		{
		public:
			enum class Kind : uint8_t
			{
				AUDIO,
				VIDEO
			};
		};

		// NOLINTNEXTLINE(cppcoreguidelines-pro-type-member-init)
		class RtpCodecMimeType
		{
		public:
			enum class Type : uint8_t
			{
				AUDIO,
				VIDEO
			};

		public:
			// NOTE: Each group of codecs starts at its own hundred on purpose.
			// NOLINTNEXTLINE(readability-enum-initial-value)
			enum class Subtype : uint16_t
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

		public:
			static const ankerl::unordered_dense::map<std::string, Type> String2Type;
			static const ankerl::unordered_dense::map<Type, std::string> Type2String;
			static const ankerl::unordered_dense::map<std::string, Subtype> String2Subtype;
			static const ankerl::unordered_dense::map<Subtype, std::string> Subtype2String;

		public:
			// NOLINTNEXTLINE(cppcoreguidelines-pro-type-member-init)
			RtpCodecMimeType() = default;

			bool operator==(const RtpCodecMimeType& other) const
			{
				return this->type == other.type && this->subtype == other.subtype;
			}

			bool operator!=(const RtpCodecMimeType& other) const
			{
				return !(*this == other);
			}

			void SetMimeType(const std::string& mimeType);

			void UpdateMimeType();

			const std::string& ToString() const
			{
				return this->mimeType;
			}

			bool IsMediaCodec() const
			{
				return this->subtype >= static_cast<Subtype>(100) &&
				       this->subtype < static_cast<Subtype>(300);
			}

			bool IsComplementaryCodec() const
			{
				return this->subtype >= static_cast<Subtype>(300) &&
				       this->subtype < static_cast<Subtype>(400);
			}

			bool IsFeatureCodec() const
			{
				return this->subtype >= static_cast<Subtype>(400);
			}

		public:
			Type type;
			Subtype subtype;

		private:
			std::string mimeType;
		};

		class RtpHeaderExtensionUri
		{
		public:
			enum class Type : uint8_t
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

		public:
			static RtpHeaderExtensionUri::Type TypeFromFbs(FBS::RtpParameters::RtpHeaderExtensionUri uri);

			static FBS::RtpParameters::RtpHeaderExtensionUri TypeToFbs(RtpHeaderExtensionUri::Type uri);
		};

		class RtcpFeedback
		{
		public:
			RtcpFeedback() = default;

			explicit RtcpFeedback(const FBS::RtpParameters::RtcpFeedback* data);

			flatbuffers::Offset<FBS::RtpParameters::RtcpFeedback> FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) const;

		public:
			std::string type;
			std::string parameter;
		};

		class RtpCodecParameters
		{
		public:
			RtpCodecParameters() = default;

			explicit RtpCodecParameters(const FBS::RtpParameters::RtpCodecParameters* data);

			flatbuffers::Offset<FBS::RtpParameters::RtpCodecParameters> FillBuffer(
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
			void CheckCodec() const;

		public:
			RtpCodecMimeType mimeType;
			uint8_t payloadType{ 0 };
			uint32_t clockRate{ 0 };
			uint8_t channels{ 1 };
			RTC::RTP::Parameters parameters;
			std::vector<RtcpFeedback> rtcpFeedback;
		};

		class RtpRtxParameters
		{
		public:
			RtpRtxParameters() = default;

			explicit RtpRtxParameters(const FBS::RtpParameters::Rtx* data);

			flatbuffers::Offset<FBS::RtpParameters::Rtx> FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) const;

		public:
			uint32_t ssrc{ 0 };
		};

		class RtpEncodingParameters
		{
		public:
			RtpEncodingParameters() = default;

			explicit RtpEncodingParameters(const FBS::RtpParameters::RtpEncodingParameters* data);

			flatbuffers::Offset<FBS::RtpParameters::RtpEncodingParameters> FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) const;

		public:
			uint32_t ssrc{ 0 };
			std::string rid;
			std::optional<uint8_t> codecPayloadType;
			RtpRtxParameters rtx;
			bool hasRtx{ false };
			int64_t maxBitrate{ 0 };
			bool dtx{ false };
			std::string scalabilityMode{ "S1T1" };
			uint8_t spatialLayers{ 1 };
			uint8_t temporalLayers{ 1 };
			bool ksvc{ false };
		};

		class RtpHeaderExtensionParameters
		{
		public:
			explicit RtpHeaderExtensionParameters(const FBS::RtpParameters::RtpHeaderExtensionParameters* data);

			flatbuffers::Offset<FBS::RtpParameters::RtpHeaderExtensionParameters> FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) const;

		public:
			RtpHeaderExtensionUri::Type type;
			uint8_t id;
			bool encrypt;
			RTC::RTP::Parameters parameters;
		};

		class RtcpParameters
		{
		public:
			RtcpParameters() = default;

			explicit RtcpParameters(const FBS::RtpParameters::RtcpParameters* data);

			flatbuffers::Offset<FBS::RtpParameters::RtcpParameters> FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) const;

		public:
			std::string cname;
			bool reducedSize{ true };
		};

		class RtpParameters
		{
		public:
			enum class Type : uint8_t
			{
				SIMPLE,
				SIMULCAST,
				SVC,
				PIPE
			};

		public:
			static std::optional<Type> GetType(const RtpParameters& rtpParameters);

			static const std::string& GetTypeString(Type type);

			static FBS::RtpParameters::Type TypeToFbs(Type type);

		private:
			static const ankerl::unordered_dense::map<Type, std::string> Type2String;

		public:
			RtpParameters() = default;

			explicit RtpParameters(const FBS::RtpParameters::RtpParameters* data);

			flatbuffers::Offset<FBS::RtpParameters::RtpParameters> FillBuffer(
			  flatbuffers::FlatBufferBuilder& builder) const;

			const RTC::RTP::RtpCodecParameters* GetCodecForEncoding(const RtpEncodingParameters& encoding) const;

			const RTC::RTP::RtpCodecParameters* GetRtxCodecForEncoding(
			  const RtpEncodingParameters& encoding) const;

		private:
			void ValidateCodecs();

			void ValidateEncodings();

			void SetType();

		public:
			std::string mid;
			std::vector<RtpCodecParameters> codecs;
			std::vector<RtpEncodingParameters> encodings;
			std::vector<RtpHeaderExtensionParameters> headerExtensions;
			RtcpParameters rtcp;
			std::string msid;
		};
	} // namespace RTP
} // namespace RTC

#endif
