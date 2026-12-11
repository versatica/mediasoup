import * as h264 from 'h264-profile-level-id';
import { supportedRtpCapabilities } from './supportedRtpCapabilities';
import { parseScalabilityMode } from './scalabilityModesUtils';
import type {
	RtpCapabilities,
	RouterRtpCapabilities,
	MediaKind,
	RtpCodecCapability,
	RouterRtpCodecCapability,
	RtpHeaderExtension,
	RtpParameters,
	RtpCodecParameters,
	RtcpFeedback,
	RtpEncodingParameters,
	RtpHeaderExtensionParameters,
	RtcpParameters,
} from './rtpParametersTypes';
import type { SctpStreamParameters } from './sctpParametersTypes';
import * as utils from './utils';
import { UnsupportedError } from './errors';
import type * as flatbuffers from 'flatbuffers';
import * as FbsRtpParameters from './fbs/rtp-parameters';

export type RtpCodecsEncodingsMapping = {
	codecs: {
		payloadType: number;
		mappedPayloadType: number;
	}[];
	encodings: {
		ssrc?: number;
		rid?: string;
		mappedSsrc: number;
	}[];
};

/**
 * Per-Consumer egress mapping between the Router's canonical (consumable) RTP
 * space and the wire-level RTP space declared by the caller via
 * `ConsumerOptions.rtpParameters`.
 *
 * The worker uses this mapping to rewrite outgoing RTP packet payload types
 * and header-extension ids in place.
 */
export type ConsumerRtpMapping = {
	codecs: {
		producerPayloadType: number;
		consumerPayloadType: number;
	}[];
	headerExtensions: {
		producerExtId: number;
		consumerExtId: number;
	}[];
};

const DynamicPayloadTypes = [
	100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114,
	115, 116, 117, 118, 119, 120, 121, 122, 123, 124, 125, 126, 127, 96, 97, 98,
	99,
];

/**
 * Validates RtpCapabilities. It may modify given data by adding missing
 * fields with default values.
 * It throws if invalid.
 */
export function validateAndNormalizeRtpCapabilities(
	caps: RtpCapabilities | RouterRtpCapabilities
): void {
	if (typeof caps !== 'object') {
		throw new TypeError('caps is not an object');
	}

	// codecs is optional. If unset, fill with an empty array.
	if (caps.codecs && !Array.isArray(caps.codecs)) {
		throw new TypeError('caps.codecs is not an array');
	} else if (!caps.codecs) {
		caps.codecs = [];
	}

	for (const codec of caps.codecs) {
		validateAndNormalizeRtpCodecCapability(codec);
	}

	// headerExtensions is optional. If unset, fill with an empty array.
	if (caps.headerExtensions && !Array.isArray(caps.headerExtensions)) {
		throw new TypeError('caps.headerExtensions is not an array');
	} else if (!caps.headerExtensions) {
		caps.headerExtensions = [];
	}

	for (const ext of caps.headerExtensions) {
		validateAndNormalizeRtpHeaderExtension(ext);
	}
}

/**
 * Validates RtpParameters. It may modify given data by adding missing
 * fields with default values.
 * It throws if invalid.
 */
export function validateAndNormalizeRtpParameters(params: RtpParameters): void {
	if (typeof params !== 'object') {
		throw new TypeError('params is not an object');
	}

	// mid is optional.
	if (params.mid && typeof params.mid !== 'string') {
		throw new TypeError('params.mid is not a string');
	}

	// codecs is mandatory.
	if (!Array.isArray(params.codecs)) {
		throw new TypeError('missing params.codecs');
	}

	for (const codec of params.codecs) {
		validateAndNormalizeRtpCodecParameters(codec);
	}

	// headerExtensions is optional. If unset, fill with an empty array.
	if (params.headerExtensions && !Array.isArray(params.headerExtensions)) {
		throw new TypeError('params.headerExtensions is not an array');
	} else if (!params.headerExtensions) {
		params.headerExtensions = [];
	}

	for (const ext of params.headerExtensions) {
		validateAndNormalizeRtpHeaderExtensionParameters(ext);
	}

	// encodings is optional. If unset, fill with an empty array.
	if (params.encodings && !Array.isArray(params.encodings)) {
		throw new TypeError('params.encodings is not an array');
	} else if (!params.encodings) {
		params.encodings = [];
	}

	for (const encoding of params.encodings) {
		validateAndNormalizeRtpEncodingParameters(encoding);
	}

	// rtcp is optional. If unset, fill with an empty object.
	if (params.rtcp && typeof params.rtcp !== 'object') {
		throw new TypeError('params.rtcp is not an object');
	} else if (!params.rtcp) {
		params.rtcp = {};
	}

	// msid is optional.
	if (params.msid && typeof params.msid !== 'string') {
		throw new TypeError('params.msid is not a string');
	}

	validateAndNormalizeRtcpParameters(params.rtcp);
}

/**
 * Validates SctpStreamParameters. It may modify given data by adding missing
 * fields with default values.
 * It throws if invalid.
 */
export function validateAndNormalizeSctpStreamParameters(
	params: SctpStreamParameters
): void {
	if (typeof params !== 'object') {
		throw new TypeError('params is not an object');
	}

	// streamId is mandatory.
	if (typeof params.streamId !== 'number') {
		throw new TypeError('missing params.streamId');
	}

	// ordered is optional.
	let orderedGiven = false;

	if (typeof params.ordered === 'boolean') {
		orderedGiven = true;
	} else {
		params.ordered = true;
	}

	// maxPacketLifeTime is optional.
	if (
		params.maxPacketLifeTime !== undefined &&
		typeof params.maxPacketLifeTime !== 'number'
	) {
		throw new TypeError('invalid params.maxPacketLifeTime');
	}

	// maxRetransmits is optional.
	if (
		params.maxRetransmits !== undefined &&
		typeof params.maxRetransmits !== 'number'
	) {
		throw new TypeError('invalid params.maxRetransmits');
	}

	if (
		params.maxPacketLifeTime !== undefined &&
		params.maxRetransmits !== undefined
	) {
		throw new TypeError(
			'cannot provide both maxPacketLifeTime and maxRetransmits'
		);
	}

	if (
		orderedGiven &&
		params.ordered &&
		(params.maxPacketLifeTime !== undefined ||
			params.maxRetransmits !== undefined)
	) {
		throw new TypeError(
			'cannot be ordered with maxPacketLifeTime or maxRetransmits'
		);
	} else if (
		!orderedGiven &&
		(params.maxPacketLifeTime !== undefined ||
			params.maxRetransmits !== undefined)
	) {
		params.ordered = false;
	}
}

