#!/usr/bin/env python3
"""Run Godot's GDScript runtime tests interpreted and compiled, and compare them.

GDNC's own regression tests (tests/conformance/gdnc/, same format) run too.

The tests are those of thirdparty/godot/modules/gdscript/tests/scripts/ that
run code (runtime/, parser/features/, analyzer/features/). Each one is a
script with a `test()` function. This
tool copies them into a generated project (build/conformance/project, or
build/conformance-<target>/project for --target), runs
each test in two exports of it made with Godot's official template, one
as is (the interpreter, the reference) and one marked with the `gdnc`
feature tag (compiled by GDNC; tools/test_targets.py), and compares:

- the lines the test printed, which must be identical;
- the runtime errors: their source locations (`res://<test>:<line>`), in
  order, and their messages;
- the errors the engine itself prints (`ERROR: ...`), in order, without
  their C++ locations, and with the two texts no extension can change set
  aside (ENGINE_TEXT_LIMITS);
- the exit code, and the objects the engine reports leaked at exit;
- and the compiled run must not crash, refuse a script or report a GDNC bug.

A test GDNC cannot compile is UNSUPPORTED, with the compile error as the
reason. The results are
compared with tests/conformance/baseline.txt: a test that passed there must
still pass. New passes are fine; record them with --update.

With --strip-names the tests are compiled with release name stripping
forced on (`emit --strip-names --strip-names-aggressively`, see
compiler/modules/gdnc/gdnc_names.h). Tests whose own code or helpers list or
compute names at run time (the cases stripping is documented to change) are
set aside as UNSUPPORTED; every other test must still match the baseline.

With --release both apps are release exports, as a shipped game is:
compiled in release with names stripped as above, against the interpreter
in a release template. The tests stripping sets aside then run in a second
export that keeps every name, as a real export of a project that looks
names up does. Release builds
leave out the debug checks, on both sides, so this covers the code paths
debug runs never take, and what a release build does after a runtime
error. RELEASE_CRASHES, the tests that crash Godot's release interpreter
(on x86 and the web also INT_DIVISION_CRASHES),
are set aside, and run compiled only (DEBUG_CRASHES in debug runs too); those in RELEASE_DIFFERS must differ in the lines listed there and no others. Script errors are not compared:
Godot's release interpreter reports none. The engine's own errors are (a
constant a debug build refuses with an error when the script loads is
computed silently in release).

With --target the tests run elsewhere (tools/test_targets.py): in a Linux
container of another architecture, in the iOS simulator, in an Android
emulator, in headless Chrome (web exports, with and without threads;
an emsdk in EMSDK or build/web-spike/emsdk), or on a Windows PC
(a bundle the first run writes, run there by hand, whose results the second
run compares). Both runs, the reference included, happen there; the
results are compared with the same baseline. --release works there too:
on Windows its bundle goes beside the debug one (build/windows/<arch>-release),
and one run_tests.py runs both.

Usage:
    python3 tools/conformance.py [--update] [--only <glob>] [--strip-names] [--release] [--target <target>]
    python3 tools/conformance.py --self-test
"""

import argparse
import difflib
import fnmatch
import hashlib
import json
import os
import platform
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import godot_version  # noqa: E402
import test_targets  # noqa: E402
import zig_build  # noqa: E402
from spike1_check import CLI, GDNC, GODOT, CheckFailed, game_lines, import_project, prune_scons_cache  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
TESTS = REPO / "thirdparty" / "godot" / "modules" / "gdscript" / "tests" / "scripts"
HERE = REPO / "tests" / "conformance"
# Godot's tests that run code and print (GDTEST_OK), not those that check
# parse or analysis errors and warnings, which compiling cannot change.
GODOT_TEST_DIRS = ("runtime/features", "runtime/errors", "parser/features", "analyzer/features")
BASELINE = HERE / "baseline.txt"
COVERED_CLASSES = ("Object", "RefCounted", "Script", "GDScript", "Callable", "Signal")  # See untested_methods().
PROJECT = REPO / "build" / "conformance" / "project"
EMIT_DIR = REPO / "build" / "conformance" / "emit"
# Interpreted results, reused while Godot and the project's files are unchanged.
INTERPRETED_CACHE = REPO / "build" / "conformance" / "interpreted"
# Fail a test whose test() stops at a runtime error with code left (cut_short()).
# fuzz.py turns it off: its scripts may divide by zero on purpose.
CHECK_CUT_SHORT = True
# Tests that crash Godot's release interpreter: never run in release (a
# crash opens macOS's "quit unexpectedly" dialog). Check a new test that
# raises a runtime error in a debug run before letting --release run it.
# Compiled they do run in release, and must reach their end.
RELEASE_CRASHES = {
    "res://runtime/features/ctor_as_callable.gd": "Godot's release interpreter crashes printing a constructor Callable",
    "res://runtime/errors/invalid_cast.gd": "Godot's release interpreter crashes after an invalid cast",
    "res://runtime/errors/for_loop_iterator_array_size.gd": "Godot's release interpreter crashes after a failed _iter_next",
    "res://gdnc/failed_container_casts.gd": "Godot's release interpreter crashes using null as an Array",
    "res://gdnc/failed_first_values.gd": "Godot's release interpreter crashes using null as an Array",
    "res://gdnc/free_own_object.gd": "Godot's release analyser does not know free() called by name alone, so the script does not load",
    "res://gdnc/null_object_values.gd": "Godot's release interpreter crashes using null, or a message, as a Dictionary",
    "res://gdnc/freed_object_values.gd": "Godot's release interpreter crashes casting a freed object",
    "res://gdnc/engine_ptrcall.gd": "Godot's release interpreter crashes calling an engine method on null",
    "res://gdnc/value_type_messages.gd": "Godot's release interpreter crashes using a value of the wrong type as a typed Array",
    "res://gdnc/wrong_class_receiver.gd": "Godot's release interpreter crashes calling an engine method on an object of another class",
}
# The same for Godot's debug builds too, where no debugger is attached.
DEBUG_CRASHES = {
    "res://gdnc/freed_object_calls.gd": "Godot's interpreter crashes calling a freed object by name",
    "res://gdnc/freed_engine_arguments.gd": "Godot's interpreter reads a freed object's class, and can crash",
}
RELEASE_CRASHES |= DEBUG_CRASHES
# Tests whose release output differs after a runtime error, for a reason
# compiled code keeps (docs/debugging.md, "Release builds after a runtime
# error"): Godot's release interpreter leaves a value of another type in a
# typed variable, which compiled code cannot hold. Each (interpreted,
# compiled) line that differs, in order; every other line must match.
RELEASE_DIFFERS = {
    "res://runtime/errors/utility_functions.gd": [("Value of type 'Color' can't provide a length.", "0")],
    "res://runtime/errors/untyped_override_return_incompatible_value_coroutine.gd": [("null", "false")],
    "res://gdnc/devirtualized_calls.gd": [("<null>", "0")],
    "res://gdnc/failed_casts.gd": [("loop 1", "loop 0")],
    "res://gdnc/failed_script_members.gd": [("icon <null>", "icon "), ("count <null>", "count 0"), *((f"inner {name} <null>", f"inner {name} 0") for name in ("twice", "held", "made")),
                                            ("list [<null>, <null>]", 'list ["", ""]'), ("child icon <null>", "child icon "), ("child own icon <null>", "child own icon "),
                                            *((f"child {name} <null>", f"child {name} 0") for name in ("count", "base count", "plain", "own")), ("child made <null>", "child made ")],
    "res://gdnc/failed_read_after_temporary.gd": [("<String > <StringName > <NodePath > <bool true> <Nil <null>>", "<String > <StringName > <NodePath > <bool true> <Dictionary {  }>")],
    "res://gdnc/inferred_value_flows.gd": [("<null>", "[]"), ("local <null>", "local ")],
    "res://gdnc/typed_conversions.gd": [("not reached <null>", "not reached []")],
    "res://gdnc/typed_container_returns.gd": [("<null>", "[]"), ("<null>", "{  }")],
    "res://gdnc/typed_dictionary_assign_exact.gd": [("<null>", "{  }")],
    "res://gdnc/typed_script_containers.gd": [("<null>", "[]")],
    "res://gdnc/native_property_direct.gd": [("Instance base is null.", "(0.0, 0.0)")],
    "res://gdnc/script_member_access.gd": [("<null>", "0")],
    "res://gdnc/is_instance_of_scripts.gd": [("Value argument is a previously freed instance.", "true")],
    "res://gdnc/lent_array_elements.gd": [("<null>", "0")],
    "res://gdnc/inferred_call_arguments.gd": [("Value of type 'int' can't provide a length.", "0"), ("Expected a string of length 1 (a character).", "1")],
    "res://gdnc/native_array_edges.gd": [("<null>", "0"), ("<null>", "false")],
}
# The same, for what the engine says of such a value.
RELEASE_UNSAID = {
    "res://runtime/errors/compat_get_property_list.gd": 'Wrong type for "_get_property_list()", must be an array of dictionaries.',
}
# Tests set aside on the web build without threads, Godot's default for web
# exports (tools/test_targets.py, Web).
WEB_NOTHREADS_SET_ASIDE = {
    "res://gdnc/autoload_access_thread.gd": "needs threads",
    "res://gdnc/native_class_value_threads.gd": "needs threads",
    "res://gdnc/preload_circle_thread.gd": "needs threads",
    "res://gdnc/preload_own_thread.gd": "needs threads",
    "res://gdnc/threads_first_use.gd": "needs threads",
    "res://gdnc/threads_shared_signals.gd": "needs threads",
    "res://gdnc/threads_shared_values.gd": "needs threads",
}
# Tests set aside on every web build.
WEB_SET_ASIDE = {
    "res://gdnc/endless_recursion.gd": "the browser's stack ends before Godot's 2048 calls, and its interpreter crashes",
    "res://gdnc/notification_recursion.gd": "the browser's stack ends before Godot's 2048 calls, and its interpreter crashes",
    "res://gdnc/scene_circle.gd": "Godot cannot load scenes that use each other there, which an export leaves as text: its web build stops at a missing resource (web_main.cpp), and the text loader fails with \"Busy\"",
}


