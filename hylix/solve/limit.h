// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// A setting whose value may be no limit at all: `Limit<T>`, the concept of its values, `LimitValue`, the unit of a
/// duration, `Seconds`, and no limit written as a value, `kNoLimit` of the type `NoLimit`.
///
/// HiGHS marks "no limit" with a number that cannot be one: an infinity for a duration or a number, the largest
/// 32-bit integer for a count. A `Limit<T>` says it in its type instead: `Limit<T>::none()` or `Limit<T>::at(value)`,
/// and `value()` is a `std::optional<T>`. As an optional does, it converts from its value, of the value's own type
/// alone, and from `kNoLimit`: `model.set(MipSettings::kNodeLimit, 1000)`, `model.set(RunSettings::kTimeLimit,
/// std::chrono::seconds{60})`, `model.set(MipSettings::kNodeLimit, kNoLimit)`. A limit prints as `at most 30 seconds`
/// or `no limit`, through `AbslStringify`, `std::formatter` and `operator<<`, and hashes through `AbslHashValue` and
/// `std::hash`.
///
/// The file uses `number.h`, `printing.h` and `attributes.h` of the library, and Abseil's checks, printing and hashing.
/// The settings use it.

#ifndef HYLIX_SOLVE_LIMIT_H_82ABA51F_909C_407F_BF0E_A14897E23CFD
#define HYLIX_SOLVE_LIMIT_H_82ABA51F_909C_407F_BF0E_A14897E23CFD

#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <limits>
#include <optional>
#include <ostream>
#include <string>
#include <type_traits>
#include <utility>

#include "absl/hash/hash.h"
#include "absl/log/check.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/printing.h"

namespace hylix
{
    /// A duration in seconds, of a `double`: the unit of every time a setting or a run states.
    using Seconds = std::chrono::duration<double>;

    /// What a limit may be a limit of: a duration in `Seconds`, a count in `std::int32_t`, HiGHS's integer, or a
    /// number in `double`.
    ///
    /// @tparam T The type of the value.
    template<typename T>
    concept LimitValue = std::same_as<T, Seconds> || std::same_as<T, std::int32_t> || std::same_as<T, double>;

    /// No limit, written as a value: the type of `kNoLimit`, which every `Limit` converts from. Made only by name: its
    /// constructor is `explicit`, so that an empty brace is never taken for it.
    struct NoLimit
    {
        /// The one value.
        constexpr explicit NoLimit() = default;
    };

    /// No limit, of every kind of limit: `model.set(RunSettings::kTimeLimit, kNoLimit)`.
    inline constexpr NoLimit kNoLimit{};

    /// A duration of `std::chrono` that converts to `Seconds` without loss, as `std::chrono` converts implicitly.
    ///
    /// @tparam V The type of the duration.
    template<typename V>
    concept LosslessDuration =
        requires {
            typename V::rep;
            typename V::period;
        } && std::same_as<V, std::chrono::duration<typename V::rep, typename V::period>> &&
        std::is_convertible_v<V, Seconds>;

    /// A value a `Limit<T>` converts from: a `T` and no other type; for a duration, any `std::chrono::duration` that
    /// `std::chrono` converts to `Seconds` without loss.
    ///
    /// @tparam V The type of the value given.
    /// @tparam T The type of the limit's value.
    template<typename V, typename T>
    concept LimitArgument = LimitValue<T> &&
        ((std::same_as<T, Seconds> && LosslessDuration<V>) || (!std::same_as<T, Seconds> && std::same_as<V, T>));

    /// A limit that is a value, or no limit at all.
    ///
    /// It ends the convention that a huge number is no number: HiGHS's infinity, or its largest 32-bit integer, is
    /// what `none()` travels as, and no value of `at` may be it. Trivially copyable where `T` is. It prints as
    /// `at most 30 seconds`, `at most 1000` or `no limit`.
    ///
    /// @tparam T The type of the value: `Seconds`, `std::int32_t` or `double`.
    template<typename T>
        requires(LimitValue<T>)
    class Limit
    {
    public:
        /// No limit.
        ///
        /// @return The limit that is none.
        [[nodiscard]] static constexpr Limit none()
        {
            return Limit(std::nullopt);
        }

        /// The limit `value`.
        ///
        /// @param value The value of the limit.
        /// @return The limit at `value`.
        /// @pre `value` is not the value that means no limit: the infinity of a duration or a number, the largest
        ///     `std::int32_t` of a count.
        /// @pre A duration or a number is finite: neither NaN nor the negative infinity.
        [[nodiscard]] static Limit at(const T value)
        {
            DCHECK(!means_none(value)) << "called `Limit::at` with " << text_of(value)
                                       << ", the value that means no limit";
            DCHECK(is_finite_value(value)) << "called `Limit::at` with " << text_of(value) << ", which is not finite";

            return Limit(value);
        }

        /// The limit `value`, written as the value: `Limit<std::int32_t> nodes = 1000;`,
        /// `Limit<Seconds> time = std::chrono::seconds{60};`. As `at`, from the value's own type alone, or a duration
        /// `std::chrono` converts to `Seconds` without loss: not `explicit`, as the conversion of an optional from its
        /// value is not.
        ///
        /// @tparam V The type of the value.
        /// @param value The value of the limit.
        /// @pre `value` is not the value that means no limit: the infinity of a duration or a number, the largest
        ///     `std::int32_t` of a count.
        /// @pre A duration or a number is finite: neither NaN nor the negative infinity.
        template<typename V>
            requires(LimitArgument<V, T>)
        Limit(const V value) // NOLINT(google-explicit-constructor): a limit is written as its value.
                             // Exact: `T` itself, or a duration `std::chrono` converts to `Seconds` without loss, by
                             // `LimitArgument`.
            : value_(static_cast<T>(value))
        {
            DCHECK(!means_none(*value_)) << "called `Limit::Limit` with " << text_of(*value_)
                                         << ", the value that means no limit";
            DCHECK(is_finite_value(*value_))
                << "called `Limit::Limit` with " << text_of(*value_) << ", which is not finite";
        }

