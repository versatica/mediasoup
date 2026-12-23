import type { TransportProtocol } from './TransportTypes';
import type { IceState, IceRole } from './iceTypes';
import type { DtlsState, DtlsFingerprintAlgorithm } from './dtlsTypes';
import type { MediaKind } from './rtpTypes';
import type { SctpState } from './sctpTypes';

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
 * Stats of a transport.
 *
 * @see https://www.w3.org/TR/webrtc-stats/#transportstats-dict*
 */
export type TransportStats = BaseStats & {
	/**
	 * Type of the stats object.
	 */
	type: 'transport';
	/**
	 * RTP, RTCP, DTLS and SCTP packets received. A packet is a UDP datagram or a
	 * framed TCP message, whatever it carries. Without network, an RTP or RTCP
	 * packet or a data message received through the API. STUN packets are not
	 * counted.
	 */
	packetsReceived: number;
	/**
	 * Packets sent, counted as in `packetsReceived`.
	 */
	packetsSent: number;
	/**
	 * Bytes of the packets counted in `packetsReceived`, without IP, UDP or TCP
	 * headers.
	 */
	bytesReceived: number;
	/**
	 * Bytes of the packets counted in `packetsSent`, without IP, UDP or TCP
	 * headers.
	 */
	bytesSent: number;
	/**
	 * Bitrate of the bytes counted in `bytesReceived`, in bits per second.
	 *
	 * @remarks
	 * - Not in the W3C stats.
	 */
	recvBitrate: number;
	/**
	 * Bitrate of the bytes counted in `bytesSent`, in bits per second.
	 *
	 * @remarks
	 * - Not in the W3C stats.
	 */
	sendBitrate: number;
	/**
	 * Bytes of the media RTP packets received, without retransmissions. Whole
	 * packet, SRTP tag included.
	 *
	 * @remarks
	 * - Not in the W3C stats.
	 */
	rtpBytesReceived: number;
	/**
	 * Bytes of the media RTP packets sent, without retransmissions nor probation
	 * packets. Whole packet, SRTP tag included.
	 *
	 * @remarks
	 * - Not in the W3C stats.
	 */
	rtpBytesSent: number;
	/**
	 * Bitrate of the bytes counted in `rtpBytesReceived`, in bits per second.
	 *
	 * @remarks
	 * - Not in the W3C stats.
	 */
	recvRtpBitrate: number;
	/**
	 * Bitrate of the bytes counted in `rtpBytesSent`, in bits per second.
	 *
	 * @remarks
	 * - Not in the W3C stats.
	 */
	sendRtpBitrate: number;
	/**
	 * Bytes of the retransmitted RTP packets received, with or without RTX.
	 * Whole packet, SRTP tag included.
	 *
	 * @remarks
	 * - Not in the W3C stats.
	 */
	retransmittedRtpBytesReceived: number;
	/**
	 * Bytes of the retransmitted RTP packets sent, with or without RTX. Whole
	 * packet, SRTP tag included.
	 *
	 * @remarks
	 * - Not in the W3C stats.
	 */
	retransmittedRtpBytesSent: number;
	/**
	 * Bitrate of the bytes counted in `retransmittedRtpBytesReceived`, in bits
	 * per second.
	 *
	 * @remarks
	 * - Not in the W3C stats.
	 */
	recvRetransmittedRtpBitrate: number;
	/**
	 * Bitrate of the bytes counted in `retransmittedRtpBytesSent`, in bits per
	 * second.
	 *
	 * @remarks
	 * - Not in the W3C stats.
	 */
	sendRetransmittedRtpBitrate: number;
	/**
	 * Bytes of the RTP probation packets sent by the bandwidth estimator. Whole
	 * packet, SRTP tag included.
	 *
	 * @remarks
	 * - Not in the W3C stats.
	 */
	probationRtpBytesSent: number;
	/**
	 * Bitrate of the bytes counted in `probationRtpBytesSent`, in bits per
	 * second.
	 *
	 * @remarks
	 * - Not in the W3C stats.
	 */
	sendProbationRtpBitrate: number;
	/**
	 * Outgoing bitrate estimated by the bandwidth estimator, in bits per second,
	 * including IP, UDP or TCP headers and SRTP tag. Not present without
	 * estimation.
	 *
	 * @remarks
	 * - W3C stats define it in 'candidate-pair'.
	 */
	availableOutgoingBitrate?: number;
	/**
	 * Incoming bitrate estimated by mediasoup, in bits per second, the one it
	 * announces to the sender in REMB. Only with RTP streams that carry the
	 * 'abs-send-time' header extension.
	 *
	 * @remarks
	 * - W3C stats define it in 'candidate-pair'.
	 */
	availableIncomingBitrate?: number;
	/**
	 * Last round trip time measured with RTCP, in seconds. Not present until
	 * the first measurement.
	 *
	 * @remarks
	 * - Not in the W3C stats. Their 'candidate-pair' has `currentRoundTripTime`,
	 *   measured with STUN.
	 */
	roundTripTime?: number;
	/**
	 * ICE role. Only with ICE.
	 */
	iceRole?: IceRole;
	/**
	 * Local ICE username fragment. Only with ICE.
	 */
	iceLocalUsernameFragment?: string;
	/**
	 * ICE state. Only with ICE.
	 */
	iceState?: IceState;
	/**
	 * Id of the tuple stats object selected by ICE. Only with ICE, once a tuple
	 * is selected.
	 *
	 * @remarks
	 * - Not in the W3C stats. It replaces their `selectedCandidatePairId`.
	 */
	selectedTupleId?: string;
	/**
	 * Times the tuple selected by ICE has changed, including going from none to
	 * one and back. Only with ICE.
	 *
	 * @remarks
	 * - Not in the W3C stats. It replaces their `selectedCandidatePairChanges`.
	 */
	selectedTupleChanges?: number;
	/**
	 * DTLS state. Only with DTLS.
	 */
	dtlsState?: DtlsState;
	/**
	 * DTLS role, 'unknown' until it is negotiated. Only with DTLS.
	 */
	dtlsRole?: 'client' | 'server' | 'unknown';
	/**
	 * Negotiated DTLS version, as the hexadecimal of its two bytes ('FEFD' for
	 * DTLS 1.2, 'FEFC' for DTLS 1.3). Only with DTLS, after the handshake.
	 */
	tlsVersion?: 'FEFD' | 'FEFC';
	/**
	 * Negotiated DTLS cipher suite, IANA name. Only with DTLS, after the
	 * handshake.
	 */
	dtlsCipher?: string;
	/**
	 * Group used in the DTLS key exchange, IANA name. Only with DTLS, after the
	 * handshake.
	 *
	 * @remarks
	 * - As in the W3C provisional stats. W3C stats also define it, but as the
	 *   IANA value of the group (a number).
	 *
	 * @see https://w3c.github.io/webrtc-provisional-stats/
	 * @see https://www.w3.org/TR/webrtc-stats/#dom-rtctransportstats-tlsgroup
	 */
	tlsGroup?: string;
	/**
	 * Id of the local certificate stats object. Only with DTLS.
	 */
	localCertificateId?: string;
	/**
	 * Id of the remote certificate stats object. Only with DTLS, after the
	 * handshake.
	 */
	remoteCertificateId?: string;
	/**
	 * Name of the DTLS-SRTP protection profile in use. Not present without SRTP.
	 *
	 * @see https://www.rfc-editor.org/rfc/rfc5764#section-4.1.2
	 * @see https://www.rfc-editor.org/rfc/rfc7714#section-14.2
	 */
	srtpCipher?:
		| 'SRTP_AES128_CM_HMAC_SHA1_80'
		| 'SRTP_AES128_CM_HMAC_SHA1_32'
		| 'SRTP_AEAD_AES_128_GCM'
		| 'SRTP_AEAD_AES_256_GCM';
	/**
	 * State of the SCTP association. Not present without SCTP.
	 *
	 * @remarks
	 * - Not in the W3C stats.
	 */
	sctpState?: SctpState;
	// TODO: Add `ccfbMessagesSent` and `ccfbMessagesReceived` when RFC 8888 is
	// implemented.
};

