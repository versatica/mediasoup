use futures_lite::future;
use mediasoup::prelude::*;
use parking_lot::Mutex;
use std::env;
use std::num::{NonZeroU32, NonZeroU8};
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Arc;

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
fn create_active_speaker_observer_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;
        let new_rtp_observer_ids = Arc::new(Mutex::new(Vec::<RtpObserverId>::new()));

        let _handler = router.on_new_rtp_observer({
            let new_rtp_observer_ids = Arc::clone(&new_rtp_observer_ids);

            move |new_rtp_observer| {
                if let NewRtpObserver::ActiveSpeaker(active_speaker_observer) = new_rtp_observer {
                    new_rtp_observer_ids
                        .lock()
                        .push(active_speaker_observer.id());
                }
            }
        });

        let active_speaker_observer = router
            .create_active_speaker_observer(ActiveSpeakerObserverOptions::default())
            .await
            .expect("Failed to create ActiveSpeakerObserver");

        assert_eq!(
            *new_rtp_observer_ids.lock(),
            vec![active_speaker_observer.id()]
        );
        assert!(!active_speaker_observer.closed());
        assert!(!active_speaker_observer.paused());
        assert!(active_speaker_observer
            .app_data()
            .downcast_ref::<()>()
            .is_some());

        let router_dump = router.dump().await.expect("Failed to dump router");

        assert_eq!(
            router_dump.rtp_observer_ids,
            [active_speaker_observer.id()].into_iter().collect()
        );
    });
}

#[test]
fn pause_and_resume_succeed() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let active_speaker_observer = router
            .create_active_speaker_observer(ActiveSpeakerObserverOptions::default())
            .await
            .expect("Failed to create ActiveSpeakerObserver");

        active_speaker_observer
            .pause()
            .await
            .expect("Failed to pause ActiveSpeakerObserver");

        assert!(active_speaker_observer.paused());

        active_speaker_observer
            .resume()
            .await
            .expect("Failed to resume ActiveSpeakerObserver");

        assert!(!active_speaker_observer.paused());
    });
}

#[test]
fn resume_calls_on_resume_only_if_paused() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let active_speaker_observer = router
            .create_active_speaker_observer(ActiveSpeakerObserverOptions::default())
            .await
            .expect("Failed to create ActiveSpeakerObserver");

        let resume_count = Arc::new(AtomicUsize::new(0));

        let _handler = active_speaker_observer.on_resume({
            let resume_count = Arc::clone(&resume_count);

            Box::new(move || {
                resume_count.fetch_add(1, Ordering::SeqCst);
            })
        });

        active_speaker_observer
            .resume()
            .await
            .expect("Failed to resume ActiveSpeakerObserver");

        assert_eq!(resume_count.load(Ordering::SeqCst), 0);

        active_speaker_observer
            .pause()
            .await
            .expect("Failed to pause ActiveSpeakerObserver");

        active_speaker_observer
            .resume()
            .await
            .expect("Failed to resume ActiveSpeakerObserver");

        assert_eq!(resume_count.load(Ordering::SeqCst), 1);
    });
}

#[test]
fn weak() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let active_speaker_observer = router
            .create_active_speaker_observer(ActiveSpeakerObserverOptions::default())
            .await
            .expect("Failed to create ActiveSpeakerObserver");

        let weak_active_speaker_observer = active_speaker_observer.downgrade();

        assert!(weak_active_speaker_observer.upgrade().is_some());

        drop(active_speaker_observer);

        assert!(weak_active_speaker_observer.upgrade().is_none());
    });
}

#[test]
fn drop_closes_active_speaker_observer() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let active_speaker_observer1 = router
            .create_active_speaker_observer(ActiveSpeakerObserverOptions::default())
            .await
            .expect("Failed to create ActiveSpeakerObserver");

        let active_speaker_observer2 = router
            .create_active_speaker_observer(ActiveSpeakerObserverOptions::default())
            .await
            .expect("Failed to create ActiveSpeakerObserver");

        let router_dump = router.dump().await.expect("Failed to dump router");

        assert_eq!(router_dump.rtp_observer_ids.len(), 2);

        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _handler = active_speaker_observer2.on_close(Box::new(move || {
            let _ = close_tx.send(());
        }));

        drop(active_speaker_observer2);

        close_rx.await.expect("Failed to receive close event");

        let router_dump = router.dump().await.expect("Failed to dump router");

        assert_eq!(
            router_dump.rtp_observer_ids,
            [active_speaker_observer1.id()].into_iter().collect()
        );
    });
}
