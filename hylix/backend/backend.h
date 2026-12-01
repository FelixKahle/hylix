// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What stands behind a model's one pointer: `Backend`, the `Highs` instance that holds the model, and the tables,
/// the scratch and the handlers the library keeps beside it; and which condition of a solve stopped its run,
/// `ConditionHeld`.
///
/// The model lives in HiGHS; the backend keeps no copy of it. Beside HiGHS it keeps what HiGHS cannot: the table from
/// each id to its position and back, per variables and constraints; the accumulator a row is merged in; and the
/// arrays a block of columns or a batch of rows is handed to HiGHS in, kept and cleared so that their capacity is
/// reused. The batches of rows are a stack, so that a plural add made inside the projection of another is sent
/// before the outer one gathers its next row. Each function that adds keeps the tables and HiGHS in step; the
/// model's compiled half checks the preconditions first, with its own names.
///
/// A run is made by the backend: it registers one callback with HiGHS for as long as it is needed, for the log and
/// incumbent handlers the model keeps and for the conditions of a run, and none where none is given; it asks the
/// conditions each time HiGHS asks whether to go on, and records which one held; and it hands each improving solution
/// of a tree search to the incumbent handler as a point of the model as given.
///
/// For the matrix it lends HiGHS's arrays as the row-wise and the column-wise view, reads one row or column in either
/// orientation, adds rows and columns from compressed arrays, replaces a row entry by entry, and hands HiGHS a whole
/// model made from arrays.
///
/// For files it reads a model into an empty backend and gives its elements their ids, and writes a copy of its model.
///
/// This header includes HiGHS, so only a compiled file includes it: the model's, and the test library's. It uses
/// `position_table.h`, `row_assembly.h` and `thread_stage.h` of the backend, `row_buffer.h`, `variable_spec.h`,
/// `objective_sense.h`, `positions.h`, `entry.h`, `compressed_matrix.h`, `rowwise_matrix.h`, `columnwise_matrix.h`,
/// `id_block.h`, `typed_index.h`, `bounds.h`, `events.h`, `incumbent.h` and `stop_conditions.h` of the library, and
/// HiGHS's `Highs.h`, `HConst.h`, `HighsCallback.h` and `HighsModel.h`.

#ifndef HYLIX_BACKEND_BACKEND_H_C5700306_9A41_49C7_B985_4E2078665EE5
#define HYLIX_BACKEND_BACKEND_H_C5700306_9A41_49C7_B985_4E2078665EE5

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "highs/Highs.h"
#include "highs/lp_data/HConst.h"
#include "highs/lp_data/HighsCallback.h"
#include "highs/lp_data/HighsStatus.h"
#include "highs/model/HighsModel.h"
#include "highs/util/HighsInt.h"

#include "hylix/backend/position_table.h"
#include "hylix/backend/row_assembly.h"
#include "hylix/constraint/bounds.h"
#include "hylix/foundation/id_block.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/columnwise_matrix.h"
#include "hylix/matrix/compressed_matrix.h"
#include "hylix/matrix/entry.h"
#include "hylix/matrix/positions.h"
#include "hylix/matrix/rowwise_matrix.h"
#include "hylix/model/objective_sense.h"
#include "hylix/model/row_buffer.h"
#include "hylix/model/variable_spec.h"
#include "hylix/solve/events.h"
#include "hylix/solve/incumbent.h"
#include "hylix/solve/stop_conditions.h"

namespace hylix
{
    /// A merged row: its columns and the sum of each, two views of one length, valid until the backend next merges
    /// a row.
    struct AssembledRow
    {
        /// The columns, each named once, as 32-bit indices of HiGHS, in the order first named.
        std::span<const std::int32_t> columns;
        /// The sum of the coefficients of each column, which may be any number but zero.
        std::span<const double> values;
    };

