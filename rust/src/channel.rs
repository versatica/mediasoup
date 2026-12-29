//! Channel between Rust and the worker.

mod ffi;
#[cfg(test)]
mod tests;

use async_executor::Executor;
use atomic_take::AtomicTake;
use ffi::{prepare_channel_read_fn, prepare_channel_write_fn};
pub(crate) use ffi::{PreparedChannelRead, PreparedChannelWrite};
use hash_hasher::HashedMap;
use log::{debug, error, warn};
use lru::LruCache;
use mediasoup_sys::fbs;
use mediasoup_sys::UvAsyncT;
use mediasoup_types::{NotificationError, RequestError, WorkerId};
use nohash_hasher::IntMap;
use parking_lot::Mutex;
use planus::{Builder, Offset, ReadAsRoot, UnionOffset, WriteAsOffset};
use std::cell::RefCell;
use std::collections::VecDeque;
use std::error::Error;
use std::fmt::Display;
use std::marker::PhantomData;
use std::num::NonZeroUsize;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Weak};
use uuid::Uuid;

thread_local! {
    /// Builder reused by all the messages sent from a thread, so it doesn't have to grow (which
    /// copies what was already written) with each message.
    static MESSAGE_BUILDER: RefCell<Builder> = RefCell::new(Builder::new());
}

/// Serialize a message for the worker with the builder of the current thread.
fn serialize_message(
    write_message: impl Fn(&mut Builder) -> Offset<fbs::channel::ChannelSocketMessage>,
) -> Vec<u8> {
    let serialize = |builder: &mut Builder| {
        // Always start with a clean builder, no matter how the previous message ended.
        builder.clear();

        let message = write_message(builder);

        builder.finish(message, None).to_vec()
    };

    MESSAGE_BUILDER
        .try_with(|builder| serialize(&mut builder.borrow_mut()))
        // Entities send their close request when dropped, which may happen while the thread is
        // being terminated and its builder is already gone.
        .unwrap_or_else(|_| serialize(&mut Builder::new()))
}

/// A request to the worker, implemented on its FBS request table.
pub(crate) trait ChannelRequest: Sized {
    /// Name of the request body, for logs.
    const METHOD: &'static str;

    /// Response to the request, read from the buffer of the response without copying it.
    type Response<'a>;

    /// Write the request into the builder as the body of a channel request. The request is given
    /// as anything that writes the table, usually its planus builder, which serializes its fields
    /// straight into the builder without any intermediate allocation.
    fn write_body(
        builder: &mut Builder,
        request: &impl WriteAsOffset<Self>,
    ) -> UnionOffset<fbs::channel::ChannelRequestBody>;

    /// Extract the response from the body of a channel request response.
    fn response_from_body<'a>(
        body: Option<fbs::channel::ChannelRequestResponseBodyRef<'a>>,
    ) -> Result<Self::Response<'a>, Box<dyn Error + Send + Sync>>;
}

/// A notification to the worker, implemented on its FBS notification table.
pub(crate) trait ChannelNotification: Sized {
    /// Name of the notification body, for logs.
    const EVENT: &'static str;

    /// Write the notification into the builder as the body of a channel notification. The
    /// notification is given as anything that writes the table, usually its planus builder.
    fn write_body(
        builder: &mut Builder,
        notification: &impl WriteAsOffset<Self>,
    ) -> UnionOffset<fbs::channel::ChannelNotificationBody>;
}

/// Response to a request, holding the buffer it was received in.
pub(crate) struct ChannelRequestResponse<R: ChannelRequest> {
    /// Received message, `None` if the response has no body.
    bytes: Option<Vec<u8>>,
    request: PhantomData<fn() -> R>,
}

impl<R: ChannelRequest> ChannelRequestResponse<R> {
    /// Body of the response, read from its buffer.
    pub(crate) fn body(&self) -> Result<R::Response<'_>, RequestError> {
        let body = match &self.bytes {
            Some(bytes) => {
                let Ok(fbs::channel::ChannelSocketMessageBodyRef::ChannelRequestResponse(response)) =
                    fbs::channel::ChannelSocketMessageRef::read_as_root(bytes)
                        .and_then(|message| message.data())
                else {
                    panic!("Wrong response stored");
                };

                response
                    .body()
                    .map_err(|error| RequestError::ResponseConversion(Box::new(error)))?
            }
            None => None,
        };

        R::response_from_body(body).map_err(RequestError::ResponseConversion)
    }
}

