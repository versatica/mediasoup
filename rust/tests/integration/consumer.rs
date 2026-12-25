use crate::test_utils::{create_rtcp_receiver_report_packet, create_rtp_packet};
use futures_lite::future;
use mediasoup::prelude::*;
use parking_lot::Mutex;
use std::env;
use std::net::{IpAddr, Ipv4Addr};
use std::num::{NonZeroU32, NonZeroU8};
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Arc;

#[derive(Debug, PartialEq)]
struct ProducerAppData {
    foo: u8,
    bar: &'static str,
}

#[derive(Debug, PartialEq)]
struct ConsumerAppData {
    baz: &'static str,
}

struct Context {
    worker: Worker,
    router: Router,
    _webrtc_transport1: WebRtcTransport,
    webrtc_transport2: WebRtcTransport,
    audio_producer: Producer,
    video_producer: Producer,
}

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
            parameters: RtpCodecParametersParameters::from([("foo", "bar".into())]),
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
                ("foo", "bar".into()),
            ]),
            rtcp_feedback: vec![],
        },
    ]
}

fn audio_codec_parameters() -> RtpCodecParametersParameters {
    RtpCodecParametersParameters::from([
        ("useinbandfec", 1_u32.into()),
        ("usedtx", 1_u32.into()),
        ("foo", 222.222.into()),
        ("bar", "333".into()),
        ("baz", "".into()),
    ])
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
                parameters: audio_codec_parameters(),
                rtcp_feedback: vec![],
            }],
            header_extensions: vec![
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::Mid,
                    id: 10,
                    encrypt: None,
                    parameters: RtpCodecParametersParameters::default(),
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::SsrcAudioLevel,
                    id: 12,
                    encrypt: None,
                    parameters: RtpCodecParametersParameters::default(),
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

    options.app_data = AppData::new(ProducerAppData { foo: 1, bar: "2" });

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
                    parameters: RtpCodecParametersParameters::from([("apt", 112_u32.into())]),
                    rtcp_feedback: vec![],
                },
            ],
            header_extensions: vec![
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::Mid,
                    id: 10,
                    encrypt: None,
                    parameters: RtpCodecParametersParameters::default(),
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::VideoOrientation,
                    id: 13,
                    encrypt: None,
                    parameters: RtpCodecParametersParameters::default(),
                },
            ],
            encodings: [
                (22222222, 22222223),
                (22222224, 22222225),
                (22222226, 22222227),
                (22222228, 22222229),
            ]
            .into_iter()
            .map(|(ssrc, rtx_ssrc)| RtpEncodingParameters {
                ssrc: Some(ssrc),
                scalability_mode: Some("L1T5".to_string()),
                rtx: Some(RtpEncodingParametersRtx { ssrc: rtx_ssrc }),
                ..RtpEncodingParameters::default()
            })
            .collect(),
            rtcp: RtcpParameters {
                cname: Some("FOOBAR".to_string()),
                ..RtcpParameters::default()
            },
            msid: None,
        },
    );

    options.app_data = AppData::new(ProducerAppData { foo: 1, bar: "2" });

    options
}

fn consumer_device_capabilities() -> RtpCapabilities {
    let header_extension =
        |kind: MediaKind, uri: RtpHeaderExtensionUri, preferred_id: u8| RtpHeaderExtension {
            kind,
            uri,
            preferred_id,
            preferred_encrypt: false,
            direction: RtpHeaderExtensionDirection::default(),
        };

    RtpCapabilities {
        codecs: vec![
            RtpCodecCapability::Audio {
                mime_type: MimeTypeAudio::Opus,
                preferred_payload_type: 100,
                clock_rate: NonZeroU32::new(48000).unwrap(),
                channels: NonZeroU8::new(2).unwrap(),
                parameters: RtpCodecParametersParameters::default(),
                rtcp_feedback: vec![RtcpFeedback::Nack],
            },
            RtpCodecCapability::Video {
                mime_type: MimeTypeVideo::H264,
                preferred_payload_type: 101,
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
                preferred_payload_type: 102,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::from([("apt", 101_u32.into())]),
                rtcp_feedback: vec![],
            },
        ],
        header_extensions: vec![
            header_extension(MediaKind::Audio, RtpHeaderExtensionUri::Mid, 1),
            header_extension(MediaKind::Video, RtpHeaderExtensionUri::Mid, 1),
            header_extension(MediaKind::Video, RtpHeaderExtensionUri::RtpStreamId, 2),
            header_extension(MediaKind::Audio, RtpHeaderExtensionUri::AbsSendTime, 4),
            header_extension(MediaKind::Video, RtpHeaderExtensionUri::AbsSendTime, 4),
            header_extension(MediaKind::Audio, RtpHeaderExtensionUri::SsrcAudioLevel, 6),
            header_extension(MediaKind::Video, RtpHeaderExtensionUri::VideoOrientation, 8),
        ],
    }
}

fn vpx_rtcp_feedback() -> Vec<RtcpFeedback> {
    vec![
        RtcpFeedback::Nack,
        RtcpFeedback::NackPli,
        RtcpFeedback::CcmFir,
        RtcpFeedback::GoogRemb,
    ]
}

fn vpx_media_codecs() -> Vec<RouterRtpCodecCapability> {
    vec![
        RouterRtpCodecCapability::Video {
            mime_type: MimeTypeVideo::Vp8,
            preferred_payload_type: None,
            clock_rate: NonZeroU32::new(90000).unwrap(),
            parameters: RtpCodecParametersParameters::default(),
            rtcp_feedback: vpx_rtcp_feedback(),
        },
        RouterRtpCodecCapability::Video {
            mime_type: MimeTypeVideo::Vp9,
            preferred_payload_type: None,
            clock_rate: NonZeroU32::new(90000).unwrap(),
            parameters: RtpCodecParametersParameters::default(),
            rtcp_feedback: vpx_rtcp_feedback(),
        },
    ]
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
                rtcp_feedback: vpx_rtcp_feedback(),
            }],
            header_extensions: vec![],
            encodings: vec![RtpEncodingParameters {
                ssrc: Some(33333333),
                scalability_mode: Some("L3T3".to_string()),
                ..RtpEncodingParameters::default()
            }],
            rtcp: RtcpParameters {
                cname: Some("FOOBAR".to_string()),
                ..RtcpParameters::default()
            },
            msid: None,
        },
    );

    options.app_data = AppData::new(ProducerAppData { foo: 1, bar: "2" });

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
                rtcp_feedback: vpx_rtcp_feedback(),
            }],
            header_extensions: vec![],
            encodings: [44444441, 44444442, 44444443]
                .into_iter()
                .map(|ssrc| RtpEncodingParameters {
                    ssrc: Some(ssrc),
                    scalability_mode: Some("L1T5".to_string()),
                    ..RtpEncodingParameters::default()
                })
                .collect(),
            rtcp: RtcpParameters {
                cname: Some("FOOBAR".to_string()),
                ..RtcpParameters::default()
            },
            msid: None,
        },
    );

    options.app_data = AppData::new(ProducerAppData { foo: 1, bar: "2" });

    options
}

