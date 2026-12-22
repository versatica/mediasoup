use futures_lite::future;
use hash_hasher::HashedSet;
use mediasoup::prelude::*;
use mediasoup::router::NewTransport;
use parking_lot::Mutex;
use portpicker::pick_unused_port;
use std::env;
use std::io::{Read, Write};
use std::net::{IpAddr, Ipv4Addr, TcpStream};
use std::num::{NonZeroU32, NonZeroU8};
use std::sync::Arc;
use std::time::Duration;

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
            parameters: RtpCodecParametersParameters::from([
                ("useinbandfec", 1_u32.into()),
                ("foo", "bar".into()),
            ]),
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

async fn create_worker_and_router() -> (Worker, Router) {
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

fn udp_listen_info() -> TransportListenInfo {
    TransportListenInfo {
        protocol: TransportProtocol::Udp,
        ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
        announced_address: None,
        expose_internal_ip: None,
        port: None,
        port_range: Some(2000..=3000),
        flags: None,
        send_buffer_size: None,
        recv_buffer_size: None,
        tcp_validation_timeout_ms: None,
    }
}

#[test]
fn create_webrtc_transport_succeeds() {
    init();

    future::block_on(async move {
        #[derive(Debug, PartialEq)]
        struct CustomAppData {
            foo: &'static str,
        }

        let (_worker, router) = create_worker_and_router().await;
        let new_transport_ids = Arc::new(Mutex::new(Vec::<TransportId>::new()));

        let _handler = router.on_new_transport({
            let new_transport_ids = Arc::clone(&new_transport_ids);

            move |new_transport| {
                if let NewTransport::WebRtc(transport) = new_transport {
                    new_transport_ids.lock().push(transport.id());
                }
            }
        });

        let webrtc_transport = router
            .create_webrtc_transport({
                let listen_infos = WebRtcTransportListenInfos::new(TransportListenInfo {
                    protocol: TransportProtocol::Udp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: Some("9.9.9.1".to_string()),
                    // `expose_internal_ip` will generate an extra ICE candidate with `ip` value.
                    expose_internal_ip: Some(true),
                    port: None,
                    port_range: Some(2000..=3000),
                    flags: None,
                    send_buffer_size: None,
                    recv_buffer_size: None,
                    tcp_validation_timeout_ms: None,
                })
                .insert(TransportListenInfo {
                    protocol: TransportProtocol::Tcp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: Some("9.9.9.1".to_string()),
                    expose_internal_ip: None,
                    port: None,
                    port_range: Some(2000..=3000),
                    flags: None,
                    send_buffer_size: None,
                    recv_buffer_size: None,
                    tcp_validation_timeout_ms: None,
                })
                .insert(TransportListenInfo {
                    protocol: TransportProtocol::Udp,
                    ip: IpAddr::V4(Ipv4Addr::UNSPECIFIED),
                    announced_address: Some("foo1.bar.org".to_string()),
                    expose_internal_ip: None,
                    port: None,
                    port_range: Some(2000..=3000),
                    flags: None,
                    send_buffer_size: None,
                    recv_buffer_size: None,
                    tcp_validation_timeout_ms: None,
                })
                .insert(TransportListenInfo {
                    protocol: TransportProtocol::Tcp,
                    ip: IpAddr::V4(Ipv4Addr::UNSPECIFIED),
                    announced_address: Some("foo2.bar.org".to_string()),
                    expose_internal_ip: None,
                    port: None,
                    port_range: Some(2000..=3000),
                    flags: None,
                    send_buffer_size: None,
                    recv_buffer_size: None,
                    tcp_validation_timeout_ms: None,
                })
                .insert(TransportListenInfo {
                    protocol: TransportProtocol::Udp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: None,
                    expose_internal_ip: None,
                    port: None,
                    port_range: Some(2000..=3000),
                    flags: None,
                    send_buffer_size: None,
                    recv_buffer_size: None,
                    tcp_validation_timeout_ms: None,
                })
                .insert(TransportListenInfo {
                    protocol: TransportProtocol::Tcp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: None,
                    expose_internal_ip: None,
                    port: None,
                    port_range: Some(2000..=3000),
                    flags: None,
                    send_buffer_size: None,
                    recv_buffer_size: None,
                    tcp_validation_timeout_ms: None,
                });
                let mut webrtc_transport_options = WebRtcTransportOptions::new(listen_infos);

                webrtc_transport_options.enable_tcp = true;
                webrtc_transport_options.prefer_udp = true;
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

        let router_dump = router.dump().await.expect("Failed to dump router");

        assert_eq!(router_dump.transport_ids, {
            let mut set = HashedSet::default();
            set.insert(webrtc_transport.id());
            set
        });

        assert_eq!(*new_transport_ids.lock(), vec![webrtc_transport.id()]);
        assert!(!webrtc_transport.closed());
        assert_eq!(
            webrtc_transport.app_data().downcast_ref::<CustomAppData>(),
            Some(&CustomAppData { foo: "bar" }),
        );
        assert_eq!(webrtc_transport.ice_role(), IceRole::Controlled);
        assert!(webrtc_transport.ice_parameters().ice_lite);

        {
            let sctp_parameters = webrtc_transport
                .sctp_parameters()
                .expect("WebRTC transport has no SCTP parameters");

            assert_eq!(sctp_parameters.port, 5000);
            assert_eq!(sctp_parameters.max_send_message_size, 1000001);
            assert_eq!(sctp_parameters.max_receive_message_size, 1000002);
            assert_eq!(sctp_parameters.send_buffer_size, 2000001);
            assert_eq!(sctp_parameters.per_stream_send_queue_limit, 2000002);
            assert_eq!(sctp_parameters.max_receiver_window_buffer_size, 2000003);
            assert!(sctp_parameters.is_data_channel);
        }

        let ice_candidates = webrtc_transport.ice_candidates();

        assert_eq!(ice_candidates.len(), 7);
        assert_eq!(ice_candidates[0].address, "9.9.9.1");
        assert_eq!(ice_candidates[0].protocol, TransportProtocol::Udp);
        assert_eq!(ice_candidates[0].r#type, IceCandidateType::Host);
        assert_eq!(ice_candidates[0].tcp_type, None);
        assert_eq!(ice_candidates[1].address, "127.0.0.1");
        assert_eq!(ice_candidates[1].protocol, TransportProtocol::Udp);
        assert_eq!(ice_candidates[1].r#type, IceCandidateType::Host);
        assert_eq!(ice_candidates[1].tcp_type, None);
        assert_eq!(ice_candidates[2].address, "9.9.9.1");
        assert_eq!(ice_candidates[2].protocol, TransportProtocol::Tcp);
        assert_eq!(ice_candidates[2].r#type, IceCandidateType::Host);
        assert_eq!(
            ice_candidates[2].tcp_type,
            Some(IceCandidateTcpType::Passive)
        );
        assert_eq!(ice_candidates[3].address, "foo1.bar.org");
        assert_eq!(ice_candidates[3].protocol, TransportProtocol::Udp);
        assert_eq!(ice_candidates[3].r#type, IceCandidateType::Host);
        assert_eq!(ice_candidates[3].tcp_type, None);
        assert_eq!(ice_candidates[4].address, "foo2.bar.org");
        assert_eq!(ice_candidates[4].protocol, TransportProtocol::Tcp);
        assert_eq!(ice_candidates[4].r#type, IceCandidateType::Host);
        assert_eq!(
            ice_candidates[4].tcp_type,
            Some(IceCandidateTcpType::Passive)
        );
        assert_eq!(ice_candidates[5].address, "127.0.0.1");
        assert_eq!(ice_candidates[5].protocol, TransportProtocol::Udp);
        assert_eq!(ice_candidates[5].r#type, IceCandidateType::Host);
        assert_eq!(ice_candidates[5].tcp_type, None);
        assert_eq!(ice_candidates[6].address, "127.0.0.1");
        assert_eq!(ice_candidates[6].protocol, TransportProtocol::Tcp);
        assert_eq!(ice_candidates[6].r#type, IceCandidateType::Host);
        assert_eq!(
            ice_candidates[6].tcp_type,
            Some(IceCandidateTcpType::Passive)
        );
        assert!(ice_candidates[0].priority > ice_candidates[1].priority);
        assert!(ice_candidates[1].priority > ice_candidates[2].priority);
        assert!(ice_candidates[2].priority > ice_candidates[3].priority);
        assert!(ice_candidates[3].priority > ice_candidates[4].priority);
        assert!(ice_candidates[4].priority > ice_candidates[5].priority);
        assert!(ice_candidates[5].priority > ice_candidates[6].priority);

        assert_eq!(webrtc_transport.ice_state(), IceState::New);
        assert_eq!(webrtc_transport.ice_selected_tuple(), None);
        assert_eq!(
            webrtc_transport.dtls_parameters().role,
            Some(DtlsRole::Auto)
        );
        assert_eq!(webrtc_transport.dtls_state(), DtlsState::New);
        assert_eq!(webrtc_transport.dtls_remote_cert(), None);
        assert_eq!(webrtc_transport.sctp_state(), Some(SctpState::New));
        assert_eq!(webrtc_transport.sctp_negotiated_capabilities(), None);

        let dump = webrtc_transport
            .dump()
            .await
            .expect("Failed to dump WebRTC transport");

        assert_eq!(dump.id, webrtc_transport.id());
        assert_eq!(dump.producer_ids, vec![]);
        assert_eq!(dump.consumer_ids, vec![]);
        assert_eq!(dump.ice_role, webrtc_transport.ice_role());
        assert_eq!(dump.ice_parameters, webrtc_transport.ice_parameters());
        assert_eq!(&dump.ice_candidates, webrtc_transport.ice_candidates());
        assert_eq!(dump.ice_state, webrtc_transport.ice_state());
        assert_eq!(
            dump.ice_selected_tuple,
            webrtc_transport.ice_selected_tuple()
        );
        assert_eq!(dump.dtls_parameters, webrtc_transport.dtls_parameters());
        assert_eq!(dump.dtls_state, webrtc_transport.dtls_state());
        assert_eq!(dump.sctp_parameters, webrtc_transport.sctp_parameters());
        assert_eq!(dump.sctp_state, webrtc_transport.sctp_state());
        assert_eq!(
            dump.sctp_negotiated_capabilities,
            Some(SctpNegotiatedCapabilities {
                negotiated_max_outbound_streams: 0,
                negotiated_max_inbound_streams: 0,
            })
        );
    });
}

#[test]
fn create_webrtc_transport_with_fixed_port_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;
        let port = pick_unused_port().unwrap();

        let webrtc_transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(TransportListenInfo {
                    protocol: TransportProtocol::Tcp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: None,
                    expose_internal_ip: None,
                    port: Some(port),
                    port_range: None,
                    // NOTE: `udp_reuse_port` flag will be ignored since protocol is TCP.
                    flags: Some(TransportSocketFlags {
                        ipv6_only: None,
                        udp_reuse_port: Some(true),
                    }),
                    send_buffer_size: None,
                    recv_buffer_size: None,
                    tcp_validation_timeout_ms: None,
                }),
            ))
            .await
            .expect("Failed to create WebRTC transport");

        assert_eq!(webrtc_transport.ice_candidates()[0].port, port);
    });
}

#[test]
fn create_webrtc_transport_with_port_range_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;
        // NOTE: Out of the default RTC port range of the other Workers and of the range in which
        // `pick_unused_port()` looks for ports, since tests run in parallel and any of them could
        // take a port of this range otherwise.
        let port_range = 8888..=8889;

        let webrtc_transport1 = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(TransportListenInfo {
                    port_range: Some(port_range.clone()),
                    ..udp_listen_info()
                }),
            ))
            .await
            .expect("Failed to create WebRTC transport");

        let ice_candidate1 = &webrtc_transport1.ice_candidates()[0];

        assert_eq!(ice_candidate1.address, "127.0.0.1");
        assert!(port_range.contains(&ice_candidate1.port));
        assert_eq!(ice_candidate1.protocol, TransportProtocol::Udp);

        let webrtc_transport2 = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(TransportListenInfo {
                    port_range: Some(port_range.clone()),
                    ..udp_listen_info()
                }),
            ))
            .await
            .expect("Failed to create WebRTC transport");

        let ice_candidate2 = &webrtc_transport2.ice_candidates()[0];

        assert_eq!(ice_candidate2.address, "127.0.0.1");
        assert!(port_range.contains(&ice_candidate2.port));
        assert_eq!(ice_candidate2.protocol, TransportProtocol::Udp);

        // No more available ports so it must fail.
        assert!(router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(TransportListenInfo {
                    port_range: Some(port_range.clone()),
                    ..udp_listen_info()
                }),
            ))
            .await
            .is_err());
    });
}

