//! A router enables injection, selection and forwarding of media streams through [`Transport`]
//! instances created on it.
//!
//! Developers may think of a mediasoup router as if it were a "multi-party conference room",
//! although mediasoup is much more low level than that and doesn't constrain itself to specific
//! high level use cases (for instance, a "multi-party conference room" could involve various
//! mediasoup routers, even in different physicals hosts).

#[cfg(test)]
mod tests;

use crate::active_speaker_observer::ActiveSpeakerObserver;
use crate::audio_level_observer::AudioLevelObserver;
use crate::channel::Channel;
use crate::consumer::Consumer;
use crate::data_consumer::DataConsumer;
use crate::data_producer::{DataProducer, NonClosingDataProducer, WeakDataProducer};
use crate::direct_transport::DirectTransport;
use crate::fbs_conversions;
use crate::ortc;
use crate::pipe_transport::{PipeTransport, WeakPipeTransport};
use crate::plain_transport::PlainTransport;
use crate::producer::{PipedProducer, Producer, WeakProducer};
use crate::transport::{Transport, TransportGeneric};
use crate::webrtc_transport::WebRtcTransport;
use crate::worker::Worker;
use async_executor::Executor;
use async_lock::Mutex as AsyncMutex;
use event_listener_primitives::{Bag, BagOnce, HandlerId};
use futures_lite::future;
use hash_hasher::HashedMap;
use log::{debug, error};
use mediasoup_sys::fbs;
use mediasoup_types::{
    ActiveSpeakerObserverOptions, AppData, AudioLevelObserverOptions, DataConsumerOptions,
    DataProducerId, DataProducerOptions, DirectTransportOptions, PipeConsumerOptions,
    PipeDataProducerToRouterError, PipeProducerToRouterError, PipeToRouterOptions,
    PipeTransportOptions, PipeTransportRemoteParameters, PlainTransportOptions, ProduceError,
    ProducerId, ProducerOptions, RequestError, RouterDump, RouterId, RouterRtpCodecCapability,
    RtpCapabilities, RtpObserverId, TransportId, UpdateMediaCodecsError, WebRtcTransportListen,
    WebRtcTransportOptions,
};
use parking_lot::{Mutex, RwLock};
use std::fmt;
use std::net::IpAddr;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::Mutex as SyncMutex;
use std::sync::{Arc, Weak};

/// Container for pipe consumer and pipe producer pair.
pub type PipeProducerToRouterPair =
    mediasoup_types::PipeProducerToRouterPair<Consumer, PipedProducer>;

/// Container for pipe data consumer and pipe data producer pair.
pub type PipeDataProducerToRouterPair =
    mediasoup_types::PipeDataProducerToRouterPair<DataConsumer, NonClosingDataProducer>;

/// New transport that was just created.
pub type NewTransport<'a> = mediasoup_types::NewTransport<
    'a,
    WebRtcTransport,
    PlainTransport,
    PipeTransport,
    DirectTransport,
>;

/// New RTP observer that was just created.
pub type NewRtpObserver<'a> =
    mediasoup_types::NewRtpObserver<'a, AudioLevelObserver, ActiveSpeakerObserver>;

/// Writes the `WebRtcTransportListen` union. The planus builder of each variant has its own type,
/// so a single expression cannot pick the variant at runtime.
struct WebRtcTransportListenFbs<'a>(&'a WebRtcTransportListen);

impl planus::WriteAsUnion<fbs::rtc::WebRtcTransportListen> for WebRtcTransportListenFbs<'_> {
    fn prepare(
        &self,
        builder: &mut planus::Builder,
    ) -> planus::UnionOffset<fbs::rtc::WebRtcTransportListen> {
        match self.0 {
            WebRtcTransportListen::Individual { listen_infos } => {
                fbs::rtc::WebRtcTransportListen::builder()
                    .web_rtc_transport_listen_individual(
                        fbs::rtc::WebRtcTransportListenIndividual::builder().listen_infos(
                            fbs_conversions::vector_to_fbs(
                                listen_infos.iter(),
                                fbs_conversions::transport_listen_info_to_fbs,
                            ),
                        ),
                    )
                    .finish(builder)
            }
            WebRtcTransportListen::Server { webrtc_server_id } => {
                fbs::rtc::WebRtcTransportListen::builder()
                    .web_rtc_transport_listen_server(
                        fbs::rtc::WebRtcTransportListenServer::builder()
                            .web_rtc_server_id(webrtc_server_id.to_string()),
                    )
                    .finish(builder)
            }
        }
    }
}

struct PipeTransportPair {
    local: PipeTransport,
    remote: PipeTransport,
}

impl PipeTransportPair {
    fn downgrade(&self, local_router_id: RouterId) -> WeakPipeTransportPair {
        WeakPipeTransportPair {
            local_router_id,
            local: self.local.downgrade(),
            remote: self.remote.downgrade(),
        }
    }
}

/// Shared by the two Routers of the pair, so `local` and `remote` are relative to the Router
/// with id `local_router_id`.
#[derive(Debug)]
struct WeakPipeTransportPair {
    local_router_id: RouterId,
    local: WeakPipeTransport,
    remote: WeakPipeTransport,
}

impl WeakPipeTransportPair {
    /// Upgrades the pair with `local` being the PipeTransport of the Router with id `router_id`.
    fn upgrade(&self, router_id: RouterId) -> Option<PipeTransportPair> {
        let local = self.local.upgrade()?;
        let remote = self.remote.upgrade()?;

        if router_id == self.local_router_id {
            Some(PipeTransportPair { local, remote })
        } else {
            Some(PipeTransportPair {
                local: remote,
                remote: local,
            })
        }
    }
}

