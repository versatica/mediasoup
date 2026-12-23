import { Logger } from './Logger';
import { EnhancedEventEmitter } from './enhancedEvents';
import type {
	ActiveSpeakerObserverDominantSpeaker,
	ActiveSpeakerObserverEvents,
	ActiveSpeakerObserverObserver,
	ActiveSpeakerObserverObserverEvents,
	ActiveSpeakerObserver,
} from './ActiveSpeakerObserverTypes';
import type { RtpObserver } from './RtpObserverTypes';
import { RtpObserverConstructorOptions, RtpObserverImpl } from './RtpObserver';
import type { AppData } from './types';
import type { ChannelNotification as FbsChannelNotification } from './fbs/channel/channel-notification';
import { ChannelNotificationBody as FbsChannelNotificationBody } from './fbs/channel/channel-notification-body';
import { ActiveSpeakerObserverDominantSpeakerNotification as FbsActiveSpeakerObserverDominantSpeakerNotification } from './fbs/rtc/active-speaker-observer-dominant-speaker-notification';

type RtpObserverObserverConstructorOptions<ActiveSpeakerObserverAppData> =
	RtpObserverConstructorOptions<ActiveSpeakerObserverAppData>;

const logger = new Logger('ActiveSpeakerObserver');

export class ActiveSpeakerObserverImpl<
	ActiveSpeakerObserverAppData extends AppData = AppData,
>
	extends RtpObserverImpl<
		ActiveSpeakerObserverAppData,
		ActiveSpeakerObserverEvents,
		ActiveSpeakerObserverObserver
	>
	implements RtpObserver, ActiveSpeakerObserver
{
	constructor(
		options: RtpObserverObserverConstructorOptions<ActiveSpeakerObserverAppData>
	) {
		const observer: ActiveSpeakerObserverObserver =
			new EnhancedEventEmitter<ActiveSpeakerObserverObserverEvents>();

		super(options, observer);

		this.handleWorkerNotifications();
		this.handleListenerError();
	}

	get type(): 'activespeaker' {
		return 'activespeaker';
	}

	override get observer(): ActiveSpeakerObserverObserver {
		return super.observer;
	}

	private handleWorkerNotifications(): void {
		this.channel.on(
			this.internal.rtpObserverId,
			(notification: FbsChannelNotification) => {
				switch (notification.bodyType()) {
					case FbsChannelNotificationBody.ActiveSpeakerObserverDominantSpeaker: {
						const dominantSpeakerNotification =
							new FbsActiveSpeakerObserverDominantSpeakerNotification();

						notification.body(dominantSpeakerNotification);

						const producer = this.getProducerById(
							dominantSpeakerNotification.producerId()!
						);

						if (!producer) {
							break;
						}

						const dominantSpeaker: ActiveSpeakerObserverDominantSpeaker = {
							producer,
						};

						this.safeEmit('dominantspeaker', dominantSpeaker);
						this.observer.safeEmit('dominantspeaker', dominantSpeaker);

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
