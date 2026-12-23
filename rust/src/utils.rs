//! Utils.

#[cfg(test)]
mod tests;

use base64::prelude::*;
use mediasoup_types::{DataMessage, ScalabilityMode};
use once_cell::sync::Lazy;
use regex::Regex;
use std::borrow::Cow;

static SCALABILITY_MODE_REGEX: Lazy<Regex> =
    Lazy::new(|| Regex::new(r"^[LS]([1-9][0-9]?)T([1-9][0-9]?)(_KEY)?").unwrap());

/// Generates a random SSRC.
pub(crate) fn generate_ssrc() -> u32 {
    fastrand::u32(100_000_000..999_999_999)
}

/// Generates a random RTCP CNAME as RFC 7022 recommends: 96 random bits encoded in Base64 (16
/// characters).
pub(crate) fn generate_cname() -> String {
    let mut bytes = [0_u8; 12];

    getrandom::fill(&mut bytes).expect("Failed to generate random bytes");

    BASE64_STANDARD.encode(bytes)
}

/// Returns the SCTP PPID and the payload to send for the given message. If no PPID is given, the
/// WebRTC DataChannel one for the message is used.
pub(crate) fn data_message_ppid_and_payload<'a>(
    message: impl DataMessage<'a>,
    ppid: Option<u32>,
) -> (u32, Cow<'a, [u8]>) {
    let (payload, default_ppid) = message.into_payload_and_default_ppid();
    let ppid = ppid.unwrap_or(default_ppid);

    // Ensure we honor PPIDs.
    let payload = match ppid {
        56 => Cow::Borrowed(&b" "[..]),
        57 => Cow::Borrowed(&[0_u8][..]),
        _ => payload,
    };

    (ppid, payload)
}

/// Parse the given scalability mode (e.g. `L1T3`) into its number of spatial and temporal layers.
/// If not given or invalid, it returns one spatial and one temporal layer.
#[must_use]
pub fn parse_scalability_mode(scalability_mode: Option<&str>) -> ScalabilityMode {
    match SCALABILITY_MODE_REGEX.captures(scalability_mode.unwrap_or("")) {
        Some(captures) => ScalabilityMode {
            spatial_layers: captures[1].parse().unwrap(),
            temporal_layers: captures[2].parse().unwrap(),
            ksvc: captures.get(3).is_some(),
        },
        None => ScalabilityMode {
            spatial_layers: 1,
            temporal_layers: 1,
            ksvc: false,
        },
    }
}
