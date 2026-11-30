// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <array>
#include <cstddef>
#include <cstdint>
#include <new>
#include <thread>
#include <vector>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/foundation/attributes.h"
#include "hylix/testing/counting_new.h"

namespace hylix::testing
{
    namespace
    {

        TEST(CountingNewTest, ACountPrintsItsBlocksAndBytes)
        {
            EXPECT_EQ(absl::StrCat(Allocations{.blocks = 3, .bytes = 96}), "3 blocks of 96 bytes");
            EXPECT_EQ(absl::StrCat(Allocations{}), "0 blocks of 0 bytes");
        }

        TEST(CountingNewTest, TheDifferenceOfTwoReadingsIsWhatWasCountedBetween)
        {
            const Allocations earlier{.blocks = 2, .bytes = 40};
            const Allocations later{.blocks = 5, .bytes = 100};

            EXPECT_EQ(later - earlier, (Allocations{.blocks = 3, .bytes = 60}));
        }

        TEST(CountingNewTest, APushWithinCapacityAllocatesNothing)
        {
            std::vector<std::uint64_t> buffer;
            buffer.reserve(16);

            const Allocations before = allocations_on_this_thread();
            for (std::uint64_t value = 0; value < 16; ++value)
            {
                buffer.push_back(value);
            }
            const Allocations after = allocations_on_this_thread();

            EXPECT_EQ(after - before, Allocations{});
            escape(buffer.data());
        }

        TEST(CountingNewTest, GrowingPastCapacityCountsOneBlockOfTheNewSize)
        {
            std::vector<std::uint64_t> buffer;
            buffer.reserve(4);
            buffer.assign(4, 0);

            const Allocations before = allocations_on_this_thread();
            buffer.reserve(8);
            const Allocations after = allocations_on_this_thread();

            EXPECT_EQ(after - before, (Allocations{.blocks = 1, .bytes = 64}));
            escape(buffer.data());
        }

        TEST(CountingNewTest, ABlockCountsItsSizeAndFreeingItCountsNothing)
        {
            // Called by name, not by a new-expression, whose block a compiler may leave out where nothing but the
            // pointer is read.
            Allocations before = allocations_on_this_thread();
            void* const block = ::operator new(3 * sizeof(std::uint64_t));
            escape(block);
            Allocations after = allocations_on_this_thread();
            EXPECT_EQ(after - before, (Allocations{.blocks = 1, .bytes = 24}));

            before = allocations_on_this_thread();
            ::operator delete(block, 3 * sizeof(std::uint64_t));
            after = allocations_on_this_thread();
            EXPECT_EQ(after - before, Allocations{});
        }

        TEST(CountingNewTest, AValueInitialisedBufferCountsAsOneBlock)
        {
            const Allocations before = allocations_on_this_thread();
            const std::vector<std::uint32_t> zeroed(5);
            escape(zeroed.data());
            const Allocations after = allocations_on_this_thread();

            EXPECT_EQ(after - before, (Allocations{.blocks = 1, .bytes = 20}));
        }

        TEST(CountingNewTest, AnAlignedBlockCountsItsSize)
        {
            // A type whose alignment passes that of `operator new` without one, so that its block is asked of
            // the aligned form, called by name as the test above calls the plain one.
            struct alignas(2 * __STDCPP_DEFAULT_NEW_ALIGNMENT__) Wide
            {
                std::array<std::byte, 2 * __STDCPP_DEFAULT_NEW_ALIGNMENT__> bytes;
            };

            const Allocations before = allocations_on_this_thread();
            void* const block = ::operator new(sizeof(Wide), std::align_val_t{alignof(Wide)});
            escape(block);
            const Allocations after = allocations_on_this_thread();

            EXPECT_EQ(after - before, (Allocations{.blocks = 1, .bytes = sizeof(Wide)}));
            EXPECT_EQ(reinterpret_cast<std::uintptr_t>(block) % alignof(Wide), std::uintptr_t{0});
            ::operator delete(block, sizeof(Wide), std::align_val_t{alignof(Wide)});
        }

        TEST(CountingNewTest, AnotherThreadsAllocationsCountThereAndNotHere)
        {
            constexpr std::uint64_t kLarge = std::uint64_t{1} << 20U;

            Allocations theirs;
            const Allocations before = allocations_on_this_thread();
            std::thread other([&theirs]
            {
                const Allocations started = allocations_on_this_thread();
                const std::vector<std::uint8_t> large(kLarge);
                escape(large.data());
                theirs = allocations_on_this_thread() - started;
            });
            other.join();
            const Allocations ours = allocations_on_this_thread() - before;

            EXPECT_GE(theirs.bytes, kLarge) << "the other thread counted " << absl::StrCat(theirs);
            EXPECT_LT(ours.bytes, kLarge)
                << "this thread counted " << absl::StrCat(ours) << ", the other thread's block among it";
        }

        // AddressSanitizer ends the program on a request this large unless it is told to answer null as the system
        // does. ctest runs this binary with `ASAN_OPTIONS=allocator_may_return_null=1`; run by hand in a build with the
        // sanitizers, without that variable, this test aborts.
        TEST(CountingNewTest, ARequestTheSystemRefusesCountsToo)
        {
            constexpr std::size_t kRefused = std::size_t{1} << 62U;

            const Allocations before = allocations_on_this_thread();
            void* const refused = ::operator new(kRefused, std::nothrow);
            const Allocations after = allocations_on_this_thread();

            EXPECT_EQ(refused, nullptr) << "the system should refuse 2^62 bytes";
            EXPECT_EQ(after - before, (Allocations{.blocks = 1, .bytes = kRefused}));
        }

#if HYLIX_ASSERTIONS_ON
        TEST(CountingNewDeathTest, AnEarlierReadingOfMoreBlocksEndsTheProgram)
        {
            const Allocations earlier{.blocks = 5, .bytes = 40};
            const Allocations later{.blocks = 4, .bytes = 100};

            EXPECT_DEATH(static_cast<void>(later - earlier),
                         "called `Allocations::operator-` with an earlier reading of 5 blocks of 40 bytes");
        }

        TEST(CountingNewDeathTest, AnEarlierReadingOfMoreBytesEndsTheProgram)
        {
            const Allocations earlier{.blocks = 1, .bytes = 400};
            const Allocations later{.blocks = 4, .bytes = 100};

            EXPECT_DEATH(static_cast<void>(later - earlier),
                         "called `Allocations::operator-` with an earlier reading of 1 blocks of 400 bytes");
        }
#endif

    } // namespace
} // namespace hylix::testing
