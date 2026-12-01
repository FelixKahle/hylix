// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <cstddef>
#include <expected>
#include <format>
#include <functional>
#include <limits>
#include <optional>
#include <ranges>
#include <sstream>
#include <type_traits>
#include <utility>
#include <vector>

#include "absl/hash/hash.h"
#include "absl/strings/str_cat.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/compressed_matrix.h"
#include "hylix/matrix/entry.h"

namespace hylix
{
    namespace
    {
        using ::testing::ElementsAre;
        using ::testing::ElementsAreArray;

        static_assert(std::ranges::random_access_range<CompressedVector<VariableId>>);
        static_assert(std::ranges::sized_range<CompressedVector<VariableId>>);
        static_assert(std::ranges::borrowed_range<CompressedVector<VariableId>>);
        static_assert(std::ranges::view<CompressedVector<ConstraintId>>);
        static_assert(std::same_as<std::ranges::range_value_t<CompressedVector<VariableId>>, Entry<VariableId>>);
        static_assert(
            std::same_as<std::ranges::iterator_t<CompressedVector<VariableId>>, CompressedVectorIterator<VariableId>>);

        static_assert(std::ranges::random_access_range<CompressedRows>);
        static_assert(std::ranges::sized_range<CompressedRows>);
        static_assert(!std::ranges::borrowed_range<CompressedRows>);
        static_assert(!std::ranges::view<CompressedRows>);
        static_assert(std::same_as<std::ranges::range_value_t<CompressedRows>, CompressedVector<VariableId>>);
        static_assert(
            std::same_as<std::ranges::iterator_t<const CompressedColumns>, CompressedVectorsIterator<ConstraintId>>);
        static_assert(std::same_as<CompressedRows, CompressedMatrix<VariableId>>);
        static_assert(std::same_as<CompressedColumns, CompressedMatrix<ConstraintId>>);
        static_assert(std::copyable<CompressedRows> && std::movable<CompressedRows>);

        // A set of rows cannot be handed where a set of columns is asked.
        static_assert(!std::is_convertible_v<CompressedRows, CompressedColumns>);
        static_assert(!std::is_constructible_v<CompressedColumns, CompressedRows>);

        constexpr double kNan = std::numeric_limits<double>::quiet_NaN();
        constexpr double kInfinity = std::numeric_limits<double>::infinity();

        // The ids of `values`, as variables.
        std::vector<VariableId> variables(const std::vector<std::size_t>& values)
        {
            std::vector<VariableId> ids;
            ids.reserve(values.size());
            for (const std::size_t value : values)
            {
                ids.emplace_back(value);
            }
            return ids;
        }

        // The breach `make` refuses rows with.
        MatrixBreach breach_of(std::vector<std::size_t> starts, const std::vector<std::size_t>& indices,
                               std::vector<double> values)
        {
            const std::expected<CompressedRows, MatrixBreach> made =
                CompressedRows::make(std::move(starts), variables(indices), std::move(values));
            EXPECT_FALSE(made.has_value());
            return made.has_value() ? MatrixBreach{} : made.error();
        }

        // Two rows: `x0 + 2 x2` and `3 x1`.
        CompressedRows two_rows()
        {
            std::expected<CompressedRows, MatrixBreach> made =
                CompressedRows::make({0, 2, 3}, variables({0, 2, 1}), {1.0, 2.0, 3.0});
            EXPECT_TRUE(made.has_value());
            return std::move(made).value_or(CompressedRows{});
        }

        TEST(MatrixBreachTest, EqualBreachesHashAlikeAndStdHashHashesAsTheHookDoes)
        {
            const MatrixBreach breach{.rule = MatrixRule::kNoStart, .vector = 1, .entry = 2, .text = "a"};
            const MatrixBreach same{.rule = MatrixRule::kNoStart, .vector = 1, .entry = 2, .text = "a"};
            const MatrixBreach other_rule{.rule = MatrixRule::kStartDecreases, .vector = 1, .entry = 2, .text = "a"};
            const MatrixBreach other_vector{
                .rule = MatrixRule::kNoStart,
                .vector = std::nullopt,
                .entry = 2,
                .text = "a",
            };
            const MatrixBreach other_entry{.rule = MatrixRule::kNoStart, .vector = 1, .entry = 3, .text = "a"};
            const MatrixBreach other_text{.rule = MatrixRule::kNoStart, .vector = 1, .entry = 2, .text = "b"};

            EXPECT_EQ(absl::Hash<MatrixBreach>{}(breach), absl::Hash<MatrixBreach>{}(same));
            EXPECT_NE(absl::Hash<MatrixBreach>{}(breach), absl::Hash<MatrixBreach>{}(other_rule));
            EXPECT_NE(absl::Hash<MatrixBreach>{}(breach), absl::Hash<MatrixBreach>{}(other_vector));
            EXPECT_NE(absl::Hash<MatrixBreach>{}(breach), absl::Hash<MatrixBreach>{}(other_entry));
            EXPECT_NE(absl::Hash<MatrixBreach>{}(breach), absl::Hash<MatrixBreach>{}(other_text));
            EXPECT_EQ(std::hash<MatrixBreach>{}(breach), absl::Hash<MatrixBreach>{}(breach));
        }

