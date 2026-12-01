// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// A model: `Model`, the variables, constraints and objective a user writes, held by HiGHS behind one pointer.
///
/// `Model` is a facade. The model lives in HiGHS, which the class reaches through a `Backend` it holds by a
/// `std::unique_ptr` and that no header of the library defines, so no HiGHS header reaches a user. Every template here
/// reduces its argument to plain typed data, a row buffer, a count and a spec, a span, and calls a private member
/// that is no template and is defined in `model.cc`, where HiGHS is known.
///
/// What it lends: adding variables, alone, in an array or a map, and constraints, alone or many in one call into
/// HiGHS, and the linearisations of an indicator, an and and an or; removing them; the objective; edits of bounds,
/// kinds and names; reads of what HiGHS holds, the least and greatest value of an expression and its text with the
/// names the model holds among them; a model's file, written and read; solving, the start a solve begins from: a full
/// or a partial point, or a basis, and the handlers of its log and of its better points; what a run leaves besides its
/// point, the rays, the ranging and an infeasible subsystem, and the assessment of a point. Ids are stable: a
/// variable's id is the count of variables added before it, and it is never given again. For the power user, the
/// matrix: HiGHS's own arrays lent row-wise or column-wise, ids translated to positions and back, rows and columns
/// added in bulk from compressed arrays, entries altered, and a model made from arrays.
///
/// The file uses the collections, the constraints, the expressions, the matrix and the foundation of the library,
/// and of the model `variable_spec.h`, `objective_sense.h`, `row_buffer.h`, `live_handles.h`, `block_names.h`,
/// `projections.h`, `indicator_refusal.h` and `file_error.h`, of the expressions `expression_text.h`, and of solving
/// the outcomes, the settings, `assignment.h`, `basis.h`, `ray.h`, `ranging.h`, `iis.h`, `point_assessment.h`,
/// `events.h` and `incumbent.h`. The map `hylix.h` lends it.
///
/// Every member is declared in the class with its contract. The bodies of its templates and inline members stand in
/// the parts it includes after the class, one per topic: `model_adds.h`, `model_edits.h`, `model_logic.h`,
/// `model_matrix.h`, `model_settings.h` and `model_solve.h`.

#ifndef HYLIX_MODEL_MODEL_H_23B4C5B3_17AB_429B_98A6_80CE38A16FE4
#define HYLIX_MODEL_MODEL_H_23B4C5B3_17AB_429B_98A6_80CE38A16FE4

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <initializer_list>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "hylix/collection/collections.h"
#include "hylix/collection/extents.h"
#include "hylix/collection/handle.h"
#include "hylix/collection/keyed.h"
#include "hylix/constraint/bounds.h"
#include "hylix/constraint/linear_constraint.h"
#include "hylix/constraint/literal_sum.h"
#include "hylix/expression/linear_expression.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/id_block.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/columnwise_matrix.h"
#include "hylix/matrix/compressed_matrix.h"
#include "hylix/matrix/entry.h"
#include "hylix/matrix/positions.h"
#include "hylix/matrix/rowwise_matrix.h"
#include "hylix/model/block_names.h"
#include "hylix/model/file_error.h"
#include "hylix/model/indicator_refusal.h"
#include "hylix/model/live_handles.h"
#include "hylix/model/objective_sense.h"
#include "hylix/model/projections.h"
#include "hylix/model/row_buffer.h"
#include "hylix/model/variable_spec.h"
#include "hylix/solve/assignment.h"
#include "hylix/solve/basis.h"
#include "hylix/solve/events.h"
#include "hylix/solve/iis.h"
#include "hylix/solve/incumbent.h"
#include "hylix/solve/outcome.h"
#include "hylix/solve/point_assessment.h"
#include "hylix/solve/ranging.h"
#include "hylix/solve/ray.h"
#include "hylix/solve/setting.h"
#include "hylix/solve/solution.h"
#include "hylix/solve/solve_error.h"
#include "hylix/solve/stop_conditions.h"

namespace hylix
{
    class Backend;

    namespace testing
    {
        class HighsModelReader;
    } // namespace testing

    /// A range of keys a map of a model can be made from: a forward range whose elements convert to its value type,
    /// a key of a map.
    ///
    /// @tparam Keys The type of the range, as it is passed.
    template<typename Keys>
    concept KeyRange = std::ranges::forward_range<Keys> && MapKey<std::ranges::range_value_t<Keys>> &&
        std::convertible_to<std::ranges::range_reference_t<Keys>, std::ranges::range_value_t<Keys>>;

    /// The key of a range of keys: its value type.
    ///
    /// @tparam Keys The type of the range.
    template<typename Keys>
        requires(KeyRange<Keys>)
    using KeyOf = std::ranges::range_value_t<Keys>;

    /// A change of the bounds of one element: its id and its new bounds. Plain data, what a range form of
    /// `Model::set_bounds` is reduced to.
    ///
    /// @tparam I The type of the id: `VariableId` or `ConstraintId`.
    template<typename I>
        requires(Index<I>)
    struct BoundsChange
    {
        /// The id of the element.
        I id;
        /// Its new bounds.
        Bounds bounds;
    };

    /// A model: variables, linear constraints and a linear objective, held by HiGHS.
    ///
    /// Made empty, minimising, and with no name unless given one; making one cannot be refused. Movable, not copyable:
    /// a copy would be a second solver. A model that was moved from may only be destroyed or assigned to. One thread
    /// at a time uses a model; it need not be the one that made it. A solve runs on the thread that calls it and on
    /// that thread's scheduler of HiGHS, of the count of threads the model asks for (`RunSettings::kThreads`).
    ///
    /// Every function that takes a variable or a constraint has the precondition that it is one of this model's: an
    /// id this model gave and has not removed. In a build with assertions the check catches an id this model never
    /// gave, a default-made one among them, and one it removed, with the message of `PositionTable::position_of`. An
    /// id is a number counted per model and carries no model, so a handle of another model whose number this model
    /// has also given is taken for this model's own element, silently, in every build; in a release build any broken
    /// precondition of this kind reads or writes another element or out of bounds.
    ///
    /// The limits named in the preconditions are the model's live settings of `ModelLimitSettings`: its infinite
    /// bound, `kInfiniteBound`, `1e20` unless changed, and its large matrix value, `kLargeMatrixValue`, `1e15` unless
    /// changed. A bound beyond the infinite bound on its outer side is taken by HiGHS as infinite, as is a cost at or
    /// beyond `kInfiniteCost`, `1e20` unless changed; a coefficient at or below `kSmallMatrixValue`, `1e-9` unless
    /// changed, is dropped by HiGHS, which warns of it in its log where it is not exactly zero.
    ///
    /// A bound at or beyond the infinite bound, or a coefficient at or beyond the large matrix value, HiGHS refuses.
    /// A build with assertions stops at the check that stands for it; a release build pays no branch for it, and so
    /// leaves it undefined: a refused change leaves the model as it was, but for `replace_row`, which is several calls
    /// and leaves the row partly replaced; a refused add leaves the ids one ahead of what HiGHS holds, so every later
    /// read or edit by id reaches another element, or past the last.
    ///
    /// No member of a model is called from a handler of it: a polled function of one of its solves, its log handler
    /// or its incumbent handler. A handler is handed a view and never the model, but nothing stops one from capturing
    /// the model, so every member has this precondition, checked in a build with assertions where the member first
    /// reaches the model's backend. In a release build it is undefined behaviour: whatever HiGHS makes of an edit under
    /// a running solve, or a lock taken twice. Destroying the model, or assigning to it, from a handler breaks it
    /// alike, and is checked nowhere. The members do not repeat it. A handler starts no run of another model either,
    /// and gives no model a handler: `solve`, `compute_iis`, `on_log`, `on_incumbent` and `clear_handlers` each have
    /// the precondition that the calling thread is not running a handler of any solve. The rule a program keeps is
    /// the simple one: a handler calls no model.
    ///
    /// Nothing the library is handed throws: a handler, a polled function, a projection of a plural add, a function
    /// that gives a coefficient, and the hooks that print or hash a key. The library is built without exceptions and
    /// catches nothing, so one that leaves such a function passes through code that was not written for it: the
    /// model is left in a state nothing describes, or the program ends. It is checked nowhere.
    ///
    /// A projection handed to a plural add may itself add to the model, a plural add among it: that add is made
    /// before the outer one gathers its next element, so its ids come before the outer block's, and the outer block
    /// stays consecutive.
    ///
    /// No HiGHS default is changed: HiGHS writes its log to the standard output unless told otherwise.
    class HYLIX_API Model
    {
    public:
        /// The empty model, with no name. HiGHS is made and asked nothing that logs.
        Model();

        /// The empty model of the name `name`. One `passModelName` where the name is not empty.
        ///
        /// HiGHS writes its banner, `Running HiGHS` with its version and copyright, once in a process: at the first
        /// call that can log of a solver whose log is on, which a new model's is. Naming the model is such a call, and
        /// so is every add, edit and solve; making a model and setting its settings are not. A program that wants no
        /// banner turns the log off first, `Model model; model.set(LogSettings::kOutput, false);`, and names the model
        /// after, `model.set_name(name)`.
        ///
        /// @param name The name of the model; an empty one is no name.
        explicit Model(std::string_view name);

        /// Not copyable: a copy would be a second solver.
        Model(const Model&) = delete;
        /// Not copyable: a copy would be a second solver.
        ///
        /// @return This model.
        Model& operator=(const Model&) = delete;

        /// The model `other` was, which is left moved from: it may only be destroyed or assigned to.
        ///
        /// @param other The model moved from.
        Model(Model&& other) noexcept;

        /// Makes this the model `other` was, which is left moved from, and ends the model this was. A model moved
        /// into itself is unchanged.
        ///
        /// @param other The model moved from.
        /// @return This model.
        Model& operator=(Model&& other) noexcept;

        /// Ends the model and HiGHS with it.
        ~Model();

        /// Adds a variable. One `addCols` of one column; one `changeColsIntegrality` more where it is integer and one
        /// `passColName` where it is named.
        ///
        /// @param spec Its bounds, kind and objective coefficient.
        /// @param name Its name; absent or empty for none.
        /// @return The variable.
        /// @pre This model was not moved from.
        /// @pre The model's count of variables ever added stays below `2^31 - 1`.
        /// @pre `spec.objective` is finite.
        /// @pre `spec.bounds.lower()` is below the model's infinite bound; a refused add is undefined behaviour in a
        ///     release build, as the class says.
        /// @pre `spec.bounds.upper()` is above the negative of the model's infinite bound, as the same.
        Variable add_variable(const VariableSpec& spec = {}, std::optional<std::string_view> name = std::nullopt);

        /// Adds a variable of the default spec, continuous, non-negative and of no cost, named `name`, as
        /// `add_variable(VariableSpec{}, name)` does: the form for a name alone, so that naming costs no `{}`.
        ///
        /// A template over what converts to a `std::string_view`, so that `add_variable({})` still means the spec.
        ///
        /// @tparam Name The type of the name: a string literal, a `std::string`, a `std::string_view`.
        /// @param name The name; an empty one is no name.
        /// @return The variable.
        /// @pre The preconditions of `add_variable(spec, name)`.
        template<typename Name>
            requires(std::convertible_to<const Name&, std::string_view>)
        Variable add_variable(const Name& name);

        /// Adds a binary variable: integer within `[0, 1]`. One `addCols` of one column and one
        /// `changeColsIntegrality`, and one `passColName` where it is named.
        ///
        /// @param name Its name; absent or empty for none.
        /// @return The variable.
        /// @pre This model was not moved from.
        /// @pre The model's count of variables ever added stays below `2^31 - 1`.
        BinaryVariable add_binary(std::optional<std::string_view> name = std::nullopt);

        /// Adds an array of variables of the shape `extents`, each of `spec`, as one block of consecutive ids, in
        /// row-major order. One `addCols`, and one `changeColsIntegrality` where they are integer. Where `name` is
        /// given and not empty, it is the base of each element's name, `x[i,j]`: one string per element is made and
        /// one `passColName` called, which costs what naming each costs.
        ///
        /// @tparam kRank The number of dimensions.
        /// @param extents The size of each dimension.
        /// @param spec The bounds, kind and objective coefficient of each.
        /// @param name The base of the elements' names; absent or empty for none.
        /// @return The array.
        /// @pre This model was not moved from.
        /// @pre The model's count of variables ever added stays below `2^31 - 1`.
        /// @pre `spec.objective` is finite.
        /// @pre `spec.bounds.lower()` is below the model's infinite bound; a refused add is undefined behaviour in a
        ///     release build, as the class says.
        /// @pre `spec.bounds.upper()` is above the negative of the model's infinite bound, as the same.
        template<std::size_t kRank>
            requires(kRank >= 1)
        VariableArray<kRank> add_variables(Extents<kRank> extents, const VariableSpec& spec = {},
                                           std::optional<std::string_view> name = std::nullopt);

        /// Adds an array of variables of the shape `extents`, each of the default spec, named as `name` is the base,
        /// as `add_variables(extents, VariableSpec{}, name)` does: the form for a name alone.
        ///
        /// A template over what converts to a `std::string_view`, so that `add_variables(extents, {})` still means
        /// the spec.
        ///
        /// @tparam kRank The number of dimensions.
        /// @tparam Name The type of the name: a string literal, a `std::string`, a `std::string_view`.
        /// @param extents The size of each dimension.
        /// @param name The base of the elements' names; empty for none.
        /// @return The array.
        /// @pre The preconditions of `add_variables(extents, spec, name)`.
        template<std::size_t kRank, typename Name>
            requires(kRank >= 1 && std::convertible_to<const Name&, std::string_view>)
        VariableArray<kRank> add_variables(Extents<kRank> extents, const Name& name);

        /// Adds an array of binary variables of the shape `extents`, each integer within `[0, 1]`, as
        /// `add_variables` does.
        ///
        /// @tparam kRank The number of dimensions.
        /// @param extents The size of each dimension.
        /// @param name The base of the elements' names; absent or empty for none.
        /// @return The array.
        /// @pre This model was not moved from.
        /// @pre The model's count of variables ever added stays below `2^31 - 1`.
        template<std::size_t kRank>
            requires(kRank >= 1)
        BinaryArray<kRank> add_binaries(Extents<kRank> extents, std::optional<std::string_view> name = std::nullopt);

        /// Adds a map of variables, one per key of `keys`, each of `spec`, as one block of consecutive ids in the
        /// order of the keys. One `addCols`, and one `changeColsIntegrality` where they are integer; the keys are
        /// walked twice where the range has no size, once otherwise. Nothing is asked of the keys but that they are
        /// keys: they need not print.
        ///
        /// @tparam Keys The type of the range of keys.
        /// @param keys The keys, distinct; a container given as an rvalue is moved into the map.
        /// @param spec The bounds, kind and objective coefficient of each.
        /// @return The map.
        /// @pre This model was not moved from.
        /// @pre The model's count of variables ever added stays below `2^31 - 1`.
        /// @pre `spec.objective` is finite.
        /// @pre `spec.bounds.lower()` is below the model's infinite bound; a refused add is undefined behaviour in a
        ///     release build, as the class says.
        /// @pre `spec.bounds.upper()` is above the negative of the model's infinite bound, as the same.
        /// @pre The keys are distinct.
        template<typename Keys>
            requires(KeyRange<Keys>)
        VariableMap<KeyOf<Keys>> add_variables(Keys&& keys, const VariableSpec& spec = {});

        /// Adds a map of variables, one per key of `keys`, each of `spec`, as the unnamed form does, and names the
        /// variable of the key `k` `name[k]`, where `name` is not empty. One string per key is made and one
        /// `passColName` called. The key is written by its `AbslStringify`, then its `std::formatter`, and only then as
        /// `absl::StrCat` writes a type with neither, an enum as its number; a key in parts by its parts, joined by
        /// commas (`NameableKey`).
        ///
        /// @tparam Keys The type of the range of keys, which print.
        /// @param keys The keys, distinct; a container given as an rvalue is moved into the map.
        /// @param spec The bounds, kind and objective coefficient of each.
        /// @param name The base of the variables' names; empty for none.
        /// @return The map.
        /// @pre The preconditions of the unnamed form.
        template<typename Keys>
            requires(KeyRange<Keys> && NameableKey<KeyOf<Keys>>)
        VariableMap<KeyOf<Keys>> add_variables(Keys&& keys, const VariableSpec& spec, std::string_view name);

