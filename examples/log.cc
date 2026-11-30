// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The log. The model is the workshop of doors and windows,
//
//     maximise 3 doors + 5 windows   within   doors <= 4,   2 windows <= 12,   3 doors + 2 windows <= 18
//
// whose optimum is 36. It is solved three times, and its log goes three ways:
//
// - to a handler of the program's own, and not to the console: the handler counts the lines and looks for the one
//   that says the model is optimal;
// - nowhere: with the log off, the handler receives nothing;
// - to a file in the directory the program runs in, which is read back, holds the same line, and is removed.
//
// HiGHS writes a line with its name and version to the console at the first call that logs in a process. Making the
// model with a name is such a call, made before any setting can turn the log off, so this program prints that line.
//
// It shows `Model(name)`, `on_log` and the `LogLine` a handler receives, `LogSettings::kOutput`, `kToConsole`,
// `kTimeless` and `kFile`, `clear_handlers`, and `reset_settings`.

#include <chrono>
#include <cmath>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

#include "hylix/hylix.h"

namespace
{
    // The line of the log that tells a run's outcome, as HiGHS writes it.
    constexpr std::string_view kOptimalLine = "Model status        : Optimal";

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

    // Whether a run ended optimal at 36.
    bool ended_optimal(const std::expected<hylix::SolveResult, hylix::SolveError>& result)
    {
        if (!result)
        {
            std::cerr << "the solver failed: " << result.error() << '\n';
            return false;
        }
        const std::optional<hylix::Optimal> optimal = hylix::optimal_of(result->outcome);
        return expect(optimal.has_value() && is_near(optimal->solution.objective(), 36.0), "the optimum should be 36");
    }

    // What the handler has seen.
    struct Seen
    {
        std::size_t lines = 0;
        bool optimal = false;
    };
} // namespace

int main()
{
    hylix::Model model("workshop");
    model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
    model.set(hylix::LogSettings::kToConsole, false);
    model.set(hylix::LogSettings::kTimeless, true);

    const hylix::Variable doors = model.add_variable("doors");
    const hylix::Variable windows = model.add_variable("windows");
    model.add_constraint(doors <= 4);
    model.add_constraint(2 * windows <= 12);
    model.add_constraint(3 * doors + 2 * windows <= 18);
    model.maximize(3 * doors + 5 * windows);

    Seen seen;
    model.on_log([&seen](const hylix::LogLine& line)
    {
        ++seen.lines;
        seen.optimal = seen.optimal || line.text.find(kOptimalLine) != std::string_view::npos;
    });
    bool correct = ended_optimal(model.solve());
    std::cout << "with a handler: " << (seen.lines > 0 ? "some" : "no") << " lines, " << (seen.optimal ? "one" : "none")
              << " of them telling the optimum\n";
    correct = expect(seen.lines > 0 && seen.optimal, "the handler should receive the run's log") && correct;

    seen = Seen{};
    model.set(hylix::LogSettings::kOutput, false);
    correct = ended_optimal(model.solve()) && correct;
    std::cout << "with the log off: " << seen.lines << " lines\n";
    correct = expect(seen.lines == 0, "a model whose log is off should log nothing") && correct;

    model.clear_handlers();
    model.set(hylix::LogSettings::kOutput, true);
    const std::filesystem::path log_file = "workshop.log";
    model.set(hylix::LogSettings::kFile, log_file);
    correct = ended_optimal(model.solve()) && correct;
    // Every setting back to HiGHS's default, which closes the file, so that what the run wrote is all in it.
    model.reset_settings();

    std::ifstream file(log_file);
    const std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    file.close();
    std::error_code removal;
    std::filesystem::remove(log_file, removal);
    std::cout << "to a file: " << (text.find(kOptimalLine) != std::string::npos ? "it tells" : "it does not tell")
              << " the optimum\n";
    correct = expect(text.find(kOptimalLine) != std::string::npos, "the file should hold the run's log") &&
        expect(!model.get(hylix::LogSettings::kFile).has_value(), "the reset should leave no log file") &&
        expect(!removal, "the file should be removed") && correct;

    return correct ? 0 : 1;
}
