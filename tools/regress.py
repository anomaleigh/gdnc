#!/usr/bin/env python3
"""Run GDNC's checks at one of two levels and summarise them.

- quick: what a change to the compiler, the emitter or the runtime can
  break, in about twelve minutes: the docs naming only the pinned Godot
  release (godot_version --docs), the engine code GDNC mirrors, unchanged in
  the pinned Godot (mirror_check), the machine code of the runtime's inline
  fast paths (hotpath_check), the compiler build and its IR golden files
  (spike2), the C++ golden files (spike3), the conformance suite (Godot's
  GDScript tests and tests/conformance/gdnc/) in debug and in release, the
  compiler's own use of memory (memory_check), the real projects' own
  test suites, interpreted and compiled, the phase 3 project (exports
  through the plugin, Run Compiled, built-in scripts), and a short run of the
  physics and network soak. Run before each merge.
- full: every check: the quick ones, every phase's export checks (all
  targets, Linux in Docker, iOS), the debuggers, the feature tour and map,
  the conformance suite with stripped names, in batches, and in debug and
  release on Linux (x86-32, arm32, x86-64 and arm64, in Docker) and in the iOS simulator, in release in Chrome, the differential fuzzer's fixed
  set of random scripts (here and on 32-bit Linux) and of groups of scripts that use each other and scripts that fail, the real projects' release
  exports played and timed, Godot's demo projects (in debug and in release), and every other project
  in ../gdnc-corpus compiled. Run once a batch of work is merged.

Each step's output goes to build/regress/<step>.log; build/regress/summary.txt
lists each step's result and time as it finishes, and ends with DONE. Every
step runs even after one fails; the exit code is 1 if any failed. A step
that runs too long (STEP_TIMEOUT and the others below) fails, killed with
every process it started.

Usage:
    python3 tools/regress.py [--level quick|full] [--from STEP] [--only STEP,...]
"""

import argparse
import contextlib
import os
import re
import signal
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from package_toolchain import package  # noqa: E402
from real_projects_check import TESTBEDS  # noqa: E402
from spike1_check import GODOT  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
LOGS = REPO / "build" / "regress"
PYTHON = sys.executable


# How long a step, or one command of the real projects' steps, may run
# before it counts as hung: a hang otherwise stalls the whole regression,
# with Godot still running.
STEP_TIMEOUT = 3 * 3600
IMPORT_TIMEOUT = 600
BUILD_TIMEOUT = 1800
TESTS_TIMEOUT = 1200


def start(command, log=None):
    """Start ``command`` in a process group of its own, so that it can be
    stopped with every process it started (games, Godot, the compiler)."""
    output = log if log is not None else subprocess.PIPE
    return subprocess.Popen(command, stdout=output, stderr=subprocess.STDOUT, cwd=REPO, text=log is None, start_new_session=True)


def stop(process):
    """Kill ``process`` and its group if it is still running."""
    if process.poll() is None:
        with contextlib.suppress(ProcessLookupError):
            os.killpg(process.pid, signal.SIGKILL)
        process.wait()


def run_logged(command, log, timeout):
    """Run ``command`` with its output in ``log``; whether it exited with 0
    within ``timeout`` seconds (otherwise it is killed, and the log says so)."""
    process = start(command, log)
    try:
        return process.wait(timeout=timeout) == 0
    except subprocess.TimeoutExpired:
        log.write(f"\nTIMEOUT: killed after {timeout} s\n")
        return False
    finally:
        stop(process)


def run_captured(command, timeout):
    """Run ``command`` and return its output, or None if it did not end within ``timeout`` seconds."""
    process = start(command)
    try:
        return process.communicate(timeout=timeout)[0]
    except subprocess.TimeoutExpired:
        return None
    finally:
        stop(process)


def check(name, *args):
    # A failure seen once may not come again, so its log must say what differed.
    diff = ["--diff"] if name == "conformance" else []
    return [PYTHON, str(REPO / "tools" / f"{name}.py"), *args, *diff]


