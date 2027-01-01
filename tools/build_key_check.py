#!/usr/bin/env python3
"""Check that exports with a kept build key compile only the scripts that changed.

With Protect Strings on, the constants in the generated code depend on the
build key. Exports a small project for Windows x86-64 four times with the same
GDNC_BUILD_KEY: whole, with nothing changed, with one script changed, and with
one script added in the middle of the path order. The last three must compile
no script, that script and that script. No library may hold the words of READABLE.
Each export must have a fingerprint and symbol files of its own, and leave those
of the first, marked as shipped, as they are. On Windows each game runs too, and
must print its fingerprint and what the project prints interpreted. Last, an
export with a key that is no 64 hex digits must fail and leave no library behind.

Usage: python3 tools/build_key_check.py [--toolchain DIR] [--addon DIR]
           [--template FILE] [--new-keys | --bad-keys]
Needs GODOT (the editor), a toolchain with the Windows x86-64 runtime
(tools/package_toolchain.py; default: GDNC_TOOLCHAIN, else the development
bundle), the addon (tools/package_addon.py) and Godot's export templates, or
the release one given with --template. --new-keys keeps no key and does not
check what compiled, only the rest; --bad-keys checks only the bad keys.
"""

import argparse
import json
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
SYMBOLS = PROJECT / ".godot" / "gdnc" / "symbols"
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
gdnc/keep_symbols={shipped}
"""
# Words of the constants of every part (PART).
READABLE = (b" opens the ", b" closes the ", b"knows nothing of")


def write(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8", newline="\n")


def write_part(number, word):
    write(PROJECT / f"parts/part_{number:02d}.gd", PART.format(number=number, word=word))


def write_preset(template, shipped):
    write(PROJECT / "export_presets.cfg", PRESET.format(template=template.as_posix() if template else "", shipped=str(shipped).lower()))


def setup(addon, template):
    shutil.rmtree(WORK, ignore_errors=True)
    write(PROJECT / "project.godot", SETTINGS)
    write(PROJECT / "main.gd", MAIN)
    write(PROJECT / "main.tscn", SCENE)
    write_preset(template, shipped=True)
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


def compiled_path(name):
    """The .gd file the object ``name`` (script_<id>-<hash>.o) was compiled from."""
    source = PROJECT / ".godot" / "gdnc" / "emit" / (name.rsplit("-", 1)[0] + ".cpp")
    return re.match(r"// Generated by gdnc from res://(\S+)\. ", source.read_text(encoding="utf-8"))[1]


def symbol_files():
    """Every symbol folder by its name, with each file's size and the time it was written."""
    return {folder.name: {path.relative_to(folder): (path.stat().st_size, path.stat().st_mtime_ns) for path in folder.rglob("*") if path.is_file()}
            for folder in SYMBOLS.glob("*")}


def printed(command):
    return run(command).stdout.splitlines()


def export(godot, what, expected, environment):
    """Exports once; whether it compiled the ``expected`` scripts (None: any) and the library, the symbol files and the game are right."""
    before = objects()
    earlier = symbol_files()
    shipped = {name: files for name, files in earlier.items() if "shipped=true" in (SYMBOLS / name / "export.txt").read_text(encoding="utf-8").splitlines()}
    start = time.monotonic()
    result = run([godot, "--headless", "--path", PROJECT, "--export-release", "Game", GAME], env=environment)
    seconds = time.monotonic() - start
    log = result.stdout + result.stderr
    compiling = re.search(r"GDNC: compiled scripts for \S+ in ([\d.]+) s", log)
    if result.returncode != 0 or not compiling:
        sys.exit(f"FAIL build key, {what}: the export failed\n{log[-3000:]}")
    after = objects()
    written = [path.name for path, when in after.items() if before.get(path) != when]
    scripts = {compiled_path(name) for name in written if name.startswith("script_")}
    wrong = []
    if expected is not None and scripts != expected:
        wrong.append(f"compiled {sorted(scripts)}, not {sorted(expected)}")
    library = GAME.with_suffix(".dll").read_bytes()
    readable = [words.decode() for words in READABLE if words in library]
    if readable:
        wrong.append(f"the library holds readable text: {readable}")
    # Its own symbol files under a new name; of earlier ones only those marked as shipped stay, untouched.
    fingerprint = re.search(r"GDNC: compiling scripts for .*, build key ([0-9a-f]{8})", log)[1]
    now = symbol_files()
    if fingerprint in earlier or now != {**shipped, fingerprint: now.get(fingerprint)}:
        wrong.append(f"symbol folders {sorted(earlier)}, then {sorted(now)} for the export {fingerprint}, or a shipped one changed")
    elif json.loads((SYMBOLS / fingerprint / "functions.json").read_text(encoding="utf-8"))["fingerprint"] != fingerprint:
        wrong.append("functions.json has another fingerprint")
    if os.name == "nt":
        game = printed([GAME, "--headless", "--verbose"])
        said = [line for line in game if line.startswith("Part ")]
        if not said or said != [line for line in printed([godot, "--headless", "--path", PROJECT]) if line.startswith("Part ")]:
            wrong.append("the game prints something else than the project")
        if f"GDNC: build key {fingerprint}" not in game:
            wrong.append("the game does not print its export's fingerprint")
    total = sum(path.name.startswith("script_") for path in after)
    print(f"{'FAIL' if wrong else 'PASS'} build key, {what}: compiled {len(scripts)} of {total} scripts"
          f" and {len(written) - len(scripts)} other files in {compiling.group(1)} s, export {seconds:.1f} s", *wrong, sep="\n  ", flush=True)
    return not wrong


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
    only.add_argument("--new-keys", action="store_true", help="keep no key, do not check what compiled")
    only.add_argument("--bad-keys", action="store_true", help="check only that bad keys are refused")
    args = parser.parse_args()
    godot = os.environ["GODOT"]
    toolchain = args.toolchain or os.environ.get("GDNC_TOOLCHAIN") or package_toolchain.OUT_ROOT / package_toolchain.bundle_name()
    environment = {**os.environ, "GDNC_TOOLCHAIN": str(Path(toolchain).resolve())}
    environment.pop("GDNC_BUILD_KEY", None)
    if not args.new_keys:
        environment["GDNC_BUILD_KEY"] = secrets.token_hex(32)
    template = args.template.resolve() if args.template else None
    setup(args.addon.resolve(), template)
    run([godot, "--headless", "--path", PROJECT, "--import"], env=environment)

    def check(what, expected):
        return export(godot, what, None if args.new_keys else expected, environment)

    good = True
    if not args.bad_keys:
        good = check("first export", {"main.gd", *(f"parts/part_{number:02d}.gd" for number in PARTS)})
        write_preset(template, shipped=False)
        good = check("nothing changed", set()) and good
        write_part(CHANGED, "new")
        good = check("one script changed", {f"parts/part_{CHANGED:02d}.gd"}) and good
        write_part(ADDED, "added")
        good = check("one script added", {f"parts/part_{ADDED:02d}.gd"}) and good
    if not args.new_keys:
        for what, key in (("key too short", "ab" * 31), ("key with a letter g", "ab" * 31 + "ag"), ("key with a sign", "-" + "a" * 63)):
            good = refuse(godot, what, key, environment) and good
    shutil.rmtree(WORK, ignore_errors=True)
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
