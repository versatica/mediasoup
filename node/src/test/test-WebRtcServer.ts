import * as net from 'node:net';
import { pickPort } from 'pick-port';
import * as mediasoup from '../';
import { enhancedOnce } from '../enhancedEvents';
import type { WorkerImpl } from '../Worker';
import type { WebRtcServerImpl } from '../WebRtcServer';
import type { RouterImpl } from '../Router';
import { WorkerClosedError, NotFoundError } from '../errors';
import type { WorkerEvents, WebRtcServerEvents } from '../types';

type TestContext = {
	worker?: mediasoup.types.Worker;
};

const ctx: TestContext = {};

beforeEach(async () => {
	ctx.worker = await mediasoup.createWorker();
});

afterEach(async () => {
	ctx.worker?.close();

	if (ctx.worker?.subprocessClosed === false) {
		await enhancedOnce<WorkerEvents>(ctx.worker, 'subprocessclose');
	}
});

test('worker.createWebRtcServer() succeeds', async () => {
	const onObserverNewWebRtcServer = jest.fn();

	ctx.worker!.observer.once('newwebrtcserver', onObserverNewWebRtcServer);

	const port1 = await pickPort({
		type: 'udp',
		ip: '127.0.0.1',
		reserveTimeout: 0,
	});
	const port2 = await pickPort({
		type: 'tcp',
		ip: '127.0.0.1',
		reserveTimeout: 0,
	});

	const webRtcServer = await ctx.worker!.createWebRtcServer<{ foo?: number }>({
		listenInfos: [
			{
				protocol: 'udp',
				ip: '127.0.0.1',
				port: port1,
			},
			{
				protocol: 'tcp',
				ip: '127.0.0.1',
				announcedAddress: 'foo.bar.org',
				port: port2,
			},
		],
		appData: { foo: 123 },
	});

	expect(onObserverNewWebRtcServer).toHaveBeenCalledTimes(1);
	expect(onObserverNewWebRtcServer).toHaveBeenCalledWith(webRtcServer);
	expect(typeof webRtcServer.id).toBe('string');
	expect(webRtcServer.closed).toBe(false);
	expect(webRtcServer.appData).toEqual({ foo: 123 });

	await expect(ctx.worker!.dump()).resolves.toMatchObject({
		pid: ctx.worker!.pid,
		routerIds: [],
		webRtcServerIds: [webRtcServer.id],
		channelMessageHandlers: {
			channelRequestHandlers: [webRtcServer.id],
			channelNotificationHandlers: [],
		},
	});

	await expect(webRtcServer.dump()).resolves.toMatchObject({
		id: webRtcServer.id,
		udpSockets: [{ ip: '127.0.0.1', port: port1 }],
		tcpServers: [{ ip: '127.0.0.1', port: port2 }],
		webRtcTransportIds: [],
		localIceUsernameFragments: [],
	});

	// API not exposed in the interface.
	expect((ctx.worker! as WorkerImpl).webRtcServersForTesting.size).toBe(1);

	ctx.worker!.close();

	expect(webRtcServer.closed).toBe(true);

	// API not exposed in the interface.
	expect((ctx.worker! as WorkerImpl).webRtcServersForTesting.size).toBe(0);
}, 2000);

test('worker.createWebRtcServer() with portRange succeeds', async () => {
	const onObserverNewWebRtcServer = jest.fn();

	ctx.worker!.observer.once('newwebrtcserver', onObserverNewWebRtcServer);

	const port1 = await pickPort({
		type: 'udp',
		ip: '127.0.0.1',
		reserveTimeout: 0,
	});
	const port2 = await pickPort({
		type: 'udp',
		ip: '127.0.0.1',
		reserveTimeout: 0,
	});

	const webRtcServer = await ctx.worker!.createWebRtcServer({
		listenInfos: [
			{
				protocol: 'udp',
				ip: '127.0.0.1',
				portRange: { min: port1, max: port1 },
			},
			{
				protocol: 'tcp',
				ip: '127.0.0.1',
				announcedAddress: '1.2.3.4',
				portRange: { min: port2, max: port2 },
			},
		],
		appData: { foo: 123 },
	});

	expect(onObserverNewWebRtcServer).toHaveBeenCalledTimes(1);
	expect(onObserverNewWebRtcServer).toHaveBeenCalledWith(webRtcServer);
	expect(typeof webRtcServer.id).toBe('string');
	expect(webRtcServer.closed).toBe(false);
	expect(webRtcServer.appData).toEqual({ foo: 123 });

	await expect(ctx.worker!.dump()).resolves.toMatchObject({
		pid: ctx.worker!.pid,
		routerIds: [],
		webRtcServerIds: [webRtcServer.id],
		channelMessageHandlers: {
			channelRequestHandlers: [webRtcServer.id],
			channelNotificationHandlers: [],
		},
	});

	await expect(webRtcServer.dump()).resolves.toMatchObject({
		id: webRtcServer.id,
		udpSockets: [{ ip: '127.0.0.1', port: port1 }],
		tcpServers: [{ ip: '127.0.0.1', port: port2 }],
		webRtcTransportIds: [],
		localIceUsernameFragments: [],
	});

	// API not exposed in the interface.
	expect((ctx.worker! as WorkerImpl).webRtcServersForTesting.size).toBe(1);

	ctx.worker!.close();

	expect(webRtcServer.closed).toBe(true);

	// API not exposed in the interface.
	expect((ctx.worker! as WorkerImpl).webRtcServersForTesting.size).toBe(0);
}, 2000);

