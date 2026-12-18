//! Conversions between Rust and FlatBuffers data structures, with the same
//! functions, in the same order, as `node/src/fbsConversions.ts`.

use mediasoup_sys::fbs::rtc::{dtls, ice, rtp};
use mediasoup_types::dtls_types::{
    DtlsState, DtlsRole, DtlsFingerprintAlgorithm, DtlsFingerprint, DtlsParameters,
};
use mediasoup_types::ice_types::{
    IceState, IceRole, IceCandidateType, IceCandidateTcpType, IceCandidate, IceParameters,
};
use mediasoup_types::rtp_types::{
    MediaKind, RtpHeaderExtensionUri, RtcpFeedback, MimeType, RtpCodecParametersParameters,
    RtpCodecParametersParametersValue, RtpCodecParameters, RtpEncodingParametersRtx,
    RtpEncodingParameters, RtpHeaderExtensionParameters, RtcpParameters, RtpParameters,
    RtpExtensionMapping, RtpPacketDump, RtpStreamDump, RtpStreamParams,
};
use std::borrow::Cow;
use std::error::Error;
use std::num::NonZeroU8;
use std::str::FromStr;

// ICE.

pub(crate) fn ice_state_from_fbs(state: ice::types::IceState) -> IceState {
    match state {
        ice::types::IceState::New => IceState::New,
        ice::types::IceState::Connected => IceState::Connected,
        ice::types::IceState::Completed => IceState::Completed,
        ice::types::IceState::Disconnected => IceState::Disconnected,
    }
}

pub(crate) fn ice_role_from_fbs(role: ice::types::IceRole) -> IceRole {
    match role {
        ice::types::IceRole::Controlled => IceRole::Controlled,
        ice::types::IceRole::Controlling => IceRole::Controlling,
    }
}

pub(crate) fn ice_candidate_type_from_fbs(
    candidate_type: ice::types::IceCandidateType,
) -> IceCandidateType {
    match candidate_type {
        ice::types::IceCandidateType::Host => IceCandidateType::Host,
    }
}

pub(crate) fn ice_candidate_tcp_type_from_fbs(
    tcp_type: ice::types::IceCandidateTcpType,
) -> IceCandidateTcpType {
    match tcp_type {
        ice::types::IceCandidateTcpType::Passive => IceCandidateTcpType::Passive,
    }
}

pub(crate) fn ice_candidate_from_fbs(candidate: &ice::IceCandidate) -> IceCandidate {
    IceCandidate {
        foundation: candidate.foundation.clone(),
        priority: candidate.priority,
        address: candidate.address.clone(),
        protocol: transport_protocol_from_fbs(candidate.protocol),
        port: candidate.port,
        r#type: ice_candidate_type_from_fbs(candidate.type_),
        tcp_type: candidate.tcp_type.map(ice_candidate_tcp_type_from_fbs),
    }
}

pub(crate) fn ice_parameters_from_fbs(parameters: &ice::types::IceParameters) -> IceParameters {
    IceParameters {
        username_fragment: parameters.username_fragment.clone(),
        password: parameters.password.clone(),
        ice_lite: parameters.ice_lite,
    }
}

// DTLS.

pub(crate) fn dtls_state_from_fbs(state: dtls::types::DtlsState) -> DtlsState {
    match state {
        dtls::types::DtlsState::New => DtlsState::New,
        dtls::types::DtlsState::Connecting => DtlsState::Connecting,
        dtls::types::DtlsState::Connected => DtlsState::Connected,
        dtls::types::DtlsState::Failed => DtlsState::Failed,
        dtls::types::DtlsState::Closed => DtlsState::Closed,
    }
}

pub(crate) fn dtls_role_from_fbs(role: dtls::types::DtlsRole) -> DtlsRole {
    match role {
        dtls::types::DtlsRole::Auto => DtlsRole::Auto,
        dtls::types::DtlsRole::Client => DtlsRole::Client,
        dtls::types::DtlsRole::Server => DtlsRole::Server,
    }
}

pub(crate) fn dtls_role_to_fbs(role: DtlsRole) -> dtls::types::DtlsRole {
    match role {
        DtlsRole::Auto => dtls::types::DtlsRole::Auto,
        DtlsRole::Client => dtls::types::DtlsRole::Client,
        DtlsRole::Server => dtls::types::DtlsRole::Server,
    }
}

