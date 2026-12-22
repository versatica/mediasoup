//! A transport connects an endpoint with a mediasoup router and enables transmission of media
//! in both directions by means of [`Producer`], [`Consumer`], [`DataProducer`] and
//! [`DataConsumer`] instances created on it.
//!
//! mediasoup implements the following transports:
//! * [`WebRtcTransport`](crate::webrtc_transport::WebRtcTransport)
//! * [`PlainTransport`](crate::plain_transport::PlainTransport)
//! * [`PipeTransport`](crate::pipe_transport::PipeTransport)
//! * [`DirectTransport`](crate::direct_transport::DirectTransport)

use crate::channel::{Channel, ChannelRequestResponse};
use crate::consumer::Consumer;
use crate::data_consumer::DataConsumer;
use crate::data_producer::DataProducer;
use crate::producer::Producer;
use crate::router::Router;
use crate::{fbs_conversions, ortc};
use async_executor::Executor;
use async_trait::async_trait;
use event_listener_primitives::HandlerId;
use log::warn;
use mediasoup_sys::fbs;
use mediasoup_types::{
    AppData, ConsumeDataError, ConsumeError, ConsumerId, ConsumerOptions, ConsumerType,
    DataConsumerId, DataConsumerOptions, DataConsumerType, DataProducerId, DataProducerOptions,
    DataProducerType, MediaKind, ProduceDataError, ProduceError, ProducerId, ProducerOptions,
    RequestError, RtpEncodingParameters, SctpStreamParameters, Stats, TransportId,
    TransportTraceEventData, TransportTraceEventType, TransportType,
};
use parking_lot::Mutex;
use std::error::Error;
use std::fmt::Debug;
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Arc;
use uuid::Uuid;

/// A transport connects an endpoint with a mediasoup router and enables transmission of media in
/// both directions by means of [`Producer`], [`Consumer`], [`DataProducer`] and [`DataConsumer`]
/// instances created on it.
///
/// mediasoup implements the following transports:
/// * [`WebRtcTransport`](crate::webrtc_transport::WebRtcTransport)
/// * [`PlainTransport`](crate::plain_transport::PlainTransport)
/// * [`PipeTransport`](crate::pipe_transport::PipeTransport)
/// * [`DirectTransport`](crate::direct_transport::DirectTransport)
///
/// For additional methods see [`TransportGeneric`].
#[async_trait]
pub trait Transport: Debug + Send + Sync {
    /// Transport id.
    #[must_use]
    fn id(&self) -> TransportId;

    /// Custom application data.
    #[must_use]
    fn app_data(&self) -> &AppData;

    /// Whether the transport is closed.
    #[must_use]
    fn closed(&self) -> bool;

    /// Returns current stats of the transport.
    async fn get_stats(&self) -> Result<Vec<Stats>, RequestError>;

    /// Instructs the router to receive audio or video RTP (or SRTP depending on the transport).
    /// This is the way to inject media into mediasoup.
    ///
    /// Transport will be kept alive as long as at least one producer instance is alive.
    ///
    /// # Notes on usage
    /// Check the [RTP Parameters and Capabilities](https://mediasoup.org/documentation/v3/mediasoup/rtp-parameters-and-capabilities/)
    /// section for more details (TypeScript-oriented, but concepts apply here as well).
    async fn produce(&self, producer_options: ProducerOptions) -> Result<Producer, ProduceError>;

