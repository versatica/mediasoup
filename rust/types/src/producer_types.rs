//! Producer types.

use crate::rtp_types::RtpPacketDump;
use serde::{Deserialize, Serialize};
use serde_repr::{Deserialize_repr, Serialize_repr};

/// Producer type.
#[derive(Debug, Copy, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum ProducerType {
    /// A single RTP stream is received with no spatial/temporal layers.
    Simple,
    /// Two or more RTP streams are received, each of them with one or more temporal layers.
    Simulcast,
    /// A single RTP stream is received with spatial/temporal layers.
    Svc,
}

/// Score of the RTP stream in the producer representing its transmission quality.
#[derive(Debug, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct ProducerScore {
    /// Index of the RTP stream in the `encodings` of the producer's RTP parameters.
    pub encoding_idx: u32,
    /// SSRC of the RTP stream.
    pub ssrc: u32,
    /// RID of the RTP stream.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub rid: Option<String>,
    /// The score of the RTP stream (from 0 to 10) representing the transmission quality.
    pub score: u8,
}

/// Rotation angle.
#[derive(Debug, Copy, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize_repr, Serialize_repr)]
#[repr(u16)]
pub enum Rotation {
    /// 0.
    None = 0,
    /// 90 (clockwise).
    Clockwise = 90,
    /// 180.
    Rotate180 = 180,
    /// 270 (90 counter-clockwise).
    CounterClockwise = 270,
}

/// As documented in
/// [WebRTC Video Processing and Codec Requirements](https://tools.ietf.org/html/rfc7742#section-4).
#[derive(Debug, Copy, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
pub struct ProducerVideoOrientation {
    /// Whether the source is a video camera.
    pub camera: bool,
    /// Whether the video source is flipped.
    pub flip: bool,
    /// Rotation degrees.
    pub rotation: Rotation,
}

/// Valid types for "trace" event.
#[derive(Debug, Copy, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum ProducerTraceEventType {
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
    /// RTCP Sender Report.
    SR,
}

/// "trace" event direction.
#[derive(Debug, Copy, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum ProducerTraceEventDirection {
    /// In.
    In,
    /// Out.
    Out,
}

/// RTP packet info in "trace" event.
#[derive(Debug, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct ProducerRtpTraceInfo {
    /// RTP packet.
    pub rtp_packet: RtpPacketDump,
    /// Whether this is an RTX packet.
    pub is_rtx: bool,
}

/// RTP video keyframe packet info in "trace" event.
#[derive(Debug, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct ProducerKeyFrameTraceInfo {
    /// RTP packet.
    pub rtp_packet: RtpPacketDump,
    /// Whether this is an RTX packet.
    pub is_rtx: bool,
}

/// RTCP PLI info in "trace" event.
#[derive(Debug, Copy, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
pub struct ProducerPliTraceInfo {
    /// SSRC.
    pub ssrc: u32,
}

/// RTCP FIR info in "trace" event.
#[derive(Debug, Copy, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
pub struct ProducerFirTraceInfo {
    /// SSRC.
    pub ssrc: u32,
}

/// RTCP Sender Report info in "trace" event.
#[derive(Debug, Copy, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct ProducerSrTraceInfo {
    /// SSRC.
    pub ssrc: u32,
    /// NTP timestamp, most significant word.
    pub ntp_sec: u32,
    /// NTP timestamp, least significant word.
    pub ntp_frac: u32,
    /// RTP timestamp.
    pub rtp_ts: u32,
    /// Sender's packet count.
    pub packet_count: u32,
    /// Sender's octet count.
    pub octet_count: u32,
}

/// "trace" event data.
#[derive(Debug, Clone, Deserialize, Serialize)]
#[serde(tag = "type", rename_all = "lowercase")]
pub enum ProducerTraceEventData {
    /// RTP packet.
    Rtp {
        /// Event timestamp (ms since the Unix epoch).
        timestamp: u64,
        /// Event direction.
        direction: ProducerTraceEventDirection,
        /// RTP packet info.
        info: ProducerRtpTraceInfo,
    },
    /// RTP video keyframe packet.
    KeyFrame {
        /// Event timestamp (ms since the Unix epoch).
        timestamp: u64,
        /// Event direction.
        direction: ProducerTraceEventDirection,
        /// RTP video keyframe packet info.
        info: ProducerKeyFrameTraceInfo,
    },
    /// RTCP NACK packet.
    Nack {
        /// Event timestamp (ms since the Unix epoch).
        timestamp: u64,
        /// Event direction.
        direction: ProducerTraceEventDirection,
    },
    /// RTCP PLI packet.
    Pli {
        /// Event timestamp (ms since the Unix epoch).
        timestamp: u64,
        /// Event direction.
        direction: ProducerTraceEventDirection,
        /// RTCP PLI info.
        info: ProducerPliTraceInfo,
    },
    /// RTCP FIR packet.
    Fir {
        /// Event timestamp (ms since the Unix epoch).
        timestamp: u64,
        /// Event direction.
        direction: ProducerTraceEventDirection,
        /// RTCP FIR info.
        info: ProducerFirTraceInfo,
    },
    /// RTCP Sender Report.
    Sr {
        /// Event timestamp (ms since the Unix epoch).
        timestamp: u64,
        /// Event direction.
        direction: ProducerTraceEventDirection,
        /// RTCP Sender Report info.
        info: ProducerSrTraceInfo,
    },
}
