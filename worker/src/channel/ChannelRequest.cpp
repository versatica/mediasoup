#define MS_CLASS "Channel::ChannelRequest"
// #define MS_LOG_DEV_LEVEL 3

#include "channel/ChannelRequest.hpp"
#include "channel/ChannelSocket.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include <FBS/channel/ChannelSocket.h>
#include <ankerl/unordered_dense.h>

namespace Channel
{
	/* Static. */

	// NOLINTNEXTLINE(bugprone-throwing-static-initialization)
	static const ankerl::unordered_dense::map<FBS::Channel::ChannelRequestBody, const char*> Method2String = {
		{ FBS::Channel::ChannelRequestBody::WorkerDump,                                "worker.dump"                  },
		{ FBS::Channel::ChannelRequestBody::WorkerGetResourceUsage,                    "worker.getResourceUsage"      },
		{ FBS::Channel::ChannelRequestBody::WorkerUpdateSettings,                      "worker.updateSettings"        },
		{ FBS::Channel::ChannelRequestBody::WorkerCreateWebRtcServer,                  "worker.createWebRtcServer"    },
		{ FBS::Channel::ChannelRequestBody::WorkerCreateRouter,                        "worker.createRouter"          },
		{ FBS::Channel::ChannelRequestBody::WorkerCloseWebRtcServer,                   "worker.closeWebRtcServer"     },
		{ FBS::Channel::ChannelRequestBody::WorkerCloseRouter,                         "worker.closeRouter"           },
		{ FBS::Channel::ChannelRequestBody::WebRtcServerDump,                          "webRtcServer.dump"            },
		{ FBS::Channel::ChannelRequestBody::RouterDump,                                "router.dump"                  },
		{ FBS::Channel::ChannelRequestBody::RouterCreateWebRtcTransport,               "router.createWebRtcTransport" },
		{ FBS::Channel::ChannelRequestBody::RouterCreatePlainTransport,                "router.createPlainTransport"  },
		{ FBS::Channel::ChannelRequestBody::RouterCreatePipeTransport,                 "router.createPipeTransport"   },
		{ FBS::Channel::ChannelRequestBody::RouterCreateDirectTransport,               "router.createDirectTransport" },
		{ FBS::Channel::ChannelRequestBody::RouterCloseTransport,                      "router.closeTransport"        },
		{ FBS::Channel::ChannelRequestBody::RouterCreateActiveSpeakerObserver,
		 "router.createActiveSpeakerObserver"                                                                         },
		{ FBS::Channel::ChannelRequestBody::RouterCreateAudioLevelObserver,
		 "router.createAudioLevelObserver"                                                                            },
		{ FBS::Channel::ChannelRequestBody::RouterCloseRtpObserver,                    "router.closeRtpObserver"      },
		{ FBS::Channel::ChannelRequestBody::TransportDump,                             "transport.dump"               },
		{ FBS::Channel::ChannelRequestBody::TransportGetStats,                         "transport.getStats"           },
		{ FBS::Channel::ChannelRequestBody::TransportSetMaxIncomingBitrate,
		 "transport.setMaxIncomingBitrate"                                                                            },
		{ FBS::Channel::ChannelRequestBody::TransportSetMaxOutgoingBitrate,
		 "transport.setMaxOutgoingBitrate"                                                                            },
		{ FBS::Channel::ChannelRequestBody::TransportSetMinOutgoingBitrate,
		 "transport.setMinOutgoingBitrate"                                                                            },
		{ FBS::Channel::ChannelRequestBody::TransportProduce,                          "transport.produce"            },
		{ FBS::Channel::ChannelRequestBody::TransportProduceData,                      "transport.produceData"        },
		{ FBS::Channel::ChannelRequestBody::TransportConsume,                          "transport.consume"            },
		{ FBS::Channel::ChannelRequestBody::TransportConsumeData,                      "transport.consumeData"        },
		{ FBS::Channel::ChannelRequestBody::TransportEnableTraceEvent,                 "transport.enableTraceEvent"   },
		{ FBS::Channel::ChannelRequestBody::TransportCloseProducer,                    "transport.closeProducer"      },
		{ FBS::Channel::ChannelRequestBody::TransportCloseConsumer,                    "transport.closeConsumer"      },
		{ FBS::Channel::ChannelRequestBody::TransportCloseDataProducer,                "transport.closeDataProducer"  },
		{ FBS::Channel::ChannelRequestBody::TransportCloseDataConsumer,                "transport.closeDataConsumer"  },
		{ FBS::Channel::ChannelRequestBody::PlainTransportConnect,                     "plainTransport.connect"       },
		{ FBS::Channel::ChannelRequestBody::PipeTransportConnect,                      "pipeTransport.connect"        },
		{ FBS::Channel::ChannelRequestBody::WebRtcTransportConnect,                    "webRtcTransport.connect"      },
		{ FBS::Channel::ChannelRequestBody::WebRtcTransportRestartIce,                 "webRtcTransport.restartIce"   },
		{ FBS::Channel::ChannelRequestBody::ProducerDump,                              "producer.dump"                },
		{ FBS::Channel::ChannelRequestBody::ProducerGetStats,                          "producer.getStats"            },
		{ FBS::Channel::ChannelRequestBody::ProducerPause,                             "producer.pause"               },
		{ FBS::Channel::ChannelRequestBody::ProducerResume,                            "producer.resume"              },
		{ FBS::Channel::ChannelRequestBody::ProducerEnableTraceEvent,                  "producer.enableTraceEvent"    },
		{ FBS::Channel::ChannelRequestBody::ConsumerDump,                              "consumer.dump"                },
		{ FBS::Channel::ChannelRequestBody::ConsumerGetStats,                          "consumer.getStats"            },
		{ FBS::Channel::ChannelRequestBody::ConsumerPause,                             "consumer.pause"               },
		{ FBS::Channel::ChannelRequestBody::ConsumerResume,                            "consumer.resume"              },
		{ FBS::Channel::ChannelRequestBody::ConsumerSetPreferredLayers,                "consumer.setPreferredLayers"  },
		{ FBS::Channel::ChannelRequestBody::ConsumerSetPriority,                       "consumer.setPriority"         },
		{ FBS::Channel::ChannelRequestBody::ConsumerRequestKeyFrame,                   "consumer.requestKeyFrame"     },
		{ FBS::Channel::ChannelRequestBody::ConsumerEnableTraceEvent,                  "consumer.enableTraceEvent"    },
		{ FBS::Channel::ChannelRequestBody::DataProducerDump,                          "dataProducer.dump"            },
		{ FBS::Channel::ChannelRequestBody::DataProducerGetStats,                      "dataProducer.getStats"        },
		{ FBS::Channel::ChannelRequestBody::DataProducerPause,                         "dataProducer.pause"           },
		{ FBS::Channel::ChannelRequestBody::DataProducerResume,                        "dataProducer.resume"          },
		{ FBS::Channel::ChannelRequestBody::DataConsumerDump,                          "dataConsumer.dump"            },
		{ FBS::Channel::ChannelRequestBody::DataConsumerGetStats,                      "dataConsumer.getStats"        },
		{ FBS::Channel::ChannelRequestBody::DataConsumerPause,                         "dataConsumer.pause"           },
		{ FBS::Channel::ChannelRequestBody::DataConsumerResume,                        "dataConsumer.resume"          },
		{ FBS::Channel::ChannelRequestBody::DataConsumerGetBufferedAmount,
		 "dataConsumer.getBufferedAmount"                                                                             },
		{ FBS::Channel::ChannelRequestBody::DataConsumerSetBufferedAmountLowThreshold,
		 "dataConsumer.setBufferedAmountLowThreshold"                                                                 },
		{ FBS::Channel::ChannelRequestBody::DataConsumerSend,                          "dataConsumer.send"            },
		{ FBS::Channel::ChannelRequestBody::DataConsumerSetSubchannels,                "dataConsumer.setSubchannels"  },
		{ FBS::Channel::ChannelRequestBody::DataConsumerAddSubchannel,                 "dataConsumer.addSubchannel"   },
		{ FBS::Channel::ChannelRequestBody::DataConsumerRemoveSubchannel,
		 "dataConsumer.removeSubchannel"                                                                              },
		{ FBS::Channel::ChannelRequestBody::RtpObserverPause,                          "rtpObserver.pause"            },
		{ FBS::Channel::ChannelRequestBody::RtpObserverResume,                         "rtpObserver.resume"           },
		{ FBS::Channel::ChannelRequestBody::RtpObserverAddProducer,                    "rtpObserver.addProducer"      },
		{ FBS::Channel::ChannelRequestBody::RtpObserverRemoveProducer,                 "rtpObserver.removeProducer"   }
	};