    /// Instructs the router to send audio or video RTP (or SRTP depending on the transport).
    /// This is the way to extract media from mediasoup.
    ///
    /// Transport will be kept alive as long as at least one consumer instance is alive.
    ///
    /// # Notes on usage
    /// Check the [RTP Parameters and Capabilities](https://mediasoup.org/documentation/v3/mediasoup/rtp-parameters-and-capabilities/)
    /// section for more details (TypeScript-oriented, but concepts apply here as well).
    ///
    /// When creating a consumer it's recommended to set [`ConsumerOptions::paused`] to `true`, then
    /// transmit the consumer parameters to the consuming endpoint and, once the consuming endpoint
    /// has created its local side consumer, unpause the server side consumer using the
    /// [`Consumer::resume()`] method.
    ///
    /// Reasons for create the server side consumer in `paused` mode:
    /// * If the remote endpoint is a WebRTC browser or application and it receives a RTP packet of
    ///   the new consumer before the remote [`RTCPeerConnection`](https://developer.mozilla.org/en-US/docs/Web/API/RTCPeerConnection)
    ///   is ready to process it (this is, before the remote consumer is created in the remote
    ///   endpoint) it may happen that the `RTCPeerConnection` will wrongly associate the SSRC of
    ///   the received packet to an already existing SDP `m=` section, so the imminent creation of
    ///   the new consumer and its associated `m=` section will fail.
    ///   * Related [issue](https://github.com/versatica/libmediasoupclient/issues/57).
    /// * Also, when creating a video consumer, this is an optimization to make it possible for the
    ///   consuming endpoint to render the video as far as possible. If the server side consumer was
    ///   created with `paused: false`, mediasoup will immediately request a key frame to the
    ///   producer and that key frame may reach the consuming endpoint even before it's ready to
    ///   consume it, generating "black" video until the device requests a keyframe by itself.
    async fn consume(&self, consumer_options: ConsumerOptions) -> Result<Consumer, ConsumeError>;

    /// Instructs the router to receive data messages. Those messages can be delivered by an
    /// endpoint via SCTP protocol (AKA [`DataChannel`](https://developer.mozilla.org/en-US/docs/Web/API/RTCDataChannel)
    /// in WebRTC) or can be directly sent from the Rust application if the transport is a
    /// [`DirectTransport`](crate::direct_transport::DirectTransport).
    ///
    /// Transport will be kept alive as long as at least one data producer instance is alive.
    async fn produce_data(
        &self,
        data_producer_options: DataProducerOptions,
    ) -> Result<DataProducer, ProduceDataError>;

    /// Instructs the router to send data messages to the endpoint via SCTP protocol (AKA
    /// [`DataChannel`](https://developer.mozilla.org/en-US/docs/Web/API/RTCDataChannel) in WebRTC)
    /// or directly to the Rust process if the transport is a
    /// [`DirectTransport`](crate::direct_transport::DirectTransport).
    ///
    /// Transport will be kept alive as long as at least one data consumer instance is alive.
    async fn consume_data(
        &self,
        data_consumer_options: DataConsumerOptions,
    ) -> Result<DataConsumer, ConsumeDataError>;

    /// Instructs the transport to emit "trace" events. For monitoring purposes. Use with caution.
    async fn enable_trace_event(
        &self,
        types: Vec<TransportTraceEventType>,
    ) -> Result<(), RequestError>;

    /// Callback is called when a new producer is created.
    fn on_new_producer(
        &self,
        callback: Arc<dyn Fn(&Producer) + Send + Sync + 'static>,
    ) -> HandlerId;

    /// Callback is called when a new consumer is created.
    fn on_new_consumer(
        &self,
        callback: Arc<dyn Fn(&Consumer) + Send + Sync + 'static>,
    ) -> HandlerId;

    /// Callback is called when a new data producer is created.
    fn on_new_data_producer(
        &self,
        callback: Arc<dyn Fn(&DataProducer) + Send + Sync + 'static>,
    ) -> HandlerId;

    /// Callback is called when a new data consumer is created.
    fn on_new_data_consumer(
        &self,
        callback: Arc<dyn Fn(&DataConsumer) + Send + Sync + 'static>,
    ) -> HandlerId;

    /// See [`Transport::enable_trace_event()`]
    fn on_trace(
        &self,
        callback: Arc<dyn Fn(&TransportTraceEventData) + Send + Sync + 'static>,
    ) -> HandlerId;

