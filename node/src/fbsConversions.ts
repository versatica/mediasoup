import type * as flatbuffers from 'flatbuffers';
import type { WorkerResourceUsage, WorkerDump } from './WorkerTypes';
import type { WebRtcServerDump } from './WebRtcServerTypes';
import type { RouterDump } from './RouterTypes';
import type {
	TransportListenInfo,
	TransportProtocol,
	TransportPortRange,
	TransportSocketFlags,
	TransportTuple,
	RtpListenerDump,
	SctpListenerDump,
	TransportBaseDump,
	TransportTraceEventType,
	TransportTraceEventData,
} from './TransportTypes';
import type { WebRtcTransportDump } from './WebRtcTransportTypes';
import type { PlainTransportDump } from './PlainTransportTypes';
import type { PipeTransportDump } from './PipeTransportTypes';
import type { DirectTransportDump } from './DirectTransportTypes';
import type {
	ProducerType,
	ProducerScore,
	ProducerVideoOrientation,
	ProducerDump,
	ProducerTraceEventType,
	ProducerTraceEventData,
} from './ProducerTypes';
import type {
	ConsumerType,
	ConsumerScore,
	ConsumerLayers,
	ConsumerDump,
	ConsumerTraceEventType,
	ConsumerTraceEventData,
} from './ConsumerTypes';
import type { DataProducerType, DataProducerDump } from './DataProducerTypes';
import type { DataConsumerType, DataConsumerDump } from './DataConsumerTypes';
import type {
	IceState,
	IceRole,
	IceCandidateType,
	IceCandidateTcpType,
	IceCandidate,
	IceParameters,
} from './iceTypes';
import type {
	DtlsState,
	DtlsRole,
	DtlsFingerprintAlgorithm,
	DtlsFingerprint,
	DtlsParameters,
} from './dtlsTypes';
import type {
	MediaKind,
	RtpHeaderExtensionUri,
	RtcpFeedback,
	RtpCodecParameters,
	RtpEncodingParameters,
	RtpHeaderExtensionParameters,
	RtcpParameters,
	RtpParameters,
	RtpExtensionMapping,
	RtpPacketDump,
	RtpStreamDump,
	RtpStreamParams,
} from './rtpTypes';
import type { SrtpCryptoSuite, SrtpParameters } from './srtpTypes';
import type {
	SctpState,
	SctpZeroChecksum,
	SctpParameters,
	SctpNegotiatedCapabilities,
	SctpStreamParameters,
} from './sctpTypes';
import type {
	TransportStats,
	TupleStats,
	CertificateStats,
	SctpTransportStats,
	InboundRtpStats,
	RemoteOutboundRtpStats,
	OutboundRtpStats,
	RemoteInboundRtpStats,
	CodecStats,
	DataProducerStats,
	DataConsumerStats,
	Stats,
} from './statsTypes';
import type { ConsumerRtpMapping, RtpCodecsEncodingsMapping } from './ortc';
import { DtlsCertificateStats as FbsDtlsCertificateStats } from './fbs/rtc/dtls/types/dtls-certificate-stats';
import type { ConsumerDump as FbsConsumerDump } from './fbs/rtc/consumer-dump';
import { ConsumerFirTraceInfo as FbsConsumerFirTraceInfo } from './fbs/rtc/consumer-fir-trace-info';
import { ConsumerKeyFrameTraceInfo as FbsConsumerKeyFrameTraceInfo } from './fbs/rtc/consumer-key-frame-trace-info';
import { ConsumerLayers as FbsConsumerLayers } from './fbs/rtc/consumer-layers';
import { ConsumerPliTraceInfo as FbsConsumerPliTraceInfo } from './fbs/rtc/consumer-pli-trace-info';
import { ConsumerRtpTraceInfo as FbsConsumerRtpTraceInfo } from './fbs/rtc/consumer-rtp-trace-info';
import type { ConsumerScore as FbsConsumerScore } from './fbs/rtc/consumer-score';
import { TraceDirection as FbsConsumerTraceDirection } from './fbs/rtc/consumer-types/trace-direction';
import { TraceEventType as FbsConsumerTraceEventType } from './fbs/rtc/consumer-types/trace-event-type';
import { ConsumerTraceInfo as FbsConsumerTraceInfo } from './fbs/rtc/consumer-trace-info';
import type { ConsumerTraceNotification as FbsConsumerTraceNotification } from './fbs/rtc/consumer-trace-notification';
import type { DataConsumerDump as FbsDataConsumerDump } from './fbs/rtc/data-consumer-dump';
import { DataConsumerStats as FbsDataConsumerStats } from './fbs/rtc/data-consumer-stats';
import { Type as FbsDataConsumerType } from './fbs/rtc/data-consumer-types/type';
import type { DataProducerDump as FbsDataProducerDump } from './fbs/rtc/data-producer-dump';
import { DataProducerStats as FbsDataProducerStats } from './fbs/rtc/data-producer-stats';
import { Type as FbsDataProducerType } from './fbs/rtc/data-producer-types/type';
import type { DirectTransportDump as FbsDirectTransportDump } from './fbs/rtc/direct-transport-dump';
import { DtlsFingerprint as FbsDtlsFingerprint } from './fbs/rtc/dtls/types/dtls-fingerprint';
import { DtlsParameters as FbsDtlsParameters } from './fbs/rtc/dtls/types/dtls-parameters';
import { DtlsRole as FbsDtlsRole } from './fbs/rtc/dtls/types/dtls-role';
import { DtlsState as FbsDtlsState } from './fbs/rtc/dtls/types/dtls-state';
import { DtlsFingerprintAlgorithm as FbsDtlsFingerprintAlgorithm } from './fbs/rtc/dtls/types/dtls-fingerprint-algorithm';
import { IceCandidate as FbsIceCandidate } from './fbs/rtc/ice/ice-candidate';
import { IceCandidateTcpType as FbsIceCandidateTcpType } from './fbs/rtc/ice/types/ice-candidate-tcp-type';
import { IceCandidateType as FbsIceCandidateType } from './fbs/rtc/ice/types/ice-candidate-type';
import { IceParameters as FbsIceParameters } from './fbs/rtc/ice/types/ice-parameters';
import { IceRole as FbsIceRole } from './fbs/rtc/ice/types/ice-role';
import { IceState as FbsIceState } from './fbs/rtc/ice/types/ice-state';
import type { PipeTransportDump as FbsPipeTransportDump } from './fbs/rtc/pipe-transport-dump';
import type { PlainTransportDump as FbsPlainTransportDump } from './fbs/rtc/plain-transport-dump';
import type { ProducerDump as FbsProducerDump } from './fbs/rtc/producer-dump';
import { ProducerFirTraceInfo as FbsProducerFirTraceInfo } from './fbs/rtc/producer-fir-trace-info';
import { ProducerKeyFrameTraceInfo as FbsProducerKeyFrameTraceInfo } from './fbs/rtc/producer-key-frame-trace-info';
import { ProducerPliTraceInfo as FbsProducerPliTraceInfo } from './fbs/rtc/producer-pli-trace-info';
import { ProducerRtpCodecMapping as FbsProducerRtpCodecMapping } from './fbs/rtc/producer-rtp-codec-mapping';
import { ProducerRtpEncodingMapping as FbsProducerRtpEncodingMapping } from './fbs/rtc/producer-rtp-encoding-mapping';
import { ConsumerCodecMapping as FbsConsumerCodecMapping } from './fbs/rtc/consumer-codec-mapping';
import { ConsumerHeaderExtensionMapping as FbsConsumerHeaderExtensionMapping } from './fbs/rtc/consumer-header-extension-mapping';
import { ConsumerRtpMapping as FbsConsumerRtpMapping } from './fbs/rtc/consumer-rtp-mapping';
import { ProducerRtpMapping as FbsProducerRtpMapping } from './fbs/rtc/producer-rtp-mapping';
import { ProducerRtpTraceInfo as FbsProducerRtpTraceInfo } from './fbs/rtc/producer-rtp-trace-info';
import { ProducerScore as FbsProducerScore } from './fbs/rtc/producer-score';
import { ProducerSrTraceInfo as FbsProducerSrTraceInfo } from './fbs/rtc/producer-sr-trace-info';
import { TraceDirection as FbsProducerTraceDirection } from './fbs/rtc/producer-types/trace-direction';
import { TraceEventType as FbsProducerTraceEventType } from './fbs/rtc/producer-types/trace-event-type';
import { ProducerTraceInfo as FbsProducerTraceInfo } from './fbs/rtc/producer-trace-info';
import { ProducerTraceNotification as FbsProducerTraceNotification } from './fbs/rtc/producer-trace-notification';
import type { ProducerVideoOrientationChangeNotification as FbsProducerVideoOrientationChangeNotification } from './fbs/rtc/producer-video-orientation-change-notification';
import type { RouterConsumerIdProducerIdEntry as FbsRouterConsumerIdProducerIdEntry } from './fbs/rtc/router-consumer-id-producer-id-entry';
import type { RouterDataConsumerIdDataProducerIdEntry as FbsRouterDataConsumerIdDataProducerIdEntry } from './fbs/rtc/router-data-consumer-id-data-producer-id-entry';
import type { RouterDataProducerIdDataConsumerIdsEntry as FbsRouterDataProducerIdDataConsumerIdsEntry } from './fbs/rtc/router-data-producer-id-data-consumer-ids-entry';
import type { RouterDump as FbsRouterDump } from './fbs/rtc/router-dump';
import type { RouterProducerIdConsumerIdsEntry as FbsRouterProducerIdConsumerIdsEntry } from './fbs/rtc/router-producer-id-consumer-ids-entry';
import type { RouterProducerIdObserverIdsEntry as FbsRouterProducerIdObserverIdsEntry } from './fbs/rtc/router-producer-id-observer-ids-entry';
import type { RtpListenerDump as FbsRtpListenerDump } from './fbs/rtc/rtp-listener-dump';
import type { RtpListenerMidEntry as FbsRtpListenerMidEntry } from './fbs/rtc/rtp-listener-mid-entry';
import type { RtpListenerRidEntry as FbsRtpListenerRidEntry } from './fbs/rtc/rtp-listener-rid-entry';
import type { RtpListenerSsrcEntry as FbsRtpListenerSsrcEntry } from './fbs/rtc/rtp-listener-ssrc-entry';
import { CodecStats as FbsCodecStats } from './fbs/rtc/rtp/types/codec-stats';
import type { ExtensionMapping as FbsRtpExtensionMapping } from './fbs/rtc/rtp/types/extension-mapping';
import { InboundRtpStats as FbsInboundRtpStats } from './fbs/rtc/rtp/inbound-rtp-stats';
import { MediaKind as FbsMediaKind } from './fbs/rtc/rtp/types/media-kind';
import { OutboundRtpStats as FbsOutboundRtpStats } from './fbs/rtc/rtp/outbound-rtp-stats';
import type { PacketDump as FbsRtpPacketDump } from './fbs/rtc/rtp/packet-dump';
import { KeyValueParametersDouble as FbsRtpKeyValueParametersDouble } from './fbs/rtc/rtp/types/key-value-parameters-double';
import { KeyValueParametersEntry as FbsRtpKeyValueParametersEntry } from './fbs/rtc/rtp/types/key-value-parameters-entry';
import { KeyValueParametersInteger as FbsRtpKeyValueParametersInteger } from './fbs/rtc/rtp/types/key-value-parameters-integer';
import { KeyValueParametersString as FbsRtpKeyValueParametersString } from './fbs/rtc/rtp/types/key-value-parameters-string';
import { KeyValueParametersValue as FbsRtpKeyValueParametersValue } from './fbs/rtc/rtp/types/key-value-parameters-value';
import { RemoteInboundRtpStats as FbsRemoteInboundRtpStats } from './fbs/rtc/rtp/remote-inbound-rtp-stats';
import { RemoteOutboundRtpStats as FbsRemoteOutboundRtpStats } from './fbs/rtc/rtp/remote-outbound-rtp-stats';
import { RtcpFeedback as FbsRtcpFeedback } from './fbs/rtc/rtp/types/rtcp-feedback';
import { RtcpParameters as FbsRtcpParameters } from './fbs/rtc/rtp/types/rtcp-parameters';
import { RtpCodecParameters as FbsRtpCodecParameters } from './fbs/rtc/rtp/types/rtp-codec-parameters';
import { RtpEncodingParameters as FbsRtpEncodingParameters } from './fbs/rtc/rtp/types/rtp-encoding-parameters';
import { RtpHeaderExtensionParameters as FbsRtpHeaderExtensionParameters } from './fbs/rtc/rtp/types/rtp-header-extension-parameters';
import { RtpHeaderExtensionUriType as FbsRtpHeaderExtensionUriType } from './fbs/rtc/rtp/types/rtp-header-extension-uri-type';
import { RtpParameters as FbsRtpParameters } from './fbs/rtc/rtp/types/rtp-parameters';
import { RtpParametersType as FbsRtpParametersType } from './fbs/rtc/rtp/types/rtp-parameters-type';
import { RtpRtxParameters as FbsRtpRtxParameters } from './fbs/rtc/rtp/types/rtp-rtx-parameters';
import type { RtpStreamDump as FbsRtpStreamDump } from './fbs/rtc/rtp/rtp-stream-dump';
import { RtpStreamParams as FbsRtpStreamParams } from './fbs/rtc/rtp/rtp-stream-params';
import type { SctpNegotiatedCapabilities as FbsSctpNegotiatedCapabilities } from './fbs/rtc/sctp/types/sctp-negotiated-capabilities';
import { SctpParameters as FbsSctpParameters } from './fbs/rtc/sctp/types/sctp-parameters';
import { SctpState as FbsSctpState } from './fbs/rtc/sctp/types/sctp-state';
import { SctpStreamParameters as FbsSctpStreamParameters } from './fbs/rtc/sctp/types/sctp-stream-parameters';
import { SctpZeroChecksum as FbsSctpZeroChecksum } from './fbs/rtc/sctp/types/sctp-zero-checksum';
import type { SctpListenerDump as FbsSctpListenerDump } from './fbs/rtc/sctp-listener-dump';
import type { SctpListenerStreamIdEntry as FbsSctpListenerStreamIdEntry } from './fbs/rtc/sctp-listener-stream-id-entry';
import { SctpTransportStats as FbsSctpTransportStats } from './fbs/rtc/sctp-transport-stats';
import { SrtpCryptoSuite as FbsSrtpCryptoSuite } from './fbs/rtc/srtp/types/srtp-crypto-suite';
import { SrtpParameters as FbsSrtpParameters } from './fbs/rtc/srtp/types/srtp-parameters';
import { StatsCollectorGetStatsResponse as FbsStatsCollectorGetStatsResponse } from './fbs/rtc/stats-collector-get-stats-response';
import { StatsCollectorStatsData as FbsStatsCollectorStatsData } from './fbs/rtc/stats-collector-stats-data';
import type { TransportBaseDump as FbsTransportBaseDump } from './fbs/rtc/transport-base-dump';
import { TransportBweTraceInfo as FbsTransportBweTraceInfo } from './fbs/rtc/transport-bwe-trace-info';
import { TransportStats as FbsTransportStats } from './fbs/rtc/transport-stats';
import { TransportTupleStats as FbsTransportTupleStats } from './fbs/rtc/transport-tuple-stats';
import { ListenInfoT as FbsTransportListenInfoT } from './fbs/rtc/transport-types/listen-info';
import { PortRangeT as FbsTransportPortRangeT } from './fbs/rtc/transport-types/port-range';
import { TransportProbationTraceInfo as FbsTransportProbationTraceInfo } from './fbs/rtc/transport-probation-trace-info';
import { Protocol as FbsTransportProtocol } from './fbs/rtc/transport-types/protocol';
import { SocketFlagsT as FbsTransportSocketFlagsT } from './fbs/rtc/transport-types/socket-flags';
import type { TransportSsrcConsumerEntry as FbsTransportSsrcConsumerEntry } from './fbs/rtc/transport-ssrc-consumer-entry';
import { TraceDirection as FbsTransportTraceDirection } from './fbs/rtc/transport-types/trace-direction';
import { TraceEventType as FbsTransportTraceEventType } from './fbs/rtc/transport-types/trace-event-type';
import { TransportTraceNotification as FbsTransportTraceNotification } from './fbs/rtc/transport-trace-notification';
import { TransportTuple as FbsTransportTuple } from './fbs/rtc/transport-tuple';
import type { WebRtcServerDump as FbsWebRtcServerDump } from './fbs/rtc/web-rtc-server-dump';
import type { WebRtcServerIceUserNameFragment as FbsWebRtcServerIceUserNameFragment } from './fbs/rtc/web-rtc-server-ice-user-name-fragment';
import type { WebRtcServerIpPort as FbsWebRtcServerIpPort } from './fbs/rtc/web-rtc-server-ip-port';
import type { WebRtcTransportDump as FbsWebRtcTransportDump } from './fbs/rtc/web-rtc-transport-dump';
import type { WorkerDump as FbsWorkerDump } from './fbs/worker-dump';
import type { WorkerGetResourceUsageResponse as FbsWorkerGetResourceUsageResponse } from './fbs/worker-get-resource-usage-response';

