use crate::test_utils::{create_rtcp_receiver_report_packet, create_rtp_packet};
use async_executor::Executor;
use async_io::Timer;
use futures_lite::future;
use hash_hasher::{HashedMap, HashedSet};
use mediasoup::consumer::{ConsumerLayers, ConsumerOptions, ConsumerScore, ConsumerType};
use mediasoup::prelude::*;
use mediasoup::producer::ProducerOptions;
use mediasoup::router::{Router, RouterOptions};
use mediasoup::transport::ConsumeError;
use mediasoup::webrtc_transport::{
    WebRtcTransport, WebRtcTransportListenInfos, WebRtcTransportOptions,
};
use mediasoup::worker::{Worker, WorkerSettings};
use mediasoup::worker_manager::WorkerManager;
use mediasoup_types::data_structures::{AppData, ListenInfo, Protocol};
use mediasoup_types::rtp_parameters::{
    MediaKind, MimeType, MimeTypeAudio, MimeTypeVideo, RtcpFeedback, RtcpParameters,
    RtpCapabilities, RtpCodecCapability, RtpCodecParameters, RtpCodecParametersParameters,
    RtpEncodingParameters, RtpEncodingParametersRtx, RtpHeaderExtension,
    RtpHeaderExtensionDirection, RtpHeaderExtensionParameters, RtpHeaderExtensionUri,
    RtpParameters,
};
use mediasoup_types::scalability_modes::ScalabilityMode;
use mediasoup_types::stats::{CodecStats, OutboundRtpStats, RemoteInboundRtpStats, Stats};
use parking_lot::Mutex;
use std::net::{IpAddr, Ipv4Addr};
use std::num::{NonZeroU32, NonZeroU8};
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Arc;
use std::time::Duration;
use std::{env, thread};

struct ProducerAppData {
    _foo: i32,
    _bar: &'static str,
}

struct ConsumerAppData {
    baz: &'static str,
}

fn media_codecs() -> Vec<RtpCodecCapability> {
    vec![
        RtpCodecCapability::Audio {
            mime_type: MimeTypeAudio::Opus,
            preferred_payload_type: None,
            clock_rate: NonZeroU32::new(48000).unwrap(),
            channels: NonZeroU8::new(2).unwrap(),
            parameters: RtpCodecParametersParameters::from([("foo", "bar".into())]),
            rtcp_feedback: vec![],
        },
        RtpCodecCapability::Video {
            mime_type: MimeTypeVideo::Vp8,
            preferred_payload_type: None,
            clock_rate: NonZeroU32::new(90000).unwrap(),
            parameters: RtpCodecParametersParameters::default(),
            rtcp_feedback: vec![],
        },
        RtpCodecCapability::Video {
            mime_type: MimeTypeVideo::H264,
            preferred_payload_type: None,
            clock_rate: NonZeroU32::new(90000).unwrap(),
            parameters: RtpCodecParametersParameters::from([
                ("level-asymmetry-allowed", 1_u32.into()),
                ("packetization-mode", 1_u32.into()),
                ("profile-level-id", "4d0032".into()),
                ("foo", "bar".into()),
            ]),
            rtcp_feedback: vec![],
        },
    ]
}

fn media_codecs_vpx() -> Vec<RtpCodecCapability> {
    vec![
        RtpCodecCapability::Video {
            mime_type: MimeTypeVideo::Vp8,
            preferred_payload_type: None,
            clock_rate: NonZeroU32::new(90000).unwrap(),
            parameters: RtpCodecParametersParameters::default(),
            rtcp_feedback: vec![
                RtcpFeedback::Nack,
                RtcpFeedback::NackPli,
                RtcpFeedback::CcmFir,
                RtcpFeedback::GoogRemb,
            ],
        },
        RtpCodecCapability::Video {
            mime_type: MimeTypeVideo::Vp9,
            preferred_payload_type: None,
            clock_rate: NonZeroU32::new(90000).unwrap(),
            parameters: RtpCodecParametersParameters::default(),
            rtcp_feedback: vec![
                RtcpFeedback::Nack,
                RtcpFeedback::NackPli,
                RtcpFeedback::CcmFir,
                RtcpFeedback::GoogRemb,
            ],
        },
    ]
}

fn consumer_device_capabilities_vpx() -> RtpCapabilities {
    RtpCapabilities {
        codecs: vec![
            RtpCodecCapability::Video {
                mime_type: MimeTypeVideo::Vp8,
                preferred_payload_type: Some(101),
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::default(),
                rtcp_feedback: vec![
                    RtcpFeedback::Nack,
                    RtcpFeedback::NackPli,
                    RtcpFeedback::CcmFir,
                    RtcpFeedback::GoogRemb,
                ],
            },
            RtpCodecCapability::Video {
                mime_type: MimeTypeVideo::Vp9,
                preferred_payload_type: Some(102),
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::default(),
                rtcp_feedback: vec![
                    RtcpFeedback::Nack,
                    RtcpFeedback::NackPli,
                    RtcpFeedback::CcmFir,
                    RtcpFeedback::GoogRemb,
                ],
            },
        ],
        header_extensions: vec![],
    }
}

fn vp9_svc_producer_options() -> ProducerOptions {
    let mut options = ProducerOptions::new(
        MediaKind::Video,
        RtpParameters {
            mid: Some("VIDEOSVC".to_string()),
            codecs: vec![RtpCodecParameters::Video {
                mime_type: MimeTypeVideo::Vp9,
                payload_type: 96,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::default(),
                rtcp_feedback: vec![
                    RtcpFeedback::Nack,
                    RtcpFeedback::NackPli,
                    RtcpFeedback::CcmFir,
                    RtcpFeedback::GoogRemb,
                ],
            }],
            header_extensions: vec![],
            encodings: vec![RtpEncodingParameters {
                ssrc: Some(33333333),
                scalability_mode: "L3T3".parse().unwrap(),
                ..RtpEncodingParameters::default()
            }],
            rtcp: RtcpParameters {
                cname: Some("FOOBAR".to_string()),
                ..RtcpParameters::default()
            },
            msid: None,
        },
    );

    options.app_data = AppData::new(ProducerAppData { _foo: 1, _bar: "2" });

    options
}

fn vp8_simulcast_producer_options() -> ProducerOptions {
    let mut options = ProducerOptions::new(
        MediaKind::Video,
        RtpParameters {
            mid: Some("VIDEOVP8".to_string()),
            codecs: vec![RtpCodecParameters::Video {
                mime_type: MimeTypeVideo::Vp8,
                payload_type: 96,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::default(),
                rtcp_feedback: vec![
                    RtcpFeedback::Nack,
                    RtcpFeedback::NackPli,
                    RtcpFeedback::CcmFir,
                    RtcpFeedback::GoogRemb,
                ],
            }],
            header_extensions: vec![],
            encodings: vec![
                RtpEncodingParameters {
                    ssrc: Some(44444441),
                    scalability_mode: "L1T5".parse().unwrap(),
                    ..RtpEncodingParameters::default()
                },
                RtpEncodingParameters {
                    ssrc: Some(44444442),
                    scalability_mode: "L1T5".parse().unwrap(),
                    ..RtpEncodingParameters::default()
                },
                RtpEncodingParameters {
                    ssrc: Some(44444443),
                    scalability_mode: "L1T5".parse().unwrap(),
                    ..RtpEncodingParameters::default()
                },
            ],
            rtcp: RtcpParameters {
                cname: Some("FOOBAR".to_string()),
                ..RtcpParameters::default()
            },
            msid: None,
        },
    );

    options.app_data = AppData::new(ProducerAppData { _foo: 1, _bar: "2" });

    options
}

fn audio_producer_options() -> ProducerOptions {
    let mut options = ProducerOptions::new(
        MediaKind::Audio,
        RtpParameters {
            mid: Some("AUDIO".to_string()),
            codecs: vec![RtpCodecParameters::Audio {
                mime_type: MimeTypeAudio::Opus,
                payload_type: 111,
                clock_rate: NonZeroU32::new(48000).unwrap(),
                channels: NonZeroU8::new(2).unwrap(),
                parameters: RtpCodecParametersParameters::from([
                    ("useinbandfec", 1_u32.into()),
                    ("usedtx", 1_u32.into()),
                    ("foo", "222.222".into()),
                    ("bar", "333".into()),
                    ("baz", "".into()),
                ]),
                rtcp_feedback: vec![],
            }],
            header_extensions: vec![
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::Mid,
                    id: 10,
                    encrypt: false,
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::SsrcAudioLevel,
                    id: 12,
                    encrypt: false,
                },
            ],
            encodings: vec![RtpEncodingParameters {
                ssrc: Some(11111111),
                ..RtpEncodingParameters::default()
            }],
            rtcp: RtcpParameters {
                cname: Some("FOOBAR".to_string()),
                ..RtcpParameters::default()
            },
            msid: Some("1111-1111-1111-1111 2222-2222-2222-2222".to_string()),
        },
    );

    options.app_data = AppData::new(ProducerAppData { _foo: 1, _bar: "2" });

    options
}

