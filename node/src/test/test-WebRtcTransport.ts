import * as net from 'node:net';
import { pickPort } from 'pick-port';
import * as flatbuffers from 'flatbuffers';
import * as mediasoup from '../';
import { enhancedOnce } from '../enhancedEvents';
import type { WorkerEvents, WebRtcTransportEvents } from '../types';
import type { WebRtcTransportImpl } from '../WebRtcTransport';
import type { TransportTuple } from '../TransportTypes';
import { transportProtocolToFbs } from '../fbsConversions';
import { WorkerClosedError, NotFoundError } from '../errors';
import * as utils from '../utils';
import { ChannelNotification as FbsChannelNotification } from '../fbs/channel/channel-notification';
import { ChannelNotificationBody as FbsChannelNotificationBody } from '../fbs/channel/channel-notification-body';
import { DtlsState as FbsDtlsState } from '../fbs/rtc/dtls/types/dtls-state';
import { IceState as FbsIceState } from '../fbs/rtc/ice/types/ice-state';
import { TransportTupleT as FbsTransportTupleT } from '../fbs/rtc/transport-tuple';
import { WebRtcTransportDtlsStateChangeNotificationT as FbsWebRtcTransportDtlsStateChangeNotificationT } from '../fbs/rtc/web-rtc-transport-dtls-state-change-notification';
import { WebRtcTransportIceSelectedTupleChangeNotificationT as FbsWebRtcTransportIceSelectedTupleChangeNotificationT } from '../fbs/rtc/web-rtc-transport-ice-selected-tuple-change-notification';
import { WebRtcTransportIceStateChangeNotificationT as FbsWebRtcTransportIceStateChangeNotificationT } from '../fbs/rtc/web-rtc-transport-ice-state-change-notification';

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