def set_aside_on(target):
    """{test: reason} for the tests ``target`` (a TARGETS name) sets aside."""
    tests = {**(WEB_SET_ASIDE if target.startswith("web") else {}), **(WEB_NOTHREADS_SET_ASIDE if target in ("web", "web-side") else {})}
    return {test: reason + " (set aside on this target)" for test, reason in tests.items()}


# Tests set aside in x86 (Windows and Linux) and web release runs: Godot's release
# interpreter divides typed ints by zero unchecked, which x86 traps (the
# process ends with STATUS_INTEGER_DIVIDE_BY_ZERO or SIGFPE), as does
# WebAssembly; arm64 gives 0, so macOS and arm64 Linux run them.
# Debug runs compare them in full.
INT_DIVISION = "Godot's release interpreter crashes on x86 and the web dividing an int by zero"
INT_DIVISION_CRASHES = {
    "res://gdnc/inferred_locals.gd": INT_DIVISION,
    "res://gdnc/int_vector_division.gd": INT_DIVISION,
    "res://gdnc/operator_place_types.gd": INT_DIVISION,
    "res://gdnc/untyped_numbers.gd": INT_DIVISION,
    "res://gdnc/value_types.gd": INT_DIVISION,
    "res://runtime/errors/division_by_zero.gd": INT_DIVISION,
    "res://runtime/errors/modulo_by_zero.gd": INT_DIVISION,
}
# Tests whose results' bytes Windows and x86-64 Linux do not compare, only
# their NaN-blind hash (nan_blind.notest.gd): where two NaNs meet in a sum,
# Godot's builds there may keep the other one's sign (requirements.md, the
# sign of a NaN).
NAN_BLIND_TARGETS = ("windows-x86_64", "windows-x86_32", "linux-x86_64")
NAN_BLIND = {"res://gdnc/inline_math.gd", "res://gdnc/inline_methods.gd", "res://gdnc/inline_operators.gd"}
# Tests whose compiled run alone loads on the engine's pool, where Godot may
# leak the load's own token, an object without references
# (ResourceLoader::_run_load_task()).
POOL_LEAKS = {"res://gdnc/preload_own_thread.gd"}
POOL_LEAK = ["WARNING: 1 ObjectDB instance was leaked at exit (run with `--verbose` for details)."]
# The reason of a test set aside for looking names up, which --release runs
# again with every name kept.
LOOKS_NAMES_UP = "lists or computes names at run time (set aside with --strip-names)"
BYTES_HASH = re.compile(r"(?m)^\d+ bytes, sha256 \w+\n")
RUNNER = "res://runner.gd"
# Registered by make_project(), so loaded by every run, compiled or not.
AUTOLOAD = "res://gdnc/autoload.notest.gd"

ERROR_LOCATION = re.compile(r"(res://[^\s:()]+\.gd):(\d+)")


def find_tests(project):
    """Every test script in ``project`` as a sorted res:// path; helpers (*.notest.gd) and the runner excluded."""
    tests = []
    for sub in (*GODOT_TEST_DIRS, "gdnc"):
        for path in sorted((project / sub).glob("*.gd")):
            if not path.name.endswith(".notest.gd"):
                tests.append(f"res://{sub}/{path.name}")
    return tests


def runtime_errors(stderr, test, helpers=()):
    """The ordered (path, line, message) of the runtime errors in ``stderr`` that point into ``test``
    or one of its ``helpers`` (a helper's own errors, like its parse errors when it fails to load).

    Both the interpreter and compiled debug builds report `SCRIPT ERROR:
    message` with the location on the following `at: function
    (res://x.gd:5)` line, then a backtrace, which is not compared. Release
    builds of GDNC report `ERROR: res://x.gd:5: message`.
    """
    errors = []
    lines = stderr.splitlines()
    for i, line in enumerate(lines):
        text = line.strip()
        if text.startswith("SCRIPT ERROR:") and i + 1 < len(lines):
            found = ERROR_LOCATION.search(lines[i + 1])
            message = text.removeprefix("SCRIPT ERROR:").strip()
        elif text.startswith("ERROR: res://"):
            found = ERROR_LOCATION.search(text)
            message = text[found.end():].lstrip(": ").strip() if found else ""
        else:
            continue
        if found and (found.group(1) == test or found.group(1) in helpers):
            errors.append((found.group(1), int(found.group(2)), message))
    return errors


# Engine text no extension can make the interpreter's: the engine names a
# script by its class, which for compiled scripts is GDNC's own GDNCScript
# (no extension can register a class named GDScript), and a coroutine's
# state likewise GDNCFunctionState, and a callable by its
# method, which an extension's callable cannot give (a compiled lambda shows
# none where the interpreter's shows `<anonymous lambda>`). Documented in
# docs/debugging.md, "Engine messages".
ENGINE_TEXT_LIMITS = ((re.compile(r"'GDNCScript'"), "'GDScript'"), (re.compile(r"'GDNCFunctionState(::|')"), r"'GDScriptFunctionState\1"), (re.compile(r"::<anonymous lambda>'"), "::'"))
# The line the engine adds after a failed load through the ResourceLoader
# class (core_bind.cpp), the only loader an extension can call; the
# interpreter's load() calls the engine's own, which does not add it.
# Left out on both sides (docs/debugging.md, "Engine messages").
# On iOS the line goes on with the C++ condition ("... Condition ...").
# And what Godot says of its own bookkeeping, per call, once a debug build is
# more than 1024 calls deep (GDScriptLanguage::exit_function()).
ENGINE_LINE_LIMITS = (re.compile(r"^Error loading resource: '[^']*'\.(?: |$)"), re.compile(r"^(GDNC: engine error code \[)?Stack underflow! \(Engine Bug\)"))


