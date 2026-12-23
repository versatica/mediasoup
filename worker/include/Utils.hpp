#ifndef MS_UTILS_HPP
#define MS_UTILS_HPP

#include "common.hpp"
#include "RTC/Consts.hpp"
#include <openssl/evp.h>
#include <array>
#include <cctype>  // std::tolower()
#include <cmath>   // std::round()
#include <cstring> // std::memcmp(), std::memcpy(), std::memset(), std::strerror()
#include <limits>  // std::numeric_limits
#include <random>  // std::mt19937_64, std::uniform_int_distribution, std::random_device
#include <string>
#include <type_traits> // std::is_same_v, std::is_unsigned_v
#ifdef _WIN32
#include <ws2ipdef.h>
// https://stackoverflow.com/a/24550632/2085408
#include <intrin.h>
#define __builtin_popcount __popcnt
#endif

namespace Utils
{
	class IP
	{
	public:
		static int GetFamily(const std::string& ip);

		static void GetAddressInfo(const sockaddr* addr, int& family, std::string& ip, uint16_t& port);

		static size_t GetAddressLen(const sockaddr* addr);

		static bool CompareAddresses(const sockaddr* addr1, const sockaddr* addr2)
		{
			// Compare family.
			if (
			  addr1->sa_family != addr2->sa_family ||
			  (addr1->sa_family != AF_INET && addr1->sa_family != AF_INET6) ||
			  (addr2->sa_family != AF_INET && addr2->sa_family != AF_INET6))
			{
				return false;
			}

			// Compare port.
			if (
			  reinterpret_cast<const sockaddr_in*>(addr1)->sin_port !=
			  reinterpret_cast<const sockaddr_in*>(addr2)->sin_port)
			{
				return false;
			}

			// Compare IP.
			switch (addr1->sa_family)
			{
				case AF_INET:
				{
					return (
					  reinterpret_cast<const sockaddr_in*>(addr1)->sin_addr.s_addr ==
					  reinterpret_cast<const sockaddr_in*>(addr2)->sin_addr.s_addr);
				}

				case AF_INET6:
				{
					return (
					  std::memcmp(
					    std::addressof(reinterpret_cast<const sockaddr_in6*>(addr1)->sin6_addr),
					    std::addressof(reinterpret_cast<const sockaddr_in6*>(addr2)->sin6_addr),
					    16) == 0);
				}

				default:
				{
					return false;
				}
			}
		}

		static sockaddr_storage CopyAddress(const sockaddr* addr)
		{
			sockaddr_storage copiedAddr{};

			switch (addr->sa_family)
			{
				case AF_INET:
				{
					std::memcpy(std::addressof(copiedAddr), addr, sizeof(sockaddr_in));

					break;
				}

				case AF_INET6:
				{
					std::memcpy(std::addressof(copiedAddr), addr, sizeof(sockaddr_in6));

					break;
				}

				default:;
			}

			return copiedAddr;
		}

		static std::string NormalizeIp(std::string& ip);
	};

	class File
	{
	public:
		static void CheckFile(const char* file);
	};

	class Byte
	{
	public:
		// Getters get values in Host Byte Order and setters set them in Network Byte Order.

		static uint8_t Get1Byte(const uint8_t* data, size_t i)
		{
			return data[i];
		}

		static uint16_t Get2Bytes(const uint8_t* data, size_t i)
		{
			return static_cast<uint16_t>(uint32_t{ data[i + 1] } | uint32_t{ data[i] } << 8);
		}

		static uint32_t Get3Bytes(const uint8_t* data, size_t i)
		{
			return uint32_t{ data[i + 2] } | uint32_t{ data[i + 1] } << 8 | uint32_t{ data[i] } << 16;
		}

		static int32_t Get3BytesSigned(const uint8_t* data, size_t i)
		{
			const uint8_t byte2 = data[i]; // The most significant byte.
			const uint8_t byte1 = data[i + 1];
			const uint8_t byte0 = data[i + 2]; // The less significant byte.

			// Check bit 7 (sign).
			const uint8_t extension = byte2 & 0b10000000 ? 0b11111111 : 0b00000000;

			return static_cast<int32_t>(
			  uint32_t{ byte0 } | (uint32_t{ byte1 } << 8) | (uint32_t{ byte2 } << 16) |
			  (uint32_t{ extension } << 24));
		}

