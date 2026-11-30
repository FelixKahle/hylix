// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The interval a row or a variable of a model is held within: `Bounds`.
///
/// HiGHS knows a row and a variable only by a pair of a lower and an upper end, either of which may be infinite, so
/// one type serves both. There is no sense (`<=`, `>=`, `=`) anywhere in the library: a sense is two of the six
/// makers. A lower end above the upper is the empty interval, which HiGHS keeps and answers as infeasible, so it is a
/// value and not a broken precondition.
///
/// The file uses `number.h`, `printing.h` and `attributes.h` of the library, and Abseil's checks, printing and
/// hashing. The constraints, the comparisons and the model use it.

#ifndef HYLIX_CONSTRAINT_BOUNDS_H_F4900CB0_9A15_4D14_AD88_BC199E410FF9
#define HYLIX_CONSTRAINT_BOUNDS_H_F4900CB0_9A15_4D14_AD88_BC199E410FF9

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <format>
#include <functional>
#include <ostream>
#include <string>
#include <type_traits>
#include <utility>

#include "absl/hash/hash.h"
#include "absl/log/check.h"
#include "absl/strings/str_cat.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/printing.h"

namespace hylix
{
    /// An interval `[lower, upper]` of `double`, either end of which may be infinite: what a row or a variable of a
    /// model is held within.
    ///
    /// It is made only by its makers, each of which establishes the invariant. A lower end above the upper is the
    /// empty interval, a value with a meaning: a row or a variable held within it makes the model infeasible.
    /// `Bounds` holds what the caller wrote and knows no model; an end whose size reaches a model's infinite bound is
    /// that model's business, and the functions that hand one to a model say so. Equal where both ends are equal, a
    /// zero of either sign alike. It prints as an interval, `[0, 10]`, `[0, inf)`, `(-inf, 2.5]`, `(-inf, inf)`, and
    /// an empty one as its two ends, `[5, 2]`; it hashes, a zero of either sign alike. Trivially copyable, 16 bytes.
    ///
    /// @invariant Neither end is NaN.
    /// @invariant The lower end is below `kInfinity`.
    /// @invariant The upper end is above `-kInfinity`.
    class Bounds
    {
    public:
        /// The interval `[lower, upper]`: empty where `lower > upper`.
        ///
        /// @param lower The lower end; `-kInfinity` where there is none.
        /// @param upper The upper end; `kInfinity` where there is none.
        /// @return The interval.
        /// @pre `lower` is finite or `-kInfinity`.
        /// @pre `upper` is finite or `kInfinity`.
        [[nodiscard]] static constexpr Bounds between(const double lower, const double upper)
        {
            DCHECK(lower < kInfinity) << "called `Bounds::between` with lower end " << lower;
            DCHECK(upper > -kInfinity) << "called `Bounds::between` with upper end " << upper;

            return Bounds(lower, upper);
        }

        /// The interval `[lower, inf)`.
        ///
        /// @param lower The lower end; `-kInfinity` where there is none.
        /// @return The interval.
        /// @pre `lower` is finite or `-kInfinity`.
        [[nodiscard]] static constexpr Bounds at_least(const double lower)
        {
            DCHECK(lower < kInfinity) << "called `Bounds::at_least` with lower end " << lower;

            return Bounds(lower, kInfinity);
        }

        /// The interval `(-inf, upper]`.
        ///
        /// @param upper The upper end; `kInfinity` where there is none.
        /// @return The interval.
        /// @pre `upper` is finite or `kInfinity`.
        [[nodiscard]] static constexpr Bounds at_most(const double upper)
        {
            DCHECK(upper > -kInfinity) << "called `Bounds::at_most` with upper end " << upper;

            return Bounds(-kInfinity, upper);
        }

        /// The interval `[value, value]`, of one number.
        ///
        /// @param value The number.
        /// @return The interval.
        /// @pre `value` is finite.
        [[nodiscard]] static constexpr Bounds equal(const double value)
        {
            DCHECK(is_finite(value)) << "called `Bounds::equal` with value " << value;

            return Bounds(value, value);
        }