def engine_errors(stderr):
    """The ordered messages of the errors the engine itself printed in
    ``stderr`` (`ERROR: message`, then `at: function (file.cpp:line)`),
    without their C++ locations, which differ where GDNC reports the same
    error from its own code, and with ENGINE_TEXT_LIMITS applied. Script
    errors are runtime_errors()'."""
    messages = []
    for line in stderr.splitlines():
        text = line.strip()
        if text.startswith("ERROR:") and not text.startswith("ERROR: res://"):
            message = text.removeprefix("ERROR:").strip()
            for pattern, replacement in ENGINE_TEXT_LIMITS:
                message = pattern.sub(replacement, message)
            if not any(pattern.match(message) for pattern in ENGINE_LINE_LIMITS):
                messages.append(message)
    return messages


# The function a script error names, with its class: `at: Inner.test (res://x.gd:5)`.
ERROR_FUNCTION = re.compile(r"^\s+at: (.+) \(res://")
# A frame of the backtrace under an error: `[0] test (res://x.gd:5)`.
BACKTRACE_FRAME = re.compile(r"^\s+\[\d+\] (\S+) \((res://[^\s()]+):(-?\d+)\)$")


def backtraces(stderr):
    """The ordered backtraces under the errors in ``stderr``, script errors'
    and the engine's (ENGINE_LINE_LIMITS left out, as engine_errors()), each
    a list of the function a script error names and the (function, path,
    line) frames, most recent first. Only the
    heading differs compiled ("GDNC backtrace": Godot refuses a second
    language named GDScript, docs/debugging.md)."""
    traces = []
    trace = None
    for line in stderr.splitlines():
        if line[:1] not in ("", " ", "\t"):
            # A new message: an error's backtrace follows it, indented.
            trace = None
            if line.startswith("SCRIPT ERROR:") or (line.startswith("ERROR:") and not line.startswith("ERROR: res://")):
                message = line.removeprefix("SCRIPT ERROR:").removeprefix("ERROR:").strip()
                if not any(pattern.match(message) for pattern in ENGINE_LINE_LIMITS):
                    trace = []
                    traces.append(trace)
        elif trace is not None and (found := ERROR_FUNCTION.match(line)):
            trace.append(found.group(1))
        elif trace is not None and (found := BACKTRACE_FRAME.match(line)):
            trace.append((found.group(1), found.group(2), int(found.group(3))))
    return traces


def error_locations(stderr, test, helpers=()):
    """The ordered (path, line) locations of runtime_errors()."""
    return [(path, line) for path, line, _ in runtime_errors(stderr, test, helpers)]


# An object as print() writes it, "<Node#123>": its ID differs from run to run.
OBJECT_ID = re.compile(r"(<[A-Za-z_][\w.]*#)-?\d+>")


# runner.gd's line for each engine error, with its code and its message.
ENGINE_ERROR_LINE = "GDNC: engine error "


def printed(stdout):
    """game_lines() with object IDs masked, and ENGINE_TEXT_LIMITS applied
    to runner.gd's engine error lines, ENGINE_LINE_LIMITS left out."""
    lines = []
    for line in game_lines(stdout):
        if line.startswith(ENGINE_ERROR_LINE):
            for pattern, replacement in ENGINE_TEXT_LIMITS:
                line = pattern.sub(replacement, line)
            rationale = re.search(r" rationale \[(.*)\]$", line)
            if any(pattern.match(line) or (rationale and pattern.match(rationale.group(1))) for pattern in ENGINE_LINE_LIMITS):
                continue
        elif any(pattern.match(line) for pattern in ENGINE_LINE_LIMITS):
            continue  # iOS prints the engine's errors among the game's lines, message first.
        lines.append(OBJECT_ID.sub(r"\1id>", line))
    return lines


# As the game quits, GDScript reports code that reads a static variable
# already released; compiled code reads an empty one (requirements.md, "Known
# difference: static variables as the game quits").
GONE_STATICS = re.compile(r"^SCRIPT ERROR: Static variable does not exist anymore\..*\n(?:[ \t]+.*\n?)*", re.M)


def compare(test, interpreted, compiled, release=False, helpers=()):
    """Return None if the two runs match, else a short reason.

    In ``release`` builds script errors are not compared: Godot's release
    interpreter reports none of its own, and GDNC's release builds report
    them with their location (docs/debugging.md). The engine's are.
    """
    if compiled is None:
        return "timed out"
    interpreted = subprocess.CompletedProcess([], interpreted.returncode, interpreted.stdout, GONE_STATICS.sub("", interpreted.stderr))
    if compiled.returncode < 0:
        return f"crashed (signal {-compiled.returncode})"
    if compiled.returncode > 128:
        return f"crashed (exit code {compiled.returncode})"
    if compiled.returncode != interpreted.returncode:
        return f"exit code {compiled.returncode}, interpreted {interpreted.returncode}"
    # The test or a script it loads was not compiled, so the bridge refused it.
    if "GDNC: no compiled script" in compiled.stderr:
        return "a script was not compiled"
    # gdnc::report_mistyped_variable (bridge/src/gdnc_runtime_types.cpp).
    # The engine checks what the bridge's ScriptLanguageExtension returns
    # (core/object/script_language_extension.h) and says so on failure.
    if "script_language_extension.h" in compiled.stderr:
        return "the engine rejected the bridge's script language data"
    if "this is a GDNC bug" in compiled.stderr:
        return "GDNC reported a bug"
    expected, actual = printed(interpreted.stdout), printed(compiled.stdout)
    differing = [lines for lines in zip(expected, actual) if lines[0] != lines[1]]
    # iOS's log drops the spaces a line ends with, which the listed lines have.
    listed = [tuple(line.rstrip() for line in lines) for lines in (RELEASE_DIFFERS.get(test, []) if release else [])]
    if len(expected) != len(actual) or [tuple(line.rstrip() for line in lines) for lines in differing] != listed:
        return "output differs"
    if not release and error_locations(interpreted.stderr, test, helpers) != error_locations(compiled.stderr, test, helpers):
        return "error locations differ"
    if not release and runtime_errors(interpreted.stderr, test, helpers) != runtime_errors(compiled.stderr, test, helpers):
        return "error messages differ"
    unsaid = RELEASE_UNSAID.get(test) if release else None
    # iOS's log has the error's code after its message.
    if [error for error in engine_errors(interpreted.stderr) if unsaid is None or not (error == unsaid or error.startswith(unsaid + " "))] != engine_errors(compiled.stderr):
        return "engine errors differ"
    # Release builds report no backtrace unless the project keeps call stacks.
    if not release and backtraces(interpreted.stderr) != backtraces(compiled.stderr):
        return "backtraces differ"
    # What the engine finds still alive at exit: compiled scripts must be
    # released as interpreted ones are, even from objects a test leaks.
    if leaks(interpreted.stderr) != leaks(compiled.stderr) and not (test in POOL_LEAKS and leaks(compiled.stderr) == POOL_LEAK):
        return "leaks at exit differ"
    return None


# A test of GDNC's own whose interpreted run stops at a runtime error in
# test() itself, with statements left, compares nothing after it: both runs
# stop there and pass. Each error belongs in a function of its own, ended
# by it; test() may end on one, or go on only to print that it is not
# reached.
NOT_REACHED = re.compile(r'^print\("(not reached|unreached|unreachable)\b')


