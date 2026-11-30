// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The settings of HiGHS's log: `LogSettings`, whether it logs at all, to the console, to a file, and what.
///
/// HiGHS's option `mip_report_level` is withheld: it sets a frequency of the tree search's log that nothing reads.
///
/// Each is a constant of the struct, a `Setting` of the type its value has; the doc of each gives HiGHS's meaning,
/// the range and the default of HiGHS's record, and HiGHS's key. A fresh model logs as HiGHS does untold: every line
/// to the standard output. A log handler (`Model::on_log`) receives each line wherever else it goes.
///
/// The file uses `setting.h` of the library. The map `hylix.h` lends it.

#ifndef HYLIX_SOLVE_SETTINGS_LOG_H_298AB500_D05C_4116_A9D0_575297BDB8A9
#define HYLIX_SOLVE_SETTINGS_LOG_H_298AB500_D05C_4116_A9D0_575297BDB8A9

#include <filesystem>
#include <optional>

#include "hylix/solve/setting.h"

namespace hylix
{
    /// The settings of HiGHS's log.
    struct LogSettings
    {
        /// Whether HiGHS logs at all: where it is `false`, no line reaches the console, a file or a log handler.
        /// `true` by default. HiGHS's `output_flag`.
        static constexpr Setting<bool> kOutput{"output_flag"};
        /// Whether the log is written to the standard output. `true` by default. HiGHS's `log_to_console`.
        static constexpr Setting<bool> kToConsole{"log_to_console"};
        /// The file the log is appended to, beside the console; none by default, and an empty path is none. Setting a
        /// file opens it at once, and setting another, or none, closes the one there was; a file that cannot be opened
        /// receives nothing. The model closes its file when it ends, and `reset_settings` closes it. HiGHS's
        /// `log_file`.
        static constexpr Setting<std::optional<std::filesystem::path>> kFile{"log_file"};
        /// Whether the log leaves out its times, so that two runs log the same text: the logs of presolve, of the
        /// simplex and the barrier methods, of the tree search and the run time at a run's end honour it; the
        /// first-order methods do not read it. `false` by default. HiGHS's `timeless_log`.
        static constexpr Setting<bool> kTimeless{"timeless_log"};
        /// Whether the first line of a run's log names the commit HiGHS was built from. `true` by default. HiGHS's
        /// `log_githash`.
        static constexpr Setting<bool> kGitHash{"log_githash"};
    };
} // namespace hylix

#endif // HYLIX_SOLVE_SETTINGS_LOG_H_298AB500_D05C_4116_A9D0_575297BDB8A9
