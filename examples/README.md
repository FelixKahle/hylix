# Examples

Each program here is one file, complete, and small enough to read in one sitting. Each states its model in its
first comment, with the answer worked by hand, solves it, prints what it found and checks it: it exits with 1 where
the answer is not the one the model must give. The build runs every one of them as a test
(`ctest --preset clang-debug -R hylix_example_`). A program that writes a file writes it in the directory it runs in
and removes it.

| program | what it models | what it shows |
|---|---|---|
| `first_model.cc` | a workshop of doors and windows, the smallest whole program | a model, its log off and a time limit, two named variables, three named constraints, the objective, the solve, the refusal looked at, the optimum read with `optimal_of` and printed |
| `transport.cc` | two plants shipping to three markets at least cost | an array of variables, rows and columns cut with `kAll`, `sum`, `dot` with a table of costs in its own shape and with a `std::mdspan` over flat data, constraints over an array's indices, the demands as equalities with `==`, values, slacks, and duals checked as a certificate |
| `diet.cc` | three foods bought to meet three needs | maps keyed by the program's own `enum class`, named through `AbslStringify`; constraints from a range of keys, each `within` bounds that are data; the map walked with its keys by `entries()`; one side of a bound changed and the model solved again |
| `knapsack.cc` | five items, one knapsack, at least three items taken | binary variables, `at_least`, one thread, a relative gap and a node limit, the handler of better points, which reads them as truths, the search's summary |
| `facility_location.cc` | two of three depots opened to serve four customers | binaries by a key with a `std::formatter`, which names them and prints the key, and by `product` of two ranges, `select`, `dot` of a map with a function of its keys, the logic helpers `exactly_one`, `exactly`, `at_most_one`, `implies`, `!` and `equivalent`, an indicator, an and made a new binary, an or into a binary the model holds, binaries read as truths |
| `cutting_stock.cc` | rolls cut into pieces, by column generation | rows with no variable yet, duals as prices, a variable added with its column, the warm re-solve, the basis, variables made integer, `sum` with a projection |
| `warm_start.cc` | a workshop of doors and windows | a full and a partial start, a basis taken and set back and refused once stale, what a start saves in iterations, judging a point |
| `diagnosis.cc` | an infeasible, an unbounded, an optimal and an infeasible-or-unbounded model | the outcomes `Infeasible`, `Unbounded`, `Optimal` and `InfeasibleOrUnbounded` printed, every outcome also met by a visit, the infeasible subsystem searched under a set of strategy flags, the dual ray checked as Farkas's proof from the model's data, the primal ray, ranging |
| `stopping.cc` | a small diet, run eight times, five of them stopped | a time limit, no limit, a deadline, a polled function that decides on the progress it is shown, a stop token stopped from another thread, an objective target, the `Stopped` outcome and the point it holds |
| `log.cc` | the workshop, its log sent three ways | a log handler, the log switched off, a log file, the settings reset |
| `matrix.cc` | the workshop made from arrays | a compressed matrix checked on the way in, a model built quietly from arrays, the matrix by row and by column, its raw arrays under the program's own loop, a coefficient changed, a row gathered a term at a time with `+=` and put in place of another, then printed, rows and columns added in bulk, a row and a column scaled |
| `model_files.cc` | a plan of tables and chairs, written and read back | the LP and MPS formats, what each cannot hold and the refusal that says so, a file that is not there |
| `editing.cc` | a bakery changed between solves | variables and constraints removed, ids that stay, bounds, costs and coefficients changed, a variable added later, a fixed cost as the objective's constant |
| `two_threads.cc` | three models on three threads | two threads building and solving models of their own, a model built on the main thread and solved on a third, a thread count per model |

## What you want to do, and where it is done

