// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <array>
#include <cstddef>
#include <cstdint>

#include "absl/log/check.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/foundation/attributes.h"

namespace hylix
{
    namespace
    {

        using ::testing::ElementsAre;

        // Adds each number of `addends` to the number of `sums` at the same place.
        // The two pointers are marked as reaching different arrays.
        void add_into(std::int64_t* const HYLIX_RESTRICT sums, const std::int64_t* const HYLIX_RESTRICT addends,
                      const std::size_t count)
        {
            for (std::size_t place = 0; place < count; ++place)
            {
                sums[place] += addends[place];
            }
        }

        // Out of line, so that the test calls a function that carries the attribute.
        HYLIX_NOINLINE std::int64_t doubled(const std::int64_t number)
        {
            return 2 * number;
        }

        // Inlined, so that the test calls a function that carries the attribute.
        HYLIX_ALWAYS_INLINE inline std::int64_t tripled(const std::int64_t number)
        {
            return 3 * number;
        }

        // Rarely called, so that the test calls a function that carries the
        // attribute.
        HYLIX_COLD std::int64_t negated(const std::int64_t number)
        {
            return -number;
        }

        // A projection with no state.
        struct Twice
        {
            std::int64_t operator()(const std::int64_t number) const
            {
                return 2 * number;
            }
        };

        // A number and a projection of it that takes no room of its own.
        struct Projected
        {
            std::int64_t number;
            HYLIX_NO_UNIQUE_ADDRESS Twice projection;
        };

        // The larger of two numbers, lent from one of the two arguments.
        const std::int64_t& larger(const std::int64_t& first HYLIX_LIFETIME_BOUND,
                                   const std::int64_t& second HYLIX_LIFETIME_BOUND)
        {
            return first < second ? second : first;
        }

        // A class that carries the mark of the interface, as one of the library's
        // does.
        class HYLIX_API Counter
        {
        public:
            // One more than the count before.
            std::int64_t next()
            {
                return ++count_;
            }

        private:
            std::int64_t count_ = 0;
        };

        // `dividend` halved, for an even `dividend`.
        std::int64_t half_of_even(const std::int64_t dividend)
        {
            HYLIX_ASSUME(dividend % 2 == 0);
            return dividend / 2;
        }

        // 1 for a positive number and -1 for a negative one, for a number that is
        // not zero.
        std::int64_t sign_of_non_zero(const std::int64_t number)
        {
            if (number > 0)
            {
                return 1;
            }
            if (number < 0)
            {
                return -1;
            }
            HYLIX_UNREACHABLE();
        }

        // Whether a `DCHECK` evaluates its condition in this build.
        bool is_condition_evaluated_by_dcheck()
        {
            bool evaluated = false;
            DCHECK([&evaluated]
            {
                evaluated = true;
                return true;
            }());
            return evaluated;
        }

        TEST(AttributesTest, RestrictedPointersReadAndWriteTheirArrays)
        {
            std::array<std::int64_t, 3> sums = {1, 2, 3};
            const std::array<std::int64_t, 3> addends = {10, 20, 30};

            add_into(sums.data(), addends.data(), sums.size());

            EXPECT_THAT(sums, ElementsAre(11, 22, 33));
        }

        TEST(AttributesTest, FunctionsWithAnInliningAttributeAnswerAsWithout)
        {
            EXPECT_EQ(doubled(21), 42);
            EXPECT_EQ(tripled(14), 42);
            EXPECT_EQ(negated(42), -42);
        }

        TEST(AttributesTest, AnEmptyMemberMarkedSoTakesNoRoomAndStillWorks)
        {
            const Projected projected{
                .number = 21,
                .projection = {},
            };

            EXPECT_EQ(sizeof(Projected), sizeof(std::int64_t));
            EXPECT_EQ(projected.projection(projected.number), 42);
        }

        TEST(AttributesTest, LifetimeBoundArgumentsAreLentBack)
        {
            const std::int64_t smaller_number = 3;
            const std::int64_t larger_number = 7;

            EXPECT_EQ(&larger(smaller_number, larger_number), &larger_number);
        }

        TEST(AttributesTest, AClassMarkedForExportBehavesAsWithout)
        {
            Counter counter;

            EXPECT_EQ(counter.next(), 1);
            EXPECT_EQ(counter.next(), 2);
        }

        TEST(AttributesTest, AssumeOfATrueConditionChangesNoAnswer)
        {
            EXPECT_EQ(half_of_even(84), 42);
            EXPECT_EQ(half_of_even(-6), -3);
        }

        TEST(AttributesTest, PredictionsAnswerTheConditionItself)
        {
            const std::int64_t number = 5;

            EXPECT_TRUE(HYLIX_PREDICT_TRUE(number > 0));
            EXPECT_FALSE(HYLIX_PREDICT_TRUE(number < 0));
            EXPECT_TRUE(HYLIX_PREDICT_FALSE(number > 0));
            EXPECT_FALSE(HYLIX_PREDICT_FALSE(number < 0));
        }

        TEST(AttributesTest, UnreachableIsNotReachedWhereItsConditionHolds)
        {
            EXPECT_EQ(sign_of_non_zero(9), 1);
            EXPECT_EQ(sign_of_non_zero(-9), -1);
        }

        TEST(AttributesTest, AssertionsAreOnExactlyWhereDcheckChecks)
        {
            EXPECT_EQ(HYLIX_ASSERTIONS_ON == 1, is_condition_evaluated_by_dcheck());
        }

// A broken condition is checked only in a build with assertions. In a build
// without them it is undefined behaviour, so these tests exist in the first
// alone.
#if HYLIX_ASSERTIONS_ON

        TEST(AttributesDeathTest, AssumeOfAFalseConditionEndsTheProgram)
        {
            EXPECT_DEATH(half_of_even(7), "dividend % 2 == 0");
        }

        TEST(AttributesDeathTest, UnreachableEndsTheProgramWhereItIsReached)
        {
            EXPECT_DEATH(sign_of_non_zero(0), "HYLIX_UNREACHABLE");
        }

#endif // HYLIX_ASSERTIONS_ON

    } // namespace
} // namespace hylix
