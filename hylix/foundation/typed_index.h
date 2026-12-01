// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The typed indices of the library: one class template over a tag per index space, the integer it is held in and
/// the value it keeps back to name nothing, if any; the types that say which value that is; the macro that defines a
/// space and its index; the concepts the library's templates over an index ask of it; and the two spaces of a model,
/// its variables and its constraints.
///
/// An index is an unsigned integer that says which index space it counts in, and that is all that differs between
/// one kind of index and another, so `TypedIndex<Space, Integer, Sentinel>` is written once and a kind of index is an
/// alias of it. Two indices of different spaces are different types, as two hand-written classes would be: neither
/// converts to, compares with or is made from the other. An index is `explicit` both ways: made as `VariableId{3}`,
/// read as `id.value()`.
///
/// The integer is `std::size_t` unless the space asks for a narrower one, `std::uint32_t` say, to halve a column of
/// indices. Whether an index can name nothing, and by which value, is the third parameter, a type:
///
/// - `WithoutSentinel`, the default: every value names an element, and an index is never made without one, so there
///   is no default-made index and no question whether one names anything.
/// - `SentinelAtMax`: the largest value of the integer, whichever it is, is kept back, so that the elements are
///   numbered `0` up to one below it without a gap. A default-made index holds it and names nothing, `is_none()` asks
///   for it, and no index is made from it.
/// - `SentinelAt<kNoneValue>`: the value `kNoneValue`, of the index's own integer, is kept back, with the same
///   consequences.
///
/// Indices are ordered as their values are, the one that names nothing included: it comes where its value falls,
/// last for `SentinelAtMax`, first for a sentinel at 0.
///
/// The ids of a model, `VariableId` and `ConstraintId`, are indices of a `std::size_t` that keep its largest value
/// back. A model gives its ids once, numbered from 0 in the order the variables or the constraints are added;
/// removing one renumbers none of the rest, and its id is not given again. An id is therefore not a position. No id
/// carries its model, so that an id is one of the model it is handed to is that model's precondition.
///
/// An index prints with the word of its space, `variable 3`, and one that names nothing as `no variable`, through
/// `AbslStringify`, `std::formatter` and `operator<<`, and hashes by its value through `AbslHashValue` and
/// `std::hash`.
///
/// The file uses `attributes.h` and `printing.h` of the library, and Abseil's checks, printing and hashing. Every
/// header that names an element by its index uses it. A reader starts at `TypedIndex`.

#ifndef HYLIX_FOUNDATION_TYPED_INDEX_H_9F13BA02_A5C1_445C_847D_18281D3AA291
#define HYLIX_FOUNDATION_TYPED_INDEX_H_9F13BA02_A5C1_445C_847D_18281D3AA291

#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <limits>
#include <ostream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include "absl/hash/hash.h"
#include "absl/log/check.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"

namespace hylix
{
    /// A tag of an index space: it has a static `kName`, a `std::string_view`, which is what an index of the space is
    /// called where it prints. A tag has no other member and is never made.
    ///
    /// @tparam Space The type of the tag.
    template<typename Space>
    concept IndexSpace = requires {
        { Space::kName } -> std::same_as<const std::string_view&>;
    };

    /// An integer an index is held in: `std::uint8_t`, `std::uint16_t`, `std::uint32_t`, `std::uint64_t` or
    /// `std::size_t`.
    ///
    /// `bool` and the character types are unsigned integral types too, and are not numbers to count with; a type
    /// qualified `const` or `volatile` is not one either. `std::size_t` is named of its own, since on some systems it
    /// is none of the four of a fixed width.
    ///
    /// @tparam Integer The type of the integer.
    template<typename Integer>
    concept IndexInteger = std::same_as<Integer, std::uint8_t> || std::same_as<Integer, std::uint16_t> ||
        std::same_as<Integer, std::uint32_t> || std::same_as<Integer, std::uint64_t> ||
        std::same_as<Integer, std::size_t>;

    /// The sentinel of a space whose every value names an element: no value is kept back, and no index names
    /// nothing. A tag, never made.
    struct WithoutSentinel
    {
    };