        /// Adds a map of variables, one per key of `keys`, each of the default spec, and names the variable of the
        /// key `k` `name[k]`, as `add_variables(keys, VariableSpec{}, name)` does: the form for a name alone.
        ///
        /// A template over what converts to a `std::string_view`, so that `add_variables(keys, {})` still means the
        /// spec.
        ///
        /// @tparam Keys The type of the range of keys, which print.
        /// @tparam Name The type of the name: a string literal, a `std::string`, a `std::string_view`.
        /// @param keys The keys, distinct; a container given as an rvalue is moved into the map.
        /// @param name The base of the variables' names; empty for none.
        /// @return The map.
        /// @pre The preconditions of `add_variables(keys, spec)`.
        template<typename Keys, typename Name>
            requires(KeyRange<Keys> && NameableKey<KeyOf<Keys>> && std::convertible_to<const Name&, std::string_view>)
        VariableMap<KeyOf<Keys>> add_variables(Keys&& keys, const Name& name);

        /// Adds a map of variables, one per key of `keys`, each of the spec `spec_of_key` gives its key, as one
        /// block of consecutive ids in the order of the keys. The projection is called once per key, in order. One
        /// `addCols`, and one `changeColsIntegrality` where any is integer.
        ///
        /// @tparam Keys The type of the range of keys.
        /// @tparam Projection The type of the projection.
        /// @param keys The keys, distinct; a container given as an rvalue is moved into the map.
        /// @param spec_of_key The projection from a key to its variable's spec.
        /// @return The map.
        /// @pre This model was not moved from.
        /// @pre The model's count of variables ever added stays below `2^31 - 1`.
        /// @pre The objective coefficient of each spec is finite.
        /// @pre The lower bound of each spec is below the model's infinite bound; a refused add is undefined
        ///     behaviour in a release build, as the class says.
        /// @pre The upper bound of each spec is above the negative of the model's infinite bound, as the same.
        /// @pre The keys are distinct.
        template<typename Keys, typename Projection>
            requires(KeyRange<Keys> && SpecProjection<Projection, KeyOf<Keys>>)
        VariableMap<KeyOf<Keys>> add_variables(Keys&& keys, Projection spec_of_key);

        /// Adds a map of variables, one per key, each of the spec `spec_of_key` gives its key, as the unnamed form
        /// does, and names the variable of the key `k` `name[k]`, where `name` is not empty.
        ///
        /// @tparam Keys The type of the range of keys, which print.
        /// @tparam Projection The type of the projection.
        /// @param keys The keys, distinct; a container given as an rvalue is moved into the map.
        /// @param spec_of_key The projection from a key to its variable's spec.
        /// @param name The base of the variables' names; empty for none.
        /// @return The map.
        /// @pre The preconditions of the unnamed form.
        template<typename Keys, typename Projection>
            requires(KeyRange<Keys> && NameableKey<KeyOf<Keys>> && SpecProjection<Projection, KeyOf<Keys>>)
        VariableMap<KeyOf<Keys>> add_variables(Keys&& keys, Projection spec_of_key, std::string_view name);

        /// Adds a map of binary variables, one per key of `keys`, each integer within `[0, 1]`, as `add_variables`
        /// does. Nothing is asked of the keys but that they are keys.
        ///
        /// @tparam Keys The type of the range of keys.
        /// @param keys The keys, distinct; a container given as an rvalue is moved into the map.
        /// @return The map.
        /// @pre This model was not moved from.
        /// @pre The model's count of variables ever added stays below `2^31 - 1`.
        /// @pre The keys are distinct.
        template<typename Keys>
            requires(KeyRange<Keys>)
        BinaryMap<KeyOf<Keys>> add_binaries(Keys&& keys);

        /// Adds a map of binary variables, as the unnamed form does, and names the variable of the key `k`
        /// `name[k]`, where `name` is not empty. The key is written by its `AbslStringify`, then its `std::formatter`,
        /// and only then as `absl::StrCat` writes a type with neither, an enum as its number; a key in parts by its
        /// parts, joined by commas (`NameableKey`).
        ///
        /// @tparam Keys The type of the range of keys, which print.
        /// @param keys The keys, distinct; a container given as an rvalue is moved into the map.
        /// @param name The base of the variables' names; empty for none.
        /// @return The map.
        /// @pre The preconditions of the unnamed form.
        template<typename Keys>
            requires(KeyRange<Keys> && NameableKey<KeyOf<Keys>>)
        BinaryMap<KeyOf<Keys>> add_binaries(Keys&& keys, std::string_view name);

        /// Adds a constraint: its expression merged, each variable once with the sum of its coefficients and none
        /// whose sum is exactly zero, its constant moved into its bounds. One `addRows` of one row, and one
        /// `passRowName` where it is named; `O(terms)` and, once the model's buffers have grown, no allocation of the
        /// library's own: HiGHS copies the row into vectors of its own.
        ///
        /// A merged coefficient at or below HiGHS's `small_matrix_value` in size is dropped by HiGHS.
        ///
        /// @tparam C The type of the constraint.
        /// @param constraint The constraint.
        /// @param name Its name; absent or empty for none.
        /// @return The id of the constraint.
        /// @pre This model was not moved from.
        /// @pre Every variable of the expression is one of this model's.
        /// @pre The model's count of constraints ever added stays below `2^31 - 1`.
        /// @pre The expression's constant is finite.
        /// @pre The lower bound less the constant is below the model's infinite bound; a refused add is undefined
        ///     behaviour in a release build, as the class says.
        /// @pre The upper bound less the constant is above the negative of the model's infinite bound, as the same.
        /// @pre Every merged coefficient is finite.
        /// @pre Every merged coefficient is below the model's large matrix value in size, as the same.
        /// @pre The model's count of nonzeros stays below `2^31 - 1`.
        template<typename C>
            requires(Constraint<C>)
        ConstraintId add_constraint(const C& constraint, std::optional<std::string_view> name = std::nullopt);

        /// Adds a constraint on nothing yet: an empty row within `bounds`, for a model whose variables are given their
        /// columns later, by `add_variable(spec, entries)` or `add_variables(columns, specs)`. One `addRow` of no
        /// entry, and one `passRowName` where it is named.
        ///
        /// @param bounds The bounds of the row.
        /// @param name Its name; absent or empty for none.
        /// @return The id of the constraint.
        /// @pre This model was not moved from.
        /// @pre The model's count of constraints ever added stays below `2^31 - 1`.
        /// @pre The lower bound is below the model's infinite bound; a refused add is undefined behaviour in a release
        ///     build, as the class says.
        /// @pre The upper bound is above the negative of the model's infinite bound, as the same.
        ConstraintId add_constraint(Bounds bounds, std::optional<std::string_view> name = std::nullopt);

        /// Adds a constraint per element of `range`, the one `constraint_of` gives it, all in one `addRows`, as one
        /// block of consecutive ids in the order of the range. The projection is called once per element, in order,
        /// and may itself add to the model. Each row is merged as `add_constraint` merges it. A projection that gives
        /// a `Bounds` adds an empty row within it, as `add_constraint(bounds)` does; so do the projections of the
        /// other plural adds of constraints.
        ///
        /// @tparam Range The type of the range.
        /// @tparam Projection The type of the projection.
        /// @param range The elements.
        /// @param constraint_of The projection from an element to its constraint.
        /// @return The block of the constraints' ids.
        /// @pre This model was not moved from.
        /// @pre The model's count of constraints ever added stays below `2^31 - 1`: checked at once where the range
        ///     has a size, and row by row where it has none.
        /// @pre Each constraint holds the preconditions of `add_constraint` on its expression, its bounds, its
        ///     variables and its merged coefficients.
        /// @pre The model's count of nonzeros stays below `2^31 - 1`.
        template<typename Range, typename Projection>
            requires(std::ranges::input_range<Range> &&
                     ElementProjection<Projection, std::ranges::range_reference_t<Range>>)
        IdBlock<ConstraintId> add_constraints(Range&& range, Projection constraint_of);

        /// Adds a constraint per element of `range`, as the unnamed form does, and names the constraint of the
        /// element `e` `name[e]`, as a map names by its key, where `name` is not empty. The range is walked twice.
        ///
        /// @tparam Range The type of the range, whose elements print.
        /// @tparam Projection The type of the projection.
        /// @param range The elements.
        /// @param constraint_of The projection from an element to its constraint.
        /// @param name The base of the constraints' names; empty for none.
        /// @return The block of the constraints' ids.
        /// @pre The preconditions of the unnamed form.
        template<typename Range, typename Projection>
            requires(std::ranges::forward_range<Range> && NameableKey<std::ranges::range_value_t<Range>> &&
                     ElementProjection<Projection, std::ranges::range_reference_t<Range>>)
        IdBlock<ConstraintId> add_constraints(Range&& range, Projection constraint_of, std::string_view name);

        /// Adds an array of constraints of the shape `extents`, the constraint at each place the one
        /// `constraint_of` gives its indices, all in one `addRows`, as `add_constraints` of a range does. The
        /// projection is called with one `std::size_t` per dimension, once per place, in row-major order. Where
        /// `name` is given and not empty, the constraint at the indices `i, j` is named `name[i,j]`.
        ///
        /// @tparam kRank The number of dimensions.
        /// @tparam Projection The type of the projection.
        /// @param extents The size of each dimension.
        /// @param constraint_of The projection from the indices to their constraint.
        /// @param name The base of the constraints' names; absent or empty for none.
        /// @return The array of the constraints.
        /// @pre This model was not moved from.
        /// @pre The model's count of constraints ever added stays below `2^31 - 1`.
        /// @pre Each constraint holds the preconditions of `add_constraint` on its expression, its bounds, its
        ///     variables and its merged coefficients.
        /// @pre The model's count of nonzeros stays below `2^31 - 1`.
        template<std::size_t kRank, typename Projection>
            requires(kRank >= 1 && IndicesProjection<Projection, kRank>)
        ConstraintArray<kRank> add_constraints(Extents<kRank> extents, Projection constraint_of,
                                               std::optional<std::string_view> name = std::nullopt);

        /// Adds a map of constraints, one per key of `keys`, the one `constraint_of` gives the key, all in one
        /// `addRows`, as `add_constraints` of a range does, in the order of the keys. Nothing is asked of the keys
        /// but that they are keys.
        ///
        /// @tparam Keys The type of the range of keys.
        /// @tparam Projection The type of the projection.
        /// @param keys The keys, distinct; walked twice where the range has no size, and a container given as an
        ///     rvalue is moved into the map.
        /// @param constraint_of The projection from a key to its constraint.
        /// @return The map of the constraints.
        /// @pre This model was not moved from.
        /// @pre The model's count of constraints ever added stays below `2^31 - 1`.
        /// @pre Each constraint holds the preconditions of `add_constraint` on its expression, its bounds, its
        ///     variables and its merged coefficients.
        /// @pre The model's count of nonzeros stays below `2^31 - 1`.
        /// @pre The keys are distinct.
        template<typename Keys, typename Projection>
            requires(KeyRange<Keys> && ElementProjection<Projection, const KeyOf<Keys>&>)
        ConstraintMap<KeyOf<Keys>> add_constraints_by_key(Keys&& keys, Projection constraint_of);

        /// Adds a map of constraints, as the unnamed form does, and names the constraint of the key `k` `name[k]`,
        /// where `name` is not empty. The key is written by its `AbslStringify`, then its `std::formatter`, and only
        /// then as `absl::StrCat` writes a type with neither, an enum as its number; a key in parts by its parts,
        /// joined by commas (`NameableKey`).
        ///
        /// @tparam Keys The type of the range of keys, which print.
        /// @tparam Projection The type of the projection.
        /// @param keys The keys, distinct.
        /// @param constraint_of The projection from a key to its constraint.
        /// @param name The base of the constraints' names; empty for none.
        /// @return The map of the constraints.
        /// @pre The preconditions of the unnamed form.
        template<typename Keys, typename Projection>
            requires(KeyRange<Keys> && NameableKey<KeyOf<Keys>> && ElementProjection<Projection, const KeyOf<Keys>&>)
        ConstraintMap<KeyOf<Keys>> add_constraints_by_key(Keys&& keys, Projection constraint_of, std::string_view name);

        /// Adds the constraint `constraint` where `literal` is 1, and nothing where it is 0: an indicator,
        /// written as a row with a big-M per finite bound of the constraint, since HiGHS has no general constraint.
        /// With `L` and `U` the least and the greatest value the constraint's expression takes within the bounds its
        /// variables have at the call, `activity_bounds`:
        ///
        /// - for a finite upper bound `u`, the row `expression + (U - u) * literal <= U`, unless `U <= u`;
        /// - for a finite lower bound `l`, the row `expression + (L - l) * literal >= L`, unless `L >= l`.
        ///
        /// Where the literal is 0 each row is implied by the bounds; where it is 1 it is the constraint. A row the
        /// bounds already imply is not added, so a constraint they imply adds none, and so does one with neither bound.
        /// The rows go to HiGHS in one `addRows`, as one block of consecutive ids, upper first, each merged as
        /// `add_constraint` merges a row; the literal's variable may stand in the expression. `O(k)` for `k` terms, the
        /// expression appended once and merged through the model's own accumulator, one read of the bounds HiGHS holds
        /// per variable, and no allocation of the library's own once its buffers have grown.
        ///
        /// The bounds are read at the call: a bound of a variable loosened afterwards makes a row wrong, which the
        /// model does not see. A large big-M is as hard on the solver as any: the tighter the variables' bounds, the
        /// better the relaxation.
        ///
        /// A row that cannot be written is a refusal and not a precondition: whether it can is a condition on the
        /// bounds of every variable of the expression, which the caller does not hold by construction. Every row is
        /// checked before any is added, so a refused indicator adds nothing and gives no id.
        ///
        /// @tparam L The type of the literal: a binary variable, a literal, or what converts to one.
        /// @tparam C The type of the constraint.
        /// @param literal The literal that, where it is 1, makes the constraint hold.
        /// @param constraint The constraint.
        /// @return The block of the zero, one or two rows added; an `IndicatorRefusal` where a needed row cannot be
        ///     written: its end of the expression's values is infinite, with that end and the first variable, in the
        ///     order the expression names them, that makes it so, the upper one where both are; or its coefficient of
        ///     the literal's variable is at or beyond the model's large matrix value in size, or its bound, its end
        ///     less the constant of its expression, at or beyond the model's infinite bound in size, with the number
        ///     and the limit.
        /// @pre This model was not moved from.
        /// @pre The variable of `literal` is one of this model's.
        /// @pre Every variable of the expression is one of this model's.
        /// @pre The expression's constant is finite.
        /// @pre Every merged coefficient of the expression is finite.
        /// @pre No product or partial sum of the least or the greatest value of the expression overflows.
        /// @pre Every merged coefficient of a row added but the literal's is below the model's large matrix value in
        ///     size: those are the constraint's own; a refused add is undefined behaviour in a release build, as the
        ///     class says.
        /// @pre The model's count of constraints ever added stays below `2^31 - 1`.
        /// @pre The model's count of nonzeros, with the at most `k + 1` of each row, stays below `2^31 - 1`.
        template<typename L, typename C>
            requires(LiteralLike<const L&> && Constraint<C>)
        [[nodiscard]] std::expected<IdBlock<ConstraintId>, IndicatorRefusal> add_indicator(const L& literal,
                                                                                           const C& constraint);

        /// Makes `result` 1 exactly where every literal of `literals` is 1: their and, written as a row
        /// `result <= l` per literal `l` and the row `result >= sum(literals) - (n - 1)` of the `n` literals, in one
        /// `addRows`, as one block of `n + 1` consecutive ids in that order. Of no literal, the one row makes `result`
        /// 1. `O(n)`; the range is walked twice, and once more to count it where it has no size.
        ///
        /// @tparam L The type of the result: a binary variable, a literal, or what converts to one.
        /// @tparam R The type of the range of literals.
        /// @param result The literal that is the and of the others.
        /// @param literals The literals, which may name a variable twice, `result`'s among them.
        /// @return The block of the rows.
        /// @pre This model was not moved from.
        /// @pre The variable of `result` is one of this model's.
        /// @pre The variable of each literal is one of this model's.
        /// @pre The model's count of constraints ever added, with the `n + 1` of these, stays below `2^31 - 1`.
        /// @pre The model's count of nonzeros, with the at most `3n + 1` of these rows, stays below `2^31 - 1`.
        template<typename L, typename R>
            requires(LiteralLike<const L&> && LiteralRange<R>)
        IdBlock<ConstraintId> add_and(const L& result, R&& literals);

        /// Makes `result` 1 exactly where every literal written as an argument is 1, as the form of a range does:
        /// `add_and(result, a, !b)`.
        ///
        /// @tparam L The type of the result.
        /// @tparam Ls The types of the literals.
        /// @param result The literal that is the and of the others.
        /// @param literals The literals, one or more.
        /// @return The block of the rows.
        /// @pre The preconditions of the form of a range.
        template<typename L, typename... Ls>
            requires(LiteralLike<const L&> && sizeof...(Ls) > 0 && (LiteralLike<const Ls&> && ...))
        IdBlock<ConstraintId> add_and(const L& result, const Ls&... literals);