		static uint32_t Get4Bytes(const uint8_t* data, size_t i)
		{
			return uint32_t{ data[i + 3] } | uint32_t{ data[i + 2] } << 8 |
			       uint32_t{ data[i + 1] } << 16 | uint32_t{ data[i] } << 24;
		}

		static uint64_t Get8Bytes(const uint8_t* data, size_t i)
		{
			return uint64_t{ Byte::Get4Bytes(data, i) } << 32 | Byte::Get4Bytes(data, i + 4);
		}

		static void Set1Byte(uint8_t* data, size_t i, uint8_t value)
		{
			data[i] = value;
		}

		static void Set2Bytes(uint8_t* data, size_t i, uint16_t value)
		{
			data[i + 1] = static_cast<uint8_t>(value);
			data[i]     = static_cast<uint8_t>(uint32_t{ value } >> 8);
		}

		static void Set3Bytes(uint8_t* data, size_t i, uint32_t value)
		{
			data[i + 2] = static_cast<uint8_t>(value);
			data[i + 1] = static_cast<uint8_t>(value >> 8);
			data[i]     = static_cast<uint8_t>(value >> 16);
		}

		static void Set3BytesSigned(uint8_t* data, size_t i, int32_t value)
		{
			const auto unsignedValue = static_cast<uint32_t>(value);

			data[i + 2] = static_cast<uint8_t>(unsignedValue);
			data[i + 1] = static_cast<uint8_t>(unsignedValue >> 8);
			data[i]     = static_cast<uint8_t>(unsignedValue >> 16);
		}

		static void Set4Bytes(uint8_t* data, size_t i, uint32_t value)
		{
			data[i + 3] = static_cast<uint8_t>(value);
			data[i + 2] = static_cast<uint8_t>(value >> 8);
			data[i + 1] = static_cast<uint8_t>(value >> 16);
			data[i]     = static_cast<uint8_t>(value >> 24);
		}

		static void Set8Bytes(uint8_t* data, size_t i, uint64_t value)
		{
			data[i + 7] = static_cast<uint8_t>(value);
			data[i + 6] = static_cast<uint8_t>(value >> 8);
			data[i + 5] = static_cast<uint8_t>(value >> 16);
			data[i + 4] = static_cast<uint8_t>(value >> 24);
			data[i + 3] = static_cast<uint8_t>(value >> 32);
			data[i + 2] = static_cast<uint8_t>(value >> 40);
			data[i + 1] = static_cast<uint8_t>(value >> 48);
			data[i]     = static_cast<uint8_t>(value >> 56);
		}

		template<typename T>
		static bool IsPaddedTo4Bytes(T size) requires std::is_unsigned_v<T>
		{
			return (size & 0x03) == 0;
		}

		template<typename T>
		static bool IsPaddedTo8Bytes(T size) requires std::is_unsigned_v<T>
		{
			return (size & 0x07) == 0;
		}

		template<typename T>
		static T PadTo4Bytes(T size) requires std::is_unsigned_v<T>
		{
			return static_cast<T>((uint64_t{ size } + 3) & ~uint64_t{ 0x03 });
		}

		template<typename T>
		static T PadDownTo4Bytes(T size) requires std::is_unsigned_v<T>
		{
			return static_cast<T>(uint64_t{ size } & ~uint64_t{ 0x03 });
		}

		template<typename T>
		static T PadTo8Bytes(T size) requires std::is_unsigned_v<T>
		{
			return static_cast<T>((uint64_t{ size } + 7) & ~uint64_t{ 0x07 });
		}
	};

	class Bits
	{
	public:
		static size_t CountSetBits(uint16_t mask);

		/**
		 * Value of the bit at the given offset, counting from the most significant
		 * bit of the first byte.
		 */
		static uint8_t GetBitAt(const uint8_t* data, size_t len, uint32_t offset);
	};

	class Crypto
	{
	private:
		/**
		 * Number of input bytes consumed per iteration of the slice-by-8 loop.
		 */
		static constexpr size_t CrcSlices{ 8 };