/**
 * Generate RTP capabilities for the Router based on the given media codecs and
 * mediasoup supported RTP capabilities.
 */
export function generateRouterRtpCapabilities(
	mediaCodecs: RouterRtpCodecCapability[] = []
): RtpCapabilities {
	// Normalize supported RTP capabilities.
	validateAndNormalizeRtpCapabilities(supportedRtpCapabilities);

	if (!Array.isArray(mediaCodecs)) {
		throw new TypeError('mediaCodecs must be an Array');
	}

	const clonedSupportedRtpCapabilities = utils.clone<RouterRtpCapabilities>(
		supportedRtpCapabilities
	);
	const dynamicPayloadTypes = utils.clone<number[]>(DynamicPayloadTypes);
	const caps: RtpCapabilities = {
		codecs: [],
		headerExtensions: clonedSupportedRtpCapabilities.headerExtensions,
	};

	for (const mediaCodec of mediaCodecs) {
		// This may throw.
		validateAndNormalizeRtpCodecCapability(mediaCodec);

		const matchedSupportedCodec = clonedSupportedRtpCapabilities.codecs!.find(
			supportedCodec =>
				matchCodecs(mediaCodec, supportedCodec, { strict: false })
		);

		if (!matchedSupportedCodec) {
			throw new UnsupportedError(
				`media codec not supported [mimeType:${mediaCodec.mimeType}]`
			);
		}

		// Clone the supported codec.
		const codec = utils.clone<RouterRtpCodecCapability>(matchedSupportedCodec);

		// If the given media codec has preferredPayloadType, keep it.
		if (typeof mediaCodec.preferredPayloadType === 'number') {
			codec.preferredPayloadType = mediaCodec.preferredPayloadType;

			// Also remove the pt from the list of available dynamic values.
			const idx = dynamicPayloadTypes.indexOf(codec.preferredPayloadType);

			if (idx > -1) {
				dynamicPayloadTypes.splice(idx, 1);
			}
		}
		// Otherwise if the supported codec has preferredPayloadType, use it.
		else if (typeof codec.preferredPayloadType === 'number') {
			// No need to remove it from the list since it's not a dynamic value.
		}
		// Otherwise choose a dynamic one.
		else {
			// Take the first available pt and remove it from the list.
			const pt = dynamicPayloadTypes.shift();

			if (!pt) {
				throw new Error('cannot allocate more dynamic codec payload types');
			}

			codec.preferredPayloadType = pt;
		}

		// Ensure there is not duplicated preferredPayloadType values.
		if (
			caps.codecs!.some(
				c => c.preferredPayloadType === codec.preferredPayloadType
			)
		) {
			throw new TypeError('duplicated codec.preferredPayloadType');
		}

		// Merge the media codec parameters.
		codec.parameters = { ...codec.parameters, ...mediaCodec.parameters };

		// Append to the codec list.
		caps.codecs!.push(codec as RtpCodecCapability);

		// Add a RTX video codec if video.
		if (codec.kind === 'video') {
			// Take the first available pt and remove it from the list.
			const pt = dynamicPayloadTypes.shift();

			if (!pt) {
				throw new Error('cannot allocate more dynamic codec payload types');
			}

			const rtxCodec: RtpCodecCapability = {
				kind: codec.kind,
				mimeType: `${codec.kind}/rtx`,
				preferredPayloadType: pt,
				clockRate: codec.clockRate,
				parameters: {
					apt: codec.preferredPayloadType,
				},
				rtcpFeedback: [],
			};

			// Append to the codec list.
			caps.codecs!.push(rtxCodec);
		}
	}

	return caps;
}

/**
 * Get a mapping of codec payloads and encodings of the given Producer RTP
 * parameters as values expected by the Router.
 *
 * It may throw if invalid or non supported RTP parameters are given.
 */
export function getProducerRtpParametersMapping(
	params: RtpParameters,
	caps: RtpCapabilities
): RtpCodecsEncodingsMapping {
	const rtpMapping: RtpCodecsEncodingsMapping = {
		codecs: [],
		encodings: [],
	};

	// Match parameters media codecs to capabilities media codecs.
	const codecToCapCodec: Map<RtpCodecParameters, RtpCodecCapability> =
		new Map();

	for (const codec of params.codecs) {
		if (isRtxCodec(codec)) {
			continue;
		}

		// Search for the same media codec in capabilities.
		const matchedCapCodec = caps.codecs!.find(capCodec =>
			matchCodecs(codec, capCodec, { strict: true, modify: true })
		);

		if (!matchedCapCodec) {
			throw new UnsupportedError(
				`unsupported codec [mimeType:${codec.mimeType}, payloadType:${codec.payloadType}]`
			);
		}

		codecToCapCodec.set(codec, matchedCapCodec);
	}

	// Match parameters RTX codecs to capabilities RTX codecs.
	for (const codec of params.codecs) {
		if (!isRtxCodec(codec)) {
			continue;
		}

		// Search for the associated media codec.
		const associatedMediaCodec = params.codecs.find(
			mediaCodec =>
				!isRtxCodec(mediaCodec) &&
				mediaCodec.payloadType === codec.parameters!['apt']
		);

		if (!associatedMediaCodec) {
			throw new TypeError(
				`missing media codec found for RTX PT ${codec.payloadType}`
			);
		}

		const capMediaCodec = codecToCapCodec.get(associatedMediaCodec);

		// Ensure that the capabilities media codec has a RTX codec.
		const associatedCapRtxCodec = caps.codecs!.find(
			capCodec =>
				isRtxCodec(capCodec) &&
				capCodec.parameters!['apt'] === capMediaCodec!.preferredPayloadType
		);

		if (!associatedCapRtxCodec) {
			throw new UnsupportedError(
				`no RTX codec for capability codec PT ${
					capMediaCodec!.preferredPayloadType
				}`
			);
		}

		codecToCapCodec.set(codec, associatedCapRtxCodec);
	}

	// Generate codecs mapping.
	for (const [codec, capCodec] of codecToCapCodec) {
		rtpMapping.codecs.push({
			payloadType: codec.payloadType,
			mappedPayloadType: capCodec.preferredPayloadType,
		});
	}

	// Generate encodings mapping.
	let mappedSsrc = utils.generateRandomNumber();

	for (const encoding of params.encodings!) {
		const mappedEncoding = {
			ssrc: encoding.ssrc,
			rid: encoding.rid,
			mappedSsrc: mappedSsrc++,
		};

		rtpMapping.encodings.push(mappedEncoding);
	}

	return rtpMapping;
}

