#define MS_CLASS "TcpConnectionHandle"
// #define MS_LOG_DEV_LEVEL 3

#include "handles/TcpConnectionHandle.hpp"
#include "DepLibUV.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "Utils.hpp"
#include <array>
#include <cstdlib> // std::abort()
#include <cstring> // std::memcpy()
#include <exception>

/* Static. */

// Maximum time to wait for pending data to be sent when closing a connection
// gracefully, after which the socket is closed anyway.
static constexpr uint64_t ShutdownTimeoutMs{ 3000 };

// Maximum size of the data queued in libuv waiting to be written, which only
// grows when the peer does not read as fast as we write.
static constexpr size_t MaxWriteQueueSize{ 4 * 1024 * 1024 };

/* Static methods for UV callbacks. */

// libuv imposes the callback signature.
// NOLINTNEXTLINE(misc-const-correctness)
static void onAlloc(uv_handle_t* handle, size_t suggestedSize, uv_buf_t* buf)
{
	MS_TRACE();

	auto* const connection = static_cast<TcpConnectionHandle*>(handle->data);

	if (connection)
	{
		connection->OnUvReadAlloc(suggestedSize, buf);
	}
}

// libuv imposes the callback signature.
// NOLINTNEXTLINE(misc-const-correctness)
static void onRead(uv_stream_t* handle, ssize_t nread, const uv_buf_t* buf)
{
	MS_TRACE();

	auto* const connection = static_cast<TcpConnectionHandle*>(handle->data);

	if (connection)
	{
		connection->OnUvRead(nread, buf);
	}
}

// libuv imposes the callback signature.
// NOLINTNEXTLINE(misc-const-correctness)
static void onWrite(uv_write_t* req, int status)
{
	MS_TRACE();

	const auto* const writeData     = static_cast<TcpConnectionHandle::UvWriteData*>(req->data);
	const uv_stream_t* const handle = req->handle;
	auto* const connection          = static_cast<TcpConnectionHandle*>(handle->data);

	if (connection)
	{
		connection->OnUvWrite(status, writeData->storeSize, writeData->cb);
	}

	// Delete the UvWriteData struct (it will delete the store too).
	delete writeData;
}

// NOTE: We have different `onCloseXxx()` callbacks to avoid an ASAN warning by
// ensuring that we call `delete xxx` with same type as `new xxx` before.
static void onCloseTcp(uv_handle_t* handle)
{
	MS_TRACE();

	delete reinterpret_cast<uv_tcp_t*>(handle);
}

static void onCloseShutdownTimer(uv_handle_t* handle)
{
	MS_TRACE();

	delete reinterpret_cast<uv_timer_t*>(handle);
}

// NOTE: libuv calls it exactly once, also with `UV_ECANCELED` if the TCP handle
// is closed before the shutdown is done.
// libuv imposes the callback signature.
// NOLINTNEXTLINE(misc-const-correctness)
static void onShutdown(uv_shutdown_t* req, int /*status*/)
{
	MS_TRACE();

	auto* const tcpHandle           = reinterpret_cast<uv_handle_t*>(req->handle);
	auto* const shutdownTimerHandle = static_cast<uv_timer_t*>(req->data);

	delete req;

	// Stop and free the shutdown timer.
	if (!uv_is_closing(reinterpret_cast<uv_handle_t*>(shutdownTimerHandle)))
	{
		uv_close(
		  reinterpret_cast<uv_handle_t*>(shutdownTimerHandle),
		  static_cast<uv_close_cb>(onCloseShutdownTimer));
	}

	// Now close the TCP handle, unless the shutdown timer already did it.
	if (!uv_is_closing(tcpHandle))
	{
		uv_close(tcpHandle, static_cast<uv_close_cb>(onCloseTcp));
	}
}

// libuv imposes the callback signature.
// NOLINTNEXTLINE(misc-const-correctness)
static void onShutdownTimeout(uv_timer_t* shutdownTimerHandle)
{
	MS_TRACE();

	auto* const tcpHandle = static_cast<uv_handle_t*>(shutdownTimerHandle->data);

	// Pending data was not sent in time, so close the TCP handle anyway. This
	// makes libuv cancel the pending shutdown and call `onShutdown()`, which
	// frees the shutdown timer.
	if (!uv_is_closing(tcpHandle))
	{
		uv_close(tcpHandle, static_cast<uv_close_cb>(onCloseTcp));
	}
}

