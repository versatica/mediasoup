//! Stats objects, as returned by the `get_stats()` methods.

use crate::data_structures::SctpState;
use crate::rtp_parameters::{MediaKind, MimeType};
use serde::{Deserialize, Serialize};
use std::collections::BTreeMap;

/// Any stats object.
#[derive(Debug, Clone, PartialEq, Deserialize, Serialize)]
#[serde(tag = "type", rename_all = "kebab-case")]
#[non_exhaustive]
pub enum Stats {
    /// Stats of the SCTP association of a transport.
    SctpTransport(SctpTransportStats),
    /// Stats of an RTP stream received by a producer.
    InboundRtp(InboundRtpStats),
    /// What the sender of an RTP stream received by a producer reports in its
    /// Sender Reports.
    RemoteOutboundRtp(RemoteOutboundRtpStats),
    /// Stats of an RTP stream sent by a consumer.
    OutboundRtp(OutboundRtpStats),
    /// What the receiver of an RTP stream sent by a consumer reports in its
    /// Receiver Reports.
    RemoteInboundRtp(RemoteInboundRtpStats),
    /// Stats of a codec used by a producer or a consumer.
    Codec(CodecStats),
    /// Stats of a data producer.
    DataProducer(DataProducerStats),
    /// Stats of a data consumer.
    DataConsumer(DataConsumerStats),
}

/// Stats of the SCTP association of a transport. Only present while the SCTP
/// association is connected.
///
/// Not in the standard yet.
///
/// See <https://w3c.github.io/webrtc-provisional-stats/#rtcsctptransportstats-dictionary>.
#[derive(Debug, Clone, PartialEq, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct SctpTransportStats {
    /// Identifier of the stats object, unique within its `get_stats()` result.
    pub id: String,
    /// Time at which the stats object was generated, in milliseconds since the
    /// Unix epoch.
    pub timestamp: i64,
    /// Id of the transport stats object.
    pub transport_id: String,
    /// State of the SCTP association. Always connected.
    pub state: SctpState,
    /// Smoothed round trip time, in seconds. `None` until the first round trip
    /// time measurement.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub smoothed_round_trip_time: Option<f64>,
    /// Congestion window, in bytes.
    pub congestion_window: u64,
    /// Receiver window last announced by the remote peer, in bytes.
    pub receiver_window: u32,
    /// Maximum size of an SCTP packet, in bytes. It doesn't include DTLS, TURN,
    /// UDP or IP headers.
    ///
    /// W3C defines it as the path MTU (`spinfo_mtu` in RFC 6458).
    pub mtu: u32,
    /// Number of DATA chunks sent and not acknowledged yet.
    pub unack_data: u64,
    /// SCTP packets sent.
    pub packets_sent: u64,
    /// SCTP packets received.
    pub packets_received: u64,
    /// Messages sent.
    pub messages_sent: u64,
    /// Messages received.
    pub messages_received: u64,
    /// SCTP packets that contain retransmitted DATA chunks.
    pub retransmitted_packets_sent: u64,
    /// Bytes of retransmitted DATA chunks, including their chunk headers but
    /// not the SCTP packet headers.
    pub retransmitted_bytes_sent: u64,
}

/// Stats of an RTP stream received by a producer.
///
/// See <https://www.w3.org/TR/webrtc-stats/#inboundrtpstats-dict*>.
#[derive(Debug, Clone, PartialEq, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct InboundRtpStats {
    /// Identifier of the stats object, unique within its `get_stats()` result.
    pub id: String,
    /// Time at which the stats object was generated, in milliseconds since the
    /// Unix epoch.
    pub timestamp: i64,
    /// SSRC of the stream.
    pub ssrc: u32,
    /// Media kind of the stream.
    pub kind: MediaKind,
    /// Id of the transport stats object.
    pub transport_id: String,
    /// Id of the codec stats object of the stream.
    pub codec_id: String,
    /// Id of the remote-outbound-rtp stats object of the stream. `None` until
    /// the first Sender Report is received.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub remote_id: Option<String>,
    /// MID of the producer. `None` if it has none.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub mid: Option<String>,
    /// RID of the stream. `None` if it has none.
    ///
    /// Not in the standard for inbound-rtp.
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
    /// Not in the standard for inbound-rtp.
    pub fraction_lost: f64,
    /// Interarrival jitter, in seconds.
    pub jitter: f64,
    /// Packets discarded for arriving too late or too early, RTX included.
    ///
    /// W3C defines it as the packets discarded by the jitter buffer.
    pub packets_discarded: u64,
    /// Retransmitted packets received. `None` without RTX.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub retransmitted_packets_received: Option<u64>,
    /// Payload bytes of the retransmitted packets received. `None` without RTX.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub retransmitted_bytes_received: Option<u64>,
    /// Lost packets recovered by a retransmission.
    pub packets_repaired: u64,
    /// NACK packets sent.
    pub nack_count: u64,
    /// PLI packets sent.
    pub pli_count: u64,
    /// FIR packets sent.
    pub fir_count: u64,
    /// Time at which the last packet was received, in milliseconds since the
    /// Unix epoch. `None` until the first packet.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub last_packet_received_timestamp: Option<i64>,
    /// V bit of the `ssrc-audio-level` header extension in the last packet that
    /// carried it. `None` in video streams.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub voice_activity_flag: Option<bool>,
    /// Quality score of the stream, from 0 to 10.
    ///
    /// Not in the standard.
    pub score: u8,
    /// Bitrate received, in bps.
    ///
    /// Not in the standard.
    pub bitrate: u64,
    /// Bitrate received by layer (`spatial.temporal`), in bps. `None` with a
    /// single layer.
    ///
    /// Not in the standard.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub bitrate_by_layer: Option<BTreeMap<String, u64>>,
}