fn vpx_consumer_device_capabilities() -> RtpCapabilities {
    RtpCapabilities {
        codecs: vec![
            RtpCodecCapability::Video {
                mime_type: MimeTypeVideo::Vp8,
                preferred_payload_type: 101,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::default(),
                rtcp_feedback: vpx_rtcp_feedback(),
            },
            RtpCodecCapability::Video {
                mime_type: MimeTypeVideo::Vp9,
                preferred_payload_type: 102,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::default(),
                rtcp_feedback: vpx_rtcp_feedback(),
            },
        ],
        header_extensions: vec![],
    }
}

fn vp8_producer_options(encodings: Vec<RtpEncodingParameters>) -> ProducerOptions {
    ProducerOptions::new(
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
            encodings,
            rtcp: RtcpParameters {
                cname: Some("test".to_string()),
                ..RtcpParameters::default()
            },
            msid: None,
        },
    )
}

fn expected_audio_consumer_codec(rtcp_feedback: Vec<RtcpFeedback>) -> RtpCodecParameters {
    RtpCodecParameters::Audio {
        mime_type: MimeTypeAudio::Opus,
        payload_type: 100,
        clock_rate: NonZeroU32::new(48000).unwrap(),
        channels: NonZeroU8::new(2).unwrap(),
        parameters: audio_codec_parameters(),
        rtcp_feedback,
    }
}

fn expected_video_consumer_codecs() -> Vec<RtpCodecParameters> {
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
            parameters: RtpCodecParametersParameters::from([("apt", 103_u32.into())]),
            rtcp_feedback: vec![],
        },
    ]
}

fn has_mid_header_extension(rtp_parameters: &RtpParameters) -> bool {
    rtp_parameters
        .header_extensions
        .iter()
        .any(|header_extension| header_extension.uri == RtpHeaderExtensionUri::Mid)
}

fn direct_producer(producer: &Producer) -> &DirectProducer {
    match producer {
        Producer::Direct(direct_producer) => direct_producer,
        _ => panic!("Expected direct producer"),
    }
}

fn udp_listen_info() -> TransportListenInfo {
    TransportListenInfo {
        protocol: TransportProtocol::Udp,
        ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
        announced_address: None,
        expose_internal_ip: None,
        port: None,
        port_range: None,
        flags: None,
        send_buffer_size: None,
        recv_buffer_size: None,
        tcp_validation_timeout_ms: None,
    }
}

async fn create_webrtc_transport(router: &Router) -> WebRtcTransport {
    router
        .create_webrtc_transport(WebRtcTransportOptions::new(
            WebRtcTransportListenInfos::new(udp_listen_info()),
        ))
        .await
        .expect("Failed to create WebRTC transport")
}

async fn create_context() -> Context {
    let worker_manager = WorkerManager::new();

    let worker = worker_manager
        .create_worker(WorkerSettings::default())
        .await
        .expect("Failed to create worker");

    let router = worker
        .create_router(RouterOptions::new(media_codecs()))
        .await
        .expect("Failed to create router");

    let webrtc_transport1 = create_webrtc_transport(&router).await;
    let webrtc_transport2 = create_webrtc_transport(&router).await;

    let audio_producer = webrtc_transport1
        .produce(audio_producer_options())
        .await
        .expect("Failed to produce audio");

    let video_producer = webrtc_transport1
        .produce(video_producer_options())
        .await
        .expect("Failed to produce video");

    Context {
        worker,
        router,
        _webrtc_transport1: webrtc_transport1,
        webrtc_transport2,
        audio_producer,
        video_producer,
    }
}

async fn create_vpx_router_and_transports(
    worker: &Worker,
) -> (Router, WebRtcTransport, WebRtcTransport) {
    let router = worker
        .create_router(RouterOptions::new(vpx_media_codecs()))
        .await
        .expect("Failed to create router");

    let transport1 = create_webrtc_transport(&router).await;
    let transport2 = create_webrtc_transport(&router).await;

    (router, transport1, transport2)
}

async fn consume(
    transport: &WebRtcTransport,
    producer: &Producer,
    configure: impl FnOnce(&mut ConsumerOptions),
) -> Result<Consumer, ConsumeError> {
    let mut options = ConsumerOptions::new(producer.id(), consumer_device_capabilities());

    configure(&mut options);

    transport.consume(options).await
}