export function iceStateFromFbs(fbsIceState: FbsIceState): IceState {
	switch (fbsIceState) {
		case FbsIceState.NEW: {
			return 'new';
		}

		case FbsIceState.CONNECTED: {
			return 'connected';
		}

		case FbsIceState.COMPLETED: {
			return 'completed';
		}

		case FbsIceState.DISCONNECTED: {
			return 'disconnected';
		}
	}
}

/**
 * @knipignore
 */
export function iceRoleFromFbs(role: FbsIceRole): IceRole {
	switch (role) {
		case FbsIceRole.CONTROLLED: {
			return 'controlled';
		}

		case FbsIceRole.CONTROLLING: {
			return 'controlling';
		}
	}
}

/**
 * @knipignore
 */
export function iceCandidateTypeFromFbs(
	type: FbsIceCandidateType
): IceCandidateType {
	switch (type) {
		case FbsIceCandidateType.HOST: {
			return 'host';
		}
	}
}

/**
 * @knipignore
 */
export function iceCandidateTcpTypeFromFbs(
	type: FbsIceCandidateTcpType
): IceCandidateTcpType {
	switch (type) {
		case FbsIceCandidateTcpType.PASSIVE: {
			return 'passive';
		}
	}
}

/**
 * @knipignore
 */
export function iceCandidateFromFbs(binary: FbsIceCandidate): IceCandidate {
	return {
		foundation: binary.foundation()!,
		priority: binary.priority(),
		address: binary.address()!,
		protocol: transportProtocolFromFbs(binary.protocol()),
		port: binary.port(),
		type: iceCandidateTypeFromFbs(binary.type()),
		tcpType:
			binary.tcpType() === null
				? undefined
				: iceCandidateTcpTypeFromFbs(binary.tcpType()!),
	};
}

export function iceParametersFromFbs(binary: FbsIceParameters): IceParameters {
	return {
		usernameFragment: binary.usernameFragment()!,
		password: binary.password()!,
		iceLite: binary.iceLite(),
	};
}

export function dtlsStateFromFbs(fbsDtlsState: FbsDtlsState): DtlsState {
	switch (fbsDtlsState) {
		case FbsDtlsState.NEW: {
			return 'new';
		}

		case FbsDtlsState.CONNECTING: {
			return 'connecting';
		}

		case FbsDtlsState.CONNECTED: {
			return 'connected';
		}

		case FbsDtlsState.FAILED: {
			return 'failed';
		}

		case FbsDtlsState.CLOSED: {
			return 'closed';
		}
	}
}

export function dtlsRoleFromFbs(role: FbsDtlsRole): DtlsRole {
	switch (role) {
		case FbsDtlsRole.AUTO: {
			return 'auto';
		}

		case FbsDtlsRole.CLIENT: {
			return 'client';
		}

		case FbsDtlsRole.SERVER: {
			return 'server';
		}
	}
}

/**
 * @knipignore
 */
export function dtlsRoleToFbs(role: DtlsRole): FbsDtlsRole {
	switch (role) {
		case 'auto': {
			return FbsDtlsRole.AUTO;
		}

		case 'client': {
			return FbsDtlsRole.CLIENT;
		}

		case 'server': {
			return FbsDtlsRole.SERVER;
		}

		default: {
			throw new TypeError(`invalid DtlsRole: ${role}`);
		}
	}
}

/**
 * @knipignore
 */
export function dtlsFingerprintAlgorithmFromFbs(
	algorithm: FbsDtlsFingerprintAlgorithm
): DtlsFingerprintAlgorithm {
	switch (algorithm) {
		case FbsDtlsFingerprintAlgorithm.SHA1: {
			return 'sha-1';
		}

		case FbsDtlsFingerprintAlgorithm.SHA224: {
			return 'sha-224';
		}

		case FbsDtlsFingerprintAlgorithm.SHA256: {
			return 'sha-256';
		}

		case FbsDtlsFingerprintAlgorithm.SHA384: {
			return 'sha-384';
		}

		case FbsDtlsFingerprintAlgorithm.SHA512: {
			return 'sha-512';
		}
	}
}

/**
 * @knipignore
 */
export function dtlsFingerprintAlgorithmToFbs(
	algorithm: DtlsFingerprintAlgorithm
): FbsDtlsFingerprintAlgorithm {
	switch (algorithm) {
		case 'sha-1': {
			return FbsDtlsFingerprintAlgorithm.SHA1;
		}

		case 'sha-224': {
			return FbsDtlsFingerprintAlgorithm.SHA224;
		}

		case 'sha-256': {
			return FbsDtlsFingerprintAlgorithm.SHA256;
		}

		case 'sha-384': {
			return FbsDtlsFingerprintAlgorithm.SHA384;
		}

		case 'sha-512': {
			return FbsDtlsFingerprintAlgorithm.SHA512;
		}

		default: {
			throw new TypeError(`invalid DtlsFingerprintAlgorithm: ${algorithm}`);
		}
	}
}

/**
 * @knipignore
 */
export function dtlsParametersFromFbs(
	binary: FbsDtlsParameters
): DtlsParameters {
	const fingerprints: DtlsFingerprint[] = [];

	for (let i = 0; i < binary.fingerprintsLength(); ++i) {
		const fbsFingerprint = binary.fingerprints(i)!;
		const fingerPrint: DtlsFingerprint = {
			algorithm: dtlsFingerprintAlgorithmFromFbs(fbsFingerprint.algorithm()),
			value: fbsFingerprint.value()!,
		};

		fingerprints.push(fingerPrint);
	}

	return {
		fingerprints: fingerprints,
		role: dtlsRoleFromFbs(binary.role()),
	};
}

export function dtlsParametersToFbs(
	builder: flatbuffers.Builder,
	dtlsParameters: DtlsParameters
): number {
	const fingerprints: number[] = [];

	for (const fingerprint of dtlsParameters.fingerprints) {
		const algorithm = dtlsFingerprintAlgorithmToFbs(fingerprint.algorithm);
		const valueOffset = builder.createString(fingerprint.value);
		const fingerprintOffset = FbsDtlsFingerprint.createDtlsFingerprint(
			builder,
			algorithm,
			valueOffset
		);

		fingerprints.push(fingerprintOffset);
	}

	const fingerprintsOffset = FbsDtlsParameters.createFingerprintsVector(
		builder,
		fingerprints
	);

	const role =
		dtlsParameters.role !== undefined
			? dtlsRoleToFbs(dtlsParameters.role)
			: FbsDtlsRole.AUTO;

	return FbsDtlsParameters.createDtlsParameters(
		builder,
		fingerprintsOffset,
		role
	);
}

/**
 * @knipignore
 */
export function mediaKindFromFbs(kind: FbsMediaKind): MediaKind {
	switch (kind) {
		case FbsMediaKind.AUDIO: {
			return 'audio';
		}

		case FbsMediaKind.VIDEO: {
			return 'video';
		}
	}
}

export function mediaKindToFbs(kind: MediaKind): FbsMediaKind {
	switch (kind) {
		case 'audio': {
			return FbsMediaKind.AUDIO;
		}

		case 'video': {
			return FbsMediaKind.VIDEO;
		}
	}
}

