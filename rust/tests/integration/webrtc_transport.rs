use futures_lite::future;
use hash_hasher::HashedSet;
use mediasoup::prelude::*;
use mediasoup::router::{Router, RouterOptions};
use mediasoup::transport::TransportTraceEventType;
use mediasoup::webrtc_transport::{
    WebRtcTransportListenInfos, WebRtcTransportOptions, WebRtcTransportRemoteParameters,
};
use mediasoup::worker::{RequestError, Worker, WorkerSettings};
use mediasoup::worker_manager::WorkerManager;
use mediasoup_types::data_structures::{
    AppData, DtlsFingerprint, DtlsParameters, DtlsRole, DtlsState, IceCandidateType, IceRole,
    IceState, ListenInfo, Protocol, SctpState,
};
use mediasoup_types::rtp_parameters::{
    MimeTypeAudio, MimeTypeVideo, RtpCodecCapability, RtpCodecParametersParameters,
    RtpHeaderExtension, RtpHeaderExtensionDirection,
};
use mediasoup_types::sctp_parameters::{SctpNegotiatedCapabilities, SctpParameters};
use portpicker::pick_unused_port;
use std::convert::TryInto;
use std::env;
use std::io::{Read, Write};
use std::net::{IpAddr, Ipv4Addr, TcpStream};
use std::num::{NonZeroU32, NonZeroU8};
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Arc;
use std::time::Duration;

struct CustomAppData {
    foo: &'static str,
}

