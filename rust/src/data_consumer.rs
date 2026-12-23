//! A data consumer represents an endpoint capable of receiving data messages from a mediasoup
//! [`Router`](crate::router::Router).
//!
//! A data consumer can use [SCTP](https://tools.ietf.org/html/rfc4960) (AKA
//! DataChannel) to receive those messages, or can directly receive them in the Rust application
//! if the data consumer was created on top of a
//! [`DirectTransport`](crate::direct_transport::DirectTransport).

#[cfg(test)]
mod tests;

use crate::channel::{Channel, SubscriptionHandler};
use crate::data_producer::{DataProducer, WeakDataProducer};
use crate::fbs_conversions;
use crate::transport::TransportChildren;
use async_executor::Executor;
use event_listener_primitives::{Bag, BagOnce, HandlerId};
use log::{debug, error};
use mediasoup_sys::fbs;
use mediasoup_types::{
    AppData, DataConsumerDump, DataConsumerId, DataConsumerStats, DataConsumerType, DataMessage,
    DataProducerId, RequestError, SctpStreamParameters, Stats,
};
use parking_lot::Mutex;
use std::borrow::Cow;
use std::fmt;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Weak};

#[derive(Default)]
#[allow(clippy::type_complexity)]
struct Handlers {
    message: Bag<Arc<dyn Fn(&DataMessage<'_>) + Send + Sync>>,
    sctp_send_buffer_full: Bag<Arc<dyn Fn() + Send + Sync>>,
    buffered_amount_low: Bag<Arc<dyn Fn(u32) + Send + Sync>>,
    data_producer_close: BagOnce<Box<dyn FnOnce() + Send>>,
    pause: Bag<Arc<dyn Fn() + Send + Sync>>,
    resume: Bag<Arc<dyn Fn() + Send + Sync>>,
    data_producer_pause: Bag<Arc<dyn Fn() + Send + Sync>>,
    data_producer_resume: Bag<Arc<dyn Fn() + Send + Sync>>,
    transport_close: BagOnce<Box<dyn FnOnce() + Send>>,
    close: BagOnce<Box<dyn FnOnce() + Send>>,
}

struct Inner {
    id: DataConsumerId,
    r#type: DataConsumerType,
    sctp_stream_parameters: Option<SctpStreamParameters>,
    label: String,
    protocol: String,
    data_producer_id: DataProducerId,
    direct: bool,
    paused: Arc<Mutex<bool>>,
    subchannels: Arc<Mutex<Vec<u16>>>,
    data_producer_paused: Arc<Mutex<bool>>,
    executor: Arc<Executor<'static>>,
    channel: Channel,
    handlers: Arc<Handlers>,
    app_data: AppData,
    transport: Arc<dyn TransportChildren>,
    weak_data_producer: WeakDataProducer,
    closed: Arc<AtomicBool>,
    // Drop subscription to data consumer-specific notifications when data consumer itself is
    // dropped
    _subscription_handlers: Mutex<Vec<Option<SubscriptionHandler>>>,
    _on_transport_close_handler: Mutex<HandlerId>,
}

impl Drop for Inner {
    fn drop(&mut self) {
        debug!("drop()");

        self.close(true);
    }
}

impl Inner {
    fn close(&self, close_request: bool) {
        self.close_with_event(close_request, || {});
    }

