// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// Every combination of the elements of several ranges: `product(first, second, …)`, the view it gives,
/// `Product<Views...>`, and its iterator, `ProductIterator<Views...>`.
///
/// `product(depots, customers)` is the range of the `std::tuple`s `(depot, customer)` of every depot and every
/// customer, the first range changing slowest: the keys of a map whose dimensions are not `0 … n-1`, as
/// `model.add_binaries(product(depots, customers))` takes them. Each range is held as `sum` holds its range: an
/// lvalue that is not a view is viewed and must outlive the product, an rvalue is owned, and a view is copied. It is
/// the library's own view: one standard library the presets build with has no `std::views::cartesian_product`.
///
/// The file uses `product_parts.h` and `position_iterator.h` of the collections, `walk.h` of the expressions for
/// what borrows, `attributes.h` of the foundation, and Abseil's checks.
/// Every caller who makes the keys of a map from several ranges uses it.

#ifndef HYLIX_COLLECTION_PRODUCT_H_16E7C77D_46E1_4160_8274_A26155E17AE8
#define HYLIX_COLLECTION_PRODUCT_H_16E7C77D_46E1_4160_8274_A26155E17AE8

#include <algorithm>
#include <array>
#include <compare>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <limits>
#include <ranges>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "absl/log/check.h"

#include "hylix/collection/position_iterator.h"
#include "hylix/collection/product_parts.h"
#include "hylix/expression/walk.h"
#include "hylix/foundation/attributes.h"

namespace hylix
{
    template<typename... Views>
        requires(ProductParts<Views...>)
    class Product;

    /// An iterator over every combination of the elements of several views: it stands at one element of each, and
    /// moving it moves the last, which carries into the one before when it reaches its end, as an odometer does.
    ///
    /// Its element is the `std::tuple` of the values it stands at, made when it is read, so reading it gives a value
    /// and not a reference. It holds the start, the end and the iterator of each part, and points into no product, so
    /// that it stays valid while its parts' iterators do. It stands past the last combination where a part's iterator
    /// is at its end: after the last step the first part's, and from the start an empty part's. It is a forward
    /// iterator, and a random-access one where every part is random-access and sized, then moved by the arithmetic of
    /// a number whose digits are the parts' positions. A default iterator holds default iterators of its parts.
    ///
    /// @tparam Views The types of the views of the parts.
    /// @invariant Each part's iterator lies within its part. Where no part is empty, only the first part's may stand
    ///     at its end, and every other then stands at its start; where one is, every iterator stands at its start.
    template<typename... Views>
        requires(ProductParts<Views...>)
    class ProductIterator
    {
    public:
        /// The concept the iterator models: `std::random_access_iterator` where every part is random-access and
        /// sized, `std::forward_iterator` otherwise.
        using iterator_concept = std::conditional_t<kIsRandomAccessProduct<Views...>, std::random_access_iterator_tag,
                                                    std::forward_iterator_tag>;
        /// The category of the iterator to code written before C++20: an input iterator, since reading one gives a
        /// value and not a reference.
        using iterator_category = std::input_iterator_tag;
        /// The type of an element: the tuple of the values of the parts.
        using value_type = std::tuple<std::ranges::range_value_t<const Views>...>;
        /// The type of the distance between two iterators.
        using difference_type = std::ptrdiff_t;

        /// The iterator of default iterators of the parts.
        constexpr ProductIterator() = default;

        /// The combination the iterator stands at.
        ///
        /// @return The tuple of the value of each part it stands at.
        /// @pre The iterator stands at a combination, not past the last.
        [[nodiscard]] constexpr value_type operator*() const
        {
            DCHECK(!is_at_end(std::index_sequence_for<Views...>{}))
                << "called `ProductIterator::operator*` past the last combination";

            return read(std::index_sequence_for<Views...>{});
        }

