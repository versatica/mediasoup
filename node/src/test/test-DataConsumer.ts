import * as mediasoup from '../';
import { enhancedOnce } from '../enhancedEvents';
import { NotFoundError } from '../errors';
import type { WorkerEvents, DataConsumerEvents } from '../types';
import * as utils from '../utils';

type TestContext = {
	sctpDataProducerOptions: mediasoup.types.DataProducerOptions;
	worker?: mediasoup.types.Worker;
	router?: mediasoup.types.Router;
	webRtcTransport1?: mediasoup.types.WebRtcTransport;
	webRtcTransport2?: mediasoup.types.WebRtcTransport;
	directTransport?: mediasoup.types.DirectTransport;
	sctpDataProducer?: mediasoup.types.DataProducer;
	directDataProducer?: mediasoup.types.DataProducer;
};

const ctx: TestContext = {
	sctpDataProducerOptions:
		utils.deepFreeze<mediasoup.types.DataProducerOptions>({
			sctpStreamParameters: {
				streamId: 12345,
				ordered: false,
				maxPacketLifeTime: 5000,
			},
			label: 'foo',
			protocol: 'bar',
		}),
};

beforeEach(async () => {
	ctx.worker = await mediasoup.createWorker();
	ctx.router = await ctx.worker.createRouter();
	ctx.webRtcTransport1 = await ctx.router.createWebRtcTransport({
		listenInfos: [{ protocol: 'udp', ip: '127.0.0.1' }],
		enableSctp: true,
	});
	ctx.webRtcTransport2 = await ctx.router.createWebRtcTransport({
		listenInfos: [{ protocol: 'udp', ip: '127.0.0.1' }],
		enableSctp: true,
	});
	ctx.directTransport = await ctx.router.createDirectTransport();
	ctx.sctpDataProducer = await ctx.webRtcTransport1.produceData(
		ctx.sctpDataProducerOptions
	);
	ctx.directDataProducer = await ctx.directTransport.produceData();
});

afterEach(async () => {
	ctx.worker?.close();

	if (ctx.worker?.subprocessClosed === false) {
		await enhancedOnce<WorkerEvents>(ctx.worker, 'subprocessclose');
	}
});

test('transport.consumeData() succeeds', async () => {
	const onObserverNewDataConsumer = jest.fn();

	ctx.webRtcTransport2!.observer.once(
		'newdataconsumer',
		onObserverNewDataConsumer
	);

	const dataConsumer = await ctx.webRtcTransport2!.consumeData({
		dataProducerId: ctx.sctpDataProducer!.id,
		maxPacketLifeTime: 4000,
		// Duplicated values will be discarded.
		subchannels: [0, 1, 1, 1, 2, 65535, 100],
		appData: { baz: 'LOL' },
	});

	expect(onObserverNewDataConsumer).toHaveBeenCalledTimes(1);
	expect(onObserverNewDataConsumer).toHaveBeenCalledWith(dataConsumer);
	expect(typeof dataConsumer.id).toBe('string');
	expect(dataConsumer.dataProducerId).toBe(ctx.sctpDataProducer!.id);
	expect(dataConsumer.closed).toBe(false);
	expect(dataConsumer.type).toBe('sctp');
	expect(typeof dataConsumer.sctpStreamParameters).toBe('object');
	expect(typeof dataConsumer.sctpStreamParameters!.streamId).toBe('number');
	expect(dataConsumer.sctpStreamParameters!.ordered).toBe(false);
	expect(dataConsumer.sctpStreamParameters!.maxPacketLifeTime).toBe(4000);
	expect(dataConsumer.sctpStreamParameters!.maxRetransmits).toBeUndefined();
	expect(dataConsumer.label).toBe('foo');
	expect(dataConsumer.protocol).toBe('bar');
	expect(dataConsumer.paused).toBe(false);
	expect(dataConsumer.subchannels).toHaveLength(5);
	expect(dataConsumer.subchannels).toEqual(
		expect.arrayContaining([0, 1, 2, 100, 65535])
	);
	expect(dataConsumer.appData).toEqual({ baz: 'LOL' });

	const dump = await ctx.router!.dump();

	expect(dump.mapDataProducerIdDataConsumerIds).toEqual(
		expect.arrayContaining([
			{ key: ctx.sctpDataProducer!.id, values: [dataConsumer.id] },
		])
	);

	expect(dump.mapDataConsumerIdDataProducerId).toEqual(
		expect.arrayContaining([
			{ key: dataConsumer.id, value: ctx.sctpDataProducer!.id },
		])
	);

	await expect(ctx.webRtcTransport2!.dump()).resolves.toMatchObject({
		id: ctx.webRtcTransport2!.id,
		dataProducerIds: [],
		dataConsumerIds: [dataConsumer.id],
	});
}, 2000);