/**
 * @knipignore
 */
export function rtpPacketDumpFromFbs(binary: FbsRtpPacketDump): RtpPacketDump {
	return {
		payloadType: binary.payloadType(),
		sequenceNumber: binary.sequenceNumber(),
		timestamp: binary.timestamp(),
		marker: binary.marker(),
		ssrc: binary.ssrc(),
		size: binary.size(),
		payloadSize: binary.payloadSize(),
		mid: binary.mid() || undefined,
		rid: binary.rid() || undefined,
		rrid: binary.rrid() || undefined,
		wideSequenceNumber: binary.wideSequenceNumber() ?? undefined,
		isKeyFrame: binary.isKeyFrame(),
		spatialLayer: binary.spatialLayer() ?? undefined,
		temporalLayer: binary.temporalLayer() ?? undefined,
	};
}

/**
 * @knipignore
 */
export function rtpStreamDumpFromFbs(data: FbsRtpStreamDump): RtpStreamDump {
	return {
		params: rtpStreamParamsFromFbs(data.params()!),
		score: data.score(),
	};
}

/**
 * @knipignore
 */
export function rtpStreamParamsFromFbs(
	data: FbsRtpStreamParams
): RtpStreamParams {
	return {
		encodingIdx: data.encodingIdx(),
		ssrc: data.ssrc(),
		payloadType: data.payloadType(),
		mimeType: data.mimeType()!,
		clockRate: data.clockRate(),
		rid: data.rid() ?? undefined,
		cname: data.cname()!,
		rtxSsrc: data.rtxSsrc() ?? undefined,
		rtxPayloadType: data.rtxPayloadType() ?? undefined,
		useNack: data.useNack(),
		usePli: data.usePli(),
		useFir: data.useFir(),
		useInBandFec: data.useInBandFec(),
		useDtx: data.useDtx(),
		spatialLayers: data.spatialLayers(),
		temporalLayers: data.temporalLayers(),
	};
}

/**
 * @knipignore
 */
export function rtcpFeedbackFromFbs(data: FbsRtcpFeedback): RtcpFeedback {
	return {
		type: data.type()!,
		parameter: data.parameter() ?? undefined,
	};
}

/**
 * @knipignore
 */
export function rtpParametersEntriesFromFbs(
	data: FbsRtpCodecParameters | FbsRtpHeaderExtensionParameters
): Record<string, unknown> {
	const parameters: Record<string, unknown> = {};

	for (let i = 0; i < data.parametersLength(); i++) {
		const fbsParameter = data.parameters(i)!;

		switch (fbsParameter.valueType()) {
			case FbsRtpKeyValueParametersValue.KeyValueParametersInteger: {
				const value = new FbsRtpKeyValueParametersInteger();

				fbsParameter.value(value);
				parameters[String(fbsParameter.key())] = value.value();

				break;
			}

			case FbsRtpKeyValueParametersValue.KeyValueParametersDouble: {
				const value = new FbsRtpKeyValueParametersDouble();

				fbsParameter.value(value);
				parameters[String(fbsParameter.key())] = value.value();

				break;
			}

			case FbsRtpKeyValueParametersValue.KeyValueParametersString: {
				const value = new FbsRtpKeyValueParametersString();

				fbsParameter.value(value);
				parameters[String(fbsParameter.key())] = value.value();

				break;
			}
		}
	}

	return parameters;
}

/**
 * @knipignore
 */
export function rtpParametersEntriesToFbs(
	builder: flatbuffers.Builder,
	parameters: Record<string, unknown>
): number[] {
	const fbsParameters: number[] = [];

	for (const key of Object.keys(parameters)) {
		const value = parameters[key];
		const keyOffset = builder.createString(key);
		let parameterOffset: number;

		if (typeof value === 'number') {
			// Integer.
			if (value % 1 === 0) {
				const valueOffset =
					FbsRtpKeyValueParametersInteger.createKeyValueParametersInteger(
						builder,
						value
					);

				parameterOffset =
					FbsRtpKeyValueParametersEntry.createKeyValueParametersEntry(
						builder,
						keyOffset,
						FbsRtpKeyValueParametersValue.KeyValueParametersInteger,
						valueOffset
					);
			}
			// Float.
			else {
				const valueOffset =
					FbsRtpKeyValueParametersDouble.createKeyValueParametersDouble(
						builder,
						value
					);

				parameterOffset =
					FbsRtpKeyValueParametersEntry.createKeyValueParametersEntry(
						builder,
						keyOffset,
						FbsRtpKeyValueParametersValue.KeyValueParametersDouble,
						valueOffset
					);
			}
		} else if (typeof value === 'string') {
			const valueOffset =
				FbsRtpKeyValueParametersString.createKeyValueParametersString(
					builder,
					builder.createString(value)
				);

			parameterOffset =
				FbsRtpKeyValueParametersEntry.createKeyValueParametersEntry(
					builder,
					keyOffset,
					FbsRtpKeyValueParametersValue.KeyValueParametersString,
					valueOffset
				);
		} else {
			throw new Error(`invalid parameter type [key:'${key}', value:${value}]`);
		}

		fbsParameters.push(parameterOffset);
	}

	return fbsParameters;
}

/**
 * @knipignore
 */
export function rtpCodecParametersFromFbs(
	data: FbsRtpCodecParameters
): RtpCodecParameters {
	const parameters = rtpParametersEntriesFromFbs(data);

	let rtcpFeedback: RtcpFeedback[] = [];

	if (data.rtcpFeedbackLength() > 0) {
		rtcpFeedback = vectorFromFbs(data, 'rtcpFeedback', rtcpFeedbackFromFbs);
	}

	return {
		mimeType: data.mimeType()!,
		payloadType: data.payloadType(),
		clockRate: data.clockRate(),
		channels: data.channels() ?? undefined,
		parameters,
		rtcpFeedback,
	};
}

/**
 * @knipignore
 */
export function rtpHeaderExtensionUriFromFbs(
	uri: FbsRtpHeaderExtensionUriType
): RtpHeaderExtensionUri {
	switch (uri) {
		case FbsRtpHeaderExtensionUriType.MID: {
			return 'urn:ietf:params:rtp-hdrext:sdes:mid';
		}

		case FbsRtpHeaderExtensionUriType.RTP_STREAM_ID: {
			return 'urn:ietf:params:rtp-hdrext:sdes:rtp-stream-id';
		}

		case FbsRtpHeaderExtensionUriType.REPAIRED_RTP_STREAM_ID: {
			return 'urn:ietf:params:rtp-hdrext:sdes:repaired-rtp-stream-id';
		}

		case FbsRtpHeaderExtensionUriType.ABS_SEND_TIME: {
			return 'http://www.webrtc.org/experiments/rtp-hdrext/abs-send-time';
		}

		case FbsRtpHeaderExtensionUriType.TRANSPORT_WIDE_CC_01: {
			return 'http://www.ietf.org/id/draft-holmer-rmcat-transport-wide-cc-extensions-01';
		}

		case FbsRtpHeaderExtensionUriType.SSRC_AUDIO_LEVEL: {
			return 'urn:ietf:params:rtp-hdrext:ssrc-audio-level';
		}

		case FbsRtpHeaderExtensionUriType.DEPENDENCY_DESCRIPTOR: {
			return 'https://aomediacodec.github.io/av1-rtp-spec/#dependency-descriptor-rtp-header-extension';
		}

		case FbsRtpHeaderExtensionUriType.VIDEO_ORIENTATION: {
			return 'urn:3gpp:video-orientation';
		}

		case FbsRtpHeaderExtensionUriType.ABS_CAPTURE_TIME: {
			return 'http://www.webrtc.org/experiments/rtp-hdrext/abs-capture-time';
		}

		case FbsRtpHeaderExtensionUriType.PLAYOUT_DELAY: {
			return 'http://www.webrtc.org/experiments/rtp-hdrext/playout-delay';
		}

		case FbsRtpHeaderExtensionUriType.MEDIASOUP_PACKET_ID: {
			return 'urn:mediasoup:params:rtp-hdrext:packet-id';
		}
	}
}

/**
 * @knipignore
 */
export function rtpHeaderExtensionUriToFbs(
	uri: RtpHeaderExtensionUri
): FbsRtpHeaderExtensionUriType {
	switch (uri) {
		case 'urn:ietf:params:rtp-hdrext:sdes:mid': {
			return FbsRtpHeaderExtensionUriType.MID;
		}

		case 'urn:ietf:params:rtp-hdrext:sdes:rtp-stream-id': {
			return FbsRtpHeaderExtensionUriType.RTP_STREAM_ID;
		}

		case 'urn:ietf:params:rtp-hdrext:sdes:repaired-rtp-stream-id': {
			return FbsRtpHeaderExtensionUriType.REPAIRED_RTP_STREAM_ID;
		}

		case 'http://www.webrtc.org/experiments/rtp-hdrext/abs-send-time': {
			return FbsRtpHeaderExtensionUriType.ABS_SEND_TIME;
		}

		case 'http://www.ietf.org/id/draft-holmer-rmcat-transport-wide-cc-extensions-01': {
			return FbsRtpHeaderExtensionUriType.TRANSPORT_WIDE_CC_01;
		}

		case 'urn:ietf:params:rtp-hdrext:ssrc-audio-level': {
			return FbsRtpHeaderExtensionUriType.SSRC_AUDIO_LEVEL;
		}

		case 'https://aomediacodec.github.io/av1-rtp-spec/#dependency-descriptor-rtp-header-extension': {
			return FbsRtpHeaderExtensionUriType.DEPENDENCY_DESCRIPTOR;
		}

		case 'urn:3gpp:video-orientation': {
			return FbsRtpHeaderExtensionUriType.VIDEO_ORIENTATION;
		}

		case 'http://www.webrtc.org/experiments/rtp-hdrext/abs-capture-time': {
			return FbsRtpHeaderExtensionUriType.ABS_CAPTURE_TIME;
		}

		case 'http://www.webrtc.org/experiments/rtp-hdrext/playout-delay': {
			return FbsRtpHeaderExtensionUriType.PLAYOUT_DELAY;
		}

		case 'urn:mediasoup:params:rtp-hdrext:packet-id': {
			return FbsRtpHeaderExtensionUriType.MEDIASOUP_PACKET_ID;
		}

		default: {
			throw new TypeError(`invalid RtpHeaderExtensionUri: ${uri}`);
		}
	}
}

/**
 * @knipignore
 */
export function rtpHeaderExtensionParametersFromFbs(
	data: FbsRtpHeaderExtensionParameters
): RtpHeaderExtensionParameters {
	return {
		uri: rtpHeaderExtensionUriFromFbs(data.uri()),
		id: data.id(),
		encrypt: data.encrypt(),
		parameters: rtpParametersEntriesFromFbs(data),
	};
}

/**
 * @knipignore
 */
export function rtpEncodingParametersFromFbs(
	data: FbsRtpEncodingParameters
): RtpEncodingParameters {
	return {
		ssrc: data.ssrc() ?? undefined,
		rid: data.rid() || undefined,
		codecPayloadType:
			data.codecPayloadType() !== null ? data.codecPayloadType()! : undefined,
		rtx: data.rtx() ? { ssrc: data.rtx()!.ssrc() } : undefined,
		dtx: data.dtx(),
		scalabilityMode: data.scalabilityMode() || undefined,
		maxBitrate:
			data.maxBitrate() !== null ? Number(data.maxBitrate()) : undefined,
	};
}