#[derive(Default)]
#[allow(clippy::type_complexity)]
struct Handlers {
    new_transport: Bag<Arc<dyn Fn(NewTransport<'_>) + Send + Sync>>,
    new_rtp_observer: Bag<Arc<dyn Fn(NewRtpObserver<'_>) + Send + Sync>>,
    worker_close: BagOnce<Box<dyn FnOnce() + Send>>,
    /// Closes the Transports and RtpObservers of the Router, before the user is notified.
    children_close: BagOnce<Box<dyn FnOnce() + Send>>,
    close: BagOnce<Box<dyn FnOnce() + Send>>,
}

struct Inner {
    id: RouterId,
    executor: Arc<Executor<'static>>,
    rtp_capabilities: SyncMutex<RtpCapabilities>,
    channel: Channel,
    handlers: Arc<Handlers>,
    app_data: AppData,
    producers: Arc<RwLock<HashedMap<ProducerId, WeakProducer>>>,
    data_producers: Arc<RwLock<HashedMap<DataProducerId, WeakDataProducer>>>,
    #[allow(clippy::type_complexity)]
    mapped_pipe_transports:
        Arc<Mutex<HashedMap<RouterId, Arc<AsyncMutex<Option<WeakPipeTransportPair>>>>>>,
    // Make sure worker is not dropped until this router is not dropped
    worker: Worker,
    closed: AtomicBool,
    _on_worker_close_handler: Mutex<HandlerId>,
}

impl Drop for Inner {
    fn drop(&mut self) {
        debug!("drop()");

        self.close();
    }
}

impl Inner {
    fn close(&self) {
        if !self.closed.swap(true, Ordering::SeqCst) {
            self.handlers.children_close.call_simple();
            self.handlers.close.call_simple();

            {
                let pending_request = self
                    .channel
                    .send_request::<fbs::WorkerCloseRouterRequest, _, _>(
                        fbs::WorkerCloseRouterRequest::builder().router_id(self.id.to_string()),
                        "",
                    );

                self.executor
                    .spawn(async move {
                        match Channel::wait_for_response::<fbs::WorkerCloseRouterRequest>(
                            pending_request,
                        )
                        .await
                        {
                            Err(RequestError::ChannelClosed) => {
                                debug!("router closing failed on drop: Channel already closed");
                            }
                            Err(error) => {
                                error!("router closing failed on drop: {}", error);
                            }
                            Ok(_) => {}
                        }
                    })
                    .detach();
            }
        }
    }
}

/// A router enables injection, selection and forwarding of media streams through [`Transport`]
/// instances created on it.
///
/// Developers may think of a mediasoup router as if it were a "multi-party conference room",
/// although mediasoup is much more low level than that and doesn't constrain itself to specific
/// high level use cases (for instance, a "multi-party conference room" could involve various
/// mediasoup routers, even in different physicals hosts).
#[derive(Clone)]
#[must_use = "Router will be closed on drop, make sure to keep it around for as long as needed"]
pub struct Router {
    inner: Arc<Inner>,
}

impl fmt::Debug for Router {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("Router")
            .field("id", &self.inner.id)
            .field("rtp_capabilities", &self.inner.rtp_capabilities)
            .field("producers", &self.inner.producers)
            .field("data_producers", &self.inner.data_producers)
            .field("mapped_pipe_transports", &self.inner.mapped_pipe_transports)
            .field("worker", &self.inner.worker)
            .field("closed", &self.inner.closed)
            .finish()
    }
}

impl Router {
    pub(crate) fn new(
        id: RouterId,
        executor: Arc<Executor<'static>>,
        channel: Channel,
        rtp_capabilities: RtpCapabilities,
        app_data: AppData,
        worker: Worker,
    ) -> Self {
        debug!("new()");

        let producers = Arc::<RwLock<HashedMap<ProducerId, WeakProducer>>>::default();
        let data_producers = Arc::<RwLock<HashedMap<DataProducerId, WeakDataProducer>>>::default();
        let mapped_pipe_transports = Arc::<
            Mutex<HashedMap<RouterId, Arc<AsyncMutex<Option<WeakPipeTransportPair>>>>>,
        >::default();
        let handlers = Arc::<Handlers>::default();
        let inner_weak = Arc::<Mutex<Option<Weak<Inner>>>>::default();
        let on_worker_close_handler = worker.on_routers_close({
            let inner_weak = Arc::clone(&inner_weak);

            move || {
                let maybe_inner = inner_weak.lock().as_ref().and_then(Weak::upgrade);
                if let Some(inner) = maybe_inner {
                    if !inner.closed.swap(true, Ordering::SeqCst) {
                        inner.handlers.children_close.call_simple();
                        inner.handlers.worker_close.call_simple();
                        inner.handlers.close.call_simple();
                    }
                }
            }
        });
        let inner = Arc::new(Inner {
            id,
            executor,
            rtp_capabilities: SyncMutex::new(rtp_capabilities),
            channel,
            handlers,
            producers,
            data_producers,
            mapped_pipe_transports,
            app_data,
            worker,
            closed: AtomicBool::new(false),
            _on_worker_close_handler: Mutex::new(on_worker_close_handler),
        });

        inner_weak.lock().replace(Arc::downgrade(&inner));

        Self { inner }
    }

    /// Router id.
    #[must_use]
    pub fn id(&self) -> RouterId {
        self.inner.id
    }

    /// Custom application data.
    #[must_use]
    pub fn app_data(&self) -> &AppData {
        &self.inner.app_data
    }

    /// Whether router is closed.
    #[must_use]
    pub fn closed(&self) -> bool {
        self.inner.closed.load(Ordering::SeqCst)
    }

    /// RTP capabilities of the router. These capabilities are typically needed by mediasoup clients
    /// to compute their sending RTP parameters.
    ///
    /// # Notes on usage
    /// * Check the [RTP Parameters and Capabilities](https://mediasoup.org/documentation/v3/mediasoup/rtp-parameters-and-capabilities/)
    ///   section for more details.
    /// * See also how to [filter these RTP capabilities](https://mediasoup.org/documentation/v3/tricks/#rtp-capabilities-filtering)
    ///   before using them into a client.
    #[must_use]
    pub fn rtp_capabilities(&self) -> RtpCapabilities {
        self.inner.rtp_capabilities.lock().unwrap().clone()
    }

    /// Dump Router.
    #[doc(hidden)]
    pub async fn dump(&self) -> Result<RouterDump, RequestError> {
        debug!("dump()");

        let response = self
            .inner
            .channel
            .request(fbs::rtc::RouterDumpRequest::builder(), self.inner.id)
            .await?;

        fbs_conversions::router_dump_from_fbs(response.body()?)
            .map_err(RequestError::ResponseConversion)
    }

    /// Create a [`WebRtcTransport`].
    ///
    /// Router will be kept alive as long as at least one transport instance is alive.
    ///
    /// # Example
    /// ```rust
    /// use mediasoup::prelude::*;
    /// use std::net::{IpAddr, Ipv4Addr};
    ///
    /// # async fn f(router: Router) -> Result<(), Box<dyn std::error::Error>> {
    /// let transport = router
    ///     .create_webrtc_transport(WebRtcTransportOptions::new(WebRtcTransportListenInfos::new(
    ///         TransportListenInfo {
    ///             protocol: TransportProtocol::Udp,
    ///             ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
    ///             announced_address: Some("9.9.9.1".to_string()),
    ///             expose_internal_ip: None,
    ///             port: None,
    ///             port_range: None,
    ///             flags: None,
    ///             send_buffer_size: None,
    ///             recv_buffer_size: None,
    ///             tcp_validation_timeout_ms: None,
    ///         },
    ///     )))
    ///     .await?;
    /// # Ok(())
    /// # }
    /// ```
    pub async fn create_webrtc_transport(
        &self,
        webrtc_transport_options: WebRtcTransportOptions,
    ) -> Result<WebRtcTransport, RequestError> {
        debug!("create_webrtc_transport()");

        let transport_id = TransportId::new();

        let _buffer_guard = self.inner.channel.buffer_messages_for(transport_id.into());

        // The transport keeps alive the WebRtcServer it listens on. If it no longer exists, the
        // worker rejects the request.
        let webrtc_server = match &webrtc_transport_options.listen {
            WebRtcTransportListen::Individual { .. } => None,
            WebRtcTransportListen::Server { webrtc_server_id } => {
                self.inner.worker.get_webrtc_server(*webrtc_server_id)
            }
        };

        let response = self
            .inner
            .channel
            .request(
                fbs::rtc::RouterCreateWebRtcTransportRequest::builder()
                    .transport_id(transport_id.to_string())
                    .options(
                        fbs::rtc::WebRtcTransportOptions::builder()
                            .base(
                                fbs::rtc::TransportOptions::builder()
                                    .direct(false)
                                    .enable_bwe(webrtc_transport_options.enable_bwe)
                                    .initial_available_outgoing_bitrate(
                                        webrtc_transport_options.initial_available_outgoing_bitrate,
                                    )
                                    .max_incoming_bitrate(
                                        webrtc_transport_options.max_incoming_bitrate,
                                    )
                                    .max_outgoing_bitrate(
                                        webrtc_transport_options.max_outgoing_bitrate,
                                    )
                                    .min_outgoing_bitrate(
                                        webrtc_transport_options.min_outgoing_bitrate,
                                    )
                                    .enable_sctp(webrtc_transport_options.enable_sctp)
                                    .max_send_message_size(
                                        webrtc_transport_options.max_send_message_size,
                                    )
                                    .max_receive_message_size(
                                        webrtc_transport_options.max_receive_message_size,
                                    )
                                    .sctp_send_buffer_size(
                                        webrtc_transport_options.sctp_send_buffer_size,
                                    )
                                    .sctp_per_stream_send_queue_limit(
                                        webrtc_transport_options.sctp_per_stream_send_queue_limit,
                                    )
                                    .sctp_max_receiver_window_buffer_size(
                                        webrtc_transport_options
                                            .sctp_max_receiver_window_buffer_size,
                                    )
                                    .sctp_default_stream_buffered_amount_low_threshold(
                                        webrtc_transport_options
                                            .sctp_default_stream_buffered_amount_low_threshold,
                                    )
                                    .sctp_zero_checksum(fbs_conversions::sctp_zero_checksum_to_fbs(
                                        webrtc_transport_options.sctp_zero_checksum,
                                    ))
                                    .is_data_channel(true),
                            )
                            .listen(WebRtcTransportListenFbs(&webrtc_transport_options.listen))
                            .enable_udp(webrtc_transport_options.enable_udp)
                            .enable_tcp(webrtc_transport_options.enable_tcp)
                            .prefer_udp(webrtc_transport_options.prefer_udp)
                            .prefer_tcp(webrtc_transport_options.prefer_tcp)
                            .ice_consent_timeout(webrtc_transport_options.ice_consent_timeout),
                    ),
                self.inner.id,
            )
            .await?;
        let data = fbs_conversions::webrtc_transport_dump_from_fbs(response.body()?)
            .map_err(RequestError::ResponseConversion)?;

        let transport = WebRtcTransport::new(
            transport_id,
            Arc::clone(&self.inner.executor),
            self.inner.channel.clone(),
            data,
            webrtc_transport_options.enable_bwe,
            webrtc_transport_options.app_data,
            self.clone(),
            webrtc_server,
        );

        self.inner.handlers.new_transport.call(|callback| {
            callback(NewTransport::WebRtc(&transport));
        });

        if let Some(webrtc_server) = transport.webrtc_server() {
            webrtc_server.handle_webrtc_transport(&transport);
        }

        self.after_transport_creation(&transport);

        Ok(transport)
    }