/// What the sender of an RTP stream received by a producer reports in its Sender
/// Reports. Not present until the first Sender Report is received.
///
/// See <https://www.w3.org/TR/webrtc-stats/#remoteoutboundrtpstats-dict*>.
#[derive(Debug, Clone, PartialEq, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct RemoteOutboundRtpStats {
    /// Identifier of the stats object, unique within its `get_stats()` result.
    pub id: String,
    /// Time at which the stats object was generated, in milliseconds since the
    /// Unix epoch.
    pub timestamp: i64,
    /// SSRC of the stream.
    pub ssrc: u32,
    /// Media kind of the stream.
    pub kind: MediaKind,
    /// Id of the transport stats object.
    pub transport_id: String,
    /// Id of the codec stats object of the stream.
    pub codec_id: String,
    /// Id of the inbound-rtp stats object of the stream.
    pub local_id: String,
    /// Packets sent, as reported in the last Sender Report.
    pub packets_sent: u64,
    /// Payload bytes sent, as reported in the last Sender Report.
    pub bytes_sent: u64,
    /// NTP time of the last Sender Report, in milliseconds since the Unix epoch.
    /// `None` if the sender reported no NTP time.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub remote_timestamp: Option<i64>,
    /// Sender Reports received.
    pub reports_sent: u64,
    /// Last round trip time measured from DLRR reports, in seconds. `None` until
    /// the first measurement.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub round_trip_time: Option<f64>,
    /// Sum of all the round trip times measured, in seconds. `None` until the
    /// first measurement.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub total_round_trip_time: Option<f64>,
    /// Number of round trip times measured. `None` until the first measurement.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub round_trip_time_measurements: Option<u64>,
}

/// Stats of an RTP stream sent by a consumer.
///
/// See <https://www.w3.org/TR/webrtc-stats/#outboundrtpstats-dict*>.
#[derive(Debug, Clone, PartialEq, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct OutboundRtpStats {
    /// Identifier of the stats object, unique within its `get_stats()` result.
    pub id: String,
    /// Time at which the stats object was generated, in milliseconds since the
    /// Unix epoch.
    pub timestamp: i64,
    /// SSRC of the stream.
    pub ssrc: u32,
    /// Media kind of the stream.
    pub kind: MediaKind,
    /// Id of the transport stats object.
    pub transport_id: String,
    /// Id of the codec stats object of the stream.
    pub codec_id: String,
    /// Id of the remote-inbound-rtp stats object of the stream. `None` until the
    /// first Receiver Report is received.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub remote_id: Option<String>,
    /// MID of the consumer. `None` if it has none.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub mid: Option<String>,
    /// RID of the stream. `None` if it has none.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub rid: Option<String>,
    /// SSRC of the RTX stream. `None` without RTX.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub rtx_ssrc: Option<u32>,
    /// Whether the consumer is sending the stream.
    pub active: bool,
    /// Scalability mode of the encoding of the stream. `None` in audio streams.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub scalability_mode: Option<String>,
    /// Time at which the last packet was sent, in milliseconds since the Unix
    /// epoch. `None` until the first packet.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub last_packet_sent_timestamp: Option<i64>,
    /// V bit of the `ssrc-audio-level` header extension in the last packet sent
    /// that carried it. `None` in video streams.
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
    /// NACK packets received.
    pub nack_count: u64,
    /// PLI packets received.
    pub pli_count: u64,
    /// FIR packets received.
    pub fir_count: u64,
    /// Quality score of the stream, from 0 to 10.
    ///
    /// Not in the standard.
    pub score: u8,
    /// Bitrate sent, in bps.
    ///
    /// Not in the standard.
    pub bitrate: u64,
}

