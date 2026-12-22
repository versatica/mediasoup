//! DTLS types.

use serde::{Deserialize, Serialize};

/// DTLS state.
#[derive(Debug, Copy, Clone, Ord, PartialOrd, Eq, PartialEq, Hash, Deserialize, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum DtlsState {
    /// New.
    New,
    /// Connecting.
    Connecting,
    /// Connected.
    Connected,
    /// Failed.
    Failed,
    /// Closed.
    Closed,
}

/// DTLS role.
#[derive(Debug, Copy, Clone, Ord, PartialOrd, Eq, PartialEq, Hash, Deserialize, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum DtlsRole {
    /// Auto.
    Auto,
    /// Client.
    Client,
    /// Server.
    Server,
}

/// The hash function algorithm (as defined in the "Hash function Textual Names" registry
/// initially specified in RFC 4572 Section 8).
#[derive(Debug, Copy, Clone, Ord, PartialOrd, Eq, PartialEq, Hash, Deserialize, Serialize)]
pub enum DtlsFingerprintAlgorithm {
    /// sha-1.
    #[serde(rename = "sha-1")]
    Sha1,
    /// sha-224.
    #[serde(rename = "sha-224")]
    Sha224,
    /// sha-256.
    #[serde(rename = "sha-256")]
    Sha256,
    /// sha-384.
    #[serde(rename = "sha-384")]
    Sha384,
    /// sha-512.
    #[serde(rename = "sha-512")]
    Sha512,
}

/// The hash function algorithm and its corresponding certificate fingerprint value (in lowercase
/// hex string as expressed utilizing the syntax of "fingerprint" in RFC 4572 Section 5).
#[derive(Debug, Clone, Ord, PartialOrd, Eq, PartialEq, Hash, Deserialize, Serialize)]
pub struct DtlsFingerprint {
    /// Algorithm.
    pub algorithm: DtlsFingerprintAlgorithm,
    /// Value.
    pub value: String,
}

/// DTLS parameters.
#[derive(Debug, Clone, Ord, PartialOrd, Eq, PartialEq, Hash, Deserialize, Serialize)]
pub struct DtlsParameters {
    /// Role.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub role: Option<DtlsRole>,
    /// Fingerprints.
    pub fingerprints: Vec<DtlsFingerprint>,
}
