#define MS_CLASS "RTC::Router"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/Router.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "RTC/ActiveSpeakerObserver.hpp"
#include "RTC/AudioLevelObserver.hpp"
#include "RTC/DirectTransport.hpp"
#include "RTC/PipeTransport.hpp"
#include "RTC/PlainTransport.hpp"
#include "RTC/RTP/PacketUtils.hpp"
#include "RTC/WebRtcTransport.hpp"

namespace RTC
{
	/* Instance methods. */

	Router::Router(SharedInterface* shared, const std::string& id, Listener* listener)
	  : id(id), shared(shared), listener(listener)
	{
		MS_TRACE();

		// NOTE: This may throw.
		this->shared->GetChannelMessageRegistrator()->RegisterHandler(
		  this->id,
		  /*channelRequestHandler*/ this,
		  /*channelNotificationHandler*/ nullptr);
	}

	Router::~Router()
	{
		MS_TRACE();

		this->shared->GetChannelMessageRegistrator()->UnregisterHandler(this->id);
	}

	flatbuffers::Offset<FBS::Router::DumpResponse> Router::FillBuffer(
	  flatbuffers::FlatBufferBuilder& builder) const
	{
		MS_TRACE();

		// Add transportIds.
		std::vector<flatbuffers::Offset<flatbuffers::String>> transportIds;

		transportIds.reserve(this->mapTransports.size());

		for (const auto& [transportId, transport] : this->mapTransports)
		{
			transportIds.push_back(builder.CreateString(transportId));
		}

		// Add rtpObserverIds.
		std::vector<flatbuffers::Offset<flatbuffers::String>> rtpObserverIds;

		rtpObserverIds.reserve(this->mapRtpObservers.size());

		for (const auto& [rtpObserverId, rtpObserver] : this->mapRtpObservers)
		{
			rtpObserverIds.push_back(builder.CreateString(rtpObserverId));
		}

		// Add mapProducerIdConsumerIds.
		std::vector<flatbuffers::Offset<FBS::Common::StringStringArray>> mapProducerIdConsumerIds;

		mapProducerIdConsumerIds.reserve(this->mapProducerConsumers.size());

		for (const auto& [producer, consumers] : this->mapProducerConsumers)
		{
			std::vector<flatbuffers::Offset<flatbuffers::String>> consumerIds;

			consumerIds.reserve(consumers.size());

			for (const auto* const consumer : consumers)
			{
				consumerIds.emplace_back(builder.CreateString(consumer->id));
			}

			mapProducerIdConsumerIds.emplace_back(
			  FBS::Common::CreateStringStringArrayDirect(
			    builder, producer->id.c_str(), std::addressof(consumerIds)));
		}

		// Add mapConsumerIdProducerId.
		std::vector<flatbuffers::Offset<FBS::Common::StringString>> mapConsumerIdProducerId;

		mapConsumerIdProducerId.reserve(this->mapConsumerProducer.size());

		for (const auto& [consumer, producer] : this->mapConsumerProducer)
		{
			mapConsumerIdProducerId.emplace_back(
			  FBS::Common::CreateStringStringDirect(builder, consumer->id.c_str(), producer->id.c_str()));
		}

		// Add mapProducerIdObserverIds.
		std::vector<flatbuffers::Offset<FBS::Common::StringStringArray>> mapProducerIdObserverIds;

		mapProducerIdObserverIds.reserve(this->mapProducerRtpObservers.size());

		for (const auto& [producer, rtpObservers] : this->mapProducerRtpObservers)
		{
			std::vector<flatbuffers::Offset<flatbuffers::String>> observerIds;

			observerIds.reserve(rtpObservers.size());

			for (const auto* const rtpObserver : rtpObservers)
			{
				observerIds.emplace_back(builder.CreateString(rtpObserver->id));
			}

			mapProducerIdObserverIds.emplace_back(
			  FBS::Common::CreateStringStringArrayDirect(
			    builder, producer->id.c_str(), std::addressof(observerIds)));
		}

		// Add mapDataProducerIdDataConsumerIds.
		std::vector<flatbuffers::Offset<FBS::Common::StringStringArray>> mapDataProducerIdDataConsumerIds;

		mapDataProducerIdDataConsumerIds.reserve(this->mapDataProducerDataConsumers.size());

		for (const auto& [dataProducer, dataConsumers] : this->mapDataProducerDataConsumers)
		{
			std::vector<flatbuffers::Offset<flatbuffers::String>> dataConsumerIds;

			dataConsumerIds.reserve(dataConsumers.size());

			for (const auto* const dataConsumer : dataConsumers)
			{
				dataConsumerIds.emplace_back(builder.CreateString(dataConsumer->id));
			}

			mapDataProducerIdDataConsumerIds.emplace_back(
			  FBS::Common::CreateStringStringArrayDirect(
			    builder, dataProducer->id.c_str(), std::addressof(dataConsumerIds)));
		}

		// Add mapDataConsumerIdDataProducerId.
		std::vector<flatbuffers::Offset<FBS::Common::StringString>> mapDataConsumerIdDataProducerId;

		mapDataConsumerIdDataProducerId.reserve(this->mapDataConsumerDataProducer.size());

		for (const auto& [dataConsumer, dataProducer] : this->mapDataConsumerDataProducer)
		{
			mapDataConsumerIdDataProducerId.emplace_back(
			  FBS::Common::CreateStringStringDirect(
			    builder, dataConsumer->id.c_str(), dataProducer->id.c_str()));
		}

		return FBS::Router::CreateDumpResponseDirect(
		  builder,
		  this->id.c_str(),
		  std::addressof(transportIds),
		  std::addressof(rtpObserverIds),
		  std::addressof(mapProducerIdConsumerIds),
		  std::addressof(mapConsumerIdProducerId),
		  std::addressof(mapProducerIdObserverIds),
		  std::addressof(mapDataProducerIdDataConsumerIds),
		  std::addressof(mapDataConsumerIdDataProducerId));
	}