        /// The combination `offset` past the one the iterator stands at.
        ///
        /// @param offset The distance from this iterator, of either sign.
        /// @return The tuple of the values there.
        /// @pre That combination is one of the product's, not past the last.
        [[nodiscard]] constexpr value_type operator[](const difference_type offset) const
            requires(kIsRandomAccessProduct<Views...>)
        {
            const std::size_t position = this->position();
            DCHECK(is_step_within(position, offset, combination_count()) &&
                   position + static_cast<std::size_t>(offset) != combination_count())
                << "called `ProductIterator::operator[]` with the offset " << offset << " from position " << position
                << ", outside a product of " << combination_count() << " combinations";

            ProductIterator moved = *this;
            // The conversion and the sum are both modulo `2^N`, so a negative offset subtracts its size exactly.
            moved.move_to(position + static_cast<std::size_t>(offset));
            return moved.read(std::index_sequence_for<Views...>{});
        }

        /// Moves the iterator to the next combination: the last part moves, and carries into the one before at its
        /// end.
        ///
        /// @return This iterator.
        /// @pre The iterator stands at a combination, not past the last.
        constexpr ProductIterator& operator++()
        {
            DCHECK(!is_at_end(std::index_sequence_for<Views...>{}))
                << "called `ProductIterator::operator++` past the last combination";

            advance_part<sizeof...(Views) - 1>();
            return *this;
        }

        /// Moves the iterator to the next combination.
        ///
        /// @return The iterator as it stood before.
        /// @pre The iterator stands at a combination, not past the last.
        constexpr ProductIterator operator++(int)
        {
            ProductIterator before = *this;
            ++*this;
            return before;
        }

        /// Moves the iterator to the combination before.
        ///
        /// @return This iterator.
        /// @pre The iterator stands past the first combination.
        constexpr ProductIterator& operator--()
            requires(kIsRandomAccessProduct<Views...>)
        {
            const std::size_t position = this->position();
            DCHECK(position != 0) << "called `ProductIterator::operator--` at the first combination of a product of "
                                  << combination_count() << " combinations";

            move_to(position - 1);
            return *this;
        }

        /// Moves the iterator to the combination before.
        ///
        /// @return The iterator as it stood before.
        /// @pre The iterator stands past the first combination.
        constexpr ProductIterator operator--(int)
            requires(kIsRandomAccessProduct<Views...>)
        {
            ProductIterator before = *this;
            --*this;
            return before;
        }

        /// Moves the iterator by `offset` combinations.
        ///
        /// @param offset The distance to move, of either sign.
        /// @return This iterator.
        /// @pre The combination reached is one of the product's, or the one past the last.
        constexpr ProductIterator& operator+=(const difference_type offset)
            requires(kIsRandomAccessProduct<Views...>)
        {
            const std::size_t position = this->position();
            DCHECK(is_step_within(position, offset, combination_count()))
                << "called `ProductIterator::operator+=` with the offset " << offset << " from position " << position
                << ", outside a product of " << combination_count() << " combinations";

            // The conversion and the sum are both modulo `2^N`, so a negative offset subtracts its size exactly.
            move_to(position + static_cast<std::size_t>(offset));
            return *this;
        }

        /// Moves the iterator back by `offset` combinations.
        ///
        /// @param offset The distance to move back, of either sign.
        /// @return This iterator.
        /// @pre The combination reached is one of the product's, or the one past the last.
        constexpr ProductIterator& operator-=(const difference_type offset)
            requires(kIsRandomAccessProduct<Views...>)
        {
            const std::size_t position = this->position();
            DCHECK(is_step_back_within(position, offset, combination_count()))
                << "called `ProductIterator::operator-=` with the offset " << offset << " from position " << position
                << ", outside a product of " << combination_count() << " combinations";

            // The conversion and the difference are both modulo `2^N`, so a negative offset adds its size exactly.
            move_to(position - static_cast<std::size_t>(offset));
            return *this;
        }

        /// The iterator `offset` combinations past `iterator`.
        ///
        /// @param iterator The iterator moved from.
        /// @param offset The distance to move, of either sign.
        /// @return The iterator `offset` combinations on.
        /// @pre The combination reached is one of the product's, or the one past the last.
        [[nodiscard]] friend constexpr ProductIterator operator+(ProductIterator iterator, const difference_type offset)
            requires(kIsRandomAccessProduct<Views...>)
        {
            iterator += offset;
            return iterator;
        }

