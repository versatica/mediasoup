#define MS_CLASS "RTC::RTP::Parameters"
// #define MS_LOG_DEV_LEVEL 3

#include "Logger.hpp"
#include "RTC/RTP/rtpDictionaries.hpp"
#include <array>
#include <charconv> // std::to_chars()

namespace RTC
{
	namespace RTP
	{
		/* Instance methods. */

		std::vector<flatbuffers::Offset<FBS::RtpParameters::Parameter>> Parameters::FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder) const
		{
			MS_TRACE();

			std::vector<flatbuffers::Offset<FBS::RtpParameters::Parameter>> parameters;

			for (const auto& [key, value] : this->mapKeyValues)
			{
				switch (value.type)
				{
					case Value::Type::INTEGER:
					{
						const auto valueOffset = FBS::RtpParameters::CreateInteger32(builder, value.integerValue);

						parameters.emplace_back(
						  FBS::RtpParameters::CreateParameterDirect(
						    builder, key.c_str(), FBS::RtpParameters::Value::Integer32, valueOffset.Union()));

						break;
					}

					case Value::Type::DOUBLE:
					{
						const auto valueOffset = FBS::RtpParameters::CreateDouble(builder, value.doubleValue);

						parameters.emplace_back(
						  FBS::RtpParameters::CreateParameterDirect(
						    builder, key.c_str(), FBS::RtpParameters::Value::Double, valueOffset.Union()));

						break;
					}

					case Value::Type::STRING:
					{
						const auto valueOffset =
						  FBS::RtpParameters::CreateStringDirect(builder, value.stringValue.c_str());

						parameters.emplace_back(
						  FBS::RtpParameters::CreateParameterDirect(
						    builder, key.c_str(), FBS::RtpParameters::Value::String, valueOffset.Union()));

						break;
					}
				}
			}

			return parameters;
		}

		void Parameters::Set(
		  const flatbuffers::Vector<flatbuffers::Offset<FBS::RtpParameters::Parameter>>* data)
		{
			MS_TRACE();

			for (const auto* parameter : *data)
			{
				const auto key = parameter->name()->str();

				switch (parameter->value_type())
				{
					case FBS::RtpParameters::Value::Integer32:
					{
						this->mapKeyValues.emplace(key, Value(parameter->value_as_Integer32()->value()));

						break;
					}

					case FBS::RtpParameters::Value::Double:
					{
						this->mapKeyValues.emplace(key, Value(parameter->value_as_Double()->value()));

						break;
					}

					case FBS::RtpParameters::Value::String:
					{
						this->mapKeyValues.emplace(key, Value(parameter->value_as_String()->value()->str()));

						break;
					}

					default:; // Just ignore other value types.
				}
			}
		}

		bool Parameters::HasInteger(const std::string& key) const
		{
			MS_TRACE();

			const auto it = this->mapKeyValues.find(key);

			if (it == this->mapKeyValues.end())
			{
				return false;
			}

			const auto& value = it->second;

			return value.type == Value::Type::INTEGER;
		}

		bool Parameters::HasZeroOrPositiveInteger(const std::string& key) const
		{
			MS_TRACE();

			const auto it = this->mapKeyValues.find(key);

			if (it == this->mapKeyValues.end())
			{
				return false;
			}

			const auto& value = it->second;

			return value.type == Value::Type::INTEGER && value.integerValue >= 0;
		}

		bool Parameters::HasDouble(const std::string& key) const
		{
			MS_TRACE();

			const auto it = this->mapKeyValues.find(key);

			if (it == this->mapKeyValues.end())
			{
				return false;
			}

			const auto& value = it->second;

			return value.type == Value::Type::DOUBLE;
		}

		bool Parameters::HasString(const std::string& key) const
		{
			MS_TRACE();

			const auto it = this->mapKeyValues.find(key);

			if (it == this->mapKeyValues.end())
			{
				return false;
			}

			const auto& value = it->second;

			return value.type == Value::Type::STRING;
		}

		int32_t Parameters::GetInteger(const std::string& key) const
		{
			MS_TRACE();

			const auto it = this->mapKeyValues.find(key);

			MS_ASSERT(it != this->mapKeyValues.end(), "key does not exist [key:%s]", key.c_str());

			const auto& value = it->second;

			return value.integerValue;
		}

		double Parameters::GetDouble(const std::string& key) const
		{
			MS_TRACE();

			const auto it = this->mapKeyValues.find(key);

			MS_ASSERT(it != this->mapKeyValues.end(), "key does not exist [key:%s]", key.c_str());

			const auto& value = it->second;

			return value.doubleValue;
		}

		const std::string& Parameters::GetString(const std::string& key) const
		{
			MS_TRACE();

			const auto it = this->mapKeyValues.find(key);

			MS_ASSERT(it != this->mapKeyValues.end(), "key does not exist [key:%s]", key.c_str());

			const auto& value = it->second;

			return value.stringValue;
		}

		std::string Parameters::Stringify() const
		{
			MS_TRACE();

			std::string str;

			for (const auto& [key, value] : this->mapKeyValues)
			{
				if (!str.empty())
				{
					str += ';';
				}

				str += key;
				str += '=';

				switch (value.type)
				{
					case Value::Type::INTEGER:
					{
						str += std::to_string(value.integerValue);

						break;
					}

					case Value::Type::DOUBLE:
					{
						// The shortest representation of a double takes 24 characters at most.
						std::array<char, 32> buffer{};

						const auto result =
						  std::to_chars(buffer.data(), buffer.data() + buffer.size(), value.doubleValue);

						str.append(buffer.data(), result.ptr);

						break;
					}

					case Value::Type::STRING:
					{
						str += value.stringValue;

						break;
					}
				}
			}

			return str;
		}
	} // namespace RTP
} // namespace RTC