    /// Callback is called when the router this transport belongs to is closed for whatever reason.
    /// The transport itself is also closed. `on_transport_close` callbacks are also called on all
    /// its producers and consumers.
    fn on_router_close(&self, callback: Box<dyn FnOnce() + Send + 'static>) -> HandlerId;

    /// Callback is called when the router is closed for whatever reason.
    ///
    /// NOTE: Callback will be called in place if transport is already closed.
    fn on_close(&self, callback: Box<dyn FnOnce() + Send + 'static>) -> HandlerId;
}

/// Generic transport trait with methods available on all transports in addition to [`Transport`].
#[async_trait]
pub trait TransportGeneric: Transport + Clone + 'static {
    /// Dump data structure specific to each transport.
    #[doc(hidden)]
    type Dump: Debug + 'static;

    /// Dump Transport.
    async fn dump(&self) -> Result<Self::Dump, RequestError>;
}

#[async_trait]
pub(crate) trait TransportImpl: TransportGeneric {
    fn router(&self) -> &Router;

    fn channel(&self) -> &Channel;

    fn executor(&self) -> &Arc<Executor<'static>>;

    fn next_mid_for_consumers(&self) -> &AtomicUsize;

    fn cname_for_producers(&self) -> &Mutex<Option<String>>;

    /// Returns the negotiated max outbound SCTP streams (only known once the SCTP
    /// association is connected).
    /// Used by allocate_sctp_stream_id() to guard against exceeding negotiated limit.
    fn sctp_negotiated_max_outbound_streams(&self) -> Option<u16>;

    fn used_sctp_stream_ids(&self) -> &Mutex<Vec<bool>>;

    fn next_sctp_stream_id(&self) -> &Mutex<u16>;

    fn allocate_sctp_stream_id(&self) -> Option<u16> {
        let mut used = self.used_sctp_stream_ids().lock();
        let mut next_guard = self.next_sctp_stream_id().lock();

        if let Some(max) = self.sctp_negotiated_max_outbound_streams() {
            if *next_guard >= max {
                warn!(
                    "SCTP next stream id exceeds negotiated max outbound streams, resetting to 0"
                );
                *next_guard = 0;
            }
        }

        let len = used.len();
        let start = *next_guard as usize;

        for i in 0..len {
            let candidate = (start + i) % len;
            if let Some(is_used) = used.get_mut(candidate) {
                if !*is_used {
                    *is_used = true;

                    let candidate = candidate as u16;
                    *next_guard = candidate.wrapping_add(1);

                    return Some(candidate);
                }
            }
        }

        None
    }

    fn deallocate_sctp_stream_id(&self, sctp_stream_id: u16) {
        let used_sctp_stream_ids = self.used_sctp_stream_ids();
        if let Some(used) = used_sctp_stream_ids.lock().get_mut(sctp_stream_id as usize) {
            *used = false;
        }
    }

    async fn dump_impl(
        &self,
    ) -> Result<ChannelRequestResponse<fbs::rtc::TransportDumpRequest>, RequestError> {
        self.channel()
            .request(fbs::rtc::TransportDumpRequest::builder(), self.id())
            .await
    }

    async fn get_stats_impl(&self) -> Result<Vec<Stats>, RequestError> {
        let response = self
            .channel()
            .request(fbs::rtc::TransportGetStatsRequest::builder(), self.id())
            .await?;

        fbs_conversions::stats_from_fbs(response.body()?).map_err(RequestError::ResponseConversion)
    }

    async fn set_max_incoming_bitrate_impl(&self, bitrate: u64) -> Result<(), RequestError> {
        self.channel()
            .request(
                fbs::rtc::TransportSetMaxIncomingBitrateRequest::builder()
                    .max_incoming_bitrate(bitrate),
                self.id(),
            )
            .await?;

        Ok(())
    }

    async fn set_max_outgoing_bitrate_impl(&self, bitrate: u64) -> Result<(), RequestError> {
        self.channel()
            .request(
                fbs::rtc::TransportSetMaxOutgoingBitrateRequest::builder()
                    .max_outgoing_bitrate(bitrate),
                self.id(),
            )
            .await?;

        Ok(())
    }