	private:
		using CrcTables = std::array<std::array<uint32_t, 256>, CrcSlices>;

	public:
		static void ClassInit();

		static void ClassDestroy();

		template<typename T>
		static T GetRandomUInt(T min, T max)
		{
			static_assert(
			  std::is_same_v<T, uint16_t> || std::is_same_v<T, uint32_t> || std::is_same_v<T, uint64_t> ||
			    std::is_same_v<T, size_t>,
			  "T must be uint16_t, uint32_t, uint64_t, size_t");

			std::uniform_int_distribution<T> dist(min, max);

			return dist(Crypto::rng);
		}

		static std::string GetRandomString(size_t len);

		static uint32_t GetCRC32(const uint8_t* data, size_t size);

		static uint32_t GetCRC32c(const uint8_t* data, size_t size);

		static const uint8_t* GetHmacSha1(const char* key, size_t keyLen, const uint8_t* data, size_t len);

		static void WriteRandomBytes(uint8_t* buffer, size_t len);

		static void HashCombine(size_t& seed, size_t value)
		{
			// The implementation is the same as `boost::hash_combine()`.
			seed ^= value + 0x9e3779b9 + (seed << 6) + (seed >> 2);
		}

	private:
		static constexpr CrcTables GenerateCrcTables(uint32_t polynomial) noexcept;

		static uint32_t ReadLe32(const uint8_t* data);

		static uint32_t ComputeCrc(const CrcTables& tables, const uint8_t* data, size_t size);

	private:
		static thread_local std::mt19937_64 rng;
		static thread_local EVP_MAC* mac;
		static thread_local EVP_MAC_CTX* hmacSha1Ctx;
		static thread_local uint8_t hmacSha1Buffer[];
		static const CrcTables Crc32Tables;
		static const CrcTables Crc32cTables;
	};

	class String
	{
	public:
		static void ToLowerCase(std::string& str)
		{
			std::ranges::transform(
			  str,
			  str.begin(),
			  [](unsigned char c) -> char
			  {
				  return static_cast<char>(std::tolower(c));
			  });
		}

		static std::string Base64Encode(const uint8_t* data, size_t len);

		static std::string Base64Encode(const std::string& str);

		static uint8_t* Base64Decode(const uint8_t* data, size_t len, size_t& outLen);

		static uint8_t* Base64Decode(const std::string& str, size_t& outLen);
	};

	class Number
	{
	public:
		/**
		 * Highest value that fits in `length` bits of `T`, or in every bit of `T`
		 * when `length` is 0 or wider than `T` itself.
		 */
		template<typename T>
		static constexpr T MaxValue(uint8_t length)
		{
			static_assert(
			  std::is_same_v<T, uint8_t> || std::is_same_v<T, uint16_t> || std::is_same_v<T, uint32_t> ||
			    std::is_same_v<T, uint64_t>,
			  "T must be uint8_t, uint16_t, uint32_t or uint64_t");

			// NOTE: Lengths that take every bit of T are told apart rather than
			// shifted, since shifting T by its own width is undefined.
			return length == 0 || length >= std::numeric_limits<T>::digits
			         ? std::numeric_limits<T>::max()
							 : static_cast<T>((uint64_t{ 1 } << length) - 1);
		}

		/**
		 * Whether `lhs` is higher than `rhs` in a space wrapping at `maxValue`, for
		 * callers that only know where it wraps at runtime.
		 */
		template<typename T>
		static bool IsHigherThan(T lhs, T rhs, T maxValue)
		{
			static_assert(
			  std::is_same_v<T, uint8_t> || std::is_same_v<T, uint16_t> || std::is_same_v<T, uint32_t> ||
			    std::is_same_v<T, uint64_t>,
			  "T must be uint8_t, uint16_t, uint32_t or uint64_t");

			lhs &= maxValue;
			rhs &= maxValue;

			return ((lhs > rhs) && (lhs - rhs <= maxValue / 2)) ||
			       ((rhs > lhs) && (rhs - lhs > maxValue / 2));
		}

