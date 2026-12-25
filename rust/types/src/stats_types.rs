//! Stats types, as returned by the `get_stats()` methods.

use crate::dtls_types::{DtlsFingerprintAlgorithm, DtlsState};
use crate::ice_types::{IceRole, IceState};
use crate::rtp_types::{MediaKind, MimeType};
use crate::sctp_types::SctpState;
use crate::transport_types::TransportProtocol;
use serde::{Deserialize, Serialize};
use std::collections::BTreeMap;
use std::net::IpAddr;

/// Stats of a transport.
///
/// See <https://www.w3.org/TR/webrtc-stats/#transportstats-dict*>.
#[derive(Debug, Clone, PartialEq, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct TransportStats {
    /// Identifier of the stats object, unique within its `get_stats()` result.
    pub id: String,
    /// Time at which the stats object was generated, in milliseconds since the Unix epoch.
    pub timestamp: i64,
    /// RTP, RTCP, DTLS and SCTP packets received. A packet is a UDP datagram or a framed TCP
    /// message, whatever it carries. Without network, an RTP or RTCP packet or a data message
    /// received through the API. STUN packets are not counted.
    pub packets_received: u64,
    /// Packets sent, counted as in `packets_received`.
    pub packets_sent: u64,
    /// Bytes of the packets counted in `packets_received`, without IP, UDP or TCP headers.
    pub bytes_received: u64,
    /// Bytes of the packets counted in `packets_sent`, without IP, UDP or TCP headers.
    pub bytes_sent: u64,
    /// Bitrate of the bytes counted in `bytes_received`, in bits per second.
    ///
    /// Not in the W3C stats.
    pub recv_bitrate: u64,
    /// Bitrate of the bytes counted in `bytes_sent`, in bits per second.
    ///
    /// Not in the W3C stats.
    pub send_bitrate: u64,
    /// Bytes of the media RTP packets received, without retransmissions. Whole packet, SRTP tag
    /// included.
    ///
    /// Not in the W3C stats.
    pub rtp_bytes_received: u64,
    /// Bytes of the media RTP packets sent, without retransmissions nor probation packets. Whole
    /// packet, SRTP tag included.
    ///
    /// Not in the W3C stats.
    pub rtp_bytes_sent: u64,
    /// Bitrate of the bytes counted in `rtp_bytes_received`, in bits per second.
    ///
    /// Not in the W3C stats.
    pub recv_rtp_bitrate: u64,
    /// Bitrate of the bytes counted in `rtp_bytes_sent`, in bits per second.
    ///
    /// Not in the W3C stats.
    pub send_rtp_bitrate: u64,
    /// Bytes of the retransmitted RTP packets received, with or without RTX. Whole packet, SRTP
    /// tag included.
    ///
    /// Not in the W3C stats.
    pub retransmitted_rtp_bytes_received: u64,
    /// Bytes of the retransmitted RTP packets sent, with or without RTX. Whole packet, SRTP tag
    /// included.
    ///
    /// Not in the W3C stats.
    pub retransmitted_rtp_bytes_sent: u64,
    /// Bitrate of the bytes counted in `retransmitted_rtp_bytes_received`, in bits per second.
    ///
    /// Not in the W3C stats.
    pub recv_retransmitted_rtp_bitrate: u64,
    /// Bitrate of the bytes counted in `retransmitted_rtp_bytes_sent`, in bits per second.
    ///
    /// Not in the W3C stats.
    pub send_retransmitted_rtp_bitrate: u64,
    /// Bytes of the RTP probation packets sent by the bandwidth estimator. Whole packet, SRTP tag
    /// included.
    ///
    /// Not in the W3C stats.
    pub probation_rtp_bytes_sent: u64,
    /// Bitrate of the bytes counted in `probation_rtp_bytes_sent`, in bits per second.
    ///
    /// Not in the W3C stats.
    pub send_probation_rtp_bitrate: u64,
    /// Outgoing bitrate estimated by the bandwidth estimator, in bits per second, including IP,
    /// UDP or TCP headers and SRTP tag. `None` without estimation.
    ///
    /// W3C stats define it in 'candidate-pair'.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub available_outgoing_bitrate: Option<u64>,
    /// Incoming bitrate estimated by mediasoup, in bits per second, the one it announces to the
    /// sender in REMB. Only with RTP streams that carry the 'abs-send-time' header extension.
    ///
    /// W3C stats define it in 'candidate-pair'.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub available_incoming_bitrate: Option<u64>,
    /// Last round trip time measured with RTCP, in seconds. `None` until the first measurement.
    ///
    /// Not in the W3C stats. Their 'candidate-pair' has `currentRoundTripTime`, measured with
    /// STUN.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub round_trip_time: Option<f64>,
    /// ICE role. Only with ICE.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub ice_role: Option<IceRole>,
    /// Local ICE username fragment. Only with ICE.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub ice_local_username_fragment: Option<String>,
    /// ICE state. Only with ICE.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub ice_state: Option<IceState>,
    /// Id of the tuple stats object selected by ICE. Only with ICE, once a tuple is selected.
    ///
    /// Not in the W3C stats. It replaces their `selectedCandidatePairId`.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub selected_tuple_id: Option<String>,
    /// Times the tuple selected by ICE has changed, including going from none to one and back.
    /// Only with ICE.
    ///
    /// Not in the W3C stats. It replaces their `selectedCandidatePairChanges`.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub selected_tuple_changes: Option<u32>,
    /// DTLS state. Only with DTLS.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub dtls_state: Option<DtlsState>,
    /// DTLS role, `Unknown` until it is negotiated. Only with DTLS.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub dtls_role: Option<TransportStatsDtlsRole>,
    /// Negotiated DTLS version. Only with DTLS, after the handshake.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub tls_version: Option<TransportStatsTlsVersion>,
    /// Negotiated DTLS cipher suite, IANA name. Only with DTLS, after the handshake.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub dtls_cipher: Option<String>,
    /// Group used in the DTLS key exchange, IANA name. Only with DTLS, after the handshake.
    ///
    /// As in the W3C provisional stats. W3C stats also define it, but as the IANA value of the
    /// group (a number).
    ///
    /// See <https://w3c.github.io/webrtc-provisional-stats/> and
    /// <https://www.w3.org/TR/webrtc-stats/#dom-rtctransportstats-tlsgroup>.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub tls_group: Option<String>,
    /// Id of the local certificate stats object. Only with DTLS.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub local_certificate_id: Option<String>,
    /// Id of the remote certificate stats object. Only with DTLS, after the handshake.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub remote_certificate_id: Option<String>,
    /// DTLS-SRTP protection profile in use. `None` without SRTP.
    ///
    /// See <https://www.rfc-editor.org/rfc/rfc5764#section-4.1.2> and
    /// <https://www.rfc-editor.org/rfc/rfc7714#section-14.2>.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub srtp_cipher: Option<TransportStatsSrtpCipher>,
    /// State of the SCTP association. `None` without SCTP.
    ///
    /// Not in the W3C stats.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub sctp_state: Option<SctpState>,
}

