# Copyright 2026 Felix Kahle
# SPDX-License-Identifier: MIT OR Apache-2.0

"""Checks the C++ sources against the rules of the project that no compiler and no formatter holds.

    uv run python -m tools.check_sources [directory ...]

Run from the repository root; without arguments it reads `hylix/`, `examples/` and `benchmarks/`. It prints one
line per breach, as `path:line: rule: what is wrong`, and exits with 1 where there is one. The rules:

- `licence`: a file starts with the two lines of the copyright and the licence;
- `guard`: a header's guard is `HYLIX_<PATH>_H_<HASH>`, its path in upper case and a hash of the form of a UUID,
  opened by `#ifndef` and `#define` and closed by `#endif // <guard>` on the last line; no two headers share a hash;
- `include`: a quoted include is a path from the root of a project, never one beside the including file:
  `"hylix/..."` for a header of the library, `"absl/..."`, `"highs/..."`, `"gtest/..."`, `"gmock/..."` or
  `"benchmark/..."` for one of a dependency;
- `highs`: a header of HiGHS, and a header under `hylix/backend/`, which may include one, is included by a
  compiled file or by a file under `hylix/backend/` alone, never by a header a user's compiler could reach; and a
  header of HiGHS's `parallel/` folder is included by no file at all, since its inline code throws and catches;
- `requires`: a `template` head that declares a type parameter is followed by a `requires` clause, but the head of
  a concept, which the language forbids to constrain;
- `namespace`: a nested namespace is opened as one, `namespace hylix::testing`, never as a named namespace whose
  block opens with another named one; an anonymous namespace inside a named one is not nested so;
- `trailing-comma`: a braced list whose elements stand on lines of their own ends its last element with a comma,
  so that the formatter keeps one element per line: a `}` whose `{` is on an earlier line follows a comma, a
  brace, a semicolon, a colon, a line continuation or a preprocessor line, never an element;
- `vector-bool`: `std::vector<bool>` is not written;
- `extension`: a compiler extension, an attribute macro of another project or `NDEBUG` is named in `attributes.h`
  alone;
- `banned`: no exception is thrown or caught, no `using namespace`, no namespace `internal` or `detail`, no
  `extern template`, no `ABSL_`-prefixed check (the plain `DCHECK` and `CHECK` are the ones written);
- `product`: no source names the modelling product the library is measured against, in code or in a comment:
  what a user reads says what the library does, not what it resembles;
- `width`: a line has at most 120 characters, unless it holds a URL;
- `banner`: no comment draws a rule or heads a section with one, as `// -- Operators ------` does, in a source
  or in a build file (`CMakeLists.txt`, `cmake/`);
- `listed`: a header is named once in `CMakeLists.txt`, in one of the two file sets, unless it stands under
  `hylix/backend/` or `hylix/testing/`; a compiled file of the library is named there among the sources, and a
  test in a `hylix_add_test`.

Comments and string literals are not code: the rules on what is written skip them, and the rule on width does not.
"""

import re
import sys
from dataclasses import dataclass
from pathlib import Path

#: The first two lines of every source file.
LICENCE = ("// Copyright 2026 Felix Kahle", "// SPDX-License-Identifier: MIT OR Apache-2.0")

#: The most characters a line of C++ holds.
WIDTH = 120

#: The file that may name a compiler extension, by its path from the repository root.
ATTRIBUTES = "hylix/foundation/attributes.h"

#: The hash of a header guard: a UUID in upper case, its dashes as underscores.
HASH = r"[0-9A-F]{8}_[0-9A-F]{4}_[0-9A-F]{4}_[0-9A-F]{4}_[0-9A-F]{12}"

#: What only `attributes.h` may write, each with the name it is reported under.
EXTENSIONS = (
    (re.compile(r"__restrict\b|\b__restrict__\b"), "__restrict"),
    (re.compile(r"__attribute__"), "__attribute__"),
    (re.compile(r"__declspec\b"), "__declspec"),
    (re.compile(r"__forceinline\b"), "__forceinline"),
    (re.compile(r"__builtin_\w+"), "a compiler builtin"),
    (re.compile(r"\[\[\s*(assume|clang::|gnu::|msvc::)"), "an attribute of a compiler or [[assume]]"),
    (re.compile(r"\[\[\s*no_unique_address"), "[[no_unique_address]] (write HYLIX_NO_UNIQUE_ADDRESS)"),
    (re.compile(r"\bABSL_ATTRIBUTE_\w+|\bABSL_PREDICT_\w+|\bABSL_ASSUME\b"), "an attribute macro of Abseil"),
    (re.compile(r"\bNDEBUG\b"), "NDEBUG (ask HYLIX_ASSERTIONS_ON)"),
)