/// What the receiver of an RTP stream sent by a consumer reports in its
/// Receiver Reports. Not present until the first Receiver Report is received.
///
/// See <https://www.w3.org/TR/webrtc-stats/#remoteinboundrtpstats-dict*>.
#[derive(Debug, Clone, PartialEq, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct RemoteInboundRtpStats {
    /// Identifier of the stats object, unique within its `get_stats()` result.
    pub id: String,
    /// Time at which the stats object was generated, in milliseconds since the
    /// Unix epoch.
    pub timestamp: i64,
    /// SSRC of the stream.
    pub ssrc: u32,
    /// Media kind of the stream.
    pub kind: MediaKind,
    /// Id of the transport stats object.
    pub transport_id: String,
    /// Id of the codec stats object of the stream.
    pub codec_id: String,
    /// Id of the outbound-rtp stats object of the stream.
    pub local_id: String,
    /// Packets the receiver got, out of the packets this stream sent.
    ///
    /// W3C derives it from the Receiver Reports as they are. Here it leaves out
    /// the packets lost before reaching the consumer.
    pub packets_received: u64,
    /// Packets lost between the consumer and the receiver.
    ///
    /// W3C takes it from the Receiver Reports as they are. Here it leaves out the
    /// packets lost before reaching the consumer, which the receiver also counts
    /// as lost.
    pub packets_lost: i64,
    /// Fraction of packets lost between the consumer and the receiver in the last
    /// Receiver Report, from 0 to 1.
    ///
    /// W3C takes it from the Receiver Reports as they are. Here it leaves out the
    /// packets lost before reaching the consumer.
    pub fraction_lost: f64,
    /// Receiver Reports received.
    pub reports_received: u64,
    /// Interarrival jitter reported by the receiver, in seconds.
    pub jitter: f64,
    /// Last round trip time measured from Receiver Reports, in seconds. `None`
    /// until the first measurement.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub round_trip_time: Option<f64>,
    /// Sum of all the round trip times measured, in seconds. `None` until the
    /// first measurement.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub total_round_trip_time: Option<f64>,
    /// Number of round trip times measured. `None` until the first measurement.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub round_trip_time_measurements: Option<u64>,
}

/// Stats of a codec used by a producer or a consumer.
///
/// See <https://www.w3.org/TR/webrtc-stats/#codec-dict*>.
#[derive(Debug, Clone, Eq, PartialEq, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct CodecStats {
    /// Identifier of the stats object, unique within its `get_stats()` result.
    pub id: String,
    /// Time at which the stats object was generated, in milliseconds since the
    /// Unix epoch.
    pub timestamp: i64,
    /// Id of the transport stats object of the transport the codec is used in.
    pub transport_id: String,
    /// Payload type of the codec.
    pub payload_type: u8,
    /// Codec MIME media type/subtype.
    pub mime_type: MimeType,
    /// Clock rate of the codec, in Hz.
    pub clock_rate: u32,
    /// Number of channels (mono=1, stereo=2). `None` in video codecs.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub channels: Option<u8>,
    /// Codec parameters as in the `a=fmtp` line of the SDP. `None` if the codec
    /// has no parameters.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub sdp_fmtp_line: Option<String>,
}

/// Stats of a data producer.
#[derive(Debug, Clone, Eq, PartialEq, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct DataProducerStats {
    /// Identifier of the stats object, unique within its `get_stats()` result.
    pub id: String,
    /// Time at which the stats object was generated, in milliseconds since the
    /// Unix epoch.
    pub timestamp: i64,
    /// Label of the data producer.
    pub label: String,
    /// Protocol of the data producer.
    pub protocol: String,
    /// SCTP stream id. `None` in data producers of type direct.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub sctp_stream_id: Option<u16>,
    /// State of the SCTP association of the transport. `None` in data producers
    /// of type direct.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub sctp_state: Option<SctpState>,
    /// Messages received.
    pub messages_received: u64,
    /// Bytes of payload received.
    pub bytes_received: u64,
}

/// Stats of a data consumer.
#[derive(Debug, Clone, Eq, PartialEq, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct DataConsumerStats {
    /// Identifier of the stats object, unique within its `get_stats()` result.
    pub id: String,
    /// Time at which the stats object was generated, in milliseconds since the
    /// Unix epoch.
    pub timestamp: i64,
    /// Label of the data consumer.
    pub label: String,
    /// Protocol of the data consumer.
    pub protocol: String,
    /// SCTP stream id. `None` in data consumers of type direct.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub sctp_stream_id: Option<u16>,
    /// State of the SCTP association of the transport. `None` in data consumers
    /// of type direct.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub sctp_state: Option<SctpState>,
    /// Messages sent.
    pub messages_sent: u64,
    /// Bytes of payload sent.
    pub bytes_sent: u64,
    /// Bytes queued in the SCTP stream, not sent yet.
    pub buffered_amount: u32,
}