| you want to | write | example |
|---|---|---|
| make a model, with or without a name | `hylix::Model model;`, `hylix::Model model("workshop");` | `transport.cc`, `log.cc` |
| name variables by keys of your own type | an `AbslStringify` for the type, its sink a `hylix::StringifySink` | `diet.cc` |
| name variables by keys of your own type, and print such a key | a `std::formatter` for the type: `open[east]`, and `std::format("{}", depot)` | `facility_location.cc` |
| add a variable | `model.add_variable()` | `diagnosis.cc` |
| add a variable with bounds, a kind and a name, or a name alone | `model.add_variable({.bounds = Bounds::between(0, 3), .type = VariableType::kInteger}, "tables")`, `model.add_variable("tart")` | `model_files.cc`, `editing.cc` |
| add a binary variable | `model.add_binary("north_or_south")` | `facility_location.cc` |
| add an array of variables, named or not | `model.add_variables(Extents{kPlants, kMarkets}, "ship")`, `pricing.add_variables(Extents{kWidths}, spec)` | `transport.cc`, `cutting_stock.cc` |
| add variables keyed by your own values, or by every pair of two ranges | `model.add_variables(kFoods, spec, "buy")`, `model.add_binaries(product(kDepots, kCustomers))` | `diet.cc`, `facility_location.cc` |
| walk a map with its keys | `for (const auto& [food, variable] : buy.entries())` | `diet.cc` |
| use one variable of an array, or of a map by a key in parts | `ship[plant, market]`, `serve[Depot::kEast, 0]` | `transport.cc`, `facility_location.cc` |
| write a constraint with operators | `3 * doors + 2 * windows <= 18` | `first_model.cc` |
| write a balance as an equality | `sum(ship[kAll, market]) == kDemand[market]` | `transport.cc` |
| build an expression a term at a time | `hylix::LinExpr new_row;`, `new_row += value * model.variable_at(Column{column});` | `matrix.cc` |
| add up a range of expressions, or what a projection gives for each element | `sum(ship)`, `sum(patterns, &Pattern::rolls)` | `transport.cc`, `cutting_stock.cc` |
| add up a row of an array or a part of a map | `sum(ship[plant, kAll])`, `sum(serve.select(Depot::kEast, kAll))` | `transport.cc`, `facility_location.cc` |
| weigh variables by coefficients, or a map by a function of its keys | `dot(kValue, take)`, `dot(cost_of, buy)` | `knapsack.cc`, `diet.cc` |
| weigh an array by a table in its own shape | `dot(kCost, ship)` of an array of arrays, `dot(emissions, ship)` of a `std::mdspan` over flat data | `transport.cc` |
| take a slice of an array or a part of a map | `ship[plant, kAll]`, `serve.select(kAll, customer)` | `transport.cc`, `facility_location.cc` |
| add a named constraint | `model.add_constraint(dot(kWeight, take) <= kCapacity, "capacity")` | `knapsack.cc` |
| add one constraint per element of a range, in one call | `model.add_constraints(kCustomers, served_once, "served")`; a map of them, `add_constraints_by_key` | `facility_location.cc`, `diet.cc` |
| bound an expression on both sides | `0 <= doors <= 4`, `between(1, tables - chairs, 5)` | `warm_start.cc`, `model_files.cc` |
| hold an expression within bounds that are data | `within(dot(grams_in, buy), need_of(nutrient))` | `diet.cc` |
| add a row with no variable yet, for columns to come | `master.add_constraint(Bounds::at_least(kDemand[width]), name)` | `cutting_stock.cc` |
| write logic over binaries | `exactly_one(…)`, `exactly(2, open)`, `at_least(3, take)`, `at_most_one(a, b)`, `implies(a, !b)`, `equivalent(a, b)` | `facility_location.cc`, `knapsack.cc` |
| make a constraint hold only where a binary is 1 | `model.add_indicator(open[Depot::kEast], load <= 2)` | `facility_location.cc` |
| make a new binary the and of others, or make a binary the model holds their or | `model.add_binary_and(std::array{a, b}, "north_and_south")`, `model.add_or(either, a, b)` | `facility_location.cc` |
| set the objective | `model.minimize(expr)`, `model.maximize(expr)` | every example |
| limit the time of a run | `model.set(RunSettings::kTimeLimit, std::chrono::seconds{60})` | every example |
| write any limit as its value, or none | `model.set(MipSettings::kNodeLimit, 10'000)`, `model.set(RunSettings::kTimeLimit, kNoLimit)` | `knapsack.cc`, `stopping.cc` |
| say how many threads a model's runs use | `model.set(RunSettings::kThreads, ThreadCount::of(2))`, `ThreadCount::one()`; `std::nullopt` for what the thread has, or HiGHS's own choice | `two_threads.cc`, `knapsack.cc` |
| give every setting back its default | `model.reset_settings()` | `log.cc` |
| choose how an infeasible subsystem is searched for | `model.set(IisSettings::kStrategy, {IisStrategy::kFromLp, IisStrategy::kIrreducible})` | `diagnosis.cc` |
| solve | `model.solve()` | every example |
| stop a run from another thread | `model.solve(stop_token)`, `stop_source.request_stop()` | `stopping.cc` |
| stop a run by a rule of your own | `model.solve(poll)`, a function of the run's `Progress` that answers `Poll::kStop` | `stopping.cc` |
| combine a token, a deadline and a rule | `model.solve(StopConditions{.token = …, .deadline = …, .poll = …})` | `stopping.cc` |
| read the optimum a run found, or why it stopped | `optimal_of(result->outcome)`, `stopped_of(result->outcome)` | every example, `stopping.cc` |
| read the point a stopped run holds | `at_target->incumbent`, a `std::optional<Solution>` | `stopping.cc` |
| meet every outcome in code, one function per case | `std::visit(NextStep{}, result->outcome)` | `diagnosis.cc` |
| print how a run ended | `std::cout << result->outcome`: `optimal`, `stopped: time limit`, … | `diagnosis.cc`, `stopping.cc` |
| read a value and the objective | `solution[x]`, `solution.objective()` | `transport.cc` |
| read a binary as a truth | `solution.is_true(open[depot])`, `solution.is_true(!open[Depot::kSouth])`, `incumbent.is_true(item)` | `facility_location.cc`, `knapsack.cc` |
| read the values of many variables | `solution.values(ship[plant, kAll])` | `transport.cc` |
| read the value of an expression | `solution.value(sum(ship))` | `transport.cc` |
| read a dual, a reduced cost, a slack | `duals[c]`, `duals.reduced_cost(x)`, `solution.slack(c)` | `transport.cc`, `diet.cc` |
| start from some values | `model.set_start(partial_assignment)` | `warm_start.cc` |
| start from a whole point, filled from ranges | `whole.set(counts, std::array{2.0, 6.0})`, `model.set_start(whole)` | `warm_start.cc` |
| keep a basis and set it back | `model.current_basis()`, `model.set_basis(basis)` | `warm_start.cc`, `cutting_stock.cc` |
| see each better point a search finds | `model.on_incumbent(handler)` | `knapsack.cc` |
| find why a model is infeasible | `model.compute_iis()`, `model.dual_ray()` | `diagnosis.cc` |
| change the bounds of variables at once | `model.set_bounds(make, stock)` | `editing.cc` |
| change one side of the bounds of a variable or a constraint | `model.set_upper(*oats, 1.0)`, `model.set_upper(need[Nutrient::kSugar], 15.0)`, `model.set_lower(promotion, 1.0)` | `diet.cc`, `editing.cc` |
| change a coefficient | `model.set_coefficient(c, x, value)` | `matrix.cc`, `editing.cc` |
| add a fixed cost or profit, the objective's constant | `model.set_objective_offset(-10.0)` | `editing.cc` |
| scale a row or a column | `model.scale_row(total, 2.0)`, `model.scale_column(z, 2.0)` | `matrix.cc` |
| add a variable with its column | `master.add_variable(spec, column)` | `cutting_stock.cc` |
| read the matrix, or one row with its names | `model.rowwise()`, `model.columnwise()`, `model.describe(oven)` | `matrix.cc`, `editing.cc` |
| make a model from arrays without a word of log | `Model::from_rows(rows, row_bounds, variables, sense, 0.0, std::move(quiet))` | `matrix.cc` |
| remove a constraint or a variable | `model.remove(flour)`, `model.remove(pie)` | `editing.cc` |
| write a model to a file and read one | `model.write(path)`, `Model::read(path)`, `Model::read(path, std::move(quiet))` | `model_files.cc` |
| run several models at once | one model per thread, each with its thread count | `two_threads.cc` |