/**
 * Generate RTP parameters to be internally used by Consumers given the RTP
 * parameters of a Producer and the RTP capabilities of the Router.
 */
export function getConsumableRtpParameters(
	kind: string,
	params: RtpParameters,
	caps: RtpCapabilities,
	rtpMapping: RtpCodecsEncodingsMapping
): RtpParameters {
	const consumableParams: RtpParameters = {
		codecs: [],
		headerExtensions: [],
		encodings: [],
		rtcp: {},
		msid: undefined,
	};

	for (const codec of params.codecs) {
		if (isRtxCodec(codec)) {
			continue;
		}

		const consumableCodecPt = rtpMapping.codecs.find(
			entry => entry.payloadType === codec.payloadType
		)!.mappedPayloadType;

		const matchedCapCodec = caps.codecs!.find(
			capCodec => capCodec.preferredPayloadType === consumableCodecPt
		)!;

		const consumableCodec: RtpCodecParameters = {
			mimeType: matchedCapCodec.mimeType,
			payloadType: matchedCapCodec.preferredPayloadType,
			clockRate: matchedCapCodec.clockRate,
			channels: matchedCapCodec.channels,
			parameters: codec.parameters, // Keep the Producer codec parameters.
			rtcpFeedback: matchedCapCodec.rtcpFeedback,
		};

		consumableParams.codecs.push(consumableCodec);

		const consumableCapRtxCodec = caps.codecs!.find(
			capRtxCodec =>
				isRtxCodec(capRtxCodec) &&
				capRtxCodec.parameters!['apt'] === consumableCodec.payloadType
		);

		if (consumableCapRtxCodec) {
			const consumableRtxCodec: RtpCodecParameters = {
				mimeType: consumableCapRtxCodec.mimeType,
				payloadType: consumableCapRtxCodec.preferredPayloadType,
				clockRate: consumableCapRtxCodec.clockRate,
				parameters: consumableCapRtxCodec.parameters,
				rtcpFeedback: consumableCapRtxCodec.rtcpFeedback,
			};

			consumableParams.codecs.push(consumableRtxCodec);
		}
	}

	for (const capExt of caps.headerExtensions!) {
		// Just take RTP header extension that can be used in Consumers.
		if (
			capExt.kind !== kind ||
			(capExt.direction !== 'sendrecv' && capExt.direction !== 'sendonly')
		) {
			continue;
		}

		// 'abs-capture-time' RTP extension is just proxied from the packets of this
		// Producer, so don't announce it to Consumers unless this Producer negotiated
		// it. Otherwise a Producer created out of a pipe Consumer would announce it
		// and the worker would wait forever for an extension that is never going to
		// arrive.
		if (
			capExt.uri ===
				'http://www.webrtc.org/experiments/rtp-hdrext/abs-capture-time' &&
			!params.headerExtensions!.some(ext => ext.uri === capExt.uri)
		) {
			continue;
		}

		// The Dependency Descriptor RTP extension given to a Consumer is written out
		// of the one in the packets of this Producer, so don't announce it to
		// Consumers unless this Producer negotiated it. Otherwise a Consumer would
		// negotiate an extension that is never going to arrive, and it would wrap its
		// frame ids at the 16 bits of the Dependency Descriptor rather than at the 15
		// of the VP9 picture ids it is actually given.
		if (
			capExt.uri ===
				'https://aomediacodec.github.io/av1-rtp-spec/#dependency-descriptor-rtp-header-extension' &&
			!params.headerExtensions!.some(ext => ext.uri === capExt.uri)
		) {
			continue;
		}

		const consumableExt = {
			uri: capExt.uri,
			id: capExt.preferredId,
			encrypt: capExt.preferredEncrypt,
			parameters: {},
		};

		consumableParams.headerExtensions!.push(consumableExt);
	}

	// Clone Producer encodings since we'll mangle them.
	const consumableEncodings =
		utils.clone<RtpEncodingParameters[] | undefined>(params.encodings) ?? [];

	for (let i = 0; i < consumableEncodings.length; ++i) {
		const consumableEncoding = consumableEncodings[i]!;
		const { mappedSsrc } = rtpMapping.encodings[i]!;

		// Remove useless fields.
		delete consumableEncoding.rid;
		delete consumableEncoding.rtx;
		delete consumableEncoding.codecPayloadType;

		// Set the mapped ssrc.
		consumableEncoding.ssrc = mappedSsrc;

		consumableParams.encodings!.push(consumableEncoding);
	}

	consumableParams.rtcp = {
		cname: params.rtcp!.cname,
		reducedSize: true,
	};

	consumableParams.msid = params.msid;

	return consumableParams;
}

/**
 * Check whether the given RTP capabilities can consume the given Producer.
 */
export function canConsume(
	consumableParams: RtpParameters,
	caps: RtpCapabilities
): boolean {
	// This may throw.
	validateAndNormalizeRtpCapabilities(caps);

	const matchingCodecs: RtpCodecParameters[] = [];

	for (const codec of consumableParams.codecs) {
		const matchedCapCodec = caps.codecs!.find(capCodec =>
			matchCodecs(capCodec, codec, { strict: true })
		);

		if (!matchedCapCodec) {
			continue;
		}

		matchingCodecs.push(codec);
	}

	// Ensure there is at least one media codec.
	if (matchingCodecs.length === 0 || isRtxCodec(matchingCodecs[0]!)) {
		return false;
	}

	return true;
}

/**
 * Generate RTP parameters for a specific Consumer.
 *
 * It reduces encodings to just one and takes into account given RTP
 * capabilities to reduce codecs, codecs' RTCP feedback and header extensions,
 * and also enables or disables RTX.
 */
