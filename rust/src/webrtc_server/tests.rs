use crate::prelude::*;
use futures_lite::future;
use hash_hasher::HashedSet;
use parking_lot::Mutex;
use portpicker::pick_unused_port;
use std::env;
use std::net::{IpAddr, Ipv4Addr};
use std::sync::Arc;

fn init() {
    let mut builder = env_logger::builder();

    if env::var(env_logger::DEFAULT_FILTER_ENV).is_err() {
        builder.filter_level(log::LevelFilter::Off);
    }

    let _ = builder.is_test(true).try_init();
}

async fn create_worker() -> Worker {
    let worker_manager = WorkerManager::new();

    worker_manager
        .create_worker(WorkerSettings::default())
        .await
        .expect("Failed to create worker")
}

#[test]
fn create_webrtc_server_fails_if_worker_closed() {
    init();

    future::block_on(async move {
        let worker = create_worker().await;

        worker.close();

        let port = pick_unused_port().unwrap();

        assert!(matches!(
            worker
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
                .await,
            Err(CreateWebRtcServerError::Request(
                RequestError::ChannelClosed
            ))
        ));
    });
}

#[test]
fn close_succeeds() {
    init();

    future::block_on(async move {
        let worker = create_worker().await;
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

        webrtc_server.close();

        assert!(matches!(
            webrtc_server.dump().await,
            Err(RequestError::NotFound { .. })
        ));

        close_rx.await.expect("Failed to receive close event");

        assert!(webrtc_server.closed());
    });
}

#[test]
fn worker_close_event() {
    init();

    future::block_on(async move {
        let worker = create_worker().await;
        let port = pick_unused_port().unwrap();

        let webrtc_server = worker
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
                    tcp_validation_timeout_ms: None,
                },
            )))
            .await
            .expect("Failed to create WebRTC server");

        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _handler = webrtc_server.on_close(move || {
            let _ = close_tx.send(());
        });

        let (mut worker_close_tx, worker_close_rx) = async_oneshot::oneshot::<()>();

        let _handler = webrtc_server.on_worker_close(move || {
            let _ = worker_close_tx.send(());
        });

        worker.close();

        worker_close_rx
            .await
            .expect("Failed to receive worker_close event");
        close_rx.await.expect("Failed to receive close event");

        assert!(webrtc_server.closed());
        assert!(matches!(
            webrtc_server.dump().await,
            Err(RequestError::ChannelClosed)
        ));
    });
}