        /// Makes `result` 1 exactly where some literal of `literals` is 1: their or, written as a row
        /// `result >= l` per literal `l` and the row `result <= sum(literals)`, in one `addRows`, as one block of
        /// `n + 1` consecutive ids in that order. Of no literal, the one row makes `result` 0. `O(n)`; the range is
        /// walked twice, and once more to count it where it has no size.
        ///
        /// @tparam L The type of the result: a binary variable, a literal, or what converts to one.
        /// @tparam R The type of the range of literals.
        /// @param result The literal that is the or of the others.
        /// @param literals The literals, which may name a variable twice, `result`'s among them.
        /// @return The block of the rows.
        /// @pre This model was not moved from.
        /// @pre The variable of `result` is one of this model's.
        /// @pre The variable of each literal is one of this model's.
        /// @pre The model's count of constraints ever added, with the `n + 1` of these, stays below `2^31 - 1`.
        /// @pre The model's count of nonzeros, with the at most `3n + 1` of these rows, stays below `2^31 - 1`.
        template<typename L, typename R>
            requires(LiteralLike<const L&> && LiteralRange<R>)
        IdBlock<ConstraintId> add_or(const L& result, R&& literals);

        /// Makes `result` 1 exactly where some literal written as an argument is 1, as the form of a range does:
        /// `add_or(result, a, !b)`.
        ///
        /// @tparam L The type of the result.
        /// @tparam Ls The types of the literals.
        /// @param result The literal that is the or of the others.
        /// @param literals The literals, one or more.
        /// @return The block of the rows.
        /// @pre The preconditions of the form of a range.
        template<typename L, typename... Ls>
            requires(LiteralLike<const L&> && sizeof...(Ls) > 0 && (LiteralLike<const Ls&> && ...))
        IdBlock<ConstraintId> add_or(const L& result, const Ls&... literals);

        /// Adds a binary and makes it 1 exactly where every literal of `literals` is 1: `add_binary()` and then
        /// `add_and(result, literals)`, whose rows and costs it has. As every add, it may stand as a plain statement,
        /// the binary dropped; a result the model already holds is `add_and`'s.
        ///
        /// @tparam R The type of the range of literals.
        /// @param literals The literals, which may name a variable twice.
        /// @param name The name of the binary; absent or empty for none.
        /// @return The new binary, the and of the literals.
        /// @pre The preconditions of `add_binary`, and of `add_and` with the new binary as the result.
        template<typename R>
            requires(LiteralRange<R>)
        BinaryVariable add_binary_and(R&& literals, std::optional<std::string_view> name = std::nullopt);

        /// Adds a binary and makes it 1 exactly where every literal written as an argument is 1, as the form of a
        /// range does: `add_binary_and(a, !b)`. It takes no name, which could not follow the literals; the form of a
        /// range takes one, `add_binary_and(std::array{a, !b}, "both")`, and `set_name` names the binary after.
        ///
        /// @tparam Ls The types of the literals.
        /// @param literals The literals, one or more.
        /// @return The new binary, the and of the literals.
        /// @pre The preconditions of the form of a range.
        template<typename... Ls>
            requires(sizeof...(Ls) > 0 && (LiteralLike<const Ls&> && ...))
        BinaryVariable add_binary_and(const Ls&... literals);

        /// Adds a binary and makes it 1 exactly where some literal of `literals` is 1: `add_binary()` and then
        /// `add_or(result, literals)`, whose rows and costs it has. As every add, it may stand as a plain statement,
        /// the binary dropped; a result the model already holds is `add_or`'s.
        ///
        /// @tparam R The type of the range of literals.
        /// @param literals The literals, which may name a variable twice.
        /// @param name The name of the binary; absent or empty for none.
        /// @return The new binary, the or of the literals.
        /// @pre The preconditions of `add_binary`, and of `add_or` with the new binary as the result.
        template<typename R>
            requires(LiteralRange<R>)
        BinaryVariable add_binary_or(R&& literals, std::optional<std::string_view> name = std::nullopt);

        /// Adds a binary and makes it 1 exactly where some literal written as an argument is 1, as the form of a
        /// range does: `add_binary_or(a, !b)`. It takes no name, which could not follow the literals; the form of a
        /// range takes one, and `set_name` names the binary after.
        ///
        /// @tparam Ls The types of the literals.
        /// @param literals The literals, one or more.
        /// @return The new binary, the or of the literals.
        /// @pre The preconditions of the form of a range.
        template<typename... Ls>
            requires(sizeof...(Ls) > 0 && (LiteralLike<const Ls&> && ...))
        BinaryVariable add_binary_or(const Ls&... literals);

        /// Makes `expression` the objective, minimised: its merged coefficients the costs, every variable it does
        /// not name costing zero, and its constant the offset. As `set_objective`, whose name its messages carry.
        ///
        /// @tparam E The type of the expression.
        /// @param expression The objective.
        /// @pre The preconditions of `set_objective`.
        template<typename E>
            requires(LinearExpression<E>)
        void minimize(const E& expression);

        /// Makes `expression` the objective, maximised, as `set_objective`, whose name its messages carry.
        ///
        /// @tparam E The type of the expression.
        /// @param expression The objective.
        /// @pre The preconditions of `set_objective`.
        template<typename E>
            requires(LinearExpression<E>)
        void maximize(const E& expression);

        /// Makes `expression` the objective, sought in the sense `sense`: its merged coefficients the costs, a
        /// variable named twice costing the sum, every variable it does not name costing zero, and its constant the
        /// offset. `O(variables + terms)`: one `changeColsCost` of every column, one `changeObjectiveOffset` and one
        /// `changeObjectiveSense`. A merged coefficient at or beyond HiGHS's `infinite_cost` in size is taken by
        /// HiGHS as infinite.
        ///
        /// @tparam E The type of the expression.
        /// @param sense Whether it is minimised or maximised.
        /// @param expression The objective.
        /// @pre This model was not moved from.
        /// @pre Every variable of the expression is one of this model's.
        /// @pre The expression's constant is finite.
        /// @pre Every merged coefficient is finite.
        template<typename E>
            requires(LinearExpression<E>)
        void set_objective(ObjectiveSense sense, const E& expression);

        /// Sets the objective coefficient of `variable`. One `changeColCost`, `O(1)`; HiGHS itself walks every cost
        /// on such a change while the model holds an infinite one. A coefficient at or beyond HiGHS's
        /// `infinite_cost` in size is taken by HiGHS as infinite.
        ///
        /// @param variable The variable.
        /// @param coefficient Its new coefficient.
        /// @pre This model was not moved from.
        /// @pre `variable` is one of this model's.
        /// @pre `coefficient` is finite.
        void set_objective_coefficient(Variable variable, double coefficient);

        /// Sets the constant of the objective. One `changeObjectiveOffset`.
        ///
        /// @param offset The new constant.
        /// @pre This model was not moved from.
        /// @pre `offset` is finite.
        void set_objective_offset(double offset);

        /// Sets whether the objective is minimised or maximised. One `changeObjectiveSense`.
        ///
        /// @param sense The new sense.
        /// @pre This model was not moved from.
        void set_objective_sense(ObjectiveSense sense);

        /// Sets the bounds of `variable`. One `changeColBounds`. An empty interval makes the model infeasible.
        ///
        /// @param variable The variable.
        /// @param bounds Its new bounds.
        /// @pre This model was not moved from.
        /// @pre `variable` is one of this model's.
        /// @pre `bounds.lower()` is below the model's infinite bound; a refused change leaves the model as it was
        ///     in a release build, as the class says.
        /// @pre `bounds.upper()` is above the negative of the model's infinite bound, as the same.
        void set_bounds(Variable variable, Bounds bounds);

        /// Sets the lower bound of `variable` and keeps its upper: one read of HiGHS's bounds and one
        /// `changeColBounds`. A lower bound above the upper makes the interval empty, and the model infeasible.
        ///
        /// @param variable The variable.
        /// @param lower Its new lower bound; `-kInfinity` for none.
        /// @pre This model was not moved from.
        /// @pre `variable` is one of this model's.
        /// @pre `lower` is below the model's infinite bound, NaN refused with it; a refused change leaves the model
        ///     as it was in a release build, as the class says.
        void set_lower(Variable variable, double lower);

        /// Sets the upper bound of `variable` and keeps its lower: one read of HiGHS's bounds and one
        /// `changeColBounds`. An upper bound below the lower makes the interval empty, and the model infeasible.
        ///
        /// @param variable The variable.
        /// @param upper Its new upper bound; `kInfinity` for none.
        /// @pre This model was not moved from.
        /// @pre `variable` is one of this model's.
        /// @pre `upper` is above the negative of the model's infinite bound, NaN refused with it; a refused change
        ///     leaves the model as it was in a release build, as the class says.
        void set_upper(Variable variable, double upper);

        /// Sets the kind of `variable`. One `changeColIntegrality`.
        ///
        /// @param variable The variable.
        /// @param type Its new kind.
        /// @pre This model was not moved from.
        /// @pre `variable` is one of this model's.
        void set_type(Variable variable, VariableType type);

        /// Sets the bounds of `constraint`. One `changeRowBounds`. `Bounds::free()` switches the row off and keeps
        /// its id; an empty interval makes the model infeasible.
        ///
        /// @param constraint The constraint.
        /// @param bounds Its new bounds.
        /// @pre This model was not moved from.
        /// @pre `constraint` is one of this model's.
        /// @pre `bounds.lower()` is below the model's infinite bound; a refused change leaves the model as it was
        ///     in a release build, as the class says.
        /// @pre `bounds.upper()` is above the negative of the model's infinite bound, as the same.
        void set_bounds(ConstraintId constraint, Bounds bounds);

        /// Sets the lower bound of `constraint` and keeps its upper: one read of HiGHS's bounds and one
        /// `changeRowBounds`. A lower bound above the upper makes the interval empty, and the model infeasible.
        ///
        /// @param constraint The constraint.
        /// @param lower Its new lower bound; `-kInfinity` for none.
        /// @pre This model was not moved from.
        /// @pre `constraint` is one of this model's.
        /// @pre `lower` is below the model's infinite bound, NaN refused with it; a refused change leaves the model
        ///     as it was in a release build, as the class says.
        void set_lower(ConstraintId constraint, double lower);

        /// Sets the upper bound of `constraint` and keeps its lower: one read of HiGHS's bounds and one
        /// `changeRowBounds`. An upper bound below the lower makes the interval empty, and the model infeasible.
        ///
        /// @param constraint The constraint.
        /// @param upper Its new upper bound; `kInfinity` for none.
        /// @pre This model was not moved from.
        /// @pre `constraint` is one of this model's.
        /// @pre `upper` is above the negative of the model's infinite bound, NaN refused with it; a refused change
        ///     leaves the model as it was in a release build, as the class says.
        void set_upper(ConstraintId constraint, double upper);

        /// Sets the bounds of each variable of `variables` to the bounds at its place in `bounds`, in one
        /// `changeColsBounds` of the set of their columns. `O(variables)`; the library and HiGHS each allocate a few
        /// arrays of that size.
        ///
        /// @tparam Variables The type of the range of variables.
        /// @tparam BoundsRange The type of the range of bounds.
        /// @param variables The variables.
        /// @param bounds The new bounds, one per variable.
        /// @pre This model was not moved from.
        /// @pre `variables` and `bounds` have as many elements.
        /// @pre Each variable is one of this model's.
        /// @pre Each bounds holds the preconditions of `set_bounds` of one variable.
        /// @pre No variable is named twice: HiGHS refuses a set that names an index twice.
        template<typename Variables, typename BoundsRange>
            requires(std::ranges::input_range<Variables> &&
                     std::convertible_to<std::ranges::range_reference_t<Variables>, Variable> &&
                     std::ranges::input_range<BoundsRange> &&
                     std::convertible_to<std::ranges::range_reference_t<BoundsRange>, Bounds>)
        void set_bounds(Variables&& variables, BoundsRange&& bounds);

        /// Sets the bounds of each constraint of `constraints` to the bounds at its place in `bounds`, in one
        /// `changeRowsBounds` of the set of their rows, as for variables.
        ///
        /// @tparam Constraints The type of the range of constraints.
        /// @tparam BoundsRange The type of the range of bounds.
        /// @param constraints The constraints.
        /// @param bounds The new bounds, one per constraint.
        /// @pre This model was not moved from.
        /// @pre `constraints` and `bounds` have as many elements.
        /// @pre Each constraint is one of this model's.
        /// @pre Each bounds holds the preconditions of `set_bounds` of one constraint.
        /// @pre No constraint is named twice: HiGHS refuses a set that names an index twice.
        template<typename Constraints, typename BoundsRange>
            requires(std::ranges::input_range<Constraints> &&
                     std::convertible_to<std::ranges::range_reference_t<Constraints>, ConstraintId> &&
                     std::ranges::input_range<BoundsRange> &&
                     std::convertible_to<std::ranges::range_reference_t<BoundsRange>, Bounds>)
        void set_bounds(Constraints&& constraints, BoundsRange&& bounds);

        /// Removes `variable`, with its entries in every row, as `remove` of a range of one.
        ///
        /// @param variable The variable.
        /// @pre The preconditions of `remove` of a range of variables.
        void remove(Variable variable);

        /// Removes `constraint`, as `remove` of a range of one.
        ///
        /// @param constraint The constraint.
        /// @pre The preconditions of `remove` of a range of constraints.
        void remove(ConstraintId constraint);

        /// Removes each variable of `variables`, a range of handles or of ids, with its entries in every row: one
        /// `deleteCols` of a mask of every
        /// column, in which HiGHS turns its matrix column-wise where it is not, `O(nonzeros)`, and moves every column
        /// after the first removed; the library then rewrites its table of the variables in one pass, `O(columns)`.
        /// An empty range changes nothing and calls nothing. Where it removes every variable of a model that has named
        /// a variable, the library hands HiGHS a copy of its model, one `passModel`, `O(variables + constraints +
        /// nonzeros)`, and the basis HiGHS kept: HiGHS's vector of names would keep a buffer with no name in it, which
        /// its check of a crossing bound at the next solve reads past. The model reads the same afterwards.
        ///
        /// The id of a removed variable is dead for good: no member takes it again, and no variable is given it
        /// again. The survivors keep their ids, their bounds, kinds, costs and names; each moves up to the column
        /// after those that survive before it. A handle a collection holds goes on naming its variable. The next
        /// lookup by name forms HiGHS's table of names again, `O(columns)`.
        ///
        /// A removal ends every view of the model's matrix, every `Solution` and `DualSolution` of an earlier solve,
        /// whose point HiGHS drops, and a start set by `set_start`. HiGHS keeps its basis unless a basic variable is
        /// removed; it drops the basis then, and the next solve is cold. A `Basis` taken before the removal is
        /// refused by `set_basis`; an `Assignment` taken before it holds the values of the survivors as before.
        ///
        /// @tparam Variables The type of the range: of handles of variables, or of their ids, as the `IdBlock` a
        ///     bulk add gives.
        /// @param variables The variables.
        /// @pre This model was not moved from.
        /// @pre Each variable is one of this model's.
        /// @pre No variable is named twice.
        /// @pre It is not called from the projection of a plural add of constraints: the rows gathered so far name
        ///     their columns by where they stand.
        template<typename Variables>
            requires(std::ranges::input_range<Variables> &&
                     (std::convertible_to<std::ranges::range_reference_t<Variables>, Variable> ||
                      std::same_as<std::remove_cvref_t<std::ranges::range_reference_t<Variables>>, VariableId>) &&
                     !std::convertible_to<std::ranges::range_reference_t<Variables>, ConstraintId>)
        void remove(Variables&& variables);

        /// Removes the variables of a braced list, `model.remove({x, y})`, as `remove` of a range does.
        ///
        /// @param variables The variables.
        /// @pre The preconditions of `remove` of a range of variables.
        void remove(std::initializer_list<Variable> variables);

        /// Removes the constraints of a braced list, `model.remove({c, d})`, as `remove` of a range does.
        ///
        /// @param constraints The constraints.
        /// @pre The preconditions of `remove` of a range of constraints.
        void remove(std::initializer_list<ConstraintId> constraints);

