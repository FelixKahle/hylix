// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <array>
#include <cstddef>
#include <span>

#include "gtest/gtest.h"

#include "hylix/collection/keyed.h"
#include "hylix/collection/keyed_readers.h"
#include "hylix/collection/position_iterator.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    namespace
    {

        static_assert(PositionReader<KeyedHandleReader<Variable>> && PositionReader<KeyedHandleReader<ConstraintId>>);
        static_assert(PositionReader<KeyedEntryReader<Variable, int>>);

        TEST(KeyedReadersTest, AHandleReaderReadsTheIdAtEachPlace)
        {
            const KeyedHandleReader<Variable> reader(VariableId{40}, 3);

            EXPECT_EQ(reader.read(0).id(), VariableId{40});
            EXPECT_EQ(reader.read(2).id(), VariableId{42});
        }

        TEST(KeyedReadersTest, AnEntryReaderReadsTheKeyAndTheIdAtEachPlace)
        {
            const std::array<int, 3> keys = {7, 3, 9};
            const KeyedEntryReader<ConstraintId, int> reader(std::span<const int>(keys), ConstraintId{5});

            EXPECT_EQ(&reader.read(1).key, &keys[1]);
            EXPECT_EQ(reader.read(1).handle, ConstraintId{6});
            EXPECT_EQ(reader.read(2).key, 9);
        }

// A broken precondition is checked only in a build with assertions. In a build without them it is undefined
// behaviour, so these tests exist in the first alone.
#if HYLIX_ASSERTIONS_ON

        TEST(KeyedReadersDeathTest, ReadingPastTheLastPlaceEndsTheProgram)
        {
            const std::array<int, 2> keys = {1, 2};
            const KeyedHandleReader<Variable> handles(VariableId{0}, 2);
            const KeyedEntryReader<Variable, int> entries(std::span<const int>(keys), VariableId{0});

            EXPECT_DEATH(static_cast<void>(handles.read(2)),
                         "called `KeyedHandleReader::read` at place 2, past a map of 2 keys");
            EXPECT_DEATH(static_cast<void>(entries.read(2)),
                         "called `KeyedEntryReader::read` at place 2, past a map of 2 keys");
        }

#endif // HYLIX_ASSERTIONS_ON

    } // namespace
} // namespace hylix