    async fn enable_trace_event_impl(
        &self,
        types: Vec<TransportTraceEventType>,
    ) -> Result<(), RequestError> {
        self.channel()
            .request(
                fbs::rtc::TransportEnableTraceEventRequest::builder().events(
                    types
                        .into_iter()
                        .map(fbs_conversions::transport_trace_event_type_to_fbs)
                        .collect::<Vec<_>>(),
                ),
                self.id(),
            )
            .await?;

        Ok(())
    }

    async fn set_min_outgoing_bitrate_impl(&self, bitrate: u64) -> Result<(), RequestError> {
        self.channel()
            .request(
                fbs::rtc::TransportSetMinOutgoingBitrateRequest::builder()
                    .min_outgoing_bitrate(bitrate),
                self.id(),
            )
            .await?;

        Ok(())
    }

    async fn produce_impl(
        &self,
        producer_options: ProducerOptions,
        transport_type: TransportType,
        enable_bwe: bool,
    ) -> Result<Producer, ProduceError> {
        if let Some(id) = &producer_options.id {
            if self.router().has_producer(id) {
                return Err(ProduceError::AlreadyExists(*id));
            }
        }

        let ProducerOptions {
            id,
            kind,
            mut rtp_parameters,
            paused,
            key_frame_request_delay,
            enable_mediasoup_packet_id_header_extension,
            app_data,
            ..
        } = producer_options;

        ortc::validate_and_normalize_rtp_parameters(&mut rtp_parameters)
            .map_err(ProduceError::IncorrectRtpParameters)?;

        if rtp_parameters.encodings.is_empty() {
            rtp_parameters
                .encodings
                .push(RtpEncodingParameters::default());
        }

        // A transport that doesn't run bandwidth estimation must not negotiate it, so whatever was
        // given for it is dropped rather than honoured.
        if !enable_bwe {
            ortc::disable_bwe_in_rtp_parameters(&mut rtp_parameters);
        }

        // Don't do this in PipeTransports since there we must keep CNAME value in each Producer.
        if transport_type != TransportType::Pipe {
            let mut cname_for_producers = self.cname_for_producers().lock();
            if let Some(cname_for_producers) = cname_for_producers.as_ref() {
                rtp_parameters.rtcp.cname = Some(cname_for_producers.clone());
            } else if let Some(cname) = rtp_parameters.rtcp.cname.as_ref() {
                // If CNAME is given and we don't have yet a CNAME for Producers in this
                // Transport, take it.
                cname_for_producers.replace(cname.clone());
            } else {
                // Otherwise if we don't have yet a CNAME for Producers and the RTP parameters
                // do not include CNAME, create a random one.
                let cname = Uuid::new_v4().to_string();
                cname_for_producers.replace(cname.clone());

                // Override Producer's CNAME.
                rtp_parameters.rtcp.cname = Some(cname);
            }
        }
        // In a PipeTransport, give a random CNAME to a Producer that comes without one. Its own
        // one, since a CNAME shared with the other Producers without CNAME would tell the worker
        // that they all come from a same sender and share its clock.
        else if rtp_parameters.rtcp.cname.is_none() {
            rtp_parameters.rtcp.cname = Some(Uuid::new_v4().to_string());
        }

        let router_rtp_capabilities = self.router().rtp_capabilities();

        let rtp_mapping = ortc::get_producer_rtp_parameters_mapping(
            &mut rtp_parameters,
            &router_rtp_capabilities,
        )
        .map_err(ProduceError::FailedRtpParametersMapping)?;

        let consumable_rtp_parameters = ortc::get_consumable_rtp_parameters(
            kind,
            &rtp_parameters,
            &router_rtp_capabilities,
            &rtp_mapping,
        );

        let producer_id = id.unwrap_or_else(ProducerId::new);

        let _buffer_guard = self.channel().buffer_messages_for(producer_id.into());

        let response = self
            .channel()
            .request(
                fbs::rtc::TransportProduceRequest::builder()
                    .producer_id(producer_id.to_string())
                    .kind(fbs_conversions::media_kind_to_fbs(kind))
                    .rtp_parameters(fbs_conversions::rtp_parameters_to_fbs(&rtp_parameters))
                    .rtp_mapping(fbs_conversions::producer_rtp_mapping_to_fbs(&rtp_mapping))
                    .paused(paused)
                    .key_frame_request_delay(key_frame_request_delay)
                    .enable_mediasoup_packet_id_header_extension(
                        enable_mediasoup_packet_id_header_extension,
                    ),
                self.id(),
            )
            .await
            .map_err(ProduceError::Request)?;
        let body = response.body().map_err(ProduceError::Request)?;
        let r#type = (|| -> Result<_, Box<dyn Error + Send + Sync>> {
            fbs_conversions::producer_type_from_fbs(body.type_()?)
        })()
        .map_err(|error| ProduceError::Request(RequestError::ResponseConversion(error)))?;

