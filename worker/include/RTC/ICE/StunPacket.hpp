#ifndef MS_RTC_ICE_STUN_PACKET_HPP
#define MS_RTC_ICE_STUN_PACKET_HPP

#include "common.hpp"
#include "RTC/Serializable.hpp"
#include "Utils.hpp"
#include <ankerl/unordered_dense.h>
#include <string_view>

namespace RTC
{
	namespace ICE
	{
		/**
		 * STUN Packet.
		 *
		 * @see RFC 5389.
		 * @see RFC 8445.
		 */
		class StunPacket : public Serializable
		{
		public:
			static constexpr size_t FixedHeaderLength{ 20 };
			static constexpr size_t TransactionIdLength{ 12 };
			static constexpr size_t UsernameAttributeMaxLength{ 512 };
			static constexpr size_t XorMappedAddressIPv4Length{ 8 };
			static constexpr size_t XorMappedAddressIPv6Length{ 20 };
			static constexpr size_t SoftwareAttributeMaxLength{ 763 };
			static constexpr size_t ErrorCodeReasonPhraseMaxLength{ 763 };
			static constexpr size_t MessageIntegrityAttributeLength{ 20 };
			static constexpr size_t FingerprintAttributeLength{ 4 };

		public:
			/**
			 * STUN Message Header.
			 *
			 * @see RFC 5389 section 6.
			 *
			 *  0                   1                   2                   3
			 *  0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
			 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
			 * |0 0|     STUN Message Type     |         Message Length        |
			 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
			 * |                         Magic Cookie                          |
			 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
			 * |                                                               |
			 * |                     Transaction ID (96 bits)                  |
			 * |                                                               |
			 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
			 */

			/**
			 * The STUN Message Type field is decomposed further into the following
			 * structure:
			 *
			 *  0                 1
			 *  2  3  4 5 6 7 8 9 0 1 2 3 4 5
			 * +--+--+-+-+-+-+-+-+-+-+-+-+-+-+
			 * |M |M |M|M|M|C|M|M|M|C|M|M|M|M|
			 * |11|10|9|8|7|1|6|5|4|0|3|2|1|0|
			 * +--+--+-+-+-+-+-+-+-+-+-+-+-+-+
			 *
			 * Here the bits in the message type field are shown as most significant
			 * (M11) through least significant (M0).  M11 through M0 represent a
			 * 12-bit encoding of the method.  C1 and C0 represent a 2-bit encoding
			 * of the class.
			 */

			/**
			 * STUN Attributes.
			 *
			 * After the STUN message header are zero or more attributes. Each
			 * attribute MUST be TLV encoded, with a 16-bit type, 16-bit length, and
			 * value. Each STUN attribute MUST end on a 32-bit boundary.  All fields
			 * in an attribute are transmitted most significant bit first.
			 *
			 *  0                   1                   2                   3
			 *  0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
			 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
			 * |         Type                  |            Length             |
			 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
			 * |                         Value (variable)                ....
			 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
			 */

			/**
			 * STUN message class.
			 */
			enum class Class : uint8_t
			{
				REQUEST          = 0,
				INDICATION       = 1,
				SUCCESS_RESPONSE = 2,
				ERROR_RESPONSE   = 3,
				UNSET            = 255
			};

			/**
			 * STUN message method.
			 *
			 * @remarks
			 * - `uint16_t` because the field takes 2 bytes.
			 */
			// NOLINTNEXTLINE(performance-enum-size)
			enum class Method : uint16_t
			{
				BINDING = 1,
				UNSET   = 255
			};