def cut_short(test, stderr, source):
    """The line of a runtime error in ``stderr`` that ends ``test``'s
    test() with statements still to run (``source``: the test's lines), or
    None. Only GDNC's own tests (res://gdnc/), in a debug run."""
    if not test.startswith("res://gdnc/"):
        return None
    for _, line, _ in runtime_errors(stderr, test):
        function = next((source[i] for i in range(min(line, len(source)) - 1, -1, -1) if source[i].startswith(("func ", "static func "))), "")
        if not function.startswith("func test("):
            continue
        left = []
        for text in source[line:]:
            if text and not text[0].isspace():
                break
            if text.strip() and not text.strip().startswith("#"):
                left.append(text.strip())
        if left and not NOT_REACHED.match(left[0]):
            return line
    return None


def leaks(stderr):
    """The engine's reports of objects and resources still alive at exit, sorted."""
    return sorted(line.strip() for line in stderr.splitlines() if "leaked at exit" in line)


def parse_results(text):
    """{test: status} from a baseline or results text."""
    results = {}
    for line in text.splitlines():
        if line.strip():
            status, test = line.split(" — ")[0].split(" ", 1)
            results[test] = status
    return results


def failing_scripts(build_output):
    """Ids n of the generated script_<n>.cpp files that a build reported errors in, sorted."""
    return sorted({int(n) for n in re.findall(r"script_(\d+)\.cpp:\d+:\d+: (?:fatal )?error", build_output)})


def generated_from(cpp):
    """The res:// script a generated file is from, named on its first line."""
    match = re.match(r"// Generated by gdnc from (res://.+?\.gd)\. ", cpp.read_text().split("\n", 1)[0])
    return match.group(1) if match else None


def missing_from_results(old, tests):
    """Tests that PASS in the baseline ``old`` but were not run at all (renamed, deleted, or not found)."""
    return sorted(test for test, status in old.items() if status == "PASS" and test not in tests)


def missing_from_baseline(old, tests):
    """Tests that ran but are not in the baseline ``old``: until added
    (--update), nothing would notice them failing."""
    return sorted(test for test in tests if test not in old)


def baseline_regressions(old, new):
    """Tests that PASS in ``old`` but not in ``new`` (both {test: status}), or FAIL only in ``new``."""
    return sorted(test for test, status in old.items() if (status == "PASS" and new.get(test) != "PASS") or (status != "FAIL" and new.get(test) == "FAIL"))


def format_results(results):
    """Baseline text: `STATUS test[ — reason]`, sorted by test."""
    lines = []
    for test in sorted(results):
        status, reason = results[test]
        lines.append(f"{status} {test}" + (f" — {reason}" if reason else ""))
    return "\n".join(lines) + "\n"


# The test add-on (tests/conformance/addon), which only the editor loads:
# every conformance export leaves its folder out (test_targets.py), as a
# platform an add-on's library does not support has none of it.
TEST_ADDON = "gdnc_test_addon"


def build_test_addon(project):
    """Build the test add-on into ``project``, with a .gdextension naming its
    library for this machine's editor only."""
    zig_build.generate_bindings(64)
    zig = shutil.which("zig")
    if zig is None:
        raise CheckFailed("zig not found: the conformance project's test add-on is built with it")
    os_tag, name = {"Darwin": ("macos", "libgdnc_test_addon.dylib"), "Linux": ("linux", "libgdnc_test_addon.so"),
                    "Windows": ("windows", "gdnc_test_addon.dll")}[platform.system()]
    folder = project / TEST_ADDON
    folder.mkdir()
    with zig_build.build_lock():  # A build's end empties the cache this one uses.
        built = subprocess.run([zig, "cc", "-shared", "-O1", "-fPIC", "-I", str(zig_build.GEN_DIR / "include"),
                                str(HERE / "addon" / "test_addon.c"), "-o", str(folder / name)], capture_output=True, text=True)
    if built.returncode != 0:
        raise CheckFailed(f"building the test add-on failed\n{built.stdout}{built.stderr}")
    arch = "" if os_tag == "macos" else ".arm64" if platform.machine().lower() in ("arm64", "aarch64") else ".x86_64"
    (folder / "gdnc_test_addon.gdextension").write_text(
        f'[configuration]\n\nentry_symbol = "gdnc_test_addon_init"\ncompatibility_minimum = "4.3"\n\n'
        f'[libraries]\n\n{os_tag}.editor{arch} = "res://{TEST_ADDON}/{name}"\n')


def make_project(scripts=None, call_stacks=False):
    """(Re)create the conformance project from Godot's tests and
    tests/conformance, or with ``scripts`` ({path under gdnc/: source}) as
    its only tests (tools/fuzz.py)."""
    shutil.rmtree(PROJECT, ignore_errors=True)
    (PROJECT / "bin").mkdir(parents=True)
    settings = (TESTS / "project.godot").read_text()
    if "[application]\n" not in settings:
        raise CheckFailed(f"no [application] section in {TESTS / 'project.godot'}; cannot set the main scene")
    settings = settings.replace("[application]\n", '[application]\n\nrun/main_scene="res://main.tscn"\n', 1)
    # Godot's tests keep call stacks in release builds, which few games do; the
    # release code compiled without them differs (small functions inline in
    # headers, calls counted by gdnc::CallDepth), and is what players get.
    kept = "settings/gdscript/always_track_call_stacks=true"
    if kept not in settings:
        raise CheckFailed(f"{TESTS / 'project.godot'} no longer sets always_track_call_stacks")
    if not call_stacks:
        settings = settings.replace(kept, kept.replace("true", "false"))
    # For gdnc/autoload_access.gd: Godot's tests have no autoload.
    settings += f'\n[autoload]\n\nFeatureAutoload="*{AUTOLOAD}"\n'
    # The targets run exported games, and Apple's arm64 exports need ETC2/ASTC
    # texture compression.
    settings += "\n[rendering]\n\ntextures/vram_compression/import_etc2_astc=true\n"
    (PROJECT / "project.godot").write_text(settings)
    shutil.copy2(REPO / "tests" / "projects" / "spike1" / "bin" / "gdnc.gdextension", PROJECT / "bin")
    build_test_addon(PROJECT)
    for name in ("main.tscn", "runner.gd"):
        shutil.copy2(HERE / name, PROJECT / name)
    if scripts is not None:
        (PROJECT / "gdnc").mkdir()
        shutil.copy2(REPO / "tests" / AUTOLOAD.replace("res://", "conformance/"), PROJECT / "gdnc")
        for name, source in scripts.items():
            (PROJECT / "gdnc" / name).write_text(source)
    else:
        shutil.copy2(TESTS / "utils.notest.gd", PROJECT / "utils.notest.gd")
        # The same layout as in Godot's tree: tests preload "../../utils.notest.gd".
        for sub in GODOT_TEST_DIRS:
            shutil.copytree(TESTS / sub, PROJECT / sub)
        # GDNC's own regression tests, in the same format.
        shutil.copytree(HERE / "gdnc", PROJECT / "gdnc")
    # The extension list written first, as in a project opened before: when
    # Godot 4.8's editor finds the test add-on during a small project's first
    # import (a fuzz script being shrunk), it crashes registering its class.
    (PROJECT / ".godot").mkdir()
    (PROJECT / ".godot" / "extension_list.cfg").write_text(f"res://bin/gdnc.gdextension\nres://{TEST_ADDON}/{TEST_ADDON}.gdextension\n")
    # Importing generates the rest of .godot/, including the global class cache.
    import_project(PROJECT)


def run_test(target, test, compiled):
    """Run one test on ``target``; return the CompletedProcess, or None on
    timeout (after the target's ``timeout_retries``)."""
    for _ in range(1 + getattr(target, "timeout_retries", 0)):
        try:
            return target.run(test, compiled)
        except subprocess.TimeoutExpired:
            pass
    return None


