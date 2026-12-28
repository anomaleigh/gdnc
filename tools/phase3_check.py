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
they fail the compile, that compiling runs none of the project's code
(static initialisers, autoloads) but what a constant needs, and `gdnc build` into a folder named with an
apostrophe and a space, with zig's and clang's own variables set, and
while another process holds the project's build lock or one a killed
build left, a clean export (Compile Scripts off, GDNC's folder
excluded), which must ship what the project would without GDNC, and an
export from the addon as published, whose .gdextension names the editor's
libraries only, which must add the export libraries' lines (and an export
with Compile Scripts off take out those of libraries never built).

tests/projects/extension, a project with another GDExtension built on
godot-cpp, runs interpreted and compiled, in debug and release.

Every run must print exactly the expected output, with no errors, warnings
or leaks. tools/linux_check.py --project phase3 runs the same project in the
Linux containers.

Usage:
    python3 tools/phase3_check.py
"""

import configparser
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from spike1_check import CLI, EXPORTS, GDNC, GODOT, CheckFailed, app_binary, build_bridge, expect_in_output, expect_no_sources, expect_output, export, remove_exports, run, import_project  # noqa: E402
from spike2_check import gdnc_command  # noqa: E402
import godot_version  # noqa: E402
import release_notes  # noqa: E402
import package_addon  # noqa: E402
import package_toolchain  # noqa: E402
import zig_build  # noqa: E402
from compare_output import game_lines  # noqa: E402
from package_toolchain import package  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
PROJECT = REPO / "tests" / "projects" / "phase3"
EMIT_DIR = REPO / "build" / "emit" / "phase3"
NOISE = ("ERROR", "WARNING", "leaked", "Leaked")
# Godot's own exports of the project end with it, without GDNC too: the three scripts of own_resource/
# that preload a resource using them, which each keep the other.
EXPORT_LEAK = "ERROR: 3 resources still in use at exit"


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
    # The built-in scripts' copy a crashed run left is deleted; a running game's is kept.
    ended = subprocess.Popen([sys.executable, "-c", ""])
    ended.wait()
    left = Path(tempfile.gettempdir()) / f"gdnc-builtin-scripts-{ended.pid}.pck"
    live = Path(tempfile.gettempdir()) / f"gdnc-builtin-scripts-{os.getpid()}.pck"
    left.write_bytes(b"")
    live.write_bytes(b"")
    try:
        result = run([GODOT, "--headless", "--path", str(PROJECT), "--", "--gdnc"])
        if left.exists() or not live.exists():
            raise CheckFailed(f"run-compiled: the copy of an ended run was {'kept' if left.exists() else 'deleted'}, a running one's {'kept' if live.exists() else 'deleted'}")
    finally:
        left.unlink(missing_ok=True)
        live.unlink(missing_ok=True)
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
    # Looking for main.tscn's built-in scripts must not load the scenes it instances by their IDs in the file.
    if "Resource file not found" in report.stdout + report.stderr:
        raise CheckFailed(f"report: a scene's reference to another was loaded as a path\n{report.stdout}\n{report.stderr}")
    # Godot instances autoloads for a --script SceneTree too; the compiler
    # must not ready them: an autoload's thread hung exports (issue #7).
    if "GameState ready" in report.stdout + report.stderr:
        raise CheckFailed(f"report: the compiler ran the GameState autoload's _ready\n{report.stdout}\n{report.stderr}")
    strict = gdnc_command(PROJECT, "emit-all", "--strict", str(EMIT_DIR.parent / "phase3-strict"))
    if strict.returncode != 1 or "untyped variable 'maybe'" not in strict.stderr + strict.stdout or "[strict]" not in strict.stderr + strict.stdout:
        raise CheckFailed(f"report: strict mode did not refuse untyped code (exit code {strict.returncode})\n{strict.stdout}\n{strict.stderr}")
    # A script that does not compile fails every report, as it would the build.
    with tempfile.TemporaryDirectory() as folder:
        (Path(folder) / "project.godot").write_text("config_version=5\n")
        (Path(folder) / "broken.gd").write_text("extends Node\n\n\nfunc f(:\n")
        for options in ((), ("--strict",), ("--names",)):
            broken = gdnc_command(Path(folder), "report", *options)
            if broken.returncode != 1 or "res://broken.gd:4:" not in broken.stdout + broken.stderr:
                raise CheckFailed(f"report {options}: a script that does not compile was not reported as a failure (exit code {broken.returncode})\n{broken.stdout}\n{broken.stderr}")
    print("PASS report")


# A project whose code says when it runs. Only the resource's, and Registry's
# static variables it reads, may run in the compiler: GDScript folds DATA.total.
RUNS_NOTHING = {
    "project.godot": """config_version=5

[autoload]

Game="*res://game.gd"
Hud="*res://hud.tscn"
""",
    "main.gd": """extends Node

const DATA := preload("res://data.tres")
const TOTAL = DATA.total

static var mark := _make()


class Inner:
	static var mark: int = Say.ran("an inner class's static variable")


static func _static_init() -> void:
	Say.ran("_static_init()")


static func _make() -> int:
	return Say.ran("a static variable")


func _ready() -> void:
	print(TOTAL + Hud.lives + Game.score)
""",
    "say.gd": """class_name Say


static func ran(what: String) -> int:
	print("RAN: ", what)
	return 1
""",
    "tool.gd": """@tool
extends Node

static var mark := Say.ran("a @tool script's static variable")
""",
    "game.gd": """extends Node

static var mark := Say.ran("an autoload's static variable")
var score := Say.ran("an autoload's variable")


func _init() -> void:
	Say.ran("an autoload's _init()")
""",
    "hud.gd": """extends Control

@export var lives := 3
var mark := Say.ran("a scene autoload's variable")
""",
    "hud.tscn": """[gd_scene load_steps=2 format=3]

[ext_resource type="Script" path="res://hud.gd" id="1"]

[node name="Hud" type="Control"]
script = ExtResource("1")
lives = 5
""",
    "registry.gd": """extends RefCounted

static var base := _make()


static func _make() -> int:
	return 1234000
""",
    "data.gd": """extends Resource

const Registry = preload("res://registry.gd")

@export var extra := 0
var total: int:
	get:
		return Registry.base + extra
""",
    "data.tres": """[gd_resource type="Resource" load_steps=2 format=3]

[ext_resource type="Script" path="res://data.gd" id="1"]

