use crate::fbs::FromFbs;
use mediasoup_sys::fbs::stats;
use mediasoup_types::data_structures::SctpState;
use mediasoup_types::rtp_parameters::{MediaKind, MimeType};
use mediasoup_types::stats::{
    CodecStats, DataConsumerStats, DataProducerStats, InboundRtpStats, OutboundRtpStats,
    RemoteInboundRtpStats, RemoteOutboundRtpStats, SctpTransportStats, Stats,
};
use std::str::FromStr;

impl FromFbs for SctpTransportStats {
    type FbsType = stats::SctpTransportStats;

    fn from_fbs(stats: &Self::FbsType) -> Self {
        Self {
            id: stats.id.to_string(),
            timestamp: stats.timestamp,
            transport_id: stats.transport_id.to_string(),
            state: SctpState::from_fbs(&stats.state),
            smoothed_round_trip_time: stats.smoothed_round_trip_time,
            congestion_window: stats.congestion_window,
            receiver_window: stats.receiver_window,
            mtu: stats.mtu,
            unack_data: stats.unack_data,
            packets_sent: stats.packets_sent,
            packets_received: stats.packets_received,
            messages_sent: stats.messages_sent,
            messages_received: stats.messages_received,
            retransmitted_packets_sent: stats.retransmitted_packets_sent,
            retransmitted_bytes_sent: stats.retransmitted_bytes_sent,
        }
    }
}

impl FromFbs for InboundRtpStats {
    type FbsType = stats::InboundRtpStats;

    fn from_fbs(stats: &Self::FbsType) -> Self {
        Self {
            id: stats.id.to_string(),
            timestamp: stats.timestamp,
            ssrc: stats.ssrc,
            kind: MediaKind::from_fbs(&stats.kind),
            transport_id: stats.transport_id.to_string(),
            codec_id: stats.codec_id.to_string(),
            remote_id: stats.remote_id.clone(),
            mid: stats.mid.clone(),
            rid: stats.rid.clone(),
            rtx_ssrc: stats.rtx_ssrc,
            packets_received: stats.packets_received,
            bytes_received: stats.bytes_received,
            header_bytes_received: stats.header_bytes_received,
            packets_lost: stats.packets_lost,
            fraction_lost: stats.fraction_lost,
            jitter: stats.jitter,
            packets_discarded: stats.packets_discarded,
            retransmitted_packets_received: stats.retransmitted_packets_received,
            retransmitted_bytes_received: stats.retransmitted_bytes_received,
            packets_repaired: stats.packets_repaired,
            nack_count: stats.nack_count,
            pli_count: stats.pli_count,
            fir_count: stats.fir_count,
            last_packet_received_timestamp: stats.last_packet_received_timestamp,
            voice_activity_flag: stats.voice_activity_flag,
            score: stats.score,
            bitrate: stats.bitrate,
            bitrate_by_layer: stats.bitrate_by_layer.as_ref().map(|bitrate_by_layer| {
                bitrate_by_layer
                    .iter()
                    .map(|entry| (entry.layer.to_string(), entry.bitrate))
                    .collect()
            }),
        }
    }
}

impl FromFbs for RemoteOutboundRtpStats {
    type FbsType = stats::RemoteOutboundRtpStats;

    fn from_fbs(stats: &Self::FbsType) -> Self {
        Self {
            id: stats.id.to_string(),
            timestamp: stats.timestamp,
            ssrc: stats.ssrc,
            kind: MediaKind::from_fbs(&stats.kind),
            transport_id: stats.transport_id.to_string(),
            codec_id: stats.codec_id.to_string(),
            local_id: stats.local_id.to_string(),
            packets_sent: stats.packets_sent,
            bytes_sent: stats.bytes_sent,
            remote_timestamp: stats.remote_timestamp,
            reports_sent: stats.reports_sent,
            round_trip_time: stats.round_trip_time,
            total_round_trip_time: stats.total_round_trip_time,
            round_trip_time_measurements: stats.round_trip_time_measurements,
        }
    }
}

impl FromFbs for OutboundRtpStats {
    type FbsType = stats::OutboundRtpStats;

    fn from_fbs(stats: &Self::FbsType) -> Self {
        Self {
            id: stats.id.to_string(),
            timestamp: stats.timestamp,
            ssrc: stats.ssrc,
            kind: MediaKind::from_fbs(&stats.kind),
            transport_id: stats.transport_id.to_string(),
            codec_id: stats.codec_id.to_string(),
            remote_id: stats.remote_id.clone(),
            mid: stats.mid.clone(),
            rid: stats.rid.clone(),
            rtx_ssrc: stats.rtx_ssrc,
            active: stats.active,
            scalability_mode: stats.scalability_mode.clone(),
            last_packet_sent_timestamp: stats.last_packet_sent_timestamp,
            voice_activity_flag: stats.voice_activity_flag,
            packets_sent: stats.packets_sent,
            bytes_sent: stats.bytes_sent,
            header_bytes_sent: stats.header_bytes_sent,
            retransmitted_packets_sent: stats.retransmitted_packets_sent,
            retransmitted_bytes_sent: stats.retransmitted_bytes_sent,
            nack_count: stats.nack_count,
            pli_count: stats.pli_count,
            fir_count: stats.fir_count,
            score: stats.score,
            bitrate: stats.bitrate,
        }
    }
}