    /// Create a [`PlainTransport`].
    ///
    /// Router will be kept alive as long as at least one transport instance is alive.
    ///
    /// # Example
    /// ```rust
    /// use mediasoup::prelude::*;
    /// use std::net::{IpAddr, Ipv4Addr};
    ///
    /// # async fn f(router: Router) -> Result<(), Box<dyn std::error::Error>> {
    /// let transport = router
    ///     .create_plain_transport(PlainTransportOptions::new(TransportListenInfo {
    ///         protocol: TransportProtocol::Udp,
    ///         ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
    ///         announced_address: Some("9.9.9.1".to_string()),
    ///         expose_internal_ip: None,
    ///         port: None,
    ///         port_range: None,
    ///         flags: None,
    ///         send_buffer_size: None,
    ///         recv_buffer_size: None,
    ///         tcp_validation_timeout_ms: None,
    ///     }))
    ///     .await?;
    /// # Ok(())
    /// # }
    /// ```
    pub async fn create_plain_transport(
        &self,
        plain_transport_options: PlainTransportOptions,
    ) -> Result<PlainTransport, RequestError> {
        debug!("create_plain_transport()");

        let transport_id = TransportId::new();

        let _buffer_guard = self.inner.channel.buffer_messages_for(transport_id.into());

        let response = self
            .inner
            .channel
            .request(
                fbs::rtc::RouterCreatePlainTransportRequest::builder()
                    .transport_id(transport_id.to_string())
                    .options(
                        fbs::rtc::PlainTransportOptions::builder()
                            .base(
                                fbs::rtc::TransportOptions::builder()
                                    .direct(false)
                                    .enable_bwe(plain_transport_options.enable_bwe)
                                    .initial_available_outgoing_bitrate(
                                        plain_transport_options.initial_available_outgoing_bitrate,
                                    )
                                    .max_incoming_bitrate(
                                        plain_transport_options.max_incoming_bitrate,
                                    )
                                    .max_outgoing_bitrate(
                                        plain_transport_options.max_outgoing_bitrate,
                                    )
                                    .min_outgoing_bitrate(
                                        plain_transport_options.min_outgoing_bitrate,
                                    )
                                    .enable_sctp(plain_transport_options.enable_sctp)
                                    .max_send_message_size(
                                        plain_transport_options.max_send_message_size,
                                    )
                                    .max_receive_message_size(
                                        plain_transport_options.max_receive_message_size,
                                    )
                                    .sctp_send_buffer_size(
                                        plain_transport_options.sctp_send_buffer_size,
                                    )
                                    .sctp_per_stream_send_queue_limit(
                                        plain_transport_options.sctp_per_stream_send_queue_limit,
                                    )
                                    .sctp_max_receiver_window_buffer_size(
                                        plain_transport_options
                                            .sctp_max_receiver_window_buffer_size,
                                    )
                                    .sctp_default_stream_buffered_amount_low_threshold(
                                        plain_transport_options
                                            .sctp_default_stream_buffered_amount_low_threshold,
                                    )
                                    .sctp_zero_checksum(fbs_conversions::sctp_zero_checksum_to_fbs(
                                        plain_transport_options.sctp_zero_checksum,
                                    ))
                                    .is_data_channel(false),
                            )
                            .listen_info(fbs_conversions::transport_listen_info_to_fbs(
                                &plain_transport_options.listen_info,
                            ))
                            .rtcp_listen_info(
                                plain_transport_options
                                    .rtcp_listen_info
                                    .as_ref()
                                    .map(fbs_conversions::transport_listen_info_to_fbs),
                            )
                            .comedia(plain_transport_options.comedia)
                            .enable_srtp(plain_transport_options.enable_srtp)
                            .srtp_crypto_suite(fbs_conversions::srtp_crypto_suite_to_fbs(
                                plain_transport_options.srtp_crypto_suite,
                            )),
                    ),
                self.inner.id,
            )
            .await?;
        let data = fbs_conversions::plain_transport_dump_from_fbs(response.body()?)
            .map_err(RequestError::ResponseConversion)?;

        let transport = PlainTransport::new(
            transport_id,
            Arc::clone(&self.inner.executor),
            self.inner.channel.clone(),
            data,
            plain_transport_options.enable_bwe,
            plain_transport_options.app_data,
            self.clone(),
        );

        self.inner.handlers.new_transport.call(|callback| {
            callback(NewTransport::Plain(&transport));
        });

        self.after_transport_creation(&transport);

        Ok(transport)
    }