[resource]
script = ExtResource("1")
extra = 567
""",
}


def check_runs_no_game_code():
    """Compiling runs none of the project's code, as an export from Godot's editor runs none, but
    what a constant read from a preloaded resource needs; a scene autoload keeps its script's type."""
    with tempfile.TemporaryDirectory() as folder:
        project = Path(folder) / "project"
        project.mkdir()
        for name, text in RUNS_NOTHING.items():
            (project / name).write_text(text)
        import_project(project)  # Say's class_name.
        out = Path(folder) / "out"
        for command in (("emit-all", str(out)), ("report",), ("report", "--names"), ("dump", "res://main.gd")):
            result = gdnc_command(project, *command)
            if result.returncode != 0 or "RAN: " in result.stdout or result.stderr.strip():
                raise CheckFailed(f"runs-no-game-code: {command[0]} ran the project's code, or failed (exit code {result.returncode})\n{result.stdout}\n{result.stderr}")
            if command == ("report",) and "total: 0" not in result.stdout:
                raise CheckFailed(f"runs-no-game-code: an autoload lost its type\n{result.stdout}")
        emitted = "".join(file.read_text() for file in out.glob("script_*.cpp"))
        if "1234567" in emitted or "/* load_folded */" not in emitted:
            raise CheckFailed("runs-no-game-code: the constant read from a resource's script is not computed as the game loads the script")
    print("PASS runs-no-game-code")


SAVE_COMPRESSED = """extends SceneTree


func _initialize() -> void:
	var script := GDScript.new()
	script.source_code = "extends Node\\n\\n\\nfunc _ready() -> void:\\n\\tprint(\\"compressed\\")\\n"
	script.reload()
	var node := Node.new()
	node.set_script(script)
	var scene := PackedScene.new()
	scene.pack(node)
	ResourceSaver.save(scene, "res://compressed.scn", ResourceSaver.FLAG_COMPRESS)
	node.free()
	quit()
"""


def check_compressed_scene():
    """The built-in script of a compressed binary scene, as the editor saves binary scenes by default
    (filesystem/on_save/compress_binary_resources), is found and compiled."""
    project = EXPORTS / "Compressed"
    shutil.rmtree(project, ignore_errors=True)
    project.mkdir(parents=True)
    try:
        (project / "project.godot").write_text("config_version=5\n")
        (project / "save.gd").write_text(SAVE_COMPRESSED)
        run([GODOT, "--headless", "--path", str(project), "--script", "res://save.gd"])
        (project / "save.gd").unlink()
        scene = project / "compressed.scn"
        if not scene.exists() or scene.read_bytes()[:4] != b"RSCC":
            raise CheckFailed("compressed-scene: could not save a compressed scene")
        report = gdnc_command(project, "report")
        if report.returncode != 0 or "res://compressed.scn::" not in report.stdout:
            raise CheckFailed(f"compressed-scene: the built-in script was not found (exit code {report.returncode})\n{report.stdout}\n{report.stderr}")
    finally:
        shutil.rmtree(project, ignore_errors=True)
    print("PASS compressed-scene")


def check_plugin_export(release):
    """Godot's own export of the plain preset compiles the project and prints the expected output."""
    label = "plugin-export-release" if release else "plugin-export-debug"
    app = EXPORTS / ("Phase3Release.app" if release else "Phase3Debug.app")
    # Godot reuses a scene it customized before (until the scene changes), so the plugins would not see it.
    shutil.rmtree(PROJECT / ".godot" / "exported", ignore_errors=True)
    exported = export("macOS-gdnc", app, project=PROJECT, release=release)
    # Saving main.tscn with its stand-in built-in script asks the script for its exports.
    errors = [line for line in (exported.stdout + exported.stderr).splitlines() if line.startswith("ERROR:") and not line.startswith(EXPORT_LEAK)]
    if errors:
        raise CheckFailed(f"{label}: the export printed errors\n" + "\n".join(errors))
    # addons/export_witness, the project's own export plugin, was handed main.tscn with its built-in
    # script and the scene's value (the original or GDNC's stand-in, as it ran before or after GDNC's).
    if not re.search(r"export witness: res://main\.tscn BuiltIn has a (GDScript|GDNCScript), greeting hi\n", exported.stdout):
        raise CheckFailed(f"{label}: the project's export plugin was not handed main.tscn with its built-in script\n{exported.stdout[-3000:]}")
    # Run Compiled takes focus only for a screen reader, as Godot's run buttons (EditorRunBar): after a
    # click, Space or Enter goes on to the script being edited rather than compiling again.
    if "export witness: Run Compiled button: focus mode 3, named Run Compiled (GDNC)\n" not in exported.stdout:
        raise CheckFailed(f"{label}: the Run Compiled button's focus or name is not as Godot's run buttons'\n{exported.stdout[-3000:]}")
    if "GDNC options shown: compile_scripts, keep_public_names, keep_symbols, protect_strings, strip_names_aggressively\n" not in exported.stdout:
        raise CheckFailed(f"{label}: the export preset does not show GDNC's options\n{exported.stdout[-3000:]}")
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


def check_options_hidden():
    """With Compile Scripts off, the preset shows none of the options that then do nothing."""
    pack = EXPORTS / "OptionsHidden.zip"
    try:
        exported = run([GODOT, "--headless", "--path", str(PROJECT), "--export-pack", "macOS-gdnc-debuggable", str(pack)], timeout=600)
        if exported.returncode != 0 or "GDNC options shown: compile_scripts\n" not in exported.stdout:
            raise CheckFailed(f"options-hidden: with Compile Scripts off, not only it is shown (exit code {exported.returncode})\n{(exported.stdout + exported.stderr)[-3000:]}")
    finally:
        pack.unlink(missing_ok=True)
    print("PASS options-hidden")


def check_unload():
    """Godot calls nothing in GDNC's library after closing it, as it did on exit after a first export (issue #14): a crash on Windows, made one here by tests/unload."""
    work = REPO / "build" / "phase3-unload"
    shutil.rmtree(work, ignore_errors=True)
    shutil.copytree(PROJECT, work, ignore=shutil.ignore_patterns(".godot", "*.app"))
    toolchain = Path(os.environ["GDNC_TOOLCHAIN"])
    # The toolchain's Godot, which a library can be injected into; its version has no templates of its own installed.
    presets = work / "export_presets.cfg"
    template = Path.home() / "Library" / "Application Support" / "Godot" / "export_templates" / godot_version.full_version() / "macos.zip"
    presets.write_text(re.sub(r"(\[preset\.\d+\.options\]\n)", rf'\1\ncustom_template/release="{template}"\n', re.sub(r"custom_template/release=.*\n", "", presets.read_text())))
    try:
        injected = work / "unload.dylib"
        built = run(["xcrun", "clang", "-dynamiclib", "-arch", "arm64", "-o", str(injected), str(REPO / "tests" / "unload" / "unload.c")])
        if built.returncode != 0:
            raise CheckFailed(f"unload: building tests/unload failed\n{built.stderr}")
        import_project(work)
        exported = subprocess.run([str(toolchain / "gdnc"), "--headless", "--path", str(work), "--export-release", "macOS-gdnc", str(work / "Unload.app")],
                                  capture_output=True, text=True, timeout=1200, env=dict(os.environ, DYLD_INSERT_LIBRARIES=str(injected)))
        if exported.returncode != 0 or "GDNC: compiled scripts for" not in exported.stdout or "unload: closed" not in exported.stderr:
            raise CheckFailed(f"unload: the export ended with code {exported.returncode}\n{exported.stdout[-2000:]}\n{exported.stderr[-4000:]}")
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("PASS unload")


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


