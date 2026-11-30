// Copyright 2026 Felix Kahle
// SPDX-License-Identifier: MIT OR Apache-2.0

// Why a model's file was refused, by its type: how each failure prints, how a refusal prints and hashes, and that a
// refusal of a read and one of a write are two types. Which refusal a read or a write gives is tested with the model's
// files, in `model/model_file_test.cc`.

#include <concepts>
#include <format>
#include <functional>
#include <sstream>
#include <string>

#include "absl/hash/hash.h"
#include "absl/strings/str_cat.h"
#include "gtest/gtest.h"

#include "hylix/model/file_error.h"

namespace hylix
{
    namespace
    {
        static_assert(!std::same_as<ReadError, WriteError>);
        static_assert(!std::convertible_to<ReadError, WriteError> && !std::convertible_to<WriteError, ReadError>);
        static_assert(std::regular<ReadError> && std::regular<WriteError>);
        static_assert(std::formattable<ReadError, char> && std::formattable<WriteError, char>);
        static_assert(std::formattable<ReadFailure, char> && std::formattable<WriteFailure, char>);

        TEST(ReadFailureTest, EachFailurePrintsAsItsWords)
        {
            EXPECT_EQ(absl::StrCat(ReadFailure::kNoSuchFile), "no such file");
            EXPECT_EQ(absl::StrCat(ReadFailure::kCannotOpen), "cannot open");
            EXPECT_EQ(absl::StrCat(ReadFailure::kFormatNotRead), "format not read");
            EXPECT_EQ(absl::StrCat(ReadFailure::kMalformed), "malformed");
            EXPECT_EQ(absl::StrCat(ReadFailure::kQuadraticObjective), "quadratic objective");
            EXPECT_EQ(absl::StrCat(ReadFailure::kSemiVariable), "semi-continuous or semi-integer variable");
            EXPECT_EQ(absl::StrCat(ReadFailure::kInfiniteCost), "infinite cost");
        }

        TEST(WriteFailureTest, EachFailurePrintsAsItsWords)
        {
            EXPECT_EQ(absl::StrCat(WriteFailure::kFormatNotWritten), "format not written");
            EXPECT_EQ(absl::StrCat(WriteFailure::kNameNotReadBack), "name not read back");
            EXPECT_EQ(absl::StrCat(WriteFailure::kNameHeldTwice), "name held twice");
            EXPECT_EQ(absl::StrCat(WriteFailure::kConstraintWithNoBound), "constraint with no bound");
            EXPECT_EQ(absl::StrCat(WriteFailure::kConstraintWithTwoBounds), "constraint with two bounds");
            EXPECT_EQ(absl::StrCat(WriteFailure::kVariableNotWritten), "variable not written");
            EXPECT_EQ(absl::StrCat(WriteFailure::kKindNotWritten), "kind not written");
            EXPECT_EQ(absl::StrCat(WriteFailure::kCannotWrite), "cannot write");
        }

        TEST(ReadFailureTest, EveryWayOfPrintingGivesTheSameText)
        {
            std::ostringstream stream;
            stream << ReadFailure::kMalformed << ' ' << WriteFailure::kCannotWrite;

            EXPECT_EQ(stream.str(), "malformed cannot write");
            EXPECT_EQ(std::format("{}", ReadFailure::kNoSuchFile), "no such file");
            EXPECT_EQ(std::format("[{:>14}]", WriteFailure::kCannotWrite), "[  cannot write]");
        }

        TEST(ReadFailureTest, AValueThatIsNoEnumeratorPrintsAsItsNumber)
        {
            EXPECT_EQ(absl::StrCat(static_cast<ReadFailure>(17)), "17");
            EXPECT_EQ(absl::StrCat(static_cast<WriteFailure>(17)), "17");
        }

        TEST(FileErrorTest, AnErrorPrintsAsItsSentenceEveryWay)
        {
            const ReadError error{
                .failure = ReadFailure::kNoSuchFile,
                .text = "there is no file at `model.mps`",
            };
            std::ostringstream stream;
            stream << error;

            EXPECT_EQ(absl::StrCat(error), "there is no file at `model.mps`");
            EXPECT_EQ(stream.str(), "there is no file at `model.mps`");
            EXPECT_EQ(std::format("{}", error), "there is no file at `model.mps`");
            EXPECT_EQ(std::format("[{:>6}]", WriteError{.failure = WriteFailure::kCannotWrite, .text = "no"}),
                      "[    no]");
        }

        TEST(FileErrorTest, ErrorsAreEqualWhereTheirFailureAndTextAre)
        {
            const WriteError error{.failure = WriteFailure::kCannotWrite, .text = "a"};

            EXPECT_EQ(error, (WriteError{.failure = WriteFailure::kCannotWrite, .text = "a"}));
            EXPECT_NE(error, (WriteError{.failure = WriteFailure::kFormatNotWritten, .text = "a"}));
            EXPECT_NE(error, (WriteError{.failure = WriteFailure::kCannotWrite, .text = "b"}));
        }

        TEST(FileErrorTest, EqualErrorsHashAlikeAndStdHashHashesAsTheHookDoes)
        {
            const ReadError error{.failure = ReadFailure::kMalformed, .text = "a"};
            const ReadError same{.failure = ReadFailure::kMalformed, .text = "a"};
            const ReadError other_failure{.failure = ReadFailure::kCannotOpen, .text = "a"};
            const ReadError other_text{.failure = ReadFailure::kMalformed, .text = "b"};

            EXPECT_EQ(absl::Hash<ReadError>{}(error), absl::Hash<ReadError>{}(same));
            EXPECT_NE(absl::Hash<ReadError>{}(error), absl::Hash<ReadError>{}(other_failure));
            EXPECT_NE(absl::Hash<ReadError>{}(error), absl::Hash<ReadError>{}(other_text));
            EXPECT_EQ(std::hash<ReadError>{}(error), absl::Hash<ReadError>{}(error));
            EXPECT_EQ(std::hash<WriteError>{}(WriteError{.failure = WriteFailure::kCannotWrite, .text = "a"}),
                      (absl::Hash<WriteError>{}(WriteError{.failure = WriteFailure::kCannotWrite, .text = "a"})));
        }
    } // namespace
} // namespace hylix