        TEST(CompressedMatrixTest, AWellFormedMatrixIsMadeAndReadsBackAsItWasGiven)
        {
            const CompressedRows rows = two_rows();

            EXPECT_EQ(rows.vector_count(), 2U);
            EXPECT_EQ(rows.entry_count(), 3U);
            EXPECT_EQ(rows.size(), 2U);
            EXPECT_THAT(rows.starts(), ElementsAre(0U, 2U, 3U));
            EXPECT_THAT(rows.indices(), ElementsAre(VariableId{0}, VariableId{2}, VariableId{1}));
            EXPECT_THAT(rows.values(), ElementsAre(1.0, 2.0, 3.0));
        }

        TEST(CompressedMatrixTest, EachVectorIsARangeOfItsEntries)
        {
            const CompressedRows rows = two_rows();

            EXPECT_THAT(rows[0],
                        ElementsAre(Entry<VariableId>{VariableId{0}, 1.0}, Entry<VariableId>{VariableId{2}, 2.0}));
            EXPECT_THAT(rows[1], ElementsAre(Entry<VariableId>{VariableId{1}, 3.0}));
            EXPECT_EQ(rows[0][1], (Entry<VariableId>{VariableId{2}, 2.0}));
            EXPECT_THAT(rows[0].indices(), ElementsAre(VariableId{0}, VariableId{2}));
            EXPECT_THAT(rows[0].values(), ElementsAre(1.0, 2.0));
        }

        TEST(CompressedMatrixTest, IsARangeOfItsVectors)
        {
            const CompressedRows rows = two_rows();
            std::vector<std::size_t> sizes;
            for (const CompressedVector<VariableId> row : rows)
            {
                sizes.push_back(row.size());
            }

            EXPECT_THAT(sizes, ElementsAre(2U, 1U));
            EXPECT_EQ(rows.end() - rows.begin(), 2);
        }

        TEST(CompressedMatrixTest, AVectorMayBeEmptyAndAnIndexMayStandInSeveralVectors)
        {
            const std::expected<CompressedRows, MatrixBreach> made =
                CompressedRows::make({0, 1, 1, 2}, variables({4, 4}), {1.0, -1.0});

            ASSERT_TRUE(made.has_value());
            EXPECT_TRUE(made->operator[](1).empty());
            EXPECT_THAT(made->operator[](2), ElementsAre(Entry<VariableId>{VariableId{4}, -1.0}));
        }

        TEST(CompressedMatrixTest, AMatrixOfNoVectorsHasTheOneStartZero)
        {
            const std::expected<CompressedRows, MatrixBreach> made = CompressedRows::make({0}, {}, {});

            ASSERT_TRUE(made.has_value());
            EXPECT_EQ(made->vector_count(), 0U);
            EXPECT_TRUE(made->empty());
            EXPECT_THAT(made->starts(), ElementsAre(0U));
        }

        TEST(CompressedMatrixTest, ADefaultMatrixHasNoVectorsAndTheOneStartZero)
        {
            const CompressedColumns columns;

            EXPECT_EQ(columns.vector_count(), 0U);
            EXPECT_EQ(columns.entry_count(), 0U);
            EXPECT_THAT(columns.starts(), ElementsAre(0U));
            EXPECT_EQ(columns.begin(), columns.end());
        }

        TEST(CompressedMatrixTest, IndicesAndValuesOfDifferentLengthsAreRefused)
        {
            const MatrixBreach breach = breach_of({0, 2}, {0, 1}, {1.0});

            EXPECT_EQ(breach.rule, MatrixRule::kLengthsDiffer);
            EXPECT_EQ(breach.vector, std::nullopt);
            EXPECT_EQ(breach.entry, std::nullopt);
            EXPECT_EQ(breach.text, "2 indices and 1 values are given");
        }

