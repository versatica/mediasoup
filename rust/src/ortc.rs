use crate::supported_rtp_capabilities;
use crate::utils::{generate_ssrc, parse_scalability_mode};
use mediasoup_types::{
    ConsumerRtpParametersError, MediaKind, MimeType, MimeTypeAudio, MimeTypeVideo,
    RouterRtpCapabilities, RouterRtpCodecCapability, RtcpFeedback, RtcpParameters, RtpCapabilities,
    RtpCapabilitiesError, RtpCodecCapability, RtpCodecParameters, RtpCodecParametersParameters,
    RtpCodecParametersParametersValue, RtpCodecsEncodingsMapping, RtpCodecsEncodingsMappingCodec,
    RtpCodecsEncodingsMappingEncoding, RtpEncodingParameters, RtpEncodingParametersRtx,
    RtpHeaderExtensionDirection, RtpHeaderExtensionParameters, RtpHeaderExtensionUri,
    RtpParameters, RtpParametersError, RtpParametersMappingError,
};
use std::mem;
use std::num::{NonZeroU32, NonZeroU8};

#[cfg(test)]
mod tests;

const DYNAMIC_PAYLOAD_TYPES: &[u8] = &[
    100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118,
    119, 120, 121, 122, 123, 124, 125, 126, 127, 96, 97, 98, 99,
];

/// Single producer-side -> consumer-side (wire-level) payload-type pair used
/// by the worker to rewrite outgoing RTP packet headers for a per-Consumer
/// egress remap.
#[derive(Debug, Default)]
pub(crate) struct ConsumerCodecMapping {
    pub producer_payload_type: u8,
    pub consumer_payload_type: u8,
}

/// Single producer-side -> consumer-side (wire-level) RTP header-extension id
/// pair.
#[derive(Debug, Default)]
pub(crate) struct ConsumerHeaderExtensionMapping {
    pub producer_ext_id: u8,
    pub consumer_ext_id: u8,
}

/// Per-Consumer egress mapping between the Router's canonical (consumable)
/// RTP space and the wire-level RTP space declared by the caller via
/// [`ConsumerOptions::rtp_parameters`](mediasoup_types::ConsumerOptions::rtp_parameters).
///
/// The worker uses this mapping to rewrite outgoing RTP packet payload types
/// and header-extension ids in place for this Consumer only.
#[derive(Debug, Default)]
pub(crate) struct ConsumerRtpMapping {
    pub codecs: Vec<ConsumerCodecMapping>,
    pub header_extensions: Vec<ConsumerHeaderExtensionMapping>,
}

/// Validates [`RtpCapabilities`].
pub(crate) fn validate_rtp_capabilities(
    caps: &RtpCapabilities,
) -> Result<(), RtpCapabilitiesError> {
    for codec in &caps.codecs {
        validate_rtp_codec_capability(codec)?;
    }

    Ok(())
}

/// Validates [`RouterRtpCapabilities`].
fn validate_router_rtp_capabilities(
    caps: &RouterRtpCapabilities,
) -> Result<(), RtpCapabilitiesError> {
    for codec in &caps.codecs {
        validate_router_rtp_codec_capability(codec)?;
    }

    Ok(())
}

/// Validates [`RtpParameters`].
pub(crate) fn validate_and_normalize_rtp_parameters(
    rtp_parameters: &mut RtpParameters,
) -> Result<(), RtpParametersError> {
    for codec in &rtp_parameters.codecs {
        validate_rtp_codec_parameters(codec)?;
    }

    for ext in &mut rtp_parameters.header_extensions {
        validate_and_normalize_rtp_header_extension_parameters(ext)?;
    }

    for encoding in &mut rtp_parameters.encodings {
        validate_and_normalize_rtp_encoding_parameters(encoding);
    }

    validate_and_normalize_rtcp_parameters(&mut rtp_parameters.rtcp);

    Ok(())
}

