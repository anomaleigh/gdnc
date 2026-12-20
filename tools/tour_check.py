#!/usr/bin/env python3
"""The feature tour: a game-shaped project, interpreted and compiled alike.

tests/projects/tour uses the engine the way games do (scenes and inherited
scenes, values set in the inspector, signals connected in the editor,
animation and tween tracks driving a setter, script and scene autoloads,
resources saved and loaded, threads, RPCs, groups, an addon with an editor
plugin, awaits, file I/O). The conformance suite (tools/conformance.py)
covers GDScript feature by feature; this covers what only a whole project
exercises. It runs:

- interpreted, which must print tests/projects/tour/expected_output.txt (so
  the expected output is the interpreter's);
- compiled (`gdnc emit-all` and the bridge), run from source with `-- --gdnc`;
- as debug and release exports through the GDNC export plugin. The release
  export strips names, which the tour's scenes reach only by name
  (connections, animation method tracks, tweened properties, groups, RPCs),
  so `gdnc report --names` must show names stripped for the run to count.

Every run must print exactly the expected output, with no errors, warnings
or leaks.

Usage:
    python3 tools/tour_check.py
"""

import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from package_toolchain import package  # noqa: E402
from phase3_check import emit_all, expect_clean  # noqa: E402
from spike1_check import EXPORTS, GODOT, CheckFailed, app_binary, build_bridge, expect_no_sources, expect_output, export, remove_exports, run, import_project  # noqa: E402
from spike2_check import gdnc_command  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
PROJECT = REPO / "tests" / "projects" / "tour"
EMIT_DIR = REPO / "build" / "emit" / "tour"


def check_interpreted():
    """The interpreter prints the expected output: it is the reference."""
    import_project(PROJECT)
    result = run([GODOT, "--headless", "--path", str(PROJECT)])
    expect_output("interpreted", result, project=PROJECT)
    expect_clean("interpreted", result)
    print("PASS interpreted")


def check_run_compiled():
    """`emit-all` + the bridge, run from source with `-- --gdnc`."""
    result = run([GODOT, "--headless", "--path", str(PROJECT), "--", "--gdnc"])
    expect_output("run-compiled", result, project=PROJECT)
    expect_clean("run-compiled", result)
    print("PASS run-compiled")


def check_names_stripped():
    """A release build strips names here, so the exports test stripping across scenes."""
    report = gdnc_command(PROJECT, "report", "--names").stdout
    if "every name is kept" in report or "stripped names:\n  " not in report:
        raise CheckFailed(f"names: a release build would strip nothing\n{report[-3000:]}")
    print("PASS names")


def check_plugin_export(release):
    """Godot's own export of the plain preset compiles the project and prints the expected output."""
    label = "export-release" if release else "export-debug"
    app = EXPORTS / ("TourRelease.app" if release else "TourDebug.app")
    export("macOS-gdnc", app, project=PROJECT, release=release)
    expect_no_sources(next(app.glob("Contents/Resources/*.pck")))
    result = run([str(app_binary(app)), "--headless"])
    expect_output(label, result, project=PROJECT)
    expect_clean(label, result)
    print(f"PASS {label}")


def main():
    try:
        # Imported first: emit-all needs its class names (a fresh checkout
        # has no .godot). Then the bridge: the project loads it, inert, when
        # interpreted.
        import_project(PROJECT)
        emit_all(PROJECT, EMIT_DIR)
        build_bridge(EMIT_DIR, project=PROJECT)
        check_interpreted()
        check_run_compiled()
        check_names_stripped()
        # The editor exporting loads the bridge built above, which carries
        # the export plugin.
        os.environ["GDNC_TOOLCHAIN"] = str(package(link_zig=True, targets=["macos-arm64"]))
        check_plugin_export(release=False)
        check_plugin_export(release=True)
    except CheckFailed as failure:
        print(f"FAIL {failure}")
        return 1
    finally:
        remove_exports()
    return 0


if __name__ == "__main__":
    sys.exit(main())
