// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// Points a solve can start from: `Assignment`, a value for every variable by id, owned; `PartialAssignment`, values
/// for some; the element of each, `VariableValue`; and the walk of an assignment, `AssignmentEntries` with its reader
/// and iterator.
///
/// An assignment is made by a model, `Model::make_assignment`, or kept from a solve, `Solution::to_assignment`, and
/// holds a value for each id the model had given when it was made, the removed ones among them. It speaks `Variable`
/// and keeps its column private. It is a `Point`, so `evaluate` and its own `value` read it. A partial assignment is
/// the caller's own list of the values of some variables: a variable set twice holds its last value.
///
/// The file uses `evaluation.h`, `linear_expression.h`, `variable.h`, `typed_index.h` and `attributes.h` of the
/// library, `position_iterator.h` of the collections, and Abseil's checks and hash table. The model and the solutions
/// use it; `hylix.h` names it.

#ifndef HYLIX_SOLVE_ASSIGNMENT_H_00D285E8_9B09_48A4_A705_9EF81E13F78C
#define HYLIX_SOLVE_ASSIGNMENT_H_00D285E8_9B09_48A4_A705_9EF81E13F78C

#include <cmath>
#include <concepts>
#include <cstddef>
#include <optional>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include "absl/container/flat_hash_map.h"
#include "absl/log/check.h"

#include "hylix/collection/position_iterator.h"
#include "hylix/expression/evaluation.h"
#include "hylix/expression/linear_expression.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    class Model;
    class Solution;

    /// A variable and a value: an element of an assignment. Plain data.
    struct VariableValue
    {
        /// The variable.
        Variable variable;
        /// Its value.
        double value;
    };

    /// The reader of a walk of an assignment: the variable of each id and its value. Copyable, two words.
    ///
    /// @invariant It views the values of an assignment, which it does not own; the assignment must stay alive and
    ///     of the same size while the reader is read.
    class AssignmentEntryReader
    {
    public:
        /// The reader of no value.
        constexpr AssignmentEntryReader() = default;

        /// The reader of `values`, by id.
        ///
        /// @param values The value of each id.
        constexpr explicit AssignmentEntryReader(const std::span<const double> values)
            : values_(values)
        {
        }

        /// The variable of the id `id` and its value.
        ///
        /// @param id The id, as a number.
        /// @return The variable and its value.
        /// @pre `id` is below the number of values.
        [[nodiscard]] constexpr VariableValue read(const std::size_t id) const
        {
            DCHECK(id < values_.size()) << "called `AssignmentEntryReader::read` with the id " << id << ", past the "
                                        << values_.size() << " values";

            return VariableValue{
                .variable = Variable(VariableId{id}),
                .value = values_[id],
            };
        }

    private:
        /// The value of each id.
        std::span<const double> values_;
    };

    /// The iterator of a walk of an assignment.
    using AssignmentEntriesIterator = PositionIterator<AssignmentEntryReader>;

    /// The variables of an assignment with their values, in the order of their ids.
    ///
    /// A random-access, sized and borrowed view: its iterators hold the span they read, not the view. It is valid
    /// while the assignment it views is alive and of the same size. A default one is empty. Copyable.
    ///
    /// @invariant It views the values of an assignment, which it does not own; the assignment must stay alive and of
    ///     the same size while the view or an iterator of it is read.
    class AssignmentEntries : public std::ranges::view_interface<AssignmentEntries>
    {
    public:
        /// The view of no value.
        constexpr AssignmentEntries() = default;

        /// The view of `values`, by id.
        ///
        /// @param values The value of each id.
        constexpr explicit AssignmentEntries(const std::span<const double> values)
            : values_(values)
        {
        }

        /// The number of variables.
        ///
        /// @return The number of values.
        [[nodiscard]] constexpr std::size_t size() const
        {
            return values_.size();
        }

        /// The iterator at the first variable.
        ///
        /// @return The iterator at the id 0.
        [[nodiscard]] constexpr AssignmentEntriesIterator begin() const
        {
            return AssignmentEntriesIterator(AssignmentEntryReader(values_), 0);
        }

        /// The iterator past the last variable.
        ///
        /// @return The iterator at the number of values.
        [[nodiscard]] constexpr AssignmentEntriesIterator end() const
        {
            return AssignmentEntriesIterator(AssignmentEntryReader(values_), values_.size());
        }

    private:
        /// The value of each id.
        std::span<const double> values_;
    };
} // namespace hylix

// The standard invites a specialisation of `enable_borrowed_range` for a type of the program, and Doxygen finds it
// only within its namespace.
namespace std::ranges // NOLINT(bugprone-std-namespace-modification)
{
    /// A view of an assignment is a borrowed range: its iterators hold the span they read, not the view.
    template<>
    inline constexpr bool enable_borrowed_range<hylix::AssignmentEntries> = true;
} // namespace std::ranges

namespace hylix
{
    static_assert(std::ranges::random_access_range<AssignmentEntries> && std::ranges::sized_range<AssignmentEntries> &&
                  std::ranges::borrowed_range<AssignmentEntries>);

