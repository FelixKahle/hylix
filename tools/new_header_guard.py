# Copyright 2026 Felix Kahle
# SPDX-License-Identifier: MIT OR Apache-2.0

"""Prints the guard of a new header: its path in upper case and a hash drawn once.

    uv run python -m tools.new_header_guard hylix/simplex/work.h

The hash is a random UUID. It is drawn when the header is made and stays with the header for good: it is never
derived from the header's content or version and never drawn again, so that the guard holds where the header is
reached by two paths and never meets the guard of another header, of this project or any other. A header that is
moved keeps its hash and takes the name of its new path.
"""

import sys
import uuid

from tools.check_sources import guard_name


def new_guard(path: str) -> str:
    """A guard for the header at `path`, a path from the repository root, with a hash drawn now."""
    return guard_name(path) + str(uuid.uuid4()).upper().replace("-", "_")


def main(arguments: list[str]) -> int:
    """Prints the three lines of a guard for the one path of `arguments`; 2 where it is not one header's path."""
    if len(arguments) != 1 or not arguments[0].endswith(".h"):
        print("usage: python -m tools.new_header_guard <path of a header from the repository root>", file=sys.stderr)
        return 2

    guard = new_guard(arguments[0])
    print(f"#ifndef {guard}\n#define {guard}\n\n#endif // {guard}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