export function getConsumerRtpParameters({
	consumableRtpParameters,
	remoteRtpCapabilities,
	pipe,
	enableRtx,
	enableBwe,
}: {
	consumableRtpParameters: RtpParameters;
	// Can be either RtpCapabilities (default path, derived from the remote
	// endpoint's capabilities) or RtpParameters (override path, where the
	// caller explicitly dictates the on-wire PT / header-extension ids).
	remoteRtpCapabilities: RtpCapabilities | RtpParameters;
	pipe: boolean;
	enableRtx: boolean;
	enableBwe: boolean;
}): RtpParameters {
	const isOverride = isRtpParameters(remoteRtpCapabilities);

	let consumerParams: RtpParameters;
	let consumableCodecs: RtpCodecParameters[];
	let remoteCodecs: RtpCodecParameters[];
	let remoteHeaderExtensions: RtpHeaderExtensionParameters[];
	// Decides whether a given header extension from `remoteHeaderExtensions`
	// should make it into the final consumerParams.headerExtensions. Differs
	// between the RtpCapabilities and RtpParameters branches.
	let matchConsumerExt: (ext: RtpHeaderExtensionParameters) => boolean;

	if (!isOverride) {
		const caps = remoteRtpCapabilities;

		for (const capCodec of caps.codecs ?? []) {
			validateAndNormalizeRtpCodecCapability(capCodec);
		}

		consumerParams = {
			codecs: [],
			headerExtensions: [],
			encodings: [],
			rtcp: consumableRtpParameters.rtcp,
			msid: consumableRtpParameters.msid,
		};
		// Iterate producer-side consumable codecs; the caller's capabilities
		// are used as the codec-match table so that its rtcpFeedback makes it
		// into the final consumerParams.
		remoteCodecs =
			utils.clone<RtpCodecParameters[] | undefined>(
				consumableRtpParameters.codecs
			) ?? [];
		consumableCodecs = (caps.codecs ?? []).map(c => ({
			mimeType: c.mimeType,
			payloadType: c.preferredPayloadType,
			clockRate: c.clockRate,
			channels: c.channels,
			parameters: c.parameters ?? {},
			rtcpFeedback: c.rtcpFeedback ?? [],
		}));
		remoteHeaderExtensions = consumableRtpParameters.headerExtensions ?? [];
		// Keep the producer-side extension only when the remote capability
		// advertises the same URI AND `preferredId`.
		matchConsumerExt = ext =>
			(caps.headerExtensions ?? []).some(
				capExt => capExt.preferredId === ext.id && capExt.uri === ext.uri
			);
	} else {
		const override = remoteRtpCapabilities;

		// validateAndNormalizeRtpParameters dereferences params.rtcp. Fall back
		// to the producer-side consumable values for rtcp / msid the caller
		// did not provide so that validation has a valid view.
		const rtcp = override.rtcp ?? consumableRtpParameters.rtcp;
		const msid = override.msid ?? consumableRtpParameters.msid;
		const toValidate: RtpParameters = { ...override, rtcp };

		try {
			validateAndNormalizeRtpParameters(toValidate);
		} catch (err) {
			throw new TypeError(
				`invalid consumer.rtpParameters: ${
					err instanceof Error ? err.message : String(err)
				}`,
				{ cause: err }
			);
		}

		consumerParams = {
			mid: override.mid,
			codecs: [],
			headerExtensions: [],
			encodings: [],
			rtcp,
			msid,
		};
		// Consumable is still the Router-canonical view used for structural
		// matching; we iterate the caller's override (which dictates wire PTs
		// and extension ids).
		consumableCodecs =
			utils.clone<RtpCodecParameters[] | undefined>(
				consumableRtpParameters.codecs
			) ?? [];
		remoteCodecs =
			utils.clone<RtpCodecParameters[] | undefined>(override.codecs) ?? [];
		remoteHeaderExtensions = override.headerExtensions ?? [];
		// The caller explicitly declares wire-level ext ids that may differ
		// from the Router's canonical ones, so we only check URI presence in
		// the producer-side consumable set. The worker rewrites the producer
		// ext-id to the caller-declared one using ConsumerRtpMapping.
		matchConsumerExt = ext =>
			(consumableRtpParameters.headerExtensions ?? []).some(
				cExt => cExt.uri === ext.uri
			);
	}

	for (const codec of remoteCodecs) {
		if (!enableRtx && isRtxCodec(codec)) {
			continue;
		}

		const matchedCodec = consumableCodecs.find(cc =>
			matchCodecs(cc, codec, { strict: true })
		);

		if (!matchedCodec) {
			continue;
		}

		// Pick the caller-advertised rtcpFeedback list so that the final
		// Consumer rtpParameters stay compliant with RFC 4585 §4.2.2
		// (answer rtcpFeedback must be a subset of the offer):
		//   - Capabilities path: matchedCodec came from caps (caller side).
		//   - Parameters  path:  codec       came from override (caller side).
		const feedbackSource = isOverride ? codec : matchedCodec;

		codec.rtcpFeedback = (feedbackSource.rtcpFeedback ?? []).filter(
			fb => enableRtx || fb.type !== 'nack' || fb.parameter
		);

		consumerParams.codecs.push(codec);
	}

	let rtxSupported = false;

	// Sanitize the matched codec list by removing useless RTX codecs (whose
	// `apt` does not point to any remaining media codec).
	for (let idx = consumerParams.codecs.length - 1; idx >= 0; --idx) {
		const codec = consumerParams.codecs[idx]!;

		if (isRtxCodec(codec)) {
			const associatedMediaCodec = consumerParams.codecs.find(
				mediaCodec => mediaCodec.payloadType === codec.parameters!['apt']
			);

			if (associatedMediaCodec) {
				rtxSupported = true;
			} else {
				consumerParams.codecs.splice(idx, 1);
			}
		}
	}

	if (
		consumerParams.codecs.length === 0 ||
		isRtxCodec(consumerParams.codecs[0]!)
	) {
		throw new UnsupportedError('no compatible media codecs');
	}

	for (const ext of remoteHeaderExtensions) {
		if (matchConsumerExt(ext)) {
			consumerParams.headerExtensions!.push(ext);
		}
	}

	// A transport that doesn't run bandwidth estimation must not negotiate it.
	// Dropping its header extensions is enough, since the RTCP feedback below is
	// reduced out of them.
	if (!enableBwe) {
		consumerParams.headerExtensions = consumerParams.headerExtensions?.filter(
			ext =>
				ext.uri !==
					'http://www.webrtc.org/experiments/rtp-hdrext/abs-send-time' &&
				ext.uri !==
					'http://www.ietf.org/id/draft-holmer-rmcat-transport-wide-cc-extensions-01'
		);
	}

	// Reduce codecs' RTCP feedback. Use Transport-CC if available, REMB otherwise.
	if (
		consumerParams.headerExtensions!.some(
			ext =>
				ext.uri ===
				'http://www.ietf.org/id/draft-holmer-rmcat-transport-wide-cc-extensions-01'
		)
	) {
		for (const codec of consumerParams.codecs) {
			codec.rtcpFeedback = codec.rtcpFeedback!.filter(
				fb => fb.type !== 'goog-remb'
			);
		}
	} else if (
		consumerParams.headerExtensions!.some(
			ext =>
				ext.uri === 'http://www.webrtc.org/experiments/rtp-hdrext/abs-send-time'
		)
	) {
		for (const codec of consumerParams.codecs) {
			codec.rtcpFeedback = codec.rtcpFeedback!.filter(
				fb => fb.type !== 'transport-cc'
			);
		}
	} else {
		for (const codec of consumerParams.codecs) {
			codec.rtcpFeedback = codec.rtcpFeedback!.filter(
				fb => fb.type !== 'transport-cc' && fb.type !== 'goog-remb'
			);
		}
	}

	if (pipe) {
		const consumableEncodings =
			utils.clone<RtpEncodingParameters[] | undefined>(
				consumableRtpParameters.encodings
			) ?? [];
		const baseSsrc = utils.generateRandomNumber();
		const baseRtxSsrc = utils.generateRandomNumber();

		for (let i = 0; i < consumableEncodings.length; ++i) {
			const encoding = consumableEncodings[i]!;

			encoding.ssrc = baseSsrc + i;

			if (rtxSupported) {
				encoding.rtx = { ssrc: baseRtxSsrc + i };
			} else {
				delete encoding.rtx;
			}

			consumerParams.encodings!.push(encoding);
		}
	} else {
		const consumerEncoding: RtpEncodingParameters = {
			ssrc: utils.generateRandomNumber(),
		};

		if (rtxSupported) {
			consumerEncoding.rtx = { ssrc: consumerEncoding.ssrc! + 1 };
		}

		const encodingWithScalabilityMode = (
			consumableRtpParameters.encodings ?? []
		).find(encoding => encoding.scalabilityMode);

		let scalabilityMode = encodingWithScalabilityMode
			? encodingWithScalabilityMode.scalabilityMode
			: undefined;

		if ((consumableRtpParameters.encodings ?? []).length > 1) {
			const { temporalLayers } = parseScalabilityMode(scalabilityMode);

			scalabilityMode = `L${
				consumableRtpParameters.encodings!.length
			}T${temporalLayers}`;
		}

		if (scalabilityMode) {
			consumerEncoding.scalabilityMode = scalabilityMode;
		}

		const maxEncodingMaxBitrate = (
			consumableRtpParameters.encodings ?? []
		).reduce(
			(maxBitrate, encoding) =>
				encoding.maxBitrate && encoding.maxBitrate > maxBitrate
					? encoding.maxBitrate
					: maxBitrate,
			0
		);

		if (maxEncodingMaxBitrate) {
			consumerEncoding.maxBitrate = maxEncodingMaxBitrate;
		}

		consumerParams.encodings!.push(consumerEncoding);
	}

	return consumerParams;
}