#[test]
fn create_webrtc_transport_with_wrong_arguments_fails() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        #[allow(clippy::reversed_empty_ranges)]
        let port_range = 4000..=3000;

        assert!(matches!(
            router
                .create_webrtc_transport(WebRtcTransportOptions::new(
                    WebRtcTransportListenInfos::new(TransportListenInfo {
                        port_range: Some(port_range),
                        ..udp_listen_info()
                    }),
                ))
                .await,
            Err(RequestError::TypeError { .. })
        ));
    });
}

#[test]
fn create_webrtc_transport_with_non_bindable_ip_fails() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        assert!(router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(TransportListenInfo {
                    ip: IpAddr::V4(Ipv4Addr::new(8, 8, 8, 8)),
                    ..udp_listen_info()
                }),
            ))
            .await
            .is_err());
    });
}

#[test]
fn get_stats_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let webrtc_transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(TransportListenInfo {
                    announced_address: Some("9.9.9.1".to_string()),
                    ..udp_listen_info()
                }),
            ))
            .await
            .expect("Failed to create WebRTC transport");

        let stats = webrtc_transport
            .get_stats()
            .await
            .expect("Failed to get stats on WebRTC transport");

        let [Stats::Transport(transport_stats), Stats::Certificate(certificate_stats)] =
            stats.as_slice()
        else {
            panic!("Unexpected stats: {stats:?}");
        };

        let fingerprint_algorithm = certificate_stats.fingerprint_algorithm;
        let fingerprint = webrtc_transport
            .dtls_parameters()
            .fingerprints
            .into_iter()
            .find(|dtls_fingerprint| dtls_fingerprint.algorithm == fingerprint_algorithm)
            .expect("No DTLS fingerprint with the certificate fingerprint algorithm")
            .value;

        assert_eq!(
            transport_stats,
            &TransportStats {
                id: format!("transport-{}", webrtc_transport.id()),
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
                ice_role: Some(IceRole::Controlled),
                ice_local_username_fragment: Some(
                    webrtc_transport.ice_parameters().username_fragment
                ),
                ice_state: Some(IceState::New),
                selected_tuple_id: None,
                selected_tuple_changes: Some(0),
                dtls_state: Some(DtlsState::New),
                dtls_role: Some(TransportStatsDtlsRole::Unknown),
                tls_version: None,
                dtls_cipher: None,
                tls_group: None,
                local_certificate_id: Some(format!("certificate-{fingerprint}")),
                remote_certificate_id: None,
                srtp_cipher: None,
                sctp_state: None,
            }
        );
        assert_eq!(
            certificate_stats,
            &CertificateStats {
                id: format!("certificate-{fingerprint}"),
                timestamp: certificate_stats.timestamp,
                fingerprint,
                fingerprint_algorithm,
                base64_certificate: certificate_stats.base64_certificate.clone(),
            }
        );
    });
}

