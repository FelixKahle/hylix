# Copyright 2026 Felix Kahle
# SPDX-License-Identifier: MIT OR Apache-2.0

"""Tests of the source checks, each rule against a small file written by hand, and of the guard of a new header."""

from tools.check_sources import (
    BUILD_BANNER,
    Breach,
    check_banners,
    check_file,
    check_hashes,
    check_listing,
    code_of,
    guard_name,
)
from tools.new_header_guard import new_guard

LICENCE = "// Copyright 2026 Felix Kahle\n// SPDX-License-Identifier: MIT OR Apache-2.0\n"
GUARD = "HYLIX_WORK_H_00000000_0000_4000_8000_000000000001"


def header(body: str, guard: str = GUARD) -> str:
    """A header with the licence, the guard `guard` and `body` inside it."""
    return f"{LICENCE}\n#ifndef {guard}\n#define {guard}\n\n{body}\n#endif // {guard}\n"


def rules(path: str, text: str) -> list[str]:
    """The rules `text` at `path` breaks, in the order of its lines."""
    return [breach.rule for breach in check_file(path, text)]


def test_a_header_that_keeps_every_rule_has_no_breach():
    body = "template <typename T>\n  requires(Exact<T>)\nclass Sum {};\n"

    assert check_file("hylix/work.h", header(body)) == []


def test_a_file_without_the_licence_lines_is_a_breach_at_its_first_line():
    text = "#include <vector>\n"

    assert check_file("hylix/work_test.cc", text) == [
        Breach("hylix/work_test.cc", 1, "licence", check_file("hylix/work_test.cc", text)[0].message)
    ]


def test_a_guard_carries_the_path_of_its_header():
    assert guard_name("hylix/foundation/attributes.h") == "HYLIX_FOUNDATION_ATTRIBUTES_H_"
    assert guard_name("hylix/simplex/basis/tree_arc.h") == "HYLIX_SIMPLEX_BASIS_TREE_ARC_H_"


def test_a_guard_without_a_hash_or_of_another_path_is_a_breach():
    without_hash = header("", guard="HYLIX_WORK_H_")
    of_another_path = header("", guard="HYLIX_PLAY_H_00000000_0000_4000_8000_000000000001")

    assert rules("hylix/work.h", without_hash) == ["guard"]
    assert rules("hylix/work.h", of_another_path) == ["guard"]


def test_a_guard_that_does_not_close_on_the_last_line_is_a_breach_there():
    text = header("").replace(f"#endif // {GUARD}\n", "#endif\n")

    assert check_file("hylix/work.h", text) == [
        Breach("hylix/work.h", 8, "guard", f"the last line should be `#endif // {GUARD}`")
    ]


def test_two_headers_with_one_hash_are_a_breach_of_the_later_path():
    first = header("", guard="HYLIX_A_H_00000000_0000_4000_8000_000000000001")
    second = header("", guard="HYLIX_B_H_00000000_0000_4000_8000_000000000001")
    third = header("", guard="HYLIX_C_H_00000000_0000_4000_8000_000000000002")

    breaches = check_hashes({"hylix/b.h": second, "hylix/a.h": first, "hylix/c.h": third})

    assert [(breach.path, breach.rule) for breach in breaches] == [("hylix/b.h", "guard")]


def test_a_new_guard_passes_the_check_and_is_drawn_anew_each_time():
    first = new_guard("hylix/work.h")
    second = new_guard("hylix/work.h")

    assert check_file("hylix/work.h", header("", guard=first)) == []
    assert first != second


def test_a_template_head_with_a_type_parameter_needs_a_requires_clause():
    unbounded = header("template <typename T>\nclass Sum {};\n")
    with_class = header("template <class T, int kCount>\nclass Sum {};\n")

    assert check_file("hylix/work.h", unbounded) == [
        Breach(
            "hylix/work.h",
            7,
            "requires",
            "a template head with a type parameter should be followed by a requires clause",
        )
    ]
    assert rules("hylix/work.h", with_class) == ["requires"]


