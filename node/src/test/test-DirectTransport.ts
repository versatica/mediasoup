import * as mediasoup from '../';
import { enhancedOnce } from '../enhancedEvents';
import type { DirectTransportEvents } from '../DirectTransportTypes';
import { WorkerClosedError, NotFoundError } from '../errors';
import type { WorkerEvents } from '../types';

type TestContext = {
	worker?: mediasoup.types.Worker;
	router?: mediasoup.types.Router;
};

const ctx: TestContext = {};

beforeEach(async () => {
	ctx.worker = await mediasoup.createWorker();
	ctx.router = await ctx.worker.createRouter();
});

afterEach(async () => {
	ctx.worker?.close();

	if (ctx.worker?.subprocessClosed === false) {
		await enhancedOnce<WorkerEvents>(ctx.worker, 'subprocessclose');
	}
});

test('router.createDirectTransport() succeeds', async () => {
	const onObserverNewTransport = jest.fn();

	ctx.router!.observer.once('newtransport', onObserverNewTransport);

	const directTransport = await ctx.router!.createDirectTransport({
		maxSendMessageSize: 1024,
		maxReceiveMessageSize: 1024,
		appData: { foo: 'bar' },
	});

	await expect(ctx.router!.dump()).resolves.toMatchObject({
		transportIds: [directTransport.id],
	});

	expect(onObserverNewTransport).toHaveBeenCalledTimes(1);
	expect(onObserverNewTransport).toHaveBeenCalledWith(directTransport);
	expect(typeof directTransport.id).toBe('string');
	expect(directTransport.type).toBe('direct');
	expect(directTransport.closed).toBe(false);
	expect(directTransport.appData).toEqual({ foo: 'bar' });

	const dump = await directTransport.dump();

	expect(dump.id).toBe(directTransport.id);
	expect(dump.producerIds).toEqual([]);
	expect(dump.consumerIds).toEqual([]);
	expect(dump.dataProducerIds).toEqual([]);
	expect(dump.dataConsumerIds).toEqual([]);
	expect(dump.recvRtpExtensionMapping).toBeDefined();
	expect(typeof dump.rtpListener).toBe('object');

	directTransport.close();
	expect(directTransport.closed).toBe(true);
}, 2000);

test('directTransport.getStats() succeeds', async () => {
	const directTransport = await ctx.router!.createDirectTransport();

	const stats = await directTransport.getStats();

	expect(stats).toStrictEqual([
		{
			id: `transport-${directTransport.id}`,
			type: 'transport',
			timestamp: expect.any(Number),
			packetsReceived: 0,
			packetsSent: 0,
			bytesReceived: 0,
			bytesSent: 0,
			recvBitrate: 0,
			sendBitrate: 0,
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
		},
	]);
}, 2000);

test('directTransport.connect() succeeds', async () => {
	const directTransport = await ctx.router!.createDirectTransport();

	await expect(directTransport.connect()).resolves.toBeUndefined();
}, 2000);

