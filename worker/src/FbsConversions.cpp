#define MS_CLASS "FbsConversions"
// #define MS_LOG_DEV_LEVEL 3

#include "FbsConversions.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "Utils.hpp"
#include <flatbuffers/string.h>
#include <string>

/* Class methods. */

std::string_view FbsConversions::ChannelRequestBodyToString(FBS::Channel::ChannelRequestBody body)
{
	MS_TRACE();

	switch (body)
	{
		case FBS::Channel::ChannelRequestBody::WorkerDump:
		{
			return "worker.dump";
		}

		case FBS::Channel::ChannelRequestBody::WorkerGetResourceUsage:
		{
			return "worker.getResourceUsage";
		}

		case FBS::Channel::ChannelRequestBody::WorkerUpdateSettings:
		{
			return "worker.updateSettings";
		}

		case FBS::Channel::ChannelRequestBody::WorkerCreateRouter:
		{
			return "worker.createRouter";
		}

		case FBS::Channel::ChannelRequestBody::WorkerCloseRouter:
		{
			return "worker.closeRouter";
		}

		case FBS::Channel::ChannelRequestBody::WorkerCreateWebRtcServer:
		{
			return "worker.createWebRtcServer";
		}

		case FBS::Channel::ChannelRequestBody::WorkerCloseWebRtcServer:
		{
			return "worker.closeWebRtcServer";
		}

		case FBS::Channel::ChannelRequestBody::RouterDump:
		{
			return "router.dump";
		}

		case FBS::Channel::ChannelRequestBody::RouterCreateWebRtcTransport:
		{
			return "router.createWebRtcTransport";
		}

		case FBS::Channel::ChannelRequestBody::RouterCreatePlainTransport:
		{
			return "router.createPlainTransport";
		}

		case FBS::Channel::ChannelRequestBody::RouterCreatePipeTransport:
		{
			return "router.createPipeTransport";
		}

		case FBS::Channel::ChannelRequestBody::RouterCreateDirectTransport:
		{
			return "router.createDirectTransport";
		}

		case FBS::Channel::ChannelRequestBody::RouterCloseTransport:
		{
			return "router.closeTransport";
		}

		case FBS::Channel::ChannelRequestBody::RouterCreateActiveSpeakerObserver:
		{
			return "router.createActiveSpeakerObserver";
		}

		case FBS::Channel::ChannelRequestBody::RouterCreateAudioLevelObserver:
		{
			return "router.createAudioLevelObserver";
		}

		case FBS::Channel::ChannelRequestBody::RouterCloseRtpObserver:
		{
			return "router.closeRtpObserver";
		}

		case FBS::Channel::ChannelRequestBody::WebRtcServerDump:
		{
			return "webRtcServer.dump";
		}

		case FBS::Channel::ChannelRequestBody::TransportDump:
		{
			return "transport.dump";
		}

		case FBS::Channel::ChannelRequestBody::TransportGetStats:
		{
			return "transport.getStats";
		}

		case FBS::Channel::ChannelRequestBody::TransportSetMaxIncomingBitrate:
		{
			return "transport.setMaxIncomingBitrate";
		}

		case FBS::Channel::ChannelRequestBody::TransportSetMaxOutgoingBitrate:
		{
			return "transport.setMaxOutgoingBitrate";
		}

		case FBS::Channel::ChannelRequestBody::TransportSetMinOutgoingBitrate:
		{
			return "transport.setMinOutgoingBitrate";
		}

		case FBS::Channel::ChannelRequestBody::TransportProduce:
		{
			return "transport.produce";
		}

		case FBS::Channel::ChannelRequestBody::TransportProduceData:
		{
			return "transport.produceData";
		}

		case FBS::Channel::ChannelRequestBody::TransportConsume:
		{
			return "transport.consume";
		}

		case FBS::Channel::ChannelRequestBody::TransportConsumeData:
		{
			return "transport.consumeData";
		}

		case FBS::Channel::ChannelRequestBody::TransportEnableTraceEvent:
		{
			return "transport.enableTraceEvent";
		}

		case FBS::Channel::ChannelRequestBody::TransportCloseProducer:
		{
			return "transport.closeProducer";
		}

		case FBS::Channel::ChannelRequestBody::TransportCloseConsumer:
		{
			return "transport.closeConsumer";
		}

		case FBS::Channel::ChannelRequestBody::TransportCloseDataProducer:
		{
			return "transport.closeDataProducer";
		}

		case FBS::Channel::ChannelRequestBody::TransportCloseDataConsumer:
		{
			return "transport.closeDataConsumer";
		}

		case FBS::Channel::ChannelRequestBody::PlainTransportConnect:
		{
			return "plainTransport.connect";
		}

		case FBS::Channel::ChannelRequestBody::PipeTransportConnect:
		{
			return "pipeTransport.connect";
		}

		case FBS::Channel::ChannelRequestBody::WebRtcTransportConnect:
		{
			return "webRtcTransport.connect";
		}

		case FBS::Channel::ChannelRequestBody::WebRtcTransportRestartIce:
		{
			return "webRtcTransport.restartIce";
		}

		case FBS::Channel::ChannelRequestBody::ProducerDump:
		{
			return "producer.dump";
		}

		case FBS::Channel::ChannelRequestBody::ProducerGetStats:
		{
			return "producer.getStats";
		}

		case FBS::Channel::ChannelRequestBody::ProducerPause:
		{
			return "producer.pause";
		}

		case FBS::Channel::ChannelRequestBody::ProducerResume:
		{
			return "producer.resume";
		}

		case FBS::Channel::ChannelRequestBody::ProducerEnableTraceEvent:
		{
			return "producer.enableTraceEvent";
		}

		case FBS::Channel::ChannelRequestBody::ConsumerDump:
		{
			return "consumer.dump";
		}

		case FBS::Channel::ChannelRequestBody::ConsumerGetStats:
		{
			return "consumer.getStats";
		}

		case FBS::Channel::ChannelRequestBody::ConsumerPause:
		{
			return "consumer.pause";
		}

		case FBS::Channel::ChannelRequestBody::ConsumerResume:
		{
			return "consumer.resume";
		}

		case FBS::Channel::ChannelRequestBody::ConsumerSetPreferredLayers:
		{
			return "consumer.setPreferredLayers";
		}

		case FBS::Channel::ChannelRequestBody::ConsumerSetPriority:
		{
			return "consumer.setPriority";
		}

		case FBS::Channel::ChannelRequestBody::ConsumerRequestKeyFrame:
		{
			return "consumer.requestKeyFrame";
		}

		case FBS::Channel::ChannelRequestBody::ConsumerEnableTraceEvent:
		{
			return "consumer.enableTraceEvent";
		}

		case FBS::Channel::ChannelRequestBody::DataProducerDump:
		{
			return "dataProducer.dump";
		}

		case FBS::Channel::ChannelRequestBody::DataProducerGetStats:
		{
			return "dataProducer.getStats";
		}

		case FBS::Channel::ChannelRequestBody::DataProducerPause:
		{
			return "dataProducer.pause";
		}

		case FBS::Channel::ChannelRequestBody::DataProducerResume:
		{
			return "dataProducer.resume";
		}

		case FBS::Channel::ChannelRequestBody::DataConsumerDump:
		{
			return "dataConsumer.dump";
		}

		case FBS::Channel::ChannelRequestBody::DataConsumerGetStats:
		{
			return "dataConsumer.getStats";
		}

		case FBS::Channel::ChannelRequestBody::DataConsumerPause:
		{
			return "dataConsumer.pause";
		}

		case FBS::Channel::ChannelRequestBody::DataConsumerResume:
		{
			return "dataConsumer.resume";
		}

		case FBS::Channel::ChannelRequestBody::DataConsumerGetBufferedAmount:
		{
			return "dataConsumer.getBufferedAmount";
		}

		case FBS::Channel::ChannelRequestBody::DataConsumerSetBufferedAmountLowThreshold:
		{
			return "dataConsumer.setBufferedAmountLowThreshold";
		}

		case FBS::Channel::ChannelRequestBody::DataConsumerSend:
		{
			return "dataConsumer.send";
		}

		case FBS::Channel::ChannelRequestBody::DataConsumerSetSubchannels:
		{
			return "dataConsumer.setSubchannels";
		}

		case FBS::Channel::ChannelRequestBody::DataConsumerAddSubchannel:
		{
			return "dataConsumer.addSubchannel";
		}

		case FBS::Channel::ChannelRequestBody::DataConsumerRemoveSubchannel:
		{
			return "dataConsumer.removeSubchannel";
		}

		case FBS::Channel::ChannelRequestBody::RtpObserverPause:
		{
			return "rtpObserver.pause";
		}

		case FBS::Channel::ChannelRequestBody::RtpObserverResume:
		{
			return "rtpObserver.resume";
		}

		case FBS::Channel::ChannelRequestBody::RtpObserverAddProducer:
		{
			return "rtpObserver.addProducer";
		}

		case FBS::Channel::ChannelRequestBody::RtpObserverRemoveProducer:
		{
			return "rtpObserver.removeProducer";
		}

		default:
		{
			return {};
		}
	}
}

