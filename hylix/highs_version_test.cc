// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <compare>

#include "gtest/gtest.h"

#include "hylix/highs_version.h"

namespace hylix
{
    namespace
    {

        TEST(HighsVersionTest, TheLinkedHighsIsTheOneTheBuildPins)
        {
            // The version `cmake/HylixDependencies.cmake` fetches. Moving the pin
            // moves this number with it.
            EXPECT_EQ(linked_highs_version(),
                      (HighsVersion{
                          .major = 1,
                          .minor = 16,
                          .patch = 0,
                      }));
        }

        TEST(HighsVersionTest, VersionsAreOrderedByMajorThenMinorThenPatch)
        {
            const HighsVersion base{
                .major = 1,
                .minor = 16,
                .patch = 0,
            };

            EXPECT_LT(base,
                      (HighsVersion{
                          .major = 1,
                          .minor = 16,
                          .patch = 1,
                      }));
            EXPECT_LT(base,
                      (HighsVersion{
                          .major = 1,
                          .minor = 17,
                          .patch = 0,
                      }));
            EXPECT_LT(base,
                      (HighsVersion{
                          .major = 2,
                          .minor = 0,
                          .patch = 0,
                      }));
            EXPECT_GT(base,
                      (HighsVersion{
                          .major = 1,
                          .minor = 15,
                          .patch = 9,
                      }));
            EXPECT_EQ(base <=> base, std::strong_ordering::equal);
        }

    } // namespace
} // namespace hylix
