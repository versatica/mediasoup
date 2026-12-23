use futures_lite::future;
use hash_hasher::HashedSet;
use mediasoup::prelude::*;
use parking_lot::Mutex;
use std::env;
use std::net::{IpAddr, Ipv4Addr};
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Arc;

struct Context {
    _worker: Worker,
    router: Router,
    _webrtc_transport1: WebRtcTransport,
    webrtc_transport2: WebRtcTransport,
    direct_transport: DirectTransport,
    sctp_data_producer: DataProducer,
    direct_data_producer: DataProducer,
}

fn init() {
    let mut builder = env_logger::builder();

    if env::var(env_logger::DEFAULT_FILTER_ENV).is_err() {
        builder.filter_level(log::LevelFilter::Off);
    }

    let _ = builder.is_test(true).try_init();
}

fn sctp_data_producer_options() -> DataProducerOptions {
    let mut options = DataProducerOptions::new_sctp(
        SctpStreamParameters::new_unordered_with_life_time(12345, 5000),
    );

    options.label = "foo".to_string();
    options.protocol = "bar".to_string();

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

async fn create_context() -> Context {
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

    let direct_transport = router
        .create_direct_transport(DirectTransportOptions::default())
        .await
        .expect("Failed to create Direct transport");

    let sctp_data_producer = webrtc_transport1
        .produce_data(sctp_data_producer_options())
        .await
        .expect("Failed to produce data");

    let direct_data_producer = direct_transport
        .produce_data(DataProducerOptions::new_direct())
        .await
        .expect("Failed to produce data");

    Context {
        _worker: worker,
        router,
        _webrtc_transport1: webrtc_transport1,
        webrtc_transport2,
        direct_transport,
        sctp_data_producer,
        direct_data_producer,
    }
}

fn sorted(mut subchannels: Vec<u16>) -> Vec<u16> {
    subchannels.sort_unstable();

    subchannels
}

#[test]
fn consume_data_succeeds() {
    #[derive(Debug, PartialEq)]
    struct CustomAppData {
        baz: &'static str,
    }

    init();

    future::block_on(async move {
        let ctx = create_context().await;
        let new_data_consumer_ids = Arc::new(Mutex::new(Vec::<DataConsumerId>::new()));

        let _handler = ctx.webrtc_transport2.on_new_data_consumer(Arc::new({
            let new_data_consumer_ids = Arc::clone(&new_data_consumer_ids);

            move |data_consumer| {
                new_data_consumer_ids.lock().push(data_consumer.id());
            }
        }));

        let data_consumer = ctx
            .webrtc_transport2
            .consume_data({
                let mut options = DataConsumerOptions::new_sctp(ctx.sctp_data_producer.id());

                options.max_packet_life_time = Some(4000);
                // Duplicated values will be discarded.
                options.subchannels = Some(vec![0, 1, 1, 1, 2, 65535, 100]);
                options.app_data = AppData::new(CustomAppData { baz: "LOL" });

                options
            })
            .await
            .expect("Failed to consume data");

        assert_eq!(*new_data_consumer_ids.lock(), vec![data_consumer.id()]);
        assert_eq!(
            data_consumer.data_producer_id(),
            ctx.sctp_data_producer.id()
        );
        assert!(!data_consumer.closed());
        assert_eq!(data_consumer.r#type(), DataConsumerType::Sctp);

        let sctp_stream_parameters = data_consumer
            .sctp_stream_parameters()
            .expect("Missing SCTP stream parameters");

        assert!(!sctp_stream_parameters.ordered());
        assert_eq!(sctp_stream_parameters.max_packet_life_time(), Some(4000));
        assert_eq!(sctp_stream_parameters.max_retransmits(), None);
        assert_eq!(data_consumer.label(), "foo");
        assert_eq!(data_consumer.protocol(), "bar");
        assert!(!data_consumer.paused());
        assert_eq!(
            sorted(data_consumer.subchannels()),
            vec![0, 1, 2, 100, 65535]
        );
        assert_eq!(
            data_consumer.app_data().downcast_ref::<CustomAppData>(),
            Some(&CustomAppData { baz: "LOL" }),
        );

        let router_dump = ctx.router.dump().await.expect("Failed to dump router");

        assert_eq!(
            router_dump
                .map_data_producer_id_data_consumer_ids
                .get(&ctx.sctp_data_producer.id()),
            Some(&[data_consumer.id()].into_iter().collect())
        );
        assert_eq!(
            router_dump
                .map_data_consumer_id_data_producer_id
                .get(&data_consumer.id()),
            Some(&ctx.sctp_data_producer.id())
        );

        let webrtc_transport2_dump = ctx
            .webrtc_transport2
            .dump()
            .await
            .expect("Failed to dump WebRTC transport");

        assert_eq!(webrtc_transport2_dump.id, ctx.webrtc_transport2.id());
        assert_eq!(webrtc_transport2_dump.data_producer_ids, vec![]);
        assert_eq!(
            webrtc_transport2_dump.data_consumer_ids,
            vec![data_consumer.id()]
        );
    });
}

#[test]
fn consume_data_with_unknown_data_producer_id_fails() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        assert!(matches!(
            ctx.webrtc_transport2
                .consume_data(DataConsumerOptions::new_sctp(DataProducerId::new()))
                .await,
            Err(ConsumeDataError::DataProducerNotFound(_))
        ));
    });
}

