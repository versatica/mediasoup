#ifndef MS_TCP_SERVER_HANDLE_HPP
#define MS_TCP_SERVER_HANDLE_HPP

#include "common.hpp"
#include "handles/TcpConnectionHandle.hpp"
#include <uv.h>
#include <ankerl/unordered_dense.h>
#include <string>

class TcpServerHandle : public TcpConnectionHandle::Listener
{
public:
	/**
	 * `uvHandle` must be an already initialized and bound `uv_tcp_t` pointer.
	 */
	explicit TcpServerHandle(uv_tcp_t* uvHandle);

	~TcpServerHandle() override;

public:
	void Dump(int indentation = 0) const;

	const sockaddr* GetLocalAddress() const
	{
		return reinterpret_cast<const sockaddr*>(std::addressof(this->localAddr));
	}

	int GetLocalFamily() const
	{
		return reinterpret_cast<const sockaddr*>(std::addressof(this->localAddr))->sa_family;
	}

	const std::string& GetLocalIp() const
	{
		return this->localIp;
	}

	uint16_t GetLocalPort() const
	{
		return this->localPort;
	}

	size_t GetNumConnections() const
	{
		return this->connections.size();
	}

	uint32_t GetSendBufferSize() const;

	void SetSendBufferSize(uint32_t size);

	uint32_t GetRecvBufferSize() const;

	void SetRecvBufferSize(uint32_t size);

protected:
	void AcceptTcpConnection(std::unique_ptr<TcpConnectionHandle> connection);

private:
	void InternalClose();

	bool SetLocalAddress();

public:
	// Pure virtual methods that must be implemented by the subclass.

	virtual void UserOnTcpConnectionAlloc() = 0;

	virtual void UserOnTcpConnectionClosed(TcpConnectionHandle* connection) = 0;

public:
	// Callbacks fired by UV events.

	void OnUvConnection(int status);

public:
	// Methods inherited from TcpConnectionHandle::Listener.

	void OnTcpConnectionClosed(TcpConnectionHandle* connection) override;

protected:
	sockaddr_storage localAddr{};
	std::string localIp;
	uint16_t localPort{ 0 };

private:
	// Allocated by this (may be passed by argument).

	uv_tcp_t* const uvHandle;

	// Others.

	ankerl::unordered_dense::map<TcpConnectionHandle*, std::unique_ptr<TcpConnectionHandle>> connections;
	bool closed{ false };
};

#endif
