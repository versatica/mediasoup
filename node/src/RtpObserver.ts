import { Logger } from './Logger';
import { EnhancedEventEmitter } from './enhancedEvents';
import type {
	RtpObserverEvents,
	RtpObserverObserver,
} from './RtpObserverTypes';
import type { Channel } from './Channel';
import type { RouterInternal } from './Router';
import type { Producer } from './ProducerTypes';
import { NotFoundError } from './errors';
import type { AppData } from './types';
import { ChannelRequestBody as FbsChannelRequestBody } from './fbs/channel/channel-request-body';
import { RouterCloseRtpObserverRequestT as FbsRouterCloseRtpObserverRequestT } from './fbs/rtc/router-close-rtp-observer-request';
import { RtpObserverAddProducerRequestT as FbsRtpObserverAddProducerRequestT } from './fbs/rtc/rtp-observer-add-producer-request';
import { RtpObserverPauseRequest as FbsRtpObserverPauseRequest } from './fbs/rtc/rtp-observer-pause-request';
import { RtpObserverRemoveProducerRequestT as FbsRtpObserverRemoveProducerRequestT } from './fbs/rtc/rtp-observer-remove-producer-request';
import { RtpObserverResumeRequest as FbsRtpObserverResumeRequest } from './fbs/rtc/rtp-observer-resume-request';

export type RtpObserverConstructorOptions<RtpObserverAppData> = {
	internal: RtpObserverObserverInternal;
	channel: Channel;
	appData?: RtpObserverAppData;
	getProducerById: (producerId: string) => Producer | undefined;
};

type RtpObserverObserverInternal = RouterInternal & {
	rtpObserverId: string;
};

const logger = new Logger('RtpObserver');

export abstract class RtpObserverImpl<
	RtpObserverAppData extends AppData = AppData,
	Events extends RtpObserverEvents = RtpObserverEvents,
	Observer extends RtpObserverObserver = RtpObserverObserver,
> extends EnhancedEventEmitter<Events> {
	// Internal data.
	protected readonly internal: RtpObserverObserverInternal;

	// Channel instance.
	protected readonly channel: Channel;

	// Closed flag.
	#closed = false;

	// Paused flag.
	#paused = false;

	// Custom app data.
	#appData: RtpObserverAppData;

	// Method to retrieve a Producer.
	protected readonly getProducerById: (
		producerId: string
	) => Producer | undefined;

	// Observer instance.
	readonly #observer: Observer;

	protected constructor(
		{
			internal,
			channel,
			appData,
			getProducerById,
		}: RtpObserverConstructorOptions<RtpObserverAppData>,
		observer: Observer
	) {
		super();

		logger.debug('constructor()');

		this.internal = internal;
		this.channel = channel;
		this.#appData = appData ?? ({} as RtpObserverAppData);
		this.getProducerById = getProducerById;
		this.#observer = observer;
	}

	get id(): string {
		return this.internal.rtpObserverId;
	}

	get closed(): boolean {
		return this.#closed;
	}

	get paused(): boolean {
		return this.#paused;
	}

	get appData(): RtpObserverAppData {
		return this.#appData;
	}

	set appData(appData: RtpObserverAppData) {
		this.#appData = appData;
	}

	get observer(): Observer {
		return this.#observer;
	}

	close(): void {
		if (this.#closed) {
			return;
		}

		logger.debug('close()');

		this.#closed = true;

		// Remove notification subscriptions.
		this.channel.removeAllListeners(this.internal.rtpObserverId);

		/* Build Request. */
		const requestOffset = new FbsRouterCloseRtpObserverRequestT(
			this.internal.rtpObserverId
		).pack(this.channel.bufferBuilder);

		this.channel
			.request(
				FbsChannelRequestBody.RouterCloseRtpObserver,
				requestOffset,
				this.internal.routerId
			)
			.catch(() => {});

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
		this.channel.removeAllListeners(this.internal.rtpObserverId);

		this.safeEmit('routerclose');

		// Emit observer event.
		this.#observer.safeEmit('close');
	}

	async pause(): Promise<void> {
		logger.debug('pause()');

		const wasPaused = this.#paused;

		await this.channel.request(
			FbsChannelRequestBody.RtpObserverPause,
			FbsRtpObserverPauseRequest.createRtpObserverPauseRequest(
				this.channel.bufferBuilder
			),
			this.internal.rtpObserverId
		);

		this.#paused = true;

		// Emit observer event.
		if (!wasPaused) {
			this.#observer.safeEmit('pause');
		}
	}

	async resume(): Promise<void> {
		logger.debug('resume()');

		const wasPaused = this.#paused;

		await this.channel.request(
			FbsChannelRequestBody.RtpObserverResume,
			FbsRtpObserverResumeRequest.createRtpObserverResumeRequest(
				this.channel.bufferBuilder
			),
			this.internal.rtpObserverId
		);

		this.#paused = false;

		// Emit observer event.
		if (wasPaused) {
			this.#observer.safeEmit('resume');
		}
	}

	async addProducer({ producerId }: { producerId: string }): Promise<void> {
		logger.debug('addProducer()');

		const producer = this.getProducerById(producerId);

		if (!producer) {
			throw new NotFoundError(`Producer with id "${producerId}" not found`);
		}

		const requestOffset = new FbsRtpObserverAddProducerRequestT(
			producerId
		).pack(this.channel.bufferBuilder);

		await this.channel.request(
			FbsChannelRequestBody.RtpObserverAddProducer,
			requestOffset,
			this.internal.rtpObserverId
		);

		// Emit observer event.
		this.#observer.safeEmit('addproducer', producer);
	}

	async removeProducer({ producerId }: { producerId: string }): Promise<void> {
		logger.debug('removeProducer()');

		const producer = this.getProducerById(producerId);

		if (!producer) {
			throw new NotFoundError(`Producer with id "${producerId}" not found`);
		}

		const requestOffset = new FbsRtpObserverRemoveProducerRequestT(
			producerId
		).pack(this.channel.bufferBuilder);

		await this.channel.request(
			FbsChannelRequestBody.RtpObserverRemoveProducer,
			requestOffset,
			this.internal.rtpObserverId
		);

		// Emit observer event.
		this.#observer.safeEmit('removeproducer', producer);
	}
}
