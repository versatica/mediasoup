use futures_lite::future;
use mediasoup::consumer::{ConsumerOptions, ConsumerScore, ConsumerType};
use mediasoup::data_consumer::{DataConsumerOptions, DataConsumerType};
use mediasoup::data_producer::{DataProducer, DataProducerOptions, DataProducerType};
use mediasoup::direct_transport::DirectTransportOptions;
use mediasoup::pipe_transport::{PipeTransportOptions, PipeTransportRemoteParameters};
use mediasoup::prelude::*;
use mediasoup::producer::ProducerOptions;
use mediasoup::router::{
    PipeDataProducerToRouterPair, PipeProducerToRouterPair, PipeToRouterOptions, Router,
    RouterOptions,
};
use mediasoup::webrtc_transport::{
    WebRtcTransport, WebRtcTransportListenInfos, WebRtcTransportOptions,
};
use mediasoup::worker::{RequestError, Worker, WorkerSettings};
use mediasoup::worker_manager::WorkerManager;
use mediasoup_types::data_structures::{AppData, ListenInfo, Protocol, WebRtcMessage};
use mediasoup_types::rtp_parameters::{
    MediaKind, MimeTypeAudio, MimeTypeVideo, RtcpFeedback, RtcpParameters, RtpCapabilities,
    RtpCodecCapability, RtpCodecParameters, RtpCodecParametersParameters, RtpEncodingParameters,
    RtpHeaderExtension, RtpHeaderExtensionDirection, RtpHeaderExtensionParameters,
    RtpHeaderExtensionUri, RtpParameters,
};
use mediasoup_types::sctp_parameters::SctpStreamParameters;
use mediasoup_types::srtp_parameters::{SrtpCryptoSuite, SrtpParameters};
use parking_lot::Mutex;
use portpicker::pick_unused_port;
use std::borrow::Cow;
use std::env;
use std::net::{IpAddr, Ipv4Addr};
use std::num::{NonZeroU32, NonZeroU8};

struct CustomAppData {
    _foo: &'static str,
}

fn media_codecs() -> Vec<RtpCodecCapability> {
    vec![
        RtpCodecCapability::Audio {
            mime_type: MimeTypeAudio::Opus,
            preferred_payload_type: None,
            clock_rate: NonZeroU32::new(48000).unwrap(),
            channels: NonZeroU8::new(2).unwrap(),
            parameters: RtpCodecParametersParameters::default(),
            rtcp_feedback: vec![],
        },
        RtpCodecCapability::Video {
            mime_type: MimeTypeVideo::Vp8,
            preferred_payload_type: None,
            clock_rate: NonZeroU32::new(90000).unwrap(),
            parameters: RtpCodecParametersParameters::default(),
            rtcp_feedback: vec![],
        },
    ]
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
                    ("foo", "bar1".into()),
                ]),
                rtcp_feedback: vec![],
            }],
            header_extensions: vec![RtpHeaderExtensionParameters {
                uri: RtpHeaderExtensionUri::Mid,
                id: 10,
                encrypt: false,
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

    options.app_data = AppData::new(CustomAppData { _foo: "bar1" });

    options
}

fn video_producer_options() -> ProducerOptions {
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
                    encrypt: false,
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::AbsSendTime,
                    id: 11,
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

    options.app_data = AppData::new(CustomAppData { _foo: "bar2" });

    options
}

fn video_producer_options_with_abs_capture_time() -> ProducerOptions {
    ProducerOptions::new(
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
                id: 11,
                encrypt: false,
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
    )
}

fn video_producer_options_with_dependency_descriptor() -> ProducerOptions {
    ProducerOptions::new(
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
                encrypt: false,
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
    )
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
                preferred_payload_type: Some(100),
                clock_rate: NonZeroU32::new(48000).unwrap(),
                channels: NonZeroU8::new(2).unwrap(),
                parameters: RtpCodecParametersParameters::default(),
                rtcp_feedback: vec![],
            },
            RtpCodecCapability::Video {
                mime_type: MimeTypeVideo::Vp8,
                preferred_payload_type: Some(101),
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
                preferred_payload_type: Some(102),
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

#[test]
fn pipe_transport_removes_bwe_stuff() {
    future::block_on(async move {
        let (_worker1, _worker2, router1, _router2, _transport1, _transport2) = init().await;

        let transport = router1
            .create_pipe_transport(PipeTransportOptions::new(ListenInfo {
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
            }))
            .await
            .expect("Failed to create pipe transport");

        let producer = transport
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
                            encrypt: false,
                        },
                        RtpHeaderExtensionParameters {
                            uri: RtpHeaderExtensionUri::TransportWideCcDraft01,
                            id: 5,
                            encrypt: false,
                        },
                        RtpHeaderExtensionParameters {
                            uri: RtpHeaderExtensionUri::VideoOrientation,
                            id: 13,
                            encrypt: false,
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
            .expect("Failed to produce video");

        assert_eq!(
            producer
                .rtp_parameters()
                .header_extensions
                .iter()
                .map(|ext| ext.uri)
                .collect::<Vec<_>>(),
            vec![RtpHeaderExtensionUri::VideoOrientation],
        );

        assert_eq!(
            producer.rtp_parameters().codecs[0].rtcp_feedback(),
            &vec![RtcpFeedback::NackPli],
        );

        let consumer = transport
            .consume(ConsumerOptions::new(
                producer.id(),
                RtpCapabilities::default(),
            ))
            .await
            .expect("Failed to consume video");

        for header_extension in &consumer.rtp_parameters().header_extensions {
            assert!(!matches!(
                header_extension.uri,
                RtpHeaderExtensionUri::AbsSendTime | RtpHeaderExtensionUri::TransportWideCcDraft01
            ));
        }

        for codec in &consumer.rtp_parameters().codecs {
            for fb in codec.rtcp_feedback() {
                assert!(!matches!(
                    fb,
                    RtcpFeedback::GoogRemb | RtcpFeedback::TransportCc
                ));
            }
        }
    });
}

async fn init() -> (
    Worker,
    Worker,
    Router,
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

    let worker_manager = WorkerManager::new();

    let worker1 = worker_manager
        .create_worker(WorkerSettings::default())
        .await
        .expect("Failed to create worker");

    let worker2 = worker_manager
        .create_worker(WorkerSettings::default())
        .await
        .expect("Failed to create worker");

    let router1 = worker1
        .create_router(RouterOptions::new(media_codecs()))
        .await
        .expect("Failed to create router");

    let router2 = worker2
        .create_router(RouterOptions::new(media_codecs()))
        .await
        .expect("Failed to create router");

    let mut transport_options =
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
    transport_options.enable_sctp = true;

    let transport_1 = router1
        .create_webrtc_transport(transport_options.clone())
        .await
        .expect("Failed to create transport1");

    let transport_2 = router2
        .create_webrtc_transport(transport_options)
        .await
        .expect("Failed to create transport2");

    (worker1, worker2, router1, router2, transport_1, transport_2)
}

#[test]
fn pipe_to_router_succeeds_with_audio() {
    future::block_on(async move {
        let (_worker1, _worker2, router1, router2, transport1, _transport2) = init().await;

        let audio_producer = transport1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let PipeProducerToRouterPair {
            pipe_producer,
            pipe_consumer,
        } = router1
            .pipe_producer_to_router(
                audio_producer.id(),
                PipeToRouterOptions::new(router2.clone()),
            )
            .await
            .expect("Failed to pipe audio producer to router");

        let pipe_producer = pipe_producer.into_inner();

        {
            let dump = router1.dump().await.expect("Failed to dump router");

            // There should be two Transports in router1:
            // - WebRtcTransport for audio_producer.
            // - PipeTransport between router1 and router2.
            assert_eq!(dump.transport_ids.len(), 2);
        }

        {
            let dump = router2.dump().await.expect("Failed to dump router");

            // There should be two Transports in router2:
            // - WebRtcTransport for audio_consumer.
            // - pipeTransport between router2 and router1.
            assert_eq!(dump.transport_ids.len(), 2);
        }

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
            }],
        );
        assert_eq!(
            pipe_consumer.rtp_parameters().header_extensions,
            vec![
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::SsrcAudioLevel,
                    id: 6,
                    encrypt: false,
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::PlayoutDelay,
                    id: 10,
                    encrypt: false,
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::MediasoupPacketId,
                    id: 11,
                    encrypt: false,
                },
            ],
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
            },
        );
        assert_eq!(pipe_consumer.app_data().downcast_ref::<()>().unwrap(), &());

        assert_eq!(pipe_producer.id(), audio_producer.id());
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
            }],
        );
        assert_eq!(
            pipe_producer.rtp_parameters().header_extensions,
            vec![
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::SsrcAudioLevel,
                    id: 6,
                    encrypt: false,
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::PlayoutDelay,
                    id: 10,
                    encrypt: false,
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::MediasoupPacketId,
                    id: 11,
                    encrypt: false,
                },
            ],
        );
        assert!(!pipe_producer.paused());
    });
}

