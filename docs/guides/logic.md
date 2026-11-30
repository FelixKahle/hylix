# Logic over binaries

How to write that at least one thing is chosen, that one choice implies another, that a constraint holds only
where a binary is 1, and that a binary is the and or the or of others. Each of these is written as linear
rows, since HiGHS has no logical constraint of its own; this page says which rows.

The program is [`facility_location.cc`](../../examples/facility_location.cc), which uses every helper, an
indicator, an and and an or. [`knapsack.cc`](../../examples/knapsack.cc) and
[`editing.cc`](../../examples/editing.cc) add a cardinality row and an indicator on a variable made binary.

## Binaries and literals

A **binary** is an integer variable within `[0, 1]`. It has a type of its own, `hylix::BinaryVariable`, made
by `add_binary`, `add_binaries` or, for a variable that is already integer within `[0, 1]`,
`model.as_binary(x)`, which gives an optional. A `BinaryVariable` converts to a `Variable`, so it goes
wherever a variable goes.

A **literal** is a binary or its negation: `!open[depot]` is the literal that is 1 where the binary is 0. In
an expression a negated literal is `1 - open[depot]`. The type is `hylix::Literal`, and a binary converts to
it.

Every helper on this page takes literals and nothing else. A continuous variable handed to one is refused by
the compiler, and `!x` exists for a binary alone.

## The helpers

Each helper gives a constraint, which `add_constraint` adds like any other. The literals are written as
arguments, `at_least_one(a, !b, c)`, or given as one range: an array or a map of binaries, a slice or a
selection of one, or a `std::vector<Literal>`. A range is viewed, as `sum` views it. There is no form that
takes a braced list, since the list would end with the statement that made the constraint.

| helper | the row | says |
|---|---|---|
| `at_least_one(literals)` | `sum(literals) >= 1` | one or more is 1 |
| `at_most_one(literals)` | `sum(literals) <= 1` | no two are 1 |
| `exactly_one(literals)` | `sum(literals) == 1` | one is 1 |
| `at_least(k, literals)` | `sum(literals) >= k` | `k` or more are 1 |
| `at_most(k, literals)` | `sum(literals) <= k` | no more than `k` are 1 |
| `exactly(k, literals)` | `sum(literals) == k` | `k` are 1 |
| `implies(a, b)` | `a <= b` | where `a` is 1, `b` is 1 |
| `equivalent(a, b)` | `a == b` | `a` and `b` are equal |

The model moves the constant a negated literal carries into the bounds: `at_least_one(a, !b)` becomes the row
`a - b >= 0`. A clause of a formula in conjunctive normal form is one call; a formula is a loop of them.

From [`facility_location.cc`](../../examples/facility_location.cc), with `open` a map of binaries by depot and
`serve` one by depot and customer:

```cpp
model.add_constraint(hylix::exactly(2, open), "two_depots");
model.add_constraint(hylix::implies(open[Depot::kSouth], !open[Depot::kNorth]), "south_is_backup");
model.add_constraint(hylix::at_most_one(serve[Depot::kEast, 0], serve[Depot::kEast, 1]), "east_rivals");
model.add_constraint(hylix::equivalent(serve[Depot::kEast, 2], serve[Depot::kEast, 3]), "shared_delivery");
```

and from [`knapsack.cc`](../../examples/knapsack.cc), at least three of an array of items:

```cpp
model.add_constraint(hylix::at_least(3, take), "three_items");
```

`at_most(k, literals)` and `Bounds::at_most(upper)` share a word and nothing else: the first is a constraint
over binaries, the second an interval.

A negated literal on the left of a comparison needs brackets, `(!a) <= b`: GCC warns that `!a <= b` might mean
`!(a <= b)`. The helpers need none.

## An indicator

`add_indicator(literal, constraint)` makes the constraint hold where the literal is 1, and asks nothing where
it is 0. From [`facility_location.cc`](../../examples/facility_location.cc), an open east depot serves at most
two customers:

```cpp
const std::expected<hylix::IdBlock<hylix::ConstraintId>, hylix::IndicatorRefusal> east_load =
    model.add_indicator(open[Depot::kEast], hylix::sum(serve.select(Depot::kEast, hylix::kAll)) <= 2);
if (!east_load)
{
    std::cerr << "the indicator was refused: " << east_load.error() << '\n';
    return 1;
}
```

It is written with a big-M per finite bound of the constraint. With `L` and `U` the least and the greatest
value the constraint's expression takes within the bounds its variables have at the call:

- for a finite upper bound `u`, the row `expression + (U - u) * literal <= U`, unless `U <= u`;
- for a finite lower bound `l`, the row `expression + (L - l) * literal >= L`, unless `L >= l`.

Where the literal is 0 each row is implied by the bounds; where it is 1, it is the constraint. A row the
bounds already imply is not added, so the result is a block of zero, one or two rows.

Three things follow from building it this way:

