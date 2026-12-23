use crate::prelude::*;
use futures_lite::future;
use std::env;
use std::net::{IpAddr, Ipv4Addr};
use std::num::{NonZeroU32, NonZeroU8};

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

fn audio_producer_options() -> ProducerOptions {
    ProducerOptions::new(
        MediaKind::Audio,
        RtpParameters {
            mid: Some("AUDIO".to_string()),
            codecs: vec![RtpCodecParameters::Audio {
                mime_type: MimeTypeAudio::Opus,
                payload_type: 0,
                clock_rate: NonZeroU32::new(48000).unwrap(),
                channels: NonZeroU8::new(2).unwrap(),
                parameters: RtpCodecParametersParameters::from([
                    ("useinbandfec", 1_u32.into()),
                    ("usedtx", 1_u32.into()),
                    ("foo", 222.222.into()),
                    ("bar", "333".into()),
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
            encodings: vec![],
            rtcp: RtcpParameters {
                cname: Some("audio-1".to_string()),
                ..RtcpParameters::default()
            },
            msid: None,
        },
    )
}

fn video_producer_options() -> ProducerOptions {
    ProducerOptions::new(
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
    )
}

async fn create_context() -> (Worker, Router, WebRtcTransport) {
    let worker_manager = WorkerManager::new();

    let worker = worker_manager
        .create_worker(WorkerSettings::default())
        .await
        .expect("Failed to create worker");

    let router = worker
        .create_router(RouterOptions::new(media_codecs()))
        .await
        .expect("Failed to create router");

    let webrtc_transport = router
        .create_webrtc_transport(WebRtcTransportOptions::new(
            WebRtcTransportListenInfos::new(TransportListenInfo {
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
            }),
        ))
        .await
        .expect("Failed to create WebRTC transport");

    (worker, router, webrtc_transport)
}

#[test]
fn producer_close_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router, webrtc_transport) = create_context().await;

        let audio_producer = webrtc_transport
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _handler = audio_producer.on_close(move || {
            let _ = close_tx.send(());
        });

        audio_producer.close();

        close_rx.await.expect("Failed to receive close event");

        assert!(audio_producer.closed());
        assert!(matches!(
            audio_producer.dump().await,
            Err(RequestError::NotFound { .. })
        ));

        let router_dump = router.dump().await.expect("Failed to dump router");

        assert!(router_dump.map_producer_id_consumer_ids.is_empty());
        assert!(router_dump.map_consumer_id_producer_id.is_empty());

        let webrtc_transport_dump = webrtc_transport
            .dump()
            .await
            .expect("Failed to dump WebRTC transport");

        assert_eq!(webrtc_transport_dump.id, webrtc_transport.id());
        assert_eq!(webrtc_transport_dump.producer_ids, vec![]);
        assert_eq!(webrtc_transport_dump.consumer_ids, vec![]);
    });
}

#[test]
fn producer_methods_fail_if_closed() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport) = create_context().await;

        let audio_producer = webrtc_transport
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        audio_producer.close();

        assert!(matches!(
            audio_producer.dump().await,
            Err(RequestError::NotFound { .. })
        ));
        assert!(matches!(
            audio_producer.get_stats().await,
            Err(RequestError::NotFound { .. })
        ));
        assert!(matches!(
            audio_producer.pause().await,
            Err(RequestError::NotFound { .. })
        ));
        assert!(matches!(
            audio_producer.resume().await,
            Err(RequestError::NotFound { .. })
        ));
    });
}

#[test]
fn transport_close_event() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport) = create_context().await;

        let video_producer = webrtc_transport
            .produce(video_producer_options())
            .await
            .expect("Failed to produce video");

        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _close_handler = video_producer.on_close(move || {
            let _ = close_tx.send(());
        });

        let (mut transport_close_tx, transport_close_rx) = async_oneshot::oneshot::<()>();

        let _transport_close_handler = video_producer.on_transport_close(move || {
            let _ = transport_close_tx.send(());
        });

        webrtc_transport.close();

        transport_close_rx
            .await
            .expect("Failed to receive transport_close event");
        close_rx.await.expect("Failed to receive close event");

        assert!(video_producer.closed());
        assert!(matches!(
            video_producer.dump().await,
            Err(RequestError::NotFound { .. })
        ));
    });
}
