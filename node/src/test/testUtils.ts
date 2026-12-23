/**
 * Creates an RTP packet with a fixed header of 12 bytes (version 2, no padding,
 * no header extension, no CSRC and no marker bit) followed by the given body.
 */
export function createRtpPacket({
	ssrc,
	payloadType,
	seq,
	timestamp,
	body,
}: {
	ssrc: number;
	payloadType: number;
	seq: number;
	timestamp: number;
	body?: Buffer;
}): Buffer {
	const packet = Buffer.alloc(12 + (body?.length ?? 0));

	packet.writeUInt8(0x80, 0);
	packet.writeUInt8(payloadType & 0x7f, 1);
	packet.writeUInt16BE(seq, 2);
	packet.writeUInt32BE(timestamp, 4);
	packet.writeUInt32BE(ssrc, 8);

	if (body) {
		body.copy(packet, 12);
	}

	return packet;
}

/**
 * Creates an RTCP Sender Report packet without report blocks.
 */
export function createRtcpSenderReportPacket({
	ssrc,
	ntpSeconds,
	ntpFraction,
	rtpTimestamp,
	packetCount,
	octetCount,
}: {
	ssrc: number;
	ntpSeconds: number;
	ntpFraction: number;
	rtpTimestamp: number;
	packetCount: number;
	octetCount: number;
}): Buffer {
	const packet = Buffer.alloc(28);

	packet.writeUInt8(0x80, 0);
	packet.writeUInt8(200, 1);
	packet.writeUInt16BE(packet.length / 4 - 1, 2);
	packet.writeUInt32BE(ssrc, 4);
	packet.writeUInt32BE(ntpSeconds, 8);
	packet.writeUInt32BE(ntpFraction, 12);
	packet.writeUInt32BE(rtpTimestamp, 16);
	packet.writeUInt32BE(packetCount, 20);
	packet.writeUInt32BE(octetCount, 24);

	return packet;
}

/**
 * Creates an RTCP Receiver Report packet with a single report block.
 */
export function createRtcpReceiverReportPacket({
	ssrc,
	reportedSsrc,
	fractionLost,
	totalLost,
	extendedHighestSeq,
	jitter,
	lastSenderReport,
	delaySinceLastSenderReport,
}: {
	ssrc: number;
	reportedSsrc: number;
	fractionLost: number;
	totalLost: number;
	extendedHighestSeq: number;
	jitter: number;
	lastSenderReport: number;
	delaySinceLastSenderReport: number;
}): Buffer {
	const packet = Buffer.alloc(32);

	packet.writeUInt8(0x81, 0);
	packet.writeUInt8(201, 1);
	packet.writeUInt16BE(packet.length / 4 - 1, 2);
	packet.writeUInt32BE(ssrc, 4);
	packet.writeUInt32BE(reportedSsrc, 8);
	packet.writeUInt8(fractionLost, 12);
	packet.writeIntBE(totalLost, 13, 3);
	packet.writeUInt32BE(extendedHighestSeq, 16);
	packet.writeUInt32BE(jitter, 20);
	packet.writeUInt32BE(lastSenderReport, 24);
	packet.writeUInt32BE(delaySinceLastSenderReport, 28);

	return packet;
}
