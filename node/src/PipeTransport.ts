import { Logger } from './Logger';
import { EnhancedEventEmitter } from './enhancedEvents';
import type {
	PipeConsumerOptions,
	PipeTransportDump,
	PipeTransportEvents,
	PipeTransportObserver,
	PipeTransportObserverEvents,
	PipeTransport,
} from './PipeTransportTypes';
import type { TransportTuple, Transport } from './TransportTypes';
import { TransportConstructorOptions, TransportImpl } from './Transport';
import type { ConsumerType, Consumer } from './ConsumerTypes';
import { ConsumerImpl } from './Consumer';
import type { SrtpParameters } from './srtpTypes';
import type {
	SctpState,
	SctpParameters,
	SctpNegotiatedCapabilities,
} from './sctpTypes';
import { NotFoundError } from './errors';
import type { AppData } from './types';
import * as utils from './utils';
import { generateUUIDv4 } from './utils';
import * as ortc from './ortc';
import * as fbsConversions from './fbsConversions';
import type { ChannelNotification as FbsChannelNotification } from './fbs/channel/channel-notification';
import { ChannelNotificationBody as FbsChannelNotificationBody } from './fbs/channel/channel-notification-body';
import { ChannelRequestBody as FbsChannelRequestBody } from './fbs/channel/channel-request-body';
import { PipeTransportConnectRequest as FbsPipeTransportConnectRequest } from './fbs/rtc/pipe-transport-connect-request';
import { PipeTransportConnectResponse as FbsPipeTransportConnectResponse } from './fbs/rtc/pipe-transport-connect-response';
import { PipeTransportDump as FbsPipeTransportDump } from './fbs/rtc/pipe-transport-dump';
import { RtpParametersType as FbsRtpParametersType } from './fbs/rtc/rtp/types/rtp-parameters-type';
import { TransportConsumeRequest as FbsTransportConsumeRequest } from './fbs/rtc/transport-consume-request';
import { TransportConsumeResponse as FbsTransportConsumeResponse } from './fbs/rtc/transport-consume-response';
import { TransportDumpRequest as FbsTransportDumpRequest } from './fbs/rtc/transport-dump-request';
import { TransportSctpNegotiatedCapabilitiesNotification as FbsTransportSctpNegotiatedCapabilitiesNotification } from './fbs/rtc/transport-sctp-negotiated-capabilities-notification';
import { TransportSctpStateChangeNotification as FbsTransportSctpStateChangeNotification } from './fbs/rtc/transport-sctp-state-change-notification';
import { TransportTraceNotification as FbsTransportTraceNotification } from './fbs/rtc/transport-trace-notification';

type PipeTransportConstructorOptions<PipeTransportAppData> =
	TransportConstructorOptions<PipeTransportAppData> & {
		data: PipeTransportData;
	};

export type PipeTransportData = {
	tuple: TransportTuple;
	sctpParameters?: SctpParameters;
	sctpState?: SctpState;
	sctpNegotiatedCapabilities?: SctpNegotiatedCapabilities;
	rtx: boolean;
	srtpParameters?: SrtpParameters;
};

const logger = new Logger('PipeTransport');

