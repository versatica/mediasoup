//! Conversions between Rust and FlatBuffers data structures, with the same
//! functions, in the same order, as `node/src/fbsConversions.ts`.

use crate::router::RouterId;
use crate::webrtc_server::WebRtcServerId;
use crate::worker::{ChannelMessageHandlers, WorkerDump};
use mediasoup_sys::fbs;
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
use mediasoup_types::sctp_types::{
    SctpState, SctpZeroChecksum, SctpParameters, SctpNegotiatedCapabilities, SctpStreamParameters,
};
use mediasoup_types::srtp_types::{SrtpCryptoSuite, SrtpParameters};
use mediasoup_types::transport_types::{
    TransportListenInfo, TransportProtocol, TransportSocketFlags, TransportTuple,
};
use std::borrow::Cow;
use std::error::Error;
use std::num::NonZeroU8;
use std::ops::RangeInclusive;
use std::str::FromStr;
use uuid::Uuid;

// ICE.

pub(crate) fn ice_state_from_fbs(state: fbs::rtc::ice::types::IceState) -> IceState {
    match state {
        fbs::rtc::ice::types::IceState::New => IceState::New,
        fbs::rtc::ice::types::IceState::Connected => IceState::Connected,
        fbs::rtc::ice::types::IceState::Completed => IceState::Completed,
        fbs::rtc::ice::types::IceState::Disconnected => IceState::Disconnected,
    }
}

pub(crate) fn ice_role_from_fbs(role: fbs::rtc::ice::types::IceRole) -> IceRole {
    match role {
        fbs::rtc::ice::types::IceRole::Controlled => IceRole::Controlled,
        fbs::rtc::ice::types::IceRole::Controlling => IceRole::Controlling,
    }
}

pub(crate) fn ice_candidate_type_from_fbs(
    candidate_type: fbs::rtc::ice::types::IceCandidateType,
) -> IceCandidateType {
    match candidate_type {
        fbs::rtc::ice::types::IceCandidateType::Host => IceCandidateType::Host,
    }
}

pub(crate) fn ice_candidate_tcp_type_from_fbs(
    tcp_type: fbs::rtc::ice::types::IceCandidateTcpType,
) -> IceCandidateTcpType {
    match tcp_type {
        fbs::rtc::ice::types::IceCandidateTcpType::Passive => IceCandidateTcpType::Passive,
    }
}

pub(crate) fn ice_candidate_from_fbs(
    candidate: fbs::rtc::ice::IceCandidateRef<'_>,
) -> Result<IceCandidate, Box<dyn Error + Send + Sync>> {
    Ok(IceCandidate {
        foundation: candidate.foundation()?.to_string(),
        priority: candidate.priority()?,
        address: candidate.address()?.to_string(),
        protocol: transport_protocol_from_fbs(candidate.protocol()?),
        port: candidate.port()?,
        r#type: ice_candidate_type_from_fbs(candidate.type_()?),
        tcp_type: candidate.tcp_type()?.map(ice_candidate_tcp_type_from_fbs),
    })
}

pub(crate) fn ice_parameters_from_fbs(
    parameters: fbs::rtc::ice::types::IceParametersRef<'_>,
) -> Result<IceParameters, Box<dyn Error + Send + Sync>> {
    Ok(IceParameters {
        username_fragment: parameters.username_fragment()?.to_string(),
        password: parameters.password()?.to_string(),
        ice_lite: parameters.ice_lite()?,
    })
}

// DTLS.

pub(crate) fn dtls_state_from_fbs(state: fbs::rtc::dtls::types::DtlsState) -> DtlsState {
    match state {
        fbs::rtc::dtls::types::DtlsState::New => DtlsState::New,
        fbs::rtc::dtls::types::DtlsState::Connecting => DtlsState::Connecting,
        fbs::rtc::dtls::types::DtlsState::Connected => DtlsState::Connected,
        fbs::rtc::dtls::types::DtlsState::Failed => DtlsState::Failed,
        fbs::rtc::dtls::types::DtlsState::Closed => DtlsState::Closed,
    }
}

pub(crate) fn dtls_role_from_fbs(role: fbs::rtc::dtls::types::DtlsRole) -> DtlsRole {
    match role {
        fbs::rtc::dtls::types::DtlsRole::Auto => DtlsRole::Auto,
        fbs::rtc::dtls::types::DtlsRole::Client => DtlsRole::Client,
        fbs::rtc::dtls::types::DtlsRole::Server => DtlsRole::Server,
    }
}

