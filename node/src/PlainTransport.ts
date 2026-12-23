import { Logger } from './Logger';
import { EnhancedEventEmitter } from './enhancedEvents';
import type {
	PlainTransportDump,
	PlainTransportEvents,
	PlainTransportObserver,
	PlainTransportObserverEvents,
	PlainTransport,
} from './PlainTransportTypes';
import type { TransportTuple, Transport } from './TransportTypes';
import { TransportConstructorOptions, TransportImpl } from './Transport';
import type { SrtpParameters } from './srtpTypes';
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
import { PlainTransportConnectRequest as FbsPlainTransportConnectRequest } from './fbs/rtc/plain-transport-connect-request';
import { PlainTransportConnectResponse as FbsPlainTransportConnectResponse } from './fbs/rtc/plain-transport-connect-response';
import { PlainTransportDump as FbsPlainTransportDump } from './fbs/rtc/plain-transport-dump';
import { PlainTransportRtcpTupleNotification as FbsPlainTransportRtcpTupleNotification } from './fbs/rtc/plain-transport-rtcp-tuple-notification';
import { PlainTransportTupleNotification as FbsPlainTransportTupleNotification } from './fbs/rtc/plain-transport-tuple-notification';
import { TransportDumpRequest as FbsTransportDumpRequest } from './fbs/rtc/transport-dump-request';
import { TransportSctpNegotiatedCapabilitiesNotification as FbsTransportSctpNegotiatedCapabilitiesNotification } from './fbs/rtc/transport-sctp-negotiated-capabilities-notification';
import { TransportSctpStateChangeNotification as FbsTransportSctpStateChangeNotification } from './fbs/rtc/transport-sctp-state-change-notification';
import { TransportTraceNotification as FbsTransportTraceNotification } from './fbs/rtc/transport-trace-notification';

type PlainTransportConstructorOptions<PlainTransportAppData> =
	TransportConstructorOptions<PlainTransportAppData> & {
		data: PlainTransportData;
	};

export type PlainTransportData = {
	rtcpMux?: boolean;
	comedia?: boolean;
	tuple: TransportTuple;
	rtcpTuple?: TransportTuple;
	sctpParameters?: SctpParameters;
	sctpState?: SctpState;
	sctpNegotiatedCapabilities?: SctpNegotiatedCapabilities;
	srtpParameters?: SrtpParameters;
};

const logger = new Logger('PlainTransport');

