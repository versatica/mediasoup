# Changelog

### NEXT

### 1.0.0

- `SctpParameters`: Remove deprecated `os`, `mis` and `max_message_size` fields ([PR #2102](https://github.com/versatica/mediasoup/pull/2102)).
- `ListenInfo`: Add `tcp_validation_timeout_ms` field ([PR #2113](https://github.com/versatica/mediasoup/pull/2113)).
- **Breaking change:** Huge types refactor ([PR #2120](https://github.com/versatica/mediasoup/pull/2120)).
  - Move every public type of the `mediasoup` crate to `mediasoup-types`, exported from its root as in Node `types.ts` and re-exported as `mediasoup::types`.
  - Add W3C-like stats types returned by the `get_stats()` methods.
  - Add every type taken or returned by the public mediasoup API (options, dumps, events, errors and protocol parameters).
  - Remove `rtcp_mux` from `PlainTransportOptions`. RTCP goes in its own port if and only if `rtcp_listen_info` is given.
  - SCTP/DataChannel: Replace the `WebRtcMessage` and `OwnedWebRtcMessage` enums with the `DataMessage` trait, implemented by `&str`, `String`, `&[u8]` and `Vec<u8>`.

### 0.10.0

- New built-in BWE related types ([task #1895](https://github.com/versatica/mediasoup/issues/1895)).

### 0.9.0

- Make `size` and `payload_size` in `RtpPacketTraceInfo` `u32` ([PR #2001](https://github.com/versatica/mediasoup/pull/2001)).

### 0.8.0

- Remove `RtpHeaderExtensionUri::Unsupported` variant ([PR #1980](https://github.com/versatica/mediasoup/pull/1980)).

### 0.7.0

- SCTP: Add `sctpZeroChecksum` option to enable SCTP Zero Checksum (RFC 9653) ([PR #1977](https://github.com/versatica/mediasoup/pull/1977)).

### 0.6.0

- Remove support for the "urn:ietf:params:rtp-hdrext:toffset" RTP extension (PR #1942).
- Fix `ScalabilityMode::ksvc()` returning `false` for `L2T1_KEY`.

### 0.5.0

- Worker: Use `int64_t` for bitrate everywhere (PR #1919).

### 0.4.0

- New built-in SCTP stack (PR #1806):
  - Remove `NumSctpStreams` type.
  - Add `SctpNegotiatedCapabilities` type.

### 0.3.0

- `RtpHeaderExtensionUri`: Add `SsrcAudioLevel`, `AbsSendTime`, `TransportWideCcDraft01`, `DependencyDescriptor`, `AbsCaptureTime`, `PlayoutDelay` and `MediasoupPacketId` variants. Rename `AudioLevel` to `SsrcAudioLevel` (PR #1631).
- `RtpParameters`: Add optional `msid` field (WebRTC MediaStream Identification, RFC 8830) (PR #1634).

### 0.2.1

- Initial release as a standalone crate extracted from `mediasoup` (PR #1572).
