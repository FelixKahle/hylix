// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "absl/container/flat_hash_map.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/collection/extents.h"
#include "hylix/collection/handle.h"
#include "hylix/collection/keyed.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/summation.h"
#include "hylix/expression/variable.h"
#include "hylix/expression/weighted_sum.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/id_block.h"
#include "hylix/foundation/printing.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/testing/counting_new.h"
#include "hylix/testing/terms_of.h"

namespace hylix
{
    // A key of the caller's own: a struct that compares and hashes.
    struct Route
    {
        int depot = 0;
        int customer = 0;

        [[nodiscard]] friend bool operator==(const Route&, const Route&) = default;

        template<typename State>
            requires(HashState<State>)
        friend State AbslHashValue(State state, const Route& route)
        {
            return State::combine(std::move(state), route.depot, route.customer);
        }
    };

    // A struct that compares and does not hash, which is no key. It stands outside the anonymous namespace, where a
    // member that is never used is no warning.
    struct UnhashedKey
    {
        int value = 0;

        [[nodiscard]] friend bool operator==(const UnhashedKey&, const UnhashedKey&) = default;
    };

    namespace
    {

        using ::hylix::testing::Allocations;
        using ::hylix::testing::allocations_on_this_thread;
        using ::hylix::testing::terms_of;
        using ::testing::ElementsAre;
        using ::testing::ElementsAreArray;
        using ::testing::IsEmpty;

        using Arc = std::tuple<int, int>;

        // The values of the ids of the handles of `range`, in its order.
        template<typename R>
            requires(std::ranges::input_range<R> && Handle<std::ranges::range_value_t<R>>)
        std::vector<std::size_t> id_values_of(R&& range)
        {
            std::vector<std::size_t> values;
            for (const auto handle : range)
            {
                values.push_back(id_of(handle).value());
            }
            return values;
        }

        // The arcs `(from, to)` of `from` in 0 to 2 and `to` in 0 to 3, from first slowest, with the variables 50 on.
        Keyed<Variable, Arc> arcs_of_3_by_4()
        {
            std::vector<Arc> arcs;
            for (int from = 0; from < 3; ++from)
            {
                for (int to = 0; to < 4; ++to)
                {
                    arcs.emplace_back(from, to);
                }
            }
            return Keyed<Variable, Arc>(IdBlock<VariableId>(VariableId{50}, arcs.size()), arcs);
        }

        // Whether the key is that of an arc whose ends differ by 2 or more.
        bool is_long(const Arc& arc)
        {
            return std::get<1>(arc) - std::get<0>(arc) >= 2 || std::get<0>(arc) - std::get<1>(arc) >= 2;
        }

        // The number of an arc's key: `10 · from + to`.
        double number_of(const Arc& arc)
        {
            return static_cast<double>((10 * std::get<0>(arc)) + std::get<1>(arc));
        }

        static_assert(MapKey<Route> && MapKey<Arc> && MapKey<std::pair<int, std::string>> && MapKey<std::size_t>);
        static_assert(!MapKey<UnhashedKey> && !MapKey<double*&>);
        // A pointer hashes by its address, so two equal texts at two addresses would be two keys.
        static_assert(!MapKey<const char*> && !MapKey<int*> && !MapKey<const Route*>);

        // Whether `Keyed<H, Key>` is a type at all.
        template<typename H, typename Key>
        concept KeyedOf = requires { typename Keyed<H, Key>; };

        static_assert(KeyedOf<Variable, Route> && KeyedOf<ConstraintId, std::string>);
        static_assert(!KeyedOf<Variable, UnhashedKey> && !KeyedOf<Literal, int>);

        // Whether `map.keys()`, `map.entries()`, `map.select(...)` and `map.where(...)` are expressions, and whether
        // `dot(coefficient_of, map)` is, for a map of the value category `M` is. Each is asked through a concept,
        // since outside a template a requirement that cannot be met is an error and not an answer.
        template<typename M>
        concept LendsKeys = requires(M&& map) { std::forward<M>(map).keys(); };

        template<typename M>
        concept LendsEntries = requires(M&& map) { std::forward<M>(map).entries(); };

