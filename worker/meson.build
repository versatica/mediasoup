project(
  'mediasoup-worker',
  ['c', 'cpp'],
  default_options : [
    'cpp_std=c++20',
    'warning_level=1',
    'default_library=static',
  ],
  meson_version: '>= 1.1.0',
)

cpp_args = [
  host_machine.endian() == 'little' ? '-DMS_LITTLE_ENDIAN' : '-DMS_BIG_ENDIAN',
]

if host_machine.system() == 'windows'
  cpp_args += [
    '-DNOMINMAX', # Don't define min and max macros (windows.h)
    # Don't bloat namespace with incompatible winsock versions.
    '-DWIN32_LEAN_AND_MEAN',
    # Don't warn about usage of insecure C functions.
    '-D_CRT_SECURE_NO_WARNINGS',
    '-D_SCL_SECURE_NO_WARNINGS',
    # Introduced in VS 2017 15.8, allow overaligned types in aligned_storage.
    '-D_ENABLE_EXTENDED_ALIGNED_STORAGE',
    # Don't warn about flexible array members (a C99 feature that C++ lacks and
    # every compiler offers as an extension). They are how RTP and RTCP headers
    # give a name to the bytes that follow them, so their length is part of the
    # parsing arithmetic and cannot be declared.
    '/wd4200',
  ]
endif

if get_option('ms_log_trace')
  cpp_args += [
    '-DMS_LOG_TRACE',
  ]
endif

if get_option('ms_log_file_line')
  cpp_args += [
    '-DMS_LOG_FILE_LINE',
  ]
endif

if get_option('ms_log_dev_level') > 0
  cpp_args += [
    '-DMS_LOG_DEV_LEVEL_DEFAULT=@0@'.format(get_option('ms_log_dev_level')),
  ]
endif

if get_option('ms_rtc_logger_rtp')
  cpp_args += [
    '-DMS_RTC_LOGGER_RTP',
  ]
endif

if get_option('ms_rtc_logger_send_burst')
  cpp_args += [
    '-DMS_RTC_LOGGER_SEND_BURST',
  ]
endif

if get_option('ms_dump_rtp_payload_descriptor')
  cpp_args += [
    '-DMS_DUMP_RTP_PAYLOAD_DESCRIPTOR',
  ]
endif

if get_option('ms_dump_rtp_shared_packet_memory_usage')
  cpp_args += [
    '-DMS_DUMP_RTP_SHARED_PACKET_MEMORY_USAGE',
  ]
endif

if get_option('ms_build_tests')
  cpp_args += [
    '-DMS_TEST',
    '-DMS_LOG_STD',
  ]
endif

if get_option('ms_build_fuzzer')
  cpp_args += [
    '-DMS_FUZZER',
    '-DMS_LOG_STD',
  ]
endif

cpp = meson.get_compiler('cpp')

# Ignoring the result of a [[nodiscard]] function is an error, not a warning.
if cpp.get_argument_syntax() == 'msvc'
  cpp_args += ['/we4834']
else
  cpp_args += ['-Werror=unused-result']
endif

# GCC 12, 13 and 14 report false positives of -Warray-bounds and
# -Wstringop-overflow (disabling only one of them makes the other one show up)
# when a std::vector copy (e.g. a one-byte vector passed by value) is inlined
# into a large function. They show up at -O1, -O2 and -O3 (not at -O0 nor -Os)
# and depend on the surrounding code, so no small snippet reproduces them.
# GCC 11 and 15 do not report them.
if cpp.get_id() == 'gcc' and cpp.version().version_compare('>=12') and cpp.version().version_compare('<15')
  cpp_args += [
    '-Wno-array-bounds',
    '-Wno-stringop-overflow',
  ]
endif

# Compiler warnings are errors in mediasoup targets only if ms_werror is
# enabled (never in subprojects). It is disabled by default so that a newer
# compiler that emits a new warning does not break the build of mediasoup in
# users' machines.
werror_override_options = get_option('ms_werror') ? ['werror=true'] : []

# MSVC has no system include directories, so as_system() on the dependencies
# below does nothing there. Instead, every header included with angle brackets
# is treated as external and its warnings are disabled.
if cpp.get_argument_syntax() == 'msvc'
  cpp_args += [
    '/external:anglebrackets',
    '/external:W0',
  ]
endif

# This is a workaround to define FLATBUFFERS_LOCALE_INDEPENDENT=0 outside
# flatbuffers project, which is needed in case the current arch doesn't support
# strtoll_l or strtoull_l (such as musl in Alpine Linux). Problem is that
# flatbuffers build system not only defines it for its own usage but also relies
# on it in its include/flatbuffers/util.h file, and if such a file is included
# by mediasoup source files (and it is included) build fails with "error:
# 'strtoull_l' was not declared in this scope".
# See issue: https://github.com/versatica/mediasoup/issues/1223
add_project_arguments('-DFLATBUFFERS_LOCALE_INDEPENDENT=@0@'.format(cpp.has_function('strtoull_l')), language: 'cpp')

