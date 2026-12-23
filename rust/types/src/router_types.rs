//! Router types.

use crate::consumer_types::ConsumerId;
use crate::data_consumer_types::DataConsumerId;
use crate::data_producer_types::DataProducerId;
use crate::producer_types::ProducerId;
use crate::rtp_observer_types::RtpObserverId;
use crate::rtp_types::RouterRtpCodecCapability;
use crate::sctp_types::SctpZeroChecksum;
use crate::transport_types::{TransportId, TransportListenInfo, TransportProtocol};
use crate::{AppData, AsDyn};
use hash_hasher::{HashedMap, HashedSet};
use std::net::{IpAddr, Ipv4Addr};
use std::ops::Deref;

uuid_based_wrapper_type!(
    /// Router identifier.
    RouterId
);

/// Router options.
///
/// # Notes on usage
///
/// * Feature codecs such as `RTX` MUST NOT be placed into the mediaCodecs list.
/// * If `preferred_payload_type` is given in a [`RouterRtpCodecCapability`] (although it's
///   unnecessary) it's extremely recommended to use a value in the 96-127 range.
#[derive(Debug)]
#[non_exhaustive]
pub struct RouterOptions {
    /// Router media codecs.
    pub media_codecs: Vec<RouterRtpCodecCapability>,
    /// Custom application data.
    pub app_data: AppData,
}

impl RouterOptions {
    /// Create router options with given list of declared media codecs.
    #[must_use]
    pub fn new(media_codecs: Vec<RouterRtpCodecCapability>) -> Self {
        Self {
            media_codecs,
            app_data: AppData::default(),
        }
    }
}

impl Default for RouterOptions {
    fn default() -> Self {
        Self::new(vec![])
    }
}

/// Options used for piping media or data producer to into another router on the same host.
///
/// # Notes on usage
/// * SCTP arguments will only apply the first time the underlying transports are created.
#[derive(Debug)]
pub struct PipeToRouterOptions {
    /// Id of the target Router.
    ///
    /// The target Router must belong to a Worker created by the same `WorkerManager` as the
    /// origin Router.
    pub router_id: RouterId,
    /// IP used in the PipeTransport pair.
    ///
    /// Default `{ protocol: 'udp', ip: '127.0.0.1' }`.
    pub listen_info: TransportListenInfo,
    /// Whether the `id` of the returned Producer or DataProducer should be the
    /// same than the `id` of the original Producer or DataProducer. Default true.
    ///
    /// # Note
    /// If set to true, then the origin router and target router cannot be in the
    /// same worker.
    pub keep_id: bool,
    /// Create a SCTP association.
    ///
    /// Default `true`.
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
    ///
    /// Default `SctpZeroChecksum::TrustedNetwork` (the PipeTransports listen on localhost by
    /// default).
    pub sctp_zero_checksum: SctpZeroChecksum,
    /// Enable RTX and NACK for RTP retransmission.
    ///
    /// Default `false`.
    pub enable_rtx: bool,
    /// Enable SRTP.
    ///
    /// Default `false`.
    pub enable_srtp: bool,
}

impl PipeToRouterOptions {
    /// Create pipe options for piping into the router with the given id.
    #[must_use]
    pub fn new(router_id: RouterId) -> Self {
        Self {
            router_id,
            listen_info: TransportListenInfo {
                protocol: TransportProtocol::Udp,
                ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                announced_address: None,
                expose_internal_ip: None,
                port: None,
                port_range: None,
                flags: None,
                send_buffer_size: None,
                recv_buffer_size: None,
                tcp_validation_timeout_ms: None,
            },
            keep_id: true,
            enable_sctp: true,
            max_send_message_size: 262_144,
            max_receive_message_size: 262_144,
            sctp_send_buffer_size: 2_000_000,
            sctp_per_stream_send_queue_limit: 2_000_000,
            sctp_max_receiver_window_buffer_size: 5_242_880,
            sctp_default_stream_buffered_amount_low_threshold: 1024,
            sctp_zero_checksum: SctpZeroChecksum::TrustedNetwork,
            enable_rtx: false,
            enable_srtp: false,
        }
    }
}

/// Container for pipe consumer and pipe producer pair.
///
/// The [mediasoup](https://docs.rs/mediasoup) crate uses it with its `Consumer` and
/// `PipedProducer` types.
///
/// # Notes on usage
/// Pipe consumer and Pipe producer will not be closed on drop, to control this manually get pipe
/// producer out of non-closing variant with `PipedProducer::into_inner()` call, otherwise pipe
/// consumer and pipe producer lifetime will be tied to source producer lifetime.
///
/// Pipe consumer is always tied to the lifetime of pipe producer.
#[derive(Debug)]
pub struct PipeProducerToRouterPair<Consumer, PipedProducer> {
    /// The Consumer created in the current Router.
    pub pipe_consumer: Consumer,
    /// The Producer created in the target Router, get regular instance with
    /// `PipedProducer::into_inner()` call.
    pub pipe_producer: PipedProducer,
}