#[test]
fn consume_data_with_max_retransmits_replaces_data_producer_max_packet_life_time() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let data_consumer = ctx
            .webrtc_transport2
            .consume_data({
                let mut options = DataConsumerOptions::new_sctp(ctx.sctp_data_producer.id());

                options.max_retransmits = Some(2);

                options
            })
            .await
            .expect("Failed to consume data");

        let sctp_stream_parameters = data_consumer
            .sctp_stream_parameters()
            .expect("Missing SCTP stream parameters");

        assert!(!sctp_stream_parameters.ordered());
        assert_eq!(sctp_stream_parameters.max_packet_life_time(), None);
        assert_eq!(sctp_stream_parameters.max_retransmits(), Some(2));
    });
}

#[test]
fn dump_succeeds() {
    #[derive(Debug, PartialEq)]
    struct CustomAppData {
        baz: &'static str,
    }

    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let data_consumer = ctx
            .webrtc_transport2
            .consume_data({
                let mut options = DataConsumerOptions::new_sctp(ctx.sctp_data_producer.id());

                options.ordered = Some(true);
                // Duplicated values will be discarded.
                options.subchannels = Some(vec![0, 1, 1, 1, 2, 65535, 100]);
                options.app_data = AppData::new(CustomAppData { baz: "LOL" });

                options
            })
            .await
            .expect("Failed to consume data");

        let dump = data_consumer
            .dump()
            .await
            .expect("Failed to dump data consumer");

        assert_eq!(dump.id, data_consumer.id());
        assert_eq!(dump.data_producer_id, data_consumer.data_producer_id());
        assert_eq!(dump.r#type, DataConsumerType::Sctp);

        let sctp_stream_parameters = dump
            .sctp_stream_parameters
            .expect("Missing SCTP stream parameters");

        assert_eq!(
            sctp_stream_parameters.stream_id(),
            data_consumer
                .sctp_stream_parameters()
                .expect("Missing SCTP stream parameters")
                .stream_id()
        );
        assert!(sctp_stream_parameters.ordered());
        assert_eq!(sctp_stream_parameters.max_packet_life_time(), None);
        assert_eq!(sctp_stream_parameters.max_retransmits(), None);
        assert_eq!(dump.label, "foo");
        assert_eq!(dump.protocol, "bar");
        assert!(!dump.paused);
        assert!(!dump.data_producer_paused);
        assert_eq!(sorted(dump.subchannels), vec![0, 1, 2, 100, 65535]);
        assert_eq!(dump.buffered_amount, 0);
        // Default per stream buffered amount threshold is 1024.
        assert_eq!(dump.buffered_amount_low_threshold, 1024);
    });
}

