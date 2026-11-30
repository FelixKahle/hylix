// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <cstddef>
#include <format>
#include <functional>
#include <limits>
#include <ostream>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "absl/container/flat_hash_map.h"
#include "absl/hash/hash.h"
#include "absl/log/check.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"

namespace hylix
{
    namespace
    {

        // A sink that has the two calls a sink is asked for, and keeps what it is handed.
        struct KeepingSink
        {
            void Append(const std::string_view piece)
            {
                text.append(piece);
            }

            friend void AbslFormatFlush(KeepingSink* const sink, const std::string_view piece)
            {
                sink->Append(piece);
            }

            std::string text;
        };

        // A sink that takes text by `Append` alone, which `absl::Format` cannot write into.
        struct SinkWithoutFlush
        {
            void Append(const std::string_view piece)
            {
                text.append(piece);
            }

            std::string text;
        };

    } // namespace

    // A sink that `absl::Format` could write into but that has no `Append`. Its flush is declared and not defined:
    // only the concept asks for it. It stands outside the anonymous namespace, where a function that is declared and
    // never used is no warning.
    struct SinkWithoutAppend
    {
        friend void AbslFormatFlush(SinkWithoutAppend* sink, std::string_view piece);
    };

    namespace
    {

        // A type with neither of the calls the two concepts ask for.
        struct Unrelated
        {
        };

        static_assert(StringifySink<KeepingSink>);
        static_assert(!StringifySink<SinkWithoutAppend>);
        static_assert(!StringifySink<SinkWithoutFlush>);
        static_assert(!StringifySink<Unrelated>);

        static_assert(HashState<absl::HashState>);
        static_assert(!HashState<Unrelated>);
        static_assert(!HashState<std::size_t>);

        // A numbered crate: a type that prints and hashes as every type of the library that does, through the two
        // hooks, the operator of a stream and the two standard specialisations that delegate to them.
        class Crate
        {
        public:
            constexpr explicit Crate(const std::size_t number)
                : number_(number)
            {
            }

            [[nodiscard]] friend constexpr bool operator==(Crate, Crate) = default;

            // Prints `crate 3`.
            template<typename Sink>
                requires(StringifySink<Sink>)
            HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const Crate crate)
            {
                absl::Format(&sink, "crate %v", crate.number_);
            }

            // Streams the text `AbslStringify` writes.
            HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const Crate crate)
            {
                return stream << absl::StrCat(crate);
            }

            // Hashes the number.
            template<typename State>
                requires(HashState<State>)
            friend State AbslHashValue(State state, const Crate crate)
            {
                return State::combine(std::move(state), crate.number_);
            }

        private:
            std::size_t number_;
        };

    } // namespace
} // namespace hylix

// `std::format` prints a crate as `AbslStringify` does.
template<>
struct std::formatter<hylix::Crate>
{
public:
    constexpr std::format_parse_context::iterator parse(std::format_parse_context& context)
    {
        return text_formatter_.parse(context);
    }

    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    [[nodiscard]] HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::Crate crate,
                                                                         FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(crate), context);
    }

private:
    std::formatter<std::string> text_formatter_;
};

// `std::hash` hashes a crate as `AbslHashValue` does.
template<>
struct std::hash<hylix::Crate>
{
    [[nodiscard]] std::size_t operator()(const hylix::Crate crate) const
    {
        return absl::Hash<hylix::Crate>{}(crate);
    }
};

namespace hylix
{
    namespace
    {

        using ::testing::Pair;
        using ::testing::UnorderedElementsAre;

        // `std::format` takes a crate wherever it takes a value, a range of crates among them.
        static_assert(std::formattable<Crate, char>);

        TEST(TextSinkTest, ASinkAppendsToItsStringEveryWayAndPrintsANumberInFull)
        {
            std::string text = "a";
            TextSink sink(text);

            sink.Append("b");
            absl::Format(&sink, "%d", 7);
            stringify_number(sink, 0.1);

            EXPECT_EQ(text, "ab70.1");
            static_assert(StringifySink<TextSink>);
            static_assert(!std::copy_constructible<TextSink> && std::move_constructible<TextSink>);
        }

        TEST(PrintingTest, TheHookWritesIntoASinkOfTheConcept)
        {
            KeepingSink sink;

            AbslStringify(sink, Crate(3));

            EXPECT_EQ(sink.text, "crate 3");
        }

        TEST(PrintingTest, StrCatPrintsThroughTheHook)
        {
            EXPECT_EQ(absl::StrCat(Crate(3)), "crate 3");
            EXPECT_EQ(absl::StrCat("in ", Crate(12), " of 20"), "in crate 12 of 20");
        }

        TEST(PrintingTest, StrFormatPrintsThroughTheHook)
        {
            EXPECT_EQ(absl::StrFormat("%v", Crate(7)), "crate 7");
        }