    /// The rows of one plural add, gathered for one `addRows`, in HiGHS's compressed form. Plain data, kept and
    /// cleared so that its capacity is reused.
    struct RowBatch
    {
        /// The start of each row in `columns` and `values`.
        std::vector<std::int32_t> starts;
        /// The columns of the rows, row after row.
        std::vector<std::int32_t> columns;
        /// The coefficients of the rows, one per column.
        std::vector<double> values;
        /// The lower bound of each row.
        std::vector<double> lower;
        /// The upper bound of each row.
        std::vector<double> upper;
    };

    /// A whole model in compressed arrays, as `passModel` takes it. Plain data, of views the caller keeps alive.
    struct PassedModel
    {
        /// The orientation of the arrays: column-wise or row-wise.
        MatrixFormat format;
        /// The start of each vector, one per vector: HiGHS reads the end of the last from the count of entries.
        std::span<const std::int32_t> starts;
        /// The index of each entry, a position of the other side.
        std::span<const std::int32_t> indices;
        /// The value of each entry.
        std::span<const double> values;
        /// The variables, one per column.
        std::span<const VariableSpec> variables;
        /// The bounds of each row.
        std::span<const Bounds> rows;
        /// Whether the objective is minimised or maximised.
        ObjectiveSense sense;
        /// The constant of the objective.
        double offset;
    };

    /// Which condition of a solve stopped its run: none, or the first of the conditions that held when HiGHS asked.
    enum class ConditionHeld
    {
        /// No condition has held.
        kNone,
        /// The stop token was asked to stop.
        kStopToken,
        /// The deadline passed.
        kDeadline,
        /// The polled function answered `Poll::kStop`.
        kPollFunction,
    };

    /// The user scaling a run applies to the model: a power of two by which each bound of a continuous column and of
    /// a row is scaled, `b`, and one by which the costs are scaled besides, `c`. HiGHS scales the model in place
    /// before the run and back after it (`Highs::userScale`, `userScaleLp`): a continuous value by `2^b`, an integer
    /// one not at all, and the objective by `2^(b + c)`, the costs of an integer column by both and those of a
    /// continuous one by `2^c`, which its scaled value makes `2^(b + c)` too. What HiGHS tells its callbacks during
    /// the run is of the scaled model. Plain data.
    struct UserScaling
    {
        /// The exponent of the scaling of bounds, `b`.
        HighsInt bound_exponent = 0;
        /// The exponent of the scaling of the objective, `c`.
        HighsInt objective_exponent = 0;

        /// Whether the run scales the model.
        ///
        /// @return `true` where either exponent is not 0.
        [[nodiscard]] bool is_applied() const
        {
            return bound_exponent != 0 || objective_exponent != 0;
        }

        /// `objective`, an objective or a bound of one of the scaled model, as one of the model as given.
        ///
        /// @param objective The value of the scaled model.
        /// @return The value divided by `2^(b + c)`, exactly.
        [[nodiscard]] double unscaled_objective(const double objective) const
        {
            return std::ldexp(objective, -(bound_exponent + objective_exponent));
        }
    };

    /// What the backend is doing: nothing, a run, or a call of a handler of the model, during a run or during any
    /// other call that logs.
    enum class BackendStage
    {
        /// Neither a run nor a handler.
        kIdle,
        /// A run of HiGHS, outside a handler.
        kRunning,
        /// A call of a handler of the model.
        kHandling,
    };

    /// The `Highs` instance that holds a model, and the tables, the scratch and the handlers the library keeps
    /// beside it.
    ///
    /// Neither copyable nor movable: a model holds it behind its one pointer, and moving the model moves the
    /// pointer. That is what lets HiGHS's callback hold the backend's address.
    ///
    /// @invariant The live ids of the column table are the columns of HiGHS, in order, and those of the row table
    ///     its rows.
    /// @invariant The accumulator holds a sum for each column of HiGHS.
    /// @invariant HiGHS holds a callback exactly while the backend has a log handler or an incumbent handler, or a run
    ///     with a condition is in progress; the callback holds the backend's address, which stays valid while HiGHS
    ///     can call it.
    /// @invariant The pointer to the conditions of a run is null outside `run`; inside it, it points at the caller's
    ///     conditions handed to `run`, which the caller owns, which outlive the call, and which nothing writes while
    ///     it runs.
    class Backend
    {
    public:
        /// The backend of an empty model, with HiGHS's defaults untouched.
        Backend();