std::string_view FbsConversions::ChannelNotificationBodyToString(
  FBS::Channel::ChannelNotificationBody body)
{
	MS_TRACE();

	switch (body)
	{
		case FBS::Channel::ChannelNotificationBody::WorkerClose:
		{
			return "worker.close";
		}

		case FBS::Channel::ChannelNotificationBody::TransportSendRtcp:
		{
			return "transport.sendRtcp";
		}

		case FBS::Channel::ChannelNotificationBody::ProducerSend:
		{
			return "producer.send";
		}

		case FBS::Channel::ChannelNotificationBody::DataProducerSend:
		{
			return "dataProducer.send";
		}

		default:
		{
			return {};
		}
	}
}

FBS::RTC::ICE::Types::IceState FbsConversions::IceStateToFbs(RTC::ICE::Types::IceState state)
{
	MS_TRACE();

	switch (state)
	{
		case RTC::ICE::Types::IceState::NEW:
		{
			return FBS::RTC::ICE::Types::IceState::NEW;
		}

		case RTC::ICE::Types::IceState::CONNECTED:
		{
			return FBS::RTC::ICE::Types::IceState::CONNECTED;
		}

		case RTC::ICE::Types::IceState::COMPLETED:
		{
			return FBS::RTC::ICE::Types::IceState::COMPLETED;
		}

		case RTC::ICE::Types::IceState::DISCONNECTED:
		{
			return FBS::RTC::ICE::Types::IceState::DISCONNECTED;
		}

			NO_DEFAULT();
	}
}

