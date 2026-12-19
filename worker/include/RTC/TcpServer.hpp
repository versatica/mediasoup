#ifndef MS_RTC_TCP_SERVER_HPP
#define MS_RTC_TCP_SERVER_HPP

#include "common.hpp"
#include "handles/TcpConnectionHandle.hpp"
#include "handles/TcpServerHandle.hpp"
#include "RTC/PortManager.hpp"
#include "RTC/TcpConnection.hpp"
#include "RTC/TransportTypes.hpp"
#include <string>

namespace RTC
{
	class TcpServer : public TcpServerHandle
	{
	public:
		class Listener
		{
		public:
			virtual ~Listener() = default;

		public:
			virtual void OnRtcTcpConnectionClosed(
			  RTC::TcpServer* tcpServer, RTC::TcpConnection* connection) = 0;
		};

	public:
		TcpServer(
		  Listener* listener,
		  RTC::TcpConnection::Listener* connListener,
		  SharedInterface* shared,
		  std::string& ip,
		  const std::string& announcedAddress,
		  uint16_t port,
		  const RTC::TransportTypes::SocketFlags& flags,
		  int64_t validationTimeoutMs);

		TcpServer(
		  Listener* listener,
		  RTC::TcpConnection::Listener* connListener,
		  SharedInterface* shared,
		  std::string& ip,
		  const std::string& announcedAddress,
		  uint16_t minPort,
		  uint16_t maxPort,
		  const RTC::TransportTypes::SocketFlags& flags,
		  int64_t validationTimeoutMs,
		  RTC::PortManager::PortRangeKey& portRangeKey);

		~TcpServer() override;

		const std::string& GetAnnouncedAddress() const
		{
			return this->announcedAddress;
		}

	public:
		// Pure virtual methods inherited from TcpServerHandle.

		void UserOnTcpConnectionAlloc() override;

		void UserOnTcpConnectionClosed(TcpConnectionHandle* connection) override;

	private:
		Listener* const listener;
		RTC::TcpConnection::Listener* const connListener;
		SharedInterface* const shared;
		const std::string announcedAddress;
		/**
		 * Time given to each accepted connection to be validated before it is
		 * closed. If 0, connections are never closed for not being validated.
		 */
		const int64_t validationTimeoutMs;
		const bool fixedPort;
		const RTC::PortManager::PortRangeKey portRangeKey;
	};
} // namespace RTC

#endif
