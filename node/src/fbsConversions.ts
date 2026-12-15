import type * as flatbuffers from 'flatbuffers';
import type {
	RtpStreamDump,
	RtpStreamParametersDump,
	RtxStreamDump,
	RtxStreamParameters,
} from './ConsumerTypes';
import type { DirectTransportDump } from './DirectTransportTypes';
import type { RtpCodecsEncodingsMapping } from './ortc';
import type {
	ProducerType,
	ProducerScore,
	ProducerTraceEventType,
	ProducerTraceEventData,
} from './ProducerTypes';
import type { PipeTransportDump } from './PipeTransportTypes';
import type { PlainTransportDump } from './PlainTransportTypes';
import type { RouterDump } from './RouterTypes';
import type {
	MediaKind,
	RtpParameters,
	RtpCodecParameters,
	RtcpFeedback,
	RtpEncodingParameters,
	RtpHeaderExtensionUri,
	RtpHeaderExtensionParameters,
	RtcpParameters,
} from './rtpParametersTypes';
import type {
	SctpStreamParameters,
	SctpParameters,
	SctpNegotiatedCapabilities,
} from './sctpParametersTypes';
import type { SrtpParameters, SrtpCryptoSuite } from './srtpParametersTypes';
import type {
	Stats,
	CertificateStats,
	SctpTransportStats,
	InboundRtpStats,
	RemoteOutboundRtpStats,
	OutboundRtpStats,
	RemoteInboundRtpStats,
	CodecStats,
	DataProducerStats,
	DataConsumerStats,
} from './statsTypes';
import type {
	TransportListenInfo,
	TransportProtocol,
	TransportPortRange,
	TransportSocketFlags,
	TransportTuple,
	SctpState,
	SctpZeroChecksum,
	RecvRtpHeaderExtensions,
	RtpListenerDump,
	SctpListenerDump,
	BaseTransportDump,
	TransportTraceEventType,
	TransportTraceEventData,
} from './TransportTypes';
import type {
	IceRole,
	IceParameters,
	IceCandidate,
	DtlsParameters,
	FingerprintAlgorithm,
	DtlsFingerprint,
	IceState,
	IceCandidateType,
	IceCandidateTcpType,
	DtlsRole,
	DtlsState,
	WebRtcTransportDump,
} from './WebRtcTransportTypes';
import type {
	IpPort,
	IceUserNameFragment,
	WebRtcServerDump,
} from './WebRtcServerTypes';
import type { WorkerDump, WorkerResourceUsage } from './WorkerTypes';
import { CertificateStats as FbsCertificateStats } from './fbs/rtc/certificate-stats';
import { DataConsumerStats as FbsDataConsumerStats } from './fbs/rtc/data-consumer-stats';
import { DataProducerStats as FbsDataProducerStats } from './fbs/rtc/data-producer-stats';
import type { DirectTransportDump as FbsDirectTransportDump } from './fbs/rtc/direct-transport-dump';
import { DtlsFingerprint as FbsDtlsFingerprint } from './fbs/rtc/dtls-fingerprint';
import { DtlsParameters as FbsDtlsParameters } from './fbs/rtc/dtls-parameters';
import { DtlsRole as FbsDtlsRole } from './fbs/rtc/dtls-role';
import { DtlsState as FbsDtlsState } from './fbs/rtc/dtls-state';
import { FingerprintAlgorithm as FbsFingerprintAlgorithm } from './fbs/rtc/fingerprint-algorithm';
import { IceCandidate as FbsIceCandidate } from './fbs/rtc/ice/ice-candidate';
import { IceCandidateTcpType as FbsIceCandidateTcpType } from './fbs/rtc/ice/ice-candidate-tcp-type';
import { IceCandidateType as FbsIceCandidateType } from './fbs/rtc/ice/ice-candidate-type';
import { IceParameters as FbsIceParameters } from './fbs/rtc/ice/ice-parameters';
import { IceRole as FbsIceRole } from './fbs/rtc/ice/ice-role';
import { IceState as FbsIceState } from './fbs/rtc/ice/ice-state';
import type { PipeTransportDump as FbsPipeTransportDump } from './fbs/rtc/pipe-transport-dump';
import type { PlainTransportDump as FbsPlainTransportDump } from './fbs/rtc/plain-transport-dump';
import { ProducerRtpCodecMapping as FbsProducerRtpCodecMapping } from './fbs/rtc/producer-rtp-codec-mapping';
import { ProducerRtpEncodingMapping as FbsProducerRtpEncodingMapping } from './fbs/rtc/producer-rtp-encoding-mapping';
import { ProducerRtpMapping as FbsProducerRtpMapping } from './fbs/rtc/producer-rtp-mapping';
import { ProducerScore as FbsProducerScore } from './fbs/rtc/producer-score';
import { ProducerTraceDirection as FbsProducerTraceDirection } from './fbs/rtc/producer-trace-direction';
import { ProducerTraceEventType as FbsProducerTraceEventType } from './fbs/rtc/producer-trace-event-type';
import { unionToProducerTraceInfo as fbsUnionToProducerTraceInfo } from './fbs/rtc/producer-trace-info';
import { ProducerTraceNotification as FbsProducerTraceNotification } from './fbs/rtc/producer-trace-notification';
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
import { CodecStats as FbsCodecStats } from './fbs/rtc/rtp/codec-stats';
import { InboundRtpStats as FbsInboundRtpStats } from './fbs/rtc/rtp/inbound-rtp-stats';
import { MediaKind as FbsMediaKind } from './fbs/rtc/rtp/media-kind';
import { OutboundRtpStats as FbsOutboundRtpStats } from './fbs/rtc/rtp/outbound-rtp-stats';
import { ParametersDouble as FbsParametersDouble } from './fbs/rtc/rtp/parameters-double';
import { ParametersEntry as FbsParametersEntry } from './fbs/rtc/rtp/parameters-entry';
import { ParametersInteger as FbsParametersInteger } from './fbs/rtc/rtp/parameters-integer';
import { ParametersString as FbsParametersString } from './fbs/rtc/rtp/parameters-string';
import { ParametersValue as FbsParametersValue } from './fbs/rtc/rtp/parameters-value';
import { RemoteInboundRtpStats as FbsRemoteInboundRtpStats } from './fbs/rtc/rtp/remote-inbound-rtp-stats';
import { RemoteOutboundRtpStats as FbsRemoteOutboundRtpStats } from './fbs/rtc/rtp/remote-outbound-rtp-stats';
import { RtcpFeedback as FbsRtcpFeedback } from './fbs/rtc/rtp/rtcp-feedback';
import { RtcpParameters as FbsRtcpParameters } from './fbs/rtc/rtp/rtcp-parameters';
import { RtpCodecParameters as FbsRtpCodecParameters } from './fbs/rtc/rtp/rtp-codec-parameters';
import { RtpEncodingParameters as FbsRtpEncodingParameters } from './fbs/rtc/rtp/rtp-encoding-parameters';
import { RtpHeaderExtensionParameters as FbsRtpHeaderExtensionParameters } from './fbs/rtc/rtp/rtp-header-extension-parameters';
import { RtpHeaderExtensionUriType as FbsRtpHeaderExtensionUriType } from './fbs/rtc/rtp/rtp-header-extension-uri-type';
import { RtpParameters as FbsRtpParameters } from './fbs/rtc/rtp/rtp-parameters';
import { RtpParametersType as FbsRtpParametersType } from './fbs/rtc/rtp/rtp-parameters-type';
import { RtpRtxParameters as FbsRtpRtxParameters } from './fbs/rtc/rtp/rtp-rtx-parameters';
import { RtpStreamParams as FbsRtpStreamParams } from './fbs/rtc/rtp/rtp-stream-params';
import { RtpStreamRecvDump as FbsRtpStreamRecvDump } from './fbs/rtc/rtp/rtp-stream-recv-dump';
import { RtpStreamSendDump as FbsRtpStreamSendDump } from './fbs/rtc/rtp/rtp-stream-send-dump';
import { RtxStreamRecvDump as FbsRtxStreamRecvDump } from './fbs/rtc/rtp/rtx-stream-recv-dump';
import { RtxStreamRecvParams as FbsRtxStreamRecvParams } from './fbs/rtc/rtp/rtx-stream-recv-params';
import type { SctpNegotiatedCapabilities as FbsSctpNegotiatedCapabilities } from './fbs/rtc/sctp/sctp-negotiated-capabilities';
import { SctpParameters as FbsSctpParameters } from './fbs/rtc/sctp/sctp-parameters';
import { SctpState as FbsSctpState } from './fbs/rtc/sctp/sctp-state';
import { SctpStreamParameters as FbsSctpStreamParameters } from './fbs/rtc/sctp/sctp-stream-parameters';
import { SctpZeroChecksum as FbsSctpZeroChecksum } from './fbs/rtc/sctp/sctp-zero-checksum';
import type { SctpListenerDump as FbsSctpListenerDump } from './fbs/rtc/sctp-listener-dump';
import type { SctpListenerStreamIdEntry as FbsSctpListenerStreamIdEntry } from './fbs/rtc/sctp-listener-stream-id-entry';
import { SctpTransportStats as FbsSctpTransportStats } from './fbs/rtc/sctp-transport-stats';
import { SrtpCryptoSuite as FbsSrtpCryptoSuite } from './fbs/rtc/srtp-crypto-suite';
import { SrtpParameters as FbsSrtpParameters } from './fbs/rtc/srtp-parameters';
import { StatsCollectorGetStatsResponse as FbsStatsCollectorGetStatsResponse } from './fbs/rtc/stats-collector-get-stats-response';
import { StatsCollectorStatsData as FbsStatsCollectorStatsData } from './fbs/rtc/stats-collector-stats-data';
import type { TransportBaseDump as FbsTransportBaseDump } from './fbs/rtc/transport-base-dump';
import { TransportBweTraceInfo as FbsTransportBweTraceInfo } from './fbs/rtc/transport-bwe-trace-info';
import { TransportListenInfoT as FbsTransportListenInfoT } from './fbs/rtc/transport-listen-info';
import { TransportPortRangeT as FbsTransportPortRangeT } from './fbs/rtc/transport-port-range';
import { TransportProbationTraceInfo as FbsTransportProbationTraceInfo } from './fbs/rtc/transport-probation-trace-info';
import { TransportProtocol as FbsTransportProtocol } from './fbs/rtc/transport-protocol';
import { TransportRecvRtpHeaderExtensions as FbsTransportRecvRtpHeaderExtensions } from './fbs/rtc/transport-recv-rtp-header-extensions';
import { TransportSocketFlagsT as FbsTransportSocketFlagsT } from './fbs/rtc/transport-socket-flags';
import type { TransportSsrcConsumerEntry as FbsTransportSsrcConsumerEntry } from './fbs/rtc/transport-ssrc-consumer-entry';
import { TransportTraceDirection as FbsTransportTraceDirection } from './fbs/rtc/transport-trace-direction';
import { TransportTraceEventType as FbsTransportTraceEventType } from './fbs/rtc/transport-trace-event-type';
import { TransportTraceNotification as FbsTransportTraceNotification } from './fbs/rtc/transport-trace-notification';
import { TransportTuple as FbsTransportTuple } from './fbs/rtc/transport-tuple';
import type { WebRtcServerDump as FbsWebRtcServerDump } from './fbs/rtc/web-rtc-server-dump';
import type { WebRtcServerIceUserNameFragment as FbsWebRtcServerIceUserNameFragment } from './fbs/rtc/web-rtc-server-ice-user-name-fragment';
import type { WebRtcServerIpPort as FbsWebRtcServerIpPort } from './fbs/rtc/web-rtc-server-ip-port';
import type { WebRtcTransportDump as FbsWebRtcTransportDump } from './fbs/rtc/web-rtc-transport-dump';
import type { WorkerDump as FbsWorkerDump } from './fbs/worker-dump';
import type { WorkerGetResourceUsageResponse as FbsWorkerGetResourceUsageResponse } from './fbs/worker-get-resource-usage-response';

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