common_sources = [
  'src/lib.cpp',
  'src/DepLibSRTP.cpp',
  'src/DepLibUV.cpp',
  'src/DepOpenSSL.cpp',
  'src/Logger.cpp',
  'src/MediaSoupErrors.cpp',
  'src/Settings.cpp',
  'src/Shared.cpp',
  'src/Worker.cpp',
  'src/Utils/BitReader.cpp',
  'src/Utils/BitWriter.cpp',
  'src/Utils/Bits.cpp',
  'src/Utils/Crypto.cpp',
  'src/Utils/File.cpp',
  'src/Utils/IP.cpp',
  'src/Utils/Number.cpp',
  'src/Utils/String.cpp',
  'src/handles/BackoffTimerHandle.cpp',
  'src/handles/SignalHandle.cpp',
  'src/handles/TcpConnectionHandle.cpp',
  'src/handles/TcpServerHandle.cpp',
  'src/handles/TimerHandle.cpp',
  'src/handles/UdpSocketHandle.cpp',
  'src/handles/UnixStreamSocketHandle.cpp',
  'src/channel/ChannelNotifier.cpp',
  'src/channel/ChannelRequest.cpp',
  'src/channel/ChannelMessageRegistrator.cpp',
  'src/channel/ChannelNotification.cpp',
  'src/channel/ChannelSocket.cpp',
  'src/RTC/ActiveSpeakerObserver.cpp',
  'src/RTC/AudioLevelObserver.cpp',
  'src/RTC/Consumer.cpp',
  'src/RTC/DataConsumer.cpp',
  'src/RTC/DataProducer.cpp',
  'src/RTC/DirectTransport.cpp',
  'src/RTC/DtlsTransport.cpp',
  'src/RTC/KeyFrameRequestManager.cpp',
  'src/RTC/NackGenerator.cpp',
  'src/RTC/PipeTransport.cpp',
  'src/RTC/PlainTransport.cpp',
  'src/RTC/PortManager.cpp',
  'src/RTC/Producer.cpp',
  'src/RTC/ProducerStreamManager.cpp',
  'src/RTC/RateCalculator.cpp',
  'src/RTC/RemoteCaptureTimeEstimator.cpp',
  'src/RTC/RemoteClockOffsetEstimator.cpp',
  'src/RTC/Router.cpp',
  'src/RTC/RtcLogger/RtpPacket.cpp',
  'src/RTC/RtcLogger/SendBurst.cpp',
  'src/RTC/RtpListener.cpp',
  'src/RTC/RtpObserver.cpp',
  'src/RTC/RttCalculator.cpp',
  'src/RTC/SctpListener.cpp',
  'src/RTC/SeqManager.cpp',
  'src/RTC/Serializable.cpp',
  'src/RTC/PipeProducerStreamManager.cpp',
  'src/RTC/SimpleProducerStreamManager.cpp',
  'src/RTC/SimulcastProducerStreamManager.cpp',
  'src/RTC/SrtpSession.cpp',
  'src/RTC/SubchannelsCodec.cpp',
  'src/RTC/SvcProducerStreamManager.cpp',
  'src/RTC/TcpConnection.cpp',
  'src/RTC/TcpServer.cpp',
  'src/RTC/Transport.cpp',
  'src/RTC/TransportTuple.cpp',
  'src/RTC/UdpSocket.cpp',
  'src/RTC/WebRtcServer.cpp',
  'src/RTC/WebRtcTransport.cpp',
  'src/RTC/BWE/AimdRateControl.cpp',
  'src/RTC/BWE/AlrDetector.cpp',
  'src/RTC/BWE/BitrateAllocator.cpp',
  'src/RTC/BWE/BitrateProber.cpp',
  'src/RTC/BWE/BitrateUtils.cpp',
  'src/RTC/BWE/BweTypes.cpp',
  'src/RTC/BWE/DelayBasedBwe.cpp',
  'src/RTC/BWE/FeedbackAdapter.cpp',
  'src/RTC/BWE/InterArrival.cpp',
  'src/RTC/BWE/InterArrivalDelta.cpp',
  'src/RTC/BWE/IntervalBudget.cpp',
  'src/RTC/BWE/LinkCapacityEstimator.cpp',
  'src/RTC/BWE/LossBasedController.cpp',
  'src/RTC/BWE/OveruseDetector.cpp',
  'src/RTC/BWE/OveruseEstimator.cpp',
  'src/RTC/BWE/ProbeBitrateEstimator.cpp',
  'src/RTC/BWE/ProbeController.cpp',
  'src/RTC/BWE/ProbePacketGenerator.cpp',
  'src/RTC/BWE/ProbingScheduler.cpp',
  'src/RTC/BWE/ReceiverTransportCongestionController.cpp',
  'src/RTC/BWE/RembGenerator.cpp',
  'src/RTC/BWE/SenderTransportCongestionController.cpp',
  'src/RTC/BWE/RemoteBitrateEstimatorAbsSendTime.cpp',
  'src/RTC/BWE/RobustThroughputEstimator.cpp',
  'src/RTC/BWE/SendPacketHistory.cpp',
  'src/RTC/BWE/TargetRateController.cpp',
  'src/RTC/BWE/TransportWideCcFeedbackGenerator.cpp',
  'src/RTC/BWE/TrendlineEstimator.cpp',
  'src/RTC/ICE/IceCandidate.cpp',
  'src/RTC/ICE/IceServer.cpp',
  'src/RTC/ICE/StunPacket.cpp',
  'src/RTC/RTP/Packet.cpp',
  'src/RTC/RTP/RetransmissionBuffer.cpp',
  'src/RTC/RTP/RtpStream.cpp',
  'src/RTC/RTP/RtpStreamRecv.cpp',
  'src/RTC/RTP/RtpStreamSend.cpp',
  'src/RTC/RTP/RtxStreamRecv.cpp',
  'src/RTC/RTP/PacketUtils.cpp',
  'src/RTC/RTP/Codecs/AV1.cpp',
  'src/RTC/RTP/Codecs/H264.cpp',
  'src/RTC/RTP/Codecs/Opus.cpp',
  'src/RTC/RTP/Codecs/VP8.cpp',
  'src/RTC/RTP/Codecs/VP9.cpp',
  'src/RTC/RTP/Codecs/DependencyDescriptor.cpp',
  'src/RTC/RTP/Codecs/DependencyDescriptorPayloadDescriptor.cpp',
  'src/RTC/RTP/rtpDictionaries/Parameters.cpp',
  'src/RTC/RTP/rtpDictionaries/RtcpFeedback.cpp',
  'src/RTC/RTP/rtpDictionaries/RtcpParameters.cpp',
  'src/RTC/RTP/rtpDictionaries/RtpCodecMimeType.cpp',
  'src/RTC/RTP/rtpDictionaries/RtpCodecParameters.cpp',
  'src/RTC/RTP/rtpDictionaries/RtpEncodingParameters.cpp',
  'src/RTC/RTP/rtpDictionaries/RtpHeaderExtensionParameters.cpp',
  'src/RTC/RTP/rtpDictionaries/RtpHeaderExtensionUri.cpp',
  'src/RTC/RTP/rtpDictionaries/RtpParameters.cpp',
  'src/RTC/RTP/rtpDictionaries/RtpRtxParameters.cpp',
  'src/RTC/RTCP/packet/CompoundPacket.cpp',
  'src/RTC/RTCP/packet/Packet.cpp',
  'src/RTC/RTCP/packet/AnyFeedbackPacket.cpp',
  'src/RTC/RTCP/packet/AnyPayloadSpecificFeedbackPacket.cpp',
  'src/RTC/RTCP/packet/AnyReportPacket.cpp',
  'src/RTC/RTCP/packet/AnyTransportLayerFeedbackPacket.cpp',
  'src/RTC/RTCP/packet/ByePacket.cpp',
  'src/RTC/RTCP/packet/FirPacket.cpp',
  'src/RTC/RTCP/packet/NackPacket.cpp',
  'src/RTC/RTCP/packet/PliPacket.cpp',
  'src/RTC/RTCP/packet/ReceiverReportPacket.cpp',
  'src/RTC/RTCP/packet/RembPacket.cpp',
  'src/RTC/RTCP/packet/SdesPacket.cpp',
  'src/RTC/RTCP/packet/SenderReportPacket.cpp',
  'src/RTC/RTCP/packet/TransportWideCcPacket.cpp',
  'src/RTC/RTCP/packet/UnknownPacket.cpp',
  'src/RTC/RTCP/packet/UnknownPayloadSpecificFeedbackPacket.cpp',
  'src/RTC/RTCP/packet/UnknownTransportLayerFeedbackPacket.cpp',
  'src/RTC/RTCP/packet/XrPacket.cpp',
  'src/RTC/RTCP/packet/ExtendedReport.cpp',
  'src/RTC/RTCP/packet/extendedReports/DlrrExtendedReport.cpp',
  'src/RTC/RTCP/packet/extendedReports/RrtExtendedReport.cpp',
  'src/RTC/RTCP/packet/extendedReports/UnknownExtendedReport.cpp',
  'src/RTC/SCTP/association/Association.cpp',
  'src/RTC/SCTP/association/AssociationListenerDeferrer.cpp',
  'src/RTC/SCTP/association/Capabilities.cpp',
  'src/RTC/SCTP/association/HeartbeatHandler.cpp',
  'src/RTC/SCTP/association/NegotiatedCapabilities.cpp',
  'src/RTC/SCTP/association/PacketSender.cpp',
  'src/RTC/SCTP/association/StateCookie.cpp',
  'src/RTC/SCTP/association/StreamResetHandler.cpp',
  'src/RTC/SCTP/association/TransmissionControlBlock.cpp',
  'src/RTC/SCTP/rx/DataTracker.cpp',
  'src/RTC/SCTP/rx/InterleavedReassemblyStreams.cpp',
  'src/RTC/SCTP/rx/ReassemblyQueue.cpp',
  'src/RTC/SCTP/rx/TraditionalReassemblyStreams.cpp',
  'src/RTC/SCTP/tx/OutstandingData.cpp',
  'src/RTC/SCTP/tx/RetransmissionErrorCounter.cpp',
  'src/RTC/SCTP/tx/RetransmissionQueue.cpp',
  'src/RTC/SCTP/tx/RetransmissionTimeout.cpp',
  'src/RTC/SCTP/tx/RoundRobinSendQueue.cpp',
  'src/RTC/SCTP/tx/StreamScheduler.cpp',
  'src/RTC/SCTP/packet/Packet.cpp',
  'src/RTC/SCTP/packet/TLV.cpp',
  'src/RTC/SCTP/packet/UserData.cpp',
  'src/RTC/SCTP/packet/Chunk.cpp',
  'src/RTC/SCTP/packet/chunks/AnyDataChunk.cpp',
  'src/RTC/SCTP/packet/chunks/DataChunk.cpp',
  'src/RTC/SCTP/packet/chunks/InitChunk.cpp',
  'src/RTC/SCTP/packet/chunks/InitAckChunk.cpp',
  'src/RTC/SCTP/packet/chunks/SackChunk.cpp',
  'src/RTC/SCTP/packet/chunks/HeartbeatRequestChunk.cpp',
  'src/RTC/SCTP/packet/chunks/HeartbeatAckChunk.cpp',
  'src/RTC/SCTP/packet/chunks/AbortAssociationChunk.cpp',
  'src/RTC/SCTP/packet/chunks/ShutdownChunk.cpp',
  'src/RTC/SCTP/packet/chunks/ShutdownAckChunk.cpp',
  'src/RTC/SCTP/packet/chunks/OperationErrorChunk.cpp',
  'src/RTC/SCTP/packet/chunks/CookieEchoChunk.cpp',
  'src/RTC/SCTP/packet/chunks/CookieAckChunk.cpp',
  'src/RTC/SCTP/packet/chunks/ShutdownCompleteChunk.cpp',
  'src/RTC/SCTP/packet/chunks/ForwardTsnChunk.cpp',
  'src/RTC/SCTP/packet/chunks/ReConfigChunk.cpp',
  'src/RTC/SCTP/packet/chunks/IDataChunk.cpp',
  'src/RTC/SCTP/packet/chunks/IForwardTsnChunk.cpp',
  'src/RTC/SCTP/packet/chunks/UnknownChunk.cpp',
  'src/RTC/SCTP/packet/Parameter.cpp',
  'src/RTC/SCTP/packet/parameters/HeartbeatInfoParameter.cpp',
  'src/RTC/SCTP/packet/parameters/IPv4AddressParameter.cpp',
  'src/RTC/SCTP/packet/parameters/IPv6AddressParameter.cpp',
  'src/RTC/SCTP/packet/parameters/StateCookieParameter.cpp',
  'src/RTC/SCTP/packet/parameters/UnrecognizedParameterParameter.cpp',
  'src/RTC/SCTP/packet/parameters/CookiePreservativeParameter.cpp',
  'src/RTC/SCTP/packet/parameters/SupportedAddressTypesParameter.cpp',
  'src/RTC/SCTP/packet/parameters/ForwardTsnSupportedParameter.cpp',
  'src/RTC/SCTP/packet/parameters/SupportedExtensionsParameter.cpp',
  'src/RTC/SCTP/packet/parameters/OutgoingSsnResetRequestParameter.cpp',
  'src/RTC/SCTP/packet/parameters/IncomingSsnResetRequestParameter.cpp',
  'src/RTC/SCTP/packet/parameters/SsnTsnResetRequestParameter.cpp',
  'src/RTC/SCTP/packet/parameters/ReconfigurationResponseParameter.cpp',
  'src/RTC/SCTP/packet/parameters/AddOutgoingStreamsRequestParameter.cpp',
  'src/RTC/SCTP/packet/parameters/AddIncomingStreamsRequestParameter.cpp',
  'src/RTC/SCTP/packet/parameters/ZeroChecksumAcceptableParameter.cpp',
  'src/RTC/SCTP/packet/parameters/UnknownParameter.cpp',
  'src/RTC/SCTP/packet/ErrorCause.cpp',
  'src/RTC/SCTP/packet/errorCauses/InvalidStreamIdentifierErrorCause.cpp',
  'src/RTC/SCTP/packet/errorCauses/MissingMandatoryParameterErrorCause.cpp',
  'src/RTC/SCTP/packet/errorCauses/StaleCookieErrorCause.cpp',
  'src/RTC/SCTP/packet/errorCauses/OutOfResourceErrorCause.cpp',
  'src/RTC/SCTP/packet/errorCauses/UnresolvableAddressErrorCause.cpp',
  'src/RTC/SCTP/packet/errorCauses/UnrecognizedChunkTypeErrorCause.cpp',
  'src/RTC/SCTP/packet/errorCauses/InvalidMandatoryParameterErrorCause.cpp',
  'src/RTC/SCTP/packet/errorCauses/UnrecognizedParametersErrorCause.cpp',
  'src/RTC/SCTP/packet/errorCauses/NoUserDataErrorCause.cpp',
  'src/RTC/SCTP/packet/errorCauses/CookieReceivedWhileShuttingDownErrorCause.cpp',
  'src/RTC/SCTP/packet/errorCauses/RestartOfAnAssociationWithNewAddressesErrorCause.cpp',
  'src/RTC/SCTP/packet/errorCauses/UserInitiatedAbortErrorCause.cpp',
  'src/RTC/SCTP/packet/errorCauses/ProtocolViolationErrorCause.cpp',
  'src/RTC/SCTP/packet/errorCauses/UnknownErrorCause.cpp',
  'src/RTC/SCTP/public/AssociationMetrics.cpp',
  'src/RTC/SCTP/public/SctpOptions.cpp',
  'src/RTC/SCTP/public/Message.cpp',
  'src/RTC/SCTP/sctpDictionaries/SctpStreamParameters.cpp',
]

