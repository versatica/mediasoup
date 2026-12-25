use super::*;
use mediasoup_types::{RtpHeaderExtension, RtpHeaderExtensionDirection};

#[test]
fn generate_router_rtp_capabilities_succeeds() {
    let media_codecs = vec![
        RouterRtpCodecCapability::Audio {
            mime_type: MimeTypeAudio::Opus,
            preferred_payload_type: None,
            clock_rate: NonZeroU32::new(48000).unwrap(),
            channels: NonZeroU8::new(2).unwrap(),
            parameters: RtpCodecParametersParameters::from([
                ("useinbandfec", 1_u32.into()),
                ("foo", "bar".into()),
            ]),
            rtcp_feedback: vec![],
        },
        RouterRtpCodecCapability::Video {
            mime_type: MimeTypeVideo::Vp8,
            // Let's force it.
            preferred_payload_type: Some(125),
            clock_rate: NonZeroU32::new(90000).unwrap(),
            parameters: RtpCodecParametersParameters::default(),
            rtcp_feedback: vec![],
        },
        RouterRtpCodecCapability::Video {
            mime_type: MimeTypeVideo::H264,
            preferred_payload_type: None,
            clock_rate: NonZeroU32::new(90000).unwrap(),
            parameters: RtpCodecParametersParameters::from([
                ("level-asymmetry-allowed", 1_u32.into()),
                ("profile-level-id", "42e01f".into()),
                ("foo", "bar".into()),
            ]),
            // Will be ignored.
            rtcp_feedback: vec![],
        },
    ];

    let rtp_capabilities = generate_router_rtp_capabilities(media_codecs)
        .expect("Failed to generate router RTP capabilities");

    assert_eq!(
        rtp_capabilities.codecs,
        vec![
            RtpCodecCapability::Audio {
                mime_type: MimeTypeAudio::Opus,
                // 100 is the first available dynamic PT.
                preferred_payload_type: 100,
                clock_rate: NonZeroU32::new(48000).unwrap(),
                channels: NonZeroU8::new(2).unwrap(),
                parameters: RtpCodecParametersParameters::from([
                    ("useinbandfec", 1_u32.into()),
                    ("foo", "bar".into()),
                ]),
                rtcp_feedback: vec![RtcpFeedback::Nack, RtcpFeedback::TransportCc],
            },
            RtpCodecCapability::Video {
                mime_type: MimeTypeVideo::Vp8,
                preferred_payload_type: 125,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::default(),
                rtcp_feedback: vec![
                    RtcpFeedback::Nack,
                    RtcpFeedback::NackPli,
                    RtcpFeedback::CcmFir,
                    RtcpFeedback::GoogRemb,
                    RtcpFeedback::TransportCc,
                ],
            },
            RtpCodecCapability::Video {
                mime_type: MimeTypeVideo::Rtx,
                // 101 is the second available dynamic PT.
                preferred_payload_type: 101,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::from([("apt", 125_u32.into())]),
                rtcp_feedback: vec![],
            },
            RtpCodecCapability::Video {
                mime_type: MimeTypeVideo::H264,
                // 102 is the third available dynamic PT.
                preferred_payload_type: 102,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                // Since packetization-mode param was not included in the H264 codec and it's
                // default value is 0, it's not added by ortc file.
                parameters: RtpCodecParametersParameters::from([
                    ("level-asymmetry-allowed", 1_u32.into()),
                    ("profile-level-id", "42e01f".into()),
                    ("foo", "bar".into()),
                ]),
                rtcp_feedback: vec![
                    RtcpFeedback::Nack,
                    RtcpFeedback::NackPli,
                    RtcpFeedback::CcmFir,
                    RtcpFeedback::GoogRemb,
                    RtcpFeedback::TransportCc,
                ],
            },
            RtpCodecCapability::Video {
                mime_type: MimeTypeVideo::Rtx,
                preferred_payload_type: 103,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::from([("apt", 102_u32.into())]),
                rtcp_feedback: vec![],
            },
        ]
    );
}

#[test]
fn generate_router_rtp_capabilities_with_unsupported_codecs_fails() {
    let media_codecs = vec![RouterRtpCodecCapability::Audio {
        mime_type: MimeTypeAudio::Opus,
        preferred_payload_type: None,
        clock_rate: NonZeroU32::new(48000).unwrap(),
        channels: NonZeroU8::new(1).unwrap(),
        parameters: RtpCodecParametersParameters::default(),
        rtcp_feedback: vec![],
    }];

    assert!(matches!(
        generate_router_rtp_capabilities(media_codecs),
        Err(RtpCapabilitiesError::UnsupportedCodec { .. })
    ));
}