        template<typename M>
        concept LendsSelection = requires(M&& map) { std::forward<M>(map).select(1, kAll); };

        template<typename M>
        concept LendsFilter = requires(M&& map) { std::forward<M>(map).where(&is_long); };

        template<typename M, typename F = decltype(&number_of)>
        concept WeightedBy = requires(M&& map, const F& coefficient_of) { dot(coefficient_of, std::forward<M>(map)); };

        // Nothing borrowed is taken from a temporary map.
        template<typename M>
        concept LendsAnything = LendsKeys<M> || LendsEntries<M> || LendsSelection<M> || LendsFilter<M> || WeightedBy<M>;

        using ArcMap = Keyed<Variable, Arc>;

        static_assert(LendsKeys<const ArcMap&> && LendsEntries<ArcMap&> && LendsSelection<const ArcMap&>);
        static_assert(LendsFilter<ArcMap&> && WeightedBy<const ArcMap&> && WeightedBy<ArcMap&>);
        static_assert(!LendsAnything<ArcMap> && !LendsAnything<ArcMap&&> && !LendsAnything<const ArcMap&&>);

        // A map of constraints is no expression, and is not weighted.
        static_assert(LendsKeys<const Keyed<ConstraintId, Arc>&> && LendsSelection<const Keyed<ConstraintId, Arc>&>);
        static_assert(!WeightedBy<const Keyed<ConstraintId, Arc>&>);

        // The coefficient of a key comes from a function of that key that gives a number, and from nothing else.
        static_assert(!WeightedBy<const ArcMap&, double (*)(const Route&)>);
        static_assert(!WeightedBy<const ArcMap&, bool (*)(const Arc&)>);
        static_assert(!WeightedBy<const ArcMap&, std::string (*)(const Arc&)>);
        static_assert(WeightedBy<const ArcMap&, std::int32_t (*)(const Arc&)>);

        // Whether a map has a member `sum` or `dot`. It has neither: a map is summed and weighted by the free
        // functions, `sum(map.select(kAll, 2))` and `dot(cost_of, map)`, as every range is.
        template<typename M>
        concept HasMemberSum = requires(const M& map) { map.sum(); };

        template<typename M>
        concept HasMemberDot = requires(const M& map) { map.dot(&number_of); };

        static_assert(!HasMemberSum<ArcMap> && !HasMemberDot<ArcMap>);

        // Whether `map.select(patterns...)` is an expression.
        template<typename M, typename... Patterns>
        concept SelectedBy = requires(const M& map, Patterns... patterns) { map.select(patterns...); };

        // One pattern per element of a key in parts, each a value of the element's type or `kAll`.
        static_assert(SelectedBy<ArcMap, int, All> && SelectedBy<ArcMap, All, All> && SelectedBy<ArcMap, int, int>);
        static_assert(!SelectedBy<ArcMap, int> && !SelectedBy<ArcMap, int, int, int>);
        static_assert(!SelectedBy<ArcMap, std::string, All>);
        // A key that is not in parts is not selected; it is filtered by `where`.
        static_assert(!SelectedBy<Keyed<Variable, Route>, int, All> && !SelectedBy<Keyed<Variable, int>, int>);

        // Whether `map[parts...]` is an expression.
        template<typename M, typename... Parts>
        concept LookedUpBy = requires(const M& map, Parts... parts) { map[parts...]; };

        static_assert(LookedUpBy<ArcMap, Arc> && LookedUpBy<ArcMap, int, int> &&
                      LookedUpBy<Keyed<Variable, Route>, Route>);
        static_assert(!LookedUpBy<ArcMap, int> && !LookedUpBy<ArcMap, int, int, int>);
        static_assert(!LookedUpBy<ArcMap, std::string, int>);
        // The parts form is for a key in parts alone: a struct of the caller's is looked up whole.
        static_assert(!LookedUpBy<Keyed<Variable, Route>, int, int>);
        // A `std::string` key is looked up by a view or a literal as well, and an integer key by any integer.
        static_assert(LookedUpBy<Keyed<Variable, std::string>, std::string_view> &&
                      LookedUpBy<Keyed<Variable, std::string>, const char*>);
        static_assert(!LookedUpBy<Keyed<Variable, std::string>, int> && !LookedUpBy<Keyed<Variable, Route>, int>);

