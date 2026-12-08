#include "common.hpp"
#include "MediaSoupErrors.hpp"
#include "RTC/SCTP/packet/Chunk.hpp"
#include "RTC/SCTP/packet/chunks/AbortAssociationChunk.hpp"
#include "RTC/SCTP/packet/chunks/InitChunk.hpp"
#include "RTC/SCTP/packet/errorCauses/OutOfResourceErrorCause.hpp"
#include "RTC/SCTP/packet/errorCauses/ProtocolViolationErrorCause.hpp"
#include "RTC/SCTP/packet/parameters/ForwardTsnSupportedParameter.hpp"
#include "RTC/SCTP/packet/parameters/ZeroChecksumAcceptableParameter.hpp"
#include "test/include/RTC/SCTP/sctpCommon.hpp"
#include <catch2/catch_test_macros.hpp>

SCENARIO("SCTP Chunk", "[serializable][sctp][chunk]")
{
	sctpCommon::ResetBuffers();

	SECTION("alignof() SCTP structs")
	{
		REQUIRE(alignof(RTC::SCTP::Chunk::ChunkHeader) == 2);
		REQUIRE(alignof(RTC::SCTP::Chunk::ChunkFlags) == 1);
	}

	SECTION(
	  "Chunk::BuildParameterInPlace() and Chunk::AddParameter() throw if the Chunk needs consolidation")
	{
		const std::unique_ptr<RTC::SCTP::InitChunk> chunk{ RTC::SCTP::InitChunk::Factory(
			sctpCommon::FactoryBuffer, 1000) };

		REQUIRE(chunk->NeedsConsolidation() == false);

		const auto* const parameter1 =
		  chunk->BuildParameterInPlace<RTC::SCTP::ForwardTsnSupportedParameter>();

		REQUIRE(chunk->NeedsConsolidation() == true);

		// We didn't call `parameter1->Consolidate()` yet so this must throw.
		REQUIRE_THROWS_AS(
		  chunk->BuildParameterInPlace<RTC::SCTP::ZeroChecksumAcceptableParameter>(), MediaSoupError);

		const std::unique_ptr<RTC::SCTP::ZeroChecksumAcceptableParameter> parameter2{
			RTC::SCTP::ZeroChecksumAcceptableParameter::Factory(
			  sctpCommon::FactoryBuffer + 1000, sizeof(sctpCommon::FactoryBuffer) - 1000)
		};

		// We didn't call `parameter1->Consolidate()` yet so this must throw.
		REQUIRE_THROWS_AS(chunk->AddParameter(parameter2.get()), MediaSoupError);

		parameter1->Consolidate();

		REQUIRE(chunk->NeedsConsolidation() == false);

		// This shouldn't throw now.
		const auto* const parameter3 =
		  chunk->BuildParameterInPlace<RTC::SCTP::ZeroChecksumAcceptableParameter>();

		REQUIRE(chunk->NeedsConsolidation() == true);

		parameter3->Consolidate();

		REQUIRE(chunk->NeedsConsolidation() == false);

		const std::unique_ptr<RTC::SCTP::ZeroChecksumAcceptableParameter> parameter4{
			RTC::SCTP::ZeroChecksumAcceptableParameter::Factory(
			  sctpCommon::FactoryBuffer + 1000, sizeof(sctpCommon::FactoryBuffer) - 1000)
		};

		// This shouldn't throw now.
		chunk->AddParameter(parameter4.get());

		REQUIRE(chunk->NeedsConsolidation() == false);
	}

	SECTION(
	  "Chunk::BuildErrorCauseInPlace() and Chunk::AddErrorCause() throw if the Chunk needs consolidation")
	{
		const std::unique_ptr<RTC::SCTP::AbortAssociationChunk> chunk{
			RTC::SCTP::AbortAssociationChunk::Factory(sctpCommon::FactoryBuffer, 1000)
		};

		REQUIRE(chunk->NeedsConsolidation() == false);

		const auto* const errorCause1 =
		  chunk->BuildErrorCauseInPlace<RTC::SCTP::OutOfResourceErrorCause>();

		REQUIRE(chunk->NeedsConsolidation() == true);

		// We didn't call `errorCause1->Consolidate()` yet so this must throw.
		REQUIRE_THROWS_AS(
		  chunk->BuildErrorCauseInPlace<RTC::SCTP::ProtocolViolationErrorCause>(), MediaSoupError);

		const std::unique_ptr<RTC::SCTP::ProtocolViolationErrorCause> errorCause2{
			RTC::SCTP::ProtocolViolationErrorCause::Factory(
			  sctpCommon::FactoryBuffer + 1000, sizeof(sctpCommon::FactoryBuffer) - 1000)
		};

		// We didn't call `errorCause1->Consolidate()` yet so this must throw.
		REQUIRE_THROWS_AS(chunk->AddErrorCause(errorCause2.get()), MediaSoupError);

		errorCause1->Consolidate();

		REQUIRE(chunk->NeedsConsolidation() == false);

		// This shouldn't throw now.
		const auto* const errorCause3 =
		  chunk->BuildErrorCauseInPlace<RTC::SCTP::ProtocolViolationErrorCause>();

		REQUIRE(chunk->NeedsConsolidation() == true);

		errorCause3->Consolidate();

		REQUIRE(chunk->NeedsConsolidation() == false);

		const std::unique_ptr<RTC::SCTP::ProtocolViolationErrorCause> errorCause4{
			RTC::SCTP::ProtocolViolationErrorCause::Factory(
			  sctpCommon::FactoryBuffer + 1000, sizeof(sctpCommon::FactoryBuffer) - 1000)
		};

		// This shouldn't throw now.
		chunk->AddErrorCause(errorCause4.get());

		REQUIRE(chunk->NeedsConsolidation() == false);
	}

	SECTION("Parameter::Discard() removes the parameter being built in place")
	{
		const std::unique_ptr<RTC::SCTP::InitChunk> chunk{ RTC::SCTP::InitChunk::Factory(
			sctpCommon::FactoryBuffer, 1000) };

		REQUIRE(chunk->GetLength() == 20);

		const auto* const parameter1 =
		  chunk->BuildParameterInPlace<RTC::SCTP::ZeroChecksumAcceptableParameter>();

		// The Chunk length doesn't include the parameter being built in place.
		REQUIRE(chunk->GetLength() == 20);
		REQUIRE(parameter1->GetLength() == 8);
		REQUIRE(chunk->NeedsConsolidation() == true);

		parameter1->Discard();

		REQUIRE(chunk->NeedsConsolidation() == false);
		REQUIRE(chunk->GetLength() == 20);
		REQUIRE(chunk->GetParametersCount() == 0);

		// Another parameter is built in the same place.
		const auto* const parameter2 =
		  chunk->BuildParameterInPlace<RTC::SCTP::ForwardTsnSupportedParameter>();

		REQUIRE(parameter2->GetBuffer() == chunk->GetBuffer() + 20);

		parameter2->Consolidate();

		REQUIRE(chunk->GetLength() == 24);
		REQUIRE(chunk->GetParametersCount() == 1);
		REQUIRE(chunk->GetParameterAt(0) == parameter2);

		// `Consolidate()` or `Discard()` can only be called once.
		REQUIRE_THROWS_AS(parameter2->Consolidate(), MediaSoupError);
		REQUIRE_THROWS_AS(parameter2->Discard(), MediaSoupError);
	}

	SECTION("ErrorCause::Discard() removes the error cause being built in place")
	{
		const std::unique_ptr<RTC::SCTP::AbortAssociationChunk> chunk{
			RTC::SCTP::AbortAssociationChunk::Factory(sctpCommon::FactoryBuffer, 1000)
		};

		REQUIRE(chunk->GetLength() == 4);

		const auto* const errorCause1 =
		  chunk->BuildErrorCauseInPlace<RTC::SCTP::OutOfResourceErrorCause>();

		// The Chunk length doesn't include the error cause being built in place.
		REQUIRE(chunk->GetLength() == 4);
		REQUIRE(errorCause1->GetLength() == 4);
		REQUIRE(chunk->NeedsConsolidation() == true);

		errorCause1->Discard();

		REQUIRE(chunk->NeedsConsolidation() == false);
		REQUIRE(chunk->GetLength() == 4);
		REQUIRE(chunk->GetErrorCausesCount() == 0);

		// Another error cause is built in the same place.
		const auto* const errorCause2 =
		  chunk->BuildErrorCauseInPlace<RTC::SCTP::ProtocolViolationErrorCause>();

		REQUIRE(errorCause2->GetBuffer() == chunk->GetBuffer() + 4);

		errorCause2->Consolidate();

		REQUIRE(chunk->GetLength() == 8);
		REQUIRE(chunk->GetErrorCausesCount() == 1);
		REQUIRE(chunk->GetErrorCauseAt(0) == errorCause2);

		// `Consolidate()` or `Discard()` can only be called once.
		REQUIRE_THROWS_AS(errorCause2->Consolidate(), MediaSoupError);
		REQUIRE_THROWS_AS(errorCause2->Discard(), MediaSoupError);
	}
}
