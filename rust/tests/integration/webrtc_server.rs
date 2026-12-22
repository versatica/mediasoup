use futures_lite::future;
use hash_hasher::HashedSet;
use mediasoup::prelude::*;
use mediasoup::router::NewTransport;
use parking_lot::Mutex;
use portpicker::pick_unused_port;
use std::env;
use std::io::{Read, Write};
use std::net::{IpAddr, Ipv4Addr, TcpStream};
use std::sync::Arc;
use std::time::Duration;

fn init() {
    let mut builder = env_logger::builder();

    if env::var(env_logger::DEFAULT_FILTER_ENV).is_err() {
        builder.filter_level(log::LevelFilter::Off);
    }

    let _ = builder.is_test(true).try_init();
}

async fn create_worker(worker_manager: &WorkerManager) -> Worker {
    worker_manager
        .create_worker(WorkerSettings::default())
        .await
        .expect("Failed to create worker")
}

#[derive(Debug, PartialEq)]
struct CustomAppData {
    foo: u32,
}

#[test]
fn create_webrtc_server_succeeds() {
    init();

    future::block_on(async move {
        let worker_manager = WorkerManager::new();
        let worker = create_worker(&worker_manager).await;
        let new_webrtc_server_ids = Arc::new(Mutex::new(Vec::<WebRtcServerId>::new()));

        let _handler = worker.on_new_webrtc_server({
            let new_webrtc_server_ids = Arc::clone(&new_webrtc_server_ids);

            move |webrtc_server| {
                new_webrtc_server_ids.lock().push(webrtc_server.id());
            }
        });

        let port1 = pick_unused_port().unwrap();
        let port2 = pick_unused_port().unwrap();

        let webrtc_server = worker
            .create_webrtc_server({
                let listen_infos = WebRtcServerListenInfos::new(TransportListenInfo {
                    protocol: TransportProtocol::Udp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: None,
                    expose_internal_ip: None,
                    port: Some(port1),
                    port_range: None,
                    flags: None,
                    send_buffer_size: None,
                    recv_buffer_size: None,
                    tcp_validation_timeout_ms: None,
                })
                .insert(TransportListenInfo {
                    protocol: TransportProtocol::Tcp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: Some("foo.bar.org".to_string()),
                    expose_internal_ip: None,
                    port: Some(port2),
                    port_range: None,
                    flags: None,
                    send_buffer_size: None,
                    recv_buffer_size: None,
                    tcp_validation_timeout_ms: None,
                });
                let mut webrtc_server_options = WebRtcServerOptions::new(listen_infos);

                webrtc_server_options.app_data = AppData::new(CustomAppData { foo: 123 });

                webrtc_server_options
            })
            .await
            .expect("Failed to create WebRTC server");

        assert_eq!(*new_webrtc_server_ids.lock(), vec![webrtc_server.id()]);
        assert!(!webrtc_server.closed());
        assert_eq!(
            webrtc_server.app_data().downcast_ref::<CustomAppData>(),
            Some(&CustomAppData { foo: 123 }),
        );

        let worker_dump = worker.dump().await.expect("Failed to dump worker");

        assert_eq!(worker_dump.router_ids, vec![]);
        assert_eq!(worker_dump.webrtc_server_ids, vec![webrtc_server.id()]);
        assert_eq!(
            worker_dump.channel_message_handlers,
            WorkerDumpChannelMessageHandlers {
                channel_request_handlers: vec![webrtc_server.id().into()],
                channel_notification_handlers: vec![],
            }
        );

        let webrtc_server_dump = webrtc_server
            .dump()
            .await
            .expect("Failed to dump WebRTC server");

        assert_eq!(webrtc_server_dump.id, webrtc_server.id());
        assert_eq!(
            webrtc_server_dump.udp_sockets,
            vec![WebRtcServerDumpIpPort {
                ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                port: port1,
            }]
        );
        assert_eq!(
            webrtc_server_dump.tcp_servers,
            vec![WebRtcServerDumpIpPort {
                ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                port: port2,
            }]
        );
        assert_eq!(
            webrtc_server_dump.webrtc_transport_ids,
            HashedSet::default()
        );
        assert_eq!(webrtc_server_dump.local_ice_username_fragments, vec![]);
    });
}