/**
 * Stats of a tuple of a transport, with its local and remote addresses and
 * ports and its protocol.
 *
 * @remarks
 * - Not in the W3C stats. It replaces 'candidate-pair'.
 */
export type TupleStats = BaseStats & {
	/**
	 * Type of the stats object.
	 */
	type: 'tuple';
	/**
	 * Id of the transport stats object.
	 */
	transportId: string;
	/**
	 * Local IP, or the announced address if any.
	 */
	localAddress: string;
	/**
	 * Local port.
	 */
	localPort: number;
	/**
	 * Remote IP.
	 */
	remoteIp: string;
	/**
	 * Remote port.
	 */
	remotePort: number;
	/**
	 * Transport protocol.
	 */
	protocol: TransportProtocol;
	/**
	 * Whether this tuple carries RTCP only. Only in a transport with RTCP not
	 * multiplexed.
	 */
	rtcp?: boolean;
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
	fingerprintAlgorithm: DtlsFingerprintAlgorithm;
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
 * - Only in the W3C provisional stats.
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
	 *
	 * @remarks
	 * - Not in the W3C provisional stats.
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
	 * - W3C provisional stats define it as the path MTU (`spinfo_mtu` in RFC
	 *   6458).
	 */
	mtu: number;
	/**
	 * Number of DATA chunks sent and not acknowledged yet.
	 */
	unackData: number;
	/**
	 * SCTP packets sent.
	 *
	 * @remarks
	 * - Not in the W3C provisional stats.
	 */
	packetsSent: number;
	/**
	 * SCTP packets received.
	 *
	 * @remarks
	 * - Not in the W3C provisional stats.
	 */
	packetsReceived: number;
	/**
	 * Messages sent.
	 *
	 * @remarks
	 * - Not in the W3C provisional stats.
	 */
	messagesSent: number;
	/**
	 * Messages received.
	 *
	 * @remarks
	 * - Not in the W3C provisional stats.
	 */
	messagesReceived: number;
	/**
	 * SCTP packets that contain retransmitted DATA chunks.
	 *
	 * @remarks
	 * - Not in the W3C provisional stats.
	 */
	retransmittedPacketsSent: number;
	/**
	 * Bytes of retransmitted DATA chunks, including their chunk headers but not
	 * the SCTP packet headers.
	 *
	 * @remarks
	 * - Not in the W3C provisional stats.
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
	 * Id of the 'remote-outbound-rtp' stats object of the stream. Not present until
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
	 * - Not in the W3C stats for 'inbound-rtp'.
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
	 * - Not in the W3C stats for 'inbound-rtp'.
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
	 * - W3C stats define it as the packets discarded by the jitter buffer.
	 */
	packetsDiscarded: number;
	/**
	 * SRTP packets of this stream, RTX included, that failed to be decrypted.
	 * They are not counted in any other field. Always 0 without SRTP.
	 *
	 * @remarks
	 * - Only in the W3C provisional stats.
	 *
	 * @see https://w3c.github.io/webrtc-provisional-stats/
	 */
	packetsFailedDecryption: number;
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
	 *
	 * @remarks
	 * - Only in the W3C provisional stats.
	 *
	 * @see https://w3c.github.io/webrtc-provisional-stats/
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
	 *
	 * @remarks
	 * - Only in the W3C provisional stats.
	 *
	 * @see https://w3c.github.io/webrtc-provisional-stats/
	 */
	voiceActivityFlag?: boolean;
	/**
	 * Quality score of the stream, from 0 to 10.
	 *
	 * @remarks
	 * - Not in the W3C stats.
	 */
	score: number;
	/**
	 * Bitrate received, in bps.
	 *
	 * @remarks
	 * - Not in the W3C stats.
	 */
	recvBitrate: number;
	/**
	 * Bitrate received by layer ('spatial.temporal'), in bps. Only present with
	 * several layers.
	 *
	 * @remarks
	 * - Not in the W3C stats.
	 */
	recvBitrateByLayer?: Record<string, number>;
};