pub(crate) fn dtls_fingerprint_algorithm_from_fbs(
    algorithm: dtls::types::DtlsFingerprintAlgorithm,
) -> DtlsFingerprintAlgorithm {
    match algorithm {
        dtls::types::DtlsFingerprintAlgorithm::Sha1 => DtlsFingerprintAlgorithm::Sha1,
        dtls::types::DtlsFingerprintAlgorithm::Sha224 => DtlsFingerprintAlgorithm::Sha224,
        dtls::types::DtlsFingerprintAlgorithm::Sha256 => DtlsFingerprintAlgorithm::Sha256,
        dtls::types::DtlsFingerprintAlgorithm::Sha384 => DtlsFingerprintAlgorithm::Sha384,
        dtls::types::DtlsFingerprintAlgorithm::Sha512 => DtlsFingerprintAlgorithm::Sha512,
    }
}

pub(crate) fn dtls_fingerprint_algorithm_to_fbs(
    algorithm: DtlsFingerprintAlgorithm,
) -> dtls::types::DtlsFingerprintAlgorithm {
    match algorithm {
        DtlsFingerprintAlgorithm::Sha1 => dtls::types::DtlsFingerprintAlgorithm::Sha1,
        DtlsFingerprintAlgorithm::Sha224 => dtls::types::DtlsFingerprintAlgorithm::Sha224,
        DtlsFingerprintAlgorithm::Sha256 => dtls::types::DtlsFingerprintAlgorithm::Sha256,
        DtlsFingerprintAlgorithm::Sha384 => dtls::types::DtlsFingerprintAlgorithm::Sha384,
        DtlsFingerprintAlgorithm::Sha512 => dtls::types::DtlsFingerprintAlgorithm::Sha512,
    }
}

pub(crate) fn dtls_parameters_from_fbs(parameters: &dtls::types::DtlsParameters) -> DtlsParameters {
    DtlsParameters {
        role: Some(dtls_role_from_fbs(parameters.role)),
        fingerprints: parameters
            .fingerprints
            .iter()
            .map(|fingerprint| DtlsFingerprint {
                algorithm: dtls_fingerprint_algorithm_from_fbs(fingerprint.algorithm),
                value: fingerprint.value.clone(),
            })
            .collect(),
    }
}

pub(crate) fn dtls_parameters_to_fbs(parameters: &DtlsParameters) -> dtls::types::DtlsParameters {
    dtls::types::DtlsParameters {
        fingerprints: parameters
            .fingerprints
            .iter()
            .map(|fingerprint| dtls::types::DtlsFingerprint {
                algorithm: dtls_fingerprint_algorithm_to_fbs(fingerprint.algorithm),
                value: fingerprint.value.clone(),
            })
            .collect(),
        role: match parameters.role {
            Some(role) => dtls_role_to_fbs(role),
            None => dtls::types::DtlsRole::Auto,
        },
    }
}

// RTP.

pub(crate) fn media_kind_from_fbs(kind: rtp::types::MediaKind) -> MediaKind {
    match kind {
        rtp::types::MediaKind::Audio => MediaKind::Audio,
        rtp::types::MediaKind::Video => MediaKind::Video,
    }
}

pub(crate) fn media_kind_to_fbs(kind: MediaKind) -> rtp::types::MediaKind {
    match kind {
        MediaKind::Audio => rtp::types::MediaKind::Audio,
        MediaKind::Video => rtp::types::MediaKind::Video,
    }
}

pub(crate) fn rtp_packet_dump_from_fbs(dump: &rtp::PacketDump) -> RtpPacketDump {
    RtpPacketDump {
        payload_type: dump.payload_type,
        sequence_number: dump.sequence_number,
        timestamp: dump.timestamp,
        marker: dump.marker,
        ssrc: dump.ssrc,
        size: dump.size,
        payload_size: dump.payload_size,
        mid: dump.mid.clone(),
        rid: dump.rid.clone(),
        rrid: dump.rrid.clone(),
        wide_sequence_number: dump.wide_sequence_number,
        is_key_frame: dump.is_key_frame,
        spatial_layer: dump.spatial_layer,
        temporal_layer: dump.temporal_layer,
    }
}

pub(crate) fn rtp_stream_dump_from_fbs(
    dump: &rtp::RtpStreamDump,
) -> Result<RtpStreamDump, Box<dyn Error + Send + Sync>> {
    Ok(RtpStreamDump {
        params: rtp_stream_params_from_fbs(&dump.params)?,
        score: dump.score,
    })
}

