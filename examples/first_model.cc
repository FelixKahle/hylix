// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// A first model. A workshop makes doors and windows, worth 3 and 5 each. Three crews have 4, 12 and 18 hours:
//
//     maximise    3 doors + 5 windows
//     subject to  doors                <= 4
//                 2 windows            <= 12
//                 3 doors + 2 windows  <= 18
//                 doors, windows >= 0
//
// Windows are worth more, and the second crew lets 6 be made. With 6 windows the third crew has 18 - 12 = 6 hours
// left, enough for 2 doors. Fewer windows would free 2 hours of the third crew per window, which make 2/3 of a door,
// worth 2, less than the 5 the window is worth. The optimum is 36, at 2 doors and 6 windows.

#include <chrono>
#include <cmath>
#include <expected>
#include <iostream>
#include <optional>

#include "hylix/hylix.h"

int main()
{
    hylix::Model model;

    model.set(hylix::LogSettings::kOutput, false);
    model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});

    const hylix::Variable doors = model.add_variable("doors");
    const hylix::Variable windows = model.add_variable("windows");

    model.add_constraint(doors <= 4, "first_crew");
    model.add_constraint(2 * windows <= 12, "second_crew");
    model.add_constraint(3 * doors + 2 * windows <= 18, "third_crew");

    model.maximize(3 * doors + 5 * windows);

    const std::expected<hylix::SolveResult, hylix::SolveError> result = model.solve();
    if (!result)
    {
        std::cerr << "the solver failed: " << result.error() << '\n';
        return 1;
    }

    const std::optional<hylix::Optimal> optimal = hylix::optimal_of(result->outcome);
    if (!optimal)
    {
        std::cerr << "the run ended " << result->outcome << ", with no optimum\n";
        return 1;
    }

    std::cout << "worth " << optimal->solution.objective() << ": " << optimal->solution[doors] << " doors and "
              << optimal->solution[windows] << " windows\n";

    return std::abs(optimal->solution.objective() - 36.0) < 1e-6 ? 0 : 1;
}
