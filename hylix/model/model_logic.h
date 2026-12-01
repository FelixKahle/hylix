// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The bodies of the logic of `Model`: an indicator, an and and an or, the least and greatest value of an expression,
/// and its text with the names the model holds; and of the private members they are built from: the first dead
/// variable or literal, the checks of what was appended and of its ends, the rows of an indicator, their refusals and
/// their gathering, and the rows of an and or an or.
///
/// It is a part of `model.h`, which includes it after the class and is the one file that does: each member is declared
/// in the class, with its contract, and defined here. It uses `model.h` and what the class uses.

#ifndef HYLIX_MODEL_MODEL_LOGIC_H_D7E9241A_B002_4929_BA9D_39C068321F7E
#define HYLIX_MODEL_MODEL_LOGIC_H_D7E9241A_B002_4929_BA9D_39C068321F7E

#include <array>
#include <cmath>
#include <cstddef>
#include <expected>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <utility>

#include "absl/log/check.h"

#include "hylix/constraint/bounds.h"
#include "hylix/constraint/linear_constraint.h"
#include "hylix/constraint/literal_sum.h"
#include "hylix/expression/evaluation.h"
#include "hylix/expression/expression_text.h"
#include "hylix/expression/linear_expression.h"
#include "hylix/expression/literal.h"
#include "hylix/foundation/id_block.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/printing.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/model/indicator_refusal.h"
#include "hylix/model/model.h"
#include "hylix/model/row_buffer.h"
#include "hylix/solve/assignment.h"
#include "hylix/solve/basis.h"
#include "hylix/solve/iis.h"
#include "hylix/solve/ranging.h"
#include "hylix/solve/ray.h"
#include "hylix/solve/solution.h"

namespace hylix
{
    template<typename L, typename C>
        requires(LiteralLike<const L&> && Constraint<C>)
    std::expected<IdBlock<ConstraintId>, IndicatorRefusal> Model::add_indicator(const L& literal, const C& constraint)
    {
        const Literal indicator = literal;
        DCHECK(is_live(indicator.variable())) << "called `Model::add_indicator` with the literal of "
                                              << indicator.variable() << ", " << why_not_live(indicator.variable());

        row_.clear();
        constraint.expression().append_to(row_, 1.0);
        check_appended(Appended::kConstraintOfIndicator);
        const ActivityExtremes extremes = activity_of(row_);
        check_extremes(extremes, Appended::kConstraintOfIndicator);
        const IndicatorRows rows = indicator_rows(constraint.bounds(), extremes);
        if (std::optional<IndicatorRefusal> refusal = refusal_of_indicator(indicator, rows))
        {
            return std::unexpected(*std::move(refusal));
        }

        [[maybe_unused]] const std::size_t row_count = rows.count();
        DCHECK(row_count <= constraint_room().free)
            << "called `Model::add_indicator` with " << row_count << " rows, which take the count of constraints from "
            << constraint_room().given << " past " << constraint_room().last();
        DCHECK(row_count * (row_.terms().size() + 1) <= nonzero_room().free)
            << "called `Model::add_indicator` with " << row_count << " rows of up to " << row_.terms().size() + 1
            << " entries, which may take the count of nonzeros from " << nonzero_room().given << " past "
            << nonzero_room().last();

        return gather_indicator(indicator, rows);
    }

    template<typename L, typename R>
        requires(LiteralLike<const L&> && LiteralRange<R>)
    IdBlock<ConstraintId> Model::add_and(const L& result, R&& literals)
    {
        return add_logic(Logic::kAnd, result, literals);
    }

    template<typename L, typename... Ls>
        requires(LiteralLike<const L&> && sizeof...(Ls) > 0 && (LiteralLike<const Ls&> && ...))
    IdBlock<ConstraintId> Model::add_and(const L& result, const Ls&... literals)
    {
        const std::array<Literal, sizeof...(Ls)> held = {static_cast<Literal>(literals)...};
        return add_logic(Logic::kAnd, result, held);
    }