#[test]
fn consume_succeeds() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;
        let new_consumer_ids = Arc::new(Mutex::new(Vec::<ConsumerId>::new()));

        let _handler = ctx.webrtc_transport2.on_new_consumer(Arc::new({
            let new_consumer_ids = Arc::clone(&new_consumer_ids);

            move |consumer| {
                new_consumer_ids.lock().push(consumer.id());
            }
        }));

        assert!(ctx
            .router
            .can_consume(&ctx.audio_producer.id(), &consumer_device_capabilities()));

        let audio_consumer = consume(&ctx.webrtc_transport2, &ctx.audio_producer, |options| {
            options.app_data = AppData::new(ConsumerAppData { baz: "LOL" });
        })
        .await
        .expect("Failed to consume audio");

        assert_eq!(*new_consumer_ids.lock(), vec![audio_consumer.id()]);
        assert_eq!(audio_consumer.producer_id(), ctx.audio_producer.id());
        assert!(!audio_consumer.closed());
        assert_eq!(audio_consumer.kind(), MediaKind::Audio);
        assert_eq!(audio_consumer.rtp_parameters().mid, Some("0".to_string()));
        assert_eq!(
            audio_consumer.rtp_parameters().codecs,
            vec![expected_audio_consumer_codec(vec![])]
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
                producer_scores: vec![0],
            }
        );
        assert_eq!(audio_consumer.preferred_layers(), None);
        assert_eq!(audio_consumer.current_layers(), None);
        assert_eq!(
            audio_consumer.app_data().downcast_ref::<ConsumerAppData>(),
            Some(&ConsumerAppData { baz: "LOL" }),
        );

        let router_dump1 = ctx.router.dump().await.expect("Failed to dump router");

        assert_eq!(
            router_dump1
                .map_producer_id_consumer_ids
                .get(&ctx.audio_producer.id()),
            Some(&[audio_consumer.id()].into_iter().collect())
        );
        assert_eq!(
            router_dump1
                .map_consumer_id_producer_id
                .get(&audio_consumer.id()),
            Some(&ctx.audio_producer.id())
        );

        let webrtc_transport2_dump1 = ctx
            .webrtc_transport2
            .dump()
            .await
            .expect("Failed to dump WebRTC transport");

        assert_eq!(webrtc_transport2_dump1.id, ctx.webrtc_transport2.id());
        assert_eq!(webrtc_transport2_dump1.producer_ids, vec![]);
        assert_eq!(
            webrtc_transport2_dump1.consumer_ids,
            vec![audio_consumer.id()]
        );

        assert!(ctx
            .router
            .can_consume(&ctx.video_producer.id(), &consumer_device_capabilities()));

        // Pause video_producer.
        ctx.video_producer
            .pause()
            .await
            .expect("Failed to pause video producer");

        let video_consumer = consume(&ctx.webrtc_transport2, &ctx.video_producer, |options| {
            options.paused = true;
            options.preferred_layers = Some(ConsumerLayers {
                spatial_layer: 12,
                temporal_layer: Some(0),
            });
            options.app_data = AppData::new(ConsumerAppData { baz: "LOL" });
        })
        .await
        .expect("Failed to consume video");

        assert_eq!(
            *new_consumer_ids.lock(),
            vec![audio_consumer.id(), video_consumer.id()]
        );
        assert_eq!(video_consumer.producer_id(), ctx.video_producer.id());
        assert!(!video_consumer.closed());
        assert_eq!(video_consumer.kind(), MediaKind::Video);
        assert_eq!(video_consumer.rtp_parameters().mid, Some("1".to_string()));
        assert_eq!(
            video_consumer.rtp_parameters().codecs,
            expected_video_consumer_codecs()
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
                producer_scores: vec![0, 0, 0, 0],
            }
        );
        assert_eq!(
            video_consumer.preferred_layers(),
            Some(ConsumerLayers {
                spatial_layer: 3,
                temporal_layer: Some(0),
            })
        );
        assert_eq!(video_consumer.current_layers(), None);
        assert_eq!(
            video_consumer.app_data().downcast_ref::<ConsumerAppData>(),
            Some(&ConsumerAppData { baz: "LOL" }),
        );

        assert!(ctx
            .router
            .can_consume(&ctx.video_producer.id(), &consumer_device_capabilities()));

        let video_pipe_consumer = consume(&ctx.webrtc_transport2, &ctx.video_producer, |options| {
            options.pipe = true;
        })
        .await
        .expect("Failed to consume video");

        assert_eq!(
            *new_consumer_ids.lock(),
            vec![
                audio_consumer.id(),
                video_consumer.id(),
                video_pipe_consumer.id()
            ]
        );
        assert_eq!(video_pipe_consumer.producer_id(), ctx.video_producer.id());
        assert!(!video_pipe_consumer.closed());
        assert_eq!(video_pipe_consumer.kind(), MediaKind::Video);
        assert_eq!(video_pipe_consumer.rtp_parameters().mid, None);
        assert_eq!(
            video_pipe_consumer.rtp_parameters().codecs,
            expected_video_consumer_codecs()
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
                producer_scores: vec![0, 0, 0, 0],
            }
        );
        assert_eq!(video_pipe_consumer.preferred_layers(), None);
        assert_eq!(video_pipe_consumer.current_layers(), None);
        assert!(video_pipe_consumer
            .app_data()
            .downcast_ref::<()>()
            .is_some());

        let router_dump2 = ctx.router.dump().await.expect("Failed to dump router");

        assert_eq!(
            router_dump2
                .map_producer_id_consumer_ids
                .get(&ctx.audio_producer.id()),
            Some(&[audio_consumer.id()].into_iter().collect())
        );
        assert_eq!(
            router_dump2
                .map_producer_id_consumer_ids
                .get(&ctx.video_producer.id()),
            Some(
                &[video_consumer.id(), video_pipe_consumer.id()]
                    .into_iter()
                    .collect()
            )
        );
        assert_eq!(
            router_dump2
                .map_consumer_id_producer_id
                .get(&audio_consumer.id()),
            Some(&ctx.audio_producer.id())
        );
        assert_eq!(
            router_dump2
                .map_consumer_id_producer_id
                .get(&video_consumer.id()),
            Some(&ctx.video_producer.id())
        );
        assert_eq!(
            router_dump2
                .map_consumer_id_producer_id
                .get(&video_pipe_consumer.id()),
            Some(&ctx.video_producer.id())
        );

        let webrtc_transport2_dump2 = ctx
            .webrtc_transport2
            .dump()
            .await
            .expect("Failed to dump WebRTC transport");

        assert_eq!(webrtc_transport2_dump2.id, ctx.webrtc_transport2.id());
        assert_eq!(webrtc_transport2_dump2.producer_ids, vec![]);

        for consumer_id in [
            audio_consumer.id(),
            video_consumer.id(),
            video_pipe_consumer.id(),
        ] {
            assert!(webrtc_transport2_dump2.consumer_ids.contains(&consumer_id));
        }
    });
}

#[test]
fn consume_with_unknown_producer_id_fails() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;
        let producer_id = ProducerId::new();

        assert!(matches!(
            ctx.webrtc_transport2
                .consume(ConsumerOptions::new(
                    producer_id,
                    consumer_device_capabilities()
                ))
                .await,
            Err(ConsumeError::ProducerNotFound(id)) if id == producer_id
        ));
    });
}

#[test]
fn consume_with_enable_rtx_succeeds() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let audio_consumer2 = consume(&ctx.webrtc_transport2, &ctx.audio_producer, |options| {
            options.enable_rtx = Some(true);
        })
        .await
        .expect("Failed to consume audio");

        assert_eq!(audio_consumer2.kind(), MediaKind::Audio);
        assert_eq!(
            audio_consumer2.rtp_parameters().codecs,
            vec![expected_audio_consumer_codec(vec![RtcpFeedback::Nack])]
        );
    });
}

#[test]
fn consume_with_rtp_override_preserves_wire_ids_and_mid() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;
        let original = consume(&ctx.webrtc_transport2, &ctx.audio_producer, |_| {})
            .await
            .expect("Failed to consume audio");
        let mut parameters = original.rtp_parameters().clone();
        let RtpCodecParameters::Audio { payload_type, .. } = &mut parameters.codecs[0] else {
            panic!("Expected an audio codec");
        };
        *payload_type = 111;
        parameters.mid = Some("wire".into());
        parameters
            .header_extensions
            .iter_mut()
            .find(|ext| ext.uri == RtpHeaderExtensionUri::Mid)
            .expect("Missing MID extension")
            .id = 9;

        let consumer = consume(&ctx.webrtc_transport2, &ctx.audio_producer, |options| {
            options.mid = Some("fallback".into());
            options.rtp_parameters = Some(parameters);
        })
        .await
        .expect("Failed to consume with RTP override");
        let wire = consumer
            .dump()
            .await
            .expect("Failed to dump consumer")
            .rtp_parameters;

        assert_eq!(wire.mid.as_deref(), Some("wire"));
        assert_eq!(wire.codecs[0].payload_type(), 111);
        assert!(wire
            .header_extensions
            .iter()
            .any(|ext| ext.uri == RtpHeaderExtensionUri::Mid && ext.id == 9));
    });
}