test('transport.consumeData() with unknown dataProducerId fails', async () => {
	await expect(
		ctx.webRtcTransport2!.consumeData({
			dataProducerId: '12345678',
		})
	).rejects.toThrow(NotFoundError);
}, 2000);

test('transport.consumeData() with maxRetransmits replaces DataProducer maxPacketLifeTime', async () => {
	const dataConsumer = await ctx.webRtcTransport2!.consumeData({
		dataProducerId: ctx.sctpDataProducer!.id,
		maxRetransmits: 2,
	});

	expect(dataConsumer.sctpStreamParameters!.ordered).toBe(false);
	expect(dataConsumer.sctpStreamParameters!.maxPacketLifeTime).toBeUndefined();
	expect(dataConsumer.sctpStreamParameters!.maxRetransmits).toBe(2);
}, 2000);

test('dataConsumer.dump() succeeds', async () => {
	const dataConsumer = await ctx.webRtcTransport2!.consumeData({
		dataProducerId: ctx.sctpDataProducer!.id,
		ordered: true,
		// Duplicated values will be discarded.
		subchannels: [0, 1, 1, 1, 2, 65535, 100],
		appData: { baz: 'LOL' },
	});

	const dump = await dataConsumer.dump();

	expect(dump.id).toBe(dataConsumer.id);
	expect(dump.dataProducerId).toBe(dataConsumer.dataProducerId);
	expect(dump.type).toBe('sctp');
	expect(typeof dump.sctpStreamParameters).toBe('object');
	expect(dump.sctpStreamParameters!.streamId).toBe(
		dataConsumer.sctpStreamParameters!.streamId
	);
	expect(dump.sctpStreamParameters!.ordered).toBe(true);
	expect(dump.sctpStreamParameters!.maxPacketLifeTime).toBeUndefined();
	expect(dump.sctpStreamParameters!.maxRetransmits).toBeUndefined();
	expect(dump.label).toBe('foo');
	expect(dump.protocol).toBe('bar');
	expect(dump.paused).toBe(false);
	expect(dump.dataProducerPaused).toBe(false);
	expect(dump.subchannels).toHaveLength(5);
	expect(dump.subchannels).toEqual(
		expect.arrayContaining([0, 1, 2, 100, 65535])
	);
	expect(dump.bufferedAmount).toBe(0);
	// Default per stream buffered amount threshold is 1024.
	expect(dump.bufferedAmountLowThreshold).toBe(1024);
}, 2000);

test('dataConsumer.getStats() succeeds', async () => {
	const dataConsumer = await ctx.webRtcTransport2!.consumeData({
		dataProducerId: ctx.sctpDataProducer!.id,
	});

	await expect(dataConsumer.getStats()).resolves.toStrictEqual([
		{
			id: expect.any(String),
			type: 'data-consumer',
			timestamp: expect.any(Number),
			label: dataConsumer.label,
			protocol: dataConsumer.protocol,
			sctpStreamId: dataConsumer.sctpStreamParameters!.streamId,
			sctpState: ctx.webRtcTransport2!.sctpState,
			messagesSent: 0,
			bytesSent: 0,
			bufferedAmount: 0,
		},
	]);
}, 2000);

test('dataConsumer.setSubchannels() succeeds', async () => {
	const dataConsumer = await ctx.webRtcTransport2!.consumeData({
		dataProducerId: ctx.sctpDataProducer!.id,
	});

	await dataConsumer.setSubchannels([999, 999, 998]);

	expect(dataConsumer.subchannels).toHaveLength(2);
	expect(dataConsumer.subchannels).toEqual(expect.arrayContaining([998, 999]));
}, 2000);