    /// The sentinel of a space that keeps the largest value of its integer back to name no element, for whichever
    /// integer the index is held in: the elements are numbered from 0 without a gap, and the index that names nothing
    /// comes after every other. A tag, never made.
    struct SentinelAtMax
    {
        /// The value that names no element of a space held in `Integer`: its largest.
        ///
        /// @tparam Integer The integer of the indices it is the sentinel of.
        template<typename Integer>
            requires(IndexInteger<Integer>)
        static constexpr Integer kValue = std::numeric_limits<Integer>::max();
    };

    /// The sentinel of a space that keeps the value `kNoneValue` back to name no element. It is a sentinel only of
    /// indices held in the integer of `kNoneValue`. A tag, never made.
    ///
    /// @tparam kNoneValue The value that names no element, of the integer of the indices it is the sentinel of.
    template<auto kNoneValue>
        requires(IndexInteger<decltype(kNoneValue)>)
    struct SentinelAt
    {
        /// The value that names no element: `kNoneValue`, where `Integer` is its type.
        ///
        /// @tparam Integer The integer of the indices it is the sentinel of.
        template<typename Integer>
            requires(std::same_as<Integer, decltype(kNoneValue)>)
        static constexpr Integer kValue = kNoneValue;
    };

    /// A sentinel that keeps a value of `Integer` back: it has a static member template `kValue<Integer>` of type
    /// `Integer`, the value that names no element.
    ///
    /// @tparam Sentinel The type of the sentinel.
    /// @tparam Integer The integer of the indices it is the sentinel of.
    template<typename Sentinel, typename Integer>
    concept SentinelValue = IndexInteger<Integer> && requires {
        { Sentinel::template kValue<Integer> } -> std::same_as<const Integer&>;
    };

    /// A sentinel of indices held in `Integer`, an `IndexInteger`: `WithoutSentinel`, or one that keeps a value of
    /// `Integer` back. A sentinel of another integer is none, so that its value is never narrowed or widened on the
    /// way in.
    ///
    /// @tparam Sentinel The type of the sentinel.
    /// @tparam Integer The integer of the indices it is the sentinel of.
    template<typename Sentinel, typename Integer>
    concept IndexSentinel =
        IndexInteger<Integer> && (std::same_as<Sentinel, WithoutSentinel> || SentinelValue<Sentinel, Integer>);

    /// The index of an element of the index space `Space`: a variable, a constraint, a row.
    ///
    /// An index is only meaningful for the structure that gave it. It is ordered as its value is, the index that
    /// names nothing included. It prints as its space's name and its value, `variable 3`, and the index that names
    /// nothing as `no variable`. Trivially copyable, of the size of `Integer`.
    ///
    /// @tparam Space The tag of the index space.
    /// @tparam Integer The unsigned integer the index is held in.
    /// @tparam Sentinel `WithoutSentinel`, `SentinelAtMax`, or the `SentinelAt` of the value of `Integer` that names no
    ///     element.
    template<typename Space, typename Integer = std::size_t, typename Sentinel = WithoutSentinel>
        requires(IndexSpace<Space> && IndexInteger<Integer> && IndexSentinel<Sentinel, Integer>)
    class TypedIndex
    {
    public:
        /// The unsigned integer the index is held in.
        using Value = Integer;

        /// The index that names nothing: a member declared before it is given its element, or a place of a
        /// container sized before it is filled. It exists only where the space keeps a sentinel.
        constexpr TypedIndex()
            requires(SentinelValue<Sentinel, Integer>)
            : value_(no_value())
        {
        }

        /// The index of value `value`.
        ///
        /// @param value The number of the element in its space.
        /// @pre Where the space keeps a sentinel, `value` is not its value.
        constexpr explicit TypedIndex(const Value value)
            : value_(value)
        {
            if constexpr (SentinelValue<Sentinel, Integer>)
            {
                // Exact: every unsigned integer fits in `std::uintmax_t`.
                DCHECK(value != no_value())
                    << "called `TypedIndex::TypedIndex` with " << static_cast<std::uintmax_t>(value)
                    << ", the value kept for no " << Space::kName;
            }
        }

        /// Whether the index names nothing. It exists only where the space keeps a sentinel.
        ///
        /// @return True for a default-made index, false for one made from a value.
        [[nodiscard]] constexpr bool is_none() const
            requires(SentinelValue<Sentinel, Integer>)
        {
            return value_ == no_value();
        }

