#!/usr/bin/env python3
"""Build Godot's iOS engine libraries (debug and release) for the arm64 simulator, for testing.

Godot's official iOS template holds an x86-64-only simulator library, which
an Apple silicon Mac's simulator cannot run (only through Rosetta 2). The
iOS checks (tools/phase7_check.py, tools/conformance.py --target
ios-simulator) put these libraries in its place (test_targets.simulator_template());
games and device builds use the official template unchanged.

Builds from a clean copy of the pinned Godot source (thirdparty/godot, as
`git archive`), so the submodule is untouched, with the build options of
the official template except the simulator and its renderer (OpenGL; the
simulator supports neither Metal nor Vulkan in Godot) and without
AccessKit, which needs a separate download. Takes a few minutes; the
build folder is deleted afterwards.

Usage:
    python3 tools/build_ios_simulator_template.py [debug|release]
"""

import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_targets import SIMULATOR_ENGINES  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
SOURCE = REPO / "build" / "godot-ios-src"
LOG = REPO / "build" / "ios-template-build.log"


def main():
    engines = [engine for engine in SIMULATOR_ENGINES.values() if sys.argv[1:] in ([], [engine.name.split(".")[2].removeprefix("template_")])]
    if not engines:
        sys.exit(__doc__)
    shutil.rmtree(SOURCE, ignore_errors=True)
    SOURCE.mkdir(parents=True)
    archive = subprocess.Popen(["git", "-C", str(REPO / "thirdparty" / "godot"), "archive", "HEAD"], stdout=subprocess.PIPE)
    subprocess.run(["tar", "-x", "-C", str(SOURCE)], stdin=archive.stdout, check=True)
    if archive.wait() != 0:
        sys.exit("build_ios_simulator_template: git archive failed")
    try:
        for engine in engines:
            # libgodot.ios.<target>.arm64.simulator.a, as SCons names it.
            with open(LOG, "w") as log:
                built = subprocess.run(["scons", "platform=ios", f"target={engine.name.split('.')[2]}", "simulator=yes", "arch=arm64", "accesskit=no",
                                        f"-j{os.cpu_count()}"], cwd=SOURCE, stdout=log, stderr=subprocess.STDOUT)
            if built.returncode != 0 or not (SOURCE / "bin" / engine.name).exists():
                sys.exit(f"build_ios_simulator_template: the build failed; see {LOG}")
            engine.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(SOURCE / "bin" / engine.name, engine)
            print(f"wrote {engine}")
    finally:
        shutil.rmtree(SOURCE, ignore_errors=True)


if __name__ == "__main__":
    main()