#[test]
fn generate_router_rtp_capabilities_with_too_many_codecs_fails() {
    let media_codecs = (0..100)
        .map(|_| RouterRtpCodecCapability::Audio {
            mime_type: MimeTypeAudio::Opus,
            preferred_payload_type: None,
            clock_rate: NonZeroU32::new(48000).unwrap(),
            channels: NonZeroU8::new(2).unwrap(),
            parameters: RtpCodecParametersParameters::default(),
            rtcp_feedback: vec![],
        })
        .collect::<Vec<_>>();

    assert!(matches!(
        generate_router_rtp_capabilities(media_codecs),
        Err(RtpCapabilitiesError::CannotAllocate)
    ));
}

#[test]
fn get_producer_rtp_parameters_mapping_get_consumable_rtp_parameters_get_consumer_rtp_parameters_and_get_pipe_consumer_rtp_parameters_succeed(
) {
    let media_codecs = vec![
        RouterRtpCodecCapability::Audio {
            mime_type: MimeTypeAudio::Opus,
            preferred_payload_type: None,
            clock_rate: NonZeroU32::new(48000).unwrap(),
            channels: NonZeroU8::new(2).unwrap(),
            parameters: RtpCodecParametersParameters::default(),
            rtcp_feedback: vec![],
        },
        RouterRtpCodecCapability::Video {
            mime_type: MimeTypeVideo::H264,
            preferred_payload_type: None,
            clock_rate: NonZeroU32::new(90000).unwrap(),
            parameters: RtpCodecParametersParameters::from([
                ("level-asymmetry-allowed", 1_u32.into()),
                ("packetization-mode", 1_u32.into()),
                ("profile-level-id", "4d0032".into()),
                ("bar", "lalala".into()),
            ]),
            rtcp_feedback: vec![],
        },
    ];

    let router_rtp_capabilities = generate_router_rtp_capabilities(media_codecs)
        .expect("Failed to generate router RTP capabilities");

    let mut rtp_parameters = RtpParameters {
        mid: None,
        codecs: vec![
            RtpCodecParameters::Video {
                mime_type: MimeTypeVideo::H264,
                payload_type: 111,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::from([
                    ("foo", 1234_u32.into()),
                    ("packetization-mode", 1_u32.into()),
                    ("profile-level-id", "4d0032".into()),
                ]),
                rtcp_feedback: vec![
                    RtcpFeedback::Nack,
                    RtcpFeedback::NackPli,
                    RtcpFeedback::GoogRemb,
                ],
            },
            RtpCodecParameters::Video {
                mime_type: MimeTypeVideo::Rtx,
                payload_type: 112,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::from([("apt", 111_u32.into())]),
                rtcp_feedback: vec![],
            },
        ],
        header_extensions: vec![
            RtpHeaderExtensionParameters {
                uri: RtpHeaderExtensionUri::Mid,
                id: 1,
                encrypt: None,
                parameters: RtpCodecParametersParameters::default(),
            },
            RtpHeaderExtensionParameters {
                uri: RtpHeaderExtensionUri::VideoOrientation,
                id: 2,
                encrypt: None,
                parameters: RtpCodecParametersParameters::default(),
            },
        ],
        encodings: vec![
            RtpEncodingParameters {
                ssrc: Some(11111111),
                rtx: Some(RtpEncodingParametersRtx { ssrc: 11111112 }),
                max_bitrate: Some(111111),
                scalability_mode: Some("L1T3".to_string()),
                ..RtpEncodingParameters::default()
            },
            RtpEncodingParameters {
                ssrc: Some(21111111),
                rtx: Some(RtpEncodingParametersRtx { ssrc: 21111112 }),
                max_bitrate: Some(222222),
                scalability_mode: Some("L1T3".to_string()),
                ..RtpEncodingParameters::default()
            },
            RtpEncodingParameters {
                rid: Some("high".to_string()),
                max_bitrate: Some(333333),
                scalability_mode: Some("L1T3".to_string()),
                ..RtpEncodingParameters::default()
            },
        ],
        rtcp: RtcpParameters {
            cname: Some("qwerty1234".to_string()),
            ..RtcpParameters::default()
        },
        msid: None,
    };

    let rtp_mapping =
        get_producer_rtp_parameters_mapping(&mut rtp_parameters, &router_rtp_capabilities)
            .expect("Failed to get producer RTP parameters mapping");

    assert_eq!(
        rtp_mapping.codecs,
        vec![
            RtpCodecsEncodingsMappingCodec {
                payload_type: 111,
                mapped_payload_type: 101,
            },
            RtpCodecsEncodingsMappingCodec {
                payload_type: 112,
                mapped_payload_type: 102,
            },
        ]
    );

    assert_eq!(rtp_mapping.encodings.len(), 3);
    assert_eq!(rtp_mapping.encodings[0].ssrc, Some(11111111));
    assert_eq!(rtp_mapping.encodings[0].rid, None);
    assert_eq!(rtp_mapping.encodings[1].ssrc, Some(21111111));
    assert_eq!(rtp_mapping.encodings[1].rid, None);
    assert_eq!(rtp_mapping.encodings[2].ssrc, None);
    assert_eq!(rtp_mapping.encodings[2].rid, Some("high".to_string()));

    let consumable_rtp_parameters = get_consumable_rtp_parameters(
        MediaKind::Video,
        &rtp_parameters,
        &router_rtp_capabilities,
        &rtp_mapping,
    );

    assert_eq!(
        consumable_rtp_parameters.codecs[0].mime_type(),
        MimeType::Video(MimeTypeVideo::H264)
    );
    assert_eq!(consumable_rtp_parameters.codecs[0].payload_type(), 101);
    assert_eq!(
        consumable_rtp_parameters.codecs[0].clock_rate(),
        NonZeroU32::new(90000).unwrap()
    );
    assert_eq!(
        consumable_rtp_parameters.codecs[0].parameters(),
        &RtpCodecParametersParameters::from([
            ("foo", 1234_u32.into()),
            ("packetization-mode", 1_u32.into()),
            ("profile-level-id", "4d0032".into()),
        ])
    );

    assert_eq!(
        consumable_rtp_parameters.codecs[1].mime_type(),
        MimeType::Video(MimeTypeVideo::Rtx)
    );
    assert_eq!(consumable_rtp_parameters.codecs[1].payload_type(), 102);
    assert_eq!(
        consumable_rtp_parameters.codecs[1].clock_rate(),
        NonZeroU32::new(90000).unwrap()
    );
    assert_eq!(
        consumable_rtp_parameters.codecs[1].parameters(),
        &RtpCodecParametersParameters::from([("apt", 101_u32.into())])
    );

    assert_eq!(
        consumable_rtp_parameters.encodings,
        vec![
            RtpEncodingParameters {
                ssrc: Some(rtp_mapping.encodings[0].mapped_ssrc),
                max_bitrate: Some(111111),
                scalability_mode: Some("L1T3".to_string()),
                ..RtpEncodingParameters::default()
            },
            RtpEncodingParameters {
                ssrc: Some(rtp_mapping.encodings[1].mapped_ssrc),
                max_bitrate: Some(222222),
                scalability_mode: Some("L1T3".to_string()),
                ..RtpEncodingParameters::default()
            },
            RtpEncodingParameters {
                ssrc: Some(rtp_mapping.encodings[2].mapped_ssrc),
                max_bitrate: Some(333333),
                scalability_mode: Some("L1T3".to_string()),
                ..RtpEncodingParameters::default()
            },
        ]
    );

    assert_eq!(
        consumable_rtp_parameters.rtcp,
        RtcpParameters {
            cname: rtp_parameters.rtcp.cname.clone(),
            reduced_size: Some(true),
        }
    );

    let header_extension =
        |kind: MediaKind, uri: RtpHeaderExtensionUri, preferred_id: u8| RtpHeaderExtension {
            kind,
            uri,
            preferred_id,
            preferred_encrypt: false,
            direction: RtpHeaderExtensionDirection::SendRecv,
        };

    let remote_rtp_capabilities = RtpCapabilities {
        codecs: vec![
            RtpCodecCapability::Audio {
                mime_type: MimeTypeAudio::Opus,
                preferred_payload_type: 100,
                clock_rate: NonZeroU32::new(48000).unwrap(),
                channels: NonZeroU8::new(2).unwrap(),
                parameters: RtpCodecParametersParameters::default(),
                rtcp_feedback: vec![],
            },
            RtpCodecCapability::Video {
                mime_type: MimeTypeVideo::H264,
                preferred_payload_type: 101,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::from([
                    ("packetization-mode", 1_u32.into()),
                    ("profile-level-id", "4d0032".into()),
                    ("baz", "LOLOLO".into()),
                ]),
                rtcp_feedback: vec![
                    RtcpFeedback::Nack,
                    RtcpFeedback::NackPli,
                    RtcpFeedback::Unsupported,
                ],
            },
            RtpCodecCapability::Video {
                mime_type: MimeTypeVideo::Rtx,
                preferred_payload_type: 102,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::from([("apt", 101_u32.into())]),
                rtcp_feedback: vec![],
            },
        ],
        header_extensions: vec![
            header_extension(MediaKind::Audio, RtpHeaderExtensionUri::Mid, 1),
            header_extension(MediaKind::Video, RtpHeaderExtensionUri::Mid, 1),
            header_extension(MediaKind::Video, RtpHeaderExtensionUri::RtpStreamId, 2),
            header_extension(MediaKind::Audio, RtpHeaderExtensionUri::SsrcAudioLevel, 6),
            header_extension(MediaKind::Video, RtpHeaderExtensionUri::VideoOrientation, 8),
        ],
    };

    let (consumer_rtp_parameters, mapping) = get_consumer_rtp_parameters(
        &consumable_rtp_parameters,
        RemoteRtpSource::Capabilities(&remote_rtp_capabilities),
        /* pipe */ false,
        /* enable_mid */ true,
        /* enable_rtx */ true,
        /* enable_bwe */ true,
    )
    .expect("Failed to get consumer RTP parameters");
    assert!(mapping.is_none());

    assert_eq!(
        consumer_rtp_parameters.codecs,
        vec![
            RtpCodecParameters::Video {
                mime_type: MimeTypeVideo::H264,
                payload_type: 101,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::from([
                    ("foo", 1234_u32.into()),
                    ("packetization-mode", 1_u32.into()),
                    ("profile-level-id", "4d0032".into()),
                ]),
                rtcp_feedback: vec![
                    RtcpFeedback::Nack,
                    RtcpFeedback::NackPli,
                    RtcpFeedback::Unsupported,
                ],
            },
            RtpCodecParameters::Video {
                mime_type: MimeTypeVideo::Rtx,
                payload_type: 102,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::from([("apt", 101_u32.into())]),
                rtcp_feedback: vec![],
            },
        ]
    );

    assert_eq!(consumer_rtp_parameters.encodings.len(), 1);
    assert!(consumer_rtp_parameters.encodings[0].ssrc.is_some());
    assert!(consumer_rtp_parameters.encodings[0].rtx.is_some());
    assert_eq!(
        consumer_rtp_parameters.encodings[0].scalability_mode,
        Some("L3T3".to_string())
    );
    assert_eq!(
        consumer_rtp_parameters.encodings[0].max_bitrate,
        Some(333333)
    );

    assert_eq!(
        consumer_rtp_parameters.header_extensions,
        vec![
            RtpHeaderExtensionParameters {
                uri: RtpHeaderExtensionUri::Mid,
                id: 1,
                encrypt: Some(false),
                parameters: RtpCodecParametersParameters::default(),
            },
            RtpHeaderExtensionParameters {
                uri: RtpHeaderExtensionUri::VideoOrientation,
                id: 8,
                encrypt: Some(false),
                parameters: RtpCodecParametersParameters::default(),
            },
        ]
    );

    assert_eq!(
        consumer_rtp_parameters.rtcp,
        RtcpParameters {
            cname: rtp_parameters.rtcp.cname.clone(),
            reduced_size: Some(true),
        }
    );

    let pipe_consumer_rtp_parameters =
        get_pipe_consumer_rtp_parameters(&consumable_rtp_parameters, /* enable_rtx */ false);

    assert_eq!(
        pipe_consumer_rtp_parameters.codecs,
        vec![RtpCodecParameters::Video {
            mime_type: MimeTypeVideo::H264,
            payload_type: 101,
            clock_rate: NonZeroU32::new(90000).unwrap(),
            parameters: RtpCodecParametersParameters::from([
                ("foo", 1234_u32.into()),
                ("packetization-mode", 1_u32.into()),
                ("profile-level-id", "4d0032".into()),
            ]),
            rtcp_feedback: vec![RtcpFeedback::NackPli, RtcpFeedback::CcmFir],
        }]
    );

    assert_eq!(pipe_consumer_rtp_parameters.encodings.len(), 3);

    for encoding in &pipe_consumer_rtp_parameters.encodings {
        assert!(encoding.ssrc.is_some());
        assert!(encoding.rtx.is_none());
        assert!(encoding.max_bitrate.is_some());
        assert_eq!(encoding.scalability_mode, Some("L1T3".to_string()));
    }

    // The Dependency-Descriptor header extension is not added since this Producer did not
    // negotiate it, so there is none to forward.
    assert_eq!(
        pipe_consumer_rtp_parameters.header_extensions,
        vec![
            RtpHeaderExtensionParameters {
                uri: RtpHeaderExtensionUri::VideoOrientation,
                id: 8,
                encrypt: Some(false),
                parameters: RtpCodecParametersParameters::default(),
            },
            RtpHeaderExtensionParameters {
                uri: RtpHeaderExtensionUri::PlayoutDelay,
                id: 10,
                encrypt: Some(false),
                parameters: RtpCodecParametersParameters::default(),
            },
            RtpHeaderExtensionParameters {
                uri: RtpHeaderExtensionUri::MediasoupPacketId,
                id: 11,
                encrypt: Some(false),
                parameters: RtpCodecParametersParameters::default(),
            },
        ]
    );

    assert_eq!(
        pipe_consumer_rtp_parameters.rtcp,
        RtcpParameters {
            cname: rtp_parameters.rtcp.cname.clone(),
            reduced_size: Some(true),
        }
    );
}