export function workerDumpFromFbs(binary: FbsWorkerDump): WorkerDump {
	return {
		pid: binary.pid(),
		webRtcServerIds: vectorFromFbs(binary, 'webRtcServerIds'),
		routerIds: vectorFromFbs(binary, 'routerIds'),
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
	const ru = binary.unpack();

	return {
		ru_utime: Number(ru.ruUtime),
		ru_stime: Number(ru.ruStime),
		ru_maxrss: Number(ru.ruMaxrss),
		ru_ixrss: Number(ru.ruIxrss),
		ru_idrss: Number(ru.ruIdrss),
		ru_isrss: Number(ru.ruIsrss),
		ru_minflt: Number(ru.ruMinflt),
		ru_majflt: Number(ru.ruMajflt),
		ru_nswap: Number(ru.ruNswap),
		ru_inblock: Number(ru.ruInblock),
		ru_oublock: Number(ru.ruOublock),
		ru_msgsnd: Number(ru.ruMsgsnd),
		ru_msgrcv: Number(ru.ruMsgrcv),
		ru_nsignals: Number(ru.ruNsignals),
		ru_nvcsw: Number(ru.ruNvcsw),
		ru_nivcsw: Number(ru.ruNivcsw),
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
		udpSockets: vectorFromFbs(binary, 'udpSockets', webRtcServerIpPortFromFbs),
		tcpServers: vectorFromFbs(binary, 'tcpServers', webRtcServerIpPortFromFbs),
		webRtcTransportIds: vectorFromFbs(binary, 'webRtcTransportIds'),
		localIceUsernameFragments: vectorFromFbs(
			binary,
			'localIceUsernameFragments',
			webRtcServerIceUserNameFragmentFromFbs
		),
	};
}

/**
 * @knipignore
 */
export function webRtcServerIpPortFromFbs(
	binary: FbsWebRtcServerIpPort
): IpPort {
	return {
		ip: binary.ip()!,
		port: binary.port(),
	};
}

/**
 * @knipignore
 */
export function webRtcServerIceUserNameFragmentFromFbs(
	binary: FbsWebRtcServerIceUserNameFragment
): IceUserNameFragment {
	return {
		localIceUsernameFragment: binary.localIceUsernameFragment()!,
		webRtcTransportId: binary.webRtcTransportId()!,
	};
}

/**
 * @knipignore
 */
export function transportBaseDumpFromFbs(
	binary: FbsTransportBaseDump
): BaseTransportDump {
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
		recvRtpHeaderExtensions: recvRtpHeaderExtensionsFromFbs(
			binary.recvRtpHeaderExtensions()!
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
			? tupleFromFbs(iceSelectedTuple)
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
		tuple: tupleFromFbs(binary.tuple()!),
		rtcpTuple: rtcpTuple ? tupleFromFbs(rtcpTuple) : undefined,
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
		tuple: tupleFromFbs(binary.tuple()!),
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

/**
 * @knipignore
 */
export function cryptoSuiteFromFbs(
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

export function cryptoSuiteToFbs(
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
		cryptoSuite: cryptoSuiteFromFbs(binary.cryptoSuite()),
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
		cryptoSuiteToFbs(srtpParameters.cryptoSuite),
		keyBase64Offset
	);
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

export function rtpStreamRecvFromFbs(
	data: FbsRtpStreamRecvDump
): RtpStreamDump {
	const base = data.base()!;
	const params = rtpStreamParametersFromFbs(base.params()!);

	let rtxStream: RtxStreamDump | undefined;

	if (data.rtxStream()) {
		rtxStream = rtxStreamFromFbs(data.rtxStream()!);
	}

	return {
		params,
		score: base.score(),
		rtxStream,
	};
}

export function rtpStreamSendFromFbs(
	data: FbsRtpStreamSendDump
): RtpStreamDump {
	const base = data.base()!;
	const params = rtpStreamParametersFromFbs(base.params()!);

	return {
		params,
		score: base.score(),
	};
}

/**
 * @knipignore
 */
export function rtpStreamParametersFromFbs(
	data: FbsRtpStreamParams
): RtpStreamParametersDump {
	return {
		encodingIdx: data.encodingIdx(),
		ssrc: data.ssrc(),
		payloadType: data.payloadType(),
		mimeType: data.mimeType()!,
		clockRate: data.clockRate(),
		rid: data.rid() ?? undefined,
		cname: data.cname()!,
		rtxSsrc: data.rtxSsrc() !== null ? data.rtxSsrc()! : undefined,
		rtxPayloadType:
			data.rtxPayloadType() !== null ? data.rtxPayloadType()! : undefined,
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
export function rtxStreamFromFbs(data: FbsRtxStreamRecvDump): RtxStreamDump {
	const params = rtxStreamParametersFromFbs(data.params()!);

	return {
		params,
	};
}

/**
 * @knipignore
 */
export function rtxStreamParametersFromFbs(
	data: FbsRtxStreamRecvParams
): RtxStreamParameters {
	return {
		ssrc: data.ssrc(),
		payloadType: data.payloadType(),
		mimeType: data.mimeType()!,
		clockRate: data.clockRate(),
		rrid: data.rrid() ?? undefined,
		cname: data.cname()!,
	};
}

export function rtpMappingToFbs(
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

export function rtpMappingFromFbs(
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

export function rtpParametersToFbs(
	builder: flatbuffers.Builder,
	rtpParameters: RtpParameters
): number {
	const codecs: number[] = [];
	const headerExtensions: number[] = [];

	for (const codec of rtpParameters.codecs) {
		const mimeTypeOffset = builder.createString(codec.mimeType);
		const parameters = parametersToFbs(builder, codec.parameters!);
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
		const parameters = parametersToFbs(builder, headerExtension.parameters!);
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
export function parametersToFbs(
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
				const valueOffset = FbsParametersInteger.createParametersInteger(
					builder,
					value
				);

				parameterOffset = FbsParametersEntry.createParametersEntry(
					builder,
					keyOffset,
					FbsParametersValue.ParametersInteger,
					valueOffset
				);
			}
			// Float.
			else {
				const valueOffset = FbsParametersDouble.createParametersDouble(
					builder,
					value
				);

				parameterOffset = FbsParametersEntry.createParametersEntry(
					builder,
					keyOffset,
					FbsParametersValue.ParametersDouble,
					valueOffset
				);
			}
		} else if (typeof value === 'string') {
			const valueOffset = FbsParametersString.createParametersString(
				builder,
				builder.createString(value)
			);

			parameterOffset = FbsParametersEntry.createParametersEntry(
				builder,
				keyOffset,
				FbsParametersValue.ParametersString,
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
export function rtcpFeedbackFromFbs(data: FbsRtcpFeedback): RtcpFeedback {
	return {
		type: data.type()!,
		parameter: data.parameter() ?? undefined,
	};
}

/**
 * @knipignore
 */
export function parametersFromFbs(
	data: FbsRtpCodecParameters | FbsRtpHeaderExtensionParameters
): Record<string, unknown> {
	const parameters: Record<string, unknown> = {};

	for (let i = 0; i < data.parametersLength(); i++) {
		const fbsParameter = data.parameters(i)!;

		switch (fbsParameter.valueType()) {
			case FbsParametersValue.ParametersInteger: {
				const value = new FbsParametersInteger();

				fbsParameter.value(value);
				parameters[String(fbsParameter.key())] = value.value();

				break;
			}

			case FbsParametersValue.ParametersDouble: {
				const value = new FbsParametersDouble();

				fbsParameter.value(value);
				parameters[String(fbsParameter.key())] = value.value();

				break;
			}

			case FbsParametersValue.ParametersString: {
				const value = new FbsParametersString();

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
export function rtpCodecParametersFromFbs(
	data: FbsRtpCodecParameters
): RtpCodecParameters {
	const parameters = parametersFromFbs(data);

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
		parameters: parametersFromFbs(data),
	};
}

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

/**
 * @knipignore
 */
export function portRangeToFbs(
	portRange: TransportPortRange = { min: 0, max: 0 }
): FbsTransportPortRangeT {
	return new FbsTransportPortRangeT(portRange.min, portRange.max);
}

/**
 * @knipignore
 */
export function socketFlagsToFbs(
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
export function protocolFromFbs(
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

export function protocolToFbs(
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

export function listenInfoToFbs(
	listenInfo: TransportListenInfo
): FbsTransportListenInfoT {
	return new FbsTransportListenInfoT(
		protocolToFbs(listenInfo.protocol),
		listenInfo.ip,
		listenInfo.announcedAddress ?? listenInfo.announcedIp,
		Boolean(listenInfo.exposeInternalIp),
		listenInfo.port,
		portRangeToFbs(listenInfo.portRange),
		socketFlagsToFbs(listenInfo.flags),
		listenInfo.sendBufferSize,
		listenInfo.recvBufferSize,
		listenInfo.tcpValidationTimeoutMs
	);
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

export function tupleFromFbs(binary: FbsTransportTuple): TransportTuple {
	return {
		// @deprecated Use localAddress instead.
		localIp: binary.localAddress()!,
		localAddress: binary.localAddress()!,
		localPort: binary.localPort(),
		remoteIp: binary.remoteIp() ?? undefined,
		remotePort: binary.remotePort() ?? undefined,
		protocol: protocolFromFbs(binary.protocol()),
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
				info: info.rtpPacket()!.unpack(),
			};
		}
	}
}

/**
 * @knipignore
 */
export function recvRtpHeaderExtensionsFromFbs(
	binary: FbsTransportRecvRtpHeaderExtensions
): RecvRtpHeaderExtensions {
	return {
		mid: binary.mid() !== null ? binary.mid()! : undefined,
		rid: binary.rid() !== null ? binary.rid()! : undefined,
		rrid: binary.rrid() !== null ? binary.rrid()! : undefined,
		absSendTime:
			binary.absSendTime() !== null ? binary.absSendTime()! : undefined,
		transportWideCc01:
			binary.transportWideCc01() !== null
				? binary.transportWideCc01()!
				: undefined,
	};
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

/**
 * @knipignore
 */
export function fingerprintAlgorithmFromFbs(
	algorithm: FbsFingerprintAlgorithm
): FingerprintAlgorithm {
	switch (algorithm) {
		case FbsFingerprintAlgorithm.SHA1: {
			return 'sha-1';
		}

		case FbsFingerprintAlgorithm.SHA224: {
			return 'sha-224';
		}

		case FbsFingerprintAlgorithm.SHA256: {
			return 'sha-256';
		}

		case FbsFingerprintAlgorithm.SHA384: {
			return 'sha-384';
		}

		case FbsFingerprintAlgorithm.SHA512: {
			return 'sha-512';
		}
	}
}

/**
 * @knipignore
 */
export function fingerprintAlgorithmToFbs(
	algorithm: FingerprintAlgorithm
): FbsFingerprintAlgorithm {
	switch (algorithm) {
		case 'sha-1': {
			return FbsFingerprintAlgorithm.SHA1;
		}

		case 'sha-224': {
			return FbsFingerprintAlgorithm.SHA224;
		}

		case 'sha-256': {
			return FbsFingerprintAlgorithm.SHA256;
		}

		case 'sha-384': {
			return FbsFingerprintAlgorithm.SHA384;
		}

		case 'sha-512': {
			return FbsFingerprintAlgorithm.SHA512;
		}

		default: {
			throw new TypeError(`invalid FingerprintAlgorithm: ${algorithm}`);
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
		ip: binary.address()!,
		address: binary.address()!,
		protocol: protocolFromFbs(binary.protocol()),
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
export function dtlsParametersFromFbs(
	binary: FbsDtlsParameters
): DtlsParameters {
	const fingerprints: DtlsFingerprint[] = [];

	for (let i = 0; i < binary.fingerprintsLength(); ++i) {
		const fbsFingerprint = binary.fingerprints(i)!;
		const fingerPrint: DtlsFingerprint = {
			algorithm: fingerprintAlgorithmFromFbs(fbsFingerprint.algorithm()),
			value: fbsFingerprint.value()!,
		};

		fingerprints.push(fingerPrint);
	}

	return {
		fingerprints: fingerprints,
		role: binary.role() === null ? undefined : dtlsRoleFromFbs(binary.role()),
	};
}

export function dtlsParametersToFbs(
	builder: flatbuffers.Builder,
	dtlsParameters: DtlsParameters
): number {
	const fingerprints: number[] = [];

	for (const fingerprint of dtlsParameters.fingerprints) {
		const algorithm = fingerprintAlgorithmToFbs(fingerprint.algorithm);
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
	}
}

export function producerScoreFromFbs(binary: FbsProducerScore): ProducerScore {
	return {
		encodingIdx: binary.encodingIdx(),
		ssrc: binary.ssrc(),
		rid: binary.rid() ?? undefined,
		score: binary.score(),
	};
}

export function producerTraceEventDataFromFbs(
	trace: FbsProducerTraceNotification
): ProducerTraceEventData {
	const info = fbsUnionToProducerTraceInfo(
		trace.infoType(),
		trace.info.bind(trace)
	);

	return {
		type: producerTraceEventTypeFromFbs(trace.type()),
		timestamp: Number(trace.timestamp()),
		direction:
			trace.direction() === FbsProducerTraceDirection.DIRECTION_IN
				? 'in'
				: 'out',
		info: info ? { ...info.unpack() } : undefined,
	};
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
			case FbsStatsCollectorStatsData.CertificateStats: {
				const stat: FbsCertificateStats = item.data(new FbsCertificateStats());
				const certificateStats: CertificateStats = {
					id: stat.id()!,
					type: 'certificate',
					timestamp: Number(stat.timestamp()),
					fingerprint: stat.fingerprint()!,
					fingerprintAlgorithm: fingerprintAlgorithmFromFbs(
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
				let bitrateByLayer: Record<string, number> | undefined;

				if (stat.bitrateByLayerLength() > 0) {
					bitrateByLayer = {};

					for (let j = 0; j < stat.bitrateByLayerLength(); ++j) {
						const entry = stat.bitrateByLayer(j)!;

						bitrateByLayer[entry.layer()!] = Number(entry.bitrate());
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
					bitrate: Number(stat.bitrate()),
					bitrateByLayer,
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
					nackCount: Number(stat.nackCount()),
					pliCount: Number(stat.pliCount()),
					firCount: Number(stat.firCount()),
					score: stat.score(),
					bitrate: Number(stat.bitrate()),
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
