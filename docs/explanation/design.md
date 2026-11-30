# How hylix is built, and why

This page explains the shape of the library: where the model lives, how the headers and the compiled code
divide the work, why ids are not positions, why an outcome is a type, why every setting is typed, and what
each of these costs. It is meant to be read once, start to finish. The guides say how to use each part; this
page says why it is the way it is.

## The model lives in HiGHS

HiGHS already holds a model and edits it in place: it adds rows and columns, changes bounds and costs, removes
elements, and keeps its basis through all of it, so that the next solve is warm. A wrapper that kept a model
of its own and copied it into HiGHS before each solve would hold every number twice, would need a log of what
changed, and would make "which copy is true" a question.

So `Model` is a facade. It keeps no copy of the model. Every add and edit is a call into HiGHS, every read
asks HiGHS, and `model.get(setting)` reads HiGHS's live option. What the library keeps besides is what HiGHS
has no place for: the table from ids to positions, a few buffers it reuses, and the handlers you set.

## Two halves

Your code never includes a header of HiGHS, and needs none of its include directories. Everything of HiGHS
stands behind one pointer, `std::unique_ptr<Backend>` in `Model`, where `Backend` is declared in a public
header and defined only in the library's compiled files.

The library has two halves:

| half | what | where | built by |
|---|---|---|---|
| typed | ids, expressions, constraints, collections, outcomes, settings, views | headers: templates and small inline classes | your compiler |
| compiled | every function that needs HiGHS | a few `.cc` files | the library's build, once |

A compiled file exists for one reason: its code calls HiGHS. Everything else is in a header, inline and
`constexpr` where it can be, so that an expression inlines into the loop that builds it. A template in a
header reduces its argument to plain typed data, such as a buffer of terms, a `Bounds` and a name, and calls a
private member that is defined in a compiled file. `add_constraint` appends its expression into the model's
row buffer and hands the buffer to such a member.

The build holds the line: every installed header is compiled on its own with what your compiler is given,
which has no include directory of HiGHS, so a header that reached HiGHS through any chain of includes fails
the build. HiGHS is linked privately, into a static hylix or a shared one alike.

Two more things keep the halves apart. The library is compiled without exceptions; HiGHS is compiled with them
and throws and catches inside itself, and nothing crosses the boundary. And no layout, signature or meaning of
an inline function depends on whether assertions are on, so your code built with assertions links a library
built without.

## Ids, not positions

HiGHS knows a variable by its column, its position among the columns it holds. Remove a column and every
column after it moves up one. A program that kept positions would, after a removal, hold handles that silently
name other variables.

So a model gives each variable and each constraint an id once and never again. The id of a variable is the
count of variables added before it, removing one renumbers nothing, and a removed id is dead for good. Every
member that takes a variable translates its id to HiGHS's column through a table, and in a build with
assertions checks there that the id was given and is alive. Arrays and maps of variables stay valid through
removals, since they are made of ids.

The cost is the table: per model, a 32-bit position for every id ever given and an id for every live position,
rewritten in one pass when something is removed; and one indexed load per term, in a pass over the terms that
runs anyway. The alternative, positions as ids, has no table and lets a handle you kept name another variable
after a removal without a word. The library takes the table. [The matrix](../guides/matrix.md) is where
positions show, as types of their own, `Row` and `Column`, so that a position is never taken for an id.

## A variable and its id are two types

`VariableId` is a value: it compares, orders, hashes and prints. `Variable` is a leaf of an expression:
`x == y` is a constraint, not a `bool`. One type cannot be both, so neither pretends; `x.id() == y.id()` asks
whether two handles are one variable.

A constraint has no arithmetic, so its handle is its id, `ConstraintId`. What a comparison gives before it is
added is a `LinearConstraint`, an expression and its bounds. A binary has its own type, `BinaryVariable`, so
that negation and the logic helpers refuse a continuous variable at compile time.

An id carries no model. That a variable belongs to the model it is handed to is a precondition, checked with
assertions as far as it can be: an id the model never gave, or removed, is caught; a handle of another model
whose number this model has also given is not, in any build.

## Expressions cost what they hold

`x + 2 * y - z` is a small value on the stack, a tree of nodes that writes its terms into whatever receives
it: the row buffer of a constraint, the objective, a `LinExpr`. Written inline, an expression allocates
nothing. `sum` and `dot` hold views of their ranges and walk them when used. `LinExpr` is the one expression
that owns its terms, for the program that builds one term by term.

An expression is not canonical: it may name a variable twice. It is merged once, when the model takes the row,
by a sparse accumulator over the columns, in `O(terms)`, with no sort: each variable once with the sum of its
coefficients, and none whose sum is exactly zero. The row reaches HiGHS in one call, in the order its
variables were first named, the same on every run. Once the model's buffers have grown, adding a constraint
allocates nothing of the library's own; HiGHS copies the row into its own storage.

A plural add, `add_constraints` over a range or an `Extents`, gathers every row and makes one call into HiGHS
for all of them.

## No sense, one chain

HiGHS holds every row as `lower <= row <= upper`, either end possibly infinite. So does the library: a
constraint is an expression and a `Bounds`, and `<=`, `>=` and `==` are three ways to make one. There is no
sense anywhere.

The comparisons chain only as mathematics writes a range: `0 <= e <= 10`. C++ reads `x <= y <= 5` as
`(x <= y) <= 5`, which would quietly drop the `<= 5`; the type of a constraint records which end is still
open, and every other chain does not compile. A lower bound above the upper is a value of `Bounds`, the empty
interval, which HiGHS keeps and answers as infeasible; it is not a precondition.

## Arrays and maps are views of a block of ids

