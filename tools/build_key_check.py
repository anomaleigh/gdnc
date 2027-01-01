#!/usr/bin/env python3
"""Check that exports with a kept build key compile only the scripts that changed.

With Protect Strings on, the constants in the generated code depend on the
build key. Exports a small project for Windows x86-64 four times with the same
GDNC_BUILD_KEY: whole, with nothing changed, with one script changed, and with
one script added in the middle of the path order. The last three must compile
no script, that script and that script. On Windows each game runs too, and
must print what the project prints interpreted. Last, an export with a key that
is no 64 hex digits must fail and leave no library behind.

Usage: python3 tools/build_key_check.py [--toolchain DIR] [--addon DIR]
           [--template FILE] [--new-keys | --bad-keys]
Needs GODOT (the editor), a toolchain with the Windows x86-64 runtime
(tools/package_toolchain.py; default: GDNC_TOOLCHAIN, else the development
bundle), the addon (tools/package_addon.py) and Godot's export templates, or
the release one given with --template. --new-keys keeps no key and only
prints the numbers, to compare with; --bad-keys checks only the bad keys.
"""

import argparse
import os
import re
import secrets
import shutil
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import package_addon  # noqa: E402
import package_toolchain  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
WORK = REPO / "build" / "build-key"
PROJECT = WORK / "project"
GAME = WORK / "game" / "game.exe"
TARGET = "windows-x86_64"
# Even numbers, so that the added script has a place between two others.
PARTS = range(0, 60, 2)
CHANGED = 20
ADDED = 31

MAIN = """extends Node


func _ready() -> void:
	for number in 60:
		var path := "res://parts/part_%02d.gd" % number
		if ResourceLoader.exists(path):
			var part: RefCounted = (load(path) as GDScript).new()
			for what: StringName in [&"open", &"close", &"other"]:
				print(part.call(&"tell", what))
	get_tree().quit()
"""
PART = """extends RefCounted

const TITLE := "Part {number:02d}"

var _told: Dictionary[StringName, int] = {{}}


func tell(what: StringName) -> String:
	_told[what] = _told.get(what, 0) + 1
	match what:
		&"open":
			return TITLE + " opens the {word} door"
		&"close":
			return TITLE + " closes the {word} door"
	return "%s knows nothing of %s, asked %d times" % [TITLE, what, _told[what]]
"""
SETTINGS = """config_version=5

[application]

config/name="Build Key"
run/main_scene="res://main.tscn"
"""
SCENE = """[gd_scene load_steps=2 format=3]

[ext_resource type="Script" path="res://main.gd" id="1"]

[node name="Main" type="Node"]
script = ExtResource("1")
"""
PRESET = """[preset.0]

name="Game"
platform="Windows Desktop"
runnable=true
dedicated_server=false
custom_features=""
export_filter="all_resources"
include_filter=""
exclude_filter=""
export_path=""
script_export_mode=2

[preset.0.options]

custom_template/debug=""
custom_template/release="{template}"
binary_format/embed_pck=false
binary_format/architecture="x86_64"
gdnc/compile_scripts=true
gdnc/protect_strings=true
"""


