#ifndef MS_RTC_DTLS_DTLS_TRANSPORT_HPP
#define MS_RTC_DTLS_DTLS_TRANSPORT_HPP

#include "common.hpp"
#include "handles/TimerHandleInterface.hpp"
#include "RTC/DTLS/DtlsTypes.hpp"
#include "RTC/SRTP/SrtpTypes.hpp"
#include "SharedInterface.hpp"
#include <openssl/bio.h>
#include <openssl/evp.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <string>
#include <string_view>
#include <vector>

namespace RTC
{
	namespace DTLS
	{
		class DtlsTransport : public TimerHandleInterface::Listener
		{
		private:
			struct SrtpCryptoSuiteMapEntry
			{
				RTC::SRTP::Types::SrtpCryptoSuite cryptoSuite;
				const char* name;
			};

		public:
			class Listener
			{
			public:
				virtual ~Listener() = default;

			public:
				/**
				 * DTLS is in the process of negotiating a secure connection. Incoming
				 * media can flow through.
				 *
				 * @remarks
				 * - The caller MUST NOT call any method during this callback.
				 */
				virtual void OnDtlsTransportConnecting(RTC::DTLS::DtlsTransport* dtlsTransport) = 0;

				/**
				 * DTLS has completed negotiation of a secure connection (including
				 * DTLS-SRTP and remote fingerprint verification). Outgoing media can now
				 * flow through.
				 *
				 * @remarks
				 * - The listener may call `SendApplicationData()` during this callback.
				 *   If sending fails, the DTLS transport may get closed (and
				 *   `OnDtlsTransportClosed()` called) before this callback returns.
				 */
				virtual void OnDtlsTransportConnected(
				  RTC::DTLS::DtlsTransport* dtlsTransport,
				  RTC::SRTP::Types::SrtpCryptoSuite srtpCryptoSuite,
				  const uint8_t* srtpLocalKey,
				  size_t srtpLocalKeyLen,
				  const uint8_t* srtpRemoteKey,
				  size_t srtpRemoteKeyLen) = 0;

				/**
				 * The DTLS connection has been closed as the result of an error (such as
				 * a DTLS alert or a failure to validate the remote fingerprint).
				 */
				virtual void OnDtlsTransportFailed(RTC::DTLS::DtlsTransport* dtlsTransport) = 0;

				/**
				 * The DTLS connection has been closed due to receipt of a close_notify
				 * alert.
				 */
				virtual void OnDtlsTransportClosed(RTC::DTLS::DtlsTransport* dtlsTransport) = 0;

				/**
				 * Need to send DTLS data to the peer.
				 *
				 * @remarks
				 * - The listener must not call any method of the DTLS transport during
				 *   this callback.
				 */
				virtual void OnDtlsTransportSendData(
				  RTC::DTLS::DtlsTransport* dtlsTransport, const uint8_t* data, size_t len) = 0;

				/**
				 * DTLS application data received.
				 */
				virtual void OnDtlsTransportApplicationDataReceived(
				  RTC::DTLS::DtlsTransport* dtlsTransport,
				  const uint8_t* data,
				  size_t len,
				  int64_t receivedAtUs) = 0;
			};

		public:
			static void ClassInit();

			static void ClassDestroy();

			static bool IsDtls(const uint8_t* data, size_t len)
			{
				return (
				  // Minimum DTLS record length is 13 bytes.
				  (len >= 13) &&
				  // @see RFC 7983.
				  (data[0] > 19 && data[0] < 64));
			}

			static const std::vector<Types::DtlsFingerprint>& GetLocalFingerprints()
			{
				return DtlsTransport::localFingerprints;
			}

		private:
			static void GenerateCertificateAndPrivateKey();

			static void ReadCertificateAndPrivateKeyFromFiles();

			static void CreateSslCtx();

			static void GenerateFingerprints();

			/**
			 * @returns The fingerprint of the given certificate in hexadecimal format
			 *   in uppercase with colons, or `std::nullopt` if it cannot be computed.
			 */
			static std::optional<std::string> GetCertificateFingerprint(
			  const X509* certificate, Types::DtlsFingerprintAlgorithm algorithm);

			/**
			 * @returns The given certificate in DER format encoded in base64, or
			 *   `std::nullopt` if it cannot be encoded.
			 */
			static std::optional<std::string> GetCertificateBase64(const X509* certificate);

			/**
			 * @returns The given certificate in PEM format, or `std::nullopt` if it
			 *   cannot be encoded.
			 */
			static std::optional<std::string> GetCertificatePem(const X509* certificate);

		private:
			static thread_local X509* certificate;
			static thread_local EVP_PKEY* privateKey;
			static thread_local SSL_CTX* sslCtx;
			static thread_local std::vector<Types::DtlsFingerprint> localFingerprints;
			static thread_local Types::DtlsCertificate localCertificate;
			static const std::vector<SrtpCryptoSuiteMapEntry> SrtpCryptoSuites;

