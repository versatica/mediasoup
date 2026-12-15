import type * as flatbuffers from 'flatbuffers';
import type {
	RtpStreamDump,
	RtpStreamParametersDump,
	RtxStreamDump,
	RtxStreamParameters,
} from './ConsumerTypes';
import type { RtpCodecsEncodingsMapping } from './ortc';
import type {
	ProducerType,
	ProducerScore,
	ProducerTraceEventType,
	ProducerTraceEventData,
} from './ProducerTypes';
import type {
	RtpParameters,
	RtpCodecParameters,
	RtcpFeedback,
	RtpEncodingParameters,
	RtpHeaderExtensionUri,
	RtpHeaderExtensionParameters,
	RtcpParameters,
} from './rtpParametersTypes';
import type {
	SctpStreamParameters,
	SctpParameters,
} from './sctpParametersTypes';
import type { SrtpParameters, SrtpCryptoSuite } from './srtpParametersTypes';
import type {
	Stats,
	CertificateStats,
	SctpTransportStats,
	InboundRtpStats,
	RemoteOutboundRtpStats,
	OutboundRtpStats,
	RemoteInboundRtpStats,
	CodecStats,
	DataProducerStats,
	DataConsumerStats,
} from './statsTypes';
import type {
	TransportProtocol,
	TransportPortRange,
	TransportSocketFlags,
	TransportTuple,
	SctpState,
	SctpZeroChecksum,
	RecvRtpHeaderExtensions,
	TransportTraceEventType,
	TransportTraceEventData,
} from './TransportTypes';
import type {
	IceParameters,
	IceCandidate,
	DtlsParameters,
	FingerprintAlgorithm,
	DtlsFingerprint,
	IceState,
	IceCandidateType,
	IceCandidateTcpType,
	DtlsRole,
	DtlsState,
} from './WebRtcTransportTypes';
import * as FbsCommon from './fbs/common';
import * as FbsProducer from './fbs/producer';
import * as FbsProducerTraceInfo from './fbs/producer/trace-info';
import * as FbsRtpParameters from './fbs/rtp-parameters';
import * as FbsRtpStream from './fbs/rtp-stream';
import * as FbsRtxStream from './fbs/rtx-stream';
import * as FbsSctpAssociation from './fbs/sctp-association';
import * as FbsSctpParameters from './fbs/sctp-parameters';
import * as FbsSrtpParameters from './fbs/srtp-parameters';
import * as FbsStats from './fbs/stats';
import * as FbsTransport from './fbs/transport';
import * as FbsWebRtcTransport from './fbs/web-rtc-transport';

/**
 * Parse flatbuffers vector into an array of the given T.
 */
export function vectorFromFbs<T>(
	// eslint-disable-next-line @typescript-eslint/no-explicit-any
	binary: any,
	methodName: string,
	// eslint-disable-next-line @typescript-eslint/no-explicit-any
	parseFn?: (binary2: any) => T
): T[] {
	const array: T[] = [];

	for (let i = 0; i < binary[`${methodName}Length`](); ++i) {
		if (parseFn) {
			array.push(parseFn(binary[methodName](i)));
		} else {
			array.push(binary[methodName](i) as T);
		}
	}

	return array;
}

/**
 * Parse flatbuffers vector of StringString into the corresponding array.
 */
export function stringStringVectorFromFbs(
	// eslint-disable-next-line @typescript-eslint/no-explicit-any
	binary: any,
	methodName: string
): { key: string; value: string }[] {
	const array: { key: string; value: string }[] = [];

	for (let i = 0; i < binary[`${methodName}Length`](); ++i) {
		const kv = binary[methodName](i)!;

		array.push({ key: kv.key(), value: kv.value() });
	}

	return array;
}

/**
 * Parse flatbuffers vector of StringUint8 into the corresponding array.
 */
export function stringUint8VectorFromFbs(
	// eslint-disable-next-line @typescript-eslint/no-explicit-any
	binary: any,
	methodName: string
): { key: string; value: number }[] {
	const array: { key: string; value: number }[] = [];

	for (let i = 0; i < binary[`${methodName}Length`](); ++i) {
		const kv = binary[methodName](i)!;

		array.push({ key: kv.key(), value: kv.value() });
	}

	return array;
}

/**
 * Parse flatbuffers vector of Uint16String into the corresponding array.
 */
export function uint16StringVectorFromFbs(
	// eslint-disable-next-line @typescript-eslint/no-explicit-any
	binary: any,
	methodName: string
): { key: number; value: string }[] {
	const array: { key: number; value: string }[] = [];

	for (let i = 0; i < binary[`${methodName}Length`](); ++i) {
		const kv = binary[methodName](i)!;

		array.push({ key: kv.key(), value: kv.value() });
	}

	return array;
}

/**
 * Parse flatbuffers vector of Uint32String into the corresponding array.
 */
export function uint32StringVectorFromFbs(
	// eslint-disable-next-line @typescript-eslint/no-explicit-any
	binary: any,
	methodName: string
): { key: number; value: string }[] {
	const array: { key: number; value: string }[] = [];

	for (let i = 0; i < binary[`${methodName}Length`](); ++i) {
		const kv = binary[methodName](i)!;

		array.push({ key: kv.key(), value: kv.value() });
	}

	return array;
}

/**
 * Parse flatbuffers vector of StringStringArray into the corresponding array.
 */
export function stringStringArrayVectorFromFbs(
	// eslint-disable-next-line @typescript-eslint/no-explicit-any
	binary: any,
	methodName: string
): { key: string; values: string[] }[] {
	const array: { key: string; values: string[] }[] = [];

	for (let i = 0; i < binary[`${methodName}Length`](); ++i) {
		const kv = binary[methodName](i)!;
		const values: string[] = [];

		for (let i2 = 0; i2 < kv.valuesLength(); ++i2) {
			values.push(kv.values(i2)! as string);
		}

		array.push({ key: kv.key(), values });
	}

	return array;
}

export function cryptoSuiteFromFbs(
	binary: FbsSrtpParameters.SrtpCryptoSuite
): SrtpCryptoSuite {
	switch (binary) {
		case FbsSrtpParameters.SrtpCryptoSuite.AEAD_AES_256_GCM: {
			return 'AEAD_AES_256_GCM';
		}

		case FbsSrtpParameters.SrtpCryptoSuite.AEAD_AES_128_GCM: {
			return 'AEAD_AES_128_GCM';
		}

		case FbsSrtpParameters.SrtpCryptoSuite.AES_CM_128_HMAC_SHA1_80: {
			return 'AES_CM_128_HMAC_SHA1_80';
		}

		case FbsSrtpParameters.SrtpCryptoSuite.AES_CM_128_HMAC_SHA1_32: {
			return 'AES_CM_128_HMAC_SHA1_32';
		}
	}
}

export function cryptoSuiteToFbs(
	cryptoSuite: SrtpCryptoSuite
): FbsSrtpParameters.SrtpCryptoSuite {
	switch (cryptoSuite) {
		case 'AEAD_AES_256_GCM': {
			return FbsSrtpParameters.SrtpCryptoSuite.AEAD_AES_256_GCM;
		}

		case 'AEAD_AES_128_GCM': {
			return FbsSrtpParameters.SrtpCryptoSuite.AEAD_AES_128_GCM;
		}

		case 'AES_CM_128_HMAC_SHA1_80': {
			return FbsSrtpParameters.SrtpCryptoSuite.AES_CM_128_HMAC_SHA1_80;
		}

		case 'AES_CM_128_HMAC_SHA1_32': {
			return FbsSrtpParameters.SrtpCryptoSuite.AES_CM_128_HMAC_SHA1_32;
		}

		default: {
			throw new TypeError(`invalid SrtpCryptoSuite: ${cryptoSuite}`);
		}
	}
}