		/**
		 * Whether `lhs` is lower than `rhs` in a space wrapping at `maxValue`, for
		 * callers that only know where it wraps at runtime.
		 */
		template<typename T>
		static bool IsLowerThan(T lhs, T rhs, T maxValue)
		{
			static_assert(
			  std::is_same_v<T, uint8_t> || std::is_same_v<T, uint16_t> || std::is_same_v<T, uint32_t> ||
			    std::is_same_v<T, uint64_t>,
			  "T must be uint8_t, uint16_t, uint32_t or uint64_t");

			lhs &= maxValue;
			rhs &= maxValue;

			return ((rhs > lhs) && (rhs - lhs <= maxValue / 2)) ||
			       ((lhs > rhs) && (lhs - rhs > maxValue / 2));
		}

		/**
		 * `T` is the base type (`uint16_t`, `uint32_t`, ...).
		 * `N` is the max number of bits used in `T`.
		 */
		template<typename T, uint8_t N = 0>
		static bool IsEqualThan(T lhs, T rhs)
		{
			static_assert(
			  std::is_same_v<T, uint8_t> || std::is_same_v<T, uint16_t> || std::is_same_v<T, uint32_t> ||
			    std::is_same_v<T, uint64_t>,
			  "T must be uint8_t, uint16_t, uint32_t or uint64_t");

			constexpr T Max = MaxValue<T>(N);

			lhs &= Max;
			rhs &= Max;

			return (lhs == rhs);
		}

		/**
		 * `T` is the base type (`uint16_t`, `uint32_t`, ...).
		 * `N` is the max number of bits used in `T`.
		 */
		template<typename T, uint8_t N = 0>
		static bool IsHigherThan(T lhs, T rhs)
		{
			static_assert(
			  std::is_same_v<T, uint8_t> || std::is_same_v<T, uint16_t> || std::is_same_v<T, uint32_t> ||
			    std::is_same_v<T, uint64_t>,
			  "T must be uint8_t, uint16_t, uint32_t or uint64_t");

			return IsHigherThan<T>(lhs, rhs, MaxValue<T>(N));
		}

		/**
		 * `T` is the base type (`uint16_t`, `uint32_t`, ...).
		 * `N` is the max number of bits used in `T`.
		 */
		template<typename T, uint8_t N = 0>
		static bool IsLowerThan(T lhs, T rhs)
		{
			static_assert(
			  std::is_same_v<T, uint8_t> || std::is_same_v<T, uint16_t> || std::is_same_v<T, uint32_t> ||
			    std::is_same_v<T, uint64_t>,
			  "T must be uint8_t, uint16_t, uint32_t or uint64_t");

			return IsLowerThan<T>(lhs, rhs, MaxValue<T>(N));
		}

		/**
		 * `T` is the base type (`uint16_t`, `uint32_t`, ...).
		 * `N` is the max number of bits used in `T`.
		 */
		template<typename T, uint8_t N = 0>
		static bool IsHigherOrEqualThan(T lhs, T rhs)
		{
			static_assert(
			  std::is_same_v<T, uint8_t> || std::is_same_v<T, uint16_t> || std::is_same_v<T, uint32_t> ||
			    std::is_same_v<T, uint64_t>,
			  "T must be uint8_t, uint16_t, uint32_t or uint64_t");

			constexpr T Max = MaxValue<T>(N);

			lhs &= Max;
			rhs &= Max;

			return (lhs == rhs) || ((lhs > rhs) && (lhs - rhs <= Max / 2)) ||
			       ((rhs > lhs) && (rhs - lhs > Max / 2));
		}

		/**
		 * `T` is the base type (`uint16_t`, `uint32_t`, ...).
		 * `N` is the max number of bits used in `T`.
		 */
		template<typename T, uint8_t N = 0>
		static bool IsLowerOrEqualThan(T lhs, T rhs)
		{
			static_assert(
			  std::is_same_v<T, uint8_t> || std::is_same_v<T, uint16_t> || std::is_same_v<T, uint32_t> ||
			    std::is_same_v<T, uint64_t>,
			  "T must be uint8_t, uint16_t, uint32_t or uint64_t");

			constexpr T Max = MaxValue<T>(N);

			lhs &= Max;
			rhs &= Max;

			return (lhs == rhs) || ((rhs > lhs) && (rhs - lhs <= Max / 2)) ||
			       ((lhs > rhs) && (lhs - rhs > Max / 2));
		}

