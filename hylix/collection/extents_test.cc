// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <iterator>
#include <limits>
#include <ranges>
#include <sstream>
#include <type_traits>
#include <unordered_map>
#include <vector>

#include "absl/container/flat_hash_map.h"
#include "absl/hash/hash.h"
#include "absl/strings/str_cat.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/collection/extents.h"
#include "hylix/foundation/attributes.h"

namespace hylix
{
    namespace
    {

        using ::testing::ElementsAre;
        using ::testing::IsEmpty;

        using Indices2 = std::array<std::size_t, 2>;
        using Indices3 = std::array<std::size_t, 3>;

        // The largest `std::ptrdiff_t`, as a size.
        constexpr auto kLargestDifference = static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max());

        static_assert(std::same_as<decltype(Extents{3, 4}), Extents<2>>);
        static_assert(std::same_as<decltype(Extents{std::size_t{3}, 4, 5L}), Extents<3>>);
        static_assert(std::same_as<decltype(Extents{7}), Extents<1>>);
        static_assert(Extents{3, 4}.size() == 12);
        static_assert(Extents{3, 0, 4}.size() == 0);
        static_assert(Extents<2>::rank() == 2);
        static_assert(std::is_trivially_copyable_v<Extents<2>>);
        static_assert(std::is_empty_v<All>);
        static_assert(std::random_access_iterator<ExtentsIndicesIterator<3>>);
        static_assert(std::ranges::random_access_range<ExtentsIndices<3>> &&
                      std::ranges::sized_range<ExtentsIndices<3>>);
        static_assert(std::ranges::borrowed_range<ExtentsIndices<1>>);
        static_assert(std::same_as<std::ranges::range_value_t<ExtentsIndices<2>>, Indices2>);

        // Nothing converts to extents unasked: neither a number nor a bare braced list.
        static_assert(!std::is_convertible_v<int, Extents<1>> && std::is_constructible_v<Extents<1>, int>);
        static_assert(!std::is_convertible_v<Indices2, Extents<2>>);

        // Whether a braced list initialises extents by copy, as `Extents<2> e = {3, 4};` does.
        template<typename E>
        concept CopiedFromBracedList = requires(void (*take)(E)) { take({3, 4}); };

        static_assert(!CopiedFromBracedList<Extents<2>>);

        // Whether `Extents<kRank>` is a type at all.
        template<std::size_t kRank>
        concept ExtentsOfRank = requires { typename Extents<kRank>; };

        static_assert(ExtentsOfRank<1> && ExtentsOfRank<4>);
        static_assert(!ExtentsOfRank<0>);

        // Whether `Extents<kRank>` is made from `Sizes`.
        template<std::size_t kRank, typename... Sizes>
        concept MadeFrom = std::constructible_from<Extents<kRank>, Sizes...>;

        static_assert(MadeFrom<2, int, std::size_t> && MadeFrom<2, std::int16_t, std::uint64_t>);
        // One size per dimension, no more and no less.
        static_assert(!MadeFrom<2, int> && !MadeFrom<2, int, int, int>);
        // A size is an integer, neither a truth value, a character nor a number with a fraction.
        static_assert(!MadeFrom<1, bool> && !MadeFrom<1, char> && !MadeFrom<1, double>);

        TEST(ExtentsTest, ExtentsHoldTheSizeOfEachDimension)
        {
            const Extents extents{3, 4, 5};

            EXPECT_EQ(extents.extent(0), std::size_t{3});
            EXPECT_EQ(extents.extent(1), std::size_t{4});
            EXPECT_EQ(extents.extent(2), std::size_t{5});
            EXPECT_EQ(extents.size(), std::size_t{60});
            EXPECT_EQ(extents.sizes(), (Indices3{3, 4, 5}));
            EXPECT_EQ(extents.rank(), std::size_t{3});
        }

        TEST(ExtentsTest, ExtentsMadeFromAnArrayEqualThoseMadeFromItsSizes)
        {
            EXPECT_EQ(Extents<2>(Indices2{2, 6}), (Extents{2, 6}));
            EXPECT_NE(Extents<2>(Indices2{6, 2}), (Extents{2, 6}));
        }

