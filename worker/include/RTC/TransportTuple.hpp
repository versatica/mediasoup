#ifndef MS_RTC_TRANSPORT_TUPLE_HPP
#define MS_RTC_TRANSPORT_TUPLE_HPP

#include "common.hpp"
#include "handles/SendCallbacks.hpp"
#include "RTC/Consts.hpp"
#include "RTC/StatsCollector.hpp"
#include "RTC/TcpConnection.hpp"
#include "RTC/TransportTypes.hpp"
#include "RTC/UdpSocket.hpp"
#include <FBS/RTC/TransportTuple.h>
#include <flatbuffers/flatbuffers.h>
#include <uv.h>
#include <string>
#include <string_view>

namespace RTC
{
	class TransportTuple
	{
	public:
		class TupleKey
		{
		private:
			friend class TransportTuple;

		public:
			TupleKey() = default;

			TupleKey(
			  RTC::TransportTypes::Protocol protocol,
			  const void* udpSocketOrTcpConnection,
			  const sockaddr* udpRemoteAddr);

			bool operator==(const TupleKey& other) const noexcept;

			bool operator!=(const TupleKey& other) const noexcept
			{
				return !(*this == other);
			}

		private:
			RTC::TransportTypes::Protocol protocol{ RTC::TransportTypes::Protocol::UDP };
			/**
			 * The local endpoint is identified by object pointer identity: the
			 * UdpSocket or the TcpConnection. For TCP the connection alone identifies
			 * the whole tuple, so `udpRemoteAddr` is unused.
			 */
			const void* udpSocketOrTcpConnection{ nullptr };
			const sockaddr* udpRemoteAddr{ nullptr };
		};

	public:
		struct TupleKeyHash
		{
			size_t operator()(const TupleKey& key) const noexcept;
		};

	public:
		/**
		 * @param statsId - Id of the tuple stats object. Empty for a tuple that is
		 *   not stored.
		 */
		TransportTuple(
		  RTC::UdpSocket* udpSocket, const sockaddr* udpRemoteAddr, std::string_view statsId = "");

		/**
		 * @param statsId - Id of the tuple stats object. Empty for a tuple that is
		 *   not stored.
		 */
		explicit TransportTuple(RTC::TcpConnection* tcpConnection, std::string_view statsId = "");

		/**
		 * @param statsId - Id of the tuple stats object.
		 */
		TransportTuple(const TransportTuple* tuple, std::string_view statsId);

		/**
		 * A copy would keep pointing to the UDP remote address stored in the copied
		 * tuple.
		 */
		TransportTuple(const TransportTuple&) = delete;

		TransportTuple& operator=(const TransportTuple&) = delete;

	public:
		void Dump(int indentation = 0) const;

		flatbuffers::Offset<FBS::RTC::TransportTuple> FillBuffer(
		  flatbuffers::FlatBufferBuilder& builder) const;

		/**
		 * Adds the tuple stats object of this tuple.
		 *
		 * @param timestamp - Time of the stats, in milliseconds since the Unix
		 *   epoch.
		 * @param transportStatsId - Id of the transport stats object.
		 * @param rtcp - Whether this is the RTCP tuple of a transport with RTCP not
		 *   multiplexed. Empty if the transport has no such tuple.
		 */
		void FillBufferStats(
		  flatbuffers::FlatBufferBuilder& builder,
		  RTC::StatsCollector& statsCollector,
		  int64_t timestamp,
		  const std::string& transportStatsId,
		  std::optional<bool> rtcp) const;

		void CloseTcpConnection();

		void ValidateTcpConnection();

		bool Compare(const TransportTuple* tuple) const;

		void Send(const uint8_t* data, size_t len, onSendCallback cb = {}) const;

		RTC::TransportTypes::Protocol GetProtocol() const
		{
			return this->protocol;
		}

		/**
		 * Bytes that every packet sent through this tuple carries on top of its own
		 * length, which is what the network sees but nothing in here counts.
		 *
		 * @remarks
		 * - It only contemplates IPv4 and IPv6 for the network layer and UDP and
		 *   TCP for the transport one, both without options, plus the length field
		 *   that frames a packet sent over TCP. Anything below that, such as the
		 *   Ethernet frame or a tunnel, is not counted.
		 */
		size_t GetPacketOverhead() const
		{
			size_t overhead{ 0 };

			switch (GetLocalAddress()->sa_family)
			{
				case AF_INET:
				{
					overhead += RTC::Consts::Ipv4HeaderSize;

					break;
				}

				case AF_INET6:
				{
					overhead += RTC::Consts::Ipv6HeaderSize;

					break;
				}

				default:
				{
					break;
				}
			}

			switch (this->protocol)
			{
				case RTC::TransportTypes::Protocol::UDP:
				{
					overhead += RTC::Consts::UdpHeaderSize;

					break;
				}

				case RTC::TransportTypes::Protocol::TCP:
				{
					overhead += RTC::Consts::TcpHeaderSize + RTC::Consts::TcpFramingSize;

					break;
				}
			}

			return overhead;
		}

		const sockaddr* GetLocalAddress() const
		{
			if (this->protocol == RTC::TransportTypes::Protocol::UDP)
			{
				return this->udpSocket->GetLocalAddress();
			}
			else
			{
				return this->tcpConnection->GetLocalAddress();
			}
		}

		const std::string& GetLocalAnnouncedAddress() const
		{
			if (this->protocol == RTC::TransportTypes::Protocol::UDP)
			{
				return this->udpSocket->GetAnnouncedAddress();
			}
			else
			{
				return this->tcpConnection->GetAnnouncedAddress();
			}
		}

		const sockaddr* GetRemoteAddress() const
		{
			if (this->protocol == RTC::TransportTypes::Protocol::UDP)
			{
				return this->udpRemoteAddr;
			}
			else
			{
				return this->tcpConnection->GetPeerAddress();
			}
		}

		size_t GetRecvBytes() const
		{
			if (this->protocol == RTC::TransportTypes::Protocol::UDP)
			{
				return this->udpSocket->GetRecvBytes();
			}
			else
			{
				return this->tcpConnection->GetRecvBytes();
			}
		}

		size_t GetSentBytes() const
		{
			if (this->protocol == RTC::TransportTypes::Protocol::UDP)
			{
				return this->udpSocket->GetSentBytes();
			}
			else
			{
				return this->tcpConnection->GetSentBytes();
			}
		}

		const TupleKey& GetTupleKey() const
		{
			return this->tupleKey;
		}

		const std::string& GetStatsId() const
		{
			return this->statsId;
		}

	private:
		void StoreUdpRemoteAddress();

	private:
		/**
		 * Id of the tuple stats object. Empty for a tuple that is not stored.
		 */
		const std::string statsId;
		RTC::UdpSocket* udpSocket{ nullptr };
		sockaddr* udpRemoteAddr{ nullptr };
		RTC::TcpConnection* tcpConnection{ nullptr };
		sockaddr_storage udpRemoteAddrStorage{};
		RTC::TransportTypes::Protocol protocol;
		TupleKey tupleKey;
	};
} // namespace RTC

#endif
