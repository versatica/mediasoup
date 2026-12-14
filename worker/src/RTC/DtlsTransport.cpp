#define MS_CLASS "RTC::DtlsTransport"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/DtlsTransport.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "RTC/Consts.hpp"
#include "Settings.hpp"
#include "Utils.hpp"
#include <openssl/e_ostime.h> // timeval
#include <openssl/err.h>
#include <openssl/pem.h>
#include <cerrno>  // errno
#include <cstdio>  // std::snprintf(), std::fopen(), std::fclose()
#include <cstring> // std::memcpy(), std::strcmp(), std::strerror()

// NOLINTNEXTLINE(cppcoreguidelines-macro-usage)
#define LOG_OPENSSL_ERROR(desc)                                                                    \
	do                                                                                               \
	{                                                                                                \
		if (ERR_peek_error() == 0)                                                                     \
		{                                                                                              \
			MS_WARN_TAG(dtls, "OpenSSL error [desc:'%s']", desc);                                        \
		}                                                                                              \
		else                                                                                           \
		{                                                                                              \
			int64_t err;                                                                                 \
                                                                                                   \
			while ((err = ERR_get_error()) != 0)                                                         \
			{                                                                                            \
				MS_WARN_TAG(                                                                               \
				  dtls, "OpenSSL error [desc:'%s', error:'%s']", desc, ERR_error_string(err, nullptr));    \
			}                                                                                            \
                                                                                                   \
			ERR_clear_error();                                                                           \
		}                                                                                              \
	} while (false)

/* Static methods for OpenSSL callbacks. */

static int onSslCertificateVerify(int /*preverifyOk*/, X509_STORE_CTX* /*ctx*/)
{
	MS_TRACE();

	// Always valid since DTLS certificates are self-signed.
	return 1;
}

static void onSslInfo(const SSL* ssl, int where, int ret)
{
	MS_TRACE();

	static_cast<RTC::DtlsTransport*>(SSL_get_ex_data(ssl, 0))->OnSslInfo(where, ret);
}

static unsigned int onSslDtlsTimer(SSL* /*ssl*/, unsigned int timerUs)
{
	MS_TRACE();

	if (timerUs == 0)
	{
		return 100000;
	}
	else if (timerUs >= 4000000)
	{
		return 4000000;
	}
	else
	{
		return 2 * timerUs;
	}
}

namespace RTC
{
	/* Static. */

	static constexpr int SslReadBufferSize{ 65536 };
	static constexpr int BioReadBufferSize{ 65536 };
	// AES-HMAC: http://tools.ietf.org/html/rfc3711
	static constexpr size_t SrtpMasterKeyLength{ 16 };
	static constexpr size_t SrtpMasterSaltLength{ 14 };
	static constexpr size_t SrtpMasterLength{ SrtpMasterKeyLength + SrtpMasterSaltLength };
	// AES-GCM: http://tools.ietf.org/html/rfc7714
	static constexpr size_t SrtpAesGcm256MasterKeyLength{ 32 };
	static constexpr size_t SrtpAesGcm256MasterSaltLength{ 12 };
	static constexpr size_t SrtpAesGcm256MasterLength{ SrtpAesGcm256MasterKeyLength +
	                                                   SrtpAesGcm256MasterSaltLength };
	static constexpr size_t SrtpAesGcm128MasterKeyLength{ 16 };
	static constexpr size_t SrtpAesGcm128MasterSaltLength{ 12 };
	static constexpr size_t SrtpAesGcm128MasterLength{ SrtpAesGcm128MasterKeyLength +
	                                                   SrtpAesGcm128MasterSaltLength };

	static thread_local uint8_t SslReadBuffer[SslReadBufferSize];
	static thread_local uint8_t BioReadBuffer[BioReadBufferSize];

	/* Class variables. */

	thread_local X509* DtlsTransport::certificate{ nullptr };
	thread_local EVP_PKEY* DtlsTransport::privateKey{ nullptr };
	thread_local SSL_CTX* DtlsTransport::sslCtx{ nullptr };
	const ankerl::unordered_dense::map<std::string, DtlsTransport::FingerprintAlgorithm>
	  // NOLINTNEXTLINE(bugprone-throwing-static-initialization)
	  DtlsTransport::String2FingerprintAlgorithm = {
		  { "sha-1",   DtlsTransport::FingerprintAlgorithm::SHA1   },
		  { "sha-224", DtlsTransport::FingerprintAlgorithm::SHA224 },
		  { "sha-256", DtlsTransport::FingerprintAlgorithm::SHA256 },
		  { "sha-384", DtlsTransport::FingerprintAlgorithm::SHA384 },
		  { "sha-512", DtlsTransport::FingerprintAlgorithm::SHA512 }
	};
	thread_local std::vector<DtlsTransport::Fingerprint> DtlsTransport::localFingerprints;
	thread_local DtlsTransport::Certificate DtlsTransport::localCertificate;
	// NOLINTNEXTLINE(bugprone-throwing-static-initialization)
	const std::vector<DtlsTransport::SrtpCryptoSuiteMapEntry> DtlsTransport::SrtpCryptoSuites = {
		{ .cryptoSuite = RTC::SrtpSession::CryptoSuite::AEAD_AES_256_GCM,
		 .name        = "SRTP_AEAD_AES_256_GCM"  },
		{ .cryptoSuite = RTC::SrtpSession::CryptoSuite::AEAD_AES_128_GCM,
		 .name        = "SRTP_AEAD_AES_128_GCM"  },
		{ .cryptoSuite = RTC::SrtpSession::CryptoSuite::AES_CM_128_HMAC_SHA1_80,
		 .name        = "SRTP_AES128_CM_SHA1_80" },
		{ .cryptoSuite = RTC::SrtpSession::CryptoSuite::AES_CM_128_HMAC_SHA1_32,
		 .name        = "SRTP_AES128_CM_SHA1_32" }
	};

	/* Class methods. */

	void DtlsTransport::ClassInit()
	{
		MS_TRACE();

		// Generate a X509 certificate and private key (unless PEM files are provided).
		if (
		  Settings::configuration.dtlsCertificateFile.empty() ||
		  Settings::configuration.dtlsPrivateKeyFile.empty())
		{
			GenerateCertificateAndPrivateKey();
		}
		else
		{
			ReadCertificateAndPrivateKeyFromFiles();
		}

		// Create a global SSL_CTX.
		CreateSslCtx();

		// Generate certificate fingerprints.
		GenerateFingerprints();
	}

	void DtlsTransport::ClassDestroy()
	{
		MS_TRACE();

		if (DtlsTransport::privateKey)
		{
			EVP_PKEY_free(DtlsTransport::privateKey);

			DtlsTransport::privateKey = nullptr;
		}

		if (DtlsTransport::certificate)
		{
			X509_free(DtlsTransport::certificate);

			DtlsTransport::certificate = nullptr;
		}

		if (DtlsTransport::sslCtx)
		{
			SSL_CTX_free(DtlsTransport::sslCtx);

			DtlsTransport::sslCtx = nullptr;
		}

		DtlsTransport::localFingerprints.clear();

		// NOLINTNEXTLINE(bugprone-invalid-enum-default-initialization)
		DtlsTransport::localCertificate = {};
	}

