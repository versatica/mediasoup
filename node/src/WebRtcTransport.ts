import { Logger } from './Logger';
import { EnhancedEventEmitter } from './enhancedEvents';
import type {
	WebRtcTransportDump,
	WebRtcTransportEvents,
	WebRtcTransportObserver,
	WebRtcTransportObserverEvents,
	WebRtcTransport,
} from './WebRtcTransportTypes';
import type { TransportTuple, Transport } from './TransportTypes';
import { TransportConstructorOptions, TransportImpl } from './Transport';
import type {
	IceState,
	IceRole,
	IceCandidate,
	IceParameters,
} from './iceTypes';
import type { DtlsState, DtlsParameters } from './dtlsTypes';
import type {
	SctpState,
	SctpParameters,
	SctpNegotiatedCapabilities,
} from './sctpTypes';
import type { AppData } from './types';
import * as utils from './utils';
import * as fbsConversions from './fbsConversions';
import type { ChannelNotification as FbsChannelNotification } from './fbs/channel/channel-notification';
import { ChannelNotificationBody as FbsChannelNotificationBody } from './fbs/channel/channel-notification-body';
import { ChannelRequestBody as FbsChannelRequestBody } from './fbs/channel/channel-request-body';
import { TransportDumpRequest as FbsTransportDumpRequest } from './fbs/rtc/transport-dump-request';
import { TransportSctpNegotiatedCapabilitiesNotification as FbsTransportSctpNegotiatedCapabilitiesNotification } from './fbs/rtc/transport-sctp-negotiated-capabilities-notification';
import { TransportSctpStateChangeNotification as FbsTransportSctpStateChangeNotification } from './fbs/rtc/transport-sctp-state-change-notification';
import { TransportTraceNotification as FbsTransportTraceNotification } from './fbs/rtc/transport-trace-notification';
import { WebRtcTransportConnectRequest as FbsWebRtcTransportConnectRequest } from './fbs/rtc/web-rtc-transport-connect-request';
import { WebRtcTransportConnectResponse as FbsWebRtcTransportConnectResponse } from './fbs/rtc/web-rtc-transport-connect-response';
import { WebRtcTransportDtlsStateChangeNotification as FbsWebRtcTransportDtlsStateChangeNotification } from './fbs/rtc/web-rtc-transport-dtls-state-change-notification';
import { WebRtcTransportDump as FbsWebRtcTransportDump } from './fbs/rtc/web-rtc-transport-dump';
import { WebRtcTransportIceSelectedTupleChangeNotification as FbsWebRtcTransportIceSelectedTupleChangeNotification } from './fbs/rtc/web-rtc-transport-ice-selected-tuple-change-notification';
import { WebRtcTransportIceStateChangeNotification as FbsWebRtcTransportIceStateChangeNotification } from './fbs/rtc/web-rtc-transport-ice-state-change-notification';
import { WebRtcTransportRestartIceRequest as FbsWebRtcTransportRestartIceRequest } from './fbs/rtc/web-rtc-transport-restart-ice-request';
import { WebRtcTransportRestartIceResponse as FbsWebRtcTransportRestartIceResponse } from './fbs/rtc/web-rtc-transport-restart-ice-response';

type WebRtcTransportConstructorOptions<WebRtcTransportAppData> =
	TransportConstructorOptions<WebRtcTransportAppData> & {
		data: WebRtcTransportData;
	};