export function srtpParametersFromFbs(
	binary: FbsSrtpParameters.SrtpParameters
): SrtpParameters {
	return {
		cryptoSuite: cryptoSuiteFromFbs(binary.cryptoSuite()),
		keyBase64: binary.keyBase64()!,
	};
}

export function srtpParametersToFbs(
	builder: flatbuffers.Builder,
	srtpParameters: SrtpParameters
): number {
	const keyBase64Offset = builder.createString(srtpParameters.keyBase64);

	return FbsSrtpParameters.SrtpParameters.createSrtpParameters(
		builder,
		cryptoSuiteToFbs(srtpParameters.cryptoSuite),
		keyBase64Offset
	);
}

export function sctpParametersFromFbs(
	binary: FbsSctpParameters.SctpParameters
): SctpParameters {
	return {
		port: binary.port(),
		maxSendMessageSize: binary.maxSendMessageSize(),
		maxReceiveMessageSize: binary.maxReceiveMessageSize(),
		sendBufferSize: binary.sendBufferSize(),
		perStreamSendQueueLimit: binary.perStreamSendQueueLimit(),
		maxReceiverWindowBufferSize: binary.maxReceiverWindowBufferSize(),
		isDataChannel: binary.isDataChannel(),
	};
}

export function sctpStreamParametersToFbs(
	builder: flatbuffers.Builder,
	parameters: SctpStreamParameters
): number {
	return FbsSctpParameters.SctpStreamParameters.createSctpStreamParameters(
		builder,
		parameters.streamId,
		parameters.ordered!,
		typeof parameters.maxPacketLifeTime === 'number'
			? parameters.maxPacketLifeTime
			: null,
		typeof parameters.maxRetransmits === 'number'
			? parameters.maxRetransmits
			: null
	);
}

export function sctpStreamParametersFromFbs(
	parameters: FbsSctpParameters.SctpStreamParameters
): SctpStreamParameters {
	return {
		streamId: parameters.streamId(),
		ordered: parameters.ordered()!,
		maxPacketLifeTime:
			parameters.maxPacketLifeTime() !== null
				? parameters.maxPacketLifeTime()!
				: undefined,
		maxRetransmits:
			parameters.maxRetransmits() !== null
				? parameters.maxRetransmits()!
				: undefined,
	};
}

export function rtpStreamRecvFromFbs(
	data: FbsRtpStream.RecvDump
): RtpStreamDump {
	const base = data.base()!;
	const params = rtpStreamParametersFromFbs(base.params()!);

	let rtxStream: RtxStreamDump | undefined;

	if (data.rtxStream()) {
		rtxStream = rtxStreamFromFbs(data.rtxStream()!);
	}

	return {
		params,
		score: base.score(),
		rtxStream,
	};
}

export function rtpStreamSendFromFbs(
	data: FbsRtpStream.SendDump
): RtpStreamDump {
	const base = data.base()!;
	const params = rtpStreamParametersFromFbs(base.params()!);

	return {
		params,
		score: base.score(),
	};
}

function rtpStreamParametersFromFbs(
	data: FbsRtpStream.Params
): RtpStreamParametersDump {
	return {
		encodingIdx: data.encodingIdx(),
		ssrc: data.ssrc(),
		payloadType: data.payloadType(),
		mimeType: data.mimeType()!,
		clockRate: data.clockRate(),
		rid: data.rid()!.length > 0 ? data.rid()! : undefined,
		cname: data.cname()!,
		rtxSsrc: data.rtxSsrc() !== null ? data.rtxSsrc()! : undefined,
		rtxPayloadType:
			data.rtxPayloadType() !== null ? data.rtxPayloadType()! : undefined,
		useNack: data.useNack(),
		usePli: data.usePli(),
		useFir: data.useFir(),
		useInBandFec: data.useInBandFec(),
		useDtx: data.useDtx(),
		spatialLayers: data.spatialLayers(),
		temporalLayers: data.temporalLayers(),
	};
}

function rtxStreamFromFbs(data: FbsRtxStream.RtxDump): RtxStreamDump {
	const params = rtxStreamParametersFromFbs(data.params()!);

	return {
		params,
	};
}

function rtxStreamParametersFromFbs(
	data: FbsRtxStream.Params
): RtxStreamParameters {
	return {
		ssrc: data.ssrc(),
		payloadType: data.payloadType(),
		mimeType: data.mimeType()!,
		clockRate: data.clockRate(),
		rrid: data.rrid()!.length > 0 ? data.rrid()! : undefined,
		cname: data.cname()!,
	};
}

export function rtpMappingToFbs(
	builder: flatbuffers.Builder,
	rtpMapping: RtpCodecsEncodingsMapping
): number {
	const codecs: number[] = [];

	for (const codec of rtpMapping.codecs) {
		codecs.push(
			FbsRtpParameters.CodecMapping.createCodecMapping(
				builder,
				codec.payloadType,
				codec.mappedPayloadType
			)
		);
	}
	const codecsOffset = FbsRtpParameters.RtpMapping.createCodecsVector(
		builder,
		codecs
	);

	const encodings: number[] = [];

	for (const encoding of rtpMapping.encodings) {
		encodings.push(
			FbsRtpParameters.EncodingMapping.createEncodingMapping(
				builder,
				builder.createString(encoding.rid),
				encoding.ssrc ?? null,
				encoding.mappedSsrc
			)
		);
	}

	const encodingsOffset = FbsRtpParameters.RtpMapping.createEncodingsVector(
		builder,
		encodings
	);

	return FbsRtpParameters.RtpMapping.createRtpMapping(
		builder,
		codecsOffset,
		encodingsOffset
	);
}

export function rtpMappingFromFbs(
	data: FbsRtpParameters.RtpMapping
): RtpCodecsEncodingsMapping {
	return {
		codecs: vectorFromFbs(
			data,
			'codecs',
			(codec: FbsRtpParameters.CodecMapping) => ({
				payloadType: codec.payloadType(),
				mappedPayloadType: codec.mappedPayloadType(),
			})
		),
		encodings: vectorFromFbs(
			data,
			'encodings',
			(encoding: FbsRtpParameters.EncodingMapping) => ({
				ssrc: encoding.ssrc() ?? undefined,
				rid: encoding.rid() || undefined,
				mappedSsrc: encoding.mappedSsrc(),
			})
		),
	};
}

