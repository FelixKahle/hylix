// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// A matrix the caller owns, in compressed form, that is known to be well formed: `CompressedMatrix<I>`, a range of
/// its vectors, each a `CompressedVector<I>` and a range of `Entry<I>`; their readers and iterators; what a refusal
/// of its maker says, `MatrixRule` and `MatrixBreach`; and the two forms a model takes, `CompressedRows` and
/// `CompressedColumns`.
///
/// The type of the index says the orientation: a set of rows is a matrix over `VariableId`, a set of columns one over
/// `ConstraintId`, so a set of rows cannot be handed where columns are asked. The matrix knows nothing of a model:
/// that its ids are a model's is the precondition of handing it to one.
///
/// It is made in two ways, and each establishes its invariant. `make` takes three arrays from outside, checks them
/// whole and refuses them with the first breach, in every build. `append` adds one vector from a range of entries
/// the caller vouches for, checked in a build with assertions. What either proved is not proved again where the
/// matrix is handed to a model.
///
/// The file uses `entry.h`, `repeated_index.h`, `typed_index.h`, `number.h`, `printing.h` and `attributes.h` of the
/// library, `position_iterator.h` of the collections, Abseil's checks, printing and hashing. The model's bulk adds and
/// its making from arrays use it.

#ifndef HYLIX_MATRIX_COMPRESSED_MATRIX_H_4DF1324F_1699_413C_BF23_DD0A1A41F868
#define HYLIX_MATRIX_COMPRESSED_MATRIX_H_4DF1324F_1699_413C_BF23_DD0A1A41F868

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <expected>
#include <format>
#include <functional>
#include <iterator>
#include <optional>
#include <ostream>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "absl/hash/hash.h"
#include "absl/log/check.h"
#include "absl/strings/str_cat.h"

#include "hylix/collection/position_iterator.h"
#include "hylix/foundation/attributes.h"
#include "hylix/foundation/number.h"
#include "hylix/foundation/printing.h"
#include "hylix/foundation/typed_index.h"
#include "hylix/matrix/entry.h"
#include "hylix/matrix/repeated_index.h"

namespace hylix
{
    /// Which rule of a compressed matrix three arrays break.
    enum class MatrixRule
    {
        /// The indices and the values are not of one length.
        kLengthsDiffer,
        /// No start is given: a matrix of no vectors has the one start 0.
        kNoStart,
        /// The first start is not 0.
        kFirstStartNotZero,
        /// A start lies before the one before it.
        kStartDecreases,
        /// The last start, the end of the last vector, is not the count of entries.
        kEndNotEntryCount,
        /// A vector holds one index twice.
        kIndexTwice,
        /// A value is infinite or NaN.
        kValueNotFinite,
        /// A value is zero.
        kValueZero,
    };

    /// Why three arrays are not a compressed matrix: the first rule they break, where, and a sentence that gives the
    /// offending values. Plain data; it prints as its sentence.
    struct MatrixBreach
    {
        /// The rule broken.
        MatrixRule rule;
        /// The vector the breach is in, from 0; absent where the rule is of the arrays whole.
        std::optional<std::size_t> vector;
        /// The entry the breach is at, as a place in the indices and the values; absent where it is at none.
        std::optional<std::size_t> entry;
        /// What is wrong, with the offending values: `row 9 starts at 14, before row 8 starts at 17`.
        std::string text;

        /// Whether two breaches are of one rule, at one place, with one text.
        friend bool operator==(const MatrixBreach&, const MatrixBreach&) = default;

        /// Hashes the members `operator==` compares.
        ///
        /// @tparam State The state of the hash.
        /// @param state The state of the hash.
        /// @param breach The breach to hash.
        /// @return The state with the breach combined into it.
        template<typename State>
            requires(HashState<State>)
        friend State AbslHashValue(State state, const MatrixBreach& breach)
        {
            return State::combine(std::move(state), breach.rule, breach.vector, breach.entry, breach.text);
        }

        /// Prints the breach as its sentence.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param breach The breach to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const MatrixBreach& breach)
        {
            sink.Append(breach.text);
        }

        /// Writes the sentence `AbslStringify` writes into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param breach The breach to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const MatrixBreach& breach)
        {
            return stream << absl::StrCat(breach);
        }
    };

    /// The reader of a walk of one compressed vector: the entry at each place. Copyable, four words.
    ///
    /// @tparam I The type of the indices.
    /// @invariant It views two arrays it does not own, of one length; they must stay alive and unchanged while it is
    ///     read.
    template<typename I>
        requires(Index<I>)
    class CompressedVectorReader
    {
    public:
        /// The reader of no entry.
        constexpr CompressedVectorReader() = default;