type NotificationCallback =
    Arc<dyn Fn(fbs::channel::ChannelNotificationRef<'_>) + Send + Sync + 'static>;

struct EventHandlersList<F> {
    index: usize,
    callbacks: IntMap<usize, F>,
}

impl<F> Default for EventHandlersList<F> {
    fn default() -> Self {
        Self {
            index: 0,
            callbacks: IntMap::default(),
        }
    }
}

#[derive(Clone)]
struct EventHandlers<F> {
    handlers: Arc<Mutex<HashedMap<SubscriptionTarget, EventHandlersList<F>>>>,
}

impl<F: Sized + Send + Sync + 'static> EventHandlers<F> {
    fn new() -> Self {
        let handlers = Arc::<Mutex<HashedMap<SubscriptionTarget, EventHandlersList<F>>>>::default();
        Self { handlers }
    }

    fn add(&self, target_id: SubscriptionTarget, callback: F) -> SubscriptionHandler {
        let index;
        {
            let mut event_handlers = self.handlers.lock();
            let list = event_handlers.entry(target_id.clone()).or_default();
            index = list.index;
            list.index += 1;
            list.callbacks.insert(index, callback);
            drop(event_handlers);
        }

        SubscriptionHandler::new({
            let event_handlers_weak = Arc::downgrade(&self.handlers);

            Box::new(move || {
                if let Some(event_handlers) = event_handlers_weak.upgrade() {
                    // We store removed handler here in order to drop after `event_handlers` lock is
                    // released, otherwise handler will be dropped on removal from callbacks
                    // immediately and if it happens to hold another entity that held subscription
                    // handler, we may arrive here again trying to acquire lock that we didn't
                    // release yet. By dropping callback only when lock is released we avoid
                    // deadlocking.
                    let removed_handler;
                    {
                        let mut handlers = event_handlers.lock();
                        let is_empty = {
                            let list = handlers.get_mut(&target_id).unwrap();
                            removed_handler = list.callbacks.remove(&index);
                            list.callbacks.is_empty()
                        };
                        if is_empty {
                            handlers.remove(&target_id);
                        }
                    }
                    drop(removed_handler);
                }
            })
        })
    }

    fn downgrade(&self) -> WeakEventHandlers<F> {
        WeakEventHandlers {
            handlers: Arc::downgrade(&self.handlers),
        }
    }
}

impl EventHandlers<NotificationCallback> {
    fn call_callbacks_with_single_value(
        &self,
        target_id: &SubscriptionTarget,
        value: fbs::channel::ChannelNotificationRef<'_>,
    ) {
        // The callbacks are called with the lock released, so that a callback can drop the last
        // reference to anything subscribed to the Channel (removing its subscription takes this
        // lock) without deadlocking. The first one is kept apart so that no `Vec` is allocated in
        // the usual case of a single callback.
        let (first_callback, other_callbacks) = {
            let handlers = self.handlers.lock();

            match handlers.get(target_id) {
                Some(list) => {
                    let mut callbacks = list.callbacks.values();
                    let first_callback = callbacks.next().cloned();
                    let other_callbacks = callbacks.cloned().collect::<Vec<_>>();

                    (first_callback, other_callbacks)
                }
                None => (None, Vec::new()),
            }
        };

        if let Some(first_callback) = first_callback {
            first_callback(value);
        }

        for callback in other_callbacks {
            callback(value);
        }
    }
}

#[derive(Clone)]
struct WeakEventHandlers<F> {
    handlers: Weak<Mutex<HashedMap<SubscriptionTarget, EventHandlersList<F>>>>,
}

impl<F> WeakEventHandlers<F> {
    fn upgrade(&self) -> Option<EventHandlers<F>> {
        self.handlers
            .upgrade()
            .map(|handlers| EventHandlers { handlers })
    }
}

#[derive(Debug, Clone, Eq, PartialEq, Hash)]
pub(crate) enum SubscriptionTarget {
    Uuid(Uuid),
    String(String),
}

macro_rules! impl_subscription_target_from_id {
    ($($id:ty),+ $(,)?) => {
        $(
            impl From<$id> for SubscriptionTarget {
                fn from(id: $id) -> Self {
                    Self::Uuid(id.into())
                }
            }
        )+
    };
}

impl_subscription_target_from_id!(
    mediasoup_types::WorkerId,
    mediasoup_types::RouterId,
    mediasoup_types::WebRtcServerId,
    mediasoup_types::TransportId,
    mediasoup_types::RtpObserverId,
    mediasoup_types::ProducerId,
    mediasoup_types::ConsumerId,
    mediasoup_types::DataProducerId,
    mediasoup_types::DataConsumerId,
);

/// Subscription handler, will remove corresponding subscription when dropped
pub(crate) struct SubscriptionHandler {
    remove_callback: Option<Box<dyn FnOnce() + Send + Sync>>,
}

impl SubscriptionHandler {
    fn new(remove_callback: Box<dyn FnOnce() + Send + Sync>) -> Self {
        Self {
            remove_callback: Some(remove_callback),
        }
    }
}

impl Drop for SubscriptionHandler {
    fn drop(&mut self) {
        let remove_callback = self.remove_callback.take().unwrap();
        remove_callback();
    }
}

type ResponseResult = Result<Option<Vec<u8>>, RequestError>;

/// Keeps the notifications for a target while the target is being created, and delivers them
/// when dropped, so that none is lost because it arrived before the target subscribed to them.
pub(crate) struct BufferMessagesGuard {
    target_id: SubscriptionTarget,
    buffered_notifications_for: Arc<Mutex<HashedMap<SubscriptionTarget, Vec<Vec<u8>>>>>,
    event_handlers_weak: WeakEventHandlers<NotificationCallback>,
}

