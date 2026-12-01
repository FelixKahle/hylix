// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <forward_list>
#include <iterator>
#include <limits>
#include <ranges>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/collection/keyed.h"
#include "hylix/collection/product.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/id_block.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    namespace
    {

        using ::testing::ElementsAre;
        using ::testing::IsEmpty;

        // The elements of `range`, in its order.
        template<typename R>
            requires(std::ranges::input_range<R>)
        std::vector<std::ranges::range_value_t<R>> elements_of(R&& range)
        {
            std::vector<std::ranges::range_value_t<R>> elements;
            for (auto&& element : range)
            {
                elements.push_back(element);
            }
            return elements;
        }

        using VectorView = std::ranges::ref_view<std::vector<int>>;
        using ListView = std::ranges::ref_view<std::forward_list<int>>;

        // A product of lvalues views them; of an rvalue it owns it.
        static_assert(std::same_as<decltype(product(std::declval<std::vector<int>&>(), std::declval<std::string&>())),
                                   Product<VectorView, std::ranges::ref_view<std::string>>>);
        static_assert(std::same_as<decltype(product(std::declval<std::vector<int>>())),
                                   Product<std::ranges::owning_view<std::vector<int>>>>);
        static_assert(std::same_as<decltype(product(std::views::iota(0, 3), std::declval<std::vector<int>&>())),
                                   Product<std::ranges::iota_view<int, int>, VectorView>>);

        // Random-access and sized where every part is; forward otherwise; borrowed where every part is.
        static_assert(std::ranges::random_access_range<Product<VectorView, std::ranges::iota_view<int, int>>>);
        static_assert(std::ranges::sized_range<Product<VectorView, VectorView>>);
        static_assert(std::ranges::forward_range<Product<VectorView, ListView>> &&
                      !std::ranges::bidirectional_range<Product<VectorView, ListView>> &&
                      !std::ranges::sized_range<Product<VectorView, ListView>>);
        static_assert(std::ranges::borrowed_range<Product<VectorView, ListView>>);
        static_assert(!std::ranges::borrowed_range<Product<VectorView, std::ranges::owning_view<std::vector<int>>>>);
        static_assert(std::ranges::view<Product<VectorView, ListView>>);
        static_assert(std::same_as<std::ranges::range_value_t<Product<VectorView, std::ranges::ref_view<std::string>>>,
                                   std::tuple<int, char>>);
        static_assert(
            std::same_as<std::ranges::range_reference_t<Product<VectorView, VectorView>>, std::tuple<int, int>>);

        // Whether `product(ranges...)` is an expression. It is asked through a concept, since outside a template a
        // requirement that cannot be met is an error and not an answer.
        template<typename... Ranges>
        concept Multiplied = requires(Ranges&&... ranges) { product(std::forward<Ranges>(ranges)...); };

        // One or more forward ranges, each walked while `const`.
        static_assert(Multiplied<std::vector<int>&> && Multiplied<std::vector<int>&, const std::string&>);
        static_assert(!Multiplied<>);
        static_assert(!Multiplied<std::vector<int>&, int>);
        static_assert(!Multiplied<std::ranges::istream_view<int>>);
        static_assert(
            !Multiplied<decltype(std::views::iota(0, 4) | std::views::filter(std::declval<bool (*)(int)>()))>);

        // An iterator of a list that counts its steps, for a forward range whose walk can be seen.
        class CountedIterator
        {
        public:
            using value_type = int;
            using difference_type = std::ptrdiff_t;

            CountedIterator() = default;

            CountedIterator(const std::forward_list<int>::const_iterator place, int* const steps)
                : place_(place)
                , steps_(steps)
            {
            }

            [[nodiscard]] int operator*() const
            {
                return *place_;
            }

            CountedIterator& operator++()
            {
                ++place_;
                ++*steps_;
                return *this;
            }

            CountedIterator operator++(int)
            {
                CountedIterator before = *this;
                ++*this;
                return before;
            }

            [[nodiscard]] friend bool operator==(const CountedIterator& first, const CountedIterator& second)
            {
                return first.place_ == second.place_;
            }

        private:
            std::forward_list<int>::const_iterator place_;
            int* steps_ = nullptr;
        };

        static_assert(std::forward_iterator<CountedIterator>);

        TEST(ProductTest, AProductOfTwoRangesIsEveryPairTheFirstSlowest)
        {
            const std::vector<int> depots = {1, 2};
            const std::vector<std::string> customers = {"a", "b", "c"};

            EXPECT_THAT(elements_of(product(depots, customers)),
                        ElementsAre(std::tuple<int, std::string>{1, "a"}, std::tuple<int, std::string>{1, "b"},
                                    std::tuple<int, std::string>{1, "c"}, std::tuple<int, std::string>{2, "a"},
                                    std::tuple<int, std::string>{2, "b"}, std::tuple<int, std::string>{2, "c"}));
            EXPECT_EQ(product(depots, customers).size(), std::size_t{6});
        }

        TEST(ProductTest, AProductOfThreeRangesIsEveryTripleTheFirstSlowest)
        {
            const std::vector<int> first = {0, 1};
            const std::vector<int> third = {7, 8};

            EXPECT_THAT(elements_of(product(first, std::views::iota(3, 5), third)),
                        ElementsAre(std::tuple{0, 3, 7}, std::tuple{0, 3, 8}, std::tuple{0, 4, 7}, std::tuple{0, 4, 8},
                                    std::tuple{1, 3, 7}, std::tuple{1, 3, 8}, std::tuple{1, 4, 7},
                                    std::tuple{1, 4, 8}));
            EXPECT_EQ(product(first, std::views::iota(3, 5), third).size(), std::size_t{8});
        }

        TEST(ProductTest, AProductOfOneRangeIsItsElementsEachInATuple)
        {
            EXPECT_THAT(elements_of(product(std::vector<int>{4, 5})), ElementsAre(std::tuple{4}, std::tuple{5}));
        }

        TEST(ProductTest, AProductWithAnEmptyRangeIsEmpty)
        {
            const std::vector<int> some = {1, 2, 3};
            const std::vector<int> none;

            EXPECT_THAT(elements_of(product(none, some)), IsEmpty());
            EXPECT_THAT(elements_of(product(some, none)), IsEmpty());
            EXPECT_THAT(elements_of(product(some, none, some)), IsEmpty());
            EXPECT_EQ(product(some, none, some).size(), std::size_t{0});
            EXPECT_TRUE(product(some, none).empty());
            EXPECT_EQ(product(some, none).begin(), product(some, none).end());
            EXPECT_EQ(std::ranges::distance(product(some, none, some)), 0);
        }

        TEST(ProductTest, TheStartOfAProductWithAnEmptyPartWalksNoPart)
        {
            const std::forward_list<int> list = {1, 2, 3, 4, 5};
            int steps = 0;
            const std::ranges::subrange<CountedIterator> counted(CountedIterator(list.begin(), &steps),
                                                                 CountedIterator(list.end(), &steps));
            const std::vector<int> none;

            const auto pairs = product(counted, none);

            EXPECT_EQ(pairs.begin(), std::default_sentinel);
            EXPECT_THAT(elements_of(pairs), IsEmpty());
            EXPECT_EQ(steps, 0);
        }

        TEST(ProductTest, AProductOfForwardRangesIsWalkedForward)
        {
            const std::forward_list<int> first = {1, 2};
            const std::forward_list<int> second = {5, 6, 7};
            const std::forward_list<int> none;

            EXPECT_THAT(elements_of(product(first, second)),
                        ElementsAre(std::tuple{1, 5}, std::tuple{1, 6}, std::tuple{1, 7}, std::tuple{2, 5},
                                    std::tuple{2, 6}, std::tuple{2, 7}));
            EXPECT_THAT(elements_of(product(first, none)), IsEmpty());
        }

        TEST(ProductTest, AProductIsWalkedMoreThanOnceAndWhileConst)
        {
            const auto pairs = product(std::views::iota(0, 2), std::views::iota(0, 2));

            EXPECT_EQ(elements_of(pairs), elements_of(pairs));
            EXPECT_THAT(elements_of(pairs),
                        ElementsAre(std::tuple{0, 0}, std::tuple{0, 1}, std::tuple{1, 0}, std::tuple{1, 1}));
        }

        TEST(ProductTest, TheIteratorOfRandomAccessPartsMovesByAnyDistanceEitherWay)
        {
            const std::vector<int> first = {0, 1, 2};
            const std::vector<int> second = {10, 20, 30, 40};
            const auto pairs = product(first, second);
            const auto begin = pairs.begin();
            const auto end = std::ranges::next(begin, 12);

            EXPECT_EQ(end, std::default_sentinel);
            EXPECT_EQ(end - begin, 12);
            EXPECT_EQ(begin - end, -12);
            EXPECT_EQ(*(begin + 5), (std::tuple{1, 20}));
            EXPECT_EQ(*(5 + begin), (std::tuple{1, 20}));
            EXPECT_EQ(*(end - 1), (std::tuple{2, 40}));
            EXPECT_EQ(begin[7], (std::tuple{1, 40}));
            EXPECT_EQ(*((end - 2) + -5), (std::tuple{1, 20}));
            EXPECT_LT(begin + 3, begin + 4);
            EXPECT_GT(end, begin);

            auto moving = begin + 3;
            EXPECT_EQ(*moving, (std::tuple{0, 40}));
            EXPECT_EQ(*++moving, (std::tuple{1, 10}));
            EXPECT_EQ(*--moving, (std::tuple{0, 40}));
            EXPECT_EQ(*moving--, (std::tuple{0, 40}));
            EXPECT_EQ(*moving, (std::tuple{0, 30}));
            moving += 8;
            EXPECT_EQ(*moving, (std::tuple{2, 30}));
            moving -= 6;
            EXPECT_EQ(*moving, (std::tuple{1, 10}));
            EXPECT_EQ(moving - begin, 4);
        }

        TEST(ProductTest, AnIteratorOfBorrowedPartsOutlivesTheProduct)
        {
            const std::vector<int> first = {3, 4};
            const std::vector<int> second = {5, 6};

            const auto found = std::ranges::find(product(first, second), std::tuple{4, 5});

            EXPECT_EQ(*found, (std::tuple{4, 5}));
        }

        TEST(ProductTest, AProductIsTheKeysOfAMap)
        {
            const std::vector<std::string> depots = {"north", "south"};
            const std::vector<int> customers = {7, 3, 5};

            const Keyed<Variable, std::tuple<std::string, int>> open(IdBlock<VariableId>(VariableId{20}, 6),
                                                                     product(depots, customers));

            EXPECT_EQ((open["north", 7].id()), VariableId{20});
            EXPECT_EQ((open["north", 5].id()), VariableId{22});
            EXPECT_EQ((open["south", 3].id()), VariableId{24});
            EXPECT_EQ(open.keys()[3], (std::tuple<std::string, int>{"south", 7}));
        }

// A broken precondition is checked only in a build with assertions. In a build without them it is undefined
// behaviour, so these tests exist in the first alone.
#if HYLIX_ASSERTIONS_ON

        TEST(ProductDeathTest, ReadingOrMovingPastTheLastCombinationEndsTheProgram)
        {
            const std::vector<int> first = {1, 2};
            const std::forward_list<int> second = {3};
            const auto pairs = product(first, second);
            auto end = std::ranges::next(pairs.begin(), 2);

            EXPECT_DEATH(static_cast<void>(*end), "called `ProductIterator::operator\\*` past the last combination");
            EXPECT_DEATH(static_cast<void>(++end),
                         "called `ProductIterator::operator\\+\\+` past the last combination");
        }

        TEST(ProductDeathTest, AJumpPastTheProductEndsTheProgram)
        {
            const std::vector<int> first = {1, 2};
            const std::vector<int> second = {3, 4, 5};
            const auto pairs = product(first, second);
            auto begin = pairs.begin();

            EXPECT_DEATH(static_cast<void>(--begin),
                         "called `ProductIterator::operator--` at the first combination of a product of 6 "
                         "combinations");
            EXPECT_DEATH(static_cast<void>(begin += 7),
                         "called `ProductIterator::operator\\+=` with the offset 7 from "
                         "position 0, outside a product of 6 combinations");
            EXPECT_DEATH(static_cast<void>(begin -= 1),
                         "called `ProductIterator::operator-=` with the offset 1 from "
                         "position 0, outside a product of 6 combinations");
            EXPECT_DEATH(static_cast<void>(begin[6]),
                         "called `ProductIterator::operator\\[\\]` with the offset 6 "
                         "from position 0, outside a product of 6 combinations");
        }

        TEST(ProductDeathTest, TheDistanceOfIteratorsOfTwoProductsEndsTheProgram)
        {
            const std::vector<int> first = {1, 2};
            const std::vector<int> second = {3, 4, 5};
            const std::vector<int> other = {6, 7};
            const auto pairs = product(first, second);
            const auto other_pairs = product(other, second);

            EXPECT_DEATH(
                static_cast<void>(pairs.begin() - other_pairs.begin()),
                "called `ProductIterator::operator-` with iterators of two products, at the positions 0 and 0");
        }

        TEST(ProductDeathTest, SizesWhoseProductOverflowsEndTheProgram)
        {
            constexpr std::size_t kHalf = std::size_t{1} << (std::numeric_limits<std::size_t>::digits / 2);
            const auto pairs =
                product(std::views::iota(std::size_t{0}, kHalf), std::views::iota(std::size_t{0}, kHalf));

            EXPECT_DEATH(static_cast<void>(pairs.size()),
                         "called `Product::size` on parts whose sizes' product a std::size_t does not hold");
        }

#endif // HYLIX_ASSERTIONS_ON

    } // namespace
} // namespace hylix
