// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The codecs a setting names where its option writes a value another way than the codec of the value's type, or
/// takes fewer values than its record: `LimitNoneAsNegativeInfinity`, `LimitNoneAsMinusOne`, `CountWithin`,
/// `OnOffChooseAsCode` and `SwitchAsCode`.
///
/// One value may be written two ways by two options of HiGHS. No limit is `+inf` or the largest integer in most
/// options, which is how `SettingCodec<Limit<T>>` writes it; but `objective_target` writes it as `-inf`, and
/// `presolve_reduction_limit` as `-1`. A choice of off, choose or on is a word in `presolve` and a code, `-1`, `0` or
/// `1`, in `simplex_dualize_strategy`. A switch is a `bool` in most options and a code in
/// `pdlp_cupdlpc_restart_method`. The value keeps its one type, `Limit<T>`, `OnOffChoose` or `bool`; the setting of
/// such an option names the codec of this file that writes it as HiGHS reads it.
///
/// Where HiGHS's own code excludes values its record admits, the codec states the narrower range, by `admits` and
/// `refusal` (`CheckedCodec`): `Model::set` and the codec's `encode` both check it. A count in `CountWithin`, a limit
/// in `LimitNoneAsMinusOne`, has its range in its type.
///
/// The file uses `limit.h`, `on_off_choose.h`, `setting_words.h`, `number.h` and `attributes.h` of the library, and
/// Abseil's checks and printing.
/// The families of settings use it.

#ifndef HYLIX_SOLVE_SETTING_CODECS_H_44D47519_1F95_4DA3_8763_310C69D4664B
#define HYLIX_SOLVE_SETTING_CODECS_H_44D47519_1F95_4DA3_8763_310C69D4664B

#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <utility>

#include "absl/log/check.h"
#include "absl/strings/str_cat.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/number.h"
#include "hylix/solve/limit.h"
#include "hylix/solve/on_off_choose.h"
#include "hylix/solve/setting_words.h"

namespace hylix
{
    /// A limit on a number that HiGHS marks as none by the negative infinity, as `objective_target` does: a limit
    /// travels as its value, no limit as `-inf`.
    struct LimitNoneAsNegativeInfinity
    {
        /// The kind it travels as.
        using Encoded = double;

        /// The value HiGHS reads as no limit.
        static constexpr double kNone = -kInfinity;

        /// The limit as HiGHS holds it.
        ///
        /// @param limit The limit.
        /// @return Its value, or `kNone`.
        [[nodiscard]] static constexpr double encode(const Limit<double>& limit)
        {
            const std::optional<double> value = limit.value();
            return value.has_value() ? *value : kNone;
        }

        /// The limit HiGHS holds.
        ///
        /// @param encoded The value as HiGHS holds it.
        /// @return No limit for `kNone`, and otherwise the limit at the value.
        /// @pre `encoded` is `kNone` or finite.
        [[nodiscard]] static Limit<double> decode(const double encoded)
        {
            if (encoded == kNone)
            {
                return Limit<double>::none();
            }
            return Limit<double>::at(encoded);
        }
    };

    /// A limit on a count that HiGHS marks as none by `-1`, as `presolve_reduction_limit` does: a limit travels as its
    /// value, no limit as `-1`. A limit at a value lies within `[kLeast, kGreatest]`, the range its setting's doc
    /// gives.
    ///
    /// @tparam kLeast The least count a limit of the option may be: 0, or more where HiGHS's code asks more than its
    ///     record states.
    /// @tparam kGreatest The greatest count a limit of the option may be: below the largest `std::int32_t`, which no
    ///     `Limit` is at, and less where HiGHS's code adds to it.
    template<std::int32_t kLeast, std::int32_t kGreatest>
        requires(kLeast >= 0 && kLeast <= kGreatest && kGreatest < std::numeric_limits<std::int32_t>::max())
    struct LimitNoneAsMinusOne
    {
        /// The kind it travels as.
        using Encoded = std::int32_t;

        /// The value HiGHS reads as no limit.
        static constexpr std::int32_t kNone = -1;

        /// Whether `limit` is no limit, or one at a count within `[kLeast, kGreatest]`.
        ///
        /// @param limit The limit.
        /// @return `true` where the option takes it.
        [[nodiscard]] static constexpr bool admits(const Limit<std::int32_t>& limit)
        {
            const std::optional<std::int32_t> value = limit.value();
            return !value.has_value() || (kLeast <= *value && *value <= kGreatest);
        }

        /// What a limit `admits` refuses breaks, for the message of a failed check.
        ///
        /// @return The text, naming the range.
        [[nodiscard]] HYLIX_COLD static std::string refusal()
        {
            return absl::StrCat("outside its range [", kLeast, ", ", kGreatest, "]");
        }

        /// The limit as HiGHS holds it.
        ///
        /// @param limit The limit.
        /// @return Its value, or `kNone`.
        /// @pre `admits(limit)`: a limit at a value is within `[kLeast, kGreatest]`.
        [[nodiscard]] static std::int32_t encode(const Limit<std::int32_t>& limit)
        {
            const std::optional<std::int32_t> value = limit.value();
            DCHECK(admits(limit)) << "called `LimitNoneAsMinusOne::encode` with a limit at " << value.value_or(kNone)
                                  << ", " << refusal();

            return value.has_value() ? *value : kNone;
        }