#[test]
fn connect_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let webrtc_transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(TransportListenInfo {
                    announced_address: Some("9.9.9.1".to_string()),
                    ..udp_listen_info()
                }),
            ))
            .await
            .expect("Failed to create WebRTC transport");

        let dtls_remote_parameters = DtlsParameters {
            fingerprints: vec![DtlsFingerprint {
                algorithm: DtlsFingerprintAlgorithm::Sha256,
                value: "82:5A:68:3D:36:C3:0A:DE:AF:E7:32:43:D2:88:83:57:AC:2D:65:E5:80:C4:B6:FB:AF:1A:A0:21:9F:6D:0C:AD".to_string(),
            }],
            role: Some(DtlsRole::Client),
        };

        webrtc_transport
            .connect(WebRtcTransportRemoteParameters {
                dtls_parameters: dtls_remote_parameters.clone(),
            })
            .await
            .expect("Failed to connect WebRTC transport");

        // Must fail if connected.
        assert!(webrtc_transport
            .connect(WebRtcTransportRemoteParameters {
                dtls_parameters: dtls_remote_parameters,
            })
            .await
            .is_err());

        assert_eq!(
            webrtc_transport.dtls_parameters().role,
            Some(DtlsRole::Server)
        );
    });
}

#[test]
fn connect_with_wrong_arguments_fails() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let webrtc_transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(TransportListenInfo {
                    announced_address: Some("9.9.9.1".to_string()),
                    ..udp_listen_info()
                }),
            ))
            .await
            .expect("Failed to create WebRTC transport");

        let dtls_remote_parameters = DtlsParameters {
            fingerprints: vec![],
            role: Some(DtlsRole::Client),
        };

        assert!(matches!(
            webrtc_transport
                .connect(WebRtcTransportRemoteParameters {
                    dtls_parameters: dtls_remote_parameters.clone(),
                })
                .await,
            Err(RequestError::TypeError { .. })
        ));

        assert!(matches!(
            webrtc_transport
                .connect(WebRtcTransportRemoteParameters {
                    dtls_parameters: dtls_remote_parameters,
                })
                .await,
            Err(RequestError::TypeError { .. })
        ));

        assert_eq!(
            webrtc_transport.dtls_parameters().role,
            Some(DtlsRole::Auto)
        );
    });
}

