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