    /// Create a [`PipeTransport`].
    ///
    /// Router will be kept alive as long as at least one transport instance is alive.
    ///
    /// # Example
    /// ```rust
    /// use mediasoup::prelude::*;
    /// use std::net::{IpAddr, Ipv4Addr};
    ///
    /// # async fn f(router: Router) -> Result<(), Box<dyn std::error::Error>> {
    /// let transport = router
    ///     .create_pipe_transport(PipeTransportOptions::new(TransportListenInfo {
    ///         protocol: TransportProtocol::Udp,
    ///         ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
    ///         announced_address: Some("9.9.9.1".to_string()),
    ///         expose_internal_ip: None,
    ///         port: None,
    ///         port_range: None,
    ///         flags: None,
    ///         send_buffer_size: None,
    ///         recv_buffer_size: None,
    ///         tcp_validation_timeout_ms: None,
    ///     }))
    ///     .await?;
    /// # Ok(())
    /// # }
    /// ```
    pub async fn create_pipe_transport(
        &self,
        pipe_transport_options: PipeTransportOptions,
    ) -> Result<PipeTransport, RequestError> {
        debug!("create_pipe_transport()");

        let transport_id = TransportId::new();

        let _buffer_guard = self.inner.channel.buffer_messages_for(transport_id.into());

        let response = self
            .inner
            .channel
            .request(
                fbs::rtc::RouterCreatePipeTransportRequest::builder()
                    .transport_id(transport_id.to_string())
                    .options(
                        fbs::rtc::PipeTransportOptions::builder()
                            .base(
                                fbs::rtc::TransportOptions::builder()
                                    .direct(false)
                                    .enable_bwe(false)
                                    .initial_available_outgoing_bitrate_as_null()
                                    .max_incoming_bitrate_as_null()
                                    .max_outgoing_bitrate_as_null()
                                    .min_outgoing_bitrate_as_null()
                                    .enable_sctp(pipe_transport_options.enable_sctp)
                                    .max_send_message_size(
                                        pipe_transport_options.max_send_message_size,
                                    )
                                    .max_receive_message_size(
                                        pipe_transport_options.max_receive_message_size,
                                    )
                                    .sctp_send_buffer_size(
                                        pipe_transport_options.sctp_send_buffer_size,
                                    )
                                    .sctp_per_stream_send_queue_limit(
                                        pipe_transport_options.sctp_per_stream_send_queue_limit,
                                    )
                                    .sctp_max_receiver_window_buffer_size(
                                        pipe_transport_options.sctp_max_receiver_window_buffer_size,
                                    )
                                    .sctp_default_stream_buffered_amount_low_threshold(
                                        pipe_transport_options
                                            .sctp_default_stream_buffered_amount_low_threshold,
                                    )
                                    .sctp_zero_checksum(fbs_conversions::sctp_zero_checksum_to_fbs(
                                        pipe_transport_options.sctp_zero_checksum,
                                    ))
                                    .is_data_channel(false),
                            )
                            .listen_info(fbs_conversions::transport_listen_info_to_fbs(
                                &pipe_transport_options.listen_info,
                            ))
                            .enable_rtx(pipe_transport_options.enable_rtx)
                            .enable_srtp(pipe_transport_options.enable_srtp),
                    ),
                self.inner.id,
            )
            .await?;
        let data = fbs_conversions::pipe_transport_dump_from_fbs(response.body()?)
            .map_err(RequestError::ResponseConversion)?;

        let transport = PipeTransport::new(
            transport_id,
            Arc::clone(&self.inner.executor),
            self.inner.channel.clone(),
            data,
            pipe_transport_options.app_data,
            self.clone(),
        );

        self.inner.handlers.new_transport.call(|callback| {
            callback(NewTransport::Pipe(&transport));
        });

        self.after_transport_creation(&transport);

        Ok(transport)
    }

    /// Create a [`DirectTransport`].
    ///
    /// Router will be kept alive as long as at least one transport instance is alive.
    ///
    /// # Example
    /// ```rust
    /// use mediasoup::prelude::*;
    ///
    /// # async fn f(router: Router) -> Result<(), Box<dyn std::error::Error>> {
    /// let transport = router.create_direct_transport(DirectTransportOptions::default()).await?;
    /// # Ok(())
    /// # }
    /// ```
    pub async fn create_direct_transport(
        &self,
        direct_transport_options: DirectTransportOptions,
    ) -> Result<DirectTransport, RequestError> {
        debug!("create_direct_transport()");

        let transport_id = TransportId::new();

        let _buffer_guard = self.inner.channel.buffer_messages_for(transport_id.into());

        self.inner
            .channel
            .request(
                fbs::rtc::RouterCreateDirectTransportRequest::builder()
                    .transport_id(transport_id.to_string())
                    .options(
                        fbs::rtc::DirectTransportOptions::builder().base(
                            fbs::rtc::TransportOptions::builder()
                                .direct(true)
                                .enable_bwe(false)
                                .initial_available_outgoing_bitrate_as_null()
                                .max_incoming_bitrate_as_null()
                                .max_outgoing_bitrate_as_null()
                                .min_outgoing_bitrate_as_null()
                                .enable_sctp(false)
                                .max_send_message_size(
                                    direct_transport_options.max_send_message_size,
                                )
                                .max_receive_message_size(
                                    direct_transport_options.max_receive_message_size,
                                )
                                .sctp_send_buffer_size_as_default()
                                .sctp_per_stream_send_queue_limit_as_default()
                                .sctp_max_receiver_window_buffer_size_as_default()
                                .sctp_default_stream_buffered_amount_low_threshold_as_default()
                                .sctp_zero_checksum_as_default()
                                .is_data_channel(false),
                        ),
                    ),
                self.inner.id,
            )
            .await?;

        let transport = DirectTransport::new(
            transport_id,
            Arc::clone(&self.inner.executor),
            self.inner.channel.clone(),
            direct_transport_options.app_data,
            self.clone(),
        );

        self.inner.handlers.new_transport.call(|callback| {
            callback(NewTransport::Direct(&transport));
        });

        self.after_transport_creation(&transport);

        Ok(transport)
    }

    /// Create an [`AudioLevelObserver`].
    ///
    /// Router will be kept alive as long as at least one observer instance is alive.
    ///
    /// # Example
    /// ```rust
    /// use mediasoup::prelude::*;
    /// use std::num::NonZeroU16;
    ///
    /// # async fn f(router: Router) -> Result<(), Box<dyn std::error::Error>> {
    /// let observer = router
    ///     .create_audio_level_observer({
    ///         let mut options = AudioLevelObserverOptions::default();
    ///         options.max_entries = NonZeroU16::new(1).unwrap();
    ///         options.threshold = -70;
    ///         options.interval = 2000;
    ///         options
    ///     })
    ///     .await?;
    /// # Ok(())
    /// # }
    /// ```
    pub async fn create_audio_level_observer(
        &self,
        audio_level_observer_options: AudioLevelObserverOptions,
    ) -> Result<AudioLevelObserver, RequestError> {
        debug!("create_audio_level_observer()");

        let rtp_observer_id = RtpObserverId::new();

        let _buffer_guard = self
            .inner
            .channel
            .buffer_messages_for(rtp_observer_id.into());

        self.inner
            .channel
            .request(
                fbs::rtc::RouterCreateAudioLevelObserverRequest::builder()
                    .rtp_observer_id(rtp_observer_id.to_string())
                    .options(
                        fbs::rtc::AudioLevelObserverOptions::builder()
                            .max_entries(audio_level_observer_options.max_entries.get())
                            .threshold(audio_level_observer_options.threshold)
                            .interval(audio_level_observer_options.interval),
                    ),
                self.inner.id,
            )
            .await?;

        let audio_level_observer = AudioLevelObserver::new(
            rtp_observer_id,
            Arc::clone(&self.inner.executor),
            self.inner.channel.clone(),
            audio_level_observer_options.app_data,
            self.clone(),
        );

        self.inner.handlers.new_rtp_observer.call(|callback| {
            callback(NewRtpObserver::AudioLevel(&audio_level_observer));
        });

        Ok(audio_level_observer)
    }

