# Copyright 2026 Felix Kahle
# SPDX-License-Identifier: MIT OR Apache-2.0

# `hylix_development`: what the project's own code is compiled with, and no user of the library is: the library's
# compiled files, its tests, its benchmarks and its programs. The warnings as errors, no exceptions and no RTTI, the
# standard library's own checks in a build with assertions, and UndefinedBehaviorSanitizer where `HYLIX_SANITIZE`
# is on. It is linked privately and never installed. No dependency is compiled with it: HiGHS and Abseil keep
# their own flags, and HiGHS is built with exceptions, which it throws and catches inside itself.

add_library(hylix_development INTERFACE)

# The warnings both drivers of Clang and GCC take under these names, beyond each driver's own set of the usual ones.
set(hylix_warnings
    -Wpedantic
    -Wconversion
    -Wsign-conversion
    -Wshadow
    -Wnon-virtual-dtor
    -Wold-style-cast
    -Wcast-align
    -Wimplicit-fallthrough
    -Wundef)

if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    # clang-cl, which builds for Microsoft's ABI against Microsoft's standard library, and takes that compiler's
    # options: `/W4` is Clang's `-Wall -Wextra`, where its `-Wall` would be every warning there is. Microsoft's
    # standard library throws unless `_HAS_EXCEPTIONS` is 0, which is what no exceptions is there.
    target_compile_options(hylix_development INTERFACE /W4 ${hylix_warnings} /WX /EHs-c- /GR-)
    target_compile_definitions(hylix_development INTERFACE _HAS_EXCEPTIONS=0)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(hylix_development INTERFACE -Wall -Wextra ${hylix_warnings} -Werror -fno-exceptions -fno-rtti)
else()
    message(FATAL_ERROR
        "hylix: its own code is built with GCC, Clang or clang-cl; ${CMAKE_CXX_COMPILER_ID} has no flags written here")
endif()

# The standard library checks its own preconditions (an index of a span, of a vector) wherever assertions are on:
# libc++, libstdc++ and Microsoft's, each by its own switch.
target_compile_definitions(hylix_development INTERFACE
    $<$<CONFIG:Debug>:_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_DEBUG>
    $<$<CONFIG:Debug>:_GLIBCXX_ASSERTIONS>
    $<$<CONFIG:Debug>:_MSVC_STL_HARDENING=1>)

# AddressSanitizer is set for the whole build, in the top-level file. This is the part that is hylix's alone.
if(HYLIX_SANITIZE)
    set(hylix_undefined -fsanitize=undefined -fno-sanitize-recover=undefined)
    # GCC 16, with its checks of null pointers on, does not take the comparison of the address of a function
    # template with `nullptr` as a constant expression, which Abseil's hash tables need at compile time: with them
    # on, no `absl::flat_hash_map` compiles, and leaving out fewer than all three does not help. The three are left
    # out for GCC alone. What they check is then checked under Clang only: a member called through a null pointer, a
    # null pointer passed where a parameter is declared never null, and one returned where the result is. A null
    # pointer that is read or written is still reported under GCC, by AddressSanitizer.
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        list(APPEND hylix_undefined -fno-sanitize=null,nonnull-attribute,returns-nonnull-attribute)
    endif()
    target_compile_options(hylix_development INTERFACE ${hylix_undefined})
    target_link_options(hylix_development INTERFACE ${hylix_undefined})
endif()
