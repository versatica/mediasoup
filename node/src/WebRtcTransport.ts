import type * as flatbuffers from 'flatbuffers';
import { Logger } from './Logger';
import { EnhancedEventEmitter } from './enhancedEvents';
import type {
	WebRtcTransport,
	IceParameters,
	IceCandidate,
	DtlsParameters,
	IceState,
	DtlsState,
	WebRtcTransportDump,
	WebRtcTransportEvents,
	WebRtcTransportObserver,
	WebRtcTransportObserverEvents,
} from './WebRtcTransportTypes';
import type { Transport, TransportTuple, SctpState } from './TransportTypes';
import {
	TransportImpl,
	TransportConstructorOptions,
	parseBaseTransportDump,
} from './Transport';
import type {
	SctpParameters,
	SctpNegotiatedCapabilities,
} from './sctpParametersTypes';
import type { AppData } from './types';
import * as utils from './utils';
import * as fbsConversions from './fbsConversions';
import { Event, Notification } from './fbs/notification';
import * as FbsRequest from './fbs/request';
import * as FbsTransport from './fbs/transport';
import * as FbsWebRtcTransport from './fbs/web-rtc-transport';

type WebRtcTransportConstructorOptions<WebRtcTransportAppData> =
	TransportConstructorOptions<WebRtcTransportAppData> & {
		data: WebRtcTransportData;
	};

export type WebRtcTransportData = {
	iceRole: 'controlled';
	iceParameters: IceParameters;
	iceCandidates: IceCandidate[];
	iceState: IceState;
	iceSelectedTuple?: TransportTuple;
	dtlsParameters: DtlsParameters;
	dtlsState: DtlsState;
	dtlsRemoteCert?: string;
	sctpParameters?: SctpParameters;
	sctpState?: SctpState;
	sctpNegotiatedCapabilities?: SctpNegotiatedCapabilities;
};

const logger = new Logger('WebRtcTransport');

export class WebRtcTransportImpl<
	WebRtcTransportAppData extends AppData = AppData,
