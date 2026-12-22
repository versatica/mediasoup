//! Transport types.

use crate::data_producer_types::DataProducerId;
use crate::producer_types::ProducerId;
use crate::rtp_types::RtpPacketDump;
use nohash_hasher::IntMap;
use serde::{Deserialize, Serialize};
use std::collections::HashMap;
use std::net::IpAddr;
use std::ops::RangeInclusive;

uuid_based_wrapper_type!(
    /// Transport identifier.
    TransportId
);

/// Transport type.
#[derive(Debug, Copy, Clone, Ord, PartialOrd, Eq, PartialEq, Hash, Deserialize, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum TransportType {
    /// WebRTC transport.
    WebRtc,
    /// Plain transport.
    Plain,
    /// Pipe transport.
    Pipe,
    /// Direct transport.
    Direct,
}

/// Transport listen info.
#[derive(Debug, Clone, Eq, PartialEq, Hash, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct TransportListenInfo {
    /// Network protocol.
    pub protocol: TransportProtocol,
    /// Listening IPv4 or IPv6.
    pub ip: IpAddr,
    /// Announced IPv4, IPv6 or hostname (useful when running mediasoup behind NAT with private
    /// IP).
    #[serde(skip_serializing_if = "Option::is_none")]
    pub announced_address: Option<String>,
    /// In transports with ICE candidates, this field determines whether to also expose an ICE
    /// candidate with the IP of the `ip` field when `announced_address` is given.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub expose_internal_ip: Option<bool>,
    /// Listening port.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub port: Option<u16>,
    /// Listening port range. If given then `port` will be ignored.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub port_range: Option<RangeInclusive<u16>>,
    /// Socket flags.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub flags: Option<TransportSocketFlags>,
    /// Send buffer size (bytes).
    #[serde(skip_serializing_if = "Option::is_none")]
    pub send_buffer_size: Option<u32>,
    /// Recv buffer size (bytes).
    #[serde(skip_serializing_if = "Option::is_none")]
    pub recv_buffer_size: Option<u32>,
    /// Time (in milliseconds) given to an accepted TCP connection to become an ICE tuple before it
    /// is closed. If 0, it is never closed for that reason. Ignored if `protocol` is `Udp`.
    /// Default 10000.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub tcp_validation_timeout_ms: Option<u32>,
}

/// Transport protocol.
#[derive(Debug, Copy, Clone, Ord, PartialOrd, Eq, PartialEq, Hash, Deserialize, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum TransportProtocol {
    /// UDP.
    Udp,
    /// TCP.
    Tcp,
}

/// UDP/TCP socket flags.
#[derive(
    Debug, Default, Copy, Clone, Ord, PartialOrd, Eq, PartialEq, Hash, Deserialize, Serialize,
)]
#[serde(rename_all = "camelCase")]
pub struct TransportSocketFlags {
    /// Disable dual-stack support so only IPv6 is used (only if `ip` is IPv6).
    #[serde(skip_serializing_if = "Option::is_none")]
    pub ipv6_only: Option<bool>,
    /// Make different transports bind to the same IP and port (only for UDP). Useful for
    /// multicast scenarios with plain transport. Use with caution.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub udp_reuse_port: Option<bool>,
}

/// Tuple of local IP/port/protocol + optional remote IP/port.
///
/// Both `remote_ip` and `remote_port` are unset until the media address of the remote endpoint is
/// known, which happens after calling `transport.connect()` in `PlainTransport` and
/// `PipeTransport`, or via dynamic detection as it happens in `WebRtcTransport` (in which the
/// remote media address is detected by ICE means), or in `PlainTransport` (when using `comedia`
/// mode).
#[derive(Debug, Clone, Ord, PartialOrd, Eq, PartialEq, Hash, Deserialize, Serialize)]
#[serde(untagged)]
pub enum TransportTuple {
    /// Transport tuple with remote endpoint info.
    #[serde(rename_all = "camelCase")]
    WithRemote {
        /// Local IP address or hostname.
        local_address: String,
        /// Local port.
        local_port: u16,
        /// Remote IP address.
        remote_ip: IpAddr,
        /// Remote port.
        remote_port: u16,
        /// Protocol.
        protocol: TransportProtocol,
    },
    /// Transport tuple without remote endpoint info.
    #[serde(rename_all = "camelCase")]
    LocalOnly {
        /// Local IP address or hostname.
        local_address: String,
        /// Local port.
        local_port: u16,
        /// Protocol.
        protocol: TransportProtocol,
    },
}