        TEST(ExtentsTest, DefaultExtentsHaveNoPlace)
        {
            const Extents<2> extents;

            EXPECT_EQ(extents.extent(0), std::size_t{0});
            EXPECT_EQ(extents.extent(1), std::size_t{0});
            EXPECT_EQ(extents.size(), std::size_t{0});
            EXPECT_THAT(extents.indices(), IsEmpty());
        }

        TEST(ExtentsTest, ASizeOfZeroCountsForNothingInTheBoundOfAProduct)
        {
            // The product of the sizes that are not 0 is the largest `std::ptrdiff_t`, which the bound allows.
            const Extents extents{kLargestDifference, std::size_t{0}, std::size_t{1}};

            EXPECT_EQ(extents.size(), std::size_t{0});
            EXPECT_EQ(extents.end_indices(), (Indices3{0, 0, 0}));
            EXPECT_EQ(extents.strides(), (Indices3{0, 1, 1}));
        }

        TEST(ExtentsTest, TheProductMayReachTheLargestDifference)
        {
            const Extents extents{kLargestDifference};

            EXPECT_EQ(extents.size(), kLargestDifference);
        }

        TEST(ExtentsTest, TheStridesAreTheProductsOfTheLaterSizes)
        {
            EXPECT_EQ((Extents{2, 3, 4}.strides()), (Indices3{12, 4, 1}));
            EXPECT_EQ(Extents{5}.strides(), (std::array<std::size_t, 1>{1}));
            EXPECT_EQ((Extents{2, 0, 4}.strides()), (Indices3{0, 4, 1}));
        }

        TEST(ExtentsTest, ThePlaceOfIndicesAndTheIndicesAtAPlaceAreInverse)
        {
            const Extents extents{2, 3, 4};

            for (std::size_t place = 0; place < extents.size(); ++place)
            {
                const Indices3 indices = extents.indices_at(place);
                EXPECT_TRUE(extents.holds(indices));
                EXPECT_EQ(extents.place_of(indices), place);
                EXPECT_EQ(indices, (Indices3{place / 12, (place / 4) % 3, place % 4}));
            }
            EXPECT_EQ(extents.indices_at(24), (Indices3{2, 0, 0}));
            EXPECT_EQ(extents.end_indices(), (Indices3{2, 0, 0}));
            EXPECT_EQ(extents.place_of(extents.end_indices()), std::size_t{24});
            EXPECT_FALSE(extents.holds(extents.end_indices()));
        }

        TEST(ExtentsTest, AnOdometerStepsThroughEveryTupleAndBack)
        {
            const Extents extents{2, 3};
            Indices2 indices{};
            std::vector<Indices2> forward;
            std::vector<std::size_t> grown;
            for (std::size_t step = 0; step < extents.size(); ++step)
            {
                forward.push_back(indices);
                grown.push_back(extents.advance(indices));
            }

            EXPECT_THAT(forward,
                        ElementsAre(Indices2{0, 0}, Indices2{0, 1}, Indices2{0, 2}, Indices2{1, 0}, Indices2{1, 1},
                                    Indices2{1, 2}));
            EXPECT_THAT(grown, ElementsAre(1, 1, 0, 1, 1, 0));
            EXPECT_EQ(indices, extents.end_indices());

            std::vector<Indices2> backward;
            for (std::size_t step = 0; step < extents.size(); ++step)
            {
                extents.retreat(indices);
                backward.push_back(indices);
            }
            EXPECT_THAT(backward,
                        ElementsAre(Indices2{1, 2}, Indices2{1, 1}, Indices2{1, 0}, Indices2{0, 2}, Indices2{0, 1},
                                    Indices2{0, 0}));
        }

        TEST(ExtentsTest, TheIndicesOfAShapeAreEveryTupleInRowMajorOrder)
        {
            EXPECT_THAT((Extents{2, 2}.indices()),
                        ElementsAre(Indices2{0, 0}, Indices2{0, 1}, Indices2{1, 0}, Indices2{1, 1}));
            EXPECT_THAT(Extents{3}.indices(),
                        ElementsAre(std::array<std::size_t, 1>{0}, std::array<std::size_t, 1>{1},
                                    std::array<std::size_t, 1>{2}));
            EXPECT_THAT((Extents{1, 3}.indices()), ElementsAre(Indices2{0, 0}, Indices2{0, 1}, Indices2{0, 2}));
            EXPECT_THAT((Extents{2, 0}.indices()), IsEmpty());
            EXPECT_EQ((Extents{2, 3, 4}.indices().size()), std::size_t{24});
        }

