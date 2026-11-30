# Arrays and maps

How to add many variables or constraints in one call, index them, cut them, and sum and weigh them. There are
two collections: an **array**, indexed by integers from 0 in each dimension, and a **map**, indexed by keys of
your own. Both hold variables or constraints, and both are ranges you can walk.

| collection | of variables | of binaries | of constraints |
|---|---|---|---|
| array | `VariableArray<kRank>` | `BinaryArray<kRank>` | `ConstraintArray<kRank>` |
| map | `VariableMap<Key>` | `BinaryMap<Key>` | `ConstraintMap<Key>` |

An array is a `Grid` and a map a `Keyed`; the names above are aliases of those two class templates.

## Arrays

`add_variables(Extents{...})` adds an array of any rank. The variables are one block of consecutive ids, in
row-major order, and the array stores no handle: it is the first id and the extents, and the id of any element
is arithmetic. A name, where given, is the base of each element's name: `ship[0,1]`. From
[`transport.cc`](../../examples/transport.cc):

```cpp
const hylix::VariableArray<2> ship = model.add_variables(hylix::Extents{kPlants, kMarkets}, "ship");
```

`add_variables(extents, spec, name)` gives every element the same `VariableSpec`, and
`add_binaries(extents, name)` adds an array of binaries. From [`knapsack.cc`](../../examples/knapsack.cc):

```cpp
const hylix::BinaryArray<1> take = model.add_binaries(hylix::Extents{kItems}, "take");
model.add_constraint(hylix::dot(kWeight, take) <= kCapacity, "capacity");
model.add_constraint(hylix::at_least(3, take), "three_items");
model.maximize(hylix::dot(kValue, take));
```

### Indexing and slicing

A subscript takes one argument per dimension. With an index in each, `ship[plant, market]` is one `Variable`.
In place of an index a dimension takes `hylix::kAll`, every index, or `hylix::Slice{first, count}`, `count`
indices from `first`; the result is an array again, of the rank that is left. So `ship[plant, hylix::kAll]` is
the row of a plant and `ship[hylix::kAll, market]` the column of a market. A slice is as cheap as the array it
was cut from: it is arithmetic on the same block, and walking it costs the slice.

An index past its extent is a broken precondition: checked in a build with assertions, undefined in a release
build ([Preconditions](../reference/preconditions.md)).

### Constraints over an array's indices

`add_constraints(Extents{...}, constraint_of, name)` adds an array of constraints: the function is called with
one index per dimension, in row-major order, and gives the constraint at those indices. All of them reach
HiGHS in one call:

```cpp
const hylix::ConstraintArray<1> capacity =
    model.add_constraints(hylix::Extents{kPlants}, [&](const std::size_t plant)
{
    return hylix::sum(ship[plant, hylix::kAll]) <= kCapacity[plant];
}, "capacity");
```

A `ConstraintArray` is indexed as an array of variables is, `capacity[plant]`, and walked as a range of
`ConstraintId`s.

### Sums and weighted sums over an array

`sum(ship)` adds up every element, and `sum(ship[plant, kAll])` a row. `dot(coefficients, array)` weighs each
element by a number. The numbers may be a flat range in row-major order, or a table in the array's own shape:
a range of ranges as deep as the array's rank, or a `std::mdspan`. Given a shape, `dot` checks that each
extent matches, so a table written the other way round is caught in a build with assertions. In
[`transport.cc`](../../examples/transport.cc), the costs are an array of arrays, `dot(kCost, ship)`; the
emissions arrive flat and are given their shape by a `std::mdspan`:

```cpp
const std::mdspan emissions(kEmissions.data(), kPlants, kMarkets);
const double emitted = solution.value(hylix::dot(emissions, ship));
```

`sum` and `dot` collect nothing: each holds a view of its ranges and walks them when the expression is used. A
range you keep is viewed, so it must outlive the expression; a temporary range is moved into it.

## Maps

`add_variables(keys, spec, name)` adds one variable per key of a range, in the order of the keys, and gives a
map from key to variable. A key is any copyable type that compares with `==` and hashes by `absl::Hash`, as an
integer, a `std::string`, a `std::tuple` and an enum do; a pointer is refused, since it would compare by
address. The keys must be distinct. In [`diet.cc`](../../examples/diet.cc) they are an `enum class` of the
program's own:

