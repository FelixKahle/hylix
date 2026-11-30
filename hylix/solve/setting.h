// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// A setting of a model, typed: `Setting<T, Codec>`, the codec that carries its value to HiGHS and back,
/// `SettingCodec<T>`, and the concepts of what a value may be, `SettingValue`, of how it travels, `SettingEncoding`,
/// of a codec of a type, `SettingCodecOf`, and of what `Model::set` takes as a value, `SettingArgument`.
///
/// A `Setting<T>` names one option of HiGHS and the type of its value. Only the library makes one: its constructor
/// is private, and the family structs, `RunSettings` and its kin, are its named friends, each a struct of
/// `static constexpr` settings. No function of the library takes an option's name.
///
/// HiGHS holds an option as one of four kinds: a `bool`, a 32-bit integer, a `double` or a string. A codec says
/// which kind a type of the library travels as, its `Encoded` type, and converts both ways: a number as itself, a
/// duration as its seconds, a `Limit` as its value or as the number HiGHS reads as no limit, a file as its path or
/// the empty name, a count of threads as itself or HiGHS's own choice as 0, an enum as its word or its code of HiGHS,
/// a set of flags as its bits. The codec of a type is a
/// specialisation of `SettingCodec`, here, and `SettingValue<T>` is the concept that one exists. A setting travels by
/// the codec of its type unless it names another: where HiGHS writes one value two ways in two options (no limit as
/// `-inf`, or as `-1`; a choice as a word, or as a code), the setting of the other way names a codec of
/// `setting_codecs.h`.
///
/// The file uses `thread_count.h`, `limit.h`, `flags.h`, `setting_codes.h`, `setting_words.h`, `number.h`,
/// `printing.h` and `attributes.h` of the library, and Abseil's checks and printing. The families of settings and the
/// model use it.

#ifndef HYLIX_SOLVE_SETTING_H_6767E996_0683_467D_B854_8735B00980A9
#define HYLIX_SOLVE_SETTING_H_6767E996_0683_467D_B854_8735B00980A9

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <limits>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include "absl/log/check.h"
#include "absl/strings/str_cat.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/printing.h"
#include "hylix/solve/flags.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/setting_codes.h"
#include "hylix/solve/setting_words.h"
#include "hylix/solve/thread_count.h"

namespace hylix
{
    struct RunSettings;
    struct LogSettings;
    struct MipSettings;
    struct ToleranceSettings;
    struct ModelLimitSettings;
    struct SimplexSettings;
    struct BarrierSettings;
    struct FirstOrderSettings;
    struct PresolveSettings;
    struct IisSettings;

    /// One of the four kinds HiGHS holds an option as: `bool`, `std::int32_t`, `double` or `std::string`.
    ///
    /// @tparam E The type the value travels as.
    template<typename E>
    concept SettingEncoding = std::same_as<E, bool> || std::same_as<E, std::int32_t> || std::same_as<E, double> ||
        std::same_as<E, std::string>;

    /// How a value of type `T` travels to HiGHS and back: a specialisation has a type `Encoded`, one of the four
    /// kinds, and two static functions, `encode(value)` and `decode(encoded)`. The template itself is not defined, so
    /// a type with no specialisation is no `SettingValue`.
    ///
    /// @tparam T The type of the value.
    template<typename T>
        requires(std::copyable<T>)
    struct SettingCodec;

    /// A codec of values of type `T`: a type `Encoded`, one of HiGHS's four kinds, and two static functions,
    /// `encode(value)` and `decode(encoded)`, that convert between `T` and it.
    ///
    /// @tparam C The codec.
    /// @tparam T The type of the value.
    template<typename C, typename T>
    concept SettingCodecOf = requires { typename C::Encoded; } && SettingEncoding<typename C::Encoded> &&
        requires(const T& value, const typename C::Encoded& encoded) {
            { C::encode(value) } -> std::same_as<typename C::Encoded>;
            { C::decode(encoded) } -> std::same_as<T>;
        };