/// Generate RTP capabilities for the Router based on the given media codecs and mediasoup supported
/// RTP capabilities.
pub(crate) fn generate_router_rtp_capabilities(
    mut media_codecs: Vec<RouterRtpCodecCapability>,
) -> Result<RtpCapabilities, RtpCapabilitiesError> {
    let supported_rtp_capabilities = supported_rtp_capabilities::get_supported_rtp_capabilities();

    validate_router_rtp_capabilities(&supported_rtp_capabilities)?;

    let mut dynamic_payload_types = Vec::from(DYNAMIC_PAYLOAD_TYPES);
    let mut caps = RtpCapabilities {
        codecs: vec![],
        header_extensions: supported_rtp_capabilities.header_extensions,
    };

    for media_codec in &mut media_codecs {
        validate_router_rtp_codec_capability(media_codec)?;

        let codec = match supported_rtp_capabilities
            .codecs
            .iter()
            .find(|supported_codec| {
                match_codecs((&*media_codec).into(), (*supported_codec).into(), false).is_ok()
            }) {
            Some(codec) => codec,
            None => {
                return Err(RtpCapabilitiesError::UnsupportedCodec {
                    mime_type: media_codec.mime_type(),
                });
            }
        };

        let preferred_payload_type = match media_codec.preferred_payload_type() {
            Some(preferred_payload_type) => {
                // If the given media codec has preferred_payload_type, keep it.
                // Also remove the payload_type from the list of available dynamic values.
                dynamic_payload_types.retain(|&pt| pt != preferred_payload_type);

                preferred_payload_type
            }
            None => {
                if let Some(preferred_payload_type) = codec.preferred_payload_type() {
                    // Otherwise if the supported codec has preferredPayloadType, use it.
                    // No need to remove it from the list since it's not a dynamic value.
                    preferred_payload_type
                } else {
                    // Otherwise choose a dynamic one.
                    if dynamic_payload_types.is_empty() {
                        return Err(RtpCapabilitiesError::CannotAllocate);
                    }
                    // Take the first available payload type and remove it from the list.
                    dynamic_payload_types.remove(0)
                }
            }
        };

        // Ensure there is not duplicated preferredPayloadType values.
        for codec in &caps.codecs {
            if codec.preferred_payload_type() == preferred_payload_type {
                return Err(RtpCapabilitiesError::DuplicatedPreferredPayloadType(
                    preferred_payload_type,
                ));
            }
        }

        let codec_finalized = match codec {
            RouterRtpCodecCapability::Audio {
                mime_type,
                preferred_payload_type: _,
                clock_rate,
                channels,
                parameters,
                rtcp_feedback,
            } => RtpCodecCapability::Audio {
                mime_type: *mime_type,
                preferred_payload_type,
                clock_rate: *clock_rate,
                channels: *channels,
                parameters: {
                    // Merge the media codec parameters.
                    let mut parameters = parameters.clone();
                    parameters.extend(mem::take(media_codec.parameters_mut()));
                    parameters
                },
                rtcp_feedback: rtcp_feedback.clone(),
            },
            RouterRtpCodecCapability::Video {
                mime_type,
                preferred_payload_type: _,
                clock_rate,
                parameters,
                rtcp_feedback,
            } => RtpCodecCapability::Video {
                mime_type: *mime_type,
                preferred_payload_type,
                clock_rate: *clock_rate,
                parameters: {
                    // Merge the media codec parameters.
                    let mut parameters = parameters.clone();
                    parameters.extend(mem::take(media_codec.parameters_mut()));
                    parameters
                },
                rtcp_feedback: rtcp_feedback.clone(),
            },
        };

        // Add a RTX video codec if video.
        if matches!(codec_finalized, RtpCodecCapability::Video { .. }) {
            if dynamic_payload_types.is_empty() {
                return Err(RtpCapabilitiesError::CannotAllocate);
            }
            // Take the first available payload_type and remove it from the list.
            let payload_type = dynamic_payload_types.remove(0);

            let rtx_codec = RtpCodecCapability::Video {
                mime_type: MimeTypeVideo::Rtx,
                preferred_payload_type: payload_type,
                clock_rate: codec_finalized.clock_rate(),
                parameters: RtpCodecParametersParameters::from([(
                    "apt",
                    codec_finalized.preferred_payload_type().into(),
                )]),
                rtcp_feedback: vec![],
            };

            // Append to the codec list.
            caps.codecs.push(codec_finalized);
            caps.codecs.push(rtx_codec);
        } else {
            // Append to the codec list.
            caps.codecs.push(codec_finalized);
        }
    }

    Ok(caps)
}

/// Get a mapping of codec payloads and encodings of the given Producer RTP parameters as values
/// expected by the Router.
pub(crate) fn get_producer_rtp_parameters_mapping(
    rtp_parameters: &mut RtpParameters,
    rtp_capabilities: &RtpCapabilities,
) -> Result<RtpCodecsEncodingsMapping, RtpParametersMappingError> {
    let mut rtp_mapping = RtpCodecsEncodingsMapping::default();

    // Match parameters media codecs to capabilities media codecs. Each entry is the index of the
    // codec in the parameters and its capabilities codec, in insertion order.
    let mut codec_to_cap_codec = Vec::<(usize, &RtpCodecCapability)>::new();

    for (idx, codec) in rtp_parameters.codecs.iter_mut().enumerate() {
        if codec.is_rtx() {
            continue;
        }

        // Search for the same media codec in capabilities.
        let Some((matched_cap_codec, profile_level_id)) =
            rtp_capabilities.codecs.iter().find_map(|cap_codec| {
                match_codecs((&*codec).into(), cap_codec.into(), true)
                    .ok()
                    .map(|profile_level_id| (cap_codec, profile_level_id))
            })
        else {
            return Err(RtpParametersMappingError::UnsupportedCodec {
                mime_type: codec.mime_type(),
                payload_type: codec.payload_type(),
            });
        };

        // Set the selected H264 profile-level-id into the Producer codec.
        if let Some(profile_level_id) = profile_level_id {
            codec
                .parameters_mut()
                .insert("profile-level-id", profile_level_id);
        }

        codec_to_cap_codec.push((idx, matched_cap_codec));
    }

    // Match parameters RTX codecs to capabilities RTX codecs.
    for (idx, codec) in rtp_parameters.codecs.iter().enumerate() {
        if !codec.is_rtx() {
            continue;
        }

        // Search for the associated media codec.
        let associated_media_codec_idx = rtp_parameters.codecs.iter().position(|media_codec| {
            if media_codec.is_rtx() {
                return false;
            }

            let media_codec_payload_type = media_codec.payload_type();
            let codec_parameters_apt = codec.parameters().get("apt");

            match codec_parameters_apt {
                Some(RtpCodecParametersParametersValue::Number(apt)) => {
                    i64::from(media_codec_payload_type) == *apt
                }
                _ => false,
            }
        });

        match associated_media_codec_idx {
            Some(associated_media_codec_idx) => {
                // Every media codec was mapped above, or the function already returned.
                let cap_media_codec = codec_to_cap_codec
                    .iter()
                    .find_map(|(codec_idx, cap_codec)| {
                        (*codec_idx == associated_media_codec_idx).then_some(*cap_codec)
                    })
                    .unwrap();

                // Ensure that the capabilities media codec has a RTX codec.
                let associated_cap_rtx_codec = rtp_capabilities.codecs.iter().find(|cap_codec| {
                    if !cap_codec.is_rtx() {
                        return false;
                    }

                    let cap_codec_parameters_apt = cap_codec.parameters().get("apt");
                    match cap_codec_parameters_apt {
                        Some(RtpCodecParametersParametersValue::Number(apt)) => {
                            i64::from(cap_media_codec.preferred_payload_type()) == *apt
                        }
                        _ => false,
                    }
                });

                match associated_cap_rtx_codec {
                    Some(associated_cap_rtx_codec) => {
                        codec_to_cap_codec.push((idx, associated_cap_rtx_codec));
                    }
                    None => {
                        return Err(RtpParametersMappingError::UnsupportedRtxCodec {
                            preferred_payload_type: cap_media_codec.preferred_payload_type(),
                        });
                    }
                }
            }
            None => {
                return Err(RtpParametersMappingError::MissingMediaCodecForRtx {
                    payload_type: codec.payload_type(),
                });
            }
        }
    }

    // Generate codecs mapping.
    for (idx, cap_codec) in codec_to_cap_codec {
        rtp_mapping.codecs.push(RtpCodecsEncodingsMappingCodec {
            payload_type: rtp_parameters.codecs[idx].payload_type(),
            mapped_payload_type: cap_codec.preferred_payload_type(),
        });
    }

    // Generate encodings mapping.
    for (mapped_ssrc, encoding) in (generate_ssrc()..).zip(&rtp_parameters.encodings) {
        rtp_mapping
            .encodings
            .push(RtpCodecsEncodingsMappingEncoding {
                ssrc: encoding.ssrc,
                rid: encoding.rid.clone(),
                mapped_ssrc,
            });
    }

    Ok(rtp_mapping)
}