        /// Not copyable: a copy would be a second solver.
        Backend(const Backend&) = delete;
        /// Not copyable: a copy would be a second solver.
        ///
        /// @return This backend.
        Backend& operator=(const Backend&) = delete;
        /// Not movable: a model holds it behind its one pointer.
        Backend(Backend&&) = delete;
        /// Not movable: a model holds it behind its one pointer.
        ///
        /// @return This backend.
        Backend& operator=(Backend&&) = delete;
        /// Ends HiGHS and the tables.
        ~Backend();

        /// The solver, which holds the model.
        ///
        /// @return The `Highs` instance.
        [[nodiscard]] Highs& highs()
        {
            return highs_;
        }

        /// The solver, which holds the model, to read.
        ///
        /// @return The `Highs` instance.
        [[nodiscard]] const Highs& highs() const
        {
            return highs_;
        }

        /// The table from each variable to its column, and back.
        ///
        /// @return The table of the variables.
        [[nodiscard]] const PositionTable<VariableId, Column>& columns() const
        {
            return columns_;
        }

        /// The table from each constraint to its row, and back.
        ///
        /// @return The table of the constraints.
        [[nodiscard]] const PositionTable<ConstraintId, Row>& rows() const
        {
            return rows_;
        }

        /// HiGHS's live option `large_matrix_value`: a coefficient at or beyond it in size is refused.
        ///
        /// @return The limit, `1e15` unless changed.
        [[nodiscard]] double large_matrix_value() const;

        /// HiGHS's live option `infinite_bound`: a bound at or beyond it in size is infinite, and a lower one at it,
        /// or an upper one at its negative, is refused.
        ///
        /// @return The limit, `1e20` unless changed.
        [[nodiscard]] double infinite_bound() const;

        /// HiGHS's live option `infinite_cost`: a cost at or beyond it in size is infinite.
        ///
        /// @return The limit, `1e20` unless changed.
        [[nodiscard]] double infinite_cost() const;

        /// Whether HiGHS takes `lower` as a lower bound: it is below `infinite_bound()`.
        ///
        /// @param lower The lower bound.
        /// @return `true` where HiGHS takes it.
        [[nodiscard]] bool takes_lower_bound(double lower) const;

        /// Whether HiGHS takes `upper` as an upper bound: it is above the negative of `infinite_bound()`.
        ///
        /// @param upper The upper bound.
        /// @return `true` where HiGHS takes it.
        [[nodiscard]] bool takes_upper_bound(double upper) const;

        /// The number of constraints given and gathered: the ids ever given and the rows of every open batch, which
        /// will be given ids.
        ///
        /// @return The count.
        [[nodiscard]] std::size_t constraints_given() const;

        /// The number of nonzeros held and gathered: those HiGHS holds and those of every open batch.
        ///
        /// @return The count.
        [[nodiscard]] std::size_t nonzeros_given() const;

        /// Adds `count` variables of `spec`, its name left out, in one `addCols`, and one `changeColsIntegrality`
        /// where they are integer. `O(count)`.
        ///
        /// @param count The number of variables.
        /// @param spec What each is made with; its name is not read.
        /// @return The block of their ids.
        IdBlock<VariableId> add_columns(std::size_t count, const VariableSpec& spec);

        /// Adds one variable per spec of `specs`, their names left out, in one `addCols`, and one
        /// `changeColsIntegrality` where any is integer. `O(specs)`.
        ///
        /// @param specs What each is made with; the names are not read.
        /// @return The block of their ids.
        IdBlock<VariableId> add_columns(std::span<const VariableSpec> specs);