def interpreted_key(target):
    """A digest of what an interpreted run depends on: the target's
    reference files (the Godot binaries it runs or exports with) and every
    file of the project (tests, helpers, runner, project.godot).

    The bridge is left out: interpreted runs load it inert, and the other
    harnesses run interpreted projects with the current bridge.
    """
    digest = hashlib.sha256()
    for reference in target.reference_files():
        digest.update(Path(reference).read_bytes())
    for path in sorted(PROJECT.rglob("*")):
        relative = path.relative_to(PROJECT).as_posix()
        if path.is_file() and not relative.startswith((".godot/", "bin/")):
            digest.update(relative.encode() + b"\0" + path.read_bytes())
    return digest.hexdigest()


def run_interpreted(target, test, cache):
    """run_test(target, test, compiled=False), from ``cache`` (a folder, or
    None for no cache) if it ran before. A crash may be Godot's own, once in
    many runs (threads_shared_values.gd on macOS): run once more, never kept."""
    entry = cache / (hashlib.sha256(test.encode()).hexdigest() + ".json") if cache else None
    if entry and entry.exists():
        saved = json.loads(entry.read_text())
        return subprocess.CompletedProcess([], saved["code"], saved["stdout"], saved["stderr"])
    result = run_test(target, test, compiled=False)
    if result is not None and result.returncode < 0:
        print(f"{test}: the interpreter crashed (signal {-result.returncode}); running it again", flush=True)
        result = run_test(target, test, compiled=False)
    if entry and result is not None and result.returncode >= 0:
        entry.write_text(json.dumps({"code": result.returncode, "stdout": result.stdout, "stderr": result.stderr}))
    return result


def emit(paths, out_dir, flags=(), warnings=None):
    """`gdnc emit` ``paths`` into ``out_dir`` with ``flags``; return the error text ('' on success).

    The compiler's warnings ("gdnc: warning: ...") are added to ``warnings``, if given.
    """
    shutil.rmtree(out_dir, ignore_errors=True)
    try:
        result = subprocess.run(
            [str(GDNC), "--headless", "--path", str(PROJECT), "--script", str(CLI), "--", "emit", *flags, str(out_dir), *paths],
            capture_output=True, text=True, timeout=300,
        )
    except subprocess.TimeoutExpired:
        return "gdnc emit timed out"
    if warnings is not None:
        warnings += [line for line in result.stdout.splitlines() if line.startswith("gdnc: warning: ")]
    if result.returncode == 0:
        return ""
    output = (result.stderr + result.stdout).splitlines()
    # The compiler's own message names the construct; then a script error
    # (it names a res:// path); other ERROR lines are usually noise, like the
    # bridge library not being built yet.
    errors = ([line for line in output if "gdnc:" in line] or [line for line in output if line.startswith("res://")]
              or [line for line in output if "res://" in line] or [line for line in output if "ERROR" in line])
    return (errors or ["emit failed"])[0].strip()


def helpers():
    """Every helper script (*.notest.gd) in the project, as {res:// path: class_name or None}."""
    found = {}
    # In any case: Godot loads a script whatever its extension's case.
    for path in sorted(PROJECT.rglob("*.notest.gd", case_sensitive=False)):
        match = re.search(r"^class_name\s+(\w+)", path.read_text(), re.MULTILINE)
        found["res://" + path.relative_to(PROJECT).as_posix()] = match.group(1) if match else None
    return found


def needed_helpers(script):
    """The helpers ``script`` uses, by class name or by file name, any other
    script it loads by path (a test may load another), and those these use in
    turn, which must be compiled with it.

    shortcut: found by text search, not a dependency scan.
    """
    found = helpers()
    needed, pending = [], [script]
    while pending:
        user = PROJECT / pending.pop().removeprefix("res://")
        source = user.read_text()
        for loaded in re.findall(r'load\("([^"]+\.gd)"\)', source):
            file = PROJECT / loaded.removeprefix("res://") if loaded.startswith("res://") else Path(os.path.normpath(user.parent / loaded))
            path = "res://" + file.relative_to(PROJECT).as_posix()
            if file.exists() and path != script and path not in needed:
                needed.append(path)
                pending.append(path)
        for path, name in found.items():
            if path != script and path not in needed and ((name and re.search(rf"\b{name}\b", source)) or path.rsplit("/", 1)[-1] in source):
                needed.append(path)
                pending.append(path)
    return needed


def classify(tests):
    """{test: compile error} for every test GDNC cannot compile.

    A test is compiled with the helpers it uses (see needed_helpers); a test
    whose helper does not compile is unsupported for that reason.
    """
    def one(test):
        with tempfile.TemporaryDirectory() as tmp:
            return test, emit([test, *needed_helpers(test)], Path(tmp) / "out")
    def one_helper(helper):
        with tempfile.TemporaryDirectory() as tmp:
            return helper, emit([helper, *needed_helpers(helper)], Path(tmp) / "out")
    with ThreadPoolExecutor(max_workers=4) as pool:
        helper_errors = {helper: error for helper, error in pool.map(one_helper, helpers()) if error}
        errors = {test: error for test, error in pool.map(one, tests) if error}
    for test in tests:
        broken = [helper for helper in needed_helpers(test) if helper in helper_errors]
        if broken:
            errors[test] = f"needs {broken[0]}: {helper_errors[broken[0]]}"
    return errors