        /// The iterator `offset` combinations past `iterator`.
        ///
        /// @param offset The distance to move, of either sign.
        /// @param iterator The iterator moved from.
        /// @return The iterator `offset` combinations on.
        /// @pre The combination reached is one of the product's, or the one past the last.
        [[nodiscard]] friend constexpr ProductIterator operator+(const difference_type offset, ProductIterator iterator)
            requires(kIsRandomAccessProduct<Views...>)
        {
            iterator += offset;
            return iterator;
        }

        /// The iterator `offset` combinations before `iterator`.
        ///
        /// @param iterator The iterator moved from.
        /// @param offset The distance to move back, of either sign.
        /// @return The iterator `offset` combinations back.
        /// @pre The combination reached is one of the product's, or the one past the last.
        [[nodiscard]] friend constexpr ProductIterator operator-(ProductIterator iterator, const difference_type offset)
            requires(kIsRandomAccessProduct<Views...>)
        {
            iterator -= offset;
            return iterator;
        }

        /// The distance from `start` to `stop`, two iterators of one product.
        ///
        /// @param stop The iterator the distance is measured to.
        /// @param start The iterator the distance is measured from.
        /// @return The number of combinations from `start` to `stop`, negative where `stop` stands before.
        /// @pre The two iterators walk one product: their parts start at one place.
        /// @pre The two positions lie at most the largest `std::ptrdiff_t` apart.
        [[nodiscard]] friend constexpr difference_type operator-(const ProductIterator& stop,
                                                                 const ProductIterator& start)
            requires(kIsRandomAccessProduct<Views...>)
        {
            DCHECK(stop.begins_ == start.begins_)
                << "called `ProductIterator::operator-` with iterators of two products, at the positions "
                << stop.position() << " and " << start.position();
            DCHECK(is_distance_representable(stop.position(), start.position()))
                << "called `ProductIterator::operator-` with iterators at the positions " << stop.position() << " and "
                << start.position() << ", whose distance a std::ptrdiff_t does not hold";

            return signed_distance(stop.position(), start.position());
        }

        /// Whether two iterators of one product stand at one combination.
        ///
        /// @param first The one iterator.
        /// @param second The other iterator.
        /// @return `true` where each part's iterator of the one equals that of the other.
        [[nodiscard]] friend constexpr bool operator==(const ProductIterator& first, const ProductIterator& second)
        {
            return first.currents_ == second.currents_;
        }

        /// Whether the iterator stands past the last combination.
        ///
        /// @param iterator The iterator.
        /// @return `true` where a part's iterator is at its end.
        [[nodiscard]] friend constexpr bool operator==(const ProductIterator& iterator, std::default_sentinel_t /*end*/)
        {
            return iterator.is_at_end(std::index_sequence_for<Views...>{});
        }

        /// The order of two iterators of one product: the order of their positions.
        ///
        /// @param first The one iterator.
        /// @param second The other iterator.
        /// @return The order of the positions.
        [[nodiscard]] friend constexpr std::strong_ordering operator<=>(const ProductIterator& first,
                                                                        const ProductIterator& second)
            requires(kIsRandomAccessProduct<Views...>)
        {
            return first.position() <=> second.position();
        }

    private:
        friend class Product<Views...>;

        /// The iterator at the first combination of the parts, or past the last where a part is empty. `O(1)`: no
        /// part is walked.
        ///
        /// @param views The parts, whose iterators it holds and which they must outlive where they are not
        ///     borrowed.
        constexpr explicit ProductIterator(const std::tuple<Views...>& views)
            : begins_(starts_of(views, std::index_sequence_for<Views...>{}))
            , currents_(begins_)
            , ends_(ends_of(views, std::index_sequence_for<Views...>{}))
        {
        }

        /// The start of each part.
        ///
        /// @tparam kParts The places of the parts.
        /// @param views The parts.
        /// @return The iterator at the start of each.
        template<std::size_t... kParts>
            requires(sizeof...(kParts) == sizeof...(Views))
        [[nodiscard]] static constexpr std::tuple<std::ranges::iterator_t<const Views>...>
        starts_of(const std::tuple<Views...>& views, std::index_sequence<kParts...> /*parts*/)
        {
            return {std::ranges::begin(std::get<kParts>(views))...};
        }