    /// Create an [`ActiveSpeakerObserver`].
    ///
    /// Router will be kept alive as long as at least one observer instance is alive.
    ///
    /// # Example
    /// ```rust
    /// use mediasoup::prelude::*;
    ///
    /// # async fn f(router: Router) -> Result<(), Box<dyn std::error::Error>> {
    /// let observer = router
    ///     .create_active_speaker_observer({
    ///         let mut options = ActiveSpeakerObserverOptions::default();
    ///         options.interval = 300;
    ///         options
    ///     })
    ///     .await?;
    /// # Ok(())
    /// # }
    /// ```
    pub async fn create_active_speaker_observer(
        &self,
        active_speaker_observer_options: ActiveSpeakerObserverOptions,
    ) -> Result<ActiveSpeakerObserver, RequestError> {
        debug!("create_active_speaker_observer()");

        let rtp_observer_id = RtpObserverId::new();

        let _buffer_guard = self
            .inner
            .channel
            .buffer_messages_for(rtp_observer_id.into());

        self.inner
            .channel
            .request(
                fbs::rtc::RouterCreateActiveSpeakerObserverRequest::builder()
                    .rtp_observer_id(rtp_observer_id.to_string())
                    .options(
                        fbs::rtc::ActiveSpeakerObserverOptions::builder()
                            .interval(active_speaker_observer_options.interval),
                    ),
                self.inner.id,
            )
            .await?;

        let active_speaker_observer = ActiveSpeakerObserver::new(
            rtp_observer_id,
            Arc::clone(&self.inner.executor),
            self.inner.channel.clone(),
            active_speaker_observer_options.app_data,
            self.clone(),
        );

        self.inner.handlers.new_rtp_observer.call(|callback| {
            callback(NewRtpObserver::ActiveSpeaker(&active_speaker_observer));
        });

        Ok(active_speaker_observer)
    }

    /// Pipes [`Producer`] with the given `producer_id` into another [`Router`] on same host.
    ///
    /// The target Router must belong to a Worker created by the same `WorkerManager` as this
    /// Router. Otherwise it is not found and [`PipeProducerToRouterError::RouterNotFound`] is
    /// returned.
    ///
    /// # Example
    /// ```rust
    /// use mediasoup::prelude::*;
    /// use std::net::{IpAddr, Ipv4Addr};
    /// use std::num::{NonZeroU32, NonZeroU8};
    ///
    /// # async fn f(worker_manager: WorkerManager) -> Result<(), Box<dyn std::error::Error>> {
    /// // Have two workers.
    /// let worker1 = worker_manager.create_worker(WorkerSettings::default()).await?;
    /// let worker2 = worker_manager.create_worker(WorkerSettings::default()).await?;
    ///
    /// // Create a router in each worker.
    /// let media_codecs = vec![
    ///     RouterRtpCodecCapability::Audio {
    ///         mime_type: MimeTypeAudio::Opus,
    ///         preferred_payload_type: None,
    ///         clock_rate: NonZeroU32::new(48000).unwrap(),
    ///         channels: NonZeroU8::new(2).unwrap(),
    ///         parameters: RtpCodecParametersParameters::from([
    ///             ("useinbandfec", 1_u32.into()),
    ///         ]),
    ///         rtcp_feedback: vec![],
    ///     },
    /// ];
    /// let router1 = worker1.create_router(RouterOptions::new(media_codecs.clone())).await?;
    /// let router2 = worker2.create_router(RouterOptions::new(media_codecs)).await?;
    ///
    /// // Produce in router1.
    /// let transport1 = router1
    ///     .create_webrtc_transport(WebRtcTransportOptions::new(WebRtcTransportListenInfos::new(
    ///         TransportListenInfo {
    ///             protocol: TransportProtocol::Udp,
    ///             ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
    ///             announced_address: Some("9.9.9.1".to_string()),
    ///             expose_internal_ip: None,
    ///             port: None,
    ///             port_range: None,
    ///             flags: None,
    ///             send_buffer_size: None,
    ///             recv_buffer_size: None,
    ///             tcp_validation_timeout_ms: None,
    ///         },
    ///     )))
    ///     .await?;
    /// let producer1 = transport1
    ///     .produce(ProducerOptions::new(
    ///         MediaKind::Audio,
    ///         RtpParameters {
    ///             mid: Some("AUDIO".to_string()),
    ///             codecs: vec![RtpCodecParameters::Audio {
    ///                 mime_type: MimeTypeAudio::Opus,
    ///                 payload_type: 0,
    ///                 clock_rate: NonZeroU32::new(48000).unwrap(),
    ///                 channels: NonZeroU8::new(2).unwrap(),
    ///                 parameters: RtpCodecParametersParameters::from([
    ///                     ("useinbandfec", 1_u32.into()),
    ///                     ("usedtx", 1_u32.into()),
    ///                 ]),
    ///                 rtcp_feedback: vec![],
    ///             }],
    ///             ..RtpParameters::default()
    ///         },
    ///     ))
    ///     .await?;
    ///
    /// // Pipe producer1 into router2.
    /// router1
    ///     .pipe_producer_to_router(
    ///         producer1.id(),
    ///         PipeToRouterOptions::new(router2.id())
    ///     )
    ///     .await?;
    ///
    /// // Consume producer1 from router2.
    /// let transport2 = router2
    ///     .create_webrtc_transport(WebRtcTransportOptions::new(WebRtcTransportListenInfos::new(
    ///         TransportListenInfo {
    ///             protocol: TransportProtocol::Udp,
    ///             ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
    ///             announced_address: Some("9.9.9.1".to_string()),
    ///             expose_internal_ip: None,
    ///             port: None,
    ///             port_range: None,
    ///             flags: None,
    ///             send_buffer_size: None,
    ///             recv_buffer_size: None,
    ///             tcp_validation_timeout_ms: None,
    ///         },
    ///     )))
    ///     .await?;
    /// let consumer2 = transport2
    ///     .consume(ConsumerOptions::new(
    ///         producer1.id(),
    ///         RtpCapabilities {
    ///            codecs: vec![
    ///                RtpCodecCapability::Audio {
    ///                    mime_type: MimeTypeAudio::Opus,
    ///                    preferred_payload_type: 100,
    ///                    clock_rate: NonZeroU32::new(48000).unwrap(),
    ///                    channels: NonZeroU8::new(2).unwrap(),
    ///                    parameters: RtpCodecParametersParameters::default(),
    ///                    rtcp_feedback: vec![],
    ///                },
    ///            ],
    ///            header_extensions: vec![],
    ///        }
    ///     ))
    ///     .await?;
    ///
    /// # Ok(())
    /// # }
    /// ```
    pub async fn pipe_producer_to_router(
        &self,
        producer_id: ProducerId,
        pipe_to_router_options: PipeToRouterOptions,
    ) -> Result<PipeProducerToRouterPair, PipeProducerToRouterError> {
        debug!("pipe_producer_to_router()");

        let PipeToRouterOptions {
            router_id, keep_id, ..
        } = pipe_to_router_options;

        if router_id == self.id() {
            return Err(PipeProducerToRouterError::SameRouter);
        }

        let Some(router) = self.inner.worker.worker_manager().get_router(router_id) else {
            return Err(PipeProducerToRouterError::RouterNotFound(router_id));
        };

        let producer = match self
            .inner
            .producers
            .read()
            .get(&producer_id)
            .and_then(WeakProducer::upgrade)
        {
            Some(producer) => producer,
            None => {
                return Err(PipeProducerToRouterError::ProducerNotFound(producer_id));
            }
        };

        let pipe_transport_pair = self
            .get_or_create_pipe_transport_pair(&router, pipe_to_router_options)
            .await?;

        let pipe_consumer = pipe_transport_pair
            .local
            .consume(PipeConsumerOptions::new(producer_id))
            .await?;

        let pipe_producer = pipe_transport_pair
            .remote
            .produce({
                let mut producer_options = ProducerOptions::new_pipe_transport(
                    // Generate a new id for the pipeProducer if requested.
                    if keep_id {
                        producer_id
                    } else {
                        ProducerId::new()
                    },
                    pipe_consumer.kind(),
                    pipe_consumer.rtp_parameters().clone(),
                );
                producer_options.paused = pipe_consumer.producer_paused();
                producer_options.app_data = producer.app_data().clone();

                producer_options
            })
            .await?;

        // Ensure that the Producer has not been closed in the meanwhile. Dropping the pipe
        // Consumer and the pipe Producer on return closes them.
        if producer.closed() {
            return Err(PipeProducerToRouterError::ProducerClosed(producer_id));
        }

        // Ensure that the Producer pause state has not changed in the meanwhile and, if so, sync
        // the pipe Producer.
        if pipe_producer.paused() != producer.paused() {
            if producer.paused() {
                pipe_producer.pause().await.map_err(|error| {
                    PipeProducerToRouterError::ProduceFailed(ProduceError::Request(error))
                })?;
            } else {
                pipe_producer.resume().await.map_err(|error| {
                    PipeProducerToRouterError::ProduceFailed(ProduceError::Request(error))
                })?;
            }
        }

        // Pipe events from the pipe Consumer to the pipe Producer.
        pipe_consumer
            .on_close({
                let pipe_producer_weak = pipe_producer.downgrade();

                move || {
                    if let Some(pipe_producer) = pipe_producer_weak.upgrade() {
                        pipe_producer.close();
                    }
                }
            })
            .detach();
        pipe_consumer
            .on_pause({
                let executor = Arc::clone(&self.inner.executor);
                let pipe_producer_weak = pipe_producer.downgrade();

                move || {
                    if let Some(pipe_producer) = pipe_producer_weak.upgrade() {
                        let pause = pipe_producer.request_pause();

                        executor
                            .spawn(async move {
                                let _ = pause.await;
                            })
                            .detach();
                    }
                }
            })
            .detach();
        pipe_consumer
            .on_resume({
                let executor = Arc::clone(&self.inner.executor);
                let pipe_producer_weak = pipe_producer.downgrade();

                move || {
                    if let Some(pipe_producer) = pipe_producer_weak.upgrade() {
                        let resume = pipe_producer.request_resume();

                        executor
                            .spawn(async move {
                                let _ = resume.await;
                            })
                            .detach();
                    }
                }
            })
            .detach();

        // Pipe events from the pipe Producer to the pipe Consumer.
        pipe_producer
            .on_close({
                // Just to make sure consumer on local router outlives producer on the other
                // router.
                let pipe_consumer = pipe_consumer.clone();

                move || {
                    pipe_consumer.close();
                }
            })
            .detach();

        let pipe_producer = PipedProducer::new(pipe_producer, {
            let weak_producer = producer.downgrade();

            move |pipe_producer| {
                if let Some(producer) = weak_producer.upgrade() {
                    // In case `PipedProducer` was dropped without transforming into regular
                    // `Producer` first, we need to tie underlying pipe producer lifetime to the
                    // lifetime of original source producer in another router
                    producer
                        .on_close(move || {
                            pipe_producer.close();
                        })
                        .detach();
                }
            }
        });

        Ok(PipeProducerToRouterPair {
            pipe_consumer,
            pipe_producer,
        })
    }

