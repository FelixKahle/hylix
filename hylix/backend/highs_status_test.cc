// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "gtest/gtest.h"
#include "highs/lp_data/HighsStatus.h"

#include "hylix/backend/highs_status.h"
#include "hylix/foundation/attributes.h"

namespace hylix
{
    namespace
    {

        TEST(HighsStatusTest, AnEditAnsweredWithoutAnErrorPasses)
        {
            check_edit_accepted(HighsStatus::kOk);
            check_edit_accepted(HighsStatus::kWarning);
        }

        TEST(HighsStatusTest, AReadAnsweredWithoutAnErrorPasses)
        {
            check_read_answered(HighsStatus::kOk);
            check_read_answered(HighsStatus::kWarning);
        }

        TEST(HighsStatusTest, AQueryIsAnsweredWhereHighsMadeNoError)
        {
            EXPECT_TRUE(is_answered(HighsStatus::kOk));
            EXPECT_TRUE(is_answered(HighsStatus::kWarning));
            EXPECT_FALSE(is_answered(HighsStatus::kError));
        }

#if HYLIX_ASSERTIONS_ON

        TEST(HighsStatusDeathTest, AnEditAnsweredWithAnErrorDies)
        {
            EXPECT_DEATH(check_edit_accepted(HighsStatus::kError),
                         "highs should accept an edit whose data was checked; it answered Error");
        }

        TEST(HighsStatusDeathTest, AReadAnsweredWithAnErrorDies)
        {
            EXPECT_DEATH(check_read_answered(HighsStatus::kError),
                         "highs should answer a read whose arguments were checked; it answered Error");
        }

#endif

    } // namespace
} // namespace hylix
