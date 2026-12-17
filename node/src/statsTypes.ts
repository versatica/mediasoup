import type { SctpState } from './TransportTypes';
import type { MediaKind } from './rtpParametersTypes';
import type { FingerprintAlgorithm } from './WebRtcTransportTypes';

/**
 * Fields common to every stats object.
 */
export type BaseStats = {
	/**
	 * Identifier of the stats object, unique within its `getStats()` result.
	 */
	id: string;
	/**
	 * Type of the stats object.
	 */
	type: string;
	/**
	 * Time at which the stats object was generated, in milliseconds since the
	 * Unix epoch.
	 */
	timestamp: number;
};

/**
 * Stats of a DTLS certificate of a WebRtcTransport, the local one or the one of
 * the remote endpoint.
 *
 * @see https://www.w3.org/TR/webrtc-stats/#certificatestats-dict*
 */
export type CertificateStats = BaseStats & {
	/**
	 * Type of the stats object.
	 */
	type: 'certificate';
	/**
	 * Fingerprint of the certificate.
	 */
	fingerprint: string;
	/**
	 * Hash function used to compute the fingerprint.
	 */
	fingerprintAlgorithm: FingerprintAlgorithm;
	/**
	 * Certificate in DER format, encoded in base64.
	 */
	base64Certificate: string;
};

/**
 * Stats of the SCTP association of a transport. Only present while the SCTP
 * association is connected.
 *
 * @remarks
 * - Not in the standard yet.
 *
 * @see https://w3c.github.io/webrtc-provisional-stats/#rtcsctptransportstats-dictionary
 */
export type SctpTransportStats = BaseStats & {
	/**
	 * Type of the stats object.
	 */
	type: 'sctp-transport';
	/**
	 * Id of the transport stats object.
	 */
	transportId: string;
	/**
	 * State of the SCTP association. Always 'connected'.
	 */
	state: SctpState;
	/**
	 * Smoothed round trip time, in seconds. Not present until the first round
	 * trip time measurement.
	 */
	smoothedRoundTripTime?: number;
	/**
	 * Congestion window, in bytes.
	 */
	congestionWindow: number;
	/**
	 * Receiver window last announced by the remote peer, in bytes.
	 */
	receiverWindow: number;
	/**
	 * Maximum size of an SCTP packet, in bytes. It doesn't include DTLS, TURN,
	 * UDP or IP headers.
	 *
	 * @remarks
	 * - W3C defines it as the path MTU (`spinfo_mtu` in RFC 6458).
	 */
	mtu: number;
	/**
	 * Number of DATA chunks sent and not acknowledged yet.
	 */
	unackData: number;
	/**
	 * SCTP packets sent.
	 */
	packetsSent: number;
	/**
	 * SCTP packets received.
	 */
	packetsReceived: number;
	/**
	 * Messages sent.
	 */
	messagesSent: number;
	/**
	 * Messages received.
	 */
	messagesReceived: number;
	/**
	 * SCTP packets that contain retransmitted DATA chunks.
	 */
	retransmittedPacketsSent: number;
	/**
	 * Bytes of retransmitted DATA chunks, including their chunk headers but not
	 * the SCTP packet headers.
	 */
	retransmittedBytesSent: number;
};

/**
 * Stats of an RTP stream received by a Producer.
 *
 * @see https://www.w3.org/TR/webrtc-stats/#inboundrtpstats-dict*
 */