        /// Adds one variable per column of `columns`, of the spec at its place in `specs`, the names left out, in one
        /// `addCols` with the columns' entries, and one `changeColsIntegrality` where any is integer. `O(entries)`.
        ///
        /// @param columns The columns, each over live constraints.
        /// @param specs What each is made with.
        /// @return The block of their ids.
        /// @pre `specs` holds one element per column.
        /// @pre Every constraint of the columns is live, as `PositionTable::position_of` checks.
        IdBlock<VariableId> add_columns(const CompressedColumns& columns, std::span<const VariableSpec> specs);

        /// Adds one variable of `spec` with the column `entries`, its name left out, in one `addCols`, and one
        /// `changeColsIntegrality` where it is integer. `O(entries)`.
        ///
        /// @param spec What it is made with.
        /// @param entries Its column, over live constraints.
        /// @return Its id.
        /// @pre Every constraint of the column is live, as `PositionTable::position_of` checks.
        VariableId add_column(const VariableSpec& spec, std::span<const Entry<ConstraintId>> entries);

        /// Merges the terms of `terms` by column: each variable's coefficients summed, each column once, in the
        /// order first named, a column whose sum is exactly zero left out. `O(terms)`.
        ///
        /// @param terms The terms, each of a live variable.
        /// @return The merged row, valid until the next merge.
        /// @pre The variable of each term is live, as `PositionTable::position_of` checks.
        AssembledRow assemble(std::span<const BufferedTerm> terms) const;

        /// The variable at a column of the last merged row, for the message of a failed check.
        ///
        /// @param entry The place of the column among those of the merged row.
        /// @return The variable at that column.
        /// @pre `entry` is below the length of the merged row.
        [[nodiscard]] VariableId variable_of_entry(std::size_t entry) const;

        /// Adds the last merged row with `bounds`, in one `addRow`. `O(entries)`, amortised, in HiGHS.
        ///
        /// @param bounds The bounds of the row.
        /// @return The id of the new constraint.
        ConstraintId add_assembled_row(Bounds bounds);

        /// The number of rows the innermost open batch holds.
        ///
        /// @return The rows it gathered since it was opened.
        /// @pre A batch is open.
        [[nodiscard]] std::size_t batch_row_count() const;

        /// The number of open batches: plural adds of constraints in progress, the innermost one gathering.
        ///
        /// @return The count; 0 outside every plural add.
        [[nodiscard]] std::size_t open_batch_count() const
        {
            return batch_depth_;
        }

        /// Opens a batch: the rows gathered next are handed to HiGHS together. A batch opened while another is open
        /// stands on top of it, and is sent and closed before the other gathers again. Allocates only where the
        /// stack is deeper than it ever was.
        void open_batch();

        /// Gathers the last merged row with `bounds` into the innermost open batch.
        ///
        /// @param bounds The bounds of the row.
        /// @pre A batch is open.
        void gather_assembled_row(Bounds bounds);

        /// Gathers every row of `rows` within the bounds at its place in `bounds` into the innermost open batch, each
        /// variable translated to its column. `O(entries)`, amortised.
        ///
        /// @param rows The rows, each over live variables.
        /// @param bounds The bounds of each row.
        /// @pre A batch is open.
        /// @pre `bounds` holds one element per row.
        /// @pre Every variable of the rows is live, as `PositionTable::position_of` checks.
        void gather_rows(const CompressedRows& rows, std::span<const Bounds> bounds);

        /// Hands the rows of the innermost open batch to HiGHS in one `addRows`, none where it holds none, and
        /// closes it, keeping its capacity. `O(entries)`, amortised, in HiGHS.
        ///
        /// @return The block of the new constraints' ids, in the order gathered.
        /// @pre A batch is open.
        IdBlock<ConstraintId> close_batch();