/// DTLS role in [`TransportStats`].
#[derive(Debug, Copy, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum TransportStatsDtlsRole {
    /// DTLS client.
    Client,
    /// DTLS server.
    Server,
    /// Not negotiated yet.
    Unknown,
}

/// Negotiated DTLS version in [`TransportStats`], as the hexadecimal of its two bytes.
#[derive(Debug, Copy, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
pub enum TransportStatsTlsVersion {
    /// DTLS 1.2.
    #[serde(rename = "FEFD")]
    Fefd,
    /// DTLS 1.3.
    #[serde(rename = "FEFC")]
    Fefc,
}

/// DTLS-SRTP protection profile in [`TransportStats`].
#[derive(Debug, Copy, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
pub enum TransportStatsSrtpCipher {
    /// SRTP_AES128_CM_HMAC_SHA1_80.
    #[serde(rename = "SRTP_AES128_CM_HMAC_SHA1_80")]
    SrtpAes128CmHmacSha180,
    /// SRTP_AES128_CM_HMAC_SHA1_32.
    #[serde(rename = "SRTP_AES128_CM_HMAC_SHA1_32")]
    SrtpAes128CmHmacSha132,
    /// SRTP_AEAD_AES_128_GCM.
    #[serde(rename = "SRTP_AEAD_AES_128_GCM")]
    SrtpAeadAes128Gcm,
    /// SRTP_AEAD_AES_256_GCM.
    #[serde(rename = "SRTP_AEAD_AES_256_GCM")]
    SrtpAeadAes256Gcm,
}

