import * as os from 'node:os';
import { pickPort } from 'pick-port';
import * as mediasoup from '../';
import { enhancedOnce } from '../enhancedEvents';
import { WorkerClosedError, NotFoundError } from '../errors';
import type { WorkerEvents, PlainTransportEvents } from '../types';
import * as utils from '../utils';

const IS_WINDOWS = os.platform() === 'win32';

type TestContext = {
	mediaCodecs: mediasoup.types.RouterRtpCodecCapability[];
	worker?: mediasoup.types.Worker;
	router?: mediasoup.types.Router;
};

const ctx: TestContext = {
	mediaCodecs: utils.deepFreeze<mediasoup.types.RouterRtpCodecCapability[]>([
		{
			kind: 'audio',
			mimeType: 'audio/opus',
			clockRate: 48000,
			channels: 2,
			parameters: {
				useinbandfec: 1,
				foo: 'bar',
			},
		},
		{
			kind: 'video',
			mimeType: 'video/VP8',
			clockRate: 90000,
		},
		{
			kind: 'video',
			mimeType: 'video/H264',
			clockRate: 90000,
			parameters: {
				'level-asymmetry-allowed': 1,
				'packetization-mode': 1,
				'profile-level-id': '4d0032',
				foo: 'bar',
			},
			rtcpFeedback: [], // Will be ignored.
		},
	]),
};

beforeEach(async () => {
	ctx.worker = await mediasoup.createWorker();
	ctx.router = await ctx.worker.createRouter({ mediaCodecs: ctx.mediaCodecs });
});

afterEach(async () => {
	ctx.worker?.close();

	if (ctx.worker?.subprocessClosed === false) {
		await enhancedOnce<WorkerEvents>(ctx.worker, 'subprocessclose');
	}
});

