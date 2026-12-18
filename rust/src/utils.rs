//! Utils.

#[cfg(test)]
mod tests;

use mediasoup_types::rtp_types::ScalabilityMode;
use once_cell::sync::Lazy;
use regex::Regex;

static SCALABILITY_MODE_REGEX: Lazy<Regex> =
    Lazy::new(|| Regex::new(r"^[LS]([1-9]\d{0,1})T([1-9]\d{0,1})(_KEY)?").unwrap());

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