		/**
		 * Calculates the forward difference between two wrapping numbers.
		 *
		 * Example:
		 * ```c++
		 * uint8_t x = 253;
		 * uint8_t y = 2;
		 *
		 * ForwardDiff(x, y) == 5
		 * ```
		 *
		 *   252   253   254   255    0     1     2     3
		 * #################################################
		 * |     |  x  |     |     |     |     |  y  |     |
		 * #################################################
		 *          |----->----->----->----->----->
		 *
		 * ForwardDiff(y, x) == 251
		 *
		 *   252   253   254   255    0     1     2     3
		 * #################################################
		 * |     |  x  |     |     |     |     |  y  |     |
		 * #################################################
		 * -->----->                              |----->---
		 *
		 * If `M` > 0 then wrapping occurs at `M`, if `M` == 0 then wrapping occurs
		 * at the largest value representable by `T`.
		 */
		template<typename T, T M>
		static T ForwardDiff(T a, T b) requires(M > 0)
		{
			static_assert(std::is_unsigned_v<T>, "type must be an unsigned integer");

			return static_cast<T>(ForwardDiff(static_cast<uint64_t>(a), static_cast<uint64_t>(b), M));
		}

		template<typename T, T M>
		static T ForwardDiff(T a, T b) requires(M == 0)
		{
			static_assert(std::is_unsigned_v<T>, "type must be an unsigned integer");

			return b - a;
		}

		template<typename T>
		static T ForwardDiff(T a, T b)
		{
			return ForwardDiff<T, 0>(a, b);
		}

		static uint64_t ForwardDiff(uint64_t a, uint64_t b, uint64_t max);

		/**
		 * Calculates the reverse difference between two wrapping numbers.
		 *
		 * Example:
		 * ```c++
		 * uint8_t x = 253;
		 * uint8_t y = 2;
		 *
		 * ReverseDiff(y, x) == 5
		 *
		 *   252   253   254   255    0     1     2     3
		 * #################################################
		 * |     |  x  |     |     |     |     |  y  |     |
		 * #################################################
		 *          <-----<-----<-----<-----<-----|
		 *
		 * ReverseDiff(x, y) == 251
		 *
		 *   252   253   254   255    0     1     2     3
		 * #################################################
		 * |     |  x  |     |     |     |     |  y  |     |
		 * #################################################
		 * ---<-----|                             |<-----<--
		 *
		 * If `M` > 0 then wrapping occurs at `M`, if `M` == 0 then wrapping occurs
		 * at the largest value representable by `T`.
		 */
		template<typename T, T M>
		static T ReverseDiff(T a, T b) requires(M > 0)
		{
			static_assert(std::is_unsigned_v<T>, "type must be an unsigned integer");

			return static_cast<T>(ReverseDiff(static_cast<uint64_t>(a), static_cast<uint64_t>(b), M));
		}

		template<typename T, T M>
		static T ReverseDiff(T a, T b) requires(M == 0)
		{
			static_assert(std::is_unsigned_v<T>, "type must be an unsigned integer");

			return a - b;
		}

		template<typename T>
		static T ReverseDiff(T a, T b)
		{
			return ReverseDiff<T, 0>(a, b);
		}

		static uint64_t ReverseDiff(uint64_t a, uint64_t b, uint64_t max);
	};

	class Time
	{
	private:
		/**
		 * NTP fractional unit.
		 */
		static constexpr uint64_t NtpFractionalUnit{ uint64_t{ 1 } << 32 };
		/**
		 * Lowest round trip time, given to a negative one or to one too small to
		 * be true.
		 */
		static constexpr int64_t MinRttUs{ 1000 };
		/**
		 * Instant from which, in absolute value, the seconds no longer fit in the
		 * 32 bits of the Q32.32 format.
		 */
		static constexpr int64_t OutOfRangeUs{ static_cast<int64_t>(uint64_t{ 1 } << 31) * 1000000 };

