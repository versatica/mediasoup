use crate::test_utils::{create_rtcp_sender_report_packet, create_rtp_packet};
use futures_lite::future;
use hash_hasher::{HashedMap, HashedSet};
use mediasoup::prelude::*;
use parking_lot::Mutex;
use std::env;
use std::net::{IpAddr, Ipv4Addr};
use std::num::{NonZeroU32, NonZeroU8};
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Arc;

#[derive(Debug, PartialEq)]
struct CustomAppData {
    foo: u8,
    bar: &'static str,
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
            parameters: RtpCodecParametersParameters::from([("foo", "111".into())]),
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
            // Will be ignored.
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
    ])
}

fn audio_producer_options() -> ProducerOptions {
    let mut options = ProducerOptions::new(
        MediaKind::Audio,
        RtpParameters {
            mid: Some("AUDIO".to_string()),
            codecs: vec![RtpCodecParameters::Audio {
                mime_type: MimeTypeAudio::Opus,
                payload_type: 0,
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
            // Missing encodings on purpose.
            encodings: vec![],
            rtcp: RtcpParameters {
                cname: Some("audio-1".to_string()),
                ..RtcpParameters::default()
            },
            msid: None,
        },
    );

    options.app_data = AppData::new(CustomAppData { foo: 1, bar: "2" });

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
            encodings: vec![
                RtpEncodingParameters {
                    ssrc: Some(22222222),
                    rtx: Some(RtpEncodingParametersRtx { ssrc: 22222223 }),
                    scalability_mode: Some("L1T3".to_string()),
                    max_bitrate: Some(2000000),
                    ..RtpEncodingParameters::default()
                },
                RtpEncodingParameters {
                    ssrc: Some(22222224),
                    rtx: Some(RtpEncodingParametersRtx { ssrc: 22222225 }),
                    ..RtpEncodingParameters::default()
                },
                RtpEncodingParameters {
                    ssrc: Some(22222226),
                    rtx: Some(RtpEncodingParametersRtx { ssrc: 22222227 }),
                    ..RtpEncodingParameters::default()
                },
                RtpEncodingParameters {
                    ssrc: Some(22222228),
                    rtx: Some(RtpEncodingParametersRtx { ssrc: 22222229 }),
                    ..RtpEncodingParameters::default()
                },
            ],
            rtcp: RtcpParameters {
                cname: Some("video-1".to_string()),
                ..RtcpParameters::default()
            },
            msid: None,
        },
    );

    options.app_data = AppData::new(CustomAppData { foo: 1, bar: "2" });

    options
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
                rtcp_feedback: vec![],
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

fn direct_audio_producer_options() -> ProducerOptions {
    ProducerOptions::new(
        MediaKind::Audio,
        RtpParameters {
            mid: Some("AUDIO".to_string()),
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
    )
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

async fn create_context() -> (Worker, Router, WebRtcTransport, WebRtcTransport) {
    let worker_manager = WorkerManager::new();

    let worker = worker_manager
        .create_worker(WorkerSettings::default())
        .await
        .expect("Failed to create worker");

    let router = worker
        .create_router(RouterOptions::new(media_codecs()))
        .await
        .expect("Failed to create router");

    let webrtc_transport1 = router
        .create_webrtc_transport(WebRtcTransportOptions::new(
            WebRtcTransportListenInfos::new(udp_listen_info()),
        ))
        .await
        .expect("Failed to create WebRTC transport");

    let webrtc_transport2 = router
        .create_webrtc_transport(WebRtcTransportOptions::new(
            WebRtcTransportListenInfos::new(udp_listen_info()),
        ))
        .await
        .expect("Failed to create WebRTC transport");

    (worker, router, webrtc_transport1, webrtc_transport2)
}

#[test]
fn webrtc_transport1_produce_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router, webrtc_transport1, _webrtc_transport2) = create_context().await;
        let new_producer_ids = Arc::new(Mutex::new(Vec::<ProducerId>::new()));

        let _handler = webrtc_transport1.on_new_producer(Arc::new({
            let new_producer_ids = Arc::clone(&new_producer_ids);

            move |producer| {
                new_producer_ids.lock().push(producer.id());
            }
        }));

        let audio_producer = webrtc_transport1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        assert_eq!(*new_producer_ids.lock(), vec![audio_producer.id()]);
        assert!(!audio_producer.closed());
        assert_eq!(audio_producer.kind(), MediaKind::Audio);
        assert_eq!(audio_producer.r#type(), ProducerType::Simple);
        assert!(!audio_producer.paused());
        assert_eq!(audio_producer.score(), vec![]);
        assert_eq!(
            audio_producer.app_data().downcast_ref::<CustomAppData>(),
            Some(&CustomAppData { foo: 1, bar: "2" }),
        );

        let router_dump = router.dump().await.expect("Failed to dump router");

        assert_eq!(router_dump.map_producer_id_consumer_ids, {
            let mut map = HashedMap::default();
            map.insert(audio_producer.id(), HashedSet::default());
            map
        });
        assert_eq!(
            router_dump.map_consumer_id_producer_id,
            HashedMap::default()
        );

        let webrtc_transport1_dump = webrtc_transport1
            .dump()
            .await
            .expect("Failed to dump WebRTC transport");

        assert_eq!(webrtc_transport1_dump.id, webrtc_transport1.id());
        assert_eq!(
            webrtc_transport1_dump.producer_ids,
            vec![audio_producer.id()]
        );
        assert_eq!(webrtc_transport1_dump.consumer_ids, vec![]);
    });
}

