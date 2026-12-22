use futures_lite::future;
use hash_hasher::HashedSet;
use mediasoup::prelude::*;
use parking_lot::Mutex;
use std::env;
use std::net::{IpAddr, Ipv4Addr};
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Arc;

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

async fn produce_data_with_sctp_stream_parameters(
    transport: &WebRtcTransport,
    sctp_stream_parameters: SctpStreamParameters,
) -> Result<DataProducer, ProduceDataError> {
    transport
        .produce_data(DataProducerOptions::new_sctp(sctp_stream_parameters))
        .await
}

#[test]
fn webrtc_transport1_produce_data_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router, webrtc_transport1, _webrtc_transport2) = create_context().await;
        let new_data_producer_ids = Arc::new(Mutex::new(Vec::<DataProducerId>::new()));

        let _handler = webrtc_transport1.on_new_data_producer(Arc::new({
            let new_data_producer_ids = Arc::clone(&new_data_producer_ids);

            move |data_producer| {
                new_data_producer_ids.lock().push(data_producer.id());
            }
        }));

        let data_producer1 = webrtc_transport1
            .produce_data(data_producer_options1())
            .await
            .expect("Failed to produce data");

        assert_eq!(*new_data_producer_ids.lock(), vec![data_producer1.id()]);
        assert!(!data_producer1.closed());
        assert_eq!(data_producer1.r#type(), DataProducerType::Sctp);

        let sctp_stream_parameters = data_producer1
            .sctp_stream_parameters()
            .expect("Missing SCTP stream parameters");

        assert_eq!(sctp_stream_parameters.stream_id(), 666);
        assert!(sctp_stream_parameters.ordered());
        assert_eq!(sctp_stream_parameters.max_packet_life_time(), None);
        assert_eq!(sctp_stream_parameters.max_retransmits(), None);
        assert_eq!(data_producer1.label(), "foo");
        assert_eq!(data_producer1.protocol(), "bar");
        assert!(!data_producer1.paused());
        assert_eq!(
            data_producer1.app_data().downcast_ref::<CustomAppData>(),
            Some(&CustomAppData { foo: 1, bar: "2" }),
        );

        let router_dump = router.dump().await.expect("Failed to dump router");

        assert_eq!(
            router_dump
                .map_data_producer_id_data_consumer_ids
                .get(&data_producer1.id()),
            Some(&HashedSet::default())
        );
        assert!(router_dump.map_data_consumer_id_data_producer_id.is_empty());

        let webrtc_transport1_dump = webrtc_transport1
            .dump()
            .await
            .expect("Failed to dump WebRTC transport");

        assert_eq!(webrtc_transport1_dump.id, webrtc_transport1.id());
        assert_eq!(
            webrtc_transport1_dump.data_producer_ids,
            vec![data_producer1.id()]
        );
        assert_eq!(webrtc_transport1_dump.data_consumer_ids, vec![]);
    });
}

#[test]
fn webrtc_transport2_produce_data_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router, _webrtc_transport1, webrtc_transport2) = create_context().await;
        let new_data_producer_ids = Arc::new(Mutex::new(Vec::<DataProducerId>::new()));

        let _handler = webrtc_transport2.on_new_data_producer(Arc::new({
            let new_data_producer_ids = Arc::clone(&new_data_producer_ids);

            move |data_producer| {
                new_data_producer_ids.lock().push(data_producer.id());
            }
        }));

        let data_producer2 = webrtc_transport2
            .produce_data(data_producer_options2())
            .await
            .expect("Failed to produce data");

        assert_eq!(*new_data_producer_ids.lock(), vec![data_producer2.id()]);
        assert!(!data_producer2.closed());
        assert_eq!(data_producer2.r#type(), DataProducerType::Sctp);

        let sctp_stream_parameters = data_producer2
            .sctp_stream_parameters()
            .expect("Missing SCTP stream parameters");

        assert_eq!(sctp_stream_parameters.stream_id(), 777);
        assert!(!sctp_stream_parameters.ordered());
        assert_eq!(sctp_stream_parameters.max_packet_life_time(), None);
        assert_eq!(sctp_stream_parameters.max_retransmits(), Some(3));
        assert_eq!(data_producer2.label(), "foo");
        assert_eq!(data_producer2.protocol(), "bar");
        assert!(data_producer2.paused());
        assert_eq!(
            data_producer2.app_data().downcast_ref::<CustomAppData>(),
            Some(&CustomAppData { foo: 1, bar: "2" }),
        );

        let router_dump = router.dump().await.expect("Failed to dump router");

        assert_eq!(
            router_dump
                .map_data_producer_id_data_consumer_ids
                .get(&data_producer2.id()),
            Some(&HashedSet::default())
        );
        assert!(router_dump.map_data_consumer_id_data_producer_id.is_empty());

        let webrtc_transport2_dump = webrtc_transport2
            .dump()
            .await
            .expect("Failed to dump WebRTC transport");

        assert_eq!(webrtc_transport2_dump.id, webrtc_transport2.id());
        assert_eq!(
            webrtc_transport2_dump.data_producer_ids,
            vec![data_producer2.id()]
        );
        assert_eq!(webrtc_transport2_dump.data_consumer_ids, vec![]);
    });
}

