// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What proves a model has no optimum, as HiGHS gives it: `Ray<H>`, a value per element by id, owned, and its two
/// aliases, `DualRay`, a multiplier per constraint that proves the model infeasible, and `PrimalRay`, a direction per
/// variable along which its objective has no bound; one element of a ray, `RayEntry<H>`, and the walk of a ray,
/// `RayEntries<H>` with its reader and iterator.
///
/// A ray is made by a model, `Model::dual_ray` and `Model::primal_ray`, which copies what HiGHS writes into it, so
/// nothing of HiGHS's is viewed and nothing ends a ray but its own end. It holds a value for each element live when
/// it was made, and none for one removed before or added after.
///
/// The file uses `variable.h`, `typed_index.h`, `attributes.h`, `element_handle.h` and `id_table.h` of the library,
/// `handle.h` and `position_iterator.h` of the collections, and Abseil's checks. The model uses it; `hylix.h` names
/// it.

#ifndef HYLIX_SOLVE_RAY_H_1C6ACF10_DA47_4CCD_8FBB_9E00B79CECC9
#define HYLIX_SOLVE_RAY_H_1C6ACF10_DA47_4CCD_8FBB_9E00B79CECC9

#include <concepts>
#include <cstddef>
#include <ranges>
#include <span>
#include <string_view>
#include <utility>

#include "absl/log/check.h"

#include "hylix/collection/handle.h"
#include "hylix/collection/position_iterator.h"
#include "hylix/expression/variable.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/solve/element_handle.h"
#include "hylix/solve/id_table.h"

namespace hylix
{
    class Model;

    /// One element of a ray: its handle and its value. Plain data.
    ///
    /// @tparam H The type of the handle: `Variable` or `ConstraintId`.
    template<typename H>
        requires(ElementHandle<H>)
    struct RayEntry
    {
        /// The variable or the constraint.
        H handle;
        /// Its value in the ray.
        double value;
    };

    /// The reader of a walk of a ray: the handle and the value at each place. Copyable, four words.
    ///
    /// @tparam H The type of the handle.
    /// @invariant It views two arrays of one length of a ray, which it does not own; the ray must stay alive while the
    ///     reader is read.
    template<typename H>
        requires(ElementHandle<H>)
    class RayEntryReader
    {
    public:
        /// The reader of no element.
        constexpr RayEntryReader() = default;

        /// The reader of `ids` and `values`, by place.
        ///
        /// @param ids The id at each place.
        /// @param values The value at each place.
        /// @pre `ids` and `values` are of one length.
        constexpr RayEntryReader(const std::span<const IdOf<H>> ids, const std::span<const double> values)
            : ids_(ids)
            , values_(values)
        {
            DCHECK(ids.size() == values.size()) << "called `RayEntryReader::RayEntryReader` with " << ids.size()
                                                << " ids and " << values.size() << " values";
        }

        /// The element at `place`.
        ///
        /// @param place The place, from 0.
        /// @return Its handle and its value.
        /// @pre `place` is below the number of elements.
        [[nodiscard]] constexpr RayEntry<H> read(const std::size_t place) const
        {
            DCHECK(place < ids_.size() && place < values_.size())
                << "called `RayEntryReader::read` at place " << place << ", past the " << ids_.size() << " elements";

            return RayEntry<H>{
                .handle = H(ids_[place]),
                .value = values_[place],
            };
        }

    private:
        /// The id at each place.
        std::span<const IdOf<H>> ids_;
        /// The value at each place.
        std::span<const double> values_;
    };

    /// The iterator of a walk of a ray.
    ///
    /// @tparam H The type of the handle.
    template<typename H>
        requires(ElementHandle<H>)
    using RayEntriesIterator = PositionIterator<RayEntryReader<H>>;

    /// The elements of a ray with their values, in the order of their ids.
    ///
    /// A random-access, sized and borrowed view: its iterators hold the spans they read, not the view. It is valid
    /// while the ray it views is alive. A default one is empty. Copyable.
    ///
    /// @tparam H The type of the handle: `Variable` or `ConstraintId`.
    /// @invariant It views two arrays of one length of a ray, which it does not own; the ray must stay alive while the
    ///     view or an iterator of it is read.
    template<typename H>
        requires(ElementHandle<H>)
    class RayEntries : public std::ranges::view_interface<RayEntries<H>>
    {
    public:
        /// The view of no element.
        constexpr RayEntries() = default;

        /// The view of `ids` and `values`, by place.
        ///
        /// @param ids The id at each place.
        /// @param values The value at each place.
        /// @pre `ids` and `values` are of one length.
        constexpr RayEntries(const std::span<const IdOf<H>> ids, const std::span<const double> values)
            : ids_(ids)
            , values_(values)
        {
            DCHECK(ids.size() == values.size())
                << "called `RayEntries::RayEntries` with " << ids.size() << " ids and " << values.size() << " values";
        }

        /// The number of elements.
        ///
        /// @return The number of ids.
        [[nodiscard]] constexpr std::size_t size() const
        {
            return ids_.size();
        }

