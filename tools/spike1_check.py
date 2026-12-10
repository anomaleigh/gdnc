#!/usr/bin/env python3
"""End-to-end check for GDNC Spike 1.

Runs the Spike 1 test project through the stock Godot interpreter and compares
its output with ``expected_output.txt``. Then compiles the project's scripts
to C++ with `gdnc emit` (build/bin/gdnc, built by tools/build_gdnc.py),
builds the runtime bridge with them, and checks that the compiled export
produces identical output.

Usage:
    python3 tools/spike1_check.py [--interpreted-only]

Set the ``GODOT`` environment variable to use a Godot binary other than the
default macOS install.
"""

import argparse
import difflib
import os
import shutil
import re
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
PROJECT = REPO / "tests" / "projects" / "spike1"
BRIDGE = REPO / "bridge"
GDNC = REPO / "build" / "bin" / "gdnc"
CLI = REPO / "compiler" / "tools" / "gdnc_cli.gd"
EMIT_DIR = REPO / "build" / "emit" / "spike1"
# The scripts compiled into the export; uncompiled.gd must never be.
COMPILED_SCRIPTS = ["res://counter.gd", "res://main.gd"]
GODOT = os.environ.get("GODOT", "/Applications/Godot.app/Contents/MacOS/Godot")

# Bridge builds keep their objects in a shared cache, keyed by content (godot-cpp's
# SConstruct reads SCONS_CACHE): `gdnc emit` rewrites the generated C++ folder each
# run, so without it every harness run recompiles every script.
SCONS_CACHE = REPO / "build" / "scons-cache"
SCONS_CACHE_LIMIT = 5 * 1024**3


def prune_scons_cache(cache=SCONS_CACHE, limit=SCONS_CACHE_LIMIT):
    """Deletes the least recently used objects until the cache is under the limit.
    SCons never prunes it, but it sets a file's date each time it takes it from the
    cache. Only the subfolders hold objects: the top-level config file stays."""
    files = []
    for folder in cache.iterdir() if cache.is_dir() else []:
        for path in folder.iterdir() if folder.is_dir() else []:
            st = path.stat()
            files.append((st.st_mtime, st.st_size, path))
    kept = 0
    for _, size, path in sorted(files, reverse=True):
        kept += size
        if kept > limit:
            path.unlink(missing_ok=True)


if "SCONS_CACHE" not in os.environ:
    os.environ["SCONS_CACHE"] = str(SCONS_CACHE)
    prune_scons_cache()

# Exported macOS apps go to the system temporary folder, not the repository.
# macOS asks for permission whenever an app touches a protected
# folder such as ~/Desktop or ~/Documents, where a checkout often lives, and
# asks again for every build, because each one has a new ad hoc signature.
# A dialog nobody answers also stalls the check (lldb waited on one).
EXPORTS = Path(tempfile.gettempdir()) / "gdnc-exports"

EXPORT_PRESET = "macOS-gdnc"
APP = EXPORTS / "Spike1.app"
# Same build, but its main scene is uncompiled.tscn (see export_presets.cfg).
UNCOMPILED_PRESET = "macOS-gdnc-uncompiled"
UNCOMPILED_APP = EXPORTS / "Uncompiled.app"

# Upper bound for a single Godot run, so a hung game fails the check instead of
# blocking it forever.
RUN_TIMEOUT_SECONDS = 120


class CheckFailed(Exception):
    """A harness check did not produce the expected result."""


def run(cmd, timeout=RUN_TIMEOUT_SECONDS):
    """Run ``cmd`` and return the CompletedProcess, with stdout and stderr captured as text.

    A command that runs an exported app starts in EXPORTS, so the game does
    not look in a protected folder for files next to its working directory.
    """
    cwd = EXPORTS if any(str(arg).startswith(str(EXPORTS)) for arg in cmd) else None
    return subprocess.run(cmd, capture_output=True, text=True, timeout=timeout, cwd=cwd)


def import_project(project, godot=None, timeout=300):
    """Import ``project`` with Godot (the editor's first open); fail if the
    editor crashes or exits with an error, which a harness would otherwise
    not notice until something later goes wrong."""
    result = run([godot or GODOT, "--headless", "--path", str(project), "--import"], timeout=timeout)
    if result.returncode != 0 or "handle_crash" in result.stdout + result.stderr:
        raise CheckFailed(f"importing {project} failed (exit code {result.returncode})\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}")
    return result


# Godot's startup banners: its version, and the renderer when one starts
# ("OpenGL API ... - Compatibility - Using Device: ...", "Vulkan 1.3 ...";
# not under --headless).
BANNER = re.compile(r"Godot Engine v|(OpenGL|Vulkan|Metal|Direct3D 12|D3D12) .* - Using Device")


