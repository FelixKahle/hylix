// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// What building a model costs, by each way of writing its rows. The work is fixed: 200000 rows of 8 terms each, over
// 8000 variables held as an array of 1000 groups of 8. Row `r` is
//
//     1 x[g, 0] + 2 x[g, 1] + ... + 8 x[g, 7]  <=  1 + r mod 7,    g = r mod 1000
//
// and it is built six ways, each into a new model whose variables are already there:
//
// - by HiGHS itself, called by hand with no library between: one `Highs::addRow` a row, from arrays the loop fills.
//   This is what the three ways that add a row at a time are read against: HiGHS copies each row it is handed into
//   vectors of its own, so every `addRow` asks the heap, whoever calls it;
// - an inline expression, its eight terms written out, one `add_constraint` a row;
// - a `LinExpr` kept by the program, cleared and filled with `+=` for each row, one `add_constraint` a row;
// - `dot` of the weights and a slice of the array, one `add_constraint` a row;
// - the same `dot`, as the projection of one `add_constraints` over all rows;
// - `Model::from_rows`, from compressed arrays the program already has: the whole model in one call, variables
//   included. This is the fastest way into HiGHS and the bar the others are read against.
//
// Each way is run five times. The program prints, per way, the least and the middle time of the five, and the
// blocks and bytes one run asks of the heap: the library's own and HiGHS's together, since both allocate on the
// calling thread. A way that allocates per row shows as a count of blocks that is a multiple of the count of rows.
//
// Every model built is read back, and the program exits with 1 where two ways gave different models: the count of
// rows, the count of entries, and the sum over the entries of coefficient times one more than the variable's id.
//
// An argument, where one is given, is the count of rows in place of 200000: the test of the build runs the program
// small, to hold that it runs and that the six ways agree. The numbers that are recorded are those of the program
// run without an argument, in a release build.

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <expected>
#include <iomanip>
#include <iostream>
#include <optional>
#include <ranges>
#include <ratio>
#include <span>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

#include "highs/Highs.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HighsLp.h"
#include "highs/lp_data/HighsStatus.h"
#include "highs/util/HighsInt.h"
#include "highs/util/HighsSparseMatrix.h"

#include "hylix/hylix.h"
#include "hylix/testing/counting_new.h"

