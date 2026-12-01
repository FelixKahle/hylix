// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// One entry of a vector of a matrix: `Entry<I>`, an index and its coefficient.
///
/// The index is of a type the caller chooses: a `VariableId` for the entries of a row read by id, a `ConstraintId`
/// for those of a column, a `Column` or a `Row` for the entries read by position. An entry by id and one by position
/// are of two types, so one is never taken for the other.
///
/// The file uses `typed_index.h`, `printing.h` and `attributes.h` of the library, and Abseil's printing. The compressed
/// matrix, the views of the model's matrix and the model's adding of a column use it.

#ifndef HYLIX_MATRIX_ENTRY_H_75CE847B_E6A3_4D99_8B02_698420E91133
#define HYLIX_MATRIX_ENTRY_H_75CE847B_E6A3_4D99_8B02_698420E91133

#include <concepts>
#include <format>
#include <ostream>
#include <string>
#include <type_traits>

#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    /// One entry of a vector of a matrix: the index it stands at and its coefficient. Plain data, trivially copyable.
    ///
    /// It prints as `variable 3: 2.5`, its value with every digit it needs.
    ///
    /// @tparam I The type of the index: an id or a position.
    template<typename I>
        requires(Index<I>)
    struct Entry
    {
        /// The index: the variable of an entry of a row, the constraint of an entry of a column, or the position of
        /// either.
        I id;
        /// The coefficient.
        double value;

        /// Whether two entries hold the same index and the same coefficient.
        friend bool operator==(const Entry&, const Entry&) = default;

        /// Prints the entry as its index and its value, `variable 3: 2.5`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param entry The entry to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const Entry entry)
        {
            absl::Format(&sink, "%v: ", entry.id);
            stringify_number(sink, entry.value);
        }

        /// Writes the text `AbslStringify` writes, `variable 3: 2.5`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param entry The entry to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const Entry entry)
        {
            return stream << absl::StrCat(entry);
        }
    };
} // namespace hylix

/// `std::format` prints an entry as `AbslStringify` does, and takes the specification of a string.
///
/// @tparam I The type of the index.
template<typename I>
    requires(hylix::Index<I>)
struct std::formatter<hylix::Entry<I>>
{
public:
    /// Reads the specification of the text, as for a string.
    ///
    /// @param context The specification.
    /// @return The end of the specification read.
    constexpr std::format_parse_context::iterator parse(std::format_parse_context& context)
    {
        return text_formatter_.parse(context);
    }

    /// Writes `variable 3: 2.5` into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param entry The entry to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::Entry<I> entry, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(entry), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    static_assert(std::formattable<Entry<VariableId>, char> && std::formattable<Entry<ConstraintId>, char>);
    static_assert(std::is_trivially_copyable_v<Entry<VariableId>> && std::is_aggregate_v<Entry<VariableId>>);
} // namespace hylix

#endif // HYLIX_MATRIX_ENTRY_H_75CE847B_E6A3_4D99_8B02_698420E91133