def check_apostrophe_path():
    """`gdnc build` into a folder named with an apostrophe and a space, and of a project in one, linked through a response file: zig's response files cannot hold an apostrophe."""
    folder = EXPORTS / "Sam's Game"
    project = EXPORTS / "Sam's Project"
    try:
        folder.mkdir(parents=True, exist_ok=True)
        library = folder / "libgame.dylib"
        built = gdnc_command(PROJECT, "build", "--toolchain", os.environ["GDNC_TOOLCHAIN"], "--target", "macos-arm64", "--config", "template_debug", str(library))
        if built.returncode != 0 or not library.exists():
            raise CheckFailed(f"apostrophe-path: the build failed (exit code {built.returncode})\n{built.stdout}\n{built.stderr}")
        # The project itself in such a folder, linked through a response file
        # (as a big project's link is): its objects are named from the project's
        # folder, so the file holds no apostrophe.
        shutil.rmtree(project, ignore_errors=True)
        shutil.copytree(PROJECT, project, ignore=shutil.ignore_patterns(".godot"))
        import_project(project)
        library = project / "libgame.dylib"
        built = subprocess.run([str(GDNC), "--headless", "--path", str(project), "--script", str(CLI), "--", "build", "--toolchain", os.environ["GDNC_TOOLCHAIN"],
                                "--target", "macos-arm64", "--config", "template_debug", str(library)],
                               capture_output=True, text=True, timeout=600, env=dict(os.environ, GDNC_TEST_LONGEST_COMMAND="1"))
        if built.returncode != 0 or not library.exists() or "through a response file" not in built.stdout:
            raise CheckFailed(f"apostrophe-path: the project's build failed or did not use a response file (exit code {built.returncode})\n{built.stdout}\n{built.stderr}")
    finally:
        shutil.rmtree(folder, ignore_errors=True)
        shutil.rmtree(project, ignore_errors=True)
    print("PASS apostrophe-path")


def check_warnings_as_errors():
    """A project treating GDScript warnings as errors: its release build compiles a script that breaks them, as a
    release game loads it (release templates raise no warnings); its debug build fails with Godot's error, as a debug
    game fails to load the script."""
    project = EXPORTS / "Strict"
    shutil.rmtree(project, ignore_errors=True)
    try:
        project.mkdir(parents=True)
        (project / "project.godot").write_text("config_version=5\n\n[debug]\n\ngdscript/warnings/untyped_declaration=2\n"
                                               "gdscript/warnings/inferred_declaration=2\n")
        (project / "tool.gd").write_text("extends RefCounted\n\n\nfunc total() -> int:\n\tvar sum := 0\n\tfor k in [1, 2]:\n\t\tsum += k\n\treturn sum\n")
        import_project(project)
        for config in ("template_release", "template_debug"):
            library = project / f"lib{config}.dylib"
            built = gdnc_command(project, "build", "--toolchain", os.environ["GDNC_TOOLCHAIN"], "--target", "macos-arm64", "--config", config, str(library))
            output = built.stdout + built.stderr
            if config == "template_release" and (built.returncode != 0 or not library.exists() or "SCRIPT ERROR" in output):
                raise CheckFailed(f"warnings-as-errors: the release build failed (exit code {built.returncode})\n{output[-3000:]}")
            if config == "template_debug" and (built.returncode == 0 or 'Variable "sum" has an implicitly inferred static type. (Warning treated as error.)' not in output):
                raise CheckFailed(f"warnings-as-errors: the debug build did not fail with Godot's error (exit code {built.returncode})\n{output[-3000:]}")
    finally:
        shutil.rmtree(project, ignore_errors=True)
    print("PASS warnings-as-errors")


EXCLUDING_PRESET = """\
[preset.{index}]

name="{name}"
platform="macOS"
runnable=true
export_filter="all_resources"
include_filter=""
exclude_filter="tools/*"
export_path=""

[preset.{index}.options]

binary_format/architecture="arm64"
application/bundle_identifier="org.gdnc.excluded"
codesign/codesign=1
notarization/notarization=0
gdnc/compile_scripts={compile}
"""
EXCLUDING_FILES = {
    "project.godot": 'config_version=5\n\n[application]\n\nrun/main_scene="res://main.tscn"\n\n[autoload]\n\nToolbox="*res://tools/toolbox.gd"\n\n'
                     "[rendering]\n\ntextures/vram_compression/import_etc2_astc=true\n",
    "main.tscn": '[gd_scene format=3]\n\n[ext_resource type="Script" path="res://main.gd" id="1"]\n\n[node name="Main" type="Node"]\nscript = ExtResource("1")\n',
    "main.gd": """extends Node


func _ready() -> void:
	print("gdnc/compiled=", ProjectSettings.get_setting("gdnc/compiled"), " version=", ProjectSettings.get_setting("gdnc/version"))
	print(ResourceLoader.exists("res://tools/helper.gd"), " ", ResourceLoader.exists("res://shipped.gd"))
	print(load("res://tools/helper.gd"))
	print(load("res://script_templates/shared.gd").new().value())
	var names := PackedStringArray()
	for entry: Dictionary in ProjectSettings.get_global_class_list():
		names.append(entry["class"])
	print(names)
	print(Shipped.new().value(), " ", get_node_or_null("/root/Toolbox"))
	get_tree().quit()
""",
    "shipped.gd": "class_name Shipped\nextends RefCounted\n\n\nfunc value() -> int:\n\treturn 7\n",
    "tools/helper.gd": "class_name Helper\nextends RefCounted\n\n\nfunc value() -> int:\n\treturn 1\n",
    "tools/toolbox.gd": "extends Node\n",
    "tools/broken.gd": "extends Node\n\nfunc broken(:\n",
    # Another project inside this one: the editor skips its folder, so no export ships it.
    "demo/project.godot": "config_version=5\n",
    "demo/broken.gd": "extends Node\n\nfunc broken(:\n",
    # A template for new scripts, which the editor fills in: never a script itself. The other is one, and ships.
    "script_templates/Node/basic.gd": "extends _BASE_\nclass_name _CLASS_\n\n\nfunc _ready() -> void:\n_TS_pass\n",
    "script_templates/shared.gd": "extends RefCounted\n\n\nfunc value() -> int:\n\treturn 5\n",
}


SAVE_LEFT_OUT_SCENE = """extends SceneTree


func _initialize() -> void:
	var script := GDScript.new()
	script.source_code = "extends Node\\n\\nfunc broken(:\\n"
	var node := Node.new()
	node.set_script(script)
	node.set_meta("helper", load("res://tools/helper.gd"))
	var scene := PackedScene.new()
	scene.pack(node)
	ResourceSaver.save(scene, "res://tools/broken_scene.scn")
	node.free()
	quit()
"""