impl Drop for BufferMessagesGuard {
    fn drop(&mut self) {
        let mut buffered_notifications_for = self.buffered_notifications_for.lock();

        let Some(notifications) = buffered_notifications_for.remove(&self.target_id) else {
            return;
        };
        let Some(event_handlers) = self.event_handlers_weak.upgrade() else {
            return;
        };

        for bytes in notifications {
            let Ok(fbs::channel::ChannelSocketMessageBodyRef::ChannelNotification(notification)) =
                fbs::channel::ChannelSocketMessageRef::read_as_root(&bytes)
                    .and_then(|message| message.data())
            else {
                panic!("Wrong notification stored");
            };

            event_handlers.call_callbacks_with_single_value(&self.target_id, notification);
        }
    }
}

/// Removes a pending request unless its response arrives.
struct RequestDropGuard {
    id: u32,
    message: Arc<AtomicTake<Vec<u8>>>,
    sents_weak: Weak<Mutex<Sents>>,
    removed: bool,
}

impl Drop for RequestDropGuard {
    fn drop(&mut self) {
        if self.removed {
            return;
        }

        self.message.take();

        if let Some(sents) = self.sents_weak.upgrade() {
            sents.lock().handlers.remove(&self.id);
        }
    }
}

impl RequestDropGuard {
    fn remove(mut self) {
        self.removed = true;
    }
}

/// Request already written into the channel, waiting for its response.
pub(crate) struct PendingRequest {
    id: u32,
    result_receiver: async_oneshot::Receiver<ResponseResult>,
    drop_guard: RequestDropGuard,
}

#[derive(Default)]
struct Sents {
    next_id: u32,
    handlers: HashedMap<u32, async_oneshot::Sender<ResponseResult>>,
}

struct OutgoingMessageBuffer {
    handle: Option<UvAsyncT>,
    messages: VecDeque<Arc<AtomicTake<Vec<u8>>>>,
}

struct Inner {
    outgoing_message_buffer: Arc<Mutex<OutgoingMessageBuffer>>,
    sents_weak: Weak<Mutex<Sents>>,
    buffered_notifications_for: Arc<Mutex<HashedMap<SubscriptionTarget, Vec<Vec<u8>>>>>,
    event_handlers_weak: WeakEventHandlers<NotificationCallback>,
    log_receiver: async_channel::Receiver<String>,
    worker_closed: Arc<AtomicBool>,
}

impl Drop for Inner {
    fn drop(&mut self) {
        // Ends the task that processes the logs.
        self.log_receiver.close();
    }
}

#[derive(Clone)]
pub(crate) struct Channel {
    inner: Arc<Inner>,
}

impl Channel {
    pub(crate) fn new(
        executor: &Executor<'static>,
        worker_id: WorkerId,
        worker_closed: Arc<AtomicBool>,
    ) -> (Self, PreparedChannelRead, PreparedChannelWrite) {
        let outgoing_message_buffer = Arc::new(Mutex::new(OutgoingMessageBuffer {
            handle: None,
            messages: VecDeque::with_capacity(10),
        }));
        let sents = Arc::<Mutex<Sents>>::default();
        let sents_weak = Arc::downgrade(&sents);
        let buffered_notifications_for =
            Arc::<Mutex<HashedMap<SubscriptionTarget, Vec<Vec<u8>>>>>::default();
        let event_handlers = EventHandlers::new();
        let event_handlers_weak = event_handlers.downgrade();
        // Logs are processed in the executor, so the thread of the worker does not wait for them
        // to be written.
        let (log_sender, log_receiver) = async_channel::unbounded::<String>();

        executor
            .spawn({
                let log_receiver = log_receiver.clone();
                let worker_closed = Arc::clone(&worker_closed);

                async move {
                    while let Ok(log) = log_receiver.recv().await {
                        Self::process_log(worker_id, &worker_closed, &log);
                    }
                }
            })
            .detach();

        let prepared_channel_read = prepare_channel_read_fn({
            let outgoing_message_buffer = Arc::clone(&outgoing_message_buffer);

            move |handle| {
                let mut outgoing_message_buffer = outgoing_message_buffer.lock();

                if outgoing_message_buffer.handle.is_none() {
                    outgoing_message_buffer.handle.replace(handle);
                }

                while let Some(maybe_message) = outgoing_message_buffer.messages.pop_front() {
                    // The request may have been cancelled already.
                    if let Some(message) = maybe_message.take() {
                        return Some(message);
                    }
                }

                None
            }
        });

        let prepared_channel_write = prepare_channel_write_fn({
            let buffered_notifications_for = Arc::clone(&buffered_notifications_for);
            // Targets known not to buffer notifications, to avoid locking for them.
            let mut non_buffered_notifications = LruCache::<SubscriptionTarget, ()>::new(
                NonZeroUsize::new(1000).expect("Not zero; qed"),
            );

            move |bytes| {
                // Remove the 4 bytes prefix with the size of the message.
                let payload = &bytes[4..];

                let message = match fbs::channel::ChannelSocketMessageRef::read_as_root(payload)
                    .and_then(|message| message.data())
                {
                    Ok(message) => message,
                    Err(error) => {
                        error!("received invalid message from the worker: {error}");

                        return;
                    }
                };

                match message {
                    fbs::channel::ChannelSocketMessageBodyRef::ChannelRequestResponse(response) => {
                        Self::process_response(&sents, payload, response);
                    }
                    fbs::channel::ChannelSocketMessageBodyRef::ChannelNotification(
                        notification,
                    ) => {
                        Self::process_notification(
                            &buffered_notifications_for,
                            &mut non_buffered_notifications,
                            &event_handlers,
                            payload,
                            notification,
                        );
                    }
                    fbs::channel::ChannelSocketMessageBodyRef::ChannelSocketLog(log) => {
                        match log.data() {
                            Ok(data) => {
                                let _ = log_sender.try_send(data.to_string());
                            }
                            Err(error) => {
                                error!("received invalid log from the worker: {error}");
                            }
                        }
                    }
                    fbs::channel::ChannelSocketMessageBodyRef::ChannelRequest(_) => {
                        warn!(
                            "worker[id:{worker_id}] unexpected data: {}",
                            String::from_utf8_lossy(payload)
                        );
                    }
                }
            }
        });

        let inner = Arc::new(Inner {
            outgoing_message_buffer,
            sents_weak,
            buffered_notifications_for,
            event_handlers_weak,
            log_receiver,
            worker_closed,
        });

        (
            Self { inner },
            prepared_channel_read,
            prepared_channel_write,
        )
    }