// Heuristic to discriminate the two input shapes of
// `getConsumerRtpParameters.remoteRtpCapabilities`: RtpCodecParameters has a
// required `payloadType`, RtpCodecCapability has `preferredPayloadType`
// instead. We fall back to checking for `encodings` / `rtcp` / `msid` / `mid`
// if the codec list is empty so the empty-override edge case still lands on
// the `RtpParameters` branch.
function isRtpParameters(
	value: RtpCapabilities | RtpParameters
): value is RtpParameters {
	const firstCodec = value.codecs?.[0];

	if (firstCodec) {
		return (firstCodec as RtpCodecParameters).payloadType !== undefined;
	}

	const asParams = value as RtpParameters;

	return (
		Array.isArray(asParams.encodings) ||
		asParams.rtcp !== undefined ||
		asParams.msid !== undefined ||
		asParams.mid !== undefined
	);
}

/**
 * Generate RTP parameters for a pipe Consumer.
 *
 * It keeps all original consumable encodings and removes support for BWE. If
 * enableRtx is false, it also removes RTX and NACK support.
 */
export function getPipeConsumerRtpParameters({
	consumableRtpParameters,
	enableRtx,
}: {
	consumableRtpParameters: RtpParameters;
	enableRtx: boolean;
}): RtpParameters {
	const consumerParams: RtpParameters = {
		codecs: [],
		headerExtensions: [],
		encodings: [],
		rtcp: consumableRtpParameters.rtcp,
		msid: consumableRtpParameters.msid,
	};

	const consumableCodecs =
		utils.clone<RtpCodecParameters[] | undefined>(
			consumableRtpParameters.codecs
		) ?? [];

	for (const codec of consumableCodecs) {
		if (!enableRtx && isRtxCodec(codec)) {
			continue;
		}

		// Drop the bandwidth estimation feedback, which a PipeTransport doesn't run,
		// and the generic NACK when there is no RTX to retransmit with.
		codec.rtcpFeedback = codec.rtcpFeedback!.filter(
			fb =>
				fb.type !== 'goog-remb' &&
				fb.type !== 'transport-cc' &&
				(enableRtx || fb.type !== 'nack' || Boolean(fb.parameter))
		);

		consumerParams.codecs.push(codec);
	}

	// Reduce RTP extensions by disabling transport MID and BWE related ones.
	consumerParams.headerExtensions =
		consumableRtpParameters.headerExtensions!.filter(
			ext =>
				ext.uri !== 'urn:ietf:params:rtp-hdrext:sdes:mid' &&
				ext.uri !==
					'http://www.webrtc.org/experiments/rtp-hdrext/abs-send-time' &&
				ext.uri !==
					'http://www.ietf.org/id/draft-holmer-rmcat-transport-wide-cc-extensions-01'
		);

	const consumableEncodings =
		utils.clone<RtpEncodingParameters[] | undefined>(
			consumableRtpParameters.encodings
		) ?? [];
	const baseSsrc = utils.generateRandomNumber();
	const baseRtxSsrc = utils.generateRandomNumber();

	for (let i = 0; i < consumableEncodings.length; ++i) {
		const encoding = consumableEncodings[i]!;

		encoding.ssrc = baseSsrc + i;

		if (enableRtx) {
			encoding.rtx = { ssrc: baseRtxSsrc + i };
		} else {
			delete encoding.rtx;
		}

		consumerParams.encodings!.push(encoding);
	}

	return consumerParams;
}

