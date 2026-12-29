# Changelog

### NEXT

- Reuse the FlatBuffers builder of each thread when sending messages to the worker, to avoid needless allocations and copies ([PR #XXXX](https://github.com/versatica/mediasoup/pull/XXXX)).
- Reuse the FlatBuffers builder of each thread when sending messages to the worker, to avoid needless allocations and copies ([PR #2124](https://github.com/versatica/mediasoup/pull/2124)).
- `DirectProducer::send()` and `DirectTransport::send_rtcp()`: Accept borrowed packets ([PR #2124](https://github.com/versatica/mediasoup/pull/2124)).

### 1.0.0

- `SctpParameters`: Remove deprecated `os`, `mis` and `max_message_size` fields ([PR #2102](https://github.com/versatica/mediasoup/pull/2102)).
- SCTP: Fix DataConsumer never getting 'bufferedamountlow' after 'sctpsendbufferfull' ([PR #2103](https://github.com/versatica/mediasoup/pull/2103)).
- `WebRtcServer` and `WebRtcTransport`: Close TCP connections that do not become an ICE tuple within 10 seconds ([PR #2106](https://github.com/versatica/mediasoup/pull/2106)).
- BWE: Include the SRTP auth tag in the per-packet overhead ([PR #2108](https://github.com/versatica/mediasoup/pull/2108)).
- `WebRtcTransport`: Force the selected ICE tuple only on authenticated packets ([PR #2109](https://github.com/versatica/mediasoup/pull/2109)).
- Worker: Changes and fixes for future new stats ([PR #2110](https://github.com/versatica/mediasoup/pull/2110)).
- `TransportListenInfo`: Add `tcp_validation_timeout_ms` (default 10000): Time given to an accepted TCP connection to become an ICE tuple before it is closed, 0 disables it, ignored in UDP listen infos ([PR #2113](https://github.com/versatica/mediasoup/pull/2113)).
- Fix MID extension usage when consuming with `pipe: true` ([PR #2115](https://github.com/versatica/mediasoup/pull/2115)).
- Worker: Fix, consider subchannel overhead in pipe transports ([PR #2112](https://github.com/versatica/mediasoup/pull/2112)).
- Huge types refactor ([PR #2120](https://github.com/versatica/mediasoup/pull/2120)).
  - **Breaking change:** New W3C-like stats.
  - **Breaking change:** Remove deprecated `WorkerSettings.rtc_port_range`. Use `port_range` in `TransportListenInfo` instead.
  - **Breaking change:** Remove `rtcp_mux` from `PlainTransportOptions`. RTCP goes in its own port if and only if `rtcp_listen_info` is given.
  - **Breaking change:** `PipeTransport::consume()` now takes `PipeConsumerOptions` (only `producer_id` and `app_data`, without `RtpCapabilities`).
  - **Breaking change:** Rename `DataConsumer::producer_paused()` to `DataConsumer::data_producer_paused()`.
  - **Breaking change:** `DirectDataProducer::send()` and `RegularDataConsumer::send()` now take a string or binary message and an optional PPID, which can be any PPID, not just WebRTC DataChannel ones (the WebRTC DataChannel one is used if not given).
  - **Breaking change:** `DataConsumer::on_message()` handlers now receive the payload and the PPID as separate arguments, and any PPID is delivered, not just WebRTC DataChannel ones.
  - Fix: `AudioLevelObserver::resume()` and `ActiveSpeakerObserver::resume()` called the `on_resume` callbacks when the observer was not paused, and did not call them when it was.
  - Fix: The H264 `profile-level-id` selected when producing was discarded instead of being written into the Producer's RTP parameters, so neither the worker nor the Consumers got it.
  - Fix: `WebRtcServer` callbacks for new WebRTC transports were only called for the first transport.
  - Fix: Add missing `WebRtcServer::on_webrtc_transport_unhandled()`, called with the transport id when a WebRTC transport that uses the WebRTC server is closed.
  - Fix: A channel request sent after dropping a Router, WebRtcServer, Transport, Producer, Consumer, DataProducer, DataConsumer or RTP observer could reach the worker before its close request (due to the `executor.spawn()` call used to send the close request).
  - Fix: Pausing and resuming a pipe Consumer in quick succession could leave the pipe Producer in the other Router paused.
  - Fix: Objects closed because their parent (Worker, Router, WebRtcServer, Transport, Producer, DataProducer) was closed now report `closed()` as `true` inside the parent close event handlers and right after them.
  - Fix: Objects closed because their parent (Worker, Router, WebRtcServer, Transport) was closed now emit their close events before the parent's ones, as in Node.
  - Fix: `Router::pipe_producer_to_router()` and `Router::pipe_data_producer_to_router()` no longer create two `PipeTransport` pairs when two Routers pipe to each other at the same time.
  - Fix: Closing one `PipeTransport` of a pair created by `Router::pipe_*_to_router()` now closes the other one too.
  - Fix: `Router::pipe_*_to_router()` now fails with `SameRouter` whenever the destination is the same Router, even without `keep_id`.
  - Fix: `Router::pipe_producer_to_router()` now fails with `ProducerClosed` if the Producer is closed while being piped, and syncs the pause state of the pipe Producer if the Producer was paused or resumed meanwhile.
  - Fix: `Router::pipe_data_producer_to_router()` now fails with `DataProducerClosed` if the DataProducer is closed while being piped.
  - Fix: Add missing `set_max_outgoing_bitrate()` and `set_min_outgoing_bitrate()` to `PlainTransport` and `PipeTransport`.
  - Fix: `Consumer::resume()` no longer calls `on_resume` handlers if the Producer is paused, so piping a Producer to another Router no longer resumes the pipe Producer while the original one is paused.
  - Fix: `DataConsumer::resume()` no longer calls `on_resume` handlers if the DataProducer is paused, and `DataConsumer` pause and resume handlers no longer deadlock if they call `DataConsumer::paused()` or `DataConsumer::data_producer_paused()`.
  - Fix: Dropping the last reference to a Consumer, DataConsumer or any other object inside a handler called from a worker notification (such as `on_producer_pause()`) no longer deadlocks.
- Fix RTP stream score computation ([PR #2123](https://github.com/versatica/mediasoup/pull/2123)).

### 0.36.0

- `RetransmissionBuffer`: Keep RTP retransmission buffer items for at least 1 second and store them by value ([PR #2097](https://github.com/versatica/mediasoup/pull/2097)).
- Update Rust toolchain from 1.94.1 to 1.100.1 and update deps ([PR #2098](https://github.com/versatica/mediasoup/pull/2098)).
- Update Rust deps ([PR #2101](https://github.com/versatica/mediasoup/pull/2101)).

### 0.35.0

- `DtlsTransport`: Replace DTLS BIO debugging callback with proper `BIO_s_dgram_mem()` ([PR #2093](https://github.com/versatica/mediasoup/pull/2093)).
- Worker: Fix VP8 and H264 temporal layer filtering, which cut frames in half on a layer change and let H264 enter a layer whose references were dropped ([PR #2095](https://github.com/versatica/mediasoup/pull/2095)).
- BWE: Handle probation and RTX RTCP report blocks ([PR #2096](https://github.com/versatica/mediasoup/pull/2096)).

### 0.34.0

- Worker: Complete Dependency Descriptor implementation ([PR #2015](https://github.com/versatica/mediasoup/pull/2015)).
- Worker: Don’t take a template dependency structure older than the one in use ([PR #2047](https://github.com/versatica/mediasoup/pull/2047)).
- New RTCP stack ([task #2049](https://github.com/versatica/mediasoup/issues/2049)).
- Worker: Rewrite the Dependency Descriptor frame numbers across stream switches ([PR #2048](https://github.com/versatica/mediasoup/pull/2048)).
- Modernize C++ code ([PR #2060](https://github.com/versatica/mediasoup/pull/2060), [PR #2063](https://github.com/versatica/mediasoup/pull/2063), [PR #2064](https://github.com/versatica/mediasoup/pull/2064), [PR #2078](https://github.com/versatica/mediasoup/pull/2078), [PR #2080](https://github.com/versatica/mediasoup/pull/2080), [PR #2082](https://github.com/versatica/mediasoup/pull/2082), [PR #2083](https://github.com/versatica/mediasoup/pull/2083), [PR #2084](https://github.com/versatica/mediasoup/pull/2084), [PR #2088](https://github.com/versatica/mediasoup/pull/2088)):
- Use `unique_ptr` instead of holding raw pointers.
  - `WebRtcTransport` and `WebRtcServer`: Use `announcedAddress` (it was missing).
  - Fix crash in `Producer.cpp`: An RTP packet with SSRC 0 matched encodings without `ssrc` (0 means "no SSRC") and hit an `MS_ASSERT` in `CreateRtpStream()`.
  - Fix crash in `PlainTransport` with comedia and SRTP: An SCTP packet received before `connect()` set the tuple and the next sent RTP packet dereferenced a null SRTP send session.
  - Fix crash (use-after-free) in `Transport` when the remote SCTP peer resets the same stream id twice in a single request (the same `DataConsumer` was closed twice).
  - Fix crash in `Producer` when an encoding has both `ssrc` and `rid` and a packet with that `rid` but another SSRC arrives before one with the encoding `ssrc`.
  - Fix `RTC::RtpParameters::Parameters`: RTP parameters with an array of integers value were stored as a boolean `true`.
  - Fix `RTC::Parameters`: Boolean parameters were missing in dumps.
  - Fix `Producer`: RTX packets were discarded forever if the stream of their encoding was created via RID with a SSRC other than the encoding one, or could be bound to the wrong stream if several encodings had no SSRC.
  - Fix `PlainTransport`: A failed `connect()` with SRTP left the SRTP crypto suite and local key changed.
  - Fix `PlainTransport`: With comedia, `connect()` notified the transport as connected before having a tuple, and again once the first packet set it.
  - Validate that `rtcMinPort` and any port range never start at port 0.
  - Fix `ICE::StunPacket::CheckAuthentication()`: The username fragment was compared as a null terminated C string instead of by its length.
  - Fix `ICE::StunPacket::IsStun()`: Packets whose first byte is 3 were not considered STUN (RFC 7983).
  - Fix `ICE::IceServer`: In 'completed' state, a Binding request with USE-CANDIDATE and a nomination not higher than the current one changed the selected tuple (ICE renomination).
  - Fix `ICE::IceServer`: A Binding request with ICE-CONTROLLED and a tie-breaker of 0 was not rejected with a 487 (role conflict).
  - SCTP: Fix receiver window wrapping around after sending with a zero receiver window.
  - SCTP: Fix SACK acking unreceived TSNs more than 65535 ahead of the cumulative TSN ack.
  - SCTP: Fix inverted handling of unknown chunk types, which stopped processing the packet when it had to skip the chunk and continue, and vice versa.
  - SCTP: Fix complete received messages not being delivered when they follow a message larger than `maxReceiveMessageSize`.
  - SCTP: Fix worker crash when a COOKIE-ECHO matching the association arrives while it is shutting down.
  - SCTP: Fix worker crash when a restarted peer sends a COOKIE-ECHO in SHUTDOWN_SENT state.
  - SCTP: Fix worker crash and association being re-established when a COOKIE-ECHO of a restarted peer or of simultaneous associations arrives while it is shutting down.
  - SCTP: Fix closed association being reopened by a received COOKIE-ECHO.
  - SCTP: Fix chunks bundled after an invalid or mismatching COOKIE-ECHO being processed without verification tag validation.
  - SCTP: Fix association being closed by an INIT with zero outbound or inbound streams, which must only be discarded and answered with an ABORT as per RFC 9260.
  - SCTP: Fix association closure being notified again when already closed.
  - SCTP: Fix expired chunks being retransmitted instead of abandoned.
  - SCTP: Fix "connecting" SCTP state being notified twice when the association is opened by mediasoup.
  - SCTP: Fix OUTGOING-SSN-RESET-REQUEST and INCOMING-SSN-RESET-REQUEST parameters with odd length being accepted.
  - SCTP: Performance: Run expensive internal consistency checks only in test builds, since they walk every outstanding chunk, stream and queued message on each send and SACK.
  - Fix `Consumer`: When the first packet after a re-sync (transport reconnection or resume) was dropped by the codec, or by the old-packet filter in `SimulcastProducerStreamManager`, the RTP sequence number sync was lost, so the next forwarded packet produced a gap in the outgoing sequence numbers. Regression introduced in PR #1731.
  - Fix `RateCalculator`: When the item holding the sample that starts the measured period expired before the period reached the window size, its count was subtracted again from a total that no longer included it, so the subtraction wrapped around and no rate was reported. Test included.
  - Fix `Consumer`: Packets of a key frame buffered while waiting for its first packet were lost if their sequence numbers wrapped around after it. Test included.
  - Fix `DtlsTransport`: Sending SCTP data reported success when `SSL_write()` failed.
  - Fix `DtlsTransport` and `WebRtcTransport`: Handle a remote peer that breaks the DTLS session when the handshake completes:
    - A fatal or malformed DTLS alert sent in the same datagram as the last handshake message crashed the worker (failed assertion) if SCTP was enabled.
    - Without SCTP, the transport reported DTLS as connected on a session that had already failed.
  - Fix `AudioLevelObserver`: The sum of audio levels overflowed with many packets per interval (e.g. 5 ms Opus), reporting wrong volumes, and the average was truncated instead of rounded.
  - Fix `Producer`: No key frame was requested for a new RTP stream whose first packet was discarded, so a Consumer could stay without video until the sender sent a key frame on its own.
- Worker: `SeqManager` fixes ([PR #2068](https://github.com/versatica/mediasoup/pull/2068)):
  - `maxForwarded` was not updated when the forwarded input was lower than a dropped one, so a later drop lower than it was accounted and the next outputs repeated or went back, credits to @mstyura.
  - `Sync()` did not reset `maxForwarded`, so a drop lower than the sync point was accounted (repeating an already emitted output) while an out of order drop above it was not (leaving an unnecessary gap).
- Consumer: Drop RTP packet if `SeqManager.Input()` returns `false` ([PR #2068](https://github.com/versatica/mediasoup/pull/2068)).
- BWE: Fix Transport-CC feedback reporting missing RTP packets twice ([PR #2073](https://github.com/versatica/mediasoup/pull/2073)).
- Worker: Codec fixes ([PR #2062](https://github.com/versatica/mediasoup/pull/2062)).
  - DD: Fix undefined behaviour on network input in the Dependency Descriptor.
  - VP8, VP9: Fix 7 bits pictureIds being taken for 15 bits ones.
  - AV1: Parse aggregation header to detect a keyframe.
  - DD: Validate the template dependency structure limits.
  - Codecs: FrameIdList, consider frameId wraps.
  - RTP: Drop the packet if its payload cannot be shifted.
- Update OpenSSL meson wrap to 3.5.9-2 ([PR #2077](https://github.com/versatica/mediasoup/pull/2077)).
- Worker: Enable Dependency Descriptor for VP8 ([PR #2079](https://github.com/versatica/mediasoup/pull/2079)).
- Worker: Enable simulcast for VP9 and AV1 ([PR #2081](https://github.com/versatica/mediasoup/pull/2081)).
- Worker: Handle received RTCP BYE ([PR #2090](https://github.com/versatica/mediasoup/pull/2090)).

### 0.33.2

- Worker: Fix DTLS BIO callback return value ([PR #2025](https://github.com/versatica/mediasoup/pull/2025)).
- Worker: Fix crash when destroying standalone `WebRtcTransport` using TCP ([PR #2038](https://github.com/versatica/mediasoup/pull/2038), credits to @blackwithwhite666).

### 0.33.1

- BWE: Reduce CPU usage in `RTC::BWE::SendPacketHistory` ([PR #2018](https://github.com/versatica/mediasoup/pull/2018)).
- Worker: Improve C++ code ([PR #2021](https://github.com/versatica/mediasoup/pull/2021)).
- Worker: Fix abort due to big received packet ([PR #2022](https://github.com/versatica/mediasoup/pull/2022)).

### 0.33.0

- Worker: Get rid of `RTC::RTP::SharedPacket` class ([PR #2012](https://github.com/versatica/mediasoup/pull/2012)).
- New built-in BWE stack ([task #1895](https://github.com/versatica/mediasoup/issues/1895)):
  - `WebRtcTransportOptions` and `PlainTransportOptions`: Add `enableBwe`, `initialAvailableOutgoingBitrate`, `minOutgoingBitrate`, `maxOutgoingBitrate` and `maxIncomingBitrate`.
  - **Breaking change:** `WorkerSettings` no longer takes `libwebrtcFieldTrials`.
  - **Breaking change:** The transport "bwe" trace event now reports `desiredBitrate`, `minBitrate`, `maxBitrate` and `availableBitrate`.

### 0.32.0

- Fix simulcast RTP timestamp jumps on layer switch and frozen retransmission buffer ([PR #2002](https://github.com/versatica/mediasoup/pull/2002)).
- `RTP::Packet`: Fix `int16_t` truncation of the header extension shift in `SetExtensions()` ([PR #2004](https://github.com/versatica/mediasoup/pull/2004) by @satoren).
- Worker: Fix SRTP "replay check failed (index too old)" error in RTP probation packets ([PR #2008](https://github.com/versatica/mediasoup/pull/2008)).
- SCTP: Updates/fixes ([PR #2009](https://github.com/versatica/mediasoup/pull/2009)).

### 0.31.0

- Update `ankerl/unordered_dense` Meson subproject to 5.3.2 ([PR #1985](https://github.com/versatica/mediasoup/pull/1985)).
- `RtpStreamSend`: Don't discount repaired packets twice in the score when RTX is not used ([PR #1987](https://github.com/versatica/mediasoup/pull/1987)).
- SCTP: Don't emit association errors in `Association::ResetStreams()` ([PR #1990](https://github.com/versatica/mediasoup/pull/1990)).
- **Breaking change:** `Consumer::get_stats()` now returns `Vec<ConsumerRtpStreamStat>`, an entry per RTP stream being either `Outbound(ConsumerStat)` or `Inbound(ProducerStat)`, replacing the `ConsumerStats` enum and its `consumer_stats()` method ([PR #1991](https://github.com/versatica/mediasoup/pull/1991)).
- `TransportStats`: Add `roundTripTime` (ms) which is optional ([PR #1992](https://github.com/versatica/mediasoup/pull/1992)).
  - `RtpStreamStats.roundTripTime` (optional) now has no value (instead of 0) when the RTT is unknown.
- SCTP: Limit when chunks are retransmitted ([PR #1993](https://github.com/versatica/mediasoup/pull/1993)).
- `SeqManager`: Fix uncleared previous cycle drops and optimize ([PR #1994](https://github.com/versatica/mediasoup/pull/1994)).
- `RetransmissionBuffer`: Avoid needless allocations when storing and removing items ([PR #1997](https://github.com/versatica/mediasoup/pull/1997)).

### 0.30.0

- Worker: Add more logs with "message" log tag ([PR #1966](https://github.com/versatica/mediasoup/pull/1966)).
- SCTP: Fix deferred stream reset with an empty stream list not deferring incoming data ([PR #1967](https://github.com/versatica/mediasoup/pull/1967)).
- Worker: Space in time RTP retransmissions triggered by NACKs ([PR #1965](https://github.com/versatica/mediasoup/pull/1965)).
- Remove `rtpPacketLossReceived` and `rtpPacketLossSent` transport custom stats ([PR #1968](https://github.com/versatica/mediasoup/pull/1968)).
- Store used SCTP stream ids in a Vec instead of an IntMap ([PR #1975](https://github.com/versatica/mediasoup/pull/1975)).
- `RtpStreamSend`: Don't count the sender's uplink loss as loss of the consumer link ([PR #1974](https://github.com/versatica/mediasoup/pull/1974)).
  - **Breaking change:** `consumer.getStats()` now reports `fractionLost` and `packetsLost` of its send streams counting only the loss of the downlink to the consuming peer.
- SCTP: Add `sctpZeroChecksum` option to enable SCTP Zero Checksum (RFC 9653) ([PR #1977](https://github.com/versatica/mediasoup/pull/1977)).
- Worker: Compute CRC32 and CRC32c with the slice-by-8 algorithm ([PR #1976](https://github.com/versatica/mediasoup/pull/1976)).
- Fix: Do not panic when JSON `RtpParameters` include an unsupported RTP header extension URI ([PR #1980](https://github.com/versatica/mediasoup/pull/1980)).
- Worker: Update Meson subprojects ([PR #1981](https://github.com/versatica/mediasoup/pull/1981)).

### 0.29.0

- Worker: Fix MSVC compiler warnings ([PR #1937](https://github.com/versatica/mediasoup/pull/1937)).
- Remove support for the `urn:ietf:params:rtp-hdrext:toffset` RTP extension ([PR #1942](https://github.com/versatica/mediasoup/pull/1942)).
- Worker: Compute bitrate over the active window in `RateCalculator` ([PR #1944](https://github.com/versatica/mediasoup/pull/1944)).
  - Make `RateCalculator::GetRate()` and `RtpDataCounter::GetBitrate()` return no value while there is nothing to measure.
  - Widen the lifetime packet and byte counters of RTP streams to `uint64_t`.
- Fix `ScalabilityMode::ksvc()` returning `false` for `L2T1_KEY`.
- SCTP: Treat `max_retransmits: 0` and `max_packet_life_time: 0` as given in SCTP stream parameters ([PR #1956](https://github.com/versatica/mediasoup/pull/1956)).
- Worker: Fix `RTP::Packet::RtxEncode()` writing 2 bytes beyond the end of the packet ([PR #1955](https://github.com/versatica/mediasoup/pull/1955)).
- Worker: Fix RTT computed from RTCP reports when the compact NTP timestamp wraps around ([PR #1958](https://github.com/versatica/mediasoup/pull/1958)).
- Worker: Fall back to Sender Reports when a negotiated 'abs-capture-time' never arrives ([PR #1964](https://github.com/versatica/mediasoup/pull/1964)).

### 0.28.1

- Worker: Fix endless regeneration of FlatBuffers generated headers ([PR #1926](https://github.com/versatica/mediasoup/pull/1926)).
- SCTP: Fix unbounded SCTP reassembly queue growth during deferred reset processing ([PR #1927](https://github.com/versatica/mediasoup/pull/1927)).
- Worker: Refactor send callbacks ([PR #1930](https://github.com/versatica/mediasoup/pull/1930)).

### 0.28.0

- Worker: New `RateCalculator` ([PR #1899](https://github.com/versatica/mediasoup/pull/1899)).
- Worker: Fix transport-cc arrival time precision by working in microseconds ([PR #1914](https://github.com/versatica/mediasoup/pull/1914)).
- Worker: Use real receive time of packets ([PR #1917](https://github.com/versatica/mediasoup/pull/1917)).
- Worker: Use `int64_t` for time everywhere ([PR #1918](https://github.com/versatica/mediasoup/pull/1918)).
- Worker: Use `int64_t` for bitrate everywhere ([PR #1919](https://github.com/versatica/mediasoup/pull/1919)).
- Improve worker build system ([PR #1920](https://github.com/versatica/mediasoup/pull/1920)).
- Improve worker build system (part 2) ([PR #1923](https://github.com/versatica/mediasoup/pull/1923)).
- Fix SVC target layers not re-evaluated when a spatial layer stops ([PR #1924](https://github.com/versatica/mediasoup/pull/1924)).

### 0.27.0

- **Breaking change:** Simulcast and SVC: Limit temporal layer to the preferred one ([PR #1892](https://github.com/versatica/mediasoup/pull/1892)).

### 0.26.0

- Worker: Fix undefined behavior in `RtpStreamRecv::UpdateScore()` when no packets were received ([PR #1886](https://github.com/versatica/mediasoup/pull/1886)).
- SCTP: Fix `SackChunk::GetValidatedGapAckBlocks()` returning a bogus gap-ack-block ([PR #1891](https://github.com/versatica/mediasoup/pull/1891)).
- Do not make generated RTCP Sender Reports depend on RTP packet arrival time ([issue #1881](https://github.com/versatica/mediasoup/issues/1881)):
  - `RemoteClockOffsetEstimator` class ([PR #1882](https://github.com/versatica/mediasoup/pull/1882)).
  - Prepare `RtpStream` classes for capture time based RTCP Sender Reports ([PR #1883](https://github.com/versatica/mediasoup/pull/1883), [PR #1888](https://github.com/versatica/mediasoup/pull/1888)).
  - `RemoteCaptureTimeEstimator` class ([PR #1884](https://github.com/versatica/mediasoup/pull/1884)).
  - Estimate the capture instant of each received RTP packet ([PR #1885](https://github.com/versatica/mediasoup/pull/1885)).
  - Generate RTCP Sender Reports based on the capture instant of the media rather than on the packet arrival time ([PR #1887](https://github.com/versatica/mediasoup/pull/1887)).
  - `SimulcastProducerStreamManager`: Apply new capture time logic and fix 'abs-capture-time' rewriting ([PR #1889](https://github.com/versatica/mediasoup/pull/1889)).

### 0.25.2

- Worker: Verify `DataConsumer` subchannels before cloning the message ([PR #1880](https://github.com/versatica/mediasoup/pull/1880)).

### 0.25.1

- Worker: Don't check `ignoredSubchannel` in piped `DataConsumers` ([PR #1879](https://github.com/versatica/mediasoup/pull/1879)).

### 0.25.0

- `DirectDataProducer.send()`: Add `ignored_subchannel` optional argument ([PR #1877](https://github.com/versatica/mediasoup/pull/1877)).

### 0.24.3

- `DataProducerOptions`: make `new_pipe_transport()` public ([PR #1876](https://github.com/versatica/mediasoup/pull/1876)).

### 0.24.2

- Handle subchannels in pipe `DataConsumers` ([PR #1875](https://github.com/versatica/mediasoup/pull/1875)).

### 0.24.1

- Worker: Fix, use `thread_local` buffer on `MS_ABORT()` ([PR#1873](https://github.com/versatica/mediasoup/pull/1873)).

### 0.24.0

- Bump up Meson from 1.9.1 to 1.11.2 ([PR #1861](https://github.com/versatica/mediasoup/pull/1861)).
- Worker: Update libsrtp to 3.0.0-beta-2fc078db ([PR #1860](https://github.com/versatica/mediasoup/pull/1860)).
- Worker: Use constant-time memory comparison in MAC/credential verification (SCTP State Cookie MAC and STUN "MESSAGE-INTEGRITY") ([PR #1867](https://github.com/versatica/mediasoup/pull/1867), credits to @alanturing881).
- Worker: Fix OOB write in `RTP::Packet::UpdateDependencyDescriptor()` ([PR #1868](https://github.com/versatica/mediasoup/pull/1868), credits to @alanturing881).
- Worker: Fix integer overflow in SCTP `MissingMandatoryParameterErrorCause` ([PR #1869](https://github.com/versatica/mediasoup/pull/1869), credits to @alanturing881).
- SCTP: Add default per stream buffered amount low threshold option ([PR #1871](https://github.com/versatica/mediasoup/pull/1871)).

### 0.23.0

- SCTP: Encode subchannels in SCTP messages to enable subchannels mechanism when using pipe transport ([PR #1859](https://github.com/versatica/mediasoup/pull/1859)).

### 0.22.12

- Worker: Fix crash when an SCTP `DataConsumer` is closed and triggers buffered amount low event ([PR #1858](https://github.com/versatica/mediasoup/pull/1858)).

### 0.22.11

- Worker: Enable SVC for VP8 and H264 ([PR #1851](https://github.com/versatica/mediasoup/pull/1851)).
- SCTP: Limit the state of State Cookie tampering ([PR #1856](https://github.com/versatica/mediasoup/pull/1856)).

### 0.22.10

- Worker: Fix new consumer regressions ([PR #1849](https://github.com/versatica/mediasoup/pull/1849)).
- Add `NotFoundError`, thrown when the referenced entity in the Worker doesn't exist ([PR #1852](https://github.com/versatica/mediasoup/pull/1852)).

### 0.22.9

- Worker: Replace `uint64_t` hash with `TupleKey` in `TransportTuple` to avoid hash collisions ([PR #1823](https://github.com/versatica/mediasoup/pull/1823)).
- Worker: Fix `SeqManager::GetMaxOutput()` ([PR #1840](https://github.com/versatica/mediasoup/pull/1840)).
- Worker: Handle new STUN "NOMINATION" attribute `0x0030` ([PR #1846](https://github.com/versatica/mediasoup/pull/1846)).

### 0.22.8

- Worker `Consumer`: Fix crash when using simple producer stream mode ([PR #1835](https://github.com/versatica/mediasoup/pull/1835)). The bug was introduced in version 3.20.6.

### 0.22.7

- Worker: Remove `io_uring` support ([PR #1832](https://github.com/versatica/mediasoup/pull/1832)).

### 0.22.6

- Fix `connect()` method in `PlainTransport` when comedia mode and SRTP mode are enabled ([PR #1831](https://github.com/versatica/mediasoup/pull/1831)).

### 0.22.5

- Worker: Unify all `Consumer` classes into a single one ([PR #1731](https://github.com/versatica/mediasoup/pull/1731)).
- SCTP: Validate CRC32c checksum in received packets ([PR #1828](https://github.com/versatica/mediasoup/pull/1828)).
- SCTP: Authenticate State Cookie in plain and pipe transports ([PR #1829](https://github.com/versatica/mediasoup/pull/1829)).

### 0.22.4

- Worker: `SeqManager`, use `std::vector` rather than `std::set` ([PR #1807](https://github.com/versatica/mediasoup/pull/1807)).
- SCTP: Fixes in `Association.cpp`, `StreamResetHandler.cpp` and `DataTracker.cpp` ([PR #1826](https://github.com/versatica/mediasoup/pull/1826)).

### 0.22.3

- SCTP: Fix `HeartbeatHandler` timers and close the association with `TOO_MANY_RETRIES` error when t3-rtx timer, heartbeat-timeout timer and RE-CONFIG timer expire ([PR #1824](https://github.com/versatica/mediasoup/pull/1824)).
- SCTP: Fix `ReassemblyQueue::EnterDeferredReset()` ([PR #1825](https://github.com/versatica/mediasoup/pull/1825)).

### 0.22.2

- Fix SCTP crash when the t3-rtx timer expires ([PR #1822](https://github.com/versatica/mediasoup/pull/1822)).

### 0.22.1

- `DataConsumer::send()`: Return the current buffered amount size (in bytes) after sending/queuing the message ([PR #1819](https://github.com/versatica/mediasoup/pull/1819)):
  - Fix: move the `send()` method from `DirectDataConsumer` to `RegularDataConsumer` (where the worker actually accepts it).

### 0.22.0

- New built-in SCTP stack ([PR #1806](https://github.com/versatica/mediasoup/pull/1806)):
  - Remove `useBuiltInSctpStack` worker option.
  - `WebRtcTransport`, `PlainTransport`, `PipeTransport`: Add `sctp_negotiated_capabilities()` getter.
  - `WebRtcTransport`, `PlainTransport`, `PipeTransport` options: Remove `num_sctp_streams` and `max_sctp_message_size`, and add `max_send_message_size`, `max_receive_message_size`, `sctp_per_stream_send_queue_limit` and `sctp_max_receiver_window_buffer_size`.
  - `DirectTransport` options: Remove `max_message_size`, and add `max_send_message_size` and `max_receive_message_size`.
  - Change `SctpParameters` type from `{ port, OS, MIS, maxMessageSize }` to `{ port, max_send_message_size, max_receive_message_size, send_buffer_size, per_stream_send_queue_limit,max_receiver_window_buffer_size, is_data_channel}`.

### 0.21.0

- `router.pipe_producer_to_router()` and `router.pipe_data_producer_to_router()` can now connect two `Routers` in the same `Worker` if `keep_id` is set to `false` ([PR #1604](https://github.com/versatica/mediasoup/pull/1604)).
- Updates from mediasoup TypeScript `3.18.1.=3.19.0`.
- Ensure that the order of acquiring the `paused` and `producer_paused` locks in `consumer.rs` is consistent at all times to avoid deadlock ([PR #1605](https://github.com/versatica/mediasoup/pull/1605)).
- Convert `WORKER_CLOSE` into a notification ([PR #1729](https://github.com/versatica/mediasoup/pull/1729)).

### 0.20.0

- Make `parameters` and `rtcp_feedback` optional in `RtpCodecParameters` and `RtpCodecCapability` during deserialization ([PR #1597](https://github.com/versatica/mediasoup/pull/1597)).
- Make codec `mime_type` case insensitive during deserialization ([PR #1599](https://github.com/versatica/mediasoup/pull/1599)).
- Only expose `data_structures`, `rtp_parameters`, `sctp_parameters` and `srtp_parameters` through the `mediasoup-types` crate ([PR #1600](https://github.com/versatica/mediasoup/pull/1600)).

### 0.19.1

- Fix installation in paths with spaces ([PR #1596](https://github.com/versatica/mediasoup/pull/1596)).
- Updates from mediasoup TypeScript `3.17.1.=3.18.1`.

### 0.19.0

- Enable AV1 codec ([PR #1563](https://github.com/versatica/mediasoup/pull/1563)).
- Remove H265 codec and deprecated frame-marking RTP extension ([PR #1564](https://github.com/versatica/mediasoup/pull/1564)).
- Remove H264-SVC codec ([PR #1568](https://github.com/versatica/mediasoup/pull/1568)).
- Add `Router::update_media_codecs()` to dynamically change Router's RTP capabilities (#1571).
- `TransportListenInfo`: Add `expose_internal_ip` which, if set to `true` and `announced_address` is set, exposes an additional ICE candidate in `WebRtcTransport` whose IP is `listen_info.ip` rather than `listen_info.announced_address` ([PR #1583](https://github.com/versatica/mediasoup/pull/1583)).
- Updates from mediasoup TypeScript `3.14.11.=3.17.0`.

### 0.18.2

- Don't log error if `close()` on an object fails because channel is closed already ([PR #1560](https://github.com/versatica/mediasoup/pull/1560)).
- General mediasoup changes:
  - Sign self generated DTLS certificate with SHA256 ([PR #1450](https://github.com/versatica/mediasoup/pull/1450)).
  - `SimulcastConsumer`: Fix cannot switch layers if initial `tsReferenceSpatialLayer disappears` disappears ([PR #1459](https://github.com/versatica/mediasoup/pull/1459)).
  - Worker: Fix crash when using colliding `portRange` values in different transports ([PR #1469](https://github.com/versatica/mediasoup/pull/1469)).
  - Worker: Drop VP8 packets with a higher temporal layer than the current one ([PR #1009](https://github.com/versatica/mediasoup/pull/1009)).
  - Fix the problem of the TCC package being omitted from being sent ([PR #1492](https://github.com/versatica/mediasoup/pull/1492)).
  - `Consumer`: Fix sequence number gap ([PR #1494](https://github.com/versatica/mediasoup/pull/1494)).
  - Fix VP9 out of order packets forwarding ([PR #1486](https://github.com/versatica/mediasoup/pull/1486)).
  - Fix wrong SCTP stream parameters in SCTP `DataConsumer` that consumes from a direct `DataProducer` ([PR #1516](https://github.com/versatica/mediasoup/pull/1516)).
  - Worker: Fix encode retransmitted packets with the corresponding data ([PR #1527](https://github.com/versatica/mediasoup/pull/1527)).
  - `SvcConsumer`: Fix K-SVC bitrate in `IncreaseLayer()` method ([PR #1535](https://github.com/versatica/mediasoup/pull/1535)).
  - `Consumer` classes: Only drop packets in RTP sequence manager when they belong to current spatial layer ([PR #1549](https://github.com/versatica/mediasoup/pull/1549)).
  - `Consumer` classes: Add target layer retransmission buffer to avoid PLIs/FIRs when RTP packets containing a key frame arrive out of order ([PR #1550](https://github.com/versatica/mediasoup/pull/1550) and [PR #1558](https://github.com/versatica/mediasoup/pull/1558)).

### 0.18.1

- FBS: Provide proper data upon panic (#1523).

### 0.18.0

- Fix wrong SCTP stream parameters in SCTP `DataConsumer` that consumes from a direct `DataProducer` ([PR #1516](https://github.com/versatica/mediasoup/pull/1516)).
- New enum variant was added in 0.17.2.

### 0.17.2

- Fix `PipeConsumer::get_stats()` ([PR #1511](https://github.com/versatica/mediasoup/pull/1511)).

### 0.17.1

- Update Rust toolchain channel to version 1.79.0 ([PR #1409](https://github.com/versatica/mediasoup/pull/1409)).
- Updates from mediasoup TypeScript `3.14.7..=3.14.10`.
- General mediasoup changes:
  - Worker: Add `enable_liburing` boolean option (`true` by default) to disable `io_uring` even if it's supported by the prebuilt `mediasoup-worker` and by current host ([PR #1442](https://github.com/versatica/mediasoup/pull/1442)).

### 0.17.0

- Updates from mediasoup TypeScript `3.13.18..=3.14.6`.
- General mediasoup changes:
  - Worker: Fix crash when closing `WebRtcServer` with active `WebRtcTransports` ([PR #1390](https://github.com/versatica/mediasoup/pull/1390)).
  - `Worker: Fix memory leak when using `WebRtcServer` with TCP enabled ([PR #1389](https://github.com/versatica/mediasoup/pull/1389)).
  - OPUS: Fix DTX detection ([PR #1357](https://github.com/versatica/mediasoup/pull/1357)).
  - `TransportListenInfo`: Add `portRange` (deprecate worker port range) ([PR #1365](https://github.com/versatica/mediasoup/pull/1365)).
  - Update worker FlatBuffers to 24.3.6-1 (fix cannot set temporal layer 0) ([PR #1348](https://github.com/versatica/mediasoup/pull/1348)).
  - Fix DTLS packets do not honor configured DTLS MTU (attempt 3) ([PR #1345](https://github.com/versatica/mediasoup/pull/1345)).
  - Add server side ICE consent checks to detect silent WebRTC disconnections ([PR #1332](https://github.com/versatica/mediasoup/pull/1332)).
  - `TransportListenInfo`: "announced ip" can also be a hostname ([PR #1322](https://github.com/versatica/mediasoup/pull/1322)).
  - `TransportListenInfo`: Rename "announced ip" to "announced address" ([PR #1324](https://github.com/versatica/mediasoup/pull/1324)).

### 0.16.0

- Updates from mediasoup TypeScript `3.13.13..=3.13.17`.
- General mediasoup changes:
  - `TransportListenInfo.announced_ip` can also be a hostname ([PR #1322](https://github.com/versatica/mediasoup/pull/1322)).
  - `TransportListenInfo.announced_ip` is now `announced_address`, `IceCandidate.ip` is now `IceCandidate.address` and `TransportTuple.local_ip` is not `TransportTuple.local_address` ([PR #1324](https://github.com/versatica/mediasoup/pull/1324)).

### 0.15.0

- Expose DataChannel string message as binary ([PR #1289](https://github.com/versatica/mediasoup/pull/1289)).

### 0.14.0

- Updates from mediasoup TypeScript `3.13.8..=3.13.12`.
- Update h264-profile-level-id dependency to 0.2.0.
- Fix docs build ([PR #1271](https://github.com/versatica/mediasoup/pull/1271)).
- Rename `data_consumer::on_producer_resume` to `data_consumer::on_data_producer_resume` ([PR #1271](https://github.com/versatica/mediasoup/pull/1271)).

### 0.13.0

- Updates from mediasoup TypeScript `3.13.0..=3.13.7`.
- General mediasoup changes:
  - Switch from JSON based messages to `flatbuffers` ([PR #1064](https://github.com/versatica/mediasoup/pull/1064)).
  - Enable `liburing` usage for Linux (kernel versions >= 6) ([PR #1218](https://github.com/versatica/mediasoup/pull/1218)).
  - Add pause/resume API in `DataProducer` and `DataConsumer` ([PR #1104](https://github.com/versatica/mediasoup/pull/1104)).
  - DataChannel subchannels feature ([PR #1152](https://github.com/versatica/mediasoup/pull/1152)).
  - `Worker`: Make DTLS fragment stay within MTU size range ([PR #1156](https://github.com/versatica/mediasoup/pull/1156)).
  - Replace make + Makefile with Python Invoke library + tasks.py (also fix installation under path with whitespaces) ([PR #1239](https://github.com/versatica/mediasoup/pull/1239)).

### 0.12.0

- Updates from mediasoup TypeScript `3.11.9..=3.12.16`.

### 0.11.4

- Fix consuming data producer from direct transport by data consumer on non-direct transport.

### 0.11.3

- Updates from mediasoup TypeScript `3.11.3..=3.11.8`.

### 0.11.2

- Updates from mediasoup TypeScript `3.10.11..=3.11.2`.

### 0.11.1

- Updates from mediasoup TypeScript `3.10.7..=3.10.10`.

### 0.11.0

- Updates from mediasoup TypeScript `3.10.2..=3.10.6`.

### 0.10.0

- Updates from mediasoup TypeScript `3.9.10..=3.10.1`.
- `WebRtcServer`: A new class that brings to `WebRtcTransports` the ability to listen on a single UDP/TCP port ([PR #834](https://github.com/versatica/mediasoup/pull/834), [PR #845](https://github.com/versatica/mediasoup/pull/845)).
- Minor API breaking changes.

### 0.9.3

- Fix a segfaults in tests and under multithreaded executor.
- Fix another racy deadlock situation.
- Expose hierarchical dependencies of ownership of Rust data structures, now it is possible to call `consumer.transport().router().worker().worker_manager()`.
- General mediasoup changes:
  - ICE renomination support ([PR #756](https://github.com/versatica/mediasoup/pull/756)).
  - Update `libuv` to 1.43.0.
  - TCC client optimizations for faster and more stable BWE ([PR #712](https://github.com/versatica/mediasoup/pull/712) by @ggarber).
  - Added support for RTP abs-capture-time header ([PR #761](https://github.com/versatica/mediasoup/pull/761) by @oto313).
  - Fix VP9 kSVC forwarding logic to not forward lower unneded layers ([PR #778](https://github.com/versatica/mediasoup/pull/778) by @ggarber).
  - Fix update bandwidth estimation configuration and available bitrate when updating max outgoing bitrate ([PR #779](https://github.com/versatica/mediasoup/pull/779) by @ggarber).
  - Optimize RTP header extension handling ([PR #786](https://github.com/versatica/mediasoup/pull/786)).
  - `RateCalculator`: Reset optimization ([PR #785](https://github.com/versatica/mediasoup/pull/785)).
  - Fix frozen video due to double call to `Consumer::UserOnTransportDisconnected()` ([PR #788](https://github.com/versatica/mediasoup/pull/788), thanks to @ggarber for exposing this issue in [PR #787](https://github.com/versatica/mediasoup/pull/787)).

### 0.9.2

- Update `lru` dependency to fix security vulnerability.

### 0.9.1

- Fix cleanup of build artifacts.
- Make `Transport` implement `Send`.
- Another fix to rare deadlock.
- Improved Windows support (doesn't require MSVS activation).

### 0.9.0

- Fix for receiving data over payload channel.
- Support thread initializer function for worker threads, can be used for pinning worker threads to CPU cores.
- Significant worker communication optimizations (especially latency).
- Switch from file descriptors to function calls when communicating with worker.
- Various optimizations that caused minor breaking changes to public API.
- Requests no longer have internal timeout, but they can now be cancelled, add your own timeouts on top if needed.
- Windows support.
- General mediasoup changes:
  - Replaces GYP build system with fully-functional Meson build system ([PR #622](https://github.com/versatica/mediasoup/pull/622)).
  - `Consumer`: Modification of bitrate allocation algorithm ([PR #708](https://github.com/versatica/mediasoup/pull/708)).
  - Single H264/H265 codec configuration in `supportedRtpCapabilities` ([PR #718](https://github.com/versatica/mediasoup/pull/718)).

### 0.8.5

- Fix types for `round_trip_time` and `bitrate_by_layer` fields `ProducerStat` and `ConsumerStat`.
- Accumulation of worker fixes.

### 0.8.4

- Add Active Speaker Observer to prelude.
- Fix consumers preventing producers from being closed (regression introduced in 0.8.3).

### 0.8.3

- prelude module containing traits and structs that should be sufficient for most basic mediasoup-based apps.
- Dominant Speaker Event ([PR #603](https://github.com/versatica/mediasoup/pull/603) by @SteveMcFarlin).

### 0.8.2

- Support for optional fixed port on transports.

### 0.8.1

- Add convenience methods for getting information from `TransportTuple` enum, especially local IP/port.
- Add `mid` option in `ConsumerOptions` to provide way to override MID
- Add convenience method `ConsumerStats::consumer_stat()`.

### 0.8.0

- `NonClosingProducer` removed (use `PipedProducer` instead, they were identical).
- `RtpHeaderExtensionUri::as_str()` now takes `self` instead of `&self`.
- `kind` field of `RtpHeaderExtension` is no longer optional.
- Refactor `ScalabilityMode` from being a string to enum, make sure layers are not zero on type system level.
- Concrete types for info field of tracing events.

### 0.7.2

- Thread and memory safety fixes in mediasoup-sys.
- macOS support.
- `NonClosingProducer` renamed into `PipedProducer` with better docs.
- Internal restructuring of modules for better compatibility with IDEs.
- Feature level updated to mediasoup `3.7.6`.

### 0.7.0

- Switch from running C++ worker processes to worker threads using mediasoup-sys that wraps mediasoup-worker into library.
- Simplify `WorkerManager::new()` and `WorkerManager::with_executor()` API as the result of above.
- Support `rtxPacketsDiscarded` in `Producer` stats.
- Enable Rust 2018 idioms warnings.
- Make sure all public types have `Debug` implementation on them.
- Enforce docs on public types and add missing documentation.
- Remove `RtpCodecParametersParameters::new()` (`RtpCodecParametersParameters::default()` does the same thing).

### 0.6.0

Initial upstreamed release.
