# The API reference

The reference of every type and function is generated from the headers by Doxygen; no page of it is written by
hand. This page says how to build it and how to find your way in it.

## Building it

From the repository root, with Doxygen installed (1.18 was used):

```sh
doxygen docs/Doxyfile
```

It reads every header under `hylix/` and writes HTML to `build/docs/html/`; open `build/docs/html/index.html`.
It fails on any warning: an item without documentation, a parameter not described, a command Doxygen does not
know.

## What is interface

`hylix/hylix.h` is the one header you include, and the map of the library: it includes the headers of what the
library [lends](glossary.md#lent) and nothing else. A header is interface exactly where that file includes it.
The reference also shows the headers those include for their templates' bodies, the implementation; their
names stand in the namespace `hylix` too, but they are not for you to use. The library's private headers,
under `hylix/backend/` and `hylix/testing/`, are left out of the reference, as they are of an install.

Start at `hylix::Model`, in `hylix/model/model.h`: every member is declared there with its contract.

## How the headers are laid out

The folders are the library's layers, each using only those above it in this table:

| folder | holds |
|---|---|
| `hylix/foundation/` | numbers, the ids `VariableId` and `ConstraintId`, a block of ids, printing |
| `hylix/expression/` | `Variable`, `BinaryVariable` and `Literal`, `LinExpr`, the operators, `sum`, `dot`, the value at a point |
| `hylix/constraint/` | `Bounds`, `LinearConstraint`, the comparisons, `between`, `within`, the logic helpers |
| `hylix/collection/` | `Extents`, `kAll` and `Slice`, arrays (`Grid`), maps (`Keyed`), `product`, and the aliases `VariableArray` and kin |
| `hylix/matrix/` | `Row` and `Column`, `Entry`, `CompressedMatrix`, the row-wise and column-wise views |
| `hylix/solve/` | the outcomes, `Solution`, statistics, stop conditions, starts and bases, rays, ranging, the infeasible subsystem, events, `Setting`, `Limit`, `ThreadCount` |
| `hylix/solve/settings/` | the families of settings, one header each |
| `hylix/model/` | `Model`, `VariableSpec`, `ObjectiveSense`, the refusals of an indicator and of a file |
| `hylix/highs_version.h` | `linked_highs_version()`: which HiGHS the library holds |

## How a documentation comment reads

Each item's comment follows one pattern, so you know where to look:

- **The first sentence** states what the item guarantees.
- **The cost**, where a caller would care: which HiGHS call a member makes and what that costs, as
  `O(nonzeros)`, and whether it allocates.
- **What it ends**: for a call that changes what HiGHS holds, which views, solutions and starts it ends.
- **`@pre`**, one line per precondition, each checked in a build with assertions
  ([Preconditions](preconditions.md)). A line that ends "as the class says" points at the class's comment,
  which says what breaking it does in a release build.
- **`@invariant`**, on a type that keeps a pointer or a view: what it views and how long it holds.
- **A setting** gives HiGHS's meaning, its default and range, and HiGHS's own name of the option, for a reader
  who knows HiGHS.
