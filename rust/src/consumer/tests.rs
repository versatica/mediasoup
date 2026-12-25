use crate::prelude::*;
use futures_lite::future;
use std::env;
use std::net::{IpAddr, Ipv4Addr};
use std::num::{NonZeroU32, NonZeroU8};

#[derive(Debug, PartialEq)]
struct ProducerAppData {
    foo: u8,
    bar: &'static str,
}

struct Context {
    _worker: Worker,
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
                    ("foo", 222.222.into()),
                    ("bar", "333".into()),
                    ("baz", "".into()),
                ]),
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
        _worker: worker,
        router,
        _webrtc_transport1: webrtc_transport1,
        webrtc_transport2,
        audio_producer,
        video_producer,
    }
}

async fn consume(transport: &WebRtcTransport, producer: &Producer) -> Consumer {
    transport
        .consume(ConsumerOptions::new(
            producer.id(),
            consumer_device_capabilities(),
        ))
        .await
        .expect("Failed to consume")
}

#[test]
fn consumer_close_succeeds() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;
        let audio_consumer = consume(&ctx.webrtc_transport2, &ctx.audio_producer).await;
        let video_consumer = consume(&ctx.webrtc_transport2, &ctx.video_producer).await;
        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _handler = audio_consumer.on_close(move || {
            let _ = close_tx.send(());
        });

        audio_consumer.close();

        close_rx.await.expect("Failed to receive close event");

        assert!(audio_consumer.closed());
        assert!(matches!(
            audio_consumer.dump().await,
            Err(RequestError::NotFound { .. })
        ));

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

        let transport_dump = ctx
            .webrtc_transport2
            .dump()
            .await
            .expect("Failed to dump WebRTC transport");

        assert_eq!(transport_dump.id, ctx.webrtc_transport2.id());
        assert_eq!(transport_dump.producer_ids, vec![]);
        assert_eq!(transport_dump.consumer_ids, vec![video_consumer.id()]);
    });
}

#[test]
fn consumer_methods_fail_if_closed() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;
        let audio_consumer = consume(&ctx.webrtc_transport2, &ctx.audio_producer).await;

        audio_consumer.close();

        assert!(matches!(
            audio_consumer.dump().await,
            Err(RequestError::NotFound { .. })
        ));
        assert!(matches!(
            audio_consumer.get_stats().await,
            Err(RequestError::NotFound { .. })
        ));
        assert!(matches!(
            audio_consumer.pause().await,
            Err(RequestError::NotFound { .. })
        ));
        assert!(matches!(
            audio_consumer.resume().await,
            Err(RequestError::NotFound { .. })
        ));
        assert!(matches!(
            audio_consumer.set_priority(2).await,
            Err(RequestError::NotFound { .. })
        ));
        assert!(matches!(
            audio_consumer.request_key_frame().await,
            Err(RequestError::NotFound { .. })
        ));
    });
}

#[test]
fn producer_close_event() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;
        let audio_consumer = consume(&ctx.webrtc_transport2, &ctx.audio_producer).await;
        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _close_handler = audio_consumer.on_close(move || {
            let _ = close_tx.send(());
        });

        let (mut producer_close_tx, producer_close_rx) = async_oneshot::oneshot::<()>();

        let _producer_close_handler = audio_consumer.on_producer_close(move || {
            let _ = producer_close_tx.send(());
        });

        ctx.audio_producer.close();

        producer_close_rx
            .await
            .expect("Failed to receive producer_close event");
        close_rx.await.expect("Failed to receive close event");

        assert!(audio_consumer.closed());
        assert!(matches!(
            audio_consumer.dump().await,
            Err(RequestError::NotFound { .. })
        ));
    });
}

#[test]
fn transport_close_event() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;
        let video_consumer = consume(&ctx.webrtc_transport2, &ctx.video_producer).await;
        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _close_handler = video_consumer.on_close(move || {
            let _ = close_tx.send(());
        });

        let (mut transport_close_tx, transport_close_rx) = async_oneshot::oneshot::<()>();

        let _transport_close_handler = video_consumer.on_transport_close(move || {
            let _ = transport_close_tx.send(());
        });

        ctx.webrtc_transport2.close();

        transport_close_rx
            .await
            .expect("Failed to receive transport_close event");
        close_rx.await.expect("Failed to receive close event");

        assert!(video_consumer.closed());
        assert!(matches!(
            video_consumer.dump().await,
            Err(RequestError::NotFound { .. })
        ));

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
            Some(&Default::default())
        );
        assert!(router_dump.map_consumer_id_producer_id.is_empty());
    });
}
