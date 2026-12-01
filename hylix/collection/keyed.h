// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// A map from keys to variables or constraints, in the order the keys were given: `Keyed<H, Key>`; its iterator
/// `KeyedIterator`; the walk of its keys and handles, `KeyedEntries` of `KeyedEntry`; and the walk of the handles whose
/// keys match a pattern or satisfy a predicate, `Selection`.
///
/// `model.add_variables(routes)` adds one variable per route and gives a `Keyed<Variable, Route>`: `ship[route]` is
/// the variable of a route. A map stores no handle: it is the first id of its block, the keys in the order given, and
/// a hash table from key to place, so the handle of the key at place `p` is that of the id `first + p`. Everything it
/// walks, it walks in the order of the keys, never in the order of the hash table, so that a sum over it gives rows
/// whose terms stand in the same order on every run. A key in parts is selected by a pattern,
/// `open.select(depot, kAll)`, any key by a predicate, `ship.where(is_long_haul)`. Where the handle is an expression
/// a map is summed by the free `sum`, and weighted by `dot(cost_of, ship)`, the coefficient of each handle a function
/// of its key, which this file adds to the free `dot`.
///
/// The file uses `handle.h`, `extents.h`, `key_pattern.h`, `keyed_readers.h`, `held_predicate.h` and
/// `position_iterator.h` of the collections, `id_block.h`, `typed_index.h`, `number.h` and `attributes.h` of the
/// foundation, `weighted_sum.h`, `linear_expression.h` and `variable.h` of the expressions, Abseil's hash table and
/// hashing, and its checks. `collections.h` names its aliases, and the model's `add_variables`, `add_binaries` and
/// `add_constraints_by_key` give one.

#ifndef HYLIX_COLLECTION_KEYED_H_24E1EE75_8D56_4725_BCA3_560E0C173106
#define HYLIX_COLLECTION_KEYED_H_24E1EE75_8D56_4725_BCA3_560E0C173106

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "absl/container/flat_hash_map.h"
#include "absl/hash/hash.h"
#include "absl/log/check.h"

#include "hylix/collection/extents.h"
#include "hylix/collection/handle.h"
#include "hylix/collection/held_predicate.h"
#include "hylix/collection/key_pattern.h"
#include "hylix/collection/keyed_readers.h"
#include "hylix/collection/position_iterator.h"
#include "hylix/expression/linear_expression.h"
#include "hylix/expression/variable.h"
#include "hylix/expression/weighted_sum.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/id_block.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/typed_index.h"

namespace hylix
{
    /// A key of a map of handles: copyable, equality comparable, hashed by `absl::Hash`, and no pointer. A
    /// `std::tuple`, a `std::pair`, a `std::string`, an integer and a struct with `AbslHashValue` all are.
    ///
    /// A pointer is refused: it hashes and compares by its address, so two equal texts at two addresses, a
    /// `const char*` key and the literal it is looked up by, would be two keys.
    ///
    /// @tparam Key The type of the key.
    template<typename Key>
    concept MapKey =
        !std::is_pointer_v<Key> && std::copyable<Key> && std::equality_comparable<Key> && requires(const Key& key) {
            { absl::Hash<Key>{}(key) } -> std::same_as<std::size_t>;
        };

    /// What a map of keys of type `Key` looks a key up by: what its table's hash and equality take beside a `Key`,
    /// and its `find` and `contains` with them. That is a `Key`, or what converts to one; and, where Abseil's hash and
    /// equality of the key are transparent, as those of `std::string` are, a `std::string_view` or a string literal
    /// too, looked up without making a `Key`.
    ///
    /// @tparam K The type of what is looked up.
    /// @tparam Key The type of the keys of the map.
    template<typename K, typename Key>
    concept LookupKey = MapKey<Key> &&
        requires(const absl::flat_hash_map<Key, std::size_t>& table, const K& key, const Key& stored,
                 const typename absl::flat_hash_map<Key, std::size_t>::hasher& hash,
                 const typename absl::flat_hash_map<Key, std::size_t>::key_equal& equal) {
            { hash(key) } -> std::convertible_to<std::size_t>;
            { equal(stored, key) } -> std::convertible_to<bool>;
            { table.find(key) } -> std::same_as<typename absl::flat_hash_map<Key, std::size_t>::const_iterator>;
            { table.contains(key) } -> std::same_as<bool>;
        };

