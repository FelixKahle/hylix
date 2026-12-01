// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>

#include "gtest/gtest.h"

#include "hylix/expression/linear_expression.h"
#include "hylix/expression/term_sink.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    // The types below each model `LinearExpression` or break one of its clauses. Their members are declared and not
    // defined where only the concept asks for them. They stand outside the anonymous namespace, where a member that
    // is declared and never used is no warning.

    // Appends itself to any sink.
    class Appending
    {
    public:
        template<typename Sink>
            requires(TermSink<Sink>)
        void append_to(Sink& sink, double scale) const;
    };

    // Appends itself, but answers whether it appended anything.
    class AnsweringAppending
    {
    public:
        template<typename Sink>
            requires(TermSink<Sink>)
        bool append_to(Sink& sink, double scale) const;
    };

    // Appends itself only while it may be changed.
    class MutatingAppending
    {
    public:
        template<typename Sink>
            requires(TermSink<Sink>)
        void append_to(Sink& sink, double scale);
    };

    // Appends itself without a scale.
    class UnscaledAppending
    {
    public:
        template<typename Sink>
            requires(TermSink<Sink>)
        void append_to(Sink& sink) const;
    };

    // Appends itself, but cannot be moved.
    class PinnedAppending
    {
    public:
        PinnedAppending() = default;
        PinnedAppending(const PinnedAppending&) = delete;
        PinnedAppending& operator=(const PinnedAppending&) = delete;

        template<typename Sink>
            requires(TermSink<Sink>)
        void append_to(Sink& sink, double scale) const;
    };

    namespace
    {

        static_assert(LinearExpression<Appending>);
        static_assert(!LinearExpression<AnsweringAppending>);
        static_assert(!LinearExpression<MutatingAppending>);
        static_assert(!LinearExpression<UnscaledAppending>);
        static_assert(!LinearExpression<PinnedAppending>);
        // A number alone is no expression, so no operator of the library is a candidate for `2 + 3`.
        static_assert(!LinearExpression<double>);
        static_assert(!LinearExpression<int>);
        static_assert(!LinearExpression<VariableId>);
        // A reference to an expression is no expression, so that nothing can hold one as an operand.
        static_assert(!LinearExpression<Appending&> && !LinearExpression<const Appending&>);
        static_assert(!LinearExpression<Appending&&>);

        // An expression of any value category is held as a copy of itself.
        static_assert(std::same_as<HeldAs<Appending>, Appending>);
        static_assert(std::same_as<HeldAs<Appending&>, Appending>);
        static_assert(std::same_as<HeldAs<const Appending&>, Appending>);
        static_assert(std::same_as<HeldAs<Appending&&>, Appending>);

        // A leaf of one variable, appending `scale` times its variable.
        class Leaf
        {
        public:
            explicit Leaf(const VariableId variable)
                : variable_(variable)
            {
            }

            template<typename Sink>
                requires(TermSink<Sink>)
            void append_to(Sink& sink, const double scale) const
            {
                sink.add_term(variable_, scale);
            }

            [[nodiscard]] VariableId variable() const
            {
                return variable_;
            }

        private:
            VariableId variable_;
        };

        static_assert(LinearExpression<Leaf>);

        TEST(LinearExpressionTest, AHeldOperandIsACopyAndKeepsItsValueWhenTheOperandChanges)
        {
            Leaf operand(VariableId{1});

            const HeldAs<Leaf&> held(operand);
            operand = Leaf(VariableId{2});

            EXPECT_EQ(held.variable(), VariableId{1});
        }

    } // namespace
} // namespace hylix
