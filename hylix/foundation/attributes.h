// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The attributes, compiler hints and build conditions of hylix, each defined
/// once.
///
/// Every attribute the library uses that the language has no word for is a
/// macro of this file, and this file is the only one that names a compiler
/// extension or asks the preprocessor how the build was configured. A
/// compiler that lacks a word gets an empty definition, so the library builds
/// with it and is only slower or less checked there.
///
/// Each macro states a fact about the code it stands on. Where the fact is
/// one the compiler acts on (`HYLIX_RESTRICT`, `HYLIX_ASSUME`,
/// `HYLIX_UNREACHABLE`), a false one is undefined behaviour, so each use has
/// a comment beside it that names the invariant that proves it.
///
/// The file uses nothing of the library, and every other file may use it.

#ifndef HYLIX_FOUNDATION_ATTRIBUTES_H_941DF033_FA10_447F_BAF8_2D18E3B4C1CE
#define HYLIX_FOUNDATION_ATTRIBUTES_H_941DF033_FA10_447F_BAF8_2D18E3B4C1CE

#include <utility>

#include "absl/log/check.h"

/// 1 where `DCHECK` checks its condition and 0 where it does not.
///
/// It is always defined, so it is asked with `#if HYLIX_ASSERTIONS_ON` and a
/// misspelling is an error. It follows the condition `DCHECK` itself goes by.
/// It guards what exists only for the checks: a test that a broken
/// precondition ends the program, a function called only inside a `DCHECK`.
/// It never guards a member, a parameter or a signature, so code built with
/// assertions links code built without.
#ifdef NDEBUG
#define HYLIX_ASSERTIONS_ON 0
#else
#define HYLIX_ASSERTIONS_ON 1
#endif

/// What this pointer points to is reached through this pointer alone for as
/// long as the pointer is in use.
///
/// It stands after the `*` of a pointer parameter or of a local pointer:
/// `double* HYLIX_RESTRICT sums`. It is never put on a pointer that comes
/// from a caller of the library, whose spans may overlap.
#if defined(__GNUC__) || defined(__clang__) || defined(_MSC_VER)
#define HYLIX_RESTRICT __restrict
#else
#define HYLIX_RESTRICT
#endif

/// This function is never inlined into a caller. It stands before the
/// declaration, with a comment that says why.
#if defined(__GNUC__) || defined(__clang__)
#define HYLIX_NOINLINE __attribute__((noinline))
#elif defined(_MSC_VER)
#define HYLIX_NOINLINE __declspec(noinline)
#else
#define HYLIX_NOINLINE
#endif

/// This function is inlined into every caller. It stands before the
/// declaration of a function that is `inline` or defined in its class, with a
/// comment that says why.
#if defined(__GNUC__) || defined(__clang__)
#define HYLIX_ALWAYS_INLINE __attribute__((always_inline))
#elif defined(_MSC_VER)
#define HYLIX_ALWAYS_INLINE __forceinline
#else
#define HYLIX_ALWAYS_INLINE
#endif

/// This function is rarely called, as one that builds the message of a
/// failure is. It stands before the declaration.
#if defined(__GNUC__) || defined(__clang__)
#define HYLIX_COLD __attribute__((cold))
#else
#define HYLIX_COLD
#endif

/// This member takes no room of its own where its type is empty: a
/// projection or a comparison with no state, held by a class that also holds
/// data. It stands before the declaration of a data member.
///
/// The language has the word, `[[no_unique_address]]`, but one compiler takes
/// it only under its own name, so the library writes this macro and never the
/// attribute itself.
#if defined(_MSC_VER)
#define HYLIX_NO_UNIQUE_ADDRESS [[msvc::no_unique_address]]
#else
#define HYLIX_NO_UNIQUE_ADDRESS [[no_unique_address]]
#endif

/// What the function returns must not outlive this parameter, or, after the
/// declarator of a member function, the object it is called on.
#if defined(__clang__)
#define HYLIX_LIFETIME_BOUND [[clang::lifetimebound]]
#else
#define HYLIX_LIFETIME_BOUND
#endif

/// This class or function is part of the interface of a shared hylix. It
/// stands before the name of a class, after `class` or `struct`, and before
/// the declaration of a function that is defined in a compiled file.
///
/// A shared hylix hides every symbol that is not marked so, HiGHS's among
/// them. The build defines `HYLIX_SHARED` where the library is a shared one
/// and `HYLIX_BUILDING` where the library itself is being compiled. In a
/// static library the macro is empty.
#if !defined(HYLIX_SHARED)
#define HYLIX_API
#elif defined(_WIN32)
#if defined(HYLIX_BUILDING)
#define HYLIX_API __declspec(dllexport)
#else
#define HYLIX_API __declspec(dllimport)
#endif
#elif defined(__GNUC__) || defined(__clang__)
#define HYLIX_API __attribute__((visibility("default")))
#else
#define HYLIX_API
#endif

/// `condition` holds here: a build with assertions checks it, and a build
/// without them takes it as given.
///
/// @pre `condition` is true and has no side effect.
#if defined(__has_cpp_attribute) && __has_cpp_attribute(assume) >= 202207L
#define HYLIX_ASSUME(condition)                                                                                        \
    do                                                                                                                 \
    {                                                                                                                  \
        DCHECK(condition);                                                                                             \
        [[assume(condition)]];                                                                                         \
    }                                                                                                                  \
    while (false)
#else
#define HYLIX_ASSUME(condition) DCHECK(condition)
#endif

/// The value of `condition`, which is usually true.
#if defined(__GNUC__) || defined(__clang__)
#define HYLIX_PREDICT_TRUE(condition) (__builtin_expect(static_cast<bool>(condition), true))
#else
#define HYLIX_PREDICT_TRUE(condition) (static_cast<bool>(condition))
#endif

/// The value of `condition`, which is usually false.
#if defined(__GNUC__) || defined(__clang__)
#define HYLIX_PREDICT_FALSE(condition) (__builtin_expect(static_cast<bool>(condition), false))
#else
#define HYLIX_PREDICT_FALSE(condition) (static_cast<bool>(condition))
#endif

/// Control never comes here: a build with assertions ends the program where
/// it does, and a build without them takes it as given.
///
/// @pre No run reaches this statement.
#define HYLIX_UNREACHABLE()                                                                                            \
    do                                                                                                                 \
    {                                                                                                                  \
        DCHECK(false) << "reached a statement marked HYLIX_UNREACHABLE";                                               \
        std::unreachable();                                                                                            \
    }                                                                                                                  \
    while (false)

#endif // HYLIX_FOUNDATION_ATTRIBUTES_H_941DF033_FA10_447F_BAF8_2D18E3B4C1CE
