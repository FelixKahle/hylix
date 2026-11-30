# Files

How to write a model to a file and read one, in the LP and MPS formats, and what each format can and cannot
hold. The program is [`model_files.cc`](../../examples/model_files.cc), a plan of tables and chairs written in
both formats, read back and solved, and then given what each format cannot hold.

## The formats

The format is the file's extension, in any case: `.lp` or `.mps`. Those are the two HiGHS reads and writes. A
compressed file, `.mps.gz`, is not read: the build of HiGHS has no zlib.

## Writing

`model.write(path)` writes the model and gives a `std::expected<void, WriteError>`:

```cpp
const std::filesystem::path lp_file = "plan.lp";
const std::filesystem::path mps_file = "plan.mps";
for (const std::filesystem::path& path : {lp_file, mps_file})
{
    const std::expected<void, hylix::WriteError> written = model.write(path);
    if (!written)
    {
        std::cerr << "wrong answer: the model can be written: " << written.error() << '\n';
        return 1;
    }
}
```

**A file `write` writes reads back as the same model, or it refuses.** The same variables and constraints,
each with its name, its bounds, its kind, its cost and its entries. HiGHS's writers lose some of these without
a word: the LP writer splits a constraint with two bounds into two under new names, both writers drop a
constraint with no bound, the LP writer leaves out a variable nothing mentions, and some names write but do
not read. Where the file would not read back as the model, the library refuses the write, names the element
and the reason, and writes nothing:

| `WriteFailure` | what the model holds | format |
|---|---|---|
| `kNameNotReadBack` | a name the format cannot hold or its reader reads as something else: a space in MPS; in LP a character it does not take, more than 255 characters, a leading digit, a name that reads as a number, a keyword | both |
| `kNameHeldTwice` | two variables or two constraints of one name, or a name HiGHS's writer would give an element that has none | both |
| `kConstraintWithNoBound` | a constraint with neither bound | both |
| `kConstraintWithTwoBounds` | a constraint with two different finite bounds, which LP writes as two | LP |
| `kVariableNotWritten` | a continuous variable of no cost, no entry and the default bounds, which LP leaves out | LP |
| `kKindNotWritten` | an integer variable of no cost, no entry and bounds equal or both infinite, whose kind MPS loses | MPS |
| `kFormatNotWritten` | an extension that is neither `lp` nor `mps` | |
| `kCannotWrite` | a file HiGHS cannot open, as in a directory that does not exist | |

The program adds a constraint with two bounds and writes LP, then gives a variable a name with a space and
writes MPS:

```cpp
model.add_constraint(hylix::between(1, tables - chairs, 5), "balance");
const std::expected<void, hylix::WriteError> two_bounds = model.write("balanced.lp");
if (two_bounds.has_value())
{
    std::cerr << "wrong answer: the LP format cannot hold a row with two finite bounds\n";
    return 1;
}
std::cout << "writing balanced.lp: " << two_bounds.error().failure << ", " << two_bounds.error() << '\n';
```

```cpp
model.set_name(chairs, "chairs made");
const std::expected<void, hylix::WriteError> spaced = model.write("spaced.mps");
if (spaced.has_value())
{
    std::cerr << "wrong answer: the MPS format cannot hold a name with a space\n";
    return 1;
}
std::cout << "writing spaced.mps: " << spaced.error().failure << ", " << spaced.error() << '\n';
```

A `WriteError` holds the case, `failure`, which prints as its words, and a sentence that names the element and
the file:

```text
writing balanced.lp: constraint with two bounds, constraint 2 has two different finite bounds, which `balanced.lp` would write as two constraints under new names
writing spaced.mps: name not read back, the name `chairs made` of variable 1 cannot stand in `spaced.mps`: an MPS file holds no space in a name
```

Some things neither format holds at all, and those are no refusal:

- **The order of variables, in LP.** A model read back from an LP file has its variables in the order the file
  first names them, the objective first.
- **The exact number.** A number is written in decimal and may come back one rounding away; MPS writes a
  constraint with two bounds as its upper bound and the difference, so its lower bound may.
- **The model's name.** A model read back is named for its file.

