//! mediasoup prelude.
//!
//! Re-exports commonly used traits and structs from this crate.
//!
//! # Examples
//!
//! Import the prelude with:
//!
//! ```
//! # #[allow(unused_imports)]
//! use mediasoup::prelude::*;
//! ```

pub use mediasoup_types::*;

pub use crate::worker_manager::WorkerManager;

pub use crate::worker::{WeakWorker, Worker};

pub use crate::router::{
    PipeDataProducerToRouterPair, PipeProducerToRouterPair, Router, WeakRouter,
};

pub use crate::webrtc_server::{WeakWebRtcServer, WebRtcServer};

pub use crate::direct_transport::{DirectTransport, WeakDirectTransport};
pub use crate::pipe_transport::{PipeTransport, WeakPipeTransport};
pub use crate::plain_transport::{PlainTransport, WeakPlainTransport};
pub use crate::transport::{Transport, TransportGeneric};
pub use crate::webrtc_transport::{WeakWebRtcTransport, WebRtcTransport};

pub use crate::active_speaker_observer::{
    ActiveSpeakerObserver, ActiveSpeakerObserverDominantSpeaker, WeakActiveSpeakerObserver,
};
pub use crate::audio_level_observer::{
    AudioLevelObserver, AudioLevelObserverVolume, WeakAudioLevelObserver,
};
pub use crate::rtp_observer::RtpObserver;

pub use crate::consumer::{Consumer, WeakConsumer};
pub use crate::data_consumer::{
    DataConsumer, DirectDataConsumer, RegularDataConsumer, WeakDataConsumer,
};
pub use crate::data_producer::{
    DataProducer, DirectDataProducer, NonClosingDataProducer, RegularDataProducer, WeakDataProducer,
};
pub use crate::producer::{DirectProducer, Producer, RegularProducer, WeakProducer};
