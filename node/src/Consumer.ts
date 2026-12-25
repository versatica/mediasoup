import { Logger } from './Logger';
import { EnhancedEventEmitter } from './enhancedEvents';
import { Channel } from './Channel';
import type {
	ConsumerType,
	ConsumerScore,
	ConsumerLayers,
	ConsumerDump,
	ConsumerTraceEventType,
	ConsumerTraceEventData,
	ConsumerEvents,
	ConsumerObserver,
	ConsumerObserverEvents,
	Consumer,
} from './ConsumerTypes';
import type { TransportInternal } from './Transport';
import type { MediaKind, RtpParameters } from './rtpTypes';
import type {
	OutboundRtpStats,
	RemoteInboundRtpStats,
	CodecStats,
} from './statsTypes';
import type { AppData } from './types';
import * as utils from './utils';
import * as fbsConversions from './fbsConversions';
import type { ChannelNotification as FbsChannelNotification } from './fbs/channel/channel-notification';
import { ChannelNotificationBody as FbsChannelNotificationBody } from './fbs/channel/channel-notification-body';
import { ChannelRequestBody as FbsChannelRequestBody } from './fbs/channel/channel-request-body';
import { ConsumerDump as FbsConsumerDump } from './fbs/rtc/consumer-dump';
import { ConsumerDumpRequest as FbsConsumerDumpRequest } from './fbs/rtc/consumer-dump-request';
import { ConsumerEnableTraceEventRequestT as FbsConsumerEnableTraceEventRequestT } from './fbs/rtc/consumer-enable-trace-event-request';
import { ConsumerGetStatsRequest as FbsConsumerGetStatsRequest } from './fbs/rtc/consumer-get-stats-request';
import { ConsumerLayersChangeNotification as FbsConsumerLayersChangeNotification } from './fbs/rtc/consumer-layers-change-notification';
import { ConsumerPauseRequest as FbsConsumerPauseRequest } from './fbs/rtc/consumer-pause-request';
import { ConsumerRequestKeyFrameRequest as FbsConsumerRequestKeyFrameRequest } from './fbs/rtc/consumer-request-key-frame-request';
import { ConsumerResumeRequest as FbsConsumerResumeRequest } from './fbs/rtc/consumer-resume-request';
import { ConsumerRtpNotification as FbsConsumerRtpNotification } from './fbs/rtc/consumer-rtp-notification';
import { ConsumerScoreNotification as FbsConsumerScoreNotification } from './fbs/rtc/consumer-score-notification';
import { ConsumerSetPreferredLayersRequest as FbsConsumerSetPreferredLayersRequest } from './fbs/rtc/consumer-set-preferred-layers-request';
import { ConsumerSetPreferredLayersResponse as FbsConsumerSetPreferredLayersResponse } from './fbs/rtc/consumer-set-preferred-layers-response';
import { ConsumerSetPriorityRequest as FbsConsumerSetPriorityRequest } from './fbs/rtc/consumer-set-priority-request';
import { ConsumerSetPriorityResponse as FbsConsumerSetPriorityResponse } from './fbs/rtc/consumer-set-priority-response';
import { TraceEventType as FbsConsumerTraceEventType } from './fbs/rtc/consumer-types/trace-event-type';
import { ConsumerTraceNotification as FbsConsumerTraceNotification } from './fbs/rtc/consumer-trace-notification';
import { StatsCollectorGetStatsResponse as FbsStatsCollectorGetStatsResponse } from './fbs/rtc/stats-collector-get-stats-response';
import { TransportCloseConsumerRequestT as FbsTransportCloseConsumerRequestT } from './fbs/rtc/transport-close-consumer-request';

type ConsumerInternal = TransportInternal & {
	consumerId: string;
};

type ConsumerData = {
	producerId: string;
	kind: MediaKind;
	rtpParameters: RtpParameters;
	type: ConsumerType;
};

const logger = new Logger('Consumer');

