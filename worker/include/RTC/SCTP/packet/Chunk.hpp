#ifndef MS_RTC_SCTP_CHUNK_HPP
#define MS_RTC_SCTP_CHUNK_HPP

#include "common.hpp"
#include "RTC/SCTP/packet/ErrorCause.hpp"
#include "RTC/SCTP/packet/Parameter.hpp"
#include "RTC/SCTP/packet/TLV.hpp"
#include <string_view>
#include <typeinfo> // typeid
#include <vector>

namespace RTC
{
	namespace SCTP
	{
		/**
		 * SCTP Chunk.
		 *
		 * @see RFC 9260.
		 *
		 *  0                   1                   2                   3
		 *  0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 * |  Chunk Type   |  Chunk Flags  |         Chunk Length          |
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 * \                                                               \
		 * /                          Chunk Value                          /
		 * \                                                               \
		 * +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
		 *
		 * - Chunk type (8 bits).
		 * - Chunk flags (8 bits).
		 * - Chunk length (16 bits): Total length of the chunk
		 *   excluding padding bytes. Minimum value is 4 (if chunk value is 0
		 *   bytes). Maximum value is 65535, which means 1 byte of padding.
		 * - Chunk value (variable length).
		 * - Padding: Bytes of padding to make the chunk total length be
		 *   multiple of 4 bytes.
		 */

		// Forward declaration.
		class Packet;

		class Chunk : public TLV
		{
			// We need that Packet calls protected and private methods in this class.
			friend class Packet;

		public:
			static constexpr size_t ChunkHeaderLength{ 4 };

		public:
			using ParametersIterator  = std::vector<Parameter*>::const_iterator;
			using ErrorCausesIterator = std::vector<ErrorCause*>::const_iterator;

		public:
			/**
			 * Chunk Type.
			 */
			enum class ChunkType : uint8_t
			{
				DATA              = 0x00,
				INIT              = 0x01,
				INIT_ACK          = 0x02,
				SACK              = 0x03,
				HEARTBEAT_REQUEST = 0x04,
				HEARTBEAT_ACK     = 0x05,
				ABORT             = 0x06,
				SHUTDOWN          = 0x07,
				SHUTDOWN_ACK      = 0x08,
				OPERATION_ERROR   = 0x09, // NOTE: Cannot use ERROR (MSVC complains).
				COOKIE_ECHO       = 0x0A,
				COOKIE_ACK        = 0x0B,
				SHUTDOWN_COMPLETE = 0x0E,
				FORWARD_TSN       = 0xC0, // Type: 192, RFC 3758
				RE_CONFIG         = 0x82, // Type: 130, RFC 6525
				I_DATA            = 0x40, // Type: 64, RFC 8260
				I_FORWARD_TSN     = 0xC2  // Type: 194, RFC 8260
			};

			/**
			 * Action that is taken if the processing endpoint does not recognize the
			 * chunk type.
			 */
			enum class ActionForUnknownChunkType : uint8_t
			{
				STOP            = 0b00,
				STOP_AND_REPORT = 0b01,
				SKIP            = 0b10,
				SKIP_AND_REPORT = 0b11
			};

			/**
			 * Struct of an SCTP Chunk Header.
			 *
			 * @remarks
			 * - This struct is guaranteed to be aligned to 2 bytes.
			 */
			struct ChunkHeader
			{
				ChunkType type;
				uint8_t flags;
				/**
				 * The value of the chunk length field, which represents the total
				 * length of the chunk in bytes, including the chunk type, chunk flags,
				 * chunk length and chunk value fields. So if the chunk value field is
				 * zero-length, the length field must be 4. The chunk length field does
				 * not count any padding.
				 */
				uint16_t length;
			};

#ifdef MS_TEST
		public:
#else
		private:
#endif
			/**
			 * Access to individual bit in the Chunk Flags field. bit0 corresponds
			 * to the least significant bit.
			 *
			 * @remarks
			 * - This struct is guaranteed to be aligned to 1 byte.
			 */
			struct ChunkFlags
			{
#ifdef MS_LITTLE_ENDIAN
				uint8_t bit0 : 1;
				uint8_t bit1 : 1;
				uint8_t bit2 : 1;
				uint8_t bit3 : 1;
				uint8_t bit4 : 1;
				uint8_t bit5 : 1;
				uint8_t bit6 : 1;
				uint8_t bit7 : 1;
#elif defined(MS_BIG_ENDIAN)
				uint8_t bit7 : 1;
				uint8_t bit6 : 1;
				uint8_t bit5 : 1;
				uint8_t bit4 : 1;
				uint8_t bit3 : 1;
				uint8_t bit2 : 1;
				uint8_t bit1 : 1;
				uint8_t bit0 : 1;
#endif
			};