#[test]
fn set_max_incoming_bitrate_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let webrtc_transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(TransportListenInfo {
                    announced_address: Some("9.9.9.1".to_string()),
                    ..udp_listen_info()
                }),
            ))
            .await
            .expect("Failed to create WebRTC transport");

        webrtc_transport
            .set_max_incoming_bitrate(1000000)
            .await
            .expect("Failed to set max incoming bitrate");

        // Remove limit.
        webrtc_transport
            .set_max_incoming_bitrate(0)
            .await
            .expect("Failed to remove max incoming bitrate limit");
    });
}

#[test]
fn set_max_outgoing_bitrate_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let webrtc_transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(udp_listen_info()),
            ))
            .await
            .expect("Failed to create WebRTC transport");

        webrtc_transport
            .set_max_outgoing_bitrate(2000000)
            .await
            .expect("Failed to set max outgoing bitrate");

        // Remove limit.
        webrtc_transport
            .set_max_outgoing_bitrate(0)
            .await
            .expect("Failed to remove max outgoing bitrate limit");
    });
}

#[test]
fn set_min_outgoing_bitrate_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let webrtc_transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(udp_listen_info()),
            ))
            .await
            .expect("Failed to create WebRTC transport");

        webrtc_transport
            .set_min_outgoing_bitrate(100000)
            .await
            .expect("Failed to set min outgoing bitrate");

        // Remove limit.
        webrtc_transport
            .set_min_outgoing_bitrate(0)
            .await
            .expect("Failed to remove min outgoing bitrate limit");
    });
}