        TEST(ExtentsTest, TheIteratorOfIndicesStepsAndJumpsAlike)
        {
            const ExtentsIndices<3> indices = Extents{2, 3, 4}.indices();
            const ExtentsIndicesIterator<3> begin = indices.begin();
            const ExtentsIndicesIterator<3> end = indices.end();

            ExtentsIndicesIterator<3> stepped = begin;
            for (std::ptrdiff_t place = 0; place < 24; ++place)
            {
                EXPECT_EQ(stepped, begin + place);
                EXPECT_EQ(*stepped, begin[place]);
                EXPECT_EQ(stepped - begin, place);
                ++stepped;
            }
            EXPECT_EQ(stepped, end);
            EXPECT_EQ(end - begin, 24);
            EXPECT_EQ(begin - end, -24);
            EXPECT_EQ(*(end - 1), (Indices3{1, 2, 3}));
            EXPECT_EQ(*(5 + begin), (Indices3{0, 1, 1}));
            EXPECT_LT(begin + 3, begin + 4);
            EXPECT_GT(end, begin);

            ExtentsIndicesIterator<3> moving = end;
            EXPECT_EQ(*--moving, (Indices3{1, 2, 3}));
            EXPECT_EQ(*moving--, (Indices3{1, 2, 3}));
            EXPECT_EQ(*moving, (Indices3{1, 2, 2}));
            moving -= 10;
            EXPECT_EQ(*moving, (Indices3{1, 0, 0}));
            moving += -2;
            EXPECT_EQ(*moving, (Indices3{0, 2, 2}));
            EXPECT_EQ(*moving++, (Indices3{0, 2, 2}));
            EXPECT_EQ(*moving, (Indices3{0, 2, 3}));
            EXPECT_THAT(indices | std::views::reverse | std::views::take(2),
                        ElementsAre(Indices3{1, 2, 3}, Indices3{1, 2, 2}));
        }

        TEST(ExtentsTest, ADefaultIteratorOfIndicesIsTheEndOfTheEmptyShape)
        {
            EXPECT_EQ(ExtentsIndicesIterator<2>(), Extents<2>().indices().begin());
            EXPECT_EQ(ExtentsIndicesIterator<2>(), Extents<2>().indices().end());
        }

        TEST(ExtentsTest, ExtentsPrintAsTheirSizesJoinedByATimesSign)
        {
            std::ostringstream stream;
            stream << Extents{3, 4};

            EXPECT_EQ(absl::StrCat(Extents{3, 4}), "3 x 4");
            EXPECT_EQ(std::format("{}", Extents{3, 4}), "3 x 4");
            EXPECT_EQ(stream.str(), "3 x 4");
            EXPECT_EQ(absl::StrCat(Extents{7}), "7");
            EXPECT_EQ(std::format("[{:>7}]", Extents{1, 2}), "[  1 x 2]");
            EXPECT_EQ(absl::StrCat(Extents<2>()), "0 x 0");
        }

        TEST(ExtentsTest, EqualExtentsHashAlike)
        {
            EXPECT_EQ(absl::Hash<Extents<2>>{}(Extents{3, 4}), absl::Hash<Extents<2>>{}(Extents{3, 4}));
            EXPECT_EQ(std::hash<Extents<2>>{}(Extents{3, 4}), absl::Hash<Extents<2>>{}(Extents{3, 4}));
            EXPECT_NE(absl::Hash<Extents<2>>{}(Extents{3, 4}), absl::Hash<Extents<2>>{}(Extents{4, 3}));
        }

        TEST(ExtentsTest, ExtentsKeyBothKindsOfHashTable)
        {
            std::unordered_map<Extents<2>, int> standard;
            standard[Extents{3, 4}] = 1;
            standard[Extents{4, 3}] = 2;
            standard[Extents{3, 4}] += 10;

            absl::flat_hash_map<Extents<2>, int> abseil;
            abseil[Extents{3, 4}] = 1;
            abseil[Extents{4, 3}] = 2;
            abseil[Extents{3, 4}] += 10;

            EXPECT_EQ(standard.size(), std::size_t{2});
            EXPECT_EQ(standard.at(Extents{3, 4}), 11);
            EXPECT_EQ(abseil.size(), std::size_t{2});
            EXPECT_EQ(abseil.at(Extents{3, 4}), 11);
        }

