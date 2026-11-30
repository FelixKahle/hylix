# Copyright 2026 Felix Kahle
# SPDX-License-Identifier: MIT OR Apache-2.0

"""Tests of the check that the C++ a page of the documentation shows is code of a program that is built and run."""

from tools.check_snippets import Stray, check_page, snippets_of

PROGRAM = (
    "int main()\n"
    "{\n"
    "    hylix::Model model;\n"
    "    const hylix::Variable x = model.add_variable();\n"
    "\n"
    "    model.minimize(x);\n"
    "    return 0;\n"
    "}\n"
)
PROGRAMS = {"examples/first.cc": PROGRAM}


def page(*blocks: str) -> str:
    """A page of prose with each of `blocks` in a fence of its own."""
    return "# A page\n\nSome words.\n\n" + "\n\nMore words.\n\n".join(blocks) + "\n"


def cpp(code: str) -> str:
    """`code` in a fence that says it is C++."""
    return f"```cpp\n{code}```"


def test_a_page_with_no_cpp_shows_nothing_to_hold():
    text = page("```sh\ncmake --preset clang-debug\n```", "```cmake\nfind_package(hylix)\n```", "```\nplain\n```")

    assert snippets_of(text) == []
    assert check_page("docs/page.md", text, PROGRAMS) == []


def test_lines_of_a_program_are_held_whatever_their_indentation():
    text = page(cpp("hylix::Model model;\nconst hylix::Variable x = model.add_variable();\n"))

    assert check_page("docs/page.md", text, PROGRAMS) == []


def test_a_blank_line_inside_the_code_is_part_of_it():
    kept = page(cpp("const hylix::Variable x = model.add_variable();\n\nmodel.minimize(x);\n"))
    dropped = page(cpp("const hylix::Variable x = model.add_variable();\nmodel.minimize(x);\n"))

    assert check_page("docs/page.md", kept, PROGRAMS) == []
    assert check_page("docs/page.md", dropped, PROGRAMS) == [
        Stray("docs/page.md", 5, "const hylix::Variable x = model.add_variable();")
    ]


def test_code_that_no_program_holds_is_strayed_at_the_line_of_its_fence():
    text = page(cpp("hylix::Model model;\n"), cpp("model.maximize(x);\n"))

    assert check_page("docs/page.md", text, PROGRAMS) == [Stray("docs/page.md", 11, "model.maximize(x);")]


def test_lines_from_two_places_of_a_program_are_no_run_of_it():
    text = page(cpp("hylix::Model model;\nmodel.minimize(x);\n"))

    assert [stray.line for stray in check_page("docs/page.md", text, PROGRAMS)] == [5]


def test_a_fence_with_more_than_its_language_is_still_cpp_and_an_empty_one_is_strayed():
    marked = page("```cpp title=first.cc\nhylix::Model model;\n```")
    empty = page("```cpp\n```")

    assert check_page("docs/page.md", marked, PROGRAMS) == []
    assert check_page("docs/page.md", empty, PROGRAMS) == [Stray("docs/page.md", 5, "")]


def test_a_stray_prints_where_it_stands_and_how_it_begins():
    assert str(Stray("docs/page.md", 5, "model.maximize(x);")) == (
        "docs/page.md:5: this C++ stands in no program under examples/, beginning `model.maximize(x);`"
    )