        /// The end of each part.
        ///
        /// @tparam kParts The places of the parts.
        /// @param views The parts.
        /// @return The sentinel at the end of each.
        template<std::size_t... kParts>
            requires(sizeof...(kParts) == sizeof...(Views))
        [[nodiscard]] static constexpr std::tuple<std::ranges::sentinel_t<const Views>...>
        ends_of(const std::tuple<Views...>& views, std::index_sequence<kParts...> /*parts*/)
        {
            return {std::ranges::end(std::get<kParts>(views))...};
        }

        /// Whether the iterator stands past the last combination: a part's iterator is at its end.
        ///
        /// @tparam kParts The places of the parts.
        /// @return `true` where a part's iterator is at its end.
        template<std::size_t... kParts>
            requires(sizeof...(kParts) == sizeof...(Views))
        [[nodiscard]] constexpr bool is_at_end(std::index_sequence<kParts...> /*parts*/) const
        {
            return ((std::get<kParts>(currents_) == std::get<kParts>(ends_)) || ...);
        }

        /// The tuple of the values the iterator stands at.
        ///
        /// @tparam kParts The places of the parts.
        /// @return The tuple.
        template<std::size_t... kParts>
            requires(sizeof...(kParts) == sizeof...(Views))
        [[nodiscard]] constexpr value_type read(std::index_sequence<kParts...> /*parts*/) const
        {
            return value_type(*std::get<kParts>(currents_)...);
        }

        /// Moves part `kPart` to its next element, and where it reaches its end and is not the first, returns it to
        /// its start and moves the part before. Ends after at most `kPart + 1` parts.
        ///
        /// @tparam kPart The place of the part moved.
        template<std::size_t kPart>
            requires(kPart < sizeof...(Views))
        constexpr void advance_part()
        {
            auto& current = std::get<kPart>(currents_);
            ++current;
            if constexpr (kPart > 0)
            {
                if (current == std::get<kPart>(ends_))
                {
                    current = std::get<kPart>(begins_);
                    advance_part<kPart - 1>();
                }
            }
        }

        /// The number of elements of part `kPart`.
        ///
        /// @tparam kPart The place of the part.
        /// @return The distance from its start to its end.
        template<std::size_t kPart>
            requires(kPart < sizeof...(Views) && kIsRandomAccessProduct<Views...>)
        [[nodiscard]] constexpr std::size_t part_size() const
        {
            // Exact: the end of a part lies at or after its start.
            return static_cast<std::size_t>(std::get<kPart>(ends_) - std::get<kPart>(begins_));
        }

        /// The place of the part's element the iterator stands at.
        ///
        /// @tparam kPart The place of the part.
        /// @return The distance from the part's start to its iterator.
        template<std::size_t kPart>
            requires(kPart < sizeof...(Views) && kIsRandomAccessProduct<Views...>)
        [[nodiscard]] constexpr std::size_t part_offset() const
        {
            // Exact: the iterator of a part lies at or after its start.
            return static_cast<std::size_t>(std::get<kPart>(currents_) - std::get<kPart>(begins_));
        }

        /// The number of combinations: the product of the parts' sizes, modulo `2^N`.
        ///
        /// @tparam kParts The places of the parts.
        /// @return The product of the sizes.
        template<std::size_t... kParts>
            requires(sizeof...(kParts) == sizeof...(Views) && kIsRandomAccessProduct<Views...>)
        [[nodiscard]] constexpr std::size_t count_combinations(std::index_sequence<kParts...> /*parts*/) const
        {
            return (std::size_t{1} * ... * part_size<kParts>());
        }

        /// The number of combinations of the product.
        ///
        /// @return The product of the parts' sizes.
        [[nodiscard]] constexpr std::size_t combination_count() const
            requires(kIsRandomAccessProduct<Views...>)
        {
            return count_combinations(std::index_sequence_for<Views...>{});
        }

        /// The position of the combination the iterator stands at, counted over the parts `0` to `kPart`: the
        /// number whose digits are the parts' offsets, each of the base of its part's size.
        ///
        /// @tparam kPart The place of the last part counted.
        /// @return The position.
        template<std::size_t kPart = sizeof...(Views) - 1>
            requires(kPart < sizeof...(Views) && kIsRandomAccessProduct<Views...>)
        [[nodiscard]] constexpr std::size_t position() const
        {
            if constexpr (kPart == 0)
            {
                return part_offset<0>();
            }
            else
            {
                return (position<kPart - 1>() * part_size<kPart>()) + part_offset<kPart>();
            }
        }