        TEST(ExtentsTest, ASliceIsAFirstIndexAndACount)
        {
            constexpr Slice kSlice{2, 3};

            EXPECT_EQ(kSlice.first, std::size_t{2});
            EXPECT_EQ(kSlice.count, std::size_t{3});
        }

// A broken precondition is checked only in a build with assertions. In a build without them it is undefined
// behaviour, so these tests exist in the first alone.
#if HYLIX_ASSERTIONS_ON

        TEST(ExtentsDeathTest, ANegativeSizeEndsTheProgram)
        {
            const int size = -2;

            EXPECT_DEATH(static_cast<void>(Extents{3, size}), "called `Extents::Extents` with the negative size -2");
        }

        TEST(ExtentsDeathTest, SizesWhoseProductPassesTheLargestDifferenceEndTheProgram)
        {
            EXPECT_DEATH(static_cast<void>(Extents{kLargestDifference, std::size_t{2}}),
                         absl::StrCat("called `Extents::Extents` with the sizes ", kLargestDifference,
                                      " x 2, whose product passes the largest std::ptrdiff_t"));
            EXPECT_DEATH(static_cast<void>(Extents<1>(std::array<std::size_t, 1>{kLargestDifference + 1})),
                         absl::StrCat("called `Extents::Extents` with the sizes ", kLargestDifference + 1,
                                      ", whose product passes"));
        }

        TEST(ExtentsDeathTest, ADimensionPastTheRankEndsTheProgram)
        {
            const Extents extents{3, 4};

            EXPECT_DEATH(static_cast<void>(extents.extent(2)),
                         "called `Extents::extent` with dimension 2, past the rank 2");
        }

        TEST(ExtentsDeathTest, ArithmeticOutsideTheExtentsEndsTheProgram)
        {
            const Extents extents{2, 3};
            Indices2 outside{0, 3};
            Indices2 first{0, 0};

            EXPECT_DEATH(static_cast<void>(extents.indices_at(7)),
                         "called `Extents::indices_at` with place 7, past the extents 2 x 3 of size 6");
            EXPECT_DEATH(static_cast<void>(extents.place_of(outside)),
                         "called `Extents::place_of` with the indices 0, 3, outside the extents 2 x 3");
            EXPECT_DEATH(extents.advance(outside),
                         "called `Extents::advance` with the indices 0, 3, outside the extents 2 x 3");
            EXPECT_DEATH(extents.retreat(first),
                         "called `Extents::retreat` with the first indices of the extents 2 x 3");
        }

        TEST(ExtentsDeathTest, TheIteratorOfIndicesStepsOrReadsNoFurtherThanItsWalk)
        {
            const ExtentsIndices<2> indices = Extents{2, 3}.indices();
            ExtentsIndicesIterator<2> end = indices.end();
            ExtentsIndicesIterator<2> begin = indices.begin();

            EXPECT_DEATH(static_cast<void>(*end),
                         "called `ExtentsIndicesIterator::operator\\*` at the end of the "
                         "extents 2 x 3");
            EXPECT_DEATH(static_cast<void>(++end),
                         "called `ExtentsIndicesIterator::operator\\+\\+` at the end of the "
                         "extents 2 x 3");
            EXPECT_DEATH(static_cast<void>(--begin),
                         "called `ExtentsIndicesIterator::operator--` at the first indices "
                         "of the extents 2 x 3");
            EXPECT_DEATH(static_cast<void>(begin += 7),
                         "called `ExtentsIndicesIterator::operator\\+=` with the offset "
                         "7 from place 0, outside the extents 2 x 3 of size 6");
            EXPECT_DEATH(static_cast<void>(begin -= 1),
                         "called `ExtentsIndicesIterator::operator-=` with the offset 1 "
                         "from place 0, outside the extents 2 x 3 of size 6");
            EXPECT_DEATH(static_cast<void>(begin[6]),
                         "called `ExtentsIndicesIterator::operator\\[\\]` with the offset "
                         "6 from place 0, outside the extents 2 x 3 of size 6");
            EXPECT_DEATH(static_cast<void>(Extents{3, 3}.indices().end() - begin),
                         "called `ExtentsIndicesIterator::operator-` with iterators of the extents 3 x 3 and 2 x 3");
        }

#endif // HYLIX_ASSERTIONS_ON

    } // namespace
} // namespace hylix
