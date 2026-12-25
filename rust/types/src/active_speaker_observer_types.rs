//! ActiveSpeakerObserver types.

use crate::AppData;

/// ActiveSpeakerObserver options.
#[derive(Debug, Clone)]
#[non_exhaustive]
pub struct ActiveSpeakerObserverOptions {
    /// Interval in ms for checking audio volumes.
    /// Default 300.
    pub interval: u16,
    /// Custom application data.
    pub app_data: AppData,
}

impl Default for ActiveSpeakerObserverOptions {
    fn default() -> Self {
        Self {
            interval: 300,
            app_data: AppData::default(),
        }
    }
}

/// Represents dominant speaker.
///
/// The [mediasoup](https://docs.rs/mediasoup) crate uses it with its `Producer` type.
#[derive(Debug, Clone)]
pub struct ActiveSpeakerObserverDominantSpeaker<Producer> {
    /// The audio producer instance.
    pub producer: Producer,
}
