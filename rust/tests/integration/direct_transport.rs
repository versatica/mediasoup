use futures_lite::future;
use hash_hasher::HashedSet;
use mediasoup::prelude::*;
use mediasoup::router::NewTransport;
use parking_lot::Mutex;
use std::env;
use std::num::NonZeroU32;
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Arc;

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

async fn create_vp8_router(worker: &Worker) -> Router {
    worker
        .create_router(RouterOptions::new(vec![RouterRtpCodecCapability::Video {
            mime_type: MimeTypeVideo::Vp8,
            preferred_payload_type: None,
            clock_rate: NonZeroU32::new(90000).unwrap(),
            parameters: RtpCodecParametersParameters::default(),
            rtcp_feedback: vec![],
        }]))
        .await
        .expect("Failed to create router")
}

fn direct_data_producer(data_producer: &DataProducer) -> &DirectDataProducer {
    match data_producer {
        DataProducer::Direct(direct_data_producer) => direct_data_producer,
        _ => panic!("Expected direct data producer"),
    }
}

fn message_to_string(message: &[u8]) -> String {
    String::from_utf8(message.to_vec()).unwrap()
}

#[test]
fn create_direct_transport_succeeds() {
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
                if let NewTransport::Direct(transport) = new_transport {
                    new_transport_ids.lock().push(transport.id());
                }
            }
        });

        let direct_transport = router
            .create_direct_transport({
                let mut direct_transport_options = DirectTransportOptions::default();

                direct_transport_options.max_send_message_size = 1024;
                direct_transport_options.max_receive_message_size = 1024;
                direct_transport_options.app_data = AppData::new(CustomAppData { foo: "bar" });

                direct_transport_options
            })
            .await
            .expect("Failed to create Direct transport");

        let router_dump = router.dump().await.expect("Failed to dump router");

        assert_eq!(router_dump.transport_ids, {
            let mut set = HashedSet::default();
            set.insert(direct_transport.id());
            set
        });

        assert_eq!(*new_transport_ids.lock(), vec![direct_transport.id()]);
        assert!(!direct_transport.closed());
        assert_eq!(
            direct_transport.app_data().downcast_ref::<CustomAppData>(),
            Some(&CustomAppData { foo: "bar" }),
        );

        let dump = direct_transport
            .dump()
            .await
            .expect("Failed to dump Direct transport");

        assert_eq!(dump.id, direct_transport.id());
        assert_eq!(dump.producer_ids, vec![]);
        assert_eq!(dump.consumer_ids, vec![]);
        assert_eq!(dump.data_producer_ids, vec![]);
        assert_eq!(dump.data_consumer_ids, vec![]);
    });
}

#[test]
fn get_stats_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let direct_transport = router
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create Direct transport");

        let stats = direct_transport
            .get_stats()
            .await
            .expect("Failed to get stats on Direct transport");

        let [Stats::Transport(transport_stats)] = stats.as_slice() else {
            panic!("Unexpected stats: {stats:?}");
        };

        assert_eq!(
            transport_stats,
            &TransportStats {
                id: format!("transport-{}", direct_transport.id()),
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
    });
}