#[test]
fn create_webrtc_server_with_port_range_succeeds() {
    init();

    future::block_on(async move {
        let worker_manager = WorkerManager::new();
        let worker = create_worker(&worker_manager).await;
        let new_webrtc_server_ids = Arc::new(Mutex::new(Vec::<WebRtcServerId>::new()));

        let _handler = worker.on_new_webrtc_server({
            let new_webrtc_server_ids = Arc::clone(&new_webrtc_server_ids);

            move |webrtc_server| {
                new_webrtc_server_ids.lock().push(webrtc_server.id());
            }
        });

        let port1 = pick_unused_port().unwrap();
        let port2 = pick_unused_port().unwrap();

        let webrtc_server = worker
            .create_webrtc_server({
                let listen_infos = WebRtcServerListenInfos::new(TransportListenInfo {
                    protocol: TransportProtocol::Udp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: None,
                    expose_internal_ip: None,
                    port: None,
                    port_range: Some(port1..=port1),
                    flags: None,
                    send_buffer_size: None,
                    recv_buffer_size: None,
                    tcp_validation_timeout_ms: None,
                })
                .insert(TransportListenInfo {
                    protocol: TransportProtocol::Tcp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: Some("1.2.3.4".to_string()),
                    expose_internal_ip: None,
                    port: None,
                    port_range: Some(port2..=port2),
                    flags: None,
                    send_buffer_size: None,
                    recv_buffer_size: None,
                    tcp_validation_timeout_ms: None,
                });
                let mut webrtc_server_options = WebRtcServerOptions::new(listen_infos);

                webrtc_server_options.app_data = AppData::new(CustomAppData { foo: 123 });

                webrtc_server_options
            })
            .await
            .expect("Failed to create WebRTC server");

        assert_eq!(*new_webrtc_server_ids.lock(), vec![webrtc_server.id()]);
        assert!(!webrtc_server.closed());
        assert_eq!(
            webrtc_server.app_data().downcast_ref::<CustomAppData>(),
            Some(&CustomAppData { foo: 123 }),
        );

        let worker_dump = worker.dump().await.expect("Failed to dump worker");

        assert_eq!(worker_dump.router_ids, vec![]);
        assert_eq!(worker_dump.webrtc_server_ids, vec![webrtc_server.id()]);
        assert_eq!(
            worker_dump.channel_message_handlers,
            WorkerDumpChannelMessageHandlers {
                channel_request_handlers: vec![webrtc_server.id().into()],
                channel_notification_handlers: vec![],
            }
        );

        let webrtc_server_dump = webrtc_server
            .dump()
            .await
            .expect("Failed to dump WebRTC server");

        assert_eq!(webrtc_server_dump.id, webrtc_server.id());
        assert_eq!(
            webrtc_server_dump.udp_sockets,
            vec![WebRtcServerDumpIpPort {
                ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                port: port1,
            }]
        );
        assert_eq!(
            webrtc_server_dump.tcp_servers,
            vec![WebRtcServerDumpIpPort {
                ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                port: port2,
            }]
        );
        assert_eq!(
            webrtc_server_dump.webrtc_transport_ids,
            HashedSet::default()
        );
        assert_eq!(webrtc_server_dump.local_ice_username_fragments, vec![]);
    });
}

#[test]
fn create_webrtc_server_without_specifying_port_or_port_range_succeeds() {
    init();

    future::block_on(async move {
        let worker_manager = WorkerManager::new();
        let worker = create_worker(&worker_manager).await;
        let new_webrtc_server_ids = Arc::new(Mutex::new(Vec::<WebRtcServerId>::new()));

        let _handler = worker.on_new_webrtc_server({
            let new_webrtc_server_ids = Arc::clone(&new_webrtc_server_ids);

            move |webrtc_server| {
                new_webrtc_server_ids.lock().push(webrtc_server.id());
            }
        });

        let webrtc_server = worker
            .create_webrtc_server({
                let listen_infos = WebRtcServerListenInfos::new(TransportListenInfo {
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
                })
                .insert(TransportListenInfo {
                    protocol: TransportProtocol::Tcp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: Some("1.2.3.4".to_string()),
                    expose_internal_ip: None,
                    port: None,
                    port_range: None,
                    flags: None,
                    send_buffer_size: None,
                    recv_buffer_size: None,
                    tcp_validation_timeout_ms: None,
                });
                let mut webrtc_server_options = WebRtcServerOptions::new(listen_infos);

                webrtc_server_options.app_data = AppData::new(CustomAppData { foo: 123 });

                webrtc_server_options
            })
            .await
            .expect("Failed to create WebRTC server");

        assert_eq!(*new_webrtc_server_ids.lock(), vec![webrtc_server.id()]);
        assert!(!webrtc_server.closed());
        assert_eq!(
            webrtc_server.app_data().downcast_ref::<CustomAppData>(),
            Some(&CustomAppData { foo: 123 }),
        );

        let worker_dump = worker.dump().await.expect("Failed to dump worker");

        assert_eq!(worker_dump.router_ids, vec![]);
        assert_eq!(worker_dump.webrtc_server_ids, vec![webrtc_server.id()]);
        assert_eq!(
            worker_dump.channel_message_handlers,
            WorkerDumpChannelMessageHandlers {
                channel_request_handlers: vec![webrtc_server.id().into()],
                channel_notification_handlers: vec![],
            }
        );

        let webrtc_server_dump = webrtc_server
            .dump()
            .await
            .expect("Failed to dump WebRTC server");

        assert_eq!(webrtc_server_dump.id, webrtc_server.id());
        assert_eq!(webrtc_server_dump.udp_sockets.len(), 1);
        assert_eq!(
            webrtc_server_dump.udp_sockets[0].ip,
            IpAddr::V4(Ipv4Addr::LOCALHOST)
        );
        assert_eq!(webrtc_server_dump.tcp_servers.len(), 1);
        assert_eq!(
            webrtc_server_dump.tcp_servers[0].ip,
            IpAddr::V4(Ipv4Addr::LOCALHOST)
        );
        assert_eq!(
            webrtc_server_dump.webrtc_transport_ids,
            HashedSet::default()
        );
        assert_eq!(webrtc_server_dump.local_ice_username_fragments, vec![]);
    });
}

