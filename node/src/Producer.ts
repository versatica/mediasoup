import { Logger } from './Logger';
import { EnhancedEventEmitter } from './enhancedEvents';
import type {
	Producer,
	ProducerType,
	ProducerScore,
	ProducerVideoOrientation,
	ProducerDump,
	ProducerTraceEventType,
	ProducerTraceEventData,
	ProducerEvents,
	ProducerObserver,
	ProducerObserverEvents,
} from './ProducerTypes';
import { Channel } from './Channel';
import type { TransportInternal } from './Transport';
import type { MediaKind, RtpParameters } from './rtpParametersTypes';
import type {
	InboundRtpStats,
	RemoteOutboundRtpStats,
	CodecStats,
} from './statsTypes';
import type { AppData } from './types';
import * as utils from './utils';
import * as fbsConversions from './fbsConversions';
import type { ChannelNotification as FbsChannelNotification } from './fbs/channel/channel-notification';
import { ChannelNotificationBody as FbsChannelNotificationBody } from './fbs/channel/channel-notification-body';
import { ChannelRequestBody as FbsChannelRequestBody } from './fbs/channel/channel-request-body';
import { ProducerDump as FbsProducerDump } from './fbs/rtc/producer-dump';
import { ProducerDumpRequest as FbsProducerDumpRequest } from './fbs/rtc/producer-dump-request';
import { ProducerEnableTraceEventRequestT as FbsProducerEnableTraceEventRequestT } from './fbs/rtc/producer-enable-trace-event-request';
import { ProducerGetStatsRequest as FbsProducerGetStatsRequest } from './fbs/rtc/producer-get-stats-request';
import { ProducerPauseRequest as FbsProducerPauseRequest } from './fbs/rtc/producer-pause-request';
import { ProducerResumeRequest as FbsProducerResumeRequest } from './fbs/rtc/producer-resume-request';
import { ProducerScoreNotification as FbsProducerScoreNotification } from './fbs/rtc/producer-score-notification';
import { ProducerSendNotification as FbsProducerSendNotification } from './fbs/rtc/producer-send-notification';
import type { ProducerTraceEventType as FbsProducerTraceEventType } from './fbs/rtc/producer-trace-event-type';
import { ProducerTraceNotification as FbsProducerTraceNotification } from './fbs/rtc/producer-trace-notification';
import { ProducerVideoOrientationChangeNotification as FbsProducerVideoOrientationChangeNotification } from './fbs/rtc/producer-video-orientation-change-notification';
import { StatsCollectorGetStatsResponse as FbsStatsCollectorGetStatsResponse } from './fbs/rtc/stats-collector-get-stats-response';
import { TransportCloseProducerRequestT as FbsTransportCloseProducerRequestT } from './fbs/rtc/transport-close-producer-request';

type ProducerInternal = TransportInternal & {
	producerId: string;
};

const logger = new Logger('Producer');

type ProducerData = {
	kind: MediaKind;
	rtpParameters: RtpParameters;
	type: ProducerType;
	consumableRtpParameters: RtpParameters;
};

