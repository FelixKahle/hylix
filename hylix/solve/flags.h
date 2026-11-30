// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// A set of flags of an enum HiGHS knows as bits: `Flags<E>`, and its walk, `FlagsIterator<E>`.
///
/// An option of HiGHS that is an integer of bits (`iis_strategy`, `presolve_rule_off`) is a `Flags<E>` over an
/// `enum class` whose codes are single bits (`BitEnum`): `Flags<E>{E::kA, E::kB}`, `has`, `|`, `&`. A set is a
/// range of its enumerators, in the order of their bits, and prints as their names in braces, `{ruiz, pc}`, through
/// `AbslStringify`, `std::formatter` and `operator<<`, and hashes through `AbslHashValue` and `std::hash`.
///
/// The file uses `setting_codes.h`, `printing.h` and `attributes.h` of the library, and Abseil's checks, printing and
/// hashing. The settings use it.

#ifndef HYLIX_SOLVE_FLAGS_H_7060E8F2_850B_4C7C_AA0D_1074D574DD80
#define HYLIX_SOLVE_FLAGS_H_7060E8F2_850B_4C7C_AA0D_1074D574DD80

#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <initializer_list>
#include <iterator>
#include <ostream>
#include <ranges>
#include <string>
#include <utility>

#include "absl/hash/hash.h"
#include "absl/log/check.h"
#include "absl/strings/str_cat.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"
#include "hylix/solve/setting_codes.h"

namespace hylix
{
    template<typename T>
        requires(std::copyable<T>)
    struct SettingCodec;

    template<typename E>
        requires(BitEnum<E>)
    class Flags;

    /// The walk of a set of flags: each enumerator that is set, from the lowest bit up. A small regular value that
    /// holds the bits still to walk, so that it stays valid without its set; only a set makes one that walks.
    ///
    /// @tparam E The enum of bits.
    template<typename E>
        requires(BitEnum<E>)
    class FlagsIterator
    {
    public:
        /// The type of an element: the enumerator.
        using value_type = E;
        /// The type of a distance between two iterators.
        using difference_type = std::ptrdiff_t;

        /// The walk of nothing, ended.
        constexpr FlagsIterator() = default;

        /// The enumerator of the lowest bit still to walk.
        ///
        /// @return The enumerator.
        /// @pre The walk has not ended.
        [[nodiscard]] constexpr E operator*() const
        {
            DCHECK(bits_ != 0) << "called `FlagsIterator::operator*` on a walk that has ended";

            // A `BitEnum`'s codes are positive 32-bit integers, so its lowest bit converts back exactly.
            return static_cast<E>(static_cast<std::int32_t>(bits_ & (~bits_ + 1U)));
        }

        /// Steps past the lowest bit.
        ///
        /// @return This iterator.
        constexpr FlagsIterator& operator++()
        {
            bits_ &= bits_ - 1U;
            return *this;
        }

        /// Steps past the lowest bit.
        ///
        /// @return The iterator as it was.
        constexpr FlagsIterator operator++(int)
        {
            const FlagsIterator before = *this;
            ++*this;
            return before;
        }

        /// Whether two walks have the same bits still to walk.
        [[nodiscard]] friend constexpr bool operator==(const FlagsIterator&, const FlagsIterator&) = default;

        /// Whether the walk has ended.
        ///
        /// @param iterator The walk.
        /// @return `true` where no bit is left.
        [[nodiscard]] friend constexpr bool operator==(const FlagsIterator& iterator, std::default_sentinel_t)
        {
            return iterator.bits_ == 0;
        }

    private:
        friend class Flags<E>;

        /// The walk of `bits`, from the lowest.
        ///
        /// @param bits The bits still to walk, those of the set that makes the walk.
        constexpr explicit FlagsIterator(const std::uint32_t bits)
            : bits_(bits)
        {
        }

        /// The bits still to walk.
        std::uint32_t bits_ = 0;
    };

    /// A set of flags: the enumerators of `E` that are set. Trivially copyable, one word; the empty set is made by
    /// default. A range of its enumerators, from the lowest bit up, that stays valid without the set.
    ///
    /// @tparam E The enum of bits.
    /// @invariant No bit is set but those of enumerators of `E`.
    template<typename E>
        requires(BitEnum<E>)
    class Flags : public std::ranges::view_interface<Flags<E>>
    {
    public:
        /// The empty set.
        constexpr Flags() = default;

        /// The set of `values`; a braced list of flags converts to the set it lists.
        ///
        /// @param values The enumerators that are set; one named twice is set once.
        /// @pre Each of `values` is an enumerator of `E`.
        constexpr Flags(const std::initializer_list<E> values)
        {
            for (const E value : values)
            {
                DCHECK(is_code_of<E>(std::to_underlying(value)))
                    << "called `Flags::Flags` with " << std::to_underlying(value)
                    << ", which is no enumerator of its enum";

                bits_ |= bit_of(value);
            }
        }

        /// Whether `value` is set.
        ///
        /// @param value The enumerator.
        /// @return `true` where it is.
        [[nodiscard]] constexpr bool has(const E value) const
        {
            return (bits_ & bit_of(value)) != 0;
        }