        /// The iterator at the first element.
        ///
        /// @return The iterator at place 0.
        [[nodiscard]] constexpr RayEntriesIterator<H> begin() const
        {
            return RayEntriesIterator<H>(RayEntryReader<H>(ids_, values_), 0);
        }

        /// The iterator past the last element.
        ///
        /// @return The iterator at the number of elements.
        [[nodiscard]] constexpr RayEntriesIterator<H> end() const
        {
            return RayEntriesIterator<H>(RayEntryReader<H>(ids_, values_), ids_.size());
        }

    private:
        /// The id at each place.
        std::span<const IdOf<H>> ids_;
        /// The value at each place.
        std::span<const double> values_;
    };
} // namespace hylix

// The standard invites a specialisation of `enable_borrowed_range` for a type of the program, and Doxygen finds it
// only within its namespace.
namespace std::ranges // NOLINT(bugprone-std-namespace-modification)
{
    /// A view of a ray is a borrowed range: its iterators hold the spans they read, not the view.
    template<typename H>
        requires(hylix::ElementHandle<H>)
    inline constexpr bool enable_borrowed_range<hylix::RayEntries<H>> = true;
} // namespace std::ranges

namespace hylix
{
    static_assert(std::ranges::random_access_range<RayEntries<Variable>> &&
                  std::ranges::sized_range<RayEntries<Variable>> && std::ranges::borrowed_range<RayEntries<Variable>>);
    static_assert(std::ranges::random_access_range<RayEntries<ConstraintId>> &&
                  std::ranges::sized_range<RayEntries<ConstraintId>> &&
                  std::ranges::borrowed_range<RayEntries<ConstraintId>>);

    /// A ray HiGHS gives for a model with no optimum: a value per element of one kind, by id, owned.
    ///
    /// It holds, beside the values, the ids of the elements live when it was made, in the order they stood. An element
    /// removed after keeps its value here; one removed before or added after has none. It is the caller's own: no
    /// edit, removal or solve of the model changes it. A read by id is `O(log n)` for its `n` elements. Copyable and
    /// movable. What its values mean is said by its aliases, `DualRay` and `PrimalRay`.
    ///
    /// @tparam H The type of the handle: `ConstraintId` for a dual ray, `Variable` for a primal one.
    template<typename H>
        requires(ElementHandle<H>)
    class Ray
    {
    public:
        /// The number of elements it holds a value for: those of its kind live when it was made.
        ///
        /// @return The count.
        [[nodiscard]] std::size_t size() const
        {
            return values_.size();
        }

        /// Whether it holds a value for `handle`: the element was live when the ray was made. Total; `O(log n)`.
        ///
        /// @param handle The variable or the constraint.
        /// @return `true` where it holds one.
        [[nodiscard]] bool has_value(const H handle) const
        {
            return values_.holds(id_of(handle));
        }

        /// The value of `handle` in the ray. `O(log n)`.
        ///
        /// @param handle The variable or the constraint.
        /// @return Its value.
        /// @pre It holds a value for `handle`.
        [[nodiscard]] double operator[](const H handle) const
        {
            DCHECK(has_value(handle)) << "called `" << kName << "::operator[]` with " << handle
                                      << ", which the ray holds no value for";

            return values_[id_of(handle)];
        }

        /// Every element it holds a value for, with its value, in the order of their ids.
        ///
        /// @return A view, valid while the ray is alive.
        [[nodiscard]] RayEntries<H> entries() const HYLIX_LIFETIME_BOUND
        {
            return RayEntries<H>(values_.ids(), values_.values());
        }

    private:
        // A model makes a ray of what HiGHS gives.
        friend class Model;

        /// The name of the alias of this ray, for the message of a failed check.
        static constexpr std::string_view kName = std::same_as<H, ConstraintId> ? "DualRay" : "PrimalRay";

        /// The ray of `values`, by id.
        ///
        /// @param values The value of each element live when it was made.
        explicit Ray(IdTable<IdOf<H>, double> values)
            : values_(std::move(values))
        {
        }

        /// The value of each element live when it was made, by id.
        IdTable<IdOf<H>, double> values_;
    };

    /// A proof that a model is infeasible, Farkas's: a multiplier per constraint, by id.
    ///
    /// Summed with its multipliers, the rows of the model give a row whose value, each variable within its bounds,
    /// cannot meet the bounds the multipliers give the sum. The signs are those of the duals of a minimised model,
    /// whatever the model's sense: a multiplier is not negative on a constraint whose lower bound the proof uses,
    /// and not positive on one whose upper bound it uses. For `x + y >= 4` and `x + y <= 2` HiGHS gives `1` and `-1`:
    /// the sum `0 >= 2`. The scale is HiGHS's.
    using DualRay = Ray<ConstraintId>;

    /// A direction along which a model's objective has no bound: a value per variable, by id.
    ///
    /// A step along it from a feasible point keeps every bound and every row, and improves the objective in the
    /// model's own sense without end. For minimising `-x` within `x - y <= 1`, `x, y >= 0`, HiGHS gives `1` and `1`.
    /// The scale is HiGHS's.
    using PrimalRay = Ray<Variable>;
} // namespace hylix

#endif // HYLIX_SOLVE_RAY_H_1C6ACF10_DA47_4CCD_8FBB_9E00B79CECC9
