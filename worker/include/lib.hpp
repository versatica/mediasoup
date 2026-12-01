#ifndef MS_LIB_HPP
#define MS_LIB_HPP

#include "common.hpp"

/**
 * Initializes everything and creates an instance of the `Worker` class.
 *
 * @returns
 * - 0 if the Worker terminated properly.
 * - 42 if given settings are wrong/invalid.
 * - 40 if an uncaught `MediaSoupError` happens (only in non executable mode).
 * - 134 when any other uncaught C++ exception happens (only in non executable
 *   mode).
 */
// NOLINTNEXTLINE(readability-identifier-naming)
extern "C" int mediasoup_worker_run(
  int argc,
  char* argv[],
  const char* version,
  int consumerChannelFd,
  int producerChannelFd,
  ChannelReadFn channelReadFn,
  ChannelReadCtx channelReadCtx,
  ChannelWriteFn channelWriteFn,
  ChannelWriteCtx channelWriteCtx);

#endif
