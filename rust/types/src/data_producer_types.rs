//! DataProducer types.

use crate::sctp_types::SctpStreamParameters;
use crate::AppData;
use serde::{Deserialize, Serialize};

uuid_based_wrapper_type!(
    /// DataProducer identifier.
    DataProducerId
);

/// DataProducer options.
#[derive(Debug, Clone)]
#[non_exhaustive]
pub struct DataProducerOptions {
    /// DataProducer id (just for `Router::pipe_data_producer_to_router()` method).
    pub id: Option<DataProducerId>,
    /// SCTP parameters defining how the endpoint is sending the data.
    /// Required if SCTP/DataChannel is used.
    /// Must not be given if the data producer is created on a DirectTransport.
    pub sctp_stream_parameters: Option<SctpStreamParameters>,
    /// A label which can be used to distinguish this DataChannel from others.
    pub label: String,
    /// Name of the sub-protocol used by this DataChannel.
    pub protocol: String,
    /// Whether the data producer must start in paused mode. Default false.
    pub paused: bool,
    /// Custom application data.
    pub app_data: AppData,
}

impl DataProducerOptions {
    /// Create DataProducer options that will be used with a PipeTransport.
    #[must_use]
    pub fn new_pipe_transport(
        data_producer_id: DataProducerId,
        sctp_stream_parameters: SctpStreamParameters,
    ) -> Self {
        Self {
            id: Some(data_producer_id),
            sctp_stream_parameters: Some(sctp_stream_parameters),
            label: String::new(),
            protocol: String::new(),
            paused: false,
            app_data: AppData::default(),
        }
    }

    /// Create DataProducer options for a non DirectTransport.
    #[must_use]
    pub fn new_sctp(sctp_stream_parameters: SctpStreamParameters) -> Self {
        Self {
            id: None,
            sctp_stream_parameters: Some(sctp_stream_parameters),
            label: String::new(),
            protocol: String::new(),
            paused: false,
            app_data: AppData::default(),
        }
    }

    /// Create DataProducer options for a DirectTransport.
    #[must_use]
    pub fn new_direct() -> Self {
        Self {
            id: None,
            sctp_stream_parameters: None,
            label: String::new(),
            protocol: String::new(),
            paused: false,
            app_data: AppData::default(),
        }
    }
}

/// DataProducer type.
#[derive(Debug, Copy, Clone, Eq, PartialEq, Ord, PartialOrd, Hash, Deserialize, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum DataProducerType {
    /// The endpoint sends messages using the SCTP protocol.
    Sctp,
    /// Messages are sent directly from the Rust process over a DirectTransport.
    Direct,
}

#[derive(Debug, Clone, Eq, PartialEq)]
#[doc(hidden)]
pub struct DataProducerDump {
    pub id: DataProducerId,
    pub paused: bool,
    pub r#type: DataProducerType,
    pub sctp_stream_parameters: Option<SctpStreamParameters>,
    pub label: String,
    pub protocol: String,
}