/**
 * Remove from the given RTP parameters everything related to bandwidth
 * estimation, which a transport that doesn't run it must not negotiate.
 *
 * It mutates the given RTP parameters, so the caller must not pass the ones the
 * application gave.
 */
export function disableBweInRtpParameters(rtpParameters: RtpParameters): void {
	rtpParameters.headerExtensions = rtpParameters.headerExtensions?.filter(
		ext =>
			ext.uri !==
				'http://www.webrtc.org/experiments/rtp-hdrext/abs-send-time' &&
			ext.uri !==
				'http://www.ietf.org/id/draft-holmer-rmcat-transport-wide-cc-extensions-01'
	);

	for (const codec of rtpParameters.codecs) {
		codec.rtcpFeedback = codec.rtcpFeedback?.filter(
			fb => fb.type !== 'transport-cc' && fb.type !== 'goog-remb'
		);
	}
}

/**
 * Build a per-Consumer egress mapping between the Router's canonical
 * (consumable) RTP space and the wire-level RTP space dictated by the final
 * Consumer rtpParameters. The worker uses this mapping to rewrite outgoing
 * RTP packet payload types and header-extension ids in place.
 */
export function getConsumerRtpMapping(
	producerRtpParameters: RtpParameters,
	consumerRtpParameters: RtpParameters
): ConsumerRtpMapping {
	const mapping: ConsumerRtpMapping = {
		codecs: [],
		headerExtensions: [],
	};

	const consumerCodecPts: Set<number> = new Set();

	for (const codec of consumerRtpParameters.codecs) {
		consumerCodecPts.add(codec.payloadType);
	}

	const usedProducerCodecPts: Set<number> = new Set();
	const usedConsumerCodecPts: Set<number> = new Set();

	for (const consumerCodec of consumerRtpParameters.codecs) {
		for (const producerCodec of producerRtpParameters.codecs) {
			if (usedProducerCodecPts.has(producerCodec.payloadType)) {
				continue;
			}

			if (isRtxCodec(producerCodec) !== isRtxCodec(consumerCodec)) {
				continue;
			}

			if (!matchCodecs(producerCodec, consumerCodec, { strict: true })) {
				continue;
			}

			if (isRtxCodec(producerCodec)) {
				const apt = consumerCodec.parameters?.['apt'];

				if (typeof apt !== 'number' || !consumerCodecPts.has(apt)) {
					continue;
				}
			}

			if (usedConsumerCodecPts.has(consumerCodec.payloadType)) {
				throw new TypeError('duplicated consumerPayloadType in RTP mapping');
			}

			usedProducerCodecPts.add(producerCodec.payloadType);
			usedConsumerCodecPts.add(consumerCodec.payloadType);
			mapping.codecs.push({
				producerPayloadType: producerCodec.payloadType,
				consumerPayloadType: consumerCodec.payloadType,
			});
			break;
		}
	}

	const producerExtByUri: Map<string, number> = new Map();

	for (const ext of producerRtpParameters.headerExtensions ?? []) {
		producerExtByUri.set(ext.uri, ext.id);
	}

	const usedConsumerExtIds: Set<number> = new Set();

	for (const consumerExt of consumerRtpParameters.headerExtensions ?? []) {
		const producerExtId = producerExtByUri.get(consumerExt.uri);

		if (producerExtId !== undefined) {
			if (usedConsumerExtIds.has(consumerExt.id)) {
				throw new TypeError('duplicated consumerExtId in RTP mapping');
			}

			usedConsumerExtIds.add(consumerExt.id);
			mapping.headerExtensions.push({
				producerExtId,
				consumerExtId: consumerExt.id,
			});
		}
	}

	return mapping;
}

export function serializeConsumerRtpMapping(
	builder: flatbuffers.Builder,
	consumerRtpMapping: ConsumerRtpMapping
): number {
	const codecs: number[] = [];

	for (const m of consumerRtpMapping.codecs) {
		codecs.push(
			FbsRtpParameters.ConsumerCodecMapping.createConsumerCodecMapping(
				builder,
				m.producerPayloadType,
				m.consumerPayloadType
			)
		);
	}

	const codecsOffset = FbsRtpParameters.ConsumerRtpMapping.createCodecsVector(
		builder,
		codecs
	);

	const headerExtensions: number[] = [];

	for (const m of consumerRtpMapping.headerExtensions) {
		headerExtensions.push(
			FbsRtpParameters.ConsumerHeaderExtensionMapping.createConsumerHeaderExtensionMapping(
				builder,
				m.producerExtId,
				m.consumerExtId
			)
		);
	}

	const headerExtensionsOffset =
		FbsRtpParameters.ConsumerRtpMapping.createHeaderExtensionsVector(
			builder,
			headerExtensions
		);

	return FbsRtpParameters.ConsumerRtpMapping.createConsumerRtpMapping(
		builder,
		codecsOffset,
		headerExtensionsOffset
	);
}

function isRtxCodec(codec: RtpCodecCapability | RtpCodecParameters): boolean {
	return /.+\/rtx$/i.test(codec.mimeType);
}

