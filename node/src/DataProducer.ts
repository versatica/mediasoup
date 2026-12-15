import { Logger } from './Logger';
import { EnhancedEventEmitter } from './enhancedEvents';
import type {
	DataProducer,
	DataProducerType,
	DataProducerDump,
	DataProducerEvents,
	DataProducerObserver,
	DataProducerObserverEvents,
} from './DataProducerTypes';
import { Channel } from './Channel';
import type { TransportInternal } from './Transport';
import type { SctpStreamParameters } from './sctpParametersTypes';
import * as fbsConversions from './fbsConversions';
import type { DataProducerStats } from './statsTypes';
import type { AppData } from './types';
import * as utils from './utils';
import { ChannelNotificationBody as FbsChannelNotificationBody } from './fbs/channel/channel-notification-body';
import { ChannelRequestBody as FbsChannelRequestBody } from './fbs/channel/channel-request-body';
import { DataProducerDump as FbsDataProducerDump } from './fbs/rtc/data-producer-dump';
import { DataProducerDumpRequest as FbsDataProducerDumpRequest } from './fbs/rtc/data-producer-dump-request';
import { DataProducerGetStatsRequest as FbsDataProducerGetStatsRequest } from './fbs/rtc/data-producer-get-stats-request';
import { DataProducerPauseRequest as FbsDataProducerPauseRequest } from './fbs/rtc/data-producer-pause-request';
import { DataProducerResumeRequest as FbsDataProducerResumeRequest } from './fbs/rtc/data-producer-resume-request';
import { DataProducerSendNotification as FbsDataProducerSendNotification } from './fbs/rtc/data-producer-send-notification';
import { DataProducerType as FbsDataProducerType } from './fbs/rtc/data-producer-type';
import { StatsCollectorGetStatsResponse as FbsStatsCollectorGetStatsResponse } from './fbs/rtc/stats-collector-get-stats-response';
import { TransportCloseDataProducerRequestT as FbsTransportCloseDataProducerRequestT } from './fbs/rtc/transport-close-data-producer-request';

type DataProducerInternal = TransportInternal & {
	dataProducerId: string;
};

type DataProducerData = {
	type: DataProducerType;
	sctpStreamParameters?: SctpStreamParameters;
	label: string;
	protocol: string;
};

const logger = new Logger('DataProducer');