        TEST(PrintingTest, StdFormatPrintsAsTheHookDoes)
        {
            EXPECT_EQ(std::format("{}", Crate(3)), "crate 3");
            EXPECT_EQ(std::format("[{}]", Crate(40)), "[crate 40]");
            // The specification of a string applies to the text.
            EXPECT_EQ(std::format("[{:>9}]", Crate(4)), "[  crate 4]");
            EXPECT_EQ(std::format("{}", std::vector<Crate>{Crate(1), Crate(2)}), "[crate 1, crate 2]");
        }

        TEST(PrintingTest, AStreamPrintsAsTheHookDoes)
        {
            std::ostringstream stream;

            stream << Crate(3) << " and " << Crate(5);

            EXPECT_EQ(stream.str(), "crate 3 and crate 5");
        }

        TEST(PrintingTest, EqualValuesHashAlike)
        {
            EXPECT_EQ(absl::Hash<Crate>{}(Crate(5)), absl::Hash<Crate>{}(Crate(5)));
            EXPECT_NE(absl::Hash<Crate>{}(Crate(5)), absl::Hash<Crate>{}(Crate(6)));
        }

        TEST(PrintingTest, StdHashHashesAsTheHookDoes)
        {
            EXPECT_EQ(std::hash<Crate>{}(Crate(5)), absl::Hash<Crate>{}(Crate(5)));
            EXPECT_EQ(std::hash<Crate>{}(Crate(9)), absl::Hash<Crate>{}(Crate(9)));
        }

        TEST(PrintingTest, AValueIsAKeyOfBothKindsOfHashTable)
        {
            std::unordered_map<Crate, int> standard_map;
            absl::flat_hash_map<Crate, int> abseil_map;

            for (std::size_t number = 0; number < 3; ++number)
            {
                standard_map[Crate(number)] += 1;
                abseil_map[Crate(number)] += 1;
            }
            standard_map[Crate(1)] += 1;
            abseil_map[Crate(1)] += 1;

            EXPECT_THAT(standard_map, UnorderedElementsAre(Pair(Crate(0), 1), Pair(Crate(1), 2), Pair(Crate(2), 1)));
            EXPECT_THAT(abseil_map, UnorderedElementsAre(Pair(Crate(0), 1), Pair(Crate(1), 2), Pair(Crate(2), 1)));
        }

        // The text `stringify_number` writes for `value`.
        std::string number_text(const double value)
        {
            KeepingSink sink;
            stringify_number(sink, value);
            return sink.text;
        }

        TEST(PrintingTest, ANumberPrintsAsTheShortestTextThatReadsBackAsIt)
        {
            EXPECT_EQ(number_text(0.1), "0.1");
            EXPECT_EQ(number_text(2.0), "2");
            EXPECT_EQ(number_text(-2.5), "-2.5");
            EXPECT_EQ(number_text(123456789.0), "123456789");
            EXPECT_EQ(number_text(1.0000001), "1.0000001");
            EXPECT_EQ(number_text(1.0 / 3.0), "0.3333333333333333");
            EXPECT_EQ(number_text(1e300), "1e+300");
            EXPECT_EQ(number_text(std::numeric_limits<double>::max()), "1.7976931348623157e+308");
            EXPECT_EQ(number_text(std::numeric_limits<double>::denorm_min()), "5e-324");
        }

        TEST(PrintingTest, TwoNumbersThatDifferPastTheSixthDigitPrintApart)
        {
            EXPECT_NE(number_text(123456789.0), number_text(123457000.0));
            EXPECT_EQ(number_text(123457000.0), "123457000");
        }

        TEST(PrintingTest, AZeroOfEitherSignPrintsAsZero)
        {
            EXPECT_EQ(number_text(0.0), "0");
            EXPECT_EQ(number_text(-0.0), "0");
        }

        TEST(PrintingTest, AnInfinityPrintsWithItsSign)
        {
            EXPECT_EQ(number_text(std::numeric_limits<double>::infinity()), "inf");
            EXPECT_EQ(number_text(-std::numeric_limits<double>::infinity()), "-inf");
        }

        TEST(PrintingTest, ANumberIsWrittenAfterWhatTheSinkHolds)
        {
            KeepingSink sink{.text = "x = "};

            stringify_number(sink, 0.5);

            EXPECT_EQ(sink.text, "x = 0.5");
        }

// A broken check ends the program only in a build with assertions, so these tests exist in that build alone.
#if HYLIX_ASSERTIONS_ON

        TEST(PrintingDeathTest, TheStreamOfACheckPrintsThroughTheHook)
        {
            EXPECT_DEATH(DCHECK(false) << "the check of " << Crate(3), "the check of crate 3");
        }

#endif // HYLIX_ASSERTIONS_ON

    } // namespace
} // namespace hylix
