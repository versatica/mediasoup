#define MS_CLASS "Settings"
// #define MS_LOG_DEV_LEVEL 3

#include "Settings.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "Utils.hpp"
#include <flatbuffers/flatbuffers.h>
#include <cctype> // std::isprint()
#include <exception>
#include <iterator> // std::ostream_iterator
#include <mutex>
#include <sstream> // std::ostringstream
extern "C"
{
#include <getopt.h>
}

/* Static. */

static std::mutex GlobalSyncMutex;

/* Class variables. */

thread_local Settings::Configuration Settings::configuration;

// NOLINTNEXTLINE(bugprone-throwing-static-initialization)
const ankerl::unordered_dense::map<std::string, LogLevel> Settings::String2LogLevel = {
	{ "debug", LogLevel::LOG_DEBUG },
	{ "warn",  LogLevel::LOG_WARN  },
	{ "error", LogLevel::LOG_ERROR },
	{ "none",  LogLevel::LOG_NONE  }
};

// NOLINTNEXTLINE(bugprone-throwing-static-initialization)
const ankerl::unordered_dense::map<LogLevel, std::string> Settings::LogLevel2String = {
	{ LogLevel::LOG_DEBUG, "debug" },
	{ LogLevel::LOG_WARN,  "warn"  },
	{ LogLevel::LOG_ERROR, "error" },
	{ LogLevel::LOG_NONE,  "none"  }
};

/* Class methods. */

void Settings::SetConfiguration(int argc, char* argv[])
{
	MS_TRACE();

	// Variables for `getopt_long_only()`.
	const option options[] = {
		{ .name = "logLevel",            .has_arg = optional_argument, .flag = nullptr, .val = 'l' },
		{ .name = "logTags",             .has_arg = optional_argument, .flag = nullptr, .val = 't' },
		{ .name = "rtcMinPort",          .has_arg = optional_argument, .flag = nullptr, .val = 'm' },
		{ .name = "rtcMaxPort",          .has_arg = optional_argument, .flag = nullptr, .val = 'M' },
		{ .name = "dtlsCertificateFile", .has_arg = optional_argument, .flag = nullptr, .val = 'c' },
		{ .name = "dtlsPrivateKeyFile",  .has_arg = optional_argument, .flag = nullptr, .val = 'p' },
		{ .name = nullptr,               .has_arg = 0,                 .flag = nullptr, .val = 0   }
	};

	// Parse a port given by command line, which must fit in 16 bits and cannot
	// be 0.
	const auto parsePort = [](const char* name, const char* value) -> uint16_t
	{
		int port{ 0 };

		try
		{
			port = std::stoi(value);
		}
		catch (const std::exception& error)
		{
			MS_THROW_TYPE_ERROR("invalid %s '%s': %s", name, value, error.what());
		}

		if (port < 1 || port > 65535)
		{
			MS_THROW_TYPE_ERROR("%s must be between 1 and 65535 [value:%d]", name, port);
		}

		return static_cast<uint16_t>(port);
	};

	int c;
	int optionIdx{ 0 };
	std::vector<std::string> logTags;

	// Parse command line options.

	// `getopt_long_only()` is not thread-safe.
	const std::scoped_lock lock(GlobalSyncMutex);

	optind = 1; // Set explicitly, otherwise subsequent runs will fail.
	opterr = 0; // Don't allow `getopt_long_only()` to print error messages.

	while ((c = getopt_long_only(argc, argv, "", options, std::addressof(optionIdx))) != -1)
	{
		// NOTE: `getopt_long_only()` also leaves `optarg` unset for an invalid
		// option, which must be reported as such.
		if (!optarg && c != '?')
		{
			MS_THROW_TYPE_ERROR("missing value in command line argument in option '%c'", c);
		}

		switch (c)
		{
			case 'l':
			{
				std::string logLevel{ optarg };

				SetLogLevel(logLevel);

				break;
			}

			case 't':
			{
				logTags.emplace_back(optarg);

				break;
			}

			case 'm':
			{
				Settings::configuration.rtcMinPort = parsePort("rtcMinPort", optarg);

				break;
			}

			case 'M':
			{
				Settings::configuration.rtcMaxPort = parsePort("rtcMaxPort", optarg);

				break;
			}

			case 'c':
			{
				Settings::configuration.dtlsCertificateFile = optarg;

				break;
			}

			case 'p':
			{
				Settings::configuration.dtlsPrivateKeyFile = optarg;

				break;
			}

			// Invalid option.
			case '?':
			{
				if (std::isprint(optopt) != 0)
				{
					MS_THROW_TYPE_ERROR("invalid option '-%c'", static_cast<char>(optopt));
				}
				else
				{
					MS_THROW_TYPE_ERROR("unknown long option given as argument");
				}
			}

			// Valid option, but it requires an argument that is not given.
			case ':':
			{
				MS_THROW_TYPE_ERROR("option '%c' requires an argument", static_cast<char>(optopt));
			}

			// This should never happen.
			default:
			{
				MS_THROW_TYPE_ERROR("'default' should never happen");
			}
		}
	}

	// Post configuration.

	// Set `logTags`.
	if (!logTags.empty())
	{
		Settings::SetLogTags(logTags);
	}

	// Validate RTC ports.
	if (Settings::configuration.rtcMinPort == 0)
	{
		MS_THROW_TYPE_ERROR("rtcMinPort cannot be 0");
	}

	if (Settings::configuration.rtcMaxPort < Settings::configuration.rtcMinPort)
	{
		MS_THROW_TYPE_ERROR("rtcMaxPort cannot be less than rtcMinPort");
	}

	// Set DTLS certificate files (if provided).
	Settings::SetDtlsCertificateAndPrivateKeyFiles();
}