test('worker.createWebRtcServer() without specifying port/portRange succeeds', async () => {
	const onObserverNewWebRtcServer = jest.fn();

	ctx.worker!.observer.once('newwebrtcserver', onObserverNewWebRtcServer);

	const webRtcServer = await ctx.worker!.createWebRtcServer({
		listenInfos: [
			{
				protocol: 'udp',
				ip: '127.0.0.1',
			},
			{
				protocol: 'tcp',
				ip: '127.0.0.1',
				announcedAddress: '1.2.3.4',
			},
		],
		appData: { foo: 123 },
	});

	expect(onObserverNewWebRtcServer).toHaveBeenCalledTimes(1);
	expect(onObserverNewWebRtcServer).toHaveBeenCalledWith(webRtcServer);
	expect(typeof webRtcServer.id).toBe('string');
	expect(webRtcServer.closed).toBe(false);
	expect(webRtcServer.appData).toEqual({ foo: 123 });

	await expect(ctx.worker!.dump()).resolves.toMatchObject({
		pid: ctx.worker!.pid,
		routerIds: [],
		webRtcServerIds: [webRtcServer.id],
		channelMessageHandlers: {
			channelRequestHandlers: [webRtcServer.id],
			channelNotificationHandlers: [],
		},
	});

	await expect(webRtcServer.dump()).resolves.toMatchObject({
		id: webRtcServer.id,
		udpSockets: [{ ip: '127.0.0.1', port: expect.any(Number) }],
		tcpServers: [{ ip: '127.0.0.1', port: expect.any(Number) }],
		webRtcTransportIds: [],
		localIceUsernameFragments: [],
	});

	// API not exposed in the interface.
	expect((ctx.worker! as WorkerImpl).webRtcServersForTesting.size).toBe(1);

	ctx.worker!.close();

	expect(webRtcServer.closed).toBe(true);

	// API not exposed in the interface.
	expect((ctx.worker! as WorkerImpl).webRtcServersForTesting.size).toBe(0);
}, 2000);

test('worker.createWebRtcServer() with wrong arguments rejects with TypeError', async () => {
	// @ts-expect-error --- Testing purposes.
	await expect(ctx.worker!.createWebRtcServer({})).rejects.toThrow(TypeError);

	await expect(
		// @ts-expect-error --- Testing purposes.
		ctx.worker!.createWebRtcServer({ listenInfos: 'NOT-AN-ARRAY' })
	).rejects.toThrow(TypeError);

	await expect(
		// @ts-expect-error --- Testing purposes.
		ctx.worker!.createWebRtcServer({ listenInfos: ['NOT-AN-OBJECT'] })
	).rejects.toThrow(Error);

	// Empty listenInfos so should fail.
	await expect(
		ctx.worker!.createWebRtcServer({ listenInfos: [] })
	).rejects.toThrow(TypeError);
}, 2000);

