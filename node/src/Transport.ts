import type * as flatbuffers from 'flatbuffers';
import { Logger } from './Logger';
import { EnhancedEventEmitter } from './enhancedEvents';
import * as ortc from './ortc';
import type {
	Transport,
	TransportType,
	RtpListenerDump,
	SctpListenerDump,
	BaseTransportDump,
	TransportTraceEventType,
	TransportEvents,
	TransportObserver,
} from './TransportTypes';
import type { Channel } from './Channel';
import type { RouterInternal } from './Router';
import type { WebRtcTransportData } from './WebRtcTransport';
import type { PlainTransportData } from './PlainTransport';
import type { PipeTransportData } from './PipeTransport';
import type { DirectTransportData } from './DirectTransport';
import type { Producer, ProducerOptions } from './ProducerTypes';
import { ProducerImpl } from './Producer';
import type {
	Consumer,
	ConsumerOptions,
	ConsumerType,
	ConsumerLayers,
} from './ConsumerTypes';
import { ConsumerImpl } from './Consumer';
import type {
	DataProducer,
	DataProducerOptions,
	DataProducerType,
} from './DataProducerTypes';
import {
	DataProducerImpl,
	dataProducerTypeToFbs,
	parseDataProducerDumpResponse,
} from './DataProducer';
import type {
	DataConsumer,
	DataConsumerOptions,
	DataConsumerType,
} from './DataConsumerTypes';
import {
	DataConsumerImpl,
	dataConsumerTypeToFbs,
	parseDataConsumerDumpResponse,
} from './DataConsumer';
import type {
	MediaKind,
	RtpCapabilities,
	RtpParameters,
} from './rtpParametersTypes';
import type {
	SctpParameters,
	SctpNegotiatedCapabilities,
	SctpStreamParameters,
} from './sctpParametersTypes';
import type { CertificateStats, SctpTransportStats } from './statsTypes';
import type { AppData } from './types';
import { NotFoundError } from './errors';
import * as utils from './utils';
import * as fbsConversions from './fbsConversions';
import * as FbsRequest from './fbs/request';
import type { Response as FbsResponse } from './fbs/response';
import { MediaKind as FbsMediaKind } from './fbs/rtp-parameters/media-kind';
import * as FbsConsumer from './fbs/consumer';
import * as FbsDataConsumer from './fbs/data-consumer';
import * as FbsDataProducer from './fbs/data-producer';
import * as FbsTransport from './fbs/transport';
import * as FbsRouter from './fbs/router';
import * as FbsRtpParameters from './fbs/rtp-parameters';
import * as FbsStats from './fbs/stats';
import { SctpNegotiatedCapabilities as FbsSctpNegotiatedCapabilities } from './fbs/sctp-association/sctp-negotiated-capabilities';

export type TransportConstructorOptions<TransportAppData> = {
	internal: TransportInternal;
	data: TransportData;
	channel: Channel;
	appData?: TransportAppData;
	enableBwe: boolean;
	getRouterRtpCapabilities: () => RtpCapabilities;
	getProducerById: (producerId: string) => Producer | undefined;
	getDataProducerById: (dataProducerId: string) => DataProducer | undefined;
};

export type TransportInternal = RouterInternal & {
	transportId: string;
};

type TransportData =
	| WebRtcTransportData
	| PlainTransportData
	| PipeTransportData
	| DirectTransportData;

const logger = new Logger('Transport');

export abstract class TransportImpl<
	TransportAppData extends AppData = AppData,
	Events extends TransportEvents = TransportEvents,
	Observer extends TransportObserver = TransportObserver,