/* Instance methods. */

// NOLINTNEXTLINE(cppcoreguidelines-pro-type-member-init)
TcpConnectionHandle::TcpConnectionHandle(size_t bufferSize)
  : bufferSize(bufferSize), uvHandle(new uv_tcp_t)
{
	MS_TRACE();

	this->uvHandle->data = static_cast<void*>(this);

	// NOTE: Don't allocate the buffer here. Instead wait for the first `uv_alloc_cb()`.
}

TcpConnectionHandle::~TcpConnectionHandle()
{
	MS_TRACE();

	if (!this->closed)
	{
		try
		{
			InternalClose();
		}
		// NOTE: `MS_ABORT()` throws in the lib build, and an exception cannot leave
		// a destructor.
		catch (const std::exception&)
		{
			std::abort();
		}
	}

	delete[] this->buffer;
}

void TcpConnectionHandle::TriggerClose()
{
	MS_TRACE();

	if (this->closed)
	{
		return;
	}

	InternalClose();

	this->listener->OnTcpConnectionClosed(this);
}

void TcpConnectionHandle::Dump(int indentation) const
{
	MS_TRACE();

	MS_DUMP_CLEAN(indentation, "<TcpConnectionHandle>");
	MS_DUMP_CLEAN(indentation, "  local IP: %s", this->localIp.c_str());
	MS_DUMP_CLEAN(indentation, "  local port: %" PRIu16, static_cast<uint16_t>(this->localPort));
	MS_DUMP_CLEAN(indentation, "  remote IP: %s", this->peerIp.c_str());
	MS_DUMP_CLEAN(indentation, "  remote port: %" PRIu16, static_cast<uint16_t>(this->peerPort));
	MS_DUMP_CLEAN(indentation, "</TcpConnectionHandle>");
}

void TcpConnectionHandle::Setup(
  Listener* listener, sockaddr_storage* localAddr, const std::string& localIp, uint16_t localPort)
{
	MS_TRACE();

	// Set the UV handle.
	const int err = uv_tcp_init(DepLibUV::GetLoop(), this->uvHandle);

	if (err != 0)
	{
		delete this->uvHandle;
		this->uvHandle = nullptr;

		MS_THROW_ERROR("uv_tcp_init() failed: %s", uv_strerror(err));
	}

	// Set the listener.
	this->listener = listener;

	// Set the local address.
	this->localAddr = localAddr;
	this->localIp   = localIp;
	this->localPort = localPort;
}

bool TcpConnectionHandle::Start() noexcept
{
	MS_TRACE();

	if (this->closed)
	{
		return false;
	}

	const int err = uv_read_start(
	  reinterpret_cast<uv_stream_t*>(this->uvHandle),
	  static_cast<uv_alloc_cb>(onAlloc),
	  static_cast<uv_read_cb>(onRead));

	if (err != 0)
	{
		MS_ERROR("uv_read_start() failed: %s", uv_strerror(err));

		return false;
	}

	// Get the peer address.
	if (!SetPeerAddress())
	{
		return false;
	}

	return true;
}

