// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The sink a model appends a row's expression into before it checks and merges it: `RowBuffer`, and what it
/// holds per term, `BufferedTerm`.
///
/// `Model::add_constraint` clears its buffer, appends the constraint's expression into it, and hands it to the
/// compiled half, which checks the merged row once with the model's own name in each message. So the buffer checks
/// nothing as it receives, and a term in it may hold any number; that is why it is not a `LinExpr`, whose terms are
/// checked, and holds no `Term`. It is cleared and refilled per row and keeps its capacity, so that once it has grown
/// a row costs no allocation.
///
/// The file uses `typed_index.h` and `term_sink.h` of the library and `attributes.h`. The model holds one.

#ifndef HYLIX_MODEL_ROW_BUFFER_H_1634F444_75FE_4111_A53F_8E1F58B8272D
#define HYLIX_MODEL_ROW_BUFFER_H_1634F444_75FE_4111_A53F_8E1F58B8272D

#include <cstddef>
#include <span>
#include <vector>

#include "absl/log/check.h"

#include "hylix/expression/term_sink.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    /// A term as an expression appended it, unchecked: a variable and a coefficient that may be any number. Plain
    /// data.
    struct BufferedTerm
    {
        /// The id of the variable.
        VariableId variable;
        /// The coefficient, as appended: not checked, so it may be infinite or NaN.
        double coefficient;
    };

    /// How far a row buffer was filled: its count of terms and its constant then, which `RowBuffer::restore` takes it
    /// back to. Plain data.
    struct RowMark
    {
        /// The count of terms.
        std::size_t term_count;
        /// The constant.
        double constant;
    };

    /// The terms and the constant an expression appends, kept as received: a sink that checks nothing and merges
    /// nothing.
    ///
    /// Appending is `O(1)` amortised, and allocates nothing within the capacity, which `clear` keeps. Copyable and
    /// movable; a buffer that was moved from holds terms and a constant of no meaning, and may be cleared, destroyed
    /// or assigned to.
    class RowBuffer
    {
    public:
        /// The empty buffer: no term, and the constant zero.
        RowBuffer() = default;

        /// Keeps a term, unchecked.
        ///
        /// @param variable The id of the variable.
        /// @param coefficient The coefficient, which may be any number.
        void add_term(const VariableId variable, const double coefficient)
        {
            terms_.push_back(BufferedTerm{
                .variable = variable,
                .coefficient = coefficient,
            });
        }

        /// Adds a part of the constant, unchecked.
        ///
        /// @param value The part of the constant, which may be any number.
        void add_constant(const double value)
        {
            constant_ += value;
        }

        /// Removes every term and sets the constant to zero, and keeps the capacity.
        void clear()
        {
            terms_.clear();
            constant_ = 0.0;
        }

        /// How far the buffer is filled now, for `restore`.
        ///
        /// @return The count of its terms and its constant.
        [[nodiscard]] RowMark mark() const
        {
            return RowMark{
                .term_count = terms_.size(),
                .constant = constant_,
            };
        }

        /// Takes the buffer back to `mark`: the terms received after it dropped, and the constant as it was. The
        /// capacity is kept.
        ///
        /// @param mark How far the buffer was filled.
        /// @pre `mark` holds no more terms than the buffer.
        void restore(const RowMark mark)
        {
            DCHECK(mark.term_count <= terms_.size()) << "called `RowBuffer::restore` with a mark of " << mark.term_count
                                                     << " terms, past the " << terms_.size() << " held";

            terms_.resize(mark.term_count);
            constant_ = mark.constant;
        }

        /// The terms, in the order they were received.
        ///
        /// @return A view of the terms, valid until the buffer is next changed.
        [[nodiscard]] std::span<const BufferedTerm> terms() const HYLIX_LIFETIME_BOUND
        {
            return terms_;
        }

        /// The constant: the sum of the parts received.
        ///
        /// @return The constant, which may be any number.
        [[nodiscard]] double constant() const
        {
            return constant_;
        }

    private:
        /// The terms, in the order received.
        std::vector<BufferedTerm> terms_;
        /// The sum of the parts of the constant received.
        double constant_ = 0.0;
    };

    static_assert(TermSink<RowBuffer>);
} // namespace hylix

#endif // HYLIX_MODEL_ROW_BUFFER_H_1634F444_75FE_4111_A53F_8E1F58B8272D
