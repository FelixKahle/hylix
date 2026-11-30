// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <variant>

#include "gtest/gtest.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HighsIis.h"

#include "hylix/backend/conversions.h"
#include "hylix/foundation/attributes.h"
#include "hylix/model/objective_sense.h"
#include "hylix/model/variable_spec.h"
#include "hylix/solve/basis.h"
#include "hylix/solve/events.h"
#include "hylix/solve/iis.h"
#include "hylix/solve/outcome.h"
#include "hylix/solve/solve_error.h"

namespace hylix
{
    namespace
    {

        TEST(ConversionsTest, AVariableTypeBecomesHighsKindAndBack)
        {
            EXPECT_EQ(highs_variable_type(VariableType::kContinuous), HighsVarType::kContinuous);
            EXPECT_EQ(highs_variable_type(VariableType::kInteger), HighsVarType::kInteger);
            EXPECT_EQ(variable_type_of(HighsVarType::kContinuous), VariableType::kContinuous);
            EXPECT_EQ(variable_type_of(HighsVarType::kInteger), VariableType::kInteger);
        }

        TEST(ConversionsTest, AnObjectiveSenseBecomesHighsSenseAndBack)
        {
            EXPECT_EQ(highs_objective_sense(ObjectiveSense::kMinimize), ObjSense::kMinimize);
            EXPECT_EQ(highs_objective_sense(ObjectiveSense::kMaximize), ObjSense::kMaximize);
            EXPECT_EQ(objective_sense_of(ObjSense::kMinimize), ObjectiveSense::kMinimize);
            EXPECT_EQ(objective_sense_of(ObjSense::kMaximize), ObjectiveSense::kMaximize);
        }

        TEST(ConversionsTest, ABasisStatusBecomesHighsStatusAndBack)
        {
            EXPECT_EQ(highs_basis_status(BasisStatus::kAtLower), HighsBasisStatus::kLower);
            EXPECT_EQ(highs_basis_status(BasisStatus::kBasic), HighsBasisStatus::kBasic);
            EXPECT_EQ(highs_basis_status(BasisStatus::kAtUpper), HighsBasisStatus::kUpper);
            EXPECT_EQ(highs_basis_status(BasisStatus::kFreeAtZero), HighsBasisStatus::kZero);
            EXPECT_EQ(highs_basis_status(BasisStatus::kNonbasic), HighsBasisStatus::kNonbasic);
            EXPECT_EQ(basis_status_of(HighsBasisStatus::kLower), BasisStatus::kAtLower);
            EXPECT_EQ(basis_status_of(HighsBasisStatus::kBasic), BasisStatus::kBasic);
            EXPECT_EQ(basis_status_of(HighsBasisStatus::kUpper), BasisStatus::kAtUpper);
            EXPECT_EQ(basis_status_of(HighsBasisStatus::kZero), BasisStatus::kFreeAtZero);
            EXPECT_EQ(basis_status_of(HighsBasisStatus::kNonbasic), BasisStatus::kNonbasic);
        }

#if HYLIX_ASSERTIONS_ON

        TEST(ConversionsDeathTest, ABasisStatusThatIsNoEnumeratorDies)
        {
            EXPECT_DEATH(static_cast<void>(highs_basis_status(static_cast<BasisStatus>(9))),
                         "called `highs_basis_status` with the status 9, which is no enumerator");
            EXPECT_DEATH(static_cast<void>(basis_status_of(static_cast<HighsBasisStatus>(9))),
                         "called `basis_status_of` with the status 9 of highs, which is no enumerator");
        }

#endif

        // What `status` means, as the stop reason it gives; `kUnknown` where it gives none, which no test expects.
        StopReason reason_of(const HighsModelStatus status)
        {
            const StatusMeaning meaning = meaning_of(status);
            const StopReason* const reason = std::get_if<StopReason>(&meaning);
            return reason == nullptr ? StopReason::kUnknown : *reason;
        }

        // What `status` means, as the error it gives; `kNoStatus` where it gives none, which no test expects.
        SolveError error_of(const HighsModelStatus status)
        {
            const StatusMeaning meaning = meaning_of(status);
            const SolveError* const error = std::get_if<SolveError>(&meaning);
            return error == nullptr ? SolveError::kNoStatus : *error;
        }

        TEST(ConversionsTest, AnAnswerOfHighsMeansItsOutcome)
        {
            EXPECT_TRUE(std::holds_alternative<OptimalStatus>(meaning_of(HighsModelStatus::kOptimal)));
            EXPECT_TRUE(std::holds_alternative<EmptyStatus>(meaning_of(HighsModelStatus::kModelEmpty)));
            EXPECT_TRUE(std::holds_alternative<Infeasible>(meaning_of(HighsModelStatus::kInfeasible)));
            EXPECT_TRUE(std::holds_alternative<Unbounded>(meaning_of(HighsModelStatus::kUnbounded)));
            EXPECT_TRUE(
                std::holds_alternative<InfeasibleOrUnbounded>(meaning_of(HighsModelStatus::kUnboundedOrInfeasible)));
            EXPECT_TRUE(std::holds_alternative<InterruptStatus>(meaning_of(HighsModelStatus::kInterrupt)));
        }

