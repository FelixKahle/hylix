// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <format>
#include <sstream>

#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/solve/solve_error.h"

namespace hylix
{
    namespace
    {

        TEST(SolveErrorTest, AnErrorPrintsAsASentenceThroughEachWay)
        {
            std::ostringstream stream;
            stream << SolveError::kModelError;

            EXPECT_EQ(absl::StrCat(SolveError::kNoStatus), "highs ended the run with no status");
            EXPECT_EQ(absl::StrCat(SolveError::kLoadError), "highs could not load the model");
            EXPECT_EQ(absl::StrCat(SolveError::kModelError), "highs found the model in error");
            EXPECT_EQ(absl::StrCat(SolveError::kPresolveError), "the presolve of highs failed");
            EXPECT_EQ(absl::StrCat(SolveError::kSolveError), "a solver of highs failed");
            EXPECT_EQ(absl::StrCat(SolveError::kPostsolveError), "the postsolve of highs failed");
            EXPECT_EQ(std::format("{}", SolveError::kMemoryLimit), "highs ran out of memory");
            EXPECT_EQ(stream.str(), "highs found the model in error");
        }

    } // namespace
} // namespace hylix