#[test]
fn get_stats_succeeds() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let data_consumer = ctx
            .webrtc_transport2
            .consume_data(DataConsumerOptions::new_sctp(ctx.sctp_data_producer.id()))
            .await
            .expect("Failed to consume data");

        let stats = data_consumer
            .get_stats()
            .await
            .expect("Failed to get stats on data consumer");

        assert_eq!(stats.len(), 1);
        assert_eq!(
            stats[0],
            DataConsumerStats {
                id: stats[0].id.clone(),
                timestamp: stats[0].timestamp,
                label: data_consumer.label().clone(),
                protocol: data_consumer.protocol().clone(),
                sctp_stream_id: data_consumer
                    .sctp_stream_parameters()
                    .map(|sctp_stream_parameters| sctp_stream_parameters.stream_id()),
                sctp_state: ctx.webrtc_transport2.sctp_state(),
                messages_sent: 0,
                bytes_sent: 0,
                buffered_amount: 0,
            }
        );
    });
}

#[test]
fn set_subchannels_succeeds() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let data_consumer = ctx
            .webrtc_transport2
            .consume_data(DataConsumerOptions::new_sctp(ctx.sctp_data_producer.id()))
            .await
            .expect("Failed to consume data");

        data_consumer
            .set_subchannels(vec![999, 999, 998])
            .await
            .expect("Failed to set subchannels");

        assert_eq!(sorted(data_consumer.subchannels()), vec![998, 999]);
    });
}

#[test]
fn add_subchannel_and_remove_subchannel_succeed() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let data_consumer = ctx
            .webrtc_transport2
            .consume_data(DataConsumerOptions::new_sctp(ctx.sctp_data_producer.id()))
            .await
            .expect("Failed to consume data");

        data_consumer
            .set_subchannels(vec![])
            .await
            .expect("Failed to set subchannels");

        assert_eq!(data_consumer.subchannels(), Vec::<u16>::new());

        data_consumer
            .add_subchannel(5)
            .await
            .expect("Failed to add subchannel");

        assert_eq!(sorted(data_consumer.subchannels()), vec![5]);

        data_consumer
            .add_subchannel(10)
            .await
            .expect("Failed to add subchannel");

        assert_eq!(sorted(data_consumer.subchannels()), vec![5, 10]);

        data_consumer
            .add_subchannel(5)
            .await
            .expect("Failed to add subchannel");

        assert_eq!(sorted(data_consumer.subchannels()), vec![5, 10]);

        data_consumer
            .remove_subchannel(666)
            .await
            .expect("Failed to remove subchannel");

        assert_eq!(sorted(data_consumer.subchannels()), vec![5, 10]);

        data_consumer
            .remove_subchannel(5)
            .await
            .expect("Failed to remove subchannel");

        assert_eq!(sorted(data_consumer.subchannels()), vec![10]);

        data_consumer
            .set_subchannels(vec![])
            .await
            .expect("Failed to set subchannels");

        assert_eq!(data_consumer.subchannels(), Vec::<u16>::new());
    });
}

#[test]
fn set_buffered_amount_low_threshold_succeeds() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let data_consumer = ctx
            .webrtc_transport2
            .consume_data(DataConsumerOptions::new_sctp(ctx.sctp_data_producer.id()))
            .await
            .expect("Failed to consume data");

        let DataConsumer::Regular(regular_data_consumer) = &data_consumer else {
            panic!("Expected regular data consumer");
        };

        // Default SCTP per stream send queue limit is 2000000.
        regular_data_consumer
            .set_buffered_amount_low_threshold(1999999)
            .await
            .expect("Failed to set buffered amount low threshold");

        let dump = data_consumer
            .dump()
            .await
            .expect("Failed to dump data consumer");

        assert_eq!(dump.buffered_amount_low_threshold, 1999999);
    });
}

#[test]
fn set_buffered_amount_low_threshold_with_wrong_threshold_fails() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let data_consumer = ctx
            .webrtc_transport2
            .consume_data(DataConsumerOptions::new_sctp(ctx.sctp_data_producer.id()))
            .await
            .expect("Failed to consume data");

        let DataConsumer::Regular(regular_data_consumer) = &data_consumer else {
            panic!("Expected regular data consumer");
        };

        // Default SCTP per stream send queue limit is 2000000.
        assert!(matches!(
            regular_data_consumer
                .set_buffered_amount_low_threshold(2000000)
                .await,
            Err(RequestError::TypeError { .. })
        ));

        let dump = data_consumer
            .dump()
            .await
            .expect("Failed to dump data consumer");

        // Default per stream buffered amount threshold is 1024.
        assert_eq!(dump.buffered_amount_low_threshold, 1024);
    });
}

