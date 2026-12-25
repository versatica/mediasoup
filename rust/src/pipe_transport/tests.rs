use crate::prelude::*;
use crate::router::NewTransport;
use event_listener_primitives::HandlerId;
use futures_lite::future;
use parking_lot::Mutex;
use std::collections::HashMap;
use std::env;
use std::net::{IpAddr, Ipv4Addr};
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

async fn create_workers_and_routers() -> (Worker, Worker, Router, Router) {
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

    (worker1, worker2, router1, router2)
}

async fn create_webrtc_transport(router: &Router) -> WebRtcTransport {
    router
        .create_webrtc_transport({
            let mut webrtc_transport_options =
                WebRtcTransportOptions::new(WebRtcTransportListenInfos::new(udp_listen_info()));

            webrtc_transport_options.enable_sctp = true;

            webrtc_transport_options
        })
        .await
        .expect("Failed to create WebRTC transport")
}

#[test]
fn producer_close_is_transmitted_to_pipe_consumer() {
    init();

    future::block_on(async move {
        let (_worker1, _worker2, router1, router2) = create_workers_and_routers().await;
        let webrtc_transport1 = create_webrtc_transport(&router1).await;
        let webrtc_transport2 = create_webrtc_transport(&router2).await;

        let video_producer = webrtc_transport1
            .produce(video_producer_options())
            .await
            .expect("Failed to produce video");

        let PipeProducerToRouterPair { pipe_producer, .. } = router1
            .pipe_producer_to_router(video_producer.id(), PipeToRouterOptions::new(router2.id()))
            .await
            .expect("Failed to pipe video producer to router");

        let pipe_producer = pipe_producer.into_inner();

        let video_consumer = webrtc_transport2
            .consume(ConsumerOptions::new(
                pipe_producer.id(),
                consumer_device_capabilities(),
            ))
            .await
            .expect("Failed to consume video");

        let (mut producer_close_tx, producer_close_rx) = async_oneshot::oneshot::<()>();

        let _handler = video_consumer.on_producer_close(move || {
            let _ = producer_close_tx.send(());
        });

        video_producer.close();

        assert!(video_producer.closed());

        producer_close_rx
            .await
            .expect("Failed to receive producer_close event");

        assert!(video_consumer.closed());
        assert!(matches!(
            video_consumer.dump().await,
            Err(RequestError::NotFound { .. })
        ));
    });
}

#[test]
fn data_producer_close_is_transmitted_to_pipe_data_consumer() {
    init();

    future::block_on(async move {
        let (_worker1, _worker2, router1, router2) = create_workers_and_routers().await;
        let webrtc_transport1 = create_webrtc_transport(&router1).await;
        let webrtc_transport2 = create_webrtc_transport(&router2).await;

        let data_producer = webrtc_transport1
            .produce_data(data_producer_options())
            .await
            .expect("Failed to produce data");

        let PipeDataProducerToRouterPair {
            pipe_data_producer, ..
        } = router1
            .pipe_data_producer_to_router(
                data_producer.id(),
                PipeToRouterOptions::new(router2.id()),
            )
            .await
            .expect("Failed to pipe data producer to router");

        let pipe_data_producer = pipe_data_producer.into_inner();

        let data_consumer = webrtc_transport2
            .consume_data(DataConsumerOptions::new_sctp(pipe_data_producer.id()))
            .await
            .expect("Failed to consume data");

        let (mut data_producer_close_tx, data_producer_close_rx) = async_oneshot::oneshot::<()>();

        let _handler = data_consumer.on_data_producer_close(move || {
            let _ = data_producer_close_tx.send(());
        });

        data_producer.close();

        assert!(data_producer.closed());

        data_producer_close_rx
            .await
            .expect("Failed to receive data_producer_close event");

        assert!(data_consumer.closed());
        assert!(matches!(
            data_consumer.dump().await,
            Err(RequestError::NotFound { .. })
        ));
    });
}

#[test]
fn pipe_to_router_called_in_two_routers_passing_one_to_each_other_as_argument_generates_a_single_pipe_transport_pair(
) {
    init();

    future::block_on(async move {
        let (worker1, worker2, _router1, _router2) = create_workers_and_routers().await;

        let router_a = worker1
            .create_router(RouterOptions::new(media_codecs()))
            .await
            .expect("Failed to create router_a");

        let router_b = worker2
            .create_router(RouterOptions::new(media_codecs()))
            .await
            .expect("Failed to create router_b");

        let transport_a = create_webrtc_transport(&router_a).await;
        let transport_b = create_webrtc_transport(&router_b).await;

        let audio_producer_a = transport_a
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let audio_producer_b = transport_b
            .produce(audio_producer_options())
            .await
            .expect("Failed to produce audio");

        let pipe_transports_a =
            Arc::new(Mutex::new(HashMap::<TransportId, WeakPipeTransport>::new()));
        let pipe_transports_b =
            Arc::new(Mutex::new(HashMap::<TransportId, WeakPipeTransport>::new()));
        let close_handlers = Arc::new(Mutex::new(Vec::<HandlerId>::new()));
        let mut new_transport_handlers = Vec::new();

        for (router, pipe_transports) in [
            (&router_a, &pipe_transports_a),
            (&router_b, &pipe_transports_b),
        ] {
            new_transport_handlers.push(router.on_new_transport({
                let pipe_transports = Arc::clone(pipe_transports);
                let close_handlers = Arc::clone(&close_handlers);

                move |new_transport| {
                    let NewTransport::Pipe(transport) = new_transport else {
                        return;
                    };

                    pipe_transports
                        .lock()
                        .insert(transport.id(), transport.downgrade());
                    close_handlers.lock().push(transport.on_close(Box::new({
                        let pipe_transports = Arc::clone(&pipe_transports);
                        let transport_id = transport.id();

                        move || {
                            pipe_transports.lock().remove(&transport_id);
                        }
                    })));
                }
            }));
        }

        let (result_a, result_b) = future::zip(
            router_a.pipe_producer_to_router(
                audio_producer_a.id(),
                PipeToRouterOptions::new(router_b.id()),
            ),
            router_b.pipe_producer_to_router(
                audio_producer_b.id(),
                PipeToRouterOptions::new(router_a.id()),
            ),
        )
        .await;

        let _pair_a = result_a.expect("Failed to pipe audio_producer_a to router_b");
        let _pair_b = result_b.expect("Failed to pipe audio_producer_b to router_a");

        // There should be a single PipeTransport in each Router and they must be connected.
        assert_eq!(pipe_transports_a.lock().len(), 1);
        assert_eq!(pipe_transports_b.lock().len(), 1);

        let pipe_transport_a = pipe_transports_a
            .lock()
            .values()
            .next()
            .and_then(WeakPipeTransport::upgrade)
            .expect("PipeTransport in router_a is gone");
        let pipe_transport_b = pipe_transports_b
            .lock()
            .values()
            .next()
            .and_then(WeakPipeTransport::upgrade)
            .expect("PipeTransport in router_b is gone");

        assert_eq!(
            Some(pipe_transport_a.tuple().local_port()),
            pipe_transport_b.tuple().remote_port()
        );
        assert_eq!(
            Some(pipe_transport_b.tuple().local_port()),
            pipe_transport_a.tuple().remote_port()
        );

        router_a.close();

        assert_eq!(pipe_transports_a.lock().len(), 0);
        assert_eq!(pipe_transports_b.lock().len(), 0);
    });
}