test('router.createWebRtcTransport() succeeds', async () => {
	const onObserverNewTransport = jest.fn();

	ctx.router!.observer.once('newtransport', onObserverNewTransport);

	const webRtcTransport = await ctx.router!.createWebRtcTransport({
		listenInfos: [
			{
				protocol: 'udp',
				ip: '127.0.0.1',
				announcedAddress: '9.9.9.1',
				// |exposeInternalIp| will generate an extra ICE candidate with |ip|
				// value.
				exposeInternalIp: true,
				portRange: { min: 2000, max: 3000 },
			},
			{
				protocol: 'tcp',
				ip: '127.0.0.1',
				announcedAddress: '9.9.9.1',
				portRange: { min: 2000, max: 3000 },
			},
			{
				protocol: 'udp',
				ip: '0.0.0.0',
				announcedAddress: 'foo1.bar.org',
				portRange: { min: 2000, max: 3000 },
			},
			{
				protocol: 'tcp',
				ip: '0.0.0.0',
				announcedAddress: 'foo2.bar.org',
				portRange: { min: 2000, max: 3000 },
			},
			{
				protocol: 'udp',
				ip: '127.0.0.1',
				announcedAddress: undefined,
				portRange: { min: 2000, max: 3000 },
			},
			{
				protocol: 'tcp',
				ip: '127.0.0.1',
				announcedAddress: undefined,
				portRange: { min: 2000, max: 3000 },
			},
		],
		enableTcp: true,
		preferUdp: true,
		enableSctp: true,
		maxSendMessageSize: 1000001,
		maxReceiveMessageSize: 1000002,
		sctpSendBufferSize: 2000001,
		sctpPerStreamSendQueueLimit: 2000002,
		sctpMaxReceiverWindowBufferSize: 2000003,
		appData: { foo: 'bar' },
	});

	await expect(ctx.router!.dump()).resolves.toMatchObject({
		transportIds: [webRtcTransport.id],
	});

	expect(onObserverNewTransport).toHaveBeenCalledTimes(1);
	expect(onObserverNewTransport).toHaveBeenCalledWith(webRtcTransport);
	expect(typeof webRtcTransport.id).toBe('string');
	expect(webRtcTransport.closed).toBe(false);
	expect(webRtcTransport.type).toBe('webrtc');
	expect(webRtcTransport.appData).toEqual({ foo: 'bar' });
	expect(webRtcTransport.iceRole).toBe('controlled');
	expect(typeof webRtcTransport.iceParameters).toBe('object');
	expect(webRtcTransport.iceParameters.iceLite).toBe(true);
	expect(typeof webRtcTransport.iceParameters.usernameFragment).toBe('string');
	expect(typeof webRtcTransport.iceParameters.password).toBe('string');
	expect(webRtcTransport.sctpParameters).toMatchObject({
		port: 5000,
		maxSendMessageSize: 1000001,
		maxReceiveMessageSize: 1000002,
		sendBufferSize: 2000001,
		perStreamSendQueueLimit: 2000002,
		maxReceiverWindowBufferSize: 2000003,
		isDataChannel: true,
	});
	expect(Array.isArray(webRtcTransport.iceCandidates)).toBe(true);
	expect(webRtcTransport.iceCandidates.length).toBe(7);

	const iceCandidates = webRtcTransport.iceCandidates;

	expect(iceCandidates[0]!.address).toBe('9.9.9.1');
	expect(iceCandidates[0]!.protocol).toBe('udp');
	expect(iceCandidates[0]!.type).toBe('host');
	expect(iceCandidates[0]!.tcpType).toBeUndefined();
	expect(iceCandidates[1]!.address).toBe('127.0.0.1');
	expect(iceCandidates[1]!.protocol).toBe('udp');
	expect(iceCandidates[1]!.type).toBe('host');
	expect(iceCandidates[1]!.tcpType).toBeUndefined();
	expect(iceCandidates[2]!.address).toBe('9.9.9.1');
	expect(iceCandidates[2]!.protocol).toBe('tcp');
	expect(iceCandidates[2]!.type).toBe('host');
	expect(iceCandidates[2]!.tcpType).toBe('passive');
	expect(iceCandidates[3]!.address).toBe('foo1.bar.org');
	expect(iceCandidates[3]!.protocol).toBe('udp');
	expect(iceCandidates[3]!.type).toBe('host');
	expect(iceCandidates[3]!.tcpType).toBeUndefined();
	expect(iceCandidates[4]!.address).toBe('foo2.bar.org');
	expect(iceCandidates[4]!.protocol).toBe('tcp');
	expect(iceCandidates[4]!.type).toBe('host');
	expect(iceCandidates[4]!.tcpType).toBe('passive');
	expect(iceCandidates[5]!.address).toBe('127.0.0.1');
	expect(iceCandidates[5]!.protocol).toBe('udp');
	expect(iceCandidates[5]!.type).toBe('host');
	expect(iceCandidates[5]!.tcpType).toBeUndefined();
	expect(iceCandidates[6]!.address).toBe('127.0.0.1');
	expect(iceCandidates[6]!.protocol).toBe('tcp');
	expect(iceCandidates[6]!.type).toBe('host');
	expect(iceCandidates[6]!.tcpType).toBe('passive');

	expect(iceCandidates[0]!.priority).toBeGreaterThan(
		iceCandidates[1]!.priority
	);
	expect(iceCandidates[1]!.priority).toBeGreaterThan(
		iceCandidates[2]!.priority
	);
	expect(iceCandidates[2]!.priority).toBeGreaterThan(
		iceCandidates[3]!.priority
	);
	expect(iceCandidates[3]!.priority).toBeGreaterThan(
		iceCandidates[4]!.priority
	);
	expect(iceCandidates[4]!.priority).toBeGreaterThan(
		iceCandidates[5]!.priority
	);
	expect(iceCandidates[5]!.priority).toBeGreaterThan(
		iceCandidates[6]!.priority
	);

	expect(webRtcTransport.iceState).toBe('new');
	expect(webRtcTransport.iceSelectedTuple).toBeUndefined();
	expect(typeof webRtcTransport.dtlsParameters).toBe('object');
	expect(Array.isArray(webRtcTransport.dtlsParameters.fingerprints)).toBe(true);
	expect(webRtcTransport.dtlsParameters.role).toBe('auto');
	expect(webRtcTransport.dtlsState).toBe('new');
	expect(webRtcTransport.dtlsRemoteCert).toBeUndefined();
	expect(webRtcTransport.sctpState).toBe('new');
	expect(webRtcTransport.sctpNegotiatedCapabilities).toBeUndefined();

	const dump = await webRtcTransport.dump();

	expect(dump.id).toBe(webRtcTransport.id);
	expect(dump.producerIds).toEqual([]);
	expect(dump.consumerIds).toEqual([]);
	expect(dump.iceRole).toBe(webRtcTransport.iceRole);
	expect(dump.iceParameters).toEqual(webRtcTransport.iceParameters);
	expect(dump.iceCandidates).toEqual(webRtcTransport.iceCandidates);
	expect(dump.iceState).toBe(webRtcTransport.iceState);
	expect(dump.iceSelectedTuple).toEqual(webRtcTransport.iceSelectedTuple);
	expect(dump.dtlsParameters).toEqual(webRtcTransport.dtlsParameters);
	expect(dump.dtlsState).toBe(webRtcTransport.dtlsState);
	expect(dump.sctpParameters).toEqual(webRtcTransport.sctpParameters);
	expect(dump.sctpState).toBe(webRtcTransport.sctpState);
	expect(dump.sctpNegotiatedCapabilities).toEqual({
		negotiatedMaxOutboundStreams: 0,
		negotiatedMaxInboundStreams: 0,
	});
	expect(dump.recvRtpExtensionMapping).toBeDefined();
	expect(typeof dump.rtpListener).toBe('object');

	webRtcTransport.close();

	expect(webRtcTransport.closed).toBe(true);
}, 2000);