        /// No limit, written as `kNoLimit`: not `explicit`, so that `kNoLimit` is a limit of every kind.
        constexpr Limit(NoLimit /*none*/) // NOLINT(google-explicit-constructor): no limit is written as a value.
            : value_(std::nullopt)
        {
        }

        /// The value of the limit.
        ///
        /// @return The value; absent where there is no limit.
        [[nodiscard]] constexpr std::optional<T> value() const
        {
            return value_;
        }

        /// Whether there is no limit.
        ///
        /// @return `true` for `none()`.
        [[nodiscard]] constexpr bool is_none() const
        {
            return !value_.has_value();
        }

        /// Whether two limits are both none or both at one value.
        [[nodiscard]] friend constexpr bool operator==(const Limit&, const Limit&) = default;

        /// Hashes the limit by whether it is none and by its value.
        ///
        /// @tparam State The state the members are combined into.
        /// @param state The state the members are combined into.
        /// @param limit The limit to hash.
        /// @return The state that has taken the members in.
        template<typename State>
            requires(HashState<State>)
        friend State AbslHashValue(State state, const Limit& limit)
        {
            // Abseil hashes an optional free of collisions between its absent and its present values.
            if constexpr (std::same_as<T, Seconds>)
            {
                const std::optional<double> seconds =
                    limit.value_.has_value() ? std::optional<double>(limit.value_->count()) : std::nullopt;
                return State::combine(std::move(state), seconds);
            }
            else
            {
                return State::combine(std::move(state), limit.value_);
            }
        }

        /// Prints the limit as `at most 30 seconds`, `at most 1000` or `no limit`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param limit The limit to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const Limit& limit)
        {
            if (!limit.value_.has_value())
            {
                sink.Append("no limit");
                return;
            }

            sink.Append("at most ");
            if constexpr (std::same_as<T, Seconds>)
            {
                stringify_number(sink, limit.value_->count());
                sink.Append(" seconds");
            }
            else if constexpr (std::same_as<T, double>)
            {
                stringify_number(sink, *limit.value_);
            }
            else
            {
                absl::Format(&sink, "%d", *limit.value_);
            }
        }

        /// Writes the text `AbslStringify` writes, `at most 30 seconds`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param limit The limit to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const Limit& limit)
        {
            return stream << absl::StrCat(limit);
        }

    private:
        /// The limit `value`, or none where it is absent.
        ///
        /// @param value The value; absent for no limit.
        constexpr explicit Limit(const std::optional<T> value)
            : value_(value)
        {
        }

        /// Whether `value` is what HiGHS reads as no limit.
        ///
        /// @param value The value.
        /// @return `true` for the infinity of a duration or a number, and the largest `std::int32_t`.
        [[nodiscard]] static constexpr bool means_none(const T value)
        {
            if constexpr (std::same_as<T, Seconds>)
            {
                return value.count() == kInfinity;
            }
            else if constexpr (std::same_as<T, double>)
            {
                return value == kInfinity;
            }
            else
            {
                return value == std::numeric_limits<std::int32_t>::max();
            }
        }

        /// Whether `value` is finite: every count is; a duration or a number is where it is neither NaN nor infinite.
        ///
        /// @param value The value.
        /// @return `true` where it is finite.
        [[nodiscard]] static constexpr bool is_finite_value(const T value)
        {
            if constexpr (std::same_as<T, Seconds>)
            {
                return is_finite(value.count());
            }
            else if constexpr (std::same_as<T, double>)
            {
                return is_finite(value);
            }
            else
            {
                return true;
            }
        }

        /// `value` as a number in text, for the message of a failed check.
        ///
        /// @param value The value.
        /// @return The text of the number, in seconds for a duration.
        [[nodiscard]] HYLIX_COLD static std::string text_of(const T value)
        {
            std::string text;
            if constexpr (std::same_as<T, Seconds>)
            {
                absl::StrAppend(&text, value.count());
            }
            else
            {
                absl::StrAppend(&text, value);
            }
            return text;
        }

        /// The value; absent where there is no limit.
        std::optional<T> value_;
    };
} // namespace hylix

/// `std::format` prints a limit as `AbslStringify` does, and takes the specification of a string.
///
/// @tparam T The type of the value.
template<typename T>
    requires(hylix::LimitValue<T>)
struct std::formatter<hylix::Limit<T>>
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

    /// Writes `at most 30 seconds` or `no limit` into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param limit The limit to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::Limit<T>& limit, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(limit), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::hash` hashes a limit as `AbslHashValue` does.
///
/// @tparam T The type of the value.
template<typename T>
    requires(hylix::LimitValue<T>)
struct std::hash<hylix::Limit<T>>
{
    /// The hash of `limit`.
    ///
    /// @param limit The limit to hash.
    /// @return The hash `absl::Hash` gives the limit.
    [[nodiscard]] std::size_t operator()(const hylix::Limit<T>& limit) const
    {
        return absl::Hash<hylix::Limit<T>>{}(limit);
    }
};

namespace hylix
{
    static_assert(std::formattable<Limit<Seconds>, char> && std::formattable<Limit<std::int32_t>, char>);
} // namespace hylix

#endif // HYLIX_SOLVE_LIMIT_H_82ABA51F_909C_407F_BF0E_A14897E23CFD
