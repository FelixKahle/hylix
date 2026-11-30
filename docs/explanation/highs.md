# What hylix does about HiGHS

This page goes through HiGHS behaviour by behaviour: what it refuses, what it accepts without a word, where
its own code cannot take what its interface admits, and what the library does in front of each. It ends with
what the library does not hide. A reader who has used HiGHS directly will recognise most of it.

Every behaviour here was read in HiGHS's sources and is pinned by a test that calls HiGHS itself, in
`hylix/backend/`. Moving the library to another HiGHS runs those tests first, and a behaviour that changed
fails one before it can reach a user's model.

## Which HiGHS, built how

The build fetches HiGHS 1.16.0 at a pinned hash and builds it with your compiler. `linked_highs_version()`
tells a program which one it holds. Some of HiGHS's build options are set, each for a reason:

| option | set | because |
|---|---|---|
| shared library | off | HiGHS is linked into hylix, static or shared, so nothing of it is a separate file to ship |
| extras as a second library loaded at run time | off | a library that hides HiGHS cannot ask you to ship a file to be found at run time |
| zlib | off | it would be looked for on the machine; the cost is that compressed model files are not read |
| HiPO, HiGHS's second barrier method, and the first-order method on a GPU | off | each needs a library the build does not fetch |
| 64-bit indices | off | the compiled files assert that HiGHS's index has 32 bits, so a model's counts stay below `2^31` |
| its tests, examples and executable | off | not the library's |

## What HiGHS refuses, and what stands in front

HiGHS answers an edit it cannot take with an error. The library holds each case by a type or a precondition,
so the call that would be refused is not made:

| HiGHS refuses | the library |
|---|---|
| a row or a column that names an index twice | merges every row before it is added; a `CompressedMatrix` is well formed by its type |
| an index past the last, or negative | translates every id through its table, which checks it with assertions on |
| a coefficient at or beyond `large_matrix_value` | a precondition against the model's live `kLargeMatrixValue` |
| a lower bound at or beyond `infinite_bound`, an upper at or below its negative | a precondition against the model's live `kInfiniteBound` |
| an empty name | never passes one: an empty name given where an element is added means no name |
| a value of an option outside its record's range | a precondition of `Model::set`, against HiGHS's own record |
| a set of changes that names an index twice | a precondition of the range form of `set_bounds` |

The limits are read from the model's live settings, so a program that raises `kLargeMatrixValue` moves the
precondition with it. What happens where a precondition is broken in a release build is on the page
[Preconditions](../reference/preconditions.md).

## What HiGHS accepts without a word

| HiGHS is handed | and does | the library |
|---|---|---|
| a lower bound above the upper | keeps the pair, and the model is infeasible when solved | allows it: an empty `Bounds` is a value |
| a cost at or beyond `infinite_cost` | takes it as infinite, without a warning | a precondition that a cost is finite; the threshold is in the docs |
| a finite bound beyond `infinite_bound` on its outer side | takes it as no bound | documents it; it is no mistake |
| a coefficient at or below `small_matrix_value` | drops it, warning in its log unless it is exactly zero | drops exact zeros itself; documents the rest |
| a name another element holds | accepts it with a warning; a lookup by it then finds nothing | accepts it; `find_variable` gives nothing; `write` refuses it |
| a NaN cost or coefficient | keeps it: HiGHS checks nowhere for NaN | a precondition on every number it takes. This is the one check with nothing behind it in a release build |
| a NaN bound | refuses it, only because no comparison with NaN holds | its own precondition all the same |

## Names

- **HiGHS knows no name as the empty string,** and refuses to be passed one, so the two cannot be told apart
  in it. The library makes the adds total: an empty name is not passed on, and a read never gives an empty
  name.
- **A name once given cannot be taken back:** HiGHS has no call that clears the name of a column or a row. So
  `set_name` of a variable or a constraint takes a name that is not empty, rather than accept an empty one and
  keep the old name in silence.
- **A lookup that finds no element, or two,** writes a line headed `ERROR` to HiGHS's log where the log is on.
  The library changes no default of HiGHS and leaves that line.
- **A HiGHS built with assertions checks its whole table of names on every name it is handed.** That is
  HiGHS's own `assert`, so it runs only where HiGHS itself is built without `NDEBUG`, as it is in a `Debug`
  build of a project that adds hylix as a subdirectory. The check walks every distinct name of the kind, and
  for each walks every name of the kind again: with `m` columns (or rows) in the model, one name costs
  `O(m²)`, and naming a block of `n` costs `O(n³)`. A release build of HiGHS pays `O(1)` per name.
- **HiGHS's writer names what has no name** in the model it writes from, and turns its matrix. `write` writes
  from a copy, so your model is as it was.

## How a run ends

