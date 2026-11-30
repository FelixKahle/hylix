// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The global `operator new` and `operator delete`, replaced by forms that count every request on the thread that
/// makes it and forward it to the C library, for the tests that claim a call allocates nothing.
///
/// A count of the whole process would make that claim about every thread at once: a thread of the test harness lands
/// in the window whenever scheduling puts it there. So each request is counted on the thread that made it, and a test
/// reads its own thread's count with `allocations_on_this_thread()` before and after the work it measures.
///
/// What is counted is every request to allocate, whether or not the system serves it: one block of the size asked
/// for, before the request is forwarded. Freeing counts nothing. Each form forwards to `std::malloc`, and every
/// `operator delete` to `std::free`. Where an alignment is asked for, the block is taken with room to reach it, and
/// the address `std::malloc` answered is kept just in front of the aligned part, where the aligned `operator delete`
/// reads it back: the C libraries differ in aligned allocation, Microsoft's has no `std::aligned_alloc`. A refused
/// request answers null in the forms that take `std::nothrow` and ends the program in the others, since nothing is
/// thrown.
///
/// The counts live in a thread-local record that is constant-initialised and has no destructor, so counting never
/// allocates through `operator new` and never re-enters it.
///
/// The replacements are definitions of the program, which the standard allows once: **include this header in exactly
/// one source file of a test binary**, and in no header. A compiler may leave out an allocation whose block nothing
/// reads; `escape` keeps a block a test counts.
///
/// The file uses `attributes.h` of the library, and Abseil's checks and printing. The tests that claim a call
/// allocates nothing use it.

#ifndef HYLIX_TESTING_COUNTING_NEW_H_1BDC8DF6_ED73_42D5_BF22_5024909FD6E5
#define HYLIX_TESTING_COUNTING_NEW_H_1BDC8DF6_ED73_42D5_BF22_5024909FD6E5

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <ostream>

#include "absl/log/check.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"

namespace hylix::testing
{
    /// Heap blocks asked for and the bytes they asked for. Plain data; it prints as `3 blocks of 96 bytes`, and the
    /// default value is nothing allocated.
    struct Allocations
    {
        /// The blocks: one per request to allocate, served or not.
        std::uint64_t blocks = 0;
        /// The bytes those blocks asked for.
        std::uint64_t bytes = 0;

        /// Two counts are equal where they hold the same blocks and bytes.
        [[nodiscard]] friend constexpr bool operator==(const Allocations&, const Allocations&) = default;

        /// What was allocated between the reading `earlier` and the reading `later`, both of one counter.
        ///
        /// @param later The later reading.
        /// @param earlier The earlier reading.
        /// @return The blocks and bytes counted after `earlier` up to `later`.
        /// @pre `earlier.blocks <= later.blocks`.
        /// @pre `earlier.bytes <= later.bytes`.
        [[nodiscard]] friend constexpr Allocations operator-(const Allocations& later, const Allocations& earlier)
        {
            DCHECK(earlier.blocks <= later.blocks)
                << "called `Allocations::operator-` with an earlier reading of " << absl::StrCat(earlier)
                << ", more than the later reading of " << absl::StrCat(later);
            DCHECK(earlier.bytes <= later.bytes)
                << "called `Allocations::operator-` with an earlier reading of " << absl::StrCat(earlier)
                << ", more than the later reading of " << absl::StrCat(later);

            return Allocations{
                .blocks = later.blocks - earlier.blocks,
                .bytes = later.bytes - earlier.bytes,
            };
        }

        /// Prints the count as `3 blocks of 96 bytes`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param allocations The count to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const Allocations& allocations)
        {
            absl::Format(&sink, "%v blocks of %v bytes", allocations.blocks, allocations.bytes);
        }

        /// Writes the text `AbslStringify` writes into `stream`, which is how GoogleTest prints a count.
        ///
        /// @param stream The stream the text is written into.
        /// @param allocations The count to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const Allocations& allocations)
        {
            return stream << absl::StrCat(allocations);
        }
    };

    /// The count of the calling thread, which every replaced `operator new` adds to.
    ///
    /// @return The thread's own record, constant-initialised and without a destructor.
    [[nodiscard]] inline Allocations& count_of_this_thread()
    {
        thread_local constinit Allocations count;
        return count;
    }

    /// What the calling thread has asked of the global `operator new` so far. Only the thread's own requests move
    /// it.
    ///
    /// @return The blocks and bytes the thread asked for since it started.
    [[nodiscard]] inline Allocations allocations_on_this_thread()
    {
        return count_of_this_thread();
    }

    /// Makes `pointer` visible beyond what the compiler can see, so that the block it points into is not left out as
    /// one nothing reads.
    ///
    /// @param pointer A pointer into the block to keep.
    inline void escape(const void* const pointer)
    {
        // A write to a volatile object is behaviour the program must show, so the pointer is taken as read.
        [[maybe_unused]] static const void* volatile escaped = nullptr;
        escaped = pointer;
    }

