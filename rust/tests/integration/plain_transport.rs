use futures_lite::future;
use hash_hasher::HashedSet;
use mediasoup::prelude::*;
use mediasoup::router::NewTransport;
use parking_lot::Mutex;
use portpicker::pick_unused_port;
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
            // Will be ignored.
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
        port_range: None,
        flags: None,
        send_buffer_size: None,
        recv_buffer_size: None,
        tcp_validation_timeout_ms: None,
    }
}

#[test]
fn create_plain_transport_succeeds() {
    init();

    future::block_on(async move {
        #[derive(Debug, PartialEq)]
        struct CustomAppData {
            foo: &'static str,
        }

        let (_worker, router) = create_worker_and_router().await;

        let plain_transport = router
            .create_plain_transport(PlainTransportOptions::new(TransportListenInfo {
                port_range: Some(2000..=3000),
                ..udp_listen_info()
            }))
            .await
            .expect("Failed to create Plain transport");

        let router_dump = router.dump().await.expect("Failed to dump router");

        assert_eq!(router_dump.transport_ids, {
            let mut set = HashedSet::default();
            set.insert(plain_transport.id());
            set
        });

        let new_transport_ids = Arc::new(Mutex::new(Vec::<TransportId>::new()));

        let _handler = router.on_new_transport({
            let new_transport_ids = Arc::clone(&new_transport_ids);

            move |new_transport| {
                if let NewTransport::Plain(transport) = new_transport {
                    new_transport_ids.lock().push(transport.id());
                }
            }
        });

        // Create a separate transport here.
        let plain_transport2 = router
            .create_plain_transport({
                let mut plain_transport_options = PlainTransportOptions::new(TransportListenInfo {
                    announced_address: Some("9.9.9.1".to_string()),
                    port_range: Some(2000..=3000),
                    ..udp_listen_info()
                });

                plain_transport_options.enable_sctp = true;
                plain_transport_options.app_data = AppData::new(CustomAppData { foo: "bar" });

                plain_transport_options
            })
            .await
            .expect("Failed to create Plain transport");

        assert_eq!(*new_transport_ids.lock(), vec![plain_transport2.id()]);
        assert!(!plain_transport2.closed());
        assert_eq!(
            plain_transport2.app_data().downcast_ref::<CustomAppData>(),
            Some(&CustomAppData { foo: "bar" }),
        );
        assert_eq!(plain_transport2.tuple().local_address(), "9.9.9.1");
        assert_eq!(plain_transport2.tuple().protocol(), TransportProtocol::Udp);
        assert_eq!(plain_transport2.rtcp_tuple(), None);

        {
            let sctp_parameters = plain_transport2
                .sctp_parameters()
                .expect("Plain transport has no SCTP parameters");

            assert_eq!(sctp_parameters.port, 5000);
            assert_eq!(sctp_parameters.max_send_message_size, 262144);
            assert_eq!(sctp_parameters.max_receive_message_size, 262144);
            assert_eq!(sctp_parameters.send_buffer_size, 2000000);
            assert_eq!(sctp_parameters.per_stream_send_queue_limit, 2000000);
            assert_eq!(sctp_parameters.max_receiver_window_buffer_size, 5242880);
            assert!(!sctp_parameters.is_data_channel);
        }

        assert_eq!(plain_transport2.sctp_state(), Some(SctpState::New));
        assert_eq!(plain_transport2.sctp_negotiated_capabilities(), None);
        assert_eq!(plain_transport2.srtp_parameters(), None);

        let dump1 = plain_transport2
            .dump()
            .await
            .expect("Failed to dump Plain transport");

        assert_eq!(dump1.id, plain_transport2.id());
        assert_eq!(dump1.producer_ids, vec![]);
        assert_eq!(dump1.consumer_ids, vec![]);
        assert_eq!(dump1.tuple, plain_transport2.tuple());
        assert_eq!(dump1.rtcp_tuple, plain_transport2.rtcp_tuple());
        assert_eq!(dump1.sctp_parameters, plain_transport2.sctp_parameters());
        assert_eq!(dump1.sctp_state, Some(SctpState::New));

        drop(plain_transport2);

        let _another_transport = router
            .create_plain_transport(PlainTransportOptions::new(udp_listen_info()))
            .await
            .expect("Failed to create Plain transport");

        let rtp_port = pick_unused_port().unwrap();
        let rtcp_port = pick_unused_port().unwrap();

        let transport2 = router
            .create_plain_transport({
                let mut plain_transport_options = PlainTransportOptions::new(TransportListenInfo {
                    port: Some(rtp_port),
                    ..udp_listen_info()
                });

                plain_transport_options.rtcp_listen_info = Some(TransportListenInfo {
                    port: Some(rtcp_port),
                    ..udp_listen_info()
                });

                plain_transport_options
            })
            .await
            .expect("Failed to create Plain transport");

        assert!(!transport2.closed());
        assert!(transport2.app_data().downcast_ref::<()>().is_some());
        assert_eq!(transport2.tuple().local_address(), "127.0.0.1");
        assert_eq!(transport2.tuple().local_port(), rtp_port);
        assert_eq!(transport2.tuple().protocol(), TransportProtocol::Udp);

        {
            let rtcp_tuple = transport2
                .rtcp_tuple()
                .expect("Plain transport has no RTCP tuple");

            assert_eq!(rtcp_tuple.local_address(), "127.0.0.1");
            assert_eq!(rtcp_tuple.local_port(), rtcp_port);
            assert_eq!(rtcp_tuple.protocol(), TransportProtocol::Udp);
        }

        assert_eq!(transport2.sctp_parameters(), None);
        assert_eq!(transport2.sctp_state(), None);
        assert_eq!(transport2.sctp_negotiated_capabilities(), None);

        let dump2 = transport2
            .dump()
            .await
            .expect("Failed to dump Plain transport");

        assert_eq!(dump2.id, transport2.id());
        assert_eq!(dump2.tuple, transport2.tuple());
        assert_eq!(dump2.rtcp_tuple, transport2.rtcp_tuple());
        assert_eq!(dump2.sctp_state, None);
    });
}