def test_a_template_head_without_a_type_parameter_needs_none():
    specialisation = header("template <>\nstruct Limits<int> {};\n")
    of_a_number = header("template <int kCount>\nstruct Row {};\n")

    assert check_file("hylix/work.h", specialisation) == []
    assert check_file("hylix/work.h", of_a_number) == []


def test_the_head_of_a_concept_needs_no_requires_clause():
    concept = header("template <typename T>\nconcept Exact = std::integral<T>;\n")
    named_like_one = header("template <typename T>\nconceptual<T> Made();\n")

    assert check_file("hylix/work.h", concept) == []
    assert rules("hylix/work.h", named_like_one) == ["requires"]


def test_a_template_head_is_read_across_nested_and_round_brackets():
    nested = header("template <typename T, typename U = std::vector<T>>\n  requires(Exact<T>)\nclass Sum {};\n")
    compared = header("template <typename T, bool kWide = (sizeof(T) > 4)>\nclass Sum {};\n")

    assert check_file("hylix/work.h", nested) == []
    assert rules("hylix/work.h", compared) == ["requires"]


def test_a_vector_of_bool_is_a_breach_and_one_of_bytes_is_not():
    banned = header("std::vector<bool> marks;\n")
    allowed = header("std::vector<std::uint8_t> marks;\n")

    assert rules("hylix/work.h", banned) == ["vector-bool"]
    assert check_file("hylix/work.h", allowed) == []


def test_a_compiler_extension_is_a_breach_outside_the_attributes_header():
    text = header("void Add(int* __restrict sums);\n[[clang::lifetimebound]] int* Lend();\nABSL_ATTRIBUTE_NOINLINE\n")

    assert rules("hylix/work.h", text) == ["extension", "extension", "extension"]
    assert rules("hylix/foundation/attributes.h", text.replace("WORK", "FOUNDATION_ATTRIBUTES")) == []


def test_what_is_banned_is_a_breach_wherever_it_is_written():
    text = header(
        "using namespace std;\nnamespace detail {}\nextern template class Sum<int>;\n"
        "void Fail() { throw 1; }\nABSL_DCHECK(true);\nABSL_DCHECK_LT(1, 2);\n"
    )

    assert rules("hylix/work.h", text) == ["banned"] * 6


def test_another_product_is_named_nowhere_a_user_reads_not_in_a_comment_either():
    text = header("// The sum of a slice, gurobipy's `x.sum(i, '*')`.\n/// As Gurobi does.\nint count = 1;\n")

    assert rules("hylix/work.h", text) == ["product", "product"]
    assert rules("hylix/work.h", header("// A program of a grubby kind.\nint count = 1;\n")) == []


def test_comments_and_literals_are_not_code():
    text = header('// A std::vector<bool> would throw.\nconst char* kText = "try __restrict";\nint count = 1\'000;\n')

    assert check_file("hylix/work.h", text) == []
    assert code_of("a // b\nc") == "a     \nc"
    assert code_of('x = "y"; /* z\n */ w') == "x =    ;     \n    w"


def test_a_line_past_the_width_is_a_breach_unless_it_holds_a_url():
    long_line = "int " + "a" * 120 + ";"
    with_url = "// https://example.org/" + "a" * 120

    assert rules("hylix/work.h", header(long_line + "\n")) == ["width"]
    assert check_file("hylix/work.h", header(with_url + "\n")) == []


def test_a_quoted_include_is_a_path_from_the_root_of_a_project():
    from_the_root = header('#include "hylix/simplex/work.h"\n#include "absl/log/absl_check.h"\n#include <vector>\n')
    beside_the_file = header('#include "work.h"\n#include "../ids.h"\n')

    assert check_file("hylix/work.h", from_the_root) == []
    assert check_file("hylix/work.h", beside_the_file) == [
        Breach("hylix/work.h", 7, "include", 'the include of "work.h" should be a path from the root: "hylix/..."'),
        Breach("hylix/work.h", 8, "include", 'the include of "../ids.h" should be a path from the root: "hylix/..."'),
    ]


