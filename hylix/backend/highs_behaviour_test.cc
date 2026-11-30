// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The behaviour of HiGHS that the library rests on, each fact pinned by a test
// that calls HiGHS itself and reads what it does. The library's preconditions
// are written so that HiGHS never refuses what the library hands it, and its
// outcomes are read from what HiGHS reports; both hold only as long as HiGHS
// behaves as it does here. Where a later HiGHS behaves otherwise, the test of
// that fact fails and names it.
//
// No test here uses the library. Each solve sets a time limit far above what
// its model needs, so that a defect ends as a failed expectation.

#include <algorithm>
#include <array>
#include <cmath>
#include <concepts>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include "highs/Highs.h"
#include "highs/io/HighsIO.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HStruct.h"
#include "highs/lp_data/HighsCallback.h"
#include "highs/lp_data/HighsInfo.h"
#include "highs/lp_data/HighsLp.h"
#include "highs/lp_data/HighsOptions.h"
#include "highs/lp_data/HighsStatus.h"
#include "highs/util/HighsInt.h"
#include "highs/util/HighsSparseMatrix.h"

#include "hylix/testing/highs_hand_models.h"

namespace hylix
{
    namespace
    {

        using ::testing::DoubleNear;
        using ::testing::ElementsAre;

        // How far an answer of the solver may lie from the one worked by hand.
        constexpr double kTolerance = 1e-9;

        TEST(HighsBehaviourTest, InfinityIsTheInfinityOfDouble)
        {
            EXPECT_EQ(kHighsInf, std::numeric_limits<double>::infinity());
        }

        TEST(HighsBehaviourTest, AnIndexHas32Bits)
        {
            EXPECT_EQ(sizeof(HighsInt), sizeof(std::int32_t));
        }

        // Maximise x + 2y with x + y <= 4, 0 <= x <= 3, 0 <= y <= 2.5.
        // The optimum is y at its bound and x filling the row: x = 1.5, y = 2.5,
        // with the objective 6.5.
        TEST(HighsBehaviourTest, ATwoVariableProgramIsSolvedToItsOptimum)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(1.0, 0.0, 3.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(2.0, 0.0, 2.5, 0, nullptr, nullptr), HighsStatus::kOk);
            const std::array<HighsInt, 2> columns = {0, 1};
            const std::array<double, 2> coefficients = {1.0, 1.0};
            ASSERT_EQ(highs.addRow(-kHighsInf, 4.0, 2, columns.data(), coefficients.data()), HighsStatus::kOk);
            ASSERT_EQ(highs.changeObjectiveSense(ObjSense::kMaximize), HighsStatus::kOk);

            ASSERT_EQ(highs.run(), HighsStatus::kOk);

            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
            EXPECT_THAT(highs.getSolution().col_value,
                        ElementsAre(DoubleNear(1.5, kTolerance), DoubleNear(2.5, kTolerance)));
            EXPECT_NEAR(highs.getInfo().objective_function_value, 6.5, kTolerance);
        }

        TEST(HighsBehaviourTest, ARowThatNamesAColumnTwiceIsRefusedAndNotAdded)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(1.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            const std::array<HighsInt, 2> columns = {0, 0};
            const std::array<double, 2> coefficients = {1.0, 2.0};

            EXPECT_EQ(highs.addRow(0.0, 1.0, 2, columns.data(), coefficients.data()), HighsStatus::kError);

            EXPECT_EQ(highs.getNumRow(), 0);
        }

        TEST(HighsBehaviourTest, ARowThatNamesAColumnPastTheLastIsRefused)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(1.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            const std::array<HighsInt, 1> columns = {1};
            const std::array<double, 1> coefficients = {1.0};

            EXPECT_EQ(highs.addRow(0.0, 1.0, 1, columns.data(), coefficients.data()), HighsStatus::kError);
        }

        TEST(HighsBehaviourTest, ACoefficientAtTheLargeMatrixValueIsRefused)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(1.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            double large_matrix_value = 0.0;
            ASSERT_EQ(highs.getOptionValue("large_matrix_value", large_matrix_value), HighsStatus::kOk);
            const std::array<HighsInt, 1> columns = {0};
            const std::array<double, 1> coefficients = {large_matrix_value};

            EXPECT_EQ(highs.addRow(0.0, 1.0, 1, columns.data(), coefficients.data()), HighsStatus::kError);
        }