	public:
		struct Ntp
		{
			uint32_t seconds;
			uint32_t fractions;
		};

	public:
		/**
		 * Convert microseconds into milliseconds.
		 *
		 * @remarks
		 * - The result is rounded to the nearest millisecond, halves upwards.
		 */
		static int64_t TimeUsToMs(int64_t timeUs)
		{
			// NOTE: The remainder decides the rounding instead of adding half the
			// divisor first, which would overflow for a time close to the maximum.
			// Integer division truncates towards zero, so a negative remainder is
			// walked down to the next whole millisecond for halves to go upwards
			// there too.
			const int64_t quotient  = timeUs / 1000;
			const int64_t remainder = timeUs % 1000;

			if (remainder >= 500)
			{
				return quotient + 1;
			}
			else if (remainder < -500)
			{
				return quotient - 1;
			}
			else
			{
				return quotient;
			}
		}

		/**
		 * Convert microseconds into an NTP timestamp.
		 */
		static Time::Ntp TimeUsToNtp(int64_t timeUs)
		{
			// NOTE: The truncation of the seconds is intended. Seconds are 32 bits wide
			// in NTP, so they wrap every 2^32 seconds since Jan 1, 1900, being Feb 7,
			// 2036 the next time it happens. That is the NTP era and receivers deal with
			// it by doing modular arithmetic, so there is nothing to protect against
			// here.
			return { .seconds   = static_cast<uint32_t>(timeUs / 1000000),
			         .fractions = static_cast<uint32_t>(
				         (static_cast<double>(timeUs % 1000000) / 1000000) * Time::NtpFractionalUnit) };
		}

		/**
		 * Convert an NTP timestamp into microseconds.
		 */
		static int64_t NtpToTimeUs(Time::Ntp ntp)
		{
			return (
			  (static_cast<int64_t>(ntp.seconds) * 1000000) +
			  static_cast<int64_t>(
			    std::round((static_cast<double>(ntp.fractions) * 1000000) / Time::NtpFractionalUnit)));
		}

		/**
		 * Convert a time since the NTP epoch into a time since the Unix epoch, both
		 * in microseconds.
		 */
		static int64_t NtpToEpochUs(int64_t ntpUs)
		{
			return ntpUs - RTC::Consts::UnixNtpOffsetUs;
		}

		/**
		 * Convert an NTP timestamp into its compact NTP representation (the middle
		 * 32 bits of the NTP timestamp, so 1/65536 seconds units).
		 */
		static uint32_t NtpToCompactNtp(Time::Ntp ntp)
		{
			return (ntp.seconds << 16) | (ntp.fractions >> 16);
		}

		/**
		 * Convert an interval in compact NTP representation (the middle 32 bits of an
		 * NTP timestamp, so 1/65536 seconds units) into microseconds.
		 *
		 * @remarks
		 * - The interval is usually the difference between two compact NTP timestamps,
		 *   which wraps around every 65536 seconds. Values above 0x80000000 are hence
		 *   taken as negative intervals rather than as intervals of more than 32768
		 *   seconds.
		 * - The result is rounded to the nearest microsecond, halves upwards.
		 */
		static int64_t CompactNtpIntervalToTimeUs(uint32_t compactNtpInterval)
		{
			auto value = static_cast<int64_t>(compactNtpInterval);

			if (compactNtpInterval > 0x80000000)
			{
				value -= 0x100000000;
			}

			// NOTE: Right shifting a negative value rounds towards negative infinity,
			// so adding half the divisor first rounds to the nearest value.
			// NOLINTNEXTLINE(bugprone-signed-bitwise)
			return ((value * 1000000) + 32768) >> 16;
		}

		/**
		 * Convert a round trip time in compact NTP representation into microseconds.
		 *
		 * @remarks
		 * - A non-monotonic clock can make the round trip time negative, so a negative
		 *   value, as well as one too small to be true, yields 1 millisecond.
		 */
		static int64_t CompactNtpRttToTimeUs(uint32_t compactNtpRtt)
		{
			return std::max(CompactNtpIntervalToTimeUs(compactNtpRtt), Time::MinRttUs);
		}