FBS::RTC::ICE::Types::IceRole FbsConversions::IceRoleToFbs(RTC::ICE::Types::IceRole role)
{
	MS_TRACE();

	switch (role)
	{
		case RTC::ICE::Types::IceRole::CONTROLLED:
		{
			return FBS::RTC::ICE::Types::IceRole::CONTROLLED;
		}

		case RTC::ICE::Types::IceRole::CONTROLLING:
		{
			return FBS::RTC::ICE::Types::IceRole::CONTROLLING;
		}

			NO_DEFAULT();
	}
}

RTC::ICE::Types::IceCandidateType FbsConversions::IceCandidateTypeFromFbs(
  FBS::RTC::ICE::Types::IceCandidateType type)
{
	MS_TRACE();

	// NOTE: We want a switch here, as in every other enum conversion.
	// NOLINTNEXTLINE(readability-trivial-switch)
	switch (type)
	{
		case FBS::RTC::ICE::Types::IceCandidateType::HOST:
		{
			return RTC::ICE::Types::IceCandidateType::HOST;
		}

		default:
		{
			MS_THROW_TYPE_ERROR("invalid ICE candidate type [value:%" PRIu8 "]", static_cast<uint8_t>(type));
		}
	}
}

FBS::RTC::ICE::Types::IceCandidateType FbsConversions::IceCandidateTypeToFbs(
  RTC::ICE::Types::IceCandidateType type)
{
	MS_TRACE();

	// NOTE: We want a switch here, as in every other enum conversion.
	// NOLINTNEXTLINE(readability-trivial-switch)
	switch (type)
	{
		case RTC::ICE::Types::IceCandidateType::HOST:
		{
			return FBS::RTC::ICE::Types::IceCandidateType::HOST;
		}

			NO_DEFAULT();
	}
}

RTC::ICE::Types::IceCandidateTcpType FbsConversions::IceCandidateTcpTypeFromFbs(
  FBS::RTC::ICE::Types::IceCandidateTcpType type)
{
	MS_TRACE();

	// NOTE: We want a switch here, as in every other enum conversion.
	// NOLINTNEXTLINE(readability-trivial-switch)
	switch (type)
	{
		case FBS::RTC::ICE::Types::IceCandidateTcpType::PASSIVE:
		{
			return RTC::ICE::Types::IceCandidateTcpType::PASSIVE;
		}

		default:
		{
			MS_THROW_TYPE_ERROR(
			  "invalid ICE candidate TCP type [value:%" PRIu8 "]", static_cast<uint8_t>(type));
		}
	}
}

FBS::RTC::ICE::Types::IceCandidateTcpType FbsConversions::IceCandidateTcpTypeToFbs(
  RTC::ICE::Types::IceCandidateTcpType type)
{
	MS_TRACE();

	// NOTE: We want a switch here, as in every other enum conversion.
	// NOLINTNEXTLINE(readability-trivial-switch)
	switch (type)
	{
		case RTC::ICE::Types::IceCandidateTcpType::PASSIVE:
		{
			return FBS::RTC::ICE::Types::IceCandidateTcpType::PASSIVE;
		}

			NO_DEFAULT();
	}
}

FBS::RTC::DTLS::Types::DtlsState FbsConversions::DtlsStateToFbs(RTC::DTLS::Types::DtlsState state)
{
	MS_TRACE();

	switch (state)
	{
		case RTC::DTLS::Types::DtlsState::NEW:
		{
			return FBS::RTC::DTLS::Types::DtlsState::NEW;
		}

		case RTC::DTLS::Types::DtlsState::CONNECTING:
		{
			return FBS::RTC::DTLS::Types::DtlsState::CONNECTING;
		}

		case RTC::DTLS::Types::DtlsState::CONNECTED:
		{
			return FBS::RTC::DTLS::Types::DtlsState::CONNECTED;
		}

		case RTC::DTLS::Types::DtlsState::FAILED:
		{
			return FBS::RTC::DTLS::Types::DtlsState::FAILED;
		}

		case RTC::DTLS::Types::DtlsState::CLOSED:
		{
			return FBS::RTC::DTLS::Types::DtlsState::CLOSED;
		}

			NO_DEFAULT();
	}
}

RTC::DTLS::Types::DtlsRole FbsConversions::DtlsRoleFromFbs(FBS::RTC::DTLS::Types::DtlsRole role)
{
	MS_TRACE();

	switch (role)
	{
		case FBS::RTC::DTLS::Types::DtlsRole::AUTO:
		{
			return RTC::DTLS::Types::DtlsRole::AUTO;
		}

		case FBS::RTC::DTLS::Types::DtlsRole::CLIENT:
		{
			return RTC::DTLS::Types::DtlsRole::CLIENT;
		}

		case FBS::RTC::DTLS::Types::DtlsRole::SERVER:
		{
			return RTC::DTLS::Types::DtlsRole::SERVER;
		}

		default:
		{
			MS_THROW_TYPE_ERROR("invalid DTLS role [value:%" PRIu8 "]", static_cast<uint8_t>(role));
		}
	}
}

FBS::RTC::DTLS::Types::DtlsRole FbsConversions::DtlsRoleToFbs(RTC::DTLS::Types::DtlsRole role)
{
	MS_TRACE();

	switch (role)
	{
		case RTC::DTLS::Types::DtlsRole::AUTO:
		{
			return FBS::RTC::DTLS::Types::DtlsRole::AUTO;
		}

		case RTC::DTLS::Types::DtlsRole::CLIENT:
		{
			return FBS::RTC::DTLS::Types::DtlsRole::CLIENT;
		}

		case RTC::DTLS::Types::DtlsRole::SERVER:
		{
			return FBS::RTC::DTLS::Types::DtlsRole::SERVER;
		}

			NO_DEFAULT();
	}
}