#: What no file writes, each with the name it is reported under.
#: The name of the modelling product the library is measured against, in any case, which no source carries.
PRODUCT = re.compile(r"gurobi", re.IGNORECASE)

BANNED = (
    (re.compile(r"\bthrow\b"), "throw"),
    (re.compile(r"\btry\b"), "try"),
    (re.compile(r"\bcatch\b"), "catch"),
    (re.compile(r"\busing\s+namespace\b"), "using namespace"),
    (re.compile(r"\bnamespace\s+(internal|detail)\b"), "a namespace named internal or detail"),
    (re.compile(r"\bextern\s+template\b"), "extern template"),
    (re.compile(r"\bABSL_D?CHECK\w*"), "an ABSL_-prefixed check (write DCHECK or CHECK)"),
)

#: The roots a quoted include starts at: the library's own, and those of its dependencies.
INCLUDE_ROOTS = ("hylix/", "absl/", "highs/", "gtest/", "gmock/", "benchmark/")

#: The roots of the headers that know HiGHS: its own, and the library's private ones that include them.
HIGHS_ROOTS = ("highs/", "hylix/backend/")

#: Where the library's private headers stand, which may include HiGHS.
BACKEND = "hylix/backend/"

#: The headers of HiGHS's scheduler, whose inline code cancels a task by throwing and catching.
HIGHS_SCHEDULER = "highs/parallel/"

#: The folders whose headers are in no file set of the build: the private ones, and those only tests use.
UNLISTED = ("hylix/backend/", "hylix/testing/")

#: The directories whose sources are checked where none is named: the library, its examples and its benchmarks.
DIRECTORIES = ("hylix", "examples", "benchmarks")

#: The file that lists the library's headers, sources and tests, by its path from the repository root.
BUILD_FILE = "CMakeLists.txt"

#: A comment line that draws a rule: five or more of one character that draws.
BANNER = re.compile(r"^[ \t]*(//|/\*|\*).*(-{5,}|={5,}|\*{5,}|#{5,}|~{5,})")

#: The same in a build file, whose comments open with `#`.
BUILD_BANNER = re.compile(r"^[ \t]*#.*(-{5,}|={5,}|\*{5,}|#{5,}|~{5,})")

QUOTED_INCLUDE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*"([^"\n]*)"', re.MULTILINE)
NESTED_NAMESPACE = re.compile(r"\bnamespace\s+[A-Za-z_][\w:]*\s*\{\s*namespace\s+[A-Za-z_]")
VECTOR_BOOL = re.compile(r"\bvector\s*<\s*bool\s*>")
TEMPLATE = re.compile(r"\btemplate\s*<")
TYPE_PARAMETER = re.compile(r"\b(typename|class)\b")
REQUIRES = re.compile(r"\s*requires\b")
CONCEPT = re.compile(r"\s*concept\b")


@dataclass(frozen=True, order=True)
class Breach:
    """One place where a file breaks a rule."""

    path: str
    line: int
    rule: str
    message: str

    def __str__(self) -> str:
        return f"{self.path}:{self.line}: {self.rule}: {self.message}"


def code_of(text: str) -> str:
    """`text` with every comment and every string or character literal blanked, its line breaks kept.

    What is left has the length and the lines of `text`, so a position in it is a position in `text`.
    """
    blanked = list(text)
    position = 0
    while position < len(text):
        two = text[position : position + 2]
        if two == "//":
            end = text.find("\n", position)
            end = len(text) if end == -1 else end
        elif two == "/*":
            close = text.find("*/", position + 2)
            end = len(text) if close == -1 else close + 2
        elif text[position] in "\"'":
            end = _literal_end(text, position)
        else:
            position += 1
            continue

        for index in range(position, end):
            if text[index] != "\n":
                blanked[index] = " "
        position = end

    return "".join(blanked)