function matchCodecs(
	aCodec: RtpCodecCapability | RouterRtpCodecCapability | RtpCodecParameters,
	bCodec: RtpCodecCapability | RouterRtpCodecCapability | RtpCodecParameters,
	{ strict = false, modify = false } = {}
): boolean {
	const aMimeType = aCodec.mimeType.toLowerCase();
	const bMimeType = bCodec.mimeType.toLowerCase();

	if (aMimeType !== bMimeType) {
		return false;
	}

	if (aCodec.clockRate !== bCodec.clockRate) {
		return false;
	}

	if (aCodec.channels !== bCodec.channels) {
		return false;
	}

	// Per codec special checks.
	switch (aMimeType) {
		case 'audio/multiopus': {
			const aNumStreams = aCodec.parameters!['num_streams'];
			const bNumStreams = bCodec.parameters!['num_streams'];

			if (aNumStreams !== bNumStreams) {
				return false;
			}

			const aCoupledStreams = aCodec.parameters!['coupled_streams'];
			const bCoupledStreams = bCodec.parameters!['coupled_streams'];

			if (aCoupledStreams !== bCoupledStreams) {
				return false;
			}

			break;
		}

		case 'video/h264': {
			if (strict) {
				const aPacketizationMode =
					aCodec.parameters!['packetization-mode'] || 0;
				const bPacketizationMode =
					bCodec.parameters!['packetization-mode'] || 0;

				if (aPacketizationMode !== bPacketizationMode) {
					return false;
				}

				if (!h264.isSameProfile(aCodec.parameters, bCodec.parameters)) {
					return false;
				}

				let selectedProfileLevelId;

				try {
					selectedProfileLevelId = h264.generateProfileLevelIdStringForAnswer(
						aCodec.parameters,
						bCodec.parameters
					);
				} catch (error) {
					return false;
				}

				if (modify) {
					if (selectedProfileLevelId) {
						aCodec.parameters!['profile-level-id'] = selectedProfileLevelId;
					} else {
						delete aCodec.parameters!['profile-level-id'];
					}
				}
			}

			break;
		}

		case 'video/vp9': {
			if (strict) {
				const aProfileId = aCodec.parameters!['profile-id'] || 0;
				const bProfileId = bCodec.parameters!['profile-id'] || 0;

				if (aProfileId !== bProfileId) {
					return false;
				}
			}

			break;
		}
	}

	return true;
}

/**
 * Validates RtpCodecCapability. It may modify given data by adding missing
 * fields with default values.
 * It throws if invalid.
 */
function validateAndNormalizeRtpCodecCapability(
	codec: RtpCodecCapability | RouterRtpCodecCapability
): void {
	const MimeTypeRegex = new RegExp('^(audio|video)/(.+)', 'i');

	if (typeof codec !== 'object') {
		throw new TypeError('codec is not an object');
	}

	// mimeType is mandatory.
	if (!codec.mimeType || typeof codec.mimeType !== 'string') {
		throw new TypeError('missing codec.mimeType');
	}

	const mimeTypeMatch = MimeTypeRegex.exec(codec.mimeType);

	if (!mimeTypeMatch) {
		throw new TypeError('invalid codec.mimeType');
	}

	// Just override kind with media component of mimeType.
	codec.kind = mimeTypeMatch[1]!.toLowerCase() as MediaKind;

	// preferredPayloadType is optional in RouterRtpCodecCapability.
	if (
		codec.preferredPayloadType &&
		typeof codec.preferredPayloadType !== 'number'
	) {
		throw new TypeError('invalid codec.preferredPayloadType');
	}

	// clockRate is mandatory.
	if (typeof codec.clockRate !== 'number') {
		throw new TypeError('missing codec.clockRate');
	}

	// channels is optional. If unset, set it to 1 (just if audio).
	if (codec.kind === 'audio') {
		if (typeof codec.channels !== 'number') {
			codec.channels = 1;
		}
	} else {
		delete codec.channels;
	}

	// parameters is optional. If unset, set it to an empty object.
	if (!codec.parameters || typeof codec.parameters !== 'object') {
		codec.parameters = {};
	}

	for (const key of Object.keys(codec.parameters)) {
		let value = codec.parameters[key];

		if (value === undefined) {
			codec.parameters[key] = '';
			value = '';
		}

		if (
			(typeof value !== 'string' && typeof value !== 'number') ||
			(Number.isInteger(value) && !utils.isSafeInt32(value))
		) {
			throw new TypeError(
				`invalid codec parameter [key:${key}, value:${value}]`
			);
		}

		// Specific parameters validation.
		if (key === 'apt') {
			if (typeof value !== 'number') {
				throw new TypeError('invalid codec apt parameter');
			}
		}
	}

	// rtcpFeedback is optional. If unset, set it to an empty array.
	if (!codec.rtcpFeedback || !Array.isArray(codec.rtcpFeedback)) {
		codec.rtcpFeedback = [];
	}

	for (const fb of codec.rtcpFeedback) {
		validateAndNormalizeRtcpFeedback(fb);
	}
}

/**
 * Validates RtcpFeedback. It may modify given data by adding missing
 * fields with default values.
 * It throws if invalid.
 */
function validateAndNormalizeRtcpFeedback(fb: RtcpFeedback): void {
	if (typeof fb !== 'object') {
		throw new TypeError('fb is not an object');
	}

	// type is mandatory.
	if (!fb.type || typeof fb.type !== 'string') {
		throw new TypeError('missing fb.type');
	}

	// parameter is optional. If unset set it to an empty string.
	if (!fb.parameter || typeof fb.parameter !== 'string') {
		fb.parameter = '';
	}
}

/**
 * Validates RtpHeaderExtension. It may modify given data by adding missing
 * fields with default values.
 * It throws if invalid.
 */
function validateAndNormalizeRtpHeaderExtension(ext: RtpHeaderExtension): void {
	if (typeof ext !== 'object') {
		throw new TypeError('ext is not an object');
	}

	if (ext.kind !== 'audio' && ext.kind !== 'video') {
		throw new TypeError('invalid ext.kind');
	}

	// uri is mandatory.
	if (!ext.uri || typeof ext.uri !== 'string') {
		throw new TypeError('missing ext.uri');
	}

	// preferredId is mandatory.
	if (typeof ext.preferredId !== 'number') {
		throw new TypeError('missing ext.preferredId');
	}

	// preferredEncrypt is optional. If unset set it to false.
	if (ext.preferredEncrypt && typeof ext.preferredEncrypt !== 'boolean') {
		throw new TypeError('invalid ext.preferredEncrypt');
	} else if (!ext.preferredEncrypt) {
		ext.preferredEncrypt = false;
	}

	// direction is optional. If unset set it to sendrecv.
	if (ext.direction && typeof ext.direction !== 'string') {
		throw new TypeError('invalid ext.direction');
	} else if (!ext.direction) {
		ext.direction = 'sendrecv';
	}
}