        /// Removes the variables of `variables` in one `deleteCols` of a mask of every column, and rewrites the table
        /// of the variables from HiGHS's answer in one pass; none where `variables` is empty, since HiGHS answers a
        /// mask that removes nothing with the mask as it went in. `O(columns + nonzeros)` in HiGHS, which turns its
        /// matrix column-wise first where it is not, and `O(columns)` here. Where it removes every variable of a model
        /// that named one, it hands HiGHS a copy of its model, as `rebuild_where_names_were_emptied` says.
        ///
        /// @param variables The variables, each live and named once.
        /// @pre No batch is open: a gathered row names its columns by where they stand.
        /// @pre Each variable is live, as `PositionTable::position_of` checks, and named once.
        void remove_columns(std::span<const VariableId> variables);

        /// Removes the constraints of `constraints` in one `deleteRows` of a mask of every row, and rewrites the
        /// table of the constraints from HiGHS's answer in one pass, as `remove_columns`. `O(rows + nonzeros)` in
        /// HiGHS and `O(rows)` here. Where it removes every constraint of a model that named one, it hands HiGHS a
        /// copy of its model, as `rebuild_where_names_were_emptied` says.
        ///
        /// @param constraints The constraints, each live and named once.
        /// @pre Each constraint is live, as `PositionTable::position_of` checks, and named once.
        void remove_rows(std::span<const ConstraintId> constraints);

        /// Makes the last merged row the costs of the variables, every column it does not name costing zero, in
        /// one `changeColsCost` of every column. `O(columns)`.
        void replace_costs_with_assembled();

        /// Makes the last merged row the row at `row`: one `changeCoeff` per entry that differs, the entries removed
        /// first. Reads the row first, `O(nonzeros)` where HiGHS holds its matrix column-wise.
        ///
        /// @param row The row.
        /// @pre `row` is below the count of rows.
        void replace_assembled_row(Row row);

        /// HiGHS's matrix as it holds it row-wise, after one `ensureRowwise`.
        ///
        /// @return The view of HiGHS's arrays and of the tables, valid until the model is next changed or converted.
        [[nodiscard]] RowwiseMatrix rowwise();

        /// HiGHS's matrix as it holds it column-wise, after one `ensureColwise`.
        ///
        /// @return The view of HiGHS's arrays and of the tables, valid until the model is next changed or converted.
        [[nodiscard]] ColumnwiseMatrix columnwise();

        /// The largest size of a coefficient of the row at `row`, read in whichever orientation HiGHS holds its
        /// matrix, for a check; `O(nonzeros)` at worst, and it allocates.
        ///
        /// @param row The row.
        /// @return The largest absolute value of its entries; 0 for an empty row.
        /// @pre `row` is below the count of rows.
        [[nodiscard]] double largest_in_row(Row row) const;

        /// Reads the entries of the row at `row` into `entries`, by column, in whichever orientation HiGHS holds its
        /// matrix: the row alone where row-wise, `O(row)`, every column where column-wise, `O(nonzeros)`.
        ///
        /// @param row The row.
        /// @param entries Where the entries are written, after it is cleared.
        void read_row(Row row, std::vector<Entry<Column>>& entries) const;

        /// The largest size of a coefficient of the column at `column`, as `largest_in_row`.
        ///
        /// @param column The column.
        /// @return The largest absolute value of its entries; 0 for an empty column.
        /// @pre `column` is below the count of columns.
        [[nodiscard]] double largest_in_column(Column column) const;

        /// Hands HiGHS the whole model of the rows `rows`, as `pass_model` does, the rows as they are.
        ///
        /// @param rows The rows, over the variables numbered as `variables` lists them.
        /// @param row_bounds The bounds of each row.
        /// @param variables What each variable is made with.
        /// @param sense Whether the objective is minimised or maximised.
        /// @param offset The constant of the objective.
        /// @pre The preconditions of `pass_model`.
        void pass_rows(const CompressedRows& rows, std::span<const Bounds> row_bounds,
                       std::span<const VariableSpec> variables, ObjectiveSense sense, double offset);