    /// Same as `close()`, but calls `emit_event` once it is closed and before the `close`
    /// handlers, so that the event that closes it sees it closed and comes first.
    fn close_with_event(&self, close_request: bool, emit_event: impl FnOnce()) {
        if !self.closed.swap(true, Ordering::SeqCst) {
            debug!("close()");

            emit_event();

            self.handlers.close.call_simple();

            if close_request && self.weak_data_producer.upgrade().is_some() {
                let pending_request = self
                    .channel
                    .send_request::<fbs::rtc::TransportCloseDataConsumerRequest, _, _>(
                        fbs::rtc::TransportCloseDataConsumerRequest::builder()
                            .data_consumer_id(self.id.to_string()),
                        self.transport.id(),
                    );

                self.executor
                    .spawn(async move {
                        match Channel::wait_for_response::<
                            fbs::rtc::TransportCloseDataConsumerRequest,
                        >(pending_request)
                        .await
                        {
                            Err(RequestError::ChannelClosed) => {
                                debug!(
                                    "data consumer closing failed on drop: Channel already closed"
                                );
                            }
                            Err(error) => {
                                error!("data consumer closing failed on drop: {}", error);
                            }
                            Ok(_) => {}
                        }
                    })
                    .detach();
            }
        }
    }
}

/// Data consumer created on transport other than
/// [`DirectTransport`](crate::direct_transport::DirectTransport).
#[derive(Clone)]
#[must_use = "Data consumer will be closed on drop, make sure to keep it around for as long as needed"]
pub struct RegularDataConsumer {
    inner: Arc<Inner>,
}

impl fmt::Debug for RegularDataConsumer {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("RegularDataConsumer")
            .field("id", &self.inner.id)
            .field("type", &self.inner.r#type)
            .field("sctp_stream_parameters", &self.inner.sctp_stream_parameters)
            .field("label", &self.inner.label)
            .field("protocol", &self.inner.protocol)
            .field("data_producer_id", &self.inner.data_producer_id)
            .field("paused", &self.inner.paused)
            .field("data_producer_paused", &self.inner.data_producer_paused)
            .field("subchannels", &self.inner.subchannels)
            .field("transport", &self.inner.transport)
            .field("closed", &self.inner.closed)
            .finish()
    }
}

impl From<RegularDataConsumer> for DataConsumer {
    fn from(data_consumer: RegularDataConsumer) -> Self {
        DataConsumer::Regular(data_consumer)
    }
}

/// Data consumer created on [`DirectTransport`](crate::direct_transport::DirectTransport).
#[derive(Clone)]
#[must_use = "Data consumer will be closed on drop, make sure to keep it around for as long as needed"]
pub struct DirectDataConsumer {
    inner: Arc<Inner>,
}

impl fmt::Debug for DirectDataConsumer {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("DirectDataConsumer")
            .field("id", &self.inner.id)
            .field("type", &self.inner.r#type)
            .field("sctp_stream_parameters", &self.inner.sctp_stream_parameters)
            .field("label", &self.inner.label)
            .field("protocol", &self.inner.protocol)
            .field("data_producer_id", &self.inner.data_producer_id)
            .field("paused", &self.inner.paused)
            .field("data_producer_paused", &self.inner.data_producer_paused)
            .field("subchannels", &self.inner.subchannels)
            .field("transport", &self.inner.transport)
            .field("closed", &self.inner.closed)
            .finish()
    }
}

impl From<DirectDataConsumer> for DataConsumer {
    fn from(data_consumer: DirectDataConsumer) -> Self {
        DataConsumer::Direct(data_consumer)
    }
}

/// A data consumer represents an endpoint capable of receiving data messages from a mediasoup
/// [`Router`](crate::router::Router).
///
/// A data consumer can use [SCTP](https://tools.ietf.org/html/rfc4960) (AKA
/// DataChannel) to receive those messages, or can directly receive them in the Rust application if
/// the data consumer was created on top of a
/// [`DirectTransport`](crate::direct_transport::DirectTransport).
#[derive(Clone)]
#[non_exhaustive]
#[must_use = "Data consumer will be closed on drop, make sure to keep it around for as long as needed"]
pub enum DataConsumer {
    /// Data consumer created on transport other than
    /// [`DirectTransport`](crate::direct_transport::DirectTransport).
    Regular(RegularDataConsumer),
    /// Data consumer created on [`DirectTransport`](crate::direct_transport::DirectTransport).
    Direct(DirectDataConsumer),
}

impl fmt::Debug for DataConsumer {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match &self {
            DataConsumer::Regular(data_consumer) => {
                f.debug_tuple("Regular").field(&data_consumer).finish()
            }
            DataConsumer::Direct(data_consumer) => {
                f.debug_tuple("Direct").field(&data_consumer).finish()
            }
        }
    }
}

