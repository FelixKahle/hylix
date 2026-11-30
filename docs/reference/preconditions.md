# Preconditions

What the library checks, when it checks it, and what happens where a condition is broken in a build that does
not. The short of it: **develop and test against a build with assertions on.** There, every broken
precondition stops the program with a message that names the function you called and the values you gave it.
In a release build the same mistake is undefined behaviour.

## Three ways a condition is held

Every function of the library says what it needs. A condition is held by the first of these that fits:

1. **By a type, so the mistake does not compile.** A variable and a constraint have different id types; a
   continuous variable cannot enter a logic helper; a setting takes its own type and no other; a solution is
   reached only through an outcome that has one; `x < 3` and `x <= y <= 5` do not compile. Most of the
   library's types exist for this, and most mistakes stop here.
2. **By a check in a build with assertions.** What a type cannot hold is a precondition, written as `@pre` in
   the function's documentation, each with its check in the body. With assertions on, the check runs; without
   them, it is taken as given.
3. **By a refusal, for data from outside.** A table the program received and cannot hold by construction is
   checked in every build and refused with a reason: arrays handed to `CompressedRows::make`, a file handed to
   `Model::read`, a basis handed to `set_basis`, an indicator whose big-M cannot be written. These answer with
   a `std::expected`, and a refusal is never undefined.

An outcome is never an error either: an infeasible model, an empty interval of bounds, a run stopped by its
limit are answers, and none of them is a precondition.

## Building with assertions

Assertions are on wherever `NDEBUG` is not defined: in CMake's `Debug` build type, and off in `Release`,
`RelWithDebInfo` and `MinSizeRel`. The library's checks are of two kinds by where they stand:

- **in its headers**, in templates and inline code your compiler reads: these follow your build;
- **in its compiled files**, in the parts that call HiGHS: these follow the build of the library.