#[test]
fn consume_can_be_created_with_user_provided_mid() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let audio_consumer1 = consume(&ctx.webrtc_transport2, &ctx.audio_producer, |_| {})
            .await
            .expect("Failed to consume audio");

        let mid1: u32 = audio_consumer1
            .rtp_parameters()
            .mid
            .as_ref()
            .expect("Missing mid")
            .parse()
            .expect("mid is not a number");

        let audio_consumer2 = consume(&ctx.webrtc_transport2, &ctx.audio_producer, |options| {
            options.mid = Some("some-mid".to_string());
        })
        .await
        .expect("Failed to consume audio");

        assert_eq!(
            audio_consumer2.rtp_parameters().mid,
            Some("some-mid".to_string())
        );

        let audio_consumer3 = consume(&ctx.webrtc_transport2, &ctx.audio_producer, |_| {})
            .await
            .expect("Failed to consume audio");

        let mid3: u32 = audio_consumer3
            .rtp_parameters()
            .mid
            .as_ref()
            .expect("Missing mid")
            .parse()
            .expect("mid is not a number");

        assert_eq!(mid1 + 1, mid3);
    });
}

#[test]
fn consume_with_pipe_uses_the_given_mid_and_without_it_has_no_mid_nor_mid_header_extension() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let video_pipe_consumer1 =
            consume(&ctx.webrtc_transport2, &ctx.video_producer, |options| {
                options.mid = Some("some-mid".to_string());
                options.pipe = true;
            })
            .await
            .expect("Failed to consume video");

        assert_eq!(
            video_pipe_consumer1.rtp_parameters().mid,
            Some("some-mid".to_string())
        );
        assert!(has_mid_header_extension(
            video_pipe_consumer1.rtp_parameters()
        ));
        assert_eq!(
            video_pipe_consumer1
                .dump()
                .await
                .expect("Failed to dump consumer")
                .rtp_parameters
                .mid,
            Some("some-mid".to_string())
        );

        let video_pipe_consumer2 =
            consume(&ctx.webrtc_transport2, &ctx.video_producer, |options| {
                options.pipe = true;
            })
            .await
            .expect("Failed to consume video");

        assert_eq!(video_pipe_consumer2.rtp_parameters().mid, None);
        assert!(!has_mid_header_extension(
            video_pipe_consumer2.rtp_parameters()
        ));
        assert_eq!(
            video_pipe_consumer2
                .dump()
                .await
                .expect("Failed to dump consumer")
                .rtp_parameters
                .mid,
            None
        );
    });
}

#[test]
fn consume_treats_an_empty_mid_as_no_mid() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let audio_consumer1 = consume(&ctx.webrtc_transport2, &ctx.audio_producer, |_| {})
            .await
            .expect("Failed to consume audio");

        let audio_consumer2 = consume(&ctx.webrtc_transport2, &ctx.audio_producer, |options| {
            options.mid = Some(String::new());
        })
        .await
        .expect("Failed to consume audio");

        let mid1: u32 = audio_consumer1
            .rtp_parameters()
            .mid
            .as_ref()
            .expect("Missing mid")
            .parse()
            .expect("mid is not a number");
        let mid2: u32 = audio_consumer2
            .rtp_parameters()
            .mid
            .as_ref()
            .expect("Missing mid")
            .parse()
            .expect("mid is not a number");

        assert_eq!(mid2, mid1 + 1);

        let video_pipe_consumer = consume(&ctx.webrtc_transport2, &ctx.video_producer, |options| {
            options.mid = Some(String::new());
            options.pipe = true;
        })
        .await
        .expect("Failed to consume video");

        assert_eq!(video_pipe_consumer.rtp_parameters().mid, None);
        assert!(!has_mid_header_extension(
            video_pipe_consumer.rtp_parameters()
        ));
        assert_eq!(
            video_pipe_consumer
                .dump()
                .await
                .expect("Failed to dump consumer")
                .rtp_parameters
                .mid,
            None
        );
    });
}

#[test]
fn consume_with_incompatible_rtp_capabilities_fails() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        for invalid_device_capabilities in [
            RtpCapabilities {
                codecs: vec![RtpCodecCapability::Audio {
                    mime_type: MimeTypeAudio::Isac,
                    preferred_payload_type: 100,
                    clock_rate: NonZeroU32::new(32000).unwrap(),
                    channels: NonZeroU8::new(1).unwrap(),
                    parameters: RtpCodecParametersParameters::default(),
                    rtcp_feedback: vec![],
                }],
                header_extensions: vec![],
            },
            RtpCapabilities {
                codecs: vec![],
                header_extensions: vec![],
            },
        ] {
            assert!(!ctx
                .router
                .can_consume(&ctx.audio_producer.id(), &invalid_device_capabilities));
            assert!(matches!(
                ctx.webrtc_transport2
                    .consume(ConsumerOptions::new(
                        ctx.audio_producer.id(),
                        invalid_device_capabilities
                    ))
                    .await,
                Err(ConsumeError::BadConsumerRtpParameters(
                    ConsumerRtpParametersError::NoCompatibleMediaCodecs
                ))
            ));
        }
    });
}

#[test]
fn dump_succeeds() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let audio_consumer = consume(&ctx.webrtc_transport2, &ctx.audio_producer, |_| {})
            .await
            .expect("Failed to consume audio");

        let dump1 = audio_consumer
            .dump()
            .await
            .expect("Failed to dump audio consumer");

        assert_eq!(dump1.id, audio_consumer.id());
        assert_eq!(dump1.producer_id, audio_consumer.producer_id());
        assert_eq!(dump1.kind, audio_consumer.kind());
        assert_eq!(
            dump1.rtp_parameters.codecs,
            vec![expected_audio_consumer_codec(vec![])]
        );
        assert_eq!(
            dump1.rtp_parameters.header_extensions,
            vec![
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::Mid,
                    id: 1,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::SsrcAudioLevel,
                    id: 6,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
            ]
        );
        assert_eq!(dump1.rtp_parameters.encodings.len(), 1);
        assert_eq!(
            dump1.rtp_parameters.encodings[0].codec_payload_type,
            Some(100)
        );
        assert_eq!(
            dump1.rtp_parameters.encodings[0].ssrc,
            audio_consumer.rtp_parameters().encodings[0].ssrc
        );
        assert_eq!(
            dump1.rtp_parameters.msid,
            Some("1111-1111-1111-1111 2222-2222-2222-2222".to_string())
        );
        assert_eq!(dump1.r#type, ConsumerType::Simple);
        assert_eq!(dump1.consumable_rtp_encodings.len(), 1);
        assert_eq!(
            dump1.consumable_rtp_encodings[0].ssrc,
            ctx.audio_producer.consumable_rtp_parameters().encodings[0].ssrc
        );
        assert_eq!(dump1.supported_codec_payload_types, vec![100]);
        assert!(!dump1.paused);
        assert!(!dump1.producer_paused);
        assert_eq!(dump1.priority, 1);

        let video_consumer = consume(&ctx.webrtc_transport2, &ctx.video_producer, |options| {
            options.paused = true;
        })
        .await
        .expect("Failed to consume video");

        let dump2 = video_consumer
            .dump()
            .await
            .expect("Failed to dump video consumer");

        assert_eq!(dump2.id, video_consumer.id());
        assert_eq!(dump2.producer_id, video_consumer.producer_id());
        assert_eq!(dump2.kind, video_consumer.kind());
        assert_eq!(dump2.rtp_parameters.codecs.len(), 2);
        assert_eq!(
            dump2.rtp_parameters.codecs[0],
            expected_video_consumer_codecs()[0]
        );
        assert_eq!(
            dump2.rtp_parameters.header_extensions,
            vec![
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::Mid,
                    id: 1,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::AbsSendTime,
                    id: 4,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::VideoOrientation,
                    id: 8,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
            ]
        );
        assert_eq!(dump2.rtp_parameters.encodings.len(), 1);
        assert_eq!(
            dump2.rtp_parameters.encodings[0].codec_payload_type,
            Some(103)
        );
        assert_eq!(
            dump2.rtp_parameters.encodings[0].ssrc,
            video_consumer.rtp_parameters().encodings[0].ssrc
        );
        assert_eq!(
            dump2.rtp_parameters.encodings[0].rtx,
            video_consumer.rtp_parameters().encodings[0].rtx
        );
        assert_eq!(
            dump2.rtp_parameters.encodings[0].scalability_mode,
            Some("L4T5".to_string())
        );
        assert_eq!(dump2.rtp_parameters.msid, None);
        assert_eq!(dump2.consumable_rtp_encodings.len(), 4);

        for (consumable_rtp_encoding, producer_consumable_encoding) in dump2
            .consumable_rtp_encodings
            .iter()
            .zip(&ctx.video_producer.consumable_rtp_parameters().encodings)
        {
            assert_eq!(
                consumable_rtp_encoding.ssrc,
                producer_consumable_encoding.ssrc
            );
            assert_eq!(
                consumable_rtp_encoding.scalability_mode,
                Some("L1T5".to_string())
            );
        }

        assert_eq!(dump2.supported_codec_payload_types, vec![103]);
        assert!(dump2.paused);
        assert!(!dump2.producer_paused);
        assert_eq!(dump2.priority, 1);
    });
}

