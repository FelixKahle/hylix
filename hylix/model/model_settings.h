// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The bodies of `Model::set` and `Model::get`, which reduce a typed setting to the option HiGHS holds under its name
/// and read it back.
///
/// It is a part of `model.h`, which includes it after the class and is the one file that does: each member is declared
/// in the class, with its contract, and defined here. It uses `model.h` and what the class uses.

#ifndef HYLIX_MODEL_MODEL_SETTINGS_H_3B0ADA6A_F39B_4326_9A4B_C4503925F25B
#define HYLIX_MODEL_MODEL_SETTINGS_H_3B0ADA6A_F39B_4326_9A4B_C4503925F25B

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "absl/log/check.h"
#include "absl/strings/str_cat.h"

#include "hylix/model/model.h"
#include "hylix/solve/assignment.h"
#include "hylix/solve/basis.h"
#include "hylix/solve/iis.h"
#include "hylix/solve/ranging.h"
#include "hylix/solve/ray.h"
#include "hylix/solve/setting.h"
#include "hylix/solve/solution.h"

namespace hylix
{
    template<typename T, typename Codec, typename V>
        requires(SettingValue<T> && SettingCodecOf<Codec, T> && SettingArgument<V, T>)
    void Model::set(const Setting<T, Codec>& setting, V&& value)
    {
        const T held(std::forward<V>(value));
        if constexpr (CheckedCodec<Codec, T>)
        {
            DCHECK(Codec::admits(held)) << "called `Model::set` with " << absl::StrCat(held) << " for `"
                                        << setting.name() << "`, " << Codec::refusal();
        }

        set_option(setting.name(), Codec::encode(held));
    }

    template<typename T, typename Codec>
        requires(SettingValue<T> && SettingCodecOf<Codec, T>)
    T Model::get(const Setting<T, Codec>& setting) const
    {
        using Encoded = typename Codec::Encoded;
        if constexpr (std::same_as<Encoded, bool>)
        {
            return Codec::decode(bool_option(setting.name()));
        }
        else if constexpr (std::same_as<Encoded, std::int32_t>)
        {
            return Codec::decode(int_option(setting.name()));
        }
        else if constexpr (std::same_as<Encoded, double>)
        {
            return Codec::decode(double_option(setting.name()));
        }
        else
        {
            return Codec::decode(string_option(setting.name()));
        }
    }
} // namespace hylix

#endif // HYLIX_MODEL_MODEL_SETTINGS_H_3B0ADA6A_F39B_4326_9A4B_C4503925F25B