test('DataConsumer methods with wrong subchannels reject with TypeError', async () => {
	await expect(
		ctx.webRtcTransport2!.consumeData({
			dataProducerId: ctx.sctpDataProducer!.id,
			subchannels: [1, 65536],
		})
	).rejects.toThrow(TypeError);

	const dataConsumer = await ctx.webRtcTransport2!.consumeData({
		dataProducerId: ctx.sctpDataProducer!.id,
		subchannels: [1],
	});

	await expect(dataConsumer.setSubchannels([2, 65536])).rejects.toThrow(
		TypeError
	);

	await expect(dataConsumer.setSubchannels([2, -1])).rejects.toThrow(TypeError);

	await expect(dataConsumer.addSubchannel(65536)).rejects.toThrow(TypeError);

	await expect(dataConsumer.addSubchannel(1.5)).rejects.toThrow(TypeError);

	await expect(dataConsumer.removeSubchannel(65536)).rejects.toThrow(TypeError);

	expect(dataConsumer.subchannels).toEqual([1]);
}, 2000);

test('dataConsumer.addSubchannel() and .removeSubchannel() succeed', async () => {
	const dataConsumer = await ctx.webRtcTransport2!.consumeData({
		dataProducerId: ctx.sctpDataProducer!.id,
	});

	await dataConsumer.setSubchannels([]);
	expect(dataConsumer.subchannels).toEqual([]);

	await dataConsumer.addSubchannel(5);
	expect(dataConsumer.subchannels).toEqual([5]);

	await dataConsumer.addSubchannel(10);
	expect(dataConsumer.subchannels).toHaveLength(2);
	expect(dataConsumer.subchannels).toEqual(expect.arrayContaining([5, 10]));

	await dataConsumer.addSubchannel(5);
	expect(dataConsumer.subchannels).toHaveLength(2);
	expect(dataConsumer.subchannels).toEqual(expect.arrayContaining([5, 10]));

	await dataConsumer.removeSubchannel(666);
	expect(dataConsumer.subchannels).toHaveLength(2);
	expect(dataConsumer.subchannels).toEqual(expect.arrayContaining([5, 10]));

	await dataConsumer.removeSubchannel(5);
	expect(dataConsumer.subchannels).toEqual([10]);

	await dataConsumer.setSubchannels([]);
	expect(dataConsumer.subchannels).toEqual([]);
}, 2000);

test('dataConsumer.setBufferedAmountLowThreshold() succeeds', async () => {
	const dataConsumer = await ctx.webRtcTransport2!.consumeData({
		dataProducerId: ctx.sctpDataProducer!.id,
	});

	// Default SCTP per stream send queue limit is 2000000.
	await dataConsumer.setBufferedAmountLowThreshold(1999999);

	const dump = await dataConsumer.dump();

	expect(dump.bufferedAmountLowThreshold).toBe(1999999);
}, 2000);

test('dataConsumer.setBufferedAmountLowThreshold() with wrong threshold rejects with TypeError', async () => {
	const dataConsumer = await ctx.webRtcTransport2!.consumeData({
		dataProducerId: ctx.sctpDataProducer!.id,
	});

	// Default SCTP per stream send queue limit is 2000000.
	await expect(
		dataConsumer.setBufferedAmountLowThreshold(2000000)
	).rejects.toThrow(TypeError);

	const dump = await dataConsumer.dump();

	// Default per stream buffered amount threshold is 1024.
	expect(dump.bufferedAmountLowThreshold).toBe(1024);
}, 2000);