        /// Removes each constraint of `constraints`: one `deleteRows` of a mask of every row, in which HiGHS turns its
        /// matrix column-wise where it is not, `O(nonzeros)`, and moves every row after the first removed; the
        /// library then rewrites its table of the constraints in one pass, `O(rows)`. An empty range changes nothing
        /// and calls nothing. It may be called from the projection of a plural add: the rows of that add are added
        /// after the survivors. Where it removes every constraint of a model that has named a constraint, the library
        /// hands HiGHS a copy of its model, as for variables.
        ///
        /// The id of a removed constraint is dead for good, as a variable's is; the survivors keep their ids, bounds
        /// and names, and each moves up to the row after those that survive before it.
        ///
        /// A removal ends every view of the model's matrix, every `Solution` and `DualSolution` of an earlier solve,
        /// and a start set by `set_start`. HiGHS keeps its basis unless a constraint whose row is nonbasic is removed:
        /// one that was tight at the last solve. A `Basis` taken before the removal is refused by `set_basis`.
        ///
        /// @tparam Constraints The type of the range of constraints.
        /// @param constraints The constraints.
        /// @pre This model was not moved from.
        /// @pre Each constraint is one of this model's.
        /// @pre No constraint is named twice.
        template<typename Constraints>
            requires(std::ranges::input_range<Constraints> &&
                     std::convertible_to<std::ranges::range_reference_t<Constraints>, ConstraintId> &&
                     !std::convertible_to<std::ranges::range_reference_t<Constraints>, Variable>)
        void remove(Constraints&& constraints);

        /// The number of live variables.
        ///
        /// @return The count of variables added and not removed.
        /// @pre This model was not moved from.
        [[nodiscard]] std::size_t variable_count() const;

        /// The number of live constraints.
        ///
        /// @return The count of constraints added and not removed.
        /// @pre This model was not moved from.
        [[nodiscard]] std::size_t constraint_count() const;

        /// The number of nonzero coefficients of the constraints.
        ///
        /// @return The count of entries HiGHS holds in its matrix.
        /// @pre This model was not moved from.
        [[nodiscard]] std::size_t nonzero_count() const;

        /// The bounds of `variable`, as HiGHS holds them: a finite bound beyond the infinite bound on its outer side
        /// reads as infinite.
        ///
        /// @param variable The variable.
        /// @return Its bounds.
        /// @pre This model was not moved from.
        /// @pre `variable` is one of this model's.
        [[nodiscard]] Bounds bounds(Variable variable) const;

        /// The kind of `variable`.
        ///
        /// @param variable The variable.
        /// @return Continuous or integer.
        /// @pre This model was not moved from.
        /// @pre `variable` is one of this model's.
        [[nodiscard]] VariableType type(Variable variable) const;

        /// The coefficient of `variable` in the objective, as HiGHS holds it: one at or beyond `infinite_cost` in
        /// size reads as infinite.
        ///
        /// @param variable The variable.
        /// @return Its coefficient.
        /// @pre This model was not moved from.
        /// @pre `variable` is one of this model's.
        [[nodiscard]] double objective_coefficient(Variable variable) const;

        /// The bounds of `constraint`, as HiGHS holds them.
        ///
        /// @param constraint The constraint.
        /// @return Its bounds.
        /// @pre This model was not moved from.
        /// @pre `constraint` is one of this model's.
        [[nodiscard]] Bounds bounds(ConstraintId constraint) const;

        /// Whether the objective is minimised or maximised.
        ///
        /// @return The sense.
        /// @pre This model was not moved from.
        [[nodiscard]] ObjectiveSense objective_sense() const;

        /// The constant of the objective.
        ///
        /// @return The offset.
        /// @pre This model was not moved from.
        [[nodiscard]] double objective_offset() const;

        /// Whether `variable` is one of this model's: added and not removed. Total: any variable may be asked about,
        /// a default-made one among them.
        ///
        /// @param variable The variable.
        /// @return `true` where it names a live variable of this model.
        /// @pre This model was not moved from.
        [[nodiscard]] bool is_live(Variable variable) const;

        /// Whether `variable` is one of this model's: added and not removed. Total: any id may be asked about.
        ///
        /// @param variable The id.
        /// @return `true` where it names a live variable of this model.
        /// @pre This model was not moved from.
        [[nodiscard]] bool is_live(VariableId variable) const;

        /// Whether `constraint` is one of this model's: added and not removed. Total.
        ///
        /// @param constraint The id.
        /// @return `true` where it names a live constraint of this model.
        /// @pre This model was not moved from.
        [[nodiscard]] bool is_live(ConstraintId constraint) const;

        /// The live variables, in the order HiGHS holds them: element `c` is the variable at column `c`.
        ///
        /// @return A view, valid until a variable is next added or removed.
        /// @pre This model was not moved from.
        [[nodiscard]] LiveVariables variables() const HYLIX_LIFETIME_BOUND;

        /// The live constraints, in the order HiGHS holds them: element `r` is the constraint at row `r`.
        ///
        /// @return A view, valid until a constraint is next added or removed.
        /// @pre This model was not moved from.
        [[nodiscard]] LiveConstraints constraints() const HYLIX_LIFETIME_BOUND;

        /// `variable` as a binary variable, where it is one: integer, with its bounds within `[0, 1]`, a lower bound
        /// at least 0 and an upper bound at most 1. An empty range and one that holds no integer, `[0.3, 0.6]`, are
        /// within `[0, 1]` and so count.
        ///
        /// @param variable The variable.
        /// @return The binary variable of its id; absent where it is not integer within `[0, 1]`.
        /// @pre This model was not moved from.
        /// @pre `variable` is one of this model's.
        [[nodiscard]] std::optional<BinaryVariable> as_binary(Variable variable) const;

        /// The name of the model.
        ///
        /// @return A view of the name HiGHS holds, valid until the model is next changed; absent where it has none.
        /// @pre This model was not moved from.
        [[nodiscard]] std::optional<std::string_view> name() const HYLIX_LIFETIME_BOUND;

        /// The name of `variable`.
        ///
        /// @param variable The variable.
        /// @return A view of the name HiGHS holds, valid until the model is next changed; absent where it has none.
        /// @pre This model was not moved from.
        /// @pre `variable` is one of this model's.
        [[nodiscard]] std::optional<std::string_view> name(Variable variable) const HYLIX_LIFETIME_BOUND;

        /// The name of `constraint`.
        ///
        /// @param constraint The constraint.
        /// @return A view of the name HiGHS holds, valid until the model is next changed; absent where it has none.
        /// @pre This model was not moved from.
        /// @pre `constraint` is one of this model's.
        [[nodiscard]] std::optional<std::string_view> name(ConstraintId constraint) const HYLIX_LIFETIME_BOUND;

        /// Names the model, or clears its name. One `passModelName`.
        ///
        /// @param name The name; absent or empty to leave the model with none.
        /// @pre This model was not moved from.
        void set_name(std::optional<std::string_view> name);

        /// Names `variable`. One `passColName`. A name once given cannot be taken back: HiGHS has no call that clears
        /// a column's name. A name another variable holds too is accepted, and HiGHS warns of it.
        ///
        /// @param variable The variable.
        /// @param name The name.
        /// @pre This model was not moved from.
        /// @pre `variable` is one of this model's.
        /// @pre `name` is not empty: HiGHS knows the empty name as no name and refuses it.
        void set_name(Variable variable, std::string_view name);

        /// Names `constraint`, as a variable is named. One `passRowName`. A name once given cannot be taken back.
        ///
        /// @param constraint The constraint.
        /// @param name The name.
        /// @pre This model was not moved from.
        /// @pre `constraint` is one of this model's.
        /// @pre `name` is not empty: HiGHS knows the empty name as no name and refuses it.
        void set_name(ConstraintId constraint, std::string_view name);

        /// The variable of the name `name`. One `getColByName`, which forms HiGHS's table of names the first time.
        /// Where no variable or more than one has the name, HiGHS writes a line headed `ERROR` to its log, where its
        /// log is on; the library changes no default of HiGHS and so does not silence it.
        ///
        /// @param name The name.
        /// @return The variable; absent where `name` is empty, or no variable or more than one has it.
        /// @pre This model was not moved from.
        [[nodiscard]] std::optional<Variable> find_variable(std::string_view name) const;

        /// The constraint of the name `name`. One `getRowByName`. Where no constraint or more than one has the name,
        /// HiGHS writes a line headed `ERROR` to its log, where its log is on, as for variables.
        ///
        /// @param name The name.
        /// @return The constraint; absent where `name` is empty, or no constraint or more than one has it.
        /// @pre This model was not moved from.
        [[nodiscard]] std::optional<ConstraintId> find_constraint(std::string_view name) const;

        /// The least and the greatest value `expression` takes within the bounds its variables have now, as a
        /// `Bounds`: each term at the bound of its variable its coefficient leads to, the terms of a variable named
        /// twice merged first, and the constant added. An end a variable leaves without bound is infinite. Where a
        /// variable's bounds are empty the answer may be empty too. `O(terms)`: the expression is appended once and
        /// merged through the model's own accumulator, as a row is, and the bounds HiGHS holds are read once per
        /// variable; no allocation of the library's own once its buffers have grown. What `add_indicator` writes its
        /// big-M from.
        ///
        /// @tparam E The type of the expression.
        /// @param expression The expression.
        /// @return The interval of its values.
        /// @pre This model was not moved from.
        /// @pre Every variable of the expression is one of this model's.
        /// @pre The expression's constant is finite.
        /// @pre Every merged coefficient is finite.
        /// @pre No product or partial sum of the least or the greatest value overflows.
        template<typename E>
            requires(LinearExpression<E>)
        [[nodiscard]] Bounds activity_bounds(const E& expression) const;

        /// The text of `expression` with the names this model holds: each variable by its name, or as it prints,
        /// `variable 3`, where it has none, in the form an expression prints in, its terms as appended:
        /// `2 x - variable 1 + 5`. `O(terms)`, one read of a name per term; it allocates the text.
        ///
        /// @tparam E The type of the expression.
        /// @param expression The expression.
        /// @return The text.
        /// @pre This model was not moved from.
        /// @pre Every variable of the expression is one of this model's.
        template<typename E>
            requires(LinearExpression<E>)
        [[nodiscard]] std::string describe(const E& expression) const;

        /// The text of `constraint` with the names this model holds, as `describe` of an expression writes its
        /// expression, in the form a constraint prints in: `x + 3 <= 10`, `1 <= x - 2 y <= 3`, `x + 1 == 2`.
        /// `O(terms)`; it allocates the text.
        ///
        /// @tparam C The type of the constraint.
        /// @param constraint The constraint, which need not be one of the model's.
        /// @return The text.
        /// @pre This model was not moved from.
        /// @pre Every variable of the expression is one of this model's.
        template<typename C>
            requires(Constraint<C>)
        [[nodiscard]] std::string describe(const C& constraint) const;

        /// The text of the row the model holds for `constraint`, with the names this model holds, as `describe` of a
        /// constraint writes it: its expression as HiGHS holds it, a constant moved into its bounds when it was added,
        /// and its bounds, `x + 2 y <= 4`, an empty row as `0 >= 2`. Read from HiGHS: the row alone where HiGHS holds
        /// its matrix row-wise, `O(row)`, and every column where it holds it column-wise, `O(nonzeros)`; one read of a
        /// name per term. It allocates the text and the row read.
        ///
        /// @param constraint The constraint.
        /// @return The text.
        /// @pre This model was not moved from.
        /// @pre `constraint` is one of this model's.
        [[nodiscard]] std::string describe(ConstraintId constraint) const;

        /// The constraint matrix as HiGHS holds it row-wise: a view of HiGHS's own arrays and the model's tables of
        /// ids and positions, with no copy. `O(1)` where HiGHS holds the matrix row-wise, as it does after rows were
        /// added with more entries than it held; otherwise one conversion by HiGHS's `ensureRowwise`,
        /// `O(nonzeros + rows)` and a new allocation of the three arrays. The conversion changes no fact of the model
        /// and keeps HiGHS's basis and solution, so a `Solution` of the last solve stays valid; it ends every
        /// column-wise view.
        ///
        /// @return The view, valid until the model is next edited, solved, asked for `columnwise()`, given a start
        ///     or a basis, asked for a primal ray, its ranging or a subsystem, asked to assess a point, moved or ended.
        /// @pre This model was not moved from.
        [[nodiscard]] RowwiseMatrix rowwise() HYLIX_LIFETIME_BOUND;

        /// The constraint matrix as HiGHS holds it column-wise, as `rowwise()` mirrored. `O(1)` where HiGHS holds the
        /// matrix column-wise, as it does after a solve and after any edit of an entry; otherwise one conversion by
        /// HiGHS's `ensureColwise`, `O(nonzeros + columns)`. It ends every row-wise view.
        ///
        /// @return The view, valid until the model is next edited, solved, asked for `rowwise()`, moved or ended.
        /// @pre This model was not moved from.
        [[nodiscard]] ColumnwiseMatrix columnwise() HYLIX_LIFETIME_BOUND;

        /// The coefficient of `variable` in `constraint`. One `getCoeff`, which searches one row or one column,
        /// whichever HiGHS holds; it converts nothing.
        ///
        /// @param constraint The constraint.
        /// @param variable The variable.
        /// @return The coefficient; 0 where the row holds no entry of the variable.
        /// @pre This model was not moved from.
        /// @pre `constraint` is one of this model's.
        /// @pre `variable` is one of this model's.
        [[nodiscard]] double coefficient(ConstraintId constraint, Variable variable) const;

        /// The column `variable` stands at in HiGHS now. `O(1)`.
        ///
        /// @param variable The variable.
        /// @return Its column.
        /// @pre This model was not moved from.
        /// @pre `variable` is one of this model's.
        [[nodiscard]] Column column_of(Variable variable) const;

        /// The column the variable of `variable` stands at in HiGHS now, as `column_of(Variable)`.
        ///
        /// @param variable The id of the variable.
        /// @return Its column.
        /// @pre This model was not moved from.
        /// @pre `variable` is one of this model's.
        [[nodiscard]] Column column_of(VariableId variable) const;

        /// The variable at `column`. `O(1)`. Element `c` of `variables()` is the same.
        ///
        /// @param column The column.
        /// @return The variable that stands there.
        /// @pre This model was not moved from.
        /// @pre `column` is below `variable_count()`.
        [[nodiscard]] Variable variable_at(Column column) const;

        /// The row `constraint` stands at in HiGHS now. `O(1)`.
        ///
        /// @param constraint The constraint.
        /// @return Its row.
        /// @pre This model was not moved from.
        /// @pre `constraint` is one of this model's.
        [[nodiscard]] Row row_of(ConstraintId constraint) const;

        /// The constraint at `row`. `O(1)`. Element `r` of `constraints()` is the same.
        ///
        /// @param row The row.
        /// @return The constraint that stands there.
        /// @pre This model was not moved from.
        /// @pre `row` is below `constraint_count()`.
        [[nodiscard]] ConstraintId constraint_at(Row row) const;

        /// Adds a constraint per row of `rows`, within the bounds at its place in `bounds`, all in one `addRows`, as
        /// one block of consecutive ids in the order of the rows. No row is merged or checked again: the matrix's
        /// invariant holds what HiGHS refuses of the rows' structure. `O(entries)`: one pass translates each variable
        /// to its column. Where HiGHS holds its matrix column-wise and the rows hold more entries than it, HiGHS turns
        /// it row-wise first, `O(nonzeros)`; otherwise it inserts the rows into the column-wise matrix,
        /// `O(nonzeros + columns)`. An entry at or below HiGHS's `small_matrix_value` in size is dropped by HiGHS.
        /// The constraints are not named; `set_name` names one.
        ///
        /// @param rows The rows, each over this model's variables.
        /// @param bounds The bounds of each row.
        /// @return The block of the constraints' ids.
        /// @pre This model was not moved from.
        /// @pre Every variable of the rows is one of this model's.
        /// @pre `bounds` holds one element per row.
        /// @pre The model's count of constraints ever added stays below `2^31 - 1`.
        /// @pre The model's count of nonzeros stays below `2^31 - 1`.
        /// @pre The lower bound of each row is below the model's infinite bound; a refused add is undefined behaviour
        ///     in a release build, as the class says.
        /// @pre The upper bound of each row is above the negative of the model's infinite bound, as the same.
        /// @pre Every value is below the model's large matrix value in size, as the same.
        IdBlock<ConstraintId> add_constraints(const CompressedRows& rows, std::span<const Bounds> bounds);

        /// Adds a variable per column of `columns`, of the spec at its place in `specs`, all in one `addCols`, and one
        /// `changeColsIntegrality` where any is integer, as one block of consecutive ids in the order of the columns.
        /// `O(entries)`: one pass translates each constraint to its row. Where HiGHS holds its matrix row-wise and the
        /// columns hold more entries than it, HiGHS turns it column-wise first, `O(nonzeros)`; otherwise it inserts
        /// the columns into the row-wise matrix, `O(nonzeros + rows)`. An entry at or below HiGHS's
        /// `small_matrix_value` in size is dropped by HiGHS. The variables are not named; `set_name` names one.
        ///
        /// @param columns The columns, each over this model's constraints.
        /// @param specs The bounds, kind and objective coefficient of each variable.
        /// @return The variables, an array of one dimension in the order of the columns.
        /// @pre This model was not moved from.
        /// @pre Every constraint of the columns is one of this model's.
        /// @pre `specs` holds one element per column.
        /// @pre The model's count of variables ever added stays below `2^31 - 1`.
        /// @pre The model's count of nonzeros stays below `2^31 - 1`.
        /// @pre The objective coefficient of each spec is finite.
        /// @pre The lower bound of each spec is below the model's infinite bound; a refused add is undefined
        ///     behaviour in a release build, as the class says.
        /// @pre The upper bound of each spec is above the negative of the model's infinite bound, as the same.
        /// @pre Every value is below the model's large matrix value in size, as the same.
        VariableArray<1> add_variables(const CompressedColumns& columns, std::span<const VariableSpec> specs);

