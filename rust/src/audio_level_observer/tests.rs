use crate::prelude::*;
use futures_lite::future;
use std::env;
use std::num::{NonZeroU16, NonZeroU32, NonZeroU8};

fn init() {
    let mut builder = env_logger::builder();

    if env::var(env_logger::DEFAULT_FILTER_ENV).is_err() {
        builder.filter_level(log::LevelFilter::Off);
    }

    let _ = builder.is_test(true).try_init();
}

fn media_codecs() -> Vec<RouterRtpCodecCapability> {
    vec![RouterRtpCodecCapability::Audio {
        mime_type: MimeTypeAudio::Opus,
        preferred_payload_type: None,
        clock_rate: NonZeroU32::new(48000).unwrap(),
        channels: NonZeroU8::new(2).unwrap(),
        parameters: RtpCodecParametersParameters::from([
            ("useinbandfec", 1_u32.into()),
            ("foo", "bar".into()),
        ]),
        rtcp_feedback: vec![],
    }]
}

async fn create_worker_and_router() -> (Worker, Router) {
    let worker_manager = WorkerManager::new();

    let worker = worker_manager
        .create_worker(WorkerSettings::default())
        .await
        .expect("Failed to create worker");

    let router = worker
        .create_router(RouterOptions::new(media_codecs()))
        .await
        .expect("Failed to create router");

    (worker, router)
}

#[test]
fn audio_level_observer_close_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let audio_level_observer = router
            .create_audio_level_observer({
                let mut options = AudioLevelObserverOptions::default();

                options.max_entries = NonZeroU16::new(8).unwrap();

                options
            })
            .await
            .expect("Failed to create AudioLevelObserver");

        let router_dump = router.dump().await.expect("Failed to dump router");

        assert_eq!(router_dump.rtp_observer_ids.len(), 1);

        audio_level_observer.close();

        assert!(audio_level_observer.closed());

        let router_dump = router.dump().await.expect("Failed to dump router");

        assert_eq!(router_dump.rtp_observer_ids.len(), 0);
        assert!(matches!(
            audio_level_observer.pause().await,
            Err(RequestError::NotFound { .. })
        ));
    });
}

#[test]
fn router_close_event() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let audio_level_observer = router
            .create_audio_level_observer(AudioLevelObserverOptions::default())
            .await
            .expect("Failed to create AudioLevelObserver");

        let (mut router_close_tx, router_close_rx) = async_oneshot::oneshot::<()>();

        let _handler = audio_level_observer.on_router_close(Box::new(move || {
            let _ = router_close_tx.send(());
        }));

        router.close();

        router_close_rx
            .await
            .expect("Failed to receive router_close event");

        assert!(audio_level_observer.closed());
        assert!(matches!(
            audio_level_observer.pause().await,
            Err(RequestError::NotFound { .. })
        ));
    });
}

#[test]
fn worker_close_event() {
    init();

    future::block_on(async move {
        let (worker, router) = create_worker_and_router().await;

        let audio_level_observer = router
            .create_audio_level_observer(AudioLevelObserverOptions::default())
            .await
            .expect("Failed to create AudioLevelObserver");

        let (mut router_close_tx, router_close_rx) = async_oneshot::oneshot::<()>();

        let _handler = audio_level_observer.on_router_close(Box::new(move || {
            let _ = router_close_tx.send(());
        }));

        worker.close();

        router_close_rx
            .await
            .expect("Failed to receive router_close event");

        assert!(audio_level_observer.closed());
        assert!(matches!(
            audio_level_observer.pause().await,
            Err(RequestError::ChannelClosed)
        ));
    });
}