impl DataConsumer {
    #[allow(clippy::too_many_arguments)]
    pub(crate) fn new(
        id: DataConsumerId,
        r#type: DataConsumerType,
        sctp_stream_parameters: Option<SctpStreamParameters>,
        label: String,
        protocol: String,
        paused: bool,
        data_producer: DataProducer,
        executor: Arc<Executor<'static>>,
        channel: Channel,
        data_producer_paused: bool,
        subchannels: Vec<u16>,
        app_data: AppData,
        transport: Arc<dyn TransportChildren>,
        direct: bool,
    ) -> Self {
        debug!("new()");

        let handlers = Arc::<Handlers>::default();
        let closed = Arc::new(AtomicBool::new(false));
        let paused = Arc::new(Mutex::new(paused));
        #[allow(clippy::mutex_atomic)]
        let data_producer_paused = Arc::new(Mutex::new(data_producer_paused));
        let subchannels = Arc::new(Mutex::new(subchannels));

        let inner_weak = Arc::<Mutex<Option<Weak<Inner>>>>::default();
        let subscription_handler = {
            let handlers = Arc::clone(&handlers);
            let closed = Arc::clone(&closed);
            let paused = Arc::clone(&paused);
            let data_producer_paused = Arc::clone(&data_producer_paused);
            let inner_weak = Arc::clone(&inner_weak);

            channel.subscribe_to_notifications(id.into(), move |notification| {
                let result = (|| -> Result<(), Box<dyn std::error::Error + Send + Sync>> {
                    match notification.body()? {
                        fbs::channel::ChannelNotificationBodyRef::DataConsumerDataProducerClose(
                            _,
                        ) => {
                            let maybe_inner = inner_weak.lock().as_ref().and_then(Weak::upgrade);

                            if let Some(inner) = maybe_inner {
                                if !closed.swap(true, Ordering::SeqCst) {
                                    debug!("close()");

                                    handlers.data_producer_close.call_simple();

                                    inner
                                        .executor
                                        .clone()
                                        .spawn(async move {
                                            // The `close` handlers and a potential drop of
                                            // `inner` must run out of this notification
                                            // callback, since the Channel holds a lock while it
                                            // runs and anything subscribed to it that they drop
                                            // would deadlock.
                                            inner.handlers.close.call_simple();
                                        })
                                        .detach();
                                }
                            }
                        }
                        fbs::channel::ChannelNotificationBodyRef::DataConsumerDataProducerPause(
                            _,
                        ) => {
                            let paused = {
                                let paused = paused.lock();
                                let mut data_producer_paused = data_producer_paused.lock();
                                *data_producer_paused = true;

                                *paused
                            };

                            handlers.data_producer_pause.call_simple();

                            if !paused {
                                handlers.pause.call_simple();
                            }
                        }
                        fbs::channel::ChannelNotificationBodyRef::DataConsumerDataProducerResume(
                            _,
                        ) => {
                            let paused = {
                                let paused = paused.lock();
                                let mut data_producer_paused = data_producer_paused.lock();
                                *data_producer_paused = false;

                                *paused
                            };

                            handlers.data_producer_resume.call_simple();

                            if !paused {
                                handlers.resume.call_simple();
                            }
                        }
                        fbs::channel::ChannelNotificationBodyRef::DataConsumerSctpSendBufferFull(
                            _,
                        ) => {
                            handlers.sctp_send_buffer_full.call_simple();
                        }
                        fbs::channel::ChannelNotificationBodyRef::DataConsumerMessage(body) => {
                            match DataMessage::new(body.ppid()?, Cow::Borrowed(body.data()?)) {
                                Ok(message) => {
                                    handlers.message.call(|callback| {
                                        callback(&message);
                                    });
                                }
                                Err(ppid) => {
                                    error!("Bad ppid {}", ppid);
                                }
                            }
                        }
                        fbs::channel::ChannelNotificationBodyRef::DataConsumerBufferedAmountLow(
                            body,
                        ) => {
                            let buffered_amount = body.buffered_amount()?;

                            handlers.buffered_amount_low.call(|callback| {
                                callback(buffered_amount);
                            });
                        }
                        _ => {
                            error!("ignoring unknown notification");
                        }
                    }

                    Ok(())
                })();

                if let Err(error) = result {
                    error!("failed to parse notification: {error}");
                }
            })
        };

        let on_transport_close_handler = transport.on_children_close({
            let inner_weak = Arc::clone(&inner_weak);

            Box::new(move || {
                let maybe_inner = inner_weak.lock().as_ref().and_then(Weak::upgrade);
                if let Some(inner) = maybe_inner {
                    inner.close_with_event(false, || inner.handlers.transport_close.call_simple());
                }
            })
        });
        let inner = Arc::new(Inner {
            id,
            r#type,
            sctp_stream_parameters,
            label,
            protocol,
            data_producer_id: data_producer.id(),
            paused,
            data_producer_paused,
            direct,
            executor,
            channel,
            handlers,
            subchannels,
            app_data,
            transport,
            weak_data_producer: data_producer.downgrade(),
            closed,
            _subscription_handlers: Mutex::new(vec![subscription_handler]),
            _on_transport_close_handler: Mutex::new(on_transport_close_handler),
        });

        inner_weak.lock().replace(Arc::downgrade(&inner));

        if direct {
            Self::Direct(DirectDataConsumer { inner })
        } else {
            Self::Regular(RegularDataConsumer { inner })
        }
    }

