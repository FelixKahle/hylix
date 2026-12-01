// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// What a solution is, by its type: a point, a few words, and its sequences lazy views as strong as the range they
// are of. What it reads is tested through solves, in `model/model_solve_test.cc`: a solution is made of a run alone.

#include <concepts>
#include <cstddef>
#include <list>
#include <ranges>
#include <type_traits>
#include <utility>
#include <vector>

#include "gtest/gtest.h"

#include "hylix/collection/collections.h"
#include "hylix/expression/evaluation.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/solve/solution.h"

namespace hylix
{
    namespace
    {

        // The type of the values of a range of the type `R`.
        template<typename R>
            requires(VariableRange<R>)
        using ValuesOf = decltype(std::declval<const Solution&>().values(std::declval<R>()));

        // The type of the duals of a range of the type `R`.
        template<typename R>
            requires(ConstraintRange<R>)
        using DualsOf = decltype(std::declval<const DualSolution&>().duals(std::declval<R>()));

        static_assert(Point<Solution>);

        // Whether a constraint's dual is read by `duals[constraint]`, and whether the old reader `dual` is still there:
        // it is not.
        template<typename D>
        concept ReadsDualBySubscript = requires(const D& duals, ConstraintId constraint) {
            { duals[constraint] } -> std::same_as<double>;
        };

        template<typename D>
        concept ReadsDualByName = requires(const D& duals, ConstraintId constraint) { duals.dual(constraint); };

        template<typename D>
        concept ReadsReducedCostBySubscript = requires(const D& duals, Variable variable) { duals[variable]; };

        static_assert(ReadsDualBySubscript<DualSolution> && !ReadsDualByName<DualSolution>);

        // Whether a value is read as a truth: a binary or a literal is, a plain variable is not.
        template<typename P, typename V>
        concept ReadsAsATruth = requires(const P& point, V value) {
            { point.is_true(value) } -> std::same_as<bool>;
        };

        static_assert(ReadsAsATruth<Solution, BinaryVariable> && ReadsAsATruth<Solution, Literal>);
        static_assert(!ReadsAsATruth<Solution, Variable> && !ReadsAsATruth<Solution, VariableId>);
        // A reduced cost keeps its name, so that the two are not taken for each other.
        static_assert(!ReadsReducedCostBySubscript<DualSolution>);
        static_assert(std::copyable<Solution> && std::copyable<DualSolution>);
        static_assert(!std::is_default_constructible_v<Solution> && !std::is_default_constructible_v<DualSolution>);
        static_assert(std::is_trivially_copyable_v<Solution> && std::is_trivially_copyable_v<DualSolution>);

        static_assert(VariableRange<std::vector<Variable>&> && VariableRange<VariableArray<2>>);
        static_assert(VariableRange<std::vector<BinaryVariable>&>);
        static_assert(!VariableRange<std::vector<ConstraintId>&> && !VariableRange<std::vector<double>&>);
        static_assert(ConstraintRange<std::vector<ConstraintId>&> && !ConstraintRange<std::vector<Variable>&>);

        static_assert(std::ranges::random_access_range<ValuesOf<std::vector<Variable>&>>);
        static_assert(std::ranges::sized_range<ValuesOf<std::vector<Variable>&>>);
        static_assert(std::ranges::random_access_range<ValuesOf<VariableArray<1>>>);
        static_assert(std::ranges::bidirectional_range<ValuesOf<std::list<Variable>&>>);
        static_assert(!std::ranges::random_access_range<ValuesOf<std::list<Variable>&>>);
        static_assert(std::same_as<std::ranges::range_value_t<ValuesOf<std::vector<Variable>&>>, double>);
        static_assert(std::ranges::random_access_range<DualsOf<std::vector<ConstraintId>&>>);

        TEST(SolutionTest, ASolutionIsAFewWords)
        {
            EXPECT_LE(sizeof(Solution), 16 * sizeof(void*));
            EXPECT_LE(sizeof(DualSolution), 8 * sizeof(void*));
        }

    } // namespace
} // namespace hylix