export class PipeTransportImpl<PipeTransportAppData extends AppData = AppData>
	extends TransportImpl<
		PipeTransportAppData,
		PipeTransportEvents,
		PipeTransportObserver
	>
	implements Transport, PipeTransport
{
	// PipeTransport data.
	readonly #data: PipeTransportData;

	constructor(options: PipeTransportConstructorOptions<PipeTransportAppData>) {
		const observer: PipeTransportObserver =
			new EnhancedEventEmitter<PipeTransportObserverEvents>();

		super(options, observer);

		logger.debug('constructor()');

		const { data } = options;

		this.#data = {
			tuple: data.tuple,
			sctpParameters: data.sctpParameters,
			sctpState: data.sctpState,
			rtx: data.rtx,
			srtpParameters: data.srtpParameters,
		};

		this.handleWorkerNotifications();
		this.handleListenerError();
	}

	get type(): 'pipe' {
		return 'pipe';
	}

	override get observer(): PipeTransportObserver {
		return super.observer;
	}

	get tuple(): TransportTuple {
		return utils.clone(this.#data.tuple);
	}

	get sctpParameters(): SctpParameters | undefined {
		return utils.clone(this.#data.sctpParameters);
	}

	get sctpState(): SctpState | undefined {
		return this.#data.sctpState;
	}

	get sctpNegotiatedCapabilities(): SctpNegotiatedCapabilities | undefined {
		return utils.clone(this.#data.sctpNegotiatedCapabilities);
	}

	get srtpParameters(): SrtpParameters | undefined {
		return utils.clone(this.#data.srtpParameters);
	}

	override close(): void {
		if (this.closed) {
			return;
		}

		if (this.#data.sctpState) {
			this.#data.sctpState = 'closed';
		}

		super.close();
	}

	override routerClosed(): void {
		if (this.closed) {
			return;
		}

		if (this.#data.sctpState) {
			this.#data.sctpState = 'closed';
		}

		super.routerClosed();
	}

	async dump(): Promise<PipeTransportDump> {
		logger.debug('dump()');

		const response = await this.channel.request(
			FbsChannelRequestBody.TransportDump,
			FbsTransportDumpRequest.createTransportDumpRequest(
				this.channel.bufferBuilder
			),
			this.internal.transportId
		);

		/* Decode Response. */
		const data = new FbsPipeTransportDump();

		response.body(data);

		return fbsConversions.pipeTransportDumpFromFbs(data);
	}

	async connect({
		ip,
		port,
		srtpParameters,
	}: {
		ip: string;
		port: number;
		srtpParameters?: SrtpParameters;
	}): Promise<void> {
		logger.debug('connect()');

		/* Build Request. */
		const builder = this.channel.bufferBuilder;
		let ipOffset = 0;
		let srtpParametersOffset = 0;

		if (ip) {
			ipOffset = builder.createString(ip);
		}

		if (srtpParameters) {
			srtpParametersOffset = fbsConversions.srtpParametersToFbs(
				builder,
				srtpParameters
			);
		}

		FbsPipeTransportConnectRequest.startPipeTransportConnectRequest(builder);
		FbsPipeTransportConnectRequest.addIp(builder, ipOffset);

		if (typeof port === 'number') {
			FbsPipeTransportConnectRequest.addPort(builder, port);
		}

		if (srtpParameters) {
			FbsPipeTransportConnectRequest.addSrtpParameters(
				builder,
				srtpParametersOffset
			);
		}

		const requestOffset =
			FbsPipeTransportConnectRequest.endPipeTransportConnectRequest(builder);

		// Wait for response.
		const response = await this.channel.request(
			FbsChannelRequestBody.PipeTransportConnect,
			requestOffset,
			this.internal.transportId
		);

		/* Decode Response. */
		const data = new FbsPipeTransportConnectResponse();

		response.body(data);

		// Update data.
		if (data.tuple()) {
			this.#data.tuple = fbsConversions.transportTupleFromFbs(data.tuple()!);
		}
	}

	override async consume<ConsumerAppData extends AppData = AppData>({
		producerId,
		appData,
	}: PipeConsumerOptions<ConsumerAppData>): Promise<Consumer<ConsumerAppData>> {
		logger.debug('consume()');

		if (!producerId || typeof producerId !== 'string') {
			throw new TypeError('missing producerId');
		} else if (appData && typeof appData !== 'object') {
			throw new TypeError('if given, appData must be an object');
		}

		const producer = this.getProducerById(producerId);

		if (!producer) {
			throw new NotFoundError(`Producer with id "${producerId}" not found`);
		}

		// This may throw.
		const rtpParameters = ortc.getPipeConsumerRtpParameters({
			consumableRtpParameters: producer.consumableRtpParameters,
			enableRtx: this.#data.rtx,
		});

		const consumerId = generateUUIDv4();

		/* Build Request. */
		const builder = this.channel.bufferBuilder;
		const producerIdOffset = builder.createString(producer.id);
		const consumerIdOffset = builder.createString(consumerId);
		const rtpParametersOffset = fbsConversions.rtpParametersToFbs(
			builder,
			rtpParameters
		);
		const consumableRtpEncodingsOffset =
			fbsConversions.rtpEncodingParametersToFbs(
				builder,
				producer.consumableRtpParameters.encodings
			);

		FbsTransportConsumeRequest.startTransportConsumeRequest(builder);
		FbsTransportConsumeRequest.addConsumerId(builder, consumerIdOffset);
		FbsTransportConsumeRequest.addProducerId(builder, producerIdOffset);
		FbsTransportConsumeRequest.addKind(
			builder,
			fbsConversions.mediaKindToFbs(producer.kind)
		);
		FbsTransportConsumeRequest.addRtpParameters(builder, rtpParametersOffset);
		FbsTransportConsumeRequest.addType(builder, FbsRtpParametersType.PIPE);
		FbsTransportConsumeRequest.addConsumableRtpEncodings(
			builder,
			consumableRtpEncodingsOffset
		);

		const requestOffset =
			FbsTransportConsumeRequest.endTransportConsumeRequest(builder);

		const response = await this.channel.request(
			FbsChannelRequestBody.TransportConsume,
			requestOffset,
			this.internal.transportId
		);

		/* Decode Response. */
		const consumeResponse = new FbsTransportConsumeResponse();

		response.body(consumeResponse);

		const data = {
			producerId,
			kind: producer.kind,
			rtpParameters,
			type: 'pipe' as ConsumerType,
		};

		const consumer: Consumer<ConsumerAppData> = new ConsumerImpl({
			internal: {
				...this.internal,
				consumerId,
			},
			data,
			channel: this.channel,
			appData,
			paused: consumeResponse.paused(),
			producerPaused: consumeResponse.producerPaused(),
			score: consumeResponse.score()
				? fbsConversions.consumerScoreFromFbs(consumeResponse.score()!)
				: undefined,
		});

		this.consumers.set(consumer.id, consumer);
		consumer.on('@close', () => this.consumers.delete(consumer.id));
		consumer.on('@producerclose', () => this.consumers.delete(consumer.id));

		// Emit observer event.
		this.observer.safeEmit('newconsumer', consumer);

		return consumer;
	}

	private handleWorkerNotifications(): void {
		this.channel.on(
			this.internal.transportId,
			(notification: FbsChannelNotification) => {
				switch (notification.bodyType()) {
					case FbsChannelNotificationBody.TransportSctpStateChange: {
						const sctpStateChangeNotification =
							new FbsTransportSctpStateChangeNotification();

						notification.body(sctpStateChangeNotification);

						const sctpState = fbsConversions.sctpStateFromFbs(
							sctpStateChangeNotification.sctpState()
						);

						this.#data.sctpState = sctpState;

						this.safeEmit('sctpstatechange', sctpState);

						// Emit observer event.
						this.observer.safeEmit('sctpstatechange', sctpState);

						break;
					}

					case FbsChannelNotificationBody.TransportSctpNegotiatedCapabilities: {
						const sctpNegotiatedCapabilitiesNotification =
							new FbsTransportSctpNegotiatedCapabilitiesNotification();

						notification.body(sctpNegotiatedCapabilitiesNotification);

						const sctpNegotiatedCapabilities: SctpNegotiatedCapabilities = {
							negotiatedMaxOutboundStreams:
								sctpNegotiatedCapabilitiesNotification
									.negotiatedCapabilities()!
									.negotiatedMaxOutboundStreams(),
							negotiatedMaxInboundStreams:
								sctpNegotiatedCapabilitiesNotification
									.negotiatedCapabilities()!
									.negotiatedMaxInboundStreams(),
						};

						this.#data.sctpNegotiatedCapabilities = sctpNegotiatedCapabilities;

						super.handleSctpNegotiatedCapabilities(sctpNegotiatedCapabilities);

						break;
					}

					case FbsChannelNotificationBody.TransportTrace: {
						const traceNotification = new FbsTransportTraceNotification();

						notification.body(traceNotification);

						const trace =
							fbsConversions.transportTraceEventDataFromFbs(traceNotification);

						this.safeEmit('trace', trace);

						// Emit observer event.
						this.observer.safeEmit('trace', trace);

						break;
					}

					default: {
						logger.error(
							`ignoring unknown event "${FbsChannelNotificationBody[notification.bodyType()]}"`
						);
					}
				}
			}
		);
	}

	private handleListenerError(): void {
		this.on('listenererror', (eventName, error) => {
			logger.error(
				`event listener threw an error [eventName:${eventName}]:`,
				error
			);
		});
	}
}