test('worker.createWebRtcServer() with unavailable listenInfos rejects with Error', async () => {
	const worker2 = await mediasoup.createWorker();
	const port1 = await pickPort({
		type: 'udp',
		ip: '127.0.0.1',
		reserveTimeout: 0,
	});
	const port2 = await pickPort({
		type: 'udp',
		ip: '127.0.0.1',
		reserveTimeout: 0,
	});

	// Using an unavailable listen IP.
	await expect(
		ctx.worker!.createWebRtcServer({
			listenInfos: [
				{
					protocol: 'udp',
					ip: '127.0.0.1',
					port: port1,
				},
				{
					protocol: 'udp',
					ip: '1.2.3.4',
					port: port2,
				},
			],
		})
	).rejects.toThrow(Error);

	// Using the same UDP port in two listenInfos.
	await expect(
		ctx.worker!.createWebRtcServer({
			listenInfos: [
				{
					protocol: 'udp',
					ip: '127.0.0.1',
					port: port1,
				},
				{
					protocol: 'udp',
					ip: '127.0.0.1',
					announcedAddress: '1.2.3.4',
					port: port1,
				},
			],
		})
	).rejects.toThrow(Error);

	await ctx.worker!.createWebRtcServer({
		listenInfos: [
			{
				protocol: 'udp',
				ip: '127.0.0.1',
				port: port1,
			},
		],
	});

	// Using the same UDP port in a second Worker.
	await expect(
		worker2.createWebRtcServer({
			listenInfos: [
				{
					protocol: 'udp',
					ip: '127.0.0.1',
					port: port1,
				},
			],
		})
	).rejects.toThrow(Error);

	worker2.close();
}, 2000);

test('worker.createWebRtcServer() rejects with WorkerClosedError if Worker is closed', async () => {
	ctx.worker!.close();

	const port = await pickPort({
		type: 'udp',
		ip: '127.0.0.1',
		reserveTimeout: 0,
	});

	await expect(
		ctx.worker!.createWebRtcServer({
			listenInfos: [{ protocol: 'udp', ip: '127.0.0.1', port }],
		})
	).rejects.toThrow(WorkerClosedError);
}, 2000);

test('webRtcServer.close() succeeds', async () => {
	const port = await pickPort({
		type: 'udp',
		ip: '127.0.0.1',
		reserveTimeout: 0,
	});
	const webRtcServer = await ctx.worker!.createWebRtcServer({
		listenInfos: [{ protocol: 'udp', ip: '127.0.0.1', port }],
	});
	const onObserverClose = jest.fn();

	webRtcServer.observer.once('close', onObserverClose);
	webRtcServer.close();

	await expect(webRtcServer.dump()).rejects.toThrow(NotFoundError);

	expect(onObserverClose).toHaveBeenCalledTimes(1);
	expect(webRtcServer.closed).toBe(true);
}, 2000);

test('WebRtcServer emits "workerclose" if Worker is closed', async () => {
	const port = await pickPort({
		type: 'udp',
		ip: '127.0.0.1',
		reserveTimeout: 0,
	});
	const webRtcServer = await ctx.worker!.createWebRtcServer({
		listenInfos: [{ protocol: 'tcp', ip: '127.0.0.1', port }],
	});
	const onObserverClose = jest.fn();

	webRtcServer.observer.once('close', onObserverClose);

	const promise = enhancedOnce<WebRtcServerEvents>(webRtcServer, 'workerclose');

	ctx.worker!.close();
	await promise;

	expect(onObserverClose).toHaveBeenCalledTimes(1);
	expect(webRtcServer.closed).toBe(true);

	await expect(webRtcServer.dump()).rejects.toThrow(WorkerClosedError);
}, 2000);