test('transport.consumeData() from a direct DataProducer succeeds', async () => {
	const onObserverNewDataConsumer = jest.fn();

	ctx.webRtcTransport2!.observer.once(
		'newdataconsumer',
		onObserverNewDataConsumer
	);

	const dataConsumer = await ctx.webRtcTransport2!.consumeData({
		dataProducerId: ctx.directDataProducer!.id,
	});

	expect(onObserverNewDataConsumer).toHaveBeenCalledTimes(1);
	expect(onObserverNewDataConsumer).toHaveBeenCalledWith(dataConsumer);
	expect(typeof dataConsumer.id).toBe('string');
	expect(dataConsumer.dataProducerId).toBe(ctx.directDataProducer!.id);
	expect(dataConsumer.closed).toBe(false);
	expect(dataConsumer.type).toBe('sctp');
	expect(typeof dataConsumer.sctpStreamParameters).toBe('object');
	expect(typeof dataConsumer.sctpStreamParameters!.streamId).toBe('number');
	expect(dataConsumer.sctpStreamParameters!.ordered).toBe(true);
	expect(dataConsumer.sctpStreamParameters!.maxPacketLifeTime).toBeUndefined();
	expect(dataConsumer.sctpStreamParameters!.maxRetransmits).toBeUndefined();
	expect(dataConsumer.label).toBe('');
	expect(dataConsumer.protocol).toBe('');
	expect(dataConsumer.paused).toBe(false);
	expect(dataConsumer.subchannels).toEqual([]);
	expect(dataConsumer.appData).toEqual({});

	const dump = await ctx.router!.dump();

	expect(dump.mapDataProducerIdDataConsumerIds).toEqual(
		expect.arrayContaining([
			{ key: ctx.directDataProducer!.id, values: [dataConsumer.id] },
		])
	);

	expect(dump.mapDataConsumerIdDataProducerId).toEqual(
		expect.arrayContaining([
			{ key: dataConsumer.id, value: ctx.directDataProducer!.id },
		])
	);

	await expect(ctx.webRtcTransport2!.dump()).resolves.toMatchObject({
		id: ctx.webRtcTransport2!.id,
		dataProducerIds: [],
		dataConsumerIds: [dataConsumer.id],
	});
}, 2000);

test('dataConsumer.dump() consuming from a direct DataProducer succeeds', async () => {
	const dataConsumer = await ctx.webRtcTransport2!.consumeData({
		dataProducerId: ctx.directDataProducer!.id,
		ordered: false,
		maxRetransmits: 2,
		subchannels: [0, 1],
	});

	const dump = await dataConsumer.dump();

	expect(dump.id).toBe(dataConsumer.id);
	expect(dump.dataProducerId).toBe(dataConsumer.dataProducerId);
	expect(dump.type).toBe('sctp');
	expect(typeof dump.sctpStreamParameters).toBe('object');
	expect(dump.sctpStreamParameters!.streamId).toBe(
		dataConsumer.sctpStreamParameters!.streamId
	);
	expect(dump.sctpStreamParameters!.ordered).toBe(false);
	expect(dump.sctpStreamParameters!.maxPacketLifeTime).toBeUndefined();
	expect(dump.sctpStreamParameters!.maxRetransmits).toBe(2);
	expect(dump.label).toBe('');
	expect(dump.protocol).toBe('');
	expect(dump.paused).toBe(false);
	expect(dump.dataProducerPaused).toBe(false);
	expect(dump.subchannels).toHaveLength(2);
	expect(dump.subchannels).toEqual(expect.arrayContaining([0, 1]));
}, 2000);

test('transport.consumeData() on a DirectTransport succeeds', async () => {
	const onObserverNewDataConsumer = jest.fn();

	ctx.directTransport!.observer.once(
		'newdataconsumer',
		onObserverNewDataConsumer
	);

	const dataConsumer = await ctx.directTransport!.consumeData({
		dataProducerId: ctx.sctpDataProducer!.id,
		paused: true,
		appData: { hehe: 'HEHE' },
	});

	expect(onObserverNewDataConsumer).toHaveBeenCalledTimes(1);
	expect(onObserverNewDataConsumer).toHaveBeenCalledWith(dataConsumer);
	expect(typeof dataConsumer.id).toBe('string');
	expect(dataConsumer.dataProducerId).toBe(ctx.sctpDataProducer!.id);
	expect(dataConsumer.closed).toBe(false);
	expect(dataConsumer.type).toBe('direct');
	expect(dataConsumer.sctpStreamParameters).toBeUndefined();
	expect(dataConsumer.label).toBe('foo');
	expect(dataConsumer.protocol).toBe('bar');
	expect(dataConsumer.paused).toBe(true);
	expect(dataConsumer.appData).toEqual({ hehe: 'HEHE' });

	await expect(ctx.directTransport!.dump()).resolves.toMatchObject({
		id: ctx.directTransport!.id,
		dataProducerIds: [ctx.directDataProducer!.id],
		dataConsumerIds: [dataConsumer.id],
	});
}, 2000);

