#define MS_CLASS "UdpSocketHandle"
// #define MS_LOG_DEV_LEVEL 3

#include "handles/UdpSocketHandle.hpp"
#include "Logger.hpp"
#include "MediaSoupErrors.hpp"
#include "Utils.hpp"
#include <cstdlib> // std::abort()
#include <cstring> // std::memcpy()
#include <exception>

/* Static. */

static constexpr size_t ReadBufferSize{ 65536 };

// NOTE: Buffer must be 4-byte aligned since RTP/RTCP/STUN packet parsing casts
// it to structs (e.g. RTP::Packet::FixedHeader) that require 4-byte alignment.
// Without this, accessing multi-byte fields would be undefined behavior on
// strict-alignment architectures.
alignas(4) static thread_local uint8_t ReadBuffer[ReadBufferSize];

/* Static methods for UV callbacks. */

// libuv imposes the callback signature.
// NOLINTNEXTLINE(misc-const-correctness)
static void onAlloc(uv_handle_t* handle, size_t suggestedSize, uv_buf_t* buf)
{
	MS_TRACE();

	auto* const socket = static_cast<UdpSocketHandle*>(handle->data);

	if (socket)
	{
		socket->OnUvRecvAlloc(suggestedSize, buf);
	}
}

// libuv imposes the callback signature.
static void onRecv(
  // NOLINTNEXTLINE(misc-const-correctness)
  uv_udp_t* handle,
  ssize_t nread,
  const uv_buf_t* buf,
  const sockaddr* addr,
  unsigned int flags)
{
	MS_TRACE();

	auto* const socket = static_cast<UdpSocketHandle*>(handle->data);

	if (socket)
	{
		socket->OnUvRecv(nread, buf, addr, flags);
	}
}

// libuv imposes the callback signature.
// NOLINTNEXTLINE(misc-const-correctness)
static void onSend(uv_udp_send_t* req, int status)
{
	MS_TRACE();

	const auto* const sendData   = static_cast<UdpSocketHandle::UvSendData*>(req->data);
	const uv_udp_t* const handle = req->handle;
	auto* const socket           = static_cast<UdpSocketHandle*>(handle->data);

	if (socket)
	{
		socket->OnUvSend(status, sendData->storeSize, sendData->cb);
	}

	// Delete the UvSendData struct (it will delete the store too).
	delete sendData;
}

static void onCloseUdp(uv_handle_t* handle)
{
	MS_TRACE();

	delete reinterpret_cast<uv_udp_t*>(handle);
}

/* Instance methods. */

// NOLINTNEXTLINE(cppcoreguidelines-pro-type-member-init)
UdpSocketHandle::UdpSocketHandle(uv_udp_t* uvHandle) : uvHandle(uvHandle)
{
	MS_TRACE();

	this->uvHandle->data = static_cast<void*>(this);

	const int err = uv_udp_recv_start(
	  this->uvHandle, static_cast<uv_alloc_cb>(onAlloc), static_cast<uv_udp_recv_cb>(onRecv));

	if (err != 0)
	{
		uv_close(reinterpret_cast<uv_handle_t*>(this->uvHandle), static_cast<uv_close_cb>(onCloseUdp));

		MS_THROW_ERROR("uv_udp_recv_start() failed: %s", uv_strerror(err));
	}

	// Set local address.
	if (!SetLocalAddress())
	{
		uv_close(reinterpret_cast<uv_handle_t*>(this->uvHandle), static_cast<uv_close_cb>(onCloseUdp));

		MS_THROW_ERROR("error setting local IP and port");
	}
}

UdpSocketHandle::~UdpSocketHandle()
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
}

void UdpSocketHandle::Dump(int indentation) const
{
	MS_TRACE();

	MS_DUMP_CLEAN(indentation, "<UdpSocketHandle>");
	MS_DUMP_CLEAN(indentation, "  local IP: %s", this->localIp.c_str());
	MS_DUMP_CLEAN(indentation, "  local port: %" PRIu16, static_cast<uint16_t>(this->localPort));
	MS_DUMP_CLEAN(indentation, "</UdpSocketHandle>");
}

void UdpSocketHandle::Send(const uint8_t* data, size_t len, const sockaddr* addr, onSendCallback cb)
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

	if (len == 0)
	{
		if (cb)
		{
			cb(SendResult::SOCKET_FAILED);
		}

		return;
	}

	// First try `uv_udp_try_send()`. In case it can not directly send the
	// datagram then build a `uv_req_t` and use `uv_udp_send()`.

	uv_buf_t buffer = uv_buf_init(reinterpret_cast<char*>(const_cast<uint8_t*>(data)), len);

	const int sent = uv_udp_try_send(this->uvHandle, std::addressof(buffer), 1, addr);

	// Entire datagram was sent. Done.
	if (std::cmp_equal(sent, len))
	{
		// Update sent bytes.
		this->sentBytes += sent;

		if (cb)
		{
			cb(SendResult::SENT);
		}

		return;
	}
	else if (sent >= 0)
	{
		MS_WARN_DEV("datagram truncated (just %d of %zu bytes were sent)", sent, len);

		// Update sent bytes.
		this->sentBytes += sent;

		if (cb)
		{
			cb(SendResult::SOCKET_FAILED);
		}

		return;
	}
	// Any error but legit EAGAIN. Use `uv_udp_send()`.
	else if (sent != UV_EAGAIN)
	{
		MS_WARN_DEV("uv_udp_try_send() failed, trying uv_udp_send(): %s", uv_strerror(sent));
	}

	auto* const sendData = new UvSendData(len);

	sendData->req.data = static_cast<void*>(sendData);
	std::memcpy(sendData->store, data, len);
	sendData->cb = std::move(cb);

	buffer = uv_buf_init(reinterpret_cast<char*>(sendData->store), len);

	const int err = uv_udp_send(
	  std::addressof(sendData->req),
	  this->uvHandle,
	  std::addressof(buffer),
	  1,
	  addr,
	  static_cast<uv_udp_send_cb>(onSend));

	if (err != 0)
	{
		// NOTE: `uv_udp_send()` returns error if a wrong INET family is given
		// (IPv6 destination on a IPv4 binded socket), so be ready.
		MS_WARN_DEV("uv_udp_send() failed: %s", uv_strerror(err));

		if (sendData->cb)
		{
			sendData->cb(SendResult::SOCKET_FAILED);
		}

		// Delete the UvSendData struct (it will delete the store too).
		delete sendData;
	}
}