/// Stats of a tuple of a transport, with its local and remote addresses and ports and its
/// protocol.
///
/// Not in the W3C stats. It replaces 'candidate-pair'.
#[derive(Debug, Clone, Eq, PartialEq, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct TupleStats {
    /// Identifier of the stats object, unique within its `get_stats()` result.
    pub id: String,
    /// Time at which the stats object was generated, in milliseconds since the Unix epoch.
    pub timestamp: i64,
    /// Id of the transport stats object.
    pub transport_id: String,
    /// Local IP, or the announced address if any.
    pub local_address: String,
    /// Local port.
    pub local_port: u16,
    /// Remote IP.
    pub remote_ip: IpAddr,
    /// Remote port.
    pub remote_port: u16,
    /// Transport protocol.
    pub protocol: TransportProtocol,
    /// Whether this tuple carries RTCP only. Only in a transport with RTCP not multiplexed.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub rtcp: Option<bool>,
}

/// Stats of a DTLS certificate of a WebRtcTransport, the local one or the one of the remote
/// endpoint.
///
/// See <https://www.w3.org/TR/webrtc-stats/#certificatestats-dict*>.
#[derive(Debug, Clone, Eq, PartialEq, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct CertificateStats {
    /// Identifier of the stats object, unique within its `get_stats()` result.
    pub id: String,
    /// Time at which the stats object was generated, in milliseconds since the Unix epoch.
    pub timestamp: i64,
    /// Fingerprint of the certificate.
    pub fingerprint: String,
    /// Hash function used to compute the fingerprint.
    pub fingerprint_algorithm: DtlsFingerprintAlgorithm,
    /// Certificate in DER format, encoded in base64.
    pub base64_certificate: String,
}

/// Stats of the SCTP association of a transport. Only present while the SCTP association is
/// connected.
///
/// Only in the W3C provisional stats.
///
/// See <https://w3c.github.io/webrtc-provisional-stats/#rtcsctptransportstats-dictionary>.
#[derive(Debug, Clone, PartialEq, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct SctpTransportStats {
    /// Identifier of the stats object, unique within its `get_stats()` result.
    pub id: String,
    /// Time at which the stats object was generated, in milliseconds since the Unix epoch.
    pub timestamp: i64,
    /// Id of the transport stats object.
    pub transport_id: String,
    /// State of the SCTP association. Always `Connected`.
    ///
    /// Not in the W3C provisional stats.
    pub state: SctpState,
    /// Smoothed round trip time, in seconds. `None` until the first round trip time measurement.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub smoothed_round_trip_time: Option<f64>,
    /// Congestion window, in bytes.
    pub congestion_window: u64,
    /// Receiver window last announced by the remote peer, in bytes.
    pub receiver_window: u32,
    /// Maximum size of an SCTP packet, in bytes. It doesn't include DTLS, TURN, UDP or IP
    /// headers.
    ///
    /// W3C provisional stats define it as the path MTU (`spinfo_mtu` in RFC 6458).
    pub mtu: u32,
    /// Number of DATA chunks sent and not acknowledged yet.
    pub unack_data: u64,
    /// SCTP packets sent.
    ///
    /// Not in the W3C provisional stats.
    pub packets_sent: u64,
    /// SCTP packets received.
    ///
    /// Not in the W3C provisional stats.
    pub packets_received: u64,
    /// Messages sent.
    ///
    /// Not in the W3C provisional stats.
    pub messages_sent: u64,
    /// Messages received.
    ///
    /// Not in the W3C provisional stats.
    pub messages_received: u64,
    /// SCTP packets that contain retransmitted DATA chunks.
    ///
    /// Not in the W3C provisional stats.
    pub retransmitted_packets_sent: u64,
    /// Bytes of retransmitted DATA chunks, including their chunk headers but not the SCTP packet
    /// headers.
    ///
    /// Not in the W3C provisional stats.
    pub retransmitted_bytes_sent: u64,
}

