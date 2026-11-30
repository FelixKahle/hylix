// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <array>
#include <concepts>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"
#include "gtest/gtest.h"

#include "hylix/foundation/printing.h"
#include "hylix/model/block_names.h"

namespace hylix
{
    namespace
    {

        // A key that does not print.
        struct Silent
        {
            int value;
        };

        // A key `std::format` writes, and `absl::StrCat` does not.
        struct Depot
        {
            int number;
        };

        // An enum with a `std::formatter` alone, which `absl::StrCat` would write as its number.
        enum class Formatted
        {
            kNorth,
            kEast,
        };

        // An enum with an `AbslStringify` alone.
        enum class Hooked
        {
            kNorth,
            kEast,
        };

        // An enum with both, which write different words.
        enum class Both
        {
            kNorth,
            kEast,
        };

        // An enum with neither, named by its number.
        enum class Plain
        {
            kNorth,
            kEast,
        };

        // A struct with both, which write different words.
        struct BothStruct
        {
            int number;

            template<typename Sink>
                requires(StringifySink<Sink>)
            friend void AbslStringify(Sink& sink, const BothStruct& key)
            {
                absl::Format(&sink, "hooked %d", key.number);
            }
        };

        // The word of a direction of `Formatted`, `Hooked` or `Both`.
        template<typename E>
            requires(std::is_enum_v<E>)
        std::string_view word_of(const E direction)
        {
            return direction == E::kNorth ? "north" : "east";
        }

        template<typename Sink>
            requires(StringifySink<Sink>)
        void AbslStringify(Sink& sink, const Hooked direction)
        {
            sink.Append(word_of(direction));
        }

        template<typename Sink>
            requires(StringifySink<Sink>)
        void AbslStringify(Sink& sink, const Both direction)
        {
            sink.Append(absl::StrCat("hooked ", word_of(direction)));
        }
    } // namespace
} // namespace hylix

/// `std::format` writes a direction as `formatted ` and its word, or its word alone for `Formatted`.
///
/// @tparam E The enum.
template<typename E>
    requires(std::same_as<E, hylix::Formatted> || std::same_as<E, hylix::Both>)
struct std::formatter<E> : std::formatter<std::string_view>
{
    /// Writes the direction.
    ///
    /// @tparam FormatContext The context of the formatting.
    /// @param direction The direction.
    /// @param context The context.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    typename FormatContext::iterator format(const E direction, FormatContext& context) const
    {
        if constexpr (std::same_as<E, hylix::Both>)
        {
            return std::format_to(context.out(), "formatted {}", hylix::word_of(direction));
        }
        else
        {
            return std::format_to(context.out(), "{}", hylix::word_of(direction));
        }
    }
};

/// `std::format` writes a `BothStruct` as `formatted` and its number.
template<>
struct std::formatter<hylix::BothStruct> : std::formatter<int>
{
    /// Writes the key.
    ///
    /// @tparam FormatContext The context of the formatting.
    /// @param key The key.
    /// @param context The context.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    typename FormatContext::iterator format(const hylix::BothStruct& key, FormatContext& context) const
    {
        return std::format_to(context.out(), "formatted {}", key.number);
    }
};

/// `std::format` writes a depot as `depot 7`.
template<>
struct std::formatter<hylix::Depot> : std::formatter<int>
{
    /// Writes `depot` and the number.
    ///
    /// @tparam FormatContext The context of the formatting.
    /// @param depot The depot.
    /// @param context The context.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    typename FormatContext::iterator format(const hylix::Depot& depot, FormatContext& context) const
    {
        return std::format_to(context.out(), "depot {}", depot.number);
    }
};

namespace hylix
{
    namespace
    {

        static_assert(NameableKey<int> && NameableKey<std::string> && NameableKey<std::tuple<int, std::string>>);
        static_assert(NameableKey<Depot> && NameableKey<std::tuple<Depot, int>>);
        static_assert(NameableKey<std::pair<int, int>> && NameableKey<std::array<int, 2>>);
        static_assert(!NameableKey<Silent> && !NameableKey<std::tuple<int, Silent>>);

        TEST(BlockNamesTest, AnElementOfAnArrayIsNamedByItsIndices)
        {
            std::string name = "left over";

            write_element_name(name, "x", std::array<std::size_t, 2>{3, 14});
            EXPECT_EQ(name, "x[3,14]");

            write_element_name(name, "flow", std::array<std::size_t, 1>{0});
            EXPECT_EQ(name, "flow[0]");
        }

        TEST(BlockNamesTest, AnElementOfAMapIsNamedByItsKey)
        {
            std::string name = "left over";

            write_key_name(name, "open", 7);
            EXPECT_EQ(name, "open[7]");

            write_key_name(name, "open", std::string("north"));
            EXPECT_EQ(name, "open[north]");
        }

        TEST(BlockNamesTest, AKeyStdFormatWritesIsNamedAsItWritesIt)
        {
            std::string name;

            write_key_name(name, "open", Depot{7});
            EXPECT_EQ(name, "open[depot 7]");

            write_key_name(name, "ship", std::tuple<Depot, int>(Depot{3}, 2));
            EXPECT_EQ(name, "ship[depot 3,2]");
        }

        // A key's own `AbslStringify` first, then its `std::formatter`, and only then what `absl::StrCat` writes of a
        // type the user gave neither: an enum of neither is named by its number.
        TEST(BlockNamesTest, AKeyIsNamedByItsHookThenItsFormatterThenWhatAbseilWrites)
        {
            std::string name;

            write_key_name(name, "open", Formatted::kEast);
            EXPECT_EQ(name, "open[east]");
            write_key_name(name, "open", Hooked::kEast);
            EXPECT_EQ(name, "open[east]");
            write_key_name(name, "open", Both::kEast);
            EXPECT_EQ(name, "open[hooked east]");
            write_key_name(name, "open", Plain::kEast);
            EXPECT_EQ(name, "open[1]");
            write_key_name(name, "open", 7);
            EXPECT_EQ(name, "open[7]");
            write_key_name(name, "open", std::string("north"));
            EXPECT_EQ(name, "open[north]");
            write_key_name(name, "open", BothStruct{3});
            EXPECT_EQ(name, "open[hooked 3]");
        }

        TEST(BlockNamesTest, EachPartOfAKeyIsNamedInTheSameOrder)
        {
            std::string name;

            write_key_name(name, "ship", std::tuple<Formatted, int>(Formatted::kNorth, 2));
            EXPECT_EQ(name, "ship[north,2]");
            write_key_name(name, "ship", std::tuple<Both, Plain>(Both::kNorth, Plain::kEast));
            EXPECT_EQ(name, "ship[hooked north,1]");
        }

        TEST(BlockNamesTest, AKeyInPartsIsNamedByItsPartsJoinedByCommas)
        {
            std::string name;

            write_key_name(name, "ship", std::tuple<int, std::string, double>(2, "berlin", 0.5));
            EXPECT_EQ(name, "ship[2,berlin,0.5]");

            write_key_name(name, "ship", std::pair<int, int>(1, 2));
            EXPECT_EQ(name, "ship[1,2]");
        }

    } // namespace
} // namespace hylix
