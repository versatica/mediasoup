import * as mediasoup from '../';
import { UnsupportedError } from '../errors';
import * as ortc from '../ortc';

test('generateRouterRtpCapabilities() succeeds', () => {
	const mediaCodecs: mediasoup.types.RouterRtpCodecCapability[] = [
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
			preferredPayloadType: 125, // Let's force it.
			clockRate: 90000,
		},
		{
			kind: 'video',
			mimeType: 'video/H264',
			clockRate: 90000,
			parameters: {
				'level-asymmetry-allowed': 1,
				'profile-level-id': '42e01f',
				foo: 'bar',
			},
			rtcpFeedback: [], // Will be ignored.
		},
	];

	const rtpCapabilities = ortc.generateRouterRtpCapabilities(mediaCodecs);

	expect(rtpCapabilities.codecs?.length).toBe(5);

	// opus.
	expect(rtpCapabilities.codecs?.[0]).toEqual({
		kind: 'audio',
		mimeType: 'audio/opus',
		preferredPayloadType: 100, // 100 is the first available dynamic PT.
		clockRate: 48000,
		channels: 2,
		parameters: {
			useinbandfec: 1,
			foo: 'bar',
		},
		rtcpFeedback: [
			{ type: 'nack', parameter: '' },
			{ type: 'transport-cc', parameter: '' },
		],
	});

	// VP8.
	expect(rtpCapabilities.codecs?.[1]).toEqual({
		kind: 'video',
		mimeType: 'video/VP8',
		preferredPayloadType: 125,
		clockRate: 90000,
		parameters: {},
		rtcpFeedback: [
			{ type: 'nack', parameter: '' },
			{ type: 'nack', parameter: 'pli' },
			{ type: 'ccm', parameter: 'fir' },
			{ type: 'goog-remb', parameter: '' },
			{ type: 'transport-cc', parameter: '' },
		],
	});

	// VP8 RTX.
	expect(rtpCapabilities.codecs?.[2]).toEqual({
		kind: 'video',
		mimeType: 'video/rtx',
		preferredPayloadType: 101, // 101 is the second available dynamic PT.
		clockRate: 90000,
		parameters: {
			apt: 125,
		},
		rtcpFeedback: [],
	});

	// H264.
	expect(rtpCapabilities.codecs?.[3]).toEqual({
		kind: 'video',
		mimeType: 'video/H264',
		preferredPayloadType: 102, // 102 is the third available dynamic PT.
		clockRate: 90000,
		parameters: {
			// Since packetization-mode param was not included in the H264 codec
			// and it's default value is 0, it's not added by ortc file.
			// 'packetization-mode'      : 0,
			'level-asymmetry-allowed': 1,
			'profile-level-id': '42e01f',
			foo: 'bar',
		},
		rtcpFeedback: [
			{ type: 'nack', parameter: '' },
			{ type: 'nack', parameter: 'pli' },
			{ type: 'ccm', parameter: 'fir' },
			{ type: 'goog-remb', parameter: '' },
			{ type: 'transport-cc', parameter: '' },
		],
	});

	// H264 RTX.
	expect(rtpCapabilities.codecs?.[4]).toEqual({
		kind: 'video',
		mimeType: 'video/rtx',
		preferredPayloadType: 103,
		clockRate: 90000,
		parameters: {
			apt: 102,
		},
		rtcpFeedback: [],
	});
});

test('generateRouterRtpCapabilities() with unsupported codecs throws UnsupportedError', () => {
	let mediaCodecs: mediasoup.types.RouterRtpCodecCapability[];

	mediaCodecs = [
		{
			kind: 'audio',
			mimeType: 'audio/chicken',
			clockRate: 8000,
			channels: 4,
		},
	];

	expect(() => ortc.generateRouterRtpCapabilities(mediaCodecs)).toThrow(
		UnsupportedError
	);

	mediaCodecs = [
		{
			kind: 'audio',
			mimeType: 'audio/opus',
			clockRate: 48000,
			channels: 1,
		},
	];

	expect(() => ortc.generateRouterRtpCapabilities(mediaCodecs)).toThrow(
		UnsupportedError
	);
});

test('generateRouterRtpCapabilities() with too many codecs throws', () => {
	const mediaCodecs: mediasoup.types.RouterRtpCodecCapability[] = [];

	for (let i = 0; i < 100; ++i) {
		mediaCodecs.push({
			kind: 'audio',
			mimeType: 'audio/opus',
			clockRate: 48000,
			channels: 2,
		});
	}

	expect(() => ortc.generateRouterRtpCapabilities(mediaCodecs)).toThrow();
});