    /// A key and its handle: what a walk of `entries()` gives, for the loop that needs both.
    ///
    /// @tparam H The type of the handle.
    /// @tparam Key The type of the key.
    template<typename H, typename Key>
        requires(Handle<H> && std::copyable<Key>)
    struct KeyedEntry
    {
        /// The key, as the map holds it; valid while the map lives and is not assigned to.
        const Key& key;
        /// The handle of the key.
        H handle;
    };

    /// The iterator of a map: it stands at a place and reads the handle there.
    ///
    /// @tparam H The type of the handle.
    template<typename H>
        requires(Handle<H>)
    using KeyedIterator = PositionIterator<KeyedHandleReader<H>>;

    /// The iterator of the entries of a map: it stands at a place and reads the key and the handle there.
    ///
    /// @tparam H The type of the handle.
    /// @tparam Key The type of the key.
    template<typename H, typename Key>
        requires(Handle<H> && MapKey<Key>)
    using KeyedEntriesIterator = PositionIterator<KeyedEntryReader<H, Key>>;

    template<typename H, typename Key>
        requires(Handle<H> && MapKey<Key>)
    class Keyed;

    template<typename H, typename Key, typename Matcher>
        requires(Handle<H> && MapKey<Key> && KeyPredicate<Matcher, Key>)
    class Selection;

    /// The walk of the keys and the handles of a map, in the order of the keys.
    ///
    /// It views the map's keys, so it is valid while the map lives and is not assigned to. A random-access, sized and
    /// borrowed view: its iterators view the map's keys, not this view.
    ///
    /// @tparam H The type of the handle.
    /// @tparam Key The type of the key.
    /// @invariant The keys viewed are those of a map that outlives every use of the walk and its iterators.
    template<typename H, typename Key>
        requires(Handle<H> && MapKey<Key>)
    class KeyedEntries : public std::ranges::view_interface<KeyedEntries<H, Key>>
    {
    public:
        /// The walk of no entry.
        constexpr KeyedEntries() = default;

        /// The number of entries.
        ///
        /// @return The number of keys.
        [[nodiscard]] constexpr std::size_t size() const
        {
            return keys_.size();
        }

        /// The iterator at the first entry.
        ///
        /// @return The iterator at place 0.
        [[nodiscard]] constexpr KeyedEntriesIterator<H, Key> begin() const
        {
            return KeyedEntriesIterator<H, Key>(KeyedEntryReader<H, Key>(keys_, first_), 0);
        }

        /// The iterator past the last entry.
        ///
        /// @return The iterator at the place `size()`.
        [[nodiscard]] constexpr KeyedEntriesIterator<H, Key> end() const
        {
            return KeyedEntriesIterator<H, Key>(KeyedEntryReader<H, Key>(keys_, first_), keys_.size());
        }

    private:
        friend class Keyed<H, Key>;

        /// The walk of the keys `keys`, whose first has the id `first`.
        ///
        /// @param keys The keys, in the order of their places.
        /// @param first The id of the first place.
        constexpr KeyedEntries(const std::span<const Key> keys, const IdOf<H> first)
            : keys_(keys)
            , first_(first)
        {
        }

        /// The keys, in the order of their places.
        std::span<const Key> keys_;
        /// The id of the first place.
        IdOf<H> first_;
    };

