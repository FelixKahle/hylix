// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// How many threads a run may use: `ThreadCount`.
///
/// A thread count is a type of its own, so that it is no `int` that could be a node limit. It is made by a maker
/// that says what it is: `ThreadCount::of(8)`, `ThreadCount::one()`, `ThreadCount::physical_cores()`. It prints as
/// `8 threads` through `AbslStringify`, `std::formatter` and `operator<<`.
///
/// The file uses `printing.h` and `attributes.h` of the library, and Abseil's checks and printing. The setting of a
/// run's threads, `RunSettings::kThreads`, uses it; the maker of the physical cores is defined in `thread_count.cc`,
/// which asks HiGHS.

#ifndef HYLIX_SOLVE_THREAD_COUNT_H_0EA69C93_BF57_449A_AE6C_E5F0DCA9A5D2
#define HYLIX_SOLVE_THREAD_COUNT_H_0EA69C93_BF57_449A_AE6C_E5F0DCA9A5D2

#include <concepts>
#include <cstddef>
#include <format>
#include <limits>
#include <ostream>
#include <string>

#include "absl/log/check.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/str_format.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"

namespace hylix
{
    /// How many threads a run may use, the solving thread included: one is the solving thread alone, and `n` is the
    /// solving thread and `n - 1` workers of HiGHS's scheduler.
    ///
    /// At least 1 and at most the largest `int`, the count HiGHS takes. Trivially copyable. It prints as `8 threads`,
    /// and one as `1 thread`.
    class ThreadCount
    {
    public:
        /// The largest count: the largest `int`, the type HiGHS takes a count of threads in.
        // Exact: the largest `int` is not negative and below the largest `std::size_t`.
        static constexpr std::size_t kMost = static_cast<std::size_t>(std::numeric_limits<int>::max());

        /// Exactly `count` threads.
        ///
        /// @param count The number of threads, the solving thread included.
        /// @return The count.
        /// @pre `count >= 1`.
        /// @pre `count <= kMost`.
        [[nodiscard]] static ThreadCount of(const std::size_t count)
        {
            DCHECK(count >= 1) << "called `ThreadCount::of` with " << count << " threads; a run has at least 1";
            DCHECK(count <= kMost) << "called `ThreadCount::of` with " << count << " threads, more than " << kMost;

            return ThreadCount(count);
        }

        /// One thread: the solving thread alone, so that no worker thread is started.
        ///
        /// @return The count of one.
        [[nodiscard]] static constexpr ThreadCount one()
        {
            return ThreadCount(1);
        }

        /// The physical cores the process may use, HiGHS's own default: within the process's affinity on Linux, the
        /// physical cores on macOS, half the hardware threads where neither can be read, and at least one. One call
        /// of HiGHS's `available_core_count`, which reads the system each time.
        ///
        /// @return The count of the physical cores.
        [[nodiscard]] HYLIX_API static ThreadCount physical_cores();

        /// The number of threads.
        ///
        /// @return The count, the solving thread included: at least 1.
        [[nodiscard]] constexpr std::size_t count() const
        {
            return count_;
        }

        /// Whether two counts are the same number.
        [[nodiscard]] friend constexpr bool operator==(ThreadCount, ThreadCount) = default;

        /// Prints the count as `8 threads`, and one as `1 thread`.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param count The count to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const ThreadCount count)
        {
            absl::Format(&sink, "%d %s", count.count_, count.count_ == 1 ? "thread" : "threads");
        }

        /// Writes the text `AbslStringify` writes, `8 threads`, into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param count The count to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const ThreadCount count)
        {
            return stream << absl::StrCat(count);
        }

    private:
        /// The count `count`, which the makers have checked.
        ///
        /// @param count The number of threads.
        constexpr explicit ThreadCount(const std::size_t count)
            : count_(count)
        {
        }

        /// The number of threads, the solving thread included: from 1 to `kMost`.
        std::size_t count_;
    };
} // namespace hylix

/// `std::format` prints a thread count as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::ThreadCount>
{
public:
    /// Reads the specification of the text, as for a string.
    ///
    /// @param context The specification.
    /// @return The end of the specification read.
    constexpr std::format_parse_context::iterator parse(std::format_parse_context& context)
    {
        return text_formatter_.parse(context);
    }

    /// Writes `8 threads` into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param count The count to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::ThreadCount count, FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(count), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

namespace hylix
{
    static_assert(std::formattable<ThreadCount, char>);
} // namespace hylix

#endif // HYLIX_SOLVE_THREAD_COUNT_H_0EA69C93_BF57_449A_AE6C_E5F0DCA9A5D2
