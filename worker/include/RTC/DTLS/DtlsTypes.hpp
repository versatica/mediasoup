#ifndef MS_RTC_DTLS_DTLS_TYPES_HPP
#define MS_RTC_DTLS_DTLS_TYPES_HPP

#include "common.hpp"
#include "RTC/StatsCollector.hpp"
#include <flatbuffers/flatbuffers.h>
#include <string>
#include <string_view>

namespace RTC
{
	namespace DTLS
	{
		namespace Types
		{
			enum class DtlsState : uint8_t
			{
				NEW = 1,
				CONNECTING,
				CONNECTED,
				FAILED,
				CLOSED
			};

			constexpr std::string_view DtlsStateToString(DtlsState dtlsState)
			{
				switch (dtlsState)
				{
					case DtlsState::NEW:
					{
						return "new";
					}

					case DtlsState::CONNECTING:
					{
						return "connecting";
					}

					case DtlsState::CONNECTED:
					{
						return "connected";
					}

					case DtlsState::FAILED:
					{
						return "failed";
					}

					case DtlsState::CLOSED:
					{
						return "closed";
					}

						NO_DEFAULT();
				}
			}

			enum class DtlsVersion : uint8_t
			{
				DTLS_1_2 = 1,
				// TODO: Never negotiated until mediasoup uses OpenSSL >= 4.1.0 and
				// raises the maximum DTLS version to `DTLS1_3_VERSION`. See
				// https://github.com/versatica/mediasoup/issues/2092.
				DTLS_1_3
			};

			/**
			 * @returns The two bytes of the version in uppercase hexadecimal, as the
			 *   `tlsVersion` stat of W3C.
			 */
			constexpr std::string_view DtlsVersionToString(DtlsVersion dtlsVersion)
			{
				switch (dtlsVersion)
				{
					case DtlsVersion::DTLS_1_2:
					{
						return "FEFD";
					}

					case DtlsVersion::DTLS_1_3:
					{
						return "FEFC";
					}

						NO_DEFAULT();
				}
			}

			enum class DtlsRole : uint8_t
			{
				AUTO = 1,
				CLIENT,
				SERVER
			};

			constexpr std::string_view DtlsRoleToString(DtlsRole dtlsRole)
			{
				switch (dtlsRole)
				{
					case DtlsRole::AUTO:
					{
						return "auto";
					}

					case DtlsRole::CLIENT:
					{
						return "client";
					}

					case DtlsRole::SERVER:
					{
						return "server";
					}

						NO_DEFAULT();
				}
			}

			/**
			 * @returns The role as the `dtlsRole` stat of W3C, 'unknown' while it is
			 *   not negotiated (`DtlsRole::AUTO`).
			 *
			 * @see https://www.w3.org/TR/webrtc-stats/#dom-rtcdtlsrole
			 */
			constexpr std::string_view DtlsRoleToStatsString(DtlsRole dtlsRole)
			{
				switch (dtlsRole)
				{
					case DtlsRole::AUTO:
					{
						return "unknown";
					}

					case DtlsRole::CLIENT:
					{
						return "client";
					}

					case DtlsRole::SERVER:
					{
						return "server";
					}

						NO_DEFAULT();
				}
			}

			enum class DtlsFingerprintAlgorithm : uint8_t
			{
				SHA1 = 1,
				SHA224,
				SHA256,
				SHA384,
				SHA512
			};

			constexpr std::string_view DtlsFingerprintAlgorithmToString(
			  DtlsFingerprintAlgorithm dtlsFingerprintAlgorithm)
			{
				switch (dtlsFingerprintAlgorithm)
				{
					case DtlsFingerprintAlgorithm::SHA1:
					{
						return "sha-1";
					}

					case DtlsFingerprintAlgorithm::SHA224:
					{
						return "sha-224";
					}

					case DtlsFingerprintAlgorithm::SHA256:
					{
						return "sha-256";
					}

					case DtlsFingerprintAlgorithm::SHA384:
					{
						return "sha-384";
					}

					case DtlsFingerprintAlgorithm::SHA512:
					{
						return "sha-512";
					}

						NO_DEFAULT();
				}
			}

			// NOLINTNEXTLINE(cppcoreguidelines-pro-type-member-init)
			struct DtlsFingerprint
			{
				DtlsFingerprintAlgorithm algorithm;
				std::string value;
			};

			struct DtlsCertificate
			{
				/**
				 * Adds the certificate stats object of this certificate.
				 *
				 * @param timestamp - Time of the stats, in milliseconds since the Unix
				 *   epoch.
				 */
				void FillBufferStats(
				  flatbuffers::FlatBufferBuilder& builder,
				  RTC::StatsCollector& statsCollector,
				  int64_t timestamp) const;

				/**
				 * Id of the certificate stats object of this certificate.
				 */
				std::string statsId;
				/**
				 * SHA-256 fingerprint of the certificate.
				 */
				DtlsFingerprint fingerprint;
				/**
				 * Certificate in DER format, encoded in base64.
				 */
				std::string base64;
				/**
				 * Certificate in PEM format.
				 */
				std::string pem;
			};
		} // namespace Types
	} // namespace DTLS
} // namespace RTC

#endif