        TEST(HighsBehaviourTest, ALowerBoundAtInfinityIsRefused)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));

            EXPECT_EQ(highs.addCol(0.0, kHighsInf, kHighsInf, 0, nullptr, nullptr), HighsStatus::kError);

            EXPECT_EQ(highs.getNumCol(), 0);
        }

        TEST(HighsBehaviourTest, AnEmptyNameIsRefused)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);

            EXPECT_EQ(highs.passColName(0, ""), HighsStatus::kError);
        }

        // HiGHS does not refuse a lower bound above the upper one. It keeps the
        // pair, and the model has no feasible point.
        TEST(HighsBehaviourTest, AColumnWhoseLowerBoundIsAboveItsUpperIsKeptAndMakesTheModelInfeasible)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));

            EXPECT_NE(highs.addCol(1.0, 2.0, 1.0, 0, nullptr, nullptr), HighsStatus::kError);
            ASSERT_EQ(highs.getNumCol(), 1);
            EXPECT_NE(highs.run(), HighsStatus::kError);

            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kInfeasible);
        }

        // A model with no column is reported empty whatever its rows are, here a
        // row that asks 2 <= 0 <= 3 and so has no feasible point.
        TEST(HighsBehaviourTest, AModelWithNoColumnIsReportedEmptyEvenWhereARowCannotHold)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addRow(2.0, 3.0, 0, nullptr, nullptr), HighsStatus::kOk);

            EXPECT_EQ(highs.run(), HighsStatus::kOk);

            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kModelEmpty);
            EXPECT_TRUE(highs.getSolution().col_value.empty());
        }

        // What HiGHS refuses in an edit. Each row of the table is handed to HiGHS
        // here, beside the four cases above, and seen refused, so that the library's preconditions, which stand in
        // for these refusals, are known to be needed.

        TEST(HighsBehaviourTest, AColumnThatNamesARowTwiceIsRefusedAndNotAdded)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addRow(0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            const std::array<HighsInt, 2> rows = {0, 0};
            const std::array<double, 2> coefficients = {1.0, 2.0};

            EXPECT_EQ(highs.addCol(1.0, 0.0, 1.0, 2, rows.data(), coefficients.data()), HighsStatus::kError);

            EXPECT_EQ(highs.getNumCol(), 0);
        }

        TEST(HighsBehaviourTest, ARowThatNamesANegativeColumnIsRefused)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(1.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            const std::array<HighsInt, 1> columns = {-1};
            const std::array<double, 1> coefficients = {1.0};

            EXPECT_EQ(highs.addRow(0.0, 1.0, 1, columns.data(), coefficients.data()), HighsStatus::kError);

            EXPECT_EQ(highs.getNumRow(), 0);
        }

        TEST(HighsBehaviourTest, AnEditOfAColumnPastTheLastIsRefused)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(1.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);

            EXPECT_EQ(highs.changeColBounds(1, 0.0, 1.0), HighsStatus::kError);
            EXPECT_EQ(highs.changeColCost(1, 1.0), HighsStatus::kError);
            EXPECT_EQ(highs.changeColIntegrality(1, HighsVarType::kInteger), HighsStatus::kError);
            EXPECT_EQ(highs.changeRowBounds(0, 0.0, 1.0), HighsStatus::kError);
        }

        TEST(HighsBehaviourTest, ACoefficientAtTheNegativeOfTheLargeMatrixValueIsRefused)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(1.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            const double large_matrix_value = highs.getOptions().large_matrix_value;
            const std::array<HighsInt, 1> columns = {0};
            const std::array<double, 1> coefficients = {-large_matrix_value};

            EXPECT_EQ(highs.addRow(0.0, 1.0, 1, columns.data(), coefficients.data()), HighsStatus::kError);

            EXPECT_EQ(highs.getNumRow(), 0);
        }

        TEST(HighsBehaviourTest, ACoefficientJustBelowTheLargeMatrixValueIsKept)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(1.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            const double large_matrix_value = highs.getOptions().large_matrix_value;
            const double below = std::nextafter(large_matrix_value, 0.0);
            const std::array<HighsInt, 1> columns = {0};
            const std::array<double, 1> coefficients = {below};

            EXPECT_EQ(highs.addRow(0.0, 1.0, 1, columns.data(), coefficients.data()), HighsStatus::kOk);

            EXPECT_EQ(highs.getNumNz(), 1);
        }

        // The limits the library's preconditions read are HiGHS's live options, and these are their defaults.
        TEST(HighsBehaviourTest, TheLimitsOfAnEditHaveTheirDefaults)
        {
            const Highs highs;

            EXPECT_EQ(highs.getOptions().large_matrix_value, 1e15);
            EXPECT_EQ(highs.getOptions().small_matrix_value, 1e-9);
            EXPECT_EQ(highs.getOptions().infinite_bound, 1e20);
            EXPECT_EQ(highs.getOptions().infinite_cost, 1e20);
        }

        TEST(HighsBehaviourTest, AFiniteLowerBoundAtTheInfiniteBoundIsRefused)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            const double infinite_bound = highs.getOptions().infinite_bound;

            EXPECT_EQ(highs.addCol(0.0, infinite_bound, kHighsInf, 0, nullptr, nullptr), HighsStatus::kError);
            EXPECT_EQ(highs.addRow(infinite_bound, kHighsInf, 0, nullptr, nullptr), HighsStatus::kError);

            EXPECT_EQ(highs.getNumCol(), 0);
            EXPECT_EQ(highs.getNumRow(), 0);
        }

        TEST(HighsBehaviourTest, AFiniteUpperBoundAtTheNegativeOfTheInfiniteBoundIsRefused)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            const double infinite_bound = highs.getOptions().infinite_bound;

            EXPECT_EQ(highs.addCol(0.0, -kHighsInf, -infinite_bound, 0, nullptr, nullptr), HighsStatus::kError);
            EXPECT_EQ(highs.addRow(-kHighsInf, -infinite_bound, 0, nullptr, nullptr), HighsStatus::kError);

            EXPECT_EQ(highs.getNumCol(), 0);
            EXPECT_EQ(highs.getNumRow(), 0);
        }

        TEST(HighsBehaviourTest, AChangeOfBoundsToALowerBoundAtTheInfiniteBoundIsRefusedAndChangesNothing)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addRow(0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            const double infinite_bound = highs.getOptions().infinite_bound;

            EXPECT_EQ(highs.changeColBounds(0, infinite_bound, kHighsInf), HighsStatus::kError);
            EXPECT_EQ(highs.changeRowBounds(0, -kHighsInf, -infinite_bound), HighsStatus::kError);

            EXPECT_EQ(highs.getLp().col_lower_[0], 0.0);
            EXPECT_EQ(highs.getLp().row_upper_[0], 1.0);
        }

        TEST(HighsBehaviourTest, AnEmptyRowNameIsRefused)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addRow(0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);

            EXPECT_EQ(highs.passRowName(0, ""), HighsStatus::kError);
        }

        // HiGHS refuses a change of the bounds or the costs of a set of columns that names a column twice.
        TEST(HighsBehaviourTest, AChangeOfASetThatNamesAColumnTwiceIsRefused)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            const std::array<HighsInt, 2> columns = {0, 0};
            const std::array<double, 2> lower = {0.0, 0.0};
            const std::array<double, 2> upper = {2.0, 3.0};

            EXPECT_EQ(highs.changeColsBounds(2, columns.data(), lower.data(), upper.data()), HighsStatus::kError);

            EXPECT_EQ(highs.getLp().col_upper_[0], 1.0);
        }

        // What HiGHS lets pass, and what it does with it.

        TEST(HighsBehaviourTest, ARowWhoseLowerBoundIsAboveItsUpperIsKept)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));

            EXPECT_EQ(highs.addRow(2.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);

            ASSERT_EQ(highs.getNumRow(), 1);
            EXPECT_EQ(highs.getLp().row_lower_[0], 2.0);
            EXPECT_EQ(highs.getLp().row_upper_[0], 1.0);
        }

        // A cost at or beyond the infinite cost is kept as an infinite one, and the call is not even warned of.
        TEST(HighsBehaviourTest, ACostAtTheInfiniteCostIsKeptAsInfiniteWithoutAWarning)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            const double infinite_cost = highs.getOptions().infinite_cost;

            EXPECT_EQ(highs.addCol(infinite_cost, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            EXPECT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            EXPECT_EQ(highs.changeColCost(1, -infinite_cost), HighsStatus::kOk);

            EXPECT_EQ(highs.getLp().col_cost_[0], kHighsInf);
            EXPECT_EQ(highs.getLp().col_cost_[1], -kHighsInf);
        }

        // A finite bound beyond the infinite bound on its outer side is kept as an infinite one. HiGHS logs this as
        // information and answers `kOk`, not `kWarning`.
        TEST(HighsBehaviourTest, AFiniteBoundBeyondTheInfiniteBoundOnItsOuterSideIsKeptAsInfiniteWithoutAWarning)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            const double infinite_bound = highs.getOptions().infinite_bound;

            EXPECT_EQ(highs.addCol(0.0, -2.0 * infinite_bound, 2.0 * infinite_bound, 0, nullptr, nullptr),
                      HighsStatus::kOk);
            EXPECT_EQ(highs.addRow(-infinite_bound, infinite_bound, 0, nullptr, nullptr), HighsStatus::kOk);

            EXPECT_EQ(highs.getLp().col_lower_[0], -kHighsInf);
            EXPECT_EQ(highs.getLp().col_upper_[0], kHighsInf);
            EXPECT_EQ(highs.getLp().row_lower_[0], -kHighsInf);
            EXPECT_EQ(highs.getLp().row_upper_[0], kHighsInf);
        }

        TEST(HighsBehaviourTest, AnExactZeroCoefficientIsDroppedWithoutAWarning)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(1.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(1.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            const std::array<HighsInt, 2> columns = {0, 1};
            const std::array<double, 2> coefficients = {0.0, 3.0};

            EXPECT_EQ(highs.addRow(0.0, 1.0, 2, columns.data(), coefficients.data()), HighsStatus::kOk);

            EXPECT_EQ(highs.getNumNz(), 1);
        }

        TEST(HighsBehaviourTest, ACoefficientAtTheSmallMatrixValueIsDroppedWithAWarning)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(1.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(1.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            const double small_matrix_value = highs.getOptions().small_matrix_value;
            const std::array<HighsInt, 2> columns = {0, 1};
            const std::array<double, 2> coefficients = {small_matrix_value, 3.0};

            EXPECT_EQ(highs.addRow(0.0, 1.0, 2, columns.data(), coefficients.data()), HighsStatus::kWarning);

            EXPECT_EQ(highs.getNumRow(), 1);
            EXPECT_EQ(highs.getNumNz(), 1);
        }

        TEST(HighsBehaviourTest, AColumnNameHeldTwiceIsAcceptedWithAWarningAndFoundByNoLookup)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.passColName(0, "x"), HighsStatus::kOk);

            EXPECT_EQ(highs.passColName(1, "x"), HighsStatus::kWarning);

            HighsInt column = -1;
            EXPECT_EQ(highs.getColByName("x", column), HighsStatus::kError);
        }

        TEST(HighsBehaviourTest, ARowNameHeldTwiceIsAcceptedWithAWarningAndFoundByNoLookup)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addRow(0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addRow(0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.passRowName(0, "c"), HighsStatus::kOk);

            EXPECT_EQ(highs.passRowName(1, "c"), HighsStatus::kWarning);

            HighsInt row = -1;
            EXPECT_EQ(highs.getRowByName("c", row), HighsStatus::kError);
        }

        // HiGHS checks for NaN nowhere on purpose. A NaN cost and a NaN coefficient are kept; a NaN bound is refused,
        // but only because each comparison of the bound with the infinite bound is false.
        TEST(HighsBehaviourTest, ANanCostAndANanCoefficientAreKeptAndANanBoundIsRefused)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            const double nan = std::numeric_limits<double>::quiet_NaN();

            EXPECT_EQ(highs.addCol(nan, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            const std::array<HighsInt, 1> columns = {0};
            const std::array<double, 1> coefficients = {nan};
            EXPECT_EQ(highs.addRow(0.0, 1.0, 1, columns.data(), coefficients.data()), HighsStatus::kOk);
            EXPECT_EQ(highs.addCol(0.0, nan, 1.0, 0, nullptr, nullptr), HighsStatus::kError);
            EXPECT_EQ(highs.addCol(0.0, 0.0, nan, 0, nullptr, nullptr), HighsStatus::kError);

            EXPECT_TRUE(std::isnan(highs.getLp().col_cost_[0]));
            EXPECT_EQ(highs.getNumNz(), 1);
            EXPECT_EQ(highs.getNumCol(), 1);
        }

        // A model that has no integer column holds no integrality at all; one that has holds one per column.
        TEST(HighsBehaviourTest, IntegralityIsHeldOnlyWhileAColumnIsInteger)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            EXPECT_TRUE(highs.getLp().integrality_.empty());

            ASSERT_EQ(highs.changeColIntegrality(1, HighsVarType::kInteger), HighsStatus::kOk);
            EXPECT_THAT(highs.getLp().integrality_, ElementsAre(HighsVarType::kContinuous, HighsVarType::kInteger));

            ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            EXPECT_EQ(highs.getLp().integrality_.size(), 3);

            ASSERT_EQ(highs.changeColIntegrality(1, HighsVarType::kContinuous), HighsStatus::kOk);
            EXPECT_TRUE(highs.getLp().integrality_.empty());
        }

        // The objective's offset and sense are kept as given; changing either is accepted.
        TEST(HighsBehaviourTest, TheObjectiveOffsetAndSenseAreKeptAsGiven)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            EXPECT_EQ(highs.getLp().sense_, ObjSense::kMinimize);
            EXPECT_EQ(highs.getLp().offset_, 0.0);

            EXPECT_EQ(highs.changeObjectiveOffset(2.5), HighsStatus::kOk);
            EXPECT_EQ(highs.changeObjectiveSense(ObjSense::kMaximize), HighsStatus::kOk);

            EXPECT_EQ(highs.getLp().offset_, 2.5);
            EXPECT_EQ(highs.getLp().sense_, ObjSense::kMaximize);
        }

        // The interval form of `changeColsIntegrality`, which the library calls for an integer block, makes the
        // kinds where the model held none.
        TEST(HighsBehaviourTest, TheIntervalFormOfAChangeOfKindsMakesTheKinds)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            for (int column = 0; column < 3; ++column)
            {
                ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            }
            const std::array<HighsVarType, 2> kinds = {HighsVarType::kInteger, HighsVarType::kInteger};

            EXPECT_EQ(highs.changeColsIntegrality(1, 2, kinds.data()), HighsStatus::kOk);

            EXPECT_THAT(highs.getLp().integrality_,
                        ElementsAre(HighsVarType::kContinuous, HighsVarType::kInteger, HighsVarType::kInteger));
        }

        // A line HiGHS writes to its log: its kind and its text.
        struct LogLine
        {
            HighsLogType type;
            std::string text;
        };

        // Makes `highs` hand every line of its log to `lines` rather than to the console.
        void capture_log(Highs& highs, std::vector<LogLine>& lines)
        {
            ASSERT_EQ(highs.setOptionValue("output_flag", true), HighsStatus::kOk);
            ASSERT_EQ(highs.setOptionValue("log_to_console", false), HighsStatus::kOk);
            ASSERT_EQ(highs.setCallback(
                          [&lines](const int callback_type, const std::string& message,
                                   const HighsCallbackOutput* output, HighsCallbackInput* /*input*/, void* /*data*/)
            {
                if (callback_type == kCallbackLogging)
                {
                    lines.push_back(LogLine{
                        .type = static_cast<HighsLogType>(output->log_type),
                        .text = message,
                    });
                }
            }),
                      HighsStatus::kOk);
            ASSERT_EQ(highs.startCallback(kCallbackLogging), HighsStatus::kOk);
        }

        // Whether one of `lines` is an error whose text holds `part`.
        bool logs_error(const std::vector<LogLine>& lines, const std::string& part)
        {
            return std::ranges::any_of(lines, [&part](const LogLine& line)
            {
                return line.type == HighsLogType::kError && line.text.find("ERROR") != std::string::npos &&
                    line.text.find(part) != std::string::npos;
            });
        }

        // A lookup of a name that is held by no column, or by two, answers an error and writes a line headed
        // `ERROR` to the log; so does the same for rows.
        TEST(HighsBehaviourTest, ALookupOfANameNotHeldOrHeldTwiceAnswersAnErrorAndLogsIt)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            for (int element = 0; element < 2; ++element)
            {
                ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
                ASSERT_EQ(highs.addRow(0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            }
            ASSERT_EQ(highs.passColName(0, "x"), HighsStatus::kOk);
            ASSERT_EQ(highs.passColName(1, "x"), HighsStatus::kWarning);
            ASSERT_EQ(highs.passRowName(0, "c"), HighsStatus::kOk);
            ASSERT_EQ(highs.passRowName(1, "c"), HighsStatus::kWarning);
            std::vector<LogLine> lines;
            capture_log(highs, lines);
            HighsInt found = -1;

            EXPECT_EQ(highs.getColByName("y", found), HighsStatus::kError);
            EXPECT_TRUE(logs_error(lines, "\"y\" is not found"));
            EXPECT_EQ(highs.getColByName("x", found), HighsStatus::kError);
            EXPECT_TRUE(logs_error(lines, "\"x\" is duplicated"));
            EXPECT_EQ(highs.getRowByName("d", found), HighsStatus::kError);
            EXPECT_TRUE(logs_error(lines, "\"d\" is not found"));
            EXPECT_EQ(highs.getRowByName("c", found), HighsStatus::kError);
            EXPECT_TRUE(logs_error(lines, "\"c\" is duplicated"));
        }

        // Asking the name of a column where no column has one is an error that HiGHS logs.
        TEST(HighsBehaviourTest, AskingANameWhereNoneIsHeldLogsAnError)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            std::vector<LogLine> lines;
            capture_log(highs, lines);
            std::string name;

            EXPECT_EQ(highs.getColName(0, name), HighsStatus::kError);

            EXPECT_TRUE(logs_error(lines, "column name"));
        }

        // `deleteCols(mask)` and `deleteRows(mask)`. The mask comes back holding each survivor's new
        // index and -1 for each removed one.
        TEST(HighsBehaviourTest, ADeletionByMaskAnswersEachSurvivorsNewIndexAndMinusOneForTheRemoved)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            for (int column = 0; column < 5; ++column)
            {
                ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            }
            for (int row = 0; row < 4; ++row)
            {
                ASSERT_EQ(highs.addRow(0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            }
            std::array<HighsInt, 5> column_mask = {1, 0, 0, 1, 0};
            std::array<HighsInt, 4> row_mask = {0, 1, 0, 1};

            EXPECT_EQ(highs.deleteCols(column_mask.data()), HighsStatus::kOk);
            EXPECT_EQ(highs.deleteRows(row_mask.data()), HighsStatus::kOk);

            EXPECT_THAT(column_mask, ElementsAre(-1, 0, 1, -1, 2));
            EXPECT_THAT(row_mask, ElementsAre(0, -1, 1, -1));
            EXPECT_EQ(highs.getNumCol(), 3);
            EXPECT_EQ(highs.getNumRow(), 2);
        }

        // Where a mask removes nothing, HiGHS leaves it as it was: all zeros, and not each index. A caller must not
        // read the new indices from a mask that removed nothing.
        TEST(HighsBehaviourTest, AMaskThatRemovesNothingIsLeftAsItWas)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            for (int column = 0; column < 3; ++column)
            {
                ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            }
            std::array<HighsInt, 3> column_mask = {0, 0, 0};

            EXPECT_EQ(highs.deleteCols(column_mask.data()), HighsStatus::kOk);

            EXPECT_THAT(column_mask, ElementsAre(0, 0, 0));
            EXPECT_EQ(highs.getNumCol(), 3);
        }

        // A deletion turns the matrix column-wise, whatever it was.
        TEST(HighsBehaviourTest, ADeletionTurnsTheMatrixColumnWise)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            const std::array<HighsInt, 2> columns = {0, 1};
            const std::array<double, 2> coefficients = {1.0, 1.0};
            ASSERT_EQ(highs.addRow(0.0, 1.0, 2, columns.data(), coefficients.data()), HighsStatus::kOk);
            ASSERT_TRUE(highs.getLp().a_matrix_.isRowwise());
            std::array<HighsInt, 2> column_mask = {1, 0};

            EXPECT_EQ(highs.deleteCols(column_mask.data()), HighsStatus::kOk);

            EXPECT_TRUE(highs.getLp().a_matrix_.isColwise());
            EXPECT_EQ(highs.getNumNz(), 1);
        }

        // A deletion moves each survivor's name with it and drops the names of the removed; the next lookup by name
        // finds a survivor at its new index and does not find a removed name.
        TEST(HighsBehaviourTest, ADeletionMovesTheNamesOfTheSurvivorsAndALookupFindsThemWhereTheyStand)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            for (int column = 0; column < 3; ++column)
            {
                ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            }
            ASSERT_EQ(highs.addRow(0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addRow(0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.passColName(0, "a"), HighsStatus::kOk);
            ASSERT_EQ(highs.passColName(2, "c"), HighsStatus::kOk);
            ASSERT_EQ(highs.passRowName(0, "r"), HighsStatus::kOk);
            ASSERT_EQ(highs.passRowName(1, "s"), HighsStatus::kOk);
            HighsInt found = -1;
            ASSERT_EQ(highs.getColByName("c", found), HighsStatus::kOk);
            ASSERT_EQ(found, 2);
            std::array<HighsInt, 3> column_mask = {1, 0, 0};
            std::array<HighsInt, 2> row_mask = {1, 0};

            ASSERT_EQ(highs.deleteCols(column_mask.data()), HighsStatus::kOk);
            ASSERT_EQ(highs.deleteRows(row_mask.data()), HighsStatus::kOk);

            EXPECT_THAT(highs.getLp().col_names_, ElementsAre("", "c"));
            EXPECT_THAT(highs.getLp().row_names_, ElementsAre("s"));
            EXPECT_EQ(highs.getColByName("c", found), HighsStatus::kOk);
            EXPECT_EQ(found, 1);
            EXPECT_EQ(highs.getColByName("a", found), HighsStatus::kError);
            EXPECT_EQ(highs.getRowByName("s", found), HighsStatus::kOk);
            EXPECT_EQ(found, 0);
            EXPECT_EQ(highs.getRowByName("r", found), HighsStatus::kError);
        }

        // A deletion keeps the kinds of the survivors, and keeps HiGHS's kinds held even where no integer column
        // survives, each then continuous.
        TEST(HighsBehaviourTest, ADeletionKeepsTheKindsOfTheSurvivors)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            for (int column = 0; column < 3; ++column)
            {
                ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            }
            ASSERT_EQ(highs.changeColIntegrality(0, HighsVarType::kInteger), HighsStatus::kOk);
            ASSERT_EQ(highs.changeColIntegrality(2, HighsVarType::kInteger), HighsStatus::kOk);
            std::array<HighsInt, 3> first = {1, 0, 0};

            ASSERT_EQ(highs.deleteCols(first.data()), HighsStatus::kOk);

            EXPECT_THAT(highs.getLp().integrality_, ElementsAre(HighsVarType::kContinuous, HighsVarType::kInteger));

            std::array<HighsInt, 2> second = {0, 1};
            ASSERT_EQ(highs.deleteCols(second.data()), HighsStatus::kOk);

            EXPECT_THAT(highs.getLp().integrality_, ElementsAre(HighsVarType::kContinuous));
            EXPECT_FALSE(highs.getLp().isMip());
        }

        // Deleting every column and every row leaves an empty model; the masks answer -1 for each.
        TEST(HighsBehaviourTest, ADeletionOfEveryColumnAndRowLeavesAnEmptyModel)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            const std::array<HighsInt, 2> columns = {0, 1};
            const std::array<double, 2> coefficients = {1.0, 1.0};
            ASSERT_EQ(highs.addRow(0.0, 1.0, 2, columns.data(), coefficients.data()), HighsStatus::kOk);
            std::array<HighsInt, 2> column_mask = {1, 1};
            std::array<HighsInt, 1> row_mask = {1};

            ASSERT_EQ(highs.deleteCols(column_mask.data()), HighsStatus::kOk);
            ASSERT_EQ(highs.deleteRows(row_mask.data()), HighsStatus::kOk);

            EXPECT_THAT(column_mask, ElementsAre(-1, -1));
            EXPECT_THAT(row_mask, ElementsAre(-1));
            EXPECT_EQ(highs.getNumCol(), 0);
            EXPECT_EQ(highs.getNumRow(), 0);
            EXPECT_EQ(highs.getNumNz(), 0);
        }

        // Makes `highs` hold a small program, solved cold by the simplex method with presolve off, and checks the
        // basis the run left: x, y and z basic, w nonbasic, the first three rows nonbasic and the fourth basic.
        //
        // Maximise 3x + 2y + 4z - w within x + y + 2z <= 4, 2x + z <= 5, x + 3y <= 6, x + y + z <= 100,
        // x, y, z, w >= 0. The first three rows binding give x = 2.4, y = 1.2, z = 0.2, of the objective 10.4; w
        // costs and stands in no row, so it rests at 0; the fourth row is slack.
        void make_solved_program(Highs& highs)
        {
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.setOptionValue("presolve", "off"), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(3.0, 0.0, kHighsInf, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(2.0, 0.0, kHighsInf, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(4.0, 0.0, kHighsInf, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(-1.0, 0.0, kHighsInf, 0, nullptr, nullptr), HighsStatus::kOk);
            const std::array<HighsInt, 3> first_columns = {0, 1, 2};
            const std::array<double, 3> first_coefficients = {1.0, 1.0, 2.0};
            ASSERT_EQ(highs.addRow(-kHighsInf, 4.0, 3, first_columns.data(), first_coefficients.data()),
                      HighsStatus::kOk);
            const std::array<HighsInt, 2> second_columns = {0, 2};
            const std::array<double, 2> second_coefficients = {2.0, 1.0};
            ASSERT_EQ(highs.addRow(-kHighsInf, 5.0, 2, second_columns.data(), second_coefficients.data()),
                      HighsStatus::kOk);
            const std::array<HighsInt, 2> third_columns = {0, 1};
            const std::array<double, 2> third_coefficients = {1.0, 3.0};
            ASSERT_EQ(highs.addRow(-kHighsInf, 6.0, 2, third_columns.data(), third_coefficients.data()),
                      HighsStatus::kOk);
            const std::array<double, 3> fourth_coefficients = {1.0, 1.0, 1.0};
            ASSERT_EQ(highs.addRow(-kHighsInf, 100.0, 3, first_columns.data(), fourth_coefficients.data()),
                      HighsStatus::kOk);
            ASSERT_EQ(highs.changeObjectiveSense(ObjSense::kMaximize), HighsStatus::kOk);

            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            ASSERT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
            ASSERT_NEAR(highs.getInfo().objective_function_value, 10.4, kTolerance);
            ASSERT_GT(highs.getInfo().simplex_iteration_count, 0);
            ASSERT_TRUE(highs.getBasis().valid);
            ASSERT_THAT(highs.getBasis().col_status,
                        ElementsAre(HighsBasisStatus::kBasic, HighsBasisStatus::kBasic, HighsBasisStatus::kBasic,
                                    HighsBasisStatus::kLower));
            ASSERT_THAT(highs.getBasis().row_status,
                        ElementsAre(HighsBasisStatus::kUpper, HighsBasisStatus::kUpper, HighsBasisStatus::kUpper,
                                    HighsBasisStatus::kBasic));
        }

        // After a deletion the model's status is unset and no solution is held; the basis is kept
        // where the deleted column was nonbasic.
        TEST(HighsBehaviourTest, ADeletionOfANonbasicColumnKeepsTheBasisAndDropsTheSolution)
        {
            Highs highs;
            make_solved_program(highs);
            std::array<HighsInt, 4> column_mask = {0, 0, 0, 1};

            EXPECT_EQ(highs.deleteCols(column_mask.data()), HighsStatus::kOk);

            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kNotset);
            EXPECT_FALSE(highs.getSolution().value_valid);
            EXPECT_TRUE(highs.getBasis().valid);
        }

        TEST(HighsBehaviourTest, ADeletionOfABasicColumnDropsTheBasis)
        {
            Highs highs;
            make_solved_program(highs);
            std::array<HighsInt, 4> column_mask = {1, 0, 0, 0};

            EXPECT_EQ(highs.deleteCols(column_mask.data()), HighsStatus::kOk);

            EXPECT_FALSE(highs.getBasis().valid);
        }

        TEST(HighsBehaviourTest, ADeletionOfABasicRowKeepsTheBasisAndOfANonbasicOneDropsIt)
        {
            Highs kept;
            make_solved_program(kept);
            std::array<HighsInt, 4> basic_row = {0, 0, 0, 1};
            Highs dropped;
            make_solved_program(dropped);
            std::array<HighsInt, 4> nonbasic_row = {1, 0, 0, 0};

            EXPECT_EQ(kept.deleteRows(basic_row.data()), HighsStatus::kOk);
            EXPECT_EQ(dropped.deleteRows(nonbasic_row.data()), HighsStatus::kOk);

            EXPECT_TRUE(kept.getBasis().valid);
            EXPECT_FALSE(dropped.getBasis().valid);
        }

        // Names. A column has no name until one is passed; then every column has one, empty for those
        // not named.
        TEST(HighsBehaviourTest, AColumnHasNoNameUntilSomeColumnIsNamedAndThenAnEmptyOne)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            std::string name = "unread";

            EXPECT_EQ(highs.getColName(0, name), HighsStatus::kError);
            HighsInt column = -1;
            EXPECT_EQ(highs.getColByName("x", column), HighsStatus::kError);

            ASSERT_EQ(highs.passColName(1, "x"), HighsStatus::kOk);
            EXPECT_EQ(highs.getColName(0, name), HighsStatus::kOk);
            EXPECT_EQ(name, "");
            EXPECT_EQ(highs.getColByName("x", column), HighsStatus::kOk);
            EXPECT_EQ(column, 1);

            ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            EXPECT_EQ(highs.getColName(2, name), HighsStatus::kOk);
            EXPECT_EQ(name, "");
        }

        // Where some columns are named, the empty name is found as the name of the one column that has none: a
        // lookup of the empty name must not be asked of HiGHS.
        TEST(HighsBehaviourTest, TheEmptyNameIsFoundAsTheNameOfTheOneUnnamedColumn)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.passColName(0, "x"), HighsStatus::kOk);

            HighsInt column = -1;
            EXPECT_EQ(highs.getColByName("", column), HighsStatus::kOk);

            EXPECT_EQ(column, 1);
        }

        TEST(HighsBehaviourTest, TheModelNameIsEmptyUntilPassedAndAnEmptyOneIsAccepted)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            EXPECT_EQ(highs.getLp().model_name_, "");

            EXPECT_EQ(highs.passModelName("diet"), HighsStatus::kOk);
            EXPECT_EQ(highs.getLp().model_name_, "diet");

            EXPECT_EQ(highs.passModelName(""), HighsStatus::kOk);
            EXPECT_EQ(highs.getLp().model_name_, "");
        }

        // Writing a model whose columns and rows have no names gives each one a name of HiGHS's
        // making in the model itself, not only in the file, and warns of it.
        TEST(HighsBehaviourTest, WritingAModelWithoutNamesNamesItsColumnsAndRowsInTheModel)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addCol(1.0, 0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            ASSERT_EQ(highs.addRow(0.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);
            const std::string path = ::testing::TempDir() + "hylix_highs_behaviour_unnamed.lp";

            EXPECT_EQ(highs.writeModel(path), HighsStatus::kWarning);
            static_cast<void>(std::remove(path.c_str()));

            std::string name;
            EXPECT_EQ(highs.getColName(0, name), HighsStatus::kOk);
            EXPECT_EQ(name, "c0");
            EXPECT_EQ(highs.getRowName(0, name), HighsStatus::kOk);
            EXPECT_EQ(name, "r0");
        }

        // A model with no column is reported empty whether its rows admit 0 or not, with no solution
        // and no basis.
        TEST(HighsBehaviourTest, AModelWithNoColumnWhoseRowsAdmitZeroIsReportedEmptyWithNoSolution)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addRow(-1.0, 1.0, 0, nullptr, nullptr), HighsStatus::kOk);

            EXPECT_EQ(highs.run(), HighsStatus::kOk);

            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kModelEmpty);
            EXPECT_FALSE(highs.getSolution().value_valid);
            EXPECT_EQ(highs.getInfo().primal_solution_status, kSolutionStatusNone);
            EXPECT_FALSE(highs.getBasis().valid);
        }

        TEST(HighsBehaviourTest, AModelWithNoColumnWhoseRowsDoNotAdmitZeroHasNoSolutionEither)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            ASSERT_EQ(highs.addRow(2.0, 3.0, 0, nullptr, nullptr), HighsStatus::kOk);

            EXPECT_EQ(highs.run(), HighsStatus::kOk);

            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kModelEmpty);
            EXPECT_FALSE(highs.getSolution().value_valid);
            EXPECT_EQ(highs.getInfo().primal_solution_status, kSolutionStatusNone);
        }

        // Which edits keep the basis for the next run, shown by the simplex iterations of the re-solve.
        // Each edit below leaves the optimum where it was, so a re-solve from the kept basis takes no iteration,
        // where the cold solve of `make_solved_program` took some.
        struct WarmStart
        {
            // Whether HiGHS holds a valid basis after the edit.
            bool basis_valid;
            // The simplex iterations of the re-solve.
            HighsInt iterations;
        };

        // The basis after `edit` and the iterations of the re-solve, of the program of `make_solved_program`.
        template<typename Edit>
            requires(std::invocable<Edit&, Highs&>)
        WarmStart resolve_after(Edit edit)
        {
            Highs highs;
            make_solved_program(highs);
            edit(highs);
            const bool basis_valid = highs.getBasis().valid;
            EXPECT_EQ(highs.run(), HighsStatus::kOk);
            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
            return WarmStart{
                .basis_valid = basis_valid,
                .iterations = highs.getInfo().simplex_iteration_count,
            };
        }

        TEST(HighsBehaviourTest, AddingARowKeepsTheBasis)
        {
            const WarmStart warm = resolve_after([](Highs& highs)
            {
                const std::array<HighsInt, 1> columns = {1};
                const std::array<double, 1> coefficients = {1.0};
                ASSERT_EQ(highs.addRow(-kHighsInf, 10.0, 1, columns.data(), coefficients.data()), HighsStatus::kOk);
            });

            EXPECT_TRUE(warm.basis_valid);
            EXPECT_EQ(warm.iterations, 0);
        }

        TEST(HighsBehaviourTest, AddingAColumnWithEntriesKeepsTheBasis)
        {
            const WarmStart warm = resolve_after([](Highs& highs)
            {
                const std::array<HighsInt, 2> rows = {0, 1};
                const std::array<double, 2> coefficients = {1.0, 1.0};
                ASSERT_EQ(highs.addCol(-1.0, 0.0, kHighsInf, 2, rows.data(), coefficients.data()), HighsStatus::kOk);
            });

            EXPECT_TRUE(warm.basis_valid);
            EXPECT_EQ(warm.iterations, 0);
        }

        TEST(HighsBehaviourTest, ChangingTheBoundsOfAColumnKeepsTheBasis)
        {
            const WarmStart warm = resolve_after([](Highs& highs)
            {
                ASSERT_EQ(highs.changeColBounds(3, 0.0, 100.0), HighsStatus::kOk);
            });

            EXPECT_TRUE(warm.basis_valid);
            EXPECT_EQ(warm.iterations, 0);
        }

        TEST(HighsBehaviourTest, ChangingTheBoundsOfARowKeepsTheBasis)
        {
            const WarmStart warm = resolve_after([](Highs& highs)
            {
                ASSERT_EQ(highs.changeRowBounds(3, -kHighsInf, 50.0), HighsStatus::kOk);
            });

            EXPECT_TRUE(warm.basis_valid);
            EXPECT_EQ(warm.iterations, 0);
        }

        TEST(HighsBehaviourTest, ChangingACostKeepsTheBasis)
        {
            const WarmStart warm = resolve_after([](Highs& highs)
            {
                ASSERT_EQ(highs.changeColCost(3, -2.0), HighsStatus::kOk);
            });

            EXPECT_TRUE(warm.basis_valid);
            EXPECT_EQ(warm.iterations, 0);
        }

        TEST(HighsBehaviourTest, ChangingACoefficientKeepsTheBasis)
        {
            const WarmStart warm = resolve_after([](Highs& highs)
            {
                ASSERT_EQ(highs.changeCoeff(3, 3, 1.0), HighsStatus::kOk);
            });

            EXPECT_TRUE(warm.basis_valid);
            EXPECT_EQ(warm.iterations, 0);
        }

        TEST(HighsBehaviourTest, DeletingANonbasicColumnKeepsTheBasis)
        {
            const WarmStart warm = resolve_after([](Highs& highs)
            {
                std::array<HighsInt, 4> column_mask = {0, 0, 0, 1};
                ASSERT_EQ(highs.deleteCols(column_mask.data()), HighsStatus::kOk);
            });

            EXPECT_TRUE(warm.basis_valid);
            EXPECT_EQ(warm.iterations, 0);
        }

        TEST(HighsBehaviourTest, DeletingABasicRowKeepsTheBasis)
        {
            const WarmStart warm = resolve_after([](Highs& highs)
            {
                std::array<HighsInt, 4> row_mask = {0, 0, 0, 1};
                ASSERT_EQ(highs.deleteRows(row_mask.data()), HighsStatus::kOk);
            });

            EXPECT_TRUE(warm.basis_valid);
            EXPECT_EQ(warm.iterations, 0);
        }

    } // namespace
} // namespace hylix