        /// The reader of `indices` and `values`.
        ///
        /// @param indices The index of each entry.
        /// @param values The value of each entry.
        constexpr CompressedVectorReader(const std::span<const I> indices, const std::span<const double> values)
            : indices_(indices)
            , values_(values)
        {
        }

        /// The entry at `entry`.
        ///
        /// @param entry The place of the entry in the vector.
        /// @return Its index and its value.
        /// @pre `entry` is below the length of the vector.
        [[nodiscard]] constexpr Entry<I> read(const std::size_t entry) const
        {
            DCHECK(entry < indices_.size() && entry < values_.size())
                << "called `CompressedVectorReader::read` at entry " << entry << ", past the " << indices_.size()
                << " of the vector";

            return Entry<I>{
                .id = indices_[entry],
                .value = values_[entry],
            };
        }

    private:
        /// The index of each entry.
        std::span<const I> indices_;
        /// The value of each entry.
        std::span<const double> values_;
    };

    /// The iterator of a walk of one compressed vector.
    ///
    /// @tparam I The type of the indices.
    template<typename I>
        requires(Index<I>)
    using CompressedVectorIterator = PositionIterator<CompressedVectorReader<I>>;

    /// One vector of a compressed matrix: a row over variables, or a column over constraints, as a range of its
    /// entries, `Entry<I>`, over the matrix's two parallel arrays.
    ///
    /// A random-access, sized and borrowed view. A default one is empty. Copyable, four words.
    ///
    /// @tparam I The type of the indices.
    /// @invariant It views two arrays it does not own, of one length; they must stay alive and unchanged while it or
    ///     an iterator of it is read: until the matrix it is of is changed or ended.
    template<typename I>
        requires(Index<I>)
    class CompressedVector : public std::ranges::view_interface<CompressedVector<I>>
    {
    public:
        /// The view of no entry.
        constexpr CompressedVector() = default;

        /// The view of `indices` and `values`.
        ///
        /// @param indices The index of each entry.
        /// @param values The value of each entry.
        /// @pre `indices` and `values` have one length.
        constexpr CompressedVector(const std::span<const I> indices, const std::span<const double> values)
            : indices_(indices)
            , values_(values)
        {
            DCHECK(indices.size() == values.size()) << "called `CompressedVector::CompressedVector` with "
                                                    << indices.size() << " indices and " << values.size() << " values";
        }

        /// The number of entries.
        ///
        /// @return The length of the vector.
        [[nodiscard]] constexpr std::size_t size() const
        {
            return indices_.size();
        }

        /// The entry at `entry`.
        ///
        /// @param entry The place of the entry in the vector.
        /// @return Its index and its value.
        /// @pre `entry` is below `size()`.
        [[nodiscard]] constexpr Entry<I> operator[](const std::size_t entry) const
        {
            DCHECK(entry < size()) << "called `CompressedVector::operator[]` with the entry " << entry << ", past the "
                                   << size() << " of the vector";

            return CompressedVectorReader<I>(indices_, values_).read(entry);
        }

        /// The iterator at the first entry.
        ///
        /// @return The iterator at entry 0.
        [[nodiscard]] constexpr CompressedVectorIterator<I> begin() const
        {
            return CompressedVectorIterator<I>(CompressedVectorReader<I>(indices_, values_), 0);
        }

        /// The iterator past the last entry.
        ///
        /// @return The iterator at the entry of the count of entries.
        [[nodiscard]] constexpr CompressedVectorIterator<I> end() const
        {
            return CompressedVectorIterator<I>(CompressedVectorReader<I>(indices_, values_), indices_.size());
        }

        /// The index of each entry.
        ///
        /// @return The view of the array, as long as this view is valid.
        [[nodiscard]] constexpr std::span<const I> indices() const
        {
            return indices_;
        }

        /// The value of each entry.
        ///
        /// @return The view of the array, as long as this view is valid.
        [[nodiscard]] constexpr std::span<const double> values() const
        {
            return values_;
        }

    private:
        /// The index of each entry.
        std::span<const I> indices_;
        /// The value of each entry.
        std::span<const double> values_;
    };

    /// The reader of a walk of the vectors of a compressed matrix: the vector at each place. Copyable, six words.
    ///
    /// @tparam I The type of the indices.
    /// @invariant It views the three arrays of a matrix it does not own, which hold the matrix's invariant; they must
    ///     stay alive and unchanged while it is read.
    template<typename I>
        requires(Index<I>)
    class CompressedVectorsReader
    {
    public:
        /// The reader of no vector.
        constexpr CompressedVectorsReader() = default;