    /// A codec whose type admits values its option does not: the codec states which it admits, by `admits(value)`,
    /// and says in `refusal()` what one it does not breaks, for the message of a failed check. `Model::set` and the
    /// codec's `encode` both read it, so that the range is written once.
    ///
    /// @tparam C The codec.
    /// @tparam T The type of the value.
    template<typename C, typename T>
    concept CheckedCodec = SettingCodecOf<C, T> && requires(const T& value) {
        { C::admits(value) } -> std::same_as<bool>;
        { C::refusal() } -> std::same_as<std::string>;
    };

    /// A type a setting's value may have: one with a `SettingCodec` that travels as one of HiGHS's four kinds.
    ///
    /// @tparam T The type of the value.
    template<typename T>
    concept SettingValue = SettingCodecOf<SettingCodec<T>, T>;

    /// A switch travels as a `bool`.
    template<>
    struct SettingCodec<bool>
    {
        /// The kind it travels as.
        using Encoded = bool;

        /// The value as HiGHS holds it.
        ///
        /// @param value The value.
        /// @return The same.
        [[nodiscard]] static constexpr bool encode(const bool value)
        {
            return value;
        }

        /// The value HiGHS holds.
        ///
        /// @param encoded The value as HiGHS holds it.
        /// @return The same.
        [[nodiscard]] static constexpr bool decode(const bool encoded)
        {
            return encoded;
        }
    };

    /// A count travels as HiGHS's 32-bit integer.
    template<>
    struct SettingCodec<std::int32_t>
    {
        /// The kind it travels as.
        using Encoded = std::int32_t;

        /// The value as HiGHS holds it.
        ///
        /// @param value The value.
        /// @return The same.
        [[nodiscard]] static constexpr std::int32_t encode(const std::int32_t value)
        {
            return value;
        }

        /// The value HiGHS holds.
        ///
        /// @param encoded The value as HiGHS holds it.
        /// @return The same.
        [[nodiscard]] static constexpr std::int32_t decode(const std::int32_t encoded)
        {
            return encoded;
        }
    };

    /// A number travels as a `double`.
    template<>
    struct SettingCodec<double>
    {
        /// The kind it travels as.
        using Encoded = double;

        /// The value as HiGHS holds it.
        ///
        /// @param value The value.
        /// @return The same.
        [[nodiscard]] static constexpr double encode(const double value)
        {
            return value;
        }

        /// The value HiGHS holds.
        ///
        /// @param encoded The value as HiGHS holds it.
        /// @return The same.
        [[nodiscard]] static constexpr double decode(const double encoded)
        {
            return encoded;
        }
    };

    /// A duration travels as its seconds, a `double`.
    template<>
    struct SettingCodec<Seconds>
    {
        /// The kind it travels as.
        using Encoded = double;

        /// The value as HiGHS holds it.
        ///
        /// @param value The duration.
        /// @return Its seconds.
        [[nodiscard]] static constexpr double encode(const Seconds value)
        {
            return value.count();
        }

        /// The value HiGHS holds.
        ///
        /// @param encoded The seconds.
        /// @return The duration.
        [[nodiscard]] static constexpr Seconds decode(const double encoded)
        {
            return Seconds{encoded};
        }
    };

    /// A limit travels as its value, and no limit as what HiGHS reads as none: the infinity of a duration or a
    /// number, the largest 32-bit integer of a count.
    ///
    /// @tparam T The type of the limit's value.
    template<typename T>
        requires(LimitValue<T>)
    struct SettingCodec<Limit<T>>
    {
        /// The kind it travels as: that of its value.
        using Encoded = typename SettingCodec<T>::Encoded;

        /// The value HiGHS reads as no limit.
        static constexpr Encoded kNone = []
        {
            if constexpr (std::same_as<T, std::int32_t>)
            {
                return std::numeric_limits<std::int32_t>::max();
            }
            else
            {
                return kInfinity;
            }
        }();

        /// The limit as HiGHS holds it.
        ///
        /// @param limit The limit.
        /// @return Its value, or `kNone`.
        [[nodiscard]] static constexpr Encoded encode(const Limit<T>& limit)
        {
            const std::optional<T> value = limit.value();
            return value.has_value() ? SettingCodec<T>::encode(*value) : kNone;
        }