test('dataProducer.send() succeeds', async () => {
	const directTransport = await ctx.router!.createDirectTransport();
	const dataProducer = await directTransport.produceData({
		label: 'foo',
		protocol: 'bar',
		appData: { foo: 'bar' },
	});
	const dataConsumer = await directTransport.consumeData({
		dataProducerId: dataProducer.id,
	});
	const numMessages = 200;
	const pauseSendingAtMessage = 10;
	const resumeSendingAtMessage = 20;
	const pauseReceivingAtMessage = 40;
	const resumeReceivingAtMessage = 60;
	const expectedReceivedNumMessages =
		numMessages -
		(resumeSendingAtMessage - pauseSendingAtMessage) -
		(resumeReceivingAtMessage - pauseReceivingAtMessage);

	let sentMessageBytes = 0;
	let effectivelySentMessageBytes = 0;
	let recvMessageBytes = 0;
	let numSentMessages = 0;
	let numReceivedMessages = 0;

	async function sendNextMessage(): Promise<void> {
		const id = ++numSentMessages;
		let message: Buffer | string;

		if (id === pauseSendingAtMessage) {
			await dataProducer.pause();
		} else if (id === resumeSendingAtMessage) {
			await dataProducer.resume();
		} else if (id === pauseReceivingAtMessage) {
			await dataConsumer.pause();
		} else if (id === resumeReceivingAtMessage) {
			await dataConsumer.resume();
		}

		let messageSize: number;

		// Send string (WebRTC DataChannel string).
		if (id < numMessages / 2) {
			message = String(id);
			messageSize = Buffer.from(message).byteLength;
		}
		// Send string (WebRTC DataChannel binary).
		else {
			message = Buffer.from(String(id));
			messageSize = message.byteLength;
		}

		dataProducer.send(message);

		sentMessageBytes += messageSize;

		if (!dataProducer.paused && !dataConsumer.paused) {
			effectivelySentMessageBytes += messageSize;
		}

		if (id < numMessages) {
			void sendNextMessage();
		}
	}

	await new Promise<void>((resolve, reject) => {
		dataProducer.on('listenererror', (eventName, error) => {
			reject(
				new Error(
					`dataProducer 'listenererror' [eventName:${eventName}]: ${error.toString()}`
				)
			);
		});

		dataConsumer.on('listenererror', (eventName, error) => {
			reject(
				new Error(
					`dataConsumer 'listenererror' [eventName:${eventName}]: ${error.toString()}`
				)
			);
		});

		dataConsumer.on('message', (message, ppid) => {
			++numReceivedMessages;

			// message is always a Buffer.
			recvMessageBytes += message.byteLength;

			const id = Number(message.toString('utf8'));

			if (id === numMessages) {
				resolve();
			}
			// PPID of WebRTC DataChannel string.
			else if (id < numMessages / 2 && ppid !== 51) {
				reject(
					new Error(
						`ppid in message with id ${id} should be 51 but it is ${ppid}`
					)
				);
			}
			// PPID of WebRTC DataChannel binary.
			else if (id > numMessages / 2 && ppid !== 53) {
				reject(
					new Error(
						`ppid in message with id ${id} should be 53 but it is ${ppid}`
					)
				);
			}
		});

		void sendNextMessage();
	});

	expect(numSentMessages).toBe(numMessages);
	expect(numReceivedMessages).toBe(expectedReceivedNumMessages);
	expect(recvMessageBytes).toBe(effectivelySentMessageBytes);

	await expect(dataProducer.getStats()).resolves.toStrictEqual([
		{
			id: expect.any(String),
			type: 'data-producer',
			timestamp: expect.any(Number),
			label: dataProducer.label,
			protocol: dataProducer.protocol,
			messagesReceived: numMessages,
			bytesReceived: sentMessageBytes,
		},
	]);

	await expect(dataConsumer.getStats()).resolves.toStrictEqual([
		{
			id: expect.any(String),
			type: 'data-consumer',
			timestamp: expect.any(Number),
			label: dataConsumer.label,
			protocol: dataConsumer.protocol,
			messagesSent: expectedReceivedNumMessages,
			bytesSent: recvMessageBytes,
			bufferedAmount: 0,
		},
	]);
}, 5000);