        // A pattern of an integer element is an integer of any standard type, and nothing else.
        static_assert(SelectedBy<ArcMap, std::size_t, All> && SelectedBy<ArcMap, All, std::int8_t>);
        static_assert(!SelectedBy<ArcMap, bool, All> && !SelectedBy<ArcMap, char, All> &&
                      !SelectedBy<ArcMap, double, All>);

        // A selection, of a pattern or of a predicate, is a forward view walked while `const`, and not borrowed: its
        // iterators read the matcher it holds.
        using PatternSelection = decltype(std::declval<const ArcMap&>().select(1, kAll));
        using FilterSelection = decltype(std::declval<const ArcMap&>().where(&is_long));
        static_assert(std::ranges::forward_range<const PatternSelection> && std::ranges::view<PatternSelection>);
        static_assert(std::ranges::forward_range<const FilterSelection> && std::ranges::view<FilterSelection>);
        static_assert(!std::ranges::borrowed_range<PatternSelection> && !std::ranges::borrowed_range<FilterSelection>);
        static_assert(!std::ranges::sized_range<PatternSelection>);

        TEST(KeyedTest, AMapIsItsHandlesInTheOrderOfItsKeys)
        {
            const ArcMap map = arcs_of_3_by_4();

            EXPECT_EQ(map.size(), std::size_t{12});
            EXPECT_FALSE(map.empty());
            EXPECT_THAT(id_values_of(map), ElementsAre(50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61));
            EXPECT_EQ(std::ranges::size(map), std::size_t{12});
            EXPECT_EQ(map.keys().front(), (Arc{0, 0}));
            EXPECT_EQ(map.keys().back(), (Arc{2, 3}));
        }

        TEST(KeyedTest, TheWalkIsTheOrderOfTheKeysAndNotOfTheHashTable)
        {
            std::vector<std::string> names;
            names.reserve(24);
            for (int number = 0; number < 24; ++number)
            {
                names.push_back("customer " + std::to_string(number));
            }

            // The order a hash table walks the same keys in, which Abseil seeds per process.
            absl::flat_hash_map<std::string, int> table;
            for (const std::string& name : names)
            {
                table.emplace(name, 0);
            }
            std::vector<std::string> table_order;
            for (const auto& [name, unused] : table)
            {
                table_order.push_back(name);
            }
            ASSERT_NE(table_order, names) << "the keys should be walked by the hash table in another order";

            const Keyed<Variable, std::string> map(IdBlock<VariableId>(VariableId{0}, names.size()), names);

            EXPECT_THAT(map.keys(), ElementsAreArray(names));
            std::vector<std::size_t> expected(names.size());
            for (std::size_t place = 0; place < expected.size(); ++place)
            {
                expected[place] = place;
            }
            EXPECT_EQ(id_values_of(map), expected);
            std::vector<std::string> entry_order;
            for (const auto& [key, handle] : map.entries())
            {
                entry_order.push_back(key);
            }
            EXPECT_EQ(entry_order, names);
        }

        TEST(KeyedTest, AKeyGivesTheHandleAtItsPlace)
        {
            const ArcMap map = arcs_of_3_by_4();

            EXPECT_EQ((map[Arc{0, 0}].id()), VariableId{50});
            EXPECT_EQ((map[Arc{1, 2}].id()), VariableId{56});
            EXPECT_EQ((map[2, 3].id()), VariableId{61});
            EXPECT_EQ((map[1, 0].id()), VariableId{54});
        }

        TEST(KeyedTest, AKeyOfTheCallersOwnIsLookedUpWhole)
        {
            const std::vector<Route> routes = {Route{.depot = 4, .customer = 1}, Route{.depot = 2, .customer = 9}};
            const Keyed<ConstraintId, Route> map(IdBlock<ConstraintId>(ConstraintId{3}, 2), routes);

            EXPECT_EQ((map[Route{.depot = 2, .customer = 9}]), ConstraintId{4});
            EXPECT_EQ((map[Route{.depot = 4, .customer = 1}]), ConstraintId{3});
        }

