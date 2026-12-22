use futures_lite::future;
use mediasoup::prelude::*;
use parking_lot::Mutex;
use portpicker::pick_unused_port;
use std::borrow::Cow;
use std::env;
use std::net::{IpAddr, Ipv4Addr};
use std::num::{NonZeroU32, NonZeroU8};

struct Context {
    worker1: Worker,
    worker2: Worker,
    router1: Router,
    router2: Router,
    webrtc_transport1: WebRtcTransport,
    webrtc_transport2: WebRtcTransport,
    audio_producer: Producer,
    video_producer: Producer,
    data_producer: DataProducer,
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
            parameters: RtpCodecParametersParameters::default(),
            rtcp_feedback: vec![],
        },
        RouterRtpCodecCapability::Video {
            mime_type: MimeTypeVideo::Vp8,
            preferred_payload_type: None,
            clock_rate: NonZeroU32::new(90000).unwrap(),
            parameters: RtpCodecParametersParameters::default(),
            rtcp_feedback: vec![],
        },
    ]
}

fn audio_producer_options() -> ProducerOptions {
    #[derive(Debug, PartialEq)]
    struct CustomAppData {
        foo: &'static str,
    }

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
                    ("foo", "bar1".into()),
                ]),
                rtcp_feedback: vec![],
            }],
            header_extensions: vec![RtpHeaderExtensionParameters {
                uri: RtpHeaderExtensionUri::Mid,
                id: 10,
                encrypt: None,
                parameters: RtpCodecParametersParameters::default(),
            }],
            encodings: vec![RtpEncodingParameters {
                ssrc: Some(11111111),
                ..RtpEncodingParameters::default()
            }],
            rtcp: RtcpParameters {
                cname: Some("FOOBAR".to_string()),
                ..RtcpParameters::default()
            },
            msid: None,
        },
    );

    options.app_data = AppData::new(CustomAppData { foo: "bar1" });

    options
}

