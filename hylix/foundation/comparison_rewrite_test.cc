// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// What the language makes of comparison operators that build a value instead
// of answering `bool`, as the operators of the library's constraints do.
//
// Since C++20 a comparison may be answered by a rewritten one: `a != b` by
// `!(a == b)`, and `a == b` by `b == a`. This file holds, on small types of
// its own that have the shape of the library's, what the design of those
// operators rests on: that `==`, `<=` and `>=` between two expressions, and
// between an expression and a number on either side, each name one operator
// and give a relation, and that `!=`, `<` and `>` are no expressions at all.

#include <concepts>

#include "gtest/gtest.h"

namespace hylix
{
    namespace
    {

        // What a relation holds between its two sides.
        enum class Kind
        {
            kAtMost,
            kAtLeast,
            kEqual,
        };

        // A stand-in for a variable: something that is compared to build a
        // relation and so cannot be compared for a `bool`.
        struct Leaf
        {
            int id;
        };

        // A stand-in for a constraint: which sides were compared, and how. A
        // side that was a number is held as the negative of that number minus
        // one, so that a test can tell a number from a leaf.
        struct Relation
        {
            int left;
            int right;
            Kind kind;

            friend constexpr bool operator==(const Relation&, const Relation&) = default;
        };

        // The types that stand for an expression.
        template<typename T>
        concept Expression = std::same_as<T, Leaf>;

        // The types that stand for a number beside an expression.
        template<typename T>
        concept Number = std::integral<T> && !std::same_as<T, bool>;

        // A number, as a side of a relation.
        constexpr int side_of(const int number)
        {
            return -number - 1;
        }

        template<typename L, typename R>
            requires(Expression<L> && Expression<R>)
        constexpr Relation operator<=(const L& left, const R& right)
        {
            return Relation{
                .left = left.id,
                .right = right.id,
                .kind = Kind::kAtMost,
            };
        }

        template<typename L, typename R>
            requires(Expression<L> && Expression<R>)
        constexpr Relation operator>=(const L& left, const R& right)
        {
            return Relation{
                .left = left.id,
                .right = right.id,
                .kind = Kind::kAtLeast,
            };
        }

        template<typename L, typename R>
            requires(Expression<L> && Expression<R>)
        constexpr Relation operator==(const L& left, const R& right)
        {
            return Relation{
                .left = left.id,
                .right = right.id,
                .kind = Kind::kEqual,
            };
        }

        template<typename L, typename R>
            requires(Expression<L> && Number<R>)
        constexpr Relation operator<=(const L& left, const R right)
        {
            return Relation{
                .left = left.id,
                .right = side_of(right),
                .kind = Kind::kAtMost,
            };
        }

        template<typename L, typename R>
            requires(Expression<L> && Number<R>)
        constexpr Relation operator>=(const L& left, const R right)
        {
            return Relation{
                .left = left.id,
                .right = side_of(right),
                .kind = Kind::kAtLeast,
            };
        }

        template<typename L, typename R>
            requires(Expression<L> && Number<R>)
        constexpr Relation operator==(const L& left, const R right)
        {
            return Relation{
                .left = left.id,
                .right = side_of(right),
                .kind = Kind::kEqual,
            };
        }

        template<typename L, typename R>
            requires(Number<L> && Expression<R>)
        constexpr Relation operator<=(const L left, const R& right)
        {
            return Relation{
                .left = side_of(left),
                .right = right.id,
                .kind = Kind::kAtMost,
            };
        }

        template<typename L, typename R>
            requires(Number<L> && Expression<R>)
        constexpr Relation operator>=(const L left, const R& right)
        {
            return Relation{
                .left = side_of(left),
                .right = right.id,
                .kind = Kind::kAtLeast,
            };
        }

        template<typename L, typename R>
            requires(Number<L> && Expression<R>)
        constexpr Relation operator==(const L left, const R& right)
        {
            return Relation{
                .left = side_of(left),
                .right = right.id,
                .kind = Kind::kEqual,
            };
        }