libuv_proj = subproject(
  'libuv',
  default_options: [
    'warning_level=0',
    'build_tests=false',
    'build_benchmarks=false',
  ],
)

openssl_proj = subproject(
  'openssl',
  default_options: [
    'warning_level=0',
  ],
)

libsrtp3_proj = subproject(
  'libsrtp3',
  default_options: [
    'warning_level=0',
    'crypto-library=openssl',
    'crypto-library-kdf=disabled',
    'tests=disabled',
  ],
)

ankerl_unordered_dense_dep = dependency('unordered_dense')

flatbuffers_proj = subproject(
  'flatbuffers',
  default_options: [
    'warning_level=0',
  ],
)

# flatbuffers schemas subdirectory.
subdir('fbs')

# Dependencies are marked with as_system() so that their headers are included
# as system headers. Otherwise warnings in them would be reported when
# compiling mediasoup files and would make the build fail when ms_werror is
# enabled. as_system() does not reach the dependencies nested in a dependency,
# so OpenSSL is added through libcrypto_dep and libssl_dep, which declare its
# include directories, rather than openssl_dep.
dependencies = [
  libuv_proj.get_variable('libuv_dep').as_system(),
  openssl_proj.get_variable('libcrypto_dep').as_system(),
  openssl_proj.get_variable('libssl_dep').as_system(),
  libsrtp3_proj.get_variable('libsrtp3_dep').as_system(),
  ankerl_unordered_dense_dep.as_system(),
  flatbuffers_proj.get_variable('flatbuffers_dep').as_system(),
  flatbuffers_generator_dep.as_system(),
]

