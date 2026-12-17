#define MS_CLASS "RTC::DTLS::Types"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/DTLS/DtlsTypes.hpp"
#include "FbsConversions.hpp"
#include "Logger.hpp"

namespace RTC
{
	namespace DTLS
	{
		namespace Types
		{
			/* DtlsCertificate instance methods. */

			void DtlsCertificate::FillBufferStats(
			  flatbuffers::FlatBufferBuilder& builder,
			  RTC::StatsCollector& statsCollector,
			  int64_t timestamp) const
			{
				MS_TRACE();

				const auto statsOffset = FBS::RTC::DTLS::Types::CreateDtlsCertificateStatsDirect(
				  builder,
				  this->statsId.c_str(),
				  timestamp,
				  this->fingerprint.value.c_str(),
				  FbsConversions::DtlsFingerprintAlgorithmToFbs(this->fingerprint.algorithm),
				  this->base64.c_str());

				statsCollector.Add(
				  builder, FBS::RTC::StatsCollectorStatsData::DtlsCertificateStats, statsOffset.Union());
			}
		} // namespace Types
	} // namespace DTLS
} // namespace RTC
