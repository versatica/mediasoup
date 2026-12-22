#ifndef MS_SETTINGS_HPP
#define MS_SETTINGS_HPP

#include "common.hpp"
#include "channel/ChannelRequest.hpp"
#include "WorkerTypes.hpp"
#include <string>
#include <vector>

class Settings
{
public:
	/**
	 * Struct with the configuration.
	 */
	struct Configuration
	{
		Types::LogLevel logLevel{ Types::LogLevel::LOG_ERROR };
		Types::LogTags logTags;
		uint16_t rtcMinPort{ 10000 };
		uint16_t rtcMaxPort{ 59999 };
		std::string dtlsCertificateFile;
		std::string dtlsPrivateKeyFile;
	};

public:
	static void SetConfiguration(int argc, char* argv[]);

	static void SetLogLevel(std::string& level);

	static void SetLogTags(const std::vector<std::string>& tags);

	static void PrintConfiguration();

	static void HandleRequest(Channel::ChannelRequest* request);

private:
	static void SetDtlsCertificateAndPrivateKeyFiles();

public:
	static thread_local Configuration configuration;
};

#endif
