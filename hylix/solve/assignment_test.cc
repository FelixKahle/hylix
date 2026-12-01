// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// Assignments: a full point by id, made by a model and read and written by handle, walked and evaluated; and a
// partial point, a list in which a variable set twice holds its last value. No solver runs here.

#include <cstddef>
#include <iterator>
#include <limits>
#include <ranges>
#include <type_traits>
#include <utility>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/collection/collections.h"
#include "hylix/collection/extents.h"
#include "hylix/expression/arithmetic.h"
#include "hylix/expression/evaluation.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/model/model.h"
#include "hylix/solve/assignment.h"

namespace hylix
{
    namespace
    {
        using ::testing::ElementsAre;
        using ::testing::FieldsAre;
        using ::testing::IsEmpty;

        // An assignment has no constructor of its own: a model or a solution makes one.
        static_assert(!std::is_default_constructible_v<Assignment>);
        static_assert(!std::is_constructible_v<Assignment, std::vector<double>>);
        static_assert(std::is_copy_constructible_v<Assignment> && std::is_nothrow_move_constructible_v<Assignment>);
        static_assert(std::is_copy_constructible_v<PartialAssignment> &&
                      std::is_nothrow_move_constructible_v<PartialAssignment>);

        // The variables and values of a partial assignment, as plain pairs.
        std::vector<std::pair<VariableId, double>> pairs_of(const PartialAssignment& start)
        {
            std::vector<std::pair<VariableId, double>> pairs;
            for (const VariableValue& element : start)
            {
                pairs.emplace_back(element.variable.id(), element.value);
            }
            return pairs;
        }

        // The ids and values an assignment walks, as plain pairs.
        std::vector<std::pair<VariableId, double>> pairs_of(const AssignmentEntries entries)
        {
            std::vector<std::pair<VariableId, double>> pairs;
            for (const VariableValue element : entries)
            {
                pairs.emplace_back(element.variable.id(), element.value);
            }
            return pairs;
        }

        TEST(AssignmentTest, AModelMakesAnAssignmentOfAValueForEveryIdItGave)
        {
            Model model;
            const VariableArray<1> x = model.add_variables(Extents{3});

            const Assignment assignment = model.make_assignment(1.5);

            EXPECT_EQ(assignment.size(), 3);
            EXPECT_EQ(assignment[x[2]], 1.5);
            EXPECT_TRUE(assignment.has_value(x[0]));
            EXPECT_FALSE(assignment.has_value(Variable(VariableId{3})));
            EXPECT_FALSE(assignment.has_value(Variable()));
        }

        TEST(AssignmentTest, AValueIsWrittenByHandleAndARangeAtOnce)
        {
            Model model;
            const VariableArray<1> x = model.add_variables(Extents{4});
            Assignment assignment = model.make_assignment(0.0);

            assignment[x[1]] = 2.0;
            assignment.set(std::vector<Variable>{x[3], x[0], x[3]}, std::vector<double>{5.0, -1.0, 6.0});

            EXPECT_THAT(pairs_of(assignment.entries()),
                        ElementsAre(FieldsAre(VariableId{0}, -1.0), FieldsAre(VariableId{1}, 2.0),
                                    FieldsAre(VariableId{2}, 0.0), FieldsAre(VariableId{3}, 6.0)));
        }

        TEST(AssignmentTest, AnAssignmentIsAPointAnExpressionIsEvaluatedAt)
        {
            Model model;
            const Variable x = model.add_variable();
            const Variable y = model.add_variable();
            Assignment assignment = model.make_assignment(0.0);
            assignment[x] = 2.0;
            assignment[y] = 3.0;

            EXPECT_EQ(assignment.value(2 * x + y - 1), 6.0);
            EXPECT_EQ(evaluate(x - y, assignment), -1.0);
        }

        TEST(AssignmentTest, AnAssignmentIsTheCallersOwnAndKeepsItsSizeWhenTheModelGrows)
        {
            Model model;
            const Variable x = model.add_variable();
            const Assignment assignment = model.make_assignment(4.0);

            const Variable later = model.add_variable();
            model.remove(x);

            EXPECT_EQ(assignment.size(), 1);
            EXPECT_EQ(assignment[x], 4.0);
            EXPECT_FALSE(assignment.has_value(later));
        }

        TEST(AssignmentTest, TheWalkOfAnAssignmentIsARandomAccessView)
        {
            Model model;
            model.add_variables(Extents{3});
            const Assignment assignment = model.make_assignment(7.0);

            const AssignmentEntries entries = assignment.entries();

            EXPECT_EQ(entries.size(), 3);
            EXPECT_EQ(entries[1].variable.id(), VariableId{1});
            EXPECT_EQ((*(entries.begin() + 2)).value, 7.0);
            EXPECT_EQ(std::ranges::distance(entries), 3);
        }

