// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <cstdint>

#include "absl/log/check.h"
#include "highs/Highs.h"
#include "highs/lp_data/HighsStatus.h"
#include "highs/util/HighsInt.h"

#include "hylix/backend/highs_status.h"
#include "hylix/backend/this_process.h"
#include "hylix/backend/thread_end.h"
#include "hylix/backend/thread_scheduler.h"
#include "hylix/backend/thread_stage.h"

namespace hylix
{
    namespace
    {
        // What the calling thread's word holds where the backend has done nothing with the thread's scheduler.
        constexpr std::int32_t kNothingDone = -1;

        // What the backend last did with the calling thread's scheduler: made one of a count; put it to use for
        // HiGHS's own choice, 0, which leaves its size HiGHS's; or `kNothingDone`. An integer, so no destructor runs
        // for it when the thread ends. A hint: a program that drives HiGHS's scheduler itself can leave it stale.
        thread_local std::int32_t made_threads = kNothingDone;

        // What HiGHS answers a run's request for the calling thread's scheduler, made on a solver of no model whose
        // `threads` is `threads`: it makes a scheduler of that count, or of HiGHS's choice for 0, where the thread has
        // none, keeps the one there is, and refuses a count that differs from its size.
        //
        // Through HiGHS's compiled `initializeMultiThreading`, on a solver of no model, and not through
        // `highs::parallel::initialize_scheduler`: the scheduler's code in HiGHS's headers throws and catches
        // `HighsTask::Interrupt` to cancel its tasks, and a copy of it made in this file, which is compiled without
        // exceptions, would catch nothing and could be the copy the linker keeps.
        HighsStatus request_highs_scheduler(const std::int32_t threads)
        {
            Highs maker;
            check_edit_accepted(maker.setOptionValue("output_flag", false));
            check_edit_accepted(maker.setOptionValue("threads", HighsInt{threads}));
            return maker.initializeMultiThreading();
        }

        // Makes the calling thread's scheduler of HiGHS, as a run of `threads` makes it, where it has none.
        void make_highs_scheduler(const std::int32_t threads)
        {
            check_edit_accepted(request_highs_scheduler(threads));
        }

        // Ends the calling thread's scheduler of HiGHS, blocking, when the thread ends: the one object of thread
        // storage with a destructor in the library. It remembers the process it was made in. Neither copyable nor
        // movable: it stands for the thread.
        class SchedulerEnder
        {
        public:
            // Made with nothing but the process it is made in: what it ends is the thread's.
            SchedulerEnder() = default;

            SchedulerEnder(const SchedulerEnder&) = delete;
            SchedulerEnder& operator=(const SchedulerEnder&) = delete;
            SchedulerEnder(SchedulerEnder&&) = delete;
            SchedulerEnder& operator=(SchedulerEnder&&) = delete;

            // Ends the scheduler and joins its workers, where the thread ends in the process that made it and outside
            // a run, on a system where a thread that ends can join another. HiGHS joins them only where the thread
            // that owns the scheduler asks, which is the one ending, and an idle worker that is told to finish only
            // finishes: outside a run no worker waits for the thread.
            //
            // Elsewhere it does nothing, and HiGHS's own handle, destroyed after it, lets go of the scheduler as it
            // does without the library: it tells the workers to finish and detaches them, and they end after the
            // thread. In a forked child the thread's storage is the parent's copy and the workers do not exist; a join
            // would wait for a thread that is not there. `std::exit` called from a handler destroys the solving
            // thread's storage while its run is in progress, the thread's stage still the run's; a join there could
            // wait for a worker inside the run. And on Windows a thread ends under a lock that each worker must take
            // to end, so a join there would never return.
            ~SchedulerEnder()
            {
                if (this_process() != process_ || thread_stage() != ThreadStage::kNone ||
                    !is_join_possible_at_thread_end())
                {
                    return;
                }
                Highs::resetThreadScheduler(true);
            }

        private:
            // The process the ender was made in.
            std::uint64_t process_ = this_process();
        };