        /// Moves the iterator to the combination at `position`; in a product with no combination, to its start.
        ///
        /// @param position The position, at most the number of combinations.
        constexpr void move_to(const std::size_t position)
            requires(kIsRandomAccessProduct<Views...>)
        {
            if (combination_count() == 0)
            {
                currents_ = begins_;
                return;
            }
            move_part_to<sizeof...(Views) - 1>(position);
        }

        /// Moves the parts `0` to `kPart` to the combination at `rest`, counted over them.
        ///
        /// @tparam kPart The place of the last part moved.
        /// @param rest The position counted over the parts `0` to `kPart`.
        /// @pre Every part has an element.
        template<std::size_t kPart>
            requires(kPart < sizeof...(Views) && kIsRandomAccessProduct<Views...>)
        constexpr void move_part_to(const std::size_t rest)
        {
            if constexpr (kPart == 0)
            {
                set_offset<0>(rest);
            }
            else
            {
                const std::size_t size = part_size<kPart>();
                DCHECK(size > 0) << "called `ProductIterator::move_part_to` with the part " << kPart << " empty";

                set_offset<kPart>(rest % size);
                move_part_to<kPart - 1>(rest / size);
            }
        }

        /// Moves the iterator of part `kPart` to `offset` from its start.
        ///
        /// @tparam kPart The place of the part.
        /// @param offset The distance from its start, at most its size.
        template<std::size_t kPart>
            requires(kPart < sizeof...(Views) && kIsRandomAccessProduct<Views...>)
        constexpr void set_offset(const std::size_t offset)
        {
            using PartDifference = std::iter_difference_t<std::remove_cvref_t<decltype(std::get<kPart>(begins_))>>;
            // Exact: the offset is at most the part's size, which is a distance of the part.
            std::get<kPart>(currents_) = std::get<kPart>(begins_) + static_cast<PartDifference>(offset);
        }

        /// The start of each part.
        std::tuple<std::ranges::iterator_t<const Views>...> begins_;
        /// The iterator of each part at the element of the combination.
        std::tuple<std::ranges::iterator_t<const Views>...> currents_;
        /// The end of each part.
        std::tuple<std::ranges::sentinel_t<const Views>...> ends_;
    };

    /// Every combination of the elements of several views, the first changing slowest, each a `std::tuple` of the
    /// values: what `product` gives.
    ///
    /// A forward view, random-access where every part is random-access and sized, sized where every part is,
    /// ended by `std::default_sentinel`, and borrowed where every part is. Walked while `const`. It holds the parts as
    /// it was given them.
    ///
    /// @tparam Views The types of the views of the parts.
    template<typename... Views>
        requires(ProductParts<Views...>)
    class Product : public std::ranges::view_interface<Product<Views...>>
    {
    public:
        /// The product of default views of the parts.
        constexpr Product()
            requires((std::default_initializable<Views> && ...))
        = default;

        /// The product of the views `views`, in order.
        ///
        /// @param views The parts, each held by value.
        constexpr explicit Product(Views... views)
            : views_(std::move(views)...)
        {
        }

        /// The iterator at the first combination, or past the last where a part is empty. `O(1)`: no part is walked.
        ///
        /// @return The iterator.
        [[nodiscard]] constexpr ProductIterator<Views...> begin() const
        {
            return ProductIterator<Views...>(views_);
        }

        /// The end of the walk.
        ///
        /// @return `std::default_sentinel`.
        [[nodiscard]] constexpr std::default_sentinel_t end() const
        {
            return std::default_sentinel;
        }

        /// The number of combinations: the product of the sizes of the parts.
        ///
        /// @return The product of the sizes.
        /// @pre The product of the sizes lies within `std::size_t`.
        [[nodiscard]] constexpr std::size_t size() const
            requires((std::ranges::sized_range<const Views> && ...))
        {
            return std::apply([](const Views&... views)
            {
                return product_of_sizes(views...);
            }, views_);
        }

