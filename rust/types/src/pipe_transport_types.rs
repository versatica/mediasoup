//! PipeTransport types.

use crate::consumer_types::ConsumerId;
use crate::data_consumer_types::DataConsumerId;
use crate::data_producer_types::DataProducerId;
use crate::producer_types::ProducerId;
use crate::rtp_types::RtpExtensionMapping;
use crate::sctp_types::{SctpNegotiatedCapabilities, SctpParameters, SctpState, SctpZeroChecksum};
use crate::srtp_types::SrtpParameters;
use crate::transport_types::{
    RtpListenerDump, SctpListenerDump, TransportId, TransportListenInfo, TransportTraceEventType,
    TransportTuple,
};
use crate::AppData;
use nohash_hasher::IntMap;
use serde::{Deserialize, Serialize};
use std::net::IpAddr;

/// PipeTransport options.
#[derive(Debug, Clone)]
#[non_exhaustive]
pub struct PipeTransportOptions {
    /// Listening info.
    pub listen_info: TransportListenInfo,
    /// Create a SCTP association.
    /// Default false.
    pub enable_sctp: bool,
    /// Maximum allowed size for SCTP messages sent by DataConsumers (in bytes).
    /// Default 262_144.
    pub max_send_message_size: u32,
    /// Maximum allowed size for SCTP messages received by DataProducers (in bytes).
    /// Default 262_144.
    pub max_receive_message_size: u32,
    /// Maximum SCTP send buffer used by DataConsumers (in bytes).
    /// Default 2_000_000. It must be greater than 0.
    pub sctp_send_buffer_size: u32,
    /// Per stream send queue size limit. Similar to `sctp_send_buffer_size`, but
    /// limiting the size of individual streams.
    /// Default 2_000_000. It must be greater than 0.
    pub sctp_per_stream_send_queue_limit: u32,
    /// Maximum received window buffer size (in bytes). This should be a bit larger
    /// than the largest sized message you want to be able to receive.
    /// Default 5_242_880. Minimum 65_536.
    pub sctp_max_receiver_window_buffer_size: u32,
    /// SCTP default stream buffered amount low threshold (in bytes). When the
    /// buffered amount of a DataConsumer stream drops to or below this value, the
    /// buffered amount low event is emitted. It can be overridden per DataConsumer
    /// via RegularDataConsumer::set_buffered_amount_low_threshold().
    /// Default 1024. It must be lower than `sctp_per_stream_send_queue_limit`.
    pub sctp_default_stream_buffered_amount_low_threshold: u32,
    /// SCTP Zero Checksum (RFC 9653) alternate error detection method to announce.
    /// Default `SctpZeroChecksum::None`.
    pub sctp_zero_checksum: SctpZeroChecksum,
    /// Enable RTX and NACK for RTP retransmission. Useful if both Routers are located in different
    /// hosts and there is packet lost in the link. For this to work, both PipeTransports must
    /// enable this setting.
    /// Default false.
    pub enable_rtx: bool,
    /// Enable SRTP. Useful to protect the RTP and RTCP traffic if both Routers are located in
    /// different hosts. For this to work, connect() must be called with remote SRTP parameters.
    /// Default false.
    pub enable_srtp: bool,
    /// Custom application data.
    pub app_data: AppData,
}

impl PipeTransportOptions {
    /// Create PipeTransport options with given listen info.
    #[must_use]
    pub fn new(listen_info: TransportListenInfo) -> Self {
        Self {
            listen_info,
            enable_sctp: false,
            max_send_message_size: 262_144,
            max_receive_message_size: 262_144,
            sctp_send_buffer_size: 2_000_000,
            sctp_per_stream_send_queue_limit: 2_000_000,
            sctp_max_receiver_window_buffer_size: 5_242_880,
            sctp_default_stream_buffered_amount_low_threshold: 1024,
            sctp_zero_checksum: SctpZeroChecksum::None,
            enable_rtx: false,
            enable_srtp: false,
            app_data: AppData::default(),
        }
    }
}

/// PipeTransport consumer options.
#[derive(Debug, Clone)]
#[non_exhaustive]
pub struct PipeConsumerOptions {
    /// The id of the Producer to consume.
    pub producer_id: ProducerId,
    /// Custom application data.
    pub app_data: AppData,
}

impl PipeConsumerOptions {
    /// Create PipeTransport consumer options for the Producer with the given id.
    #[must_use]
    pub fn new(producer_id: ProducerId) -> Self {
        Self {
            producer_id,
            app_data: AppData::default(),
        }
    }
}

/// Remote parameters for PipeTransport.
#[derive(Debug, Clone, Deserialize, Serialize)]
#[serde(rename_all = "camelCase")]
pub struct PipeTransportRemoteParameters {
    /// Remote IPv4 or IPv6.
    pub ip: IpAddr,
    /// Remote port.
    pub port: u16,
    /// SRTP parameters used by the paired PipeTransport to encrypt its RTP and RTCP.
    pub srtp_parameters: Option<SrtpParameters>,
}

#[derive(Debug, Clone, PartialEq)]
#[doc(hidden)]
pub struct PipeTransportDump {
    pub id: TransportId,
    pub producer_ids: Vec<ProducerId>,
    pub consumer_ids: Vec<ConsumerId>,
    pub map_ssrc_consumer_id: IntMap<u32, ConsumerId>,
    pub map_rtx_ssrc_consumer_id: IntMap<u32, ConsumerId>,
    pub recv_rtp_extension_mapping: RtpExtensionMapping,
    pub rtp_listener: RtpListenerDump,
    pub max_send_message_size: u32,
    pub max_receive_message_size: u32,
    pub data_producer_ids: Vec<DataProducerId>,
    pub data_consumer_ids: Vec<DataConsumerId>,
    pub sctp_parameters: Option<SctpParameters>,
    pub sctp_state: Option<SctpState>,
    pub sctp_negotiated_capabilities: Option<SctpNegotiatedCapabilities>,
    pub sctp_listener: Option<SctpListenerDump>,
    pub trace_event_types: Vec<TransportTraceEventType>,
    pub tuple: TransportTuple,
    pub rtx: bool,
    pub srtp_parameters: Option<SrtpParameters>,
}