fn media_codecs() -> Vec<RtpCodecCapability> {
    vec![
        RtpCodecCapability::Audio {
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

fn video_rtp_parameters(rtcp_feedback: Vec<RtcpFeedback>) -> RtpParameters {
    RtpParameters {
        mid: Some("VIDEO".to_string()),
        codecs: vec![RtpCodecParameters::Video {
            mime_type: MimeTypeVideo::Vp8,
            payload_type: 112,
            clock_rate: NonZeroU32::new(90000).unwrap(),
            parameters: RtpCodecParametersParameters::default(),
            rtcp_feedback,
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
    }
}

fn consumer_device_capabilities() -> RtpCapabilities {
    RtpCapabilities {
        codecs: vec![RtpCodecCapability::Video {
            mime_type: MimeTypeVideo::Vp8,
            preferred_payload_type: Some(101),
            clock_rate: NonZeroU32::new(90000).unwrap(),
            parameters: RtpCodecParametersParameters::default(),
            rtcp_feedback: vec![
                RtcpFeedback::NackPli,
                RtcpFeedback::GoogRemb,
                RtcpFeedback::TransportCc,
            ],
        }],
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
                direction: RtpHeaderExtensionDirection::SendRecv,
            },
        ],
    }
}

#[test]
fn enable_bwe_false_removes_bwe_stuff() {
    future::block_on(async move {
        let (_worker, router) = init().await;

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

        transport_options.enable_bwe = false;

        let transport = router
            .create_webrtc_transport(transport_options)
            .await
            .expect("Failed to create WebRTC transport");

        let producer = transport
            .produce(ProducerOptions::new(
                MediaKind::Video,
                video_rtp_parameters(vec![
                    RtcpFeedback::NackPli,
                    RtcpFeedback::GoogRemb,
                    RtcpFeedback::TransportCc,
                ]),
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

        // Consume with capabilities that do include the BWE header extensions and RTCP feedback.
        let consumer = transport
            .consume(ConsumerOptions::new(
                producer.id(),
                consumer_device_capabilities(),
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

async fn init() -> (Worker, Router) {
    {
        let mut builder = env_logger::builder();
        if env::var(env_logger::DEFAULT_FILTER_ENV).is_err() {
            builder.filter_level(log::LevelFilter::Off);
        }
        let _ = builder.is_test(true).try_init();
    }

    let worker_manager = WorkerManager::new();

    let worker = worker_manager
        .create_worker(WorkerSettings::default())
        .await
        .expect("Failed to create worker");

    let router = worker
        .create_router(RouterOptions::new(media_codecs()))
        .await
        .expect("Failed to create router");

    (worker, router)
}

#[test]
fn create_succeeds() {
    future::block_on(async move {
        let (_worker, router) = init().await;

        {
            let transport = router
                .create_webrtc_transport(WebRtcTransportOptions::new(
                    WebRtcTransportListenInfos::new(ListenInfo {
                        protocol: Protocol::Udp,
                        ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                        announced_address: Some("9.9.9.1".to_string()),
                        expose_internal_ip: false,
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

            let router_dump = router.dump().await.expect("Failed to dump router");
            assert_eq!(router_dump.transport_ids, {
                let mut set = HashedSet::default();
                set.insert(transport.id());
                set
            });
        }

        {
            let new_transports_count = Arc::new(AtomicUsize::new(0));

            router
                .on_new_transport({
                    let new_transports_count = Arc::clone(&new_transports_count);

                    move |_transport| {
                        new_transports_count.fetch_add(1, Ordering::SeqCst);
                    }
                })
                .detach();

            let transport1 = router
                .create_webrtc_transport({
                    let mut webrtc_transport_options = WebRtcTransportOptions::new(
                        vec![
                            ListenInfo {
                                protocol: Protocol::Udp,
                                ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                                announced_address: Some("9.9.9.1".to_string()),
                                expose_internal_ip: true,
                                port: None,
                                port_range: None,
                                flags: None,
                                send_buffer_size: None,
                                recv_buffer_size: None,
                                tcp_validation_timeout_ms: None,
                            },
                            ListenInfo {
                                protocol: Protocol::Udp,
                                ip: IpAddr::V4(Ipv4Addr::UNSPECIFIED),
                                announced_address: Some("foo1.bar.org".to_string()),
                                expose_internal_ip: false,
                                port: None,
                                port_range: None,
                                flags: None,
                                send_buffer_size: None,
                                recv_buffer_size: None,
                                tcp_validation_timeout_ms: None,
                            },
                            ListenInfo {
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
                            },
                        ]
                        .try_into()
                        .unwrap(),
                    );
                    webrtc_transport_options.enable_sctp = true;
                    webrtc_transport_options.max_send_message_size = 1000001;
                    webrtc_transport_options.max_receive_message_size = 1000002;
                    webrtc_transport_options.sctp_send_buffer_size = 2000001;
                    webrtc_transport_options.sctp_per_stream_send_queue_limit = 2000002;
                    webrtc_transport_options.sctp_max_receiver_window_buffer_size = 2000003;
                    webrtc_transport_options.app_data = AppData::new(CustomAppData { foo: "bar" });

                    webrtc_transport_options
                })
                .await
                .expect("Failed to create WebRTC transport");

            assert_eq!(new_transports_count.load(Ordering::SeqCst), 1);
            assert_eq!(
                transport1
                    .app_data()
                    .downcast_ref::<CustomAppData>()
                    .unwrap()
                    .foo,
                "bar",
            );
            assert_eq!(transport1.ice_role(), IceRole::Controlled);
            assert_eq!(transport1.ice_parameters().ice_lite, Some(true));
            assert_eq!(
                transport1.sctp_parameters(),
                Some(SctpParameters {
                    port: 5_000,
                    max_send_message_size: 1_000_001,
                    max_receive_message_size: 1_000_002,
                    send_buffer_size: 2000001,
                    per_stream_send_queue_limit: 2_000_002,
                    max_receiver_window_buffer_size: 2_000_003,
                    is_data_channel: true,
                }),
            );
            {
                let ice_candidates = transport1.ice_candidates();
                assert_eq!(ice_candidates.len(), 4);
                assert_eq!(ice_candidates[0].address, "9.9.9.1");
                assert_eq!(ice_candidates[0].protocol, Protocol::Udp);
                assert_eq!(ice_candidates[0].r#type, IceCandidateType::Host);
                assert_eq!(ice_candidates[0].tcp_type, None);
                assert_eq!(ice_candidates[1].address, "127.0.0.1");
                assert_eq!(ice_candidates[1].protocol, Protocol::Udp);
                assert_eq!(ice_candidates[1].r#type, IceCandidateType::Host);
                assert_eq!(ice_candidates[1].tcp_type, None);
                assert_eq!(ice_candidates[2].address, "foo1.bar.org");
                assert_eq!(ice_candidates[2].protocol, Protocol::Udp);
                assert_eq!(ice_candidates[2].r#type, IceCandidateType::Host);
                assert_eq!(ice_candidates[2].tcp_type, None);
                assert_eq!(ice_candidates[3].address, "127.0.0.1");
                assert_eq!(ice_candidates[3].protocol, Protocol::Udp);
                assert_eq!(ice_candidates[3].r#type, IceCandidateType::Host);
                assert_eq!(ice_candidates[3].tcp_type, None);
                assert_eq!(ice_candidates[3].address, "127.0.0.1");
                assert_eq!(ice_candidates[3].protocol, Protocol::Udp);
                assert_eq!(ice_candidates[3].r#type, IceCandidateType::Host);
                assert_eq!(ice_candidates[3].tcp_type, None);
                assert!(ice_candidates[0].priority > ice_candidates[1].priority);
                assert!(ice_candidates[1].priority > ice_candidates[2].priority);
                assert!(ice_candidates[2].priority > ice_candidates[3].priority);
            }

            assert_eq!(transport1.ice_state(), IceState::New);
            assert_eq!(transport1.ice_selected_tuple(), None);
            assert_eq!(transport1.dtls_parameters().role, DtlsRole::Auto);
            assert_eq!(transport1.dtls_state(), DtlsState::New);
            assert_eq!(transport1.sctp_state(), Some(SctpState::New));
            assert_eq!(transport1.sctp_negotiated_capabilities(), None);

            {
                let transport_dump = transport1
                    .dump()
                    .await
                    .expect("Failed to dump WebRTC transport");

                assert_eq!(transport_dump.id, transport1.id());
                assert!(!transport_dump.direct);
                assert_eq!(transport_dump.producer_ids, vec![]);
                assert_eq!(transport_dump.consumer_ids, vec![]);
                assert_eq!(transport_dump.ice_role, transport1.ice_role());
                assert_eq!(&transport_dump.ice_parameters, transport1.ice_parameters());
                assert_eq!(&transport_dump.ice_candidates, transport1.ice_candidates());
                assert_eq!(transport_dump.ice_state, transport1.ice_state());
                assert_eq!(
                    transport_dump.ice_selected_tuple,
                    transport1.ice_selected_tuple(),
                );
                assert_eq!(transport_dump.dtls_parameters, transport1.dtls_parameters());
                assert_eq!(transport_dump.dtls_state, transport1.dtls_state());
                assert_eq!(transport_dump.sctp_parameters, transport1.sctp_parameters());
                assert_eq!(transport_dump.sctp_state, transport1.sctp_state());
                assert_eq!(
                    transport_dump.sctp_negotiated_capabilities,
                    Some(SctpNegotiatedCapabilities {
                        negotiated_max_outbound_streams: 0,
                        negotiated_max_inbound_streams: 0
                    })
                );
            }
        }
    });
}

#[test]
fn create_with_fixed_port_succeeds() {
    future::block_on(async move {
        let (_worker, router) = init().await;

        let port = pick_unused_port().unwrap();

        let transport = router
            .create_webrtc_transport({
                WebRtcTransportOptions::new(WebRtcTransportListenInfos::new(ListenInfo {
                    protocol: Protocol::Udp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: Some("9.9.9.1".to_string()),
                    expose_internal_ip: false,
                    port: Some(port),
                    port_range: None,
                    flags: None,
                    send_buffer_size: None,
                    recv_buffer_size: None,
                    tcp_validation_timeout_ms: None,
                }))
            })
            .await
            .expect("Failed to create WebRTC transport");

        assert_eq!(transport.ice_candidates().first().unwrap().port, port);
    });
}

#[test]
fn create_with_port_range_succeeds() {
    future::block_on(async move {
        let (_worker, router) = init().await;
        // NOTE: Out of the default RTC port range of the other Workers and of the
        // range in which pick_unused_port() looks for ports, since tests run in
        // parallel and any of them could take a port of this range otherwise.
        let port_range = 8888..=8889;

        let transport1 = router
            .create_webrtc_transport({
                WebRtcTransportOptions::new(WebRtcTransportListenInfos::new(ListenInfo {
                    protocol: Protocol::Udp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: Some("9.9.9.1".to_string()),
                    expose_internal_ip: false,
                    port: None,
                    port_range: Some(port_range.clone()),
                    flags: None,
                    send_buffer_size: None,
                    recv_buffer_size: None,
                    tcp_validation_timeout_ms: None,
                }))
            })
            .await
            .expect("Failed to create WebRTC transport");

        let port1 = transport1.ice_candidates().first().unwrap().port;
        assert!(port1 >= *port_range.start() && port1 <= *port_range.end());

        let transport2 = router
            .create_webrtc_transport({
                WebRtcTransportOptions::new(WebRtcTransportListenInfos::new(ListenInfo {
                    protocol: Protocol::Udp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: Some("9.9.9.1".to_string()),
                    expose_internal_ip: false,
                    port: None,
                    port_range: Some(port_range.clone()),
                    flags: None,
                    send_buffer_size: None,
                    recv_buffer_size: None,
                    tcp_validation_timeout_ms: None,
                }))
            })
            .await
            .expect("Failed to create WebRTC transport");

        let port2 = transport2.ice_candidates().first().unwrap().port;
        assert!(port2 >= *port_range.start() && port2 <= *port_range.end());

        assert!(matches!(
            router
                .create_webrtc_transport({
                    WebRtcTransportOptions::new(WebRtcTransportListenInfos::new(ListenInfo {
                        protocol: Protocol::Udp,
                        ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                        announced_address: Some("9.9.9.1".to_string()),
                        expose_internal_ip: false,
                        port: None,
                        port_range: Some(port_range.clone()),
                        flags: None,
                        send_buffer_size: None,
                        recv_buffer_size: None,
                        tcp_validation_timeout_ms: None,
                    }))
                })
                .await,
            Err(RequestError::Response { .. }),
        ));
    });
}

#[test]
fn weak() {
    future::block_on(async move {
        let (_worker, router) = init().await;

        let transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(ListenInfo {
                    protocol: Protocol::Udp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: Some("9.9.9.1".to_string()),
                    expose_internal_ip: false,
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

        let weak_transport = transport.downgrade();

        assert!(weak_transport.upgrade().is_some());

        drop(transport);

        assert!(weak_transport.upgrade().is_none());
    });
}

#[test]
fn create_non_bindable_ip() {
    future::block_on(async move {
        let (_worker, router) = init().await;

        assert!(matches!(
            router
                .create_webrtc_transport(WebRtcTransportOptions::new(
                    WebRtcTransportListenInfos::new(ListenInfo {
                        protocol: Protocol::Udp,
                        ip: "8.8.8.8".parse().unwrap(),
                        announced_address: None,
                        expose_internal_ip: false,
                        port: None,
                        port_range: None,
                        flags: None,
                        send_buffer_size: None,
                        recv_buffer_size: None,
                        tcp_validation_timeout_ms: None,
                    },)
                ))
                .await,
            Err(RequestError::Response { .. }),
        ));
    });
}

#[test]
fn get_stats_succeeds() {
    future::block_on(async move {
        let (_worker, router) = init().await;

        let transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(ListenInfo {
                    protocol: Protocol::Udp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: Some("9.9.9.1".to_string()),
                    expose_internal_ip: false,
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

        let stats = transport
            .get_stats()
            .await
            .expect("Failed to get stats on WebRTC transport");

        assert_eq!(stats.len(), 1);
        assert_eq!(stats[0].transport_id, transport.id());
        assert_eq!(stats[0].ice_role, IceRole::Controlled);
        assert_eq!(stats[0].ice_state, IceState::New);
        assert_eq!(stats[0].dtls_state, DtlsState::New);
        assert_eq!(stats[0].sctp_state, None);
        assert_eq!(stats[0].bytes_received, 0);
        assert_eq!(stats[0].recv_bitrate, 0);
        assert_eq!(stats[0].bytes_sent, 0);
        assert_eq!(stats[0].send_bitrate, 0);
        assert_eq!(stats[0].rtp_bytes_received, 0);
        assert_eq!(stats[0].rtp_recv_bitrate, 0);
        assert_eq!(stats[0].rtp_bytes_sent, 0);
        assert_eq!(stats[0].rtp_send_bitrate, 0);
        assert_eq!(stats[0].rtx_bytes_received, 0);
        assert_eq!(stats[0].rtx_recv_bitrate, 0);
        assert_eq!(stats[0].rtx_bytes_sent, 0);
        assert_eq!(stats[0].rtx_send_bitrate, 0);
        assert_eq!(stats[0].probation_bytes_sent, 0);
        assert_eq!(stats[0].probation_send_bitrate, 0);
        assert_eq!(stats[0].ice_selected_tuple, None);
        assert_eq!(stats[0].max_incoming_bitrate, None);
    });
}

#[test]
fn connect_succeeds() {
    future::block_on(async move {
        let (_worker, router) = init().await;

        let transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(ListenInfo {
                    protocol: Protocol::Udp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: Some("9.9.9.1".to_string()),
                    expose_internal_ip: false,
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

        let dtls_parameters = DtlsParameters {
            role: DtlsRole::Client,
            fingerprints: vec![DtlsFingerprint::Sha256 {
                value: [
                    0x82, 0x5A, 0x68, 0x3D, 0x36, 0xC3, 0x0A, 0xDE, 0xAF, 0xE7, 0x32, 0x43, 0xD2,
                    0x88, 0x83, 0x57, 0xAC, 0x2D, 0x65, 0xE5, 0x80, 0xC4, 0xB6, 0xFB, 0xAF, 0x1A,
                    0xA0, 0x21, 0x9F, 0x6D, 0x0C, 0xAD,
                ],
            }],
        };

        transport
            .connect(WebRtcTransportRemoteParameters {
                dtls_parameters: dtls_parameters.clone(),
            })
            .await
            .expect("Failed to establish WebRTC transport connection");

        // Must fail if connected.
        assert!(matches!(
            transport
                .connect(WebRtcTransportRemoteParameters { dtls_parameters })
                .await,
            Err(RequestError::Response { .. }),
        ));

        assert_eq!(transport.dtls_parameters().role, DtlsRole::Server);
    });
}

#[test]
fn set_max_incoming_bitrate_succeeds() {
    future::block_on(async move {
        let (_worker, router) = init().await;

        let transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(ListenInfo {
                    protocol: Protocol::Udp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: Some("9.9.9.1".to_string()),
                    expose_internal_ip: false,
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

        transport
            .set_max_incoming_bitrate(1000000)
            .await
            .expect("Failed to set max incoming bitrate on WebRTC transport");

        // Remove limit.
        transport
            .set_max_incoming_bitrate(0)
            .await
            .expect("Failed to remove limit in max incoming bitrate on WebRTC transport");
    });
}

#[test]
fn set_max_outgoing_bitrate_succeeds() {
    future::block_on(async move {
        let (_worker, router) = init().await;

        let transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(ListenInfo {
                    protocol: Protocol::Udp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: Some("9.9.9.1".to_string()),
                    expose_internal_ip: false,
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

        transport
            .set_max_outgoing_bitrate(2000000)
            .await
            .expect("Failed to set max outgoing bitrate on WebRTC transport");

        // Remove limit.
        transport
            .set_max_outgoing_bitrate(0)
            .await
            .expect("Failed to remove limit in max outgoing bitrate on WebRTC transport");
    });
}

#[test]
fn set_min_outgoing_bitrate_succeeds() {
    future::block_on(async move {
        let (_worker, router) = init().await;

        let transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(ListenInfo {
                    protocol: Protocol::Udp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: Some("9.9.9.1".to_string()),
                    expose_internal_ip: false,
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

        transport
            .set_min_outgoing_bitrate(100000)
            .await
            .expect("Failed to set min outgoing bitrate on WebRTC transport");

        // Remove limit.
        transport
            .set_min_outgoing_bitrate(0)
            .await
            .expect("Failed to remove limit in min outgoing bitrate on WebRTC transport");
    });
}

#[test]
fn restart_ice_succeeds() {
    future::block_on(async move {
        let (_worker, router) = init().await;

        let transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(ListenInfo {
                    protocol: Protocol::Udp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: Some("9.9.9.1".to_string()),
                    expose_internal_ip: false,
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

        let previous_ice_username_fragment = transport.ice_parameters().username_fragment.clone();
        let previous_ice_password = transport.ice_parameters().password.clone();

        let ice_parameters = transport
            .restart_ice()
            .await
            .expect("Failed to initiate ICE Restart on WebRTC transport");

        assert_ne!(
            ice_parameters.username_fragment,
            previous_ice_username_fragment
        );
        assert_ne!(ice_parameters.password, previous_ice_password);
    });
}

#[test]
fn enable_trace_event_succeeds() {
    future::block_on(async move {
        let (_worker, router) = init().await;

        let transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(ListenInfo {
                    protocol: Protocol::Udp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: Some("9.9.9.1".to_string()),
                    expose_internal_ip: false,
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

        {
            transport
                .enable_trace_event(vec![TransportTraceEventType::Probation])
                .await
                .expect("Failed to enable trace event");

            let dump = transport
                .dump()
                .await
                .expect("Failed to dump WebRTC transport");

            assert_eq!(
                dump.trace_event_types,
                vec![TransportTraceEventType::Probation]
            );
        }

        {
            transport
                .enable_trace_event(vec![
                    TransportTraceEventType::Probation,
                    TransportTraceEventType::Bwe,
                ])
                .await
                .expect("Failed to enable trace event");

            let dump = transport
                .dump()
                .await
                .expect("Failed to dump WebRTC transport");

            assert_eq!(
                dump.trace_event_types,
                vec![
                    TransportTraceEventType::Probation,
                    TransportTraceEventType::Bwe,
                ]
            );
        }

        {
            transport
                .enable_trace_event(vec![])
                .await
                .expect("Failed to enable trace event");

            let dump = transport
                .dump()
                .await
                .expect("Failed to dump WebRTC transport");

            assert_eq!(dump.trace_event_types, vec![]);
        }
    });
}

#[test]
fn close_event() {
    future::block_on(async move {
        let (_worker, router) = init().await;

        let transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(ListenInfo {
                    protocol: Protocol::Udp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: Some("9.9.9.1".to_string()),
                    expose_internal_ip: false,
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

        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();
        let _handler = transport.on_close(Box::new(move || {
            let _ = close_tx.send(());
        }));

        drop(transport);

        close_rx.await.expect("Failed to receive close event");
    });
}

#[test]
fn closes_tcp_connections_that_do_not_become_ice_tuples() {
    future::block_on(async move {
        let (_worker, router) = init().await;

        let port = pick_unused_port().unwrap();

        let _transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(ListenInfo {
                    protocol: Protocol::Tcp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: None,
                    expose_internal_ip: false,
                    port: Some(port),
                    port_range: None,
                    flags: None,
                    send_buffer_size: None,
                    recv_buffer_size: None,
                    tcp_validation_timeout_ms: Some(2000),
                }),
            ))
            .await
            .expect("Failed to create WebRTC transport");

        // RFC 4571 framed non STUN data.
        let non_stun_frame: &[u8] = &[0x00, 0x04, 0xff, 0xff, 0xff, 0xff];

        // RFC 4571 framed STUN Binding request with USERNAME "foo:bar", which does
        // not match the WebRtcTransport. It has no FINGERPRINT attribute, so the
        // WebRtcTransport replies with a 400 error response.
        let unknown_username_fragment_stun_frame: &[u8] = &[
            // Frame length.
            0x00, 0x20, //
            // Binding request, message length 12, magic cookie.
            0x00, 0x01, 0x00, 0x0c, 0x21, 0x12, 0xa4, 0x42, //
            // Transaction ID.
            0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, //
            // USERNAME attribute, length 7, "foo:bar" plus 1 byte of padding.
            0x00, 0x06, 0x00, 0x07, 0x66, 0x6f, 0x6f, 0x3a, 0x62, 0x61, 0x72, 0x00,
        ];

        let mut streams = Vec::new();

        for data in [
            None,
            Some(non_stun_frame),
            Some(unknown_username_fragment_stun_frame),
        ] {
            let mut stream = TcpStream::connect((Ipv4Addr::LOCALHOST, port))
                .expect("Failed to connect to WebRTC transport");

            stream
                .set_read_timeout(Some(Duration::from_secs(4)))
                .expect("Failed to set read timeout");

            if let Some(data) = data {
                stream.write_all(data).expect("Failed to write data");
            }

            streams.push(stream);
        }

        for mut stream in streams {
            let mut buffer = Vec::new();

            // The worker closes the connection, so reading until EOF succeeds
            // instead of hitting the read timeout. Whatever the worker sends
            // before (the 400 error response) is discarded.
            assert!(stream.read_to_end(&mut buffer).is_ok());
        }
    });
}