link_whole = [
  libuv_proj.get_variable('libuv'),
  openssl_proj.get_variable('libcrypto_lib'),
  openssl_proj.get_variable('libssl_lib'),
  libsrtp3_proj.get_variable('libsrtp3'),
  flatbuffers_proj.get_variable('flatbuffers_lib'),
]

if host_machine.system() == 'windows'
  wingetopt_proj = subproject(
    'wingetopt',
    default_options: [
      'warning_level=0',
    ],
  )

  dependencies += [
    wingetopt_proj.get_variable('wingetopt_dep').as_system(),
  ]
  link_whole += [
    wingetopt_proj.get_variable('wingetopt_lib'),
  ]
endif

if get_option('ms_build_tests')
  catch2_proj = subproject(
    'catch2',
    default_options: [
      'warning_level=0',
    ],
  )

  dependencies += [
    catch2_proj.get_variable('catch2_dep').as_system(),
  ]
endif

libmediasoup_worker = library(
  'libmediasoup-worker',
  name_prefix: '',
  build_by_default: false,
  install: true,
  install_tag: 'libmediasoup-worker',
  dependencies: dependencies,
  sources: common_sources,
  include_directories: include_directories('include'),
  cpp_args: cpp_args,
  link_whole: link_whole,
  override_options: werror_override_options,
)

executable(
  'mediasoup-worker',
  build_by_default: true,
  install: true,
  install_tag: 'mediasoup-worker',
  dependencies: dependencies,
  sources: common_sources + ['src/main.cpp'],
  include_directories: include_directories('include'),
  cpp_args: cpp_args + ['-DMS_EXECUTABLE'],
  override_options: werror_override_options,
)

mock_sources = [
  'mocks/src/MockShared.cpp',
  'mocks/src/handles/MockBackoffTimerHandle.cpp',
  'mocks/src/handles/MockTimerHandle.cpp',
  'mocks/src/channel/MockChannelMessageRegistrator.cpp',
  'mocks/src/RTC/SCTP/association/MockTransmissionControlBlockContext.cpp',
]