        /// The interval `(-inf, inf)`, of every number.
        ///
        /// @return The interval.
        [[nodiscard]] static constexpr Bounds free()
        {
            return Bounds(-kInfinity, kInfinity);
        }

        /// The interval `[0, inf)`, which HiGHS gives a variable untold.
        ///
        /// @return The interval.
        [[nodiscard]] static constexpr Bounds non_negative()
        {
            return Bounds(0.0, kInfinity);
        }

        /// The lower end.
        ///
        /// @return The lower end, below `kInfinity`; `-kInfinity` where there is none.
        [[nodiscard]] constexpr double lower() const
        {
            return lower_;
        }

        /// The upper end.
        ///
        /// @return The upper end, above `-kInfinity`; `kInfinity` where there is none.
        [[nodiscard]] constexpr double upper() const
        {
            return upper_;
        }

        /// Whether the interval is every number.
        ///
        /// @return `true` where the lower end is `-kInfinity` and the upper `kInfinity`.
        [[nodiscard]] constexpr bool is_free() const
        {
            return lower_ == -kInfinity && upper_ == kInfinity;
        }

        /// Whether the interval is one number.
        ///
        /// @return `true` where the two ends are equal, and so finite.
        [[nodiscard]] constexpr bool is_fixed() const
        {
            return lower_ == upper_;
        }

        /// Whether the interval holds no number.
        ///
        /// @return `true` where the lower end is above the upper.
        [[nodiscard]] constexpr bool is_empty() const
        {
            return lower_ > upper_;
        }

        /// Whether `value` lies within the interval, its ends included.
        ///
        /// @param value The number.
        /// @return `true` where `lower() <= value <= upper()`; `false` for every number where the interval is empty.
        /// @pre `value` is not NaN.
        [[nodiscard]] constexpr bool contains(const double value) const
        {
            // NaN alone is unequal to itself.
            DCHECK(value == value) << "called `Bounds::contains` with value " << value;

            return lower_ <= value && value <= upper_;
        }

        /// The interval moved by `amount`: both ends moved by the same number, an infinite end kept.
        ///
        /// @param amount The number added to both ends.
        /// @return The interval `[lower() + amount, upper() + amount]`.
        /// @pre `amount` is finite.
        /// @pre `lower() + amount` is below `kInfinity`.
        /// @pre `upper() + amount` is above `-kInfinity`.
        [[nodiscard]] constexpr Bounds shifted(const double amount) const
        {
            DCHECK(is_finite(amount)) << "called `Bounds::shifted` with amount " << amount;
            const double lower = lower_ + amount;
            DCHECK(lower < kInfinity) << "called `Bounds::shifted` with amount " << amount
                                      << ", which takes the lower end " << lower_ << " to " << lower;
            const double upper = upper_ + amount;
            DCHECK(upper > -kInfinity) << "called `Bounds::shifted` with amount " << amount
                                       << ", which takes the upper end " << upper_ << " to " << upper;

            return Bounds(lower, upper);
        }

        /// The interval of this upper end and the lower end `lower`: one end set alone, the other kept. A lower end
        /// above the upper gives the empty interval, as `between` does.
        ///
        /// @param lower The new lower end.
        /// @return The interval `[lower, upper()]`.
        /// @pre `lower` is finite or `-kInfinity`: neither NaN nor `kInfinity`.
        [[nodiscard]] constexpr Bounds with_lower(const double lower) const
        {
            DCHECK(lower < kInfinity) << "called `Bounds::with_lower` with lower end " << lower;

            return Bounds(lower, upper_);
        }

