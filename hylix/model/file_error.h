// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// Why a model's file was refused: why a read was, `ReadFailure`, and why a write was, `WriteFailure`, and the refusal
/// itself, `FileError<Failure>`, with its two forms, `ReadError` and `WriteError`.
///
/// A file is data from outside the model: whether it exists, opens, is of a format HiGHS takes, and holds what HiGHS
/// and the library take, no caller holds by construction, so `Model::read` and `Model::write` refuse it in every build
/// and say which case it was. A refusal holds its case and a sentence that gives the offending values, the path among
/// them, and prints as that sentence. A failure prints as its words, a value that is no enumerator as its number; a
/// refusal hashes by its case and its sentence. Each prints through `AbslStringify`, `std::formatter` and `operator<<`.
///
/// The file uses `printing.h` and `attributes.h` of the library, and Abseil's printing and hashing. The model uses it;
/// `hylix.h` names it.

#ifndef HYLIX_MODEL_FILE_ERROR_H_9590CB73_A4FE_4689_8FC0_A6A7E0174D9E
#define HYLIX_MODEL_FILE_ERROR_H_9590CB73_A4FE_4689_8FC0_A6A7E0174D9E

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <ostream>
#include <string>
#include <utility>

#include "absl/hash/hash.h"
#include "absl/strings/str_cat.h"

#include "hylix/foundation/attributes.h"
#include "hylix/foundation/printing.h"

namespace hylix
{
    /// Why a model could not be read from a file. It prints as its words.
    enum class ReadFailure : std::uint8_t
    {
        /// No file stands at the path, or what stands there is no file but a directory: `no such file`.
        kNoSuchFile,
        /// A file stands at the path, but it cannot be opened for reading: `cannot open`.
        kCannotOpen,
        /// The name of the file names no format HiGHS reads: its extension, after the last full stop of the path, is
        /// neither `mps` nor `lp` in any case. A compressed file, `.mps.gz`, is among these: the build has no zlib:
        /// `format not read`.
        kFormatNotRead,
        /// HiGHS did not take the file, and answers every reason alike: its reader of the format found it malformed,
        /// or found in it what neither of HiGHS's readers reads (SOS sets, indicator rows, quadratic rows, cones, and
        /// in MPS the sections of lazy and user cuts, general constraints and piecewise-linear functions); or HiGHS
        /// refused what it read, a bound or a coefficient beyond the limits of a new model: `malformed`.
        kMalformed,
        /// The file holds a quadratic objective, which the library does not hold: `quadratic objective`.
        kQuadraticObjective,
        /// The file holds a semi-continuous or a semi-integer variable, which the library does not hold:
        /// `semi-continuous or semi-integer variable`.
        kSemiVariable,
        /// The file holds a cost at or beyond the infinite cost of a model, which HiGHS takes as infinite and the
        /// library does not hold: `infinite cost`.
        kInfiniteCost,
    };

    /// Why a model could not be written to a file. It prints as its words.
    enum class WriteFailure : std::uint8_t
    {
        /// The name of the file names no format HiGHS writes: its extension is neither `mps` nor `lp` in any case:
        /// `format not written`.
        kFormatNotWritten,
        /// A name the model holds would not be read back as it was written: the format cannot hold it, or its reader
        /// reads it as something else, a keyword, a number or a marker: `name not read back`.
        kNameNotReadBack,
        /// Two variables, or two constraints, hold one name, or one holds the name HiGHS's writer gives an element
        /// that has none: `name held twice`.
        kNameHeldTwice,
        /// A constraint has neither bound, which neither format holds: `constraint with no bound`.
        kConstraintWithNoBound,
        /// A constraint has two different finite bounds, which the LP format writes as two constraints:
        /// `constraint with two bounds`.
        kConstraintWithTwoBounds,
        /// A continuous variable has no cost, no entry and the default bounds, which the LP format leaves out:
        /// `variable not written`.
        kVariableNotWritten,
        /// An integer variable has no cost, no entry and bounds equal or both infinite, whose kind the MPS format
        /// loses: `kind not written`.
        kKindNotWritten,
        /// HiGHS could not open the file for writing, as where its directory does not exist: `cannot write`.
        kCannotWrite,
    };

    /// What a refusal of a file can be of: a failure of a read or of a write.
    ///
    /// @tparam F The type asked about.
    template<typename F>
    concept FileFailure = std::same_as<F, ReadFailure> || std::same_as<F, WriteFailure>;

    /// Prints the failure as its words: `no such file`, `malformed`; a value that is no enumerator as its number.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param failure The failure to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const ReadFailure failure)
    {
        switch (failure)
        {
        case ReadFailure::kNoSuchFile:
            sink.Append("no such file");
            return;
        case ReadFailure::kCannotOpen:
            sink.Append("cannot open");
            return;
        case ReadFailure::kFormatNotRead:
            sink.Append("format not read");
            return;
        case ReadFailure::kMalformed:
            sink.Append("malformed");
            return;
        case ReadFailure::kQuadraticObjective:
            sink.Append("quadratic objective");
            return;
        case ReadFailure::kSemiVariable:
            sink.Append("semi-continuous or semi-integer variable");
            return;
        case ReadFailure::kInfiniteCost:
            sink.Append("infinite cost");
            return;
        }
        sink.Append(absl::StrCat(static_cast<unsigned int>(failure)));
    }