        TEST(KeyedTest, FindGivesTheHandleOfAKeyAndNothingOfAnAbsentOne)
        {
            const ArcMap map = arcs_of_3_by_4();

            const std::optional<Variable> present = map.find(Arc{2, 1});
            ASSERT_TRUE(present.has_value());
            EXPECT_EQ(present.value_or(Variable()).id(), VariableId{59});
            EXPECT_FALSE(map.find(Arc{3, 0}).has_value());
            EXPECT_FALSE(map.find(Arc{0, -1}).has_value());
            EXPECT_TRUE(map.contains(Arc{0, 3}));
            EXPECT_FALSE(map.contains(Arc{0, 4}));
        }

        TEST(KeyedTest, TheEntriesAreEachKeyAndItsHandle)
        {
            const ArcMap map = arcs_of_3_by_4();

            std::vector<Arc> keys;
            std::vector<std::size_t> ids;
            for (const KeyedEntry<Variable, Arc>& entry : map.entries())
            {
                keys.push_back(entry.key);
                ids.push_back(entry.handle.id().value());
            }

            EXPECT_THAT(keys, ElementsAreArray(map.keys()));
            EXPECT_EQ(ids, id_values_of(map));
            EXPECT_EQ(map.entries().size(), std::size_t{12});
            EXPECT_EQ(&map.entries()[5].key, &map.keys()[5]);
        }

        TEST(KeyedTest, ASelectionIsTheHandlesWhoseKeysMatchInTheOrderOfTheKeys)
        {
            const ArcMap map = arcs_of_3_by_4();

            // The same, filtered by hand.
            std::vector<std::size_t> from_one;
            std::vector<std::size_t> to_two;
            for (const auto& [key, handle] : map.entries())
            {
                if (std::get<0>(key) == 1)
                {
                    from_one.push_back(handle.id().value());
                }
                if (std::get<1>(key) == 2)
                {
                    to_two.push_back(handle.id().value());
                }
            }

            EXPECT_EQ(id_values_of(map.select(1, kAll)), from_one);
            EXPECT_EQ(id_values_of(map.select(kAll, 2)), to_two);
            EXPECT_THAT(id_values_of(map.select(kAll, 2)), ElementsAre(52, 56, 60));
            EXPECT_THAT(id_values_of(map.select(2, 0)), ElementsAre(58));
            EXPECT_EQ(id_values_of(map.select(kAll, kAll)), id_values_of(map));
            EXPECT_THAT(id_values_of(map.select(7, kAll)), IsEmpty());
        }

        TEST(KeyedTest, ASelectionIsWalkedWhileConstAndMoreThanOnce)
        {
            const ArcMap map = arcs_of_3_by_4();
            const auto selection = map.select(kAll, 3);

            EXPECT_THAT(id_values_of(selection), ElementsAre(53, 57, 61));
            EXPECT_THAT(id_values_of(selection), ElementsAre(53, 57, 61));
            EXPECT_EQ(std::ranges::distance(selection), 3);
            auto iterator = selection.begin();
            const auto before = iterator++;
            EXPECT_EQ((*before).id(), VariableId{53});
            EXPECT_EQ((*iterator).id(), VariableId{57});
            EXPECT_NE(before, iterator);
            EXPECT_EQ(std::ranges::next(iterator, 2), std::default_sentinel);
        }

        TEST(KeyedTest, AnUnsignedLoopVariableSelectsInSignedKeys)
        {
            const std::vector<Arc> arcs = {Arc{-1, 0}, Arc{0, 1}, Arc{1, 2}, Arc{0, -1}};
            const ArcMap map(IdBlock<VariableId>(VariableId{0}, arcs.size()), arcs);

            std::vector<std::size_t> from_zero;
            for (std::size_t from = 0; from < 1; ++from)
            {
                from_zero = id_values_of(map.select(from, kAll));
            }
            const std::size_t largest = ~std::size_t{0};

            EXPECT_THAT(from_zero, ElementsAre(1, 3));
            // The largest `std::size_t` selects no key `-1`, as a conversion would make it.
            EXPECT_THAT(id_values_of(map.select(largest, kAll)), IsEmpty());
            EXPECT_THAT(id_values_of(map.select(kAll, -1)), ElementsAre(3));
        }