test('router.createWebRtcTransport() with webRtcServer succeeds and transport is closed', async () => {
	const port1 = await pickPort({
		type: 'udp',
		ip: '127.0.0.1',
		reserveTimeout: 0,
	});
	const port2 = await pickPort({
		type: 'tcp',
		ip: '127.0.0.1',
		reserveTimeout: 0,
	});
	const webRtcServer = await ctx.worker!.createWebRtcServer({
		listenInfos: [
			{ protocol: 'udp', ip: '127.0.0.1', port: port1 },
			{
				protocol: 'tcp',
				ip: '127.0.0.1',
				announcedAddress: 'media1.foo.org',
				exposeInternalIp: true,
				port: port2,
			},
		],
	});

	const onObserverWebRtcTransportHandled = jest.fn();
	const onObserverWebRtcTransportUnhandled = jest.fn();

	webRtcServer.observer.once(
		'webrtctransporthandled',
		onObserverWebRtcTransportHandled
	);
	webRtcServer.observer.once(
		'webrtctransportunhandled',
		onObserverWebRtcTransportUnhandled
	);

	const router = await ctx.worker!.createRouter();
	const onObserverNewTransport = jest.fn();

	router.observer.once('newtransport', onObserverNewTransport);

	const transport = await router.createWebRtcTransport({
		webRtcServer,
		// Let's disable UDP so resulting ICE candidates should only contain TCP.
		enableUdp: false,
		appData: { foo: 'bar' },
	});

	await expect(router.dump()).resolves.toMatchObject({
		transportIds: [transport.id],
	});

	expect(onObserverWebRtcTransportHandled).toHaveBeenCalledTimes(1);
	expect(onObserverWebRtcTransportHandled).toHaveBeenCalledWith(transport);
	expect(onObserverNewTransport).toHaveBeenCalledTimes(1);
	expect(onObserverNewTransport).toHaveBeenCalledWith(transport);
	expect(typeof transport.id).toBe('string');
	expect(transport.closed).toBe(false);
	expect(transport.appData).toEqual({ foo: 'bar' });

	const iceCandidates = transport.iceCandidates;

	expect(iceCandidates.length).toBe(2);

	expect(iceCandidates[0]!.address).toBe('media1.foo.org');
	expect(iceCandidates[0]!.port).toBe(port2);
	expect(iceCandidates[0]!.protocol).toBe('tcp');
	expect(iceCandidates[0]!.type).toBe('host');
	expect(iceCandidates[0]!.tcpType).toBe('passive');
	expect(iceCandidates[1]!.address).toBe('127.0.0.1');
	expect(iceCandidates[1]!.port).toBe(port2);
	expect(iceCandidates[1]!.protocol).toBe('tcp');
	expect(iceCandidates[1]!.type).toBe('host');
	expect(iceCandidates[1]!.tcpType).toBe('passive');

	expect(iceCandidates[0]!.priority).toBeGreaterThan(
		iceCandidates[1]!.priority
	);

	expect(transport.iceState).toBe('new');
	expect(transport.iceSelectedTuple).toBeUndefined();

	// API not exposed in the interface.
	expect(
		(webRtcServer as WebRtcServerImpl).webRtcTransportsForTesting.size
	).toBe(1);
	// API not exposed in the interface.
	expect((router as RouterImpl).transportsForTesting.size).toBe(1);

	await expect(webRtcServer.dump()).resolves.toMatchObject({
		id: webRtcServer.id,
		udpSockets: [{ ip: '127.0.0.1', port: port1 }],
		tcpServers: [{ ip: '127.0.0.1', port: port2 }],
		webRtcTransportIds: [transport.id],
		localIceUsernameFragments: [
			{ /* localIceUsernameFragment: xxx, */ webRtcTransportId: transport.id },
		],
	});

	transport.close();

	expect(transport.closed).toBe(true);
	expect(onObserverWebRtcTransportUnhandled).toHaveBeenCalledTimes(1);
	expect(onObserverWebRtcTransportUnhandled).toHaveBeenCalledWith(transport);
	// API not exposed in the interface.
	expect(
		(webRtcServer as WebRtcServerImpl).webRtcTransportsForTesting.size
	).toBe(0);
	// API not exposed in the interface.
	expect((router as RouterImpl).transportsForTesting.size).toBe(0);

	await expect(webRtcServer.dump()).resolves.toMatchObject({
		id: webRtcServer.id,
		udpSockets: [{ ip: '127.0.0.1', port: port1 }],
		tcpServers: [{ ip: '127.0.0.1', port: port2 }],
		webRtcTransportIds: [],
		localIceUsernameFragments: [],
	});
}, 2000);