test('getProducerRtpParametersMapping(), getConsumableRtpParameters(), getConsumerRtpParameters() and getPipeConsumerRtpParameters() succeed', () => {
	const mediaCodecs: mediasoup.types.RouterRtpCodecCapability[] = [
		{
			kind: 'audio',
			mimeType: 'audio/opus',
			clockRate: 48000,
			channels: 2,
		},
		{
			kind: 'video',
			mimeType: 'video/H264',
			clockRate: 90000,
			parameters: {
				'level-asymmetry-allowed': 1,
				'packetization-mode': 1,
				'profile-level-id': '4d0032',
				bar: 'lalala',
			},
		},
	];

	const routerRtpCapabilities = ortc.generateRouterRtpCapabilities(mediaCodecs);

	const rtpParameters: mediasoup.types.RtpParameters = {
		codecs: [
			{
				mimeType: 'video/H264',
				payloadType: 111,
				clockRate: 90000,
				parameters: {
					foo: 1234,
					'packetization-mode': 1,
					'profile-level-id': '4d0032',
				},
				rtcpFeedback: [
					{ type: 'nack', parameter: '' },
					{ type: 'nack', parameter: 'pli' },
					{ type: 'goog-remb', parameter: '' },
				],
			},
			{
				mimeType: 'video/rtx',
				payloadType: 112,
				clockRate: 90000,
				parameters: {
					apt: 111,
				},
				rtcpFeedback: [],
			},
		],
		headerExtensions: [
			{
				uri: 'urn:ietf:params:rtp-hdrext:sdes:mid',
				id: 1,
			},
			{
				uri: 'urn:3gpp:video-orientation',
				id: 2,
			},
		],
		encodings: [
			{
				ssrc: 11111111,
				rtx: { ssrc: 11111112 },
				maxBitrate: 111111,
				scalabilityMode: 'L1T3',
			},
			{
				ssrc: 21111111,
				rtx: { ssrc: 21111112 },
				maxBitrate: 222222,
				scalabilityMode: 'L1T3',
			},
			{
				rid: 'high',
				maxBitrate: 333333,
				scalabilityMode: 'L1T3',
			},
		],
		rtcp: {
			cname: 'qwerty1234',
		},
	};

	const rtpMapping = ortc.getProducerRtpParametersMapping(
		rtpParameters,
		routerRtpCapabilities
	);

	expect(rtpMapping.codecs).toEqual([
		{ payloadType: 111, mappedPayloadType: 101 },
		{ payloadType: 112, mappedPayloadType: 102 },
	]);

	expect(rtpMapping.encodings[0]!.ssrc).toBe(11111111);
	expect(rtpMapping.encodings[0]!.rid).toBeUndefined();
	expect(typeof rtpMapping.encodings[0]!.mappedSsrc).toBe('number');
	expect(rtpMapping.encodings[1]!.ssrc).toBe(21111111);
	expect(rtpMapping.encodings[1]!.rid).toBeUndefined();
	expect(typeof rtpMapping.encodings[1]!.mappedSsrc).toBe('number');
	expect(rtpMapping.encodings[2]!.ssrc).toBeUndefined();
	expect(rtpMapping.encodings[2]!.rid).toBe('high');
	expect(typeof rtpMapping.encodings[2]!.mappedSsrc).toBe('number');

	const consumableRtpParameters = ortc.getConsumableRtpParameters(
		'video',
		rtpParameters,
		routerRtpCapabilities,
		rtpMapping
	);

	expect(consumableRtpParameters.codecs[0]!.mimeType).toBe('video/H264');
	expect(consumableRtpParameters.codecs[0]!.payloadType).toBe(101);
	expect(consumableRtpParameters.codecs[0]!.clockRate).toBe(90000);
	expect(consumableRtpParameters.codecs[0]!.parameters).toEqual({
		foo: 1234,
		'packetization-mode': 1,
		'profile-level-id': '4d0032',
	});

	expect(consumableRtpParameters.codecs[1]!.mimeType).toBe('video/rtx');
	expect(consumableRtpParameters.codecs[1]!.payloadType).toBe(102);
	expect(consumableRtpParameters.codecs[1]!.clockRate).toBe(90000);
	expect(consumableRtpParameters.codecs[1]!.parameters).toEqual({ apt: 101 });

	expect(consumableRtpParameters.encodings?.[0]).toEqual({
		ssrc: rtpMapping.encodings[0]!.mappedSsrc,
		maxBitrate: 111111,
		scalabilityMode: 'L1T3',
	});
	expect(consumableRtpParameters.encodings?.[1]).toEqual({
		ssrc: rtpMapping.encodings[1]!.mappedSsrc,
		maxBitrate: 222222,
		scalabilityMode: 'L1T3',
	});
	expect(consumableRtpParameters.encodings?.[2]).toEqual({
		ssrc: rtpMapping.encodings[2]!.mappedSsrc,
		maxBitrate: 333333,
		scalabilityMode: 'L1T3',
	});

	expect(consumableRtpParameters.rtcp).toEqual({
		cname: rtpParameters.rtcp?.cname,
		reducedSize: true,
	});

	const remoteRtpCapabilities: mediasoup.types.RtpCapabilities = {
		codecs: [
			{
				kind: 'audio',
				mimeType: 'audio/opus',
				preferredPayloadType: 100,
				clockRate: 48000,
				channels: 2,
				parameters: {},
				rtcpFeedback: [],
			},
			{
				kind: 'video',
				mimeType: 'video/H264',
				preferredPayloadType: 101,
				clockRate: 90000,
				parameters: {
					'packetization-mode': 1,
					'profile-level-id': '4d0032',
					baz: 'LOLOLO',
				},
				rtcpFeedback: [
					{ type: 'nack', parameter: '' },
					{ type: 'nack', parameter: 'pli' },
					{ type: 'foo', parameter: 'FOO' },
				],
			},
			{
				kind: 'video',
				mimeType: 'video/rtx',
				preferredPayloadType: 102,
				clockRate: 90000,
				parameters: {
					apt: 101,
				},
				rtcpFeedback: [],
			},
		],
		headerExtensions: [
			{
				kind: 'audio',
				uri: 'urn:ietf:params:rtp-hdrext:sdes:mid',
				preferredId: 1,
				preferredEncrypt: false,
				direction: 'sendrecv',
			},
			{
				kind: 'video',
				uri: 'urn:ietf:params:rtp-hdrext:sdes:mid',
				preferredId: 1,
				preferredEncrypt: false,
				direction: 'sendrecv',
			},
			{
				kind: 'video',
				uri: 'urn:ietf:params:rtp-hdrext:sdes:rtp-stream-id',
				preferredId: 2,
				preferredEncrypt: false,
				direction: 'sendrecv',
			},
			{
				kind: 'audio',
				uri: 'urn:ietf:params:rtp-hdrext:ssrc-audio-level',
				preferredId: 6,
				preferredEncrypt: false,
				direction: 'sendrecv',
			},
			{
				kind: 'video',
				uri: 'urn:3gpp:video-orientation',
				preferredId: 8,
				preferredEncrypt: false,
				direction: 'sendrecv',
			},
		],
	};

	const { rtpParameters: consumerRtpParameters } =
		ortc.getConsumerRtpParameters({
			consumableRtpParameters,
			source: { capabilities: remoteRtpCapabilities },
			pipe: false,
			enableMid: true,
			enableRtx: true,
			enableBwe: true,
		});

	expect(consumerRtpParameters.codecs.length).toEqual(2);
	expect(consumerRtpParameters.codecs[0]).toEqual({
		mimeType: 'video/H264',
		payloadType: 101,
		clockRate: 90000,
		parameters: {
			foo: 1234,
			'packetization-mode': 1,
			'profile-level-id': '4d0032',
		},
		rtcpFeedback: [
			{ type: 'nack', parameter: '' },
			{ type: 'nack', parameter: 'pli' },
			{ type: 'foo', parameter: 'FOO' },
		],
	});
	expect(consumerRtpParameters.codecs[1]).toEqual({
		mimeType: 'video/rtx',
		payloadType: 102,
		clockRate: 90000,
		parameters: {
			apt: 101,
		},
		rtcpFeedback: [],
	});

	expect(consumerRtpParameters.encodings!.length).toBe(1);
	expect(typeof consumerRtpParameters.encodings![0]!.ssrc).toBe('number');
	expect(typeof consumerRtpParameters.encodings![0]!.rtx).toBe('object');
	expect(typeof consumerRtpParameters.encodings![0]!.rtx?.ssrc).toBe('number');
	expect(consumerRtpParameters.encodings![0]!.scalabilityMode).toBe('L3T3');
	expect(consumerRtpParameters.encodings![0]!.maxBitrate).toBe(333333);

	expect(consumerRtpParameters.headerExtensions).toEqual([
		{
			uri: 'urn:ietf:params:rtp-hdrext:sdes:mid',
			id: 1,
			encrypt: false,
			parameters: {},
		},
		{
			uri: 'urn:3gpp:video-orientation',
			id: 8,
			encrypt: false,
			parameters: {},
		},
	]);

	expect(consumerRtpParameters.rtcp).toEqual({
		cname: rtpParameters.rtcp?.cname,
		reducedSize: true,
	});

	const pipeConsumerRtpParameters = ortc.getPipeConsumerRtpParameters({
		consumableRtpParameters,
		enableRtx: false,
	});

	expect(pipeConsumerRtpParameters.codecs.length).toEqual(1);
	expect(pipeConsumerRtpParameters.codecs[0]).toEqual({
		mimeType: 'video/H264',
		payloadType: 101,
		clockRate: 90000,
		parameters: {
			foo: 1234,
			'packetization-mode': 1,
			'profile-level-id': '4d0032',
		},
		rtcpFeedback: [
			{ type: 'nack', parameter: 'pli' },
			{ type: 'ccm', parameter: 'fir' },
		],
	});

	expect(pipeConsumerRtpParameters.encodings!.length).toBe(3);
	expect(typeof pipeConsumerRtpParameters.encodings![0]!.ssrc).toBe('number');
	expect(pipeConsumerRtpParameters.encodings![0]!.rtx).toBeUndefined();
	expect(typeof pipeConsumerRtpParameters.encodings![0]!.maxBitrate).toBe(
		'number'
	);
	expect(pipeConsumerRtpParameters.encodings![0]!.scalabilityMode).toBe('L1T3');
	expect(typeof pipeConsumerRtpParameters.encodings![1]!.ssrc).toBe('number');
	expect(pipeConsumerRtpParameters.encodings![1]!.rtx).toBeUndefined();
	expect(typeof pipeConsumerRtpParameters.encodings![1]!.maxBitrate).toBe(
		'number'
	);
	expect(pipeConsumerRtpParameters.encodings![1]!.scalabilityMode).toBe('L1T3');
	expect(typeof pipeConsumerRtpParameters.encodings![2]!.ssrc).toBe('number');
	expect(pipeConsumerRtpParameters.encodings![2]!.rtx).toBeUndefined();
	expect(typeof pipeConsumerRtpParameters.encodings![2]!.maxBitrate).toBe(
		'number'
	);
	expect(pipeConsumerRtpParameters.encodings![2]!.scalabilityMode).toBe('L1T3');

	// The Dependency-Descriptor header extension is not added since this Producer
	// did not negotiate it, so there is none to forward.
	expect(pipeConsumerRtpParameters.headerExtensions).toEqual([
		{
			uri: 'urn:3gpp:video-orientation',
			id: 8,
			encrypt: false,
			parameters: {},
		},
		{
			uri: 'http://www.webrtc.org/experiments/rtp-hdrext/playout-delay',
			id: 10,
			encrypt: false,
			parameters: {},
		},
		{
			uri: 'urn:mediasoup:params:rtp-hdrext:packet-id',
			id: 11,
			encrypt: false,
			parameters: {},
		},
	]);

	expect(pipeConsumerRtpParameters.rtcp).toEqual({
		cname: rtpParameters.rtcp?.cname,
		reducedSize: true,
	});
});

