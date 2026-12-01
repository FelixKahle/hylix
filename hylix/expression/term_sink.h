// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What receives the terms of an expression: the concept `TermSink`, and the archetype that stands for every sink
/// where a concept names one.
///
/// An expression of the library appends itself to a sink, term by term and then its constant: an owning `LinExpr`
/// keeps what it receives, an evaluation adds up the values. A sink takes two calls and nothing else.
///
/// The file uses `typed_index.h` of the library. The concept `LinearExpression` and every expression's `append_to` use
/// it.

#ifndef HYLIX_EXPRESSION_TERM_SINK_H_BBF2833B_0563_4A4B_80FC_811504C78BB3
#define HYLIX_EXPRESSION_TERM_SINK_H_BBF2833B_0563_4A4B_80FC_811504C78BB3

#include <concepts>

#include "hylix/foundation/typed_index.h"

namespace hylix
{
    /// What an expression appends itself to: `sink.add_term(variable, coefficient)` takes one term, and
    /// `sink.add_constant(value)` adds to the constant; both answer nothing.
    ///
    /// A sink may receive a variable in several terms, and a constant in several parts, and adds them up as it
    /// pleases. A value it receives may be non-finite though every factor of the expression is finite:
    /// `1e200 * (1e200 * x + y)` appends their product. So each function that takes an expression and appends it has
    /// "every value appended is finite" as a precondition, and checks what was appended.
    ///
    /// @tparam Sink The type of the sink.
    template<typename Sink>
    concept TermSink = requires(Sink& sink, VariableId variable, double value) {
        { sink.add_term(variable, value) } -> std::same_as<void>;
        { sink.add_constant(value) } -> std::same_as<void>;
    };

    /// A sink that drops what it receives: the one sink a concept names where it asks what an expression appends
    /// to, and no sink of a computation.
    struct TermSinkArchetype
    {
        /// Takes a term and drops it.
        ///
        /// @param variable The variable of the term.
        /// @param coefficient The coefficient of the term.
        void add_term([[maybe_unused]] const VariableId variable, [[maybe_unused]] const double coefficient)
        {
        }

        /// Takes a part of the constant and drops it.
        ///
        /// @param value The part of the constant.
        void add_constant([[maybe_unused]] const double value)
        {
        }
    };

    static_assert(TermSink<TermSinkArchetype>);
} // namespace hylix

#endif // HYLIX_EXPRESSION_TERM_SINK_H_BBF2833B_0563_4A4B_80FC_811504C78BB3
