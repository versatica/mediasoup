import type {
	Stats,
	SctpTransportStats,
	InboundRtpStats,
	RemoteOutboundRtpStats,
	OutboundRtpStats,
	RemoteInboundRtpStats,
	CodecStats,
	DataProducerStats,
	DataConsumerStats,
} from './statsTypes';
import { parseSctpState } from './Transport';
import * as FbsRtpParameters from './fbs/rtp-parameters';
import * as FbsStats from './fbs/stats';

/**
 * Parses every stats object in a `getStats()` response.
 *
 * @remarks
 * - `T` is the type of the stats objects that the caller expects in the
 *   response. It is not checked.
 */
export function parseStats<T extends Stats>(
	binary: FbsStats.GetStatsResponse
): T[] {
	const stats: Stats[] = [];

	for (let i = 0; i < binary.statsLength(); ++i) {
		const item = binary.stats(i)!;
		const type = item.dataType();

		switch (type) {
			case FbsStats.StatsData.SctpTransportStats: {
				stats.push(
					parseSctpTransportStats(item.data(new FbsStats.SctpTransportStats()))
				);

				break;
			}

			case FbsStats.StatsData.InboundRtpStats: {
				stats.push(
					parseInboundRtpStats(item.data(new FbsStats.InboundRtpStats()))
				);

				break;
			}

			case FbsStats.StatsData.RemoteOutboundRtpStats: {
				stats.push(
					parseRemoteOutboundRtpStats(
						item.data(new FbsStats.RemoteOutboundRtpStats())
					)
				);

				break;
			}

			case FbsStats.StatsData.OutboundRtpStats: {
				stats.push(
					parseOutboundRtpStats(item.data(new FbsStats.OutboundRtpStats()))
				);

				break;
			}

			case FbsStats.StatsData.RemoteInboundRtpStats: {
				stats.push(
					parseRemoteInboundRtpStats(
						item.data(new FbsStats.RemoteInboundRtpStats())
					)
				);

				break;
			}

			case FbsStats.StatsData.CodecStats: {
				stats.push(parseCodecStats(item.data(new FbsStats.CodecStats())));

				break;
			}

			case FbsStats.StatsData.DataProducerStats: {
				stats.push(
					parseDataProducerStats(item.data(new FbsStats.DataProducerStats()))
				);

				break;
			}

			case FbsStats.StatsData.DataConsumerStats: {
				stats.push(
					parseDataConsumerStats(item.data(new FbsStats.DataConsumerStats()))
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

function parseSctpTransportStats(
	binary: FbsStats.SctpTransportStats
): SctpTransportStats {
	return {
		id: binary.id()!,
		type: 'sctp-transport',
		timestamp: Number(binary.timestamp()),
		transportId: binary.transportId()!,
		state: parseSctpState(binary.state()),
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

function parseInboundRtpStats(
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

function parseRemoteOutboundRtpStats(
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

function parseOutboundRtpStats(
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

function parseRemoteInboundRtpStats(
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

function parseCodecStats(binary: FbsStats.CodecStats): CodecStats {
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

function parseDataProducerStats(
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
		sctpState: sctpState != null ? parseSctpState(sctpState) : undefined,
		messagesReceived: Number(binary.messagesReceived()),
		bytesReceived: Number(binary.bytesReceived()),
	};
}

function parseDataConsumerStats(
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
		sctpState: sctpState != null ? parseSctpState(sctpState) : undefined,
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
