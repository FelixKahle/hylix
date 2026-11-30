# Modelling

How to make a model and give it variables, constraints and an objective. Arrays and maps of variables have a
page of their own, [Arrays and maps](arrays-and-maps.md), and so do binaries and logic, [Logic](logic.md).

## A model

A `hylix::Model` is a linear or mixed-integer program: variables, linear constraints and a linear objective.
The program lives in HiGHS, which the model holds behind one pointer; the model keeps no copy of it. A new
model is empty, minimises, and has every one of HiGHS's defaults. It may have a name, as in
[`log.cc`](../../examples/log.cc):

```cpp
hylix::Model model("workshop");
```

A model can be moved and not copied: a copy would be a second solver. One thread at a time uses a model, and
it need not be the thread that made it ([Threads](threads.md)).

Naming a model makes HiGHS write its banner, unless the log was turned off first;
[Logging](logging.md#highss-banner) says when it appears and how to keep it off.

## Variables

`add_variable` adds one variable and gives a `hylix::Variable`, the [handle](../reference/glossary.md#handle)
you write expressions with. With no argument the variable is continuous, at least 0, and costs nothing in the
objective. A name alone is the last argument, as in [`warm_start.cc`](../../examples/warm_start.cc):

```cpp
const hylix::Variable doors = model.add_variable("doors");
const hylix::Variable windows = model.add_variable("windows");
```

A `VariableSpec` says the rest: its `bounds`, its `type` (`VariableType::kContinuous` or `kInteger`) and its
`objective`, the coefficient it has in the objective. It is a plain struct, so name only the members you
change. From [`model_files.cc`](../../examples/model_files.cc), an integer between 0 and 3 and a continuous
variable of the default spec:

```cpp
const hylix::Variable tables =
    model.add_variable({.bounds = hylix::Bounds::between(0, 3), .type = hylix::VariableType::kInteger}, "tables");
const hylix::Variable chairs = model.add_variable("chairs");
```

and from [`editing.cc`](../../examples/editing.cc), one with every member given:

```cpp
const hylix::Variable promotion = model.add_variable(
    {.bounds = hylix::Bounds::between(0, 1), .type = hylix::VariableType::kInteger, .objective = 2.0}, "promotion");
```

A binary variable has a type and a maker of its own, `add_binary`, since only a binary may enter the logic
helpers ([Logic](logic.md)). Where no name is given, none is made: no string is built and nothing is handed to
HiGHS.

## Bounds

`hylix::Bounds` is the interval a variable or a constraint is held within. There is no sense (`<=`, `>=`, `=`)
anywhere in the library: HiGHS holds every row as `lower <= row <= upper`, and a sense is one of the makers.

| maker | interval |
|---|---|
| `Bounds::between(lower, upper)` | `[lower, upper]` |
| `Bounds::at_least(lower)` | `[lower, +inf)` |
| `Bounds::at_most(upper)` | `(-inf, upper]` |
| `Bounds::equal(value)` | `[value, value]` |
| `Bounds::non_negative()` | `[0, +inf)`, the default of a variable |
| `Bounds::free()` | `(-inf, +inf)` |

`hylix::kInfinity` is the infinite end: an upper bound of `kInfinity` or a lower bound of `-kInfinity` is no
bound, as in `model.set_lower(x, -kInfinity)`. `bounds.lower()` and `bounds.upper()` read the ends, and
`with_lower` and `with_upper` give the same interval with one end changed. A lower end above the upper is the
empty interval. It is a value and no error: a model that holds one is infeasible when it is solved.

An interval answers questions about itself: `is_free()` (both ends infinite), `is_fixed()` (one number),
`is_empty()`, and `contains(value)`. `shifted(amount)` moves both ends, and `intersected(other)` gives the
part two intervals share. Bounds print as `[0, 11]`, `[0, inf)` or `(-inf, inf)`.

## Expressions

A `Variable` takes part in arithmetic: `3 * doors + 2 * windows` is an expression. An expression written
inline is a small value on the stack that allocates nothing; it writes its terms into whatever receives it, a
constraint or the objective. A variable may appear twice: the model adds up its coefficients when it takes the
row, and drops a variable whose coefficients cancel.

Three more forms build expressions:

- `hylix::sum(range)` adds up a range of expressions, and `sum(range, projection)` what a projection gives for
  each element;
- `hylix::dot(coefficients, variables)` weighs a range of variables by a range of numbers;
- `hylix::LinExpr` is an expression that owns its terms and grows, for a program that builds one term by term.

[Arrays and maps](arrays-and-maps.md) shows `sum` and `dot` over the library's own collections.

### Building an expression term by term

Where the terms arrive one at a time, from a file, another program or a loop with conditions in it, gather
them in a `LinExpr` with `+=`. In [`matrix.cc`](../../examples/matrix.cc) a row arrives as pairs of a column
and a coefficient, and becomes the new row of a constraint:

```cpp
// The program gathers the row as it reads it, a term at a time.
hylix::LinExpr new_row;
for (const auto& [column, value] : kNewRow)
{
    new_row += value * model.variable_at(hylix::Column{column});
}
model.replace_row(third_crew, new_row);
```

A `LinExpr` allocates as it grows. Where the terms are a range you already hold, `sum` and `dot` serve better:
they collect nothing, hold a view of the range, and write its terms straight into the row when it is added.
`LinExpr kept(sum(x));` keeps a sum as an expression of its own.

A `LinExpr` takes `+=` and `-=` of any expression or number, and `*=` and `/=` by a number.
`add_term(id, coefficient)` and `add_constant(value)` append one piece, `reserve(n)` makes room for `n` terms,
and `clear()` empties it and keeps its room. It merges nothing as it grows, so a variable may stand in several
terms; `canonicalize()` merges them, drops the ones that cancel and sorts the rest by variable, `O(k log k)`,
though the model merges a row itself when it takes one. It is a range of its terms: `terms()`, `size()` and
`constant()` read it.

Every expression can also be divided by a number, `(x + y) / 2`, as it can be multiplied by one. An expression
cannot be multiplied by another: the library is linear.

A number in an expression is converted to `double`. A `long double`, a `bool` and a character are refused by
the compiler. A coefficient must not be NaN or infinite, which is a precondition the library checks in a build
with assertions ([Preconditions](../reference/preconditions.md)).

### What prints

A `Variable` prints as `variable 3`, a `LinExpr` as `2 variable 0 - variable 1 + 5`, and a constraint as
`2 variable 0 + 3 <= 10` or `0 <= variable 0 <= 10`: with ids, since neither knows a model. A lazy expression,
`x + 2 * y`, does not print; keep it in a `LinExpr` first. To print with the names the model holds, ask the
model, `model.describe(...)`, below.

### A variable and its id

A `Variable` is what you compute with, so `x == y` between two variables builds a constraint and not a `bool`.
To ask whether two handles name the same variable, compare their ids: `x.id() == y.id()`. A
`hylix::VariableId` is a plain value that compares, orders, hashes and prints as `variable 3`. A model gives
ids from 0 in the order it adds variables and never gives one twice, so an id names its variable for good,
also after others were removed ([Editing](editing.md)).

A constraint has no arithmetic, so its handle is its id, `hylix::ConstraintId`. What a comparison gives,
before it is added, is a `LinearConstraint`: an expression and its bounds.

## Constraints

A constraint is an expression compared with a number, or two expressions compared. `add_constraint` adds it
and gives its `ConstraintId`; a name is the optional last argument. From
[`warm_start.cc`](../../examples/warm_start.cc):

```cpp
model.add_constraint(0 <= doors <= 4, "first_crew");
model.add_constraint(2 * windows <= 12, "second_crew");
model.add_constraint(3 * doors + 2 * windows <= 18, "third_crew");
model.maximize(3 * doors + 5 * windows);
```

The comparisons are `<=`, `>=` and `==`. An equality fixes a row at one value; in
[`transport.cc`](../../examples/transport.cc) each market takes exactly its demand:

```cpp
const hylix::ConstraintArray<1> demand =
    model.add_constraints(hylix::Extents{kMarkets}, [&](const std::size_t market)
{
    return hylix::sum(ship[hylix::kAll, market]) == kDemand[market];
}, "demand");
```

Two expressions compared keep the left side on the left: `y == x + 1` is the row `y - x - 1 == 0`. A constant
of the expression is moved into the bounds when the row is added.

Only one chain compiles, the one mathematics writes: `lower <= expression <= upper`, and its mirror with `>=`.
`x <= y <= 5`, which C++ would read as something else, does not compile; neither do `<`, `>` and `!=`, since a
linear program has no strict inequality. A range that is not written as a chain is `between`, as in
[`model_files.cc`](../../examples/model_files.cc):

```cpp
model.add_constraint(hylix::between(1, tables - chairs, 5), "balance");
```

and a range held as data is `within(expression, bounds)`. In [`diet.cc`](../../examples/diet.cc) each
nutrient's need is a `Bounds` the program's data gives:

```cpp
return hylix::within(hylix::dot(grams_in, buy), need_of(nutrient));
```

Keep the id where you will read the constraint again, its dual or its slack; drop it where you will not. From
[`diagnosis.cc`](../../examples/diagnosis.cc):

```cpp
const hylix::ConstraintId total = model.add_constraint(x + y >= 10, "total");
const hylix::ConstraintId budget = model.add_constraint(2 * x + y <= 6, "budget");
const hylix::ConstraintId spare = model.add_constraint(z <= 5, "spare");
model.minimize(x + y + z);
```

### A constraint with no variable yet

A model whose variables arrive later with their columns, as in column generation, starts with rows that hold
nothing. `add_constraint(bounds, name)` adds one. From [`cutting_stock.cc`](../../examples/cutting_stock.cc):

```cpp
// A row per width, with no variable yet: the patterns bring their columns.
std::array<hylix::ConstraintId, kWidths> demand{};
for (std::size_t width = 0; width < kWidths; ++width)
{
    demand[width] =
        master.add_constraint(hylix::Bounds::at_least(kDemand[width]), std::format("demand[{}]", kWidth[width]));
}
```

[The matrix](matrix.md) shows how a variable is then added with its column.

### Many constraints in one call

`add_constraints` adds one constraint per element of a range, or per index of an `Extents`, from a function
that gives each, and hands all of them to HiGHS in one call. [Arrays and maps](arrays-and-maps.md) shows the
three forms.

## The objective

`minimize(expression)` and `maximize(expression)` make the expression the objective. Every variable it does
not name costs 0, and its constant becomes the objective's offset. From
[`facility_location.cc`](../../examples/facility_location.cc), an objective of two weighted sums and two
binaries:

```cpp
model.minimize(hylix::dot(opening_cost, open) + hylix::dot(serving_cost, serve) + 4 * both + 2 * either);
```

Setting the objective again replaces it, which costs a pass over every variable. One coefficient is changed
alone with `set_objective_coefficient(variable, value)`, and the sense with
`set_objective_sense(ObjectiveSense::kMaximize)`.

The objective's constant, its offset, is a fixed cost or profit that no variable carries. It changes no
optimal point, only the objective's value. In [`editing.cc`](../../examples/editing.cc) the rent of the oven
is taken from the bakery's profit:

```cpp
// The rent of the oven, 10 a day whatever is baked, is the constant of the objective.
model.set_objective_offset(-10.0);
correct = solves_to(model, "less the rent", 20.0) && correct;
```

and the optimum, 30 before, prints as `less the rent: 20`. `objective_sense()` and `objective_offset()` read
back the sense and the constant the model holds.

## Names

Every name is optional. A read of one gives a `std::optional<std::string_view>`, absent where none was given,
and `find_variable` and `find_constraint` look one up. From [`diet.cc`](../../examples/diet.cc):

```cpp
const std::optional<hylix::Variable> oats = model.find_variable("buy[oats]");
if (!oats.has_value())
{
    std::cerr << "wrong answer: the variable of oats should be named buy[oats]\n";
    return 1;
}
```

A lookup finds nothing where no element or more than one has the name. HiGHS writes a line headed `ERROR` to
its log for such a lookup where the log is on; the library leaves that as HiGHS does it.

A name, once given to a variable or a constraint, cannot be taken back, since HiGHS has no call that clears
one; `set_name` gives a new one. An empty name given where an element is added means no name. The model's own
name can be cleared, with `model.set_name(std::nullopt)`.

## Reading what the model holds

`describe` writes a constraint, or the row the model holds for one, with the names the model has. From
[`editing.cc`](../../examples/editing.cc):

```cpp
const hylix::ConstraintId oven = model.add_constraint(pie + bread + 2 * cake <= 8, "oven");
std::cout << "the oven: " << model.describe(oven) << '\n';
```

which prints `the oven: make[pie] + make[bread] + 2 make[cake] <= 8`. `activity_bounds` gives the least and
the greatest value an expression takes within the bounds its variables have now:

```cpp
std::cout << "the goods made lie within " << model.activity_bounds(hylix::sum(make)) << '\n';
```

prints `the goods made lie within [0, 11]` for three variables bounded by 3, 4 and 4.

Each property of a variable or a constraint is read by its handle: `bounds(x)`, `type(x)`,
`objective_coefficient(x)`, `bounds(c)`, `name(x)`, `coefficient(c, x)`. `variable_count()`,
`constraint_count()` and `nonzero_count()` count what is there, and `variables()` and `constraints()` walk it,
in the order HiGHS holds it.

## The calls

| to | write |
|---|---|
| make a model, with a name | `hylix::Model model;`, `hylix::Model model("name");` |
| add a variable | `add_variable()`, `add_variable("x")`, `add_variable(spec, "x")` |
| add a binary | `add_binary("b")` |
| add a constraint | `add_constraint(expression <= 4, "c")`, `add_constraint(expression == 4)`, `add_constraint(0 <= e <= 4)`, `add_constraint(between(l, e, u))`, `add_constraint(within(e, bounds))` |
| add an empty row | `add_constraint(Bounds::at_least(2), "c")` |
| set the objective | `minimize(e)`, `maximize(e)`, `set_objective(sense, e)` |
| change one cost, the offset, the sense | `set_objective_coefficient(x, v)`, `set_objective_offset(v)`, `set_objective_sense(s)` |
| name, look up | `set_name(x, "x")`, `name(x)`, `find_variable("x")`, `find_constraint("c")` |
| read | `bounds(x)`, `type(x)`, `objective_coefficient(x)`, `bounds(c)`, `coefficient(c, x)`, `objective_sense()`, `objective_offset()` |
| no bound | `kInfinity`, `-kInfinity` |
| ask an interval | `b.is_free()`, `b.is_fixed()`, `b.is_empty()`, `b.contains(v)`, `b.shifted(a)`, `b.intersected(other)` |
| build an expression term by term | `LinExpr e;`, `e += 2 * x;`, `e.add_term(x.id(), 2.0)`, `e.add_constant(1.0)`, `e.canonicalize()` |
| write out | `describe(c)`, `describe(expression)`, `activity_bounds(expression)` |

## See also

- [Arrays and maps](arrays-and-maps.md), for blocks of variables and constraints.
- [Editing](editing.md), for changing a model between solves.
- [Solving](solving.md), for what comes next.
