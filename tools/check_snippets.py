# Copyright 2026 Felix Kahle
# SPDX-License-Identifier: MIT OR Apache-2.0

"""Holds the C++ that the documentation shows to the programs that are built and run.

    uv run python -m tools.check_snippets

Run from the repository root. It reads the pages a user reads, `README.md` and every Markdown file under `docs/`
and `examples/`, and the programs under `examples/`. Every fence of a page that says it is C++ must be a run of
lines of one of those programs, in their order and with nothing left out between them; how far the lines are
indented does not matter, and a blank line inside the fence is a line like any other. A page so cannot show code
that does not compile, or that compiled once: the programs are built and run with the tests, and a page shows
their lines or nothing.

It prints one line per fence that stands in no program, as `path:line: ...` with the line of the fence, and
exits with 1 where there is one. A fence in another language is not looked at.
"""

import sys
from dataclasses import dataclass
from pathlib import Path

#: The languages a fence names that mean C++.
CPP = ("cpp", "c++")

#: The directories whose Markdown files are pages, beside `README.md`.
PAGE_DIRECTORIES = ("docs", "examples")

#: The directory of the programs a page may show.
PROGRAM_DIRECTORY = "examples"


@dataclass(frozen=True, order=True)
class Stray:
    """C++ of the page `path`, in the fence that opens at `line`, that no program holds; `first` is how it begins."""

    path: str
    line: int
    first: str

    def __str__(self) -> str:
        """The stray as one line: where it stands and how it begins."""
        return f"{self.path}:{self.line}: this C++ stands in no program under examples/, beginning `{self.first}`"


@dataclass(frozen=True)
class Snippet:
    """The lines of one fence of C++, each without the blanks around it, and the line its fence opens at."""

    line: int
    lines: tuple[str, ...]


def bare(text: str) -> tuple[str, ...]:
    """The lines of `text`, each without the blanks before and after it; a blank line is an empty one."""
    return tuple(line.strip() for line in text.split("\n"))


def snippets_of(page: str) -> list[Snippet]:
    """The fences of `page` that say they are C++, in their order."""
    snippets: list[Snippet] = []
    opened: int | None = None
    is_cpp = False
    held: list[str] = []
    for number, line in enumerate(bare(page), start=1):
        if not line.startswith("```"):
            if opened is not None:
                held.append(line)
            continue
        if opened is None:
            words = line[3:].split()
            opened, is_cpp, held = number, bool(words) and words[0].lower() in CPP, []
            continue
        if is_cpp:
            snippets.append(Snippet(opened, tuple(held)))
        opened = None
    return snippets


def holds(program: tuple[str, ...], lines: tuple[str, ...]) -> bool:
    """Whether `lines` is a run of the lines of `program`: in their order, with nothing between them."""
    count = len(lines)
    return any(program[start : start + count] == lines for start in range(len(program) - count + 1))


def check_page(path: str, page: str, programs: dict[str, str]) -> list[Stray]:
    """A stray for each fence of C++ of `page`, at `path`, that is a run of lines of none of `programs`.

    `programs` is each program's path and its text. A fence with no line in it shows nothing a program could hold
    and is a stray.
    """
    lines_of = [bare(text) for text in programs.values()]
    return [
        Stray(path, snippet.line, snippet.lines[0] if snippet.lines else "")
        for snippet in snippets_of(page)
        if not snippet.lines or not any(holds(lines, snippet.lines) for lines in lines_of)
    ]


def pages_of(root: Path) -> list[Path]:
    """The pages under `root` that a user reads: its `README.md` and the Markdown files of `PAGE_DIRECTORIES`."""
    pages = [root / "README.md"]
    for directory in PAGE_DIRECTORIES:
        pages += sorted((root / directory).rglob("*.md"))
    return [page for page in pages if page.is_file()]


def check_tree(root: Path) -> list[Stray]:
    """Every stray of the pages under `root`, against the programs under its `PROGRAM_DIRECTORY`."""
    programs = {
        file.relative_to(root).as_posix(): file.read_text(encoding="utf-8")
        for file in sorted((root / PROGRAM_DIRECTORY).rglob("*.cc"))
    }
    return sorted(
        stray
        for page in pages_of(root)
        for stray in check_page(page.relative_to(root).as_posix(), page.read_text(encoding="utf-8"), programs)
    )


def main() -> int:
    """Prints the strays of the pages of the repository the tool is run in; 1 where there is one."""
    strays = check_tree(Path.cwd())
    for stray in strays:
        print(stray)
    return 1 if strays else 0


if __name__ == "__main__":
    sys.exit(main())