#[test]
fn data_producer_send_succeeds() {
    init();

    future::block_on(async move {
        #[derive(Debug, PartialEq)]
        struct CustomAppData {
            foo: &'static str,
        }

        let (_worker, router) = create_worker_and_router().await;

        let direct_transport = router
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create Direct transport");

        let data_producer = direct_transport
            .produce_data({
                let mut options = DataProducerOptions::new_direct();

                options.label = "foo".to_string();
                options.protocol = "bar".to_string();
                options.app_data = AppData::new(CustomAppData { foo: "bar" });

                options
            })
            .await
            .expect("Failed to produce data");

        let data_consumer = direct_transport
            .consume_data(DataConsumerOptions::new_direct(data_producer.id(), None))
            .await
            .expect("Failed to consume data");

        let num_messages: usize = 200;
        let pause_sending_at_message: usize = 10;
        let resume_sending_at_message: usize = 20;
        let pause_receiving_at_message: usize = 40;
        let resume_receiving_at_message: usize = 60;
        let expected_received_num_messages = num_messages
            - (resume_sending_at_message - pause_sending_at_message)
            - (resume_receiving_at_message - pause_receiving_at_message);

        let mut sent_message_bytes: usize = 0;
        let mut effectively_sent_message_bytes: usize = 0;
        let recv_message_bytes = Arc::new(AtomicUsize::new(0));
        let mut num_sent_messages: usize = 0;
        let num_received_messages = Arc::new(AtomicUsize::new(0));
        let (received_tx, received_rx) = async_oneshot::oneshot::<Result<(), String>>();

        let _handler = data_consumer.on_message({
            let received_tx = Mutex::new(Some(received_tx));
            let recv_message_bytes = Arc::clone(&recv_message_bytes);
            let num_received_messages = Arc::clone(&num_received_messages);

            move |message, ppid| {
                num_received_messages.fetch_add(1, Ordering::SeqCst);
                recv_message_bytes.fetch_add(message.len(), Ordering::SeqCst);

                let id: usize = message_to_string(message).parse().unwrap();

                let result = if id == num_messages {
                    Some(Ok(()))
                }
                // PPID of WebRTC DataChannel string.
                else if id < num_messages / 2 && ppid != 51 {
                    Some(Err(format!(
                        "ppid in message with id {id} should be 51 but it is {ppid}"
                    )))
                }
                // PPID of WebRTC DataChannel binary.
                else if id > num_messages / 2 && ppid != 53 {
                    Some(Err(format!(
                        "ppid in message with id {id} should be 53 but it is {ppid}"
                    )))
                } else {
                    None
                };

                if let Some(result) = result {
                    if let Some(mut received_tx) = received_tx.lock().take() {
                        let _ = received_tx.send(result);
                    }
                }
            }
        });

        let direct_data_producer = direct_data_producer(&data_producer);

        while num_sent_messages < num_messages {
            num_sent_messages += 1;

            let id = num_sent_messages;

            if id == pause_sending_at_message {
                data_producer
                    .pause()
                    .await
                    .expect("Failed to pause data producer");
            } else if id == resume_sending_at_message {
                data_producer
                    .resume()
                    .await
                    .expect("Failed to resume data producer");
            } else if id == pause_receiving_at_message {
                data_consumer
                    .pause()
                    .await
                    .expect("Failed to pause data consumer");
            } else if id == resume_receiving_at_message {
                data_consumer
                    .resume()
                    .await
                    .expect("Failed to resume data consumer");
            }

            let content = id.to_string();
            let message_size = content.len();

            // Send string (WebRTC DataChannel string) or binary (WebRTC DataChannel binary).
            if id < num_messages / 2 {
                direct_data_producer.send(content, None, None, None, None)
            } else {
                direct_data_producer.send(content.into_bytes(), None, None, None, None)
            }
            .expect("Failed to send message");

            sent_message_bytes += message_size;

            if !data_producer.paused() && !data_consumer.paused() {
                effectively_sent_message_bytes += message_size;
            }
        }

        if let Err(error) = received_rx.await.expect("Failed to receive all messages") {
            panic!("{error}");
        }

        assert_eq!(num_sent_messages, num_messages);
        assert_eq!(
            num_received_messages.load(Ordering::SeqCst),
            expected_received_num_messages
        );
        assert_eq!(
            recv_message_bytes.load(Ordering::SeqCst),
            effectively_sent_message_bytes
        );

        let data_producer_stats = data_producer
            .get_stats()
            .await
            .expect("Failed to get stats on data producer");

        assert_eq!(data_producer_stats.len(), 1);
        assert_eq!(
            data_producer_stats[0],
            DataProducerStats {
                id: data_producer_stats[0].id.clone(),
                timestamp: data_producer_stats[0].timestamp,
                label: data_producer.label().clone(),
                protocol: data_producer.protocol().clone(),
                sctp_stream_id: None,
                sctp_state: None,
                messages_received: num_messages as u64,
                bytes_received: sent_message_bytes as u64,
            }
        );

        let data_consumer_stats = data_consumer
            .get_stats()
            .await
            .expect("Failed to get stats on data consumer");

        assert_eq!(data_consumer_stats.len(), 1);
        assert_eq!(
            data_consumer_stats[0],
            DataConsumerStats {
                id: data_consumer_stats[0].id.clone(),
                timestamp: data_consumer_stats[0].timestamp,
                label: data_consumer.label().clone(),
                protocol: data_consumer.protocol().clone(),
                sctp_stream_id: None,
                sctp_state: None,
                messages_sent: expected_received_num_messages as u64,
                bytes_sent: recv_message_bytes.load(Ordering::SeqCst) as u64,
                buffered_amount: 0,
            }
        );
    });
}