test('dataProducer.send() with subchannels succeeds', async () => {
	const directTransport = await ctx.router!.createDirectTransport();
	const dataProducer = await directTransport.produceData();
	const dataConsumer1 = await directTransport.consumeData({
		dataProducerId: dataProducer.id,
		subchannels: [1, 11, 666],
	});
	const dataConsumer2 = await directTransport.consumeData({
		dataProducerId: dataProducer.id,
		subchannels: [2, 22, 666],
	});
	const expectedReceivedNumMessages1 = 7;
	const expectedReceivedNumMessages2 = 5;
	const receivedMessages1: string[] = [];
	const receivedMessages2: string[] = [];

	await new Promise<void>(resolve => {
		// Must be received by dataConsumer1 and dataConsumer2.
		dataProducer.send(
			'both',
			/* ppid */ undefined,
			/* subchannels */ undefined,
			/* requiredSubchannel */ undefined
		);

		// Must be received by dataConsumer1 and dataConsumer2.
		dataProducer.send(
			'both',
			/* ppid */ undefined,
			/* subchannels */ [1, 2],
			/* requiredSubchannel */ undefined
		);

		// Must be received by dataConsumer1 and dataConsumer2.
		dataProducer.send(
			'both',
			/* ppid */ undefined,
			/* subchannels */ [11, 22, 33],
			/* requiredSubchannel */ 666
		);

		// Must not be received by neither dataConsumer1 nor dataConsumer2.
		dataProducer.send(
			'none',
			/* ppid */ undefined,
			/* subchannels */ [3],
			/* requiredSubchannel */ 666
		);

		// Must not be received by neither dataConsumer1 nor dataConsumer2.
		dataProducer.send(
			'none',
			/* ppid */ undefined,
			/* subchannels */ [666],
			/* requiredSubchannel */ 3
		);

		// Must be received by dataConsumer1.
		dataProducer.send(
			'dc1',
			/* ppid */ undefined,
			/* subchannels */ [1],
			/* requiredSubchannel */ undefined
		);

		// Must be received by dataConsumer1.
		dataProducer.send(
			'dc1',
			/* ppid */ undefined,
			/* subchannels */ [11],
			/* requiredSubchannel */ 1
		);

		// Must be received by dataConsumer1.
		dataProducer.send(
			'dc1',
			/* ppid */ undefined,
			/* subchannels */ [666],
			/* requiredSubchannel */ 11
		);

		// Must be received by dataConsumer2.
		dataProducer.send(
			'dc2',
			/* ppid */ undefined,
			/* subchannels */ [666],
			/* requiredSubchannel */ 2
		);

		// Make dataConsumer2 also subscribe to subchannel 1.
		// NOTE: No need to await for this call.
		void dataConsumer2.setSubchannels([...dataConsumer2.subchannels, 1]);

		// Must be received by dataConsumer1 and dataConsumer2.
		dataProducer.send(
			'both',
			/* ppid */ undefined,
			/* subchannels */ [1],
			/* requiredSubchannel */ 666
		);

		dataConsumer1.on('message', message => {
			receivedMessages1.push(message.toString('utf8'));

			if (
				receivedMessages1.length === expectedReceivedNumMessages1 &&
				receivedMessages2.length === expectedReceivedNumMessages2
			) {
				resolve();
			}
		});

		dataConsumer2.on('message', message => {
			receivedMessages2.push(message.toString('utf8'));

			if (
				receivedMessages1.length === expectedReceivedNumMessages1 &&
				receivedMessages2.length === expectedReceivedNumMessages2
			) {
				resolve();
			}
		});
	});

	expect(receivedMessages1.length).toBe(expectedReceivedNumMessages1);
	expect(receivedMessages2.length).toBe(expectedReceivedNumMessages2);

	for (const message of receivedMessages1) {
		expect(['both', 'dc1'].includes(message)).toBe(true);
		expect(['dc2'].includes(message)).toBe(false);
	}

	for (const message of receivedMessages2) {
		expect(['both', 'dc2'].includes(message)).toBe(true);
		expect(['dc1'].includes(message)).toBe(false);
	}
}, 5000);

test('dataProducer.send() with non WebRTC PPID succeeds', async () => {
	const directTransport = await ctx.router!.createDirectTransport();
	const dataProducer = await directTransport.produceData();
	const dataConsumer = await directTransport.consumeData({
		dataProducerId: dataProducer.id,
	});

	const messagePromise: Promise<[Buffer, number]> = new Promise(resolve => {
		dataConsumer.once('message', (message, ppid) => resolve([message, ppid]));
	});

	dataProducer.send(Buffer.from('hello'), /* ppid */ 4242);

	const [message, ppid] = await messagePromise;

	expect(message.toString('utf8')).toBe('hello');
	expect(ppid).toBe(4242);
}, 2000);

test('dataProducer.send() with wrong subchannels throws TypeError', async () => {
	const directTransport = await ctx.router!.createDirectTransport();
	const dataProducer = await directTransport.produceData();

	expect(() =>
		dataProducer.send('foo', /* ppid */ undefined, /* subchannels */ [1, 65536])
	).toThrow(TypeError);

	expect(() =>
		dataProducer.send(
			'foo',
			/* ppid */ undefined,
			/* subchannels */ undefined,
			/* requiredSubchannel */ -1
		)
	).toThrow(TypeError);

	expect(() =>
		dataProducer.send(
			'foo',
			/* ppid */ undefined,
			/* subchannels */ undefined,
			/* requiredSubchannel */ undefined,
			/* ignoredSubchannel */ 65536
		)
	).toThrow(TypeError);
}, 2000);