def _literal_end(text: str, start: int) -> int:
    """The position after the string or character literal that opens at `start`, or after its line if it never closes.

    A `'` between two digits separates the digits of a number and opens nothing.
    """
    quote = text[start]
    if quote == "'" and start > 0 and text[start - 1].isalnum():
        return start + 1

    position = start + 1
    while position < len(text) and text[position] != "\n":
        if text[position] == "\\":
            position += 2
        elif text[position] == quote:
            return position + 1
        else:
            position += 1
    return position


def line_of(text: str, position: int) -> int:
    """The number of the line, from 1, that holds `position` of `text`."""
    return text.count("\n", 0, position) + 1


def guard_name(path: str) -> str:
    """The guard of the header at `path`, without its hash: `hylix/simplex/work.h` gives `HYLIX_SIMPLEX_WORK_H_`.

    The library's folder carries the project's name, so it is not written twice.
    """
    return re.sub(r"[^A-Z0-9]", "_", path.upper()) + "_"


def check_licence(path: str, text: str) -> list[Breach]:
    """A breach where `text` does not start with the two lines of the licence."""
    if tuple(text.split("\n")[:2]) == LICENCE:
        return []
    return [Breach(path, 1, "licence", "the file should start with the two lines of the copyright and the licence")]


def check_guard(path: str, text: str) -> list[Breach]:
    """The breaches of the header guard of the header `text` at `path`."""
    name = guard_name(path)
    opened = re.search(rf"^#ifndef ({re.escape(name)}{HASH})\n#define \1$", text, re.MULTILINE)
    if opened is None:
        message = f"the guard should be #ifndef and #define of {name}<HASH>, the hash a UUID in upper case"
        return [Breach(path, 1, "guard", message)]

    closing = f"#endif // {opened.group(1)}"
    lines = text.rstrip("\n").split("\n")
    if lines[-1] != closing:
        return [Breach(path, len(lines), "guard", f"the last line should be `{closing}`")]
    return []


def guard_hash(text: str) -> str | None:
    """The hash of the first header guard `text` opens, if it opens one."""
    opened = re.search(rf"^#ifndef \w+?_({HASH})$", text, re.MULTILINE)
    return None if opened is None else opened.group(1)


def check_includes(path: str, text: str) -> list[Breach]:
    """A breach for each quoted include of `text` that does not start at one of `INCLUDE_ROOTS`."""
    return [
        Breach(
            path,
            line_of(text, found.start(1)),
            "include",
            f'the include of "{found.group(1)}" should be a path from the root: "hylix/..."',
        )
        for found in QUOTED_INCLUDE.finditer(text)
        if not found.group(1).startswith(INCLUDE_ROOTS)
    ]


def check_highs(path: str, text: str) -> list[Breach]:
    """A breach for each include of a header that knows HiGHS, where `path` is a header a user could reach.

    A compiled file may include one, and so may a file under `hylix/backend/`: neither is ever read by the compiler
    of a user of the library. A header of HiGHS's scheduler is a breach in every file.
    """
    of_the_scheduler = [
        Breach(
            path,
            line_of(text, found.start(1)),
            "highs",
            f'"{found.group(1)}" throws and catches in inline code, which a file built without exceptions cannot hold;'
            " the scheduler is reached through the compiled calls of HiGHS",
        )
        for found in QUOTED_INCLUDE.finditer(text)
        if found.group(1).startswith(HIGHS_SCHEDULER)
    ]
    if path.endswith(".cc") or path.startswith(BACKEND):
        return of_the_scheduler
    return of_the_scheduler + [
        Breach(
            path,
            line_of(text, found.start(1)),
            "highs",
            f'"{found.group(1)}" knows HiGHS; only a compiled file or a file under {BACKEND} includes it',
        )
        for found in QUOTED_INCLUDE.finditer(text)
        if found.group(1).startswith(HIGHS_ROOTS) and not found.group(1).startswith(HIGHS_SCHEDULER)
    ]


def check_requires(path: str, text: str, code: str) -> list[Breach]:
    """A breach for each `template` head of `code` that declares a type parameter and is not followed by `requires`.

    The head of a concept is followed by `concept`: a concept cannot be constrained, and is itself the constraint.
    """
    breaches = []
    for head in TEMPLATE.finditer(code):
        end = _head_end(code, head.end())
        if end is None:
            breaches.append(Breach(path, line_of(text, head.start()), "requires", "the template head never closes"))
            continue

        parameters = code[head.end() : end - 1]
        if TYPE_PARAMETER.search(parameters) and not (REQUIRES.match(code, end) or CONCEPT.match(code, end)):
            message = "a template head with a type parameter should be followed by a requires clause"
            breaches.append(Breach(path, line_of(text, head.start()), "requires", message))
    return breaches