def testbed_steps(project):
    """Import the project copy, build its library with the packaged toolchain, import it again, and run its tests both ways."""
    folder = TESTBEDS / project
    def run(log):
        with contextlib.redirect_stdout(log):
            toolchain = package(link_zig=True, targets=["macos-arm64"])
        log.flush()
        library = folder / "bin" / "libgdnc.macos.template_debug.dylib"
        # Imported before the build too: a refreshed copy's class cache
        # lacks the classes added since, which the compiler needs.
        commands = [
            [GODOT, "--headless", "--path", str(folder), "--import"],
            [str(toolchain / "gdnc"), "--headless", "--path", str(folder), "--script", str(toolchain / "gdnc_cli.gd"), "--",
             "build", "--toolchain", str(toolchain), "--target", "macos-arm64", "--config", "template_debug", str(library)],
            [GODOT, "--headless", "--path", str(folder), "--import"],
        ]
        for command, timeout in zip(commands, (IMPORT_TIMEOUT, BUILD_TIMEOUT, IMPORT_TIMEOUT)):
            if not run_logged(command, log, timeout):
                return False
        counts = []
        for extra in ([], ["--", "--gdnc"]):
            output = run_captured([GODOT, "--headless", "--path", str(folder), "-s", "res://tests/run_tests.gd", *extra], TESTS_TIMEOUT)
            if output is None:
                log.write(f"\nTIMEOUT: the tests{' compiled' if extra else ''} were killed after {TESTS_TIMEOUT} s\n")
                return False
            log.write(output)
            log.flush()
            found = re.findall(r"(\d+) passed, (\d+) failed", output)
            if not found or found[-1][1] != "0":
                return False
            counts.append(found[-1][0])
        # Compiled must run every test the interpreter does.
        if counts[0] != counts[1]:
            log.write(f"\n{counts[0]} passed interpreted, {counts[1]} compiled\n")
            return False
        return True
    return run


def together(*named_commands):
    """Run the commands at the same time, each with its own log
    (build/regress/<name>.log); the step passes when all do."""
    def run(log):
        logs = {name: open(LOGS / f"{name}.log", "w") for name, _ in named_commands}
        processes = {name: start(command, logs[name]) for name, command in named_commands}
        deadline = time.monotonic() + STEP_TIMEOUT
        ok = True
        try:
            for name, process in processes.items():
                try:
                    code = process.wait(timeout=max(0.0, deadline - time.monotonic()))
                except subprocess.TimeoutExpired:
                    code = None
                logs[name].close()
                log.write(f"{'PASS' if code == 0 else 'TIMEOUT' if code is None else 'FAIL'} {name} (log: build/regress/{name}.log)\n")
                ok = ok and code == 0
        finally:
            for process in processes.values():
                stop(process)
        return ok
    return run