export function rtpParametersToFbs(
	builder: flatbuffers.Builder,
	rtpParameters: RtpParameters
): number {
	const codecs: number[] = [];
	const headerExtensions: number[] = [];

	for (const codec of rtpParameters.codecs) {
		const mimeTypeOffset = builder.createString(codec.mimeType);
		const parameters = parametersToFbs(builder, codec.parameters!);
		const parametersOffset =
			FbsRtpParameters.RtpCodecParameters.createParametersVector(
				builder,
				parameters
			);

		const rtcpFeedback: number[] = [];

		for (const rtcp of codec.rtcpFeedback ?? []) {
			const typeOffset = builder.createString(rtcp.type);
			const rtcpParametersOffset = builder.createString(rtcp.parameter);

			rtcpFeedback.push(
				FbsRtpParameters.RtcpFeedback.createRtcpFeedback(
					builder,
					typeOffset,
					rtcpParametersOffset
				)
			);
		}
		const rtcpFeedbackOffset =
			FbsRtpParameters.RtpCodecParameters.createRtcpFeedbackVector(
				builder,
				rtcpFeedback
			);

		codecs.push(
			FbsRtpParameters.RtpCodecParameters.createRtpCodecParameters(
				builder,
				mimeTypeOffset,
				codec.payloadType,
				codec.clockRate,
				Number(codec.channels),
				parametersOffset,
				rtcpFeedbackOffset
			)
		);
	}
	const codecsOffset = FbsRtpParameters.RtpParameters.createCodecsVector(
		builder,
		codecs
	);

	// RtpHeaderExtensionParameters.
	for (const headerExtension of rtpParameters.headerExtensions ?? []) {
		const uri = rtpHeaderExtensionUriToFbs(headerExtension.uri);
		const parameters = parametersToFbs(builder, headerExtension.parameters!);
		const parametersOffset =
			FbsRtpParameters.RtpCodecParameters.createParametersVector(
				builder,
				parameters
			);

		headerExtensions.push(
			FbsRtpParameters.RtpHeaderExtensionParameters.createRtpHeaderExtensionParameters(
				builder,
				uri,
				headerExtension.id,
				Boolean(headerExtension.encrypt),
				parametersOffset
			)
		);
	}
	const headerExtensionsOffset =
		FbsRtpParameters.RtpParameters.createHeaderExtensionsVector(
			builder,
			headerExtensions
		);

	// RtpEncodingParameters.
	const encodingsOffset = rtpEncodingParametersToFbs(
		builder,
		rtpParameters.encodings ?? []
	);

	// RtcpParameters.
	const { cname, reducedSize } = rtpParameters.rtcp ?? { reducedSize: true };
	const cnameOffset = builder.createString(cname);

	const rtcpOffset = FbsRtpParameters.RtcpParameters.createRtcpParameters(
		builder,
		cnameOffset,
		Boolean(reducedSize)
	);

	const midOffset = builder.createString(rtpParameters.mid);
	const msidOffset = builder.createString(rtpParameters.msid);

	FbsRtpParameters.RtpParameters.startRtpParameters(builder);
	FbsRtpParameters.RtpParameters.addMid(builder, midOffset);
	FbsRtpParameters.RtpParameters.addCodecs(builder, codecsOffset);
	FbsRtpParameters.RtpParameters.addHeaderExtensions(
		builder,
		headerExtensionsOffset
	);
	FbsRtpParameters.RtpParameters.addEncodings(builder, encodingsOffset);
	FbsRtpParameters.RtpParameters.addRtcp(builder, rtcpOffset);
	FbsRtpParameters.RtpParameters.addMsid(builder, msidOffset);

	return FbsRtpParameters.RtpParameters.endRtpParameters(builder);
}

export function rtpEncodingParametersToFbs(
	builder: flatbuffers.Builder,
	rtpEncodingParameters: RtpEncodingParameters[] = []
): number {
	const encodings: number[] = [];

	for (const encoding of rtpEncodingParameters) {
		// Prepare Rid.
		const ridOffset = builder.createString(encoding.rid);

		// Prepare Rtx.
		let rtxOffset: number | undefined;

		if (encoding.rtx) {
			rtxOffset = FbsRtpParameters.Rtx.createRtx(builder, encoding.rtx.ssrc);
		}

		// Prepare scalability mode.
		let scalabilityModeOffset: number | undefined;

		if (encoding.scalabilityMode) {
			scalabilityModeOffset = builder.createString(encoding.scalabilityMode);
		}

		// Start serialization.
		FbsRtpParameters.RtpEncodingParameters.startRtpEncodingParameters(builder);

		// Add SSRC.
		if (encoding.ssrc) {
			FbsRtpParameters.RtpEncodingParameters.addSsrc(builder, encoding.ssrc);
		}

		// Add Rid.
		FbsRtpParameters.RtpEncodingParameters.addRid(builder, ridOffset);

		// Add payload type.
		if (encoding.codecPayloadType) {
			FbsRtpParameters.RtpEncodingParameters.addCodecPayloadType(
				builder,
				encoding.codecPayloadType
			);
		}

		// Add RTX.
		if (rtxOffset) {
			FbsRtpParameters.RtpEncodingParameters.addRtx(builder, rtxOffset);
		}

		// Add DTX.
		if (encoding.dtx !== undefined) {
			FbsRtpParameters.RtpEncodingParameters.addDtx(builder, encoding.dtx);
		}

		// Add scalability ode.
		if (scalabilityModeOffset) {
			FbsRtpParameters.RtpEncodingParameters.addScalabilityMode(
				builder,
				scalabilityModeOffset
			);
		}

		// Add max bitrate.
		if (encoding.maxBitrate !== undefined) {
			FbsRtpParameters.RtpEncodingParameters.addMaxBitrate(
				builder,
				BigInt(encoding.maxBitrate)
			);
		}

		// End serialization.
		encodings.push(
			FbsRtpParameters.RtpEncodingParameters.endRtpEncodingParameters(builder)
		);
	}

	return FbsRtpParameters.RtpParameters.createEncodingsVector(
		builder,
		encodings
	);
}

export function parametersToFbs(
	builder: flatbuffers.Builder,
	parameters: Record<string, unknown>
): number[] {
	const fbsParameters: number[] = [];

	for (const key of Object.keys(parameters)) {
		const value = parameters[key];
		const keyOffset = builder.createString(key);
		let parameterOffset: number;

		if (typeof value === 'number') {
			// Integer.
			if (value % 1 === 0) {
				const valueOffset = FbsRtpParameters.Integer32.createInteger32(
					builder,
					value
				);

				parameterOffset = FbsRtpParameters.Parameter.createParameter(
					builder,
					keyOffset,
					FbsRtpParameters.Value.Integer32,
					valueOffset
				);
			}
			// Float.
			else {
				const valueOffset = FbsRtpParameters.Double.createDouble(
					builder,
					value
				);

				parameterOffset = FbsRtpParameters.Parameter.createParameter(
					builder,
					keyOffset,
					FbsRtpParameters.Value.Double,
					valueOffset
				);
			}
		} else if (typeof value === 'string') {
			const valueOffset = FbsRtpParameters.String.createString(
				builder,
				builder.createString(value)
			);

			parameterOffset = FbsRtpParameters.Parameter.createParameter(
				builder,
				keyOffset,
				FbsRtpParameters.Value.String,
				valueOffset
			);
		} else {
			throw new Error(`invalid parameter type [key:'${key}', value:${value}]`);
		}

		fbsParameters.push(parameterOffset);
	}

	return fbsParameters;
}

export function rtcpFeedbackFromFbs(
	data: FbsRtpParameters.RtcpFeedback
): RtcpFeedback {
	return {
		type: data.type()!,
		parameter: data.parameter() ?? undefined,
	};
}