pub(crate) fn rtp_stream_params_from_fbs(
    params: &rtp::RtpStreamParams,
) -> Result<RtpStreamParams, Box<dyn Error + Send + Sync>> {
    Ok(RtpStreamParams {
        encoding_idx: params.encoding_idx,
        ssrc: params.ssrc,
        payload_type: params.payload_type,
        mime_type: MimeType::from_str(&params.mime_type)?,
        clock_rate: params.clock_rate,
        rid: params.rid.clone(),
        cname: params.cname.clone(),
        rtx_ssrc: params.rtx_ssrc,
        rtx_payload_type: params.rtx_payload_type,
        use_nack: params.use_nack,
        use_pli: params.use_pli,
        use_fir: params.use_fir,
        use_in_band_fec: params.use_in_band_fec,
        use_dtx: params.use_dtx,
        spatial_layers: params.spatial_layers,
        temporal_layers: params.temporal_layers,
    })
}

pub(crate) fn rtcp_feedback_from_fbs(
    rtcp_feedback: &rtp::types::RtcpFeedback,
) -> Result<RtcpFeedback, Box<dyn Error + Send + Sync>> {
    Ok(RtcpFeedback::from_type_parameter(
        &rtcp_feedback.type_,
        rtcp_feedback.parameter.as_deref().unwrap_or_default(),
    )?)
}

pub(crate) fn rtp_parameters_entries_from_fbs(
    entries: Option<&Vec<rtp::types::KeyValueParametersEntry>>,
) -> Result<RtpCodecParametersParameters, Box<dyn Error + Send + Sync>> {
    entries
        .into_iter()
        .flatten()
        .map(|entry| {
            let value = match &entry.value {
                rtp::types::KeyValueParametersValue::KeyValueParametersInteger(integer) => {
                    RtpCodecParametersParametersValue::Number(integer.value.try_into()?)
                }
                rtp::types::KeyValueParametersValue::KeyValueParametersDouble(_) => {
                    return Err(format!("unsupported double parameter [key:{}]", entry.key).into());
                }
                rtp::types::KeyValueParametersValue::KeyValueParametersString(string) => {
                    RtpCodecParametersParametersValue::String(string.value.clone().into())
                }
            };

            Ok((Cow::Owned(entry.key.clone()), value))
        })
        .collect()
}

pub(crate) fn rtp_parameters_entries_to_fbs(
    parameters: &RtpCodecParametersParameters,
) -> Vec<rtp::types::KeyValueParametersEntry> {
    parameters
        .iter()
        .map(|(key, value)| rtp::types::KeyValueParametersEntry {
            key: key.to_string(),
            value: match value {
                RtpCodecParametersParametersValue::String(string) => {
                    rtp::types::KeyValueParametersValue::KeyValueParametersString(Box::new(
                        rtp::types::KeyValueParametersString {
                            value: string.to_string(),
                        },
                    ))
                }
                RtpCodecParametersParametersValue::Number(number) => {
                    rtp::types::KeyValueParametersValue::KeyValueParametersInteger(Box::new(
                        rtp::types::KeyValueParametersInteger {
                            value: *number as i32,
                        },
                    ))
                }
            },
        })
        .collect()
}

pub(crate) fn rtp_codec_parameters_from_fbs(
    codec: &rtp::types::RtpCodecParameters,
) -> Result<RtpCodecParameters, Box<dyn Error + Send + Sync>> {
    let parameters = rtp_parameters_entries_from_fbs(codec.parameters.as_ref())?;
    let rtcp_feedback = codec
        .rtcp_feedback
        .iter()
        .flatten()
        .map(rtcp_feedback_from_fbs)
        .collect::<Result<_, _>>()?;

    Ok(match MimeType::from_str(&codec.mime_type)? {
        MimeType::Audio(mime_type) => RtpCodecParameters::Audio {
            mime_type,
            payload_type: codec.payload_type,
            clock_rate: codec.clock_rate.try_into()?,
            channels: codec.channels.map(NonZeroU8::try_from).transpose()?,
            parameters,
            rtcp_feedback,
        },
        MimeType::Video(mime_type) => RtpCodecParameters::Video {
            mime_type,
            payload_type: codec.payload_type,
            clock_rate: codec.clock_rate.try_into()?,
            parameters,
            rtcp_feedback,
        },
    })
}

