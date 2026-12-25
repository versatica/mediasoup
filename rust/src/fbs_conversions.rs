//! Conversions between Rust and FlatBuffers data structures, with the same
//! functions, in the same order, as `node/src/fbsConversions.ts`.

use mediasoup_sys::fbs;
use mediasoup_types::{
    CertificateStats, CodecStats, ConsumerDump, ConsumerFirTraceInfo, ConsumerId,
    ConsumerKeyFrameTraceInfo, ConsumerLayers, ConsumerPliTraceInfo, ConsumerRtpTraceInfo,
    ConsumerScore, ConsumerTraceEventData, ConsumerTraceEventDirection, ConsumerTraceEventType,
    ConsumerType, DataConsumerDump, DataConsumerId, DataConsumerStats, DataConsumerType,
    DataProducerDump, DataProducerId, DataProducerStats, DataProducerType, DirectTransportDump,
    DtlsFingerprint, DtlsFingerprintAlgorithm, DtlsParameters, DtlsRole, DtlsState, IceCandidate,
    IceCandidateTcpType, IceCandidateType, IceParameters, IceRole, IceState, InboundRtpStats,
    MediaKind, MimeType, OutboundRtpStats, PipeTransportDump, PlainTransportDump, ProducerDump,
    ProducerFirTraceInfo, ProducerId, ProducerKeyFrameTraceInfo, ProducerPliTraceInfo,
    ProducerRtpTraceInfo, ProducerScore, ProducerSrTraceInfo, ProducerTraceEventData,
    ProducerTraceEventDirection, ProducerTraceEventType, ProducerType, ProducerVideoOrientation,
    RemoteInboundRtpStats, RemoteOutboundRtpStats, Rotation, RouterDump, RouterId, RtcpFeedback,
    RtcpParameters, RtpCodecParameters, RtpCodecParametersParameters,
    RtpCodecParametersParametersValue, RtpCodecsEncodingsMapping, RtpCodecsEncodingsMappingCodec,
    RtpCodecsEncodingsMappingEncoding, RtpEncodingParameters, RtpEncodingParametersRtx,
    RtpExtensionMapping, RtpHeaderExtensionParameters, RtpHeaderExtensionUri, RtpListenerDump,
    RtpObserverId, RtpPacketDump, RtpParameters, RtpStreamDump, RtpStreamParams, SctpListenerDump,
    SctpNegotiatedCapabilities, SctpParameters, SctpState, SctpStreamParameters,
    SctpTransportStats, SctpZeroChecksum, SrtpCryptoSuite, SrtpParameters, Stats,
    TransportBweTraceInfo, TransportId, TransportListenInfo, TransportProtocol,
    TransportSocketFlags, TransportStats, TransportStatsDtlsRole, TransportStatsSrtpCipher,
    TransportStatsTlsVersion, TransportTraceEventData, TransportTraceEventDirection,
    TransportTraceEventType, TransportTuple, TupleStats, WebRtcServerDump,
    WebRtcServerDumpIceUsernameFragment, WebRtcServerDumpIpPort, WebRtcServerId,
    WebRtcTransportDump, WorkerDump, WorkerDumpChannelMessageHandlers,
};
use nohash_hasher::IntMap;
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
) -> impl planus::WriteAs<planus::Offset<fbs::rtc::dtls::types::DtlsParameters>> + '_ {
    fbs::rtc::dtls::types::DtlsParameters::builder()
        .fingerprints(vector_to_fbs(
            parameters.fingerprints.iter(),
            |fingerprint| {
                fbs::rtc::dtls::types::DtlsFingerprint::builder()
                    .algorithm(dtls_fingerprint_algorithm_to_fbs(fingerprint.algorithm))
                    .value(fingerprint.value.as_str())
            },
        ))
        .role(match parameters.role {
            Some(role) => dtls_role_to_fbs(role),
            None => fbs::rtc::dtls::types::DtlsRole::Auto,
        })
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
        planus::Vector<'_, planus::Result<fbs::rtc::rtp::types::KeyValueParametersEntryRef<'_>>>,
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
                ) => RtpCodecParametersParametersValue::Number(i64::from(integer.value()?)),
                fbs::rtc::rtp::types::KeyValueParametersValueRef::KeyValueParametersDouble(
                    double,
                ) => RtpCodecParametersParametersValue::Double(double.value()?),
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
) -> impl planus::WriteAs<
    planus::Offset<[planus::Offset<fbs::rtc::rtp::types::KeyValueParametersEntry>]>,
> + planus::WriteAsOptional<
    planus::Offset<[planus::Offset<fbs::rtc::rtp::types::KeyValueParametersEntry>]>,
> + '_ {
    vector_to_fbs(parameters.iter(), |(key, value)| {
        fbs::rtc::rtp::types::KeyValueParametersEntry::builder()
            .key(key.as_ref())
            .value(RtpParametersEntryValueFbs(value))
    })
}

/// Writes the `KeyValueParametersValue` union of a parameters entry. The planus builder of each
/// variant has its own type, so a single expression cannot pick the variant at runtime.
struct RtpParametersEntryValueFbs<'a>(&'a RtpCodecParametersParametersValue);

impl planus::WriteAsUnion<fbs::rtc::rtp::types::KeyValueParametersValue>
    for RtpParametersEntryValueFbs<'_>
{
    fn prepare(
        &self,
        builder: &mut planus::Builder,
    ) -> planus::UnionOffset<fbs::rtc::rtp::types::KeyValueParametersValue> {
        match self.0 {
            RtpCodecParametersParametersValue::String(string) => {
                fbs::rtc::rtp::types::KeyValueParametersValue::builder()
                    .key_value_parameters_string(
                        fbs::rtc::rtp::types::KeyValueParametersString::builder()
                            .value(string.as_ref()),
                    )
                    .finish(builder)
            }
            RtpCodecParametersParametersValue::Number(number) => {
                fbs::rtc::rtp::types::KeyValueParametersValue::builder()
                    .key_value_parameters_integer(
                        fbs::rtc::rtp::types::KeyValueParametersInteger::builder()
                            .value(*number as i32),
                    )
                    .finish(builder)
            }
            RtpCodecParametersParametersValue::Double(double) => {
                fbs::rtc::rtp::types::KeyValueParametersValue::builder()
                    .key_value_parameters_double(
                        fbs::rtc::rtp::types::KeyValueParametersDouble::builder().value(*double),
                    )
                    .finish(builder)
            }
        }
    }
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
            channels: NonZeroU8::try_from(
                codec.channels()?.ok_or("missing channels in audio codec")?,
            )?,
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
) -> impl planus::WriteAs<
    planus::Offset<[planus::Offset<fbs::rtc::rtp::types::RtpEncodingParameters>]>,
> + '_ {
    vector_to_fbs(encodings.iter(), |encoding| {
        fbs::rtc::rtp::types::RtpEncodingParameters::builder()
            .ssrc(encoding.ssrc)
            .rid(encoding.rid.as_deref())
            .codec_payload_type(encoding.codec_payload_type)
            .rtx(
                encoding
                    .rtx
                    .map(|rtx| fbs::rtc::rtp::types::RtpRtxParameters::builder().ssrc(rtx.ssrc)),
            )
            .dtx(encoding.dtx.unwrap_or_default())
            .scalability_mode(encoding.scalability_mode.as_deref())
            .max_bitrate(encoding.max_bitrate)
    })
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
) -> impl planus::WriteAs<planus::Offset<fbs::rtc::rtp::types::RtpParameters>> + '_ {
    fbs::rtc::rtp::types::RtpParameters::builder()
        .mid(rtp_parameters.mid.as_deref())
        .codecs(vector_to_fbs(rtp_parameters.codecs.iter(), |codec| {
            fbs::rtc::rtp::types::RtpCodecParameters::builder()
                .mime_type(codec.mime_type().as_str())
                .payload_type(codec.payload_type())
                .clock_rate(codec.clock_rate().get())
                .channels(match codec {
                    RtpCodecParameters::Audio { channels, .. } => Some(channels.get()),
                    RtpCodecParameters::Video { .. } => None,
                })
                .parameters(rtp_parameters_entries_to_fbs(codec.parameters()))
                .rtcp_feedback(vector_to_fbs(
                    codec.rtcp_feedback().iter(),
                    |rtcp_feedback| {
                        let (r#type, parameter) = rtcp_feedback.as_type_parameter();

                        fbs::rtc::rtp::types::RtcpFeedback::builder()
                            .type_(r#type)
                            .parameter(parameter)
                    },
                ))
        }))
        .header_extensions(vector_to_fbs(
            rtp_parameters.header_extensions.iter(),
            |header_extension| {
                fbs::rtc::rtp::types::RtpHeaderExtensionParameters::builder()
                    .uri(rtp_header_extension_uri_to_fbs(header_extension.uri))
                    .id(header_extension.id)
                    .encrypt(header_extension.encrypt.unwrap_or_default())
                    .parameters(rtp_parameters_entries_to_fbs(&header_extension.parameters))
            },
        ))
        .encodings(rtp_encoding_parameters_to_fbs(&rtp_parameters.encodings))
        .rtcp(
            fbs::rtc::rtp::types::RtcpParameters::builder()
                .cname(rtp_parameters.rtcp.cname.as_deref())
                .reduced_size(rtp_parameters.rtcp.reduced_size.unwrap_or(true)),
        )
        .msid(rtp_parameters.msid.as_deref())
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
) -> impl planus::WriteAs<planus::Offset<fbs::rtc::srtp::types::SrtpParameters>>
       + planus::WriteAsOptional<planus::Offset<fbs::rtc::srtp::types::SrtpParameters>>
       + '_ {
    fbs::rtc::srtp::types::SrtpParameters::builder()
        .crypto_suite(srtp_crypto_suite_to_fbs(parameters.crypto_suite))
        .key_base64(parameters.key_base64.as_str())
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
) -> impl planus::WriteAs<planus::Offset<fbs::rtc::sctp::types::SctpStreamParameters>>
       + planus::WriteAsOptional<planus::Offset<fbs::rtc::sctp::types::SctpStreamParameters>> {
    fbs::rtc::sctp::types::SctpStreamParameters::builder()
        .stream_id(parameters.stream_id)
        .ordered(Some(parameters.ordered))
        .max_packet_life_time(parameters.max_packet_life_time)
        .max_retransmits(parameters.max_retransmits)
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
) -> impl planus::WriteAs<
    planus::Offset<fbs::rtc::transport_types::ListenInfo>,
    Prepared = planus::Offset<fbs::rtc::transport_types::ListenInfo>,
