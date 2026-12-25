//! A worker represents a mediasoup C++ thread that runs on a single CPU core and handles
//! [`Router`] instances.

#[cfg(test)]
mod tests;

use crate::channel::{BufferMessagesGuard, Channel, SubscriptionTarget};
use crate::fbs_conversions;
use crate::ortc;
use crate::router::{Router, WeakRouter};
use crate::webrtc_server::{WeakWebRtcServer, WebRtcServer};
use crate::worker_manager::WorkerManager;
use async_executor::Executor;
use event_listener_primitives::{Bag, BagOnce, HandlerId};
use futures_lite::FutureExt;
use hash_hasher::HashedMap;
use log::{debug, warn};
use mediasoup_sys::fbs;
use mediasoup_types::{
    AppData, CreateRouterError, CreateWebRtcServerError, ExitError, RequestError, RouterId,
    RouterOptions, WebRtcServerId, WebRtcServerOptions, WorkerDump, WorkerId, WorkerSettings,
    WorkerUpdateableSettings,
};
use parking_lot::Mutex;
use std::ffi::CString;
use std::os::raw::{c_char, c_int};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Weak};
use std::{fmt, io};

#[derive(Default)]
#[allow(clippy::type_complexity)]
struct Handlers {
    new_router: Bag<Arc<dyn Fn(&Router) + Send + Sync>, Router>,
    new_webrtc_server: Bag<Arc<dyn Fn(&WebRtcServer) + Send + Sync>, WebRtcServer>,
    #[allow(clippy::type_complexity)]
    dead: BagOnce<Box<dyn FnOnce(Result<(), ExitError>) + Send>>,
    /// Closes the Routers of the Worker, before the user is notified.
    routers_close: BagOnce<Box<dyn FnOnce() + Send>>,
    /// Closes the WebRtcServers of the Worker, after its Routers and before the user is notified.
    webrtc_servers_close: BagOnce<Box<dyn FnOnce() + Send>>,
    close: BagOnce<Box<dyn FnOnce() + Send>>,
}

struct WorkerRunResult {
    channel: Channel,
    buffer_worker_messages_guard: BufferMessagesGuard,
}

fn run_worker_with_channels<OE>(
    executor: &Executor<'static>,
    id: WorkerId,
    thread_initializer: Option<Arc<dyn Fn() + Send + Sync>>,
    args: Vec<String>,
    worker_closed: Arc<AtomicBool>,
    on_exit: OE,
) -> WorkerRunResult
where
    OE: FnOnce(Result<(), ExitError>) + Send + 'static,
{
    let (channel, prepared_channel_read, prepared_channel_write) =
        Channel::new(executor, id, Arc::clone(&worker_closed));
    let buffer_worker_messages_guard =
        channel.buffer_messages_for(SubscriptionTarget::String(std::process::id().to_string()));

    std::thread::Builder::new()
        .name(format!("mediasoup-worker-{id}"))
        .spawn(move || {
            if let Some(thread_initializer) = thread_initializer {
                thread_initializer();
            }
            let argc = args.len() as c_int;
            let args_cstring = args
                .into_iter()
                .map(|s| -> CString { CString::new(s).unwrap() })
                .collect::<Vec<_>>();
            let argv = args_cstring
                .iter()
                .map(|arg| arg.as_ptr().cast::<c_char>())
                .collect::<Vec<_>>();
            let version = CString::new(env!("CARGO_PKG_VERSION")).unwrap();

            let status_code = unsafe {
                let (channel_read_fn, channel_read_ctx, _channel_write_callback) =
                    prepared_channel_read.deconstruct();
                let (channel_write_fn, channel_write_ctx, _channel_read_callback) =
                    prepared_channel_write.deconstruct();

                mediasoup_sys::mediasoup_worker_run(
                    argc,
                    argv.as_ptr(),
                    version.as_ptr(),
                    /*consumerChannelFd*/ 0,
                    /*producerChannelFd*/ 0,
                    channel_read_fn,
                    channel_read_ctx,
                    channel_write_fn,
                    channel_write_ctx,
                )
            };

            on_exit(match status_code {
                0 => Ok(()),
                1 => Err(ExitError::Generic),
                42 => Err(ExitError::Settings),
                status_code => Err(ExitError::Unknown { status_code }),
            });
        })
        .expect("Failed to spawn mediasoup-worker thread");

    WorkerRunResult {
        channel,
        buffer_worker_messages_guard,
    }
}