        /// The value the index was made from.
        ///
        /// @return The number of the element in its space.
        /// @pre Where the space keeps a sentinel, the index names an element.
        [[nodiscard]] constexpr Value value() const
        {
            if constexpr (SentinelValue<Sentinel, Integer>)
            {
                DCHECK(value_ != no_value()) << "called `TypedIndex::value` on the index of no " << Space::kName;
            }

            return value_;
        }

        /// Whether two indices of one space have one value.
        [[nodiscard]] friend constexpr bool operator==(TypedIndex, TypedIndex) = default;

        /// The order of two indices of one space: the order of their values, the index that names nothing where its
        /// value falls.
        [[nodiscard]] friend constexpr std::strong_ordering operator<=>(TypedIndex, TypedIndex) = default;

        /// Prints the index as the name of its space and its value, `variable 3`, and one that names nothing as
        /// `no variable`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param index The index to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const TypedIndex index)
        {
            if constexpr (SentinelValue<Sentinel, Integer>)
            {
                if (index.value_ == no_value())
                {
                    absl::Format(&sink, "no %s", Space::kName);
                    return;
                }
            }

            // Exact: every unsigned integer fits in `std::uintmax_t`, and `std::uint8_t` would print as a character.
            absl::Format(&sink, "%s %v", Space::kName, static_cast<std::uintmax_t>(index.value_));
        }

        /// Writes the text `AbslStringify` writes, `variable 3` or `no variable`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param index The index to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const TypedIndex index)
        {
            return stream << absl::StrCat(index);
        }

        /// Hashes the index by its value.
        ///
        /// @tparam State The state the value is combined into.
        /// @param state The state the value is combined into.
        /// @param index The index to hash.
        /// @return The state that has taken the value in.
        template<typename State>
            requires(HashState<State>)
        friend State AbslHashValue(State state, const TypedIndex index)
        {
            return State::combine(std::move(state), index.value_);
        }

    private:
        /// The value of the index that names nothing, where the space keeps a sentinel.
        ///
        /// @return The value the sentinel keeps back of `Value`.
        [[nodiscard]] static constexpr Value no_value()
            requires(SentinelValue<Sentinel, Integer>)
        {
            return Sentinel::template kValue<Integer>;
        }