    /// The iterator of a selection: it stands at the place of a key that matches, or past the last key, and reads the
    /// handle there.
    ///
    /// It is a forward iterator ended by `std::default_sentinel`, whose element is made when it is read. It views the
    /// map's keys and reads the matcher where its selection holds it, so it is valid while the selection lives and is
    /// not assigned to; moving it walks the keys to the next that matches. A default iterator holds no key and equals
    /// the sentinel.
    ///
    /// @tparam H The type of the handle.
    /// @tparam Key The type of the key.
    /// @tparam Matcher The type of the pattern or predicate.
    /// @invariant The place is at most the number of keys, and the key there, where there is one, matches. The
    ///     matcher pointed to, never null where there is a key, is owned by the selection that made the iterator,
    ///     which outlives the iterator and is not assigned to while it is in use.
    template<typename H, typename Key, typename Matcher>
        requires(Handle<H> && MapKey<Key> && KeyPredicate<Matcher, Key>)
    class SelectionIterator
    {
    public:
        /// The concept the iterator models: `std::forward_iterator`.
        using iterator_concept = std::forward_iterator_tag;
        /// The category of the iterator to code written before C++20: an input iterator, since reading one gives a
        /// value and not a reference.
        using iterator_category = std::input_iterator_tag;
        /// The type of an element.
        using value_type = H;
        /// The type of the distance between two iterators.
        using difference_type = std::ptrdiff_t;

        /// The iterator of no key, which equals the sentinel.
        constexpr SelectionIterator() = default;

        /// The handle of the key the iterator stands at.
        ///
        /// @return The handle of the id `first + place`.
        /// @pre The iterator stands at a key, not past the last.
        [[nodiscard]] constexpr H operator*() const
        {
            DCHECK(place_ < keys_.size()) << "called `SelectionIterator::operator*` at place " << place_
                                          << ", past the last of " << keys_.size() << " keys";

            return H(IdOf<H>{first_.value() + place_});
        }

        /// Moves the iterator to the next key that matches, or past the last key.
        ///
        /// @return This iterator.
        /// @pre The iterator stands at a key, not past the last.
        constexpr SelectionIterator& operator++()
        {
            DCHECK(place_ < keys_.size()) << "called `SelectionIterator::operator++` at place " << place_
                                          << ", past the last of " << keys_.size() << " keys";

            ++place_;
            skip_to_match();
            return *this;
        }

        /// Moves the iterator to the next key that matches, or past the last key.
        ///
        /// @return The iterator as it stood before.
        /// @pre The iterator stands at a key, not past the last.
        constexpr SelectionIterator operator++(int)
        {
            SelectionIterator before = *this;
            ++*this;
            return before;
        }

        /// Whether two iterators of one selection stand at one place.
        ///
        /// @param first The one iterator.
        /// @param second The other iterator.
        /// @return `true` where their places are equal.
        [[nodiscard]] friend constexpr bool operator==(const SelectionIterator& first, const SelectionIterator& second)
        {
            return first.place_ == second.place_;
        }

        /// Whether the iterator stands past the last key.
        ///
        /// @param iterator The iterator.
        /// @return `true` where it stands past the last key.
        [[nodiscard]] friend constexpr bool operator==(const SelectionIterator& iterator,
                                                       std::default_sentinel_t /*end*/)
        {
            return iterator.place_ == iterator.keys_.size();
        }

    private:
        friend class Selection<H, Key, Matcher>;

        /// The iterator at the first key that `matcher` matches, or past the last key.
        ///
        /// @param keys The keys, in the order of their places, which the iterator views.
        /// @param first The id of the first place.
        /// @param matcher The matcher, which the iterator reads where it stands.
        constexpr SelectionIterator(const std::span<const Key> keys, const IdOf<H> first, const Matcher& matcher)
            : keys_(keys)
            , first_(first)
            , matcher_(&matcher)
        {
            skip_to_match();
        }

        /// Moves the place to the first key from it on that matches, or past the last key. `O(n)` for the `n` keys
        /// it passes.
        constexpr void skip_to_match()
        {
            DCHECK(matcher_ != nullptr) << "a selection iterator that walks keys should read a matcher";

            const std::span<const Key> rest = keys_.subspan(place_);
            const auto found = std::ranges::find_if(rest, [this](const Key& key)
            {
                return (*matcher_)(key);
            });
            // Exact: the match lies at or after the start of `rest`.
            place_ += static_cast<std::size_t>(found - rest.begin());
        }