        /// Adds a variable with its column: its cost and its coefficients enter in one step, column generation's
        /// call. One `addCol`, one `changeColsIntegrality` more where it is integer and one `passColName` where it is
        /// named. HiGHS keeps its basis, the new column nonbasic, so the next solve starts from it. Where HiGHS holds
        /// its matrix row-wise and the column holds more entries than it, HiGHS turns it column-wise first,
        /// `O(nonzeros)`; otherwise it inserts the column into the row-wise matrix, `O(nonzeros + rows)`. An entry at
        /// or below HiGHS's `small_matrix_value` in size, a zero among them, is dropped by HiGHS.
        ///
        /// The entries are read once; where they are not a contiguous range of `Entry<ConstraintId>`, they are copied
        /// into a buffer of the model's first, which allocates only where it is longer than ever.
        ///
        /// @tparam Entries The type of the range of entries.
        /// @param spec Its bounds, kind and objective coefficient.
        /// @param entries Its column: a constraint and a coefficient per entry.
        /// @param name Its name; absent or empty for none.
        /// @return The variable.
        /// @pre This model was not moved from.
        /// @pre Every constraint of the column is one of this model's.
        /// @pre The model's count of variables ever added stays below `2^31 - 1`.
        /// @pre The model's count of nonzeros stays below `2^31 - 1`.
        /// @pre `spec.objective` is finite.
        /// @pre `spec.bounds.lower()` is below the model's infinite bound; a refused add is undefined behaviour in a
        ///     release build, as the class says.
        /// @pre `spec.bounds.upper()` is above the negative of the model's infinite bound, as the same.
        /// @pre Every value of the column is finite.
        /// @pre Every value of the column is below the model's large matrix value in size, as the same.
        /// @pre No constraint stands twice in the column, as the same.
        template<typename Entries>
            requires(std::ranges::input_range<Entries> &&
                     std::convertible_to<std::ranges::range_reference_t<Entries>, Entry<ConstraintId>>)
        Variable add_variable(const VariableSpec& spec, Entries&& entries,
                              std::optional<std::string_view> name = std::nullopt);

        /// Sets the coefficient of `variable` in `constraint`; a zero removes the entry. One `changeCoeff`, which
        /// turns HiGHS's matrix column-wise where it is not, `O(nonzeros)`, and then searches the column; an entry
        /// added or removed shifts every entry after it, `O(nonzeros + columns)`. HiGHS keeps its basis, as an alien
        /// one where the variable is basic, and drops its solution. A value at or below HiGHS's `small_matrix_value`
        /// in size counts as zero: an entry it would add is not added, and HiGHS warns of it, even of an exact zero.
        ///
        /// Many entries changed are many calls, each `O(nonzeros)` at worst: HiGHS has no batch of them. Where much of
        /// the matrix is rewritten, the honest path is a new model, `from_rows` or `from_columns`.
        ///
        /// @param constraint The constraint.
        /// @param variable The variable.
        /// @param value The new coefficient.
        /// @pre This model was not moved from.
        /// @pre `constraint` is one of this model's.
        /// @pre `variable` is one of this model's.
        /// @pre `value` is finite.
        /// @pre `value` is below the model's large matrix value in size; a refused change leaves the model as it was
        ///     in a release build, as the class says.
        void set_coefficient(ConstraintId constraint, Variable variable, double value);

        /// Multiplies the row of `constraint` and its bounds by `factor`. A negative factor swaps the bounds it scales,
        /// and the row's status in HiGHS's basis with them; an infinite bound stays infinite. One `scaleRow`, which
        /// turns HiGHS's matrix column-wise where it is not, `O(nonzeros)`, and then walks every column,
        /// `O(nonzeros)`. HiGHS keeps its basis and drops its solution.
        ///
        /// Where the preconditions hold, the constraint holds the same points as before, in exact numbers, but for
        /// one thing: HiGHS checks nothing of the scaled row, and the next solve drops a coefficient the scaling took
        /// to or below the model's small matrix value in size, as an add would. The products are rounded as
        /// `double`s, and HiGHS's tolerances hold the scaled row, not the one before.
        ///
        /// @param constraint The constraint.
        /// @param factor The factor.
        /// @pre This model was not moved from.
        /// @pre `constraint` is one of this model's.
        /// @pre `factor` is finite and not zero.
        /// @pre Where it is finite, the lower bound stays below the model's infinite bound in size once scaled: HiGHS
        ///     would take one past it as no bound, or refuse the next solve.
        /// @pre Where it is finite, the upper bound stays below the model's infinite bound in size once scaled, as
        ///     the same.
        /// @pre Every scaled coefficient is below the model's large matrix value in size: the next solve is refused
        ///     otherwise.
        void scale_row(ConstraintId constraint, double factor);

        /// Multiplies the column of `variable` and its objective coefficient by `factor`, and divides its bounds by
        /// it: the variable `x` becomes `x / factor`. A negative factor swaps the bounds, and the column's status in
        /// HiGHS's basis with them; an infinite bound stays infinite. One `scaleCol`, which turns HiGHS's matrix
        /// column-wise where it is not, `O(nonzeros)`, and then scales the column. HiGHS keeps its basis and drops its
        /// solution. An integer variable's values would be no integers of the original, so it is not scaled.
        ///
        /// Where the preconditions hold, each point of the model before is a point after, its value of the variable
        /// divided by `factor`, of the same objective value, in exact numbers, but for one thing: HiGHS checks nothing
        /// of the scaled column, and the next solve drops a coefficient the scaling took to or below the model's small
        /// matrix value in size, as an add would. The products are rounded as `double`s, and HiGHS's tolerances hold
        /// the scaled variable, not the one before.
        ///
        /// @param variable The variable.
        /// @param factor The factor.
        /// @pre This model was not moved from.
        /// @pre `variable` is one of this model's.
        /// @pre `factor` is finite and not zero.
        /// @pre `variable` is continuous.
        /// @pre Where it is finite, the lower bound stays below the model's infinite bound in size once scaled: HiGHS
        ///     would take one past it as no bound, or refuse the next solve.
        /// @pre Where it is finite, the upper bound stays below the model's infinite bound in size once scaled, as
        ///     the same.
        /// @pre The scaled objective coefficient is below the model's infinite cost in size: HiGHS would take one past
        ///     it as infinite.
        /// @pre Every scaled coefficient is below the model's large matrix value in size: the next solve is refused
        ///     otherwise.
        void scale_column(Variable variable, double factor);

        /// Makes the row of `constraint` the expression `expression`, merged as `add_constraint` merges it, with the
        /// bounds the constraint has: it reads `lower <= expression <= upper`. Where the expression has a constant,
        /// it is moved into the bounds, as `add_constraint` moves it, by one `changeRowBounds`; where it has none, the
        /// bounds stay as they are. Then one `changeCoeff` per entry that differs, the entries removed first and the
        /// entries set after: reading the row costs `O(nonzeros)` where HiGHS holds its matrix column-wise and the
        /// row alone otherwise, and each entry added or removed costs `O(nonzeros + columns)` in HiGHS, after one
        /// conversion to column-wise where HiGHS holds it row-wise. HiGHS keeps its basis and drops its solution.
        ///
        /// The bounds go first since they are what HiGHS would refuse soonest. It is several calls, not one: a
        /// replacement HiGHS refuses partway, in a release build where a precondition is broken, leaves the row partly
        /// replaced, the calls before the refused one made.
        ///
        /// @tparam E The type of the expression.
        /// @param constraint The constraint.
        /// @param expression Its new row.
        /// @pre This model was not moved from.
        /// @pre `constraint` is one of this model's.
        /// @pre Every variable of the expression is one of this model's.
        /// @pre The expression's constant is finite.
        /// @pre The lower bound less the constant is below the model's infinite bound; a refused change leaves the
        ///     row partly replaced in a release build, as said above.
        /// @pre The upper bound less the constant is above the negative of the model's infinite bound, as the same.
        /// @pre Every merged coefficient is finite.
        /// @pre Every merged coefficient is below the model's large matrix value in size, as the same.
        /// @pre The model's count of nonzeros stays below `2^31 - 1`.
        template<typename E>
            requires(LinearExpression<E>)
        void replace_row(ConstraintId constraint, const E& expression);

        /// A model made from arrays: its constraints the rows of `rows` within `row_bounds`, its variables those of
        /// `variables`, and the objective their costs and `offset`, sought in the sense `sense`. One `passModel` of
        /// the rows as they are, which HiGHS checks once more and then turns column-wise, `O(nonzeros)`; the model's
        /// ids are `0` to `n - 1` and `0` to `m - 1` in the order given, and it has no name. The fastest way into
        /// HiGHS: no row is merged and no id translated. HiGHS's limits are its defaults, those of a new model, and so
        /// is its log: the model is made with HiGHS's banner and log on, to the console. A program that wants none of
        /// it sets up a model first, quiet, and hands it to the form that takes one, `from_rows(…, offset, into)`.
        ///
        /// @param rows The rows, each over the variables numbered as `variables` lists them.
        /// @param row_bounds The bounds of each row.
        /// @param variables The bounds, kind and objective coefficient of each variable.
        /// @param sense Whether the objective is minimised or maximised.
        /// @param offset The constant of the objective.
        /// @return The model.
        /// @pre `row_bounds` holds one element per row.
        /// @pre The count of rows, of variables and of entries is below `2^31 - 1` each.
        /// @pre Every variable of the rows is below the count of `variables`.
        /// @pre Every value is below the large matrix value of a new model, `1e15`, in size.
        /// @pre The lower bound of each row is below the infinite bound of a new model, `1e20`.
        /// @pre The upper bound of each row is above the negative of that infinite bound.
        /// @pre The lower bound of each variable is below that infinite bound.
        /// @pre The upper bound of each variable is above the negative of that infinite bound.
        /// @pre The objective coefficient of each variable is finite.
        /// @pre `offset` is finite.
        [[nodiscard]] static Model from_rows(const CompressedRows& rows, std::span<const Bounds> row_bounds,
                                             std::span<const VariableSpec> variables, ObjectiveSense sense,
                                             double offset = 0.0);

        /// A model made from arrays, as `from_rows`, into `into`, a model the caller set up and that has given no id:
        /// its settings and its handlers are kept, so that a model made quiet logs nothing while it is made large.
        /// HiGHS's limits are those of `into`. One `passModel`, as `from_rows`, which replaces HiGHS's model whole, so
        /// the model has no name, whatever `into` had; `set_name` names it after.
        ///
        /// @param rows The rows, each over the variables numbered as `variables` lists them.
        /// @param row_bounds The bounds of each row.
        /// @param variables The bounds, kind and objective coefficient of each variable.
        /// @param sense Whether the objective is minimised or maximised.
        /// @param offset The constant of the objective.
        /// @param into The model made into, which has given no id.
        /// @return The model, `into`.
        /// @pre `into` was not moved from.
        /// @pre `into` has given no variable and no constraint.
        /// @pre The preconditions of `from_rows`, of the limits of `into`.
        [[nodiscard]] static Model from_rows(const CompressedRows& rows, std::span<const Bounds> row_bounds,
                                             std::span<const VariableSpec> variables, ObjectiveSense sense,
                                             double offset, Model&& into);

        /// A model made from arrays, as `from_rows`, of the columns of `columns`, one per variable of `variables`,
        /// and the rows within `row_bounds`. One `passModel` of the columns as they are, which HiGHS checks once more
        /// and keeps column-wise.
        ///
        /// @param columns The columns, each over the constraints numbered as `row_bounds` lists them.
        /// @param variables The bounds, kind and objective coefficient of each variable.
        /// @param row_bounds The bounds of each row.
        /// @param sense Whether the objective is minimised or maximised.
        /// @param offset The constant of the objective.
        /// @return The model.
        /// @pre `variables` holds one element per column.
        /// @pre The count of rows, of variables and of entries is below `2^31 - 1` each.
        /// @pre Every constraint of the columns is below the count of `row_bounds`.
        /// @pre Every value is below the large matrix value of a new model, `1e15`, in size.
        /// @pre The lower bound of each row is below the infinite bound of a new model, `1e20`.
        /// @pre The upper bound of each row is above the negative of that infinite bound.
        /// @pre The lower bound of each variable is below that infinite bound.
        /// @pre The upper bound of each variable is above the negative of that infinite bound.
        /// @pre The objective coefficient of each variable is finite.
        /// @pre `offset` is finite.
        [[nodiscard]] static Model from_columns(const CompressedColumns& columns,
                                                std::span<const VariableSpec> variables,
                                                std::span<const Bounds> row_bounds, ObjectiveSense sense,
                                                double offset = 0.0);

        /// A model made from arrays, as `from_columns`, into `into`, a model the caller set up and that has given no
        /// id, as the form of `from_rows` into a model keeps its settings and its handlers.
        ///
        /// @param columns The columns, each over the constraints numbered as `row_bounds` lists them.
        /// @param variables The bounds, kind and objective coefficient of each variable.
        /// @param row_bounds The bounds of each row.
        /// @param sense Whether the objective is minimised or maximised.
        /// @param offset The constant of the objective.
        /// @param into The model made into, which has given no id.
        /// @return The model, `into`.
        /// @pre `into` was not moved from.
        /// @pre `into` has given no variable and no constraint.
        /// @pre The preconditions of `from_columns`, of the limits of `into`.
        [[nodiscard]] static Model from_columns(const CompressedColumns& columns,
                                                std::span<const VariableSpec> variables,
                                                std::span<const Bounds> row_bounds, ObjectiveSense sense, double offset,
                                                Model&& into);

        /// The model of the file at `path`, read by HiGHS's reader of its format, `mps` or `lp` by the extension of
        /// its name in any case, into a new model: `read(path, Model())`. HiGHS logs the reading as a new model's
        /// settings say, to the console; `read(path, into)` reads into a model whose log is set up.
        ///
        /// @param path The path of the file.
        /// @return The model; a `ReadError` as `read(path, into)` gives it.
        [[nodiscard]] static std::expected<Model, ReadError> read(const std::filesystem::path& path);

        /// The model of the file at `path`, read by HiGHS's reader of its format into `into`, whose settings and
        /// handlers are kept: the log of the reading goes where `into`'s settings and log handler say, so that it can
        /// be switched off or caught. One `readModel`, `O(file)`, and one `passModel` of what it read, which HiGHS
        /// checks; and one pass over the costs and the kinds.
        ///
        /// Its variables and constraints have the ids `0` to `n - 1` and `0` to `m - 1` in the order HiGHS's reader
        /// gives them. An MPS file gives them in the order it declares them, but its reader skips every row of the
        /// objective's kind after the first, a row with no bound, so the ids of the constraints are not the file's
        /// row indices where it holds one. An LP file gives its constraints in the order written and its variables in
        /// the order its text first names them, its objective first: the format holds no order of variables. Every
        /// element has the name the file gives it; the model has the name of the file, its extension and directory
        /// left out, as HiGHS names it.
        ///
        /// It is a refusal in every build: a file is data from outside. What HiGHS's readers take silently is the
        /// model: the MPS reader reads a value that is no number as 0, and the LP reader leaves out a constant on the
        /// left of a constraint with a warning in its log.
        ///
        /// @param path The path of the file.
        /// @param into The model read into, which has given no id.
        /// @return The model read, `into`; a `ReadError` that says which case refused it, with the path: no file
        ///     stands at the path; the file cannot be opened; its name names no format HiGHS reads, a compressed file
        ///     among them; HiGHS did not take it, malformed, holding what its readers do not read, or holding a bound
        ///     or a coefficient beyond the limits of a model; or it holds a quadratic objective, a semi-continuous or
        ///     semi-integer variable or an infinite cost, which the library does not hold.
        /// @pre `into` was not moved from.
        /// @pre `into` has given no variable and no constraint.
        [[nodiscard]] static std::expected<Model, ReadError> read(const std::filesystem::path& path, Model&& into);