    /// A value for every variable of a model, by id: a full point a solve can start from, `Model::set_start`, and a
    /// `Point` an expression is evaluated at.
    ///
    /// It holds a value for each id the model had given when it was made, the removed ones among them, and none for
    /// a variable added after. It is a point by id and knows no model: `Model::set_start` takes any that holds a value
    /// for each of the model's live ids. It is the caller's own: no edit, removal or solve of the model changes it. A
    /// variable removed after it was made keeps its value here, which `set_start` does not read. Made by
    /// `Model::make_assignment` or `Solution::to_assignment`. Copyable and movable.
    class Assignment
    {
    public:
        /// The number of variables it holds a value for: the ids the model had given when it was made.
        ///
        /// @return The count.
        [[nodiscard]] std::size_t size() const
        {
            return values_.size();
        }

        /// Whether it holds a value for `variable`: the model had given its id when the assignment was made. Total.
        ///
        /// @param variable The variable.
        /// @return `true` where the id lies below `size()`.
        [[nodiscard]] bool has_value(const Variable variable) const
        {
            return !is_none(variable.id()) && variable.id().value() < values_.size();
        }

        /// The value of `variable`.
        ///
        /// @param variable The variable.
        /// @return Its value.
        /// @pre It holds a value for `variable`.
        [[nodiscard]] double operator[](const Variable variable) const
        {
            DCHECK(has_value(variable)) << "called `Assignment::operator[]` with " << variable << ", past the "
                                        << values_.size() << " variables it holds a value for";

            return values_[variable.id().value()];
        }

        /// The value of `variable`, to write. A value that is not finite is held, and refused by `set_start`.
        ///
        /// @param variable The variable.
        /// @return Its value.
        /// @pre It holds a value for `variable`.
        [[nodiscard]] double& operator[](const Variable variable) HYLIX_LIFETIME_BOUND
        {
            DCHECK(has_value(variable)) << "called `Assignment::operator[]` with " << variable << ", past the "
                                        << values_.size() << " variables it holds a value for";

            return values_[variable.id().value()];
        }

        /// Sets the value of each variable of `variables` to the value at its place in `values`, in order: a variable
        /// named twice holds its last value. `O(variables)`.
        ///
        /// @tparam Variables The type of the range of variables.
        /// @tparam Values The type of the range of values.
        /// @param variables The variables.
        /// @param values The values, one per variable.
        /// @pre It holds a value for each variable.
        /// @pre No value is NaN.
        /// @pre `variables` and `values` have as many elements.
        template<typename Variables, typename Values>
            requires(std::ranges::input_range<Variables> &&
                     std::convertible_to<std::ranges::range_reference_t<Variables>, Variable> &&
                     std::ranges::input_range<Values> &&
                     std::convertible_to<std::ranges::range_reference_t<Values>, double>)
        void set(Variables&& variables, Values&& values)
        {
            auto value = std::ranges::begin(values);
            const auto last_value = std::ranges::end(values);
            std::size_t variable_count = 0;
            std::size_t value_count = 0;
            for (auto&& element : variables)
            {
                ++variable_count;
                if (value == last_value)
                {
                    continue;
                }
                const Variable variable(std::forward<decltype(element)>(element));
                const double held = *value;
                DCHECK(has_value(variable)) << "called `Assignment::set` with " << variable << ", past the "
                                            << values_.size() << " variables it holds a value for";
                DCHECK(!std::isnan(held)) << "called `Assignment::set` with the value nan for " << variable;
                values_[variable.id().value()] = held;
                ++value;
                ++value_count;
            }
            for (; value != last_value; ++value)
            {
                ++value_count;
            }
            DCHECK(variable_count == value_count)
                << "called `Assignment::set` with " << variable_count << " variables and " << value_count << " values";
        }

        /// Every variable it holds a value for, with its value, in the order of their ids.
        ///
        /// @return A view, valid while the assignment is alive and holds as many values.
        [[nodiscard]] AssignmentEntries entries() const HYLIX_LIFETIME_BOUND
        {
            return AssignmentEntries(values_);
        }

        /// The value of `expression` at the assignment, its constant included. `O(terms)`, with no allocation.
        ///
        /// @tparam E The type of the expression.
        /// @param expression The expression.
        /// @return Its value.
        /// @pre It holds a value for every variable of the expression.
        template<typename E>
            requires(LinearExpression<E>)
        [[nodiscard]] double value(const E& expression) const
        {
            DCHECK(!first_without_value(expression).has_value())
                << "called `Assignment::value` with an expression of "
                << first_without_value(expression).value_or(VariableId{}) << ", past the " << values_.size()
                << " variables it holds a value for";

            return evaluate(expression, *this);
        }

    private:
        // A model makes one of a value, and a solution or an incumbent one of its point; the model's compiled half
        // reads the values.
        friend class Model;
        friend class Solution;
        friend class Incumbent;

        /// The assignment of `values`, by id.
        ///
        /// @param values The value of each id.
        explicit Assignment(std::vector<double> values)
            : values_(std::move(values))
        {
        }

