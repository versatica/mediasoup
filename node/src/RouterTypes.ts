import type { EnhancedEventEmitter } from './enhancedEvents';
import type {
	Transport,
	TransportListenInfo,
	TransportListenIp,
} from './TransportTypes';
import type {
	WebRtcTransport,
	WebRtcTransportOptions,
} from './WebRtcTransportTypes';
import type {
	PlainTransport,
	PlainTransportOptions,
} from './PlainTransportTypes';
import type { PipeTransport, PipeTransportOptions } from './PipeTransportTypes';
import type {
	DirectTransport,
	DirectTransportOptions,
} from './DirectTransportTypes';
import type { Producer } from './ProducerTypes';
import type { Consumer } from './ConsumerTypes';
import type { DataProducer } from './DataProducerTypes';
import type { DataConsumer } from './DataConsumerTypes';
import type { RtpObserver } from './RtpObserverTypes';
import type {
	ActiveSpeakerObserver,
	ActiveSpeakerObserverOptions,
} from './ActiveSpeakerObserverTypes';
import type {
	AudioLevelObserver,
	AudioLevelObserverOptions,
} from './AudioLevelObserverTypes';
import type {
	RtpCapabilities,
	RouterRtpCodecCapability,
} from './rtpParametersTypes';
import type { SctpZeroChecksum } from './sctpTypes';
import type { Either, AppData } from './types';

export type RouterOptions<RouterAppData extends AppData = AppData> = {
	/**
	 * Router media codecs.
	 */
	mediaCodecs?: RouterRtpCodecCapability[];

	/**
	 * Custom application data.
	 */
	appData?: RouterAppData;
};

export type PipeToRouterOptions = {
	/**
	 * The id of the Producer to consume.
	 */
	producerId?: string;

	/**
	 * The id of the DataProducer to consume.
	 */
	dataProducerId?: string;

	/**
	 * Target Router instance.
	 */
	router: Router;

	/**
	 * Whether the `id` of the returned Producer or DataProducer should be the
	 * same than the `id` of the original Producer or DataProducer. Default true.
	 *
	 * @remarks
	 * - If set to true, then the origin router and target router cannot be in the
	 *   same worker (if so, `pipeToRouter()` with throw).
	 */
	keepId?: boolean;

	/**
	 * Create a SCTP association. Default true.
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
	 * announce. Default 'trusted-network' (the PipeTransports listen on
	 * localhost by default).
	 */
	sctpZeroChecksum?: SctpZeroChecksum;

	/**
	 * Enable RTX and NACK for RTP retransmission.
	 */
	enableRtx?: boolean;

	/**
	 * Enable SRTP.
	 */
	enableSrtp?: boolean;
} & PipeToRouterListen;

type PipeToRouterListen = Either<PipeToRouterListenInfo, PipeToRouterListenIp>;

type PipeToRouterListenInfo = {
	listenInfo: TransportListenInfo;
};

type PipeToRouterListenIp = {
	/**
	 * IP used in the PipeTransport pair. Default '127.0.0.1'.
	 */
	listenIp?: TransportListenIp | string;
};

export type PipeToRouterResult = {
	/**
	 * The Consumer created in the current Router.
	 */
	pipeConsumer?: Consumer;

	/**
	 * The Producer created in the target Router.
	 */
	pipeProducer?: Producer;

	/**
	 * The DataConsumer created in the current Router.
	 */
	pipeDataConsumer?: DataConsumer;

	/**
	 * The DataProducer created in the target Router.
	 */
	pipeDataProducer?: DataProducer;
};

export type PipeTransportPair = {
	[key: string]: PipeTransport;
};