        // Each comparison the library defines names one operator and gives a
        // relation, not a `bool`.
        static_assert(requires(Leaf a, Leaf b) {
            { a <= b } -> std::same_as<Relation>;
            { a >= b } -> std::same_as<Relation>;
            { a == b } -> std::same_as<Relation>;
            { a <= 3 } -> std::same_as<Relation>;
            { a >= 3 } -> std::same_as<Relation>;
            { a == 3 } -> std::same_as<Relation>;
            { 3 <= a } -> std::same_as<Relation>;
            { 3 >= a } -> std::same_as<Relation>;
            { 3 == a } -> std::same_as<Relation>;
        });

        // Whether `left < right` is an expression. It is asked through a concept,
        // since outside a template a requirement that cannot be met is an error
        // and not an answer.
        template<typename L, typename R>
        concept ComparedByLess = requires(const L& left, const R& right) { left < right; };

        // Whether `left > right` is an expression.
        template<typename L, typename R>
        concept ComparedByGreater = requires(const L& left, const R& right) { left > right; };

        // Whether `left != right` is an expression.
        template<typename L, typename R>
        concept ComparedByNotEqual = requires(const L& left, const R& right) { left != right; };

        // What the library does not define is no expression: there is no
        // strict inequality in a linear program, and no "differs from".
        static_assert(!ComparedByLess<Leaf, Leaf>);
        static_assert(!ComparedByLess<Leaf, int>);
        static_assert(!ComparedByLess<int, Leaf>);
        static_assert(!ComparedByGreater<Leaf, Leaf>);
        static_assert(!ComparedByGreater<Leaf, int>);
        static_assert(!ComparedByGreater<int, Leaf>);
        static_assert(!ComparedByNotEqual<Leaf, Leaf>);
        static_assert(!ComparedByNotEqual<Leaf, int>);
        static_assert(!ComparedByNotEqual<int, Leaf>);

        // A leaf is therefore not equality comparable, which is why the
        // library has a second type for the identity of a variable.
        static_assert(!std::equality_comparable<Leaf>);

        TEST(ComparisonRewriteTest, AComparisonOfTwoExpressionsKeepsItsSidesInOrder)
        {
            const Leaf first{
                .id = 1,
            };
            const Leaf second{
                .id = 2,
            };

            EXPECT_EQ((first <= second),
                      (Relation{
                          .left = 1,
                          .right = 2,
                          .kind = Kind::kAtMost,
                      }));
            EXPECT_EQ((first >= second),
                      (Relation{
                          .left = 1,
                          .right = 2,
                          .kind = Kind::kAtLeast,
                      }));
            EXPECT_EQ((first == second),
                      (Relation{
                          .left = 1,
                          .right = 2,
                          .kind = Kind::kEqual,
                      }));
            EXPECT_EQ((second == first),
                      (Relation{
                          .left = 2,
                          .right = 1,
                          .kind = Kind::kEqual,
                      }));
        }

        TEST(ComparisonRewriteTest, ANumberOnEitherSideStaysOnItsSide)
        {
            const Leaf leaf{
                .id = 7,
            };

            EXPECT_EQ((leaf <= 3),
                      (Relation{
                          .left = 7,
                          .right = side_of(3),
                          .kind = Kind::kAtMost,
                      }));
            EXPECT_EQ((3 <= leaf),
                      (Relation{
                          .left = side_of(3),
                          .right = 7,
                          .kind = Kind::kAtMost,
                      }));
            EXPECT_EQ((leaf >= 3),
                      (Relation{
                          .left = 7,
                          .right = side_of(3),
                          .kind = Kind::kAtLeast,
                      }));
            EXPECT_EQ((3 >= leaf),
                      (Relation{
                          .left = side_of(3),
                          .right = 7,
                          .kind = Kind::kAtLeast,
                      }));
            EXPECT_EQ((leaf == 3),
                      (Relation{
                          .left = 7,
                          .right = side_of(3),
                          .kind = Kind::kEqual,
                      }));
            EXPECT_EQ((3 == leaf),
                      (Relation{
                          .left = side_of(3),
                          .right = 7,
                          .kind = Kind::kEqual,
                      }));
        }

    } // namespace
} // namespace hylix