export class PlainTransportImpl<PlainTransportAppData extends AppData = AppData>
	extends TransportImpl<
		PlainTransportAppData,
		PlainTransportEvents,
		PlainTransportObserver
	>
	implements Transport, PlainTransport
{
	// PlainTransport data.
	readonly #data: PlainTransportData;

	constructor(
		options: PlainTransportConstructorOptions<PlainTransportAppData>
	) {
		const observer: PlainTransportObserver =
			new EnhancedEventEmitter<PlainTransportObserverEvents>();

		super(options, observer);

		logger.debug('constructor()');

		const { data } = options;

		this.#data = {
			rtcpMux: data.rtcpMux,
			comedia: data.comedia,
			tuple: data.tuple,
			rtcpTuple: data.rtcpTuple,
			sctpParameters: data.sctpParameters,
			sctpState: data.sctpState,
			srtpParameters: data.srtpParameters,
		};

		this.handleWorkerNotifications();
		this.handleListenerError();
	}

	get type(): 'plain' {
		return 'plain';
	}

	override get observer(): PlainTransportObserver {
		return super.observer;
	}

	get tuple(): TransportTuple {
		return utils.clone(this.#data.tuple);
	}

	get rtcpTuple(): TransportTuple | undefined {
		return utils.clone(this.#data.rtcpTuple);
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

	get srtpParameters(): SrtpParameters | undefined {
		return utils.clone(this.#data.srtpParameters);
	}

	override close(): void {
		if (this.closed) {
			return;
		}

		if (this.#data.sctpState) {
			this.#data.sctpState = 'closed';
		}

		super.close();
	}

	override routerClosed(): void {
		if (this.closed) {
			return;
		}

		if (this.#data.sctpState) {
			this.#data.sctpState = 'closed';
		}

		super.routerClosed();
	}

	async dump(): Promise<PlainTransportDump> {
		logger.debug('dump()');

		const response = await this.channel.request(
			FbsChannelRequestBody.TransportDump,
			FbsTransportDumpRequest.createTransportDumpRequest(
				this.channel.bufferBuilder
			),
			this.internal.transportId
		);

		/* Decode Response. */
		const data = new FbsPlainTransportDump();

		response.body(data);

		return fbsConversions.plainTransportDumpFromFbs(data);
	}

	async connect({
		ip,
		port,
		rtcpPort,
		srtpParameters,
	}: {
		ip?: string;
		port?: number;
		rtcpPort?: number;
		srtpParameters?: SrtpParameters;
	}): Promise<void> {
		logger.debug('connect()');

		/* Build Request. */
		const builder = this.channel.bufferBuilder;
		let ipOffset = 0;
		let srtpParametersOffset = 0;

		if (ip) {
			ipOffset = builder.createString(ip);
		}

		if (srtpParameters) {
			srtpParametersOffset = fbsConversions.srtpParametersToFbs(
				builder,
				srtpParameters
			);
		}

		FbsPlainTransportConnectRequest.startPlainTransportConnectRequest(builder);
		FbsPlainTransportConnectRequest.addIp(builder, ipOffset);

		if (typeof port === 'number') {
			FbsPlainTransportConnectRequest.addPort(builder, port);
		}

		if (typeof rtcpPort === 'number') {
			FbsPlainTransportConnectRequest.addRtcpPort(builder, rtcpPort);
		}

		if (srtpParameters) {
			FbsPlainTransportConnectRequest.addSrtpParameters(
				builder,
				srtpParametersOffset
			);
		}

		const requestOffset =
			FbsPlainTransportConnectRequest.endPlainTransportConnectRequest(builder);

		// Wait for response.
		const response = await this.channel.request(
			FbsChannelRequestBody.PlainTransportConnect,
			requestOffset,
			this.internal.transportId
		);

		/* Decode Response. */
		const data = new FbsPlainTransportConnectResponse();

		response.body(data);

		// Update data.
		if (data.tuple()) {
			this.#data.tuple = fbsConversions.transportTupleFromFbs(data.tuple()!);
		}

		if (data.rtcpTuple()) {
			this.#data.rtcpTuple = fbsConversions.transportTupleFromFbs(
				data.rtcpTuple()!
			);
		}

		if (data.srtpParameters()) {
			this.#data.srtpParameters = fbsConversions.srtpParametersFromFbs(
				data.srtpParameters()!
			);
		}
	}

	private handleWorkerNotifications(): void {
		this.channel.on(
			this.internal.transportId,
			(notification: FbsChannelNotification) => {
				switch (notification.bodyType()) {
					case FbsChannelNotificationBody.PlainTransportTuple: {
						const tupleNotification = new FbsPlainTransportTupleNotification();

						notification.body(tupleNotification);

						const tuple = fbsConversions.transportTupleFromFbs(
							tupleNotification.tuple()!
						);

						this.#data.tuple = tuple;

						this.safeEmit('tuple', tuple);

						// Emit observer event.
						this.observer.safeEmit('tuple', tuple);

						break;
					}

					case FbsChannelNotificationBody.PlainTransportRtcpTuple: {
						const rtcpTupleNotification =
							new FbsPlainTransportRtcpTupleNotification();

						notification.body(rtcpTupleNotification);

						const rtcpTuple = fbsConversions.transportTupleFromFbs(
							rtcpTupleNotification.tuple()!
						);

						this.#data.rtcpTuple = rtcpTuple;

						this.safeEmit('rtcptuple', rtcpTuple);

						// Emit observer event.
						this.observer.safeEmit('rtcptuple', rtcpTuple);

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