// eslint-disable-next-line @typescript-eslint/no-explicit-any
export function parametersFromFbs(data: any): Record<string, unknown> {
	const parameters: Record<string, unknown> = {};

	for (let i = 0; i < data.parametersLength(); i++) {
		const fbsParameter = data.parameters(i)!;

		switch (fbsParameter.valueType()) {
			case FbsRtpParameters.Value.Integer32: {
				const value = new FbsRtpParameters.Integer32();

				fbsParameter.value(value);
				parameters[String(fbsParameter.name())] = value.value();

				break;
			}

			case FbsRtpParameters.Value.Double: {
				const value = new FbsRtpParameters.Double();

				fbsParameter.value(value);
				parameters[String(fbsParameter.name())] = value.value();

				break;
			}

			case FbsRtpParameters.Value.String: {
				const value = new FbsRtpParameters.String();

				fbsParameter.value(value);
				parameters[String(fbsParameter.name())] = value.value();

				break;
			}
		}
	}

	return parameters;
}

export function rtpCodecParametersFromFbs(
	data: FbsRtpParameters.RtpCodecParameters
): RtpCodecParameters {
	const parameters = parametersFromFbs(data);

	let rtcpFeedback: RtcpFeedback[] = [];

	if (data.rtcpFeedbackLength() > 0) {
		rtcpFeedback = vectorFromFbs(data, 'rtcpFeedback', rtcpFeedbackFromFbs);
	}

	return {
		mimeType: data.mimeType()!,
		payloadType: data.payloadType(),
		clockRate: data.clockRate(),
		channels: data.channels() ?? undefined,
		parameters,
		rtcpFeedback,
	};
}

export function rtpHeaderExtensionUriFromFbs(
	uri: FbsRtpParameters.RtpHeaderExtensionUri
): RtpHeaderExtensionUri {
	switch (uri) {
		case FbsRtpParameters.RtpHeaderExtensionUri.Mid: {
			return 'urn:ietf:params:rtp-hdrext:sdes:mid';
		}

		case FbsRtpParameters.RtpHeaderExtensionUri.RtpStreamId: {
			return 'urn:ietf:params:rtp-hdrext:sdes:rtp-stream-id';
		}

		case FbsRtpParameters.RtpHeaderExtensionUri.RepairRtpStreamId: {
			return 'urn:ietf:params:rtp-hdrext:sdes:repaired-rtp-stream-id';
		}

		case FbsRtpParameters.RtpHeaderExtensionUri.AbsSendTime: {
			return 'http://www.webrtc.org/experiments/rtp-hdrext/abs-send-time';
		}

		case FbsRtpParameters.RtpHeaderExtensionUri.TransportWideCcDraft01: {
			return 'http://www.ietf.org/id/draft-holmer-rmcat-transport-wide-cc-extensions-01';
		}

		case FbsRtpParameters.RtpHeaderExtensionUri.SsrcAudioLevel: {
			return 'urn:ietf:params:rtp-hdrext:ssrc-audio-level';
		}

		case FbsRtpParameters.RtpHeaderExtensionUri.DependencyDescriptor: {
			return 'https://aomediacodec.github.io/av1-rtp-spec/#dependency-descriptor-rtp-header-extension';
		}

		case FbsRtpParameters.RtpHeaderExtensionUri.VideoOrientation: {
			return 'urn:3gpp:video-orientation';
		}

		case FbsRtpParameters.RtpHeaderExtensionUri.AbsCaptureTime: {
			return 'http://www.webrtc.org/experiments/rtp-hdrext/abs-capture-time';
		}

		case FbsRtpParameters.RtpHeaderExtensionUri.PlayoutDelay: {
			return 'http://www.webrtc.org/experiments/rtp-hdrext/playout-delay';
		}

		case FbsRtpParameters.RtpHeaderExtensionUri.MediasoupPacketId: {
			return 'urn:mediasoup:params:rtp-hdrext:packet-id';
		}
	}
}

export function rtpHeaderExtensionUriToFbs(
	uri: RtpHeaderExtensionUri
): FbsRtpParameters.RtpHeaderExtensionUri {
	switch (uri) {
		case 'urn:ietf:params:rtp-hdrext:sdes:mid': {
			return FbsRtpParameters.RtpHeaderExtensionUri.Mid;
		}

		case 'urn:ietf:params:rtp-hdrext:sdes:rtp-stream-id': {
			return FbsRtpParameters.RtpHeaderExtensionUri.RtpStreamId;
		}

		case 'urn:ietf:params:rtp-hdrext:sdes:repaired-rtp-stream-id': {
			return FbsRtpParameters.RtpHeaderExtensionUri.RepairRtpStreamId;
		}

		case 'http://www.webrtc.org/experiments/rtp-hdrext/abs-send-time': {
			return FbsRtpParameters.RtpHeaderExtensionUri.AbsSendTime;
		}

		case 'http://www.ietf.org/id/draft-holmer-rmcat-transport-wide-cc-extensions-01': {
			return FbsRtpParameters.RtpHeaderExtensionUri.TransportWideCcDraft01;
		}

		case 'urn:ietf:params:rtp-hdrext:ssrc-audio-level': {
			return FbsRtpParameters.RtpHeaderExtensionUri.SsrcAudioLevel;
		}

		case 'https://aomediacodec.github.io/av1-rtp-spec/#dependency-descriptor-rtp-header-extension': {
			return FbsRtpParameters.RtpHeaderExtensionUri.DependencyDescriptor;
		}

		case 'urn:3gpp:video-orientation': {
			return FbsRtpParameters.RtpHeaderExtensionUri.VideoOrientation;
		}

		case 'http://www.webrtc.org/experiments/rtp-hdrext/abs-capture-time': {
			return FbsRtpParameters.RtpHeaderExtensionUri.AbsCaptureTime;
		}

		case 'http://www.webrtc.org/experiments/rtp-hdrext/playout-delay': {
			return FbsRtpParameters.RtpHeaderExtensionUri.PlayoutDelay;
		}

		case 'urn:mediasoup:params:rtp-hdrext:packet-id': {
			return FbsRtpParameters.RtpHeaderExtensionUri.MediasoupPacketId;
		}

		default: {
			throw new TypeError(`invalid RtpHeaderExtensionUri: ${uri}`);
		}
	}
}

export function rtpHeaderExtensionParametersFromFbs(
	data: FbsRtpParameters.RtpHeaderExtensionParameters
): RtpHeaderExtensionParameters {
	return {
		uri: rtpHeaderExtensionUriFromFbs(data.uri()),
		id: data.id(),
		encrypt: data.encrypt(),
		parameters: parametersFromFbs(data),
	};
}

export function rtpEncodingParametersFromFbs(
	data: FbsRtpParameters.RtpEncodingParameters
): RtpEncodingParameters {
	return {
		ssrc: data.ssrc() ?? undefined,
		rid: data.rid() || undefined,
		codecPayloadType:
			data.codecPayloadType() !== null ? data.codecPayloadType()! : undefined,
		rtx: data.rtx() ? { ssrc: data.rtx()!.ssrc() } : undefined,
		dtx: data.dtx(),
		scalabilityMode: data.scalabilityMode() || undefined,
		maxBitrate:
			data.maxBitrate() !== null ? Number(data.maxBitrate()) : undefined,
	};
}

