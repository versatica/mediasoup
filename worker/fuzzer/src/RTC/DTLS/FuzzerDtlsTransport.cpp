#define MS_CLASS "FuzzerRtcDtlsDtlsTransport"
// #define MS_LOG_DEV_LEVEL 3

#include "fuzzer/include/RTC/DTLS/FuzzerDtlsTransport.hpp"
#include "Logger.hpp"
#include "Utils.hpp"
#include "mocks/include/MockShared.hpp"

void FuzzerRtcDtlsDtlsTransport::Fuzz(const uint8_t* data, size_t len)
{
	// NOTE: These are destroyed in reverse order, so the `DtlsTransport` goes
	// before the listener and the shared instance it points to.
	static thread_local mocks::MockShared shared(/*getTimeUs*/
	                                             []() -> int64_t
	                                             {
		                                             return 1000 * 1000;
	                                             });
	static thread_local DtlsTransportListener dtlsTransportListener;

	// `DtlsTransport` instance. It's reset every time DTLS handshake fails or
	// DTLS is closed.
	static thread_local std::unique_ptr<RTC::DTLS::DtlsTransport> dtlsTransport;

	if (!RTC::DTLS::DtlsTransport::IsDtls(data, len))
	{
		return;
	}

	if (!dtlsTransport)
	{
		MS_DEBUG_DEV("no DtlsTransport, creating it");

		dtlsTransport = std::make_unique<RTC::DTLS::DtlsTransport>(
		  std::addressof(dtlsTransportListener), std::addressof(shared));

		// Local DTLS role must be 'server' or 'client'. Choose it based on
		// randomness of first given byte.
		const auto localRole =
		  data[0] % 2 == 0 ? RTC::DTLS::Types::DtlsRole::SERVER : RTC::DTLS::Types::DtlsRole::CLIENT;

		// Remote DTLS fingerprint random generation.
		// NOTE: Use a random integer in range 1..5 since `FingerprintAlgorithm`
		// enum has 5 possible values starting with value 1.
		const RTC::DTLS::Types::DtlsFingerprint dtlsRemoteFingerprint{
			.algorithm = static_cast<RTC::DTLS::Types::DtlsFingerprintAlgorithm>(
			  Utils::Crypto::GetRandomUInt<uint16_t>(1, 5)),
			.value = Utils::Crypto::GetRandomString(Utils::Crypto::GetRandomUInt<uint16_t>(3, 20))
		};

		dtlsTransport->Run(localRole);
		dtlsTransport->SetRemoteFingerprint(dtlsRemoteFingerprint);
	}

	dtlsTransport->ProcessDtlsData(data, len, shared.GetTimeUs());

	// DTLS may have failed or closed after `ProcessDtlsData()`. If so, unset it.
	if (
	  dtlsTransport->GetState() == RTC::DTLS::Types::DtlsState::FAILED ||
	  dtlsTransport->GetState() == RTC::DTLS::Types::DtlsState::CLOSED)
	{
		MS_DEBUG_DEV("DtlsTransport state is 'failed' or 'closed', unsetting it");

		dtlsTransport.reset();
	}
	else
	{
		dtlsTransport->SendApplicationData(data, len);
	}
}

void FuzzerRtcDtlsDtlsTransport::DtlsTransportListener::OnDtlsTransportConnecting(
  RTC::DTLS::DtlsTransport* /*dtlsTransport*/)
{
	MS_DEBUG_DEV("DtlsTransport singleton connecting");
}

void FuzzerRtcDtlsDtlsTransport::DtlsTransportListener::OnDtlsTransportConnected(
  RTC::DTLS::DtlsTransport* /*dtlsTransport*/,
  RTC::SRTP::Types::SrtpCryptoSuite /*srtpCryptoSuite*/,
  const uint8_t* /*srtpLocalKey*/,
  size_t /*srtpLocalKeyLen*/,
  const uint8_t* /*srtpRemoteKey*/,
  size_t /*srtpRemoteKeyLen*/)
{
	MS_DEBUG_DEV("DtlsTransport singleton connected");
}

void FuzzerRtcDtlsDtlsTransport::DtlsTransportListener::OnDtlsTransportFailed(
  RTC::DTLS::DtlsTransport* /*dtlsTransport*/)
{
	MS_DEBUG_DEV("DtlsTransport singleton failed");
}

void FuzzerRtcDtlsDtlsTransport::DtlsTransportListener::OnDtlsTransportClosed(
  RTC::DTLS::DtlsTransport* /*dtlsTransport*/)
{
	MS_DEBUG_DEV("DtlsTransport singleton closed");
}

void FuzzerRtcDtlsDtlsTransport::DtlsTransportListener::OnDtlsTransportSendData(
  RTC::DTLS::DtlsTransport* /*dtlsTransport*/, const uint8_t* /*data*/, size_t /*len*/)
{
	MS_DEBUG_DEV("DtlsTransport singleton wants to send data");
}

void FuzzerRtcDtlsDtlsTransport::DtlsTransportListener::OnDtlsTransportApplicationDataReceived(
  RTC::DTLS::DtlsTransport* /*dtlsTransport*/,
  const uint8_t* /*data*/,
  size_t /*len*/,
  int64_t /*receivedAtUs*/)
{
	MS_DEBUG_DEV("DtlsTransport singleton received application data");
}