        /// How many enumerators are set. `O(1)`.
        ///
        /// @return The count of the set's bits.
        [[nodiscard]] constexpr std::size_t size() const
        {
            return static_cast<std::size_t>(std::popcount(bits_));
        }

        /// Whether no enumerator is set.
        ///
        /// @return `true` for the empty set.
        [[nodiscard]] constexpr bool empty() const
        {
            return bits_ == 0;
        }

        /// The start of the walk of the enumerators that are set.
        ///
        /// @return The iterator at the lowest bit.
        [[nodiscard]] constexpr FlagsIterator<E> begin() const
        {
            return FlagsIterator<E>(bits_);
        }

        /// The end of the walk.
        ///
        /// @return The sentinel.
        [[nodiscard]] constexpr std::default_sentinel_t end() const
        {
            return std::default_sentinel;
        }

        /// The set of every enumerator either set has.
        ///
        /// @param left One set.
        /// @param right The other.
        /// @return Their union.
        [[nodiscard]] friend constexpr Flags operator|(const Flags left, const Flags right)
        {
            return Flags(left.bits_ | right.bits_);
        }

        /// The set of every enumerator both sets have.
        ///
        /// @param left One set.
        /// @param right The other.
        /// @return Their intersection.
        [[nodiscard]] friend constexpr Flags operator&(const Flags left, const Flags right)
        {
            return Flags(left.bits_ & right.bits_);
        }

        /// Whether two sets have the same enumerators.
        ///
        /// @param left One set.
        /// @param right The other.
        /// @return `true` where each has the enumerators of the other.
        [[nodiscard]] friend constexpr bool operator==(const Flags left, const Flags right)
        {
            return left.bits_ == right.bits_;
        }

        /// Prints the set as its names in braces, in the order of their bits: `{ruiz, pc}`, or `{}`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param flags The set to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const Flags& flags)
        {
            sink.Append("{");
            bool first = true;
            for (const E value : flags)
            {
                if (!first)
                {
                    sink.Append(", ");
                }
                stringify_code_enum(sink, value);
                first = false;
            }
            sink.Append("}");
        }

        /// Writes the text `AbslStringify` writes, `{ruiz, pc}`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param flags The set to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const Flags& flags)
        {
            return stream << absl::StrCat(flags);
        }

        /// Hashes the set by its enumerators.
        ///
        /// @tparam State The state the bits are combined into.
        /// @param state The state the bits are combined into.
        /// @param flags The set to hash.
        /// @return The state that has taken the bits in.
        template<typename State>
            requires(HashState<State>)
        friend State AbslHashValue(State state, const Flags flags)
        {
            return State::combine(std::move(state), flags.bits_);
        }

    private:
        // The codec of a set reads and makes its bits; befriended as the template, since naming its specialisation
        // here would ask whether this class, still incomplete, is copyable.
        template<typename T>
            requires(std::copyable<T>)
        friend struct SettingCodec;

        /// The set of `bits`.
        ///
        /// @param bits The bits, each one of an enumerator.
        constexpr explicit Flags(const std::uint32_t bits)
            : bits_(bits)
        {
        }

        /// The bit of `value`.
        ///
        /// @param value The enumerator.
        /// @return Its code, a single bit, as an unsigned.
        [[nodiscard]] static constexpr std::uint32_t bit_of(const E value)
        {
            // A `BitEnum`'s codes are positive, so each converts to the unsigned exactly.
            return static_cast<std::uint32_t>(static_cast<std::int32_t>(value));
        }

        /// The bits of the enumerators that are set.
        std::uint32_t bits_ = 0;
    };
} // namespace hylix

/// `std::format` prints a set of flags as `AbslStringify` does, and takes the specification of a string.
///
/// @tparam E The enum of bits.
template<typename E>
    requires(hylix::BitEnum<E>)
struct std::formatter<hylix::Flags<E>>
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

    /// Writes the names of the set in braces into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param flags The set to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::Flags<E>& flags, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(flags), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::hash` hashes a set of flags as `AbslHashValue` does.
///
/// @tparam E The enum of bits.
template<typename E>
    requires(hylix::BitEnum<E>)
struct std::hash<hylix::Flags<E>>
{
    /// The hash of `flags`.
    ///
    /// @param flags The set to hash.
    /// @return The hash `absl::Hash` gives the set.
    [[nodiscard]] std::size_t operator()(const hylix::Flags<E> flags) const
    {
        return absl::Hash<hylix::Flags<E>>{}(flags);
    }
};

// The standard invites a specialisation of `enable_borrowed_range` for a type of the program, and Doxygen finds it
// only within its namespace.
namespace std::ranges // NOLINT(bugprone-std-namespace-modification)
{
    /// A set of flags is a borrowed range: each of its iterators holds the bits still to walk.
    template<typename E>
        requires(hylix::BitEnum<E>)
    inline constexpr bool enable_borrowed_range<hylix::Flags<E>> = true;
} // namespace std::ranges

#endif // HYLIX_SOLVE_FLAGS_H_7060E8F2_850B_4C7C_AA0D_1074D574DD80