#[test]
fn data_producer_send_with_subchannels_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let direct_transport = router
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create Direct transport");

        let data_producer = direct_transport
            .produce_data(DataProducerOptions::new_direct())
            .await
            .expect("Failed to produce data");

        let data_consumer1 = direct_transport
            .consume_data(DataConsumerOptions::new_direct(
                data_producer.id(),
                Some(vec![1, 11, 666]),
            ))
            .await
            .expect("Failed to consume data");

        let data_consumer2 = direct_transport
            .consume_data(DataConsumerOptions::new_direct(
                data_producer.id(),
                Some(vec![2, 22, 666]),
            ))
            .await
            .expect("Failed to consume data");

        let expected_received_num_messages1: usize = 7;
        let expected_received_num_messages2: usize = 5;
        let received_messages1 = Arc::new(Mutex::new(Vec::<String>::new()));
        let received_messages2 = Arc::new(Mutex::new(Vec::<String>::new()));
        let (received_tx, received_rx) = async_oneshot::oneshot::<()>();
        let received_tx = Arc::new(Mutex::new(Some(received_tx)));
        let mut handlers = Vec::new();

        for (data_consumer, own_received_messages) in [
            (&data_consumer1, &received_messages1),
            (&data_consumer2, &received_messages2),
        ] {
            handlers.push(data_consumer.on_message({
                let own_received_messages = Arc::clone(own_received_messages);
                let received_messages1 = Arc::clone(&received_messages1);
                let received_messages2 = Arc::clone(&received_messages2);
                let received_tx = Arc::clone(&received_tx);

                move |message, _ppid| {
                    own_received_messages
                        .lock()
                        .push(message_to_string(message));

                    if received_messages1.lock().len() == expected_received_num_messages1
                        && received_messages2.lock().len() == expected_received_num_messages2
                    {
                        if let Some(mut received_tx) = received_tx.lock().take() {
                            let _ = received_tx.send(());
                        }
                    }
                }
            }));
        }

        let direct_data_producer = direct_data_producer(&data_producer);
        let send = |message: &'static str,
                    subchannels: Option<Vec<u16>>,
                    required_subchannel: Option<u16>| {
            direct_data_producer
                .send(message, None, subchannels, required_subchannel, None)
                .expect("Failed to send message");
        };

        // Must be received by data_consumer1 and data_consumer2.
        send("both", None, None);

        // Must be received by data_consumer1 and data_consumer2.
        send("both", Some(vec![1, 2]), None);

        // Must be received by data_consumer1 and data_consumer2.
        send("both", Some(vec![11, 22, 33]), Some(666));

        // Must not be received by neither data_consumer1 nor data_consumer2.
        send("none", Some(vec![3]), Some(666));

        // Must not be received by neither data_consumer1 nor data_consumer2.
        send("none", Some(vec![666]), Some(3));

        // Must be received by data_consumer1.
        send("dc1", Some(vec![1]), None);

        // Must be received by data_consumer1.
        send("dc1", Some(vec![11]), Some(1));

        // Must be received by data_consumer1.
        send("dc1", Some(vec![666]), Some(11));

        // Must be received by data_consumer2.
        send("dc2", Some(vec![666]), Some(2));

        // Make data_consumer2 also subscribe to subchannel 1.
        let mut subchannels = data_consumer2.subchannels();

        subchannels.push(1);

        data_consumer2
            .set_subchannels(subchannels)
            .await
            .expect("Failed to set subchannels");

        // Must be received by data_consumer1 and data_consumer2.
        send("both", Some(vec![1]), Some(666));

        received_rx.await.expect("Failed to receive all messages");

        let received_messages1 = received_messages1.lock().clone();
        let received_messages2 = received_messages2.lock().clone();

        assert_eq!(received_messages1.len(), expected_received_num_messages1);
        assert_eq!(received_messages2.len(), expected_received_num_messages2);

        for message in &received_messages1 {
            assert!(["both", "dc1"].contains(&message.as_str()));
            assert!(!["dc2"].contains(&message.as_str()));
        }

        for message in &received_messages2 {
            assert!(["both", "dc2"].contains(&message.as_str()));
            assert!(!["dc1"].contains(&message.as_str()));
        }
    });
}