> + planus::WriteAsOptional<planus::Offset<fbs::rtc::transport_types::ListenInfo>>
       + '_ {
    TransportListenInfoFbs(listen_info)
}

/// Writes a `ListenInfo` leaving out a `tcp_validation_timeout_ms` that the user did not set, so
/// that the worker takes its FBS default. The planus builder of the table cannot do it in a single
/// expression, since leaving a field out gives the builder another type.
struct TransportListenInfoFbs<'a>(&'a TransportListenInfo);

impl planus::WriteAsOptional<planus::Offset<fbs::rtc::transport_types::ListenInfo>>
    for TransportListenInfoFbs<'_>
{
    type Prepared = planus::Offset<fbs::rtc::transport_types::ListenInfo>;

    fn prepare(&self, builder: &mut planus::Builder) -> Option<Self::Prepared> {
        Some(planus::WriteAs::prepare(self, builder))
    }
}

impl planus::WriteAs<planus::Offset<fbs::rtc::transport_types::ListenInfo>>
    for TransportListenInfoFbs<'_>
{
    type Prepared = planus::Offset<fbs::rtc::transport_types::ListenInfo>;

    fn prepare(&self, builder: &mut planus::Builder) -> Self::Prepared {
        let listen_info = self.0;
        let listen_info_builder = fbs::rtc::transport_types::ListenInfo::builder()
            .protocol(transport_protocol_to_fbs(listen_info.protocol))
            .ip(listen_info.ip.to_string())
            .announced_address(listen_info.announced_address.as_deref())
            .expose_internal_ip(listen_info.expose_internal_ip.unwrap_or_default())
            .port(listen_info.port.unwrap_or(0))
            .port_range(transport_port_range_to_fbs(listen_info.port_range.as_ref()))
            .flags(transport_socket_flags_to_fbs(listen_info.flags))
            .send_buffer_size(listen_info.send_buffer_size.unwrap_or(0))
            .recv_buffer_size(listen_info.recv_buffer_size.unwrap_or(0));

        match listen_info.tcp_validation_timeout_ms {
            Some(tcp_validation_timeout_ms) => listen_info_builder
                .tcp_validation_timeout_ms(tcp_validation_timeout_ms)
                .finish(builder),
            None => listen_info_builder
                .tcp_validation_timeout_ms_as_default()
                .finish(builder),
        }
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
        router_ids: ids_from_fbs::<RouterId, _>(dump.router_ids()?)?,
        webrtc_server_ids: ids_from_fbs::<WebRtcServerId, _>(dump.web_rtc_server_ids()?)?,
        channel_message_handlers: WorkerDumpChannelMessageHandlers {
            channel_request_handlers: ids_from_fbs::<Uuid, _>(
                channel_message_handlers.channel_request_handlers()?,
            )?,
            channel_notification_handlers: ids_from_fbs::<Uuid, _>(
                channel_message_handlers.channel_notification_handlers()?,
            )?,
        },
    })
}

// Router.

pub(crate) fn router_dump_from_fbs(
    dump: fbs::rtc::RouterDumpRef<'_>,
) -> Result<RouterDump, Box<dyn Error + Send + Sync>> {
    Ok(RouterDump {
        id: RouterId::from_str(dump.id()?)?,
        transport_ids: ids_from_fbs::<TransportId, _>(dump.transport_ids()?)?,
        rtp_observer_ids: ids_from_fbs::<RtpObserverId, _>(dump.rtp_observer_ids()?)?,
        map_producer_id_consumer_ids: dump
            .map_producer_id_consumer_ids()?
            .iter()
            .map(|entry| {
                let entry = entry?;

                Ok((
                    ProducerId::from_str(entry.producer_id()?)?,
                    ids_from_fbs::<ConsumerId, _>(entry.consumer_ids()?)?,
                ))
            })
            .collect::<Result<_, Box<dyn Error + Send + Sync>>>()?,
        map_consumer_id_producer_id: dump
            .map_consumer_id_producer_id()?
            .iter()
            .map(|entry| {
                let entry = entry?;

                Ok((
                    ConsumerId::from_str(entry.consumer_id()?)?,
                    ProducerId::from_str(entry.producer_id()?)?,
                ))
            })
            .collect::<Result<_, Box<dyn Error + Send + Sync>>>()?,
        map_producer_id_observer_ids: dump
            .map_producer_id_observer_ids()?
            .iter()
            .map(|entry| {
                let entry = entry?;

                Ok((
                    ProducerId::from_str(entry.producer_id()?)?,
                    ids_from_fbs::<RtpObserverId, _>(entry.observer_ids()?)?,
                ))
            })
            .collect::<Result<_, Box<dyn Error + Send + Sync>>>()?,
        map_data_producer_id_data_consumer_ids: dump
            .map_data_producer_id_data_consumer_ids()?
            .iter()
            .map(|entry| {
                let entry = entry?;

                Ok((
                    DataProducerId::from_str(entry.data_producer_id()?)?,
                    ids_from_fbs::<DataConsumerId, _>(entry.data_consumer_ids()?)?,
                ))
            })
            .collect::<Result<_, Box<dyn Error + Send + Sync>>>()?,
        map_data_consumer_id_data_producer_id: dump
            .map_data_consumer_id_data_producer_id()?
            .iter()
            .map(|entry| {
                let entry = entry?;

                Ok((
                    DataConsumerId::from_str(entry.data_consumer_id()?)?,
                    DataProducerId::from_str(entry.data_producer_id()?)?,
                ))
            })
            .collect::<Result<_, Box<dyn Error + Send + Sync>>>()?,
    })
}

// WebRtcServer.

pub(crate) fn webrtc_server_dump_from_fbs(
    dump: fbs::rtc::WebRtcServerDumpRef<'_>,
) -> Result<WebRtcServerDump, Box<dyn Error + Send + Sync>> {
    let ip_port_from_fbs = |ip_port: planus::Result<fbs::rtc::WebRtcServerIpPortRef<'_>>| -> Result<WebRtcServerDumpIpPort, Box<dyn Error + Send + Sync>> {
        let ip_port = ip_port?;

        Ok(WebRtcServerDumpIpPort {
            ip: ip_port.ip()?.parse()?,
            port: ip_port.port()?,
        })
    };

    Ok(WebRtcServerDump {
        id: WebRtcServerId::from_str(dump.id()?)?,
        udp_sockets: dump
            .udp_sockets()?
            .iter()
            .map(ip_port_from_fbs)
            .collect::<Result<_, _>>()?,
        tcp_servers: dump
            .tcp_servers()?
            .iter()
            .map(ip_port_from_fbs)
            .collect::<Result<_, _>>()?,
        webrtc_transport_ids: ids_from_fbs::<TransportId, _>(dump.web_rtc_transport_ids()?)?,
        local_ice_username_fragments: dump
            .local_ice_username_fragments()?
            .iter()
            .map(|fragment| {
                let fragment = fragment?;

                Ok(WebRtcServerDumpIceUsernameFragment {
                    local_ice_username_fragment: fragment
                        .local_ice_username_fragment()?
                        .to_string(),
                    webrtc_transport_id: TransportId::from_str(fragment.web_rtc_transport_id()?)?,
                })
            })
            .collect::<Result<_, Box<dyn Error + Send + Sync>>>()?,
    })
}