        /// Hands HiGHS the whole model of the columns `columns`, as `pass_model` does, the columns as they are.
        ///
        /// @param columns The columns, over the constraints numbered as `row_bounds` lists them.
        /// @param variables What each variable is made with, one per column.
        /// @param row_bounds The bounds of each row.
        /// @param sense Whether the objective is minimised or maximised.
        /// @param offset The constant of the objective.
        /// @pre The preconditions of `pass_model`.
        void pass_columns(const CompressedColumns& columns, std::span<const VariableSpec> variables,
                          std::span<const Bounds> row_bounds, ObjectiveSense sense, double offset);

        /// The column of the name `name`, through `getColByName`.
        ///
        /// @param name The name.
        /// @return The column whose name it is; absent where no column, or more than one, has it.
        /// @pre `name` is not empty: HiGHS knows an unnamed column by the empty name.
        [[nodiscard]] std::optional<Column> find_column(std::string_view name) const;

        /// The row of the name `name`, through `getRowByName`.
        ///
        /// @param name The name.
        /// @return The row whose name it is; absent where no row, or more than one, has it.
        /// @pre `name` is not empty: HiGHS knows an unnamed row by the empty name.
        [[nodiscard]] std::optional<Row> find_row(std::string_view name) const;

        /// Keeps `handler` as the handler of the model's log, replacing any, and registers the callback HiGHS calls
        /// it through; an empty handler is none, and a callback is then registered only where a run needs one.
        ///
        /// @param handler The handler; empty for none.
        void set_log_handler(LogHandler handler);

        /// Keeps `handler` as the handler of the model's incumbents, replacing any, and registers the callback HiGHS
        /// calls it through, with HiGHS's improving-solution callback started; an empty handler is none.
        ///
        /// @param handler The handler; empty for none.
        void set_incumbent_handler(IncumbentHandler handler);

        /// Drops the log and the incumbent handlers, and the callback where no run needs one.
        void clear_handlers();

        /// Reads the model of the file at `path` into HiGHS, which holds none: one `readModel`, which hands what it
        /// read to `passModel`; where HiGHS takes it, gives its variables and constraints their ids, `0` to `n - 1`
        /// and `0` to `m - 1`. Where HiGHS refuses it, HiGHS holds no model, and nothing is given.
        ///
        /// @param path The path of the file, whose name names a format HiGHS reads.
        /// @return What HiGHS answered the read.
        /// @pre The backend holds no variable and no constraint and has given none.
        [[nodiscard]] HighsStatus read_model(const std::string& path);

        /// Writes `copy`, a copy of the model HiGHS holds, to the file at `path`: one `writeLocalModel`, which names in
        /// the copy what has no name and writes it. The solver changes no fact of the model: the writer logs, and
        /// checks the sizes of the solver's own data on its way out.
        ///
        /// @param copy The copy, whose names the writer may change.
        /// @param path The path of the file, whose name names a format HiGHS writes.
        /// @return What HiGHS answered the write.
        [[nodiscard]] HighsStatus write_copy(HighsModel& copy, const std::string& path) const;

        /// Runs HiGHS under `conditions`: one `run`, with the calling thread's scheduler first made to fit the model's
        /// `threads` (`fit_thread_scheduler`) and HiGHS's clocks zeroed so that its time limit and its run time are of
        /// this run. Where the run is refused for the scheduler's size although the thread's word said it fits, the
        /// scheduler is fitted again and the run made once more; where the run scales the model, HiGHS is asked
        /// before the run instead, since a refused run leaves the model scaled. Where a condition can hold, a callback
        /// asks them each time HiGHS asks whether to go on, in their order, and records the first that held; where none
        /// can, and the model has no log handler, no callback is registered and the run costs exactly a `run`.
        ///
        /// @param conditions The conditions of the run.
        /// @return What HiGHS answered the run.
        HighsStatus run(const StopConditions& conditions);

        /// What the backend is doing now: what a model's members are checked against, as none may be called from a
        /// handler of the model.
        ///
        /// @return `kIdle` outside runs and handlers.
        [[nodiscard]] BackendStage stage() const
        {
            return stage_;
        }