#[test]
fn get_stats_succeeds() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let audio_consumer = consume(&ctx.webrtc_transport2, &ctx.audio_producer, |_| {})
            .await
            .expect("Failed to consume audio");

        let audio_stats = audio_consumer
            .get_stats()
            .await
            .expect("Failed to get stats on audio consumer");

        let [Stats::OutboundRtp(audio_outbound_rtp_stats), Stats::Codec(audio_codec_stats)] =
            audio_stats.as_slice()
        else {
            panic!("Unexpected stats: {audio_stats:?}");
        };

        assert_eq!(
            audio_outbound_rtp_stats,
            &OutboundRtpStats {
                id: audio_outbound_rtp_stats.id.clone(),
                timestamp: audio_outbound_rtp_stats.timestamp,
                ssrc: audio_consumer.rtp_parameters().encodings[0].ssrc.unwrap(),
                kind: MediaKind::Audio,
                transport_id: audio_outbound_rtp_stats.transport_id.clone(),
                codec_id: audio_outbound_rtp_stats.codec_id.clone(),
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
                packets_discarded_on_send: 0,
                bytes_discarded_on_send: 0,
                nack_count: 0,
                pli_count: 0,
                fir_count: 0,
                score: audio_outbound_rtp_stats.score,
                send_bitrate: 0,
            }
        );
        assert_eq!(
            audio_codec_stats,
            &CodecStats {
                id: audio_codec_stats.id.clone(),
                timestamp: audio_codec_stats.timestamp,
                transport_id: audio_codec_stats.transport_id.clone(),
                payload_type: 100,
                mime_type: MimeType::Audio(MimeTypeAudio::Opus),
                clock_rate: 48000,
                channels: Some(2),
                sdp_fmtp_line: Some("bar=333;baz=;foo=222.222;usedtx=1;useinbandfec=1".to_string()),
            }
        );

        let video_consumer = consume(&ctx.webrtc_transport2, &ctx.video_producer, |_| {})
            .await
            .expect("Failed to consume video");

        let video_stats = video_consumer
            .get_stats()
            .await
            .expect("Failed to get stats on video consumer");

        let [Stats::OutboundRtp(video_outbound_rtp_stats), Stats::Codec(video_codec_stats)] =
            video_stats.as_slice()
        else {
            panic!("Unexpected stats: {video_stats:?}");
        };

        assert!(video_outbound_rtp_stats.scalability_mode.is_some());
        assert_eq!(
            video_outbound_rtp_stats,
            &OutboundRtpStats {
                id: video_outbound_rtp_stats.id.clone(),
                timestamp: video_outbound_rtp_stats.timestamp,
                ssrc: video_consumer.rtp_parameters().encodings[0].ssrc.unwrap(),
                kind: MediaKind::Video,
                transport_id: video_outbound_rtp_stats.transport_id.clone(),
                codec_id: video_outbound_rtp_stats.codec_id.clone(),
                remote_id: None,
                mid: video_consumer.rtp_parameters().mid.clone(),
                rid: None,
                rtx_ssrc: Some(
                    video_consumer.rtp_parameters().encodings[0]
                        .rtx
                        .as_ref()
                        .unwrap()
                        .ssrc
                ),
                active: false,
                scalability_mode: video_outbound_rtp_stats.scalability_mode.clone(),
                last_packet_sent_timestamp: None,
                voice_activity_flag: None,
                packets_sent: 0,
                bytes_sent: 0,
                header_bytes_sent: 0,
                retransmitted_packets_sent: 0,
                retransmitted_bytes_sent: 0,
                packets_discarded_on_send: 0,
                bytes_discarded_on_send: 0,
                nack_count: 0,
                pli_count: 0,
                fir_count: 0,
                score: video_outbound_rtp_stats.score,
                send_bitrate: 0,
            }
        );
        assert_eq!(
            video_codec_stats,
            &CodecStats {
                id: video_codec_stats.id.clone(),
                timestamp: video_codec_stats.timestamp,
                transport_id: video_codec_stats.transport_id.clone(),
                payload_type: 103,
                mime_type: MimeType::Video(MimeTypeVideo::H264),
                clock_rate: 90000,
                channels: None,
                sdp_fmtp_line: Some("packetization-mode=1;profile-level-id=4d0032".to_string()),
            }
        );

        let direct_transport = ctx
            .router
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
                consumer_device_capabilities(),
            ))
            .await
            .expect("Failed to consume audio");

        let consumer_ssrc = direct_audio_consumer.rtp_parameters().encodings[0]
            .ssrc
            .unwrap();
        let (rtp_tx, rtp_rx) = async_oneshot::oneshot::<Vec<u8>>();

        let _handler = direct_audio_consumer.on_rtp({
            let rtp_tx = Mutex::new(Some(rtp_tx));

            move |packet| {
                if let Some(mut rtp_tx) = rtp_tx.lock().take() {
                    let _ = rtp_tx.send(packet.to_vec());
                }
            }
        });

        direct_producer(&direct_audio_producer)
            .send(create_rtp_packet(5, 1, 8, 4, Some(&[0; 10])))
            .expect("Failed to send RTP packet");

        let sent_rtp_packet = rtp_rx.await.expect("Failed to receive RTP packet");

        // The remote-inbound-rtp stats object only exists once the Consumer has received a
        // Receiver Report.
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
            .expect("Failed to get stats on direct audio consumer");

        let [Stats::OutboundRtp(outbound_rtp_stats), Stats::RemoteInboundRtp(remote_inbound_rtp_stats), Stats::Codec(codec_stats)] =
            stats.as_slice()
        else {
            panic!("Unexpected stats: {stats:?}");
        };

        assert_eq!(outbound_rtp_stats.ssrc, consumer_ssrc);
        assert!(outbound_rtp_stats.remote_id.is_some());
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
        assert_eq!(
            outbound_rtp_stats.remote_id.as_ref(),
            Some(&remote_inbound_rtp_stats.id)
        );
        assert_eq!(remote_inbound_rtp_stats.local_id, outbound_rtp_stats.id);
        assert_eq!(remote_inbound_rtp_stats.codec_id, codec_stats.id);
        assert_eq!(
            remote_inbound_rtp_stats.transport_id,
            codec_stats.transport_id
        );
    });
}