			/**
			 * STUN Attribute type.
			 */
			enum class AttributeType : uint16_t
			{
				MAPPED_ADDRESS     = 0x0001,
				USERNAME           = 0x0006,
				MESSAGE_INTEGRITY  = 0x0008,
				ERROR_CODE         = 0x0009,
				UNKNOWN_ATTRIBUTES = 0x000A,
				REALM              = 0x0014,
				NONCE              = 0x0015,
				XOR_MAPPED_ADDRESS = 0x0020,
				PRIORITY           = 0x0024,
				USE_CANDIDATE      = 0x0025,
				SOFTWARE           = 0x8022,
				ALTERNATE_SERVER   = 0x8023,
				FINGERPRINT        = 0x8028,
				ICE_CONTROLLED     = 0x8029,
				ICE_CONTROLLING    = 0x802A,
				/**
				 * In libwebrtc native code, `STUN_ATTR_NOMINATION` is defined as 0xC001.
				 * However that value is not defined in any RFC/draft, not even in the
				 * draft that defines the NOMINATION attribute.
				 *
				 * @see https://datatracker.ietf.org/doc/html/draft-thatcher-ice-renomination
				 * @see https://issues.webrtc.org/issues/496629058
				 */
				NOMINATION_OLD = 0xC001,
				/**
				 * Value of the NOMINATION attribute in the new specification.
				 *
				 * @see https://juberti.github.io/draft-renomination/draft-thatcher-tsvwg-renomination.html
				 */
				NOMINATION = 0x0030
			};

			/**
			 * Authentication result.
			 */
			enum class AuthenticationResult : uint8_t
			{
				OK           = 0,
				UNAUTHORIZED = 1,
				BAD_MESSAGE  = 2
			};

			/**
			 * Content of the ERROR-CODE attribute.
			 */
			struct ErrorCode
			{
				uint16_t code;
				std::string_view reasonPhrase;
			};

		private:
			/**
			 * @remarks
			 * - This struct is NOT guaranteed to be aligned to any fixed number of
			 *   bytes because it contains a `size_t`, which is 4 or 8 bytes depending
			 *   on the architecture. Anyway we never cast any buffer to this struct.
			 */
			struct Attribute
			{
				Attribute(AttributeType type, uint16_t len, size_t offset)
				  : type(type), len(len), offset(offset)
				{
				}

				/**
				 * Attribute type.
				 */
				AttributeType type;
				/**
				 * Length of the value (not padded).
				 */
				uint16_t len;
				/**
				 * Offset of the attribute from the start of the attributes.
				 */
				size_t offset;
			};

		public:
			/**
			 * Whether given buffer could be a valid STUN packet.
			 */
			static bool IsStun(const uint8_t* buffer, size_t bufferLength);

			/**
			 * Parse a STUN packet.
			 *
			 * @remarks
			 * - `bufferLength` must be the exact length of the STUN packet.
			 */
			static StunPacket* Parse(const uint8_t* buffer, size_t bufferLength);

			/**
			 * Create a STUN packet.
			 *
			 * @remarks
			 * - If `transactionId` is not given then a random Transaction ID is
			 *   generated.
			 */
			static StunPacket* Factory(
			  uint8_t* buffer,
			  size_t bufferLength,
			  StunPacket::Class klass,
			  StunPacket::Method method,
			  const uint8_t* transactionId);

			static StunPacket* Factory(
			  uint8_t* buffer, size_t bufferLength, StunPacket::Class klass, StunPacket::Method method);

		private:
			static const uint8_t MagicCookie[];

		private:
			/**
			 * Constructor is private because we only want to create STUN packet
			 * instances via `Parse()` and `Factory()`.
			 */
			StunPacket(uint8_t* buffer, size_t bufferLength);

		public:
			~StunPacket() override;

			void Dump(int indentation = 0) const final;

			StunPacket* Clone(uint8_t* buffer, size_t bufferLength) const final;

			StunPacket::Class GetClass() const
			{
				return this->klass;
			}

			StunPacket::Method GetMethod() const
			{
				return this->method;
			}

			const uint8_t* GetTransactionId() const
			{
				return GetTransactionIdPointer();
			}

			bool HasAttribute(StunPacket::AttributeType type) const
			{
				return this->attributes.contains(type);
			}

			std::string_view GetUsername() const
			{
				const auto* const attribute = GetAttribute(StunPacket::AttributeType::USERNAME);

				if (!attribute)
				{
					return {};
				}

				return { reinterpret_cast<const char*>(GetAttributeValue(attribute)), attribute->len };
			}

			void AddUsername(std::string_view username);

			uint32_t GetPriority() const
			{
				const auto* const attribute = GetAttribute(StunPacket::AttributeType::PRIORITY);

				if (!attribute)
				{
					return 0;
				}

				return Utils::Byte::Get4Bytes(GetAttributeValue(attribute), 0);
			}

			void AddPriority(uint32_t priority);