#[test]
fn webrtc_transport2_produce_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router, _webrtc_transport1, webrtc_transport2) = create_context().await;
        let new_producer_ids = Arc::new(Mutex::new(Vec::<ProducerId>::new()));

        let _handler = webrtc_transport2.on_new_producer(Arc::new({
            let new_producer_ids = Arc::clone(&new_producer_ids);

            move |producer| {
                new_producer_ids.lock().push(producer.id());
            }
        }));

        let video_producer = webrtc_transport2
            .produce(video_producer_options())
            .await
            .expect("Failed to produce video");

        assert_eq!(*new_producer_ids.lock(), vec![video_producer.id()]);
        assert!(!video_producer.closed());
        assert_eq!(video_producer.kind(), MediaKind::Video);
        assert_eq!(video_producer.r#type(), ProducerType::Simulcast);
        assert!(!video_producer.paused());
        assert_eq!(video_producer.score(), vec![]);
        assert_eq!(
            video_producer.app_data().downcast_ref::<CustomAppData>(),
            Some(&CustomAppData { foo: 1, bar: "2" }),
        );

        let router_dump = router.dump().await.expect("Failed to dump router");

        assert_eq!(
            router_dump
                .map_producer_id_consumer_ids
                .get(&video_producer.id()),
            Some(&HashedSet::default())
        );
        assert!(router_dump.map_consumer_id_producer_id.is_empty());

        let webrtc_transport2_dump = webrtc_transport2
            .dump()
            .await
            .expect("Failed to dump WebRTC transport");

        assert_eq!(webrtc_transport2_dump.id, webrtc_transport2.id());
        assert_eq!(
            webrtc_transport2_dump.producer_ids,
            vec![video_producer.id()]
        );
        assert_eq!(webrtc_transport2_dump.consumer_ids, vec![]);
    });
}

#[test]
fn webrtc_transport1_produce_without_header_extensions_and_rtcp_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, _webrtc_transport2) = create_context().await;
        let new_producer_ids = Arc::new(Mutex::new(Vec::<ProducerId>::new()));

        let _handler = webrtc_transport1.on_new_producer(Arc::new({
            let new_producer_ids = Arc::clone(&new_producer_ids);

            move |producer| {
                new_producer_ids.lock().push(producer.id());
            }
        }));

        let audio_producer = webrtc_transport1
            .produce({
                let mut options = ProducerOptions::new(
                    MediaKind::Audio,
                    RtpParameters {
                        mid: Some("AUDIO2".to_string()),
                        codecs: vec![RtpCodecParameters::Audio {
                            mime_type: MimeTypeAudio::Opus,
                            payload_type: 0,
                            clock_rate: NonZeroU32::new(48000).unwrap(),
                            channels: NonZeroU8::new(2).unwrap(),
                            parameters: audio_codec_parameters(),
                            rtcp_feedback: vec![],
                        }],
                        header_extensions: vec![],
                        encodings: vec![],
                        rtcp: RtcpParameters::default(),
                        msid: None,
                    },
                );

                options.app_data = AppData::new(CustomAppData { foo: 1, bar: "2" });

                options
            })
            .await
            .expect("Failed to produce audio");

        assert_eq!(*new_producer_ids.lock(), vec![audio_producer.id()]);
        assert!(!audio_producer.closed());
        assert_eq!(audio_producer.kind(), MediaKind::Audio);
        assert_eq!(audio_producer.r#type(), ProducerType::Simple);
        assert!(!audio_producer.paused());
        assert_eq!(audio_producer.score(), vec![]);
        assert_eq!(
            audio_producer.app_data().downcast_ref::<CustomAppData>(),
            Some(&CustomAppData { foo: 1, bar: "2" }),
        );
    });
}

