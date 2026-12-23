import { createSocket } from 'node:dgram';
import {
	SCTP,
	SCTP_STATE,
	WEBRTC_PPID,
	createUdpTransport as createSctpUdpTransport,
} from 'werift-sctp';
import * as mediasoup from '../';
import { enhancedOnce } from '../enhancedEvents';
import type { WorkerEvents } from '../types';

type TestContext = {
	worker?: mediasoup.types.Worker;
	router?: mediasoup.types.Router;
	plainTransport?: mediasoup.types.PlainTransport;
	dataProducer?: mediasoup.types.DataProducer;
	dataConsumer?: mediasoup.types.DataConsumer;
	sctpClient?: SCTP;
	sctpSendStreamId?: number;
};

const ctx: TestContext = {};

beforeEach(async () => {
	ctx.worker = await mediasoup.createWorker();

	ctx.router = await ctx.worker.createRouter();

	ctx.plainTransport = await ctx.router.createPlainTransport({
		// https://github.com/nodejs/node/issues/14900.
		listenInfo: { protocol: 'udp', ip: '127.0.0.1' },
		// So we don't need to call plainTransport.connect().
		comedia: true,
		enableSctp: true,
	});

	// Create an explicit SCTP outgoing stream id.
	ctx.sctpSendStreamId = 123;

	ctx.sctpClient = SCTP.client(
		createSctpUdpTransport(createSocket('udp4'), {
			port: ctx.plainTransport.tuple.localPort,
			address: ctx.plainTransport.tuple.localAddress,
		})
	);

	// Create a DataProducer with the corresponding SCTP stream id.
	ctx.dataProducer = await ctx.plainTransport.produceData({
		sctpStreamParameters: {
			streamId: ctx.sctpSendStreamId,
			ordered: true,
		},
		label: 'node-sctp',
		protocol: 'foo & bar 😀😀😀',
	});

	// Create a DataConsumer to receive messages from the DataProducer over the
	// same plainTransport.
	ctx.dataConsumer = await ctx.plainTransport.consumeData({
		dataProducerId: ctx.dataProducer.id,
	});

	let connectionTimeoutTimer: NodeJS.Timeout | undefined;

	await Promise.race([
		// Wait for SCTP to become connected in both the PlainTransport and in the
		// werift-sctp client.
		Promise.all([
			// Connect werift-sctp client (this resolves once SCTP is connected).
			ctx.sctpClient.start(5000),
			// This resolves once connected too.
			ctx.sctpClient.stateChanged.connected.asPromise(),
			// Wait for SCTP state in the mediasoup PlainTransport to be "connected".
			new Promise<void>((resolve, reject) => {
				if (ctx.plainTransport?.sctpState === 'connected') {
					resolve();
				} else {
					ctx.plainTransport?.on('sctpstatechange', state => {
						if (state === 'connected') {
							resolve();
						} else if (state === 'failed' || state === 'closed') {
							reject(
								new Error(
									'SCTP connection in PlainTransport failed or was closed'
								)
							);
						}
					});
				}
			}),
		]),
		new Promise<void>((resolve, reject) => {
			connectionTimeoutTimer = setTimeout(
				() => reject(new Error('SCTP connection timeout')),
				3000
			);
		}),
	]);

	clearTimeout(connectionTimeoutTimer);
}, 5000);

afterEach(async () => {
	await ctx.sctpClient?.stop();
	ctx.sctpClient?.transport.close();
	ctx.worker?.close();

	if (ctx.worker?.subprocessClosed === false) {
		await enhancedOnce<WorkerEvents>(ctx.worker, 'subprocessclose');
	}
});

test('SCTP state is connected', async () => {
	expect(ctx.plainTransport!.sctpState).toBe('connected');
	expect(ctx.plainTransport!.sctpNegotiatedCapabilities).toEqual({
		negotiatedMaxOutboundStreams: 65535,
		negotiatedMaxInboundStreams: 65535,
	});
	expect(ctx.sctpClient!.associationState).toBe(SCTP_STATE.ESTABLISHED);

	const dump = await ctx.plainTransport!.dump();

	expect(dump.sctpState).toBe('connected');
	expect(dump.sctpNegotiatedCapabilities).toEqual({
		negotiatedMaxOutboundStreams: 65535,
		negotiatedMaxInboundStreams: 65535,
	});
});