#[test]
fn pipe_to_router_succeeds_with_video() {
    future::block_on(async move {
        let (_worker1, _worker2, router1, router2, transport1, _transport2) = init().await;

        let audio_producer = transport1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        router1
            .pipe_producer_to_router(
                audio_producer.id(),
                PipeToRouterOptions::new(router2.clone()),
            )
            .await
            .expect("Failed to pipe audio producer to router");

        let video_producer = transport1
            .produce(video_producer_options())
            .await
            .expect("Failed to produce video");

        // Pause the videoProducer.
        video_producer
            .pause()
            .await
            .expect("Failed to pause video producer");

        let PipeProducerToRouterPair {
            pipe_producer,
            pipe_consumer,
        } = router1
            .pipe_producer_to_router(
                video_producer.id(),
                PipeToRouterOptions::new(router2.clone()),
            )
            .await
            .expect("Failed to pipe video producer to router");

        let pipe_producer = pipe_producer.into_inner();

        {
            let dump = router1.dump().await.expect("Failed to dump router");

            // No new PipeTransport should has been created. The existing one is used.
            assert_eq!(dump.transport_ids.len(), 2);
        }

        {
            let dump = router2.dump().await.expect("Failed to dump router");

            // No new PipeTransport should has been created. The existing one is used.
            assert_eq!(dump.transport_ids.len(), 2);
        }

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
            }],
        );
        assert_eq!(
            pipe_consumer.rtp_parameters().header_extensions,
            vec![
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::VideoOrientation,
                    id: 8,
                    encrypt: false,
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::PlayoutDelay,
                    id: 10,
                    encrypt: false,
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::MediasoupPacketId,
                    id: 11,
                    encrypt: false,
                },
            ],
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
            },
        );
        assert_eq!(pipe_consumer.app_data().downcast_ref::<()>().unwrap(), &());

        assert_eq!(pipe_producer.id(), video_producer.id());
        assert_eq!(pipe_producer.kind(), MediaKind::Video);
        assert_eq!(pipe_producer.rtp_parameters().mid, None);
        assert_eq!(
            pipe_consumer.rtp_parameters().codecs,
            vec![RtpCodecParameters::Video {
                mime_type: MimeTypeVideo::Vp8,
                payload_type: 101,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::default(),
                rtcp_feedback: vec![RtcpFeedback::NackPli, RtcpFeedback::CcmFir],
            }],
        );
        assert_eq!(
            pipe_consumer.rtp_parameters().header_extensions,
            vec![
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::VideoOrientation,
                    id: 8,
                    encrypt: false,
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::PlayoutDelay,
                    id: 10,
                    encrypt: false,
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::MediasoupPacketId,
                    id: 11,
                    encrypt: false,
                },
            ],
        );
        assert!(pipe_producer.paused());
    });
}