	/* Class variables. */

	// NOLINTNEXTLINE(bugprone-throwing-static-initialization)
	thread_local flatbuffers::FlatBufferBuilder ChannelRequest::bufferBuilder{};

	/* Instance methods. */

	/**
	 * `request` contains the request flatbuffer.
	 */
	ChannelRequest::ChannelRequest(
	  Channel::ChannelSocket* channel, const FBS::Channel::ChannelRequest* request)
	  : channel(channel),
	    data(request),
	    id(request->id()),
	    method(request->body_type()),
	    handlerId(request->handlerId()->str())
	{
		MS_TRACE();

		const auto methodCStrIt = Method2String.find(this->method);

		if (methodCStrIt == Method2String.end())
		{
			Error("unknown method");

			MS_THROW_ERROR("unknown method '%" PRIu8 "'", static_cast<uint8_t>(this->method));
		}

		this->methodCStr = methodCStrIt->second;
	}

	void ChannelRequest::Accept()
	{
		MS_TRACE();

		MS_ASSERT(!this->replied, "request already replied");

		this->replied = true;

		auto& builder = ChannelRequest::bufferBuilder;

		const auto response = FBS::Channel::CreateChannelRequestResponse(builder, this->id);

		SendResponse(response);
	}

	void ChannelRequest::Error(const char* reason)
	{
		MS_TRACE();

		MS_ASSERT(!this->replied, "request already replied");

		this->replied = true;

		auto& builder = ChannelRequest::bufferBuilder;

		const auto error = FBS::Channel::CreateChannelRequestErrorDirect(
		  builder, FBS::Channel::ChannelRequestErrorType::ERROR, reason);
		const auto response = FBS::Channel::CreateChannelRequestResponse(
		  builder, this->id, FBS::Channel::ChannelRequestResponseBody::NONE, 0, error);

		SendResponse(response);
	}