struct Inner {
    id: WorkerId,
    channel: Channel,
    executor: Arc<Executor<'static>>,
    handlers: Handlers,
    app_data: AppData,
    // Weak references, just to look up routers and WebRTC servers by id
    routers: Mutex<HashedMap<RouterId, WeakRouter>>,
    webrtc_servers: Mutex<HashedMap<WebRtcServerId, WeakWebRtcServer>>,
    closed: Arc<AtomicBool>,
    // Keeps the worker manager alive while this worker lives, and gives access to the other
    // workers to look up routers by id
    worker_manager: WorkerManager,
}

impl Drop for Inner {
    fn drop(&mut self) {
        debug!("drop()");

        self.close();
    }
}

impl Inner {
    async fn new<OE: FnOnce() + Send + 'static>(
        executor: Arc<Executor<'static>>,
        WorkerSettings {
            log_level,
            log_tags,
            dtls_files,
            thread_initializer,
            app_data,
            ..
        }: WorkerSettings,
        worker_manager: WorkerManager,
        on_exit: OE,
    ) -> io::Result<Arc<Self>> {
        debug!("new()");

        let mut spawn_args: Vec<String> = vec!["".to_string()];

        spawn_args.push(format!("--logLevel={}", log_level.as_str()));
        for log_tag in log_tags {
            spawn_args.push(format!("--logTag={}", log_tag.as_str()));
        }

        if let Some(dtls_files) = dtls_files {
            spawn_args.push(format!(
                "--dtlsCertificateFile={}",
                dtls_files
                    .certificate
                    .to_str()
                    .expect("Paths are only expected to be utf8")
            ));
            spawn_args.push(format!(
                "--dtlsPrivateKeyFile={}",
                dtls_files
                    .private_key
                    .to_str()
                    .expect("Paths are only expected to be utf8")
            ));
        }

        let id = WorkerId::new();
        debug!(
            "spawning worker with arguments [id:{}]: {}",
            id,
            spawn_args.join(" ")
        );

        let closed = Arc::new(AtomicBool::new(false));

        let (mut status_sender, status_receiver) = async_oneshot::oneshot();
        let WorkerRunResult {
            channel,
            buffer_worker_messages_guard,
        } = run_worker_with_channels(
            &executor,
            id,
            thread_initializer,
            spawn_args,
            Arc::clone(&closed),
            move |result| {
                let _ = status_sender.send(result);
                on_exit();
            },
        );

        let handlers = Handlers::default();

        let inner = Self {
            id,
            channel,
            executor,
            handlers,
            app_data,
            routers: Mutex::default(),
            webrtc_servers: Mutex::default(),
            closed,
            worker_manager,
        };

        let (mut early_status_sender, early_status_receiver) = async_oneshot::oneshot();

        let inner = Arc::new(inner);
        {
            let inner_weak = Arc::downgrade(&inner);
            inner
                .executor
                .spawn(async move {
                    let status = status_receiver.await.unwrap_or(Err(ExitError::Unexpected));
                    let _ = early_status_sender.send(status);

                    if let Some(inner) = inner_weak.upgrade() {
                        warn!("worker exited [id:{}]: {:?}", id, status);

                        if !inner.closed.swap(true, Ordering::SeqCst) {
                            inner.handlers.routers_close.call_simple();
                            inner.handlers.webrtc_servers_close.call_simple();
                            inner.handlers.dead.call(|callback| {
                                callback(status);
                            });
                            inner.handlers.close.call_simple();
                        }
                    }
                })
                .detach();
        }

        inner
            .wait_for_worker_ready(buffer_worker_messages_guard)
            .or(async {
                let status = early_status_receiver
                    .await
                    .unwrap_or(Err(ExitError::Unexpected));
                let error_message = format!(
                    "worker thread exited before being ready [id:{}]: exit status {:?}",
                    inner.id, status,
                );
                Err(io::Error::new(io::ErrorKind::NotFound, error_message))
            })
            .await?;

        Ok(inner)
    }

    async fn wait_for_worker_ready(
        &self,
        buffer_worker_messages_guard: BufferMessagesGuard,
    ) -> io::Result<()> {
        let (sender, receiver) = async_oneshot::oneshot();
        let id = self.id;
        let sender = Mutex::new(Some(sender));
        let _handler = self.channel.subscribe_to_notifications(
            SubscriptionTarget::String(std::process::id().to_string()),
            move |notification| {
                let result = match notification.body() {
                    Ok(fbs::channel::ChannelNotificationBodyRef::WorkerRunning(_)) => {
                        debug!("worker thread running [id:{}]", id);
                        Ok(())
                    }
                    _ => Err(io::Error::other(format!(
                        "unexpected first notification from worker [id:{id}]"
                    ))),
                };

                let _ = sender
                    .lock()
                    .take()
                    .expect("Receiving more than one worker notification")
                    .send(result);
            },
        );

        // Allow worker messages to go through
        drop(buffer_worker_messages_guard);

        receiver
            .await
            .map_err(|_closed| io::Error::other("Worker dropped before it is ready"))?
    }

    fn close(&self) {
        let already_closed = self.closed.swap(true, Ordering::SeqCst);

        if !already_closed {
            let _ = self
                .channel
                .notify(fbs::WorkerCloseNotification::builder(), "");

            self.handlers.routers_close.call_simple();
            self.handlers.webrtc_servers_close.call_simple();
            self.handlers.close.call_simple();
        }
    }
}