/**
 * Stats of an RTP stream received by a Producer, as reported by its sender in
 * RTCP Sender Reports. Not present until the first Sender Report is received.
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
	 * Id of the 'inbound-rtp' stats object of the stream.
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
	 * Id of the 'remote-inbound-rtp' stats object of the stream. Not present until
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
	 *
	 * @remarks
	 * - Only in the W3C provisional stats.
	 *
	 * @see https://w3c.github.io/webrtc-provisional-stats/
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
	 * Packets of this stream, retransmissions included, that the socket did not
	 * take when sending them.
	 *
	 * @remarks
	 * - Only in the W3C provisional stats.
	 *
	 * @see https://w3c.github.io/webrtc-provisional-stats/
	 */
	packetsDiscardedOnSend: number;
	/**
	 * Payload bytes of the same packets as `packetsDiscardedOnSend`.
	 *
	 * @remarks
	 * - Only in the W3C provisional stats.
	 *
	 * @see https://w3c.github.io/webrtc-provisional-stats/
	 */
	bytesDiscardedOnSend: number;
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
	 * - Not in the W3C stats.
	 */
	score: number;
	/**
	 * Bitrate sent, in bps.
	 *
	 * @remarks
	 * - Not in the W3C stats.
	 */
	sendBitrate: number;
};