        /// The limit HiGHS holds.
        ///
        /// @param encoded The value as HiGHS holds it.
        /// @return No limit for `kNone`, and otherwise the limit at the value.
        /// @pre `encoded` is `kNone` or the value of a limit: a number is finite.
        [[nodiscard]] static Limit<T> decode(const Encoded encoded)
        {
            if (encoded == kNone)
            {
                return Limit<T>::none();
            }
            return Limit<T>::at(SettingCodec<T>::decode(encoded));
        }
    };

    /// A file travels as its path, and no file as the empty name, as HiGHS knows it.
    template<>
    struct SettingCodec<std::optional<std::filesystem::path>>
    {
        /// The kind it travels as.
        using Encoded = std::string;

        /// The file as HiGHS holds it.
        ///
        /// @param file The path of the file; absent for none.
        /// @return The path as text, or the empty name.
        [[nodiscard]] static std::string encode(const std::optional<std::filesystem::path>& file)
        {
            return file.has_value() ? file->string() : std::string();
        }

        /// The file HiGHS holds.
        ///
        /// @param encoded The path as text, or the empty name.
        /// @return The path; absent for the empty name.
        [[nodiscard]] static std::optional<std::filesystem::path> decode(const std::string& encoded)
        {
            if (encoded.empty())
            {
                return std::nullopt;
            }
            return std::filesystem::path(encoded);
        }
    };

    /// A count of threads travels as itself, and HiGHS's own choice, no count, as 0, as HiGHS knows it.
    template<>
    struct SettingCodec<std::optional<ThreadCount>>
    {
        /// The kind it travels as.
        using Encoded = std::int32_t;

        /// The count as HiGHS holds it.
        ///
        /// @param threads The count; absent for HiGHS's own choice.
        /// @return The count, or 0.
        [[nodiscard]] static constexpr std::int32_t encode(const std::optional<ThreadCount>& threads)
        {
            // Exact: a count is at most `ThreadCount::kMost`, the largest `int`, which a `std::int32_t` holds.
            return threads.has_value() ? static_cast<std::int32_t>(threads->count()) : 0;
        }

        /// The count HiGHS holds.
        ///
        /// @param encoded The count, or 0.
        /// @return The count; absent for 0.
        /// @pre `encoded >= 0`.
        [[nodiscard]] static std::optional<ThreadCount> decode(const std::int32_t encoded)
        {
            DCHECK(encoded >= 0) << "called `SettingCodec::decode` with " << encoded << " threads, which is below 0";

            if (encoded == 0)
            {
                return std::nullopt;
            }
            // Exact: positive, by the branch above.
            return ThreadCount::of(static_cast<std::size_t>(encoded));
        }
    };

    /// An enum HiGHS knows by strings travels as its word, from its table.
    ///
    /// @tparam E The enum.
    template<typename E>
        requires(std::copyable<E> && WordEnum<E>)
    struct SettingCodec<E>
    {
        /// The kind it travels as.
        using Encoded = std::string;

        /// Whether `value` is an enumerator, the values the option takes.
        ///
        /// @param value The value.
        /// @return `true` where the enum's table has it.
        [[nodiscard]] static constexpr bool admits(const E value)
        {
            return word_of(value).has_value();
        }

        /// What a value `admits` refuses breaks, for the message of a failed check.
        ///
        /// @return The text.
        [[nodiscard]] HYLIX_COLD static std::string refusal()
        {
            return "which is no enumerator of its enum";
        }

        /// The enumerator as HiGHS holds it.
        ///
        /// @param value The enumerator.
        /// @return Its word.
        /// @pre `value` is an enumerator.
        [[nodiscard]] static std::string encode(const E value)
        {
            DCHECK(admits(value)) << "called `SettingCodec::encode` with " << std::to_underlying(value) << ", "
                                  << refusal();

            return std::string(word_of(value).value_or(std::string_view()));
        }

