#!/usr/bin/env python3
"""Build Godot's iOS debug engine library for the arm64 simulator, for testing.

Godot's official iOS template holds an x86-64-only simulator library, which
an Apple silicon Mac's simulator cannot run (only through Rosetta 2). The
iOS checks (tools/phase7_check.py, tools/conformance.py --target
ios-simulator) put this library in its place (test_targets.simulator_template());
games and device builds use the official template unchanged.

Builds from a clean copy of the pinned Godot source (thirdparty/godot, as
`git archive`), so the submodule is untouched, with the build options of
the official template except the simulator and its renderer (OpenGL; the
simulator supports neither Metal nor Vulkan in Godot) and without
AccessKit, which needs a separate download. Takes a few minutes; the
build folder is deleted afterwards.

Usage:
    python3 tools/build_ios_simulator_template.py
"""

import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_targets import SIMULATOR_ENGINE  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
SOURCE = REPO / "build" / "godot-ios-src"
LOG = REPO / "build" / "ios-template-build.log"
OUTPUT = "bin/libgodot.ios.template_debug.arm64.simulator.a"


def main():
    shutil.rmtree(SOURCE, ignore_errors=True)
    SOURCE.mkdir(parents=True)
    archive = subprocess.Popen(["git", "-C", str(REPO / "thirdparty" / "godot"), "archive", "HEAD"], stdout=subprocess.PIPE)
    subprocess.run(["tar", "-x", "-C", str(SOURCE)], stdin=archive.stdout, check=True)
    if archive.wait() != 0:
        sys.exit("build_ios_simulator_template: git archive failed")
    try:
        with open(LOG, "w") as log:
            built = subprocess.run(["scons", "platform=ios", "target=template_debug", "simulator=yes", "arch=arm64", "accesskit=no",
                                    f"-j{os.cpu_count()}"], cwd=SOURCE, stdout=log, stderr=subprocess.STDOUT)
        if built.returncode != 0 or not (SOURCE / OUTPUT).exists():
            sys.exit(f"build_ios_simulator_template: the build failed; see {LOG}")
        SIMULATOR_ENGINE.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(SOURCE / OUTPUT, SIMULATOR_ENGINE)
        print(f"wrote {SIMULATOR_ENGINE}")
    finally:
        shutil.rmtree(SOURCE, ignore_errors=True)


if __name__ == "__main__":
    main()