    /// Pipes [`DataProducer`] with the given `data_producer_id` into another [`Router`] on same
    /// host.
    ///
    /// The target Router must belong to a Worker created by the same `WorkerManager` as this
    /// Router. Otherwise it is not found and [`PipeDataProducerToRouterError::RouterNotFound`] is
    /// returned.
    ///
    /// # Example
    /// ```rust
    /// use mediasoup::prelude::*;
    /// use std::net::{IpAddr, Ipv4Addr};
    ///
    /// # async fn f(worker_manager: WorkerManager) -> Result<(), Box<dyn std::error::Error>> {
    /// // Have two workers.
    /// let worker1 = worker_manager.create_worker(WorkerSettings::default()).await?;
    /// let worker2 = worker_manager.create_worker(WorkerSettings::default()).await?;
    ///
    /// // Create a router in each worker.
    /// let router1 = worker1.create_router(RouterOptions::default()).await?;
    /// let router2 = worker2.create_router(RouterOptions::default()).await?;
    ///
    /// // Produce in router1.
    /// let transport1 = router1
    ///     .create_webrtc_transport({
    ///         let mut options = WebRtcTransportOptions::new(WebRtcTransportListenInfos::new(
    ///             TransportListenInfo {
    ///                 protocol: TransportProtocol::Udp,
    ///                 ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
    ///                 announced_address: Some("9.9.9.1".to_string()),
    ///                 expose_internal_ip: None,
    ///                 port: None,
    ///                 port_range: None,
    ///                 flags: None,
    ///                 send_buffer_size: None,
    ///                 recv_buffer_size: None,
    ///                 tcp_validation_timeout_ms: None,
    ///             },
    ///         ));
    ///         options.enable_sctp = true;
    ///         options
    ///     })
    ///     .await?;
    /// let data_producer1 = transport1
    ///     .produce_data(DataProducerOptions::new_sctp(
    ///         SctpStreamParameters::new_unordered_with_life_time(666, 5000),
    ///     ))
    ///     .await?;
    ///
    /// // Pipe data_producer1 into router2.
    /// router1
    ///     .pipe_data_producer_to_router(
    ///         data_producer1.id(),
    ///         PipeToRouterOptions::new(router2.id())
    ///     )
    ///     .await?;
    ///
    /// // Consume data_producer1 from router2.
    /// let transport2 = router2
    ///     .create_webrtc_transport({
    ///         let mut options = WebRtcTransportOptions::new(WebRtcTransportListenInfos::new(
    ///             TransportListenInfo {
    ///                 protocol: TransportProtocol::Udp,
    ///                 ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
    ///                 announced_address: Some("9.9.9.1".to_string()),
    ///                 expose_internal_ip: None,
    ///                 port: None,
    ///                 port_range: None,
    ///                 flags: None,
    ///                 send_buffer_size: None,
    ///                 recv_buffer_size: None,
    ///                 tcp_validation_timeout_ms: None,
    ///             },
    ///         ));
    ///         options.enable_sctp = true;
    ///         options
    ///     })
    ///     .await?;
    /// let data_consumer2 = transport2
    ///     .consume_data(DataConsumerOptions::new_sctp(data_producer1.id()))
    ///     .await?;
    ///
    /// # Ok(())
    /// # }
    /// ```
    pub async fn pipe_data_producer_to_router(
        &self,
        data_producer_id: DataProducerId,
        pipe_to_router_options: PipeToRouterOptions,
    ) -> Result<PipeDataProducerToRouterPair, PipeDataProducerToRouterError> {
        debug!("pipe_data_producer_to_router()");

        let PipeToRouterOptions {
            router_id, keep_id, ..
        } = pipe_to_router_options;

        if router_id == self.id() {
            return Err(PipeDataProducerToRouterError::SameRouter);
        }

        let Some(router) = self.inner.worker.worker_manager().get_router(router_id) else {
            return Err(PipeDataProducerToRouterError::RouterNotFound(router_id));
        };

        let data_producer = match self
            .inner
            .data_producers
            .read()
            .get(&data_producer_id)
            .and_then(WeakDataProducer::upgrade)
        {
            Some(data_producer) => data_producer,
            None => {
                return Err(PipeDataProducerToRouterError::DataProducerNotFound(
                    data_producer_id,
                ));
            }
        };

        let pipe_transport_pair = self
            .get_or_create_pipe_transport_pair(&router, pipe_to_router_options)
            .await?;

        let pipe_data_consumer = pipe_transport_pair
            .local
            .consume_data(DataConsumerOptions::new_sctp(data_producer_id))
            .await?;

        let pipe_data_producer = pipe_transport_pair
            .remote
            .produce_data({
                let mut producer_options = DataProducerOptions::new_pipe_transport(
                    // Generate a new id for the pipeDataProducer if requested.
                    if keep_id {
                        data_producer_id
                    } else {
                        DataProducerId::new()
                    },
                    // We've created `DataConsumer` with SCTP above, so this should never panic
                    pipe_data_consumer.sctp_stream_parameters().unwrap(),
                );
                producer_options
                    .label
                    .clone_from(pipe_data_consumer.label());
                producer_options
                    .protocol
                    .clone_from(pipe_data_consumer.protocol());
                producer_options.app_data = data_producer.app_data().clone();

                producer_options
            })
            .await?;

        // Ensure that the DataProducer has not been closed in the meanwhile. Dropping the pipe
        // DataConsumer and the pipe DataProducer on return closes them.
        if data_producer.closed() {
            return Err(PipeDataProducerToRouterError::DataProducerClosed(
                data_producer_id,
            ));
        }

        // Pipe events from the pipe DataConsumer to the pipe DataProducer.
        pipe_data_consumer
            .on_close({
                let pipe_data_producer_weak = pipe_data_producer.downgrade();

                move || {
                    if let Some(pipe_data_producer) = pipe_data_producer_weak.upgrade() {
                        pipe_data_producer.close();
                    }
                }
            })
            .detach();
        // Pipe events from the pipe DataProducer to the pipe Consumer.
        pipe_data_producer
            .on_close({
                // Just to make sure consumer on local router outlives producer on the other
                // router.
                let pipe_data_consumer = pipe_data_consumer.clone();

                move || {
                    pipe_data_consumer.close();
                }
            })
            .detach();

        let pipe_data_producer = NonClosingDataProducer::new(pipe_data_producer, {
            let weak_data_producer = data_producer.downgrade();

            move |pipe_data_producer| {
                if let Some(data_producer) = weak_data_producer.upgrade() {
                    // In case `NonClosingDataProducer` was dropped without transforming into
                    // regular `DataProducer` first, we need to tie underlying pipe data producer
                    // lifetime to the lifetime of original source data producer in another router
                    data_producer
                        .on_close(move || {
                            pipe_data_producer.close();
                        })
                        .detach();
                }
            }
        });

        Ok(PipeDataProducerToRouterPair {
            pipe_data_consumer,
            pipe_data_producer,
        })
    }