        let producer_fut = Producer::new(
            producer_id,
            kind,
            r#type,
            rtp_parameters,
            consumable_rtp_parameters,
            paused,
            Arc::clone(self.executor()),
            self.channel().clone(),
            app_data,
            Arc::new(self.clone()),
            transport_type == TransportType::Direct,
        );

        Ok(producer_fut.await)
    }

    async fn consume_impl(
        &self,
        consumer_options: ConsumerOptions,
        transport_type: TransportType,
        rtx: bool,
        enable_bwe: bool,
    ) -> Result<Consumer, ConsumeError> {
        let ConsumerOptions {
            producer_id,
            rtp_capabilities,
            paused,
            mid,
            preferred_layers,
            enable_rtx,
            ignore_dtx,
            pipe,
            app_data,
            ..
        } = consumer_options;
        ortc::validate_rtp_capabilities(&rtp_capabilities)
            .map_err(ConsumeError::FailedRtpCapabilitiesValidation)?;

        let producer = match self.router().get_producer(&producer_id) {
            Some(producer) => producer,
            None => {
                return Err(ConsumeError::ProducerNotFound(producer_id));
            }
        };

        let enable_rtx = enable_rtx.unwrap_or(producer.kind() == MediaKind::Video);

        let rtp_parameters = if transport_type == TransportType::Pipe {
            ortc::get_pipe_consumer_rtp_parameters(producer.consumable_rtp_parameters(), rtx)
        } else {
            let mid = mid.filter(|mid| !mid.is_empty());
            let enable_mid = !pipe || mid.is_some();
            let mut rtp_parameters = ortc::get_consumer_rtp_parameters(
                producer.consumable_rtp_parameters(),
                &rtp_capabilities,
                pipe,
                enable_mid,
                enable_rtx,
                enable_bwe,
            )
            .map_err(ConsumeError::BadConsumerRtpParameters)?;

            // Set MID. A pipe consumer only gets one if given.
            rtp_parameters.mid = mid.or_else(|| {
                if !enable_mid {
                    return None;
                }

                // We use up to 8 bytes for MID (string).
                let next_mid_for_consumers = self
                    .next_mid_for_consumers()
                    .fetch_add(1, Ordering::Relaxed);
                let mid = next_mid_for_consumers % 100_000_000;
                Some(format!("{mid}"))
            });

            rtp_parameters
        };

        let consumer_id = ConsumerId::new();

        let r#type = if transport_type == TransportType::Pipe || pipe {
            ConsumerType::Pipe
        } else {
            producer.r#type().into()
        };

        let _buffer_guard = self.channel().buffer_messages_for(consumer_id.into());

        let response = self
            .channel()
            .request(
                fbs::rtc::TransportConsumeRequest::builder()
                    .consumer_id(consumer_id.to_string())
                    .producer_id(producer.id().to_string())
                    .kind(fbs_conversions::media_kind_to_fbs(producer.kind()))
                    .rtp_parameters(fbs_conversions::rtp_parameters_to_fbs(&rtp_parameters))
                    .type_(if r#type == ConsumerType::Pipe {
                        fbs::rtc::rtp::types::RtpParametersType::Pipe
                    } else {
                        fbs_conversions::producer_type_to_fbs(producer.r#type())
                    })
                    .consumable_rtp_encodings(fbs_conversions::rtp_encoding_parameters_to_fbs(
                        &producer.consumable_rtp_parameters().encodings,
                    ))
                    .paused(paused)
                    .preferred_layers(preferred_layers.map(fbs_conversions::consumer_layers_to_fbs))
                    .ignore_dtx(ignore_dtx),
                self.id(),
            )
            .await
            .map_err(ConsumeError::Request)?;
        let body = response.body().map_err(ConsumeError::Request)?;
        let (paused, producer_paused, score, preferred_layers) =
            (|| -> Result<_, Box<dyn Error + Send + Sync>> {
                Ok((
                    body.paused()?,
                    body.producer_paused()?,
                    fbs_conversions::consumer_score_from_fbs(body.score()?)?,
                    body.preferred_layers()?
                        .map(fbs_conversions::consumer_layers_from_fbs)
                        .transpose()?,
                ))
            })()
            .map_err(|error| ConsumeError::Request(RequestError::ResponseConversion(error)))?;

        Ok(Consumer::new(
            consumer_id,
            producer,
            r#type,
            rtp_parameters,
            paused,
            Arc::clone(self.executor()),
            self.channel().clone(),
            producer_paused,
            score,
            preferred_layers,
            app_data,
            Arc::new(self.clone()),
        ))
    }

    async fn produce_data_impl(
        &self,
        r#type: DataProducerType,
        data_producer_options: DataProducerOptions,
        transport_type: TransportType,
    ) -> Result<DataProducer, ProduceDataError> {
        if let Some(id) = &data_producer_options.id {
            if self.router().has_data_producer(id) {
                return Err(ProduceDataError::AlreadyExists(*id));
            }
        }

        match r#type {
            DataProducerType::Sctp => {
                if data_producer_options.sctp_stream_parameters.is_none() {
                    return Err(ProduceDataError::SctpStreamParametersRequired);
                }
            }
            DataProducerType::Direct => {
                if data_producer_options.sctp_stream_parameters.is_some() {
                    warn!(
                        "sctp_stream_parameters are ignored when producing data on a DirectTransport",
                    );
                }
            }
        }

        let DataProducerOptions {
            id,
            sctp_stream_parameters,
            label,
            protocol,
            paused,
            app_data,
            ..
        } = data_producer_options;

        let data_producer_id = id.unwrap_or_else(DataProducerId::new);

        let _buffer_guard = self.channel().buffer_messages_for(data_producer_id.into());

        let response = self
            .channel()
            .request(
                fbs::rtc::TransportProduceDataRequest::builder()
                    .data_producer_id(data_producer_id.to_string())
                    .type_(fbs_conversions::data_producer_type_to_fbs(r#type))
                    .sctp_stream_parameters(
                        sctp_stream_parameters
                            .as_ref()
                            .map(fbs_conversions::sctp_stream_parameters_to_fbs),
                    )
                    .label(label.as_str())
                    .protocol(protocol.as_str())
                    .paused(paused),
                self.id(),
            )
            .await
            .map_err(ProduceDataError::Request)?;
        let dump = fbs_conversions::data_producer_dump_from_fbs(
            response.body().map_err(ProduceDataError::Request)?,
        )
        .map_err(|error| ProduceDataError::Request(RequestError::ResponseConversion(error)))?;

        Ok(DataProducer::new(
            data_producer_id,
            dump.r#type,
            dump.sctp_stream_parameters,
            dump.label,
            dump.protocol,
            dump.paused,
            Arc::clone(self.executor()),
            self.channel().clone(),
            app_data,
            Arc::new(self.clone()),
            transport_type == TransportType::Direct,
        ))
    }

    async fn consume_data_impl(
        &self,
        r#type: DataConsumerType,
        data_consumer_options: DataConsumerOptions,
        transport_type: TransportType,
    ) -> Result<DataConsumer, ConsumeDataError> {
        let DataConsumerOptions {
            data_producer_id,
            ordered,
            max_packet_life_time,
            max_retransmits,
            paused,
            subchannels,
            app_data,
            ..
        } = data_consumer_options;

        let data_producer = match self.router().get_data_producer(&data_producer_id) {
            Some(data_producer) => data_producer,
            None => {
                return Err(ConsumeDataError::DataProducerNotFound(data_producer_id));
            }
        };

        let sctp_stream_parameters = match r#type {
            DataConsumerType::Sctp => {
                let stream_id = self
                    .allocate_sctp_stream_id()
                    .ok_or(ConsumeDataError::NoSctpStreamId)?;
                let mut sctp_stream_parameters = data_producer.sctp_stream_parameters().map_or(
                    SctpStreamParameters {
                        stream_id,
                        ordered: true,
                        max_packet_life_time: None,
                        max_retransmits: None,
                    },
                    |mut sctp_parameters| {
                        sctp_parameters.stream_id = stream_id;

                        sctp_parameters
                    },
                );
                if let Some(ordered) = ordered {
                    sctp_stream_parameters.ordered = ordered;

                    if ordered {
                        sctp_stream_parameters.max_packet_life_time = None;
                        sctp_stream_parameters.max_retransmits = None;
                    }
                }
                if ordered != Some(true)
                    && (max_packet_life_time.is_some() || max_retransmits.is_some())
                {
                    sctp_stream_parameters.ordered = false;
                    sctp_stream_parameters.max_packet_life_time = max_packet_life_time;
                    sctp_stream_parameters.max_retransmits = max_retransmits;
                }

                Some(sctp_stream_parameters)
            }
            DataConsumerType::Direct => {
                if ordered.is_some() || max_packet_life_time.is_some() || max_retransmits.is_some()
                {
                    warn!("ordered, max_packet_life_time and max_retransmits are ignored when consuming data on a DirectTransport");
                }
                None
            }
        };

        let data_consumer_id = DataConsumerId::new();

        let _buffer_guard = self.channel().buffer_messages_for(data_consumer_id.into());

        let response = self
            .channel()
            .request(
                fbs::rtc::TransportConsumeDataRequest::builder()
                    .data_consumer_id(data_consumer_id.to_string())
                    .data_producer_id(data_producer.id().to_string())
                    .type_(fbs_conversions::data_consumer_type_to_fbs(r#type))
                    .sctp_stream_parameters(
                        sctp_stream_parameters
                            .as_ref()
                            .map(fbs_conversions::sctp_stream_parameters_to_fbs),
                    )
                    .label(data_producer.label().as_str())
                    .protocol(data_producer.protocol().as_str())
                    .paused(paused)
                    .subchannels(subchannels.as_deref()),
                self.id(),
            )
            .await
            .map_err(|error| {
                // No DataConsumer will use the allocated SCTP stream id, so release it.
                if let Some(sctp_stream_parameters) = &sctp_stream_parameters {
                    self.deallocate_sctp_stream_id(sctp_stream_parameters.stream_id);
                }

                ConsumeDataError::Request(error)
            })?;
        let dump = fbs_conversions::data_consumer_dump_from_fbs(
            response.body().map_err(ConsumeDataError::Request)?,
        )
        .map_err(|error| ConsumeDataError::Request(RequestError::ResponseConversion(error)))?;

        let data_consumer = DataConsumer::new(
            data_consumer_id,
            dump.r#type,
            dump.sctp_stream_parameters,
            dump.label,
            dump.protocol,
            dump.paused,
            data_producer,
            Arc::clone(self.executor()),
            self.channel().clone(),
            dump.data_producer_paused,
            dump.subchannels,
            app_data,
            Arc::new(self.clone()),
            transport_type == TransportType::Direct,
        );

        if let Some(sctp_stream_parameters) = data_consumer.sctp_stream_parameters() {
            let stream_id = sctp_stream_parameters.stream_id;
            let transport = self.clone();
            data_consumer
                .on_close(move || {
                    transport.deallocate_sctp_stream_id(stream_id);
                })
                .detach();
        }

        Ok(data_consumer)
    }
}