test('dataConsumer.dump() on a DirectTransport succeeds', async () => {
	const dataConsumer = await ctx.directTransport!.consumeData({
		dataProducerId: ctx.sctpDataProducer!.id,
		paused: true,
	});

	const dump = await dataConsumer.dump();

	expect(dump.id).toBe(dataConsumer.id);
	expect(dump.dataProducerId).toBe(dataConsumer.dataProducerId);
	expect(dump.type).toBe('direct');
	expect(dump.sctpStreamParameters).toBeUndefined();
	expect(dump.label).toBe('foo');
	expect(dump.protocol).toBe('bar');
	expect(dump.paused).toBe(true);
	expect(dump.subchannels).toEqual([]);
}, 2000);

test('dataConsumer.getStats() on a DirectTransport succeeds', async () => {
	const dataConsumer = await ctx.directTransport!.consumeData({
		dataProducerId: ctx.sctpDataProducer!.id,
	});

	await expect(dataConsumer.getStats()).resolves.toStrictEqual([
		{
			id: expect.any(String),
			type: 'data-consumer',
			timestamp: expect.any(Number),
			label: dataConsumer.label,
			protocol: dataConsumer.protocol,
			messagesSent: 0,
			bytesSent: 0,
			bufferedAmount: 0,
		},
	]);
}, 2000);

test('dataConsumer.send() on a DirectTransport rejects with TypeError', async () => {
	const dataConsumer = await ctx.directTransport!.consumeData({
		dataProducerId: ctx.sctpDataProducer!.id,
	});

	await expect(dataConsumer.send('foo')).rejects.toThrow(TypeError);
}, 2000);

test('dataConsumer.pause() and resume() succeed', async () => {
	const onObserverPause = jest.fn();
	const onObserverResume = jest.fn();

	const dataConsumer = await ctx.webRtcTransport2!.consumeData({
		dataProducerId: ctx.sctpDataProducer!.id,
	});

	dataConsumer.observer.on('pause', onObserverPause);
	dataConsumer.observer.on('resume', onObserverResume);

	await dataConsumer.pause();

	expect(dataConsumer.paused).toBe(true);

	const dump1 = await dataConsumer.dump();

	expect(dump1.paused).toBe(true);

	await dataConsumer.resume();

	expect(dataConsumer.paused).toBe(false);

	const dump2 = await dataConsumer.dump();

	expect(dump2.paused).toBe(false);

	// Even if we don't await for pause()/resume() completion, the observer must
	// fire 'pause' and 'resume' events if state was the opposite.
	void dataConsumer.pause();
	void dataConsumer.resume();
	void dataConsumer.pause();
	void dataConsumer.pause();
	void dataConsumer.pause();
	await dataConsumer.resume();

	expect(onObserverPause).toHaveBeenCalledTimes(3);
	expect(onObserverResume).toHaveBeenCalledTimes(3);
}, 2000);

test('dataProducer.pause() and resume() emit events', async () => {
	const dataConsumer = await ctx.webRtcTransport2!.consumeData({
		dataProducerId: ctx.sctpDataProducer!.id,
	});
	const promises = [];
	const events: string[] = [];

	const resumePromise: Promise<void> = new Promise(resolve => {
		dataConsumer.observer.once('resume', () => {
			events.push('resume');
			resolve();
		});
	});

	dataConsumer.observer.once('pause', () => {
		events.push('pause');
	});

	promises.push(ctx.sctpDataProducer!.pause());
	promises.push(ctx.sctpDataProducer!.resume());

	await Promise.all(promises);

	// Must also wait for the corresponding events in the data consumer.
	await resumePromise;

	expect(events).toEqual(['pause', 'resume']);
	expect(dataConsumer.paused).toBe(false);
}, 2000);