#[test]
fn consume_data_from_a_direct_data_producer_succeeds() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;
        let new_data_consumer_ids = Arc::new(Mutex::new(Vec::<DataConsumerId>::new()));

        let _handler = ctx.webrtc_transport2.on_new_data_consumer(Arc::new({
            let new_data_consumer_ids = Arc::clone(&new_data_consumer_ids);

            move |data_consumer| {
                new_data_consumer_ids.lock().push(data_consumer.id());
            }
        }));

        let data_consumer = ctx
            .webrtc_transport2
            .consume_data(DataConsumerOptions::new_sctp(ctx.direct_data_producer.id()))
            .await
            .expect("Failed to consume data");

        assert_eq!(*new_data_consumer_ids.lock(), vec![data_consumer.id()]);
        assert_eq!(
            data_consumer.data_producer_id(),
            ctx.direct_data_producer.id()
        );
        assert!(!data_consumer.closed());
        assert_eq!(data_consumer.r#type(), DataConsumerType::Sctp);

        let sctp_stream_parameters = data_consumer
            .sctp_stream_parameters()
            .expect("Missing SCTP stream parameters");

        assert!(sctp_stream_parameters.ordered());
        assert_eq!(sctp_stream_parameters.max_packet_life_time(), None);
        assert_eq!(sctp_stream_parameters.max_retransmits(), None);
        assert_eq!(data_consumer.label(), "");
        assert_eq!(data_consumer.protocol(), "");
        assert!(!data_consumer.paused());
        assert_eq!(data_consumer.subchannels(), Vec::<u16>::new());
        assert!(data_consumer.app_data().downcast_ref::<()>().is_some());

        let router_dump = ctx.router.dump().await.expect("Failed to dump router");

        assert_eq!(
            router_dump
                .map_data_producer_id_data_consumer_ids
                .get(&ctx.direct_data_producer.id()),
            Some(&[data_consumer.id()].into_iter().collect())
        );
        assert_eq!(
            router_dump
                .map_data_consumer_id_data_producer_id
                .get(&data_consumer.id()),
            Some(&ctx.direct_data_producer.id())
        );

        let webrtc_transport2_dump = ctx
            .webrtc_transport2
            .dump()
            .await
            .expect("Failed to dump WebRTC transport");

        assert_eq!(webrtc_transport2_dump.id, ctx.webrtc_transport2.id());
        assert_eq!(webrtc_transport2_dump.data_producer_ids, vec![]);
        assert_eq!(
            webrtc_transport2_dump.data_consumer_ids,
            vec![data_consumer.id()]
        );
    });
}

#[test]
fn dump_consuming_from_a_direct_data_producer_succeeds() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let data_consumer = ctx
            .webrtc_transport2
            .consume_data({
                let mut options = DataConsumerOptions::new_sctp(ctx.direct_data_producer.id());

                options.ordered = Some(false);
                options.max_retransmits = Some(2);
                options.subchannels = Some(vec![0, 1]);

                options
            })
            .await
            .expect("Failed to consume data");

        let dump = data_consumer
            .dump()
            .await
            .expect("Failed to dump data consumer");

        assert_eq!(dump.id, data_consumer.id());
        assert_eq!(dump.data_producer_id, data_consumer.data_producer_id());
        assert_eq!(dump.r#type, DataConsumerType::Sctp);

        let sctp_stream_parameters = dump
            .sctp_stream_parameters
            .expect("Missing SCTP stream parameters");

        assert_eq!(
            sctp_stream_parameters.stream_id(),
            data_consumer
                .sctp_stream_parameters()
                .expect("Missing SCTP stream parameters")
                .stream_id()
        );
        assert!(!sctp_stream_parameters.ordered());
        assert_eq!(sctp_stream_parameters.max_packet_life_time(), None);
        assert_eq!(sctp_stream_parameters.max_retransmits(), Some(2));
        assert_eq!(dump.label, "");
        assert_eq!(dump.protocol, "");
        assert!(!dump.paused);
        assert!(!dump.data_producer_paused);
        assert_eq!(sorted(dump.subchannels), vec![0, 1]);
    });
}