#[test]
fn webrtc_transport1_produce_with_wrong_arguments_fails() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, _webrtc_transport2) = create_context().await;

        assert!(matches!(
            webrtc_transport1
                .produce(ProducerOptions::new(
                    MediaKind::Audio,
                    RtpParameters::default()
                ))
                .await,
            Err(ProduceError::Request(RequestError::TypeError { .. }))
        ));

        // Missing or empty rtp_parameters.encodings.
        assert!(matches!(
            webrtc_transport1
                .produce(ProducerOptions::new(
                    MediaKind::Video,
                    RtpParameters {
                        mid: None,
                        codecs: vec![
                            RtpCodecParameters::Video {
                                mime_type: MimeTypeVideo::H264,
                                payload_type: 112,
                                clock_rate: NonZeroU32::new(90000).unwrap(),
                                parameters: RtpCodecParametersParameters::from([
                                    ("packetization-mode", 1_u32.into()),
                                    ("profile-level-id", "4d0032".into()),
                                ]),
                                rtcp_feedback: vec![],
                            },
                            RtpCodecParameters::Video {
                                mime_type: MimeTypeVideo::Rtx,
                                payload_type: 113,
                                clock_rate: NonZeroU32::new(90000).unwrap(),
                                parameters: RtpCodecParametersParameters::from([(
                                    "apt",
                                    112_u32.into(),
                                )]),
                                rtcp_feedback: vec![],
                            },
                        ],
                        header_extensions: vec![],
                        encodings: vec![],
                        rtcp: RtcpParameters {
                            cname: Some("qwerty".to_string()),
                            ..RtcpParameters::default()
                        },
                        msid: None,
                    },
                ))
                .await,
            Err(ProduceError::Request(RequestError::TypeError { .. }))
        ));

        // Wrong apt in RTX codec.
        assert!(matches!(
            webrtc_transport1
                .produce(ProducerOptions::new(
                    MediaKind::Audio,
                    RtpParameters {
                        mid: None,
                        codecs: vec![
                            RtpCodecParameters::Video {
                                mime_type: MimeTypeVideo::H264,
                                payload_type: 112,
                                clock_rate: NonZeroU32::new(90000).unwrap(),
                                parameters: RtpCodecParametersParameters::from([
                                    ("packetization-mode", 1_u32.into()),
                                    ("profile-level-id", "4d0032".into()),
                                ]),
                                rtcp_feedback: vec![],
                            },
                            RtpCodecParameters::Video {
                                mime_type: MimeTypeVideo::Rtx,
                                payload_type: 113,
                                clock_rate: NonZeroU32::new(90000).unwrap(),
                                parameters: RtpCodecParametersParameters::from([(
                                    "apt",
                                    111_u32.into(),
                                )]),
                                rtcp_feedback: vec![],
                            },
                        ],
                        header_extensions: vec![],
                        encodings: vec![RtpEncodingParameters {
                            ssrc: Some(6666),
                            rtx: Some(RtpEncodingParametersRtx { ssrc: 6667 }),
                            ..RtpEncodingParameters::default()
                        }],
                        rtcp: RtcpParameters {
                            cname: Some("video-1".to_string()),
                            ..RtcpParameters::default()
                        },
                        msid: None,
                    },
                ))
                .await,
            Err(ProduceError::FailedRtpParametersMapping(
                RtpParametersMappingError::MissingMediaCodecForRtx { .. }
            ))
        ));
    });
}

#[test]
fn webrtc_transport1_produce_with_unsupported_codecs_fails() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, _webrtc_transport2) = create_context().await;

        assert!(matches!(
            webrtc_transport1
                .produce(ProducerOptions::new(
                    MediaKind::Audio,
                    RtpParameters {
                        mid: None,
                        codecs: vec![RtpCodecParameters::Audio {
                            mime_type: MimeTypeAudio::Isac,
                            payload_type: 108,
                            clock_rate: NonZeroU32::new(32000).unwrap(),
                            channels: NonZeroU8::new(1).unwrap(),
                            parameters: RtpCodecParametersParameters::default(),
                            rtcp_feedback: vec![],
                        }],
                        header_extensions: vec![],
                        encodings: vec![RtpEncodingParameters {
                            ssrc: Some(1111),
                            ..RtpEncodingParameters::default()
                        }],
                        rtcp: RtcpParameters {
                            cname: Some("audio".to_string()),
                            ..RtcpParameters::default()
                        },
                        msid: None,
                    },
                ))
                .await,
            Err(ProduceError::FailedRtpParametersMapping(
                RtpParametersMappingError::UnsupportedCodec { .. }
            ))
        ));

        // Invalid H264 profile-level-id.
        assert!(matches!(
            webrtc_transport1
                .produce(ProducerOptions::new(
                    MediaKind::Video,
                    RtpParameters {
                        mid: None,
                        codecs: vec![
                            RtpCodecParameters::Video {
                                mime_type: MimeTypeVideo::H264,
                                payload_type: 112,
                                clock_rate: NonZeroU32::new(90000).unwrap(),
                                parameters: RtpCodecParametersParameters::from([
                                    ("packetization-mode", 1_u32.into()),
                                    ("profile-level-id", "CHICKEN".into()),
                                ]),
                                rtcp_feedback: vec![],
                            },
                            RtpCodecParameters::Video {
                                mime_type: MimeTypeVideo::Rtx,
                                payload_type: 113,
                                clock_rate: NonZeroU32::new(90000).unwrap(),
                                parameters: RtpCodecParametersParameters::from([(
                                    "apt",
                                    112_u32.into(),
                                )]),
                                rtcp_feedback: vec![],
                            },
                        ],
                        header_extensions: vec![],
                        encodings: vec![RtpEncodingParameters {
                            ssrc: Some(6666),
                            rtx: Some(RtpEncodingParametersRtx { ssrc: 6667 }),
                            ..RtpEncodingParameters::default()
                        }],
                        rtcp: RtcpParameters::default(),
                        msid: None,
                    },
                ))
                .await,
            Err(ProduceError::FailedRtpParametersMapping(
                RtpParametersMappingError::UnsupportedCodec { .. }
            ))
        ));
    });
}