#[test]
fn create_plain_transport_with_wrong_arguments_fails() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        #[allow(clippy::reversed_empty_ranges)]
        let port_range = 4000..=3000;

        assert!(matches!(
            router
                .create_plain_transport(PlainTransportOptions::new(TransportListenInfo {
                    port_range: Some(port_range),
                    ..udp_listen_info()
                }))
                .await,
            Err(RequestError::TypeError { .. })
        ));

        assert!(matches!(
            router
                .create_plain_transport(PlainTransportOptions::new(TransportListenInfo {
                    protocol: TransportProtocol::Tcp,
                    ..udp_listen_info()
                }))
                .await,
            Err(RequestError::TypeError { .. })
        ));

        // SCTP receiver window buffer size below the minimum (65536).
        assert!(matches!(
            router
                .create_plain_transport({
                    let mut plain_transport_options = PlainTransportOptions::new(udp_listen_info());

                    plain_transport_options.enable_sctp = true;
                    plain_transport_options.sctp_max_receiver_window_buffer_size = 65535;

                    plain_transport_options
                })
                .await,
            Err(RequestError::TypeError { .. })
        ));

        // SCTP send buffer size of zero.
        assert!(matches!(
            router
                .create_plain_transport({
                    let mut plain_transport_options = PlainTransportOptions::new(udp_listen_info());

                    plain_transport_options.enable_sctp = true;
                    plain_transport_options.sctp_send_buffer_size = 0;

                    plain_transport_options
                })
                .await,
            Err(RequestError::TypeError { .. })
        ));

        // SCTP per stream send queue limit of zero.
        assert!(matches!(
            router
                .create_plain_transport({
                    let mut plain_transport_options = PlainTransportOptions::new(udp_listen_info());

                    plain_transport_options.enable_sctp = true;
                    plain_transport_options.sctp_per_stream_send_queue_limit = 0;

                    plain_transport_options
                })
                .await,
            Err(RequestError::TypeError { .. })
        ));

        // SCTP default stream buffered amount low threshold not lower than the SCTP per stream
        // send queue limit.
        assert!(matches!(
            router
                .create_plain_transport({
                    let mut plain_transport_options = PlainTransportOptions::new(udp_listen_info());

                    plain_transport_options.enable_sctp = true;
                    plain_transport_options.sctp_per_stream_send_queue_limit = 100000;
                    plain_transport_options.sctp_default_stream_buffered_amount_low_threshold =
                        100000;

                    plain_transport_options
                })
                .await,
            Err(RequestError::TypeError { .. })
        ));
    });
}