#[test]
fn webrtc_transport1_produce_data_with_wrong_arguments_fails() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, _webrtc_transport2) = create_context().await;

        assert!(matches!(
            webrtc_transport1
                .produce_data(DataProducerOptions::new_direct())
                .await,
            Err(ProduceDataError::SctpStreamParametersRequired)
        ));
    });
}

#[test]
fn produce_data_with_already_used_stream_id_fails() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, _webrtc_transport2) = create_context().await;

        let _data_producer1 = webrtc_transport1
            .produce_data(data_producer_options1())
            .await
            .expect("Failed to produce data");

        assert!(produce_data_with_sctp_stream_parameters(
            &webrtc_transport1,
            SctpStreamParameters::new_ordered(666)
        )
        .await
        .is_err());
    });
}

#[test]
fn produce_data_with_ordered_and_max_packet_life_time_fails() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, _webrtc_transport2) = create_context().await;

        assert!(matches!(
            produce_data_with_sctp_stream_parameters(
                &webrtc_transport1,
                SctpStreamParameters {
                    stream_id: 999,
                    ordered: true,
                    max_packet_life_time: Some(4000),
                    max_retransmits: None,
                }
            )
            .await,
            Err(ProduceDataError::Request(RequestError::TypeError { .. }))
        ));
    });
}

#[test]
fn produce_data_with_ordered_and_max_retransmits_0_fails() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, _webrtc_transport2) = create_context().await;

        assert!(matches!(
            produce_data_with_sctp_stream_parameters(
                &webrtc_transport1,
                SctpStreamParameters {
                    stream_id: 999,
                    ordered: true,
                    max_packet_life_time: None,
                    max_retransmits: Some(0),
                }
            )
            .await,
            Err(ProduceDataError::Request(RequestError::TypeError { .. }))
        ));
    });
}

#[test]
fn produce_data_with_max_packet_life_time_0_and_max_retransmits_fails() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, _webrtc_transport2) = create_context().await;

        assert!(matches!(
            produce_data_with_sctp_stream_parameters(
                &webrtc_transport1,
                SctpStreamParameters {
                    stream_id: 999,
                    ordered: false,
                    max_packet_life_time: Some(0),
                    max_retransmits: Some(5),
                }
            )
            .await,
            Err(ProduceDataError::Request(RequestError::TypeError { .. }))
        ));
    });
}

#[test]
fn dump_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, webrtc_transport2) = create_context().await;

        let data_producer1 = webrtc_transport1
            .produce_data(data_producer_options1())
            .await
            .expect("Failed to produce data");

        let dump1 = data_producer1
            .dump()
            .await
            .expect("Failed to dump data producer");

        assert_eq!(dump1.id, data_producer1.id());
        assert_eq!(dump1.r#type, DataProducerType::Sctp);

        let sctp_stream_parameters1 = dump1
            .sctp_stream_parameters
            .expect("Missing SCTP stream parameters");

        assert_eq!(sctp_stream_parameters1.stream_id(), 666);
        assert!(sctp_stream_parameters1.ordered());
        assert_eq!(sctp_stream_parameters1.max_packet_life_time(), None);
        assert_eq!(sctp_stream_parameters1.max_retransmits(), None);
        assert_eq!(dump1.label, "foo");
        assert_eq!(dump1.protocol, "bar");
        assert!(!dump1.paused);

        let data_producer2 = webrtc_transport2
            .produce_data(data_producer_options2())
            .await
            .expect("Failed to produce data");

        let dump2 = data_producer2
            .dump()
            .await
            .expect("Failed to dump data producer");

        assert_eq!(dump2.id, data_producer2.id());
        assert_eq!(dump2.r#type, DataProducerType::Sctp);

        let sctp_stream_parameters2 = dump2
            .sctp_stream_parameters
            .expect("Missing SCTP stream parameters");

        assert_eq!(sctp_stream_parameters2.stream_id(), 777);
        assert!(!sctp_stream_parameters2.ordered());
        assert_eq!(sctp_stream_parameters2.max_packet_life_time(), None);
        assert_eq!(sctp_stream_parameters2.max_retransmits(), Some(3));
        assert_eq!(dump2.label, "foo");
        assert_eq!(dump2.protocol, "bar");
        assert!(dump2.paused);
    });
}