    /// Check whether the given RTP capabilities are valid to consume the given producer.
    #[must_use]
    pub fn can_consume(
        &self,
        producer_id: &ProducerId,
        rtp_capabilities: &RtpCapabilities,
    ) -> bool {
        if let Some(producer) = self.get_producer(producer_id) {
            match ortc::can_consume(producer.consumable_rtp_parameters(), rtp_capabilities) {
                Ok(result) => result,
                Err(error) => {
                    error!("can_consume() | unexpected error: {}", error);
                    false
                }
            }
        } else {
            error!(
                "can_consume() | Producer with id \"{}\" not found",
                producer_id
            );
            false
        }
    }

    /// Update the Router media codecs. Once called, the return value of
    /// router.rtp_capabilities() changes.
    pub fn update_media_codecs(
        &mut self,
        media_codecs: Vec<RouterRtpCodecCapability>,
    ) -> Result<(), UpdateMediaCodecsError> {
        debug!("update_media_codecs()");

        let rtp_capabilities = ortc::generate_router_rtp_capabilities(media_codecs)
            .map_err(UpdateMediaCodecsError::FailedRtpCapabilitiesGeneration)?;

        let mut locked = self.inner.rtp_capabilities.lock().unwrap();
        *locked = rtp_capabilities;

        Ok(())
    }

    /// Callback is called when a new transport is created.
    pub fn on_new_transport<F: Fn(NewTransport<'_>) + Send + Sync + 'static>(
        &self,
        callback: F,
    ) -> HandlerId {
        self.inner.handlers.new_transport.add(Arc::new(callback))
    }

    /// Callback is called when a new RTP observer is created.
    pub fn on_new_rtp_observer<F: Fn(NewRtpObserver<'_>) + Send + Sync + 'static>(
        &self,
        callback: F,
    ) -> HandlerId {
        self.inner.handlers.new_rtp_observer.add(Arc::new(callback))
    }

    /// Callback is called when the worker this router belongs to is closed for whatever reason.
    /// The router itself is also closed. A `on_router_close` callbacks are triggered in all its
    /// transports all RTP observers.
    pub fn on_worker_close<F: FnOnce() + Send + 'static>(&self, callback: F) -> HandlerId {
        self.inner.handlers.worker_close.add(Box::new(callback))
    }

    /// Callback is called when the router is closed for whatever reason.
    ///
    /// NOTE: Callback will be called in place if router is already closed.
    pub fn on_close<F: FnOnce() + Send + 'static>(&self, callback: F) -> HandlerId {
        let handler_id = self.inner.handlers.close.add(Box::new(callback));
        if self.inner.closed.load(Ordering::Relaxed) {
            self.inner.handlers.close.call_simple();
        }
        handler_id
    }

    /// Callback is called when the router is closed for whatever reason, before the
    /// `worker_close` and `close` callbacks. It is used by the Transports and RtpObservers of the
    /// router to close themselves.
    ///
    /// NOTE: Callback will be called in place if router is already closed.
    pub(crate) fn on_children_close<F: FnOnce() + Send + 'static>(&self, callback: F) -> HandlerId {
        let handler_id = self.inner.handlers.children_close.add(Box::new(callback));
        if self.inner.closed.load(Ordering::Relaxed) {
            self.inner.handlers.children_close.call_simple();
        }
        handler_id
    }

    /// Downgrade `Router` to [`WeakRouter`] instance.
    #[must_use]
    pub fn downgrade(&self) -> WeakRouter {
        WeakRouter {
            inner: Arc::downgrade(&self.inner),
        }
    }

    async fn get_or_create_pipe_transport_pair(
        &self,
        router: &Router,
        pipe_to_router_options: PipeToRouterOptions,
    ) -> Result<PipeTransportPair, RequestError> {
        // Here we may have to create a new PipeTransport pair to connect source and
        // destination Routers. We just want to keep a PipeTransport pair for each
        // pair of Routers. Since this operation is async, it may happen that two
        // simultaneous calls piping to the same router, or from each of both Routers to the
        // other one, would end up generating two pairs of `PipeTransport`. To prevent that, both
        // Routers share, each in its `mapped_pipe_transports` behind `Mutex`, the same entry
        // with another `Mutex` on the pair of `PipeTransport`.

        let pipe_transport_pair_mutex = {
            // Both maps are always locked in the same order, so that two simultaneous calls
            // in opposite directions cannot deadlock.
            let (mut local_mapped_pipe_transports, mut remote_mapped_pipe_transports) =
                if self.id() < router.id() {
                    let local = self.inner.mapped_pipe_transports.lock();
                    let remote = router.inner.mapped_pipe_transports.lock();

                    (local, remote)
                } else {
                    let remote = router.inner.mapped_pipe_transports.lock();
                    let local = self.inner.mapped_pipe_transports.lock();

                    (local, remote)
                };

            let pipe_transport_pair_mutex = local_mapped_pipe_transports
                .get(&router.id())
                .or_else(|| remote_mapped_pipe_transports.get(&self.id()))
                .cloned()
                .unwrap_or_default();

            local_mapped_pipe_transports
                .insert(router.id(), Arc::clone(&pipe_transport_pair_mutex));
            remote_mapped_pipe_transports.insert(self.id(), Arc::clone(&pipe_transport_pair_mutex));

            pipe_transport_pair_mutex
        };

        let mut pipe_transport_pair_guard = pipe_transport_pair_mutex.lock().await;

        let pipe_transport_pair = match pipe_transport_pair_guard
            .as_ref()
            .and_then(|pipe_transport_pair| pipe_transport_pair.upgrade(self.id()))
        {
            Some(pipe_transport_pair) => pipe_transport_pair,
            None => {
                let pipe_transport_pair = self
                    .create_pipe_transport_pair(router, pipe_to_router_options)
                    .await?;
                pipe_transport_pair_guard.replace(pipe_transport_pair.downgrade(self.id()));

                pipe_transport_pair
            }
        };

        Ok(pipe_transport_pair)
    }