>
	extends EnhancedEventEmitter<Events>
	implements Transport
{
	// Internal data.
	protected readonly internal: TransportInternal;

	// Transport data. This is set by the subclass.
	// eslint-disable-next-line no-unused-private-class-members
	readonly #data: TransportData;

	// Channel instance.
	protected readonly channel: Channel;

	// Close flag.
	#closed = false;

	// Custom app data.
	#appData: TransportAppData;

	// Whether bandwidth estimation runs on this transport, which is what tells
	// whether Producers and Consumers created on it negotiate it at all.
	protected readonly enableBwe: boolean;

	// Method to retrieve Router RTP capabilities.
	protected readonly getRouterRtpCapabilities: () => RtpCapabilities;

	// Method to retrieve a Producer.
	protected readonly getProducerById: (
		producerId: string
	) => Producer | undefined;

	// Method to retrieve a DataProducer.
	protected readonly getDataProducerById: (
		dataProducerId: string
	) => DataProducer | undefined;

	// Producers map.
	readonly #producers: Map<string, Producer> = new Map();

	// Consumers map.
	protected readonly consumers: Map<string, Consumer> = new Map();

	// DataProducers map.
	protected readonly dataProducers: Map<string, DataProducer> = new Map();

	// DataConsumers map.
	protected readonly dataConsumers: Map<string, DataConsumer> = new Map();

	// RTCP CNAME for Producers.
	#cnameForProducers?: string;

	// Next MID for Consumers. It's converted into string when used.
	#nextMidForConsumers = 0;

	// Buffer with available SCTP stream ids.
	#sctpStreamIds?: Buffer;

	// Max number of negotiated outbound SCTP streams.
	#sctpNegotiatedMaxOutboundStreams?: number;

	// Next SCTP stream id.
	#nextSctpStreamId = 0;

	// Observer instance.
	readonly #observer: Observer;

	protected constructor(
		{
			internal,
			data,
			channel,
			appData,
			enableBwe,
			getRouterRtpCapabilities,
			getProducerById,
			getDataProducerById,
		}: TransportConstructorOptions<TransportAppData>,
		observer: Observer
	) {
		super();

		logger.debug('constructor()');

		this.internal = internal;
		this.#data = data;
		this.channel = channel;
		this.#appData = appData ?? ({} as TransportAppData);
		this.enableBwe = enableBwe;
		this.getRouterRtpCapabilities = getRouterRtpCapabilities;
		this.getProducerById = getProducerById;
		this.getDataProducerById = getDataProducerById;
		this.#observer = observer;
	}

	get id(): string {
		return this.internal.transportId;
	}

	get closed(): boolean {
		return this.#closed;
	}

	abstract get type(): TransportType;

	get appData(): TransportAppData {
		return this.#appData;
	}

	set appData(appData: TransportAppData) {
		this.#appData = appData;
	}

	get observer(): Observer {
		return this.#observer;
	}

	/**
	 * Just for testing purposes.
	 */
	get channelForTesting(): Channel {
		return this.channel;
	}

	close(): void {
		if (this.#closed) {
			return;
		}

		logger.debug('close()');

		this.#closed = true;

		// Remove notification subscriptions.
		this.channel.removeAllListeners(this.internal.transportId);

		/* Build Request. */
		const requestOffset = new FbsRouter.CloseTransportRequestT(
			this.internal.transportId
		).pack(this.channel.bufferBuilder);

		this.channel
			.request(
				FbsRequest.Method.ROUTER_CLOSE_TRANSPORT,
				FbsRequest.Body.Router_CloseTransportRequest,
				requestOffset,
				this.internal.routerId
			)
			.catch(() => {});

		// Close every Producer.
		for (const producer of this.#producers.values()) {
			producer.transportClosed();

			// Must tell the Router.
			this.emit('@producerclose', producer);
		}
		this.#producers.clear();

		// Close every Consumer.
		for (const consumer of this.consumers.values()) {
			consumer.transportClosed();
		}
		this.consumers.clear();

		// Close every DataProducer.
		for (const dataProducer of this.dataProducers.values()) {
			dataProducer.transportClosed();

			// Must tell the Router.
			this.emit('@dataproducerclose', dataProducer);
		}
		this.dataProducers.clear();

		// Close every DataConsumer.
		for (const dataConsumer of this.dataConsumers.values()) {
			dataConsumer.transportClosed();
		}
		this.dataConsumers.clear();

		this.emit('@close');

		// Emit observer event.
		this.#observer.safeEmit('close');
	}

	routerClosed(): void {
		if (this.#closed) {
			return;
		}

		logger.debug('routerClosed()');

		this.#closed = true;

		// Remove notification subscriptions.
		this.channel.removeAllListeners(this.internal.transportId);

		// Close every Producer.
		for (const producer of this.#producers.values()) {
			producer.transportClosed();

			// NOTE: No need to tell the Router since it already knows (it has
			// been closed in fact).
		}
		this.#producers.clear();

		// Close every Consumer.
		for (const consumer of this.consumers.values()) {
			consumer.transportClosed();
		}
		this.consumers.clear();

		// Close every DataProducer.
		for (const dataProducer of this.dataProducers.values()) {
			dataProducer.transportClosed();

			// NOTE: No need to tell the Router since it already knows (it has
			// been closed in fact).
		}
		this.dataProducers.clear();

		// Close every DataConsumer.
		for (const dataConsumer of this.dataConsumers.values()) {
			dataConsumer.transportClosed();
		}
		this.dataConsumers.clear();

		this.safeEmit('routerclose');

		// Emit observer event.
		this.#observer.safeEmit('close');
	}

	listenServerClosed(): void {
		if (this.#closed) {
			return;
		}

		logger.debug('listenServerClosed()');

		this.#closed = true;

		// Remove notification subscriptions.
		this.channel.removeAllListeners(this.internal.transportId);

		// Close every Producer.
		for (const producer of this.#producers.values()) {
			producer.transportClosed();

			// NOTE: No need to tell the Router since it already knows (it has
			// been closed in fact).
		}
		this.#producers.clear();

		// Close every Consumer.
		for (const consumer of this.consumers.values()) {
			consumer.transportClosed();
		}
		this.consumers.clear();

		// Close every DataProducer.
		for (const dataProducer of this.dataProducers.values()) {
			dataProducer.transportClosed();

			// NOTE: No need to tell the Router since it already knows (it has
			// been closed in fact).
		}
		this.dataProducers.clear();

		// Close every DataConsumer.
		for (const dataConsumer of this.dataConsumers.values()) {
			dataConsumer.transportClosed();
		}
		this.dataConsumers.clear();

		// Need to emit this event to let the parent Router know since
		// transport.listenServerClosed() is called by the listen server.
		// NOTE: Currently there is just WebRtcServer for WebRtcTransports.
		this.emit('@listenserverclose');

		this.safeEmit('listenserverclose');

		// Emit observer event.
		this.#observer.safeEmit('close');
	}

	abstract dump(): Promise<BaseTransportDump>;

	async getStats(): Promise<(CertificateStats | SctpTransportStats)[]> {
		logger.debug('getStats()');

		const response = await this.channel.request(
			FbsRequest.Method.TRANSPORT_GET_STATS,
			undefined,
			undefined,
			this.internal.transportId
		);

		/* Decode Response. */
		const data = new FbsStats.GetStatsResponse();

		response.body(data);

		return fbsConversions.statsFromFbs<CertificateStats | SctpTransportStats>(
			data
		);
	}

	abstract connect(params: unknown): Promise<void>;

	async setMaxIncomingBitrate(bitrate: number): Promise<void> {
		logger.debug(`setMaxIncomingBitrate() [bitrate:${bitrate}]`);

		if (!utils.isSafeUnsignedInteger(bitrate)) {
			throw new TypeError('bitrate must be an unsigned integer');
		}

		/* Build Request. */
		const requestOffset =
			FbsTransport.SetMaxIncomingBitrateRequest.createSetMaxIncomingBitrateRequest(
				this.channel.bufferBuilder,
				BigInt(bitrate)
			);

		await this.channel.request(
			FbsRequest.Method.TRANSPORT_SET_MAX_INCOMING_BITRATE,
			FbsRequest.Body.Transport_SetMaxIncomingBitrateRequest,
			requestOffset,
			this.internal.transportId
		);
	}

	async setMaxOutgoingBitrate(bitrate: number): Promise<void> {
		logger.debug(`setMaxOutgoingBitrate() [bitrate:${bitrate}]`);

		if (!utils.isSafeUnsignedInteger(bitrate)) {
			throw new TypeError('bitrate must be an unsigned integer');
		}

		/* Build Request. */
		const requestOffset = new FbsTransport.SetMaxOutgoingBitrateRequestT(
			BigInt(bitrate)
		).pack(this.channel.bufferBuilder);

		await this.channel.request(
			FbsRequest.Method.TRANSPORT_SET_MAX_OUTGOING_BITRATE,
			FbsRequest.Body.Transport_SetMaxOutgoingBitrateRequest,
			requestOffset,
			this.internal.transportId
		);
	}

	async setMinOutgoingBitrate(bitrate: number): Promise<void> {
		logger.debug(`setMinOutgoingBitrate() [bitrate:${bitrate}]`);

		if (!utils.isSafeUnsignedInteger(bitrate)) {
			throw new TypeError('bitrate must be an unsigned integer');
		}

		/* Build Request. */
		const requestOffset = new FbsTransport.SetMinOutgoingBitrateRequestT(
			BigInt(bitrate)
		).pack(this.channel.bufferBuilder);

		await this.channel.request(
			FbsRequest.Method.TRANSPORT_SET_MIN_OUTGOING_BITRATE,
			FbsRequest.Body.Transport_SetMinOutgoingBitrateRequest,
			requestOffset,
			this.internal.transportId
		);
	}

	async produce<ProducerAppData extends AppData = AppData>({
		id = undefined,
		kind,
		rtpParameters,
		paused = false,
		keyFrameRequestDelay,
		enableMediasoupPacketIdHeaderExtension,
		appData,
	}: ProducerOptions<ProducerAppData>): Promise<Producer<ProducerAppData>> {
		logger.debug('produce()');

		if (id && this.#producers.has(id)) {
			throw new TypeError(`a Producer with same id "${id}" already exists`);
		} else if (!['audio', 'video'].includes(kind)) {
			throw new TypeError(`invalid kind "${kind}"`);
		} else if (appData && typeof appData !== 'object') {
			throw new TypeError('if given, appData must be an object');
		}

		// Clone given RTP parameters to not modify input data.
		const clonedRtpParameters = utils.clone<RtpParameters>(rtpParameters);

		// This may throw.
		ortc.validateAndNormalizeRtpParameters(clonedRtpParameters);

		// A transport that doesn't run bandwidth estimation must not negotiate it,
		// so whatever was given for it is dropped rather than honoured.
		if (!this.enableBwe) {
			ortc.disableBweInRtpParameters(clonedRtpParameters);
		}

		// If missing or empty encodings, add one.
		if (
			!clonedRtpParameters.encodings ||
			!Array.isArray(clonedRtpParameters.encodings) ||
			clonedRtpParameters.encodings.length === 0
		) {
			clonedRtpParameters.encodings = [{}];
		}

		// Don't do this in PipeTransports since there we must keep CNAME value in
		// each Producer.
		if (this.type !== 'pipe') {
			// If CNAME is given and we don't have yet a CNAME for Producers in this
			// Transport, take it.
			if (!this.#cnameForProducers && clonedRtpParameters.rtcp?.cname) {
				this.#cnameForProducers = clonedRtpParameters.rtcp.cname;
			}
			// Otherwise if we don't have yet a CNAME for Producers and the RTP
			// parameters do not include CNAME, create a random one.
			else if (!this.#cnameForProducers) {
				this.#cnameForProducers = utils.generateUUIDv4().substr(0, 8);
			}

			// Override Producer's CNAME.
			clonedRtpParameters.rtcp = clonedRtpParameters.rtcp ?? {};
			clonedRtpParameters.rtcp.cname = this.#cnameForProducers;
		}
		// In a PipeTransport, give a random CNAME to a Producer that comes without one.
		// Its own one, since a CNAME shared with the other Producers without CNAME would
		// tell the worker that they all come from a same sender and share its clock.
		else if (!clonedRtpParameters.rtcp?.cname) {
			clonedRtpParameters.rtcp = clonedRtpParameters.rtcp ?? {};
			clonedRtpParameters.rtcp.cname = utils.generateUUIDv4().substr(0, 8);
		}

		const routerRtpCapabilities = this.getRouterRtpCapabilities();

		// This may throw.
		const rtpMapping = ortc.getProducerRtpParametersMapping(
			clonedRtpParameters,
			routerRtpCapabilities
		);

		// This may throw.
		const consumableRtpParameters = ortc.getConsumableRtpParameters(
			kind,
			clonedRtpParameters,
			routerRtpCapabilities,
			rtpMapping
		);

		const producerId = id ?? utils.generateUUIDv4();
		const requestOffset = createProduceRequest({
			builder: this.channel.bufferBuilder,
			producerId,
			kind,
			rtpParameters: clonedRtpParameters,
			rtpMapping,
			paused,
			keyFrameRequestDelay,
			enableMediasoupPacketIdHeaderExtension,
		});

		const response = await this.channel.request(
			FbsRequest.Method.TRANSPORT_PRODUCE,
			FbsRequest.Body.Transport_ProduceRequest,
			requestOffset,
			this.internal.transportId
		);

		/* Decode Response. */
		const produceResponse = new FbsTransport.ProduceResponse();

		response.body(produceResponse);

		const status = produceResponse.unpack();

		const data = {
			kind,
			rtpParameters: clonedRtpParameters,
			type: fbsConversions.producerTypeFromFbs(status.type),
			consumableRtpParameters,
		};

		const producer: Producer<ProducerAppData> = new ProducerImpl({
			internal: {
				...this.internal,
				producerId,
			},
			data,
			channel: this.channel,
			appData,
			paused,
		});

		this.#producers.set(producer.id, producer);
		producer.on('@close', () => {
			this.#producers.delete(producer.id);
			this.emit('@producerclose', producer);
		});

		this.emit('@newproducer', producer);

		// Emit observer event.
		this.#observer.safeEmit('newproducer', producer);

		return producer;
	}

	async consume<ConsumerAppData extends AppData = AppData>({
		producerId,
		rtpCapabilities,
		paused = false,
		mid,
		preferredLayers,
		ignoreDtx = false,
		enableRtx,
		pipe = false,
		appData,
	}: ConsumerOptions<ConsumerAppData>): Promise<Consumer<ConsumerAppData>> {
		logger.debug('consume()');

		if (!producerId || typeof producerId !== 'string') {
			throw new TypeError('missing producerId');
		} else if (mid && typeof mid !== 'string') {
			throw new TypeError('if given, mid must be a string');
		} else if (appData && typeof appData !== 'object') {
			throw new TypeError('if given, appData must be an object');
		}

		// Clone given RTP capabilities to not modify input data.
		const clonedRtpCapabilities = utils.clone<RtpCapabilities>(rtpCapabilities);

		// This may throw.
		ortc.validateAndNormalizeRtpCapabilities(clonedRtpCapabilities);

		const producer = this.getProducerById(producerId);

		if (!producer) {
			throw new NotFoundError(`Producer with id "${producerId}" not found`);
		}

		// If enableRtx is not given, set it to true if video and false if audio.
		if (enableRtx === undefined) {
			enableRtx = producer.kind === 'video';
		}

		const enableMid = !pipe || Boolean(mid);

		// This may throw.
		const rtpParameters = ortc.getConsumerRtpParameters({
			consumableRtpParameters: producer.consumableRtpParameters,
			remoteRtpCapabilities: clonedRtpCapabilities,
			pipe,
			enableMid,
			enableRtx,
			enableBwe: this.enableBwe,
		});

		// Set MID. A pipe Consumer only gets one if given.
		if (mid) {
			rtpParameters.mid = mid;
		} else if (enableMid) {
			rtpParameters.mid = `${this.#nextMidForConsumers++}`;

			// We use up to 8 bytes for MID (string).
			if (this.#nextMidForConsumers === 100000000) {
				logger.error(
					`consume() | reaching max MID value "${this.#nextMidForConsumers}"`
				);

				this.#nextMidForConsumers = 0;
			}
		}

		const consumerId = utils.generateUUIDv4();
		const requestOffset = createConsumeRequest({
			builder: this.channel.bufferBuilder,
			producer,
			consumerId,
			rtpParameters,
			paused,
			preferredLayers,
			ignoreDtx,
			pipe,
		});

		const response = await this.channel.request(
			FbsRequest.Method.TRANSPORT_CONSUME,
			FbsRequest.Body.Transport_ConsumeRequest,
			requestOffset,
			this.internal.transportId
		);

		/* Decode Response. */
		const consumeResponse = new FbsTransport.ConsumeResponse();

		response.body(consumeResponse);

		const status = consumeResponse.unpack();

		const data = {
			producerId,
			kind: producer.kind,
			rtpParameters,
			type: pipe ? 'pipe' : (producer.type as ConsumerType),
		};

		const consumer: Consumer<ConsumerAppData> = new ConsumerImpl({
			internal: {
				...this.internal,
				consumerId,
			},
			data,
			channel: this.channel,
			appData,
			paused: status.paused,
			producerPaused: status.producerPaused,
			score: status.score ?? undefined,
			preferredLayers: status.preferredLayers
				? {
						spatialLayer: status.preferredLayers.spatialLayer,
						temporalLayer: status.preferredLayers.temporalLayer ?? undefined,
					}
				: undefined,
		});

		this.consumers.set(consumer.id, consumer);
		consumer.on('@close', () => this.consumers.delete(consumer.id));
		consumer.on('@producerclose', () => this.consumers.delete(consumer.id));

		// Emit observer event.
		this.#observer.safeEmit('newconsumer', consumer);

		return consumer;
	}

	async produceData<DataProducerAppData extends AppData = AppData>({
		id = undefined,
		sctpStreamParameters,
		label = '',
		protocol = '',
		paused = false,
		appData,
	}: DataProducerOptions<DataProducerAppData> = {}): Promise<
		DataProducer<DataProducerAppData>
	> {
		logger.debug('produceData()');

		if (id && this.dataProducers.has(id)) {
			throw new TypeError(`a DataProducer with same id "${id}" already exists`);
		} else if (appData && typeof appData !== 'object') {
			throw new TypeError('if given, appData must be an object');
		}

		let type: DataProducerType;

		// Clone given SCTP stream parameters to not modify input data.
		let clonedSctpStreamParameters = utils.clone<
			SctpStreamParameters | undefined
		>(sctpStreamParameters);

		// If this is not a DirectTransport, sctpStreamParameters are required.
		if (this.type !== 'direct') {
			type = 'sctp';

			// This may throw.
			ortc.validateAndNormalizeSctpStreamParameters(
				clonedSctpStreamParameters!
			);
		}
		// If this is a DirectTransport, sctpStreamParameters must not be given.
		else {
			type = 'direct';

			if (sctpStreamParameters) {
				logger.warn(
					'produceData() | sctpStreamParameters are ignored when producing data on a DirectTransport'
				);

				clonedSctpStreamParameters = undefined;
			}
		}

		const dataProducerId = id ?? utils.generateUUIDv4();
		const requestOffset = createProduceDataRequest({
			builder: this.channel.bufferBuilder,
			dataProducerId,
			type,
			sctpStreamParameters: clonedSctpStreamParameters,
			label,
			protocol,
			paused,
		});

		const response = await this.channel.request(
			FbsRequest.Method.TRANSPORT_PRODUCE_DATA,
			FbsRequest.Body.Transport_ProduceDataRequest,
			requestOffset,
			this.internal.transportId
		);

		/* Decode Response. */
		const produceDataResponse = new FbsDataProducer.DumpResponse();

		response.body(produceDataResponse);

		const dump = parseDataProducerDumpResponse(produceDataResponse);

		const dataProducer: DataProducer<DataProducerAppData> =
			new DataProducerImpl({
				internal: {
					...this.internal,
					dataProducerId,
				},
				data: {
					type: dump.type,
					sctpStreamParameters: dump.sctpStreamParameters,
					label: dump.label,
					protocol: dump.protocol,
				},
				channel: this.channel,
				paused,
				appData,
			});

		this.dataProducers.set(dataProducer.id, dataProducer);
		dataProducer.on('@close', () => {
			this.dataProducers.delete(dataProducer.id);
			this.emit('@dataproducerclose', dataProducer);
		});

		this.emit('@newdataproducer', dataProducer);

		// Emit observer event.
		this.#observer.safeEmit('newdataproducer', dataProducer);

		return dataProducer;
	}

	async consumeData<DataConsumerAppData extends AppData = AppData>({
		dataProducerId,
		ordered,
		maxPacketLifeTime,
		maxRetransmits,
		paused = false,
		subchannels,
		appData,
	}: DataConsumerOptions<DataConsumerAppData>): Promise<
		DataConsumer<DataConsumerAppData>
	> {
		logger.debug('consumeData()');

		if (!dataProducerId || typeof dataProducerId !== 'string') {
			throw new TypeError('missing dataProducerId');
		} else if (appData && typeof appData !== 'object') {
			throw new TypeError('if given, appData must be an object');
		}

		const dataProducer = this.getDataProducerById(dataProducerId);

		if (!dataProducer) {
			throw new NotFoundError(
				`DataProducer with id "${dataProducerId}" not found`
			);
		}

		let type: DataConsumerType;
		let sctpStreamParameters: SctpStreamParameters | undefined;
		let sctpStreamId: number | undefined;

		// If this is a DirectTransport, sctpStreamParameters must not be used.
		if (this.type === 'direct') {
			type = 'direct';

			if (
				ordered !== undefined ||
				maxPacketLifeTime !== undefined ||
				maxRetransmits !== undefined
			) {
				logger.warn(
					'consumeData() | ordered, maxPacketLifeTime and maxRetransmits are ignored when consuming data on a DirectTransport'
				);
			}
		}
		// If this is not a DirectTransport, use sctpStreamParameters from the
		// DataProducer (if type 'sctp') unless they are given in method parameters.
		// If the DataProducer is type 'sctp' and no sctpStreamParameters are given,
		// generate proper ones.
		else {
			type = 'sctp';

			// This may throw.
			sctpStreamId = this.allocateSctpStreamId();

			sctpStreamParameters = dataProducer.sctpStreamParameters
				? utils.clone<SctpStreamParameters>(dataProducer.sctpStreamParameters)
				: {
						streamId: sctpStreamId,
						ordered: true,
					};

			sctpStreamParameters.streamId = sctpStreamId;

			if (ordered !== undefined) {
				sctpStreamParameters.ordered = ordered;

				if (ordered) {
					sctpStreamParameters.maxPacketLifeTime = undefined;
					sctpStreamParameters.maxRetransmits = undefined;
				}
			}

			if (
				!ordered &&
				(maxPacketLifeTime !== undefined || maxRetransmits !== undefined)
			) {
				sctpStreamParameters.ordered = false;
				sctpStreamParameters.maxPacketLifeTime = maxPacketLifeTime;
				sctpStreamParameters.maxRetransmits = maxRetransmits;
			}
		}

		const { label, protocol } = dataProducer;
		const dataConsumerId = utils.generateUUIDv4();

		let response: FbsResponse;

		try {
			const requestOffset = createConsumeDataRequest({
				builder: this.channel.bufferBuilder,
				dataConsumerId,
				dataProducerId,
				type,
				sctpStreamParameters,
				label,
				protocol,
				paused,
				subchannels,
			});

			response = await this.channel.request(
				FbsRequest.Method.TRANSPORT_CONSUME_DATA,
				FbsRequest.Body.Transport_ConsumeDataRequest,
				requestOffset,
				this.internal.transportId
			);
		} catch (error) {
			// No DataConsumer will use the allocated SCTP stream id, so release it.
			if (this.#sctpStreamIds && sctpStreamId !== undefined) {
				this.#sctpStreamIds[sctpStreamId] = 0;
			}

			throw error;
		}

		/* Decode Response. */
		const consumeDataResponse = new FbsDataConsumer.DumpResponse();

		response.body(consumeDataResponse);

		const dump = parseDataConsumerDumpResponse(consumeDataResponse);

		const dataConsumer: DataConsumer<DataConsumerAppData> =
			new DataConsumerImpl({
				internal: {
					...this.internal,
					dataConsumerId,
				},
				data: {
					dataProducerId: dump.dataProducerId,
					type: dump.type,
					sctpStreamParameters: dump.sctpStreamParameters,
					label: dump.label,
					protocol: dump.protocol,
					bufferedAmountLowThreshold: dump.bufferedAmountLowThreshold,
				},
				channel: this.channel,
				paused: dump.paused,
				subchannels: dump.subchannels,
				dataProducerPaused: dump.dataProducerPaused,
				appData,
			});

		this.dataConsumers.set(dataConsumer.id, dataConsumer);
		dataConsumer.on('@close', () => {
			this.dataConsumers.delete(dataConsumer.id);

			if (this.#sctpStreamIds && sctpStreamId !== undefined) {
				this.#sctpStreamIds[sctpStreamId] = 0;
			}
		});
		dataConsumer.on('@dataproducerclose', () => {
			this.dataConsumers.delete(dataConsumer.id);

			if (this.#sctpStreamIds && sctpStreamId !== undefined) {
				this.#sctpStreamIds[sctpStreamId] = 0;
			}
		});

		// Emit observer event.
		this.#observer.safeEmit('newdataconsumer', dataConsumer);

		return dataConsumer;
	}

	async enableTraceEvent(types: TransportTraceEventType[] = []): Promise<void> {
		logger.debug('enableTraceEvent()');

		if (!Array.isArray(types)) {
			throw new TypeError('types must be an array');
		} else if (types.find(type => typeof type !== 'string')) {
			throw new TypeError('every type must be a string');
		}

		// Convert event types.
		const fbsEventTypes: FbsTransport.TraceEventType[] = [];

		for (const eventType of types) {
			try {
				fbsEventTypes.push(
					fbsConversions.transportTraceEventTypeToFbs(eventType)
				);
			} catch (error) {
				// Ignore invalid event types.
			}
		}

		/* Build Request. */
		const requestOffset = new FbsTransport.EnableTraceEventRequestT(
			fbsEventTypes
		).pack(this.channel.bufferBuilder);

		await this.channel.request(
			FbsRequest.Method.TRANSPORT_ENABLE_TRACE_EVENT,
			FbsRequest.Body.Transport_EnableTraceEventRequest,
			requestOffset,
			this.internal.transportId
		);
	}

	protected handleSctpNegotiatedCapabilities(
		sctpNegotiatedCapabilities: SctpNegotiatedCapabilities
	): void {
		this.#sctpNegotiatedMaxOutboundStreams =
			sctpNegotiatedCapabilities.negotiatedMaxOutboundStreams;
	}

	private allocateSctpStreamId(): number {
		if (!this.#sctpStreamIds) {
			// Allocate a buffer with 65535 elements set to 0.
			// Notice that 65535 is the maximum number of streams in a SCTP
			// association.
			this.#sctpStreamIds = Buffer.alloc(65535, 0);
		}

		// It may happen that the SCTP association is connected after having
		// created many DataConsumers and hence some of them could have
		// exceeded the max number of SCTP outgoing streams.
		//
		// NOTE: This is not an issue in real world because nowadays all the
		// WebRTC browsers negotiate 65535 (max value) for their inbound
		// number of streams and mediasoup always negotiates 65565 (max value)
		// for its outbound number of streams.
		if (
			this.#sctpNegotiatedMaxOutboundStreams !== undefined &&
			this.#nextSctpStreamId + 1 > this.#sctpNegotiatedMaxOutboundStreams
		) {
			logger.warn(
				`SCTP negotiated max outbound streams is higher than current next SCTP streamId + 1, resetting it to 0`
			);

			this.#nextSctpStreamId = 0;
		}

		let sctpStreamId;

		for (let idx = 0; idx < this.#sctpStreamIds.length; ++idx) {
			sctpStreamId =
				(this.#nextSctpStreamId + idx) % this.#sctpStreamIds.length;

			if (this.#sctpStreamIds[sctpStreamId] === 0) {
				this.#sctpStreamIds[sctpStreamId] = 1;
				this.#nextSctpStreamId = sctpStreamId + 1;

				return sctpStreamId;
			}
		}

		throw new Error('no sctpStreamId available');
	}
}

export function parseBaseTransportDump(
	binary: FbsTransport.Dump
): BaseTransportDump {
	// Retrieve producerIds.
	const producerIds = fbsConversions.vectorFromFbs<string>(
		binary,
		'producerIds'
	);
	// Retrieve consumerIds.
	const consumerIds = fbsConversions.vectorFromFbs<string>(
		binary,
		'consumerIds'
	);
	// Retrieve map SSRC consumerId.
	const mapSsrcConsumerId = fbsConversions.uint32StringVectorFromFbs(
		binary,
		'mapSsrcConsumerId'
	);
	// Retrieve map RTX SSRC consumerId.
	const mapRtxSsrcConsumerId = fbsConversions.uint32StringVectorFromFbs(
		binary,
		'mapRtxSsrcConsumerId'
	);
	// Retrieve dataProducerIds.
	const dataProducerIds = fbsConversions.vectorFromFbs<string>(
		binary,
		'dataProducerIds'
	);
	// Retrieve dataConsumerIds.
	const dataConsumerIds = fbsConversions.vectorFromFbs<string>(
		binary,
		'dataConsumerIds'
	);
	// Retrieve recvRtpHeaderExtesions.
	const recvRtpHeaderExtensions = fbsConversions.recvRtpHeaderExtensionsFromFbs(
		binary.recvRtpHeaderExtensions()!
	);
	// Retrieve RtpListener.
	const rtpListener = parseRtpListenerDump(binary.rtpListener()!);

	// Retrieve SctpParameters.
	const fbsSctpParameters = binary.sctpParameters();
	let sctpParameters: SctpParameters | undefined;

	if (fbsSctpParameters) {
		sctpParameters = fbsConversions.sctpParametersFromFbs(fbsSctpParameters);
	}

	// Retrieve sctpState.
	const sctpState =
		binary.sctpState() === null
			? undefined
			: fbsConversions.sctpStateFromFbs(binary.sctpState()!);

	// Retrieve sctpNegotiatedCapabilities.
	const sctpNegotiatedCapabilities = binary.sctpNegotiatedCapabilities()
		? parseSctpNegotiatedCapabilitiesDump(binary.sctpNegotiatedCapabilities()!)
		: undefined;

	// Retrieve sctpListener.
	const sctpListener = binary.sctpListener()
		? parseSctpListenerDump(binary.sctpListener()!)
		: undefined;

	// Retrieve traceEventTypes.
	const traceEventTypes = fbsConversions.vectorFromFbs<TransportTraceEventType>(
		binary,
		'traceEventTypes',
		fbsConversions.transportTraceEventTypeFromFbs
	);

	return {
		id: binary.id()!,
		producerIds: producerIds,
		consumerIds: consumerIds,
		mapSsrcConsumerId: mapSsrcConsumerId,
		mapRtxSsrcConsumerId: mapRtxSsrcConsumerId,
		dataProducerIds: dataProducerIds,
		dataConsumerIds: dataConsumerIds,
		recvRtpHeaderExtensions: recvRtpHeaderExtensions,
		rtpListener: rtpListener,
		maxSendMessageSize: binary.maxSendMessageSize(),
		maxReceiveMessageSize: binary.maxReceiveMessageSize(),
		sctpParameters: sctpParameters,
		sctpState: sctpState,
		sctpNegotiatedCapabilities: sctpNegotiatedCapabilities,
		sctpListener: sctpListener,
		traceEventTypes: traceEventTypes,
	};
}

function createProduceRequest({
	builder,
	producerId,
	kind,
	rtpParameters,
	rtpMapping,
	paused,
	keyFrameRequestDelay,
	enableMediasoupPacketIdHeaderExtension,
}: {
	builder: flatbuffers.Builder;
	producerId: string;
	kind: MediaKind;
	rtpParameters: RtpParameters;
	rtpMapping: ortc.RtpCodecsEncodingsMapping;
	paused: boolean;
	keyFrameRequestDelay?: number;
	enableMediasoupPacketIdHeaderExtension?: boolean;
}): number {
	const producerIdOffset = builder.createString(producerId);
	const rtpParametersOffset = fbsConversions.rtpParametersToFbs(
		builder,
		rtpParameters
	);
	const rtpMappingOffset = fbsConversions.rtpMappingToFbs(builder, rtpMapping);

	FbsTransport.ProduceRequest.startProduceRequest(builder);
	FbsTransport.ProduceRequest.addProducerId(builder, producerIdOffset);
	FbsTransport.ProduceRequest.addKind(
		builder,
		kind === 'audio' ? FbsMediaKind.AUDIO : FbsMediaKind.VIDEO
	);
	FbsTransport.ProduceRequest.addRtpParameters(builder, rtpParametersOffset);
	FbsTransport.ProduceRequest.addRtpMapping(builder, rtpMappingOffset);
	FbsTransport.ProduceRequest.addPaused(builder, paused);
	FbsTransport.ProduceRequest.addKeyFrameRequestDelay(
		builder,
		keyFrameRequestDelay ?? 0
	);
	FbsTransport.ProduceRequest.addEnableMediasoupPacketIdHeaderExtension(
		builder,
		enableMediasoupPacketIdHeaderExtension ?? false
	);

	return FbsTransport.ProduceRequest.endProduceRequest(builder);
}

function createConsumeRequest({
	builder,
	producer,
	consumerId,
	rtpParameters,
	paused,
	preferredLayers,
	ignoreDtx,
	pipe,
}: {
	builder: flatbuffers.Builder;
	producer: Producer;
	consumerId: string;
	rtpParameters: RtpParameters;
	paused: boolean;
	preferredLayers?: ConsumerLayers;
	ignoreDtx?: boolean;
	pipe: boolean;
}): number {
	const rtpParametersOffset = fbsConversions.rtpParametersToFbs(
		builder,
		rtpParameters
	);
	const consumerIdOffset = builder.createString(consumerId);
	const producerIdOffset = builder.createString(producer.id);
	let consumableRtpEncodingsOffset: number | undefined;
	let preferredLayersOffset: number | undefined;

	if (producer.consumableRtpParameters.encodings) {
		consumableRtpEncodingsOffset = fbsConversions.rtpEncodingParametersToFbs(
			builder,
			producer.consumableRtpParameters.encodings
		);
	}

	if (preferredLayers) {
		FbsConsumer.ConsumerLayers.startConsumerLayers(builder);
		FbsConsumer.ConsumerLayers.addSpatialLayer(
			builder,
			preferredLayers.spatialLayer
		);

		if (preferredLayers.temporalLayer !== undefined) {
			FbsConsumer.ConsumerLayers.addTemporalLayer(
				builder,
				preferredLayers.temporalLayer
			);
		}

		preferredLayersOffset =
			FbsConsumer.ConsumerLayers.endConsumerLayers(builder);
	}

	const ConsumeRequest = FbsTransport.ConsumeRequest;

	// Create Consume Request.
	ConsumeRequest.startConsumeRequest(builder);
	ConsumeRequest.addConsumerId(builder, consumerIdOffset);
	ConsumeRequest.addProducerId(builder, producerIdOffset);
	ConsumeRequest.addKind(
		builder,
		producer.kind === 'audio' ? FbsMediaKind.AUDIO : FbsMediaKind.VIDEO
	);
	ConsumeRequest.addRtpParameters(builder, rtpParametersOffset);
	ConsumeRequest.addType(
		builder,
		pipe
			? FbsRtpParameters.Type.PIPE
			: fbsConversions.producerTypeToFbs(producer.type)
	);

	if (consumableRtpEncodingsOffset) {
		ConsumeRequest.addConsumableRtpEncodings(
			builder,
			consumableRtpEncodingsOffset
		);
	}

	ConsumeRequest.addPaused(builder, paused);

	if (preferredLayersOffset) {
		ConsumeRequest.addPreferredLayers(builder, preferredLayersOffset);
	}

	ConsumeRequest.addIgnoreDtx(builder, Boolean(ignoreDtx));

	return ConsumeRequest.endConsumeRequest(builder);
}

function createProduceDataRequest({
	builder,
	dataProducerId,
	type,
	sctpStreamParameters,
	label,
	protocol,
	paused,
}: {
	builder: flatbuffers.Builder;
	dataProducerId: string;
	type: DataProducerType;
	sctpStreamParameters?: SctpStreamParameters;
	label: string;
	protocol: string;
	paused: boolean;
}): number {
	const dataProducerIdOffset = builder.createString(dataProducerId);
	const labelOffset = builder.createString(label);
	const protocolOffset = builder.createString(protocol);

	let sctpStreamParametersOffset = 0;

	if (sctpStreamParameters) {
		sctpStreamParametersOffset = fbsConversions.sctpStreamParametersToFbs(
			builder,
			sctpStreamParameters
		);
	}

	FbsTransport.ProduceDataRequest.startProduceDataRequest(builder);
	FbsTransport.ProduceDataRequest.addDataProducerId(
		builder,
		dataProducerIdOffset
	);
	FbsTransport.ProduceDataRequest.addType(builder, dataProducerTypeToFbs(type));

	if (sctpStreamParametersOffset) {
		FbsTransport.ProduceDataRequest.addSctpStreamParameters(
			builder,
			sctpStreamParametersOffset
		);
	}

	FbsTransport.ProduceDataRequest.addLabel(builder, labelOffset);
	FbsTransport.ProduceDataRequest.addProtocol(builder, protocolOffset);
	FbsTransport.ProduceDataRequest.addPaused(builder, paused);

	return FbsTransport.ProduceDataRequest.endProduceDataRequest(builder);
}

function createConsumeDataRequest({
	builder,
	dataConsumerId,
	dataProducerId,
	type,
	sctpStreamParameters,
	label,
	protocol,
	paused,
	subchannels = [],
}: {
	builder: flatbuffers.Builder;
	dataConsumerId: string;
	dataProducerId: string;
	type: DataConsumerType;
	sctpStreamParameters?: SctpStreamParameters;
	label: string;
	protocol: string;
	paused: boolean;
	subchannels?: number[];
}): number {
	const dataConsumerIdOffset = builder.createString(dataConsumerId);
	const dataProducerIdOffset = builder.createString(dataProducerId);
	const labelOffset = builder.createString(label);
	const protocolOffset = builder.createString(protocol);

	let sctpStreamParametersOffset = 0;

	if (sctpStreamParameters) {
		sctpStreamParametersOffset = fbsConversions.sctpStreamParametersToFbs(
			builder,
			sctpStreamParameters
		);
	}

	const subchannelsOffset =
		FbsTransport.ConsumeDataRequest.createSubchannelsVector(
			builder,
			subchannels
		);

	FbsTransport.ConsumeDataRequest.startConsumeDataRequest(builder);
	FbsTransport.ConsumeDataRequest.addDataConsumerId(
		builder,
		dataConsumerIdOffset
	);
	FbsTransport.ConsumeDataRequest.addDataProducerId(
		builder,
		dataProducerIdOffset
	);
	FbsTransport.ConsumeDataRequest.addType(builder, dataConsumerTypeToFbs(type));

	if (sctpStreamParametersOffset) {
		FbsTransport.ConsumeDataRequest.addSctpStreamParameters(
			builder,
			sctpStreamParametersOffset
		);
	}

	FbsTransport.ConsumeDataRequest.addLabel(builder, labelOffset);
	FbsTransport.ConsumeDataRequest.addProtocol(builder, protocolOffset);
	FbsTransport.ConsumeDataRequest.addPaused(builder, paused);
	FbsTransport.ConsumeDataRequest.addSubchannels(builder, subchannelsOffset);

	return FbsTransport.ConsumeDataRequest.endConsumeDataRequest(builder);
}

function parseRtpListenerDump(
	binary: FbsTransport.RtpListener
): RtpListenerDump {
	// Retrieve ssrcTable.
	const ssrcTable = fbsConversions.uint32StringVectorFromFbs(
		binary,
		'ssrcTable'
	);
	// Retrieve midTable.
	const midTable = fbsConversions.uint32StringVectorFromFbs(binary, 'midTable');
	// Retrieve ridTable.
	const ridTable = fbsConversions.uint32StringVectorFromFbs(binary, 'ridTable');

	return {
		ssrcTable,
		midTable,
		ridTable,
	};
}

function parseSctpListenerDump(
	binary: FbsTransport.SctpListener
): SctpListenerDump {
	// Retrieve streamIdTable.
	const streamIdTable = fbsConversions.uint32StringVectorFromFbs(
		binary,
		'streamIdTable'
	);

	return { streamIdTable };
}

function parseSctpNegotiatedCapabilitiesDump(
	binary: FbsSctpNegotiatedCapabilities
): SctpNegotiatedCapabilities {
	return {
		negotiatedMaxOutboundStreams: binary.negotiatedMaxOutboundStreams(),
		negotiatedMaxInboundStreams: binary.negotiatedMaxInboundStreams(),
	};
}