/// Generate RTP parameters to be internally used by Consumers given the RTP parameters of a Producer
/// and the RTP capabilities of the Router.
pub(crate) fn get_consumable_rtp_parameters(
    kind: MediaKind,
    params: &RtpParameters,
    caps: &RtpCapabilities,
    rtp_mapping: &RtpCodecsEncodingsMapping,
) -> RtpParameters {
    let mut consumable_params = RtpParameters::default();

    for codec in &params.codecs {
        if codec.is_rtx() {
            continue;
        }

        let consumable_codec_pt = rtp_mapping
            .codecs
            .iter()
            .find(|entry| entry.payload_type == codec.payload_type())
            .unwrap()
            .mapped_payload_type;

        let consumable_codec = match caps
            .codecs
            .iter()
            .find(|cap_codec| cap_codec.preferred_payload_type() == consumable_codec_pt)
            .unwrap()
        {
            RtpCodecCapability::Audio {
                mime_type,
                preferred_payload_type,
                clock_rate,
                channels,
                parameters: _,
                rtcp_feedback,
            } => {
                RtpCodecParameters::Audio {
                    mime_type: *mime_type,
                    payload_type: *preferred_payload_type,
                    clock_rate: *clock_rate,
                    channels: *channels,
                    // Keep the Producer codec parameters.
                    parameters: codec.parameters().clone(),
                    rtcp_feedback: rtcp_feedback.clone(),
                }
            }
            RtpCodecCapability::Video {
                mime_type,
                preferred_payload_type,
                clock_rate,
                parameters: _,
                rtcp_feedback,
            } => {
                RtpCodecParameters::Video {
                    mime_type: *mime_type,
                    payload_type: *preferred_payload_type,
                    clock_rate: *clock_rate,
                    // Keep the Producer codec parameters.
                    parameters: codec.parameters().clone(),
                    rtcp_feedback: rtcp_feedback.clone(),
                }
            }
        };

        let consumable_cap_rtx_codec = caps.codecs.iter().find(|cap_rtx_codec| {
            if !cap_rtx_codec.is_rtx() {
                return false;
            }

            let cap_rtx_codec_parameters_apt = cap_rtx_codec.parameters().get("apt");

            match cap_rtx_codec_parameters_apt {
                Some(RtpCodecParametersParametersValue::Number(apt)) => {
                    u8::try_from(*apt).is_ok_and(|apt| apt == consumable_codec.payload_type())
                }
                _ => false,
            }
        });

        consumable_params.codecs.push(consumable_codec);

        if let Some(consumable_cap_rtx_codec) = consumable_cap_rtx_codec {
            let consumable_rtx_codec = match consumable_cap_rtx_codec {
                RtpCodecCapability::Audio {
                    mime_type,
                    preferred_payload_type,
                    clock_rate,
                    channels,
                    parameters,
                    rtcp_feedback,
                } => RtpCodecParameters::Audio {
                    mime_type: *mime_type,
                    payload_type: *preferred_payload_type,
                    clock_rate: *clock_rate,
                    channels: *channels,
                    parameters: parameters.clone(),
                    rtcp_feedback: rtcp_feedback.clone(),
                },
                RtpCodecCapability::Video {
                    mime_type,
                    preferred_payload_type,
                    clock_rate,
                    parameters,
                    rtcp_feedback,
                } => RtpCodecParameters::Video {
                    mime_type: *mime_type,
                    payload_type: *preferred_payload_type,
                    clock_rate: *clock_rate,
                    parameters: parameters.clone(),
                    rtcp_feedback: rtcp_feedback.clone(),
                },
            };

            consumable_params.codecs.push(consumable_rtx_codec);
        }
    }

    for cap_ext in &caps.header_extensions {
        // Just take RTP header extension that can be used in Consumers.
        if cap_ext.kind != kind {
            continue;
        }
        if !matches!(
            cap_ext.direction,
            RtpHeaderExtensionDirection::SendRecv | RtpHeaderExtensionDirection::SendOnly
        ) {
            continue;
        }

        // 'abs-capture-time' is just proxied from the packets of this Producer, so don't announce it
        // to Consumers unless this Producer negotiated it. Otherwise a Producer created out of a
        // pipe Consumer would announce it and the worker would wait forever for an extension that
        // is never going to arrive.
        if cap_ext.uri == RtpHeaderExtensionUri::AbsCaptureTime
            && !params
                .header_extensions
                .iter()
                .any(|ext| ext.uri == cap_ext.uri)
        {
            continue;
        }

        // The Dependency Descriptor RTP extension given to a Consumer is written out of the one in
        // the packets of this Producer, so don't announce it to Consumers unless this Producer
        // negotiated it. Otherwise a Consumer would negotiate an extension that is never going to
        // arrive, and it would wrap its frame ids at the 16 bits of the Dependency Descriptor
        // rather than at the 15 of the VP9 picture ids it is actually given.
        if cap_ext.uri == RtpHeaderExtensionUri::DependencyDescriptor
            && !params
                .header_extensions
                .iter()
                .any(|ext| ext.uri == cap_ext.uri)
        {
            continue;
        }

        let consumable_ext = RtpHeaderExtensionParameters {
            uri: cap_ext.uri,
            id: cap_ext.preferred_id,
            encrypt: Some(cap_ext.preferred_encrypt),
            parameters: RtpCodecParametersParameters::default(),
        };

        consumable_params.header_extensions.push(consumable_ext);
    }

    for (consumable_encoding, mapped_ssrc) in params.encodings.iter().zip(
        rtp_mapping
            .encodings
            .iter()
            .map(|encoding| encoding.mapped_ssrc),
    ) {
        let mut consumable_encoding = consumable_encoding.clone();
        // Remove useless fields.
        consumable_encoding.rid.take();
        consumable_encoding.rtx.take();
        consumable_encoding.codec_payload_type.take();

        // Set the mapped ssrc.
        consumable_encoding.ssrc = Some(mapped_ssrc);

        consumable_params.encodings.push(consumable_encoding);
    }

    consumable_params.rtcp = RtcpParameters {
        cname: params.rtcp.cname.clone(),
        reduced_size: Some(true),
    };

    consumable_params.msid.clone_from(&params.msid);

    consumable_params
}

