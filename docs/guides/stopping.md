# Stopping a run

How to keep a run from going on too long: by a limit the model holds, by a deadline, by a token another thread
can stop, or by a function of yours that looks at the run's progress. The program is
[`stopping.cc`](../../examples/stopping.cc), which solves a small model eight times and stops five of the
runs.

## Limits and conditions

There are two kinds of reason to end a run early, and they live in different places.

| kind | set by | lives | examples |
|---|---|---|---|
| a **limit** | a setting of the model | on the model, for every run until changed | `RunSettings::kTimeLimit`, `MipSettings::kNodeLimit` |
| a **condition** | an argument of `solve` | for that one call | a stop token, a deadline, a polled function |

A limit is HiGHS's own and costs nothing to check. A condition is yours: the library checks it each time HiGHS
asks whether to go on.

| you want | write |
|---|---|
| a cap on every solve of this model | a setting: `kTimeLimit`, `kNodeLimit` |
| a button, a signal, a server shutting down | `solve(token)` |
| an answer by a point in time, or one budget across several solves | `solve(StopConditions{.deadline = ...})` |
| a rule on the run itself, such as "stop once the gap is below 2% and a minute has passed" | `solve(poll)` |
| to watch a run without stopping it | a polled function that always answers `Poll::kContinue`, or the log and incumbent handlers |