fn video_producer_options() -> ProducerOptions {
    let mut options = ProducerOptions::new(
        MediaKind::Video,
        RtpParameters {
            mid: Some("VIDEO".to_string()),
            codecs: vec![
                RtpCodecParameters::Video {
                    mime_type: MimeTypeVideo::H264,
                    payload_type: 112,
                    clock_rate: NonZeroU32::new(90000).unwrap(),
                    parameters: RtpCodecParametersParameters::from([
                        ("packetization-mode", 1_u32.into()),
                        ("profile-level-id", "4d0032".into()),
                    ]),
                    rtcp_feedback: vec![
                        RtcpFeedback::Nack,
                        RtcpFeedback::NackPli,
                        RtcpFeedback::GoogRemb,
                    ],
                },
                RtpCodecParameters::Video {
                    mime_type: MimeTypeVideo::Rtx,
                    payload_type: 113,
                    clock_rate: NonZeroU32::new(90000).unwrap(),
                    parameters: RtpCodecParametersParameters::from([("apt", 112u32.into())]),
                    rtcp_feedback: vec![],
                },
            ],
            header_extensions: vec![
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::Mid,
                    id: 10,
                    encrypt: false,
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::VideoOrientation,
                    id: 13,
                    encrypt: false,
                },
            ],
            encodings: vec![
                RtpEncodingParameters {
                    ssrc: Some(22222222),
                    scalability_mode: "L1T5".parse().unwrap(),
                    rtx: Some(RtpEncodingParametersRtx { ssrc: 22222223 }),
                    ..RtpEncodingParameters::default()
                },
                RtpEncodingParameters {
                    ssrc: Some(22222224),
                    scalability_mode: "L1T5".parse().unwrap(),
                    rtx: Some(RtpEncodingParametersRtx { ssrc: 22222225 }),
                    ..RtpEncodingParameters::default()
                },
                RtpEncodingParameters {
                    ssrc: Some(22222226),
                    scalability_mode: "L1T5".parse().unwrap(),
                    rtx: Some(RtpEncodingParametersRtx { ssrc: 22222227 }),
                    ..RtpEncodingParameters::default()
                },
                RtpEncodingParameters {
                    ssrc: Some(22222228),
                    scalability_mode: "L1T5".parse().unwrap(),
                    rtx: Some(RtpEncodingParametersRtx { ssrc: 22222229 }),
                    ..RtpEncodingParameters::default()
                },
            ],
            rtcp: RtcpParameters {
                cname: Some("FOOBAR".to_string()),
                ..RtcpParameters::default()
            },
            msid: None,
        },
    );

    options.app_data = AppData::new(ProducerAppData { _foo: 1, _bar: "2" });

    options
}

fn consumer_device_capabilities() -> RtpCapabilities {
    RtpCapabilities {
        codecs: vec![
            RtpCodecCapability::Audio {
                mime_type: MimeTypeAudio::Opus,
                preferred_payload_type: Some(100),
                clock_rate: NonZeroU32::new(48000).unwrap(),
                channels: NonZeroU8::new(2).unwrap(),
                parameters: RtpCodecParametersParameters::default(),
                rtcp_feedback: vec![RtcpFeedback::Nack],
            },
            RtpCodecCapability::Video {
                mime_type: MimeTypeVideo::H264,
                preferred_payload_type: Some(101),
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::from([
                    ("level-asymmetry-allowed", 1_u32.into()),
                    ("packetization-mode", 1_u32.into()),
                    ("profile-level-id", "4d0032".into()),
                ]),
                rtcp_feedback: vec![
                    RtcpFeedback::Nack,
                    RtcpFeedback::NackPli,
                    RtcpFeedback::CcmFir,
                    RtcpFeedback::GoogRemb,
                ],
            },
            RtpCodecCapability::Video {
                mime_type: MimeTypeVideo::Rtx,
                preferred_payload_type: Some(102),
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::from([("apt", 101_u32.into())]),
                rtcp_feedback: vec![],
            },
        ],
        header_extensions: vec![
            RtpHeaderExtension {
                kind: MediaKind::Audio,
                uri: RtpHeaderExtensionUri::Mid,
                preferred_id: 1,
                preferred_encrypt: false,
                direction: RtpHeaderExtensionDirection::default(),
            },
            RtpHeaderExtension {
                kind: MediaKind::Video,
                uri: RtpHeaderExtensionUri::Mid,
                preferred_id: 1,
                preferred_encrypt: false,
                direction: RtpHeaderExtensionDirection::default(),
            },
            RtpHeaderExtension {
                kind: MediaKind::Video,
                uri: RtpHeaderExtensionUri::RtpStreamId,
                preferred_id: 2,
                preferred_encrypt: false,
                direction: RtpHeaderExtensionDirection::default(),
            },
            RtpHeaderExtension {
                kind: MediaKind::Audio,
                uri: RtpHeaderExtensionUri::AbsSendTime,
                preferred_id: 4,
                preferred_encrypt: false,
                direction: RtpHeaderExtensionDirection::default(),
            },
            RtpHeaderExtension {
                kind: MediaKind::Video,
                uri: RtpHeaderExtensionUri::AbsSendTime,
                preferred_id: 4,
                preferred_encrypt: false,
                direction: RtpHeaderExtensionDirection::default(),
            },
            RtpHeaderExtension {
                kind: MediaKind::Audio,
                uri: RtpHeaderExtensionUri::SsrcAudioLevel,
                preferred_id: 6,
                preferred_encrypt: false,
                direction: RtpHeaderExtensionDirection::default(),
            },
            RtpHeaderExtension {
                kind: MediaKind::Video,
                uri: RtpHeaderExtensionUri::VideoOrientation,
                preferred_id: 8,
                preferred_encrypt: false,
                direction: RtpHeaderExtensionDirection::default(),
            },
        ],
    }
}

// Keeps executor threads running until dropped
struct ExecutorGuard {
    // Silence clippy warnings
    _senders: Vec<async_oneshot::Sender<()>>,
}

impl ExecutorGuard {
    fn new(_senders: Vec<async_oneshot::Sender<()>>) -> Self {
        Self { _senders }
    }
}

fn create_executor() -> (ExecutorGuard, Arc<Executor<'static>>) {
    let executor = Arc::new(Executor::new());
    let thread_count = 4;

    let senders = (0..thread_count)
        .map(|_| {
            let (tx, rx) = async_oneshot::oneshot::<()>();

            thread::Builder::new()
                .name("ex-mediasoup-worker".into())
                .spawn({
                    let executor = Arc::clone(&executor);

                    move || {
                        future::block_on(executor.run(async move {
                            let _ = rx.await;
                        }));
                    }
                })
                .unwrap();

            tx
        })
        .collect();

    (ExecutorGuard::new(senders), executor)
}

async fn init() -> (
    ExecutorGuard,
    Worker,
    Router,
    WebRtcTransport,
    WebRtcTransport,
) {
    init_with_media_codecs(media_codecs()).await
}

async fn init_with_media_codecs(
    media_codecs: Vec<RtpCodecCapability>,
) -> (
    ExecutorGuard,
    Worker,
    Router,
    WebRtcTransport,
    WebRtcTransport,
) {
    {
        let mut builder = env_logger::builder();
        if env::var(env_logger::DEFAULT_FILTER_ENV).is_err() {
            builder.filter_level(log::LevelFilter::Off);
        }
        let _ = builder.is_test(true).try_init();
    }

    let (executor_guard, executor) = create_executor();
    // Use multi-threaded executor in this module as a regression test for the crashes we had before
    let worker_manager = WorkerManager::with_executor(executor);

    let worker = worker_manager
        .create_worker(WorkerSettings::default())
        .await
        .expect("Failed to create worker");

    let router = worker
        .create_router(RouterOptions::new(media_codecs))
        .await
        .expect("Failed to create router");

    let transport_options =
        WebRtcTransportOptions::new(WebRtcTransportListenInfos::new(ListenInfo {
            protocol: Protocol::Udp,
            ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
            announced_address: None,
            expose_internal_ip: false,
            port: None,
            port_range: None,
            flags: None,
            send_buffer_size: None,
            recv_buffer_size: None,
            tcp_validation_timeout_ms: None,
        }));

    let transport_1 = router
        .create_webrtc_transport(transport_options.clone())
        .await
        .expect("Failed to create transport1");

    let transport_2 = router
        .create_webrtc_transport(transport_options)
        .await
        .expect("Failed to create transport2");

    (executor_guard, worker, router, transport_1, transport_2)
}