// Transport.

/// Fields of the `base` table of the FBS dump of every transport, which every transport dump
/// copies into its own fields.
struct TransportBaseDump {
    id: TransportId,
    producer_ids: Vec<ProducerId>,
    consumer_ids: Vec<ConsumerId>,
    map_ssrc_consumer_id: IntMap<u32, ConsumerId>,
    map_rtx_ssrc_consumer_id: IntMap<u32, ConsumerId>,
    recv_rtp_extension_mapping: RtpExtensionMapping,
    rtp_listener: RtpListenerDump,
    max_send_message_size: u32,
    max_receive_message_size: u32,
    data_producer_ids: Vec<DataProducerId>,
    data_consumer_ids: Vec<DataConsumerId>,
    sctp_parameters: Option<SctpParameters>,
    sctp_state: Option<SctpState>,
    sctp_negotiated_capabilities: Option<SctpNegotiatedCapabilities>,
    sctp_listener: Option<SctpListenerDump>,
    trace_event_types: Vec<TransportTraceEventType>,
}

fn transport_base_dump_from_fbs(
    dump: fbs::rtc::TransportBaseDumpRef<'_>,
) -> Result<TransportBaseDump, Box<dyn Error + Send + Sync>> {
    let ssrc_consumer_ids_from_fbs = |entries: planus::Vector<
        '_,
        planus::Result<fbs::rtc::TransportSsrcConsumerEntryRef<'_>>,
    >| {
        entries
            .iter()
            .map(|entry| {
                let entry = entry?;

                Ok((entry.ssrc()?, ConsumerId::from_str(entry.consumer_id()?)?))
            })
            .collect::<Result<_, Box<dyn Error + Send + Sync>>>()
    };

    Ok(TransportBaseDump {
        id: TransportId::from_str(dump.id()?)?,
        producer_ids: ids_from_fbs::<ProducerId, _>(dump.producer_ids()?)?,
        consumer_ids: ids_from_fbs::<ConsumerId, _>(dump.consumer_ids()?)?,
        map_ssrc_consumer_id: ssrc_consumer_ids_from_fbs(dump.map_ssrc_consumer_id()?)?,
        map_rtx_ssrc_consumer_id: ssrc_consumer_ids_from_fbs(dump.map_rtx_ssrc_consumer_id()?)?,
        data_producer_ids: ids_from_fbs::<DataProducerId, _>(dump.data_producer_ids()?)?,
        data_consumer_ids: ids_from_fbs::<DataConsumerId, _>(dump.data_consumer_ids()?)?,
        recv_rtp_extension_mapping: rtp_extension_mapping_from_fbs(
            dump.recv_rtp_extension_mapping()?,
        )?,
        rtp_listener: rtp_listener_dump_from_fbs(dump.rtp_listener()?)?,
        max_send_message_size: dump.max_send_message_size()?,
        max_receive_message_size: dump.max_receive_message_size()?,
        sctp_parameters: dump
            .sctp_parameters()?
            .map(sctp_parameters_from_fbs)
            .transpose()?,
        sctp_state: dump.sctp_state()?.map(sctp_state_from_fbs),
        sctp_negotiated_capabilities: dump
            .sctp_negotiated_capabilities()?
            .map(sctp_negotiated_capabilities_from_fbs)
            .transpose()?,
        sctp_listener: dump
            .sctp_listener()?
            .map(sctp_listener_dump_from_fbs)
            .transpose()?,
        trace_event_types: dump
            .trace_event_types()?
            .iter()
            .map(|event_type| Ok(transport_trace_event_type_from_fbs(event_type?)))
            .collect::<Result<_, Box<dyn Error + Send + Sync>>>()?,
    })
}

pub(crate) fn rtp_listener_dump_from_fbs(
    dump: fbs::rtc::RtpListenerDumpRef<'_>,
) -> Result<RtpListenerDump, Box<dyn Error + Send + Sync>> {
    Ok(RtpListenerDump {
        ssrc_table: dump
            .ssrc_table()?
            .iter()
            .map(|entry| {
                let entry = entry?;

                Ok((entry.ssrc()?, ProducerId::from_str(entry.producer_id()?)?))
            })
            .collect::<Result<_, Box<dyn Error + Send + Sync>>>()?,
        mid_table: dump
            .mid_table()?
            .iter()
            .map(|entry| {
                let entry = entry?;

                Ok((
                    entry.mid()?.to_string(),
                    ProducerId::from_str(entry.producer_id()?)?,
                ))
            })
            .collect::<Result<_, Box<dyn Error + Send + Sync>>>()?,
        rid_table: dump
            .rid_table()?
            .iter()
            .map(|entry| {
                let entry = entry?;

                Ok((
                    entry.rid()?.to_string(),
                    ProducerId::from_str(entry.producer_id()?)?,
                ))
            })
            .collect::<Result<_, Box<dyn Error + Send + Sync>>>()?,
    })
}

pub(crate) fn sctp_listener_dump_from_fbs(
    dump: fbs::rtc::SctpListenerDumpRef<'_>,
) -> Result<SctpListenerDump, Box<dyn Error + Send + Sync>> {
    Ok(SctpListenerDump {
        stream_id_table: dump
            .stream_id_table()?
            .iter()
            .map(|entry| {
                let entry = entry?;

                Ok((
                    entry.stream_id()?,
                    DataProducerId::from_str(entry.data_producer_id()?)?,
                ))
            })
            .collect::<Result<_, Box<dyn Error + Send + Sync>>>()?,
    })
}

pub(crate) fn transport_trace_event_data_from_fbs(
    trace: fbs::rtc::TransportTraceNotificationRef<'_>,
) -> Result<TransportTraceEventData, Box<dyn Error + Send + Sync>> {
    let direction = match trace.direction()? {
        fbs::rtc::transport_types::TraceDirection::DirectionIn => TransportTraceEventDirection::In,
        fbs::rtc::transport_types::TraceDirection::DirectionOut => {
            TransportTraceEventDirection::Out
        }
    };

    match trace.type_()? {
        fbs::rtc::transport_types::TraceEventType::Bwe => {
            let Some(fbs::rtc::TransportTraceInfoRef::TransportBweTraceInfo(info)) =
                trace.info()?
            else {
                return Err("wrong info in BWE trace event".into());
            };

            Ok(TransportTraceEventData::Bwe {
                timestamp: trace.timestamp()?,
                direction,
                info: TransportBweTraceInfo {
                    desired_bitrate: info.desired_bitrate()?,
                    min_bitrate: info.min_bitrate()?,
                    max_bitrate: info.max_bitrate()?,
                    available_bitrate: info.available_bitrate()?,
                },
            })
        }
        fbs::rtc::transport_types::TraceEventType::Probation => {
            let Some(fbs::rtc::TransportTraceInfoRef::TransportProbationTraceInfo(info)) =
                trace.info()?
            else {
                return Err("wrong info in probation trace event".into());
            };

            Ok(TransportTraceEventData::Probation {
                timestamp: trace.timestamp()?,
                direction,
                info: rtp_packet_dump_from_fbs(info.rtp_packet()?)?,
            })
        }
    }
}

pub(crate) fn transport_trace_event_type_from_fbs(
    event_type: fbs::rtc::transport_types::TraceEventType,
) -> TransportTraceEventType {
    match event_type {
        fbs::rtc::transport_types::TraceEventType::Probation => TransportTraceEventType::Probation,
        fbs::rtc::transport_types::TraceEventType::Bwe => TransportTraceEventType::Bwe,
    }
}

pub(crate) fn transport_trace_event_type_to_fbs(
    event_type: TransportTraceEventType,
) -> fbs::rtc::transport_types::TraceEventType {
    match event_type {
        TransportTraceEventType::Probation => fbs::rtc::transport_types::TraceEventType::Probation,
        TransportTraceEventType::Bwe => fbs::rtc::transport_types::TraceEventType::Bwe,
    }
}

// WebRtcTransport.

