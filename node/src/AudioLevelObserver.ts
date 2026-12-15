import { Logger } from './Logger';
import { EnhancedEventEmitter } from './enhancedEvents';
import type {
	AudioLevelObserver,
	AudioLevelObserverVolume,
	AudioLevelObserverEvents,
	AudioLevelObserverObserver,
	AudioLevelObserverObserverEvents,
} from './AudioLevelObserverTypes';
import type { RtpObserver } from './RtpObserverTypes';
import { RtpObserverImpl, RtpObserverConstructorOptions } from './RtpObserver';
import type { Producer } from './ProducerTypes';
import type { AppData } from './types';
import * as fbsConversions from './fbsConversions';
import type { ChannelNotification as FbsChannelNotification } from './fbs/channel/channel-notification';
import { ChannelNotificationBody as FbsChannelNotificationBody } from './fbs/channel/channel-notification-body';
import type { AudioLevelObserverVolume as FbsAudioLevelObserverVolume } from './fbs/rtc/audio-level-observer-volume';
import { AudioLevelObserverVolumesNotification as FbsAudioLevelObserverVolumesNotification } from './fbs/rtc/audio-level-observer-volumes-notification';

type AudioLevelObserverConstructorOptions<AudioLevelObserverAppData> =
	RtpObserverConstructorOptions<AudioLevelObserverAppData>;

const logger = new Logger('AudioLevelObserver');

export class AudioLevelObserverImpl<
	AudioLevelObserverAppData extends AppData = AppData,
>
	extends RtpObserverImpl<
		AudioLevelObserverAppData,
		AudioLevelObserverEvents,
		AudioLevelObserverObserver
	>
	implements RtpObserver, AudioLevelObserver
{
	constructor(
		options: AudioLevelObserverConstructorOptions<AudioLevelObserverAppData>
	) {
		const observer: AudioLevelObserverObserver =
			new EnhancedEventEmitter<AudioLevelObserverObserverEvents>();

		super(options, observer);

		this.handleWorkerNotifications();
		this.handleListenerError();
	}

	get type(): 'audiolevel' {
		return 'audiolevel';
	}

	override get observer(): AudioLevelObserverObserver {
		return super.observer;
	}

	private handleWorkerNotifications(): void {
		this.channel.on(
			this.internal.rtpObserverId,
			(event: FbsChannelNotificationBody, data?: FbsChannelNotification) => {
				switch (event) {
					case FbsChannelNotificationBody.AudioLevelObserverVolumes: {
						const notification = new FbsAudioLevelObserverVolumesNotification();

						data!.body(notification);

						// Get the corresponding Producer instance and remove entries with
						// no Producer (it may have been closed in the meanwhile).
						const volumes: AudioLevelObserverVolume[] = fbsConversions
							.vectorFromFbs(notification, 'volumes', parseVolume)
							.map(
								({
									producerId,
									volume,
								}: {
									producerId: string;
									volume: number;
								}) => ({
									producer: this.getProducerById(producerId)!,
									volume,
								})
							)
							.filter(({ producer }: { producer: Producer }) => producer);

						if (volumes.length > 0) {
							this.safeEmit('volumes', volumes);

							// Emit observer event.
							this.observer.safeEmit('volumes', volumes);
						}

						break;
					}

					case FbsChannelNotificationBody.AudioLevelObserverSilence: {
						this.safeEmit('silence');

						// Emit observer event.
						this.observer.safeEmit('silence');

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

function parseVolume(binary: FbsAudioLevelObserverVolume): {
	producerId: string;
	volume: number;
} {
	return {
		producerId: binary.producerId()!,
		volume: binary.volume(),
	};
}