- **It needs bounds.** Where a needed end `L` or `U` is infinite, because a variable of the expression has no
  bound on that side, there is no big-M, and the indicator is refused with an `IndicatorRefusal` naming the
  end and the first variable that leaves it open. It is refused too where a coefficient or a bound of the row
  would reach the model's limits. A refused indicator adds nothing. An `IndicatorRefusal` holds the case,
  `failure`: `IndicatorFailure::kInfiniteEnd`, `kCoefficientBeyondLimit` or `kBoundBeyondLimit`; the `end` of
  the expression's values the row was to be written at, `ActivityEnd::kLeast` or `kGreatest`; and `text`, a
  sentence naming the variable or the number and its limit.
- **The bounds are read at the call.** Loosen a variable's bound afterwards and the row may cut off points it
  should not; the model does not see it. Add indicators after the bounds are final.
- **A large big-M is hard on the solver.** The tighter the variables' bounds, the better the
  [relaxation](../reference/glossary.md#relaxation) the search works with.

A variable added as an integer within `[0, 1]` becomes a binary through `as_binary`, and can then carry an
indicator. From [`editing.cc`](../../examples/editing.cc):

```cpp
const std::optional<hylix::BinaryVariable> runs_promotion = model.as_binary(promotion);
if (!runs_promotion.has_value())
{
    std::cerr << "wrong answer: an integer variable within [0, 1] is binary\n";
    return 1;
}
const std::expected<hylix::IdBlock<hylix::ConstraintId>, hylix::IndicatorRefusal> needs_cake =
    model.add_indicator(*runs_promotion, cake >= 1);
```

## And, or

`add_binary_and(literals, name)` adds a binary that is 1 exactly where every literal is 1, and gives it.
`add_or(result, literals...)` makes a binary the model already holds 1 exactly where some literal is 1. From
[`facility_location.cc`](../../examples/facility_location.cc):

```cpp
const hylix::BinaryVariable both =
    model.add_binary_and(std::array{open[Depot::kNorth], open[Depot::kSouth]}, "north_and_south");
const hylix::BinaryVariable either = model.add_binary("north_or_south");
model.add_or(either, open[Depot::kNorth], open[Depot::kSouth]);
```

The four calls are two pairs. `add_and(result, ...)` and `add_or(result, ...)` take a result the model holds;
`add_binary_and(...)` and `add_binary_or(...)` add the result and give it. Each takes its literals as
arguments or as one range; the forms with arguments take no name, which could not follow them, so `set_name`
names that binary afterwards.

As every add of the library, each of the four may stand as a plain statement: `model.add_or(either, a, b);`
drops the block of rows it gives, as the program does, and `model.add_binary_or(a, b);` may drop its binary
where nothing reads it again. Keep a result only where you will use it, as `both` is kept above for the
objective. The same holds for `add_constraint`, `add_variable` and the rest: a model adds hundreds of
constraints and keeps none of their ids. `add_indicator` is the exception, since its answer may be a refusal.

| call | rows, over `n` literals |
|---|---|
| `add_and(r, literals)` | `r <= l` for each literal `l`, and `r >= sum(literals) - (n - 1)` |
| `add_or(r, literals)` | `r >= l` for each literal `l`, and `r <= sum(literals)` |

Each is one call into HiGHS and gives the block of its `n + 1` rows. Of no literals at all, the and is 1 and
the or is 0. A negated literal goes wherever a binary goes, as result or among the literals:
`add_and(r, a, !b)`.

## Reading a binary as a truth

`solution.is_true(literal)` says whether a binary, or a negated one, is true at the point: its value lies
above one half. `solution[b]` still gives the number. From
[`facility_location.cc`](../../examples/facility_location.cc):

```cpp
for (const Depot depot : kDepots)
{
    if (!solution.is_true(open[depot]))
    {
        continue;
    }
    std::cout << std::format("  {} serves", depot);
    for (const int customer : kCustomers)
    {
        if (solution.is_true(serve[depot, customer]))
        {
            std::cout << ' ' << customer;
        }
    }
    std::cout << '\n';
}
```

which prints, for the optimum of 26:

```text
least cost: 26
  north serves 0 1
  east serves 2 3
```

An `Incumbent`, a better point a tree search hands on during a run, reads its binaries the same way
([Solving](solving.md#following-a-tree-search)).

## The calls

| to | write |
|---|---|
| add a binary, an array, a map | `add_binary("b")`, `add_binaries(Extents{n}, "b")`, `add_binaries(keys, "b")` |
| make an integer `[0, 1]` variable a binary | `as_binary(x)` |
| negate | `!b` |
| choose | `at_least_one`, `at_most_one`, `exactly_one`, `at_least(k, ...)`, `at_most(k, ...)`, `exactly(k, ...)` |
| imply, equate | `implies(a, b)`, `equivalent(a, b)` |
| make a constraint hold where `b` is 1 | `add_indicator(b, constraint)` |
| read why an indicator was refused | `refusal.failure`, `refusal.end`, `refusal.text` |
| a new binary, the and or the or | `add_binary_and(literals, "name")`, `add_binary_or(literals, "name")` |
| a binary you hold, the and or the or | `add_and(r, literals)`, `add_or(r, literals)` |
| read a truth | `solution.is_true(b)`, `solution.is_true(!b)`, `incumbent.is_true(b)` |