        TEST(KeyedTest, ASelectionCopiedOrAssignedKeepsItsOwnMatcher)
        {
            const ArcMap map = arcs_of_3_by_4();
            // The first end of the arc at place 4, 1, held by a lambda that cannot be assigned.
            const int first_end = std::get<0>(map.keys()[4]);
            const auto is_from = [first_end](const Arc& arc)
            {
                return std::get<0>(arc) == first_end;
            };
            auto from = map.where(is_from);
            const auto copy = from;
            from = map.where(is_from);

            EXPECT_THAT(id_values_of(copy), ElementsAre(54, 55, 56, 57));
            EXPECT_THAT(id_values_of(from), ElementsAre(54, 55, 56, 57));
        }

        TEST(KeyedTest, WhereIsTheHandlesWhoseKeysSatisfyThePredicate)
        {
            const ArcMap map = arcs_of_3_by_4();

            std::vector<std::size_t> expected;
            for (const auto& [key, handle] : map.entries())
            {
                if (is_long(key))
                {
                    expected.push_back(handle.id().value());
                }
            }

            EXPECT_EQ(id_values_of(map.where(&is_long)), expected);
            EXPECT_THAT(id_values_of(map.where(&is_long)), ElementsAre(52, 53, 57, 58));
            // The first end of the last arc, 2.
            const int wanted = std::get<0>(map.keys().back());
            EXPECT_THAT(id_values_of(map.where(
                            [wanted](const Arc& arc)
            {
                return std::get<0>(arc) == wanted;
            })),
                        ElementsAre(58, 59, 60, 61));
        }

        TEST(KeyedTest, TheSumOfAMapOrASelectionIsTheSumOfItsHandles)
        {
            const ArcMap map = arcs_of_3_by_4();

            EXPECT_EQ(terms_of(hylix::sum(map)).terms.size(), std::size_t{12});
            EXPECT_EQ(terms_of(hylix::sum(map.select(1, kAll))).terms.size(), std::size_t{4});
            EXPECT_EQ(terms_of(hylix::sum(map.select(kAll, 2))).terms.at(1).variable, VariableId{56});
        }

        TEST(KeyedTest, TheDotOfAMapWeighsEachHandleByTheNumberOfItsKey)
        {
            const ArcMap map = arcs_of_3_by_4();

            EXPECT_EQ(terms_of(dot(&number_of, map)),
                      terms_of(hylix::dot(map.keys() | std::views::transform(&number_of), map)));
            EXPECT_EQ(terms_of(dot(&number_of, map)).terms.at(6).coefficient, 12.0);
            EXPECT_EQ(terms_of(dot(&number_of, map)).terms.at(6).variable, VariableId{56});
            const double scale = 0.5;
            EXPECT_EQ(terms_of(dot(
                                   [scale](const Arc& arc)
            {
                return scale * number_of(arc);
            }, map))
                          .terms.at(11)
                          .coefficient,
                      11.5);
        }

        TEST(KeyedTest, ADefaultMapIsEmpty)
        {
            const Keyed<BinaryVariable, std::string> map;

            EXPECT_TRUE(map.empty());
            EXPECT_EQ(map.size(), std::size_t{0});
            EXPECT_EQ(map.begin(), map.end());
            EXPECT_THAT(id_values_of(map), IsEmpty());
            EXPECT_THAT(map.keys(), IsEmpty());
            EXPECT_EQ(map.entries().begin(), map.entries().end());
            EXPECT_FALSE(map.contains("anything"));
            EXPECT_FALSE(map.find("anything").has_value());
        }

        TEST(KeyedTest, ACopyOfAMapIsAMapOfItsOwn)
        {
            ArcMap copy;
            {
                const ArcMap map = arcs_of_3_by_4();
                copy = map;
            }

            EXPECT_EQ((copy[1, 1].id()), VariableId{55});
            EXPECT_THAT(id_values_of(copy.select(kAll, 0)), ElementsAre(50, 54, 58));
        }