	DtlsTransport::Role DtlsTransport::RoleFromFbs(FBS::WebRtcTransport::DtlsRole role)
	{
		MS_TRACE();

		switch (role)
		{
			case FBS::WebRtcTransport::DtlsRole::AUTO:
			{
				return DtlsTransport::Role::AUTO;
			}

			case FBS::WebRtcTransport::DtlsRole::CLIENT:
			{
				return DtlsTransport::Role::CLIENT;
			}

			case FBS::WebRtcTransport::DtlsRole::SERVER:
			{
				return DtlsTransport::Role::SERVER;
			}

			default:
			{
				MS_THROW_TYPE_ERROR("invalid DTLS role [value:%" PRIu8 "]", static_cast<uint8_t>(role));
			}
		}
	}

	FBS::WebRtcTransport::DtlsRole DtlsTransport::RoleToFbs(DtlsTransport::Role role)
	{
		MS_TRACE();

		switch (role)
		{
			case DtlsTransport::Role::AUTO:
			{
				return FBS::WebRtcTransport::DtlsRole::AUTO;
			}

			case DtlsTransport::Role::CLIENT:
			{
				return FBS::WebRtcTransport::DtlsRole::CLIENT;
			}

			case DtlsTransport::Role::SERVER:
			{
				return FBS::WebRtcTransport::DtlsRole::SERVER;
			}

				NO_DEFAULT();
		}
	}

	FBS::WebRtcTransport::DtlsState DtlsTransport::StateToFbs(DtlsTransport::DtlsState state)
	{
		MS_TRACE();

		switch (state)
		{
			case DtlsTransport::DtlsState::NEW:
			{
				return FBS::WebRtcTransport::DtlsState::NEW;
			}

			case DtlsTransport::DtlsState::CONNECTING:
			{
				return FBS::WebRtcTransport::DtlsState::CONNECTING;
			}

			case DtlsTransport::DtlsState::CONNECTED:
			{
				return FBS::WebRtcTransport::DtlsState::CONNECTED;
			}

			case DtlsTransport::DtlsState::FAILED:
			{
				return FBS::WebRtcTransport::DtlsState::FAILED;
			}

			case DtlsTransport::DtlsState::CLOSED:
			{
				return FBS::WebRtcTransport::DtlsState::CLOSED;
			}

				NO_DEFAULT();
		}
	}

	DtlsTransport::FingerprintAlgorithm DtlsTransport::AlgorithmFromFbs(
	  FBS::WebRtcTransport::FingerprintAlgorithm algorithm)
	{
		MS_TRACE();

		switch (algorithm)
		{
			case FBS::WebRtcTransport::FingerprintAlgorithm::SHA1:
			{
				return DtlsTransport::FingerprintAlgorithm::SHA1;
			}

			case FBS::WebRtcTransport::FingerprintAlgorithm::SHA224:
			{
				return DtlsTransport::FingerprintAlgorithm::SHA224;
			}

			case FBS::WebRtcTransport::FingerprintAlgorithm::SHA256:
			{
				return DtlsTransport::FingerprintAlgorithm::SHA256;
			}

			case FBS::WebRtcTransport::FingerprintAlgorithm::SHA384:
			{
				return DtlsTransport::FingerprintAlgorithm::SHA384;
			}

			case FBS::WebRtcTransport::FingerprintAlgorithm::SHA512:
			{
				return DtlsTransport::FingerprintAlgorithm::SHA512;
			}

			default:
			{
				MS_THROW_TYPE_ERROR(
				  "invalid fingerprint algorithm [value:%" PRIu8 "]", static_cast<uint8_t>(algorithm));
			}
		}
	}

	FBS::WebRtcTransport::FingerprintAlgorithm DtlsTransport::AlgorithmToFbs(
	  DtlsTransport::FingerprintAlgorithm algorithm)
	{
		MS_TRACE();

		switch (algorithm)
		{
			case DtlsTransport::FingerprintAlgorithm::SHA1:
			{
				return FBS::WebRtcTransport::FingerprintAlgorithm::SHA1;
			}

			case DtlsTransport::FingerprintAlgorithm::SHA224:
			{
				return FBS::WebRtcTransport::FingerprintAlgorithm::SHA224;
			}

			case DtlsTransport::FingerprintAlgorithm::SHA256:
			{
				return FBS::WebRtcTransport::FingerprintAlgorithm::SHA256;
			}

			case DtlsTransport::FingerprintAlgorithm::SHA384:
			{
				return FBS::WebRtcTransport::FingerprintAlgorithm::SHA384;
			}

			case DtlsTransport::FingerprintAlgorithm::SHA512:
			{
				return FBS::WebRtcTransport::FingerprintAlgorithm::SHA512;
			}

				NO_DEFAULT();
		}
	}

	void DtlsTransport::GenerateCertificateAndPrivateKey()
	{
		MS_TRACE();

		const std::string subject =
		  std::string("mediasoup") +
		  std::to_string(Utils::Crypto::GetRandomUInt<uint32_t>(100000, 999999));

		int ret{ 0 };
		X509_NAME* certName{ nullptr };

		// Create key with curve.
		// NOLINTNEXTLINE(cppcoreguidelines-pro-type-cstyle-cast)
		DtlsTransport::privateKey = EVP_EC_gen(SN_X9_62_prime256v1);

		if (!DtlsTransport::privateKey)
		{
			LOG_OPENSSL_ERROR("EVP_EC_gen() failed");

			goto error;
		}

		// Create the X509 certificate.
		DtlsTransport::certificate = X509_new();

		if (!DtlsTransport::certificate)
		{
			LOG_OPENSSL_ERROR("X509_new() failed");

			goto error;
		}

		// Set version 3 (note that 0 means version 1).
		X509_set_version(DtlsTransport::certificate, 2);

		// Set serial number (avoid default 0).
		ASN1_INTEGER_set(
		  X509_get_serialNumber(DtlsTransport::certificate),
		  Utils::Crypto::GetRandomUInt<uint64_t>(1000000, 9999999));

		// Set valid period.
		X509_gmtime_adj(X509_get_notBefore(DtlsTransport::certificate), -315360000); // -10 years.
		X509_gmtime_adj(X509_get_notAfter(DtlsTransport::certificate), 315360000);   // 10 years.

		// Set the public key for the certificate using the key.
		ret = X509_set_pubkey(DtlsTransport::certificate, DtlsTransport::privateKey);

		if (ret == 0)
		{
			LOG_OPENSSL_ERROR("X509_set_pubkey() failed");

			goto error;
		}

		// Set certificate fields.
		certName = X509_get_subject_name(DtlsTransport::certificate);

		if (!certName)
		{
			LOG_OPENSSL_ERROR("X509_get_subject_name() failed");

			goto error;
		}

		X509_NAME_add_entry_by_txt(
		  certName, "O", MBSTRING_ASC, reinterpret_cast<const uint8_t*>(subject.c_str()), -1, -1, 0);
		X509_NAME_add_entry_by_txt(
		  certName, "CN", MBSTRING_ASC, reinterpret_cast<const uint8_t*>(subject.c_str()), -1, -1, 0);

		// It is self-signed so set the issuer name to be the same as the subject.
		ret = X509_set_issuer_name(DtlsTransport::certificate, certName);

		if (ret == 0)
		{
			LOG_OPENSSL_ERROR("X509_set_issuer_name() failed");

			goto error;
		}

		// Sign the certificate with its own private key.
		ret = X509_sign(DtlsTransport::certificate, DtlsTransport::privateKey, EVP_sha256());

		if (ret == 0)
		{
			LOG_OPENSSL_ERROR("X509_sign() failed");

			goto error;
		}

		return;

	error:

		if (DtlsTransport::privateKey)
		{
			EVP_PKEY_free(DtlsTransport::privateKey);

			DtlsTransport::privateKey = nullptr;
		}

		if (DtlsTransport::certificate)
		{
			X509_free(DtlsTransport::certificate);

			DtlsTransport::certificate = nullptr;
		}

		MS_THROW_ERROR("DTLS certificate and private key generation failed");
	}