test('ordered DataProducer delivers all SCTP messages to the DataConsumer', async () => {
	const numMessages = 200;
	let sentMessageBytes = 0;
	let recvMessageBytes = 0;
	let numSentMessages = 0;
	let numReceivedMessages = 0;

	// It must be zero because it's the first DataConsumer on the plainTransport.
	expect(ctx.dataConsumer!.sctpStreamParameters?.streamId).toBe(0);

	await new Promise<void>((resolve, reject) => {
		sendNextMessage();

		function sendNextMessage(): void {
			const id = ++numSentMessages;
			const data = Buffer.from(String(id));
			let ppid: WEBRTC_PPID;

			// Set ppid of type WebRTC DataChannel string.
			if (id < numMessages / 2) {
				ppid = WEBRTC_PPID.STRING;
			}
			// Set ppid of type WebRTC DataChannel binary.
			else {
				ppid = WEBRTC_PPID.BINARY;
			}

			void ctx.sctpClient!.send(ctx.sctpSendStreamId!, ppid, data);

			sentMessageBytes += data.byteLength;

			if (id < numMessages) {
				sendNextMessage();
			}
		}

		ctx.sctpClient!.onReceive.subscribe(
			(streamId: number, ppid: WEBRTC_PPID, data: Buffer) => {
				// `streamId`  must be zero because it's the first SCTP incoming stream
				// (so first DataConsumer).
				if (streamId !== 0) {
					reject(new Error(`streamId should be 0 but it is ${streamId}`));

					return;
				}

				++numReceivedMessages;
				recvMessageBytes += data.byteLength;

				const id = Number(data.toString('utf8'));

				if (id !== numReceivedMessages) {
					reject(
						new Error(
							`id ${id} in message should match numReceivedMessages ${numReceivedMessages}`
						)
					);
				} else if (id === numMessages) {
					resolve();
				} else if (id < numMessages / 2 && ppid !== WEBRTC_PPID.STRING) {
					reject(
						new Error(
							`ppid in message with id ${id} should be ${WEBRTC_PPID.STRING} but it is ${ppid}`
						)
					);
				} else if (id > numMessages / 2 && ppid !== WEBRTC_PPID.BINARY) {
					reject(
						new Error(
							`ppid in message with id ${id} should be ${WEBRTC_PPID.BINARY} but it is ${ppid}`
						)
					);

					return;
				}
			}
		);
	});

	expect(numSentMessages).toBe(numMessages);
	expect(numReceivedMessages).toBe(numMessages);
	expect(recvMessageBytes).toBe(sentMessageBytes);

	await expect(ctx.dataProducer!.getStats()).resolves.toStrictEqual([
		{
			id: expect.any(String),
			type: 'data-producer',
			timestamp: expect.any(Number),
			label: ctx.dataProducer!.label,
			protocol: ctx.dataProducer!.protocol,
			sctpStreamId: ctx.dataProducer!.sctpStreamParameters!.streamId,
			sctpState: 'connected',
			messagesReceived: numMessages,
			bytesReceived: sentMessageBytes,
		},
	]);

	await expect(ctx.dataConsumer!.getStats()).resolves.toStrictEqual([
		{
			id: expect.any(String),
			type: 'data-consumer',
			timestamp: expect.any(Number),
			label: ctx.dataConsumer!.label,
			protocol: ctx.dataConsumer!.protocol,
			sctpStreamId: ctx.dataConsumer!.sctpStreamParameters!.streamId,
			sctpState: 'connected',
			messagesSent: numMessages,
			bytesSent: recvMessageBytes,
			bufferedAmount: 0,
		},
	]);

	const stats = await ctx.plainTransport!.getStats();

	expect(stats).toStrictEqual([
		{
			id: `transport-${ctx.plainTransport!.id}`,
			type: 'transport',
			timestamp: expect.any(Number),
			packetsReceived: expect.any(Number),
			packetsSent: expect.any(Number),
			bytesReceived: expect.any(Number),
			bytesSent: expect.any(Number),
			recvBitrate: expect.any(Number),
			sendBitrate: expect.any(Number),
			rtpBytesReceived: 0,
			rtpBytesSent: 0,
			recvRtpBitrate: 0,
			sendRtpBitrate: 0,
			retransmittedRtpBytesReceived: 0,
			retransmittedRtpBytesSent: 0,
			recvRetransmittedRtpBitrate: 0,
			sendRetransmittedRtpBitrate: 0,
			probationRtpBytesSent: 0,
			sendProbationRtpBitrate: 0,
			sctpState: 'connected',
		},
		{
			id: expect.stringMatching(/^tuple-rtp-/),
			type: 'tuple',
			timestamp: expect.any(Number),
			transportId: `transport-${ctx.plainTransport!.id}`,
			localAddress: '127.0.0.1',
			localPort: ctx.plainTransport!.tuple.localPort,
			remoteIp: '127.0.0.1',
			remotePort: expect.any(Number),
			protocol: 'udp',
		},
		{
			id: expect.any(String),
			type: 'sctp-transport',
			timestamp: expect.any(Number),
			transportId: `transport-${ctx.plainTransport!.id}`,
			state: 'connected',
			smoothedRoundTripTime: expect.any(Number),
			congestionWindow: expect.any(Number),
			receiverWindow: expect.any(Number),
			mtu: 1191,
			unackData: expect.any(Number),
			packetsSent: expect.any(Number),
			packetsReceived: expect.any(Number),
			messagesSent: expect.any(Number),
			messagesReceived: expect.any(Number),
			retransmittedPacketsSent: expect.any(Number),
			retransmittedBytesSent: expect.any(Number),
		},
	]);

	const transportStats = stats.find(
		(stat): stat is mediasoup.types.TransportStats => stat.type === 'transport'
	)!;
	const sctpTransportStats = stats.find(
		(stat): stat is mediasoup.types.SctpTransportStats =>
			stat.type === 'sctp-transport'
	)!;

	// Without DTLS, every UDP datagram carries one SCTP packet.
	expect(transportStats.packetsSent).toBe(sctpTransportStats.packetsSent);
	expect(transportStats.packetsReceived).toBe(
		sctpTransportStats.packetsReceived
	);
	// Bytes also include SCTP headers and control chunks.
	expect(transportStats.bytesSent).toBeGreaterThan(recvMessageBytes);
	expect(transportStats.bytesReceived).toBeGreaterThan(sentMessageBytes);

	expect(await ctx.dataConsumer!.getBufferedAmount()).toBe(0);
}, 10000);

test('can send messages from the SCTP DataConsumer', async () => {
	expect(await ctx.dataConsumer!.getBufferedAmount()).toBe(0);

	// We can send messages directly from the DataConsumer and it should return
	// current buffered amount, so 0 bytes.
	await expect(ctx.dataConsumer!.send('foo')).resolves.toBe(0);
}, 2000);
