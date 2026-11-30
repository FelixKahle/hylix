# Solving

How to solve a model, tell how the run ended, and read the point, the [duals](../reference/glossary.md#dual)
and what the run did. Stopping a run early has its own page, [Stopping](stopping.md).

## `solve`

`model.solve()` runs HiGHS once and gives a `std::expected<SolveResult, SolveError>`. The two sides mean
different things:

- **The error side** is a run HiGHS could not do: it could not load the model, found it in error, failed in a
  solver, in [presolve](../reference/glossary.md#presolve) or postsolve, or ran out of memory. A `SolveError`
  prints as a sentence, such as `highs found the model in error`.
- **The value side** is every answer, an infeasible model and a stopped run among them. A `SolveResult` is a
  plain struct of two members: `outcome`, how the run ended, and `statistics`, what it did.

Every example opens its answer the same way. From [`transport.cc`](../../examples/transport.cc):

```cpp
const std::expected<hylix::SolveResult, hylix::SolveError> result = model.solve();
if (!result)
{
    std::cerr << "the solver failed: " << result.error() << '\n';
    return 1;
}
```

## The outcome

`result->outcome` is an `Outcome`, a `std::variant` of five types:

| type | means | holds |
|---|---|---|
| `Optimal` | the model has an optimum, within the tolerances and gaps set | `solution`, and `duals`, present for a continuous model |
| `Stopped` | the run ended before it could say | `reason`, a `StopReason`, and `incumbent`, the best feasible point found, where there is one |
| `Infeasible` | no point meets every constraint and bound | nothing |
| `Unbounded` | the objective improves without end | nothing |
| `InfeasibleOrUnbounded` | presolve showed it is one of the two, and not which | nothing |

A solution is reached only through an outcome that has one, so code that reads a point after an infeasible run
does not compile. Four free functions cover the common cases:

| function | gives |
|---|---|
| `is_optimal(outcome)` | whether it is `Optimal` |
| `optimal_of(outcome)` | the `Optimal`, or nothing |
| `stopped_of(outcome)` | the `Stopped`, or nothing |
| `best_solution(outcome)` | the optimal solution, or the incumbent of a stopped run, or nothing |

An outcome prints as `optimal`, `stopped: time limit`, `infeasible`, `unbounded` or `infeasible or unbounded`.

Where a program cares about one case, a helper or `std::holds_alternative` asks for it. From
[`diagnosis.cc`](../../examples/diagnosis.cc):

```cpp
std::cout << "the first model is " << result->outcome << '\n';
if (!std::holds_alternative<hylix::Infeasible>(result->outcome))
{
    std::cerr << "wrong answer: x + y cannot reach 10 within the budget\n";
    return false;
}
```

which prints `the first model is infeasible`. Where it has something to do for every case, `std::visit` with
one function per outcome type makes the compiler hold it to all five: an outcome left out does not compile.
The same program writes what to do next for each:

```cpp
// What a program does next, for every outcome a run can end on: the exhaustive way, one function per case.
struct NextStep
{
    std::string_view operator()(const hylix::Optimal& /*optimal*/) const
    {
        return "read the solution";
    }

    std::string_view operator()(const hylix::Stopped& /*stopped*/) const
    {
        return "raise the limit that stopped it, or read its incumbent";
    }

    std::string_view operator()(const hylix::Infeasible& /*infeasible*/) const
    {
        return "compute an infeasible subsystem";
    }

    std::string_view operator()(const hylix::Unbounded& /*unbounded*/) const
    {
        return "read the primal ray";
    }

    std::string_view operator()(const hylix::InfeasibleOrUnbounded& /*either*/) const
    {
        return "solve again with kAllowInfeasibleOrUnbounded off, to tell the two apart";
    }
};
```

and visits the outcome of its fourth model with it:

```cpp
std::cout << "the fourth model is " << result->outcome << "; next: " << std::visit(NextStep{}, result->outcome)
          << '\n';
```

```text
the fourth model is infeasible or unbounded; next: solve again with kAllowInfeasibleOrUnbounded off, to tell the two apart
```

So the two ways stand side by side: `optimal_of`, `stopped_of`, `is_optimal` and `best_solution` for the one
case a program expects, `std::visit` for a program that must answer each. [Diagnosing a model](diagnostics.md)
shows what to do next with an infeasible or unbounded one.

Whether HiGHS may stop at `InfeasibleOrUnbounded` is `RunSettings::kAllowInfeasibleOrUnbounded`, off by
default: then HiGHS solves on to tell the two apart.

A model with no variable at all is answered by the library, since HiGHS does not solve one: optimal, at the
objective's constant, where every row admits 0 within the primal feasibility tolerance, and infeasible
otherwise.

## Reading the point

A `hylix::Solution` reads the point a run found:

| call | gives |
|---|---|
| `solution[x]` | the value of a variable |
| `solution.is_true(b)`, `solution.is_true(!b)` | whether a binary, or its negation, is true: its value lies above one half |
| `solution.value(expression)` | the value of any expression, its constant included |
| `solution.values(range)` | the value of each variable of a range, in its order, as a lazy view |
| `solution.activity(c)` | the value of a constraint's row, its expression less its constant |
| `solution.slack(c)` | the distance from the activity to the nearer bound, negative outside them, infinite for a row with none |
| `solution.objective()` | the objective, its constant included |
| `solution.to_assignment()` | the point as a copy you own |

`solution.value(e)` is `evaluate(e, solution)`: `hylix::evaluate(expression, point)` gives the value of an
expression at any point that reads a variable as `point[x]`, a `Solution`, an `Incumbent` or an `Assignment`,
adding its terms in order and allocating nothing.

Each read of one value is inline, two loads with no call into the library. From
[`diet.cc`](../../examples/diet.cc), the objective and the activity of one constraint after the model was
changed and solved again, and then the value of each variable of a map, walked with its keys:

```cpp
std::cout << "with at most one serving of oats: " << with_less_oats->solution.objective() << '\n';
std::cout << "  sugar: " << with_less_oats->solution.activity(need[Nutrient::kSugar]) << " grams\n";
```

```cpp
for (const auto& [food, variable] : buy.entries())
{
    std::cout << "  " << model.name(variable).value_or("?") << " = " << with_less_oats->solution[variable] << '\n';
```

```text
with at most one serving of oats: 8
  sugar: 10 grams
  buy[oats] = 1
  buy[milk] = 1.5
  buy[apple] = 1.5
```

## Duals and reduced costs

A continuous model's optimum carries a `DualSolution` in `optimal->duals`. It is optional: a model with an
integer variable has none, and a program asks before it reads. `duals[c]` is the dual of a constraint, as
`solution[x]` is the value of a variable; `duals.reduced_cost(x)` is the [reduced
cost](../reference/glossary.md#reduced-cost) of a variable, under its own name so the two are not confused.
`duals.duals(range)` and `duals.reduced_costs(range)` read many. From [`diet.cc`](../../examples/diet.cc):

```cpp
const hylix::DualSolution& duals = *cheapest->duals;

std::cout << "least cost: " << cheapest->solution.objective() << '\n';
for (const hylix::Variable variable : buy)
{
    std::cout << "  " << model.name(variable).value_or("?") << " = " << cheapest->solution[variable] << '\n';
}
for (const Nutrient nutrient : kNutrients)
{
    std::cout << "  the dual of " << model.name(need[nutrient]).value_or("?") << " is " << duals[need[nutrient]]
              << '\n';
}
```

```text
least cost: 7
  buy[oats] = 2
  buy[milk] = 1
  buy[apple] = 0
  the dual of need[protein] is 0.375
  the dual of need[fibre] is 0.166667
  the dual of need[sugar] is -0
```

The `-0` is a negative zero as `std::cout` prints a `double`; the sugar row is not tight, and its dual is
zero.

The signs are HiGHS's. The reduced cost of a variable is its cost less the duals times its column,
`d = c - A^T y`, in the objective's own sense. So for a minimised model a tight row held by its lower bound
has a dual that is not negative, one held by its upper bound a dual that is not positive, and a variable at
its lower bound a reduced cost that is not negative. For a maximised model every sign turns. Minimising
`2x + 3y` within `x + y >= 4` and `x - y <= 2` gives the duals `2.5` and `-0.5`; maximising `-2x - 3y` within
the same rows gives `-2.5` and `0.5`.

## What a run did

`result->statistics` is a `SolveStatistics`: the run's time, `run_time`, in seconds; the iterations of each
method, `simplex_iterations`, `barrier_iterations`, `crossover_iterations` and `first_order_iterations`, zero
where a method did not run; and `mip`, present for a mixed-integer model, with the [tree
search](../reference/glossary.md#tree-search)'s `nodes`, `dual_bound` and `gap` in `mip->progress` and its
`primal_dual_integral`. From [`knapsack.cc`](../../examples/knapsack.cc):

```cpp
const hylix::MipProgress& progress = result->statistics.mip->progress;
std::cout << "proved bound: " << progress.dual_bound << ", gap: " << progress.gap << '\n';
```

prints `proved bound: 15, gap: 0`. The gap is a fraction, HiGHS's relative gap, and infinite where no feasible
point was found. The run time is of this run alone: the library zeroes HiGHS's clock before each run, which
HiGHS itself does not.

## How long a solution lasts

A `Solution` and a `DualSolution` are views of the arrays HiGHS holds after the run, a few words each, so
reading them copies nothing. They hold until the model is next edited, a removal among the edits; solved;
given a start or rid of one (`set_start`, `discard_start`); asked for an infeasible subsystem that HiGHS
solves to find (`compute_iis`); moved or destroyed. Read after that, a view reads whatever HiGHS holds then,
which is undefined behaviour ([Preconditions](../reference/preconditions.md)).

Keep what you need before the next edit. In [`cutting_stock.cc`](../../examples/cutting_stock.cc), the duals
are copied out before the model is changed:

```cpp
// The duals are copied out: the master's solution ends with the next edit.
std::array<double, kWidths> prices{};
for (std::size_t width = 0; width < kWidths; ++width)
{
    prices[width] = duals[demand[width]];
}
```

`solution.to_assignment()` keeps the whole point, as an `Assignment` you own.

## Solving again

A run starts from what HiGHS holds: the [basis](../reference/glossary.md#basis) and the point the last run
left. So a solve after an edit is warm with no call of yours, and a model solved again unchanged starts at its
optimum and ends at once. `RunSettings::kUseWarmStart` off makes every run start cold. [Warm
starts](warm-starts.md) shows how to start from a point or a basis of your own, and [Editing](editing.md) what
an edit keeps.

## Following a tree search

`model.on_incumbent(handler)` hands each better point a mixed-integer run finds to a function of yours, as it
finds it. The handler receives a `hylix::Incumbent`, a view of the point valid for the call: `incumbent[x]`,
`incumbent.is_true(b)`, `incumbent.value(expression)`, `incumbent.values(range)`, `incumbent.objective()`,
`incumbent.progress()`, the `MipProgress` when it was found, and `incumbent.to_assignment()` to keep it. The
last point a run hands on is the point it ends at; a continuous model hands on none. From
[`knapsack.cc`](../../examples/knapsack.cc):

```cpp
// The handler runs on this thread, inside the search, and keeps what each better point says.
std::vector<Found> found;
model.on_incumbent([&found, take](const hylix::Incumbent& incumbent)
{
    found.push_back(Found{
        .objective = incumbent.objective(),
        // A count of items is never negative.
        .items = static_cast<std::size_t>(std::ranges::count_if(take,
                                                                [&incumbent](const hylix::BinaryVariable item)
    {
        return incumbent.is_true(item);
    })),
        .progress = incumbent.progress(),
    });
});
```

After the run the program prints what it kept:

```cpp
std::cout << "better points handed on: " << found.size() << '\n';
for (const Found& point : found)
{
    std::cout << "  worth " << point.objective << ", " << point.items << " items, with " << point.progress.nodes
              << " nodes explored\n";
}
```

```text
better points handed on: 1
  worth 15, 4 items, with 0 nodes explored
```

So small a knapsack is solved whole by presolve, which explores no node and still hands on the point it found.

The handler runs on the thread that called `solve`, inside the search, one call at a time, so keep it short.
It is handed the point and never the model, and the rule is that a handler calls no model, not this one and
not another: no member of the model being solved, and no `solve`, `compute_iis`, `on_log`, `on_incumbent` or
`clear_handlers` of any model
([Preconditions](../reference/preconditions.md#where-a-release-build-is-undefined)). Nor may it let an
exception out: the library catches none. To stop the run from a handler, ask a `std::stop_source` whose token
the solve was given ([Stopping](stopping.md)); HiGHS lets no other callback ask to stop.
`model.clear_handlers()` drops it.

An `IncumbentHandler` is an `absl::AnyInvocable<void(const Incumbent&)>`: any function, lambda or object
callable with a `const Incumbent&`, moved into the model, which keeps it until it is replaced or cleared. It
may be move-only. An empty one is none.

## The calls

| to | write |
|---|---|
| solve | `model.solve()` |
| tell how it ended | `is_optimal(o)`, `optimal_of(o)`, `stopped_of(o)`, `best_solution(o)`, `std::holds_alternative<hylix::Infeasible>(o)` |
| print how it ended | `std::cout << result->outcome` |
| read a value, a truth, an expression, many | `solution[x]`, `solution.is_true(b)`, `solution.value(e)`, `solution.values(range)` |
| read a row | `solution.activity(c)`, `solution.slack(c)` |
| read the objective | `solution.objective()` |
| read a dual, a reduced cost | `duals[c]`, `duals.reduced_cost(x)`, `duals.duals(range)`, `duals.reduced_costs(range)` |
| keep the point | `solution.to_assignment()` |
| evaluate at any point | `evaluate(expression, point)` |
| read the sense and the constant of the objective | `model.objective_sense()`, `model.objective_offset()` |
| read what the run did | `result->statistics.simplex_iterations`, `result->statistics.mip->progress.gap` |
| follow a search | `model.on_incumbent(handler)`, `model.clear_handlers()` |

## See also

- [Ranges](../reference/ranges.md), for every range the library offers and what ends it.
- [Stopping](stopping.md), for limits and conditions that end a run early.
- [Diagnosing a model](diagnostics.md), for infeasible and unbounded models.
- [Threads](threads.md), for how many threads a run uses.