fn video_producer_options() -> ProducerOptions {
    #[derive(Debug, PartialEq)]
    struct CustomAppData {
        foo: &'static str,
    }

    let mut options = ProducerOptions::new(
        MediaKind::Video,
        RtpParameters {
            mid: Some("VIDEO".to_string()),
            codecs: vec![RtpCodecParameters::Video {
                mime_type: MimeTypeVideo::Vp8,
                payload_type: 112,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::default(),
                rtcp_feedback: vec![
                    RtcpFeedback::Nack,
                    RtcpFeedback::NackPli,
                    RtcpFeedback::GoogRemb,
                ],
            }],
            header_extensions: vec![
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::Mid,
                    id: 10,
                    encrypt: None,
                    parameters: RtpCodecParametersParameters::default(),
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::AbsSendTime,
                    id: 11,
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
            encodings: vec![
                RtpEncodingParameters {
                    ssrc: Some(22222222),
                    ..RtpEncodingParameters::default()
                },
                RtpEncodingParameters {
                    ssrc: Some(22222223),
                    ..RtpEncodingParameters::default()
                },
                RtpEncodingParameters {
                    ssrc: Some(22222224),
                    ..RtpEncodingParameters::default()
                },
            ],
            rtcp: RtcpParameters {
                cname: Some("FOOBAR".to_string()),
                ..RtcpParameters::default()
            },
            msid: Some("aaaa-bbbb".to_string()),
        },
    );

    options.app_data = AppData::new(CustomAppData { foo: "bar2" });

    options
}

fn data_producer_options() -> DataProducerOptions {
    let mut options = DataProducerOptions::new_sctp(
        SctpStreamParameters::new_unordered_with_life_time(666, 5000),
    );

    options.label = "foo".to_string();
    options.protocol = "bar".to_string();

    options
}

fn consumer_device_capabilities() -> RtpCapabilities {
    RtpCapabilities {
        codecs: vec![
            RtpCodecCapability::Audio {
                mime_type: MimeTypeAudio::Opus,
                preferred_payload_type: 100,
                clock_rate: NonZeroU32::new(48000).unwrap(),
                channels: NonZeroU8::new(2).unwrap(),
                parameters: RtpCodecParametersParameters::default(),
                rtcp_feedback: vec![],
            },
            RtpCodecCapability::Video {
                mime_type: MimeTypeVideo::Vp8,
                preferred_payload_type: 101,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::default(),
                rtcp_feedback: vec![
                    RtcpFeedback::Nack,
                    RtcpFeedback::CcmFir,
                    RtcpFeedback::TransportCc,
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
            RtpHeaderExtension {
                kind: MediaKind::Video,
                uri: RtpHeaderExtensionUri::AbsSendTime,
                preferred_id: 4,
                preferred_encrypt: false,
                direction: RtpHeaderExtensionDirection::SendRecv,
            },
            RtpHeaderExtension {
                kind: MediaKind::Video,
                uri: RtpHeaderExtensionUri::TransportWideCcDraft01,
                preferred_id: 5,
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
        ],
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

async fn create_context() -> Context {
    let worker_manager = WorkerManager::new();

    let worker1 = worker_manager
        .create_worker(WorkerSettings::default())
        .await
        .expect("Failed to create worker1");

    let worker2 = worker_manager
        .create_worker(WorkerSettings::default())
        .await
        .expect("Failed to create worker2");

    let router1 = worker1
        .create_router(RouterOptions::new(media_codecs()))
        .await
        .expect("Failed to create router1");

    let router2 = worker2
        .create_router(RouterOptions::new(media_codecs()))
        .await
        .expect("Failed to create router2");

    let webrtc_transport_options = {
        let mut webrtc_transport_options =
            WebRtcTransportOptions::new(WebRtcTransportListenInfos::new(udp_listen_info()));

        webrtc_transport_options.enable_sctp = true;

        webrtc_transport_options
    };

    let webrtc_transport1 = router1
        .create_webrtc_transport(webrtc_transport_options.clone())
        .await
        .expect("Failed to create webrtc_transport1");

    let webrtc_transport2 = router2
        .create_webrtc_transport(webrtc_transport_options)
        .await
        .expect("Failed to create webrtc_transport2");

    let audio_producer = webrtc_transport1
        .produce(audio_producer_options())
        .await
        .expect("Failed to produce audio");

    let video_producer = webrtc_transport1
        .produce(video_producer_options())
        .await
        .expect("Failed to produce video");

    let data_producer = webrtc_transport1
        .produce_data(data_producer_options())
        .await
        .expect("Failed to produce data");

    Context {
        worker1,
        worker2,
        router1,
        router2,
        webrtc_transport1,
        webrtc_transport2,
        audio_producer,
        video_producer,
        data_producer,
    }
}

fn direct_data_producer(data_producer: &DataProducer) -> &DirectDataProducer {
    match data_producer {
        DataProducer::Direct(direct_data_producer) => direct_data_producer,
        _ => panic!("Expected direct data producer"),
    }
}

fn message_to_string(message: &DataMessage<'_>) -> String {
    match message {
        DataMessage::String(payload) | DataMessage::Binary(payload) => {
            String::from_utf8(payload.to_vec()).unwrap()
        }
        DataMessage::EmptyString | DataMessage::EmptyBinary => String::new(),
    }
}

#[test]
fn pipe_to_router_succeeds_with_audio() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let PipeProducerToRouterPair {
            pipe_consumer,
            pipe_producer,
        } = ctx
            .router1
            .pipe_producer_to_router(
                ctx.audio_producer.id(),
                PipeToRouterOptions::new(ctx.router2.id()),
            )
            .await
            .expect("Failed to pipe audio producer to router");

        let pipe_producer = pipe_producer.into_inner();
        let dump1 = ctx.router1.dump().await.expect("Failed to dump router1");

        // There should be two Transports in router1:
        // - WebRtcTransport for audio_producer and video_producer.
        // - PipeTransport between router1 and router2.
        assert_eq!(dump1.transport_ids.len(), 2);

        let dump2 = ctx.router2.dump().await.expect("Failed to dump router2");

        // There should be two Transports in router2:
        // - WebRtcTransport for audio_consumer and video_consumer.
        // - PipeTransport between router2 and router1.
        assert_eq!(dump2.transport_ids.len(), 2);

        assert!(!pipe_consumer.closed());
        assert_eq!(pipe_consumer.kind(), MediaKind::Audio);
        assert_eq!(pipe_consumer.rtp_parameters().mid, None);
        assert_eq!(
            pipe_consumer.rtp_parameters().codecs,
            vec![RtpCodecParameters::Audio {
                mime_type: MimeTypeAudio::Opus,
                payload_type: 100,
                clock_rate: NonZeroU32::new(48000).unwrap(),
                channels: NonZeroU8::new(2).unwrap(),
                parameters: RtpCodecParametersParameters::from([
                    ("useinbandfec", 1_u32.into()),
                    ("foo", "bar1".into()),
                ]),
                rtcp_feedback: vec![],
            }]
        );
        assert_eq!(
            pipe_consumer.rtp_parameters().header_extensions,
            vec![
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::SsrcAudioLevel,
                    id: 6,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::PlayoutDelay,
                    id: 10,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::MediasoupPacketId,
                    id: 11,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
            ]
        );
        assert_eq!(pipe_consumer.r#type(), ConsumerType::Pipe);
        assert!(!pipe_consumer.paused());
        assert!(!pipe_consumer.producer_paused());
        assert_eq!(
            pipe_consumer.score(),
            ConsumerScore {
                score: 10,
                producer_score: 10,
                producer_scores: vec![0],
            }
        );
        assert!(pipe_consumer.app_data().downcast_ref::<()>().is_some());

        assert_eq!(pipe_producer.id(), ctx.audio_producer.id());
        assert!(!pipe_producer.closed());
        assert_eq!(pipe_producer.kind(), MediaKind::Audio);
        assert_eq!(pipe_producer.rtp_parameters().mid, None);
        assert_eq!(
            pipe_producer.rtp_parameters().codecs,
            vec![RtpCodecParameters::Audio {
                mime_type: MimeTypeAudio::Opus,
                payload_type: 100,
                clock_rate: NonZeroU32::new(48000).unwrap(),
                channels: NonZeroU8::new(2).unwrap(),
                parameters: RtpCodecParametersParameters::from([
                    ("useinbandfec", 1_u32.into()),
                    ("foo", "bar1".into()),
                ]),
                rtcp_feedback: vec![],
            }]
        );
        assert_eq!(
            pipe_producer.rtp_parameters().header_extensions,
            vec![
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::SsrcAudioLevel,
                    id: 6,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::PlayoutDelay,
                    id: 10,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::MediasoupPacketId,
                    id: 11,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
            ]
        );
        assert!(!pipe_producer.paused());
    });
}

#[test]
fn pipe_to_router_succeeds_with_video() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        ctx.video_producer
            .pause()
            .await
            .expect("Failed to pause video producer");

        let PipeProducerToRouterPair {
            pipe_consumer,
            pipe_producer,
        } = ctx
            .router1
            .pipe_producer_to_router(
                ctx.video_producer.id(),
                PipeToRouterOptions::new(ctx.router2.id()),
            )
            .await
            .expect("Failed to pipe video producer to router");

        let pipe_producer = pipe_producer.into_inner();
        let dump1 = ctx.router1.dump().await.expect("Failed to dump router1");

        // No new PipeTransport should has been created. The existing one is used.
        assert_eq!(dump1.transport_ids.len(), 2);

        let dump2 = ctx.router2.dump().await.expect("Failed to dump router2");

        // No new PipeTransport should has been created. The existing one is used.
        assert_eq!(dump2.transport_ids.len(), 2);

        assert!(!pipe_consumer.closed());
        assert_eq!(pipe_consumer.kind(), MediaKind::Video);
        assert_eq!(pipe_consumer.rtp_parameters().mid, None);
        assert_eq!(
            pipe_consumer.rtp_parameters().codecs,
            vec![RtpCodecParameters::Video {
                mime_type: MimeTypeVideo::Vp8,
                payload_type: 101,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::default(),
                rtcp_feedback: vec![RtcpFeedback::NackPli, RtcpFeedback::CcmFir],
            }]
        );
        assert_eq!(
            pipe_consumer.rtp_parameters().header_extensions,
            vec![
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::VideoOrientation,
                    id: 8,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::PlayoutDelay,
                    id: 10,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::MediasoupPacketId,
                    id: 11,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
            ]
        );
        assert_eq!(pipe_consumer.r#type(), ConsumerType::Pipe);
        assert!(!pipe_consumer.paused());
        assert!(pipe_consumer.producer_paused());
        assert_eq!(
            pipe_consumer.score(),
            ConsumerScore {
                score: 10,
                producer_score: 10,
                producer_scores: vec![0, 0, 0],
            }
        );
        assert!(pipe_consumer.app_data().downcast_ref::<()>().is_some());

        assert_eq!(pipe_producer.id(), ctx.video_producer.id());
        assert!(!pipe_producer.closed());
        assert_eq!(pipe_producer.kind(), MediaKind::Video);
        assert_eq!(pipe_producer.rtp_parameters().mid, None);
        assert_eq!(
            pipe_producer.rtp_parameters().codecs,
            vec![RtpCodecParameters::Video {
                mime_type: MimeTypeVideo::Vp8,
                payload_type: 101,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::default(),
                rtcp_feedback: vec![RtcpFeedback::NackPli, RtcpFeedback::CcmFir],
            }]
        );
        assert_eq!(
            pipe_producer.rtp_parameters().header_extensions,
            vec![
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::VideoOrientation,
                    id: 8,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::PlayoutDelay,
                    id: 10,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::MediasoupPacketId,
                    id: 11,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
            ]
        );
        assert!(pipe_producer.paused());
    });
}

#[test]
fn pipe_to_router_gives_abs_capture_time_to_the_pipe_consumer_if_the_producer_has_it() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let video_producer2 = ctx
            .webrtc_transport1
            .produce(ProducerOptions::new(
                MediaKind::Video,
                RtpParameters {
                    mid: Some("VIDEO2".to_string()),
                    codecs: vec![RtpCodecParameters::Video {
                        mime_type: MimeTypeVideo::Vp8,
                        payload_type: 112,
                        clock_rate: NonZeroU32::new(90000).unwrap(),
                        parameters: RtpCodecParametersParameters::default(),
                        rtcp_feedback: vec![],
                    }],
                    header_extensions: vec![RtpHeaderExtensionParameters {
                        uri: RtpHeaderExtensionUri::AbsCaptureTime,
                        id: 12,
                        encrypt: None,
                        parameters: RtpCodecParametersParameters::default(),
                    }],
                    encodings: vec![RtpEncodingParameters {
                        ssrc: Some(44444444),
                        ..RtpEncodingParameters::default()
                    }],
                    rtcp: RtcpParameters {
                        cname: Some("FOOBAR".to_string()),
                        ..RtcpParameters::default()
                    },
                    msid: None,
                },
            ))
            .await
            .expect("Failed to produce video");

        let PipeProducerToRouterPair { pipe_consumer, .. } = ctx
            .router1
            .pipe_producer_to_router(
                video_producer2.id(),
                PipeToRouterOptions::new(ctx.router2.id()),
            )
            .await
            .expect("Failed to pipe video producer to router");

        assert!(pipe_consumer.rtp_parameters().header_extensions.contains(
            &RtpHeaderExtensionParameters {
                uri: RtpHeaderExtensionUri::AbsCaptureTime,
                id: 9,
                encrypt: Some(false),
                parameters: RtpCodecParametersParameters::default(),
            }
        ));
    });
}