def check_excluded_scripts():
    """Scripts an export preset leaves out, or in a folder the editor skips (another project's), are neither
    compiled nor in the game: a broken one does not fail the export, nor does a template for new scripts, loading one fails as in the interpreted export of the same preset, with the same output and errors,
    and a shipped script that needs one fails the export with the interpreter's error for it."""
    project = EXPORTS / "Excluding"
    shutil.rmtree(project, ignore_errors=True)
    try:
        for name, text in EXCLUDING_FILES.items():
            (project / name).parent.mkdir(parents=True, exist_ok=True)
            (project / name).write_text(text)
        # A binary scene the preset leaves out, with a built-in script and a reference to the left-out
        # tools/helper.gd: loading it while finding built-in scripts would put helper.gd in the cache,
        # where uses_helper.gd's preload below would find it.
        (project / "save_scene.gd").write_text(SAVE_LEFT_OUT_SCENE)
        run([GODOT, "--headless", "--path", str(project), "--script", "res://save_scene.gd"])
        (project / "save_scene.gd").unlink()
        if not (project / "tools" / "broken_scene.scn").exists():
            raise CheckFailed("excluded-scripts: could not save the left-out binary scene")
        shutil.copytree(PROJECT / "bin", project / "bin", ignore=shutil.ignore_patterns("*.dSYM"))
        (project / "export_presets.cfg").write_text(EXCLUDING_PRESET.format(index=0, name="Interpreted", compile="false")
                                                    + "\n" + EXCLUDING_PRESET.format(index=1, name="Compiled", compile="true"))
        import_project(project)
        version = release_notes.current_version()
        runs = {}
        for preset in ("Interpreted", "Compiled"):
            app = EXPORTS / f"Excluding{preset}.app"
            export(preset, app, project=project)
            result = run([str(app_binary(app)), "--headless"])
            # Each message with its indented lines. Compiled, a failed load() adds one engine message (docs/debugging.md,
            # "Engine messages"), and backtraces have their own heading (requirements.md §2.3).
            messages = []
            for line in result.stderr.replace("GDNC backtrace", "GDScript backtrace").splitlines():
                if line.startswith(" ") and messages:
                    messages[-1] += "\n" + line
                else:
                    messages.append(line)
            output = result.stdout.splitlines()[1:]
            compiled = "true" if preset == "Compiled" else "false"
            marker = f"gdnc/compiled={compiled} version={version}"
            if marker not in output:
                raise CheckFailed(f"{preset}: expected {marker} in the exported game\n{result.stdout}")
            output.remove(marker)
            runs[preset] = (output, [message for message in messages if not message.startswith("ERROR: Error loading resource:")])
        if runs["Compiled"] != runs["Interpreted"]:
            raise CheckFailed(f"excluded-scripts: the compiled export differs from the interpreted one\ninterpreted: {runs['Interpreted']}\ncompiled: {runs['Compiled']}")
        # Neither the left-out script nor its class name exists; the shipped one does (as Godot lists it, so does the template's).
        if not {"false true", "<Object#null>", '["_CLASS_", "Shipped"]', "5"} <= set(runs["Compiled"][0]):
            raise CheckFailed(f"excluded-scripts: a left-out script was found\n{runs['Compiled']}")
        # A shipped script that preloads one, and one that names one's class.
        (project / "uses_helper.gd").write_text('extends RefCounted\n\nconst HELPER = preload("res://tools/helper.gd")\n')
        (project / "uses_class.gd").write_text("extends RefCounted\n\n\nfunc make() -> Helper:\n\treturn null\n")
        import_project(project)
        app = EXPORTS / "ExcludingBroken.app"
        failed = run([GODOT, "--headless", "--path", str(project), "--export-debug", "Compiled", str(app)], timeout=600)
        output = failed.stdout + failed.stderr
        expected = ('res://uses_helper.gd:3: Preload file "res://tools/helper.gd" does not exist.', 'res://uses_class.gd:4: Could not find type "Helper" in the current scope.', "leaves out",
                    'SCRIPT ERROR: Parse Error: Preload file "res://tools/helper.gd" does not exist.')
        if failed.returncode == 0 or not all(text in output for text in expected):
            raise CheckFailed(f"excluded-scripts: the export of scripts needing left-out ones did not fail with the interpreter's errors (exit code {failed.returncode})\n{output[-3000:]}")
    finally:
        shutil.rmtree(project, ignore_errors=True)
        # What the failed export wrote before it failed.
        broken = EXPORTS / "ExcludingBroken.app"
        shutil.rmtree(broken, ignore_errors=True)
        broken.with_suffix(".command").unlink(missing_ok=True)
    print("PASS excluded-scripts")


def check_build_environment():
    """`gdnc build` with the C and zig toolchains' own variables set in the environment (a developer's own zig or
    clang setup): the build must not use them."""
    poisoned = EXPORTS / "poisoned"
    (poisoned / "include").mkdir(parents=True, exist_ok=True)
    (poisoned / "include" / "stdint.h").write_text("#error a header from CPATH\n")
    variables = {"ZIG_LIB_DIR": str(poisoned / "zig-lib"), "ZIG_LIBC": str(poisoned / "libc.txt"), "CPATH": str(poisoned / "include"),
                 "CPLUS_INCLUDE_PATH": str(poisoned / "include"), "LIBRARY_PATH": str(poisoned), "CCC_OVERRIDE_OPTIONS": "+-DGDNC_POISONED=1"}
    # Compiled again, not taken from the build cache, so that the compiles meet the variables too.
    shutil.rmtree(PROJECT / ".godot" / "gdnc" / "obj" / "macos-arm64-template_debug", ignore_errors=True)
    saved = {name: os.environ.get(name) for name in variables}
    os.environ.update(variables)
    try:
        library = poisoned / "libgame.dylib"
        built = gdnc_command(PROJECT, "build", "--toolchain", os.environ["GDNC_TOOLCHAIN"], "--target", "macos-arm64", "--config", "template_debug", str(library))
        written = library.exists()
    finally:
        for name, value in saved.items():
            if value is None:
                os.environ.pop(name, None)
            else:
                os.environ[name] = value
        shutil.rmtree(poisoned, ignore_errors=True)
    if built.returncode != 0 or not written:
        raise CheckFailed(f"build-environment: the build failed (exit code {built.returncode})\n{built.stdout}\n{built.stderr}")
    print("PASS build-environment")


def check_cut_write():
    """`gdnc emit-all` fails, naming the file, when one is cut short as it is written (a disk that fills up, a
    quota; here a limit on a file's size): the code left could still compile, without part of the game."""
    with tempfile.TemporaryDirectory() as folder:
        # 4 KB, in 512-byte blocks. Ignored, the signal of a write over the limit leaves it an ordinary error.
        emitted = run(["sh", "-c", 'trap "" XFSZ; ulimit -f 8; exec "$@"', "sh", str(GDNC), "--headless", "--path", str(PROJECT), "--script", str(CLI), "--", "emit-all", folder])
        if emitted.returncode == 0 or f"gdnc: cannot write {folder}" not in emitted.stderr:
            raise CheckFailed(f"cut-write: a file cut short was not reported (exit code {emitted.returncode})\n{emitted.stdout}\n{emitted.stderr}")
    print("PASS cut-write")


