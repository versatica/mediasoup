#include "common.hpp"
#include "RTC/Consts.hpp"
#include "RTC/NackGenerator.hpp"
#include "RTC/RTCP/packet/AnyPayloadSpecificFeedbackPacket.hpp"
#include "RTC/RTCP/packet/AnyReportPacket.hpp"
#include "RTC/RTCP/packet/AnyTransportLayerFeedbackPacket.hpp"
#include "RTC/RTCP/packet/NackPacket.hpp"
#include "RTC/RTCP/packet/Packet.hpp"
#include "RTC/RTCP/packet/ReceiverReportPacket.hpp"
#include "RTC/RTCP/packet/SenderReportPacket.hpp"
#include "RTC/RTCP/packet/extendedReports/DlrrExtendedReport.hpp"
#include "RTC/RTP/Packet.hpp"
#include "RTC/RTP/RtpStream.hpp"
#include "RTC/RTP/RtpStreamRecv.hpp"
#include "RTC/RTP/RtpTypes.hpp"
#include "test/include/RTC/RTCP/rtcpCommon.hpp"
#include "test/include/RTC/RTP/rtpCommon.hpp"
#include "mocks/include/MockShared.hpp"
#include "mocks/include/handles/MockTimerHandle.hpp"
#include <catch2/catch_test_macros.hpp>
#include <limits> // std::numeric_limits
#include <vector>