pub(crate) fn webrtc_transport_dump_from_fbs(
    dump: fbs::rtc::WebRtcTransportDumpRef<'_>,
) -> Result<WebRtcTransportDump, Box<dyn Error + Send + Sync>> {
    let base = transport_base_dump_from_fbs(dump.base()?)?;

    Ok(WebRtcTransportDump {
        id: base.id,
        producer_ids: base.producer_ids,
        consumer_ids: base.consumer_ids,
        map_ssrc_consumer_id: base.map_ssrc_consumer_id,
        map_rtx_ssrc_consumer_id: base.map_rtx_ssrc_consumer_id,
        recv_rtp_extension_mapping: base.recv_rtp_extension_mapping,
        rtp_listener: base.rtp_listener,
        max_send_message_size: base.max_send_message_size,
        max_receive_message_size: base.max_receive_message_size,
        data_producer_ids: base.data_producer_ids,
        data_consumer_ids: base.data_consumer_ids,
        sctp_parameters: base.sctp_parameters,
        sctp_state: base.sctp_state,
        sctp_negotiated_capabilities: base.sctp_negotiated_capabilities,
        sctp_listener: base.sctp_listener,
        trace_event_types: base.trace_event_types,
        ice_role: ice_role_from_fbs(dump.ice_role()?),
        ice_parameters: ice_parameters_from_fbs(dump.ice_parameters()?)?,
        ice_candidates: dump
            .ice_candidates()?
            .iter()
            .map(|candidate| ice_candidate_from_fbs(candidate?))
            .collect::<Result<_, _>>()?,
        ice_state: ice_state_from_fbs(dump.ice_state()?),
        ice_selected_tuple: dump
            .ice_selected_tuple()?
            .map(transport_tuple_from_fbs)
            .transpose()?,
        dtls_parameters: dtls_parameters_from_fbs(dump.dtls_parameters()?)?,
        dtls_state: dtls_state_from_fbs(dump.dtls_state()?),
    })
}

// PlainTransport.

pub(crate) fn plain_transport_dump_from_fbs(
    dump: fbs::rtc::PlainTransportDumpRef<'_>,
) -> Result<PlainTransportDump, Box<dyn Error + Send + Sync>> {
    let base = transport_base_dump_from_fbs(dump.base()?)?;

    Ok(PlainTransportDump {
        id: base.id,
        producer_ids: base.producer_ids,
        consumer_ids: base.consumer_ids,
        map_ssrc_consumer_id: base.map_ssrc_consumer_id,
        map_rtx_ssrc_consumer_id: base.map_rtx_ssrc_consumer_id,
        recv_rtp_extension_mapping: base.recv_rtp_extension_mapping,
        rtp_listener: base.rtp_listener,
        max_send_message_size: base.max_send_message_size,
        max_receive_message_size: base.max_receive_message_size,
        data_producer_ids: base.data_producer_ids,
        data_consumer_ids: base.data_consumer_ids,
        sctp_parameters: base.sctp_parameters,
        sctp_state: base.sctp_state,
        sctp_negotiated_capabilities: base.sctp_negotiated_capabilities,
        sctp_listener: base.sctp_listener,
        trace_event_types: base.trace_event_types,
        rtcp_mux: dump.rtcp_mux()?,
        comedia: dump.comedia()?,
        tuple: transport_tuple_from_fbs(dump.tuple()?)?,
        rtcp_tuple: dump
            .rtcp_tuple()?
            .map(transport_tuple_from_fbs)
            .transpose()?,
        srtp_parameters: dump
            .srtp_parameters()?
            .map(srtp_parameters_from_fbs)
            .transpose()?,
    })
}

// PipeTransport.

pub(crate) fn pipe_transport_dump_from_fbs(
    dump: fbs::rtc::PipeTransportDumpRef<'_>,
) -> Result<PipeTransportDump, Box<dyn Error + Send + Sync>> {
    let base = transport_base_dump_from_fbs(dump.base()?)?;

    Ok(PipeTransportDump {
        id: base.id,
        producer_ids: base.producer_ids,
        consumer_ids: base.consumer_ids,
        map_ssrc_consumer_id: base.map_ssrc_consumer_id,
        map_rtx_ssrc_consumer_id: base.map_rtx_ssrc_consumer_id,
        recv_rtp_extension_mapping: base.recv_rtp_extension_mapping,
        rtp_listener: base.rtp_listener,
        max_send_message_size: base.max_send_message_size,
        max_receive_message_size: base.max_receive_message_size,
        data_producer_ids: base.data_producer_ids,
        data_consumer_ids: base.data_consumer_ids,
        sctp_parameters: base.sctp_parameters,
        sctp_state: base.sctp_state,
        sctp_negotiated_capabilities: base.sctp_negotiated_capabilities,
        sctp_listener: base.sctp_listener,
        trace_event_types: base.trace_event_types,
        tuple: transport_tuple_from_fbs(dump.tuple()?)?,
        rtx: dump.rtx()?,
        srtp_parameters: dump
            .srtp_parameters()?
            .map(srtp_parameters_from_fbs)
            .transpose()?,
    })
}

// DirectTransport.

pub(crate) fn direct_transport_dump_from_fbs(
    dump: fbs::rtc::DirectTransportDumpRef<'_>,
) -> Result<DirectTransportDump, Box<dyn Error + Send + Sync>> {
    let base = transport_base_dump_from_fbs(dump.base()?)?;

    Ok(DirectTransportDump {
        id: base.id,
        producer_ids: base.producer_ids,
        consumer_ids: base.consumer_ids,
        map_ssrc_consumer_id: base.map_ssrc_consumer_id,
        map_rtx_ssrc_consumer_id: base.map_rtx_ssrc_consumer_id,
        recv_rtp_extension_mapping: base.recv_rtp_extension_mapping,
        rtp_listener: base.rtp_listener,
        max_send_message_size: base.max_send_message_size,
        max_receive_message_size: base.max_receive_message_size,
        data_producer_ids: base.data_producer_ids,
        data_consumer_ids: base.data_consumer_ids,
        sctp_parameters: base.sctp_parameters,
        sctp_state: base.sctp_state,
        sctp_negotiated_capabilities: base.sctp_negotiated_capabilities,
        sctp_listener: base.sctp_listener,
        trace_event_types: base.trace_event_types,
    })
}

// Producer.

pub(crate) fn producer_dump_from_fbs(
    dump: fbs::rtc::ProducerDumpRef<'_>,
) -> Result<ProducerDump, Box<dyn Error + Send + Sync>> {
    Ok(ProducerDump {
        id: ProducerId::from_str(dump.id()?)?,
        kind: media_kind_from_fbs(dump.kind()?),
        r#type: producer_type_from_fbs(dump.type_()?)?,
        rtp_parameters: rtp_parameters_from_fbs(dump.rtp_parameters()?)?,
        rtp_mapping: producer_rtp_mapping_from_fbs(dump.rtp_mapping()?)?,
        rtp_streams: dump
            .rtp_streams()?
            .iter()
            .map(|rtp_stream| rtp_stream_dump_from_fbs(rtp_stream?))
            .collect::<Result<_, _>>()?,
        trace_event_types: dump
            .trace_event_types()?
            .iter()
            .map(|event_type| Ok(producer_trace_event_type_from_fbs(event_type?)))
            .collect::<Result<_, Box<dyn Error + Send + Sync>>>()?,
        paused: dump.paused()?,
    })
}

pub(crate) fn producer_type_from_fbs(
    r#type: fbs::rtc::rtp::types::RtpParametersType,
) -> Result<ProducerType, Box<dyn Error + Send + Sync>> {
    match r#type {
        fbs::rtc::rtp::types::RtpParametersType::Simple => Ok(ProducerType::Simple),
        fbs::rtc::rtp::types::RtpParametersType::Simulcast => Ok(ProducerType::Simulcast),
        fbs::rtc::rtp::types::RtpParametersType::Svc => Ok(ProducerType::Svc),
        fbs::rtc::rtp::types::RtpParametersType::Pipe => {
            Err("invalid RtpParametersType for a Producer: Pipe".into())
        }
    }
}

pub(crate) fn producer_type_to_fbs(
    r#type: ProducerType,
) -> fbs::rtc::rtp::types::RtpParametersType {
    match r#type {
        ProducerType::Simple => fbs::rtc::rtp::types::RtpParametersType::Simple,
        ProducerType::Simulcast => fbs::rtc::rtp::types::RtpParametersType::Simulcast,
        ProducerType::Svc => fbs::rtc::rtp::types::RtpParametersType::Svc,
    }
}

pub(crate) fn producer_rtp_mapping_from_fbs(
    rtp_mapping: fbs::rtc::ProducerRtpMappingRef<'_>,
) -> Result<RtpCodecsEncodingsMapping, Box<dyn Error + Send + Sync>> {
    Ok(RtpCodecsEncodingsMapping {
        codecs: rtp_mapping
            .codecs()?
            .iter()
            .map(|codec| {
                let codec = codec?;

                Ok(RtpCodecsEncodingsMappingCodec {
                    payload_type: codec.payload_type()?,
                    mapped_payload_type: codec.mapped_payload_type()?,
                })
            })
            .collect::<Result<_, Box<dyn Error + Send + Sync>>>()?,
        encodings: rtp_mapping
            .encodings()?
            .iter()
            .map(|encoding| {
                let encoding = encoding?;

                Ok(RtpCodecsEncodingsMappingEncoding {
                    ssrc: encoding.ssrc()?,
                    rid: encoding.rid()?.map(|rid| rid.to_string()),
                    mapped_ssrc: encoding.mapped_ssrc()?,
                })
            })
            .collect::<Result<_, Box<dyn Error + Send + Sync>>>()?,
    })
}