#[test]
fn create_webrtc_transport_with_webrtc_server_succeeds_and_webrtc_server_is_closed() {
    init();

    future::block_on(async move {
        #[derive(Debug, PartialEq)]
        struct TransportCustomAppData {
            foo: &'static str,
        }

        let worker = create_worker().await;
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
                    announced_address: None,
                    expose_internal_ip: None,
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

        let transport = router
            .create_webrtc_transport({
                let mut webrtc_transport_options =
                    WebRtcTransportOptions::new_with_server(webrtc_server.id());

                webrtc_transport_options.app_data =
                    AppData::new(TransportCustomAppData { foo: "bar" });

                webrtc_transport_options
            })
            .await
            .expect("Failed to create WebRTC transport");

        assert_eq!(*handled_transport_ids.lock(), vec![transport.id()]);

        let router_dump = router.dump().await.expect("Failed to dump router");

        assert_eq!(router_dump.transport_ids, {
            let mut set = HashedSet::default();
            set.insert(transport.id());
            set
        });

        assert!(!transport.closed());
        assert_eq!(
            transport
                .app_data()
                .downcast_ref::<TransportCustomAppData>(),
            Some(&TransportCustomAppData { foo: "bar" }),
        );

        let ice_candidates = transport.ice_candidates();

        assert_eq!(ice_candidates.len(), 2);
        assert_eq!(ice_candidates[0].address, "127.0.0.1");
        assert_eq!(ice_candidates[0].port, port1);
        assert_eq!(ice_candidates[0].protocol, TransportProtocol::Udp);
        assert_eq!(ice_candidates[0].r#type, IceCandidateType::Host);
        assert_eq!(ice_candidates[0].tcp_type, None);
        assert_eq!(ice_candidates[1].address, "127.0.0.1");
        assert_eq!(ice_candidates[1].port, port2);
        assert_eq!(ice_candidates[1].protocol, TransportProtocol::Tcp);
        assert_eq!(ice_candidates[1].r#type, IceCandidateType::Host);
        assert_eq!(
            ice_candidates[1].tcp_type,
            Some(IceCandidateTcpType::Passive)
        );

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

        // Let's restart ICE in the transport so it should add a new entry in
        // `local_ice_username_fragments` in the WebRtcServer.
        transport
            .restart_ice()
            .await
            .expect("Failed to restart ICE");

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
        assert_eq!(webrtc_server_dump.local_ice_username_fragments.len(), 2);
        assert_eq!(
            webrtc_server_dump.local_ice_username_fragments[0].webrtc_transport_id,
            transport.id()
        );
        assert_eq!(
            webrtc_server_dump.local_ice_username_fragments[1].webrtc_transport_id,
            transport.id()
        );

        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _handler = webrtc_server.on_close(move || {
            let _ = close_tx.send(());
        });

        let (mut webrtc_server_close_tx, webrtc_server_close_rx) = async_oneshot::oneshot::<()>();

        let _handler = transport.on_webrtc_server_close(Box::new(move || {
            let _ = webrtc_server_close_tx.send(());
        }));

        webrtc_server.close();

        assert!(webrtc_server.closed());

        close_rx.await.expect("Failed to receive close event");
        webrtc_server_close_rx
            .await
            .expect("Failed to receive webrtc_server_close event");

        assert_eq!(*unhandled_transport_ids.lock(), vec![transport.id()]);
        assert!(transport.closed());
        assert_eq!(transport.ice_state(), IceState::Closed);
        assert_eq!(transport.ice_selected_tuple(), None);
        assert_eq!(transport.dtls_state(), DtlsState::Closed);
        assert_eq!(transport.sctp_state(), None);

        let worker_dump = worker.dump().await.expect("Failed to dump worker");

        assert_eq!(worker_dump.router_ids, vec![router.id()]);
        assert_eq!(worker_dump.webrtc_server_ids, vec![]);
        assert_eq!(
            worker_dump.channel_message_handlers,
            WorkerDumpChannelMessageHandlers {
                channel_request_handlers: vec![router.id().into()],
                channel_notification_handlers: vec![],
            }
        );

        let router_dump = router.dump().await.expect("Failed to dump router");

        assert_eq!(router_dump.id, router.id());
        assert_eq!(router_dump.transport_ids, HashedSet::default());
    });
}

#[test]
fn webrtc_transport_with_webrtc_server_gets_router_close_if_worker_is_closed() {
    init();

    future::block_on(async move {
        let worker = create_worker().await;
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

        let router = worker
            .create_router(RouterOptions::default())
            .await
            .expect("Failed to create router");

        let transport = router
            .create_webrtc_transport(WebRtcTransportOptions::new_with_server(webrtc_server.id()))
            .await
            .expect("Failed to create WebRTC transport");

        let events = Arc::new(Mutex::new(Vec::<&'static str>::new()));

        let _handler = transport.on_router_close(Box::new({
            let events = Arc::clone(&events);

            move || {
                events.lock().push("transport router_close");
            }
        }));
        let _handler = transport.on_webrtc_server_close(Box::new({
            let events = Arc::clone(&events);

            move || {
                events.lock().push("transport webrtc_server_close");
            }
        }));
        let _handler = router.on_worker_close({
            let events = Arc::clone(&events);

            move || {
                events.lock().push("router worker_close");
            }
        });

        let (mut worker_close_tx, worker_close_rx) = async_oneshot::oneshot::<()>();

        let _handler = webrtc_server.on_worker_close({
            let events = Arc::clone(&events);

            move || {
                events.lock().push("webrtc_server worker_close");

                let _ = worker_close_tx.send(());
            }
        });

        worker.close();

        worker_close_rx
            .await
            .expect("Failed to receive worker_close event");

        assert!(transport.closed());
        assert_eq!(
            *events.lock(),
            vec![
                "transport router_close",
                "router worker_close",
                "webrtc_server worker_close"
            ]
        );
    });
}
