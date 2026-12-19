#!/usr/bin/env python3
"""A release's notes: its section of CHANGELOG.md.

The release workflow (.github/workflows/release.yml) stops early when the
tag has no section, so no release goes out without notes, and publishes the
section as the release's description on GitHub.

Usage:
    python3 tools/release_notes.py v1.0.0-rc2.2   # print that section; exit 1 if there is none
    python3 tools/release_notes.py --self-test
"""

import re
import sys
from pathlib import Path

CHANGELOG = Path(__file__).resolve().parent.parent / "CHANGELOG.md"


def current_version():
    """The release at the top of the changelog, including prerelease suffixes."""
    match = re.search(r"^## (\d+\.\d+\.\d+(?:-[\w.-]+)?) ", CHANGELOG.read_text(encoding="utf-8"), re.M)
    if not match:
        raise ValueError("Missing GDNC release heading in CHANGELOG.md")
    return match.group(1)


def section(text, tag):
    """The body of ``text``'s "## <version> ..." section for ``tag`` (a
    leading "v" dropped), or None."""
    version = re.escape(tag.removeprefix("v"))
    # The version followed by a space or the line's end: "1.0.0-rc2" must not
    # find "1.0.0-rc2.1".
    match = re.search(rf"^## {version}(?: [^\n]*)?\n(.*?)(?=^## |\Z)", text, re.M | re.S)
    return match.group(1).strip() if match and match.group(1).strip() else None


def self_test():
    text = "# What's new\n\n## 1.0.0-rc2.1 (Godot 4.8 rc2)\n\n- New thing.\n\n## 1.0.0-rc2\n\nFirst.\n"
    assert section(text, "v1.0.0-rc2.1") == "- New thing."
    assert section(text, "v1.0.0-rc2") == "First."
    assert section(text, "v1.0.0-rc2.2") is None
    assert section("## 1.0.0\n\n## 0.9\n\nOld.\n", "v1.0.0") is None
    print("release_notes: self-test passed")


def main():
    if sys.argv[1:] == ["--self-test"]:
        self_test()
        return
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    notes = section(CHANGELOG.read_text(encoding="utf-8"), sys.argv[1])
    if notes is None:
        sys.exit(f"CHANGELOG.md has no section for {sys.argv[1]}: add one before tagging.")
    print(notes)


if __name__ == "__main__":
    main()
