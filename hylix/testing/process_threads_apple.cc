// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// The count and the ids of the process's threads on macOS, asked of the kernel. The build compiles this file on Apple's
// systems alone, and `process_threads_linux.cc` elsewhere.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <mach/kern_return.h>
#include <mach/mach_init.h>
#include <mach/mach_port.h>
#include <mach/mach_types.h>
#include <mach/message.h>
#include <mach/task.h>
#include <mach/thread_act.h>
#include <mach/thread_info.h>
#include <mach/vm_map.h>
#include <mach/vm_types.h>
#include <vector>

#include "absl/log/check.h"

#include "hylix/testing/process_threads.h"

namespace hylix::testing
{
    namespace
    {
        // The threads of the process as the kernel lists them: ports that `release` hands back.
        struct ThreadList
        {
            // The ports, one per thread.
            thread_act_array_t threads = nullptr;
            // How many there are.
            mach_msg_type_number_t count = 0;
        };

        // The threads of the process now.
        ThreadList list_threads()
        {
            ThreadList list;
            // A check, not a `DCHECK`: a test reads the threads in every build, and a list that could not be read
            // must end the test rather than be read as empty.
            CHECK(task_threads(mach_task_self(), &list.threads, &list.count) == KERN_SUCCESS)
                << "the kernel should list the threads of the process";
            return list;
        }

        // Hands the ports of `list` and its array back to the kernel.
        void release(const ThreadList& list)
        {
            for (mach_msg_type_number_t thread = 0; thread < list.count; ++thread)
            {
                mach_port_deallocate(mach_task_self(), list.threads[thread]);
            }
            vm_deallocate(mach_task_self(), reinterpret_cast<vm_address_t>(list.threads),
                          sizeof(thread_act_t) * list.count);
        }
    } // namespace

    std::vector<std::uint64_t> process_thread_ids()
    {
        const ThreadList list = list_threads();
        std::vector<std::uint64_t> ids;
        ids.reserve(list.count);
        for (mach_msg_type_number_t thread = 0; thread < list.count; ++thread)
        {
            thread_identifier_info_data_t identity{};
            mach_msg_type_number_t size = THREAD_IDENTIFIER_INFO_COUNT;
            // A thread that ended between the listing and this question is no longer the process's.
            if (thread_info(list.threads[thread], THREAD_IDENTIFIER_INFO, reinterpret_cast<thread_info_t>(&identity),
                            &size) == KERN_SUCCESS)
            {
                ids.push_back(identity.thread_id);
            }
        }
        release(list);
        std::ranges::sort(ids);
        return ids;
    }

    std::size_t process_thread_count()
    {
        const ThreadList list = list_threads();
        const std::size_t count = list.count;
        release(list);
        return count;
    }
} // namespace hylix::testing