    template<typename L, typename R>
        requires(LiteralLike<const L&> && LiteralRange<R>)
    IdBlock<ConstraintId> Model::add_or(const L& result, R&& literals)
    {
        return add_logic(Logic::kOr, result, literals);
    }

    template<typename L, typename... Ls>
        requires(LiteralLike<const L&> && sizeof...(Ls) > 0 && (LiteralLike<const Ls&> && ...))
    IdBlock<ConstraintId> Model::add_or(const L& result, const Ls&... literals)
    {
        const std::array<Literal, sizeof...(Ls)> held = {static_cast<Literal>(literals)...};
        return add_logic(Logic::kOr, result, held);
    }

    template<typename R>
        requires(LiteralRange<R>)
    BinaryVariable Model::add_binary_and(R&& literals, const std::optional<std::string_view> name)
    {
        const BinaryVariable result = add_binary(name);
        add_and(result, std::forward<R>(literals));
        return result;
    }

    template<typename... Ls>
        requires(sizeof...(Ls) > 0 && (LiteralLike<const Ls&> && ...))
    BinaryVariable Model::add_binary_and(const Ls&... literals)
    {
        const BinaryVariable result = add_binary();
        add_and(result, literals...);
        return result;
    }

    template<typename R>
        requires(LiteralRange<R>)
    BinaryVariable Model::add_binary_or(R&& literals, const std::optional<std::string_view> name)
    {
        const BinaryVariable result = add_binary(name);
        add_or(result, std::forward<R>(literals));
        return result;
    }

    template<typename... Ls>
        requires(sizeof...(Ls) > 0 && (LiteralLike<const Ls&> && ...))
    BinaryVariable Model::add_binary_or(const Ls&... literals)
    {
        const BinaryVariable result = add_binary();
        add_or(result, literals...);
        return result;
    }

    template<typename E>
        requires(LinearExpression<E>)
    Bounds Model::activity_bounds(const E& expression) const
    {
        row_.clear();
        expression.append_to(row_, 1.0);
        check_appended(Appended::kExpressionOfActivity);
        const ActivityExtremes extremes = activity_of(row_);
        check_extremes(extremes, Appended::kExpressionOfActivity);

        return Bounds::between(extremes.least, extremes.greatest);
    }

    template<typename E>
        requires(LinearExpression<E>)
    std::string Model::describe(const E& expression) const
    {
        DCHECK(!first_dead_variable_of(expression).has_value())
            << "called `Model::describe` with an expression of "
            << first_dead_variable_of(expression).value_or(VariableId{}) << ", "
            << why_not_live(first_dead_variable_of(expression).value_or(VariableId{}));

        std::string text;
        TextSink sink(text);
        write_expression(sink, expression, NamesOfVariables(*this));
        return text;
    }

    template<typename C>
        requires(Constraint<C>)
    std::string Model::describe(const C& constraint) const
    {
        DCHECK(!first_dead_variable_of(constraint.expression()).has_value())
            << "called `Model::describe` with a constraint of "
            << first_dead_variable_of(constraint.expression()).value_or(VariableId{}) << ", "
            << why_not_live(first_dead_variable_of(constraint.expression()).value_or(VariableId{}));

        std::string text;
        TextSink sink(text);
        write_constraint(sink, constraint.expression(), constraint.bounds(), NamesOfVariables(*this));
        return text;
    }

    inline std::optional<VariableId> Model::first_dead_variable_of(const std::span<const BufferedTerm> terms) const
    {
        for (const BufferedTerm& term : terms)
        {
            if (!is_live(term.variable))
            {
                return term.variable;
            }
        }
        return std::nullopt;
    }

    template<typename R>
        requires(LiteralRange<R&>)
    std::optional<Model::PlacedLiteral> Model::first_dead_literal(R& literals) const
    {
        std::size_t place = 0;
        for (auto&& element : literals)
        {
            const Literal literal = AsLiteral{}(element);
            if (!is_live(literal.variable()))
            {
                return PlacedLiteral{
                    .variable = literal.variable(),
                    .place = place,
                };
            }
            ++place;
        }
        return std::nullopt;
    }