/**
 * Stats of an RTP stream sent by a Consumer, as reported by its receiver in
 * RTCP Receiver Reports. The packets lost before reaching the Consumer are left
 * out, so the losses are only those between the Consumer and the receiver. Not
 * present until the first Receiver Report is received.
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
	 * Id of the 'outbound-rtp' stats object of the stream.
	 */
	localId: string;
	/**
	 * Packets the receiver got, out of the packets this stream sent.
	 *
	 * @remarks
	 * - W3C stats derive it from the Receiver Reports as they are. Here it
	 *   leaves out the packets lost before reaching the Consumer.
	 */
	packetsReceived: number;
	/**
	 * Packets lost between the Consumer and the receiver.
	 *
	 * @remarks
	 * - W3C stats take it from the Receiver Reports as they are. Here it leaves
	 *   out the packets lost before reaching the Consumer, which the receiver
	 *   also counts as lost.
	 */
	packetsLost: number;
	/**
	 * Fraction of packets lost between the Consumer and the receiver in the last
	 * Receiver Report, from 0 to 1.
	 *
	 * @remarks
	 * - W3C stats take it from the Receiver Reports as they are. Here it leaves
	 *   out the packets lost before reaching the Consumer.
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
 *
 * @remarks
 * - Not in the W3C stats. It replaces their 'data-channel'.
 *
 * @see https://www.w3.org/TR/webrtc-stats/#dcstats-dict*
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
	 *
	 * @remarks
	 * - W3C stats name it `dataChannelIdentifier`.
	 */
	sctpStreamId?: number;
	/**
	 * State of the SCTP association of the transport. Not present in
	 * DataProducers of type 'direct'.
	 *
	 * @remarks
	 * - Not in the W3C stats. Their 'data-channel' has `state` instead, with the
	 *   values of `RTCDataChannelState`.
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
 *
 * @remarks
 * - Not in the W3C stats. It replaces their 'data-channel'.
 *
 * @see https://www.w3.org/TR/webrtc-stats/#dcstats-dict*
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
	 *
	 * @remarks
	 * - W3C stats name it `dataChannelIdentifier`.
	 */
	sctpStreamId?: number;
	/**
	 * State of the SCTP association of the transport. Not present in
	 * DataConsumers of type 'direct'.
	 *
	 * @remarks
	 * - Not in the W3C stats. Their 'data-channel' has `state` instead, with the
	 *   values of `RTCDataChannelState`.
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
	 *
	 * @remarks
	 * - Not in the W3C stats.
	 */
	bufferedAmount: number;
};

/**
 * Any stats object.
 */
export type Stats =
	| TransportStats
	| TupleStats
	| CertificateStats
	| InboundRtpStats
	| RemoteOutboundRtpStats
	| OutboundRtpStats
	| RemoteInboundRtpStats
	| CodecStats
	| SctpTransportStats
	| DataProducerStats
	| DataConsumerStats;
