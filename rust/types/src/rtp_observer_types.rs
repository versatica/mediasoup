//! RtpObserver types.

use crate::producer_types::ProducerId;

uuid_based_wrapper_type!(
    /// RtpObserver identifier.
    RtpObserverId
);

/// RtpObserver type.
#[derive(Debug, Copy, Clone, Ord, PartialOrd, Eq, PartialEq, Hash)]
pub enum RtpObserverType {
    /// AudioLevelObserver.
    AudioLevel,
    /// ActiveSpeakerObserver.
    ActiveSpeaker,
}

/// Options for adding a Producer to an RtpObserver.
#[derive(Debug, Clone)]
#[non_exhaustive]
pub struct RtpObserverAddProducerOptions {
    /// The id of the Producer to be added.
    pub producer_id: ProducerId,
}

impl RtpObserverAddProducerOptions {
    /// Create options for adding the Producer with the given id.
    #[must_use]
    pub fn new(producer_id: ProducerId) -> Self {
        Self { producer_id }
    }
}