/// Check whether the given RTP capabilities can consume the given Producer.
pub(crate) fn can_consume(
    consumable_params: &RtpParameters,
    caps: &RtpCapabilities,
) -> Result<bool, RtpCapabilitiesError> {
    validate_rtp_capabilities(caps)?;

    let mut matching_codecs = Vec::<&RtpCodecParameters>::new();

    for codec in &consumable_params.codecs {
        if caps
            .codecs
            .iter()
            .any(|cap_codec| match_codecs(cap_codec.into(), codec.into(), true).is_ok())
        {
            matching_codecs.push(codec);
        }
    }

    // Ensure there is at least one media codec.
    Ok(matching_codecs
        .first()
        .map(|codec| !codec.is_rtx())
        .unwrap_or_default())
}

/// Input source for [`get_consumer_rtp_parameters`].
///
/// - [`RemoteRtpSource::Capabilities`] runs the default ORTC path: iterate the
///   producer-side consumable codecs and keep the ones matching any of the
///   caller's capabilities, inheriting rtcpFeedback from the matched
///   capability.
/// - [`RemoteRtpSource::Parameters`] runs the override path: iterate the
///   caller-provided rtpParameters codecs (which dictate wire PTs / ext ids)
///   and keep the ones that have a compatible producer-side counterpart.
pub(crate) enum RemoteRtpSource<'a> {
    Capabilities(&'a RtpCapabilities),
    Parameters(&'a RtpParameters),
}

/// Generate RTP parameters for a specific Consumer.
///
/// It reduces encodings to just one unless `pipe` is set, takes into account given RTP capabilities
/// to reduce codecs, codecs' RTCP feedback and header extensions, and also enables or disables MID,
/// RTX and BWE.
#[allow(clippy::suspicious_operation_groupings)]
pub(crate) fn get_consumer_rtp_parameters(
    consumable_rtp_parameters: &RtpParameters,
    remote: RemoteRtpSource<'_>,
    pipe: bool,
    enable_mid: bool,
    enable_rtx: bool,
    enable_bwe: bool,
) -> Result<(RtpParameters, Option<ConsumerRtpMapping>), ConsumerRtpParametersError> {
    let mut consumer_mapping = None;
    let allow_extension = |uri| {
        if !enable_mid && uri == RtpHeaderExtensionUri::Mid {
            return false;
        }
        enable_bwe
            || !matches!(
                uri,
                RtpHeaderExtensionUri::AbsSendTime | RtpHeaderExtensionUri::TransportWideCcDraft01
            )
    };
    let mut consumer_params: RtpParameters;

    match remote {
        RemoteRtpSource::Capabilities(caps) => {
            for cap_codec in &caps.codecs {
                validate_rtp_codec_capability(cap_codec)
                    .map_err(ConsumerRtpParametersError::InvalidCapabilities)?;
            }

            consumer_params = RtpParameters {
                rtcp: consumable_rtp_parameters.rtcp.clone(),
                msid: consumable_rtp_parameters.msid.clone(),
                ..RtpParameters::default()
            };
            // Iterate producer-side consumable codecs; the caller's
            // capabilities are used as the codec-match table so that its
            // rtcpFeedback makes it into the final consumer_params.
            for mut codec in consumable_rtp_parameters.codecs.clone() {
                if !enable_rtx && codec.is_rtx() {
                    continue;
                }

                if let Some(matched_cap_codec) = caps
                    .codecs
                    .iter()
                    .find(|c| match_codecs((*c).into(), (&codec).into(), true).is_ok())
                {
                    *codec.rtcp_feedback_mut() = matched_cap_codec
                        .rtcp_feedback()
                        .iter()
                        .filter(|&&fb| enable_rtx || fb != RtcpFeedback::Nack)
                        .copied()
                        .collect();
                    consumer_params.codecs.push(codec);
                }
            }

            // Keep the producer-side extension only when the remote capability
            // advertises the same URI AND `preferred_id`.
            consumer_params.header_extensions = consumable_rtp_parameters
                .header_extensions
                .iter()
                .filter(|ext| {
                    allow_extension(ext.uri)
                        && caps
                            .header_extensions
                            .iter()
                            .any(|cap_ext| cap_ext.preferred_id == ext.id && cap_ext.uri == ext.uri)
                })
                .cloned()
                .collect();
        }
        RemoteRtpSource::Parameters(override_params) => {
            consumer_params = RtpParameters {
                mid: override_params.mid.clone(),
                rtcp: override_params.rtcp.clone(),
                msid: override_params
                    .msid
                    .clone()
                    .or_else(|| consumable_rtp_parameters.msid.clone()),
                ..RtpParameters::default()
            };
            let mut mapping = ConsumerRtpMapping::default();

            let mut used_producer_pts = std::collections::HashSet::new();

            for consumer_codec in override_params.codecs.iter().filter(|c| !c.is_rtx()) {
                let Some(producer_codec) = consumable_rtp_parameters.codecs.iter().find(|codec| {
                    !used_producer_pts.contains(&codec.payload_type())
                        && match_codecs((*codec).into(), consumer_codec.into(), true).is_ok()
                }) else {
                    continue;
                };

                used_producer_pts.insert(producer_codec.payload_type());
                mapping.codecs.push(ConsumerCodecMapping {
                    producer_payload_type: producer_codec.payload_type(),
                    consumer_payload_type: consumer_codec.payload_type(),
                });

                if !enable_rtx {
                    continue;
                }
                if let (Some(producer_rtx), Some(consumer_rtx)) = (
                    associated_rtx_codec(consumable_rtp_parameters, producer_codec.payload_type()),
                    associated_rtx_codec(override_params, consumer_codec.payload_type()),
                ) {
                    if match_codecs(producer_rtx.into(), consumer_rtx.into(), true).is_ok() {
                        mapping.codecs.push(ConsumerCodecMapping {
                            producer_payload_type: producer_rtx.payload_type(),
                            consumer_payload_type: consumer_rtx.payload_type(),
                        });
                    }
                }
            }

            for codec in &override_params.codecs {
                if mapping
                    .codecs
                    .iter()
                    .any(|pair| pair.consumer_payload_type == codec.payload_type())
                {
                    let mut selected = codec.clone();
                    selected
                        .rtcp_feedback_mut()
                        .retain(|fb| enable_rtx || *fb != RtcpFeedback::Nack);
                    consumer_params.codecs.push(selected);
                }
            }

            for ext in &override_params.header_extensions {
                if !allow_extension(ext.uri) {
                    continue;
                }
                let Some(producer) = consumable_rtp_parameters
                    .header_extensions
                    .iter()
                    .find(|candidate| candidate.uri == ext.uri)
                else {
                    continue;
                };
                mapping
                    .header_extensions
                    .push(ConsumerHeaderExtensionMapping {
                        producer_ext_id: producer.id,
                        consumer_ext_id: ext.id,
                    });
                consumer_params.header_extensions.push(ext.clone());
            }
            consumer_mapping = Some(mapping);
        }
    }

    let mut rtx_supported = false;

    // Must sanitize the list of matched codecs by removing useless RTX codecs.
    let mut remove_codecs = Vec::new();
    for (idx, codec) in consumer_params.codecs.iter().enumerate() {
        if codec.is_rtx() {
            // Search for the associated media codec.
            let associated_media_codec = consumer_params.codecs.iter().find(|media_codec| {
                match codec.parameters().get("apt") {
                    Some(RtpCodecParametersParametersValue::Number(apt)) => {
                        u8::try_from(*apt).is_ok_and(|apt| media_codec.payload_type() == apt)
                    }
                    _ => false,
                }
            });

            if associated_media_codec.is_some() {
                rtx_supported = true;
            } else {
                remove_codecs.push(idx);
            }
        }
    }
    for idx in remove_codecs.into_iter().rev() {
        consumer_params.codecs.remove(idx);
    }

    // Ensure there is at least one media codec.
    if consumer_params.codecs.is_empty() || consumer_params.codecs[0].is_rtx() {
        return Err(ConsumerRtpParametersError::NoCompatibleMediaCodecs);
    }

    // Reduce codecs' RTCP feedback. Use Transport-CC if available, REMB otherwise.
    if consumer_params
        .header_extensions
        .iter()
        .any(|ext| ext.uri == RtpHeaderExtensionUri::TransportWideCcDraft01)
    {
        for codec in &mut consumer_params.codecs {
            codec
                .rtcp_feedback_mut()
                .retain(|fb| fb != &RtcpFeedback::GoogRemb);
        }
    } else if consumer_params
        .header_extensions
        .iter()
        .any(|ext| ext.uri == RtpHeaderExtensionUri::AbsSendTime)
    {
        for codec in &mut consumer_params.codecs {
            codec
                .rtcp_feedback_mut()
                .retain(|fb| fb != &RtcpFeedback::TransportCc);
        }
    } else {
        for codec in &mut consumer_params.codecs {
            codec
                .rtcp_feedback_mut()
                .retain(|fb| !matches!(fb, RtcpFeedback::GoogRemb | RtcpFeedback::TransportCc));
        }
    }

    if pipe {
        for ((encoding, ssrc), rtx_ssrc) in consumable_rtp_parameters
            .encodings
            .iter()
            .zip(generate_ssrc()..)
            .zip(generate_ssrc()..)
        {
            consumer_params.encodings.push(RtpEncodingParameters {
                ssrc: Some(ssrc),
                rtx: if rtx_supported {
                    Some(RtpEncodingParametersRtx { ssrc: rtx_ssrc })
                } else {
                    None
                },
                ..encoding.clone()
            });
        }
    } else {
        let mut consumer_encoding = RtpEncodingParameters {
            ssrc: Some(generate_ssrc()),
            ..RtpEncodingParameters::default()
        };

        if rtx_supported {
            consumer_encoding.rtx = Some(RtpEncodingParametersRtx {
                ssrc: consumer_encoding.ssrc.unwrap() + 1,
            });
        }

        // If any of the consumable_rtp_parameters.encodings has scalability_mode, process it
        // (assume all encodings have the same value).
        let mut scalability_mode =
            consumable_rtp_parameters
                .encodings
                .iter()
                .find_map(|encoding| {
                    encoding
                        .scalability_mode
                        .clone()
                        .filter(|scalability_mode| !scalability_mode.is_empty())
                });

        // If there is simulcast, mangle spatial layers in scalabilityMode.
        if consumable_rtp_parameters.encodings.len() > 1 {
            let temporal_layers =
                parse_scalability_mode(scalability_mode.as_deref()).temporal_layers;

            scalability_mode = Some(format!(
                "L{}T{}",
                consumable_rtp_parameters.encodings.len(),
                temporal_layers
            ));
        }

        consumer_encoding.scalability_mode = scalability_mode;

        // Use the maximum max_bitrate in any encoding and honor it in the Consumer's encoding.
        consumer_encoding.max_bitrate = consumable_rtp_parameters
            .encodings
            .iter()
            .filter_map(|encoding| encoding.max_bitrate)
            .max()
            .filter(|&max_bitrate| max_bitrate > 0);

        // Set a single encoding for the Consumer.
        consumer_params.encodings.push(consumer_encoding);
    }

    Ok((consumer_params, consumer_mapping))
}

/// Generate RTP parameters for a pipe Consumer.
///
/// It keeps all original consumable encodings and removes support for BWE. If
/// `enable_rtx` is false, it also removes RTX and NACK support.
pub(crate) fn get_pipe_consumer_rtp_parameters(
    consumable_rtp_parameters: &RtpParameters,
    enable_rtx: bool,
) -> RtpParameters {
    let mut consumer_params = RtpParameters {
        mid: None,
        codecs: vec![],
        header_extensions: vec![],
        encodings: vec![],
        rtcp: consumable_rtp_parameters.rtcp.clone(),
        msid: consumable_rtp_parameters.msid.clone(),
    };

    for codec in &consumable_rtp_parameters.codecs {
        if !enable_rtx && codec.is_rtx() {
            continue;
        }

        let mut codec = codec.clone();

        // Drop the bandwidth estimation feedback, which a PipeTransport doesn't run, and the
        // generic NACK when there is no RTX to retransmit with.
        codec.rtcp_feedback_mut().retain(|fb| {
            !matches!(fb, RtcpFeedback::GoogRemb | RtcpFeedback::TransportCc)
                && (enable_rtx || fb != &RtcpFeedback::Nack)
        });

        consumer_params.codecs.push(codec);
    }

    // Reduce RTP extensions by disabling transport MID and BWE related ones.
    consumer_params.header_extensions = consumable_rtp_parameters
        .header_extensions
        .iter()
        .filter(|ext| {
            !matches!(
                ext.uri,
                RtpHeaderExtensionUri::Mid
                    | RtpHeaderExtensionUri::AbsSendTime
                    | RtpHeaderExtensionUri::TransportWideCcDraft01
            )
        })
        .cloned()
        .collect();

    for ((encoding, ssrc), rtx_ssrc) in consumable_rtp_parameters
        .encodings
        .iter()
        .zip(generate_ssrc()..)
        .zip(generate_ssrc()..)
    {
        consumer_params.encodings.push(RtpEncodingParameters {
            ssrc: Some(ssrc),
            rtx: if enable_rtx {
                Some(RtpEncodingParametersRtx { ssrc: rtx_ssrc })
            } else {
                None
            },
            ..encoding.clone()
        });
    }

    consumer_params
}

/// Removes from the given RTP parameters everything related to bandwidth estimation, which a
/// transport that doesn't run it must not negotiate.
pub(crate) fn disable_bwe_in_rtp_parameters(rtp_parameters: &mut RtpParameters) {
    rtp_parameters.header_extensions.retain(|ext| {
        !matches!(
            ext.uri,
            RtpHeaderExtensionUri::AbsSendTime | RtpHeaderExtensionUri::TransportWideCcDraft01
        )
    });

    for codec in &mut rtp_parameters.codecs {
        codec
            .rtcp_feedback_mut()
            .retain(|fb| !matches!(fb, RtcpFeedback::GoogRemb | RtcpFeedback::TransportCc));
    }
}

fn associated_rtx_codec(parameters: &RtpParameters, media_pt: u8) -> Option<&RtpCodecParameters> {
    parameters.codecs.iter().find(|codec| {
        codec.is_rtx()
            && matches!(codec.parameters().get("apt"),
                Some(RtpCodecParametersParametersValue::Number(apt)) if *apt == i64::from(media_pt))
    })
}

struct CodecToMatch<'a> {
    channels: Option<NonZeroU8>,
    clock_rate: NonZeroU32,
    mime_type: MimeType,
    parameters: &'a RtpCodecParametersParameters,
}