test('router.createWebRtcTransport() with deprecated listenIps succeeds', async () => {
	const webRtcTransport = await ctx.router!.createWebRtcTransport({
		listenIps: [{ ip: '127.0.0.1', announcedIp: undefined }],
		enableUdp: true,
		enableTcp: true,
		preferUdp: false,
		initialAvailableOutgoingBitrate: 1000000,
	});

	expect(Array.isArray(webRtcTransport.iceCandidates)).toBe(true);
	expect(webRtcTransport.iceCandidates.length).toBe(2);

	const iceCandidates = webRtcTransport.iceCandidates;

	expect(iceCandidates[0]!.address).toBe('127.0.0.1');
	expect(iceCandidates[0]!.protocol).toBe('udp');
	expect(iceCandidates[0]!.type).toBe('host');
	expect(iceCandidates[0]!.tcpType).toBeUndefined();
	expect(iceCandidates[1]!.address).toBe('127.0.0.1');
	expect(iceCandidates[1]!.protocol).toBe('tcp');
	expect(iceCandidates[1]!.type).toBe('host');
	expect(iceCandidates[1]!.tcpType).toBe('passive');
	expect(iceCandidates[0]!.priority).toBeGreaterThan(
		iceCandidates[1]!.priority
	);
}, 2000);

test('router.createWebRtcTransport() with fixed port succeeds', async () => {
	const port = await pickPort({
		type: 'tcp',
		ip: '127.0.0.1',
		reserveTimeout: 0,
	});
	const webRtcTransport = await ctx.router!.createWebRtcTransport({
		listenInfos: [
			// NOTE: udpReusePort flag will be ignored since protocol is TCP.
			{ protocol: 'tcp', ip: '127.0.0.1', port, flags: { udpReusePort: true } },
		],
	});

	expect(webRtcTransport.iceCandidates[0]!.port).toEqual(port);
}, 2000);

test('router.createWebRtcTransport() with portRange succeeds', async () => {
	// NOTE: Out of the default RTC port range of the other Workers and of the
	// range in which pickPort() looks for ports, since tests run in parallel and
	// any of them could take a port of this range otherwise.
	const portRange = { min: 8888, max: 8889 };

	const webRtcTransport1 = await ctx.router!.createWebRtcTransport({
		listenInfos: [{ protocol: 'udp', ip: '127.0.0.1', portRange }],
	});

	const iceCandidate1 = webRtcTransport1.iceCandidates[0]!;

	expect(iceCandidate1.address).toBe('127.0.0.1');
	expect(
		iceCandidate1.port >= portRange.min && iceCandidate1.port <= portRange.max
	).toBe(true);
	expect(iceCandidate1.protocol).toBe('udp');

	const webRtcTransport2 = await ctx.router!.createWebRtcTransport({
		listenInfos: [{ protocol: 'udp', ip: '127.0.0.1', portRange }],
	});

	const iceCandidate2 = webRtcTransport2.iceCandidates[0]!;

	expect(iceCandidate2.address).toBe('127.0.0.1');
	expect(
		iceCandidate1.port >= portRange.min && iceCandidate1.port <= portRange.max
	).toBe(true);
	expect(iceCandidate2.protocol).toBe('udp');

	// No more available ports so it must fail.
	await expect(
		ctx.router!.createWebRtcTransport({
			listenInfos: [{ protocol: 'udp', ip: '127.0.0.1', portRange }],
		})
	).rejects.toThrow(Error);
}, 2000);

test('router.createWebRtcTransport() with wrong arguments rejects with TypeError', async () => {
	// @ts-expect-error --- Testing purposes.
	await expect(ctx.router!.createWebRtcTransport({})).rejects.toThrow(
		TypeError
	);

	await expect(
		ctx.router!.createWebRtcTransport({
			listenInfos: [
				{
					protocol: 'udp',
					ip: '127.0.0.1',
					portRange: { min: 4000, max: 3000 },
				},
			],
		})
	).rejects.toThrow(TypeError);

	await expect(
		// @ts-expect-error --- Testing purposes.
		ctx.router!.createWebRtcTransport({ listenIps: [123] })
	).rejects.toThrow(TypeError);

	await expect(
		// @ts-expect-error --- Testing purposes.
		ctx.router!.createWebRtcTransport({ listenInfos: '127.0.0.1' })
	).rejects.toThrow(TypeError);

	await expect(
		// @ts-expect-error --- Testing purposes.
		ctx.router!.createWebRtcTransport({ listenIps: '127.0.0.1' })
	).rejects.toThrow(TypeError);

	await expect(
		ctx.router!.createWebRtcTransport({
			listenIps: ['127.0.0.1'],
			// @ts-expect-error --- Testing purposes.
			appData: 'NOT-AN-OBJECT',
		})
	).rejects.toThrow(TypeError);

	await expect(
		ctx.router!.createWebRtcTransport({
			listenInfos: [{ protocol: 'udp', ip: '127.0.0.1' }],
			initialAvailableOutgoingBitrate: -1,
		})
	).rejects.toThrow(TypeError);

	await expect(
		ctx.router!.createWebRtcTransport({
			listenInfos: [{ protocol: 'udp', ip: '127.0.0.1' }],
			initialAvailableOutgoingBitrate: 1000000.5,
		})
	).rejects.toThrow(TypeError);

	await expect(
		ctx.router!.createWebRtcTransport({
			listenInfos: [{ protocol: 'udp', ip: '127.0.0.1' }],
			// @ts-expect-error --- Testing purposes.
			initialAvailableOutgoingBitrate: '1000000',
		})
	).rejects.toThrow(TypeError);

	await expect(
		ctx.router!.createWebRtcTransport({
			listenInfos: [{ protocol: 'udp', ip: '127.0.0.1' }],
			// @ts-expect-error --- Testing purposes.
			initialAvailableOutgoingBitrate: 1000000n,
		})
	).rejects.toThrow(TypeError);
}, 2000);