A constraint switched off with `Bounds::free()` has no bound, so a model that holds one is refused with
`kConstraintWithNoBound`, as the table says: remove the constraint, or give it a bound, before you write.

Where elements have no name, HiGHS's writer makes some up, `c0` and `r0` and their kin; they stand in the file
alone.

`write` leaves the model as it was. HiGHS's writer changes the model it writes from, naming what has no name
and turning its matrix, so the library writes a copy: `O(model)` in time and room, besides the writing.

## Reading

`Model::read(path)` reads a file into a new model and gives a `std::expected<Model, ReadError>`.
`Model::read(path, std::move(into))` reads into a model you set up first, which keeps its settings and
handlers, so the log of the reading can be switched off. The program reads LP into a quiet model:

```cpp
hylix::Model quiet;
make_quiet(quiet);
std::expected<hylix::Model, hylix::ReadError> from_lp = hylix::Model::read(lp_file, std::move(quiet));
if (!from_lp)
{
    std::cerr << "wrong answer: the file just written can be read: " << from_lp.error() << '\n';
    return 1;
}
correct = solves_to_optimum(*from_lp, "read back from plan.lp") && correct;
```

and MPS by the short form, into a new model whose log is on:

```cpp
// Read by the short form, into a new model whose log is on, HiGHS writes its banner and a line of its MPS reader to
// the console before the program can turn the log off.
std::expected<hylix::Model, hylix::ReadError> from_mps = hylix::Model::read(mps_file);
```

So the program's output carries HiGHS's banner and a line of its reader between its own lines:

```text
the model: 11, with 3 tables
read back from plan.lp: 11, with 3 tables
Running HiGHS 1.16.0 (git hash: n/a): Copyright (c) 2026 under MIT licence terms
Includes third-party software components, see THIRD_PARTY_NOTICES.md for full details
Number of UI entries in BOUNDS section is 1
read back from plan.mps: 11, with 3 tables
reading missing.lp: no such file, there is no file at `missing.lp`
```

A model read has the ids `0 ... n-1` and `0 ... m-1` in the order HiGHS's reader gives the file's elements,
and every element has the name the file gives it; the variables are found again by name,
`find_variable("tables")`. An MPS file gives its elements in the order it declares them, but its reader skips
every row of the objective's kind after the first, so a constraint's id is not its row's index in the file
where the file holds one. An LP file gives its constraints in the order written and its variables in the order
its text first names them.

A file is data from outside, so a read that fails is refused in every build:

| `ReadFailure` | the file |
|---|---|
| `kNoSuchFile` | is not there, or is a directory |
| `kCannotOpen` | is there and cannot be opened |
| `kFormatNotRead` | has an extension that is neither `lp` nor `mps`, a compressed one among them |
| `kMalformed` | is not taken by HiGHS: malformed, holding what its readers do not read (SOS sets, indicator rows, quadratic rows, cones, and in MPS the sections of cuts, general constraints and piecewise-linear functions), or holding a bound or a coefficient beyond a new model's limits |
| `kQuadraticObjective` | holds a quadratic objective, which the library does not hold |
| `kSemiVariable` | holds a semi-continuous or semi-integer variable |
| `kInfiniteCost` | holds a cost at or beyond the infinite cost |

From [`model_files.cc`](../../examples/model_files.cc):

```cpp
hylix::Model quiet_again;
make_quiet(quiet_again);
const std::expected<hylix::Model, hylix::ReadError> missing =
    hylix::Model::read("missing.lp", std::move(quiet_again));
if (missing.has_value())
{
    std::cerr << "wrong answer: there is no file missing.lp\n";
    return 1;
}
std::cout << "reading missing.lp: " << missing.error().failure << ", " << missing.error() << '\n';
```

What HiGHS's readers take silently is the model, and is no refusal: the MPS reader reads a value that is no
number as 0, and the LP reader leaves out a constant on the left of a constraint, with a warning in its log.

## The calls

| to | write |
|---|---|
| write | `model.write("plan.lp")`, `model.write("plan.mps")` |
| read into a new model | `Model::read("plan.mps")` |
| read into a model set up first | `Model::read("plan.lp", std::move(quiet))` |
| tell why it was refused | `error.failure`, a `WriteFailure` or a `ReadFailure`; `std::cout << error` for the sentence |
