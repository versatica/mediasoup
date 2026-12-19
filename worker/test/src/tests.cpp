#include "common.hpp"
#include "DepLibSRTP.hpp"
#include "DepLibUV.hpp"
#include "DepOpenSSL.hpp"
#include "RTC/DTLS/DtlsTransport.hpp"
#include "Settings.hpp"
#include "Utils.hpp"
#include <uv.h>
#include <catch2/catch_session.hpp>
#include <cstdlib> // std::getenv()
#include <sstream> // std::istringstream
#include <string>
#include <vector>

// NOTE: An invalid `MS_TEST_LOG_LEVEL` makes `Settings::SetLogLevel()` throw,
// and a failed allocation throws too. Escaping `main()` ends in
// `std::terminate()`, which prints the exception and makes the test run fail,
// as it must.
// NOLINTNEXTLINE(bugprone-exception-escape)
int main(int argc, char* argv[])
{
	std::string logLevel{ "none" };
	std::vector<std::string> logTags = { "info" };

	const auto* logLevelPtr = std::getenv("MS_TEST_LOG_LEVEL");
	const auto* logTagsPtr  = std::getenv("MS_TEST_LOG_TAGS");

	// Get logLevel from ENV variable.
	if (logLevelPtr)
	{
		logLevel = std::string(logLevelPtr);
	}

	// Get logTags from ENV variable.
	if (logTagsPtr)
	{
		const auto logTagsStr = std::string(logTagsPtr);

		std::istringstream iss(logTagsStr);
		std::string logTag;

		while (iss >> logTag)
		{
			logTags.push_back(logTag);
		}
	}

	Settings::SetLogLevel(logLevel);
	Settings::SetLogTags(logTags);
	Settings::PrintConfiguration();

	// Initialize static stuff.
	DepLibUV::ClassInit();
	DepOpenSSL::ClassInit();
	DepLibSRTP::ClassInit();
	Utils::Crypto::ClassInit();
	RTC::DTLS::DtlsTransport::ClassInit();

	Catch::Session session;

	const int status = session.run(argc, argv);

	// Run one loop iteration so that libuv handles closed by the tests (uv_close()
	// callbacks) are freed before DepLibUV::ClassDestroy() checks for alive
	// handles.
	uv_run(DepLibUV::GetLoop(), UV_RUN_NOWAIT);

	// Free static stuff.
	DepLibSRTP::ClassDestroy();
	Utils::Crypto::ClassDestroy();
	RTC::DTLS::DtlsTransport::ClassDestroy();
	DepLibUV::ClassDestroy();

	return status;
}