impl<'a> From<&'a RouterRtpCodecCapability> for CodecToMatch<'a> {
    fn from(router_rtp_codec_capability: &'a RouterRtpCodecCapability) -> Self {
        match router_rtp_codec_capability {
            RouterRtpCodecCapability::Audio {
                mime_type,
                channels,
                clock_rate,
                parameters,
                ..
            } => Self {
                channels: Some(*channels),
                clock_rate: *clock_rate,
                mime_type: MimeType::Audio(*mime_type),
                parameters,
            },
            RouterRtpCodecCapability::Video {
                mime_type,
                clock_rate,
                parameters,
                ..
            } => Self {
                channels: None,
                clock_rate: *clock_rate,
                mime_type: MimeType::Video(*mime_type),
                parameters,
            },
        }
    }
}

impl<'a> From<&'a RtpCodecCapability> for CodecToMatch<'a> {
    fn from(rtp_codec_capability: &'a RtpCodecCapability) -> Self {
        match rtp_codec_capability {
            RtpCodecCapability::Audio {
                mime_type,
                channels,
                clock_rate,
                parameters,
                ..
            } => Self {
                channels: Some(*channels),
                clock_rate: *clock_rate,
                mime_type: MimeType::Audio(*mime_type),
                parameters,
            },
            RtpCodecCapability::Video {
                mime_type,
                clock_rate,
                parameters,
                ..
            } => Self {
                channels: None,
                clock_rate: *clock_rate,
                mime_type: MimeType::Video(*mime_type),
                parameters,
            },
        }
    }
}