        /// Writes the model to the file at `path`, in the format the extension of its name says, `mps` or `lp` in any
        /// case, replacing what stood there, where the file reads back as this model: the same variables and the same
        /// constraints, each with its name, its bounds, its kind, its cost and its entries. Where it would not, the
        /// write is refused with the element and the reason, and nothing is written.
        ///
        /// It leaves the model as it was. HiGHS's writer names every element that has no name and turns the matrix of
        /// the model it writes from, so the model is copied and the copy written: `O(model)` in time and room, beside
        /// the checks, `O(model)`, the writing, and the LP writer's own row-wise copy of the matrix, `O(nonzeros)`.
        /// The names HiGHS makes up, `c0` and `r0` where a kind has no name at all and `c_ekk0` and `r_ekk0` where
        /// some have, stand in the file alone. HiGHS logs as the model's settings say.
        ///
        /// What neither format holds at all is no refusal: the LP format holds no order of variables, so a model read
        /// back has them in the order the file first names them, the objective first; a number is written in decimal
        /// and may come back one rounding away, as the lower bound of a constraint with two bounds does in MPS, which
        /// writes the upper bound and the difference; and the name of the model is the file's.
        ///
        /// @param path The path of the file.
        /// @return Nothing where the file is written; a `WriteError` that says which case refused it, with the path and
        ///     the element: the name of the file names no format HiGHS writes; a name would not be read back, a space
        ///     in MPS or, in LP, a character the format does not take, more than 255 characters, a leading digit or `.`
        ///     and digit, and for a variable `inf`, `infinity` or a section keyword, in MPS a variable named `NAME`,
        ///     `OBJSENSE`, `QSECTION`, `QCMATRIX` or `CSECTION`, a constraint named `'MARKER'` or as the objective; a
        ///     name held twice, or held by one and given by HiGHS to an element that has none; a constraint with no
        ///     bound; in LP a constraint with two different finite bounds, and a continuous variable of no cost, no
        ///     entry and the default bounds; in MPS an integer variable of no cost, no entry and bounds equal or both
        ///     infinite; or HiGHS could not open the file.
        /// @pre This model was not moved from.
        [[nodiscard]] std::expected<void, WriteError> write(const std::filesystem::path& path) const;

        /// Sets `setting` to `value`, for every run of this model until it is changed. One `setOptionValue` of
        /// HiGHS, which a model's settings live in; it cannot be refused. A setting is of the model: each model has
        /// its own values. A braced list is a value of the setting's type where that type is a class:
        /// `set(IisSettings::kStrategy, {IisStrategy::kFromLp})`. For a number, an enum or a switch it does not
        /// compile, so that `{1}` sets no switch and `{}` no value.
        ///
        /// A value that breaks a precondition is undefined in a release build: HiGHS refuses it and the setting stays
        /// as it was, or keeps it, and what a run then does is whatever HiGHS makes of a value its own code excludes.
        ///
        /// @tparam T The type of the setting's value.
        /// @tparam Codec The codec the setting's value travels by.
        /// @tparam V The type of the value given: a `T`, or what converts to one where `T` is a class; a braced list is
        ///     taken as a `SettingListValue<T>`.
        /// @param setting The setting, a constant of a family such as `RunSettings`.
        /// @param value Its new value.
        /// @pre This model was not moved from.
        /// @pre The value of a number or a limit is not NaN.
        /// @pre The value of an enum is an enumerator of it, and the value of a set of flags has no bit but those of
        ///     its enumerators.
        /// @pre The value lies within the range the setting's doc gives: HiGHS's record's, or the narrower one its
        ///     codec states where HiGHS's own code excludes values the record admits.
        template<typename T, typename Codec, typename V = SettingListValue<T>>
            requires(SettingValue<T> && SettingCodecOf<Codec, T> && SettingArgument<V, T>)
        void set(const Setting<T, Codec>& setting, V&& value);

        /// The value of `setting`, read from HiGHS's live options: the library keeps no copy of any setting.
        ///
        /// @tparam T The type of the setting's value.
        /// @tparam Codec The codec the setting's value travels by.
        /// @param setting The setting, a constant of a family such as `RunSettings`.
        /// @return Its value.
        /// @pre This model was not moved from.
        template<typename T, typename Codec>
            requires(SettingValue<T> && SettingCodecOf<Codec, T>)
        [[nodiscard]] T get(const Setting<T, Codec>& setting) const;

        /// Gives every setting HiGHS's default: HiGHS's `resetOptions`, `O(options)`. A log file the model had is
        /// closed first, which HiGHS's reset alone would leave open.
        ///
        /// @pre This model was not moved from.
        void reset_settings();

        /// Solves the model under its settings alone: one `run` of HiGHS, and nothing registered with it but the
        /// handlers the model has.
        ///
        /// The run starts from whatever HiGHS holds: the basis and the point of the last run, so that a solve after
        /// an edit is warm with no call of the caller's. So a model solved again unchanged starts at its optimum,
        /// takes no step and asks no condition: no limit, no token and no polled function stops such a run, which ends
        /// at once. A run that should not start there is asked with `RunSettings::kUseWarmStart` off. The model's time
        /// limit and the run time reported are of this run alone: the library zeroes HiGHS's run clock before each
        /// run, which HiGHS itself does not.
        ///
        /// The run uses the calling thread and the workers of its scheduler of HiGHS. HiGHS keeps one scheduler per
        /// thread, of a size that then stays. Where the model sets a count, `RunSettings::kThreads`, and the library
        /// last made the thread's scheduler of another count, or none, it ends the one the thread has, joining its
        /// workers, and makes one of the model's count before the run. Where the model sets none, the library asks
        /// for nothing: the run takes the scheduler the thread has, or one HiGHS makes of its own choice. The library
        /// keeps a word per thread of what it last made, a hint: where a program drives HiGHS's scheduler itself on
        /// the thread and the run is refused for the scheduler's size, which HiGHS logs as an error, the library makes
        /// the scheduler fit and runs once more; a second refusal is the run's error. When a thread on which a model
        /// was solved ends, its scheduler is ended and its workers joined, but where the thread ends inside a run, as
        /// by `std::exit` from a handler: then HiGHS detaches them. A forked child of a thread that solved has the
        /// thread's storage and none of its workers: it does not solve, and leaves by `_exit` or `exec`.
        ///
        /// An outcome is never an error: infeasible, unbounded and stopped are answers. A model with no variable is
        /// answered by the library, as HiGHS does not solve it: optimal, at the objective's constant and with every
        /// activity 0, where every row admits 0, its bounds widened by the model's primal feasibility tolerance as
        /// HiGHS judges bounds, and infeasible otherwise. That is the one outcome the library
        /// computes rather than reads.
        ///
        /// The outcome's solutions view the model's state as the run left it: they hold until the model is next
        /// edited, an element removed among the edits; solved; given a start or rid of one (`set_start`,
        /// `discard_start`); asked for a subsystem that HiGHS solves to find (`compute_iis`); moved or ended. A
        /// `Solution`'s `to_assignment` keeps the point past that.
        ///
        /// @return The outcome and what the run did; `SolveError` where HiGHS answered the run with an error.
        /// @pre This model was not moved from.
        /// @pre The calling thread is not inside a solve.
        /// @pre The calling thread is not running a handler of a solve: a handler calls no model.
        [[nodiscard]] std::expected<SolveResult, SolveError> solve() HYLIX_LIFETIME_BOUND;

        /// Solves the model until it ends, or another thread asks `stop` to stop: then the outcome is `Stopped` with
        /// `StopReason::kStopToken`. A token already stopped ends the solve before HiGHS runs. HiGHS's first-order
        /// methods, `Method::kFirstOrder` and `Method::kFirstOrderHiPdlp`, never ask whether to go on, so a token ends
        /// neither once it runs; a time limit does.
        ///
        /// @param stop The token; one that can never be stopped makes this `solve()`.
        /// @return The outcome and what the run did; `SolveError` where HiGHS answered the run with an error.
        /// @pre The preconditions of `solve()`.
        [[nodiscard]] std::expected<SolveResult, SolveError> solve(std::stop_token stop) HYLIX_LIFETIME_BOUND;

        /// Solves the model until it ends, or `poll` answers `Poll::kStop` when HiGHS asks whether to go on: then the
        /// outcome is `Stopped` with `StopReason::kPollFunction`. The function is borrowed for the call and not kept.
        /// It runs on a thread of the run, inside the solver's loop, so it must be cheap; HiGHS's first-order methods
        /// never ask.
        ///
        /// @tparam F The type of the function.
        /// @param poll The function, told the run's `Progress` at each question.
        /// @return The outcome and what the run did; `SolveError` where HiGHS answered the run with an error.
        /// @pre The preconditions of `solve()`.
        template<typename F>
            requires(PollFunction<F>)
        [[nodiscard]] std::expected<SolveResult, SolveError> solve(F&& poll) HYLIX_LIFETIME_BOUND;

        /// Solves the model until it ends, or one of `conditions` holds: then the outcome is `Stopped` with the
        /// reason of the first that held. The conditions are asked each time HiGHS asks whether to go on, in the order
        /// of their members, cheapest first; a token already stopped or a deadline already passed ends the solve
        /// before HiGHS runs, with no incumbent and no statistics. With no condition that can hold, nothing is
        /// registered with HiGHS and the solve costs exactly a run. Where one can, the run's callback is registered
        /// for it, and the first such run after the count of variables changed costs `O(variables)` more: HiGHS
        /// sizes the buffer of its callback's answer to the columns. HiGHS's first-order methods never ask whether to
        /// go on, so no condition ends them once they run.
        ///
        /// @param conditions The conditions.
        /// @return The outcome and what the run did; `SolveError` where HiGHS answered the run with an error.
        /// @pre The preconditions of `solve()`.
        [[nodiscard]] std::expected<SolveResult, SolveError>
        solve(const StopConditions& conditions) HYLIX_LIFETIME_BOUND;

        /// An assignment of `value` to every variable the model has given, the removed ones among them: a point the
        /// caller fills and hands to `set_start`, or evaluates expressions at. `O(ids given)`; it allocates the
        /// assignment, which is the caller's own: no later edit, removal or solve changes it.
        ///
        /// @param value The value of every variable.
        /// @return The assignment, of a value for each id given so far.
        /// @pre This model was not moved from.
        /// @pre `value` is not NaN.
        [[nodiscard]] Assignment make_assignment(double value) const;

        /// Makes `start` the point the next solve starts from: one `setSolution` of a value per column, read from
        /// the assignment by the id of the variable at each column, `O(variables)` here; none where the model has no
        /// variable, which HiGHS would refuse. Where the model has constraints, HiGHS turns its matrix column-wise
        /// first where it is not, `O(nonzeros)`, and computes the activity of every row, `O(nonzeros)`. A value of a
        /// variable removed since the assignment was made is not read.
        ///
        /// An assignment is a point by id and knows no model: `set_start` takes any that holds a value for each of
        /// the model's live ids, one made by another model included, and reads the value at each such id.
        ///
        /// For a mixed-integer model it is a start of the tree search. HiGHS tests it before the search: a point
        /// that meets every row and bound, and gives each integer variable an integer, is the search's incumbent
        /// before it explores a node. Any other is completed: HiGHS fixes each integer variable whose value is an
        /// integer within its bounds and searches the rest, a tree search of its own bounded by
        /// `MipSettings::kStartNodeLimit`, or a solve of a continuous model where every integer variable is fixed;
        /// where that finds no point, or nothing is left to search, the start is dropped and the search starts
        /// without it. For a continuous model HiGHS forms a basis from the point: each variable and row at a bound
        /// nonbasic there, the rest basic, repaired where that is no basis; at an optimum the run takes no
        /// iteration.
        ///
        /// It replaces any start, and drops the basis HiGHS holds. A start lasts until the model's data is next
        /// edited: an add, a removal, a change of a bound, a cost or a coefficient, or a scaling drops it; a change of
        /// a kind, a name or a setting keeps it. A solve takes it, and leaves the point it ends at as the start of
        /// the next. Under `RunSettings::kUseWarmStart` off, a solve drops it before it runs. It ends every `Solution`
        /// and `DualSolution` of an earlier solve, whose point HiGHS replaces, and every row-wise view of the matrix:
        /// HiGHS turns its matrix column-wise to compute the rows' activities, `O(nonzeros)`.
        ///
        /// @param start The point.
        /// @pre This model was not moved from.
        /// @pre `start` holds a value for every live variable: it was made after the last variable was added.
        /// @pre The value of every live variable is finite: HiGHS takes an infinite one as no value.
        void set_start(const Assignment& start);

        /// Makes `start` the point the next solve starts from, every variable it does not name undetermined: one
        /// sparse `setSolution`, each variable once, `O(start)` here and `O(variables)` in HiGHS, which sizes a full
        /// point; where the model has constraints, HiGHS also turns its matrix column-wise where it is not,
        /// `O(nonzeros)`, and computes the activity of every row, `O(nonzeros)`. An empty one changes nothing and
        /// calls nothing.
        ///
        /// HiGHS completes the point before the solve, as for `set_start` of a full point: for a mixed-integer model
        /// it fixes each integer variable given an integer within its bounds and searches the rest, bounded by
        /// `MipSettings::kStartNodeLimit`, and drops the start where that finds no point; for a continuous model it
        /// forms a basis from the values given. The cost of completing is that of the search, and HiGHS warns in its
        /// log where the start fixes fewer than a tenth of the integer variables. What ends the start, and what it
        /// ends, is as for a full point.
        ///
        /// @param start The values of some variables.
        /// @pre This model was not moved from.
        /// @pre Every variable of `start` is one of this model's.
        /// @pre Every value of `start` is finite.
        void set_start(const PartialAssignment& start);

        /// Drops the start and the basis HiGHS holds, and the point of the last solve: HiGHS's `clearSolver`,
        /// `O(variables + constraints)`. The next solve is cold. It ends every `Solution` and `DualSolution` of an
        /// earlier solve.
        ///
        /// @pre This model was not moved from.
        void discard_start();

        /// The basis HiGHS holds: a status per live variable and constraint, as the last simplex solve left it or
        /// as `set_basis` set it. `O(variables + constraints)`: it copies the ids of the live elements and their
        /// statuses, and allocates the basis, which is the caller's own.
        ///
        /// @return The basis; absent where HiGHS holds none that is valid: before a solve, after a solve that found
        ///     no basis (a tree search, the barrier method without crossover, a model with no variable), after a
        ///     removal of a basic variable or of a constraint whose row is nonbasic, after `set_start` or
        ///     `discard_start`, and after `compute_iis` solved the elastic form of the model.
        /// @pre This model was not moved from.
        [[nodiscard]] std::optional<Basis> current_basis() const;

        /// Makes `basis` the basis the next simplex solve of a continuous model starts from, where its variables and
        /// constraints are the model's, standing where they stood when it was taken. One comparison of its ids with
        /// the model's, `O(variables + constraints)`, then one `setBasis` of an alien basis, which HiGHS factors,
        /// `O(nonzeros)` and more: a basis with too few, too many or dependent basic elements is repaired, the basic
        /// ones that do not fit made nonbasic and the logicals of rows made basic, and is never refused for it. A
        /// nonbasic status that names no bound, or one the element does not have, is settled when the run starts.
        ///
        /// It is a refusal and not a precondition because a basis is a whole table of data kept from outside the
        /// model's present state, from an earlier solve or, later, a file; checking it costs the one comparison.
        ///
        /// It keeps a start set before. Under `RunSettings::kUseWarmStart` off, a solve drops it before it runs. It
        /// ends every row-wise view of the matrix, as HiGHS turns its matrix column-wise to factor the basis.
        ///
        /// @param basis The basis, taken by `current_basis` of this model or of one that gave the same ids.
        /// @return Nothing where the basis is taken; a `BasisBreach` where a variable or a constraint has been added
        ///     or removed since it was taken, or it was taken of a model of other ids, with the counts and the first id
        ///     that differs.
        /// @pre This model was not moved from.
        [[nodiscard]] std::expected<void, BasisBreach> set_basis(const Basis& basis);

        /// What the model, as it stands, makes of `point`: whether it lies within every bound and every row, and
        /// whether every integer variable is integral. HiGHS's own judgement, `assessLpPrimalSolution`, the one it
        /// makes of a full start it is handed, so a point found feasible here is the incumbent of a tree search
        /// before a node, and one found otherwise is completed or dropped as `set_start` says. It judges a continuous
        /// model by `ToleranceSettings::kPrimalFeasibility`, and a mixed-integer one by
        /// `ToleranceSettings::kIntegrality` for its bounds and rows as for its integrality; under
        /// `RunSettings::kSolveRelaxation` it judges a mixed-integer model as a run with that setting solves it, as
        /// continuous: its kinds are not asked and the primal tolerance is used. HiGHS computes the largest breach of
        /// each kind but gives none of them back; where its log is on it writes them there.
        ///
        /// It changes nothing of the model, of the start HiGHS holds or of a `Solution`: it hands HiGHS's free
        /// assessment a point built of the assignment, one value per column read at the id of the variable there, and
        /// the rows' values at that point, summed by HiGHS's own sum. That sum reads the matrix column-wise, so HiGHS
        /// turns it first where it is not, `O(nonzeros)`, which ends every row-wise view of the matrix. `O(variables +
        /// nonzeros)` besides; it allocates the point. A value of a variable removed since the assignment was made is
        /// not read.
        ///
        /// @param point The point, a value per variable by id.
        /// @return Feasible; infeasible, every integer variable integral but a bound or a row broken; or fractional,
        ///     an integer variable not integral, whatever else holds.
        /// @pre This model was not moved from.
        /// @pre `point` holds a value for every live variable: it was made after the last variable was added.
        /// @pre The value of every live variable is finite.
        [[nodiscard]] PointAssessment assess(const Assignment& point);