#[test]
fn create_plain_transport_raises_sctp_max_receiver_window_buffer_size_if_too_low() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;
        let max_receive_message_size: u32 = 131072;

        // A message larger than the receiver window buffer could never be reassembled, so the
        // given `sctp_max_receiver_window_buffer_size` must be raised.
        let plain_transport = router
            .create_plain_transport({
                let mut plain_transport_options = PlainTransportOptions::new(udp_listen_info());

                plain_transport_options.enable_sctp = true;
                plain_transport_options.max_receive_message_size = max_receive_message_size;
                plain_transport_options.sctp_max_receiver_window_buffer_size = 65536;

                plain_transport_options
            })
            .await
            .expect("Failed to create Plain transport");

        let sctp_parameters = plain_transport
            .sctp_parameters()
            .expect("Plain transport has no SCTP parameters");

        assert_eq!(
            sctp_parameters.max_receive_message_size,
            max_receive_message_size
        );
        // Raised above the largest message that can be received.
        // The exact value is asserted in the worker SCTP association tests.
        assert!(sctp_parameters.max_receiver_window_buffer_size > max_receive_message_size);
        assert!(
            f64::from(sctp_parameters.max_receiver_window_buffer_size)
                < f64::from(max_receive_message_size) * 1.5
        );
    });
}

#[test]
fn create_plain_transport_with_enable_srtp_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        // Use default `crypto_suite`: `AesCm128HmacSha180`.
        let plain_transport = router
            .create_plain_transport({
                let mut plain_transport_options = PlainTransportOptions::new(udp_listen_info());

                plain_transport_options.enable_srtp = true;

                plain_transport_options
            })
            .await
            .expect("Failed to create Plain transport");

        {
            let srtp_parameters = plain_transport
                .srtp_parameters()
                .expect("Plain transport has no SRTP parameters");

            assert_eq!(
                srtp_parameters.crypto_suite,
                SrtpCryptoSuite::AesCm128HmacSha180
            );
            assert_eq!(srtp_parameters.key_base64.len(), 40);
        }

        // Missing `srtp_parameters`.
        assert!(matches!(
            plain_transport
                .connect(PlainTransportRemoteParameters {
                    ip: Some(IpAddr::V4(Ipv4Addr::new(127, 0, 0, 2))),
                    port: Some(9999),
                    rtcp_port: None,
                    srtp_parameters: None,
                })
                .await,
            Err(RequestError::TypeError { .. })
        ));

        // Valid `srtp_parameters`. And let's update the crypto suite.
        plain_transport
            .connect(PlainTransportRemoteParameters {
                ip: Some(IpAddr::V4(Ipv4Addr::new(127, 0, 0, 2))),
                port: Some(9999),
                rtcp_port: None,
                srtp_parameters: Some(SrtpParameters {
                    crypto_suite: SrtpCryptoSuite::AeadAes256Gcm,
                    key_base64: "YTdjcDBvY2JoMGY5YXNlNDc0eDJsdGgwaWRvNnJsamRrdG16aWVpZHphdHo="
                        .to_string(),
                }),
            })
            .await
            .expect("Failed to connect Plain transport");

        {
            let srtp_parameters = plain_transport
                .srtp_parameters()
                .expect("Plain transport has no SRTP parameters");

            assert_eq!(srtp_parameters.crypto_suite, SrtpCryptoSuite::AeadAes256Gcm);
            assert_eq!(srtp_parameters.key_base64.len(), 60);
        }
    });
}