def check_build_lock():
    """`gdnc build` waits while another process holds the project's build lock, and takes over a lock whose process
    is gone (a killed build), also when another program has its id by now, and one a build killed while taking it
    over left with its id moved aside; it leaves no lock behind."""
    lock = PROJECT / ".godot" / "gdnc" / "build.lock"
    library = EXPORTS / "locked" / "libgame.dylib"
    library.parent.mkdir(parents=True, exist_ok=True)
    build = ["build", "--toolchain", os.environ["GDNC_TOOLCHAIN"], "--target", "macos-arm64", "--config", "template_debug", str(library)]
    # A running build, to the lock: a process named as the compiler.
    compiler = library.parent / GDNC.name
    compiler.unlink(missing_ok=True)
    compiler.symlink_to("/bin/sleep")

    def running(program, seconds):
        """The id of ``program`` sleeping ``seconds``. Not this process's child, which would stay a zombie (and run,
        to `kill -0`) until waited for."""
        return run(["sh", "-c", f"'{program}' {seconds} > /dev/null 2>&1 & echo $!"]).stdout.strip()

    def built(label, lock_files, waits):
        """Build with a lock holding ``lock_files`` (name: text) there; fail unless the build waited as ``waits`` says."""
        lock.mkdir(parents=True, exist_ok=True)
        for name, text in lock_files.items():
            (lock / name).write_text(text)
        result = gdnc_command(PROJECT, *build)
        left = sorted(path.name for path in lock.parent.glob("build.lock*"))
        if result.returncode != 0 or ("waiting for another build of this project to finish" in result.stdout) != waits or left:
            raise CheckFailed(f"build-lock: {label} (exit code {result.returncode}, left {left})\n{result.stdout}\n{result.stderr}")

    try:
        finished = subprocess.Popen(["true"])
        finished.wait()
        gone = str(finished.pid)
        built("a lock left by a finished process was not taken over", {"pid": gone}, waits=False)
        # Moved aside by a build killed while taking the lock over: of a gone process, then of one still building,
        # which is put back and waited for.
        built("a lock a killed build was taking over was not taken over", {f"pid.{gone}": gone}, waits=False)
        built("a lock a killed build was taking over from a running build was not given back", {f"pid.{gone}": running(compiler, 3)}, waits=True)
        built("the build did not wait for the lock's process", {"pid": running(compiler, 3)}, waits=True)
        # The id of a build long gone (the machine was switched off during it), given to another program since.
        built("the build waited for a program that is no build", {"pid": running("/bin/sleep", 10)}, waits=False)
    finally:
        shutil.rmtree(lock, ignore_errors=True)
        shutil.rmtree(library.parent, ignore_errors=True)
    print("PASS build-lock")


CLEAN_FILES = {
    "project.godot": 'config_version=5\n\n[application]\n\nrun/main_scene="res://main.tscn"\n\n[rendering]\n\ntextures/vram_compression/import_etc2_astc=true\n',
    "main.tscn": EXCLUDING_FILES["main.tscn"],
    "main.gd": 'extends Node\n\n\nfunc _ready() -> void:\n\tprint("clean")\n\tget_tree().quit()\n',
}


# A game that finds its scripts by listing a folder, as Dialogic finds its animations.
LISTING_FILES = {
    "project.godot": CLEAN_FILES["project.godot"],
    "main.tscn": EXCLUDING_FILES["main.tscn"],
    "main.gd": """extends Node


func _ready() -> void:
	print(DirAccess.get_files_at("res://effects"))
	print(ResourceLoader.list_directory("res://effects"))
	print(DirAccess.get_files_at("res://nothing"), " ", FileAccess.file_exists("res://nothing/empty.gd"), " ", ResourceLoader.exists("res://nothing/empty.gd"))
	var empty: Script = load("res://nothing/empty.gd")
	print(empty.can_instantiate(), " ", empty.new() != null)
	for file in DirAccess.get_files_at("res://effects"):
		if file.get_extension() in ["gd", "gdc"]:
			var path := "res://effects/" + file
			var script: Script = load(path)
			var made = script.new()
			print(script.resource_path, " ", script.get_global_name(), " ", made.title(), " ", made is Effect)
			print(made.get_script() == script, " ", load(path) == script, " ", load(path.get_basename() + ".gd") == script)
			mistake(made)
	for file in ["fade.gd", "fade.gdc", "fade.gd.remap", "none.gd", "none.gdc"]:
		print(file, " ", FileAccess.file_exists("res://effects/" + file), " ", ResourceLoader.exists("res://effects/" + file))
	print(Fade.new().title(), " ", Fade == load("res://effects/fade.gd"), " ", load("res://effects/fade.gd").resource_path)
	get_tree().quit()


# Its error names the file the value's script was loaded as.
func mistake(value) -> void:
	var other: Other = value
	print(other)
""",
    "effect.gd": "class_name Effect\nextends RefCounted\n\n\nfunc title() -> String:\n\treturn \"\"\n",
    "other.gd": "class_name Other\nextends RefCounted\n",
    "effects/fade.gd": "class_name Fade\nextends Effect\n\n\nfunc title() -> String:\n\treturn \"fade\"\n",
    "nothing/empty.gd": "",
    "effects/slide.gd": "extends Effect\n\n\nfunc title() -> String:\n\treturn \"slide\"\n",
}


def check_script_listing():
    """A game that lists its scripts' folder and loads what it finds does so compiled as interpreted, for each way a preset exports scripts (docs/exporting.md)."""
    project = EXPORTS / "Listing"
    shutil.rmtree(project, ignore_errors=True)
    try:
        for name, text in LISTING_FILES.items():
            (project / name).parent.mkdir(parents=True, exist_ok=True)
            (project / name).write_text(text)
        shutil.copytree(PROJECT / "bin", project / "bin", ignore=shutil.ignore_patterns("*.dSYM"))
        # EditorExportPreset's MODE_SCRIPT_TEXT and MODE_SCRIPT_BINARY_TOKENS_COMPRESSED (the default).
        presets = [(f"{name}{mode}", mode, compiled) for mode in (0, 2) for name, compiled in (("Interpreted", "false"), ("Compiled", "true"))]
        (project / "export_presets.cfg").write_text("\n".join(
            EXCLUDING_PRESET.format(index=i, name=name, compile=compiled).replace('export_path=""', f'export_path=""\nscript_export_mode={mode}') for i, (name, mode, compiled) in enumerate(presets)))
        import_project(project)
        output = {}
        for name, _, compiled in presets:
            app = EXPORTS / f"Listing{name}.app"
            export(name, app, project=project)
            if compiled == "true":
                expect_no_sources(next(app.glob("Contents/Resources/*.pck")))
            result = run([str(app_binary(app)), "--headless"])
            output[name] = result.stdout.splitlines()[1:] + result.stderr.replace("GDNC backtrace", "GDScript backtrace").splitlines()
        for mode in (0, 2):
            if output[f"Compiled{mode}"] != output[f"Interpreted{mode}"] or "fade" not in "".join(output[f"Compiled{mode}"]):
                raise CheckFailed("script-listing: the compiled export differs from the interpreted one\n" + "\n".join([f"script_export_mode={mode}", "interpreted:", *output[f"Interpreted{mode}"], "compiled:", *output[f"Compiled{mode}"]]))
    finally:
        shutil.rmtree(project, ignore_errors=True)
    print("PASS script-listing")


