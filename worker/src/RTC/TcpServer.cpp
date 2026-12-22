#define MS_CLASS "RTC::TcpServer"
// #define MS_LOG_DEV_LEVEL 3

#include "RTC/TcpServer.hpp"
#include "Logger.hpp"
#include "RTC/Consts.hpp"
#include <limits> // std::numeric_limits

namespace RTC
{
	/* Static. */

	// Room for the largest RFC 4571 frame, made of the 2-byte LENGTH field plus
	// the largest packet it can announce.
	static constexpr size_t TcpConnectionBufferSize{ RTC::Consts::TcpFramingSize +
	                                                 std::numeric_limits<uint16_t>::max() };

	/* Instance methods. */

	TcpServer::TcpServer(
	  Listener* listener,
	  RTC::TcpConnection::Listener* connListener,
	  SharedInterface* shared,
	  std::string& ip,
	  const std::string& announcedAddress,
	  uint16_t port,
	  const RTC::TransportTypes::SocketFlags& flags,
	  int64_t validationTimeoutMs)
	  : // This may throw.
	    TcpServerHandle::TcpServerHandle(RTC::PortManager::BindTcp(ip, port, flags)),
	    listener(listener),
	    connListener(connListener),
	    shared(shared),
	    announcedAddress(announcedAddress),
	    validationTimeoutMs(validationTimeoutMs),
	    fixedPort(true)
	{
		MS_TRACE();
	}

	TcpServer::TcpServer(
	  Listener* listener,
	  RTC::TcpConnection::Listener* connListener,
	  SharedInterface* shared,
	  std::string& ip,
	  const std::string& announcedAddress,
	  uint16_t minPort,
	  uint16_t maxPort,
	  const RTC::TransportTypes::SocketFlags& flags,
	  int64_t validationTimeoutMs,
	  RTC::PortManager::PortRangeKey& portRangeKey)
	  : // This may throw.
	    TcpServerHandle::TcpServerHandle(
	      RTC::PortManager::BindTcp(ip, minPort, maxPort, flags, portRangeKey)),
	    listener(listener),
	    connListener(connListener),
	    shared(shared),
	    announcedAddress(announcedAddress),
	    validationTimeoutMs(validationTimeoutMs),
	    fixedPort(false),
	    portRangeKey(portRangeKey)
	{
		MS_TRACE();
	}

	TcpServer::~TcpServer()
	{
		MS_TRACE();

		if (!this->fixedPort)
		{
			RTC::PortManager::Unbind(this->portRangeKey, this->localPort);
		}
	}

	void TcpServer::UserOnTcpConnectionAlloc()
	{
		MS_TRACE();

		// Allocate a new RTC::TcpConnection for the TcpServer to handle it, and
		// accept it.
		AcceptTcpConnection(
		  std::make_unique<RTC::TcpConnection>(
		    this->connListener,
		    this->shared,
		    this->announcedAddress,
		    TcpConnectionBufferSize,
		    this->validationTimeoutMs));
	}

	void TcpServer::UserOnTcpConnectionClosed(TcpConnectionHandle* connection)
	{
		MS_TRACE();

		this->listener->OnRtcTcpConnectionClosed(this, static_cast<RTC::TcpConnection*>(connection));
	}
} // namespace RTC