void Settings::SetLogLevel(std::string& level)
{
	MS_TRACE();

	// Lowcase given level.
	Utils::String::ToLowerCase(level);

	const auto it = Settings::String2LogLevel.find(level);

	if (it == Settings::String2LogLevel.end())
	{
		MS_THROW_TYPE_ERROR("invalid value '%s' for logLevel", level.c_str());
	}

	const auto& [levelString, logLevel] = *it;

	Settings::configuration.logLevel = logLevel;
}

void Settings::SetLogTags(const std::vector<std::string>& tags)
{
	MS_TRACE();

	// Reset `logTags`.
	LogTags logTags;

	for (const auto& tag : tags)
	{
		if (tag == "info")
		{
			logTags.info = true;
		}
		else if (tag == "ice")
		{
			logTags.ice = true;
		}
		else if (tag == "dtls")
		{
			logTags.dtls = true;
		}
		else if (tag == "rtp")
		{
			logTags.rtp = true;
		}
		else if (tag == "srtp")
		{
			logTags.srtp = true;
		}
		else if (tag == "rtcp")
		{
			logTags.rtcp = true;
		}
		else if (tag == "rtx")
		{
			logTags.rtx = true;
		}
		else if (tag == "bwe")
		{
			logTags.bwe = true;
		}
		else if (tag == "score")
		{
			logTags.score = true;
		}
		else if (tag == "simulcast")
		{
			logTags.simulcast = true;
		}
		else if (tag == "svc")
		{
			logTags.svc = true;
		}
		else if (tag == "codec")
		{
			logTags.codec = true;
		}
		else if (tag == "sctp")
		{
			logTags.sctp = true;
		}
		else if (tag == "message")
		{
			logTags.message = true;
		}
	}

	Settings::configuration.logTags = logTags;
}

