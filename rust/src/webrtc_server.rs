//! A WebRTC server brings the ability to listen on a single UDP/TCP port for multiple
//! `WebRtcTransport`s.
//!
//! A WebRTC server exists within the context of a [`Worker`], meaning that if your app launches N
//! workers it also needs to create N WebRTC servers listening on different ports (to not collide).
//! The WebRTC transport implementation of mediasoup is
//! [ICE Lite](https://tools.ietf.org/html/rfc5245#section-2.7), meaning that it does not initiate
//! ICE connections but expects ICE Binding Requests from endpoints.

#[cfg(test)]
mod tests;

use crate::channel::Channel;
use crate::fbs_conversions;
use crate::transport::Transport;
use crate::webrtc_transport::WebRtcTransport;
use crate::worker::Worker;
use async_executor::Executor;
use event_listener_primitives::{Bag, BagOnce, HandlerId};
use log::{debug, error};
use mediasoup_sys::fbs;
use mediasoup_types::{AppData, RequestError, TransportId, WebRtcServerDump, WebRtcServerId};
use parking_lot::Mutex;
use std::fmt;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Weak};

#[derive(Default)]
#[allow(clippy::type_complexity)]
struct Handlers {
    webrtc_transport_handled: Bag<Arc<dyn Fn(&WebRtcTransport) + Send + Sync>, WebRtcTransport>,
    webrtc_transport_unhandled: Bag<Arc<dyn Fn(&TransportId) + Send + Sync>, TransportId>,
    worker_close: BagOnce<Box<dyn FnOnce() + Send>>,
    /// Closes the WebRtcTransports of the WebRtcServer, before the user is notified.
    children_close: BagOnce<Box<dyn FnOnce() + Send>>,
    close: BagOnce<Box<dyn FnOnce() + Send>>,
}

struct Inner {
    id: WebRtcServerId,
    executor: Arc<Executor<'static>>,
    channel: Channel,
    handlers: Arc<Handlers>,
    app_data: AppData,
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
                    .send_request::<fbs::WorkerCloseWebRtcServerRequest, _, _>(
                        fbs::WorkerCloseWebRtcServerRequest::builder()
                            .web_rtc_server_id(self.id.to_string()),
                        "",
                    );

                self.executor
                    .spawn(async move {
                        match Channel::wait_for_response::<fbs::WorkerCloseWebRtcServerRequest>(
                            pending_request,
                        )
                        .await
                        {
                            Err(RequestError::ChannelClosed) => {
                                debug!(
                                    "WebRTC server closing failed on drop: Channel already closed"
                                );
                            }
                            Err(error) => {
                                error!("WebRTC server closing failed on drop: {}", error);
                            }
                            Ok(_) => {}
                        }
                    })
                    .detach();
            }
        }
    }
}

/// A WebRTC server brings the ability to listen on a single UDP/TCP port for multiple
/// `WebRtcTransport`s.
///
/// A WebRTC server exists within the context of a [`Worker`], meaning that if your app launches N
/// workers it also needs to create N WebRTC servers listening on different ports (to not collide).
/// The WebRTC transport implementation of mediasoup is
/// [ICE Lite](https://tools.ietf.org/html/rfc5245#section-2.7), meaning that it does not initiate
/// ICE connections but expects ICE Binding Requests from endpoints.
#[derive(Clone)]
pub struct WebRtcServer {
    inner: Arc<Inner>,
}

impl fmt::Debug for WebRtcServer {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("WebRtcServer")
            .field("id", &self.inner.id)
            .field("worker", &self.inner.worker)
            .field("closed", &self.inner.closed)
            .finish()
    }
}

impl WebRtcServer {
    pub(crate) fn new(
        id: WebRtcServerId,
        executor: Arc<Executor<'static>>,
        channel: Channel,
        app_data: AppData,
        worker: Worker,
    ) -> Self {
        let handlers = Arc::<Handlers>::default();
        let inner_weak = Arc::<Mutex<Option<Weak<Inner>>>>::default();
        let on_worker_close_handler = worker.on_webrtc_servers_close({
            let inner_weak = Arc::clone(&inner_weak);

            move || {
                let maybe_inner = inner_weak.lock().as_ref().and_then(Weak::upgrade);
                if let Some(inner) = maybe_inner {
                    if !inner.closed.swap(true, Ordering::SeqCst) {
                        // No need to close WebRtcTransports since they are closed by their
                        // respective Router parents.
                        inner.handlers.worker_close.call_simple();
                        inner.handlers.close.call_simple();
                    }
                }
            }
        });
        let inner = Arc::new(Inner {
            id,
            executor,
            channel,
            handlers,
            app_data,
            worker,
            closed: AtomicBool::new(false),
            _on_worker_close_handler: Mutex::new(on_worker_close_handler),
        });

        inner_weak.lock().replace(Arc::downgrade(&inner));

        Self { inner }
    }

    /// WebRTC server id.
    #[must_use]
    pub fn id(&self) -> WebRtcServerId {
        self.inner.id
    }

