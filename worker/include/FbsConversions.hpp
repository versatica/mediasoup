#ifndef MS_FBS_CONVERSIONS_HPP
#define MS_FBS_CONVERSIONS_HPP

#include "common.hpp"
#include "RTC/ConsumerTypes.hpp"
#include "RTC/DTLS/DtlsTypes.hpp"
#include "RTC/DataConsumerTypes.hpp"
#include "RTC/DataProducerTypes.hpp"
#include "RTC/ICE/IceTypes.hpp"
#include "RTC/ProducerTypes.hpp"
#include "RTC/RTP/RtpTypes.hpp"
#include "RTC/SCTP/packet/parameters/ZeroChecksumAcceptableParameter.hpp"
#include "RTC/SCTP/public/SctpTypes.hpp"
#include "RTC/SRTP/SrtpTypes.hpp"
#include "RTC/TransportTypes.hpp"
#include <FBS/RTC/ConsumerTypes.h>
#include <FBS/RTC/DTLS/DtlsTypes.h>
#include <FBS/RTC/DataConsumerTypes.h>
#include <FBS/RTC/DataProducerTypes.h>
#include <FBS/RTC/ICE/IceTypes.h>
#include <FBS/RTC/ProducerTypes.h>
#include <FBS/RTC/RTP/RtpTypes.h>
#include <FBS/RTC/SCTP/SctpTypes.h>
#include <FBS/RTC/SRTP/SrtpTypes.h>
#include <FBS/RTC/TransportTypes.h>
#include <FBS/channel/ChannelNotification.h>
#include <FBS/channel/ChannelRequest.h>
#include <flatbuffers/vector.h>
#include <string_view>
#include <vector>

/**
 * Conversions between the types of FlatBuffers and the types of C++.
 */
class FbsConversions
{
public:
	// Channel.

	/**
	 * @returns The name of the method, or an empty string view if unknown.
	 */
	static std::string_view ChannelRequestBodyToString(FBS::Channel::ChannelRequestBody body);

	/**
	 * @returns The name of the event, or an empty string view if unknown.
	 */
	static std::string_view ChannelNotificationBodyToString(FBS::Channel::ChannelNotificationBody body);

public:
	// ICE.

	static FBS::RTC::ICE::Types::IceState IceStateToFbs(RTC::ICE::Types::IceState state);

	static FBS::RTC::ICE::Types::IceRole IceRoleToFbs(RTC::ICE::Types::IceRole role);

	static RTC::ICE::Types::IceCandidateType IceCandidateTypeFromFbs(
	  FBS::RTC::ICE::Types::IceCandidateType type);

	static FBS::RTC::ICE::Types::IceCandidateType IceCandidateTypeToFbs(
	  RTC::ICE::Types::IceCandidateType type);

	static RTC::ICE::Types::IceCandidateTcpType IceCandidateTcpTypeFromFbs(
	  FBS::RTC::ICE::Types::IceCandidateTcpType type);

	static FBS::RTC::ICE::Types::IceCandidateTcpType IceCandidateTcpTypeToFbs(
	  RTC::ICE::Types::IceCandidateTcpType type);

public:
	// DTLS.

	static FBS::RTC::DTLS::Types::DtlsState DtlsStateToFbs(RTC::DTLS::Types::DtlsState state);

	static RTC::DTLS::Types::DtlsRole DtlsRoleFromFbs(FBS::RTC::DTLS::Types::DtlsRole role);

	static FBS::RTC::DTLS::Types::DtlsRole DtlsRoleToFbs(RTC::DTLS::Types::DtlsRole role);

	static RTC::DTLS::Types::DtlsFingerprintAlgorithm DtlsFingerprintAlgorithmFromFbs(
	  FBS::RTC::DTLS::Types::DtlsFingerprintAlgorithm algorithm);

	static FBS::RTC::DTLS::Types::DtlsFingerprintAlgorithm DtlsFingerprintAlgorithmToFbs(
	  RTC::DTLS::Types::DtlsFingerprintAlgorithm algorithm);

public:
	// RTP.

	static RTC::RTP::Types::MediaKind MediaKindFromFbs(FBS::RTC::RTP::Types::MediaKind kind);

