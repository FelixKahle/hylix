# The documentation of hylix

hylix is a C++23 library for writing linear and mixed-integer programs and solving them with HiGHS. These
pages come in four kinds: a tutorial to start with, guides for a task at hand, reference to look things up,
and explanation to read once for the reasons. Every piece of C++ on them is a run of lines of one of the
[example programs](../examples/README.md), which are built and run as tests.

## Start here

| page | for |
|---|---|
| [Getting started](getting-started.md) | from an empty folder to a first model that builds, solves and prints its answer, step by step |

## Guides

Each answers "how do I ..." for one topic, the common case first, and ends with a table of its calls.

| page | how to |
|---|---|
| [Getting hylix into a project](guides/installing.md) | add the library by a copy, by `FetchContent` or from an install; what a compiler must have; the build's options |
| [Modelling](guides/modelling.md) | make a model; add variables, bounds, expressions, constraints and the objective; name and read them |
| [Arrays and maps](guides/arrays-and-maps.md) | add arrays and maps of variables and constraints, index, slice and select them, sum and weigh them, name them by your own keys |
| [Logic](guides/logic.md) | use binaries and literals, the logic helpers, indicators, and the and and the or of binaries |
| [Solving](guides/solving.md) | solve, tell how a run ended, read values, duals and statistics, and follow a tree search's better points |
| [Stopping](guides/stopping.md) | end a run by a limit, a deadline, a stop token from another thread, or a function that watches its progress |
| [Threads](guides/threads.md) | set how many threads a run uses, solve several models at once, and know what happens when a thread ends |
| [Settings](guides/settings.md) | set and read options, find the family of one, and know what is withheld and why |
| [Logging](guides/logging.md) | send HiGHS's log to a function, a file or nowhere, and keep its banner off the console |
| [Warm starts](guides/warm-starts.md) | start a run from a full point, part of a point or a basis, and judge a point first |
| [Editing](guides/editing.md) | change bounds, costs, kinds and coefficients, remove elements, and solve again; why ids stay |
| [Diagnosing a model](guides/diagnostics.md) | find an infeasible subsystem, a dual or a primal ray, and the ranging of an optimal basis |
| [The matrix](guides/matrix.md) | read HiGHS's arrays with no copy, add rows and columns in bulk, change entries, make a model from arrays |
| [Files](guides/files.md) | write and read LP and MPS files, and know what each format holds and when a write is refused |

## Reference

| page | for |
|---|---|
| [Preconditions](reference/preconditions.md) | what is checked, when, and what is undefined in a release build; how to develop against a build with assertions |
| [Ranges](reference/ranges.md) | every range the library offers: what it walks, its concept, whether it is borrowed, what ends it |
| [Glossary](reference/glossary.md) | the words the pages use: tree search, relaxation, presolve, basis, incumbent, ray, ranging, id, handle, ... |
| [The API reference](reference/api.md) | building the reference from the headers, and finding your way in it |
| [Examples](../examples/README.md) | fourteen complete programs, and a table from a task to the program that does it |
| [Changelog](../CHANGELOG.md) | what each version holds |

## Explanation

| page | for |
|---|---|
| [Design](explanation/design.md) | how the library is built and why: where the model lives, the two halves, ids and positions, outcomes and settings as types, and what each costs |
| [HiGHS](explanation/highs.md) | what the library found in HiGHS, what it stands in front of, and what of HiGHS's behaviour shows through |
| [What building a model costs](explanation/performance.md) | one measurement of each way of adding rows, against HiGHS called by hand, and what it says about how to write a large model |

## Working on hylix

| page | for |
|---|---|
| [Contributing](contributing.md) | building and testing with the presets, the checks, the style in brief, and how a change is made |