#[test]
fn pipe_to_router_gives_dependency_descriptor_to_the_pipe_consumer_if_the_producer_has_it() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let video_producer3 = ctx
            .webrtc_transport1
            .produce(ProducerOptions::new(
                MediaKind::Video,
                RtpParameters {
                    mid: Some("VIDEO3".to_string()),
                    codecs: vec![RtpCodecParameters::Video {
                        mime_type: MimeTypeVideo::Vp8,
                        payload_type: 112,
                        clock_rate: NonZeroU32::new(90000).unwrap(),
                        parameters: RtpCodecParametersParameters::default(),
                        rtcp_feedback: vec![],
                    }],
                    header_extensions: vec![RtpHeaderExtensionParameters {
                        uri: RtpHeaderExtensionUri::DependencyDescriptor,
                        id: 12,
                        encrypt: None,
                        parameters: RtpCodecParametersParameters::default(),
                    }],
                    encodings: vec![RtpEncodingParameters {
                        ssrc: Some(55555555),
                        ..RtpEncodingParameters::default()
                    }],
                    rtcp: RtcpParameters {
                        cname: Some("FOOBAR".to_string()),
                        ..RtcpParameters::default()
                    },
                    msid: None,
                },
            ))
            .await
            .expect("Failed to produce video");

        let PipeProducerToRouterPair { pipe_consumer, .. } = ctx
            .router1
            .pipe_producer_to_router(
                video_producer3.id(),
                PipeToRouterOptions::new(ctx.router2.id()),
            )
            .await
            .expect("Failed to pipe video producer to router");

        assert!(pipe_consumer.rtp_parameters().header_extensions.contains(
            &RtpHeaderExtensionParameters {
                uri: RtpHeaderExtensionUri::DependencyDescriptor,
                id: 7,
                encrypt: Some(false),
                parameters: RtpCodecParametersParameters::default(),
            }
        ));
    });
}

#[test]
fn pipe_to_router_with_unknown_router_producer_id_or_data_producer_id_fails() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let router3 = ctx
            .worker1
            .create_router(RouterOptions::new(media_codecs()))
            .await
            .expect("Failed to create router3");

        let router3_id = router3.id();

        drop(router3);

        assert!(matches!(
            ctx.router1
                .pipe_producer_to_router(
                    ctx.video_producer.id(),
                    PipeToRouterOptions::new(router3_id),
                )
                .await,
            Err(PipeProducerToRouterError::RouterNotFound(id)) if id == router3_id
        ));

        let unknown_producer_id: ProducerId =
            "12345678-1234-1234-1234-123456789012".parse().unwrap();

        assert!(matches!(
            ctx.router1
                .pipe_producer_to_router(
                    unknown_producer_id,
                    PipeToRouterOptions::new(ctx.router2.id()),
                )
                .await,
            Err(PipeProducerToRouterError::ProducerNotFound(id)) if id == unknown_producer_id
        ));

        let unknown_data_producer_id: DataProducerId =
            "12345678-1234-1234-1234-123456789012".parse().unwrap();

        assert!(matches!(
            ctx.router1
                .pipe_data_producer_to_router(
                    unknown_data_producer_id,
                    PipeToRouterOptions::new(ctx.router2.id()),
                )
                .await,
            Err(PipeDataProducerToRouterError::DataProducerNotFound(id))
                if id == unknown_data_producer_id
        ));
    });
}

#[test]
fn pipe_to_router_can_be_retried_after_failing_to_create_the_pipe_transport_pair() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        // Fails because the IP is not assigned to any local network interface.
        assert!(ctx
            .router1
            .pipe_producer_to_router(ctx.video_producer.id(), {
                let mut options = PipeToRouterOptions::new(ctx.router2.id());

                options.listen_info = TransportListenInfo {
                    ip: IpAddr::V4(Ipv4Addr::new(203, 0, 113, 1)),
                    ..udp_listen_info()
                };

                options
            })
            .await
            .is_err());

        let PipeProducerToRouterPair { pipe_producer, .. } = ctx
            .router1
            .pipe_producer_to_router(ctx.video_producer.id(), {
                let mut options = PipeToRouterOptions::new(ctx.router2.id());

                options.listen_info = udp_listen_info();

                options
            })
            .await
            .expect("Failed to pipe video producer to router");

        let pipe_producer = pipe_producer.into_inner();

        assert_eq!(pipe_producer.id(), ctx.video_producer.id());
    });
}

#[test]
fn create_pipe_transport_with_wrong_arguments_fails() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        #[allow(clippy::reversed_empty_ranges)]
        let port_range = 4000..=3000;

        assert!(matches!(
            ctx.router1
                .create_pipe_transport(PipeTransportOptions::new(TransportListenInfo {
                    port_range: Some(port_range),
                    ..udp_listen_info()
                }))
                .await,
            Err(RequestError::TypeError { .. })
        ));

        assert!(matches!(
            ctx.router1
                .create_pipe_transport(PipeTransportOptions::new(TransportListenInfo {
                    protocol: TransportProtocol::Tcp,
                    ..udp_listen_info()
                }))
                .await,
            Err(RequestError::TypeError { .. })
        ));
    });
}

#[test]
fn create_pipe_transport_with_enable_rtx_succeeds() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let pipe_transport = ctx
            .router1
            .create_pipe_transport({
                let mut options = PipeTransportOptions::new(TransportListenInfo {
                    port_range: Some(2000..=3000),
                    ..udp_listen_info()
                });

                options.enable_rtx = true;

                options
            })
            .await
            .expect("Failed to create Pipe transport");

        let pipe_consumer = pipe_transport
            .consume(ConsumerOptions::new(
                ctx.video_producer.id(),
                RtpCapabilities::default(),
            ))
            .await
            .expect("Failed to consume");

        assert!(!pipe_consumer.closed());
        assert_eq!(pipe_consumer.kind(), MediaKind::Video);
        assert_eq!(pipe_consumer.rtp_parameters().mid, None);
        assert_eq!(
            pipe_consumer.rtp_parameters().codecs,
            vec![
                RtpCodecParameters::Video {
                    mime_type: MimeTypeVideo::Vp8,
                    payload_type: 101,
                    clock_rate: NonZeroU32::new(90000).unwrap(),
                    parameters: RtpCodecParametersParameters::default(),
                    rtcp_feedback: vec![
                        RtcpFeedback::Nack,
                        RtcpFeedback::NackPli,
                        RtcpFeedback::CcmFir,
                    ],
                },
                RtpCodecParameters::Video {
                    mime_type: MimeTypeVideo::Rtx,
                    payload_type: 102,
                    clock_rate: NonZeroU32::new(90000).unwrap(),
                    parameters: RtpCodecParametersParameters::from([("apt", 101_u32.into())]),
                    rtcp_feedback: vec![],
                },
            ]
        );
        assert_eq!(
            pipe_consumer.rtp_parameters().header_extensions,
            vec![
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::VideoOrientation,
                    id: 8,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::PlayoutDelay,
                    id: 10,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::MediasoupPacketId,
                    id: 11,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
            ]
        );
        assert_eq!(pipe_consumer.r#type(), ConsumerType::Pipe);
        assert!(!pipe_consumer.paused());
        assert!(!pipe_consumer.producer_paused());
        assert_eq!(
            pipe_consumer.score(),
            ConsumerScore {
                score: 10,
                producer_score: 10,
                producer_scores: vec![0, 0, 0],
            }
        );
        assert!(pipe_consumer.app_data().downcast_ref::<()>().is_some());
    });
}

