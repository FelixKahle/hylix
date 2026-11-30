// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What the calling thread is doing with HiGHS's scheduler: `ThreadStage`, and the two scopes that move it for the
/// length of a solve and of a handler's call, `SolvingScope` and `HandlingScope`.
///
/// What may be done on a thread depends on what it is doing: a solve may not start inside a solve or inside a handler
/// that runs on a thread of a solve, no model may be called from such a handler, and a thread's scheduler may not be
/// made to fit a run from one. The stage is one value per thread, so that each of those preconditions has its check.
/// Each value is a stage, not a flag: a solve moves the stage and moves it back, and a handler's call does the same
/// on whichever thread it runs.
///
/// The stage is kept in an object of thread storage local to `calling_thread_stage`, an enum with no destructor to run
/// when the thread ends. The header includes nothing of HiGHS, but it is no interface: only a compiled file includes
/// it, the backend's and the model's.

#ifndef HYLIX_BACKEND_THREAD_STAGE_H_6D151B7F_AD8B_4F42_B63A_92B0C50B2EDC
#define HYLIX_BACKEND_THREAD_STAGE_H_6D151B7F_AD8B_4F42_B63A_92B0C50B2EDC

#include "absl/log/check.h"

namespace hylix
{
    /// What the calling thread is doing with HiGHS.
    enum class ThreadStage
    {
        /// Nothing the library knows of: neither a solve nor a handler of one.
        kNone,
        /// The thread is inside a solve.
        kSolving,
        /// The thread is running a handler of a solve: the owner of the solve's scheduler or one of its workers.
        kHandling,
    };

    /// The stage of the calling thread, to read and to write: one per thread, `kNone` where the thread has done
    /// nothing yet.
    ///
    /// @return The calling thread's stage.
    [[nodiscard]] inline ThreadStage& calling_thread_stage()
    {
        thread_local ThreadStage stage = ThreadStage::kNone;
        return stage;
    }

    /// The stage of the calling thread.
    ///
    /// @return What the thread is doing with HiGHS.
    [[nodiscard]] inline ThreadStage thread_stage()
    {
        return calling_thread_stage();
    }

    /// The stage of the calling thread is `kSolving` for the life of the scope, and at its end what it was. Neither
    /// copyable nor movable: it stands for the calling thread.
    ///
    /// @invariant The stage was not `kSolving` or `kHandling` when the scope began, and is `kSolving` while it lives.
    class SolvingScope
    {
    public:
        /// Marks the calling thread as inside a solve.
        ///
        /// @pre The calling thread is not inside a solve.
        /// @pre The calling thread is not running a handler of a solve.
        SolvingScope()
            : before_(calling_thread_stage())
        {
            DCHECK(before_ != ThreadStage::kSolving)
                << "called `SolvingScope::SolvingScope` on a thread inside a solve";
            DCHECK(before_ != ThreadStage::kHandling)
                << "called `SolvingScope::SolvingScope` on a thread running a handler of a solve";

            calling_thread_stage() = ThreadStage::kSolving;
        }

        /// Not copyable: it stands for the calling thread.
        SolvingScope(const SolvingScope&) = delete;
        /// Not copyable: it stands for the calling thread.
        ///
        /// @return This scope.
        SolvingScope& operator=(const SolvingScope&) = delete;
        /// Not movable: it stands for the calling thread.
        SolvingScope(SolvingScope&&) = delete;
        /// Not movable: it stands for the calling thread.
        ///
        /// @return This scope.
        SolvingScope& operator=(SolvingScope&&) = delete;

        /// Gives the calling thread back its stage.
        ~SolvingScope()
        {
            DCHECK(calling_thread_stage() == ThreadStage::kSolving)
                << "a thread should be inside its solve until the solve ends";

            calling_thread_stage() = before_;
        }

    private:
        /// The stage of the thread before the solve.
        ThreadStage before_;
    };

    /// The stage of the calling thread is `kHandling` for the life of the scope, and at its end what it was. Neither
    /// copyable nor movable: it stands for the calling thread.
    class HandlingScope
    {
    public:
        /// Marks the calling thread as running a handler of a solve.
        HandlingScope()
            : before_(calling_thread_stage())
        {
            calling_thread_stage() = ThreadStage::kHandling;
        }

        /// Not copyable: it stands for the calling thread.
        HandlingScope(const HandlingScope&) = delete;
        /// Not copyable: it stands for the calling thread.
        ///
        /// @return This scope.
        HandlingScope& operator=(const HandlingScope&) = delete;
        /// Not movable: it stands for the calling thread.
        HandlingScope(HandlingScope&&) = delete;
        /// Not movable: it stands for the calling thread.
        ///
        /// @return This scope.
        HandlingScope& operator=(HandlingScope&&) = delete;

        /// Gives the calling thread back its stage.
        ~HandlingScope()
        {
            calling_thread_stage() = before_;
        }

    private:
        /// The stage of the thread before the handler's call.
        ThreadStage before_;
    };
} // namespace hylix

#endif // HYLIX_BACKEND_THREAD_STAGE_H_6D151B7F_AD8B_4F42_B63A_92B0C50B2EDC
