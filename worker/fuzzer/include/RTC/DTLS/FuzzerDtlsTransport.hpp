#ifndef MS_FUZZER_RTC_DTLS_DTLS_TRANSPORT_HPP
#define MS_FUZZER_RTC_DTLS_DTLS_TRANSPORT_HPP

#include "common.hpp"
#include "RTC/DTLS/DtlsTransport.hpp"

namespace FuzzerRtcDtlsDtlsTransport
{
	class DtlsTransportListener : public RTC::DTLS::DtlsTransport::Listener
	{
	public:
		// Pure virtual methods inherited from RTC::DTLS::DtlsTransport::Listener.

		void OnDtlsTransportConnecting(RTC::DTLS::DtlsTransport* dtlsTransport) override;

		void OnDtlsTransportConnected(
		  RTC::DTLS::DtlsTransport* dtlsTransport,
		  RTC::SRTP::Types::SrtpCryptoSuite srtpCryptoSuite,
		  const uint8_t* srtpLocalKey,
		  size_t srtpLocalKeyLen,
		  const uint8_t* srtpRemoteKey,
		  size_t srtpRemoteKeyLen) override;

		void OnDtlsTransportFailed(RTC::DTLS::DtlsTransport* dtlsTransport) override;

		void OnDtlsTransportClosed(RTC::DTLS::DtlsTransport* dtlsTransport) override;

		void OnDtlsTransportSendData(
		  RTC::DTLS::DtlsTransport* dtlsTransport, const uint8_t* data, size_t len) override;

		void OnDtlsTransportApplicationDataReceived(
		  RTC::DTLS::DtlsTransport* dtlsTransport,
		  const uint8_t* data,
		  size_t len,
		  int64_t receivedAtUs) override;
	};

	void Fuzz(const uint8_t* data, size_t len);
} // namespace FuzzerRtcDtlsDtlsTransport

#endif