test('router.createPlainTransport() succeeds', async () => {
	const plainTransport = await ctx.router!.createPlainTransport({
		listenInfo: {
			protocol: 'udp',
			ip: '127.0.0.1',
			portRange: { min: 2000, max: 3000 },
		},
	});

	await expect(ctx.router!.dump()).resolves.toMatchObject({
		transportIds: [plainTransport.id],
	});

	const onObserverNewTransport = jest.fn();

	ctx.router!.observer.once('newtransport', onObserverNewTransport);

	// Create a separate transport here.
	const plainTransport2 = await ctx.router!.createPlainTransport({
		listenInfo: {
			protocol: 'udp',
			ip: '127.0.0.1',
			announcedAddress: '9.9.9.1',
			portRange: { min: 2000, max: 3000 },
		},
		enableSctp: true,
		appData: { foo: 'bar' },
	});

	expect(onObserverNewTransport).toHaveBeenCalledTimes(1);
	expect(onObserverNewTransport).toHaveBeenCalledWith(plainTransport2);
	expect(typeof plainTransport2.id).toBe('string');
	expect(plainTransport2.closed).toBe(false);
	expect(plainTransport2.type).toBe('plain');
	expect(plainTransport2.appData).toEqual({ foo: 'bar' });
	expect(typeof plainTransport2.tuple).toBe('object');
	// @deprecated Use tuple.localAddress instead.
	expect(plainTransport2.tuple.localIp).toBe('9.9.9.1');
	expect(plainTransport2.tuple.localAddress).toBe('9.9.9.1');
	expect(typeof plainTransport2.tuple.localPort).toBe('number');
	expect(plainTransport2.tuple.protocol).toBe('udp');
	expect(plainTransport2.rtcpTuple).toBeUndefined();
	expect(plainTransport2.sctpParameters).toMatchObject({
		port: 5000,
		maxSendMessageSize: 262144,
		maxReceiveMessageSize: 262144,
		sendBufferSize: 2000000,
		perStreamSendQueueLimit: 2000000,
		maxReceiverWindowBufferSize: 5242880,
		isDataChannel: false,
	});
	expect(plainTransport2.sctpState).toBe('new');
	expect(plainTransport2.sctpNegotiatedCapabilities).toBeUndefined();
	expect(plainTransport2.srtpParameters).toBeUndefined();

	const dump1 = await plainTransport2.dump();

	expect(dump1.id).toBe(plainTransport2.id);
	expect(dump1.producerIds).toEqual([]);
	expect(dump1.consumerIds).toEqual([]);
	expect(dump1.tuple).toEqual(plainTransport2.tuple);
	expect(dump1.rtcpTuple).toEqual(plainTransport2.rtcpTuple);
	expect(dump1.sctpParameters).toEqual(plainTransport2.sctpParameters);
	expect(dump1.sctpState).toBe('new');
	expect(dump1.recvRtpExtensionMapping).toBeDefined();
	expect(typeof dump1.rtpListener).toBe('object');

	plainTransport2.close();
	expect(plainTransport2.closed).toBe(true);

	const anotherTransport = await ctx.router!.createPlainTransport({
		listenInfo: { protocol: 'udp', ip: '127.0.0.1' },
	});

	expect(typeof anotherTransport).toBe('object');

	const rtpPort = await pickPort({
		type: 'udp',
		ip: '127.0.0.1',
		reserveTimeout: 0,
	});
	const rtcpPort = await pickPort({
		type: 'udp',
		ip: '127.0.0.1',
		reserveTimeout: 0,
	});
	const transport2 = await ctx.router!.createPlainTransport({
		listenInfo: { protocol: 'udp', ip: '127.0.0.1', port: rtpPort },
		rtcpListenInfo: { protocol: 'udp', ip: '127.0.0.1', port: rtcpPort },
	});

	expect(typeof transport2.id).toBe('string');
	expect(transport2.closed).toBe(false);
	expect(transport2.appData).toEqual({});
	expect(typeof transport2.tuple).toBe('object');
	// @deprecated Use tuple.localAddress instead.
	expect(transport2.tuple.localIp).toBe('127.0.0.1');
	expect(transport2.tuple.localAddress).toBe('127.0.0.1');
	expect(transport2.tuple.localPort).toBe(rtpPort);
	expect(transport2.tuple.protocol).toBe('udp');
	expect(typeof transport2.rtcpTuple).toBe('object');
	// @deprecated Use tuple.localAddress instead.
	expect(transport2.rtcpTuple?.localIp).toBe('127.0.0.1');
	expect(transport2.rtcpTuple?.localAddress).toBe('127.0.0.1');
	expect(transport2.rtcpTuple?.localPort).toBe(rtcpPort);
	expect(transport2.rtcpTuple?.protocol).toBe('udp');
	expect(transport2.sctpParameters).toBeUndefined();
	expect(transport2.sctpState).toBeUndefined();
	expect(transport2.sctpNegotiatedCapabilities).toBeUndefined();

	const dump2 = await transport2.dump();

	expect(dump2.id).toBe(transport2.id);
	expect(dump2.tuple).toEqual(transport2.tuple);
	expect(dump2.rtcpTuple).toEqual(transport2.rtcpTuple);
	expect(dump2.sctpState).toBeUndefined();
}, 2000);

test('router.createPlainTransport() with wrong arguments rejects with TypeError', async () => {
	// @ts-expect-error --- Testing purposes.
	await expect(ctx.router!.createPlainTransport({})).rejects.toThrow(TypeError);

	await expect(
		ctx.router!.createPlainTransport({
			listenInfo: {
				protocol: 'udp',
				ip: '127.0.0.1',
				portRange: { min: 4000, max: 3000 },
			},
		})
	).rejects.toThrow(TypeError);

	await expect(
		ctx.router!.createPlainTransport({
			listenInfo: { protocol: 'udp', ip: '123' },
		})
	).rejects.toThrow(TypeError);

	await expect(
		ctx.router!.createPlainTransport({
			listenInfo: { protocol: 'tcp', ip: '127.0.0.1' },
		})
	).rejects.toThrow(TypeError);

	await expect(
		ctx.router!.createPlainTransport({
			listenInfo: { protocol: 'udp', ip: '127.0.0.1' },
			// @ts-expect-error --- Testing purposes.
			appData: 'NOT-AN-OBJECT',
		})
	).rejects.toThrow(TypeError);

	// SCTP receiver window buffer size below the minimum (65536).
	await expect(
		ctx.router!.createPlainTransport({
			listenInfo: { protocol: 'udp', ip: '127.0.0.1' },
			enableSctp: true,
			sctpMaxReceiverWindowBufferSize: 65535,
		})
	).rejects.toThrow(TypeError);

	// SCTP send buffer size of zero.
	await expect(
		ctx.router!.createPlainTransport({
			listenInfo: { protocol: 'udp', ip: '127.0.0.1' },
			enableSctp: true,
			sctpSendBufferSize: 0,
		})
	).rejects.toThrow(TypeError);

	// SCTP per stream send queue limit of zero.
	await expect(
		ctx.router!.createPlainTransport({
			listenInfo: { protocol: 'udp', ip: '127.0.0.1' },
			enableSctp: true,
			sctpPerStreamSendQueueLimit: 0,
		})
	).rejects.toThrow(TypeError);

	// SCTP default stream buffered amount low threshold not lower than the SCTP
	// per stream send queue limit.
	await expect(
		ctx.router!.createPlainTransport({
			listenInfo: { protocol: 'udp', ip: '127.0.0.1' },
			enableSctp: true,
			sctpPerStreamSendQueueLimit: 100000,
			sctpDefaultStreamBufferedAmountLowThreshold: 100000,
		})
	).rejects.toThrow(TypeError);
}, 2000);

