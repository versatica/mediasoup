#ifndef MS_TCP_CONNECTION_HANDLE_HPP
#define MS_TCP_CONNECTION_HANDLE_HPP

#include "common.hpp"
#include "handles/SendCallbacks.hpp"
#include <uv.h>
#include <string>

class TcpConnectionHandle
{
public:
	class Listener
	{
	public:
		virtual ~Listener() = default;

	public:
		virtual void OnTcpConnectionClosed(TcpConnectionHandle* connection) = 0;
	};

public:
	/**
	 * Struct for the data field of uv_req_t when writing into the connection.
	 */
	struct UvWriteData
	{
		explicit UvWriteData(size_t storeSize) : store(new uint8_t[storeSize]), storeSize(storeSize)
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
		const size_t storeSize;
		onSendCallback cb;
	};

public:
	explicit TcpConnectionHandle(size_t bufferSize);

	TcpConnectionHandle& operator=(const TcpConnectionHandle&) = delete;

	TcpConnectionHandle(const TcpConnectionHandle&) = delete;

	virtual ~TcpConnectionHandle();

public:
	/**
	 * Closes the connection and notifies the listener. The socket is closed once
	 * pending data is sent, or after a few seconds if the peer does not accept it.
	 */
	void TriggerClose();

	bool IsClosed() const
	{
		return this->closed;
	}

	void Dump(int indentation = 0) const;

	void Setup(
	  Listener* listener, sockaddr_storage* localAddr, const std::string& localIp, uint16_t localPort);

	uv_tcp_t* GetUvHandle() const
	{
		return this->uvHandle;
	}

	bool Start() noexcept;

	void Write(const uint8_t* data1, size_t len1, const uint8_t* data2, size_t len2, onSendCallback cb);

	void ErrorReceiving();

	const sockaddr* GetLocalAddress() const
	{
		return reinterpret_cast<const sockaddr*>(this->localAddr);
	}

	int GetLocalFamily() const
	{
		return reinterpret_cast<const sockaddr*>(this->localAddr)->sa_family;
	}

	const std::string& GetLocalIp() const
	{
		return this->localIp;
	}

	uint16_t GetLocalPort() const
	{
		return this->localPort;
	}

	const sockaddr* GetPeerAddress() const
	{
		return reinterpret_cast<const sockaddr*>(std::addressof(this->peerAddr));
	}

	const std::string& GetPeerIp() const
	{
		return this->peerIp;
	}

	uint16_t GetPeerPort() const
	{
		return this->peerPort;
	}

	size_t GetRecvBytes() const
	{
		return this->recvBytes;
	}

	size_t GetSentBytes() const
	{
		return this->sentBytes;
	}

private:
	void InternalClose();

	bool SetPeerAddress();

public:
	// Callbacks fired by UV events.

	void OnUvReadAlloc(size_t suggestedSize, uv_buf_t* buf);

	void OnUvRead(ssize_t nread, const uv_buf_t* buf);

	void OnUvWrite(int status, size_t len, const onSendCallback& cb);

public:
	// Pure virtual methods that must be implemented by the subclass.

	virtual void UserOnTcpConnectionRead() = 0;

protected:
	const size_t bufferSize;
	uint8_t* buffer{ nullptr };
	size_t bufferDataLen{ 0 };
	std::string localIp;
	uint16_t localPort{ 0 };
	sockaddr_storage peerAddr{};
	std::string peerIp;
	uint16_t peerPort{ 0 };

private:
	Listener* listener{ nullptr };
	uv_tcp_t* uvHandle;
	sockaddr_storage* localAddr{ nullptr };
	bool closed{ false };
	size_t recvBytes{ 0 };
	size_t sentBytes{ 0 };
	bool isClosedByPeer{ false };
	bool hasError{ false };
};

#endif