test('directTransport.produce() removes BWE stuff from RTP parameters', async () => {
	const router = await ctx.worker!.createRouter({
		mediaCodecs: [
			{
				kind: 'video',
				mimeType: 'video/VP8',
				clockRate: 90000,
			},
		],
	});

	const directTransport = await router.createDirectTransport();

	const producer = await directTransport.produce({
		kind: 'video',
		rtpParameters: {
			mid: 'VIDEO',
			codecs: [
				{
					mimeType: 'video/VP8',
					payloadType: 112,
					clockRate: 90000,
					rtcpFeedback: [
						{ type: 'nack', parameter: 'pli' },
						{ type: 'goog-remb' },
						{ type: 'transport-cc' },
					],
				},
			],
			headerExtensions: [
				{
					uri: 'http://www.webrtc.org/experiments/rtp-hdrext/abs-send-time',
					id: 4,
				},
				{
					uri: 'http://www.ietf.org/id/draft-holmer-rmcat-transport-wide-cc-extensions-01',
					id: 5,
				},
				{
					uri: 'urn:3gpp:video-orientation',
					id: 13,
				},
			],
			encodings: [{ ssrc: 22222222 }],
			rtcp: { cname: 'video-1' },
		},
	});

	expect(producer.rtpParameters.headerExtensions).toEqual([
		{
			uri: 'urn:3gpp:video-orientation',
			id: 13,
			encrypt: false,
			parameters: {},
		},
	]);
	expect(producer.rtpParameters.codecs[0]!.rtcpFeedback).toEqual([
		{ type: 'nack', parameter: 'pli' },
	]);

	router.close();
}, 2000);

test('directTransport.consume() removes BWE stuff from RTP parameters', async () => {
	const router = await ctx.worker!.createRouter({
		mediaCodecs: [
			{
				kind: 'video',
				mimeType: 'video/VP8',
				clockRate: 90000,
			},
		],
	});

	const directTransport = await router.createDirectTransport();

	const producer = await directTransport.produce({
		kind: 'video',
		rtpParameters: {
			mid: 'VIDEO',
			codecs: [
				{
					mimeType: 'video/VP8',
					payloadType: 112,
					clockRate: 90000,
					rtcpFeedback: [{ type: 'nack', parameter: 'pli' }],
				},
			],
			encodings: [{ ssrc: 22222222 }],
			rtcp: { cname: 'video-1' },
		},
	});

	// Consume with the full Router RTP capabilities, which do include the BWE
	// header extensions and RTCP feedback.
	const consumer = await directTransport.consume({
		producerId: producer.id,
		rtpCapabilities: router.rtpCapabilities,
	});

	expect(
		consumer.rtpParameters.headerExtensions!.map(ext => ext.uri)
	).not.toContain('http://www.webrtc.org/experiments/rtp-hdrext/abs-send-time');
	expect(
		consumer.rtpParameters.headerExtensions!.map(ext => ext.uri)
	).not.toContain(
		'http://www.ietf.org/id/draft-holmer-rmcat-transport-wide-cc-extensions-01'
	);

	for (const codec of consumer.rtpParameters.codecs) {
		expect(codec.rtcpFeedback!.map(fb => fb.type)).not.toContain('goog-remb');
		expect(codec.rtcpFeedback!.map(fb => fb.type)).not.toContain(
			'transport-cc'
		);
	}

	router.close();
}, 2000);

test('DirectTransport methods reject if closed', async () => {
	const directTransport = await ctx.router!.createDirectTransport();
	const onObserverClose = jest.fn();

	directTransport.observer.once('close', onObserverClose);
	directTransport.close();

	expect(onObserverClose).toHaveBeenCalledTimes(1);
	expect(directTransport.closed).toBe(true);

	await expect(directTransport.dump()).rejects.toThrow(NotFoundError);

	await expect(directTransport.getStats()).rejects.toThrow(NotFoundError);
}, 2000);

test('DirectTransport emits "routerclose" if Router is closed', async () => {
	const directTransport = await ctx.router!.createDirectTransport();
	const onObserverClose = jest.fn();

	directTransport.observer.once('close', onObserverClose);

	const promise = enhancedOnce<DirectTransportEvents>(
		directTransport,
		'routerclose'
	);

	ctx.router!.close();
	await promise;

	expect(onObserverClose).toHaveBeenCalledTimes(1);
	expect(directTransport.closed).toBe(true);

	await expect(directTransport.getStats()).rejects.toThrow(NotFoundError);
}, 2000);

