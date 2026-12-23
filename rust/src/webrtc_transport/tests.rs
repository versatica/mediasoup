use crate::prelude::*;
use futures_lite::future;
use std::env;
use std::net::{IpAddr, Ipv4Addr};

fn init() {
    let mut builder = env_logger::builder();

    if env::var(env_logger::DEFAULT_FILTER_ENV).is_err() {
        builder.filter_level(log::LevelFilter::Off);
    }

    let _ = builder.is_test(true).try_init();
}

async fn create_worker_and_router() -> (Worker, Router) {
    let worker_manager = WorkerManager::new();

    let worker = worker_manager
        .create_worker(WorkerSettings::default())
        .await
        .expect("Failed to create worker");

    let router = worker
        .create_router(RouterOptions::default())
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
fn webrtc_transport_methods_fail_if_closed() {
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

        webrtc_transport.close();

        close_rx.await.expect("Failed to receive close event");

        assert!(webrtc_transport.closed());
        assert_eq!(webrtc_transport.ice_state(), IceState::Closed);
        assert_eq!(webrtc_transport.ice_selected_tuple(), None);
        assert_eq!(webrtc_transport.dtls_state(), DtlsState::Closed);
        assert_eq!(webrtc_transport.sctp_state(), None);

        assert!(matches!(
            webrtc_transport.dump().await,
            Err(RequestError::NotFound { .. })
        ));
        assert!(matches!(
            webrtc_transport.get_stats().await,
            Err(RequestError::NotFound { .. })
        ));
        assert!(matches!(
            webrtc_transport.set_max_incoming_bitrate(200000).await,
            Err(RequestError::NotFound { .. })
        ));
        assert!(matches!(
            webrtc_transport.set_max_outgoing_bitrate(200000).await,
            Err(RequestError::NotFound { .. })
        ));
        assert!(matches!(
            webrtc_transport.set_min_outgoing_bitrate(100000).await,
            Err(RequestError::NotFound { .. })
        ));
        assert!(matches!(
            webrtc_transport.restart_ice().await,
            Err(RequestError::NotFound { .. })
        ));
    });
}

#[test]
fn router_close_event() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let webrtc_transport = router
            .create_webrtc_transport({
                let mut webrtc_transport_options = WebRtcTransportOptions::new(
                    WebRtcTransportListenInfos::new(TransportListenInfo {
                        port_range: None,
                        ..udp_listen_info()
                    }),
                );

                webrtc_transport_options.enable_sctp = true;

                webrtc_transport_options
            })
            .await
            .expect("Failed to create WebRTC transport");

        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _handler = webrtc_transport.on_close(Box::new(move || {
            let _ = close_tx.send(());
        }));

        let (mut router_close_tx, router_close_rx) = async_oneshot::oneshot::<()>();

        let _handler = webrtc_transport.on_router_close(Box::new(move || {
            let _ = router_close_tx.send(());
        }));

        router.close();

        router_close_rx
            .await
            .expect("Failed to receive router_close event");
        close_rx.await.expect("Failed to receive close event");

        assert!(webrtc_transport.closed());
        assert_eq!(webrtc_transport.ice_state(), IceState::Closed);
        assert_eq!(webrtc_transport.ice_selected_tuple(), None);
        assert_eq!(webrtc_transport.dtls_state(), DtlsState::Closed);
        assert_eq!(webrtc_transport.sctp_state(), Some(SctpState::Closed));
        assert!(matches!(
            webrtc_transport.dump().await,
            Err(RequestError::NotFound { .. })
        ));
    });
}

#[test]
fn worker_close_event() {
    init();

    future::block_on(async move {
        let (worker, router) = create_worker_and_router().await;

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

        let (mut router_close_tx, router_close_rx) = async_oneshot::oneshot::<()>();

        let _handler = webrtc_transport.on_router_close(Box::new(move || {
            let _ = router_close_tx.send(());
        }));

        worker.close();

        router_close_rx
            .await
            .expect("Failed to receive router_close event");
        close_rx.await.expect("Failed to receive close event");

        assert!(webrtc_transport.closed());
        assert_eq!(webrtc_transport.ice_state(), IceState::Closed);
        assert_eq!(webrtc_transport.ice_selected_tuple(), None);
        assert_eq!(webrtc_transport.dtls_state(), DtlsState::Closed);
        assert_eq!(webrtc_transport.sctp_state(), None);
        assert!(matches!(
            webrtc_transport.dump().await,
            Err(RequestError::ChannelClosed)
        ));
    });
}