# A resource that leads back to itself, which Godot's export follows without end (a crash) when a plugin
# customizes resources: this one stops it at the hundredth time, and says so.
RING_FILES = {
    "project.godot": 'config_version=5\n\n[application]\n\nconfig/name="Ring"\nrun/main_scene="res://main.tscn"\n\n[rendering]\n\ntextures/vram_compression/import_etc2_astc=true\n',
    "ring.gd": """@tool
extends Resource

static var asked := 0

var next: Resource:
	get:
		asked += 1
		if asked == 100:
			print("ring: followed without end")
		return self if asked < 100 else null
""",
    "main.gd": """extends Node

@export var ring: Resource


func _ready() -> void:
	print("ring: ", ring.next == ring)
	get_tree().quit()
""",
    "main.tscn": """[gd_scene format=3]

[ext_resource type="Script" path="res://main.gd" id="1"]
[ext_resource type="Script" path="res://ring.gd" id="2"]

[sub_resource type="Resource" id="Resource_ring"]
script = ExtResource("2")

[node name="Main" type="Node"]
script = ExtResource("1")
ring = SubResource("Resource_ring")
""",
}


def check_resource_ring():
    """A project without built-in scripts, whose resource leads back to itself, exports compiled as it does without GDNC."""
    project = EXPORTS / "Ring"
    shutil.rmtree(project, ignore_errors=True)
    try:
        project.mkdir(parents=True)
        for name, text in RING_FILES.items():
            (project / name).write_text(text)
        shutil.copytree(PROJECT / "bin", project / "bin", ignore=shutil.ignore_patterns("*.dSYM"))
        (project / "export_presets.cfg").write_text(EXCLUDING_PRESET.format(index=0, name="Ring", compile="true"))
        import_project(project)
        app = EXPORTS / "RingCompiled.app"
        exported = export("Ring", app, project=project)
        if "followed without end" in exported.stdout:
            raise CheckFailed("resource-ring: the export followed a resource that leads back to itself, which crashes the editor")
        result = run([str(app_binary(app)), "--headless"])
        if "ring: true\n" not in result.stdout:
            raise CheckFailed(f"resource-ring: the exported game does not run\n{result.stdout}\n{result.stderr}")
        expect_clean("resource-ring", result)
    finally:
        shutil.rmtree(project, ignore_errors=True)
    print("PASS resource-ring")


DROPPED_FILES = {
    "project.godot": RING_FILES["project.godot"].replace("Ring", "Dropped"),
    "holder.tres": """[gd_resource type="Gradient" format=3]

[sub_resource type="GDScript" id="GDScript_empty"]

[resource]
offsets = PackedFloat32Array(0, 1)
script = SubResource("GDScript_empty")
""",
    "other_base.tres": """[gd_resource type="Gradient" format=3]

[sub_resource type="GDScript" id="GDScript_node"]
script/source = "extends Node
"

[resource]
offsets = PackedFloat32Array(0, 1)
script = SubResource("GDScript_node")
""",
    "main.gd": """extends Node

@export var empty: Gradient
@export var other_base: Gradient


func _ready() -> void:
	print("dropped: ", empty.get_script(), " ", empty.offsets, " ", other_base.get_script())
	for child in get_children():
		print(child.name, " ", child.get_script(), " ", child.has_method("hello") and child.hello())
	get_tree().quit()
""",
    "main.tscn": """[gd_scene format=3]

[ext_resource type="Script" path="res://main.gd" id="1"]
[ext_resource type="Gradient" path="res://holder.tres" id="2"]
[ext_resource type="Gradient" path="res://other_base.tres" id="3"]

[sub_resource type="GDScript" id="GDScript_empty"]

[sub_resource type="GDScript" id="GDScript_hello"]
script/source = "extends Node
func hello(): return true
"

[node name="Main" type="Node"]
script = ExtResource("1")
empty = ExtResource("2")
other_base = ExtResource("3")

[node name="Empty" type="Node2D" parent="."]
script = SubResource("GDScript_empty")

[node name="Hello" type="Node" parent="."]
script = SubResource("GDScript_hello")
""",
}


def check_empty_builtin_scripts():
    """A project with built-in scripts without a source, as the editor can leave behind, runs compiled, from source
    and exported, and prints what it does interpreted; so does one with a built-in script of another base class."""
    project = EXPORTS / "Dropped"
    shutil.rmtree(project, ignore_errors=True)

    def said(result):
        # Not the object IDs, nor the kind of script (docs/debugging.md).
        lines = [line for line in (result.stdout + result.stderr).splitlines() if line.startswith(("dropped:", "Empty", "Hello", "ERROR", "SCRIPT ERROR"))]
        return sorted(re.sub(r"<GD(NC)?Script#-?\d+>", "<script>", line) for line in lines)

    try:
        project.mkdir(parents=True)
        for name, text in DROPPED_FILES.items():
            (project / name).write_text(text)
        shutil.copytree(PROJECT / "bin", project / "bin", ignore=shutil.ignore_patterns("*.dSYM"))
        (project / "export_presets.cfg").write_text("".join(EXCLUDING_PRESET.format(index=i, name=name, compile=value) for i, (name, value) in enumerate((("Plain", "false"), ("Compiled", "true")))))
        import_project(project)
        games = {}
        for name in ("Plain", "Compiled"):
            app = EXPORTS / f"Dropped{name}.app"
            export(name, app, project=project)
            games[name] = said(run([str(app_binary(app)), "--headless"]))
        emit_all(project, EXPORTS / "DroppedEmit")
        build_bridge(EXPORTS / "DroppedEmit", project=project)
        games["from source, interpreted"] = said(run([GODOT, "--headless", "--path", str(project)]))
        games["from source, compiled"] = said(run([GODOT, "--headless", "--path", str(project), "--", "--gdnc"]))
        for one, other in (("Plain", "Compiled"), ("from source, interpreted", "from source, compiled")):
            if "Hello (res://main.tscn::GDScript_hello):<script> true" not in games[one] or games[one] != games[other]:
                raise CheckFailed(f"empty-builtin-scripts: {other} differs from {one}\n" + "\n".join(games[one]) + "\n---\n" + "\n".join(games[other]))
    finally:
        shutil.rmtree(project, ignore_errors=True)
        shutil.rmtree(EXPORTS / "DroppedEmit", ignore_errors=True)
    print("PASS empty-builtin-scripts")