	void DtlsTransport::ReadCertificateAndPrivateKeyFromFiles()
	{
		MS_TRACE();

		FILE* file{ nullptr };

		file = std::fopen(Settings::configuration.dtlsCertificateFile.c_str(), "r");

		if (!file)
		{
			MS_ERROR("error reading DTLS certificate file: %s", std::strerror(errno));

			goto error;
		}

		DtlsTransport::certificate = PEM_read_X509(file, nullptr, nullptr, nullptr);

		if (!DtlsTransport::certificate)
		{
			LOG_OPENSSL_ERROR("PEM_read_X509() failed");

			goto error;
		}

		std::fclose(file);

		file = std::fopen(Settings::configuration.dtlsPrivateKeyFile.c_str(), "r");

		if (!file)
		{
			MS_ERROR("error reading DTLS private key file: %s", std::strerror(errno));

			goto error;
		}

		DtlsTransport::privateKey = PEM_read_PrivateKey(file, nullptr, nullptr, nullptr);

		if (!DtlsTransport::privateKey)
		{
			LOG_OPENSSL_ERROR("PEM_read_PrivateKey() failed");

			goto error;
		}

		std::fclose(file);

		return;

	error:

		if (file)
		{
			std::fclose(file);
		}

		MS_THROW_ERROR("error reading DTLS certificate and private key PEM files");
	}

	void DtlsTransport::CreateSslCtx()
	{
		MS_TRACE();

		std::string dtlsSrtpCryptoSuites;
		int ret;

		/* Set the global DTLS context. */

		DtlsTransport::sslCtx = SSL_CTX_new(DTLS_method());

		if (!DtlsTransport::sslCtx)
		{
			LOG_OPENSSL_ERROR("SSL_CTX_new() failed");

			goto error;
		}

		// Only DTLS 1.2. DTLS 1.0 is obsolete (RFC 8996) and DTLS 1.1 does not
		// exist.
		// NOTE: DTLS 1.3 is only available in OpenSSL >= 4.1.0. Once mediasoup uses
		// it, the maximum version must be raised to `DTLS1_3_VERSION` while the
		// minimum stays at `DTLS1_2_VERSION`, so peers that only support DTLS 1.2
		// can still connect. See https://github.com/versatica/mediasoup/issues/2092.
		ret = SSL_CTX_set_min_proto_version(DtlsTransport::sslCtx, DTLS1_2_VERSION);

		if (ret == 0)
		{
			LOG_OPENSSL_ERROR("SSL_CTX_set_min_proto_version() failed");

			goto error;
		}

		ret = SSL_CTX_set_max_proto_version(DtlsTransport::sslCtx, DTLS1_2_VERSION);

		if (ret == 0)
		{
			LOG_OPENSSL_ERROR("SSL_CTX_set_max_proto_version() failed");

			goto error;
		}

		ret = SSL_CTX_use_certificate(DtlsTransport::sslCtx, DtlsTransport::certificate);

		if (ret == 0)
		{
			LOG_OPENSSL_ERROR("SSL_CTX_use_certificate() failed");

			goto error;
		}

		ret = SSL_CTX_use_PrivateKey(DtlsTransport::sslCtx, DtlsTransport::privateKey);

		if (ret == 0)
		{
			LOG_OPENSSL_ERROR("SSL_CTX_use_PrivateKey() failed");

			goto error;
		}

		ret = SSL_CTX_check_private_key(DtlsTransport::sslCtx);

		if (ret == 0)
		{
			LOG_OPENSSL_ERROR("SSL_CTX_check_private_key() failed");

			goto error;
		}

		// Set options.
		SSL_CTX_set_options(
		  DtlsTransport::sslCtx,
		  SSL_OP_CIPHER_SERVER_PREFERENCE | SSL_OP_NO_TICKET | SSL_OP_SINGLE_ECDH_USE |
		    SSL_OP_NO_QUERY_MTU | SSL_OP_NO_RENEGOTIATION);

		// Don't use sessions cache.
		SSL_CTX_set_session_cache_mode(DtlsTransport::sslCtx, SSL_SESS_CACHE_OFF);

		SSL_CTX_set_verify_depth(DtlsTransport::sslCtx, 4);

		// Require certificate from peer.
		SSL_CTX_set_verify(
		  DtlsTransport::sslCtx, SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT, onSslCertificateVerify);

		// Set SSL info callback.
		SSL_CTX_set_info_callback(DtlsTransport::sslCtx, onSslInfo);

		// Set ciphers.
		ret = SSL_CTX_set_cipher_list(
		  DtlsTransport::sslCtx, "DEFAULT:!NULL:!aNULL:!SHA256:!SHA384:!aECDH:!AESGCM+AES256:!aPSK");

		if (ret == 0)
		{
			LOG_OPENSSL_ERROR("SSL_CTX_set_cipher_list() failed");

			goto error;
		}

		// Enable ECDH ciphers.
		//
		// NOTE: As per official docs:
		// "In OpenSSL 1.1.0, ECDH handling was made automatic. Applications should
		// not call SSL_CTX_set_ecdh_auto() or similar APIs anymore."

		// Set the "use_srtp" DTLS extension.
		for (const auto& cryptoSuiteEntry : DtlsTransport::SrtpCryptoSuites)
		{
			if (!dtlsSrtpCryptoSuites.empty())
			{
				dtlsSrtpCryptoSuites += ':';
			}

			dtlsSrtpCryptoSuites += cryptoSuiteEntry.name;
		}

		MS_DEBUG_2TAGS(
		  dtls, srtp, "setting SRTP crypto suites for DTLS: %s", dtlsSrtpCryptoSuites.c_str());

		// NOTE: This function returns 0 on success.
		ret = SSL_CTX_set_tlsext_use_srtp(DtlsTransport::sslCtx, dtlsSrtpCryptoSuites.c_str());

		if (ret != 0)
		{
			MS_ERROR(
			  "SSL_CTX_set_tlsext_use_srtp() failed when entering '%s'", dtlsSrtpCryptoSuites.c_str());
			LOG_OPENSSL_ERROR("SSL_CTX_set_tlsext_use_srtp() failed");

			goto error;
		}

		return;

	error:

		if (DtlsTransport::sslCtx)
		{
			SSL_CTX_free(DtlsTransport::sslCtx);
			DtlsTransport::sslCtx = nullptr;
		}

		MS_THROW_ERROR("SSL context creation failed");
	}