#[test]
fn produce_with_already_used_mid_or_ssrc_fails() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, webrtc_transport2) = create_context().await;

        let audio_producer_options = || {
            ProducerOptions::new(
                MediaKind::Audio,
                RtpParameters {
                    mid: Some("AUDIO".to_string()),
                    codecs: vec![RtpCodecParameters::Audio {
                        mime_type: MimeTypeAudio::Opus,
                        payload_type: 0,
                        clock_rate: NonZeroU32::new(48000).unwrap(),
                        channels: NonZeroU8::new(2).unwrap(),
                        parameters: RtpCodecParametersParameters::default(),
                        rtcp_feedback: vec![],
                    }],
                    header_extensions: vec![],
                    encodings: vec![RtpEncodingParameters {
                        ssrc: Some(33333333),
                        ..RtpEncodingParameters::default()
                    }],
                    rtcp: RtcpParameters::default(),
                    msid: None,
                },
            )
        };
        let video_producer_options = || {
            ProducerOptions::new(
                MediaKind::Video,
                RtpParameters {
                    mid: Some("VIDEO2".to_string()),
                    codecs: vec![RtpCodecParameters::Video {
                        mime_type: MimeTypeVideo::H264,
                        payload_type: 112,
                        clock_rate: NonZeroU32::new(90000).unwrap(),
                        parameters: RtpCodecParametersParameters::from([
                            ("packetization-mode", 1_u32.into()),
                            ("profile-level-id", "4d0032".into()),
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
                        ssrc: Some(22222222),
                        ..RtpEncodingParameters::default()
                    }],
                    rtcp: RtcpParameters {
                        cname: Some("video-1".to_string()),
                        ..RtcpParameters::default()
                    },
                    msid: None,
                },
            )
        };

        let _audio_producer = webrtc_transport1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        assert!(webrtc_transport1
            .produce(audio_producer_options())
            .await
            .is_err());

        let _video_producer = webrtc_transport2
            .produce(video_producer_options())
            .await
            .expect("Failed to produce video");

        assert!(webrtc_transport2
            .produce(video_producer_options())
            .await
            .is_err());
    });
}

#[test]
fn produce_with_no_mid_and_with_single_encoding_without_rid_or_ssrc_fails() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, _webrtc_transport2) = create_context().await;

        assert!(webrtc_transport1
            .produce(ProducerOptions::new(
                MediaKind::Audio,
                RtpParameters {
                    mid: None,
                    codecs: vec![RtpCodecParameters::Audio {
                        mime_type: MimeTypeAudio::Opus,
                        payload_type: 111,
                        clock_rate: NonZeroU32::new(48000).unwrap(),
                        channels: NonZeroU8::new(2).unwrap(),
                        parameters: RtpCodecParametersParameters::default(),
                        rtcp_feedback: vec![],
                    }],
                    header_extensions: vec![],
                    encodings: vec![RtpEncodingParameters::default()],
                    rtcp: RtcpParameters::default(),
                    msid: None,
                },
            ))
            .await
            .is_err());
    });
}

#[test]
fn produce_with_single_encoding_and_no_temporal_layers_is_of_type_simple() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, _webrtc_transport2) = create_context().await;

        let producer = webrtc_transport1
            .produce(vp8_producer_options(vec![RtpEncodingParameters {
                ssrc: Some(11111111),
                ..RtpEncodingParameters::default()
            }]))
            .await
            .expect("Failed to produce");

        assert_eq!(producer.r#type(), ProducerType::Simple);
    });
}