        TEST(CompressedMatrixTest, NoStartIsRefused)
        {
            const MatrixBreach breach = breach_of({}, {}, {});

            EXPECT_EQ(breach.rule, MatrixRule::kNoStart);
            EXPECT_EQ(breach.text, "no start is given; a matrix of no rows has the one start 0");
        }

        TEST(CompressedMatrixTest, AFirstStartThatIsNotZeroIsRefused)
        {
            const MatrixBreach breach = breach_of({1, 2}, {0, 1}, {1.0, 1.0});

            EXPECT_EQ(breach.rule, MatrixRule::kFirstStartNotZero);
            EXPECT_EQ(breach.vector, 0U);
            EXPECT_EQ(breach.text, "row 0 starts at 1, not at 0");
        }

        TEST(CompressedMatrixTest, AStartBeforeTheOneBeforeItIsRefused)
        {
            const MatrixBreach breach = breach_of({0, 2, 1, 3}, {0, 1, 2}, {1.0, 1.0, 1.0});

            EXPECT_EQ(breach.rule, MatrixRule::kStartDecreases);
            EXPECT_EQ(breach.vector, 2U);
            EXPECT_EQ(breach.entry, std::nullopt);
            EXPECT_EQ(breach.text, "row 2 starts at 1, before row 1 starts at 2");
        }

        TEST(CompressedMatrixTest, ALastStartThatIsNotTheCountOfEntriesIsRefused)
        {
            const MatrixBreach short_of = breach_of({0, 1}, {0, 1}, {1.0, 1.0});
            const MatrixBreach past = breach_of({0, 3}, {0, 1}, {1.0, 1.0});

            EXPECT_EQ(short_of.rule, MatrixRule::kEndNotEntryCount);
            EXPECT_EQ(short_of.vector, 0U);
            EXPECT_EQ(short_of.text, "the last row, 0, ends at 1, but 2 entries are given");
            EXPECT_EQ(past.rule, MatrixRule::kEndNotEntryCount);
            EXPECT_EQ(past.text, "the last row, 0, ends at 3, but 2 entries are given");
        }

        TEST(CompressedMatrixTest, StartsGivenForNoVectorWithEntriesAreRefused)
        {
            const MatrixBreach breach = breach_of({0}, {0}, {1.0});

            EXPECT_EQ(breach.rule, MatrixRule::kEndNotEntryCount);
            EXPECT_EQ(breach.vector, std::nullopt);
            EXPECT_EQ(breach.text, "no row is given, but 1 entries are");
        }

        TEST(CompressedMatrixTest, AnIndexTwiceInOneVectorIsRefused)
        {
            const MatrixBreach breach = breach_of({0, 1, 4}, {5, 3, 5, 3}, {1.0, 1.0, 1.0, 1.0});

            EXPECT_EQ(breach.rule, MatrixRule::kIndexTwice);
            EXPECT_EQ(breach.vector, 1U);
            EXPECT_EQ(breach.entry, 3U);
            EXPECT_EQ(breach.text, "row 1 holds variable 3 twice, at entries 1 and 3");
        }

        TEST(CompressedMatrixTest, AValueThatIsNotFiniteIsRefused)
        {
            const MatrixBreach nan = breach_of({0, 2}, {0, 1}, {1.0, kNan});
            const MatrixBreach infinite = breach_of({0, 1, 2}, {0, 1}, {1.0, -kInfinity});

            EXPECT_EQ(nan.rule, MatrixRule::kValueNotFinite);
            EXPECT_EQ(nan.vector, 0U);
            EXPECT_EQ(nan.entry, 1U);
            EXPECT_EQ(nan.text, "row 0 holds variable 1 with the value nan, at entry 1");
            EXPECT_EQ(infinite.rule, MatrixRule::kValueNotFinite);
            EXPECT_EQ(infinite.text, "row 1 holds variable 1 with the value -inf, at entry 1");
        }

        TEST(CompressedMatrixTest, AZeroValueIsRefused)
        {
            const MatrixBreach breach = breach_of({0, 2}, {0, 1}, {1.0, -0.0});

            EXPECT_EQ(breach.rule, MatrixRule::kValueZero);
            EXPECT_EQ(breach.entry, 1U);
            EXPECT_EQ(breach.text, "row 0 holds variable 1 with the value 0, at entry 1");
        }