RTC::DTLS::Types::DtlsFingerprintAlgorithm FbsConversions::DtlsFingerprintAlgorithmFromFbs(
  FBS::RTC::DTLS::Types::DtlsFingerprintAlgorithm algorithm)
{
	MS_TRACE();

	switch (algorithm)
	{
		case FBS::RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA1:
		{
			return RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA1;
		}

		case FBS::RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA224:
		{
			return RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA224;
		}

		case FBS::RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA256:
		{
			return RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA256;
		}

		case FBS::RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA384:
		{
			return RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA384;
		}

		case FBS::RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA512:
		{
			return RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA512;
		}

		default:
		{
			MS_THROW_TYPE_ERROR(
			  "invalid fingerprint algorithm [value:%" PRIu8 "]", static_cast<uint8_t>(algorithm));
		}
	}
}

FBS::RTC::DTLS::Types::DtlsFingerprintAlgorithm FbsConversions::DtlsFingerprintAlgorithmToFbs(
  RTC::DTLS::Types::DtlsFingerprintAlgorithm algorithm)
{
	MS_TRACE();

	switch (algorithm)
	{
		case RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA1:
		{
			return FBS::RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA1;
		}

		case RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA224:
		{
			return FBS::RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA224;
		}

		case RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA256:
		{
			return FBS::RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA256;
		}

		case RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA384:
		{
			return FBS::RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA384;
		}

		case RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA512:
		{
			return FBS::RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA512;
		}

			NO_DEFAULT();
	}
}

RTC::RTP::Types::MediaKind FbsConversions::MediaKindFromFbs(FBS::RTC::RTP::Types::MediaKind kind)
{
	MS_TRACE();

	switch (kind)
	{
		case FBS::RTC::RTP::Types::MediaKind::AUDIO:
		{
			return RTC::RTP::Types::MediaKind::AUDIO;
		}

		case FBS::RTC::RTP::Types::MediaKind::VIDEO:
		{
			return RTC::RTP::Types::MediaKind::VIDEO;
		}

		default:
		{
			MS_THROW_TYPE_ERROR("invalid media kind [value:%" PRIu8 "]", static_cast<uint8_t>(kind));
		}
	}
}

FBS::RTC::RTP::Types::MediaKind FbsConversions::MediaKindToFbs(RTC::RTP::Types::MediaKind kind)
{
	MS_TRACE();

	switch (kind)
	{
		case RTC::RTP::Types::MediaKind::AUDIO:
		{
			return FBS::RTC::RTP::Types::MediaKind::AUDIO;
		}

		case RTC::RTP::Types::MediaKind::VIDEO:
		{
			return FBS::RTC::RTP::Types::MediaKind::VIDEO;
		}

			NO_DEFAULT();
	}
}

RTC::RTP::Types::RtpHeaderExtensionUriType FbsConversions::RtpHeaderExtensionUriTypeFromFbs(
  FBS::RTC::RTP::Types::RtpHeaderExtensionUriType type)
{
	MS_TRACE();

	switch (type)
	{
		case FBS::RTC::RTP::Types::RtpHeaderExtensionUriType::MID:
		{
			return RTC::RTP::Types::RtpHeaderExtensionUriType::MID;
		}

		case FBS::RTC::RTP::Types::RtpHeaderExtensionUriType::RTP_STREAM_ID:
		{
			return RTC::RTP::Types::RtpHeaderExtensionUriType::RTP_STREAM_ID;
		}

		case FBS::RTC::RTP::Types::RtpHeaderExtensionUriType::REPAIRED_RTP_STREAM_ID:
		{
			return RTC::RTP::Types::RtpHeaderExtensionUriType::REPAIRED_RTP_STREAM_ID;
		}

		case FBS::RTC::RTP::Types::RtpHeaderExtensionUriType::ABS_SEND_TIME:
		{
			return RTC::RTP::Types::RtpHeaderExtensionUriType::ABS_SEND_TIME;
		}

		case FBS::RTC::RTP::Types::RtpHeaderExtensionUriType::TRANSPORT_WIDE_CC_01:
		{
			return RTC::RTP::Types::RtpHeaderExtensionUriType::TRANSPORT_WIDE_CC_01;
		}

		case FBS::RTC::RTP::Types::RtpHeaderExtensionUriType::SSRC_AUDIO_LEVEL:
		{
			return RTC::RTP::Types::RtpHeaderExtensionUriType::SSRC_AUDIO_LEVEL;
		}

		case FBS::RTC::RTP::Types::RtpHeaderExtensionUriType::VIDEO_ORIENTATION:
		{
			return RTC::RTP::Types::RtpHeaderExtensionUriType::VIDEO_ORIENTATION;
		}

		case FBS::RTC::RTP::Types::RtpHeaderExtensionUriType::PLAYOUT_DELAY:
		{
			return RTC::RTP::Types::RtpHeaderExtensionUriType::PLAYOUT_DELAY;
		}

		case FBS::RTC::RTP::Types::RtpHeaderExtensionUriType::ABS_CAPTURE_TIME:
		{
			return RTC::RTP::Types::RtpHeaderExtensionUriType::ABS_CAPTURE_TIME;
		}

		case FBS::RTC::RTP::Types::RtpHeaderExtensionUriType::DEPENDENCY_DESCRIPTOR:
		{
			return RTC::RTP::Types::RtpHeaderExtensionUriType::DEPENDENCY_DESCRIPTOR;
		}

		case FBS::RTC::RTP::Types::RtpHeaderExtensionUriType::MEDIASOUP_PACKET_ID:
		{
			return RTC::RTP::Types::RtpHeaderExtensionUriType::MEDIASOUP_PACKET_ID;
		}

		default:
		{
			MS_THROW_TYPE_ERROR(
			  "invalid RTP header extension URI [value:%" PRIu8 "]", static_cast<uint8_t>(type));
		}
	}
}