test_sources = [
  'test/src/tests.cpp',
  'test/src/testHelpers.cpp',
  'test/src/TestDepLibUV.cpp',
  'test/src/RTC/TestConsumer.cpp',
  'test/src/RTC/TestDtlsTransport.cpp',
  'test/src/RTC/TestPipeProducerStreamManager.cpp',
  'test/src/RTC/TestSimpleProducerStreamManager.cpp',
  'test/src/RTC/TestSimulcastProducerStreamManager.cpp',
  'test/src/RTC/TestSrtpSession.cpp',
  'test/src/RTC/TestSvcProducerStreamManager.cpp',
  'test/src/RTC/TestKeyFrameRequestManager.cpp',
  'test/src/RTC/TestNackGenerator.cpp',
  'test/src/RTC/TestPortManager.cpp',
  'test/src/RTC/TestRateCalculator.cpp',
  'test/src/RTC/TestRemoteCaptureTimeEstimator.cpp',
  'test/src/RTC/TestRemoteClockOffsetEstimator.cpp',
  'test/src/RTC/TestRttCalculator.cpp',
  'test/src/RTC/TestSeqManager.cpp',
  'test/src/RTC/TestSubchannelsCodec.cpp',
  'test/src/RTC/TestTransport.cpp',
  'test/src/RTC/TestTransportTuple.cpp',
  'test/src/RTC/BWE/helpers/LinkSimulator.cpp',
  'test/src/RTC/BWE/helpers/RemoteBitrateEstimatorAbsSendTimeTestHelper.cpp',
  'test/src/RTC/BWE/TestAimdRateControl.cpp',
  'test/src/RTC/BWE/TestAlrDetector.cpp',
  'test/src/RTC/BWE/TestBitrateAllocator.cpp',
  'test/src/RTC/BWE/TestBitrateProber.cpp',
  'test/src/RTC/BWE/TestBitrateUtils.cpp',
  'test/src/RTC/BWE/TestDelayBasedBwe.cpp',
  'test/src/RTC/BWE/TestFeedbackAdapter.cpp',
  'test/src/RTC/BWE/TestInterArrival.cpp',
  'test/src/RTC/BWE/TestInterArrivalDelta.cpp',
  'test/src/RTC/BWE/TestIntervalBudget.cpp',
  'test/src/RTC/BWE/TestLinkCapacityEstimator.cpp',
  'test/src/RTC/BWE/TestLossBasedController.cpp',
  'test/src/RTC/BWE/TestOveruseDetector.cpp',
  'test/src/RTC/BWE/TestProbeBitrateEstimator.cpp',
  'test/src/RTC/BWE/TestProbeController.cpp',
  'test/src/RTC/BWE/TestProbePacketGenerator.cpp',
  'test/src/RTC/BWE/TestProbingScheduler.cpp',
  'test/src/RTC/BWE/TestReceiverTransportCongestionController.cpp',
  'test/src/RTC/BWE/TestRembGenerator.cpp',
  'test/src/RTC/BWE/TestSenderTransportCongestionController.cpp',
  'test/src/RTC/BWE/TestRemoteBitrateEstimatorAbsSendTime.cpp',
  'test/src/RTC/BWE/TestRobustThroughputEstimator.cpp',
  'test/src/RTC/BWE/TestSendPacketHistory.cpp',
  'test/src/RTC/BWE/TestTargetRateController.cpp',
  'test/src/RTC/BWE/TestTransportWideCcFeedbackGenerator.cpp',
  'test/src/RTC/BWE/TestTrendlineEstimator.cpp',
  'test/src/RTC/ICE/iceCommon.cpp',
  'test/src/RTC/ICE/TestIceServer.cpp',
  'test/src/RTC/ICE/TestStunPacket.cpp',
  'test/src/RTC/RTP/rtpCommon.cpp',
  'test/src/RTC/RTP/TestEgressRewrite.cpp',
  'test/src/RTC/RTP/TestPacket.cpp',
  'test/src/RTC/RTP/TestRetransmissionBuffer.cpp',
  'test/src/RTC/RTP/TestRtpStreamSend.cpp',
  'test/src/RTC/RTP/TestRtpStreamRecv.cpp',
  'test/src/RTC/RTP/TestPacketUtils.cpp',
  'test/src/RTC/RTP/Codecs/TestAV1.cpp',
  'test/src/RTC/RTP/Codecs/TestDependencyDescriptorPayloadDescriptor.cpp',
  'test/src/RTC/RTP/Codecs/TestH264.cpp',
  'test/src/RTC/RTP/Codecs/TestPictureIdUnwrapper.cpp',
  'test/src/RTC/RTP/Codecs/TestVP8.cpp',
  'test/src/RTC/RTP/Codecs/TestVP9.cpp',
  'test/src/RTC/RTP/Codecs/TestDependencyDescriptor.cpp',
  'test/src/RTC/RTP/rtpDictionaries/TestParameters.cpp',
  'test/src/RTC/RTP/rtpDictionaries/TestRtpEncodingParameters.cpp',
  'test/src/RTC/RTCP/rtcpCommon.cpp',
  'test/src/RTC/RTCP/packet/TestCompoundPacket.cpp',
  'test/src/RTC/RTCP/packet/TestByePacket.cpp',
  'test/src/RTC/RTCP/packet/TestFirPacket.cpp',
  'test/src/RTC/RTCP/packet/TestNackPacket.cpp',
  'test/src/RTC/RTCP/packet/TestPliPacket.cpp',
  'test/src/RTC/RTCP/packet/TestReceiverReportPacket.cpp',
  'test/src/RTC/RTCP/packet/TestRembPacket.cpp',
  'test/src/RTC/RTCP/packet/TestSdesPacket.cpp',
  'test/src/RTC/RTCP/packet/TestSenderReportPacket.cpp',
  'test/src/RTC/RTCP/packet/TestTransportWideCcPacket.cpp',
  'test/src/RTC/RTCP/packet/TestUnknownPacket.cpp',
  'test/src/RTC/RTCP/packet/TestUnknownPayloadSpecificFeedbackPacket.cpp',
  'test/src/RTC/RTCP/packet/TestUnknownTransportLayerFeedbackPacket.cpp',
  'test/src/RTC/RTCP/packet/TestXrPacket.cpp',
  'test/src/RTC/RTCP/packet/extendedReports/TestDlrrExtendedReport.cpp',
  'test/src/RTC/RTCP/packet/extendedReports/TestRrtExtendedReport.cpp',
  'test/src/RTC/RTCP/packet/extendedReports/TestUnknownExtendedReport.cpp',
  'test/src/RTC/SCTP/sctpCommon.cpp',
  'test/src/RTC/SCTP/association/TestAssociation.cpp',
  'test/src/RTC/SCTP/association/TestCapabilities.cpp',
  'test/src/RTC/SCTP/association/TestHeartbeatHandler.cpp',
  'test/src/RTC/SCTP/association/TestNegotiatedCapabilities.cpp',
  'test/src/RTC/SCTP/association/TestPacketSender.cpp',
  'test/src/RTC/SCTP/association/TestStateCookie.cpp',
  'test/src/RTC/SCTP/association/TestStreamResetHandler.cpp',
  'test/src/RTC/SCTP/association/TestTransmissionControlBlock.cpp',
  'test/src/RTC/SCTP/rx/TestDataTracker.cpp',
  'test/src/RTC/SCTP/rx/TestInterleavedReassemblyStreams.cpp',
  'test/src/RTC/SCTP/rx/TestReassemblyQueue.cpp',
  'test/src/RTC/SCTP/rx/TestTraditionalReassemblyStreams.cpp',
  'test/src/RTC/SCTP/tx/TestOutstandingData.cpp',
  'test/src/RTC/SCTP/tx/TestRetransmissionErrorCounter.cpp',
  'test/src/RTC/SCTP/tx/TestRetransmissionQueue.cpp',
  'test/src/RTC/SCTP/tx/TestRetransmissionTimeout.cpp',
  'test/src/RTC/SCTP/tx/TestRoundRobinSendQueue.cpp',
  'test/src/RTC/SCTP/tx/TestOutstandingData.cpp',
  'test/src/RTC/SCTP/tx/TestStreamScheduler.cpp',
  'test/src/RTC/SCTP/packet/TestPacket.cpp',
  'test/src/RTC/SCTP/packet/TestChunk.cpp',
  'test/src/RTC/SCTP/packet/TestParameter.cpp',
  'test/src/RTC/SCTP/packet/TestErrorCause.cpp',
  'test/src/RTC/SCTP/packet/chunks/TestDataChunk.cpp',
  'test/src/RTC/SCTP/packet/chunks/TestInitChunk.cpp',
  'test/src/RTC/SCTP/packet/chunks/TestInitAckChunk.cpp',
  'test/src/RTC/SCTP/packet/chunks/TestSackChunk.cpp',
  'test/src/RTC/SCTP/packet/chunks/TestHeartbeatRequestChunk.cpp',
  'test/src/RTC/SCTP/packet/chunks/TestHeartbeatAckChunk.cpp',
  'test/src/RTC/SCTP/packet/chunks/TestAbortAssociationChunk.cpp',
  'test/src/RTC/SCTP/packet/chunks/TestShutdownChunk.cpp',
  'test/src/RTC/SCTP/packet/chunks/TestShutdownAckChunk.cpp',
  'test/src/RTC/SCTP/packet/chunks/TestOperationErrorChunk.cpp',
  'test/src/RTC/SCTP/packet/chunks/TestCookieEchoChunk.cpp',
  'test/src/RTC/SCTP/packet/chunks/TestCookieAckChunk.cpp',
  'test/src/RTC/SCTP/packet/chunks/TestShutdownCompleteChunk.cpp',
  'test/src/RTC/SCTP/packet/chunks/TestForwardTsnChunk.cpp',
  'test/src/RTC/SCTP/packet/chunks/TestReConfigChunk.cpp',
  'test/src/RTC/SCTP/packet/chunks/TestIDataChunk.cpp',
  'test/src/RTC/SCTP/packet/chunks/TestIForwardTsnChunk.cpp',
  'test/src/RTC/SCTP/packet/chunks/TestUnknownChunk.cpp',
  'test/src/RTC/SCTP/packet/parameters/TestHeartbeatInfoParameter.cpp',
  'test/src/RTC/SCTP/packet/parameters/TestIPv4AddressParameter.cpp',
  'test/src/RTC/SCTP/packet/parameters/TestIPv6AddressParameter.cpp',
  'test/src/RTC/SCTP/packet/parameters/TestStateCookieParameter.cpp',
  'test/src/RTC/SCTP/packet/parameters/TestUnrecognizedParameterParameter.cpp',
  'test/src/RTC/SCTP/packet/parameters/TestCookiePreservativeParameter.cpp',
  'test/src/RTC/SCTP/packet/parameters/TestSupportedAddressTypesParameter.cpp',
  'test/src/RTC/SCTP/packet/parameters/TestForwardTsnSupportedParameter.cpp',
  'test/src/RTC/SCTP/packet/parameters/TestSupportedExtensionsParameter.cpp',
  'test/src/RTC/SCTP/packet/parameters/TestOutgoingSsnResetRequestParameter.cpp',
  'test/src/RTC/SCTP/packet/parameters/TestIncomingSsnResetRequestParameter.cpp',
  'test/src/RTC/SCTP/packet/parameters/TestSsnTsnResetRequestParameter.cpp',
  'test/src/RTC/SCTP/packet/parameters/TestReconfigurationResponseParameter.cpp',
  'test/src/RTC/SCTP/packet/parameters/TestAddOutgoingStreamsRequestParameter.cpp',
  'test/src/RTC/SCTP/packet/parameters/TestAddIncomingStreamsRequestParameter.cpp',
  'test/src/RTC/SCTP/packet/parameters/TestZeroChecksumAcceptableParameter.cpp',
  'test/src/RTC/SCTP/packet/parameters/TestUnknownParameter.cpp',
  'test/src/RTC/SCTP/packet/errorCauses/TestInvalidStreamIdentifierErrorCause.cpp',
  'test/src/RTC/SCTP/packet/errorCauses/TestMissingMandatoryParameterErrorCause.cpp',
  'test/src/RTC/SCTP/packet/errorCauses/TestStaleCookieErrorCause.cpp',
  'test/src/RTC/SCTP/packet/errorCauses/TestOutOfResourceErrorCause.cpp',
  'test/src/RTC/SCTP/packet/errorCauses/TestUnresolvableAddressErrorCause.cpp',
  'test/src/RTC/SCTP/packet/errorCauses/TestUnrecognizedChunkTypeErrorCause.cpp',
  'test/src/RTC/SCTP/packet/errorCauses/TestInvalidMandatoryParameterErrorCause.cpp',
  'test/src/RTC/SCTP/packet/errorCauses/TestUnrecognizedParametersErrorCause.cpp',
  'test/src/RTC/SCTP/packet/errorCauses/TestNoUserDataErrorCause.cpp',
  'test/src/RTC/SCTP/packet/errorCauses/TestCookieReceivedWhileShuttingDownErrorCause.cpp',
  'test/src/RTC/SCTP/packet/errorCauses/TestRestartOfAnAssociationWithNewAddressesErrorCause.cpp',
  'test/src/RTC/SCTP/packet/errorCauses/TestUserInitiatedAbortErrorCause.cpp',
  'test/src/RTC/SCTP/packet/errorCauses/TestProtocolViolationErrorCause.cpp',
  'test/src/RTC/SCTP/packet/errorCauses/TestUnknownErrorCause.cpp',
  'test/src/Utils/TestBitReader.cpp',
  'test/src/Utils/TestBitWriter.cpp',
  'test/src/Utils/TestBits.cpp',
  'test/src/Utils/TestByte.cpp',
  'test/src/Utils/TestCrypto.cpp',
  'test/src/Utils/TestIP.cpp',
  'test/src/Utils/TestNumber.cpp',
  'test/src/Utils/TestString.cpp',
  'test/src/Utils/TestTime.cpp',
  'test/src/Utils/TestUnwrappedSequenceNumber.cpp',
]

