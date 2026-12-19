//! Consumer types.

use crate::producer_types::ProducerType;
use crate::rtp_types::RtpPacketDump;
use serde::{Deserialize, Serialize};

/// Consumer type.
#[derive(Debug, Copy, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum ConsumerType {
    /// A single RTP stream is sent with no spatial/temporal layers.
    Simple,
    /// Two or more RTP streams are sent, each of them with one or more temporal layers.
    Simulcast,
    /// A single RTP stream is sent with spatial/temporal layers.
    Svc,
    /// Special type for consumers created on a `PipeTransport`.
    Pipe,
}

impl From<ProducerType> for ConsumerType {
    fn from(producer_type: ProducerType) -> Self {
        match producer_type {
            ProducerType::Simple => ConsumerType::Simple,
            ProducerType::Simulcast => ConsumerType::Simulcast,
            ProducerType::Svc => ConsumerType::Svc,
        }
    }
}

/// Score of consumer and corresponding producer.
#[derive(Debug, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct ConsumerScore {
    /// The score of the RTP stream of the consumer (from 0 to 10) representing its transmission
    /// quality.
    pub score: u8,
    /// The score of the currently selected RTP stream of the producer (from 0 to 10) representing
    /// its transmission quality.
    pub producer_score: u8,
    /// The scores of all RTP streams in the producer ordered by encoding (just useful when the
    /// producer uses simulcast).
    pub producer_scores: Vec<u8>,
}

/// Spatial/temporal layers of the consumer.
#[derive(Debug, Copy, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct ConsumerLayers {
    /// The spatial layer index (from 0 to N).
    pub spatial_layer: u8,
    /// The temporal layer index (from 0 to N).
    #[serde(skip_serializing_if = "Option::is_none")]
    pub temporal_layer: Option<u8>,
}

/// Valid types for "trace" event.
#[derive(Debug, Copy, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum ConsumerTraceEventType {
    /// RTP packet.
    Rtp,
    /// RTP video keyframe packet.
    KeyFrame,
    /// RTCP NACK packet.
    Nack,
    /// RTCP PLI packet.
    Pli,
    /// RTCP FIR packet.
    Fir,
}

/// "trace" event direction.
#[derive(Debug, Copy, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum ConsumerTraceEventDirection {
    /// In.
    In,
    /// Out.
    Out,
}

/// RTP packet info in "trace" event.
#[derive(Debug, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct ConsumerRtpTraceInfo {
    /// RTP packet.
    pub rtp_packet: RtpPacketDump,
    /// Whether this is an RTX packet.
    pub is_rtx: bool,
}

/// RTP video keyframe packet info in "trace" event.
#[derive(Debug, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct ConsumerKeyFrameTraceInfo {
    /// RTP packet.
    pub rtp_packet: RtpPacketDump,
    /// Whether this is an RTX packet.
    pub is_rtx: bool,
}

/// RTCP PLI info in "trace" event.
#[derive(Debug, Copy, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
pub struct ConsumerPliTraceInfo {
    /// SSRC.
    pub ssrc: u32,
}

/// RTCP FIR info in "trace" event.
#[derive(Debug, Copy, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
pub struct ConsumerFirTraceInfo {
    /// SSRC.
    pub ssrc: u32,
}

/// "trace" event data.
#[derive(Debug, Clone, Deserialize, Serialize)]
#[serde(tag = "type", rename_all = "lowercase")]
pub enum ConsumerTraceEventData {
    /// RTP packet.
    Rtp {
        /// Event timestamp (ms since the Unix epoch).
        timestamp: u64,
        /// Event direction.
        direction: ConsumerTraceEventDirection,
        /// RTP packet info.
        info: ConsumerRtpTraceInfo,
    },
    /// RTP video keyframe packet.
    KeyFrame {
        /// Event timestamp (ms since the Unix epoch).
        timestamp: u64,
        /// Event direction.
        direction: ConsumerTraceEventDirection,
        /// RTP video keyframe packet info.
        info: ConsumerKeyFrameTraceInfo,
    },
    /// RTCP NACK packet.
    Nack {
        /// Event timestamp (ms since the Unix epoch).
        timestamp: u64,
        /// Event direction.
        direction: ConsumerTraceEventDirection,
    },
    /// RTCP PLI packet.
    Pli {
        /// Event timestamp (ms since the Unix epoch).
        timestamp: u64,
        /// Event direction.
        direction: ConsumerTraceEventDirection,
        /// RTCP PLI info.
        info: ConsumerPliTraceInfo,
    },
    /// RTCP FIR packet.
    Fir {
        /// Event timestamp (ms since the Unix epoch).
        timestamp: u64,
        /// Event direction.
        direction: ConsumerTraceEventDirection,
        /// RTCP FIR info.
        info: ConsumerFirTraceInfo,
    },
}