FBS::RTC::RTP::Types::RtpHeaderExtensionUriType FbsConversions::RtpHeaderExtensionUriTypeToFbs(
  RTC::RTP::Types::RtpHeaderExtensionUriType type)
{
	MS_TRACE();

	switch (type)
	{
		case RTC::RTP::Types::RtpHeaderExtensionUriType::MID:
		{
			return FBS::RTC::RTP::Types::RtpHeaderExtensionUriType::MID;
		}

		case RTC::RTP::Types::RtpHeaderExtensionUriType::RTP_STREAM_ID:
		{
			return FBS::RTC::RTP::Types::RtpHeaderExtensionUriType::RTP_STREAM_ID;
		}

		case RTC::RTP::Types::RtpHeaderExtensionUriType::REPAIRED_RTP_STREAM_ID:
		{
			return FBS::RTC::RTP::Types::RtpHeaderExtensionUriType::REPAIRED_RTP_STREAM_ID;
		}

		case RTC::RTP::Types::RtpHeaderExtensionUriType::ABS_SEND_TIME:
		{
			return FBS::RTC::RTP::Types::RtpHeaderExtensionUriType::ABS_SEND_TIME;
		}

		case RTC::RTP::Types::RtpHeaderExtensionUriType::TRANSPORT_WIDE_CC_01:
		{
			return FBS::RTC::RTP::Types::RtpHeaderExtensionUriType::TRANSPORT_WIDE_CC_01;
		}

		case RTC::RTP::Types::RtpHeaderExtensionUriType::SSRC_AUDIO_LEVEL:
		{
			return FBS::RTC::RTP::Types::RtpHeaderExtensionUriType::SSRC_AUDIO_LEVEL;
		}

		case RTC::RTP::Types::RtpHeaderExtensionUriType::DEPENDENCY_DESCRIPTOR:
		{
			return FBS::RTC::RTP::Types::RtpHeaderExtensionUriType::DEPENDENCY_DESCRIPTOR;
		}

		case RTC::RTP::Types::RtpHeaderExtensionUriType::VIDEO_ORIENTATION:
		{
			return FBS::RTC::RTP::Types::RtpHeaderExtensionUriType::VIDEO_ORIENTATION;
		}

		case RTC::RTP::Types::RtpHeaderExtensionUriType::ABS_CAPTURE_TIME:
		{
			return FBS::RTC::RTP::Types::RtpHeaderExtensionUriType::ABS_CAPTURE_TIME;
		}

		case RTC::RTP::Types::RtpHeaderExtensionUriType::PLAYOUT_DELAY:
		{
			return FBS::RTC::RTP::Types::RtpHeaderExtensionUriType::PLAYOUT_DELAY;
		}

		case RTC::RTP::Types::RtpHeaderExtensionUriType::MEDIASOUP_PACKET_ID:
		{
			return FBS::RTC::RTP::Types::RtpHeaderExtensionUriType::MEDIASOUP_PACKET_ID;
		}

			NO_DEFAULT();
	}
}

RTC::RTP::Types::RtpParametersType FbsConversions::RtpParametersTypeFromFbs(
  FBS::RTC::RTP::Types::RtpParametersType type)
{
	MS_TRACE();

	switch (type)
	{
		case FBS::RTC::RTP::Types::RtpParametersType::SIMPLE:
		{
			return RTC::RTP::Types::RtpParametersType::SIMPLE;
		}

		case FBS::RTC::RTP::Types::RtpParametersType::SIMULCAST:
		{
			return RTC::RTP::Types::RtpParametersType::SIMULCAST;
		}

		case FBS::RTC::RTP::Types::RtpParametersType::SVC:
		{
			return RTC::RTP::Types::RtpParametersType::SVC;
		}

		case FBS::RTC::RTP::Types::RtpParametersType::PIPE:
		{
			return RTC::RTP::Types::RtpParametersType::PIPE;
		}

		default:
		{
			MS_THROW_TYPE_ERROR(
			  "invalid RTP parameters type [value:%" PRIu8 "]", static_cast<uint8_t>(type));
		}
	}
}

FBS::RTC::RTP::Types::RtpParametersType FbsConversions::RtpParametersTypeToFbs(
  RTC::RTP::Types::RtpParametersType type)
{
	MS_TRACE();

	switch (type)
	{
		case RTC::RTP::Types::RtpParametersType::SIMPLE:
		{
			return FBS::RTC::RTP::Types::RtpParametersType::SIMPLE;
		}

		case RTC::RTP::Types::RtpParametersType::SIMULCAST:
		{
			return FBS::RTC::RTP::Types::RtpParametersType::SIMULCAST;
		}

		case RTC::RTP::Types::RtpParametersType::SVC:
		{
			return FBS::RTC::RTP::Types::RtpParametersType::SVC;
		}

		case RTC::RTP::Types::RtpParametersType::PIPE:
		{
			return FBS::RTC::RTP::Types::RtpParametersType::PIPE;
		}

			NO_DEFAULT();
	}
}