namespace
{
    // The count of rows where no argument gives one.
    constexpr std::size_t kRows = 200'000;
    // The terms of each row, and the variables of each group.
    constexpr std::size_t kTerms = 8;
    // The groups of variables; row `r` is over group `r mod kGroups`.
    constexpr std::size_t kGroups = 1000;
    // How often each way is run.
    constexpr std::size_t kRuns = 5;
    // The coefficient of each term of a row, by its place in the row.
    constexpr std::array<double, kTerms> kWeights = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0};

    // The group of variables row `row` is over.
    constexpr std::size_t group_of(const std::size_t row)
    {
        return row % kGroups;
    }

    // The upper bound of row `row`.
    constexpr double bound_of(const std::size_t row)
    {
        // Exact: below 7.
        return 1.0 + static_cast<double>(row % 7);
    }

    // What a model holds, as far as two ways of building it must agree.
    struct Content
    {
        // The count of its rows.
        std::size_t rows = 0;
        // The count of its entries.
        std::size_t entries = 0;
        // The sum over its entries of the coefficient times one more than the id of the variable.
        double weighted_ids = 0.0;

        friend bool operator==(const Content&, const Content&) = default;
    };

    // The content of `model`, read from HiGHS's own arrays.
    Content content_of(hylix::Model& model)
    {
        const hylix::RowwiseMatrix by_row = model.rowwise();
        Content content{
            .rows = model.constraint_count(),
            .entries = by_row.nonzero_count(),
        };
        for (const hylix::ConstraintId constraint : model.constraints())
        {
            for (const hylix::Entry<hylix::VariableId> entry : by_row[constraint])
            {
                // Exact: an id of this model lies below 8000.
                content.weighted_ids += entry.value * static_cast<double>(entry.id.value() + 1);
            }
        }
        return content;
    }

    // One run of one way: how long it took, what it asked of the heap, and what it built.
    struct Run
    {
        std::chrono::nanoseconds time{0};
        hylix::testing::Allocations allocations;
        Content content;
    };

    // A model that logs nothing, so that no run writes a line.
    hylix::Model quiet_model()
    {
        hylix::Model model;
        model.set(hylix::LogSettings::kOutput, false);
        return model;
    }

    // Runs `add_rows` on a new model that holds the variables, timing and counting that call alone.
    template<typename AddRows>
        requires(std::invocable<AddRows&, hylix::Model&, const hylix::VariableArray<2>&>)
    Run run_on_variables(AddRows add_rows)
    {
        hylix::Model model = quiet_model();
        const hylix::VariableArray<2> x = model.add_variables(hylix::Extents{kGroups, kTerms});

        const hylix::testing::Allocations before = hylix::testing::allocations_on_this_thread();
        const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        add_rows(model, x);
        const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now();
        const hylix::testing::Allocations after = hylix::testing::allocations_on_this_thread();

        return Run{
            .time = end - start,
            .allocations = after - before,
            .content = content_of(model),
        };
    }

    // The content of the model `highs` holds, whichever way its matrix is turned.
    Content content_of(const Highs& highs)
    {
        const HighsSparseMatrix& matrix = highs.getLp().a_matrix_;
        // Exact: the counts of a model are not negative.
        Content content{
            .rows = static_cast<std::size_t>(highs.getNumRow()),
            .entries = static_cast<std::size_t>(highs.getNumNz()),
        };
        if (!matrix.isColwise())
        {
            for (std::size_t entry = 0; entry < content.entries; ++entry)
            {
                content.weighted_ids += matrix.value_[entry] * static_cast<double>(matrix.index_[entry] + 1);
            }
            return content;
        }
        for (std::size_t column = 0; column < kGroups * kTerms; ++column)
        {
            // Exact: the starts of a matrix are not negative and rise.
            const auto first = static_cast<std::size_t>(matrix.start_[column]);
            const auto end = static_cast<std::size_t>(matrix.start_[column + 1]);
            for (std::size_t entry = first; entry < end; ++entry)
            {
                content.weighted_ids += matrix.value_[entry] * static_cast<double>(column + 1);
            }
        }
        return content;
    }

    Run by_highs_itself(const std::size_t rows)
    {
        Highs highs;
        bool accepted = highs.setOptionValue("output_flag", false) == HighsStatus::kOk;
        const std::vector<double> costs(kGroups * kTerms, 0.0);
        const std::vector<double> lower(kGroups * kTerms, 0.0);
        const std::vector<double> upper(kGroups * kTerms, kHighsInf);
        // Exact: 8000.
        accepted = highs.addCols(static_cast<HighsInt>(kGroups * kTerms), costs.data(), lower.data(), upper.data(), 0,
                                 nullptr, nullptr, nullptr) == HighsStatus::kOk &&
            accepted;

        const hylix::testing::Allocations before = hylix::testing::allocations_on_this_thread();
        const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        std::array<HighsInt, kTerms> columns{};
        for (std::size_t row = 0; row < rows; ++row)
        {
            for (std::size_t term = 0; term < kTerms; ++term)
            {
                // Exact: below 8000.
                columns[term] = static_cast<HighsInt>(group_of(row) * kTerms + term);
            }
            // Exact: 8.
            accepted = highs.addRow(-kHighsInf, bound_of(row), static_cast<HighsInt>(kTerms), columns.data(),
                                    kWeights.data()) == HighsStatus::kOk &&
                accepted;
        }
        const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now();
        const hylix::testing::Allocations after = hylix::testing::allocations_on_this_thread();

        // A model HiGHS refused a part of is no model to compare: its content is left empty, which agrees with none.
        return Run{
            .time = end - start,
            .allocations = after - before,
            .content = accepted ? content_of(highs) : Content{},
        };
    }

    Run by_inline_expression(const std::size_t rows)
    {
        return run_on_variables([rows](hylix::Model& model, const hylix::VariableArray<2>& x)
        {
            for (std::size_t row = 0; row < rows; ++row)
            {
                const std::size_t group = group_of(row);
                model.add_constraint(kWeights[0] * x[group, 0] + kWeights[1] * x[group, 1] + kWeights[2] * x[group, 2] +
                                         kWeights[3] * x[group, 3] + kWeights[4] * x[group, 4] +
                                         kWeights[5] * x[group, 5] + kWeights[6] * x[group, 6] +
                                         kWeights[7] * x[group, 7] <=
                                     bound_of(row));
            }
        });
    }

    Run by_kept_expression(const std::size_t rows)
    {
        return run_on_variables([rows](hylix::Model& model, const hylix::VariableArray<2>& x)
        {
            hylix::LinExpr gathered;
            for (std::size_t row = 0; row < rows; ++row)
            {
                const std::size_t group = group_of(row);
                gathered.clear();
                for (std::size_t term = 0; term < kTerms; ++term)
                {
                    gathered += kWeights[term] * x[group, term];
                }
                model.add_constraint(gathered <= bound_of(row));
            }
        });
    }

    Run by_weighted_slice(const std::size_t rows)
    {
        return run_on_variables([rows](hylix::Model& model, const hylix::VariableArray<2>& x)
        {
            for (std::size_t row = 0; row < rows; ++row)
            {
                model.add_constraint(hylix::dot(kWeights, x[group_of(row), hylix::kAll]) <= bound_of(row));
            }
        });
    }

    Run by_one_add(const std::size_t rows)
    {
        return run_on_variables([rows](hylix::Model& model, const hylix::VariableArray<2>& x)
        {
            model.add_constraints(std::views::iota(std::size_t{0}, rows), [&x](const std::size_t row)
            {
                return hylix::dot(kWeights, x[group_of(row), hylix::kAll]) <= bound_of(row);
            });
        });
    }

    // The arrays of the rows, as a program that has its matrix already holds them.
    struct RowArrays
    {
        hylix::CompressedRows matrix;
        std::vector<hylix::Bounds> bounds;
        std::vector<hylix::VariableSpec> variables;
    };

    // The arrays of `rows` rows, or nothing where the matrix they make is refused, which no count of rows does.
    std::optional<RowArrays> arrays_of(const std::size_t rows)
    {
        std::vector<std::size_t> starts;
        std::vector<hylix::VariableId> ids;
        std::vector<double> values;
        std::vector<hylix::Bounds> bounds;
        starts.reserve(rows + 1);
        ids.reserve(rows * kTerms);
        values.reserve(rows * kTerms);
        bounds.reserve(rows);
        for (std::size_t row = 0; row < rows; ++row)
        {
            starts.push_back(row * kTerms);
            for (std::size_t term = 0; term < kTerms; ++term)
            {
                // The variable at `[group, term]` of an array of `kGroups` by `kTerms`, which a new model numbers
                // row by row from 0.
                ids.emplace_back(group_of(row) * kTerms + term);
                values.push_back(kWeights[term]);
            }
            bounds.push_back(hylix::Bounds::at_most(bound_of(row)));
        }
        starts.push_back(rows * kTerms);

        std::expected<hylix::CompressedRows, hylix::MatrixBreach> matrix =
            hylix::CompressedRows::make(std::move(starts), std::move(ids), std::move(values));
        if (!matrix)
        {
            std::cerr << "the arrays of the rows should be a matrix: " << matrix.error() << '\n';
            return std::nullopt;
        }
        return RowArrays{
            .matrix = std::move(*matrix),
            .bounds = std::move(bounds),
            .variables = std::vector<hylix::VariableSpec>(kGroups * kTerms),
        };
    }

    Run by_arrays(const RowArrays& arrays)
    {
        hylix::Model quiet = quiet_model();

        const hylix::testing::Allocations before = hylix::testing::allocations_on_this_thread();
        const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        hylix::Model model = hylix::Model::from_rows(arrays.matrix, arrays.bounds, arrays.variables,
                                                     hylix::ObjectiveSense::kMinimize, 0.0, std::move(quiet));
        const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now();
        const hylix::testing::Allocations after = hylix::testing::allocations_on_this_thread();

        return Run{
            .time = end - start,
            .allocations = after - before,
            .content = content_of(model),
        };
    }

    // What the runs of one way came to.
    struct Measured
    {
        // The least and the middle time of the runs.
        std::chrono::nanoseconds least{0};
        std::chrono::nanoseconds middle{0};
        // What the last run asked of the heap.
        hylix::testing::Allocations allocations;
        // What the last run built.
        Content content;
    };

    // `kRuns` runs of `way`.
    template<typename Way>
        requires(std::is_invocable_r_v<Run, Way&>)
    Measured measure(Way way)
    {
        std::array<std::chrono::nanoseconds, kRuns> times{};
        Run last;
        for (std::chrono::nanoseconds& time : times)
        {
            last = way();
            time = last.time;
        }
        std::ranges::sort(times);
        return Measured{
            .least = times.front(),
            .middle = times[kRuns / 2],
            .allocations = last.allocations,
            .content = last.content,
        };
    }

    // A way of building the rows, by the name it is printed under, and what its runs came to.
    struct MeasuredWay
    {
        std::string_view name;
        Measured measured;
    };

    double milliseconds(const std::chrono::nanoseconds time)
    {
        return std::chrono::duration<double, std::milli>(time).count();
    }

    void print(const MeasuredWay& way)
    {
        const Measured& measured = way.measured;
        std::cout << std::left << std::setw(34) << way.name << std::right << std::fixed << std::setprecision(1)
                  << std::setw(10) << milliseconds(measured.least) << std::setw(10) << milliseconds(measured.middle)
                  << std::setw(10) << measured.allocations.blocks << std::setw(14) << measured.allocations.bytes
                  << '\n';
    }

    // The count of rows `argument` names, or nothing where it names none above 0.
    std::optional<std::size_t> rows_of(const std::string_view argument)
    {
        std::size_t rows = 0;
        const std::from_chars_result read = std::from_chars(argument.data(), argument.data() + argument.size(), rows);
        if (read.ec != std::errc{} || read.ptr != argument.data() + argument.size() || rows == 0)
        {
            return std::nullopt;
        }
        return rows;
    }
} // namespace

