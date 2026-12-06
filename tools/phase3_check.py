#!/usr/bin/env python3
"""End-to-end check for GDNC: scripts as classes.

Runs tests/projects/phase3, a small multi-script project (class_name
references, statics, signals across scripts, setters and getters, an
autoload, script types, new() with arguments, engine hooks, built-in
scripts in main.tscn and the binary binary_part.scn):

- interpreted, which must print tests/projects/phase3/expected_output.txt
  (so the expected output is the interpreter's);
- compiled with `gdnc emit-all` and run from source with `-- --gdnc`;
- as debug and release exports of a plain preset with the stock template,
  through the GDNC export plugin (bridge/src/gdnc_export_plugin.h), which
  compiles the scripts with a development toolchain bundle
  (tools/package_toolchain.py --link-zig) and leaves every .gd out. The
  project prints its global class list, which the export must keep.

It also checks the fallback report (`gdnc report`, requirements.md §6.6),
which must list the project's untyped variables, and strict mode, in which
they fail the compile.

Every run must print exactly the expected output, with no errors, warnings
or leaks. tools/linux_check.py --project phase3 runs the same project in the
Linux containers.

Usage:
    python3 tools/phase3_check.py
"""

import os
import re
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from spike1_check import EXPORTS, GODOT, CheckFailed, app_binary, build_bridge, expect_in_output, expect_no_sources, expect_output, export, remove_exports, run, import_project  # noqa: E402
from spike2_check import gdnc_command  # noqa: E402
from package_toolchain import package  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
PROJECT = REPO / "tests" / "projects" / "phase3"
EMIT_DIR = REPO / "build" / "emit" / "phase3"
NOISE = ("ERROR", "WARNING", "leaked", "Leaked")


def emit_all(project, out_dir):
    """Compile every script of ``project`` to C++ in ``out_dir`` with `gdnc emit-all`."""
    result = gdnc_command(project, "emit-all", str(out_dir))
    if result.returncode != 0:
        raise CheckFailed(f"gdnc emit-all failed for {project.name}\n{result.stdout}\n{result.stderr}")


def expect_clean(label, result):
    """Fail if ``result`` reported errors, warnings or leaks."""
    if any(marker in result.stderr for marker in NOISE):
        raise CheckFailed(f"{label}: errors, warnings or leaks reported\n{result.stderr}")


def check_interpreted():
    """The interpreter prints the expected output: it is the reference."""
    import_project(PROJECT)
    result = run([GODOT, "--headless", "--path", str(PROJECT)])
    expect_output("interpreted", result, project=PROJECT)
    print("PASS interpreted")


def check_run_compiled():
    """`emit-all` + the bridge, run from source with `-- --gdnc`."""
    emit_all(PROJECT, EMIT_DIR)
    build_bridge(EMIT_DIR, project=PROJECT)
    result = run([GODOT, "--headless", "--path", str(PROJECT), "--", "--gdnc"])
    expect_output("run-compiled", result, project=PROJECT)
    expect_clean("run-compiled", result)
    # The built-in scripts of main.tscn and binary_part.scn ran compiled: the scenes loaded from the
    # pack emit-all wrote, without their sources (bridge/src/gdnc_loader.h).
    pack = (PROJECT / ".godot" / "gdnc" / "builtin_scripts.pck").read_bytes()
    if b"script/compiled" not in pack or b"script/source" in pack:
        raise CheckFailed("run-compiled: the scenes with built-in scripts did not load with them compiled")
    verbose = run([GODOT, "--headless", "--verbose", "--path", str(PROJECT), "--", "--gdnc"])
    expect_in_output("run-compiled", verbose, "GDNC: bridge active")
    print("PASS run-compiled")


def check_report():
    """`gdnc report` lists the untyped code; `emit-all --strict` refuses it."""
    report = gdnc_command(PROJECT, "report")
    expected = ("res://main.gd:30: _ready(): untyped variable 'maybe'", "res://actor.gd: 0 places with untyped code", "total: ")
    if report.returncode != 0 or any(text not in report.stdout for text in expected):
        raise CheckFailed(f"report: unexpected output (exit code {report.returncode})\n{report.stdout}\n{report.stderr}")
    strict = gdnc_command(PROJECT, "emit-all", "--strict", str(EMIT_DIR.parent / "phase3-strict"))
    if strict.returncode != 1 or "untyped variable 'maybe'" not in strict.stderr + strict.stdout or "[strict]" not in strict.stderr + strict.stdout:
        raise CheckFailed(f"report: strict mode did not refuse untyped code (exit code {strict.returncode})\n{strict.stdout}\n{strict.stderr}")
    print("PASS report")


