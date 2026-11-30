# Editing a model

How to change a model between solves: its bounds, costs, kinds and coefficients, removing variables and
constraints, adding more, and solving again. The program is [`editing.cc`](../../examples/editing.cc), a
bakery changed seven times and solved after each change.

## Changing bounds

`set_bounds(x, bounds)` replaces the bounds of a variable or a constraint; `set_lower` and `set_upper` change
one end and keep the other. Each is one call into HiGHS. From [`diet.cc`](../../examples/diet.cc), the upper
bound of a variable found by its name and of a constraint of a map:

```cpp
model.set_upper(*oats, 1.0);
// The sugar allowed is raised too, which binds nothing: 10 grams are eaten either way.
model.set_upper(need[Nutrient::kSugar], 15.0);
```

`set_bounds(range, bounds)` changes many at once, in one call into HiGHS: a range of variables or constraints
and a range of `Bounds`, one per element. From [`editing.cc`](../../examples/editing.cc):

```cpp
const std::array<hylix::Bounds, 3> stock = {
    hylix::Bounds::between(0, 3),
    hylix::Bounds::between(0, 4),
    hylix::Bounds::between(0, 4),
};
model.set_bounds(make, stock);
```

No element may be named twice in one call. A lower bound above the upper is no error: the model is infeasible
when solved. `Bounds::free()` on a constraint switches its row off and keeps its
[id](../reference/glossary.md#id).

## Changing costs, kinds and coefficients

`set_objective_coefficient(x, value)` changes one cost, `set_type(x, kind)` makes a variable integer or
continuous, and `set_coefficient(c, x, value)` one entry of the matrix, where a zero removes the entry. Making
a column of variables integer, from [`cutting_stock.cc`](../../examples/cutting_stock.cc):

```cpp
for (const Pattern& pattern : patterns)
{
    master.set_type(pattern.rolls, hylix::VariableType::kInteger);
}
```

A change of a coefficient costs more than the others: HiGHS turns its matrix column-wise and searches the
column, and an entry added or removed shifts every entry after it. Many such changes are many calls; where
much of the matrix is rewritten, a new model made from arrays is cheaper ([The matrix](matrix.md)).
`replace_row(c, expression)` rewrites a whole row and keeps its bounds.

The objective's constant is changed alone too. The bakery's last change takes the rent of its oven, 10 a day
whatever is baked, from the profit:

```cpp
// The rent of the oven, 10 a day whatever is baked, is the constant of the objective.
model.set_objective_offset(-10.0);
correct = solves_to(model, "less the rent", 20.0) && correct;
```

The plan stays as it was; only its worth falls, from 30 to 20.

## Removing

`remove` takes a variable, a constraint, a range of either (handles or ids), or a braced list,
`remove({x, y})`. A removed variable takes its entries in every row with it. Each call is one call into HiGHS,
which moves every element after the first removed; the library then rewrites its table of ids in one pass. The
one exception: a removal that leaves no variable, or no constraint, in a model that had named one of that kind
hands HiGHS a copy of the model instead, one `passModel`, `O(model)`, to keep HiGHS from reading past a table
of names it emptied ([HiGHS](../explanation/highs.md)).

**Ids stay.** Every variable and constraint keeps the id it was given, whatever is removed around it. HiGHS's
position of a variable, its column, moves; the id does not. From [`editing.cc`](../../examples/editing.cc):

```cpp
const hylix::VariableId cake_id = cake.id();
std::cout << cake << " stands at " << model.column_of(cake) << '\n';
model.remove(pie);
std::cout << "without pies, " << cake << " stands at " << model.column_of(cake) << '\n';
correct = expect(!model.is_live(pie) && model.variable_count() == 2, "only bread and cakes should be left") &&
    expect(make["cake"].id() == cake_id, "the cakes should keep their id") && correct;
```

prints

```text
variable 2 stands at column 2
without pies, variable 2 stands at column 1
```

So a handle you kept, `cake` or `make["cake"]`, goes on naming its variable. The id of a removed element is
dead for good: `model.is_live(pie)` is false, every other member that takes it breaks a precondition, and no
element is ever given it again. A variable added later takes a new id, after every id given before:

```cpp
const hylix::Variable tart = model.add_variable("tart");
model.set_coefficient(oven, tart, 1.0);
model.set_coefficient(labour, tart, 3.0);
model.set_objective_coefficient(tart, 2.0);
std::cout << "the tarts take " << tart << '\n';
```

prints `the tarts take variable 4`: ids 0 to 2 were the three goods, 3 the promotion added before, and the
pies' id 0 is not given again. Keeping ids stable costs a table of positions per model and one load per term
when a row is added; [Design](../explanation/design.md) says why that was chosen.

Removing a constraint looks the same:

```cpp
model.remove(flour);
correct = expect(model.constraint_count() == 2 && !model.find_constraint("flour").has_value(),
                 "only the oven and the labour should be left") &&
    correct;
```

A variable cannot be removed from inside the function of a plural add of constraints, since the rows gathered
so far name their columns by position; a constraint can.

## What an edit keeps

| an edit | keeps |
|---|---|
| any change of the model's data | HiGHS's basis, so the next solve is warm |
| removing a variable | the basis, unless the variable was basic; a `Basis` taken before is refused by `set_basis` |
| removing a constraint | the basis, unless the constraint was tight at the last solve |

Every edit ends the solutions of an earlier solve ([Solving](solving.md#how-long-a-solution-lasts)) and the
views of the matrix ([The matrix](matrix.md#how-long-a-view-lasts)).

A change of a kind, a name or a setting keeps a start set by `set_start`, which every other edit drops. So a
run after an edit starts where the last one ended, with no call of yours. A cut loop that adds a row, or
column generation that adds a column, solves on from the last basis;
[`cutting_stock.cc`](../../examples/cutting_stock.cc) checks that its second solve takes fewer iterations than
its first.

## Solving after each change

The program solves after each edit and prints the optimum:

```text
the oven: make[pie] + make[bread] + 2 make[cake] <= 8
the goods made lie within [0, 11]
as planned: 23
variable 2 stands at column 2
without pies, variable 2 stands at column 1
without pies: 21
with flour enough: 22
with cakes worth 7: 28
with the promotion: 30
the tarts take variable 4
with tarts: 30
with the promotion booked: 30
less the rent: 20
```

## The calls

| to | write |
|---|---|
| change bounds | `set_bounds(x, Bounds::between(0, 4))`, `set_lower(x, 1.0)`, `set_upper(c, 15.0)`, `set_bounds(range, bounds)` |
| change a cost, the objective's constant | `set_objective_coefficient(x, 7.0)`, `set_objective_offset(-10.0)` |
| change a kind | `set_type(x, VariableType::kInteger)` |
| change a coefficient, a row | `set_coefficient(c, x, 1.0)`, `replace_row(c, expression)` |
| remove | `remove(x)`, `remove(c)`, `remove({x, y})`, `remove(range)` |
| ask whether an id is live | `is_live(x)`, `is_live(c)` |
| count | `variable_count()`, `constraint_count()`, `nonzero_count()` |
| find where an element stands | `column_of(x)`, `row_of(c)`, `variable_at(column)`, `constraint_at(row)` |