	void Router::HandleRequest(Channel::ChannelRequest* request)
	{
		MS_TRACE();

		switch (request->method)
		{
			case Channel::ChannelRequest::Method::ROUTER_DUMP:
			{
				const auto dumpOffset = FillBuffer(request->GetBufferBuilder());

				request->Accept(FBS::Response::Body::Router_DumpResponse, dumpOffset);

				break;
			}

			case Channel::ChannelRequest::Method::ROUTER_CREATE_WEBRTCTRANSPORT:
			{
				const auto* const body = request->data->body_as<FBS::Router::CreateWebRtcTransportRequest>();
				const auto transportId = body->transportId()->str();

				// This may throw.
				CheckNoTransport(transportId, request->methodCStr);

				// This may throw.
				auto webRtcTransportUniquePtr =
				  std::make_unique<RTC::WebRtcTransport>(this->shared, transportId, this, body->options());

				const auto* const webRtcTransport = webRtcTransportUniquePtr.get();

				// Insert into the map.
				this->mapTransports[transportId] = std::move(webRtcTransportUniquePtr);

				MS_DEBUG_DEV("WebRtcTransport created [transportId:%s]", transportId.c_str());

				const auto dumpOffset = webRtcTransport->FillBuffer(request->GetBufferBuilder());

				request->Accept(FBS::Response::Body::WebRtcTransport_DumpResponse, dumpOffset);

				break;
			}

			case Channel::ChannelRequest::Method::ROUTER_CREATE_WEBRTCTRANSPORT_WITH_SERVER:
			{
				const auto* const body = request->data->body_as<FBS::Router::CreateWebRtcTransportRequest>();
				const auto transportId = body->transportId()->str();

				// This may throw.
				CheckNoTransport(transportId, request->methodCStr);

				const auto* const options      = body->options();
				const auto* const listenServer = options->listen_as<FBS::WebRtcTransport::ListenServer>();
				const auto webRtcServerId      = listenServer->webRtcServerId()->str();
				auto* const webRtcServer = this->listener->OnRouterNeedWebRtcServer(this, webRtcServerId);

				if (!webRtcServer)
				{
					MS_THROW_ERROR("wrong webRtcServerId (no associated WebRtcServer found)");
				}

				const auto iceCandidates = webRtcServer->GetIceCandidates(
				  options->enableUdp(), options->enableTcp(), options->preferUdp(), options->preferTcp());

				// This may throw.
				auto webRtcTransportUniquePtr = std::make_unique<RTC::WebRtcTransport>(
				  this->shared, transportId, this, webRtcServer, iceCandidates, options);

				const auto* const webRtcTransport = webRtcTransportUniquePtr.get();

				// Insert into the map.
				this->mapTransports[transportId] = std::move(webRtcTransportUniquePtr);

				MS_DEBUG_DEV(
				  "WebRtcTransport with WebRtcServer created [transportId:%s]", transportId.c_str());

				const auto dumpOffset = webRtcTransport->FillBuffer(request->GetBufferBuilder());

				request->Accept(FBS::Response::Body::WebRtcTransport_DumpResponse, dumpOffset);

				break;
			}

			case Channel::ChannelRequest::Method::ROUTER_CREATE_PLAINTRANSPORT:
			{
				const auto* const body = request->data->body_as<FBS::Router::CreatePlainTransportRequest>();
				const auto transportId = body->transportId()->str();

				// This may throw.
				CheckNoTransport(transportId, request->methodCStr);

				auto plainTransportUniquePtr =
				  std::make_unique<RTC::PlainTransport>(this->shared, transportId, this, body->options());

				const auto* const plainTransport = plainTransportUniquePtr.get();

				// Insert into the map.
				this->mapTransports[transportId] = std::move(plainTransportUniquePtr);

				MS_DEBUG_DEV("PlainTransport created [transportId:%s]", transportId.c_str());

				const auto dumpOffset = plainTransport->FillBuffer(request->GetBufferBuilder());

				request->Accept(FBS::Response::Body::PlainTransport_DumpResponse, dumpOffset);

				break;
			}

			case Channel::ChannelRequest::Method::ROUTER_CREATE_PIPETRANSPORT:
			{
				const auto* const body = request->data->body_as<FBS::Router::CreatePipeTransportRequest>();
				const auto transportId = body->transportId()->str();

				// This may throw.
				CheckNoTransport(transportId, request->methodCStr);

				auto pipeTransportUniquePtr =
				  std::make_unique<RTC::PipeTransport>(this->shared, transportId, this, body->options());

				const auto* const pipeTransport = pipeTransportUniquePtr.get();

				// Insert into the map.
				this->mapTransports[transportId] = std::move(pipeTransportUniquePtr);

				MS_DEBUG_DEV("PipeTransport created [transportId:%s]", transportId.c_str());

				const auto dumpOffset = pipeTransport->FillBuffer(request->GetBufferBuilder());

				request->Accept(FBS::Response::Body::PipeTransport_DumpResponse, dumpOffset);

				break;
			}

			case Channel::ChannelRequest::Method::ROUTER_CREATE_DIRECTTRANSPORT:
			{
				const auto* const body = request->data->body_as<FBS::Router::CreateDirectTransportRequest>();
				const auto transportId = body->transportId()->str();

				// This may throw.
				CheckNoTransport(transportId, request->methodCStr);

				auto directTransportUniquePtr =
				  std::make_unique<RTC::DirectTransport>(this->shared, transportId, this, body->options());

				const auto* const directTransport = directTransportUniquePtr.get();

				// Insert into the map.
				this->mapTransports[transportId] = std::move(directTransportUniquePtr);

				MS_DEBUG_DEV("DirectTransport created [transportId:%s]", transportId.c_str());

				const auto dumpOffset = directTransport->FillBuffer(request->GetBufferBuilder());

				request->Accept(FBS::Response::Body::DirectTransport_DumpResponse, dumpOffset);

				break;
			}

			case Channel::ChannelRequest::Method::ROUTER_CREATE_ACTIVESPEAKEROBSERVER:
			{
				const auto* const body =
				  request->data->body_as<FBS::Router::CreateActiveSpeakerObserverRequest>();
				const auto rtpObserverId = body->rtpObserverId()->str();

				// This may throw.
				CheckNoRtpObserver(rtpObserverId, request->methodCStr);

				// Insert into the map.
				this->mapRtpObservers[rtpObserverId] = std::make_unique<RTC::ActiveSpeakerObserver>(
				  this->shared, rtpObserverId, this, body->options());

				MS_DEBUG_DEV("ActiveSpeakerObserver created [rtpObserverId:%s]", rtpObserverId.c_str());

				request->Accept();

				break;
			}

			case Channel::ChannelRequest::Method::ROUTER_CREATE_AUDIOLEVELOBSERVER:
			{
				const auto* const body =
				  request->data->body_as<FBS::Router::CreateAudioLevelObserverRequest>();
				const auto rtpObserverId = body->rtpObserverId()->str();

				// This may throw.
				CheckNoRtpObserver(rtpObserverId, request->methodCStr);

				// Insert into the map.
				this->mapRtpObservers[rtpObserverId] = std::make_unique<RTC::AudioLevelObserver>(
				  this->shared, rtpObserverId, this, body->options());

				MS_DEBUG_DEV("AudioLevelObserver created [rtpObserverId:%s]", rtpObserverId.c_str());

				request->Accept();

				break;
			}

			case Channel::ChannelRequest::Method::ROUTER_CLOSE_TRANSPORT:
			{
				const auto* const body = request->data->body_as<FBS::Router::CloseTransportRequest>();
				const auto transportId = body->transportId()->str();

				// This may throw.
				RTC::Transport* const transport = AssertAndGetTransportById(transportId, request->methodCStr);

				// Remove it from the map. The extracted entry also keeps the Transport
				// alive, so `transport` remains valid below, and deletes it when leaving
				// this block.
				const auto extractedTransport = this->mapTransports.extract(transport->id);

				// Tell the Transport to close all its Producers and Consumers so it will
				// notify us about their closures.
				transport->CloseProducersAndConsumers();

				MS_DEBUG_DEV("Transport closed [transportId:%s]", transport->id.c_str());

				request->Accept();

				break;
			}

			case Channel::ChannelRequest::Method::ROUTER_CLOSE_RTPOBSERVER:
			{
				const auto* const body   = request->data->body_as<FBS::Router::CloseRtpObserverRequest>();
				const auto rtpObserverId = body->rtpObserverId()->str();

				// This may throw.
				RTC::RtpObserver* const rtpObserver =
				  AssertAndGetRtpObserverById(rtpObserverId, request->methodCStr);

				// Remove it from the map. The extracted entry also keeps the RtpObserver
				// alive, so `rtpObserver` remains valid below, and deletes it when
				// leaving this block.
				const auto extractedRtpObserver = this->mapRtpObservers.extract(rtpObserver->id);

				// Iterate all entries in `mapProducerRtpObservers` and remove the closed one.
				for (auto& [producer, rtpObservers] : this->mapProducerRtpObservers)
				{
					rtpObservers.erase(rtpObserver);
				}

				MS_DEBUG_DEV("RtpObserver closed [rtpObserverId:%s]", rtpObserver->id.c_str());

				request->Accept();

				break;
			}

			default:
			{
				MS_THROW_ERROR("unknown method '%s'", request->methodCStr);
			}
		}
	}