export function rtpEncodingParametersToFbs(
	builder: flatbuffers.Builder,
	rtpEncodingParameters: RtpEncodingParameters[] = []
): number {
	const encodings: number[] = [];

	for (const encoding of rtpEncodingParameters) {
		// Prepare Rid.
		const ridOffset = builder.createString(encoding.rid);

		// Prepare Rtx.
		let rtxOffset: number | undefined;

		if (encoding.rtx) {
			rtxOffset = FbsRtpRtxParameters.createRtpRtxParameters(
				builder,
				encoding.rtx.ssrc
			);
		}

		// Prepare scalability mode.
		let scalabilityModeOffset: number | undefined;

		if (encoding.scalabilityMode) {
			scalabilityModeOffset = builder.createString(encoding.scalabilityMode);
		}

		// Start serialization.
		FbsRtpEncodingParameters.startRtpEncodingParameters(builder);

		// Add SSRC.
		if (encoding.ssrc) {
			FbsRtpEncodingParameters.addSsrc(builder, encoding.ssrc);
		}

		// Add Rid.
		FbsRtpEncodingParameters.addRid(builder, ridOffset);

		// Add payload type.
		if (encoding.codecPayloadType) {
			FbsRtpEncodingParameters.addCodecPayloadType(
				builder,
				encoding.codecPayloadType
			);
		}

		// Add RTX.
		if (rtxOffset) {
			FbsRtpEncodingParameters.addRtx(builder, rtxOffset);
		}

		// Add DTX.
		if (encoding.dtx !== undefined) {
			FbsRtpEncodingParameters.addDtx(builder, encoding.dtx);
		}

		// Add scalability ode.
		if (scalabilityModeOffset) {
			FbsRtpEncodingParameters.addScalabilityMode(
				builder,
				scalabilityModeOffset
			);
		}

		// Add max bitrate.
		if (encoding.maxBitrate !== undefined) {
			FbsRtpEncodingParameters.addMaxBitrate(
				builder,
				BigInt(encoding.maxBitrate)
			);
		}

		// End serialization.
		encodings.push(FbsRtpEncodingParameters.endRtpEncodingParameters(builder));
	}

	return FbsRtpParameters.createEncodingsVector(builder, encodings);
}

/**
 * @knipignore
 */
export function rtpParametersFromFbs(data: FbsRtpParameters): RtpParameters {
	const codecs = vectorFromFbs(data, 'codecs', rtpCodecParametersFromFbs);

	let headerExtensions: RtpHeaderExtensionParameters[] = [];

	if (data.headerExtensionsLength() > 0) {
		headerExtensions = vectorFromFbs(
			data,
			'headerExtensions',
			rtpHeaderExtensionParametersFromFbs
		);
	}

	let encodings: RtpEncodingParameters[] = [];

	if (data.encodingsLength() > 0) {
		encodings = vectorFromFbs(data, 'encodings', rtpEncodingParametersFromFbs);
	}

	let rtcp: RtcpParameters | undefined;

	if (data.rtcp()) {
		const fbsRtcp = data.rtcp()!;

		rtcp = {
			cname: fbsRtcp.cname() || undefined,
			reducedSize: fbsRtcp.reducedSize(),
		};
	}

	return {
		mid: data.mid() || undefined,
		codecs,
		headerExtensions,
		encodings,
		rtcp,
		msid: data.msid() || undefined,
	};
}

export function rtpParametersToFbs(
	builder: flatbuffers.Builder,
	rtpParameters: RtpParameters
): number {
	const codecs: number[] = [];
	const headerExtensions: number[] = [];

	for (const codec of rtpParameters.codecs) {
		const mimeTypeOffset = builder.createString(codec.mimeType);
		const parameters = rtpParametersEntriesToFbs(builder, codec.parameters!);
		const parametersOffset = FbsRtpCodecParameters.createParametersVector(
			builder,
			parameters
		);

		const rtcpFeedback: number[] = [];

		for (const rtcp of codec.rtcpFeedback ?? []) {
			const typeOffset = builder.createString(rtcp.type);
			const rtcpParametersOffset = builder.createString(rtcp.parameter);

			rtcpFeedback.push(
				FbsRtcpFeedback.createRtcpFeedback(
					builder,
					typeOffset,
					rtcpParametersOffset
				)
			);
		}
		const rtcpFeedbackOffset = FbsRtpCodecParameters.createRtcpFeedbackVector(
			builder,
			rtcpFeedback
		);

		codecs.push(
			FbsRtpCodecParameters.createRtpCodecParameters(
				builder,
				mimeTypeOffset,
				codec.payloadType,
				codec.clockRate,
				Number(codec.channels),
				parametersOffset,
				rtcpFeedbackOffset
			)
		);
	}
	const codecsOffset = FbsRtpParameters.createCodecsVector(builder, codecs);

	// RtpHeaderExtensionParameters.
	for (const headerExtension of rtpParameters.headerExtensions ?? []) {
		const uri = rtpHeaderExtensionUriToFbs(headerExtension.uri);
		const parameters = rtpParametersEntriesToFbs(
			builder,
			headerExtension.parameters!
		);
		const parametersOffset =
			FbsRtpHeaderExtensionParameters.createParametersVector(
				builder,
				parameters
			);

		headerExtensions.push(
			FbsRtpHeaderExtensionParameters.createRtpHeaderExtensionParameters(
				builder,
				uri,
				headerExtension.id,
				Boolean(headerExtension.encrypt),
				parametersOffset
			)
		);
	}
	const headerExtensionsOffset = FbsRtpParameters.createHeaderExtensionsVector(
		builder,
		headerExtensions
	);

	// RtpEncodingParameters.
	const encodingsOffset = rtpEncodingParametersToFbs(
		builder,
		rtpParameters.encodings ?? []
	);

	// RtcpParameters.
	const { cname, reducedSize } = rtpParameters.rtcp ?? { reducedSize: true };
	const cnameOffset = builder.createString(cname);

	const rtcpOffset = FbsRtcpParameters.createRtcpParameters(
		builder,
		cnameOffset,
		Boolean(reducedSize)
	);

	const midOffset = builder.createString(rtpParameters.mid);
	const msidOffset = builder.createString(rtpParameters.msid);

	FbsRtpParameters.startRtpParameters(builder);
	FbsRtpParameters.addMid(builder, midOffset);
	FbsRtpParameters.addCodecs(builder, codecsOffset);
	FbsRtpParameters.addHeaderExtensions(builder, headerExtensionsOffset);
	FbsRtpParameters.addEncodings(builder, encodingsOffset);
	FbsRtpParameters.addRtcp(builder, rtcpOffset);
	FbsRtpParameters.addMsid(builder, msidOffset);

	return FbsRtpParameters.endRtpParameters(builder);
}

/**
 * @knipignore
 */
export function rtpExtensionMappingFromFbs(
	binary: FbsRtpExtensionMapping
): RtpExtensionMapping {
	return {
		mid: binary.mid() ?? undefined,
		rid: binary.rid() ?? undefined,
		rrid: binary.rrid() ?? undefined,
		absSendTime: binary.absSendTime() ?? undefined,
		transportWideCc01: binary.transportWideCc01() ?? undefined,
		ssrcAudioLevel: binary.ssrcAudioLevel() ?? undefined,
		dependencyDescriptor: binary.dependencyDescriptor() ?? undefined,
		videoOrientation: binary.videoOrientation() ?? undefined,
		absCaptureTime: binary.absCaptureTime() ?? undefined,
		playoutDelay: binary.playoutDelay() ?? undefined,
		mediasoupPacketId: binary.mediasoupPacketId() ?? undefined,
	};
}

/**
 * @knipignore
 */
export function srtpCryptoSuiteFromFbs(
	binary: FbsSrtpCryptoSuite
): SrtpCryptoSuite {
	switch (binary) {
		case FbsSrtpCryptoSuite.AEAD_AES_256_GCM: {
			return 'AEAD_AES_256_GCM';
		}

		case FbsSrtpCryptoSuite.AEAD_AES_128_GCM: {
			return 'AEAD_AES_128_GCM';
		}

		case FbsSrtpCryptoSuite.AES_CM_128_HMAC_SHA1_80: {
			return 'AES_CM_128_HMAC_SHA1_80';
		}

		case FbsSrtpCryptoSuite.AES_CM_128_HMAC_SHA1_32: {
			return 'AES_CM_128_HMAC_SHA1_32';
		}
	}
}

export function srtpCryptoSuiteToFbs(
	cryptoSuite: SrtpCryptoSuite
): FbsSrtpCryptoSuite {
	switch (cryptoSuite) {
		case 'AEAD_AES_256_GCM': {
			return FbsSrtpCryptoSuite.AEAD_AES_256_GCM;
		}

		case 'AEAD_AES_128_GCM': {
			return FbsSrtpCryptoSuite.AEAD_AES_128_GCM;
		}

		case 'AES_CM_128_HMAC_SHA1_80': {
			return FbsSrtpCryptoSuite.AES_CM_128_HMAC_SHA1_80;
		}

		case 'AES_CM_128_HMAC_SHA1_32': {
			return FbsSrtpCryptoSuite.AES_CM_128_HMAC_SHA1_32;
		}

		default: {
			throw new TypeError(`invalid SrtpCryptoSuite: ${cryptoSuite}`);
		}
	}
}

export function srtpParametersFromFbs(
	binary: FbsSrtpParameters
): SrtpParameters {
	return {
		cryptoSuite: srtpCryptoSuiteFromFbs(binary.cryptoSuite()),
		keyBase64: binary.keyBase64()!,
	};
}

export function srtpParametersToFbs(
	builder: flatbuffers.Builder,
	srtpParameters: SrtpParameters
): number {
	const keyBase64Offset = builder.createString(srtpParameters.keyBase64);

	return FbsSrtpParameters.createSrtpParameters(
		builder,
		srtpCryptoSuiteToFbs(srtpParameters.cryptoSuite),
		keyBase64Offset
	);
}

export function sctpStateFromFbs(fbsSctpState: FbsSctpState): SctpState {
	switch (fbsSctpState) {
		case FbsSctpState.NEW: {
			return 'new';
		}

		case FbsSctpState.CONNECTING: {
			return 'connecting';
		}

		case FbsSctpState.CONNECTED: {
			return 'connected';
		}

		case FbsSctpState.FAILED: {
			return 'failed';
		}

		case FbsSctpState.CLOSED: {
			return 'closed';
		}
	}
}

export function sctpZeroChecksumToFbs(
	sctpZeroChecksum: SctpZeroChecksum
): FbsSctpZeroChecksum {
	switch (sctpZeroChecksum) {
		case 'sctp-over-dtls': {
			return FbsSctpZeroChecksum.SCTP_OVER_DTLS;
		}

		case 'trusted-network': {
			return FbsSctpZeroChecksum.TRUSTED_NETWORK;
		}

		case 'none': {
			return FbsSctpZeroChecksum.NONE;
		}

		default: {
			throw new TypeError(`invalid sctpZeroChecksum: ${sctpZeroChecksum}`);
		}
	}
}

/**
 * @knipignore
 */
export function sctpParametersFromFbs(
	binary: FbsSctpParameters
): SctpParameters {
	return {
		port: binary.port(),
		maxSendMessageSize: binary.maxSendMessageSize(),
		maxReceiveMessageSize: binary.maxReceiveMessageSize(),
		sendBufferSize: binary.sendBufferSize(),
		perStreamSendQueueLimit: binary.perStreamSendQueueLimit(),
		maxReceiverWindowBufferSize: binary.maxReceiverWindowBufferSize(),
		isDataChannel: binary.isDataChannel(),
	};
}

/**
 * @knipignore
 */
export function sctpNegotiatedCapabilitiesFromFbs(
	binary: FbsSctpNegotiatedCapabilities
): SctpNegotiatedCapabilities {
	return {
		negotiatedMaxOutboundStreams: binary.negotiatedMaxOutboundStreams(),
		negotiatedMaxInboundStreams: binary.negotiatedMaxInboundStreams(),
	};
}

/**
 * @knipignore
 */
export function sctpStreamParametersFromFbs(
	parameters: FbsSctpStreamParameters
): SctpStreamParameters {
	return {
		streamId: parameters.streamId(),
		ordered: parameters.ordered()!,
		maxPacketLifeTime:
			parameters.maxPacketLifeTime() !== null
				? parameters.maxPacketLifeTime()!
				: undefined,
		maxRetransmits:
			parameters.maxRetransmits() !== null
				? parameters.maxRetransmits()!
				: undefined,
	};
}

export function sctpStreamParametersToFbs(
	builder: flatbuffers.Builder,
	parameters: SctpStreamParameters
): number {
	return FbsSctpStreamParameters.createSctpStreamParameters(
		builder,
		parameters.streamId,
		parameters.ordered!,
		typeof parameters.maxPacketLifeTime === 'number'
			? parameters.maxPacketLifeTime
			: null,
		typeof parameters.maxRetransmits === 'number'
			? parameters.maxRetransmits
			: null
	);
}