    template<typename E>
        requires(LinearExpression<E>)
    std::optional<VariableId> Model::first_dead_variable_of(const E& expression) const
    {
        return first_variable_where(expression, [this](const VariableId variable)
        {
            return !is_live(variable);
        });
    }

    inline void Model::check_appended([[maybe_unused]] const Appended appended) const
    {
        [[maybe_unused]] const char* const function =
            appended == Appended::kExpressionOfActivity ? "Model::activity_bounds" : "Model::add_indicator";
        [[maybe_unused]] const char* const what =
            appended == Appended::kExpressionOfActivity ? "an expression" : "a constraint";
        DCHECK(!first_dead_variable_of(row_.terms()).has_value())
            << "called `" << function << "` with " << what << " of "
            << first_dead_variable_of(row_.terms()).value_or(VariableId{}) << ", "
            << why_not_live(first_dead_variable_of(row_.terms()).value_or(VariableId{}));
        DCHECK(is_finite(row_.constant()))
            << "called `" << function << "` with " << what << " whose constant is " << row_.constant();
        DCHECK(!first_merged_at_least(row_, kInfinity).has_value())
            << "called `" << function << "` with " << what << " whose merged coefficient of "
            << first_merged_at_least(row_, kInfinity).value_or(BufferedTerm{}).variable << " is "
            << first_merged_at_least(row_, kInfinity).value_or(BufferedTerm{}).coefficient;
    }

    inline void Model::check_extremes([[maybe_unused]] const ActivityExtremes& extremes,
                                      [[maybe_unused]] const Appended appended)
    {
        DCHECK((extremes.unbounded_below_by.has_value() || is_finite(extremes.least)) &&
               (extremes.unbounded_above_by.has_value() || is_finite(extremes.greatest)))
            << "called `"
            << (appended == Appended::kExpressionOfActivity ? "Model::activity_bounds" : "Model::add_indicator")
            << "` with an expression whose least value " << extremes.least << " or greatest value " << extremes.greatest
            << " overflows in a product or a sum";
    }

    inline Model::IndicatorRows Model::indicator_rows(const Bounds bounds, const ActivityExtremes& extremes)
    {
        IndicatorRows rows;
        if (is_finite(bounds.upper()) && extremes.greatest > bounds.upper())
        {
            rows.upper = IndicatorRow{
                .end = ActivityEnd::kGreatest,
                .extreme = extremes.greatest,
                .big_m = extremes.greatest - bounds.upper(),
                .unbounded_by = extremes.unbounded_above_by,
            };
        }
        if (is_finite(bounds.lower()) && extremes.least < bounds.lower())
        {
            rows.lower = IndicatorRow{
                .end = ActivityEnd::kLeast,
                .extreme = extremes.least,
                .big_m = extremes.least - bounds.lower(),
                .unbounded_by = extremes.unbounded_below_by,
            };
        }
        return rows;
    }

    inline std::optional<IndicatorRefusal> Model::refusal_of_row(const Literal indicator, const IndicatorRow& row) const
    {
        const RowMark mark = row_.mark();
        indicator.append_to(row_, row.big_m);
        const double limit = large_matrix_value();
        const std::optional<BufferedTerm> large = first_merged_at_least(row_, limit);
        const double bound = row.extreme - row_.constant();
        row_.restore(mark);

        DCHECK(!large.has_value() || large->variable == indicator.variable())
            << "called `Model::add_indicator` with a constraint whose merged coefficient "
            << large.value_or(BufferedTerm{}).coefficient << " of " << large.value_or(BufferedTerm{}).variable
            << " is not below the large matrix value " << limit << " of the model";
        if (large.has_value())
        {
            return IndicatorRefusal::coefficient_beyond_limit(row.end, large->variable, large->coefficient, limit);
        }
        if (!(std::abs(bound) < infinite_bound()))
        {
            return IndicatorRefusal::bound_beyond_limit(row.end, bound, infinite_bound());
        }
        return std::nullopt;
    }