void Settings::PrintConfiguration()
{
	MS_TRACE();

	std::vector<std::string> logTags;
	std::ostringstream logTagsStream;

	if (Settings::configuration.logTags.info)
	{
		logTags.emplace_back("info");
	}
	if (Settings::configuration.logTags.ice)
	{
		logTags.emplace_back("ice");
	}
	if (Settings::configuration.logTags.dtls)
	{
		logTags.emplace_back("dtls");
	}
	if (Settings::configuration.logTags.rtp)
	{
		logTags.emplace_back("rtp");
	}
	if (Settings::configuration.logTags.srtp)
	{
		logTags.emplace_back("srtp");
	}
	if (Settings::configuration.logTags.rtcp)
	{
		logTags.emplace_back("rtcp");
	}
	if (Settings::configuration.logTags.rtx)
	{
		logTags.emplace_back("rtx");
	}
	if (Settings::configuration.logTags.bwe)
	{
		logTags.emplace_back("bwe");
	}
	if (Settings::configuration.logTags.score)
	{
		logTags.emplace_back("score");
	}
	if (Settings::configuration.logTags.simulcast)
	{
		logTags.emplace_back("simulcast");
	}
	if (Settings::configuration.logTags.svc)
	{
		logTags.emplace_back("svc");
	}
	if (Settings::configuration.logTags.codec)
	{
		logTags.emplace_back("codec");
	}
	if (Settings::configuration.logTags.sctp)
	{
		logTags.emplace_back("sctp");
	}
	if (Settings::configuration.logTags.message)
	{
		logTags.emplace_back("message");
	}

	if (!logTags.empty())
	{
		std::ranges::copy(
		  logTags.begin(), logTags.end() - 1, std::ostream_iterator<std::string>(logTagsStream, ","));
		logTagsStream << logTags.back();
	}

	MS_DEBUG_TAG(info, "<configuration>");

	MS_DEBUG_TAG(
	  info, "  logLevel: %s", Settings::LogLevel2String.at(Settings::configuration.logLevel).c_str());
	MS_DEBUG_TAG(info, "  logTags: %s", logTagsStream.str().c_str());
	MS_DEBUG_TAG(info, "  rtcMinPort: %" PRIu16, Settings::configuration.rtcMinPort);
	MS_DEBUG_TAG(info, "  rtcMaxPort: %" PRIu16, Settings::configuration.rtcMaxPort);

	if (!Settings::configuration.dtlsCertificateFile.empty())
	{
		MS_DEBUG_TAG(
		  info, "  dtlsCertificateFile: %s", Settings::configuration.dtlsCertificateFile.c_str());
		MS_DEBUG_TAG(info, "  dtlsPrivateKeyFile: %s", Settings::configuration.dtlsPrivateKeyFile.c_str());
	}

	MS_DEBUG_TAG(info, "</configuration>");
}

void Settings::HandleRequest(Channel::ChannelRequest* request)
{
	MS_TRACE();

	// NOTE: We want a switch here, as in every other request handler.
	// NOLINTNEXTLINE(readability-trivial-switch)
	switch (request->method)
	{
		case Channel::ChannelRequest::Method::WORKER_UPDATE_SETTINGS:
		{
			const auto* const body = request->data->body_as<FBS::Worker::UpdateSettingsRequest>();

			if (flatbuffers::IsFieldPresent(body, FBS::Worker::UpdateSettingsRequest::VT_LOGLEVEL))
			{
				std::string logLevel = body->logLevel()->str();

				// This may throw.
				Settings::SetLogLevel(logLevel);
			}

			// Update `logTags` if requested.
			if (flatbuffers::IsFieldPresent(body, FBS::Worker::UpdateSettingsRequest::VT_LOGTAGS))
			{
				std::vector<std::string> logTags;

				for (const auto& logTag : *body->logTags())
				{
					logTags.push_back(logTag->str());
				}

				Settings::SetLogTags(logTags);
			}

			// Print the new effective configuration.
			Settings::PrintConfiguration();

			request->Accept();

			break;
		}

		default:
		{
			MS_THROW_ERROR("unknown method '%s'", request->methodCStr);
		}
	}
}

void Settings::SetDtlsCertificateAndPrivateKeyFiles()
{
	MS_TRACE();

	if (
	  !Settings::configuration.dtlsCertificateFile.empty() &&
	  Settings::configuration.dtlsPrivateKeyFile.empty())
	{
		MS_THROW_TYPE_ERROR("missing dtlsPrivateKeyFile");
	}
	else if (
	  Settings::configuration.dtlsCertificateFile.empty() &&
	  !Settings::configuration.dtlsPrivateKeyFile.empty())
	{
		MS_THROW_TYPE_ERROR("missing dtlsCertificateFile");
	}
	else if (
	  Settings::configuration.dtlsCertificateFile.empty() &&
	  Settings::configuration.dtlsPrivateKeyFile.empty())
	{
		return;
	}

	const auto& dtlsCertificateFile = Settings::configuration.dtlsCertificateFile;
	const auto& dtlsPrivateKeyFile  = Settings::configuration.dtlsPrivateKeyFile;

	try
	{
		Utils::File::CheckFile(dtlsCertificateFile.c_str());
	}
	catch (const MediaSoupError& error)
	{
		MS_THROW_TYPE_ERROR("dtlsCertificateFile: %s", error.what());
	}

	try
	{
		Utils::File::CheckFile(dtlsPrivateKeyFile.c_str());
	}
	catch (const MediaSoupError& error)
	{
		MS_THROW_TYPE_ERROR("dtlsPrivateKeyFile: %s", error.what());
	}
}
