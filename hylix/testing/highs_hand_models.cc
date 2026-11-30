// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The tests that pin what HiGHS does, set up through HiGHS's own calls.

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "gtest/gtest.h"
#include "highs/Highs.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HighsStatus.h"
#include "highs/util/HighsInt.h"

#include "hylix/testing/certificate.h"
#include "hylix/testing/highs_hand_models.h"

namespace hylix::testing
{
    namespace
    {
        // Success where HiGHS answered `status` without an error; a failure naming `call` otherwise.
        ::testing::AssertionResult accepted(const HighsStatus status, const std::string_view call)
        {
            if (status == HighsStatus::kError)
            {
                return ::testing::AssertionFailure() << "highs refused " << call;
            }
            return ::testing::AssertionSuccess();
        }
    } // namespace

    ::testing::AssertionResult make_quiet_and_bounded(Highs& highs, const std::int32_t threads)
    {
        for (const ::testing::AssertionResult& set : {
                 accepted(highs.setOptionValue("output_flag", false), "output_flag"),
                 accepted(highs.setOptionValue("threads", HighsInt{threads}), "threads"),
                 accepted(highs.setOptionValue("time_limit", 10.0), "time_limit"),
                 accepted(highs.setOptionValue("mip_max_nodes", HighsInt{10000}), "mip_max_nodes"),
             })
        {
            if (!set)
            {
                return set;
            }
        }
        return ::testing::AssertionSuccess();
    }

    ::testing::AssertionResult pass_plain(Highs& highs, const PlainModel& plain)
    {
        if (const ::testing::AssertionResult made = make_quiet_and_bounded(highs); !made)
        {
            return made;
        }
        for (std::size_t column = 0; column < plain.columns.size(); ++column)
        {
            const PlainColumn& held = plain.columns[column];
            if (const ::testing::AssertionResult added =
                    accepted(highs.addCol(held.cost, held.lower, held.upper, 0, nullptr, nullptr), "addCol");
                !added)
            {
                return added;
            }
            // Exact: a hand model holds a handful of columns.
            const auto place = static_cast<HighsInt>(column);
            if (held.integer && highs.changeColIntegrality(place, HighsVarType::kInteger) != HighsStatus::kOk)
            {
                return ::testing::AssertionFailure() << "highs refused changeColIntegrality";
            }
        }
        for (const PlainRow& row : plain.rows)
        {
            std::vector<HighsInt> columns;
            std::vector<double> values;
            columns.reserve(row.entries.size());
            values.reserve(row.entries.size());
            for (const PlainEntry& entry : row.entries)
            {
                // Exact: a hand model holds a handful of columns.
                columns.push_back(static_cast<HighsInt>(entry.variable));
                values.push_back(entry.coefficient);
            }
            // Exact: a hand model's row holds a handful of entries.
            const auto length = static_cast<HighsInt>(columns.size());
            if (highs.addRow(row.lower, row.upper, length, columns.data(), values.data()) != HighsStatus::kOk)
            {
                return ::testing::AssertionFailure() << "highs refused addRow";
            }
        }
        return accepted(highs.changeObjectiveSense(plain.maximise ? ObjSense::kMaximize : ObjSense::kMinimize),
                        "changeObjectiveSense");
    }
} // namespace hylix::testing
