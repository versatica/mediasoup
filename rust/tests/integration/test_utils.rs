/// Creates an RTP packet with a fixed header of 12 bytes (version 2, no padding,
/// no header extension, no CSRC and no marker bit) followed by the given body.
pub fn create_rtp_packet(
    ssrc: u32,
    payload_type: u8,
    seq: u16,
    timestamp: u32,
    body: Option<&[u8]>,
) -> Vec<u8> {
    let mut packet = Vec::with_capacity(12 + body.map_or(0, <[u8]>::len));

    packet.push(0x80);
    packet.push(payload_type & 0x7f);
    packet.extend_from_slice(&seq.to_be_bytes());
    packet.extend_from_slice(&timestamp.to_be_bytes());
    packet.extend_from_slice(&ssrc.to_be_bytes());

    if let Some(body) = body {
        packet.extend_from_slice(body);
    }

    packet
}

/// Creates an RTCP Sender Report packet without report blocks.
pub fn create_rtcp_sender_report_packet(
    ssrc: u32,
    ntp_seconds: u32,
    ntp_fraction: u32,
    rtp_timestamp: u32,
    packet_count: u32,
    octet_count: u32,
) -> Vec<u8> {
    let mut packet = Vec::with_capacity(28);

    packet.push(0x80);
    packet.push(200);
    packet.extend_from_slice(&6_u16.to_be_bytes());
    packet.extend_from_slice(&ssrc.to_be_bytes());
    packet.extend_from_slice(&ntp_seconds.to_be_bytes());
    packet.extend_from_slice(&ntp_fraction.to_be_bytes());
    packet.extend_from_slice(&rtp_timestamp.to_be_bytes());
    packet.extend_from_slice(&packet_count.to_be_bytes());
    packet.extend_from_slice(&octet_count.to_be_bytes());

    packet
}

/// Creates an RTCP Receiver Report packet with a single report block.
#[allow(clippy::too_many_arguments)]
pub fn create_rtcp_receiver_report_packet(
    ssrc: u32,
    reported_ssrc: u32,
    fraction_lost: u8,
    total_lost: i32,
    extended_highest_seq: u32,
    jitter: u32,
    last_sender_report: u32,
    delay_since_last_sender_report: u32,
) -> Vec<u8> {
    let mut packet = Vec::with_capacity(32);

    packet.push(0x81);
    packet.push(201);
    packet.extend_from_slice(&7_u16.to_be_bytes());
    packet.extend_from_slice(&ssrc.to_be_bytes());
    packet.extend_from_slice(&reported_ssrc.to_be_bytes());
    packet.push(fraction_lost);
    // Cumulative number of packets lost, as a signed 24 bits integer.
    packet.extend_from_slice(&total_lost.to_be_bytes()[1..]);
    packet.extend_from_slice(&extended_highest_seq.to_be_bytes());
    packet.extend_from_slice(&jitter.to_be_bytes());
    packet.extend_from_slice(&last_sender_report.to_be_bytes());
    packet.extend_from_slice(&delay_since_last_sender_report.to_be_bytes());

    packet
}