So the build to develop against has both on. Add hylix to your project as a subdirectory ([Getting hylix into
a project](../guides/installing.md#route-1-a-copy-inside-your-project)) and build your project as `Debug`: the
library is then built with your build type, and every check is on. A release build of yours builds it without.
Code built with assertions links with code built without, so a mix works, with the checks of the half that has
them.

**A debug build is slow, HiGHS most of all.** It builds HiGHS unoptimised and with HiGHS's own assertions on,
and one of those checks HiGHS's whole table of names on every name it is handed: with `m` named columns in the
model, naming one costs `O(m²)`, and naming a block of `n` costs `O(n³)`
([HiGHS](../explanation/highs.md#names)). Every solve is far slower too. So develop and test against small
models in `Debug`, and build and solve large ones in `Release`; where a large model must run in `Debug`, leave
its elements unnamed.

AddressSanitizer finds what no check can: a view read after the model it views was changed. To use it, build
the whole program with it, the library and its dependencies included, as hylix's own debug presets do. For a
project that adds hylix as a subdirectory:

```sh
cmake -S . -B build-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_CXX_FLAGS=-fsanitize=address -DCMAKE_C_FLAGS=-fsanitize=address \
    -DCMAKE_EXE_LINKER_FLAGS=-fsanitize=address
cmake --build build-debug
```

## What a failed check looks like

A check that fails writes a message to the standard error, through Abseil's logging, with the file and line of
the check, and ends the program. The message says which function you called, the condition it broke, and the
values: for example, ``called `Model::set_bounds` with variable 1, which was removed``. A check of the
library's own invariants reads ``... should ...``; one of those firing is a defect of the library, not of your
code, and worth a report.

## Where a release build is undefined

The library pays no branch in a release build for a mistake the caller could avoid by reading the
documentation. Each precondition below is checked with assertions on and is undefined behaviour without them.
Each is stated under `@pre` on the function it concerns.

| the condition | what breaking it does in a release build |
|---|---|
| a variable or a constraint handed to a model is one of that model's, and was not removed | a read or a write out of bounds, or of another variable |
| a coefficient, a cost or a bound is not NaN; a coefficient and a cost are finite | whatever HiGHS makes of it |
| a coefficient lies below the model's large matrix value in size; a lower bound lies below its infinite bound, and an upper above the negative of it | HiGHS refuses the edit. A refused change leaves the model as it was. A refused add leaves the model's ids one ahead of what HiGHS holds, so every later read or edit by id reaches another element, or past the last |
| the model's counts of variables, constraints and nonzeros stay below `2^31 - 1` | an index that wraps inside HiGHS |
| a view is read before what it views is changed or destroyed | a stale or dangling read |
| a key handed to a map's `operator[]` is one of its keys; an index handed to an array lies within its extent | a read past the table, or the id of another variable |
| a model that was moved from is only destroyed or assigned to | a read through a null pointer |
| a handler calls no model: no member of the model being solved, and no `solve`, `compute_iis`, `on_log`, `on_incumbent` or `clear_handlers` of any model | whatever HiGHS makes of an edit under a running solve, a run started inside a run, or a lock taken twice |
| the value of a setting is not NaN, is an enumerator of its enum, and lies within the range the setting's doc gives | HiGHS refuses the value and the setting stays as it was, or keeps it, and a run does whatever HiGHS's code makes of a value it excludes |

Three more conditions are checked in no build, not even with assertions on. Breaking one is undefined in every
build:

| the condition | what breaking it does |
|---|---|
| a model is used by one thread at a time; while it solves, another thread touches only the stop token the solve was given | a data race on the model and on HiGHS's state |
| a forked child of a thread that solved does not solve, and leaves by `_exit` or `exec` | the child has the thread's scheduler state and none of its workers: whatever HiGHS makes of that |
| nothing the library is handed throws: a handler, a polled function, a function handed to a plural add, a function that gives a coefficient to `dot`, and the hooks that print or hash a key | the library is built without exceptions and catches nothing, so the exception passes through code not written for it: the model is left in a state nothing describes, or the program ends |

What each means for you:

**An id of the model, alive.** A build with assertions catches an id the model never gave, a default-made
`VariableId{}` among them, and one it removed, with the name of the function and the id. Ids are never given
twice, so a handle kept from before a removal is caught, not taken for another element. What no build catches
is a handle of another model: an id is a number counted per model and carries no model, so where this model
has given the same number, the handle is taken for this model's own element, silently. Keep each model's
handles with the model.

**Not NaN, finite.** HiGHS checks nowhere for NaN, and keeps a NaN cost or coefficient it is handed. There is
nothing behind the library's own check, so a NaN that reaches a release build reaches HiGHS as it is.

**Within the model's limits.** HiGHS refuses a coefficient at or beyond its large matrix value, `1e15` unless
`ModelLimitSettings::kLargeMatrixValue` is changed, and a finite bound at or beyond its infinite bound, `1e20`
unless `kInfiniteBound` is changed. The library checks against the live values. A refused change, a bound or a
coefficient, leaves the model as it was; `replace_row`, which is several calls, can leave a row partly
replaced. A refused add is worse: the library gives the id whatever HiGHS answers, so from then on its ids are
one ahead of HiGHS's elements, and every later call by id reaches the wrong element. A bound beyond the
infinite bound on its outer side, such as an upper bound of `1e25`, is no mistake: HiGHS takes it as no bound.

**Counts below `2^31 - 1`.** HiGHS's indices are 32-bit. A model of two billion variables, constraints or
nonzeros is past what it can index.

**Views read in time.** A `Solution`, a `DualSolution`, a `RowwiseMatrix` and a `ColumnwiseMatrix` lend
HiGHS's arrays with no copy. What ends a solution is listed in
[Solving](../guides/solving.md#how-long-a-solution-lasts), what ends a view of the matrix in [The
matrix](../guides/matrix.md#how-long-a-view-lasts). An expression built with `sum` or `dot` views the ranges
it was given, so it must not outlive them. Clang warns where such a view is returned from the function whose
local it views; AddressSanitizer finds the rest.

**Keys and indices.** `map[key]` assumes the key is there; `map.find(key)` is the lookup that may miss.
`array[i, j]` assumes each index is within its extent.

**A moved-from model.** After `Model b = std::move(a);`, `a` may only be destroyed or given a new model.

**A handler calls no model.** A polled function, a log handler and an incumbent handler run inside a solve.
They are handed what they report and never the model, but nothing stops one from capturing a model. Calling a
member of the model being solved there, an edit or a read, breaks a precondition of every member, checked with
assertions on; destroying it or assigning to it there is checked nowhere. Starting a run of another model, or
giving any model a handler, breaks the preconditions of `solve`, `compute_iis`, `on_log`, `on_incumbent` and
`clear_handlers`. The rule to keep is the simple one: a handler calls no model, not this one and not another.
To stop a run from a handler, ask a `std::stop_source` whose token the solve was given.

**Nothing you hand the library throws.** Your program may use exceptions; the functions you hand the library
may not let one out. Catch inside a handler, a projection or a hook what it may throw.

**Settings within range.** Each setting's documentation gives its range: HiGHS's own, and narrower where
HiGHS's code cannot take a value its record admits, with the reason. A value that is no enumerator of its
enum, made by a cast, breaks it too.

## Why a release build does not check

A check that runs in a release build costs a branch on every call, paid by every program that calls correctly,
for a mistake the documentation names. The library takes the line the standard library takes with `operator[]`
of a `std::vector`: checked where you develop, trusted where you ship. What it checks in every build is what
you could not have avoided: data from outside, which it refuses with a reason.

## See also

- [Getting hylix into a project](../guides/installing.md), for adding the library so that its checks follow
  your build type.
- [Design](../explanation/design.md), for the types that hold most conditions before a check is needed.
- [HiGHS](../explanation/highs.md), for what HiGHS refuses and what it keeps.