        /// The keys of the map, in the order of their places.
        std::span<const Key> keys_;
        /// The id of the first place.
        IdOf<H> first_;
        /// The matcher of the selection; null for a default iterator alone.
        const Matcher* matcher_ = nullptr;
        /// The place the iterator stands at.
        std::size_t place_ = 0;
    };

    /// The handles of a map whose keys match, in the order of the keys: what `select` and `where` give.
    ///
    /// It holds the pattern or the predicate once, and its iterators read it there, so no iterator copies it; a
    /// predicate that cannot be assigned, a lambda with captures, is held so that the selection still can be. A
    /// forward view ended by `std::default_sentinel`, walkable while `const`, and not borrowed: its iterators read
    /// what it holds. It is not sized. Each walk is one pass over all the keys, `O(n)` for a map of `n` keys whatever
    /// the number selected: a model that selects along one dimension in an inner loop is better served by a `Grid`,
    /// or by a map per dimension.
    ///
    /// @tparam H The type of the handle.
    /// @tparam Key The type of the key.
    /// @tparam Matcher The type of the pattern or predicate.
    /// @invariant The keys viewed are those of a map that outlives every use of the selection and its iterators.
    template<typename H, typename Key, typename Matcher>
        requires(Handle<H> && MapKey<Key> && KeyPredicate<Matcher, Key>)
    class Selection : public std::ranges::view_interface<Selection<H, Key, Matcher>>
    {
    public:
        /// The iterator at the first key that matches, or past the last key where none does. `O(n)`.
        ///
        /// @return The iterator, valid while this selection lives and is not assigned to.
        [[nodiscard]] constexpr SelectionIterator<H, Key, Matcher> begin() const HYLIX_LIFETIME_BOUND
        {
            return SelectionIterator<H, Key, Matcher>(keys_, first_, matcher_.get());
        }

        /// The end of the walk.
        ///
        /// @return `std::default_sentinel`.
        [[nodiscard]] constexpr std::default_sentinel_t end() const
        {
            return std::default_sentinel;
        }

    private:
        friend class Keyed<H, Key>;

        /// The selection of the keys `keys` that `matcher` matches, whose first has the id `first`.
        ///
        /// @param keys The keys, in the order of their places.
        /// @param first The id of the first place.
        /// @param matcher The pattern or predicate, held by value.
        constexpr Selection(const std::span<const Key> keys, const IdOf<H> first, Matcher matcher)
            : keys_(keys)
            , first_(first)
            , matcher_(std::move(matcher))
        {
        }

        /// The keys of the map, in the order of their places.
        std::span<const Key> keys_;
        /// The id of the first place.
        IdOf<H> first_;
        /// The pattern or predicate; it takes no room where it holds nothing.
        HYLIX_NO_UNIQUE_ADDRESS HeldPredicate<Matcher> matcher_;
    };

    /// A map from keys to handles of consecutive ids, in the order the keys were given: the variables
    /// `model.add_variables(keys)` adds, each found by its key.
    ///
    /// A map stores no handle. It is the first id of its block, the keys in the order given, a `std::vector`, and an
    /// `absl::flat_hash_map` from key to place; a key is held twice. The handle of the key at place `p` is that of the
    /// id `first + p`. Everything it walks, its handles, its keys, its entries and its selections, it walks in the
    /// order of the keys, never in that of the hash table, whose order Abseil seeds per process. A lookup is one hash.
    /// Its keys and handles do not change after it is made; the map itself can be copied, moved and assigned. A map
    /// moved from is empty, equal to one made by default. It is a random-access and sized range of its handles, and
    /// not borrowed: it owns its keys. A default-made map is empty.
    ///
    /// **What it lends borrows from it.** `keys()`, `entries()`, `select(…)` and `where(…)`, and `dot(cost_of, map)`,
    /// view the map's own storage, so each is marked `HYLIX_LIFETIME_BOUND`, and each is deleted for an rvalue map, so
    /// that it cannot be taken from a temporary. The mark sees one step: Clang warns at `return map.keys();` and
    /// `return dot(cost_of, map);` of a local map, and not at `return dot(cost_of, map) + x;`, where an operator takes
    /// the sum as a value, nor where a selection is handed on, `return at_least_one(map.select(depot, kAll));`.
    ///
    /// Where the handle is an expression, a `Variable` or a `BinaryVariable`, a map is summed by the free `sum`, of
    /// the map or of a selection, and weighted by the free `dot`; a map of constraints is neither.
    ///
    /// @tparam H The type of the handle: `Variable`, `BinaryVariable`, `ConstraintId`.
    /// @tparam Key The type of the key.
    /// @invariant The keys are distinct; the table maps each to its place among them.
    template<typename H, typename Key>
        requires(Handle<H> && MapKey<Key>)
    class Keyed
    {
    public:
        /// The empty map.
        Keyed() = default;