        TEST(CompressedMatrixTest, TheFirstBreachIsTheOneRefusedWith)
        {
            const MatrixBreach breach = breach_of({0, 3}, {2, 2, 7}, {1.0, 1.0, kNan});

            EXPECT_EQ(breach.rule, MatrixRule::kIndexTwice);
            EXPECT_EQ(breach.entry, 1U);
        }

        TEST(CompressedMatrixTest, AColumnIsNamedAsAColumnOverConstraints)
        {
            const std::expected<CompressedColumns, MatrixBreach> made =
                CompressedColumns::make({0, 2}, {ConstraintId{1}, ConstraintId{1}}, {1.0, 2.0});

            ASSERT_FALSE(made.has_value());
            EXPECT_EQ(made.error().text, "column 0 holds constraint 1 twice, at entries 0 and 1");
        }

        TEST(CompressedMatrixTest, ABreachPrintsItsTextThroughEveryHook)
        {
            const MatrixBreach breach = breach_of({1, 2}, {0, 1}, {1.0, 1.0});
            std::ostringstream stream;
            stream << breach;

            EXPECT_EQ(absl::StrCat(breach), "row 0 starts at 1, not at 0");
            EXPECT_EQ(std::format("{}", breach), "row 0 starts at 1, not at 0");
            EXPECT_EQ(stream.str(), "row 0 starts at 1, not at 0");
        }

        TEST(CompressedMatrixTest, AppendingVectorsBuildsTheMatrix)
        {
            CompressedRows rows;
            rows.reserve(3, 3);
            const std::vector<Entry<VariableId>> first = {{VariableId{0}, 1.0}, {VariableId{2}, 2.0}};
            rows.append(first);
            rows.append(std::vector<Entry<VariableId>>{});
            rows.append(std::vector<Entry<VariableId>>{{VariableId{1}, 3.0}});

            EXPECT_EQ(rows.vector_count(), 3U);
            EXPECT_THAT(rows.starts(), ElementsAre(0U, 2U, 2U, 3U));
            EXPECT_THAT(rows.indices(), ElementsAre(VariableId{0}, VariableId{2}, VariableId{1}));
            EXPECT_THAT(rows.values(), ElementsAre(1.0, 2.0, 3.0));
        }

        TEST(CompressedMatrixTest, AVectorOfAnotherMatrixAndARangeWithNoSizeAreAppended)
        {
            const CompressedRows source = two_rows();
            CompressedRows rows;
            rows.append(source[0]);
            rows.append(source[0] |
                        std::views::filter([](const Entry<VariableId> entry)
            {
                return entry.value > 1.5;
            }));

            EXPECT_THAT(rows.starts(), ElementsAre(0U, 2U, 3U));
            EXPECT_THAT(rows[1], ElementsAre(Entry<VariableId>{VariableId{2}, 2.0}));
        }

        TEST(CompressedMatrixTest, AVectorOfTheMatrixItselfIsAppended)
        {
            CompressedRows rows = two_rows();

            rows.append(rows[0]);
            rows.append(rows[1]);

            EXPECT_THAT(rows.starts(), ElementsAre(0U, 2U, 3U, 5U, 6U));
            EXPECT_THAT(
                rows.indices(),
                ElementsAre(VariableId{0}, VariableId{2}, VariableId{1}, VariableId{0}, VariableId{2}, VariableId{1}));
            EXPECT_THAT(rows.values(), ElementsAre(1.0, 2.0, 3.0, 1.0, 2.0, 3.0));
        }

        TEST(CompressedMatrixTest, TheLastVectorOfTheMatrixAndAnEmptyOneAreAppended)
        {
            CompressedRows rows = two_rows();
            rows.append(std::vector<Entry<VariableId>>{});

            rows.append(rows[2]);
            rows.append(rows[1]);
            rows.append(rows[rows.vector_count() - 1]);

            EXPECT_THAT(rows.starts(), ElementsAre(0U, 2U, 3U, 3U, 3U, 4U, 5U));
            EXPECT_THAT(rows[5], ElementsAre(Entry<VariableId>{VariableId{1}, 3.0}));
        }

        TEST(CompressedMatrixTest, AVectorOfTheMatrixIsAppendedWhileItsArraysGrow)
        {
            const CompressedRows original = two_rows();
            CompressedRows rows = two_rows();

            for (std::size_t copy = 0; copy < 40; ++copy)
            {
                rows.append(rows[copy % rows.vector_count()]);
            }

            ASSERT_EQ(rows.vector_count(), 42U);
            for (std::size_t vector = 0; vector < rows.vector_count(); ++vector)
            {
                EXPECT_THAT(rows[vector], ElementsAreArray(original[vector % 2]));
            }
        }

