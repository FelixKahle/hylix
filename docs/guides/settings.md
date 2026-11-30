# Settings

How to set and read the options of a run: limits, the method, presolve, tolerances, the log and the rest.
Every option the library lends is a typed constant, and no function takes an option's name.

## Setting and reading

`model.set(setting, value)` sets an option for every run of the model until it is changed;
`model.get(setting)` reads it back from HiGHS; `model.reset_settings()` gives every option HiGHS's default
again. A setting is the model's own: each model has its values. From
[`knapsack.cc`](../../examples/knapsack.cc), the settings of a [tree
search](../reference/glossary.md#tree-search):

```cpp
model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
// One thread: the search then takes the same path on every machine, and hands on the same points.
model.set(hylix::RunSettings::kThreads, hylix::ThreadCount::one());
model.set(hylix::MipSettings::kNodeLimit, 10'000);
model.set(hylix::MipSettings::kRelativeGap, 0.0);
```

and from [`diagnosis.cc`](../../examples/diagnosis.cc), a function that makes a model whose runs use the
simplex method on the model as it is given:

```cpp
hylix::Model quiet_simplex_model()
{
    hylix::Model model;
    model.set(hylix::LogSettings::kOutput, false);
    model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
    model.set(hylix::RunSettings::kPresolve, hylix::OnOffChoose::kOff);
    model.set(hylix::RunSettings::kMethod, hylix::Method::kSimplex);
    return model;
}
```

A setting is a constant of a family, `MipSettings::kRelativeGap`, and its type says what it holds.
`model.set(MipSettings::kRelativeGap, Method::kBarrier)` does not compile, and neither does
`model.set("mip_rel_gap", 1e-3)`: there is no door into HiGHS by an option's name, not even as an escape
hatch.

`get` reads the live value from HiGHS; the library keeps no copy of any setting. From
[`stopping.cc`](../../examples/stopping.cc):

```cpp
std::cout << "the time limit is " << model.get(hylix::RunSettings::kTimeLimit) << '\n';
```

prints `the time limit is at most 60 seconds`.

## A new model has HiGHS's defaults

The library changes no default of HiGHS. It does not silence the log, pick a method or cap the threads: what
HiGHS does untold, a new model does untold. The doc of each setting gives HiGHS's default and range, and
HiGHS's own name for the option, for a reader who knows HiGHS.

`reset_settings` is HiGHS's own reset, with one thing added: a log file the model had is closed first, which
HiGHS's reset alone would leave open ([Logging](logging.md)).

## The families

| family | holds, among others | settings |
|---|---|---|
| `RunSettings` | the time limit, the threads, the random seed, the method, presolve, parallel, crossover, solving the relaxation, warm starts, the objective's bound and target, allowing infeasible-or-unbounded, the scale exponents | 14 |
| `MipSettings` | the relative and absolute gap, the node, stall node, start node, leaf and improving-solution limits, the heuristics' effort and switches, symmetry, restarts, cut pools | 26 |
| `SimplexSettings` | the strategy, scaling, edge weights, pricing, the iteration limit, perturbations, pivot tolerances | 25 |
| `ToleranceSettings` | primal and dual feasibility, residuals, optimality, KKT, integrality | 7 |
| `BarrierSettings` | the optimality tolerance, the iteration limit, the crossover's start, dualization, centring | 7 |
| `PresolveSettings` | the mode, the reduction limit, the rules switched off, substitution fill-in, the pivot threshold | 7 |
| `FirstOrderSettings` | the optimality tolerance, the iteration limit, scaling, restarts, the step size | 6 |
| `LogSettings` | output on or off, to the console, to a file, without times | 5 |
| `ModelLimitSettings` | the infinite bound, the infinite cost, the small and the large matrix value | 4 |
| `IisSettings` | the strategy and the time limit of the search for an infeasible subsystem | 2 |

Each family stands in a header of its own under `hylix/solve/settings/`, and the [API
reference](../reference/api.md) documents every constant.

The four of `ModelLimitSettings` matter beyond a run: they are the limits the model's preconditions are
checked against. A coefficient must stay below the large matrix value, `1e15` unless changed, and a finite
bound below the infinite bound, `1e20` unless changed ([Preconditions](../reference/preconditions.md)). A
coefficient at or below the small matrix value, `1e-9`, is dropped by HiGHS, and a cost at or beyond the
infinite cost, `1e20`, is taken as infinite.

## The types of values

| HiGHS has | the setting holds | example |
|---|---|---|
| a switch | `bool` | `LogSettings::kOutput`, `RunSettings::kUseWarmStart` |
| a number | `double` or `std::int32_t` | `MipSettings::kRelativeGap`, `RunSettings::kRandomSeed` |
| a duration | `Seconds`, a `std::chrono::duration<double>` | `MipSettings::kMinLoggingInterval` |
| a number where infinity means none | `Limit<T>` | `RunSettings::kTimeLimit`, `MipSettings::kNodeLimit` |
| a word or a code that picks one of several | an `enum class` | `RunSettings::kMethod` takes a `Method`, `RunSettings::kPresolve` an `OnOffChoose` |
| an integer of bits | `Flags<E>` | `IisSettings::kStrategy`, `PresolveSettings::kRulesOff` |
| a file | `std::optional<std::filesystem::path>` | `LogSettings::kFile` |
| a count of threads, or HiGHS's choice | `std::optional<ThreadCount>` | `RunSettings::kThreads` |

- **A number, an enum or a switch takes exactly its own type.** `set(kOutput, "no")`, which would otherwise
  turn a switch on, does not compile, and neither do `set(kOutput, {1})` and `set(kOutput, {})`.
- **A class takes what converts to it, a braced list included:**
  `set(IisSettings::kStrategy, {IisStrategy::kFromLp})`, and `set(RunSettings::kThreads, {})` for HiGHS's
  choice.
- **A limit is written as its value or as `kNoLimit`**: `set(kNodeLimit, 10'000)`,
  `set(kTimeLimit, std::chrono::seconds{60})`, `set(kTimeLimit, kNoLimit)`. A count given as a `double`, or a
  time as an `int`, does not compile. [Stopping](stopping.md) has the limits.
- **An `OnOffChoose`** is `kOff`, `kChoose` or `kOn`: whether HiGHS does a thing, or decides. Where HiGHS
  spells it as a word in one option and as a code in another, the setting knows which; you write the same enum
  to both.
- **A `Flags<E>`** is a set of enumerators: `Flags<E>{E::kA, E::kB}`, read with `has`, combined with `|` and
  `&`.

A set of flags is a class, so it is written as a braced list of its enumerators. From
[`diagnosis.cc`](../../examples/diagnosis.cc), the strategy of the search for an infeasible subsystem:

```cpp
// No row alone breaks the bounds of its variables, so HiGHS's light test finds nothing: the search solves an
// elastic form of the model for the rows, and reduces what it finds until no member can be dropped.
model.set(hylix::IisSettings::kStrategy, {hylix::IisStrategy::kFromLp, hylix::IisStrategy::kIrreducible});
```

Every enum prints as its words, every setting as HiGHS's name of its option.

## What `set` cannot do

`set` cannot be refused, so it has preconditions, checked in a build with assertions: a number or a limit is
not NaN; an enum's value is one of its enumerators, and a set of flags holds no bit but theirs; and the value
lies within the range the setting's doc gives. That range is HiGHS's own, and narrower where HiGHS's code
cannot take what its record admits; the doc says why. In a release build a value that breaks one is undefined:
HiGHS refuses it and keeps the old value, or keeps the new one and does whatever its code makes of it
([Preconditions](../reference/preconditions.md)).

## What is not lent

HiGHS 1.16.0 has 162 options. The library lends 103 and withholds 59, each for a written reason, and a test
fails on any option of HiGHS that has neither a constant nor a reason, so a new HiGHS cannot add an option
that slips through.

| withheld because | examples |
|---|---|
| a typed call does the work | the files HiGHS would write or read around a run: a model's file is `Model::write` and `Model::read`, a basis `current_basis` and `set_basis`, a solution file `Solution`, improving solutions `on_incumbent`, ranging `Model::ranging` |
| it is a developer's switch of HiGHS | levels of debugging and analysis, HiGHS's experimental iCrash |
| it serves what the library leaves out | the options of a quadratic objective and of several objectives |
| HiGHS marks it deprecated | three switches HiGHS marks for removal |
| it changes nothing | options nothing in HiGHS reads, or that act the same for every value |
| only code this build leaves out reads it | the options of HiPO, HiGHS's second barrier method, which needs a library the build does not fetch |

A withheld option cannot be set through the library at all. The headers of the families name the ones near
them, with their reasons.

## The calls

| to | write |
|---|---|
| set | `model.set(MipSettings::kRelativeGap, 1e-4)` |
| read | `model.get(RunSettings::kTimeLimit)` |
| set no limit | `model.set(RunSettings::kTimeLimit, kNoLimit)` |
| pick a method | `model.set(RunSettings::kMethod, Method::kSimplex)` |
| switch presolve off | `model.set(RunSettings::kPresolve, OnOffChoose::kOff)` |
| give every setting its default | `model.reset_settings()` |