        /// The map of each key of `keys`, in their order, to the handle of the id of `block` at its place.
        ///
        /// Making one puts the keys into a vector, moving them where `keys` is a container given as an rvalue and
        /// copying them otherwise, and copies each into the table: one allocation each for the vector and the table
        /// where `keys` is a sized range, a few more where the vector grows otherwise, and whatever a copy of a key
        /// allocates; `O(n)` hashes for `n` keys. The keys are walked once.
        ///
        /// @tparam Keys The type of the range of keys.
        /// @param block The block of ids, one per key.
        /// @param keys The keys, each converted to a `Key`.
        /// @pre `block.size()` equals the number of keys.
        /// @pre The keys are distinct.
        template<typename Keys>
            requires(std::ranges::forward_range<Keys> && std::convertible_to<std::ranges::range_reference_t<Keys>, Key>)
        Keyed(const IdBlock<IdOf<H>> block, Keys&& keys)
            : first_(block.first())
        {
            if constexpr (std::ranges::sized_range<Keys>)
            {
                keys_.reserve(std::ranges::size(keys));
            }
            for (auto&& key : keys)
            {
                // An rvalue that owns its keys gives them up; a view or an lvalue is copied from.
                if constexpr (!std::is_lvalue_reference_v<Keys> && !std::ranges::view<std::remove_cvref_t<Keys>>)
                {
                    keys_.emplace_back(std::move(key));
                }
                else
                {
                    keys_.emplace_back(std::forward<decltype(key)>(key));
                }
            }
            DCHECK(block.size() == keys_.size())
                << "called `Keyed::Keyed` with a block of " << block.size() << " ids and " << keys_.size() << " keys";

            places_.reserve(keys_.size());
            for (std::size_t place = 0; const Key& key : keys_)
            {
                const auto [found, inserted] = places_.try_emplace(key, place);
                DCHECK(inserted) << "called `Keyed::Keyed` with the key at place " << place
                                 << " equal to the key at place " << found->second;
                ++place;
            }
        }

        /// A copy of `other`: its first id, its keys and its table.
        ///
        /// @param other The map copied.
        Keyed(const Keyed& other) = default;

        /// The map of `other`, which is left empty, equal to a map made by default.
        ///
        /// @param other The map moved from.
        Keyed(Keyed&& other) noexcept
            : first_(std::exchange(other.first_, IdOf<H>{}))
            , keys_(std::exchange(other.keys_, {}))
            , places_(std::exchange(other.places_, {}))
        {
        }

        /// Makes this map a copy of `other`.
        ///
        /// @param other The map copied.
        /// @return This map.
        Keyed& operator=(const Keyed& other) = default;

        /// Makes this map that of `other`, which is left empty, equal to a map made by default; a move of a map to
        /// itself changes nothing.
        ///
        /// @param other The map moved from.
        /// @return This map.
        Keyed& operator=(Keyed&& other) noexcept
        {
            // Abseil's table may not be read after a move, so the source is given an empty one in its place.
            if (this != &other)
            {
                first_ = std::exchange(other.first_, IdOf<H>{});
                keys_ = std::exchange(other.keys_, {});
                places_ = std::exchange(other.places_, {});
            }
            return *this;
        }

