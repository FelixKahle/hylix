// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The behaviour of HiGHS's constraint matrix that the matrix layer rests on, each fact pinned by a test that calls
// HiGHS itself: which orientation HiGHS holds after each kind of call, what a conversion keeps, what a change of one
// coefficient and a scaling of a row or a column do to the matrix, the bounds, the costs, the basis and the solution,
// and what HiGHS's assessment of a matrix refuses and what it changes without refusing. Where a later HiGHS behaves
// otherwise, the test of that fact fails and names it.
//
// No test here uses the library. Each solve sets a time limit far above what its model needs.

#include <array>
#include <cstddef>
#include <functional>
#include <limits>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include "highs/Highs.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HStruct.h"
#include "highs/lp_data/HighsLp.h"
#include "highs/lp_data/HighsStatus.h"
#include "highs/util/HighsInt.h"
#include "highs/util/HighsSparseMatrix.h"

#include "hylix/testing/highs_hand_models.h"

namespace hylix
{
    namespace
    {
        using ::testing::ElementsAre;

        // How far an answer of the solver may lie from the one worked by hand.
        constexpr double kTolerance = 1e-9;

        // HiGHS's matrix.
        const HighsSparseMatrix& matrix_of(const Highs& highs)
        {
            return highs.getLp().a_matrix_;
        }

        // `count` columns of no cost within [0, 10], without entries.
        void add_columns(Highs& highs, const HighsInt count)
        {
            for (HighsInt column = 0; column < count; ++column)
            {
                ASSERT_EQ(highs.addCol(0.0, 0.0, 10.0, 0, nullptr, nullptr), HighsStatus::kOk);
            }
        }

        // A row within [-inf, 10] of the entries given.
        template<std::size_t kCount>
        void add_row(Highs& highs, const std::array<HighsInt, kCount>& columns,
                     const std::array<double, kCount>& values)
        {
            ASSERT_EQ(highs.addRow(-kHighsInf, 10.0, static_cast<HighsInt>(kCount), columns.data(), values.data()),
                      HighsStatus::kOk);
        }

        // The coefficient HiGHS holds at `row` and `column`.
        double coefficient_of(const Highs& highs, const HighsInt row, const HighsInt column)
        {
            double value = std::numeric_limits<double>::quiet_NaN();
            EXPECT_EQ(highs.getCoeff(row, column, value), HighsStatus::kOk);
            return value;
        }

        // Three columns and the row `x0 + 2 x2`, held row-wise, since its two entries outnumber none.
        void make_one_row(Highs& highs)
        {
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            add_columns(highs, 3);
            add_row<2>(highs, {0, 2}, {1.0, 2.0});
        }

        // Maximise 3 x0 + 2 x1 + 4 x2 - x3 over four rows, solved with the presolve off, so that a basis is held:
        // the first three columns basic, the fourth at its lower bound, the first three rows at their upper bounds and
        // the fourth basic.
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
            ASSERT_EQ(highs.getBasis().col_status[3], HighsBasisStatus::kLower);
            ASSERT_EQ(highs.getBasis().row_status[0], HighsBasisStatus::kUpper);
        }

        // Whether the arrays of HiGHS's matrix hold exactly its entries: one start more than its vectors, the last
        // the count of entries, and an index and a value per entry.
        void expect_exact_arrays(const Highs& highs)
        {
            const HighsSparseMatrix& matrix = matrix_of(highs);
            const HighsInt vectors = matrix.isColwise() ? highs.getNumCol() : highs.getNumRow();
            ASSERT_EQ(matrix.start_.size(), static_cast<std::size_t>(vectors) + 1);
            EXPECT_EQ(matrix.start_.front(), 0);
            EXPECT_EQ(matrix.start_.back(), highs.getNumNz());
            EXPECT_EQ(matrix.index_.size(), static_cast<std::size_t>(highs.getNumNz()));
            EXPECT_EQ(matrix.value_.size(), static_cast<std::size_t>(highs.getNumNz()));
        }