def write(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8", newline="\n")


def write_part(number, word):
    write(PROJECT / f"parts/part_{number:02d}.gd", PART.format(number=number, word=word))


def setup(addon, template):
    shutil.rmtree(WORK, ignore_errors=True)
    write(PROJECT / "project.godot", SETTINGS)
    write(PROJECT / "main.gd", MAIN)
    write(PROJECT / "main.tscn", SCENE)
    write(PROJECT / "export_presets.cfg", PRESET.format(template=template.as_posix() if template else ""))
    for number in PARTS:
        write_part(number, "old")
    shutil.copytree(addon, PROJECT / "addons" / "gdnc")
    write(PROJECT / ".godot" / "extension_list.cfg", "res://addons/gdnc/gdnc.gdextension\n")
    GAME.parent.mkdir(parents=True)


def run(command, **options):
    return subprocess.run([str(part) for part in command], capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=1800, **options)


def objects():
    """Every object file of the target, with the time it was written."""
    folder = PROJECT / ".godot" / "gdnc" / "obj" / f"{TARGET}-template_release"
    return {path: path.stat().st_mtime_ns for path in folder.rglob("*.o")}


def printed(command):
    result = run(command)
    return [line for line in result.stdout.splitlines() if line.startswith("Part ")]


def export(godot, what, expected, environment):
    """Exports once; whether it compiled ``expected`` scripts (None: any number) and the game is right."""
    before = objects()
    start = time.monotonic()
    result = run([godot, "--headless", "--path", PROJECT, "--export-release", "Game", GAME], env=environment)
    seconds = time.monotonic() - start
    log = result.stdout + result.stderr
    compiling = re.search(r"GDNC: compiled scripts for \S+ in ([\d.]+) s", log)
    if result.returncode != 0 or not compiling:
        sys.exit(f"FAIL build key, {what}: the export failed\n{log[-3000:]}")
    after = objects()
    written = [path.name for path, when in after.items() if before.get(path) != when]
    scripts = sum(name.startswith("script_") for name in written)
    good = expected is None or scripts == expected
    if os.name == "nt":
        said = printed([GAME, "--headless"])
        good = good and bool(said) and said == printed([godot, "--headless", "--path", PROJECT])
    total = sum(path.name.startswith("script_") for path in after)
    print(f"{'PASS' if good else 'FAIL'} build key, {what}: compiled {scripts} of {total} scripts"
          f" and {len(written) - scripts} other files in {compiling.group(1)} s, export {seconds:.1f} s", flush=True)
    return good


def refuse(godot, what, key, environment):
    """Whether an export with the bad ``key`` fails with the message and leaves no library of an earlier one."""
    library = PROJECT / "addons" / "gdnc" / "bin" / "libgdnc.windows.template_release.x86_64.dll"
    shutil.rmtree(GAME.parent)
    GAME.parent.mkdir()
    library.write_bytes(b"an earlier export's")
    result = run([godot, "--headless", "--path", PROJECT, "--export-release", "Game", GAME], env={**environment, "GDNC_BUILD_KEY": key})
    told = "GDNC: export failed: GDNC_BUILD_KEY must be 64 hex digits" in result.stdout + result.stderr
    left = [path.name for path in [library, *GAME.parent.glob("*.dll")] if path.exists()]
    good = result.returncode != 0 and told and not left
    print(f"{'PASS' if good else 'FAIL'} build key, {what}: exit code {result.returncode}, message {told}, libraries left {left}", flush=True)
    return good


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--toolchain", type=Path)
    parser.add_argument("--addon", type=Path, default=package_addon.OUT / "addons" / "gdnc", help="the addon's folder")
    parser.add_argument("--template", type=Path, help="the release export template")
    only = parser.add_mutually_exclusive_group()
    only.add_argument("--new-keys", action="store_true", help="keep no key, check no numbers")
    only.add_argument("--bad-keys", action="store_true", help="check only that bad keys are refused")
    args = parser.parse_args()
    godot = os.environ["GODOT"]
    toolchain = args.toolchain or os.environ.get("GDNC_TOOLCHAIN") or package_toolchain.OUT_ROOT / package_toolchain.bundle_name()
    environment = {**os.environ, "GDNC_TOOLCHAIN": str(Path(toolchain).resolve())}
    environment.pop("GDNC_BUILD_KEY", None)
    if not args.new_keys:
        environment["GDNC_BUILD_KEY"] = secrets.token_hex(32)
    setup(args.addon.resolve(), args.template.resolve() if args.template else None)
    run([godot, "--headless", "--path", PROJECT, "--import"], env=environment)

    def check(what, expected):
        return export(godot, what, None if args.new_keys else expected, environment)

    good = True
    if not args.bad_keys:
        good = check("first export", len(PARTS) + 1)
        good = check("nothing changed", 0) and good
        write_part(CHANGED, "new")
        good = check("one script changed", 1) and good
        write_part(ADDED, "added")
        good = check("one script added", 1) and good
    if not args.new_keys:
        for what, key in (("key too short", "ab" * 31), ("key with a letter g", "ab" * 31 + "ag"), ("key with a sign", "-" + "a" * 63)):
            good = refuse(godot, what, key, environment) and good
    shutil.rmtree(WORK, ignore_errors=True)
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