export type InboundRtpStats = BaseStats & {
	/**
	 * Type of the stats object.
	 */
	type: 'inbound-rtp';
	/**
	 * SSRC of the stream.
	 */
	ssrc: number;
	/**
	 * Media kind of the stream.
	 */
	kind: MediaKind;
	/**
	 * Id of the transport stats object.
	 */
	transportId: string;
	/**
	 * Id of the codec stats object of the stream.
	 */
	codecId: string;
	/**
	 * Id of the remote-outbound-rtp stats object of the stream. Not present until
	 * the first Sender Report is received.
	 */
	remoteId?: string;
	/**
	 * MID of the Producer. Not present if it has none.
	 */
	mid?: string;
	/**
	 * RID of the stream. Not present if it has none.
	 *
	 * @remarks
	 * - Not in the standard for inbound-rtp.
	 */
	rid?: string;
	/**
	 * SSRC of the RTX stream. Not present without RTX.
	 */
	rtxSsrc?: number;
	/**
	 * RTP packets received, retransmissions included.
	 */
	packetsReceived: number;
	/**
	 * RTP payload bytes of the packets received.
	 */
	bytesReceived: number;
	/**
	 * RTP header and padding bytes of the packets received.
	 */
	headerBytesReceived: number;
	/**
	 * Packets expected minus packets received.
	 */
	packetsLost: number;
	/**
	 * Fraction of packets lost in the last interval, from 0 to 1.
	 *
	 * @remarks
	 * - Not in the standard for inbound-rtp.
	 */
	fractionLost: number;
	/**
	 * Interarrival jitter, in seconds.
	 */
	jitter: number;
	/**
	 * Packets discarded for arriving too late or too early, RTX included.
	 *
	 * @remarks
	 * - W3C defines it as the packets discarded by the jitter buffer.
	 */
	packetsDiscarded: number;
	/**
	 * Retransmitted packets received. Only present with RTX.
	 */
	retransmittedPacketsReceived?: number;
	/**
	 * Payload bytes of the retransmitted packets received. Only present with
	 * RTX.
	 */
	retransmittedBytesReceived?: number;
	/**
	 * Lost packets recovered by a retransmission.
	 */
	packetsRepaired: number;
	/**
	 * NACK packets sent.
	 */
	nackCount: number;
	/**
	 * PLI packets sent.
	 */
	pliCount: number;
	/**
	 * FIR packets sent.
	 */
	firCount: number;
	/**
	 * Time at which the last packet was received, in milliseconds since the Unix
	 * epoch. Not present until the first packet.
	 */
	lastPacketReceivedTimestamp?: number;
	/**
	 * V bit of the 'ssrc-audio-level' header extension in the last packet that
	 * carried it. Only present in audio streams.
	 */
	voiceActivityFlag?: boolean;
	/**
	 * Quality score of the stream, from 0 to 10.
	 *
	 * @remarks
	 * - Not in the standard.
	 */
	score: number;
	/**
	 * Bitrate received, in bps.
	 *
	 * @remarks
	 * - Not in the standard.
	 */
	recvBitrate: number;
	/**
	 * Bitrate received by layer ('spatial.temporal'), in bps. Only present with
	 * several layers.
	 *
	 * @remarks
	 * - Not in the standard.
	 */
	recvBitrateByLayer?: Record<string, number>;
};

/**
 * What the sender of an RTP stream received by a Producer reports in its
 * Sender Reports. Not present until the first Sender Report is received.
 *
 * @see https://www.w3.org/TR/webrtc-stats/#remoteoutboundrtpstats-dict*
 */
export type RemoteOutboundRtpStats = BaseStats & {
	/**
	 * Type of the stats object.
	 */
	type: 'remote-outbound-rtp';
	/**
	 * SSRC of the stream.
	 */
	ssrc: number;
	/**
	 * Media kind of the stream.
	 */
	kind: MediaKind;
	/**
	 * Id of the transport stats object.
	 */
	transportId: string;
	/**
	 * Id of the codec stats object of the stream.
	 */
	codecId: string;
	/**
	 * Id of the inbound-rtp stats object of the stream.
	 */
	localId: string;
	/**
	 * Packets sent, as reported in the last Sender Report.
	 */
	packetsSent: number;
	/**
	 * Payload bytes sent, as reported in the last Sender Report.
	 */
	bytesSent: number;
	/**
	 * NTP time of the last Sender Report, in milliseconds since the Unix epoch.
	 * Not present if the sender reported no NTP time.
	 */
	remoteTimestamp?: number;
	/**
	 * Sender Reports received.
	 */
	reportsSent: number;
	/**
	 * Last round trip time measured from DLRR reports, in seconds. Not present
	 * until the first measurement.
	 */
	roundTripTime?: number;
	/**
	 * Sum of all the round trip times measured, in seconds. Not present until
	 * the first measurement.
	 */
	totalRoundTripTime?: number;
	/**
	 * Number of round trip times measured. Not present until the first
	 * measurement.
	 */
	roundTripTimeMeasurements?: number;
};