def run_all(tests, target, strip_names=False, show_diff=False, split_loops=False):
    """Run ``tests`` on ``target`` (test_targets), with names stripped if
    ``strip_names`` and loops in batches, as on the web, if ``split_loops``;
    return {test: (status, reason)}."""
    if not GDNC.exists():
        raise CheckFailed(f"{GDNC} not found; run tools/build_gdnc.py")
    # Emitting every test at once almost always works; only when it fails is
    # each test compiled alone, to find which ones cannot be.
    everything = sorted({RUNNER, AUTOLOAD, *tests, *(helper for test in tests for helper in needed_helpers(test))})
    flags = ["--strip-names", "--strip-names-aggressively"] if strip_names else []
    if split_loops or (target.name.startswith("web") and getattr(target, "config", None) == "template_release"):
        flags.append("--split-loops")  # As web release exports are built.
    unsupported = classify(tests) if emit(everything, EMIT_DIR, flags) else {}
    supported = [test for test in tests if test not in unsupported]
    results = {test: ("UNSUPPORTED", reason) for test, reason in unsupported.items()}

    # One build for all tests. A test whose generated C++ does not compile is
    # a FAIL; the build is retried without it.
    while True:
        needed = {helper for test in supported for helper in needed_helpers(test)}
        paths = sorted({RUNNER, AUTOLOAD, *needed, *supported})
        warnings = []
        error = emit(paths, EMIT_DIR, flags, warnings)
        if error:
            raise CheckFailed(f"emitting the runner and the supported tests failed: {error}")
        built, output = target.build(EMIT_DIR)
        if built:
            break
        broken = sorted({generated_from(EMIT_DIR / f"script_{n}.cpp") for n in failing_scripts(output)} - {None})
        if not broken or RUNNER in broken or AUTOLOAD in broken or any(path in needed for path in broken):
            raise CheckFailed(f"bridge build failed\n{output[-4000:]}")
        for test in broken:
            results[test] = ("FAIL", "generated C++ does not compile")
            supported.remove(test)
    if strip_names:
        # "...: res://runtime/features/member_info.gd:12: get_method_list() ..."
        dynamic = {match.group(1) for line in warnings if (match := re.search(r"(res://\S+\.gd):\d+:", line))}
        for test in list(supported):
            if test in dynamic or any(helper in dynamic for helper in needed_helpers(test)):
                results[test] = ("UNSUPPORTED", LOOKS_NAMES_UP)
                supported.remove(test)
    target.names_aside = [test for test, (_, reason) in results.items() if reason == LOOKS_NAMES_UP]

    # Prove the compiled runs really are compiled: without the bridge, they
    # would silently run the interpreter and every test would pass.
    for test, reason in set_aside_on(target.name).items():
        if test in supported:
            results[test] = ("UNSUPPORTED", reason)
            supported.remove(test)
    compiled_only = []
    crashes, release = DEBUG_CRASHES, getattr(target, "config", None) == "template_release"
    if release:
        crashes = {**RELEASE_CRASHES, **(INT_DIVISION_CRASHES if "-x86_" in target.name or target.name.startswith("web") else {})}
    for test in [test for test in supported if test in crashes]:
        results[test] = ("UNSUPPORTED", crashes[test] + (" (set aside with --release)" if release and test not in DEBUG_CRASHES else ""))
        supported.remove(test)
        if test in RELEASE_CRASHES and not isinstance(target, test_targets.Windows):
            compiled_only.append(test)
    target.tests = supported  # What a Windows bundle runs.
    target.start()
    try:
        if supported:
            try:
                probe = target.run(supported[0], True, verbose=True)
            except subprocess.TimeoutExpired as hung:
                # The bridge reports at start-up, before the test that hangs
                # (which its own run reports as timed out).
                probe = subprocess.CompletedProcess(hung.cmd, None, *(text.decode(errors="replace") if isinstance(text, bytes) else text or "" for text in (hung.stdout, hung.stderr)))
            if "GDNC: bridge active" not in probe.stdout:
                raise CheckFailed(f"the bridge did not activate in a compiled run\n{probe.stdout[-3000:]}\n{probe.stderr[-3000:]}")
            # Each native path the runtime checks at start-up reports itself
            # with --verbose (bridge/src/register_types.cpp); one that fell
            # back to the engine still passes every test, only slower, so it
            # fails here (a Godot upgrade moved a layout: docs/UPGRADING.md).
            fallbacks = [line for line in probe.stdout.splitlines() if line.startswith("GDNC: ") and (" off (" in line or "through the engine (" in line)]
            if fallbacks:
                raise CheckFailed("native paths fell back to the engine (see docs/UPGRADING.md, \"Engine memory read natively\")\n" + "\n".join(fallbacks))

        cache = None
        if target.caches_interpreted:
            cache = INTERPRETED_CACHE / interpreted_key(target)
            if not cache.exists():
                # Only the current key's results are kept.
                shutil.rmtree(INTERPRETED_CACHE, ignore_errors=True)
                cache.mkdir(parents=True)

        def one(test):
            interpreted = run_interpreted(target, test, cache)
            if interpreted is None:
                return test, ("FAIL", "interpreted run timed out")
            compiled = run_test(target, test, compiled=True)
            if target.name in NAN_BLIND_TARGETS and test in NAN_BLIND:
                interpreted, compiled = (run if run is None else subprocess.CompletedProcess(run.args, run.returncode, BYTES_HASH.sub("", run.stdout), run.stderr)
                                         for run in (interpreted, compiled))
            release = getattr(target, "config", None) == "template_release"
            reason = compare(test, interpreted, compiled, release=release, helpers=needed_helpers(test))
            if reason is None and not release and CHECK_CUT_SHORT:
                short = cut_short(test, interpreted.stderr, (PROJECT / test.removeprefix("res://")).read_text().splitlines())
                if short is not None:
                    reason = f"test() stops at the runtime error on line {short} with code left: move it into a function of its own"
            if reason is not None and show_diff and compiled is not None:
                for label, a, b in (("output", game_lines(interpreted.stdout), game_lines(compiled.stdout)),
                                    ("engine errors", engine_errors(interpreted.stderr), engine_errors(compiled.stderr)),
                                    ("errors", interpreted.stderr.splitlines(), compiled.stderr.splitlines())):
                    diff = "\n".join(difflib.unified_diff(a, b, f"interpreted {label}", f"compiled {label}", lineterm=""))
                    if diff:
                        print(f"--- {test}\n{diff}", flush=True)
            return test, ("PASS", None) if reason is None else ("FAIL", reason)

        with ThreadPoolExecutor(max_workers=target.workers) as pool:
            results.update(pool.map(one, supported))
            for test, run in zip(compiled_only, pool.map(lambda test: run_test(target, test, compiled=True), compiled_only)):
                if run is None or run.returncode != 0:
                    results[test] = ("FAIL", f"compiled, it {'times out' if run is None else f'ends with exit code {run.returncode}'}, where Godot's interpreter crashes")
    finally:
        target.stop()
        # Every run generates its scripts anew, so their objects (a gigabyte
        # after some runs) are never used again.
        for objects in zig_build.ZIG_DIR.glob("*/*/obj"):
            shutil.rmtree(zig_build.object_path(EMIT_DIR / "script.cpp", objects).parent, ignore_errors=True)
    return results


def utility_coverage():
    """GDScript utility functions of the pinned Godot that the emitter does not compile.

    Godot registers them in gdscript_utility_functions.cpp; the emitter lists
    the ported ones in its SUPPORTED array (emit_call_gdscript_utility).
    """
    source = (REPO / "thirdparty/godot/modules/gdscript/gdscript_utility_functions.cpp").read_text()
    registered = re.findall(r"^\s+REGISTER_FUNC\(\s*_?(\w+)\s*,", source, re.MULTILINE)  # Calls, not the #define.
    emitter = "".join(path.read_text() for path in sorted((REPO / "compiler/modules/gdnc").glob("gdnc_emitter*.cpp")))
    block = re.search(r"SUPPORTED\[\] = \{([^}]*)\}", emitter)
    return sorted(set(registered) - set(re.findall(r'"(\w+)"', block.group(1))))


def untested_methods():
    """Methods of COVERED_CLASSES no conformance test calls or names in a string, as "Class.method".

    GDNC answers these itself for scripts, their objects and their functions.
    Only a use is seen, not whether every kind of object is asked.
    """
    api = json.loads(godot_version.api_file().read_text(encoding="utf-8"))
    folders = (HERE, REPO / "thirdparty/godot/modules/gdscript/tests/scripts/runtime")
    text = "\n".join(path.read_text(encoding="utf-8", errors="replace") for folder in folders for path in sorted(folder.rglob("*.gd")))
    text = re.sub(r"^\s*#.*", "", text, flags=re.MULTILINE)
    used = set(re.findall(r"(?<!func )\b(\w+)\(", text)) | set(re.findall(r"[\"'](\w+)[\"']", text))
    classes = {one["name"]: one for one in (*api["classes"], *api["builtin_classes"])}
    return [f"{name}.{method['name']}" for name in COVERED_CLASSES for method in classes[name]["methods"]
            if not method.get("is_virtual") and method["name"] not in used]