def game_lines(stdout):
    """Return the lines the game printed, without Godot's startup banners.

    Empty lines are dropped as well: Godot prints one after the banner, and the
    test project never prints an empty line itself.
    """
    return [line for line in stdout.splitlines() if line and not BANNER.match(line)]


def expect_output(label, result, project=PROJECT):
    """Fail unless ``result`` exited cleanly and printed exactly ``project``'s expected output."""
    expected = (project / "expected_output.txt").read_text().splitlines()
    actual = game_lines(result.stdout)
    if result.returncode != 0:
        raise CheckFailed(f"{label}: exit code {result.returncode}\n{result.stderr}")
    if actual != expected:
        diff = "\n".join(difflib.unified_diff(expected, actual, "expected", "actual", lineterm=""))
        raise CheckFailed(f"{label}: output differs\n{diff}\n--- stderr ---\n{result.stderr}")


def generate(project, paths, out_dir):
    """Compile ``paths`` of ``project`` to C++ in ``out_dir`` with `gdnc emit`."""
    if not GDNC.exists():
        raise CheckFailed(f"{GDNC} not found; run tools/build_gdnc.py")
    result = run([str(GDNC), "--headless", "--path", str(project), "--script", str(CLI), "--", "emit", str(out_dir), *paths])
    if result.returncode != 0:
        raise CheckFailed(f"gdnc emit failed for {project.name}\n{result.stdout}\n{result.stderr}")


def build_bridge(compiled, project=PROJECT):
    """Build the runtime bridge with the generated code in ``compiled`` and copy it into ``project``/bin."""
    result = run(["scons", "-C", str(BRIDGE), "target=template_debug", f"compiled={compiled}", f"-j{os.cpu_count()}"], timeout=1800)
    if result.returncode != 0:
        raise CheckFailed(f"bridge build failed\n{result.stdout[-4000:]}\n{result.stderr[-4000:]}")
    for library in (BRIDGE / "bin").glob("libgdnc.*.dylib"):
        shutil.copy2(library, project / "bin" / library.name)


def expect_in_output(label, result, text):
    """Fail unless ``text`` appears in the stdout or stderr of ``result``."""
    if text not in result.stdout and text not in result.stderr:
        raise CheckFailed(f"{label}: expected {text!r} in output\n{result.stdout}\n{result.stderr}")


def check_interpreted():
    """The reference behaviour: the project run by the stock GDScript interpreter.

    The bridge is present in the project but must stay inert here, so this run
    also proves it does not change interpreted behaviour.
    """
    # Importing generates .godot/ (not committed), including the list of
    # extensions to load.
    import_project(PROJECT)
    result = run([GODOT, "--headless", "--path", str(PROJECT)])
    expect_output("interpreted", result)
    # The inert bridge must not add anything to the run, errors or warnings included.
    if result.stderr.strip():
        raise CheckFailed(f"interpreted: unexpected stderr output\n{result.stderr}")
    verbose = run([GODOT, "--headless", "--verbose", "--path", str(PROJECT)])
    expect_in_output("interpreted", verbose, "GDNC: bridge inactive")
    print("PASS interpreted")


def check_run_compiled():
    """`-- --gdnc` runs the project compiled, without exporting it.

    This is how the conformance tests (tools/conformance.py) and the
    "Run compiled" editor action run compiled code in a stock Godot.
    """
    result = run([GODOT, "--headless", "--path", str(PROJECT), "--", "--gdnc"])
    expect_output("run-compiled", result)
    if any(marker in result.stderr for marker in ("ERROR", "WARNING", "leaked", "Leaked")):
        raise CheckFailed(f"run-compiled: errors, warnings or leaks reported\n{result.stderr}")
    verbose = run([GODOT, "--headless", "--verbose", "--path", str(PROJECT), "--", "--gdnc"])
    expect_in_output("run-compiled", verbose, "GDNC: bridge active")
    # The editor (here its headless import) must stay interpreted even when given the switch.
    editor = run([GODOT, "--headless", "--verbose", "--path", str(PROJECT), "--import", "--", "--gdnc"])
    expect_in_output("run-compiled", editor, "GDNC: bridge inactive")
    print("PASS run-compiled")


# The apps export() made in this run, for remove_exports().
EXPORTED = []


def remove_exports(*extra):
    """Delete what this run exported (export()'s apps, and the folders ``extra``) once the check is done.

    Each app is tens to hundreds of MB and nothing reuses it: left behind,
    exports from every check filled the disk.
    """
    for path in [*EXPORTED, *extra]:
        shutil.rmtree(path, ignore_errors=True)
        path.with_suffix(".command").unlink(missing_ok=True)  # Debug exports' launch script.
    EXPORTED.clear()