		public:
			DtlsTransport(Listener* listener, SharedInterface* shared);

			~DtlsTransport() override;

		public:
			void Dump(int indentation = 0) const;

			void Run(Types::DtlsRole localRole);

			bool SetRemoteFingerprint(const Types::DtlsFingerprint& fingerprint);

			/**
			 * @returns Whether the given data carried at least one authenticated DTLS
			 *   record of application data, which has been passed to the listener.
			 */
			bool ProcessDtlsData(const uint8_t* data, size_t len, int64_t receivedAtUs);

			Types::DtlsState GetState() const
			{
				return this->state;
			}

			std::optional<Types::DtlsRole> GetLocalRole() const
			{
				return this->localRole;
			}

			/**
			 * @returns The DTLS version negotiated in the handshake, or `std::nullopt`
			 *   if the handshake is not done.
			 */
			std::optional<Types::DtlsVersion> GetNegotiatedDtlsVersion() const;

			/**
			 * @returns The standard (IANA) name of the cipher suite negotiated in the
			 *   handshake, or `std::nullopt` if the handshake is not done.
			 */
			std::optional<std::string_view> GetNegotiatedCipher() const;

			/**
			 * @returns The (IANA) name of the group negotiated in the handshake for
			 *   the key exchange, or `std::nullopt` if the handshake is not done or
			 *   the key exchange used no group.
			 */
			std::optional<std::string_view> GetNegotiatedGroup() const;

			const Types::DtlsCertificate& GetLocalCertificate() const
			{
				return DtlsTransport::localCertificate;
			}

			const std::optional<Types::DtlsCertificate>& GetRemoteCertificate() const
			{
				return this->remoteCertificate;
			}

			/**
			 * @returns Whether the data could be sent.
			 */
			bool SendApplicationData(const uint8_t* data, size_t len);

		private:
			bool IsRunning() const
			{
				switch (this->state)
				{
					case Types::DtlsState::NEW:
					{
						return false;
					}

					case Types::DtlsState::CONNECTING:
					case Types::DtlsState::CONNECTED:
					{
						return true;
					}

					case Types::DtlsState::FAILED:
					case Types::DtlsState::CLOSED:
					{
						return false;
					}
				}

				// Make GCC 4.9 happy.
				return false;
			}

			void Reset();

			/**
			 * Checks the result of an OpenSSL operation on `ssl` and handles a
			 * closure or a failure of the DTLS session, or the end of the handshake.
			 *
			 * @param returnCode - Value returned by the OpenSSL operation.
			 *
			 * @returns Whether the DTLS transport can go on.
			 *
			 * @remarks
			 * - `SSL_get_error()` reads the OpenSSL error queue of the thread, so it
			 *   must be empty before the operation, and no error must be taken from
			 *   it between the operation and this call.
			 */
			bool CheckStatus(int returnCode);

			/**
			 * Sends to the peer, one by one, the datagrams that OpenSSL has written
			 * into `sslBioToNetwork`.
			 */
			void SendPendingOutgoingDtlsData();

			bool SetTimeout();

			bool ProcessHandshake();

			bool CheckRemoteFingerprint();

			void ExtractSrtpKeys(RTC::SRTP::Types::SrtpCryptoSuite srtpCryptoSuite);

			std::optional<RTC::SRTP::Types::SrtpCryptoSuite> GetNegotiatedSrtpCryptoSuite() const;

		public:
			// Callbacks fired by OpenSSL events.

			void OnSslInfo(int where, int ret);

		public:
			// Pure virtual methods inherited from TimerHandleInterface::Listener.

			void OnTimer(TimerHandleInterface* timer) override;

		private:
			Listener* const listener;
			SSL* const ssl;
			/**
			 * The BIO from which `ssl` reads.
			 */
			BIO* sslBioFromNetwork{ nullptr };
			/**
			 * The BIO in which `ssl` writes.
			 */
			BIO* sslBioToNetwork{ nullptr };
			const std::unique_ptr<TimerHandleInterface> timer;
			Types::DtlsState state{ Types::DtlsState::NEW };
			std::optional<Types::DtlsRole> localRole;
			/**
			 * Fingerprint of the remote certificate given via signaling, against
			 * which the certificate sent by the peer is validated.
			 *
			 * @remarks
			 * - It may be set after the handshake is done, in which case the
			 *   validation waits until then.
			 */
			std::optional<Types::DtlsFingerprint> remoteFingerprint;
			bool handshakeDone{ false };
			bool handshakeDoneNow{ false };
			/**
			 * Certificate sent by the peer, once validated against
			 * `remoteFingerprint`.
			 */
			std::optional<Types::DtlsCertificate> remoteCertificate;
		};
	} // namespace DTLS
} // namespace RTC

#endif
