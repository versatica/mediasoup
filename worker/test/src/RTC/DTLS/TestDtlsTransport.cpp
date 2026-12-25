#include "common.hpp"
#include "RTC/Consts.hpp"
#include "RTC/DTLS/DtlsTransport.hpp"
#include "RTC/SRTP/SrtpTypes.hpp"
#include "Settings.hpp"
#include "Utils.hpp"
#include "mocks/include/MockShared.hpp"
#include <openssl/bio.h>
#include <openssl/err.h> // ERR_clear_error()
#include <openssl/ssl.h>
#include <uv.h>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <deque>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

SCENARIO("DTLS Transport", "[dtls]")
{
	// Initial value of the clock of the mocked `SharedInterface` (us). It's
	// `static` because the local class below uses it.
	static constexpr int64_t InitialNowUs{ 1000000 };

	// Length of the header of a DTLS 1.2 record, whose last 2 bytes are
	// the length of the record body. It's `static` because the lambdas below use
	// it without capturing it.
	// TODO: DTLS 1.3 encrypted records have a shorter header whose length field
	// may be absent, so `checkSentDatagrams()` must parse them too once DTLS 1.3
	// is negotiated. See https://github.com/versatica/mediasoup/issues/2092.
	static constexpr size_t DtlsRecordHeaderLength{ 13 };

	// PEM files of a certificate that is 2430 bytes long in DER, so the DTLS
	// handshake must split it into several datagrams.
	constexpr const char* LargeCertificateFile{ "test/data/dtls-large-cert.pem" };
	constexpr const char* LargePrivateKeyFile{ "test/data/dtls-large-key.pem" };
	constexpr size_t LargeCertificateLength{ 2430 };

	// PEM files of a certificate that is 50425 bytes long in DER, so its base64
	// encoding is longer than 64 KB.
	constexpr const char* HugeCertificateFile{ "test/data/dtls-huge-cert.pem" };
	constexpr const char* HugePrivateKeyFile{ "test/data/dtls-huge-key.pem" };

	// Label of the timer of `RTC::DTLS::DtlsTransport`.
	constexpr std::string_view DtlsTransportTimerLabel{ "dtls-transport" };

	// A record whose major version is not the one of DTLS, which OpenSSL
	// silently discards in any state.
	// clang-format off
	constexpr auto WrongVersionRecord = std::to_array<uint8_t>(
	{
		// Type 23 (application_data), version 0.0.
		0x17, 0x00, 0x00,
		// Epoch 0, sequence number 0.
		0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
		// Length 4 and body.
		0x00, 0x04,
		0x01, 0x02, 0x03, 0x04
	});
	// clang-format on

	// A DTLS 1.2 application data record in epoch 1 whose body cannot be
	// decrypted, which OpenSSL silently discards once connected.
	// clang-format off
	constexpr auto UndecryptableRecord = std::to_array<uint8_t>(
	{
		// Type 23 (application_data), version DTLS 1.2.
		0x17, 0xFE, 0xFD,
		// Epoch 1, sequence number 100.
		0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x64,
		// Length 32 and body.
		0x00, 0x20,
		0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA,
		0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA,
		0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA,
		0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA, 0xAA
	});
	// clang-format on

	/**
	 * A `RTC::DTLS::DtlsTransport::Listener` that records the notifications of the DTLS
	 * transport and keeps the datagrams it sends until the test delivers them.
	 */
	class TestDtlsTransportListener : public RTC::DTLS::DtlsTransport::Listener
	{
	public:
		// Pure virtual methods inherited from RTC::DTLS::DtlsTransport::Listener.

		void OnDtlsTransportConnecting(RTC::DTLS::DtlsTransport* /*dtlsTransport*/) override
		{
		}

		void OnDtlsTransportConnected(
		  RTC::DTLS::DtlsTransport* dtlsTransport,
		  RTC::SRTP::Types::SrtpCryptoSuite /*srtpCryptoSuite*/,
		  const uint8_t* srtpLocalKey,
		  size_t srtpLocalKeyLen,
		  const uint8_t* srtpRemoteKey,
		  size_t srtpRemoteKeyLen) override
		{
			++this->onConnectedCalls;
			this->srtpLocalKey.assign(srtpLocalKey, srtpLocalKey + srtpLocalKeyLen);
			this->srtpRemoteKey.assign(srtpRemoteKey, srtpRemoteKey + srtpRemoteKeyLen);

			if (!this->applicationDataToSendOnConnected.empty())
			{
				this->sentApplicationDataOnConnected = dtlsTransport->SendApplicationData(
				  this->applicationDataToSendOnConnected.data(),
				  this->applicationDataToSendOnConnected.size());
			}
		}

		void OnDtlsTransportFailed(RTC::DTLS::DtlsTransport* /*dtlsTransport*/) override
		{
			++this->onFailedCalls;
		}

		void OnDtlsTransportClosed(RTC::DTLS::DtlsTransport* /*dtlsTransport*/) override
		{
			++this->onClosedCalls;
		}

		void OnDtlsTransportSendData(
		  RTC::DTLS::DtlsTransport* /*dtlsTransport*/, const uint8_t* data, size_t len) override
		{
			this->sentDatagrams.emplace_back(data, data + len);
			this->pendingDatagrams.emplace_back(data, data + len);
		}

		void OnDtlsTransportApplicationDataReceived(
		  RTC::DTLS::DtlsTransport* /*dtlsTransport*/,
		  const uint8_t* data,
		  size_t len,
		  int64_t /*receivedAtUs*/) override
		{
			this->receivedApplicationData.emplace_back(data, data + len);
		}

	public:
		/**
		 * Removes and returns the oldest datagram not delivered yet, or an empty
		 * one if there is none.
		 */
		std::vector<uint8_t> ConsumeFirstPendingDatagram()
		{
			if (this->pendingDatagrams.empty())
			{
				return {};
			}

			auto datagram = std::move(this->pendingDatagrams.front());

			this->pendingDatagrams.pop_front();

			return datagram;
		}

	public:
		size_t onConnectedCalls{ 0 };
		size_t onFailedCalls{ 0 };
		size_t onClosedCalls{ 0 };
		std::vector<uint8_t> srtpLocalKey;
		std::vector<uint8_t> srtpRemoteKey;
		std::vector<std::vector<uint8_t>> receivedApplicationData;
		/**
		 * Every datagram sent, delivered or not.
		 */
		std::vector<std::vector<uint8_t>> sentDatagrams;
		/**
		 * Datagrams sent and not delivered yet.
		 */
		std::deque<std::vector<uint8_t>> pendingDatagrams;
		/**
		 * Application data that `OnDtlsTransportConnected()` sends, if not empty.
		 */
		std::vector<uint8_t> applicationDataToSendOnConnected;
		/**
		 * Whether `OnDtlsTransportConnected()` could send
		 * `applicationDataToSendOnConnected`.
		 */
		bool sentApplicationDataOnConnected{ false };
	};

	/**
	 * A DTLS transport under test, together with its listener and its mocked
	 * `SharedInterface`.
	 */
	class DtlsTransportUnderTest
	{
	public:
		DtlsTransportUnderTest()
		  : shared(/*getTimeUs*/
		           [this]() -> int64_t
		           {
			           return this->nowUs;
		           }),
		    dtlsTransport(
		      std::make_unique<RTC::DTLS::DtlsTransport>(
		        std::addressof(this->listener), std::addressof(this->shared)))
		{
		}

	public:
		int64_t nowUs{ InitialNowUs };
		TestDtlsTransportListener listener;
		mocks::MockShared shared;
		/**
		 * A test may destroy it while `listener` keeps the datagrams it sent when
		 * closing.
		 */
		std::unique_ptr<RTC::DTLS::DtlsTransport> dtlsTransport;
	};

	// Returns the local SHA-256 fingerprint, which is the remote one too, since
	// both DTLS transports use the same certificate.
	const auto getLocalSha256Fingerprint = []() -> RTC::DTLS::Types::DtlsFingerprint
	{
		const auto& localFingerprints = RTC::DTLS::DtlsTransport::GetLocalFingerprints();
		const auto it                 = std::ranges::find_if(
		  localFingerprints,
		  [](const RTC::DTLS::Types::DtlsFingerprint& fingerprint) -> bool
		  {
			  return fingerprint.algorithm == RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA256;
		  });

		REQUIRE(it != localFingerprints.end());

		return *it;
	};

	// Delivers the datagrams sent by `a` and `z` to each other, back and forth,
	// until neither has anything more to send.
	const auto exchangeDatagrams = [](DtlsTransportUnderTest& a, DtlsTransportUnderTest& z) -> void
	{
		bool deliveredDatagram{ false };

		do
		{
			deliveredDatagram = false;

			const auto datagramFromA = a.listener.ConsumeFirstPendingDatagram();

			if (!datagramFromA.empty())
			{
				deliveredDatagram = true;

				z.dtlsTransport->ProcessDtlsData(
				  datagramFromA.data(), datagramFromA.size(), z.shared.GetTimeUs());
			}

			const auto datagramFromZ = z.listener.ConsumeFirstPendingDatagram();

			if (!datagramFromZ.empty())
			{
				deliveredDatagram = true;

				a.dtlsTransport->ProcessDtlsData(
				  datagramFromZ.data(), datagramFromZ.size(), a.shared.GetTimeUs());
			}
		} while (deliveredDatagram);
	};

	// Delivers every pending datagram sent by `from` to `to`, without delivering
	// back what `to` sends in response.
	const auto deliverPendingDatagrams =
	  [](DtlsTransportUnderTest& from, DtlsTransportUnderTest& to) -> void
	{
		while (!from.listener.pendingDatagrams.empty())
		{
			const auto datagram = from.listener.ConsumeFirstPendingDatagram();

			to.dtlsTransport->ProcessDtlsData(datagram.data(), datagram.size(), to.shared.GetTimeUs());
		}
	};

	// Sets `fingerprint` as the remote fingerprint of `client` and `server` and
	// runs both, so the client sends its ClientHello.
	const auto startHandshake = [](
	                              DtlsTransportUnderTest& client,
	                              DtlsTransportUnderTest& server,
	                              const RTC::DTLS::Types::DtlsFingerprint& fingerprint) -> void
	{
		client.dtlsTransport->SetRemoteFingerprint(fingerprint);
		server.dtlsTransport->SetRemoteFingerprint(fingerprint);

		server.dtlsTransport->Run(RTC::DTLS::Types::DtlsRole::SERVER);
		client.dtlsTransport->Run(RTC::DTLS::Types::DtlsRole::CLIENT);
	};

	// Starts the DTLS handshake between `client` and `server` and exchanges their
	// datagrams until it ends.
	const auto runHandshake = [&startHandshake, &exchangeDatagrams](
	                            DtlsTransportUnderTest& client,
	                            DtlsTransportUnderTest& server,
	                            const RTC::DTLS::Types::DtlsFingerprint& fingerprint) -> void
	{
		startHandshake(client, server, fingerprint);
		exchangeDatagrams(client, server);
	};

	// Checks that `client` and `server` got connected with DTLS 1.2 and matching
	// SRTP keys.
	const auto checkConnected =
	  [](const DtlsTransportUnderTest& client, const DtlsTransportUnderTest& server) -> void
	{
		REQUIRE(client.dtlsTransport->GetState() == RTC::DTLS::Types::DtlsState::CONNECTED);
		REQUIRE(server.dtlsTransport->GetState() == RTC::DTLS::Types::DtlsState::CONNECTED);
		REQUIRE(
		  client.dtlsTransport->GetNegotiatedDtlsVersion() == RTC::DTLS::Types::DtlsVersion::DTLS_1_2);
		REQUIRE(
		  server.dtlsTransport->GetNegotiatedDtlsVersion() == RTC::DTLS::Types::DtlsVersion::DTLS_1_2);
		REQUIRE(client.listener.onConnectedCalls == 1);
		REQUIRE(server.listener.onConnectedCalls == 1);
		REQUIRE(client.listener.srtpLocalKey == server.listener.srtpRemoteKey);
		REQUIRE(client.listener.srtpRemoteKey == server.listener.srtpLocalKey);
	};

	// Runs the DTLS handshake between `client` and `server` and checks that both
	// get connected.
	const auto connectDtlsTransports = [&getLocalSha256Fingerprint, &runHandshake, &checkConnected](
	                                     DtlsTransportUnderTest& client,
	                                     DtlsTransportUnderTest& server) -> void
	{
		runHandshake(client, server, getLocalSha256Fingerprint());
		checkConnected(client, server);
	};

	// Checks that every datagram sent through `listener` fits in the DTLS MTU and
	// is made of whole DTLS records.
	const auto checkSentDatagrams = [](const TestDtlsTransportListener& listener) -> void
	{
		for (const auto& datagram : listener.sentDatagrams)
		{
			// A datagram larger than the MTU would be fragmented at IP level, which
			// the network may drop. Datagrams are delivered here in memory, with no
			// IP layer, so this check is what proves that it never happens.
			REQUIRE(datagram.size() <= RTC::Consts::OutgoingDtlsPacketMaxSize);

			size_t recordOffset{ 0 };

			// A record never spans two datagrams, so the last record must end
			// exactly where the datagram does.
			while (recordOffset < datagram.size())
			{
				REQUIRE(datagram.size() - recordOffset >= DtlsRecordHeaderLength);

				const size_t recordBodyLength =
				  Utils::Byte::Get2Bytes(datagram.data(), recordOffset + DtlsRecordHeaderLength - 2);

				recordOffset += DtlsRecordHeaderLength + recordBodyLength;
			}

			REQUIRE(recordOffset == datagram.size());
		}
	};

	// Returns the total length of the datagrams sent through `listener`.
	const auto getSentLength = [](const TestDtlsTransportListener& listener) -> size_t
	{
		size_t sentLength{ 0 };

		for (const auto& datagram : listener.sentDatagrams)
		{
			sentLength += datagram.size();
		}

		return sentLength;
	};

	SECTION("handshake with the generated certificate succeeds")
	{
		DtlsTransportUnderTest client;
		DtlsTransportUnderTest server;

		connectDtlsTransports(client, server);
		checkSentDatagrams(client.listener);
		checkSentDatagrams(server.listener);
	}

	SECTION("negotiated parameters and remote certificate are only available once connected")
	{
		DtlsTransportUnderTest client;
		DtlsTransportUnderTest server;

		const auto& localCertificate = client.dtlsTransport->GetLocalCertificate();

		REQUIRE(
		  localCertificate.fingerprint.algorithm == RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA256);
		REQUIRE(localCertificate.fingerprint.value == getLocalSha256Fingerprint().value);
		REQUIRE(!localCertificate.base64.empty());
		REQUIRE(localCertificate.pem.starts_with("-----BEGIN CERTIFICATE-----"));
		REQUIRE(!client.dtlsTransport->GetNegotiatedCipher().has_value());
		REQUIRE(!client.dtlsTransport->GetNegotiatedGroup().has_value());
		REQUIRE(!client.dtlsTransport->GetRemoteCertificate().has_value());
		REQUIRE(!server.dtlsTransport->GetNegotiatedCipher().has_value());
		REQUIRE(!server.dtlsTransport->GetNegotiatedGroup().has_value());
		REQUIRE(!server.dtlsTransport->GetRemoteCertificate().has_value());

		connectDtlsTransports(client, server);

		REQUIRE(client.dtlsTransport->GetNegotiatedCipher().has_value());
		REQUIRE(client.dtlsTransport->GetNegotiatedGroup().has_value());
		REQUIRE(
		  client.dtlsTransport->GetNegotiatedCipher() == server.dtlsTransport->GetNegotiatedCipher());
		REQUIRE(client.dtlsTransport->GetNegotiatedGroup() == server.dtlsTransport->GetNegotiatedGroup());

		// Both DTLS transports use the same certificate, so the remote certificate
		// of each one is the local one.
		for (const auto* dtlsTransport : { client.dtlsTransport.get(), server.dtlsTransport.get() })
		{
			const auto& remoteCertificate = dtlsTransport->GetRemoteCertificate();

			REQUIRE(remoteCertificate.has_value());

			// NOLINTNEXTLINE(bugprone-unchecked-optional-access)
			const auto& remoteCertificateValue = remoteCertificate.value();

			REQUIRE(
			  remoteCertificateValue.fingerprint.algorithm ==
			  RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA256);
			REQUIRE(remoteCertificateValue.fingerprint.value == localCertificate.fingerprint.value);
			REQUIRE(remoteCertificateValue.base64 == localCertificate.base64);
			REQUIRE(remoteCertificateValue.pem == localCertificate.pem);
		}
	}

	SECTION("handshake whose remote fingerprint is set once it is done succeeds")
	{
		DtlsTransportUnderTest client;
		DtlsTransportUnderTest server;

		const auto fingerprint = getLocalSha256Fingerprint();

		client.dtlsTransport->SetRemoteFingerprint(fingerprint);

		server.dtlsTransport->Run(RTC::DTLS::Types::DtlsRole::SERVER);
		client.dtlsTransport->Run(RTC::DTLS::Types::DtlsRole::CLIENT);

		exchangeDatagrams(client, server);

		// The server cannot validate the remote certificate yet.
		REQUIRE(server.dtlsTransport->GetState() == RTC::DTLS::Types::DtlsState::CONNECTING);
		REQUIRE(server.listener.onConnectedCalls == 0);
		REQUIRE(!server.dtlsTransport->GetRemoteCertificate().has_value());

		REQUIRE(server.dtlsTransport->SetRemoteFingerprint(fingerprint));

		checkConnected(client, server);

		const auto& remoteCertificate = server.dtlsTransport->GetRemoteCertificate();

		REQUIRE(remoteCertificate.has_value());

		// NOLINTNEXTLINE(bugprone-unchecked-optional-access)
		const auto& remoteCertificateValue = remoteCertificate.value();

		REQUIRE(remoteCertificateValue.pem == server.dtlsTransport->GetLocalCertificate().pem);
	}

	SECTION("handshake with a certificate that does not fit in a datagram succeeds")
	{
		const std::string previousCertificateFile = Settings::configuration.dtlsCertificateFile;
		const std::string previousPrivateKeyFile  = Settings::configuration.dtlsPrivateKeyFile;

		Settings::configuration.dtlsCertificateFile = LargeCertificateFile;
		Settings::configuration.dtlsPrivateKeyFile  = LargePrivateKeyFile;

		RTC::DTLS::DtlsTransport::ClassDestroy();
		RTC::DTLS::DtlsTransport::ClassInit();

		DtlsTransportUnderTest client;
		DtlsTransportUnderTest server;

		connectDtlsTransports(client, server);
		checkSentDatagrams(client.listener);
		checkSentDatagrams(server.listener);

		// Both send the certificate, which does not fit in a datagram. Since no
		// datagram exceeds the MTU and all of them are made of whole records, it
		// was fragmented at DTLS level into several datagrams.
		REQUIRE(getSentLength(client.listener) > LargeCertificateLength);
		REQUIRE(getSentLength(server.listener) > LargeCertificateLength);

		Settings::configuration.dtlsCertificateFile = previousCertificateFile;
		Settings::configuration.dtlsPrivateKeyFile  = previousPrivateKeyFile;

		RTC::DTLS::DtlsTransport::ClassDestroy();
		RTC::DTLS::DtlsTransport::ClassInit();
	}

	SECTION("handshake with a certificate whose base64 encoding is longer than 64 KB succeeds")
	{
		// Length of the base64 encoding of the 50425 bytes of the certificate.
		constexpr size_t HugeCertificateBase64Length{ 67236 };

		const std::string previousCertificateFile = Settings::configuration.dtlsCertificateFile;
		const std::string previousPrivateKeyFile  = Settings::configuration.dtlsPrivateKeyFile;

		Settings::configuration.dtlsCertificateFile = HugeCertificateFile;
		Settings::configuration.dtlsPrivateKeyFile  = HugePrivateKeyFile;

		RTC::DTLS::DtlsTransport::ClassDestroy();
		RTC::DTLS::DtlsTransport::ClassInit();

		DtlsTransportUnderTest client;
		DtlsTransportUnderTest server;

		const auto& localCertificate = client.dtlsTransport->GetLocalCertificate();

		REQUIRE(localCertificate.base64.size() == HugeCertificateBase64Length);

		connectDtlsTransports(client, server);

		// Both DTLS transports use the same certificate, so the remote certificate
		// of each one is the local one.
		for (const auto* dtlsTransport : { client.dtlsTransport.get(), server.dtlsTransport.get() })
		{
			const auto& remoteCertificate = dtlsTransport->GetRemoteCertificate();

			REQUIRE(remoteCertificate.has_value());

			// NOLINTNEXTLINE(bugprone-unchecked-optional-access)
			const auto& remoteCertificateValue = remoteCertificate.value();

			REQUIRE(remoteCertificateValue.base64 == localCertificate.base64);
			REQUIRE(remoteCertificateValue.pem == localCertificate.pem);
		}

		Settings::configuration.dtlsCertificateFile = previousCertificateFile;
		Settings::configuration.dtlsPrivateKeyFile  = previousPrivateKeyFile;

		RTC::DTLS::DtlsTransport::ClassDestroy();
		RTC::DTLS::DtlsTransport::ClassInit();
	}

	SECTION("a ClientHello that does not fit in a datagram is reassembled")
	{
		DtlsTransportUnderTest server;

		// A client made directly with OpenSSL, since the ClientHello of a
		// `RTC::DTLS::DtlsTransport` always fits in a datagram. Its ClientHello carries an
		// ALPN list so long that it does not, as happens with the post-quantum key
		// share that browsers may send.
		const std::unique_ptr<SSL_CTX, decltype(&SSL_CTX_free)> clientSslCtx(
		  SSL_CTX_new(DTLS_client_method()), SSL_CTX_free);

		REQUIRE(clientSslCtx);

		const std::unique_ptr<SSL, decltype(&SSL_free)> clientSsl(SSL_new(clientSslCtx.get()), SSL_free);

		REQUIRE(clientSsl);

		// Owned by `clientSsl` once given to `SSL_set_bio()`.
		BIO* const clientBioFromNetwork = BIO_new(BIO_s_dgram_mem());
		BIO* const clientBioToNetwork   = BIO_new(BIO_s_dgram_mem());

		std::vector<uint8_t> alpnProtocols;
		std::vector<uint8_t> readBuffer(65536);
		std::vector<std::vector<uint8_t>> clientHelloDatagrams;

		REQUIRE(clientBioFromNetwork != nullptr);
		REQUIRE(clientBioToNetwork != nullptr);

		SSL_set_bio(clientSsl.get(), clientBioFromNetwork, clientBioToNetwork);
		SSL_set_options(clientSsl.get(), SSL_OP_NO_QUERY_MTU);
		SSL_set_mtu(clientSsl.get(), static_cast<long>(RTC::Consts::OutgoingDtlsPacketMaxSize));
		DTLS_set_link_mtu(clientSsl.get(), static_cast<long>(RTC::Consts::OutgoingDtlsPacketMaxSize));
		SSL_set_connect_state(clientSsl.get());

		// 20 protocol names of 100 bytes, each one preceded by its length.
		for (size_t i{ 0 }; i < 20; ++i)
		{
			alpnProtocols.push_back(100);
			alpnProtocols.insert(alpnProtocols.end(), 100, 'a');
		}

		// NOTE: `SSL_set_alpn_protos()` returns 0 on success.
		REQUIRE(
		  SSL_set_alpn_protos(
		    clientSsl.get(), alpnProtocols.data(), static_cast<unsigned int>(alpnProtocols.size())) == 0);

		server.dtlsTransport->Run(RTC::DTLS::Types::DtlsRole::SERVER);

		// `SSL_get_error()` reads the error queue of the thread, so it must be
		// empty before the operation whose result it checks.
		ERR_clear_error();

		REQUIRE(SSL_do_handshake(clientSsl.get()) == -1);
		REQUIRE(SSL_get_error(clientSsl.get(), -1) == SSL_ERROR_WANT_READ);

		// Each `BIO_read()` returns a datagram.
		while (true)
		{
			const int readLength =
			  BIO_read(clientBioToNetwork, readBuffer.data(), static_cast<int>(readBuffer.size()));

			if (readLength <= 0)
			{
				break;
			}

			clientHelloDatagrams.emplace_back(readBuffer.data(), readBuffer.data() + readLength);
		}

		REQUIRE(clientHelloDatagrams.size() >= 2);

		for (const auto& clientHelloDatagram : clientHelloDatagrams)
		{
			REQUIRE(clientHelloDatagram.size() <= RTC::Consts::OutgoingDtlsPacketMaxSize);

			server.dtlsTransport->ProcessDtlsData(
			  clientHelloDatagram.data(), clientHelloDatagram.size(), server.shared.GetTimeUs());
		}

		// The server reassembled the ClientHello and answered with its flight.
		REQUIRE(server.dtlsTransport->GetState() == RTC::DTLS::Types::DtlsState::CONNECTING);
		REQUIRE(server.listener.onFailedCalls == 0);
		REQUIRE(!server.listener.sentDatagrams.empty());

		checkSentDatagrams(server.listener);

		// The client accepts the flight of the server, negotiated with DTLS 1.2,
		// sends its own and waits for the server to end the handshake.
		for (const auto& serverDatagram : server.listener.sentDatagrams)
		{
			REQUIRE(
			  BIO_write(
			    clientBioFromNetwork, serverDatagram.data(), static_cast<int>(serverDatagram.size())) ==
			  static_cast<int>(serverDatagram.size()));
		}

		ERR_clear_error();

		REQUIRE(SSL_do_handshake(clientSsl.get()) == -1);
		REQUIRE(SSL_get_error(clientSsl.get(), -1) == SSL_ERROR_WANT_READ);
		REQUIRE(SSL_version(clientSsl.get()) == DTLS1_2_VERSION);
	}

	SECTION("handshake succeeds when a datagram is lost and the client retransmits")
	{
		DtlsTransportUnderTest client;
		DtlsTransportUnderTest server;

		startHandshake(client, server, getLocalSha256Fingerprint());

		// Deliver the ClientHello and lose the first datagram of the response of
		// the server.
		deliverPendingDatagrams(client, server);

		REQUIRE(!server.listener.ConsumeFirstPendingDatagram().empty());

		exchangeDatagrams(client, server);

		REQUIRE(client.dtlsTransport->GetState() == RTC::DTLS::Types::DtlsState::CONNECTING);
		REQUIRE(server.dtlsTransport->GetState() == RTC::DTLS::Types::DtlsState::CONNECTING);

		auto* const clientTimer = client.shared.GetTimer(DtlsTransportTimerLabel);

		REQUIRE(clientTimer != nullptr);

		// NOTE: `DTLSv1_handle_timeout()` only retransmits if the DTLS timer of
		// OpenSSL has expired, and OpenSSL checks it against the real clock of the
		// system, not against the one of the mocked `SharedInterface`, with no way
		// to replace it. So the test must really wait for its first timeout, which
		// `onSslDtlsTimer()` in `DtlsTransport.cpp` sets to 100 ms, before firing
		// the timer of the client.
		uv_sleep(100);

		client.nowUs = clientTimer->GetExpiresAtMs() * 1000;

		REQUIRE(clientTimer->EvaluateHasExpired());

		// The client retransmitted the ClientHello, so the server retransmits its
		// response.
		exchangeDatagrams(client, server);
		checkConnected(client, server);
		checkSentDatagrams(client.listener);
		checkSentDatagrams(server.listener);
	}

	SECTION("the DTLS timer is set again if it fires before the DTLS timeout of OpenSSL expires")
	{
		DtlsTransportUnderTest client;
		DtlsTransportUnderTest server;

		startHandshake(client, server, getLocalSha256Fingerprint());

		// Lose the ClientHello.
		REQUIRE(!client.listener.ConsumeFirstPendingDatagram().empty());

		auto* const clientTimer = client.shared.GetTimer(DtlsTransportTimerLabel);

		REQUIRE(clientTimer != nullptr);

		// Fire the timer of the client right away, so the DTLS timeout of OpenSSL,
		// which is checked against the real clock of the system, has not expired
		// yet.
		client.nowUs = clientTimer->GetExpiresAtMs() * 1000;

		REQUIRE(clientTimer->EvaluateHasExpired());
		REQUIRE(clientTimer->IsActive());
		REQUIRE(client.listener.pendingDatagrams.empty());

		// Wait for the first DTLS timeout of OpenSSL, 100 ms, and fire the timer
		// again.
		uv_sleep(100);

		client.nowUs = clientTimer->GetExpiresAtMs() * 1000;

		REQUIRE(clientTimer->EvaluateHasExpired());

		// The client retransmitted the ClientHello.
		REQUIRE(client.listener.pendingDatagrams.size() == 1);

		exchangeDatagrams(client, server);
		checkConnected(client, server);
	}

	SECTION("application data is delivered in both directions")
	{
		DtlsTransportUnderTest client;
		DtlsTransportUnderTest server;

		const std::vector<uint8_t> clientData{ 0x01, 0x02, 0x03, 0x04 };
		const std::vector<uint8_t> serverData{ 0x05, 0x06, 0x07 };

		connectDtlsTransports(client, server);

		REQUIRE(client.dtlsTransport->SendApplicationData(clientData.data(), clientData.size()) == true);
		REQUIRE(server.dtlsTransport->SendApplicationData(serverData.data(), serverData.size()) == true);

		exchangeDatagrams(client, server);

		REQUIRE(
		  server.listener.receivedApplicationData == std::vector<std::vector<uint8_t>>{ clientData });
		REQUIRE(
		  client.listener.receivedApplicationData == std::vector<std::vector<uint8_t>>{ serverData });

		checkSentDatagrams(client.listener);
		checkSentDatagrams(server.listener);
	}

	SECTION("several application data records in the same datagram are all delivered")
	{
		DtlsTransportUnderTest client;
		DtlsTransportUnderTest server;

		const std::vector<uint8_t> clientData1{ 0x01, 0x02, 0x03, 0x04 };
		const std::vector<uint8_t> clientData2{ 0x05, 0x06, 0x07 };

		connectDtlsTransports(client, server);

		REQUIRE(client.dtlsTransport->SendApplicationData(clientData1.data(), clientData1.size()) == true);
		REQUIRE(client.dtlsTransport->SendApplicationData(clientData2.data(), clientData2.size()) == true);
		REQUIRE(client.listener.pendingDatagrams.size() == 2);

		// Put both records in the same datagram, as a peer may do.
		const auto secondDatagram = std::move(client.listener.pendingDatagrams.back());

		client.listener.pendingDatagrams.pop_back();

		auto& firstDatagram = client.listener.pendingDatagrams.back();

		firstDatagram.insert(firstDatagram.end(), secondDatagram.begin(), secondDatagram.end());

		deliverPendingDatagrams(client, server);

		REQUIRE(
		  server.listener.receivedApplicationData ==
		  std::vector<std::vector<uint8_t>>{ clientData1, clientData2 });
	}

	SECTION("application data and a close alert in the same datagram are both processed")
	{
		DtlsTransportUnderTest client;
		DtlsTransportUnderTest server;

		const std::vector<uint8_t> clientData{ 0x01, 0x02, 0x03, 0x04 };

		connectDtlsTransports(client, server);

		REQUIRE(client.dtlsTransport->SendApplicationData(clientData.data(), clientData.size()) == true);

		// Destroying it sends a close alert to the peer.
		client.dtlsTransport.reset();

		REQUIRE(client.listener.pendingDatagrams.size() == 2);

		// Put the application data and the close alert in the same datagram, as a
		// peer may do.
		const auto closeAlertDatagram = std::move(client.listener.pendingDatagrams.back());

		client.listener.pendingDatagrams.pop_back();

		auto& applicationDataDatagram = client.listener.pendingDatagrams.back();

		applicationDataDatagram.insert(
		  applicationDataDatagram.end(), closeAlertDatagram.begin(), closeAlertDatagram.end());

		REQUIRE(
		  server.dtlsTransport->ProcessDtlsData(
		    applicationDataDatagram.data(), applicationDataDatagram.size(), server.shared.GetTimeUs()) ==
		  true);
		REQUIRE(
		  server.listener.receivedApplicationData == std::vector<std::vector<uint8_t>>{ clientData });
		REQUIRE(server.dtlsTransport->GetState() == RTC::DTLS::Types::DtlsState::CLOSED);
		REQUIRE(server.listener.onClosedCalls == 1);
		REQUIRE(server.listener.onFailedCalls == 0);
	}

	SECTION("application data that does not fit in a DTLS record closes the DTLS session")
	{
		DtlsTransportUnderTest client;
		DtlsTransportUnderTest server;

		const std::vector<uint8_t> clientData(SSL3_RT_MAX_PLAIN_LENGTH + 1, 0x01);

		connectDtlsTransports(client, server);

		REQUIRE(client.dtlsTransport->SendApplicationData(clientData.data(), clientData.size()) == false);
		REQUIRE(client.dtlsTransport->GetState() == RTC::DTLS::Types::DtlsState::CLOSED);
		REQUIRE(client.listener.onClosedCalls == 1);
		REQUIRE(client.listener.onFailedCalls == 0);

		// The client sent an alert to the server.
		deliverPendingDatagrams(client, server);

		REQUIRE(server.listener.receivedApplicationData.empty());
		REQUIRE(server.dtlsTransport->GetState() == RTC::DTLS::Types::DtlsState::CLOSED);
		REQUIRE(server.listener.onClosedCalls == 1);
		REQUIRE(server.listener.onFailedCalls == 0);
	}

	SECTION("destroying a connected DTLS transport closes the peer")
	{
		DtlsTransportUnderTest client;
		DtlsTransportUnderTest server;

		connectDtlsTransports(client, server);

		// Destroying it sends a close alert to the peer.
		client.dtlsTransport.reset();

		deliverPendingDatagrams(client, server);

		REQUIRE(server.dtlsTransport->GetState() == RTC::DTLS::Types::DtlsState::CLOSED);
		REQUIRE(server.listener.onClosedCalls == 1);
		REQUIRE(server.listener.onFailedCalls == 0);
	}

	SECTION("handshake with a wrong remote fingerprint fails")
	{
		DtlsTransportUnderTest client;
		DtlsTransportUnderTest server;

		const RTC::DTLS::Types::DtlsFingerprint wrongFingerprint{
			.algorithm = RTC::DTLS::Types::DtlsFingerprintAlgorithm::SHA256,
			.value =
			  "00:00:00:00:00:00:00:00:00:00:00:00:00:00:00:00:00:00:00:00:00:00:00:00:00:00:00:00:00:00:00:00"
		};

		runHandshake(client, server, wrongFingerprint);

		REQUIRE(client.dtlsTransport->GetState() == RTC::DTLS::Types::DtlsState::FAILED);
		REQUIRE(server.dtlsTransport->GetState() == RTC::DTLS::Types::DtlsState::FAILED);
		REQUIRE(client.listener.onFailedCalls == 1);
		REQUIRE(server.listener.onFailedCalls == 1);
		REQUIRE(client.listener.onConnectedCalls == 0);
		REQUIRE(server.listener.onConnectedCalls == 0);
		REQUIRE(!client.dtlsTransport->GetRemoteCertificate().has_value());
		REQUIRE(!server.dtlsTransport->GetRemoteCertificate().has_value());
	}

	SECTION("handshake fails if a close alert comes in the same datagram as the last handshake message")
	{
		DtlsTransportUnderTest client;
		DtlsTransportUnderTest server;

		startHandshake(client, server, getLocalSha256Fingerprint());

		// Exchange datagrams until the server gets connected, without delivering
		// its last flight to the client.
		deliverPendingDatagrams(client, server);

		while (server.dtlsTransport->GetState() != RTC::DTLS::Types::DtlsState::CONNECTED)
		{
			deliverPendingDatagrams(server, client);

			REQUIRE(!client.listener.pendingDatagrams.empty());

			deliverPendingDatagrams(client, server);
		}

		// Destroying the server sends a close alert, which is glued to the last
		// datagram of its last flight, as a peer that breaks the session right when
		// the handshake completes would do.
		server.dtlsTransport.reset();

		REQUIRE(server.listener.pendingDatagrams.size() >= 2);

		const auto closeAlertDatagram = std::move(server.listener.pendingDatagrams.back());

		server.listener.pendingDatagrams.pop_back();

		auto& lastDatagram = server.listener.pendingDatagrams.back();

		lastDatagram.insert(lastDatagram.end(), closeAlertDatagram.begin(), closeAlertDatagram.end());

		deliverPendingDatagrams(server, client);

		// The client completed the handshake and received the close alert in the
		// same read, so it never got connected.
		REQUIRE(client.dtlsTransport->GetState() == RTC::DTLS::Types::DtlsState::FAILED);
		REQUIRE(client.listener.onConnectedCalls == 0);
		REQUIRE(client.listener.onFailedCalls == 1);
		REQUIRE(client.listener.onClosedCalls == 0);
	}

	SECTION("garbage received while connecting is ignored")
	{
		DtlsTransportUnderTest client;
		DtlsTransportUnderTest server;

		startHandshake(client, server, getLocalSha256Fingerprint());

		REQUIRE(
		  server.dtlsTransport->ProcessDtlsData(
		    WrongVersionRecord.data(), WrongVersionRecord.size(), server.shared.GetTimeUs()) == false);
		REQUIRE(
		  client.dtlsTransport->ProcessDtlsData(
		    WrongVersionRecord.data(), WrongVersionRecord.size(), client.shared.GetTimeUs()) == false);
		REQUIRE(client.dtlsTransport->GetState() == RTC::DTLS::Types::DtlsState::CONNECTING);
		REQUIRE(server.dtlsTransport->GetState() == RTC::DTLS::Types::DtlsState::CONNECTING);
		REQUIRE(client.listener.onFailedCalls == 0);
		REQUIRE(server.listener.onFailedCalls == 0);

		exchangeDatagrams(client, server);
		checkConnected(client, server);
	}

	SECTION("garbage received while connected is ignored")
	{
		DtlsTransportUnderTest client;
		DtlsTransportUnderTest server;

		const std::vector<uint8_t> clientData{ 0x01, 0x02, 0x03, 0x04 };

		connectDtlsTransports(client, server);

		REQUIRE(
		  server.dtlsTransport->ProcessDtlsData(
		    WrongVersionRecord.data(), WrongVersionRecord.size(), server.shared.GetTimeUs()) == false);
		REQUIRE(
		  server.dtlsTransport->ProcessDtlsData(
		    UndecryptableRecord.data(), UndecryptableRecord.size(), server.shared.GetTimeUs()) == false);
		REQUIRE(server.dtlsTransport->GetState() == RTC::DTLS::Types::DtlsState::CONNECTED);
		REQUIRE(server.listener.onFailedCalls == 0);
		REQUIRE(server.listener.onClosedCalls == 0);
		REQUIRE(server.listener.receivedApplicationData.empty());

		// The session still works.
		REQUIRE(client.dtlsTransport->SendApplicationData(clientData.data(), clientData.size()) == true);

		exchangeDatagrams(client, server);

		REQUIRE(
		  server.listener.receivedApplicationData == std::vector<std::vector<uint8_t>>{ clientData });
	}

	SECTION("application data sent while being notified of the connection is delivered")
	{
		DtlsTransportUnderTest client;
		DtlsTransportUnderTest server;

		const std::vector<uint8_t> clientData{ 0x01, 0x02, 0x03, 0x04 };
		const std::vector<uint8_t> serverData{ 0x05, 0x06, 0x07 };

		client.listener.applicationDataToSendOnConnected = clientData;
		server.listener.applicationDataToSendOnConnected = serverData;

		connectDtlsTransports(client, server);

		REQUIRE(client.listener.sentApplicationDataOnConnected == true);
		REQUIRE(server.listener.sentApplicationDataOnConnected == true);
		REQUIRE(
		  server.listener.receivedApplicationData == std::vector<std::vector<uint8_t>>{ clientData });
		REQUIRE(
		  client.listener.receivedApplicationData == std::vector<std::vector<uint8_t>>{ serverData });

		checkSentDatagrams(client.listener);
		checkSentDatagrams(server.listener);
	}

	SECTION("running a connected DTLS transport with another role closes the peer")
	{
		DtlsTransportUnderTest client;
		DtlsTransportUnderTest server;

		connectDtlsTransports(client, server);

		REQUIRE(client.dtlsTransport->GetRemoteCertificate().has_value());

		// Changing its role resets it, which sends a close alert to the peer and
		// nothing else, since as server it waits for a ClientHello.
		client.dtlsTransport->Run(RTC::DTLS::Types::DtlsRole::SERVER);

		REQUIRE(client.dtlsTransport->GetState() == RTC::DTLS::Types::DtlsState::CONNECTING);
		REQUIRE(client.listener.pendingDatagrams.size() == 1);
		REQUIRE(!client.dtlsTransport->GetRemoteCertificate().has_value());

		deliverPendingDatagrams(client, server);

		REQUIRE(server.dtlsTransport->GetState() == RTC::DTLS::Types::DtlsState::CLOSED);
		REQUIRE(server.listener.onClosedCalls == 1);
		REQUIRE(server.listener.onFailedCalls == 0);
	}
}