        /// The proof that the model is infeasible that the last solve left: a multiplier per constraint, by id, that
        /// HiGHS's `getDualRay` gives, copied. What its signs mean is the doc of `DualRay`. Asking never solves.
        ///
        /// HiGHS records a ray only where a run of the simplex method found the model infeasible, and gives it here
        /// where it still holds the factor of that run: a copy, or one solve with the factor, `O(nonzeros of the
        /// factor)`. Presolve, which finds most infeasible models before the simplex method runs, leaves none; to have
        /// one, solve with `RunSettings::kPresolve` off and `RunSettings::kMethod` the simplex method. A
        /// mixed-integer model leaves none, as its tree search keeps its relaxations to itself, unless
        /// `RunSettings::kSolveRelaxation` makes the run a solve of its relaxation. It ends nothing and changes nothing
        /// of the model, its settings, its outcome or a `Solution`.
        ///
        /// @return The ray; absent where no run recorded one: before a solve, after one that did not find the model
        ///     infeasible by the simplex method, after an edit, a removal or anything else that drops HiGHS's factor,
        ///     and for a model with no constraint.
        /// @pre This model was not moved from.
        [[nodiscard]] std::optional<DualRay> dual_ray();

        /// The direction along which the model's objective has no bound that the last solve left: a value per
        /// variable, by id, that HiGHS's `getPrimalRay` gives, copied. What it means is the doc of `PrimalRay`. Asking
        /// never solves.
        ///
        /// HiGHS records a ray only where a run of the simplex method found the model unbounded, and gives it here
        /// where it still holds the factor of that run: a copy, or one solve with the factor, `O(nonzeros of the
        /// factor)`, for which HiGHS turns its matrix column-wise where it is not, `O(nonzeros)`, which ends every
        /// row-wise view. Presolve, which finds a model unbounded, or infeasible or unbounded, without a basis,
        /// leaves none; to have one, solve with `RunSettings::kPresolve` off and `RunSettings::kMethod` the simplex
        /// method. It changes nothing of the model, its settings, its outcome or a `Solution`.
        ///
        /// @return The ray; absent where no run recorded one: before a solve, after one that did not find the model
        ///     unbounded by the simplex method, after an edit, a removal or anything else that drops HiGHS's factor,
        ///     and for a model with no constraint, which HiGHS gives no ray even where it is unbounded.
        /// @pre This model was not moved from.
        [[nodiscard]] std::optional<PrimalRay> primal_ray();

        /// How far each cost and each bound moves before the optimal basis of the last solve changes: HiGHS's
        /// `getRanging`, copied by id, with no sentinel of HiGHS's: an end HiGHS marks by an infinity is absent, and
        /// an element it marks by -1 is absent. What an end means is the doc of `RangingInterval`.
        ///
        /// It exists where the last solve ended optimal at a basis HiGHS still holds factored: a continuous model,
        /// or the relaxation `RunSettings::kSolveRelaxation` asks for, solved by the simplex method alone. After a run
        /// of the barrier or a first-order method it is absent, though a crossover leaves a basis: HiGHS would compute
        /// it from the factor and the values the simplex method left at an earlier run. HiGHS computes it from that
        /// basis, one forward solve of the factor per nonbasic variable and constraint, `O((variables + constraints) *
        /// nonzeros)` at worst, and the copy allocates it. It reads the matrix column-wise and does not turn it, so the
        /// library turns it first, `O(nonzeros)` where it is not, which ends every row-wise view of the matrix. It ends
        /// no `Solution`.
        ///
        /// @return The ranging; absent before a solve, after one that did not end optimal at a basis, after a tree
        ///     search, after a run of the barrier or a first-order method, after an edit, a removal, `set_start`,
        ///     `discard_start`, and after `set_basis`, which keeps HiGHS's optimal outcome but drops the factor.
        /// @pre This model was not moved from.
        [[nodiscard]] std::optional<Ranging> ranging();

        /// An infeasible subsystem of the model, as HiGHS's `getIis` finds it under `IisSettings::kStrategy` and
        /// `IisSettings::kTimeLimit`, copied by id: irreducible where HiGHS proved it so, and otherwise not reduced
        /// or stopped in its reduction by the time limit, as `Iis::reduction` says; absent where the model is found
        /// feasible, which is an answer and not a failure of the call; an `IisError` where neither is found.
        ///
        /// Under the empty strategy, the default, HiGHS makes the light test alone, which solves nothing but its check
        /// of what it finds: a variable whose bounds cross, a constraint whose bounds cross or that has no variable
        /// and excludes 0, or a constraint the bounds of its variables cannot meet. Past it, where the last solve did
        /// not end infeasible, optimal or unbounded, HiGHS solves the model to find out; then it solves an elastic
        /// form of the model to find a subsystem of constraints (`IisStrategy::kFromLp`), and reduces it, or every
        /// constraint, by a solve per bound (`IisStrategy::kIrreducible`), each solve within the time limit of the
        /// search. HiGHS then checks what it found by solving it, with no time limit, and once more per bound of it
        /// where it claims it irreducible. A model with an integer variable is searched on its continuous relaxation
        /// past the elastic form.
        ///
        /// Where the strategy asks for the reduction, it is refused before HiGHS is called for a model with an integer
        /// variable, `IisError::kReductionOfMixedInteger`, and for a model that holds a constraint with neither
        /// bound, `IisError::kFreeConstraint`: HiGHS's own code stops at an assertion in each, as those docs say. The
        /// second is read from the constraints' bounds, `O(constraints)`. A continuous model with no constraint and
        /// no crossing bounds, and a model with no variable whose rows admit 0, are answered as feasible under every
        /// strategy, as HiGHS's own code takes them.
        ///
        /// What it ends: the matrix is turned column-wise first, `O(nonzeros)` where it is not, which ends every
        /// row-wise view: HiGHS reads it so where it checks what it found. Past the light test a solve ends every
        /// `Solution` and `DualSolution` of an earlier solve; the elastic form adds columns to the model and removes
        /// them, which drops the basis and a start HiGHS held and leaves it the elastic form's point, the model's
        /// data and names as they were. A subsystem found marks HiGHS's outcome infeasible, so that `ranging` is
        /// absent until the next solve.
        ///
        /// @return The subsystem; absent where the model is found feasible: its last solve ended optimal or unbounded,
        ///     the search solved it so, or HiGHS's own code takes it so. `IisError` where the search found none and did
        ///     not find the model feasible, or was refused, with the reason.
        /// @pre This model was not moved from.
        /// @pre The calling thread is not inside a solve.
        /// @pre The calling thread is not running a handler of a solve: a handler calls no model.
        [[nodiscard]] std::expected<std::optional<Iis>, IisError> compute_iis();

        /// Hands each line HiGHS logs, while its log is on (`LogSettings::kOutput`), to `handler`, which the model
        /// keeps until it is replaced or cleared; where it goes besides, the console or a file, the settings say.
        ///
        /// The handler runs on the thread HiGHS logs from, during a solve or any other call that logs, one call at a
        /// time. It is handed a `LogLine` and never the model: it must call no model. No handler sees HiGHS's header
        /// line: HiGHS logs it once in a process, at the first call of any solver whose log is on, and the call that
        /// sets a handler logs it before the handler is in place.
        ///
        /// @param handler The handler; an empty one is none.
        /// @pre This model was not moved from.
        /// @pre The calling thread is not running a handler of a solve.
        void on_log(LogHandler handler);

        /// Hands each point the tree search of a mixed-integer solve finds that is better than any before it to
        /// `handler`, which the model keeps until it is replaced or cleared: HiGHS's improving solution, a point of
        /// the model as it was given, presolve or not, and under the user scaling of `RunSettings::kBoundScaleExponent`
        /// and `kObjectiveScaleExponent` too, which the library undoes in a copy of the point, `O(variables)` per call,
        /// where either is set. The last one a run hands on is the point it ends at. A continuous model hands on none.
        ///
        /// The handler runs on the thread that called `solve`, inside the tree search, one call at a time; HiGHS
        /// copies the point for it, `O(variables)` per call. It is handed an `Incumbent`, a view valid for the call,
        /// and never the model: it must call no model. To stop the run it asks a `std::stop_source` whose token the
        /// solve was given: HiGHS lets no other callback than its interrupts ask to stop.
        ///
        /// @param handler The handler; an empty one is none.
        /// @pre This model was not moved from.
        /// @pre The calling thread is not running a handler of a solve.
        void on_incumbent(IncumbentHandler handler);

        /// Drops the model's handlers, the log's and the incumbents', so that HiGHS calls back nothing of the model's.
        ///
        /// @pre This model was not moved from.
        /// @pre The calling thread is not running a handler of a solve.
        void clear_handlers();

    private:
        // The test library reads the `Highs` instance directly, to read a model a second way that shares no code
        // with the reads above.
        friend class testing::HighsModelReader;

        /// The ids of one index space a model has given, and how many more it may give. Plain data, for the check of
        /// a count and its message.
        struct IdRoom
        {
            /// The ids given, and those of an open batch that will be.
            std::size_t given;
            /// How many more it may give: the given count stays below `2^31 - 1`.
            std::size_t free;

            /// The largest count of ids the model may reach.
            ///
            /// @return `given + free`.
            [[nodiscard]] std::size_t last() const
            {
                return given + free;
            }
        };

        /// The backend; the one way a member reaches it, and so where every member's first two preconditions are
        /// checked.
        ///
        /// @return The backend.
        /// @pre This model was not moved from.
        /// @pre It is not called from a handler of this model.
        [[nodiscard]] Backend& backend();

        /// The backend, to read; the one way a `const` member reaches it.
        ///
        /// @return The backend.
        /// @pre This model was not moved from.
        /// @pre It is not called from a handler of this model.
        [[nodiscard]] const Backend& backend() const;

        /// How many more variables the model may add.
        ///
        /// @return The variables given and the room left.
        /// @pre This model was not moved from.
        [[nodiscard]] IdRoom variable_room() const;

        /// How many more constraints the model may add, the rows of every open batch counted as given.
        ///
        /// @return The constraints given and gathered, and the room left.
        /// @pre This model was not moved from.
        [[nodiscard]] IdRoom constraint_room() const;

        /// How many more nonzeros the model may hold, those of every open batch counted as held.
        ///
        /// @return The nonzeros held and gathered, and the room left.
        /// @pre This model was not moved from.
        [[nodiscard]] IdRoom nonzero_room() const;

        /// Which logic of several literals a plural add makes: an and or an or.
        enum class Logic
        {
            /// The result is 1 exactly where every literal is: `add_and`.
            kAnd,
            /// The result is 1 exactly where some literal is: `add_or`.
            kOr,
        };

        /// A literal of a range, by the id of its variable and its place, for the message of a failed check. Plain
        /// data.
        struct PlacedLiteral
        {
            /// The id of the variable of the literal.
            VariableId variable;
            /// The place of the literal in its range, from 0.
            std::size_t place;
        };

        /// Why `variable` is not one of the model's live variables, as the end of the message of a failed check:
        /// `which was removed`, or `which was never given; 4 have been`.
        ///
        /// @param variable The id.
        /// @return The text.
        /// @pre This model was not moved from.
        // Cold: it is called only to build the message of a failed check.
        [[nodiscard]] HYLIX_COLD std::string why_not_live(VariableId variable) const;

        /// The model's live large matrix value, `ModelLimitSettings::kLargeMatrixValue`, for a check.
        ///
        /// @return The limit.
        /// @pre This model was not moved from.
        [[nodiscard]] double large_matrix_value() const;

        /// The model's live infinite bound, `ModelLimitSettings::kInfiniteBound`, for a check.
        ///
        /// @return The limit.
        /// @pre This model was not moved from.
        [[nodiscard]] double infinite_bound() const;

        /// The first term of `terms`, in their order, whose variable is not one of the model's live variables.
        ///
        /// @param terms The terms.
        /// @return Its variable; absent where every one is live.
        [[nodiscard]] std::optional<VariableId> first_dead_variable_of(std::span<const BufferedTerm> terms) const;

        /// The first literal of `literals`, in their order, whose variable is not one of the model's live variables.
        ///
        /// @tparam R The type of the range of literals.
        /// @param literals The literals.
        /// @return The literal, with its place; absent where every one is live.
        template<typename R>
            requires(LiteralRange<R&>)
        [[nodiscard]] std::optional<PlacedLiteral> first_dead_literal(R& literals) const;

        /// The first variable of `expression`, in the order it appends its terms, that is not one of the model's live
        /// variables.
        ///
        /// @tparam E The type of the expression.
        /// @param expression The expression.
        /// @return Its id; absent where every one is live.
        template<typename E>
            requires(LinearExpression<E>)
        [[nodiscard]] std::optional<VariableId> first_dead_variable_of(const E& expression) const;

        /// The least and the greatest value of an expression within the bounds of its variables, and for each end
        /// that is infinite the first variable, in the order of its terms, whose bound makes it so. Plain data.
        struct ActivityExtremes
        {
            /// The least value, its constant included; `-inf` where a variable leaves it without bound.
            double least;
            /// The greatest value, its constant included; `inf` where a variable leaves it without bound.
            double greatest;
            /// The first variable that leaves the least value without bound; absent where it is finite.
            std::optional<VariableId> unbounded_below_by;
            /// The first variable that leaves the greatest value without bound; absent where it is finite.
            std::optional<VariableId> unbounded_above_by;
        };

        /// What was appended into the row buffer for a read of the least and the greatest value, by whom: what a
        /// failed check of it names.
        enum class Appended
        {
            /// The expression of `activity_bounds`.
            kExpressionOfActivity,
            /// The expression of the constraint of `add_indicator`.
            kConstraintOfIndicator,
        };

        /// The least and the greatest value of the expression `row` holds, within the bounds HiGHS holds for its
        /// variables: its terms merged through the model's accumulator, in the order first named, each at the bound
        /// its coefficient leads to, the constant added last. `O(terms)`; no allocation once the accumulator has grown.
        ///
        /// @param row The expression as appended.
        /// @return The two ends, and the variable that leaves each without bound.
        /// @pre This model was not moved from.
        /// @pre Every variable of the row is one of this model's.
        [[nodiscard]] ActivityExtremes activity_of(const RowBuffer& row) const;

        /// The first term of the expression `row` holds, merged, whose coefficient is not below `limit` in size, or
        /// is NaN: an infinite limit finds a coefficient that is not finite. `O(terms)`; no allocation once the
        /// accumulator has grown.
        ///
        /// @param row The expression as appended.
        /// @param limit The limit.
        /// @return The merged term; absent where every coefficient is below the limit.
        /// @pre This model was not moved from.
        /// @pre Every variable of the row is one of this model's.
        [[nodiscard]] std::optional<BufferedTerm> first_merged_at_least(const RowBuffer& row, double limit) const;

        /// Checks what the row buffer holds as `appended` says: every variable live, the constant finite, every merged
        /// coefficient finite, each with the name of the function the user called.
        ///
        /// @param appended Who appended it.
        /// @pre The preconditions of that function on its expression.
        void check_appended([[maybe_unused]] Appended appended) const;

        /// Checks that no product or partial sum of `extremes` overflowed: an end is finite, or infinite by the bound
        /// of a variable; with the name of the function the user called, as `appended` says.
        ///
        /// @param extremes The ends.
        /// @param appended Who appended the expression.
        /// @pre No product or partial sum of either end overflowed.
        static void check_extremes([[maybe_unused]] const ActivityExtremes& extremes,
                                   [[maybe_unused]] Appended appended);

        /// A row an indicator needs: the end of the expression's values it is written at, that end, the coefficient
        /// of the literal, and the variable that leaves the end infinite, where one does. Plain data.
        struct IndicatorRow
        {
            /// The end the row is written at: the greatest value for an upper bound, the least for a lower.
            ActivityEnd end;
            /// The value of the expression at that end, its constant included; the bound of the row.
            double extreme;
            /// The coefficient of the literal: the end less the bound of the constraint.
            double big_m;
            /// The first variable that leaves the end infinite; absent where it is finite.
            std::optional<VariableId> unbounded_by;
        };

