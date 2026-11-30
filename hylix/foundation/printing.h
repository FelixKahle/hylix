// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// What the hooks of printing and hashing ask of the sink and the state Abseil hands them, and how a number prints.
///
/// A type of the library that prints has a `friend` function template `AbslStringify(Sink&, value)`, and one that
/// hashes has `AbslHashValue(State, value)`; `std::formatter` and `operator<<` delegate to the first, and `std::hash`
/// to the second. The template parameters of the two hooks are bounded by the concepts of this file, which state the
/// calls each hook makes. `stringify_number` writes a `double` to such a sink, and every printing type that holds a
/// number writes it so. `TextSink` is such a sink over a `std::string`, for text built of pieces.
///
/// The map `hylix.h` lends it: a user who names the elements of a map by keys of a type of their own writes that
/// type's `AbslStringify`, its sink bounded by `StringifySink`, as the library's own types do.
///
/// The file uses `attributes.h` of the library, and Abseil's checks. Every type that prints or hashes uses it.

#ifndef HYLIX_FOUNDATION_PRINTING_H_713013ED_538B_4A6A_8229_B5B17617A272
#define HYLIX_FOUNDATION_PRINTING_H_713013ED_538B_4A6A_8229_B5B17617A272

#include <array>
#include <charconv>
#include <concepts>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "absl/log/check.h"

#include "hylix/foundation/attributes.h"

namespace hylix
{
    /// A sink that `AbslStringify` writes a value's text into: it takes a piece of text by `sink.Append(piece)`, and
    /// by `AbslFormatFlush(&sink, piece)`.
    ///
    /// The two calls are the contract of Abseil's own sinks, those of `absl::StrCat`, `absl::StrFormat` and of the
    /// stream of a check, and a hook may write either way: by `sink.Append(piece)`, or by `absl::Format(&sink, ...)`,
    /// which flushes through the second.
    ///
    /// @tparam Sink The type of the sink.
    template<typename Sink>
    concept StringifySink = requires(Sink& sink, std::string_view piece) {
        sink.Append(piece);
        AbslFormatFlush(&sink, piece);
    };

    /// The sink that appends each piece to a string it points to: the sink of a text the library builds of pieces and
    /// numbers. It writes through its pointer, so it is movable and not copyable.
    ///
    /// @invariant It points to the string its maker was handed, never null, which outlives it and is written through
    ///     nothing else while it is in use.
    class TextSink
    {
    public:
        /// The sink that appends to `text`.
        ///
        /// @param text The string to append to.
        explicit TextSink(std::string& text HYLIX_LIFETIME_BOUND)
            : text_(std::addressof(text))
        {
        }

        /// Not copyable: it writes through its pointer.
        TextSink(const TextSink&) = delete;
        /// Not copyable: it writes through its pointer.
        ///
        /// @return This sink.
        TextSink& operator=(const TextSink&) = delete;
        /// Moves the pointer.
        TextSink(TextSink&&) noexcept = default;
        /// Moves the pointer.
        ///
        /// @return This sink.
        TextSink& operator=(TextSink&&) noexcept = default;
        /// Leaves the string as it is.
        ~TextSink() = default;

        /// Appends `piece`: the call of an Abseil sink.
        ///
        /// @param piece The text.
        void Append(const std::string_view piece)
        {
            text_->append(piece);
        }

        /// Appends `piece`: what `absl::Format` writes through.
        ///
        /// @param sink The sink.
        /// @param piece The text.
        friend void AbslFormatFlush(TextSink* const sink, const std::string_view piece)
        {
            sink->Append(piece);
        }

    private:
        /// The string appended to.
        std::string* text_;
    };

    /// A state that `AbslHashValue` combines a value's members into: `State::combine(std::move(state), member)`, for
    /// a `std::size_t` member, answers a `State`, the state that has taken the member in.
    ///
    /// That call is how a hook feeds the members its type's `operator==` compares into the hash; the concept asks it
    /// of a `std::size_t`, the value every id holds. It checks the shape of the call and no more: Abseil's `combine`
    /// is a template that takes a member of any type, so whether a member of another type hashes is for Abseil to
    /// say where the hook is instantiated. `absl::HashState` and the states `absl::Hash` hands a hook model it.
    ///
    /// @tparam State The type of the state.
    template<typename State>
    concept HashState = requires(State state, std::size_t member) {
        { State::combine(std::move(state), member) } -> std::same_as<State>;
    };

    /// Writes `value` to `sink` as the shortest text that reads back as the same `double`: the one way the library
    /// prints a number.
    ///
    /// `0.1` prints `0.1`, `123456789` prints `123456789` and `1e300` prints `1e+300`: fixed or scientific, whichever
    /// is shorter, as `std::to_chars` chooses. A zero of either sign prints `0`, an infinity `inf` or `-inf`, and a
    /// NaN `nan`, or `-nan` where its sign bit is set. Abseil's `%v` keeps six significant digits, under which two
    /// different numbers print alike. It allocates nothing.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into, after what it holds.
    /// @param value The number.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void stringify_number(Sink& sink, const double value)
    {
        if (value == 0.0)
        {
            sink.Append("0");
            return;
        }

        // The longest shortest form of a `double`, `-2.2250738585072014e-308`, has 24 characters.
        std::array<char, 32> text{};
        const std::to_chars_result written = std::to_chars(text.data(), text.data() + text.size(), value);
        DCHECK(written.ec == std::errc())
            << "the shortest form of a double should fit in " << text.size() << " characters";
        // Exact: `to_chars` writes forward from the start of the buffer, so the end is not before it.
        sink.Append(std::string_view(text.data(), static_cast<std::size_t>(written.ptr - text.data())));
    }
} // namespace hylix

#endif // HYLIX_FOUNDATION_PRINTING_H_713013ED_538B_4A6A_8229_B5B17617A272
