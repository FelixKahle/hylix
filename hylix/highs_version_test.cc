// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <compare>
#include <cstddef>
#include <format>
#include <functional>
#include <sstream>
#include <unordered_set>

#include "absl/container/flat_hash_set.h"
#include "absl/hash/hash.h"
#include "absl/hash/hash_testing.h"
#include "absl/strings/str_cat.h"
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

        TEST(HighsVersionTest, AVersionPrintsAsItsThreeNumbersJoinedByDots)
        {
            const HighsVersion version{
                .major = 1,
                .minor = 16,
                .patch = 0,
            };
            std::ostringstream stream;
            stream << version;

            EXPECT_EQ(absl::StrCat(version), "1.16.0");
            EXPECT_EQ(stream.str(), "1.16.0");
            EXPECT_EQ(std::format("{}", version), "1.16.0");
            EXPECT_EQ(std::format("[{:>8}]", version), "[  1.16.0]");
        }

        // The version of the three numbers `major`, `minor` and `patch`.
        HighsVersion version_of(const std::size_t major, const std::size_t minor, const std::size_t patch)
        {
            return HighsVersion{
                .major = major,
                .minor = minor,
                .patch = patch,
            };
        }

        TEST(HighsVersionTest, VersionsHashByTheirThreeNumbers)
        {
            EXPECT_TRUE(absl::VerifyTypeImplementsAbslHashCorrectly({
                version_of(1, 16, 0),
                version_of(1, 16, 1),
                version_of(1, 0, 16),
                version_of(16, 1, 0),
                version_of(0, 0, 0),
            }));

            const absl::flat_hash_set<HighsVersion> by_abseil = {linked_highs_version()};
            const std::unordered_set<HighsVersion> by_standard = {linked_highs_version()};
            EXPECT_TRUE(by_abseil.contains(linked_highs_version()));
            EXPECT_TRUE(by_standard.contains(linked_highs_version()));
            EXPECT_EQ(std::hash<HighsVersion>{}(linked_highs_version()),
                      absl::Hash<HighsVersion>{}(linked_highs_version()));
        }

    } // namespace
} // namespace hylix