test('router.createWebRtcTransport() with non bindable IP rejects with Error', async () => {
	await expect(
		ctx.router!.createWebRtcTransport({
			listenInfos: [
				{ protocol: 'udp', ip: '8.8.8.8', portRange: { min: 2000, max: 3000 } },
			],
		})
	).rejects.toThrow(Error);
}, 2000);

test('webRtcTransport.getStats() succeeds', async () => {
	const webRtcTransport = await ctx.router!.createWebRtcTransport({
		listenInfos: [
			{
				protocol: 'udp',
				ip: '127.0.0.1',
				announcedAddress: '9.9.9.1',
				portRange: { min: 2000, max: 3000 },
			},
		],
	});

	const stats = await webRtcTransport.getStats();
	const certificateStats = stats.find(
		(stat): stat is mediasoup.types.CertificateStats =>
			stat.type === 'certificate'
	);

	expect(certificateStats).toBeDefined();

	const fingerprintAlgorithm = certificateStats!.fingerprintAlgorithm;
	const fingerprint = webRtcTransport.dtlsParameters.fingerprints.find(
		dtlsFingerprint => dtlsFingerprint.algorithm === fingerprintAlgorithm
	)!.value;

	expect(stats).toStrictEqual([
		{
			id: `transport-${webRtcTransport.id}`,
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
			iceRole: 'controlled',
			iceLocalUsernameFragment: webRtcTransport.iceParameters.usernameFragment,
			iceState: 'new',
			selectedTupleChanges: 0,
			dtlsState: 'new',
			dtlsRole: 'unknown',
			localCertificateId: `certificate-${fingerprint}`,
		},
		{
			id: `certificate-${fingerprint}`,
			type: 'certificate',
			timestamp: expect.any(Number),
			fingerprint,
			fingerprintAlgorithm,
			base64Certificate: expect.any(String),
		},
	]);
}, 2000);

test('webRtcTransport.connect() succeeds', async () => {
	const webRtcTransport = await ctx.router!.createWebRtcTransport({
		listenInfos: [
			{
				protocol: 'udp',
				ip: '127.0.0.1',
				announcedAddress: '9.9.9.1',
				portRange: { min: 2000, max: 3000 },
			},
		],
	});

	const dtlsRemoteParameters: mediasoup.types.DtlsParameters = {
		fingerprints: [
			{
				algorithm: 'sha-256',
				value:
					'82:5A:68:3D:36:C3:0A:DE:AF:E7:32:43:D2:88:83:57:AC:2D:65:E5:80:C4:B6:FB:AF:1A:A0:21:9F:6D:0C:AD',
			},
		],
		role: 'client',
	};

	await expect(
		webRtcTransport.connect({
			dtlsParameters: dtlsRemoteParameters,
		})
	).resolves.toBeUndefined();

	// Must fail if connected.
	await expect(
		webRtcTransport.connect({
			dtlsParameters: dtlsRemoteParameters,
		})
	).rejects.toThrow(Error);

	expect(webRtcTransport.dtlsParameters.role).toBe('server');
}, 2000);

test('webRtcTransport.connect() with wrong arguments rejects with TypeError', async () => {
	const webRtcTransport = await ctx.router!.createWebRtcTransport({
		listenInfos: [
			{
				protocol: 'udp',
				ip: '127.0.0.1',
				announcedAddress: '9.9.9.1',
				portRange: { min: 2000, max: 3000 },
			},
		],
	});

	let dtlsRemoteParameters: mediasoup.types.DtlsParameters;

	// @ts-expect-error --- Testing purposes.
	await expect(webRtcTransport.connect({})).rejects.toThrow(TypeError);

	dtlsRemoteParameters = {
		fingerprints: [
			{
				// @ts-expect-error --- Testing purposes..
				algorithm: 'sha-256000',
				value:
					'82:5A:68:3D:36:C3:0A:DE:AF:E7:32:43:D2:88:83:57:AC:2D:65:E5:80:C4:B6:FB:AF:1A:A0:21:9F:6D:0C:AD',
			},
		],
		role: 'client',
	};

	await expect(
		webRtcTransport.connect({ dtlsParameters: dtlsRemoteParameters })
	).rejects.toThrow(TypeError);

	dtlsRemoteParameters = {
		fingerprints: [
			{
				algorithm: 'sha-256',
				value:
					'82:5A:68:3D:36:C3:0A:DE:AF:E7:32:43:D2:88:83:57:AC:2D:65:E5:80:C4:B6:FB:AF:1A:A0:21:9F:6D:0C:AD',
			},
		],
		// @ts-expect-error --- Testing purposes.
		role: 'chicken',
	};

	await expect(
		webRtcTransport.connect({ dtlsParameters: dtlsRemoteParameters })
	).rejects.toThrow(TypeError);

	dtlsRemoteParameters = {
		fingerprints: [],
		role: 'client',
	};

	await expect(
		webRtcTransport.connect({ dtlsParameters: dtlsRemoteParameters })
	).rejects.toThrow(TypeError);

	await expect(
		webRtcTransport.connect({ dtlsParameters: dtlsRemoteParameters })
	).rejects.toThrow(TypeError);

	expect(webRtcTransport.dtlsParameters.role).toBe('auto');
}, 2000);