def _head_end(code: str, start: int) -> int | None:
    """The position after the `>` that closes the template head whose `<` ends at `start`, if it closes.

    Angle brackets nest, and round brackets hide the ones inside them, as in a default argument `(a > b)`.
    """
    angles = 1
    rounds = 0
    for position in range(start, len(code)):
        character = code[position]
        if character == "(":
            rounds += 1
        elif character == ")":
            rounds -= 1
        elif rounds == 0 and character == "<":
            angles += 1
        elif rounds == 0 and character == ">":
            angles -= 1
            if angles == 0:
                return position + 1
    return None


def check_namespaces(path: str, text: str, code: str) -> list[Breach]:
    """A breach for each named namespace of `code` whose block opens with another named namespace."""
    message = "a nested namespace should be opened as one: namespace outer::inner"
    return [
        Breach(path, line_of(text, found.start()), "namespace", message) for found in NESTED_NAMESPACE.finditer(code)
    ]


def check_trailing_commas(path: str, text: str, code: str) -> list[Breach]:
    """A breach for each `}` of `code` whose `{` is on an earlier line and which follows an element, not a comma.

    What may stand last before such a `}`: a comma, a brace, a semicolon, a colon (a label), a line continuation of
    a macro, or a preprocessor line. Anything else is the last element of a braced list written over several lines,
    which should end with a comma.
    """
    message = "the last element of a braced list over several lines should end with a comma"
    breaches = []
    opened: list[int] = []
    for position, character in enumerate(code):
        if character == "{":
            opened.append(position)
        elif character == "}" and opened:
            opening = opened.pop()
            if line_of(text, opening) == line_of(text, position):
                continue
            last = _last_code_before(code, position)
            if last is None or code[last] in ",{;}:\\" or _line_text(code, last).startswith("#"):
                continue
            breaches.append(Breach(path, line_of(text, position), "trailing-comma", message))
    return breaches


def _last_code_before(code: str, position: int) -> int | None:
    """The position of the last character of `code` before `position` that is not whitespace, if there is one."""
    index = position - 1
    while index >= 0 and code[index].isspace():
        index -= 1
    return index if index >= 0 else None


def _line_text(code: str, position: int) -> str:
    """The text of the line of `code` that holds `position`, stripped."""
    start = code.rfind("\n", 0, position) + 1
    end = code.find("\n", position)
    end = len(code) if end == -1 else end
    return code[start:end].strip()


def check_patterns(path: str, text: str, code: str) -> list[Breach]:
    """The breaches of the rules on what is written: `vector-bool`, `extension` and `banned`."""
    breaches = [
        Breach(path, line_of(text, found.start()), "vector-bool", "use std::vector<std::uint8_t> for flags")
        for found in VECTOR_BOOL.finditer(code)
    ]
    for pattern, name in BANNED:
        for found in pattern.finditer(code):
            breaches.append(Breach(path, line_of(text, found.start()), "banned", f"{name} is not written"))
    if path != ATTRIBUTES:
        for pattern, name in EXTENSIONS:
            for found in pattern.finditer(code):
                message = f"{name} is named in {ATTRIBUTES} alone; use a HYLIX_ macro"
                breaches.append(Breach(path, line_of(text, found.start()), "extension", message))
    return breaches


def check_products(path: str, text: str) -> list[Breach]:
    """A breach for each line of `text`, a comment's included, that names the product the library is measured against."""
    return [
        Breach(path, number, "product", "a source says what the library does, not which product it resembles")
        for number, line in enumerate(text.split("\n"), start=1)
        if PRODUCT.search(line)
    ]


def check_width(path: str, text: str) -> list[Breach]:
    """A breach for each line of `text` longer than `WIDTH` characters that holds no URL."""
    return [
        Breach(path, number, "width", f"the line has {len(line)} characters, more than {WIDTH}")
        for number, line in enumerate(text.split("\n"), start=1)
        if len(line) > WIDTH and "https://" not in line
    ]