def check_plugin_export(release):
    """Godot's own export of the plain preset compiles the project and prints the expected output."""
    label = "plugin-export-release" if release else "plugin-export-debug"
    app = EXPORTS / ("Phase3Release.app" if release else "Phase3Debug.app")
    # Godot reuses a scene it customized before (until the scene changes), so the plugins would not see it.
    shutil.rmtree(PROJECT / ".godot" / "exported", ignore_errors=True)
    exported = export("macOS-gdnc", app, project=PROJECT, release=release)
    # Saving main.tscn with its stand-in built-in script asks the script for its exports.
    errors = [line for line in (exported.stdout + exported.stderr).splitlines() if line.startswith("ERROR:")]
    if errors:
        raise CheckFailed(f"{label}: the export printed errors\n" + "\n".join(errors))
    # addons/export_witness, the project's own export plugin, was handed main.tscn with its built-in
    # script and the scene's value (the original or GDNC's stand-in, as it ran before or after GDNC's).
    if not re.search(r"export witness: res://main\.tscn BuiltIn has a (GDScript|GDNCScript), greeting hi\n", exported.stdout):
        raise CheckFailed(f"{label}: the project's export plugin was not handed main.tscn with its built-in script\n{exported.stdout[-3000:]}")
    pck = next(app.glob("Contents/Resources/*.pck"))
    expect_no_sources(pck)
    # main.tscn's built-in scripts were replaced while Godot's export customized the scene, so it
    # was saved as any scene is (converted to binary), where other export plugins see it too.
    listing = run([sys.executable, str(Path(__file__).resolve().parent / "pck_ls.py"), str(pck)]).stdout.splitlines()
    if "res://main.tscn.remap" not in listing and "main.tscn.remap" not in listing:
        raise CheckFailed(f"{label}: main.tscn was not converted as Godot's export converts scenes\n" + "\n".join(listing))
    result = run([str(app_binary(app)), "--headless"])
    expect_output(label, result, project=PROJECT)
    expect_clean(label, result)
    print(f"PASS {label}")


def check_library_folder_kept():
    """An export whose .gdextension names a folder as the library fails, leaving the folder and what is in it."""
    extension = PROJECT / "bin" / "gdnc.gdextension"
    original = extension.read_text()
    folder = PROJECT / "bin" / "not_a_library"
    keep = folder / "keep.txt"
    folder.mkdir(exist_ok=True)
    keep.write_text("the project's own file")
    (folder / ".gdignore").touch()
    app = EXPORTS / "Phase3Folder.app"
    try:
        # Exports only (the "template" feature): the editor still loads its own library.
        extension.write_text(original.replace("[libraries]\n", '[libraries]\n\nmacos.template.debug = "res://bin/not_a_library"\n', 1))
        try:
            exported = export("macOS-gdnc", app, project=PROJECT)
        except CheckFailed as failure:
            exported = failure
        if not keep.exists():
            raise CheckFailed("library-folder: the export deleted the folder its .gdextension named as the library")
        if not isinstance(exported, CheckFailed) or "is a folder: the project's .gdextension must name a library file" not in str(exported):
            raise CheckFailed(f"library-folder: the export did not fail with the folder error\n{exported}")
        # The same through the command line: an iOS build replaces its .xcframework folder whole, but never another folder.
        cli = gdnc_command(PROJECT, "build", "--target", "ios", "--config", "template_debug", str(folder))
        if not keep.exists():
            raise CheckFailed("library-folder: `gdnc build` deleted the folder named as its output")
        if cli.returncode != 1 or "is a folder: name a library file" not in cli.stderr + cli.stdout:
            raise CheckFailed(f"library-folder: `gdnc build` did not refuse a folder as its output (exit code {cli.returncode})\n{cli.stdout}\n{cli.stderr}")
    finally:
        extension.write_text(original)
        shutil.rmtree(folder, ignore_errors=True)
    print("PASS library-folder")


def main():
    try:
        check_interpreted()
        check_run_compiled()
        check_report()
        # The editor exporting loads the bridge check_run_compiled built,
        # which carries the export plugin.
        os.environ["GDNC_TOOLCHAIN"] = str(package(link_zig=True, targets=["macos-arm64"]))
        check_plugin_export(release=False)
        check_plugin_export(release=True)
        check_library_folder_kept()
    except CheckFailed as failure:
        print(f"FAIL {failure}")
        return 1
    finally:
        remove_exports()
    return 0


if __name__ == "__main__":
    sys.exit(main())