	RTC::Transport* Router::AssertAndGetTransportById(
	  const std::string& transportId, const std::string& method) const
	{
		MS_TRACE();

		const auto it = this->mapTransports.find(transportId);

		if (it == this->mapTransports.end())
		{
			MS_THROW_NOT_FOUND_ERROR("Transport not found [method:%s]", method.c_str());
		}

		auto* const transport = it->second.get();

		return transport;
	}

	RTC::RtpObserver* Router::AssertAndGetRtpObserverById(
	  const std::string& rtpObserverId, const std::string& method) const
	{
		MS_TRACE();

		const auto it = this->mapRtpObservers.find(rtpObserverId);

		if (it == this->mapRtpObservers.end())
		{
			MS_THROW_NOT_FOUND_ERROR("RtpObserver not found [method:%s]", method.c_str());
		}

		auto* const rtpObserver = it->second.get();

		return rtpObserver;
	}

	void Router::CheckNoTransport(const std::string& transportId, const std::string& method) const
	{
		MS_TRACE();

		if (this->mapTransports.contains(transportId))
		{
			MS_THROW_ERROR("a Transport with same id already exists [method:%s]", method.c_str());
		}
	}

	void Router::CheckNoRtpObserver(const std::string& rtpObserverId, const std::string& method) const
	{
		MS_TRACE();

		if (this->mapRtpObservers.contains(rtpObserverId))
		{
			MS_THROW_ERROR("an RtpObserver with same id already exists [method:%s]", method.c_str());
		}
	}