def check_banners(path: str, text: str, banner: re.Pattern[str] = BANNER) -> list[Breach]:
    """A breach for each comment line of `text` that draws a rule, as a heading of a section does.

    `banner` is what such a line looks like in the language of `text`: `BANNER` in C++, `BUILD_BANNER` in a build
    file.
    """
    return [
        Breach(path, number, "banner", "a comment draws no rule and heads no section; a blank line separates groups")
        for number, line in enumerate(text.split("\n"), start=1)
        if banner.match(line)
    ]


def build_files(root: Path, directories: list[str]) -> list[Path]:
    """The build files of `root`: its own, those under `cmake/`, and each `CMakeLists.txt` under `directories`."""
    files = [root / BUILD_FILE, *sorted((root / "cmake").glob("*"))]
    for directory in directories:
        files += sorted((root / directory).rglob(BUILD_FILE))
    return [file for file in files if file.is_file()]


def check_file(path: str, text: str) -> list[Breach]:
    """Every breach of the source file `text` at `path`, a path from the repository root with forward slashes."""
    code = code_of(text)
    breaches = check_licence(path, text) + check_width(path, text) + check_includes(path, text)
    breaches += check_banners(path, text) + check_products(path, text)
    breaches += check_highs(path, text)
    if path.endswith(".h"):
        breaches += check_guard(path, text)
    breaches += check_requires(path, text, code) + check_namespaces(path, text, code)
    breaches += check_trailing_commas(path, text, code) + check_patterns(path, text, code)
    return sorted(breaches)


def check_hashes(headers: dict[str, str]) -> list[Breach]:
    """A breach for each header of `headers`, path to text, whose guard carries the hash of an earlier header."""
    breaches = []
    owners: dict[str, str] = {}
    for path in sorted(headers):
        found = guard_hash(headers[path])
        if found is None:
            continue
        if found in owners:
            message = f"the hash of the guard is the one of {owners[found]}; a header's hash is its own"
            breaches.append(Breach(path, 1, "guard", message))
        else:
            owners[found] = path
    return breaches


def check_listing(paths: list[str], build_file: str) -> list[Breach]:
    """A breach for each file of `paths` under `hylix/` that `build_file`, the text of the build file, does not list.

    A header is named exactly once, which is in one file set; a compiled file at least once. The headers under the
    folders of `UNLISTED` are in no file set and are not looked for. What stands outside `hylix/` has a build file
    of its own. A comment of the build file names nothing.
    """
    build_file = re.sub(r"#[^\n]*", "", build_file)
    breaches = []
    for path in sorted(paths):
        if not path.startswith("hylix/") or (path.endswith(".h") and path.startswith(UNLISTED)):
            continue

        count = len(re.findall(rf"(?<![\w/.]){re.escape(path)}(?![\w/.])", build_file))
        if path.endswith(".h") and count != 1:
            message = f"the header should be named once in {BUILD_FILE}, in one file set; it is named {count} times"
            breaches.append(Breach(path, 1, "listed", message))
        elif path.endswith(".cc") and count == 0:
            kind = "a hylix_add_test" if path.endswith("_test.cc") else "the sources of the library"
            breaches.append(Breach(path, 1, "listed", f"the file should be named in {BUILD_FILE}, in {kind}"))
    return breaches


def check_tree(root: Path, directories: list[str]) -> list[Breach]:
    """Every breach of the `.h` and `.cc` files under `directories` of `root`."""
    texts = {
        file.relative_to(root).as_posix(): file.read_text(encoding="utf-8")
        for directory in directories
        for file in sorted((root / directory).rglob("*"))
        if file.suffix in {".h", ".cc"}
    }

    breaches = [breach for path, text in texts.items() for breach in check_file(path, text)]
    breaches += check_hashes({path: text for path, text in texts.items() if path.endswith(".h")})
    breaches += check_listing(list(texts), (root / BUILD_FILE).read_text(encoding="utf-8"))
    for file in build_files(root, directories):
        breaches += check_banners(file.relative_to(root).as_posix(), file.read_text(encoding="utf-8"), BUILD_BANNER)
    return sorted(breaches)


def main(arguments: list[str]) -> int:
    """Prints the breaches of the directories named by `arguments`, or of `DIRECTORIES`; 1 where there is one."""
    breaches = check_tree(Path.cwd(), arguments or list(DIRECTORIES))
    for breach in breaches:
        print(breach)
    return 1 if breaches else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
