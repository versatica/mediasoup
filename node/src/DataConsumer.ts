import { Logger } from './Logger';
import { EnhancedEventEmitter } from './enhancedEvents';
import type {
	DataConsumer,
	DataConsumerType,
	DataConsumerDump,
	DataConsumerEvents,
	DataConsumerObserver,
	DataConsumerObserverEvents,
} from './DataConsumerTypes';
import { Channel } from './Channel';
import type { TransportInternal } from './Transport';
import type { SctpStreamParameters } from './sctpParametersTypes';
import type { DataConsumerStats } from './statsTypes';
import type { AppData } from './types';
import * as utils from './utils';
import * as fbsConversions from './fbsConversions';
import type { ChannelNotification as FbsChannelNotification } from './fbs/channel/channel-notification';
import { ChannelNotificationBody as FbsChannelNotificationBody } from './fbs/channel/channel-notification-body';
import { ChannelRequestBody as FbsChannelRequestBody } from './fbs/channel/channel-request-body';
import { DataConsumerAddSubchannelRequest as FbsDataConsumerAddSubchannelRequest } from './fbs/rtc/data-consumer-add-subchannel-request';
import { DataConsumerAddSubchannelResponse as FbsDataConsumerAddSubchannelResponse } from './fbs/rtc/data-consumer-add-subchannel-response';
import { DataConsumerBufferedAmountLowNotification as FbsDataConsumerBufferedAmountLowNotification } from './fbs/rtc/data-consumer-buffered-amount-low-notification';
import { DataConsumerDump as FbsDataConsumerDump } from './fbs/rtc/data-consumer-dump';
import { DataConsumerDumpRequest as FbsDataConsumerDumpRequest } from './fbs/rtc/data-consumer-dump-request';
import { DataConsumerGetBufferedAmountRequest as FbsDataConsumerGetBufferedAmountRequest } from './fbs/rtc/data-consumer-get-buffered-amount-request';
import { DataConsumerGetBufferedAmountResponse as FbsDataConsumerGetBufferedAmountResponse } from './fbs/rtc/data-consumer-get-buffered-amount-response';
import { DataConsumerGetStatsRequest as FbsDataConsumerGetStatsRequest } from './fbs/rtc/data-consumer-get-stats-request';
import { DataConsumerMessageNotification as FbsDataConsumerMessageNotification } from './fbs/rtc/data-consumer-message-notification';
import { DataConsumerPauseRequest as FbsDataConsumerPauseRequest } from './fbs/rtc/data-consumer-pause-request';
import { DataConsumerRemoveSubchannelRequest as FbsDataConsumerRemoveSubchannelRequest } from './fbs/rtc/data-consumer-remove-subchannel-request';
import { DataConsumerRemoveSubchannelResponse as FbsDataConsumerRemoveSubchannelResponse } from './fbs/rtc/data-consumer-remove-subchannel-response';
import { DataConsumerResumeRequest as FbsDataConsumerResumeRequest } from './fbs/rtc/data-consumer-resume-request';
import { DataConsumerSendRequest as FbsDataConsumerSendRequest } from './fbs/rtc/data-consumer-send-request';
import { DataConsumerSendResponse as FbsDataConsumerSendResponse } from './fbs/rtc/data-consumer-send-response';
import { DataConsumerSetBufferedAmountLowThresholdRequest as FbsDataConsumerSetBufferedAmountLowThresholdRequest } from './fbs/rtc/data-consumer-set-buffered-amount-low-threshold-request';
import { DataConsumerSetSubchannelsRequestT as FbsDataConsumerSetSubchannelsRequestT } from './fbs/rtc/data-consumer-set-subchannels-request';
import { DataConsumerSetSubchannelsResponse as FbsDataConsumerSetSubchannelsResponse } from './fbs/rtc/data-consumer-set-subchannels-response';
import { DataConsumerType as FbsDataConsumerType } from './fbs/rtc/data-consumer-type';
import { StatsCollectorGetStatsResponse as FbsStatsCollectorGetStatsResponse } from './fbs/rtc/stats-collector-get-stats-response';
import { TransportCloseDataConsumerRequestT as FbsTransportCloseDataConsumerRequestT } from './fbs/rtc/transport-close-data-consumer-request';

type DataConsumerInternal = TransportInternal & {
	dataConsumerId: string;
};

type DataConsumerData = {
	dataProducerId: string;
	type: DataConsumerType;
	sctpStreamParameters?: SctpStreamParameters;
	label: string;
	protocol: string;
	bufferedAmountLowThreshold: number;
};

const logger = new Logger('DataConsumer');