        TEST(ConversionsTest, AStatusOfALimitMeansTheReasonOfTheSameName)
        {
            EXPECT_EQ(reason_of(HighsModelStatus::kTimeLimit), StopReason::kTimeLimit);
            EXPECT_EQ(reason_of(HighsModelStatus::kIterationLimit), StopReason::kIterationLimit);
            EXPECT_EQ(reason_of(HighsModelStatus::kObjectiveBound), StopReason::kObjectiveBound);
            EXPECT_EQ(reason_of(HighsModelStatus::kObjectiveTarget), StopReason::kObjectiveTarget);
            EXPECT_EQ(reason_of(HighsModelStatus::kSolutionLimit), StopReason::kSearchLimit);
            EXPECT_EQ(reason_of(HighsModelStatus::kUnknown), StopReason::kUnknown);
            EXPECT_EQ(reason_of(HighsModelStatus::kHighsInterrupt), StopReason::kUnknown);
            EXPECT_TRUE(std::holds_alternative<StopReason>(meaning_of(HighsModelStatus::kUnknown)));
        }

        TEST(ConversionsTest, AStatusOfAFailureMeansItsError)
        {
            EXPECT_EQ(error_of(HighsModelStatus::kNotset), SolveError::kNoStatus);
            EXPECT_EQ(error_of(HighsModelStatus::kLoadError), SolveError::kLoadError);
            EXPECT_EQ(error_of(HighsModelStatus::kModelError), SolveError::kModelError);
            EXPECT_EQ(error_of(HighsModelStatus::kPresolveError), SolveError::kPresolveError);
            EXPECT_EQ(error_of(HighsModelStatus::kSolveError), SolveError::kSolveError);
            EXPECT_EQ(error_of(HighsModelStatus::kPostsolveError), SolveError::kPostsolveError);
            EXPECT_EQ(error_of(HighsModelStatus::kMemoryLimit), SolveError::kMemoryLimit);
            EXPECT_TRUE(std::holds_alternative<SolveError>(meaning_of(HighsModelStatus::kNotset)));
        }

        TEST(ConversionsTest, AKindOfALineOfHighsBecomesItsLevel)
        {
            EXPECT_EQ(log_level_of(HighsLogType::kInfo), LogLevel::kInfo);
            EXPECT_EQ(log_level_of(HighsLogType::kDetailed), LogLevel::kDetailed);
            EXPECT_EQ(log_level_of(HighsLogType::kVerbose), LogLevel::kVerbose);
            EXPECT_EQ(log_level_of(HighsLogType::kWarning), LogLevel::kWarning);
            EXPECT_EQ(log_level_of(HighsLogType::kError), LogLevel::kError);
        }

        TEST(ConversionsTest, AStatusOfTheBoundsOfAMemberBecomesWhichBoundsArePartOfTheSubsystem)
        {
            EXPECT_EQ(iis_bound_of(kIisBoundStatusLower), IisBound::kLower);
            EXPECT_EQ(iis_bound_of(kIisBoundStatusUpper), IisBound::kUpper);
            EXPECT_EQ(iis_bound_of(kIisBoundStatusBoxed), IisBound::kBoth);
        }

        TEST(ConversionsTest, AStatusOfASubsystemBecomesHowFarItIsProved)
        {
            EXPECT_EQ(iis_reduction_of(kIisModelStatusIrreducible), IisReduction::kIrreducible);
            EXPECT_EQ(iis_reduction_of(kIisModelStatusReducible), IisReduction::kNotReduced);
            EXPECT_EQ(iis_reduction_of(kIisModelStatusTimeLimit), IisReduction::kStoppedByTimeLimit);
        }

#if HYLIX_ASSERTIONS_ON

        TEST(ConversionsDeathTest, AStatusOfHighsNoMemberOrSubsystemHasDies)
        {
            EXPECT_DEATH(static_cast<void>(iis_bound_of(kIisBoundStatusDropped)),
                         "called `iis_bound_of` with the status -1 of highs, which is no bound of a member");
            EXPECT_DEATH(static_cast<void>(iis_bound_of(kIisBoundStatusFree)),
                         "called `iis_bound_of` with the status 1 of highs, which is no bound of a member");
            EXPECT_DEATH(static_cast<void>(iis_reduction_of(kIisModelStatusFeasible)),
                         "called `iis_reduction_of` with the status -1 of highs, under which it reports no subsystem");
        }

        TEST(ConversionsDeathTest, AKindOfHighsTheLibraryHasNoTypeForDies)
        {
            EXPECT_DEATH(static_cast<void>(variable_type_of(HighsVarType::kSemiContinuous)),
                         "called `variable_type_of` with the kind 2 of highs, which is neither continuous nor integer");
        }

#endif

    } // namespace
} // namespace hylix