        /// The reader of the vectors of `starts`, `indices` and `values`.
        ///
        /// @param starts The start of each vector and the end of the last.
        /// @param indices The index of each entry.
        /// @param values The value of each entry.
        constexpr CompressedVectorsReader(const std::span<const std::size_t> starts, const std::span<const I> indices,
                                          const std::span<const double> values)
            : starts_(starts)
            , indices_(indices)
            , values_(values)
        {
        }

        /// The vector at `vector`.
        ///
        /// @param vector The place of the vector in the matrix.
        /// @return The view of its entries.
        /// @pre `vector` is below the count of vectors.
        [[nodiscard]] constexpr CompressedVector<I> read(const std::size_t vector) const
        {
            DCHECK(vector + 1 < starts_.size())
                << "called `CompressedMatrix::operator[]` with the vector " << vector << ", past the "
                << (starts_.empty() ? 0 : starts_.size() - 1) << " of the matrix";
            const std::size_t start = starts_[vector];
            const std::size_t end = starts_[vector + 1];
            DCHECK(start <= end && end <= indices_.size() && end <= values_.size())
                << "the vector " << vector << " of a compressed matrix should start at " << start << " and end at "
                << end << ", within its " << indices_.size() << " entries";

            return CompressedVector<I>(indices_.subspan(start, end - start), values_.subspan(start, end - start));
        }

    private:
        /// The start of each vector and the end of the last.
        std::span<const std::size_t> starts_;
        /// The index of each entry.
        std::span<const I> indices_;
        /// The value of each entry.
        std::span<const double> values_;
    };

    /// The iterator of a walk of the vectors of a compressed matrix.
    ///
    /// @tparam I The type of the indices.
    template<typename I>
        requires(Index<I>)
    using CompressedVectorsIterator = PositionIterator<CompressedVectorsReader<I>>;

    /// A matrix the caller owns, in compressed form, that is known to be well formed: the start of each vector, and
    /// the index and the value of each entry, vector after vector.
    ///
    /// A random-access and sized range of its vectors, each a `CompressedVector<I>`; not borrowed, since it owns the
    /// arrays its vectors view. Copyable and movable; a matrix moved from has no vectors. A default one has no
    /// vectors. `starts()` always holds one more than the vectors: `{0}` for none.
    ///
    /// @tparam I The type of the indices: `VariableId` for rows, `ConstraintId` for columns.
    /// @invariant The starts begin at 0 and never decrease, and the last is the count of entries; within each vector
    ///     no index stands twice; every value is finite and not zero. A matrix of no vectors may hold no start at
    ///     all, which reads as `{0}`.
    template<typename I>
        requires(Index<I>)
    class CompressedMatrix
    {
    public:
        /// The matrix of no vector.
        CompressedMatrix() = default;

        /// A copy of `other`, a matrix of its own.
        ///
        /// @param other The matrix copied.
        CompressedMatrix(const CompressedMatrix& other) = default;

        /// Makes this a copy of `other`.
        ///
        /// @param other The matrix copied.
        /// @return This matrix.
        CompressedMatrix& operator=(const CompressedMatrix& other) = default;

        /// The matrix `other` was, which is left with no vector.
        ///
        /// @param other The matrix moved from.
        CompressedMatrix(CompressedMatrix&& other) noexcept
            : starts_(std::exchange(other.starts_, {}))
            , indices_(std::exchange(other.indices_, {}))
            , values_(std::exchange(other.values_, {}))
        {
        }

        /// Makes this the matrix `other` was, which is left with no vector. A matrix moved into itself is unchanged.
        ///
        /// @param other The matrix moved from.
        /// @return This matrix.
        CompressedMatrix& operator=(CompressedMatrix&& other) noexcept
        {
            if (this != &other)
            {
                starts_ = std::exchange(other.starts_, {});
                indices_ = std::exchange(other.indices_, {});
                values_ = std::exchange(other.values_, {});
            }
            return *this;
        }

        /// Ends the matrix.
        ~CompressedMatrix() = default;

        /// The matrix of `starts`, `indices` and `values`, where they are one, or the first rule they break. The
        /// arrays are checked whole, in every build: `O(entries log v)` for `v` entries in the longest vector, since
        /// the indices of each vector are sorted in a copy to find one that stands twice. That copy is the one
        /// allocation of a well-formed matrix, an index and a place per entry of the longest vector; a refusal
        /// allocates its text too. The matrix takes the arrays as they are.
        ///
        /// @param starts The start of each vector and the end of the last, one more than the vectors.
        /// @param indices The index of each entry, vector after vector.
        /// @param values The value of each entry.
        /// @return The matrix, which takes the arrays; or the first breach, where a vector, an entry and the rule
        ///     broken are named.
        [[nodiscard]] static std::expected<CompressedMatrix, MatrixBreach>
        make(std::vector<std::size_t> starts, std::vector<I> indices, std::vector<double> values)
        {
            if (std::optional<MatrixBreach> breach = shape_breach(starts, indices.size(), values.size()))
            {
                return std::unexpected(std::move(*breach));
            }
            if (std::optional<MatrixBreach> breach = entry_breach(starts, indices, values))
            {
                return std::unexpected(std::move(*breach));
            }
            return CompressedMatrix(std::move(starts), std::move(indices), std::move(values));
        }