test('dataConsumer.resume() does not emit "resume" if DataProducer is paused', async () => {
	const dataConsumer = await ctx.webRtcTransport2!.consumeData({
		dataProducerId: ctx.sctpDataProducer!.id,
	});
	const onObserverResume = jest.fn();

	dataConsumer.observer.on('resume', onObserverResume);

	await dataConsumer.pause();

	const dataProducerPausePromise = enhancedOnce<DataConsumerEvents>(
		dataConsumer,
		'dataproducerpause'
	);

	await ctx.sctpDataProducer!.pause();
	await dataProducerPausePromise;

	// The DataProducer is still paused, so the DataConsumer does not start
	// sending.
	await dataConsumer.resume();

	expect(dataConsumer.paused).toBe(false);
	expect(dataConsumer.dataProducerPaused).toBe(true);
	expect(onObserverResume).toHaveBeenCalledTimes(0);

	const dataProducerResumePromise = enhancedOnce<DataConsumerEvents>(
		dataConsumer,
		'dataproducerresume'
	);

	await ctx.sctpDataProducer!.resume();
	await dataProducerResumePromise;

	expect(dataConsumer.dataProducerPaused).toBe(false);
	expect(onObserverResume).toHaveBeenCalledTimes(1);
}, 2000);

test('dataConsumer.close() succeeds', async () => {
	const onObserverClose = jest.fn();
	const dataConsumer = await ctx.webRtcTransport2!.consumeData({
		dataProducerId: ctx.sctpDataProducer!.id,
	});

	dataConsumer.observer.once('close', onObserverClose);
	dataConsumer.close();

	expect(onObserverClose).toHaveBeenCalledTimes(1);
	expect(dataConsumer.closed).toBe(true);

	await expect(dataConsumer.dump()).rejects.toThrow(NotFoundError);

	const dump = await ctx.router!.dump();

	expect(dump.mapDataProducerIdDataConsumerIds).toEqual(
		expect.arrayContaining([{ key: ctx.sctpDataProducer!.id, values: [] }])
	);

	expect(dump.mapDataConsumerIdDataProducerId).toEqual([]);

	await expect(ctx.webRtcTransport2!.dump()).resolves.toMatchObject({
		id: ctx.webRtcTransport2!.id,
		dataProducerIds: [],
		dataConsumerIds: [],
	});
}, 2000);

test('Consumer methods reject if closed', async () => {
	const dataConsumer = await ctx.webRtcTransport2!.consumeData({
		dataProducerId: ctx.sctpDataProducer!.id,
	});

	dataConsumer.close();

	await expect(dataConsumer.dump()).rejects.toThrow(NotFoundError);

	await expect(dataConsumer.getStats()).rejects.toThrow(NotFoundError);
}, 2000);

test('DataConsumer emits "dataproducerclose" if DataProducer is closed', async () => {
	const dataConsumer = await ctx.webRtcTransport2!.consumeData({
		dataProducerId: ctx.sctpDataProducer!.id,
	});
	const onObserverClose = jest.fn();

	dataConsumer.observer.once('close', onObserverClose);

	const promise = enhancedOnce<DataConsumerEvents>(
		dataConsumer,
		'dataproducerclose'
	);

	ctx.sctpDataProducer!.close();
	await promise;

	expect(onObserverClose).toHaveBeenCalledTimes(1);
	expect(dataConsumer.closed).toBe(true);

	await expect(dataConsumer.dump()).rejects.toThrow(NotFoundError);
}, 2000);

test('DataConsumer emits "transportclose" if Transport is closed', async () => {
	const dataConsumer = await ctx.webRtcTransport2!.consumeData({
		dataProducerId: ctx.sctpDataProducer!.id,
	});
	const onObserverClose = jest.fn();

	dataConsumer.observer.once('close', onObserverClose);

	const promise = enhancedOnce<DataConsumerEvents>(
		dataConsumer,
		'transportclose'
	);

	ctx.webRtcTransport2!.close();
	await promise;

	expect(onObserverClose).toHaveBeenCalledTimes(1);
	expect(dataConsumer.closed).toBe(true);

	await expect(dataConsumer.dump()).rejects.toThrow(NotFoundError);

	await expect(ctx.router!.dump()).resolves.toMatchObject({
		mapDataProducerIdDataConsumerIds: {},
		mapDataConsumerIdDataProducerId: {},
	});
}, 2000);