    /// Enable buffering of notifications for a target while the target itself is being created.
    /// This avoids missing notifications due to race conditions.
    pub(crate) fn buffer_messages_for(&self, target_id: SubscriptionTarget) -> BufferMessagesGuard {
        let buffered_notifications_for = Arc::clone(&self.inner.buffered_notifications_for);
        let event_handlers_weak = self.inner.event_handlers_weak.clone();

        buffered_notifications_for
            .lock()
            .entry(target_id.clone())
            .or_default();

        BufferMessagesGuard {
            target_id,
            buffered_notifications_for,
            event_handlers_weak,
        }
    }

    pub(crate) fn notify<N, W, H>(
        &self,
        notification: W,
        handler_id: H,
    ) -> Result<(), NotificationError>
    where
        N: ChannelNotification,
        W: WriteAsOffset<N>,
        H: Display,
    {
        debug!("notify() [event:{}]", N::EVENT);

        let buffer = Arc::new(AtomicTake::new(serialize_message(|builder| {
            let body = N::write_body(builder, &notification);
            let channel_notification =
                fbs::channel::ChannelNotification::create(builder, handler_id.to_string(), body);
            let message_body = fbs::channel::ChannelSocketMessageBody::create_channel_notification(
                builder,
                channel_notification,
            );

            fbs::channel::ChannelSocketMessage::create(builder, message_body)
        })));

        let mut outgoing_message_buffer = self.inner.outgoing_message_buffer.lock();

        outgoing_message_buffer
            .messages
            .push_back(Arc::clone(&buffer));

        if let Some(handle) = outgoing_message_buffer.handle {
            // Once the worker is closed only the notification that closes it goes through.
            if self.inner.worker_closed.load(Ordering::Acquire) && N::EVENT != "WorkerClose" {
                return Err(NotificationError::ChannelClosed);
            }

            // Tell the worker that there is something to read.
            let ret = unsafe { mediasoup_sys::uv_async_send(handle) };

            if ret != 0 {
                error!(
                    "notify() | uv_async_send() failed [event:{}, code:{ret}]",
                    N::EVENT
                );

                return Err(NotificationError::ChannelClosed);
            }
        }

        Ok(())
    }

    pub(crate) async fn request<R, W, H>(
        &self,
        request: W,
        handler_id: H,
    ) -> Result<ChannelRequestResponse<R>, RequestError>
    where
        R: ChannelRequest,
        W: WriteAsOffset<R>,
        H: Display,
    {
        let pending_request = self.send_request(request, handler_id);

        Self::wait_for_response::<R>(pending_request).await
    }

    pub(crate) fn send_request<R, W, H>(
        &self,
        request: W,
        handler_id: H,
    ) -> Result<PendingRequest, RequestError>
    where
        R: ChannelRequest,
        W: WriteAsOffset<R>,
        H: Display,
    {
        debug!("request() [method:{}]", R::METHOD);

        let Some(sents) = self.inner.sents_weak.upgrade() else {
            return Err(RequestError::ChannelClosed);
        };
        let (result_sender, result_receiver) = async_oneshot::oneshot();

        let id = {
            let mut sents = sents.lock();

            sents.next_id = if sents.next_id < u32::MAX {
                sents.next_id + 1
            } else {
                1
            };

            let id = sents.next_id;

            sents.handlers.insert(id, result_sender);

            id
        };

        drop(sents);

        let buffer = Arc::new(AtomicTake::new(serialize_message(|builder| {
            let body = R::write_body(builder, &request);
            let channel_request =
                fbs::channel::ChannelRequest::create(builder, id, handler_id.to_string(), body);
            let message_body = fbs::channel::ChannelSocketMessageBody::create_channel_request(
                builder,
                channel_request,
            );

            fbs::channel::ChannelSocketMessage::create(builder, message_body)
        })));
        // Removes the request from `Sents` and from the outgoing messages if this function fails or
        // the response is not awaited until it arrives.
        let drop_guard = RequestDropGuard {
            id,
            message: Arc::clone(&buffer),
            sents_weak: self.inner.sents_weak.clone(),
            removed: false,
        };

        {
            let mut outgoing_message_buffer = self.inner.outgoing_message_buffer.lock();

            outgoing_message_buffer.messages.push_back(buffer);

            if let Some(handle) = outgoing_message_buffer.handle {
                if self.inner.worker_closed.load(Ordering::Acquire) {
                    return Err(RequestError::ChannelClosed);
                }

                // Tell the worker that there is something to read.
                let ret = unsafe { mediasoup_sys::uv_async_send(handle) };

                if ret != 0 {
                    error!(
                        "request() | uv_async_send() failed [method:{}, code:{ret}]",
                        R::METHOD
                    );

                    return Err(RequestError::ChannelClosed);
                }
            }
        }

        Ok(PendingRequest {
            id,
            result_receiver,
            drop_guard,
        })
    }