/**
 * @knipignore
 */
export function transportPortRangeToFbs(
	portRange: TransportPortRange = { min: 0, max: 0 }
): FbsTransportPortRangeT {
	return new FbsTransportPortRangeT(portRange.min, portRange.max);
}

/**
 * @knipignore
 */
export function transportSocketFlagsToFbs(
	flags: TransportSocketFlags = {}
): FbsTransportSocketFlagsT {
	return new FbsTransportSocketFlagsT(
		Boolean(flags.ipv6Only),
		Boolean(flags.udpReusePort)
	);
}

/**
 * @knipignore
 */
export function transportProtocolFromFbs(
	protocol: FbsTransportProtocol
): TransportProtocol {
	switch (protocol) {
		case FbsTransportProtocol.UDP: {
			return 'udp';
		}

		case FbsTransportProtocol.TCP: {
			return 'tcp';
		}
	}
}

export function transportProtocolToFbs(
	protocol: TransportProtocol
): FbsTransportProtocol {
	switch (protocol) {
		case 'udp': {
			return FbsTransportProtocol.UDP;
		}

		case 'tcp': {
			return FbsTransportProtocol.TCP;
		}
	}
}

export function transportListenInfoToFbs(
	listenInfo: TransportListenInfo
): FbsTransportListenInfoT {
	return new FbsTransportListenInfoT(
		transportProtocolToFbs(listenInfo.protocol),
		listenInfo.ip,
		listenInfo.announcedAddress,
		Boolean(listenInfo.exposeInternalIp),
		listenInfo.port,
		transportPortRangeToFbs(listenInfo.portRange),
		transportSocketFlagsToFbs(listenInfo.flags),
		listenInfo.sendBufferSize,
		listenInfo.recvBufferSize,
		listenInfo.tcpValidationTimeoutMs
	);
}

export function transportTupleFromFbs(
	binary: FbsTransportTuple
): TransportTuple {
	return {
		localAddress: binary.localAddress()!,
		localPort: binary.localPort(),
		remoteIp: binary.remoteIp() ?? undefined,
		remotePort: binary.remotePort() ?? undefined,
		protocol: transportProtocolFromFbs(binary.protocol()),
	};
}

export function workerDumpFromFbs(binary: FbsWorkerDump): WorkerDump {
	return {
		pid: binary.pid(),
		routerIds: vectorFromFbs(binary, 'routerIds'),
		webRtcServerIds: vectorFromFbs(binary, 'webRtcServerIds'),
		channelMessageHandlers: {
			channelRequestHandlers: vectorFromFbs(
				binary.channelMessageHandlers()!,
				'channelRequestHandlers'
			),
			channelNotificationHandlers: vectorFromFbs(
				binary.channelMessageHandlers()!,
				'channelNotificationHandlers'
			),
		},
	};
}

export function workerResourceUsageFromFbs(
	binary: FbsWorkerGetResourceUsageResponse
): WorkerResourceUsage {
	return {
		ru_utime: Number(binary.ruUtime()),
		ru_stime: Number(binary.ruStime()),
		ru_maxrss: Number(binary.ruMaxrss()),
		ru_ixrss: Number(binary.ruIxrss()),
		ru_idrss: Number(binary.ruIdrss()),
		ru_isrss: Number(binary.ruIsrss()),
		ru_minflt: Number(binary.ruMinflt()),
		ru_majflt: Number(binary.ruMajflt()),
		ru_nswap: Number(binary.ruNswap()),
		ru_inblock: Number(binary.ruInblock()),
		ru_oublock: Number(binary.ruOublock()),
		ru_msgsnd: Number(binary.ruMsgsnd()),
		ru_msgrcv: Number(binary.ruMsgrcv()),
		ru_nsignals: Number(binary.ruNsignals()),
		ru_nvcsw: Number(binary.ruNvcsw()),
		ru_nivcsw: Number(binary.ruNivcsw()),
	};
}

export function routerDumpFromFbs(binary: FbsRouterDump): RouterDump {
	return {
		id: binary.id()!,
		transportIds: vectorFromFbs(binary, 'transportIds'),
		rtpObserverIds: vectorFromFbs(binary, 'rtpObserverIds'),
		mapProducerIdConsumerIds: vectorFromFbs(
			binary,
			'mapProducerIdConsumerIds',
			(entry: FbsRouterProducerIdConsumerIdsEntry) => ({
				key: entry.producerId()!,
				values: vectorFromFbs<string>(entry, 'consumerIds'),
			})
		),
		mapConsumerIdProducerId: vectorFromFbs(
			binary,
			'mapConsumerIdProducerId',
			(entry: FbsRouterConsumerIdProducerIdEntry) => ({
				key: entry.consumerId()!,
				value: entry.producerId()!,
			})
		),
		mapProducerIdObserverIds: vectorFromFbs(
			binary,
			'mapProducerIdObserverIds',
			(entry: FbsRouterProducerIdObserverIdsEntry) => ({
				key: entry.producerId()!,
				values: vectorFromFbs<string>(entry, 'observerIds'),
			})
		),
		mapDataProducerIdDataConsumerIds: vectorFromFbs(
			binary,
			'mapDataProducerIdDataConsumerIds',
			(entry: FbsRouterDataProducerIdDataConsumerIdsEntry) => ({
				key: entry.dataProducerId()!,
				values: vectorFromFbs<string>(entry, 'dataConsumerIds'),
			})
		),
		mapDataConsumerIdDataProducerId: vectorFromFbs(
			binary,
			'mapDataConsumerIdDataProducerId',
			(entry: FbsRouterDataConsumerIdDataProducerIdEntry) => ({
				key: entry.dataConsumerId()!,
				value: entry.dataProducerId()!,
			})
		),
	};
}

export function webRtcServerDumpFromFbs(
	binary: FbsWebRtcServerDump
): WebRtcServerDump {
	return {
		id: binary.id()!,
		udpSockets: vectorFromFbs(
			binary,
			'udpSockets',
			(ipPort: FbsWebRtcServerIpPort) => ({
				ip: ipPort.ip()!,
				port: ipPort.port(),
			})
		),
		tcpServers: vectorFromFbs(
			binary,
			'tcpServers',
			(ipPort: FbsWebRtcServerIpPort) => ({
				ip: ipPort.ip()!,
				port: ipPort.port(),
			})
		),
		webRtcTransportIds: vectorFromFbs(binary, 'webRtcTransportIds'),
		localIceUsernameFragments: vectorFromFbs(
			binary,
			'localIceUsernameFragments',
			(fragment: FbsWebRtcServerIceUserNameFragment) => ({
				localIceUsernameFragment: fragment.localIceUsernameFragment()!,
				webRtcTransportId: fragment.webRtcTransportId()!,
			})
		),
	};
}

/**
 * @knipignore
 */
export function transportBaseDumpFromFbs(
	binary: FbsTransportBaseDump
): TransportBaseDump {
	const sctpParameters = binary.sctpParameters();
	const sctpState = binary.sctpState();
	const sctpNegotiatedCapabilities = binary.sctpNegotiatedCapabilities();
	const sctpListener = binary.sctpListener();

	return {
		id: binary.id()!,
		producerIds: vectorFromFbs<string>(binary, 'producerIds'),
		consumerIds: vectorFromFbs<string>(binary, 'consumerIds'),
		mapSsrcConsumerId: vectorFromFbs(
			binary,
			'mapSsrcConsumerId',
			(entry: FbsTransportSsrcConsumerEntry) => ({
				key: entry.ssrc(),
				value: entry.consumerId()!,
			})
		),
		mapRtxSsrcConsumerId: vectorFromFbs(
			binary,
			'mapRtxSsrcConsumerId',
			(entry: FbsTransportSsrcConsumerEntry) => ({
				key: entry.ssrc(),
				value: entry.consumerId()!,
			})
		),
		dataProducerIds: vectorFromFbs<string>(binary, 'dataProducerIds'),
		dataConsumerIds: vectorFromFbs<string>(binary, 'dataConsumerIds'),
		recvRtpExtensionMapping: rtpExtensionMappingFromFbs(
			binary.recvRtpExtensionMapping()!
		),
		rtpListener: rtpListenerDumpFromFbs(binary.rtpListener()!),
		maxSendMessageSize: binary.maxSendMessageSize(),
		maxReceiveMessageSize: binary.maxReceiveMessageSize(),
		sctpParameters: sctpParameters
			? sctpParametersFromFbs(sctpParameters)
			: undefined,
		sctpState: sctpState !== null ? sctpStateFromFbs(sctpState) : undefined,
		sctpNegotiatedCapabilities: sctpNegotiatedCapabilities
			? sctpNegotiatedCapabilitiesFromFbs(sctpNegotiatedCapabilities)
			: undefined,
		sctpListener: sctpListener
			? sctpListenerDumpFromFbs(sctpListener)
			: undefined,
		traceEventTypes: vectorFromFbs<TransportTraceEventType>(
			binary,
			'traceEventTypes',
			transportTraceEventTypeFromFbs
		),
	};
}

/**
 * @knipignore
 */
export function rtpListenerDumpFromFbs(
	binary: FbsRtpListenerDump
): RtpListenerDump {
	return {
		ssrcTable: vectorFromFbs(
			binary,
			'ssrcTable',
			(entry: FbsRtpListenerSsrcEntry) => ({
				key: entry.ssrc(),
				value: entry.producerId()!,
			})
		),
		midTable: vectorFromFbs(
			binary,
			'midTable',
			(entry: FbsRtpListenerMidEntry) => ({
				key: entry.mid()!,
				value: entry.producerId()!,
			})
		),
		ridTable: vectorFromFbs(
			binary,
			'ridTable',
			(entry: FbsRtpListenerRidEntry) => ({
				key: entry.rid()!,
				value: entry.producerId()!,
			})
		),
	};
}

/**
 * @knipignore
 */
export function sctpListenerDumpFromFbs(
	binary: FbsSctpListenerDump
): SctpListenerDump {
	return {
		streamIdTable: vectorFromFbs(
			binary,
			'streamIdTable',
			(entry: FbsSctpListenerStreamIdEntry) => ({
				key: entry.streamId(),
				value: entry.dataProducerId()!,
			})
		),
	};
}

export function transportTraceEventDataFromFbs(
	trace: FbsTransportTraceNotification
): TransportTraceEventData {
	switch (trace.type()) {
		case FbsTransportTraceEventType.BWE: {
			const direction =
				trace.direction() === FbsTransportTraceDirection.DIRECTION_IN
					? 'in'
					: 'out';

			const info = new FbsTransportBweTraceInfo();

			trace.info(info);

			return {
				type: 'bwe',
				timestamp: Number(trace.timestamp()),
				direction,
				info: {
					desiredBitrate: Number(info.desiredBitrate()),
					minBitrate: Number(info.minBitrate()),
					maxBitrate: Number(info.maxBitrate()),
					availableBitrate: Number(info.availableBitrate()),
				},
			};
		}

		case FbsTransportTraceEventType.PROBATION: {
			const info = new FbsTransportProbationTraceInfo();

			trace.info(info);

			return {
				type: 'probation',
				timestamp: Number(trace.timestamp()),
				direction:
					trace.direction() === FbsTransportTraceDirection.DIRECTION_IN
						? 'in'
						: 'out',
				info: rtpPacketDumpFromFbs(info.rtpPacket()!),
			};
		}
	}
}

/**
 * @knipignore
 */
export function transportTraceEventTypeFromFbs(
	eventType: FbsTransportTraceEventType
): TransportTraceEventType {
	switch (eventType) {
		case FbsTransportTraceEventType.PROBATION: {
			return 'probation';
		}

		case FbsTransportTraceEventType.BWE: {
			return 'bwe';
		}
	}
}

export function transportTraceEventTypeToFbs(
	eventType: TransportTraceEventType
): FbsTransportTraceEventType {
	switch (eventType) {
		case 'probation': {
			return FbsTransportTraceEventType.PROBATION;
		}

		case 'bwe': {
			return FbsTransportTraceEventType.BWE;
		}
	}
}