pub(crate) fn rtp_header_extension_uri_from_fbs(
    uri: rtp::types::RtpHeaderExtensionUriType,
) -> RtpHeaderExtensionUri {
    match uri {
        rtp::types::RtpHeaderExtensionUriType::Mid => RtpHeaderExtensionUri::Mid,
        rtp::types::RtpHeaderExtensionUriType::RtpStreamId => RtpHeaderExtensionUri::RtpStreamId,
        rtp::types::RtpHeaderExtensionUriType::RepairedRtpStreamId => {
            RtpHeaderExtensionUri::RepairRtpStreamId
        }
        rtp::types::RtpHeaderExtensionUriType::AbsSendTime => RtpHeaderExtensionUri::AbsSendTime,
        rtp::types::RtpHeaderExtensionUriType::TransportWideCc01 => {
            RtpHeaderExtensionUri::TransportWideCcDraft01
        }
        rtp::types::RtpHeaderExtensionUriType::SsrcAudioLevel => {
            RtpHeaderExtensionUri::SsrcAudioLevel
        }
        rtp::types::RtpHeaderExtensionUriType::DependencyDescriptor => {
            RtpHeaderExtensionUri::DependencyDescriptor
        }
        rtp::types::RtpHeaderExtensionUriType::VideoOrientation => {
            RtpHeaderExtensionUri::VideoOrientation
        }
        rtp::types::RtpHeaderExtensionUriType::AbsCaptureTime => {
            RtpHeaderExtensionUri::AbsCaptureTime
        }
        rtp::types::RtpHeaderExtensionUriType::PlayoutDelay => RtpHeaderExtensionUri::PlayoutDelay,
        rtp::types::RtpHeaderExtensionUriType::MediasoupPacketId => {
            RtpHeaderExtensionUri::MediasoupPacketId
        }
    }
}

pub(crate) fn rtp_header_extension_uri_to_fbs(
    uri: RtpHeaderExtensionUri,
) -> rtp::types::RtpHeaderExtensionUriType {
    match uri {
        RtpHeaderExtensionUri::Mid => rtp::types::RtpHeaderExtensionUriType::Mid,
        RtpHeaderExtensionUri::RtpStreamId => rtp::types::RtpHeaderExtensionUriType::RtpStreamId,
        RtpHeaderExtensionUri::RepairRtpStreamId => {
            rtp::types::RtpHeaderExtensionUriType::RepairedRtpStreamId
        }
        RtpHeaderExtensionUri::AbsSendTime => rtp::types::RtpHeaderExtensionUriType::AbsSendTime,
        RtpHeaderExtensionUri::TransportWideCcDraft01 => {
            rtp::types::RtpHeaderExtensionUriType::TransportWideCc01
        }
        RtpHeaderExtensionUri::SsrcAudioLevel => {
            rtp::types::RtpHeaderExtensionUriType::SsrcAudioLevel
        }
        RtpHeaderExtensionUri::DependencyDescriptor => {
            rtp::types::RtpHeaderExtensionUriType::DependencyDescriptor
        }
        RtpHeaderExtensionUri::VideoOrientation => {
            rtp::types::RtpHeaderExtensionUriType::VideoOrientation
        }
        RtpHeaderExtensionUri::AbsCaptureTime => {
            rtp::types::RtpHeaderExtensionUriType::AbsCaptureTime
        }
        RtpHeaderExtensionUri::PlayoutDelay => rtp::types::RtpHeaderExtensionUriType::PlayoutDelay,
        RtpHeaderExtensionUri::MediasoupPacketId => {
            rtp::types::RtpHeaderExtensionUriType::MediasoupPacketId
        }
    }
}

pub(crate) fn rtp_header_extension_parameters_from_fbs(
    header_extension: &rtp::types::RtpHeaderExtensionParameters,
) -> Result<RtpHeaderExtensionParameters, Box<dyn Error + Send + Sync>> {
    Ok(RtpHeaderExtensionParameters {
        uri: rtp_header_extension_uri_from_fbs(header_extension.uri),
        id: header_extension.id,
        encrypt: Some(header_extension.encrypt),
        parameters: rtp_parameters_entries_from_fbs(header_extension.parameters.as_ref())?,
    })
}

pub(crate) fn rtp_encoding_parameters_from_fbs(
    encoding: &rtp::types::RtpEncodingParameters,
) -> RtpEncodingParameters {
    RtpEncodingParameters {
        ssrc: encoding.ssrc,
        rid: encoding.rid.clone(),
        codec_payload_type: encoding.codec_payload_type,
        rtx: encoding
            .rtx
            .as_ref()
            .map(|rtx| RtpEncodingParametersRtx { ssrc: rtx.ssrc }),
        dtx: Some(encoding.dtx),
        scalability_mode: encoding.scalability_mode.clone(),
        max_bitrate: encoding.max_bitrate,
    }
}