        TEST(HighsMatrixBehaviourTest, ANewSolverHoldsAnEmptyMatrixColumnWise)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));

            EXPECT_TRUE(matrix_of(highs).isColwise());
            EXPECT_THAT(matrix_of(highs).start_, ElementsAre(0));
        }

        TEST(HighsMatrixBehaviourTest, AddingRowsWithMoreEntriesThanHeldTurnsTheMatrixRowWise)
        {
            Highs highs;
            make_one_row(highs);

            EXPECT_TRUE(matrix_of(highs).isRowwise());
            EXPECT_THAT(matrix_of(highs).start_, ElementsAre(0, 2));
            EXPECT_THAT(matrix_of(highs).index_, ElementsAre(0, 2));
            EXPECT_THAT(matrix_of(highs).value_, ElementsAre(1.0, 2.0));
        }

        TEST(HighsMatrixBehaviourTest, AddingRowsWithNoMoreEntriesThanHeldInsertsThemIntoAColumnWiseMatrix)
        {
            Highs highs;
            make_one_row(highs);
            ASSERT_EQ(highs.ensureColwise(), HighsStatus::kOk);

            add_row<2>(highs, {1, 2}, {3.0, 4.0});

            EXPECT_TRUE(matrix_of(highs).isColwise());
            EXPECT_EQ(coefficient_of(highs, 1, 1), 3.0);
            EXPECT_EQ(coefficient_of(highs, 1, 2), 4.0);
            EXPECT_EQ(coefficient_of(highs, 0, 2), 2.0);
            expect_exact_arrays(highs);
        }

        TEST(HighsMatrixBehaviourTest, AddingColumnsWithMoreEntriesThanHeldTurnsTheMatrixColumnWise)
        {
            Highs highs;
            make_one_row(highs);
            add_row<0>(highs, {}, {});
            add_row<0>(highs, {}, {});
            ASSERT_TRUE(matrix_of(highs).isRowwise());

            const std::array<HighsInt, 3> rows = {0, 1, 2};
            const std::array<double, 3> values = {5.0, 6.0, 7.0};
            ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 3, rows.data(), values.data()), HighsStatus::kOk);

            EXPECT_TRUE(matrix_of(highs).isColwise());
            EXPECT_EQ(coefficient_of(highs, 2, 3), 7.0);
            expect_exact_arrays(highs);
        }

        TEST(HighsMatrixBehaviourTest, AddingColumnsWithNoMoreEntriesThanHeldInsertsThemIntoARowWiseMatrix)
        {
            Highs highs;
            make_one_row(highs);

            const std::array<HighsInt, 1> rows = {0};
            const std::array<double, 1> values = {5.0};
            ASSERT_EQ(highs.addCol(0.0, 0.0, 1.0, 1, rows.data(), values.data()), HighsStatus::kOk);

            EXPECT_TRUE(matrix_of(highs).isRowwise());
            EXPECT_THAT(matrix_of(highs).index_, ElementsAre(0, 2, 3));
            EXPECT_THAT(matrix_of(highs).value_, ElementsAre(1.0, 2.0, 5.0));
            expect_exact_arrays(highs);
        }

        TEST(HighsMatrixBehaviourTest, AddingColumnsWithoutEntriesNeverConverts)
        {
            Highs rowwise;
            make_one_row(rowwise);
            add_columns(rowwise, 2);
            Highs colwise;
            make_one_row(colwise);
            ASSERT_EQ(colwise.ensureColwise(), HighsStatus::kOk);
            add_columns(colwise, 2);

            EXPECT_TRUE(matrix_of(rowwise).isRowwise());
            EXPECT_TRUE(matrix_of(colwise).isColwise());
            expect_exact_arrays(rowwise);
            expect_exact_arrays(colwise);
        }

        TEST(HighsMatrixBehaviourTest, ARowKeepsTheOrderOfItsEntriesUntilTheMatrixIsConvertedAndThenSortsThem)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            add_columns(highs, 3);
            add_row<2>(highs, {2, 0}, {2.0, 1.0});
            ASSERT_THAT(matrix_of(highs).index_, ElementsAre(2, 0));

            ASSERT_EQ(highs.ensureColwise(), HighsStatus::kOk);
            ASSERT_EQ(highs.ensureRowwise(), HighsStatus::kOk);

            EXPECT_THAT(matrix_of(highs).index_, ElementsAre(0, 2));
            EXPECT_THAT(matrix_of(highs).value_, ElementsAre(1.0, 2.0));
            expect_exact_arrays(highs);
        }

        TEST(HighsMatrixBehaviourTest, AskingForTheOrientationHeldLeavesTheArraysWhereTheyAre)
        {
            Highs highs;
            make_one_row(highs);
            const HighsInt* const starts = matrix_of(highs).start_.data();
            const HighsInt* const indices = matrix_of(highs).index_.data();
            const double* const values = matrix_of(highs).value_.data();

            ASSERT_EQ(highs.ensureRowwise(), HighsStatus::kOk);

            EXPECT_EQ(matrix_of(highs).start_.data(), starts);
            EXPECT_EQ(matrix_of(highs).index_.data(), indices);
            EXPECT_EQ(matrix_of(highs).value_.data(), values);
        }

        TEST(HighsMatrixBehaviourTest, AConversionKeepsTheBasisAndTheSolution)
        {
            Highs highs;
            make_solved_program(highs);

            ASSERT_EQ(highs.ensureRowwise(), HighsStatus::kOk);

            EXPECT_TRUE(matrix_of(highs).isRowwise());
            expect_exact_arrays(highs);
            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
            EXPECT_TRUE(highs.getSolution().value_valid);
            EXPECT_TRUE(highs.getBasis().valid);
            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            EXPECT_EQ(highs.getInfo().simplex_iteration_count, 0);
        }

        TEST(HighsMatrixBehaviourTest, ARunTurnsTheMatrixColumnWise)
        {
            Highs highs;
            make_one_row(highs);
            ASSERT_TRUE(matrix_of(highs).isRowwise());

            ASSERT_EQ(highs.run(), HighsStatus::kOk);

            EXPECT_TRUE(matrix_of(highs).isColwise());
        }

        TEST(HighsMatrixBehaviourTest, ReadingACoefficientConvertsNothingAndAnAbsentOneIsZero)
        {
            Highs highs;
            make_one_row(highs);

            EXPECT_EQ(coefficient_of(highs, 0, 2), 2.0);
            EXPECT_EQ(coefficient_of(highs, 0, 1), 0.0);
            EXPECT_TRUE(matrix_of(highs).isRowwise());
        }

        TEST(HighsMatrixBehaviourTest, ChangingACoefficientTurnsTheMatrixColumnWise)
        {
            Highs highs;
            make_one_row(highs);

            ASSERT_EQ(highs.changeCoeff(0, 1, 5.0), HighsStatus::kOk);

            EXPECT_TRUE(matrix_of(highs).isColwise());
            EXPECT_EQ(coefficient_of(highs, 0, 1), 5.0);
            EXPECT_EQ(highs.getNumNz(), 3);
            expect_exact_arrays(highs);
        }

        TEST(HighsMatrixBehaviourTest, ChangingACoefficientToZeroRemovesItsEntryWithoutAWarning)
        {
            Highs highs;
            make_one_row(highs);

            EXPECT_EQ(highs.changeCoeff(0, 2, 0.0), HighsStatus::kOk);

            EXPECT_EQ(highs.getNumNz(), 1);
            EXPECT_EQ(coefficient_of(highs, 0, 2), 0.0);
            expect_exact_arrays(highs);
        }

        TEST(HighsMatrixBehaviourTest, ChangingAnAbsentCoefficientToZeroIsIgnoredWithAWarning)
        {
            Highs highs;
            make_one_row(highs);

            EXPECT_EQ(highs.changeCoeff(0, 1, 0.0), HighsStatus::kWarning);

            EXPECT_EQ(highs.getNumNz(), 2);
        }

        TEST(HighsMatrixBehaviourTest, ChangingACoefficientToATinyValueRemovesItsEntryWithAWarning)
        {
            Highs highs;
            make_one_row(highs);

            EXPECT_EQ(highs.changeCoeff(0, 2, 1e-10), HighsStatus::kWarning);

            EXPECT_EQ(highs.getNumNz(), 1);
            EXPECT_EQ(coefficient_of(highs, 0, 2), 0.0);
        }

        // A NaN passes the check of `changeCoeff` and is not tested here: a HiGHS built with assertions stops at an
        // assertion of its own, and one built without keeps the NaN.
        TEST(HighsMatrixBehaviourTest, ChangingACoefficientToTheLargeMatrixValueOrInfinityIsRefused)
        {
            Highs highs;
            make_one_row(highs);

            EXPECT_EQ(highs.changeCoeff(0, 2, 1e15), HighsStatus::kError);
            EXPECT_EQ(highs.changeCoeff(0, 2, -kHighsInf), HighsStatus::kError);
            EXPECT_EQ(coefficient_of(highs, 0, 2), 2.0);
        }

        TEST(HighsMatrixBehaviourTest, ScalingARowMultipliesItsEntriesAndItsBoundsAndTurnsTheMatrixColumnWise)
        {
            Highs highs;
            make_one_row(highs);
            ASSERT_EQ(highs.changeRowBounds(0, 1.0, 4.0), HighsStatus::kOk);

            ASSERT_EQ(highs.scaleRow(0, 2.0), HighsStatus::kOk);

            EXPECT_TRUE(matrix_of(highs).isColwise());
            EXPECT_EQ(coefficient_of(highs, 0, 0), 2.0);
            EXPECT_EQ(coefficient_of(highs, 0, 2), 4.0);
            EXPECT_EQ(highs.getLp().row_lower_[0], 2.0);
            EXPECT_EQ(highs.getLp().row_upper_[0], 8.0);
        }

        TEST(HighsMatrixBehaviourTest, ScalingARowByANegativeFactorSwapsItsBounds)
        {
            Highs highs;
            make_one_row(highs);
            add_row<1>(highs, {1}, {1.0});
            ASSERT_EQ(highs.changeRowBounds(0, 1.0, 4.0), HighsStatus::kOk);

            ASSERT_EQ(highs.scaleRow(0, -2.0), HighsStatus::kOk);
            ASSERT_EQ(highs.scaleRow(1, -1.0), HighsStatus::kOk);

            EXPECT_EQ(coefficient_of(highs, 0, 2), -4.0);
            EXPECT_EQ(highs.getLp().row_lower_[0], -8.0);
            EXPECT_EQ(highs.getLp().row_upper_[0], -2.0);
            EXPECT_EQ(highs.getLp().row_lower_[1], -10.0);
            EXPECT_EQ(highs.getLp().row_upper_[1], kHighsInf);
        }

        TEST(HighsMatrixBehaviourTest, ScalingAColumnMultipliesItsEntriesAndCostAndDividesItsBounds)
        {
            Highs highs;
            make_one_row(highs);
            ASSERT_EQ(highs.changeColBounds(2, 1.0, 4.0), HighsStatus::kOk);
            ASSERT_EQ(highs.changeColCost(2, 3.0), HighsStatus::kOk);

            ASSERT_EQ(highs.scaleCol(2, 2.0), HighsStatus::kOk);

            EXPECT_TRUE(matrix_of(highs).isColwise());
            EXPECT_EQ(coefficient_of(highs, 0, 2), 4.0);
            EXPECT_EQ(highs.getLp().col_cost_[2], 6.0);
            EXPECT_EQ(highs.getLp().col_lower_[2], 0.5);
            EXPECT_EQ(highs.getLp().col_upper_[2], 2.0);
        }

        TEST(HighsMatrixBehaviourTest, ScalingAColumnByANegativeFactorSwapsItsBounds)
        {
            Highs highs;
            make_one_row(highs);
            ASSERT_EQ(highs.changeColBounds(2, 1.0, 4.0), HighsStatus::kOk);
            ASSERT_EQ(highs.changeColBounds(0, 0.0, kHighsInf), HighsStatus::kOk);

            ASSERT_EQ(highs.scaleCol(2, -2.0), HighsStatus::kOk);
            ASSERT_EQ(highs.scaleCol(0, -1.0), HighsStatus::kOk);

            EXPECT_EQ(coefficient_of(highs, 0, 2), -4.0);
            EXPECT_EQ(highs.getLp().col_lower_[2], -2.0);
            EXPECT_EQ(highs.getLp().col_upper_[2], -0.5);
            EXPECT_EQ(highs.getLp().col_lower_[0], -kHighsInf);
            EXPECT_EQ(highs.getLp().col_upper_[0], 0.0);
        }

        TEST(HighsMatrixBehaviourTest, ScalingByZeroIsRefused)
        {
            Highs highs;
            make_one_row(highs);

            EXPECT_EQ(highs.scaleRow(0, 0.0), HighsStatus::kError);
            EXPECT_EQ(highs.scaleCol(0, 0.0), HighsStatus::kError);
        }

        TEST(HighsMatrixBehaviourTest, ScalingAnIntegerColumnIsNotRefusedAndKeepsItsKind)
        {
            Highs highs;
            make_one_row(highs);
            ASSERT_EQ(highs.changeColIntegrality(2, HighsVarType::kInteger), HighsStatus::kOk);

            EXPECT_EQ(highs.scaleCol(2, 3.0), HighsStatus::kOk);

            EXPECT_EQ(highs.getLp().integrality_[2], HighsVarType::kInteger);
            EXPECT_NEAR(highs.getLp().col_upper_[2], 10.0 / 3.0, kTolerance);
        }

        // A negative factor flips the nonbasic status of the column or row it scales, so the basis
        // stays valid and the re-solve starts from it.
        TEST(HighsMatrixBehaviourTest, ScalingAColumnByANegativeFactorFlipsItsNonbasicStatusAndKeepsTheBasis)
        {
            Highs highs;
            make_solved_program(highs);

            ASSERT_EQ(highs.scaleCol(3, -1.0), HighsStatus::kOk);

            EXPECT_TRUE(highs.getBasis().valid);
            EXPECT_EQ(highs.getBasis().col_status[3], HighsBasisStatus::kUpper);
            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
            EXPECT_NEAR(highs.getInfo().objective_function_value, 10.4, kTolerance);
            EXPECT_EQ(highs.getInfo().simplex_iteration_count, 0);
        }

        TEST(HighsMatrixBehaviourTest, ScalingARowByANegativeFactorFlipsItsNonbasicStatusAndKeepsTheBasis)
        {
            Highs highs;
            make_solved_program(highs);

            ASSERT_EQ(highs.scaleRow(0, -1.0), HighsStatus::kOk);

            EXPECT_TRUE(highs.getBasis().valid);
            EXPECT_EQ(highs.getBasis().row_status[0], HighsBasisStatus::kLower);
            ASSERT_EQ(highs.run(), HighsStatus::kOk);
            EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kOptimal);
            EXPECT_NEAR(highs.getInfo().objective_function_value, 10.4, kTolerance);
            EXPECT_EQ(highs.getInfo().simplex_iteration_count, 0);
        }

        TEST(HighsMatrixBehaviourTest, AScaledCoefficientBeyondTheLargeMatrixValueIsKeptAndRefusesTheNextRun)
        {
            Highs highs;
            make_one_row(highs);

            ASSERT_EQ(highs.scaleRow(0, 1e15), HighsStatus::kOk);

            EXPECT_EQ(coefficient_of(highs, 0, 2), 2e15);
            EXPECT_EQ(highs.run(), HighsStatus::kError);
        }

        // Each edit of the matrix drops the solution and the model's status, and keeps the basis.
        TEST(HighsMatrixBehaviourTest, EveryEditOfTheMatrixDropsTheSolutionAndKeepsTheBasis)
        {
            const std::array<std::function<HighsStatus(Highs&)>, 5> edits = {
                [](Highs& highs)
            {
                const std::array<HighsInt, 1> columns = {1};
                const std::array<double, 1> values = {1.0};
                return highs.addRow(-kHighsInf, 10.0, 1, columns.data(), values.data());
            },
                [](Highs& highs)
            {
                const std::array<HighsInt, 2> rows = {0, 1};
                const std::array<double, 2> values = {1.0, 1.0};
                return highs.addCol(-1.0, 0.0, kHighsInf, 2, rows.data(), values.data());
            },
                [](Highs& highs)
            {
                return highs.changeCoeff(3, 3, 1.0);
            },
                [](Highs& highs)
            {
                return highs.scaleRow(1, 2.0);
            },
                [](Highs& highs)
            {
                return highs.scaleCol(1, 2.0);
            },
            };

            for (const std::function<HighsStatus(Highs&)>& edit : edits)
            {
                Highs highs;
                make_solved_program(highs);

                ASSERT_EQ(edit(highs), HighsStatus::kOk);

                EXPECT_EQ(highs.getModelStatus(), HighsModelStatus::kNotset);
                EXPECT_FALSE(highs.getSolution().value_valid);
                EXPECT_TRUE(highs.getBasis().valid);
            }
        }

        TEST(HighsMatrixBehaviourTest, PassingARowWiseModelLeavesTheMatrixColumnWise)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            const std::array<double, 2> costs = {1.0, 1.0};
            const std::array<double, 2> column_lower = {0.0, 0.0};
            const std::array<double, 2> column_upper = {1.0, 1.0};
            const std::array<double, 2> row_lower = {-kHighsInf, -kHighsInf};
            const std::array<double, 2> row_upper = {1.0, 2.0};
            const std::array<HighsInt, 2> starts = {0, 2};
            const std::array<HighsInt, 3> indices = {1, 0, 1};
            const std::array<double, 3> values = {2.0, 3.0, 4.0};

            ASSERT_EQ(highs.passModel(2, 2, 3, static_cast<HighsInt>(MatrixFormat::kRowwise),
                                      static_cast<HighsInt>(ObjSense::kMinimize), 0.0, costs.data(),
                                      column_lower.data(), column_upper.data(), row_lower.data(), row_upper.data(),
                                      starts.data(), indices.data(), values.data(), nullptr),
                      HighsStatus::kOk);

            EXPECT_TRUE(matrix_of(highs).isColwise());
            EXPECT_EQ(coefficient_of(highs, 0, 1), 2.0);
            EXPECT_EQ(coefficient_of(highs, 0, 0), 3.0);
            EXPECT_EQ(coefficient_of(highs, 1, 1), 4.0);
            expect_exact_arrays(highs);
        }

        TEST(HighsMatrixBehaviourTest, RowsWhoseFirstStartIsNotZeroAreRefused)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            add_columns(highs, 2);
            const std::array<double, 1> lower = {-kHighsInf};
            const std::array<double, 1> upper = {1.0};
            const std::array<HighsInt, 1> starts = {1};
            const std::array<HighsInt, 2> indices = {0, 1};
            const std::array<double, 2> values = {1.0, 1.0};

            EXPECT_EQ(highs.addRows(1, lower.data(), upper.data(), 2, starts.data(), indices.data(), values.data()),
                      HighsStatus::kError);
            EXPECT_EQ(highs.getNumRow(), 0);
        }

        TEST(HighsMatrixBehaviourTest, RowsWhoseStartsDecreaseAreRefused)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            add_columns(highs, 2);
            const std::array<double, 3> lower = {-kHighsInf, -kHighsInf, -kHighsInf};
            const std::array<double, 3> upper = {1.0, 1.0, 1.0};
            const std::array<HighsInt, 3> starts = {0, 2, 1};
            const std::array<HighsInt, 3> indices = {0, 1, 0};
            const std::array<double, 3> values = {1.0, 1.0, 1.0};

            EXPECT_EQ(highs.addRows(3, lower.data(), upper.data(), 3, starts.data(), indices.data(), values.data()),
                      HighsStatus::kError);
            EXPECT_EQ(highs.getNumRow(), 0);
        }

        TEST(HighsMatrixBehaviourTest, RowsWhoseLastStartPassesTheEntriesAreRefused)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            add_columns(highs, 2);
            const std::array<double, 2> lower = {-kHighsInf, -kHighsInf};
            const std::array<double, 2> upper = {1.0, 1.0};
            const std::array<HighsInt, 2> starts = {0, 3};
            const std::array<HighsInt, 2> indices = {0, 1};
            const std::array<double, 2> values = {1.0, 1.0};

            EXPECT_EQ(highs.addRows(2, lower.data(), upper.data(), 2, starts.data(), indices.data(), values.data()),
                      HighsStatus::kError);
            EXPECT_EQ(highs.getNumRow(), 0);
        }

        TEST(HighsMatrixBehaviourTest, AnInfiniteCoefficientIsRefused)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            add_columns(highs, 2);
            const std::array<HighsInt, 1> columns = {0};
            const std::array<double, 1> values = {kHighsInf};

            EXPECT_EQ(highs.addRow(-kHighsInf, 1.0, 1, columns.data(), values.data()), HighsStatus::kError);
            EXPECT_EQ(highs.getNumRow(), 0);
        }

        // HiGHS drops an entry at or below the small matrix value before it looks for an index held twice, so a
        // vector that names an index twice, once with a tiny value, is not refused.
        TEST(HighsMatrixBehaviourTest, ATinyEntryIsDroppedBeforeAnIndexHeldTwiceIsSought)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            add_columns(highs, 2);
            const std::array<HighsInt, 2> columns = {0, 0};
            const std::array<double, 2> values = {1e-10, 3.0};

            EXPECT_EQ(highs.addRow(-kHighsInf, 1.0, 2, columns.data(), values.data()), HighsStatus::kWarning);

            EXPECT_EQ(highs.getNumNz(), 1);
            EXPECT_EQ(coefficient_of(highs, 0, 0), 3.0);
        }
        // One row over two columns, `{0: value, 1: 1}`, handed to HiGHS three ways: by `addRows`, by `addCols` of a
        // column `{0: value}` and one `{0: 1}` into one empty row, and by `passModel` row-wise.
        struct ThreeWays
        {
            HighsStatus by_rows;
            HighsStatus by_columns;
            HighsStatus by_model;
            HighsInt nonzeros_by_rows;
            HighsInt nonzeros_by_columns;
            HighsInt nonzeros_by_model;
        };

        ThreeWays hand_three_ways(const std::array<HighsInt, 2>& indices, const std::array<double, 2>& values)
        {
            Highs rows;
            EXPECT_TRUE(testing::make_quiet_and_bounded(rows, 1));
            add_columns(rows, 2);
            const std::array<double, 1> lower = {-kHighsInf};
            const std::array<double, 1> upper = {1.0};
            const std::array<HighsInt, 1> row_starts = {0};
            const HighsStatus by_rows =
                rows.addRows(1, lower.data(), upper.data(), 2, row_starts.data(), indices.data(), values.data());

            Highs columns;
            EXPECT_TRUE(testing::make_quiet_and_bounded(columns, 1));
            add_row<0>(columns, {}, {});
            const std::array<double, 2> costs = {0.0, 0.0};
            const std::array<double, 2> column_lower = {0.0, 0.0};
            const std::array<double, 2> column_upper = {1.0, 1.0};
            const std::array<HighsInt, 2> column_starts = {0, 1};
            const std::array<HighsInt, 2> rows_of_entries = {0, 0};
            const HighsStatus by_columns = columns.addCols(
                indices[0] == indices[1] ? 1 : 2, costs.data(), column_lower.data(), column_upper.data(), 2,
                indices[0] == indices[1] ? row_starts.data() : column_starts.data(), rows_of_entries.data(),
                values.data());

            Highs model;
            EXPECT_TRUE(testing::make_quiet_and_bounded(model, 1));
            const HighsStatus by_model = model.passModel(
                2, 1, 2, static_cast<HighsInt>(MatrixFormat::kRowwise), static_cast<HighsInt>(ObjSense::kMinimize), 0.0,
                costs.data(), column_lower.data(), column_upper.data(), lower.data(), upper.data(), row_starts.data(),
                indices.data(), values.data(), nullptr);

            return ThreeWays{
                .by_rows = by_rows,
                .by_columns = by_columns,
                .by_model = by_model,
                .nonzeros_by_rows = rows.getNumNz(),
                .nonzeros_by_columns = columns.getNumNz(),
                .nonzeros_by_model = model.getNumNz(),
            };
        }

        TEST(HighsMatrixBehaviourTest, EveryAddOfArraysDropsAnExactZeroSilentlyAndATinyValueWithAWarning)
        {
            const ThreeWays zero = hand_three_ways({0, 1}, {0.0, 1.0});
            const ThreeWays tiny = hand_three_ways({0, 1}, {1e-10, 1.0});

            EXPECT_EQ(zero.by_rows, HighsStatus::kOk);
            EXPECT_EQ(zero.by_columns, HighsStatus::kOk);
            EXPECT_EQ(zero.by_model, HighsStatus::kOk);
            EXPECT_EQ(zero.nonzeros_by_rows, 1);
            EXPECT_EQ(zero.nonzeros_by_columns, 1);
            EXPECT_EQ(zero.nonzeros_by_model, 1);
            EXPECT_EQ(tiny.by_rows, HighsStatus::kWarning);
            EXPECT_EQ(tiny.by_columns, HighsStatus::kWarning);
            EXPECT_EQ(tiny.by_model, HighsStatus::kWarning);
            EXPECT_EQ(tiny.nonzeros_by_rows, 1);
            EXPECT_EQ(tiny.nonzeros_by_columns, 1);
            EXPECT_EQ(tiny.nonzeros_by_model, 1);
        }

        TEST(HighsMatrixBehaviourTest, EveryAddOfArraysRefusesAnIndexHeldTwice)
        {
            const ThreeWays twice = hand_three_ways({0, 0}, {1.0, 2.0});

            EXPECT_EQ(twice.by_rows, HighsStatus::kError);
            EXPECT_EQ(twice.by_columns, HighsStatus::kError);
            EXPECT_EQ(twice.by_model, HighsStatus::kError);
        }

        TEST(HighsMatrixBehaviourTest, EveryAddOfArraysRefusesAValueAtTheLargeMatrixValue)
        {
            const ThreeWays large = hand_three_ways({0, 1}, {1e15, 1.0});

            EXPECT_EQ(large.by_rows, HighsStatus::kError);
            EXPECT_EQ(large.by_columns, HighsStatus::kError);
            EXPECT_EQ(large.by_model, HighsStatus::kError);
        }

        TEST(HighsMatrixBehaviourTest, AModelOfColumnsAndNoRowsHasTheOneStartZeroRowWise)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            add_columns(highs, 3);

            ASSERT_EQ(highs.ensureRowwise(), HighsStatus::kOk);

            EXPECT_TRUE(matrix_of(highs).isRowwise());
            EXPECT_THAT(matrix_of(highs).start_, ElementsAre(0));
            expect_exact_arrays(highs);
        }

        TEST(HighsMatrixBehaviourTest, PassingAModelWithKindsMakesItsIntegers)
        {
            Highs highs;
            ASSERT_TRUE(testing::make_quiet_and_bounded(highs, 1));
            const std::array<double, 2> costs = {1.0, 1.0};
            const std::array<double, 2> column_lower = {0.0, 0.0};
            const std::array<double, 2> column_upper = {3.0, 3.0};
            const std::array<HighsInt, 2> kinds = {
                static_cast<HighsInt>(HighsVarType::kInteger),
                static_cast<HighsInt>(HighsVarType::kContinuous),
            };

            ASSERT_EQ(highs.passModel(2, 0, 0, static_cast<HighsInt>(MatrixFormat::kColwise),
                                      static_cast<HighsInt>(ObjSense::kMinimize), 0.0, costs.data(),
                                      column_lower.data(), column_upper.data(), nullptr, nullptr, nullptr, nullptr,
                                      nullptr, kinds.data()),
                      HighsStatus::kOk);

            EXPECT_THAT(highs.getLp().integrality_, ElementsAre(HighsVarType::kInteger, HighsVarType::kContinuous));
        }

        TEST(HighsMatrixBehaviourTest, ReadingACoefficientOfAColumnWiseMatrixConvertsNothing)
        {
            Highs highs;
            make_one_row(highs);
            ASSERT_EQ(highs.ensureColwise(), HighsStatus::kOk);

            EXPECT_EQ(coefficient_of(highs, 0, 2), 2.0);
            EXPECT_EQ(coefficient_of(highs, 0, 1), 0.0);
            EXPECT_TRUE(matrix_of(highs).isColwise());
        }
    } // namespace
} // namespace hylix
