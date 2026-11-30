// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>

#include "gtest/gtest.h"

#include "hylix/foundation/number.h"

namespace hylix
{
    namespace
    {

        // The numbers a caller writes beside an expression: every integer and floating-point type of the standard,
        // the 8-bit integers among them.
        static_assert(Scalar<int>);
        static_assert(Scalar<unsigned>);
        static_assert(Scalar<std::int8_t>);
        static_assert(Scalar<std::uint8_t>);
        static_assert(Scalar<std::int64_t>);
        static_assert(Scalar<std::size_t>);
        static_assert(Scalar<float>);
        static_assert(Scalar<double>);
        static_assert(Scalar<const double>);

        // The integers a size or an index is written as: every standard signed and unsigned integer type.
        static_assert(StandardInteger<int> && StandardInteger<unsigned> && StandardInteger<std::size_t>);
        static_assert(StandardInteger<std::int8_t> && StandardInteger<std::uint8_t> && StandardInteger<std::int64_t>);
        static_assert(StandardInteger<std::ptrdiff_t>);

        // A truth value, a character and a number with a fraction are none.
        static_assert(!StandardInteger<bool> && !StandardInteger<char> && !StandardInteger<wchar_t>);
        static_assert(!StandardInteger<char8_t> && !StandardInteger<char16_t> && !StandardInteger<char32_t>);
        static_assert(!StandardInteger<double> && !StandardInteger<float>);

        // A truth value and a character are no numbers, though the language converts both to one.
        static_assert(!Scalar<bool>);
        static_assert(!Scalar<const bool>);
        static_assert(!Scalar<char>);
        static_assert(!Scalar<wchar_t>);
        static_assert(!Scalar<char8_t>);
        static_assert(!Scalar<char16_t>);
        static_assert(!Scalar<char32_t>);

        // A floating type wider than `double` is refused, on every platform alike. The type is named only to show it
        // is refused.
        static_assert(!Scalar<long double>);       // NOLINT(google-runtime-float)
        static_assert(!Scalar<const long double>); // NOLINT(google-runtime-float)

        // Nor is anything that is not arithmetic.
        static_assert(!Scalar<int*>);
        static_assert(!Scalar<double&>);
        static_assert(!Scalar<std::nullptr_t>);

        // Whether `to_double(value)` is an expression, asked through a concept, since outside a template a call that
        // cannot be made is an error and not an answer.
        template<typename T>
        concept ConvertedToDouble = requires(T value) {
            { to_double(value) } -> std::same_as<double>;
        };

        static_assert(ConvertedToDouble<int>);
        static_assert(ConvertedToDouble<float>);
        static_assert(ConvertedToDouble<std::uint8_t>);
        static_assert(!ConvertedToDouble<bool>);
        static_assert(!ConvertedToDouble<char>);
        static_assert(!ConvertedToDouble<char32_t>);

        static_assert(to_double(3) == 3.0);
        static_assert(to_double(2.5F) == 2.5);
        static_assert(kInfinity == std::numeric_limits<double>::infinity());
        static_assert(is_finite(0.0));
        static_assert(!is_finite(kInfinity));

        TEST(NumberTest, ToDoubleKeepsEveryValueTheDoubleHolds)
        {
            EXPECT_EQ(to_double(-7), -7.0);
            EXPECT_EQ(to_double(std::uint8_t{255}), 255.0);
            EXPECT_EQ(to_double(std::int8_t{-128}), -128.0);
            EXPECT_EQ(to_double(0.1F), static_cast<double>(0.1F));
            EXPECT_EQ(to_double(1.25), 1.25);
            // `2^53`, the largest power of two below which every integer is a double.
            EXPECT_EQ(to_double(std::int64_t{9'007'199'254'740'992}), 9'007'199'254'740'992.0);
        }

        TEST(NumberTest, ToDoubleRoundsAnIntegerPastTwoToTheFiftyThird)
        {
            // `2^53 + 1` lies halfway between two doubles and rounds to the even one, `2^53`.
            EXPECT_EQ(to_double(std::int64_t{9'007'199'254'740'993}), 9'007'199'254'740'992.0);
            EXPECT_EQ(to_double(std::numeric_limits<std::uint64_t>::max()), 18'446'744'073'709'551'616.0);
        }

        TEST(NumberTest, InfinityIsAboveEveryFiniteDouble)
        {
            EXPECT_GT(kInfinity, std::numeric_limits<double>::max());
            EXPECT_LT(-kInfinity, std::numeric_limits<double>::lowest());
        }

        TEST(NumberTest, IsFiniteHoldsExactlyForNumbersThatAreNeitherNanNorInfinite)
        {
            EXPECT_TRUE(is_finite(0.0));
            EXPECT_TRUE(is_finite(-0.0));
            EXPECT_TRUE(is_finite(-3.5));
            EXPECT_TRUE(is_finite(std::numeric_limits<double>::max()));
            EXPECT_TRUE(is_finite(std::numeric_limits<double>::lowest()));
            EXPECT_TRUE(is_finite(std::numeric_limits<double>::denorm_min()));

            EXPECT_FALSE(is_finite(kInfinity));
            EXPECT_FALSE(is_finite(-kInfinity));
            EXPECT_FALSE(is_finite(std::numeric_limits<double>::quiet_NaN()));
            EXPECT_FALSE(is_finite(-std::numeric_limits<double>::quiet_NaN()));
            EXPECT_FALSE(is_finite(std::numeric_limits<double>::signaling_NaN()));
        }

    } // namespace
} // namespace hylix