#[test]
fn consume_data_on_a_direct_transport_succeeds() {
    #[derive(Debug, PartialEq)]
    struct CustomAppData {
        hehe: &'static str,
    }

    init();

    future::block_on(async move {
        let ctx = create_context().await;
        let new_data_consumer_ids = Arc::new(Mutex::new(Vec::<DataConsumerId>::new()));

        let _handler = ctx.direct_transport.on_new_data_consumer(Arc::new({
            let new_data_consumer_ids = Arc::clone(&new_data_consumer_ids);

            move |data_consumer| {
                new_data_consumer_ids.lock().push(data_consumer.id());
            }
        }));

        let data_consumer = ctx
            .direct_transport
            .consume_data({
                let mut options =
                    DataConsumerOptions::new_direct(ctx.sctp_data_producer.id(), None);

                options.paused = true;
                options.app_data = AppData::new(CustomAppData { hehe: "HEHE" });

                options
            })
            .await
            .expect("Failed to consume data");

        assert_eq!(*new_data_consumer_ids.lock(), vec![data_consumer.id()]);
        assert_eq!(
            data_consumer.data_producer_id(),
            ctx.sctp_data_producer.id()
        );
        assert!(!data_consumer.closed());
        assert_eq!(data_consumer.r#type(), DataConsumerType::Direct);
        assert_eq!(data_consumer.sctp_stream_parameters(), None);
        assert_eq!(data_consumer.label(), "foo");
        assert_eq!(data_consumer.protocol(), "bar");
        assert!(data_consumer.paused());
        assert_eq!(
            data_consumer.app_data().downcast_ref::<CustomAppData>(),
            Some(&CustomAppData { hehe: "HEHE" }),
        );

        let direct_transport_dump = ctx
            .direct_transport
            .dump()
            .await
            .expect("Failed to dump Direct transport");

        assert_eq!(direct_transport_dump.id, ctx.direct_transport.id());
        assert_eq!(
            direct_transport_dump.data_producer_ids,
            vec![ctx.direct_data_producer.id()]
        );
        assert_eq!(
            direct_transport_dump.data_consumer_ids,
            vec![data_consumer.id()]
        );
    });
}

#[test]
fn dump_on_a_direct_transport_succeeds() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let data_consumer = ctx
            .direct_transport
            .consume_data({
                let mut options =
                    DataConsumerOptions::new_direct(ctx.sctp_data_producer.id(), None);

                options.paused = true;

                options
            })
            .await
            .expect("Failed to consume data");

        let dump = data_consumer
            .dump()
            .await
            .expect("Failed to dump data consumer");

        assert_eq!(dump.id, data_consumer.id());
        assert_eq!(dump.data_producer_id, data_consumer.data_producer_id());
        assert_eq!(dump.r#type, DataConsumerType::Direct);
        assert_eq!(dump.sctp_stream_parameters, None);
        assert_eq!(dump.label, "foo");
        assert_eq!(dump.protocol, "bar");
        assert!(dump.paused);
        assert_eq!(dump.subchannels, Vec::<u16>::new());
    });
}

#[test]
fn get_stats_on_a_direct_transport_succeeds() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let data_consumer = ctx
            .direct_transport
            .consume_data(DataConsumerOptions::new_direct(
                ctx.sctp_data_producer.id(),
                None,
            ))
            .await
            .expect("Failed to consume data");

        let stats = data_consumer
            .get_stats()
            .await
            .expect("Failed to get stats on data consumer");

        assert_eq!(stats.len(), 1);
        assert_eq!(
            stats[0],
            DataConsumerStats {
                id: stats[0].id.clone(),
                timestamp: stats[0].timestamp,
                label: data_consumer.label().clone(),
                protocol: data_consumer.protocol().clone(),
                sctp_stream_id: None,
                sctp_state: None,
                messages_sent: 0,
                bytes_sent: 0,
                buffered_amount: 0,
            }
        );
    });
}