test('webRtcTransport.setMaxIncomingBitrate() succeeds', async () => {
	const webRtcTransport = await ctx.router!.createWebRtcTransport({
		listenInfos: [
			{
				protocol: 'udp',
				ip: '127.0.0.1',
				announcedAddress: '9.9.9.1',
				portRange: { min: 2000, max: 3000 },
			},
		],
	});

	await expect(
		webRtcTransport.setMaxIncomingBitrate(1000000)
	).resolves.toBeUndefined();

	// Remove limit.
	await expect(
		webRtcTransport.setMaxIncomingBitrate(0)
	).resolves.toBeUndefined();
}, 2000);

test('webRtcTransport.setMaxOutgoingBitrate() succeeds', async () => {
	const webRtcTransport = await ctx.router!.createWebRtcTransport({
		listenInfos: [
			{ protocol: 'udp', ip: '127.0.0.1', portRange: { min: 2000, max: 3000 } },
		],
	});

	await expect(
		webRtcTransport.setMaxOutgoingBitrate(2000000)
	).resolves.toBeUndefined();

	// Remove limit.
	await expect(
		webRtcTransport.setMaxOutgoingBitrate(0)
	).resolves.toBeUndefined();
}, 2000);

test('webRtcTransport.setMinOutgoingBitrate() succeeds', async () => {
	const webRtcTransport = await ctx.router!.createWebRtcTransport({
		listenInfos: [
			{ protocol: 'udp', ip: '127.0.0.1', portRange: { min: 2000, max: 3000 } },
		],
	});

	await expect(
		webRtcTransport.setMinOutgoingBitrate(100000)
	).resolves.toBeUndefined();

	// Remove limit.
	await expect(
		webRtcTransport.setMinOutgoingBitrate(0)
	).resolves.toBeUndefined();
}, 2000);

test('webRtcTransport.setMaxIncomingBitrate(), setMaxOutgoingBitrate() and setMinOutgoingBitrate() with wrong arguments reject with TypeError', async () => {
	const webRtcTransport = await ctx.router!.createWebRtcTransport({
		listenInfos: [
			{ protocol: 'udp', ip: '127.0.0.1', portRange: { min: 2000, max: 3000 } },
		],
	});

	await expect(webRtcTransport.setMaxIncomingBitrate(-1)).rejects.toThrow(
		TypeError
	);

	await expect(
		webRtcTransport.setMaxIncomingBitrate(1000000.5)
	).rejects.toThrow(TypeError);

	await expect(
		// @ts-expect-error --- Testing purposes.
		webRtcTransport.setMaxIncomingBitrate('1000000')
	).rejects.toThrow(TypeError);

	await expect(
		// @ts-expect-error --- Testing purposes.
		webRtcTransport.setMaxIncomingBitrate(1000000n)
	).rejects.toThrow(TypeError);

	await expect(webRtcTransport.setMaxOutgoingBitrate(-1)).rejects.toThrow(
		TypeError
	);

	await expect(
		webRtcTransport.setMaxOutgoingBitrate(1000000.5)
	).rejects.toThrow(TypeError);

	await expect(
		// @ts-expect-error --- Testing purposes.
		webRtcTransport.setMaxOutgoingBitrate('1000000')
	).rejects.toThrow(TypeError);

	await expect(
		// @ts-expect-error --- Testing purposes.
		webRtcTransport.setMaxOutgoingBitrate(1000000n)
	).rejects.toThrow(TypeError);

	await expect(webRtcTransport.setMinOutgoingBitrate(-1)).rejects.toThrow(
		TypeError
	);

	await expect(
		webRtcTransport.setMinOutgoingBitrate(1000000.5)
	).rejects.toThrow(TypeError);

	await expect(
		// @ts-expect-error --- Testing purposes.
		webRtcTransport.setMinOutgoingBitrate('1000000')
	).rejects.toThrow(TypeError);

	await expect(
		// @ts-expect-error --- Testing purposes.
		webRtcTransport.setMinOutgoingBitrate(1000000n)
	).rejects.toThrow(TypeError);
}, 2000);