RTC::SRTP::Types::SrtpCryptoSuite FbsConversions::SrtpCryptoSuiteFromFbs(
  FBS::RTC::SRTP::Types::SrtpCryptoSuite cryptoSuite)
{
	MS_TRACE();

	switch (cryptoSuite)
	{
		case FBS::RTC::SRTP::Types::SrtpCryptoSuite::AEAD_AES_256_GCM:
		{
			return RTC::SRTP::Types::SrtpCryptoSuite::AEAD_AES_256_GCM;
		}

		case FBS::RTC::SRTP::Types::SrtpCryptoSuite::AEAD_AES_128_GCM:
		{
			return RTC::SRTP::Types::SrtpCryptoSuite::AEAD_AES_128_GCM;
		}

		case FBS::RTC::SRTP::Types::SrtpCryptoSuite::AES_CM_128_HMAC_SHA1_80:
		{
			return RTC::SRTP::Types::SrtpCryptoSuite::AES_CM_128_HMAC_SHA1_80;
		}

		case FBS::RTC::SRTP::Types::SrtpCryptoSuite::AES_CM_128_HMAC_SHA1_32:
		{
			return RTC::SRTP::Types::SrtpCryptoSuite::AES_CM_128_HMAC_SHA1_32;
		}

		default:
		{
			MS_THROW_TYPE_ERROR(
			  "invalid SRTP crypto suite [value:%" PRIu8 "]", static_cast<uint8_t>(cryptoSuite));
		}
	}
}

FBS::RTC::SRTP::Types::SrtpCryptoSuite FbsConversions::SrtpCryptoSuiteToFbs(
  RTC::SRTP::Types::SrtpCryptoSuite cryptoSuite)
{
	MS_TRACE();

	switch (cryptoSuite)
	{
		case RTC::SRTP::Types::SrtpCryptoSuite::AEAD_AES_256_GCM:
		{
			return FBS::RTC::SRTP::Types::SrtpCryptoSuite::AEAD_AES_256_GCM;
		}

		case RTC::SRTP::Types::SrtpCryptoSuite::AEAD_AES_128_GCM:
		{
			return FBS::RTC::SRTP::Types::SrtpCryptoSuite::AEAD_AES_128_GCM;
		}

		case RTC::SRTP::Types::SrtpCryptoSuite::AES_CM_128_HMAC_SHA1_80:
		{
			return FBS::RTC::SRTP::Types::SrtpCryptoSuite::AES_CM_128_HMAC_SHA1_80;
		}

		case RTC::SRTP::Types::SrtpCryptoSuite::AES_CM_128_HMAC_SHA1_32:
		{
			return FBS::RTC::SRTP::Types::SrtpCryptoSuite::AES_CM_128_HMAC_SHA1_32;
		}

			NO_DEFAULT();
	}
}

FBS::RTC::SCTP::Types::SctpState FbsConversions::SctpStateToFbs(RTC::SCTP::Types::AssociationState state)
{
	MS_TRACE();

	// NOTE: There is never permanent FAILED state.
	switch (state)
	{
		case RTC::SCTP::Types::AssociationState::NEW:
		{
			return FBS::RTC::SCTP::Types::SctpState::NEW;
		}

		case RTC::SCTP::Types::AssociationState::CONNECTING:
		{
			return FBS::RTC::SCTP::Types::SctpState::CONNECTING;
		}

		case RTC::SCTP::Types::AssociationState::CONNECTED:
		{
			return FBS::RTC::SCTP::Types::SctpState::CONNECTED;
		}

		case RTC::SCTP::Types::AssociationState::SHUTTING_DOWN:
		case RTC::SCTP::Types::AssociationState::CLOSED:
		{
			return FBS::RTC::SCTP::Types::SctpState::CLOSED;
		}

			NO_DEFAULT();
	}
}

RTC::SCTP::ZeroChecksumAcceptableParameter::AlternateErrorDetectionMethod FbsConversions::SctpZeroChecksumFromFbs(
  FBS::RTC::SCTP::Types::SctpZeroChecksum zeroChecksum)
{
	MS_TRACE();

	switch (zeroChecksum)
	{
		case FBS::RTC::SCTP::Types::SctpZeroChecksum::NONE:
		{
			return RTC::SCTP::ZeroChecksumAcceptableParameter::AlternateErrorDetectionMethod::NONE;
		}

		case FBS::RTC::SCTP::Types::SctpZeroChecksum::SCTP_OVER_DTLS:
		{
			return RTC::SCTP::ZeroChecksumAcceptableParameter::AlternateErrorDetectionMethod::SCTP_OVER_DTLS;
		}

		case FBS::RTC::SCTP::Types::SctpZeroChecksum::TRUSTED_NETWORK:
		{
			return RTC::SCTP::ZeroChecksumAcceptableParameter::AlternateErrorDetectionMethod::TRUSTED_NETWORK;
		}

		default:
		{
			MS_THROW_TYPE_ERROR(
			  "invalid SCTP zero checksum [value:%" PRIu32 "]", static_cast<uint32_t>(zeroChecksum));
		}
	}
}

RTC::TransportTypes::Protocol FbsConversions::TransportProtocolFromFbs(
  FBS::RTC::TransportTypes::Protocol protocol)
{
	MS_TRACE();

	switch (protocol)
	{
		case FBS::RTC::TransportTypes::Protocol::UDP:
		{
			return RTC::TransportTypes::Protocol::UDP;
		}

		case FBS::RTC::TransportTypes::Protocol::TCP:
		{
			return RTC::TransportTypes::Protocol::TCP;
		}

		default:
		{
			MS_THROW_TYPE_ERROR("invalid protocol [value:%" PRIu8 "]", static_cast<uint8_t>(protocol));
		}
	}
}