export class DataConsumerImpl<DataConsumerAppData extends AppData = AppData>
	extends EnhancedEventEmitter<DataConsumerEvents>
	implements DataConsumer
{
	// Internal data.
	readonly #internal: DataConsumerInternal;

	// DataConsumer data.
	readonly #data: DataConsumerData;

	// Channel instance.
	readonly #channel: Channel;

	// Closed flag.
	#closed = false;

	// Paused flag.
	#paused = false;

	// Associated DataProducer paused flag.
	#dataProducerPaused = false;

	// Subchannels subscribed to.
	#subchannels: number[];

	// Custom app data.
	#appData: DataConsumerAppData;

	// Observer instance.
	readonly #observer: DataConsumerObserver =
		new EnhancedEventEmitter<DataConsumerObserverEvents>();

	constructor({
		internal,
		data,
		channel,
		paused,
		dataProducerPaused,
		subchannels,
		appData,
	}: {
		internal: DataConsumerInternal;
		data: DataConsumerData;
		channel: Channel;
		paused: boolean;
		dataProducerPaused: boolean;
		subchannels: number[];
		appData?: DataConsumerAppData;
	}) {
		super();

		logger.debug('constructor()');

		this.#internal = internal;
		this.#data = data;
		this.#channel = channel;
		this.#paused = paused;
		this.#dataProducerPaused = dataProducerPaused;
		this.#subchannels = subchannels;
		this.#appData = appData ?? ({} as DataConsumerAppData);

		this.handleWorkerNotifications();
		this.handleListenerError();
	}

	get id(): string {
		return this.#internal.dataConsumerId;
	}

	get dataProducerId(): string {
		return this.#data.dataProducerId;
	}

	get closed(): boolean {
		return this.#closed;
	}

	get type(): DataConsumerType {
		return this.#data.type;
	}

	get sctpStreamParameters(): SctpStreamParameters | undefined {
		return utils.clone(this.#data.sctpStreamParameters);
	}

	get label(): string {
		return this.#data.label;
	}

	get protocol(): string {
		return this.#data.protocol;
	}

	get paused(): boolean {
		return this.#paused;
	}

	get dataProducerPaused(): boolean {
		return this.#dataProducerPaused;
	}

	get subchannels(): number[] {
		return Array.from(this.#subchannels);
	}

	get appData(): DataConsumerAppData {
		return this.#appData;
	}

	set appData(appData: DataConsumerAppData) {
		this.#appData = appData;
	}

	get observer(): DataConsumerObserver {
		return this.#observer;
	}

	close(): void {
		if (this.#closed) {
			return;
		}

		logger.debug('close()');

		this.#closed = true;

		// Remove notification subscriptions.
		this.#channel.removeAllListeners(this.#internal.dataConsumerId);

		/* Build Request. */
		const requestOffset = new FbsTransportCloseDataConsumerRequestT(
			this.#internal.dataConsumerId
		).pack(this.#channel.bufferBuilder);

		this.#channel
			.request(
				FbsChannelRequestBody.TransportCloseDataConsumer,
				requestOffset,
				this.#internal.transportId
			)
			.catch(() => {});

		this.emit('@close');

		// Emit observer event.
		this.#observer.safeEmit('close');
	}

	transportClosed(): void {
		if (this.#closed) {
			return;
		}

		logger.debug('transportClosed()');

		this.#closed = true;

		// Remove notification subscriptions.
		this.#channel.removeAllListeners(this.#internal.dataConsumerId);

		this.safeEmit('transportclose');

		// Emit observer event.
		this.#observer.safeEmit('close');
	}

	async dump(): Promise<DataConsumerDump> {
		logger.debug('dump()');

		const response = await this.#channel.request(
			FbsChannelRequestBody.DataConsumerDump,
			FbsDataConsumerDumpRequest.createDataConsumerDumpRequest(
				this.#channel.bufferBuilder
			),
			this.#internal.dataConsumerId
		);

		/* Decode Response. */
		const dumpResponse = new FbsDataConsumerDump();

		response.body(dumpResponse);

		return parseDataConsumerDumpResponse(dumpResponse);
	}

	async getStats(): Promise<DataConsumerStats[]> {
		logger.debug('getStats()');

		const response = await this.#channel.request(
			FbsChannelRequestBody.DataConsumerGetStats,
			FbsDataConsumerGetStatsRequest.createDataConsumerGetStatsRequest(
				this.#channel.bufferBuilder
			),
			this.#internal.dataConsumerId
		);

		/* Decode Response. */
		const data = new FbsStatsCollectorGetStatsResponse();

		response.body(data);

		return fbsConversions.statsFromFbs<DataConsumerStats>(data);
	}

	async pause(): Promise<void> {
		logger.debug('pause()');

		await this.#channel.request(
			FbsChannelRequestBody.DataConsumerPause,
			FbsDataConsumerPauseRequest.createDataConsumerPauseRequest(
				this.#channel.bufferBuilder
			),
			this.#internal.dataConsumerId
		);

		const wasPaused = this.#paused;

		this.#paused = true;

		// Emit observer event.
		if (!wasPaused && !this.#dataProducerPaused) {
			this.#observer.safeEmit('pause');
		}
	}

	async resume(): Promise<void> {
		logger.debug('resume()');

		await this.#channel.request(
			FbsChannelRequestBody.DataConsumerResume,
			FbsDataConsumerResumeRequest.createDataConsumerResumeRequest(
				this.#channel.bufferBuilder
			),
			this.#internal.dataConsumerId
		);

		const wasPaused = this.#paused;

		this.#paused = false;

		// Emit observer event.
		if (wasPaused && !this.#dataProducerPaused) {
			this.#observer.safeEmit('resume');
		}
	}

	async setBufferedAmountLowThreshold(threshold: number): Promise<void> {
		logger.debug(`setBufferedAmountLowThreshold() [threshold:${threshold}]`);

		/* Build Request. */
		const requestOffset =
			FbsDataConsumerSetBufferedAmountLowThresholdRequest.createDataConsumerSetBufferedAmountLowThresholdRequest(
				this.#channel.bufferBuilder,
				threshold
			);

		await this.#channel.request(
			FbsChannelRequestBody.DataConsumerSetBufferedAmountLowThreshold,
			requestOffset,
			this.#internal.dataConsumerId
		);
	}

	async getBufferedAmount(): Promise<number> {
		logger.debug('getBufferedAmount()');

		const response = await this.#channel.request(
			FbsChannelRequestBody.DataConsumerGetBufferedAmount,
			FbsDataConsumerGetBufferedAmountRequest.createDataConsumerGetBufferedAmountRequest(
				this.#channel.bufferBuilder
			),
			this.#internal.dataConsumerId
		);

		const data = new FbsDataConsumerGetBufferedAmountResponse();

		response.body(data);

		return data.bufferedAmount();
	}

	async send(message: string | Buffer, ppid?: number): Promise<number> {
		if (typeof message !== 'string' && !Buffer.isBuffer(message)) {
			throw new TypeError('message must be a string or a Buffer');
		}

		/*
		 * +-------------------------------+----------+
		 * | Value                         | SCTP     |
		 * |                               | PPID     |
		 * +-------------------------------+----------+
		 * | WebRTC String                 | 51       |
		 * | WebRTC Binary Partial         | 52       |
		 * | (Deprecated)                  |          |
		 * | WebRTC Binary                 | 53       |
		 * | WebRTC String Partial         | 54       |
		 * | (Deprecated)                  |          |
		 * | WebRTC String Empty           | 56       |
		 * | WebRTC Binary Empty           | 57       |
		 * +-------------------------------+----------+
		 */

		if (typeof ppid !== 'number') {
			ppid =
				typeof message === 'string'
					? message.length > 0
						? 51
						: 56
					: message.length > 0
						? 53
						: 57;
		}

		// Ensure we honor PPIDs.
		if (ppid === 56) {
			message = ' ';
		} else if (ppid === 57) {
			message = Buffer.alloc(1);
		}

		const builder = this.#channel.bufferBuilder;

		if (typeof message === 'string') {
			message = Buffer.from(message);
		}

		const dataOffset = FbsDataConsumerSendRequest.createDataVector(
			builder,
			message
		);

		const requestOffset =
			FbsDataConsumerSendRequest.createDataConsumerSendRequest(
				builder,
				ppid,
				dataOffset
			);

		const response = await this.#channel.request(
			FbsChannelRequestBody.DataConsumerSend,
			requestOffset,
			this.#internal.dataConsumerId
		);

		const data = new FbsDataConsumerSendResponse();

		response.body(data);

		return data.bufferedAmount();
	}

	async setSubchannels(subchannels: number[]): Promise<void> {
		logger.debug('setSubchannels()');

		/* Build Request. */
		const requestOffset = new FbsDataConsumerSetSubchannelsRequestT(
			subchannels
		).pack(this.#channel.bufferBuilder);

		const response = await this.#channel.request(
			FbsChannelRequestBody.DataConsumerSetSubchannels,
			requestOffset,
			this.#internal.dataConsumerId
		);

		/* Decode Response. */
		const data = new FbsDataConsumerSetSubchannelsResponse();

		response.body(data);

		// Update subchannels.
		this.#subchannels = fbsConversions.vectorFromFbs(data, 'subchannels');
	}

	async addSubchannel(subchannel: number): Promise<void> {
		logger.debug('addSubchannel()');

		/* Build Request. */
		const requestOffset =
			FbsDataConsumerAddSubchannelRequest.createDataConsumerAddSubchannelRequest(
				this.#channel.bufferBuilder,
				subchannel
			);

		const response = await this.#channel.request(
			FbsChannelRequestBody.DataConsumerAddSubchannel,
			requestOffset,
			this.#internal.dataConsumerId
		);

		/* Decode Response. */
		const data = new FbsDataConsumerAddSubchannelResponse();

		response.body(data);

		// Update subchannels.
		this.#subchannels = fbsConversions.vectorFromFbs(data, 'subchannels');
	}

	async removeSubchannel(subchannel: number): Promise<void> {
		logger.debug('removeSubchannel()');

		/* Build Request. */
		const requestOffset =
			FbsDataConsumerRemoveSubchannelRequest.createDataConsumerRemoveSubchannelRequest(
				this.#channel.bufferBuilder,
				subchannel
			);

		const response = await this.#channel.request(
			FbsChannelRequestBody.DataConsumerRemoveSubchannel,
			requestOffset,
			this.#internal.dataConsumerId
		);

		/* Decode Response. */
		const data = new FbsDataConsumerRemoveSubchannelResponse();

		response.body(data);

		// Update subchannels.
		this.#subchannels = fbsConversions.vectorFromFbs(data, 'subchannels');
	}

	private handleWorkerNotifications(): void {
		this.#channel.on(
			this.#internal.dataConsumerId,
			(event: FbsChannelNotificationBody, data?: FbsChannelNotification) => {
				switch (event) {
					case FbsChannelNotificationBody.DataConsumerDataProducerClose: {
						if (this.#closed) {
							break;
						}

						this.#closed = true;

						// Remove notification subscriptions.
						this.#channel.removeAllListeners(this.#internal.dataConsumerId);

						this.emit('@dataproducerclose');
						this.safeEmit('dataproducerclose');

						// Emit observer event.
						this.#observer.safeEmit('close');

						break;
					}

					case FbsChannelNotificationBody.DataConsumerDataProducerPause: {
						if (this.#dataProducerPaused) {
							break;
						}

						this.#dataProducerPaused = true;

						this.safeEmit('dataproducerpause');

						// Emit observer event.
						if (!this.#paused) {
							this.#observer.safeEmit('pause');
						}

						break;
					}

					case FbsChannelNotificationBody.DataConsumerDataProducerResume: {
						if (!this.#dataProducerPaused) {
							break;
						}

						this.#dataProducerPaused = false;

						this.safeEmit('dataproducerresume');

						// Emit observer event.
						if (!this.#paused) {
							this.#observer.safeEmit('resume');
						}

						break;
					}

					case FbsChannelNotificationBody.DataConsumerSctpSendBufferFull: {
						this.safeEmit('sctpsendbufferfull');

						break;
					}

					case FbsChannelNotificationBody.DataConsumerBufferedAmountLow: {
						const notification =
							new FbsDataConsumerBufferedAmountLowNotification();

						data!.body(notification);

						const bufferedAmount = notification.bufferedAmount();

						this.safeEmit('bufferedamountlow', bufferedAmount);

						break;
					}

					case FbsChannelNotificationBody.DataConsumerMessage: {
						if (this.#closed) {
							break;
						}

						const notification = new FbsDataConsumerMessageNotification();

						data!.body(notification);

						this.safeEmit(
							'message',
							Buffer.from(notification.dataArray()!),
							notification.ppid()
						);

						break;
					}

					default: {
						logger.error(`ignoring unknown event "${event}"`);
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
			throw new TypeError('invalid DataConsumerType: ${type}');
		}
	}
}

function dataConsumerTypeFromFbs(type: FbsDataConsumerType): DataConsumerType {
	switch (type) {
		case FbsDataConsumerType.SCTP: {
			return 'sctp';
		}

		case FbsDataConsumerType.DIRECT: {
			return 'direct';
		}
	}
}

export function parseDataConsumerDumpResponse(
	data: FbsDataConsumerDump
): DataConsumerDump {
	return {
		id: data.id()!,
		dataProducerId: data.dataProducerId()!,
		type: dataConsumerTypeFromFbs(data.type()),
		sctpStreamParameters:
			data.sctpStreamParameters() !== null
				? fbsConversions.sctpStreamParametersFromFbs(
						data.sctpStreamParameters()!
					)
				: undefined,
		label: data.label()!,
		protocol: data.protocol()!,
		bufferedAmount: data.bufferedAmount(),
		bufferedAmountLowThreshold: data.bufferedAmountLowThreshold(),
		paused: data.paused(),
		dataProducerPaused: data.dataProducerPaused(),
		subchannels: fbsConversions.vectorFromFbs(data, 'subchannels'),
	};
}
