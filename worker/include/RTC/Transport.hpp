#ifndef MS_RTC_TRANSPORT_HPP
#define MS_RTC_TRANSPORT_HPP

#include "common.hpp"
#include "channel/ChannelNotification.hpp"
#include "channel/ChannelRequest.hpp"
#include "channel/ChannelSocket.hpp"
#include "handles/SendCallbacks.hpp"
#include "handles/TimerHandleInterface.hpp"
#include "RTC/BWE/BitrateAllocator.hpp"
#include "RTC/BWE/ReceiverTransportCongestionController.hpp"
#include "RTC/BWE/SenderTransportCongestionController.hpp"
#include "RTC/Consumer.hpp"
#include "RTC/DTLS/DtlsTypes.hpp"
#include "RTC/DataConsumer.hpp"
#include "RTC/DataProducer.hpp"
#include "RTC/ICE/IceTypes.hpp"
#include "RTC/Producer.hpp"
#include "RTC/RTCP/packet/AnyReportPacket.hpp"
#include "RTC/RTCP/packet/CompoundPacket.hpp"
#include "RTC/RTCP/packet/Packet.hpp"
#include "RTC/RTP/Packet.hpp"
#include "RTC/RTP/RtpRateCalculator.hpp"
#include "RTC/RTP/RtpStreamRecv.hpp"
#include "RTC/RTP/RtpStreamSend.hpp"
#include "RTC/RTP/RtpTypes.hpp"
#include "RTC/RateCalculator.hpp"
#include "RTC/RemoteCaptureTimeEstimator.hpp"
#include "RTC/RtpListener.hpp"
#include "RTC/RttCalculator.hpp"
#include "RTC/SCTP/public/AssociationInterface.hpp"
#include "RTC/SCTP/public/AssociationListenerInterface.hpp"
#include "RTC/SCTP/public/Message.hpp"
#include "RTC/SCTP/public/SctpTypes.hpp"
#include "RTC/SRTP/SrtpTypes.hpp"
#include "RTC/SctpListener.hpp"
#include "RTC/StatsCollector.hpp"
#include "RTC/TransportTypes.hpp"
#include "SharedInterface.hpp"
#include <FBS/RTC/Transport.h>
#ifdef MS_RTC_LOGGER_SEND_BURST
#include "RTC/RtcLogger/SendBurst.hpp"
#endif
#include <flatbuffers/buffer.h>
#include <flatbuffers/flatbuffer_builder.h>
#include <ankerl/unordered_dense.h>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace RTC
{
	class Transport : public RTC::Producer::Listener,
	                  public RTC::Consumer::Listener,
	                  public RTC::DataProducer::Listener,
	                  public RTC::DataConsumer::Listener,
	                  public RTC::SCTP::AssociationListenerInterface,
	                  public RTC::RttCalculator::Listener,
	                  public RTC::BWE::SenderTransportCongestionController::Listener,
	                  public RTC::BWE::ReceiverTransportCongestionController::Listener,
	                  public Channel::ChannelSocket::RequestHandler,
	                  public Channel::ChannelSocket::NotificationHandler,
	                  public TimerHandleInterface::Listener
	{
	public:
		class Listener
		{
		public:
			virtual ~Listener() = default;

		public:
			virtual void OnTransportNewProducer(RTC::Transport* transport, RTC::Producer* producer) = 0;

			virtual void OnTransportProducerClosed(RTC::Transport* transport, RTC::Producer* producer) = 0;

			virtual void OnTransportProducerPaused(RTC::Transport* transport, RTC::Producer* producer) = 0;

			virtual void OnTransportProducerResumed(RTC::Transport* transport, RTC::Producer* producer) = 0;

			virtual void OnTransportProducerNewRtpStream(
			  RTC::Transport* transport,
			  RTC::Producer* producer,
			  RTC::RTP::RtpStreamRecv* rtpStream,
			  uint32_t mappedSsrc) = 0;

			virtual void OnTransportProducerRtpStreamScore(
			  RTC::Transport* transport,
			  RTC::Producer* producer,
			  const RTC::RTP::RtpStreamRecv* rtpStream,
			  uint8_t score,
			  uint8_t previousScore) = 0;

			virtual void OnTransportProducerRtcpSenderReport(
			  RTC::Transport* transport,
			  RTC::Producer* producer,
			  const RTC::RTP::RtpStreamRecv* rtpStream,
			  bool first) = 0;

			virtual void OnTransportProducerSpatialLayerActivityChanged(
			  RTC::Transport* transport,
			  RTC::Producer* producer,
			  const RTC::RTP::RtpStreamRecv* rtpStream,
			  uint8_t spatialLayer,
			  bool isActive) = 0;

			virtual void OnTransportProducerRtpPacketReceived(
			  RTC::Transport* transport, RTC::Producer* producer, RTC::RTP::Packet* packet) = 0;

			/**
			 * Obtains the worst remote fraction lost of all the Consumers consuming the
			 * given mapped SSRC of the given Producer.
			 */
			virtual uint8_t OnTransportNeedWorstRemoteFractionLost(
			  RTC::Transport* transport, RTC::Producer* producer, uint32_t mappedSsrc) = 0;

			virtual void OnTransportNewConsumer(
			  RTC::Transport* transport, RTC::Consumer* consumer, const std::string& producerId) = 0;

			virtual void OnTransportConsumerClosed(RTC::Transport* transport, RTC::Consumer* consumer) = 0;

			virtual void OnTransportConsumerProducerClosed(
			  RTC::Transport* transport, RTC::Consumer* consumer) = 0;

			virtual void OnTransportDataProducerPaused(
			  RTC::Transport* transport, RTC::DataProducer* dataProducer) = 0;

			virtual void OnTransportDataProducerResumed(
			  RTC::Transport* transport, RTC::DataProducer* dataProducer) = 0;

			virtual void OnTransportConsumerKeyFrameRequested(
			  RTC::Transport* transport, RTC::Consumer* consumer, uint32_t mappedSsrc) = 0;

			virtual void OnTransportNewDataProducer(
			  RTC::Transport* transport, RTC::DataProducer* dataProducer) = 0;

			virtual void OnTransportDataProducerClosed(
			  RTC::Transport* transport, RTC::DataProducer* dataProducer) = 0;

			virtual void OnTransportDataProducerMessageReceived(
			  RTC::Transport* transport,
			  RTC::DataProducer* dataProducer,
			  RTC::SCTP::Message message,
			  const std::vector<uint16_t>& subchannels,
			  std::optional<uint16_t> requiredSubchannel,
			  std::optional<uint16_t> ignoredSubchannel) = 0;

			virtual void OnTransportNewDataConsumer(
			  RTC::Transport* transport,
			  RTC::DataConsumer* dataConsumer,
			  const std::string& dataProducerId) = 0;

			virtual void OnTransportDataConsumerClosed(
			  RTC::Transport* transport, RTC::DataConsumer* dataConsumer) = 0;

			virtual void OnTransportDataConsumerDataProducerClosed(
			  RTC::Transport* transport, RTC::DataConsumer* dataConsumer) = 0;

			virtual void OnTransportListenServerClosed(RTC::Transport* transport) = 0;
		};

	private:
		/**
		 * RTCP Receiver Reference Time Extended Report received from a remote
		 * SSRC, to be answered with a DLRR sub-block.
		 */
		struct ReceivedReceiverReferenceTime
		{
			/**
			 * Middle 32 bits of its NTP timestamp, which the DLRR sub-block returns
			 * as LRR.
			 */
			uint32_t compactNtp;
			/**
			 * Instant at which it was received.
			 */
			int64_t receivedAtUs;
		};

	protected:
		/**
		 * Transport stats that depend on the kind of transport. Fields that do not
		 * apply stay empty.
		 */
		struct PerTransportStats
		{
			std::optional<RTC::ICE::Types::IceRole> iceRole;
			std::optional<std::string_view> iceLocalUsernameFragment;
			std::optional<RTC::ICE::Types::IceState> iceState;
			std::optional<std::string_view> selectedTupleId;
			std::optional<uint32_t> selectedTupleChanges;
			std::optional<RTC::DTLS::Types::DtlsState> dtlsState;
			std::optional<RTC::DTLS::Types::DtlsRole> dtlsRole;
			std::optional<RTC::DTLS::Types::DtlsVersion> tlsVersion;
			std::optional<std::string_view> dtlsCipher;
			std::optional<std::string_view> tlsGroup;
			std::optional<std::string_view> localCertificateId;
			std::optional<std::string_view> remoteCertificateId;
			std::optional<RTC::SRTP::Types::SrtpCryptoSuite> srtpCipher;
		};

	public:
		/**
		 * @param requireSctpStateCookieAuthentication - Whether the SCTP association
		 *   (if enabled) must authenticate received State Cookies. This must be
		 *   `true` for transports whose SCTP traffic is not protected by DTLS
		 *   (`PlainTransport` and `PipeTransport`).
		 * @param maxSubchannelsHeaderLen - Maximum length of the subchannels header
		 *   that this Transport prepends to the payload of the messages its
		 *   DataConsumers send, and removes from the payload of the messages its
		 *   DataProducers receive. That header is internal, so the SCTP association
		 *   must allow for it on top of the configured message size limits.
		 */
		Transport(
		  SharedInterface* shared,
		  const std::string& id,
		  RTC::Transport::Listener* listener,
		  const FBS::RTC::TransportOptions* options,
		  bool requireSctpStateCookieAuthentication,
		  size_t maxSubchannelsHeaderLen);

		~Transport() override;

	public:
		void CloseProducersAndConsumers();

		void ListenServerClosed();

	public:
		// Methods inherited from Channel::ChannelSocket::RequestHandler.

		void HandleRequest(Channel::ChannelRequest* request) override;

	public:
		// Methods inherited from Channel::ChannelSocket::NotificationHandler.

		void HandleNotification(Channel::ChannelNotification* notification) override;

	protected:
		flatbuffers::Offset<FBS::RTC::TransportBaseDump> FillBufferBase(
		  flatbuffers::FlatBufferBuilder& builder) const;

		/**
		 * Adds the stats objects common to every transport. A subclass with stats
		 * objects of its own overrides it, calls this one and adds them.
		 */
		virtual void FillBufferStats(
		  flatbuffers::FlatBufferBuilder& builder, RTC::StatsCollector& statsCollector);

		/**
		 * Must be called from the subclass.
		 */
		virtual void SetDestroying() final;

		virtual void Connected() final;

		virtual void Disconnected() final;

		virtual void RouteChanged() final;

		/**
		 * Must be called from the subclass whenever `GetPacketOverhead()` changes
		 * for any reason other than a route change, such as an SRTP session
		 * created or removed.
		 */
		virtual void PacketOverheadChanged() final;

		virtual void PacketReceived(size_t len) final;

		virtual void PacketSent(size_t len) final;

		virtual void ReceiveRtpPacket(RTC::RTP::Packet* packet, int64_t receivedAtUs) final;

		/**
		 * Count a received SRTP packet that failed to be decrypted in the stream of
		 * the Producer it belongs to, if any.
		 *
		 * @param packet - The packet as received. Its RTP header is not encrypted.
		 */
		virtual void ReceiveRtpPacketFailedDecryption(const RTC::RTP::Packet* packet) final;

		virtual void ReceiveRtcpCompoundPacket(
		  const RTC::RTCP::CompoundPacket* compoundPacket, int64_t receivedAtUs) final;

		virtual void ReceiveSctpData(const uint8_t* data, size_t len, int64_t receivedAtUs) final;

		virtual void SendSctpMessage(
		  RTC::DataConsumer* dataConsumer,
		  RTC::SCTP::Message message,
		  onMessageQueuedCallback cb = {}) final;

	private:
		virtual bool IsCongestionControlSupported() const = 0;

		virtual bool IsPipe() const = 0;

		virtual RTC::Producer* AssertAndGetProducerById(
		  const std::string& producerId, std::string_view method) const final;

		virtual RTC::Consumer* AssertAndGetConsumerById(
		  const std::string& consumerId, std::string_view method) const final;

		virtual RTC::Consumer* GetConsumerByMediaSsrc(uint32_t ssrc) const final;

		virtual RTC::Consumer* GetConsumerByRtxSsrc(uint32_t ssrc) const final;

		virtual RTC::DataProducer* AssertAndGetDataProducerById(
		  const std::string& dataProducerId, std::string_view method) const final;

		virtual RTC::DataConsumer* AssertAndGetDataConsumerById(
		  const std::string& dataConsumerId, std::string_view method) const final;

		virtual RTC::DataConsumer* GetSctpDataConsumerByStreamId(uint16_t streamId) const final;

		virtual void CheckNoProducer(const std::string& producerId, std::string_view method) const final;

		virtual void CheckNoConsumer(const std::string& consumerId, std::string_view method) const final;

		virtual void CheckNoDataProducer(
		  const std::string& dataProducerId, std::string_view method) const final;

		virtual void CheckNoDataConsumer(
		  const std::string& dataConsumerId, std::string_view method) const final;

		virtual void CheckNoSctpDataConsumer(uint16_t streamId, std::string_view method) const final;

		virtual bool IsConnected() const = 0;

		/**
		 * Bytes that every RTP packet sent through this transport carries on top of
		 * its own length once it's on the network, or zero while no path has been
		 * chosen yet.
		 *
		 * @remarks
		 * - It is the IP and UDP or TCP headers of the path in use plus, if the
		 *   transport uses SRTP, the authentication tag that SRTP appends to each
		 *   RTP packet.
		 * - Whenever it changes, the subclass must call `RouteChanged()` or
		 *   `PacketOverheadChanged()`.
		 */
		virtual size_t GetPacketOverhead() const = 0;

		/**
		 * Bytes that protecting a received RTP packet added to it (the SRTP
		 * authentication tag), or 0 if received RTP is not protected.
		 */
		virtual size_t GetRecvRtpTrailerLength() const = 0;

		/**
		 * Bytes that protecting a sent RTP packet adds to it (the SRTP
		 * authentication tag), or 0 if sent RTP is not protected.
		 */
		virtual size_t GetSendRtpTrailerLength() const = 0;

		virtual void FillPerTransportStats(PerTransportStats& perTransportStats) const = 0;

		virtual void SendRtpPacket(
		  RTC::Consumer* consumer, RTC::RTP::Packet* packet, onSendCallback cb = {}) = 0;

		virtual void HandleRtcpPacket(const RTC::RTCP::Packet* packet, int64_t receivedAtUs) final;

		virtual void HandleRtcpReportBlocks(
		  const RTC::RTCP::AnyReportPacket* reportPacket, int64_t receivedAtUs) final;

		virtual void SendRtcp(int64_t nowUs) final;

		virtual void SendRtcpPacket(const RTC::RTCP::Packet* packet) = 0;

		virtual void SendRtcpCompoundPacket(const RTC::RTCP::CompoundPacket* compoundPacket) = 0;

		virtual void SendMessage(
		  RTC::DataConsumer* dataConsumer, RTC::SCTP::Message message, onMessageQueuedCallback cb = {}) = 0;

		virtual bool SendData(const uint8_t* data, size_t len) = 0;

		virtual void RecvStreamClosed(uint32_t ssrc) = 0;

		virtual void SendStreamClosed(uint32_t ssrc) = 0;

		/**
		 * Build the sender congestion controller if this Transport may run one, is
		 * connected and has something to send, and tell it what depends on the
		 * Consumers and on the path, which both change over time.
		 *
		 * @remarks
		 * - A Transport with no Consumer must not run it, since telling it that the
		 *   network is available is what starts the RTP probing.
		 * - It is called again whenever a Consumer is added and whenever the
		 *   Transport connects, so it must be safe to call with it already built.
		 * - It must also be called whenever the path to the remote endpoint
		 *   changes, since the overhead of every packet is read again here and a
		 *   path of another kind carries a different one, which moves what the rate
		 *   control believes it sent.
		 *
		 * @returns Whether this call is the one that built it, which is what tells
		 *   the caller that whatever only applies once has to be done now.
		 */
		virtual bool MayCreateOrUpdateSenderTransportCongestionController() final;

		/**
		 * Build the receiver congestion controller if this Transport may run one, is
		 * connected and receives a stream whose sender can be told about the link.
		 *
		 * @remarks
		 * - A peer that negotiated neither transport-cc nor REMB cannot be told
		 *   anything, so there is nothing to run.
		 *
		 * @returns Whether this call is the one that built it, which is what tells
		 *   the caller that whatever only applies once has to be done now.
		 */
		virtual bool MayCreateReceiverTransportCongestionController() final;

		/**
		 * Bring the bitrate bounds and the initial available outgoing bitrate into
		 * a set of values that make sense together.
		 *
		 * @remarks
		 * - Called after every change of any of them, so that whoever reads them
		 *   never has to wonder.
		 */
		virtual void MayFixBweBitrateLimits() final;

		virtual void DistributeAvailableOutgoingBitrate() final;

		virtual void ComputeOutgoingDesiredBitrate() final;

		virtual void EmitTraceEventProbationType(RTC::RTP::Packet* packet) const final;

		virtual void EmitTraceEventBweType() const final;

	public:
		// Pure virtual methods inherited from RTC::Producer::Listener.

		void OnProducerPacketReceived(RTC::Producer* producer, size_t len) override;

		void OnProducerReceiveRtpPacket(
		  RTC::Producer* producer, RTC::RTP::Packet* packet, int64_t receivedAtUs) override;

		void OnProducerPaused(RTC::Producer* producer) override;

		void OnProducerResumed(RTC::Producer* producer) override;

		void OnProducerNewRtpStream(
		  RTC::Producer* producer, RTC::RTP::RtpStreamRecv* rtpStream, uint32_t mappedSsrc) override;

		void OnProducerRtpStreamScore(
		  RTC::Producer* producer,
		  const RTC::RTP::RtpStreamRecv* rtpStream,
		  uint8_t score,
		  uint8_t previousScore) override;

		void OnProducerRtcpSenderReport(
		  RTC::Producer* producer, const RTC::RTP::RtpStreamRecv* rtpStream, bool first) override;

		void OnProducerSpatialLayerActivityChanged(
		  RTC::Producer* producer,
		  const RTC::RTP::RtpStreamRecv* rtpStream,
		  uint8_t spatialLayer,
		  bool isActive) override;

		void OnProducerRtpPacketReceived(RTC::Producer* producer, RTC::RTP::Packet* packet) override;

		void OnProducerSendRtcpPacket(RTC::Producer* producer, const RTC::RTCP::Packet* packet) override;

		uint8_t OnProducerNeedWorstRemoteFractionLost(RTC::Producer* producer, uint32_t mappedSsrc) override;

		std::optional<int64_t> OnProducerNeedLocalCaptureAtUs(
		  RTC::Producer* producer, const RTC::RTP::RtpStreamRecv* rtpStream, uint32_t ts) override;

		std::optional<int64_t> OnProducerNeedRemoteClockOffsetUs(const RTC::Producer* producer) override;

	public:
		// Pure virtual methods inherited from RTC::Consumer::Listener.

		void OnConsumerSendRtpPacket(
		  RTC::Consumer* consumer,
		  RTC::RTP::Packet* packet,
		  const std::shared_ptr<RTC::RTP::RtpStreamSend::DiscardedOnSend>& discardedOnSend) override;

		void OnConsumerRetransmitRtpPacket(
		  RTC::Consumer* consumer,
		  RTC::RTP::Packet* packet,
		  const std::shared_ptr<RTC::RTP::RtpStreamSend::DiscardedOnSend>& discardedOnSend) override;

		void OnConsumerKeyFrameRequested(RTC::Consumer* consumer, uint32_t mappedSsrc) override;

		void OnConsumerNeedBitrateChange(RTC::Consumer* consumer) override;

		void OnConsumerProducerClosed(RTC::Consumer* consumer) override;

	public:
		// Pure virtual methods inherited from RTC::DataProducer::Listener.

		void OnDataProducerPacketReceived(RTC::DataProducer* dataProducer, size_t len) override;

		void OnDataProducerMessageReceived(
		  RTC::DataProducer* dataProducer,
		  RTC::SCTP::Message message,
		  const std::vector<uint16_t>& subchannels,
		  std::optional<uint16_t> requiredSubchannel,
		  std::optional<uint16_t> ignoredSubchannel) override;

		RTC::SCTP::Types::AssociationState OnDataProducerNeedSctpState(
		  const RTC::DataProducer* dataProducer) const override;

		void OnDataProducerPaused(RTC::DataProducer* dataProducer) override;

		void OnDataProducerResumed(RTC::DataProducer* dataProducer) override;

	public:
		// Pure virtual methods inherited from RTC::DataConsumer::Listener.

		void OnDataConsumerSendMessage(
		  RTC::DataConsumer* dataConsumer, RTC::SCTP::Message message, onMessageQueuedCallback cb) override;

		void OnDataConsumerNeedBufferedAmount(
		  const RTC::DataConsumer* dataConsumer, uint32_t& bufferedAmount) const override;

		void OnDataConsumerNeedBufferedAmountLowThreshold(
		  const RTC::DataConsumer* dataConsumer, uint32_t& bufferedAmountLowThreshold) const override;

		RTC::SCTP::Types::AssociationState OnDataConsumerNeedSctpState(
		  const RTC::DataConsumer* dataConsumer) const override;

		void OnDataConsumerSetBufferedAmountLowThreshold(
		  RTC::DataConsumer* dataConsumer, uint32_t bytes) const override;

		void OnDataConsumerDataProducerClosed(RTC::DataConsumer* dataConsumer) override;

	public:
		// Pure virtual methods inherited from RTC::SCTP::AssociationListenerInterface.

		bool OnAssociationSendData(const uint8_t* data, size_t len) override;

		void OnAssociationConnecting() override;

		void OnAssociationConnected() override;

		void OnAssociationFailed(RTC::SCTP::Types::ErrorKind errorKind, std::string_view errorMessage) override;

		void OnAssociationClosed(RTC::SCTP::Types::ErrorKind errorKind, std::string_view errorMessage) override;

		void OnAssociationRestarted() override;

		void OnAssociationError(RTC::SCTP::Types::ErrorKind errorKind, std::string_view errorMessage) override;

		void OnAssociationMessageReceived(RTC::SCTP::Message message) override;

		void OnAssociationStreamsResetPerformed(std::span<const uint16_t> outboundStreamIds) override;

		void OnAssociationStreamsResetFailed(
		  std::span<const uint16_t> outboundStreamIds, std::string_view errorMessage) override;

		void OnAssociationInboundStreamsReset(std::span<const uint16_t> inboundStreamIds) override;

		void OnAssociationStreamBufferedAmountLow(uint16_t streamId) override;

		void OnAssociationTotalBufferedAmountLow() override;

		bool OnAssociationIsTransportReadyForSctp() override;

	public:
		// Pure virtual methods inherited from RTC::RttCalculator::Listener.

		void OnRttCalculatorRttUpdated(
		  RTC::RttCalculator* rttCalculator, int64_t avgRttMs, int64_t maxRttMs) override;

	public:
		// Pure virtual methods inherited from RTC::BWE::SenderTransportCongestionController::Listener.

		void OnSenderTransportCongestionControllerTargetBitrate(
		  RTC::BWE::SenderTransportCongestionController* senderTransportCongestionController,
		  int64_t targetBitrate) override;

		void OnSenderTransportCongestionControllerSendRtpProbePacket(
		  RTC::BWE::SenderTransportCongestionController* senderTransportCongestionController,
		  RTC::RTP::Packet* packet,
		  std::optional<int64_t> sequenceNumber) override;

	public:
		// Pure virtual methods inherited from RTC::BWE::ReceiverTransportCongestionController::Listener.

		void OnReceiverTransportCongestionControllerSendRtcpPacket(
		  RTC::BWE::ReceiverTransportCongestionController* receiverTransportCongestionController,
		  const RTC::RTCP::Packet* packet) override;

	public:
		// Pure virtual methods inherited from TimerHandleInterface::Listener.

		void OnTimer(TimerHandleInterface* timer) override;

	public:
		const std::string id;
		/**
		 * Id of the transport stats object.
		 */
		const std::string statsId;

	protected:
		SharedInterface* const shared;

	private:
		Listener* const listener;
		ankerl::unordered_dense::map<std::string, std::unique_ptr<RTC::Producer>> mapProducers;
		ankerl::unordered_dense::map<std::string, std::unique_ptr<RTC::Consumer>> mapConsumers;
		ankerl::unordered_dense::map<std::string, std::unique_ptr<RTC::DataProducer>> mapDataProducers;
		ankerl::unordered_dense::map<std::string, std::unique_ptr<RTC::DataConsumer>> mapDataConsumers;
		ankerl::unordered_dense::map<uint16_t, RTC::DataConsumer*> mapSctpStreamIdDataConsumers;
		ankerl::unordered_dense::map<uint32_t, RTC::Consumer*> mapSsrcConsumer;
		ankerl::unordered_dense::map<uint32_t, RTC::Consumer*> mapRtxSsrcConsumer;
		/**
		 * Capture time estimator of each sender publishing to this Transport, keyed by
		 * its CNAME.
		 */
		ankerl::unordered_dense::map<std::string, RTC::RemoteCaptureTimeEstimator>
		  mapCnameRemoteCaptureTimeEstimator;
		const std::unique_ptr<TimerHandleInterface> rtcpTimer;
		std::unique_ptr<RTC::SCTP::AssociationInterface> sctpAssociation;
		const bool enableBwe;
		/**
		 * NOTE: Shared pointer rather than unique because the send callbacks hold a
		 * weak reference to it, since they may be invoked after this Transport is
		 * gone.
		 */
		std::shared_ptr<RTC::BWE::SenderTransportCongestionController> senderTransportCongestionController;
		std::unique_ptr<RTC::BWE::ReceiverTransportCongestionController> receiverTransportCongestionController;
		/**
		 * Whether this Transport allows direct communication.
		 */
		const bool direct;
		bool isDestroying{ false };
		RTC::RTP::Types::ExtensionMapping recvRtpExtensionMapping;
		RTC::RtpListener rtpListener;
		RTC::SctpListener sctpListener;
		/**
		 * Packets received: RTP, RTCP, DTLS and SCTP. A packet is a UDP datagram or
		 * a framed TCP message, whatever it carries. Without network, an RTP or RTCP
		 * packet or a data message received through the API. STUN and unknown
		 * packets are not counted.
		 */
		uint64_t packetsReceived{ 0 };
		/**
		 * Packets sent: RTP, RTCP, DTLS and SCTP. A packet is a UDP datagram or a
		 * framed TCP message, whatever it carries. Without network, an RTP or RTCP
		 * packet or a data message sent through the API. STUN is not counted.
		 */
		uint64_t packetsSent{ 0 };
		/**
		 * Bytes and bitrate of the same packets as `packetsReceived`.
		 */
		RTC::RateCalculator recvTransmission;
		/**
		 * Bytes and bitrate of the same packets as `packetsSent`.
		 */
		RTC::RateCalculator sendTransmission;
		/**
		 * RTP media packets accepted by a Producer, retransmissions excluded. Whole
		 * packet (header and padding included), SRTP tag included.
		 */
		RTC::RTP::RtpRateCalculator recvRtpTransmission;
		/**
		 * RTP media packets sent by a Consumer, retransmissions and probation
		 * excluded. Whole packet (header and padding included), SRTP tag included.
		 */
		RTC::RTP::RtpRateCalculator sendRtpTransmission;
		/**
		 * RTP retransmissions accepted by a Producer, with or without RTX. Whole
		 * packet (header and padding included), SRTP tag included.
		 */
		RTC::RTP::RtpRateCalculator recvRetransmittedRtpTransmission;
		/**
		 * RTP retransmissions sent by a Consumer, with or without RTX. Whole packet
		 * (header and padding included), SRTP tag included.
		 */
		RTC::RTP::RtpRateCalculator sendRetransmittedRtpTransmission;
		/**
		 * RTP probation packets sent by the BWE. Whole packet (header and padding
		 * included), SRTP tag included.
		 */
		RTC::RTP::RtpRateCalculator sendRtpProbationTransmission;
		/**
		 * Shares the available outgoing bitrate out among the Consumers.
		 */
		RTC::BWE::BitrateAllocator bitrateAllocator;
		/**
		 * Round trip time of this Transport, out of what its RTP streams measure.
		 */
		RTC::RttCalculator rttCalculator;
		/**
		 * RTCP Receiver Reference Time Extended Reports received and not yet
		 * answered with a DLRR sub-block, keyed by the SSRC of the XR packet that
		 * carried each one.
		 */
		ankerl::unordered_dense::map<uint32_t, ReceivedReceiverReferenceTime> receivedReceiverReferenceTimes;
		/**
		 * SSRC of the RTCP this Transport sends on its own behalf: Receiver Reports,
		 * Extended Reports and the feedback it generates.
		 */
		const uint32_t rtcpSsrc;
		/**
		 * CNAME of `rtcpSsrc`.
		 */
		const std::string rtcpCname;
		bool sendSupportsTransportCc{ false };
		bool sendSupportsRemb{ false };
		bool recvSupportsTransportCc{ false };
		bool recvSupportsRemb{ false };
		int64_t initialAvailableOutgoingBitrate{ 0 };
		int64_t maxIncomingBitrate{ 0 };
		int64_t maxOutgoingBitrate{ 0 };
		int64_t minOutgoingBitrate{ 0 };
		int64_t outgoingDesiredBitrate{ 0 };
		/**
		 * For SCTP capable transports and for direct transport.
		 */
		const size_t maxSendMessageSize;
		const size_t maxReceiveMessageSize;
		/**
		 * For SCTP capable transports.
		 */
		const size_t sctpPerStreamSendQueueLimit;
		RTC::TransportTypes::TraceEventTypes traceEventTypes;
#ifdef MS_RTC_LOGGER_SEND_BURST
		RTC::RtcLogger::SendBurst sendBurstLogger;
		const std::unique_ptr<TimerHandleInterface> sendBurstLoggerTimer;
#endif
	};
} // namespace RTC

#endif
