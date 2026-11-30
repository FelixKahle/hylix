// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What a `Selection` selects keys by, and how it holds it: the concept `KeyPredicate`, and `HeldPredicate<P>`,
/// which holds a predicate so that what holds it can be assigned even where the predicate cannot.
///
/// A `Selection` holds the pattern of `select` or the predicate of `where` and is a view, which the standard asks to
/// be assignable. A lambda with captures can be copied but not assigned. `HeldPredicate` holds such a predicate in a
/// `std::optional` and assigns by destroying the one it holds and copying the other in its place; one that can be
/// assigned it holds as it is, taking no room where it is empty.
///
/// The file uses `attributes.h` of the foundation, and Abseil's checks. `keyed.h` uses it.

#ifndef HYLIX_COLLECTION_HELD_PREDICATE_H_6964A5D0_E966_4B81_826D_0697F912577B
#define HYLIX_COLLECTION_HELD_PREDICATE_H_6964A5D0_E966_4B81_826D_0697F912577B

#include <concepts>
#include <optional>
#include <type_traits>
#include <utility>

#include "absl/log/check.h"

#include "hylix/foundation/attributes.h"

namespace hylix
{
    /// A predicate a `HeldPredicate` holds: an object type that can be copied.
    ///
    /// @tparam P The type of the predicate.
    template<typename P>
    concept HoldablePredicate = std::is_object_v<P> && std::copy_constructible<P>;

    /// What selects the keys of a map: a predicate that can be held, called while `const` with a `const Key&`.
    ///
    /// @tparam P The type of the predicate.
    /// @tparam Key The type of the keys.
    template<typename P, typename Key>
    concept KeyPredicate = HoldablePredicate<P> && std::predicate<const P&, const Key&>;

    /// A predicate held so that its holder can be copied, moved and assigned.
    ///
    /// @tparam P The type of the predicate.
    template<typename P>
        requires(HoldablePredicate<P>)
    class HeldPredicate;

    /// A predicate that can be assigned, held as it is: it takes no room where it is empty.
    ///
    /// @tparam P The type of the predicate.
    template<typename P>
        requires(HoldablePredicate<P> && std::copyable<P>)
    class HeldPredicate<P>
    {
    public:
        /// The predicate `predicate`, held.
        ///
        /// @param predicate The predicate, moved in.
        constexpr explicit HeldPredicate(P predicate)
            : predicate_(std::move(predicate))
        {
        }

        /// The predicate.
        ///
        /// @return The predicate held, valid while this is unchanged.
        [[nodiscard]] constexpr const P& get() const
        {
            return predicate_;
        }

    private:
        /// The predicate.
        HYLIX_NO_UNIQUE_ADDRESS P predicate_;
    };

    /// A predicate that can be copied and not assigned, held in a `std::optional`: assigning destroys the one held
    /// and copies or moves the other in its place.
    ///
    /// @tparam P The type of the predicate.
    /// @invariant A predicate is held, but during an assignment.
    template<typename P>
        requires(HoldablePredicate<P> && !std::copyable<P>)
    class HeldPredicate<P>
    {
    public:
        /// The predicate `predicate`, held.
        ///
        /// @param predicate The predicate, moved in.
        constexpr explicit HeldPredicate(P predicate)
            : predicate_(std::in_place, std::move(predicate))
        {
        }

        /// A copy of the predicate of `other`.
        constexpr HeldPredicate(const HeldPredicate&) = default;

        /// The predicate of `other`, moved.
        constexpr HeldPredicate(HeldPredicate&&) = default;

        /// The predicate of `other`, copied in place of the one held.
        ///
        /// @param other The box copied from.
        /// @return This box.
        constexpr HeldPredicate& operator=(const HeldPredicate& other)
        {
            // Sound: the predicate is read only through `get`, and nothing of the one destroyed is read after; the
            // copy is made from a live predicate of another box, and assigning a box to itself changes nothing.
            if (this != &other)
            {
                predicate_.reset();
                if (other.predicate_.has_value())
                {
                    predicate_.emplace(*other.predicate_);
                }
            }
            return *this;
        }

        /// The predicate of `other`, moved in place of the one held.
        ///
        /// @param other The box moved from.
        /// @return This box.
        constexpr HeldPredicate& operator=(HeldPredicate&& other) noexcept
        {
            // Sound for the reasons of the copy: the one held is destroyed before the other is moved into its place.
            if (this != &other)
            {
                predicate_.reset();
                if (other.predicate_.has_value())
                {
                    predicate_.emplace(std::move(*other.predicate_));
                }
            }
            return *this;
        }

        /// Destroys the predicate held.
        constexpr ~HeldPredicate() = default;

        /// The predicate.
        ///
        /// @return The predicate held, valid while this is unchanged.
        [[nodiscard]] constexpr const P& get() const
        {
            DCHECK(predicate_.has_value()) << "a held predicate should be present outside an assignment";

            return *predicate_;
        }

    private:
        /// The predicate; absent only during an assignment.
        std::optional<P> predicate_;
    };
} // namespace hylix

#endif // HYLIX_COLLECTION_HELD_PREDICATE_H_6964A5D0_E966_4B81_826D_0697F912577B