test('router.createWebRtcTransport() with webRtcServer succeeds and webRtcServer is closed', async () => {
	const port1 = await pickPort({
		type: 'udp',
		ip: '127.0.0.1',
		reserveTimeout: 0,
	});
	const port2 = await pickPort({
		type: 'tcp',
		ip: '127.0.0.1',
		reserveTimeout: 0,
	});
	const webRtcServer = await ctx.worker!.createWebRtcServer({
		listenInfos: [
			{ protocol: 'udp', ip: '127.0.0.1', port: port1 },
			{ protocol: 'tcp', ip: '127.0.0.1', port: port2 },
		],
	});

	const onObserverWebRtcTransportHandled = jest.fn();
	const onObserverWebRtcTransportUnhandled = jest.fn();

	webRtcServer.observer.once(
		'webrtctransporthandled',
		onObserverWebRtcTransportHandled
	);
	webRtcServer.observer.once(
		'webrtctransportunhandled',
		onObserverWebRtcTransportUnhandled
	);

	const router = await ctx.worker!.createRouter();
	const transport = await router.createWebRtcTransport({
		webRtcServer,
		appData: { foo: 'bar' },
	});

	expect(onObserverWebRtcTransportHandled).toHaveBeenCalledTimes(1);
	expect(onObserverWebRtcTransportHandled).toHaveBeenCalledWith(transport);

	await expect(router.dump()).resolves.toMatchObject({
		transportIds: [transport.id],
	});

	expect(typeof transport.id).toBe('string');
	expect(transport.closed).toBe(false);
	expect(transport.appData).toEqual({ foo: 'bar' });

	const iceCandidates = transport.iceCandidates;

	expect(iceCandidates.length).toBe(2);
	expect(iceCandidates[0]!.address).toBe('127.0.0.1');
	expect(iceCandidates[0]!.port).toBe(port1);
	expect(iceCandidates[0]!.protocol).toBe('udp');
	expect(iceCandidates[0]!.type).toBe('host');
	expect(iceCandidates[0]!.tcpType).toBeUndefined();
	expect(iceCandidates[1]!.address).toBe('127.0.0.1');
	expect(iceCandidates[1]!.port).toBe(port2);
	expect(iceCandidates[1]!.protocol).toBe('tcp');
	expect(iceCandidates[1]!.type).toBe('host');
	expect(iceCandidates[1]!.tcpType).toBe('passive');

	expect(transport.iceState).toBe('new');
	expect(transport.iceSelectedTuple).toBeUndefined();

	// API not exposed in the interface.
	expect(
		(webRtcServer as WebRtcServerImpl).webRtcTransportsForTesting.size
	).toBe(1);
	// API not exposed in the interface.
	expect((router as RouterImpl).transportsForTesting.size).toBe(1);

	await expect(webRtcServer.dump()).resolves.toMatchObject({
		id: webRtcServer.id,
		udpSockets: [{ ip: '127.0.0.1', port: port1 }],
		tcpServers: [{ ip: '127.0.0.1', port: port2 }],
		webRtcTransportIds: [transport.id],
		localIceUsernameFragments: [
			{ /* localIceUsernameFragment: xxx, */ webRtcTransportId: transport.id },
		],
	});

	// Let's restart ICE in the transport so it should add a new entry in
	// localIceUsernameFragments in the WebRtcServer.
	await transport.restartIce();

	await expect(webRtcServer.dump()).resolves.toMatchObject({
		id: webRtcServer.id,
		udpSockets: [{ ip: '127.0.0.1', port: port1 }],
		tcpServers: [{ ip: '127.0.0.1', port: port2 }],
		webRtcTransportIds: [transport.id],
		localIceUsernameFragments: [
			{ /* localIceUsernameFragment: xxx, */ webRtcTransportId: transport.id },
			{ /* localIceUsernameFragment: yyy, */ webRtcTransportId: transport.id },
		],
	});

	const onObserverClose = jest.fn();

	webRtcServer.observer.once('close', onObserverClose);

	const onListenServerClose = jest.fn();

	transport.once('listenserverclose', onListenServerClose);

	webRtcServer.close();

	expect(webRtcServer.closed).toBe(true);
	expect(onObserverClose).toHaveBeenCalledTimes(1);
	expect(onListenServerClose).toHaveBeenCalledTimes(1);
	expect(onObserverWebRtcTransportUnhandled).toHaveBeenCalledTimes(1);
	expect(onObserverWebRtcTransportUnhandled).toHaveBeenCalledWith(transport);
	expect(transport.closed).toBe(true);
	expect(transport.iceState).toBe('closed');
	expect(transport.iceSelectedTuple).toBe(undefined);
	expect(transport.dtlsState).toBe('closed');
	expect(transport.sctpState).toBe(undefined);
	// API not exposed in the interface.
	expect(
		(webRtcServer as WebRtcServerImpl).webRtcTransportsForTesting.size
	).toBe(0);
	// API not exposed in the interface.
	expect((router as RouterImpl).transportsForTesting.size).toBe(0);

	await expect(ctx.worker!.dump()).resolves.toMatchObject({
		pid: ctx.worker!.pid,
		routerIds: [router.id],
		webRtcServerIds: [],
		channelMessageHandlers: {
			channelRequestHandlers: [router.id],
			channelNotificationHandlers: [],
		},
	});

	await expect(router.dump()).resolves.toMatchObject({
		id: router.id,
		transportIds: [],
	});
}, 2000);