int main(const int argument_count, const char* const* const arguments)
{
    std::size_t rows = kRows;
    if (argument_count > 1)
    {
        const std::span<const char* const> given(arguments, static_cast<std::size_t>(argument_count));
        const std::optional<std::size_t> asked = rows_of(given[1]);
        if (!asked.has_value())
        {
            std::cerr << "the argument is the count of rows, a whole number above 0\n";
            return 2;
        }
        rows = *asked;
    }

    const std::optional<RowArrays> arrays = arrays_of(rows);
    if (!arrays.has_value())
    {
        return 1;
    }

    const Measured highs_itself = measure([rows]
    {
        return by_highs_itself(rows);
    });
    const Measured inline_expression = measure([rows]
    {
        return by_inline_expression(rows);
    });
    const Measured kept_expression = measure([rows]
    {
        return by_kept_expression(rows);
    });
    const Measured weighted_slice = measure([rows]
    {
        return by_weighted_slice(rows);
    });
    const Measured one_add = measure([rows]
    {
        return by_one_add(rows);
    });
    const Measured from_arrays = measure([&arrays]
    {
        return by_arrays(*arrays);
    });
    const std::array<MeasuredWay, 6> ways = {{
        {.name = "HiGHS itself, addRow by hand", .measured = highs_itself},
        {.name = "inline expression", .measured = inline_expression},
        {.name = "LinExpr filled with +=", .measured = kept_expression},
        {.name = "dot over a slice", .measured = weighted_slice},
        {.name = "dot over a slice, one add", .measured = one_add},
        {.name = "from_rows, arrays at hand", .measured = from_arrays},
    }};

    std::cout << rows << " rows of " << kTerms << " terms over " << kGroups * kTerms << " variables, " << kRuns
              << " runs of each way\n\n";
    std::cout << std::left << std::setw(34) << "way" << std::right << std::setw(10) << "least ms" << std::setw(10)
              << "middle ms" << std::setw(10) << "blocks" << std::setw(14) << "bytes" << '\n';
    bool agree = true;
    for (const MeasuredWay& way : ways)
    {
        print(way);
        agree = agree && way.measured.content == ways.front().measured.content;
    }

    const Content& built = ways.front().measured.content;
    if (!agree || built.rows != rows || built.entries != rows * kTerms)
    {
        std::cerr << "wrong model: every way should build the same " << rows << " rows of " << kTerms << " terms\n";
        return 1;
    }
    return 0;
}