#[test]
fn produce_with_single_encoding_and_temporal_layers_is_of_type_svc() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, _webrtc_transport2) = create_context().await;

        let producer = webrtc_transport1
            .produce(vp8_producer_options(vec![RtpEncodingParameters {
                ssrc: Some(11111111),
                scalability_mode: Some("L1T3".to_string()),
                ..RtpEncodingParameters::default()
            }]))
            .await
            .expect("Failed to produce");

        assert_eq!(producer.r#type(), ProducerType::Svc);
    });
}

#[test]
fn produce_with_multiple_encodings_is_of_type_simulcast() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, _webrtc_transport2) = create_context().await;

        let producer = webrtc_transport1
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
    });
}

#[test]
fn dump_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, webrtc_transport2) = create_context().await;

        let audio_producer = webrtc_transport1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let dump1 = audio_producer
            .dump()
            .await
            .expect("Failed to dump audio producer");

        assert_eq!(dump1.id, audio_producer.id());
        assert_eq!(dump1.kind, audio_producer.kind());
        assert_eq!(
            dump1.rtp_parameters.codecs,
            vec![RtpCodecParameters::Audio {
                mime_type: MimeTypeAudio::Opus,
                payload_type: 0,
                clock_rate: NonZeroU32::new(48000).unwrap(),
                channels: NonZeroU8::new(2).unwrap(),
                parameters: audio_codec_parameters(),
                rtcp_feedback: vec![],
            }]
        );
        assert_eq!(
            dump1.rtp_parameters.header_extensions,
            vec![
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::Mid,
                    id: 10,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::SsrcAudioLevel,
                    id: 12,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
            ]
        );
        assert_eq!(dump1.rtp_parameters.encodings.len(), 1);
        assert_eq!(
            dump1.rtp_parameters.encodings[0].codec_payload_type,
            Some(0)
        );
        // No RTP has been received yet, so there are no RTP streams.
        assert_eq!(dump1.rtp_streams, vec![]);
        assert_eq!(dump1.r#type, ProducerType::Simple);

        let video_producer = webrtc_transport2
            .produce(video_producer_options())
            .await
            .expect("Failed to produce video");

        let dump2 = video_producer
            .dump()
            .await
            .expect("Failed to dump video producer");

        assert_eq!(dump2.id, video_producer.id());
        assert_eq!(dump2.kind, video_producer.kind());
        assert_eq!(
            dump2.rtp_parameters.codecs,
            vec![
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
            ]
        );
        assert_eq!(
            dump2.rtp_parameters.header_extensions,
            vec![
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::Mid,
                    id: 10,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::VideoOrientation,
                    id: 13,
                    encrypt: Some(false),
                    parameters: RtpCodecParametersParameters::default(),
                },
            ]
        );
        assert_eq!(dump2.rtp_parameters.encodings.len(), 4);

        for (encoding, (ssrc, rtx_ssrc)) in dump2.rtp_parameters.encodings.iter().zip([
            (22222222, 22222223),
            (22222224, 22222225),
            (22222226, 22222227),
            (22222228, 22222229),
        ]) {
            assert_eq!(encoding.codec_payload_type, Some(112));
            assert_eq!(encoding.ssrc, Some(ssrc));
            assert_eq!(
                encoding.rtx,
                Some(RtpEncodingParametersRtx { ssrc: rtx_ssrc })
            );
        }

        assert_eq!(
            dump2.rtp_parameters.encodings[0].scalability_mode,
            Some("L1T3".to_string())
        );
        assert_eq!(dump2.rtp_parameters.encodings[0].max_bitrate, Some(2000000));

        // These encodings have no rid, so it must be None in rtp_mapping.
        assert_eq!(
            dump2
                .rtp_mapping
                .encodings
                .iter()
                .map(|encoding| (encoding.rid.clone(), encoding.ssrc))
                .collect::<Vec<_>>(),
            vec![
                (None, Some(22222222)),
                (None, Some(22222224)),
                (None, Some(22222226)),
                (None, Some(22222228)),
            ]
        );
        assert_eq!(dump2.rtp_streams, vec![]);
        assert_eq!(dump2.r#type, ProducerType::Simulcast);
    });
}