/**
 * Stats of an RTP stream sent by a Consumer.
 *
 * @see https://www.w3.org/TR/webrtc-stats/#outboundrtpstats-dict*
 */
export type OutboundRtpStats = BaseStats & {
	/**
	 * Type of the stats object.
	 */
	type: 'outbound-rtp';
	/**
	 * SSRC of the stream.
	 */
	ssrc: number;
	/**
	 * Media kind of the stream.
	 */
	kind: MediaKind;
	/**
	 * Id of the transport stats object.
	 */
	transportId: string;
	/**
	 * Id of the codec stats object of the stream.
	 */
	codecId: string;
	/**
	 * Id of the remote-inbound-rtp stats object of the stream. Not present until
	 * the first Receiver Report is received.
	 */
	remoteId?: string;
	/**
	 * MID of the Consumer. Not present if it has none.
	 */
	mid?: string;
	/**
	 * RID of the stream. Not present if it has none.
	 */
	rid?: string;
	/**
	 * SSRC of the RTX stream. Not present without RTX.
	 */
	rtxSsrc?: number;
	/**
	 * Whether the Consumer is sending the stream.
	 */
	active: boolean;
	/**
	 * Scalability mode of the encoding of the stream. Only present in video
	 * streams.
	 */
	scalabilityMode?: string;
	/**
	 * Time at which the last packet was sent, in milliseconds since the Unix
	 * epoch. Not present until the first packet.
	 */
	lastPacketSentTimestamp?: number;
	/**
	 * V bit of the 'ssrc-audio-level' header extension in the last packet sent
	 * that carried it. Only present in audio streams.
	 */
	voiceActivityFlag?: boolean;
	/**
	 * RTP packets sent, retransmissions included.
	 */
	packetsSent: number;
	/**
	 * RTP payload bytes of the packets sent.
	 */
	bytesSent: number;
	/**
	 * RTP header and padding bytes of the packets sent.
	 */
	headerBytesSent: number;
	/**
	 * Packets retransmitted because of NACK packets received.
	 */
	retransmittedPacketsSent: number;
	/**
	 * Payload bytes of the packets retransmitted.
	 */
	retransmittedBytesSent: number;
	/**
	 * NACK packets received.
	 */
	nackCount: number;
	/**
	 * PLI packets received.
	 */
	pliCount: number;
	/**
	 * FIR packets received.
	 */
	firCount: number;
	/**
	 * Quality score of the stream, from 0 to 10.
	 *
	 * @remarks
	 * - Not in the standard.
	 */
	score: number;
	/**
	 * Bitrate sent, in bps.
	 *
	 * @remarks
	 * - Not in the standard.
	 */
	sendBitrate: number;
};

/**
 * What the receiver of an RTP stream sent by a Consumer reports in its
 * Receiver Reports. Not present until the first Receiver Report is received.
 *
 * @see https://www.w3.org/TR/webrtc-stats/#remoteinboundrtpstats-dict*
 */