impl FromFbs for RemoteInboundRtpStats {
    type FbsType = stats::RemoteInboundRtpStats;

    fn from_fbs(stats: &Self::FbsType) -> Self {
        Self {
            id: stats.id.to_string(),
            timestamp: stats.timestamp,
            ssrc: stats.ssrc,
            kind: MediaKind::from_fbs(&stats.kind),
            transport_id: stats.transport_id.to_string(),
            codec_id: stats.codec_id.to_string(),
            local_id: stats.local_id.to_string(),
            packets_received: stats.packets_received,
            packets_lost: stats.packets_lost,
            fraction_lost: stats.fraction_lost,
            reports_received: stats.reports_received,
            jitter: stats.jitter,
            round_trip_time: stats.round_trip_time,
            total_round_trip_time: stats.total_round_trip_time,
            round_trip_time_measurements: stats.round_trip_time_measurements,
        }
    }
}

impl FromFbs for CodecStats {
    type FbsType = stats::CodecStats;

    fn from_fbs(stats: &Self::FbsType) -> Self {
        Self {
            id: stats.id.to_string(),
            timestamp: stats.timestamp,
            transport_id: stats.transport_id.to_string(),
            payload_type: stats.payload_type,
            mime_type: MimeType::from_str(&stats.mime_type)
                .expect("worker sent a codec with an unknown MIME type"),
            clock_rate: stats.clock_rate,
            channels: stats.channels,
            sdp_fmtp_line: stats.sdp_fmtp_line.clone(),
        }
    }
}

impl FromFbs for DataProducerStats {
    type FbsType = stats::DataProducerStats;

    fn from_fbs(stats: &Self::FbsType) -> Self {
        Self {
            id: stats.id.to_string(),
            timestamp: stats.timestamp,
            label: stats.label.to_string(),
            protocol: stats.protocol.to_string(),
            sctp_stream_id: stats.sctp_stream_id,
            sctp_state: stats.sctp_state.map(|state| SctpState::from_fbs(&state)),
            messages_received: stats.messages_received,
            bytes_received: stats.bytes_received,
        }
    }
}

impl FromFbs for DataConsumerStats {
    type FbsType = stats::DataConsumerStats;

    fn from_fbs(stats: &Self::FbsType) -> Self {
        Self {
            id: stats.id.to_string(),
            timestamp: stats.timestamp,
            label: stats.label.to_string(),
            protocol: stats.protocol.to_string(),
            sctp_stream_id: stats.sctp_stream_id,
            sctp_state: stats.sctp_state.map(|state| SctpState::from_fbs(&state)),
            messages_sent: stats.messages_sent,
            bytes_sent: stats.bytes_sent,
            buffered_amount: stats.buffered_amount,
        }
    }
}

/// Parses every stats object in a `get_stats()` response.
pub(crate) fn parse_stats(response: &stats::GetStatsResponse) -> Vec<Stats> {
    response
        .stats
        .iter()
        .map(|item| match &item.data {
            stats::StatsData::SctpTransportStats(data) => {
                Stats::SctpTransport(SctpTransportStats::from_fbs(data))
            }
            stats::StatsData::InboundRtpStats(data) => {
                Stats::InboundRtp(InboundRtpStats::from_fbs(data))
            }
            stats::StatsData::RemoteOutboundRtpStats(data) => {
                Stats::RemoteOutboundRtp(RemoteOutboundRtpStats::from_fbs(data))
            }
            stats::StatsData::OutboundRtpStats(data) => {
                Stats::OutboundRtp(OutboundRtpStats::from_fbs(data))
            }
            stats::StatsData::RemoteInboundRtpStats(data) => {
                Stats::RemoteInboundRtp(RemoteInboundRtpStats::from_fbs(data))
            }
            stats::StatsData::CodecStats(data) => Stats::Codec(CodecStats::from_fbs(data)),
            stats::StatsData::DataProducerStats(data) => {
                Stats::DataProducer(DataProducerStats::from_fbs(data))
            }
            stats::StatsData::DataConsumerStats(data) => {
                Stats::DataConsumer(DataConsumerStats::from_fbs(data))
            }
        })
        .collect()
}