#[test]
fn create_pipe_transport_with_fixed_port_succeeds() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;
        let port = pick_unused_port().unwrap();

        let pipe_transport = ctx
            .router1
            .create_pipe_transport(PipeTransportOptions::new(TransportListenInfo {
                port: Some(port),
                ..udp_listen_info()
            }))
            .await
            .expect("Failed to create Pipe transport");

        assert_eq!(pipe_transport.tuple().local_port(), port);
    });
}

#[test]
fn connect_with_valid_srtp_parameters_succeeds() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let pipe_transport = ctx
            .router1
            .create_pipe_transport({
                let mut options = PipeTransportOptions::new(udp_listen_info());

                options.enable_srtp = true;

                options
            })
            .await
            .expect("Failed to create Pipe transport");

        // The master length of `AeadAes256Gcm`.
        assert_eq!(
            pipe_transport
                .srtp_parameters()
                .expect("Pipe transport has no SRTP parameters")
                .key_base64
                .len(),
            60
        );

        // Valid `srtp_parameters`.
        pipe_transport
            .connect(PipeTransportRemoteParameters {
                ip: IpAddr::V4(Ipv4Addr::new(127, 0, 0, 2)),
                port: 9999,
                srtp_parameters: Some(SrtpParameters {
                    crypto_suite: SrtpCryptoSuite::AeadAes256Gcm,
                    key_base64: "YTdjcDBvY2JoMGY5YXNlNDc0eDJsdGgwaWRvNnJsamRrdG16aWVpZHphdHo="
                        .to_string(),
                }),
            })
            .await
            .expect("Failed to connect Pipe transport");
    });
}

#[test]
fn connect_with_srtp_parameters_fails_if_enable_srtp_is_unset() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let pipe_transport = ctx
            .router1
            .create_pipe_transport({
                let mut options = PipeTransportOptions::new(TransportListenInfo {
                    port_range: Some(2000..=3000),
                    ..udp_listen_info()
                });

                options.enable_rtx = true;

                options
            })
            .await
            .expect("Failed to create Pipe transport");

        assert_eq!(pipe_transport.srtp_parameters(), None);

        // No SRTP enabled so passing `srtp_parameters` must fail.
        assert!(matches!(
            pipe_transport
                .connect(PipeTransportRemoteParameters {
                    ip: IpAddr::V4(Ipv4Addr::new(127, 0, 0, 2)),
                    port: 9999,
                    srtp_parameters: Some(SrtpParameters {
                        crypto_suite: SrtpCryptoSuite::AeadAes256Gcm,
                        key_base64: "YTdjcDBvY2JoMGY5YXNlNDc0eDJsdGgwaWRvNnJsamRrdG16aWVpZHphdHo="
                            .to_string(),
                    }),
                })
                .await,
            Err(RequestError::TypeError { .. })
        ));
    });
}

#[test]
fn connect_with_invalid_srtp_parameters_fails() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let pipe_transport = ctx
            .router1
            .create_pipe_transport({
                let mut options = PipeTransportOptions::new(udp_listen_info());

                options.enable_srtp = true;

                options
            })
            .await
            .expect("Failed to create Pipe transport");

        // The master length of `AeadAes256Gcm`.
        assert_eq!(
            pipe_transport
                .srtp_parameters()
                .expect("Pipe transport has no SRTP parameters")
                .key_base64
                .len(),
            60
        );

        // Missing `srtp_parameters`.
        assert!(matches!(
            pipe_transport
                .connect(PipeTransportRemoteParameters {
                    ip: IpAddr::V4(Ipv4Addr::new(127, 0, 0, 2)),
                    port: 9999,
                    srtp_parameters: None,
                })
                .await,
            Err(RequestError::TypeError { .. })
        ));
    });
}

#[test]
fn get_stats_succeeds() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let pipe_transport = ctx
            .router1
            .create_pipe_transport({
                let mut options = PipeTransportOptions::new(udp_listen_info());

                options.enable_srtp = true;

                options
            })
            .await
            .expect("Failed to create Pipe transport");

        pipe_transport
            .connect(PipeTransportRemoteParameters {
                ip: IpAddr::V4(Ipv4Addr::new(127, 0, 0, 2)),
                port: 9999,
                srtp_parameters: Some(SrtpParameters {
                    crypto_suite: SrtpCryptoSuite::AeadAes256Gcm,
                    key_base64: "YTdjcDBvY2JoMGY5YXNlNDc0eDJsdGgwaWRvNnJsamRrdG16aWVpZHphdHo="
                        .to_string(),
                }),
            })
            .await
            .expect("Failed to connect Pipe transport");

        let stats = pipe_transport
            .get_stats()
            .await
            .expect("Failed to get stats on Pipe transport");

        let [Stats::Transport(transport_stats), Stats::Tuple(tuple_stats)] = stats.as_slice()
        else {
            panic!("Unexpected stats: {stats:?}");
        };

        assert_eq!(
            transport_stats,
            &TransportStats {
                id: format!("transport-{}", pipe_transport.id()),
                timestamp: transport_stats.timestamp,
                packets_received: 0,
                packets_sent: 0,
                bytes_received: 0,
                bytes_sent: 0,
                recv_bitrate: 0,
                send_bitrate: 0,
                rtp_bytes_received: 0,
                rtp_bytes_sent: 0,
                recv_rtp_bitrate: 0,
                send_rtp_bitrate: 0,
                retransmitted_rtp_bytes_received: 0,
                retransmitted_rtp_bytes_sent: 0,
                recv_retransmitted_rtp_bitrate: 0,
                send_retransmitted_rtp_bitrate: 0,
                probation_rtp_bytes_sent: 0,
                send_probation_rtp_bitrate: 0,
                available_outgoing_bitrate: None,
                available_incoming_bitrate: None,
                round_trip_time: None,
                ice_role: None,
                ice_local_username_fragment: None,
                ice_state: None,
                selected_tuple_id: None,
                selected_tuple_changes: None,
                dtls_state: None,
                dtls_role: None,
                tls_version: None,
                dtls_cipher: None,
                tls_group: None,
                local_certificate_id: None,
                remote_certificate_id: None,
                srtp_cipher: Some(TransportStatsSrtpCipher::SrtpAeadAes256Gcm),
                sctp_state: None,
            }
        );
        assert!(tuple_stats.id.starts_with("tuple-rtp-"));
        assert_eq!(
            tuple_stats,
            &TupleStats {
                id: tuple_stats.id.clone(),
                timestamp: tuple_stats.timestamp,
                transport_id: format!("transport-{}", pipe_transport.id()),
                local_address: "127.0.0.1".to_string(),
                local_port: pipe_transport.tuple().local_port(),
                remote_ip: IpAddr::V4(Ipv4Addr::new(127, 0, 0, 2)),
                remote_port: 9999,
                protocol: TransportProtocol::Udp,
                rtcp: None,
            }
        );
    });
}

