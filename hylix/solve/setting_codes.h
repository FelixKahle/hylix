// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The codes of an enum HiGHS knows by integers: `SettingCode<E>`, the concept of such an enum, `CodeEnum`, the
/// concept of one whose codes are single bits, `BitEnum`, the reads of its table, `name_of`, `is_code_of` and
/// `every_bit_of`, and the printing of a value, `stringify_code_enum`.
///
/// An option of HiGHS that picks one of several by an integer (`simplex_strategy`, `0` to `4`) is an `enum class` of
/// the library whose underlying type is HiGHS's 32-bit integer and whose every enumerator has HiGHS's code as its
/// value, so that it is converted by its value. Its table is written once: a `constexpr` array of `SettingCode<E>`,
/// one row per enumerator with the name it prints as, lent by a function `setting_codes(std::type_identity<E>)` found
/// by argument-dependent lookup: through the tag, so that no value of the enum is made to find it, as an enum of bits
/// has no enumerator of 0. An option that is a set of flags (`iis_strategy`) is a `Flags<E>` over such an enum
/// whose codes are single bits.
///
/// A value of the enum that is no enumerator, which a value-initialised enum of bits is, has no name and prints as
/// its number.
///
/// The file uses `printing.h` and `attributes.h` of the library, and Abseil's printing. The enums of the settings,
/// `flags.h` and `setting.h` use it.

#ifndef HYLIX_SOLVE_SETTING_CODES_H_DC25BC7A_A0E9_415D_A44A_3AC93409D8F5
#define HYLIX_SOLVE_SETTING_CODES_H_DC25BC7A_A0E9_415D_A44A_3AC93409D8F5

#include <bit>
#include <concepts>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

#include "absl/strings/str_cat.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"

namespace hylix
{
    /// One enumerator of an enum HiGHS knows by integer codes, and the name it prints as: plain data, a row of the
    /// enum's table. The enumerator's value is HiGHS's code.
    ///
    /// @tparam E The enum.
    template<typename E>
        requires(std::is_enum_v<E>)
    struct SettingCode
    {
        /// The enumerator, whose value is HiGHS's code.
        E value;
        /// The name it prints as: lower case, words joined by `_`.
        std::string_view name;
    };

    /// An enum HiGHS knows by integer codes: its underlying type is HiGHS's 32-bit integer, and
    /// `setting_codes(std::type_identity<E>{})`, found by argument-dependent lookup through the tag, lends its table, a
    /// span of `SettingCode<E>` that names each enumerator once.
    ///
    /// @tparam E The enum.
    template<typename E>
    concept CodeEnum = std::is_enum_v<E> && std::same_as<std::underlying_type_t<E>, std::int32_t> && requires {
        { setting_codes(std::type_identity<E>{}) } -> std::same_as<std::span<const SettingCode<E>>>;
    };

    /// Whether every code of the table of `E` is a single bit, and no two are the same. `O(enumerators²)`, at
    /// compile time.
    ///
    /// @tparam E The enum.
    /// @return `true` where each code is a distinct power of two.
    template<typename E>
        requires(CodeEnum<E>)
    [[nodiscard]] consteval bool codes_are_distinct_bits()
    {
        const std::span<const SettingCode<E>> codes = setting_codes(std::type_identity<E>{});
        std::uint32_t seen = 0;
        for (const SettingCode<E>& entry : codes)
        {
            const auto code = static_cast<std::int32_t>(entry.value);
            // A code below zero is no bit; one at zero or above converts to the unsigned exactly.
            if (code <= 0 || !std::has_single_bit(static_cast<std::uint32_t>(code)) ||
                (seen & static_cast<std::uint32_t>(code)) != 0)
            {
                return false;
            }
            seen |= static_cast<std::uint32_t>(code);
        }
        return true;
    }

    /// An enum HiGHS knows as bits of an integer: a `CodeEnum` whose every code is a single bit of its own.
    ///
    /// @tparam E The enum.
    template<typename E>
    concept BitEnum = CodeEnum<E> && codes_are_distinct_bits<E>();

    /// The name `value` prints as. `O(enumerators)`.
    ///
    /// @tparam E The enum.
    /// @param value The value.
    /// @return Its name in the enum's table; absent where the value is no enumerator.
    template<typename E>
        requires(CodeEnum<E>)
    [[nodiscard]] constexpr std::optional<std::string_view> name_of(const E value)
    {
        for (const SettingCode<E>& entry : setting_codes(std::type_identity<E>{}))
        {
            if (entry.value == value)
            {
                return entry.name;
            }
        }
        return std::nullopt;
    }

    /// Writes `value` into `sink` as its name, or as its number where it is no enumerator: the hook every enum of
    /// codes, and every set of flags, prints through.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @tparam E The enum.
    /// @param sink The sink the text is written into.
    /// @param value The value to print.
    template<typename Sink, typename E>
        requires(StringifySink<Sink> && CodeEnum<E>)
    HYLIX_NOINLINE void stringify_code_enum(Sink& sink, const E value)
    {
        const std::optional<std::string_view> name = name_of(value);
        if (name.has_value())
        {
            sink.Append(*name);
            return;
        }
        sink.Append(absl::StrCat(std::to_underlying(value)));
    }

    /// Whether `code` is the code of an enumerator of `E`. `O(enumerators)`.
    ///
    /// @tparam E The enum.
    /// @param code The integer, as HiGHS holds it.
    /// @return `true` where a row of the enum's table has it.
    template<typename E>
        requires(CodeEnum<E>)
    [[nodiscard]] constexpr bool is_code_of(const std::int32_t code)
    {
        for (const SettingCode<E>& entry : setting_codes(std::type_identity<E>{}))
        {
            if (static_cast<std::int32_t>(entry.value) == code)
            {
                return true;
            }
        }
        return false;
    }

    /// The union of every bit of `E`: the integer that has each of its enumerators set. `O(enumerators)`.
    ///
    /// @tparam E The enum of bits.
    /// @return The bits of every enumerator, together.
    template<typename E>
        requires(BitEnum<E>)
    [[nodiscard]] constexpr std::int32_t every_bit_of()
    {
        std::int32_t bits = 0;
        for (const SettingCode<E>& entry : setting_codes(std::type_identity<E>{}))
        {
            bits |= static_cast<std::int32_t>(entry.value);
        }
        return bits;
    }
} // namespace hylix

#endif // HYLIX_SOLVE_SETTING_CODES_H_DC25BC7A_A0E9_415D_A44A_3AC93409D8F5