pub(crate) fn producer_rtp_mapping_to_fbs(
    rtp_mapping: &RtpCodecsEncodingsMapping,
) -> impl planus::WriteAs<planus::Offset<fbs::rtc::ProducerRtpMapping>> + '_ {
    fbs::rtc::ProducerRtpMapping::builder()
        .codecs(vector_to_fbs(rtp_mapping.codecs.iter(), |codec| {
            fbs::rtc::ProducerRtpCodecMapping::builder()
                .payload_type(codec.payload_type)
                .mapped_payload_type(codec.mapped_payload_type)
        }))
        .encodings(vector_to_fbs(rtp_mapping.encodings.iter(), |encoding| {
            fbs::rtc::ProducerRtpEncodingMapping::builder()
                .rid(encoding.rid.as_deref())
                .ssrc(encoding.ssrc)
                .mapped_ssrc(encoding.mapped_ssrc)
        }))
}

pub(crate) fn producer_score_from_fbs(
    score: fbs::rtc::ProducerScoreRef<'_>,
) -> Result<ProducerScore, Box<dyn Error + Send + Sync>> {
    Ok(ProducerScore {
        encoding_idx: score.encoding_idx()?,
        ssrc: score.ssrc()?,
        rid: score.rid()?.map(|rid| rid.to_string()),
        score: score.score()?,
    })
}

pub(crate) fn producer_video_orientation_from_fbs(
    notification: fbs::rtc::ProducerVideoOrientationChangeNotificationRef<'_>,
) -> Result<ProducerVideoOrientation, Box<dyn Error + Send + Sync>> {
    Ok(ProducerVideoOrientation {
        camera: notification.camera()?,
        flip: notification.flip()?,
        rotation: match notification.rotation()? {
            90 => Rotation::Clockwise,
            180 => Rotation::Rotate180,
            270 => Rotation::CounterClockwise,
            _ => Rotation::None,
        },
    })
}

pub(crate) fn producer_trace_event_type_from_fbs(
    event_type: fbs::rtc::producer_types::TraceEventType,
) -> ProducerTraceEventType {
    match event_type {
        fbs::rtc::producer_types::TraceEventType::Keyframe => ProducerTraceEventType::KeyFrame,
        fbs::rtc::producer_types::TraceEventType::Fir => ProducerTraceEventType::Fir,
        fbs::rtc::producer_types::TraceEventType::Nack => ProducerTraceEventType::Nack,
        fbs::rtc::producer_types::TraceEventType::Pli => ProducerTraceEventType::Pli,
        fbs::rtc::producer_types::TraceEventType::Rtp => ProducerTraceEventType::Rtp,
        fbs::rtc::producer_types::TraceEventType::Sr => ProducerTraceEventType::SR,
    }
}

pub(crate) fn producer_trace_event_type_to_fbs(
    event_type: ProducerTraceEventType,
) -> fbs::rtc::producer_types::TraceEventType {
    match event_type {
        ProducerTraceEventType::KeyFrame => fbs::rtc::producer_types::TraceEventType::Keyframe,
        ProducerTraceEventType::Fir => fbs::rtc::producer_types::TraceEventType::Fir,
        ProducerTraceEventType::Nack => fbs::rtc::producer_types::TraceEventType::Nack,
        ProducerTraceEventType::Pli => fbs::rtc::producer_types::TraceEventType::Pli,
        ProducerTraceEventType::Rtp => fbs::rtc::producer_types::TraceEventType::Rtp,
        ProducerTraceEventType::SR => fbs::rtc::producer_types::TraceEventType::Sr,
    }
}

pub(crate) fn producer_trace_event_data_from_fbs(
    trace: fbs::rtc::ProducerTraceNotificationRef<'_>,
) -> Result<ProducerTraceEventData, Box<dyn Error + Send + Sync>> {
    let timestamp = trace.timestamp()?;
    let direction = match trace.direction()? {
        fbs::rtc::producer_types::TraceDirection::DirectionIn => ProducerTraceEventDirection::In,
        fbs::rtc::producer_types::TraceDirection::DirectionOut => ProducerTraceEventDirection::Out,
    };
    let info = trace.info()?;

    match (trace.type_()?, info) {
        (
            fbs::rtc::producer_types::TraceEventType::Rtp,
            Some(fbs::rtc::ProducerTraceInfoRef::ProducerRtpTraceInfo(info)),
        ) => Ok(ProducerTraceEventData::Rtp {
            timestamp,
            direction,
            info: ProducerRtpTraceInfo {
                rtp_packet: rtp_packet_dump_from_fbs(info.rtp_packet()?)?,
                is_rtx: info.is_rtx()?,
            },
        }),
        (
            fbs::rtc::producer_types::TraceEventType::Keyframe,
            Some(fbs::rtc::ProducerTraceInfoRef::ProducerKeyFrameTraceInfo(info)),
        ) => Ok(ProducerTraceEventData::KeyFrame {
            timestamp,
            direction,
            info: ProducerKeyFrameTraceInfo {
                rtp_packet: rtp_packet_dump_from_fbs(info.rtp_packet()?)?,
                is_rtx: info.is_rtx()?,
            },
        }),
        (fbs::rtc::producer_types::TraceEventType::Nack, _) => Ok(ProducerTraceEventData::Nack {
            timestamp,
            direction,
        }),
        (
            fbs::rtc::producer_types::TraceEventType::Pli,
            Some(fbs::rtc::ProducerTraceInfoRef::ProducerPliTraceInfo(info)),
        ) => Ok(ProducerTraceEventData::Pli {
            timestamp,
            direction,
            info: ProducerPliTraceInfo { ssrc: info.ssrc()? },
        }),
        (
            fbs::rtc::producer_types::TraceEventType::Fir,
            Some(fbs::rtc::ProducerTraceInfoRef::ProducerFirTraceInfo(info)),
        ) => Ok(ProducerTraceEventData::Fir {
            timestamp,
            direction,
            info: ProducerFirTraceInfo { ssrc: info.ssrc()? },
        }),
        (
            fbs::rtc::producer_types::TraceEventType::Sr,
            Some(fbs::rtc::ProducerTraceInfoRef::ProducerSrTraceInfo(info)),
        ) => Ok(ProducerTraceEventData::Sr {
            timestamp,
            direction,
            info: ProducerSrTraceInfo {
                ssrc: info.ssrc()?,
                ntp_sec: info.ntp_sec()?,
                ntp_frac: info.ntp_frac()?,
                rtp_ts: info.rtp_ts()?,
                packet_count: info.packet_count()?,
                octet_count: info.octet_count()?,
            },
        }),
        (event_type, _) => Err(format!("wrong info in Producer {event_type:?} trace event").into()),
    }
}

// Consumer.

pub(crate) fn consumer_dump_from_fbs(
    dump: fbs::rtc::ConsumerDumpRef<'_>,
) -> Result<ConsumerDump, Box<dyn Error + Send + Sync>> {
    Ok(ConsumerDump {
        id: ConsumerId::from_str(dump.id()?)?,
        r#type: consumer_type_from_fbs(dump.type_()?),
        producer_id: ProducerId::from_str(dump.producer_id()?)?,
        kind: media_kind_from_fbs(dump.kind()?),
        rtp_parameters: rtp_parameters_from_fbs(dump.rtp_parameters()?)?,
        consumable_rtp_encodings: dump
            .consumable_rtp_encodings()?
            .iter()
            .map(|encoding| rtp_encoding_parameters_from_fbs(encoding?))
            .collect::<Result<_, _>>()?,
        supported_codec_payload_types: dump.supported_codec_payload_types()?.to_vec(),
        trace_event_types: dump
            .trace_event_types()?
            .iter()
            .map(|event_type| Ok(consumer_trace_event_type_from_fbs(event_type?)))
            .collect::<Result<_, Box<dyn Error + Send + Sync>>>()?,
        paused: dump.paused()?,
        producer_paused: dump.producer_paused()?,
        priority: dump.priority()?,
        rtp_streams: dump
            .rtp_streams()?
            .iter()
            .map(|rtp_stream| rtp_stream_dump_from_fbs(rtp_stream?))
            .collect::<Result<_, _>>()?,
        preferred_spatial_layer: dump.preferred_spatial_layer()?,
        target_spatial_layer: dump.target_spatial_layer()?,
        current_spatial_layer: dump.current_spatial_layer()?,
        preferred_temporal_layer: dump.preferred_temporal_layer()?,
        target_temporal_layer: dump.target_temporal_layer()?,
        current_temporal_layer: dump.current_temporal_layer()?,
    })
}

pub(crate) fn consumer_type_from_fbs(
    r#type: fbs::rtc::rtp::types::RtpParametersType,
) -> ConsumerType {
    match r#type {
        fbs::rtc::rtp::types::RtpParametersType::Simple => ConsumerType::Simple,
        fbs::rtc::rtp::types::RtpParametersType::Simulcast => ConsumerType::Simulcast,
        fbs::rtc::rtp::types::RtpParametersType::Svc => ConsumerType::Svc,
        fbs::rtc::rtp::types::RtpParametersType::Pipe => ConsumerType::Pipe,
    }
}