        /// Destroys the map.
        ~Keyed() = default;

        /// The handle of `key`. One hash.
        ///
        /// It takes whatever the table looks up: a `Key`, or a `std::string_view` or a literal against `std::string`
        /// keys, looked up without making a `Key`.
        ///
        /// @tparam K The type of what is looked up.
        /// @param key The key.
        /// @return The handle of the id at the key's place.
        /// @pre `key` is one of the map's keys; in a build without assertions any other is undefined behaviour.
        template<typename K = Key>
            requires(LookupKey<K, Key>)
        [[nodiscard]] H operator[](const K& key) const
        {
            const auto found = places_.find(key);
            DCHECK(found != places_.end())
                << "called `Keyed::operator[]` with a key that is none of the map's " << keys_.size() << " keys";

            return handle_at(found->second);
        }

        /// The handle of the key made from `parts`, for a key in parts: `open[depot, customer]` is
        /// `open[Key{depot, customer}]`. One hash.
        ///
        /// A key that is itself one value is looked up by `operator[](key)`; this form takes two or more parts.
        ///
        /// @tparam Parts The types of the parts.
        /// @param parts The parts, from which `Key{parts...}` is made.
        /// @return The handle of the id at the key's place.
        /// @pre The key made is one of the map's keys; in a build without assertions any other is undefined
        ///     behaviour.
        template<typename... Parts>
            requires(TupleLike<Key> && sizeof...(Parts) >= 2 &&
                     requires(Parts&&... parts) { Key{std::forward<Parts>(parts)...}; })
        [[nodiscard]] H operator[](Parts&&... parts) const
        {
            return (*this)[Key{std::forward<Parts>(parts)...}];
        }

        /// The handle of `key`, where it is one of the map's. One hash.
        ///
        /// @tparam K The type of what is looked up.
        /// @param key The key.
        /// @return The handle of the id at the key's place; absent where `key` is none of the map's keys.
        template<typename K = Key>
            requires(LookupKey<K, Key>)
        [[nodiscard]] std::optional<H> find(const K& key) const
        {
            const auto found = places_.find(key);
            if (found == places_.end())
            {
                return std::nullopt;
            }
            return handle_at(found->second);
        }

        /// Whether `key` is one of the map's keys. One hash.
        ///
        /// @tparam K The type of what is looked up.
        /// @param key The key.
        /// @return `true` where the map has the key.
        template<typename K = Key>
            requires(LookupKey<K, Key>)
        [[nodiscard]] bool contains(const K& key) const
        {
            return places_.contains(key);
        }

        /// The number of keys.
        ///
        /// @return The number of keys, and of handles.
        [[nodiscard]] std::size_t size() const
        {
            return keys_.size();
        }

        /// Whether the map has no key.
        ///
        /// @return `true` where it has none.
        [[nodiscard]] bool empty() const
        {
            return keys_.empty();
        }

        /// The iterator at the handle of the first key.
        ///
        /// @return The iterator at place 0.
        [[nodiscard]] KeyedIterator<H> begin() const
        {
            return KeyedIterator<H>(KeyedHandleReader<H>(first_, keys_.size()), 0);
        }

        /// The iterator past the handle of the last key.
        ///
        /// @return The iterator at the place `size()`.
        [[nodiscard]] KeyedIterator<H> end() const
        {
            return KeyedIterator<H>(KeyedHandleReader<H>(first_, keys_.size()), keys_.size());
        }

        /// The keys, in the order they were given.
        ///
        /// @return A view of the map's keys, valid while the map lives and is not assigned to.
        [[nodiscard]] std::span<const Key> keys() const& HYLIX_LIFETIME_BOUND
        {
            return keys_;
        }

        /// No keys of a temporary map, which would dangle.
        void keys() const&& = delete;