def export(preset, app, project=PROJECT, release=False):
    """Export ``preset`` of ``project`` to the macOS app bundle ``app``, replacing any previous build; return the editor's run."""
    shutil.rmtree(app, ignore_errors=True)
    app.parent.mkdir(exist_ok=True)
    # Stops Godot importing (and then exporting) earlier builds.
    (app.parent / ".gdignore").touch()
    mode = "--export-release" if release else "--export-debug"
    result = run([GODOT, "--headless", "--path", str(project), mode, preset, str(app)], timeout=600)
    EXPORTED.append(app)
    if result.returncode != 0 or not app.exists():
        raise CheckFailed(f"export of {preset} failed (exit code {result.returncode})\n{result.stdout}\n{result.stderr}")
    return result


def expect_no_sources(pck, main_scene=True, remaps=True):
    """Fail if the exported pack ``pck`` contains a GDScript source (a .gd or .gdc file, or a built-in script's), lists no script as .gd.remap (with ``remaps``), or (with ``main_scene``) lacks main.tscn."""
    listing = run([sys.executable, str(REPO / "tools" / "pck_ls.py"), str(pck)])
    if listing.returncode != 0:
        raise CheckFailed(f"pck_ls failed\n{listing.stderr}")
    entries = listing.stdout.splitlines()
    sources = [entry for entry in entries if entry.endswith((".gd", ".gdc"))]
    if sources:
        raise CheckFailed("export contains GDScript sources: " + ", ".join(sources))
    # A built-in script's source, in a text or binary scene or resource.
    if b"script/source" in Path(pck).read_bytes():
        raise CheckFailed("export contains the source of a built-in script")
    # As GDScript's export does, each script is listed as `x.gd.remap` (here back to itself).
    if remaps and not any(entry.endswith(".gd.remap") for entry in entries):
        raise CheckFailed("export lists no compiled script as .gd.remap")
    if main_scene and not any("main.tscn" in entry for entry in entries):
        raise CheckFailed("pck listing looks wrong (no main scene):\n" + listing.stdout)


def check_no_sources():
    """Export the compiled build and prove it contains no GDScript sources."""
    export(EXPORT_PRESET, APP)
    pck = next(APP.glob("Contents/Resources/*.pck"), None)
    if pck is None:
        raise CheckFailed(f"no .pck found in {APP}/Contents/Resources")
    # This export leaves the scripts out with a filter (the export plugin does not compile), so no remaps.
    expect_no_sources(pck, remaps=False)
    print("PASS no-sources")


def app_binary(app=APP):
    """Path of the executable inside an exported macOS app bundle."""
    return next((app / "Contents" / "MacOS").iterdir())


def check_compiled():
    """The compiled export must behave exactly like the interpreted run."""
    result = run([str(app_binary()), "--headless"])
    expect_output("compiled", result)
    if any(marker in result.stderr for marker in ("ERROR", "WARNING", "leaked", "Leaked")):
        raise CheckFailed(f"compiled: errors, warnings or leaks reported\n{result.stderr}")
    verbose = run([str(app_binary()), "--headless", "--verbose"])
    expect_in_output("compiled", verbose, "GDNC: bridge active")
    print("PASS compiled")


def check_uncompiled_error():
    """A script with no compiled counterpart is reported by name and never interpreted.

    This export deliberately contains the script's source, so the check fails if
    the engine falls back to the GDScript interpreter.
    """
    export(UNCOMPILED_PRESET, UNCOMPILED_APP)
    # The scene cannot quit by itself once its script is refused, so stop after
    # a few frames.
    result = run([str(app_binary(UNCOMPILED_APP)), "--headless", "--quit-after", "10"], timeout=30)
    expect_in_output("uncompiled", result, "GDNC: no compiled script for res://uncompiled.gd")
    if "INTERPRETED" in result.stdout:
        raise CheckFailed(f"uncompiled: the interpreter ran an uncompiled script\n{result.stdout}")
    print("PASS uncompiled-error")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--interpreted-only", action="store_true", help="skip the compiled export checks")
    args = parser.parse_args()
    try:
        generate(PROJECT, COMPILED_SCRIPTS, EMIT_DIR)
        build_bridge(EMIT_DIR)
        check_interpreted()
        check_run_compiled()
        if not args.interpreted_only:
            check_no_sources()
            check_compiled()
            check_uncompiled_error()
    except CheckFailed as failure:
        print(f"FAIL {failure}")
        return 1
    finally:
        remove_exports()
    return 0


if __name__ == "__main__":
    sys.exit(main())