        /// Which condition stopped the last run.
        ///
        /// @return The first condition that held in the last run; `kNone` where none did.
        [[nodiscard]] ConditionHeld condition_held() const
        {
            return condition_held_;
        }

        /// A column of zeros, one per row of HiGHS: the activities of a model with no column, which HiGHS does not
        /// solve. Allocates where the rows outnumber those of the last call.
        ///
        /// @return A view of the zeros, valid until the backend is next asked for them or a row is added.
        [[nodiscard]] std::span<const double> zero_activities();

    private:
        /// Hands HiGHS a copy of its own model, where a removal left the names of a kind empty: one `passModel`,
        /// `O(columns + rows + nonzeros)`, and the basis HiGHS held set again where it was valid. Nothing where neither
        /// kind's names were emptied.
        void rebuild_where_names_were_emptied();

        /// Hands HiGHS the whole model `model` in one `passModel`, and gives its variables and constraints their ids,
        /// `0` to `n - 1` and `0` to `m - 1`.
        ///
        /// @param model The model, whose data the caller checked.
        /// @pre The backend holds no variable and no constraint.
        void pass_model(const PassedModel& model);

        /// Fills the scratch of the costs, the bounds and the kinds of a block of columns from `specs`.
        ///
        /// @param specs What each column is made with.
        /// @return Whether any is integer.
        bool fill_column_specs(std::span<const VariableSpec> specs);

        /// Hands the columns of the scratch to HiGHS, and gives them their ids.
        ///
        /// @param count The number of columns in the scratch.
        /// @param any_integer Whether any of them is integer, so that their kinds are passed too.
        /// @param entry_count The number of entries of the columns in the scratch of entries; 0 for none.
        /// @return The block of their ids.
        IdBlock<VariableId> send_columns(std::size_t count, bool any_integer, std::size_t entry_count);

        /// Fills the mask of a removal: one entry per position of `table`, 1 at the position of each of `ids` and 0
        /// elsewhere.
        ///
        /// @tparam I The type of the ids.
        /// @tparam P The type of the positions.
        /// @param table The table of the ids' kind.
        /// @param ids The ids removed, each live and named once.
        template<typename I, typename P>
            requires(Index<I> && Index<P>)
        void fill_removal_mask(const PositionTable<I, P>& table, std::span<const I> ids);

        /// Reads the entries of the column at `column` into `entries`, by row, as `read_row`.
        ///
        /// @param column The column.
        /// @param entries Where the entries are written, after it is cleared.
        void read_column(Column column, std::vector<Entry<Row>>& entries) const;

        /// Runs HiGHS once, with its clocks zeroed first, so that its time limit and its run time are of this run.
        ///
        /// @return What HiGHS answered the run.
        HighsStatus run_once();

        /// Registers the callback HiGHS calls back through, or none, as the handlers and `watching` ask: one
        /// `setCallback`, and a `startCallback` per type needed.
        ///
        /// @param watching Whether a run with a condition that can hold is about to start.
        void register_callback(bool watching);

        /// What HiGHS calls back: a line of its log for the log handler, or the question whether to go on, with the
        /// stage `kHandling` for the length of the call, and no two calls at once.
        ///
        /// @param type The type of the callback.
        /// @param message The text of a line of the log.
        /// @param output What HiGHS tells.
        /// @param input What HiGHS reads back: whether to stop. Null for a line of the log.
        void call_back(int type, const std::string& message, const HighsCallbackOutput& output,
                       HighsCallbackInput* input);

        /// Hands a line of the log to the log handler, an improving solution to the incumbent handler, or answers
        /// whether to go on: the body of `call_back`.
        ///
        /// @param type The type of the callback.
        /// @param message The text of a line of the log.
        /// @param output What HiGHS tells.
        /// @param input What HiGHS reads back: whether to stop. Null for a line of the log.
        void handle(int type, const std::string& message, const HighsCallbackOutput& output, HighsCallbackInput* input);