	void Router::OnTransportNewProducer(RTC::Transport* /*transport*/, RTC::Producer* producer)
	{
		MS_TRACE();

		MS_ASSERT(
		  !this->mapProducerConsumers.contains(producer),
		  "Producer already present in mapProducerConsumers");

		if (this->mapProducers.contains(producer->id))
		{
			MS_THROW_ERROR("Producer already present in mapProducers [producerId:%s]", producer->id.c_str());
		}

		// Insert the Producer in the maps.
		this->mapProducers[producer->id] = producer;
		this->mapProducerConsumers[producer];
		this->mapProducerRtpObservers[producer];
	}

	void Router::OnTransportProducerClosed(RTC::Transport* /*transport*/, RTC::Producer* producer)
	{
		MS_TRACE();

		const auto mapProducerConsumersIt    = this->mapProducerConsumers.find(producer);
		const auto mapProducersIt            = this->mapProducers.find(producer->id);
		const auto mapProducerRtpObserversIt = this->mapProducerRtpObservers.find(producer);

		MS_ASSERT(
		  mapProducerConsumersIt != this->mapProducerConsumers.end(),
		  "Producer not present in mapProducerConsumers");
		MS_ASSERT(mapProducersIt != this->mapProducers.end(), "Producer not present in mapProducers");
		MS_ASSERT(
		  mapProducerRtpObserversIt != this->mapProducerRtpObservers.end(),
		  "Producer not present in mapProducerRtpObservers");

		// Close all Consumers associated to the closed Producer.
		const auto& consumers = mapProducerConsumersIt->second;

		// NOTE: While iterating the set of Consumers, we call `ProducerClosed()` on
		// each one, which will end calling `Router::OnTransportConsumerProducerClosed()`,
		// which will remove the Consumer from `mapConsumerProducer` but won't remove
		// the closed Consumer from the set of Consumers in `mapProducerConsumers`
		// (here will erase the complete entry in that map).
		for (auto* const consumer : consumers)
		{
			// Call `consumer->ProducerClosed()` so the Consumer will notify the Node
			// process, will notify its Transport, and its Transport will delete the
			// Consumer.
			consumer->ProducerClosed();
		}

		// Tell all RtpObservers that the Producer has been closed.
		const auto& rtpObservers = mapProducerRtpObserversIt->second;

		for (auto* const rtpObserver : rtpObservers)
		{
			rtpObserver->RemoveProducer(producer);
		}

		// Remove the Producer from the maps.
		this->mapProducers.erase(mapProducersIt);
		this->mapProducerConsumers.erase(mapProducerConsumersIt);
		this->mapProducerRtpObservers.erase(mapProducerRtpObserversIt);
	}

	void Router::OnTransportProducerPaused(RTC::Transport* /*transport*/, RTC::Producer* producer)
	{
		MS_TRACE();

		const auto& consumers = this->mapProducerConsumers.at(producer);

		for (auto* const consumer : consumers)
		{
			consumer->ProducerPaused();
		}

		const auto it = this->mapProducerRtpObservers.find(producer);

		if (it != this->mapProducerRtpObservers.end())
		{
			const auto& rtpObservers = it->second;

			for (auto* const rtpObserver : rtpObservers)
			{
				rtpObserver->ProducerPaused(producer);
			}
		}
	}

	void Router::OnTransportProducerResumed(RTC::Transport* /*transport*/, RTC::Producer* producer)
	{
		MS_TRACE();

		const auto& consumers = this->mapProducerConsumers.at(producer);

		for (auto* const consumer : consumers)
		{
			consumer->ProducerResumed();
		}

		const auto it = this->mapProducerRtpObservers.find(producer);

		if (it != this->mapProducerRtpObservers.end())
		{
			const auto& rtpObservers = it->second;

			for (auto* const rtpObserver : rtpObservers)
			{
				rtpObserver->ProducerResumed(producer);
			}
		}
	}

	void Router::OnTransportProducerNewRtpStream(
	  RTC::Transport* /*transport*/,
	  RTC::Producer* producer,
	  RTC::RTP::RtpStreamRecv* rtpStream,
	  uint32_t mappedSsrc)
	{
		MS_TRACE();

		const auto& consumers = this->mapProducerConsumers.at(producer);

		for (auto* const consumer : consumers)
		{
			consumer->ProducerNewRtpStream(rtpStream, mappedSsrc);
		}
	}