        /// The enumerator HiGHS holds.
        ///
        /// @param encoded A word of the enum's table.
        /// @return Its enumerator.
        /// @pre `encoded` is one of the words of the enum's table.
        [[nodiscard]] static E decode(const std::string& encoded)
        {
            return value_of_word<E>(encoded);
        }
    };

    /// An enum HiGHS knows by integer codes travels as its code, the enumerator's value.
    ///
    /// @tparam E The enum.
    template<typename E>
        requires(std::copyable<E> && CodeEnum<E>)
    struct SettingCodec<E>
    {
        /// The kind it travels as.
        using Encoded = std::int32_t;

        /// Whether `value` is an enumerator, the values the option takes.
        ///
        /// @param value The value.
        /// @return `true` where the enum's table has it.
        [[nodiscard]] static constexpr bool admits(const E value)
        {
            return is_code_of<E>(std::to_underlying(value));
        }

        /// What a value `admits` refuses breaks, for the message of a failed check.
        ///
        /// @return The text.
        [[nodiscard]] HYLIX_COLD static std::string refusal()
        {
            return "which is no enumerator of its enum";
        }

        /// The enumerator as HiGHS holds it.
        ///
        /// @param value The enumerator.
        /// @return Its code.
        /// @pre `value` is an enumerator.
        [[nodiscard]] static std::int32_t encode(const E value)
        {
            DCHECK(admits(value)) << "called `SettingCodec::encode` with " << std::to_underlying(value) << ", "
                                  << refusal();

            return std::to_underlying(value);
        }

        /// The enumerator HiGHS holds.
        ///
        /// @param encoded A code of the enum's table.
        /// @return Its enumerator.
        /// @pre `encoded` is the code of an enumerator of the enum.
        [[nodiscard]] static E decode(const std::int32_t encoded)
        {
            DCHECK(is_code_of<E>(encoded)) << "called `SettingCodec::decode` with " << encoded
                                           << ", which is the code of no enumerator of its enum";

            return static_cast<E>(encoded);
        }
    };

    /// A set of flags travels as its bits, an integer.
    ///
    /// @tparam E The enum of bits.
    template<typename E>
        requires(BitEnum<E>)
    struct SettingCodec<Flags<E>>
    {
        /// The kind it travels as.
        using Encoded = std::int32_t;

        /// Whether `flags` has no bit but those of enumerators, the values the option takes.
        ///
        /// @param flags The set.
        /// @return `true` where every bit is an enumerator's.
        [[nodiscard]] static constexpr bool admits(const Flags<E> flags)
        {
            return (flags.bits_ & ~static_cast<std::uint32_t>(every_bit_of<E>())) == 0;
        }

        /// What a set `admits` refuses breaks, for the message of a failed check.
        ///
        /// @return The text.
        [[nodiscard]] HYLIX_COLD static std::string refusal()
        {
            return "which sets a bit of no enumerator of its enum";
        }

        /// The set as HiGHS holds it.
        ///
        /// @param flags The set.
        /// @return Its bits.
        /// @pre `flags` has no bit but those of enumerators.
        [[nodiscard]] static std::int32_t encode(const Flags<E> flags)
        {
            DCHECK(admits(flags)) << "called `SettingCodec::encode` with " << flags.bits_ << ", " << refusal();

            // Each bit is that of an enumerator, a positive 32-bit integer, so their union converts back exactly.
            return static_cast<std::int32_t>(flags.bits_);
        }

        /// The set HiGHS holds.
        ///
        /// @param encoded The bits.
        /// @return The set of the enumerators whose bits are set.
        /// @pre `encoded` sets no bit but those of enumerators of the enum.
        [[nodiscard]] static Flags<E> decode(const std::int32_t encoded)
        {
            DCHECK((encoded & ~every_bit_of<E>()) == 0) << "called `SettingCodec::decode` with " << encoded
                                                        << ", which sets a bit of no enumerator of its enum";

            // The bits are those of enumerators, so none is the sign bit and the value converts exactly.
            return Flags<E>(static_cast<std::uint32_t>(encoded));
        }
    };