def test_a_named_namespace_that_opens_with_another_named_one_is_a_breach():
    text = f"{LICENCE}\nnamespace hylix\n{{\n    namespace testing\n    {{\n    }}\n}}\n"

    assert check_file("hylix/work_test.cc", text) == [
        Breach(
            "hylix/work_test.cc",
            4,
            "namespace",
            "a nested namespace should be opened as one: namespace outer::inner",
        )
    ]


def test_a_nested_namespace_opened_as_one_is_no_breach():
    text = f"{LICENCE}\nnamespace hylix::testing\n{{\n    namespace\n    {{\n    }}\n}}\n"

    assert rules("hylix/work_test.cc", text) == []


def test_a_braced_list_over_several_lines_ends_its_last_element_with_a_comma():
    without = header("int Sum()\n{\n    return Pair{\n        .first = 1,\n        .second = Two(),\n    }.first;\n}\n")
    missing = header("int Sum()\n{\n    return Pair{\n        .first = 1,\n        .second = Two()\n    }.first;\n}\n")
    numbers = header("enum class Kind\n{\n    kOne,\n    kTwo = 2\n};\n")

    assert rules("hylix/work.h", without) == []
    assert check_file("hylix/work.h", missing)[0].line == 12
    assert rules("hylix/work.h", missing) == ["trailing-comma"]
    assert rules("hylix/work.h", numbers) == ["trailing-comma"]


def test_a_block_a_label_a_continuation_and_a_preprocessor_line_may_stand_last_before_a_brace():
    blocks = header(
        "void Run()\n{\n    if (x)\n    {\n        Do();\n    }\n}\n"
        "class Sum\n{\npublic:\n};\n"
        "#define HYLIX_TWICE(x)                                                                                \\\n"
        "    do                                                                                                   \\\n"
        "    {                                                                                                    \\\n"
        "        (x);                                                                                             \\\n"
        "    }                                                                                                    \\\n"
        "    while (false)\n"
        "namespace hylix\n{\n#if HYLIX_ASSERTIONS_ON\n    void Check();\n#endif // HYLIX_ASSERTIONS_ON\n} // namespace hylix\n"
        "int One()\n{\n    return Pair{1, 2}.first;\n}\n"
    )

    assert rules("hylix/work.h", blocks) == []


def test_an_anonymous_namespace_inside_a_named_one_is_no_breach():
    text = f"{LICENCE}\nnamespace hylix\n{{\n    // The tests.\n    namespace\n    {{\n    }}\n}}\n"

    assert rules("hylix/work_test.cc", text) == []


def test_whether_assertions_are_on_is_asked_in_the_attributes_header_alone():
    text = header("#ifndef NDEBUG\nvoid Check();\n#endif\n")

    assert rules("hylix/work.h", text) == ["extension"]
    assert rules("hylix/foundation/attributes.h", text.replace("WORK", "FOUNDATION_ATTRIBUTES")) == []


def test_a_header_of_highs_is_included_by_a_compiled_file_or_the_backend_alone():
    of_highs = '#include "highs/Highs.h"\n'
    of_the_backend = '#include "hylix/backend/backend.h"\n'

    assert rules("hylix/work.h", header(of_highs)) == ["highs"]
    assert rules("hylix/work.h", header(of_the_backend)) == ["highs"]
    assert rules("hylix/work.cc", LICENCE + of_highs + of_the_backend) == []
    assert rules("hylix/work_test.cc", LICENCE + of_highs) == []
    assert rules("hylix/backend/work.h", header(of_highs, guard=GUARD.replace("WORK", "BACKEND_WORK"))) == []


def test_no_file_includes_a_header_of_the_scheduler_of_highs():
    of_the_scheduler = '#include "highs/parallel/HighsParallel.h"\n'

    assert rules("hylix/work.cc", LICENCE + of_the_scheduler) == ["highs"]
    assert rules("hylix/work_test.cc", LICENCE + of_the_scheduler) == ["highs"]
    assert rules("hylix/backend/work.h", header(of_the_scheduler, guard=GUARD.replace("WORK", "BACKEND_WORK"))) == [
        "highs"
    ]