        /// Makes room for `vectors` more vectors of `entries` more entries in all, so that appending them allocates
        /// nothing.
        ///
        /// @param vectors The number of vectors to come.
        /// @param entries The number of entries to come.
        void reserve(const std::size_t vectors, const std::size_t entries)
        {
            starts_.reserve(starts_.size() + vectors + (starts_.empty() ? 1 : 0));
            indices_.reserve(indices_.size() + entries);
            values_.reserve(values_.size() + entries);
        }

        /// Appends a vector of the entries of `entries`, in their order. `O(entries)`, amortised; a build with
        /// assertions checks the entries in `O(entries log entries)` more.
        ///
        /// The range may view this matrix's own arrays, which growing them would end, and that is sound with no
        /// precondition: a `CompressedVector` of this matrix, `rows.append(rows[0])`, is seen to be one and copied by
        /// its offsets, after room is made; an array of `Entry<I>`, a contiguous range of them, cannot be this
        /// matrix's storage, which holds no `Entry`, and is read as it is; any other range, a view over a vector of
        /// this matrix among them, is read whole into a buffer of the matrix's first, which allocates only where it
        /// is longer than ever.
        ///
        /// @tparam Entries The type of the range of entries.
        /// @param entries The entries.
        /// @pre No index stands twice among the entries.
        /// @pre Every value is finite and not zero.
        template<typename Entries>
            requires(std::ranges::input_range<Entries> &&
                     std::convertible_to<std::ranges::range_reference_t<Entries>, Entry<I>>)
        void append(Entries&& entries)
        {
            const std::size_t first = indices_.size();
            if constexpr (std::same_as<std::remove_cvref_t<Entries>, CompressedVector<I>>)
            {
                append_vector(entries);
            }
            else if constexpr (std::ranges::contiguous_range<Entries> &&
                               std::same_as<std::ranges::range_value_t<Entries>, Entry<I>>)
            {
                push_entries(entries);
            }
            else
            {
                staged_.clear();
                for (auto&& element : entries)
                {
                    staged_.push_back(element);
                }
                push_entries(staged_);
            }
            DCHECK(!first_value_breach(first).has_value())
                << "called `CompressedMatrix::append` with the value "
                << values_[first_value_breach(first).value_or(first)] << " for "
                << indices_[first_value_breach(first).value_or(first)];
            DCHECK(!first_repeated_after(first).has_value())
                << "called `CompressedMatrix::append` with "
                << first_repeated_after(first).value_or(RepeatedIndex<I>{}).index << " twice";

            if (starts_.empty())
            {
                starts_.push_back(0);
            }
            starts_.push_back(indices_.size());
        }

        /// The number of vectors.
        ///
        /// @return The count of rows or columns.
        [[nodiscard]] std::size_t vector_count() const
        {
            return starts_.empty() ? 0 : starts_.size() - 1;
        }

        /// The number of vectors, as a sized range has it.
        ///
        /// @return `vector_count()`.
        [[nodiscard]] std::size_t size() const
        {
            return vector_count();
        }

        /// Whether the matrix has no vector.
        ///
        /// @return `true` where `vector_count()` is 0.
        [[nodiscard]] bool empty() const
        {
            return vector_count() == 0;
        }

        /// The number of entries.
        ///
        /// @return The count of indices and of values.
        [[nodiscard]] std::size_t entry_count() const
        {
            return indices_.size();
        }

        /// The vector at `vector`.
        ///
        /// @param vector The place of the vector, from 0.
        /// @return The view of its entries, valid until the matrix is next changed or ended.
        /// @pre `vector` is below `vector_count()`.
        [[nodiscard]] CompressedVector<I> operator[](const std::size_t vector) const HYLIX_LIFETIME_BOUND
        {
            DCHECK(vector < vector_count()) << "called `CompressedMatrix::operator[]` with the vector " << vector
                                            << ", past the " << vector_count() << " of the matrix";

            return reader().read(vector);
        }

        /// The iterator at the first vector.
        ///
        /// @return The iterator at vector 0, valid until the matrix is next changed or ended.
        [[nodiscard]] CompressedVectorsIterator<I> begin() const HYLIX_LIFETIME_BOUND
        {
            return CompressedVectorsIterator<I>(reader(), 0);
        }