    /// What `Model::set` takes as the value of a setting of type `T`. Where `T` is a number, an enum or a `bool`,
    /// only a `T` itself, so that a text sets no switch, `1` sets no switch either, and `2.5` no count. Where `T` is a
    /// class, as a `Limit` or a file, a `T` or what converts to one, as a path or a text converts to a file.
    ///
    /// @tparam V The type of the value given.
    /// @tparam T The type of the setting's value.
    template<typename V, typename T>
    concept SettingArgument = SettingValue<T> &&
        (std::same_as<std::remove_cvref_t<V>, T> || (std::is_class_v<T> && std::convertible_to<V, T>));

    /// What a braced list given to `Model::set` is taken as, where nothing else names the type of the value: the
    /// setting's type where it is a class, as a `Flags` or a `Limit`, so that `{IisStrategy::kFromLp}` is a set;
    /// and, where it is a number, an enum or a `bool`, a type no `SettingArgument` admits, so that `{1}` sets no
    /// switch and `{}` no value at all.
    ///
    /// @tparam T The type of the setting's value.
    template<typename T>
        requires(SettingValue<T>)
    using SettingListValue = std::conditional_t<std::is_class_v<T>, T, std::nullptr_t>;

    /// A setting of a model: one option of HiGHS, the type of its value, and the codec the value travels by.
    ///
    /// Only the library makes one: the families of settings are its friends, each a struct of `static constexpr`
    /// settings, as `RunSettings::kTimeLimit`. A model sets and reads it with `Model::set` and `Model::get`, which
    /// accept only a value of its type. Its name, the one HiGHS knows the option by, can be read and printed, which
    /// opens nothing: no function of the library takes a name. Copyable, two words. It prints as its name,
    /// `time_limit`, through `AbslStringify`, `std::formatter` and `operator<<`.
    ///
    /// @tparam T The type of the value.
    /// @tparam Codec The codec the value travels by: the codec of `T`, unless the option writes the value another way.
    /// @invariant The name is an option of HiGHS whose kind is the one `Codec` travels as.
    template<typename T, typename Codec = SettingCodec<T>>
        requires(SettingValue<T> && SettingCodecOf<Codec, T>)
    class Setting
    {
    public:
        /// The name HiGHS knows the option by, for the reader who knows HiGHS.
        ///
        /// @return The name, viewing a literal of static storage.
        [[nodiscard]] constexpr std::string_view name() const
        {
            return name_;
        }

        /// Prints the setting as its name: `time_limit`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param setting The setting to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const Setting& setting)
        {
            sink.Append(setting.name_);
        }

        /// Writes the text `AbslStringify` writes, the name, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param setting The setting to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const Setting& setting)
        {
            return stream << absl::StrCat(setting);
        }

    private:
        friend struct RunSettings;
        friend struct LogSettings;
        friend struct MipSettings;
        friend struct ToleranceSettings;
        friend struct ModelLimitSettings;
        friend struct SimplexSettings;
        friend struct BarrierSettings;
        friend struct FirstOrderSettings;
        friend struct PresolveSettings;
        friend struct IisSettings;

        /// The setting of the option `name`.
        ///
        /// @param name The name of the option in HiGHS, a literal.
        constexpr explicit Setting(const std::string_view name)
            : name_(name)
        {
        }

        /// The name of the option in HiGHS, viewing a literal.
        std::string_view name_;
    };
} // namespace hylix

/// `std::format` prints a setting as `AbslStringify` does, and takes the specification of a string.
///
/// @tparam T The type of the setting's value.
/// @tparam Codec The codec the value travels by.
template<typename T, typename Codec>
    requires(hylix::SettingValue<T> && hylix::SettingCodecOf<Codec, T>)
struct std::formatter<hylix::Setting<T, Codec>>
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

    /// Writes the name of the setting into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param setting The setting to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::Setting<T, Codec>& setting,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(setting), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

#endif // HYLIX_SOLVE_SETTING_H_6767E996_0683_467D_B854_8735B00980A9