#[test]
fn pipe_to_router_gives_abs_capture_time_to_pipe_consumer_if_producer_has_it() {
    future::block_on(async move {
        let (_worker1, _worker2, router1, router2, transport1, _transport2) = init().await;

        let video_producer = transport1
            .produce(video_producer_options_with_abs_capture_time())
            .await
            .expect("Failed to produce video");

        let PipeProducerToRouterPair { pipe_consumer, .. } = router1
            .pipe_producer_to_router(
                video_producer.id(),
                PipeToRouterOptions::new(router2.clone()),
            )
            .await
            .expect("Failed to pipe video producer to router");

        assert!(pipe_consumer.rtp_parameters().header_extensions.contains(
            &RtpHeaderExtensionParameters {
                uri: RtpHeaderExtensionUri::AbsCaptureTime,
                id: 9,
                encrypt: false,
            }
        ));
    });
}

#[test]
fn pipe_to_router_gives_dependency_descriptor_to_pipe_consumer_if_producer_has_it() {
    future::block_on(async move {
        let (_worker1, _worker2, router1, router2, transport1, _transport2) = init().await;

        let video_producer = transport1
            .produce(video_producer_options_with_dependency_descriptor())
            .await
            .expect("Failed to produce video");

        let PipeProducerToRouterPair { pipe_consumer, .. } = router1
            .pipe_producer_to_router(
                video_producer.id(),
                PipeToRouterOptions::new(router2.clone()),
            )
            .await
            .expect("Failed to pipe video producer to router");

        assert!(pipe_consumer.rtp_parameters().header_extensions.contains(
            &RtpHeaderExtensionParameters {
                uri: RtpHeaderExtensionUri::DependencyDescriptor,
                id: 7,
                encrypt: false,
            }
        ));
    });
}

#[test]
fn pipe_producer_to_router_with_unknown_producer_id_fails() {
    future::block_on(async move {
        let (_worker1, _worker2, router1, router2, _transport1, _transport2) = init().await;

        let unknown_producer_id: ProducerId =
            "12345678-1234-1234-1234-123456789012".parse().unwrap();

        assert!(matches!(
            router1
                .pipe_producer_to_router(
                    unknown_producer_id,
                    PipeToRouterOptions::new(router2.clone()),
                )
                .await,
            Err(PipeProducerToRouterError::ProducerNotFound(id)) if id == unknown_producer_id
        ));
    });
}

#[test]
fn pipe_data_producer_to_router_with_unknown_data_producer_id_fails() {
    future::block_on(async move {
        let (_worker1, _worker2, router1, router2, _transport1, _transport2) = init().await;

        let unknown_data_producer_id: DataProducerId =
            "12345678-1234-1234-1234-123456789012".parse().unwrap();

        assert!(matches!(
            router1
                .pipe_data_producer_to_router(
                    unknown_data_producer_id,
                    PipeToRouterOptions::new(router2.clone()),
                )
                .await,
            Err(PipeDataProducerToRouterError::DataProducerNotFound(id))
                if id == unknown_data_producer_id
        ));
    });
}

#[test]
fn pipe_to_router_with_keep_id_true_fails_if_both_routers_belong_to_the_same_worker() {
    future::block_on(async move {
        let (worker1, _worker2, router1, _router2, transport1, _transport2) = init().await;

        let router1bis = worker1
            .create_router(RouterOptions::new(media_codecs()))
            .await
            .expect("Failed to create router");

        let video_producer = transport1
            .produce(video_producer_options())
            .await
            .expect("Failed to produce video");

        let result = router1
            .pipe_producer_to_router(
                video_producer.id(),
                PipeToRouterOptions::new(router1bis.clone()),
            )
            .await;

        assert!(
            matches!(result, Err(PipeProducerToRouterError::ProduceFailed(_))),
            "Unexpected result: {result:?}"
        );
    });
}

#[test]
fn pipe_to_router_with_keep_id_false_does_not_fail_if_both_routers_belong_to_the_same_worker() {
    future::block_on(async move {
        let (worker1, _worker2, router1, _router2, transport1, _transport2) = init().await;

        let router1bis = worker1
            .create_router(RouterOptions::new(media_codecs()))
            .await
            .expect("Failed to create router");

        let video_producer = transport1
            .produce(video_producer_options())
            .await
            .expect("Failed to produce video");

        let PipeProducerToRouterPair {
            pipe_producer,
            pipe_consumer: _,
        } = router1
            .pipe_producer_to_router(video_producer.id(), {
                let mut options = PipeToRouterOptions::new(router1bis.clone());
                options.keep_id = false;
                options
            })
            .await
            .expect("Failed to pipe producer to router");

        let pipe_producer = pipe_producer.into_inner();

        assert_ne!(pipe_producer.id(), video_producer.id());
    });
}

#[test]
fn weak() {
    future::block_on(async move {
        let (_worker1, _worker2, router1, _router2, _transport1, _transport2) = init().await;

        let pipe_transport = router1
            .create_pipe_transport({
                let mut options = PipeTransportOptions::new(ListenInfo {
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
                });
                options.enable_rtx = true;

                options
            })
            .await
            .expect("Failed to create Pipe transport");

        let weak_pipe_transport = pipe_transport.downgrade();

        assert!(weak_pipe_transport.upgrade().is_some());

        drop(pipe_transport);

        assert!(weak_pipe_transport.upgrade().is_none());
    });
}

#[test]
fn create_with_fixed_port_succeeds() {
    future::block_on(async move {
        let (_worker1, _worker2, router1, _router2, _transport1, _transport2) = init().await;

        let port = pick_unused_port().unwrap();

        let pipe_transport = router1
            .create_pipe_transport({
                PipeTransportOptions::new(ListenInfo {
                    protocol: Protocol::Udp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: None,
                    expose_internal_ip: false,
                    port: Some(port),
                    port_range: None,
                    flags: None,
                    send_buffer_size: None,
                    recv_buffer_size: None,
                    tcp_validation_timeout_ms: None,
                })
            })
            .await
            .expect("Failed to create Pipe transport");

        assert_eq!(pipe_transport.tuple().local_port(), port);
    });
}