    /// Custom application data.
    #[must_use]
    pub fn app_data(&self) -> &AppData {
        &self.inner.app_data
    }

    /// Whether WebRTC server is closed.
    #[must_use]
    pub fn closed(&self) -> bool {
        self.inner.closed.load(Ordering::SeqCst)
    }

    /// Dump WebRTC server.
    #[doc(hidden)]
    pub async fn dump(&self) -> Result<WebRtcServerDump, RequestError> {
        debug!("dump()");

        let response = self
            .inner
            .channel
            .request(fbs::rtc::WebRtcServerDumpRequest::builder(), self.id())
            .await?;

        fbs_conversions::webrtc_server_dump_from_fbs(response.body()?)
            .map_err(RequestError::ResponseConversion)
    }

    /// Callback is called when the worker this WebRTC server belongs to is closed for whatever
    /// reason.
    /// The WebRtc server itself is also closed. A `on_webrtc_server_close` callbacks are
    /// triggered in all relevant WebRTC transports.
    pub fn on_worker_close<F: FnOnce() + Send + 'static>(&self, callback: F) -> HandlerId {
        self.inner.handlers.worker_close.add(Box::new(callback))
    }

    /// Callback is called when a new [`WebRtcTransport`] that uses this WebRTC server is created.
    pub fn on_webrtc_transport_handled<F>(&self, callback: F) -> HandlerId
    where
        F: Fn(&WebRtcTransport) + Send + Sync + 'static,
    {
        self.inner
            .handlers
            .webrtc_transport_handled
            .add(Arc::new(callback))
    }

    /// Callback is called when a [`WebRtcTransport`] that uses this WebRTC server is closed, also
    /// when it is closed because this WebRTC server is closed. It receives the id of the
    /// transport.
    pub fn on_webrtc_transport_unhandled<F>(&self, callback: F) -> HandlerId
    where
        F: Fn(&TransportId) + Send + Sync + 'static,
    {
        self.inner
            .handlers
            .webrtc_transport_unhandled
            .add(Arc::new(callback))
    }

    /// Callback is called when the WebRTC server is closed for whatever reason.
    ///
    /// NOTE: Callback will be called in place if WebRTC server is already closed.
    pub fn on_close<F: FnOnce() + Send + 'static>(&self, callback: F) -> HandlerId {
        let handler_id = self.inner.handlers.close.add(Box::new(callback));
        if self.inner.closed.load(Ordering::Relaxed) {
            self.inner.handlers.close.call_simple();
        }
        handler_id
    }

    /// Callback is called when the WebRTC server is closed, before the `close` callbacks, unless
    /// it is closed because the worker was closed, since then the WebRtcTransports are closed by
    /// their Routers. It is used by the WebRtcTransports of the WebRTC server to close
    /// themselves.
    ///
    /// NOTE: Callback will be called in place if WebRTC server is already closed.
    pub(crate) fn on_children_close<F: FnOnce() + Send + 'static>(&self, callback: F) -> HandlerId {
        let handler_id = self.inner.handlers.children_close.add(Box::new(callback));
        if self.inner.closed.load(Ordering::Relaxed) {
            self.inner.handlers.children_close.call_simple();
        }
        handler_id
    }

    /// Downgrade `WebRtcServer` to [`WeakWebRtcServer`] instance.
    #[must_use]
    pub fn downgrade(&self) -> WeakWebRtcServer {
        WeakWebRtcServer {
            inner: Arc::downgrade(&self.inner),
        }
    }

    pub(crate) fn handle_webrtc_transport(&self, webrtc_transport: &WebRtcTransport) {
        self.inner
            .handlers
            .webrtc_transport_handled
            .call_simple(webrtc_transport);

        let handlers = Arc::clone(&self.inner.handlers);
        let webrtc_transport_id = webrtc_transport.id();

        webrtc_transport
            .on_close(Box::new(move || {
                handlers
                    .webrtc_transport_unhandled
                    .call_simple(&webrtc_transport_id);
            }))
            .detach();
    }

    #[cfg(test)]
    pub(crate) fn close(&self) {
        self.inner.close();
    }
}

/// [`WeakWebRtcServer`] doesn't own WebRTC server instance on mediasoup-worker and will not
/// prevent one from being destroyed once last instance of regular [`WebRtcServer`] is dropped.
///
/// [`WeakWebRtcServer`] vs [`WebRtcServer`] is similar to [`Weak`] vs [`Arc`].
#[derive(Clone)]
pub struct WeakWebRtcServer {
    inner: Weak<Inner>,
}

impl fmt::Debug for WeakWebRtcServer {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("WeakWebRtcServer").finish()
    }
}

impl WeakWebRtcServer {
    /// Attempts to upgrade `WeakWebRtcServer` to [`WebRtcServer`] if last instance of one wasn't
    /// dropped yet.
    #[must_use]
    pub fn upgrade(&self) -> Option<WebRtcServer> {
        let inner = self.inner.upgrade()?;

        Some(WebRtcServer { inner })
    }
}