pub(crate) fn dtls_role_to_fbs(role: DtlsRole) -> fbs::rtc::dtls::types::DtlsRole {
    match role {
        DtlsRole::Auto => fbs::rtc::dtls::types::DtlsRole::Auto,
        DtlsRole::Client => fbs::rtc::dtls::types::DtlsRole::Client,
        DtlsRole::Server => fbs::rtc::dtls::types::DtlsRole::Server,
    }
}

pub(crate) fn dtls_fingerprint_algorithm_from_fbs(
    algorithm: fbs::rtc::dtls::types::DtlsFingerprintAlgorithm,
) -> DtlsFingerprintAlgorithm {
    match algorithm {
        fbs::rtc::dtls::types::DtlsFingerprintAlgorithm::Sha1 => DtlsFingerprintAlgorithm::Sha1,
        fbs::rtc::dtls::types::DtlsFingerprintAlgorithm::Sha224 => DtlsFingerprintAlgorithm::Sha224,
        fbs::rtc::dtls::types::DtlsFingerprintAlgorithm::Sha256 => DtlsFingerprintAlgorithm::Sha256,
        fbs::rtc::dtls::types::DtlsFingerprintAlgorithm::Sha384 => DtlsFingerprintAlgorithm::Sha384,
        fbs::rtc::dtls::types::DtlsFingerprintAlgorithm::Sha512 => DtlsFingerprintAlgorithm::Sha512,
    }
}

pub(crate) fn dtls_fingerprint_algorithm_to_fbs(
    algorithm: DtlsFingerprintAlgorithm,
) -> fbs::rtc::dtls::types::DtlsFingerprintAlgorithm {
    match algorithm {
        DtlsFingerprintAlgorithm::Sha1 => fbs::rtc::dtls::types::DtlsFingerprintAlgorithm::Sha1,
        DtlsFingerprintAlgorithm::Sha224 => fbs::rtc::dtls::types::DtlsFingerprintAlgorithm::Sha224,
        DtlsFingerprintAlgorithm::Sha256 => fbs::rtc::dtls::types::DtlsFingerprintAlgorithm::Sha256,
        DtlsFingerprintAlgorithm::Sha384 => fbs::rtc::dtls::types::DtlsFingerprintAlgorithm::Sha384,
        DtlsFingerprintAlgorithm::Sha512 => fbs::rtc::dtls::types::DtlsFingerprintAlgorithm::Sha512,
    }
}

pub(crate) fn dtls_parameters_from_fbs(
    parameters: fbs::rtc::dtls::types::DtlsParametersRef<'_>,
) -> Result<DtlsParameters, Box<dyn Error + Send + Sync>> {
    Ok(DtlsParameters {
        role: Some(dtls_role_from_fbs(parameters.role()?)),
        fingerprints: parameters
            .fingerprints()?
            .iter()
            .map(|fingerprint| {
                let fingerprint = fingerprint?;

                Ok(DtlsFingerprint {
                    algorithm: dtls_fingerprint_algorithm_from_fbs(fingerprint.algorithm()?),
                    value: fingerprint.value()?.to_string(),
                })
            })
            .collect::<Result<_, Box<dyn Error + Send + Sync>>>()?,
    })
}

pub(crate) fn dtls_parameters_to_fbs(
    parameters: &DtlsParameters,
) -> fbs::rtc::dtls::types::DtlsParameters {
    fbs::rtc::dtls::types::DtlsParameters {
        fingerprints: parameters
            .fingerprints
            .iter()
            .map(|fingerprint| fbs::rtc::dtls::types::DtlsFingerprint {
                algorithm: dtls_fingerprint_algorithm_to_fbs(fingerprint.algorithm),
                value: fingerprint.value.clone(),
            })
            .collect(),
        role: match parameters.role {
            Some(role) => dtls_role_to_fbs(role),
            None => fbs::rtc::dtls::types::DtlsRole::Auto,
        },
    }
}

// RTP.

pub(crate) fn media_kind_from_fbs(kind: fbs::rtc::rtp::types::MediaKind) -> MediaKind {
    match kind {
        fbs::rtc::rtp::types::MediaKind::Audio => MediaKind::Audio,
        fbs::rtc::rtp::types::MediaKind::Video => MediaKind::Video,
    }
}

pub(crate) fn media_kind_to_fbs(kind: MediaKind) -> fbs::rtc::rtp::types::MediaKind {
    match kind {
        MediaKind::Audio => fbs::rtc::rtp::types::MediaKind::Audio,
        MediaKind::Video => fbs::rtc::rtp::types::MediaKind::Video,
    }
}