	void ChannelRequest::TypeError(const char* reason)
	{
		MS_TRACE();

		MS_ASSERT(!this->replied, "request already replied");

		this->replied = true;

		auto& builder = ChannelRequest::bufferBuilder;

		const auto error = FBS::Channel::CreateChannelRequestErrorDirect(
		  builder, FBS::Channel::ChannelRequestErrorType::TYPE_ERROR, reason);
		const auto response = FBS::Channel::CreateChannelRequestResponse(
		  builder, this->id, FBS::Channel::ChannelRequestResponseBody::NONE, 0, error);

		SendResponse(response);
	}

	void ChannelRequest::NotFoundError(const char* reason)
	{
		MS_TRACE();

		MS_ASSERT(!this->replied, "request already replied");

		this->replied = true;

		auto& builder = ChannelRequest::bufferBuilder;

		const auto error = FBS::Channel::CreateChannelRequestErrorDirect(
		  builder, FBS::Channel::ChannelRequestErrorType::NOT_FOUND_ERROR, reason);
		const auto response = FBS::Channel::CreateChannelRequestResponse(
		  builder, this->id, FBS::Channel::ChannelRequestResponseBody::NONE, 0, error);

		SendResponse(response);
	}

	void ChannelRequest::Accept(
	  FBS::Channel::ChannelRequestResponseBody type, flatbuffers::Offset<void> body)
	{
		MS_TRACE();

		MS_ASSERT(!this->replied, "request already replied");

		this->replied = true;

		auto& builder = ChannelRequest::bufferBuilder;

		const auto response = FBS::Channel::CreateChannelRequestResponse(builder, this->id, type, body);

		SendResponse(response);
	}

	void ChannelRequest::Send(const uint8_t* buffer, size_t size) const
	{
		MS_TRACE();

		this->channel->Send(buffer, size);
	}

	void ChannelRequest::SendResponse(
	  const flatbuffers::Offset<FBS::Channel::ChannelRequestResponse>& response) const
	{
		MS_TRACE();

		auto& builder = ChannelRequest::bufferBuilder;

		const auto message = FBS::Channel::CreateChannelSocketMessage(
		  builder, FBS::Channel::ChannelSocketMessageBody::ChannelRequestResponse, response.Union());

		builder.FinishSizePrefixed(message);

		Send(builder.GetBufferPointer(), builder.GetSize());

		builder.Clear();
	}
} // namespace Channel