	void Router::OnTransportProducerRtpStreamScore(
	  RTC::Transport* /*transport*/,
	  RTC::Producer* producer,
	  const RTC::RTP::RtpStreamRecv* rtpStream,
	  uint8_t score,
	  uint8_t previousScore)
	{
		MS_TRACE();

		const auto& consumers = this->mapProducerConsumers.at(producer);

		for (auto* const consumer : consumers)
		{
			consumer->ProducerRtpStreamScore(rtpStream, score, previousScore);
		}
	}

	void Router::OnTransportProducerRtcpSenderReport(
	  RTC::Transport* /*transport*/,
	  RTC::Producer* producer,
	  const RTC::RTP::RtpStreamRecv* rtpStream,
	  bool first)
	{
		MS_TRACE();

		const auto& consumers = this->mapProducerConsumers.at(producer);

		for (auto* const consumer : consumers)
		{
			consumer->ProducerRtcpSenderReport(rtpStream, first);
		}
	}

	void Router::OnTransportProducerSpatialLayerActivityChanged(
	  RTC::Transport* /*transport*/,
	  RTC::Producer* producer,
	  const RTC::RTP::RtpStreamRecv* rtpStream,
	  uint8_t spatialLayer,
	  bool isActive)
	{
		MS_TRACE();

		const auto& consumers = this->mapProducerConsumers.at(producer);

		for (auto* const consumer : consumers)
		{
			consumer->ProducerSpatialLayerActivityChanged(rtpStream, spatialLayer, isActive);
		}
	}

	void Router::OnTransportProducerRtpPacketReceived(
	  RTC::Transport* /*transport*/, RTC::Producer* producer, RTC::RTP::Packet* packet)
	{
		MS_TRACE();

#ifdef MS_RTC_LOGGER_RTP
		packet->logger.routerId = this->id;
#endif

		const auto& consumers = this->mapProducerConsumers.at(producer);

		if (!consumers.empty())
		{
			const auto sendRtpPacket = [packet](
			                             RTC::Consumer* consumer,
			                             std::shared_ptr<RTC::RTP::Packet>& consumerSharedPacket) -> void
			{
				// Update MID RTP extension value.
				const auto& mid = consumer->GetRtpParameters().mid;

				if (!mid.empty())
				{
					packet->UpdateMid(mid);
				}

				consumer->SendRtpPacket(packet, consumerSharedPacket);

				// Assert that, if this Consumer filled `consumerSharedPacket` or it was
				// already filled, both `packet` and `consumerSharedPacket` are the very
				// same RTP packet.
				if (consumerSharedPacket)
				{
					RTC::RTP::PacketUtils::AssertSamePacket(consumerSharedPacket, packet);
				}
			};

			const uint8_t redPayloadType = producer->GetMappedRedPayloadType();
			const bool isRedPacket = redPayloadType != 0 && packet->GetPayloadType() == redPayloadType;

			// Cloned ref-counted packet shared by all Consumers that need to store
			// this packet, avoiding multiple allocations. Clone only happens if
			// needed and only once.
			std::shared_ptr<RTC::RTP::Packet> sharedPacket{ nullptr };
			bool hasConsumersNotSupportingRed{ false };

			for (auto* const consumer : consumers)
			{
				// Consumers that don't support RED are handled below.
				if (isRedPacket && !consumer->SupportsPayloadType(redPayloadType))
				{
					hasConsumersNotSupportingRed = true;

					continue;
				}

				sendRtpPacket(consumer, sharedPacket);
			}

			// Send the primary block of the RED packet as a regular RTP packet to
			// Consumers that don't support RED. The packet is converted in place and
			// restored afterwards, so it's not cloned unless needed (and just once).
			if (hasConsumersNotSupportingRed)
			{
				const bool unwrapped =
				  RTC::RTP::Codecs::RED::Unwrap(packet, std::addressof(this->redRemovedData));

				std::shared_ptr<RTC::RTP::Packet> primarySharedPacket{ nullptr };

				for (auto* const consumer : consumers)
				{
					if (consumer->SupportsPayloadType(redPayloadType))
					{
						continue;
					}

					// NOTE: If the RED packet is invalid the Consumer will discard it.
					sendRtpPacket(consumer, unwrapped ? primarySharedPacket : sharedPacket);
				}

				if (unwrapped)
				{
					RTC::RTP::Codecs::RED::Restore(packet, this->redRemovedData);
				}
			}
		}

		const auto it = this->mapProducerRtpObservers.find(producer);

		if (it != this->mapProducerRtpObservers.end())
		{
			const auto& rtpObservers = it->second;

			for (auto* const rtpObserver : rtpObservers)
			{
				rtpObserver->ReceiveRtpPacket(producer, packet);
			}
		}
	}

	uint8_t Router::OnTransportNeedWorstRemoteFractionLost(
	  RTC::Transport* /*transport*/, RTC::Producer* producer, uint32_t mappedSsrc)
	{
		MS_TRACE();

		const auto& consumers = this->mapProducerConsumers.at(producer);

		uint8_t worstRemoteFractionLost{ 0 };

		for (const auto* const consumer : consumers)
		{
			worstRemoteFractionLost =
			  std::max(consumer->GetWorstRemoteFractionLost(mappedSsrc), worstRemoteFractionLost);
		}

		return worstRemoteFractionLost;
	}