pub(crate) fn consumer_layers_from_fbs(
    layers: fbs::rtc::ConsumerLayersRef<'_>,
) -> Result<ConsumerLayers, Box<dyn Error + Send + Sync>> {
    Ok(ConsumerLayers {
        spatial_layer: layers.spatial_layer()?,
        temporal_layer: layers.temporal_layer()?,
    })
}

pub(crate) fn consumer_layers_to_fbs(
    layers: ConsumerLayers,
) -> impl planus::WriteAs<planus::Offset<fbs::rtc::ConsumerLayers>>
       + planus::WriteAsOptional<planus::Offset<fbs::rtc::ConsumerLayers>> {
    fbs::rtc::ConsumerLayers::builder()
        .spatial_layer(layers.spatial_layer)
        .temporal_layer(layers.temporal_layer)
}

pub(crate) fn consumer_score_from_fbs(
    score: fbs::rtc::ConsumerScoreRef<'_>,
) -> Result<ConsumerScore, Box<dyn Error + Send + Sync>> {
    Ok(ConsumerScore {
        score: score.score()?,
        producer_score: score.producer_score()?,
        producer_scores: score.producer_scores()?.to_vec(),
    })
}

pub(crate) fn consumer_trace_event_type_from_fbs(
    event_type: fbs::rtc::consumer_types::TraceEventType,
) -> ConsumerTraceEventType {
    match event_type {
        fbs::rtc::consumer_types::TraceEventType::Keyframe => ConsumerTraceEventType::KeyFrame,
        fbs::rtc::consumer_types::TraceEventType::Fir => ConsumerTraceEventType::Fir,
        fbs::rtc::consumer_types::TraceEventType::Nack => ConsumerTraceEventType::Nack,
        fbs::rtc::consumer_types::TraceEventType::Pli => ConsumerTraceEventType::Pli,
        fbs::rtc::consumer_types::TraceEventType::Rtp => ConsumerTraceEventType::Rtp,
    }
}

pub(crate) fn consumer_trace_event_type_to_fbs(
    event_type: ConsumerTraceEventType,
) -> fbs::rtc::consumer_types::TraceEventType {
    match event_type {
        ConsumerTraceEventType::KeyFrame => fbs::rtc::consumer_types::TraceEventType::Keyframe,
        ConsumerTraceEventType::Fir => fbs::rtc::consumer_types::TraceEventType::Fir,
        ConsumerTraceEventType::Nack => fbs::rtc::consumer_types::TraceEventType::Nack,
        ConsumerTraceEventType::Pli => fbs::rtc::consumer_types::TraceEventType::Pli,
        ConsumerTraceEventType::Rtp => fbs::rtc::consumer_types::TraceEventType::Rtp,
    }
}

pub(crate) fn consumer_trace_event_data_from_fbs(
    trace: fbs::rtc::ConsumerTraceNotificationRef<'_>,
) -> Result<ConsumerTraceEventData, Box<dyn Error + Send + Sync>> {
    let timestamp = trace.timestamp()?;
    let direction = match trace.direction()? {
        fbs::rtc::consumer_types::TraceDirection::DirectionIn => ConsumerTraceEventDirection::In,
        fbs::rtc::consumer_types::TraceDirection::DirectionOut => ConsumerTraceEventDirection::Out,
    };
    let info = trace.info()?;

    match (trace.type_()?, info) {
        (
            fbs::rtc::consumer_types::TraceEventType::Rtp,
            Some(fbs::rtc::ConsumerTraceInfoRef::ConsumerRtpTraceInfo(info)),
        ) => Ok(ConsumerTraceEventData::Rtp {
            timestamp,
            direction,
            info: ConsumerRtpTraceInfo {
                rtp_packet: rtp_packet_dump_from_fbs(info.rtp_packet()?)?,
                is_rtx: info.is_rtx()?,
            },
        }),
        (
            fbs::rtc::consumer_types::TraceEventType::Keyframe,
            Some(fbs::rtc::ConsumerTraceInfoRef::ConsumerKeyFrameTraceInfo(info)),
        ) => Ok(ConsumerTraceEventData::KeyFrame {
            timestamp,
            direction,
            info: ConsumerKeyFrameTraceInfo {
                rtp_packet: rtp_packet_dump_from_fbs(info.rtp_packet()?)?,
                is_rtx: info.is_rtx()?,
            },
        }),
        (fbs::rtc::consumer_types::TraceEventType::Nack, _) => Ok(ConsumerTraceEventData::Nack {
            timestamp,
            direction,
        }),
        (
            fbs::rtc::consumer_types::TraceEventType::Pli,
            Some(fbs::rtc::ConsumerTraceInfoRef::ConsumerPliTraceInfo(info)),
        ) => Ok(ConsumerTraceEventData::Pli {
            timestamp,
            direction,
            info: ConsumerPliTraceInfo { ssrc: info.ssrc()? },
        }),
        (
            fbs::rtc::consumer_types::TraceEventType::Fir,
            Some(fbs::rtc::ConsumerTraceInfoRef::ConsumerFirTraceInfo(info)),
        ) => Ok(ConsumerTraceEventData::Fir {
            timestamp,
            direction,
            info: ConsumerFirTraceInfo { ssrc: info.ssrc()? },
        }),
        (event_type, _) => Err(format!("wrong info in Consumer {event_type:?} trace event").into()),
    }
}

// DataProducer.

pub(crate) fn data_producer_dump_from_fbs(
    dump: fbs::rtc::DataProducerDumpRef<'_>,
) -> Result<DataProducerDump, Box<dyn Error + Send + Sync>> {
    Ok(DataProducerDump {
        id: DataProducerId::from_str(dump.id()?)?,
        r#type: data_producer_type_from_fbs(dump.type_()?),
        sctp_stream_parameters: dump
            .sctp_stream_parameters()?
            .map(sctp_stream_parameters_from_fbs)
            .transpose()?,
        label: dump.label()?.to_string(),
        protocol: dump.protocol()?.to_string(),
        paused: dump.paused()?,
    })
}

pub(crate) fn data_producer_type_from_fbs(
    r#type: fbs::rtc::data_producer_types::Type,
) -> DataProducerType {
    match r#type {
        fbs::rtc::data_producer_types::Type::Sctp => DataProducerType::Sctp,
        fbs::rtc::data_producer_types::Type::Direct => DataProducerType::Direct,
    }
}

pub(crate) fn data_producer_type_to_fbs(
    r#type: DataProducerType,
) -> fbs::rtc::data_producer_types::Type {
    match r#type {
        DataProducerType::Sctp => fbs::rtc::data_producer_types::Type::Sctp,
        DataProducerType::Direct => fbs::rtc::data_producer_types::Type::Direct,
    }
}

// DataConsumer.

pub(crate) fn data_consumer_dump_from_fbs(
    dump: fbs::rtc::DataConsumerDumpRef<'_>,
) -> Result<DataConsumerDump, Box<dyn Error + Send + Sync>> {
    Ok(DataConsumerDump {
        id: DataConsumerId::from_str(dump.id()?)?,
        data_producer_id: DataProducerId::from_str(dump.data_producer_id()?)?,
        r#type: data_consumer_type_from_fbs(dump.type_()?),
        sctp_stream_parameters: dump
            .sctp_stream_parameters()?
            .map(sctp_stream_parameters_from_fbs)
            .transpose()?,
        label: dump.label()?.to_string(),
        protocol: dump.protocol()?.to_string(),
        buffered_amount: dump.buffered_amount()?,
        buffered_amount_low_threshold: dump.buffered_amount_low_threshold()?,
        paused: dump.paused()?,
        data_producer_paused: dump.data_producer_paused()?,
        subchannels: dump.subchannels()?.iter().collect(),
    })
}

pub(crate) fn data_consumer_type_from_fbs(
    r#type: fbs::rtc::data_consumer_types::Type,
) -> DataConsumerType {
    match r#type {
        fbs::rtc::data_consumer_types::Type::Sctp => DataConsumerType::Sctp,
        fbs::rtc::data_consumer_types::Type::Direct => DataConsumerType::Direct,
    }
}

pub(crate) fn data_consumer_type_to_fbs(
    r#type: DataConsumerType,
) -> fbs::rtc::data_consumer_types::Type {
    match r#type {
        DataConsumerType::Sctp => fbs::rtc::data_consumer_types::Type::Sctp,
        DataConsumerType::Direct => fbs::rtc::data_consumer_types::Type::Direct,
    }
}