#[test]
fn create_webrtc_server_with_unavailable_listen_infos_fails() {
    init();

    future::block_on(async move {
        let worker_manager = WorkerManager::new();
        let worker = create_worker(&worker_manager).await;
        let worker2 = create_worker(&worker_manager).await;
        let port1 = pick_unused_port().unwrap();
        let port2 = pick_unused_port().unwrap();

        // Using an unavailable listen IP.
        assert!(matches!(
            worker
                .create_webrtc_server(WebRtcServerOptions::new(
                    WebRtcServerListenInfos::new(TransportListenInfo {
                        protocol: TransportProtocol::Udp,
                        ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                        announced_address: None,
                        expose_internal_ip: None,
                        port: Some(port1),
                        port_range: None,
                        flags: None,
                        send_buffer_size: None,
                        recv_buffer_size: None,
                        tcp_validation_timeout_ms: None,
                    })
                    .insert(TransportListenInfo {
                        protocol: TransportProtocol::Udp,
                        ip: IpAddr::V4(Ipv4Addr::new(1, 2, 3, 4)),
                        announced_address: None,
                        expose_internal_ip: None,
                        port: Some(port2),
                        port_range: None,
                        flags: None,
                        send_buffer_size: None,
                        recv_buffer_size: None,
                        tcp_validation_timeout_ms: None,
                    })
                ))
                .await,
            Err(CreateWebRtcServerError::Request(_))
        ));

        // Using the same UDP port in two listen infos.
        assert!(matches!(
            worker
                .create_webrtc_server(WebRtcServerOptions::new(
                    WebRtcServerListenInfos::new(TransportListenInfo {
                        protocol: TransportProtocol::Udp,
                        ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                        announced_address: None,
                        expose_internal_ip: None,
                        port: Some(port1),
                        port_range: None,
                        flags: None,
                        send_buffer_size: None,
                        recv_buffer_size: None,
                        tcp_validation_timeout_ms: None,
                    })
                    .insert(TransportListenInfo {
                        protocol: TransportProtocol::Udp,
                        ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                        announced_address: Some("1.2.3.4".to_string()),
                        expose_internal_ip: None,
                        port: Some(port1),
                        port_range: None,
                        flags: None,
                        send_buffer_size: None,
                        recv_buffer_size: None,
                        tcp_validation_timeout_ms: None,
                    })
                ))
                .await,
            Err(CreateWebRtcServerError::Request(_))
        ));

        let _webrtc_server = worker
            .create_webrtc_server(WebRtcServerOptions::new(WebRtcServerListenInfos::new(
                TransportListenInfo {
                    protocol: TransportProtocol::Udp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: None,
                    expose_internal_ip: None,
                    port: Some(port1),
                    port_range: None,
                    flags: None,
                    send_buffer_size: None,
                    recv_buffer_size: None,
                    tcp_validation_timeout_ms: None,
                },
            )))
            .await
            .expect("Failed to create WebRTC server");

        // Using the same UDP port in a second Worker.
        assert!(matches!(
            worker2
                .create_webrtc_server(WebRtcServerOptions::new(WebRtcServerListenInfos::new(
                    TransportListenInfo {
                        protocol: TransportProtocol::Udp,
                        ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                        announced_address: None,
                        expose_internal_ip: None,
                        port: Some(port1),
                        port_range: None,
                        flags: None,
                        send_buffer_size: None,
                        recv_buffer_size: None,
                        tcp_validation_timeout_ms: None,
                    },
                )))
                .await,
            Err(CreateWebRtcServerError::Request(_))
        ));
    });
}