/**
 * Validates RtpCodecParameters. It may modify given data by adding missing
 * fields with default values.
 * It throws if invalid.
 */
function validateAndNormalizeRtpCodecParameters(
	codec: RtpCodecParameters
): void {
	const MimeTypeRegex = new RegExp('^(audio|video)/(.+)', 'i');

	if (typeof codec !== 'object') {
		throw new TypeError('codec is not an object');
	}

	// mimeType is mandatory.
	if (!codec.mimeType || typeof codec.mimeType !== 'string') {
		throw new TypeError('missing codec.mimeType');
	}

	const mimeTypeMatch = MimeTypeRegex.exec(codec.mimeType);

	if (!mimeTypeMatch) {
		throw new TypeError('invalid codec.mimeType');
	}

	// payloadType is mandatory.
	if (typeof codec.payloadType !== 'number') {
		throw new TypeError('missing codec.payloadType');
	}

	// clockRate is mandatory.
	if (typeof codec.clockRate !== 'number') {
		throw new TypeError('missing codec.clockRate');
	}

	const kind = mimeTypeMatch[1]!.toLowerCase() as MediaKind;

	// channels is optional. If unset, set it to 1 (just if audio).
	if (kind === 'audio') {
		if (typeof codec.channels !== 'number') {
			codec.channels = 1;
		}
	} else {
		delete codec.channels;
	}

	// parameters is optional. If unset, set it to an empty object.
	if (!codec.parameters || typeof codec.parameters !== 'object') {
		codec.parameters = {};
	}

	for (const key of Object.keys(codec.parameters)) {
		let value = codec.parameters[key];

		if (value === undefined) {
			codec.parameters[key] = '';
			value = '';
		}

		if (
			(typeof value !== 'string' && typeof value !== 'number') ||
			(Number.isInteger(value) && !utils.isSafeInt32(value))
		) {
			throw new TypeError(
				`invalid codec parameter [key:${key}, value:${value}]`
			);
		}

		// Specific parameters validation.
		if (key === 'apt') {
			if (typeof value !== 'number') {
				throw new TypeError('invalid codec apt parameter');
			}
		}
	}

	// rtcpFeedback is optional. If unset, set it to an empty array.
	if (!codec.rtcpFeedback || !Array.isArray(codec.rtcpFeedback)) {
		codec.rtcpFeedback = [];
	}

	for (const fb of codec.rtcpFeedback) {
		validateAndNormalizeRtcpFeedback(fb);
	}
}

/**
 * Validates RtpHeaderExtensionParameteters. It may modify given data by adding
 * missing fields with default values. It throws if invalid.
 */
function validateAndNormalizeRtpHeaderExtensionParameters(
	ext: RtpHeaderExtensionParameters
): void {
	if (typeof ext !== 'object') {
		throw new TypeError('ext is not an object');
	}

	// uri is mandatory.
	if (!ext.uri || typeof ext.uri !== 'string') {
		throw new TypeError('missing ext.uri');
	}

	// id is mandatory.
	if (typeof ext.id !== 'number') {
		throw new TypeError('missing ext.id');
	}

	// encrypt is optional. If unset set it to false.
	if (ext.encrypt && typeof ext.encrypt !== 'boolean') {
		throw new TypeError('invalid ext.encrypt');
	} else if (!ext.encrypt) {
		ext.encrypt = false;
	}

	// parameters is optional. If unset, set it to an empty object.
	if (!ext.parameters || typeof ext.parameters !== 'object') {
		ext.parameters = {};
	}

	for (const key of Object.keys(ext.parameters)) {
		let value = ext.parameters[key];

		if (value === undefined) {
			ext.parameters[key] = '';
			value = '';
		}

		if (
			(typeof value !== 'string' && typeof value !== 'number') ||
			(Number.isInteger(value) && !utils.isSafeInt32(value))
		) {
			throw new TypeError('invalid header extension parameter');
		}
	}
}

/**
 * Validates RtpEncodingParameters. It may modify given data by adding missing
 * fields with default values.
 * It throws if invalid.
 */
function validateAndNormalizeRtpEncodingParameters(
	encoding: RtpEncodingParameters
): void {
	if (typeof encoding !== 'object') {
		throw new TypeError('encoding is not an object');
	}

	// ssrc is optional.
	if (encoding.ssrc && typeof encoding.ssrc !== 'number') {
		throw new TypeError('invalid encoding.ssrc');
	}

	// rid is optional.
	if (encoding.rid && typeof encoding.rid !== 'string') {
		throw new TypeError('invalid encoding.rid');
	}

	// rtx is optional.
	if (encoding.rtx && typeof encoding.rtx !== 'object') {
		throw new TypeError('invalid encoding.rtx');
	} else if (encoding.rtx) {
		// RTX ssrc is mandatory if rtx is present.
		if (typeof encoding.rtx.ssrc !== 'number') {
			throw new TypeError('missing encoding.rtx.ssrc');
		}
	}

	// dtx is optional. If unset set it to false.
	if (!encoding.dtx || typeof encoding.dtx !== 'boolean') {
		encoding.dtx = false;
	}

	// scalabilityMode is optional.
	if (
		encoding.scalabilityMode &&
		typeof encoding.scalabilityMode !== 'string'
	) {
		throw new TypeError('invalid encoding.scalabilityMode');
	}

	// maxBitrate is optional.
	if (
		encoding.maxBitrate !== undefined &&
		!utils.isSafeUnsignedInteger(encoding.maxBitrate)
	) {
		throw new TypeError('invalid encoding.maxBitrate');
	}
}

/**
 * Validates RtcpParameters. It may modify given data by adding missing
 * fields with default values.
 * It throws if invalid.
 */
function validateAndNormalizeRtcpParameters(rtcp: RtcpParameters): void {
	if (typeof rtcp !== 'object') {
		throw new TypeError('rtcp is not an object');
	}

	// cname is optional.
	if (rtcp.cname && typeof rtcp.cname !== 'string') {
		throw new TypeError('invalid rtcp.cname');
	}

	// reducedSize is optional. If unset set it to true.
	if (!rtcp.reducedSize || typeof rtcp.reducedSize !== 'boolean') {
		rtcp.reducedSize = true;
	}
}
