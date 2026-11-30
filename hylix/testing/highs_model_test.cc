// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <limits>
#include <optional>

#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include "hylix/constraint/bounds.h"
#include "hylix/constraint/comparison.h"
#include "hylix/expression/arithmetic.h"
#include "hylix/expression/variable.h"
#include "hylix/model/model.h"
#include "hylix/model/objective_sense.h"
#include "hylix/model/variable_spec.h"
#include "hylix/testing/highs_model.h"

namespace hylix::testing
{
    namespace
    {

        using ::testing::ElementsAre;
        using ::testing::IsEmpty;

        TEST(HighsModelTest, AModelIsReadAsHighsHoldsIt)
        {
            Model model("small");
            const Variable x = model.add_variable({.objective = 2.0}, "x");
            const Variable y = model.add_variable({
                .bounds = Bounds::between(-1.0, 3.0),
                .type = VariableType::kInteger,
            });
            model.add_constraint(y + 4 * x >= 1, "floor");
            model.add_constraint(x <= 9);
            model.set_objective_offset(0.5);
            model.set_objective_sense(ObjectiveSense::kMaximize);

            const HighsModel highs = highs_model_of(model);

            const double infinity = std::numeric_limits<double>::infinity();
            EXPECT_EQ(highs.name, "small");
            EXPECT_EQ(highs.sense, ObjectiveSense::kMaximize);
            EXPECT_EQ(highs.offset, 0.5);
            EXPECT_THAT(highs.columns,
                        ElementsAre(
                            HighsColumn{
                                .cost = 2.0,
                                .lower = 0.0,
                                .upper = infinity,
                                .type = VariableType::kContinuous,
                                .name = "x",
                            },
                            HighsColumn{
                                .cost = 0.0,
                                .lower = -1.0,
                                .upper = 3.0,
                                .type = VariableType::kInteger,
                                .name = std::nullopt,
                            }));
            EXPECT_THAT(highs.rows,
                        ElementsAre(
                            HighsRow{
                                .lower = 1.0,
                                .upper = infinity,
                                .entries = {HighsEntry{0, 4.0}, HighsEntry{1, 1.0}},
                                .name = "floor",
                            },
                            HighsRow{
                                .lower = -infinity,
                                .upper = 9.0,
                                .entries = {HighsEntry{0, 1.0}},
                                .name = std::nullopt,
                            }));
        }

        TEST(HighsModelTest, AnEmptyModelHasNoColumnAndNoRow)
        {
            const Model model;

            const HighsModel highs = highs_model_of(model);

            EXPECT_EQ(highs.name, std::nullopt);
            EXPECT_THAT(highs.columns, IsEmpty());
            EXPECT_THAT(highs.rows, IsEmpty());
        }

        TEST(HighsModelTest, AFreshModelHasNoCallbackOfHighs)
        {
            const Model model;

            EXPECT_FALSE(has_highs_callback(model));
        }

    } // namespace
} // namespace hylix::testing