def check_clean_export():
    """With Compile Scripts off and GDNC's folder excluded (docs/exporting.md, "A clean export"), the game ships
    the files the project would without GDNC and loads no library; compiling with the folder excluded fails."""
    listings = {}
    try:
        for name, with_gdnc in (("CleanPlain", False), ("CleanGdnc", True)):
            project = EXPORTS / name
            shutil.rmtree(project, ignore_errors=True)
            for file, text in CLEAN_FILES.items():
                (project / file).parent.mkdir(parents=True, exist_ok=True)
                (project / file).write_text(text)
            presets = EXCLUDING_PRESET.format(index=0, name="Clean", compile="false").replace('"tools/*"', '"bin/*"' if with_gdnc else '""')
            if with_gdnc:
                # bin/ holds the libraries the earlier exports left, which Godot would ship.
                shutil.copytree(PROJECT / "bin", project / "bin", ignore=shutil.ignore_patterns("*.dSYM"))
                presets += "\n" + EXCLUDING_PRESET.format(index=1, name="Excluded", compile="true").replace('"tools/*"', '"bin/*"')
            if not with_gdnc:
                presets = presets.replace("gdnc/compile_scripts=false\n", "")
            (project / "export_presets.cfg").write_text(presets)
            import_project(project)
            app = EXPORTS / f"{name}.app"
            export("Clean", app, project=project, release=True)
            listings[name] = (sorted(run([sys.executable, str(REPO / "tools" / "pck_ls.py"), str(next(app.glob("Contents/Resources/*.pck")))]).stdout.splitlines()),
                              sorted(path.name for path in app.glob("Contents/Frameworks/*")))
            result = run([str(app_binary(app)), "--headless"])
            if [line for line in result.stdout.splitlines()[1:] if line] != ["clean"]:
                raise CheckFailed(f"clean-export: {name} printed\n{result.stdout}")
            expect_clean(f"clean-export {name}", result)
            if with_gdnc:
                failed = run([GODOT, "--headless", "--path", str(project), "--export-release", "Excluded", str(EXPORTS / "CleanExcluded.app")], timeout=600)
                if failed.returncode == 0 or "leave out res://bin/gdnc.gdextension" not in failed.stdout + failed.stderr:
                    raise CheckFailed(f"clean-export: compiling with GDNC's folder excluded did not fail (exit code {failed.returncode})\n{(failed.stdout + failed.stderr)[-3000:]}")
        # The Compile Scripts option's note (the export dialog's), which Godot prints when it refuses an export for its
        # configuration (here, a texture format arm64 needs): shown while GDNC's folder is exported, gone once excluded.
        project = EXPORTS / "CleanGdnc"
        (project / "project.godot").write_text(CLEAN_FILES["project.godot"].replace("import_etc2_astc=true", "import_etc2_astc=false"))
        (project / "export_presets.cfg").write_text(EXCLUDING_PRESET.format(index=0, name="Clean", compile="false").replace('"tools/*"', '"bin/*"')
                                                    + "\n" + EXCLUDING_PRESET.format(index=1, name="Off", compile="false").replace('"tools/*"', '""'))
        for preset, shown in (("Off", True), ("Clean", False)):
            refused = run([GODOT, "--headless", "--path", str(project), "--export-release", preset, str(EXPORTS / "CleanExcluded.app")], timeout=600)
            output = refused.stdout + refused.stderr
            if "configuration errors" not in output or ("add bin/* to the Resources tab's exclude filters" in output) != shown:
                raise CheckFailed(f"clean-export: the {preset} preset's note was {'missing' if shown else 'shown'}\n{output[-3000:]}")
        if listings["CleanGdnc"] != listings["CleanPlain"]:
            raise CheckFailed(f"clean-export: the export differs from the project's without GDNC\nwithout: {listings['CleanPlain']}\nwith: {listings['CleanGdnc']}")
    finally:
        for name in ("CleanPlain", "CleanGdnc"):
            shutil.rmtree(EXPORTS / name, ignore_errors=True)
        for name in ("CleanPlain", "CleanGdnc", "CleanExcluded"):
            shutil.rmtree(EXPORTS / f"{name}.app", ignore_errors=True)
            (EXPORTS / f"{name}.command").unlink(missing_ok=True)
    print("PASS clean-export")