export function webRtcTransportDumpFromFbs(
	binary: FbsWebRtcTransportDump
): WebRtcTransportDump {
	const iceSelectedTuple = binary.iceSelectedTuple();

	return {
		...transportBaseDumpFromFbs(binary.base()!),
		iceRole: iceRoleFromFbs(binary.iceRole()),
		iceParameters: iceParametersFromFbs(binary.iceParameters()!),
		iceCandidates: vectorFromFbs<IceCandidate>(
			binary,
			'iceCandidates',
			iceCandidateFromFbs
		),
		iceState: iceStateFromFbs(binary.iceState()),
		iceSelectedTuple: iceSelectedTuple
			? transportTupleFromFbs(iceSelectedTuple)
			: undefined,
		dtlsParameters: dtlsParametersFromFbs(binary.dtlsParameters()!),
		dtlsState: dtlsStateFromFbs(binary.dtlsState()),
	};
}

export function plainTransportDumpFromFbs(
	binary: FbsPlainTransportDump
): PlainTransportDump {
	const rtcpTuple = binary.rtcpTuple();
	const srtpParameters = binary.srtpParameters();

	return {
		...transportBaseDumpFromFbs(binary.base()!),
		rtcpMux: binary.rtcpMux(),
		comedia: binary.comedia(),
		tuple: transportTupleFromFbs(binary.tuple()!),
		rtcpTuple: rtcpTuple ? transportTupleFromFbs(rtcpTuple) : undefined,
		srtpParameters: srtpParameters
			? srtpParametersFromFbs(srtpParameters)
			: undefined,
	};
}

export function pipeTransportDumpFromFbs(
	binary: FbsPipeTransportDump
): PipeTransportDump {
	const srtpParameters = binary.srtpParameters();

	return {
		...transportBaseDumpFromFbs(binary.base()!),
		tuple: transportTupleFromFbs(binary.tuple()!),
		rtx: binary.rtx(),
		srtpParameters: srtpParameters
			? srtpParametersFromFbs(srtpParameters)
			: undefined,
	};
}

export function directTransportDumpFromFbs(
	binary: FbsDirectTransportDump
): DirectTransportDump {
	return transportBaseDumpFromFbs(binary.base()!);
}

export function producerDumpFromFbs(data: FbsProducerDump): ProducerDump {
	return {
		id: data.id()!,
		kind: mediaKindFromFbs(data.kind()),
		type: producerTypeFromFbs(data.type()),
		rtpParameters: rtpParametersFromFbs(data.rtpParameters()!),
		rtpMapping: producerRtpMappingFromFbs(data.rtpMapping()!),
		rtpStreams: vectorFromFbs(data, 'rtpStreams', rtpStreamDumpFromFbs),
		traceEventTypes: vectorFromFbs<ProducerTraceEventType>(
			data,
			'traceEventTypes',
			producerTraceEventTypeFromFbs
		),
		paused: data.paused(),
	};
}

export function producerTypeFromFbs(type: FbsRtpParametersType): ProducerType {
	switch (type) {
		case FbsRtpParametersType.SIMPLE: {
			return 'simple';
		}

		case FbsRtpParametersType.SIMULCAST: {
			return 'simulcast';
		}

		case FbsRtpParametersType.SVC: {
			return 'svc';
		}

		default: {
			throw new TypeError(`invalid FbsRtpParametersType: ${type}`);
		}
	}
}

export function producerTypeToFbs(type: ProducerType): FbsRtpParametersType {
	switch (type) {
		case 'simple': {
			return FbsRtpParametersType.SIMPLE;
		}

		case 'simulcast': {
			return FbsRtpParametersType.SIMULCAST;
		}

		case 'svc': {
			return FbsRtpParametersType.SVC;
		}

		default: {
			throw new TypeError(`invalid ProducerType: ${type}`);
		}
	}
}

/**
 * @knipignore
 */
export function producerRtpMappingFromFbs(
	data: FbsProducerRtpMapping
): RtpCodecsEncodingsMapping {
	return {
		codecs: vectorFromFbs(
			data,
			'codecs',
			(codec: FbsProducerRtpCodecMapping) => ({
				payloadType: codec.payloadType(),
				mappedPayloadType: codec.mappedPayloadType(),
			})
		),
		encodings: vectorFromFbs(
			data,
			'encodings',
			(encoding: FbsProducerRtpEncodingMapping) => ({
				ssrc: encoding.ssrc() ?? undefined,
				rid: encoding.rid() || undefined,
				mappedSsrc: encoding.mappedSsrc(),
			})
		),
	};
}

export function producerRtpMappingToFbs(
	builder: flatbuffers.Builder,
	rtpMapping: RtpCodecsEncodingsMapping
): number {
	const codecs: number[] = [];

	for (const codec of rtpMapping.codecs) {
		codecs.push(
			FbsProducerRtpCodecMapping.createProducerRtpCodecMapping(
				builder,
				codec.payloadType,
				codec.mappedPayloadType
			)
		);
	}
	const codecsOffset = FbsProducerRtpMapping.createCodecsVector(
		builder,
		codecs
	);

	const encodings: number[] = [];

	for (const encoding of rtpMapping.encodings) {
		encodings.push(
			FbsProducerRtpEncodingMapping.createProducerRtpEncodingMapping(
				builder,
				builder.createString(encoding.rid),
				encoding.ssrc ?? null,
				encoding.mappedSsrc
			)
		);
	}

	const encodingsOffset = FbsProducerRtpMapping.createEncodingsVector(
		builder,
		encodings
	);

	return FbsProducerRtpMapping.createProducerRtpMapping(
		builder,
		codecsOffset,
		encodingsOffset
	);
}

export function producerScoreFromFbs(binary: FbsProducerScore): ProducerScore {
	return {
		encodingIdx: binary.encodingIdx(),
		ssrc: binary.ssrc(),
		rid: binary.rid() ?? undefined,
		score: binary.score(),
	};
}

export function producerVideoOrientationFromFbs(
	binary: FbsProducerVideoOrientationChangeNotification
): ProducerVideoOrientation {
	return {
		camera: binary.camera(),
		flip: binary.flip(),
		rotation: binary.rotation(),
	};
}

/**
 * @knipignore
 */
export function producerTraceEventTypeFromFbs(
	eventType: FbsProducerTraceEventType
): ProducerTraceEventType {
	switch (eventType) {
		case FbsProducerTraceEventType.KEYFRAME: {
			return 'keyframe';
		}

		case FbsProducerTraceEventType.FIR: {
			return 'fir';
		}

		case FbsProducerTraceEventType.NACK: {
			return 'nack';
		}

		case FbsProducerTraceEventType.PLI: {
			return 'pli';
		}

		case FbsProducerTraceEventType.RTP: {
			return 'rtp';
		}

		case FbsProducerTraceEventType.SR: {
			return 'sr';
		}

		default: {
			throw new TypeError(`invalid FbsProducerTraceEventType: ${eventType}`);
		}
	}
}

export function producerTraceEventTypeToFbs(
	eventType: ProducerTraceEventType
): FbsProducerTraceEventType {
	switch (eventType) {
		case 'keyframe': {
			return FbsProducerTraceEventType.KEYFRAME;
		}

		case 'fir': {
			return FbsProducerTraceEventType.FIR;
		}

		case 'nack': {
			return FbsProducerTraceEventType.NACK;
		}

		case 'pli': {
			return FbsProducerTraceEventType.PLI;
		}

		case 'rtp': {
			return FbsProducerTraceEventType.RTP;
		}

		case 'sr': {
			return FbsProducerTraceEventType.SR;
		}

		default: {
			throw new TypeError(`invalid ProducerTraceEventType: ${eventType}`);
		}
	}
}

/**
 * @knipignore
 */
export function producerTraceInfoFromFbs(
	trace: FbsProducerTraceNotification
): Record<string, unknown> | undefined {
	switch (trace.infoType()) {
		case FbsProducerTraceInfo.ProducerKeyFrameTraceInfo: {
			const info = new FbsProducerKeyFrameTraceInfo();

			trace.info(info);

			return {
				rtpPacket: rtpPacketDumpFromFbs(info.rtpPacket()!),
				isRtx: info.isRtx(),
			};
		}

		case FbsProducerTraceInfo.ProducerFirTraceInfo: {
			const info = new FbsProducerFirTraceInfo();

			trace.info(info);

			return { ssrc: info.ssrc() };
		}

		case FbsProducerTraceInfo.ProducerPliTraceInfo: {
			const info = new FbsProducerPliTraceInfo();

			trace.info(info);

			return { ssrc: info.ssrc() };
		}

		case FbsProducerTraceInfo.ProducerRtpTraceInfo: {
			const info = new FbsProducerRtpTraceInfo();

			trace.info(info);

			return {
				rtpPacket: rtpPacketDumpFromFbs(info.rtpPacket()!),
				isRtx: info.isRtx(),
			};
		}

		case FbsProducerTraceInfo.ProducerSrTraceInfo: {
			const info = new FbsProducerSrTraceInfo();

			trace.info(info);

			return {
				ssrc: info.ssrc(),
				ntpSec: info.ntpSec(),
				ntpFrac: info.ntpFrac(),
				rtpTs: info.rtpTs(),
				packetCount: info.packetCount(),
				octetCount: info.octetCount(),
			};
		}

		default: {
			return undefined;
		}
	}
}

export function producerTraceEventDataFromFbs(
	trace: FbsProducerTraceNotification
): ProducerTraceEventData {
	return {
		type: producerTraceEventTypeFromFbs(trace.type()),
		timestamp: Number(trace.timestamp()),
		direction:
			trace.direction() === FbsProducerTraceDirection.DIRECTION_IN
				? 'in'
				: 'out',
		info: producerTraceInfoFromFbs(trace),
	};
}

export function consumerDumpFromFbs(data: FbsConsumerDump): ConsumerDump {
	return {
		id: data.id()!,
		type: consumerTypeFromFbs(data.type()),
		producerId: data.producerId()!,
		kind: mediaKindFromFbs(data.kind()),
		rtpParameters: rtpParametersFromFbs(data.rtpParameters()!),
		consumableRtpEncodings: vectorFromFbs(
			data,
			'consumableRtpEncodings',
			rtpEncodingParametersFromFbs
		),
		supportedCodecPayloadTypes: vectorFromFbs(
			data,
			'supportedCodecPayloadTypes'
		),
		traceEventTypes: vectorFromFbs<ConsumerTraceEventType>(
			data,
			'traceEventTypes',
			consumerTraceEventTypeFromFbs
		),
		paused: data.paused(),
		producerPaused: data.producerPaused(),
		priority: data.priority(),
		rtpStreams: vectorFromFbs(data, 'rtpStreams', rtpStreamDumpFromFbs),
		preferredSpatialLayer: data.preferredSpatialLayer(),
		targetSpatialLayer: data.targetSpatialLayer(),
		currentSpatialLayer: data.currentSpatialLayer(),
		preferredTemporalLayer: data.preferredTemporalLayer(),
		targetTemporalLayer: data.targetTemporalLayer(),
		currentTemporalLayer: data.currentTemporalLayer(),
	};
}

/**
 * @knipignore
 */
export function consumerTypeFromFbs(type: FbsRtpParametersType): ConsumerType {
	switch (type) {
		case FbsRtpParametersType.SIMPLE: {
			return 'simple';
		}

		case FbsRtpParametersType.SIMULCAST: {
			return 'simulcast';
		}

		case FbsRtpParametersType.SVC: {
			return 'svc';
		}

		case FbsRtpParametersType.PIPE: {
			return 'pipe';
		}

		default: {
			throw new TypeError(`invalid FbsRtpParametersType: ${type}`);
		}
	}
}

export function consumerLayersFromFbs(data: FbsConsumerLayers): ConsumerLayers {
	return {
		spatialLayer: data.spatialLayer(),
		temporalLayer: data.temporalLayer() ?? undefined,
	};
}

export function consumerLayersToFbs(
	builder: flatbuffers.Builder,
	layers: ConsumerLayers
): number {
	return FbsConsumerLayers.createConsumerLayers(
		builder,
		layers.spatialLayer,
		layers.temporalLayer ?? null
	);
}