#[test]
fn get_producer_rtp_parameters_mapping_writes_the_selected_h264_profile_level_id_into_the_producer_codec(
) {
    let media_codecs = vec![RouterRtpCodecCapability::Video {
        mime_type: MimeTypeVideo::H264,
        preferred_payload_type: None,
        clock_rate: NonZeroU32::new(90000).unwrap(),
        parameters: RtpCodecParametersParameters::from([
            ("level-asymmetry-allowed", 1_u32.into()),
            ("packetization-mode", 1_u32.into()),
            // Constrained Baseline, level 3.1.
            ("profile-level-id", "42e01f".into()),
        ]),
        rtcp_feedback: vec![],
    }];

    let router_rtp_capabilities = generate_router_rtp_capabilities(media_codecs)
        .expect("Failed to generate router RTP capabilities");

    let mut rtp_parameters = RtpParameters {
        mid: None,
        codecs: vec![RtpCodecParameters::Video {
            mime_type: MimeTypeVideo::H264,
            payload_type: 111,
            clock_rate: NonZeroU32::new(90000).unwrap(),
            parameters: RtpCodecParametersParameters::from([
                ("packetization-mode", 1_u32.into()),
                // Constrained Baseline, level 5.2.
                ("profile-level-id", "42e034".into()),
            ]),
            rtcp_feedback: vec![],
        }],
        header_extensions: vec![],
        encodings: vec![RtpEncodingParameters {
            ssrc: Some(11111111),
            ..RtpEncodingParameters::default()
        }],
        rtcp: RtcpParameters {
            cname: Some("qwerty1234".to_string()),
            ..RtcpParameters::default()
        },
        msid: None,
    };

    let rtp_mapping =
        get_producer_rtp_parameters_mapping(&mut rtp_parameters, &router_rtp_capabilities)
            .expect("Failed to get producer RTP parameters mapping");

    // Level asymmetry is not allowed by both codecs, so the lower level is selected.
    assert_eq!(
        rtp_parameters.codecs[0].parameters(),
        &RtpCodecParametersParameters::from([
            ("packetization-mode", 1_u32.into()),
            ("profile-level-id", "42e01f".into()),
        ])
    );

    let consumable_rtp_parameters = get_consumable_rtp_parameters(
        MediaKind::Video,
        &rtp_parameters,
        &router_rtp_capabilities,
        &rtp_mapping,
    );

    assert_eq!(
        consumable_rtp_parameters.codecs[0].parameters(),
        &RtpCodecParametersParameters::from([
            ("packetization-mode", 1_u32.into()),
            ("profile-level-id", "42e01f".into()),
        ])
    );
}