        /// The iterator past the last vector.
        ///
        /// @return The iterator at the count of vectors, valid until the matrix is next changed or ended.
        [[nodiscard]] CompressedVectorsIterator<I> end() const HYLIX_LIFETIME_BOUND
        {
            return CompressedVectorsIterator<I>(reader(), vector_count());
        }

        /// The start of each vector and the end of the last.
        ///
        /// @return The view of the array, one more than the vectors, valid until the matrix is next changed or ended.
        [[nodiscard]] std::span<const std::size_t> starts() const HYLIX_LIFETIME_BOUND
        {
            if (starts_.empty())
            {
                return kNoVectorStarts;
            }
            return starts_;
        }

        /// The index of each entry, vector after vector.
        ///
        /// @return The view of the array, valid until the matrix is next changed or ended.
        [[nodiscard]] std::span<const I> indices() const HYLIX_LIFETIME_BOUND
        {
            return indices_;
        }

        /// The value of each entry, vector after vector.
        ///
        /// @return The view of the array, valid until the matrix is next changed or ended.
        [[nodiscard]] std::span<const double> values() const HYLIX_LIFETIME_BOUND
        {
            return values_;
        }

    private:
        /// The starts of a matrix of no vector.
        static constexpr std::array<std::size_t, 1> kNoVectorStarts = {0};

        /// The matrix of arrays that hold its invariant.
        ///
        /// @param starts The start of each vector and the end of the last.
        /// @param indices The index of each entry.
        /// @param values The value of each entry.
        CompressedMatrix(std::vector<std::size_t> starts, std::vector<I> indices, std::vector<double> values)
            : starts_(std::move(starts))
            , indices_(std::move(indices))
            , values_(std::move(values))
        {
        }

        /// The reader of the vectors.
        ///
        /// @return The reader of the three arrays.
        [[nodiscard]] CompressedVectorsReader<I> reader() const
        {
            return CompressedVectorsReader<I>(starts(), indices_, values_);
        }

        /// What a vector is called in a message: a row of a matrix over variables, a column of one over
        /// constraints.
        ///
        /// @return `row`, `column` or `vector`.
        [[nodiscard]] static constexpr std::string_view vector_word()
        {
            if constexpr (std::same_as<I, VariableId>)
            {
                return "row";
            }
            else if constexpr (std::same_as<I, ConstraintId>)
            {
                return "column";
            }
            else
            {
                return "vector";
            }
        }

        /// The breach of the rules of the starts and the lengths, where the arrays break one. `O(vectors)`.
        ///
        /// @param starts The starts.
        /// @param index_count The count of indices.
        /// @param value_count The count of values.
        /// @return The first breach; absent where the shape is a matrix's.
        [[nodiscard]] static std::optional<MatrixBreach> shape_breach(const std::vector<std::size_t>& starts,
                                                                      const std::size_t index_count,
                                                                      const std::size_t value_count)
        {
            if (index_count != value_count)
            {
                return lengths_breach(index_count, value_count);
            }
            if (starts.empty())
            {
                return no_start_breach();
            }
            if (starts.front() != 0)
            {
                return first_start_breach(starts.front());
            }
            for (std::size_t vector = 1; vector < starts.size(); ++vector)
            {
                DCHECK(vector < starts.size())
                    << "a start, " << vector << ", should lie within the " << starts.size() << " given";
                if (starts[vector] < starts[vector - 1])
                {
                    return decrease_breach(vector, starts[vector], starts[vector - 1]);
                }
            }
            if (starts.back() != index_count)
            {
                return end_breach(starts.size() - 1, starts.back(), index_count);
            }
            return std::nullopt;
        }

