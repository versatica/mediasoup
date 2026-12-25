import { Logger } from './Logger';
import { EnhancedEventEmitter } from './enhancedEvents';
import type {
	AudioLevelObserverVolume,
	AudioLevelObserverEvents,
	AudioLevelObserverObserver,
	AudioLevelObserverObserverEvents,
	AudioLevelObserver,
} from './AudioLevelObserverTypes';
import type { RtpObserver } from './RtpObserverTypes';
import { RtpObserverConstructorOptions, RtpObserverImpl } from './RtpObserver';
import type { AppData } from './types';
import type { ChannelNotification as FbsChannelNotification } from './fbs/channel/channel-notification';
import { ChannelNotificationBody as FbsChannelNotificationBody } from './fbs/channel/channel-notification-body';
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
			(notification: FbsChannelNotification) => {
				switch (notification.bodyType()) {
					case FbsChannelNotificationBody.AudioLevelObserverVolumes: {
						const volumesNotification =
							new FbsAudioLevelObserverVolumesNotification();

						notification.body(volumesNotification);

						const volumes: AudioLevelObserverVolume[] = [];

						for (let i = 0; i < volumesNotification.volumesLength(); ++i) {
							const entry = volumesNotification.volumes(i)!;
							const producer = this.getProducerById(entry.producerId()!);

							// Ignore entries with no Producer (it may have been closed in the
							// meanwhile).
							if (producer) {
								volumes.push({ producer, volume: entry.volume() });
							}
						}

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
