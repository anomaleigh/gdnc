#!/usr/bin/env python3
"""Godot's own benchmark project (godot-benchmarks), compiled against interpreted, in release.

Its GDScript, core and math benchmarks are written by Godot's developers,
not for GDNC, so they show what a compiled game gains on code GDNC was not
tuned against. The project (a clone next to this repository,
../gdnc-corpus/godot-benchmarks, never written to) is copied to
build/godot-benchmarks without its C# and C++ parts, exported for macOS in
release twice (compiled and interpreted), and each app runs the chosen
benchmarks, alternately, ROUNDS times. A benchmark passes when both builds
print the same lines (the benchmarks print their checksums) and compiled
is not slower (beyond 3%, the run-to-run noise of engine-bound ones); the table shows the median times.

Usage:
    python3 tools/godot_benchmarks.py [--include "gdscript/*;core/*;math/*"] [--rounds 3]
"""

import argparse
import json
import os
import re
import shutil
import statistics
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import zig_build  # noqa: E402
from package_toolchain import package  # noqa: E402
from spike1_check import EXPORTS, GODOT, CheckFailed, app_binary, import_project  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
SOURCE = REPO.parent / "gdnc-corpus" / "godot-benchmarks"
WORK = REPO / "build" / "godot-benchmarks"
PRESET = """\
[preset.{index}]

name="{name}"
platform="macOS"
runnable=true
export_filter="all_resources"
include_filter=""
exclude_filter=""
export_path=""

[preset.{index}.options]

binary_format/architecture="arm64"
application/bundle_identifier="org.gdnc.godotbenchmarks"
codesign/codesign=1
notarization/notarization=0
gdnc/compile_scripts={compile}
"""
# Lines that differ between runs whatever the build: timings and the results JSON.
TIMING = re.compile(r"^(Result: |Running benchmark |Saving JSON|Using prefix|----|Results JSON:|\{\")")


def prepare():
    """The project's copy, GDScript only, with presets for both builds."""
    shutil.rmtree(WORK, ignore_errors=True)
    shutil.copytree(SOURCE, WORK, ignore=shutil.ignore_patterns(".godot", ".git", "csharp", "*.cs", "*.csproj", "*.sln", "gdextension", "web", "server"))
    project = WORK / "project.godot"
    text = project.read_text().replace('PackedStringArray("4.8", "C#")', 'PackedStringArray("4.8")')
    text = re.sub(r"\n\[dotnet\]\n\n[^\[]*", "\n", text)
    # An arm64 macOS export needs ETC2/ASTC textures.
    project.write_text(text.replace("[rendering]\n", "[rendering]\n\ntextures/vram_compression/import_etc2_astc=true\n", 1))
    (WORK / "export_presets.cfg").write_text(PRESET.format(index=0, name="Compiled", compile="true") + "\n" + PRESET.format(index=1, name="Interpreted", compile="false"))


def export_both(toolchain):
    env = dict(os.environ, GDNC_TOOLCHAIN=str(toolchain))
    import_project(WORK, timeout=900)
    library = WORK / "bin" / zig_build.library_name("macos-arm64", "template_debug")
    library.parent.mkdir(exist_ok=True)
    shutil.copy2(REPO / "tests" / "bench" / "bin" / "gdnc.gdextension", library.parent / "gdnc.gdextension")
    built = subprocess.run([str(toolchain / "gdnc"), "--headless", "--path", str(WORK), "--script", str(toolchain / "gdnc_cli.gd"), "--",
                            "build", "--target", "macos-arm64", "--config", "template_debug", str(library)], capture_output=True, text=True, timeout=1800)
    if "gdnc: built" not in built.stdout:
        raise CheckFailed(f"building the editor library failed\n{built.stdout[-3000:]}\n{built.stderr[-3000:]}")
    import_project(WORK, timeout=900)
    out = EXPORTS / "godot-benchmarks"
    out.mkdir(parents=True, exist_ok=True)
    (out / ".gdignore").touch()
    apps = {}
    for preset in ("Compiled", "Interpreted"):
        app = out / f"{preset}.app"
        shutil.rmtree(app, ignore_errors=True)
        exported = subprocess.run([GODOT, "--headless", "--path", str(WORK), "--export-release", preset, str(app)], capture_output=True, text=True, timeout=1800, env=env)
        if exported.returncode != 0 or not app.exists():
            raise CheckFailed(f"exporting {preset} failed\n{exported.stdout[-3000:]}\n{exported.stderr[-3000:]}")
        apps[preset] = app
    return apps


def run(app, include):
    """One run: ({benchmark: ms}, the lines it printed apart from timings)."""
    result = subprocess.run([str(app_binary(app)), "--headless", "--", "--run-benchmarks", f"--include-benchmarks={include}"],
                            capture_output=True, text=True, timeout=3600, cwd=EXPORTS)
    lines = result.stdout.splitlines()
    if "Results JSON:" not in lines:
        raise CheckFailed(f"{app.name} did not report (exit code {result.returncode})\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}")
    report = json.loads(lines[lines.index("Results JSON:") + 2])
    times = {f"{b['category']}/{b['name']}": b["results"].get("time", 0.0) for b in report["benchmarks"]}
    return times, [line for line in lines if not TIMING.match(line)]


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--include", default="gdscript/*;core/*;math/*")
    parser.add_argument("--rounds", type=int, default=3)
    parser.add_argument("--reuse", action="store_true", help="run the apps of the last export again")
    args = parser.parse_args()
    if args.reuse:
        apps = {preset: EXPORTS / "godot-benchmarks" / f"{preset}.app" for preset in ("Compiled", "Interpreted")}
    else:
        prepare()
        apps = export_both(package(link_zig=True, targets=["macos-arm64"]))
    times = {"Compiled": [], "Interpreted": []}
    printed = {}
    for _ in range(args.rounds):  # alternated, so drift falls on both
        for preset in ("Interpreted", "Compiled"):
            run_times, printed[preset] = run(apps[preset], args.include)
            times[preset].append(run_times)
    if printed["Compiled"] != printed["Interpreted"]:
        diff = [f"- {a}\n+ {b}" for a, b in zip(printed["Interpreted"], printed["Compiled"]) if a != b][:10]
        raise CheckFailed("the builds printed different lines (interpreted -, compiled +):\n" + "\n".join(diff))
    slower = []
    print("| Benchmark | Interpreted | Compiled | Speed-up |\n| --- | ---: | ---: | ---: |")
    for name in times["Interpreted"][0]:
        # The project leaves a time of 0 out of its report (a loop the C++ compiler removed).
        slow = statistics.median(run.get(name, 0.0) for run in times["Interpreted"])
        fast = statistics.median(run.get(name, 0.0) for run in times["Compiled"])
        print(f"| {name} | {slow:.1f} ms | {fast:.1f} ms | {slow / max(fast, 0.001):.2f}× |")
        # 3%: engine-bound benchmarks (hashing, noise, the expression parser)
        # vary about that much between runs of the same build.
        if fast > slow * 1.03:
            slower.append(name)
    if slower:
        raise CheckFailed("compiled is slower than interpreted: " + ", ".join(slower))
    print("PASS godot-benchmarks: the same output in both builds, compiled never slower")


if __name__ == "__main__":
    main()