    async fn create_pipe_transport_pair(
        &self,
        router: &Router,
        pipe_to_router_options: PipeToRouterOptions,
    ) -> Result<PipeTransportPair, RequestError> {
        let PipeToRouterOptions {
            router_id: _,
            keep_id: _,
            listen_info,
            enable_sctp,
            max_send_message_size,
            max_receive_message_size,
            sctp_send_buffer_size,
            sctp_per_stream_send_queue_limit,
            sctp_max_receiver_window_buffer_size,
            sctp_default_stream_buffered_amount_low_threshold,
            sctp_zero_checksum,
            enable_rtx,
            enable_srtp,
        } = pipe_to_router_options;

        let remote_router_id = router.id();

        let mut transport_options = PipeTransportOptions::new(listen_info);

        transport_options.enable_sctp = enable_sctp;
        transport_options.max_send_message_size = max_send_message_size;
        transport_options.max_receive_message_size = max_receive_message_size;
        transport_options.sctp_send_buffer_size = sctp_send_buffer_size;
        transport_options.sctp_per_stream_send_queue_limit = sctp_per_stream_send_queue_limit;
        transport_options.sctp_max_receiver_window_buffer_size =
            sctp_max_receiver_window_buffer_size;
        transport_options.sctp_default_stream_buffered_amount_low_threshold =
            sctp_default_stream_buffered_amount_low_threshold;
        transport_options.sctp_zero_checksum = sctp_zero_checksum;
        transport_options.enable_rtx = enable_rtx;
        transport_options.enable_srtp = enable_srtp;
        transport_options.app_data = AppData::default();
        let local_pipe_transport_fut = self.create_pipe_transport(transport_options.clone());

        let remote_pipe_transport_fut = router.create_pipe_transport(transport_options);

        let (local_pipe_transport, remote_pipe_transport) =
            future::try_zip(local_pipe_transport_fut, remote_pipe_transport_fut).await?;

        let local_connect_fut = local_pipe_transport.connect({
            let tuple = remote_pipe_transport.tuple();

            PipeTransportRemoteParameters {
                ip: tuple.local_address().parse::<IpAddr>().unwrap(),
                port: tuple.local_port(),
                srtp_parameters: remote_pipe_transport.srtp_parameters(),
            }
        });

        let remote_connect_fut = remote_pipe_transport.connect({
            let tuple = local_pipe_transport.tuple();

            PipeTransportRemoteParameters {
                ip: tuple.local_address().parse::<IpAddr>().unwrap(),
                port: tuple.local_port(),
                srtp_parameters: local_pipe_transport.srtp_parameters(),
            }
        });

        future::try_zip(local_connect_fut, remote_connect_fut).await?;

        let local_router_id = self.id();

        for (pipe_transport, other_pipe_transport) in [
            (&local_pipe_transport, &remote_pipe_transport),
            (&remote_pipe_transport, &local_pipe_transport),
        ] {
            pipe_transport
                .on_close({
                    // Weak, otherwise each PipeTransport of the pair would keep the other one
                    // alive forever.
                    let other_pipe_transport_weak = other_pipe_transport.downgrade();
                    let local_mapped_pipe_transports =
                        Arc::clone(&self.inner.mapped_pipe_transports);
                    let remote_mapped_pipe_transports =
                        Arc::clone(&router.inner.mapped_pipe_transports);

                    Box::new(move || {
                        if let Some(other_pipe_transport) = other_pipe_transport_weak.upgrade() {
                            other_pipe_transport.close();
                        }

                        local_mapped_pipe_transports
                            .lock()
                            .remove(&remote_router_id);
                        remote_mapped_pipe_transports
                            .lock()
                            .remove(&local_router_id);
                    })
                })
                .detach();
        }

        Ok(PipeTransportPair {
            local: local_pipe_transport,
            remote: remote_pipe_transport,
        })
    }

    fn after_transport_creation(&self, transport: &impl TransportGeneric) {
        {
            let producers_weak = Arc::downgrade(&self.inner.producers);
            transport
                .on_new_producer(Arc::new(move |producer| {
                    let producer_id = producer.id();
                    if let Some(producers) = producers_weak.upgrade() {
                        producers.write().insert(producer_id, producer.downgrade());
                    }
                    {
                        let producers_weak = producers_weak.clone();
                        producer
                            .on_close(move || {
                                if let Some(producers) = producers_weak.upgrade() {
                                    producers.write().remove(&producer_id);
                                }
                            })
                            .detach();
                    }
                }))
                .detach();
        }
        {
            let data_producers_weak = Arc::downgrade(&self.inner.data_producers);
            transport
                .on_new_data_producer(Arc::new(move |data_producer| {
                    let data_producer_id = data_producer.id();
                    if let Some(data_producers) = data_producers_weak.upgrade() {
                        data_producers
                            .write()
                            .insert(data_producer_id, data_producer.downgrade());
                    }
                    {
                        let data_producers_weak = data_producers_weak.clone();
                        data_producer
                            .on_close(move || {
                                if let Some(data_producers) = data_producers_weak.upgrade() {
                                    data_producers.write().remove(&data_producer_id);
                                }
                            })
                            .detach();
                    }
                }))
                .detach();
        }
    }

    pub(crate) fn has_producer(&self, producer_id: &ProducerId) -> bool {
        self.inner.producers.read().contains_key(producer_id)
    }

    pub(crate) fn get_producer(&self, producer_id: &ProducerId) -> Option<Producer> {
        self.inner.producers.read().get(producer_id)?.upgrade()
    }

    pub(crate) fn has_data_producer(&self, data_producer_id: &DataProducerId) -> bool {
        self.inner
            .data_producers
            .read()
            .contains_key(data_producer_id)
    }

    pub(crate) fn get_data_producer(
        &self,
        data_producer_id: &DataProducerId,
    ) -> Option<DataProducer> {
        self.inner
            .data_producers
            .read()
            .get(data_producer_id)?
            .upgrade()
    }

    #[cfg(test)]
    pub(crate) fn close(&self) {
        self.inner.close();
    }
}

/// [`WeakRouter`] doesn't own router instance on mediasoup-worker and will not prevent one from
/// being destroyed once last instance of regular [`Router`] is dropped.
///
/// [`WeakRouter`] vs [`Router`] is similar to [`Weak`] vs [`Arc`].
#[derive(Clone)]
pub struct WeakRouter {
    inner: Weak<Inner>,
}

impl fmt::Debug for WeakRouter {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("WeakRouter").finish()
    }
}

impl WeakRouter {
    /// Attempts to upgrade `WeakRouter` to [`Router`] if last instance of one wasn't dropped yet.
    #[must_use]
    pub fn upgrade(&self) -> Option<Router> {
        let inner = self.inner.upgrade()?;

        Some(Router { inner })
    }
}