def test_a_header_is_listed_once_and_a_compiled_file_at_least_once():
    build_file = (
        "target_sources(hylix PRIVATE hylix/work.cc PUBLIC FILE_SET HEADERS FILES hylix/work.h hylix/twice.h\n"
        "    FILE_SET implementation TYPE HEADERS FILES hylix/twice.h)\n"
        "hylix_add_test(hylix/work_test.cc)\n"
    )
    paths = [
        "hylix/work.h",
        "hylix/work.cc",
        "hylix/work_test.cc",
        "hylix/twice.h",
        "hylix/missing.h",
        "hylix/missing.cc",
        "hylix/missing_test.cc",
        "hylix/backend/private.h",
        "hylix/testing/model.h",
        "examples/first_model.cc",
    ]

    breaches = check_listing(paths, build_file)

    assert [(breach.path, breach.rule) for breach in breaches] == [
        ("hylix/missing.cc", "listed"),
        ("hylix/missing.h", "listed"),
        ("hylix/missing_test.cc", "listed"),
        ("hylix/twice.h", "listed"),
    ]


def test_a_path_that_is_part_of_a_longer_one_does_not_list_the_shorter():
    build_file = "hylix_add_test(hylix/deep/work_test.cc)\nhylix_add_test(old/hylix/play_test.cc)\n"
    paths = ["hylix/deep/work_test.cc", "hylix/work_test.cc", "hylix/play_test.cc"]

    breaches = check_listing(paths, build_file)

    assert [breach.path for breach in breaches] == ["hylix/play_test.cc", "hylix/work_test.cc"]


def test_a_comment_of_the_build_file_lists_nothing():
    build_file = "# The map, hylix/work.h, is lent.\ntarget_sources(hylix PUBLIC FILE_SET HEADERS FILES hylix/work.h)\n"
    only_in_a_comment = "# hylix/work.h will be lent.\n"

    assert check_listing(["hylix/work.h"], build_file) == []
    assert [breach.rule for breach in check_listing(["hylix/work.h"], only_in_a_comment)] == ["listed"]


def test_a_comment_that_draws_a_rule_is_a_breach_and_plain_comments_are_not():
    banner = header("// -- Operators " + "-" * 60 + "\nint One();\n")
    of_equals = header("    // ===== Sign =====\nint One();\n")
    in_a_block = header("/* ***** Sign ***** */\nint One();\n")
    plain = header("// A minus sign, as in a - b, and a table: |---|---|.\nint One();\nint two = 1 - -1;\n")

    assert check_file("hylix/work.h", banner) == [
        Breach(
            "hylix/work.h",
            7,
            "banner",
            "a comment draws no rule and heads no section; a blank line separates groups",
        )
    ]
    assert rules("hylix/work.h", of_equals) == ["banner"]
    assert rules("hylix/work.h", in_a_block) == ["banner"]
    assert check_file("hylix/work.h", plain) == []


def test_a_build_file_draws_no_rule_either():
    banner = "# The library.\n# -- The tests " + "-" * 60 + "\nenable_testing()\n"
    plain = "# A flag such as -Wall, and a path a-b-c.\nadd_library(hylix)\n"

    assert [(breach.line, breach.rule) for breach in check_banners("CMakeLists.txt", banner, BUILD_BANNER)] == [
        (2, "banner")
    ]
    assert check_banners("CMakeLists.txt", plain, BUILD_BANNER) == []


def test_no_unique_address_is_written_through_its_macro():
    bare = header("struct Sum\n{\n    [[no_unique_address]] Projection projection;\n};\n")
    through_the_macro = header("struct Sum\n{\n    HYLIX_NO_UNIQUE_ADDRESS Projection projection;\n};\n")

    assert rules("hylix/work.h", bare) == ["extension"]
    assert check_file("hylix/work.h", through_the_macro) == []
    assert rules("hylix/foundation/attributes.h", bare.replace("WORK", "FOUNDATION_ATTRIBUTES")) == []