/// Parses every stats object in a `getStats()` response.
pub(crate) fn stats_from_fbs(
    response: fbs::rtc::StatsCollectorGetStatsResponseRef<'_>,
) -> Result<Vec<Stats>, Box<dyn Error + Send + Sync>> {
    response
        .stats()?
        .iter()
        .map(|item| {
            Ok(match item?.data()? {
                fbs::rtc::StatsCollectorStatsDataRef::TransportStats(stat) => {
                    Stats::Transport(TransportStats {
                        id: stat.id()?.to_string(),
                        timestamp: stat.timestamp()?,
                        packets_received: stat.packets_received()?,
                        packets_sent: stat.packets_sent()?,
                        bytes_received: stat.bytes_received()?,
                        bytes_sent: stat.bytes_sent()?,
                        recv_bitrate: stat.recv_bitrate()?,
                        send_bitrate: stat.send_bitrate()?,
                        rtp_bytes_received: stat.rtp_bytes_received()?,
                        rtp_bytes_sent: stat.rtp_bytes_sent()?,
                        recv_rtp_bitrate: stat.recv_rtp_bitrate()?,
                        send_rtp_bitrate: stat.send_rtp_bitrate()?,
                        retransmitted_rtp_bytes_received: stat
                            .retransmitted_rtp_bytes_received()?,
                        retransmitted_rtp_bytes_sent: stat.retransmitted_rtp_bytes_sent()?,
                        recv_retransmitted_rtp_bitrate: stat.recv_retransmitted_rtp_bitrate()?,
                        send_retransmitted_rtp_bitrate: stat.send_retransmitted_rtp_bitrate()?,
                        probation_rtp_bytes_sent: stat.probation_rtp_bytes_sent()?,
                        send_probation_rtp_bitrate: stat.send_probation_rtp_bitrate()?,
                        available_outgoing_bitrate: stat.available_outgoing_bitrate()?,
                        available_incoming_bitrate: stat.available_incoming_bitrate()?,
                        round_trip_time: stat.round_trip_time()?,
                        ice_role: stat.ice_role()?.map(ice_role_from_fbs),
                        ice_local_username_fragment: stat
                            .ice_local_username_fragment()?
                            .map(|value| value.to_string()),
                        ice_state: stat.ice_state()?.map(ice_state_from_fbs),
                        selected_tuple_id: stat.selected_tuple_id()?.map(|value| value.to_string()),
                        selected_tuple_changes: stat.selected_tuple_changes()?,
                        dtls_state: stat.dtls_state()?.map(dtls_state_from_fbs),
                        dtls_role: stat
                            .dtls_role()?
                            .map(|value| match value {
                                "client" => Ok(TransportStatsDtlsRole::Client),
                                "server" => Ok(TransportStatsDtlsRole::Server),
                                "unknown" => Ok(TransportStatsDtlsRole::Unknown),
                                _ => Err(format!("invalid dtlsRole: {value}")),
                            })
                            .transpose()?,
                        tls_version: stat
                            .tls_version()?
                            .map(|value| match value {
                                "FEFD" => Ok(TransportStatsTlsVersion::Fefd),
                                "FEFC" => Ok(TransportStatsTlsVersion::Fefc),
                                _ => Err(format!("invalid tlsVersion: {value}")),
                            })
                            .transpose()?,
                        dtls_cipher: stat.dtls_cipher()?.map(|value| value.to_string()),
                        tls_group: stat.tls_group()?.map(|value| value.to_string()),
                        local_certificate_id: stat
                            .local_certificate_id()?
                            .map(|value| value.to_string()),
                        remote_certificate_id: stat
                            .remote_certificate_id()?
                            .map(|value| value.to_string()),
                        srtp_cipher: stat
                            .srtp_cipher()?
                            .map(|value| match value {
                                "SRTP_AES128_CM_HMAC_SHA1_80" => {
                                    Ok(TransportStatsSrtpCipher::SrtpAes128CmHmacSha180)
                                }
                                "SRTP_AES128_CM_HMAC_SHA1_32" => {
                                    Ok(TransportStatsSrtpCipher::SrtpAes128CmHmacSha132)
                                }
                                "SRTP_AEAD_AES_128_GCM" => {
                                    Ok(TransportStatsSrtpCipher::SrtpAeadAes128Gcm)
                                }
                                "SRTP_AEAD_AES_256_GCM" => {
                                    Ok(TransportStatsSrtpCipher::SrtpAeadAes256Gcm)
                                }
                                _ => Err(format!("invalid srtpCipher: {value}")),
                            })
                            .transpose()?,
                        sctp_state: stat.sctp_state()?.map(sctp_state_from_fbs),
                    })
                }
                fbs::rtc::StatsCollectorStatsDataRef::TransportTupleStats(stat) => {
                    Stats::Tuple(TupleStats {
                        id: stat.id()?.to_string(),
                        timestamp: stat.timestamp()?,
                        transport_id: stat.transport_id()?.to_string(),
                        local_address: stat.local_address()?.to_string(),
                        local_port: stat.local_port()?,
                        remote_ip: stat.remote_ip()?.parse()?,
                        remote_port: stat.remote_port()?,
                        protocol: transport_protocol_from_fbs(stat.protocol()?),
                        rtcp: stat.rtcp()?,
                    })
                }
                fbs::rtc::StatsCollectorStatsDataRef::DtlsCertificateStats(stat) => {
                    Stats::Certificate(CertificateStats {
                        id: stat.id()?.to_string(),
                        timestamp: stat.timestamp()?,
                        fingerprint: stat.fingerprint()?.to_string(),
                        fingerprint_algorithm: dtls_fingerprint_algorithm_from_fbs(
                            stat.fingerprint_algorithm()?,
                        ),
                        base64_certificate: stat.base64_certificate()?.to_string(),
                    })
                }
                fbs::rtc::StatsCollectorStatsDataRef::SctpTransportStats(stat) => {
                    Stats::SctpTransport(SctpTransportStats {
                        id: stat.id()?.to_string(),
                        timestamp: stat.timestamp()?,
                        transport_id: stat.transport_id()?.to_string(),
                        state: sctp_state_from_fbs(stat.state()?),
                        smoothed_round_trip_time: stat.smoothed_round_trip_time()?,
                        congestion_window: stat.congestion_window()?,
                        receiver_window: stat.receiver_window()?,
                        mtu: stat.mtu()?,
                        unack_data: stat.unack_data()?,
                        packets_sent: stat.packets_sent()?,
                        packets_received: stat.packets_received()?,
                        messages_sent: stat.messages_sent()?,
                        messages_received: stat.messages_received()?,
                        retransmitted_packets_sent: stat.retransmitted_packets_sent()?,
                        retransmitted_bytes_sent: stat.retransmitted_bytes_sent()?,
                    })
                }
                fbs::rtc::StatsCollectorStatsDataRef::InboundRtpStats(stat) => {
                    let recv_bitrate_by_layer = match stat.recv_bitrate_by_layer()? {
                        Some(entries) if !entries.is_empty() => Some(
                            entries
                                .iter()
                                .map(|entry| {
                                    let entry = entry?;

                                    Ok((entry.layer()?.to_string(), entry.bitrate()?))
                                })
                                .collect::<Result<_, Box<dyn Error + Send + Sync>>>()?,
                        ),
                        _ => None,
                    };

                    Stats::InboundRtp(InboundRtpStats {
                        id: stat.id()?.to_string(),
                        timestamp: stat.timestamp()?,
                        ssrc: stat.ssrc()?,
                        kind: media_kind_from_fbs(stat.kind()?),
                        transport_id: stat.transport_id()?.to_string(),
                        codec_id: stat.codec_id()?.to_string(),
                        remote_id: stat.remote_id()?.map(|value| value.to_string()),
                        mid: stat.mid()?.map(|value| value.to_string()),
                        rid: stat.rid()?.map(|value| value.to_string()),
                        rtx_ssrc: stat.rtx_ssrc()?,
                        packets_received: stat.packets_received()?,
                        bytes_received: stat.bytes_received()?,
                        header_bytes_received: stat.header_bytes_received()?,
                        packets_lost: stat.packets_lost()?,
                        fraction_lost: stat.fraction_lost()?,
                        jitter: stat.jitter()?,
                        packets_discarded: stat.packets_discarded()?,
                        packets_failed_decryption: stat.packets_failed_decryption()?,
                        retransmitted_packets_received: stat.retransmitted_packets_received()?,
                        retransmitted_bytes_received: stat.retransmitted_bytes_received()?,
                        packets_repaired: stat.packets_repaired()?,
                        nack_count: stat.nack_count()?,
                        pli_count: stat.pli_count()?,
                        fir_count: stat.fir_count()?,
                        last_packet_received_timestamp: stat.last_packet_received_timestamp()?,
                        voice_activity_flag: stat.voice_activity_flag()?,
                        score: stat.score()?,
                        recv_bitrate: stat.recv_bitrate()?,
                        recv_bitrate_by_layer,
                    })
                }
                fbs::rtc::StatsCollectorStatsDataRef::RemoteOutboundRtpStats(stat) => {
                    Stats::RemoteOutboundRtp(RemoteOutboundRtpStats {
                        id: stat.id()?.to_string(),
                        timestamp: stat.timestamp()?,
                        ssrc: stat.ssrc()?,
                        kind: media_kind_from_fbs(stat.kind()?),
                        transport_id: stat.transport_id()?.to_string(),
                        codec_id: stat.codec_id()?.to_string(),
                        local_id: stat.local_id()?.to_string(),
                        packets_sent: stat.packets_sent()?,
                        bytes_sent: stat.bytes_sent()?,
                        remote_timestamp: stat.remote_timestamp()?,
                        reports_sent: stat.reports_sent()?,
                        round_trip_time: stat.round_trip_time()?,
                        total_round_trip_time: stat.total_round_trip_time()?,
                        round_trip_time_measurements: stat.round_trip_time_measurements()?,
                    })
                }
                fbs::rtc::StatsCollectorStatsDataRef::OutboundRtpStats(stat) => {
                    Stats::OutboundRtp(OutboundRtpStats {
                        id: stat.id()?.to_string(),
                        timestamp: stat.timestamp()?,
                        ssrc: stat.ssrc()?,
                        kind: media_kind_from_fbs(stat.kind()?),
                        transport_id: stat.transport_id()?.to_string(),
                        codec_id: stat.codec_id()?.to_string(),
                        remote_id: stat.remote_id()?.map(|value| value.to_string()),
                        mid: stat.mid()?.map(|value| value.to_string()),
                        rid: stat.rid()?.map(|value| value.to_string()),
                        rtx_ssrc: stat.rtx_ssrc()?,
                        active: stat.active()?,
                        scalability_mode: stat.scalability_mode()?.map(|value| value.to_string()),
                        last_packet_sent_timestamp: stat.last_packet_sent_timestamp()?,
                        voice_activity_flag: stat.voice_activity_flag()?,
                        packets_sent: stat.packets_sent()?,
                        bytes_sent: stat.bytes_sent()?,
                        header_bytes_sent: stat.header_bytes_sent()?,
                        retransmitted_packets_sent: stat.retransmitted_packets_sent()?,
                        retransmitted_bytes_sent: stat.retransmitted_bytes_sent()?,
                        packets_discarded_on_send: stat.packets_discarded_on_send()?,
                        bytes_discarded_on_send: stat.bytes_discarded_on_send()?,
                        nack_count: stat.nack_count()?,
                        pli_count: stat.pli_count()?,
                        fir_count: stat.fir_count()?,
                        score: stat.score()?,
                        send_bitrate: stat.send_bitrate()?,
                    })
                }
                fbs::rtc::StatsCollectorStatsDataRef::RemoteInboundRtpStats(stat) => {
                    Stats::RemoteInboundRtp(RemoteInboundRtpStats {
                        id: stat.id()?.to_string(),
                        timestamp: stat.timestamp()?,
                        ssrc: stat.ssrc()?,
                        kind: media_kind_from_fbs(stat.kind()?),
                        transport_id: stat.transport_id()?.to_string(),
                        codec_id: stat.codec_id()?.to_string(),
                        local_id: stat.local_id()?.to_string(),
                        packets_received: stat.packets_received()?,
                        packets_lost: stat.packets_lost()?,
                        fraction_lost: stat.fraction_lost()?,
                        reports_received: stat.reports_received()?,
                        jitter: stat.jitter()?,
                        round_trip_time: stat.round_trip_time()?,
                        total_round_trip_time: stat.total_round_trip_time()?,
                        round_trip_time_measurements: stat.round_trip_time_measurements()?,
                    })
                }
                fbs::rtc::StatsCollectorStatsDataRef::CodecStats(stat) => {
                    Stats::Codec(CodecStats {
                        id: stat.id()?.to_string(),
                        timestamp: stat.timestamp()?,
                        transport_id: stat.transport_id()?.to_string(),
                        payload_type: stat.payload_type()?,
                        mime_type: MimeType::from_str(stat.mime_type()?)?,
                        clock_rate: stat.clock_rate()?,
                        channels: stat.channels()?,
                        sdp_fmtp_line: stat.sdp_fmtp_line()?.map(|value| value.to_string()),
                    })
                }
                fbs::rtc::StatsCollectorStatsDataRef::DataProducerStats(stat) => {
                    Stats::DataProducer(DataProducerStats {
                        id: stat.id()?.to_string(),
                        timestamp: stat.timestamp()?,
                        label: stat.label()?.to_string(),
                        protocol: stat.protocol()?.to_string(),
                        sctp_stream_id: stat.sctp_stream_id()?,
                        sctp_state: stat.sctp_state()?.map(sctp_state_from_fbs),
                        messages_received: stat.messages_received()?,
                        bytes_received: stat.bytes_received()?,
                    })
                }
                fbs::rtc::StatsCollectorStatsDataRef::DataConsumerStats(stat) => {
                    Stats::DataConsumer(DataConsumerStats {
                        id: stat.id()?.to_string(),
                        timestamp: stat.timestamp()?,
                        label: stat.label()?.to_string(),
                        protocol: stat.protocol()?.to_string(),
                        sctp_stream_id: stat.sctp_stream_id()?,
                        sctp_state: stat.sctp_state()?.map(sctp_state_from_fbs),
                        messages_sent: stat.messages_sent()?,
                        bytes_sent: stat.bytes_sent()?,
                        buffered_amount: stat.buffered_amount()?,
                    })
                }
            })
        })
        .collect()
}