        /// The breach of the rules of the entries, where they break one, in the order of the entries: each value is
        /// finite and not zero, and no vector holds an index twice. `O(entries log v)` for `v` entries in the longest
        /// vector.
        ///
        /// @param starts The starts, which hold the rules of `shape_breach`.
        /// @param indices The indices.
        /// @param values The values, one per index.
        /// @return The first breach; absent where the entries are a matrix's.
        [[nodiscard]] static std::optional<MatrixBreach> entry_breach(const std::vector<std::size_t>& starts,
                                                                      const std::vector<I>& indices,
                                                                      const std::vector<double>& values)
        {
            std::vector<IndexPlace<I>> scratch;
            for (std::size_t vector = 0; vector + 1 < starts.size(); ++vector)
            {
                DCHECK(vector + 1 < starts.size())
                    << "a vector, " << vector << ", should have a start and an end among the " << starts.size();
                const std::size_t start = starts[vector];
                const std::size_t end = starts[vector + 1];
                // The starts never decrease and end at the count of entries, which `shape_breach` checked.
                DCHECK(start <= end && end <= indices.size() && end <= values.size())
                    << "the vector " << vector << " should start at " << start << " and end at " << end
                    << ", within the " << indices.size() << " entries given";
                const std::span<const I> vector_indices = std::span<const I>(indices).subspan(start, end - start);
                const std::span<const double> vector_values =
                    std::span<const double>(values).subspan(start, end - start);

                const std::optional<std::size_t> value_place = first_value_breach_in(vector_values);
                const std::optional<RepeatedIndex<I>> repeated = first_repeated_index(vector_indices, scratch);
                if (value_place.has_value() && (!repeated.has_value() || *value_place <= repeated->second))
                {
                    const std::size_t entry = start + *value_place;
                    DCHECK(entry < values.size())
                        << "an entry, " << entry << ", should lie within the " << values.size() << " given";
                    return value_breach(vector, entry, indices[entry], values[entry]);
                }
                if (repeated.has_value())
                {
                    return twice_breach(vector, start + repeated->first, start + repeated->second, repeated->index);
                }
            }
            return std::nullopt;
        }

        /// The place of the first of `values` that is not finite or is zero.
        ///
        /// @param values The values of one vector.
        /// @return The place; absent where every one is finite and not zero.
        [[nodiscard]] static std::optional<std::size_t> first_value_breach_in(const std::span<const double> values)
        {
            const auto found = std::ranges::find_if(values, [](const double value)
            {
                return !is_finite(value) || value == 0.0;
            });
            if (found == values.end())
            {
                return std::nullopt;
            }
            // Exact: an iterator found in a range lies at or after its start.
            return static_cast<std::size_t>(found - values.begin());
        }

        // The makers of the breaches are cold, since each builds the text of a refusal once per refused matrix, and
        // never inlined, since each turns values into text.

        /// The breach of indices and values of different lengths.
        ///
        /// @param index_count The count of indices.
        /// @param value_count The count of values.
        /// @return The breach.
        HYLIX_COLD HYLIX_NOINLINE static MatrixBreach lengths_breach(const std::size_t index_count,
                                                                     const std::size_t value_count)
        {
            return MatrixBreach{
                .rule = MatrixRule::kLengthsDiffer,
                .vector = std::nullopt,
                .entry = std::nullopt,
                .text = absl::StrCat(index_count, " indices and ", value_count, " values are given"),
            };
        }

        /// The breach of no start.
        ///
        /// @return The breach.
        HYLIX_COLD HYLIX_NOINLINE static MatrixBreach no_start_breach()
        {
            return MatrixBreach{
                .rule = MatrixRule::kNoStart,
                .vector = std::nullopt,
                .entry = std::nullopt,
                .text = absl::StrCat("no start is given; a matrix of no ", vector_word(), "s has the one start 0"),
            };
        }

        /// The breach of a first start that is not 0.
        ///
        /// @param start The first start.
        /// @return The breach.
        HYLIX_COLD HYLIX_NOINLINE static MatrixBreach first_start_breach(const std::size_t start)
        {
            return MatrixBreach{
                .rule = MatrixRule::kFirstStartNotZero,
                .vector = 0,
                .entry = std::nullopt,
                .text = absl::StrCat(vector_word(), " 0 starts at ", start, ", not at 0"),
            };
        }

        /// The breach of a start before the one before it.
        ///
        /// @param vector The vector whose start it is.
        /// @param start Its start.
        /// @param previous The start of the vector before.
        /// @return The breach.
        HYLIX_COLD HYLIX_NOINLINE static MatrixBreach decrease_breach(const std::size_t vector, const std::size_t start,
                                                                      const std::size_t previous)
        {
            return MatrixBreach{
                .rule = MatrixRule::kStartDecreases,
                .vector = vector,
                .entry = std::nullopt,
                .text = absl::StrCat(vector_word(), " ", vector, " starts at ", start, ", before ", vector_word(), " ",
                                     vector - 1, " starts at ", previous),
            };
        }

        /// The breach of a last start that is not the count of entries.
        ///
        /// @param vector_count The count of vectors the starts give.
        /// @param end The last start.
        /// @param entry_count The count of entries.
        /// @return The breach.
        HYLIX_COLD HYLIX_NOINLINE static MatrixBreach end_breach(const std::size_t vector_count, const std::size_t end,
                                                                 const std::size_t entry_count)
        {
            if (vector_count == 0)
            {
                return MatrixBreach{
                    .rule = MatrixRule::kEndNotEntryCount,
                    .vector = std::nullopt,
                    .entry = std::nullopt,
                    .text = absl::StrCat("no ", vector_word(), " is given, but ", entry_count, " entries are"),
                };
            }
            return MatrixBreach{
                .rule = MatrixRule::kEndNotEntryCount,
                .vector = vector_count - 1,
                .entry = std::nullopt,
                .text = absl::StrCat("the last ", vector_word(), ", ", vector_count - 1, ", ends at ", end, ", but ",
                                     entry_count, " entries are given"),
            };
        }