/// Stats of an RTP stream received by a Producer.
///
/// See <https://www.w3.org/TR/webrtc-stats/#inboundrtpstats-dict*>.
#[derive(Debug, Clone, PartialEq, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct InboundRtpStats {
    /// Identifier of the stats object, unique within its `get_stats()` result.
    pub id: String,
    /// Time at which the stats object was generated, in milliseconds since the Unix epoch.
    pub timestamp: i64,
    /// SSRC of the stream.
    pub ssrc: u32,
    /// Media kind of the stream.
    pub kind: MediaKind,
    /// Id of the transport stats object.
    pub transport_id: String,
    /// Id of the codec stats object of the stream.
    pub codec_id: String,
    /// Id of the 'remote-outbound-rtp' stats object of the stream. `None` until the first Sender
    /// Report is received.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub remote_id: Option<String>,
    /// MID of the Producer. `None` if it has none.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub mid: Option<String>,
    /// RID of the stream. `None` if it has none.
    ///
    /// Not in the W3C stats for 'inbound-rtp'.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub rid: Option<String>,
    /// SSRC of the RTX stream. `None` without RTX.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub rtx_ssrc: Option<u32>,
    /// RTP packets received, retransmissions included.
    pub packets_received: u64,
    /// RTP payload bytes of the packets received.
    pub bytes_received: u64,
    /// RTP header and padding bytes of the packets received.
    pub header_bytes_received: u64,
    /// Packets expected minus packets received.
    pub packets_lost: i64,
    /// Fraction of packets lost in the last interval, from 0 to 1.
    ///
    /// Not in the W3C stats for 'inbound-rtp'.
    pub fraction_lost: f64,
    /// Interarrival jitter, in seconds.
    pub jitter: f64,
    /// Packets discarded for arriving too late or too early, RTX included.
    ///
    /// W3C stats define it as the packets discarded by the jitter buffer.
    pub packets_discarded: u64,
    /// SRTP packets of this stream, RTX included, that failed to be decrypted. They are not
    /// counted in any other field. Always 0 without SRTP.
    ///
    /// Only in the W3C provisional stats.
    ///
    /// See <https://w3c.github.io/webrtc-provisional-stats/>.
    pub packets_failed_decryption: u64,
    /// Retransmitted packets received. `None` without RTX.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub retransmitted_packets_received: Option<u64>,
    /// Payload bytes of the retransmitted packets received. `None` without RTX.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub retransmitted_bytes_received: Option<u64>,
    /// Lost packets recovered by a retransmission.
    ///
    /// Only in the W3C provisional stats.
    ///
    /// See <https://w3c.github.io/webrtc-provisional-stats/>.
    pub packets_repaired: u64,
    /// NACK packets sent.
    pub nack_count: u64,
    /// PLI packets sent.
    pub pli_count: u64,
    /// FIR packets sent.
    pub fir_count: u64,
    /// Time at which the last packet was received, in milliseconds since the Unix epoch. `None`
    /// until the first packet.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub last_packet_received_timestamp: Option<i64>,
    /// V bit of the 'ssrc-audio-level' header extension in the last packet that carried it. Only
    /// present in audio streams.
    ///
    /// Only in the W3C provisional stats.
    ///
    /// See <https://w3c.github.io/webrtc-provisional-stats/>.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub voice_activity_flag: Option<bool>,
    /// Quality score of the stream, from 0 to 10.
    ///
    /// Not in the W3C stats.
    pub score: u8,
    /// Bitrate received, in bps.
    ///
    /// Not in the W3C stats.
    pub recv_bitrate: u64,
    /// Bitrate received by layer ('spatial.temporal'), in bps. Only present with several layers.
    ///
    /// Not in the W3C stats.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub recv_bitrate_by_layer: Option<BTreeMap<String, u64>>,
}