export class ProducerImpl<ProducerAppData extends AppData = AppData>
	extends EnhancedEventEmitter<ProducerEvents>
	implements Producer
{
	// Internal data.
	readonly #internal: ProducerInternal;

	// Producer data.
	readonly #data: ProducerData;

	// Channel instance.
	readonly #channel: Channel;

	// Closed flag.
	#closed = false;

	// Paused flag.
	#paused = false;

	// Custom app data.
	#appData: ProducerAppData;

	// Current score.
	#score: ProducerScore[] = [];

	// Observer instance.
	readonly #observer: ProducerObserver =
		new EnhancedEventEmitter<ProducerObserverEvents>();

	constructor({
		internal,
		data,
		channel,
		appData,
		paused,
	}: {
		internal: ProducerInternal;
		data: ProducerData;
		channel: Channel;
		appData?: ProducerAppData;
		paused: boolean;
	}) {
		super();

		logger.debug('constructor()');

		this.#internal = internal;
		this.#data = data;
		this.#channel = channel;
		this.#paused = paused;
		this.#appData = appData ?? ({} as ProducerAppData);

		this.handleWorkerNotifications();
		this.handleListenerError();
	}

	get id(): string {
		return this.#internal.producerId;
	}

	get closed(): boolean {
		return this.#closed;
	}

	get kind(): MediaKind {
		return this.#data.kind;
	}

	get rtpParameters(): RtpParameters {
		return utils.clone(this.#data.rtpParameters);
	}

	get type(): ProducerType {
		return this.#data.type;
	}

	get consumableRtpParameters(): RtpParameters {
		return utils.clone(this.#data.consumableRtpParameters);
	}

	get paused(): boolean {
		return this.#paused;
	}

	get score(): ProducerScore[] {
		return utils.clone(this.#score);
	}

	get appData(): ProducerAppData {
		return this.#appData;
	}

	set appData(appData: ProducerAppData) {
		this.#appData = appData;
	}

	get observer(): ProducerObserver {
		return this.#observer;
	}

	/**
	 * Just for testing purposes.
	 *
	 * @private
	 */
	get channelForTesting(): Channel {
		return this.#channel;
	}

	close(): void {
		if (this.#closed) {
			return;
		}

		logger.debug('close()');

		this.#closed = true;

		// Remove notification subscriptions.
		this.#channel.removeAllListeners(this.#internal.producerId);

		/* Build Request. */
		const requestOffset = new FbsTransportCloseProducerRequestT(
			this.#internal.producerId
		).pack(this.#channel.bufferBuilder);

		this.#channel
			.request(
				FbsChannelRequestBody.TransportCloseProducer,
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
		this.#channel.removeAllListeners(this.#internal.producerId);

		this.safeEmit('transportclose');

		// Emit observer event.
		this.#observer.safeEmit('close');
	}

	async dump(): Promise<ProducerDump> {
		logger.debug('dump()');

		const response = await this.#channel.request(
			FbsChannelRequestBody.ProducerDump,
			FbsProducerDumpRequest.createProducerDumpRequest(
				this.#channel.bufferBuilder
			),
			this.#internal.producerId
		);

		/* Decode Response. */
		const dumpResponse = new FbsProducerDump();

		response.body(dumpResponse);

		return parseProducerDump(dumpResponse);
	}

	async getStats(): Promise<
		(InboundRtpStats | RemoteOutboundRtpStats | CodecStats)[]
	> {
		logger.debug('getStats()');

		const response = await this.#channel.request(
			FbsChannelRequestBody.ProducerGetStats,
			FbsProducerGetStatsRequest.createProducerGetStatsRequest(
				this.#channel.bufferBuilder
			),
			this.#internal.producerId
		);

		/* Decode Response. */
		const data = new FbsStatsCollectorGetStatsResponse();

		response.body(data);

		return fbsConversions.statsFromFbs<
			InboundRtpStats | RemoteOutboundRtpStats | CodecStats
		>(data);
	}

	async pause(): Promise<void> {
		logger.debug('pause()');

		await this.#channel.request(
			FbsChannelRequestBody.ProducerPause,
			FbsProducerPauseRequest.createProducerPauseRequest(
				this.#channel.bufferBuilder
			),
			this.#internal.producerId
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
			FbsChannelRequestBody.ProducerResume,
			FbsProducerResumeRequest.createProducerResumeRequest(
				this.#channel.bufferBuilder
			),
			this.#internal.producerId
		);

		const wasPaused = this.#paused;

		this.#paused = false;

		// Emit observer event.
		if (wasPaused) {
			this.#observer.safeEmit('resume');
		}
	}

	async enableTraceEvent(types: ProducerTraceEventType[] = []): Promise<void> {
		logger.debug('enableTraceEvent()');

		if (!Array.isArray(types)) {
			throw new TypeError('types must be an array');
		}
		if (types.find(type => typeof type !== 'string')) {
			throw new TypeError('every type must be a string');
		}

		// Convert event types.
		const fbsEventTypes: FbsProducerTraceEventType[] = [];

		for (const eventType of types) {
			try {
				fbsEventTypes.push(
					fbsConversions.producerTraceEventTypeToFbs(eventType)
				);
			} catch (error) {
				logger.warn('enableTraceEvent() | [error:${error}]');
			}
		}

		/* Build Request. */
		const requestOffset = new FbsProducerEnableTraceEventRequestT(
			fbsEventTypes
		).pack(this.#channel.bufferBuilder);

		await this.#channel.request(
			FbsChannelRequestBody.ProducerEnableTraceEvent,
			requestOffset,
			this.#internal.producerId
		);
	}

	send(rtpPacket: Buffer): void {
		if (!Buffer.isBuffer(rtpPacket)) {
			throw new TypeError('rtpPacket must be a Buffer');
		}

		const builder = this.#channel.bufferBuilder;
		const dataOffset = FbsProducerSendNotification.createDataVector(
			builder,
			rtpPacket
		);
		const notificationOffset =
			FbsProducerSendNotification.createProducerSendNotification(
				builder,
				dataOffset
			);

		this.#channel.notify(
			FbsChannelNotificationBody.ProducerSend,
			notificationOffset,
			this.#internal.producerId
		);
	}

	private handleWorkerNotifications(): void {
		this.#channel.on(
			this.#internal.producerId,
			(event: FbsChannelNotificationBody, data?: FbsChannelNotification) => {
				switch (event) {
					case FbsChannelNotificationBody.ProducerScore: {
						const notification = new FbsProducerScoreNotification();

						data!.body(notification);

						const score: ProducerScore[] = fbsConversions.vectorFromFbs(
							notification,
							'scores',
							fbsConversions.producerScoreFromFbs
						);

						this.#score = score;

						this.safeEmit('score', score);

						// Emit observer event.
						this.#observer.safeEmit('score', score);

						break;
					}

					case FbsChannelNotificationBody.ProducerVideoOrientationChange: {
						const notification =
							new FbsProducerVideoOrientationChangeNotification();

						data!.body(notification);

						const videoOrientation: ProducerVideoOrientation =
							notification.unpack();

						this.safeEmit('videoorientationchange', videoOrientation);

						// Emit observer event.
						this.#observer.safeEmit('videoorientationchange', videoOrientation);

						break;
					}

					case FbsChannelNotificationBody.ProducerTrace: {
						const notification = new FbsProducerTraceNotification();

						data!.body(notification);

						const trace: ProducerTraceEventData =
							fbsConversions.producerTraceEventDataFromFbs(notification);

						this.safeEmit('trace', trace);

						// Emit observer event.
						this.#observer.safeEmit('trace', trace);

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

function parseProducerDump(data: FbsProducerDump): ProducerDump {
	return {
		id: data.id()!,
		kind: fbsConversions.mediaKindFromFbs(data.kind()),
		type: fbsConversions.producerTypeFromFbs(data.type()),
		rtpParameters: fbsConversions.rtpParametersFromFbs(data.rtpParameters()!),
		rtpMapping: fbsConversions.rtpMappingFromFbs(data.rtpMapping()!),
		rtpStreams: fbsConversions.vectorFromFbs(
			data,
			'rtpStreams',
			fbsConversions.rtpStreamRecvFromFbs
		),
		traceEventTypes: fbsConversions.vectorFromFbs<ProducerTraceEventType>(
			data,
			'traceEventTypes',
			fbsConversions.producerTraceEventTypeFromFbs
		),
		paused: data.paused(),
	};
}