pub(crate) fn rtp_packet_dump_from_fbs(
    dump: fbs::rtc::rtp::PacketDumpRef<'_>,
) -> Result<RtpPacketDump, Box<dyn Error + Send + Sync>> {
    Ok(RtpPacketDump {
        payload_type: dump.payload_type()?,
        sequence_number: dump.sequence_number()?,
        timestamp: dump.timestamp()?,
        marker: dump.marker()?,
        ssrc: dump.ssrc()?,
        size: dump.size()?,
        payload_size: dump.payload_size()?,
        mid: dump.mid()?.map(ToString::to_string),
        rid: dump.rid()?.map(ToString::to_string),
        rrid: dump.rrid()?.map(ToString::to_string),
        wide_sequence_number: dump.wide_sequence_number()?,
        is_key_frame: dump.is_key_frame()?,
        spatial_layer: dump.spatial_layer()?,
        temporal_layer: dump.temporal_layer()?,
    })
}

pub(crate) fn rtp_stream_dump_from_fbs(
    dump: fbs::rtc::rtp::RtpStreamDumpRef<'_>,
) -> Result<RtpStreamDump, Box<dyn Error + Send + Sync>> {
    Ok(RtpStreamDump {
        params: rtp_stream_params_from_fbs(dump.params()?)?,
        score: dump.score()?,
    })
}

pub(crate) fn rtp_stream_params_from_fbs(
    params: fbs::rtc::rtp::RtpStreamParamsRef<'_>,
) -> Result<RtpStreamParams, Box<dyn Error + Send + Sync>> {
    Ok(RtpStreamParams {
        encoding_idx: params.encoding_idx()?,
        ssrc: params.ssrc()?,
        payload_type: params.payload_type()?,
        mime_type: MimeType::from_str(params.mime_type()?)?,
        clock_rate: params.clock_rate()?,
        rid: params.rid()?.map(ToString::to_string),
        cname: params.cname()?.to_string(),
        rtx_ssrc: params.rtx_ssrc()?,
        rtx_payload_type: params.rtx_payload_type()?,
        use_nack: params.use_nack()?,
        use_pli: params.use_pli()?,
        use_fir: params.use_fir()?,
        use_in_band_fec: params.use_in_band_fec()?,
        use_dtx: params.use_dtx()?,
        spatial_layers: params.spatial_layers()?,
        temporal_layers: params.temporal_layers()?,
    })
}

pub(crate) fn rtcp_feedback_from_fbs(
    rtcp_feedback: fbs::rtc::rtp::types::RtcpFeedbackRef<'_>,
) -> Result<RtcpFeedback, Box<dyn Error + Send + Sync>> {
    Ok(RtcpFeedback::from_type_parameter(
        rtcp_feedback.type_()?,
        rtcp_feedback.parameter()?.unwrap_or_default(),
    )?)
}

pub(crate) fn rtp_parameters_entries_from_fbs(
    entries: Option<
        planus::Vector<
            '_,
            planus::Result<fbs::rtc::rtp::types::KeyValueParametersEntryRef<'_>>,
        >,
    >,
) -> Result<RtpCodecParametersParameters, Box<dyn Error + Send + Sync>> {
    entries
        .iter()
        .flat_map(|entries| entries.iter())
        .map(|entry| {
            let entry = entry?;
            let key = entry.key()?;
            let value = match entry.value()? {
                fbs::rtc::rtp::types::KeyValueParametersValueRef::KeyValueParametersInteger(
                    integer,
                ) => RtpCodecParametersParametersValue::Number(integer.value()?.try_into()?),
                fbs::rtc::rtp::types::KeyValueParametersValueRef::KeyValueParametersDouble(_) => {
                    return Err(format!("unsupported double parameter [key:{key}]").into());
                }
                fbs::rtc::rtp::types::KeyValueParametersValueRef::KeyValueParametersString(
                    string,
                ) => RtpCodecParametersParametersValue::String(string.value()?.to_string().into()),
            };

            Ok((Cow::Owned(key.to_string()), value))
        })
        .collect()
}