/// Stats of an RTP stream received by a Producer, as reported by its sender in RTCP Sender
/// Reports. Not present until the first Sender Report is received.
///
/// See <https://www.w3.org/TR/webrtc-stats/#remoteoutboundrtpstats-dict*>.
#[derive(Debug, Clone, PartialEq, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct RemoteOutboundRtpStats {
    /// Identifier of the stats object, unique within its `get_stats()` result.
    pub id: String,
    /// Time at which the stats object was generated, in milliseconds since the Unix epoch.
    pub timestamp: i64,
    /// SSRC of the stream.
    pub ssrc: u32,
    /// Media kind of the stream.
    pub kind: MediaKind,
    /// Id of the transport stats object.
    pub transport_id: String,
    /// Id of the codec stats object of the stream.
    pub codec_id: String,
    /// Id of the 'inbound-rtp' stats object of the stream.
    pub local_id: String,
    /// Packets sent, as reported in the last Sender Report.
    pub packets_sent: u64,
    /// Payload bytes sent, as reported in the last Sender Report.
    pub bytes_sent: u64,
    /// NTP time of the last Sender Report, in milliseconds since the Unix epoch. `None` if the
    /// sender reported no NTP time.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub remote_timestamp: Option<i64>,
    /// Sender Reports received.
    pub reports_sent: u64,
    /// Last round trip time measured from DLRR reports, in seconds. `None` until the first
    /// measurement.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub round_trip_time: Option<f64>,
    /// Sum of all the round trip times measured, in seconds. `None` until the first measurement.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub total_round_trip_time: Option<f64>,
    /// Number of round trip times measured. `None` until the first measurement.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub round_trip_time_measurements: Option<u64>,
}

/// Stats of an RTP stream sent by a Consumer.
///
/// See <https://www.w3.org/TR/webrtc-stats/#outboundrtpstats-dict*>.
#[derive(Debug, Clone, PartialEq, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct OutboundRtpStats {
    /// Identifier of the stats object, unique within its `get_stats()` result.
    pub id: String,
    /// Time at which the stats object was generated, in milliseconds since the Unix epoch.
    pub timestamp: i64,
    /// SSRC of the stream.
    pub ssrc: u32,
    /// Media kind of the stream.
    pub kind: MediaKind,
    /// Id of the transport stats object.
    pub transport_id: String,
    /// Id of the codec stats object of the stream.
    pub codec_id: String,
    /// Id of the 'remote-inbound-rtp' stats object of the stream. `None` until the first Receiver
    /// Report is received.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub remote_id: Option<String>,
    /// MID of the Consumer. `None` if it has none.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub mid: Option<String>,
    /// RID of the stream. `None` if it has none.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub rid: Option<String>,
    /// SSRC of the RTX stream. `None` without RTX.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub rtx_ssrc: Option<u32>,
    /// Whether the Consumer is sending the stream.
    pub active: bool,
    /// Scalability mode of the encoding of the stream. Only present in video streams.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub scalability_mode: Option<String>,
    /// Time at which the last packet was sent, in milliseconds since the Unix epoch. `None` until
    /// the first packet.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub last_packet_sent_timestamp: Option<i64>,
    /// V bit of the 'ssrc-audio-level' header extension in the last packet sent that carried it.
    /// Only present in audio streams.
    ///
    /// Only in the W3C provisional stats.
    ///
    /// See <https://w3c.github.io/webrtc-provisional-stats/>.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub voice_activity_flag: Option<bool>,
    /// RTP packets sent, retransmissions included.
    pub packets_sent: u64,
    /// RTP payload bytes of the packets sent.
    pub bytes_sent: u64,
    /// RTP header and padding bytes of the packets sent.
    pub header_bytes_sent: u64,
    /// Packets retransmitted because of NACK packets received.
    pub retransmitted_packets_sent: u64,
    /// Payload bytes of the packets retransmitted.
    pub retransmitted_bytes_sent: u64,
    /// Packets of this stream, retransmissions included, that the socket did not take when
    /// sending them.
    ///
    /// Only in the W3C provisional stats.
    ///
    /// See <https://w3c.github.io/webrtc-provisional-stats/>.
    pub packets_discarded_on_send: u64,
    /// Payload bytes of the same packets as `packets_discarded_on_send`.
    ///
    /// Only in the W3C provisional stats.
    ///
    /// See <https://w3c.github.io/webrtc-provisional-stats/>.
    pub bytes_discarded_on_send: u64,
    /// NACK packets received.
    pub nack_count: u64,
    /// PLI packets received.
    pub pli_count: u64,
    /// FIR packets received.
    pub fir_count: u64,
    /// Quality score of the stream, from 0 to 10.
    ///
    /// Not in the W3C stats.
    pub score: u8,
    /// Bitrate sent, in bps.
    ///
    /// Not in the W3C stats.
    pub send_bitrate: u64,
}

