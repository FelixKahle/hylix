// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// A model's files. The model plans tables x, a whole number at most 3, and chairs y:
//
//     maximise    3x + 2y
//     subject to  x + y   <= 4     capacity
//                 x + 3y  <= 6     labour
//                 0 <= x <= 3, x integer;  y >= 0
//
// With x = 3, y is held to 1 by both rows: 11. With x = 2, y is at most 4/3 and the plan is worth less. The optimum is
// 11. The model is written in the LP format and in the MPS format, both are read back, and both solve to 11.
//
// Then it is given what a format cannot hold, and the write is refused with the reason, and nothing is written: a
// constraint with two finite bounds, which the LP format would write as two constraints; and a name with a space,
// which the MPS format would read back as two words. A file that is not there is refused when it is read.
//
// The files are written in the directory the program runs in, and removed. The LP file is read into a model set up
// quiet; the MPS file is read by the short form, which makes a new model whose log is on, so HiGHS writes its banner
// and a line of its reader to the console: that is what the program prints between its own lines.
//
// It shows `write` and its refusal, `Model::read` of a path alone and into a model whose log is off, the refusal of a
// read, and finding a variable by its name in a model read back.

#include <chrono>
#include <cmath>
#include <expected>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string_view>
#include <system_error>
#include <utility>

#include "hylix/hylix.h"

namespace
{
    constexpr double kOptimum = 11.0;

    bool is_near(const double value, const double expected)
    {
        return std::abs(value - expected) <= 1e-6 * (1.0 + std::abs(expected));
    }

    bool expect(const bool holds, const std::string_view what)
    {
        if (!holds)
        {
            std::cerr << "wrong answer: " << what << '\n';
        }
        return holds;
    }

    // Sets what every model of this program runs under: no log, and limits far above what the model needs.
    void make_quiet(hylix::Model& model)
    {
        model.set(hylix::LogSettings::kOutput, false);
        model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
        model.set(hylix::MipSettings::kNodeLimit, 10'000);
    }

    // Whether `model` solves to the optimum, its tables a whole number among it, and says so.
    bool solves_to_optimum(hylix::Model& model, const std::string_view which)
    {
        const std::optional<hylix::Variable> tables = model.find_variable("tables");
        if (!tables.has_value())
        {
            std::cerr << "wrong answer: the " << which << " should have a variable named tables\n";
            return false;
        }
        const std::expected<hylix::SolveResult, hylix::SolveError> result = model.solve();
        if (!result)
        {
            std::cerr << "the solver failed: " << result.error() << '\n';
            return false;
        }
        const std::optional<hylix::Optimal> optimal = hylix::optimal_of(result->outcome);
        if (!optimal.has_value())
        {
            std::cerr << "wrong answer: the " << which << " has an optimum\n";
            return false;
        }
        std::cout << which << ": " << optimal->solution.objective() << ", with " << optimal->solution[*tables]
                  << " tables\n";
        return expect(is_near(optimal->solution.objective(), kOptimum), "the optimum should be 11") &&
            expect(is_near(optimal->solution[*tables], 3.0), "3 tables should be made");
    }
} // namespace

int main()
{
    hylix::Model model;
    make_quiet(model);
    const hylix::Variable tables =
        model.add_variable({.bounds = hylix::Bounds::between(0, 3), .type = hylix::VariableType::kInteger}, "tables");
    const hylix::Variable chairs = model.add_variable("chairs");
    model.add_constraint(tables + chairs <= 4, "capacity");
    model.add_constraint(tables + 3 * chairs <= 6, "labour");
    model.maximize(3 * tables + 2 * chairs);
    bool correct = solves_to_optimum(model, "the model");

    const std::filesystem::path lp_file = "plan.lp";
    const std::filesystem::path mps_file = "plan.mps";
    for (const std::filesystem::path& path : {lp_file, mps_file})
    {
        const std::expected<void, hylix::WriteError> written = model.write(path);
        if (!written)
        {
            std::cerr << "wrong answer: the model can be written: " << written.error() << '\n';
            return 1;
        }
    }

    hylix::Model quiet;
    make_quiet(quiet);
    std::expected<hylix::Model, hylix::ReadError> from_lp = hylix::Model::read(lp_file, std::move(quiet));
    if (!from_lp)
    {
        std::cerr << "wrong answer: the file just written can be read: " << from_lp.error() << '\n';
        return 1;
    }
    correct = solves_to_optimum(*from_lp, "read back from plan.lp") && correct;

    // Read by the short form, into a new model whose log is on, HiGHS writes its banner and a line of its MPS reader to
    // the console before the program can turn the log off.
    std::expected<hylix::Model, hylix::ReadError> from_mps = hylix::Model::read(mps_file);
    if (!from_mps)
    {
        std::cerr << "wrong answer: the file just written can be read: " << from_mps.error() << '\n';
        return 1;
    }
    make_quiet(*from_mps);
    correct = solves_to_optimum(*from_mps, "read back from plan.mps") && correct;

    std::error_code removal;
    std::filesystem::remove(lp_file, removal);
    std::filesystem::remove(mps_file, removal);

    hylix::Model quiet_again;
    make_quiet(quiet_again);
    const std::expected<hylix::Model, hylix::ReadError> missing =
        hylix::Model::read("missing.lp", std::move(quiet_again));
    if (missing.has_value())
    {
        std::cerr << "wrong answer: there is no file missing.lp\n";
        return 1;
    }
    std::cout << "reading missing.lp: " << missing.error().failure << ", " << missing.error() << '\n';
    correct =
        expect(missing.error().failure == hylix::ReadFailure::kNoSuchFile, "missing.lp should not be found") && correct;

    model.add_constraint(hylix::between(1, tables - chairs, 5), "balance");
    const std::expected<void, hylix::WriteError> two_bounds = model.write("balanced.lp");
    if (two_bounds.has_value())
    {
        std::cerr << "wrong answer: the LP format cannot hold a row with two finite bounds\n";
        return 1;
    }
    std::cout << "writing balanced.lp: " << two_bounds.error().failure << ", " << two_bounds.error() << '\n';
    correct = expect(two_bounds.error().failure == hylix::WriteFailure::kConstraintWithTwoBounds,
                     "the row with two bounds should be refused") &&
        expect(!std::filesystem::exists("balanced.lp"), "a refused write should write nothing") && correct;

    model.set_name(chairs, "chairs made");
    const std::expected<void, hylix::WriteError> spaced = model.write("spaced.mps");
    if (spaced.has_value())
    {
        std::cerr << "wrong answer: the MPS format cannot hold a name with a space\n";
        return 1;
    }
    std::cout << "writing spaced.mps: " << spaced.error().failure << ", " << spaced.error() << '\n';
    correct = expect(spaced.error().failure == hylix::WriteFailure::kNameNotReadBack,
                     "the name with a space should be refused") &&
        correct;

    return correct ? 0 : 1;
}