#[test]
fn connect_with_srtp_parameters_and_comedia_enabled_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        // In comedia mode the remote endpoint is not known until the first packet is received,
        // so the worker's connect response carries no tuple. `connect()` (called with just
        // `srtp_parameters`, as documented for comedia + SRTP) must still succeed.
        let plain_transport = router
            .create_plain_transport({
                let mut plain_transport_options = PlainTransportOptions::new(udp_listen_info());

                plain_transport_options.enable_srtp = true;
                plain_transport_options.comedia = true;

                plain_transport_options
            })
            .await
            .expect("Failed to create Plain transport");

        // Default `crypto_suite`: `AesCm128HmacSha180`.
        {
            let srtp_parameters = plain_transport
                .srtp_parameters()
                .expect("Plain transport has no SRTP parameters");

            assert_eq!(
                srtp_parameters.crypto_suite,
                SrtpCryptoSuite::AesCm128HmacSha180
            );
            assert_eq!(srtp_parameters.key_base64.len(), 40);
        }

        // The tuple only carries local information until comedia latches a remote.
        assert_eq!(plain_transport.tuple().local_address(), "127.0.0.1");
        assert_eq!(plain_transport.tuple().protocol(), TransportProtocol::Udp);
        assert_eq!(plain_transport.tuple().remote_ip(), None);

        // Valid `srtp_parameters`. And no need for `ip` and `port` since comedia is enabled.
        plain_transport
            .connect(PlainTransportRemoteParameters {
                ip: None,
                port: None,
                rtcp_port: None,
                srtp_parameters: Some(SrtpParameters {
                    crypto_suite: SrtpCryptoSuite::AeadAes256Gcm,
                    key_base64: "YTdjcDBvY2JoMGY5YXNlNDc0eDJsdGgwaWRvNnJsamRrdG16aWVpZHphdHo="
                        .to_string(),
                }),
            })
            .await
            .expect("Failed to connect Plain transport");

        // The remote SRTP crypto suite has been applied.
        {
            let srtp_parameters = plain_transport
                .srtp_parameters()
                .expect("Plain transport has no SRTP parameters");

            assert_eq!(srtp_parameters.crypto_suite, SrtpCryptoSuite::AeadAes256Gcm);
            assert_eq!(srtp_parameters.key_base64.len(), 60);
        }

        // The tuple is still local only. Comedia will latch the remote later.
        assert_eq!(plain_transport.tuple().remote_ip(), None);
    });
}

#[test]
fn create_plain_transport_with_non_bindable_ip_fails() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        assert!(router
            .create_plain_transport(PlainTransportOptions::new(TransportListenInfo {
                ip: IpAddr::V4(Ipv4Addr::new(8, 8, 8, 8)),
                ..udp_listen_info()
            }))
            .await
            .is_err());
    });
}

#[cfg(not(windows))]
#[test]
fn two_transports_binding_to_the_same_ip_port_with_udp_reuse_port_flag_succeed() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;
        let multicast_ip = IpAddr::V4(Ipv4Addr::new(224, 0, 0, 1));
        let port = pick_unused_port().unwrap();

        let _plain_transport1 = router
            .create_plain_transport(PlainTransportOptions::new(TransportListenInfo {
                ip: multicast_ip,
                port: Some(port),
                // NOTE: `ipv6_only` flag will be ignored since `ip` is IPv4.
                flags: Some(TransportSocketFlags {
                    ipv6_only: Some(true),
                    udp_reuse_port: Some(true),
                }),
                ..udp_listen_info()
            }))
            .await
            .expect("Failed to create first Plain transport");

        let _plain_transport2 = router
            .create_plain_transport(PlainTransportOptions::new(TransportListenInfo {
                ip: multicast_ip,
                port: Some(port),
                flags: Some(TransportSocketFlags {
                    ipv6_only: None,
                    udp_reuse_port: Some(true),
                }),
                ..udp_listen_info()
            }))
            .await
            .expect("Failed to create second Plain transport");
    });
}

#[cfg(not(windows))]
#[test]
fn two_transports_binding_to_the_same_ip_port_without_udp_reuse_port_flag_fail() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;
        let multicast_ip = IpAddr::V4(Ipv4Addr::new(224, 0, 0, 1));
        let port = pick_unused_port().unwrap();

        let _plain_transport1 = router
            .create_plain_transport(PlainTransportOptions::new(TransportListenInfo {
                ip: multicast_ip,
                port: Some(port),
                flags: Some(TransportSocketFlags {
                    ipv6_only: None,
                    udp_reuse_port: Some(false),
                }),
                ..udp_listen_info()
            }))
            .await
            .expect("Failed to create first Plain transport");

        assert!(router
            .create_plain_transport(PlainTransportOptions::new(TransportListenInfo {
                ip: multicast_ip,
                port: Some(port),
                flags: Some(TransportSocketFlags {
                    ipv6_only: None,
                    udp_reuse_port: Some(false),
                }),
                ..udp_listen_info()
            }))
            .await
            .is_err());
    });
}

