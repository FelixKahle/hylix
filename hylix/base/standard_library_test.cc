// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The pieces of the C++23 language and library that hylix is written with,
// each used once, so that a compiler or a standard library that lacks one
// fails here and by name, before it fails in the middle of the library.
//
// What is not here is not relied on: `std::views::enumerate`,
// `std::views::cartesian_product`, `std::views::chunk` and
// `std::views::stride` are missing from one standard library the presets
// build with, and the library writes its own view where it needs one.

#include <array>
#include <cstddef>
#include <expected>
#include <format>
#include <mdspan>
#include <ranges>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"

namespace hylix
{
    namespace
    {

        using ::testing::ElementsAre;

        // A table read by a subscript of two arguments.
        struct Table
        {
            std::size_t operator[](const std::size_t row, const std::size_t column) const
            {
                return 10 * row + column;
            }
        };

        // Half of an even number, and why not for an odd one.
        std::expected<int, std::string> half_of(const int number)
        {
            if (number % 2 != 0)
            {
                return std::unexpected("the number is odd");
            }
            return number / 2;
        }

        TEST(StandardLibraryTest, ASubscriptTakesSeveralArguments)
        {
            const Table table;

            EXPECT_EQ((table[3, 4]), 34U);
        }

        // A table of two rows and three columns, read through a `std::mdspan` by its extents and a subscript of two
        // arguments: what `dot` takes as coefficients that carry their shape.
        TEST(StandardLibraryTest, AnMdspanHasItsExtentsAndASubscriptOfSeveralArguments)
        {
            const std::array<double, 6> numbers = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0};
            const std::mdspan<const double, std::dextents<std::size_t, 2>> table(numbers.data(), 2, 3);

            EXPECT_EQ(table.rank(), 2U);
            EXPECT_EQ(table.extent(0), 2U);
            EXPECT_EQ(table.extent(1), 3U);
            EXPECT_EQ((table[1, 2]), 6.0);
            EXPECT_EQ((table[0, 1]), 2.0);
        }

        // `std::formattable`, which tells a key `std::format` writes, with the standard's own formatters among them.
        static_assert(std::formattable<int, char> && std::formattable<std::string, char> &&
                      std::formattable<double, char>);
        static_assert(!std::formattable<Table, char>);

        TEST(StandardLibraryTest, ExpectedCarriesAValueOrARefusal)
        {
            EXPECT_EQ(half_of(8), 4);
            EXPECT_EQ(half_of(7).error(), "the number is odd");
        }

        TEST(StandardLibraryTest, AStopTokenSeesTheStopItsSourceAsks)
        {
            std::stop_source source;
            const std::stop_token token = source.get_token();
            EXPECT_FALSE(token.stop_requested());

            source.request_stop();

            EXPECT_TRUE(token.stop_requested());
        }

        TEST(StandardLibraryTest, AThreadThatJoinsItselfIsHandedAStopToken)
        {
            bool stopped = false;
            {
                std::jthread worker([&stopped](const std::stop_token& token)
                {
                    while (!token.stop_requested())
                    {
                        std::this_thread::yield();
                    }
                    stopped = true;
                });
                worker.request_stop();
            }

            EXPECT_TRUE(stopped);
        }

        TEST(StandardLibraryTest, TwoRangesAreWalkedInStep)
        {
            const std::vector<int> weights = {2, 3, 5};
            const std::vector<int> values = {10, 20, 30};

            std::vector<int> products;
            for (const auto [weight, value] : std::views::zip(weights, values))
            {
                products.push_back(weight * value);
            }

            EXPECT_THAT(products, ElementsAre(20, 60, 150));
        }

    } // namespace
} // namespace hylix