#[test]
fn dump_exposes_rid_in_rtp_mapping_encodings() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, _webrtc_transport2) = create_context().await;

        let video_producer = webrtc_transport1
            .produce(ProducerOptions::new(
                MediaKind::Video,
                RtpParameters {
                    mid: Some("VIDEO".to_string()),
                    codecs: vec![RtpCodecParameters::Video {
                        mime_type: MimeTypeVideo::Vp8,
                        payload_type: 96,
                        clock_rate: NonZeroU32::new(90000).unwrap(),
                        parameters: RtpCodecParametersParameters::default(),
                        rtcp_feedback: vec![],
                    }],
                    header_extensions: vec![RtpHeaderExtensionParameters {
                        uri: RtpHeaderExtensionUri::RtpStreamId,
                        id: 11,
                        encrypt: None,
                        parameters: RtpCodecParametersParameters::default(),
                    }],
                    encodings: ["r0", "r1", "r2"]
                        .into_iter()
                        .map(|rid| RtpEncodingParameters {
                            rid: Some(rid.to_string()),
                            ..RtpEncodingParameters::default()
                        })
                        .collect(),
                    rtcp: RtcpParameters {
                        cname: Some("video-rid".to_string()),
                        ..RtcpParameters::default()
                    },
                    msid: None,
                },
            ))
            .await
            .expect("Failed to produce video");

        let dump = video_producer
            .dump()
            .await
            .expect("Failed to dump video producer");

        assert_eq!(dump.r#type, ProducerType::Simulcast);
        assert_eq!(
            dump.rtp_mapping
                .encodings
                .iter()
                .map(|encoding| (encoding.rid.clone(), encoding.ssrc))
                .collect::<Vec<_>>(),
            vec![
                (Some("r0".to_string()), None),
                (Some("r1".to_string()), None),
                (Some("r2".to_string()), None),
            ]
        );
    });
}

#[test]
fn dump_exposes_rtp_streams_once_rtp_is_received() {
    init();

    future::block_on(async move {
        let (_worker, router, _webrtc_transport1, _webrtc_transport2) = create_context().await;

        let direct_transport = router
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create Direct transport");

        let audio_producer = direct_transport
            .produce(direct_audio_producer_options())
            .await
            .expect("Failed to produce audio");

        // No RTP has been received yet, so there are no RTP streams.
        assert_eq!(
            audio_producer
                .dump()
                .await
                .expect("Failed to dump audio producer")
                .rtp_streams,
            vec![]
        );

        direct_producer(&audio_producer)
            .send(create_rtp_packet(5, 1, 8, 4, None))
            .expect("Failed to send RTP packet");

        let dump = audio_producer
            .dump()
            .await
            .expect("Failed to dump audio producer");

        assert_eq!(dump.rtp_streams.len(), 1);

        let params = &dump.rtp_streams[0].params;

        assert_eq!(params.encoding_idx, 0);
        assert_eq!(params.ssrc, 5);
        assert_eq!(params.payload_type, 1);
        assert_eq!(params.mime_type, MimeType::Audio(MimeTypeAudio::Opus));
        assert_eq!(params.clock_rate, 48000);
        assert_eq!(params.cname, "audio-rtp");
        assert_eq!(params.rid, None);
        assert_eq!(params.rtx_ssrc, None);
        assert_eq!(params.rtx_payload_type, None);
    });
}