#[test]
fn create_with_enable_rtx_succeeds() {
    future::block_on(async move {
        let (_worker1, _worker2, router1, _router2, transport1, _transport2) = init().await;

        let pipe_transport = router1
            .create_pipe_transport({
                let mut options = PipeTransportOptions::new(ListenInfo {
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
                });
                options.enable_rtx = true;

                options
            })
            .await
            .expect("Failed to create Pipe transport");

        let video_producer = transport1
            .produce(video_producer_options())
            .await
            .expect("Failed to produce video");

        // Pause the videoProducer.
        video_producer
            .pause()
            .await
            .expect("Failed to pause video producer");

        let pipe_consumer = pipe_transport
            .consume(ConsumerOptions::new(
                video_producer.id(),
                RtpCapabilities::default(),
            ))
            .await
            .expect("Failed to create pipe consumer");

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
                        RtcpFeedback::CcmFir
                    ],
                },
                RtpCodecParameters::Video {
                    mime_type: MimeTypeVideo::Rtx,
                    payload_type: 102,
                    clock_rate: NonZeroU32::new(90000).unwrap(),
                    parameters: RtpCodecParametersParameters::from([("apt", 101_u32.into())]),
                    rtcp_feedback: vec![],
                },
            ],
        );
        assert_eq!(
            pipe_consumer.rtp_parameters().header_extensions,
            vec![
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::VideoOrientation,
                    id: 8,
                    encrypt: false,
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::PlayoutDelay,
                    id: 10,
                    encrypt: false,
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::MediasoupPacketId,
                    id: 11,
                    encrypt: false,
                },
            ],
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
            },
        );
        assert_eq!(pipe_consumer.app_data().downcast_ref::<()>().unwrap(), &());
    });
}

#[test]
fn create_with_enable_srtp_succeeds() {
    future::block_on(async move {
        let (_worker1, _worker2, router1, _router2, _transport1, _transport2) = init().await;

        let pipe_transport = router1
            .create_pipe_transport({
                let mut options = PipeTransportOptions::new(ListenInfo {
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
                });
                options.enable_srtp = true;

                options
            })
            .await
            .expect("Failed to create Pipe transport");

        assert!(pipe_transport.srtp_parameters().is_some());
        assert_eq!(
            pipe_transport.srtp_parameters().unwrap().key_base64.len(),
            60
        );

        // Missing srtp_parameters.
        assert!(matches!(
            pipe_transport
                .connect(PipeTransportRemoteParameters {
                    ip: "127.0.0.2".parse().unwrap(),
                    port: 9999,
                    srtp_parameters: None,
                })
                .await,
            Err(RequestError::Response { .. }),
        ));

        // Valid srtp_parameters.
        pipe_transport
            .connect(PipeTransportRemoteParameters {
                ip: "127.0.0.2".parse().unwrap(),
                port: 9999,
                srtp_parameters: Some(SrtpParameters {
                    crypto_suite: SrtpCryptoSuite::AeadAes256Gcm,
                    key_base64: "YTdjcDBvY2JoMGY5YXNlNDc0eDJsdGgwaWRvNnJsamRrdG16aWVpZHphdHo="
                        .to_string(),
                }),
            })
            .await
            .expect("Failed to establish Pipe transport connection");
    });
}

#[test]
fn create_with_invalid_srtp_parameters_fails() {
    future::block_on(async move {
        let (_worker1, _worker2, router1, _router2, _transport1, _transport2) = init().await;

        let pipe_transport = router1
            .create_pipe_transport(PipeTransportOptions::new(ListenInfo {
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
            }))
            .await
            .expect("Failed to create Pipe transport");

        // No SRTP enabled so passing srtp_parameters must fail.
        assert!(matches!(
            pipe_transport
                .connect(PipeTransportRemoteParameters {
                    ip: "127.0.0.2".parse().unwrap(),
                    port: 9999,
                    srtp_parameters: Some(SrtpParameters {
                        crypto_suite: SrtpCryptoSuite::AeadAes256Gcm,
                        key_base64: "YTdjcDBvY2JoMGY5YXNlNDc0eDJsdGgwaWRvNnJsamRrdG16aWVpZHphdHo="
                            .to_string(),
                    }),
                })
                .await,
            Err(RequestError::Response { .. }),
        ));
    });
}

#[test]
fn consume_for_pipe_producer_succeeds() {
    future::block_on(async move {
        let (_worker1, _worker2, router1, router2, transport1, transport2) = init().await;

        let video_producer = transport1
            .produce(video_producer_options())
            .await
            .expect("Failed to produce video");

        // Pause the videoProducer.
        video_producer
            .pause()
            .await
            .expect("Failed to pause video producer");

        let PipeProducerToRouterPair { pipe_producer, .. } = router1
            .pipe_producer_to_router(
                video_producer.id(),
                PipeToRouterOptions::new(router2.clone()),
            )
            .await
            .expect("Failed to pipe video producer to router");

        let pipe_video_producer = pipe_producer.into_inner();

        let video_consumer = transport2
            .consume(ConsumerOptions::new(
                pipe_video_producer.id(),
                consumer_device_capabilities(),
            ))
            .await
            .expect("Failed to consume video");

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
            ],
        );
        assert_eq!(
            video_consumer.rtp_parameters().header_extensions,
            vec![
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::AbsSendTime,
                    id: 4,
                    encrypt: false,
                },
                RtpHeaderExtensionParameters {
                    uri: RtpHeaderExtensionUri::TransportWideCcDraft01,
                    id: 5,
                    encrypt: false,
                },
            ],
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
        assert!(video_consumer.producer_paused());
        assert_eq!(
            video_consumer.score(),
            ConsumerScore {
                score: 10,
                producer_score: 0,
                producer_scores: vec![0, 0, 0],
            },
        );
        assert_eq!(video_consumer.app_data().downcast_ref::<()>().unwrap(), &());
    });
}