# (name, level, command or function); in order. A function gets the log file and returns success.
STEPS = [
    ("docs", "quick", check("godot_version", "--docs")),
    ("mirrors", "quick", check("mirror_check")),
    ("hotpaths", "quick", check("hotpath_check")),
    ("matrix_self_test", "quick", check("matrix_check", "--self-test")),
    ("release_publish_self_test", "quick", check("release_publish", "--self-test")),
    ("release_check_self_test", "quick", check("release_check", "--self-test")),
    ("zig_build_self_test", "quick", check("zig_build", "--self-test")),
    ("test_targets_self_test", "quick", check("test_targets", "--self-test")),
    ("spike2", "quick", check("spike2_check")),
    ("spike3", "quick", check("spike3_check", "--skip-build")),
    ("conformance", "quick", check("conformance", "--verify")),
    # What players get. After the debug run, whose results it reads. --verify
    # here too: the fast paths only release builds have are proved nowhere else.
    ("conformance_release", "quick", check("conformance", "--release", "--verify")),
    # The compiler on the same scripts, with macOS trapping any use of freed memory.
    ("memory", "quick", check("memory_check")),
    ("testbed_monsters", "quick", testbed_steps("monsters")),
    ("testbed_battle-board", "quick", testbed_steps("battle-board")),
    ("phase3", "quick", check("phase3_check")),
    # Bodies and RPCs for a while: what is left at exit, and whether anything grows.
    ("soak", "quick", check("soak_check")),
    # The same for long enough to show memory lost in small pieces.
    ("soak_long", "full", check("soak_check", "--seconds", "600")),
    ("spike1", "full", check("spike1_check")),
    ("phase5", "full", check("phase5_check")),
    ("phase6", "full", check("phase6_check")),
    ("phase7", "full", check("phase7_check")),
    ("debug", "full", check("debug_check")),
    ("debugger", "full", check("debugger_check")),
    ("tour", "full", check("tour_check")),
    ("property_sites", "full", check("property_sites_check")),
    ("linux", "full", check("linux_check")),
    ("feature_map", "full", check("feature_map")),
    ("conformance_strip", "full", check("conformance", "--strip-names")),
    # A project that keeps call stacks in release builds.
    ("conformance_stacks", "full", check("conformance", "--release", "--verify", "--call-stacks")),
    # The web's loops, run in batches: here, pausing every few passes.
    ("conformance_batches", "full", check("conformance", "--release", "--verify", "--split-loops")),
    # The same random scripts every time: a new difference shows as a failure here.
    ("fuzz", "full", check("fuzz", "--seed", "1", "--count", "200")),
    ("fuzz_scripts", "full", check("fuzz", "--scripts", "--seed", "1", "--count", "60")),
    # Seed 2 holds the project that found the endless load of 1.0.0-rc6.10.
    ("fuzz_resources", "full", check("fuzz", "--resources", "--seed", "2", "--count", "40")),
    ("fuzz_unloadable", "full", check("fuzz", "--unloadable", "--seed", "1", "--count", "40")),
    ("fuzz_failing", "full", check("fuzz", "--failing", "--seed", "1", "--count", "60")),
    ("fuzz_lifetimes", "full", check("fuzz", "--lifetimes", "--seed", "1", "--count", "60")),
    ("fuzz-x86_32", "full", check("fuzz", "--seed", "1", "--count", "200", "--target", "linux-x86_32")),
    # 32-bit engines: their own layouts (the native paths' probes) and arm32's float maths (the inline set).
    # At the same time: each spends most of its time waiting on emulation.
    ("conformance_32bit", "full", together(("conformance_x86_32", check("conformance", "--target", "linux-x86_32")),
                                           ("conformance_arm32", check("conformance", "--target", "linux-arm32")))),
    ("conformance_64bit", "full", together(("conformance_x86_64", check("conformance", "--target", "linux-x86_64")),
                                           ("conformance_arm64", check("conformance", "--target", "linux-arm64")))),
    ("conformance_32bit_release", "full", together(("conformance_x86_32_release", check("conformance", "--target", "linux-x86_32", "--release")),
                                                   ("conformance_arm32_release", check("conformance", "--target", "linux-arm32", "--release")))),
    ("conformance_64bit_release", "full", together(("conformance_x86_64_release", check("conformance", "--target", "linux-x86_64", "--release")),
                                                   ("conformance_arm64_release", check("conformance", "--target", "linux-arm64", "--release")))),
    # The iOS simulator: an Apple engine build, and a log that prints each engine error's code with its message.
    ("conformance_ios", "full", check("conformance", "--target", "ios-simulator")),
    ("conformance_ios_release", "full", check("conformance", "--target", "ios-simulator", "--release")),
    # In headless Chrome, both web builds. Release only: what players get, and the web's own link into Godot's engine.
    ("conformance_web_release", "full", check("conformance", "--target", "web", "--release")),
    ("conformance_web_threads_release", "full", check("conformance", "--target", "web-threads", "--release")),
    ("corpus", "full", check("corpus_check")),
    ("corpus_release", "full", check("corpus_check", "--release")),
    # Real projects find what GDNC wrongly refuses, so one it stops compiling is a failure.
    ("corpus_builds", "full", check("corpus_check", str(REPO.parent / "gdnc-corpus"), "--build-only", "--leave-out", "godot-demo-projects/*")),
    # Timed too, so alone: every built-in operation, never slower compiled (tests/matrix/known_slower.txt aside).
    ("matrix", "full", check("matrix_check")),
    # Last and alone: it times games, so nothing else may load the machine.
    ("real_projects", "full", check("real_projects_check")),
]


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--level", choices=("quick", "full"), default="quick")
    parser.add_argument("--from", dest="start", choices=[name for name, _, _ in STEPS], help="skip the steps before this one")
    parser.add_argument("--only", help="comma-separated steps to run")
    args = parser.parse_args()
    # Steps named with --only run whatever their level.
    steps = [step for step in STEPS if args.level == "full" or step[1] == "quick" or args.only]
    if args.start:
        steps = steps[[name for name, _, _ in steps].index(args.start):]
    if args.only:
        wanted = args.only.split(",")
        unknown = set(wanted) - {name for name, _, _ in STEPS}
        if unknown:
            parser.error(f"unknown steps: {', '.join(sorted(unknown))}")
        steps = [step for step in steps if step[0] in wanted]

    LOGS.mkdir(parents=True, exist_ok=True)
    summary = LOGS / "summary.txt"
    summary.write_text("")
    failed = []
    for name, _, action in steps:
        started = time.monotonic()
        with open(LOGS / f"{name}.log", "w") as log:
            if callable(action):
                ok = action(log)
            else:
                ok = run_logged(action, log, STEP_TIMEOUT)
        line = f"{'PASS' if ok else 'FAIL'} {name} ({time.monotonic() - started:.0f} s)"
        print(line, flush=True)
        with open(summary, "a") as out:
            out.write(line + "\n")
        if not ok:
            failed.append(name)
    with open(summary, "a") as out:
        out.write("DONE\n")
    if failed:
        print(f"failed: {', '.join(failed)} (logs in {LOGS.relative_to(REPO)})")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