        /// The breach of a value that is not finite or is zero: `kValueNotFinite` or `kValueZero`.
        ///
        /// @param vector The vector.
        /// @param entry The entry.
        /// @param index The index of the entry.
        /// @param value Its value, infinite, NaN or zero.
        /// @return The breach.
        HYLIX_COLD HYLIX_NOINLINE static MatrixBreach value_breach(const std::size_t vector, const std::size_t entry,
                                                                   const I index, const double value)
        {
            const bool zero = value == 0.0;
            return MatrixBreach{
                .rule = zero ? MatrixRule::kValueZero : MatrixRule::kValueNotFinite,
                .vector = vector,
                .entry = entry,
                // A zero of either sign reads 0; Abseil writes an infinity and a NaN as `inf`, `-inf` and `nan`.
                .text = absl::StrCat(vector_word(), " ", vector, " holds ", index, " with the value ",
                                     zero ? std::string("0") : absl::StrCat(value), ", at entry ", entry),
            };
        }

        /// The breach of an index held twice in one vector.
        ///
        /// @param vector The vector.
        /// @param first The entry the index stood at first.
        /// @param second The entry it stands at again.
        /// @param index The index.
        /// @return The breach.
        HYLIX_COLD HYLIX_NOINLINE static MatrixBreach twice_breach(const std::size_t vector, const std::size_t first,
                                                                   const std::size_t second, const I index)
        {
            return MatrixBreach{
                .rule = MatrixRule::kIndexTwice,
                .vector = vector,
                .entry = second,
                .text = absl::StrCat(vector_word(), " ", vector, " holds ", index, " twice, at entries ", first,
                                     " and ", second),
            };
        }

        /// Appends the entries of `vector`, which may be a vector of this matrix: then each entry is copied by its
        /// place in the arrays, after room is made, so that growing them ends nothing still read.
        ///
        /// @param vector The vector.
        void append_vector(const CompressedVector<I> vector)
        {
            const std::optional<std::size_t> index_offset = offset_in(indices_, vector.indices());
            const std::optional<std::size_t> value_offset = offset_in(values_, vector.values());
            if (!index_offset.has_value() && !value_offset.has_value())
            {
                push_entries(vector);
                return;
            }
            if (!index_offset.has_value() || !value_offset.has_value())
            {
                // Half of it views this matrix and half does not: no vector of this matrix, read whole first.
                staged_.assign(vector.begin(), vector.end());
                push_entries(staged_);
                return;
            }

            const std::size_t count = vector.size();
            make_room(count);
            for (std::size_t entry = 0; entry < count; ++entry)
            {
                DCHECK(*index_offset + entry < indices_.size() && *value_offset + entry < values_.size())
                    << "an entry, " << entry << ", of a vector of this matrix should lie within its " << indices_.size()
                    << " entries";
                // No reallocation: `make_room` made room for every entry, so the element read stays where it is.
                indices_.push_back(indices_[*index_offset + entry]);
                values_.push_back(values_[*value_offset + entry]);
            }
        }

        /// Appends each entry of `entries`, which views nothing of this matrix.
        ///
        /// @tparam Entries The type of the range of entries.
        /// @param entries The entries.
        template<typename Entries>
            requires(std::ranges::input_range<const Entries> &&
                     std::convertible_to<std::ranges::range_reference_t<const Entries>, Entry<I>>)
        void push_entries(const Entries& entries)
        {
            for (auto&& element : entries)
            {
                const Entry<I> entry = element;
                indices_.push_back(entry.id);
                values_.push_back(entry.value);
            }
        }

        /// Makes room for `count` more entries, growing the arrays geometrically, so that appending them moves
        /// nothing.
        ///
        /// @param count The number of entries to come.
        void make_room(const std::size_t count)
        {
            const std::size_t needed = indices_.size() + count;
            if (needed > indices_.capacity() || needed > values_.capacity())
            {
                const std::size_t room = std::max(needed, 2 * indices_.capacity());
                indices_.reserve(room);
                values_.reserve(room);
            }
        }

