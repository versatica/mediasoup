use crate::transport::Transport;
use crate::worker::Worker;
use crate::worker_manager::WorkerManager;
use futures_lite::future;
use mediasoup_types::{
    CreateRouterError, DirectTransportOptions, MimeTypeAudio, MimeTypeVideo, RequestError,
    RouterOptions, RouterRtpCodecCapability, RtpCodecParametersParameters, WorkerSettings,
};
use parking_lot::Mutex;
use std::env;
use std::num::{NonZeroU32, NonZeroU8};
use std::sync::Arc;

fn init() {
    let mut builder = env_logger::builder();

    if env::var(env_logger::DEFAULT_FILTER_ENV).is_err() {
        builder.filter_level(log::LevelFilter::Off);
    }

    let _ = builder.is_test(true).try_init();
}

fn media_codecs() -> Vec<RouterRtpCodecCapability> {
    vec![
        RouterRtpCodecCapability::Audio {
            mime_type: MimeTypeAudio::Opus,
            preferred_payload_type: None,
            clock_rate: NonZeroU32::new(48000).unwrap(),
            channels: NonZeroU8::new(2).unwrap(),
            parameters: RtpCodecParametersParameters::from([
                ("useinbandfec", 1_u32.into()),
                ("foo", "bar".into()),
            ]),
            rtcp_feedback: vec![],
        },
        RouterRtpCodecCapability::Video {
            mime_type: MimeTypeVideo::Vp8,
            preferred_payload_type: None,
            clock_rate: NonZeroU32::new(90000).unwrap(),
            parameters: RtpCodecParametersParameters::default(),
            rtcp_feedback: vec![],
        },
        RouterRtpCodecCapability::Video {
            mime_type: MimeTypeVideo::H264,
            preferred_payload_type: None,
            clock_rate: NonZeroU32::new(90000).unwrap(),
            parameters: RtpCodecParametersParameters::from([
                ("level-asymmetry-allowed", 1_u32.into()),
                ("packetization-mode", 1_u32.into()),
                ("profile-level-id", "4d0032".into()),
            ]),
            // Will be ignored.
            rtcp_feedback: vec![],
        },
    ]
}

async fn create_worker() -> Worker {
    let worker_manager = WorkerManager::new();

    worker_manager
        .create_worker(WorkerSettings::default())
        .await
        .expect("Failed to create worker")
}

#[test]
fn create_router_fails_if_worker_closed() {
    init();

    future::block_on(async move {
        let worker = create_worker().await;

        worker.close();

        assert!(matches!(
            worker
                .create_router(RouterOptions::new(media_codecs()))
                .await,
            Err(CreateRouterError::Request(RequestError::ChannelClosed))
        ));
    });
}

#[test]
fn close_succeeds() {
    init();

    future::block_on(async move {
        let worker = create_worker().await;

        let router = worker
            .create_router(RouterOptions::new(media_codecs()))
            .await
            .expect("Failed to create router");

        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _handler = router.on_close(move || {
            let _ = close_tx.send(());
        });

        router.close();

        close_rx.await.expect("Failed to receive close event");

        assert!(router.closed());
        assert!(matches!(
            router.dump().await,
            Err(RequestError::NotFound { .. })
        ));
    });
}

#[test]
fn worker_close_event() {
    init();

    future::block_on(async move {
        let worker = create_worker().await;

        let router = worker
            .create_router(RouterOptions::new(media_codecs()))
            .await
            .expect("Failed to create router");

        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _handler = router.on_close(move || {
            let _ = close_tx.send(());
        });

        let (mut worker_close_tx, worker_close_rx) = async_oneshot::oneshot::<()>();

        let _handler = router.on_worker_close(move || {
            let _ = worker_close_tx.send(());
        });

        worker.close();

        worker_close_rx
            .await
            .expect("Failed to receive worker_close event");
        close_rx.await.expect("Failed to receive close event");

        assert!(router.closed());
        assert!(matches!(
            router.dump().await,
            Err(RequestError::ChannelClosed)
        ));
    });
}

#[test]
fn worker_close_event_comes_after_transports_are_closed() {
    init();

    future::block_on(async move {
        let worker = create_worker().await;

        let router = worker
            .create_router(RouterOptions::new(media_codecs()))
            .await
            .expect("Failed to create router");

        let direct_transport = router
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create Direct transport");

        let events = Arc::new(Mutex::new(Vec::<&'static str>::new()));
        let transport_closed_in_worker_close = Arc::new(Mutex::new(None::<bool>));

        let _handler = direct_transport.on_router_close(Box::new({
            let events = Arc::clone(&events);

            move || {
                events.lock().push("transport router_close");
            }
        }));

        let (mut worker_close_tx, worker_close_rx) = async_oneshot::oneshot::<()>();

        let _handler = router.on_worker_close({
            let events = Arc::clone(&events);
            let transport_closed_in_worker_close = Arc::clone(&transport_closed_in_worker_close);
            let direct_transport = direct_transport.clone();

            move || {
                events.lock().push("router worker_close");
                transport_closed_in_worker_close
                    .lock()
                    .replace(direct_transport.closed());

                let _ = worker_close_tx.send(());
            }
        });

        worker.close();

        worker_close_rx
            .await
            .expect("Failed to receive worker_close event");

        assert_eq!(
            *events.lock(),
            vec!["transport router_close", "router worker_close"]
        );
        assert_eq!(*transport_closed_in_worker_close.lock(), Some(true));
    });
}