export type WebRtcTransportData = {
	iceRole: IceRole;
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

	get iceRole(): IceRole {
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
			FbsChannelRequestBody.TransportDump,
			FbsTransportDumpRequest.createTransportDumpRequest(
				this.channel.bufferBuilder
			),
			this.internal.transportId
		);

		/* Decode Response. */
		const data = new FbsWebRtcTransportDump();

		response.body(data);

		return fbsConversions.webRtcTransportDumpFromFbs(data);
	}

	async connect({
		dtlsParameters,
	}: {
		dtlsParameters: DtlsParameters;
	}): Promise<void> {
		logger.debug('connect()');

		/* Build Request. */
		const builder = this.channel.bufferBuilder;
		// This can throw.
		const dtlsParametersOffset = fbsConversions.dtlsParametersToFbs(
			builder,
			dtlsParameters
		);
		const requestOffset =
			FbsWebRtcTransportConnectRequest.createWebRtcTransportConnectRequest(
				builder,
				dtlsParametersOffset
			);

		// Wait for response.
		const response = await this.channel.request(
			FbsChannelRequestBody.WebRtcTransportConnect,
			requestOffset,
			this.internal.transportId
		);

		/* Decode Response. */
		const data = new FbsWebRtcTransportConnectResponse();

		response.body(data);

		// Update data.
		this.#data.dtlsParameters.role = fbsConversions.dtlsRoleFromFbs(
			data.dtlsLocalRole()
		);
	}

	async restartIce(): Promise<IceParameters> {
		logger.debug('restartIce()');

		const response = await this.channel.request(
			FbsChannelRequestBody.WebRtcTransportRestartIce,
			FbsWebRtcTransportRestartIceRequest.createWebRtcTransportRestartIceRequest(
				this.channel.bufferBuilder
			),
			this.internal.transportId
		);

		/* Decode Response. */
		const restartIceResponse = new FbsWebRtcTransportRestartIceResponse();

		response.body(restartIceResponse);

		const iceParameters = fbsConversions.iceParametersFromFbs(
			restartIceResponse.iceParameters()!
		);

		this.#data.iceParameters = iceParameters;

		return iceParameters;
	}

	private handleWorkerNotifications(): void {
		this.channel.on(
			this.internal.transportId,
			(notification: FbsChannelNotification) => {
				switch (notification.bodyType()) {
					case FbsChannelNotificationBody.WebRtcTransportIceStateChange: {
						const iceStateChangeNotification =
							new FbsWebRtcTransportIceStateChangeNotification();

						notification.body(iceStateChangeNotification);

						const iceState = fbsConversions.iceStateFromFbs(
							iceStateChangeNotification.iceState()
						);

						this.#data.iceState = iceState;

						this.safeEmit('icestatechange', iceState);

						// Emit observer event.
						this.observer.safeEmit('icestatechange', iceState);

						break;
					}

					case FbsChannelNotificationBody.WebRtcTransportIceSelectedTupleChange: {
						const iceSelectedTupleChangeNotification =
							new FbsWebRtcTransportIceSelectedTupleChangeNotification();

						notification.body(iceSelectedTupleChangeNotification);

						const iceSelectedTuple = fbsConversions.transportTupleFromFbs(
							iceSelectedTupleChangeNotification.tuple()!
						);

						this.#data.iceSelectedTuple = iceSelectedTuple;

						this.safeEmit('iceselectedtuplechange', iceSelectedTuple);

						// Emit observer event.
						this.observer.safeEmit('iceselectedtuplechange', iceSelectedTuple);

						break;
					}

					case FbsChannelNotificationBody.WebRtcTransportDtlsStateChange: {
						const dtlsStateChangeNotification =
							new FbsWebRtcTransportDtlsStateChangeNotification();

						notification.body(dtlsStateChangeNotification);

						const dtlsState = fbsConversions.dtlsStateFromFbs(
							dtlsStateChangeNotification.dtlsState()
						);

						this.#data.dtlsState = dtlsState;

						if (dtlsState === 'connected') {
							this.#data.dtlsRemoteCert =
								dtlsStateChangeNotification.remoteCert()!;
						}

						this.safeEmit('dtlsstatechange', dtlsState);

						// Emit observer event.
						this.observer.safeEmit('dtlsstatechange', dtlsState);

						break;
					}

					case FbsChannelNotificationBody.TransportSctpStateChange: {
						const sctpStateChangeNotification =
							new FbsTransportSctpStateChangeNotification();

						notification.body(sctpStateChangeNotification);

						const sctpState = fbsConversions.sctpStateFromFbs(
							sctpStateChangeNotification.sctpState()
						);

						this.#data.sctpState = sctpState;

						this.safeEmit('sctpstatechange', sctpState);

						// Emit observer event.
						this.observer.safeEmit('sctpstatechange', sctpState);

						break;
					}

					case FbsChannelNotificationBody.TransportSctpNegotiatedCapabilities: {
						const sctpNegotiatedCapabilitiesNotification =
							new FbsTransportSctpNegotiatedCapabilitiesNotification();

						notification.body(sctpNegotiatedCapabilitiesNotification);

						const sctpNegotiatedCapabilities: SctpNegotiatedCapabilities = {
							negotiatedMaxOutboundStreams:
								sctpNegotiatedCapabilitiesNotification
									.negotiatedCapabilities()!
									.negotiatedMaxOutboundStreams(),
							negotiatedMaxInboundStreams:
								sctpNegotiatedCapabilitiesNotification
									.negotiatedCapabilities()!
									.negotiatedMaxInboundStreams(),
						};

						this.#data.sctpNegotiatedCapabilities = sctpNegotiatedCapabilities;

						super.handleSctpNegotiatedCapabilities(sctpNegotiatedCapabilities);

						break;
					}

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
