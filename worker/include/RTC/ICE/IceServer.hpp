#ifndef MS_RTC_ICE_ICE_SERVER_HPP
#define MS_RTC_ICE_ICE_SERVER_HPP

#include "common.hpp"
#include "handles/TimerHandleInterface.hpp"
#include "RTC/ICE/StunPacket.hpp"
#include "RTC/TransportTuple.hpp"
#include "SharedInterface.hpp"
#include <FBS/webRtcTransport.h>
#include <ankerl/unordered_dense.h>
#include <list>
#include <string>
#include <string_view>

namespace RTC
{
	namespace ICE
	{
		class IceServer : public TimerHandleInterface::Listener
		{
		public:
			enum class IceState : uint8_t
			{
				NEW = 1,
				CONNECTED,
				COMPLETED,
				DISCONNECTED
			};

		public:
			class Listener
			{
			public:
				virtual ~Listener() = default;

			public:
				/**
				 * These callbacks are guaranteed to be called before `ProcessStunPacket()`
				 * returns, so the given pointers are still usable.
				 */
				virtual void OnIceServerSendStunPacket(
				  RTC::ICE::IceServer* iceServer,
				  const RTC::ICE::StunPacket* packet,
				  const RTC::TransportTuple* tuple) = 0;

				virtual void OnIceServerLocalUsernameFragmentAdded(
				  RTC::ICE::IceServer* iceServer, const std::string& usernameFragment) = 0;

				virtual void OnIceServerLocalUsernameFragmentRemoved(
				  RTC::ICE::IceServer* iceServer, const std::string& usernameFragment) = 0;

				virtual void OnIceServerTupleAdded(
				  RTC::ICE::IceServer* iceServer, RTC::TransportTuple* tuple) = 0;

				virtual void OnIceServerTupleRemoved(
				  RTC::ICE::IceServer* iceServer, RTC::TransportTuple* tuple) = 0;

				virtual void OnIceServerSelectedTuple(
				  RTC::ICE::IceServer* iceServer, const RTC::TransportTuple* tuple) = 0;

				virtual void OnIceServerConnected(RTC::ICE::IceServer* iceServer) = 0;

				virtual void OnIceServerCompleted(RTC::ICE::IceServer* iceServer) = 0;

				virtual void OnIceServerDisconnected(RTC::ICE::IceServer* iceServer) = 0;
			};

		public:
			static const std::string& IceStateToString(IceState iceState);

			static FBS::WebRtcTransport::IceState IceStateToFbs(IceState state);

		private:
			static const ankerl::unordered_dense::map<IceState, std::string> IceState2String;

		public:
			IceServer(
			  Listener* listener,
			  SharedInterface* shared,
			  const std::string& usernameFragment,
			  const std::string& password,
			  uint8_t consentTimeoutSec);

			~IceServer() override;

		public:
			void Dump(int indentation = 0) const;

			void ProcessStunPacket(const RTC::ICE::StunPacket* packet, RTC::TransportTuple* tuple);

			const std::string& GetUsernameFragment() const
			{
				return this->usernameFragment;
			}

			const std::string& GetPassword() const
			{
				return this->password;
			}

			IceState GetState() const
			{
				return this->state;
			}

			const std::list<RTC::TransportTuple>& GetTuples() const
			{
				return this->tuples;
			}

			RTC::TransportTuple* GetSelectedTuple() const
			{
				return this->selectedTuple;
			}

			/**
			 * Number of times the selected tuple has changed, counting also going from
			 * having none to having one and the other way around.
			 */
			uint32_t GetSelectedTupleChanges() const
			{
				return this->selectedTupleChanges;
			}

			void RestartIce(const std::string& usernameFragment, const std::string& password);

			bool IsValidTuple(const RTC::TransportTuple* tuple) const;

			void RemoveTuple(RTC::TransportTuple* tuple);

			/**
			 * This should be just called in 'connected' or 'completed' state and the
			 * given tuple must be an already valid tuple.
			 */
			void MayForceSelectedTuple(const RTC::TransportTuple* tuple);

		private:
			void ProcessStunRequest(const RTC::ICE::StunPacket* request, RTC::TransportTuple* tuple);

			void ProcessStunIndication(const RTC::ICE::StunPacket* indication);

			void ProcessStunResponse(const RTC::ICE::StunPacket* response);

			void SendStunErrorResponse(
			  const RTC::ICE::StunPacket* request,
			  RTC::TransportTuple* tuple,
			  uint16_t errorCode,
			  std::string_view reasonPhrase);

			void HandleTuple(
			  RTC::TransportTuple* tuple, bool hasUseCandidate, bool hasNomination, uint32_t nomination);

			/**
			 * Stores the given tuple and returns its stored address.
			 */
			RTC::TransportTuple* AddTuple(RTC::TransportTuple* tuple);

			/**
			 * If the given tuple exists, returns its stored address, `nullptr` otherwise.
			 */
			RTC::TransportTuple* GetStoredTuple(const RTC::TransportTuple* tuple) const;

			/**
			 * Sets the given tuple as the selected tuple.
			 *
			 * @remarks
			 * - The given tuple MUST be already stored within the list.
			 */
			void SetSelectedTuple(RTC::TransportTuple* storedTuple);

			bool IsConsentCheckSupported() const
			{
				return this->consentTimeoutMs != 0;
			}

			bool IsConsentCheckRunning() const
			{
				return (this->consentCheckTimer && this->consentCheckTimer->IsActive());
			}

			void StartConsentCheck();

			void RestartConsentCheck();

			void StopConsentCheck();

		public:
			// Pure virtual methods inherited from TimerHandleInterface::Listener.

			void OnTimer(TimerHandleInterface* timer) override;

		private:
			Listener* const listener;
			SharedInterface* const shared;
			std::string usernameFragment;
			std::string password;
			int64_t consentTimeoutMs;
			std::string oldUsernameFragment;
			std::string oldPassword;
			IceState state{ IceState::NEW };
			uint32_t remoteNomination{ 0 };
			std::list<RTC::TransportTuple> tuples;
			RTC::TransportTuple* selectedTuple{ nullptr };
			uint32_t selectedTupleChanges{ 0 };
			std::unique_ptr<TimerHandleInterface> consentCheckTimer;
			bool isRemovingTuples{ false };
		};
	} // namespace ICE
} // namespace RTC

#endif