pub(crate) fn rtp_encoding_parameters_to_fbs(
    encodings: &[RtpEncodingParameters],
) -> Vec<rtp::types::RtpEncodingParameters> {
    encodings
        .iter()
        .map(|encoding| rtp::types::RtpEncodingParameters {
            ssrc: encoding.ssrc,
            rid: encoding.rid.clone(),
            codec_payload_type: encoding.codec_payload_type,
            rtx: encoding
                .rtx
                .map(|rtx| Box::new(rtp::types::RtpRtxParameters { ssrc: rtx.ssrc })),
            dtx: encoding.dtx.unwrap_or_default(),
            scalability_mode: encoding.scalability_mode.clone(),
            max_bitrate: encoding.max_bitrate,
        })
        .collect()
}

pub(crate) fn rtp_parameters_from_fbs(
    rtp_parameters: &rtp::types::RtpParameters,
) -> Result<RtpParameters, Box<dyn Error + Send + Sync>> {
    Ok(RtpParameters {
        mid: rtp_parameters.mid.clone(),
        codecs: rtp_parameters
            .codecs
            .iter()
            .map(rtp_codec_parameters_from_fbs)
            .collect::<Result<_, _>>()?,
        header_extensions: rtp_parameters
            .header_extensions
            .iter()
            .map(rtp_header_extension_parameters_from_fbs)
            .collect::<Result<_, _>>()?,
        encodings: rtp_parameters
            .encodings
            .iter()
            .map(rtp_encoding_parameters_from_fbs)
            .collect(),
        rtcp: RtcpParameters {
            cname: rtp_parameters.rtcp.cname.clone(),
            reduced_size: Some(rtp_parameters.rtcp.reduced_size),
        },
        msid: rtp_parameters.msid.clone(),
    })
}

pub(crate) fn rtp_parameters_to_fbs(rtp_parameters: &RtpParameters) -> rtp::types::RtpParameters {
    rtp::types::RtpParameters {
        mid: rtp_parameters.mid.clone(),
        codecs: rtp_parameters
            .codecs
            .iter()
            .map(|codec| rtp::types::RtpCodecParameters {
                mime_type: codec.mime_type().as_str().to_string(),
                payload_type: codec.payload_type(),
                clock_rate: codec.clock_rate().get(),
                channels: match codec {
                    RtpCodecParameters::Audio { channels, .. } => {
                        channels.map(|channels| channels.get())
                    }
                    RtpCodecParameters::Video { .. } => None,
                },
                parameters: Some(rtp_parameters_entries_to_fbs(codec.parameters())),
                rtcp_feedback: Some(
                    codec
                        .rtcp_feedback()
                        .iter()
                        .map(|rtcp_feedback| {
                            let (r#type, parameter) = rtcp_feedback.as_type_parameter();

                            rtp::types::RtcpFeedback {
                                type_: r#type.to_string(),
                                parameter: Some(parameter.to_string()),
                            }
                        })
                        .collect(),
                ),
            })
            .collect(),
        header_extensions: rtp_parameters
            .header_extensions
            .iter()
            .map(|header_extension| rtp::types::RtpHeaderExtensionParameters {
                uri: rtp_header_extension_uri_to_fbs(header_extension.uri),
                id: header_extension.id,
                encrypt: header_extension.encrypt.unwrap_or_default(),
                parameters: Some(rtp_parameters_entries_to_fbs(&header_extension.parameters)),
            })
            .collect(),
        encodings: rtp_encoding_parameters_to_fbs(&rtp_parameters.encodings),
        rtcp: Box::new(rtp::types::RtcpParameters {
            cname: rtp_parameters.rtcp.cname.clone(),
            reduced_size: rtp_parameters.rtcp.reduced_size.unwrap_or(true),
        }),
        msid: rtp_parameters.msid.clone(),
    }
}

pub(crate) fn rtp_extension_mapping_from_fbs(
    mapping: &rtp::types::ExtensionMapping,
) -> RtpExtensionMapping {
    RtpExtensionMapping {
        mid: mapping.mid,
        rid: mapping.rid,
        rrid: mapping.rrid,
        abs_send_time: mapping.abs_send_time,
        transport_wide_cc01: mapping.transport_wide_cc01,
        ssrc_audio_level: mapping.ssrc_audio_level,
        dependency_descriptor: mapping.dependency_descriptor,
        video_orientation: mapping.video_orientation,
        abs_capture_time: mapping.abs_capture_time,
        playout_delay: mapping.playout_delay,
        mediasoup_packet_id: mapping.mediasoup_packet_id,
    }
}