export function consumerScoreFromFbs(binary: FbsConsumerScore): ConsumerScore {
	return {
		score: binary.score(),
		producerScore: binary.producerScore(),
		producerScores: vectorFromFbs(binary, 'producerScores'),
	};
}

/**
 * @knipignore
 */
export function consumerTraceEventTypeFromFbs(
	traceType: FbsConsumerTraceEventType
): ConsumerTraceEventType {
	switch (traceType) {
		case FbsConsumerTraceEventType.KEYFRAME: {
			return 'keyframe';
		}

		case FbsConsumerTraceEventType.FIR: {
			return 'fir';
		}

		case FbsConsumerTraceEventType.NACK: {
			return 'nack';
		}

		case FbsConsumerTraceEventType.PLI: {
			return 'pli';
		}

		case FbsConsumerTraceEventType.RTP: {
			return 'rtp';
		}

		default: {
			throw new TypeError(`invalid FbsConsumerTraceEventType: ${traceType}`);
		}
	}
}

export function consumerTraceEventTypeToFbs(
	eventType: ConsumerTraceEventType
): FbsConsumerTraceEventType {
	switch (eventType) {
		case 'keyframe': {
			return FbsConsumerTraceEventType.KEYFRAME;
		}

		case 'fir': {
			return FbsConsumerTraceEventType.FIR;
		}

		case 'nack': {
			return FbsConsumerTraceEventType.NACK;
		}

		case 'pli': {
			return FbsConsumerTraceEventType.PLI;
		}

		case 'rtp': {
			return FbsConsumerTraceEventType.RTP;
		}

		default: {
			throw new TypeError(`invalid ConsumerTraceEventType: ${eventType}`);
		}
	}
}

/**
 * @knipignore
 */
export function consumerTraceInfoFromFbs(
	trace: FbsConsumerTraceNotification
): Record<string, unknown> | undefined {
	switch (trace.infoType()) {
		case FbsConsumerTraceInfo.ConsumerKeyFrameTraceInfo: {
			const info = new FbsConsumerKeyFrameTraceInfo();

			trace.info(info);

			return {
				rtpPacket: rtpPacketDumpFromFbs(info.rtpPacket()!),
				isRtx: info.isRtx(),
			};
		}

		case FbsConsumerTraceInfo.ConsumerFirTraceInfo: {
			const info = new FbsConsumerFirTraceInfo();

			trace.info(info);

			return { ssrc: info.ssrc() };
		}

		case FbsConsumerTraceInfo.ConsumerPliTraceInfo: {
			const info = new FbsConsumerPliTraceInfo();

			trace.info(info);

			return { ssrc: info.ssrc() };
		}

		case FbsConsumerTraceInfo.ConsumerRtpTraceInfo: {
			const info = new FbsConsumerRtpTraceInfo();

			trace.info(info);

			return {
				rtpPacket: rtpPacketDumpFromFbs(info.rtpPacket()!),
				isRtx: info.isRtx(),
			};
		}

		default: {
			return undefined;
		}
	}
}

export function consumerTraceEventDataFromFbs(
	trace: FbsConsumerTraceNotification
): ConsumerTraceEventData {
	return {
		type: consumerTraceEventTypeFromFbs(trace.type()),
		timestamp: Number(trace.timestamp()),
		direction:
			trace.direction() === FbsConsumerTraceDirection.DIRECTION_IN
				? 'in'
				: 'out',
		info: consumerTraceInfoFromFbs(trace),
	};
}

export function dataProducerDumpFromFbs(
	data: FbsDataProducerDump
): DataProducerDump {
	return {
		id: data.id()!,
		type: dataProducerTypeFromFbs(data.type()),
		sctpStreamParameters:
			data.sctpStreamParameters() !== null
				? sctpStreamParametersFromFbs(data.sctpStreamParameters()!)
				: undefined,
		label: data.label()!,
		protocol: data.protocol()!,
		paused: data.paused(),
	};
}

/**
 * @knipignore
 */
export function dataProducerTypeFromFbs(
	type: FbsDataProducerType
): DataProducerType {
	switch (type) {
		case FbsDataProducerType.SCTP: {
			return 'sctp';
		}

		case FbsDataProducerType.DIRECT: {
			return 'direct';
		}

		default: {
			throw new TypeError(`invalid FbsDataProducerType: ${type}`);
		}
	}
}

export function dataProducerTypeToFbs(
	type: DataProducerType
): FbsDataProducerType {
	switch (type) {
		case 'sctp': {
			return FbsDataProducerType.SCTP;
		}

		case 'direct': {
			return FbsDataProducerType.DIRECT;
		}

		default: {
			throw new TypeError(`invalid DataProducerType: ${type}`);
		}
	}
}

export function dataConsumerDumpFromFbs(
	data: FbsDataConsumerDump
): DataConsumerDump {
	return {
		id: data.id()!,
		dataProducerId: data.dataProducerId()!,
		type: dataConsumerTypeFromFbs(data.type()),
		sctpStreamParameters:
			data.sctpStreamParameters() !== null
				? sctpStreamParametersFromFbs(data.sctpStreamParameters()!)
				: undefined,
		label: data.label()!,
		protocol: data.protocol()!,
		bufferedAmount: data.bufferedAmount(),
		bufferedAmountLowThreshold: data.bufferedAmountLowThreshold(),
		paused: data.paused(),
		dataProducerPaused: data.dataProducerPaused(),
		subchannels: vectorFromFbs(data, 'subchannels'),
	};
}

/**
 * @knipignore
 */
export function dataConsumerTypeFromFbs(
	type: FbsDataConsumerType
): DataConsumerType {
	switch (type) {
		case FbsDataConsumerType.SCTP: {
			return 'sctp';
		}

		case FbsDataConsumerType.DIRECT: {
			return 'direct';
		}

		default: {
			throw new TypeError(`invalid FbsDataConsumerType: ${type}`);
		}
	}
}

export function dataConsumerTypeToFbs(
	type: DataConsumerType
): FbsDataConsumerType {
	switch (type) {
		case 'sctp': {
			return FbsDataConsumerType.SCTP;
		}

		case 'direct': {
			return FbsDataConsumerType.DIRECT;
		}

		default: {
			throw new TypeError(`invalid DataConsumerType: ${type}`);
		}
	}
}

/**
 * Parses every stats object in a `getStats()` response.
 *
 * @remarks
 * - `T` is the type of the stats objects that the caller expects in the
 *   response. It is not checked.
 */