/// Container for pipe data consumer and pipe data producer pair.
///
/// The [mediasoup](https://docs.rs/mediasoup) crate uses it with its `DataConsumer` and
/// `NonClosingDataProducer` types.
///
/// # Notes on usage
/// Pipe data consumer and pipe data producer will not be closed on drop, to control this manually
/// get pipe data producer out of non-closing variant with `NonClosingDataProducer::into_inner()`
/// call, otherwise pipe data consumer and pipe data producer lifetime will be tied to source data
/// producer lifetime.
///
/// Pipe data consumer is always tied to the lifetime of pipe data producer.
#[derive(Debug)]
pub struct PipeDataProducerToRouterPair<DataConsumer, NonClosingDataProducer> {
    /// The DataConsumer created in the current Router.
    pub pipe_data_consumer: DataConsumer,
    /// The DataProducer created in the target Router, get regular instance with
    /// `NonClosingDataProducer::into_inner()` call.
    pub pipe_data_producer: NonClosingDataProducer,
}

#[derive(Debug)]
#[doc(hidden)]
pub struct RouterDump {
    /// The Router id.
    pub id: RouterId,
    /// Id of Transports.
    pub transport_ids: HashedSet<TransportId>,
    /// Id of RtpObservers.
    pub rtp_observer_ids: HashedSet<RtpObserverId>,
    /// Producer id and its respective Consumer ids.
    pub map_producer_id_consumer_ids: HashedMap<ProducerId, HashedSet<ConsumerId>>,
    /// Consumer id and its Producer id.
    pub map_consumer_id_producer_id: HashedMap<ConsumerId, ProducerId>,
    /// Producer id and its respective Observer ids.
    pub map_producer_id_observer_ids: HashedMap<ProducerId, HashedSet<RtpObserverId>>,
    /// DataProducer id and its respective DataConsumer ids.
    pub map_data_producer_id_data_consumer_ids:
        HashedMap<DataProducerId, HashedSet<DataConsumerId>>,
    /// DataConsumer id and its DataProducer id.
    pub map_data_consumer_id_data_producer_id: HashedMap<DataConsumerId, DataProducerId>,
}

/// New transport that was just created.
///
/// The [mediasoup](https://docs.rs/mediasoup) crate uses it with its `WebRtcTransport`,
/// `PlainTransport`, `PipeTransport` and `DirectTransport` types, and it dereferences into
/// `dyn Transport`.
#[derive(Debug)]
pub enum NewTransport<'a, WebRtcTransport, PlainTransport, PipeTransport, DirectTransport> {
    /// WebRtc transport.
    WebRtc(&'a WebRtcTransport),
    /// Plain transport.
    Plain(&'a PlainTransport),
    /// Pipe transport.
    Pipe(&'a PipeTransport),
    /// Direct transport.
    Direct(&'a DirectTransport),
}

impl<'a, WebRtcTransport, PlainTransport, PipeTransport, DirectTransport> Deref
    for NewTransport<'a, WebRtcTransport, PlainTransport, PipeTransport, DirectTransport>
where
    WebRtcTransport: AsDyn,
    PlainTransport: AsDyn<Dyn = WebRtcTransport::Dyn>,
    PipeTransport: AsDyn<Dyn = WebRtcTransport::Dyn>,
    DirectTransport: AsDyn<Dyn = WebRtcTransport::Dyn>,
{
    type Target = WebRtcTransport::Dyn;

    fn deref(&self) -> &Self::Target {
        match self {
            Self::WebRtc(transport) => transport.as_dyn(),
            Self::Plain(transport) => transport.as_dyn(),
            Self::Pipe(transport) => transport.as_dyn(),
            Self::Direct(transport) => transport.as_dyn(),
        }
    }
}

/// New RTP observer that was just created.
///
/// The [mediasoup](https://docs.rs/mediasoup) crate uses it with its `AudioLevelObserver` and
/// `ActiveSpeakerObserver` types, and it dereferences into `dyn RtpObserver`.
#[derive(Debug)]
pub enum NewRtpObserver<'a, AudioLevelObserver, ActiveSpeakerObserver> {
    /// Audio level observer.
    AudioLevel(&'a AudioLevelObserver),
    /// Active speaker observer.
    ActiveSpeaker(&'a ActiveSpeakerObserver),
}

impl<'a, AudioLevelObserver, ActiveSpeakerObserver> Deref
    for NewRtpObserver<'a, AudioLevelObserver, ActiveSpeakerObserver>
where
    AudioLevelObserver: AsDyn,
    ActiveSpeakerObserver: AsDyn<Dyn = AudioLevelObserver::Dyn>,
{
    type Target = AudioLevelObserver::Dyn;

    fn deref(&self) -> &Self::Target {
        match self {
            Self::AudioLevel(observer) => observer.as_dyn(),
            Self::ActiveSpeaker(observer) => observer.as_dyn(),
        }
    }
}