        TEST(KeyedTest, MakingAMapOfASizedRangeAllocatesTheKeysAndTheTableOnce)
        {
            const std::vector<int> keys = {7, 3, 9, 1, 4, 8, 2, 6};

            const Allocations before = allocations_on_this_thread();
            const Keyed<Variable, int> map(IdBlock<VariableId>(VariableId{0}, keys.size()), keys);
            const Allocations after = allocations_on_this_thread();

            EXPECT_EQ((after - before).blocks, std::uint64_t{2});
            EXPECT_EQ(map[9].id(), VariableId{2});
        }

        TEST(KeyedTest, ReadingAMapAllocatesNothing)
        {
            const ArcMap map = arcs_of_3_by_4();

            const Allocations before = allocations_on_this_thread();
            const Variable variable = map[2, 2];
            const std::optional<Variable> found = map.find(Arc{0, 1});
            const auto selection = map.select(kAll, 1);
            const std::ptrdiff_t selected = std::ranges::distance(selection);
            const auto sum = hylix::sum(map.select(2, kAll));
            const auto weighted = dot(&number_of, map);
            const Allocations after = allocations_on_this_thread();

            EXPECT_EQ(after - before, Allocations{});
            EXPECT_EQ(variable.id(), VariableId{60});
            EXPECT_TRUE(found.has_value());
            EXPECT_EQ(selected, 3);
            EXPECT_EQ(terms_of(sum).terms.size(), std::size_t{4});
            EXPECT_EQ(terms_of(weighted).terms.size(), std::size_t{12});
        }

        TEST(KeyedTest, AMapMovedFromIsEmptyAndCanBeUsedAgain)
        {
            ArcMap source = arcs_of_3_by_4();

            const ArcMap moved(std::move(source));

            // NOLINTBEGIN(bugprone-use-after-move): a map moved from is empty, as its doc says, and this reads it.
            EXPECT_EQ(source.size(), std::size_t{0});
            EXPECT_TRUE(source.empty());
            EXPECT_EQ(source.begin(), source.end());
            EXPECT_THAT(source.keys(), IsEmpty());
            EXPECT_FALSE(source.find(Arc{0, 0}).has_value());
            EXPECT_FALSE(source.contains(Arc{0, 0}));
            EXPECT_THAT(id_values_of(source.select(kAll, kAll)), IsEmpty());
            // NOLINTEND(bugprone-use-after-move)
            EXPECT_EQ((moved[2, 3].id()), VariableId{61});

            source = arcs_of_3_by_4();
            EXPECT_EQ((source[1, 1].id()), VariableId{55});
        }

        TEST(KeyedTest, AMapMoveAssignedFromIsEmptyAndAMapMovedToItselfIsKept)
        {
            ArcMap source = arcs_of_3_by_4();
            ArcMap target;

            target = std::move(source);

            // NOLINTNEXTLINE(bugprone-use-after-move): a map moved from is empty, as its doc says, and this reads it.
            EXPECT_EQ(source.size(), std::size_t{0});
            EXPECT_FALSE(source.contains(Arc{2, 2}));
            EXPECT_EQ((target[2, 2].id()), VariableId{60});

            ArcMap& same = target;
            target = std::move(same);
            EXPECT_EQ(target.size(), std::size_t{12});
            EXPECT_EQ((target[2, 2].id()), VariableId{60});
            EXPECT_TRUE(target.contains(Arc{0, 3}));
        }

        TEST(KeyedTest, ALiteralOrAViewLooksUpAStringKeyWithoutAllocating)
        {
            const std::vector<std::string> names = {"a depot whose name passes any short string", "a second depot"};
            const Keyed<Variable, std::string> map(IdBlock<VariableId>(VariableId{7}, names.size()), names);
            const std::string_view second = "a second depot";

            const Allocations before = allocations_on_this_thread();
            const Variable first = map["a depot whose name passes any short string"];
            const std::optional<Variable> found = map.find(second);
            const bool present = map.contains("a second depot");
            const bool absent = map.contains(std::string_view("a third depot whose name passes any short string"));
            const Allocations after = allocations_on_this_thread();

            EXPECT_EQ(after - before, Allocations{});
            EXPECT_EQ(first.id(), VariableId{7});
            EXPECT_EQ(found.value_or(Variable()).id(), VariableId{8});
            EXPECT_TRUE(present);
            EXPECT_FALSE(absent);
        }