	static FBS::RTC::RTP::Types::MediaKind MediaKindToFbs(RTC::RTP::Types::MediaKind kind);

	static RTC::RTP::Types::RtpHeaderExtensionUriType RtpHeaderExtensionUriTypeFromFbs(
	  FBS::RTC::RTP::Types::RtpHeaderExtensionUriType type);

	static FBS::RTC::RTP::Types::RtpHeaderExtensionUriType RtpHeaderExtensionUriTypeToFbs(
	  RTC::RTP::Types::RtpHeaderExtensionUriType type);

	static RTC::RTP::Types::RtpParametersType RtpParametersTypeFromFbs(
	  FBS::RTC::RTP::Types::RtpParametersType type);

	static FBS::RTC::RTP::Types::RtpParametersType RtpParametersTypeToFbs(
	  RTC::RTP::Types::RtpParametersType type);

public:
	// SRTP.

	static RTC::SRTP::Types::SrtpCryptoSuite SrtpCryptoSuiteFromFbs(
	  FBS::RTC::SRTP::Types::SrtpCryptoSuite cryptoSuite);

	static FBS::RTC::SRTP::Types::SrtpCryptoSuite SrtpCryptoSuiteToFbs(
	  RTC::SRTP::Types::SrtpCryptoSuite cryptoSuite);

public:
	// SCTP.

	static FBS::RTC::SCTP::Types::SctpState SctpStateToFbs(RTC::SCTP::Types::AssociationState state);

	static RTC::SCTP::ZeroChecksumAcceptableParameter::AlternateErrorDetectionMethod SctpZeroChecksumFromFbs(
	  FBS::RTC::SCTP::Types::SctpZeroChecksum zeroChecksum);

public:
	// TransportTypes.

	static RTC::TransportTypes::Protocol TransportProtocolFromFbs(
	  FBS::RTC::TransportTypes::Protocol protocol);

	static FBS::RTC::TransportTypes::Protocol TransportProtocolToFbs(
	  RTC::TransportTypes::Protocol protocol);

	/**
	 * @remarks
	 * - The IP is normalized.
	 */
	static RTC::TransportTypes::ListenInfo TransportListenInfoFromFbs(
	  const FBS::RTC::TransportTypes::ListenInfo* listenInfo);

	static RTC::TransportTypes::TraceEventTypes TransportTraceEventTypesFromFbs(
	  const flatbuffers::Vector<FBS::RTC::TransportTypes::TraceEventType>* types);

	static std::vector<FBS::RTC::TransportTypes::TraceEventType> TransportTraceEventTypesToFbs(
	  const RTC::TransportTypes::TraceEventTypes& types);

public:
	// ProducerTypes.

	static RTC::ProducerTypes::TraceEventTypes ProducerTraceEventTypesFromFbs(
	  const flatbuffers::Vector<FBS::RTC::ProducerTypes::TraceEventType>* types);

	static std::vector<FBS::RTC::ProducerTypes::TraceEventType> ProducerTraceEventTypesToFbs(
	  const RTC::ProducerTypes::TraceEventTypes& types);

public:
	// ConsumerTypes.

	static RTC::ConsumerTypes::TraceEventTypes ConsumerTraceEventTypesFromFbs(
	  const flatbuffers::Vector<FBS::RTC::ConsumerTypes::TraceEventType>* types);

	static std::vector<FBS::RTC::ConsumerTypes::TraceEventType> ConsumerTraceEventTypesToFbs(
	  const RTC::ConsumerTypes::TraceEventTypes& types);

public:
	// DataProducerTypes.

	static RTC::DataProducerTypes::Type DataProducerTypeFromFbs(FBS::RTC::DataProducerTypes::Type type);

	static FBS::RTC::DataProducerTypes::Type DataProducerTypeToFbs(RTC::DataProducerTypes::Type type);

public:
	// DataConsumerTypes.

	static RTC::DataConsumerTypes::Type DataConsumerTypeFromFbs(FBS::RTC::DataConsumerTypes::Type type);

	static FBS::RTC::DataConsumerTypes::Type DataConsumerTypeToFbs(RTC::DataConsumerTypes::Type type);
};

#endif
