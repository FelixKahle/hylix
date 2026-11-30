# Logging

How to send HiGHS's log where you want it: to the console, to a function of yours, to a file, or nowhere. The
program is [`log.cc`](../../examples/log.cc), which solves one model three times and sends its log three ways.

## Where the log goes untold

A new model logs as HiGHS does untold: every line to the standard output. The library changes no default of
HiGHS, so a program that wants silence says so:

```cpp
model.set(hylix::LogSettings::kOutput, false);
```

The settings of the log:

| setting | what | HiGHS's default |
|---|---|---|
| `LogSettings::kOutput` | whether HiGHS logs at all | on |
| `LogSettings::kToConsole` | whether the log goes to the standard output | on |
| `LogSettings::kFile` | a file the log is appended to as well, or none | none |
| `LogSettings::kTimeless` | whether the lines leave out their times, so that two runs log the same text | off |
| `LogSettings::kGitHash` | whether the first line of a run's log names the commit HiGHS was built from | on |

## To a function of yours

`model.on_log(handler)` hands each line HiGHS logs to a function, while the log is on. The model keeps the
handler until it is replaced or `clear_handlers()` drops it. Where else the line goes, the settings say; to
have the handler alone, turn the console off. From [`log.cc`](../../examples/log.cc):

```cpp
hylix::Model model("workshop");
model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
model.set(hylix::LogSettings::kToConsole, false);
model.set(hylix::LogSettings::kTimeless, true);
```

and, once the model is built, a handler that counts the lines and looks for the one that tells the outcome:

```cpp
Seen seen;
model.on_log([&seen](const hylix::LogLine& line)
{
    ++seen.lines;
    seen.optimal = seen.optimal || line.text.find(kOptimalLine) != std::string_view::npos;
});
```

A `LogLine` holds the line's `text`, a `std::string_view` valid for the call, and its `level`:
`LogLevel::kInfo`, `kDetailed`, `kVerbose`, `kWarning` or `kError`. The handler runs on the thread HiGHS logs
from, during a solve or any other call that logs, one call at a time. It is handed the line and never the
model, and the rule is that a handler calls no model, not this one and not another: no member of the model
being solved, and no `solve`, `compute_iis`, `on_log`, `on_incumbent` or `clear_handlers` of any model
([Preconditions](../reference/preconditions.md#where-a-release-build-is-undefined)). It may let no exception
out: the library catches none.

A `LogHandler` is an `absl::AnyInvocable<void(const LogLine&)>`: any function, lambda or object callable with
a `const LogLine&`, moved into the model, which keeps it until it is replaced or cleared. It may be move-only,
holding a file or a buffer of its own. An empty one is none.

With the log off, the handler receives nothing:

```cpp
seen = Seen{};
model.set(hylix::LogSettings::kOutput, false);
correct = ended_optimal(model.solve()) && correct;
std::cout << "with the log off: " << seen.lines << " lines\n";
```

## To a file

`LogSettings::kFile` names a file the log is appended to, beside the console and the handler. Setting a file
opens it at once; setting another, or none, closes the one there was:

```cpp
model.clear_handlers();
model.set(hylix::LogSettings::kOutput, true);
const std::filesystem::path log_file = "workshop.log";
model.set(hylix::LogSettings::kFile, log_file);
correct = ended_optimal(model.solve()) && correct;
// Every setting back to HiGHS's default, which closes the file, so that what the run wrote is all in it.
model.reset_settings();
```

`reset_settings()` closes the file first. HiGHS's own reset would forget the file's name and go on writing to
it; the library closes it so that what the run wrote is all in it when the program reads it.

## HiGHS's banner

HiGHS writes a banner, its name, version and copyright, once in a process, at the first call that can log of a
model whose log is on. A new model's log is on, and naming a model is such a call, as is every add, edit and
solve; making a model and setting its settings are not. So [`log.cc`](../../examples/log.cc), which makes its
model with a name, prints the banner before its own lines:

```text
Running HiGHS 1.16.0 (git hash: n/a): Copyright (c) 2026 under MIT licence terms
Includes third-party software components, see THIRD_PARTY_NOTICES.md for full details
with a handler: some lines, one of them telling the optimum
with the log off: 0 lines
to a file: it tells the optimum
```

No handler sees the banner: the call that sets a handler is the one that logs it, before the handler is in
place.

A program that wants no banner makes the model, turns the log off, and only then names it or adds to it, as
[`transport.cc`](../../examples/transport.cc) does:

```cpp
hylix::Model model;
model.set(hylix::LogSettings::kOutput, false);
model.set_name("transport");
model.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
```

The calls that make a model whole, `Model::from_rows`, `Model::from_columns` and `Model::read`, make a new
model whose log is on, unless they are handed a model you set up first. From
[`matrix.cc`](../../examples/matrix.cc):

```cpp
// The model is set up before it is made from the arrays, so that nothing it does is logged.
hylix::Model quiet;
quiet.set(hylix::LogSettings::kOutput, false);
quiet.set(hylix::RunSettings::kTimeLimit, std::chrono::seconds{60});
hylix::Model model =
    hylix::Model::from_rows(*rows, row_bounds, variables, hylix::ObjectiveSense::kMaximize, 0.0, std::move(quiet));
```

[Files](files.md) shows the same for `read`, and what the short form prints.

## Lines you may not expect

- **A lookup by name that misses.** `find_variable` and `find_constraint` give nothing where no element, or
  more than one, has the name; HiGHS also writes a line headed `ERROR` to its log for it, where the log is on.
- **A coefficient HiGHS drops.** A coefficient at or below the small matrix value, `1e-9` unless changed, is
  dropped by HiGHS, with a warning in its log unless it is exactly zero.
- **A name held twice.** HiGHS accepts it and warns.

The library leaves each as HiGHS has it, since it changes no default of HiGHS.

## The calls

| to | write |
|---|---|
| switch the log off | `model.set(LogSettings::kOutput, false)` |
| keep it off the console | `model.set(LogSettings::kToConsole, false)` |
| hand each line to a function | `model.on_log(handler)` |
| write it to a file | `model.set(LogSettings::kFile, path)` |
| drop the handlers | `model.clear_handlers()` |
| give every setting its default, closing the file | `model.reset_settings()` |
