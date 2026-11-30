# Diagnosing a model

How to find out why a model has no optimum, and how firm an optimum is: the [infeasible
subsystem](../reference/glossary.md#irreducible-infeasible-subsystem) and the dual ray of an infeasible model,
the primal ray of an unbounded one, and the [ranging](../reference/glossary.md#ranging) of an optimal
[basis](../reference/glossary.md#basis). The program is [`diagnosis.cc`](../../examples/diagnosis.cc), which
builds four small models and diagnoses each.

## Have the simplex method do the work

The [rays](../reference/glossary.md#ray) and the ranging are what a run of the simplex method leaves behind.
[Presolve](../reference/glossary.md#presolve) finds most infeasible and unbounded models before the simplex
method runs, and leaves none of them, so a model you mean to diagnose is solved with presolve off and the
simplex method chosen. The program makes each of its models so:

```cpp
// A model whose log is off, whose runs are bounded, and whose runs leave a ray where there is one: the simplex
// method on the model as given, since presolve finds most such models without a basis and leaves none.
hylix::Model quiet_simplex_model()
{
    hylix::Model model;
    model.set(hylix::LogSettings::kOutput, false);
    model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
    model.set(hylix::RunSettings::kPresolve, hylix::OnOffChoose::kOff);
    model.set(hylix::RunSettings::kMethod, hylix::Method::kSimplex);
    return model;
}
```

Each of `dual_ray`, `primal_ray` and `ranging` gives what the last run left, as an optional: absent where the
run left nothing. Asking never solves the model again. Each answer is a value you own, by id, which nothing
but its own end ends.

## An infeasible model

The first model asks `x + y` to reach 10 while `2x + y` stays at most 6, with `x` at least 0 and `y` free; a
third row, `spare`, has nothing to do with it:

```cpp
hylix::Model model = quiet_simplex_model();
const hylix::Variable x = model.add_variable("x");
const hylix::Variable y = model.add_variable({.bounds = hylix::Bounds::free()}, "y");
const hylix::Variable z = model.add_variable("z");
const hylix::ConstraintId total = model.add_constraint(x + y >= 10, "total");
const hylix::ConstraintId budget = model.add_constraint(2 * x + y <= 6, "budget");
const hylix::ConstraintId spare = model.add_constraint(z <= 5, "spare");
model.minimize(x + y + z);
```

Subtracting the first row from the second gives `x <= -4`, which `x >= 0` forbids, so it solves to
`Infeasible`. Neither row alone breaks the bounds of its variables, which matters for the subsystem below.

### The dual ray

`model.dual_ray()` gives Farkas's proof of infeasibility: a multiplier per constraint, by id. Summed with its
multipliers, the rows give one row whose value, each variable within its bounds, cannot meet the bounds the
multipliers give the sum. The signs are those of the duals of a minimised model, whatever the model's sense: a
multiplier is not negative on a constraint whose lower bound the proof uses, and not positive on one whose
upper bound it uses.

```cpp
const std::optional<hylix::DualRay> ray = model.dual_ray();
if (!ray.has_value())
{
    std::cerr << "wrong answer: a simplex run that finds a model infeasible leaves a dual ray\n";
    return false;
}
std::cout << "  dual ray: total " << (*ray)[total] << ", budget " << (*ray)[budget] << ", spare "
          << (*ray)[spare] << '\n';
bool correct = expect(proves_infeasible(model, *ray), "the dual ray should prove the model infeasible");
```

The ray puts 1 on `total`, -1 on `budget` and nothing on `spare`. The program then checks the proof from the
model's own data, in `proves_infeasible`: the rows so summed give `-x`, which reaches at most 0 for `x >= 0`,
while their bounds ask it to reach `10 - 6 = 4`.

A dual ray is there only where a simplex run found the model infeasible and HiGHS still holds the factor of
that run. An edit, a removal, or anything else that drops the factor makes it absent; so does a model with no
constraint. A mixed-integer model leaves none, unless `RunSettings::kSolveRelaxation` makes the run a solve of
its [relaxation](../reference/glossary.md#relaxation).

### The infeasible subsystem

`model.compute_iis()` finds an infeasible subsystem: a set of constraints and variable bounds that cannot hold
together. Its answer has three cases, typed as `std::expected<std::optional<Iis>, IisError>`: a subsystem;
nothing, where the model is found feasible, which is an answer and not a failure; or an `IisError` saying why
none was found.

HiGHS's [light test](../reference/glossary.md#light-test), the default, finds only what one row or one
variable shows by itself, and here no row does. So the program sets the strategy first, with a braced list of
flags: solve an [elastic form](../reference/glossary.md#elastic-form) of the model to find the rows, then
reduce what it finds until no member can be dropped:

```cpp
// No row alone breaks the bounds of its variables, so HiGHS's light test finds nothing: the search solves an
// elastic form of the model for the rows, and reduces what it finds until no member can be dropped.
model.set(hylix::IisSettings::kStrategy, {hylix::IisStrategy::kFromLp, hylix::IisStrategy::kIrreducible});
const std::expected<std::optional<hylix::Iis>, hylix::IisError> found = model.compute_iis();
if (!found)
{
    std::cerr << "the search for an infeasible subsystem failed: " << found.error() << '\n';
    return false;
}
if (!found->has_value())
{
    std::cerr << "wrong answer: the model is infeasible, so it has an infeasible subsystem\n";
    return false;
}
const hylix::Iis& iis = **found;
std::cout << "  infeasible subsystem, " << iis.reduction() << ":\n";
for (const hylix::IisMember<hylix::ConstraintId>& member : iis.constraints())
{
    std::cout << "    " << model.name(member.handle).value_or("?") << ", its " << member.bound << " bound\n";
}
for (const hylix::IisMember<hylix::Variable>& member : iis.variables())
{
    std::cout << "    " << model.name(member.handle).value_or("?") << ", its " << member.bound << " bound\n";
}
```

An `Iis` lists its constraints and its variables, each with which of its bounds is part of the subsystem:
`IisBound::kLower`, `kUpper` or `kBoth`. An element none of whose bounds is part of it is no member, and
`iis.bound(element)` gives nothing for it. `iis.reduction()` says how far the subsystem is proved:
`kIrreducible`, where no member or bound of it can be dropped and leave it infeasible; `kNotReduced`; or
`kStoppedByTimeLimit`.

How hard HiGHS looks is `IisSettings::kStrategy`, a set of flags, and `IisSettings::kTimeLimit`:

| strategy | does |
|---|---|
| empty, the default | HiGHS's light test alone: a variable whose bounds cross, an empty row that excludes 0, or a row whose bounds its variables' bounds cannot meet. It solves nothing but its check of what it finds |
| `IisStrategy::kFromLp` | past the light test, solves an elastic form of the model to find a set of infeasible rows |
| `IisStrategy::kIrreducible` | reduces the rows found, or every row, by a solve per bound, until the subsystem is irreducible |
| `kColumnPriority`, `kRelaxation` | look at variable bounds first; for a mixed-integer model, search its relaxation |

The flags combine: the program's `{IisStrategy::kFromLp, IisStrategy::kIrreducible}` finds the rows and then
reduces them. Its subsystem is `total` by its lower bound, `budget` by its upper and `x` by its lower; drop
any one of the three and the rest have a point.

Two cases are refused before HiGHS is called, since HiGHS's own code stops at an assertion in each: a
reduction of a model with an integer variable, `IisError::kReductionOfMixedInteger`, and a reduction of a
model that holds a constraint with neither bound, `IisError::kFreeConstraint`. `Bounds::free()` switches a row
off for a run; for a reduction, remove the row.

A search past the light test solves the model, which ends every `Solution` of an earlier solve and drops a
start and the basis HiGHS held.

## An unbounded model

The second model minimises `-x` within `x - y <= 1`, which falls without end along `(1, 1)`. It solves to
`Unbounded`, and `model.primal_ray()` gives the direction, a value per variable:

```cpp
const std::optional<hylix::PrimalRay> ray = model.primal_ray();
if (!ray.has_value())
{
    std::cerr << "wrong answer: a simplex run that finds a model unbounded leaves a primal ray\n";
    return false;
}
const double step_x = (*ray)[x];
const double step_y = (*ray)[y];
std::cout << "  primal ray: x " << step_x << ", y " << step_y << '\n';
```

A step along the ray from a feasible point keeps every bound and every row and improves the objective without
end. Its scale is HiGHS's. A ray is read by its handle, `ray[x]` or `ray[c]`, and walked by `ray.entries()`,
each element a `handle` and its `value`; `ray.has_value(h)` says whether it holds the element, which it does
for every one live when it was made. As for the dual ray, it is there only after a simplex run that found the
model unbounded, and not for a model with no constraint.

## How firm an optimum is: ranging

The third model has an optimum, 9, at a basis. `model.ranging()` says how far each cost and each bound can
move before that basis changes:

```cpp
const std::optional<hylix::Ranging> ranging = model.ranging();
if (!ranging.has_value())
{
    std::cerr << "wrong answer: a simplex solve that ends optimal can be ranged\n";
    return false;
}
const hylix::RangingInterval& cost_of_x = (*ranging)[x].cost;
const hylix::RangingInterval& cost_of_y = (*ranging)[y].cost;
if (!cost_of_x.down.has_value() || !cost_of_x.up.has_value() || !cost_of_y.down.has_value())
{
    std::cerr << "wrong answer: the cost of x has two ends, that of y a lower one\n";
    return false;
}
std::cout << "  the cost of x may move from " << cost_of_x.down->value << " to " << cost_of_x.up->value << '\n';
std::cout << "  the cost of y may move from " << cost_of_y.down->value << " up "
          << (cost_of_y.up.has_value() ? "to a limit" : "without limit") << '\n';
```

`ranging[x]` holds the ranging of a variable's `cost` and of its `bound`, the value it stands at; `ranging[c]`
the `bound` of a constraint. `ranging.variables()` and `ranging.constraints()` walk them, each element a
`handle` and its `ranging`, and `ranging.has_ranging(h)` says whether it holds a record. Each is a
`RangingInterval` of two optional ends, `down` and `up`; an end is absent where the number can move that way
without limit and the basis stays. An end holds the `value` the number reaches there, the `objective` there,
and what `entering` and `leaving` the basis there, a variable or a constraint by id.

Ranging is there where the last run ended optimal at a basis HiGHS still holds factored: a continuous model,
or the relaxation `kSolveRelaxation` asks for, solved by the simplex method alone. After the barrier or a
first-order method it is absent, even where a crossover left a basis. It costs a solve with the factor per
nonbasic element.

## A model that is one or the other

The fourth model's objective falls without end, and presolve sees that before it asks whether the rows have a
point. With `RunSettings::kAllowInfeasibleOrUnbounded` on, HiGHS stops there:

```cpp
hylix::Model model;
model.set(hylix::LogSettings::kOutput, false);
model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
model.set(hylix::RunSettings::kAllowInfeasibleOrUnbounded, true);
const hylix::Variable x = model.add_variable("x");
const hylix::Variable y = model.add_variable("y");
model.add_constraint(y >= 1);
model.minimize(-x + y);
```

and the outcome is `InfeasibleOrUnbounded`. With it off, the default, HiGHS solves on to tell the two apart,
and this model ends `Unbounded`.

The program also meets this outcome with `std::visit` and a struct of one function per outcome, which says
what a program does next for each; [Solving](solving.md#the-outcome) shows it.

## What the program prints

```text
the first model is infeasible
  dual ray: total 1, budget -1, spare 0
  the rows summed by the ray reach at most 0 and must reach 4
  infeasible subsystem, irreducible:
    total, its lower bound
    budget, its upper bound
    x, its lower bound
the second model is unbounded
  primal ray: x 1, y 1
the third model is optimal
  the cost of x may move from -3 to 3
  the cost of y may move from 2 up without limit
the fourth model is infeasible or unbounded; next: solve again with kAllowInfeasibleOrUnbounded off, to tell the two apart
```

## Judging a point

To ask whether a point of your own is feasible, integral, or neither, without solving, use
`model.assess(point)` ([Warm starts](warm-starts.md#judging-a-point-first)).

## The calls

| to | write | there where |
|---|---|---|
| prove a model infeasible | `model.dual_ray()` | a simplex run found it infeasible |
| find an infeasible subsystem | `model.compute_iis()` | always asked; the strategy says how hard |
| show a model unbounded | `model.primal_ray()` | a simplex run found it unbounded |
| range an optimal basis | `model.ranging()` | a simplex run ended optimal |
| read a ray | `ray[h]`, `ray.has_value(h)`, `ray.entries()` | |
| read a ranging | `ranging[x].cost`, `ranging[c].bound`, `ranging.variables()`, `ranging.constraints()` | |
| read a subsystem | `iis.constraints()`, `iis.variables()`, `iis.bound(h)`, `iis.reduction()` | |
| have the simplex method leave them | `set(RunSettings::kPresolve, OnOffChoose::kOff)`, `set(RunSettings::kMethod, Method::kSimplex)` | |
