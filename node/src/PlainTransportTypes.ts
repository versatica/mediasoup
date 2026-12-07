import type { EnhancedEventEmitter } from './enhancedEvents';
import type {
	Transport,
	TransportListenInfo,
	TransportListenIp,
	TransportTuple,
	SctpState,
	SctpZeroChecksum,
	BaseTransportDump,
	BaseTransportStats,
	TransportEvents,
	TransportObserverEvents,
} from './TransportTypes';
import type { SrtpParameters, SrtpCryptoSuite } from './srtpParametersTypes';
import type {
	SctpParameters,
	SctpNegotiatedCapabilities,
} from './sctpParametersTypes';
import type { Either, AppData } from './types';

export type PlainTransportOptions<
	PlainTransportAppData extends AppData = AppData,
> = {
	/**
	 * Use RTCP-mux (RTP and RTCP in the same port). Default true.
	 */
	rtcpMux?: boolean;

	/**
	 * Whether remote IP:port should be auto-detected based on first RTP/RTCP
	 * packet received. If enabled, connect() method must not be called unless
	 * SRTP is enabled. If so, it must be called with just remote SRTP parameters.
	 * Default false.
	 */
	comedia?: boolean;

	/**
	 * Estimate the bandwidth of the transport link, as far as the negotiated RTP
	 * parameters allow it. Default true.
	 */
	enableBwe?: boolean;

	/**
	 * Initial available outgoing bitrate (in bps). Default 600000.
	 */
	initialAvailableOutgoingBitrate?: number;

	/**
	 * Maximum incoming bitrate (in bps). Unset by default, meaning no limit.
	 */
	maxIncomingBitrate?: number;

	/**
	 * Maximum outgoing bitrate (in bps). Unset by default, meaning no limit.
	 */
	maxOutgoingBitrate?: number;

	/**
	 * Minimum outgoing bitrate (in bps). Unset by default, meaning no limit.
	 */
	minOutgoingBitrate?: number;

	/**
	 * Create a SCTP association. Default false.
	 */
	enableSctp?: boolean;

	/**
	 * Maximum allowed size for SCTP messages sent by DataConsumers (in bytes).
	 * Default 262144.
	 */
	maxSendMessageSize?: number;

	/**
	 * Maximum allowed size for SCTP messages received by DataProducers (in bytes).
	 * Default 262144.
	 */
	maxReceiveMessageSize?: number;

	/**
	 * Maximum SCTP send buffer used by DataConsumers (in bytes).
	 * Default 2000000. It must be greater than 0.
	 */
	sctpSendBufferSize?: number;

	/**
	 * Per stream send queue size limit. Similar to `sctpSendBufferSize`, but
	 * limiting the size of individual streams.
	 * Default 2000000. It must be greater than 0.
	 */
	sctpPerStreamSendQueueLimit?: number;

	/**
	 * Maximum received window buffer size (in bytes). This should be a bit larger
	 * than the largest sized message you want to be able to receive.
	 * Default 5242880. Minimum 65536.
	 */
	sctpMaxReceiverWindowBufferSize?: number;

	/**
	 * SCTP default stream buffered amount low threshold (in bytes). When the
	 * buffered amount of a DataConsumer stream drops to or below this value, the
	 * 'bufferedamountlow' event is emitted. It can be overridden per DataConsumer
	 * via `dataConsumer.setBufferedAmountLowThreshold()`.
	 * Default 1024. It must be lower than `sctpPerStreamSendQueueLimit`.
	 */
	sctpDefaultStreamBufferedAmountLowThreshold?: number;

	/**
	 * SCTP Zero Checksum (RFC 9653) alternate error detection method to
	 * announce. Default 'none'.
	 */
	sctpZeroChecksum?: SctpZeroChecksum;

	/**
	 * Enable SRTP. For this to work, connect() must be called
	 * with remote SRTP parameters. Default false.
	 */
	enableSrtp?: boolean;

	/**
	 * The SRTP crypto suite to be used if enableSrtp is set. Default
	 * 'AES_CM_128_HMAC_SHA1_80'.
	 */
	srtpCryptoSuite?: SrtpCryptoSuite;

	/**
	 * Custom application data.
	 */
	appData?: PlainTransportAppData;
} & PlainTransportListen;

type PlainTransportListen = Either<
	PlainTransportListenInfo,
	PlainTransportListenIp
>;

type PlainTransportListenInfo = {
	/**
	 * Listening info.
	 */
	listenInfo: TransportListenInfo;

	/**
	 * Optional listening info for RTCP.
	 */
	rtcpListenInfo?: TransportListenInfo;
};

type PlainTransportListenIp = {
	/**
	 * Listening IP address.
	 */
	listenIp: TransportListenIp | string;

	/**
	 * Fixed port to listen on instead of selecting automatically from Worker's
	 * port range.
	 */
	port?: number;
};

export type PlainTransportDump = BaseTransportDump & {
	rtcpMux: boolean;
	comedia: boolean;
	tuple: TransportTuple;
	rtcpTuple?: TransportTuple;
	srtpParameters?: SrtpParameters;
};

export type PlainTransportStat = BaseTransportStats & {
	type: string;
	rtcpMux: boolean;
	comedia: boolean;
	tuple: TransportTuple;
	rtcpTuple?: TransportTuple;
};

export type PlainTransportEvents = TransportEvents & {
	tuple: [TransportTuple];
	rtcptuple: [TransportTuple];
	sctpstatechange: [SctpState];
};

export type PlainTransportObserver =
	EnhancedEventEmitter<PlainTransportObserverEvents>;

export type PlainTransportObserverEvents = TransportObserverEvents & {
	tuple: [TransportTuple];
	rtcptuple: [TransportTuple];
	sctpstatechange: [SctpState];
};

export interface PlainTransport<
	PlainTransportAppData extends AppData = AppData,
> extends Transport<
	PlainTransportAppData,
	PlainTransportEvents,
	PlainTransportObserver
> {
	/**
	 * Transport type.
	 *
	 * @override
	 */
	get type(): 'plain';

	/**
	 * Observer.
	 *
	 * @override
	 */
	get observer(): PlainTransportObserver;

	/**
	 * PlainTransport tuple.
	 */
	get tuple(): TransportTuple;

	/**
	 * PlainTransport RTCP tuple.
	 */
	get rtcpTuple(): TransportTuple | undefined;

	/**
	 * SCTP parameters.
	 */
	get sctpParameters(): SctpParameters | undefined;

	/**
	 * SCTP state.
	 */
	get sctpState(): SctpState | undefined;

	/**
	 * SCTP negotiated capabilities.
	 *
	 * @remarks
	 * - Only present if SCTP association is connected.
	 */
	get sctpNegotiatedCapabilities(): SctpNegotiatedCapabilities | undefined;

	/**
	 * SRTP parameters.
	 */
	get srtpParameters(): SrtpParameters | undefined;

	/**
	 * Dump PlainTransport.
	 *
	 * @override
	 */
	dump(): Promise<PlainTransportDump>;

	/**
	 * Get PlainTransport stats.
	 *
	 * @override
	 */
	getStats(): Promise<PlainTransportStat[]>;

	/**
	 * Provide the PlainTransport remote parameters.
	 *
	 * @override
	 */
	connect({
		ip,
		port,
		rtcpPort,
		srtpParameters,
	}: {
		ip?: string;
		port?: number;
		rtcpPort?: number;
		srtpParameters?: SrtpParameters;
	}): Promise<void>;
}