A gap, `MipSettings::kRelativeGap` or `kAbsoluteGap`, is a tolerance and not a limit: a [tree
search](../reference/glossary.md#tree-search) that closes it to within the gap has found its optimum, as far
as the gap asks, and ends `Optimal`.

A run that ends early ends `Stopped`, with its `reason` and the best feasible point it found, where it found
one. That is an outcome, not an error ([Solving](solving.md)). It prints as `stopped: time limit`, its reason
after the colon.

## Limits

A limit is written as its value, or as `hylix::kNoLimit`. A time is any `std::chrono` duration; a count of
nodes is an integer. From [`stopping.cc`](../../examples/stopping.cc), the time limit read back, then set to
nothing at all, and then removed:

```cpp
std::cout << "the time limit is " << model.get(hylix::RunSettings::kTimeLimit) << '\n';
bool correct = ended_optimal("run under the time limit", model.solve());

model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{0});
correct = ended_stopped("run under no time at all", model.solve(), hylix::StopReason::kTimeLimit) && correct;
// The two runs with a deadline need no time limit: the deadline bounds them.
model.set(hylix::RunSettings::kTimeLimit, hylix::kNoLimit);
```

A limit's type is `Limit<T>`, and it takes the value's own type and no other, so a count given as a `double`
or a time given as an `int` does not compile. `Limit<T>::at(value)` and `Limit<T>::none()` say the same in
full. A limit prints as `at most 60 seconds` or `no limit`.

The time limit counts per run. HiGHS's own clock for a continuous model runs on from one run to the next; the
library zeroes it before each run, so every run gets the whole limit.

| limit | setting | reason when it stops a run |
|---|---|---|
| time | `RunSettings::kTimeLimit` | `kTimeLimit` |
| iterations of the simplex method, the barrier method, a first-order method | `SimplexSettings::kIterationLimit`, `BarrierSettings::kIterationLimit`, `FirstOrderSettings::kIterationLimit` | `kIterationLimit` |
| nodes, stall nodes, leaves, improving solutions of a tree search | `MipSettings::kNodeLimit`, `kStallNodeLimit`, `kLeafLimit`, `kImprovingSolutionLimit` | `kSearchLimit` |
| an objective the dual simplex method may not pass | `RunSettings::kObjectiveBound` | `kObjectiveBound` |
| an objective good enough to stop a tree search at | `RunSettings::kObjectiveTarget` | `kObjectiveTarget` |

HiGHS reports the four limits of a tree search alike, so the library has one reason for them, `kSearchLimit`;
which one it was is the limit you set. A gap is no limit, as said above.

## Conditions

`solve` takes its conditions in four forms:

| form | stops the run when | reason |
|---|---|---|
| `solve()` | never early | |
| `solve(token)` | another thread asks the token's `std::stop_source` to stop | `kStopToken` |
| `solve(poll)` | your function answers `Poll::kStop` | `kPollFunction` |
| `solve(StopConditions{...})` | any of a token, a deadline and a function | the first that held |

A `StopConditions` is a plain struct of three members, each absent unless given: `token`, a `std::stop_token`;
`deadline`, a `Deadline`; and `poll`, a function. Name only those you mean. They are asked in that order,
cheapest first, and the first that holds ends the run and is the reason reported.

### A deadline

A `Deadline` is a point on the steady clock. `Deadline::in(duration)` is measured from when the deadline is
made, not from the call of `solve`, so one deadline can bound several solves; `Deadline::at(time_point)` is a
point you already have. A deadline that has passed ends the solve before HiGHS runs, with no point:

```cpp
correct = ended_stopped("run past its deadline",
                        model.solve(hylix::StopConditions{
                            .deadline = hylix::Deadline::in(std::chrono::seconds{0}),
                        }),
                        hylix::StopReason::kDeadline) &&
    correct;
```

A deadline is not the time limit. The time limit is a length of time that stays on the model; a deadline is
"answer by then", leaves no setting behind it, and reads the clock only where it is made, by `Deadline::in`,
and in the solve it is given to.

### A stop token

`solve(token)` takes the standard library's `std::stop_token`, so it fits with a `std::jthread`, with a
server's shutdown and with a source you already have. A token made with no source can never be stopped, and
makes the call the same as `solve()`:

```cpp
const std::stop_source never_stopped;
correct = ended_optimal("run with a deadline a minute away",
                        model.solve(hylix::StopConditions{
                            .token = never_stopped.get_token(),
                            .deadline = hylix::Deadline::in(std::chrono::seconds{60}),
                        })) &&
    correct;
model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
correct = ended_optimal("run with a token nobody stops", model.solve(never_stopped.get_token())) && correct;
```

The token is the one thing another thread may touch while a model solves. The program's last run is stopped
that way: a second thread waits until the run has started and asks the source to stop.

```cpp
std::stop_source stop_source;
std::mutex mutex;
std::condition_variable changed;
bool run_started = false;
const std::jthread stopper([&]
{
    std::unique_lock lock(mutex);
    if (changed.wait_for(lock, kLongestWait, [&run_started]
    {
        return run_started;
    }))
    {
        stop_source.request_stop();
    }
    changed.notify_all();
});
```

The polled function of the same run tells the other thread the run has started and waits until the token is
stopped; the next question finds it stopped:

```cpp
const auto wait_for_stop = [&](const hylix::Progress& /*progress*/)
{
    std::unique_lock lock(mutex);
    run_started = true;
    changed.notify_all();
    changed.wait_for(lock, kLongestWait, [&stop_source]
    {
        return stop_source.stop_requested();
    });
    return hylix::Poll::kContinue;
};
correct = ended_stopped("run stopped from another thread",
                        model.solve(hylix::StopConditions{
                            .token = stop_source.get_token(),
                            .deadline = hylix::Deadline::in(std::chrono::seconds{60}),
                            .poll = wait_for_stop,
                        }),
                        hylix::StopReason::kStopToken) &&
    correct;
```

An [incumbent](../reference/glossary.md#incumbent) handler stops a run the same way: it asks a source whose
token the solve was given.

### A polled function

`solve(poll)` calls your function each time HiGHS asks whether to go on, with the run's `Progress`, and stops
the run where it answers `Poll::kStop`. The answer is an enum and not a `bool`, so "go on?" and "stop?" cannot
be mixed up. Here a function allows the simplex method one iteration:

```cpp
std::optional<hylix::Phase> phase_at_stop;
const auto one_iteration = [&phase_at_stop](const hylix::Progress& progress)
{
    if (progress.simplex_iterations.value_or(0) < 1)
    {
        return hylix::Poll::kContinue;
    }
    phase_at_stop = progress.phase;
    return hylix::Poll::kStop;
};
correct =
    ended_stopped("run allowed one iteration", model.solve(one_iteration), hylix::StopReason::kPollFunction) &&
    correct;
```

A `Progress` tells what HiGHS knows when it asks, which depends on what is running. A member HiGHS did not
give is absent, never zero:

| member | what | present in |
|---|---|---|
| `phase` | `Phase::kSimplex`, `kBarrier` or `kTreeSearch` | always |
| `elapsed` | seconds since `solve` was called, by the steady clock | always |
| `simplex_iterations` | the simplex method's iterations | the simplex method |
| `barrier_iterations` | the barrier method's iterations | the barrier method's main loop |
| `quadratic_iterations` | the iterations of the method of a quadratic objective | never: the library holds no quadratic objective |
| `objective` | the best feasible point's objective | a tree search that holds one |
| `lp_iterations` | the iterations of the tree search's relaxations | the tree search |
| `mip` | the tree search's `nodes`, `dual_bound` and `gap`, a `MipProgress` | the tree search |

`Phase::kQuadratic` exists because HiGHS has the phase; with no quadratic objective in the library it does not
occur. `MipProgress` is the type the statistics report after the run too, so a rule written against a run in
progress reads the same fields as a report written after it.

The function runs on a thread of the run, inside the solver's loop, never two calls at once: keep it cheap. It
is handed the progress and never the model, and the rule is that a handler calls no model, not this one and
not another: no member of the model being solved, and no `solve`, `compute_iis`, `on_log`, `on_incumbent` or
`clear_handlers` of any model
([Preconditions](../reference/preconditions.md#where-a-release-build-is-undefined)). It may let no exception
out. A polled function is anything callable with a `const Progress&` that gives a `Poll`, a lambda most often;
one that gives a `bool` does not compile. `solve(poll)` borrows the function for the call; a `StopConditions`
holds a copy of it, so conditions you name and keep never call a function that has ended. Its member `poll` is
an `absl::AnyInvocable<Poll(const Progress&) const>`: a small function, up to the size of two pointers, is
held with no allocation, a larger one allocates once, and `std::ref(f)` hands over one you keep and read
afterwards. `borrowing_poll(f)` gives the `StopConditions` that poll `f` alone, holding a reference to it and
allocating nothing; it is what `solve(poll)` hands on, and `f` must outlive the conditions.

## A stopped run's point

A run that stops may have found a feasible point before it did. `stopped_of` gives the `Stopped`, and its
`incumbent` is that point, a `Solution` read as any other, or nothing where the run found none. The program's
last run buys its servings whole, asks 17 grams of protein so that the continuous optimum is no whole diet,
runs on one thread so that the search takes the same path on every machine, and sets an objective target of
100, which any whole diet reaches. The search stops at the first point it finds:

```cpp
model.set(hylix::RunSettings::kObjectiveTarget, 100.0);
const std::expected<hylix::SolveResult, hylix::SolveError> targeted = model.solve();
correct =
    ended_stopped("run in whole servings, to a target of 100", targeted, hylix::StopReason::kObjectiveTarget) &&
    correct;
const std::optional<hylix::Stopped> at_target = targeted ? hylix::stopped_of(targeted->outcome) : std::nullopt;
if (at_target.has_value() && at_target->incumbent.has_value())
{
    const hylix::Solution& found = *at_target->incumbent;
    std::cout << "  it found a diet of cost " << found.objective() << ": " << std::llround(found[oats]) << " oats, "
              << std::llround(found[milk]) << " milk, " << std::llround(found[apple]) << " apples\n";
```

It found a diet of cost 10, five servings of oats, where the best whole diet costs 9: a point that meets every
row, and no optimum. A program that stops on a limit and wants the best it can have reads `incumbent`, or
`best_solution(outcome)`, which gives the optimum or the incumbent alike.

## What the runs print

```text
the time limit is at most 60 seconds
run under the time limit: optimal, 7
run under no time at all: stopped: time limit, without a feasible point
run past its deadline: stopped: deadline, without a feasible point
run with a deadline a minute away: optimal, 7
run with a token nobody stops: optimal, 7
run allowed one iteration: stopped: poll function, without a feasible point
  it stopped in the simplex method
run stopped from another thread: stopped: stop token, without a feasible point
run in whole servings, to a target of 100: stopped: objective target, with a feasible point
  it found a diet of cost 10: 5 oats, 0 milk, 0 apples
```

## When a condition is asked, and when it cannot stop a run

- **HiGHS decides when it asks.** The simplex method asks about once an iteration, the barrier method at each
  of its interrupt checks, and the tree search where it checks its own limits, never inside a sub-search or a
  parallel section. A stop takes effect soon, not at once.
- **The first-order methods never ask.** `Method::kFirstOrder` and `Method::kFirstOrderHiPdlp` have no
  interrupt at all, so no condition ends them once they run. A time limit or
  `FirstOrderSettings::kIterationLimit` does.
- **A condition that already holds when `solve` is called** ends the solve before HiGHS runs: `Stopped`, with
  no incumbent and no statistics. The function is not called before the run.
- **A run with nothing to do asks nothing.** A model solved again unchanged starts at its optimum and ends at
  once, before any limit, token or function can act. [`stopping.cc`](../../examples/stopping.cc) turns warm
  starts off so that every run starts cold and has work to stop:

```cpp
hylix::Model model;
model.set(hylix::LogSettings::kOutput, false);
model.set(hylix::RunSettings::kPresolve, hylix::OnOffChoose::kOff);
// Every run starts cold: a run that starts from the optimum the last one left takes no iteration and asks nothing.
model.set(hylix::RunSettings::kUseWarmStart, false);
model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
```

With no condition that can hold, nothing is registered with HiGHS and `solve` costs exactly a run. Where one
can, the first such run after the count of variables changed costs `O(variables)` more, as HiGHS sizes the
buffer of its callback.

## The calls

| to | write |
|---|---|
| limit every run of a model | `model.set(RunSettings::kTimeLimit, std::chrono::seconds{60})`, `model.set(MipSettings::kNodeLimit, 10'000)` |
| remove a limit | `model.set(RunSettings::kTimeLimit, kNoLimit)` |
| stop at an objective good enough | `model.set(RunSettings::kObjectiveTarget, 100.0)` |
| stop from another thread | `model.solve(source.get_token())`, `source.request_stop()` |
| stop by a rule of yours | `model.solve(poll)`, a function of a `const Progress&` that gives `Poll::kStop` |
| answer by a time | `model.solve(StopConditions{.deadline = Deadline::in(std::chrono::seconds{30})})`, `Deadline::at(time_point)` |
| combine conditions | `model.solve(StopConditions{.token = ..., .deadline = ..., .poll = ...})` |
| borrow a function for one solve | `model.solve(borrowing_poll(f))` |
| read why it stopped, and its point | `stopped_of(result->outcome)`, `stopped->reason`, `stopped->incumbent`, `best_solution(result->outcome)` |

## See also

- [Settings](settings.md), for every limit there is.
- [Threads](threads.md), for runs on several threads.
- [Solving](solving.md#following-a-tree-search), for the incumbent handler.