impl<'a> From<&'a RtpCodecParameters> for CodecToMatch<'a> {
    fn from(rtp_codec_parameters: &'a RtpCodecParameters) -> Self {
        match rtp_codec_parameters {
            RtpCodecParameters::Audio {
                mime_type,
                channels,
                clock_rate,
                parameters,
                ..
            } => Self {
                channels: Some(*channels),
                clock_rate: *clock_rate,
                mime_type: MimeType::Audio(*mime_type),
                parameters,
            },
            RtpCodecParameters::Video {
                mime_type,
                clock_rate,
                parameters,
                ..
            } => Self {
                channels: None,
                clock_rate: *clock_rate,
                mime_type: MimeType::Video(*mime_type),
                parameters,
            },
        }
    }
}

/// Returns selected `Ok(Some(profile-level-id))` for H264 codec and `Ok(None)` for others
fn match_codecs(
    codec_a: CodecToMatch<'_>,
    codec_b: CodecToMatch<'_>,
    strict: bool,
) -> Result<Option<String>, ()> {
    if codec_a.mime_type != codec_b.mime_type {
        return Err(());
    }

    if codec_a.channels != codec_b.channels {
        return Err(());
    }

    if codec_a.clock_rate != codec_b.clock_rate {
        return Err(());
    }
    // Per codec special checks.
    match codec_a.mime_type {
        MimeType::Audio(MimeTypeAudio::MultiChannelOpus) => {
            let num_streams_a = codec_a.parameters.get("num_streams");
            let num_streams_b = codec_b.parameters.get("num_streams");

            if num_streams_a != num_streams_b {
                return Err(());
            }

            let coupled_streams_a = codec_a.parameters.get("coupled_streams");
            let coupled_streams_b = codec_b.parameters.get("coupled_streams");

            if coupled_streams_a != coupled_streams_b {
                return Err(());
            }
        }
        MimeType::Video(MimeTypeVideo::H264) => {
            if strict {
                let packetization_mode_a = codec_a
                    .parameters
                    .get("packetization-mode")
                    .unwrap_or(&RtpCodecParametersParametersValue::Number(0));
                let packetization_mode_b = codec_b
                    .parameters
                    .get("packetization-mode")
                    .unwrap_or(&RtpCodecParametersParametersValue::Number(0));

                if packetization_mode_a != packetization_mode_b {
                    return Err(());
                }

                let profile_level_id_a =
                    codec_a
                        .parameters
                        .get("profile-level-id")
                        .and_then(|p| match p {
                            RtpCodecParametersParametersValue::String(s) => Some(s.as_ref()),
                            RtpCodecParametersParametersValue::Number(_)
                            | RtpCodecParametersParametersValue::Double(_) => None,
                        });
                let profile_level_id_b =
                    codec_b
                        .parameters
                        .get("profile-level-id")
                        .and_then(|p| match p {
                            RtpCodecParametersParametersValue::String(s) => Some(s.as_ref()),
                            RtpCodecParametersParametersValue::Number(_)
                            | RtpCodecParametersParametersValue::Double(_) => None,
                        });

                // If neither codec has profile-level-id, both use the default profile and no
                // profile-level-id is selected.
                let profile_level_id_missing =
                    profile_level_id_a.is_none() && profile_level_id_b.is_none();

                let (profile_level_id_a, profile_level_id_b) =
                    match h264_profile_level_id::is_same_profile(
                        profile_level_id_a,
                        profile_level_id_b,
                    ) {
                        Some((profile_level_id_a, profile_level_id_b)) => {
                            (profile_level_id_a, profile_level_id_b)
                        }
                        None => {
                            return Err(());
                        }
                    };

                if profile_level_id_missing {
                    return Ok(None);
                }

                let selected_profile_level_id =
                    h264_profile_level_id::generate_profile_level_id_for_answer(
                        Some(profile_level_id_a),
                        codec_a
                            .parameters
                            .get("level-asymmetry-allowed")
                            .map(|p| p == &RtpCodecParametersParametersValue::Number(1))
                            .unwrap_or_default(),
                        Some(profile_level_id_b),
                        codec_b
                            .parameters
                            .get("level-asymmetry-allowed")
                            .map(|p| p == &RtpCodecParametersParametersValue::Number(1))
                            .unwrap_or_default(),
                    );

                return match selected_profile_level_id {
                    Ok(selected_profile_level_id) => {
                        Ok(Some(selected_profile_level_id.to_string()))
                    }
                    Err(_) => Err(()),
                };
            }
        }
        MimeType::Video(MimeTypeVideo::Vp9) => {
            // If strict matching check profile-id.
            if strict {
                let profile_id_a = codec_a
                    .parameters
                    .get("profile-id")
                    .unwrap_or(&RtpCodecParametersParametersValue::Number(0));
                let profile_id_b = codec_b
                    .parameters
                    .get("profile-id")
                    .unwrap_or(&RtpCodecParametersParametersValue::Number(0));

                if profile_id_a != profile_id_b {
                    return Err(());
                }
            }
        }

        _ => {}
    }

    Ok(None)
}

