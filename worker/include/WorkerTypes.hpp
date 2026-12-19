#ifndef MS_WORKER_TYPES_HPP
#define MS_WORKER_TYPES_HPP

#include "common.hpp"
#include <string_view>

namespace Types
{
	enum class LogLevel : uint8_t
	{
		LOG_DEBUG = 3,
		LOG_WARN  = 2,
		LOG_ERROR = 1,
		LOG_NONE  = 0
	};

	constexpr std::string_view LogLevelToString(LogLevel logLevel)
	{
		switch (logLevel)
		{
			case LogLevel::LOG_DEBUG:
			{
				return "debug";
			}

			case LogLevel::LOG_WARN:
			{
				return "warn";
			}

			case LogLevel::LOG_ERROR:
			{
				return "error";
			}

			case LogLevel::LOG_NONE:
			{
				return "none";
			}

				NO_DEFAULT();
		}
	}

	constexpr std::optional<LogLevel> LogLevelFromString(std::string_view logLevelStringView)
	{
		if (logLevelStringView == "debug")
		{
			return LogLevel::LOG_DEBUG;
		}
		else if (logLevelStringView == "warn")
		{
			return LogLevel::LOG_WARN;
		}
		else if (logLevelStringView == "error")
		{
			return LogLevel::LOG_ERROR;
		}
		else if (logLevelStringView == "none")
		{
			return LogLevel::LOG_NONE;
		}
		else
		{
			return std::nullopt;
		}
	}

	struct LogTags
	{
		bool info{ false };
		bool ice{ false };
		bool dtls{ false };
		bool rtp{ false };
		bool srtp{ false };
		bool rtcp{ false };
		bool rtx{ false };
		bool bwe{ false };
		bool score{ false };
		bool simulcast{ false };
		bool svc{ false };
		bool codec{ false };
		bool sctp{ false };
		bool message{ false };
	};
} // namespace Types

#endif