#[test]
fn pause_and_resume_succeed() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let data_consumer = ctx
            .webrtc_transport2
            .consume_data(DataConsumerOptions::new_sctp(ctx.sctp_data_producer.id()))
            .await
            .expect("Failed to consume data");

        let pause_count = Arc::new(AtomicUsize::new(0));
        let resume_count = Arc::new(AtomicUsize::new(0));

        let _pause_handler = data_consumer.on_pause({
            let pause_count = Arc::clone(&pause_count);

            move || {
                pause_count.fetch_add(1, Ordering::SeqCst);
            }
        });
        let _resume_handler = data_consumer.on_resume({
            let resume_count = Arc::clone(&resume_count);

            move || {
                resume_count.fetch_add(1, Ordering::SeqCst);
            }
        });

        data_consumer
            .pause()
            .await
            .expect("Failed to pause data consumer");

        assert!(data_consumer.paused());
        assert!(
            data_consumer
                .dump()
                .await
                .expect("Failed to dump data consumer")
                .paused
        );

        data_consumer
            .resume()
            .await
            .expect("Failed to resume data consumer");

        assert!(!data_consumer.paused());
        assert!(
            !data_consumer
                .dump()
                .await
                .expect("Failed to dump data consumer")
                .paused
        );

        // Even if we don't await for pause()/resume() completion, the data consumer must fire
        // on_pause and on_resume if state was the opposite.
        let ((((r1, r2), (r3, r4)), r5), r6) = future::zip(
            future::zip(
                future::zip(
                    future::zip(data_consumer.pause(), data_consumer.resume()),
                    future::zip(data_consumer.pause(), data_consumer.pause()),
                ),
                data_consumer.pause(),
            ),
            data_consumer.resume(),
        )
        .await;

        for result in [r1, r2, r3, r4, r5, r6] {
            result.expect("Failed to pause or resume data consumer");
        }

        assert_eq!(pause_count.load(Ordering::SeqCst), 3);
        assert_eq!(resume_count.load(Ordering::SeqCst), 3);
    });
}

#[test]
fn data_producer_pause_and_resume_emit_events() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let data_consumer = ctx
            .webrtc_transport2
            .consume_data(DataConsumerOptions::new_sctp(ctx.sctp_data_producer.id()))
            .await
            .expect("Failed to consume data");

        let events = Arc::new(Mutex::new(Vec::<&'static str>::new()));
        let (resume_tx, resume_rx) = async_oneshot::oneshot::<()>();

        let _resume_handler = data_consumer.on_resume({
            let events = Arc::clone(&events);
            let resume_tx = Mutex::new(Some(resume_tx));

            move || {
                events.lock().push("resume");

                if let Some(mut resume_tx) = resume_tx.lock().take() {
                    let _ = resume_tx.send(());
                }
            }
        });
        let _pause_handler = data_consumer.on_pause({
            let events = Arc::clone(&events);

            move || {
                events.lock().push("pause");
            }
        });

        let (pause_result, resume_result) = future::zip(
            ctx.sctp_data_producer.pause(),
            ctx.sctp_data_producer.resume(),
        )
        .await;

        pause_result.expect("Failed to pause data producer");
        resume_result.expect("Failed to resume data producer");

        // Must also wait for the corresponding events in the data consumer.
        resume_rx.await.expect("Failed to receive resume event");

        assert_eq!(*events.lock(), vec!["pause", "resume"]);
        assert!(!data_consumer.paused());
    });
}