impl TransportTuple {
    /// Local IP address or hostname.
    pub fn local_address(&self) -> &String {
        let (Self::WithRemote { local_address, .. } | Self::LocalOnly { local_address, .. }) = self;
        local_address
    }

    /// Local port.
    pub fn local_port(&self) -> u16 {
        let (Self::WithRemote { local_port, .. } | Self::LocalOnly { local_port, .. }) = self;
        *local_port
    }

    /// Remote IP address.
    pub fn remote_ip(&self) -> Option<IpAddr> {
        if let Self::WithRemote { remote_ip, .. } = self {
            Some(*remote_ip)
        } else {
            None
        }
    }

    /// Remote port.
    pub fn remote_port(&self) -> Option<u16> {
        if let Self::WithRemote { remote_port, .. } = self {
            Some(*remote_port)
        } else {
            None
        }
    }

    /// Protocol.
    pub fn protocol(&self) -> TransportProtocol {
        let (Self::WithRemote { protocol, .. } | Self::LocalOnly { protocol, .. }) = self;
        *protocol
    }
}

#[derive(Debug, Clone, Eq, PartialEq)]
#[doc(hidden)]
pub struct RtpListenerDump {
    pub ssrc_table: IntMap<u32, ProducerId>,
    pub mid_table: HashMap<String, ProducerId>,
    pub rid_table: HashMap<String, ProducerId>,
}

#[derive(Debug, Clone, Eq, PartialEq)]
#[doc(hidden)]
pub struct SctpListenerDump {
    pub stream_id_table: IntMap<u16, DataProducerId>,
}

/// Valid types for "trace" event.
#[derive(Debug, Copy, Clone, Ord, PartialOrd, Eq, PartialEq, Hash, Deserialize, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum TransportTraceEventType {
    /// RTP probation packet.
    Probation,
    /// Transport bandwidth estimation changed.
    Bwe,
}

/// "trace" event direction.
#[derive(Debug, Copy, Clone, Ord, PartialOrd, Eq, PartialEq, Hash, Deserialize, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum TransportTraceEventDirection {
    /// In.
    In,
    /// Out.
    Out,
}

/// BWE info in "trace" event.
#[derive(Debug, Copy, Clone, Ord, PartialOrd, Eq, PartialEq, Hash, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct TransportBweTraceInfo {
    /// Desired bitrate (bps).
    pub desired_bitrate: u64,
    /// Minimum bitrate (bps).
    pub min_bitrate: u64,
    /// Maximum bitrate (bps).
    pub max_bitrate: u64,
    /// Available bitrate (bps).
    pub available_bitrate: u64,
}

/// "trace" event data.
#[derive(Debug, Clone, Deserialize, Serialize)]
#[serde(tag = "type", rename_all = "lowercase")]
pub enum TransportTraceEventData {
    /// RTP probation packet.
    Probation {
        /// Event timestamp (ms since the Unix epoch).
        timestamp: u64,
        /// Event direction.
        direction: TransportTraceEventDirection,
        /// RTP packet.
        info: RtpPacketDump,
    },
    /// Transport bandwidth estimation changed.
    Bwe {
        /// Event timestamp (ms since the Unix epoch).
        timestamp: u64,
        /// Event direction.
        direction: TransportTraceEventDirection,
        /// BWE info.
        info: TransportBweTraceInfo,
    },
}