export function rtpParametersFromFbs(
	data: FbsRtpParameters.RtpParameters
): RtpParameters {
	const codecs = vectorFromFbs(data, 'codecs', rtpCodecParametersFromFbs);

	let headerExtensions: RtpHeaderExtensionParameters[] = [];

	if (data.headerExtensionsLength() > 0) {
		headerExtensions = vectorFromFbs(
			data,
			'headerExtensions',
			rtpHeaderExtensionParametersFromFbs
		);
	}

	let encodings: RtpEncodingParameters[] = [];

	if (data.encodingsLength() > 0) {
		encodings = vectorFromFbs(data, 'encodings', rtpEncodingParametersFromFbs);
	}

	let rtcp: RtcpParameters | undefined;

	if (data.rtcp()) {
		const fbsRtcp = data.rtcp()!;

		rtcp = {
			cname: fbsRtcp.cname() || undefined,
			reducedSize: fbsRtcp.reducedSize(),
		};
	}

	return {
		mid: data.mid() || undefined,
		codecs,
		headerExtensions,
		encodings,
		rtcp,
		msid: data.msid() || undefined,
	};
}

export function sctpStateFromFbs(
	fbsSctpState: FbsSctpAssociation.SctpState
): SctpState {
	switch (fbsSctpState) {
		case FbsSctpAssociation.SctpState.NEW: {
			return 'new';
		}

		case FbsSctpAssociation.SctpState.CONNECTING: {
			return 'connecting';
		}

		case FbsSctpAssociation.SctpState.CONNECTED: {
			return 'connected';
		}

		case FbsSctpAssociation.SctpState.FAILED: {
			return 'failed';
		}

		case FbsSctpAssociation.SctpState.CLOSED: {
			return 'closed';
		}
	}
}

export function portRangeToFbs(
	portRange: TransportPortRange = { min: 0, max: 0 }
): FbsTransport.PortRangeT {
	return new FbsTransport.PortRangeT(portRange.min, portRange.max);
}

export function socketFlagsToFbs(
	flags: TransportSocketFlags = {}
): FbsTransport.SocketFlagsT {
	return new FbsTransport.SocketFlagsT(
		Boolean(flags.ipv6Only),
		Boolean(flags.udpReusePort)
	);
}

export function protocolFromFbs(
	protocol: FbsTransport.Protocol
): TransportProtocol {
	switch (protocol) {
		case FbsTransport.Protocol.UDP: {
			return 'udp';
		}

		case FbsTransport.Protocol.TCP: {
			return 'tcp';
		}
	}
}

export function protocolToFbs(
	protocol: TransportProtocol
): FbsTransport.Protocol {
	switch (protocol) {
		case 'udp': {
			return FbsTransport.Protocol.UDP;
		}

		case 'tcp': {
			return FbsTransport.Protocol.TCP;
		}
	}
}

export function sctpZeroChecksumToFbs(
	sctpZeroChecksum: SctpZeroChecksum
): FbsTransport.SctpZeroChecksum {
	switch (sctpZeroChecksum) {
		case 'sctp-over-dtls': {
			return FbsTransport.SctpZeroChecksum.SCTP_OVER_DTLS;
		}

		case 'trusted-network': {
			return FbsTransport.SctpZeroChecksum.TRUSTED_NETWORK;
		}

		case 'none': {
			return FbsTransport.SctpZeroChecksum.NONE;
		}

		default: {
			throw new TypeError(`invalid sctpZeroChecksum: ${sctpZeroChecksum}`);
		}
	}
}

export function tupleFromFbs(binary: FbsTransport.Tuple): TransportTuple {
	return {
		// @deprecated Use localAddress instead.
		localIp: binary.localAddress()!,
		localAddress: binary.localAddress()!,
		localPort: binary.localPort(),
		remoteIp: binary.remoteIp() ?? undefined,
		remotePort: binary.remotePort(),
		protocol: protocolFromFbs(binary.protocol()),
	};
}

export function transportTraceEventDataFromFbs(
	trace: FbsTransport.TraceNotification
): TransportTraceEventData {
	switch (trace.type()) {
		case FbsTransport.TraceEventType.BWE: {
			const direction =
				trace.direction() === FbsCommon.TraceDirection.DIRECTION_IN
					? 'in'
					: 'out';

			const info = new FbsTransport.BweTraceInfo();

			trace.info(info);

			return {
				type: 'bwe',
				timestamp: Number(trace.timestamp()),
				direction,
				info: bweTraceInfoFromFbs(info),
			};
		}

		case FbsTransport.TraceEventType.PROBATION: {
			const info = new FbsTransport.ProbationTraceInfo();

			trace.info(info);

			return {
				type: 'probation',
				timestamp: Number(trace.timestamp()),
				direction:
					trace.direction() === FbsCommon.TraceDirection.DIRECTION_IN
						? 'in'
						: 'out',
				info: info.rtpPacket()!.unpack(),
			};
		}
	}
}

export function recvRtpHeaderExtensionsFromFbs(
	binary: FbsTransport.RecvRtpHeaderExtensions
): RecvRtpHeaderExtensions {
	return {
		mid: binary.mid() !== null ? binary.mid()! : undefined,
		rid: binary.rid() !== null ? binary.rid()! : undefined,
		rrid: binary.rrid() !== null ? binary.rrid()! : undefined,
		absSendTime:
			binary.absSendTime() !== null ? binary.absSendTime()! : undefined,
		transportWideCc01:
			binary.transportWideCc01() !== null
				? binary.transportWideCc01()!
				: undefined,
	};
}

export function transportTraceEventTypeToFbs(
	eventType: TransportTraceEventType
): FbsTransport.TraceEventType {
	switch (eventType) {
		case 'probation': {
			return FbsTransport.TraceEventType.PROBATION;
		}

		case 'bwe': {
			return FbsTransport.TraceEventType.BWE;
		}
	}
}

export function transportTraceEventTypeFromFbs(
	eventType: FbsTransport.TraceEventType
): TransportTraceEventType {
	switch (eventType) {
		case FbsTransport.TraceEventType.PROBATION: {
			return 'probation';
		}

		case FbsTransport.TraceEventType.BWE: {
			return 'bwe';
		}
	}
}

function bweTraceInfoFromFbs(binary: FbsTransport.BweTraceInfo): {
	desiredBitrate: number;
	minBitrate: number;
	maxBitrate: number;
	availableBitrate: number;
} {
	return {
		desiredBitrate: Number(binary.desiredBitrate()),
		minBitrate: Number(binary.minBitrate()),
		maxBitrate: Number(binary.maxBitrate()),
		availableBitrate: Number(binary.availableBitrate()),
	};
}

export function fingerprintAlgorithmFromFbs(
	algorithm: FbsWebRtcTransport.FingerprintAlgorithm
): FingerprintAlgorithm {
	switch (algorithm) {
		case FbsWebRtcTransport.FingerprintAlgorithm.SHA1: {
			return 'sha-1';
		}

		case FbsWebRtcTransport.FingerprintAlgorithm.SHA224: {
			return 'sha-224';
		}

		case FbsWebRtcTransport.FingerprintAlgorithm.SHA256: {
			return 'sha-256';
		}

		case FbsWebRtcTransport.FingerprintAlgorithm.SHA384: {
			return 'sha-384';
		}

		case FbsWebRtcTransport.FingerprintAlgorithm.SHA512: {
			return 'sha-512';
		}
	}
}