test('WebRtcTransport with webRtcServer emits "routerclose" if Worker is closed', async () => {
	const webRtcServer = await ctx.worker!.createWebRtcServer({
		listenInfos: [
			{
				protocol: 'udp',
				ip: '127.0.0.1',
			},
		],
	});
	const router = await ctx.worker!.createRouter();
	const transport = await router.createWebRtcTransport({ webRtcServer });
	const events: string[] = [];

	transport.on('routerclose', () => {
		events.push('transport routerclose');
	});

	transport.on('listenserverclose', () => {
		events.push('transport listenserverclose');
	});

	router.on('workerclose', () => {
		events.push('router workerclose');
	});

	webRtcServer.on('workerclose', () => {
		events.push('webRtcServer workerclose');
	});

	const promise = enhancedOnce<WebRtcServerEvents>(webRtcServer, 'workerclose');

	ctx.worker!.close();
	await promise;

	expect(transport.closed).toBe(true);
	expect(events).toEqual([
		'transport routerclose',
		'router workerclose',
		'webRtcServer workerclose',
	]);
}, 2000);

test('router.close() makes WebRtcServer emit observer "webrtctransportunhandled"', async () => {
	const webRtcServer = await ctx.worker!.createWebRtcServer({
		listenInfos: [
			{
				protocol: 'udp',
				ip: '127.0.0.1',
			},
		],
	});
	const router = await ctx.worker!.createRouter();
	const transport = await router.createWebRtcTransport({ webRtcServer });
	const onObserverWebRtcTransportUnhandled = jest.fn();

	webRtcServer.observer.on(
		'webrtctransportunhandled',
		onObserverWebRtcTransportUnhandled
	);

	router.close();

	expect(transport.closed).toBe(true);
	expect(onObserverWebRtcTransportUnhandled).toHaveBeenCalledTimes(1);
	expect(onObserverWebRtcTransportUnhandled).toHaveBeenCalledWith(transport);
	// API not exposed in the interface.
	expect(
		(webRtcServer as WebRtcServerImpl).webRtcTransportsForTesting.size
	).toBe(0);

	await expect(webRtcServer.dump()).resolves.toMatchObject({
		id: webRtcServer.id,
		webRtcTransportIds: [],
	});

	const onObserverWebRtcTransportUnhandled2 = jest.fn();

	webRtcServer.observer.on(
		'webrtctransportunhandled',
		onObserverWebRtcTransportUnhandled2
	);

	// Closing the WebRtcServer later must not emit it again for the already
	// closed transport.
	webRtcServer.close();

	expect(onObserverWebRtcTransportUnhandled2).not.toHaveBeenCalled();
}, 2000);

test('webRtcServer.close() removes the Producers and DataProducers of its WebRtcTransports from their Router', async () => {
	const webRtcServer = await ctx.worker!.createWebRtcServer({
		listenInfos: [
			{
				protocol: 'udp',
				ip: '127.0.0.1',
			},
		],
	});
	const router = await ctx.worker!.createRouter({
		mediaCodecs: [
			{
				kind: 'video',
				mimeType: 'video/VP8',
				clockRate: 90000,
			},
		],
	});
	const transport = await router.createWebRtcTransport({
		webRtcServer,
		enableSctp: true,
	});
	const producer = await transport.produce({
		kind: 'video',
		rtpParameters: {
			mid: 'VIDEO',
			codecs: [
				{
					mimeType: 'video/VP8',
					payloadType: 112,
					clockRate: 90000,
				},
			],
			encodings: [{ ssrc: 11111111 }],
		},
	});
	const dataProducer = await transport.produceData({
		sctpStreamParameters: { streamId: 1 },
	});

	// API not exposed in the interface.
	expect((router as RouterImpl).producersForTesting.size).toBe(1);
	// API not exposed in the interface.
	expect((router as RouterImpl).dataProducersForTesting.size).toBe(1);

	webRtcServer.close();

	expect(transport.closed).toBe(true);
	expect(producer.closed).toBe(true);
	expect(dataProducer.closed).toBe(true);
	// API not exposed in the interface.
	expect((router as RouterImpl).producersForTesting.size).toBe(0);
	// API not exposed in the interface.
	expect((router as RouterImpl).dataProducersForTesting.size).toBe(0);
}, 2000);

test('WebRtcServer closes TCP connections that do not become an ICE tuple', async () => {
	const port = await pickPort({
		type: 'tcp',
		ip: '127.0.0.1',
		reserveTimeout: 0,
	});

	await ctx.worker!.createWebRtcServer({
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
	// not match any WebRtcTransport.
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
