// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The count and the ids of the process's threads on Windows, read from a snapshot of the system's threads. The build
// compiles this file on Windows alone, `process_threads_apple.cc` on Apple's systems and `process_threads_linux.cc`
// elsewhere.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>
// `<tlhelp32.h>` declares its functions with the types `<windows.h>` defines and does not include it, so the two
// stand in this order, which the formatter's sorting would reverse.
// clang-format off
#include <windows.h>
#include <tlhelp32.h>
// clang-format on

#include "absl/log/check.h"

#include "hylix/testing/process_threads.h"

namespace hylix::testing
{
    namespace
    {
        // The system's id of each thread of the process now, in the order the snapshot lists them.
        std::vector<std::uint64_t> list_thread_ids()
        {
            // The snapshot holds the threads of every process: the call takes no process to restrict threads to.
            const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
            // A check, not a `DCHECK`: a test reads the threads in every build, and a list that could not be read
            // must end the test rather than be read as empty.
            CHECK(snapshot != INVALID_HANDLE_VALUE) << "the system should take a snapshot of its threads";

            const DWORD process = GetCurrentProcessId();
            std::vector<std::uint64_t> ids;
            THREADENTRY32 entry{};
            // Exact: the structure is a few dozen bytes.
            entry.dwSize = static_cast<DWORD>(sizeof(entry));
            // The walk ends at the snapshot's last entry, which holds the threads of the moment it was taken.
            for (BOOL found = Thread32First(snapshot, &entry); found != FALSE; found = Thread32Next(snapshot, &entry))
            {
                if (entry.th32OwnerProcessID == process)
                {
                    ids.push_back(entry.th32ThreadID);
                }
            }

            CloseHandle(snapshot);
            return ids;
        }
    } // namespace

    std::vector<std::uint64_t> process_thread_ids()
    {
        std::vector<std::uint64_t> ids = list_thread_ids();
        // A check, not a `DCHECK`: the thread that asks is one of the process's, so a list without it was misread.
        CHECK(!ids.empty()) << "the snapshot should hold the threads of the process";
        std::ranges::sort(ids);
        return ids;
    }

    std::size_t process_thread_count()
    {
        return process_thread_ids().size();
    }
} // namespace hylix::testing