#[test]
fn producer_pause_resume_are_transmitted_to_pipe_consumer() {
    future::block_on(async move {
        let (_worker1, _worker2, router1, router2, transport1, transport2) = init().await;

        let video_producer = transport1
            .produce(video_producer_options())
            .await
            .expect("Failed to produce video");

        // Pause the videoProducer.
        video_producer
            .pause()
            .await
            .expect("Failed to pause video producer");

        let PipeProducerToRouterPair {
            pipe_producer,
            pipe_consumer: _,
        } = router1
            .pipe_producer_to_router(
                video_producer.id(),
                PipeToRouterOptions::new(router2.clone()),
            )
            .await
            .expect("Failed to pipe video producer to router");

        let pipe_video_producer = pipe_producer.into_inner();

        let video_consumer = transport2
            .consume(ConsumerOptions::new(
                pipe_video_producer.id(),
                consumer_device_capabilities(),
            ))
            .await
            .expect("Failed to consume video");

        assert!(video_producer.paused());
        assert!(video_consumer.producer_paused());
        assert!(!video_consumer.paused());

        let (producer_resume_tx, producer_resume_rx) = async_oneshot::oneshot::<()>();
        let _handler = video_consumer.on_producer_resume({
            let producer_resume_tx = Mutex::new(Some(producer_resume_tx));

            move || {
                let _ = producer_resume_tx.lock().take().unwrap().send(());
            }
        });

        video_producer
            .resume()
            .await
            .expect("Failed to resume video producer");

        producer_resume_rx
            .await
            .expect("Failed to receive producer resume event");

        assert!(!video_consumer.producer_paused());
        assert!(!video_consumer.paused());

        let (producer_pause_tx, producer_pause_rx) = async_oneshot::oneshot::<()>();
        let _handler = video_consumer.on_producer_pause({
            let producer_pause_tx = Mutex::new(Some(producer_pause_tx));

            move || {
                let _ = producer_pause_tx.lock().take().unwrap().send(());
            }
        });

        video_producer
            .pause()
            .await
            .expect("Failed to pause video producer");

        producer_pause_rx
            .await
            .expect("Failed to receive producer pause event");

        assert!(video_consumer.producer_paused());
        assert!(!video_consumer.paused());
    });
}