>
	extends TransportImpl<
		WebRtcTransportAppData,
		WebRtcTransportEvents,
		WebRtcTransportObserver
	>
	implements Transport, WebRtcTransport
{
	// WebRtcTransport data.
	readonly #data: WebRtcTransportData;

	constructor(
		options: WebRtcTransportConstructorOptions<WebRtcTransportAppData>
	) {
		const observer: WebRtcTransportObserver =
			new EnhancedEventEmitter<WebRtcTransportObserverEvents>();

		super(options, observer);

		logger.debug('constructor()');

		const { data } = options;

		this.#data = {
			iceRole: data.iceRole,
			iceParameters: data.iceParameters,
			iceCandidates: data.iceCandidates,
			iceState: data.iceState,
			iceSelectedTuple: data.iceSelectedTuple,
			dtlsParameters: data.dtlsParameters,
			dtlsState: data.dtlsState,
			dtlsRemoteCert: data.dtlsRemoteCert,
			sctpParameters: data.sctpParameters,
			sctpState: data.sctpState,
		};

		this.handleWorkerNotifications();
		this.handleListenerError();
	}

	get type(): 'webrtc' {
		return 'webrtc';
	}

	override get observer(): WebRtcTransportObserver {
		return super.observer;
	}

	get iceRole(): 'controlled' {
		return this.#data.iceRole;
	}

	get iceParameters(): IceParameters {
		return this.#data.iceParameters;
	}

	get iceCandidates(): IceCandidate[] {
		return utils.clone(this.#data.iceCandidates);
	}

	get iceState(): IceState {
		return this.#data.iceState;
	}

	get iceSelectedTuple(): TransportTuple | undefined {
		return utils.clone(this.#data.iceSelectedTuple);
	}

	get dtlsParameters(): DtlsParameters {
		return utils.clone(this.#data.dtlsParameters);
	}

	get dtlsState(): DtlsState {
		return this.#data.dtlsState;
	}

	get dtlsRemoteCert(): string | undefined {
		return this.#data.dtlsRemoteCert;
	}

	get sctpParameters(): SctpParameters | undefined {
		return utils.clone(this.#data.sctpParameters);
	}

	get sctpState(): SctpState | undefined {
		return this.#data.sctpState;
	}

	get sctpNegotiatedCapabilities(): SctpNegotiatedCapabilities | undefined {
		return utils.clone(this.#data.sctpNegotiatedCapabilities);
	}

	override close(): void {
		if (this.closed) {
			return;
		}

		this.#data.iceState = 'closed';
		this.#data.iceSelectedTuple = undefined;
		this.#data.dtlsState = 'closed';

		if (this.#data.sctpState) {
			this.#data.sctpState = 'closed';
		}

		super.close();
	}

	override routerClosed(): void {
		if (this.closed) {
			return;
		}

		this.#data.iceState = 'closed';
		this.#data.iceSelectedTuple = undefined;
		this.#data.dtlsState = 'closed';

		if (this.#data.sctpState) {
			this.#data.sctpState = 'closed';
		}

		super.routerClosed();
	}

	override listenServerClosed(): void {
		if (this.closed) {
			return;
		}

		this.#data.iceState = 'closed';
		this.#data.iceSelectedTuple = undefined;
		this.#data.dtlsState = 'closed';

		if (this.#data.sctpState) {
			this.#data.sctpState = 'closed';
		}

		super.listenServerClosed();
	}

	async dump(): Promise<WebRtcTransportDump> {
		logger.debug('dump()');

		const response = await this.channel.request(
			FbsRequest.Method.TRANSPORT_DUMP,
			undefined,
			undefined,
			this.internal.transportId
		);

		/* Decode Response. */
		const data = new FbsWebRtcTransport.DumpResponse();

		response.body(data);

		return parseWebRtcTransportDumpResponse(data);
	}

	async connect({
		dtlsParameters,
	}: {
		dtlsParameters: DtlsParameters;
	}): Promise<void> {
		logger.debug('connect()');

		const requestOffset = createConnectRequest({
			builder: this.channel.bufferBuilder,
			dtlsParameters,
		});

		// Wait for response.
		const response = await this.channel.request(
			FbsRequest.Method.WEBRTCTRANSPORT_CONNECT,
			FbsRequest.Body.WebRtcTransport_ConnectRequest,
			requestOffset,
			this.internal.transportId
		);

		/* Decode Response. */
		const data = new FbsWebRtcTransport.ConnectResponse();

		response.body(data);

		// Update data.
		this.#data.dtlsParameters.role = fbsConversions.dtlsRoleFromFbs(
			data.dtlsLocalRole()
		);
	}

	async restartIce(): Promise<IceParameters> {
		logger.debug('restartIce()');

		const response = await this.channel.request(
			FbsRequest.Method.TRANSPORT_RESTART_ICE,
			undefined,
			undefined,
			this.internal.transportId
		);

		/* Decode Response. */
		const restartIceResponse = new FbsTransport.RestartIceResponse();

		response.body(restartIceResponse);

		const iceParameters = {
			usernameFragment: restartIceResponse.usernameFragment()!,
			password: restartIceResponse.password()!,
			iceLite: restartIceResponse.iceLite(),
		};

		this.#data.iceParameters = iceParameters;

		return iceParameters;
	}

	private handleWorkerNotifications(): void {
		this.channel.on(
			this.internal.transportId,
			(event: Event, data?: Notification) => {
				switch (event) {
					case Event.WEBRTCTRANSPORT_ICE_STATE_CHANGE: {
						const notification =
							new FbsWebRtcTransport.IceStateChangeNotification();

						data!.body(notification);

						const iceState = fbsConversions.iceStateFromFbs(
							notification.iceState()
						);

						this.#data.iceState = iceState;

						this.safeEmit('icestatechange', iceState);

						// Emit observer event.
						this.observer.safeEmit('icestatechange', iceState);

						break;
					}

					case Event.WEBRTCTRANSPORT_ICE_SELECTED_TUPLE_CHANGE: {
						const notification =
							new FbsWebRtcTransport.IceSelectedTupleChangeNotification();

						data!.body(notification);

						const iceSelectedTuple = fbsConversions.tupleFromFbs(
							notification.tuple()!
						);

						this.#data.iceSelectedTuple = iceSelectedTuple;

						this.safeEmit('iceselectedtuplechange', iceSelectedTuple);

						// Emit observer event.
						this.observer.safeEmit('iceselectedtuplechange', iceSelectedTuple);

						break;
					}

					case Event.WEBRTCTRANSPORT_DTLS_STATE_CHANGE: {
						const notification =
							new FbsWebRtcTransport.DtlsStateChangeNotification();

						data!.body(notification);

						const dtlsState = fbsConversions.dtlsStateFromFbs(
							notification.dtlsState()
						);

						this.#data.dtlsState = dtlsState;

						if (dtlsState === 'connected') {
							this.#data.dtlsRemoteCert = notification.remoteCert()!;
						}

						this.safeEmit('dtlsstatechange', dtlsState);

						// Emit observer event.
						this.observer.safeEmit('dtlsstatechange', dtlsState);

						break;
					}

					case Event.TRANSPORT_SCTP_STATE_CHANGE: {
						const notification = new FbsTransport.SctpStateChangeNotification();

						data!.body(notification);

						const sctpState = fbsConversions.sctpStateFromFbs(
							notification.sctpState()
						);

						this.#data.sctpState = sctpState;

						this.safeEmit('sctpstatechange', sctpState);

						// Emit observer event.
						this.observer.safeEmit('sctpstatechange', sctpState);

						break;
					}

					case Event.TRANSPORT_SCTP_NEGOTIATED_CAPABILITIES: {
						const notification =
							new FbsTransport.SctpNegotiatedCapabilitiesNotification();

						data!.body(notification);

						const sctpNegotiatedCapabilities: SctpNegotiatedCapabilities = {
							negotiatedMaxOutboundStreams: notification
								.negotiatedCapabilities()!
								.negotiatedMaxOutboundStreams(),
							negotiatedMaxInboundStreams: notification
								.negotiatedCapabilities()!
								.negotiatedMaxInboundStreams(),
						};

						this.#data.sctpNegotiatedCapabilities = sctpNegotiatedCapabilities;

						super.handleSctpNegotiatedCapabilities(sctpNegotiatedCapabilities);

						break;
					}

					case Event.TRANSPORT_TRACE: {
						const notification = new FbsTransport.TraceNotification();

						data!.body(notification);

						const trace =
							fbsConversions.transportTraceEventDataFromFbs(notification);

						this.safeEmit('trace', trace);

						// Emit observer event.
						this.observer.safeEmit('trace', trace);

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

export function parseWebRtcTransportDumpResponse(
	binary: FbsWebRtcTransport.DumpResponse
): WebRtcTransportDump {
	// Retrieve BaseTransportDump.
	const baseTransportDump = parseBaseTransportDump(binary.base()!);
	// Retrieve ICE candidates.
	const iceCandidates = fbsConversions.vectorFromFbs<IceCandidate>(
		binary,
		'iceCandidates',
		fbsConversions.iceCandidateFromFbs
	);
	// Retrieve ICE parameters.
	const iceParameters = fbsConversions.iceParametersFromFbs(
		binary.iceParameters()!
	);
	// Retrieve DTLS parameters.
	const dtlsParameters = fbsConversions.dtlsParametersFromFbs(
		binary.dtlsParameters()!
	);

	return {
		...baseTransportDump,
		sctpParameters: baseTransportDump.sctpParameters,
		sctpState: baseTransportDump.sctpState,
		iceRole: 'controlled',
		iceParameters: iceParameters,
		iceCandidates: iceCandidates,
		iceState: fbsConversions.iceStateFromFbs(binary.iceState()),
		dtlsParameters: dtlsParameters,
		dtlsState: fbsConversions.dtlsStateFromFbs(binary.dtlsState()),
	};
}

function createConnectRequest({
	builder,
	dtlsParameters,
}: {
	builder: flatbuffers.Builder;
	dtlsParameters: DtlsParameters;
}): number {
	// Serialize DtlsParameters. This can throw.
	const dtlsParametersOffset = fbsConversions.dtlsParametersToFbs(
		builder,
		dtlsParameters
	);

	return FbsWebRtcTransport.ConnectRequest.createConnectRequest(
		builder,
		dtlsParametersOffset
	);
}