	void DtlsTransport::GenerateFingerprints()
	{
		MS_TRACE();

		for (const auto& [algorithmString, algorithm] : DtlsTransport::String2FingerprintAlgorithm)
		{
			const auto hexFingerprint =
			  DtlsTransport::GetCertificateFingerprint(DtlsTransport::certificate, algorithm);

			if (!hexFingerprint.has_value())
			{
				MS_THROW_ERROR("fingerprints generation failed");
			}

			MS_DEBUG_TAG(
			  dtls, "%-7s fingerprint: %s", algorithmString.c_str(), hexFingerprint.value().c_str());

			// Store it in the vector.
			const DtlsTransport::Fingerprint fingerprint{ .algorithm = algorithm,
			                                              .value     = hexFingerprint.value() };

			DtlsTransport::localFingerprints.push_back(fingerprint);

			if (algorithm == FingerprintAlgorithm::SHA256)
			{
				DtlsTransport::localCertificate.fingerprint = fingerprint;
			}
		}

		const auto base64 = DtlsTransport::GetCertificateBase64(DtlsTransport::certificate);
		const auto pem    = DtlsTransport::GetCertificatePem(DtlsTransport::certificate);

		if (!base64.has_value() || !pem.has_value())
		{
			MS_THROW_ERROR("certificate encoding failed");
		}

		DtlsTransport::localCertificate.base64 = base64.value();
		DtlsTransport::localCertificate.pem    = pem.value();
	}

	std::optional<std::string> DtlsTransport::GetCertificateFingerprint(
	  const X509* certificate, FingerprintAlgorithm algorithm)
	{
		MS_TRACE();

		const EVP_MD* hashFunction;

		uint8_t binaryFingerprint[EVP_MAX_MD_SIZE];
		unsigned int size{ 0 };
		char hexFingerprint[(EVP_MAX_MD_SIZE * 3) + 1];

		switch (algorithm)
		{
			case FingerprintAlgorithm::SHA1:
			{
				hashFunction = EVP_sha1();

				break;
			}

			case FingerprintAlgorithm::SHA224:
			{
				hashFunction = EVP_sha224();

				break;
			}

			case FingerprintAlgorithm::SHA256:
			{
				hashFunction = EVP_sha256();

				break;
			}

			case FingerprintAlgorithm::SHA384:
			{
				hashFunction = EVP_sha384();

				break;
			}

			case FingerprintAlgorithm::SHA512:
			{
				hashFunction = EVP_sha512();

				break;
			}

				NO_DEFAULT();
		}

		const int ret = X509_digest(certificate, hashFunction, binaryFingerprint, std::addressof(size));

		if (ret == 0 || size == 0)
		{
			MS_ERROR("X509_digest() failed");

			return std::nullopt;
		}

		// Convert to hexadecimal format in uppercase with colons.
		for (uint32_t i{ 0 }; i < size; ++i)
		{
			std::snprintf(hexFingerprint + (i * 3), 4, "%.2X:", binaryFingerprint[i]);
		}

		hexFingerprint[(size * 3) - 1] = '\0';

		return hexFingerprint;
	}

	std::optional<std::string> DtlsTransport::GetCertificateBase64(const X509* certificate)
	{
		MS_TRACE();

		// Get the length of the certificate in DER format.
		const int len = i2d_X509(certificate, nullptr);

		if (len <= 0)
		{
			LOG_OPENSSL_ERROR("i2d_X509() failed");

			return std::nullopt;
		}

		std::vector<uint8_t> der(static_cast<size_t>(len));
		uint8_t* derPtr = der.data();

		if (i2d_X509(certificate, std::addressof(derPtr)) != len)
		{
			LOG_OPENSSL_ERROR("i2d_X509() failed");

			return std::nullopt;
		}

		// Each 3 bytes are encoded into 4 characters. `EVP_EncodeBlock()` also
		// writes a NUL character after them.
		const size_t base64Length = 4 * ((der.size() + 2) / 3);

		std::string base64(base64Length + 1, '\0');

		const int encodedLength =
		  EVP_EncodeBlock(reinterpret_cast<unsigned char*>(base64.data()), der.data(), len);

		base64.resize(static_cast<size_t>(encodedLength));

		return base64;
	}

	std::optional<std::string> DtlsTransport::GetCertificatePem(const X509* certificate)
	{
		MS_TRACE();

		BIO* const bio = BIO_new(BIO_s_mem());

		if (!bio)
		{
			LOG_OPENSSL_ERROR("BIO_new() failed");

			return std::nullopt;
		}

		// Ensure the underlying `BUF_MEM` structure is also freed.
		// NOTE: Avoid stupid "warning: value computed is not used [-Wunused-value]"
		// since `BIO_set_close()` always returns 1.
		static_cast<void>(BIO_set_close(bio, BIO_CLOSE));

		if (PEM_write_bio_X509(bio, certificate) != 1)
		{
			LOG_OPENSSL_ERROR("PEM_write_bio_X509() failed");

			BIO_free(bio);

			return std::nullopt;
		}

		BUF_MEM* mem;

		// NOLINTNEXTLINE(cppcoreguidelines-pro-type-cstyle-cast)
		BIO_get_mem_ptr(bio, std::addressof(mem));

		if (!mem || !mem->data || mem->length == 0)
		{
			LOG_OPENSSL_ERROR("BIO_get_mem_ptr() failed");

			BIO_free(bio);

			return std::nullopt;
		}

		std::string pem(mem->data, mem->length);

		BIO_free(bio);

		return pem;
	}

	/* Certificate instance methods. */

	std::string DtlsTransport::Certificate::FillBufferStats(
	  flatbuffers::FlatBufferBuilder& builder, RTC::StatsCollector& statsCollector, int64_t timestamp) const
	{
		MS_TRACE();

		const std::string statsId = "certificate-" + this->fingerprint.value;

		const auto statsOffset = FBS::Stats::CreateCertificateStatsDirect(
		  builder,
		  statsId.c_str(),
		  timestamp,
		  this->fingerprint.value.c_str(),
		  DtlsTransport::AlgorithmToFbs(this->fingerprint.algorithm),
		  this->base64.c_str());

		statsCollector.Add(builder, FBS::Stats::StatsData::CertificateStats, statsOffset.Union());

		return statsId;
	}

	/* Instance methods. */

	DtlsTransport::DtlsTransport(Listener* listener, SharedInterface* shared)
	  : listener(listener),
	    ssl(SSL_new(DtlsTransport::sslCtx)),
	    timer(shared->CreateTimer(this, "dtls-transport"))
	{
		MS_TRACE();

		if (!this->ssl)
		{
			LOG_OPENSSL_ERROR("SSL_new() failed");

			goto error;
		}

		// Set this as custom data.
		SSL_set_ex_data(this->ssl, 0, static_cast<void*>(this));

		this->sslBioFromNetwork = BIO_new(BIO_s_dgram_mem());

		if (!this->sslBioFromNetwork)
		{
			LOG_OPENSSL_ERROR("BIO_new() failed");

			goto error;
		}

		this->sslBioToNetwork = BIO_new(BIO_s_dgram_mem());

		if (!this->sslBioToNetwork)
		{
			LOG_OPENSSL_ERROR("BIO_new() failed");

			goto error;
		}

		// Set the MTU so that we don't send packets that are too large with no
		// fragmentation.
		SSL_set_mtu(this->ssl, static_cast<long>(RTC::Consts::OutgoingDtlsPacketMaxSize));
		DTLS_set_link_mtu(this->ssl, static_cast<long>(RTC::Consts::OutgoingDtlsPacketMaxSize));

		SSL_set_bio(this->ssl, this->sslBioFromNetwork, this->sslBioToNetwork);

		// Set callback handler for setting DTLS timer interval.
		DTLS_set_timer_cb(this->ssl, onSslDtlsTimer);

		return;

	error:

		// NOTE: At this point `SSL_set_bio()` was not called so we must free BIOs as
		// well.
		if (this->sslBioFromNetwork)
		{
			BIO_free(this->sslBioFromNetwork);
		}

		if (this->sslBioToNetwork)
		{
			BIO_free(this->sslBioToNetwork);
		}

		if (this->ssl)
		{
			SSL_free(this->ssl);
		}

		// NOTE: If this is not caught by the caller the program will abort, but
		// this should never happen.
		MS_THROW_ERROR("DtlsTransport instance creation failed");
	}