/// Write a vector of tables, each item converted by `item_to_fbs()` into anything that writes the
/// table, usually its planus builder. A vector given to a planus builder only takes items that are
/// owned tables or offsets, so each item is written first and the vector is made of their offsets.
/// `items` is an iterator over borrowed items, such as `slice.iter()`, cloned to walk them when the
/// vector is written.
pub(crate) fn vector_to_fbs<T, Items, W, F>(
    items: Items,
    item_to_fbs: F,
) -> impl planus::WriteAs<planus::Offset<[planus::Offset<T>]>>
       + planus::WriteAsOptional<planus::Offset<[planus::Offset<T>]>>
where
    Items: Iterator + Clone,
    W: planus::WriteAs<planus::Offset<T>, Prepared = planus::Offset<T>>,
    F: Fn(Items::Item) -> W,
{
    VectorToFbs { items, item_to_fbs }
}

struct VectorToFbs<Items, F> {
    items: Items,
    item_to_fbs: F,
}

impl<T, Items, W, F> planus::WriteAs<planus::Offset<[planus::Offset<T>]>> for VectorToFbs<Items, F>
where
    Items: Iterator + Clone,
    W: planus::WriteAs<planus::Offset<T>, Prepared = planus::Offset<T>>,
    F: Fn(Items::Item) -> W,
{
    type Prepared = planus::Offset<[planus::Offset<T>]>;

    fn prepare(&self, builder: &mut planus::Builder) -> Self::Prepared {
        let offsets = self
            .items
            .clone()
            .map(|item| planus::WriteAs::prepare(&(self.item_to_fbs)(item), builder))
            .collect::<Vec<_>>();

        planus::WriteAs::prepare(&offsets, builder)
    }
}

impl<T, Items, W, F> planus::WriteAsOptional<planus::Offset<[planus::Offset<T>]>>
    for VectorToFbs<Items, F>
where
    Items: Iterator + Clone,
    W: planus::WriteAs<planus::Offset<T>, Prepared = planus::Offset<T>>,
    F: Fn(Items::Item) -> W,
{
    type Prepared = planus::Offset<[planus::Offset<T>]>;

    fn prepare(&self, builder: &mut planus::Builder) -> Option<Self::Prepared> {
        Some(planus::WriteAs::prepare(self, builder))
    }
}

/// Parse a vector of string ids into a collection of typed ids.
fn ids_from_fbs<'a, T, C>(
    ids: planus::Vector<'a, planus::Result<&'a str>>,
) -> Result<C, Box<dyn Error + Send + Sync>>
where
    T: FromStr,
    T::Err: Error + Send + Sync + 'static,
    C: FromIterator<T>,
{
    ids.iter().map(|id| Ok(T::from_str(id?)?)).collect()
}

pub(crate) fn consumer_rtp_mapping_to_fbs(
    mapping: &crate::ortc::ConsumerRtpMapping,
) -> fbs::rtc::ConsumerRtpMapping {
    fbs::rtc::ConsumerRtpMapping {
        codecs: mapping
            .codecs
            .iter()
            .map(|m| fbs::rtc::ConsumerCodecMapping {
                producer_payload_type: m.producer_payload_type,
                consumer_payload_type: m.consumer_payload_type,
            })
            .collect(),
        header_extensions: mapping
            .header_extensions
            .iter()
            .map(|m| fbs::rtc::ConsumerHeaderExtensionMapping {
                producer_ext_id: m.producer_ext_id,
                consumer_ext_id: m.consumer_ext_id,
            })
            .collect(),
    }
}