        /// The key and the handle of each place, in the order of the keys.
        ///
        /// @return A view of the map's keys and its handles, valid while the map lives and is not assigned to.
        [[nodiscard]] KeyedEntries<H, Key> entries() const& HYLIX_LIFETIME_BOUND
        {
            return KeyedEntries<H, Key>(keys_, first_);
        }

        /// No entries of a temporary map, which would dangle.
        void entries() const&& = delete;

        /// The handles whose keys match the patterns, one per element of the key, each a value to equal or `kAll`:
        /// `open.select(depot, kAll)`, the variables of one depot.
        ///
        /// An integer pattern is compared with an integer element by value, whatever their signs. Each walk of the
        /// selection is one pass over all the keys, `O(n)`.
        ///
        /// @tparam Patterns The types of the patterns.
        /// @param patterns The pattern of each element of the key, in order, each held by value.
        /// @return The selection, a forward view of the map's keys, valid while the map lives.
        template<typename... Patterns>
            requires(KeyPatternOf<Key, std::decay_t<Patterns>...>)
        [[nodiscard]] Selection<H, Key, KeyPattern<Key, std::decay_t<Patterns>...>>
        select(Patterns&&... patterns) const& HYLIX_LIFETIME_BOUND
        {
            using Pattern = KeyPattern<Key, std::decay_t<Patterns>...>;
            return Selection<H, Key, Pattern>(keys_, first_, Pattern(std::forward<Patterns>(patterns)...));
        }

        /// No selection of a temporary map, which would dangle.
        template<typename... Patterns>
            requires(KeyPatternOf<Key, std::decay_t<Patterns>...>)
        void select(Patterns&&... patterns) const&& = delete;

        /// The handles whose keys satisfy `predicate`, in the order of the keys: `ship.where(is_long_haul)`.
        ///
        /// Each walk of the selection is one pass over all the keys, `O(n)`.
        ///
        /// @tparam P The type of the predicate.
        /// @param predicate What a key must satisfy, called while `const` with a `const Key&`; held by value.
        /// @return The selection, a forward view of the map's keys, valid while the map lives.
        template<typename P>
            requires(KeyPredicate<std::decay_t<P>, Key>)
        [[nodiscard]] Selection<H, Key, std::decay_t<P>> where(P&& predicate) const& HYLIX_LIFETIME_BOUND
        {
            return Selection<H, Key, std::decay_t<P>>(keys_, first_, std::decay_t<P>(std::forward<P>(predicate)));
        }

        /// No selection of a temporary map, which would dangle.
        template<typename P>
            requires(KeyPredicate<std::decay_t<P>, Key>)
        void where(P&& predicate) const&& = delete;

    private:
        /// The handle at `place`.
        ///
        /// @param place The place, from 0.
        /// @return The handle of the id `first + place`.
        /// @pre `place` is below the number of keys.
        [[nodiscard]] H handle_at(const std::size_t place) const
        {
            DCHECK(place < keys_.size()) << "called `Keyed::handle_at` at place " << place << ", past a map of "
                                         << keys_.size() << " keys";

            return H(IdOf<H>{first_.value() + place});
        }

        /// The id of the first place; the default id for a default-made map.
        IdOf<H> first_;
        /// The keys, in the order given: the order of every walk.
        std::vector<Key> keys_;
        /// The place of each key among `keys_`.
        absl::flat_hash_map<Key, std::size_t> places_;
    };

    /// What gives the coefficient of each handle of a map from its key: a function that can be held, called while
    /// `const` with a `const Key&`, that gives a number.
    ///
    /// @tparam F The type of the function.
    /// @tparam Key The type of the keys.
    template<typename F, typename Key>
    concept KeyCoefficient =
        std::is_object_v<F> && std::copy_constructible<F> && std::regular_invocable<const F&, const Key&> &&
        Scalar<std::remove_cvref_t<std::invoke_result_t<const F&, const Key&>>>;