def check_export_libraries():
    """The addon's .gdextension names the editor's libraries only (tools/package_addon.py): a compiled export adds
    each export library's line at the end of its [libraries] section, as the test projects' .gdextension lists them,
    and changes nothing else; the next export leaves it alone; one that cannot write it fails, naming the lines."""
    project = EXPORTS / "AddonLibraries"
    app = EXPORTS / "AddonLibraries.app"
    extension = project / "addons" / "gdnc" / "gdnc.gdextension"
    try:
        shutil.rmtree(project, ignore_errors=True)
        for file, text in CLEAN_FILES.items():
            (project / file).parent.mkdir(parents=True, exist_ok=True)
            (project / file).write_text(text)
        (extension.parent / "bin").mkdir(parents=True)
        for role in ("editor", "editor_runtime"):
            shutil.copy2(PROJECT / "bin" / "libgdnc.macos.template_debug.dylib", extension.parent / "bin" / f"libgdnc.macos.{role}.dylib")
        shipped = package_addon.gdextension(package_toolchain.bridge_digest(), ".".join(godot_version.full_version().split(".")[:2]))
        extension.write_text(shipped)
        (project / "export_presets.cfg").write_text(EXCLUDING_PRESET.format(index=0, name="Addon", compile="true").replace('"tools/*"', '""'))
        import_project(project)
        export("Addon", app, project=project, release=True)
        result = run([str(app_binary(app)), "--headless"])
        if [line for line in result.stdout.splitlines()[1:] if line] != ["clean"]:
            raise CheckFailed(f"export-libraries: the game printed\n{result.stdout}\n{result.stderr}")
        expect_clean("export-libraries", result)
        updated = extension.read_text()
        added = [line for line in updated.splitlines() if line not in shipped.splitlines()]
        if [line for line in updated.splitlines() if line not in added] != shipped.splitlines():
            raise CheckFailed(f"export-libraries: the export changed more of the .gdextension than its export libraries\n{updated}")
        config = configparser.ConfigParser()
        config.optionxform = str
        config.read_string(updated)
        source = configparser.ConfigParser()
        source.optionxform = str
        source.read(package_addon.TEMPLATE_SOURCE)
        expected = {f"{key.split('.', 1)[0]}.template.{key.split('.', 1)[1]}": value.replace("res://bin/", package_addon.RES) for key, value in source["libraries"].items()}
        got = {key: value for key, value in config["libraries"].items() if ".template." in key}
        if got != expected or len(added) != len(expected):
            raise CheckFailed(f"export-libraries: the lines added are not the test projects' libraries\nadded: {added}\nexpected: {sorted(expected.items())}")
        export("Addon", app, project=project, release=True)
        if extension.read_text() != updated:
            raise CheckFailed("export-libraries: a second export changed the .gdextension")
        # Compile Scripts off for a build GDNC made no library for (only release was compiled): Godot's export
        # would fail on the debug library's line, so the export takes out the lines of libraries not there, and the
        # next compiled export that needs one puts them all back.
        (project / "export_presets.cfg").write_text(EXCLUDING_PRESET.format(index=0, name="Addon", compile="false").replace('"tools/*"', '""'))
        interpreted = run([GODOT, "--headless", "--path", str(project), "--export-debug", "Addon", str(app)], timeout=600)
        output = interpreted.stdout + interpreted.stderr
        if interpreted.returncode != 0 or "ERROR" in output:
            raise CheckFailed(f"export-libraries: an export with Compile Scripts off failed on a library never built (exit code {interpreted.returncode})\n{output[-3000:]}")
        result = run([str(app_binary(app)), "--headless"])
        if [line for line in result.stdout.splitlines()[1:] if line] != ["clean"]:
            raise CheckFailed(f"export-libraries: the interpreted game printed\n{result.stdout}\n{result.stderr}")
        kept = extension.read_text().splitlines()
        taken = [line for line in updated.splitlines() if line not in kept]
        release = next(line for line in added if line.startswith("macos.template.release ="))
        if release not in kept or not taken or any((project / line.split('"')[1].removeprefix("res://")).exists() for line in taken) or [line for line in kept if line not in updated.splitlines()]:
            raise CheckFailed(f"export-libraries: Compile Scripts off did not take out exactly the lines of libraries never built\n{extension.read_text()}")
        # A compiled export whose library's line was taken out (debug) adds every line missing.
        (project / "export_presets.cfg").write_text(EXCLUDING_PRESET.format(index=0, name="Addon", compile="true").replace('"tools/*"', '""'))
        export("Addon", app, project=project, release=False)
        if sorted(extension.read_text().splitlines()) != sorted(updated.splitlines()):  # At the end of the section again.
            raise CheckFailed(f"export-libraries: a compiled export did not put the export libraries back\n{extension.read_text()}")
        extension.write_text(shipped)
        # Read-only file and folder: Godot saves a file by replacing it, which a read-only file alone allows.
        extension.chmod(0o444)
        extension.parent.chmod(0o555)
        failed = run([GODOT, "--headless", "--path", str(project), "--export-release", "Addon", str(app)], timeout=600)
        output = failed.stdout + failed.stderr
        if failed.returncode == 0 or "cannot add the export libraries to res://addons/gdnc/gdnc.gdextension" not in output or 'macos.template.release = "' not in output:
            raise CheckFailed(f"export-libraries: an export that cannot write the .gdextension did not fail naming its lines (exit code {failed.returncode})\n{output[-3000:]}")
    finally:
        if extension.exists():
            extension.parent.chmod(0o755)
            extension.chmod(0o644)
        shutil.rmtree(project, ignore_errors=True)
        shutil.rmtree(app, ignore_errors=True)
        app.with_suffix(".command").unlink(missing_ok=True)
    print("PASS export-libraries")


def check_other_extension():
    """Methods of another GDExtension, built on godot-cpp, return their results without an error (issue #14), in debug and release."""
    source = REPO / "tests" / "projects" / "extension"
    work = REPO / "build" / "phase3-extension"
    shutil.rmtree(work, ignore_errors=True)
    shutil.copytree(source, work)
    # Against the godot-cpp library build_bridge() built, with its defines: scons would build all of it again.
    godot_cpp = REPO / "thirdparty" / "godot-cpp"
    built = run(["xcrun", "clang++", "-std=c++17", "-O1", "-dynamiclib", "-arch", "arm64", "-fno-exceptions", "-DMACOS_ENABLED", "-DUNIX_ENABLED", "-DTHREADS_ENABLED", "-DDEBUG_ENABLED",
                 *(f"-I{godot_cpp / folder}" for folder in ("include", "gen/include", "gdextension")), str(work / "src" / "other.cpp"),
                 str(godot_cpp / "bin" / "libgodot-cpp.macos.template_debug.arm64.a"), "-o", str(work / "bin" / "libother.dylib")], timeout=600)
    if built.returncode != 0:
        raise CheckFailed(f"extension: building it failed\n{built.stdout[-3000:]}\n{built.stderr[-3000:]}")
    toolchain = Path(os.environ["GDNC_TOOLCHAIN"])
    library = work / "bin" / zig_build.library_name("macos-arm64", "template_debug")
    try:
        # The compiler needs the extension's class. Listed here, not by a first import: Godot's editor
        # crashes on exit after finding an extension itself (4.8, also without GDNC).
        (work / ".godot").mkdir()
        (work / ".godot" / "extension_list.cfg").write_text("res://bin/gdnc.gdextension\nres://other.gdextension\n")
        import_project(work)
        runs = {}
        for config in ("template_debug", "template_release"):
            # As in phase6_check: the release build in the debug library's place.
            result = run([str(toolchain / "gdnc"), "--headless", "--path", str(work), "--script", str(toolchain / "gdnc_cli.gd"), "--", "build", "--target", "macos-arm64", "--config", config, str(library)], timeout=900)
            if "gdnc: built" not in result.stdout:
                raise CheckFailed(f"extension: gdnc build failed\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}")
            runs["interpreted"] = run([GODOT, "--headless", "--path", str(work)])
            runs[config] = run([GODOT, "--headless", "--path", str(work), "--", "--gdnc"])
    finally:
        shutil.rmtree(work, ignore_errors=True)
    expected = game_lines(runs["interpreted"].stdout)
    for label, result in runs.items():
        if game_lines(result.stdout) != expected or len(expected) != 6:
            raise CheckFailed(f"extension, {label}: printed {game_lines(result.stdout)}, not {expected}\n{result.stderr[-3000:]}")
        expect_clean(f"extension, {label}", result)
    print("PASS extension")


def main():
    try:
        check_interpreted()
        check_run_compiled()
        check_report()
        check_runs_no_game_code()
        check_compressed_scene()
        # The editor exporting loads the bridge check_run_compiled built,
        # which carries the export plugin.
        os.environ["GDNC_TOOLCHAIN"] = str(package(link_zig=True, targets=["macos-arm64"]))
        check_plugin_export(release=False)
        check_plugin_export(release=True)
        check_options_hidden()
        check_other_extension()
        check_unload()
        check_library_folder_kept()
        check_apostrophe_path()
        check_warnings_as_errors()
        check_excluded_scripts()
        check_script_listing()
        check_resource_ring()
        check_empty_builtin_scripts()
        check_clean_export()
        check_export_libraries()
        check_build_environment()
        check_cut_write()
        check_build_lock()
    except CheckFailed as failure:
        print(f"FAIL {failure}")
        return 1
    finally:
        remove_exports()
    return 0


if __name__ == "__main__":
    sys.exit(main())
