//! DataMessage types.

use std::borrow::Cow;

// PPID values defined for WebRTC DataChannel messages (RFC 8831). The IANA 'SCTP Payload Protocol
// Identifiers' registry defines other PPID values for other SCTP usages.
//
// +------------------------------------+-----------+
// | Value                              | SCTP PPID |
// +------------------------------------+-----------+
// | WebRTC String                      | 51        |
// | WebRTC Binary Partial (Deprecated) | 52        |
// | WebRTC Binary                      | 53        |
// | WebRTC String Partial (Deprecated) | 54        |
// | WebRTC String Empty                | 56        |
// | WebRTC Binary Empty                | 57        |
// +------------------------------------+-----------+

/// Message sent by data producers and data consumers: a string (`&str` or `String`) or a binary
/// (`&[u8]` or `Vec<u8>`).
pub trait DataMessage<'a> {
    /// Converts into its payload and the WebRTC DataChannel SCTP PPID for it, used when no PPID is
    /// given.
    fn into_payload_and_default_ppid(self) -> (Cow<'a, [u8]>, u32);
}

impl<'a> DataMessage<'a> for &'a str {
    fn into_payload_and_default_ppid(self) -> (Cow<'a, [u8]>, u32) {
        let ppid = if self.is_empty() { 56 } else { 51 };

        (Cow::Borrowed(self.as_bytes()), ppid)
    }
}

impl<'a> DataMessage<'a> for String {
    fn into_payload_and_default_ppid(self) -> (Cow<'a, [u8]>, u32) {
        let ppid = if self.is_empty() { 56 } else { 51 };

        (Cow::Owned(self.into_bytes()), ppid)
    }
}

impl<'a> DataMessage<'a> for &'a [u8] {
    fn into_payload_and_default_ppid(self) -> (Cow<'a, [u8]>, u32) {
        let ppid = if self.is_empty() { 57 } else { 53 };

        (Cow::Borrowed(self), ppid)
    }
}

impl<'a> DataMessage<'a> for Vec<u8> {
    fn into_payload_and_default_ppid(self) -> (Cow<'a, [u8]>, u32) {
        let ppid = if self.is_empty() { 57 } else { 53 };

        (Cow::Owned(self), ppid)
    }
}