export function fingerprintAlgorithmToFbs(
	algorithm: FingerprintAlgorithm
): FbsWebRtcTransport.FingerprintAlgorithm {
	switch (algorithm) {
		case 'sha-1': {
			return FbsWebRtcTransport.FingerprintAlgorithm.SHA1;
		}

		case 'sha-224': {
			return FbsWebRtcTransport.FingerprintAlgorithm.SHA224;
		}

		case 'sha-256': {
			return FbsWebRtcTransport.FingerprintAlgorithm.SHA256;
		}

		case 'sha-384': {
			return FbsWebRtcTransport.FingerprintAlgorithm.SHA384;
		}

		case 'sha-512': {
			return FbsWebRtcTransport.FingerprintAlgorithm.SHA512;
		}

		default: {
			throw new TypeError(`invalid FingerprintAlgorithm: ${algorithm}`);
		}
	}
}

export function iceStateFromFbs(
	fbsIceState: FbsWebRtcTransport.IceState
): IceState {
	switch (fbsIceState) {
		case FbsWebRtcTransport.IceState.NEW: {
			return 'new';
		}

		case FbsWebRtcTransport.IceState.CONNECTED: {
			return 'connected';
		}

		case FbsWebRtcTransport.IceState.COMPLETED: {
			return 'completed';
		}

		case FbsWebRtcTransport.IceState.DISCONNECTED: {
			return 'disconnected';
		}
	}
}

function iceCandidateTypeFromFbs(
	type: FbsWebRtcTransport.IceCandidateType
): IceCandidateType {
	switch (type) {
		case FbsWebRtcTransport.IceCandidateType.HOST: {
			return 'host';
		}
	}
}

function iceCandidateTcpTypeFromFbs(
	type: FbsWebRtcTransport.IceCandidateTcpType
): IceCandidateTcpType {
	switch (type) {
		case FbsWebRtcTransport.IceCandidateTcpType.PASSIVE: {
			return 'passive';
		}
	}
}

export function dtlsStateFromFbs(
	fbsDtlsState: FbsWebRtcTransport.DtlsState
): DtlsState {
	switch (fbsDtlsState) {
		case FbsWebRtcTransport.DtlsState.NEW: {
			return 'new';
		}

		case FbsWebRtcTransport.DtlsState.CONNECTING: {
			return 'connecting';
		}

		case FbsWebRtcTransport.DtlsState.CONNECTED: {
			return 'connected';
		}

		case FbsWebRtcTransport.DtlsState.FAILED: {
			return 'failed';
		}

		case FbsWebRtcTransport.DtlsState.CLOSED: {
			return 'closed';
		}
	}
}

export function dtlsRoleFromFbs(role: FbsWebRtcTransport.DtlsRole): DtlsRole {
	switch (role) {
		case FbsWebRtcTransport.DtlsRole.AUTO: {
			return 'auto';
		}

		case FbsWebRtcTransport.DtlsRole.CLIENT: {
			return 'client';
		}

		case FbsWebRtcTransport.DtlsRole.SERVER: {
			return 'server';
		}
	}
}

function dtlsRoleToFbs(role: DtlsRole): FbsWebRtcTransport.DtlsRole {
	switch (role) {
		case 'auto': {
			return FbsWebRtcTransport.DtlsRole.AUTO;
		}

		case 'client': {
			return FbsWebRtcTransport.DtlsRole.CLIENT;
		}

		case 'server': {
			return FbsWebRtcTransport.DtlsRole.SERVER;
		}

		default: {
			throw new TypeError(`invalid DtlsRole: ${role}`);
		}
	}
}

export function iceCandidateFromFbs(
	binary: FbsWebRtcTransport.IceCandidate
): IceCandidate {
	return {
		foundation: binary.foundation()!,
		priority: binary.priority(),
		ip: binary.address()!,
		address: binary.address()!,
		protocol: protocolFromFbs(binary.protocol()),
		port: binary.port(),
		type: iceCandidateTypeFromFbs(binary.type()),
		tcpType:
			binary.tcpType() === null
				? undefined
				: iceCandidateTcpTypeFromFbs(binary.tcpType()!),
	};
}

export function iceParametersFromFbs(
	binary: FbsWebRtcTransport.IceParameters
): IceParameters {
	return {
		usernameFragment: binary.usernameFragment()!,
		password: binary.password()!,
		iceLite: binary.iceLite(),
	};
}

export function dtlsParametersFromFbs(
	binary: FbsWebRtcTransport.DtlsParameters
): DtlsParameters {
	const fingerprints: DtlsFingerprint[] = [];

	for (let i = 0; i < binary.fingerprintsLength(); ++i) {
		const fbsFingerprint = binary.fingerprints(i)!;
		const fingerPrint: DtlsFingerprint = {
			algorithm: fingerprintAlgorithmFromFbs(fbsFingerprint.algorithm()),
			value: fbsFingerprint.value()!,
		};

		fingerprints.push(fingerPrint);
	}

	return {
		fingerprints: fingerprints,
		role: binary.role() === null ? undefined : dtlsRoleFromFbs(binary.role()),
	};
}

export function dtlsParametersToFbs(
	builder: flatbuffers.Builder,
	dtlsParameters: DtlsParameters
): number {
	const fingerprints: number[] = [];

	for (const fingerprint of dtlsParameters.fingerprints) {
		const algorithm = fingerprintAlgorithmToFbs(fingerprint.algorithm);
		const valueOffset = builder.createString(fingerprint.value);
		const fingerprintOffset = FbsWebRtcTransport.Fingerprint.createFingerprint(
			builder,
			algorithm,
			valueOffset
		);

		fingerprints.push(fingerprintOffset);
	}

	const fingerprintsOffset =
		FbsWebRtcTransport.DtlsParameters.createFingerprintsVector(
			builder,
			fingerprints
		);

	const role =
		dtlsParameters.role !== undefined
			? dtlsRoleToFbs(dtlsParameters.role)
			: FbsWebRtcTransport.DtlsRole.AUTO;

	return FbsWebRtcTransport.DtlsParameters.createDtlsParameters(
		builder,
		fingerprintsOffset,
		role
	);
}

export function producerTypeFromFbs(type: FbsRtpParameters.Type): ProducerType {
	switch (type) {
		case FbsRtpParameters.Type.SIMPLE: {
			return 'simple';
		}

		case FbsRtpParameters.Type.SIMULCAST: {
			return 'simulcast';
		}

		case FbsRtpParameters.Type.SVC: {
			return 'svc';
		}

		default: {
			throw new TypeError(`invalid FbsRtpParameters.Type: ${type}`);
		}
	}
}

export function producerTypeToFbs(type: ProducerType): FbsRtpParameters.Type {
	switch (type) {
		case 'simple': {
			return FbsRtpParameters.Type.SIMPLE;
		}

		case 'simulcast': {
			return FbsRtpParameters.Type.SIMULCAST;
		}

		case 'svc': {
			return FbsRtpParameters.Type.SVC;
		}

		default: {
			throw new TypeError(`invalid ProducerType: ${type}`);
		}
	}
}

export function producerTraceEventTypeToFbs(
	eventType: ProducerTraceEventType
): FbsProducer.TraceEventType {
	switch (eventType) {
		case 'keyframe': {
			return FbsProducer.TraceEventType.KEYFRAME;
		}

		case 'fir': {
			return FbsProducer.TraceEventType.FIR;
		}

		case 'nack': {
			return FbsProducer.TraceEventType.NACK;
		}

		case 'pli': {
			return FbsProducer.TraceEventType.PLI;
		}

		case 'rtp': {
			return FbsProducer.TraceEventType.RTP;
		}

		case 'sr': {
			return FbsProducer.TraceEventType.SR;
		}

		default: {
			throw new TypeError(`invalid ProducerTraceEventType: ${eventType}`);
		}
	}
}