        TEST(KeyedTest, KeysGivenAsAnRvalueContainerAreMovedIn)
        {
            // Keys too long to be held within a string, so that each copy is an allocation of its own.
            std::vector<std::string> keys;
            keys.reserve(4);
            for (int number = 0; number < 4; ++number)
            {
                keys.push_back("a key long enough to be held on the heap, number " + std::to_string(number));
            }
            const std::vector<std::string> copied_keys = keys;

            const Allocations before_copy = allocations_on_this_thread();
            const Keyed<Variable, std::string> copied(IdBlock<VariableId>(VariableId{0}, 4), copied_keys);
            const Allocations after_copy = allocations_on_this_thread();
            const Keyed<Variable, std::string> moved(IdBlock<VariableId>(VariableId{0}, 4), std::move(keys));
            const Allocations after_move = allocations_on_this_thread();

            // The vector and the table once each, and a copy of each key in the table; and where the keys are
            // copied, a copy of each in the vector too.
            EXPECT_EQ((after_copy - before_copy).blocks, std::uint64_t{2 + 4 + 4});
            EXPECT_EQ((after_move - after_copy).blocks, std::uint64_t{2 + 4});
            EXPECT_EQ(moved.keys()[3], copied.keys()[3]);
            EXPECT_EQ(copied_keys.size(), std::size_t{4});
        }

// A broken precondition is checked only in a build with assertions. In a build without them it is undefined
// behaviour, so these tests exist in the first alone.
#if HYLIX_ASSERTIONS_ON

        TEST(KeyedDeathTest, AMissingKeyEndsTheProgram)
        {
            const ArcMap map = arcs_of_3_by_4();

            EXPECT_DEATH(static_cast<void>(map[Arc{3, 3}]),
                         "called `Keyed::operator\\[\\]` with a key that is none of the map's 12 keys");
            EXPECT_DEATH(static_cast<void>(map[0, 4]),
                         "called `Keyed::operator\\[\\]` with a key that is none of the map's 12 keys");
        }

        TEST(KeyedDeathTest, DuplicateKeysEndTheProgram)
        {
            const std::vector<std::string> keys = {"a", "b", "c", "b"};

            EXPECT_DEATH(static_cast<void>(Keyed<Variable, std::string>(IdBlock<VariableId>(VariableId{0}, 4), keys)),
                         "called `Keyed::Keyed` with the key at place 3 equal to the key at place 1");
        }

        TEST(KeyedDeathTest, ABlockOfAnotherSizeEndsTheProgram)
        {
            const std::vector<int> keys = {1, 2, 3};

            EXPECT_DEATH(static_cast<void>(Keyed<Variable, int>(IdBlock<VariableId>(VariableId{0}, 4), keys)),
                         "called `Keyed::Keyed` with a block of 4 ids and 3 keys");
        }

        TEST(KeyedDeathTest, ReadingPastTheEndEndsTheProgram)
        {
            const ArcMap map = arcs_of_3_by_4();

            EXPECT_DEATH(static_cast<void>(*map.end()),
                         "called `KeyedHandleReader::read` at place 12, past a map of 12 keys");
            EXPECT_DEATH(static_cast<void>(*map.entries().end()),
                         "called `KeyedEntryReader::read` at place 12, past a map of 12 keys");
            const auto selection = map.select(kAll, 0);
            auto end = std::ranges::next(selection.begin(), 3);
            EXPECT_DEATH(static_cast<void>(*end),
                         "called `SelectionIterator::operator\\*` at place 12, past the last of "
                         "12 keys");
            EXPECT_DEATH(static_cast<void>(++end),
                         "called `SelectionIterator::operator\\+\\+` at place 12, past the "
                         "last of 12 keys");
        }

#endif // HYLIX_ASSERTIONS_ON

    } // namespace
} // namespace hylix