#[test]
fn consume_for_a_pipe_producer_succeeds() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let PipeProducerToRouterPair { pipe_producer, .. } = ctx
            .router1
            .pipe_producer_to_router(
                ctx.video_producer.id(),
                PipeToRouterOptions::new(ctx.router2.id()),
            )
            .await
            .expect("Failed to pipe video producer to router");

        let pipe_producer = pipe_producer.into_inner();

        let video_consumer = ctx
            .webrtc_transport2
            .consume(ConsumerOptions::new(
                pipe_producer.id(),
                consumer_device_capabilities(),
            ))
            .await
            .expect("Failed to consume video");

        assert!(!video_consumer.closed());
        assert_eq!(video_consumer.kind(), MediaKind::Video);
        assert_eq!(video_consumer.rtp_parameters().mid, Some("0".to_string()));
        assert_eq!(
            video_consumer.rtp_parameters().codecs,
            vec![
                RtpCodecParameters::Video {
                    mime_type: MimeTypeVideo::Vp8,
                    payload_type: 101,
                    clock_rate: NonZeroU32::new(90000).unwrap(),
                    parameters: RtpCodecParametersParameters::default(),
                    rtcp_feedback: vec![
                        RtcpFeedback::Nack,
                        RtcpFeedback::CcmFir,
                        RtcpFeedback::TransportCc,
                    ],
                },
                RtpCodecParameters::Video {
                    mime_type: MimeTypeVideo::Rtx,
                    payload_type: 102,
                    clock_rate: NonZeroU32::new(90000).unwrap(),
                    parameters: RtpCodecParametersParameters::from([("apt", 101_u32.into())]),
                    rtcp_feedback: vec![],
                },
            ]
        );
        assert_eq!(
            video_consumer.rtp_parameters().header_extensions,
            vec![
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::AbsSendTime,
                    id: 4,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::TransportWideCcDraft01,
                    id: 5,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
            ]
        );
        assert_eq!(video_consumer.rtp_parameters().encodings.len(), 1);
        assert!(video_consumer.rtp_parameters().encodings[0].ssrc.is_some());
        assert!(video_consumer.rtp_parameters().encodings[0].rtx.is_some());
        assert_eq!(
            video_consumer.rtp_parameters().msid,
            Some("aaaa-bbbb".to_string())
        );
        assert_eq!(video_consumer.r#type(), ConsumerType::Simulcast);
        assert!(!video_consumer.paused());
        assert!(!video_consumer.producer_paused());
        assert_eq!(
            video_consumer.score(),
            ConsumerScore {
                score: 10,
                producer_score: 0,
                producer_scores: vec![0, 0, 0],
            }
        );
        assert!(video_consumer.app_data().downcast_ref::<()>().is_some());
    });
}

#[test]
fn producer_pause_and_resume_are_transmitted_to_pipe_consumer() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        ctx.video_producer
            .pause()
            .await
            .expect("Failed to pause video producer");

        let PipeProducerToRouterPair {
            pipe_producer: pipe_video_producer,
            ..
        } = ctx
            .router1
            .pipe_producer_to_router(
                ctx.video_producer.id(),
                PipeToRouterOptions::new(ctx.router2.id()),
            )
            .await
            .expect("Failed to pipe video producer to router");

        let pipe_video_producer = pipe_video_producer.into_inner();

        let video_consumer = ctx
            .webrtc_transport2
            .consume(ConsumerOptions::new(
                pipe_video_producer.id(),
                consumer_device_capabilities(),
            ))
            .await
            .expect("Failed to consume video");

        assert!(ctx.video_producer.paused());
        assert!(video_consumer.producer_paused());
        assert!(!video_consumer.paused());

        let (producer_resume_tx, producer_resume_rx) = async_oneshot::oneshot::<()>();

        let _handler = video_consumer.on_producer_resume({
            let producer_resume_tx = Mutex::new(Some(producer_resume_tx));

            move || {
                if let Some(mut producer_resume_tx) = producer_resume_tx.lock().take() {
                    let _ = producer_resume_tx.send(());
                }
            }
        });

        let (pipe_resume_tx, pipe_resume_rx) = async_oneshot::oneshot::<()>();

        let _handler = pipe_video_producer.on_resume({
            let pipe_resume_tx = Mutex::new(Some(pipe_resume_tx));

            move || {
                if let Some(mut pipe_resume_tx) = pipe_resume_tx.lock().take() {
                    let _ = pipe_resume_tx.send(());
                }
            }
        });

        ctx.video_producer
            .resume()
            .await
            .expect("Failed to resume video producer");

        producer_resume_rx
            .await
            .expect("Failed to receive producer_resume event");
        pipe_resume_rx
            .await
            .expect("Failed to receive pipe producer resume event");

        assert!(!video_consumer.producer_paused());
        assert!(!video_consumer.paused());
        assert!(!pipe_video_producer.paused());

        let (producer_pause_tx, producer_pause_rx) = async_oneshot::oneshot::<()>();

        let _handler = video_consumer.on_producer_pause({
            let producer_pause_tx = Mutex::new(Some(producer_pause_tx));

            move || {
                if let Some(mut producer_pause_tx) = producer_pause_tx.lock().take() {
                    let _ = producer_pause_tx.send(());
                }
            }
        });

        let (pipe_pause_tx, pipe_pause_rx) = async_oneshot::oneshot::<()>();

        let _handler = pipe_video_producer.on_pause({
            let pipe_pause_tx = Mutex::new(Some(pipe_pause_tx));

            move || {
                if let Some(mut pipe_pause_tx) = pipe_pause_tx.lock().take() {
                    let _ = pipe_pause_tx.send(());
                }
            }
        });

        ctx.video_producer
            .pause()
            .await
            .expect("Failed to pause video producer");

        producer_pause_rx
            .await
            .expect("Failed to receive producer_pause event");
        pipe_pause_rx
            .await
            .expect("Failed to receive pipe producer pause event");

        assert!(video_consumer.producer_paused());
        assert!(!video_consumer.paused());
        assert!(pipe_video_producer.paused());
    });
}

#[test]
fn pipe_to_router_with_keep_id_true_fails_if_both_routers_belong_to_the_same_worker() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let router1bis = ctx
            .worker1
            .create_router(RouterOptions::new(media_codecs()))
            .await
            .expect("Failed to create router1bis");

        assert!(ctx
            .router1
            .pipe_producer_to_router(ctx.video_producer.id(), {
                let mut options = PipeToRouterOptions::new(router1bis.id());

                // Default value is true.
                options.keep_id = true;

                options
            })
            .await
            .is_err());
    });
}

#[test]
fn pipe_to_router_with_keep_id_false_does_not_fail_if_both_routers_belong_to_the_same_worker() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let router1bis = ctx
            .worker1
            .create_router(RouterOptions::new(media_codecs()))
            .await
            .expect("Failed to create router1bis");

        let PipeProducerToRouterPair { pipe_producer, .. } = ctx
            .router1
            .pipe_producer_to_router(ctx.video_producer.id(), {
                let mut options = PipeToRouterOptions::new(router1bis.id());

                options.keep_id = false;

                options
            })
            .await
            .expect("Failed to pipe video producer to router");

        let pipe_producer = pipe_producer.into_inner();

        assert_ne!(pipe_producer.id(), ctx.video_producer.id());
    });
}

