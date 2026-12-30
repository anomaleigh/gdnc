#!/usr/bin/env python3
"""The compiler itself never touches memory it has freed.

Freed memory usually still holds what it held, so a compiler that uses it
passes every other check and crashes on somebody's machine
(https://github.com/anomaleigh/gdnc/issues/21). Here it runs with the
system's checks on: on macOS Guard Malloc, under which touching freed memory
crashes at once; on Linux (tools/spike2_check.py in the release workflow)
glibc filling freed memory with junk.

Compiles the conformance scripts, those tests/conformance/baseline.txt says
compile, in parts at the same time: as they are, and with names stripped and
loops in batches. Uses the project tools/conformance.py left, or makes it.

Usage:
    python3 tools/memory_check.py
"""

import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from spike1_check import CLI, GDNC, CheckFailed  # noqa: E402

CHECKS = {
    "darwin": {"DYLD_INSERT_LIBRARIES": "/usr/lib/libgmalloc.dylib"},
    "linux": {"GLIBC_TUNABLES": "glibc.malloc.perturb=165"},
}
PARTS = 6
FLAGS = ([], ["--strip-names", "--strip-names-aggressively", "--split-loops"])
TIMEOUT_SECONDS = 900  # Each part takes under a minute on an idle machine.


def compile_checked(project, *args):
    """Run a gdnc CLI command on ``project`` with the system's memory checks on; raise CheckFailed unless it succeeds."""
    command = [str(GDNC), "--headless", "--path", str(project), "--script", str(CLI), "--", *args]
    result = subprocess.run(command, capture_output=True, text=True, timeout=TIMEOUT_SECONDS, env={**os.environ, **CHECKS[sys.platform]})
    if sys.platform == "darwin" and "GuardMalloc" not in result.stderr:
        raise CheckFailed("Guard Malloc did not load, so nothing was checked")
    if result.returncode != 0:
        raise CheckFailed(f"{project}: exit code {result.returncode} with memory checks on\n{(result.stdout + result.stderr)[-3000:]}")


def main():
    import conformance
    if not (conformance.PROJECT / ".godot").exists():
        conformance.make_project()
    known = conformance.parse_results((conformance.HERE / "baseline.txt").read_text())
    tests = [test for test in conformance.find_tests(conformance.PROJECT) if known.get(test, "UNSUPPORTED") != "UNSUPPORTED"]
    if len(tests) < 500:
        raise CheckFailed(f"only {len(tests)} tests in {conformance.PROJECT}: another tool's project; run tools/conformance.py")

    def part(job):
        number, flags = job
        mine = tests[number::PARTS]
        paths = {conformance.RUNNER, conformance.AUTOLOAD, *mine, *(helper for test in mine for helper in conformance.needed_helpers(test))}
        with tempfile.TemporaryDirectory(prefix="gdnc-memory-") as out:
            compile_checked(conformance.PROJECT, "emit", *flags, out, *sorted(paths))

    with ThreadPoolExecutor(PARTS) as pool:
        for flags in FLAGS:
            list(pool.map(part, [(number, flags) for number in range(PARTS)]))
            print(f"PASS {len(tests)} scripts compiled {' '.join(flags)}".rstrip(), flush=True)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except CheckFailed as failure:
        print(f"FAIL {failure}")
        sys.exit(1)