#[test]
fn get_stats_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let plain_transport = router
            .create_plain_transport({
                let mut plain_transport_options = PlainTransportOptions::new(udp_listen_info());

                plain_transport_options.rtcp_listen_info = Some(udp_listen_info());

                plain_transport_options
            })
            .await
            .expect("Failed to create Plain transport");

        plain_transport
            .connect(PlainTransportRemoteParameters {
                ip: Some(IpAddr::V4(Ipv4Addr::new(1, 2, 3, 4))),
                port: Some(1234),
                rtcp_port: Some(1235),
                srtp_parameters: None,
            })
            .await
            .expect("Failed to connect Plain transport");

        let stats = plain_transport
            .get_stats()
            .await
            .expect("Failed to get stats on Plain transport");

        let [Stats::Transport(transport_stats), Stats::Tuple(rtp_tuple_stats), Stats::Tuple(rtcp_tuple_stats)] =
            stats.as_slice()
        else {
            panic!("Unexpected stats: {stats:?}");
        };

        assert_eq!(
            transport_stats,
            &TransportStats {
                id: format!("transport-{}", plain_transport.id()),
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
                srtp_cipher: None,
                sctp_state: None,
            }
        );
        assert!(rtp_tuple_stats.id.starts_with("tuple-rtp-"));
        assert_eq!(
            rtp_tuple_stats,
            &TupleStats {
                id: rtp_tuple_stats.id.clone(),
                timestamp: rtp_tuple_stats.timestamp,
                transport_id: format!("transport-{}", plain_transport.id()),
                local_address: "127.0.0.1".to_string(),
                local_port: plain_transport.tuple().local_port(),
                remote_ip: IpAddr::V4(Ipv4Addr::new(1, 2, 3, 4)),
                remote_port: 1234,
                protocol: TransportProtocol::Udp,
                rtcp: Some(false),
            }
        );
        assert!(rtcp_tuple_stats.id.starts_with("tuple-rtcp-"));
        assert_eq!(
            rtcp_tuple_stats,
            &TupleStats {
                id: rtcp_tuple_stats.id.clone(),
                timestamp: rtcp_tuple_stats.timestamp,
                transport_id: format!("transport-{}", plain_transport.id()),
                local_address: "127.0.0.1".to_string(),
                local_port: plain_transport
                    .rtcp_tuple()
                    .expect("Plain transport has no RTCP tuple")
                    .local_port(),
                remote_ip: IpAddr::V4(Ipv4Addr::new(1, 2, 3, 4)),
                remote_port: 1235,
                protocol: TransportProtocol::Udp,
                rtcp: Some(true),
            }
        );
    });
}

#[test]
fn connect_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let plain_transport = router
            .create_plain_transport({
                let mut plain_transport_options = PlainTransportOptions::new(udp_listen_info());

                plain_transport_options.rtcp_listen_info = Some(udp_listen_info());

                plain_transport_options
            })
            .await
            .expect("Failed to create Plain transport");

        plain_transport
            .connect(PlainTransportRemoteParameters {
                ip: Some(IpAddr::V4(Ipv4Addr::new(1, 2, 3, 4))),
                port: Some(1234),
                rtcp_port: Some(1235),
                srtp_parameters: None,
            })
            .await
            .expect("Failed to connect Plain transport");

        // Must fail if connected.
        assert!(plain_transport
            .connect(PlainTransportRemoteParameters {
                ip: Some(IpAddr::V4(Ipv4Addr::new(1, 2, 3, 4))),
                port: Some(1234),
                rtcp_port: Some(1235),
                srtp_parameters: None,
            })
            .await
            .is_err());

        assert_eq!(
            plain_transport.tuple().remote_ip(),
            Some(IpAddr::V4(Ipv4Addr::new(1, 2, 3, 4)))
        );
        assert_eq!(plain_transport.tuple().remote_port(), Some(1234));
        assert_eq!(plain_transport.tuple().protocol(), TransportProtocol::Udp);

        {
            let rtcp_tuple = plain_transport
                .rtcp_tuple()
                .expect("Plain transport has no RTCP tuple");

            assert_eq!(
                rtcp_tuple.remote_ip(),
                Some(IpAddr::V4(Ipv4Addr::new(1, 2, 3, 4)))
            );
            assert_eq!(rtcp_tuple.remote_port(), Some(1235));
            assert_eq!(rtcp_tuple.protocol(), TransportProtocol::Udp);
        }
    });
}