/// Stats of an RTP stream sent by a Consumer, as reported by its receiver in RTCP Receiver
/// Reports. The packets lost before reaching the Consumer are left out, so the losses are only
/// those between the Consumer and the receiver. Not present until the first Receiver Report is
/// received.
///
/// See <https://www.w3.org/TR/webrtc-stats/#remoteinboundrtpstats-dict*>.
#[derive(Debug, Clone, PartialEq, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct RemoteInboundRtpStats {
    /// Identifier of the stats object, unique within its `get_stats()` result.
    pub id: String,
    /// Time at which the stats object was generated, in milliseconds since the Unix epoch.
    pub timestamp: i64,
    /// SSRC of the stream.
    pub ssrc: u32,
    /// Media kind of the stream.
    pub kind: MediaKind,
    /// Id of the transport stats object.
    pub transport_id: String,
    /// Id of the codec stats object of the stream.
    pub codec_id: String,
    /// Id of the 'outbound-rtp' stats object of the stream.
    pub local_id: String,
    /// Packets the receiver got, out of the packets this stream sent.
    ///
    /// W3C stats derive it from the Receiver Reports as they are. Here it leaves out the packets
    /// lost before reaching the Consumer.
    pub packets_received: u64,
    /// Packets lost between the Consumer and the receiver.
    ///
    /// W3C stats take it from the Receiver Reports as they are. Here it leaves out the packets
    /// lost before reaching the Consumer, which the receiver also counts as lost.
    pub packets_lost: i64,
    /// Fraction of packets lost between the Consumer and the receiver in the last Receiver
    /// Report, from 0 to 1.
    ///
    /// W3C stats take it from the Receiver Reports as they are. Here it leaves out the packets
    /// lost before reaching the Consumer.
    pub fraction_lost: f64,
    /// Receiver Reports received.
    pub reports_received: u64,
    /// Interarrival jitter reported by the receiver, in seconds.
    pub jitter: f64,
    /// Last round trip time measured from Receiver Reports, in seconds. `None` until the first
    /// measurement.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub round_trip_time: Option<f64>,
    /// Sum of all the round trip times measured, in seconds. `None` until the first measurement.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub total_round_trip_time: Option<f64>,
    /// Number of round trip times measured. `None` until the first measurement.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub round_trip_time_measurements: Option<u64>,
}

/// Stats of a codec used by a Producer or a Consumer.
///
/// See <https://www.w3.org/TR/webrtc-stats/#codec-dict*>.
#[derive(Debug, Clone, Eq, PartialEq, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct CodecStats {
    /// Identifier of the stats object, unique within its `get_stats()` result.
    pub id: String,
    /// Time at which the stats object was generated, in milliseconds since the Unix epoch.
    pub timestamp: i64,
    /// Id of the transport stats object of the transport the codec is used in.
    pub transport_id: String,
    /// Payload type of the codec.
    pub payload_type: u8,
    /// Codec MIME media type/subtype, such as 'video/VP8'.
    pub mime_type: MimeType,
    /// Clock rate of the codec, in Hz.
    pub clock_rate: u32,
    /// Number of channels (mono=1, stereo=2). Only present in audio codecs.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub channels: Option<u8>,
    /// Codec parameters as in the 'a=fmtp' line of the SDP. `None` if the codec has no
    /// parameters.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub sdp_fmtp_line: Option<String>,
}