		/**
		 * Convert microseconds into the 6.18 fixed point seconds of the
		 * 'abs-send-time' RTP header extension, whose resolution is hence 1/262144
		 * of a second.
		 */
		static uint32_t TimeUsToAbsSendTime(int64_t timeUs)
		{
			// Period after which the 24 bits of the field wrap around.
			constexpr int64_t WrapPeriodUs{ 64 * 1000000 };

			// NOTE: Bring the given time into the period first. This keeps the shift
			// below from overflowing, and makes a negative time yield the same value
			// as the positive time it's congruent with rather than a meaningless one.
			const int64_t wrappedUs = ((timeUs % WrapPeriodUs) + WrapPeriodUs) % WrapPeriodUs;

			return static_cast<uint32_t>(((static_cast<uint64_t>(wrappedUs) << 18) + 500000) / 1000000) &
			       0x00FFFFFF;
		}

		/**
		 * Convert microseconds into signed Q32.32 fixed point seconds, which is how the
		 * 'abs-capture-time' RTP header extension encodes its clock offset, being the
		 * capture timestamp itself unsigned instead (UQ32.32).
		 *
		 * @returns No value if the given instant does not fit in the format, whose seconds
		 *   are 32 bits wide.
		 *
		 * @see https://datatracker.ietf.org/doc/html/draft-ietf-avtcore-abs-capture-time-00
		 */
		static std::optional<int64_t> TimeUsToQ32x32(int64_t timeUs)
		{
			if (timeUs >= Time::OutOfRangeUs || timeUs <= -Time::OutOfRangeUs)
			{
				return std::nullopt;
			}

			return static_cast<int64_t>(std::round(
			  static_cast<double>(timeUs) * (static_cast<double>(Time::NtpFractionalUnit) / 1000000)));
		}

		/**
		 * Convert signed Q32.32 fixed point seconds into microseconds.
		 *
		 * @see https://datatracker.ietf.org/doc/html/draft-ietf-avtcore-abs-capture-time-00
		 */
		static int64_t Q32x32ToTimeUs(int64_t q32x32)
		{
			return static_cast<int64_t>(std::round(
			  static_cast<double>(q32x32) * (1000000 / static_cast<double>(Time::NtpFractionalUnit))));
		}
	};

	/**
	 * Reads bits out of its own copy of the given data.
	 *
	 * @remarks
	 * - The copy is what lets a reader outlive the buffer it was built from,
	 *   which it does: a Dependency Descriptor is parsed out of the RTP packet it
	 *   came in, and then read again on every retransmission of that packet, long
	 *   after the receive buffer it was in has been reused.
	 */
	class BitReader
	{
	public:
		BitReader(const uint8_t* data, size_t len);

		~BitReader() = default;

		const uint8_t* GetData() const;

		size_t GetLength() const;

		uint32_t GetOffset() const;

		uint8_t GetBit();

		uint32_t GetBits(size_t count);

		uint32_t GetLeftBits() const;

		std::optional<uint32_t> ReadNs(uint32_t n);

		void SkipBits(size_t count);

	private:
		uint8_t data[RTC::Consts::TwoByteRtpExtensionMaxLength];
		const uint32_t len;
		uint32_t offset{ 0 };
	};

	/**
	 * Appends bits into a buffer that the caller has zeroed.
	 *
	 * @remarks
	 * - Unlike `BitReader`, this doesn't read, doesn't own the buffer and cannot
	 *   reset it, so whatever is being rewritten can never be its own
	 *   destination. That's what makes it possible to copy over bits that are
	 *   not parsed, via `PutBitRange()`.
	 */
	class BitWriter
	{
	public:
		BitWriter(uint8_t* data, size_t len);

		~BitWriter() = default;

		uint32_t GetOffset() const;

		void PutBit(uint8_t bit);

		void PutBits(uint32_t count, uint32_t bits);

		/**
		 * Appends the bits of `src`, of `len` bytes, in the range [`from`, `to`).
		 */
		void PutBitRange(const uint8_t* src, size_t len, uint32_t from, uint32_t to);

	private:
		uint8_t* const data;
		const size_t len;
		uint32_t offset{ 0 };
	};

} // namespace Utils

#endif