SCENARIO("RtpStreamRecv", "[rtp][rtpstream][rtpstreamrecv]")
{
	rtpCommon::ResetBuffers();
	rtcpCommon::ResetBuffers();

	// 17: 16 bit mask + the initial sequence number. It's `static` because the
	// local class `RtpStreamRecvListener` uses it. A local class can only read
	// a non-static local variable of the enclosing function as a plain value.
	// Passing it by reference, for example to `REQUIRE()`, would not compile.
	static constexpr uint16_t MaxRequestedPackets{ 17 };

	constexpr uint32_t SendNackDelayMs{ 0 };
	constexpr bool UseRtpInactivityCheck{ false };
	constexpr uint32_t RtxSsrc{ 1234 };
	constexpr uint8_t RtxPayloadType{ 96 };

	class RtpStreamRecvListener : public RTC::RTP::RtpStreamRecv::Listener
	{
	public:
		void OnRtpStreamScore(
		  RTC::RTP::RtpStream* /*rtpStream*/, uint8_t score, uint8_t /*previousScore*/) override
		{
			this->notifiedScores.push_back(score);
		}

		void OnRtpStreamSendRtcpPacket(
		  RTC::RTP::RtpStreamRecv* /*rtpStream*/, const RTC::RTCP::Packet* packet) override
		{
			switch (packet->GetType())
			{
				case RTC::RTCP::Packet::PacketType::PSFB:
				{
					switch (
					  dynamic_cast<const RTC::RTCP::AnyPayloadSpecificFeedbackPacket*>(packet)->GetMessageType())
					{
						case RTC::RTCP::AnyPayloadSpecificFeedbackPacket::MessageType::PLI:
						{
							INFO("PLI required");

							REQUIRE(this->shouldTriggerPLI == true);

							this->shouldTriggerPLI = false;
							this->nackedSeqNumbers.clear();

							break;
						}

						case RTC::RTCP::AnyPayloadSpecificFeedbackPacket::MessageType::FIR:
						{
							INFO("FIR required");

							REQUIRE(this->shouldTriggerFIR == true);

							this->shouldTriggerFIR = false;
							this->nackedSeqNumbers.clear();

							break;
						}

						default:;
					}

					break;
				}

				case RTC::RTCP::Packet::PacketType::RTPFB:
				{
					// NOTE: We want a switch here, as for the other packet types.
					// NOLINTNEXTLINE(readability-trivial-switch)
					switch (
					  dynamic_cast<const RTC::RTCP::AnyTransportLayerFeedbackPacket*>(packet)->GetMessageType())
					{
						case RTC::RTCP::AnyTransportLayerFeedbackPacket::MessageType::NACK:
						{
							INFO("NACK required");

							REQUIRE(this->shouldTriggerNack == true);

							this->shouldTriggerNack = false;

							const auto* const nackPacket = dynamic_cast<const RTC::RTCP::NackPacket*>(packet);

							for (const RTC::RTCP::NackPacket::Item& item : nackPacket->GetItems())
							{
								const uint16_t firstSeq = item.packetId;

								uint32_t bitmask = item.lostPacketBitmask;

								this->nackedSeqNumbers.push_back(firstSeq);

								for (uint16_t i{ 1 }; i < MaxRequestedPackets; ++i)
								{
									if ((bitmask & 1) != 0)
									{
										this->nackedSeqNumbers.push_back(firstSeq + i);
									}

									bitmask >>= 1;
								}
							}

							break;
						}

						default:;
					}

					break;
				}

				default:;
			}
		}

		uint8_t OnRtpStreamNeedWorstRemoteFractionLost(RTC::RTP::RtpStreamRecv* /*rtpStream*/) override
		{
			return 0;
		}

		void OnRtpStreamSpatialLayerActivityChanged(
		  RTC::RTP::RtpStreamRecv* /*rtpStream*/, uint8_t /*spatialLayer*/, bool /*isActive*/) override
		{
		}

		void OnRtpStreamRestarted(
		  RTC::RTP::RtpStreamRecv* /*rtpStream*/, const RTC::RTP::Packet* /*packet*/) override
		{
			this->restartCount++;
		}

		void OnRtpStreamKeyFrameRequired(RTC::RTP::RtpStreamRecv* /*rtpStream*/) override
		{
			this->keyFrameRequiredCount++;
		}

	public:
		bool shouldTriggerNack = false;
		bool shouldTriggerPLI  = false;
		bool shouldTriggerFIR  = false;
		std::vector<uint16_t> nackedSeqNumbers;
		std::vector<uint8_t> notifiedScores;
		size_t restartCount{ 0 };
		size_t keyFrameRequiredCount{ 0 };
	};

	mocks::MockShared shared(/*getTimeUs*/
	                         []() -> int64_t
	                         {
		                         return 1000 * 1000;
	                         });

	const std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Factory(
		rtpCommon::FactoryBuffer, sizeof(rtpCommon::FactoryBuffer)) };

	packet->SetPayloadType(1);
	packet->SetSequenceNumber(1);
	packet->SetTimestamp(4);
	packet->SetSsrc(5);
	// The payload is the smallest valid VP8 one, a payload descriptor with no
	// optional fields.
	packet->SetPayloadLength(1);
	packet->GetPayload()[0] = 0x00;

	RTC::RTP::RtpStream::Params params{ .ssrc     = packet->GetSsrc(),
	                                    .mimeType = RTC::RTP::Types::RtpCodecMimeType(
		                                    RTC::RTP::Types::MediaKind::VIDEO,
		                                    RTC::RTP::Types::RtpCodecMimeSubtype::VP8),
	                                    .clockRate = 90000,
	                                    .useNack   = true,
	                                    .usePli    = true,
	                                    .useFir    = false };

	SECTION("NACK one packet")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		packet->SetSequenceNumber(1);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		packet->SetSequenceNumber(3);

		listener.shouldTriggerNack = true;
		listener.shouldTriggerPLI  = false;
		listener.shouldTriggerFIR  = false;

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		REQUIRE(listener.nackedSeqNumbers.size() == 1);

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(listener.nackedSeqNumbers[0] == 2);

		listener.nackedSeqNumbers.clear();

		packet->SetSequenceNumber(2);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		REQUIRE(listener.nackedSeqNumbers.empty());

		packet->SetSequenceNumber(4);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		REQUIRE(listener.nackedSeqNumbers.empty());
	}

	SECTION("NACK that doesn't fit in a RTCP packet is split into several")
	{
		class NackItemsListener : public RTC::RTP::RtpStreamRecv::Listener
		{
		public:
			void OnRtpStreamScore(
			  RTC::RTP::RtpStream* /*rtpStream*/, uint8_t /*score*/, uint8_t /*previousScore*/) override
			{
			}

			void OnRtpStreamSendRtcpPacket(
			  RTC::RTP::RtpStreamRecv* /*rtpStream*/, const RTC::RTCP::Packet* packet) override
			{
				const auto* const nackPacket = dynamic_cast<const RTC::RTCP::NackPacket*>(packet);

				REQUIRE(nackPacket);
				REQUIRE(nackPacket->GetLength() <= RTC::Consts::OutgoingRtcpPacketMaxSize);

				this->nackPacketItemCounts.push_back(nackPacket->GetNumberOfItems());
			}

			uint8_t OnRtpStreamNeedWorstRemoteFractionLost(RTC::RTP::RtpStreamRecv* /*rtpStream*/) override
			{
				return 0;
			}

			void OnRtpStreamSpatialLayerActivityChanged(
			  RTC::RTP::RtpStreamRecv* /*rtpStream*/, uint8_t /*spatialLayer*/, bool /*isActive*/) override
			{
			}

			void OnRtpStreamRestarted(
			  RTC::RTP::RtpStreamRecv* /*rtpStream*/, const RTC::RTP::Packet* /*packet*/) override
			{
			}

			void OnRtpStreamKeyFrameRequired(RTC::RTP::RtpStreamRecv* /*rtpStream*/) override
			{
			}

		public:
			std::vector<size_t> nackPacketItemCounts;
		};

		NackItemsListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		// Sequence numbers 17 apart, so each one takes a NACK item of its own.
		std::vector<uint16_t> seqNumbers;

		for (uint16_t i{ 0 }; i < 400; ++i)
		{
			seqNumbers.push_back(static_cast<uint16_t>(i * 17));
		}

		static_cast<RTC::NackGenerator::Listener&>(rtpStream).OnNackGeneratorNackRequired(seqNumbers);

		// A NACK packet takes 12 bytes of headers plus 4 bytes per item, so at most
		// 297 items fit in 1200 bytes.
		REQUIRE(listener.nackPacketItemCounts.size() == 2);

		// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(listener.nackPacketItemCounts[0] == 297);
		REQUIRE(listener.nackPacketItemCounts[1] == 103);
		// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
	}

	SECTION("receive RTX before corresponding RTP")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		rtpStream.SetRtx(RtxPayloadType, RtxSsrc);

		packet->SetSequenceNumber(1);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		packet->SetSequenceNumber(2);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		packet->SetSequenceNumber(3);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		packet->SetSequenceNumber(4);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		packet->SetSequenceNumber(5);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		// Sequence number 6 arrives via RTX before the original RTP packet.
		const auto originalSsrc        = packet->GetSsrc();
		const auto originalPayloadType = packet->GetPayloadType();

		packet->SetSequenceNumber(6);
		packet->RtxEncode(RtxPayloadType, RtxSsrc, /*seq*/ 1000);

		REQUIRE(rtpStream.ReceiveRtxPacket(packet.get(), shared.GetTimeUs()));

		packet->RtxDecode(originalPayloadType, originalSsrc);
	}

	SECTION("a packet recovered by RTX ahead of the stream does not change its report block")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		rtpStream.SetRtx(RtxPayloadType, RtxSsrc);

		for (uint16_t seq{ 1 }; seq <= 100; ++seq)
		{
			packet->SetSequenceNumber(seq);

			rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());
		}

		// Sequence number 101 arrives via RTX before the original RTP packet.
		packet->SetSequenceNumber(101);
		packet->RtxEncode(RtxPayloadType, RtxSsrc, /*seq*/ 1000);

		REQUIRE(rtpStream.ReceiveRtxPacket(packet.get(), shared.GetTimeUs()));

		const std::unique_ptr<RTC::RTCP::ReceiverReportPacket> receiverReportPacket{
			RTC::RTCP::ReceiverReportPacket::Factory(rtcpCommon::FactoryBuffer, 1000)
		};

		REQUIRE(rtpStream.AddRtcpReportBlock(receiverReportPacket.get(), shared.GetTimeUs()));

		const std::vector<RTC::RTCP::AnyReportPacket::ReportBlock> reportBlocks =
		  receiverReportPacket->GetReportBlocks();
		const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock = reportBlocks.at(0);

		// The report block of the stream only tells about the packets received in
		// its own SSRC.
		REQUIRE(reportBlock.extendedHighestSeq == 100);
		REQUIRE(reportBlock.totalLost == 0);
	}

	SECTION("wrapping sequence numbers")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		packet->SetSequenceNumber(0xfffe);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		packet->SetSequenceNumber(1);

		listener.shouldTriggerNack = true;
		listener.shouldTriggerPLI  = false;
		listener.shouldTriggerFIR  = false;

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		REQUIRE(listener.nackedSeqNumbers.size() == 2);

		// NOLINTBEGIN(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(listener.nackedSeqNumbers[0] == 0xffff);
		REQUIRE(listener.nackedSeqNumbers[1] == 0);
		// NOLINTEND(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)

		listener.nackedSeqNumbers.clear();
	}

	SECTION("RTT is computed from Extended Reports")
	{
		// The compact NTP representation has 16 bits of seconds, so it wraps around
		// every 65536 seconds.
		constexpr int64_t WrapUs{ 65536 * 1000000LL };

		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		const auto receiveDelaySinceLastRr =
		  [&](int64_t receivedAtUs, uint32_t lastRr, uint32_t dlrr) -> std::optional<float>
		{
			const RTC::RTCP::DlrrExtendedReport::SubBlock subBlock{ .ssrc               = params.ssrc,
			                                                        .lastReceiverReport = lastRr,
			                                                        .delaySinceLastReceiverReport = dlrr };

			return rtpStream.ReceiveRtcpDlrrSubBlock(subBlock, receivedAtUs);
		};

		// Nothing has been measured yet.
		REQUIRE(!rtpStream.GetRttMs().has_value());

		// The Receiver Reference Time is sent 1 second before the wrap, the remote
		// endpoint answers it half a second later, and its answer arrives right at
		// the wrap.
		REQUIRE(receiveDelaySinceLastRr(WrapUs, 0xFFFF0000, 0x8000) == 500.0F);

		REQUIRE(rtpStream.GetRttMs() == 500.0F);

		// No Receiver Reference Time was received by the remote endpoint yet, so
		// nothing is measured and the last RTT is kept.
		REQUIRE(receiveDelaySinceLastRr(WrapUs, 0, 0) == std::nullopt);

		REQUIRE(rtpStream.GetRttMs() == 500.0F);

		// The remote endpoint answers the Receiver Reference Time right away.
		REQUIRE(receiveDelaySinceLastRr((10 * 1000000) + 500000, 0x000A0000, 0) == 500.0F);

		REQUIRE(rtpStream.GetRttMs() == 500.0F);

		// A negative RTT yields 1 millisecond.
		REQUIRE(receiveDelaySinceLastRr(20 * 1000000, 0x00140000, 0x8000) == 1.0F);

		REQUIRE(rtpStream.GetRttMs() == 1.0F);

		// So does a RTT too small to be true.
		REQUIRE(receiveDelaySinceLastRr(20 * 1000000, 0x0013FFFF, 0) == 1.0F);

		REQUIRE(rtpStream.GetRttMs() == 1.0F);
	}

	SECTION("require key frame")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		packet->SetSequenceNumber(1);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		// The seq difference is bigger than `MaxNackPackets` in `NackGenerator`, so
		// it triggers a key frame, which is left to the listener to ask for.
		packet->SetSequenceNumber(1003);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		REQUIRE(listener.keyFrameRequiredCount == 1);
	}

	SECTION("RtpStreamRecv::ReceiveRtcpSenderReportPacket() ignores a zeroed NTP timestamp")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		const std::unique_ptr<RTC::RTCP::SenderReportPacket> senderReportPacket{
			RTC::RTCP::SenderReportPacket::Factory(
			  rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer))
		};

		senderReportPacket->SetSsrc(params.ssrc);
		senderReportPacket->SetNtp({ .seconds = 0, .fractions = 0 });
		senderReportPacket->SetRtpTimestamp(1000);

		rtpStream.ReceiveRtcpSenderReportPacket(senderReportPacket.get(), shared.GetTimeUs());

		REQUIRE(!rtpStream.GetSenderReportReceivedAtUs().has_value());
		REQUIRE(!rtpStream.GetSenderReportMapping().has_value());

		senderReportPacket->SetNtp({ .seconds = 1000, .fractions = 0 });

		rtpStream.ReceiveRtcpSenderReportPacket(senderReportPacket.get(), shared.GetTimeUs());

		REQUIRE(rtpStream.GetSenderReportReceivedAtUs() == shared.GetTimeUs());

		const std::optional<RTC::RTP::RtpStream::SenderReportMapping> senderReportMapping =
		  rtpStream.GetSenderReportMapping();

		REQUIRE(senderReportMapping.has_value());

		const RTC::RTP::RtpStream::SenderReportMapping& senderReportMappingValue =
		  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
		  senderReportMapping.value();

		REQUIRE(senderReportMappingValue.ntpUs == 1000 * 1000000);
		REQUIRE(senderReportMappingValue.ts == 1000);
	}

	SECTION("RtpStreamRecv::AddRtcpReportBlock() reports the losses and the last Sender Report")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		packet->SetSequenceNumber(1);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		packet->SetSequenceNumber(2);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		// Sequence number 3 is lost.
		packet->SetSequenceNumber(4);

		listener.shouldTriggerNack = true;

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		// The Sender Report arrived half a second before the report block is built.
		const std::unique_ptr<RTC::RTCP::SenderReportPacket> senderReportPacket{
			RTC::RTCP::SenderReportPacket::Factory(rtcpCommon::FactoryBuffer, 1000)
		};

		senderReportPacket->SetSsrc(params.ssrc);
		senderReportPacket->SetNtp({ .seconds = 0x00010002, .fractions = 0x00030000 });
		senderReportPacket->SetRtpTimestamp(4);

		rtpStream.ReceiveRtcpSenderReportPacket(senderReportPacket.get(), shared.GetTimeUs() - 500000);

		const std::unique_ptr<RTC::RTCP::ReceiverReportPacket> receiverReportPacket{
			RTC::RTCP::ReceiverReportPacket::Factory(rtcpCommon::FactoryBuffer + 1000, 1000)
		};

		REQUIRE(rtpStream.AddRtcpReportBlock(receiverReportPacket.get(), shared.GetTimeUs()));
		REQUIRE(receiverReportPacket->GetNumberOfReportBlocks() == 1);

		const std::vector<RTC::RTCP::AnyReportPacket::ReportBlock> reportBlocks =
		  receiverReportPacket->GetReportBlocks();
		const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock = reportBlocks.at(0);

		REQUIRE(reportBlock.ssrc == params.ssrc);
		// 1 packet lost out of 4 expected, as a fixed point number with 8 bits of
		// fraction.
		REQUIRE(reportBlock.fractionLost == 64);
		REQUIRE(reportBlock.totalLost == 1);
		REQUIRE(reportBlock.extendedHighestSeq == 4);
		REQUIRE(reportBlock.jitter == 0);
		// Middle 32 bits out of 64 in the NTP timestamp of the Sender Report.
		REQUIRE(reportBlock.lastSenderReport == 0x00020003);
		// Half a second in units of 1/65536 seconds.
		REQUIRE(reportBlock.delaySinceLastSenderReport == 0x8000);
	}

	SECTION("RtpStreamRecv::AddRtcpReportBlock() touches nothing if the report block does not fit")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		packet->SetSequenceNumber(1);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		packet->SetSequenceNumber(2);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		// Sequence number 3 is lost.
		packet->SetSequenceNumber(4);

		listener.shouldTriggerNack = true;

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		// Room for the header of the packet alone.
		const std::unique_ptr<RTC::RTCP::ReceiverReportPacket> smallReceiverReportPacket{
			RTC::RTCP::ReceiverReportPacket::Factory(
			  rtcpCommon::FactoryBuffer, RTC::RTCP::ReceiverReportPacket::ReceiverReportHeaderLength)
		};

		REQUIRE(!rtpStream.AddRtcpReportBlock(smallReceiverReportPacket.get(), shared.GetTimeUs()));
		REQUIRE(smallReceiverReportPacket->GetNumberOfReportBlocks() == 0);
		REQUIRE(
		  smallReceiverReportPacket->GetLength() ==
		  RTC::RTCP::ReceiverReportPacket::ReceiverReportHeaderLength);

		// Room for as many report blocks as the packet can count, all of them taken.
		const std::unique_ptr<RTC::RTCP::ReceiverReportPacket> fullReceiverReportPacket{
			RTC::RTCP::ReceiverReportPacket::Factory(rtcpCommon::FactoryBuffer + 1000, 1000)
		};

		for (size_t idx{ 0 }; idx < RTC::RTCP::AnyReportPacket::MaxReportBlocks; ++idx)
		{
			fullReceiverReportPacket->AddReportBlock({ .ssrc = static_cast<uint32_t>(idx) });
		}

		REQUIRE(!rtpStream.AddRtcpReportBlock(fullReceiverReportPacket.get(), shared.GetTimeUs()));
		REQUIRE(
		  fullReceiverReportPacket->GetNumberOfReportBlocks() ==
		  RTC::RTCP::AnyReportPacket::MaxReportBlocks);

		// Had any of the failed attempts closed the reporting interval, this one
		// would report no loss.
		const std::unique_ptr<RTC::RTCP::ReceiverReportPacket> receiverReportPacket{
			RTC::RTCP::ReceiverReportPacket::Factory(rtcpCommon::FactoryBuffer + 2000, 1000)
		};

		REQUIRE(rtpStream.AddRtcpReportBlock(receiverReportPacket.get(), shared.GetTimeUs()));

		const std::vector<RTC::RTCP::AnyReportPacket::ReportBlock> reportBlocks =
		  receiverReportPacket->GetReportBlocks();
		const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock = reportBlocks.at(0);

		REQUIRE(reportBlock.fractionLost == 64);
		REQUIRE(reportBlock.totalLost == 1);
	}

	SECTION(
	  "RtpStreamRecv::AddRtxRtcpReportBlock() reports about the RTX stream once it receives packets")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		const std::unique_ptr<RTC::RTCP::ReceiverReportPacket> receiverReportPacket{
			RTC::RTCP::ReceiverReportPacket::Factory(rtcpCommon::FactoryBuffer, 1000)
		};

		REQUIRE(!rtpStream.HasRtxRtcpReportBlock(shared.GetTimeUs()));
		REQUIRE(!rtpStream.AddRtxRtcpReportBlock(receiverReportPacket.get(), shared.GetTimeUs()));
		REQUIRE(receiverReportPacket->GetNumberOfReportBlocks() == 0);

		rtpStream.SetRtx(RtxPayloadType, RtxSsrc);

		// Neither while the RTX stream has received no packet.
		REQUIRE(!rtpStream.HasRtxRtcpReportBlock(shared.GetTimeUs()));
		REQUIRE(!rtpStream.AddRtxRtcpReportBlock(receiverReportPacket.get(), shared.GetTimeUs()));
		REQUIRE(receiverReportPacket->GetNumberOfReportBlocks() == 0);

		packet->SetSequenceNumber(1);
		packet->RtxEncode(RtxPayloadType, RtxSsrc, /*seq*/ 1000);

		rtpStream.ReceiveRtxPacket(packet.get(), shared.GetTimeUs());

		// A Sender Report with a zeroed NTP timestamp leaves nothing to report back.
		const std::unique_ptr<RTC::RTCP::SenderReportPacket> senderReportPacket{
			RTC::RTCP::SenderReportPacket::Factory(rtcpCommon::FactoryBuffer + 1000, 1000)
		};

		senderReportPacket->SetSsrc(RtxSsrc);
		senderReportPacket->SetNtp({ .seconds = 0, .fractions = 0 });

		rtpStream.ReceiveRtxRtcpSenderReportPacket(senderReportPacket.get(), shared.GetTimeUs() - 500000);

		REQUIRE(rtpStream.HasRtxRtcpReportBlock(shared.GetTimeUs()));
		REQUIRE(rtpStream.AddRtxRtcpReportBlock(receiverReportPacket.get(), shared.GetTimeUs()));

		// The Sender Report arrived half a second before the report block is built.
		senderReportPacket->SetNtp({ .seconds = 0x00010002, .fractions = 0x00030000 });

		rtpStream.ReceiveRtxRtcpSenderReportPacket(senderReportPacket.get(), shared.GetTimeUs() - 500000);

		REQUIRE(rtpStream.AddRtxRtcpReportBlock(receiverReportPacket.get(), shared.GetTimeUs()));
		REQUIRE(receiverReportPacket->GetNumberOfReportBlocks() == 2);

		const std::vector<RTC::RTCP::AnyReportPacket::ReportBlock> reportBlocks =
		  receiverReportPacket->GetReportBlocks();
		const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock0 = reportBlocks.at(0);

		REQUIRE(reportBlock0.ssrc == RtxSsrc);
		REQUIRE(reportBlock0.lastSenderReport == 0);
		REQUIRE(reportBlock0.delaySinceLastSenderReport == 0);

		const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock1 = reportBlocks.at(1);

		REQUIRE(reportBlock1.ssrc == RtxSsrc);
		// Middle 32 bits out of 64 in the NTP timestamp of the Sender Report.
		REQUIRE(reportBlock1.lastSenderReport == 0x00020003);
		// Half a second in units of 1/65536 seconds.
		REQUIRE(reportBlock1.delaySinceLastSenderReport == 0x8000);
	}

	SECTION(
	  "RtpStreamRecv::AddRtcpReportBlock() and RtpStreamRecv::AddRtxRtcpReportBlock() stop reporting about streams that receive nothing for too long")
	{
		int64_t nowUs{ 1000 * 1000 };

		mocks::MockShared sharedWithClock(/*getTimeUs*/
		                                  [&nowUs]() -> int64_t
		                                  {
			                                  return nowUs;
		                                  });

		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener),
		  std::addressof(sharedWithClock),
		  params,
		  SendNackDelayMs,
		  UseRtpInactivityCheck);

		// VP8 payload descriptor with no optional fields, followed by 3 bytes of
		// VP8 payload.
		const uint8_t payload[] = { 0x00, 0x01, 0x02, 0x03 };

		rtpStream.SetRtx(RtxPayloadType, RtxSsrc);

		// Nothing to report about until a packet is received.
		REQUIRE(!rtpStream.HasRtcpReportBlock(nowUs));
		REQUIRE(!rtpStream.HasRtxRtcpReportBlock(nowUs));

		packet->SetSequenceNumber(1);
		packet->SetPayload(payload, sizeof(payload));

		rtpStream.ReceivePacket(packet.get(), sharedWithClock.GetTimeUs());

		packet->SetSequenceNumber(2);
		packet->RtxEncode(RtxPayloadType, RtxSsrc, /*seq*/ 1000);

		rtpStream.ReceiveRtxPacket(packet.get(), sharedWithClock.GetTimeUs());

		const std::unique_ptr<RTC::RTCP::ReceiverReportPacket> receiverReportPacket{
			RTC::RTCP::ReceiverReportPacket::Factory(
			  rtcpCommon::FactoryBuffer, sizeof(rtcpCommon::FactoryBuffer))
		};

		// Right before the timeout both streams are still reported about.
		nowUs += (RTC::Consts::RtcpReportBlockTimeoutMs - 1) * 1000;

		REQUIRE(rtpStream.HasRtcpReportBlock(nowUs));
		REQUIRE(rtpStream.HasRtxRtcpReportBlock(nowUs));
		REQUIRE(rtpStream.AddRtcpReportBlock(receiverReportPacket.get(), nowUs));
		REQUIRE(rtpStream.AddRtxRtcpReportBlock(receiverReportPacket.get(), nowUs));
		REQUIRE(receiverReportPacket->GetNumberOfReportBlocks() == 2);

		// Once the timeout is reached neither of them is.
		nowUs += 1000;

		REQUIRE(!rtpStream.HasRtcpReportBlock(nowUs));
		REQUIRE(!rtpStream.HasRtxRtcpReportBlock(nowUs));
		REQUIRE(!rtpStream.AddRtcpReportBlock(receiverReportPacket.get(), nowUs));
		REQUIRE(!rtpStream.AddRtxRtcpReportBlock(receiverReportPacket.get(), nowUs));
		REQUIRE(receiverReportPacket->GetNumberOfReportBlocks() == 2);

		// A new packet makes the stream that receives it be reported about again.
		packet->SetSequenceNumber(3);

		rtpStream.ReceivePacket(packet.get(), sharedWithClock.GetTimeUs());

		REQUIRE(rtpStream.HasRtcpReportBlock(nowUs));
		REQUIRE(!rtpStream.HasRtxRtcpReportBlock(nowUs));
		REQUIRE(rtpStream.AddRtcpReportBlock(receiverReportPacket.get(), nowUs));
		REQUIRE(!rtpStream.AddRtxRtcpReportBlock(receiverReportPacket.get(), nowUs));
		REQUIRE(receiverReportPacket->GetNumberOfReportBlocks() == 3);
	}

	SECTION(
	  "RtpStreamRecv::ReceiveRtcpBye() makes the stream inactive, stops its report blocks and forgets its last Sender Report")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		packet->SetSequenceNumber(1);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		const std::unique_ptr<RTC::RTCP::SenderReportPacket> senderReportPacket{
			RTC::RTCP::SenderReportPacket::Factory(rtcpCommon::FactoryBuffer, 1000)
		};

		senderReportPacket->SetSsrc(params.ssrc);
		senderReportPacket->SetNtp({ .seconds = 1000, .fractions = 0 });
		senderReportPacket->SetRtpTimestamp(1000);

		rtpStream.ReceiveRtcpSenderReportPacket(senderReportPacket.get(), shared.GetTimeUs());

		REQUIRE(rtpStream.GetScore() == 10);
		REQUIRE(rtpStream.HasRtcpReportBlock(shared.GetTimeUs()));
		REQUIRE(rtpStream.GetSenderReportReceivedAtUs().has_value());
		REQUIRE(rtpStream.GetSenderReportMapping().has_value());

		listener.notifiedScores.clear();

		rtpStream.ReceiveRtcpBye();

		REQUIRE(rtpStream.GetScore() == 0);
		REQUIRE(listener.notifiedScores == std::vector<uint8_t>{ 0 });
		REQUIRE(!rtpStream.HasRtcpReportBlock(shared.GetTimeUs()));
		REQUIRE(!rtpStream.GetSenderReportReceivedAtUs().has_value());
		REQUIRE(!rtpStream.GetSenderReportMapping().has_value());

		// No RTP packet is expected after the BYE. One that arrives anyway
		// activates the stream again.
		packet->SetSequenceNumber(2);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		REQUIRE(rtpStream.GetScore() == 10);
		REQUIRE(rtpStream.HasRtcpReportBlock(shared.GetTimeUs()));

		const std::unique_ptr<RTC::RTCP::ReceiverReportPacket> receiverReportPacket{
			RTC::RTCP::ReceiverReportPacket::Factory(rtcpCommon::FactoryBuffer + 1000, 1000)
		};

		REQUIRE(rtpStream.AddRtcpReportBlock(receiverReportPacket.get(), shared.GetTimeUs()));

		const std::vector<RTC::RTCP::AnyReportPacket::ReportBlock> reportBlocks =
		  receiverReportPacket->GetReportBlocks();
		const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock = reportBlocks.at(0);

		REQUIRE(reportBlock.ssrc == params.ssrc);
		// The Sender Report from before the BYE is not answered.
		REQUIRE(reportBlock.lastSenderReport == 0);
		REQUIRE(reportBlock.delaySinceLastSenderReport == 0);
	}

	SECTION("RtpStreamRecv::ReceiveRtcpBye() stops the RTP inactivity check")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener),
		  std::addressof(shared),
		  params,
		  SendNackDelayMs,
		  /*useRtpInactivityCheck*/ true);

		const auto* const timer = shared.GetTimer("rtp-stream-recv-inactivity-check");

		REQUIRE(timer);

		packet->SetSequenceNumber(1);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		REQUIRE(timer->IsActive());

		listener.notifiedScores.clear();

		rtpStream.ReceiveRtcpBye();

		REQUIRE(!timer->IsActive());
		REQUIRE(rtpStream.GetScore() == 0);
		REQUIRE(listener.notifiedScores == std::vector<uint8_t>{ 0 });

		// No RTP packet is expected after the BYE. One that arrives anyway runs
		// the check again.
		packet->SetSequenceNumber(2);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		REQUIRE(timer->IsActive());
		REQUIRE(rtpStream.GetScore() == 10);
	}

	SECTION(
	  "RtpStreamRecv::ReceiveRtxRtcpBye() stops the report blocks of the RTX stream and forgets its last Sender Report")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		const auto originalSsrc        = packet->GetSsrc();
		const auto originalPayloadType = packet->GetPayloadType();

		rtpStream.SetRtx(RtxPayloadType, RtxSsrc);

		packet->SetSequenceNumber(1);
		packet->RtxEncode(RtxPayloadType, RtxSsrc, /*seq*/ 1000);

		rtpStream.ReceiveRtxPacket(packet.get(), shared.GetTimeUs());

		const std::unique_ptr<RTC::RTCP::SenderReportPacket> senderReportPacket{
			RTC::RTCP::SenderReportPacket::Factory(rtcpCommon::FactoryBuffer, 1000)
		};

		senderReportPacket->SetSsrc(RtxSsrc);
		senderReportPacket->SetNtp({ .seconds = 1000, .fractions = 0 });

		rtpStream.ReceiveRtxRtcpSenderReportPacket(senderReportPacket.get(), shared.GetTimeUs());

		REQUIRE(rtpStream.HasRtxRtcpReportBlock(shared.GetTimeUs()));

		listener.notifiedScores.clear();

		rtpStream.ReceiveRtxRtcpBye();

		REQUIRE(!rtpStream.HasRtxRtcpReportBlock(shared.GetTimeUs()));
		// The stream itself is left as it was.
		REQUIRE(rtpStream.GetScore() == 10);
		REQUIRE(listener.notifiedScores.empty());

		// No RTP packet is expected after the BYE. One that arrives anyway makes
		// the RTX stream report again.
		packet->RtxDecode(originalPayloadType, originalSsrc);
		packet->SetSequenceNumber(2);
		packet->RtxEncode(RtxPayloadType, RtxSsrc, /*seq*/ 1001);

		rtpStream.ReceiveRtxPacket(packet.get(), shared.GetTimeUs());

		REQUIRE(rtpStream.HasRtxRtcpReportBlock(shared.GetTimeUs()));

		const std::unique_ptr<RTC::RTCP::ReceiverReportPacket> receiverReportPacket{
			RTC::RTCP::ReceiverReportPacket::Factory(rtcpCommon::FactoryBuffer + 1000, 1000)
		};

		REQUIRE(rtpStream.AddRtxRtcpReportBlock(receiverReportPacket.get(), shared.GetTimeUs()));

		const std::vector<RTC::RTCP::AnyReportPacket::ReportBlock> reportBlocks =
		  receiverReportPacket->GetReportBlocks();
		const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock = reportBlocks.at(0);

		REQUIRE(reportBlock.ssrc == RtxSsrc);
		// The Sender Report from before the BYE is not answered.
		REQUIRE(reportBlock.lastSenderReport == 0);
		REQUIRE(reportBlock.delaySinceLastSenderReport == 0);
	}

	SECTION("a stream whose first RTP packet has sequence number 0 reports no loss")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		rtpStream.SetRtx(RtxPayloadType, RtxSsrc);

		for (uint16_t seq{ 0 }; seq <= 2; ++seq)
		{
			packet->SetSequenceNumber(seq);

			rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());
		}

		// The RTX stream gets its own first packet with sequence number 0 too. It
		// retransmits packets the stream already got, so it leaves the stream as it
		// was.
		for (uint16_t rtxSeq{ 0 }; rtxSeq <= 2; ++rtxSeq)
		{
			packet->SetSequenceNumber(rtxSeq);
			packet->RtxEncode(RtxPayloadType, RtxSsrc, rtxSeq);

			rtpStream.ReceiveRtxPacket(packet.get(), shared.GetTimeUs());
		}

		const std::unique_ptr<RTC::RTCP::ReceiverReportPacket> receiverReportPacket{
			RTC::RTCP::ReceiverReportPacket::Factory(rtcpCommon::FactoryBuffer, 1000)
		};

		REQUIRE(rtpStream.AddRtcpReportBlock(receiverReportPacket.get(), shared.GetTimeUs()));
		REQUIRE(rtpStream.AddRtxRtcpReportBlock(receiverReportPacket.get(), shared.GetTimeUs()));

		const std::vector<RTC::RTCP::AnyReportPacket::ReportBlock> reportBlocks =
		  receiverReportPacket->GetReportBlocks();

		for (const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock : reportBlocks)
		{
			REQUIRE(reportBlock.fractionLost == 0);
			REQUIRE(reportBlock.totalLost == 0);
			REQUIRE(reportBlock.extendedHighestSeq == 2);
		}

		// Nor does its score drop.
		const std::unique_ptr<RTC::RTCP::SenderReportPacket> senderReportPacket{
			RTC::RTCP::SenderReportPacket::Factory(rtcpCommon::FactoryBuffer + 1000, 1000)
		};

		senderReportPacket->SetSsrc(params.ssrc);
		senderReportPacket->SetNtp({ .seconds = 1000, .fractions = 0 });

		rtpStream.ReceiveRtcpSenderReportPacket(senderReportPacket.get(), shared.GetTimeUs());

		REQUIRE(rtpStream.GetScore() == 10);
	}

	SECTION(
	  "RtpStreamRecv::AddRtcpReportBlock() keeps counting the losses across a sequence number restart")
	{
		// Not to get NACKs for the packets lost on purpose.
		params.useNack = false;

		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		// Sequence number 5 is lost.
		for (const uint16_t seq : { 1, 2, 3, 4, 6 })
		{
			packet->SetSequenceNumber(seq);

			rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());
		}

		// The sender restarts its stream, which takes two sequential packets far
		// from the previous ones (the first one is discarded), and then sequence
		// number 30003 is lost.
		for (const uint16_t seq : { 30000, 30001, 30002, 30004 })
		{
			packet->SetSequenceNumber(seq);

			rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());
		}

		const std::unique_ptr<RTC::RTCP::ReceiverReportPacket> receiverReportPacket{
			RTC::RTCP::ReceiverReportPacket::Factory(rtcpCommon::FactoryBuffer, 1000)
		};

		REQUIRE(rtpStream.AddRtcpReportBlock(receiverReportPacket.get(), shared.GetTimeUs()));

		const std::vector<RTC::RTCP::AnyReportPacket::ReportBlock> reportBlocks =
		  receiverReportPacket->GetReportBlocks();
		const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock = reportBlocks.at(0);

		// 2 packets lost out of 10 expected (6 before the restart and 4 after it),
		// as a fixed point number with 8 bits of fraction.
		REQUIRE(reportBlock.fractionLost == 51);
		REQUIRE(reportBlock.totalLost == 2);
		REQUIRE(reportBlock.extendedHighestSeq == 30004);
	}

	SECTION(
	  "RtpStreamRecv::AddRtcpReportBlock() keeps counting the losses across a sequence number restart after a wrap")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		// The sequence number wraps, which counts a cycle.
		for (const uint16_t seq : { 65534, 65535, 0, 1 })
		{
			packet->SetSequenceNumber(seq);

			rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());
		}

		// The sender restarts its stream, which takes two sequential packets far
		// from the previous ones (the first one is discarded).
		for (const uint16_t seq : { 30000, 30001, 30002 })
		{
			packet->SetSequenceNumber(seq);

			rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());
		}

		const std::unique_ptr<RTC::RTCP::ReceiverReportPacket> receiverReportPacket{
			RTC::RTCP::ReceiverReportPacket::Factory(rtcpCommon::FactoryBuffer, 1000)
		};

		REQUIRE(rtpStream.AddRtcpReportBlock(receiverReportPacket.get(), shared.GetTimeUs()));

		const std::vector<RTC::RTCP::AnyReportPacket::ReportBlock> reportBlocks =
		  receiverReportPacket->GetReportBlocks();
		const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock = reportBlocks.at(0);

		// The cycle counted before the restart does not survive it.
		REQUIRE(reportBlock.fractionLost == 0);
		REQUIRE(reportBlock.totalLost == 0);
		REQUIRE(reportBlock.extendedHighestSeq == 30002);
	}

	SECTION("the score does not drop across a sequence number restart")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		const std::unique_ptr<RTC::RTCP::SenderReportPacket> senderReportPacket{
			RTC::RTCP::SenderReportPacket::Factory(rtcpCommon::FactoryBuffer, 1000)
		};

		senderReportPacket->SetSsrc(params.ssrc);
		senderReportPacket->SetNtp({ .seconds = 1000, .fractions = 0 });

		for (const uint16_t seq : { 1, 2, 3 })
		{
			packet->SetSequenceNumber(seq);

			rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());
		}

		rtpStream.ReceiveRtcpSenderReportPacket(senderReportPacket.get(), shared.GetTimeUs());

		REQUIRE(rtpStream.GetScore() == 10);

		// The sender restarts its stream, which takes two sequential packets far
		// from the previous ones (the first one is discarded).
		for (const uint16_t seq : { 30000, 30001, 30002 })
		{
			packet->SetSequenceNumber(seq);

			rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());
		}

		rtpStream.ReceiveRtcpSenderReportPacket(senderReportPacket.get(), shared.GetTimeUs());

		REQUIRE(rtpStream.GetScore() == 10);
	}

	SECTION("the score discounts the packets repaired by retransmissions without RTX")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		const std::unique_ptr<RTC::RTCP::SenderReportPacket> senderReportPacket{
			RTC::RTCP::SenderReportPacket::Factory(rtcpCommon::FactoryBuffer, 1000)
		};

		senderReportPacket->SetSsrc(params.ssrc);
		senderReportPacket->SetNtp({ .seconds = 1000, .fractions = 0 });

		// Sequence numbers 5, 6 and 7 are lost and NACKed.
		listener.shouldTriggerNack = true;

		for (uint16_t seq{ 1 }; seq <= 22; ++seq)
		{
			if (seq >= 5 && seq <= 7)
			{
				continue;
			}

			packet->SetSequenceNumber(seq);

			rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());
		}

		REQUIRE(listener.nackedSeqNumbers == std::vector<uint16_t>{ 5, 6, 7 });

		// The retransmissions of 5 and 6 arrive, and 7 never does.
		for (const uint16_t seq : { 5, 6 })
		{
			packet->SetSequenceNumber(seq);

			rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());
		}

		rtpStream.ReceiveRtcpSenderReportPacket(senderReportPacket.get(), shared.GetTimeUs());

		// Packet 7 is lost and 5 and 6 are repaired, so 3 packets did not arrive in
		// time. The 2 repaired ones weigh (1 / (2 / 22 + 1))^4 each, so 1 packet
		// counts as lost while 22 were expected, and the score is
		// round((21 / 22)^4 * 10) = 8.
		REQUIRE(rtpStream.GetScore() == 8);
	}

	SECTION("the score discounts the packets repaired by RTX, less so when they are retransmitted twice")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		rtpStream.SetRtx(RtxPayloadType, RtxSsrc);

		const std::unique_ptr<RTC::RTCP::SenderReportPacket> senderReportPacket{
			RTC::RTCP::SenderReportPacket::Factory(rtcpCommon::FactoryBuffer, 1000)
		};

		senderReportPacket->SetSsrc(params.ssrc);
		senderReportPacket->SetNtp({ .seconds = 1000, .fractions = 0 });

		// Sequence numbers 5 and 6 are lost and NACKed.
		listener.shouldTriggerNack = true;

		for (uint16_t seq{ 1 }; seq <= 22; ++seq)
		{
			if (seq == 5 || seq == 6)
			{
				continue;
			}

			packet->SetSequenceNumber(seq);

			rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());
		}

		REQUIRE(listener.nackedSeqNumbers == std::vector<uint16_t>{ 5, 6 });

		// Each lost packet is retransmitted twice, as when the sender answers two
		// NACKs for it. The first copy repairs it and the second one does not.
		uint16_t rtxSeq{ 0 };

		for (const bool repairs : { true, false })
		{
			for (const uint16_t seq : { 5, 6 })
			{
				packet->SetSequenceNumber(seq);
				packet->RtxEncode(RtxPayloadType, RtxSsrc, rtxSeq++);

				REQUIRE(rtpStream.ReceiveRtxPacket(packet.get(), shared.GetTimeUs()) == repairs);
			}
		}

		rtpStream.ReceiveRtcpSenderReportPacket(senderReportPacket.get(), shared.GetTimeUs());

		// The 2 repaired packets weigh (1 / (2 / 22 + 1))^4 each, halved since only 2
		// of the 4 retransmissions repaired anything. So 1 packet counts as lost
		// while 22 were expected, and the score is round((21 / 22)^4 * 10) = 8.
		// Counting only the copies that repair would leave no loss and give 10, and
		// not discounting them at all would give round((20 / 22)^4 * 10) = 7.
		REQUIRE(rtpStream.GetScore() == 8);
	}

	SECTION("packets lost right after a sequence number restart backwards are NACKed")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		for (const uint16_t seq : { 30000, 30001, 30002 })
		{
			packet->SetSequenceNumber(seq);

			rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());
		}

		// The sender restarts its stream with lower sequence numbers, which takes
		// two sequential packets far from the previous ones (the first one is
		// discarded).
		for (const uint16_t seq : { 1000, 1001, 1002 })
		{
			packet->SetSequenceNumber(seq);

			rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());
		}

		REQUIRE(listener.nackedSeqNumbers.empty());

		// Sequence number 1003 is lost.
		packet->SetSequenceNumber(1004);

		listener.shouldTriggerNack = true;

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		REQUIRE(listener.nackedSeqNumbers.size() == 1);

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(listener.nackedSeqNumbers[0] == 1003);
	}

	SECTION("the listener is told once when the stream restarts")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		for (const uint16_t seq : { 1, 2, 3 })
		{
			packet->SetSequenceNumber(seq);

			rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());
		}

		// The first packet far from the previous ones is discarded.
		packet->SetSequenceNumber(30000);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		REQUIRE(listener.restartCount == 0);

		// The next one restarts the stream.
		packet->SetSequenceNumber(30001);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		REQUIRE(listener.restartCount == 1);

		packet->SetSequenceNumber(30002);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		REQUIRE(listener.restartCount == 1);
	}

	SECTION("a packet recovered by RTX too late is not forwarded and never restarts the stream")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		rtpStream.SetRtx(RtxPayloadType, RtxSsrc);

		packet->SetSequenceNumber(1);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		// Sequence number 2 is lost and NACKed.
		packet->SetSequenceNumber(3);

		listener.shouldTriggerNack = true;

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		REQUIRE(listener.nackedSeqNumbers.size() == 1);

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(listener.nackedSeqNumbers[0] == 2);

		// The stream goes on for longer than the allowed misorder.
		for (uint16_t seq{ 4 }; seq <= 2003; ++seq)
		{
			packet->SetSequenceNumber(seq);

			rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());
		}

		// The retransmission of sequence number 2 arrives too late to be forwarded.
		packet->SetSequenceNumber(2);
		packet->RtxEncode(RtxPayloadType, RtxSsrc, /*seq*/ 0);

		REQUIRE(!rtpStream.ReceiveRtxPacket(packet.get(), shared.GetTimeUs()));

		// Then the one of sequence number 3, which was not requested, as part of a
		// burst of consecutive retransmissions.
		packet->SetSequenceNumber(3);
		packet->RtxEncode(RtxPayloadType, RtxSsrc, /*seq*/ 1);

		REQUIRE(!rtpStream.ReceiveRtxPacket(packet.get(), shared.GetTimeUs()));

		// The stream goes on as if nothing happened.
		packet->SetSequenceNumber(2004);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		REQUIRE(listener.restartCount == 0);

		const std::unique_ptr<RTC::RTCP::ReceiverReportPacket> receiverReportPacket{
			RTC::RTCP::ReceiverReportPacket::Factory(rtcpCommon::FactoryBuffer, 1000)
		};

		REQUIRE(rtpStream.AddRtcpReportBlock(receiverReportPacket.get(), shared.GetTimeUs()));

		const std::vector<RTC::RTCP::AnyReportPacket::ReportBlock> reportBlocks =
		  receiverReportPacket->GetReportBlocks();
		const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock = reportBlocks.at(0);

		REQUIRE(reportBlock.extendedHighestSeq == 2004);
	}

	SECTION("late copies of a packet recovered by RTX are not counted as discarded twice")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		rtpStream.SetRtx(RtxPayloadType, RtxSsrc);

		packet->SetSequenceNumber(1);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		// Sequence number 2 is lost and NACKed.
		packet->SetSequenceNumber(3);

		listener.shouldTriggerNack = true;

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		REQUIRE(listener.nackedSeqNumbers.size() == 1);

		// The stream goes on for longer than the allowed misorder.
		for (uint16_t seq{ 4 }; seq <= 2003; ++seq)
		{
			packet->SetSequenceNumber(seq);

			rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());
		}

		// The retransmission of sequence number 2 arrives too late to be forwarded,
		// and then a second copy of it, as when the sender answers two NACKs for
		// the same packet.
		for (const uint16_t rtxSeq : { 0, 1 })
		{
			packet->SetSequenceNumber(2);
			packet->RtxEncode(RtxPayloadType, RtxSsrc, rtxSeq);

			REQUIRE(!rtpStream.ReceiveRtxPacket(packet.get(), shared.GetTimeUs()));
		}

		// The first copy arrived too late, the second one is a duplicate.
		REQUIRE(rtpStream.GetPacketsDiscarded() == 1);
	}

	SECTION("a packet recovered by RTX whose payload the codec cannot parse is not requested anymore")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		// VP8 payload descriptor with no optional fields, followed by 3 bytes of
		// VP8 payload.
		const uint8_t validPayload[] = { 0x00, 0x01, 0x02, 0x03 };
		// VP8 payload descriptor whose X bit says that an extension byte follows,
		// but the payload ends there.
		const uint8_t invalidPayload[] = { 0x80 };

		rtpStream.SetRtx(RtxPayloadType, RtxSsrc);

		packet->SetSequenceNumber(1);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		// Sequence number 2 is lost and NACKed.
		packet->SetSequenceNumber(3);

		listener.shouldTriggerNack = true;

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		REQUIRE(listener.nackedSeqNumbers.size() == 1);

		// Its retransmission arrives, but the codec cannot parse it.
		packet->SetSequenceNumber(2);
		packet->SetPayload(invalidPayload, sizeof(invalidPayload));
		packet->RtxEncode(RtxPayloadType, RtxSsrc, /*seq*/ 0);

		REQUIRE(!rtpStream.ReceiveRtxPacket(packet.get(), shared.GetTimeUs()));

		// It did arrive, so it is not requested anymore and a later copy of it is
		// not taken as a repaired packet.
		packet->SetSequenceNumber(2);
		packet->SetPayload(validPayload, sizeof(validPayload));
		packet->RtxEncode(RtxPayloadType, RtxSsrc, /*seq*/ 1);

		REQUIRE(!rtpStream.ReceiveRtxPacket(packet.get(), shared.GetTimeUs()));
	}

	SECTION("a requested retransmission too late is not forwarded and never restarts the stream")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		packet->SetSequenceNumber(1);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		// Sequence number 2 is lost and NACKed.
		packet->SetSequenceNumber(3);

		listener.shouldTriggerNack = true;

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		REQUIRE(listener.nackedSeqNumbers.size() == 1);

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(listener.nackedSeqNumbers[0] == 2);

		// The stream goes on for longer than the allowed misorder.
		for (uint16_t seq{ 4 }; seq <= 2003; ++seq)
		{
			packet->SetSequenceNumber(seq);

			rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());
		}

		// The retransmission of sequence number 2 arrives in the stream itself
		// (there is no RTX), too late to be forwarded.
		packet->SetSequenceNumber(2);

		REQUIRE(!rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs()));

		// Then sequence number 3 again, which was not requested, right after it.
		packet->SetSequenceNumber(3);

		REQUIRE(!rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs()));

		// The stream goes on as if nothing happened.
		packet->SetSequenceNumber(2004);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		REQUIRE(listener.restartCount == 0);

		const std::unique_ptr<RTC::RTCP::ReceiverReportPacket> receiverReportPacket{
			RTC::RTCP::ReceiverReportPacket::Factory(rtcpCommon::FactoryBuffer, 1000)
		};

		REQUIRE(rtpStream.AddRtcpReportBlock(receiverReportPacket.get(), shared.GetTimeUs()));

		const std::vector<RTC::RTCP::AnyReportPacket::ReportBlock> reportBlocks =
		  receiverReportPacket->GetReportBlocks();
		const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock = reportBlocks.at(0);

		REQUIRE(reportBlock.extendedHighestSeq == 2004);
		// The retransmission of sequence number 2 did arrive, so it is not lost.
		REQUIRE(reportBlock.totalLost == 0);
	}

	SECTION("a stream that only receives retransmissions too late to be forwarded is reported about")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		packet->SetSequenceNumber(1);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		// Sequence number 2 is lost and NACKed.
		packet->SetSequenceNumber(3);

		listener.shouldTriggerNack = true;

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		REQUIRE(listener.nackedSeqNumbers.size() == 1);

		// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
		REQUIRE(listener.nackedSeqNumbers[0] == 2);

		// The stream goes on for longer than the allowed misorder.
		for (uint16_t seq{ 4 }; seq <= 2003; ++seq)
		{
			packet->SetSequenceNumber(seq);

			rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());
		}

		// Once the stream has received nothing else for as long as the report
		// block timeout, the retransmission of sequence number 2 arrives in the
		// stream itself (there is no RTX), too late to be forwarded.
		const int64_t lateUs = shared.GetTimeUs() + (RTC::Consts::RtcpReportBlockTimeoutMs * 1000);

		packet->SetSequenceNumber(2);

		REQUIRE(!rtpStream.ReceivePacket(packet.get(), lateUs));

		// The packet was received, so the stream is reported about.
		REQUIRE(rtpStream.HasRtcpReportBlock(lateUs));
	}

	SECTION("late copies of retransmissions already received never restart the stream")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		packet->SetSequenceNumber(1);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		// Sequence numbers 2 and 3 are lost and NACKed.
		packet->SetSequenceNumber(4);

		listener.shouldTriggerNack = true;

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		REQUIRE(listener.nackedSeqNumbers.size() == 2);

		// The stream goes on for longer than the allowed misorder.
		for (uint16_t seq{ 5 }; seq <= 2004; ++seq)
		{
			packet->SetSequenceNumber(seq);

			rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());
		}

		// Their retransmissions arrive in the stream itself (there is no RTX), and
		// then a second copy of each one, as when the sender answers two NACKs for
		// the same packets. All of them too late to be forwarded.
		for (const uint16_t seq : { 2, 3, 2, 3 })
		{
			packet->SetSequenceNumber(seq);

			REQUIRE(!rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs()));
		}

		// The first copies arrived too late, the second ones are duplicates.
		REQUIRE(rtpStream.GetPacketsDiscarded() == 2);

		// The stream goes on as if nothing happened.
		packet->SetSequenceNumber(2005);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		REQUIRE(listener.restartCount == 0);

		const std::unique_ptr<RTC::RTCP::ReceiverReportPacket> receiverReportPacket{
			RTC::RTCP::ReceiverReportPacket::Factory(rtcpCommon::FactoryBuffer, 1000)
		};

		REQUIRE(rtpStream.AddRtcpReportBlock(receiverReportPacket.get(), shared.GetTimeUs()));

		const std::vector<RTC::RTCP::AnyReportPacket::ReportBlock> reportBlocks =
		  receiverReportPacket->GetReportBlocks();
		const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock = reportBlocks.at(0);

		REQUIRE(reportBlock.extendedHighestSeq == 2005);
	}

	SECTION("RtpStreamRecv::AddRtcpReportBlock() reports a jitter that leaves out RTP timestamp jumps")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		packet->SetSequenceNumber(1);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		packet->SetSequenceNumber(2);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		// The RTP timestamp jumps far ahead while the packet arrives at the very same
		// instant.
		packet->SetSequenceNumber(3);
		packet->SetTimestamp(packet->GetTimestamp() + 1000000000);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		const std::unique_ptr<RTC::RTCP::ReceiverReportPacket> receiverReportPacket{
			RTC::RTCP::ReceiverReportPacket::Factory(rtcpCommon::FactoryBuffer, 1000)
		};

		REQUIRE(rtpStream.AddRtcpReportBlock(receiverReportPacket.get(), shared.GetTimeUs()));

		const std::vector<RTC::RTCP::AnyReportPacket::ReportBlock> reportBlocks =
		  receiverReportPacket->GetReportBlocks();
		const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock = reportBlocks.at(0);

		REQUIRE(reportBlock.jitter == 0);
	}

	SECTION("RtpStreamRecv::AddRtcpReportBlock() reports a jitter that leaves out late packets")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		// All of them carry the same RTP timestamp and arrive at the same instant,
		// one second before now.
		for (const uint16_t seq : { 1, 2, 3 })
		{
			packet->SetSequenceNumber(seq);

			rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs() - 1000000);
		}

		// Sequence number 2 arrives again one second later, as a retransmission
		// would.
		packet->SetSequenceNumber(2);

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		const std::unique_ptr<RTC::RTCP::ReceiverReportPacket> receiverReportPacket{
			RTC::RTCP::ReceiverReportPacket::Factory(rtcpCommon::FactoryBuffer, 1000)
		};

		REQUIRE(rtpStream.AddRtcpReportBlock(receiverReportPacket.get(), shared.GetTimeUs()));

		const std::vector<RTC::RTCP::AnyReportPacket::ReportBlock> reportBlocks =
		  receiverReportPacket->GetReportBlocks();
		const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock = reportBlocks.at(0);

		REQUIRE(reportBlock.jitter == 0);
	}

	SECTION("RtpStreamRecv::AddRtcpReportBlock() truncates the fraction lost")
	{
		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		for (const uint16_t seq : { 1, 2, 3, 4 })
		{
			packet->SetSequenceNumber(seq);

			rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());
		}

		// Sequence number 5 is lost.
		packet->SetSequenceNumber(6);

		listener.shouldTriggerNack = true;

		rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs());

		const std::unique_ptr<RTC::RTCP::ReceiverReportPacket> receiverReportPacket{
			RTC::RTCP::ReceiverReportPacket::Factory(rtcpCommon::FactoryBuffer, 1000)
		};

		REQUIRE(rtpStream.AddRtcpReportBlock(receiverReportPacket.get(), shared.GetTimeUs()));

		const std::vector<RTC::RTCP::AnyReportPacket::ReportBlock> reportBlocks =
		  receiverReportPacket->GetReportBlocks();
		const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock = reportBlocks.at(0);

		// 1 packet lost out of 6 expected is 42.67 as a fixed point number with 8
		// bits of fraction, which RFC 3550 truncates.
		REQUIRE(reportBlock.fractionLost == 42);
	}

	SECTION(
	  "RtpStreamRecv::AddRtcpReportBlock() saturates the packets lost when they do not fit in 32 bits")
	{
		// Each packet is this far ahead of the previous one, just below
		// `RtpStream::MaxDropout`, so all of them are accepted.
		constexpr uint16_t SeqStep{ 2999 };
		// Every packet leaves `SeqStep - 1` lost behind it, so this many of them
		// leave more than 2^31.
		constexpr int64_t PacketCount{ 720000 };

		// Not to NACK the packets lost.
		params.useNack = false;

		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		uint16_t seq{ 1 };

		for (int64_t i{ 0 }; i < PacketCount; ++i)
		{
			packet->SetSequenceNumber(seq);

			REQUIRE(rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs()));

			seq = static_cast<uint16_t>(seq + SeqStep);
		}

		const std::unique_ptr<RTC::RTCP::ReceiverReportPacket> receiverReportPacket{
			RTC::RTCP::ReceiverReportPacket::Factory(rtcpCommon::FactoryBuffer, 1000)
		};

		REQUIRE(rtpStream.AddRtcpReportBlock(receiverReportPacket.get(), shared.GetTimeUs()));

		REQUIRE(rtpStream.GetPacketsLost() == std::numeric_limits<int32_t>::max());

		const std::vector<RTC::RTCP::AnyReportPacket::ReportBlock> reportBlocks =
		  receiverReportPacket->GetReportBlocks();
		const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock = reportBlocks.at(0);

		// RFC 3550 clamps the cumulative number of packets lost to its 24 bits.
		REQUIRE(reportBlock.totalLost == 0x7FFFFF);
	}

	SECTION("a packet whose payload the codec cannot parse is not forwarded but is not lost either")
	{
		// Needed by the codec processing of the packets.
		params.payloadType = packet->GetPayloadType();

		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		// VP8 payload descriptor with no optional fields, followed by 3 bytes of
		// VP8 payload.
		const uint8_t validPayload[] = { 0x00, 0x01, 0x02, 0x03 };
		// VP8 payload descriptor whose X bit says that an extension byte follows,
		// but the payload ends there.
		const uint8_t invalidPayload[] = { 0x80 };

		packet->SetSequenceNumber(1);
		packet->SetPayload(validPayload, sizeof(validPayload));

		REQUIRE(rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs()));

		packet->SetSequenceNumber(2);
		packet->SetPayload(invalidPayload, sizeof(invalidPayload));

		REQUIRE(!rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs()));

		packet->SetSequenceNumber(3);
		packet->SetPayload(validPayload, sizeof(validPayload));

		REQUIRE(rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs()));

		const std::unique_ptr<RTC::RTCP::ReceiverReportPacket> receiverReportPacket{
			RTC::RTCP::ReceiverReportPacket::Factory(rtcpCommon::FactoryBuffer, 1000)
		};

		REQUIRE(rtpStream.AddRtcpReportBlock(receiverReportPacket.get(), shared.GetTimeUs()));

		const std::vector<RTC::RTCP::AnyReportPacket::ReportBlock> reportBlocks =
		  receiverReportPacket->GetReportBlocks();
		const RTC::RTCP::AnyReportPacket::ReportBlock& reportBlock = reportBlocks.at(0);

		// The packet the codec could not parse did arrive, so it is not lost.
		REQUIRE(reportBlock.fractionLost == 0);
		REQUIRE(reportBlock.totalLost == 0);
	}

	SECTION("a stream that only receives packets the codec cannot parse is reported about")
	{
		// Needed by the codec processing of the packets.
		params.payloadType = packet->GetPayloadType();

		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		// VP8 payload descriptor whose X bit says that an extension byte follows,
		// but the payload ends there.
		const uint8_t invalidPayload[] = { 0x80 };

		packet->SetSequenceNumber(1);
		packet->SetPayload(invalidPayload, sizeof(invalidPayload));

		REQUIRE(!rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs()));

		// The packet was received, so the stream is reported about.
		REQUIRE(rtpStream.HasRtcpReportBlock(shared.GetTimeUs()));
	}

	SECTION("a VP9 packet whose payload descriptor cannot be parsed is not forwarded")
	{
		// Needed by the codec processing of the packets.
		params.payloadType = packet->GetPayloadType();
		params.mimeType    = RTC::RTP::Types::RtpCodecMimeType(
		  RTC::RTP::Types::MediaKind::VIDEO, RTC::RTP::Types::RtpCodecMimeSubtype::VP9);

		RtpStreamRecvListener listener;
		RTC::RTP::RtpStreamRecv rtpStream(
		  std::addressof(listener), std::addressof(shared), params, SendNackDelayMs, UseRtpInactivityCheck);

		// VP9 payload descriptor with no optional fields, followed by 3 bytes of
		// VP9 payload.
		const uint8_t validPayload[] = { 0x00, 0x01, 0x02, 0x03 };
		// VP9 payload descriptor whose I bit says that a pictureId follows, but the
		// payload ends there.
		const uint8_t invalidPayload[] = { 0x80 };

		packet->SetSequenceNumber(1);
		packet->SetPayload(validPayload, sizeof(validPayload));

		REQUIRE(rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs()));

		packet->SetSequenceNumber(2);
		packet->SetPayload(invalidPayload, sizeof(invalidPayload));

		REQUIRE(!rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs()));

		packet->SetSequenceNumber(3);
		packet->SetPayload(validPayload, sizeof(validPayload));

		REQUIRE(rtpStream.ReceivePacket(packet.get(), shared.GetTimeUs()));
	}
}