	DtlsTransport::~DtlsTransport()
	{
		MS_TRACE();

		// Send a close alert to the peer if the DTLS session was established.
		if (IsRunning() && SSL_is_init_finished(this->ssl))
		{
			SSL_shutdown(this->ssl);

			// Send the close alert that `SSL_shutdown()` has written.
			SendPendingOutgoingDtlsData();
		}

		SSL_free(this->ssl);
	}

	void DtlsTransport::Dump(int indentation) const
	{
		MS_TRACE();

		const std::string remoteCertificateFingerprint =
		  this->remoteCertificate.has_value() ? this->remoteCertificate.value().fingerprint.value
			                                    : "none";

		std::string state{ "new" };
		std::string role{ "none" };

		switch (this->state)
		{
			case DtlsState::CONNECTING:
			{
				state = "connecting";

				break;
			}

			case DtlsState::CONNECTED:
			{
				state = "connected";

				break;
			}

			case DtlsState::FAILED:
			{
				state = "failed";

				break;
			}

			case DtlsState::CLOSED:
			{
				state = "closed";

				break;
			}

			default:;
		}

		if (this->localRole.has_value())
		{
			switch (this->localRole.value())
			{
				case Role::AUTO:
				{
					role = "auto";

					break;
				}

				case Role::SERVER:
				{
					role = "server";

					break;
				}

				case Role::CLIENT:
				{
					role = "client";

					break;
				}
			}
		}

		MS_DUMP_CLEAN(indentation, "<DtlsTransport>");

		MS_DUMP_CLEAN(indentation, "  state: %s", state.c_str());
		MS_DUMP_CLEAN(indentation, "  role: %s", role.c_str());
		MS_DUMP_CLEAN(indentation, "  handshake done: %s", this->handshakeDone ? "yes" : "no");
		MS_DUMP_CLEAN(
		  indentation, "  negotiated cipher: %s", GetNegotiatedCipher().value_or("none").c_str());
		MS_DUMP_CLEAN(
		  indentation, "  negotiated group: %s", GetNegotiatedGroup().value_or("none").c_str());
		MS_DUMP_CLEAN(
		  indentation,
		  "  local certificate fingerprint (sha-256): %s",
		  DtlsTransport::localCertificate.fingerprint.value.c_str());
		MS_DUMP_CLEAN(
		  indentation,
		  "  remote certificate fingerprint (sha-256): %s",
		  remoteCertificateFingerprint.c_str());

		MS_DUMP_CLEAN(indentation, "</DtlsTransport>");
	}

	void DtlsTransport::Run(Role localRole)
	{
		MS_TRACE();

		MS_ASSERT(
		  localRole == Role::CLIENT || localRole == Role::SERVER,
		  "local DTLS role must be 'client' or 'server'");

		if (this->localRole.has_value() && localRole == this->localRole.value())
		{
			MS_ERROR("same local DTLS role provided, doing nothing");

			return;
		}

		// If the previous local DTLS role was 'client' or 'server' do reset.
		if (
		  this->localRole.has_value() &&
		  (this->localRole.value() == Role::CLIENT || this->localRole.value() == Role::SERVER))
		{
			MS_DEBUG_TAG(dtls, "resetting DTLS due to local role change");

			Reset();
		}

		// Update local role.
		this->localRole = localRole;

		// Set state and notify the listener.
		this->state = DtlsState::CONNECTING;
		this->listener->OnDtlsTransportConnecting(this);

		switch (this->localRole.value())
		{
			case Role::CLIENT:
			{
				MS_DEBUG_TAG(dtls, "running [role:client]");

				SSL_set_connect_state(this->ssl);

				break;
			}

			case Role::SERVER:
			{
				MS_DEBUG_TAG(dtls, "running [role:server]");

				SSL_set_accept_state(this->ssl);

				break;
			}

			default:
			{
				MS_ABORT("invalid local DTLS role");
			}
		}

		// See the same call in `ProcessDtlsData()`.
		ERR_clear_error();

		const int ret = SSL_do_handshake(this->ssl);

		// Send the ClientHello if the local role is 'client' (as 'server' it waits
		// for the ClientHello of the peer and has written nothing).
		SendPendingOutgoingDtlsData();

		if (CheckStatus(ret))
		{
			SetTimeout();
		}
	}

	bool DtlsTransport::SetRemoteFingerprint(const Fingerprint& fingerprint)
	{
		MS_TRACE();

		this->remoteFingerprint = fingerprint;

		// The remote fingerprint may have been set after DTLS handshake was done,
		// so we may need to process it now.
		if (this->handshakeDone && this->state != DtlsState::CONNECTED)
		{
			MS_DEBUG_TAG(dtls, "handshake already done, processing it right now");

			return ProcessHandshake();
		}

		return true;
	}

	bool DtlsTransport::ProcessDtlsData(const uint8_t* data, size_t len, int64_t receivedAtUs)
	{
		MS_TRACE();

		if (!IsRunning())
		{
			MS_ERROR("cannot process data while not running");

			return false;
		}

		// Write the received DTLS data into the `sslBioFromNetwork`.
		const int written =
		  BIO_write(this->sslBioFromNetwork, static_cast<const void*>(data), static_cast<int>(len));

		if (std::cmp_not_equal(written, len))
		{
			MS_WARN_TAG(
			  dtls, "OpenSSL BIO_write() wrote less (%d bytes) than given data (%zu bytes)", written, len);
		}

		bool applicationDataReceived{ false };

		// Each `SSL_read()` processes a single DTLS record, and a datagram may carry
		// several of them, so read until nothing is left.
		while (true)
		{
			// `SSL_get_error()` in `CheckStatus()` reads the error queue of the
			// thread, so it must be empty before the operation whose result it
			// checks.
			ERR_clear_error();

			// Must call `SSL_read()` to process received DTLS data.
			const int read = SSL_read(this->ssl, static_cast<void*>(SslReadBuffer), SslReadBufferSize);

			// Send what OpenSSL has written while processing the received data
			// (handshake messages or an alert), before `CheckStatus()` may notify the
			// listener.
			SendPendingOutgoingDtlsData();

			// Check SSL status and return if it is bad/closed.
			if (!CheckStatus(read))
			{
				return applicationDataReceived;
			}

			// Set/update the DTLS timeout.
			if (!SetTimeout())
			{
				return applicationDataReceived;
			}

			// No application data and nothing left to read.
			if (read <= 0)
			{
				return applicationDataReceived;
			}

			// Application data is delivered once the handshake is done, even if the
			// remote fingerprint is not validated yet.
			if (!this->handshakeDone)
			{
				MS_WARN_TAG(dtls, "ignoring application data received while DTLS handshake not done");

				continue;
			}

			// `SSL_read()` only returns application data from records that passed
			// decryption and authentication.
			applicationDataReceived = true;

			// Notify the listener.
			this->listener->OnDtlsTransportApplicationDataReceived(
			  this, static_cast<const uint8_t*>(SslReadBuffer), static_cast<size_t>(read), receivedAtUs);

			// The listener may have closed the DTLS transport while being notified.
			if (!IsRunning())
			{
				return applicationDataReceived;
			}
		}
	}

