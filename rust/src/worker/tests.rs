use crate::worker_manager::WorkerManager;
use futures_lite::future;
use mediasoup_types::{RequestError, WorkerLogLevel, WorkerSettings, WorkerUpdateableSettings};
use std::env;

fn init() {
    let mut builder = env_logger::builder();

    if env::var(env_logger::DEFAULT_FILTER_ENV).is_err() {
        builder.filter_level(log::LevelFilter::Off);
    }

    let _ = builder.is_test(true).try_init();
}

#[test]
fn update_settings_fails_if_closed() {
    init();

    future::block_on(async move {
        let worker_manager = WorkerManager::new();

        let worker = worker_manager
            .create_worker(WorkerSettings::default())
            .await
            .expect("Failed to create worker");

        worker.close();

        assert!(matches!(
            worker
                .update_settings({
                    let mut settings = WorkerUpdateableSettings::default();

                    settings.log_level = Some(WorkerLogLevel::Error);

                    settings
                })
                .await,
            Err(RequestError::ChannelClosed)
        ));
    });
}

#[test]
fn dump_fails_if_closed() {
    init();

    future::block_on(async move {
        let worker_manager = WorkerManager::new();

        let worker = worker_manager
            .create_worker(WorkerSettings::default())
            .await
            .expect("Failed to create worker");

        worker.close();

        assert!(matches!(
            worker.dump().await,
            Err(RequestError::ChannelClosed)
        ));
    });
}

#[test]
fn close_succeeds() {
    init();

    future::block_on(async move {
        let worker_manager = WorkerManager::new();

        let worker = worker_manager
            .create_worker({
                let mut settings = WorkerSettings::default();

                settings.log_level = WorkerLogLevel::Warn;

                settings
            })
            .await
            .expect("Failed to create worker");

        let (mut close_tx, close_rx) = async_oneshot::oneshot::<()>();

        let _handler = worker.on_close(move || {
            let _ = close_tx.send(());
        });

        worker.close();

        close_rx.await.expect("Failed to receive close event");

        assert!(worker.closed());
    });
}