	void Router::OnTransportNewConsumer(
	  RTC::Transport* /*transport*/, RTC::Consumer* consumer, const std::string& producerId)
	{
		MS_TRACE();

		const auto mapProducersIt = this->mapProducers.find(producerId);

		if (mapProducersIt == this->mapProducers.end())
		{
			MS_THROW_NOT_FOUND_ERROR("Producer not found [producerId:%s]", producerId.c_str());
		}

		auto* const producer              = mapProducersIt->second;
		const auto mapProducerConsumersIt = this->mapProducerConsumers.find(producer);

		MS_ASSERT(
		  mapProducerConsumersIt != this->mapProducerConsumers.end(),
		  "Producer not present in mapProducerConsumers");
		MS_ASSERT(
		  !this->mapConsumerProducer.contains(consumer),
		  "Consumer already present in mapConsumerProducer");

		// The Consumer must consume exactly the encodings of the Producer, since
		// every stream of the Producer is handed to it by its mapped SSRC.
		const auto mappedSsrcs             = producer->GetMappedSsrcs();
		const auto& consumableRtpEncodings = consumer->GetConsumableRtpEncodings();

		if (consumableRtpEncodings.size() != mappedSsrcs.size())
		{
			MS_THROW_TYPE_ERROR("number of consumableRtpEncodings and Producer encodings do not match");
		}

		for (const auto& consumableRtpEncoding : consumableRtpEncodings)
		{
			if (std::ranges::find(mappedSsrcs, consumableRtpEncoding.ssrc) == mappedSsrcs.end())
			{
				MS_THROW_TYPE_ERROR(
				  "SSRC in consumableRtpEncodings is not a mapped SSRC of the Producer [ssrc:%" PRIu32 "]",
				  consumableRtpEncoding.ssrc);
			}
		}

		// Update the Consumer status based on the Producer status.
		if (producer->IsPaused())
		{
			consumer->ProducerPaused();
		}

		// Insert the Consumer in the maps.
		auto& consumers = mapProducerConsumersIt->second;

		consumers.insert(consumer);
		this->mapConsumerProducer[consumer] = producer;

		// Get all streams in the Producer and provide the Consumer with them.
		for (const auto& [rtpStream, mappedSsrc] : producer->GetRtpStreams())
		{
			consumer->ProducerRtpStream(rtpStream, mappedSsrc);
		}

		// Provide the Consumer with the scores of all streams in the Producer.
		consumer->ProducerRtpStreamScores(producer->GetRtpStreamScores());
	}

	void Router::OnTransportConsumerClosed(RTC::Transport* /*transport*/, RTC::Consumer* consumer)
	{
		MS_TRACE();

		// NOTE:
		// This callback is called when the Consumer has been closed but its Producer
		// remains alive, so the entry in `mapProducerConsumers` still exists and must
		// be removed.

		const auto mapConsumerProducerIt = this->mapConsumerProducer.find(consumer);

		MS_ASSERT(
		  mapConsumerProducerIt != this->mapConsumerProducer.end(),
		  "Consumer not present in mapConsumerProducer");

		// Get the associated Producer.
		auto* const producer              = mapConsumerProducerIt->second;
		const auto mapProducerConsumersIt = this->mapProducerConsumers.find(producer);

		MS_ASSERT(
		  mapProducerConsumersIt != this->mapProducerConsumers.end(),
		  "Producer not present in mapProducerConsumers");

		// Remove the Consumer from the set of Consumers of the Producer.
		auto& consumers = mapProducerConsumersIt->second;

		consumers.erase(consumer);

		// Remove the Consumer from the map.
		this->mapConsumerProducer.erase(mapConsumerProducerIt);
	}

	void Router::OnTransportConsumerProducerClosed(RTC::Transport* /*transport*/, RTC::Consumer* consumer)
	{
		MS_TRACE();

		// NOTE:
		// This callback is called when the Consumer has been closed because its
		// Producer was closed, so the entry in `mapProducerConsumers` has already been
		// removed.

		const auto mapConsumerProducerIt = this->mapConsumerProducer.find(consumer);

		MS_ASSERT(
		  mapConsumerProducerIt != this->mapConsumerProducer.end(),
		  "Consumer not present in mapConsumerProducer");

		// Remove the Consumer from the map.
		this->mapConsumerProducer.erase(mapConsumerProducerIt);
	}

	void Router::OnTransportConsumerKeyFrameRequested(
	  RTC::Transport* /*transport*/, RTC::Consumer* consumer, uint32_t mappedSsrc)
	{
		MS_TRACE();

		auto* const producer = this->mapConsumerProducer.at(consumer);

		producer->RequestKeyFrame(mappedSsrc);
	}