    pub(crate) async fn wait_for_response<R>(
        pending_request: Result<PendingRequest, RequestError>,
    ) -> Result<ChannelRequestResponse<R>, RequestError>
    where
        R: ChannelRequest,
    {
        let PendingRequest {
            id,
            result_receiver,
            drop_guard,
        } = pending_request?;
        let result = result_receiver.await;

        drop_guard.remove();

        match result {
            Ok(Ok(bytes)) => {
                debug!("request succeeded [method:{}, id:{id}]", R::METHOD);

                Ok(ChannelRequestResponse {
                    bytes,
                    request: PhantomData,
                })
            }
            Ok(Err(error)) => {
                warn!("request failed [method:{}, id:{id}]: {error}", R::METHOD);

                Err(error)
            }
            // Pending request aborted because the channel was closed.
            Err(_closed) => Err(RequestError::ChannelClosed),
        }
    }

    pub(crate) fn subscribe_to_notifications<F>(
        &self,
        target_id: SubscriptionTarget,
        callback: F,
    ) -> Option<SubscriptionHandler>
    where
        F: Fn(fbs::channel::ChannelNotificationRef<'_>) + Send + Sync + 'static,
    {
        self.inner
            .event_handlers_weak
            .upgrade()
            .map(|event_handlers| event_handlers.add(target_id, Arc::new(callback)))
    }

    fn process_response(
        sents: &Mutex<Sents>,
        payload: &[u8],
        response: fbs::channel::ChannelRequestResponseRef<'_>,
    ) {
        let Ok(id) = response.id() else {
            error!("received invalid response from the worker");

            return;
        };

        let Some(mut sender) = sents.lock().handlers.remove(&id) else {
            error!("received response does not match any sent request [id:{id}]");

            return;
        };

        let result = match response.error() {
            // The message is only kept if the response has a body.
            Ok(None) => match response.body() {
                Ok(Some(_)) => Ok(Some(Vec::from(payload))),
                Ok(None) => Ok(None),
                Err(error) => Err(RequestError::ResponseConversion(Box::new(error))),
            },
            Ok(Some(error)) => {
                let reason = error.reason().unwrap_or_default().to_string();

                match error.type_() {
                    Ok(fbs::channel::ChannelRequestErrorType::TypeError) => {
                        Err(RequestError::TypeError { reason })
                    }
                    Ok(fbs::channel::ChannelRequestErrorType::NotFoundError) => {
                        Err(RequestError::NotFound { reason })
                    }
                    _ => Err(RequestError::Response { reason }),
                }
            }
            Err(error) => Err(RequestError::ResponseConversion(Box::new(error))),
        };

        let _ = sender.send(result);
    }

    fn process_notification(
        buffered_notifications_for: &Mutex<HashedMap<SubscriptionTarget, Vec<Vec<u8>>>>,
        non_buffered_notifications: &mut LruCache<SubscriptionTarget, ()>,
        event_handlers: &EventHandlers<NotificationCallback>,
        payload: &[u8],
        notification: fbs::channel::ChannelNotificationRef<'_>,
    ) {
        let Ok(handler_id) = notification.handler_id() else {
            error!("received invalid notification from the worker");

            return;
        };

        // The handler id is either the PID of the process or a UUID.
        let target_id = match Uuid::parse_str(handler_id) {
            Ok(uuid) => SubscriptionTarget::Uuid(uuid),
            Err(_) => SubscriptionTarget::String(handler_id.to_string()),
        };

        if !non_buffered_notifications.contains(&target_id) {
            let mut buffered_notifications_for = buffered_notifications_for.lock();

            // Keep the notification if its target is still being created.
            if let Some(list) = buffered_notifications_for.get_mut(&target_id) {
                list.push(Vec::from(payload));

                return;
            }

            non_buffered_notifications.put(target_id.clone(), ());
        }

        event_handlers.call_callbacks_with_single_value(&target_id, notification);
    }

    fn process_log(worker_id: WorkerId, worker_closed: &AtomicBool, log: &str) {
        let Some(kind) = log.chars().next() else {
            return;
        };
        let text = &log[kind.len_utf8()..];

        match kind {
            // A debug log.
            'D' => debug!("[id:{worker_id}] {text}"),
            // A warn log.
            'W' => warn!("[id:{worker_id}] {text}"),
            // An error log.
            'E' => {
                if !worker_closed.load(Ordering::SeqCst) {
                    error!("[id:{worker_id}] {text}");
                }
            }
            // A dump log.
            'X' => eprintln!("{text}"),
            _ => {}
        }
    }
}

macro_rules! channel_request {
    // Request whose response has no body.
    ($method:ident: $request:ty => $create:ident) => {
        impl ChannelRequest for $request {
            const METHOD: &'static str = stringify!($method);

            type Response<'a> = ();

            fn write_body(
                builder: &mut Builder,
                request: &impl WriteAsOffset<Self>,
            ) -> UnionOffset<fbs::channel::ChannelRequestBody> {
                fbs::channel::ChannelRequestBody::$create(builder, request)
            }

            fn response_from_body<'a>(
                _body: Option<fbs::channel::ChannelRequestResponseBodyRef<'a>>,
            ) -> Result<Self::Response<'a>, Box<dyn Error + Send + Sync>> {
                Ok(())
            }
        }
    };
    // Request whose response body depends on the target, so the caller extracts it.
    ($method:ident: $request:ty => $create:ident, *) => {
        impl ChannelRequest for $request {
            const METHOD: &'static str = stringify!($method);

            type Response<'a> = fbs::channel::ChannelRequestResponseBodyRef<'a>;

            fn write_body(
                builder: &mut Builder,
                request: &impl WriteAsOffset<Self>,
            ) -> UnionOffset<fbs::channel::ChannelRequestBody> {
                fbs::channel::ChannelRequestBody::$create(builder, request)
            }

            fn response_from_body<'a>(
                body: Option<fbs::channel::ChannelRequestResponseBodyRef<'a>>,
            ) -> Result<Self::Response<'a>, Box<dyn Error + Send + Sync>> {
                let Some(body) = body else {
                    panic!("Wrong message from worker [method:{}]: no body", Self::METHOD);
                };

                Ok(body)
            }
        }
    };
    // Request with a single kind of response body.
    (
        $method:ident: $request:ty => $create:ident,
        $($response:ident)::+ => $response_body:ident
    ) => {
        impl ChannelRequest for $request {
            const METHOD: &'static str = stringify!($method);

            type Response<'a> = $($response)::+<'a>;

            fn write_body(
                builder: &mut Builder,
                request: &impl WriteAsOffset<Self>,
            ) -> UnionOffset<fbs::channel::ChannelRequestBody> {
                fbs::channel::ChannelRequestBody::$create(builder, request)
            }

            fn response_from_body<'a>(
                body: Option<fbs::channel::ChannelRequestResponseBodyRef<'a>>,
            ) -> Result<Self::Response<'a>, Box<dyn Error + Send + Sync>> {
                let Some(fbs::channel::ChannelRequestResponseBodyRef::$response_body(data)) = body
                else {
                    panic!("Wrong message from worker [method:{}]: {body:?}", Self::METHOD);
                };

                Ok(data)
            }
        }
    };
}