uint32_t UdpSocketHandle::GetSendBufferSize() const
{
	MS_TRACE();

	int size{ 0 };

	const int err =
	  uv_send_buffer_size(reinterpret_cast<uv_handle_t*>(this->uvHandle), std::addressof(size));

	if (err)
	{
		MS_THROW_ERROR("uv_send_buffer_size() failed: %s", uv_strerror(err));
	}

	return static_cast<uint32_t>(size);
}

void UdpSocketHandle::SetSendBufferSize(uint32_t size)
{
	MS_TRACE();

	auto sizeInt = static_cast<int>(size);

	if (sizeInt <= 0)
	{
		MS_THROW_TYPE_ERROR("invalid size: %d", sizeInt);
	}

	const int err =
	  uv_send_buffer_size(reinterpret_cast<uv_handle_t*>(this->uvHandle), std::addressof(sizeInt));

	if (err)
	{
		MS_THROW_ERROR("uv_send_buffer_size() failed: %s", uv_strerror(err));
	}
}

uint32_t UdpSocketHandle::GetRecvBufferSize() const
{
	MS_TRACE();

	int size{ 0 };

	const int err =
	  uv_recv_buffer_size(reinterpret_cast<uv_handle_t*>(this->uvHandle), std::addressof(size));

	if (err)
	{
		MS_THROW_ERROR("uv_recv_buffer_size() failed: %s", uv_strerror(err));
	}

	return static_cast<uint32_t>(size);
}

void UdpSocketHandle::SetRecvBufferSize(uint32_t size)
{
	MS_TRACE();

	auto sizeInt = static_cast<int>(size);

	if (sizeInt <= 0)
	{
		MS_THROW_TYPE_ERROR("invalid size: %d", sizeInt);
	}

	const int err =
	  uv_recv_buffer_size(reinterpret_cast<uv_handle_t*>(this->uvHandle), std::addressof(sizeInt));

	if (err)
	{
		MS_THROW_ERROR("uv_recv_buffer_size() failed: %s", uv_strerror(err));
	}
}

void UdpSocketHandle::InternalClose()
{
	MS_TRACE();

	if (this->closed)
	{
		return;
	}

	this->closed = true;

	// Tell the UV handle that the UdpSocketHandle has been closed.
	this->uvHandle->data = nullptr;

	// Don't read more.
	const int err = uv_udp_recv_stop(this->uvHandle);

	if (err != 0)
	{
		MS_ABORT("uv_udp_recv_stop() failed: %s", uv_strerror(err));
	}

	uv_close(reinterpret_cast<uv_handle_t*>(this->uvHandle), static_cast<uv_close_cb>(onCloseUdp));
}

bool UdpSocketHandle::SetLocalAddress()
{
	MS_TRACE();

	int len = sizeof(this->localAddr);

	const int err = uv_udp_getsockname(
	  this->uvHandle, reinterpret_cast<sockaddr*>(std::addressof(this->localAddr)), std::addressof(len));

	if (err != 0)
	{
		MS_ERROR("uv_udp_getsockname() failed: %s", uv_strerror(err));

		return false;
	}

	int family;

	Utils::IP::GetAddressInfo(
	  reinterpret_cast<const sockaddr*>(std::addressof(this->localAddr)),
	  family,
	  this->localIp,
	  this->localPort);

	return true;
}

void UdpSocketHandle::OnUvRecvAlloc(size_t /*suggestedSize*/, uv_buf_t* buf)
{
	MS_TRACE();

	// Tell UV to write into the static buffer.
	buf->base = reinterpret_cast<char*>(ReadBuffer);

	// Give UV all the buffer space.
	buf->len = ReadBufferSize;
}

void UdpSocketHandle::OnUvRecv(
  ssize_t nread, const uv_buf_t* buf, const sockaddr* addr, unsigned int flags)
{
	MS_TRACE();

	// NOTE: Ignore if there is nothing to read or if it was an empty datagram.
	if (nread == 0)
	{
		return;
	}

	// Check flags.
	if ((flags & UV_UDP_PARTIAL) != 0)
	{
		MS_ERROR("received datagram was truncated due to insufficient buffer, ignoring it");

		return;
	}

	// Data received.
	if (nread > 0)
	{
		// Update received bytes.
		this->recvBytes += nread;

		// Notify the subclass.
		UserOnUdpDatagramReceived(reinterpret_cast<uint8_t*>(buf->base), nread, ReadBufferSize, addr);
	}
	// Some error.
	else
	{
		MS_DEBUG_DEV("read error: %s", uv_strerror(nread));
	}
}

void UdpSocketHandle::OnUvSend(int status, size_t len, const onSendCallback& cb)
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
		MS_DEBUG_DEV("send error: %s", uv_strerror(status));

		if (cb)
		{
			cb(SendResult::SOCKET_FAILED);
		}
	}
}