#[test]
fn data_producer_send_with_non_webrtc_ppid_succeeds() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let direct_transport = router
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create Direct transport");

        let data_producer = direct_transport
            .produce_data(DataProducerOptions::new_direct())
            .await
            .expect("Failed to produce data");

        let data_consumer = direct_transport
            .consume_data(DataConsumerOptions::new_direct(data_producer.id(), None))
            .await
            .expect("Failed to consume data");

        let (received_tx, received_rx) = async_oneshot::oneshot::<(Vec<u8>, u32)>();

        let _handler = data_consumer.on_message({
            let received_tx = Mutex::new(Some(received_tx));

            move |message, ppid| {
                if let Some(mut received_tx) = received_tx.lock().take() {
                    let _ = received_tx.send((message.to_vec(), ppid));
                }
            }
        });

        direct_data_producer(&data_producer)
            .send(&b"hello"[..], Some(4242), None, None, None)
            .expect("Failed to send message");

        let (message, ppid) = received_rx.await.expect("Failed to receive message");

        assert_eq!(message, b"hello");
        assert_eq!(ppid, 4242);
    });
}

#[test]
fn produce_removes_bwe_stuff_from_rtp_parameters() {
    init();

    future::block_on(async move {
        let (worker, _router) = create_worker_and_router().await;
        let router = create_vp8_router(&worker).await;

        let direct_transport = router
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create Direct transport");

        let producer = direct_transport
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
    });
}

#[test]
fn consume_removes_bwe_stuff_from_rtp_parameters() {
    init();

    future::block_on(async move {
        let (worker, _router) = create_worker_and_router().await;
        let router = create_vp8_router(&worker).await;

        let direct_transport = router
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create Direct transport");

        let producer = direct_transport
            .produce(ProducerOptions::new(
                MediaKind::Video,
                RtpParameters {
                    mid: Some("VIDEO".to_string()),
                    codecs: vec![RtpCodecParameters::Video {
                        mime_type: MimeTypeVideo::Vp8,
                        payload_type: 112,
                        clock_rate: NonZeroU32::new(90000).unwrap(),
                        parameters: RtpCodecParametersParameters::default(),
                        rtcp_feedback: vec![RtcpFeedback::NackPli],
                    }],
                    header_extensions: vec![],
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

        // Consume with the full Router RTP capabilities, which do include the BWE header
        // extensions and RTCP feedback.
        let consumer = direct_transport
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
fn weak() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let direct_transport = router
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create Direct transport");

        let weak_direct_transport = direct_transport.downgrade();

        assert!(weak_direct_transport.upgrade().is_some());

        drop(direct_transport);

        assert!(weak_direct_transport.upgrade().is_none());
    });
}

#[test]
fn drop_closes_direct_transport() {
    init();

    future::block_on(async move {
        let (_worker, router) = create_worker_and_router().await;

        let direct_transport = router
            .create_direct_transport(DirectTransportOptions::default())
            .await
            .expect("Failed to create Direct transport");

        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _handler = direct_transport.on_close(Box::new(move || {
            let _ = close_tx.send(());
        }));

        drop(direct_transport);

        close_rx.await.expect("Failed to receive close event");

        let router_dump = router.dump().await.expect("Failed to dump router");

        assert_eq!(router_dump.transport_ids, HashedSet::default());
    });
}