test('getProducerRtpParametersMapping() writes the selected H264 profile-level-id into the Producer codec', () => {
	const mediaCodecs: mediasoup.types.RouterRtpCodecCapability[] = [
		{
			kind: 'video',
			mimeType: 'video/H264',
			clockRate: 90000,
			parameters: {
				'level-asymmetry-allowed': 1,
				'packetization-mode': 1,
				// Constrained Baseline, level 3.1.
				'profile-level-id': '42e01f',
			},
		},
	];

	const routerRtpCapabilities = ortc.generateRouterRtpCapabilities(mediaCodecs);

	const rtpParameters: mediasoup.types.RtpParameters = {
		codecs: [
			{
				mimeType: 'video/H264',
				payloadType: 111,
				clockRate: 90000,
				parameters: {
					'packetization-mode': 1,
					// Constrained Baseline, level 5.2.
					'profile-level-id': '42e034',
				},
			},
		],
		headerExtensions: [],
		encodings: [{ ssrc: 11111111 }],
		rtcp: {
			cname: 'qwerty1234',
		},
	};

	const rtpMapping = ortc.getProducerRtpParametersMapping(
		rtpParameters,
		routerRtpCapabilities
	);

	// Level asymmetry is not allowed by both codecs, so the lower level is
	// selected.
	expect(rtpParameters.codecs[0]!.parameters).toEqual({
		'packetization-mode': 1,
		'profile-level-id': '42e01f',
	});

	const consumableRtpParameters = ortc.getConsumableRtpParameters(
		'video',
		rtpParameters,
		routerRtpCapabilities,
		rtpMapping
	);

	expect(consumableRtpParameters.codecs[0]!.parameters).toEqual({
		'packetization-mode': 1,
		'profile-level-id': '42e01f',
	});
});