export function producerTraceEventTypeFromFbs(
	eventType: FbsProducer.TraceEventType
): ProducerTraceEventType {
	switch (eventType) {
		case FbsProducer.TraceEventType.KEYFRAME: {
			return 'keyframe';
		}

		case FbsProducer.TraceEventType.FIR: {
			return 'fir';
		}

		case FbsProducer.TraceEventType.NACK: {
			return 'nack';
		}

		case FbsProducer.TraceEventType.PLI: {
			return 'pli';
		}

		case FbsProducer.TraceEventType.RTP: {
			return 'rtp';
		}

		case FbsProducer.TraceEventType.SR: {
			return 'sr';
		}
	}
}

export function producerScoreFromFbs(binary: FbsProducer.Score): ProducerScore {
	return {
		encodingIdx: binary.encodingIdx(),
		ssrc: binary.ssrc(),
		rid: binary.rid() ?? undefined,
		score: binary.score(),
	};
}

export function producerTraceEventDataFromFbs(
	trace: FbsProducer.TraceNotification
): ProducerTraceEventData {
	// eslint-disable-next-line @typescript-eslint/no-explicit-any
	let info: any;

	if (trace.infoType() !== FbsProducer.TraceInfo.NONE) {
		const accessor = trace.info.bind(trace);

		info = FbsProducerTraceInfo.unionToTraceInfo(trace.infoType(), accessor);

		trace.info(info);
	}

	return {
		type: producerTraceEventTypeFromFbs(trace.type()),
		timestamp: Number(trace.timestamp()),
		direction:
			trace.direction() === FbsCommon.TraceDirection.DIRECTION_IN
				? 'in'
				: 'out',
		info: info?.unpack(),
	};
}

/**
 * Parses every stats object in a `getStats()` response.
 *
 * @remarks
 * - `T` is the type of the stats objects that the caller expects in the
 *   response. It is not checked.
 */
export function statsFromFbs<T extends Stats>(
	binary: FbsStats.GetStatsResponse
): T[] {
	const stats: Stats[] = [];

	for (let i = 0; i < binary.statsLength(); ++i) {
		const item = binary.stats(i)!;
		const type = item.dataType();

		switch (type) {
			case FbsStats.StatsData.CertificateStats: {
				stats.push(
					certificateStatsFromFbs(item.data(new FbsStats.CertificateStats()))
				);

				break;
			}

			case FbsStats.StatsData.SctpTransportStats: {
				stats.push(
					sctpTransportStatsFromFbs(
						item.data(new FbsStats.SctpTransportStats())
					)
				);

				break;
			}

			case FbsStats.StatsData.InboundRtpStats: {
				stats.push(
					inboundRtpStatsFromFbs(item.data(new FbsStats.InboundRtpStats()))
				);

				break;
			}

			case FbsStats.StatsData.RemoteOutboundRtpStats: {
				stats.push(
					remoteOutboundRtpStatsFromFbs(
						item.data(new FbsStats.RemoteOutboundRtpStats())
					)
				);

				break;
			}

			case FbsStats.StatsData.OutboundRtpStats: {
				stats.push(
					outboundRtpStatsFromFbs(item.data(new FbsStats.OutboundRtpStats()))
				);

				break;
			}

			case FbsStats.StatsData.RemoteInboundRtpStats: {
				stats.push(
					remoteInboundRtpStatsFromFbs(
						item.data(new FbsStats.RemoteInboundRtpStats())
					)
				);

				break;
			}

			case FbsStats.StatsData.CodecStats: {
				stats.push(codecStatsFromFbs(item.data(new FbsStats.CodecStats())));

				break;
			}

			case FbsStats.StatsData.DataProducerStats: {
				stats.push(
					dataProducerStatsFromFbs(item.data(new FbsStats.DataProducerStats()))
				);

				break;
			}

			case FbsStats.StatsData.DataConsumerStats: {
				stats.push(
					dataConsumerStatsFromFbs(item.data(new FbsStats.DataConsumerStats()))
				);

				break;
			}

			default: {
				throw new TypeError(`unknown stats type [type:${type}]`);
			}
		}
	}

	for (const stat of stats) {
		removeNullishKeys(stat);
	}

	return stats as T[];
}

function certificateStatsFromFbs(
	binary: FbsStats.CertificateStats
): CertificateStats {
	return {
		id: binary.id()!,
		type: 'certificate',
		timestamp: Number(binary.timestamp()),
		fingerprint: binary.fingerprint()!,
		fingerprintAlgorithm: fingerprintAlgorithmFromFbs(
			binary.fingerprintAlgorithm()
		),
		base64Certificate: binary.base64Certificate()!,
	};
}

function sctpTransportStatsFromFbs(
	binary: FbsStats.SctpTransportStats
): SctpTransportStats {
	return {
		id: binary.id()!,
		type: 'sctp-transport',
		timestamp: Number(binary.timestamp()),
		transportId: binary.transportId()!,
		state: sctpStateFromFbs(binary.state()),
		smoothedRoundTripTime: binary.smoothedRoundTripTime() ?? undefined,
		congestionWindow: Number(binary.congestionWindow()),
		receiverWindow: binary.receiverWindow(),
		mtu: binary.mtu(),
		unackData: Number(binary.unackData()),
		packetsSent: Number(binary.packetsSent()),
		packetsReceived: Number(binary.packetsReceived()),
		messagesSent: Number(binary.messagesSent()),
		messagesReceived: Number(binary.messagesReceived()),
		retransmittedPacketsSent: Number(binary.retransmittedPacketsSent()),
		retransmittedBytesSent: Number(binary.retransmittedBytesSent()),
	};
}

function inboundRtpStatsFromFbs(
	binary: FbsStats.InboundRtpStats
): InboundRtpStats {
	let bitrateByLayer: Record<string, number> | undefined;

	if (binary.bitrateByLayerLength() > 0) {
		bitrateByLayer = {};

		for (let i = 0; i < binary.bitrateByLayerLength(); ++i) {
			const entry = binary.bitrateByLayer(i)!;

			bitrateByLayer[entry.layer()!] = Number(entry.bitrate());
		}
	}

	return {
		id: binary.id()!,
		type: 'inbound-rtp',
		timestamp: Number(binary.timestamp()),
		ssrc: binary.ssrc(),
		kind:
			binary.kind() === FbsRtpParameters.MediaKind.AUDIO ? 'audio' : 'video',
		transportId: binary.transportId()!,
		codecId: binary.codecId()!,
		remoteId: binary.remoteId() ?? undefined,
		mid: binary.mid() ?? undefined,
		rid: binary.rid() ?? undefined,
		rtxSsrc: binary.rtxSsrc() ?? undefined,
		packetsReceived: Number(binary.packetsReceived()),
		bytesReceived: Number(binary.bytesReceived()),
		headerBytesReceived: Number(binary.headerBytesReceived()),
		packetsLost: Number(binary.packetsLost()),
		fractionLost: binary.fractionLost(),
		jitter: binary.jitter(),
		packetsDiscarded: Number(binary.packetsDiscarded()),
		retransmittedPacketsReceived: toOptionalNumber(
			binary.retransmittedPacketsReceived()
		),
		retransmittedBytesReceived: toOptionalNumber(
			binary.retransmittedBytesReceived()
		),
		packetsRepaired: Number(binary.packetsRepaired()),
		nackCount: Number(binary.nackCount()),
		pliCount: Number(binary.pliCount()),
		firCount: Number(binary.firCount()),
		lastPacketReceivedTimestamp: toOptionalNumber(
			binary.lastPacketReceivedTimestamp()
		),
		voiceActivityFlag: binary.voiceActivityFlag() ?? undefined,
		score: binary.score(),
		bitrate: Number(binary.bitrate()),
		bitrateByLayer,
	};
}