test('webRtcTransport with enableBwe false removes BWE stuff from RTP parameters', async () => {
	const router = await ctx.worker!.createRouter({
		mediaCodecs: [
			{
				kind: 'video',
				mimeType: 'video/VP8',
				clockRate: 90000,
			},
		],
	});

	const webRtcTransport = await router.createWebRtcTransport({
		listenInfos: [
			{ protocol: 'udp', ip: '127.0.0.1', portRange: { min: 2000, max: 3000 } },
		],
		enableBwe: false,
	});

	const producer = await webRtcTransport.produce({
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
	const consumer = await webRtcTransport.consume({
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

test('webRtcTransport.restartIce() succeeds', async () => {
	const webRtcTransport = await ctx.router!.createWebRtcTransport({
		listenInfos: [
			{ protocol: 'udp', ip: '127.0.0.1', portRange: { min: 2000, max: 3000 } },
		],
	});

	const previousIceUsernameFragment =
		webRtcTransport.iceParameters.usernameFragment;
	const previousIcePassword = webRtcTransport.iceParameters.password;

	await expect(webRtcTransport.restartIce()).resolves.toMatchObject({
		usernameFragment: expect.any(String),
		password: expect.any(String),
		iceLite: true,
	});

	expect(typeof webRtcTransport.iceParameters.usernameFragment).toBe('string');
	expect(typeof webRtcTransport.iceParameters.password).toBe('string');
	expect(webRtcTransport.iceParameters.usernameFragment).not.toBe(
		previousIceUsernameFragment
	);
	expect(webRtcTransport.iceParameters.password).not.toBe(previousIcePassword);
}, 2000);

test('transport.enableTraceEvent() succeed', async () => {
	const webRtcTransport = await ctx.router!.createWebRtcTransport({
		listenInfos: [
			{ protocol: 'udp', ip: '127.0.0.1', portRange: { min: 2000, max: 3000 } },
		],
	});

	// @ts-expect-error --- Testing purposes.
	await webRtcTransport.enableTraceEvent(['foo', 'probation']);
	await expect(webRtcTransport.dump()).resolves.toMatchObject({
		traceEventTypes: ['probation'],
	});

	await webRtcTransport.enableTraceEvent();
	await expect(webRtcTransport.dump()).resolves.toMatchObject({
		traceEventTypes: [],
	});

	// @ts-expect-error --- Testing purposes.
	await webRtcTransport.enableTraceEvent(['probation', 'FOO', 'bwe', 'BAR']);
	await expect(webRtcTransport.dump()).resolves.toMatchObject({
		traceEventTypes: ['probation', 'bwe'],
	});

	await webRtcTransport.enableTraceEvent();
	await expect(webRtcTransport.dump()).resolves.toMatchObject({
		traceEventTypes: [],
	});
}, 2000);

test('transport.enableTraceEvent() with wrong arguments rejects with TypeError', async () => {
	const webRtcTransport = await ctx.router!.createWebRtcTransport({
		listenInfos: [
			{ protocol: 'udp', ip: '127.0.0.1', portRange: { min: 2000, max: 3000 } },
		],
	});

	// @ts-expect-error --- Testing purposes.
	await expect(webRtcTransport.enableTraceEvent(123)).rejects.toThrow(
		TypeError
	);

	// @ts-expect-error --- Testing purposes.
	await expect(webRtcTransport.enableTraceEvent('probation')).rejects.toThrow(
		TypeError
	);

	await expect(
		// @ts-expect-error --- Testing purposes.
		webRtcTransport.enableTraceEvent(['probation', 123.123])
	).rejects.toThrow(TypeError);
}, 2000);

// Regression test. A message body serialization that threw in the middle used
// to leave the Channel buffer builder in a nested state, making every
// subsequent request and notification in the Worker fail forever.
test('Channel recovers if a message serialization fails in the middle', async () => {
	const webRtcTransport = await ctx.router!.createWebRtcTransport({
		listenInfos: [
			{ protocol: 'udp', ip: '127.0.0.1', portRange: { min: 2000, max: 3000 } },
		],
	});

	// API not exposed in the interface.
	const channel = (webRtcTransport as WebRtcTransportImpl).channelForTesting;

	// Simulate a message body serialization that throws in the middle by starting
	// an object and never ending it.
	channel.bufferBuilder.startObject(1);

	// A request without body must still succeed.
	await expect(webRtcTransport.dump()).resolves.toBeDefined();

	channel.bufferBuilder.startObject(1);

	// A request with body must still succeed.
	await expect(
		webRtcTransport.setMaxIncomingBitrate(100000)
	).resolves.toBeUndefined();

	webRtcTransport.close();
}, 2000);

test('WebRtcTransport events succeed', async () => {
	const webRtcTransport = await ctx.router!.createWebRtcTransport({
		listenInfos: [
			{ protocol: 'udp', ip: '127.0.0.1', portRange: { min: 2000, max: 3000 } },
		],
	});

	// API not exposed in the interface.
	const channel = (webRtcTransport as WebRtcTransportImpl).channelForTesting;
	const onIceStateChange = jest.fn();

	webRtcTransport.on('icestatechange', onIceStateChange);

	// Simulate a 'iceselectedtuplechange' notification coming through the
	// channel.
	const builder = new flatbuffers.Builder();
	const iceStateChangeNotification =
		new FbsWebRtcTransportIceStateChangeNotificationT(FbsIceState.COMPLETED);

	let notificationOffset = FbsChannelNotification.createChannelNotification(
		builder,
		builder.createString(webRtcTransport.id),
		FbsChannelNotificationBody.WebRtcTransportIceStateChange,
		iceStateChangeNotification.pack(builder)
	);

	builder.finish(notificationOffset);

	let notification = FbsChannelNotification.getRootAsChannelNotification(
		new flatbuffers.ByteBuffer(builder.asUint8Array())
	);

	channel.emit(
		webRtcTransport.id,
		FbsChannelNotificationBody.WebRtcTransportIceStateChange,
		notification
	);

	expect(onIceStateChange).toHaveBeenCalledTimes(1);
	expect(onIceStateChange).toHaveBeenCalledWith('completed');
	expect(webRtcTransport.iceState).toBe('completed');

	builder.clear();

	const onIceSelectedTuple = jest.fn();
	const iceSelectedTuple: TransportTuple = {
		// @deprecated Use localAddress.
		localIp: '1.1.1.1',
		localAddress: '1.1.1.1',
		localPort: 1111,
		remoteIp: '2.2.2.2',
		remotePort: 2222,
		protocol: 'udp',
	};

	webRtcTransport.on('iceselectedtuplechange', onIceSelectedTuple);

	// Simulate a 'icestatechange' notification coming through the channel.
	const iceSelectedTupleChangeNotification =
		new FbsWebRtcTransportIceSelectedTupleChangeNotificationT(
			new FbsTransportTupleT(
				iceSelectedTuple.localAddress,
				iceSelectedTuple.localPort,
				iceSelectedTuple.remoteIp,
				iceSelectedTuple.remotePort,
				transportProtocolToFbs(iceSelectedTuple.protocol)
			)
		);

	notificationOffset = FbsChannelNotification.createChannelNotification(
		builder,
		builder.createString(webRtcTransport.id),
		FbsChannelNotificationBody.WebRtcTransportIceSelectedTupleChange,
		iceSelectedTupleChangeNotification.pack(builder)
	);

	builder.finish(notificationOffset);

	notification = FbsChannelNotification.getRootAsChannelNotification(
		new flatbuffers.ByteBuffer(builder.asUint8Array())
	);

	channel.emit(
		webRtcTransport.id,
		FbsChannelNotificationBody.WebRtcTransportIceSelectedTupleChange,
		notification
	);

	expect(onIceSelectedTuple).toHaveBeenCalledTimes(1);
	expect(onIceSelectedTuple).toHaveBeenCalledWith(iceSelectedTuple);
	expect(webRtcTransport.iceSelectedTuple).toEqual(iceSelectedTuple);

	builder.clear();

	const onDtlsStateChange = jest.fn();

	webRtcTransport.on('dtlsstatechange', onDtlsStateChange);

	// Simulate a 'dtlsstatechange' notification coming through the channel.
	const dtlsStateChangeNotification =
		new FbsWebRtcTransportDtlsStateChangeNotificationT(FbsDtlsState.CONNECTING);

	notificationOffset = FbsChannelNotification.createChannelNotification(
		builder,
		builder.createString(webRtcTransport.id),
		FbsChannelNotificationBody.WebRtcTransportDtlsStateChange,
		dtlsStateChangeNotification.pack(builder)
	);

	builder.finish(notificationOffset);

	notification = FbsChannelNotification.getRootAsChannelNotification(
		new flatbuffers.ByteBuffer(builder.asUint8Array())
	);

	channel.emit(
		webRtcTransport.id,
		FbsChannelNotificationBody.WebRtcTransportDtlsStateChange,
		notification
	);

	expect(onDtlsStateChange).toHaveBeenCalledTimes(1);
	expect(onDtlsStateChange).toHaveBeenCalledWith('connecting');
	expect(webRtcTransport.dtlsState).toBe('connecting');
}, 2000);

test('WebRtcTransport methods reject if closed', async () => {
	const webRtcTransport = await ctx.router!.createWebRtcTransport({
		listenInfos: [
			{ protocol: 'udp', ip: '127.0.0.1', portRange: { min: 2000, max: 3000 } },
		],
	});

	const onObserverClose = jest.fn();

	webRtcTransport.observer.once('close', onObserverClose);
	webRtcTransport.close();

	expect(onObserverClose).toHaveBeenCalledTimes(1);
	expect(webRtcTransport.closed).toBe(true);
	expect(webRtcTransport.iceState).toBe('closed');
	expect(webRtcTransport.iceSelectedTuple).toBeUndefined();
	expect(webRtcTransport.dtlsState).toBe('closed');
	expect(webRtcTransport.sctpState).toBeUndefined();

	await expect(webRtcTransport.dump()).rejects.toThrow(NotFoundError);

	await expect(webRtcTransport.getStats()).rejects.toThrow(NotFoundError);

	// @ts-expect-error --- Testing purposes.
	await expect(webRtcTransport.connect({})).rejects.toThrow(TypeError);

	await expect(webRtcTransport.setMaxIncomingBitrate(200000)).rejects.toThrow(
		NotFoundError
	);

	await expect(webRtcTransport.setMaxOutgoingBitrate(200000)).rejects.toThrow(
		NotFoundError
	);

	await expect(webRtcTransport.setMinOutgoingBitrate(100000)).rejects.toThrow(
		NotFoundError
	);

	await expect(webRtcTransport.restartIce()).rejects.toThrow(NotFoundError);
}, 2000);

test('WebRtcTransport emits "routerclose" if Router is closed', async () => {
	const webRtcTransport = await ctx.router!.createWebRtcTransport({
		listenIps: ['127.0.0.1'],
		enableSctp: true,
	});

	const onObserverClose = jest.fn();

	webRtcTransport.observer.once('close', onObserverClose);

	const promise = enhancedOnce<WebRtcTransportEvents>(
		webRtcTransport,
		'routerclose'
	);

	ctx.router!.close();
	await promise;

	expect(onObserverClose).toHaveBeenCalledTimes(1);
	expect(webRtcTransport.closed).toBe(true);
	expect(webRtcTransport.iceState).toBe('closed');
	expect(webRtcTransport.iceSelectedTuple).toBeUndefined();
	expect(webRtcTransport.dtlsState).toBe('closed');
	expect(webRtcTransport.sctpState).toBe('closed');

	await expect(webRtcTransport.dump()).rejects.toThrow(NotFoundError);
}, 2000);

test('WebRtcTransport emits "routerclose" if Worker is closed', async () => {
	const webRtcTransport = await ctx.router!.createWebRtcTransport({
		listenInfos: [
			{ protocol: 'udp', ip: '127.0.0.1', portRange: { min: 2000, max: 3000 } },
		],
	});

	const onObserverClose = jest.fn();

	webRtcTransport.observer.once('close', onObserverClose);

	const promise = enhancedOnce<WebRtcTransportEvents>(
		webRtcTransport,
		'routerclose'
	);

	ctx.worker!.close();
	await promise;

	expect(onObserverClose).toHaveBeenCalledTimes(1);
	expect(webRtcTransport.closed).toBe(true);
	expect(webRtcTransport.iceState).toBe('closed');
	expect(webRtcTransport.iceSelectedTuple).toBeUndefined();
	expect(webRtcTransport.dtlsState).toBe('closed');
	expect(webRtcTransport.sctpState).toBeUndefined();

	await expect(webRtcTransport.dump()).rejects.toThrow(WorkerClosedError);
}, 2000);

test('WebRtcTransport closes TCP connections that do not become an ICE tuple', async () => {
	const port = await pickPort({
		type: 'tcp',
		ip: '127.0.0.1',
		reserveTimeout: 0,
	});

	await ctx.router!.createWebRtcTransport({
		listenInfos: [
			{
				protocol: 'tcp',
				ip: '127.0.0.1',
				port,
				tcpValidationTimeoutMs: 2000,
			},
		],
	});

	// RFC 4571 framed non STUN data.
	const nonStunFrame = Buffer.from([0x00, 0x04, 0xff, 0xff, 0xff, 0xff]);

	// RFC 4571 framed STUN Binding request with USERNAME "foo:bar", which does
	// not match the WebRtcTransport. It has no FINGERPRINT attribute, so the
	// WebRtcTransport replies with a 400 error response.
	const unknownUsernameFragmentStunFrame = Buffer.from([
		// Frame length.
		0x00, 0x20,
		// Binding request, message length 12, magic cookie.
		0x00, 0x01, 0x00, 0x0c, 0x21, 0x12, 0xa4, 0x42,
		// Transaction ID.
		0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c,
		// USERNAME attribute, length 7, "foo:bar" plus 1 byte of padding.
		0x00, 0x06, 0x00, 0x07, 0x66, 0x6f, 0x6f, 0x3a, 0x62, 0x61, 0x72, 0x00,
	]);

	const connectAndWaitForClose = async (
		data: Buffer | undefined
	): Promise<boolean> => {
		const socket = net.connect({ host: '127.0.0.1', port });

		await new Promise<void>((resolve, reject) => {
			socket.once('connect', () => resolve());
			socket.once('error', reject);
		});

		// Discard whatever the worker sends, otherwise the socket never emits
		// 'end' and hence 'close'.
		socket.resume();

		if (data) {
			socket.write(data);
		}

		return new Promise<boolean>(resolve =>
			socket.once('close', hadError => resolve(hadError))
		);
	};

	const hadErrors = await Promise.all([
		connectAndWaitForClose(undefined),
		connectAndWaitForClose(nonStunFrame),
		connectAndWaitForClose(unknownUsernameFragmentStunFrame),
	]);

	// The worker closes the three connections gracefully.
	expect(hadErrors).toEqual([false, false, false]);
}, 4000);