		public:
			static constexpr std::string_view ChunkTypeToString(ChunkType chunkType)
			{
				switch (chunkType)
				{
					case ChunkType::DATA:
					{
						return "DATA";
					}

					case ChunkType::INIT:
					{
						return "INIT";
					}

					case ChunkType::INIT_ACK:
					{
						return "INIT-ACK";
					}

					case ChunkType::SACK:
					{
						return "SACK";
					}

					case ChunkType::HEARTBEAT_REQUEST:
					{
						return "HEARTBEAT-REQUEST";
					}

					case ChunkType::HEARTBEAT_ACK:
					{
						return "HEARTBEAT-ACK";
					}

					case ChunkType::ABORT:
					{
						return "ABORT";
					}

					case ChunkType::SHUTDOWN:
					{
						return "SHUTDOWN";
					}

					case ChunkType::SHUTDOWN_ACK:
					{
						return "SHUTDOWN-ACK";
					}

					case ChunkType::OPERATION_ERROR:
					{
						return "OPERATION-ERROR";
					}

					case ChunkType::COOKIE_ECHO:
					{
						return "COOKIE-ECHO";
					}

					case ChunkType::COOKIE_ACK:
					{
						return "COOKIE-ACK";
					}

					case ChunkType::SHUTDOWN_COMPLETE:
					{
						return "SHUTDOWN-COMPLETE";
					}

					case ChunkType::FORWARD_TSN:
					{
						return "FORWARD-TSN";
					}

					case ChunkType::RE_CONFIG:
					{
						return "RE-CONFIG";
					}

					case ChunkType::I_DATA:
					{
						return "I-DATA";
					}

					case ChunkType::I_FORWARD_TSN:
					{
						return "I-FORWARD-TSN";
					}

					default:
					{
						return "UNKNOWN";
					}
				}
			}

		protected:
			/**
			 * Whether given buffer could be a valid chunk.
			 *
			 * @param buffer
			 * @param bufferLength - Can be greater than real chunk length.
			 * @param chunkType - If given buffer is a valid chunk then `chunkType`
			 *   is rewritten to parsed `ChunkType`.
			 * @param chunkLength - If given buffer is a valid chunk then
			 *   `chunkLength` is rewritten to the value of the chunk length field.
			 * @param padding - If given buffer is a valid chunk then `padding` is
			 *   rewritten to the number of padding bytes in the chunk (only the
			 *   necessary ones to make total length multiple of 4).
			 */
			static bool IsChunk(
			  const uint8_t* buffer,
			  size_t bufferLength,
			  ChunkType& chunkType,
			  uint16_t& chunkLength,
			  uint8_t& padding);

		protected:
			/**
			 * Constructor is protected because we only want to create chunk
			 * instances via `Parse()` and `Factory()` in subclasses.
			 */
			Chunk(uint8_t* buffer, size_t bufferLength);

		public:
			~Chunk() override;

			/**
			 * Must be overridden by each subclass.
			 */
			void Dump(int indentation = 0) const override = 0;

			void Serialize(uint8_t* buffer, size_t bufferLength) final;

			/**
			 * Must be overridden by each subclass.
			 */
			Chunk* Clone(uint8_t* buffer, size_t bufferLength) const override = 0;

			virtual ChunkType GetType() const final
			{
				return GetHeaderPointer()->type;
			}

			/**
			 * False by default. `UnknownChunk` class overrides this method to return
			 * true instead.
			 */
			virtual bool HasUnknownType() const
			{
				return false;
			}

			virtual ActionForUnknownChunkType GetActionForUnknownChunkType() const final
			{
				return static_cast<ActionForUnknownChunkType>(uint32_t{ GetBuffer()[0] } >> 6);
			}

			virtual uint8_t GetFlags() const final
			{
				return GetHeaderPointer()->flags;
			}

			/**
			 * Whether this type of chunk can have parameters. Subclasses must
			 * override this method.
			 */
			virtual bool CanHaveParameters() const = 0;

			virtual bool HasParameters() const final
			{
				return !this->parameters.empty();
			}

			virtual size_t GetParametersCount() const final
			{
				return this->parameters.size();
			}

			virtual ParametersIterator ParametersBegin() const final
			{
				return this->parameters.begin();
			}

			virtual ParametersIterator ParametersEnd() const final
			{
				return this->parameters.end();
			}

