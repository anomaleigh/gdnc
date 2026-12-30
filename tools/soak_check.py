#!/usr/bin/env python3
"""Compare what a game holding physics and networking busy leaves behind,
interpreted and compiled.

tests/projects/soak makes and frees rigid bodies every physics frame (signals,
lambdas, coroutines, queries, tweens and static variables on each) while four
peers exchange RPCs over ENet on this computer. Its interpreted and compiled
release exports (``--debug``: debug exports) run at the same time, without a
window. The check fails unless:

- both ran everything: bodies, collisions, RPCs and awaited answers;
- Godot reports the same objects and resources left at exit;
- compiled, the objects and the memory in use grow no more during the run
  than they do interpreted (GROWTH_SLACK, MEMORY_SLACK_MB).

Output is not compared: the network's timing changes it. The default 15
seconds shows objects left behind; memory lost in small pieces needs a long
run (``--seconds 600``), as before a release.

Usage:
    python3 tools/soak_check.py [--seconds N] [--debug]
    python3 tools/soak_check.py --self-test
"""

import argparse
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from bench import export_apps  # noqa: E402
from spike1_check import EXPORTS, CheckFailed, app_binary  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
PROJECT = REPO / "tests" / "projects" / "soak"
WORK = REPO / "build" / "soak"
# How much more a compiled run may grow: the objects as a share of those in
# use, as the count moves with the collisions of the moment.
GROWTH_SLACK = 0.10
MEMORY_SLACK_MB = 12
# A run using more than this is killed, before it slows the computer down.
MEMORY_LIMIT_MB = 2000


def free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        probe.bind(("127.0.0.1", 0))
        return probe.getsockname()[1]


def growth(samples):
    """How much ``samples`` grew: the middle value of the last third less that
    of the second (the first third, the game filling up, is left out)."""
    third = len(samples) // 3
    if third < 1:
        raise CheckFailed(f"only {len(samples)} samples: the run was too short")
    middle, last = sorted(samples[third:2 * third]), sorted(samples[-third:])
    return last[third // 2] - middle[third // 2]


def left_at_exit(output):
    return sorted(line.strip() for line in output.splitlines() if "leaked at exit" in line or "in use at exit" in line)


def objects(output):
    return [int(count) for count in re.findall(r"^OBJECTS (\d+)$", output, re.M)]


def ran_everything(output):
    done = re.search(r"^DONE bodies (\d+) hits (\d+) states (\d+) answers (\d+)$", output, re.M)
    return done is not None and all(int(count) > 0 for count in done.groups())


def problems(runs):
    """What is wrong with ``runs``, {name: (exit code, output, memory samples in MB)}."""
    found = []
    for name, (code, output, _) in runs.items():
        if code != 0 or not ran_everything(output) or "SCRIPT ERROR" in output:
            found.append(f"{name} did not run in full (exit code {code}):\n{output[-2000:]}")
    if found:
        return found
    (_, expected, expected_memory), (_, compiled, memory) = runs["Interpreted"], runs["Compiled"]
    if left_at_exit(compiled) != left_at_exit(expected):
        found.append(f"left at exit: interpreted {left_at_exit(expected)}, compiled {left_at_exit(compiled)}")
    grown, allowed = growth(objects(compiled)), max(0, growth(objects(expected))) + GROWTH_SLACK * max(objects(expected))
    if grown > allowed:
        found.append(f"compiled, the objects in use grew by {grown} (allowed: {allowed:.0f}): {objects(compiled)}")
    grown, allowed = growth(memory), max(0, growth(expected_memory)) + MEMORY_SLACK_MB
    if grown > allowed:
        found.append(f"compiled, the memory in use grew by {grown} MB (allowed: {allowed:.0f}): {memory}")
    return found


def run_together(apps, seconds):
    """Run every app of ``apps`` at the same time; return problems()'s ``runs``."""
    with tempfile.TemporaryDirectory() as folder:
        started = {}
        try:
            for name, app in apps.items():
                log = open(Path(folder) / name, "w+")
                command = [str(app_binary(app)), "--headless", "--", f"port={free_port()}", f"seconds={seconds}"]
                started[name] = (subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT), log, [])
            deadline = time.monotonic() + seconds + 60
            while any(process.poll() is None for process, _, _ in started.values()):
                time.sleep(1)
                for name, (process, _, memory) in started.items():
                    used = subprocess.run(["ps", "-o", "rss=", "-p", str(process.pid)], capture_output=True, text=True).stdout.strip()
                    if process.poll() is None and used:
                        memory.append(int(used) // 1024)
                        if memory[-1] > MEMORY_LIMIT_MB:
                            raise CheckFailed(f"{name} used {memory[-1]} MB: {memory}")
                if time.monotonic() > deadline:
                    raise CheckFailed("a run did not end in time")
            runs = {}
            for name, (process, log, memory) in started.items():
                log.seek(0)
                runs[name] = (process.returncode, log.read(), memory)
            return runs
        finally:
            for process, log, _ in started.values():
                if process.poll() is None:
                    process.kill()
                    process.wait()
                log.close()


def self_test():
    def run(counts, memory=(100,) * 9, end="", done="DONE bodies 9 hits 9 states 9 answers 9\n"):
        return 0, "".join(f"OBJECTS {count}\n" for count in counts) + done + end, list(memory)
    level = run([10, 900, 1000, 1000, 1010, 990, 1000, 1005, 1000])
    leak = "WARNING: 3 ObjectDB instances were leaked at exit (run with `--verbose` for details).\n"
    assert problems({"Interpreted": level, "Compiled": level}) == []
    # The same growth or leak on both sides is the game's own.
    growing = run(range(1000, 10000, 1000), range(100, 1000, 100), leak)
    assert problems({"Interpreted": growing, "Compiled": growing}) == []
    for bad, reason in ((run([1000] * 9, end=leak), "left at exit"), (run(range(1000, 10000, 1000)), "objects"),
                        (run([1000] * 9, range(100, 1000, 100)), "memory"), (run([1000] * 9, done=""), "in full"),
                        (run([1000] * 9, done="DONE bodies 9 hits 9 states 0 answers 9\n"), "in full")):
        found = problems({"Interpreted": level, "Compiled": bad})
        assert len(found) == 1 and reason in found[0], (reason, found)
    print("PASS self-test")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--seconds", type=int, default=15, help="how long the games run")
    parser.add_argument("--debug", action="store_true", help="debug exports instead of release ones")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    self_test()
    if args.self_test:
        return 0
    try:
        found = problems(run_together(export_apps(PROJECT, WORK, "soak", debug=args.debug), args.seconds))
    except CheckFailed as failure:
        found = [str(failure)]
    finally:
        shutil.rmtree(WORK, ignore_errors=True)
        shutil.rmtree(EXPORTS / "soak", ignore_errors=True)
    for problem in found:
        print(f"FAIL {problem}")
    if not found:
        print(f"PASS soak ({'debug' if args.debug else 'release'}, {args.seconds} s)")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