        /// The number of the element in its space; `no_value()` where the index names none.
        Value value_;
    };

/// Defines an index space: the tag `space`, an empty struct whose `kName` is `word`, and the index `index`, the alias
/// `TypedIndex<space, ...>` of the arguments that follow, if any. The word is what an index of the space prints as:
/// `row 3`, `no row`.
///
/// It stands at namespace scope in `hylix` and is followed by a semicolon:
/// `HYLIX_DEFINE_INDEX_SPACE(RowSpace, Row, "row", std::size_t, SentinelAtMax);` is held in a `std::size_t` whose
/// largest value names no row, and `HYLIX_DEFINE_INDEX_SPACE(SlotSpace, Slot, "slot");` in a `std::size_t` with no
/// sentinel. The index it defines is checked, where it is defined, to model the concept `Index`.
///
/// @param space The name of the tag.
/// @param index The name of the index.
/// @param word The word an index of the space prints with, a string literal.
/// @param ... The integer and the sentinel of `TypedIndex`, where they are not its defaults.
// NOLINTBEGIN(bugprone-macro-parentheses): `space` and `index` are names, which cannot stand in parentheses.
#define HYLIX_DEFINE_INDEX_SPACE(space, index, word, ...)                                                              \
    /** The index space whose indices print as word. */                                                                \
    struct space                                                                                                       \
    {                                                                                                                  \
        /** What an index of this index space is called where it prints. */                                            \
        static constexpr std::string_view kName = word;                                                                \
    };                                                                                                                 \
    /** An index of the index space space, which prints as word and its value. */                                      \
    using index = TypedIndex<space __VA_OPT__(, ) __VA_ARGS__>;                                                        \
    static_assert(Index<index>, #index " should model the concept Index")
    // NOLINTEND(bugprone-macro-parentheses)

    /// An index of an index space: what the library's templates over an index ask of it.
    ///
    /// An index names the unsigned integer it is held in as `I::Value`, is made from one by `I{value}` and gives it
    /// back by `value()`, and neither way converts on its own, so that no bare number becomes an index unnoticed and
    /// no index a number. It is copied and compared as a value, ordered by a `<=>` that gives `std::strong_ordering`:
    /// the indices of a space are sorted, searched and kept in a run by their order. It need not have a default
    /// value. Every `TypedIndex` models it.
    ///
    /// @tparam I The type of the indices.
    template<typename I>
    concept Index = IndexInteger<typename I::Value> && std::copyable<I> && std::totally_ordered<I> &&
        std::three_way_comparable<I, std::strong_ordering> && std::constructible_from<I, typename I::Value> &&
        !std::convertible_to<typename I::Value, I> && !std::convertible_to<I, typename I::Value> &&
        requires(typename I::Value value, const I index) {
            I{value};
            { index.value() } -> std::same_as<typename I::Value>;
        };

    /// An index that can name nothing: an `Index` whose default-made value names no element, which `is_none()`
    /// answers for. Every `TypedIndex` whose sentinel keeps a value back models it.
    ///
    /// @tparam I The type of the indices.
    template<typename I>
    concept NullableIndex = Index<I> && std::regular<I> && requires(const I index) {
        { index.is_none() } -> std::same_as<bool>;
    };

    /// Whether `index` names nothing: what `is_none()` answers for an index that can name nothing, asked of any index.
    /// An index of a space that keeps no sentinel names an element whatever its value.
    ///
    /// @tparam I The type of the index.
    /// @param index The index asked about.
    /// @return `true` for the index that names nothing of a space that keeps one.
    template<typename I>
        requires(Index<I>)
    [[nodiscard]] constexpr bool is_none([[maybe_unused]] const I index)
    {
        if constexpr (NullableIndex<I>)
        {
            return index.is_none();
        }
        else
        {
            return false;
        }
    }

    HYLIX_DEFINE_INDEX_SPACE(VariableSpace, VariableId, "variable", std::size_t, SentinelAtMax);
    HYLIX_DEFINE_INDEX_SPACE(ConstraintSpace, ConstraintId, "constraint", std::size_t, SentinelAtMax);

    static_assert(NullableIndex<VariableId> && NullableIndex<ConstraintId>);
    static_assert(std::is_trivially_copyable_v<VariableId> && sizeof(VariableId) == sizeof(std::size_t));
    static_assert(std::is_trivially_copyable_v<ConstraintId> && sizeof(ConstraintId) == sizeof(std::size_t));
} // namespace hylix

/// `std::format` prints an index as `AbslStringify` does, and takes the specification of a string.
///
/// @tparam Space The tag of the index space.
/// @tparam Integer The unsigned integer the index is held in.
/// @tparam Sentinel `WithoutSentinel`, `SentinelAtMax`, or the `SentinelAt` of the value of `Integer` that names no
///     element.
template<typename Space, typename Integer, typename Sentinel>
    requires(hylix::IndexSpace<Space> && hylix::IndexInteger<Integer> && hylix::IndexSentinel<Sentinel, Integer>)
struct std::formatter<hylix::TypedIndex<Space, Integer, Sentinel>>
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

    /// Writes `variable 3`, or `no variable`, into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param index The index to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::TypedIndex<Space, Integer, Sentinel> index,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(index), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::hash` hashes an index as `AbslHashValue` does.
///
/// @tparam Space The tag of the index space.
/// @tparam Integer The unsigned integer the index is held in.
/// @tparam Sentinel `WithoutSentinel`, `SentinelAtMax`, or the `SentinelAt` of the value of `Integer` that names no
///     element.
template<typename Space, typename Integer, typename Sentinel>
    requires(hylix::IndexSpace<Space> && hylix::IndexInteger<Integer> && hylix::IndexSentinel<Sentinel, Integer>)
struct std::hash<hylix::TypedIndex<Space, Integer, Sentinel>>
{
    /// The hash of `index`.
    ///
    /// @param index The index to hash.
    /// @return The hash `absl::Hash` gives the index.
    [[nodiscard]] std::size_t operator()(const hylix::TypedIndex<Space, Integer, Sentinel> index) const
    {
        return absl::Hash<hylix::TypedIndex<Space, Integer, Sentinel>>{}(index);
    }
};

namespace hylix
{
    static_assert(std::formattable<VariableId, char> && std::formattable<ConstraintId, char>);
} // namespace hylix

#endif // HYLIX_FOUNDATION_TYPED_INDEX_H_9F13BA02_A5C1_445C_847D_18281D3AA291