pub(crate) fn rtp_parameters_entries_to_fbs(
    parameters: &RtpCodecParametersParameters,
) -> Vec<fbs::rtc::rtp::types::KeyValueParametersEntry> {
    parameters
        .iter()
        .map(|(key, value)| fbs::rtc::rtp::types::KeyValueParametersEntry {
            key: key.to_string(),
            value: match value {
                RtpCodecParametersParametersValue::String(string) => {
                    fbs::rtc::rtp::types::KeyValueParametersValue::KeyValueParametersString(
                        Box::new(fbs::rtc::rtp::types::KeyValueParametersString {
                            value: string.to_string(),
                        }),
                    )
                }
                RtpCodecParametersParametersValue::Number(number) => {
                    fbs::rtc::rtp::types::KeyValueParametersValue::KeyValueParametersInteger(
                        Box::new(fbs::rtc::rtp::types::KeyValueParametersInteger {
                            value: *number as i32,
                        }),
                    )
                }
            },
        })
        .collect()
}

pub(crate) fn rtp_codec_parameters_from_fbs(
    codec: fbs::rtc::rtp::types::RtpCodecParametersRef<'_>,
) -> Result<RtpCodecParameters, Box<dyn Error + Send + Sync>> {
    let parameters = rtp_parameters_entries_from_fbs(codec.parameters()?)?;
    let rtcp_feedback = codec
        .rtcp_feedback()?
        .iter()
        .flat_map(|rtcp_feedback| rtcp_feedback.iter())
        .map(|rtcp_feedback| rtcp_feedback_from_fbs(rtcp_feedback?))
        .collect::<Result<_, _>>()?;

    Ok(match MimeType::from_str(codec.mime_type()?)? {
        MimeType::Audio(mime_type) => RtpCodecParameters::Audio {
            mime_type,
            payload_type: codec.payload_type()?,
            clock_rate: codec.clock_rate()?.try_into()?,
            channels: codec.channels()?.map(NonZeroU8::try_from).transpose()?,
            parameters,
            rtcp_feedback,
        },
        MimeType::Video(mime_type) => RtpCodecParameters::Video {
            mime_type,
            payload_type: codec.payload_type()?,
            clock_rate: codec.clock_rate()?.try_into()?,
            parameters,
            rtcp_feedback,
        },
    })
}

pub(crate) fn rtp_header_extension_uri_from_fbs(
    uri: fbs::rtc::rtp::types::RtpHeaderExtensionUriType,
) -> RtpHeaderExtensionUri {
    match uri {
        fbs::rtc::rtp::types::RtpHeaderExtensionUriType::Mid => RtpHeaderExtensionUri::Mid,
        fbs::rtc::rtp::types::RtpHeaderExtensionUriType::RtpStreamId => {
            RtpHeaderExtensionUri::RtpStreamId
        }
        fbs::rtc::rtp::types::RtpHeaderExtensionUriType::RepairedRtpStreamId => {
            RtpHeaderExtensionUri::RepairRtpStreamId
        }
        fbs::rtc::rtp::types::RtpHeaderExtensionUriType::AbsSendTime => {
            RtpHeaderExtensionUri::AbsSendTime
        }
        fbs::rtc::rtp::types::RtpHeaderExtensionUriType::TransportWideCc01 => {
            RtpHeaderExtensionUri::TransportWideCcDraft01
        }
        fbs::rtc::rtp::types::RtpHeaderExtensionUriType::SsrcAudioLevel => {
            RtpHeaderExtensionUri::SsrcAudioLevel
        }
        fbs::rtc::rtp::types::RtpHeaderExtensionUriType::DependencyDescriptor => {
            RtpHeaderExtensionUri::DependencyDescriptor
        }
        fbs::rtc::rtp::types::RtpHeaderExtensionUriType::VideoOrientation => {
            RtpHeaderExtensionUri::VideoOrientation
        }
        fbs::rtc::rtp::types::RtpHeaderExtensionUriType::AbsCaptureTime => {
            RtpHeaderExtensionUri::AbsCaptureTime
        }
        fbs::rtc::rtp::types::RtpHeaderExtensionUriType::PlayoutDelay => {
            RtpHeaderExtensionUri::PlayoutDelay
        }
        fbs::rtc::rtp::types::RtpHeaderExtensionUriType::MediasoupPacketId => {
            RtpHeaderExtensionUri::MediasoupPacketId
        }
    }
}

