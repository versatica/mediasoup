#ifndef MS_RTC_ICE_ICE_TYPES_HPP
#define MS_RTC_ICE_ICE_TYPES_HPP

#include "common.hpp"
#include <string_view>

namespace RTC
{
	namespace ICE
	{
		namespace Types
		{
			enum class IceState : uint8_t
			{
				NEW = 1,
				CONNECTED,
				COMPLETED,
				DISCONNECTED
			};

			constexpr std::string_view IceStateToString(IceState iceState)
			{
				switch (iceState)
				{
					case IceState::NEW:
					{
						return "new";
					}

					case IceState::CONNECTED:
					{
						return "connected";
					}

					case IceState::COMPLETED:
					{
						return "completed";
					}

					case IceState::DISCONNECTED:
					{
						return "disconnected";
					}

						NO_DEFAULT();
				}
			}

			enum class IceRole : uint8_t
			{
				CONTROLLED = 1,
				CONTROLLING
			};

			enum class IceCandidateType : uint8_t
			{
				HOST = 1
			};

			enum class IceCandidateTcpType : uint8_t
			{
				PASSIVE = 1
			};
		} // namespace Types
	} // namespace ICE
} // namespace RTC

#endif
