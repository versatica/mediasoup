import { Logger } from './Logger';
import { EnhancedEventEmitter } from './enhancedEvents';
import type {
	DirectTransportDump,
	DirectTransportEvents,
	DirectTransportObserver,
	DirectTransportObserverEvents,
	DirectTransport,
} from './DirectTransportTypes';
import type { Transport } from './TransportTypes';
import { TransportConstructorOptions, TransportImpl } from './Transport';
import type { SctpParameters } from './sctpTypes';
import { UnsupportedError } from './errors';
import type { AppData } from './types';
import * as fbsConversions from './fbsConversions';
import type { ChannelNotification as FbsChannelNotification } from './fbs/channel/channel-notification';
import { ChannelNotificationBody as FbsChannelNotificationBody } from './fbs/channel/channel-notification-body';
import { ChannelRequestBody as FbsChannelRequestBody } from './fbs/channel/channel-request-body';
import { DirectTransportDump as FbsDirectTransportDump } from './fbs/rtc/direct-transport-dump';
import { DirectTransportRtcpNotification as FbsDirectTransportRtcpNotification } from './fbs/rtc/direct-transport-rtcp-notification';
import { TransportDumpRequest as FbsTransportDumpRequest } from './fbs/rtc/transport-dump-request';
import { TransportSendRtcpNotification as FbsTransportSendRtcpNotification } from './fbs/rtc/transport-send-rtcp-notification';
import { TransportTraceNotification as FbsTransportTraceNotification } from './fbs/rtc/transport-trace-notification';

type DirectTransportConstructorOptions<DirectTransportAppData> =
	TransportConstructorOptions<DirectTransportAppData> & {
		data: DirectTransportData;
	};

export type DirectTransportData = {
	sctpParameters?: SctpParameters;
};

const logger = new Logger('DirectTransport');

export class DirectTransportImpl<
	DirectTransportAppData extends AppData = AppData,
>
	extends TransportImpl<
		DirectTransportAppData,
		DirectTransportEvents,
		DirectTransportObserver
	>
	implements Transport, DirectTransport
{
	// DirectTransport data.
	// eslint-disable-next-line no-unused-private-class-members
	readonly #data: DirectTransportData;

	constructor(
		options: DirectTransportConstructorOptions<DirectTransportAppData>
	) {
		const observer: DirectTransportObserver =
			new EnhancedEventEmitter<DirectTransportObserverEvents>();

		super(options, observer);

		logger.debug('constructor()');

		this.#data = {
			// Nothing.
		};

		this.handleWorkerNotifications();
		this.handleListenerError();
	}

	get type(): 'direct' {
		return 'direct';
	}

	override get observer(): DirectTransportObserver {
		return super.observer;
	}

	override close(): void {
		if (this.closed) {
			return;
		}

		super.close();
	}

	override routerClosed(): void {
		if (this.closed) {
			return;
		}

		super.routerClosed();
	}

	async dump(): Promise<DirectTransportDump> {
		logger.debug('dump()');

		const response = await this.channel.request(
			FbsChannelRequestBody.TransportDump,
			FbsTransportDumpRequest.createTransportDumpRequest(
				this.channel.bufferBuilder
			),
			this.internal.transportId
		);

		/* Decode Response. */
		const data = new FbsDirectTransportDump();

		response.body(data);

		return fbsConversions.directTransportDumpFromFbs(data);
	}

	// eslint-disable-next-line @typescript-eslint/require-await
	async connect(): Promise<void> {
		logger.debug('connect()');
	}

	// eslint-disable-next-line @typescript-eslint/no-unused-vars, @typescript-eslint/require-await
	override async setMaxIncomingBitrate(bitrate: number): Promise<void> {
		throw new UnsupportedError(
			'setMaxIncomingBitrate() not implemented in DirectTransport'
		);
	}

	// eslint-disable-next-line @typescript-eslint/no-unused-vars, @typescript-eslint/require-await
	override async setMaxOutgoingBitrate(bitrate: number): Promise<void> {
		throw new UnsupportedError(
			'setMaxOutgoingBitrate() not implemented in DirectTransport'
		);
	}

	// eslint-disable-next-line @typescript-eslint/no-unused-vars, @typescript-eslint/require-await
	override async setMinOutgoingBitrate(bitrate: number): Promise<void> {
		throw new UnsupportedError(
			'setMinOutgoingBitrate() not implemented in DirectTransport'
		);
	}

	sendRtcp(rtcpPacket: Buffer): void {
		if (!Buffer.isBuffer(rtcpPacket)) {
			throw new TypeError('rtcpPacket must be a Buffer');
		}

		const builder = this.channel.bufferBuilder;
		const dataOffset = FbsTransportSendRtcpNotification.createDataVector(
			builder,
			rtcpPacket
		);
		const notificationOffset =
			FbsTransportSendRtcpNotification.createTransportSendRtcpNotification(
				builder,
				dataOffset
			);

		this.channel.notify(
			FbsChannelNotificationBody.TransportSendRtcp,
			notificationOffset,
			this.internal.transportId
		);
	}

	private handleWorkerNotifications(): void {
		this.channel.on(
			this.internal.transportId,
			(notification: FbsChannelNotification) => {
				switch (notification.bodyType()) {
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

					case FbsChannelNotificationBody.DirectTransportRtcp: {
						if (this.closed) {
							break;
						}

						const rtcpNotification = new FbsDirectTransportRtcpNotification();

						notification.body(rtcpNotification);

						const packet = Buffer.from(rtcpNotification.dataArray()!);

						this.safeEmit('rtcp', packet);

						// Emit observer event.
						this.observer.safeEmit('rtcp', packet);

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
