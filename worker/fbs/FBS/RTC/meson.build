flatbuffers_dir = 'RTC'
flatbuffers_inputs = []
flatbuffers_outputs = []

foreach schema : flatbuffers_schemas[flatbuffers_dir]
  flatbuffers_inputs += files(flatbuffers_schemas_dir / flatbuffers_dir / schema)
  flatbuffers_outputs += schema.replace('.fbs', '.h')
endforeach

flatbuffers_generators += custom_target('flatbuffers-generator-FBS-RTC',
  output: flatbuffers_outputs,
  input: flatbuffers_inputs,
  command: flatbuffers_generator_command,
  build_by_default: true,
)

subdir('ICE')
subdir('DTLS')
subdir('RTP')
subdir('SRTP')
subdir('SCTP')