#[test]
fn pipe_to_router_succeeds_with_data() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let PipeDataProducerToRouterPair {
            pipe_data_consumer,
            pipe_data_producer,
        } = ctx
            .router1
            .pipe_data_producer_to_router(
                ctx.data_producer.id(),
                PipeToRouterOptions::new(ctx.router2.id()),
            )
            .await
            .expect("Failed to pipe data producer to router");

        let pipe_data_producer = pipe_data_producer.into_inner();
        let dump1 = ctx.router1.dump().await.expect("Failed to dump router1");

        // There should be two Transports in router1:
        // - WebRtcTransport for audio_producer, video_producer and data_producer.
        // - PipeTransport between router1 and router2.
        assert_eq!(dump1.transport_ids.len(), 2);

        let dump2 = ctx.router2.dump().await.expect("Failed to dump router2");

        // There should be two Transports in router2:
        // - WebRtcTransport for audio_consumer, video_consumer and data_consumer.
        // - PipeTransport between router2 and router1.
        assert_eq!(dump2.transport_ids.len(), 2);

        assert!(!pipe_data_consumer.closed());
        assert_eq!(pipe_data_consumer.r#type(), DataConsumerType::Sctp);

        {
            let sctp_stream_parameters = pipe_data_consumer
                .sctp_stream_parameters()
                .expect("Pipe data consumer has no SCTP stream parameters");

            assert!(!sctp_stream_parameters.ordered());
            assert_eq!(sctp_stream_parameters.max_packet_life_time(), Some(5000));
            assert_eq!(sctp_stream_parameters.max_retransmits(), None);
        }

        assert_eq!(pipe_data_consumer.label(), "foo");
        assert_eq!(pipe_data_consumer.protocol(), "bar");

        assert_eq!(pipe_data_producer.id(), ctx.data_producer.id());
        assert!(!pipe_data_producer.closed());
        assert_eq!(pipe_data_producer.r#type(), DataProducerType::Sctp);

        {
            let sctp_stream_parameters = pipe_data_producer
                .sctp_stream_parameters()
                .expect("Pipe data producer has no SCTP stream parameters");

            assert!(!sctp_stream_parameters.ordered());
            assert_eq!(sctp_stream_parameters.max_packet_life_time(), Some(5000));
            assert_eq!(sctp_stream_parameters.max_retransmits(), None);
        }

        assert_eq!(pipe_data_producer.label(), "foo");
        assert_eq!(pipe_data_producer.protocol(), "bar");
    });
}

#[test]
fn consume_data_for_a_pipe_data_producer_succeeds() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let PipeDataProducerToRouterPair {
            pipe_data_producer, ..
        } = ctx
            .router1
            .pipe_data_producer_to_router(
                ctx.data_producer.id(),
                PipeToRouterOptions::new(ctx.router2.id()),
            )
            .await
            .expect("Failed to pipe data producer to router");

        let pipe_data_producer = pipe_data_producer.into_inner();

        let data_consumer = ctx
            .webrtc_transport2
            .consume_data(DataConsumerOptions::new_sctp(pipe_data_producer.id()))
            .await
            .expect("Failed to consume data");

        assert!(!data_consumer.closed());
        assert_eq!(data_consumer.r#type(), DataConsumerType::Sctp);

        {
            let sctp_stream_parameters = data_consumer
                .sctp_stream_parameters()
                .expect("Data consumer has no SCTP stream parameters");

            assert!(!sctp_stream_parameters.ordered());
            assert_eq!(sctp_stream_parameters.max_packet_life_time(), Some(5000));
            assert_eq!(sctp_stream_parameters.max_retransmits(), None);
        }

        assert_eq!(data_consumer.label(), "foo");
        assert_eq!(data_consumer.protocol(), "bar");
    });
}

#[test]
fn consume_data_for_a_pipe_data_producer_succeeds_with_subchannels() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let direct_transport1 = ctx
            .router1
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create direct_transport1");

        let data_producer = direct_transport1
            .produce_data({
                let mut options = DataProducerOptions::new_direct();

                options.label = "foo".to_string();
                options.protocol = "bar".to_string();

                options
            })
            .await
            .expect("Failed to produce data");

        let direct_data_producer = direct_data_producer(&data_producer);

        let PipeDataProducerToRouterPair {
            pipe_data_consumer, ..
        } = ctx
            .router1
            .pipe_data_producer_to_router(
                data_producer.id(),
                PipeToRouterOptions::new(ctx.router2.id()),
            )
            .await
            .expect("Failed to pipe data producer to router");

        let direct_transport2 = ctx
            .router2
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create direct_transport2");

        let direct_data_consumer = direct_transport2
            .consume_data(DataConsumerOptions::new_direct(
                data_producer.id(),
                Some(vec![123, 666, 777]),
            ))
            .await
            .expect("Failed to consume data");

        // Resolved with all received messages once the last sent one is received.
        let (received_tx, received_rx) = async_oneshot::oneshot::<Vec<String>>();

        let _handler = direct_data_consumer.on_message({
            let received_tx = Mutex::new(Some(received_tx));
            let received_messages = Mutex::new(Vec::<String>::new());

            move |message| {
                let received_message = message_to_string(message);
                let is_last_message = received_message == "bye";

                received_messages.lock().push(received_message);

                if is_last_message {
                    if let Some(mut received_tx) = received_tx.lock().take() {
                        let _ = received_tx.send(received_messages.lock().clone());
                    }
                }
            }
        });

        // The `pipe_data_consumer` is not subscribed to any subchannel, so it must allow the
        // message to pass through and reach the final `direct_data_consumer`.
        direct_data_producer
            .send(
                DataMessage::String(Cow::Borrowed(b"hello1")),
                Some(vec![123, 124]),
                Some(666),
                None,
            )
            .expect("Failed to send message");

        // Subscribe `pipe_data_consumer` to subchannels 123, 124 and 666.
        pipe_data_consumer
            .set_subchannels(vec![123, 124, 666])
            .await
            .expect("Failed to set subchannels");

        // The `pipe_data_consumer` is subscribed to subchannels 123 and 666 so it must allow
        // the message to pass through and reach the final `direct_data_consumer`.
        direct_data_producer
            .send(
                DataMessage::String(Cow::Borrowed(b"hello2")),
                Some(vec![123]),
                Some(666),
                None,
            )
            .expect("Failed to send message");

        // The `pipe_data_consumer` is subscribed to subchannels 124 and 666 so it must allow
        // the message to pass through, however the final `direct_data_consumer` is not
        // subscribed to subchannel 124 so the message must not reach it.
        direct_data_producer
            .send(
                DataMessage::String(Cow::Borrowed(b"hello3")),
                Some(vec![124]),
                Some(666),
                None,
            )
            .expect("Failed to send message");

        // The `pipe_data_consumer` is not subscribed to subchannel 125 so it must not allow
        // the message to pass through.
        direct_data_producer
            .send(
                DataMessage::String(Cow::Borrowed(b"hello4")),
                Some(vec![125]),
                Some(666),
                None,
            )
            .expect("Failed to send message");

        // The final `direct_data_consumer` is subscribed to subchannel 666 so it must not
        // receive the message.
        direct_data_producer
            .send(
                DataMessage::String(Cow::Borrowed(b"hello5")),
                Some(vec![123]),
                None,
                Some(666),
            )
            .expect("Failed to send message");

        // The final `direct_data_consumer` is subscribed to subchannel 777 so it must not
        // receive the message.
        direct_data_producer
            .send(
                DataMessage::String(Cow::Borrowed(b"hello6")),
                None,
                Some(123),
                Some(777),
            )
            .expect("Failed to send message");

        // Send a message without subchannels so it's guaranteed that it will reach the final
        // `direct_data_consumer`. And wait for reception of this message so at this time we
        // know that previous ones already reached the final `direct_data_consumer`.
        direct_data_producer
            .send(DataMessage::String(Cow::Borrowed(b"bye")), None, None, None)
            .expect("Failed to send message");

        let received_messages = received_rx.await.expect("Failed to receive messages");

        assert_eq!(received_messages, ["hello1", "hello2", "bye"]);
    });
}