```cpp
const hylix::VariableMap<Food> buy =
    model.add_variables(kFoods, hylix::VariableSpec{.bounds = hylix::Bounds::between(0.0, 10.0)}, "buy");
```

`buy[Food::kOats]` is the variable of a key. A map walks as its handles, in the order the keys were given,
never in the order of its hash table, so the rows built from it are the same on every run. So a loop over a
map is a loop over its variables:

```cpp
for (const hylix::Variable variable : buy)
{
    std::cout << "  " << model.name(variable).value_or("?") << " = " << cheapest->solution[variable] << '\n';
}
```

`buy.entries()` walks the pairs of key and handle, which take a structured binding, for a loop that needs the
key too:

```cpp
for (const auto& [food, variable] : buy.entries())
{
    std::cout << "  " << model.name(variable).value_or("?") << " = " << with_less_oats->solution[variable] << '\n';
    const double expected = food == Food::kOats ? 1.0 : 1.5;
```

`buy.keys()` walks the keys alone, `buy.find(key)` gives an optional handle, and `buy.contains(key)` says
whether a key is there.

Keys may be strings, and a map of them is looked up by a literal. From
[`editing.cc`](../../examples/editing.cc):

```cpp
const hylix::VariableMap<std::string> make =
    model.add_variables(std::vector<std::string>{"pie", "bread", "cake"}, "make");
const hylix::Variable pie = make["pie"];
const hylix::Variable bread = make["bread"];
const hylix::Variable cake = make["cake"];
```

A key that is not in the map is a broken precondition of `operator[]`; `find` is the lookup that may miss.

### Naming by keys

A named map names each element by its key: `buy[oats]`. The key is written by its `AbslStringify`; a key in
parts by each part, joined by commas; then by its `std::formatter`; and only where it has none of these, as
Abseil writes a number, a string, or an enum, which comes out as its number. A key that prints in none of
these ways cannot name, and the form of an add that takes a name does not compile for it. To have an
`enum class` named by words, write its `AbslStringify`: a function template next to the enum, its sink bounded
by the library's `StringifySink`. From [`diet.cc`](../../examples/diet.cc):

```cpp
// Prints a food as its word, so that the variable of a food is named by it: `buy[oats]`.
template<typename Sink>
    requires(hylix::StringifySink<Sink>)
void AbslStringify(Sink& sink, const Food food)
{
    switch (food)
    {
    case Food::kOats:
        sink.Append("oats");
        return;
    case Food::kMilk:
        sink.Append("milk");
        return;
    case Food::kApple:
        sink.Append("apple");
        return;
    }
}
```

A `std::formatter` for the key does as well, and lets the program print the key with `std::format` too. From
[`facility_location.cc`](../../examples/facility_location.cc):

```cpp
template<>
struct std::formatter<Depot>
{
public:
    constexpr std::format_parse_context::iterator parse(std::format_parse_context& context)
    {
        return words_.parse(context);
    }

    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    typename FormatContext::iterator format(const Depot depot, FormatContext& context) const
    {
        return words_.format(word_of(depot), context);
    }

private:
    std::formatter<std::string_view> words_;
};
```

A map with no name asks nothing of its keys to print.

### Keys in parts, and `product`

A key may be a `std::tuple`. `product(first, second, ...)` gives every combination of the elements of several
ranges, the first changing slowest, as tuples: the keys of a map whose dimensions are not `0 ... n-1`. From
[`facility_location.cc`](../../examples/facility_location.cc), where a service is a depot and a customer:

```cpp
const hylix::BinaryMap<Depot> open = model.add_binaries(kDepots, "open");
const hylix::BinaryMap<Service> serve = model.add_binaries(hylix::product(kDepots, kCustomers), "serve");
```

The elements are named by their parts joined by a comma, `serve[east,2]`. A key in parts is looked up by its
parts, `serve[Depot::kEast, 0]`.

### Selecting part of a map

`select` takes one pattern per part of the key: a value, or `kAll` for any. It gives the handles whose keys
match, as a range. Every customer is served once:

```cpp
const auto served_once = [&](const int customer)
{
    return hylix::exactly_one(serve.select(hylix::kAll, customer));
};
model.add_constraints(kCustomers, served_once, "served");
```

`where(predicate)` selects by a function of the key instead.

A map is cut with `select` and an array with a subscript, and the difference is deliberate. A cut of an array
is arithmetic, and walking it costs the cut. A cut of a map looks at every key each time it is walked. A
subscript that looked the same on both would hide a loop over all keys behind what reads like a lookup, in the
inner loop of a model that sums along one dimension; `select` says that it searches.