test('router.createPlainTransport() raises sctpMaxReceiverWindowBufferSize if too low', async () => {
	const maxReceiveMessageSize = 131072;

	// A message larger than the receiver window buffer could never be reassembled,
	// so the given sctpMaxReceiverWindowBufferSize must be raised.
	const plainTransport = await ctx.router!.createPlainTransport({
		listenInfo: { protocol: 'udp', ip: '127.0.0.1' },
		enableSctp: true,
		maxReceiveMessageSize,
		sctpMaxReceiverWindowBufferSize: 65536,
	});

	expect(plainTransport.sctpParameters?.maxReceiveMessageSize).toBe(
		maxReceiveMessageSize
	);
	// Raised above the largest message that can be received.
	// The exact value is asserted in the worker SCTP association tests.
	expect(
		plainTransport.sctpParameters?.maxReceiverWindowBufferSize
	).toBeGreaterThan(maxReceiveMessageSize);
	expect(
		plainTransport.sctpParameters?.maxReceiverWindowBufferSize
	).toBeLessThan(maxReceiveMessageSize * 1.5);
}, 2000);

test('router.createPlainTransport() with enableSrtp succeeds', async () => {
	// Use default cryptoSuite: 'AES_CM_128_HMAC_SHA1_80'.
	const plainTransport = await ctx.router!.createPlainTransport({
		listenInfo: { protocol: 'udp', ip: '127.0.0.1' },
		enableSrtp: true,
	});

	expect(typeof plainTransport.id).toBe('string');
	expect(typeof plainTransport.srtpParameters).toBe('object');
	expect(plainTransport.srtpParameters?.cryptoSuite).toBe(
		'AES_CM_128_HMAC_SHA1_80'
	);
	expect(plainTransport.srtpParameters?.keyBase64.length).toBe(40);

	// Missing srtpParameters.
	await expect(
		plainTransport.connect({
			ip: '127.0.0.2',
			port: 9999,
		})
	).rejects.toThrow(TypeError);

	// Invalid srtpParameters.
	await expect(
		plainTransport.connect({
			ip: '127.0.0.2',
			port: 9999,
			// @ts-expect-error --- Testing purposes.
			srtpParameters: 1,
		})
	).rejects.toThrow(TypeError);

	// Missing srtpParameters.cryptoSuite.
	await expect(
		plainTransport.connect({
			ip: '127.0.0.2',
			port: 9999,
			// @ts-expect-error --- Testing purposes.
			srtpParameters: {
				keyBase64: 'ZnQ3eWJraDg0d3ZoYzM5cXN1Y2pnaHU5NWxrZTVv',
			},
		})
	).rejects.toThrow(TypeError);

	// Missing srtpParameters.keyBase64.
	await expect(
		plainTransport.connect({
			ip: '127.0.0.2',
			port: 9999,
			// @ts-expect-error --- Testing purposes.
			srtpParameters: {
				cryptoSuite: 'AES_CM_128_HMAC_SHA1_80',
			},
		})
	).rejects.toThrow(TypeError);

	// Invalid srtpParameters.cryptoSuite.
	await expect(
		plainTransport.connect({
			ip: '127.0.0.2',
			port: 9999,
			srtpParameters: {
				// @ts-expect-error --- Testing purposes.
				cryptoSuite: 'FOO',
				keyBase64: 'ZnQ3eWJraDg0d3ZoYzM5cXN1Y2pnaHU5NWxrZTVv',
			},
		})
	).rejects.toThrow(TypeError);

	// Invalid srtpParameters.cryptoSuite.
	await expect(
		plainTransport.connect({
			ip: '127.0.0.2',
			port: 9999,
			srtpParameters: {
				// @ts-expect-error --- Testing purposes.
				cryptoSuite: 123,
				keyBase64: 'ZnQ3eWJraDg0d3ZoYzM5cXN1Y2pnaHU5NWxrZTVv',
			},
		})
	).rejects.toThrow(TypeError);

	// Invalid srtpParameters.keyBase64.
	await expect(
		plainTransport.connect({
			ip: '127.0.0.2',
			port: 9999,
			srtpParameters: {
				cryptoSuite: 'AES_CM_128_HMAC_SHA1_80',
				// @ts-expect-error --- Testing purposes.
				keyBase64: [],
			},
		})
	).rejects.toThrow(TypeError);

	// Valid srtpParameters. And let's update the crypto suite.
	await expect(
		plainTransport.connect({
			ip: '127.0.0.2',
			port: 9999,
			srtpParameters: {
				cryptoSuite: 'AEAD_AES_256_GCM',
				keyBase64:
					'YTdjcDBvY2JoMGY5YXNlNDc0eDJsdGgwaWRvNnJsamRrdG16aWVpZHphdHo=',
			},
		})
	).resolves.toBeUndefined();

	expect(plainTransport.srtpParameters?.cryptoSuite).toBe('AEAD_AES_256_GCM');
	expect(plainTransport.srtpParameters?.keyBase64.length).toBe(60);
}, 2000);