	void Router::OnTransportNewDataProducer(RTC::Transport* /*transport*/, RTC::DataProducer* dataProducer)
	{
		MS_TRACE();

		MS_ASSERT(
		  !this->mapDataProducerDataConsumers.contains(dataProducer),
		  "DataProducer already present in mapDataProducerDataConsumers");

		if (this->mapDataProducers.contains(dataProducer->id))
		{
			MS_THROW_ERROR(
			  "DataProducer already present in mapDataProducers [dataProducerId:%s]",
			  dataProducer->id.c_str());
		}

		// Insert the DataProducer in the maps.
		this->mapDataProducers[dataProducer->id] = dataProducer;
		this->mapDataProducerDataConsumers[dataProducer];
	}

	void Router::OnTransportDataProducerClosed(RTC::Transport* /*transport*/, RTC::DataProducer* dataProducer)
	{
		MS_TRACE();

		const auto mapDataProducerDataConsumersIt = this->mapDataProducerDataConsumers.find(dataProducer);
		const auto mapDataProducersIt = this->mapDataProducers.find(dataProducer->id);

		MS_ASSERT(
		  mapDataProducerDataConsumersIt != this->mapDataProducerDataConsumers.end(),
		  "DataProducer not present in mapDataProducerDataConsumers");
		MS_ASSERT(
		  mapDataProducersIt != this->mapDataProducers.end(),
		  "DataProducer not present in mapDataProducers");

		// Close all DataConsumers associated to the closed DataProducer.
		const auto& dataConsumers = mapDataProducerDataConsumersIt->second;

		// NOTE: While iterating the set of DataConsumers, we call
		// `DataProducerClosed()` on each one, which will end calling
		// `Router::OnTransportDataConsumerDataProducerClosed()`, which will remove the
		// DataConsumer from `mapDataConsumerDataProducer` but won't remove the closed
		// DataConsumer from the set of DataConsumers in `mapDataProducerDataConsumers`
		// (here will erase the complete entry in that map).
		for (auto* const dataConsumer : dataConsumers)
		{
			// Call `dataConsumer->DataProducerClosed()` so the DataConsumer will notify
			// the Node process, will notify its Transport, and its Transport will
			// delete the DataConsumer.
			dataConsumer->DataProducerClosed();
		}

		// Remove the DataProducer from the maps.
		this->mapDataProducers.erase(mapDataProducersIt);
		this->mapDataProducerDataConsumers.erase(mapDataProducerDataConsumersIt);
	}

	void Router::OnTransportDataProducerPaused(RTC::Transport* /*transport*/, RTC::DataProducer* dataProducer)
	{
		MS_TRACE();

		const auto& dataConsumers = this->mapDataProducerDataConsumers.at(dataProducer);

		for (auto* const dataConsumer : dataConsumers)
		{
			dataConsumer->DataProducerPaused();
		}
	}

	void Router::OnTransportDataProducerResumed(
	  RTC::Transport* /*transport*/, RTC::DataProducer* dataProducer)
	{
		MS_TRACE();

		const auto& dataConsumers = this->mapDataProducerDataConsumers.at(dataProducer);

		for (auto* const dataConsumer : dataConsumers)
		{
			dataConsumer->DataProducerResumed();
		}
	}

	void Router::OnTransportDataProducerMessageReceived(
	  RTC::Transport* /*transport*/,
	  RTC::DataProducer* dataProducer,
	  RTC::SCTP::Message message,
	  const std::vector<uint16_t>& subchannels,
	  std::optional<uint16_t> requiredSubchannel,
	  std::optional<uint16_t> ignoredSubchannel)
	{
		MS_TRACE();

		const auto& dataConsumers = this->mapDataProducerDataConsumers.at(dataProducer);

		const auto getStreamId = [](const RTC::DataConsumer* dataConsumer) -> uint16_t
		{
			return dataConsumer->GetType() == DataConsumer::Type::SCTP
			         ? dataConsumer->GetSctpStreamParameters().streamId
							 : 0;
		};

		// NOTE: We don't send the message to a matching DataConsumer right away.
		// Instead we hold it as pending until we know whether there is another
		// matching DataConsumer after it. This way just the last matching one needs
		// no message clone since it can take ownership of the original message.
		RTC::DataConsumer* pendingDataConsumer{ nullptr };

		for (auto* const dataConsumer : dataConsumers)
		{
			// Verify subchannels first to avoid cloning the message needlessly.
			if (!dataConsumer->IsActive() || !dataConsumer->VerifySubchannels(subchannels, requiredSubchannel, ignoredSubchannel))
			{
				continue;
			}

			// There is a matching DataConsumer after the pending one, so the pending
			// one must be given a clone of the message.
			// NOTE: Here we are cloning the message before passing it to the
			// DataConsumer because each DataConsumer will pass std::move(message)
			// internally to its SCTP association.
			if (pendingDataConsumer)
			{
				auto clonedMessage = message.Clone();

				// We must update the message's `streamId` for each destination
				// DataConsumer.
				clonedMessage.SetStreamId(getStreamId(pendingDataConsumer));

				pendingDataConsumer->SendMessage(
				  std::move(clonedMessage), subchannels, requiredSubchannel, ignoredSubchannel);
			}

			pendingDataConsumer = dataConsumer;
		}

		// The last matching DataConsumer (if any) takes ownership of the original
		// message.
		if (pendingDataConsumer)
		{
			// We must update the message's `streamId` for each destination
			// DataConsumer.
			message.SetStreamId(getStreamId(pendingDataConsumer));

			pendingDataConsumer->SendMessage(
			  std::move(message), subchannels, requiredSubchannel, ignoredSubchannel);
		}
	}

