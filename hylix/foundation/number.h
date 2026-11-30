// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The number of the library: what a caller may write beside an expression, how it becomes the `double` HiGHS
/// computes in, the infinite bound, the test of a finite number, and the integers a size or an index is written as.
///
/// HiGHS computes in `double`, so every coefficient, cost and bound of a model is a `double`, and no type of the
/// library takes its number as a template parameter. `Scalar` is what an operator accepts beside an expression,
/// `to_double` the one conversion of such a number, `kInfinity` the bound that is no bound, and `is_finite` the
/// predicate of every precondition on a coefficient. `StandardInteger` is what a size or an index is written as.
///
/// The file uses nothing of the library. Every header that takes a number of a model uses it.

#ifndef HYLIX_FOUNDATION_NUMBER_H_5D79E127_4B34_492A_8641_113BD87168FF
#define HYLIX_FOUNDATION_NUMBER_H_5D79E127_4B34_492A_8641_113BD87168FF

#include <concepts>
#include <limits>
#include <type_traits>

namespace hylix
{
    /// A number a caller may write beside an expression: an arithmetic type of the language other than `bool`, the
    /// character types and `long double`, `const` or not.
    ///
    /// So `2 * x` and `x / 3.0f` compile, and `true * x` and `'a' * x` do not. The character types left out are
    /// `char`, `wchar_t`, `char8_t`, `char16_t` and `char32_t`, the types of a character literal. `signed char` and
    /// `unsigned char` are admitted: they are `std::int8_t` and `std::uint8_t`, which a caller writes as numbers.
    /// `long double` is refused on every platform, as wide as `double` there or not, because a floating type wider
    /// than `double` has values that do not convert to one.
    ///
    /// @tparam T The type of the number.
    template<typename T>
    concept Scalar = std::is_arithmetic_v<T> && !std::same_as<std::remove_cv_t<T>, bool> &&
        !std::same_as<std::remove_cv_t<T>, char> && !std::same_as<std::remove_cv_t<T>, wchar_t> &&
        !std::same_as<std::remove_cv_t<T>, char8_t> && !std::same_as<std::remove_cv_t<T>, char16_t> &&
        !std::same_as<std::remove_cv_t<T>, char32_t> &&
        // The type is named only to refuse it.
        !std::same_as<std::remove_cv_t<T>, long double>; // NOLINT(google-runtime-float)

    /// An integer of a standard signed or unsigned type, neither a `bool` nor a character: what a size of a dimension
    /// and an index of an array are written as, and what `std::cmp_equal` and its kin compare.
    ///
    /// `signed char` and `unsigned char` are admitted, as `std::int8_t` and `std::uint8_t`; the types of a character
    /// literal are not.
    ///
    /// @tparam T The type of the integer.
    template<typename T>
    concept StandardInteger =
        std::integral<T> && !std::same_as<std::remove_cv_t<T>, bool> && !std::same_as<std::remove_cv_t<T>, char> &&
        !std::same_as<std::remove_cv_t<T>, wchar_t> && !std::same_as<std::remove_cv_t<T>, char8_t> &&
        !std::same_as<std::remove_cv_t<T>, char16_t> && !std::same_as<std::remove_cv_t<T>, char32_t>;

    /// `value` as the `double` HiGHS computes in: the one conversion of a caller's number.
    ///
    /// Every value of every admitted type converts, with defined behaviour: each integer and each `float` lies within
    /// the range of `double`. A value a `double` holds, every `float` and `double` among them, is kept exactly. An
    /// integer whose size passes `2^53` may be rounded, as the language's conversion rounds, which is to the nearest
    /// `double` in the default rounding mode. No check can know whether the caller meant the rounded value, so none is
    /// made.
    ///
    /// @tparam T The type of the number.
    /// @param value The number.
    /// @return `value` itself where a `double` holds it, and otherwise the integer `value` rounded as the conversion
    ///     rounds.
    template<typename T>
        requires(Scalar<T>)
    [[nodiscard]] constexpr double to_double(const T value)
    {
        // Defined for every admitted type, whose values all lie within the range of `double`: exact for every value
        // a `double` holds, and rounded as the conversion rounds for any other, as the doc says.
        return static_cast<double>(value);
    }

    /// The infinite bound: a lower bound of `-kInfinity` or an upper bound of `kInfinity` is no bound.
    ///
    /// It is the infinity of `double`, which HiGHS reads as its own infinite bound.
    inline constexpr double kInfinity = std::numeric_limits<double>::infinity();

    /// Whether `value` is a finite number: neither NaN nor infinite.
    ///
    /// @param value The number.
    /// @return `true` where `value` is finite, `false` where it is NaN, `kInfinity` or `-kInfinity`.
    [[nodiscard]] constexpr bool is_finite(const double value)
    {
        // A comparison with NaN is false, so the two comparisons hold together exactly for the numbers that are
        // neither NaN nor infinite.
        return -kInfinity < value && value < kInfinity;
    }
} // namespace hylix

#endif // HYLIX_FOUNDATION_NUMBER_H_5D79E127_4B34_492A_8641_113BD87168FF
