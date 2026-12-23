use futures_lite::future;
use hash_hasher::{HashedMap, HashedSet};
use mediasoup::prelude::*;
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
fn create_router_succeeds() {
    init();

    future::block_on(async move {
        #[derive(Debug, PartialEq)]
        struct CustomAppData {
            foo: u32,
        }

        let worker = create_worker().await;
        let new_router_ids = Arc::new(Mutex::new(Vec::<RouterId>::new()));

        let _handler = worker.on_new_router({
            let new_router_ids = Arc::clone(&new_router_ids);

            move |router| {
                new_router_ids.lock().push(router.id());
            }
        });

        let router = worker
            .create_router({
                let mut router_options = RouterOptions::new(media_codecs());

                router_options.app_data = AppData::new(CustomAppData { foo: 123 });

                router_options
            })
            .await
            .expect("Failed to create router");

        assert_eq!(*new_router_ids.lock(), vec![router.id()]);
        assert!(!router.closed());
        // 3 codecs + 2 RTX codecs.
        assert_eq!(router.rtp_capabilities().codecs.len(), 5);
        assert_eq!(
            router.app_data().downcast_ref::<CustomAppData>(),
            Some(&CustomAppData { foo: 123 }),
        );

        let worker_dump = worker.dump().await.expect("Failed to dump worker");

        assert_eq!(worker_dump.router_ids, vec![router.id()]);
        assert_eq!(worker_dump.webrtc_server_ids, vec![]);
        assert_eq!(
            worker_dump.channel_message_handlers,
            WorkerDumpChannelMessageHandlers {
                channel_request_handlers: vec![router.id().into()],
                channel_notification_handlers: vec![],
            }
        );

        let router_dump = router.dump().await.expect("Failed to dump router");

        assert_eq!(router_dump.id, router.id());
        assert_eq!(router_dump.transport_ids, HashedSet::default());
        assert_eq!(router_dump.rtp_observer_ids, HashedSet::default());
        assert_eq!(
            router_dump.map_producer_id_consumer_ids,
            HashedMap::default()
        );
        assert_eq!(
            router_dump.map_consumer_id_producer_id,
            HashedMap::default()
        );
        assert_eq!(
            router_dump.map_producer_id_observer_ids,
            HashedMap::default()
        );
        assert_eq!(
            router_dump.map_data_producer_id_data_consumer_ids,
            HashedMap::default()
        );
        assert_eq!(
            router_dump.map_data_consumer_id_data_producer_id,
            HashedMap::default()
        );
    });
}

#[test]
fn rtp_capabilities_returns_cloned_rtp_capabilities() {
    init();

    future::block_on(async move {
        let worker = create_worker().await;

        let router = worker
            .create_router(RouterOptions::new(media_codecs()))
            .await
            .expect("Failed to create router");

        let original_router_rtp_capabilities = router.rtp_capabilities();
        let mut router_rtp_capabilities = router.rtp_capabilities();

        // Application attempts to modify router RTP capabilities, but it's modifying a returned
        // clone of them.
        router_rtp_capabilities.header_extensions = vec![];

        assert_eq!(router.rtp_capabilities(), original_router_rtp_capabilities);
    });
}

#[test]
fn update_media_codecs_succeeds() {
    init();

    future::block_on(async move {
        let worker = create_worker().await;

        let mut router = worker
            .create_router(RouterOptions::new(media_codecs()))
            .await
            .expect("Failed to create router");

        // 3 codecs + 2 RTX codecs.
        assert_eq!(router.rtp_capabilities().codecs.len(), 5);

        router
            .update_media_codecs(vec![])
            .expect("Failed to update media codecs");

        assert_eq!(router.rtp_capabilities().codecs.len(), 0);
    });
}

#[test]
fn drop_closes_router() {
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

        drop(router);

        close_rx.await.expect("Failed to receive close event");
    });
}
