// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <cstddef>
#include <vector>

#include "gtest/gtest.h"

#include "hylix/expression/term_sink.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    // The types below each break one clause of `TermSink` and keep the other, or keep both, so that each clause is
    // held by a case of its own. Their members are declared and not defined: only the concept asks for them. They
    // stand outside the anonymous namespace, where a member that is declared and never used is no warning.

    // Takes a term and a constant, as a sink does.
    class Receiver
    {
    public:
        void add_term(VariableId variable, double coefficient);
        void add_constant(double value);
    };

    // Takes a term and no constant.
    class TermsOnly
    {
    public:
        void add_term(VariableId variable, double coefficient);
    };

    // Takes a constant and no term.
    class ConstantOnly
    {
    public:
        void add_constant(double value);
    };

    // Takes both, but answers whether it took a term.
    class AnsweringReceiver
    {
    public:
        bool add_term(VariableId variable, double coefficient);
        void add_constant(double value);
    };

    // Takes a term by its bare number, not by its id.
    class NumberedReceiver
    {
    public:
        void add_term(std::size_t variable, double coefficient);
        void add_constant(double value);
    };

    namespace
    {

        static_assert(TermSink<TermSinkArchetype>);
        static_assert(TermSink<Receiver>);
        static_assert(!TermSink<TermsOnly>);
        static_assert(!TermSink<ConstantOnly>);
        static_assert(!TermSink<AnsweringReceiver>);
        static_assert(!TermSink<NumberedReceiver>);
        static_assert(!TermSink<int>);

        // A sink that keeps what it receives, in order.
        class RecordingSink
        {
        public:
            void add_term(const VariableId variable, const double coefficient)
            {
                variables_.push_back(variable);
                coefficients_.push_back(coefficient);
            }

            void add_constant(const double value)
            {
                constant_ += value;
            }

            [[nodiscard]] const std::vector<VariableId>& variables() const
            {
                return variables_;
            }

            [[nodiscard]] const std::vector<double>& coefficients() const
            {
                return coefficients_;
            }

            [[nodiscard]] double constant() const
            {
                return constant_;
            }

        private:
            std::vector<VariableId> variables_;
            std::vector<double> coefficients_;
            double constant_ = 0.0;
        };

        static_assert(TermSink<RecordingSink>);

        // Appends `2 variable 0 - variable 1 + 3` through the calls the concept names and no other.
        template<typename Sink>
            requires(TermSink<Sink>)
        void append_two_terms_and_a_constant(Sink& sink)
        {
            sink.add_term(VariableId{0}, 2.0);
            sink.add_term(VariableId{1}, -1.0);
            sink.add_constant(3.0);
        }

        TEST(TermSinkTest, CodeBoundedByTheConceptReachesASinkThroughItsTwoCalls)
        {
            RecordingSink sink;

            append_two_terms_and_a_constant(sink);

            EXPECT_EQ(sink.variables(), (std::vector<VariableId>{VariableId{0}, VariableId{1}}));
            EXPECT_EQ(sink.coefficients(), (std::vector<double>{2.0, -1.0}));
            EXPECT_EQ(sink.constant(), 3.0);
        }

    } // namespace
} // namespace hylix
