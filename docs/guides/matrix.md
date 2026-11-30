# The matrix

How to work with the constraint matrix directly, for a program that thinks in compressed arrays: read HiGHS's
own arrays with no copy, add rows and columns in bulk, change entries, and make a whole model from arrays. The
program is [`matrix.cc`](../../examples/matrix.cc), the workshop of doors `x` and windows `y` made from arrays
and then changed by its entries. A model built with expressions, as every other page shows, needs none of
this.

## Ids and positions

Four index types meet here:

| type | names | moves when another element is removed |
|---|---|---|
| `VariableId` | a variable, for good | no |
| `ConstraintId` | a constraint, for good | no |
| `Column` | where a variable stands in HiGHS now | yes |
| `Row` | where a constraint stands in HiGHS now | yes |

HiGHS knows an element only by its [position](../reference/glossary.md#position), which moves when an element
before it is removed. The library gives each element an id that does not move, and keeps a table between the
two. Positions are types of their own, so a place is never taken for an id; they print as `row 2` and
`column 1`. The model translates in `O(1)`: `column_of(x)`, `variable_at(column)`, `row_of(c)`,
`constraint_at(row)`. Element `c` of `model.variables()` is the variable at column `c`, and the same holds for
`constraints()`. Until something is removed, an id and its position are the same number.

## A matrix you own: `CompressedMatrix`

A `CompressedMatrix<I>` is a matrix in compressed form, three arrays of starts, indices and values, that is
known to be well formed: within each vector no index stands twice, and every value is finite and not zero. The
index type says the orientation, so rows cannot be handed where columns are asked:

| alias | each vector is | indexed by |
|---|---|---|
| `CompressedRows` | a row | `VariableId` |
| `CompressedColumns` | a column | `ConstraintId` |

It is made in two ways, and both establish that it is well formed.

**From arrays you received,** `CompressedRows::make(starts, indices, values)` checks them whole, in every
build, and gives the matrix or the first breach, naming the vector, the entry and the rule. Arrays from
outside are data, so this is a refusal and not a precondition:

```cpp
const std::expected<hylix::CompressedRows, hylix::MatrixBreach> broken =
    hylix::CompressedRows::make({0, 2, 1, 2}, {hylix::VariableId{0}, hylix::VariableId{1}}, {1.0, 1.0});
if (broken.has_value())
{
    std::cerr << "wrong answer: starts that decrease are no matrix\n";
    return 1;
}
std::cout << "refused: " << broken.error() << '\n';
```

prints `refused: row 2 starts at 1, before row 1 starts at 2`. The check costs `O(entries log v)`, `v` the
entries of the longest vector.

A `MatrixBreach` says why in fields a program reads: `rule`, a `MatrixRule` (`kLengthsDiffer`, `kNoStart`,
`kFirstStartNotZero`, `kStartDecreases`, `kEndNotEntryCount`, `kIndexTwice`, `kValueNotFinite` or
`kValueZero`); `vector` and `entry`, the places of the breach, each absent where the rule is of the arrays
whole; and `text`, the sentence it prints as.

**Built vector by vector,** `append(entries)` adds one vector from a range of `Entry<I>`, each an `id` and a
`value`. You vouch that its indices are distinct and its values finite and not zero, which a build with
assertions checks. `reserve(vectors, entries)` makes room first. Below, a row is appended this way.

What either proved is not proved again when the matrix is handed to a model.

## A model from arrays

`Model::from_rows(rows, row_bounds, variables, sense, offset)` makes a whole model in one call into HiGHS: no
row is merged and no id translated. It is the fastest way into HiGHS. The model's ids are `0 ... n-1` and
`0 ... m-1` in the order given. A new model's log is on, so a program that wants it quiet sets one up and
hands it to the form that takes a model, which keeps its settings and handlers. Here the rows of the workshop
are checked by `make` and the model made from them:

```cpp
const std::expected<hylix::CompressedRows, hylix::MatrixBreach> rows = hylix::CompressedRows::make(
    {0, 1, 2, 4}, {hylix::VariableId{0}, hylix::VariableId{1}, hylix::VariableId{0}, hylix::VariableId{1}},
    {1.0, 2.0, 3.0, 2.0});
if (!rows)
{
    std::cerr << "wrong answer: the rows of the workshop are a matrix: " << rows.error() << '\n';
    return 1;
}
const std::array<hylix::Bounds, 3> row_bounds = {
    hylix::Bounds::at_most(4.0),
    hylix::Bounds::at_most(12.0),
    hylix::Bounds::at_most(18.0),
};
const std::array<hylix::VariableSpec, 2> variables = {
    hylix::VariableSpec{.objective = 3.0},
    hylix::VariableSpec{.objective = 5.0},
};
// The model is set up before it is made from the arrays, so that nothing it does is logged.
hylix::Model quiet;
quiet.set(hylix::LogSettings::kOutput, false);
quiet.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
hylix::Model model =
    hylix::Model::from_rows(*rows, row_bounds, variables, hylix::ObjectiveSense::kMaximize, 0.0, std::move(quiet));
```

`Model::from_columns(columns, variables, row_bounds, sense, offset)` is the same from columns. Its handles are
read back from the model by position:

```cpp
const hylix::Variable x = model.variables()[0];
const hylix::Variable y = model.variables()[1];
const hylix::ConstraintId third_crew = model.constraints()[2];
```

## Reading HiGHS's arrays

HiGHS holds its matrix either row-wise or column-wise at any moment, and turns it in place. `model.rowwise()`
and `model.columnwise()` ask for one orientation and lend HiGHS's own arrays in it, with no copy. Where HiGHS
holds the other orientation, the call turns it first, `O(nonzeros)`, which is why both calls are non-`const`.

A `RowwiseMatrix` reads a row by its constraint, as entries by variable:

```cpp
const hylix::RowwiseMatrix by_row = model.rowwise();
for (const hylix::ConstraintId constraint : model.constraints())
{
    std::cout << constraint << ':';
    for (const hylix::Entry<hylix::VariableId> entry : by_row[constraint])
    {
        std::cout << "  " << entry;
    }
    std::cout << '\n';
}
```

A row is a random-access range; each read translates one column to its id, one load. `by_row.vector(row)`
reads a row by its position instead, as entries by column.

The three arrays are lent whole for a loop of your own: `starts()`, a `std::span<const std::int32_t>`;
`columns()`, HiGHS's 32-bit column indices read as `Column`s as they are read; and `values()`. Here each row's
value at a point:

```cpp
// HiGHS's own arrays under a loop of the program's: each row's value at x = 2, y = 6.
const std::array<double, 2> point = {2.0, 6.0};
const std::span<const std::int32_t> starts = by_row.starts();
const hylix::PositionColumn<hylix::Column> columns = by_row.columns();
const std::span<const double> values = by_row.values();
std::vector<double> activities;
for (std::size_t row = 0; row < by_row.row_count(); ++row)
{
    double activity = 0.0;
    for (std::int32_t entry = starts[row]; entry < starts[row + 1]; ++entry)
    {
        const auto place = static_cast<std::size_t>(entry); // a start is never negative
        activity += values[place] * point[columns[place].value()];
    }
    activities.push_back(activity);
}
```

The one cast there is what reading HiGHS's own arrays costs: HiGHS's indices are 32-bit, the library's
`std::size_t`.

A `ColumnwiseMatrix` is the mirror, reading a column by its variable as entries by constraint:

```cpp
std::cout << "the column of y:";
for (const hylix::Entry<hylix::ConstraintId> entry : model.columnwise()[y])
{
    std::cout << "  " << entry;
}
std::cout << '\n';
```

`model.coefficient(c, x)` reads one entry, 0 where there is none, by a search of one row or column and no
conversion.

### How long a view lasts

A view lends HiGHS's arrays as they are when it is made, and holds until something may turn or replace them:

| a view | holds until the model is |
|---|---|
| `RowwiseMatrix`, and a row or an array read from it | edited, solved, moved or destroyed; asked for `columnwise()`; or handed to a call that turns HiGHS's matrix column-wise: `set_start`, `set_basis`, `primal_ray`, `ranging`, `compute_iis`, `assess` |
| `ColumnwiseMatrix`, and a column or an array read from it | edited, solved, moved or destroyed; or asked for `rowwise()` |

Read after that, a view is stale, and reading it is undefined behaviour
([Preconditions](../reference/preconditions.md)). Take a fresh view after each of them.

## Changing entries

| call | does | cost |
|---|---|---|
| `set_coefficient(c, x, value)` | sets one entry; a zero removes it | turns the matrix column-wise, then a search of one column; an entry added or removed shifts every entry after it, `O(nonzeros + columns)` |
| `replace_row(c, expression)` | makes the row the expression and keeps its bounds, moved by its constant | reads the row, then one change per entry that differs |
| `scale_row(c, factor)` | multiplies a row and its bounds | `O(nonzeros)` |
| `scale_column(x, factor)` | multiplies a column and its cost and divides its bounds: `x` becomes `x / factor` | the column, after turning the matrix column-wise |

From [`matrix.cc`](../../examples/matrix.cc):

```cpp
model.set_coefficient(third_crew, x, 1.0);
correct = expect(is_near(model.coefficient(third_crew, x), 1.0), "the coefficient should be changed") && correct;
correct = solves_to(model, "with x + 2y <= 18", 42.0) && correct;

// The program gathers the row as it reads it, a term at a time.
hylix::LinExpr new_row;
for (const auto& [column, value] : kNewRow)
{
    new_row += value * model.variable_at(hylix::Column{column});
}
model.replace_row(third_crew, new_row);
std::cout << "row 2 is now " << model.describe(third_crew) << '\n';
```

The new row arrives as pairs of a column and a coefficient, `2x + 3y`; the program turns each column into its
variable with `variable_at` and gathers the terms in a `LinExpr`, an expression that owns its terms and grows
with `+=`.

HiGHS has no batch of entry changes, so many changes are many calls. Where much of the matrix is rewritten, a
new model from arrays is the honest path.

A scaling with a negative factor swaps the bounds it scales. `scale_column` takes a continuous variable only:
an integer one would no longer take integer values of the original. HiGHS checks nothing of what a scaling
produces, so each scaling has preconditions that every scaled coefficient, bound and cost stays within the
model's limits.

## Adding rows and columns in bulk

`add_constraints(rows, bounds)` adds every row of a `CompressedRows`, and `add_variables(columns, specs)` a
variable per column of a `CompressedColumns`, each in one call into HiGHS:

```cpp
hylix::CompressedRows extra;
extra.append(std::array{
    hylix::Entry<hylix::VariableId>{.id = x.id(), .value = 1.0},
    hylix::Entry<hylix::VariableId>{.id = y.id(), .value = 1.0},
});
const std::array<hylix::Bounds, 1> extra_bounds = {hylix::Bounds::at_most(5.0)};
const hylix::IdBlock<hylix::ConstraintId> added_rows = model.add_constraints(extra, extra_bounds);
const hylix::ConstraintId total = added_rows[0];
```

```cpp
hylix::CompressedColumns extra_column;
extra_column.append(std::array{hylix::Entry<hylix::ConstraintId>{.id = total, .value = 2.0}});
const std::array<hylix::VariableSpec, 1> extra_spec = {hylix::VariableSpec{.objective = 1.0}};
const hylix::VariableArray<1> added_columns = model.add_variables(extra_column, extra_spec);
const hylix::Variable z = added_columns[0];
```

The rows or the columns are not merged or checked again: the matrix's type holds what HiGHS would refuse of
their structure. The bulk adds name nothing; `set_name` names one element.

One variable with its column is `add_variable(spec, entries, name)`, column generation's call: its cost and
its coefficients enter in one step, and HiGHS keeps its basis with the new column nonbasic, so the next solve
starts from it. From [`cutting_stock.cc`](../../examples/cutting_stock.cc):

```cpp
std::vector<hylix::Entry<hylix::ConstraintId>> column;
for (std::size_t width = 0; width < kWidths; ++width)
{
    if (pieces[width] > 0)
    {
        column.push_back(hylix::Entry<hylix::ConstraintId>{
            .id = demand[width],
            // Exact: a count of pieces in a roll is far below the integers a double holds.
            .value = static_cast<double>(pieces[width]),
        });
    }
}
return Pattern{
    .pieces = pieces,
    .rolls = master.add_variable(hylix::VariableSpec{.objective = 1.0}, column),
};
```

Rows added while HiGHS holds its matrix column-wise are inserted in place, `O(nonzeros + columns)`, unless the
new entries outnumber those held: then HiGHS turns the matrix row-wise first. Columns into a row-wise matrix
mirror that. A run turns the matrix column-wise, so a `rowwise()` after a solve converts.

## What the program prints

```text
refused: row 2 starts at 1, before row 1 starts at 2
constraint 0:  variable 0: 1
constraint 1:  variable 1: 2
constraint 2:  variable 0: 3  variable 1: 2
the rows at x = 2, y = 6: 2 12 18
the column of y:  constraint 1: 2  constraint 2: 2
variable 1 stands at column 1, constraint 2 at row 2
made from arrays: 36
with x + 2y <= 18: 42
row 2 is now 2 variable 0 + 3 variable 1 <= 18
with 2x + 3y <= 18: 30
with x + y <= 5: 25
with the new row scaled by 2: 25
with z: 25
the model holds 7 entries
with z scaled by 2: 25
```

A model made from arrays has no names, so `describe` writes each variable as it prints, `variable 0`.

## The calls

| to | write |
|---|---|
| check arrays from outside | `CompressedRows::make(starts, indices, values)`, `CompressedColumns::make(...)` |
| read why they were refused | `breach.rule`, `breach.vector`, `breach.entry`, `breach.text` |
| build a matrix vector by vector | `matrix.reserve(vectors, entries)`, `matrix.append(entries)` |
| make a model from arrays | `Model::from_rows(rows, row_bounds, variables, sense, offset, std::move(quiet))`, `Model::from_columns(...)` |
| read the matrix | `model.rowwise()`, `model.columnwise()`, `model.coefficient(c, x)` |
| read a row, a column | `rows[c]`, `rows.vector(row)`, `columns[x]` |
| read the raw arrays | `rows.starts()`, `rows.columns()`, `rows.values()` |
| translate | `column_of(x)`, `variable_at(column)`, `row_of(c)`, `constraint_at(row)` |
| change entries | `set_coefficient(c, x, v)`, `replace_row(c, e)`, `scale_row(c, f)`, `scale_column(x, f)` |
| add in bulk | `add_constraints(rows, bounds)`, `add_variables(columns, specs)`, `add_variable(spec, entries)` |

## See also

- [Ranges](../reference/ranges.md), for every range the library offers and what ends it.
- [Glossary](../reference/glossary.md#position), for ids and positions.