#[test]
fn drop_closes_webrtc_server() {
    init();

    future::block_on(async move {
        let worker_manager = WorkerManager::new();
        let worker = create_worker(&worker_manager).await;
        let port = pick_unused_port().unwrap();

        let webrtc_server = worker
            .create_webrtc_server(WebRtcServerOptions::new(WebRtcServerListenInfos::new(
                TransportListenInfo {
                    protocol: TransportProtocol::Udp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: None,
                    expose_internal_ip: None,
                    port: Some(port),
                    port_range: None,
                    flags: None,
                    send_buffer_size: None,
                    recv_buffer_size: None,
                    tcp_validation_timeout_ms: None,
                },
            )))
            .await
            .expect("Failed to create WebRTC server");

        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _handler = webrtc_server.on_close(move || {
            let _ = close_tx.send(());
        });

        drop(webrtc_server);

        close_rx.await.expect("Failed to receive close event");
    });
}

#[test]
fn create_webrtc_transport_with_webrtc_server_succeeds_and_transport_is_closed() {
    init();

    future::block_on(async move {
        #[derive(Debug, PartialEq)]
        struct TransportCustomAppData {
            foo: &'static str,
        }

        let worker_manager = WorkerManager::new();
        let worker = create_worker(&worker_manager).await;
        let port1 = pick_unused_port().unwrap();
        let port2 = pick_unused_port().unwrap();

        let webrtc_server = worker
            .create_webrtc_server(WebRtcServerOptions::new(
                WebRtcServerListenInfos::new(TransportListenInfo {
                    protocol: TransportProtocol::Udp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: None,
                    expose_internal_ip: None,
                    port: Some(port1),
                    port_range: None,
                    flags: None,
                    send_buffer_size: None,
                    recv_buffer_size: None,
                    tcp_validation_timeout_ms: None,
                })
                .insert(TransportListenInfo {
                    protocol: TransportProtocol::Tcp,
                    ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                    announced_address: Some("media1.foo.org".to_string()),
                    expose_internal_ip: Some(true),
                    port: Some(port2),
                    port_range: None,
                    flags: None,
                    send_buffer_size: None,
                    recv_buffer_size: None,
                    tcp_validation_timeout_ms: None,
                }),
            ))
            .await
            .expect("Failed to create WebRTC server");

        let handled_transport_ids = Arc::new(Mutex::new(Vec::<TransportId>::new()));
        let unhandled_transport_ids = Arc::new(Mutex::new(Vec::<TransportId>::new()));

        let _handler = webrtc_server.on_webrtc_transport_handled({
            let handled_transport_ids = Arc::clone(&handled_transport_ids);

            move |transport| {
                handled_transport_ids.lock().push(transport.id());
            }
        });
        let _handler = webrtc_server.on_webrtc_transport_unhandled({
            let unhandled_transport_ids = Arc::clone(&unhandled_transport_ids);

            move |transport_id| {
                unhandled_transport_ids.lock().push(*transport_id);
            }
        });

        let router = worker
            .create_router(RouterOptions::default())
            .await
            .expect("Failed to create router");
        let new_transport_ids = Arc::new(Mutex::new(Vec::<TransportId>::new()));

        let _handler = router.on_new_transport({
            let new_transport_ids = Arc::clone(&new_transport_ids);

            move |new_transport| {
                if let NewTransport::WebRtc(transport) = new_transport {
                    new_transport_ids.lock().push(transport.id());
                }
            }
        });

        let transport = router
            .create_webrtc_transport({
                let mut webrtc_transport_options =
                    WebRtcTransportOptions::new_with_server(webrtc_server.id());

                // Let's disable UDP so resulting ICE candidates should only contain TCP.
                webrtc_transport_options.enable_udp = false;
                webrtc_transport_options.app_data =
                    AppData::new(TransportCustomAppData { foo: "bar" });

                webrtc_transport_options
            })
            .await
            .expect("Failed to create WebRTC transport");

        let router_dump = router.dump().await.expect("Failed to dump router");

        assert_eq!(router_dump.transport_ids, {
            let mut set = HashedSet::default();
            set.insert(transport.id());
            set
        });

        assert_eq!(*handled_transport_ids.lock(), vec![transport.id()]);
        assert_eq!(*new_transport_ids.lock(), vec![transport.id()]);
        assert!(!transport.closed());
        assert_eq!(
            transport
                .app_data()
                .downcast_ref::<TransportCustomAppData>(),
            Some(&TransportCustomAppData { foo: "bar" }),
        );

        let ice_candidates = transport.ice_candidates();

        assert_eq!(ice_candidates.len(), 2);
        assert_eq!(ice_candidates[0].address, "media1.foo.org");
        assert_eq!(ice_candidates[0].port, port2);
        assert_eq!(ice_candidates[0].protocol, TransportProtocol::Tcp);
        assert_eq!(ice_candidates[0].r#type, IceCandidateType::Host);
        assert_eq!(
            ice_candidates[0].tcp_type,
            Some(IceCandidateTcpType::Passive)
        );
        assert_eq!(ice_candidates[1].address, "127.0.0.1");
        assert_eq!(ice_candidates[1].port, port2);
        assert_eq!(ice_candidates[1].protocol, TransportProtocol::Tcp);
        assert_eq!(ice_candidates[1].r#type, IceCandidateType::Host);
        assert_eq!(
            ice_candidates[1].tcp_type,
            Some(IceCandidateTcpType::Passive)
        );
        assert!(ice_candidates[0].priority > ice_candidates[1].priority);

        assert_eq!(transport.ice_state(), IceState::New);
        assert_eq!(transport.ice_selected_tuple(), None);

        let webrtc_server_dump = webrtc_server
            .dump()
            .await
            .expect("Failed to dump WebRTC server");

        assert_eq!(webrtc_server_dump.id, webrtc_server.id());
        assert_eq!(
            webrtc_server_dump.udp_sockets,
            vec![WebRtcServerDumpIpPort {
                ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                port: port1,
            }]
        );
        assert_eq!(
            webrtc_server_dump.tcp_servers,
            vec![WebRtcServerDumpIpPort {
                ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                port: port2,
            }]
        );
        assert_eq!(webrtc_server_dump.webrtc_transport_ids, {
            let mut set = HashedSet::default();
            set.insert(transport.id());
            set
        });
        assert_eq!(webrtc_server_dump.local_ice_username_fragments.len(), 1);
        assert_eq!(
            webrtc_server_dump.local_ice_username_fragments[0].webrtc_transport_id,
            transport.id()
        );

        let transport_id = transport.id();
        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _handler = transport.on_close(Box::new(move || {
            let _ = close_tx.send(());
        }));

        drop(transport);

        close_rx.await.expect("Failed to receive close event");

        assert_eq!(*unhandled_transport_ids.lock(), vec![transport_id]);

        let webrtc_server_dump = webrtc_server
            .dump()
            .await
            .expect("Failed to dump WebRTC server");

        assert_eq!(webrtc_server_dump.id, webrtc_server.id());
        assert_eq!(
            webrtc_server_dump.udp_sockets,
            vec![WebRtcServerDumpIpPort {
                ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                port: port1,
            }]
        );
        assert_eq!(
            webrtc_server_dump.tcp_servers,
            vec![WebRtcServerDumpIpPort {
                ip: IpAddr::V4(Ipv4Addr::LOCALHOST),
                port: port2,
            }]
        );
        assert_eq!(
            webrtc_server_dump.webrtc_transport_ids,
            HashedSet::default()
        );
        assert_eq!(webrtc_server_dump.local_ice_username_fragments, vec![]);
    });
}

#[test]
fn webrtc_server_closes_tcp_connections_that_do_not_become_an_ice_tuple() {
    init();

    future::block_on(async move {
        let worker_manager = WorkerManager::new();
        let worker = create_worker(&worker_manager).await;
        let port = pick_unused_port().unwrap();

        let _webrtc_server = worker
            .create_webrtc_server(WebRtcServerOptions::new(WebRtcServerListenInfos::new(
                TransportListenInfo {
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
                },
            )))
            .await
            .expect("Failed to create WebRTC server");

        // RFC 4571 framed non STUN data.
        let non_stun_frame: &[u8] = &[0x00, 0x04, 0xff, 0xff, 0xff, 0xff];

        // RFC 4571 framed STUN Binding request with USERNAME "foo:bar", which does not match any
        // WebRtcTransport.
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
                .expect("Failed to connect to WebRTC server");

            stream
                .set_read_timeout(Some(Duration::from_secs(4)))
                .expect("Failed to set read timeout");

            if let Some(data) = data {
                stream.write_all(data).expect("Failed to write data");
            }

            streams.push(stream);
        }

        // The worker closes the three connections gracefully, so reading returns 0 bytes.
        for mut stream in streams {
            let mut buffer = [0_u8; 64];

            assert!(matches!(stream.read(&mut buffer), Ok(0)));
        }
    });
}