#[test]
fn resume_does_not_emit_resume_if_data_producer_is_paused() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let data_consumer = ctx
            .webrtc_transport2
            .consume_data(DataConsumerOptions::new_sctp(ctx.sctp_data_producer.id()))
            .await
            .expect("Failed to consume data");

        let resume_count = Arc::new(AtomicUsize::new(0));
        let (data_producer_pause_tx, data_producer_pause_rx) = async_oneshot::oneshot::<()>();
        let (data_producer_resume_tx, data_producer_resume_rx) = async_oneshot::oneshot::<()>();

        let _resume_handler = data_consumer.on_resume({
            let resume_count = Arc::clone(&resume_count);

            move || {
                resume_count.fetch_add(1, Ordering::SeqCst);
            }
        });
        let _data_producer_pause_handler = data_consumer.on_data_producer_pause({
            let data_producer_pause_tx = Mutex::new(Some(data_producer_pause_tx));

            move || {
                if let Some(mut data_producer_pause_tx) = data_producer_pause_tx.lock().take() {
                    let _ = data_producer_pause_tx.send(());
                }
            }
        });
        let _data_producer_resume_handler = data_consumer.on_data_producer_resume({
            let data_producer_resume_tx = Mutex::new(Some(data_producer_resume_tx));

            move || {
                if let Some(mut data_producer_resume_tx) = data_producer_resume_tx.lock().take() {
                    let _ = data_producer_resume_tx.send(());
                }
            }
        });

        data_consumer
            .pause()
            .await
            .expect("Failed to pause data consumer");

        ctx.sctp_data_producer
            .pause()
            .await
            .expect("Failed to pause data producer");

        data_producer_pause_rx
            .await
            .expect("Failed to receive data_producer_pause event");

        // The DataProducer is still paused, so the DataConsumer does not start sending.
        data_consumer
            .resume()
            .await
            .expect("Failed to resume data consumer");

        assert!(!data_consumer.paused());
        assert!(data_consumer.data_producer_paused());
        assert_eq!(resume_count.load(Ordering::SeqCst), 0);

        ctx.sctp_data_producer
            .resume()
            .await
            .expect("Failed to resume data producer");

        data_producer_resume_rx
            .await
            .expect("Failed to receive data_producer_resume event");

        assert!(!data_consumer.data_producer_paused());
        assert_eq!(resume_count.load(Ordering::SeqCst), 1);
    });
}

#[test]
fn pause_and_resume_handlers_can_call_paused() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let data_consumer = ctx
            .webrtc_transport2
            .consume_data(DataConsumerOptions::new_sctp(ctx.sctp_data_producer.id()))
            .await
            .expect("Failed to consume data");

        let paused_in_handlers = Arc::new(Mutex::new(Vec::<bool>::new()));

        let _pause_handler = data_consumer.on_pause({
            let paused_in_handlers = Arc::clone(&paused_in_handlers);
            let data_consumer = data_consumer.downgrade();

            move || {
                if let Some(data_consumer) = data_consumer.upgrade() {
                    paused_in_handlers.lock().push(data_consumer.paused());
                }
            }
        });
        let _resume_handler = data_consumer.on_resume({
            let paused_in_handlers = Arc::clone(&paused_in_handlers);
            let data_consumer = data_consumer.downgrade();

            move || {
                if let Some(data_consumer) = data_consumer.upgrade() {
                    paused_in_handlers.lock().push(data_consumer.paused());
                }
            }
        });

        data_consumer
            .pause()
            .await
            .expect("Failed to pause data consumer");

        data_consumer
            .resume()
            .await
            .expect("Failed to resume data consumer");

        assert_eq!(*paused_in_handlers.lock(), vec![true, false]);
    });
}

#[test]
fn weak() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let data_consumer = ctx
            .webrtc_transport2
            .consume_data(DataConsumerOptions::new_sctp(ctx.sctp_data_producer.id()))
            .await
            .expect("Failed to consume data");

        let weak_data_consumer = data_consumer.downgrade();

        assert!(weak_data_consumer.upgrade().is_some());

        drop(data_consumer);

        assert!(weak_data_consumer.upgrade().is_none());
    });
}

#[test]
fn drop_closes_data_consumer() {
    init();

    future::block_on(async move {
        let ctx = create_context().await;

        let data_consumer = ctx
            .webrtc_transport2
            .consume_data(DataConsumerOptions::new_sctp(ctx.sctp_data_producer.id()))
            .await
            .expect("Failed to consume data");

        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _handler = data_consumer.on_close(move || {
            let _ = close_tx.send(());
        });

        drop(data_consumer);

        close_rx.await.expect("Failed to receive close event");

        let router_dump = ctx.router.dump().await.expect("Failed to dump router");

        assert_eq!(
            router_dump
                .map_data_producer_id_data_consumer_ids
                .get(&ctx.sctp_data_producer.id()),
            Some(&HashedSet::default())
        );
        assert!(router_dump.map_data_consumer_id_data_producer_id.is_empty());

        let webrtc_transport2_dump = ctx
            .webrtc_transport2
            .dump()
            .await
            .expect("Failed to dump WebRTC transport");

        assert_eq!(webrtc_transport2_dump.id, ctx.webrtc_transport2.id());
        assert_eq!(webrtc_transport2_dump.data_producer_ids, vec![]);
        assert_eq!(webrtc_transport2_dump.data_consumer_ids, vec![]);
    });
}