    /// Data consumer identifier.
    #[must_use]
    pub fn id(&self) -> DataConsumerId {
        self.inner().id
    }

    /// The associated data producer identifier.
    #[must_use]
    pub fn data_producer_id(&self) -> DataProducerId {
        self.inner().data_producer_id
    }

    /// The type of the data consumer.
    #[must_use]
    pub fn r#type(&self) -> DataConsumerType {
        self.inner().r#type
    }

    /// Whether the data consumer is paused. It does not take into account whether the
    /// associated data producer is paused.
    #[must_use]
    pub fn paused(&self) -> bool {
        *self.inner().paused.lock()
    }

    /// Whether the associated data producer is paused.
    #[must_use]
    pub fn data_producer_paused(&self) -> bool {
        *self.inner().data_producer_paused.lock()
    }

    /// The SCTP stream parameters (just if the data consumer type is `Sctp`).
    #[must_use]
    pub fn sctp_stream_parameters(&self) -> Option<SctpStreamParameters> {
        self.inner().sctp_stream_parameters
    }

    /// The data consumer label.
    #[must_use]
    pub fn label(&self) -> &String {
        &self.inner().label
    }

    /// The data consumer sub-protocol.
    #[must_use]
    pub fn protocol(&self) -> &String {
        &self.inner().protocol
    }

    /// The data consumer subchannels.
    #[must_use]
    pub fn subchannels(&self) -> Vec<u16> {
        self.inner().subchannels.lock().clone()
    }

    /// Custom application data.
    #[must_use]
    pub fn app_data(&self) -> &AppData {
        &self.inner().app_data
    }

    /// Whether the data consumer is closed.
    #[must_use]
    pub fn closed(&self) -> bool {
        self.inner().closed.load(Ordering::SeqCst)
    }

    /// Dump DataConsumer.
    #[doc(hidden)]
    pub async fn dump(&self) -> Result<DataConsumerDump, RequestError> {
        debug!("dump()");

        let response = self
            .inner()
            .channel
            .request(fbs::rtc::DataConsumerDumpRequest::builder(), self.id())
            .await?;

        fbs_conversions::data_consumer_dump_from_fbs(response.body()?)
            .map_err(RequestError::ResponseConversion)
    }

    /// Returns current statistics of the data consumer.
    ///
    /// Check the [RTC Statistics](https://mediasoup.org/documentation/v3/mediasoup/rtc-statistics/)
    /// section for more details (TypeScript-oriented, but concepts apply here as well).
    pub async fn get_stats(&self) -> Result<Vec<DataConsumerStats>, RequestError> {
        debug!("get_stats()");

        let response = self
            .inner()
            .channel
            .request(fbs::rtc::DataConsumerGetStatsRequest::builder(), self.id())
            .await?;

        Ok(fbs_conversions::stats_from_fbs(response.body()?)
            .map_err(RequestError::ResponseConversion)?
            .into_iter()
            .map(|stats| match stats {
                Stats::DataConsumer(stats) => stats,
                stats => panic!("Wrong stats from worker: {stats:?}"),
            })
            .collect())
    }

    /// Pauses the data consumer (no mossage is sent to the consuming endpoint).
    pub async fn pause(&self) -> Result<(), RequestError> {
        debug!("pause()");

        self.inner()
            .channel
            .request(fbs::rtc::DataConsumerPauseRequest::builder(), self.id())
            .await?;

        let was_paused = {
            let mut paused = self.inner().paused.lock();
            let was_paused = *paused || *self.inner().data_producer_paused.lock();
            *paused = true;

            was_paused
        };

        if !was_paused {
            self.inner().handlers.pause.call_simple();
        }

        Ok(())
    }

    /// Resumes the data consumer (messages are sent again to the consuming endpoint).
    pub async fn resume(&self) -> Result<(), RequestError> {
        debug!("resume()");

        self.inner()
            .channel
            .request(fbs::rtc::DataConsumerResumeRequest::builder(), self.id())
            .await?;

        let (was_paused, data_producer_paused) = {
            let mut paused = self.inner().paused.lock();
            let was_paused = *paused;
            *paused = false;

            (was_paused, *self.inner().data_producer_paused.lock())
        };

        if was_paused && !data_producer_paused {
            self.inner().handlers.resume.call_simple();
        }

        Ok(())
    }

    /// Sets subchannels to the worker DataConsumer.
    pub async fn set_subchannels(&self, subchannels: Vec<u16>) -> Result<(), RequestError> {
        let response = self
            .inner()
            .channel
            .request(
                fbs::rtc::DataConsumerSetSubchannelsRequest::builder()
                    .subchannels(subchannels.as_slice()),
                self.id(),
            )
            .await?;
        let subchannels = response
            .body()?
            .subchannels()
            .map_err(|error| RequestError::ResponseConversion(Box::new(error)))?
            .iter()
            .collect();

        *self.inner().subchannels.lock() = subchannels;

        Ok(())
    }

    /// Adds a subchannel to the worker DataConsumer.
    pub async fn add_subchannel(&self, subchannel: u16) -> Result<(), RequestError> {
        let response = self
            .inner()
            .channel
            .request(
                fbs::rtc::DataConsumerAddSubchannelRequest::builder().subchannel(subchannel),
                self.id(),
            )
            .await?;
        let subchannels = response
            .body()?
            .subchannels()
            .map_err(|error| RequestError::ResponseConversion(Box::new(error)))?
            .iter()
            .collect();

        *self.inner().subchannels.lock() = subchannels;

        Ok(())
    }

    /// Removes a subchannel to the worker DataConsumer.
    pub async fn remove_subchannel(&self, subchannel: u16) -> Result<(), RequestError> {
        let response = self
            .inner()
            .channel
            .request(
                fbs::rtc::DataConsumerRemoveSubchannelRequest::builder().subchannel(subchannel),
                self.id(),
            )
            .await?;
        let subchannels = response
            .body()?
            .subchannels()
            .map_err(|error| RequestError::ResponseConversion(Box::new(error)))?
            .iter()
            .collect();

        *self.inner().subchannels.lock() = subchannels;

        Ok(())
    }

    /// Callback is called when a message has been received from the corresponding data producer.
    ///
    /// # Notes on usage
    /// Just available in direct transports, this is, those created via
    /// [`Router::create_direct_transport`](crate::router::Router::create_direct_transport).
    pub fn on_message<F: Fn(&DataMessage<'_>) + Send + Sync + 'static>(
        &self,
        callback: F,
    ) -> HandlerId {
        self.inner().handlers.message.add(Arc::new(callback))
    }

    /// Callback is called when a message could not be sent because the SCTP send buffer was full.
    pub fn on_sctp_send_buffer_full<F: Fn() + Send + Sync + 'static>(
        &self,
        callback: F,
    ) -> HandlerId {
        self.inner()
            .handlers
            .sctp_send_buffer_full
            .add(Arc::new(callback))
    }

    /// Emitted when the underlying SCTP association buffered bytes drop down to the value set with
    /// [`RegularDataConsumer::set_buffered_amount_low_threshold`].
    ///
    /// It is also emitted after [`DataConsumer::on_sctp_send_buffer_full`] once the SCTP send
    /// buffer has room again, even if the buffered bytes of this consumer were already at or
    /// below that value.
    ///
    /// # Notes on usage
    /// Only applicable for consumers of type `Sctp`.
    pub fn on_buffered_amount_low<F: Fn(u32) + Send + Sync + 'static>(
        &self,
        callback: F,
    ) -> HandlerId {
        self.inner()
            .handlers
            .buffered_amount_low
            .add(Arc::new(callback))
    }

    /// Callback is called when the associated data producer is closed for whatever reason. The data
    /// consumer itself is also closed.
    pub fn on_data_producer_close<F: FnOnce() + Send + 'static>(&self, callback: F) -> HandlerId {
        self.inner()
            .handlers
            .data_producer_close
            .add(Box::new(callback))
    }

    /// Callback is called when the data consumer or its associated data producer is
    /// paused and, as result, the data consumer becomes paused.
    pub fn on_pause<F: Fn() + Send + Sync + 'static>(&self, callback: F) -> HandlerId {
        self.inner().handlers.pause.add(Arc::new(callback))
    }

    /// Callback is called when the data consumer or its associated data producer is
    /// resumed and, as result, the data consumer is no longer paused.
    pub fn on_resume<F: Fn() + Send + Sync + 'static>(&self, callback: F) -> HandlerId {
        self.inner().handlers.resume.add(Arc::new(callback))
    }

    /// Callback is called when the associated data producer is paused.
    pub fn on_data_producer_pause<F: Fn() + Send + Sync + 'static>(
        &self,
        callback: F,
    ) -> HandlerId {
        self.inner()
            .handlers
            .data_producer_pause
            .add(Arc::new(callback))
    }

    /// Callback is called when the associated data producer is resumed.
    pub fn on_data_producer_resume<F: Fn() + Send + Sync + 'static>(
        &self,
        callback: F,
    ) -> HandlerId {
        self.inner()
            .handlers
            .data_producer_resume
            .add(Arc::new(callback))
    }

    /// Callback is called when the transport this data consumer belongs to is closed for whatever
    /// reason. The data consumer itself is also closed.
    pub fn on_transport_close<F: FnOnce() + Send + 'static>(&self, callback: F) -> HandlerId {
        self.inner()
            .handlers
            .transport_close
            .add(Box::new(callback))
    }

    /// Callback is called when the data consumer is closed for whatever reason.
    ///
    /// NOTE: Callback will be called in place if data consumer is already closed.
    pub fn on_close<F: FnOnce() + Send + 'static>(&self, callback: F) -> HandlerId {
        let handler_id = self.inner().handlers.close.add(Box::new(callback));
        if self.inner().closed.load(Ordering::Relaxed) {
            self.inner().handlers.close.call_simple();
        }
        handler_id
    }

    /// Downgrade `DataConsumer` to [`WeakDataConsumer`] instance.
    #[must_use]
    pub fn downgrade(&self) -> WeakDataConsumer {
        WeakDataConsumer {
            inner: Arc::downgrade(self.inner()),
        }
    }

    /// Closes the DataConsumer.
    pub(crate) fn close(&self) {
        self.inner().close(true);
    }

    fn inner(&self) -> &Arc<Inner> {
        match self {
            DataConsumer::Regular(data_consumer) => &data_consumer.inner,
            DataConsumer::Direct(data_consumer) => &data_consumer.inner,
        }
    }
}