			uint64_t GetIceControlling() const
			{
				const auto* const attribute = GetAttribute(StunPacket::AttributeType::ICE_CONTROLLING);

				if (!attribute)
				{
					return 0;
				}

				return Utils::Byte::Get8Bytes(GetAttributeValue(attribute), 0);
			}

			void AddIceControlling(uint64_t iceControlling);

			uint64_t GetIceControlled() const
			{
				const auto* const attribute = GetAttribute(StunPacket::AttributeType::ICE_CONTROLLED);

				if (!attribute)
				{
					return 0;
				}

				return Utils::Byte::Get8Bytes(GetAttributeValue(attribute), 0);
			}

			void AddIceControlled(uint64_t iceControlled);

			void AddUseCandidate();

			uint32_t GetNomination() const
			{
				const auto* attribute = GetAttribute(StunPacket::AttributeType::NOMINATION);

				if (!attribute)
				{
					attribute = GetAttribute(StunPacket::AttributeType::NOMINATION_OLD);
				}

				if (!attribute)
				{
					return 0;
				}

				return Utils::Byte::Get4Bytes(GetAttributeValue(attribute), 0);
			}

			void AddNomination(uint32_t nomination);

			std::string_view GetSoftware() const
			{
				const auto* const attribute = GetAttribute(StunPacket::AttributeType::SOFTWARE);

				if (!attribute)
				{
					return {};
				}

				return { reinterpret_cast<const char*>(GetAttributeValue(attribute)), attribute->len };
			}

			void AddSoftware(std::string_view software);

			[[nodiscard]] bool GetXorMappedAddress(sockaddr_storage* xorMappedAddressStorage) const;

			void AddXorMappedAddress(const sockaddr* xorMappedAddress);

			StunPacket::ErrorCode GetErrorCode() const
			{
				const auto* const attribute = GetAttribute(StunPacket::AttributeType::ERROR_CODE);

				if (!attribute)
				{
					return { .code = 0, .reasonPhrase = {} };
				}

				const auto* const attributeValue = GetAttributeValue(attribute);
				const auto errorClass =
				  static_cast<uint8_t>(uint32_t{ Utils::Byte::Get1Byte(attributeValue, 2) } & 0b00000111);
				const uint8_t errorNumber = Utils::Byte::Get1Byte(attributeValue, 3);
				const auto errorCode      = static_cast<uint16_t>((errorClass * 100) + errorNumber);

				std::string_view reasonPhrase;

				// Reason Phrase comes after the first 4 bytes (it could be zero
				// length).
				if (attribute->len > 4)
				{
					reasonPhrase = std::string_view(
					  reinterpret_cast<const char*>(GetAttributeValue(attribute) + 4), attribute->len - 4);
				}

				return { .code = errorCode, .reasonPhrase = reasonPhrase };
			}

			void AddErrorCode(uint16_t errorCode, std::string_view reasonPhrase);

			/**
			 * Check authentication of the STUN request or notification.
			 */
			[[nodiscard]] StunPacket::AuthenticationResult CheckAuthentication(
			  std::string_view usernameFragment1, const std::string_view& password) const;

			/**
			 * Check authentication of the STUN success response or error response.
			 */
			[[nodiscard]] StunPacket::AuthenticationResult CheckAuthentication(std::string_view password) const;

			/**
			 * Whether the STUN packet is protected, meaning that it has
			 * MESSAGE-INTEGRITY and/or FINGERPRINT attributes.
			 */
			bool IsProtected() const
			{
				return (
				  HasAttribute(StunPacket::AttributeType::MESSAGE_INTEGRITY) ||
				  HasAttribute(StunPacket::AttributeType::FINGERPRINT));
			}

			/**
			 * Adds MESSAGE-INTEGRITY and FINGERPRINT to the STUN packet.
			 *
			 * @remarks
			 * - MESSAGE-INTEGRITY is only added if given `password` is not empty.
			 * - The application MUST NOT add more attributes into the STUN packet
			 *   and MUST NOT modify any field of the STUN packet after calling
			 *   this method.
			 *
			 * @throw MediaSoupTypeError - If there is not enough space in the buffer.
			 * @throw MediaSoupError - If the STUN packet already has MESSAGE-INTEGRITY
			 *   or FINGERPRINT attributes.
			 */
			void Protect(std::string_view password);

			void Protect();