/// A worker represents a mediasoup C++ thread that runs on a single CPU core and handles
/// [`Router`] instances.
#[derive(Clone)]
#[must_use = "Worker will be destroyed on drop, make sure to keep it around for as long as needed"]
pub struct Worker {
    inner: Arc<Inner>,
}

impl fmt::Debug for Worker {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("Worker")
            .field("id", &self.inner.id)
            .field("closed", &self.inner.closed)
            .finish()
    }
}

impl Worker {
    pub(crate) async fn new<OE: FnOnce() + Send + 'static>(
        executor: Arc<Executor<'static>>,
        worker_settings: WorkerSettings,
        worker_manager: WorkerManager,
        on_exit: OE,
    ) -> io::Result<Self> {
        let inner = Inner::new(executor, worker_settings, worker_manager, on_exit).await?;

        Ok(Self { inner })
    }

    /// Worker id.
    #[must_use]
    pub fn id(&self) -> WorkerId {
        self.inner.id
    }

    /// Custom application data.
    #[must_use]
    pub fn app_data(&self) -> &AppData {
        &self.inner.app_data
    }

    /// Whether the worker is closed.
    #[must_use]
    pub fn closed(&self) -> bool {
        self.inner.closed.load(Ordering::SeqCst)
    }

    /// Dump Worker.
    #[doc(hidden)]
    pub async fn dump(&self) -> Result<WorkerDump, RequestError> {
        debug!("dump()");

        let response = self
            .inner
            .channel
            .request(fbs::WorkerDumpRequest::builder(), "")
            .await?;

        fbs_conversions::worker_dump_from_fbs(response.body()?)
            .map_err(RequestError::ResponseConversion)
    }

    /// Updates the worker settings in runtime. Just a subset of the worker settings can be updated.
    pub async fn update_settings(
        &self,
        data: WorkerUpdateableSettings,
    ) -> Result<(), RequestError> {
        debug!("update_settings()");

        self.inner
            .channel
            .request(
                fbs::WorkerUpdateSettingsRequest::builder()
                    .log_level(data.log_level.map(|log_level| log_level.as_str()))
                    .log_tags(data.log_tags.as_ref().map(|log_tags| {
                        log_tags
                            .iter()
                            .map(|log_tag| log_tag.as_str())
                            .collect::<Vec<_>>()
                    })),
                "",
            )
            .await?;

        Ok(())
    }

    /// Create a Router.
    ///
    /// Worker will be kept alive as long as at least one router instance is alive.
    pub async fn create_router(
        &self,
        router_options: RouterOptions,
    ) -> Result<Router, CreateRouterError> {
        debug!("create_router()");

        let RouterOptions {
            app_data,
            media_codecs,
            ..
        } = router_options;

        let rtp_capabilities = ortc::generate_router_rtp_capabilities(media_codecs)
            .map_err(CreateRouterError::FailedRtpCapabilitiesGeneration)?;

        let router_id = RouterId::new();

        let _buffer_guard = self.inner.channel.buffer_messages_for(router_id.into());

        self.inner
            .channel
            .request(
                fbs::WorkerCreateRouterRequest::builder().router_id(router_id.to_string()),
                "",
            )
            .await
            .map_err(CreateRouterError::Request)?;

        let router = Router::new(
            router_id,
            Arc::clone(&self.inner.executor),
            self.inner.channel.clone(),
            rtp_capabilities,
            app_data,
            self.clone(),
        );

        self.inner
            .routers
            .lock()
            .insert(router_id, router.downgrade());

        {
            let inner_weak = Arc::downgrade(&self.inner);

            router
                .on_close(move || {
                    if let Some(inner) = inner_weak.upgrade() {
                        inner.routers.lock().remove(&router_id);
                    }
                })
                .detach();
        }

        self.inner.handlers.new_router.call_simple(&router);

        Ok(router)
    }

    /// Create a WebRtcServer.
    ///
    /// Worker will be kept alive as long as at least one WebRTC server instance is alive.
    pub async fn create_webrtc_server(
        &self,
        webrtc_server_options: WebRtcServerOptions,
    ) -> Result<WebRtcServer, CreateWebRtcServerError> {
        debug!("create_webrtc_server()");

        let WebRtcServerOptions {
            listen_infos,
            app_data,
            ..
        } = webrtc_server_options;

        let webrtc_server_id = WebRtcServerId::new();

        let _buffer_guard = self
            .inner
            .channel
            .buffer_messages_for(webrtc_server_id.into());

        self.inner
            .channel
            .request(
                fbs::WorkerCreateWebRtcServerRequest::builder()
                    .web_rtc_server_id(webrtc_server_id.to_string())
                    .listen_infos(fbs_conversions::vector_to_fbs(
                        listen_infos.iter(),
                        fbs_conversions::transport_listen_info_to_fbs,
                    )),
                "",
            )
            .await
            .map_err(CreateWebRtcServerError::Request)?;

        let webrtc_server = WebRtcServer::new(
            webrtc_server_id,
            Arc::clone(&self.inner.executor),
            self.inner.channel.clone(),
            app_data,
            self.clone(),
        );

        self.inner
            .webrtc_servers
            .lock()
            .insert(webrtc_server_id, webrtc_server.downgrade());

        {
            let inner_weak = Arc::downgrade(&self.inner);

            webrtc_server
                .on_close(move || {
                    if let Some(inner) = inner_weak.upgrade() {
                        inner.webrtc_servers.lock().remove(&webrtc_server_id);
                    }
                })
                .detach();
        }

        self.inner
            .handlers
            .new_webrtc_server
            .call_simple(&webrtc_server);

        Ok(webrtc_server)
    }

    /// Callback is called when a new router is created.
    pub fn on_new_router<F: Fn(&Router) + Send + Sync + 'static>(&self, callback: F) -> HandlerId {
        self.inner.handlers.new_router.add(Arc::new(callback))
    }

    /// Callback is called when a new WebRTC server is created.
    pub fn on_new_webrtc_server<F: Fn(&WebRtcServer) + Send + Sync + 'static>(
        &self,
        callback: F,
    ) -> HandlerId {
        self.inner
            .handlers
            .new_webrtc_server
            .add(Arc::new(callback))
    }

    /// Callback is called when the worker thread unexpectedly dies.
    pub fn on_dead<F: FnOnce(Result<(), ExitError>) + Send + Sync + 'static>(
        &self,
        callback: F,
    ) -> HandlerId {
        self.inner.handlers.dead.add(Box::new(callback))
    }

    /// Callback is called when the worker is closed for whatever reason.
    ///
    /// NOTE: Callback will be called in place if worker is already closed.
    pub fn on_close<F: FnOnce() + Send + 'static>(&self, callback: F) -> HandlerId {
        let handler_id = self.inner.handlers.close.add(Box::new(callback));
        if self.inner.closed.load(Ordering::Relaxed) {
            self.inner.handlers.close.call_simple();
        }
        handler_id
    }

    /// Callback is called when the worker is closed for whatever reason, before the
    /// `webrtc_servers_close`, `dead` and `close` callbacks. It is used by the Routers of the
    /// Worker to close themselves.
    ///
    /// NOTE: Callback will be called in place if worker is already closed.
    pub(crate) fn on_routers_close<F: FnOnce() + Send + 'static>(&self, callback: F) -> HandlerId {
        let handler_id = self.inner.handlers.routers_close.add(Box::new(callback));
        if self.inner.closed.load(Ordering::Relaxed) {
            self.inner.handlers.routers_close.call_simple();
        }
        handler_id
    }

    /// Callback is called when the worker is closed for whatever reason, after the
    /// `routers_close` callbacks and before the `dead` and `close` callbacks. It is used by the
    /// WebRtcServers of the Worker to close themselves.
    ///
    /// NOTE: Callback will be called in place if worker is already closed.
    pub(crate) fn on_webrtc_servers_close<F: FnOnce() + Send + 'static>(
        &self,
        callback: F,
    ) -> HandlerId {
        let handler_id = self
            .inner
            .handlers
            .webrtc_servers_close
            .add(Box::new(callback));
        if self.inner.closed.load(Ordering::Relaxed) {
            self.inner.handlers.webrtc_servers_close.call_simple();
        }
        handler_id
    }

    /// Downgrade `Worker` to [`WeakWorker`] instance.
    #[must_use]
    pub fn downgrade(&self) -> WeakWorker {
        WeakWorker {
            inner: Arc::downgrade(&self.inner),
        }
    }

    /// Get the router of this worker with the given id, if it is still alive.
    pub(crate) fn get_router(&self, router_id: RouterId) -> Option<Router> {
        self.inner.routers.lock().get(&router_id)?.upgrade()
    }

    /// Get the WebRTC server of this worker with the given id, if it is still alive.
    pub(crate) fn get_webrtc_server(
        &self,
        webrtc_server_id: WebRtcServerId,
    ) -> Option<WebRtcServer> {
        self.inner
            .webrtc_servers
            .lock()
            .get(&webrtc_server_id)?
            .upgrade()
    }

    /// The worker manager that created this worker.
    pub(crate) fn worker_manager(&self) -> &WorkerManager {
        &self.inner.worker_manager
    }

    #[cfg(test)]
    pub(crate) fn close(&self) {
        self.inner.close();
    }
}

/// [`WeakWorker`] doesn't own worker instance and will not prevent one from being destroyed once
/// last instance of regular [`Worker`] is dropped.
///
/// [`WeakWorker`] vs [`Worker`] is similar to [`Weak`] vs [`Arc`].
#[derive(Clone)]
pub struct WeakWorker {
    inner: Weak<Inner>,
}

impl fmt::Debug for WeakWorker {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("WeakWorker").finish()
    }
}

impl WeakWorker {
    /// Attempts to upgrade `WeakWorker` to [`Worker`] if last instance of one wasn't dropped yet.
    #[must_use]
    pub fn upgrade(&self) -> Option<Worker> {
        let inner = self.inner.upgrade()?;

        Some(Worker { inner })
    }
}
