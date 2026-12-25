import * as fs from 'node:fs';
import * as path from 'node:path';
import * as mediasoup from '../';
import { enhancedOnce } from '../enhancedEvents';
import type { WorkerEvents } from '../types';

const PKG = JSON.parse(
	fs.readFileSync(path.join(__dirname, '..', '..', '..', 'package.json'), {
		encoding: 'utf-8',
	})
);

const { version, getSupportedRtpCapabilities } = mediasoup;

test('mediasoup.version matches version field in package.json', () => {
	expect(version).toBe(PKG.version);
});

test('mediasoup.setLoggerEventListeners() succeeds', async () => {
	const onDebug = jest.fn();

	mediasoup.setLogEventListeners({
		ondebug: onDebug,
		onwarn: undefined,
		onerror: undefined,
	});

	const worker = await mediasoup.createWorker();

	worker.close();

	expect(onDebug).toHaveBeenCalled();

	if (worker.subprocessClosed === false) {
		await enhancedOnce<WorkerEvents>(worker, 'subprocessclose');
	}
}, 2000);

test('mediasoup.getSupportedRtpCapabilities() returns the mediasoup RTP capabilities', () => {
	const rtpCapabilities = getSupportedRtpCapabilities();

	expect(typeof rtpCapabilities).toBe('object');

	// Mangle retrieved codecs to check that, if called again,
	// getSupportedRtpCapabilities() returns a cloned object.
	// @ts-expect-error --- Testing purposes.
	rtpCapabilities.codecs = 'bar';

	const rtpCapabilities2 = getSupportedRtpCapabilities();

	expect(rtpCapabilities2).not.toEqual(rtpCapabilities);
});
