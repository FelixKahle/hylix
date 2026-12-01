// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <concepts>
#include <cstddef>

#include "gtest/gtest.h"

#include "hylix/collection/handle.h"
#include "hylix/expression/lin_expr.h"
#include "hylix/expression/literal.h"
#include "hylix/expression/term.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    // The types below each break one clause of `Handle` and keep the others, so that each clause is held by a case of
    // its own. Their members are declared and not defined: only the concept asks for them. They stand outside the
    // anonymous namespace, where a member that is declared and never used is no warning.

    // Gives an id back, and cannot be made from one.
    class UnmadeHandle
    {
    public:
        [[nodiscard]] VariableId id() const;
    };

    // Made from an id, and gives back a number that is no id.
    class NumberedHandle
    {
    public:
        explicit NumberedHandle(VariableId id);
        [[nodiscard]] std::size_t id() const;
    };

    // Made from an id and gives it back, and cannot be copied.
    class UncopiedHandle
    {
    public:
        explicit UncopiedHandle(VariableId id);
        UncopiedHandle(const UncopiedHandle&) = delete;
        UncopiedHandle& operator=(const UncopiedHandle&) = delete;
        [[nodiscard]] VariableId id() const;
    };

    namespace
    {

        static_assert(Handle<Variable> && Handle<BinaryVariable> && Handle<ConstraintId> && Handle<VariableId>);
        static_assert(std::same_as<IdOf<Variable>, VariableId>);
        static_assert(std::same_as<IdOf<BinaryVariable>, VariableId>);
        static_assert(std::same_as<IdOf<ConstraintId>, ConstraintId>);

        // A literal is made from a binary variable, a term from an id and a coefficient, and an owning expression
        // from neither: none is a handle.
        static_assert(!Handle<Literal> && !Handle<Term> && !Handle<LinExpr>);
        static_assert(!Handle<std::size_t> && !Handle<int>);
        static_assert(!Handle<UnmadeHandle> && !Handle<NumberedHandle> && !Handle<UncopiedHandle>);

        static_assert(id_of(ConstraintId{3}) == ConstraintId{3});
        static_assert(id_of(Variable(VariableId{4})) == VariableId{4});
        static_assert(id_of(BinaryVariable(VariableId{5})) == VariableId{5});

        TEST(HandleTest, AHandleGivesBackTheIdItWasMadeFrom)
        {
            EXPECT_EQ(id_of(Variable(VariableId{7})), VariableId{7});
            EXPECT_EQ(id_of(BinaryVariable(VariableId{0})), VariableId{0});
            EXPECT_EQ(id_of(ConstraintId{2}), ConstraintId{2});
            EXPECT_EQ(id_of(Variable()), VariableId{});
        }

    } // namespace
} // namespace hylix