FBS::RTC::TransportTypes::Protocol FbsConversions::TransportProtocolToFbs(
  RTC::TransportTypes::Protocol protocol)
{
	MS_TRACE();

	switch (protocol)
	{
		case RTC::TransportTypes::Protocol::UDP:
		{
			return FBS::RTC::TransportTypes::Protocol::UDP;
		}

		case RTC::TransportTypes::Protocol::TCP:
		{
			return FBS::RTC::TransportTypes::Protocol::TCP;
		}

			NO_DEFAULT();
	}
}

RTC::TransportTypes::ListenInfo FbsConversions::TransportListenInfoFromFbs(
  const FBS::RTC::TransportTypes::ListenInfo* listenInfo)
{
	MS_TRACE();

	std::string ip = listenInfo->ip()->str();

	// This may throw.
	Utils::IP::NormalizeIp(ip);

	// This may throw.
	return RTC::TransportTypes::ListenInfo{
		.protocol         = TransportProtocolFromFbs(listenInfo->protocol()),
		.ip               = std::move(ip),
		.announcedAddress = flatbuffers::GetString(listenInfo->announcedAddress()),
		.exposeInternalIp = listenInfo->exposeInternalIp(),
		.port             = listenInfo->port(),
		.portRange = { .min = listenInfo->portRange()->min(),           .max = listenInfo->portRange()->max() },
		.flags     = { .ipv6Only     = listenInfo->flags()->ipv6Only(),
		              .udpReusePort = listenInfo->flags()->udpReusePort()                                     },
		.sendBufferSize         = listenInfo->sendBufferSize(),
		.recvBufferSize         = listenInfo->recvBufferSize(),
		.tcpValidationTimeoutMs = listenInfo->tcpValidationTimeoutMs()
	};
}

RTC::TransportTypes::TraceEventTypes FbsConversions::TransportTraceEventTypesFromFbs(
  const flatbuffers::Vector<FBS::RTC::TransportTypes::TraceEventType>* types)
{
	MS_TRACE();

	RTC::TransportTypes::TraceEventTypes traceEventTypes;

	for (const auto type : *types)
	{
		switch (type)
		{
			case FBS::RTC::TransportTypes::TraceEventType::PROBATION:
			{
				traceEventTypes.probation = true;

				break;
			}

			case FBS::RTC::TransportTypes::TraceEventType::BWE:
			{
				traceEventTypes.bwe = true;

				break;
			}

			default:
			{
				MS_THROW_TYPE_ERROR(
				  "invalid transport trace event type [value:%" PRIu8 "]", static_cast<uint8_t>(type));
			}
		}
	}

	return traceEventTypes;
}

std::vector<FBS::RTC::TransportTypes::TraceEventType> FbsConversions::TransportTraceEventTypesToFbs(
  const RTC::TransportTypes::TraceEventTypes& types)
{
	MS_TRACE();

	std::vector<FBS::RTC::TransportTypes::TraceEventType> fbsTypes;

	if (types.probation)
	{
		fbsTypes.emplace_back(FBS::RTC::TransportTypes::TraceEventType::PROBATION);
	}

	if (types.bwe)
	{
		fbsTypes.emplace_back(FBS::RTC::TransportTypes::TraceEventType::BWE);
	}

	return fbsTypes;
}

RTC::ProducerTypes::TraceEventTypes FbsConversions::ProducerTraceEventTypesFromFbs(
  const flatbuffers::Vector<FBS::RTC::ProducerTypes::TraceEventType>* types)
{
	MS_TRACE();

	RTC::ProducerTypes::TraceEventTypes traceEventTypes;

	for (const auto type : *types)
	{
		switch (type)
		{
			case FBS::RTC::ProducerTypes::TraceEventType::KEYFRAME:
			{
				traceEventTypes.keyframe = true;

				break;
			}

			case FBS::RTC::ProducerTypes::TraceEventType::FIR:
			{
				traceEventTypes.fir = true;

				break;
			}

			case FBS::RTC::ProducerTypes::TraceEventType::NACK:
			{
				traceEventTypes.nack = true;

				break;
			}

			case FBS::RTC::ProducerTypes::TraceEventType::PLI:
			{
				traceEventTypes.pli = true;

				break;
			}

			case FBS::RTC::ProducerTypes::TraceEventType::RTP:
			{
				traceEventTypes.rtp = true;

				break;
			}

			case FBS::RTC::ProducerTypes::TraceEventType::SR:
			{
				traceEventTypes.sr = true;

				break;
			}

			default:
			{
				MS_THROW_TYPE_ERROR(
				  "invalid producer trace event type [value:%" PRIu8 "]", static_cast<uint8_t>(type));
			}
		}
	}

	return traceEventTypes;
}

std::vector<FBS::RTC::ProducerTypes::TraceEventType> FbsConversions::ProducerTraceEventTypesToFbs(
  const RTC::ProducerTypes::TraceEventTypes& types)
{
	MS_TRACE();

	std::vector<FBS::RTC::ProducerTypes::TraceEventType> fbsTypes;

	if (types.rtp)
	{
		fbsTypes.emplace_back(FBS::RTC::ProducerTypes::TraceEventType::RTP);
	}

	if (types.keyframe)
	{
		fbsTypes.emplace_back(FBS::RTC::ProducerTypes::TraceEventType::KEYFRAME);
	}

	if (types.nack)
	{
		fbsTypes.emplace_back(FBS::RTC::ProducerTypes::TraceEventType::NACK);
	}

	if (types.pli)
	{
		fbsTypes.emplace_back(FBS::RTC::ProducerTypes::TraceEventType::PLI);
	}

	if (types.fir)
	{
		fbsTypes.emplace_back(FBS::RTC::ProducerTypes::TraceEventType::FIR);
	}

	if (types.sr)
	{
		fbsTypes.emplace_back(FBS::RTC::ProducerTypes::TraceEventType::SR);
	}

	return fbsTypes;
}