        /// The first variable of `expression` it holds no value for.
        ///
        /// @tparam E The type of the expression.
        /// @param expression The expression.
        /// @return The id; absent where it holds a value for each.
        template<typename E>
            requires(LinearExpression<E>)
        [[nodiscard]] std::optional<VariableId> first_without_value(const E& expression) const
        {
            return first_variable_where(expression, [this](const VariableId variable)
            {
                return !has_value(Variable(variable));
            });
        }

        /// The value of each id.
        ///
        /// @return A view of the values, valid until the assignment is next changed.
        [[nodiscard]] std::span<const double> values() const HYLIX_LIFETIME_BOUND
        {
            return values_;
        }

        /// The value of each id.
        std::vector<double> values_;
    };

    static_assert(Point<Assignment>);

    /// Values for some variables of a model: a partial point a solve can start from, `Model::set_start`, which
    /// completes the rest. A range of its `VariableValue`s, in the order each variable was first set.
    ///
    /// A variable set twice holds its last value, at the place it was first set. It holds whatever it is given: that
    /// each variable is the model's and each value finite is asked by `set_start`. Copyable and movable.
    class PartialAssignment
    {
    public:
        /// The partial assignment of no value.
        PartialAssignment() = default;

        /// Sets the value of `variable` to `value`, replacing any it held. `O(1)` amortised.
        ///
        /// @param variable The variable.
        /// @param value Its value.
        /// @pre `value` is not NaN.
        void set(const Variable variable, const double value)
        {
            DCHECK(!std::isnan(value)) << "called `PartialAssignment::set` with the value nan for " << variable;

            const auto [found, added] = place_of_.try_emplace(variable.id(), values_.size());
            if (added)
            {
                values_.push_back(VariableValue{
                    .variable = variable,
                    .value = value,
                });
                return;
            }
            DCHECK(found->second < values_.size()) << "the place of " << variable << ", " << found->second
                                                   << ", should be one of the " << values_.size() << " held";
            values_[found->second].value = value;
        }

        /// Sets the value of each variable of `variables` to the value at its place in `values`, in order, as `set`
        /// of one does. `O(variables)` amortised.
        ///
        /// @tparam Variables The type of the range of variables.
        /// @tparam Values The type of the range of values.
        /// @param variables The variables.
        /// @param values The values, one per variable.
        /// @pre No value is NaN.
        /// @pre `variables` and `values` have as many elements.
        template<typename Variables, typename Values>
            requires(std::ranges::input_range<Variables> &&
                     std::convertible_to<std::ranges::range_reference_t<Variables>, Variable> &&
                     std::ranges::input_range<Values> &&
                     std::convertible_to<std::ranges::range_reference_t<Values>, double>)
        void set(Variables&& variables, Values&& values)
        {
            auto value = std::ranges::begin(values);
            const auto last_value = std::ranges::end(values);
            std::size_t variable_count = 0;
            std::size_t value_count = 0;
            for (auto&& element : variables)
            {
                ++variable_count;
                if (value == last_value)
                {
                    continue;
                }
                set(Variable(std::forward<decltype(element)>(element)), *value);
                ++value;
                ++value_count;
            }
            for (; value != last_value; ++value)
            {
                ++value_count;
            }
            DCHECK(variable_count == value_count) << "called `PartialAssignment::set` with " << variable_count
                                                  << " variables and " << value_count << " values";
        }

        /// The number of variables it holds a value for.
        ///
        /// @return The count, each variable once.
        [[nodiscard]] std::size_t size() const
        {
            return values_.size();
        }

        /// Whether it holds no value.
        ///
        /// @return `true` where no variable was set.
        [[nodiscard]] bool empty() const
        {
            return values_.empty();
        }

        /// The first of its values.
        ///
        /// @return An iterator at the first, valid until it is next changed.
        [[nodiscard]] std::vector<VariableValue>::const_iterator begin() const HYLIX_LIFETIME_BOUND
        {
            return values_.begin();
        }

        /// Past the last of its values.
        ///
        /// @return An iterator past the last, valid until it is next changed.
        [[nodiscard]] std::vector<VariableValue>::const_iterator end() const HYLIX_LIFETIME_BOUND
        {
            return values_.end();
        }

        /// Drops every value. The list keeps its storage; the table of places keeps its own only while it holds
        /// fewer than 128 entries, as Abseil frees a larger one on `clear`, so a refill of a large partial assignment
        /// allocates its table again.
        void clear()
        {
            values_.clear();
            place_of_.clear();
        }

    private:
        /// The variables and their values, each variable once, in the order first set.
        std::vector<VariableValue> values_;
        /// The place in `values_` of each variable held.
        absl::flat_hash_map<VariableId, std::size_t> place_of_;
    };

    static_assert(std::ranges::contiguous_range<const PartialAssignment> &&
                  std::ranges::sized_range<const PartialAssignment>);
    static_assert(std::is_trivially_copyable_v<VariableValue>);
} // namespace hylix

#endif // HYLIX_SOLVE_ASSIGNMENT_H_00D285E8_9B09_48A4_A705_9EF81E13F78C