export type RouterDump = {
	/**
	 * The Router id.
	 */
	id: string;
	/**
	 * Id of Transports.
	 */
	transportIds: string[];
	/**
	 * Id of RtpObservers.
	 */
	rtpObserverIds: string[];
	/**
	 * Array of Producer id and its respective Consumer ids.
	 */
	mapProducerIdConsumerIds: { key: string; values: string[] }[];
	/**
	 * Array of Consumer id and its Producer id.
	 */
	mapConsumerIdProducerId: { key: string; value: string }[];
	/**
	 * Array of Producer id and its respective Observer ids.
	 */
	mapProducerIdObserverIds: { key: string; values: string[] }[];
	/**
	 * Array of Producer id and its respective DataConsumer ids.
	 */
	mapDataProducerIdDataConsumerIds: { key: string; values: string[] }[];
	/**
	 * Array of DataConsumer id and its DataProducer id.
	 */
	mapDataConsumerIdDataProducerId: { key: string; value: string }[];
};

export type RouterEvents = {
	workerclose: [];
	// Private events.
	'@close': [];
};

export type RouterObserver = EnhancedEventEmitter<RouterObserverEvents>;

export type RouterObserverEvents = {
	close: [];
	newtransport: [Transport];
	newrtpobserver: [RtpObserver];
};

export interface Router<
	RouterAppData extends AppData = AppData,
> extends EnhancedEventEmitter<RouterEvents> {
	/**
	 * Router id.
	 */
	get id(): string;

	/**
	 * Whether the Router is closed.
	 */
	get closed(): boolean;

	/**
	 * RTP capabilities of the Router.
	 */
	get rtpCapabilities(): RtpCapabilities;

	/**
	 * App custom data.
	 */
	get appData(): RouterAppData;

	/**
	 * App custom data setter.
	 */
	set appData(appData: RouterAppData);

	/**
	 * Observer.
	 */
	get observer(): RouterObserver;

	/**
	 * Close the Router.
	 */
	close(): void;

	/**
	 * Worker was closed.
	 *
	 * @private
	 */
	workerClosed(): void;

	/**
	 * Dump Router.
	 */
	dump(): Promise<RouterDump>;

	/**
	 * Create a WebRtcTransport.
	 */
	createWebRtcTransport<WebRtcTransportAppData extends AppData = AppData>(
		options: WebRtcTransportOptions<WebRtcTransportAppData>
	): Promise<WebRtcTransport<WebRtcTransportAppData>>;

	/**
	 * Create a PlainTransport.
	 */
	createPlainTransport<PlainTransportAppData extends AppData = AppData>(
		options: PlainTransportOptions<PlainTransportAppData>
	): Promise<PlainTransport<PlainTransportAppData>>;

	/**
	 * Create a PipeTransport.
	 */
	createPipeTransport<PipeTransportAppData extends AppData = AppData>(
		options: PipeTransportOptions<PipeTransportAppData>
	): Promise<PipeTransport<PipeTransportAppData>>;

	/**
	 * Create a DirectTransport.
	 */
	createDirectTransport<DirectTransportAppData extends AppData = AppData>(
		options?: DirectTransportOptions<DirectTransportAppData>
	): Promise<DirectTransport<DirectTransportAppData>>;

	/**
	 * Pipes the given Producer or DataProducer into another Router in same host.
	 */
	pipeToRouter(options: PipeToRouterOptions): Promise<PipeToRouterResult>;

	/**
	 * Create an ActiveSpeakerObserver
	 */
	createActiveSpeakerObserver<
		ActiveSpeakerObserverAppData extends AppData = AppData,
	>(
		options?: ActiveSpeakerObserverOptions<ActiveSpeakerObserverAppData>
	): Promise<ActiveSpeakerObserver<ActiveSpeakerObserverAppData>>;

	/**
	 * Create an AudioLevelObserver.
	 */
	createAudioLevelObserver<AudioLevelObserverAppData extends AppData = AppData>(
		options?: AudioLevelObserverOptions<AudioLevelObserverAppData>
	): Promise<AudioLevelObserver<AudioLevelObserverAppData>>;

	/**
	 * Check whether the given RTP capabilities can consume the given Producer.
	 */
	canConsume({
		producerId,
		rtpCapabilities,
	}: {
		producerId: string;
		rtpCapabilities: RtpCapabilities;
	}): boolean;

	/**
	 * Update the Router media codecs. Once called, the return value of the
	 * router.rtpCapabilities getter changes.
	 */
	updateMediaCodecs(mediaCodecs: RouterRtpCodecCapability[]): void;
}
