# Glossary

The words these pages use, each in a few plain sentences. A page links a term here where it first uses it.

## Basis

A choice of which variables and constraints the simplex method holds "basic", free to take any value, while
the rest sit at one of their bounds. The simplex method moves from basis to basis; the last one it reaches
describes the optimum. A `Basis` holds a status per variable and constraint, and can start a later run ([Warm
starts](../guides/warm-starts.md)).

## Branch-and-bound

See [tree search](#tree-search).

## Dual

A price per constraint at the optimum of a continuous model: how much the objective would change per unit the
constraint's bound is moved, as long as the [basis](#basis) stays. Read as `duals[c]`
([Solving](../guides/solving.md#duals-and-reduced-costs)).

## Elastic form

A copy of a model in which every bound may be broken at a cost, so that it always has a point. The search for
an [irreducible infeasible subsystem](#irreducible-infeasible-subsystem) solves it to find which rows had to
be broken ([Diagnosing a model](../guides/diagnostics.md)).

## Handle

What a program holds to name a variable or a constraint. A `Variable` is the handle of a variable and also
what expressions are written with; a `ConstraintId` is the handle of a constraint. A handle names its element
for good, also after others are removed. See [id](#id).

## Id

The number a model gives a variable or a constraint when it adds it: the count of variables, or constraints,
added before it. It is never given again, so it names its element for good. `VariableId` and `ConstraintId`
are two types, so one cannot be taken for the other. An id is not a [position](#position).

## Incumbent

The best feasible point a [tree search](#tree-search) has found so far. A search hands each better one to the
model's incumbent handler; a run that stops early keeps the last as `Stopped::incumbent`.

## Irreducible infeasible subsystem

A set of constraints and variable bounds that cannot hold together, and from which nothing can be dropped
without leaving a set that can. It points at why a model is infeasible ([Diagnosing a
model](../guides/diagnostics.md)).

## Lent

What the library offers a user. A type or function is lent where `hylix/hylix.h`, the one header you include,
includes its header; other headers of the library exist only to build those ([The API reference](api.md)).

## Light test

HiGHS's quick look for an infeasible subsystem, the default of `compute_iis`: a variable whose bounds cross, a
row with no variable that excludes 0, or a row its variables' bounds cannot meet. It solves nothing, and finds
only what one row or one variable shows by itself.

## MIP

A mixed-integer program: a linear program in which some variables must take whole numbers. HiGHS solves one by
a [tree search](#tree-search).

## Position

Where a variable or a constraint stands in HiGHS now: its column or its row. A position moves when an element
before it is removed; an [id](#id) does not. The types are `Column` and `Row` ([The
matrix](../guides/matrix.md)).

## Presolve

A pass HiGHS makes before it solves: it removes what it can prove fixed or redundant, solves the smaller
model, and maps the answer back. It finds many infeasible and unbounded models on its own, without leaving a
[basis](#basis) or a [ray](#ray). `RunSettings::kPresolve` switches it.

## Ranging

How far each cost and each bound of a model can move before the optimal [basis](#basis) changes, with the
objective at each end ([Diagnosing a model](../guides/diagnostics.md#how-firm-an-optimum-is-ranging)).

## Ray

A direction that proves something. A primal ray is a direction along which the objective improves without end,
so the model is unbounded. A dual ray is a set of multipliers of the constraints whose sum cannot hold, so the
model is infeasible ([Diagnosing a model](../guides/diagnostics.md)).

## Reduced cost

What one more unit of a variable would cost in the objective at the optimum, its cost less what its column is
worth at the [duals](#dual). Read as `duals.reduced_cost(x)`.

## Relaxation

The model with every integer variable taken as continuous. Its optimum bounds the optimum of the [MIP](#mip);
the [tree search](#tree-search) solves many of them. `RunSettings::kSolveRelaxation` solves only it.

## Tree search

How HiGHS solves a [MIP](#mip), also called branch-and-bound: it solves the [relaxation](#relaxation), splits
on a variable whose value is fractional into two smaller models, and so on, keeping the best whole point
found, the [incumbent](#incumbent), and dropping every part that cannot beat it. Each part is a node. Its
limits are `MipSettings`.

## View

A type that reads data another object owns, without copying it: a `Solution` reads HiGHS's arrays, a slice of
an array reads its block of ids. A view holds until what it reads changes; its documentation says what ends
it.
