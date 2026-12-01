// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The handle of an element of a model, exactly: the concept `ElementHandle`, what a value a model gives per element
/// is of.
///
/// The file uses `variable.h` and `typed_index.h` of the library. `ray.h`, `ranging.h` and `iis.h` use it.

#ifndef HYLIX_SOLVE_ELEMENT_HANDLE_H_EA58ED0F_31D8_4411_A48B_6AAEFEDAACCF
#define HYLIX_SOLVE_ELEMENT_HANDLE_H_EA58ED0F_31D8_4411_A48B_6AAEFEDAACCF

#include <concepts>

#include "hylix/expression/variable.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    /// The handle of an element of a model, exactly: a `Variable` or a `ConstraintId`. What a model gives a value per
    /// element of, a ray, a ranging or a subsystem, is of one of the two; a `BinaryVariable` is no such handle, as
    /// such a value is of a variable whatever its kind.
    ///
    /// @tparam H The type of the handle.
    template<typename H>
    concept ElementHandle = std::same_as<H, Variable> || std::same_as<H, ConstraintId>;
} // namespace hylix

#endif // HYLIX_SOLVE_ELEMENT_HANDLE_H_EA58ED0F_31D8_4411_A48B_6AAEFEDAACCF