#[test]
fn get_producer_rtp_parameters_mapping_with_incompatible_params_fails() {
    let media_codecs = vec![
        RouterRtpCodecCapability::Audio {
            mime_type: MimeTypeAudio::Opus,
            preferred_payload_type: None,
            clock_rate: NonZeroU32::new(48000).unwrap(),
            channels: NonZeroU8::new(2).unwrap(),
            parameters: RtpCodecParametersParameters::default(),
            rtcp_feedback: vec![],
        },
        RouterRtpCodecCapability::Video {
            mime_type: MimeTypeVideo::H264,
            preferred_payload_type: None,
            clock_rate: NonZeroU32::new(90000).unwrap(),
            parameters: RtpCodecParametersParameters::from([
                ("packetization-mode", 1_u32.into()),
                ("profile-level-id", "640032".into()),
            ]),
            rtcp_feedback: vec![],
        },
    ];

    let router_rtp_capabilities = generate_router_rtp_capabilities(media_codecs)
        .expect("Failed to generate router RTP capabilities");

    let mut rtp_parameters = RtpParameters {
        mid: None,
        codecs: vec![RtpCodecParameters::Video {
            mime_type: MimeTypeVideo::Vp8,
            payload_type: 120,
            clock_rate: NonZeroU32::new(90000).unwrap(),
            parameters: RtpCodecParametersParameters::default(),
            rtcp_feedback: vec![RtcpFeedback::Nack, RtcpFeedback::Unsupported],
        }],
        header_extensions: vec![],
        encodings: vec![RtpEncodingParameters {
            ssrc: Some(11111111),
            ..RtpEncodingParameters::default()
        }],
        rtcp: RtcpParameters {
            cname: Some("qwerty1234".to_string()),
            ..RtcpParameters::default()
        },
        msid: None,
    };

    assert!(matches!(
        get_producer_rtp_parameters_mapping(&mut rtp_parameters, &router_rtp_capabilities),
        Err(RtpParametersMappingError::UnsupportedCodec { .. })
    ));
}