/// Stats of a DataProducer.
///
/// Not in the W3C stats. It replaces their 'data-channel'.
///
/// See <https://www.w3.org/TR/webrtc-stats/#dcstats-dict*>.
#[derive(Debug, Clone, Eq, PartialEq, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct DataProducerStats {
    /// Identifier of the stats object, unique within its `get_stats()` result.
    pub id: String,
    /// Time at which the stats object was generated, in milliseconds since the Unix epoch.
    pub timestamp: i64,
    /// Label of the DataProducer.
    pub label: String,
    /// Subprotocol of the DataProducer.
    pub protocol: String,
    /// SCTP stream id. `None` in DataProducers of type `Direct`.
    ///
    /// W3C stats name it `dataChannelIdentifier`.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub sctp_stream_id: Option<u16>,
    /// State of the SCTP association of the transport. `None` in DataProducers of type `Direct`.
    ///
    /// Not in the W3C stats. Their 'data-channel' has `state` instead, with the values of
    /// `RTCDataChannelState`.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub sctp_state: Option<SctpState>,
    /// Messages received.
    pub messages_received: u64,
    /// Bytes of the payload of the messages received.
    pub bytes_received: u64,
}

/// Stats of a DataConsumer.
///
/// Not in the W3C stats. It replaces their 'data-channel'.
///
/// See <https://www.w3.org/TR/webrtc-stats/#dcstats-dict*>.
#[derive(Debug, Clone, Eq, PartialEq, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct DataConsumerStats {
    /// Identifier of the stats object, unique within its `get_stats()` result.
    pub id: String,
    /// Time at which the stats object was generated, in milliseconds since the Unix epoch.
    pub timestamp: i64,
    /// Label of the DataConsumer.
    pub label: String,
    /// Subprotocol of the DataConsumer.
    pub protocol: String,
    /// SCTP stream id. `None` in DataConsumers of type `Direct`.
    ///
    /// W3C stats name it `dataChannelIdentifier`.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub sctp_stream_id: Option<u16>,
    /// State of the SCTP association of the transport. `None` in DataConsumers of type `Direct`.
    ///
    /// Not in the W3C stats. Their 'data-channel' has `state` instead, with the values of
    /// `RTCDataChannelState`.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub sctp_state: Option<SctpState>,
    /// Messages sent.
    pub messages_sent: u64,
    /// Bytes of the payload of the messages sent.
    pub bytes_sent: u64,
    /// Bytes queued in the SCTP stream, not sent yet.
    ///
    /// Not in the W3C stats.
    pub buffered_amount: u32,
}

/// Any stats object.
#[derive(Debug, Clone, PartialEq, Deserialize, Serialize)]
#[serde(tag = "type", rename_all = "kebab-case")]
#[non_exhaustive]
pub enum Stats {
    /// Stats of a transport.
    Transport(TransportStats),
    /// Stats of a tuple of a transport.
    Tuple(TupleStats),
    /// Stats of a DTLS certificate of a WebRtcTransport.
    Certificate(CertificateStats),
    /// Stats of an RTP stream received by a Producer.
    InboundRtp(InboundRtpStats),
    /// Stats of an RTP stream received by a Producer, as reported by its sender in RTCP Sender
    /// Reports.
    RemoteOutboundRtp(RemoteOutboundRtpStats),
    /// Stats of an RTP stream sent by a Consumer.
    OutboundRtp(OutboundRtpStats),
    /// Stats of an RTP stream sent by a Consumer, as reported by its receiver in RTCP Receiver
    /// Reports.
    RemoteInboundRtp(RemoteInboundRtpStats),
    /// Stats of a codec used by a Producer or a Consumer.
    Codec(CodecStats),
    /// Stats of the SCTP association of a transport.
    SctpTransport(SctpTransportStats),
    /// Stats of a DataProducer.
    DataProducer(DataProducerStats),
    /// Stats of a DataConsumer.
    DataConsumer(DataConsumerStats),
}