			/**
			 * Creates a STUN success response for the current STUN request.
			 *
			 * @throw MediaSoupError - If the STUN packet is not a STUN request.
			 */
			StunPacket* CreateSuccessResponse(uint8_t* buffer, size_t bufferLength) const;

			/**
			 * Creates a STUN error response for the current STUN request. It uses
			 * given `errorCode` and `reasonPhrase` to add an ERROR-CODE attribute.
			 *
			 * @throw MediaSoupError - If the STUN packet is not a STUN request.
			 */
			StunPacket* CreateErrorResponse(
			  uint8_t* buffer,
			  size_t bufferLength,
			  uint16_t errorCode,
			  const std::string_view& reasonPhrase) const;

		private:
			uint8_t* GetFixedHeaderPointer() const
			{
				return const_cast<uint8_t*>(GetBuffer());
			}

			uint16_t GetMessageLength() const
			{
				return Utils::Byte::Get2Bytes(GetFixedHeaderPointer(), 2);
			}

			void SetMessageLength(uint16_t msgLength);

			uint8_t* GetTransactionIdPointer() const
			{
				return GetFixedHeaderPointer() + 8;
			}

			uint8_t* GetAttributesPointer() const
			{
				return GetFixedHeaderPointer() + StunPacket::FixedHeaderLength;
			}

			size_t GetAttributesLength() const
			{
				return GetLength() - StunPacket::FixedHeaderLength;
			}

			/**
			 * Validates whether the STUN packet is valid. It also stores internal
			 * offsets pointing to relevant STUN attributes if `storeAttributes` is
			 * `true`.
			 */
#ifdef MS_TEST
		public:
#endif
			[[nodiscard]] bool Validate(bool storeAttributes);
#ifdef MS_TEST
		private:
#endif

			/**
			 * Parses attributes. Returns `true` if they are valid. It also stores
			 * internal containers holding attributes if `storeAttributes` is `true`.
			 */
			[[nodiscard]] bool ParseAttributes(bool storeAttributes);

			/**
			 * Stores the parsed attribute data into the map of attributes.
			 *
			 * @returns `true` if the attribute was stored and `false` if it couldn't
			 *   be stored because there was already an attribute with same type in
			 *   the map.
			 */
			[[nodiscard]] bool StoreParsedAttribute(
			  StunPacket::AttributeType type, uint16_t len, size_t offset);

			/**
			 * Stores a new attribute data into the map of attributes.
			 *
			 * @throw MediaSoupError - If there is not enough space in the buffer for
			 *   the new attribute or if the attribute couldn't be stored because
			 *   there was already an attribute with same type in the map.
			 */
			void StoreNewAttribute(StunPacket::AttributeType type, const void* data, uint16_t len);

			const StunPacket::Attribute* GetAttribute(StunPacket::AttributeType type) const
			{
				const auto it = this->attributes.find(type);

				if (it != this->attributes.end())
				{
					const StunPacket::Attribute& attribute = it->second;

					return std::addressof(attribute);
				}

				return nullptr;
			}

			const uint8_t* GetAttributeValue(const StunPacket::Attribute* attribute) const
			{
				return GetAttributesPointer() + attribute->offset + 4;
			}

#ifdef MS_TEST
		public:
#endif
			const uint8_t* GetMessageIntegrity() const
			{
				const auto* const attribute = GetAttribute(StunPacket::AttributeType::MESSAGE_INTEGRITY);

				if (!attribute)
				{
					return nullptr;
				}

				return GetAttributeValue(attribute);
			}

			uint32_t GetFingerprint() const
			{
				const auto* const attribute = GetAttribute(StunPacket::AttributeType::FINGERPRINT);

				if (!attribute)
				{
					return 0;
				}

				return Utils::Byte::Get4Bytes(GetAttributeValue(attribute), 0);
			}
#ifdef MS_TEST
		private:
#endif

			void AssertNotProtected() const;

		private:
			StunPacket::Class klass{ StunPacket::Class::UNSET };
			StunPacket::Method method{ StunPacket::Method::UNSET };
			/**
			 * Map of STUN attributes indexed by attribute type.
			 */
			ankerl::unordered_dense::map<StunPacket::AttributeType, StunPacket::Attribute> attributes;
		};
	} // namespace ICE
} // namespace RTC

#endif