| HiGHS reports | the library answers |
|---|---|
| `kOptimal` | `Optimal` |
| `kInfeasible`, `kUnbounded`, `kUnboundedOrInfeasible` | `Infeasible`, `Unbounded`, `InfeasibleOrUnbounded` |
| `kTimeLimit`, `kIterationLimit`, `kObjectiveBound`, `kObjectiveTarget`, `kUnknown` | `Stopped` with the reason of the same name |
| `kSolutionLimit` | `Stopped` with `kSearchLimit` |
| `kHighsInterrupt`, which HiGHS sets on a search of its own that another ended | `Stopped` with `kUnknown` |
| `kInterrupt` | `Stopped` with `kStopToken`, `kDeadline` or `kPollFunction`: whichever of your conditions the library acted on |
| `kModelEmpty` | decided by the library, below |
| `kMemoryLimit`, and the statuses of an error | a `SolveError` |

- **HiGHS answers every model with no column as empty,** at once, whatever its rows, and clears its solution.
  But a row with no variable has the value 0, and `2 <= 0` does not hold. So the library reads the rows'
  bounds: optimal, at the objective's constant, where every row admits 0 within the primal feasibility
  tolerance, as HiGHS judges a row whose columns are all fixed; infeasible otherwise. It is the one outcome
  the library computes rather than reads.
- **HiGHS ends a tree search with one status for four limits:** nodes, stall nodes, leaves and improving
  solutions. A run stopped by a node limit has reached no limit on solutions, so the library names the reason
  for what it is, `kSearchLimit`.
- **HiGHS knows only "interrupted".** The library knows which of the caller's conditions it acted on and says
  so.

## Clocks

HiGHS's run clock for a continuous model runs on from one run to the next, so a time limit would hold the
total of every run since the model was made, and the run time reported would grow. The library zeroes HiGHS's
clocks before each run: the time limit and the reported time are of that run alone.

## Callbacks, stopping and progress

- **Only an interrupt callback may stop a run.** HiGHS asserts that no other callback asks to stop. So an
  incumbent handler stops a run by asking a `std::stop_source` whose token the solve was given.
- **HiGHS decides when it asks.** The simplex method asks about once an iteration, the barrier method at its
  interrupt checks, the tree search where it checks its limits and never inside a sub-search. A stop takes
  effect soon, not at once.
- **The first-order methods never ask.** No condition of a solve can end one; a time limit or an iteration
  limit does.
- **HiGHS marks what it does not know** with -1 or an infinity. The library turns each into an absent
  `optional`, so no program compares a count with a sentinel.
- **HiGHS reports the objective of the scaled model** to its callbacks where a scale exponent is set
  (`RunSettings::kObjectiveScaleExponent`, `kBoundScaleExponent`). The library undoes the scaling, for a
  `Progress` and an `Incumbent` alike.