#[test]
fn pause_and_resume_succeed() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let audio_consumer = consume(&ctx.webrtc_transport2, &ctx.audio_producer, |_| {})
            .await
            .expect("Failed to consume audio");

        let pause_count = Arc::new(AtomicUsize::new(0));
        let resume_count = Arc::new(AtomicUsize::new(0));

        let _pause_handler = audio_consumer.on_pause({
            let pause_count = Arc::clone(&pause_count);

            move || {
                pause_count.fetch_add(1, Ordering::SeqCst);
            }
        });
        let _resume_handler = audio_consumer.on_resume({
            let resume_count = Arc::clone(&resume_count);

            move || {
                resume_count.fetch_add(1, Ordering::SeqCst);
            }
        });

        audio_consumer
            .pause()
            .await
            .expect("Failed to pause audio consumer");

        assert!(audio_consumer.paused());
        assert!(
            audio_consumer
                .dump()
                .await
                .expect("Failed to dump audio consumer")
                .paused
        );

        audio_consumer
            .resume()
            .await
            .expect("Failed to resume audio consumer");

        assert!(!audio_consumer.paused());
        assert!(
            !audio_consumer
                .dump()
                .await
                .expect("Failed to dump audio consumer")
                .paused
        );

        // Even if we don't await for pause()/resume() completion, the consumer must fire
        // on_pause and on_resume if state was the opposite.
        let ((((r1, r2), (r3, r4)), r5), r6) = future::zip(
            future::zip(
                future::zip(
                    future::zip(audio_consumer.pause(), audio_consumer.resume()),
                    future::zip(audio_consumer.pause(), audio_consumer.pause()),
                ),
                audio_consumer.pause(),
            ),
            audio_consumer.resume(),
        )
        .await;

        for result in [r1, r2, r3, r4, r5, r6] {
            result.expect("Failed to pause or resume audio consumer");
        }

        assert_eq!(pause_count.load(Ordering::SeqCst), 3);
        assert_eq!(resume_count.load(Ordering::SeqCst), 3);
    });
}

#[test]
fn producer_pause_and_resume_emit_events() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let audio_consumer = consume(&ctx.webrtc_transport2, &ctx.audio_producer, |_| {})
            .await
            .expect("Failed to consume audio");

        let events = Arc::new(Mutex::new(Vec::<&'static str>::new()));
        let (resume_tx, resume_rx) = async_oneshot::oneshot::<()>();

        let _resume_handler = audio_consumer.on_resume({
            let events = Arc::clone(&events);
            let resume_tx = Mutex::new(Some(resume_tx));

            move || {
                events.lock().push("resume");

                if let Some(mut resume_tx) = resume_tx.lock().take() {
                    let _ = resume_tx.send(());
                }
            }
        });
        let _pause_handler = audio_consumer.on_pause({
            let events = Arc::clone(&events);

            move || {
                events.lock().push("pause");
            }
        });

        let (pause_result, resume_result) =
            future::zip(ctx.audio_producer.pause(), ctx.audio_producer.resume()).await;

        pause_result.expect("Failed to pause audio producer");
        resume_result.expect("Failed to resume audio producer");

        // Must also wait for the corresponding events in the consumer.
        resume_rx.await.expect("Failed to receive resume event");

        assert_eq!(*events.lock(), vec!["pause", "resume"]);
        assert!(!audio_consumer.paused());
    });
}

#[test]
fn resume_does_not_emit_resume_if_producer_is_paused() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let audio_consumer = consume(&ctx.webrtc_transport2, &ctx.audio_producer, |_| {})
            .await
            .expect("Failed to consume audio");

        let resume_count = Arc::new(AtomicUsize::new(0));
        let (producer_pause_tx, producer_pause_rx) = async_oneshot::oneshot::<()>();
        let (producer_resume_tx, producer_resume_rx) = async_oneshot::oneshot::<()>();

        let _resume_handler = audio_consumer.on_resume({
            let resume_count = Arc::clone(&resume_count);

            move || {
                resume_count.fetch_add(1, Ordering::SeqCst);
            }
        });
        let _producer_pause_handler = audio_consumer.on_producer_pause({
            let producer_pause_tx = Mutex::new(Some(producer_pause_tx));

            move || {
                if let Some(mut producer_pause_tx) = producer_pause_tx.lock().take() {
                    let _ = producer_pause_tx.send(());
                }
            }
        });
        let _producer_resume_handler = audio_consumer.on_producer_resume({
            let producer_resume_tx = Mutex::new(Some(producer_resume_tx));

            move || {
                if let Some(mut producer_resume_tx) = producer_resume_tx.lock().take() {
                    let _ = producer_resume_tx.send(());
                }
            }
        });

        audio_consumer
            .pause()
            .await
            .expect("Failed to pause audio consumer");

        ctx.audio_producer
            .pause()
            .await
            .expect("Failed to pause audio producer");

        producer_pause_rx
            .await
            .expect("Failed to receive producer_pause event");

        // The Producer is still paused, so the Consumer does not start sending.
        audio_consumer
            .resume()
            .await
            .expect("Failed to resume audio consumer");

        assert!(!audio_consumer.paused());
        assert!(audio_consumer.producer_paused());
        assert_eq!(resume_count.load(Ordering::SeqCst), 0);

        ctx.audio_producer
            .resume()
            .await
            .expect("Failed to resume audio producer");

        producer_resume_rx
            .await
            .expect("Failed to receive producer_resume event");

        assert!(!audio_consumer.producer_paused());
        assert_eq!(resume_count.load(Ordering::SeqCst), 1);
    });
}

#[test]
fn consumer_can_be_dropped_inside_a_notification_handler() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let audio_consumer = consume(&ctx.webrtc_transport2, &ctx.audio_producer, |_| {})
            .await
            .expect("Failed to consume audio");

        let audio_consumer_slot = Arc::new(Mutex::new(Some(audio_consumer.clone())));
        let (close_tx, close_rx) = async_oneshot::oneshot::<()>();

        audio_consumer
            .on_close({
                let close_tx = Mutex::new(Some(close_tx));

                move || {
                    if let Some(mut close_tx) = close_tx.lock().take() {
                        let _ = close_tx.send(());
                    }
                }
            })
            .detach();
        audio_consumer
            .on_producer_pause({
                let audio_consumer_slot = Arc::clone(&audio_consumer_slot);

                move || {
                    // Drops the last reference to the Consumer inside the Channel notification
                    // callback.
                    drop(audio_consumer_slot.lock().take());
                }
            })
            .detach();

        drop(audio_consumer);

        ctx.audio_producer
            .pause()
            .await
            .expect("Failed to pause audio producer");

        close_rx.await.expect("Failed to receive close event");

        ctx.router.dump().await.expect("Failed to dump router");
    });
}

