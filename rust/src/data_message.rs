//! Message sent and received by data producers and data consumers.

use std::borrow::Cow;

/// Message sent and received by data producers and data consumers.
#[derive(Debug, Clone)]
pub enum DataMessage<'a> {
    /// String.
    String(Cow<'a, [u8]>),
    /// Binary.
    Binary(Cow<'a, [u8]>),
    /// Empty string.
    EmptyString,
    /// Empty binary.
    EmptyBinary,
}

impl<'a> DataMessage<'a> {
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

    /// Create a message from its SCTP PPID and payload. It fails with the given PPID if it is not
    /// supported.
    pub fn new(ppid: u32, payload: Cow<'a, [u8]>) -> Result<Self, u32> {
        match ppid {
            51 => Ok(DataMessage::String(payload)),
            53 => Ok(DataMessage::Binary(payload)),
            56 => Ok(DataMessage::EmptyString),
            57 => Ok(DataMessage::EmptyBinary),
            ppid => Err(ppid),
        }
    }

    /// Convert into its SCTP PPID and payload.
    pub fn into_ppid_and_payload(self) -> (u32, Cow<'a, [u8]>) {
        match self {
            DataMessage::String(binary) => (51_u32, binary),
            DataMessage::Binary(binary) => (53_u32, binary),
            DataMessage::EmptyString => (56_u32, Cow::from(vec![0_u8])),
            DataMessage::EmptyBinary => (57_u32, Cow::from(vec![0_u8])),
        }
    }

    /// Convert into an owned message.
    pub fn into_owned(self) -> OwnedDataMessage {
        match self {
            DataMessage::String(binary) => OwnedDataMessage::String(binary.into_owned()),
            DataMessage::Binary(binary) => OwnedDataMessage::Binary(binary.into_owned()),
            DataMessage::EmptyString => OwnedDataMessage::EmptyString,
            DataMessage::EmptyBinary => OwnedDataMessage::EmptyBinary,
        }
    }
}

/// Same as [`DataMessage`], but owning its data.
#[derive(Debug, Clone)]
pub enum OwnedDataMessage {
    /// String.
    String(Vec<u8>),
    /// Binary.
    Binary(Vec<u8>),
    /// Empty string.
    EmptyString,
    /// Empty binary.
    EmptyBinary,
}