if get_option('ms_build_tests')
  mediasoup_worker_test = executable(
    'mediasoup-worker-test',
    build_by_default: false,
    install: true,
    install_tag: 'mediasoup-worker-test',
    dependencies: dependencies,
    sources: common_sources + test_sources + mock_sources,
    include_directories: include_directories('include'),
    cpp_args: cpp_args,
    override_options: werror_override_options,
  )

  test(
    'mediasoup-worker-test',
    mediasoup_worker_test,
    workdir: meson.project_source_root(),
  )

  mediasoup_worker_test_asan_address = executable(
    'mediasoup-worker-test-asan-address',
    build_by_default: false,
    install: true,
    install_tag: 'mediasoup-worker-test-asan-address',
    dependencies: dependencies,
    sources: common_sources + test_sources + mock_sources,
    include_directories: include_directories('include'),
    cpp_args: cpp_args + [
      '-g',
      '-O3',
      '-fno-omit-frame-pointer',
      '-fsanitize=address',
    ],
    link_args: [
      '-fsanitize=address',
    ],
    override_options: werror_override_options,
  )

  test(
    'mediasoup-worker-test-asan-address',
    mediasoup_worker_test_asan_address,
    workdir: meson.project_source_root(),
  )

  mediasoup_worker_test_asan_undefined = executable(
    'mediasoup-worker-test-asan-undefined',
    build_by_default: false,
    install: true,
    install_tag: 'mediasoup-worker-test-asan-undefined',
    dependencies: dependencies,
    sources: common_sources + test_sources + mock_sources,
    include_directories: include_directories('include'),
    cpp_args: cpp_args + [
      '-g',
      '-O3',
      '-fno-omit-frame-pointer',
      '-fsanitize=undefined',
    ],
    link_args: [
      '-fsanitize=undefined',
    ],
    override_options: werror_override_options,
  )

  test(
    'mediasoup-worker-test-asan-undefined',
    mediasoup_worker_test_asan_undefined,
    workdir: meson.project_source_root(),
  )