### Constraints over a range or a map's keys

Two more forms of `add_constraints` take a range rather than an `Extents`. Each calls its function once per
element, in order, and sends every row in one call.

`add_constraints(range, constraint_of, name)` gives the constraints as a block of ids and names each by its
element, `served[2]`. It builds no lookup table. Above, `served_once` is called with each customer. Unnamed,
any range will do; here every key of a map, read with `keys()`:

```cpp
const auto served_from_open = [&](const Service& service)
{
    return hylix::implies(serve[service], open[std::get<Depot>(service)]);
};
model.add_constraints(serve.keys(), served_from_open);
```

`add_constraints_by_key(keys, constraint_of, name)` gives a `ConstraintMap`, so that a constraint can be found
again by its key, `need[Nutrient::kSugar]`. From [`diet.cc`](../../examples/diet.cc), with `dot` of a map and
a function of its keys:

```cpp
const hylix::ConstraintMap<Nutrient> need = model.add_constraints_by_key(kNutrients, [&](const Nutrient nutrient)
{
    const auto grams_in = [nutrient](const Food food)
    {
        return grams_of(nutrient, food);
    };
    return hylix::within(hylix::dot(grams_in, buy), need_of(nutrient));
}, "need");
model.minimize(hylix::dot(cost_of, buy));
```

`dot(coefficient_of, map)` weighs each handle of a map by a function of its key: here the grams of a nutrient
in each food, and the cost of each food.

A function handed to a plural add may itself add to the model. That add is complete before the outer one goes
on, so its ids come first and the outer block stays consecutive.

None of these functions may let an exception out: the function handed to a plural add, the function that gives
`dot` a coefficient per key, and a key's printing and hashing hooks. The library is built without exceptions
and catches none; where one escapes, the model is left in a state nothing describes, or the program ends
([Preconditions](../reference/preconditions.md#where-a-release-build-is-undefined)).

## Sums of your own ranges

`sum` takes any range of expressions, and `sum(range, projection)` what a projection gives for each element: a
function, or a pointer to a member. In [`cutting_stock.cc`](../../examples/cutting_stock.cc) a pattern is a
struct of the program's own:

```cpp
// A pattern: the pieces of each width a roll is cut into, and the variable of the rolls cut so.
struct Pattern
{
    std::array<std::int64_t, kWidths> pieces;
    hylix::Variable rolls;
};
```

and the rolls of every pattern are summed with a pointer to the member:

```cpp
const double rolls_cut = integral->solution.value(hylix::sum(patterns, &Pattern::rolls));
```

## Reading values of a collection

A solution reads a collection as it reads a range: `solution.values(ship[plant, kAll])` gives the value of
each element, in the collection's order, as a lazy view. [Solving](solving.md) has the rest.

## The calls

| to | write |
|---|---|
| add an array of variables, of binaries | `add_variables(Extents{i, j}, spec, "x")`, `add_variables(Extents{i, j}, "x")`, `add_binaries(Extents{n}, "b")` |
| add a map of variables, of binaries | `add_variables(keys, spec, "x")`, `add_variables(keys, spec_of_key, "x")`, `add_binaries(keys, "b")` |
| every combination of ranges as keys | `product(depots, customers)` |
| one element | `x[i, j]`, `x[key]`, `x[part, part]` |
| a row, a column, a slice of an array | `x[i, kAll]`, `x[kAll, j]`, `x[Slice{0, 4}, j]` |
| part of a map | `x.select(part, kAll)`, `x.where(predicate)` |
| add constraints over indices, a range, keys | `add_constraints(Extents{n}, f, "c")`, `add_constraints(range, f, "c")`, `add_constraints_by_key(keys, f, "c")` |
| sum | `sum(x)`, `sum(x[i, kAll])`, `sum(x.select(part, kAll))`, `sum(range, &Type::member)` |
| weigh | `dot(numbers, x)`, `dot(table, x)`, `dot(mdspan, x)`, `dot(coefficient_of_key, map)` |
| walk a map | `for (const auto& [key, variable] : x.entries())`, `x.keys()` |

## See also

- [Ranges](../reference/ranges.md), for every range the library offers and what ends it.

- [Modelling](modelling.md), for single variables and constraints.
- [Logic](logic.md), for the helpers over arrays and maps of binaries.
