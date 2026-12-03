#!/usr/bin/env python3
"""Compare games' saved output with what the tour project must print.

For checks run by hand (docs/windows-checklist.md): each file is a game's
output, saved with `> file 2>&1`, and must hold exactly
tests/projects/tour/expected_output.txt, without Godot's start-up banners
and empty lines (as tools/spike1_check.py's game_lines()). Any other line,
an error or a warning included, is a difference. Python 3 only.

Usage:
    python tools/compare_output.py debug.txt release.txt
    python tools/compare_output.py --self-test
"""

import difflib
import re
import sys
import tempfile
from pathlib import Path

EXPECTED = Path(__file__).resolve().parent.parent / "tests" / "projects" / "tour" / "expected_output.txt"
# As tools/spike1_check.py's BANNER.
BANNER = re.compile(r"Godot Engine v|(OpenGL|Vulkan|Metal|Direct3D 12|D3D12) .* - Using Device")


def read(path):
    """The text of ``path``: UTF-8, or UTF-16 as PowerShell's Tee-Object writes it."""
    data = Path(path).read_bytes()
    text = data.decode("utf-16") if data[:2] in (b"\xff\xfe", b"\xfe\xff") else data.decode("utf-8", "replace")
    return text.lstrip("﻿")


def game_lines(text):
    return [line for line in text.splitlines() if line.strip() and not BANNER.match(line)]


def differences(text, expected):
    """The unified diff between ``expected`` and the game lines of ``text``; empty if they match."""
    return list(difflib.unified_diff(expected.splitlines(), game_lines(text), "expected", "printed", lineterm=""))


def self_test():
    expected = "a\nb\n"
    assert not differences("Godot Engine v4.8.rc1.official - https://godotengine.org\r\n\r\na\r\nb\r\n", expected)
    assert differences("a\nERROR: x\nb\n", expected)
    assert differences("a\n", expected)
    with tempfile.TemporaryDirectory() as folder:
        saved = Path(folder) / "out.txt"
        saved.write_text("a\r\nb\r\n", encoding="utf-16")  # With a BOM, as PowerShell writes.
        assert not differences(read(saved), expected), read(saved)
    print("PASS self-test")


def main():
    if sys.argv[1:] == ["--self-test"]:
        self_test()
        return 0
    if not sys.argv[1:]:
        print(__doc__)
        return 1
    expected = EXPECTED.read_text(encoding="utf-8")
    failed = False
    for path in sys.argv[1:]:
        diff = differences(read(path), expected)
        print(f"{'FAIL' if diff else 'PASS'} {path}")
        if diff:
            print("\n".join(diff))
            failed = True
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