test('plainTransport.connect() with srtpParameters and comedia enabled succeeds', async () => {
	// In comedia mode the remote endpoint is not known until the first packet is
	// received, so the worker's connect response carries no tuple. `connect()`
	// (called with just `srtpParameters`, as documented for comedia + SRTP) must
	// still succeed.
	const plainTransport = await ctx.router!.createPlainTransport({
		listenInfo: { protocol: 'udp', ip: '127.0.0.1' },
		enableSrtp: true,
		comedia: true,
	});

	// Default cryptoSuite: 'AES_CM_128_HMAC_SHA1_80'.
	expect(plainTransport.srtpParameters?.cryptoSuite).toBe(
		'AES_CM_128_HMAC_SHA1_80'
	);
	expect(plainTransport.srtpParameters?.keyBase64.length).toBe(40);

	// The tuple only carries local information until comedia latches a remote.
	expect(plainTransport.tuple.localAddress).toBe('127.0.0.1');
	expect(plainTransport.tuple.protocol).toBe('udp');
	expect(plainTransport.tuple.remoteIp).toBeUndefined();

	// Valid srtpParameters. And no need for ip and port since comedia is enabled.
	await expect(
		plainTransport.connect({
			srtpParameters: {
				cryptoSuite: 'AEAD_AES_256_GCM',
				keyBase64:
					'YTdjcDBvY2JoMGY5YXNlNDc0eDJsdGgwaWRvNnJsamRrdG16aWVpZHphdHo=',
			},
		})
	).resolves.toBeUndefined();

	// The remote SRTP crypto suite has been applied.
	expect(plainTransport.srtpParameters?.cryptoSuite).toBe('AEAD_AES_256_GCM');
	expect(plainTransport.srtpParameters?.keyBase64.length).toBe(60);

	// The tuple is still local only. Comedia will latch the remote later.
	expect(plainTransport.tuple.remoteIp).toBeUndefined();
}, 2000);

test('router.createPlainTransport() with non bindable IP rejects with Error', async () => {
	await expect(
		ctx.router!.createPlainTransport({
			listenInfo: { protocol: 'udp', ip: '8.8.8.8' },
		})
	).rejects.toThrow(Error);
}, 2000);