test('DirectTransport emits "routerclose" if Worker is closed', async () => {
	const directTransport = await ctx.router!.createDirectTransport();
	const onObserverClose = jest.fn();

	directTransport.observer.once('close', onObserverClose);

	const promise = enhancedOnce<DirectTransportEvents>(
		directTransport,
		'routerclose'
	);

	ctx.worker!.close();
	await promise;

	expect(onObserverClose).toHaveBeenCalledTimes(1);
	expect(directTransport.closed).toBe(true);

	await expect(directTransport.getStats()).rejects.toThrow(WorkerClosedError);
}, 2000);

test('RTP fan-out isolates MID collisions and RTX mappings after NACK', async () => {
	const router = await ctx.worker!.createRouter({
		mediaCodecs: [
			{
				kind: 'video',
				mimeType: 'video/VP8',
				clockRate: 90000,
				preferredPayloadType: 100,
			},
		],
	});
	const transport = await router.createDirectTransport();
	const vp8 = {
		mimeType: 'video/VP8',
		payloadType: 112,
		clockRate: 90000,
		rtcpFeedback: [{ type: 'nack' }],
	};
	const producer = await transport.produce({
		kind: 'video',
		rtpParameters: { codecs: [vp8], encodings: [{ ssrc: 1234 }] },
	});
	const options = {
		producerId: producer.id,
		rtpCapabilities: router.rtpCapabilities,
	};
	const mapped = await transport.consume({
		...options,
		rtpParameters: {
			mid: 'A',
			codecs: [
				{ ...vp8, payloadType: 96 },
				{
					mimeType: 'video/rtx',
					payloadType: 97,
					clockRate: 90000,
					parameters: { apt: 96 },
				},
			],
			// ID 4 is occupied by the Router's abs-send-time extension.
			headerExtensions: [{ uri: 'urn:ietf:params:rtp-hdrext:sdes:mid', id: 4 }],
		},
	});
	const regular = await transport.consume({ ...options, mid: 'B' });
	const nextPacket = (consumer: mediasoup.types.Consumer): Promise<Buffer> =>
		new Promise<Buffer>(resolve => consumer.once('rtp', resolve));
	const packets = Promise.all([nextPacket(mapped), nextPacket(regular)]);

	// VP8 key frame, sequence 1, SSRC 1234.
	producer.send(
		Buffer.from('80f0000100000001000004d2100000009d012a10001000', 'hex')
	);
	const [first, second] = await packets;

	function checkMid(packet: Buffer, id: number, mid: string): number {
		expect(packet.readUInt16BE(12)).toBe(0xbede);
		const end = 16 + 4 * packet.readUInt16BE(14);
		const values: string[] = [];

		for (let pos = 16; pos < end;) {
			const header = packet.readUInt8(pos++);

			if (header === 0) {
				continue;
			}
			const length = (header & 15) + 1;

			if (header >> 4 === id) {
				values.push(packet.toString('ascii', pos, pos + length));
			}
			pos += length;
		}
		expect(values).toEqual([mid]);

		return end;
	}

	expect(first.readUInt8(1) & 127).toBe(96);
	expect(second.readUInt8(1) & 127).toBe(100);
	for (const [consumer, packet, id, mid, rtxPt] of [
		[mapped, first, 4, 'A', 97],
		[
			regular,
			second,
			1,
			'B',
			regular.rtpParameters.codecs.find(
				codec => codec.mimeType === 'video/rtx'
			)!.payloadType,
		],
	] as const) {
		const payload = checkMid(packet, id, mid);
		const nack = Buffer.from('81cd0003000000010000000000000000', 'hex');

		nack.writeUInt32BE(packet.readUInt32BE(8), 8);
		nack.writeUInt16BE(packet.readUInt16BE(2), 12);
		const retransmission = nextPacket(consumer);

		transport.sendRtcp(nack);
		const rtx = await retransmission;

		expect(rtx.readUInt8(1) & 127).toBe(rtxPt);
		expect(rtx.readUInt32BE(8)).toBe(
			consumer.rtpParameters.encodings![0]!.rtx!.ssrc
		);
		const offset = checkMid(rtx, id, mid);

		expect(rtx.readUInt16BE(offset)).toBe(packet.readUInt16BE(2));
		expect(rtx.subarray(offset + 2)).toEqual(packet.subarray(payload));
	}
});
