import { Logger } from './Logger';
import { EnhancedEventEmitter } from './enhancedEvents';
import type { Channel } from './Channel';
import type {
	WebRtcServerDump,
	WebRtcServerEvents,
	WebRtcServerObserver,
	WebRtcServerObserverEvents,
	WebRtcServer,
} from './WebRtcServerTypes';
import type { WebRtcTransport } from './WebRtcTransportTypes';
import type { AppData } from './types';
import * as fbsConversions from './fbsConversions';
import { ChannelRequestBody as FbsChannelRequestBody } from './fbs/channel/channel-request-body';
import { WebRtcServerDump as FbsWebRtcServerDump } from './fbs/rtc/web-rtc-server-dump';
import { WebRtcServerDumpRequest as FbsWebRtcServerDumpRequest } from './fbs/rtc/web-rtc-server-dump-request';
import { WorkerCloseWebRtcServerRequestT as FbsWorkerCloseWebRtcServerRequestT } from './fbs/worker-close-web-rtc-server-request';

type WebRtcServerInternal = {
	webRtcServerId: string;
};

const logger = new Logger('WebRtcServer');

export class WebRtcServerImpl<WebRtcServerAppData extends AppData = AppData>
	extends EnhancedEventEmitter<WebRtcServerEvents>
	implements WebRtcServer
{
	// Internal data.
	readonly #internal: WebRtcServerInternal;

	// Channel instance.
	readonly #channel: Channel;

	// Closed flag.
	#closed = false;

	// Custom app data.
	#appData: WebRtcServerAppData;

	// Transports map.
	readonly #webRtcTransports: Map<string, WebRtcTransport> = new Map();

	// Observer instance.
	readonly #observer: WebRtcServerObserver =
		new EnhancedEventEmitter<WebRtcServerObserverEvents>();

	constructor({
		internal,
		channel,
		appData,
	}: {
		internal: WebRtcServerInternal;
		channel: Channel;
		appData?: WebRtcServerAppData;
	}) {
		super();

		logger.debug('constructor()');

		this.#internal = internal;
		this.#channel = channel;
		this.#appData = appData ?? ({} as WebRtcServerAppData);

		this.handleListenerError();
	}

	get id(): string {
		return this.#internal.webRtcServerId;
	}

	get closed(): boolean {
		return this.#closed;
	}

	get appData(): WebRtcServerAppData {
		return this.#appData;
	}

	set appData(appData: WebRtcServerAppData) {
		this.#appData = appData;
	}

	get observer(): WebRtcServerObserver {
		return this.#observer;
	}

	/**
	 * Just for testing purposes.
	 */
	get webRtcTransportsForTesting(): Map<string, WebRtcTransport> {
		return this.#webRtcTransports;
	}

	close(): void {
		if (this.#closed) {
			return;
		}

		logger.debug('close()');

		this.#closed = true;

		// Build the request.
		const requestOffset = new FbsWorkerCloseWebRtcServerRequestT(
			this.#internal.webRtcServerId
		).pack(this.#channel.bufferBuilder);

		this.#channel
			.request(FbsChannelRequestBody.WorkerCloseWebRtcServer, requestOffset)
			.catch(() => {});

		// Close every WebRtcTransport. Each one emits observer
		// 'webrtctransportunhandled' and is removed from the map once closed.
		for (const webRtcTransport of this.#webRtcTransports.values()) {
			webRtcTransport.listenServerClosed();
		}
		this.#webRtcTransports.clear();

		this.emit('@close');

		// Emit observer event.
		this.#observer.safeEmit('close');
	}

	workerClosed(): void {
		if (this.#closed) {
			return;
		}

		logger.debug('workerClosed()');

		this.#closed = true;

		// NOTE: No need to close WebRtcTransports since they are closed by their
		// respective Router parents.
		this.#webRtcTransports.clear();

		this.safeEmit('workerclose');

		// Emit observer event.
		this.#observer.safeEmit('close');
	}

	async dump(): Promise<WebRtcServerDump> {
		logger.debug('dump()');

		const response = await this.#channel.request(
			FbsChannelRequestBody.WebRtcServerDump,
			FbsWebRtcServerDumpRequest.createWebRtcServerDumpRequest(
				this.#channel.bufferBuilder
			),
			this.#internal.webRtcServerId
		);

		/* Decode Response. */
		const dump = new FbsWebRtcServerDump();

		response.body(dump);

		return fbsConversions.webRtcServerDumpFromFbs(dump);
	}

	handleWebRtcTransport(webRtcTransport: WebRtcTransport): void {
		this.#webRtcTransports.set(webRtcTransport.id, webRtcTransport);

		// Emit observer event.
		this.#observer.safeEmit('webrtctransporthandled', webRtcTransport);

		// The observer 'close' event is emitted whatever closes the transport (the
		// app, its Router or this WebRtcServer).
		webRtcTransport.observer.on('close', () => {
			this.#webRtcTransports.delete(webRtcTransport.id);

			// Emit observer event.
			this.#observer.safeEmit('webrtctransportunhandled', webRtcTransport);
		});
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