test('getProducerRtpParametersMapping() with incompatible params throws UnsupportedError', () => {
	const mediaCodecs: mediasoup.types.RouterRtpCodecCapability[] = [
		{
			kind: 'audio',
			mimeType: 'audio/opus',
			clockRate: 48000,
			channels: 2,
		},
		{
			kind: 'video',
			mimeType: 'video/H264',
			clockRate: 90000,
			parameters: {
				'packetization-mode': 1,
				'profile-level-id': '640032',
			},
		},
	];

	const routerRtpCapabilities = ortc.generateRouterRtpCapabilities(mediaCodecs);

	const rtpParameters = {
		codecs: [
			{
				mimeType: 'video/VP8',
				payloadType: 120,
				clockRate: 90000,
				rtcpFeedback: [
					{ type: 'nack', parameter: '' },
					{ type: 'nack', parameter: 'fir' },
				],
			},
		],
		headerExtensions: [],
		encodings: [{ ssrc: 11111111 }],
		rtcp: {
			cname: 'qwerty1234',
		},
	};

	expect(() =>
		ortc.getProducerRtpParametersMapping(rtpParameters, routerRtpCapabilities)
	).toThrow(UnsupportedError);
});

test('getProducerRtpParametersMapping() with RTX apt pointing to a non media codec throws', () => {
	const mediaCodecs: mediasoup.types.RouterRtpCodecCapability[] = [
		{
			kind: 'video',
			mimeType: 'video/VP8',
			clockRate: 90000,
		},
	];

	const routerRtpCapabilities = ortc.generateRouterRtpCapabilities(mediaCodecs);

	// The apt parameter of the RTX codec is its own payload type, which is not a
	// media codec.
	const rtpParameters = {
		codecs: [
			{
				mimeType: 'video/VP8',
				payloadType: 111,
				clockRate: 90000,
			},
			{
				mimeType: 'video/rtx',
				payloadType: 112,
				clockRate: 90000,
				parameters: { apt: 112 },
			},
		],
		headerExtensions: [],
		encodings: [{ ssrc: 11111111 }],
		rtcp: {
			cname: 'qwerty1234',
		},
	};

	expect(() =>
		ortc.getProducerRtpParametersMapping(rtpParameters, routerRtpCapabilities)
	).toThrow(TypeError);
});