    /// The lazy sum of each handle of a map times the number `coefficient_of` gives for its key:
    /// `dot(cost_of_route, ship)`.
    ///
    /// It is `dot` of the keys seen through `coefficient_of` and of the handles, in the order of the keys; it views
    /// the map, which must outlive the sum, and holds the function by value. `coefficient_of` is called once per key
    /// at each appending, and once more per key at the making in a build with assertions, which checks every number
    /// is finite. It is told from the `dot` of two ranges by its first argument, a function of the map's key.
    ///
    /// @tparam F The type of the function, as a forwarding reference deduces it.
    /// @tparam H The type of the handle: an expression.
    /// @tparam Key The type of the key.
    /// @param coefficient_of A function from a `const Key&` to a number, called while `const`; held by value.
    /// @param map The map, which must outlive the sum.
    /// @return The weighted sum.
    /// @pre Every number `coefficient_of` gives is finite.
    template<typename F, typename H, typename Key>
        requires(LinearExpression<H> && MapKey<Key> && KeyCoefficient<std::decay_t<F>, Key>)
    [[nodiscard]] auto dot(F&& coefficient_of, const Keyed<H, Key>& map HYLIX_LIFETIME_BOUND)
    {
        return dot(map.keys() | std::views::transform(std::decay_t<F>(std::forward<F>(coefficient_of))), map);
    }

    /// No weighted sum of a temporary map, which would dangle.
    template<typename F, typename H, typename Key>
        requires(LinearExpression<H> && MapKey<Key> && KeyCoefficient<std::decay_t<F>, Key>)
    void dot(F&& coefficient_of, const Keyed<H, Key>&& map) = delete;
} // namespace hylix

// The standard invites a specialisation of `enable_borrowed_range` for a type of the program, and Doxygen finds it
// only within its namespace.
namespace std::ranges // NOLINT(bugprone-std-namespace-modification)
{
    /// The entries of a map are a borrowed range: each of their iterators views the map's keys, not the walk.
    template<typename H, typename Key>
        requires(hylix::Handle<H> && hylix::MapKey<Key>)
    inline constexpr bool enable_borrowed_range<hylix::KeyedEntries<H, Key>> = true;
} // namespace std::ranges

namespace hylix
{
    static_assert(MapKey<int> && MapKey<std::string> && MapKey<std::tuple<int, std::string>>);
    static_assert(std::random_access_iterator<KeyedIterator<Variable>>);
    static_assert(std::random_access_iterator<KeyedEntriesIterator<Variable, int>>);
    static_assert(std::ranges::random_access_range<Keyed<Variable, int>> &&
                  std::ranges::sized_range<Keyed<Variable, int>>);
    static_assert(!std::ranges::borrowed_range<Keyed<Variable, int>> && !std::ranges::view<Keyed<Variable, int>>);
    static_assert(std::ranges::contiguous_range<decltype(std::declval<const Keyed<Variable, int>&>().keys())> &&
                  std::ranges::borrowed_range<decltype(std::declval<const Keyed<Variable, int>&>().keys())>);
    static_assert(std::ranges::random_access_range<KeyedEntries<Variable, int>> &&
                  std::ranges::sized_range<KeyedEntries<Variable, int>>);
    static_assert(std::ranges::borrowed_range<KeyedEntries<Variable, int>> &&
                  std::ranges::view<KeyedEntries<Variable, int>>);
    static_assert(std::forward_iterator<
                  SelectionIterator<Variable, std::tuple<int, int>, KeyPattern<std::tuple<int, int>, int, All>>>);
    static_assert(
        std::ranges::forward_range<
            const Selection<Variable, std::tuple<int, int>, KeyPattern<std::tuple<int, int>, int, All>>> &&
        std::ranges::view<Selection<Variable, std::tuple<int, int>, KeyPattern<std::tuple<int, int>, int, All>>> &&
        !std::ranges::borrowed_range<
            Selection<Variable, std::tuple<int, int>, KeyPattern<std::tuple<int, int>, int, All>>>);
} // namespace hylix

#endif // HYLIX_COLLECTION_KEYED_H_24E1EE75_8D56_4725_BCA3_560E0C173106
