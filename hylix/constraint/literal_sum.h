// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What the logic helpers sum: the literals written as arguments, held by value, and a range of literals, held as
/// `sum` holds a range.
///
/// A helper of `logic.h` takes its literals in one of two forms, told apart by their types: one or more arguments
/// that are `LiteralLike`, or one `LiteralRange`. A type that is both is neither, so no call is ambiguous. Each
/// argument and each element is made a `Literal`, so that a binary variable and a literal, or a caller's type that
/// converts to one, sum alike.
///
/// The file uses `literal.h`, `arithmetic.h`, `summation.h` and `walk.h` of the library. `logic.h` uses it.

#ifndef HYLIX_CONSTRAINT_LITERAL_SUM_H_8606FD2C_B828_44EE_99F2_D6AD556C67BE
#define HYLIX_CONSTRAINT_LITERAL_SUM_H_8606FD2C_B828_44EE_99F2_D6AD556C67BE

#include <concepts>
#include <ranges>
#include <type_traits>
#include <utility>

#include "hylix/expression/arithmetic.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/summation.h"
#include "hylix/expression/walk.h"

namespace hylix
{
    /// The projection that makes an element of a range of literals a `Literal`: what a logic helper sums a range
    /// through. It holds nothing.
    struct AsLiteral
    {
        /// `literal`, as a `Literal`.
        ///
        /// @tparam T The type of the element.
        /// @param literal The element: a binary variable, a literal, or what converts to one.
        /// @return The literal it converts to.
        template<typename T>
            requires(LiteralLike<const T&>)
        [[nodiscard]] constexpr Literal operator()(const T& literal) const
        {
            return literal;
        }
    };

    /// A range of literals that a logic helper takes: one that `sum` can hold through `AsLiteral`, so a forward range
    /// whose elements convert to a `Literal`, and that does not itself convert to one, as an argument of the other
    /// form would.
    ///
    /// A range of continuous variables is refused here, at the helper, and not inside it. A range that can be walked
    /// once only is refused, since the constraint may be appended more than once.
    ///
    /// @tparam R The type of the range, as a forwarding reference deduces it.
    template<typename R>
    concept LiteralRange = SummableRange<R, AsLiteral> && !LiteralLike<const std::remove_reference_t<R>&>;

    /// The literals written as arguments, as the operators add them: each made a `Literal`, the first alone a
    /// `Literal`, and each further one added to those before it, `Addition<Addition<Literal, Literal>, Literal>`.
    ///
    /// @tparam Ls The types of the arguments.
    template<typename... Ls>
        requires(sizeof...(Ls) > 0 && (LiteralLike<const Ls&> && ...))
    using LiteralSum = decltype((... + static_cast<Literal>(std::declval<const Ls&>())));

    /// The sum of a range of literals, as `sum` holds the range: a view of an lvalue the caller keeps, the owner of an
    /// rvalue, a copy of a view.
    ///
    /// @tparam R The type of the range, as a forwarding reference deduces it.
    template<typename R>
        requires(LiteralRange<R>)
    using LiteralRangeSum = Summation<std::views::all_t<R>, AsLiteral>;

    /// The literals written as arguments, added as the operators add them.
    ///
    /// @tparam Ls The types of the arguments.
    /// @param literals The arguments: binary variables, literals, or what converts to one.
    /// @return Their sum, held by value; it allocates nothing.
    template<typename... Ls>
        requires(sizeof...(Ls) > 0 && (LiteralLike<const Ls&> && ...))
    [[nodiscard]] constexpr LiteralSum<Ls...> sum_of_literals(const Ls&... literals)
    {
        return (... + static_cast<Literal>(literals));
    }

    static_assert(std::same_as<LiteralSum<BinaryVariable>, Literal>);
    static_assert(
        std::same_as<LiteralSum<BinaryVariable, Literal, Literal>, Addition<Addition<Literal, Literal>, Literal>>);
    static_assert(std::is_empty_v<AsLiteral>);
} // namespace hylix

#endif // HYLIX_CONSTRAINT_LITERAL_SUM_H_8606FD2C_B828_44EE_99F2_D6AD556C67BE
