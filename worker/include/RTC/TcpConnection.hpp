#ifndef MS_RTC_TCP_CONNECTION_HPP
#define MS_RTC_TCP_CONNECTION_HPP

#include "common.hpp"
#include "handles/SendCallbacks.hpp"
#include "handles/TcpConnectionHandle.hpp"
#include "handles/TimerHandleInterface.hpp"
#include "SharedInterface.hpp"
#include <string>

namespace RTC
{
	class TcpConnection : public TcpConnectionHandle, public TimerHandleInterface::Listener
	{
	public:
		class Listener
		{
		public:
			virtual ~Listener() = default;

		public:
			/**
			 * @remarks
			 * - The listener MUST NOT close the given `connection` synchronously.
			 *   Closing a TCP connection destroys it at once, and
			 *   `RTC::TcpConnection::UserOnTcpConnectionRead()` keeps using it after
			 *   this callback returns.
			 */
			virtual void OnTcpConnectionPacketReceived(
			  RTC::TcpConnection* connection,
			  const uint8_t* data,
			  size_t len,
			  size_t bufferLen,
			  int64_t receivedAtUs) = 0;
		};

	public:
		/**
		 * @param validationTimeoutMs - Time given to the connection to be
		 *   validated (see `Validate()`) before it is closed. If 0, the connection
		 *   is never closed for not being validated.
		 */
		TcpConnection(
		  Listener* listener,
		  SharedInterface* shared,
		  const std::string& announcedAddress,
		  size_t bufferSize,
		  int64_t validationTimeoutMs);

		~TcpConnection() override;

		const std::string& GetAnnouncedAddress() const
		{
			return this->announcedAddress;
		}

	public:
		void Send(const uint8_t* data, size_t len, onSendCallback cb);

		/**
		 * Tells that the protocol on top of the connection has accepted it, so it
		 * is no longer closed when the validation timeout expires.
		 */
		void Validate();

	public:
		// Pure virtual methods inherited from TcpConnectionHandle.

		void UserOnTcpConnectionRead() override;

	public:
		// Pure virtual methods inherited from TimerHandleInterface::Listener.

		void OnTimer(TimerHandleInterface* timer) override;

	private:
		Listener* const listener;
		SharedInterface* const shared;
		const std::string announcedAddress;
		/**
		 * Closes the connection if it is not validated in time.
		 */
		const std::unique_ptr<TimerHandleInterface> validationTimer;
		/**
		 * Where the latest frame starts.
		 */
		size_t frameStart{ 0 };
	};
} // namespace RTC

#endif