export class ConsumerImpl<ConsumerAppData extends AppData = AppData>
	extends EnhancedEventEmitter<ConsumerEvents>
	implements Consumer
{
	// Internal data.
	readonly #internal: ConsumerInternal;

	// Consumer data.
	readonly #data: ConsumerData;

	// Channel instance.
	readonly #channel: Channel;

	// Closed flag.
	#closed = false;

	// Custom app data.
	#appData: ConsumerAppData;

	// Paused flag.
	#paused = false;

	// Associated Producer paused flag.
	#producerPaused = false;

	// Current priority.
	#priority = 1;

	// Current score.
	#score: ConsumerScore;

	// Preferred layers.
	#preferredLayers?: ConsumerLayers;

	// Curent layers.
	#currentLayers?: ConsumerLayers;

	// Observer instance.
	readonly #observer: ConsumerObserver =
		new EnhancedEventEmitter<ConsumerObserverEvents>();

	constructor({
		internal,
		data,
		channel,
		appData,
		paused,
		producerPaused,
		score = { score: 10, producerScore: 10, producerScores: [] },
		preferredLayers,
	}: {
		internal: ConsumerInternal;
		data: ConsumerData;
		channel: Channel;
		appData?: ConsumerAppData;
		paused: boolean;
		producerPaused: boolean;
		score?: ConsumerScore;
		preferredLayers?: ConsumerLayers;
	}) {
		super();

		logger.debug('constructor()');

		this.#internal = internal;
		this.#data = data;
		this.#channel = channel;
		this.#paused = paused;
		this.#producerPaused = producerPaused;
		this.#score = score;
		this.#preferredLayers = preferredLayers;
		this.#appData = appData ?? ({} as ConsumerAppData);

		this.handleWorkerNotifications();
		this.handleListenerError();
	}

	get id(): string {
		return this.#internal.consumerId;
	}

	get producerId(): string {
		return this.#data.producerId;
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

	get type(): ConsumerType {
		return this.#data.type;
	}

	get paused(): boolean {
		return this.#paused;
	}

	get producerPaused(): boolean {
		return this.#producerPaused;
	}

	get priority(): number {
		return this.#priority;
	}

	get score(): ConsumerScore {
		return utils.clone(this.#score);
	}

	get preferredLayers(): ConsumerLayers | undefined {
		return utils.clone(this.#preferredLayers);
	}

	get currentLayers(): ConsumerLayers | undefined {
		return utils.clone(this.#currentLayers);
	}

	get appData(): ConsumerAppData {
		return this.#appData;
	}

	set appData(appData: ConsumerAppData) {
		this.#appData = appData;
	}

	get observer(): ConsumerObserver {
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
		this.#channel.removeAllListeners(this.#internal.consumerId);

		/* Build Request. */
		const requestOffset = new FbsTransportCloseConsumerRequestT(
			this.#internal.consumerId
		).pack(this.#channel.bufferBuilder);

		this.#channel
			.request(
				FbsChannelRequestBody.TransportCloseConsumer,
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
		this.#channel.removeAllListeners(this.#internal.consumerId);

		this.safeEmit('transportclose');

		// Emit observer event.
		this.#observer.safeEmit('close');
	}

	async dump(): Promise<ConsumerDump> {
		logger.debug('dump()');

		const response = await this.#channel.request(
			FbsChannelRequestBody.ConsumerDump,
			FbsConsumerDumpRequest.createConsumerDumpRequest(
				this.#channel.bufferBuilder
			),
			this.#internal.consumerId
		);

		/* Decode Response. */
		const data = new FbsConsumerDump();

		response.body(data);

		return fbsConversions.consumerDumpFromFbs(data);
	}

	async getStats(): Promise<
		(OutboundRtpStats | RemoteInboundRtpStats | CodecStats)[]
	> {
		logger.debug('getStats()');

		const response = await this.#channel.request(
			FbsChannelRequestBody.ConsumerGetStats,
			FbsConsumerGetStatsRequest.createConsumerGetStatsRequest(
				this.#channel.bufferBuilder
			),
			this.#internal.consumerId
		);

		/* Decode Response. */
		const data = new FbsStatsCollectorGetStatsResponse();

		response.body(data);

		return fbsConversions.statsFromFbs<
			OutboundRtpStats | RemoteInboundRtpStats | CodecStats
		>(data);
	}

	async pause(): Promise<void> {
		logger.debug('pause()');

		await this.#channel.request(
			FbsChannelRequestBody.ConsumerPause,
			FbsConsumerPauseRequest.createConsumerPauseRequest(
				this.#channel.bufferBuilder
			),
			this.#internal.consumerId
		);

		const wasPaused = this.#paused;

		this.#paused = true;

		// Emit observer event.
		if (!wasPaused && !this.#producerPaused) {
			this.#observer.safeEmit('pause');
		}
	}

	async resume(): Promise<void> {
		logger.debug('resume()');

		await this.#channel.request(
			FbsChannelRequestBody.ConsumerResume,
			FbsConsumerResumeRequest.createConsumerResumeRequest(
				this.#channel.bufferBuilder
			),
			this.#internal.consumerId
		);

		const wasPaused = this.#paused;

		this.#paused = false;

		// Emit observer event.
		if (wasPaused && !this.#producerPaused) {
			this.#observer.safeEmit('resume');
		}
	}

	async setPreferredLayers({
		spatialLayer,
		temporalLayer,
	}: ConsumerLayers): Promise<void> {
		logger.debug('setPreferredLayers()');

		if (typeof spatialLayer !== 'number') {
			throw new TypeError('spatialLayer must be a number');
		}
		if (temporalLayer != null && typeof temporalLayer !== 'number') {
			throw new TypeError('if given, temporalLayer must be a number');
		}

		const builder = this.#channel.bufferBuilder;

		const preferredLayersOffset = fbsConversions.consumerLayersToFbs(builder, {
			spatialLayer,
			temporalLayer,
		});
		const requestOffset =
			FbsConsumerSetPreferredLayersRequest.createConsumerSetPreferredLayersRequest(
				builder,
				preferredLayersOffset
			);

		const response = await this.#channel.request(
			FbsChannelRequestBody.ConsumerSetPreferredLayers,
			requestOffset,
			this.#internal.consumerId
		);

		/* Decode Response. */
		const data = new FbsConsumerSetPreferredLayersResponse();

		let preferredLayers: ConsumerLayers | undefined;

		// `preferred_layers` is unset for simple and pipe Consumers.
		if (response.body(data) && data.preferredLayers()) {
			preferredLayers = fbsConversions.consumerLayersFromFbs(
				data.preferredLayers()!
			);
		}

		this.#preferredLayers = preferredLayers;
	}

	async setPriority(priority: number): Promise<void> {
		logger.debug('setPriority()');

		if (typeof priority !== 'number' || priority < 0) {
			throw new TypeError('priority must be a positive number');
		}

		const requestOffset =
			FbsConsumerSetPriorityRequest.createConsumerSetPriorityRequest(
				this.#channel.bufferBuilder,
				priority
			);

		const response = await this.#channel.request(
			FbsChannelRequestBody.ConsumerSetPriority,
			requestOffset,
			this.#internal.consumerId
		);

		const data = new FbsConsumerSetPriorityResponse();

		response.body(data);

		this.#priority = data.priority();
	}

	async unsetPriority(): Promise<void> {
		logger.debug('unsetPriority()');

		await this.setPriority(1);
	}

	async requestKeyFrame(): Promise<void> {
		logger.debug('requestKeyFrame()');

		await this.#channel.request(
			FbsChannelRequestBody.ConsumerRequestKeyFrame,
			FbsConsumerRequestKeyFrameRequest.createConsumerRequestKeyFrameRequest(
				this.#channel.bufferBuilder
			),
			this.#internal.consumerId
		);
	}

	async enableTraceEvent(types: ConsumerTraceEventType[] = []): Promise<void> {
		logger.debug('enableTraceEvent()');

		if (!Array.isArray(types)) {
			throw new TypeError('types must be an array');
		}
		if (types.find(type => typeof type !== 'string')) {
			throw new TypeError('every type must be a string');
		}

		// Convert event types.
		const fbsEventTypes: FbsConsumerTraceEventType[] = [];

		for (const eventType of types) {
			try {
				fbsEventTypes.push(
					fbsConversions.consumerTraceEventTypeToFbs(eventType)
				);
			} catch (error) {
				logger.warn('enableTraceEvent() | [error:${error}]');
			}
		}

		/* Build Request. */
		const requestOffset = new FbsConsumerEnableTraceEventRequestT(
			fbsEventTypes
		).pack(this.#channel.bufferBuilder);

		await this.#channel.request(
			FbsChannelRequestBody.ConsumerEnableTraceEvent,
			requestOffset,
			this.#internal.consumerId
		);
	}

	private handleWorkerNotifications(): void {
		this.#channel.on(
			this.#internal.consumerId,
			(notification: FbsChannelNotification) => {
				switch (notification.bodyType()) {
					case FbsChannelNotificationBody.ConsumerProducerClose: {
						if (this.#closed) {
							break;
						}

						this.#closed = true;

						// Remove notification subscriptions.
						this.#channel.removeAllListeners(this.#internal.consumerId);

						this.emit('@producerclose');
						this.safeEmit('producerclose');

						// Emit observer event.
						this.#observer.safeEmit('close');

						break;
					}

					case FbsChannelNotificationBody.ConsumerProducerPause: {
						if (this.#producerPaused) {
							break;
						}

						this.#producerPaused = true;

						this.safeEmit('producerpause');

						// Emit observer event.
						if (!this.#paused) {
							this.#observer.safeEmit('pause');
						}

						break;
					}

					case FbsChannelNotificationBody.ConsumerProducerResume: {
						if (!this.#producerPaused) {
							break;
						}

						this.#producerPaused = false;

						this.safeEmit('producerresume');

						// Emit observer event.
						if (!this.#paused) {
							this.#observer.safeEmit('resume');
						}

						break;
					}

					case FbsChannelNotificationBody.ConsumerScore: {
						const scoreNotification = new FbsConsumerScoreNotification();

						notification.body(scoreNotification);

						const score: ConsumerScore = fbsConversions.consumerScoreFromFbs(
							scoreNotification.score()!
						);

						this.#score = score;

						this.safeEmit('score', score);

						// Emit observer event.
						this.#observer.safeEmit('score', score);

						break;
					}

					case FbsChannelNotificationBody.ConsumerLayersChange: {
						const layersChangeNotification =
							new FbsConsumerLayersChangeNotification();

						notification.body(layersChangeNotification);

						const layers: ConsumerLayers | undefined =
							layersChangeNotification.layers()
								? fbsConversions.consumerLayersFromFbs(
										layersChangeNotification.layers()!
									)
								: undefined;

						this.#currentLayers = layers;

						this.safeEmit('layerschange', layers);

						// Emit observer event.
						this.#observer.safeEmit('layerschange', layers);

						break;
					}

					case FbsChannelNotificationBody.ConsumerTrace: {
						const traceNotification = new FbsConsumerTraceNotification();

						notification.body(traceNotification);

						const trace: ConsumerTraceEventData =
							fbsConversions.consumerTraceEventDataFromFbs(traceNotification);

						this.safeEmit('trace', trace);

						// Emit observer event.
						this.observer.safeEmit('trace', trace);

						break;
					}

					case FbsChannelNotificationBody.ConsumerRtp: {
						if (this.#closed) {
							break;
						}

						const rtpNotification = new FbsConsumerRtpNotification();

						notification.body(rtpNotification);

						this.safeEmit('rtp', Buffer.from(rtpNotification.dataArray()!));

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
