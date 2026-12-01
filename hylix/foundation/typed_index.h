// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The ids of a model's variables and constraints: one class template over a tag per index space, the macro that
/// defines a space and its id, the two spaces there are, and the concept every id of the library models.
///
/// An id is a `std::size_t` that says which index space it counts in, and that is all that differs between one
/// kind of id and another, so `TypedId<Space>` is written once and a kind of id is an alias of it: `VariableId` is
/// `TypedId<VariableSpace>`, `ConstraintId` is `TypedId<ConstraintSpace>`. Two ids of different spaces are
/// different types, as two hand-written classes would be: neither converts to, compares with or is made from the
/// other. An id is `explicit` both ways: made as `VariableId{3}`, read as `id.value()`. A model gives its ids once,
/// numbered from 0 in the order the variables or the constraints are added; removing one renumbers none of the
/// rest, and its id is not given again. An id is therefore not a position. No id carries its model, so that an id
/// is one of the model it is handed to is that model's precondition.
///
/// A default-made id names nothing: it holds the largest `std::size_t`, which no model gives, so the check a model
/// makes that an id is one of its own catches it.
///
/// An id prints with the name of its space, `variable 3` and `constraint 5`, and a default-made one as
/// `no variable` and `no constraint`, through `AbslStringify`, `std::formatter` and `operator<<`, and hashes by its
/// value through `AbslHashValue` and `std::hash`. The concept `Id` states what the library's templates over an id
/// ask of it.
///
/// The file uses `printing.h` and `attributes.h` of the library, and Abseil's printing and hashing. Every header
/// that names a variable or a constraint by its id uses it. A reader starts at `TypedId`.

#ifndef HYLIX_FOUNDATION_TYPED_INDEX_H_9F13BA02_A5C1_445C_847D_18281D3AA291
#define HYLIX_FOUNDATION_TYPED_INDEX_H_9F13BA02_A5C1_445C_847D_18281D3AA291

#include <compare>
#include <concepts>
#include <cstddef>
#include <format>
#include <functional>
#include <limits>
#include <ostream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include "absl/hash/hash.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"

namespace hylix
{
    /// A tag of an index space: it has a static `kName`, a `std::string_view`, which is what an id of the space is
    /// called where it prints. A tag has no other member and is never made.
    ///
    /// @tparam Space The type of the tag.
    template<typename Space>
    concept IndexSpace = requires {
        { Space::kName } -> std::same_as<const std::string_view&>;
    };

    /// The id of an element of the index space `Space` of a model: a variable, a constraint.
    ///
    /// A model gives the ids once, numbered from 0 in the order the elements are added, and never renumbers them.
    /// An id is only meaningful for the model that gave it. It prints as its space's name and its value,
    /// `variable 3`; a default-made one names nothing and prints as `no variable`. Trivially copyable, of the size of
    /// a `std::size_t`.
    ///
    /// @tparam Space The tag of the index space.
    template<typename Space>
        requires(IndexSpace<Space>)
    class TypedId
    {
    public:
        /// The id that names nothing: a member declared before it is given its element, or a place of a container
        /// sized before it is filled.
        ///
        /// It holds the largest `std::size_t`, which no model gives, so the check every function of a model makes
        /// that an id is one of its own refuses it. It prints as `no` and the name of its space.
        constexpr TypedId() = default;

        /// The id of value `value`.
        ///
        /// @param value The number of the element among the elements its model has been given, from 0.
        constexpr explicit TypedId(const std::size_t value)
            : value_(value)
        {
        }

        /// The value the id was made from.
        ///
        /// @return The number of the element among the elements its model has been given, from 0; the largest
        ///     `std::size_t` for a default-made id.
        [[nodiscard]] constexpr std::size_t value() const
        {
            return value_;
        }

        /// Whether two ids of one space have one value.
        [[nodiscard]] friend constexpr bool operator==(TypedId, TypedId) = default;

        /// The order of two ids of one space: the order of their values.
        [[nodiscard]] friend constexpr std::strong_ordering operator<=>(TypedId, TypedId) = default;

        /// Prints the id as the name of its space and its value, `variable 3`, and a default-made one as
        /// `no variable`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param id The id to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const TypedId id)
        {
            if (id.value_ == kNoValue)
            {
                absl::Format(&sink, "no %s", Space::kName);
                return;
            }

            absl::Format(&sink, "%s %v", Space::kName, id.value_);
        }

        /// Writes the text `AbslStringify` writes, `variable 3` or `no variable`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param id The id to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const TypedId id)
        {
            return stream << absl::StrCat(id);
        }

