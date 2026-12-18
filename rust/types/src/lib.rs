#![warn(rust_2018_idioms, missing_debug_implementations)]
//! MediaSoup Rust Types
//!
//! This library provides Rust types for interacting with [mediasoup](https://docs.rs/mediasoup) crate.

pub mod transport_types;
pub mod producer_types;
pub mod consumer_types;
pub mod ice_types;
pub mod dtls_types;
pub mod rtp_types;
pub mod srtp_types;
pub mod sctp_types;
pub mod stats;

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