/// Validates [`RtpCodecCapability`].
fn validate_rtp_codec_capability(codec: &RtpCodecCapability) -> Result<(), RtpCapabilitiesError> {
    validate_rtp_codec_capability_parameters(codec.parameters())
}

/// Validates [`RouterRtpCodecCapability`].
fn validate_router_rtp_codec_capability(
    codec: &RouterRtpCodecCapability,
) -> Result<(), RtpCapabilitiesError> {
    validate_rtp_codec_capability_parameters(codec.parameters())
}

/// Validates the parameters of a [`RtpCodecCapability`] or a [`RouterRtpCodecCapability`].
fn validate_rtp_codec_capability_parameters(
    parameters: &RtpCodecParametersParameters,
) -> Result<(), RtpCapabilitiesError> {
    for (key, value) in parameters.iter() {
        // The worker stores integer values in 32 bit signed integers.
        if let RtpCodecParametersParametersValue::Number(number) = value {
            if i32::try_from(*number).is_err() {
                return Err(RtpCapabilitiesError::IntegerParameterOutOfRange {
                    key: key.clone(),
                    value: *number,
                });
            }
        }

        // Specific parameters validation.
        if key.as_ref() == "apt" {
            match value {
                RtpCodecParametersParametersValue::Number(_)
                | RtpCodecParametersParametersValue::Double(_) => {
                    // Good
                }
                RtpCodecParametersParametersValue::String(string) => {
                    return Err(RtpCapabilitiesError::InvalidAptParameter(string.clone()));
                }
            }
        }
    }

    Ok(())
}