        /// The interval of this lower end and the upper end `upper`: one end set alone, the other kept. An upper end
        /// below the lower gives the empty interval, as `between` does.
        ///
        /// @param upper The new upper end.
        /// @return The interval `[lower(), upper]`.
        /// @pre `upper` is finite or `kInfinity`: neither NaN nor `-kInfinity`.
        [[nodiscard]] constexpr Bounds with_upper(const double upper) const
        {
            DCHECK(upper > -kInfinity) << "called `Bounds::with_upper` with upper end " << upper;

            return Bounds(lower_, upper);
        }

        /// The numbers both intervals hold: the greater of the lower ends and the lesser of the upper ones.
        ///
        /// It is total: two intervals that do not meet give an empty one.
        ///
        /// @param other The other interval.
        /// @return The intersection of the two.
        [[nodiscard]] constexpr Bounds intersected(const Bounds other) const
        {
            return Bounds(std::max(lower_, other.lower_), std::min(upper_, other.upper_));
        }

        /// Whether two intervals have equal ends; a zero of either sign is equal to the other.
        [[nodiscard]] friend constexpr bool operator==(Bounds, Bounds) = default;

        /// Prints the interval as `[0, 10]`, `[0, inf)`, `(-inf, 2.5]` or `(-inf, inf)`, each end as the shortest
        /// number that reads back as itself; an empty one prints its two ends, `[5, 2]`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param bounds The interval to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const Bounds bounds)
        {
            sink.Append(bounds.lower_ == -kInfinity ? "(" : "[");
            stringify_number(sink, bounds.lower_);
            sink.Append(", ");
            stringify_number(sink, bounds.upper_);
            sink.Append(bounds.upper_ == kInfinity ? ")" : "]");
        }

        /// Writes the text `AbslStringify` writes, `[0, 10]`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param bounds The interval to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const Bounds bounds)
        {
            return stream << absl::StrCat(bounds);
        }

        /// Hashes the interval by its two ends, a zero of either sign alike, as `==` compares them.
        ///
        /// @tparam State The state the ends are combined into.
        /// @param state The state the ends are combined into.
        /// @param bounds The interval to hash.
        /// @return The state that has taken the ends in.
        template<typename State>
            requires(HashState<State>)
        friend State AbslHashValue(State state, const Bounds bounds)
        {
            return State::combine(std::move(state), without_sign_of_zero(bounds.lower_),
                                  without_sign_of_zero(bounds.upper_));
        }

    private:
        /// The interval of the two ends, which the maker that calls it has checked.
        ///
        /// @param lower The lower end.
        /// @param upper The upper end.
        constexpr Bounds(const double lower, const double upper)
            : lower_(lower)
            , upper_(upper)
        {
        }

        /// `value`, with a zero of either sign made the positive zero: what an end hashes as, so that two ends `==`
        /// calls equal hash alike.
        ///
        /// @param value The end.
        /// @return `value`, or `0.0` where it is a zero.
        [[nodiscard]] static constexpr double without_sign_of_zero(const double value)
        {
            return value == 0.0 ? 0.0 : value;
        }

        /// The lower end: not NaN, below `kInfinity`.
        double lower_;
        /// The upper end: not NaN, above `-kInfinity`.
        double upper_;
    };

    static_assert(std::is_trivially_copyable_v<Bounds> && sizeof(Bounds) == 2 * sizeof(double));
} // namespace hylix

/// `std::format` prints an interval as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::Bounds>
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

    /// Writes `[0, 10]` into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param bounds The interval to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::Bounds bounds, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(bounds), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::hash` hashes an interval as `AbslHashValue` does.
template<>
struct std::hash<hylix::Bounds>
{
    /// The hash of `bounds`.
    ///
    /// @param bounds The interval to hash.
    /// @return The hash `absl::Hash` gives the interval.
    [[nodiscard]] std::size_t operator()(const hylix::Bounds bounds) const
    {
        return absl::Hash<hylix::Bounds>{}(bounds);
    }
};

namespace hylix
{
    static_assert(std::formattable<Bounds, char>);
} // namespace hylix

#endif // HYLIX_CONSTRAINT_BOUNDS_H_F4900CB0_9A15_4D14_AD88_BC199E410FF9
