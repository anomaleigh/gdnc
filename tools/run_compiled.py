#!/usr/bin/env python3
"""Run a project compiled, without exporting it (requirements.md §2.4).

Compiles every script of the project with `gdnc emit-all`, builds the
runtime bridge with the generated code for this machine (zig,
template_debug) into the project's bin/, and launches the project with
`-- --gdnc`, which activates the bridge in a run from source. This is the
development version of the editor's "Run Compiled" button
(bridge/src/gdnc_editor_plugin.h), which does the same with the toolchain
bundle instead of this repository.

The new library is written next to the old one and renamed over it, so an
editor that has the old one loaded keeps its mapping and does not crash.

Usage:
    python3 tools/run_compiled.py <project> [--godot PATH] [--headless] [-- game args]
"""

import argparse
import os
import platform
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from spike1_check import GODOT, CheckFailed  # noqa: E402
from spike2_check import gdnc_command  # noqa: E402
import zig_build  # noqa: E402

REPO = Path(__file__).resolve().parent.parent


def host_target():
    """The zig_build target for this machine."""
    machine = platform.machine().lower()
    arch = "arm64" if machine in ("arm64", "aarch64") else "x86_64"
    system = {"Darwin": "macos", "Linux": "linux", "Windows": "windows"}[platform.system()]
    target = f"{system}-{arch}"
    if target not in zig_build.TARGETS:
        raise CheckFailed(f"no zig build target for this machine ({target})")
    return target


def build(project):
    """Compile ``project`` and put the host's debug library into its bin/."""
    emit_dir = REPO / "build" / "run_compiled" / project.name / "emit"
    shutil.rmtree(emit_dir, ignore_errors=True)
    result = gdnc_command(project, "emit-all", str(emit_dir))
    if result.returncode != 0:
        # The compiler lists every script it cannot compile, one per line.
        raise CheckFailed(f"gdnc could not compile {project.name}:\n" + "\n".join(line for line in (result.stdout + result.stderr).splitlines() if "res://" in line))
    target = host_target()
    library = project / "bin" / zig_build.library_name(target, "template_debug")
    temporary = library.with_name(library.name + ".new")
    zig_build.build(target, "template_debug", emit_dir, temporary)
    os.replace(temporary, library)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("project", help="the Godot project directory")
    parser.add_argument("--godot", default=GODOT, help="the Godot binary to run (default: $GODOT or the macOS editor)")
    parser.add_argument("--headless", action="store_true", help="run without a window (for checks)")
    # Everything after `--` goes to the game, untouched by argparse.
    argv = sys.argv[1:]
    split = argv.index("--") if "--" in argv else len(argv)
    args = parser.parse_args(argv[:split])
    game_args = argv[split + 1:]
    project = Path(args.project).resolve()
    try:
        if not (project / "project.godot").exists():
            raise CheckFailed(f"{project} is not a Godot project")
        print(f"GDNC: compiling {project.name}", flush=True)
        build(project)
    except CheckFailed as failure:
        print(f"GDNC: {failure}", file=sys.stderr)
        return 1
    print(f"GDNC: running {project.name} compiled", flush=True)
    engine_args = ["--headless"] if args.headless else []
    return subprocess.run([args.godot, *engine_args, "--path", str(project), "--", "--gdnc", *game_args]).returncode


if __name__ == "__main__":
    sys.exit(main())