#[test]
fn get_producer_rtp_parameters_mapping_with_rtx_apt_pointing_to_a_non_media_codec_fails() {
    let media_codecs = vec![RouterRtpCodecCapability::Video {
        mime_type: MimeTypeVideo::Vp8,
        preferred_payload_type: None,
        clock_rate: NonZeroU32::new(90000).unwrap(),
        parameters: RtpCodecParametersParameters::default(),
        rtcp_feedback: vec![],
    }];

    let router_rtp_capabilities = generate_router_rtp_capabilities(media_codecs)
        .expect("Failed to generate router RTP capabilities");

    // The apt parameter of the RTX codec is its own payload type, which is not a media codec.
    let mut rtp_parameters = RtpParameters {
        mid: None,
        codecs: vec![
            RtpCodecParameters::Video {
                mime_type: MimeTypeVideo::Vp8,
                payload_type: 111,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::default(),
                rtcp_feedback: vec![],
            },
            RtpCodecParameters::Video {
                mime_type: MimeTypeVideo::Rtx,
                payload_type: 112,
                clock_rate: NonZeroU32::new(90000).unwrap(),
                parameters: RtpCodecParametersParameters::from([("apt", 112_u32.into())]),
                rtcp_feedback: vec![],
            },
        ],
        header_extensions: vec![],
        encodings: vec![RtpEncodingParameters {
            ssrc: Some(11111111),
            ..RtpEncodingParameters::default()
        }],
        rtcp: RtcpParameters {
            cname: Some("qwerty1234".to_string()),
            ..RtcpParameters::default()
        },
        msid: None,
    };

    assert!(matches!(
        get_producer_rtp_parameters_mapping(&mut rtp_parameters, &router_rtp_capabilities),
        Err(RtpParametersMappingError::MissingMediaCodecForRtx { payload_type: 112 })
    ));
}