        /// Hashes the id by its value.
        ///
        /// @tparam State The state the value is combined into.
        /// @param state The state the value is combined into.
        /// @param id The id to hash.
        /// @return The state that has taken the value in.
        template<typename State>
            requires(HashState<State>)
        friend State AbslHashValue(State state, const TypedId id)
        {
            return State::combine(std::move(state), id.value_);
        }

    private:
        /// The value of a default-made id: the largest `std::size_t`, which no model gives.
        static constexpr std::size_t kNoValue = std::numeric_limits<std::size_t>::max();

        /// The number of the element among the elements its model has been given, from 0; `kNoValue` where the id
        /// names none.
        std::size_t value_ = kNoValue;
    };

/// Defines an index space: the tag `space`, an empty struct whose `kName` is `word`, and the id `id`, the alias
/// `TypedId<space>`. The word is what an id of the space prints as: `variable 3`, `no variable`.
///
/// It stands at namespace scope in `hylix` and is followed by a semicolon. The id need not end in `Id`: the matrix
/// layer writes `HYLIX_DEFINE_INDEX_SPACE(RowSpace, Row, "row")`.
///
/// @param space The name of the tag.
/// @param id The name of the id.
/// @param word The word an id of the space prints with, a string literal.
#define HYLIX_DEFINE_INDEX_SPACE(space, id, word)                                                                      \
    /** The index space whose ids print as word. */                                                                    \
    struct space                                                                                                       \
    {                                                                                                                  \
        /** What an id of this index space is called where it prints. */                                               \
        static constexpr std::string_view kName = word;                                                                \
    };                                                                                                                 \
    /** An id of the index space space, which prints as word and its value. */                                         \
    using id = TypedId<space> // NOLINT(bugprone-macro-parentheses): the argument is a name, which cannot stand in them.

    HYLIX_DEFINE_INDEX_SPACE(VariableSpace, VariableId, "variable");
    HYLIX_DEFINE_INDEX_SPACE(ConstraintSpace, ConstraintId, "constraint");

    static_assert(IndexSpace<VariableSpace> && IndexSpace<ConstraintSpace>);
    static_assert(std::is_trivially_copyable_v<VariableId> && sizeof(VariableId) == sizeof(std::size_t));
    static_assert(std::is_trivially_copyable_v<ConstraintId> && sizeof(ConstraintId) == sizeof(std::size_t));

    /// An id of an index space: what the library's templates over an id ask of it.
    ///
    /// An id is made from its value by `I{value}` and gives it back by `value()`, both a `std::size_t`, and neither
    /// way converts on its own, so that no bare number becomes an id unnoticed and no id a number. It is a regular
    /// value, ordered by a `<=>` that gives `std::strong_ordering`: the ids of an index space are sorted, searched and
    /// kept in a run by their order. Every `TypedId`, so `VariableId` and `ConstraintId`, models it.
    ///
    /// @tparam I The type of the ids.
    template<typename I>
    concept Id = std::regular<I> && std::totally_ordered<I> && std::three_way_comparable<I, std::strong_ordering> &&
        std::constructible_from<I, std::size_t> && !std::convertible_to<std::size_t, I> &&
        !std::convertible_to<I, std::size_t> && requires(std::size_t value, const I id) {
            I{value};
            { id.value() } -> std::same_as<std::size_t>;
        };

    static_assert(Id<VariableId> && Id<ConstraintId>);
} // namespace hylix

/// `std::format` prints an id as `AbslStringify` does, and takes the specification of a string.
///
/// @tparam Space The tag of the index space.
template<typename Space>
    requires(hylix::IndexSpace<Space>)
struct std::formatter<hylix::TypedId<Space>>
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
    /// @param id The id to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::TypedId<Space> id, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(id), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::hash` hashes an id as `AbslHashValue` does.
///
/// @tparam Space The tag of the index space.
template<typename Space>
    requires(hylix::IndexSpace<Space>)
struct std::hash<hylix::TypedId<Space>>
{
    /// The hash of `id`.
    ///
    /// @param id The id to hash.
    /// @return The hash `absl::Hash` gives the id.
    [[nodiscard]] std::size_t operator()(const hylix::TypedId<Space> id) const
    {
        return absl::Hash<hylix::TypedId<Space>>{}(id);
    }
};

namespace hylix
{
    static_assert(std::formattable<VariableId, char> && std::formattable<ConstraintId, char>);
} // namespace hylix

#endif // HYLIX_FOUNDATION_TYPED_INDEX_H_9F13BA02_A5C1_445C_847D_18281D3AA291