describe('getConsumerRtpParameters() with RtpParameters override', () => {
	const makeConsumable = (): mediasoup.types.RtpParameters => ({
		codecs: [
			{
				mimeType: 'video/H264',
				payloadType: 101,
				clockRate: 90000,
				parameters: {
					'packetization-mode': 1,
					'profile-level-id': '4d0032',
				},
				rtcpFeedback: [
					{ type: 'nack', parameter: '' },
					{ type: 'nack', parameter: 'pli' },
				],
			},
			{
				mimeType: 'video/rtx',
				payloadType: 102,
				clockRate: 90000,
				parameters: { apt: 101 },
				rtcpFeedback: [],
			},
		],
		headerExtensions: [
			{
				uri: 'urn:ietf:params:rtp-hdrext:sdes:mid',
				id: 1,
				encrypt: false,
				parameters: {},
			},
			{
				uri: 'http://www.ietf.org/id/draft-holmer-rmcat-transport-wide-cc-extensions-01',
				id: 5,
				encrypt: false,
				parameters: {},
			},
		],
		encodings: [
			{
				ssrc: 10000001,
				maxBitrate: 500000,
				scalabilityMode: 'L1T3',
			},
		],
		rtcp: { cname: 'cname1234', reducedSize: true },
	});

	test('succeeds with happy path and produces a mapping', () => {
		const consumable = makeConsumable();
		const override: mediasoup.types.RtpParameters = {
			codecs: [
				{
					mimeType: 'video/H264',
					payloadType: 97,
					clockRate: 90000,
					parameters: {
						'packetization-mode': 1,
						'profile-level-id': '4d0032',
					},
					rtcpFeedback: [],
				},
				{
					mimeType: 'video/rtx',
					payloadType: 98,
					clockRate: 90000,
					parameters: { apt: 97 },
					rtcpFeedback: [],
				},
			],
			headerExtensions: [
				{
					uri: 'urn:ietf:params:rtp-hdrext:sdes:mid',
					id: 3,
					encrypt: false,
					parameters: {},
				},
				{
					uri: 'http://www.ietf.org/id/draft-holmer-rmcat-transport-wide-cc-extensions-01',
					id: 7,
					encrypt: false,
					parameters: {},
				},
			],
		};

		const { rtpParameters, consumerRtpMapping: mapping } =
			ortc.getConsumerRtpParameters({
				consumableRtpParameters: consumable,
				source: { parameters: override },
				pipe: false,
				enableMid: true,
				enableRtx: true,
				enableBwe: true,
			});

		expect(rtpParameters.codecs.length).toBe(2);
		expect(rtpParameters.codecs[0]!.payloadType).toBe(97);
		expect(rtpParameters.codecs[1]!.payloadType).toBe(98);

		expect(rtpParameters.rtcp).toEqual({
			cname: 'cname1234',
			reducedSize: true,
		});

		expect(mapping).toBeDefined();

		expect(mapping!.codecs).toEqual(
			expect.arrayContaining([
				{ producerPayloadType: 101, consumerPayloadType: 97 },
				{ producerPayloadType: 102, consumerPayloadType: 98 },
			])
		);

		expect(mapping!.headerExtensions).toEqual([
			{ producerExtId: 1, consumerExtId: 3 },
			{ producerExtId: 5, consumerExtId: 7 },
		]);
	});

	test('pairs RTX by the mapped media PT when the codec groups are reordered', () => {
		const consumable = makeConsumable();

		consumable.codecs.push(
			{ mimeType: 'video/VP8', payloadType: 103, clockRate: 90000 },
			{
				mimeType: 'video/rtx',
				payloadType: 104,
				clockRate: 90000,
				parameters: { apt: 103 },
			}
		);

		const override = {
			codecs: [
				{ ...consumable.codecs[2]!, payloadType: 110 },
				{
					...consumable.codecs[3]!,
					payloadType: 111,
					parameters: { apt: 110 },
				},
				{ ...consumable.codecs[0]!, payloadType: 112 },
				{
					...consumable.codecs[1]!,
					payloadType: 113,
					parameters: { apt: 112 },
				},
			],
		};
		const original = structuredClone(override);
		const { consumerRtpMapping } = ortc.getConsumerRtpParameters({
			consumableRtpParameters: consumable,
			source: { parameters: override },
			pipe: false,
			enableMid: true,
			enableRtx: true,
			enableBwe: false,
		});

		expect(override).toStrictEqual(original);
		expect(consumerRtpMapping!.codecs).toEqual([
			{ producerPayloadType: 103, consumerPayloadType: 110 },
			{ producerPayloadType: 104, consumerPayloadType: 111 },
			{ producerPayloadType: 101, consumerPayloadType: 112 },
			{ producerPayloadType: 102, consumerPayloadType: 113 },
		]);
	});

	test('omits unpaired RTX and disabled BWE extensions from both negotiation results', () => {
		const consumable = makeConsumable();
		const override = makeConsumable();

		consumable.codecs.pop();
		const { rtpParameters, consumerRtpMapping } = ortc.getConsumerRtpParameters(
			{
				consumableRtpParameters: consumable,
				source: { parameters: override },
				pipe: false,
				enableMid: true,
				enableRtx: true,
				enableBwe: false,
			}
		);

		expect(rtpParameters.codecs).toHaveLength(1);
		expect(rtpParameters.encodings![0]!.rtx).toBeUndefined();
		expect(rtpParameters.headerExtensions).toEqual([
			override.headerExtensions![0],
		]);
		expect(consumerRtpMapping).toEqual({
			codecs: [{ producerPayloadType: 101, consumerPayloadType: 101 }],
			headerExtensions: [{ producerExtId: 1, consumerExtId: 1 }],
		});
	});

	test('auto-generates SSRCs regardless of caller-provided encodings', () => {
		const consumable = makeConsumable();
		const override: mediasoup.types.RtpParameters = {
			codecs: [
				{
					mimeType: 'video/H264',
					payloadType: 97,
					clockRate: 90000,
					parameters: {
						'packetization-mode': 1,
						'profile-level-id': '4d0032',
					},
					rtcpFeedback: [],
				},
				{
					mimeType: 'video/rtx',
					payloadType: 98,
					clockRate: 90000,
					parameters: { apt: 97 },
					rtcpFeedback: [],
				},
			],
			headerExtensions: [
				{
					uri: 'urn:ietf:params:rtp-hdrext:sdes:mid',
					id: 3,
					encrypt: false,
					parameters: {},
				},
			],
		};

		const { rtpParameters } = ortc.getConsumerRtpParameters({
			consumableRtpParameters: consumable,
			source: { parameters: override },
			pipe: false,
			enableMid: true,
			enableRtx: true,
			enableBwe: true,
		});

		expect(rtpParameters.encodings).toBeDefined();
		expect(rtpParameters.encodings!.length).toBe(1);
		expect(typeof rtpParameters.encodings![0]!.ssrc).toBe('number');
		expect(typeof rtpParameters.encodings![0]!.rtx?.ssrc).toBe('number');
	});

	test('rtcp.cname from caller is preserved when provided', () => {
		const consumable = makeConsumable();
		const override: mediasoup.types.RtpParameters = {
			codecs: [
				{
					mimeType: 'video/H264',
					payloadType: 97,
					clockRate: 90000,
					parameters: {
						'packetization-mode': 1,
						'profile-level-id': '4d0032',
					},
					rtcpFeedback: [],
				},
			],
			headerExtensions: [],
			rtcp: { cname: 'custom-cname' },
		};

		const { rtpParameters } = ortc.getConsumerRtpParameters({
			consumableRtpParameters: consumable,
			source: { parameters: override },
			pipe: false,
			enableMid: true,
			enableRtx: false,
			enableBwe: true,
		});

		expect(rtpParameters.rtcp?.cname).toBe('custom-cname');
	});

	test('throws when no codec has a consumable counterpart', () => {
		const consumable = makeConsumable();
		const override: mediasoup.types.RtpParameters = {
			codecs: [
				{
					mimeType: 'video/VP8',
					payloadType: 97,
					clockRate: 90000,
					parameters: {},
					rtcpFeedback: [],
				},
			],
			headerExtensions: [],
		};

		expect(() =>
			ortc.getConsumerRtpParameters({
				consumableRtpParameters: consumable,
				source: { parameters: override },
				pipe: false,
				enableMid: true,
				enableRtx: true,
				enableBwe: true,
			})
		).toThrow(UnsupportedError);
	});

	test('drops RTX codec when its apt points to no consumer-side codec', () => {
		const consumable = makeConsumable();
		const override: mediasoup.types.RtpParameters = {
			codecs: [
				{
					mimeType: 'video/H264',
					payloadType: 97,
					clockRate: 90000,
					parameters: {
						'packetization-mode': 1,
						'profile-level-id': '4d0032',
					},
					rtcpFeedback: [],
				},
				{
					mimeType: 'video/rtx',
					payloadType: 98,
					clockRate: 90000,
					parameters: { apt: 123 },
					rtcpFeedback: [],
				},
			],
			headerExtensions: [],
		};

		const { rtpParameters } = ortc.getConsumerRtpParameters({
			consumableRtpParameters: consumable,
			source: { parameters: override },
			pipe: false,
			enableMid: true,
			enableRtx: true,
			enableBwe: true,
		});

		expect(rtpParameters.codecs.length).toBe(1);
		expect(rtpParameters.codecs[0]!.payloadType).toBe(97);
	});

	test('drops unknown header extension URIs from the final rtpParameters', () => {
		const consumable = makeConsumable();
		const override: mediasoup.types.RtpParameters = {
			codecs: [
				{
					mimeType: 'video/H264',
					payloadType: 97,
					clockRate: 90000,
					parameters: {
						'packetization-mode': 1,
						'profile-level-id': '4d0032',
					},
					rtcpFeedback: [],
				},
			],
			headerExtensions: [
				{
					uri: 'urn:ietf:params:rtp-hdrext:sdes:mid',
					id: 3,
					encrypt: false,
					parameters: {},
				},
				{
					uri: 'urn:3gpp:video-orientation',
					id: 2,
					encrypt: false,
					parameters: {},
				},
			],
		};

		const { rtpParameters } = ortc.getConsumerRtpParameters({
			consumableRtpParameters: consumable,
			source: { parameters: override },
			pipe: false,
			enableMid: true,
			enableRtx: false,
			enableBwe: true,
		});

		expect(rtpParameters.headerExtensions!.length).toBe(1);
		expect(rtpParameters.headerExtensions![0]!.uri).toBe(
			'urn:ietf:params:rtp-hdrext:sdes:mid'
		);
	});

	test('keeps all matching header extensions (no early break)', () => {
		const consumable = makeConsumable();
		const override: mediasoup.types.RtpParameters = {
			codecs: [
				{
					mimeType: 'video/H264',
					payloadType: 97,
					clockRate: 90000,
					parameters: {
						'packetization-mode': 1,
						'profile-level-id': '4d0032',
					},
					rtcpFeedback: [],
				},
			],
			headerExtensions: [
				{
					uri: 'urn:ietf:params:rtp-hdrext:sdes:mid',
					id: 3,
					encrypt: false,
					parameters: {},
				},
				{
					uri: 'http://www.ietf.org/id/draft-holmer-rmcat-transport-wide-cc-extensions-01',
					id: 7,
					encrypt: false,
					parameters: {},
				},
			],
		};

		const { rtpParameters } = ortc.getConsumerRtpParameters({
			consumableRtpParameters: consumable,
			source: { parameters: override },
			pipe: false,
			enableMid: true,
			enableRtx: false,
			enableBwe: true,
		});

		expect(rtpParameters.headerExtensions!.length).toBe(2);
	});

	test('enableRtx=false strips RTX from the caller-provided codec list', () => {
		const consumable = makeConsumable();
		const override: mediasoup.types.RtpParameters = {
			codecs: [
				{
					mimeType: 'video/H264',
					payloadType: 97,
					clockRate: 90000,
					parameters: {
						'packetization-mode': 1,
						'profile-level-id': '4d0032',
					},
					rtcpFeedback: [],
				},
				{
					mimeType: 'video/rtx',
					payloadType: 98,
					clockRate: 90000,
					parameters: { apt: 97 },
					rtcpFeedback: [],
				},
			],
			headerExtensions: [],
		};

		const { rtpParameters } = ortc.getConsumerRtpParameters({
			consumableRtpParameters: consumable,
			source: { parameters: override },
			pipe: false,
			enableMid: true,
			enableRtx: false,
			enableBwe: true,
		});

		expect(rtpParameters.codecs.length).toBe(1);
		expect(rtpParameters.codecs[0]!.payloadType).toBe(97);
		expect(rtpParameters.encodings?.[0]?.rtx).toBeUndefined();
	});
});