	void Router::OnTransportNewDataConsumer(
	  RTC::Transport* /*transport*/, RTC::DataConsumer* dataConsumer, const std::string& dataProducerId)
	{
		MS_TRACE();

		const auto mapDataProducersIt = this->mapDataProducers.find(dataProducerId);

		if (mapDataProducersIt == this->mapDataProducers.end())
		{
			MS_THROW_NOT_FOUND_ERROR("DataProducer not found [dataProducerId:%s]", dataProducerId.c_str());
		}

		auto* const dataProducer = mapDataProducersIt->second;
		const auto mapDataProducerDataConsumersIt = this->mapDataProducerDataConsumers.find(dataProducer);

		MS_ASSERT(
		  mapDataProducerDataConsumersIt != this->mapDataProducerDataConsumers.end(),
		  "DataProducer not present in mapDataProducerDataConsumers");
		MS_ASSERT(
		  !this->mapDataConsumerDataProducer.contains(dataConsumer),
		  "DataConsumer already present in mapDataConsumerDataProducer");

		// Update the DataConsumer status based on the DataProducer status.
		if (dataProducer->IsPaused())
		{
			dataConsumer->DataProducerPaused();
		}

		// Insert the DataConsumer in the maps.
		auto& dataConsumers = mapDataProducerDataConsumersIt->second;

		dataConsumers.insert(dataConsumer);
		this->mapDataConsumerDataProducer[dataConsumer] = dataProducer;
	}

	void Router::OnTransportDataConsumerClosed(RTC::Transport* /*transport*/, RTC::DataConsumer* dataConsumer)
	{
		MS_TRACE();

		// NOTE:
		// This callback is called when the DataConsumer has been closed but its
		// DataProducer remains alive, so the entry in `mapDataProducerDataConsumers`
		// still exists and must be removed.

		const auto mapDataConsumerDataProducerIt = this->mapDataConsumerDataProducer.find(dataConsumer);

		MS_ASSERT(
		  mapDataConsumerDataProducerIt != this->mapDataConsumerDataProducer.end(),
		  "DataConsumer not present in mapDataConsumerDataProducer");

		// Get the associated DataProducer.
		auto* const dataProducer = mapDataConsumerDataProducerIt->second;
		const auto mapDataProducerDataConsumersIt = this->mapDataProducerDataConsumers.find(dataProducer);

		MS_ASSERT(
		  mapDataProducerDataConsumersIt != this->mapDataProducerDataConsumers.end(),
		  "DataProducer not present in mapDataProducerDataConsumers");

		// Remove the DataConsumer from the set of DataConsumers of the DataProducer.
		auto& dataConsumers = mapDataProducerDataConsumersIt->second;

		dataConsumers.erase(dataConsumer);

		// Remove the DataConsumer from the map.
		this->mapDataConsumerDataProducer.erase(mapDataConsumerDataProducerIt);
	}

	void Router::OnTransportDataConsumerDataProducerClosed(
	  RTC::Transport* /*transport*/, RTC::DataConsumer* dataConsumer)
	{
		MS_TRACE();

		// NOTE:
		// This callback is called when the DataConsumer has been closed because its
		// DataProducer was closed, so the entry in `mapDataProducerDataConsumers` has
		// already been removed.

		const auto mapDataConsumerDataProducerIt = this->mapDataConsumerDataProducer.find(dataConsumer);

		MS_ASSERT(
		  mapDataConsumerDataProducerIt != this->mapDataConsumerDataProducer.end(),
		  "DataConsumer not present in mapDataConsumerDataProducer");

		// Remove the DataConsumer from the map.
		this->mapDataConsumerDataProducer.erase(mapDataConsumerDataProducerIt);
	}

	void Router::OnTransportListenServerClosed(RTC::Transport* transport)
	{
		MS_TRACE();

		MS_ASSERT(this->mapTransports.contains(transport->id), "Transport not present in mapTransports");

		// Remove it from the map. The extracted entry also keeps the Transport alive,
		// so `transport` remains valid below, and deletes it when leaving this block.
		const auto extractedTransport = this->mapTransports.extract(transport->id);

		// Tell the Transport to close all its Producers and Consumers so it will
		// notify us about their closures.
		transport->CloseProducersAndConsumers();
	}

	RTC::Producer* Router::RtpObserverGetProducer(RTC::RtpObserver* /*rtpObserver*/, const std::string& id)
	{
		MS_TRACE();

		const auto it = this->mapProducers.find(id);

		if (it == this->mapProducers.end())
		{
			MS_THROW_NOT_FOUND_ERROR("Producer not found");
		}

		auto* const producer = it->second;

		return producer;
	}

	void Router::OnRtpObserverAddProducer(RTC::RtpObserver* rtpObserver, RTC::Producer* producer)
	{
		MS_TRACE();

		// Add to the map.
		this->mapProducerRtpObservers[producer].insert(rtpObserver);
	}

	void Router::OnRtpObserverRemoveProducer(RTC::RtpObserver* rtpObserver, RTC::Producer* producer)
	{
		MS_TRACE();

		// Remove from the map.
		this->mapProducerRtpObservers[producer].erase(rtpObserver);
	}
} // namespace RTC