			virtual const Parameter* GetParameterAt(size_t idx) const final
			{
				if (idx >= this->parameters.size())
				{
					return nullptr;
				}

				// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
				return this->parameters[idx];
			}

			template<typename T>
			const T* GetFirstParameterOfType() const
			{
				for (const auto* parameter : this->parameters)
				{
					if (typeid(*parameter) == typeid(T))
					{
						return static_cast<const T*>(parameter);
					}
				}

				return nullptr;
			}

			/**
			 * Clone given parameter into chunk's buffer.
			 *
			 * @remarks
			 * - Once this method is called, the caller may want to free the original
			 *   given parameter (otherwise it will leak since the chunk manages a clone
			 *   of it).
			 *
			 * @throw
			 * - MediaSoupError - If the chunk subclass cannot have parameters.
			 * - MediaSoupError - If `BuildParameterInPlace()` or
			 *   `BuildErrorCauseInPlace()` was called before and the caller didn't
			 *   invoke `Consolidate()` or `Discard()` on the returned parameter or
			 *   error cause yet.
			 * - MediaSoupTypeError - If there is no space in the buffer for given
			 *   parameter.
			 * - MediaSoupTypeError - If the buffer of given parameter shares memory
			 *   with the position where it would be cloned.
			 */
			virtual void AddParameter(const Parameter* parameter) final;

			/**
			 * Build a parameter within the chunk's buffer, which is appended to the
			 * list of parameters once `Consolidate()` is invoked on it. The caller
			 * can perform modifications in that parameter and those will affect the
			 * chunk body where the parameter is serialized. The desired parameter
			 * class type is given via template argument.
			 *
			 * @returns Pointer of the created parameter specific class.
			 *
			 * @throw
			 * - MediaSoupError - If the chunk subclass cannot have parameters.
			 * - MediaSoupError - If `BuildParameterInPlace()` or
			 *   `BuildErrorCauseInPlace()` was called before and the caller didn't
			 *   invoke `Consolidate()` or `Discard()` on the returned parameter or
			 *   error cause yet.
			 *
			 * @remarks
			 * - The caller MUST invoke `Consolidate()` once the parameter is
			 *   completed, or `Discard()` to remove it from the chunk (which deletes
			 *   it). Meanwhile, `GetLength()` of the chunk does not include the
			 *   length of the parameter.
			 * - The caller MUST NOT free the obtained parameter pointer since it's
			 *   now part of the chunk.
			 * - The caller MUST free the obtained parameter only in case the
			 *   `Consolidate()` method on the parameter throws.
			 * - The caller MUST NOT invoke `Consolidate()` or `Discard()` on the
			 *   obtained parameter once the chunk has been destroyed, since the
			 *   parameter holds a listener that refers to the chunk.
			 * - Method implemented in header file due to C++ template usage.
			 *
			 * @example
			 * ```c++
			 * auto* ipv4Parameter =
			 *   chunk->BuildParameterInPlace<IPv4AddressParameter>();
			 * ```
			 */
			template<typename T>
			T* BuildParameterInPlace()
			{
				AssertCanHaveParameters();
				AssertDoesNotNeedConsolidation();

				// The new parameter will be added after other parameters in the chunk,
				// this is, at the end of the chunk, whose length we know it's padded to
				// 4 bytes, and each parameter total length is also multiple of 4 bytes.
				auto* const ptr = const_cast<uint8_t*>(GetBuffer()) + GetLength();

				// The remaining length in the buffer is the potential buffer length
				// of the parameter.
				const size_t parameterMaxBufferLength = GetBufferLength() - (ptr - GetBuffer());

				auto* const parameter = T::Factory(ptr, parameterMaxBufferLength);

				// NOTE: Do not fix/update the parameter buffer length since the caller
				// probably wants to modify the parameter.

				HandleInPlaceParameter(parameter);

				return parameter;
			}

			/**
			 * Whether this type of chunk can have error causes. Subclasses must
			 * override this method.
			 */
			virtual bool CanHaveErrorCauses() const = 0;

			virtual bool HasErrorCauses() const final
			{
				return !this->errorCauses.empty();
			}

			virtual size_t GetErrorCausesCount() const final
			{
				return this->errorCauses.size();
			}

			virtual ErrorCausesIterator ErrorCausesBegin() const final
			{
				return this->errorCauses.begin();
			}

			virtual ErrorCausesIterator ErrorCausesEnd() const final
			{
				return this->errorCauses.end();
			}

