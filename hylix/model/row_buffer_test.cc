// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <limits>
#include <type_traits>

#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/expression/arithmetic.h"
#include "hylix/expression/term_sink.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/model/row_buffer.h"

namespace hylix
{
    namespace
    {

        using ::testing::ElementsAre;
        using ::testing::FieldsAre;
        using ::testing::IsEmpty;

        static_assert(TermSink<RowBuffer>);
        static_assert(std::is_trivially_copyable_v<BufferedTerm>);

        TEST(RowBufferTest, ANewBufferIsEmpty)
        {
            const RowBuffer buffer;

            EXPECT_THAT(buffer.terms(), IsEmpty());
            EXPECT_EQ(buffer.constant(), 0.0);
        }

        TEST(RowBufferTest, ItKeepsEveryTermInTheOrderGivenAndMergesNothing)
        {
            const Variable x(VariableId{0});
            const Variable y(VariableId{1});
            RowBuffer buffer;

            (x + 2 * y - x + 3).append_to(buffer, 1.0);

            EXPECT_THAT(buffer.terms(),
                        ElementsAre(FieldsAre(VariableId{0}, 1.0), FieldsAre(VariableId{1}, 2.0),
                                    FieldsAre(VariableId{0}, -1.0)));
            EXPECT_EQ(buffer.constant(), 3.0);
        }

        TEST(RowBufferTest, ItChecksNothingItReceives)
        {
            const double infinity = std::numeric_limits<double>::infinity();
            RowBuffer buffer;

            buffer.add_term(VariableId{4}, infinity);
            buffer.add_constant(infinity);

            EXPECT_THAT(buffer.terms(), ElementsAre(FieldsAre(VariableId{4}, infinity)));
            EXPECT_EQ(buffer.constant(), infinity);
        }

        TEST(RowBufferTest, ClearingEmptiesItAndKeepsItsCapacity)
        {
            RowBuffer buffer;
            buffer.add_term(VariableId{0}, 1.0);
            buffer.add_term(VariableId{1}, 1.0);
            buffer.add_constant(5.0);
            const auto* const storage = buffer.terms().data();

            buffer.clear();
            buffer.add_term(VariableId{2}, 7.0);

            EXPECT_THAT(buffer.terms(), ElementsAre(FieldsAre(VariableId{2}, 7.0)));
            EXPECT_EQ(buffer.constant(), 0.0);
            EXPECT_EQ(buffer.terms().data(), storage);
        }

        TEST(RowBufferTest, RestoringAMarkTakesBackWhatWasAppendedAfterIt)
        {
            RowBuffer buffer;
            buffer.add_term(VariableId{0}, 1.0);
            buffer.add_constant(2.0);
            const RowMark mark = buffer.mark();

            buffer.add_term(VariableId{1}, 3.0);
            buffer.add_constant(4.0);
            buffer.restore(mark);

            EXPECT_THAT(buffer.terms(), ElementsAre(FieldsAre(VariableId{0}, 1.0)));
            EXPECT_EQ(buffer.constant(), 2.0);
        }

#if HYLIX_ASSERTIONS_ON

        TEST(RowBufferDeathTest, RestoringAMarkPastTheTermsDies)
        {
            RowBuffer marked;
            marked.add_term(VariableId{0}, 1.0);
            const RowMark mark = marked.mark();
            RowBuffer shorter;

            EXPECT_DEATH(shorter.restore(mark), "called `RowBuffer::restore` with a mark of 1 terms, past the 0 held");
        }

#endif
    } // namespace
} // namespace hylix
