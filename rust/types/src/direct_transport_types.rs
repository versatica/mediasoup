//! DirectTransport types.

use crate::consumer_types::ConsumerId;
use crate::data_consumer_types::DataConsumerId;
use crate::data_producer_types::DataProducerId;
use crate::producer_types::ProducerId;
use crate::rtp_types::RtpExtensionMapping;
use crate::sctp_types::{SctpNegotiatedCapabilities, SctpParameters, SctpState};
use crate::transport_types::{
    RtpListenerDump, SctpListenerDump, TransportId, TransportTraceEventType,
};
use crate::AppData;
use nohash_hasher::IntMap;

/// DirectTransport options.
#[derive(Debug, Clone)]
#[non_exhaustive]
pub struct DirectTransportOptions {
    /// Maximum allowed size for messages sent by DataConsumers (in bytes).
    /// Default 262_144.
    pub max_send_message_size: u32,
    /// Maximum allowed size for messages received by DataProducers (in bytes).
    /// Default 262_144.
    pub max_receive_message_size: u32,
    /// Custom application data.
    pub app_data: AppData,
}

impl Default for DirectTransportOptions {
    fn default() -> Self {
        Self {
            max_send_message_size: 262_144,
            max_receive_message_size: 262_144,
            app_data: AppData::default(),
        }
    }
}

#[derive(Debug, Clone, PartialEq)]
#[doc(hidden)]
pub struct DirectTransportDump {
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
}