	std::optional<DtlsTransport::DtlsVersion> DtlsTransport::GetNegotiatedDtlsVersion() const
	{
		MS_TRACE();

		if (!this->handshakeDone)
		{
			return std::nullopt;
		}

		// NOTE: We want a switch here.
		// NOLINTNEXTLINE(readability-trivial-switch)
		switch (SSL_version(this->ssl))
		{
			case DTLS1_2_VERSION:
			{
				return DtlsVersion::DTLS_1_2;
			}

				// TODO: Add a `DTLS1_3_VERSION` case returning `DtlsVersion::DTLS_1_3`
				// once mediasoup uses OpenSSL >= 4.1.0 and raises the maximum DTLS
				// version to `DTLS1_3_VERSION`. See
				// https://github.com/versatica/mediasoup/issues/2092.

			default:
			{
				return std::nullopt;
			}
		}
	}

	std::optional<std::string> DtlsTransport::GetNegotiatedCipher() const
	{
		MS_TRACE();

		if (!this->handshakeDone)
		{
			return std::nullopt;
		}

		const SSL_CIPHER* const cipher = SSL_get_current_cipher(this->ssl);

		if (!cipher)
		{
			return std::nullopt;
		}

		const char* const name = SSL_CIPHER_standard_name(cipher);

		if (!name)
		{
			return std::nullopt;
		}

		return name;
	}

	std::optional<std::string> DtlsTransport::GetNegotiatedGroup() const
	{
		MS_TRACE();

		if (!this->handshakeDone)
		{
			return std::nullopt;
		}

		const auto groupNid    = static_cast<int>(SSL_get_negotiated_group(this->ssl));
		const char* const name = SSL_group_to_name(this->ssl, groupNid);

		if (!name)
		{
			return std::nullopt;
		}

		return name;
	}

	bool DtlsTransport::SendApplicationData(const uint8_t* data, size_t len)
	{
		MS_TRACE();

		// We cannot send data to the peer if its remote fingerprint is not
		// validated.
		if (this->state != DtlsState::CONNECTED)
		{
			MS_WARN_TAG(dtls, "cannot send application data while DTLS is not fully connected");

			return false;
		}

		if (len == 0)
		{
			MS_WARN_TAG(dtls, "ignoring 0 length data");

			return false;
		}

		// See the same call in `ProcessDtlsData()`.
		ERR_clear_error();

		const int written = SSL_write(this->ssl, static_cast<const void*>(data), static_cast<int>(len));

		// Send the record with the application data, or the alert that OpenSSL has
		// written if it failed.
		SendPendingOutgoingDtlsData();

		if (written <= 0)
		{
			MS_WARN_TAG(dtls, "OpenSSL SSL_write() failed");

			CheckStatus(written);

			return false;
		}

		if (std::cmp_not_equal(written, len))
		{
			MS_WARN_TAG(
			  dtls, "OpenSSL SSL_write() wrote less (%d bytes) than given data (%zu bytes)", written, len);

			return false;
		}

		return true;
	}

	void DtlsTransport::Reset()
	{
		MS_TRACE();

		if (!IsRunning())
		{
			return;
		}

		MS_WARN_TAG(dtls, "resetting DTLS transport");

		// Stop the DTLS timer.
		this->timer->Stop();

		// Send a close alert to the peer if the DTLS session was established.
		if (SSL_is_init_finished(this->ssl))
		{
			SSL_shutdown(this->ssl);

			// Send the close alert that `SSL_shutdown()` has written.
			SendPendingOutgoingDtlsData();
		}

		this->localRole.reset();
		this->state            = DtlsState::NEW;
		this->handshakeDone    = false;
		this->handshakeDoneNow = false;
		this->remoteCertificate.reset();

		// Reset SSL status.
		const int ret = SSL_clear(this->ssl);

		if (ret == 0)
		{
			LOG_OPENSSL_ERROR("SSL_clear() failed");
		}
	}

	bool DtlsTransport::CheckStatus(int returnCode)
	{
		MS_TRACE();

		const bool wasHandshakeDone = this->handshakeDone;
		const int err               = SSL_get_error(this->ssl, returnCode);

		switch (err)
		{
			case SSL_ERROR_NONE:
			{
				break;
			}

			case SSL_ERROR_SSL:
			{
				LOG_OPENSSL_ERROR("SSL status: SSL_ERROR_SSL");

				break;
			}

			case SSL_ERROR_WANT_READ:
			{
				break;
			}

			case SSL_ERROR_WANT_WRITE:
			{
				MS_WARN_TAG(dtls, "SSL status: SSL_ERROR_WANT_WRITE");

				break;
			}

			case SSL_ERROR_WANT_X509_LOOKUP:
			{
				MS_DEBUG_TAG(dtls, "SSL status: SSL_ERROR_WANT_X509_LOOKUP");

				break;
			}

			case SSL_ERROR_SYSCALL:
			{
				LOG_OPENSSL_ERROR("SSL status: SSL_ERROR_SYSCALL");

				break;
			}

			case SSL_ERROR_ZERO_RETURN:
			{
				break;
			}

			case SSL_ERROR_WANT_CONNECT:
			{
				MS_WARN_TAG(dtls, "SSL status: SSL_ERROR_WANT_CONNECT");

				break;
			}

			case SSL_ERROR_WANT_ACCEPT:
			{
				MS_WARN_TAG(dtls, "SSL status: SSL_ERROR_WANT_ACCEPT");

				break;
			}

			default:
			{
				MS_WARN_TAG(dtls, "SSL status: unknown error");
			}
		}

		// Check if the peer sent close alert or a fatal error happened. It is
		// checked before the handshake, since both may come in the same read and a
		// handshake must not be processed on a session that has already failed.
		if (
		  ((static_cast<uint32_t>(SSL_get_shutdown(this->ssl)) &
			  static_cast<uint32_t>(SSL_RECEIVED_SHUTDOWN)) != 0) ||
		  err == SSL_ERROR_SSL || err == SSL_ERROR_SYSCALL)
		{
			if (this->state == DtlsState::CONNECTED)
			{
				MS_DEBUG_TAG(dtls, "disconnected");

				Reset();

				// Set state and notify the listener.
				this->state = DtlsState::CLOSED;
				this->listener->OnDtlsTransportClosed(this);
			}
			else
			{
				MS_WARN_TAG(dtls, "connection failed");

				Reset();

				// Set state and notify the listener.
				this->state = DtlsState::FAILED;
				this->listener->OnDtlsTransportFailed(this);
			}

			return false;
		}

		// Check if the handshake has been done right now.
		if (this->handshakeDoneNow)
		{
			this->handshakeDoneNow = false;
			this->handshakeDone    = true;

			// Stop the timer.
			this->timer->Stop();

			// Process the handshake just once.
			if (!wasHandshakeDone && this->remoteFingerprint.has_value())
			{
				return ProcessHandshake();
			}
		}

		return true;
	}

