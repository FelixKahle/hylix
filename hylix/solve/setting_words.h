// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The words of an enum HiGHS knows by strings: `SettingWord<E>`, the concept of such an enum, `WordEnum`, the two
/// ways through its table, `word_of` and `value_of_word`, and the printing of a value, `stringify_word_enum`.
///
/// An option of HiGHS that picks one of several by a string (`"off"`, `"choose"`, `"on"`; `"simplex"`, `"ipm"`) is an
/// `enum class` of the library, and the enum's table of words is written once: a `constexpr` array of
/// `SettingWord<E>`, lent by a function `setting_words(std::type_identity<E>)` found by argument-dependent lookup
/// through the tag, as the table of an enum of codes is, so that no value of the enum is made to find it. The codec
/// of the setting reads it both ways, and the enum prints its enumerator's word through it. A value of the enum that
/// is no enumerator, which a value-initialised enum can be, has no word and prints as its number.
///
/// The file uses `printing.h` and `attributes.h` of the library, and Abseil's checks and printing. The enums of the
/// settings and `setting.h` use it.

#ifndef HYLIX_SOLVE_SETTING_WORDS_H_AC72F708_F804_4A59_A923_C617E3CADE09
#define HYLIX_SOLVE_SETTING_WORDS_H_AC72F708_F804_4A59_A923_C617E3CADE09

#include <concepts>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

#include "absl/log/check.h"
#include "absl/strings/str_cat.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"

namespace hylix
{
    /// One enumerator of an enum HiGHS knows by strings, and its word: plain data, a row of the enum's table.
    ///
    /// @tparam E The enum.
    template<typename E>
        requires(std::is_enum_v<E>)
    struct SettingWord
    {
        /// The enumerator.
        E value;
        /// The word HiGHS knows it by, as HiGHS's option takes it: lower case, with no space.
        std::string_view word;
    };

    /// An enum HiGHS knows by strings: `setting_words(std::type_identity<E>{})`, found by argument-dependent lookup
    /// through the tag, lends its table, a span of `SettingWord<E>` that names each enumerator once, with a word of
    /// its own.
    ///
    /// @tparam E The enum.
    template<typename E>
    concept WordEnum = std::is_enum_v<E> && requires {
        { setting_words(std::type_identity<E>{}) } -> std::same_as<std::span<const SettingWord<E>>>;
    };

    /// The word of `value`. `O(enumerators)`.
    ///
    /// @tparam E The enum.
    /// @param value The value.
    /// @return Its word in the enum's table; absent where the value is no enumerator.
    template<typename E>
        requires(WordEnum<E>)
    [[nodiscard]] constexpr std::optional<std::string_view> word_of(const E value)
    {
        for (const SettingWord<E>& entry : setting_words(std::type_identity<E>{}))
        {
            if (entry.value == value)
            {
                return entry.word;
            }
        }
        return std::nullopt;
    }

    /// The enumerator of `word`. `O(enumerators)`.
    ///
    /// @tparam E The enum.
    /// @param word The word, as HiGHS holds it.
    /// @return The enumerator whose word it is.
    /// @pre `word` is one of the words of the enum's table.
    template<typename E>
        requires(WordEnum<E>)
    [[nodiscard]] constexpr E value_of_word(const std::string_view word)
    {
        const std::span<const SettingWord<E>> words = setting_words(std::type_identity<E>{});
        for (const SettingWord<E>& entry : words)
        {
            if (entry.word == word)
            {
                return entry.value;
            }
        }
        DCHECK(false) << "called `value_of_word` with the word `" << word << "`, which is none of the " << words.size()
                      << " words of its enum";
        return words.front().value;
    }

    /// Writes `value` into `sink` as its word, or as its number where it is no enumerator: the hook every enum of
    /// words prints through.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @tparam E The enum.
    /// @param sink The sink the text is written into.
    /// @param value The value to print.
    template<typename Sink, typename E>
        requires(StringifySink<Sink> && WordEnum<E>)
    HYLIX_NOINLINE void stringify_word_enum(Sink& sink, const E value)
    {
        const std::optional<std::string_view> word = word_of(value);
        if (word.has_value())
        {
            sink.Append(*word);
            return;
        }
        sink.Append(absl::StrCat(static_cast<std::int64_t>(std::to_underlying(value))));
    }
} // namespace hylix

#endif // HYLIX_SOLVE_SETTING_WORDS_H_AC72F708_F804_4A59_A923_C617E3CADE09