if (!IS_WINDOWS) {
	test('two transports binding to the same IP:port with udpReusePort flag succeed', async () => {
		const multicastIp = '224.0.0.1';
		const port = await pickPort({
			type: 'udp',
			ip: multicastIp,
			reserveTimeout: 0,
		});

		await expect(
			ctx.router!.createPlainTransport({
				listenInfo: {
					protocol: 'udp',
					ip: multicastIp,
					port: port,
					// NOTE: ipv6Only flag will be ignored since ip is IPv4.
					flags: { udpReusePort: true, ipv6Only: true },
				},
			})
		).resolves.toBeDefined();

		await expect(
			ctx.router!.createPlainTransport({
				listenInfo: {
					protocol: 'udp',
					ip: multicastIp,
					port: port,
					flags: { udpReusePort: true },
				},
			})
		).resolves.toBeDefined();
	}, 2000);

	test('two transports binding to the same IP:port without udpReusePort flag fail', async () => {
		const multicastIp = '224.0.0.1';
		const port = await pickPort({
			type: 'udp',
			ip: multicastIp,
			reserveTimeout: 0,
		});

		await expect(
			ctx.router!.createPlainTransport({
				listenInfo: {
					protocol: 'udp',
					ip: multicastIp,
					port: port,
					flags: { udpReusePort: false },
				},
			})
		).resolves.toBeDefined();

		await expect(
			ctx.router!.createPlainTransport({
				listenInfo: {
					protocol: 'udp',
					ip: multicastIp,
					port: port,
					flags: { udpReusePort: false },
				},
			})
		).rejects.toThrow();
	}, 2000);
}

