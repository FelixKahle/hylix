// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The count of the process's threads on Linux, read from `/proc/self/status`, and their ids, from `/proc/self/task`.
// The build compiles this file where the system is not Apple's, and `process_threads_apple.cc` there.

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include "absl/log/check.h"

#include "hylix/testing/process_threads.h"

namespace hylix::testing
{
    std::size_t process_thread_count()
    {
        std::ifstream status("/proc/self/status");
        std::string word;
        while (status >> word)
        {
            if (word == "Threads:")
            {
                std::size_t count = 0;
                status >> count;
                return count;
            }
        }
        // A check, not a `DCHECK`: a test reads the count in every build.
        CHECK(false) << "/proc/self/status should hold the count of the process's threads";
        return 0;
    }

    std::vector<std::uint64_t> process_thread_ids()
    {
        std::vector<std::uint64_t> ids;
        std::error_code error;
        for (const std::filesystem::directory_entry& entry :
             std::filesystem::directory_iterator("/proc/self/task", error))
        {
            const std::string name = entry.path().filename().string();
            std::uint64_t id = 0;
            const char* const end = name.data() + name.size();
            if (std::from_chars(name.data(), end, id).ptr == end)
            {
                ids.push_back(id);
            }
        }
        // A check, not a `DCHECK`: a test reads the ids in every build.
        CHECK(!error) << "/proc/self/task should list the threads of the process: " << error.message();
        std::ranges::sort(ids);
        return ids;
    }
} // namespace hylix::testing