`add_variables` adds a block of consecutive ids, so an array is its first id and its extents, and the id of
any element is arithmetic. A slice is the same with strides, and is itself an array. Nothing is stored per
variable.

A map stores its keys in the order given and a hash table from key to place. Everything it walks, it walks in
the order of the keys, never in the order of the hash table, so the same program builds the same rows on every
run.

An array is cut with a subscript and a map with `select`, and the difference is the cost. A cut of an array is
arithmetic. A cut of a map looks at every key each time it is walked. A subscript that looked the same on both
would hide a loop over all keys behind what reads like a lookup; `select` says that it searches.

## An outcome is a type

A run ends `Optimal`, `Stopped`, `Infeasible`, `Unbounded` or `InfeasibleOrUnbounded`, a `std::variant` of
five types. Only the first two hold a point. There is no `model.solution()` to call after an infeasible run,
so the mistake of reading one does not compile. `std::expected` carries only the failure of the solver,
`SolveError`: an infeasible model is an answer, not an error.

The same line runs through the rest. A query a run may not have left an answer for (a ray, a ranging, a basis)
gives a `std::optional`. Data from outside that may be wrong (a compressed matrix, a file, a basis, an
indicator's big-M) gives a `std::expected` with the reason. A mistake the caller could avoid by reading the
documentation is a precondition ([Preconditions](../reference/preconditions.md)). And the library throws no
exception.

## Views, not copies

A `Solution`, a `DualSolution` and the matrix views lend HiGHS's own arrays as typed ranges. Reading one value
is two loads, inline, with no call into the library. The price is a lifetime: a view holds until the model is
next changed in a way that may move or replace those arrays, and its documentation lists what does.
`to_assignment` keeps a point past that; a ray, a ranging, a basis and an infeasible subsystem are owning
values from the start, since HiGHS writes them into arrays the caller hands it.

## Every setting is typed

Each option of HiGHS the library lends is a constant of a family, `MipSettings::kRelativeGap`, whose type says
what it holds: a `Limit<Seconds>` and not a `double` that is infinite where there is none, an `enum class` and
not a string, a `Flags<E>` and not an integer of bits, a `ThreadCount` and not an `int` that could be a node
limit. No function takes an option's name, not even as an escape hatch: what is lent is typed, and what is not
lent cannot be set. A test walks HiGHS's own list of options and fails on one with neither a constant nor a
written reason to withhold it, so a new HiGHS cannot add an untyped option unnoticed.

The library changes no default of HiGHS. A new model logs to the console, picks its method and uses every
physical core, as HiGHS does untold.

## Threads are a setting, and the scheduler is the library's business

HiGHS keeps one scheduler of threads per thread that solves, sized once, in hidden per-thread state, and fails
a run whose thread count disagrees with it. That is a property of a thread posing as a setting of a model. The
library makes it a setting that works: `RunSettings::kThreads` travels with the model, the library makes the
solving thread's scheduler fit before a run, and ends it, waiting for its workers, when the thread ends.
[Threads](../guides/threads.md) has the details.

## Determinism

The same calls give the same answers after the same work. Rows are built in the order variables were first
named, a map walks in the order of its keys, and nothing walks a hash table's order. The one clock the library
reads is the steady clock, for a deadline and for the `elapsed` time a polled function is told, and only where
a solve was given one of them. A tree search's path may depend on how many threads it has, by default the
machine's physical cores; one thread makes it the same on every machine.

## What it costs

| what | cost |
|---|---|
| stable ids | per model, a 32-bit position per id ever given and an id per live element; one load per term when a row is added |
| adding a constraint | `O(terms)`, one call into HiGHS, no allocation of the library's own once its buffers have grown |
| adding many constraints | one call into HiGHS for all of them |
| a named block of `n` | `n` strings made and `n` names handed to HiGHS; nothing where no name is given |
| setting the objective | `O(variables + terms)`: every variable it does not name costs 0 |
| reading a value of a solution | two loads, inline |
| a view of the matrix | `O(1)` where HiGHS holds that orientation, one conversion, `O(nonzeros)`, otherwise |
| removing elements | one call into HiGHS and one pass over the table |
| writing a file | a copy of the model, `O(model)`, since HiGHS's writer changes the model it writes from |
| a solve with no stop condition | exactly one run of HiGHS |

## What is not supported

This is the one list; other pages link here.

- **Objectives:** no quadratic objective, and no several objectives with priorities or weights. A file holding
  a quadratic objective is refused by `Model::read`.
- **Variables:** no semi-continuous and no semi-integer variables. A file holding one is refused.
- **Constraints:** linear rows only. Over binaries there are the logic helpers (`at_least_one`, `implies` and
  their kin), which are linear rows, and three general constraints the library writes as linear rows itself:
  the indicator (`add_indicator`), AND and OR (`add_and`, `add_or` and the two that add a new binary). There
  is no absolute value, minimum, maximum, piecewise-linear function or SOS set, and none is read from a file.
- **Inside the search:** no lazy constraints and no user cuts.
- **The basis:** no reads of the basis's linear algebra (rows of its inverse, a reduced row, a solve with it).
- **Models:** no copy of a model; a `Model` can be moved, not copied.
- **Files:** LP and MPS only, and no compressed file, since the build of HiGHS has no zlib.
- **Solvers:** HiGHS only.
- **Platforms:** built and tested on Linux and macOS with GCC and Clang, and on Windows with clang-cl.
  Microsoft's own compiler is not supported: the library's own code is built with GCC, Clang or clang-cl only.

## See also

- [HiGHS](highs.md), for what the library found in HiGHS and stands in front of.
- [Preconditions](../reference/preconditions.md), for what is checked and when.
