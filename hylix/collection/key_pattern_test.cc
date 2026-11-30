// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

#include "gtest/gtest.h"

#include "hylix/collection/extents.h"
#include "hylix/collection/key_pattern.h"

namespace hylix
{
    // A type that says it has two elements and that `std::get` cannot read: no key in parts. It is declared and
    // never made, outside the anonymous namespace.
    struct SizedButUnread
    {
        int first = 0;
        int second = 0;
    };
} // namespace hylix

// The standard invites a specialisation of `tuple_size` for a type of the program.
template<>
struct std::tuple_size<hylix::SizedButUnread> : std::integral_constant<std::size_t, 2>
{
};

namespace hylix
{
    namespace
    {

        using Route = std::tuple<std::string, int>;

        static_assert(TupleLike<Route> && TupleLike<std::pair<int, int>> && TupleLike<std::array<int, 3>>);
        static_assert(!TupleLike<int> && !TupleLike<std::string>);
        // A size is not enough: `std::get` must read each element.
        static_assert(!TupleLike<SizedButUnread>);

        // An integer pattern against an integer element, of any two standard integer types.
        static_assert(ElementPattern<int, int> && ElementPattern<std::size_t, int> && ElementPattern<int, std::size_t>);
        static_assert(ElementPattern<std::int8_t, std::uint64_t> && ElementPattern<std::int64_t, std::int16_t>);
        // Neither a truth value, a character nor a number with a fraction is a pattern for an integer element.
        static_assert(!ElementPattern<bool, int> && !ElementPattern<char, int> && !ElementPattern<double, int>);
        static_assert(!ElementPattern<std::string, int>);
        // Against any other element, a value it compares with.
        static_assert(ElementPattern<std::string, std::string> && ElementPattern<std::string_view, std::string>);
        static_assert(ElementPattern<const char*, std::string> && ElementPattern<double, double>);
        static_assert(!ElementPattern<int, std::string> && !ElementPattern<std::string, double>);
        // `kAll` is a pattern of every element.
        static_assert(ElementPattern<All, int> && ElementPattern<All, std::string> && ElementPattern<All, bool>);

        // One pattern per element, each `All` or a value its element compares with.
        static_assert(KeyPatternOf<Route, std::string, All> && KeyPatternOf<Route, const char*, int>);
        static_assert(KeyPatternOf<Route, All, All> && KeyPatternOf<std::pair<int, double>, All, std::size_t>);
        static_assert(!KeyPatternOf<Route, All> && !KeyPatternOf<Route, All, All, All>);
        static_assert(!KeyPatternOf<Route, int, All> && !KeyPatternOf<Route, All, std::string>);
        static_assert(!KeyPatternOf<Route, All, bool> && !KeyPatternOf<Route, All, char>);
        static_assert(!KeyPatternOf<int, int> && !KeyPatternOf<std::string, All>);

        static_assert(kHasAllPattern<int, All> && kHasAllPattern<All> && !kHasAllPattern<int, std::string>);

        TEST(KeyPatternTest, AKeyMatchesWhereEveryElementEqualsItsPatternOrItsPatternIsAll)
        {
            const KeyPattern<Route, std::string, All> depot(std::string("north"), kAll);
            const KeyPattern<Route, All, int> customer(kAll, 3);
            const KeyPattern<Route, const char*, int> both("south", 3);
            const KeyPattern<Route, All, All> every(kAll, kAll);

            EXPECT_TRUE(depot(Route{"north", 1}));
            EXPECT_TRUE(depot(Route{"north", 3}));
            EXPECT_FALSE(depot(Route{"south", 1}));
            EXPECT_TRUE(customer(Route{"south", 3}));
            EXPECT_FALSE(customer(Route{"south", 2}));
            EXPECT_TRUE(both(Route{"south", 3}));
            EXPECT_FALSE(both(Route{"north", 3}));
            EXPECT_FALSE(both(Route{"south", 4}));
            EXPECT_TRUE(every(Route{"", -7}));
        }

        TEST(KeyPatternTest, IntegersCompareByValueWhateverTheirSigns)
        {
            const KeyPattern<std::tuple<int, int>, std::size_t, All> unsigned_pattern(std::size_t{2}, kAll);
            const KeyPattern<std::tuple<int, int>, All, std::size_t> large(kAll, ~std::size_t{0});

            EXPECT_TRUE(unsigned_pattern(std::tuple<int, int>{2, -1}));
            EXPECT_FALSE(unsigned_pattern(std::tuple<int, int>{-2, 0}));
            // The largest `std::size_t` is no `-1`, as a conversion would make it.
            EXPECT_FALSE(large(std::tuple<int, int>{0, -1}));
        }

        TEST(KeyPatternTest, APatternOfAnArrayMatchesByElement)
        {
            const KeyPattern<std::array<int, 3>, All, int, All> middle(kAll, 5, kAll);

            EXPECT_TRUE(middle(std::array<int, 3>{1, 5, 9}));
            EXPECT_FALSE(middle(std::array<int, 3>{5, 1, 5}));
        }

    } // namespace
} // namespace hylix