impl RegularDataConsumer {
    /// Sends a message to the consuming endpoint over the SCTP association.
    ///
    /// Only available on data consumers created on a transport other than
    /// [`DirectTransport`](crate::direct_transport::DirectTransport) (i.e. of type
    /// [`DataConsumerType::Sctp`]), since the worker rejects this request for data consumers of
    /// type [`DataConsumerType::Direct`].
    ///
    /// Returns the current buffered amount size (in bytes) after sending/queuing the message.
    pub async fn send(&self, message: DataMessage<'_>) -> Result<u32, RequestError> {
        let (ppid, payload) = message.into_ppid_and_payload();
        let response = self
            .inner
            .channel
            .request(
                fbs::rtc::DataConsumerSendRequest::builder()
                    .ppid(ppid)
                    .data(payload.as_ref()),
                self.inner.id,
            )
            .await?;

        response
            .body()?
            .buffered_amount()
            .map_err(|error| RequestError::ResponseConversion(Box::new(error)))
    }

    /// Returns the number of bytes of data currently buffered to be sent over the underlying SCTP
    /// association.
    ///
    /// Only available on data consumers of type [`DataConsumerType::Sctp`], since the worker
    /// rejects this request for data consumers of type [`DataConsumerType::Direct`].
    ///
    /// # Notes on usage
    /// The underlying SCTP association uses a common send buffer for all data consumers, hence the
    /// value given by this method indicates the data buffered for all data consumers in the
    /// transport.
    pub async fn get_buffered_amount(&self) -> Result<u32, RequestError> {
        debug!("get_buffered_amount()");

        let response = self
            .inner
            .channel
            .request(
                fbs::rtc::DataConsumerGetBufferedAmountRequest::builder(),
                self.inner.id,
            )
            .await?;

        response
            .body()?
            .buffered_amount()
            .map_err(|error| RequestError::ResponseConversion(Box::new(error)))
    }