export type RemoteInboundRtpStats = BaseStats & {
	/**
	 * Type of the stats object.
	 */
	type: 'remote-inbound-rtp';
	/**
	 * SSRC of the stream.
	 */
	ssrc: number;
	/**
	 * Media kind of the stream.
	 */
	kind: MediaKind;
	/**
	 * Id of the transport stats object.
	 */
	transportId: string;
	/**
	 * Id of the codec stats object of the stream.
	 */
	codecId: string;
	/**
	 * Id of the outbound-rtp stats object of the stream.
	 */
	localId: string;
	/**
	 * Packets the receiver got, out of the packets this stream sent.
	 *
	 * @remarks
	 * - W3C derives it from the Receiver Reports as they are. Here it leaves out
	 *   the packets lost before reaching the Consumer.
	 */
	packetsReceived: number;
	/**
	 * Packets lost between the Consumer and the receiver.
	 *
	 * @remarks
	 * - W3C takes it from the Receiver Reports as they are. Here it leaves out
	 *   the packets lost before reaching the Consumer, which the receiver also
	 *   counts as lost.
	 */
	packetsLost: number;
	/**
	 * Fraction of packets lost between the Consumer and the receiver in the last
	 * Receiver Report, from 0 to 1.
	 *
	 * @remarks
	 * - W3C takes it from the Receiver Reports as they are. Here it leaves out
	 *   the packets lost before reaching the Consumer.
	 */
	fractionLost: number;
	/**
	 * Receiver Reports received.
	 */
	reportsReceived: number;
	/**
	 * Interarrival jitter reported by the receiver, in seconds.
	 */
	jitter: number;
	/**
	 * Last round trip time measured from Receiver Reports, in seconds. Not
	 * present until the first measurement.
	 */
	roundTripTime?: number;
	/**
	 * Sum of all the round trip times measured, in seconds. Not present until
	 * the first measurement.
	 */
	totalRoundTripTime?: number;
	/**
	 * Number of round trip times measured. Not present until the first
	 * measurement.
	 */
	roundTripTimeMeasurements?: number;
};

/**
 * Stats of a codec used by a Producer or a Consumer.
 *
 * @see https://www.w3.org/TR/webrtc-stats/#codec-dict*
 */
export type CodecStats = BaseStats & {
	/**
	 * Type of the stats object.
	 */
	type: 'codec';
	/**
	 * Id of the transport stats object of the transport the codec is used in.
	 */
	transportId: string;
	/**
	 * Payload type of the codec.
	 */
	payloadType: number;
	/**
	 * Codec MIME media type/subtype, such as 'video/VP8'.
	 */
	mimeType: string;
	/**
	 * Clock rate of the codec, in Hz.
	 */
	clockRate: number;
	/**
	 * Number of channels (mono=1, stereo=2). Only present in audio codecs.
	 */
	channels?: number;
	/**
	 * Codec parameters as in the 'a=fmtp' line of the SDP. Not present if the
	 * codec has no parameters.
	 */
	sdpFmtpLine?: string;
};

/**
 * Stats of a DataProducer.
 */
export type DataProducerStats = BaseStats & {
	/**
	 * Type of the stats object.
	 */
	type: 'data-producer';
	/**
	 * Label of the DataProducer.
	 */
	label: string;
	/**
	 * Subprotocol of the DataProducer.
	 */
	protocol: string;
	/**
	 * SCTP stream id. Not present in DataProducers of type 'direct'.
	 */
	sctpStreamId?: number;
	/**
	 * State of the SCTP association of the transport. Not present in
	 * DataProducers of type 'direct'.
	 */
	sctpState?: SctpState;
	/**
	 * Messages received.
	 */
	messagesReceived: number;
	/**
	 * Bytes of the payload of the messages received.
	 */
	bytesReceived: number;
};

/**
 * Stats of a DataConsumer.
 */
export type DataConsumerStats = BaseStats & {
	/**
	 * Type of the stats object.
	 */
	type: 'data-consumer';
	/**
	 * Label of the DataConsumer.
	 */
	label: string;
	/**
	 * Subprotocol of the DataConsumer.
	 */
	protocol: string;
	/**
	 * SCTP stream id. Not present in DataConsumers of type 'direct'.
	 */
	sctpStreamId?: number;
	/**
	 * State of the SCTP association of the transport. Not present in
	 * DataConsumers of type 'direct'.
	 */
	sctpState?: SctpState;
	/**
	 * Messages sent.
	 */
	messagesSent: number;
	/**
	 * Bytes of the payload of the messages sent.
	 */
	bytesSent: number;
	/**
	 * Bytes queued in the SCTP stream, not sent yet.
	 */
	bufferedAmount: number;
};

/**
 * Any stats object.
 */
export type Stats =
	| CertificateStats
	| SctpTransportStats
	| InboundRtpStats
	| RemoteOutboundRtpStats
	| OutboundRtpStats
	| RemoteInboundRtpStats
	| CodecStats
	| DataProducerStats
	| DataConsumerStats;