#[test]
fn get_stats_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router, webrtc_transport1, webrtc_transport2) = create_context().await;

        let audio_producer = webrtc_transport1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let video_producer = webrtc_transport2
            .produce(video_producer_options())
            .await
            .expect("Failed to produce video");

        assert_eq!(
            audio_producer
                .get_stats()
                .await
                .expect("Failed to get stats on audio producer"),
            vec![]
        );
        assert_eq!(
            video_producer
                .get_stats()
                .await
                .expect("Failed to get stats on video producer"),
            vec![]
        );

        let direct_transport = router
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create Direct transport");

        let direct_audio_producer = direct_transport
            .produce(direct_audio_producer_options())
            .await
            .expect("Failed to produce audio");

        // The inbound-rtp and codec stats objects only exist once the Producer has received RTP.
        direct_producer(&direct_audio_producer)
            .send(create_rtp_packet(5, 1, 8, 4, Some(&[0; 10])))
            .expect("Failed to send RTP packet");

        let stats = direct_audio_producer
            .get_stats()
            .await
            .expect("Failed to get stats on direct audio producer");

        let [Stats::InboundRtp(inbound_rtp_stats), Stats::Codec(codec_stats)] = stats.as_slice()
        else {
            panic!("Unexpected stats: {stats:?}");
        };

        assert!(inbound_rtp_stats.last_packet_received_timestamp.is_some());
        assert_eq!(
            inbound_rtp_stats,
            &InboundRtpStats {
                id: inbound_rtp_stats.id.clone(),
                timestamp: inbound_rtp_stats.timestamp,
                ssrc: 5,
                kind: MediaKind::Audio,
                transport_id: inbound_rtp_stats.transport_id.clone(),
                codec_id: inbound_rtp_stats.codec_id.clone(),
                remote_id: None,
                mid: Some("AUDIO".to_string()),
                rid: None,
                rtx_ssrc: None,
                packets_received: 1,
                bytes_received: 10,
                header_bytes_received: 12,
                packets_lost: 0,
                fraction_lost: 0.0,
                jitter: 0.0,
                packets_discarded: 0,
                packets_failed_decryption: 0,
                retransmitted_packets_received: None,
                retransmitted_bytes_received: None,
                packets_repaired: 0,
                nack_count: 0,
                pli_count: 0,
                fir_count: 0,
                last_packet_received_timestamp: inbound_rtp_stats.last_packet_received_timestamp,
                voice_activity_flag: None,
                score: inbound_rtp_stats.score,
                recv_bitrate: inbound_rtp_stats.recv_bitrate,
                recv_bitrate_by_layer: None,
            }
        );
        assert_eq!(
            codec_stats,
            &CodecStats {
                id: codec_stats.id.clone(),
                timestamp: codec_stats.timestamp,
                transport_id: codec_stats.transport_id.clone(),
                payload_type: 1,
                mime_type: MimeType::Audio(MimeTypeAudio::Opus),
                clock_rate: 48000,
                channels: Some(2),
                sdp_fmtp_line: None,
            }
        );
        assert_eq!(inbound_rtp_stats.codec_id, codec_stats.id);
        assert_eq!(inbound_rtp_stats.transport_id, codec_stats.transport_id);

        // The remote-outbound-rtp stats object only exists once the Producer has received a
        // Sender Report.
        direct_transport
            .send_rtcp(create_rtcp_sender_report_packet(
                5,
                2208988800 + 1000,
                0,
                4,
                1,
                10,
            ))
            .expect("Failed to send RTCP packet");

        let stats_after_sender_report = direct_audio_producer
            .get_stats()
            .await
            .expect("Failed to get stats on direct audio producer");

        let [Stats::InboundRtp(inbound_rtp_stats_after_sender_report), Stats::RemoteOutboundRtp(remote_outbound_rtp_stats), Stats::Codec(codec_stats_after_sender_report)] =
            stats_after_sender_report.as_slice()
        else {
            panic!("Unexpected stats: {stats_after_sender_report:?}");
        };

        assert!(inbound_rtp_stats_after_sender_report.remote_id.is_some());
        assert_eq!(
            remote_outbound_rtp_stats,
            &RemoteOutboundRtpStats {
                id: remote_outbound_rtp_stats.id.clone(),
                timestamp: remote_outbound_rtp_stats.timestamp,
                ssrc: 5,
                kind: MediaKind::Audio,
                transport_id: remote_outbound_rtp_stats.transport_id.clone(),
                codec_id: remote_outbound_rtp_stats.codec_id.clone(),
                local_id: remote_outbound_rtp_stats.local_id.clone(),
                packets_sent: 1,
                bytes_sent: 10,
                remote_timestamp: Some(1000000),
                reports_sent: 1,
                round_trip_time: None,
                total_round_trip_time: None,
                round_trip_time_measurements: None,
            }
        );
        assert_eq!(
            inbound_rtp_stats_after_sender_report.remote_id.as_ref(),
            Some(&remote_outbound_rtp_stats.id)
        );
        assert_eq!(
            remote_outbound_rtp_stats.local_id,
            inbound_rtp_stats_after_sender_report.id
        );
        assert_eq!(
            remote_outbound_rtp_stats.codec_id,
            codec_stats_after_sender_report.id
        );
        assert_eq!(
            remote_outbound_rtp_stats.transport_id,
            codec_stats_after_sender_report.transport_id
        );
    });
}

#[test]
fn pause_and_resume_succeed() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, _webrtc_transport2) = create_context().await;

        let audio_producer = webrtc_transport1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let pause_count = Arc::new(AtomicUsize::new(0));
        let resume_count = Arc::new(AtomicUsize::new(0));

        let _pause_handler = audio_producer.on_pause({
            let pause_count = Arc::clone(&pause_count);

            move || {
                pause_count.fetch_add(1, Ordering::SeqCst);
            }
        });
        let _resume_handler = audio_producer.on_resume({
            let resume_count = Arc::clone(&resume_count);

            move || {
                resume_count.fetch_add(1, Ordering::SeqCst);
            }
        });

        audio_producer
            .pause()
            .await
            .expect("Failed to pause audio producer");

        assert!(audio_producer.paused());
        assert!(
            audio_producer
                .dump()
                .await
                .expect("Failed to dump audio producer")
                .paused
        );

        audio_producer
            .resume()
            .await
            .expect("Failed to resume audio producer");

        assert!(!audio_producer.paused());
        assert!(
            !audio_producer
                .dump()
                .await
                .expect("Failed to dump audio producer")
                .paused
        );

        // Even if we don't await for pause()/resume() completion, the producer must fire
        // on_pause and on_resume if state was the opposite.
        let ((((r1, r2), (r3, r4)), r5), r6) = future::zip(
            future::zip(
                future::zip(
                    future::zip(audio_producer.pause(), audio_producer.resume()),
                    future::zip(audio_producer.pause(), audio_producer.pause()),
                ),
                audio_producer.pause(),
            ),
            audio_producer.resume(),
        )
        .await;

        for result in [r1, r2, r3, r4, r5, r6] {
            result.expect("Failed to pause or resume audio producer");
        }

        assert_eq!(pause_count.load(Ordering::SeqCst), 3);
        assert_eq!(resume_count.load(Ordering::SeqCst), 3);
    });
}