RTC::ConsumerTypes::TraceEventTypes FbsConversions::ConsumerTraceEventTypesFromFbs(
  const flatbuffers::Vector<FBS::RTC::ConsumerTypes::TraceEventType>* types)
{
	MS_TRACE();

	RTC::ConsumerTypes::TraceEventTypes traceEventTypes;

	for (const auto type : *types)
	{
		switch (type)
		{
			case FBS::RTC::ConsumerTypes::TraceEventType::KEYFRAME:
			{
				traceEventTypes.keyframe = true;

				break;
			}

			case FBS::RTC::ConsumerTypes::TraceEventType::FIR:
			{
				traceEventTypes.fir = true;

				break;
			}

			case FBS::RTC::ConsumerTypes::TraceEventType::NACK:
			{
				traceEventTypes.nack = true;

				break;
			}

			case FBS::RTC::ConsumerTypes::TraceEventType::PLI:
			{
				traceEventTypes.pli = true;

				break;
			}

			case FBS::RTC::ConsumerTypes::TraceEventType::RTP:
			{
				traceEventTypes.rtp = true;

				break;
			}

			default:
			{
				MS_THROW_TYPE_ERROR(
				  "invalid consumer trace event type [value:%" PRIu8 "]", static_cast<uint8_t>(type));
			}
		}
	}

	return traceEventTypes;
}

std::vector<FBS::RTC::ConsumerTypes::TraceEventType> FbsConversions::ConsumerTraceEventTypesToFbs(
  const RTC::ConsumerTypes::TraceEventTypes& types)
{
	MS_TRACE();

	std::vector<FBS::RTC::ConsumerTypes::TraceEventType> fbsTypes;

	if (types.rtp)
	{
		fbsTypes.emplace_back(FBS::RTC::ConsumerTypes::TraceEventType::RTP);
	}

	if (types.keyframe)
	{
		fbsTypes.emplace_back(FBS::RTC::ConsumerTypes::TraceEventType::KEYFRAME);
	}

	if (types.nack)
	{
		fbsTypes.emplace_back(FBS::RTC::ConsumerTypes::TraceEventType::NACK);
	}

	if (types.pli)
	{
		fbsTypes.emplace_back(FBS::RTC::ConsumerTypes::TraceEventType::PLI);
	}

	if (types.fir)
	{
		fbsTypes.emplace_back(FBS::RTC::ConsumerTypes::TraceEventType::FIR);
	}

	return fbsTypes;
}

RTC::DataProducerTypes::Type FbsConversions::DataProducerTypeFromFbs(
  FBS::RTC::DataProducerTypes::Type type)
{
	MS_TRACE();

	switch (type)
	{
		case FBS::RTC::DataProducerTypes::Type::SCTP:
		{
			return RTC::DataProducerTypes::Type::SCTP;
		}

		case FBS::RTC::DataProducerTypes::Type::DIRECT:
		{
			return RTC::DataProducerTypes::Type::DIRECT;
		}

		default:
		{
			MS_THROW_TYPE_ERROR("invalid data producer type [value:%" PRIu8 "]", static_cast<uint8_t>(type));
		}
	}
}

FBS::RTC::DataProducerTypes::Type FbsConversions::DataProducerTypeToFbs(RTC::DataProducerTypes::Type type)
{
	MS_TRACE();

	switch (type)
	{
		case RTC::DataProducerTypes::Type::SCTP:
		{
			return FBS::RTC::DataProducerTypes::Type::SCTP;
		}

		case RTC::DataProducerTypes::Type::DIRECT:
		{
			return FBS::RTC::DataProducerTypes::Type::DIRECT;
		}

			NO_DEFAULT();
	}
}

RTC::DataConsumerTypes::Type FbsConversions::DataConsumerTypeFromFbs(
  FBS::RTC::DataConsumerTypes::Type type)
{
	MS_TRACE();

	switch (type)
	{
		case FBS::RTC::DataConsumerTypes::Type::SCTP:
		{
			return RTC::DataConsumerTypes::Type::SCTP;
		}

		case FBS::RTC::DataConsumerTypes::Type::DIRECT:
		{
			return RTC::DataConsumerTypes::Type::DIRECT;
		}

		default:
		{
			MS_THROW_TYPE_ERROR("invalid data consumer type [value:%" PRIu8 "]", static_cast<uint8_t>(type));
		}
	}
}

FBS::RTC::DataConsumerTypes::Type FbsConversions::DataConsumerTypeToFbs(RTC::DataConsumerTypes::Type type)
{
	MS_TRACE();

	switch (type)
	{
		case RTC::DataConsumerTypes::Type::SCTP:
		{
			return FBS::RTC::DataConsumerTypes::Type::SCTP;
		}

		case RTC::DataConsumerTypes::Type::DIRECT:
		{
			return FBS::RTC::DataConsumerTypes::Type::DIRECT;
		}

			NO_DEFAULT();
	}
}
