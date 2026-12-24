#!/usr/bin/env python3
"""Run the conformance tests of a Windows bundle, on Windows.

tools/conformance.py [--release] --target windows-<arch> writes the bundle
(build/windows/, tools/test_targets.py) with this file as run_tests.py. On
the Windows PC, with Python 3 and nothing else:

    python run_tests.py

runs every test of each folder in the bundle (an architecture, with
-release for release exports, and -release-names for those that keep every
name), interpreted and compiled, and writes results-<folder>.json beside
this file. Bring those files back to build/windows/ on the machine that made
the bundle, and run the same conformance.py command again to compare them.
"""

import json
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
TIMEOUT = 60
WORKERS = 8


def run(folder, test, verbose=False):
    """One run of ``test`` in the export in ``folder``: its exit code and output (code None on timeout)."""
    command = [str(folder / "game.exe"), "--headless", *(["--verbose"] if verbose else []), "--", test]
    try:
        result = subprocess.run(command, capture_output=True, timeout=TIMEOUT, cwd=folder)
    except subprocess.TimeoutExpired:
        return {"code": None}

    def text(data):
        return data.decode("utf-8", "replace").replace("\r\n", "\n")
    return {"code": result.returncode, "stdout": text(result.stdout), "stderr": text(result.stderr)}


def run_architecture(arch):
    bundle = json.loads((HERE / arch / "tests.json").read_text())
    tests = bundle["tests"]
    results = {test: {} for test in tests}
    done = 0

    def one(test):
        results[test]["interpreted"] = run(HERE / arch / "interpreted", test)
        results[test]["compiled"] = run(HERE / arch / "compiled", test)
        return test

    if tests:
        # The check that compiled runs really are compiled (conformance.py's probe).
        results[tests[0]]["probe"] = run(HERE / arch / "compiled", tests[0], verbose=True)
    with ThreadPoolExecutor(max_workers=WORKERS) as pool:
        for _ in pool.map(one, tests):
            done += 1
            if done % 100 == 0 or done == len(tests):
                print(f"{arch}: {done} of {len(tests)} tests", flush=True)
    out = HERE / f"results-{arch}.json"
    out.write_text(json.dumps({"commit": bundle["commit"], "timeout": TIMEOUT, "results": results}))
    timed_out = sum(1 for runs in results.values() for result in runs.values() if result["code"] is None)
    print(f"{arch}: wrote {out.name}" + (f" ({timed_out} runs timed out)" if timed_out else ""), flush=True)


def main():
    architectures = sorted(path.name for path in HERE.iterdir() if (path / "tests.json").exists())
    if not architectures:
        print("no tests here: run this from the unzipped bundle")
        return 1
    for arch in architectures:
        run_architecture(arch)
    print("done: bring back " + " and ".join(f"results-{arch}.json" for arch in architectures))
    return 0


if __name__ == "__main__":
    sys.exit(main())