    /// Whenever the underlying SCTP association buffered bytes drop to this value,
    /// `on_buffered_amount_low` callback is called.
    ///
    /// Only available on data consumers of type [`DataConsumerType::Sctp`], since the worker
    /// rejects this request for data consumers of type [`DataConsumerType::Direct`].
    ///
    /// It must be lower than the `sctp_per_stream_send_queue_limit` of the transport, otherwise
    /// the request fails.
    pub async fn set_buffered_amount_low_threshold(
        &self,
        threshold: u32,
    ) -> Result<(), RequestError> {
        debug!(
            "set_buffered_amount_low_threshold() [threshold:{}]",
            threshold
        );

        self.inner
            .channel
            .request(
                fbs::rtc::DataConsumerSetBufferedAmountLowThresholdRequest::builder()
                    .threshold(threshold),
                self.inner.id,
            )
            .await?;

        Ok(())
    }
}

/// [`WeakDataConsumer`] doesn't own data consumer instance on mediasoup-worker and will not prevent
/// one from being destroyed once last instance of regular [`DataConsumer`] is dropped.
///
/// [`WeakDataConsumer`] vs [`DataConsumer`] is similar to [`Weak`] vs [`Arc`].
#[derive(Clone)]
pub struct WeakDataConsumer {
    inner: Weak<Inner>,
}

impl fmt::Debug for WeakDataConsumer {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("WeakDataConsumer").finish()
    }
}

impl WeakDataConsumer {
    /// Attempts to upgrade `WeakDataConsumer` to [`DataConsumer`] if last instance of one wasn't
    /// dropped yet.
    #[must_use]
    pub fn upgrade(&self) -> Option<DataConsumer> {
        let inner = self.inner.upgrade()?;

        let data_consumer = if inner.direct {
            DataConsumer::Direct(DirectDataConsumer { inner })
        } else {
            DataConsumer::Regular(RegularDataConsumer { inner })
        };

        Some(data_consumer)
    }
}
