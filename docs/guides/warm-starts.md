# Warm starts

How to start a run from a point or a [basis](../reference/glossary.md#basis) you have, rather than from
nothing, and how to judge a point before you hand it on. The program is
[`warm_start.cc`](../../examples/warm_start.cc), a workshop of doors and windows solved cold, then from its
own point, then from its own basis, then in whole numbers from part of a point.

## What a run starts from untold

A run starts from what HiGHS holds: the basis and the point the last run left. So after an edit the next solve
is warm with no call of yours; [Editing](editing.md) says which edits keep what. Three kinds of start are
yours to give:

| start | type | what it is | for |
|---|---|---|---|
| a full point | `Assignment` | a value for every variable | a continuous model's next run, or a tree search's first incumbent |
| a partial point | `PartialAssignment` | values for some variables | a tree search, which completes it |
| a basis | `Basis` | a status per variable and constraint | the simplex method of a continuous model |

`model.discard_start()` drops every start and the basis HiGHS holds: the next run is cold. And
`RunSettings::kUseWarmStart` off makes every run drop them before it starts.

The program turns presolve off, since presolve would solve so small a model before the simplex method runs and
leave no work to compare:

```cpp
hylix::Model model;
model.set(hylix::LogSettings::kOutput, false);
model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
model.set(hylix::MipSettings::kNodeLimit, 10'000);
// Presolve would solve so small a model before the simplex method runs, and leave no work to compare.
model.set(hylix::RunSettings::kPresolve, hylix::OnOffChoose::kOff);
```

## Keeping a point and a basis

A solution ends at the next edit or solve; `to_assignment()` copies its point into an `Assignment` you own.
The basis the run left is `current_basis()`, also a copy you own, absent where HiGHS holds none:

```cpp
const std::optional<OptimalRun> cold = solve_to_optimum(model, "workshop");
if (!cold.has_value())
{
    return 1;
}
const hylix::Assignment point = cold->solution.to_assignment();
const std::optional<hylix::Basis> basis = model.current_basis();
```

A basis is absent before a solve, after one that found none (a [tree
search](../reference/glossary.md#tree-search), the barrier method without crossover, a model with no
variable), after a removal of a basic variable or of a constraint whose row is nonbasic, after `set_start` or
`discard_start`, and after `compute_iis` solved its elastic form.

## Starting from a point

`set_start(assignment)` makes a full point the start of the next run:

```cpp
model.discard_start();
model.set_start(point);
```

For a continuous model HiGHS forms a basis from the point: each variable and row at a bound nonbasic there,
the rest basic, repaired where that is no basis. At an optimum the run takes no iteration.

An `Assignment` is a point by id and knows no model. `model.make_assignment(value)` makes one of a value for
every id given so far, which you then fill: `assignment[x] = v`, or `assignment.set(variables, values)` from
two ranges. `set_start` takes any assignment that holds a value for each of the model's live variables. An
assignment reads back as it is written: `assignment[x]`, `assignment.has_value(x)` (whether it holds a value
for that id), `assignment.value(expression)` for the value of an expression at the point, and
`assignment.entries()`, a range of `VariableValue`s, each a `variable` and its `value`, in the order of the
ids. One made before a variable was added does not, which is a broken precondition; one made before a removal
still does.

## Starting from a basis

`set_basis(basis)` makes a basis the start of the next simplex run. It gives a `std::expected`, since a basis
is a table of data kept from an earlier state of the model:

```cpp
model.discard_start();
const std::expected<void, hylix::BasisBreach> taken = model.set_basis(*basis);
if (!taken)
{
    std::cerr << "wrong answer: the basis fits the model it was taken of: " << taken.error() << '\n';
    return 1;
}
```

A basis is refused where a variable or a constraint was added or removed since it was taken, or where it was
taken of another model, and the `BasisBreach` says which:

```cpp
const hylix::Variable gates = model.add_variable("gates");
const std::expected<void, hylix::BasisBreach> stale = model.set_basis(*basis);
if (stale.has_value())
{
    std::cerr << "wrong answer: a basis taken before a variable was added should be refused\n";
    return 1;
}
std::cout << "the old basis after a variable was added is refused: " << stale.error() << '\n';
model.remove(gates);
```

A basis of the right ids is never refused for its statuses. HiGHS repairs one with too few, too many or
dependent basic elements, and settles a nonbasic status that names the wrong bound when the run starts.

A `Basis` holds a `BasisStatus` per live variable and constraint, by id: `kAtLower`, `kBasic`, `kAtUpper`,
`kFreeAtZero` or `kNonbasic`. `basis[x]` reads one, `basis.has_status(x)` says whether it holds one, and
`basis.variables()` and `basis.constraints()` walk it, each element a `handle` and its `status`. The statuses
print as words. From [`cutting_stock.cc`](../../examples/cutting_stock.cc):

```cpp
for (const Pattern& pattern : patterns)
{
    std::cout << "pattern " << pattern.pieces[0] << ' ' << pattern.pieces[1] << ' ' << pattern.pieces[2] << ": "
              << (*basis)[pattern.rolls] << '\n';
}
```

```text
pattern 3 0 0: at lower
pattern 0 2 0: basic
pattern 0 0 2: basic
pattern 2 1 0: basic
```

## Starting a tree search from part of a point

A `PartialAssignment` names some variables. For a mixed-integer model HiGHS completes it before the search: it
fixes each integer variable given an integer within its bounds and searches for the rest, within
`MipSettings::kStartNodeLimit` nodes; where that finds no point, the start is dropped and the search starts
without it. Here the counts are made whole numbers, and only the doors are given:

```cpp
model.set_type(doors, hylix::VariableType::kInteger);
model.set_type(windows, hylix::VariableType::kInteger);

hylix::PartialAssignment some_doors;
some_doors.set(doors, 2.0);
model.set_start(some_doors);
```

A full point that meets every row and bound and gives each integer variable an integer is the search's
[incumbent](../reference/glossary.md#incumbent) before it explores a node. Any other full point is completed
as a partial one is. HiGHS warns in its log where a start fixes fewer than a tenth of the integer variables.

## Judging a point first

`model.assess(assignment)` says what the model, as it stands, makes of a point, by HiGHS's own judgement, the
one it makes of a start: `PointAssessment::kFeasible`, `kInfeasible` (a bound or a row broken, every integer
variable integral), or `kFractional` (an integer variable not integral). It changes nothing, neither the model
nor a start. Here three points are filled from a range of variables and a range of values, and judged:

```cpp
const std::array<hylix::Variable, 2> counts = {doors, windows};
hylix::Assignment whole = model.make_assignment(0.0);
whole.set(counts, std::array{2.0, 6.0});
hylix::Assignment too_busy = model.make_assignment(0.0);
too_busy.set(counts, std::array{3.0, 5.0});
hylix::Assignment fractional = model.make_assignment(0.0);
fractional.set(counts, std::array{2.5, 5.0});
const hylix::PointAssessment of_whole = model.assess(whole);
const hylix::PointAssessment of_too_busy = model.assess(too_busy);
const hylix::PointAssessment of_fractional = model.assess(fractional);
```

A point is judged by the model's tolerances: `ToleranceSettings::kPrimalFeasibility` for a continuous model,
and `ToleranceSettings::kIntegrality` for a mixed-integer one. HiGHS works out the largest breach of each kind
but gives none back; with its log on, it writes them there.

## What the runs print

```text
cold: 36, at 2 doors and 6 windows, after 2 iterations
from the point: 0 iterations
from the basis: 0 iterations
the old basis after a variable was added is refused: the basis holds 2 variables, where the model holds 3: variable 2 has no status
whole numbers, from 2 doors alone: 36
2 doors and 6 windows: feasible
3 doors and 5 windows: infeasible
2.5 doors and 5 windows: fractional
whole numbers, from the full point: 36
```

## How long a start lasts

A start lasts until the model's data is next edited. An add, a removal, a change of a bound, a cost or a
coefficient, and a scaling drop it; a change of a kind, a name or a setting keeps it. A solve takes it and
leaves the point it ends at as the start of the next. `set_start` replaces any start and drops the basis HiGHS
holds; `set_basis` keeps a start set before.

`set_start` and `discard_start` also end every `Solution` of an earlier solve
([Solving](solving.md#how-long-a-solution-lasts)), and `set_start` and `set_basis` end every row-wise view of
the matrix ([The matrix](matrix.md#how-long-a-view-lasts)).

## The calls

| to | write |
|---|---|
| keep the point of a run | `solution.to_assignment()` |
| make a point to fill | `model.make_assignment(0.0)`, then `a[x] = v` or `a.set(variables, values)` |
| start from a full point | `model.set_start(assignment)` |
| start from part of a point | `PartialAssignment p; p.set(x, v); model.set_start(p);` |
| keep and set back a basis | `model.current_basis()`, `model.set_basis(basis)` |
| start cold | `model.discard_start()`, or `RunSettings::kUseWarmStart` off for every run |
| judge a point | `model.assess(assignment)` |
| read a point back | `a[x]`, `a.has_value(x)`, `a.value(expression)`, `a.entries()` |
| read a basis back | `basis[x]`, `basis.has_status(x)`, `basis.variables()`, `basis.constraints()` |