#[test]
fn consume_succeeds() {
    future::block_on(async move {
        let (_executor_guard, _worker, router, transport_1, transport_2) = init().await;

        let audio_producer = transport_1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let video_producer = transport_1
            .produce(video_producer_options())
            .await
            .expect("Failed to produce video");

        video_producer
            .pause()
            .await
            .expect("Failed to pause video producer");

        let new_consumer_count = Arc::new(AtomicUsize::new(0));

        transport_2
            .on_new_consumer({
                let new_consumer_count = Arc::clone(&new_consumer_count);

                Arc::new(move |_consumer| {
                    new_consumer_count.fetch_add(1, Ordering::SeqCst);
                })
            })
            .detach();

        let consumer_device_capabilities = consumer_device_capabilities();

        let audio_consumer;
        {
            assert!(router.can_consume(&audio_producer.id(), &consumer_device_capabilities));

            audio_consumer = transport_2
                .consume({
                    let mut options = ConsumerOptions::new(
                        audio_producer.id(),
                        consumer_device_capabilities.clone(),
                    );
                    options.app_data = AppData::new(ConsumerAppData { baz: "LOL" });
                    options
                })
                .await
                .expect("Failed to consume audio");

            assert_eq!(new_consumer_count.load(Ordering::SeqCst), 1);
            assert_eq!(audio_consumer.producer_id(), audio_producer.id());
            assert!(!audio_consumer.closed());
            assert_eq!(audio_consumer.kind(), MediaKind::Audio);
            assert_eq!(audio_consumer.rtp_parameters().mid, Some("0".to_string()));
            assert_eq!(
                audio_consumer.rtp_parameters().codecs,
                vec![RtpCodecParameters::Audio {
                    mime_type: MimeTypeAudio::Opus,
                    payload_type: 100,
                    clock_rate: NonZeroU32::new(48000).unwrap(),
                    channels: NonZeroU8::new(2).unwrap(),
                    parameters: RtpCodecParametersParameters::from([
                        ("useinbandfec", 1_u32.into()),
                        ("usedtx", 1_u32.into()),
                        ("foo", "222.222".into()),
                        ("bar", "333".into()),
                        ("baz", "".into()),
                    ]),
                    rtcp_feedback: vec![],
                }]
            );
            assert_eq!(
                audio_consumer.rtp_parameters().msid,
                Some("1111-1111-1111-1111 2222-2222-2222-2222".to_string())
            );
            assert_eq!(audio_consumer.r#type(), ConsumerType::Simple);
            assert!(!audio_consumer.paused());
            assert!(!audio_consumer.producer_paused());
            assert_eq!(audio_consumer.priority(), 1);
            assert_eq!(
                audio_consumer.score(),
                ConsumerScore {
                    score: 10,
                    producer_score: 0,
                    producer_scores: vec![0]
                }
            );
            assert_eq!(audio_consumer.preferred_layers(), None);
            assert_eq!(audio_consumer.current_layers(), None);
            assert_eq!(
                audio_consumer
                    .app_data()
                    .downcast_ref::<ConsumerAppData>()
                    .unwrap()
                    .baz,
                "LOL"
            );

            let router_dump = router.dump().await.expect("Failed to get router dump");

            assert_eq!(router_dump.map_producer_id_consumer_ids, {
                let mut map = HashedMap::default();
                map.insert(audio_producer.id(), {
                    let mut set = HashedSet::default();
                    set.insert(audio_consumer.id());
                    set
                });
                map.insert(video_producer.id(), HashedSet::default());
                map
            });

            let transport_2_dump = transport_2
                .dump()
                .await
                .expect("Failed to get transport 2 dump");

            assert_eq!(transport_2_dump.producer_ids, vec![]);
            assert_eq!(transport_2_dump.consumer_ids, vec![audio_consumer.id()]);
        }

        let video_consumer;
        {
            assert!(router.can_consume(&video_producer.id(), &consumer_device_capabilities));

            video_consumer = transport_2
                .consume({
                    let mut options = ConsumerOptions::new(
                        video_producer.id(),
                        consumer_device_capabilities.clone(),
                    );
                    options.paused = true;
                    options.preferred_layers = Some(ConsumerLayers {
                        spatial_layer: 12,
                        temporal_layer: Some(0),
                    });
                    options.app_data = AppData::new(ConsumerAppData { baz: "LOL" });
                    options
                })
                .await
                .expect("Failed to consume video");

            assert_eq!(new_consumer_count.load(Ordering::SeqCst), 2);
            assert_eq!(video_consumer.producer_id(), video_producer.id());
            assert!(!video_consumer.closed());
            assert_eq!(video_consumer.kind(), MediaKind::Video);
            assert_eq!(video_consumer.rtp_parameters().mid, Some("1".to_string()));
            assert_eq!(
                video_consumer.rtp_parameters().codecs,
                vec![
                    RtpCodecParameters::Video {
                        mime_type: MimeTypeVideo::H264,
                        payload_type: 103,
                        clock_rate: NonZeroU32::new(90000).unwrap(),
                        parameters: RtpCodecParametersParameters::from([
                            ("packetization-mode", 1_u32.into()),
                            ("profile-level-id", "4d0032".into()),
                        ]),
                        rtcp_feedback: vec![
                            RtcpFeedback::Nack,
                            RtcpFeedback::NackPli,
                            RtcpFeedback::CcmFir,
                            RtcpFeedback::GoogRemb,
                        ],
                    },
                    RtpCodecParameters::Video {
                        mime_type: MimeTypeVideo::Rtx,
                        payload_type: 104,
                        clock_rate: NonZeroU32::new(90000).unwrap(),
                        parameters: RtpCodecParametersParameters::from([("apt", 103u32.into())]),
                        rtcp_feedback: vec![],
                    },
                ]
            );
            assert_eq!(video_consumer.rtp_parameters().msid, None);
            assert_eq!(video_consumer.r#type(), ConsumerType::Simulcast);
            assert!(video_consumer.paused());
            assert!(video_consumer.producer_paused());
            assert_eq!(video_consumer.priority(), 1);
            assert_eq!(
                video_consumer.score(),
                ConsumerScore {
                    score: 10,
                    producer_score: 0,
                    producer_scores: vec![0, 0, 0, 0]
                }
            );
            assert_eq!(
                video_consumer.preferred_layers(),
                Some(ConsumerLayers {
                    spatial_layer: 3,
                    temporal_layer: Some(0)
                })
            );
            assert_eq!(video_consumer.current_layers(), None);
            assert_eq!(
                video_consumer
                    .app_data()
                    .downcast_ref::<ConsumerAppData>()
                    .unwrap()
                    .baz,
                "LOL"
            );

            video_consumer
                .get_stats()
                .await
                .expect("Failed to get consumer stats");

            let router_dump = router.dump().await.expect("Failed to get router dump");

            assert_eq!(router_dump.map_producer_id_consumer_ids, {
                let mut map = HashedMap::default();
                map.insert(audio_producer.id(), {
                    let mut set = HashedSet::default();
                    set.insert(audio_consumer.id());
                    set
                });
                map.insert(video_producer.id(), {
                    let mut set = HashedSet::default();
                    set.insert(video_consumer.id());
                    set
                });
                map
            });

            let mut transport_2_dump = transport_2
                .dump()
                .await
                .expect("Failed to get transport 2 dump");

            assert_eq!(transport_2_dump.producer_ids, vec![]);
            {
                transport_2_dump.consumer_ids.sort();
                let mut expected_consumer_ids = vec![audio_consumer.id(), video_consumer.id()];
                expected_consumer_ids.sort();
                assert_eq!(transport_2_dump.consumer_ids, expected_consumer_ids);
            }
        }

        let video_pipe_consumer;
        {
            assert!(router.can_consume(&video_producer.id(), &consumer_device_capabilities));

            video_pipe_consumer = transport_2
                .consume({
                    let mut options = ConsumerOptions::new(
                        video_producer.id(),
                        consumer_device_capabilities.clone(),
                    );
                    options.pipe = true;
                    options
                })
                .await
                .expect("Failed to consume video");

            assert_eq!(new_consumer_count.load(Ordering::SeqCst), 3);
            assert_eq!(video_pipe_consumer.producer_id(), video_producer.id());
            assert!(!video_pipe_consumer.closed());
            assert_eq!(video_pipe_consumer.kind(), MediaKind::Video);
            assert_eq!(video_pipe_consumer.rtp_parameters().mid, None);
            assert_eq!(
                video_pipe_consumer.rtp_parameters().codecs,
                vec![
                    RtpCodecParameters::Video {
                        mime_type: MimeTypeVideo::H264,
                        payload_type: 103,
                        clock_rate: NonZeroU32::new(90000).unwrap(),
                        parameters: RtpCodecParametersParameters::from([
                            ("packetization-mode", 1_u32.into()),
                            ("profile-level-id", "4d0032".into()),
                        ]),
                        rtcp_feedback: vec![
                            RtcpFeedback::Nack,
                            RtcpFeedback::NackPli,
                            RtcpFeedback::CcmFir,
                            RtcpFeedback::GoogRemb,
                        ],
                    },
                    RtpCodecParameters::Video {
                        mime_type: MimeTypeVideo::Rtx,
                        payload_type: 104,
                        clock_rate: NonZeroU32::new(90000).unwrap(),
                        parameters: RtpCodecParametersParameters::from([("apt", 103u32.into())]),
                        rtcp_feedback: vec![],
                    },
                ]
            );
            assert_eq!(video_pipe_consumer.r#type(), ConsumerType::Pipe);
            assert!(!video_pipe_consumer.paused());
            assert!(video_pipe_consumer.producer_paused());
            assert_eq!(video_pipe_consumer.priority(), 1);
            assert_eq!(
                video_pipe_consumer.score(),
                ConsumerScore {
                    score: 10,
                    producer_score: 10,
                    producer_scores: vec![0, 0, 0, 0]
                },
            );
            assert_eq!(video_pipe_consumer.preferred_layers(), None);
            assert_eq!(video_pipe_consumer.current_layers(), None);
            assert_eq!(
                video_pipe_consumer.app_data().downcast_ref::<()>().unwrap(),
                &(),
            );
            video_pipe_consumer
                .get_stats()
                .await
                .expect("Failed to get consumer stats");

            let router_dump = router.dump().await.expect("Failed to get router dump");

            assert_eq!(router_dump.map_producer_id_consumer_ids, {
                let mut map = HashedMap::default();
                map.insert(audio_producer.id(), {
                    let mut set = HashedSet::default();
                    set.insert(audio_consumer.id());
                    set
                });
                map.insert(video_producer.id(), {
                    let mut set = HashedSet::default();
                    set.insert(video_consumer.id());
                    set.insert(video_pipe_consumer.id());
                    set
                });
                map
            });

            let mut transport_2_dump = transport_2
                .dump()
                .await
                .expect("Failed to get transport 2 dump");

            assert_eq!(transport_2_dump.producer_ids, vec![]);
            {
                transport_2_dump.consumer_ids.sort();
                let mut expected_consumer_ids = vec![
                    audio_consumer.id(),
                    video_consumer.id(),
                    video_pipe_consumer.id(),
                ];
                expected_consumer_ids.sort();
                assert_eq!(transport_2_dump.consumer_ids, expected_consumer_ids);
            }
        }
    });
}

#[test]
fn consume_with_unknown_producer_id_fails() {
    future::block_on(async move {
        let (_executor_guard, _worker, _router, _transport_1, transport_2) = init().await;

        let unknown_producer_id: ProducerId =
            "12345678-1234-1234-1234-123456789012".parse().unwrap();

        assert!(matches!(
            transport_2
                .consume(ConsumerOptions::new(
                    unknown_producer_id,
                    consumer_device_capabilities(),
                ))
                .await,
            Err(ConsumeError::ProducerNotFound(id)) if id == unknown_producer_id
        ));
    });
}

#[test]
fn consume_with_enable_rtx_succeeds() {
    future::block_on(async move {
        let (_executor_guard, _worker, _router, transport_1, transport_2) = init().await;

        let audio_producer = transport_1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let consumer_device_capabilities = consumer_device_capabilities();

        let audio_consumer = transport_2
            .consume({
                let mut options =
                    ConsumerOptions::new(audio_producer.id(), consumer_device_capabilities.clone());
                options.enable_rtx = Some(true);
                options
            })
            .await
            .expect("Failed to consume audio");

        assert_eq!(audio_consumer.kind(), MediaKind::Audio);
        assert_eq!(audio_consumer.rtp_parameters().mid, Some("0".to_string()));
        assert_eq!(
            audio_consumer.rtp_parameters().codecs,
            vec![RtpCodecParameters::Audio {
                mime_type: MimeTypeAudio::Opus,
                payload_type: 100,
                clock_rate: NonZeroU32::new(48000).unwrap(),
                channels: NonZeroU8::new(2).unwrap(),
                parameters: RtpCodecParametersParameters::from([
                    ("useinbandfec", 1_u32.into()),
                    ("usedtx", 1_u32.into()),
                    ("foo", "222.222".into()),
                    ("bar", "333".into()),
                    ("baz", "".into()),
                ]),
                rtcp_feedback: vec![RtcpFeedback::Nack],
            }]
        );
    });
}

#[test]
fn consumer_with_user_defined_mid() {
    future::block_on(async move {
        let (_executor_guard, _worker, _router, transport_1, transport_2) = init().await;

        let producer_1 = transport_1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let consumer_2_1 = transport_2
            .consume(ConsumerOptions::new(
                producer_1.id(),
                consumer_device_capabilities(),
            ))
            .await
            .expect("Failed to consume audio");
        assert_eq!(
            consumer_2_1.rtp_parameters().mid,
            Some("0".to_string()),
            "MID automatically assigned to sequential number"
        );

        let consumer_2_2 = transport_2
            .consume({
                let mut options =
                    ConsumerOptions::new(producer_1.id(), consumer_device_capabilities());
                options.mid = Some("some-mid".to_owned());
                options
            })
            .await
            .expect("Failed to consume audio");
        assert_eq!(
            consumer_2_2.rtp_parameters().mid,
            Some("some-mid".to_string()),
            "MID is assigned to user-provided value"
        );

        let consumer_2_3 = transport_2
            .consume(ConsumerOptions::new(
                producer_1.id(),
                consumer_device_capabilities(),
            ))
            .await
            .expect("Failed to consume audio");
        assert_eq!(
            consumer_2_3.rtp_parameters().mid,
            Some("1".to_string()),
            "MID automatically assigned to next sequential number"
        );
    })
}

#[test]
fn consumer_with_pipe_uses_given_mid_and_without_it_has_no_mid_nor_mid_header_extension() {
    future::block_on(async move {
        let (_executor_guard, _worker, _router, transport_1, transport_2) = init().await;

        let producer_1 = transport_1
            .produce(video_producer_options())
            .await
            .expect("Failed to produce video");

        let consumer_2_1 = transport_2
            .consume({
                let mut options =
                    ConsumerOptions::new(producer_1.id(), consumer_device_capabilities());
                options.mid = Some("some-mid".to_owned());
                options.pipe = true;
                options
            })
            .await
            .expect("Failed to consume video");
        assert_eq!(
            consumer_2_1.rtp_parameters().mid,
            Some("some-mid".to_string()),
            "MID is assigned to user-provided value"
        );
        assert!(
            consumer_2_1
                .rtp_parameters()
                .header_extensions
                .iter()
                .any(|ext| ext.uri == RtpHeaderExtensionUri::Mid),
            "MID header extension is announced"
        );
        assert_eq!(
            consumer_2_1
                .dump()
                .await
                .expect("Failed to dump consumer")
                .rtp_parameters
                .mid,
            Some("some-mid".to_string()),
            "Worker got the user-provided MID"
        );

        let consumer_2_2 = transport_2
            .consume({
                let mut options =
                    ConsumerOptions::new(producer_1.id(), consumer_device_capabilities());
                options.pipe = true;
                options
            })
            .await
            .expect("Failed to consume video");
        assert_eq!(
            consumer_2_2.rtp_parameters().mid,
            None,
            "No MID automatically assigned"
        );
        assert!(
            !consumer_2_2
                .rtp_parameters()
                .header_extensions
                .iter()
                .any(|ext| ext.uri == RtpHeaderExtensionUri::Mid),
            "MID header extension is not announced"
        );
        assert_eq!(
            consumer_2_2
                .dump()
                .await
                .expect("Failed to dump consumer")
                .rtp_parameters
                .mid,
            None,
            "Worker got no MID"
        );
    })
}

#[test]
fn consume_treats_empty_mid_as_no_mid() {
    future::block_on(async move {
        let (_executor_guard, _worker, _router, transport_1, transport_2) = init().await;

        let audio_producer = transport_1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let video_producer = transport_1
            .produce(video_producer_options())
            .await
            .expect("Failed to produce video");

        let audio_consumer_1 = transport_2
            .consume(ConsumerOptions::new(
                audio_producer.id(),
                consumer_device_capabilities(),
            ))
            .await
            .expect("Failed to consume audio");
        assert_eq!(
            audio_consumer_1.rtp_parameters().mid,
            Some("0".to_string()),
            "MID automatically assigned to sequential number"
        );

        let audio_consumer_2 = transport_2
            .consume({
                let mut options =
                    ConsumerOptions::new(audio_producer.id(), consumer_device_capabilities());
                options.mid = Some(String::new());
                options
            })
            .await
            .expect("Failed to consume audio");
        assert_eq!(
            audio_consumer_2.rtp_parameters().mid,
            Some("1".to_string()),
            "MID automatically assigned to next sequential number"
        );

        let video_pipe_consumer = transport_2
            .consume({
                let mut options =
                    ConsumerOptions::new(video_producer.id(), consumer_device_capabilities());
                options.mid = Some(String::new());
                options.pipe = true;
                options
            })
            .await
            .expect("Failed to consume video");
        assert_eq!(
            video_pipe_consumer.rtp_parameters().mid,
            None,
            "No MID assigned"
        );
        assert!(
            !video_pipe_consumer
                .rtp_parameters()
                .header_extensions
                .iter()
                .any(|ext| ext.uri == RtpHeaderExtensionUri::Mid),
            "MID header extension is not announced"
        );
        assert_eq!(
            video_pipe_consumer
                .dump()
                .await
                .expect("Failed to dump consumer")
                .rtp_parameters
                .mid,
            None,
            "Worker got no MID"
        );
    })
}

#[test]
fn weak() {
    future::block_on(async move {
        let (_executor_guard, _worker, _router, transport_1, transport_2) = init().await;

        let producer = transport_1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let consumer = transport_2
            .consume({
                let mut options =
                    ConsumerOptions::new(producer.id(), consumer_device_capabilities());
                options.app_data = AppData::new(ConsumerAppData { baz: "LOL" });
                options
            })
            .await
            .expect("Failed to consume audio");

        let weak_consumer = consumer.downgrade();

        assert!(weak_consumer.upgrade().is_some());

        drop(consumer);

        assert!(weak_consumer.upgrade().is_none());
    });
}

#[test]
fn consume_incompatible_rtp_capabilities() {
    future::block_on(async move {
        let (_executor_guard, _worker, router, transport_1, transport_2) = init().await;

        let audio_producer = transport_1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        {
            let incompatible_device_capabilities = RtpCapabilities {
                codecs: vec![RtpCodecCapability::Audio {
                    mime_type: MimeTypeAudio::Isac,
                    preferred_payload_type: Some(100),
                    clock_rate: NonZeroU32::new(32_000).unwrap(),
                    channels: NonZeroU8::new(1).unwrap(),
                    parameters: RtpCodecParametersParameters::default(),
                    rtcp_feedback: vec![],
                }],
                header_extensions: vec![],
            };

            assert!(!router.can_consume(&audio_producer.id(), &incompatible_device_capabilities));

            assert!(matches!(
                transport_2
                    .consume(ConsumerOptions::new(
                        audio_producer.id(),
                        incompatible_device_capabilities,
                    ))
                    .await,
                Err(ConsumeError::BadConsumerRtpParameters(_))
            ));
        }

        {
            let invalid_device_capabilities = RtpCapabilities {
                codecs: vec![],
                header_extensions: vec![],
            };

            assert!(!router.can_consume(&audio_producer.id(), &invalid_device_capabilities));

            assert!(matches!(
                transport_2
                    .consume(ConsumerOptions::new(
                        audio_producer.id(),
                        invalid_device_capabilities,
                    ))
                    .await,
                Err(ConsumeError::BadConsumerRtpParameters(_))
            ));
        }
    });
}

#[test]
fn dump_succeeds() {
    future::block_on(async move {
        let (_executor_guard, _worker, _router, transport_1, transport_2) = init().await;

        let audio_producer = transport_1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let video_producer = transport_1
            .produce(video_producer_options())
            .await
            .expect("Failed to produce video");

        video_producer
            .pause()
            .await
            .expect("Failed to pause video producer");

        let consumer_device_capabilities = consumer_device_capabilities();

        {
            let audio_consumer = transport_2
                .consume(ConsumerOptions::new(
                    audio_producer.id(),
                    consumer_device_capabilities.clone(),
                ))
                .await
                .expect("Failed to consume audio");

            let dump = audio_consumer
                .dump()
                .await
                .expect("Audio consumer dump failed");

            assert_eq!(dump.id, audio_consumer.id());
            assert_eq!(dump.producer_id, audio_consumer.producer_id());
            assert_eq!(dump.kind, audio_consumer.kind());
            assert_eq!(
                dump.rtp_parameters.codecs,
                vec![RtpCodecParameters::Audio {
                    mime_type: MimeTypeAudio::Opus,
                    payload_type: 100,
                    clock_rate: NonZeroU32::new(48000).unwrap(),
                    channels: NonZeroU8::new(2).unwrap(),
                    parameters: RtpCodecParametersParameters::from([
                        ("useinbandfec", 1_u32.into()),
                        ("usedtx", 1_u32.into()),
                        ("foo", "222.222".into()),
                        ("bar", "333".into()),
                        ("baz", "".into()),
                    ]),
                    rtcp_feedback: vec![],
                }],
            );
            assert_eq!(
                dump.rtp_parameters.header_extensions,
                vec![
                    RtpHeaderExtensionParameters {
                        uri: RtpHeaderExtensionUri::Mid,
                        id: 1,
                        encrypt: false,
                    },
                    RtpHeaderExtensionParameters {
                        uri: RtpHeaderExtensionUri::SsrcAudioLevel,
                        id: 6,
                        encrypt: false,
                    },
                ],
            );
            assert_eq!(
                dump.rtp_parameters.encodings,
                vec![RtpEncodingParameters {
                    codec_payload_type: Some(100),
                    rtx: None,
                    dtx: None,
                    scalability_mode: ScalabilityMode::None,
                    ssrc: audio_consumer
                        .rtp_parameters()
                        .encodings
                        .first()
                        .unwrap()
                        .ssrc,
                    rid: None,
                    max_bitrate: None,
                }],
            );
            assert_eq!(dump.r#type, ConsumerType::Simple);
            assert_eq!(
                dump.consumable_rtp_encodings,
                audio_producer
                    .consumable_rtp_parameters()
                    .encodings
                    .iter()
                    .map(|encoding| RtpEncodingParameters {
                        ssrc: encoding.ssrc,
                        rid: None,
                        codec_payload_type: None,
                        rtx: None,
                        max_bitrate: None,
                        dtx: None,
                        scalability_mode: ScalabilityMode::None,
                    })
                    .collect::<Vec<_>>()
            );
        }

        {
            let video_consumer = transport_2
                .consume({
                    let mut options =
                        ConsumerOptions::new(video_producer.id(), consumer_device_capabilities);
                    options.paused = true;
                    options.preferred_layers = Some(ConsumerLayers {
                        spatial_layer: 12,
                        temporal_layer: None,
                    });
                    options
                })
                .await
                .expect("Failed to consume video");

            let dump = video_consumer
                .dump()
                .await
                .expect("Video consumer dump failed");

            assert_eq!(dump.id, video_consumer.id());
            assert_eq!(dump.producer_id, video_consumer.producer_id());
            assert_eq!(dump.kind, video_consumer.kind());
            assert_eq!(
                dump.rtp_parameters.codecs,
                vec![
                    RtpCodecParameters::Video {
                        mime_type: MimeTypeVideo::H264,
                        payload_type: 103,
                        clock_rate: NonZeroU32::new(90000).unwrap(),
                        parameters: RtpCodecParametersParameters::from([
                            ("packetization-mode", 1_u32.into()),
                            ("profile-level-id", "4d0032".into()),
                        ]),
                        rtcp_feedback: vec![
                            RtcpFeedback::Nack,
                            RtcpFeedback::NackPli,
                            RtcpFeedback::CcmFir,
                            RtcpFeedback::GoogRemb,
                        ],
                    },
                    RtpCodecParameters::Video {
                        mime_type: MimeTypeVideo::Rtx,
                        payload_type: 104,
                        clock_rate: NonZeroU32::new(90000).unwrap(),
                        parameters: RtpCodecParametersParameters::from([("apt", 103u32.into())]),
                        rtcp_feedback: vec![],
                    }
                ],
            );
            assert_eq!(
                dump.rtp_parameters.header_extensions,
                vec![
                    RtpHeaderExtensionParameters {
                        uri: RtpHeaderExtensionUri::Mid,
                        id: 1,
                        encrypt: false,
                    },
                    RtpHeaderExtensionParameters {
                        uri: RtpHeaderExtensionUri::AbsSendTime,
                        id: 4,
                        encrypt: false,
                    },
                    RtpHeaderExtensionParameters {
                        uri: RtpHeaderExtensionUri::VideoOrientation,
                        id: 8,
                        encrypt: false,
                    },
                ],
            );
            assert_eq!(
                dump.rtp_parameters.encodings,
                vec![RtpEncodingParameters {
                    codec_payload_type: Some(103),
                    ssrc: video_consumer
                        .rtp_parameters()
                        .encodings
                        .first()
                        .unwrap()
                        .ssrc,
                    rtx: video_consumer
                        .rtp_parameters()
                        .encodings
                        .first()
                        .unwrap()
                        .rtx,
                    dtx: None,
                    scalability_mode: "L4T5".parse().unwrap(),
                    rid: None,
                    max_bitrate: None,
                }],
            );
            assert_eq!(dump.r#type, ConsumerType::Simulcast);
            assert_eq!(
                dump.consumable_rtp_encodings,
                video_producer
                    .consumable_rtp_parameters()
                    .encodings
                    .iter()
                    .map(|encoding| RtpEncodingParameters {
                        ssrc: encoding.ssrc,
                        rid: None,
                        codec_payload_type: None,
                        rtx: None,
                        max_bitrate: None,
                        dtx: None,
                        scalability_mode: "L1T5".parse().unwrap(),
                    })
                    .collect::<Vec<_>>()
            );
            assert_eq!(dump.supported_codec_payload_types, vec![103]);
            assert!(dump.paused);
            assert!(dump.producer_paused);
            assert_eq!(dump.priority, 1);
        }
    });
}

#[test]
fn get_stats_succeeds() {
    future::block_on(async move {
        let (_executor_guard, _worker, router, transport_1, transport_2) = init().await;

        let consumer_device_capabilities = consumer_device_capabilities();

        {
            let audio_producer = transport_1
                .produce(audio_producer_options())
                .await
                .expect("Failed to produce audio");

            let audio_consumer = transport_2
                .consume(ConsumerOptions::new(
                    audio_producer.id(),
                    consumer_device_capabilities.clone(),
                ))
                .await
                .expect("Failed to consume audio");

            let stats = audio_consumer
                .get_stats()
                .await
                .expect("Audio consumer get_stats failed");

            let [Stats::OutboundRtp(outbound_rtp_stats), Stats::Codec(codec_stats)] =
                stats.as_slice()
            else {
                panic!("Wrong stats: {stats:?}");
            };

            assert_eq!(
                outbound_rtp_stats,
                &OutboundRtpStats {
                    id: outbound_rtp_stats.id.clone(),
                    timestamp: outbound_rtp_stats.timestamp,
                    ssrc: audio_consumer.rtp_parameters().encodings[0].ssrc.unwrap(),
                    kind: MediaKind::Audio,
                    transport_id: outbound_rtp_stats.transport_id.clone(),
                    codec_id: outbound_rtp_stats.codec_id.clone(),
                    remote_id: None,
                    mid: audio_consumer.rtp_parameters().mid.clone(),
                    rid: None,
                    rtx_ssrc: None,
                    active: false,
                    scalability_mode: None,
                    last_packet_sent_timestamp: None,
                    voice_activity_flag: None,
                    packets_sent: 0,
                    bytes_sent: 0,
                    header_bytes_sent: 0,
                    retransmitted_packets_sent: 0,
                    retransmitted_bytes_sent: 0,
                    nack_count: 0,
                    pli_count: 0,
                    fir_count: 0,
                    score: outbound_rtp_stats.score,
                    bitrate: 0,
                }
            );

            assert_eq!(
                codec_stats,
                &CodecStats {
                    id: codec_stats.id.clone(),
                    timestamp: codec_stats.timestamp,
                    transport_id: codec_stats.transport_id.clone(),
                    payload_type: 100,
                    mime_type: MimeType::Audio(MimeTypeAudio::Opus),
                    clock_rate: 48000,
                    channels: Some(2),
                    sdp_fmtp_line: Some("bar=333;baz=;foo=222.222;usedtx=1;useinbandfec=1".to_string()),
                }
            );

            assert_eq!(outbound_rtp_stats.codec_id, codec_stats.id);
            assert_eq!(outbound_rtp_stats.transport_id, codec_stats.transport_id);
        }

        {
            let video_producer = transport_1
                .produce(video_producer_options())
                .await
                .expect("Failed to produce video");

            video_producer
                .pause()
                .await
                .expect("Failed to pause video producer");

            let video_consumer = transport_2
                .consume({
                    let mut options = ConsumerOptions::new(
                        video_producer.id(),
                        consumer_device_capabilities.clone(),
                    );
                    options.paused = true;
                    options.preferred_layers = Some(ConsumerLayers {
                        spatial_layer: 12,
                        temporal_layer: None,
                    });
                    options
                })
                .await
                .expect("Failed to consume video");

            let stats = video_consumer
                .get_stats()
                .await
                .expect("Video consumer get_stats failed");

            let [Stats::OutboundRtp(outbound_rtp_stats), Stats::Codec(codec_stats)] =
                stats.as_slice()
            else {
                panic!("Wrong stats: {stats:?}");
            };

            assert_eq!(
                outbound_rtp_stats,
                &OutboundRtpStats {
                    id: outbound_rtp_stats.id.clone(),
                    timestamp: outbound_rtp_stats.timestamp,
                    ssrc: video_consumer.rtp_parameters().encodings[0].ssrc.unwrap(),
                    kind: MediaKind::Video,
                    transport_id: outbound_rtp_stats.transport_id.clone(),
                    codec_id: outbound_rtp_stats.codec_id.clone(),
                    remote_id: None,
                    mid: video_consumer.rtp_parameters().mid.clone(),
                    rid: None,
                    rtx_ssrc: video_consumer.rtp_parameters().encodings[0]
                        .rtx
                        .map(|rtx| rtx.ssrc),
                    active: false,
                    scalability_mode: outbound_rtp_stats.scalability_mode.clone(),
                    last_packet_sent_timestamp: None,
                    voice_activity_flag: None,
                    packets_sent: 0,
                    bytes_sent: 0,
                    header_bytes_sent: 0,
                    retransmitted_packets_sent: 0,
                    retransmitted_bytes_sent: 0,
                    nack_count: 0,
                    pli_count: 0,
                    fir_count: 0,
                    score: outbound_rtp_stats.score,
                    bitrate: 0,
                }
            );

            assert!(outbound_rtp_stats.rtx_ssrc.is_some());
            assert!(outbound_rtp_stats.scalability_mode.is_some());

            assert_eq!(
                codec_stats,
                &CodecStats {
                    id: codec_stats.id.clone(),
                    timestamp: codec_stats.timestamp,
                    transport_id: codec_stats.transport_id.clone(),
                    payload_type: 103,
                    mime_type: MimeType::Video(MimeTypeVideo::H264),
                    clock_rate: 90000,
                    channels: None,
                    sdp_fmtp_line: Some("packetization-mode=1;profile-level-id=4d0032".to_string()),
                }
            );

            assert_eq!(outbound_rtp_stats.codec_id, codec_stats.id);
            assert_eq!(outbound_rtp_stats.transport_id, codec_stats.transport_id);
        }

        {
            let direct_transport = router
                .create_direct_transport(DirectTransportOptions::default())
                .await
                .expect("Failed to create Direct transport");

            let direct_audio_producer = direct_transport
                .produce(ProducerOptions::new(
                    MediaKind::Audio,
                    RtpParameters {
                        mid: None,
                        codecs: vec![RtpCodecParameters::Audio {
                            mime_type: MimeTypeAudio::Opus,
                            payload_type: 1,
                            clock_rate: NonZeroU32::new(48000).unwrap(),
                            channels: NonZeroU8::new(2).unwrap(),
                            parameters: RtpCodecParametersParameters::default(),
                            rtcp_feedback: vec![],
                        }],
                        header_extensions: vec![],
                        encodings: vec![RtpEncodingParameters {
                            ssrc: Some(5),
                            ..RtpEncodingParameters::default()
                        }],
                        rtcp: RtcpParameters {
                            cname: Some("audio-rtp".to_string()),
                            ..RtcpParameters::default()
                        },
                        msid: None,
                    },
                ))
                .await
                .expect("Failed to produce audio");

            let direct_audio_consumer = direct_transport
                .consume(ConsumerOptions::new(
                    direct_audio_producer.id(),
                    consumer_device_capabilities,
                ))
                .await
                .expect("Failed to consume audio");

            let consumer_ssrc = direct_audio_consumer.rtp_parameters().encodings[0]
                .ssrc
                .unwrap();

            let (tx, rx) = async_oneshot::oneshot::<Vec<u8>>();
            let _handler = direct_audio_consumer.on_rtp({
                let tx = Mutex::new(Some(tx));

                move |packet| {
                    if let Some(mut tx) = tx.lock().take() {
                        let _ = tx.send(packet.to_vec());
                    }
                }
            });

            let Producer::Direct(direct_producer) = &direct_audio_producer else {
                panic!("Expected a direct producer");
            };

            direct_producer
                .send(create_rtp_packet(5, 1, 8, 4, Some(&[0; 10])))
                .expect("Failed to send RTP packet");

            let sent_rtp_packet = rx.await.expect("Failed to receive RTP packet");

            // The remote-inbound-rtp stats object only exists once the Consumer
            // has received a Receiver Report.
            direct_transport
                .send_rtcp(create_rtcp_receiver_report_packet(
                    1234,
                    consumer_ssrc,
                    0,
                    0,
                    u32::from(u16::from_be_bytes([sent_rtp_packet[2], sent_rtp_packet[3]])),
                    10,
                    0,
                    0,
                ))
                .expect("Failed to send RTCP packet");

            let stats = direct_audio_consumer
                .get_stats()
                .await
                .expect("Direct audio consumer get_stats failed");

            let [Stats::OutboundRtp(outbound_rtp_stats), Stats::RemoteInboundRtp(remote_inbound_rtp_stats), Stats::Codec(codec_stats)] =
                stats.as_slice()
            else {
                panic!("Wrong stats: {stats:?}");
            };

            assert_eq!(outbound_rtp_stats.ssrc, consumer_ssrc);
            assert_eq!(
                outbound_rtp_stats.remote_id.as_ref(),
                Some(&remote_inbound_rtp_stats.id)
            );
            assert!(outbound_rtp_stats.active);
            assert_eq!(outbound_rtp_stats.packets_sent, 1);
            assert_eq!(outbound_rtp_stats.bytes_sent, 10);
            assert_eq!(
                outbound_rtp_stats.header_bytes_sent,
                sent_rtp_packet.len() as u64 - 10
            );
            assert!(outbound_rtp_stats.last_packet_sent_timestamp.is_some());

            assert_eq!(
                remote_inbound_rtp_stats,
                &RemoteInboundRtpStats {
                    id: remote_inbound_rtp_stats.id.clone(),
                    timestamp: remote_inbound_rtp_stats.timestamp,
                    ssrc: consumer_ssrc,
                    kind: MediaKind::Audio,
                    transport_id: remote_inbound_rtp_stats.transport_id.clone(),
                    codec_id: remote_inbound_rtp_stats.codec_id.clone(),
                    local_id: remote_inbound_rtp_stats.local_id.clone(),
                    packets_received: 1,
                    packets_lost: 0,
                    fraction_lost: 0.0,
                    reports_received: 1,
                    jitter: 10.0 / 48000.0,
                    round_trip_time: None,
                    total_round_trip_time: None,
                    round_trip_time_measurements: None,
                }
            );

            assert_eq!(remote_inbound_rtp_stats.local_id, outbound_rtp_stats.id);
            assert_eq!(remote_inbound_rtp_stats.codec_id, codec_stats.id);
            assert_eq!(
                remote_inbound_rtp_stats.transport_id,
                codec_stats.transport_id
            );
        }
    });
}

#[test]
fn pause_resume_succeeds() {
    future::block_on(async move {
        let (_executor_guard, _worker, _router, transport_1, transport_2) = init().await;

        let audio_producer = transport_1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let audio_consumer = transport_2
            .consume(ConsumerOptions::new(
                audio_producer.id(),
                consumer_device_capabilities(),
            ))
            .await
            .expect("Failed to consume audio");

        {
            audio_consumer
                .pause()
                .await
                .expect("Failed to pause consumer");

            let dump = audio_consumer.dump().await.expect("Consumer dump failed");

            assert!(dump.paused);
        }

        {
            audio_consumer
                .resume()
                .await
                .expect("Failed to resume consumer");

            let dump = audio_consumer.dump().await.expect("Consumer dump failed");

            assert!(!dump.paused);
        }
    });
}

#[test]
fn set_preferred_layers_succeeds() {
    future::block_on(async move {
        let (_executor_guard, _worker, _router, transport_1, transport_2) = init().await;

        let consumer_device_capabilities = consumer_device_capabilities();

        {
            let audio_producer = transport_1
                .produce(audio_producer_options())
                .await
                .expect("Failed to produce audio");

            let audio_consumer = transport_2
                .consume(ConsumerOptions::new(
                    audio_producer.id(),
                    consumer_device_capabilities.clone(),
                ))
                .await
                .expect("Failed to consume audio");

            audio_consumer
                .set_preferred_layers(ConsumerLayers {
                    spatial_layer: 1,
                    temporal_layer: Some(1),
                })
                .await
                .expect("Failed to set preferred layers consumer");

            assert_eq!(audio_consumer.preferred_layers(), None);
        }

        {
            let video_producer = transport_1
                .produce(video_producer_options())
                .await
                .expect("Failed to produce audio");

            let video_consumer = transport_2
                .consume({
                    let mut options =
                        ConsumerOptions::new(video_producer.id(), consumer_device_capabilities);
                    options.paused = true;
                    options.preferred_layers = Some(ConsumerLayers {
                        spatial_layer: 12,
                        temporal_layer: None,
                    });
                    options
                })
                .await
                .expect("Failed to consume video");

            video_consumer
                .set_preferred_layers(ConsumerLayers {
                    spatial_layer: 2,
                    temporal_layer: Some(3),
                })
                .await
                .expect("Failed to set preferred layers consumer");

            assert_eq!(
                video_consumer.preferred_layers(),
                Some(ConsumerLayers {
                    spatial_layer: 2,
                    temporal_layer: Some(3),
                })
            );

            video_consumer
                .set_preferred_layers(ConsumerLayers {
                    spatial_layer: 3,
                    temporal_layer: None,
                })
                .await
                .expect("Failed to set preferred layers consumer");

            assert_eq!(
                video_consumer.preferred_layers(),
                Some(ConsumerLayers {
                    spatial_layer: 3,
                    temporal_layer: Some(4),
                })
            );

            video_consumer
                .set_preferred_layers(ConsumerLayers {
                    spatial_layer: 3,
                    temporal_layer: Some(0),
                })
                .await
                .expect("Failed to set preferred layers consumer");

            assert_eq!(
                video_consumer.preferred_layers(),
                Some(ConsumerLayers {
                    spatial_layer: 3,
                    temporal_layer: Some(0),
                })
            );

            video_consumer
                .set_preferred_layers(ConsumerLayers {
                    spatial_layer: 66,
                    temporal_layer: Some(66),
                })
                .await
                .expect("Failed to set preferred layers consumer");

            assert_eq!(
                video_consumer.preferred_layers(),
                Some(ConsumerLayers {
                    spatial_layer: 3,
                    temporal_layer: Some(4),
                })
            );
        }
    });
}

#[test]
fn consume_svc_honors_preferred_layers() {
    future::block_on(async move {
        let (_executor_guard, _worker, router, transport_1, transport_2) =
            init_with_media_codecs(media_codecs_vpx()).await;

        let device_capabilities = consumer_device_capabilities_vpx();

        let svc_producer = transport_1
            .produce(vp9_svc_producer_options())
            .await
            .expect("Failed to produce VP9 SVC video");

        assert!(router.can_consume(&svc_producer.id(), &device_capabilities));

        let svc_consumer = transport_2
            .consume({
                let mut options =
                    ConsumerOptions::new(svc_producer.id(), device_capabilities.clone());
                options.paused = true;
                options.preferred_layers = Some(ConsumerLayers {
                    spatial_layer: 1,
                    temporal_layer: Some(0),
                });
                options
            })
            .await
            .expect("Failed to consume VP9 SVC video");

        assert_eq!(svc_consumer.r#type(), ConsumerType::Svc);
        assert_eq!(
            svc_consumer.preferred_layers(),
            Some(ConsumerLayers {
                spatial_layer: 1,
                temporal_layer: Some(0),
            })
        );

        // Out-of-range spatial and temporal layers are clamped to the max.
        let svc_consumer_clamped = transport_2
            .consume({
                let mut options =
                    ConsumerOptions::new(svc_producer.id(), device_capabilities.clone());
                options.paused = true;
                options.preferred_layers = Some(ConsumerLayers {
                    spatial_layer: 9,
                    temporal_layer: Some(9),
                });
                options
            })
            .await
            .expect("Failed to consume VP9 SVC video (clamped)");

        assert_eq!(
            svc_consumer_clamped.preferred_layers(),
            Some(ConsumerLayers {
                spatial_layer: 2,
                temporal_layer: Some(2),
            })
        );

        // When no temporal layer is given it defaults to the max temporal layer.
        let svc_consumer_no_temporal = transport_2
            .consume({
                let mut options =
                    ConsumerOptions::new(svc_producer.id(), device_capabilities.clone());
                options.paused = true;
                options.preferred_layers = Some(ConsumerLayers {
                    spatial_layer: 1,
                    temporal_layer: None,
                });
                options
            })
            .await
            .expect("Failed to consume VP9 SVC video (no temporal)");

        assert_eq!(
            svc_consumer_no_temporal.preferred_layers(),
            Some(ConsumerLayers {
                spatial_layer: 1,
                temporal_layer: Some(2),
            })
        );
    });
}

#[test]
fn consume_simulcast_honors_preferred_layers() {
    future::block_on(async move {
        let (_executor_guard, _worker, router, transport_1, transport_2) =
            init_with_media_codecs(media_codecs_vpx()).await;

        let device_capabilities = consumer_device_capabilities_vpx();

        let simulcast_producer = transport_1
            .produce(vp8_simulcast_producer_options())
            .await
            .expect("Failed to produce VP8 simulcast video");

        assert!(router.can_consume(&simulcast_producer.id(), &device_capabilities));

        let simulcast_consumer = transport_2
            .consume({
                let mut options =
                    ConsumerOptions::new(simulcast_producer.id(), device_capabilities.clone());
                options.paused = true;
                options.preferred_layers = Some(ConsumerLayers {
                    spatial_layer: 1,
                    temporal_layer: Some(0),
                });
                options
            })
            .await
            .expect("Failed to consume VP8 simulcast video");

        assert_eq!(simulcast_consumer.r#type(), ConsumerType::Simulcast);
        assert_eq!(
            simulcast_consumer.preferred_layers(),
            Some(ConsumerLayers {
                spatial_layer: 1,
                temporal_layer: Some(0),
            })
        );

        // Out-of-range spatial layer is clamped to the max (2 = number of encodings - 1).
        let simulcast_consumer_clamped = transport_2
            .consume({
                let mut options =
                    ConsumerOptions::new(simulcast_producer.id(), device_capabilities.clone());
                options.paused = true;
                options.preferred_layers = Some(ConsumerLayers {
                    spatial_layer: 9,
                    temporal_layer: Some(9),
                });
                options
            })
            .await
            .expect("Failed to consume VP8 simulcast video (clamped)");

        assert_eq!(
            simulcast_consumer_clamped.preferred_layers(),
            Some(ConsumerLayers {
                spatial_layer: 2,
                temporal_layer: Some(4),
            })
        );
    });
}

#[test]
fn consume_single_encoding_no_temporal_is_simple() {
    future::block_on(async move {
        let (_executor_guard, _worker, router, transport_1, transport_2) =
            init_with_media_codecs(media_codecs_vpx()).await;

        let device_capabilities = consumer_device_capabilities_vpx();

        let producer = transport_1
            .produce(ProducerOptions::new(
                MediaKind::Video,
                RtpParameters {
                    mid: None,
                    codecs: vec![RtpCodecParameters::Video {
                        mime_type: MimeTypeVideo::Vp8,
                        payload_type: 96,
                        clock_rate: NonZeroU32::new(90000).unwrap(),
                        parameters: RtpCodecParametersParameters::default(),
                        rtcp_feedback: vec![RtcpFeedback::Nack, RtcpFeedback::NackPli],
                    }],
                    header_extensions: vec![],
                    encodings: vec![RtpEncodingParameters {
                        ssrc: Some(11111111),
                        ..RtpEncodingParameters::default()
                    }],
                    rtcp: RtcpParameters {
                        cname: Some("test".to_string()),
                        ..RtcpParameters::default()
                    },
                    msid: None,
                },
            ))
            .await
            .expect("Failed to produce single-encoding no temporal video");

        assert!(router.can_consume(&producer.id(), &device_capabilities));

        let consumer = transport_2
            .consume(ConsumerOptions::new(producer.id(), device_capabilities))
            .await
            .expect("Failed to consume single-encoding no temporal video");

        assert_eq!(consumer.r#type(), ConsumerType::Simple);
    });
}

#[test]
fn consume_single_encoding_temporal_is_svc() {
    future::block_on(async move {
        let (_executor_guard, _worker, router, transport_1, transport_2) =
            init_with_media_codecs(media_codecs_vpx()).await;

        let device_capabilities = consumer_device_capabilities_vpx();

        let producer = transport_1
            .produce(ProducerOptions::new(
                MediaKind::Video,
                RtpParameters {
                    mid: None,
                    codecs: vec![RtpCodecParameters::Video {
                        mime_type: MimeTypeVideo::Vp8,
                        payload_type: 96,
                        clock_rate: NonZeroU32::new(90000).unwrap(),
                        parameters: RtpCodecParametersParameters::default(),
                        rtcp_feedback: vec![RtcpFeedback::Nack, RtcpFeedback::NackPli],
                    }],
                    header_extensions: vec![],
                    encodings: vec![RtpEncodingParameters {
                        ssrc: Some(11111111),
                        scalability_mode: "L1T3".parse().unwrap(),
                        ..RtpEncodingParameters::default()
                    }],
                    rtcp: RtcpParameters {
                        cname: Some("test".to_string()),
                        ..RtcpParameters::default()
                    },
                    msid: None,
                },
            ))
            .await
            .expect("Failed to produce single-encoding temporal video");

        assert!(router.can_consume(&producer.id(), &device_capabilities));

        let consumer = transport_2
            .consume(ConsumerOptions::new(producer.id(), device_capabilities))
            .await
            .expect("Failed to consume single-encoding temporal video");

        assert_eq!(consumer.r#type(), ConsumerType::Svc);
    });
}

#[test]
fn consume_multiple_encoding_is_simulcast() {
    future::block_on(async move {
        let (_executor_guard, _worker, router, transport_1, transport_2) =
            init_with_media_codecs(media_codecs_vpx()).await;

        let device_capabilities = consumer_device_capabilities_vpx();

        let producer = transport_1
            .produce(ProducerOptions::new(
                MediaKind::Video,
                RtpParameters {
                    mid: None,
                    codecs: vec![RtpCodecParameters::Video {
                        mime_type: MimeTypeVideo::Vp8,
                        payload_type: 96,
                        clock_rate: NonZeroU32::new(90000).unwrap(),
                        parameters: RtpCodecParametersParameters::default(),
                        rtcp_feedback: vec![RtcpFeedback::Nack, RtcpFeedback::NackPli],
                    }],
                    header_extensions: vec![],
                    encodings: vec![
                        RtpEncodingParameters {
                            ssrc: Some(11111111),
                            ..RtpEncodingParameters::default()
                        },
                        RtpEncodingParameters {
                            ssrc: Some(22222222),
                            ..RtpEncodingParameters::default()
                        },
                    ],
                    rtcp: RtcpParameters {
                        cname: Some("test".to_string()),
                        ..RtcpParameters::default()
                    },
                    msid: None,
                },
            ))
            .await
            .expect("Failed to produce multiple-encoding video");

        assert!(router.can_consume(&producer.id(), &device_capabilities));

        let consumer = transport_2
            .consume(ConsumerOptions::new(producer.id(), device_capabilities))
            .await
            .expect("Failed to consume multiple-encoding video");

        assert_eq!(consumer.r#type(), ConsumerType::Simulcast);
    });
}

#[test]
fn set_unset_priority_succeeds() {
    future::block_on(async move {
        let (_executor_guard, _worker, _router, transport_1, transport_2) = init().await;

        let video_producer = transport_1
            .produce(video_producer_options())
            .await
            .expect("Failed to produce audio");

        let video_consumer = transport_2
            .consume({
                let mut options =
                    ConsumerOptions::new(video_producer.id(), consumer_device_capabilities());
                options.paused = true;
                options.preferred_layers = Some(ConsumerLayers {
                    spatial_layer: 12,
                    temporal_layer: None,
                });
                options
            })
            .await
            .expect("Failed to consume video");

        video_consumer
            .set_priority(2)
            .await
            .expect("Failed to ser priority");

        assert_eq!(video_consumer.priority(), 2);

        video_consumer
            .unset_priority()
            .await
            .expect("Failed to ser priority");

        assert_eq!(video_consumer.priority(), 1);
    });
}

#[test]
fn producer_pause_resume_events() {
    future::block_on(async move {
        let (_executor_guard, _worker, _router, transport_1, transport_2) = init().await;

        let audio_producer = transport_1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let audio_consumer = transport_2
            .consume(ConsumerOptions::new(
                audio_producer.id(),
                consumer_device_capabilities(),
            ))
            .await
            .expect("Failed to consume audio");

        {
            let (tx, rx) = async_oneshot::oneshot::<()>();
            let _handler = audio_consumer.on_producer_pause({
                let tx = Mutex::new(Some(tx));

                move || {
                    let _ = tx.lock().take().unwrap().send(());
                }
            });
            audio_producer
                .pause()
                .await
                .expect("Failed to pause producer");
            rx.await.expect("Failed to receive producer paused event");

            assert!(!audio_consumer.paused());
            assert!(audio_consumer.producer_paused());
        }

        {
            let (tx, rx) = async_oneshot::oneshot::<()>();
            let _handler = audio_consumer.on_producer_resume({
                let tx = Mutex::new(Some(tx));

                move || {
                    let _ = tx.lock().take().unwrap().send(());
                }
            });
            audio_producer
                .resume()
                .await
                .expect("Failed to pause producer");
            rx.await.expect("Failed to receive producer paused event");

            assert!(!audio_consumer.paused());
            assert!(!audio_consumer.producer_paused());
        }
    });
}

#[test]
fn close_event() {
    future::block_on(async move {
        let (_executor_guard, _worker, router, transport_1, transport_2) = init().await;

        let audio_producer = transport_1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let audio_consumer = transport_2
            .consume(ConsumerOptions::new(
                audio_producer.id(),
                consumer_device_capabilities(),
            ))
            .await
            .expect("Failed to consume audio");

        {
            let (mut tx, rx) = async_oneshot::oneshot::<()>();
            let _handler = audio_consumer.on_close(move || {
                let _ = tx.send(());
            });
            drop(audio_consumer);

            rx.await.expect("Failed to receive close event");
        }

        // Drop is async, give consumer a bit of time to finish
        Timer::after(Duration::from_millis(200)).await;

        {
            let dump = router.dump().await.expect("Failed to dump router");

            assert_eq!(dump.map_producer_id_consumer_ids, {
                let mut map = HashedMap::default();
                map.insert(audio_producer.id(), HashedSet::default());
                map
            });
            assert_eq!(dump.map_consumer_id_producer_id, HashedMap::default());
        }

        {
            let dump = transport_2.dump().await.expect("Failed to dump transport");

            assert_eq!(dump.producer_ids, vec![]);
            assert_eq!(dump.consumer_ids, vec![]);
        }
    });
}