- **HiGHS logs its banner before a handler is in place,** so no log handler sees it
  ([Logging](../guides/logging.md#highss-banner)).

## Starts and bases

- **HiGHS never refuses a basis of the right size.** It repairs one with too few, too many or dependent basic
  elements. The one refusal is the library's: a basis whose variables and constraints are not the model's as
  it stands, because one was added or removed since it was taken.
- **Every basis is handed over as what HiGHS calls an alien basis,** which HiGHS checks and repairs; the
  library relies on HiGHS sizing its own basis on every change of the count of columns, which a test pins.
- **A start lasts until the model's data is edited,** and HiGHS keeps its basis through an added row, a
  changed bound and an added column, so a run after an edit is warm with no call of the caller's.
- **After a tree search HiGHS holds no valid basis,** so `current_basis()` is absent there.

## Where HiGHS's own code cannot take what its interface admits

In each of these HiGHS would read past an array or stop at an assertion of its own. The library stands in
front:

| HiGHS, asked | would | the library |
|---|---|---|
| for a ray it does not have | solve the model again with its costs zeroed, then assert that a factor exists, which fails where that solve never reaches the simplex method | asks only where a ray is recorded and a factor is there, which HiGHS tells without solving; otherwise answers absent. A ray is what the last run left, and asking never solves |
| for ranging after the barrier or a first-order method | compute it from the factor of an earlier simplex run | answers absent |
| for ranging with its matrix row-wise | read the matrix as if it were column-wise | turns the matrix first |
| for an infeasible subsystem with its matrix row-wise | read past its arrays | turns the matrix first |
| for a subsystem under a strategy that names neither the model's form nor the reduction | stop at an assertion where its light test finds nothing | the setting's range excludes such a strategy |
| to reduce a subsystem of a model with an integer variable | stop at an assertion where the relaxation of a part is feasible | refuses, `IisError::kReductionOfMixedInteger` |
| to reduce a subsystem of a model that holds a constraint with no bound | stop at an assertion where its first solve stops early | refuses, `IisError::kFreeConstraint` |
| to run, after a removal emptied a kind of element that had names, with a pair of crossing bounds | read a name past the end of a vector it emptied and keeps | rebuilds HiGHS's model from a copy, once, where such a removal happens |
| for a limit of 0 on the reductions of a restart's presolve | restart the tree search for ever, and stop at an assertion | the range of `PresolveSettings::kRestartReductionLimit` starts at 1 |
| for a scale exponent beyond ±511 | turn a zero of the model into a NaN for good, through a product no `double` holds | the range of the scale exponents stops at ±511 |
| for a barrier dualization of choose, on, or HiGHS's test value | stop at an assertion of the barrier method | `BarrierDualization` has no enumerator for them |

## The matrix

- **HiGHS holds its matrix column-wise or row-wise and turns it in place.** A run, making a model whole and
  changing one coefficient each turn it column-wise. Rows added to a column-wise matrix are inserted in place
  unless they outnumber what is held, and then HiGHS turns it. The library's views name their orientation, and
  asking for the other one may cost a conversion, `O(nonzeros)`.
- **A change that adds or removes an entry costs the whole matrix,** and HiGHS has no batch of such changes.
  The docs of `set_coefficient` say so, and point to making a new model from arrays.
- **HiGHS checks nothing of what a scaling produces:** a coefficient scaled past the large matrix value is
  kept, and the next run fails; a finite bound scaled past the infinite bound becomes no bound. The scalings
  have preconditions that keep every scaled number within the model's limits.
- **HiGHS's `addRow` copies the row** into vectors of its own on every call. That is the one allocation of an
  add once the library's buffers have grown.

## Settings

- **Options are keyed by strings in HiGHS,** of four value types, each with a record of its least, default and
  greatest value. The library lends each as a typed constant, reads the ranges from HiGHS's records where it
  checks them, and narrows a range only where HiGHS's code excludes what the record admits.
- **The same value travels differently in different options.** "No limit" is `+inf` in most, `-inf` in
  `objective_target` and `-1` in the reduction limits of presolve; off, choose and on are words in `presolve`
  and codes in two options of the simplex method. Each setting knows its own form, and you pass a `Limit` or
  an `OnOffChoose` to each alike.
- **HiGHS's own reset forgets the name of the log file and goes on writing to it.** `reset_settings` closes
  the file first.

## Threads

HiGHS keeps one scheduler of threads per thread that solves, made at the size its first solve asks, kept until
that thread ends. A run whose count of threads disagrees with the scheduler there fails before it starts. When
the owner thread ends, HiGHS tells the workers to stop and detaches them, without waiting. And a thread's
scheduler is made at HiGHS's own choice of size, the physical cores, where nothing says otherwise.

The library makes the count a setting of the model and makes the solving thread's scheduler fit before each
run where the model sets one; it ends the scheduler of a thread that solved, waiting for its workers, when the
thread ends, except in a forked child, which has no workers, in a thread that ends inside a run, and on Windows,
where a thread ends under the loader lock that each worker must take to end, so that no wait there would
return. No header
of HiGHS's `parallel/` folder is included anywhere: HiGHS cancels a task there by throwing in inline code,
which code built without exceptions cannot catch. The scheduler is reached through HiGHS's compiled calls
alone. [Threads](../guides/threads.md) has what this means for a program.

## Files

The LP and MPS writers and readers of HiGHS lose some of a model without a word: the LP writer splits a
constraint with two bounds into two under new names and leaves out a variable nothing mentions; both drop a
constraint with no bound; MPS loses the kind of an integer variable with no cost and no entry; and some names
write but do not read back, a space in MPS, a leading digit or a keyword in LP. The library's `write` refuses
each, naming the element, and writes nothing ([Files](../guides/files.md)).

The readers take some things silently, and those are left as they are: the MPS reader reads a value that is no
number as 0, the LP reader leaves out a constant on the left of a constraint with a warning, and the MPS
reader keeps only the first row of the objective's kind.

## What the library does not hide

- **The banner,** once in a process, which a program keeps off the console as
  [Logging](../guides/logging.md#highss-banner) shows.
- **The `ERROR` line** of a lookup by a name that is not there, where the log is on.
- **The warnings** of a dropped coefficient and of a name held twice, in the log.
- **What a format cannot hold at all:** the order of variables in an LP file, a number written in decimal that
  may come back one rounding away, the model's name, which a read takes from the file.
- **HiGHS's defaults,** every one, and its log to the console among them.
- **That the first-order methods cannot be interrupted.**
- **That a big-M is hard on the solver.** An indicator is written with one, since HiGHS has no indicator of
  its own; the tighter the bounds, the better.