    private:
        /// The product of the sizes of `views`.
        ///
        /// @param views The parts.
        /// @return The product of their sizes.
        /// @pre The product lies within `std::size_t`.
        [[nodiscard]] static constexpr std::size_t product_of_sizes(const Views&... views)
            requires((std::ranges::sized_range<const Views> && ...))
        {
            // Exact: the size of a range is not negative, and lies within `std::size_t`.
            const std::array<std::size_t, sizeof...(Views)> sizes{
                static_cast<std::size_t>(std::ranges::size(views))...,
            };
            if (std::ranges::find(sizes, std::size_t{0}) != sizes.end())
            {
                return 0;
            }

            std::size_t product = 1;
            bool fits = true;
            for (const std::size_t size : sizes)
            {
                fits = fits && product <= std::numeric_limits<std::size_t>::max() / size;
                product *= size;
            }
            DCHECK(fits) << "called `Product::size` on parts whose sizes' product a std::size_t does not hold";

            return product;
        }

        /// The parts, in order.
        std::tuple<Views...> views_;
    };

    /// Every combination of the elements of ranges the caller keeps, the first changing slowest: `product(depots,
    /// customers)`, which views both.
    ///
    /// Each range is an lvalue that is not a view; the product views it, and it must outlive the product.
    ///
    /// @tparam Ranges The types of the ranges, lvalue references.
    /// @param ranges The ranges, which must outlive the product.
    /// @return The product, whose elements are the tuples of their values.
    template<typename... Ranges>
        requires(sizeof...(Ranges) >= 1 && (BorrowedRange<Ranges> && ...) && ProductRanges<Ranges...>)
    [[nodiscard]] constexpr Product<std::views::all_t<Ranges>...> product(Ranges&&... ranges HYLIX_LIFETIME_BOUND)
    {
        return Product<std::views::all_t<Ranges>...>(std::views::all(ranges)...);
    }

    /// Every combination of the elements of ranges of which at least one the product may hold, the first changing
    /// slowest: an rvalue, which it owns, or a view, which it copies.
    ///
    /// Each range is held as `std::views::all` holds it; an lvalue among them that is not a view is viewed and must
    /// outlive the product, and is not marked, since the mark stands on a pack as a whole.
    ///
    /// @tparam Ranges The types of the ranges, as forwarding references deduce them.
    /// @param ranges The ranges.
    /// @return The product, whose elements are the tuples of their values.
    template<typename... Ranges>
        requires(sizeof...(Ranges) >= 1 && !(BorrowedRange<Ranges> && ...) && ProductRanges<Ranges...>)
    [[nodiscard]] constexpr Product<std::views::all_t<Ranges>...> product(Ranges&&... ranges)
    {
        return Product<std::views::all_t<Ranges>...>(std::views::all(std::forward<Ranges>(ranges))...);
    }
} // namespace hylix

// The standard invites a specialisation of `enable_borrowed_range` for a type of the program, and Doxygen finds it
// only within its namespace.
namespace std::ranges // NOLINT(bugprone-std-namespace-modification)
{
    /// A product is a borrowed range where every part is: each of its iterators holds the iterators of the parts, and
    /// points into no product.
    template<typename... Views>
        requires(hylix::ProductParts<Views...>)
    inline constexpr bool enable_borrowed_range<hylix::Product<Views...>> = (enable_borrowed_range<Views> && ...);
} // namespace std::ranges

namespace hylix
{
    static_assert(std::random_access_iterator<
                  ProductIterator<std::ranges::ref_view<const std::vector<int>>, std::ranges::iota_view<int, int>>>);
    static_assert(std::ranges::random_access_range<
                      Product<std::ranges::ref_view<const std::vector<int>>, std::ranges::iota_view<int, int>>> &&
                  std::ranges::sized_range<
                      Product<std::ranges::ref_view<const std::vector<int>>, std::ranges::iota_view<int, int>>>);
    static_assert(std::ranges::borrowed_range<
                  Product<std::ranges::ref_view<const std::vector<int>>, std::ranges::iota_view<int, int>>>);
    static_assert(!std::ranges::borrowed_range<Product<std::ranges::owning_view<std::vector<int>>>>);
} // namespace hylix

#endif // HYLIX_COLLECTION_PRODUCT_H_16E7C77D_46E1_4160_8274_A26155E17AE8