void TcpConnectionHandle::Write(
  const uint8_t* data1, size_t len1, const uint8_t* data2, size_t len2, onSendCallback cb)
{
	MS_TRACE();

	if (this->closed)
	{
		if (cb)
		{
			cb(SendResult::SOCKET_FAILED);
		}

		return;
	}

	if (len1 == 0 && len2 == 0)
	{
		if (cb)
		{
			cb(SendResult::SOCKET_FAILED);
		}

		return;
	}

	// Drop the data if queuing it could exceed the maximum size of the write
	// queue. Nothing of it is written, so the framing of the stream is kept.
	if (uv_stream_get_write_queue_size(reinterpret_cast<uv_stream_t*>(this->uvHandle)) + len1 + len2 > MaxWriteQueueSize)
	{
		MS_WARN_DEV("write queue full, dropping data");

		if (cb)
		{
			cb(SendResult::SOCKET_FAILED);
		}

		return;
	}

	// First try `uv_try_write()`. In case it can not directly write all the given
	// data then build a `uv_req_t` and use `uv_write()`.

	const size_t totalLen = len1 + len2;
	const std::array<uv_buf_t, 2> buffers{
		uv_buf_init(reinterpret_cast<char*>(const_cast<uint8_t*>(data1)), len1),
		uv_buf_init(reinterpret_cast<char*>(const_cast<uint8_t*>(data2)), len2)
	};

	int written = uv_try_write(reinterpret_cast<uv_stream_t*>(this->uvHandle), buffers.data(), 2);

	// All the data was written. Done.
	if (std::cmp_equal(written, totalLen))
	{
		// Update sent bytes.
		this->sentBytes += written;

		if (cb)
		{
			cb(SendResult::SENT);
		}

		return;
	}
	// Cannot write any data at first time. Use `uv_write()`.
	else if (written == UV_EAGAIN || written == UV_ENOSYS)
	{
		// Set written to 0 so pendingLen can be properly calculated.
		written = 0;
	}
	// Any other error.
	else if (written < 0)
	{
		MS_WARN_DEV("uv_try_write() failed, trying uv_write(): %s", uv_strerror(written));

		// Set written to 0 so pendingLen can be properly calculated.
		written = 0;
	}

	// Update sent bytes with the data that `uv_try_write()` already wrote.
	this->sentBytes += written;

	const size_t pendingLen = totalLen - written;

	auto* const writeData = new UvWriteData(pendingLen);

	writeData->req.data = static_cast<void*>(writeData);

	// If the first buffer was not entirely written then splice it.
	if (std::cmp_less(written, len1))
	{
		std::memcpy(
		  writeData->store, data1 + static_cast<size_t>(written), len1 - static_cast<size_t>(written));
		std::memcpy(writeData->store + (len1 - static_cast<size_t>(written)), data2, len2);
	}
	// Otherwise just take the pending data in the second buffer.
	else
	{
		std::memcpy(
		  writeData->store,
		  data2 + (static_cast<size_t>(written) - len1),
		  len2 - (static_cast<size_t>(written) - len1));
	}

	writeData->cb = std::move(cb);

	const uv_buf_t buffer = uv_buf_init(reinterpret_cast<char*>(writeData->store), pendingLen);

	const int err = uv_write(
	  std::addressof(writeData->req),
	  reinterpret_cast<uv_stream_t*>(this->uvHandle),
	  std::addressof(buffer),
	  1,
	  static_cast<uv_write_cb>(onWrite));

	if (err != 0)
	{
		MS_WARN_DEV("uv_write() failed: %s", uv_strerror(err));

		if (writeData->cb)
		{
			writeData->cb(SendResult::SOCKET_FAILED);
		}

		// Delete the UvWriteData struct (it will delete the store too).
		delete writeData;
	}
}

void TcpConnectionHandle::ErrorReceiving()
{
	MS_TRACE();

	InternalClose();

	this->listener->OnTcpConnectionClosed(this);
}

void TcpConnectionHandle::InternalClose()
{
	MS_TRACE();

	if (this->closed)
	{
		return;
	}

	int err;

	this->closed = true;

	// There is no UV handle if `Setup()` failed.
	if (!this->uvHandle)
	{
		return;
	}

	// Tell the UV handle that the `TcpConnectionHandle` has been closed.
	this->uvHandle->data = nullptr;

	// Don't read more.
	err = uv_read_stop(reinterpret_cast<uv_stream_t*>(this->uvHandle));

	if (err != 0)
	{
		MS_ABORT("uv_read_stop() failed: %s", uv_strerror(err));
	}

	// If there is no error and the peer didn't close its connection side then close gracefully.
	if (!this->hasError && !this->isClosedByPeer)
	{
		// Use `uv_shutdown()` so pending data to be written will be sent to the peer
		// before closing. The shutdown timer closes the TCP handle anyway if the
		// peer does not accept that data in time.
		auto* const shutdownTimerHandle = new uv_timer_t;

		err = uv_timer_init(DepLibUV::GetLoop(), shutdownTimerHandle);

		if (err != 0)
		{
			MS_ABORT("uv_timer_init() failed: %s", uv_strerror(err));
		}

		shutdownTimerHandle->data = static_cast<void*>(this->uvHandle);

		auto* const req = new uv_shutdown_t;

		req->data = static_cast<void*>(shutdownTimerHandle);

		err = uv_shutdown(
		  req, reinterpret_cast<uv_stream_t*>(this->uvHandle), static_cast<uv_shutdown_cb>(onShutdown));

		if (err != 0)
		{
			MS_ABORT("uv_shutdown() failed: %s", uv_strerror(err));
		}

		err = uv_timer_start(
		  shutdownTimerHandle, static_cast<uv_timer_cb>(onShutdownTimeout), ShutdownTimeoutMs, 0);

		if (err != 0)
		{
			MS_ABORT("uv_timer_start() failed: %s", uv_strerror(err));
		}
	}
	// Otherwise directly close the socket.
	else
	{
		uv_close(reinterpret_cast<uv_handle_t*>(this->uvHandle), static_cast<uv_close_cb>(onCloseTcp));
	}
}