    /// Counts one block of `size` bytes on the calling thread, a request about to be forwarded.
    ///
    /// @param size The bytes the request asks for.
    inline void count_request(const std::size_t size)
    {
        Allocations& count = count_of_this_thread();

        // Unsigned arithmetic wraps rather than overflows: a count that passes 2^64 is no concern of a test.
        count.blocks += 1;
        count.bytes += size;
    }

    /// Counts a request of `size` bytes and forwards it to `std::malloc`.
    ///
    /// @param size The bytes asked for.
    /// @return The block, or null where the system refuses it.
    [[nodiscard]] inline void* counted_allocate(const std::size_t size)
    {
        count_request(size);

        // `operator new` answers a block of its own even for 0 bytes, where `std::malloc` may answer null.
        return std::malloc(std::max<std::size_t>(size, 1));
    }

    /// Counts a request of `size` bytes at `alignment` and serves it from `std::malloc`: a block with room to reach
    /// the alignment, of which the aligned part is answered, with the address `std::malloc` answered kept just in
    /// front of it for `release_aligned_block`.
    ///
    /// @param size The bytes asked for.
    /// @param alignment The alignment of the block, a power of 2.
    /// @return The block, or null where the system refuses it.
    [[nodiscard]] inline void* counted_allocate_aligned(const std::size_t size, const std::align_val_t alignment)
    {
        count_request(size);

        // The block holds the kept address, then at most `aligned_to - 1` bytes skipped to reach the alignment, then
        // `size` bytes.
        const std::size_t aligned_to = static_cast<std::size_t>(alignment);
        const std::size_t room = sizeof(std::byte*) + aligned_to - 1;
        if (size > std::numeric_limits<std::size_t>::max() - room)
        {
            return nullptr;
        }
        const std::size_t total = size + room;
        std::byte* const served = static_cast<std::byte*>(std::malloc(total));
        if (served == nullptr)
        {
            return nullptr;
        }

        void* aligned = served + sizeof(std::byte*);
        std::size_t space = total - sizeof(std::byte*);
        const bool reached = std::align(aligned_to, size, aligned, space) != nullptr;
        DCHECK(reached) << "a block of " << total << " bytes should reach an alignment of " << aligned_to
                        << " and hold " << size << " bytes after it";

        std::memcpy(static_cast<std::byte*>(aligned) - sizeof(std::byte*), static_cast<const void*>(&served),
                    sizeof(std::byte*));
        return aligned;
    }

    /// Frees `block`, which `counted_allocate` answered, by `std::free`.
    ///
    /// @param block A block of a replaced `operator new`, or null.
    // Never inlined: where a replaced `operator delete` is inlined into a caller together with this body, GCC sees a
    // block of `operator new` handed to `std::free` and warns of a mismatch, though the replaced `operator new` took
    // the block from `std::malloc` on purpose.
    HYLIX_NOINLINE inline void release_block(void* const block)
    {
        std::free(block);
    }

    /// Frees `block`, which `counted_allocate_aligned` answered: the block `std::malloc` answered, whose address is
    /// kept just in front of it, by `std::free`.
    ///
    /// @param block A block of a replaced aligned `operator new`, or null.
    inline void release_aligned_block(void* const block)
    {
        if (block == nullptr)
        {
            return;
        }

        std::byte* served = nullptr;
        std::memcpy(static_cast<void*>(&served), static_cast<std::byte*>(block) - sizeof(std::byte*),
                    sizeof(std::byte*));
        release_block(served);
    }

    /// `block`, where the system served the request; the end of the program where it refused it.
    ///
    /// @param block What the system answered.
    /// @return `block`, which is not null.
    [[nodiscard]] inline void* served_or_end(void* const block)
    {
        // A failed allocation ends the program: nothing is thrown, and a block of `operator new` is never null.
        if (block == nullptr)
        {
            std::abort();
        }
        return block;
    }
} // namespace hylix::testing

/// Allocates `size` bytes, counted; ends the program where the system refuses.
///
/// @param size The bytes asked for.
/// @return The block.
void* operator new(const std::size_t size)
{
    return hylix::testing::served_or_end(hylix::testing::counted_allocate(size));
}

/// Allocates `size` bytes for an array, counted; ends the program where the system refuses.
///
/// @param size The bytes asked for.
/// @return The block.
void* operator new[](const std::size_t size)
{
    return hylix::testing::served_or_end(hylix::testing::counted_allocate(size));
}

/// Allocates `size` bytes, counted; null where the system refuses.
///
/// @param size The bytes asked for.
/// @return The block, or null.
void* operator new(const std::size_t size, const std::nothrow_t& /*tag*/) noexcept
{
    return hylix::testing::counted_allocate(size);
}

/// Allocates `size` bytes for an array, counted; null where the system refuses.
///
/// @param size The bytes asked for.
/// @return The block, or null.
void* operator new[](const std::size_t size, const std::nothrow_t& /*tag*/) noexcept
{
    return hylix::testing::counted_allocate(size);
}