			virtual const ErrorCause* GetErrorCauseAt(size_t idx) const final
			{
				if (idx >= this->errorCauses.size())
				{
					return nullptr;
				}

				// NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
				return this->errorCauses[idx];
			}

			template<typename T>
			const T* GetFirstErrorCauseOfCode() const
			{
				for (const auto* errorCause : this->errorCauses)
				{
					if (typeid(*errorCause) == typeid(T))
					{
						return static_cast<const T*>(errorCause);
					}
				}

				return nullptr;
			}

			/**
			 * Clone given error cause into chunk's buffer.
			 *
			 * @remarks
			 * - Once this method is called, the caller may want to free the original
			 *   given error cause (otherwise it will leak since the chunk manages a
			 *   clone of it).
			 *
			 * @throw
			 * - MediaSoupError - If the chunk subclass cannot have error causes.
			 * - MediaSoupError - If `BuildParameterInPlace()` or
			 *   `BuildErrorCauseInPlace()` was called before and the caller didn't
			 *   invoke `Consolidate()` or `Discard()` on the returned parameter or
			 *   error cause yet.
			 * - MediaSoupTypeError - If there is no space in the buffer for given
			 *   error cause.
			 * - MediaSoupTypeError - If the buffer of given error cause shares
			 *   memory with the position where it would be cloned.
			 */
			virtual void AddErrorCause(const ErrorCause* errorCause) final;

			/**
			 * Build an error cause within the chunk's buffer, which is appended to
			 * the list of error causes once `Consolidate()` is invoked on it. The
			 * caller can perform modifications in that error cause and those will
			 * affect the chunk body where the error cause is serialized. The desired
			 * error cause class type is given via template argument.
			 *
			 * @returns Pointer of the created error cause specific class.
			 *
			 * @throw
			 * - MediaSoupError - If the chunk subclass cannot have error causes.
			 * - MediaSoupError - If `BuildParameterInPlace()` or
			 *   `BuildErrorCauseInPlace()` was called before and the caller didn't
			 *   invoke `Consolidate()` or `Discard()` on the returned parameter or
			 *   error cause yet.
			 *
			 * @remarks
			 * - The caller MUST invoke `Consolidate()` once the error cause is
			 *   completed, or `Discard()` to remove it from the chunk (which deletes
			 *   it). Meanwhile, `GetLength()` of the chunk does not include the
			 *   length of the error cause.
			 * - The caller MUST NOT free the obtained error cause pointer since it's
			 *   now part of the chunk.
			 * - The caller MUST free the obtained error cause only in case the
			 *   `Consolidate()` method on the error cause throws.
			 * - The caller MUST NOT invoke `Consolidate()` or `Discard()` on the
			 *   obtained error cause once the chunk has been destroyed, since the
			 *   error cause holds a listener that refers to the chunk.
			 * - Method implemented in header file due to C++ template usage.
			 *
			 * @example
			 * ```c++
			 * auto* noUserDataErrorCause =
			 *   chunk->BuildErrorCauseInPlace<NoUserDataErrorCause>();
			 * ```
			 */
			template<typename T>
			T* BuildErrorCauseInPlace()
			{
				AssertCanHaveErrorCauses();
				AssertDoesNotNeedConsolidation();

				// The new error cause will be added after other error causes in the
				// chunk, this is, at the end of the chunk, whose length we know it's
				// padded to 4 bytes, and each error cause total length is also
				// multiple of 4 bytes.
				auto* const ptr = const_cast<uint8_t*>(GetBuffer()) + GetLength();

				// The remaining length in the buffer is the potential buffer length
				// of the error cause.
				const size_t errorCauseMaxBufferLength = GetBufferLength() - (ptr - GetBuffer());

				auto* const errorCause = T::Factory(ptr, errorCauseMaxBufferLength);

				// NOTE: Do not fix/update the error cause buffer length since the
				// caller probably wants to modify the error cause.

				HandleInPlaceErrorCause(errorCause);

				return errorCause;
			}

		protected:
			/**
			 * Subclasses must invoke this method within their `Dump()` method.
			 */
			void DumpCommon(int indentation) const final;

			/**
			 * Subclasses must invoke this method within their `Dump()` method.
			 */
			virtual void DumpParameters(int indentation) const final;

			/**
			 * Subclasses must invoke this method within their `Dump()` method.
			 */
			virtual void DumpErrorCauses(int indentation) const final;

			virtual void SoftSerialize(const uint8_t* buffer) final;

			/**
			 * Can be overridden by each subclass.
			 */
			virtual Chunk* SoftClone(const uint8_t* buffer) const = 0;