test('plainTransport.getStats() succeeds', async () => {
	const plainTransport = await ctx.router!.createPlainTransport({
		listenInfo: { protocol: 'udp', ip: '127.0.0.1' },
		rtcpListenInfo: { protocol: 'udp', ip: '127.0.0.1' },
	});

	await plainTransport.connect({ ip: '1.2.3.4', port: 1234, rtcpPort: 1235 });

	const stats = await plainTransport.getStats();

	expect(stats).toStrictEqual([
		{
			id: `transport-${plainTransport.id}`,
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
		{
			id: expect.stringMatching(/^tuple-rtp-/),
			type: 'tuple',
			timestamp: expect.any(Number),
			transportId: `transport-${plainTransport.id}`,
			localAddress: '127.0.0.1',
			localPort: plainTransport.tuple.localPort,
			remoteIp: '1.2.3.4',
			remotePort: 1234,
			protocol: 'udp',
			rtcp: false,
		},
		{
			id: expect.stringMatching(/^tuple-rtcp-/),
			type: 'tuple',
			timestamp: expect.any(Number),
			transportId: `transport-${plainTransport.id}`,
			localAddress: '127.0.0.1',
			localPort: plainTransport.rtcpTuple!.localPort,
			remoteIp: '1.2.3.4',
			remotePort: 1235,
			protocol: 'udp',
			rtcp: true,
		},
	]);
}, 2000);

test('plainTransport.connect() succeeds', async () => {
	const plainTransport = await ctx.router!.createPlainTransport({
		listenInfo: { protocol: 'udp', ip: '127.0.0.1' },
		rtcpListenInfo: { protocol: 'udp', ip: '127.0.0.1' },
	});

	await expect(
		plainTransport.connect({ ip: '1.2.3.4', port: 1234, rtcpPort: 1235 })
	).resolves.toBeUndefined();

	// Must fail if connected.
	await expect(
		plainTransport.connect({ ip: '1.2.3.4', port: 1234, rtcpPort: 1235 })
	).rejects.toThrow(Error);

	expect(plainTransport.tuple.remoteIp).toBe('1.2.3.4');
	expect(plainTransport.tuple.remotePort).toBe(1234);
	expect(plainTransport.tuple.protocol).toBe('udp');
	expect(plainTransport.rtcpTuple?.remoteIp).toBe('1.2.3.4');
	expect(plainTransport.rtcpTuple?.remotePort).toBe(1235);
	expect(plainTransport.rtcpTuple?.protocol).toBe('udp');
}, 2000);

test('plainTransport.connect() with wrong arguments rejects with TypeError', async () => {
	const plainTransport = await ctx.router!.createPlainTransport({
		listenInfo: { protocol: 'udp', ip: '127.0.0.1' },
		rtcpListenInfo: { protocol: 'udp', ip: '127.0.0.1' },
	});

	// No SRTP enabled so passing srtpParameters must fail.
	await expect(
		plainTransport.connect({
			ip: '127.0.0.2',
			port: 9998,
			rtcpPort: 9999,
			srtpParameters: {
				cryptoSuite: 'AES_CM_128_HMAC_SHA1_80',
				keyBase64: 'ZnQ3eWJraDg0d3ZoYzM5cXN1Y2pnaHU5NWxrZTVv',
			},
		})
	).rejects.toThrow(TypeError);

	await expect(plainTransport.connect({})).rejects.toThrow(TypeError);

	await expect(plainTransport.connect({ ip: '::::1234' })).rejects.toThrow(
		TypeError
	);

	// Must fail because transport has rtcpListenInfo so rtcpPort must be given
	// in connect().
	await expect(
		plainTransport.connect({
			ip: '127.0.0.1',
			port: 1234,
			// @ts-expect-error --- Testing purposes.
			__rtcpPort: 1235,
		})
	).rejects.toThrow(TypeError);

	await expect(
		plainTransport.connect({
			ip: '127.0.0.1',
			// @ts-expect-error --- Testing purposes.
			__port: 'chicken',
			rtcpPort: 1235,
		})
	).rejects.toThrow(TypeError);
}, 2000);

test('plainTransport with enableBwe false removes BWE stuff from RTP parameters', async () => {
	const router = await ctx.worker!.createRouter({
		mediaCodecs: [
			{
				kind: 'video',
				mimeType: 'video/VP8',
				clockRate: 90000,
			},
		],
	});

	const plainTransport = await router.createPlainTransport({
		listenInfo: { protocol: 'udp', ip: '127.0.0.1' },
		enableBwe: false,
	});

	const producer = await plainTransport.produce({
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

	// Consume with the full Router RTP capabilities, which do include the BWE
	// header extensions and RTCP feedback.
	const consumer = await plainTransport.consume({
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

test('PlainTransport methods reject if closed', async () => {
	const plainTransport = await ctx.router!.createPlainTransport({
		listenInfo: { protocol: 'udp', ip: '127.0.0.1' },
	});

	const onObserverClose = jest.fn();

	plainTransport.observer.once('close', onObserverClose);
	plainTransport.close();

	expect(onObserverClose).toHaveBeenCalledTimes(1);
	expect(plainTransport.closed).toBe(true);

	await expect(plainTransport.dump()).rejects.toThrow(NotFoundError);

	await expect(plainTransport.getStats()).rejects.toThrow(NotFoundError);

	await expect(plainTransport.connect({})).rejects.toThrow(NotFoundError);
}, 2000);

test('router.createPlainTransport() with fixed port succeeds', async () => {
	const port = await pickPort({
		type: 'udp',
		ip: '127.0.0.1',
		reserveTimeout: 0,
	});
	const plainTransport = await ctx.router!.createPlainTransport({
		listenInfo: { protocol: 'udp', ip: '127.0.0.1', port },
	});

	expect(plainTransport.tuple.localPort).toEqual(port);
}, 2000);

test('PlainTransport emits "routerclose" if Router is closed', async () => {
	const plainTransport = await ctx.router!.createPlainTransport({
		listenInfo: { protocol: 'udp', ip: '127.0.0.1' },
	});

	const onObserverClose = jest.fn();

	plainTransport.observer.once('close', onObserverClose);

	const promise = enhancedOnce<PlainTransportEvents>(
		plainTransport,
		'routerclose'
	);

	ctx.router!.close();
	await promise;

	expect(onObserverClose).toHaveBeenCalledTimes(1);
	expect(plainTransport.closed).toBe(true);

	await expect(plainTransport.dump()).rejects.toThrow(NotFoundError);
}, 2000);

test('PlainTransport emits "routerclose" if Worker is closed', async () => {
	const plainTransport = await ctx.router!.createPlainTransport({
		listenInfo: { protocol: 'udp', ip: '127.0.0.1' },
	});

	const onObserverClose = jest.fn();

	plainTransport.observer.once('close', onObserverClose);

	const promise = enhancedOnce<PlainTransportEvents>(
		plainTransport,
		'routerclose'
	);

	ctx.worker!.close();
	await promise;

	expect(onObserverClose).toHaveBeenCalledTimes(1);
	expect(plainTransport.closed).toBe(true);

	await expect(plainTransport.dump()).rejects.toThrow(WorkerClosedError);
}, 2000);
