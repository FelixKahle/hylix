// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The live variables or constraints of a model, in the order HiGHS holds them: `LiveHandles<H>`, its reader and its
/// iterator, and their names for variables and constraints, `LiveVariables` and `LiveConstraints`.
///
/// The model keeps, per position of HiGHS, the id of the element there. A walk of the live elements is a walk of
/// that column, making the handle of each id as it is read, so it is a random-access, sized and borrowed view of a
/// span, as `model.variables()` and `model.constraints()` lend it. The variable at position `c` is element `c`.
///
/// The file uses `position_iterator.h` and `handle.h` of the collections, `variable.h`, `typed_index.h`,
/// `attributes.h`, and Abseil's checks. The model uses it.

#ifndef HYLIX_MODEL_LIVE_HANDLES_H_555D836B_377C_41BC_BC58_51756E494766
#define HYLIX_MODEL_LIVE_HANDLES_H_555D836B_377C_41BC_BC58_51756E494766

#include <cstddef>
#include <ranges>
#include <span>

#include "absl/log/check.h"

#include "hylix/collection/handle.h"
#include "hylix/collection/position_iterator.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    /// The reader of a walk of the live elements: the handle of the id at each position.
    ///
    /// It holds a view of the model's column of ids by position, so it reads what the model holds when it is read.
    /// Copyable.
    ///
    /// @tparam H The type of the handle: `Variable` or `ConstraintId`.
    template<typename H>
        requires(Handle<H>)
    class LiveHandleReader
    {
    public:
        /// The reader of no element.
        constexpr LiveHandleReader() = default;

        /// The reader of the ids `ids`, by position.
        ///
        /// @param ids The live ids, in the order of their positions, which the reader views.
        constexpr explicit LiveHandleReader(const std::span<const IdOf<H>> ids)
            : ids_(ids)
        {
        }

        /// The handle at `position`.
        ///
        /// @param position The position, from 0.
        /// @return The handle of the id there.
        /// @pre `position` is below the number of live elements.
        [[nodiscard]] constexpr H read(const std::size_t position) const
        {
            DCHECK(position < ids_.size()) << "called `LiveHandleReader::read` at position " << position
                                           << ", past the " << ids_.size() << " live elements";

            return H(ids_[position]);
        }

    private:
        /// The live ids, by position.
        std::span<const IdOf<H>> ids_;
    };

    /// The iterator of a walk of the live elements.
    ///
    /// @tparam H The type of the handle.
    template<typename H>
        requires(Handle<H>)
    using LiveHandlesIterator = PositionIterator<LiveHandleReader<H>>;

    /// The live elements of a model, as handles, in the order HiGHS holds them: element `p` is the element at the
    /// position `p`.
    ///
    /// A random-access, sized and borrowed view: its iterators hold the span they read, not the view. It reads the
    /// model's own column, so it is valid until the model next adds or removes an element of its kind. A default one
    /// is empty. Copyable.
    ///
    /// @tparam H The type of the handle: `Variable` or `ConstraintId`.
    template<typename H>
        requires(Handle<H>)
    class LiveHandles : public std::ranges::view_interface<LiveHandles<H>>
    {
    public:
        /// The view of no element.
        constexpr LiveHandles() = default;

        /// The view of the elements of the ids `ids`.
        ///
        /// @param ids The live ids, in the order of their positions, which the view views.
        constexpr explicit LiveHandles(const std::span<const IdOf<H>> ids)
            : ids_(ids)
        {
        }

        /// The number of live elements.
        ///
        /// @return The number of elements.
        [[nodiscard]] constexpr std::size_t size() const
        {
            return ids_.size();
        }

        /// The iterator at the first element.
        ///
        /// @return The iterator at position 0.
        [[nodiscard]] constexpr LiveHandlesIterator<H> begin() const
        {
            return LiveHandlesIterator<H>(LiveHandleReader<H>(ids_), 0);
        }

        /// The iterator past the last element.
        ///
        /// @return The iterator at the position of the count of elements.
        [[nodiscard]] constexpr LiveHandlesIterator<H> end() const
        {
            return LiveHandlesIterator<H>(LiveHandleReader<H>(ids_), ids_.size());
        }

    private:
        /// The live ids, by position.
        std::span<const IdOf<H>> ids_;
    };

    /// The live variables of a model, in the order HiGHS holds them.
    using LiveVariables = LiveHandles<Variable>;
    /// The iterator of a walk of the live variables.
    using LiveVariablesIterator = LiveHandlesIterator<Variable>;
    /// The live constraints of a model, in the order HiGHS holds them.
    using LiveConstraints = LiveHandles<ConstraintId>;
    /// The iterator of a walk of the live constraints.
    using LiveConstraintsIterator = LiveHandlesIterator<ConstraintId>;
} // namespace hylix

// The standard invites a specialisation of `enable_borrowed_range` for a type of the program, and Doxygen finds it
// only within its namespace.
namespace std::ranges // NOLINT(bugprone-std-namespace-modification)
{
    /// A view of the live elements is a borrowed range: its iterators hold the span they read, not the view.
    template<typename H>
        requires(hylix::Handle<H>)
    inline constexpr bool enable_borrowed_range<hylix::LiveHandles<H>> = true;
} // namespace std::ranges

namespace hylix
{
    static_assert(std::ranges::random_access_range<LiveVariables> && std::ranges::sized_range<LiveVariables>);
    static_assert(std::ranges::random_access_range<LiveConstraints> && std::ranges::sized_range<LiveConstraints>);
    static_assert(std::ranges::borrowed_range<LiveVariables> && std::ranges::borrowed_range<LiveConstraints>);
} // namespace hylix

#endif // HYLIX_MODEL_LIVE_HANDLES_H_555D836B_377C_41BC_BC58_51756E494766