#[test]
fn enable_bwe_false_removes_bwe_stuff_from_rtp_parameters() {
    init();

    future::block_on(async move {
        let (worker, _router) = create_worker_and_router().await;

        let router = worker
            .create_router(RouterOptions::new(vec![RouterRtpCodecCapability::Video {
                mime_type: MimeTypeVideo::Vp8,
                preferred_payload_type: None,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::default(),
                rtcp_feedback: vec![],
            }]))
            .await
            .expect("Failed to create router");

        let webrtc_transport = router
            .create_webrtc_transport({
                let mut webrtc_transport_options =
                    WebRtcTransportOptions::new(WebRtcTransportListenInfos::new(udp_listen_info()));

                webrtc_transport_options.enable_bwe = false;

                webrtc_transport_options
            })
            .await
            .expect("Failed to create WebRTC transport");

        let producer = webrtc_transport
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

        // Consume with the full Router RTP capabilities, which do include the BWE header
        // extensions and RTCP feedback.
        let consumer = webrtc_transport
            .consume(ConsumerOptions::new(
                producer.id(),
                router.rtp_capabilities(),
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
fn restart_ice_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let webrtc_transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(udp_listen_info()),
            ))
            .await
            .expect("Failed to create WebRTC transport");

        let previous_ice_username_fragment = webrtc_transport.ice_parameters().username_fragment;
        let previous_ice_password = webrtc_transport.ice_parameters().password;

        let ice_parameters = webrtc_transport
            .restart_ice()
            .await
            .expect("Failed to restart ICE");

        assert!(ice_parameters.ice_lite);
        assert_ne!(
            webrtc_transport.ice_parameters().username_fragment,
            previous_ice_username_fragment
        );
        assert_ne!(
            webrtc_transport.ice_parameters().password,
            previous_ice_password
        );
    });
}