#[test]
fn set_preferred_layers_succeeds() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let audio_consumer = consume(&ctx.webrtc_transport2, &ctx.audio_producer, |_| {})
            .await
            .expect("Failed to consume audio");

        let video_consumer = consume(&ctx.webrtc_transport2, &ctx.video_producer, |_| {})
            .await
            .expect("Failed to consume video");

        audio_consumer
            .set_preferred_layers(ConsumerLayers {
                spatial_layer: 1,
                temporal_layer: Some(1),
            })
            .await
            .expect("Failed to set preferred layers on audio consumer");

        assert_eq!(audio_consumer.preferred_layers(), None);

        for (preferred_layers, expected_preferred_layers) in [
            ((2, Some(3)), (2, Some(3))),
            ((3, None), (3, Some(4))),
            ((3, Some(0)), (3, Some(0))),
            ((66, Some(66)), (3, Some(4))),
        ] {
            video_consumer
                .set_preferred_layers(ConsumerLayers {
                    spatial_layer: preferred_layers.0,
                    temporal_layer: preferred_layers.1,
                })
                .await
                .expect("Failed to set preferred layers on video consumer");

            assert_eq!(
                video_consumer.preferred_layers(),
                Some(ConsumerLayers {
                    spatial_layer: expected_preferred_layers.0,
                    temporal_layer: expected_preferred_layers.1,
                })
            );
        }
    });
}

#[test]
fn consume_for_an_svc_producer_honors_preferred_layers() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;
        let (router, transport1, transport2) = create_vpx_router_and_transports(&ctx.worker).await;

        let svc_producer = transport1
            .produce(vp9_svc_producer_options())
            .await
            .expect("Failed to produce");

        assert!(router.can_consume(&svc_producer.id(), &vpx_consumer_device_capabilities()));

        let consume_svc = |spatial_layer: u8, temporal_layer: Option<u8>| {
            let mut options =
                ConsumerOptions::new(svc_producer.id(), vpx_consumer_device_capabilities());

            options.paused = true;
            options.preferred_layers = Some(ConsumerLayers {
                spatial_layer,
                temporal_layer,
            });

            transport2.consume(options)
        };

        let svc_consumer = consume_svc(1, Some(0)).await.expect("Failed to consume");

        assert_eq!(svc_consumer.r#type(), ConsumerType::Svc);
        assert_eq!(
            svc_consumer.preferred_layers(),
            Some(ConsumerLayers {
                spatial_layer: 1,
                temporal_layer: Some(0),
            })
        );

        // Out-of-range spatial and temporal layers are clamped to the max.
        let svc_consumer_clamped = consume_svc(9, Some(9)).await.expect("Failed to consume");

        assert_eq!(
            svc_consumer_clamped.preferred_layers(),
            Some(ConsumerLayers {
                spatial_layer: 2,
                temporal_layer: Some(2),
            })
        );

        // When no temporal layer is given it defaults to the max temporal layer.
        let svc_consumer_no_temporal = consume_svc(1, None).await.expect("Failed to consume");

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
fn consume_for_a_simulcast_producer_honors_preferred_layers() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;
        let (router, transport1, transport2) = create_vpx_router_and_transports(&ctx.worker).await;

        let simulcast_producer = transport1
            .produce(vp8_simulcast_producer_options())
            .await
            .expect("Failed to produce");

        assert!(router.can_consume(
            &simulcast_producer.id(),
            &vpx_consumer_device_capabilities()
        ));

        let consume_simulcast = |spatial_layer: u8, temporal_layer: Option<u8>| {
            let mut options =
                ConsumerOptions::new(simulcast_producer.id(), vpx_consumer_device_capabilities());

            options.paused = true;
            options.preferred_layers = Some(ConsumerLayers {
                spatial_layer,
                temporal_layer,
            });

            transport2.consume(options)
        };

        let simulcast_consumer = consume_simulcast(1, Some(0))
            .await
            .expect("Failed to consume");

        assert_eq!(simulcast_consumer.r#type(), ConsumerType::Simulcast);
        assert_eq!(
            simulcast_consumer.preferred_layers(),
            Some(ConsumerLayers {
                spatial_layer: 1,
                temporal_layer: Some(0),
            })
        );

        // Out-of-range spatial layer is clamped to the max (2 = number of encodings - 1).
        let simulcast_consumer_clamped = consume_simulcast(9, Some(9))
            .await
            .expect("Failed to consume");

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
fn consume_from_a_single_encoding_no_temporal_layer_producer_is_of_type_simple() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;
        let (_router, transport1, transport2) = create_vpx_router_and_transports(&ctx.worker).await;

        let producer = transport1
            .produce(vp8_producer_options(vec![RtpEncodingParameters {
                ssrc: Some(11111111),
                ..RtpEncodingParameters::default()
            }]))
            .await
            .expect("Failed to produce");

        assert_eq!(producer.r#type(), ProducerType::Simple);

        let consumer = transport2
            .consume(ConsumerOptions::new(
                producer.id(),
                vpx_consumer_device_capabilities(),
            ))
            .await
            .expect("Failed to consume");

        assert_eq!(consumer.r#type(), ConsumerType::Simple);
    });
}

#[test]
fn consume_from_a_single_encoding_multiple_temporal_layer_producer_is_of_type_svc() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;
        let (_router, transport1, transport2) = create_vpx_router_and_transports(&ctx.worker).await;

        let producer = transport1
            .produce(vp8_producer_options(vec![RtpEncodingParameters {
                ssrc: Some(55555555),
                scalability_mode: Some("L1T3".to_string()),
                ..RtpEncodingParameters::default()
            }]))
            .await
            .expect("Failed to produce");

        assert_eq!(producer.r#type(), ProducerType::Svc);

        let consumer = transport2
            .consume(ConsumerOptions::new(
                producer.id(),
                vpx_consumer_device_capabilities(),
            ))
            .await
            .expect("Failed to consume");

        assert_eq!(consumer.r#type(), ConsumerType::Svc);
    });
}

