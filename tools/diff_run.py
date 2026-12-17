#!/usr/bin/env python3
"""Differential harness: run a project interpreted and compiled, and compare.

The main defence against compiled builds drifting from the interpreter
(requirements.md §2.4). For a Godot project directory it:

1. compiles every script with `gdnc emit-all` and builds the bridge with
   the generated code (scons, template_debug) into the project's bin/;
2. runs the project in the stock Godot binary, once interpreted and once
   compiled (`-- --gdnc`), with the same arguments;
3. compares the exit codes, so a compiled run that crashes fails, what each
   run printed (stdout, line by line) and the source locations of runtime errors (`res://file.gd:line`, in order); the
   message texts are compared by tools/conformance.py, not here. A project
   can print a dump of its state before quitting to have that compared too.

A project that does not quit by itself needs `--quit-after FRAMES`.

Usage:
    python3 tools/diff_run.py <project> [--quit-after FRAMES]
    python3 tools/diff_run.py --self-test
"""

import argparse
import difflib
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from spike1_check import GODOT, CheckFailed, build_bridge, game_lines, import_project  # noqa: E402
from spike2_check import gdnc_command  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
RUN_TIMEOUT_SECONDS = 120
ERROR_LOCATION = re.compile(r"(res://[^\s:()]+\.gd):(\d+)")


def error_locations(stderr):
    """The ordered `res://file.gd:line` locations of the runtime errors in ``stderr``.

    The interpreter prints `SCRIPT ERROR: message` and the location on the
    next line (`at: function (res://x.gd:5)`); GDNC prints
    `ERROR: res://x.gd:5: message`. Backtraces are not compared.
    """
    locations = []
    lines = stderr.splitlines()
    for i, line in enumerate(lines):
        text = line.strip()
        found = None
        if text.startswith("SCRIPT ERROR:") and i + 1 < len(lines):
            found = ERROR_LOCATION.search(lines[i + 1])
        elif text.startswith("ERROR: res://"):
            found = ERROR_LOCATION.search(text)
        if found:
            locations.append(f"{found.group(1)}:{found.group(2)}")
    return locations


def differences(interpreted_stdout, interpreted_stderr, compiled_stdout, compiled_stderr):
    """The differences between two runs as unified-diff lines; empty when they agree."""
    found = []
    expected, actual = game_lines(interpreted_stdout), game_lines(compiled_stdout)
    if expected != actual:
        found += ["output differs:", *difflib.unified_diff(expected, actual, "interpreted", "compiled", lineterm="")]
    expected, actual = error_locations(interpreted_stderr), error_locations(compiled_stderr)
    if expected != actual:
        found += ["runtime error locations differ:", *difflib.unified_diff(expected, actual, "interpreted", "compiled", lineterm="")]
    return found


def run_differences(interpreted, compiled):
    """The differences between two finished runs: their exit codes, then differences()."""
    found = differences(interpreted.stdout, interpreted.stderr, compiled.stdout, compiled.stderr)
    if interpreted.returncode != compiled.returncode:
        found.insert(0, f"exit codes differ: interpreted {interpreted.returncode}, compiled {compiled.returncode}")
    return found


def run_godot(project, quit_after, compiled):
    """Run ``project`` once; return the CompletedProcess."""
    command = [GODOT, "--headless", "--path", str(project)]
    if quit_after is not None:
        command += ["--quit-after", str(quit_after)]
    if compiled:
        command += ["--", "--gdnc"]
    try:
        return subprocess.run(command, capture_output=True, text=True, timeout=RUN_TIMEOUT_SECONDS)
    except subprocess.TimeoutExpired:
        raise CheckFailed(f"{project.name}: the {'compiled' if compiled else 'interpreted'} run did not quit within {RUN_TIMEOUT_SECONDS} s; pass --quit-after")


def compare(project, quit_after=None):
    """Build ``project`` compiled, run it both ways, and return the differences (empty when equal)."""
    project = Path(project).resolve()
    if not (project / "project.godot").exists():
        raise CheckFailed(f"{project} is not a Godot project")
    import_project(project)
    emit_dir = REPO / "build" / "diff" / project.name / "emit"
    shutil.rmtree(emit_dir, ignore_errors=True)
    result = gdnc_command(project, "emit-all", str(emit_dir))
    if result.returncode != 0:
        raise CheckFailed(f"gdnc emit-all failed for {project.name}\n{result.stdout}\n{result.stderr}")
    build_bridge(emit_dir, project=project)
    interpreted = run_godot(project, quit_after, compiled=False)
    compiled = run_godot(project, quit_after, compiled=True)
    return run_differences(interpreted, compiled)


def self_test():
    """Check the parsing and comparison, which need no Godot."""
    interpreted_err = "SCRIPT ERROR: Division by zero.\n          at: f (res://a.gd:5)\n          GDScript backtrace\n              [0] f (res://a.gd:5)\n"
    compiled_err = "ERROR: res://a.gd:5: Division by zero error.\n   at: push_error (core/variant/variant_utility.cpp:1024)\n"
    assert error_locations(interpreted_err) == ["res://a.gd:5"], error_locations(interpreted_err)
    assert error_locations(compiled_err) == ["res://a.gd:5"], error_locations(compiled_err)
    banner = "Godot Engine v9.9.test.official - https://godotengine.org\n\n"
    assert differences(banner + "a\nb\n", interpreted_err, "a\nb\n", compiled_err) == []
    assert differences("a\nb\n", "", "a\nc\n", "")[0] == "output differs:"
    assert differences("a\n", "", "", "")[0] == "output differs:"
    moved = compiled_err.replace("a.gd:5", "a.gd:6")
    assert differences("", interpreted_err, "", moved)[0] == "runtime error locations differ:"
    def ran(code):
        return subprocess.CompletedProcess([], code, stdout="a\n", stderr="")
    assert run_differences(ran(3), ran(3)) == []
    assert run_differences(ran(0), ran(-11)) == ["exit codes differ: interpreted 0, compiled -11"]
    print("PASS self-test")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("project", nargs="?", help="the Godot project directory")
    parser.add_argument("--quit-after", type=int, help="quit after this many frames (for projects that do not quit by themselves)")
    parser.add_argument("--self-test", action="store_true", help="check the comparison logic only")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return 0
    if not args.project:
        parser.error("a project directory is required")
    try:
        found = compare(args.project, args.quit_after)
    except CheckFailed as failure:
        print(f"FAIL {failure}")
        return 1
    if found:
        print(f"FAIL {Path(args.project).name}: interpreted and compiled runs differ")
        print("\n".join(found))
        return 1
    print(f"PASS {Path(args.project).name}: interpreted and compiled runs agree")
    return 0


if __name__ == "__main__":
    sys.exit(main())