/// Validates [`RtpCodecParameters`].
fn validate_rtp_codec_parameters(codec: &RtpCodecParameters) -> Result<(), RtpParametersError> {
    for (key, value) in codec.parameters().iter() {
        // The worker stores integer values in 32 bit signed integers.
        if let RtpCodecParametersParametersValue::Number(number) = value {
            if i32::try_from(*number).is_err() {
                return Err(RtpParametersError::IntegerParameterOutOfRange {
                    key: key.clone(),
                    value: *number,
                });
            }
        }

        // Specific parameters validation.
        if key.as_ref() == "apt" {
            match value {
                RtpCodecParametersParametersValue::Number(_)
                | RtpCodecParametersParametersValue::Double(_) => {
                    // Good
                }
                RtpCodecParametersParametersValue::String(string) => {
                    return Err(RtpParametersError::InvalidAptParameter(string.clone()));
                }
            }
        }
    }

    Ok(())
}

/// Validates [`RtpHeaderExtensionParameters`]. It sets `encrypt` to `false` if unset.
fn validate_and_normalize_rtp_header_extension_parameters(
    ext: &mut RtpHeaderExtensionParameters,
) -> Result<(), RtpParametersError> {
    ext.encrypt.get_or_insert(false);

    for (key, value) in ext.parameters.iter() {
        // The worker stores integer values in 32 bit signed integers.
        if let RtpCodecParametersParametersValue::Number(number) = value {
            if i32::try_from(*number).is_err() {
                return Err(RtpParametersError::IntegerParameterOutOfRange {
                    key: key.clone(),
                    value: *number,
                });
            }
        }
    }

    Ok(())
}

/// Validates [`RtpEncodingParameters`]. It sets `dtx` to `false` if unset.
fn validate_and_normalize_rtp_encoding_parameters(encoding: &mut RtpEncodingParameters) {
    encoding.dtx.get_or_insert(false);
}

/// Validates [`RtcpParameters`]. It sets `reduced_size` to `true` if unset.
fn validate_and_normalize_rtcp_parameters(rtcp: &mut RtcpParameters) {
    rtcp.reduced_size.get_or_insert(true);
}