endif

fuzzer_sources = [
  'fuzzer/src/fuzzer.cpp',
  'fuzzer/src/FuzzerUtils.cpp',
  'fuzzer/src/RTC/FuzzerDtlsTransport.cpp',
  'fuzzer/src/RTC/FuzzerRateCalculator.cpp',
  'fuzzer/src/RTC/FuzzerSeqManager.cpp',
  'fuzzer/src/RTC/ICE/FuzzerStunPacket.cpp',
  'fuzzer/src/RTC/RTP/FuzzerPacket.cpp',
  'fuzzer/src/RTC/RTP/FuzzerRetransmissionBuffer.cpp',
  'fuzzer/src/RTC/RTP/FuzzerRtpStreamSend.cpp',
  'fuzzer/src/RTC/RTP/Codecs/FuzzerOpus.cpp',
  'fuzzer/src/RTC/RTP/Codecs/FuzzerH264.cpp',
  'fuzzer/src/RTC/RTP/Codecs/FuzzerVP8.cpp',
  'fuzzer/src/RTC/RTP/Codecs/FuzzerVP9.cpp',
  'fuzzer/src/RTC/RTP/Codecs/FuzzerDependencyDescriptor.cpp',
  'fuzzer/src/RTC/RTCP/packet/FuzzerByePacket.cpp',
  'fuzzer/src/RTC/RTCP/packet/FuzzerCompoundPacket.cpp',
  'fuzzer/src/RTC/RTCP/packet/FuzzerFirPacket.cpp',
  'fuzzer/src/RTC/RTCP/packet/FuzzerNackPacket.cpp',
  'fuzzer/src/RTC/RTCP/packet/FuzzerPliPacket.cpp',
  'fuzzer/src/RTC/RTCP/packet/FuzzerReceiverReportPacket.cpp',
  'fuzzer/src/RTC/RTCP/packet/FuzzerRembPacket.cpp',
  'fuzzer/src/RTC/RTCP/packet/FuzzerSdesPacket.cpp',
  'fuzzer/src/RTC/RTCP/packet/FuzzerSenderReportPacket.cpp',
  'fuzzer/src/RTC/RTCP/packet/FuzzerTransportWideCcPacket.cpp',
  'fuzzer/src/RTC/RTCP/packet/FuzzerUnknownPacket.cpp',
  'fuzzer/src/RTC/RTCP/packet/FuzzerUnknownPayloadSpecificFeedbackPacket.cpp',
  'fuzzer/src/RTC/RTCP/packet/FuzzerUnknownTransportLayerFeedbackPacket.cpp',
  'fuzzer/src/RTC/RTCP/packet/FuzzerXrPacket.cpp',
  'fuzzer/src/RTC/RTCP/packet/extendedReports/FuzzerDlrrExtendedReport.cpp',
  'fuzzer/src/RTC/RTCP/packet/extendedReports/FuzzerRrtExtendedReport.cpp',
  'fuzzer/src/RTC/RTCP/packet/extendedReports/FuzzerUnknownExtendedReport.cpp',
  'fuzzer/src/RTC/SCTP/association/FuzzerStateCookie.cpp',
  'fuzzer/src/RTC/SCTP/packet/FuzzerPacket.cpp',
  'fuzzer/src/RTC/SCTP/packet/chunks/FuzzerAbortAssociationChunk.cpp',
  'fuzzer/src/RTC/SCTP/packet/chunks/FuzzerCookieAckChunk.cpp',
  'fuzzer/src/RTC/SCTP/packet/chunks/FuzzerCookieEchoChunk.cpp',
  'fuzzer/src/RTC/SCTP/packet/chunks/FuzzerDataChunk.cpp',
  'fuzzer/src/RTC/SCTP/packet/chunks/FuzzerForwardTsnChunk.cpp',
  'fuzzer/src/RTC/SCTP/packet/chunks/FuzzerHeartbeatAckChunk.cpp',
  'fuzzer/src/RTC/SCTP/packet/chunks/FuzzerHeartbeatRequestChunk.cpp',
  'fuzzer/src/RTC/SCTP/packet/chunks/FuzzerIDataChunk.cpp',
  'fuzzer/src/RTC/SCTP/packet/chunks/FuzzerIForwardTsnChunk.cpp',
  'fuzzer/src/RTC/SCTP/packet/chunks/FuzzerInitAckChunk.cpp',
  'fuzzer/src/RTC/SCTP/packet/chunks/FuzzerInitChunk.cpp',
  'fuzzer/src/RTC/SCTP/packet/chunks/FuzzerOperationErrorChunk.cpp',
  'fuzzer/src/RTC/SCTP/packet/chunks/FuzzerReConfigChunk.cpp',
  'fuzzer/src/RTC/SCTP/packet/chunks/FuzzerSackChunk.cpp',
  'fuzzer/src/RTC/SCTP/packet/chunks/FuzzerShutdownAckChunk.cpp',
  'fuzzer/src/RTC/SCTP/packet/chunks/FuzzerShutdownChunk.cpp',
  'fuzzer/src/RTC/SCTP/packet/chunks/FuzzerShutdownCompleteChunk.cpp',
  'fuzzer/src/RTC/SCTP/packet/chunks/FuzzerUnknownChunk.cpp',
  'fuzzer/src/RTC/SCTP/packet/errorCauses/FuzzerCookieReceivedWhileShuttingDownErrorCause.cpp',
  'fuzzer/src/RTC/SCTP/packet/errorCauses/FuzzerInvalidMandatoryParameterErrorCause.cpp',
  'fuzzer/src/RTC/SCTP/packet/errorCauses/FuzzerInvalidStreamIdentifierErrorCause.cpp',
  'fuzzer/src/RTC/SCTP/packet/errorCauses/FuzzerMissingMandatoryParameterErrorCause.cpp',
  'fuzzer/src/RTC/SCTP/packet/errorCauses/FuzzerNoUserDataErrorCause.cpp',
  'fuzzer/src/RTC/SCTP/packet/errorCauses/FuzzerOutOfResourceErrorCause.cpp',
  'fuzzer/src/RTC/SCTP/packet/errorCauses/FuzzerProtocolViolationErrorCause.cpp',
  'fuzzer/src/RTC/SCTP/packet/errorCauses/FuzzerRestartOfAnAssociationWithNewAddressesErrorCause.cpp',
  'fuzzer/src/RTC/SCTP/packet/errorCauses/FuzzerStaleCookieErrorCause.cpp',
  'fuzzer/src/RTC/SCTP/packet/errorCauses/FuzzerUnknownErrorCause.cpp',
  'fuzzer/src/RTC/SCTP/packet/errorCauses/FuzzerUnrecognizedChunkTypeErrorCause.cpp',
  'fuzzer/src/RTC/SCTP/packet/errorCauses/FuzzerUnrecognizedParametersErrorCause.cpp',
  'fuzzer/src/RTC/SCTP/packet/errorCauses/FuzzerUnresolvableAddressErrorCause.cpp',
  'fuzzer/src/RTC/SCTP/packet/errorCauses/FuzzerUserInitiatedAbortErrorCause.cpp',
  'fuzzer/src/RTC/SCTP/packet/parameters/FuzzerAddIncomingStreamsRequestParameter.cpp',
  'fuzzer/src/RTC/SCTP/packet/parameters/FuzzerAddOutgoingStreamsRequestParameter.cpp',
  'fuzzer/src/RTC/SCTP/packet/parameters/FuzzerCookiePreservativeParameter.cpp',
  'fuzzer/src/RTC/SCTP/packet/parameters/FuzzerForwardTsnSupportedParameter.cpp',
  'fuzzer/src/RTC/SCTP/packet/parameters/FuzzerHeartbeatInfoParameter.cpp',
  'fuzzer/src/RTC/SCTP/packet/parameters/FuzzerIPv4AddressParameter.cpp',
  'fuzzer/src/RTC/SCTP/packet/parameters/FuzzerIPv6AddressParameter.cpp',
  'fuzzer/src/RTC/SCTP/packet/parameters/FuzzerIncomingSsnResetRequestParameter.cpp',
  'fuzzer/src/RTC/SCTP/packet/parameters/FuzzerOutgoingSsnResetRequestParameter.cpp',
  'fuzzer/src/RTC/SCTP/packet/parameters/FuzzerReconfigurationResponseParameter.cpp',
  'fuzzer/src/RTC/SCTP/packet/parameters/FuzzerSsnTsnResetRequestParameter.cpp',
  'fuzzer/src/RTC/SCTP/packet/parameters/FuzzerStateCookieParameter.cpp',
  'fuzzer/src/RTC/SCTP/packet/parameters/FuzzerSupportedAddressTypesParameter.cpp',
  'fuzzer/src/RTC/SCTP/packet/parameters/FuzzerSupportedExtensionsParameter.cpp',
  'fuzzer/src/RTC/SCTP/packet/parameters/FuzzerUnknownParameter.cpp',
  'fuzzer/src/RTC/SCTP/packet/parameters/FuzzerUnrecognizedParameterParameter.cpp',
  'fuzzer/src/RTC/SCTP/packet/parameters/FuzzerZeroChecksumAcceptableParameter.cpp',
]

# NOTE: Also declared with `ms_build_tests` so that the compile_commands.json of
# that build, the one that clang-tidy uses, has the fuzzer files too.
if get_option('ms_build_fuzzer') or get_option('ms_build_tests')
  executable(
    'mediasoup-worker-fuzzer',
    build_by_default: false,
    install: true,
    install_tag: 'mediasoup-worker-fuzzer',
    dependencies: dependencies,
    sources: common_sources + fuzzer_sources + mock_sources,
    include_directories: include_directories('include'),
    cpp_args: cpp_args + [
      '-g',
      '-O3',
      '-fno-omit-frame-pointer',
      '-fsanitize=address,undefined,fuzzer',
    ],
    link_args: [
      '-fsanitize=address,undefined,fuzzer',
    ],
    override_options: werror_override_options,
  )
endif