        /// The limit HiGHS holds.
        ///
        /// @param encoded The value as HiGHS holds it.
        /// @return No limit for `kNone`, and otherwise the limit at the value.
        /// @pre `encoded` is `kNone` or a count below the largest `std::int32_t`.
        [[nodiscard]] static Limit<std::int32_t> decode(const std::int32_t encoded)
        {
            if (encoded == kNone)
            {
                return Limit<std::int32_t>::none();
            }
            return Limit<std::int32_t>::at(encoded);
        }
    };

    /// A count whose option takes, by HiGHS's code, a narrower range than its record, `[kLeast, kGreatest]`: it
    /// travels as itself.
    ///
    /// @tparam kLeast The least count the option takes.
    /// @tparam kGreatest The greatest count the option takes.
    template<std::int32_t kLeast, std::int32_t kGreatest>
        requires(kLeast <= kGreatest)
    struct CountWithin
    {
        /// The kind it travels as.
        using Encoded = std::int32_t;

        /// Whether `value` lies within `[kLeast, kGreatest]`.
        ///
        /// @param value The count.
        /// @return `true` where the option takes it.
        [[nodiscard]] static constexpr bool admits(const std::int32_t value)
        {
            return kLeast <= value && value <= kGreatest;
        }

        /// What a count `admits` refuses breaks, for the message of a failed check.
        ///
        /// @return The text, naming the range.
        [[nodiscard]] HYLIX_COLD static std::string refusal()
        {
            return absl::StrCat("outside its range [", kLeast, ", ", kGreatest, "]");
        }

        /// The count as HiGHS holds it.
        ///
        /// @param value The count.
        /// @return The same.
        /// @pre `admits(value)`.
        [[nodiscard]] static std::int32_t encode(const std::int32_t value)
        {
            DCHECK(admits(value)) << "called `CountWithin::encode` with " << value << ", " << refusal();

            return value;
        }

        /// The count HiGHS holds.
        ///
        /// @param encoded The count.
        /// @return The same.
        [[nodiscard]] static std::int32_t decode(const std::int32_t encoded)
        {
            return encoded;
        }
    };

    /// A choice of off, choose or on that HiGHS reads as a code, as `simplex_dualize_strategy` does: `-1`, `0` or
    /// `1`, HiGHS's `kHighsOptionOff`, `kHighsOptionChoose` and `kHighsOptionOn`.
    struct OnOffChooseAsCode
    {
        /// The kind it travels as.
        using Encoded = std::int32_t;

        /// Whether `choice` is an enumerator, the values the option takes.
        ///
        /// @param choice The value.
        /// @return `true` where it is off, choose or on.
        [[nodiscard]] static constexpr bool admits(const OnOffChoose choice)
        {
            return word_of(choice).has_value();
        }

        /// What a value `admits` refuses breaks, for the message of a failed check.
        ///
        /// @return The text.
        [[nodiscard]] HYLIX_COLD static std::string refusal()
        {
            return "which is no enumerator of its enum";
        }

        /// The choice as HiGHS holds it.
        ///
        /// @param choice The choice.
        /// @return Its code: `-1` for off, `0` for choose, `1` for on.
        /// @pre `choice` is an enumerator.
        [[nodiscard]] static constexpr std::int32_t encode(const OnOffChoose choice)
        {
            DCHECK(admits(choice)) << "called `OnOffChooseAsCode::encode` with " << std::to_underlying(choice) << ", "
                                   << refusal();

            switch (choice)
            {
            case OnOffChoose::kOff:
                return -1;
            case OnOffChoose::kChoose:
                return 0;
            case OnOffChoose::kOn:
                return 1;
            }
            // A value of no enumerator, which the check above refuses, travels as 2, the code of no choice, which
            // HiGHS refuses.
            return 2;
        }

        /// The choice HiGHS holds.
        ///
        /// @param encoded The code.
        /// @return Its choice.
        /// @pre `encoded` is `-1`, `0` or `1`.
        [[nodiscard]] static OnOffChoose decode(const std::int32_t encoded)
        {
            DCHECK(encoded >= -1 && encoded <= 1)
                << "called `OnOffChooseAsCode::decode` with " << encoded << ", which is none of -1, 0 and 1";

            if (encoded < 0)
            {
                return OnOffChoose::kOff;
            }
            return encoded == 0 ? OnOffChoose::kChoose : OnOffChoose::kOn;
        }
    };

    /// A switch that HiGHS reads as a code, as `pdlp_cupdlpc_restart_method` does: off is `0`, on is `1`, and every
    /// other code HiGHS takes acts as on.
    struct SwitchAsCode
    {
        /// The kind it travels as.
        using Encoded = std::int32_t;

        /// The switch as HiGHS holds it.
        ///
        /// @param value The switch.
        /// @return `1` for on, `0` for off.
        [[nodiscard]] static constexpr std::int32_t encode(const bool value)
        {
            return value ? 1 : 0;
        }

        /// The switch HiGHS holds.
        ///
        /// @param encoded The code.
        /// @return `false` for `0`, and `true` for every code above it.
        /// @pre `encoded` is 0 or above.
        [[nodiscard]] static bool decode(const std::int32_t encoded)
        {
            DCHECK(encoded >= 0) << "called `SwitchAsCode::decode` with " << encoded << ", which is below 0";

            return encoded != 0;
        }
    };
} // namespace hylix

#endif // HYLIX_SOLVE_SETTING_CODECS_H_44D47519_1F95_4DA3_8763_310C69D4664B
