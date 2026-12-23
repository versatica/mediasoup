#![warn(rust_2018_idioms, missing_debug_implementations)]
//! MediaSoup Rust Types
//!
//! This library provides Rust types for interacting with [mediasoup](https://docs.rs/mediasoup) crate.

#[macro_use]
mod macros;

mod active_speaker_observer_types;
mod audio_level_observer_types;
mod consumer_types;
mod data_consumer_types;
mod data_message_types;
mod data_producer_types;
mod direct_transport_types;
mod dtls_types;
mod errors;
mod ice_types;
mod pipe_transport_types;
mod plain_transport_types;
mod producer_types;
mod router_types;
mod rtp_observer_types;
mod rtp_types;
mod sctp_types;
mod srtp_types;
mod stats_types;
mod transport_types;
mod webrtc_server_types;
mod webrtc_transport_types;
mod worker_types;

pub use active_speaker_observer_types::*;
pub use audio_level_observer_types::*;
pub use consumer_types::*;
pub use data_consumer_types::*;
pub use data_message_types::*;
pub use data_producer_types::*;
pub use direct_transport_types::*;
pub use dtls_types::*;
pub use errors::*;
pub use ice_types::*;
pub use pipe_transport_types::*;
pub use plain_transport_types::*;
pub use producer_types::*;
pub use router_types::*;
pub use rtp_observer_types::*;
pub use rtp_types::*;
pub use sctp_types::*;
pub use srtp_types::*;
pub use stats_types::*;
pub use transport_types::*;
pub use webrtc_server_types::*;
pub use webrtc_transport_types::*;
pub use worker_types::*;

use std::any::Any;
use std::ops::{Deref, DerefMut};
use std::sync::Arc;

/// Container for arbitrary data attached to mediasoup entities.
#[derive(Debug, Clone)]
pub struct AppData(Arc<dyn Any + Send + Sync>);

impl Default for AppData {
    fn default() -> Self {
        Self::new(())
    }
}

impl Deref for AppData {
    type Target = Arc<dyn Any + Send + Sync>;

    fn deref(&self) -> &Self::Target {
        &self.0
    }
}

impl DerefMut for AppData {
    fn deref_mut(&mut self) -> &mut Self::Target {
        &mut self.0
    }
}

impl AppData {
    /// Construct app data from almost anything.
    pub fn new<T: Any + Send + Sync>(app_data: T) -> Self {
        Self(Arc::new(app_data))
    }
}

/// Conversion of a concrete type into the trait object it implements.
///
/// The [mediasoup](https://docs.rs/mediasoup) crate implements it for its transports (into
/// `dyn Transport`) and its RTP observers (into `dyn RtpObserver`), so that generic types of this
/// crate such as [`NewTransport`] can dereference into them.
pub trait AsDyn {
    /// Trait object type.
    type Dyn: ?Sized;

    /// Get a reference to `self` as the trait object.
    fn as_dyn(&self) -> &Self::Dyn;
}