function remoteOutboundRtpStatsFromFbs(
	binary: FbsStats.RemoteOutboundRtpStats
): RemoteOutboundRtpStats {
	return {
		id: binary.id()!,
		type: 'remote-outbound-rtp',
		timestamp: Number(binary.timestamp()),
		ssrc: binary.ssrc(),
		kind:
			binary.kind() === FbsRtpParameters.MediaKind.AUDIO ? 'audio' : 'video',
		transportId: binary.transportId()!,
		codecId: binary.codecId()!,
		localId: binary.localId()!,
		packetsSent: Number(binary.packetsSent()),
		bytesSent: Number(binary.bytesSent()),
		remoteTimestamp: toOptionalNumber(binary.remoteTimestamp()),
		reportsSent: Number(binary.reportsSent()),
		roundTripTime: binary.roundTripTime() ?? undefined,
		totalRoundTripTime: binary.totalRoundTripTime() ?? undefined,
		roundTripTimeMeasurements: toOptionalNumber(
			binary.roundTripTimeMeasurements()
		),
	};
}

function outboundRtpStatsFromFbs(
	binary: FbsStats.OutboundRtpStats
): OutboundRtpStats {
	return {
		id: binary.id()!,
		type: 'outbound-rtp',
		timestamp: Number(binary.timestamp()),
		ssrc: binary.ssrc(),
		kind:
			binary.kind() === FbsRtpParameters.MediaKind.AUDIO ? 'audio' : 'video',
		transportId: binary.transportId()!,
		codecId: binary.codecId()!,
		remoteId: binary.remoteId() ?? undefined,
		mid: binary.mid() ?? undefined,
		rid: binary.rid() ?? undefined,
		rtxSsrc: binary.rtxSsrc() ?? undefined,
		active: binary.active(),
		scalabilityMode: binary.scalabilityMode() ?? undefined,
		lastPacketSentTimestamp: toOptionalNumber(binary.lastPacketSentTimestamp()),
		voiceActivityFlag: binary.voiceActivityFlag() ?? undefined,
		packetsSent: Number(binary.packetsSent()),
		bytesSent: Number(binary.bytesSent()),
		headerBytesSent: Number(binary.headerBytesSent()),
		retransmittedPacketsSent: Number(binary.retransmittedPacketsSent()),
		retransmittedBytesSent: Number(binary.retransmittedBytesSent()),
		nackCount: Number(binary.nackCount()),
		pliCount: Number(binary.pliCount()),
		firCount: Number(binary.firCount()),
		score: binary.score(),
		bitrate: Number(binary.bitrate()),
	};
}

function remoteInboundRtpStatsFromFbs(
	binary: FbsStats.RemoteInboundRtpStats
): RemoteInboundRtpStats {
	return {
		id: binary.id()!,
		type: 'remote-inbound-rtp',
		timestamp: Number(binary.timestamp()),
		ssrc: binary.ssrc(),
		kind:
			binary.kind() === FbsRtpParameters.MediaKind.AUDIO ? 'audio' : 'video',
		transportId: binary.transportId()!,
		codecId: binary.codecId()!,
		localId: binary.localId()!,
		packetsReceived: Number(binary.packetsReceived()),
		packetsLost: Number(binary.packetsLost()),
		fractionLost: binary.fractionLost(),
		reportsReceived: Number(binary.reportsReceived()),
		jitter: binary.jitter(),
		roundTripTime: binary.roundTripTime() ?? undefined,
		totalRoundTripTime: binary.totalRoundTripTime() ?? undefined,
		roundTripTimeMeasurements: toOptionalNumber(
			binary.roundTripTimeMeasurements()
		),
	};
}

function codecStatsFromFbs(binary: FbsStats.CodecStats): CodecStats {
	return {
		id: binary.id()!,
		type: 'codec',
		timestamp: Number(binary.timestamp()),
		transportId: binary.transportId()!,
		payloadType: binary.payloadType(),
		mimeType: binary.mimeType()!,
		clockRate: binary.clockRate(),
		channels: binary.channels() ?? undefined,
		sdpFmtpLine: binary.sdpFmtpLine() ?? undefined,
	};
}

function dataProducerStatsFromFbs(
	binary: FbsStats.DataProducerStats
): DataProducerStats {
	const sctpStreamId = binary.sctpStreamId();
	const sctpState = binary.sctpState();

	return {
		id: binary.id()!,
		type: 'data-producer',
		timestamp: Number(binary.timestamp()),
		label: binary.label()!,
		protocol: binary.protocol()!,
		sctpStreamId: sctpStreamId ?? undefined,
		sctpState: sctpState != null ? sctpStateFromFbs(sctpState) : undefined,
		messagesReceived: Number(binary.messagesReceived()),
		bytesReceived: Number(binary.bytesReceived()),
	};
}

function dataConsumerStatsFromFbs(
	binary: FbsStats.DataConsumerStats
): DataConsumerStats {
	const sctpStreamId = binary.sctpStreamId();
	const sctpState = binary.sctpState();

	return {
		id: binary.id()!,
		type: 'data-consumer',
		timestamp: Number(binary.timestamp()),
		label: binary.label()!,
		protocol: binary.protocol()!,
		sctpStreamId: sctpStreamId ?? undefined,
		sctpState: sctpState != null ? sctpStateFromFbs(sctpState) : undefined,
		messagesSent: Number(binary.messagesSent()),
		bytesSent: Number(binary.bytesSent()),
		bufferedAmount: binary.bufferedAmount(),
	};
}

/**
 * Removes, at any depth, every key whose value is `null` or `undefined`, since
 * a stats object has no key for a field that is not present.
 *
 * @remarks
 * - The FlatBuffers getters of an optional field return `null` when the field
 *   is not present, and future versions will return `undefined`, so both are
 *   removed.
 * - Items of an array are not removed even if they are `null` or `undefined`,
 *   since that would change the position of the following ones.
 */
function removeNullishKeys(object: object): void {
	for (const [key, value] of Object.entries(object)) {
		if (value === null || value === undefined) {
			delete (object as Record<string, unknown>)[key];
		} else if (Array.isArray(value)) {
			for (const item of value) {
				if (typeof item === 'object' && item !== null) {
					removeNullishKeys(item as object);
				}
			}
		} else if (typeof value === 'object') {
			removeNullishKeys(value as object);
		}
	}
}

/**
 * Converts an optional numeric field of FlatBuffers into a number, or into
 * `undefined` if the field is not present.
 */
function toOptionalNumber(value: bigint | number | null): number | undefined {
	return value != null ? Number(value) : undefined;
}