#[test]
fn consume_from_a_multiple_encoding_producer_is_of_type_simulcast() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;
        let (_router, transport1, transport2) = create_vpx_router_and_transports(&ctx.worker).await;

        let producer = transport1
            .produce(vp8_producer_options(vec![
                RtpEncodingParameters {
                    ssrc: Some(11111111),
                    scalability_mode: Some("L1T3".to_string()),
                    ..RtpEncodingParameters::default()
                },
                RtpEncodingParameters {
                    ssrc: Some(22222222),
                    scalability_mode: Some("L1T3".to_string()),
                    ..RtpEncodingParameters::default()
                },
            ]))
            .await
            .expect("Failed to produce");

        assert_eq!(producer.r#type(), ProducerType::Simulcast);

        let consumer = transport2
            .consume(ConsumerOptions::new(
                producer.id(),
                vpx_consumer_device_capabilities(),
            ))
            .await
            .expect("Failed to consume");

        assert_eq!(consumer.r#type(), ConsumerType::Simulcast);
    });
}

#[test]
fn set_priority_succeeds() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let video_consumer = consume(&ctx.webrtc_transport2, &ctx.video_producer, |_| {})
            .await
            .expect("Failed to consume video");

        video_consumer
            .set_priority(2)
            .await
            .expect("Failed to set priority");

        assert_eq!(video_consumer.priority(), 2);
    });
}

#[test]
fn set_priority_with_wrong_arguments_fails() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let video_consumer = consume(&ctx.webrtc_transport2, &ctx.video_producer, |_| {})
            .await
            .expect("Failed to consume video");

        assert!(matches!(
            video_consumer.set_priority(0).await,
            Err(RequestError::TypeError { .. })
        ));
    });
}

#[test]
fn unset_priority_succeeds() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let video_consumer = consume(&ctx.webrtc_transport2, &ctx.video_producer, |_| {})
            .await
            .expect("Failed to consume video");

        video_consumer
            .unset_priority()
            .await
            .expect("Failed to unset priority");

        assert_eq!(video_consumer.priority(), 1);
    });
}

#[test]
fn enable_trace_event_succeeds() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let audio_consumer = consume(&ctx.webrtc_transport2, &ctx.audio_producer, |_| {})
            .await
            .expect("Failed to consume audio");

        audio_consumer
            .enable_trace_event(vec![
                ConsumerTraceEventType::Rtp,
                ConsumerTraceEventType::Pli,
            ])
            .await
            .expect("Failed to enable trace event");

        let dump1 = audio_consumer
            .dump()
            .await
            .expect("Failed to dump audio consumer");

        assert!(dump1
            .trace_event_types
            .contains(&ConsumerTraceEventType::Rtp));
        assert!(dump1
            .trace_event_types
            .contains(&ConsumerTraceEventType::Pli));

        audio_consumer
            .enable_trace_event(vec![])
            .await
            .expect("Failed to enable trace event");

        let dump2 = audio_consumer
            .dump()
            .await
            .expect("Failed to dump audio consumer");

        assert_eq!(dump2.trace_event_types, vec![]);

        audio_consumer
            .enable_trace_event(vec![
                ConsumerTraceEventType::Nack,
                ConsumerTraceEventType::Fir,
            ])
            .await
            .expect("Failed to enable trace event");

        let dump3 = audio_consumer
            .dump()
            .await
            .expect("Failed to dump audio consumer");

        assert!(dump3
            .trace_event_types
            .contains(&ConsumerTraceEventType::Nack));
        assert!(dump3
            .trace_event_types
            .contains(&ConsumerTraceEventType::Fir));

        audio_consumer
            .enable_trace_event(vec![])
            .await
            .expect("Failed to enable trace event");

        let dump4 = audio_consumer
            .dump()
            .await
            .expect("Failed to dump audio consumer");

        assert_eq!(dump4.trace_event_types, vec![]);
    });
}

#[test]
fn consumer_emits_producer_pause_and_producer_resume() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let audio_consumer = consume(&ctx.webrtc_transport2, &ctx.audio_producer, |_| {})
            .await
            .expect("Failed to consume audio");

        let (producer_pause_tx, producer_pause_rx) = async_oneshot::oneshot::<()>();

        let _producer_pause_handler = audio_consumer.on_producer_pause({
            let producer_pause_tx = Mutex::new(Some(producer_pause_tx));

            move || {
                if let Some(mut producer_pause_tx) = producer_pause_tx.lock().take() {
                    let _ = producer_pause_tx.send(());
                }
            }
        });

        let (producer_pause_event, pause_result) =
            future::zip(producer_pause_rx, ctx.audio_producer.pause()).await;

        producer_pause_event.expect("Failed to receive producer_pause event");
        pause_result.expect("Failed to pause audio producer");

        assert!(!audio_consumer.paused());
        assert!(audio_consumer.producer_paused());

        let (producer_resume_tx, producer_resume_rx) = async_oneshot::oneshot::<()>();

        let _producer_resume_handler = audio_consumer.on_producer_resume({
            let producer_resume_tx = Mutex::new(Some(producer_resume_tx));

            move || {
                if let Some(mut producer_resume_tx) = producer_resume_tx.lock().take() {
                    let _ = producer_resume_tx.send(());
                }
            }
        });

        let (producer_resume_event, resume_result) =
            future::zip(producer_resume_rx, ctx.audio_producer.resume()).await;

        producer_resume_event.expect("Failed to receive producer_resume event");
        resume_result.expect("Failed to resume audio producer");

        assert!(!audio_consumer.paused());
        assert!(!audio_consumer.producer_paused());
    });
}

#[test]
fn weak() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let audio_consumer = consume(&ctx.webrtc_transport2, &ctx.audio_producer, |_| {})
            .await
            .expect("Failed to consume audio");

        let weak_audio_consumer = audio_consumer.downgrade();

        assert!(weak_audio_consumer.upgrade().is_some());

        drop(audio_consumer);

        assert!(weak_audio_consumer.upgrade().is_none());
    });
}

#[test]
fn drop_closes_consumer() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let audio_consumer = consume(&ctx.webrtc_transport2, &ctx.audio_producer, |_| {})
            .await
            .expect("Failed to consume audio");

        let video_consumer = consume(&ctx.webrtc_transport2, &ctx.video_producer, |_| {})
            .await
            .expect("Failed to consume video");

        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _handler = audio_consumer.on_close(move || {
            let _ = close_tx.send(());
        });

        drop(audio_consumer);

        close_rx.await.expect("Failed to receive close event");

        let router_dump = ctx.router.dump().await.expect("Failed to dump router");

        assert_eq!(
            router_dump
                .map_producer_id_consumer_ids
                .get(&ctx.audio_producer.id()),
            Some(&Default::default())
        );
        assert_eq!(
            router_dump
                .map_producer_id_consumer_ids
                .get(&ctx.video_producer.id()),
            Some(&[video_consumer.id()].into_iter().collect())
        );
        assert_eq!(
            router_dump.map_consumer_id_producer_id,
            [(video_consumer.id(), ctx.video_producer.id())]
                .into_iter()
                .collect()
        );

        let webrtc_transport2_dump = ctx
            .webrtc_transport2
            .dump()
            .await
            .expect("Failed to dump WebRTC transport");

        assert_eq!(webrtc_transport2_dump.id, ctx.webrtc_transport2.id());
        assert_eq!(webrtc_transport2_dump.producer_ids, vec![]);
        assert_eq!(
            webrtc_transport2_dump.consumer_ids,
            vec![video_consumer.id()]
        );
    });
}