macro_rules! channel_notification {
    ($event:ident: $notification:ty => $create:ident) => {
        impl ChannelNotification for $notification {
            const EVENT: &'static str = stringify!($event);

            fn write_body(
                builder: &mut Builder,
                notification: &impl WriteAsOffset<Self>,
            ) -> UnionOffset<fbs::channel::ChannelNotificationBody> {
                fbs::channel::ChannelNotificationBody::$create(builder, notification)
            }
        }
    };
}

// Requests, in the order of `fbs::channel::ChannelRequestBody`.

channel_request!(WorkerDump: fbs::WorkerDumpRequest => create_worker_dump, fbs::WorkerDumpRef => WorkerDump);
channel_request!(WorkerUpdateSettings: fbs::WorkerUpdateSettingsRequest => create_worker_update_settings);
channel_request!(WorkerCreateRouter: fbs::WorkerCreateRouterRequest => create_worker_create_router);
channel_request!(WorkerCloseRouter: fbs::WorkerCloseRouterRequest => create_worker_close_router);
channel_request!(WorkerCreateWebRtcServer: fbs::WorkerCreateWebRtcServerRequest => create_worker_create_web_rtc_server);
channel_request!(WorkerCloseWebRtcServer: fbs::WorkerCloseWebRtcServerRequest => create_worker_close_web_rtc_server);
channel_request!(RouterDump: fbs::rtc::RouterDumpRequest => create_router_dump, fbs::rtc::RouterDumpRef => RouterDump);
channel_request!(RouterCreateWebRtcTransport: fbs::rtc::RouterCreateWebRtcTransportRequest => create_router_create_web_rtc_transport, fbs::rtc::WebRtcTransportDumpRef => WebRtcTransportDump);
channel_request!(RouterCreatePlainTransport: fbs::rtc::RouterCreatePlainTransportRequest => create_router_create_plain_transport, fbs::rtc::PlainTransportDumpRef => PlainTransportDump);
channel_request!(RouterCreatePipeTransport: fbs::rtc::RouterCreatePipeTransportRequest => create_router_create_pipe_transport, fbs::rtc::PipeTransportDumpRef => PipeTransportDump);
channel_request!(RouterCreateDirectTransport: fbs::rtc::RouterCreateDirectTransportRequest => create_router_create_direct_transport, fbs::rtc::DirectTransportDumpRef => DirectTransportDump);
channel_request!(RouterCloseTransport: fbs::rtc::RouterCloseTransportRequest => create_router_close_transport);
channel_request!(RouterCreateAudioLevelObserver: fbs::rtc::RouterCreateAudioLevelObserverRequest => create_router_create_audio_level_observer);
channel_request!(RouterCreateActiveSpeakerObserver: fbs::rtc::RouterCreateActiveSpeakerObserverRequest => create_router_create_active_speaker_observer);
channel_request!(RouterCloseRtpObserver: fbs::rtc::RouterCloseRtpObserverRequest => create_router_close_rtp_observer);
channel_request!(WebRtcServerDump: fbs::rtc::WebRtcServerDumpRequest => create_web_rtc_server_dump, fbs::rtc::WebRtcServerDumpRef => WebRtcServerDump);
channel_request!(TransportDump: fbs::rtc::TransportDumpRequest => create_transport_dump, *);
channel_request!(TransportGetStats: fbs::rtc::TransportGetStatsRequest => create_transport_get_stats, fbs::rtc::StatsCollectorGetStatsResponseRef => StatsCollectorGetStatsResponse);
channel_request!(TransportSetMaxIncomingBitrate: fbs::rtc::TransportSetMaxIncomingBitrateRequest => create_transport_set_max_incoming_bitrate);
channel_request!(TransportSetMaxOutgoingBitrate: fbs::rtc::TransportSetMaxOutgoingBitrateRequest => create_transport_set_max_outgoing_bitrate);
channel_request!(TransportSetMinOutgoingBitrate: fbs::rtc::TransportSetMinOutgoingBitrateRequest => create_transport_set_min_outgoing_bitrate);
channel_request!(TransportProduce: fbs::rtc::TransportProduceRequest => create_transport_produce, fbs::rtc::TransportProduceResponseRef => TransportProduceResponse);
channel_request!(TransportProduceData: fbs::rtc::TransportProduceDataRequest => create_transport_produce_data, fbs::rtc::DataProducerDumpRef => DataProducerDump);
channel_request!(TransportConsume: fbs::rtc::TransportConsumeRequest => create_transport_consume, fbs::rtc::TransportConsumeResponseRef => TransportConsumeResponse);
channel_request!(TransportConsumeData: fbs::rtc::TransportConsumeDataRequest => create_transport_consume_data, fbs::rtc::DataConsumerDumpRef => DataConsumerDump);
channel_request!(TransportEnableTraceEvent: fbs::rtc::TransportEnableTraceEventRequest => create_transport_enable_trace_event);
channel_request!(TransportCloseProducer: fbs::rtc::TransportCloseProducerRequest => create_transport_close_producer);
channel_request!(TransportCloseConsumer: fbs::rtc::TransportCloseConsumerRequest => create_transport_close_consumer);
channel_request!(TransportCloseDataProducer: fbs::rtc::TransportCloseDataProducerRequest => create_transport_close_data_producer);
channel_request!(TransportCloseDataConsumer: fbs::rtc::TransportCloseDataConsumerRequest => create_transport_close_data_consumer);
channel_request!(WebRtcTransportConnect: fbs::rtc::WebRtcTransportConnectRequest => create_web_rtc_transport_connect, fbs::rtc::WebRtcTransportConnectResponseRef => WebRtcTransportConnectResponse);
channel_request!(WebRtcTransportRestartIce: fbs::rtc::WebRtcTransportRestartIceRequest => create_web_rtc_transport_restart_ice, fbs::rtc::WebRtcTransportRestartIceResponseRef => WebRtcTransportRestartIceResponse);
channel_request!(PlainTransportConnect: fbs::rtc::PlainTransportConnectRequest => create_plain_transport_connect, fbs::rtc::PlainTransportConnectResponseRef => PlainTransportConnectResponse);
channel_request!(PipeTransportConnect: fbs::rtc::PipeTransportConnectRequest => create_pipe_transport_connect, fbs::rtc::PipeTransportConnectResponseRef => PipeTransportConnectResponse);
channel_request!(RtpObserverPause: fbs::rtc::RtpObserverPauseRequest => create_rtp_observer_pause);
channel_request!(RtpObserverResume: fbs::rtc::RtpObserverResumeRequest => create_rtp_observer_resume);
channel_request!(RtpObserverAddProducer: fbs::rtc::RtpObserverAddProducerRequest => create_rtp_observer_add_producer);
channel_request!(RtpObserverRemoveProducer: fbs::rtc::RtpObserverRemoveProducerRequest => create_rtp_observer_remove_producer);
channel_request!(ProducerDump: fbs::rtc::ProducerDumpRequest => create_producer_dump, fbs::rtc::ProducerDumpRef => ProducerDump);
channel_request!(ProducerGetStats: fbs::rtc::ProducerGetStatsRequest => create_producer_get_stats, fbs::rtc::StatsCollectorGetStatsResponseRef => StatsCollectorGetStatsResponse);
channel_request!(ProducerPause: fbs::rtc::ProducerPauseRequest => create_producer_pause);
channel_request!(ProducerResume: fbs::rtc::ProducerResumeRequest => create_producer_resume);
channel_request!(ProducerEnableTraceEvent: fbs::rtc::ProducerEnableTraceEventRequest => create_producer_enable_trace_event);
channel_request!(ConsumerDump: fbs::rtc::ConsumerDumpRequest => create_consumer_dump, fbs::rtc::ConsumerDumpRef => ConsumerDump);
channel_request!(ConsumerGetStats: fbs::rtc::ConsumerGetStatsRequest => create_consumer_get_stats, fbs::rtc::StatsCollectorGetStatsResponseRef => StatsCollectorGetStatsResponse);
channel_request!(ConsumerPause: fbs::rtc::ConsumerPauseRequest => create_consumer_pause);
channel_request!(ConsumerResume: fbs::rtc::ConsumerResumeRequest => create_consumer_resume);
channel_request!(ConsumerSetPreferredLayers: fbs::rtc::ConsumerSetPreferredLayersRequest => create_consumer_set_preferred_layers, fbs::rtc::ConsumerSetPreferredLayersResponseRef => ConsumerSetPreferredLayersResponse);
channel_request!(ConsumerSetPriority: fbs::rtc::ConsumerSetPriorityRequest => create_consumer_set_priority, fbs::rtc::ConsumerSetPriorityResponseRef => ConsumerSetPriorityResponse);
channel_request!(ConsumerRequestKeyFrame: fbs::rtc::ConsumerRequestKeyFrameRequest => create_consumer_request_key_frame);
channel_request!(ConsumerEnableTraceEvent: fbs::rtc::ConsumerEnableTraceEventRequest => create_consumer_enable_trace_event);
channel_request!(DataProducerDump: fbs::rtc::DataProducerDumpRequest => create_data_producer_dump, fbs::rtc::DataProducerDumpRef => DataProducerDump);
channel_request!(DataProducerGetStats: fbs::rtc::DataProducerGetStatsRequest => create_data_producer_get_stats, fbs::rtc::StatsCollectorGetStatsResponseRef => StatsCollectorGetStatsResponse);
channel_request!(DataProducerPause: fbs::rtc::DataProducerPauseRequest => create_data_producer_pause);
channel_request!(DataProducerResume: fbs::rtc::DataProducerResumeRequest => create_data_producer_resume);
channel_request!(DataConsumerDump: fbs::rtc::DataConsumerDumpRequest => create_data_consumer_dump, fbs::rtc::DataConsumerDumpRef => DataConsumerDump);
channel_request!(DataConsumerGetStats: fbs::rtc::DataConsumerGetStatsRequest => create_data_consumer_get_stats, fbs::rtc::StatsCollectorGetStatsResponseRef => StatsCollectorGetStatsResponse);
channel_request!(DataConsumerPause: fbs::rtc::DataConsumerPauseRequest => create_data_consumer_pause);
channel_request!(DataConsumerResume: fbs::rtc::DataConsumerResumeRequest => create_data_consumer_resume);
channel_request!(DataConsumerGetBufferedAmount: fbs::rtc::DataConsumerGetBufferedAmountRequest => create_data_consumer_get_buffered_amount, fbs::rtc::DataConsumerGetBufferedAmountResponseRef => DataConsumerGetBufferedAmountResponse);
channel_request!(DataConsumerSetBufferedAmountLowThreshold: fbs::rtc::DataConsumerSetBufferedAmountLowThresholdRequest => create_data_consumer_set_buffered_amount_low_threshold);
channel_request!(DataConsumerSend: fbs::rtc::DataConsumerSendRequest => create_data_consumer_send, fbs::rtc::DataConsumerSendResponseRef => DataConsumerSendResponse);
channel_request!(DataConsumerSetSubchannels: fbs::rtc::DataConsumerSetSubchannelsRequest => create_data_consumer_set_subchannels, fbs::rtc::DataConsumerSetSubchannelsResponseRef => DataConsumerSetSubchannelsResponse);
channel_request!(DataConsumerAddSubchannel: fbs::rtc::DataConsumerAddSubchannelRequest => create_data_consumer_add_subchannel, fbs::rtc::DataConsumerAddSubchannelResponseRef => DataConsumerAddSubchannelResponse);
channel_request!(DataConsumerRemoveSubchannel: fbs::rtc::DataConsumerRemoveSubchannelRequest => create_data_consumer_remove_subchannel, fbs::rtc::DataConsumerRemoveSubchannelResponseRef => DataConsumerRemoveSubchannelResponse);

// Notifications to the worker, in the order of `fbs::channel::ChannelNotificationBody`.

channel_notification!(WorkerClose: fbs::WorkerCloseNotification => create_worker_close);
channel_notification!(TransportSendRtcp: fbs::rtc::TransportSendRtcpNotification => create_transport_send_rtcp);
channel_notification!(ProducerSend: fbs::rtc::ProducerSendNotification => create_producer_send);
channel_notification!(DataProducerSend: fbs::rtc::DataProducerSendNotification => create_data_producer_send);