#[test]
fn enable_trace_event_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let webrtc_transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(udp_listen_info()),
            ))
            .await
            .expect("Failed to create WebRTC transport");

        webrtc_transport
            .enable_trace_event(vec![TransportTraceEventType::Probation])
            .await
            .expect("Failed to enable trace event");

        assert_eq!(
            webrtc_transport
                .dump()
                .await
                .expect("Failed to dump WebRTC transport")
                .trace_event_types,
            vec![TransportTraceEventType::Probation]
        );

        webrtc_transport
            .enable_trace_event(vec![])
            .await
            .expect("Failed to enable trace event");

        assert_eq!(
            webrtc_transport
                .dump()
                .await
                .expect("Failed to dump WebRTC transport")
                .trace_event_types,
            vec![]
        );

        webrtc_transport
            .enable_trace_event(vec![
                TransportTraceEventType::Probation,
                TransportTraceEventType::Bwe,
            ])
            .await
            .expect("Failed to enable trace event");

        assert_eq!(
            webrtc_transport
                .dump()
                .await
                .expect("Failed to dump WebRTC transport")
                .trace_event_types,
            vec![
                TransportTraceEventType::Probation,
                TransportTraceEventType::Bwe
            ]
        );

        webrtc_transport
            .enable_trace_event(vec![])
            .await
            .expect("Failed to enable trace event");

        assert_eq!(
            webrtc_transport
                .dump()
                .await
                .expect("Failed to dump WebRTC transport")
                .trace_event_types,
            vec![]
        );
    });
}

#[test]
fn weak() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let webrtc_transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(udp_listen_info()),
            ))
            .await
            .expect("Failed to create WebRTC transport");

        let weak_webrtc_transport = webrtc_transport.downgrade();

        assert!(weak_webrtc_transport.upgrade().is_some());

        drop(webrtc_transport);

        assert!(weak_webrtc_transport.upgrade().is_none());
    });
}

#[test]
fn drop_closes_webrtc_transport() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let webrtc_transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(udp_listen_info()),
            ))
            .await
            .expect("Failed to create WebRTC transport");

        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _handler = webrtc_transport.on_close(Box::new(move || {
            let _ = close_tx.send(());
        }));

        drop(webrtc_transport);

        close_rx.await.expect("Failed to receive close event");

        let router_dump = router.dump().await.expect("Failed to dump router");

        assert_eq!(router_dump.transport_ids, HashedSet::default());
    });
}

#[test]
fn webrtc_transport_closes_tcp_connections_that_do_not_become_an_ice_tuple() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;
        let port = pick_unused_port().unwrap();

        let _webrtc_transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new(
                WebRtcTransportListenInfos::new(TransportListenInfo {
                    protocol: TransportProtocol::Tcp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: None,
                    expose_internal_ip: None,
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

        // RFC 4571 framed STUN Binding request with USERNAME "foo:bar", which does not match the
        // WebRtcTransport. It has no FINGERPRINT attribute, so the WebRtcTransport replies with a
        // 400 error response.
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

        // The worker closes the three connections gracefully, so reading eventually returns 0
        // bytes. Whatever the worker sends before closing is discarded.
        for mut stream in streams {
            let mut buffer = [0_u8; 1024];

            loop {
                match stream.read(&mut buffer) {
                    Ok(0) => break,
                    Ok(_) => {}
                    Err(error) => panic!("Failed to read from TCP connection: {error}"),
                }
            }
        }
    });
}
