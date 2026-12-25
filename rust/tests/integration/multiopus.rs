use futures_lite::future;
use mediasoup::prelude::*;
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
    vec![RouterRtpCodecCapability::Audio {
        mime_type: MimeTypeAudio::MultiChannelOpus,
        preferred_payload_type: Some(100),
        clock_rate: NonZeroU32::new(48000).unwrap(),
        channels: NonZeroU8::new(6).unwrap(),
        parameters: RtpCodecParametersParameters::from([
            ("useinbandfec", 1_u32.into()),
            ("channel_mapping", "0,4,1,2,3,5".into()),
            ("num_streams", 4_u32.into()),
            ("coupled_streams", 2_u32.into()),
        ]),
        rtcp_feedback: vec![],
    }]
}

fn audio_producer_options() -> ProducerOptions {
    ProducerOptions::new(
        MediaKind::Audio,
        RtpParameters {
            mid: Some("AUDIO".to_string()),
            codecs: vec![RtpCodecParameters::Audio {
                mime_type: MimeTypeAudio::MultiChannelOpus,
                payload_type: 0,
                clock_rate: NonZeroU32::new(48000).unwrap(),
                channels: NonZeroU8::new(6).unwrap(),
                parameters: RtpCodecParametersParameters::from([
                    ("useinbandfec", 1_u32.into()),
                    ("channel_mapping", "0,4,1,2,3,5".into()),
                    ("num_streams", 4_u32.into()),
                    ("coupled_streams", 2_u32.into()),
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
            ..RtpParameters::default()
        },
    )
}

fn consumer_device_capabilities() -> RtpCapabilities {
    RtpCapabilities {
        codecs: vec![RtpCodecCapability::Audio {
            mime_type: MimeTypeAudio::MultiChannelOpus,
            preferred_payload_type: 100,
            clock_rate: NonZeroU32::new(48000).unwrap(),
            channels: NonZeroU8::new(6).unwrap(),
            parameters: RtpCodecParametersParameters::from([
                ("channel_mapping", "0,4,1,2,3,5".into()),
                ("num_streams", 4_u32.into()),
                ("coupled_streams", 2_u32.into()),
            ]),
            rtcp_feedback: vec![],
        }],
        header_extensions: vec![
            RtpHeaderExtension {
                kind: MediaKind::Audio,
                uri: RtpHeaderExtensionUri::Mid,
                preferred_id: 1,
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
                kind: MediaKind::Audio,
                uri: RtpHeaderExtensionUri::SsrcAudioLevel,
                preferred_id: 10,
                preferred_encrypt: false,
                direction: RtpHeaderExtensionDirection::default(),
            },
        ],
    }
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

fn audio_producer_options_with_multiopus_parameters(
    num_streams: u32,
    coupled_streams: u32,
) -> ProducerOptions {
    ProducerOptions::new(
        MediaKind::Audio,
        RtpParameters {
            mid: Some("AUDIO".to_string()),
            codecs: vec![RtpCodecParameters::Audio {
                mime_type: MimeTypeAudio::MultiChannelOpus,
                payload_type: 0,
                clock_rate: NonZeroU32::new(48000).unwrap(),
                channels: NonZeroU8::new(6).unwrap(),
                parameters: RtpCodecParametersParameters::from([
                    ("channel_mapping", "0,4,1,2,3,5".into()),
                    ("num_streams", num_streams.into()),
                    ("coupled_streams", coupled_streams.into()),
                ]),
                rtcp_feedback: vec![],
            }],
            ..RtpParameters::default()
        },
    )
}

#[test]
fn produce_and_consume_succeed() {
    init();

    future::block_on(async move {
        let (_worker, router, webrtc_transport) = create_context().await;

        let audio_producer = webrtc_transport
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        assert_eq!(
            audio_producer.rtp_parameters().codecs,
            vec![RtpCodecParameters::Audio {
                mime_type: MimeTypeAudio::MultiChannelOpus,
                payload_type: 0,
                clock_rate: NonZeroU32::new(48000).unwrap(),
                channels: NonZeroU8::new(6).unwrap(),
                parameters: RtpCodecParametersParameters::from([
                    ("useinbandfec", 1_u32.into()),
                    ("channel_mapping", "0,4,1,2,3,5".into()),
                    ("num_streams", 4_u32.into()),
                    ("coupled_streams", 2_u32.into()),
                ]),
                rtcp_feedback: vec![],
            }]
        );

        assert!(router.can_consume(&audio_producer.id(), &consumer_device_capabilities()));

        let audio_consumer = webrtc_transport
            .consume(ConsumerOptions::new(
                audio_producer.id(),
                consumer_device_capabilities(),
            ))
            .await
            .expect("Failed to consume audio");

        assert_eq!(
            audio_consumer.rtp_parameters().codecs,
            vec![RtpCodecParameters::Audio {
                mime_type: MimeTypeAudio::MultiChannelOpus,
                payload_type: 100,
                clock_rate: NonZeroU32::new(48000).unwrap(),
                channels: NonZeroU8::new(6).unwrap(),
                parameters: RtpCodecParametersParameters::from([
                    ("useinbandfec", 1_u32.into()),
                    ("channel_mapping", "0,4,1,2,3,5".into()),
                    ("num_streams", 4_u32.into()),
                    ("coupled_streams", 2_u32.into()),
                ]),
                rtcp_feedback: vec![],
            }]
        );
    });
}

#[test]
fn fails_to_produce_wrong_parameters() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport) = create_context().await;

        assert!(matches!(
            webrtc_transport
                .produce(audio_producer_options_with_multiopus_parameters(2, 2))
                .await,
            Err(ProduceError::FailedRtpParametersMapping(
                RtpParametersMappingError::UnsupportedCodec { .. }
            ))
        ));

        assert!(matches!(
            webrtc_transport
                .produce(audio_producer_options_with_multiopus_parameters(4, 1))
                .await,
            Err(ProduceError::FailedRtpParametersMapping(
                RtpParametersMappingError::UnsupportedCodec { .. }
            ))
        ));
    });
}

#[test]
fn fails_to_consume_wrong_channels() {
    init();

    future::block_on(async move {
        let (_worker, router, webrtc_transport) = create_context().await;

        let audio_producer = webrtc_transport
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let local_consumer_device_capabilities = RtpCapabilities {
            codecs: vec![RtpCodecCapability::Audio {
                mime_type: MimeTypeAudio::MultiChannelOpus,
                preferred_payload_type: 100,
                clock_rate: NonZeroU32::new(48000).unwrap(),
                channels: NonZeroU8::new(8).unwrap(),
                parameters: RtpCodecParametersParameters::from([
                    ("channel_mapping", "0,4,1,2,3,5".into()),
                    ("num_streams", 4_u32.into()),
                    ("coupled_streams", 2_u32.into()),
                ]),
                rtcp_feedback: vec![],
            }],
            header_extensions: vec![],
        };

        assert!(!router.can_consume(&audio_producer.id(), &local_consumer_device_capabilities));

        assert!(webrtc_transport
            .consume(ConsumerOptions::new(
                audio_producer.id(),
                local_consumer_device_capabilities,
            ))
            .await
            .is_err());
    });
}