pub(crate) fn rtp_header_extension_uri_to_fbs(
    uri: RtpHeaderExtensionUri,
) -> fbs::rtc::rtp::types::RtpHeaderExtensionUriType {
    match uri {
        RtpHeaderExtensionUri::Mid => fbs::rtc::rtp::types::RtpHeaderExtensionUriType::Mid,
        RtpHeaderExtensionUri::RtpStreamId => {
            fbs::rtc::rtp::types::RtpHeaderExtensionUriType::RtpStreamId
        }
        RtpHeaderExtensionUri::RepairRtpStreamId => {
            fbs::rtc::rtp::types::RtpHeaderExtensionUriType::RepairedRtpStreamId
        }
        RtpHeaderExtensionUri::AbsSendTime => {
            fbs::rtc::rtp::types::RtpHeaderExtensionUriType::AbsSendTime
        }
        RtpHeaderExtensionUri::TransportWideCcDraft01 => {
            fbs::rtc::rtp::types::RtpHeaderExtensionUriType::TransportWideCc01
        }
        RtpHeaderExtensionUri::SsrcAudioLevel => {
            fbs::rtc::rtp::types::RtpHeaderExtensionUriType::SsrcAudioLevel
        }
        RtpHeaderExtensionUri::DependencyDescriptor => {
            fbs::rtc::rtp::types::RtpHeaderExtensionUriType::DependencyDescriptor
        }
        RtpHeaderExtensionUri::VideoOrientation => {
            fbs::rtc::rtp::types::RtpHeaderExtensionUriType::VideoOrientation
        }
        RtpHeaderExtensionUri::AbsCaptureTime => {
            fbs::rtc::rtp::types::RtpHeaderExtensionUriType::AbsCaptureTime
        }
        RtpHeaderExtensionUri::PlayoutDelay => {
            fbs::rtc::rtp::types::RtpHeaderExtensionUriType::PlayoutDelay
        }
        RtpHeaderExtensionUri::MediasoupPacketId => {
            fbs::rtc::rtp::types::RtpHeaderExtensionUriType::MediasoupPacketId
        }
    }
}

pub(crate) fn rtp_header_extension_parameters_from_fbs(
    header_extension: fbs::rtc::rtp::types::RtpHeaderExtensionParametersRef<'_>,
) -> Result<RtpHeaderExtensionParameters, Box<dyn Error + Send + Sync>> {
    Ok(RtpHeaderExtensionParameters {
        uri: rtp_header_extension_uri_from_fbs(header_extension.uri()?),
        id: header_extension.id()?,
        encrypt: Some(header_extension.encrypt()?),
        parameters: rtp_parameters_entries_from_fbs(header_extension.parameters()?)?,
    })
}

pub(crate) fn rtp_encoding_parameters_from_fbs(
    encoding: fbs::rtc::rtp::types::RtpEncodingParametersRef<'_>,
) -> Result<RtpEncodingParameters, Box<dyn Error + Send + Sync>> {
    Ok(RtpEncodingParameters {
        ssrc: encoding.ssrc()?,
        rid: encoding.rid()?.map(ToString::to_string),
        codec_payload_type: encoding.codec_payload_type()?,
        rtx: match encoding.rtx()? {
            Some(rtx) => Some(RtpEncodingParametersRtx { ssrc: rtx.ssrc()? }),
            None => None,
        },
        dtx: Some(encoding.dtx()?),
        scalability_mode: encoding.scalability_mode()?.map(ToString::to_string),
        max_bitrate: encoding.max_bitrate()?,
    })
}

pub(crate) fn rtp_encoding_parameters_to_fbs(
    encodings: &[RtpEncodingParameters],
) -> Vec<fbs::rtc::rtp::types::RtpEncodingParameters> {
    encodings
        .iter()
        .map(|encoding| fbs::rtc::rtp::types::RtpEncodingParameters {
            ssrc: encoding.ssrc,
            rid: encoding.rid.clone(),
            codec_payload_type: encoding.codec_payload_type,
            rtx: encoding
                .rtx
                .map(|rtx| Box::new(fbs::rtc::rtp::types::RtpRtxParameters { ssrc: rtx.ssrc })),
            dtx: encoding.dtx.unwrap_or_default(),
            scalability_mode: encoding.scalability_mode.clone(),
            max_bitrate: encoding.max_bitrate,
        })
        .collect()
}

pub(crate) fn rtp_parameters_from_fbs(
    rtp_parameters: fbs::rtc::rtp::types::RtpParametersRef<'_>,
) -> Result<RtpParameters, Box<dyn Error + Send + Sync>> {
    let rtcp = rtp_parameters.rtcp()?;

    Ok(RtpParameters {
        mid: rtp_parameters.mid()?.map(ToString::to_string),
        codecs: rtp_parameters
            .codecs()?
            .iter()
            .map(|codec| rtp_codec_parameters_from_fbs(codec?))
            .collect::<Result<_, _>>()?,
        header_extensions: rtp_parameters
            .header_extensions()?
            .iter()
            .map(|header_extension| rtp_header_extension_parameters_from_fbs(header_extension?))
            .collect::<Result<_, _>>()?,
        encodings: rtp_parameters
            .encodings()?
            .iter()
            .map(|encoding| rtp_encoding_parameters_from_fbs(encoding?))
            .collect::<Result<_, _>>()?,
        rtcp: RtcpParameters {
            cname: rtcp.cname()?.map(ToString::to_string),
            reduced_size: Some(rtcp.reduced_size()?),
        },
        msid: rtp_parameters.msid()?.map(ToString::to_string),
    })
}