#[test]
fn get_stats_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, webrtc_transport2) = create_context().await;

        for (webrtc_transport, data_producer_options) in [
            (&webrtc_transport1, data_producer_options1()),
            (&webrtc_transport2, data_producer_options2()),
        ] {
            let data_producer = webrtc_transport
                .produce_data(data_producer_options)
                .await
                .expect("Failed to produce data");

            let stats = data_producer
                .get_stats()
                .await
                .expect("Failed to get stats on data producer");

            assert_eq!(stats.len(), 1);
            assert_eq!(
                stats[0],
                DataProducerStats {
                    id: stats[0].id.clone(),
                    timestamp: stats[0].timestamp,
                    label: data_producer.label().clone(),
                    protocol: data_producer.protocol().clone(),
                    sctp_stream_id: data_producer
                        .sctp_stream_parameters()
                        .map(|sctp_stream_parameters| sctp_stream_parameters.stream_id()),
                    sctp_state: webrtc_transport.sctp_state(),
                    messages_received: 0,
                    bytes_received: 0,
                }
            );
        }
    });
}

#[test]
fn pause_and_resume_succeed() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, _webrtc_transport2) = create_context().await;

        let data_producer1 = webrtc_transport1
            .produce_data(data_producer_options1())
            .await
            .expect("Failed to produce data");

        let pause_count = Arc::new(AtomicUsize::new(0));
        let resume_count = Arc::new(AtomicUsize::new(0));

        let _pause_handler = data_producer1.on_pause({
            let pause_count = Arc::clone(&pause_count);

            move || {
                pause_count.fetch_add(1, Ordering::SeqCst);
            }
        });
        let _resume_handler = data_producer1.on_resume({
            let resume_count = Arc::clone(&resume_count);

            move || {
                resume_count.fetch_add(1, Ordering::SeqCst);
            }
        });

        data_producer1
            .pause()
            .await
            .expect("Failed to pause data producer");

        assert!(data_producer1.paused());
        assert!(
            data_producer1
                .dump()
                .await
                .expect("Failed to dump data producer")
                .paused
        );

        data_producer1
            .resume()
            .await
            .expect("Failed to resume data producer");

        assert!(!data_producer1.paused());
        assert!(
            !data_producer1
                .dump()
                .await
                .expect("Failed to dump data producer")
                .paused
        );

        // Even if we don't await for pause()/resume() completion, the data producer must fire
        // on_pause and on_resume if state was the opposite.
        let ((((r1, r2), (r3, r4)), r5), r6) = future::zip(
            future::zip(
                future::zip(
                    future::zip(data_producer1.pause(), data_producer1.resume()),
                    future::zip(data_producer1.pause(), data_producer1.pause()),
                ),
                data_producer1.pause(),
            ),
            data_producer1.resume(),
        )
        .await;

        for result in [r1, r2, r3, r4, r5, r6] {
            result.expect("Failed to pause or resume data producer");
        }

        assert_eq!(pause_count.load(Ordering::SeqCst), 3);
        assert_eq!(resume_count.load(Ordering::SeqCst), 3);
    });
}

#[test]
fn pause_and_resume_emit_events() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, _webrtc_transport2) = create_context().await;

        let data_producer1 = webrtc_transport1
            .produce_data(data_producer_options1())
            .await
            .expect("Failed to produce data");

        let events = Arc::new(Mutex::new(Vec::<&'static str>::new()));

        let _resume_handler = data_producer1.on_resume({
            let events = Arc::clone(&events);

            move || {
                events.lock().push("resume");
            }
        });
        let _pause_handler = data_producer1.on_pause({
            let events = Arc::clone(&events);

            move || {
                events.lock().push("pause");
            }
        });

        let (pause_result, resume_result) =
            future::zip(data_producer1.pause(), data_producer1.resume()).await;

        pause_result.expect("Failed to pause data producer");
        resume_result.expect("Failed to resume data producer");

        assert_eq!(*events.lock(), vec!["pause", "resume"]);
        assert!(!data_producer1.paused());
    });
}

#[test]
fn weak() {
    init();

    future::block_on(async move {
        let (_worker, _router, webrtc_transport1, _webrtc_transport2) = create_context().await;

        let data_producer1 = webrtc_transport1
            .produce_data(data_producer_options1())
            .await
            .expect("Failed to produce data");

        let weak_data_producer1 = data_producer1.downgrade();

        assert!(weak_data_producer1.upgrade().is_some());

        drop(data_producer1);

        assert!(weak_data_producer1.upgrade().is_none());
    });
}

#[test]
fn drop_closes_data_producer() {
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

        drop(data_producer1);

        close_rx.await.expect("Failed to receive close event");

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
