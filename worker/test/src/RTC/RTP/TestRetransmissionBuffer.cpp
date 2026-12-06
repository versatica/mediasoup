#include "common.hpp"
#include "RTC/RTP/Packet.hpp"
#include "RTC/RTP/PacketUtils.hpp"
#include "RTC/RTP/RetransmissionBuffer.hpp"
#include <catch2/catch_test_macros.hpp>
#include <vector>

SCENARIO("RTP RetransmissionBuffer", "[rtp][rtx]")
{
	// Class inheriting from `RetransmissionBuffer` so we can access its protected
	// `buffer` member.
	class RtpMyRetransmissionBuffer : public RTC::RTP::RetransmissionBuffer
	{
	public:
		struct VerificationItem
		{
			bool isPresent;
			uint16_t sequenceNumber;
			uint32_t timestamp;
		};

	public:
		RtpMyRetransmissionBuffer(
		  uint16_t maxItems,
		  uint16_t absoluteMaxItems,
		  int64_t minRetentionMs,
		  int64_t maxRetransmissionDelayMs,
		  uint32_t clockRate)
		  : RTC::RTP::RetransmissionBuffer(
		      maxItems, absoluteMaxItems, minRetentionMs, maxRetransmissionDelayMs, clockRate)
		{
		}

		/**
		 * Buffer whose items are removed as soon as `maxItems` is exceeded,
		 * regardless of when they were stored.
		 */
		RtpMyRetransmissionBuffer(uint16_t maxItems, int64_t maxRetransmissionDelayMs, uint32_t clockRate)
		  : RtpMyRetransmissionBuffer(maxItems, maxItems, 0, maxRetransmissionDelayMs, clockRate)
		{
		}

	public:
		void Insert(uint16_t seq, uint32_t timestamp, int64_t nowMs = 0)
		{
			// clang-format off
			uint8_t rtpBuffer[] =
			{
				0b10000000, 0b01111011, 0b01010010, 0b00001110,
				0b01011011, 0b01101011, 0b11001010, 0b10110101,
				0, 0, 0, 2
			};
			// clang-format on

			const std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Parse(
				rtpBuffer, sizeof(rtpBuffer)) };

			REQUIRE(packet);

			packet->SetSequenceNumber(seq);
			packet->SetTimestamp(timestamp);

			auto* const item = RTC::RTP::RetransmissionBuffer::Insert(packet.get(), nowMs);

			if (item)
			{
				item->sharedPacket = RTC::RTP::PacketUtils::ClonePacket(packet.get());
			}
		}

		void AssertBuffer(const std::vector<VerificationItem>& verificationBuffer)
		{
			REQUIRE(verificationBuffer.size() == this->buffer.size());

			for (size_t idx{ 0 }; idx < verificationBuffer.size(); ++idx)
			{
				const auto& verificationItem = verificationBuffer.at(idx);
				const auto& item             = this->buffer.at(idx);

				REQUIRE(verificationItem.isPresent == item.has_value());

				if (item.has_value())
				{
					REQUIRE(verificationItem.sequenceNumber == item.value().sequenceNumber);
					REQUIRE(verificationItem.timestamp == item.value().timestamp);
				}
			}
		}
	};

	SECTION("proper packets received in order")
	{
		const uint16_t maxItems{ 4 };
		const int64_t maxRetransmissionDelayMs{ 2000 };
		const uint32_t clockRate{ 90000 };

		RtpMyRetransmissionBuffer myRetransmissionBuffer(maxItems, maxRetransmissionDelayMs, clockRate);

		myRetransmissionBuffer.Insert(10001, 1000000000);
		myRetransmissionBuffer.Insert(10002, 1000000000);
		myRetransmissionBuffer.Insert(10003, 1000000200);
		myRetransmissionBuffer.Insert(10004, 1000000200);

		myRetransmissionBuffer.AssertBuffer(
		  {
		    { .isPresent = true, .sequenceNumber = 10001, .timestamp = 1000000000 },
		    { .isPresent = true, .sequenceNumber = 10002, .timestamp = 1000000000 },
		    { .isPresent = true, .sequenceNumber = 10003, .timestamp = 1000000200 },
		    { .isPresent = true, .sequenceNumber = 10004, .timestamp = 1000000200 }
    });
	}

	SECTION("proper packets received out of order")
	{
		const uint16_t maxItems{ 4 };
		const int64_t maxRetransmissionDelayMs{ 2000 };
		const uint32_t clockRate{ 90000 };

		RtpMyRetransmissionBuffer myRetransmissionBuffer(maxItems, maxRetransmissionDelayMs, clockRate);

		myRetransmissionBuffer.Insert(20004, 2000000200);
		myRetransmissionBuffer.Insert(20001, 2000000000);
		myRetransmissionBuffer.Insert(20003, 2000000200);
		myRetransmissionBuffer.Insert(20002, 2000000000);

		myRetransmissionBuffer.AssertBuffer(
		  {
		    { .isPresent = true, .sequenceNumber = 20001, .timestamp = 2000000000 },
		    { .isPresent = true, .sequenceNumber = 20002, .timestamp = 2000000000 },
		    { .isPresent = true, .sequenceNumber = 20003, .timestamp = 2000000200 },
		    { .isPresent = true, .sequenceNumber = 20004, .timestamp = 2000000200 }
    });
	}

	SECTION("packet with too new sequence number produces buffer emptying")
	{
		const uint16_t maxItems{ 4 };
		const int64_t maxRetransmissionDelayMs{ 2000 };
		const uint32_t clockRate{ 90000 };

		RtpMyRetransmissionBuffer myRetransmissionBuffer(maxItems, maxRetransmissionDelayMs, clockRate);

		myRetransmissionBuffer.Insert(30001, 3000000000);
		myRetransmissionBuffer.Insert(30002, 3000000000);
		myRetransmissionBuffer.Insert(30003, 3000000200);
		myRetransmissionBuffer.Insert(40000, 3000003000);

		myRetransmissionBuffer.AssertBuffer(
		  {
		    { .isPresent = true, .sequenceNumber = 40000, .timestamp = 3000003000 }
    });
	}

	SECTION("blank slots are properly created")
	{
		const uint16_t maxItems{ 10 };
		const int64_t maxRetransmissionDelayMs{ 2000 };
		const uint32_t clockRate{ 90000 };

		RtpMyRetransmissionBuffer myRetransmissionBuffer(maxItems, maxRetransmissionDelayMs, clockRate);

		myRetransmissionBuffer.Insert(40002, 4000000002);
		// Packet must be discarded since its timestamp is lower than in seq 40002.
		myRetransmissionBuffer.Insert(40003, 4000000001);
		// Must produce 1 blank slot.
		myRetransmissionBuffer.Insert(40004, 4000000004);
		// Discarded (duplicated).
		myRetransmissionBuffer.Insert(40002, 4000000002);
		// Must produce 4 blank slot.
		myRetransmissionBuffer.Insert(40008, 4000000008);
		myRetransmissionBuffer.Insert(40006, 4000000006);
		// Must produce 1 blank slot at the front.
		myRetransmissionBuffer.Insert(40000, 4000000000);

		myRetransmissionBuffer.AssertBuffer(
		  {
		    { .isPresent = true,  .sequenceNumber = 40000, .timestamp = 4000000000 },
		    { .isPresent = false, .sequenceNumber = 0,     .timestamp = 0          },
		    { .isPresent = true,  .sequenceNumber = 40002, .timestamp = 4000000002 },
		    { .isPresent = false, .sequenceNumber = 0,     .timestamp = 0          },
		    { .isPresent = true,  .sequenceNumber = 40004, .timestamp = 4000000004 },
		    { .isPresent = false, .sequenceNumber = 0,     .timestamp = 0          },
		    { .isPresent = true,  .sequenceNumber = 40006, .timestamp = 4000000006 },
		    { .isPresent = false, .sequenceNumber = 0,     .timestamp = 0          },
		    { .isPresent = true,  .sequenceNumber = 40008, .timestamp = 4000000008 }
    });
	}

	SECTION("packet with too old sequence number is discarded")
	{
		const uint16_t maxItems{ 4 };
		const int64_t maxRetransmissionDelayMs{ 2000 };
		const uint32_t clockRate{ 90000 };

		RtpMyRetransmissionBuffer myRetransmissionBuffer(maxItems, maxRetransmissionDelayMs, clockRate);

		myRetransmissionBuffer.Insert(10001, 1000000001);
		myRetransmissionBuffer.Insert(10002, 1000000002);
		myRetransmissionBuffer.Insert(10003, 1000000003);
		// Too old seq.
		myRetransmissionBuffer.Insert(40000, 1000000000);

		myRetransmissionBuffer.AssertBuffer(
		  {
		    { .isPresent = true, .sequenceNumber = 10001, .timestamp = 1000000001 },
		    { .isPresent = true, .sequenceNumber = 10002, .timestamp = 1000000002 },
		    { .isPresent = true, .sequenceNumber = 10003, .timestamp = 1000000003 }
    });
	}

	SECTION("packet with too old timestamp is discarded")
	{
		const uint16_t maxItems{ 4 };
		const int64_t maxRetransmissionDelayMs{ 2000 };
		const uint32_t clockRate{ 90000 };
		const auto maxDiffTs = static_cast<uint32_t>(maxRetransmissionDelayMs * clockRate / 1000);

		RtpMyRetransmissionBuffer myRetransmissionBuffer(maxItems, maxRetransmissionDelayMs, clockRate);

		myRetransmissionBuffer.Insert(10001, 1000000001);
		myRetransmissionBuffer.Insert(10002, 1000000002);
		myRetransmissionBuffer.Insert(10003, 1000000003);
		// Too old timestamp (subtract 100 to avoid math issues).
		myRetransmissionBuffer.Insert(10000, 1000000003 - maxDiffTs - 100);

		myRetransmissionBuffer.AssertBuffer(
		  {
		    { .isPresent = true, .sequenceNumber = 10001, .timestamp = 1000000001 },
		    { .isPresent = true, .sequenceNumber = 10002, .timestamp = 1000000002 },
		    { .isPresent = true, .sequenceNumber = 10003, .timestamp = 1000000003 }
    });
	}

	SECTION("packet with very newest timestamp is inserted as newest item despite its seq is old")
	{
		const uint16_t maxItems{ 4 };
		const int64_t maxRetransmissionDelayMs{ 2000 };
		const uint32_t clockRate{ 90000 };

		RtpMyRetransmissionBuffer myRetransmissionBuffer(maxItems, maxRetransmissionDelayMs, clockRate);

		// Scenario based on https://github.com/versatica/mediasoup/issues/1037.

		myRetransmissionBuffer.Insert(24816, 1024930187);
		myRetransmissionBuffer.Insert(24980, 1025106407);
		myRetransmissionBuffer.Insert(18365, 1026593387);

		myRetransmissionBuffer.AssertBuffer(
		  {
		    { .isPresent = true, .sequenceNumber = 18365, .timestamp = 1026593387 }
    });
	}

	SECTION(
	  "packet with lower seq than newest packet in the buffer and higher timestamp forces buffer emptying")
	{
		const uint16_t maxItems{ 4 };
		const int64_t maxRetransmissionDelayMs{ 2000 };
		const uint32_t clockRate{ 90000 };

		RtpMyRetransmissionBuffer myRetransmissionBuffer(maxItems, maxRetransmissionDelayMs, clockRate);

		myRetransmissionBuffer.Insert(33331, 1000000001);
		myRetransmissionBuffer.Insert(33332, 1000000002);
		myRetransmissionBuffer.Insert(33330, 1000000003);

		myRetransmissionBuffer.AssertBuffer(
		  {
		    { .isPresent = true, .sequenceNumber = 33330, .timestamp = 1000000003 }
    });
	}

	SECTION(
	  "packet with higher seq than newest packet in the buffer and too old timestamp forces buffer emptying")
	{
		const uint16_t maxItems{ 4 };
		const int64_t maxRetransmissionDelayMs{ 2000 };
		const uint32_t clockRate{ 90000 };
		const auto maxDiffTs = static_cast<uint32_t>(maxRetransmissionDelayMs * clockRate / 1000);

		RtpMyRetransmissionBuffer myRetransmissionBuffer(maxItems, maxRetransmissionDelayMs, clockRate);

		myRetransmissionBuffer.Insert(10001, 1000000001);
		myRetransmissionBuffer.Insert(10002, 1000000002);
		myRetransmissionBuffer.Insert(10003, 1000000003);
		// Timestamp goes back further than maxRetransmissionDelayMs (subtract 100 to
		// avoid math issues).
		myRetransmissionBuffer.Insert(10004, 1000000003 - maxDiffTs - 100);

		myRetransmissionBuffer.AssertBuffer(
		  {
		    { .isPresent = true, .sequenceNumber = 10004, .timestamp = 1000000003 - maxDiffTs - 100 }
    });
	}

	SECTION("stored packet is too old once maxRetransmissionDelayMs elapsed since it was stored")
	{
		const uint16_t maxItems{ 4 };
		const int64_t maxRetransmissionDelayMs{ 2000 };
		const uint32_t clockRate{ 90000 };
		const int64_t firstStoredAtMs{ 5000 };

		RtpMyRetransmissionBuffer myRetransmissionBuffer(maxItems, maxRetransmissionDelayMs, clockRate);

		// Both packets have the same timestamp so the age measured by timestamp
		// doesn't play any role here.
		myRetransmissionBuffer.Insert(10001, 1000000000, firstStoredAtMs);
		myRetransmissionBuffer.Insert(10002, 1000000000, firstStoredAtMs + 1);

		const RTC::RTP::RetransmissionBuffer::Item* const item1 = myRetransmissionBuffer.Get(10001);
		const RTC::RTP::RetransmissionBuffer::Item* const item2 = myRetransmissionBuffer.Get(10002);

		REQUIRE(item1);
		REQUIRE(item2);

		// Right at the limit the packet is not too old yet.
		REQUIRE(
		  myRetransmissionBuffer.IsTooOld(item1, firstStoredAtMs + maxRetransmissionDelayMs) == false);

		// Past the limit it is, even if no newer packet has been stored.
		REQUIRE(myRetransmissionBuffer.IsTooOld(item1, firstStoredAtMs + maxRetransmissionDelayMs + 1));

		// Each packet counts from the instant it was stored.
		REQUIRE(
		  myRetransmissionBuffer.IsTooOld(item2, firstStoredAtMs + maxRetransmissionDelayMs + 1) == false);
	}

	SECTION("items stored less than minRetentionMs ago are not removed when exceeding maxItems")
	{
		constexpr uint16_t MaxItems{ 4 };
		constexpr uint16_t AbsoluteMaxItems{ 8 };
		constexpr int64_t MinRetentionMs{ 1000 };
		constexpr int64_t MaxRetransmissionDelayMs{ 2000 };
		constexpr uint32_t ClockRate{ 90000 };

		RtpMyRetransmissionBuffer myRetransmissionBuffer(
		  MaxItems, AbsoluteMaxItems, MinRetentionMs, MaxRetransmissionDelayMs, ClockRate);

		myRetransmissionBuffer.Insert(10001, 1000000001, 0);
		myRetransmissionBuffer.Insert(10002, 1000000002, 0);
		myRetransmissionBuffer.Insert(10003, 1000000003, 0);
		myRetransmissionBuffer.Insert(10004, 1000000004, 0);
		myRetransmissionBuffer.Insert(10005, 1000000005, 0);
		myRetransmissionBuffer.Insert(10006, 1000000006, 0);

		myRetransmissionBuffer.AssertBuffer(
		  {
		    { .isPresent = true, .sequenceNumber = 10001, .timestamp = 1000000001 },
		    { .isPresent = true, .sequenceNumber = 10002, .timestamp = 1000000002 },
		    { .isPresent = true, .sequenceNumber = 10003, .timestamp = 1000000003 },
		    { .isPresent = true, .sequenceNumber = 10004, .timestamp = 1000000004 },
		    { .isPresent = true, .sequenceNumber = 10005, .timestamp = 1000000005 },
		    { .isPresent = true, .sequenceNumber = 10006, .timestamp = 1000000006 }
    });
	}

	SECTION("items stored more than minRetentionMs ago are removed when exceeding maxItems")
	{
		constexpr uint16_t MaxItems{ 4 };
		constexpr uint16_t AbsoluteMaxItems{ 8 };
		constexpr int64_t MinRetentionMs{ 1000 };
		constexpr int64_t MaxRetransmissionDelayMs{ 2000 };
		constexpr uint32_t ClockRate{ 90000 };

		RtpMyRetransmissionBuffer myRetransmissionBuffer(
		  MaxItems, AbsoluteMaxItems, MinRetentionMs, MaxRetransmissionDelayMs, ClockRate);

		myRetransmissionBuffer.Insert(10001, 1000000001, 0);
		myRetransmissionBuffer.Insert(10002, 1000000002, 0);
		myRetransmissionBuffer.Insert(10003, 1000000003, 500);
		myRetransmissionBuffer.Insert(10004, 1000000004, 500);
		myRetransmissionBuffer.Insert(10005, 1000000005, 500);
		myRetransmissionBuffer.Insert(10006, 1000000006, 500);
		// The two oldest items are removed, but not the next one since it was
		// stored less than `MinRetentionMs` ago, even if the buffer still exceeds
		// `MaxItems`.
		myRetransmissionBuffer.Insert(10007, 1000000007, MinRetentionMs + 1);

		myRetransmissionBuffer.AssertBuffer(
		  {
		    { .isPresent = true, .sequenceNumber = 10003, .timestamp = 1000000003 },
		    { .isPresent = true, .sequenceNumber = 10004, .timestamp = 1000000004 },
		    { .isPresent = true, .sequenceNumber = 10005, .timestamp = 1000000005 },
		    { .isPresent = true, .sequenceNumber = 10006, .timestamp = 1000000006 },
		    { .isPresent = true, .sequenceNumber = 10007, .timestamp = 1000000007 }
    });
	}

	SECTION("items are removed regardless of when they were stored when exceeding absoluteMaxItems")
	{
		constexpr uint16_t MaxItems{ 2 };
		constexpr uint16_t AbsoluteMaxItems{ 4 };
		constexpr int64_t MinRetentionMs{ 1000 };
		constexpr int64_t MaxRetransmissionDelayMs{ 2000 };
		constexpr uint32_t ClockRate{ 90000 };

		RtpMyRetransmissionBuffer myRetransmissionBuffer(
		  MaxItems, AbsoluteMaxItems, MinRetentionMs, MaxRetransmissionDelayMs, ClockRate);

		myRetransmissionBuffer.Insert(10001, 1000000001, 0);
		myRetransmissionBuffer.Insert(10002, 1000000002, 0);
		myRetransmissionBuffer.Insert(10003, 1000000003, 0);
		myRetransmissionBuffer.Insert(10004, 1000000004, 0);
		myRetransmissionBuffer.Insert(10005, 1000000005, 0);

		myRetransmissionBuffer.AssertBuffer(
		  {
		    { .isPresent = true, .sequenceNumber = 10002, .timestamp = 1000000002 },
		    { .isPresent = true, .sequenceNumber = 10003, .timestamp = 1000000003 },
		    { .isPresent = true, .sequenceNumber = 10004, .timestamp = 1000000004 },
		    { .isPresent = true, .sequenceNumber = 10005, .timestamp = 1000000005 }
    });
	}

	SECTION(
	  "blank slots are not added to the front once all items stored more than minRetentionMs ago are removed")
	{
		constexpr uint16_t MaxItems{ 4 };
		constexpr uint16_t AbsoluteMaxItems{ 8 };
		constexpr int64_t MinRetentionMs{ 1000 };
		constexpr int64_t MaxRetransmissionDelayMs{ 2000 };
		constexpr uint32_t ClockRate{ 90000 };

		RtpMyRetransmissionBuffer myRetransmissionBuffer(
		  MaxItems, AbsoluteMaxItems, MinRetentionMs, MaxRetransmissionDelayMs, ClockRate);

		myRetransmissionBuffer.Insert(10001, 1000000001, 0);
		// Would need 4 blank slots, but the only item is removed since it was
		// stored more than `MinRetentionMs` ago, so no blank slot is added.
		myRetransmissionBuffer.Insert(10006, 1000000006, MinRetentionMs + 1);

		myRetransmissionBuffer.AssertBuffer(
		  {
		    { .isPresent = true, .sequenceNumber = 10006, .timestamp = 1000000006 }
    });
	}

	SECTION(
	  "blank slots are added after items stored less than minRetentionMs ago when exceeding maxItems")
	{
		constexpr uint16_t MaxItems{ 4 };
		constexpr uint16_t AbsoluteMaxItems{ 8 };
		constexpr int64_t MinRetentionMs{ 1000 };
		constexpr int64_t MaxRetransmissionDelayMs{ 2000 };
		constexpr uint32_t ClockRate{ 90000 };

		RtpMyRetransmissionBuffer myRetransmissionBuffer(
		  MaxItems, AbsoluteMaxItems, MinRetentionMs, MaxRetransmissionDelayMs, ClockRate);

		myRetransmissionBuffer.Insert(10001, 1000000001, 0);
		// Needs 4 blank slots, and the only item is kept since it was stored less
		// than `MinRetentionMs` ago.
		myRetransmissionBuffer.Insert(10006, 1000000006, 10);

		myRetransmissionBuffer.AssertBuffer(
		  {
		    { .isPresent = true,  .sequenceNumber = 10001, .timestamp = 1000000001 },
		    { .isPresent = false, .sequenceNumber = 0,     .timestamp = 0          },
		    { .isPresent = false, .sequenceNumber = 0,     .timestamp = 0          },
		    { .isPresent = false, .sequenceNumber = 0,     .timestamp = 0          },
		    { .isPresent = false, .sequenceNumber = 0,     .timestamp = 0          },
		    { .isPresent = true,  .sequenceNumber = 10006, .timestamp = 1000000006 }
    });
	}

	SECTION("fuzzer generated packets")
	{
		const uint16_t maxItems{ 2500 };
		const int64_t maxRetransmissionDelayMs{ 2000 };
		const uint32_t clockRate{ 90000 };

		RtpMyRetransmissionBuffer myRetransmissionBuffer(maxItems, maxRetransmissionDelayMs, clockRate);

		// These packets reproduce an already fixed crash reported here:
		// https://github.com/versatica/mediasoup/issues/1027#issuecomment-1478464584
		// I've commented first packets and just left those that produce the crash.

		// myRetransmissionBuffer.Insert(14906, 976891962);
		// myRetransmissionBuffer.Insert(14906, 976891962);
		// myRetransmissionBuffer.Insert(14906, 976892730);
		// myRetransmissionBuffer.Insert(13157, 862283031);
		// myRetransmissionBuffer.Insert(13114, 859453491);
		// myRetransmissionBuffer.Insert(14906, 976892264);
		// myRetransmissionBuffer.Insert(14906, 976897098);
		// myRetransmissionBuffer.Insert(13114, 859464290);
		// myRetransmissionBuffer.Insert(14906, 976889088);
		// myRetransmissionBuffer.Insert(13056, 855638184);
		// myRetransmissionBuffer.Insert(14906, 976891950);
		// myRetransmissionBuffer.Insert(17722, 1161443894);
		// myRetransmissionBuffer.Insert(12846, 841888049);
		// myRetransmissionBuffer.Insert(14906, 976905830);
		// myRetransmissionBuffer.Insert(15677, 1027420485);
		// myRetransmissionBuffer.Insert(33742, 2211317269);
		// myRetransmissionBuffer.Insert(14906, 976892672);
		// myRetransmissionBuffer.Insert(13102, 858665774);
		// myRetransmissionBuffer.Insert(12850, 842150702);
		// myRetransmissionBuffer.Insert(14906, 976891941);
		// myRetransmissionBuffer.Insert(15677, 1027423549);
		// myRetransmissionBuffer.Insert(12346, 809120580);
		// myRetransmissionBuffer.Insert(12645, 828715313);
		myRetransmissionBuffer.Insert(12645, 828702743);
		myRetransmissionBuffer.Insert(33998, 2228092928);
		myRetransmissionBuffer.Insert(33998, 2228092928);
	}
}