#[test]
fn pause_and_resume_emit_events() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, _webrtc_transport2) = create_context().await;

        let audio_producer = webrtc_transport1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let events = Arc::new(Mutex::new(Vec::<&'static str>::new()));

        let _resume_handler = audio_producer.on_resume({
            let events = Arc::clone(&events);

            move || {
                events.lock().push("resume");
            }
        });
        let _pause_handler = audio_producer.on_pause({
            let events = Arc::clone(&events);

            move || {
                events.lock().push("pause");
            }
        });

        let (pause_result, resume_result) =
            future::zip(audio_producer.pause(), audio_producer.resume()).await;

        pause_result.expect("Failed to pause audio producer");
        resume_result.expect("Failed to resume audio producer");

        assert_eq!(*events.lock(), vec!["pause", "resume"]);
        assert!(!audio_producer.paused());
    });
}

#[test]
fn enable_trace_event_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, _webrtc_transport2) = create_context().await;

        let audio_producer = webrtc_transport1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        audio_producer
            .enable_trace_event(vec![
                ProducerTraceEventType::Rtp,
                ProducerTraceEventType::Pli,
            ])
            .await
            .expect("Failed to enable trace event");

        let dump1 = audio_producer
            .dump()
            .await
            .expect("Failed to dump audio producer");

        assert!(dump1
            .trace_event_types
            .contains(&ProducerTraceEventType::Rtp));
        assert!(dump1
            .trace_event_types
            .contains(&ProducerTraceEventType::Pli));

        audio_producer
            .enable_trace_event(vec![])
            .await
            .expect("Failed to enable trace event");

        let dump2 = audio_producer
            .dump()
            .await
            .expect("Failed to dump audio producer");

        assert_eq!(dump2.trace_event_types, vec![]);

        audio_producer
            .enable_trace_event(vec![
                ProducerTraceEventType::Nack,
                ProducerTraceEventType::Fir,
            ])
            .await
            .expect("Failed to enable trace event");

        let dump3 = audio_producer
            .dump()
            .await
            .expect("Failed to dump audio producer");

        assert!(dump3
            .trace_event_types
            .contains(&ProducerTraceEventType::Nack));
        assert!(dump3
            .trace_event_types
            .contains(&ProducerTraceEventType::Fir));

        audio_producer
            .enable_trace_event(vec![])
            .await
            .expect("Failed to enable trace event");

        let dump4 = audio_producer
            .dump()
            .await
            .expect("Failed to dump audio producer");

        assert_eq!(dump4.trace_event_types, vec![]);
    });
}

#[test]
fn weak() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, _webrtc_transport2) = create_context().await;

        let audio_producer = webrtc_transport1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let weak_audio_producer = audio_producer.downgrade();

        assert!(weak_audio_producer.upgrade().is_some());

        drop(audio_producer);

        assert!(weak_audio_producer.upgrade().is_none());
    });
}

#[test]
fn drop_closes_producer() {
    init();

    future::block_on(async move {
        let (_worker, router, webrtc_transport1, _webrtc_transport2) = create_context().await;

        let audio_producer = webrtc_transport1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _handler = audio_producer.on_close(move || {
            let _ = close_tx.send(());
        });

        drop(audio_producer);

        close_rx.await.expect("Failed to receive close event");

        let router_dump = router.dump().await.expect("Failed to dump router");

        assert!(router_dump.map_producer_id_consumer_ids.is_empty());
        assert!(router_dump.map_consumer_id_producer_id.is_empty());

        let webrtc_transport1_dump = webrtc_transport1
            .dump()
            .await
            .expect("Failed to dump WebRTC transport");

        assert_eq!(webrtc_transport1_dump.id, webrtc_transport1.id());
        assert_eq!(webrtc_transport1_dump.producer_ids, vec![]);
        assert_eq!(webrtc_transport1_dump.consumer_ids, vec![]);
    });
}
