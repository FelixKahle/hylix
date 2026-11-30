// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// Every assignment of 0 and 1 to a few literals, as a range: `truth_table(n)`, whose rows are `TruthRow`s.
///
/// A test of a logic helper checks the row the helper builds against the condition its name says, for every way its
/// literals can be 0 or 1. The literals stand for the variables of the ids `0` to `n - 1`, and a row is a `Point` of
/// them, so `evaluate(constraint.expression(), row)` is the value of the row's expression at that assignment.
///
/// The file uses `variable.h`, `printing.h` and `attributes.h` of the library, and Abseil's checks and printing. The
/// tests of the logic helpers use it.

#ifndef HYLIX_TESTING_TRUTH_TABLE_H_F66D2283_E32F_425A_BFC4_71AC99A9230A
#define HYLIX_TESTING_TRUTH_TABLE_H_F66D2283_E32F_425A_BFC4_71AC99A9230A

#include <bit>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <type_traits>

#include "absl/log/check.h"
#include "absl/strings/str_format.h"

#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"

namespace hylix::testing
{
    /// The most literals a truth table is made for: its rows double with each, so the bound keeps every table, of at
    /// most 65536 rows, cheap to walk in a test, and every shift of a row's bits well within a `std::uint64_t`.
    inline constexpr std::size_t kLargestTruthTable = 16;

    /// One assignment of 0 and 1 to `size()` literals: the literal at position `i` stands for the variable of id `i`.
    ///
    /// It is a `Point`: `row[variable]` is 1 or 0. It prints as its values in order, `[1, 0, 1]`. Trivially copyable.
    ///
    /// @invariant The literals are at most `kLargestTruthTable`, and no bit at or above their count is set.
    class TruthRow
    {
    public:
        /// The assignment whose literal at position `i` is 1 exactly where bit `i` of `ones` is set.
        ///
        /// @param ones The values, bit `i` for the literal at position `i`.
        /// @param literal_count The number of literals.
        /// @pre `literal_count` is at most `kLargestTruthTable`.
        /// @pre No bit of `ones` at or above `literal_count` is set.
        constexpr TruthRow(const std::uint64_t ones, const std::size_t literal_count)
            : ones_(ones)
            , literal_count_(literal_count)
        {
            DCHECK(literal_count <= kLargestTruthTable) << "called `TruthRow::TruthRow` with " << literal_count
                                                        << " literals, more than " << kLargestTruthTable;
            DCHECK(ones >> literal_count == 0)
                << "called `TruthRow::TruthRow` with the ones " << ones << ", past " << literal_count << " literals";
        }

        /// The number of literals.
        ///
        /// @return The number of literals the row assigns.
        [[nodiscard]] constexpr std::size_t size() const
        {
            return literal_count_;
        }

        /// Whether the literal at `position` is 1.
        ///
        /// @param position The position of the literal, from 0.
        /// @return `true` where it is 1, `false` where it is 0.
        /// @pre `position` is below `size()`.
        [[nodiscard]] constexpr bool is_one(const std::size_t position) const
        {
            DCHECK(position < literal_count_)
                << "called `TruthRow::is_one` with position " << position << ", past " << literal_count_ << " literals";

            return ((ones_ >> position) & 1U) != 0;
        }

        /// The number of literals that are 1.
        ///
        /// @return The count of ones among the literals.
        [[nodiscard]] constexpr std::size_t one_count() const
        {
            return static_cast<std::size_t>(std::popcount(ones_));
        }

        /// The value of `variable`: 1 or 0, as the literal at the position of its id is.
        ///
        /// @param variable The variable.
        /// @return 1.0 where the literal is 1, 0.0 where it is 0.
        /// @pre The id of `variable` is below `size()`.
        [[nodiscard]] double operator[](const Variable variable) const
        {
            const std::size_t position = variable.id().value();
            DCHECK(position < literal_count_)
                << "called `TruthRow::operator[]` with " << variable << ", past " << literal_count_ << " literals";

            return is_one(position) ? 1.0 : 0.0;
        }

        /// Prints the row as its values in order, `[1, 0, 1]`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param row The row to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const TruthRow row)
        {
            sink.Append("[");
            for (std::size_t position = 0; position < row.literal_count_; ++position)
            {
                absl::Format(&sink, "%s%d", position == 0 ? "" : ", ", row.is_one(position) ? 1 : 0);
            }
            sink.Append("]");
        }

    private:
        /// The values, bit `i` for the literal at position `i`; no bit at or above `literal_count_` is set.
        std::uint64_t ones_;
        /// The number of literals, at most `kLargestTruthTable`.
        std::size_t literal_count_;
    };

    /// What makes the row of a truth table from its number: a function object that holds the number of literals.
    struct TruthRowOf
    {
        /// The number of literals of every row it makes.
        std::size_t literal_count = 0;

        /// The row whose values are the bits of `ones`.
        ///
        /// @param ones The number of the row, whose bit `i` is the literal at position `i`.
        /// @return The row.
        /// @pre No bit of `ones` at or above `literal_count` is set.
        [[nodiscard]] constexpr TruthRow operator()(const std::uint64_t ones) const
        {
            // A count past the largest is `TruthRow`'s to refuse, and would leave the shift undefined.
            DCHECK(literal_count > kLargestTruthTable || ones >> literal_count == 0)
                << "called `TruthRowOf::operator()` with the ones " << ones << ", past " << literal_count
                << " literals";

            return TruthRow(ones, literal_count);
        }
    };

    /// The rows of a truth table: the numbers `0` to `2^n - 1`, each made a row.
    using TruthTableRows =
        std::ranges::transform_view<std::ranges::iota_view<std::uint64_t, std::uint64_t>, TruthRowOf>;

    /// Every assignment of 0 and 1 to `literal_count` literals, in the order of the numbers whose bits they are: the
    /// first literal changes fastest.
    ///
    /// A random-access and sized range of `2^literal_count` rows; a table of no literals has the one empty row.
    ///
    /// @param literal_count The number of literals.
    /// @return The rows.
    /// @pre `literal_count` is at most `kLargestTruthTable`.
    [[nodiscard]] inline TruthTableRows truth_table(const std::size_t literal_count)
    {
        DCHECK(literal_count <= kLargestTruthTable)
            << "called `truth_table` with " << literal_count << " literals, more than " << kLargestTruthTable;

        const std::uint64_t row_count = std::uint64_t{1} << literal_count;
        return TruthTableRows(std::ranges::iota_view<std::uint64_t, std::uint64_t>(0, row_count),
                              TruthRowOf{
                                  .literal_count = literal_count,
                              });
    }

    static_assert(std::ranges::random_access_range<TruthTableRows> && std::ranges::sized_range<TruthTableRows>);
    static_assert(std::is_trivially_copyable_v<TruthRow>);
} // namespace hylix::testing

#endif // HYLIX_TESTING_TRUTH_TABLE_H_F66D2283_E32F_425A_BFC4_71AC99A9230A