export function statsFromFbs<T extends Stats>(
	binary: FbsStatsCollectorGetStatsResponse
): T[] {
	const stats: Stats[] = [];

	for (let i = 0; i < binary.statsLength(); ++i) {
		const item = binary.stats(i)!;
		const type = item.dataType();

		switch (type) {
			case FbsStatsCollectorStatsData.TransportStats: {
				const stat: FbsTransportStats = item.data(new FbsTransportStats());
				const availableOutgoingBitrate = stat.availableOutgoingBitrate();
				const availableIncomingBitrate = stat.availableIncomingBitrate();
				const iceRole = stat.iceRole();
				const iceState = stat.iceState();
				const dtlsState = stat.dtlsState();
				const sctpState = stat.sctpState();
				const transportStats: TransportStats = {
					id: stat.id()!,
					type: 'transport',
					timestamp: Number(stat.timestamp()),
					packetsReceived: Number(stat.packetsReceived()),
					packetsSent: Number(stat.packetsSent()),
					bytesReceived: Number(stat.bytesReceived()),
					bytesSent: Number(stat.bytesSent()),
					recvBitrate: Number(stat.recvBitrate()),
					sendBitrate: Number(stat.sendBitrate()),
					rtpBytesReceived: Number(stat.rtpBytesReceived()),
					rtpBytesSent: Number(stat.rtpBytesSent()),
					recvRtpBitrate: Number(stat.recvRtpBitrate()),
					sendRtpBitrate: Number(stat.sendRtpBitrate()),
					retransmittedRtpBytesReceived: Number(
						stat.retransmittedRtpBytesReceived()
					),
					retransmittedRtpBytesSent: Number(stat.retransmittedRtpBytesSent()),
					recvRetransmittedRtpBitrate: Number(
						stat.recvRetransmittedRtpBitrate()
					),
					sendRetransmittedRtpBitrate: Number(
						stat.sendRetransmittedRtpBitrate()
					),
					probationRtpBytesSent: Number(stat.probationRtpBytesSent()),
					sendProbationRtpBitrate: Number(stat.sendProbationRtpBitrate()),
					availableOutgoingBitrate:
						availableOutgoingBitrate === null
							? undefined
							: Number(availableOutgoingBitrate),
					availableIncomingBitrate:
						availableIncomingBitrate === null
							? undefined
							: Number(availableIncomingBitrate),
					roundTripTime: stat.roundTripTime() ?? undefined,
					iceRole: iceRole === null ? undefined : iceRoleFromFbs(iceRole),
					iceLocalUsernameFragment:
						stat.iceLocalUsernameFragment() ?? undefined,
					iceState: iceState === null ? undefined : iceStateFromFbs(iceState),
					selectedTupleId: stat.selectedTupleId() ?? undefined,
					selectedTupleChanges: stat.selectedTupleChanges() ?? undefined,
					dtlsState:
						dtlsState === null ? undefined : dtlsStateFromFbs(dtlsState),
					dtlsRole:
						(stat.dtlsRole() as TransportStats['dtlsRole'] | null) ?? undefined,
					tlsVersion:
						(stat.tlsVersion() as TransportStats['tlsVersion'] | null) ??
						undefined,
					dtlsCipher: stat.dtlsCipher() ?? undefined,
					tlsGroup: stat.tlsGroup() ?? undefined,
					localCertificateId: stat.localCertificateId() ?? undefined,
					remoteCertificateId: stat.remoteCertificateId() ?? undefined,
					srtpCipher:
						(stat.srtpCipher() as TransportStats['srtpCipher'] | null) ??
						undefined,
					sctpState:
						sctpState === null ? undefined : sctpStateFromFbs(sctpState),
				};

				stats.push(transportStats);

				break;
			}

			case FbsStatsCollectorStatsData.TransportTupleStats: {
				const stat: FbsTransportTupleStats = item.data(
					new FbsTransportTupleStats()
				);
				const tupleStats: TupleStats = {
					id: stat.id()!,
					type: 'tuple',
					timestamp: Number(stat.timestamp()),
					transportId: stat.transportId()!,
					localAddress: stat.localAddress()!,
					localPort: stat.localPort(),
					remoteIp: stat.remoteIp()!,
					remotePort: stat.remotePort(),
					protocol: transportProtocolFromFbs(stat.protocol()),
					rtcp: stat.rtcp() ?? undefined,
				};

				stats.push(tupleStats);

				break;
			}

			case FbsStatsCollectorStatsData.DtlsCertificateStats: {
				const stat: FbsDtlsCertificateStats = item.data(
					new FbsDtlsCertificateStats()
				);
				const certificateStats: CertificateStats = {
					id: stat.id()!,
					type: 'certificate',
					timestamp: Number(stat.timestamp()),
					fingerprint: stat.fingerprint()!,
					fingerprintAlgorithm: dtlsFingerprintAlgorithmFromFbs(
						stat.fingerprintAlgorithm()
					),
					base64Certificate: stat.base64Certificate()!,
				};

				stats.push(certificateStats);

				break;
			}

			case FbsStatsCollectorStatsData.SctpTransportStats: {
				const stat: FbsSctpTransportStats = item.data(
					new FbsSctpTransportStats()
				);
				const sctpTransportStats: SctpTransportStats = {
					id: stat.id()!,
					type: 'sctp-transport',
					timestamp: Number(stat.timestamp()),
					transportId: stat.transportId()!,
					state: sctpStateFromFbs(stat.state()),
					smoothedRoundTripTime: stat.smoothedRoundTripTime() ?? undefined,
					congestionWindow: Number(stat.congestionWindow()),
					receiverWindow: stat.receiverWindow(),
					mtu: stat.mtu(),
					unackData: Number(stat.unackData()),
					packetsSent: Number(stat.packetsSent()),
					packetsReceived: Number(stat.packetsReceived()),
					messagesSent: Number(stat.messagesSent()),
					messagesReceived: Number(stat.messagesReceived()),
					retransmittedPacketsSent: Number(stat.retransmittedPacketsSent()),
					retransmittedBytesSent: Number(stat.retransmittedBytesSent()),
				};

				stats.push(sctpTransportStats);

				break;
			}

			case FbsStatsCollectorStatsData.InboundRtpStats: {
				const stat: FbsInboundRtpStats = item.data(new FbsInboundRtpStats());
				let recvBitrateByLayer: Record<string, number> | undefined;

				if (stat.recvBitrateByLayerLength() > 0) {
					recvBitrateByLayer = {};

					for (let j = 0; j < stat.recvBitrateByLayerLength(); ++j) {
						const entry = stat.recvBitrateByLayer(j)!;

						recvBitrateByLayer[entry.layer()!] = Number(entry.bitrate());
					}
				}

				const inboundRtpStats: InboundRtpStats = {
					id: stat.id()!,
					type: 'inbound-rtp',
					timestamp: Number(stat.timestamp()),
					ssrc: stat.ssrc(),
					kind: mediaKindFromFbs(stat.kind()),
					transportId: stat.transportId()!,
					codecId: stat.codecId()!,
					remoteId: stat.remoteId() ?? undefined,
					mid: stat.mid() ?? undefined,
					rid: stat.rid() ?? undefined,
					rtxSsrc: stat.rtxSsrc() ?? undefined,
					packetsReceived: Number(stat.packetsReceived()),
					bytesReceived: Number(stat.bytesReceived()),
					headerBytesReceived: Number(stat.headerBytesReceived()),
					packetsLost: Number(stat.packetsLost()),
					fractionLost: stat.fractionLost(),
					jitter: stat.jitter(),
					packetsDiscarded: Number(stat.packetsDiscarded()),
					packetsFailedDecryption: Number(stat.packetsFailedDecryption()),
					retransmittedPacketsReceived: toOptionalNumber(
						stat.retransmittedPacketsReceived()
					),
					retransmittedBytesReceived: toOptionalNumber(
						stat.retransmittedBytesReceived()
					),
					packetsRepaired: Number(stat.packetsRepaired()),
					nackCount: Number(stat.nackCount()),
					pliCount: Number(stat.pliCount()),
					firCount: Number(stat.firCount()),
					lastPacketReceivedTimestamp: toOptionalNumber(
						stat.lastPacketReceivedTimestamp()
					),
					voiceActivityFlag: stat.voiceActivityFlag() ?? undefined,
					score: stat.score(),
					recvBitrate: Number(stat.recvBitrate()),
					recvBitrateByLayer,
				};

				stats.push(inboundRtpStats);

				break;
			}

			case FbsStatsCollectorStatsData.RemoteOutboundRtpStats: {
				const stat: FbsRemoteOutboundRtpStats = item.data(
					new FbsRemoteOutboundRtpStats()
				);
				const remoteOutboundRtpStats: RemoteOutboundRtpStats = {
					id: stat.id()!,
					type: 'remote-outbound-rtp',
					timestamp: Number(stat.timestamp()),
					ssrc: stat.ssrc(),
					kind: mediaKindFromFbs(stat.kind()),
					transportId: stat.transportId()!,
					codecId: stat.codecId()!,
					localId: stat.localId()!,
					packetsSent: Number(stat.packetsSent()),
					bytesSent: Number(stat.bytesSent()),
					remoteTimestamp: toOptionalNumber(stat.remoteTimestamp()),
					reportsSent: Number(stat.reportsSent()),
					roundTripTime: stat.roundTripTime() ?? undefined,
					totalRoundTripTime: stat.totalRoundTripTime() ?? undefined,
					roundTripTimeMeasurements: toOptionalNumber(
						stat.roundTripTimeMeasurements()
					),
				};

				stats.push(remoteOutboundRtpStats);

				break;
			}

			case FbsStatsCollectorStatsData.OutboundRtpStats: {
				const stat: FbsOutboundRtpStats = item.data(new FbsOutboundRtpStats());
				const outboundRtpStats: OutboundRtpStats = {
					id: stat.id()!,
					type: 'outbound-rtp',
					timestamp: Number(stat.timestamp()),
					ssrc: stat.ssrc(),
					kind: mediaKindFromFbs(stat.kind()),
					transportId: stat.transportId()!,
					codecId: stat.codecId()!,
					remoteId: stat.remoteId() ?? undefined,
					mid: stat.mid() ?? undefined,
					rid: stat.rid() ?? undefined,
					rtxSsrc: stat.rtxSsrc() ?? undefined,
					active: stat.active(),
					scalabilityMode: stat.scalabilityMode() ?? undefined,
					lastPacketSentTimestamp: toOptionalNumber(
						stat.lastPacketSentTimestamp()
					),
					voiceActivityFlag: stat.voiceActivityFlag() ?? undefined,
					packetsSent: Number(stat.packetsSent()),
					bytesSent: Number(stat.bytesSent()),
					headerBytesSent: Number(stat.headerBytesSent()),
					retransmittedPacketsSent: Number(stat.retransmittedPacketsSent()),
					retransmittedBytesSent: Number(stat.retransmittedBytesSent()),
					packetsDiscardedOnSend: Number(stat.packetsDiscardedOnSend()),
					bytesDiscardedOnSend: Number(stat.bytesDiscardedOnSend()),
					nackCount: Number(stat.nackCount()),
					pliCount: Number(stat.pliCount()),
					firCount: Number(stat.firCount()),
					score: stat.score(),
					sendBitrate: Number(stat.sendBitrate()),
				};

				stats.push(outboundRtpStats);

				break;
			}

			case FbsStatsCollectorStatsData.RemoteInboundRtpStats: {
				const stat: FbsRemoteInboundRtpStats = item.data(
					new FbsRemoteInboundRtpStats()
				);
				const remoteInboundRtpStats: RemoteInboundRtpStats = {
					id: stat.id()!,
					type: 'remote-inbound-rtp',
					timestamp: Number(stat.timestamp()),
					ssrc: stat.ssrc(),
					kind: mediaKindFromFbs(stat.kind()),
					transportId: stat.transportId()!,
					codecId: stat.codecId()!,
					localId: stat.localId()!,
					packetsReceived: Number(stat.packetsReceived()),
					packetsLost: Number(stat.packetsLost()),
					fractionLost: stat.fractionLost(),
					reportsReceived: Number(stat.reportsReceived()),
					jitter: stat.jitter(),
					roundTripTime: stat.roundTripTime() ?? undefined,
					totalRoundTripTime: stat.totalRoundTripTime() ?? undefined,
					roundTripTimeMeasurements: toOptionalNumber(
						stat.roundTripTimeMeasurements()
					),
				};

				stats.push(remoteInboundRtpStats);

				break;
			}

			case FbsStatsCollectorStatsData.CodecStats: {
				const stat: FbsCodecStats = item.data(new FbsCodecStats());
				const codecStats: CodecStats = {
					id: stat.id()!,
					type: 'codec',
					timestamp: Number(stat.timestamp()),
					transportId: stat.transportId()!,
					payloadType: stat.payloadType(),
					mimeType: stat.mimeType()!,
					clockRate: stat.clockRate(),
					channels: stat.channels() ?? undefined,
					sdpFmtpLine: stat.sdpFmtpLine() ?? undefined,
				};

				stats.push(codecStats);

				break;
			}

			case FbsStatsCollectorStatsData.DataProducerStats: {
				const stat: FbsDataProducerStats = item.data(
					new FbsDataProducerStats()
				);
				const sctpStreamId = stat.sctpStreamId();
				const sctpState = stat.sctpState();
				const dataProducerStats: DataProducerStats = {
					id: stat.id()!,
					type: 'data-producer',
					timestamp: Number(stat.timestamp()),
					label: stat.label()!,
					protocol: stat.protocol()!,
					sctpStreamId: sctpStreamId ?? undefined,
					sctpState:
						sctpState != null ? sctpStateFromFbs(sctpState) : undefined,
					messagesReceived: Number(stat.messagesReceived()),
					bytesReceived: Number(stat.bytesReceived()),
				};

				stats.push(dataProducerStats);

				break;
			}

			case FbsStatsCollectorStatsData.DataConsumerStats: {
				const stat: FbsDataConsumerStats = item.data(
					new FbsDataConsumerStats()
				);
				const sctpStreamId = stat.sctpStreamId();
				const sctpState = stat.sctpState();
				const dataConsumerStats: DataConsumerStats = {
					id: stat.id()!,
					type: 'data-consumer',
					timestamp: Number(stat.timestamp()),
					label: stat.label()!,
					protocol: stat.protocol()!,
					sctpStreamId: sctpStreamId ?? undefined,
					sctpState:
						sctpState != null ? sctpStateFromFbs(sctpState) : undefined,
					messagesSent: Number(stat.messagesSent()),
					bytesSent: Number(stat.bytesSent()),
					bufferedAmount: stat.bufferedAmount(),
				};

				stats.push(dataConsumerStats);

				break;
			}

			default: {
				throw new TypeError(`unknown stats type [type:${type}]`);
			}
		}
	}

	for (const stat of stats) {
		removeNullishKeys(stat);
	}

	return stats as T[];
}

/**
 * Parse flatbuffers vector into an array of the given T.
 */
export function vectorFromFbs<T>(
	// eslint-disable-next-line @typescript-eslint/no-explicit-any
	binary: any,
	methodName: string,
	// eslint-disable-next-line @typescript-eslint/no-explicit-any
	parseFn?: (binary2: any) => T
): T[] {
	const array: T[] = [];

	for (let i = 0; i < binary[`${methodName}Length`](); ++i) {
		if (parseFn) {
			array.push(parseFn(binary[methodName](i)));
		} else {
			array.push(binary[methodName](i) as T);
		}
	}

	return array;
}

/**
 * Removes, at any depth, every key whose value is `null` or `undefined`, since
 * a stats object has no key for a field that is not present.
 *
 * @remarks
 * - The FlatBuffers getters of an optional field return `null` when the field
 *   is not present, and future versions will return `undefined`, so both are
 *   removed.
 * - Items of an array are not removed even if they are `null` or `undefined`,
 *   since that would change the position of the following ones.
 */
function removeNullishKeys(object: object): void {
	for (const [key, value] of Object.entries(object)) {
		if (value === null || value === undefined) {
			delete (object as Record<string, unknown>)[key];
		} else if (Array.isArray(value)) {
			for (const item of value) {
				if (typeof item === 'object' && item !== null) {
					removeNullishKeys(item as object);
				}
			}
		} else if (typeof value === 'object') {
			removeNullishKeys(value as object);
		}
	}
}

/**
 * Converts an optional numeric field of FlatBuffers into a number, or into
 * `undefined` if the field is not present.
 */
function toOptionalNumber(value: bigint | number | null): number | undefined {
	return value != null ? Number(value) : undefined;
}

export function consumerRtpMappingToFbs(
	builder: flatbuffers.Builder,
	consumerRtpMapping: ConsumerRtpMapping
): number {
	const codecs: number[] = [];

	for (const m of consumerRtpMapping.codecs) {
		codecs.push(
			FbsConsumerCodecMapping.createConsumerCodecMapping(
				builder,
				m.producerPayloadType,
				m.consumerPayloadType
			)
		);
	}

	const codecsOffset = FbsConsumerRtpMapping.createCodecsVector(
		builder,
		codecs
	);

	const headerExtensions: number[] = [];

	for (const m of consumerRtpMapping.headerExtensions) {
		headerExtensions.push(
			FbsConsumerHeaderExtensionMapping.createConsumerHeaderExtensionMapping(
				builder,
				m.producerExtId,
				m.consumerExtId
			)
		);
	}

	const headerExtensionsOffset =
		FbsConsumerRtpMapping.createHeaderExtensionsVector(
			builder,
			headerExtensions
		);

	return FbsConsumerRtpMapping.createConsumerRtpMapping(
		builder,
		codecsOffset,
		headerExtensionsOffset
	);
}
