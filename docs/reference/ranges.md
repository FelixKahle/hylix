# Ranges

Everything the library offers as a sequence is a C++ range, so a range-`for`, a `std::ranges` algorithm and
`sum` take it as it is. This page lists every one: what it walks, where you get it, the strongest range
concept it is held to (each is a `static_assert` beside its class), whether it is borrowed, and what ends it.

A **borrowed** range keeps its iterators valid after the range object itself is gone, so a temporary of it can
be walked and its iterators kept. A range that is not borrowed owns what it walks.

## The model and its collections

| range | walks | from | held to | borrowed | valid until |
|---|---|---|---|---|---|
| `IdBlock<I>` | consecutive ids | a plural add of constraints or of variables by columns | random access, sized | yes | for good: it is arithmetic on ids |
| `Grid<H, kRank>`: `VariableArray`, `BinaryArray`, `ConstraintArray` | its handles, row-major | `add_variables(Extents{...})`, `add_binaries`, `add_constraints(Extents{...}, ...)`, and any slice of one | random access, sized | yes | for good |
| `GridEntries` | indices and handle | `grid.entries()` | random access, sized | yes | for good |
| `ExtentsIndices<kRank>` | every index tuple of a shape, row-major | `extents.indices()` | random access, sized | yes | for good |
| `Keyed<H, Key>`: `VariableMap`, `BinaryMap`, `ConstraintMap` | its handles, in the order of the keys | `add_variables(keys, ...)`, `add_binaries(keys)`, `add_constraints_by_key` | random access, sized | no: it owns its keys | |
| `keys()` of a map | the keys | `map.keys()`, a `std::span` | contiguous | yes | while the map lives and is not assigned to |
| `KeyedEntries` | key and handle | `map.entries()` | random access, sized | yes | while the map lives and is not assigned to |
| `Selection` | the handles whose keys match | `map.select(...)`, `map.where(predicate)` | forward, walkable while `const` | no: it holds its pattern | while the map lives |
| `Product` | every combination of several ranges, the first slowest | `product(a, b, ...)` | forward; random access and sized where every part is | as its parts | while its parts are |
| `LiveVariables`, `LiveConstraints` | the live handles, in HiGHS's order | `model.variables()`, `model.constraints()` | random access, sized | yes | until the model next adds or removes an element of that kind |
| `LinExpr` | its terms | a `LinExpr` | contiguous, sized | no: it owns its terms | |

## The matrix

| range | walks | from | held to | borrowed | valid until |
|---|---|---|---|---|---|
| `RowEntries`, `ColumnEntries` | one row or column, as `Entry` by id | `rows[c]` of a `RowwiseMatrix`, `columns[x]` of a `ColumnwiseMatrix` | random access, sized | yes | the view it came from ends |
| `PositionEntries<P>` | one row or column, as `Entry` by position | `vector(row)`, `vector(column)` of a view | random access, sized | yes | the view it came from ends |
| `PositionColumn<P>` | one of HiGHS's index arrays, as positions | `columns()` of a `RowwiseMatrix`, `rows()` of a `ColumnwiseMatrix`, `positions()` of a `PositionEntries` | random access, sized | yes | the view it came from ends |
| `IdBlock<Row>`, `IdBlock<Column>` | every position | `rows()` of a `RowwiseMatrix`, `columns()` of a `ColumnwiseMatrix` | random access, sized | yes | for good |
| `CompressedMatrix<I>`: `CompressedRows`, `CompressedColumns` | its vectors | the matrix itself | random access, sized | no: it owns its arrays | |
| `CompressedVector<I>` | one vector, as `Entry<I>` | `matrix[k]`, or walking the matrix | random access, sized | yes | until the matrix is changed or ends |

When a view of the matrix ends is on the page [The matrix](../guides/matrix.md#how-long-a-view-lasts).

## What a run leaves

| range | walks | from | held to | borrowed | valid until |
|---|---|---|---|---|---|
| values of a range | the value of each variable of your range, in its order | `solution.values(range)`, `incumbent.values(range)` | as your range: random access where it is | as your range | the solution ends ([Solving](../guides/solving.md#how-long-a-solution-lasts)), or the handler returns |
| duals, reduced costs of a range | the dual of each constraint, the reduced cost of each variable | `duals.duals(range)`, `duals.reduced_costs(range)` | as your range | as your range | the dual solution ends |
| `AssignmentEntries` | variable and value, by id | `assignment.entries()` | random access, sized | yes | while the assignment lives and holds as many values |
| `PartialAssignment` | its variables and values, as `VariableValue` | the partial assignment | contiguous, sized | no: it owns them | until it is next changed |
| `BasisEntries<H>` | handle and status | `basis.variables()`, `basis.constraints()` | random access, sized | yes | while the basis lives |
| `RayEntries<H>` | handle and value | `ray.entries()` of a `DualRay` or a `PrimalRay` | random access, sized | yes | while the ray lives |
| `RangingEntries<H>` | handle and its ranging | `ranging.variables()`, `ranging.constraints()` | random access, sized | yes | while the ranging lives |
| the members of a subsystem | each member, with which of its bounds is part of it | `iis.constraints()`, `iis.variables()`, a `std::span` | contiguous | yes | while the `Iis` lives |

## Settings

| range | walks | from | held to | borrowed | valid until |
|---|---|---|---|---|---|
| `Flags<E>` | the enumerators that are set | a set of flags, as `IisSettings::kStrategy` holds | forward | yes | for good: it is a value |

## What is not a range

A lazy expression, `x + 2 * y` or a `sum`, is a tree that writes its terms into whatever receives it;
`LinExpr` is the expression that is a range. An outcome, a setting and a statistic are single values.
