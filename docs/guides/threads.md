# Threads

How many threads a run uses, how to solve several models at once, and what the library does when a thread that
solved ends. The program is [`two_threads.cc`](../../examples/two_threads.cc), which solves three models on
three threads.

## One model, one thread at a time

A `Model` is used by one thread at a time. It need not be the thread that made it: a model may be built on one
thread, moved to another and solved there. Two models on two threads are independent. While a model solves,
the one thing another thread may touch is the stop token the solve was given ([Stopping](stopping.md)). No
build checks this: two threads using one model at once is a data race, undefined in every build
([Preconditions](../reference/preconditions.md#where-a-release-build-is-undefined)).

## How many threads a run uses

A run uses the thread that calls `solve` and the workers of a scheduler of threads that HiGHS keeps for that
thread. How many there are is the model's setting `RunSettings::kThreads`, a `std::optional<ThreadCount>`:

| you want | write |
|---|---|
| HiGHS's own choice: the physical cores the process may use | nothing, or `model.set(RunSettings::kThreads, std::nullopt)` |
| one thread, the solving one, and no worker started | `model.set(RunSettings::kThreads, ThreadCount::one())` |
| eight threads, the solving one among them | `model.set(RunSettings::kThreads, ThreadCount::of(8))` |
| as many as the machine has physical cores | `model.set(RunSettings::kThreads, ThreadCount::physical_cores())` |

A `ThreadCount` is a type of its own, so a count of threads cannot be handed where a node limit is asked. It
prints as `8 threads`. `ThreadCount::of(0)` breaks its precondition.

One thread also makes a [tree search](../reference/glossary.md#tree-search) take the same path on every
machine, so it hands on the same points. From [`knapsack.cc`](../../examples/knapsack.cc):

```cpp
// One thread: the search then takes the same path on every machine, and hands on the same points.
model.set(hylix::RunSettings::kThreads, hylix::ThreadCount::one());
```

## What happens before a run

HiGHS keeps one scheduler per thread that solves, made at a size that then stays, and fails a run whose count
asks for another size. The library makes the thread fit before each run:

- Where the model sets a count and the thread's scheduler has another, or none, the library ends the one there
  is, waiting for its workers, and makes one of the model's count. Models of different counts solved in turn
  on one thread pay that at each turn; models of one count pay a comparison.
- Where the model sets no count, the library asks for nothing. The run takes whatever scheduler the thread
  has, of whatever size an earlier run left, or one HiGHS makes of its own choice.

The count travels with the model, as every setting does, so a model moved to another thread makes that thread
fit.

A count the system cannot start that many threads for ends the program inside HiGHS, as a failed allocation
does.

## Several models at once

Give each model a thread of its own, and each the count it should have; the counts add up, which is yours to
watch. In [`two_threads.cc`](../../examples/two_threads.cc) every model is made by one function, given its
count:

```cpp
hylix::Model quiet_model(const std::optional<hylix::ThreadCount> threads)
{
    hylix::Model model;
    model.set(hylix::RunSettings::kThreads, threads);
    model.set(hylix::LogSettings::kOutput, false);
    model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
    model.set(hylix::MipSettings::kNodeLimit, 10'000);
    return model;
}
```

Two threads each build and solve a model of their own, one of one thread and one of two. A third model, built
on the main thread with no count, is moved into a third thread and solved there:

```cpp
std::optional<double> workshop;
std::optional<double> knapsack;
std::optional<double> diet;
{
    hylix::Model built_here = diet_model();
    const std::jthread first([&workshop]
    {
        workshop = solve_workshop();
    });
    const std::jthread second([&knapsack]
    {
        knapsack = solve_knapsack();
    });
    const std::jthread third([&diet, model = std::move(built_here)]() mutable
    {
        diet = optimum_of(model);
    });
    // The threads are joined here, at the end of their scope, whichever way it is left.
}
```

```text
the workshop, on one thread: 36
the knapsack, on another: 15
the diet, built here and solved on a third: 7
```

Without a count, each thread that solves gets a scheduler of HiGHS's own choice, every physical core, so `k`
threads solving at once run about `k` times as many threads as there are cores. Where you solve from a pool of
threads of your own, set a count.

## When a thread that solved ends

When a thread on which a model was solved ends, the library ends that thread's scheduler and waits for its
workers to finish. Left to itself, HiGHS would detach them instead, and workers that outlive the thread that
owned them are where crashes at the exit of a program and reports of a sanitizer come from.

Three cases are left as HiGHS has them:

- **On Windows** a thread ends under a lock of the system that every thread takes to end, so a thread that is
  ending cannot wait for another. Its workers are told to finish and detached, and they end just after it.
- **A thread that ends inside a run,** as by `std::exit` called from a handler, does not wait: its workers are
  detached.
- **A forked child process** has the thread's storage and none of its workers. A child of a thread that solved
  does not solve, and leaves by `_exit` or `exec`; the library does nothing to the scheduler there. A child
  that solves all the same is undefined behaviour, checked in no build.

A program that drives HiGHS's scheduler itself on a thread, beside the library, has that scheduler ended and
made again by the first run on that thread of a model that sets a count. Where HiGHS refuses a run for the
scheduler's size although the library thought it fit, the library makes it fit and runs once more; a second
refusal is the run's error.

## Which thread runs a handler

| handler | runs on |
|---|---|
| a polled function of a solve | a thread of the run: the one that called `solve` or a worker, never two calls at once |
| the incumbent handler | the thread that called `solve`, inside the tree search |
| the log handler | the thread HiGHS logs from, one call at a time |

Each is handed what it reports and never the model, and the rule for all three is that a handler calls no
model, not this one and not another: no member of the model being solved, and no `solve`, `compute_iis`,
`on_log`, `on_incumbent` or `clear_handlers` of any model
([Preconditions](../reference/preconditions.md#where-a-release-build-is-undefined)). None may let an exception
out.

## The calls

| to | write |
|---|---|
| run on one thread | `model.set(RunSettings::kThreads, ThreadCount::one())` |
| run on `n` threads, the solving one among them | `model.set(RunSettings::kThreads, ThreadCount::of(n))` |
| run on every physical core | `model.set(RunSettings::kThreads, ThreadCount::physical_cores())` |
| leave it to HiGHS | `model.set(RunSettings::kThreads, std::nullopt)`, or nothing |
| read the count | `model.get(RunSettings::kThreads)` |
| solve models at once | one `std::jthread` per model, each model with its own count |
| move a model to another thread | `std::move(model)` into the thread |

## See also

- [Settings](settings.md), for how settings are set and read.
- [Stopping](stopping.md), for stopping a run from another thread.