export class DataProducerImpl<DataProducerAppData extends AppData = AppData>
	extends EnhancedEventEmitter<DataProducerEvents>
	implements DataProducer
{
	// Internal data.
	readonly #internal: DataProducerInternal;

	// DataProducer data.
	readonly #data: DataProducerData;

	// Channel instance.
	readonly #channel: Channel;

	// Closed flag.
	#closed = false;

	// Paused flag.
	#paused = false;

	// Custom app data.
	#appData: DataProducerAppData;

	// Observer instance.
	readonly #observer: DataProducerObserver =
		new EnhancedEventEmitter<DataProducerObserverEvents>();

	constructor({
		internal,
		data,
		channel,
		paused,
		appData,
	}: {
		internal: DataProducerInternal;
		data: DataProducerData;
		channel: Channel;
		paused: boolean;
		appData?: DataProducerAppData;
	}) {
		super();

		logger.debug('constructor()');

		this.#internal = internal;
		this.#data = data;
		this.#channel = channel;
		this.#paused = paused;
		this.#appData = appData ?? ({} as DataProducerAppData);

		this.handleWorkerNotifications();
		this.handleListenerError();
	}

	get id(): string {
		return this.#internal.dataProducerId;
	}

	get closed(): boolean {
		return this.#closed;
	}

	get type(): DataProducerType {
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

	get appData(): DataProducerAppData {
		return this.#appData;
	}

	set appData(appData: DataProducerAppData) {
		this.#appData = appData;
	}

	get observer(): DataProducerObserver {
		return this.#observer;
	}

	close(): void {
		if (this.#closed) {
			return;
		}

		logger.debug('close()');

		this.#closed = true;

		// Remove notification subscriptions.
		this.#channel.removeAllListeners(this.#internal.dataProducerId);

		/* Build Request. */
		const requestOffset = new FbsTransportCloseDataProducerRequestT(
			this.#internal.dataProducerId
		).pack(this.#channel.bufferBuilder);

		this.#channel
			.request(
				FbsChannelRequestBody.TransportCloseDataProducer,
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
		this.#channel.removeAllListeners(this.#internal.dataProducerId);

		this.safeEmit('transportclose');

		// Emit observer event.
		this.#observer.safeEmit('close');
	}

	async dump(): Promise<DataProducerDump> {
		logger.debug('dump()');

		const response = await this.#channel.request(
			FbsChannelRequestBody.DataProducerDump,
			FbsDataProducerDumpRequest.createDataProducerDumpRequest(
				this.#channel.bufferBuilder
			),
			this.#internal.dataProducerId
		);

		/* Decode Response. */
		const produceResponse = new FbsDataProducerDump();

		response.body(produceResponse);

		return parseDataProducerDumpResponse(produceResponse);
	}

	async getStats(): Promise<DataProducerStats[]> {
		logger.debug('getStats()');

		const response = await this.#channel.request(
			FbsChannelRequestBody.DataProducerGetStats,
			FbsDataProducerGetStatsRequest.createDataProducerGetStatsRequest(
				this.#channel.bufferBuilder
			),
			this.#internal.dataProducerId
		);

		/* Decode Response. */
		const data = new FbsStatsCollectorGetStatsResponse();

		response.body(data);

		return fbsConversions.statsFromFbs<DataProducerStats>(data);
	}

	async pause(): Promise<void> {
		logger.debug('pause()');

		await this.#channel.request(
			FbsChannelRequestBody.DataProducerPause,
			FbsDataProducerPauseRequest.createDataProducerPauseRequest(
				this.#channel.bufferBuilder
			),
			this.#internal.dataProducerId
		);

		const wasPaused = this.#paused;

		this.#paused = true;

		// Emit observer event.
		if (!wasPaused) {
			this.#observer.safeEmit('pause');
		}
	}

	async resume(): Promise<void> {
		logger.debug('resume()');

		await this.#channel.request(
			FbsChannelRequestBody.DataProducerResume,
			FbsDataProducerResumeRequest.createDataProducerResumeRequest(
				this.#channel.bufferBuilder
			),
			this.#internal.dataProducerId
		);

		const wasPaused = this.#paused;

		this.#paused = false;

		// Emit observer event.
		if (wasPaused) {
			this.#observer.safeEmit('resume');
		}
	}

	send(
		message: string | Buffer,
		ppid?: number,
		subchannels?: number[],
		requiredSubchannel?: number,
		ignoredSubchannel?: number
	): void {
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

		const subchannelsOffset =
			FbsDataProducerSendNotification.createSubchannelsVector(
				builder,
				subchannels ?? []
			);

		if (typeof message === 'string') {
			message = Buffer.from(message);
		}

		const dataOffset = FbsDataProducerSendNotification.createDataVector(
			builder,
			message
		);

		const notificationOffset =
			FbsDataProducerSendNotification.createDataProducerSendNotification(
				builder,
				ppid,
				dataOffset,
				subchannelsOffset,
				requiredSubchannel ?? null,
				ignoredSubchannel ?? null
			);

		this.#channel.notify(
			FbsChannelNotificationBody.DataProducerSend,
			notificationOffset,
			this.#internal.dataProducerId
		);
	}

	private handleWorkerNotifications(): void {
		// No need to subscribe to any event.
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
			throw new TypeError('invalid DataConsumerType: ${type}');
		}
	}
}

function dataProducerTypeFromFbs(type: FbsDataProducerType): DataProducerType {
	switch (type) {
		case FbsDataProducerType.SCTP: {
			return 'sctp';
		}

		case FbsDataProducerType.DIRECT: {
			return 'direct';
		}
	}
}

export function parseDataProducerDumpResponse(
	data: FbsDataProducerDump
): DataProducerDump {
	return {
		id: data.id()!,
		type: dataProducerTypeFromFbs(data.type()),
		sctpStreamParameters:
			data.sctpStreamParameters() !== null
				? fbsConversions.sctpStreamParametersFromFbs(
						data.sctpStreamParameters()!
					)
				: undefined,
		label: data.label()!,
		protocol: data.protocol()!,
		paused: data.paused(),
	};
}
