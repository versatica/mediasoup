#include "fuzzer/include/RTC/RTP/FuzzerPacket.hpp"
#include "RTC/RTP/Packet.hpp"
#include "RTC/RTP/RtpTypes.hpp"
#include "Utils.hpp"
#include <string>
#include <vector>

void FuzzerRtcRtpPacket::Fuzz(const uint8_t* data, size_t len)
{
	if (!RTC::RTP::Packet::IsRtp(data, len))
	{
		return;
	}

	std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Parse(data, len, len) };

	if (!packet)
	{
		return;
	}

	// We need to serialize the packet into a separate buffer because setters
	// below will try to write into packet memory.
	//
	// NOTE: Let's make the buffer bigger to test API that increases packet size.
	const auto buffer = std::make_unique<uint8_t[]>(len + 512);

	packet->Serialize(buffer.get(), len + 512);

	std::vector<RTC::RTP::Packet::Extension> extensions;
	uint8_t extenLen;
	bool voice;
	uint8_t volume;
	bool camera;
	bool flip;
	uint16_t rotation;
	uint32_t absSendTime;
	uint64_t absCaptureTimestamp;
	int64_t estimatedCaptureClockOffset;
	uint16_t playoutDelayMinDelay;
	uint16_t playoutDelayMaxDelay;
	uint16_t wideSeqNumber;
	std::string mid;
	std::string rid;
	std::string rrid;

	packet->GetBuffer();
	packet->GetBufferLength();
	packet->GetLength();
	// packet->Dump();
	packet->GetVersion();
	packet->GetPayloadType();
	packet->SetPayloadType(100);
	packet->HasMarker();
	packet->SetMarker(true);
	packet->SetMarker(false);
	packet->GetSequenceNumber();
	packet->SetSequenceNumber(12345);
	packet->GetTimestamp();
	packet->SetTimestamp(8888);
	packet->GetSsrc();
	packet->SetSsrc(666);
	packet->HasCsrcs();

	packet->HasHeaderExtension();
	packet->GetHeaderExtensionId();
	packet->GetHeaderExtensionValue();
	packet->GetHeaderExtensionValueLength();
	packet->HasExtensions();
	packet->HasOneByteExtensions();
	packet->HasTwoByteExtensions();

	const RTC::RTP::Types::ExtensionMapping extensionMapping{ .mid               = 5,
	                                                          .rid               = 6,
	                                                          .rrid              = 7,
	                                                          .absSendTime       = 3,
	                                                          .transportWideCc01 = 4,
	                                                          .ssrcAudioLevel    = 1,
	                                                          .videoOrientation  = 2,
	                                                          .absCaptureTime    = 9,
	                                                          .playoutDelay      = 8 };

	packet->SetExtensionMapping(extensionMapping);

	packet->HasExtension(5);
	packet->GetExtensionValue(5, extenLen);
	packet->ReadMid(mid);
	packet->UpdateMid(mid);

	packet->HasExtension(6);
	packet->GetExtensionValue(6, extenLen);
	packet->ReadRid(rid);

	packet->HasExtension(7);
	packet->GetExtensionValue(7, extenLen);
	packet->ReadRrid(rrid);

	packet->HasExtension(3);
	packet->GetExtensionValue(3, extenLen);
	packet->ReadAbsSendTime(absSendTime);
	packet->UpdateAbsSendTime(Utils::Time::TimeUsToAbsSendTime(12345678));

	packet->HasExtension(4);
	packet->GetExtensionValue(4, extenLen);
	packet->ReadTransportWideCc01(wideSeqNumber);
	packet->UpdateTransportWideCc01(12345);

	packet->HasExtension(1);
	packet->GetExtensionValue(1, extenLen);
	packet->ReadSsrcAudioLevel(volume, voice);

	packet->HasExtension(2);
	packet->GetExtensionValue(2, extenLen);
	packet->ReadVideoOrientation(camera, flip, rotation);

	packet->HasExtension(8);
	packet->GetExtensionValue(8, extenLen);
	packet->ReadPlayoutDelay(playoutDelayMinDelay, playoutDelayMaxDelay);

	packet->HasExtension(9);
	packet->GetExtensionValue(9, extenLen);
	packet->ReadAbsCaptureTime(absCaptureTimestamp, estimatedCaptureClockOffset);
	packet->UpdateAbsCaptureTime(12345678);

	packet->HasExtension(6);
	packet->HasExtension(7);
	packet->HasExtension(8);
	packet->HasExtension(9);
	packet->HasExtension(10);
	packet->HasExtension(11);
	packet->HasExtension(12);
	packet->HasExtension(13);
	packet->HasExtension(14);
	packet->HasExtension(15);

	const uint8_t value1[] = { 0x01, 0x02, 0x03, 0x04 };

	extensions.emplace_back(
	  RTC::RTP::Types::RtpHeaderExtensionUriType::MID, // type
	  1,                                               // id
	  4,                                               // len
	  value1                                           // value
	);

	const uint8_t value2[] = { 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x10, 0x11 };

	extensions.emplace_back(
	  RTC::RTP::Types::RtpHeaderExtensionUriType::RTP_STREAM_ID, // type
	  2,                                                         // id
	  11,                                                        // len
	  value2                                                     // value
	);

	static_cast<void>(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::OneByte, extensions));
	static_cast<void>(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::TwoByte, extensions));
	static_cast<void>(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::Auto, extensions));

	extensions.clear();

	static_cast<void>(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::TwoByte, extensions));
	static_cast<void>(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::OneByte, extensions));
	static_cast<void>(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::Auto, extensions));

	const uint8_t value3[] = { 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C,
	                           0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18 };

	extensions.emplace_back(
	  RTC::RTP::Types::RtpHeaderExtensionUriType::MID, // type
	  14,                                              // id
	  24,                                              // len
	  value3                                           // value
	);

	extensions.emplace_back(
	  RTC::RTP::Types::RtpHeaderExtensionUriType::RTP_STREAM_ID, // type
	  15,                                                        // id
	  24,                                                        // len
	  value3                                                     // value
	);

	extensions.emplace_back(
	  RTC::RTP::Types::RtpHeaderExtensionUriType::REPAIRED_RTP_STREAM_ID, // type
	  22,                                                                 // id
	  24,                                                                 // len
	  value3                                                              // value
	);

	extensions.emplace_back(
	  RTC::RTP::Types::RtpHeaderExtensionUriType::DEPENDENCY_DESCRIPTOR, // type
	  100,                                                               // id
	  24,                                                                // len
	  value3                                                             // value
	);

	// NOTE: Cannot use One-Byte extensions because we are using big ids and
	// lengths.
	// packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::OneByte, extensions);
	static_cast<void>(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::TwoByte, extensions));
	static_cast<void>(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::Auto, extensions));

	packet->HasExtension(13);
	packet->GetExtensionValue(13, extenLen);
	packet->ReadAbsSendTime(absSendTime);
	packet->UpdateAbsSendTime(Utils::Time::TimeUsToAbsSendTime(12345678));

	packet->HasExtension(14);
	packet->GetExtensionValue(14, extenLen);
	packet->ReadTransportWideCc01(wideSeqNumber);
	packet->UpdateTransportWideCc01(12345);

	packet->HasExtension(11);
	packet->GetExtensionValue(11, extenLen);
	packet->ReadSsrcAudioLevel(volume, voice);

	packet->HasExtension(12);
	packet->GetExtensionValue(12, extenLen);
	packet->ReadVideoOrientation(camera, flip, rotation);

	packet->HasExtension(15);
	packet->GetExtensionValue(15, extenLen);
	packet->ReadPlayoutDelay(playoutDelayMinDelay, playoutDelayMaxDelay);

	packet->HasExtension(16);
	packet->GetExtensionValue(16, extenLen);
	packet->ReadAbsCaptureTime(absCaptureTimestamp, estimatedCaptureClockOffset);
	packet->UpdateAbsCaptureTime(12345678);

	packet->HasPayload();
	packet->GetPayload();
	packet->GetPayloadLength();
	packet->HasPadding();
	packet->IsPaddedTo4Bytes();
	packet->GetPaddingLength();
	packet->SetPaddingLength(1);
	packet->SetPaddingLength(6);
	packet->SetPaddingLength(0);
	packet->IsPaddedTo4Bytes();

	// clang-format off
	const uint8_t payload[] =
	{
		0x11, 0x22, 0x33, 0x44,
		0x55, 0x66, 0x77, 0x88,
		0x99, 0xAA
	};
	// clang-format on

	packet->SetPayload(payload, sizeof(payload));
	packet->RtxEncode(1, 2, 3);
	packet->RtxDecode(4, 5);
	packet->PadTo4Bytes();
	static_cast<void>(packet->ShiftPayload(4, 2));
	static_cast<void>(packet->ShiftPayload(4, -2));
	static_cast<void>(packet->ShiftPayload(3, 4));
	static_cast<void>(packet->ShiftPayload(3, -4));

	// These cannot be tested this way.
	// packet->SetPayloadDescriptorHandler();
	// packet->ProcessPayload();
	// packet->GetPayloadEncoder();
	// packet->EncodePayload();
	// packet->RestorePayload();
	// packet->IsKeyFrame();
	// packet->GetSpatialLayer();
	// packet->GetTemporalLayer();

	const auto buffer2 = std::make_unique<uint8_t[]>(len + 512);

	packet.reset(packet->Clone(buffer2.get(), len + 512));

	packet->RemoveHeaderExtension();
	packet->SetPayloadLength(sizeof(payload) - 2);
	packet->RemovePayload();

	// Regression test for GHSA-jhm4-v227-4375 (CWE-787 OOB write in
	// `UpdateDependencyDescriptor()`). Build a fresh packet with a tightly-sized
	// DEPENDENCY_DESCRIPTOR value and attempt to update it with the raw fuzzer
	// input as the new descriptor bytes. When the new length exceeds the original
	// the fixed code must return false without writing out of bounds; when it
	// fits it must succeed. AddressSanitizer will catch any regression here.
	{
		constexpr size_t BufferLength{ 512 };

		static thread_local uint8_t buffer[BufferLength];

		std::unique_ptr<RTC::RTP::Packet> packet{ RTC::RTP::Packet::Factory(buffer, BufferLength) };

		if (!packet)
		{
			return;
		}

		// Use the first byte of the fuzzer input to pick the slot size
		// (1..15 is the valid One-Byte extension range).
		const uint8_t extenLen = (data[0] % 15) + 1;

		static thread_local uint8_t extenValue[15];

		// clang-format off
		const std::vector<RTC::RTP::Packet::Extension> extensions {
			{
				RTC::RTP::Types::RtpHeaderExtensionUriType::DEPENDENCY_DESCRIPTOR,
				static_cast<uint8_t>(RTC::RTP::Types::RtpHeaderExtensionUriType::DEPENDENCY_DESCRIPTOR),
				extenLen,
				extenValue
			}
		};
		// clang-format on

		static_cast<void>(packet->SetExtensions(RTC::RTP::Packet::ExtensionsForm::OneByte, extensions));

		// Call `UpdateDependencyDescriptor()` with the full fuzzer input as
		// the replacement bytes. This covers:
		//   len > slotLen  -> no OOB write (was the bug).
		//   len <= slotLen -> in-place update.
		//   len == 0       -> must not crash.
		packet->UpdateDependencyDescriptor(data, len);
	}
}
