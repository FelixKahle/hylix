# What building a model costs

This page records one measurement: the cost of handing rows to HiGHS, by each way the library offers. It is a
record of one run on one machine, not a promise. The design decides how the library is written; the numbers
show what that design came to.

## What is measured

The program is [`benchmarks/model_building.cc`](../../benchmarks/model_building.cc). Its work is fixed: 200000
rows of 8 terms each, over 8000 variables that already exist. It builds the same model six ways, five times
each, and reads every model back to hold that the six agree.

| way | what the program writes |
|---|---|
| HiGHS itself | `Highs::addRow` once a row, called by hand with no library between |
| inline expression | `model.add_constraint(1 * x[g, 0] + … + 8 * x[g, 7] <= bound)` once a row |
| `LinExpr` filled with `+=` | one `LinExpr` the program keeps, cleared and filled for each row, then `add_constraint` |
| `dot` over a slice | `model.add_constraint(dot(weights, x[g, kAll]) <= bound)` once a row |
| `dot` over a slice, one add | the same expression as the projection of one `model.add_constraints(rows, …)` |
| `from_rows` | `Model::from_rows` from compressed arrays the program already has |

For each way it prints the least and the middle time of the five runs, and what one run asked of the heap: the
library's requests and HiGHS's together, since both allocate on the calling thread.

## The numbers

Release build (`clang-release`), Apple clang 21, HiGHS 1.16.0, an Apple M3 Max, on 2026-11-29.

| way | least, ms | middle, ms | heap requests | bytes asked for |
|---|---:|---:|---:|---:|
| HiGHS itself, `addRow` by hand | 107.5 | 109.0 | 1800152 | 223330171 |
| inline expression | 118.6 | 119.3 | 1800206 | 229622155 |
| `LinExpr` filled with `+=` | 116.6 | 119.6 | 1800210 | 229622395 |
| `dot` over a slice | 115.8 | 116.5 | 1800206 | 229622155 |
| `dot` over a slice, one add | 19.7 | 20.4 | 168 | 118510048 |
| `from_rows`, arrays at hand | 15.1 | 15.3 | 152 | 65162271 |

A second run gave the same counts of requests and bytes, and times within two milliseconds of these.

## What they say

- **A row added through the library costs what HiGHS's own `addRow` costs.** HiGHS copies each row it is
  handed into vectors of its own, which is nine requests to the heap a row, whoever calls it. Over 200000 rows
  the library adds 54 to 58 requests to HiGHS's 1.8 million: its own tables growing. In time it adds about a
  tenth.
- **How the row is written costs nothing.** An expression written inline, a `LinExpr` filled term by term and
  a `dot` over a slice of an array take the same time and ask the heap for the same. Write the one that reads
  best.
- **One plural add is about six times faster than a row at a time.** `add_constraints` gathers its rows and
  hands them to HiGHS in one call, so HiGHS's cost per call is paid once: 168 requests in all, where a row at
  a time makes 1.8 million.
- **`Model::from_rows` is the fastest way in,** for a program that has its matrix as arrays already. The
  plural add, which builds those arrays from expressions on the way, takes a third longer.

So a model of a few hundred rows is written however it reads best. A model of many thousands of rows is
written with the plural adds, [`add_constraints`](../guides/arrays-and-maps.md), or made from arrays, as [the
matrix guide](../guides/matrix.md) shows.

## Running it

The benchmark is built with the rest (`HYLIX_BUILD_BENCHMARKS`, on where hylix is the top-level project). Read
it in a release build:

```sh
cmake --preset clang-release
cmake --build --preset clang-release --target hylix_benchmark_model_building
build/clang-release/benchmarks/hylix_benchmark_model_building
```

It takes a few seconds. An argument is the count of rows in place of 200000; every build runs the program once
with 2000 rows as a test, which holds that it runs and that the six ways build the same model. Nothing fails
on a number.