    /// Prints the failure as its words: `format not written`, `cannot write`; a value that is no enumerator as its
    /// number.
    ///
    /// @tparam Sink The sink the text is written into.
    /// @param sink The sink the text is written into.
    /// @param failure The failure to print.
    template<typename Sink>
        requires(StringifySink<Sink>)
    HYLIX_NOINLINE void AbslStringify(Sink& sink, const WriteFailure failure)
    {
        switch (failure)
        {
        case WriteFailure::kFormatNotWritten:
            sink.Append("format not written");
            return;
        case WriteFailure::kNameNotReadBack:
            sink.Append("name not read back");
            return;
        case WriteFailure::kNameHeldTwice:
            sink.Append("name held twice");
            return;
        case WriteFailure::kConstraintWithNoBound:
            sink.Append("constraint with no bound");
            return;
        case WriteFailure::kConstraintWithTwoBounds:
            sink.Append("constraint with two bounds");
            return;
        case WriteFailure::kVariableNotWritten:
            sink.Append("variable not written");
            return;
        case WriteFailure::kKindNotWritten:
            sink.Append("kind not written");
            return;
        case WriteFailure::kCannotWrite:
            sink.Append("cannot write");
            return;
        }
        sink.Append(absl::StrCat(static_cast<unsigned int>(failure)));
    }

    /// Writes the text `AbslStringify` writes, `malformed`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param failure The failure to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const ReadFailure failure)
    {
        return stream << absl::StrCat(failure);
    }

    /// Writes the text `AbslStringify` writes, `cannot write`, into `stream`.
    ///
    /// @param stream The stream the text is written into.
    /// @param failure The failure to print.
    /// @return `stream`.
    HYLIX_NOINLINE inline std::ostream& operator<<(std::ostream& stream, const WriteFailure failure)
    {
        return stream << absl::StrCat(failure);
    }

    /// Why a model's file was refused: the case, and a sentence that gives the offending values, the path among them.
    /// Plain data; it prints as its sentence. A read is refused with a `ReadError`, a write with a `WriteError`.
    ///
    /// @tparam F The failure: `ReadFailure` or `WriteFailure`.
    template<typename F>
        requires(FileFailure<F>)
    struct FileError
    {
        /// The case.
        F failure;
        /// What went wrong, with the path and the offending values: `there is no file at "model.mps"`.
        std::string text;

        /// Whether two refusals are of one case, with one sentence.
        friend bool operator==(const FileError&, const FileError&) = default;

        /// Hashes the members `operator==` compares.
        ///
        /// @tparam State The state of the hash.
        /// @param state The state of the hash.
        /// @param error The refusal to hash.
        /// @return The state with the refusal combined into it.
        template<typename State>
            requires(HashState<State>)
        friend State AbslHashValue(State state, const FileError& error)
        {
            return State::combine(std::move(state), error.failure, error.text);
        }

        /// Prints the refusal as its sentence.
        ///
        /// @tparam Sink The sink the text is written into.
        /// @param sink The sink the text is written into.
        /// @param error The refusal to print.
        template<typename Sink>
            requires(StringifySink<Sink>)
        HYLIX_NOINLINE friend void AbslStringify(Sink& sink, const FileError& error)
        {
            sink.Append(error.text);
        }

        /// Writes the sentence `AbslStringify` writes into `stream`.
        ///
        /// @param stream The stream the text is written into.
        /// @param error The refusal to print.
        /// @return `stream`.
        HYLIX_NOINLINE friend std::ostream& operator<<(std::ostream& stream, const FileError& error)
        {
            return stream << absl::StrCat(error);
        }
    };

    /// Why a model could not be read from a file.
    using ReadError = FileError<ReadFailure>;

    /// Why a model could not be written to a file.
    using WriteError = FileError<WriteFailure>;
} // namespace hylix

/// `std::format` prints a failure of a read as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::ReadFailure>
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

    /// Writes the words of the failure into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param failure The failure to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::ReadFailure failure,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(failure), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints a failure of a write as `AbslStringify` does, and takes the specification of a string.
template<>
struct std::formatter<hylix::WriteFailure>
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

    /// Writes the words of the failure into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param failure The failure to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::WriteFailure failure,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(failure), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::format` prints a refusal of a file as `AbslStringify` does, and takes the specification of a string.
///
/// @tparam F The failure of the refusal.
template<typename F>
    requires(hylix::FileFailure<F>)
struct std::formatter<hylix::FileError<F>>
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

    /// Writes the sentence of the refusal into `context`.
    ///
    /// @tparam FormatContext The context of the formatting, of `char`.
    /// @param error The refusal to print.
    /// @param context The context of the formatting.
    /// @return The end of the text written.
    template<typename FormatContext>
        requires(std::same_as<typename FormatContext::char_type, char>)
    HYLIX_NOINLINE typename FormatContext::iterator format(const hylix::FileError<F>& error,
                                                           FormatContext& context) const
    {
        return text_formatter_.format(absl::StrCat(error), context);
    }

private:
    /// The formatter of the text, which holds the specification.
    std::formatter<std::string> text_formatter_;
};

/// `std::hash` hashes a refusal of a file as `absl::Hash` does.
///
/// @tparam F The failure of the refusal.
template<typename F>
    requires(hylix::FileFailure<F>)
struct std::hash<hylix::FileError<F>>
{
    /// The hash of `error`.
    ///
    /// @param error The refusal to hash.
    /// @return The hash `absl::Hash` gives the refusal.
    [[nodiscard]] std::size_t operator()(const hylix::FileError<F>& error) const
    {
        return absl::Hash<hylix::FileError<F>>{}(error);
    }
};

namespace hylix
{
    static_assert(std::formattable<ReadFailure, char> && std::formattable<WriteFailure, char> &&
                  std::formattable<ReadError, char> && std::formattable<WriteError, char>);
} // namespace hylix

#endif // HYLIX_MODEL_FILE_ERROR_H_9590CB73_A4FE_4689_8FC0_A6A7E0174D9E