#[test]
fn consumer_rtx_mapping_follows_media_payload_types() {
    let codec = |mime_type, payload_type, apt: Option<u32>| RtpCodecParameters::Video {
        mime_type,
        payload_type,
        clock_rate: NonZeroU32::new(90000).unwrap(),
        parameters: apt.map_or_else(Default::default, |pt| {
            RtpCodecParametersParameters::from([("apt", pt.into())])
        }),
        rtcp_feedback: vec![],
    };
    let producer = RtpParameters {
        codecs: vec![
            codec(MimeTypeVideo::Vp8, 100, None),
            codec(MimeTypeVideo::Rtx, 101, Some(100)),
            codec(MimeTypeVideo::Vp9, 102, None),
            codec(MimeTypeVideo::Rtx, 103, Some(102)),
        ],
        ..Default::default()
    };
    let consumer = RtpParameters {
        codecs: vec![
            codec(MimeTypeVideo::Vp9, 110, None),
            codec(MimeTypeVideo::Rtx, 111, Some(110)),
            codec(MimeTypeVideo::Vp8, 112, None),
            codec(MimeTypeVideo::Rtx, 113, Some(112)),
        ],
        ..Default::default()
    };

    let (params, mapping) = get_consumer_rtp_parameters(
        &producer,
        RemoteRtpSource::Parameters(&consumer),
        false,
        true,
        true,
        false,
    )
    .unwrap();
    assert_eq!(params.codecs, consumer.codecs);
    let pairs: Vec<_> = mapping
        .unwrap()
        .codecs
        .into_iter()
        .map(|codec| (codec.producer_payload_type, codec.consumer_payload_type))
        .collect();
    assert_eq!(pairs, [(102, 110), (103, 111), (100, 112), (101, 113)]);
}