#[test]
fn connect_with_wrong_arguments_fails() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let plain_transport = router
            .create_plain_transport({
                let mut plain_transport_options = PlainTransportOptions::new(udp_listen_info());

                plain_transport_options.rtcp_listen_info = Some(udp_listen_info());

                plain_transport_options
            })
            .await
            .expect("Failed to create Plain transport");

        // No SRTP enabled so passing `srtp_parameters` must fail.
        assert!(matches!(
            plain_transport
                .connect(PlainTransportRemoteParameters {
                    ip: Some(IpAddr::V4(Ipv4Addr::new(127, 0, 0, 2))),
                    port: Some(9998),
                    rtcp_port: Some(9999),
                    srtp_parameters: Some(SrtpParameters {
                        crypto_suite: SrtpCryptoSuite::AesCm128HmacSha180,
                        key_base64: "ZnQ3eWJraDg0d3ZoYzM5cXN1Y2pnaHU5NWxrZTVv".to_string(),
                    }),
                })
                .await,
            Err(RequestError::TypeError { .. })
        ));

        assert!(matches!(
            plain_transport
                .connect(PlainTransportRemoteParameters {
                    ip: None,
                    port: None,
                    rtcp_port: None,
                    srtp_parameters: None,
                })
                .await,
            Err(RequestError::TypeError { .. })
        ));

        // Must fail because transport has `rtcp_listen_info` so `rtcp_port` must be given in
        // `connect()`.
        assert!(matches!(
            plain_transport
                .connect(PlainTransportRemoteParameters {
                    ip: Some(IpAddr::V4(Ipv4Addr::LOCALHOST)),
                    port: Some(1234),
                    rtcp_port: None,
                    srtp_parameters: None,
                })
                .await,
            Err(RequestError::TypeError { .. })
        ));

        assert!(matches!(
            plain_transport
                .connect(PlainTransportRemoteParameters {
                    ip: Some(IpAddr::V4(Ipv4Addr::LOCALHOST)),
                    port: None,
                    rtcp_port: Some(1235),
                    srtp_parameters: None,
                })
                .await,
            Err(RequestError::TypeError { .. })
        ));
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

        let plain_transport = router
            .create_plain_transport({
                let mut plain_transport_options = PlainTransportOptions::new(udp_listen_info());

                plain_transport_options.enable_bwe = false;

                plain_transport_options
            })
            .await
            .expect("Failed to create Plain transport");

        let producer = plain_transport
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
        let consumer = plain_transport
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
fn create_plain_transport_with_fixed_port_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;
        let port = pick_unused_port().unwrap();

        let plain_transport = router
            .create_plain_transport(PlainTransportOptions::new(TransportListenInfo {
                port: Some(port),
                ..udp_listen_info()
            }))
            .await
            .expect("Failed to create Plain transport");

        assert_eq!(plain_transport.tuple().local_port(), port);
    });
}

#[test]
fn weak() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let plain_transport = router
            .create_plain_transport(PlainTransportOptions::new(udp_listen_info()))
            .await
            .expect("Failed to create Plain transport");

        let weak_plain_transport = plain_transport.downgrade();

        assert!(weak_plain_transport.upgrade().is_some());

        drop(plain_transport);

        assert!(weak_plain_transport.upgrade().is_none());
    });
}

#[test]
fn drop_closes_plain_transport() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let plain_transport = router
            .create_plain_transport(PlainTransportOptions::new(udp_listen_info()))
            .await
            .expect("Failed to create Plain transport");

        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _handler = plain_transport.on_close(Box::new(move || {
            let _ = close_tx.send(());
        }));

        drop(plain_transport);

        close_rx.await.expect("Failed to receive close event");

        let router_dump = router.dump().await.expect("Failed to dump router");

        assert_eq!(router_dump.transport_ids, HashedSet::default());
    });
}