	void DtlsTransport::SendPendingOutgoingDtlsData()
	{
		MS_TRACE();

		// Each `BIO_read()` returns a datagram.
		while (true)
		{
			const int read =
			  BIO_read(this->sslBioToNetwork, static_cast<void*>(BioReadBuffer), BioReadBufferSize);

			if (read <= 0)
			{
				break;
			}

			MS_DEBUG_DEV("%d bytes of DTLS data ready to be sent", read);

			// Notify the listener.
			this->listener->OnDtlsTransportSendData(
			  this, static_cast<const uint8_t*>(BioReadBuffer), static_cast<size_t>(read));
		}
	}

	bool DtlsTransport::SetTimeout()
	{
		MS_TRACE();

		MS_ASSERT(this->ssl, "this->ssl is not set");
		MS_ASSERT(
		  this->state == DtlsState::CONNECTING || this->state == DtlsState::CONNECTED,
		  "invalid DTLS state");

		timeval dtlsTimeout{ .tv_sec = 0, .tv_usec = 0 };

		// `DTLSv1_get_timeout()` queries the next DTLS handshake timeout. If there is
		// a timeout in progress, it sets `*out` to the time remaining (0 if it has
		// expired or 15 ms or less remain, which OpenSSL already considers expired)
		// and returns one. Otherwise, it returns zero.
		if (DTLSv1_get_timeout(this->ssl, static_cast<void*>(std::addressof(dtlsTimeout))) == 0)
		{
			MS_DEBUG_DEV("no DTLS timeout in progress");

			this->timer->Stop();

			return true;
		}

		const int64_t timeoutMs =
		  (dtlsTimeout.tv_sec * static_cast<int64_t>(1000)) + (dtlsTimeout.tv_usec / 1000);

		if (timeoutMs < 30000)
		{
			MS_DEBUG_DEV("DTLS timer set in %" PRIi64 "ms", timeoutMs);

			this->timer->Start(timeoutMs);

			return true;
		}
		else
		{
			// Don't start the timer again if the timeout is 30 seconds or more.
			MS_WARN_TAG(dtls, "DTLS timeout too high (%" PRIi64 "ms), resetting DTLS", timeoutMs);

			Reset();

			// Set state and notify the listener.
			this->state = DtlsState::FAILED;
			this->listener->OnDtlsTransportFailed(this);

			return false;
		}
	}

	bool DtlsTransport::ProcessHandshake()
	{
		MS_TRACE();

		MS_ASSERT(this->handshakeDone, "handshake not done yet");

		// Validate the remote fingerprint.
		if (!CheckRemoteFingerprint())
		{
			Reset();

			// Set state and notify the listener.
			this->state = DtlsState::FAILED;
			this->listener->OnDtlsTransportFailed(this);

			return false;
		}

		// Get the negotiated SRTP crypto suite.
		const auto srtpCryptoSuite = GetNegotiatedSrtpCryptoSuite();

		if (srtpCryptoSuite.has_value())
		{
			// Extract the SRTP keys (will notify the listener with them).
			ExtractSrtpKeys(srtpCryptoSuite.value());

			// The listener may have closed the DTLS transport while being notified.
			return this->state == DtlsState::CONNECTED;
		}

		// NOTE: We assume that "use_srtp" DTLS extension is required even if
		// there is no audio/video.
		MS_WARN_2TAGS(dtls, srtp, "SRTP crypto suite not negotiated");

		Reset();

		// Set state and notify the listener.
		this->state = DtlsState::FAILED;
		this->listener->OnDtlsTransportFailed(this);

		return false;
	}

	bool DtlsTransport::CheckRemoteFingerprint()
	{
		MS_TRACE();

		MS_ASSERT(this->remoteFingerprint.has_value(), "remote fingerprint not set");

		X509* const certificate = SSL_get_peer_certificate(this->ssl);

		if (!certificate)
		{
			MS_WARN_TAG(dtls, "no certificate was provided by the peer");

			return false;
		}

		// Compare the remote fingerprint with the value given via signaling.
		const auto hexFingerprint = DtlsTransport::GetCertificateFingerprint(
		  certificate, this->remoteFingerprint.value().algorithm);

		if (!hexFingerprint.has_value())
		{
			X509_free(certificate);

			return false;
		}

		if (this->remoteFingerprint.value().value != hexFingerprint.value())
		{
			MS_WARN_TAG(
			  dtls,
			  "fingerprint in the remote certificate (%s) does not match the announced one (%s)",
			  hexFingerprint.value().c_str(),
			  this->remoteFingerprint.value().value.c_str());

			X509_free(certificate);

			return false;
		}

		MS_DEBUG_TAG(dtls, "valid remote fingerprint");

		const auto sha256Fingerprint =
		  DtlsTransport::GetCertificateFingerprint(certificate, FingerprintAlgorithm::SHA256);
		const auto base64 = DtlsTransport::GetCertificateBase64(certificate);
		const auto pem    = DtlsTransport::GetCertificatePem(certificate);

		X509_free(certificate);

		if (!sha256Fingerprint.has_value() || !base64.has_value() || !pem.has_value())
		{
			return false;
		}

		const Fingerprint fingerprint{ .algorithm = FingerprintAlgorithm::SHA256,
		                               .value     = sha256Fingerprint.value() };

		this->remoteCertificate =
		  Certificate{ .fingerprint = fingerprint, .base64 = base64.value(), .pem = pem.value() };

		return true;
	}

	void DtlsTransport::ExtractSrtpKeys(RTC::SrtpSession::CryptoSuite srtpCryptoSuite)
	{
		MS_TRACE();

		size_t srtpKeyLength{ 0 };
		size_t srtpSaltLength{ 0 };
		size_t srtpMasterLength{ 0 };

		switch (srtpCryptoSuite)
		{
			case RTC::SrtpSession::CryptoSuite::AEAD_AES_256_GCM:
			{
				srtpKeyLength    = SrtpAesGcm256MasterKeyLength;
				srtpSaltLength   = SrtpAesGcm256MasterSaltLength;
				srtpMasterLength = SrtpAesGcm256MasterLength;

				break;
			}

			case RTC::SrtpSession::CryptoSuite::AEAD_AES_128_GCM:
			{
				srtpKeyLength    = SrtpAesGcm128MasterKeyLength;
				srtpSaltLength   = SrtpAesGcm128MasterSaltLength;
				srtpMasterLength = SrtpAesGcm128MasterLength;

				break;
			}

			case RTC::SrtpSession::CryptoSuite::AES_CM_128_HMAC_SHA1_80:
			case RTC::SrtpSession::CryptoSuite::AES_CM_128_HMAC_SHA1_32:
			{
				srtpKeyLength    = SrtpMasterKeyLength;
				srtpSaltLength   = SrtpMasterSaltLength;
				srtpMasterLength = SrtpMasterLength;

				break;
			}
		}

		uint8_t srtpMaterial[SrtpAesGcm256MasterLength * 2];
		uint8_t* srtpLocalKey{ nullptr };
		uint8_t* srtpLocalSalt{ nullptr };
		uint8_t* srtpRemoteKey{ nullptr };
		uint8_t* srtpRemoteSalt{ nullptr };
		uint8_t srtpLocalMasterKey[SrtpAesGcm256MasterLength];
		uint8_t srtpRemoteMasterKey[SrtpAesGcm256MasterLength];

		const int ret = SSL_export_keying_material(
		  this->ssl, srtpMaterial, srtpMasterLength * 2, "EXTRACTOR-dtls_srtp", 19, nullptr, 0, 0);

		MS_ASSERT(ret != 0, "SSL_export_keying_material() failed");
		MS_ASSERT(this->localRole.has_value(), "no DTLS role set");

		switch (this->localRole.value())
		{
			case Role::SERVER:
			{
				srtpRemoteKey  = srtpMaterial;
				srtpLocalKey   = srtpRemoteKey + srtpKeyLength;
				srtpRemoteSalt = srtpLocalKey + srtpKeyLength;
				srtpLocalSalt  = srtpRemoteSalt + srtpSaltLength;

				break;
			}

			case Role::CLIENT:
			{
				srtpLocalKey   = srtpMaterial;
				srtpRemoteKey  = srtpLocalKey + srtpKeyLength;
				srtpLocalSalt  = srtpRemoteKey + srtpKeyLength;
				srtpRemoteSalt = srtpLocalSalt + srtpSaltLength;

				break;
			}

			default:
			{
				MS_ABORT("no DTLS role set");
			}
		}

		// Create the SRTP local master key.
		std::memcpy(srtpLocalMasterKey, srtpLocalKey, srtpKeyLength);
		std::memcpy(srtpLocalMasterKey + srtpKeyLength, srtpLocalSalt, srtpSaltLength);

		// Create the SRTP remote master key.
		std::memcpy(srtpRemoteMasterKey, srtpRemoteKey, srtpKeyLength);
		std::memcpy(srtpRemoteMasterKey + srtpKeyLength, srtpRemoteSalt, srtpSaltLength);

		// Set state and notify the listener.
		this->state = DtlsState::CONNECTED;
		this->listener->OnDtlsTransportConnected(
		  this, srtpCryptoSuite, srtpLocalMasterKey, srtpMasterLength, srtpRemoteMasterKey, srtpMasterLength);
	}