        /// Hands the improving solution HiGHS tells to the incumbent handler, as a point of the model as given: where
        /// the run's user scaling scaled the model, a copy of it unscaled, `O(columns)`.
        ///
        /// @param output What HiGHS tells: the point, its objective and the progress of the search.
        /// @param input The place HiGHS reads an answer from, which this callback leaves asking for no stop.
        void report_incumbent(const HighsCallbackOutput& output, HighsCallbackInput* input);

        /// Whether the run should stop: the conditions of the run asked in order, cheapest first, the first that
        /// holds recorded; once one has held, every later question is answered with a stop.
        ///
        /// @param type The interrupt type HiGHS asked through.
        /// @param output What HiGHS tells.
        /// @return `true` where a condition holds.
        [[nodiscard]] bool should_stop(int type, const HighsCallbackOutput& output);

        // Mutable: HiGHS forms its table of names on the first lookup by name, and its writer of a copy logs and
        // checks its own sizes, so neither is `const`, though neither changes a fact of the model.
        /// The solver, which holds the model.
        mutable Highs highs_;
        /// The table from each variable to its column, and back.
        PositionTable<VariableId, Column> columns_;
        /// The table from each constraint to its row, and back.
        PositionTable<ConstraintId, Row> rows_;
        // Mutable: a read of the least and the greatest value of an expression merges it as a row is merged, which
        // changes no fact of the model.
        /// The accumulator a row is merged in.
        mutable RowAssembly assembly_;
        /// The columns of the last merged row.
        mutable std::vector<std::int32_t> merged_columns_;
        /// The sums of the last merged row, one per column.
        mutable std::vector<double> merged_values_;
        /// The costs of a block of columns, or of every column for a new objective.
        std::vector<double> column_costs_;
        /// The lower bounds of a block of columns.
        std::vector<double> column_lower_;
        /// The upper bounds of a block of columns.
        std::vector<double> column_upper_;
        /// The kinds of a block of columns.
        std::vector<HighsVarType> column_kinds_;
        /// The start of each column of a block with entries.
        std::vector<std::int32_t> column_starts_;
        /// The row of each entry of a block of columns.
        std::vector<std::int32_t> column_rows_;
        /// The value of each entry of a block of columns.
        std::vector<double> column_values_;
        /// The mask of a removal, one entry per column or row: 1 where it is removed; HiGHS's answer after.
        std::vector<std::int32_t> removal_mask_;
        /// The entries of a row before it is replaced, by column.
        std::vector<Entry<Column>> replaced_row_;
        /// The entries of the merged row that replaces it, by column.
        std::vector<Entry<Column>> replacing_row_;
        /// The batches, the open ones first, innermost last; those past `batch_depth_` are closed and keep their
        /// capacity for the next batch opened.
        std::vector<RowBatch> batches_;
        /// The number of open batches.
        std::size_t batch_depth_ = 0;
        /// The handler of the model's log; empty for none.
        LogHandler log_handler_;
        /// The handler of the model's incumbents; empty for none.
        IncumbentHandler incumbent_handler_;
        /// An improving solution unscaled, where the run's user scaling scaled the model.
        std::vector<double> unscaled_point_;
        /// The caller's conditions of the run in progress, which live for the length of `run`; null outside a run.
        const StopConditions* run_conditions_ = nullptr;
        /// The user scaling of the run in progress, or of the last run, read once at its start.
        UserScaling run_scaling_;
        /// When the run in progress started, by the steady clock: read only where a deadline or a polled function
        /// was given.
        std::chrono::steady_clock::time_point run_start_;
        /// Which condition stopped the last run.
        ConditionHeld condition_held_ = ConditionHeld::kNone;
        /// What the backend is doing now.
        BackendStage stage_ = BackendStage::kIdle;
        /// The activities of a model with no column: zeros.
        std::vector<double> zero_activities_;
        /// Held for the length of every call of a handler, so that no two run at once.
        std::mutex handler_mutex_;
    };
} // namespace hylix

#endif // HYLIX_BACKEND_BACKEND_H_C5700306_9A41_49C7_B985_4E2078665EE5