        /// The rows an indicator needs, upper first: none, one or two. Plain data.
        struct IndicatorRows
        {
            /// The row at the greatest value, for a finite upper bound the greatest value passes.
            std::optional<IndicatorRow> upper;
            /// The row at the least value, for a finite lower bound the least value falls short of.
            std::optional<IndicatorRow> lower;

            /// The number of rows.
            ///
            /// @return 0, 1 or 2.
            [[nodiscard]] std::size_t count() const
            {
                return (upper.has_value() ? std::size_t{1} : std::size_t{0}) +
                    (lower.has_value() ? std::size_t{1} : std::size_t{0});
            }
        };

        /// The rows an indicator of a constraint within `bounds`, whose expression takes values within `extremes`,
        /// needs: one per finite bound the values pass.
        ///
        /// @param bounds The bounds of the constraint.
        /// @param extremes The least and the greatest value of its expression.
        /// @return The rows.
        [[nodiscard]] static IndicatorRows indicator_rows(Bounds bounds, const ActivityExtremes& extremes);

        /// Why `row`, of the literal `indicator` and the expression the row buffer holds, cannot be written: its
        /// coefficient of the literal's variable, or its bound, at or beyond what the model takes. The row buffer is
        /// left as it was.
        ///
        /// @param indicator The literal.
        /// @param row The row, whose end is finite.
        /// @return The refusal; absent where the row can be written.
        /// @pre The preconditions of `add_indicator` on the row's other coefficients.
        [[nodiscard]] std::optional<IndicatorRefusal> refusal_of_row(Literal indicator, const IndicatorRow& row) const;

        /// Why the rows `rows` of the literal `indicator` cannot all be written: an infinite end, the upper first,
        /// and else the first row whose coefficient or bound is beyond its limit.
        ///
        /// @param indicator The literal.
        /// @param rows The rows.
        /// @return The refusal; absent where every row can be written.
        /// @pre The preconditions of `add_indicator` on the rows' other coefficients.
        [[nodiscard]] std::optional<IndicatorRefusal> refusal_of_indicator(Literal indicator,
                                                                           const IndicatorRows& rows) const;

        /// What reads the name of a variable of a model, through `Model::name`. It only reads through its pointer, so
        /// it is copyable.
        ///
        /// @invariant It points to the model it was made of, never null, which outlives it.
        class NamesOfVariables
        {
        public:
            /// The reader of the names of the variables of `model`.
            ///
            /// @param model The model.
            explicit NamesOfVariables(const Model& model HYLIX_LIFETIME_BOUND)
                : model_(std::addressof(model))
            {
            }

            /// The name of the variable of `variable`.
            ///
            /// @param variable The id.
            /// @return Its name; absent where it has none.
            /// @pre The preconditions of `Model::name`.
            [[nodiscard]] std::optional<std::string_view> operator()(const VariableId variable) const
            {
                return model_->name(Variable(variable));
            }

        private:
            /// The model.
            const Model* model_;
        };

        /// Adds the rows `rows` of the literal `indicator` and the expression the row buffer holds in one batch, upper
        /// first, the row buffer left as it was.
        ///
        /// @param indicator The literal.
        /// @param rows The rows, each of which can be written.
        /// @return The block of the rows.
        IdBlock<ConstraintId> gather_indicator(Literal indicator, const IndicatorRows& rows);

        /// Adds the rows of the logic `logic` of `result` over `literals`, as `add_and` and `add_or` say, in one batch.
        ///
        /// @tparam L The type of the result.
        /// @tparam R The type of the range of literals.
        /// @param logic Which logic.
        /// @param result The result.
        /// @param literals The literals.
        /// @return The block of the rows.
        /// @pre The preconditions of `add_and` or of `add_or`, as `logic` says.
        template<typename L, typename R>
            requires(LiteralLike<const L&> && LiteralRange<R&>)
        IdBlock<ConstraintId> add_logic(Logic logic, const L& result, R& literals);

        /// Adds the rows of the logic `logic` of `result` over the `count` literals of `literals` in one batch: a
        /// row per literal, then the row of their sum.
        ///
        /// @tparam R The type of the range of literals.
        /// @param logic Which logic.
        /// @param result The result.
        /// @param literals The literals, each of a live variable.
        /// @param count The number of the literals, with room for their rows.
        /// @return The block of the rows.
        template<typename R>
            requires(LiteralRange<R&>)
        IdBlock<ConstraintId> gather_logic(Logic logic, Literal result, R& literals, std::size_t count);

        /// Adds a variable of `spec` with the column `entries`, as `add_variable` of a column does.
        ///
        /// @param spec Its bounds, kind and objective coefficient.
        /// @param entries Its column.
        /// @param name Its name; absent or empty for none.
        /// @return The variable.
        /// @pre The preconditions of `add_variable` of a column.
        Variable add_column(const VariableSpec& spec, std::span<const Entry<ConstraintId>> entries,
                            std::optional<std::string_view> name);

        /// Makes the expression `row` holds the row of `constraint`, as `replace_row` does.
        ///
        /// @param constraint The constraint.
        /// @param row The expression as appended.
        /// @pre The preconditions of `replace_row`.
        void replace_row_terms(ConstraintId constraint, const RowBuffer& row);

        /// Adds `count` variables of `spec` as one block, as `add_variables` of an array does.
        ///
        /// @param count The number of variables.
        /// @param spec Their bounds, kind and objective coefficient.
        /// @return The block of their ids.
        /// @pre This model was not moved from.
        /// @pre The model's count of variables ever added stays below `2^31 - 1`.
        /// @pre The preconditions of `add_variables` on the spec.
        IdBlock<VariableId> add_variable_block(std::size_t count, const VariableSpec& spec);

        /// Adds one variable per spec as one block.
        ///
        /// @param specs The specs.
        /// @return The block of their ids.
        /// @pre This model was not moved from.
        /// @pre The model's count of variables ever added stays below `2^31 - 1`.
        /// @pre The preconditions of `add_variables` with a projection on each spec.
        IdBlock<VariableId> add_variable_block(std::span<const VariableSpec> specs);

        /// Adds the row of the expression `row` holds within `bounds`, as `add_constraint` does.
        ///
        /// @param row The expression as appended.
        /// @param bounds The bounds of the constraint, before its constant is moved into them.
        /// @param name Its name; absent or empty for none.
        /// @return The id of the constraint.
        /// @pre The preconditions of `add_constraint`.
        ConstraintId add_row(const RowBuffer& row, Bounds bounds, std::optional<std::string_view> name);

        /// Opens a batch of rows for a plural add, on top of any open one.
        ///
        /// @pre This model was not moved from.
        void open_batch();

        /// Merges the row of the expression `row` holds and gathers it within `bounds` into the innermost open
        /// batch.
        ///
        /// @param row The expression as appended.
        /// @param bounds The bounds of the constraint, before its constant is moved into them.
        /// @pre The preconditions of `add_constraints` on each constraint, its count included.
        void gather_row(const RowBuffer& row, Bounds bounds);

        /// Hands the innermost open batch to HiGHS in one `addRows`, and closes it.
        ///
        /// @return The block of the new constraints' ids.
        IdBlock<ConstraintId> close_batch();

        /// Makes the expression `row` holds the objective, as `set_objective` does.
        ///
        /// @param row The expression as appended.
        /// @param sense Whether it is minimised or maximised.
        /// @pre The preconditions of `set_objective`.
        void replace_objective(const RowBuffer& row, ObjectiveSense sense);

        /// Sets the bounds of each variable of `changes`, as a range form of `set_bounds` does.
        ///
        /// @param changes The variables and their new bounds.
        /// @pre The preconditions of `set_bounds` of a range of variables.
        void set_bounds_of(std::span<const BoundsChange<VariableId>> changes);

        /// Sets the bounds of each constraint of `changes`, as a range form of `set_bounds` does.
        ///
        /// @param changes The constraints and their new bounds.
        /// @pre The preconditions of `set_bounds` of a range of constraints.
        void set_bounds_of(std::span<const BoundsChange<ConstraintId>> changes);

        /// Removes each variable of `variables`, as `remove` of a range does.
        ///
        /// @param variables The ids of the variables.
        /// @pre The preconditions of `remove` of a range of variables.
        void remove_variables(std::span<const VariableId> variables);

        /// Removes each constraint of `constraints`, as `remove` of a range does.
        ///
        /// @param constraints The constraints.
        /// @pre The preconditions of `remove` of a range of constraints.
        void remove_constraints(std::span<const ConstraintId> constraints);

        /// Passes the name of the variable of `variable` to HiGHS: the one path by which the adding functions name.
        ///
        /// @param variable The id.
        /// @param name The name.
        /// @pre `name` is not empty.
        void pass_name(VariableId variable, std::string_view name);

        /// Passes the name of `constraint` to HiGHS: the one path by which the adding functions name.
        ///
        /// @param constraint The id.
        /// @param name The name.
        /// @pre `name` is not empty.
        void pass_name(ConstraintId constraint, std::string_view name);

        /// The answer of the last run: the outcome HiGHS's model status means and what the run did, or the error.
        ///
        /// @param answered_with_error Whether HiGHS answered the run with an error, whatever its model status.
        /// @return The outcome and the statistics; `SolveError` where HiGHS answered with an error or its status is
        ///     one.
        [[nodiscard]] std::expected<SolveResult, SolveError> answer_of_run(bool answered_with_error);

        /// The outcome HiGHS's model status of the last run means, with the point the run left.
        ///
        /// @return The outcome.
        /// @pre The model status is no error.
        [[nodiscard]] Outcome outcome_of_run();

        /// The point the last run left, as a solution.
        ///
        /// @return A view of HiGHS's point and of the model's positions.
        /// @pre The last run left a point.
        [[nodiscard]] Solution point_of_run() const;

        /// The incumbent the last run left: its point, where HiGHS reports it feasible.
        ///
        /// @return The point; absent where the run left no feasible one.
        [[nodiscard]] std::optional<Solution> incumbent_of_run() const;

        /// The dual point the last run left, where it is a continuous model's.
        ///
        /// @return A view of HiGHS's duals; absent for a mixed-integer model, or where the run left none.
        [[nodiscard]] std::optional<DualSolution> duals_of_run() const;

        /// The library's answer for a model with no variable, which HiGHS does not solve: optimal at the objective's
        /// constant, every activity 0, where every row admits 0 within the primal feasibility tolerance; infeasible
        /// otherwise.
        ///
        /// @return The outcome. `O(rows)`.
        [[nodiscard]] Outcome answer_of_empty_model();

        /// Sets the option `key`, a switch, to `value`.
        ///
        /// @param key The name of the option, which holds a `bool`.
        /// @param value The value.
        /// @pre This model was not moved from.
        void set_option(std::string_view key, bool value);

        /// Sets the option `key`, a count, to `value`.
        ///
        /// @param key The name of the option, which holds an integer.
        /// @param value The value.
        /// @pre This model was not moved from.
        /// @pre `value` lies within the range of HiGHS's record of the option.
        void set_option(std::string_view key, std::int32_t value);

        /// Sets the option `key`, a number, to `value`.
        ///
        /// @param key The name of the option, which holds a `double`.
        /// @param value The value.
        /// @pre This model was not moved from.
        /// @pre `value` is not NaN.
        /// @pre `value` lies within the range of HiGHS's record of the option.
        void set_option(std::string_view key, double value);

        /// Sets the option `key`, a string, to `value`.
        ///
        /// @param key The name of the option, which holds a string.
        /// @param value The value, a word the option takes or the path of a file.
        /// @pre This model was not moved from.
        void set_option(std::string_view key, const std::string& value);

        /// The value of the option `key`, a switch.
        ///
        /// @param key The name of the option, which holds a `bool`.
        /// @return Its value.
        /// @pre This model was not moved from.
        [[nodiscard]] bool bool_option(std::string_view key) const;

        /// The value of the option `key`, a count.
        ///
        /// @param key The name of the option, which holds an integer.
        /// @return Its value.
        /// @pre This model was not moved from.
        [[nodiscard]] std::int32_t int_option(std::string_view key) const;

        /// The value of the option `key`, a number.
        ///
        /// @param key The name of the option, which holds a `double`.
        /// @return Its value.
        /// @pre This model was not moved from.
        [[nodiscard]] double double_option(std::string_view key) const;

        /// The value of the option `key`, a string.
        ///
        /// @param key The name of the option, which holds a string.
        /// @return Its value.
        /// @pre This model was not moved from.
        [[nodiscard]] std::string string_option(std::string_view key) const;

        /// The spec of a binary variable: integer within `[0, 1]`, of no cost.
        ///
        /// @return The spec.
        [[nodiscard]] static VariableSpec binary_spec();

        /// The number of elements of a forward range, walking it where it is not sized. Allocates nothing.
        ///
        /// @tparam Keys The type of the range.
        /// @param keys The range.
        /// @return The number of its elements.
        template<typename Keys>
            requires(std::ranges::forward_range<Keys>)
        [[nodiscard]] static std::size_t count_of(Keys& keys);

        /// Gathers the constraint `constraint_of` gives each element of `range` into a batch of its own, and sends
        /// it: the body of every plural add of constraints.
        ///
        /// @tparam Range The type of the range.
        /// @tparam Projection The type of the projection.
        /// @param range The elements.
        /// @param constraint_of The projection from an element to its constraint.
        /// @return The block of the constraints' ids.
        template<typename Range, typename Projection>
            requires(std::ranges::input_range<Range> &&
                     ElementProjection<Projection, std::ranges::range_reference_t<Range>>)
        IdBlock<ConstraintId> gather_block(Range& range, Projection& constraint_of);

        /// Names each element of `block`, laid out by `extents`, `base[i,j]`, where `base` is given and not empty.
        ///
        /// @tparam I The type of the ids.
        /// @tparam kRank The number of dimensions.
        /// @param block The ids, in row-major order.
        /// @param extents The shape.
        /// @param base The base of the names; absent or empty for none.
        template<typename I, std::size_t kRank>
            requires(Index<I> && kRank >= 1)
        void name_grid(IdBlock<I> block, const Extents<kRank>& extents, std::optional<std::string_view> base);

        /// Names each element of `map`, `base[k]`, where `base` is not empty.
        ///
        /// @tparam H The type of the handle.
        /// @tparam Key The type of the key, which prints.
        /// @param map The map.
        /// @param base The base of the names; empty for none.
        template<typename H, typename Key>
            requires(Handle<H> && MapKey<Key> && NameableKey<Key>)
        void name_map(const Keyed<H, Key>& map, std::string_view base);

        /// The changes a range form of `set_bounds` makes: each element's id with the bounds at its place.
        ///
        /// @tparam I The type of the ids.
        /// @tparam Elements The type of the range of elements.
        /// @tparam BoundsRange The type of the range of bounds.
        /// @tparam IdOfElement The type of the projection from an element to its id.
        /// @param elements The elements.
        /// @param bounds The bounds, one per element.
        /// @param id_of_element The projection from an element to its id.
        /// @return The changes, in the order of the elements.
        /// @pre `elements` and `bounds` have as many elements.
        template<typename I, typename Elements, typename BoundsRange, typename IdOfElement>
            requires(Index<I> && std::ranges::input_range<Elements> && std::ranges::input_range<BoundsRange> &&
                     std::invocable<IdOfElement&, std::ranges::range_reference_t<Elements>>)
        [[nodiscard]] static std::vector<BoundsChange<I>> changes_of(Elements& elements, BoundsRange& bounds,
                                                                     IdOfElement id_of_element);

        /// The backend: HiGHS and the tables beside it. Null in a model that was moved from, and nowhere else.
        std::unique_ptr<Backend> backend_;
        /// The buffer a row, an objective or an expression read is appended into before the compiled half takes it;
        /// cleared per use. Mutable: a read that merges an expression appends into it, which changes no fact of the
        /// model.
        mutable RowBuffer row_;
        /// The buffer a column handed as a range that is not contiguous is copied into; cleared per column.
        std::vector<Entry<ConstraintId>> column_;
    };
} // namespace hylix

// The bodies of the class's templates and inline members, by topic.
#include "hylix/model/model_adds.h"     // IWYU pragma: keep
#include "hylix/model/model_edits.h"    // IWYU pragma: keep
#include "hylix/model/model_logic.h"    // IWYU pragma: keep
#include "hylix/model/model_matrix.h"   // IWYU pragma: keep
#include "hylix/model/model_settings.h" // IWYU pragma: keep
#include "hylix/model/model_solve.h"    // IWYU pragma: keep

#endif // HYLIX_MODEL_MODEL_H_23B4C5B3_17AB_429B_98A6_80CE38A16FE4