pub(crate) fn rtp_parameters_to_fbs(
    rtp_parameters: &RtpParameters,
) -> fbs::rtc::rtp::types::RtpParameters {
    fbs::rtc::rtp::types::RtpParameters {
        mid: rtp_parameters.mid.clone(),
        codecs: rtp_parameters
            .codecs
            .iter()
            .map(|codec| fbs::rtc::rtp::types::RtpCodecParameters {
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

                            fbs::rtc::rtp::types::RtcpFeedback {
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
            .map(|header_extension| fbs::rtc::rtp::types::RtpHeaderExtensionParameters {
                uri: rtp_header_extension_uri_to_fbs(header_extension.uri),
                id: header_extension.id,
                encrypt: header_extension.encrypt.unwrap_or_default(),
                parameters: Some(rtp_parameters_entries_to_fbs(&header_extension.parameters)),
            })
            .collect(),
        encodings: rtp_encoding_parameters_to_fbs(&rtp_parameters.encodings),
        rtcp: Box::new(fbs::rtc::rtp::types::RtcpParameters {
            cname: rtp_parameters.rtcp.cname.clone(),
            reduced_size: rtp_parameters.rtcp.reduced_size.unwrap_or(true),
        }),
        msid: rtp_parameters.msid.clone(),
    }
}

pub(crate) fn rtp_extension_mapping_from_fbs(
    mapping: fbs::rtc::rtp::types::ExtensionMappingRef<'_>,
) -> Result<RtpExtensionMapping, Box<dyn Error + Send + Sync>> {
    Ok(RtpExtensionMapping {
        mid: mapping.mid()?,
        rid: mapping.rid()?,
        rrid: mapping.rrid()?,
        abs_send_time: mapping.abs_send_time()?,
        transport_wide_cc01: mapping.transport_wide_cc01()?,
        ssrc_audio_level: mapping.ssrc_audio_level()?,
        dependency_descriptor: mapping.dependency_descriptor()?,
        video_orientation: mapping.video_orientation()?,
        abs_capture_time: mapping.abs_capture_time()?,
        playout_delay: mapping.playout_delay()?,
        mediasoup_packet_id: mapping.mediasoup_packet_id()?,
    })
}

// SRTP.

pub(crate) fn srtp_crypto_suite_from_fbs(
    crypto_suite: fbs::rtc::srtp::types::SrtpCryptoSuite,
) -> SrtpCryptoSuite {
    match crypto_suite {
        fbs::rtc::srtp::types::SrtpCryptoSuite::AeadAes256Gcm => SrtpCryptoSuite::AeadAes256Gcm,
        fbs::rtc::srtp::types::SrtpCryptoSuite::AeadAes128Gcm => SrtpCryptoSuite::AeadAes128Gcm,
        fbs::rtc::srtp::types::SrtpCryptoSuite::AesCm128HmacSha180 => {
            SrtpCryptoSuite::AesCm128HmacSha180
        }
        fbs::rtc::srtp::types::SrtpCryptoSuite::AesCm128HmacSha132 => {
            SrtpCryptoSuite::AesCm128HmacSha132
        }
    }
}

pub(crate) fn srtp_crypto_suite_to_fbs(
    crypto_suite: SrtpCryptoSuite,
) -> fbs::rtc::srtp::types::SrtpCryptoSuite {
    match crypto_suite {
        SrtpCryptoSuite::AeadAes256Gcm => fbs::rtc::srtp::types::SrtpCryptoSuite::AeadAes256Gcm,
        SrtpCryptoSuite::AeadAes128Gcm => fbs::rtc::srtp::types::SrtpCryptoSuite::AeadAes128Gcm,
        SrtpCryptoSuite::AesCm128HmacSha180 => {
            fbs::rtc::srtp::types::SrtpCryptoSuite::AesCm128HmacSha180
        }
        SrtpCryptoSuite::AesCm128HmacSha132 => {
            fbs::rtc::srtp::types::SrtpCryptoSuite::AesCm128HmacSha132
        }
    }
}

pub(crate) fn srtp_parameters_from_fbs(
    parameters: fbs::rtc::srtp::types::SrtpParametersRef<'_>,
) -> Result<SrtpParameters, Box<dyn Error + Send + Sync>> {
    Ok(SrtpParameters {
        crypto_suite: srtp_crypto_suite_from_fbs(parameters.crypto_suite()?),
        key_base64: parameters.key_base64()?.to_string(),
    })
}

pub(crate) fn srtp_parameters_to_fbs(
    parameters: &SrtpParameters,
) -> fbs::rtc::srtp::types::SrtpParameters {
    fbs::rtc::srtp::types::SrtpParameters {
        crypto_suite: srtp_crypto_suite_to_fbs(parameters.crypto_suite),
        key_base64: parameters.key_base64.clone(),
    }
}

// SCTP.

pub(crate) fn sctp_state_from_fbs(state: fbs::rtc::sctp::types::SctpState) -> SctpState {
    match state {
        fbs::rtc::sctp::types::SctpState::New => SctpState::New,
        fbs::rtc::sctp::types::SctpState::Connecting => SctpState::Connecting,
        fbs::rtc::sctp::types::SctpState::Connected => SctpState::Connected,
        fbs::rtc::sctp::types::SctpState::Failed => SctpState::Failed,
        fbs::rtc::sctp::types::SctpState::Closed => SctpState::Closed,
    }
}

pub(crate) fn sctp_zero_checksum_to_fbs(
    zero_checksum: SctpZeroChecksum,
) -> fbs::rtc::sctp::types::SctpZeroChecksum {
    match zero_checksum {
        SctpZeroChecksum::SctpOverDtls => fbs::rtc::sctp::types::SctpZeroChecksum::SctpOverDtls,
        SctpZeroChecksum::TrustedNetwork => fbs::rtc::sctp::types::SctpZeroChecksum::TrustedNetwork,
        SctpZeroChecksum::None => fbs::rtc::sctp::types::SctpZeroChecksum::None,
    }
}

pub(crate) fn sctp_parameters_from_fbs(
    parameters: fbs::rtc::sctp::types::SctpParametersRef<'_>,
) -> Result<SctpParameters, Box<dyn Error + Send + Sync>> {
    Ok(SctpParameters {
        port: parameters.port()?,
        max_send_message_size: parameters.max_send_message_size()?,
        max_receive_message_size: parameters.max_receive_message_size()?,
        send_buffer_size: parameters.send_buffer_size()?,
        per_stream_send_queue_limit: parameters.per_stream_send_queue_limit()?,
        max_receiver_window_buffer_size: parameters.max_receiver_window_buffer_size()?,
        is_data_channel: parameters.is_data_channel()?,
    })
}

pub(crate) fn sctp_negotiated_capabilities_from_fbs(
    capabilities: fbs::rtc::sctp::types::SctpNegotiatedCapabilitiesRef<'_>,
) -> Result<SctpNegotiatedCapabilities, Box<dyn Error + Send + Sync>> {
    Ok(SctpNegotiatedCapabilities {
        negotiated_max_outbound_streams: capabilities.negotiated_max_outbound_streams()?,
        negotiated_max_inbound_streams: capabilities.negotiated_max_inbound_streams()?,
    })
}

pub(crate) fn sctp_stream_parameters_from_fbs(
    parameters: fbs::rtc::sctp::types::SctpStreamParametersRef<'_>,
) -> Result<SctpStreamParameters, Box<dyn Error + Send + Sync>> {
    Ok(SctpStreamParameters {
        stream_id: parameters.stream_id()?,
        ordered: parameters.ordered()?.unwrap_or(false),
        max_packet_life_time: parameters.max_packet_life_time()?,
        max_retransmits: parameters.max_retransmits()?,
    })
}

pub(crate) fn sctp_stream_parameters_to_fbs(
    parameters: &SctpStreamParameters,
) -> fbs::rtc::sctp::types::SctpStreamParameters {
    fbs::rtc::sctp::types::SctpStreamParameters {
        stream_id: parameters.stream_id,
        ordered: Some(parameters.ordered),
        max_packet_life_time: parameters.max_packet_life_time,
        max_retransmits: parameters.max_retransmits,
    }
}

// Transport.

pub(crate) fn transport_port_range_to_fbs(
    port_range: Option<&RangeInclusive<u16>>,
) -> fbs::rtc::transport_types::PortRange {
    match port_range {
        Some(port_range) => fbs::rtc::transport_types::PortRange {
            min: *port_range.start(),
            max: *port_range.end(),
        },
        None => fbs::rtc::transport_types::PortRange { min: 0, max: 0 },
    }
}

pub(crate) fn transport_socket_flags_to_fbs(
    flags: Option<TransportSocketFlags>,
) -> fbs::rtc::transport_types::SocketFlags {
    let flags = flags.unwrap_or_default();

    fbs::rtc::transport_types::SocketFlags {
        ipv6_only: flags.ipv6_only.unwrap_or_default(),
        udp_reuse_port: flags.udp_reuse_port.unwrap_or_default(),
    }
}

pub(crate) fn transport_protocol_from_fbs(
    protocol: fbs::rtc::transport_types::Protocol,
) -> TransportProtocol {
    match protocol {
        fbs::rtc::transport_types::Protocol::Udp => TransportProtocol::Udp,
        fbs::rtc::transport_types::Protocol::Tcp => TransportProtocol::Tcp,
    }
}

pub(crate) fn transport_protocol_to_fbs(
    protocol: TransportProtocol,
) -> fbs::rtc::transport_types::Protocol {
    match protocol {
        TransportProtocol::Udp => fbs::rtc::transport_types::Protocol::Udp,
        TransportProtocol::Tcp => fbs::rtc::transport_types::Protocol::Tcp,
    }
}

pub(crate) fn transport_listen_info_to_fbs(
    listen_info: &TransportListenInfo,
) -> fbs::rtc::transport_types::ListenInfo {
    fbs::rtc::transport_types::ListenInfo {
        protocol: transport_protocol_to_fbs(listen_info.protocol),
        ip: listen_info.ip.to_string(),
        announced_address: listen_info.announced_address.clone(),
        expose_internal_ip: listen_info.expose_internal_ip.unwrap_or_default(),
        port: listen_info.port.unwrap_or(0),
        port_range: Box::new(transport_port_range_to_fbs(listen_info.port_range.as_ref())),
        flags: Box::new(transport_socket_flags_to_fbs(listen_info.flags)),
        send_buffer_size: listen_info.send_buffer_size.unwrap_or(0),
        recv_buffer_size: listen_info.recv_buffer_size.unwrap_or(0),
        tcp_validation_timeout_ms: listen_info.tcp_validation_timeout_ms.unwrap_or(10000),
    }
}

pub(crate) fn transport_tuple_from_fbs(
    tuple: fbs::rtc::TransportTupleRef<'_>,
) -> Result<TransportTuple, Box<dyn Error + Send + Sync>> {
    let local_address = tuple.local_address()?.to_string();
    let local_port = tuple.local_port()?;
    let protocol = transport_protocol_from_fbs(tuple.protocol()?);

    Ok(match (tuple.remote_ip()?, tuple.remote_port()?) {
        (Some(remote_ip), Some(remote_port)) => TransportTuple::WithRemote {
            local_address,
            local_port,
            remote_ip: remote_ip.parse()?,
            remote_port,
            protocol,
        },
        _ => TransportTuple::LocalOnly {
            local_address,
            local_port,
            protocol,
        },
    })
}

// Worker.

pub(crate) fn worker_dump_from_fbs(
    dump: fbs::WorkerDumpRef<'_>,
) -> Result<WorkerDump, Box<dyn Error + Send + Sync>> {
    let channel_message_handlers = dump.channel_message_handlers()?;

    Ok(WorkerDump {
        router_ids: dump
            .router_ids()?
            .iter()
            .map(|id| Ok(RouterId::from_str(id?)?))
            .collect::<Result<_, Box<dyn Error + Send + Sync>>>()?,
        webrtc_server_ids: dump
            .web_rtc_server_ids()?
            .iter()
            .map(|id| Ok(WebRtcServerId::from_str(id?)?))
            .collect::<Result<_, Box<dyn Error + Send + Sync>>>()?,
        channel_message_handlers: ChannelMessageHandlers {
            channel_request_handlers: channel_message_handlers
                .channel_request_handlers()?
                .iter()
                .map(|id| Ok(Uuid::parse_str(id?)?))
                .collect::<Result<_, Box<dyn Error + Send + Sync>>>()?,
            channel_notification_handlers: channel_message_handlers
                .channel_notification_handlers()?
                .iter()
                .map(|id| Ok(Uuid::parse_str(id?)?))
                .collect::<Result<_, Box<dyn Error + Send + Sync>>>()?,
        },
    })
}
