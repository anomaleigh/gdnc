#!/usr/bin/env python3
"""Check that a property call site knows the extension classes registered after other sites asked.

A class of another extension may answer an engine property itself, before the
engine's getter: a call site whose object may be of such a class must take the
lookup by name. The bridge finds that out once per engine class and keeps the
answer (no_extension_accessors(), gdnc_runtime_calls.cpp).

One add-on (tests/property_sites/late_addon.c) is built twice. The first is
listed after GDNC, so a script's static variables ask about its parent class
before it registers. The second is loaded by the running game, after a site
asked about its parent. Worker threads use many sites at once for the first
time. Run interpreted and compiled on this machine; both must say the same.

Usage: python3 tools/property_sites_check.py [--toolchain DIR]
Needs GODOT (the editor) and a toolchain (tools/package_toolchain.py; default:
the development bundle).
"""

import argparse
import os
import platform
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import package_toolchain  # noqa: E402
import zig_build  # noqa: E402
from run_compiled import host_target  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
WORK = REPO / "build" / "property-sites"
# Not named GDNC*: the bridge leaves its own classes out of the question.
ADDONS = {"early": ("EarlyAddon", "Node2D"), "late": ("LateAddon", "Control")}
# (engine class, property, value set and read back) of the worker threads' sites:
# classes that ask no server or theme, which are not all safe on threads.
SITES = [
    ("Node3D", "position", "Vector3.ONE"), ("Timer", "wait_time", "2.0"), ("Marker2D", "rotation", "1.0"), ("Animation", "length", "2.0"),
    ("Gradient", "offsets", "PackedFloat32Array([0.5])"), ("Curve", "bake_resolution", "50"), ("RandomNumberGenerator", "seed", "5"),
    ("InputEventKey", "pressed", "true"), ("StyleBoxFlat", "draw_center", "false"), ("PathFollow3D", "h_offset", "3.0"),
]
NODES = ("Node3D", "Timer", "Marker2D", "PathFollow3D")
STATICS = """static var asked: float = ask()


static func ask() -> float:
	var node: Node2D = Node2D.new()
	node.rotation = 1.0
	var result: float = node.rotation
	node.free()
	return result
"""
SCRIPT = """extends Node

const STATICS = preload("res://statics.gd")


func _ready() -> void:
	var early: Node2D = EarlyAddon.new()
	print("sites: static ", STATICS.asked, ", early ", early.rotation)
	early.free()
	var control: Control = Control.new()
	control.rotation = 1.0
	print("sites: before ", control.rotation)
	control.free()
	var status := GDExtensionManager.load_extension("res://late.gdextension")
	var late: Control = ClassDB.instantiate("LateAddon")
	print("sites: loaded ", status, ", late ", late.rotation)
	late.free()
	var group := WorkerThreadPool.add_group_task(work, 64, 8)
	WorkerThreadPool.wait_for_group_task_completion(group)
	print("sites: wrong on threads ", wrong)
	get_tree().quit()


var wrong := 0


func work(_index: int) -> void:
"""


def run(command, **options):
    return subprocess.run([str(part) for part in command], capture_output=True, text=True, timeout=900, **options)


def make_project():
    shutil.rmtree(WORK, ignore_errors=True)
    (WORK / "bin").mkdir(parents=True)
    (WORK / ".godot").mkdir()
    (WORK / "project.godot").write_text('config_version=5\n\n[application]\n\nconfig/name="property-sites"\nrun/main_scene="res://main.tscn"\n')
    body = ""
    for number, (kind, name, value) in enumerate(SITES):
        free = "" if kind not in NODES else f"\to{number}.free()\n"
        body += f"\tvar o{number}: {kind} = {kind}.new()\n\to{number}.{name} = {value}\n\tif o{number}.{name} != {value}:\n\t\twrong += 1\n{free}"
    (WORK / "main.gd").write_text(SCRIPT + body)
    (WORK / "statics.gd").write_text(STATICS)
    (WORK / "main.tscn").write_text('[gd_scene load_steps=2 format=3]\n\n[ext_resource type="Script" path="res://main.gd" id="1"]\n\n[node name="Main" type="Node"]\nscript = ExtResource("1")\n')
    shutil.copy2(REPO / "tests" / "projects" / "spike1" / "bin" / "gdnc.gdextension", WORK / "bin")
    zig_build.generate_bindings(64)
    os_tag, suffix = {"Darwin": ("macos", ".dylib"), "Linux": ("linux", ".so"), "Windows": ("windows", ".dll")}[platform.system()]
    for file, (name, parent) in ADDONS.items():
        built = run(["zig", "cc", "-shared", "-O1", "-fPIC", f'-DADDON_CLASS="{name}"', f'-DADDON_PARENT="{parent}"', "-I", zig_build.GEN_DIR / "include", REPO / "tests" / "property_sites" / "late_addon.c", "-o", WORK / (file + suffix)])
        if built.returncode != 0:
            sys.exit(f"FAIL property sites: building an add-on failed\n{built.stdout}{built.stderr}")
        (WORK / f"{file}.gdextension").write_text(
            '[configuration]\n\nentry_symbol = "late_addon_init"\ncompatibility_minimum = "4.3"\n\n'
            f'[libraries]\n\n{os_tag}.debug = "res://{file}{suffix}"\n')
    # GDNC first: its scripts' static variables ask before the add-on registers.
    (WORK / ".godot" / "extension_list.cfg").write_text("res://bin/gdnc.gdextension\nres://early.gdextension\n")


SAID = ["sites: static 1.0, early 42.0", "sites: before 1.0", "sites: loaded 0, late 42.0", "sites: wrong on threads 0"]


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--toolchain", type=Path, default=package_toolchain.OUT_ROOT / package_toolchain.bundle_name())
    toolchain = parser.parse_args().toolchain.resolve()
    make_project()
    target = host_target()
    library = WORK / "bin" / zig_build.library_name(target, "template_debug")
    gdnc = toolchain / ("gdnc.exe" if sys.platform == "win32" else "gdnc")
    built = run([gdnc, "--headless", "--path", WORK, "--script", toolchain / "gdnc_cli.gd", "--", "build", "--toolchain", toolchain, "--target", target, "--config", "template_debug", library])
    if "gdnc: built" not in built.stdout:
        sys.exit(f"FAIL property sites: gdnc build failed\n{built.stdout[-3000:]}\n{built.stderr[-3000:]}")
    godot = os.environ.get("GODOT", "godot")
    failed = False
    for label, arguments in (("interpreted", []), ("compiled", ["--", "--gdnc"])):
        result = run([godot, "--headless", "--path", WORK, *arguments])
        said = [line for line in result.stdout.splitlines() if line.startswith("sites:")]
        errors = [line for line in (result.stdout + result.stderr).splitlines() if "ERROR" in line and "leaked at exit" not in line]
        good = result.returncode == 0 and said == SAID and not errors
        failed = failed or not good
        print(f"{'PASS' if good else 'FAIL'} property sites, {label}: exit code {result.returncode}, {said} {errors}")
    shutil.rmtree(WORK, ignore_errors=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