#[test]
fn pipe_data_consumer_and_pipe_data_producer_stats_do_not_count_the_subchannels_header() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let direct_transport1 = ctx
            .router1
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create direct_transport1");

        let data_producer = direct_transport1
            .produce_data(DataProducerOptions::new_direct())
            .await
            .expect("Failed to produce data");

        let direct_data_producer = direct_data_producer(&data_producer);

        let PipeDataProducerToRouterPair {
            pipe_data_consumer,
            pipe_data_producer,
        } = ctx
            .router1
            .pipe_data_producer_to_router(
                data_producer.id(),
                PipeToRouterOptions::new(ctx.router2.id()),
            )
            .await
            .expect("Failed to pipe data producer to router");

        let direct_transport2 = ctx
            .router2
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create direct_transport2");

        let direct_data_consumer = direct_transport2
            .consume_data(DataConsumerOptions::new_direct(data_producer.id(), None))
            .await
            .expect("Failed to consume data");

        // Resolved once the last sent message is received.
        let (received_tx, received_rx) = async_oneshot::oneshot::<()>();

        let _handler = direct_data_consumer.on_message({
            let received_tx = Mutex::new(Some(received_tx));

            move |message| {
                if message_to_string(message) == "bye" {
                    if let Some(mut received_tx) = received_tx.lock().take() {
                        let _ = received_tx.send(());
                    }
                }
            }
        });

        direct_data_producer
            .send(
                DataMessage::String(Cow::Borrowed(b"hello")),
                Some(vec![123, 456]),
                Some(789),
                None,
            )
            .expect("Failed to send message");
        direct_data_producer
            .send(DataMessage::String(Cow::Borrowed(b"bye")), None, None, None)
            .expect("Failed to send message");

        // Wait for reception of the last message so at this time we know that the previous
        // one already went through the pipe.
        received_rx.await.expect("Failed to receive message");

        let sent_bytes = ("hello".len() + "bye".len()) as u64;

        let pipe_data_consumer_stats = pipe_data_consumer
            .get_stats()
            .await
            .expect("Failed to get pipe data consumer stats");

        assert_eq!(pipe_data_consumer_stats.len(), 1);
        assert_eq!(pipe_data_consumer_stats[0].messages_sent, 2);
        assert_eq!(pipe_data_consumer_stats[0].bytes_sent, sent_bytes);

        let pipe_data_producer_stats = pipe_data_producer
            .into_inner()
            .get_stats()
            .await
            .expect("Failed to get pipe data producer stats");

        assert_eq!(pipe_data_producer_stats.len(), 1);
        assert_eq!(pipe_data_producer_stats[0].messages_received, 2);
        assert_eq!(pipe_data_producer_stats[0].bytes_received, sent_bytes);
    });
}

#[test]
fn consume_data_for_a_pipe_data_producer_succeeds_with_ignored_subchannel() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let direct_transport1 = ctx
            .router1
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create direct_transport1");

        let data_producer = direct_transport1
            .produce_data({
                let mut options = DataProducerOptions::new_direct();

                options.label = "foo".to_string();
                options.protocol = "bar".to_string();

                options
            })
            .await
            .expect("Failed to produce data");

        let direct_data_producer = direct_data_producer(&data_producer);

        let PipeDataProducerToRouterPair {
            pipe_data_consumer, ..
        } = ctx
            .router1
            .pipe_data_producer_to_router(
                data_producer.id(),
                PipeToRouterOptions::new(ctx.router2.id()),
            )
            .await
            .expect("Failed to pipe data producer to router");

        let direct_transport2 = ctx
            .router2
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create direct_transport2");

        let direct_data_consumer1 = direct_transport2
            .consume_data(DataConsumerOptions::new_direct(
                data_producer.id(),
                Some(vec![111]),
            ))
            .await
            .expect("Failed to consume data");

        let direct_data_consumer2 = direct_transport2
            .consume_data(DataConsumerOptions::new_direct(
                data_producer.id(),
                Some(vec![222]),
            ))
            .await
            .expect("Failed to consume data");

        // A pipe DataConsumer must be subscribed to the union of the subchannels of all the
        // DataConsumers behind it.
        pipe_data_consumer
            .set_subchannels(vec![111, 222])
            .await
            .expect("Failed to set subchannels");

        // Resolved once both final DataConsumers have received the last sent message.
        let mut received_rxs = Vec::new();
        let mut handlers = Vec::new();

        for direct_data_consumer in [&direct_data_consumer1, &direct_data_consumer2] {
            let (received_tx, received_rx) = async_oneshot::oneshot::<Vec<String>>();

            received_rxs.push(received_rx);
            handlers.push(direct_data_consumer.on_message({
                let received_tx = Mutex::new(Some(received_tx));
                let received_messages = Mutex::new(Vec::<String>::new());

                move |message| {
                    let received_message = message_to_string(message);
                    let is_last_message = received_message == "bye";

                    received_messages.lock().push(received_message);

                    // Resolve once the last sent message is received.
                    if is_last_message {
                        if let Some(mut received_tx) = received_tx.lock().take() {
                            let _ = received_tx.send(received_messages.lock().clone());
                        }
                    }
                }
            }));
        }

        // The `pipe_data_consumer` is subscribed to subchannel 111, but being a pipe
        // DataConsumer it must not apply `ignored_subchannel` itself. Otherwise it would drop
        // the message for every DataConsumer behind it rather than just for
        // `direct_data_consumer1`. `ignored_subchannel` travels within the message and is
        // applied by the final DataConsumers, so `direct_data_consumer2` must still receive
        // it.
        direct_data_producer
            .send(
                DataMessage::String(Cow::Borrowed(b"hello1")),
                None,
                None,
                Some(111),
            )
            .expect("Failed to send message");

        // Send a message without subchannels so it's guaranteed that it will reach both final
        // DataConsumers. And wait for reception of this message so at this time we know
        // whether the previous one reached them.
        direct_data_producer
            .send(DataMessage::String(Cow::Borrowed(b"bye")), None, None, None)
            .expect("Failed to send message");

        let mut received_messages = Vec::new();

        for received_rx in received_rxs {
            received_messages.push(received_rx.await.expect("Failed to receive messages"));
        }

        assert_eq!(received_messages[0], ["bye"]);
        assert_eq!(received_messages[1], ["hello1", "bye"]);
    });
}

#[test]
fn pipe_to_router_called_twice_generates_a_single_pipe_transport_pair() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let router_a = ctx
            .worker1
            .create_router(RouterOptions::new(media_codecs()))
            .await
            .expect("Failed to create router_a");

        let router_b = ctx
            .worker2
            .create_router(RouterOptions::new(media_codecs()))
            .await
            .expect("Failed to create router_b");

        let transport_a1 = router_a
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(udp_listen_info()),
            ))
            .await
            .expect("Failed to create transport_a1");

        let transport_a2 = router_a
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(udp_listen_info()),
            ))
            .await
            .expect("Failed to create transport_a2");

        let audio_producer_a1 = transport_a1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let audio_producer_a2 = transport_a2
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let (result1, result2) = future::zip(
            router_a.pipe_producer_to_router(
                audio_producer_a1.id(),
                PipeToRouterOptions::new(router_b.id()),
            ),
            router_a.pipe_producer_to_router(
                audio_producer_a2.id(),
                PipeToRouterOptions::new(router_b.id()),
            ),
        )
        .await;

        let _pair1 = result1.expect("Failed to pipe audio_producer_a1 to router");
        let _pair2 = result2.expect("Failed to pipe audio_producer_a2 to router");

        let dump1 = router_a.dump().await.expect("Failed to dump router_a");

        // There should be 3 Transports in router_a:
        // - WebRtcTransport for audio_producer_a1 and audio_producer_a2.
        // - PipeTransport between router_a and router_b.
        assert_eq!(dump1.transport_ids.len(), 3);

        let dump2 = router_b.dump().await.expect("Failed to dump router_b");

        // There should be 1 Transport in router_b:
        // - PipeTransport between router_a and router_b.
        assert_eq!(dump2.transport_ids.len(), 1);
    });
}