def self_test():
    """Check the parts that need no Godot."""
    assert set_aside_on("web-side") == set_aside_on("web") and set_aside_on("web-threads-side") == set_aside_on("web-threads")
    assert "res://gdnc/autoload_access_thread.gd" in set_aside_on("web") and "res://gdnc/autoload_access_thread.gd" not in set_aside_on("web-threads")
    assert not set_aside_on("windows-x86_32") and not set_aside_on("host")
    crash = subprocess.CompletedProcess([], 139, "", "")  # In a container.
    assert compare("res://a.gd", crash, crash) == "crashed (exit code 139)"  # As Godot's run did: no agreement.
    assert BYTES_HASH.sub("", "a\n9066100 bytes, sha256 811f69c7\nNaN-blind sha256 99\n") == "a\nNaN-blind sha256 99\n"
    class Crashing:  # Its interpreter crashes on the first run only.
        codes = [-6, 0]

        def run(self, test, compiled):
            return subprocess.CompletedProcess([], self.codes.pop(0), "", "")

    assert run_interpreted(Crashing(), "res://a.gd", None).returncode == 0
    untested = untested_methods()
    assert not untested, f"no conformance test calls these (add them to tests/conformance/gdnc/object_functions.gd): {untested}"
    missing = utility_coverage()
    assert not missing, f"new GDScript utility functions to port to bridge/src/gdnc_utility.cpp: {missing}"
    # The runtime's GDScriptUtility values and their names in the same order,
    # and the same functions as the emitter's SUPPORTED.
    header = (REPO / "bridge/src/gdnc_runtime_types.h").read_text()
    values = re.search(r"enum class GDScriptUtility \{([^}]*)\}", header).group(1).replace(" ", "").split(",")
    names = re.findall(r'"(\w+)"', re.search(r"GDSCRIPT_UTILITY_NAMES\[\] = \{([^}]*)\}", (REPO / "bridge/src/gdnc_utility.cpp").read_text()).group(1))
    emitter = "".join(path.read_text() for path in sorted((REPO / "compiler/modules/gdnc").glob("gdnc_emitter*.cpp")))
    supported = re.findall(r'"(\w+)"', re.search(r"SUPPORTED\[\] = \{([^}]*)\}", emitter).group(1))
    assert values == [name.upper() for name in names] + ["MAX"], f"GDScriptUtility and GDSCRIPT_UTILITY_NAMES differ: {values} {names}"
    assert sorted(names) == sorted(supported), f"GDSCRIPT_UTILITY_NAMES and the emitter's SUPPORTED differ: {names} {supported}"

    interpreted_err = (
        "SCRIPT ERROR: Out of bounds get index '4' (on base: 'Array')\n   at: test (res://errors/a.gd:5)\n"
        "   GDScript backtrace (most recent call first):\n       [0] test (res://errors/a.gd:5)\n       [1] _ready (res://errors/a.gd:9)\n"
    )
    gdnc_err = "ERROR: res://errors/a.gd:5: Out of bounds get index '4'\n   at: push_error (core/variant/variant_utility.cpp:1)\n"
    assert error_locations(interpreted_err, "res://errors/a.gd") == [("res://errors/a.gd", 5)]

    # cut_short(): an error in test() with code left, not one that ends it,
    # is followed by a not-reached print, or is in another function.
    stopped = lambda line: f"SCRIPT ERROR: x\n   at: test (res://gdnc/t.gd:{line})\n"
    source = ["func helper():", "\tvar a = null", "\ta.x()", "\tprint(1)", "", "", "func test():", "\tvar b = null", "\tb.x()", "\tprint(2)", "\tb.y() # comment", "\tprint(\"not reached\")"]
    assert cut_short("res://gdnc/t.gd", stopped(9), source) == 9
    assert cut_short("res://gdnc/t.gd", stopped(11), source) is None
    assert cut_short("res://gdnc/t.gd", stopped(12), source) is None
    assert cut_short("res://gdnc/t.gd", stopped(3), source) is None
    assert cut_short("res://runtime/t.gd", stopped(9), source) is None
    assert error_locations(gdnc_err, "res://errors/a.gd") == [("res://errors/a.gd", 5)]
    assert error_locations("ERROR: res://errors/b.gd:3: x", "res://errors/a.gd") == []
    assert error_locations("ERROR: res://errors/b.gd:3: x", "res://errors/a.gd", ["res://errors/b.gd"]) == [("res://errors/b.gd", 3)]
    assert runtime_errors(interpreted_err, "res://errors/a.gd") == [("res://errors/a.gd", 5, "Out of bounds get index '4' (on base: 'Array')")]
    assert runtime_errors(gdnc_err, "res://errors/a.gd") == [("res://errors/a.gd", 5, "Out of bounds get index '4'")]
    # backtraces(): each error's frames, the heading aside; a warning's and a
    # left-out engine line's are not an error's.
    assert backtraces(interpreted_err) == [["test", ("test", "res://errors/a.gd", 5), ("_ready", "res://errors/a.gd", 9)]]
    assert backtraces(interpreted_err.replace("GDScript backtrace", "GDNC backtrace")) == backtraces(interpreted_err)
    assert backtraces(interpreted_err.replace(":5)\n       [1]", ":4)\n       [1]")) != backtraces(interpreted_err)
    assert backtraces(interpreted_err.replace("at: test", "at: Inner.test")) != backtraces(interpreted_err)
    warned = "WARNING: w\n   at: f (x.cpp:1)\n   GDScript backtrace (most recent call first):\n       [0] f (res://b.gd:2)\n"
    loading = "ERROR: Error loading resource: 'res://m.tres'.\n   at: load (core/core_bind.cpp:82)\n   GDNC backtrace (most recent call first):\n       [0] test (res://b.gd:4)\n"
    assert backtraces(interpreted_err + warned + loading + "ERROR: e\n   at: f (x.cpp:1)\n") == backtraces(interpreted_err) + [[]]

    old = {"res://a.gd": "PASS", "res://b.gd": "FAIL", "res://c.gd": "PASS"}
    new = {"res://a.gd": "PASS", "res://b.gd": "PASS", "res://c.gd": "UNSUPPORTED"}
    assert baseline_regressions(old, new) == ["res://c.gd"]
    assert baseline_regressions(old, {**new, "res://c.gd": "PASS"}) == []
    assert baseline_regressions({"res://d.gd": "UNSUPPORTED"}, {"res://d.gd": "FAIL"}) == ["res://d.gd"]

    text = format_results({"res://b.gd": ("UNSUPPORTED", "res://b.gd:1: gdnc: unsupported lambda"), "res://a.gd": ("PASS", None)})
    assert text == "PASS res://a.gd\nUNSUPPORTED res://b.gd — res://b.gd:1: gdnc: unsupported lambda\n", text
    assert parse_results(text) == {"res://a.gd": "PASS", "res://b.gd": "UNSUPPORTED"}

    build_output = "build/conformance/emit/script_3.cpp:12:5: error: no member named 'x'\nscript_3.cpp:14:1: error: y\n/a/b/script_10.cpp:1:2: error: z\nscript_4.cpp:9:9: warning: w\n"
    assert failing_scripts(build_output) == [3, 10], failing_scripts(build_output)
    with tempfile.TemporaryDirectory() as tmp:
        cpp = Path(tmp) / "script_3.cpp"
        cpp.write_text("// Generated by gdnc from res://runtime/a b.gd. Do not edit: changes are lost on the next export.\n")
        assert generated_from(cpp) == "res://runtime/a b.gd", generated_from(cpp)

    ok = subprocess.CompletedProcess([], 0, "out\n", "")
    assert compare("res://a.gd", ok, subprocess.CompletedProcess([], 0, "out\n", "ERROR: GDNC: no compiled script for res://b.gd\n")) == "a script was not compiled"
    assert compare("res://a.gd", ok, subprocess.CompletedProcess([], 1, "out\n", "")) == "exit code 1, interpreted 0"
    assert compare("res://a.gd", ok, ok) is None
    assert printed("GDNC: engine error code [x] rationale [type 'GDNCScript'.]\n") == ["GDNC: engine error code [x] rationale [type 'GDScript'.]"]
    assert printed("GDNC: engine error code [x] rationale [from 'callv': 'GDNCFunctionState::_signal_callback': y]\n") == ["GDNC: engine error code [x] rationale [from 'callv': 'GDScriptFunctionState::_signal_callback': y]"]
    assert printed("<RefCounted#-9223372010615208566> <Node#42>\n") == ["<RefCounted#id> <Node#id>"], printed("<RefCounted#-92> <Node#42>\n")
    reported = subprocess.CompletedProcess([], 0, "out\n", "ERROR: res://a.gd:3: Division by zero error in operator '/'.\n")
    assert compare("res://a.gd", ok, reported) == "error locations differ"
    assert compare("res://a.gd", ok, reported, release=True) is None
    # What RELEASE_DIFFERS and RELEASE_UNSAID list, also as iOS's log has it; in release only, and nothing else.
    test, unsaid = "res://gdnc/inferred_value_flows.gd", "res://runtime/errors/compat_get_property_list.gd"
    def output(out, err=""):
        return subprocess.CompletedProcess([], 0, out, err)
    for end in (" ", ""):
        assert compare(test, output("<null>\nlocal <null>\n"), output(f"[]\nlocal{end}\n"), release=True) is None
    assert compare(test, output("<null>\nlocal <null>\n"), output("[]\nlocal \n")) == "output differs"
    assert compare(test, output("<null>\nlocal <null>\n"), output("[]\nlocal 0\n"), release=True) == "output differs"
    for code in ("", ' Condition "x" is true.'):
        said = output("", f"ERROR: {RELEASE_UNSAID[unsaid]}{code}\n")
        assert compare(unsaid, said, output(""), release=True) is None and compare(unsaid, said, output("")) == "engine errors differ"
    assert compare(unsaid, output("", "ERROR: other\n"), output(""), release=True) == "engine errors differ"
    leaked = subprocess.CompletedProcess([], 0, "out\n", POOL_LEAK[0] + "\n")
    assert compare("res://a.gd", ok, leaked) == "leaks at exit differ" and compare(min(POOL_LEAKS), ok, leaked) is None
    gone = "SCRIPT ERROR: Static variable does not exist anymore. Since the order...\n   at: f (res://a.gd:3)\n   GDScript backtrace (most recent call first):\n       [0] f (res://a.gd:3)\n"
    other = "SCRIPT ERROR: Division by zero error in operator '/'.\n   at: f (res://a.gd:4)\n"
    assert GONE_STATICS.sub("", other + gone + other) == other + other
    assert compare("res://a.gd", subprocess.CompletedProcess([], 0, "out\n", gone), ok) is None
    listed = "res://gdnc/devirtualized_calls.gd"
    nulls, zeros = (subprocess.CompletedProcess([], 0, f"{value}\nafter\n", "") for value in ("<null>", "0"))
    assert compare(listed, nulls, zeros, release=True) is None and compare(listed, nulls, zeros) == "output differs"
    assert compare(listed, nulls, nulls, release=True) == "output differs", "a listed line that no longer differs must be taken off"

    assert missing_from_results({"res://a.gd": "PASS", "res://gone.gd": "PASS", "res://u.gd": "UNSUPPORTED"}, {"res://a.gd"}) == ["res://gone.gd"]
    assert missing_from_baseline({"res://a.gd": "PASS"}, {"res://a.gd", "res://new.gd"}) == ["res://new.gd"]

    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        (root / "runtime" / "features").mkdir(parents=True)
        (root / "runtime" / "errors").mkdir()
        for name in ("runtime/features/x.gd", "runtime/features/helper.notest.gd", "runtime/errors/y.gd"):
            (root / name).touch()
        assert find_tests(root) == ["res://runtime/features/x.gd", "res://runtime/errors/y.gd"], find_tests(root)

    with tempfile.TemporaryDirectory() as tmp:
        cache = Path(tmp)
        (cache / "config").write_text("{}")
        (cache / "ab").mkdir()
        for age, name in enumerate(["new", "mid", "old"]):
            (cache / "ab" / name).write_bytes(b"x" * 10)
            os.utime(cache / "ab" / name, (1000 - age, 1000 - age))
        prune_scons_cache(cache, 25)
        assert sorted(p.name for p in cache.rglob("*") if p.is_file()) == ["config", "mid", "new"]
    print("PASS self-test")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--update", action="store_true", help="write the results to tests/conformance/baseline.txt")
    parser.add_argument("--only", help="run only tests matching this glob, e.g. 'res://runtime/features/for_*'")
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--strip-names", action="store_true", help="compile with release name stripping")
    parser.add_argument("--release", action="store_true", help="release exports, names stripped")
    parser.add_argument("--verify", action="store_true", help="check at run time what the compiler proved to leave out checks (this Mac only)")
    parser.add_argument("--split-loops", action="store_true", help="run loops in batches, as web release exports do; with --verify, of a few passes")
    parser.add_argument("--call-stacks", action="store_true", help="with the project setting that keeps call stacks in release builds")
    parser.add_argument("--diff", action="store_true", help="print how each failing test's runs differ")
    parser.add_argument("--target", choices=test_targets.TARGETS, default="host", help="where the tests run (tools/test_targets.py)")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return 0
    args.strip_names = args.strip_names or args.release
    if args.target != "host" or args.release:
        # Its own folders, so targets can run at the same time (tools/regress.py).
        global PROJECT, EMIT_DIR, INTERPRETED_CACHE
        work = REPO / "build" / ("conformance" + (f"-{args.target}" if args.target != "host" else "") + ("-release" if args.release else ""))
        PROJECT, EMIT_DIR, INTERPRETED_CACHE = work / "project", work / "emit", work / "interpreted"
    try:
        make_project(call_stacks=args.call_stacks)
        tests = find_tests(PROJECT)
        if args.only:
            tests = [test for test in tests if fnmatch.fnmatch(test, args.only)]
        results, bundles = {}, []
        # Release: first with names stripped, then what that set aside with names kept.
        for names_kept in (False, True) if args.release else (False,):
            target = test_targets.target(args.target, PROJECT, release=args.release, verify=args.verify, names_kept=names_kept)
            try:
                results.update(run_all(tests, target, strip_names=args.strip_names and not names_kept, show_diff=args.diff, split_loops=args.split_loops))
            except test_targets.BundleWritten as written:
                bundles.append(str(written))
            tests = target.names_aside
            if not tests:
                break
    except CheckFailed as failure:
        print(f"FAIL {failure}")
        return 1
    if bundles:
        print(f"{', '.join(bundles)}: copy build/windows/ to the Windows PC, run `python run_tests.py` in it, "
              "bring the results-*.json files back to build/windows/, then run this again")
        return 0

    text = format_results(results)
    print(text, end="")
    counts = {status: sum(1 for s, _ in results.values() if s == status) for status in ("PASS", "FAIL", "UNSUPPORTED")}
    print(f"pass {counts['PASS']} / fail {counts['FAIL']} / unsupported {counts['UNSUPPORTED']} of {len(results)}")

    if args.strip_names or set_aside_on(args.target):
        # Compared with the baseline, without the tests set aside.
        args.update = False
        results = {test: result for test, result in results.items() if not (result[1] or "").endswith(("(set aside with --strip-names)", "(set aside with --release)", "(set aside on this target)"))}
    if args.update and not args.only:
        BASELINE.write_text(text)
        print(f"wrote {BASELINE.relative_to(REPO)}")
        return 0
    if args.update:
        print("note: --update is ignored with --only (the baseline covers every test)")
    old = parse_results(BASELINE.read_text()) if BASELINE.exists() else {}
    if not args.only and not args.strip_names:
        missing = missing_from_results(old, set(results) | set(set_aside_on(args.target)))
        if missing:
            print("FAIL baseline tests that passed were not run:\n  " + "\n  ".join(missing))
            return 1
        unlisted = missing_from_baseline(old, results)
        if unlisted:
            print("FAIL tests not in the baseline (add them with --update):\n  " + "\n  ".join(unlisted))
            return 1
    old = {test: status for test, status in old.items() if test in results}
    regressions = baseline_regressions(old, {test: status for test, (status, _) in results.items()})
    if regressions:
        print("FAIL regressions against the baseline:\n  " + "\n  ".join(regressions))
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
