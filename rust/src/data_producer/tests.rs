use crate::prelude::*;
use futures_lite::future;
use std::env;
use std::net::{IpAddr, Ipv4Addr};

#[derive(Debug, PartialEq)]
struct CustomAppData {
    foo: u8,
    bar: &'static str,
}

fn init() {
    let mut builder = env_logger::builder();

    if env::var(env_logger::DEFAULT_FILTER_ENV).is_err() {
        builder.filter_level(log::LevelFilter::Off);
    }

    let _ = builder.is_test(true).try_init();
}

fn data_producer_options1() -> DataProducerOptions {
    let mut options = DataProducerOptions::new_sctp(SctpStreamParameters::new_ordered(666));

    options.label = "foo".to_string();
    options.protocol = "bar".to_string();
    options.app_data = AppData::new(CustomAppData { foo: 1, bar: "2" });

    options
}

fn data_producer_options2() -> DataProducerOptions {
    let mut options =
        DataProducerOptions::new_sctp(SctpStreamParameters::new_unordered_with_retransmits(777, 3));

    options.label = "foo".to_string();
    options.protocol = "bar".to_string();
    options.paused = true;
    options.app_data = AppData::new(CustomAppData { foo: 1, bar: "2" });

    options
}

async fn create_webrtc_transport(router: &Router) -> WebRtcTransport {
    router
        .create_webrtc_transport({
            let mut webrtc_transport_options =
                WebRtcTransportOptions::new(WebRtcTransportListenInfos::new(TransportListenInfo {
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
                }));

            webrtc_transport_options.enable_sctp = true;

            webrtc_transport_options
        })
        .await
        .expect("Failed to create WebRTC transport")
}

async fn create_context() -> (Worker, Router, WebRtcTransport, WebRtcTransport) {
    let worker_manager = WorkerManager::new();

    let worker = worker_manager
        .create_worker(WorkerSettings::default())
        .await
        .expect("Failed to create worker");

    let router = worker
        .create_router(RouterOptions::default())
        .await
        .expect("Failed to create router");

    let webrtc_transport1 = create_webrtc_transport(&router).await;
    let webrtc_transport2 = create_webrtc_transport(&router).await;

    (worker, router, webrtc_transport1, webrtc_transport2)
}

#[test]
fn data_producer_close_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router, webrtc_transport1, _webrtc_transport2) = create_context().await;

        let data_producer1 = webrtc_transport1
            .produce_data(data_producer_options1())
            .await
            .expect("Failed to produce data");

        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _handler = data_producer1.on_close(move || {
            let _ = close_tx.send(());
        });

        data_producer1.close();

        close_rx.await.expect("Failed to receive close event");

        assert!(data_producer1.closed());
        assert!(matches!(
            data_producer1.dump().await,
            Err(RequestError::NotFound { .. })
        ));

        let router_dump = router.dump().await.expect("Failed to dump router");

        assert!(router_dump
            .map_data_producer_id_data_consumer_ids
            .is_empty());
        assert!(router_dump.map_data_consumer_id_data_producer_id.is_empty());

        let webrtc_transport1_dump = webrtc_transport1
            .dump()
            .await
            .expect("Failed to dump WebRTC transport");

        assert_eq!(webrtc_transport1_dump.id, webrtc_transport1.id());
        assert_eq!(webrtc_transport1_dump.data_producer_ids, vec![]);
        assert_eq!(webrtc_transport1_dump.data_consumer_ids, vec![]);
    });
}

#[test]
fn data_producer_methods_fail_if_closed() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, _webrtc_transport2) = create_context().await;

        let data_producer1 = webrtc_transport1
            .produce_data(data_producer_options1())
            .await
            .expect("Failed to produce data");

        data_producer1.close();

        assert!(matches!(
            data_producer1.dump().await,
            Err(RequestError::NotFound { .. })
        ));
        assert!(matches!(
            data_producer1.get_stats().await,
            Err(RequestError::NotFound { .. })
        ));
    });
}

#[test]
fn transport_close_event() {
    init();

    future::block_on(async move {
        let (_worker, _router, _webrtc_transport1, webrtc_transport2) = create_context().await;

        let data_producer2 = webrtc_transport2
            .produce_data(data_producer_options2())
            .await
            .expect("Failed to produce data");

        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _close_handler = data_producer2.on_close(move || {
            let _ = close_tx.send(());
        });

        let (mut transport_close_tx, transport_close_rx) = async_oneshot::oneshot::<()>();

        let _transport_close_handler = data_producer2.on_transport_close(move || {
            let _ = transport_close_tx.send(());
        });

        webrtc_transport2.close();

        transport_close_rx
            .await
            .expect("Failed to receive transport_close event");
        close_rx.await.expect("Failed to receive close event");

        assert!(data_producer2.closed());
        assert!(matches!(
            data_producer2.dump().await,
            Err(RequestError::NotFound { .. })
        ));
    });
}