    inline std::optional<IndicatorRefusal> Model::refusal_of_indicator(const Literal indicator,
                                                                       const IndicatorRows& rows) const
    {
        for (const std::optional<IndicatorRow>& row : {rows.upper, rows.lower})
        {
            if (row.has_value() && row->unbounded_by.has_value())
            {
                return IndicatorRefusal::infinite_end(row->end, *row->unbounded_by);
            }
        }
        for (const std::optional<IndicatorRow>& row : {rows.upper, rows.lower})
        {
            if (!row.has_value())
            {
                continue;
            }
            if (std::optional<IndicatorRefusal> refusal = refusal_of_row(indicator, *row))
            {
                return refusal;
            }
        }
        return std::nullopt;
    }

    inline IdBlock<ConstraintId> Model::gather_indicator(const Literal indicator, const IndicatorRows& rows)
    {
        open_batch();
        for (const std::optional<IndicatorRow>& row : {rows.upper, rows.lower})
        {
            if (!row.has_value())
            {
                continue;
            }
            const RowMark mark = row_.mark();
            indicator.append_to(row_, row->big_m);
            gather_row(row_,
                       row->end == ActivityEnd::kGreatest ? Bounds::at_most(row->extreme)
                                                          : Bounds::at_least(row->extreme));
            row_.restore(mark);
        }
        return close_batch();
    }

    template<typename L, typename R>
        requires(LiteralLike<const L&> && LiteralRange<R&>)
    IdBlock<ConstraintId> Model::add_logic(const Logic logic, const L& result, R& literals)
    {
        const char* const function = logic == Logic::kAnd ? "Model::add_and" : "Model::add_or";
        const Literal held_result = result;
        DCHECK(is_live(held_result.variable()))
            << "called `" << function << "` with the result " << held_result.variable() << ", "
            << why_not_live(held_result.variable());
        DCHECK(!first_dead_literal(literals).has_value())
            << "called `" << function << "` with the literal of "
            << first_dead_literal(literals).value_or(PlacedLiteral{}).variable << " at place "
            << first_dead_literal(literals).value_or(PlacedLiteral{}).place << ", "
            << why_not_live(first_dead_literal(literals).value_or(PlacedLiteral{}).variable);
        const std::size_t count = count_of(literals);
        DCHECK(count + 1 <= constraint_room().free)
            << "called `" << function << "` with " << count + 1 << " rows, which take the count of constraints from "
            << constraint_room().given << " past " << constraint_room().last();
        DCHECK(3 * count + 1 <= nonzero_room().free)
            << "called `" << function << "` with rows of up to " << 3 * count + 1
            << " entries, which may take the count of nonzeros from " << nonzero_room().given << " past "
            << nonzero_room().last();

        return gather_logic(logic, held_result, literals, count);
    }

    template<typename R>
        requires(LiteralRange<R&>)
    IdBlock<ConstraintId> Model::gather_logic(const Logic logic, const Literal result, R& literals,
                                              const std::size_t count)
    {
        // The and's row per literal is `result - l <= 0`, the or's `l - result <= 0`: the same row with the signs
        // turned, and so is the row of their sum.
        const double sign = logic == Logic::kAnd ? 1.0 : -1.0;
        open_batch();
        for (auto&& element : literals)
        {
            row_.clear();
            result.append_to(row_, sign);
            AsLiteral{}(element).append_to(row_, -sign);
            gather_row(row_, Bounds::at_most(0.0));
        }
        row_.clear();
        result.append_to(row_, -sign);
        for (auto&& element : literals)
        {
            AsLiteral{}(element).append_to(row_, sign);
        }
        // Exact: the count is below `2^31` by the check above.
        const double sum_bound = logic == Logic::kAnd ? static_cast<double>(count) - 1.0 : 0.0;
        gather_row(row_, Bounds::at_most(sum_bound));
        return close_batch();
    }
} // namespace hylix

#endif // HYLIX_MODEL_MODEL_LOGIC_H_D7E9241A_B002_4929_BA9D_39C068321F7E
