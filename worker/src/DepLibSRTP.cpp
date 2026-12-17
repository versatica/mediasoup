#define MS_CLASS "DepLibSRTP"
// #define MS_LOG_DEV_LEVEL 3

#include "DepLibSRTP.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include <mutex>

/* Static. */

static std::mutex GlobalSyncMutex;
static size_t GlobalInstances{ 0 };

/* Class methods. */

void DepLibSRTP::ClassInit()
{
	MS_TRACE();

	{
		const std::scoped_lock lock(GlobalSyncMutex);

		if (GlobalInstances == 0)
		{
			MS_DEBUG_TAG(info, "libsrtp version: \"%s\"", srtp_get_version_string());

			const srtp_err_status_t err = srtp_init();

			if (DepLibSRTP::IsError(err))
			{
				const auto errorStringView = DepLibSRTP::ErrorCodeToString(err);

				MS_THROW_ERROR(
				  "srtp_init() failed: %.*s",
				  static_cast<int>(errorStringView.size()),
				  errorStringView.data());
			}
		}

		++GlobalInstances;
	}
}

void DepLibSRTP::ClassDestroy()
{
	MS_TRACE();

	{
		const std::scoped_lock lock(GlobalSyncMutex);

		--GlobalInstances;

		if (GlobalInstances == 0)
		{
			srtp_shutdown();
		}
	}
}