			virtual void SoftCloneInto(Chunk* chunk) const final;

			virtual void InitializeHeader(ChunkType chunkType, uint8_t flags, uint16_t length) final;

			virtual bool GetBit0() const final
			{
				return GetFlagsPointer()->bit0;
			}

			virtual void SetBit0(bool flag) final
			{
				GetFlagsPointer()->bit0 = flag;
			}

			virtual bool GetBit1() const final
			{
				return GetFlagsPointer()->bit1;
			}

			virtual void SetBit1(bool flag) final
			{
				GetFlagsPointer()->bit1 = flag;
			}

			virtual bool GetBit2() const final
			{
				return GetFlagsPointer()->bit2;
			}

			virtual void SetBit2(bool flag) final
			{
				GetFlagsPointer()->bit2 = flag;
			}

			virtual bool GetBit3() const final
			{
				return GetFlagsPointer()->bit3;
			}

			virtual void SetBit3(bool flag) final
			{
				GetFlagsPointer()->bit3 = flag;
			}

			virtual bool GetBit4() const final
			{
				return GetFlagsPointer()->bit4;
			}

			virtual void SetBit4(bool flag) final
			{
				GetFlagsPointer()->bit4 = flag;
			}

			virtual bool GetBit5() const final
			{
				return GetFlagsPointer()->bit5;
			}

			virtual void SetBit5(bool flag) final
			{
				GetFlagsPointer()->bit5 = flag;
			}

			virtual bool GetBit6() const final
			{
				return GetFlagsPointer()->bit6;
			}

			virtual void SetBit6(bool flag) final
			{
				GetFlagsPointer()->bit6 = flag;
			}

			virtual bool GetBit7() const final
			{
				return GetFlagsPointer()->bit7;
			}

			virtual void SetBit7(bool flag) final
			{
				GetFlagsPointer()->bit7 = flag;
			}

			/**
			 * Chunk subclasses with header bigger than default one (4 bytes) must
			 * override this method and return their header length (excluding
			 * variable-length field considered "value", Optional/variable-length
			 * parameters and error causes).
			 */
			size_t GetHeaderLength() const override
			{
				return Chunk::ChunkHeaderLength;
			}

			/**
			 * To be called by each subclass of chunk if parameters parsing is
			 * needed. It creates parameter subclasses and adds them to the chunk.
			 *
			 * @remarks
			 * - This method assumes that the chunk basic parsing has been made
			 *   already so current length of the chunk is the fixed length of the
			 *   specific chunk class.
			 *
			 * @returns True if no error happened while parsing parameters.
			 *
			 * @throw
			 * - MediaSoupError - If the chunk subclass cannot have chunk parameters.
			 */
			virtual bool ParseParameters() final;

			/**
			 * To be called by each subclass of chunk if error causes parsing is
			 * needed. It creates ErrorCause subclasses and adds them to the chunk.
			 *
			 * @remarks
			 * - This method assumes that the chunk basic parsing has been made
			 *   already so current length of the chunk is the fixed length of the
			 *   specific chunk class.
			 *
			 * @returns True if no error happened while parsing error causes.
			 *
			 * @throw
			 * - MediaSoupError - If the chunk subclass cannot have error causes.
			 */
			virtual bool ParseErrorCauses() final;

		private:
			/**
			 * @remarks
			 * - Return ChunkHeader* instead of const ChunkHeader* since we may want
			 *   to modify its fields.
			 */
			virtual ChunkHeader* GetHeaderPointer() const final
			{
				return reinterpret_cast<ChunkHeader*>(const_cast<uint8_t*>(GetBuffer()));
			}

			virtual void SetType(ChunkType chunkType) final
			{
				GetHeaderPointer()->type = chunkType;
			}

			virtual void SetFlags(uint8_t flags) final
			{
				GetHeaderPointer()->flags = flags;
			}

			virtual ChunkFlags* GetFlagsPointer() const final
			{
				return reinterpret_cast<ChunkFlags*>(const_cast<uint8_t*>(GetBuffer()) + 1);
			}

			virtual void HandleInPlaceParameter(Parameter* parameter) final;

			virtual void HandleInPlaceErrorCause(ErrorCause* errorCause) final;

			virtual void AssertCanHaveParameters() const final;

			virtual void AssertCanHaveErrorCauses() const final;

		private:
			/**
			 * Parameters.
			 */
			std::vector<Parameter*> parameters;
			/**
			 * Error Causes.
			 */
			std::vector<ErrorCause*> errorCauses;
		};
	} // namespace SCTP
} // namespace RTC

#endif
