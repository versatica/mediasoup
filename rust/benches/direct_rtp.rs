use criterion::{criterion_group, criterion_main, BenchmarkId, Criterion, Throughput};
use futures_lite::future;
use mediasoup::prelude::*;
use std::hint::black_box;
use std::num::{NonZeroU32, NonZeroU8};
use std::time::{Duration, Instant};

/// Packets sent before waiting for the worker to process them, so its queue
/// doesn't grow without limit.
const BATCH: u64 = 64;

async fn create_direct_producer() -> Producer {
    let worker = WorkerManager::new()
        .create_worker(WorkerSettings::default())
        .await
        .expect("Failed to create worker");
    let router = worker
        .create_router(RouterOptions::new(vec![RouterRtpCodecCapability::Audio {
            mime_type: MimeTypeAudio::Opus,
            preferred_payload_type: None,
            clock_rate: NonZeroU32::new(48000).unwrap(),
            channels: NonZeroU8::new(2).unwrap(),
            parameters: RtpCodecParametersParameters::default(),
            rtcp_feedback: vec![],
        }]))
        .await
        .expect("Failed to create router");
    let transport = router
        .create_direct_transport(DirectTransportOptions::default())
        .await
        .expect("Failed to create direct transport");

    transport
        .produce(ProducerOptions::new(
            MediaKind::Audio,
            RtpParameters {
                mid: None,
                codecs: vec![RtpCodecParameters::Audio {
                    mime_type: MimeTypeAudio::Opus,
                    payload_type: 100,
                    clock_rate: NonZeroU32::new(48000).unwrap(),
                    channels: NonZeroU8::new(2).unwrap(),
                    parameters: RtpCodecParametersParameters::default(),
                    rtcp_feedback: vec![],
                }],
                header_extensions: vec![],
                encodings: vec![RtpEncodingParameters {
                    ssrc: Some(5),
                    ..RtpEncodingParameters::default()
                }],
                rtcp: RtcpParameters::default(),
                msid: None,
            },
        ))
        .await
        .expect("Failed to produce")
}

fn create_rtp_packet(size: usize) -> Vec<u8> {
    let mut packet = vec![0; size];

    packet[0] = 0x80;
    packet[1] = 100;
    packet[8..12].copy_from_slice(&5_u32.to_be_bytes());

    packet
}

/// Time spent sending `iters` packets, without the time the worker needs to
/// process each batch.
fn time_sends(
    producer: &Producer,
    packet: &mut [u8],
    iters: u64,
    send: impl Fn(&[u8]),
) -> Duration {
    let mut elapsed = Duration::ZERO;
    let mut sent = 0;

    while sent < iters {
        let batch = BATCH.min(iters - sent);
        let start = Instant::now();

        for seq in sent..sent + batch {
            packet[2..4].copy_from_slice(&(seq as u16).to_be_bytes());
            send(black_box(packet));
        }

        elapsed += start.elapsed();
        sent += batch;

        future::block_on(producer.dump()).expect("Failed to dump producer");
    }

    elapsed
}

pub fn criterion_benchmark(c: &mut Criterion) {
    let mut group = c.benchmark_group("direct_rtp");
    let producer = future::block_on(create_direct_producer());
    let Producer::Direct(direct_producer) = &producer else {
        unreachable!()
    };

    // Typical sizes of audio and video packets.
    for size in [200, 1200] {
        let mut packet = create_rtp_packet(size);

        group.throughput(Throughput::Elements(1));

        // The caller has a borrowed packet and copies it to give it away.
        group.bench_function(BenchmarkId::new("send/owned", size), |b| {
            b.iter_custom(|iters| {
                time_sends(&producer, &mut packet, iters, |packet| {
                    // The copy is what is being measured.
                    #[allow(clippy::unnecessary_to_owned)]
                    let _ = direct_producer.send(packet.to_vec());
                })
            })
        });

        group.bench_function(BenchmarkId::new("send/borrowed", size), |b| {
            b.iter_custom(|iters| {
                time_sends(&producer, &mut packet, iters, |packet| {
                    let _ = direct_producer.send(packet);
                })
            })
        });
    }

    group.finish();
}

criterion_group!(benches, criterion_benchmark);
criterion_main!(benches);
