//! SCTP types.

use serde::{Deserialize, Serialize};

/// SCTP state.
#[derive(Debug, Copy, Clone, Ord, PartialOrd, Eq, PartialEq, Hash, Deserialize, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum SctpState {
    /// New.
    New,
    /// Connecting.
    Connecting,
    /// Connected.
    Connected,
    /// Failed.
    Failed,
    /// Closed.
    Closed,
}

/// SCTP Zero Checksum (RFC 9653) alternate error detection method announced to the remote SCTP
/// endpoint. The CRC32c checksum is only skipped if the remote endpoint announces the same method.
#[derive(Debug, Copy, Clone, Ord, PartialOrd, Eq, PartialEq, Hash, Deserialize, Serialize)]
#[serde(rename_all = "kebab-case")]
pub enum SctpZeroChecksum {
    /// SCTP over DTLS, as defined in RFC 9653.
    SctpOverDtls,
    /// mediasoup specific method (not assigned by IANA), only meant to be used between mediasoup
    /// endpoints over a trusted network path (such as localhost).
    TrustedNetwork,
    /// Zero Checksum is not announced.
    None,
}

/// SCTP parameters.
#[derive(Debug, Copy, Clone, Ord, PartialOrd, Eq, PartialEq, Hash, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct SctpParameters {
    /// SCTP source port of the transport.
    pub port: u16,
    /// Maximum size for SCTP messages sent by DataConsumers (in bytes).
    pub max_send_message_size: u32,
    /// Maximum size for SCTP messages received by DataProducers (in bytes).
    pub max_receive_message_size: u32,
    /// Maximum SCTP send buffer used by DataConsumers (in bytes).
    pub send_buffer_size: u32,
    /// Per stream send queue size limit. Similar to `send_buffer_size`, but limiting the size of
    /// individual streams.
    pub per_stream_send_queue_limit: u32,
    /// Maximum received window buffer size (in bytes).
    pub max_receiver_window_buffer_size: u32,
    /// Whether this is a WebRTC DataChannel based SCTP association. Only `true` in WebRTC
    /// transports.
    pub is_data_channel: bool,
}

/// SCTP negotiated capabilities.
#[derive(Debug, Copy, Clone, Ord, PartialOrd, Eq, PartialEq, Hash, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct SctpNegotiatedCapabilities {
    /// Negotiated maximum number of outbound streams.
    pub negotiated_max_outbound_streams: u16,
    /// Negotiated maximum number of inbound streams.
    pub negotiated_max_inbound_streams: u16,
}

/// SCTP stream parameters describe the reliability of a certain SCTP stream. If `ordered` is true
/// then `max_packet_life_time` and `max_retransmits` must be unset. If `ordered` is false, only
/// one of `max_packet_life_time` or `max_retransmits` can be set.
#[derive(Debug, Copy, Clone, Ord, PartialOrd, Eq, PartialEq, Hash, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct SctpStreamParameters {
    /// SCTP stream id.
    pub stream_id: u16,
    /// Whether data messages must be received in order. If true the messages will be sent
    /// reliably.
    pub ordered: bool,
    /// When `ordered` is false indicates the time (in milliseconds) after which a SCTP packet will
    /// stop being retransmitted.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub max_packet_life_time: Option<u16>,
    /// When `ordered` is false indicates the maximum number of times a packet will be
    /// retransmitted.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub max_retransmits: Option<u16>,
}

impl SctpStreamParameters {
    /// SCTP stream id.
    #[must_use]
    pub fn stream_id(&self) -> u16 {
        self.stream_id
    }

    /// Whether data messages must be received in order. If true the messages will be sent
    /// reliably.
    #[must_use]
    pub fn ordered(&self) -> bool {
        self.ordered
    }

    /// When `ordered` is false indicates the time (in milliseconds) after which a SCTP packet will
    /// stop being retransmitted.
    #[must_use]
    pub fn max_packet_life_time(&self) -> Option<u16> {
        self.max_packet_life_time
    }

    /// When `ordered` is false indicates the maximum number of times a packet will be
    /// retransmitted.
    #[must_use]
    pub fn max_retransmits(&self) -> Option<u16> {
        self.max_retransmits
    }

    /// Messages will be sent reliably in order.
    #[must_use]
    pub fn new_ordered(stream_id: u16) -> Self {
        Self {
            stream_id,
            ordered: true,
            max_packet_life_time: None,
            max_retransmits: None,
        }
    }

    /// Messages will be sent unreliably with time (in milliseconds) after which a SCTP packet will
    /// stop being retransmitted.
    #[must_use]
    pub fn new_unordered_with_life_time(stream_id: u16, max_packet_life_time: u16) -> Self {
        Self {
            stream_id,
            ordered: false,
            max_packet_life_time: Some(max_packet_life_time),
            max_retransmits: None,
        }
    }

    /// Messages will be sent unreliably with a limited number of retransmission attempts.
    #[must_use]
    pub fn new_unordered_with_retransmits(stream_id: u16, max_retransmits: u16) -> Self {
        Self {
            stream_id,
            ordered: false,
            max_packet_life_time: None,
            max_retransmits: Some(max_retransmits),
        }
    }
}