        TEST(CompressedMatrixTest, AViewOverAVectorOfTheMatrixItselfIsAppended)
        {
            CompressedRows rows = two_rows();

            rows.append(rows[0] |
                        std::views::transform([](const Entry<VariableId> entry)
            {
                return Entry<VariableId>{
                    .id = entry.id,
                    .value = -entry.value,
                };
            }));
            rows.append(rows[1] | std::views::reverse);

            EXPECT_THAT(rows[2],
                        ElementsAre(Entry<VariableId>{VariableId{0}, -1.0}, Entry<VariableId>{VariableId{2}, -2.0}));
            EXPECT_THAT(rows[3], ElementsAre(Entry<VariableId>{VariableId{1}, 3.0}));
        }

        TEST(CompressedMatrixTest, AMatrixMovedFromHasNoVectors)
        {
            CompressedRows rows = two_rows();

            const CompressedRows moved = std::move(rows);

            EXPECT_EQ(moved.vector_count(), 2U);
            // NOLINTNEXTLINE(bugprone-use-after-move): what a moved-from matrix holds is what is tested.
            EXPECT_EQ(rows.vector_count(), 0U);
            EXPECT_THAT(rows.starts(), ElementsAre(0U));
            rows.append(std::vector<Entry<VariableId>>{{VariableId{1}, 1.0}});
            EXPECT_THAT(rows.starts(), ElementsAre(0U, 1U));
        }

        TEST(CompressedMatrixTest, ACopyIsAMatrixOfItsOwn)
        {
            const CompressedRows rows = two_rows();
            CompressedRows copy = rows;

            copy.append(std::vector<Entry<VariableId>>{{VariableId{1}, 1.0}});

            EXPECT_EQ(rows.vector_count(), 2U);
            EXPECT_EQ(copy.vector_count(), 3U);
        }

#if HYLIX_ASSERTIONS_ON

        TEST(CompressedMatrixDeathTest, AppendingAnIndexTwiceDies)
        {
            CompressedRows rows;
            const std::vector<Entry<VariableId>> entries = {{VariableId{4}, 1.0}, {VariableId{4}, 2.0}};

            EXPECT_DEATH(rows.append(entries), "called `CompressedMatrix::append` with variable 4 twice");
        }

        TEST(CompressedMatrixDeathTest, AppendingAZeroDies)
        {
            CompressedRows rows;
            const std::vector<Entry<VariableId>> entries = {{VariableId{4}, 0.0}};

            EXPECT_DEATH(rows.append(entries), "called `CompressedMatrix::append` with the value 0 for variable 4");
        }

        TEST(CompressedMatrixDeathTest, AppendingANanOrAnInfinityDies)
        {
            CompressedColumns columns;
            const std::vector<Entry<ConstraintId>> nan = {{ConstraintId{1}, kNan}};
            const std::vector<Entry<ConstraintId>> infinite = {{ConstraintId{1}, kInfinity}};

            EXPECT_DEATH(columns.append(nan), "called `CompressedMatrix::append` with the value nan for constraint 1");
            EXPECT_DEATH(columns.append(infinite),
                         "called `CompressedMatrix::append` with the value inf for constraint 1");
        }

        TEST(CompressedMatrixDeathTest, ReadingAVectorPastTheLastDies)
        {
            const CompressedRows rows = two_rows();

            EXPECT_DEATH(static_cast<void>(rows[2]),
                         "called `CompressedMatrix::operator\\[\\]` with the vector 2, "
                         "past the 2 of the matrix");
        }

        TEST(CompressedMatrixDeathTest, ReadingAnEntryPastTheLastOfAVectorDies)
        {
            const CompressedRows rows = two_rows();

            EXPECT_DEATH(static_cast<void>(rows[1][1]),
                         "called `CompressedVector::operator\\[\\]` with the entry 1, past the 1 of the vector");
        }

        TEST(CompressedMatrixDeathTest, AVectorOfIndicesAndValuesOfDifferentLengthsDies)
        {
            const std::vector<VariableId> indices = {VariableId{0}};
            const std::vector<double> values = {1.0, 2.0};

            EXPECT_DEATH(static_cast<void>(CompressedVector<VariableId>(indices, values)),
                         "called `CompressedVector::CompressedVector` with 1 indices and 2 values");
        }

#endif
    } // namespace
} // namespace hylix