        /// The offset of `part` in `whole`, where it lies within it.
        ///
        /// @tparam T The type of an element.
        /// @param whole An array of this matrix.
        /// @param part A view that may lie within it.
        /// @return The place of its first element in `whole`; absent where it is empty or lies outside.
        template<typename T>
            requires(std::is_object_v<T>)
        [[nodiscard]] static std::optional<std::size_t> offset_in(const std::vector<T>& whole,
                                                                  const std::span<const T> part)
        {
            const T* const first = whole.data();
            const T* const last = whole.data() + whole.size();
            // `std::less` orders any two pointers, those into different arrays among them.
            if (part.empty() || std::less<const T*>{}(part.data(), first) || !std::less<const T*>{}(part.data(), last))
            {
                return std::nullopt;
            }
            // Exact: the view starts within the array, so at or after its first element.
            return static_cast<std::size_t>(part.data() - first);
        }

        /// The place of the first entry from `first` on whose value is not finite or is zero; for the check of
        /// `append`.
        ///
        /// @param first The first entry appended.
        /// @return The place; absent where there is none.
        [[nodiscard]] std::optional<std::size_t> first_value_breach(const std::size_t first) const
        {
            DCHECK(first <= values_.size())
                << "the first entry appended, " << first << ", should lie within the " << values_.size() << " held";
            const std::optional<std::size_t> place =
                first_value_breach_in(std::span<const double>(values_).subspan(first));
            if (!place.has_value())
            {
                return std::nullopt;
            }
            return first + *place;
        }

        /// The index that stands twice among the entries from `first` on; for the check of `append`.
        /// `O(entries log entries)`, and it allocates.
        ///
        /// @param first The first entry appended.
        /// @return The index and its places; absent where there is none.
        [[nodiscard]] std::optional<RepeatedIndex<I>> first_repeated_after(const std::size_t first) const
        {
            DCHECK(first <= indices_.size())
                << "the first entry appended, " << first << ", should lie within the " << indices_.size() << " held";
            std::vector<IndexPlace<I>> scratch;
            return first_repeated_index(std::span<const I>(indices_).subspan(first), scratch);
        }

        /// The start of each vector and the end of the last; empty in a matrix of no vector made by default or moved
        /// from.
        std::vector<std::size_t> starts_;
        /// The index of each entry.
        std::vector<I> indices_;
        /// The value of each entry.
        std::vector<double> values_;
        /// The entries of a range `append` reads whole before it appends them; cleared before each use.
        std::vector<Entry<I>> staged_;
    };

    /// A set of rows: each vector is a row over variables.
    using CompressedRows = CompressedMatrix<VariableId>;
    /// A set of columns: each vector is a column over constraints.
    using CompressedColumns = CompressedMatrix<ConstraintId>;
} // namespace hylix

/// `std::format` prints a breach as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::MatrixBreach>
{
public:
    /// Reads the specification of the text, as for a string.
    ///
    /// @param context The specification.
    /// @return The end of the specification read.
    constexpr std::format_parse_context::iterator parse(std::format_parse_context& context)
    {
        return text_formatter_.parse(context);
    }

    /// Writes the sentence of the breach into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param breach The breach to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::MatrixBreach& breach,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(breach), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::hash` hashes a breach as `AbslHashValue` does.
template<>
struct std::hash<hylix::MatrixBreach>
{
    /// The hash of `breach`.
    ///
    /// @param breach The breach to hash.
    /// @return The hash `absl::Hash` gives the breach.
    [[nodiscard]] std::size_t operator()(const hylix::MatrixBreach& breach) const
    {
        return absl::Hash<hylix::MatrixBreach>{}(breach);
    }
};

// The standard invites a specialisation of `enable_borrowed_range` for a type of the program, and Doxygen finds it
// only within its namespace.
namespace std::ranges // NOLINT(bugprone-std-namespace-modification)
{
    /// A compressed vector is a borrowed range: its iterators hold the arrays they read, not the view.
    template<typename I>
        requires(hylix::Index<I>)
    inline constexpr bool enable_borrowed_range<hylix::CompressedVector<I>> = true;
} // namespace std::ranges

namespace hylix
{
    static_assert(std::ranges::random_access_range<CompressedVector<VariableId>>);
    static_assert(std::ranges::sized_range<CompressedVector<VariableId>>);
    static_assert(std::ranges::borrowed_range<CompressedVector<VariableId>>);
    static_assert(std::ranges::random_access_range<CompressedRows> && std::ranges::sized_range<CompressedRows>);
    static_assert(!std::ranges::borrowed_range<CompressedRows>);
    static_assert(std::formattable<MatrixBreach, char>);
} // namespace hylix

#endif // HYLIX_MATRIX_COMPRESSED_MATRIX_H_4DF1324F_1699_413C_BF23_DD0A1A41F868