        TEST(PartialAssignmentTest, ANewOneIsEmpty)
        {
            const PartialAssignment start;

            EXPECT_TRUE(start.empty());
            EXPECT_EQ(start.size(), 0);
            EXPECT_THAT(pairs_of(start), IsEmpty());
        }

        TEST(PartialAssignmentTest, AVariableSetTwiceHoldsItsLastValueAtThePlaceItWasFirstSet)
        {
            PartialAssignment start;
            const Variable a(VariableId{4});
            const Variable b(VariableId{1});

            start.set(a, 1.0);
            start.set(b, 2.0);
            start.set(a, 3.0);

            EXPECT_EQ(start.size(), 2);
            EXPECT_THAT(pairs_of(start), ElementsAre(FieldsAre(VariableId{4}, 3.0), FieldsAre(VariableId{1}, 2.0)));
        }

        TEST(PartialAssignmentTest, ARangeOfVariablesIsSetToARangeOfValues)
        {
            Model model;
            const VariableArray<1> fleet = model.add_variables(Extents{3});
            const BinaryVariable open = model.add_binary();
            PartialAssignment start;

            start.set(open, 1.0);
            start.set(fleet, std::vector<double>{4.0, 5.0, 6.0});

            EXPECT_THAT(pairs_of(start),
                        ElementsAre(FieldsAre(VariableId{3}, 1.0), FieldsAre(VariableId{0}, 4.0),
                                    FieldsAre(VariableId{1}, 5.0), FieldsAre(VariableId{2}, 6.0)));
        }

        TEST(PartialAssignmentTest, AClearedOneIsEmptyAndTakesNewValues)
        {
            PartialAssignment start;
            start.set(Variable(VariableId{2}), 1.0);

            start.clear();
            start.set(Variable(VariableId{2}), 5.0);

            EXPECT_THAT(pairs_of(start), ElementsAre(FieldsAre(VariableId{2}, 5.0)));
        }

#if HYLIX_ASSERTIONS_ON

        TEST(AssignmentDeathTest, AVariableItHoldsNoValueForDies)
        {
            Model model;
            model.add_variable();
            Assignment assignment = model.make_assignment(0.0);
            const Variable later = model.add_variable();

            EXPECT_DEATH(static_cast<void>(std::as_const(assignment)[later]),
                         "called `Assignment::operator\\[\\]` with variable 1, past the 1 variables it holds a value "
                         "for");
            EXPECT_DEATH(assignment[later] = 1.0, "called `Assignment::operator\\[\\]` with variable 1");
            EXPECT_DEATH(assignment.set(std::vector<Variable>{later}, std::vector<double>{1.0}),
                         "called `Assignment::set` with variable 1, past the 1 variables it holds a value for");
        }

        TEST(AssignmentDeathTest, AnExpressionOfAVariableItHoldsNoValueForDiesInTheNameOfValue)
        {
            Model model;
            const Variable x = model.add_variable();
            const Assignment assignment = model.make_assignment(0.0);
            const Variable later = model.add_variable();

            EXPECT_DEATH(static_cast<void>(assignment.value(x + 2 * later)),
                         "called `Assignment::value` with an expression of variable 1, past the 1 variables it holds a "
                         "value for");
        }

        TEST(AssignmentDeathTest, ARangeOfAnotherCountOrANanDies)
        {
            Model model;
            const VariableArray<1> x = model.add_variables(Extents{2});
            Assignment assignment = model.make_assignment(0.0);

            EXPECT_DEATH(assignment.set(x, std::vector<double>{1.0}),
                         "called `Assignment::set` with 2 variables and 1 values");
            EXPECT_DEATH(assignment.set(x, std::vector<double>{1.0, std::numeric_limits<double>::quiet_NaN()}),
                         "called `Assignment::set` with the value nan for variable 1");
            EXPECT_DEATH(static_cast<void>(model.make_assignment(std::numeric_limits<double>::quiet_NaN())),
                         "called `Model::make_assignment` with the value nan");
        }

        TEST(PartialAssignmentDeathTest, ANanOrARangeOfAnotherCountDies)
        {
            PartialAssignment start;
            const std::vector<Variable> two = {Variable(VariableId{0}), Variable(VariableId{1})};

            EXPECT_DEATH(start.set(Variable(VariableId{3}), std::numeric_limits<double>::quiet_NaN()),
                         "called `PartialAssignment::set` with the value nan for variable 3");
            EXPECT_DEATH(start.set(two, std::vector<double>{1.0, 2.0, 3.0}),
                         "called `PartialAssignment::set` with 2 variables and 3 values");
        }

#endif

    } // namespace
} // namespace hylix
