flatc = find_program('flatc')

# Schemas grouped by directory.
flatbuffers_schemas = {
  '.': [
    'Worker.fbs',
  ],
  'RTC': [
    'ActiveSpeakerObserver.fbs',
    'AudioLevelObserver.fbs',
    'Consumer.fbs',
    'DataConsumer.fbs',
    'DataProducer.fbs',
    'DirectTransport.fbs',
    'DtlsTransport.fbs',
    'PipeTransport.fbs',
    'PlainTransport.fbs',
    'Producer.fbs',
    'Router.fbs',
    'RtpListener.fbs',
    'RtpObserver.fbs',
    'SctpListener.fbs',
    'SrtpSession.fbs',
    'StatsCollector.fbs',
    'Transport.fbs',
    'TransportTuple.fbs',
    'WebRtcServer.fbs',
    'WebRtcTransport.fbs',
  ],
  'RTC/ICE': [
    'IceCandidate.fbs',
    'IceServer.fbs',
  ],
  'RTC/RTP': [
    'Packet.fbs',
    'RtpStream.fbs',
    'RtpStreamRecv.fbs',
    'RtpStreamSend.fbs',
    'RtxStreamRecv.fbs',
    'rtpDictionaries.fbs',
  ],
  'RTC/SCTP': [
    'sctpDictionaries.fbs',
  ],
  'channel': [
    'ChannelMessageRegistrator.fbs',
    'ChannelNotification.fbs',
    'ChannelRequest.fbs',
    'ChannelSocket.fbs',
  ],
}

flatbuffers_schemas_dir = meson.current_source_dir()

# The generator writes a single header per schema, with the same base name and
# a .h extension since the empty --filename-suffix removes the default one.
# --keep-prefix keeps the relative paths of the schema includes in the
# generated headers (e.g. `#include "../Worker.h"`).
flatbuffers_generator_command = [
  flatc,
  '--cpp',
  '--cpp-field-case-style', 'lower',
  '--reflect-names',
  '--scoped-enums',
  '--filename-suffix', '',
  '--keep-prefix',
  '-o', '@OUTDIR@',
  '@INPUT@'
]

# Generator targets, one per directory of schemas.
flatbuffers_generators = []

# Each generator target is declared in its own subdirectory of FBS because
# Meson does not allow path segments in the outputs of a custom target.
subdir('FBS')

# Single target that generates every header.
alias_target('flatbuffers-generator', flatbuffers_generators)

flatbuffers_generator_dep = declare_dependency(
  include_directories: '.',
  sources: flatbuffers_generators,
)