#[test]
fn pipe_to_router_succeeds_with_data() {
    future::block_on(async move {
        let (_worker1, _worker2, router1, router2, transport1, _transport2) = init().await;

        let data_producer = transport1
            .produce_data(data_producer_options())
            .await
            .expect("Failed to produce data");

        let PipeDataProducerToRouterPair {
            pipe_data_producer,
            pipe_data_consumer,
        } = router1
            .pipe_data_producer_to_router(
                data_producer.id(),
                PipeToRouterOptions::new(router2.clone()),
            )
            .await
            .expect("Failed to pipe data producer to router");

        let pipe_data_producer = pipe_data_producer.into_inner();

        {
            let dump = router1.dump().await.expect("Failed to dump router");

            // There should be two Transports in router1:
            // - WebRtcTransport for data_producer.
            // - PipeTransport between router1 and router2.
            assert_eq!(dump.transport_ids.len(), 2);
        }

        {
            let dump = router2.dump().await.expect("Failed to dump router");

            // There should be two Transports in router2:
            // - WebRtcTransport for data_consumer.
            // - PipeTransport between router2 and router1.
            assert_eq!(dump.transport_ids.len(), 2);
        }

        assert_eq!(pipe_data_consumer.r#type(), DataConsumerType::Sctp);
        {
            let sctp_stream_parameters = pipe_data_consumer.sctp_stream_parameters();
            assert!(sctp_stream_parameters.is_some());
            assert!(!sctp_stream_parameters.unwrap().ordered());
            assert_eq!(
                sctp_stream_parameters.unwrap().max_packet_life_time(),
                Some(5000),
            );
            assert_eq!(sctp_stream_parameters.unwrap().max_retransmits(), None);
        }
        assert_eq!(pipe_data_consumer.label().as_str(), "foo");
        assert_eq!(pipe_data_consumer.protocol().as_str(), "bar");

        assert_eq!(pipe_data_producer.r#type(), DataProducerType::Sctp);
        {
            let sctp_stream_parameters = pipe_data_producer.sctp_stream_parameters();
            assert!(sctp_stream_parameters.is_some());
            assert!(!sctp_stream_parameters.unwrap().ordered());
            assert_eq!(
                sctp_stream_parameters.unwrap().max_packet_life_time(),
                Some(5000),
            );
            assert_eq!(sctp_stream_parameters.unwrap().max_retransmits(), None);
        }
        assert_eq!(pipe_data_producer.label().as_str(), "foo");
        assert_eq!(pipe_data_producer.protocol().as_str(), "bar");
    });
}

#[test]
fn data_consume_for_pipe_data_producer_succeeds() {
    future::block_on(async move {
        let (_worker1, _worker2, router1, router2, transport1, transport2) = init().await;

        let data_producer = transport1
            .produce_data(data_producer_options())
            .await
            .expect("Failed to produce data");

        let PipeDataProducerToRouterPair {
            pipe_data_producer,
            pipe_data_consumer: _,
        } = router1
            .pipe_data_producer_to_router(
                data_producer.id(),
                PipeToRouterOptions::new(router2.clone()),
            )
            .await
            .expect("Failed to pipe data producer to router");

        let pipe_data_producer = pipe_data_producer.into_inner();

        let data_consumer = transport2
            .consume_data(DataConsumerOptions::new_sctp(pipe_data_producer.id()))
            .await
            .expect("Failed to create data consumer");

        assert_eq!(data_consumer.r#type(), DataConsumerType::Sctp);
        {
            let sctp_stream_parameters = data_consumer.sctp_stream_parameters();
            assert!(sctp_stream_parameters.is_some());
            assert!(!sctp_stream_parameters.unwrap().ordered());
            assert_eq!(
                sctp_stream_parameters.unwrap().max_packet_life_time(),
                Some(5000),
            );
            assert_eq!(sctp_stream_parameters.unwrap().max_retransmits(), None);
        }
        assert_eq!(data_consumer.label().as_str(), "foo");
        assert_eq!(data_consumer.protocol().as_str(), "bar");
    });
}

#[test]
fn data_consume_for_pipe_data_producer_succeeds_with_subchannels() {
    future::block_on(async move {
        let (_worker1, _worker2, router1, router2, _transport1, _transport2) = init().await;

        let direct_transport_1 = router1
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create direct transport in router1");

        let data_producer = direct_transport_1
            .produce_data({
                let mut options = DataProducerOptions::new_direct();

                options.label = "foo".to_string();
                options.protocol = "bar".to_string();

                options
            })
            .await
            .expect("Failed to produce data");

        let PipeDataProducerToRouterPair {
            pipe_data_producer: _pipe_data_producer,
            pipe_data_consumer,
        } = router1
            .pipe_data_producer_to_router(
                data_producer.id(),
                PipeToRouterOptions::new(router2.clone()),
            )
            .await
            .expect("Failed to pipe data producer to router");

        let direct_transport_2 = router2
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create direct transport in router2");

        let data_consumer = direct_transport_2
            .consume_data(DataConsumerOptions::new_direct(
                data_producer.id(),
                Some(vec![123, 666, 777]),
            ))
            .await
            .expect("Failed to create data consumer");

        // Resolved with all received messages once the last sent one is received.
        let (received_tx, received_rx) = async_oneshot::oneshot::<Vec<String>>();
        let _handler = data_consumer.on_message({
            let received_tx = Mutex::new(Some(received_tx));
            let received_messages = Mutex::new(Vec::<String>::new());

            move |message| {
                let text = match message {
                    WebRtcMessage::String(binary) => String::from_utf8(binary.to_vec()).unwrap(),
                    _ => {
                        panic!("Unexpected non-string message");
                    }
                };
                let is_last_message = text == "bye";

                received_messages.lock().push(text);

                if is_last_message {
                    if let Some(mut received_tx) = received_tx.lock().take() {
                        let _ = received_tx.send(received_messages.lock().clone());
                    }
                }
            }
        });

        let direct_data_producer = match &data_producer {
            DataProducer::Direct(direct_data_producer) => direct_data_producer,
            _ => {
                panic!("Expected direct data producer");
            }
        };

        // The pipe DataConsumer is not subscribed to any subchannel, so it must allow the
        // message to pass through and reach the final DataConsumer.
        direct_data_producer
            .send(
                WebRtcMessage::String(Cow::Borrowed("hello1".as_bytes())),
                Some(vec![123, 124]),
                Some(666),
                None,
            )
            .expect("Failed to send message");

        // Subscribe the pipe DataConsumer to subchannels 123, 124 and 666.
        pipe_data_consumer
            .set_subchannels(vec![123, 124, 666])
            .await
            .expect("Failed to set data consumer subchannels");

        // The pipe DataConsumer is subscribed to subchannels 123 and 666 so it must allow
        // the message to pass through and reach the final DataConsumer.
        direct_data_producer
            .send(
                WebRtcMessage::String(Cow::Borrowed("hello2".as_bytes())),
                Some(vec![123]),
                Some(666),
                None,
            )
            .expect("Failed to send message");

        // The pipe DataConsumer is subscribed to subchannels 124 and 666 so it must allow
        // the message to pass through, however the final DataConsumer is not subscribed to
        // subchannel 124 so the message must not reach it.
        direct_data_producer
            .send(
                WebRtcMessage::String(Cow::Borrowed("hello3".as_bytes())),
                Some(vec![124]),
                Some(666),
                None,
            )
            .expect("Failed to send message");

        // The pipe DataConsumer is not subscribed to subchannel 125 so it must not allow
        // the message to pass through.
        direct_data_producer
            .send(
                WebRtcMessage::String(Cow::Borrowed("hello4".as_bytes())),
                Some(vec![125]),
                Some(666),
                None,
            )
            .expect("Failed to send message");

        // The final DataConsumer is subscribed to subchannel 666 so it must not receive
        // the message.
        direct_data_producer
            .send(
                WebRtcMessage::String(Cow::Borrowed("hello5".as_bytes())),
                Some(vec![123]),
                None,
                Some(666),
            )
            .expect("Failed to send message");

        // The final DataConsumer is subscribed to subchannel 777 so it must not receive
        // the message.
        direct_data_producer
            .send(
                WebRtcMessage::String(Cow::Borrowed("hello6".as_bytes())),
                None,
                Some(123),
                Some(777),
            )
            .expect("Failed to send message");

        // Send a message without subchannels so it's guaranteed that it will reach the
        // final DataConsumer. And wait for reception of this message so at this time we
        // know that previous ones also arrived.
        direct_data_producer
            .send(
                WebRtcMessage::String(Cow::Borrowed("bye".as_bytes())),
                None,
                None,
                None,
            )
            .expect("Failed to send message");

        let received_messages = received_rx.await.expect("Failed to receive messages");

        assert_eq!(received_messages, ["hello1", "hello2", "bye"]);
    });
}

#[test]
fn pipe_data_consumer_and_pipe_data_producer_stats_do_not_count_subchannels_header() {
    future::block_on(async move {
        let (_worker1, _worker2, router1, router2, _transport1, _transport2) = init().await;

        let direct_transport_1 = router1
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create direct transport in router1");

        let data_producer = direct_transport_1
            .produce_data(DataProducerOptions::new_direct())
            .await
            .expect("Failed to produce data");

        let PipeDataProducerToRouterPair {
            pipe_data_producer,
            pipe_data_consumer,
        } = router1
            .pipe_data_producer_to_router(
                data_producer.id(),
                PipeToRouterOptions::new(router2.clone()),
            )
            .await
            .expect("Failed to pipe data producer to router");

        let direct_transport_2 = router2
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create direct transport in router2");

        let data_consumer = direct_transport_2
            .consume_data(DataConsumerOptions::new_direct(data_producer.id(), None))
            .await
            .expect("Failed to create data consumer");

        // Resolved once the last sent message is received.
        let (received_tx, received_rx) = async_oneshot::oneshot::<()>();
        let _handler = data_consumer.on_message({
            let received_tx = Mutex::new(Some(received_tx));

            move |message| {
                if let WebRtcMessage::String(binary) = message {
                    if binary.as_ref() == "bye".as_bytes() {
                        if let Some(mut received_tx) = received_tx.lock().take() {
                            let _ = received_tx.send(());
                        }
                    }
                }
            }
        });

        let direct_data_producer = match &data_producer {
            DataProducer::Direct(direct_data_producer) => direct_data_producer,
            _ => {
                panic!("Expected direct data producer");
            }
        };

        direct_data_producer
            .send(
                WebRtcMessage::String(Cow::Borrowed("hello".as_bytes())),
                Some(vec![123, 456]),
                Some(789),
                None,
            )
            .expect("Failed to send message");

        // Wait for reception of the last message so at this time we know that the
        // previous one already went through the pipe.
        direct_data_producer
            .send(
                WebRtcMessage::String(Cow::Borrowed("bye".as_bytes())),
                None,
                None,
                None,
            )
            .expect("Failed to send message");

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
            .get_stats()
            .await
            .expect("Failed to get pipe data producer stats");

        assert_eq!(pipe_data_producer_stats.len(), 1);
        assert_eq!(pipe_data_producer_stats[0].messages_received, 2);
        assert_eq!(pipe_data_producer_stats[0].bytes_received, sent_bytes);
    });
}

#[test]
fn data_consume_for_pipe_data_producer_succeeds_with_ignored_subchannel() {
    future::block_on(async move {
        let (_worker1, _worker2, router1, router2, _transport1, _transport2) = init().await;

        let direct_transport_1 = router1
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create direct transport in router1");

        let data_producer = direct_transport_1
            .produce_data({
                let mut options = DataProducerOptions::new_direct();

                options.label = "foo".to_string();
                options.protocol = "bar".to_string();

                options
            })
            .await
            .expect("Failed to produce data");

        let PipeDataProducerToRouterPair {
            pipe_data_producer: _pipe_data_producer,
            pipe_data_consumer,
        } = router1
            .pipe_data_producer_to_router(
                data_producer.id(),
                PipeToRouterOptions::new(router2.clone()),
            )
            .await
            .expect("Failed to pipe data producer to router");

        let direct_transport_2 = router2
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create direct transport in router2");

        let data_consumer_1 = direct_transport_2
            .consume_data(DataConsumerOptions::new_direct(
                data_producer.id(),
                Some(vec![111]),
            ))
            .await
            .expect("Failed to create data consumer");

        let data_consumer_2 = direct_transport_2
            .consume_data(DataConsumerOptions::new_direct(
                data_producer.id(),
                Some(vec![222]),
            ))
            .await
            .expect("Failed to create data consumer");

        // A pipe DataConsumer must be subscribed to the union of the subchannels of all
        // the DataConsumers behind it.
        pipe_data_consumer
            .set_subchannels(vec![111, 222])
            .await
            .expect("Failed to set data consumer subchannels");

        // Resolved with all received messages once the last sent one is received.
        let (received_tx_1, received_rx_1) = async_oneshot::oneshot::<Vec<String>>();
        let _handler_1 = data_consumer_1.on_message({
            let received_tx = Mutex::new(Some(received_tx_1));
            let received_messages = Mutex::new(Vec::<String>::new());

            move |message| {
                let text = match message {
                    WebRtcMessage::String(binary) => String::from_utf8(binary.to_vec()).unwrap(),
                    _ => {
                        panic!("Unexpected non-string message");
                    }
                };
                let is_last_message = text == "bye";

                received_messages.lock().push(text);

                if is_last_message {
                    if let Some(mut received_tx) = received_tx.lock().take() {
                        let _ = received_tx.send(received_messages.lock().clone());
                    }
                }
            }
        });

        // Resolved with all received messages once the last sent one is received.
        let (received_tx_2, received_rx_2) = async_oneshot::oneshot::<Vec<String>>();
        let _handler_2 = data_consumer_2.on_message({
            let received_tx = Mutex::new(Some(received_tx_2));
            let received_messages = Mutex::new(Vec::<String>::new());

            move |message| {
                let text = match message {
                    WebRtcMessage::String(binary) => String::from_utf8(binary.to_vec()).unwrap(),
                    _ => {
                        panic!("Unexpected non-string message");
                    }
                };
                let is_last_message = text == "bye";

                received_messages.lock().push(text);

                if is_last_message {
                    if let Some(mut received_tx) = received_tx.lock().take() {
                        let _ = received_tx.send(received_messages.lock().clone());
                    }
                }
            }
        });

        let direct_data_producer = match &data_producer {
            DataProducer::Direct(direct_data_producer) => direct_data_producer,
            _ => {
                panic!("Expected direct data producer");
            }
        };

        // The pipe DataConsumer is subscribed to subchannel 111, but being a pipe
        // DataConsumer it must not apply the ignored subchannel itself. Otherwise it would
        // drop the message for every DataConsumer behind it rather than just for the first
        // one. The ignored subchannel travels within the message and is applied by the
        // final DataConsumers, so the second one must still receive it.
        direct_data_producer
            .send(
                WebRtcMessage::String(Cow::Borrowed("hello1".as_bytes())),
                None,
                None,
                Some(111),
            )
            .expect("Failed to send message");

        // Send a message without subchannels so it's guaranteed that it will reach both
        // final DataConsumers. And wait for reception of this message so at this time we
        // know whether the previous one arrived.
        direct_data_producer
            .send(
                WebRtcMessage::String(Cow::Borrowed("bye".as_bytes())),
                None,
                None,
                None,
            )
            .expect("Failed to send message");

        let received_messages_1 = received_rx_1.await.expect("Failed to receive messages");
        let received_messages_2 = received_rx_2.await.expect("Failed to receive messages");

        assert_eq!(received_messages_1, ["bye"]);
        assert_eq!(received_messages_2, ["hello1", "bye"]);
    });
}

#[test]
fn pipe_to_router_called_twice_generates_single_pair() {
    future::block_on(async move {
        let (worker1, worker2, _router1, _router2, _transport1, _transport2) = init().await;

        let router_a = worker1
            .create_router(RouterOptions::new(media_codecs()))
            .await
            .expect("Failed to create router");

        let router_b = worker2
            .create_router(RouterOptions::new(media_codecs()))
            .await
            .expect("Failed to create router");

        let mut transport_options =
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
        transport_options.enable_sctp = true;

        let transport1 = router_a
            .create_webrtc_transport(transport_options.clone())
            .await
            .expect("Failed to create transport1");

        let transport2 = router_a
            .create_webrtc_transport(transport_options)
            .await
            .expect("Failed to create transport2");

        let audio_producer1 = transport1
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let audio_producer2 = transport2
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        router_a
            .pipe_producer_to_router(
                audio_producer1.id(),
                PipeToRouterOptions::new(router_b.clone()),
            )
            .await
            .expect("Failed to pipe audio producer to router");

        router_a
            .pipe_producer_to_router(
                audio_producer2.id(),
                PipeToRouterOptions::new(router_b.clone()),
            )
            .await
            .expect("Failed to pipe audio producer to router");

        {
            let dump = router_a.dump().await.expect("Failed to dump router");

            // There should be 3 Transports in router_b:
            // - WebRtcTransport for audio_producer1 and audio_producer2.
            // - PipeTransport between router_a and router_b.
            assert_eq!(dump.transport_ids.len(), 3);
        }

        {
            let dump = router_b.dump().await.expect("Failed to dump router");

            // There should be 1 Transport in router_b:
            // - PipeTransport between router_a and router_b.
            assert_eq!(dump.transport_ids.len(), 1);
        }
    });
}

#[test]
fn piped_data_messages_of_exactly_max_send_message_size_are_delivered() {
    future::block_on(async move {
        let (_worker1, _worker2, router1, router2, _transport1, _transport2) = init().await;

        // The piped DataConsumer prepends an encoded subchannels header to the payload of
        // every message it sends. That header is internal framing, so it must not count
        // against max_send_message_size nor max_receive_message_size and a message of
        // exactly max_send_message_size must still cross the PipeTransport.
        let max_message_size = 1024_u32;
        let subchannel = 1_u16;

        let direct_transport_1 = router1
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create direct transport in router1");

        let data_producer = direct_transport_1
            .produce_data(DataProducerOptions::new_direct())
            .await
            .expect("Failed to produce data");

        let PipeDataProducerToRouterPair {
            pipe_data_producer: _pipe_data_producer,
            pipe_data_consumer: _pipe_data_consumer,
        } = router1
            .pipe_data_producer_to_router(data_producer.id(), {
                let mut options = PipeToRouterOptions::new(router2.clone());

                options.max_send_message_size = max_message_size;
                options.max_receive_message_size = max_message_size;

                options
            })
            .await
            .expect("Failed to pipe data producer to router");

        let direct_transport_2 = router2
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create direct transport in router2");

        let data_consumer = direct_transport_2
            .consume_data(DataConsumerOptions::new_direct(
                data_producer.id(),
                Some(vec![subchannel]),
            ))
            .await
            .expect("Failed to create data consumer");

        // Resolved with all received messages once the last sent one is received.
        let (received_tx, received_rx) = async_oneshot::oneshot::<Vec<Vec<u8>>>();
        let _handler = data_consumer.on_message({
            let received_tx = Mutex::new(Some(received_tx));
            let received_messages = Mutex::new(Vec::<Vec<u8>>::new());

            move |message| {
                let binary = match message {
                    WebRtcMessage::String(binary) | WebRtcMessage::Binary(binary) => {
                        binary.to_vec()
                    }
                    _ => {
                        panic!("Unexpected empty message");
                    }
                };
                let is_last_message = binary.as_slice() == "bye".as_bytes();

                received_messages.lock().push(binary);

                if is_last_message {
                    if let Some(mut received_tx) = received_tx.lock().take() {
                        let _ = received_tx.send(received_messages.lock().clone());
                    }
                }
            }
        });

        let direct_data_producer = match &data_producer {
            DataProducer::Direct(direct_data_producer) => direct_data_producer,
            _ => {
                panic!("Expected direct data producer");
            }
        };

        let too_large_message = vec![b'a'; max_message_size as usize + 1];
        let largest_allowed_message = vec![b'b'; max_message_size as usize];

        // Must be rejected by the piped DataConsumer, which never sends it.
        direct_data_producer
            .send(
                WebRtcMessage::Binary(Cow::Borrowed(too_large_message.as_slice())),
                Some(vec![subchannel]),
                Some(subchannel),
                None,
            )
            .expect("Failed to send message");

        // Must be delivered even though the encoded subchannels header makes its payload
        // larger than max_send_message_size while in transit.
        direct_data_producer
            .send(
                WebRtcMessage::Binary(Cow::Borrowed(largest_allowed_message.as_slice())),
                Some(vec![subchannel]),
                Some(subchannel),
                None,
            )
            .expect("Failed to send message");

        // Send a message without subchannels so it's guaranteed that it will reach the
        // final DataConsumer. And wait for reception of this message so at this time we
        // know whether the previous ones also arrived.
        direct_data_producer
            .send(
                WebRtcMessage::String(Cow::Borrowed("bye".as_bytes())),
                None,
                None,
                None,
            )
            .expect("Failed to send message");

        let received_messages = received_rx.await.expect("Failed to receive messages");

        // The too large message must have been dropped by the piped DataConsumer.
        assert_eq!(
            received_messages,
            [largest_allowed_message, "bye".as_bytes().to_vec()]
        );
    });
}