/// Allocates `size` bytes at `alignment`, counted; ends the program where the system refuses.
///
/// @param size The bytes asked for.
/// @param alignment The alignment of the block.
/// @return The block.
void* operator new(const std::size_t size, const std::align_val_t alignment)
{
    return hylix::testing::served_or_end(hylix::testing::counted_allocate_aligned(size, alignment));
}

/// Allocates `size` bytes at `alignment` for an array, counted; ends the program where the system refuses.
///
/// @param size The bytes asked for.
/// @param alignment The alignment of the block.
/// @return The block.
void* operator new[](const std::size_t size, const std::align_val_t alignment)
{
    return hylix::testing::served_or_end(hylix::testing::counted_allocate_aligned(size, alignment));
}

/// Allocates `size` bytes at `alignment`, counted; null where the system refuses.
///
/// @param size The bytes asked for.
/// @param alignment The alignment of the block.
/// @return The block, or null.
void* operator new(const std::size_t size, const std::align_val_t alignment, const std::nothrow_t& /*tag*/) noexcept
{
    return hylix::testing::counted_allocate_aligned(size, alignment);
}

/// Allocates `size` bytes at `alignment` for an array, counted; null where the system refuses.
///
/// @param size The bytes asked for.
/// @param alignment The alignment of the block.
/// @return The block, or null.
void* operator new[](const std::size_t size, const std::align_val_t alignment, const std::nothrow_t& /*tag*/) noexcept
{
    return hylix::testing::counted_allocate_aligned(size, alignment);
}

/// Frees `block`.
///
/// @param block A block of the replaced `operator new`, or null.
void operator delete(void* const block) noexcept
{
    hylix::testing::release_block(block);
}

/// Frees the array `block`.
///
/// @param block A block of the replaced `operator new[]`, or null.
void operator delete[](void* const block) noexcept
{
    hylix::testing::release_block(block);
}

/// Frees `block` of `size` bytes.
///
/// @param block A block of the replaced `operator new`, or null.
void operator delete(void* const block, std::size_t /*size*/) noexcept
{
    hylix::testing::release_block(block);
}

/// Frees the array `block` of `size` bytes.
///
/// @param block A block of the replaced `operator new[]`, or null.
void operator delete[](void* const block, std::size_t /*size*/) noexcept
{
    hylix::testing::release_block(block);
}

/// Frees `block`, allocated at an alignment.
///
/// @param block A block of the replaced aligned `operator new`, or null.
void operator delete(void* const block, std::align_val_t /*alignment*/) noexcept
{
    hylix::testing::release_aligned_block(block);
}

/// Frees the array `block`, allocated at an alignment.
///
/// @param block A block of the replaced aligned `operator new[]`, or null.
void operator delete[](void* const block, std::align_val_t /*alignment*/) noexcept
{
    hylix::testing::release_aligned_block(block);
}

/// Frees `block` of `size` bytes, allocated at an alignment.
///
/// @param block A block of the replaced aligned `operator new`, or null.
void operator delete(void* const block, std::size_t /*size*/, std::align_val_t /*alignment*/) noexcept
{
    hylix::testing::release_aligned_block(block);
}

/// Frees the array `block` of `size` bytes, allocated at an alignment.
///
/// @param block A block of the replaced aligned `operator new[]`, or null.
void operator delete[](void* const block, std::size_t /*size*/, std::align_val_t /*alignment*/) noexcept
{
    hylix::testing::release_aligned_block(block);
}

/// Frees `block`, where the constructor after a `std::nothrow` allocation failed.
///
/// @param block A block of the replaced `operator new`, or null.
void operator delete(void* const block, const std::nothrow_t& /*tag*/) noexcept
{
    hylix::testing::release_block(block);
}

/// Frees the array `block`, where a constructor after a `std::nothrow` allocation failed.
///
/// @param block A block of the replaced `operator new[]`, or null.
void operator delete[](void* const block, const std::nothrow_t& /*tag*/) noexcept
{
    hylix::testing::release_block(block);
}

/// Frees `block`, allocated at an alignment, where the constructor after a `std::nothrow` allocation failed.
///
/// @param block A block of the replaced aligned `operator new`, or null.
void operator delete(void* const block, std::align_val_t /*alignment*/, const std::nothrow_t& /*tag*/) noexcept
{
    hylix::testing::release_aligned_block(block);
}

/// Frees the array `block`, allocated at an alignment, where a constructor after a `std::nothrow` allocation failed.
///
/// @param block A block of the replaced aligned `operator new[]`, or null.
void operator delete[](void* const block, std::align_val_t /*alignment*/, const std::nothrow_t& /*tag*/) noexcept
{
    hylix::testing::release_aligned_block(block);
}

#endif // HYLIX_TESTING_COUNTING_NEW_H_1BDC8DF6_ED73_42D5_BF22_5024909FD6E5