test('validateAndNormalizeRtpParameters() and validateAndNormalizeRtpCapabilities() with an integer parameter that does not fit in 32 bits throw TypeError', () => {
	const createRtpParameters = (
		codecValue: number,
		extValue: number
	): mediasoup.types.RtpParameters => ({
		codecs: [
			{
				mimeType: 'video/VP8',
				payloadType: 101,
				clockRate: 90000,
				parameters: { foo: codecValue },
			},
		],
		headerExtensions: [
			{
				uri: 'urn:ietf:params:rtp-hdrext:sdes:mid',
				id: 1,
				parameters: { bar: extValue },
			},
		],
		encodings: [{ ssrc: 11111111 }],
		rtcp: {
			cname: 'qwerty1234',
		},
	});

	const createRtpCapabilities = (
		codecValue: number
	): mediasoup.types.RtpCapabilities => ({
		codecs: [
			{
				kind: 'video',
				mimeType: 'video/VP8',
				preferredPayloadType: 101,
				clockRate: 90000,
				parameters: { foo: codecValue },
			},
		],
	});

	// The highest and the lowest values that fit in 32 bits are valid.
	expect(() =>
		ortc.validateAndNormalizeRtpParameters(
			createRtpParameters(2 ** 31 - 1, -(2 ** 31))
		)
	).not.toThrow();

	expect(() =>
		ortc.validateAndNormalizeRtpCapabilities(createRtpCapabilities(2 ** 31 - 1))
	).not.toThrow();

	// In a codec parameter.
	expect(() =>
		ortc.validateAndNormalizeRtpParameters(createRtpParameters(2 ** 31, 0))
	).toThrow(TypeError);

	// In a header extension parameter.
	expect(() =>
		ortc.validateAndNormalizeRtpParameters(
			createRtpParameters(0, -(2 ** 31) - 1)
		)
	).toThrow(TypeError);

	// In a codec capability parameter.
	expect(() =>
		ortc.validateAndNormalizeRtpCapabilities(createRtpCapabilities(2 ** 31))
	).toThrow(TypeError);
});