        // Makes the calling thread's `SchedulerEnder`, the first time the thread calls it.
        //
        // The ender must be destroyed while HiGHS's own per-thread handle of the scheduler still holds it: after the
        // handle's destructor, which detaches the workers rather than joining them and lets go of the scheduler, a
        // reset finds nothing to end. The handle is `HighsTaskExecutor::globalExecutorHandle`, declared
        // `static thread_local ExecutorHandle globalExecutorHandle;` in `parallel/HighsTaskExecutor.h` (line 41), and
        // defined `thread_local HighsTaskExecutor::ExecutorHandle HighsTaskExecutor::globalExecutorHandle{};` in
        // `parallel/HighsTaskExecutor.cpp` (lines 154-155), of the pinned HiGHS 1.16.0. Its type has a destructor,
        // `~ExecutorHandle() { dispose(); }` (`HighsTaskExecutor.h`, line 32), and it is reached through
        // `threadLocalExecutorHandle()` alone, by `initialize`, `shutdown` and `stopWorkerThreads`.
        //
        // The language destroys the objects of thread storage of a thread in the reverse of the order their making
        // completed, and destroys an object initialised statically, as the handle is, as if it had been initialised
        // dynamically ([basic.start.term]). The dynamic initialisation of a non-local object of thread storage is
        // done either before the thread's first statement or, deferred, before the thread's first use of any object
        // of thread storage of its translation unit ([basic.start.dynamic]). Either way it is done before
        // `request_highs_scheduler` returns on this thread, since `initializeMultiThreading` uses the handle (through
        // `HighsTaskExecutor::initialize` and `getThisWorkerDeque`). Every path of the fit makes that request before
        // the ender: with a count, after the reset, which uses the handle too (through `HighsTaskExecutor::shutdown`);
        // with HiGHS's own choice, alone, the request a run of HiGHS makes itself, which puts the handle to use and
        // ends and resizes nothing, keeping the scheduler the thread has. This ender is a local object of thread
        // storage, made the first time control passes its declaration, below, which is after that. So it is
        // destroyed first. The Itanium ABI both standard libraries follow does it so: HiGHS's file has the handle's
        // initialisation function (`_ZTHN17HighsTaskExecutor20globalExecutorHandleE` in `libhighs.a`), which every
        // use from another file calls through the handle's wrapper, and which registers the destructor with the
        // runtime the first time it runs on a thread; the runtime runs the destructors of a thread in the reverse of
        // their registration. `HighsSchedulerBehaviourTest.AnObjectOfThreadStorageMadeAfterTheSchedulerEndsBefore
        // HighsLetsGoOfIt` pins it.
        void end_scheduler_when_the_thread_ends()
        {
            [[maybe_unused]] thread_local const SchedulerEnder kEnder;
        }
    } // namespace

    void fit_thread_scheduler(const std::int32_t threads)
    {
        DCHECK(threads >= 0) << "called `fit_thread_scheduler` with " << threads << " threads, which is below 0";
        DCHECK(thread_stage() != ThreadStage::kHandling)
            << "called `fit_thread_scheduler` on a thread running a handler of a run";

        if (threads == 0)
        {
            // HiGHS's own choice asks for nothing: what the thread has, it keeps. The first time on a thread the
            // request a run makes puts HiGHS's handle to use, so that the ender can be made after it.
            if (made_threads == kNothingDone)
            {
                make_highs_scheduler(0);
                made_threads = 0;
                end_scheduler_when_the_thread_ends();
            }
            return;
        }
        if (made_threads == threads)
        {
            return;
        }
        refit_thread_scheduler(threads);
    }

    bool thread_scheduler_refuses(const std::int32_t threads)
    {
        DCHECK(threads >= 0) << "called `thread_scheduler_refuses` with " << threads << " threads, which is below 0";
        DCHECK(thread_stage() != ThreadStage::kHandling)
            << "called `thread_scheduler_refuses` on a thread running a handler of a run";

        return threads != 0 && request_highs_scheduler(threads) == HighsStatus::kError;
    }

    void refit_thread_scheduler(const std::int32_t threads)
    {
        DCHECK(threads >= 1) << "called `refit_thread_scheduler` with " << threads << " threads, which is below 1";
        DCHECK(thread_stage() != ThreadStage::kHandling)
            << "called `refit_thread_scheduler` on a thread running a handler of a run";

        // HiGHS's request for a scheduler does nothing where the thread has one, whatever its size, so the one there
        // is is ended first, blocking. Where the thread has none, the reset does nothing.
        Highs::resetThreadScheduler(true);
        make_highs_scheduler(threads);
        made_threads = threads;
        end_scheduler_when_the_thread_ends();
    }
} // namespace hylix