#[test]
fn pipe_transport_removes_bwe_stuff_from_rtp_parameters() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let pipe_transport = ctx
            .router1
            .create_pipe_transport(PipeTransportOptions::new(udp_listen_info()))
            .await
            .expect("Failed to create Pipe transport");

        let producer = pipe_transport
            .produce(ProducerOptions::new(
                MediaKind::Video,
                RtpParameters {
                    mid: Some("VIDEO".to_string()),
                    codecs: vec![RtpCodecParameters::Video {
                        mime_type: MimeTypeVideo::Vp8,
                        payload_type: 112,
                        clock_rate: NonZeroU32::new(90000).unwrap(),
                        parameters: RtpCodecParametersParameters::default(),
                        rtcp_feedback: vec![
                            RtcpFeedback::NackPli,
                            RtcpFeedback::GoogRemb,
                            RtcpFeedback::TransportCc,
                        ],
                    }],
                    header_extensions: vec![
                        RtpHeaderExtensionParameters {
                            uri: RtpHeaderExtensionUri::AbsSendTime,
                            id: 4,
                            encrypt: None,
                            parameters: RtpCodecParametersParameters::default(),
                        },
                        RtpHeaderExtensionParameters {
                            uri: RtpHeaderExtensionUri::TransportWideCcDraft01,
                            id: 5,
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
                    encodings: vec![RtpEncodingParameters {
                        ssrc: Some(22222222),
                        ..RtpEncodingParameters::default()
                    }],
                    rtcp: RtcpParameters {
                        cname: Some("video-1".to_string()),
                        ..RtcpParameters::default()
                    },
                    msid: None,
                },
            ))
            .await
            .expect("Failed to produce");

        assert_eq!(
            producer.rtp_parameters().header_extensions,
            vec![RtpHeaderExtensionParameters {
                uri: RtpHeaderExtensionUri::VideoOrientation,
                id: 13,
                encrypt: Some(false),
                parameters: RtpCodecParametersParameters::default(),
            }]
        );
        assert_eq!(
            producer.rtp_parameters().codecs[0].rtcp_feedback(),
            &[RtcpFeedback::NackPli]
        );

        let consumer = pipe_transport
            .consume(ConsumerOptions::new(
                producer.id(),
                RtpCapabilities::default(),
            ))
            .await
            .expect("Failed to consume");

        for header_extension in &consumer.rtp_parameters().header_extensions {
            assert_ne!(header_extension.uri, RtpHeaderExtensionUri::AbsSendTime);
            assert_ne!(
                header_extension.uri,
                RtpHeaderExtensionUri::TransportWideCcDraft01
            );
        }

        for codec in &consumer.rtp_parameters().codecs {
            assert!(!codec.rtcp_feedback().contains(&RtcpFeedback::GoogRemb));
            assert!(!codec.rtcp_feedback().contains(&RtcpFeedback::TransportCc));
        }
    });
}

#[test]
fn piped_data_messages_of_exactly_max_send_message_size_are_delivered() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        // The piped DataConsumer prepends an encoded subchannels header to the payload of every
        // message it sends. That header is internal framing, so it must not count against
        // `max_send_message_size` nor `max_receive_message_size` and a message of exactly
        // `max_send_message_size` must still cross the PipeTransport.
        let max_message_size: u32 = 1024;
        let subchannel: u16 = 1;

        let direct_transport1 = ctx
            .router1
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create direct_transport1");

        let data_producer = direct_transport1
            .produce_data(DataProducerOptions::new_direct())
            .await
            .expect("Failed to produce data");

        let direct_data_producer = direct_data_producer(&data_producer);

        let _pair = ctx
            .router1
            .pipe_data_producer_to_router(data_producer.id(), {
                let mut options = PipeToRouterOptions::new(ctx.router2.id());

                options.max_send_message_size = max_message_size;
                options.max_receive_message_size = max_message_size;

                options
            })
            .await
            .expect("Failed to pipe data producer to router");

        let direct_transport2 = ctx
            .router2
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create direct_transport2");

        let data_consumer = direct_transport2
            .consume_data(DataConsumerOptions::new_direct(
                data_producer.id(),
                Some(vec![subchannel]),
            ))
            .await
            .expect("Failed to consume data");

        // Resolved with all received messages once the last sent one is received.
        let (received_tx, received_rx) = async_oneshot::oneshot::<Vec<Vec<u8>>>();

        let _handler = data_consumer.on_message({
            let received_tx = Mutex::new(Some(received_tx));
            let received_messages = Mutex::new(Vec::<Vec<u8>>::new());

            move |message| {
                let payload = match message {
                    DataMessage::String(payload) | DataMessage::Binary(payload) => payload.to_vec(),
                    DataMessage::EmptyString | DataMessage::EmptyBinary => Vec::new(),
                };
                let is_last_message = payload.as_slice() == b"bye";

                received_messages.lock().push(payload);

                if is_last_message {
                    if let Some(mut received_tx) = received_tx.lock().take() {
                        let _ = received_tx.send(received_messages.lock().clone());
                    }
                }
            }
        });

        let too_large_message = vec![b'a'; max_message_size as usize + 1];
        let largest_allowed_message = vec![b'b'; max_message_size as usize];

        // Must be rejected by the piped DataConsumer, which never sends it.
        direct_data_producer
            .send(
                DataMessage::Binary(Cow::Borrowed(too_large_message.as_slice())),
                Some(vec![subchannel]),
                Some(subchannel),
                None,
            )
            .expect("Failed to send message");

        // Must be delivered even though the encoded subchannels header makes its payload
        // larger than `max_send_message_size` while in transit.
        direct_data_producer
            .send(
                DataMessage::Binary(Cow::Borrowed(largest_allowed_message.as_slice())),
                Some(vec![subchannel]),
                Some(subchannel),
                None,
            )
            .expect("Failed to send message");

        // Send a message without subchannels so it's guaranteed that it will reach the final
        // DataConsumer. And wait for reception of this message so at this time we know
        // whether the previous ones also arrived.
        direct_data_producer
            .send(DataMessage::String(Cow::Borrowed(b"bye")), None, None, None)
            .expect("Failed to send message");

        let received_messages = received_rx.await.expect("Failed to receive messages");

        // The too large message must have been dropped by the piped DataConsumer.
        assert_eq!(
            received_messages,
            [largest_allowed_message, b"bye".to_vec()]
        );
    });
}

#[test]
fn weak() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let pipe_transport = ctx
            .router1
            .create_pipe_transport(PipeTransportOptions::new(udp_listen_info()))
            .await
            .expect("Failed to create Pipe transport");

        let weak_pipe_transport = pipe_transport.downgrade();

        assert!(weak_pipe_transport.upgrade().is_some());

        drop(pipe_transport);

        assert!(weak_pipe_transport.upgrade().is_none());
    });
}