bool TcpConnectionHandle::SetPeerAddress()
{
	MS_TRACE();

	int len = sizeof(this->peerAddr);

	// NOTE: `uv_tcp_getpeername()` fails if the socket is not connected. This is
	// a legitimate scenario since at the time `uv_accept()` was called it may
	// happen that the peer sent a TCP RST already. In fact, this is the proper
	// and only way to check whether the socket remains connected now.
	const int err = uv_tcp_getpeername(
	  this->uvHandle, reinterpret_cast<sockaddr*>(std::addressof(this->peerAddr)), std::addressof(len));

	if (err != 0)
	{
		MS_DEBUG_DEV("uv_tcp_getpeername() failed: %s", uv_strerror(err));

		return false;
	}

	int family;

	Utils::IP::GetAddressInfo(
	  reinterpret_cast<const sockaddr*>(std::addressof(this->peerAddr)),
	  family,
	  this->peerIp,
	  this->peerPort);

	return true;
}

void TcpConnectionHandle::OnUvReadAlloc(size_t /*suggestedSize*/, uv_buf_t* buf)
{
	MS_TRACE();

	// If this is the first call to `OnUvReadAlloc()` then allocate the receiving
	// buffer now.
	if (!this->buffer)
	{
		this->buffer = new uint8_t[this->bufferSize];
	}

	// Tell UV to write after the last data byte in the buffer.
	buf->base = reinterpret_cast<char*>(this->buffer + this->bufferDataLen);

	// Give UV all the remaining space in the buffer.
	if (this->bufferSize > this->bufferDataLen)
	{
		buf->len = this->bufferSize - this->bufferDataLen;
	}
	else
	{
		buf->len = 0;

		MS_WARN_DEV("no available space in the buffer");
	}
}

void TcpConnectionHandle::OnUvRead(ssize_t nread, const uv_buf_t* /*buf*/)
{
	MS_TRACE();

	if (nread == 0)
	{
		return;
	}

	// Data received.
	if (nread > 0)
	{
		// Update received bytes.
		this->recvBytes += nread;

		// Update the buffer data length.
		this->bufferDataLen += static_cast<size_t>(nread);

		// Notify the subclass.
		UserOnTcpConnectionRead();
	}
	// Client disconnected.
	else if (nread == UV_EOF || nread == UV_ECONNRESET)
	{
		MS_DEBUG_DEV("connection closed by peer, closing server side");

		this->isClosedByPeer = true;

		// Close server side of the connection.
		InternalClose();

		// Notify the listener.
		this->listener->OnTcpConnectionClosed(this);
	}
	// Some error.
	else
	{
		MS_WARN_DEV("read error, closing the connection: %s", uv_strerror(nread));

		this->hasError = true;

		// Close server side of the connection.
		InternalClose();

		// Notify the listener.
		this->listener->OnTcpConnectionClosed(this);
	}
}

void TcpConnectionHandle::OnUvWrite(int status, size_t len, const onSendCallback& cb)
{
	MS_TRACE();

	if (status == 0)
	{
		// Update sent bytes.
		this->sentBytes += len;

		if (cb)
		{
			cb(SendResult::SENT);
		}
	}
	else
	{
		if (status != UV_EPIPE && status != UV_ENOTCONN)
		{
			this->hasError = true;
		}

		MS_WARN_DEV("write error, closing the connection: %s", uv_strerror(status));

		if (cb)
		{
			cb(SendResult::SOCKET_FAILED);
		}

		InternalClose();

		this->listener->OnTcpConnectionClosed(this);
	}
}