	std::optional<RTC::SrtpSession::CryptoSuite> DtlsTransport::GetNegotiatedSrtpCryptoSuite() const
	{
		MS_TRACE();

		std::optional<RTC::SrtpSession::CryptoSuite> negotiatedSrtpCryptoSuite;

		// Ensure that the SRTP crypto suite has been negotiated.
		// NOTE: This is a OpenSSL type.
		const SRTP_PROTECTION_PROFILE* sslSrtpCryptoSuite = SSL_get_selected_srtp_profile(this->ssl);

		if (!sslSrtpCryptoSuite)
		{
			return negotiatedSrtpCryptoSuite;
		}

		// Get the negotiated SRTP crypto suite.
		for (const auto& cryptoSuiteEntry : DtlsTransport::SrtpCryptoSuites)
		{
			if (std::strcmp(sslSrtpCryptoSuite->name, cryptoSuiteEntry.name) == 0)
			{
				MS_DEBUG_2TAGS(dtls, srtp, "chosen SRTP crypto suite: %s", cryptoSuiteEntry.name);

				negotiatedSrtpCryptoSuite = cryptoSuiteEntry.cryptoSuite;
			}
		}

		MS_ASSERT(
		  negotiatedSrtpCryptoSuite.has_value(), "chosen SRTP crypto suite is not an available one");

		return negotiatedSrtpCryptoSuite;
	}

	void DtlsTransport::OnSslInfo(int where, int ret)
	{
		MS_TRACE();

		const auto unsignedWhere = static_cast<uint32_t>(where);
		const uint32_t w         = unsignedWhere & ~static_cast<uint32_t>(SSL_ST_MASK);
		const char* role;

		if ((w & static_cast<uint32_t>(SSL_ST_CONNECT)) != 0)
		{
			role = "client";
		}
		else if ((w & static_cast<uint32_t>(SSL_ST_ACCEPT)) != 0)
		{
			role = "server";
		}
		else
		{
			role = "undefined";
		}

		if ((unsignedWhere & static_cast<uint32_t>(SSL_CB_LOOP)) != 0)
		{
			MS_DEBUG_TAG(dtls, "[role:%s, action:'%s']", role, SSL_state_string_long(this->ssl));
		}
		else if ((unsignedWhere & static_cast<uint32_t>(SSL_CB_ALERT)) != 0)
		{
			const char* alertType;

			switch (*SSL_alert_type_string(ret))
			{
				case 'W':
				{
					alertType = "warning";

					break;
				}

				case 'F':
				{
					alertType = "fatal";

					break;
				}

				default:
				{
					alertType = "undefined";
				}
			}

			if ((unsignedWhere & static_cast<uint32_t>(SSL_CB_READ)) != 0)
			{
				MS_WARN_TAG(dtls, "received DTLS %s alert: %s", alertType, SSL_alert_desc_string_long(ret));
			}
			else if ((unsignedWhere & static_cast<uint32_t>(SSL_CB_WRITE)) != 0)
			{
				MS_DEBUG_TAG(dtls, "sending DTLS %s alert: %s", alertType, SSL_alert_desc_string_long(ret));
			}
			else
			{
				MS_DEBUG_TAG(dtls, "DTLS %s alert: %s", alertType, SSL_alert_desc_string_long(ret));
			}
		}
		else if ((unsignedWhere & static_cast<uint32_t>(SSL_CB_EXIT)) != 0)
		{
			if (ret == 0)
			{
				MS_DEBUG_TAG(dtls, "[role:%s, failed:'%s']", role, SSL_state_string_long(this->ssl));
			}
			else if (ret < 0)
			{
				MS_DEBUG_TAG(dtls, "[role:%s, waiting:'%s']", role, SSL_state_string_long(this->ssl));
			}
		}
		else if ((unsignedWhere & static_cast<uint32_t>(SSL_CB_HANDSHAKE_START)) != 0)
		{
			MS_DEBUG_TAG(dtls, "DTLS handshake start");
		}
		else if ((unsignedWhere & static_cast<uint32_t>(SSL_CB_HANDSHAKE_DONE)) != 0)
		{
			MS_DEBUG_TAG(dtls, "DTLS handshake done");

			this->handshakeDoneNow = true;
		}

		// NOTE: checking `SSL_get_shutdown(this->ssl) & SSL_RECEIVED_SHUTDOWN` here
		// upon receipt of a close alert does not work (the flag is set after this
		// callback).
	}

	void DtlsTransport::OnTimer(TimerHandleInterface* timer)
	{
		MS_TRACE();

		if (timer == this->timer.get())
		{
			// Workaround for https://github.com/openssl/openssl/issues/7998.
			if (this->handshakeDone)
			{
				MS_DEBUG_DEV("handshake is done so return");

				return;
			}

			// `DTLSv1_handle_timeout()` is called when a DTLS handshake timeout expires.
			// If no timeout had expired, it returns 0. Otherwise, it retransmits the
			// previous flight of handshake messages and returns 1. If too many timeouts
			// had expired without progress or an error occurs, it returns -1.
			const long ret = DTLSv1_handle_timeout(this->ssl);

			// Send the retransmitted flight, if any.
			SendPendingOutgoingDtlsData();

			if (ret == -1)
			{
				MS_WARN_TAG(dtls, "DTLSv1_handle_timeout() failed");

				Reset();

				// Set state and notify the listener.
				this->state = DtlsState::FAILED;
				this->listener->OnDtlsTransportFailed(this);

				return;
			}

			// Set the DTLS timer again, also if it had not expired yet, so it fires
			// once it does.
			SetTimeout();
		}
	}
} // namespace RTC