#[test]
fn validate_rtp_parameters_and_validate_rtp_capabilities_with_an_integer_parameter_that_does_not_fit_in_32_bits_fail(
) {
    let create_rtp_parameters = |codec_value: i64, ext_value: i64| RtpParameters {
        mid: None,
        codecs: vec![RtpCodecParameters::Video {
            mime_type: MimeTypeVideo::Vp8,
            payload_type: 101,
            clock_rate: NonZeroU32::new(90000).unwrap(),
            parameters: RtpCodecParametersParameters::from([(
                "foo",
                RtpCodecParametersParametersValue::Number(codec_value),
            )]),
            rtcp_feedback: vec![],
        }],
        header_extensions: vec![RtpHeaderExtensionParameters {
            uri: RtpHeaderExtensionUri::Mid,
            id: 1,
            encrypt: None,
            parameters: RtpCodecParametersParameters::from([(
                "bar",
                RtpCodecParametersParametersValue::Number(ext_value),
            )]),
        }],
        encodings: vec![RtpEncodingParameters {
            ssrc: Some(11111111),
            ..RtpEncodingParameters::default()
        }],
        rtcp: RtcpParameters {
            cname: Some("qwerty1234".to_string()),
            ..RtcpParameters::default()
        },
        msid: None,
    };

    let create_rtp_capabilities = |codec_value: i64| RtpCapabilities {
        codecs: vec![RtpCodecCapability::Video {
            mime_type: MimeTypeVideo::Vp8,
            preferred_payload_type: 101,
            clock_rate: NonZeroU32::new(90000).unwrap(),
            parameters: RtpCodecParametersParameters::from([(
                "foo",
                RtpCodecParametersParametersValue::Number(codec_value),
            )]),
            rtcp_feedback: vec![],
        }],
        header_extensions: vec![],
    };

    // The highest and the lowest values that fit in 32 bits are valid.
    assert!(
        validate_and_normalize_rtp_parameters(&mut create_rtp_parameters(
            i64::from(i32::MAX),
            i64::from(i32::MIN)
        ))
        .is_ok()
    );

    assert!(validate_rtp_capabilities(&create_rtp_capabilities(i64::from(i32::MAX))).is_ok());

    // In a codec parameter.
    assert!(matches!(
        validate_and_normalize_rtp_parameters(&mut create_rtp_parameters(
            i64::from(i32::MAX) + 1,
            0
        )),
        Err(RtpParametersError::IntegerParameterOutOfRange { .. })
    ));

    // In a header extension parameter.
    assert!(matches!(
        validate_and_normalize_rtp_parameters(&mut create_rtp_parameters(
            0,
            i64::from(i32::MIN) - 1
        )),
        Err(RtpParametersError::IntegerParameterOutOfRange { .. })
    ));

    // In a codec capability parameter.
    assert!(matches!(
        validate_rtp_capabilities(&create_rtp_capabilities(i64::from(i32::MAX) + 1)),
        Err(RtpCapabilitiesError::IntegerParameterOutOfRange { .. })
    ));
}
