#ifndef MS_UNIX_STREAM_SOCKET_HANDLE_HPP
#define MS_UNIX_STREAM_SOCKET_HANDLE_HPP

#include "common.hpp"
#include <uv.h>

class UnixStreamSocketHandle
{
public:
	/**
	 * Struct for the data field of uv_req_t when writing data.
	 */
	struct UvWriteData
	{
		explicit UvWriteData(size_t storeSize) : store(new uint8_t[storeSize])
		{
		}

		/**
		 * Disable copy constructor because of the dynamically allocated data
		 * (`store`).
		 */
		UvWriteData(const UvWriteData&) = delete;

		~UvWriteData()
		{
			delete[] this->store;
		}

		uv_write_t req{};
		uint8_t* const store;
	};

public:
	enum class Role : uint8_t
	{
		PRODUCER = 1,
		CONSUMER
	};

public:
	UnixStreamSocketHandle(int fd, size_t bufferSize, UnixStreamSocketHandle::Role role);

	UnixStreamSocketHandle& operator=(const UnixStreamSocketHandle&) = delete;

	UnixStreamSocketHandle(const UnixStreamSocketHandle&) = delete;

	virtual ~UnixStreamSocketHandle();

public:
	void Close();

	bool IsClosed() const
	{
		return this->closed;
	}

	void Write(const uint8_t* data, size_t len);

	uint32_t GetSendBufferSize() const;

	void SetSendBufferSize(uint32_t size);

	uint32_t GetRecvBufferSize() const;

	void SetRecvBufferSize(uint32_t size);

public:
	// Callbacks fired by UV events.

	void OnUvReadAlloc(size_t suggestedSize, uv_buf_t* buf);

	void OnUvRead(ssize_t nread, const uv_buf_t* buf);

	void OnUvWriteError(int error);

protected:
	// Pure virtual methods that must be implemented by the subclass.

	virtual void UserOnUnixStreamRead() = 0;

	virtual void UserOnUnixStreamSocketClosed() = 0;

private:
	// Allocated by this.

	uv_pipe_t* uvHandle;

	// Others.

	bool closed{ false };
	bool isClosedByPeer{ false };
	bool hasError{ false };

protected:
	// Passed by argument.

	const size_t bufferSize;
	const UnixStreamSocketHandle::Role role;

	// Allocated by this.

	uint8_t* buffer{ nullptr };

	// Others.

	size_t bufferDataLen{ 0 };
};

#endif
