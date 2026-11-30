// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// What an incumbent is, by its type: a point, a few words, its sequence of values a lazy view as strong as the range
// it is of, and the handler it is handed to. What it reads is tested through solves, in
// `model/model_incumbent_test.cc`: an incumbent is made of a run alone.

#include <concepts>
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
#include "hylix/solve/incumbent.h"
#include "hylix/solve/solution.h"
#include "hylix/solve/statistics.h"

namespace hylix
{
    namespace
    {
        // The type of the values of a range of the type `R`.
        template<typename R>
            requires(VariableRange<R>)
        using ValuesOf = decltype(std::declval<const Incumbent&>().values(std::declval<R>()));

        static_assert(Point<Incumbent>);

        // Whether a value is read as a truth: a binary or a literal is, a plain variable is not.
        template<typename V>
        concept ReadsAsATruth = requires(const Incumbent& point, V value) {
            { point.is_true(value) } -> std::same_as<bool>;
        };

        static_assert(ReadsAsATruth<BinaryVariable> && ReadsAsATruth<Literal> && !ReadsAsATruth<Variable>);
        static_assert(std::copyable<Incumbent> && std::is_trivially_copyable_v<Incumbent>);
        static_assert(!std::is_default_constructible_v<Incumbent>);
        static_assert(std::same_as<decltype(std::declval<const Incumbent&>().objective()), double>);
        static_assert(std::same_as<decltype(std::declval<const Incumbent&>().progress()), MipProgress>);

        static_assert(std::ranges::random_access_range<ValuesOf<std::vector<Variable>&>>);
        static_assert(std::ranges::sized_range<ValuesOf<VariableArray<2>>>);
        static_assert(std::ranges::random_access_range<ValuesOf<std::vector<BinaryVariable>&>>);
        static_assert(std::ranges::bidirectional_range<ValuesOf<std::list<Variable>&>>);
        static_assert(!std::ranges::random_access_range<ValuesOf<std::list<Variable>&>>);
        static_assert(std::same_as<std::ranges::range_value_t<ValuesOf<std::vector<Variable>&>>, double>);

        static_assert(std::is_invocable_v<IncumbentHandler&, const Incumbent&>);
        static_assert(!std::is_copy_constructible_v<IncumbentHandler>);

        TEST(IncumbentTest, AnIncumbentIsAFewWords)
        {
            EXPECT_LE(sizeof(Incumbent), 12 * sizeof(void*));
        }

        TEST(IncumbentHandlerTest, AnEmptyHandlerIsNoneAndAHandlerKeepsWhatItCaptures)
        {
            const IncumbentHandler none;
            int calls = 0;
            const IncumbentHandler counting = [&calls](const Incumbent& /*incumbent*/)
            {
                ++calls;
            };

            EXPECT_FALSE(none);
            EXPECT_TRUE(counting);
            EXPECT_EQ(calls, 0);
        }
    } // namespace
} // namespace hylix
