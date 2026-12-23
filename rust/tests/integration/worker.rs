use futures_lite::future;
use mediasoup::prelude::*;
use parking_lot::Mutex;
use std::env;
use std::sync::Arc;

fn init() {
    let mut builder = env_logger::builder();

    if env::var(env_logger::DEFAULT_FILTER_ENV).is_err() {
        builder.filter_level(log::LevelFilter::Off);
    }

    let _ = builder.is_test(true).try_init();
}

#[test]
fn create_worker_succeeds() {
    init();

    future::block_on(async move {
        #[derive(Debug, PartialEq)]
        struct CustomAppData {
            foo: u32,
        }

        let worker_manager = WorkerManager::new();
        let new_worker_ids = Arc::new(Mutex::new(Vec::<WorkerId>::new()));

        let _handler = worker_manager.on_new_worker({
            let new_worker_ids = Arc::clone(&new_worker_ids);

            move |worker| {
                new_worker_ids.lock().push(worker.id());
            }
        });

        let worker1 = worker_manager
            .create_worker(WorkerSettings::default())
            .await
            .expect("Failed to create worker");

        assert_eq!(*new_worker_ids.lock(), vec![worker1.id()]);
        assert!(!worker1.closed());

        let worker2 = worker_manager
            .create_worker({
                let mut settings = WorkerSettings::default();

                settings.log_level = WorkerLogLevel::Debug;
                settings.log_tags = vec![WorkerLogTag::Info];
                settings.dtls_files = Some(WorkerDtlsFiles {
                    certificate: "tests/integration/data/dtls-cert.pem".into(),
                    private_key: "tests/integration/data/dtls-key.pem".into(),
                });
                settings.app_data = AppData::new(CustomAppData { foo: 456 });

                settings
            })
            .await
            .expect("Failed to create worker");

        assert!(!worker2.closed());
        assert_eq!(
            worker2.app_data().downcast_ref::<CustomAppData>(),
            Some(&CustomAppData { foo: 456 }),
        );
    });
}

#[test]
fn create_worker_with_wrong_settings_fails() {
    init();

    future::block_on(async move {
        let worker_manager = WorkerManager::new();

        assert!(worker_manager
            .create_worker({
                let mut settings = WorkerSettings::default();

                settings.dtls_files = Some(WorkerDtlsFiles {
                    certificate: "/notfound/cert.pem".into(),
                    private_key: "tests/integration/data/dtls-key.pem".into(),
                });

                settings
            })
            .await
            .is_err());

        assert!(worker_manager
            .create_worker({
                let mut settings = WorkerSettings::default();

                settings.dtls_files = Some(WorkerDtlsFiles {
                    certificate: "tests/integration/data/dtls-cert.pem".into(),
                    private_key: "/notfound/priv.pem".into(),
                });

                settings
            })
            .await
            .is_err());
    });
}

#[test]
fn update_settings_succeeds() {
    init();

    future::block_on(async move {
        let worker_manager = WorkerManager::new();

        let worker = worker_manager
            .create_worker(WorkerSettings::default())
            .await
            .expect("Failed to create worker");

        worker
            .update_settings({
                let mut settings = WorkerUpdateableSettings::default();

                settings.log_level = Some(WorkerLogLevel::Debug);
                settings.log_tags = Some(vec![WorkerLogTag::Ice]);

                settings
            })
            .await
            .expect("Failed to update worker settings");
    });
}

#[test]
fn dump_succeeds() {
    init();

    future::block_on(async move {
        let worker_manager = WorkerManager::new();

        let worker = worker_manager
            .create_worker(WorkerSettings::default())
            .await
            .expect("Failed to create worker");

        let dump = worker.dump().await.expect("Failed to dump worker");

        assert_eq!(dump.router_ids, vec![]);
        assert_eq!(dump.webrtc_server_ids, vec![]);
        assert_eq!(
            dump.channel_message_handlers,
            WorkerDumpChannelMessageHandlers {
                channel_request_handlers: vec![],
                channel_notification_handlers: vec![],
            }
        );
    });
}

#[test]
fn drop_closes_worker() {
    init();

    future::block_on(async move {
        let worker_manager = WorkerManager::new();

        let worker = worker_manager
            .create_worker(WorkerSettings::default())
            .await
            .expect("Failed to create worker");

        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _handler = worker.on_close(move || {
            let _ = close_tx.send(());
        });

        drop(worker);

        close_rx.await.expect("Failed to receive close event");
    });
}
