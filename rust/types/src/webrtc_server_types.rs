//! WebRtcServer types.

use crate::transport_types::{TransportId, TransportListenInfo};
use crate::AppData;
use hash_hasher::HashedSet;
use serde::Serialize;
use std::net::IpAddr;
use std::ops::Deref;
use thiserror::Error;

uuid_based_wrapper_type!(
    /// WebRtcServer identifier.
    WebRtcServerId
);

/// Struct that protects an invariant of having non-empty list of listen infos.
#[derive(Debug, Clone, Eq, PartialEq, Serialize)]
pub struct WebRtcServerListenInfos(Vec<TransportListenInfo>);

impl WebRtcServerListenInfos {
    /// Create WebRTC server listen infos with given info populated initially.
    #[must_use]
    pub fn new(listen_info: TransportListenInfo) -> Self {
        Self(vec![listen_info])
    }

    /// Insert another listen info.
    #[must_use]
    pub fn insert(mut self, listen_info: TransportListenInfo) -> Self {
        self.0.push(listen_info);
        self
    }
}

impl Deref for WebRtcServerListenInfos {
    type Target = Vec<TransportListenInfo>;

    fn deref(&self) -> &Self::Target {
        &self.0
    }
}

/// Empty list of listen infos provided, should have at least one element.
#[derive(Error, Debug, Eq, PartialEq)]
#[error("Empty list of listen infos provided, should have at least one element")]
pub struct WebRtcServerListenInfosEmptyError;

impl TryFrom<Vec<TransportListenInfo>> for WebRtcServerListenInfos {
    type Error = WebRtcServerListenInfosEmptyError;

    fn try_from(listen_infos: Vec<TransportListenInfo>) -> Result<Self, Self::Error> {
        if listen_infos.is_empty() {
            Err(WebRtcServerListenInfosEmptyError)
        } else {
            Ok(Self(listen_infos))
        }
    }
}

/// WebRtcServer options.
#[derive(Debug)]
#[non_exhaustive]
pub struct WebRtcServerOptions {
    /// Listening infos in order of preference (first one is the preferred one).
    pub listen_infos: WebRtcServerListenInfos,
    /// Custom application data.
    pub app_data: AppData,
}

impl WebRtcServerOptions {
    /// Create WebRtcServer options with given listen infos.
    #[must_use]
    pub fn new(listen_infos: WebRtcServerListenInfos) -> Self {
        Self {
            listen_infos,
            app_data: AppData::default(),
        }
    }
}

#[derive(Debug, Copy, Clone, Eq, PartialEq, Hash)]
#[doc(hidden)]
pub struct WebRtcServerDumpIpPort {
    pub ip: IpAddr,
    pub port: u16,
}

#[derive(Debug, Clone, Eq, PartialEq, Hash)]
#[doc(hidden)]
pub struct WebRtcServerDumpIceUsernameFragment {
    pub local_ice_username_fragment: String,
    pub webrtc_transport_id: TransportId,
}

#[derive(Debug, Clone, Eq, PartialEq)]
#[doc(hidden)]
pub struct WebRtcServerDump {
    pub id: WebRtcServerId,
    pub udp_sockets: Vec<WebRtcServerDumpIpPort>,
    pub tcp_servers: Vec<WebRtcServerDumpIpPort>,
    pub webrtc_transport_ids: HashedSet<TransportId>,
    pub local_ice_username_fragments: Vec<WebRtcServerDumpIceUsernameFragment>,
}
