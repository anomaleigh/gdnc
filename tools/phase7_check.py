#!/usr/bin/env python3
"""End-to-end check for GDNC: every Godot export platform.

Works on a copy of tests/projects/phase3 in build/phase7, with the
development toolchain bundle (tools/package_toolchain.py --link-zig). Each
export goes through Godot's own export, the GDNC plugin compiling the
scripts. Checks:

- universal: `gdnc build --target macos-universal` writes one Mach-O file
  with an arm64 and an x86-64 slice, and symbol files for each; a universal
  macOS export (the real template) ships it and runs here (arm64; the
  x86-64 slice cannot run on this Mac without Rosetta 2, which is not
  installed).
- macos-x86_64: an x86-64 macOS export holds only x86-64 code: the game
  (Godot's template ships one binary per architecture, and the exporter
  picks it) and GDNC's library; it cannot run here.
- linux-32: Linux x86-32 and arm32 exports run in Docker (QEMU emulation),
  with the official templates.
- windows: Windows arm64 and x86-32 exports hold a DLL of that
  architecture and no sources (they cannot run here).
- android: `gdnc build` for each Android architecture writes a library of
  that architecture that needs only the system's libc, libm and libdl
  (Android exports need the Android SDK, so only the builds are checked).
- ios: an iOS export is an Xcode project that builds for devices and the
  simulator; the simulator app runs and prints the expected output.
- visionos: a visionOS export builds for devices, and its GDNC library
  holds a device and a simulator slice. Godot's visionOS template has no
  simulator engine library, and no visionOS simulator is installed, so it
  neither builds for nor runs in the simulator.
- web: exports with and without threads run in headless Chrome and print the
  expected output, debug and release, with no emsdk_env variables set (an
  editor started from the desktop has none), after one with an emsdk since
  moved, holding an older Python too. Without Extensions Support,
  and with no Emscripten or another version, an export fails saying so and
  leaves no library.
- templates: on every platform, an export to a template not built from the
  editor's Godot commit is refused, one whose template is gets past that.

Needs an emsdk with the Emscripten version Godot pins (EMSDK, or
build/web-spike/emsdk), Chrome, Godot's web_dlink templates
(tools/test_targets.py, Web), Docker, Xcode with its iOS simulator, and from Godot's export
templates, in build/templates/: ios.zip, visionos.zip, linux_debug.x86_32
and linux_debug.arm32; and an arm64 simulator engine library
(tools/build_ios_simulator_template.py): the official one is x86-64 only.

Usage:
    python3 tools/phase7_check.py [--skip-linux] [--skip-apple] [--only-web]
"""

import argparse
import json
import os
import plistlib
import re
import shutil
import struct
import subprocess
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import godot_version  # noqa: E402
import package_addon  # noqa: E402
import test_targets  # noqa: E402
import zig_build  # noqa: E402
from linux_check import ARCHITECTURES, RUN_TIMEOUT_SECONDS  # noqa: E402
from package_toolchain import package  # noqa: E402
from phase3_check import PROJECT as PHASE3, expect_clean  # noqa: E402
from phase6_check import gdnc_build  # noqa: E402
from spike1_check import EXPORTS, GODOT, CheckFailed, app_binary, expect_no_sources, expect_output, remove_exports, run, import_project  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
# What an export says when its game is linked into the web engine.
LINKED_LINE = "GDNC: the game's scripts are linked into the web engine"
WEB_TARGETS = tuple(target for target in zig_build.TARGETS if zig_build.is_web(target))
WORK = REPO / "build" / "phase7"
PROJECT = WORK / "phase3"
OUT = EXPORTS / "phase7"
LINUX = REPO / "build" / "linux"  # Where linux_check keeps the Linux Godot; mounted in Docker.
TEMPLATES = REPO / "build" / "templates"
ADDON_BIN = PROJECT / "addons" / "gdnc" / "bin"

# Mach-O CPU types (<mach/machine.h>) and LC_BUILD_VERSION platforms
# (<mach-o/loader.h>).
CPU_ARM64, CPU_X86_64 = 0x0100000C, 0x01000007
PLATFORMS = {"ios": 2, "ios-simulator": 7, "xros": 11, "xros-simulator": 12}
# ELF e_machine and PE machine values per architecture.
ELF_MACHINES = {"arm64": 183, "arm32": 40, "x86_64": 62, "x86_32": 3}
PE_MACHINES = {"arm64": 0xAA64, "x86_32": 0x14C}

PRESET = """
[preset.{index}]

name="{name}"
platform="{platform}"
runnable=false
export_filter="all_resources"
include_filter=""
exclude_filter=""
export_path=""

[preset.{index}.options]

{options}
"""


def presets():
    """export_presets.cfg for every platform the check exports."""
    entries = [
        ("macOS universal", "macOS", 'binary_format/architecture="universal"\napplication/bundle_identifier="org.gdnc.phase7"\ncodesign/codesign=1\nnotarization/notarization=0'),
        ("macOS x86_64", "macOS", 'binary_format/architecture="x86_64"\napplication/bundle_identifier="org.gdnc.phase7"\ncodesign/codesign=1\nnotarization/notarization=0'),
    ]
    for target in ("linux-x86_32", "linux-arm32"):
        arch = ARCHITECTURES[target][0]
        # The official template: a game run by the editor binary has no
        # "template" feature, so it would not load the addon's export library.
        template = TEMPLATES / f"linux_debug.{arch}"
        entries.append((f"Linux {arch}", "Linux", f'custom_template/debug="{template}"\ncustom_template/release="{template}"\nbinary_format/architecture="{arch}"'))
    for arch in ("arm64", "x86_32"):
        template = WORK / f"windows_template.{arch}.exe"
        entries.append((f"Windows {arch}", "Windows Desktop", f'custom_template/debug="{template}"\ncustom_template/release="{template}"\n'
                        f'binary_format/architecture="{arch}"\napplication/modify_resources=false\napplication/export_angle=2\napplication/export_d3d12=2'))
    # A team ID is required even for an Xcode project; nothing is signed. The
    # export also needs an app icon, which the project does not have.
    for name, template in (("iOS", test_targets.simulator_template()), ("visionOS", TEMPLATES / "visionos.zip")):
        entries.append((name, name, f'custom_template/debug="{template}"\ncustom_template/release="{template}"\n'
                        f'application/app_store_team_id="ABCDE12345"\napplication/bundle_identifier="org.gdnc.phase7"\napplication/export_project_only=true\n'
                        f'icons/icon_1024x1024="{WORK / "icon.png"}"'))
    for threads in (True, False):
        for extensions in (True, False):
            template = test_targets.WEB_TEMPLATES / f"web{'_dlink' if extensions else ''}{'' if threads else '_nothreads'}"
            entries.append((f"Web {'threads' if threads else 'nothreads'}{'' if extensions else ' plain'}", "Web",
                            f'custom_template/debug="{template}_debug.zip"\ncustom_template/release="{template}_release.zip"\n'
                            f'variant/extensions_support={str(extensions).lower()}\nvariant/thread_support={str(threads).lower()}\n'
                            f'vram_texture_compression/for_desktop=true\nhtml/export_icon=false\nhtml/custom_html_shell="{WORK / "shell.html"}"'))
    # Godot's own installed templates: a release export links the game into
    # the engine, whether or not Extensions Support is on.
    for mode, extensions in (("threads", True), ("nothreads", False)):
        entries.append((f"Web {mode} linked", "Web",
                        f'variant/extensions_support={str(extensions).lower()}\nvariant/thread_support={str(mode == "threads").lower()}\n'
                        f'vram_texture_compression/for_desktop=true\nhtml/export_icon=false\nhtml/custom_html_shell="{WORK / "shell.html"}"\n'
                        f'progressive_web_app/enabled={str(extensions).lower()}'))
    return "".join(PRESET.format(index=index, name=name, platform=platform, options=options)
                   for index, (name, platform, options) in enumerate(entries))


def setup(only_web=False):
    """The bundle, and the project copy with its presets and GDNC installed
    as the addon a release publishes (with ``only_web``, for this Mac's
    editor and web exports only)."""
    toolchain = package(link_zig=True, targets=["macos-arm64", *WEB_TARGETS] if only_web else list(zig_build.TARGETS))
    shutil.rmtree(WORK, ignore_errors=True)
    shutil.copytree(PHASE3, PROJECT, ignore=shutil.ignore_patterns("bin", "build", ".godot", "export_presets.cfg"))
    package_addon.build(toolchain, PROJECT, [("macos-arm64", "macos", None, ".dylib")] if only_web else package_addon.EDITOR_HOSTS)
    (WORK / "shell.html").write_text(test_targets.WEB_SHELL)
    for arch, triple in (("arm64", "aarch64-windows-gnu"), ("x86_32", "x86-windows-gnu")):
        test_targets.build_windows_template(triple, WORK / f"windows_template.{arch}.exe")
    test_targets.write_icon(WORK / "icon.png")
    (PROJECT / "export_presets.cfg").write_text(presets())
    import_project(PROJECT)
    return toolchain


def export(preset, path, toolchain, release=False):
    """Export ``preset`` to ``path`` with the plugin; fail unless it succeeds."""
    path.parent.mkdir(parents=True, exist_ok=True)
    result = subprocess.run([GODOT, "--headless", "--path", str(PROJECT), "--export-release" if release else "--export-debug", preset, str(path)],
                            capture_output=True, text=True, timeout=1800, env=dict(os.environ, GDNC_TOOLCHAIN=str(toolchain)))
    if result.returncode != 0 or "GDNC: compiled scripts for" not in result.stdout:
        raise CheckFailed(f"{preset}: export failed\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}")
    return result


def mach_o_slices(path):
    """[(cputype, platform)] of the Mach-O file at ``path``: one per slice of a universal file."""
    data = Path(path).read_bytes()
    if data[:4] == b"\xca\xfe\xba\xbe":
        count = int.from_bytes(data[4:8], "big")
        arches = [(int.from_bytes(data[8 + 20 * n + 8:8 + 20 * n + 12], "big"), int.from_bytes(data[8 + 20 * n + 12:8 + 20 * n + 16], "big")) for n in range(count)]
        return [mach_o_slices_of(data[offset:offset + size]) for offset, size in arches]
    return [mach_o_slices_of(data)]


def mach_o_slices_of(data):
    """(cputype, LC_BUILD_VERSION platform) of a thin 64-bit Mach-O image."""
    if int.from_bytes(data[:4], "little") != 0xFEEDFACF:
        raise CheckFailed("not a 64-bit Mach-O file")
    offset, platform = 32, None
    for _ in range(int.from_bytes(data[16:20], "little")):
        command = int.from_bytes(data[offset:offset + 4], "little")
        if command == 0x32:  # LC_BUILD_VERSION
            platform = int.from_bytes(data[offset + 8:offset + 12], "little")
        offset += int.from_bytes(data[offset + 4:offset + 8], "little")
    return int.from_bytes(data[4:8], "little"), platform


def check_universal(toolchain):
    """A universal library holds both slices, each with its symbol files; a universal export runs."""
    library = WORK / "built" / "libgdnc.macos.template_release.dylib"
    store = WORK / "symbols" / "universal"
    gdnc_build(toolchain, "macos-universal", "template_release", library, "--symbols", str(store))
    if sorted(cpu for cpu, _ in mach_o_slices(library)) != sorted([CPU_ARM64, CPU_X86_64]):
        raise CheckFailed(f"universal: {library.name} has slices {mach_o_slices(library)}")
    lipo = run(["lipo", "-archs", str(library)]).stdout.split()
    if sorted(lipo) != ["arm64", "x86_64"]:
        raise CheckFailed(f"universal: lipo reads {lipo}")
    for slice_target in ("macos-arm64", "macos-x86_64"):
        info = json.loads((store / slice_target / "functions.json").read_text())
        if info["target"] != slice_target or not info["functions"]:
            raise CheckFailed(f"universal: {slice_target}'s symbol files are wrong: {info['target']}, {len(info['functions'])} functions")
    app = OUT / "Universal.app"
    export("macOS universal", app, toolchain)
    shipped = next(app.glob("Contents/Frameworks/libgdnc*.dylib"))
    if sorted(run(["lipo", "-archs", str(shipped)]).stdout.split()) != ["arm64", "x86_64"]:
        raise CheckFailed(f"universal: the export ships {shipped.name} with {run(['lipo', '-archs', str(shipped)]).stdout.strip()}")
    expect_no_sources(next(app.glob("Contents/Resources/*.pck")))
    game = run([str(app_binary(app)), "--headless"])
    expect_output("universal", game, project=PROJECT)
    expect_clean("universal", game)
    print("PASS universal", flush=True)


def check_macos_x86_64(toolchain):
    """An x86-64 macOS export holds only x86-64 code and no sources."""
    app = OUT / "Intel.app"
    export("macOS x86_64", app, toolchain, release=True)
    for binary in (app_binary(app), next(app.glob("Contents/Frameworks/libgdnc*.dylib"))):
        archs = run(["lipo", "-archs", str(binary)]).stdout.split()
        if archs != ["x86_64"]:
            raise CheckFailed(f"macos x86_64: {binary.name} holds {archs}")
    expect_no_sources(next(app.glob("Contents/Resources/*.pck")))
    print("PASS macos x86_64", flush=True)


def elf_machine(path):
    data = Path(path).read_bytes()[:64]
    if data[:4] != b"\x7fELF":
        raise CheckFailed(f"{path} is not an ELF file")
    return data[4], int.from_bytes(data[18:20], "little")  # EI_CLASS (1: 32-bit, 2: 64-bit), e_machine


def check_linux_32(toolchain):
    """Linux x86-32 and arm32 exports run in containers."""
    for target in ("linux-x86_32", "linux-arm32"):
        arch, platform, images = ARCHITECTURES[target]
        directory = LINUX / f"phase7-{arch}"
        shutil.rmtree(directory, ignore_errors=True)
        export(f"Linux {arch}", directory / "game", toolchain)
        library = directory / "game.so"  # Named as the game is (shipped_library_name()).
        if not library.exists():
            raise CheckFailed(f"linux {arch}: no {library.name}: {sorted(p.name for p in directory.glob('*'))}")
        if elf_machine(library) != (1, ELF_MACHINES[arch]):
            raise CheckFailed(f"linux {arch}: {library.name} is ELF class/machine {elf_machine(library)}")
        expect_no_sources(directory / "game.pck")
        command = ["docker", "run", "--rm", "--platform", platform, "-v", f"{LINUX}:/w", images[-1],
                   f"/w/{directory.name}/game", "--headless"]  # Templates find game.pck beside them; they refuse --main-pack.
        try:
            game = subprocess.run(command, capture_output=True, text=True, timeout=RUN_TIMEOUT_SECONDS)
            expect_output(f"linux {arch}", game, project=PROJECT)
            expect_clean(f"linux {arch}", game)
        finally:
            shutil.rmtree(directory, ignore_errors=True)
        print(f"PASS linux {arch}", flush=True)


def pe_machine(path):
    data = Path(path).read_bytes()[:4096]
    pe = int.from_bytes(data[0x3C:0x40], "little")
    if data[:2] != b"MZ" or data[pe:pe + 4] != b"PE\0\0":
        raise CheckFailed(f"{path} is not a PE file")
    return int.from_bytes(data[pe + 4:pe + 6], "little")


def check_windows(toolchain):
    """Windows arm64 and x86-32 exports hold their architecture's DLL and no sources."""
    for arch in ("arm64", "x86_32"):
        directory = OUT / f"windows-{arch}"
        export(f"Windows {arch}", directory / "game.exe", toolchain, release=True)
        dll = directory / "game.dll"  # Named as the game is (shipped_library_name()).
        if not dll.exists() or pe_machine(dll) != PE_MACHINES[arch]:
            raise CheckFailed(f"windows {arch}: no {dll.name}, or not {arch}: {sorted(p.name for p in directory.glob('*'))}")
        expect_no_sources(directory / "game.pck")
        print(f"PASS windows {arch}", flush=True)


def dynamic_needed(path):
    """The DT_NEEDED libraries of the ELF shared library at ``path``."""
    data = Path(path).read_bytes()
    wide = data[4] == 2
    word = (lambda at: int.from_bytes(data[at:at + 8], "little")) if wide else (lambda at: int.from_bytes(data[at:at + 4], "little"))
    headers, size, count = word(0x28 if wide else 0x20), int.from_bytes(data[0x3A if wide else 0x2E:][:2], "little"), int.from_bytes(data[0x3C if wide else 0x30:][:2], "little")
    sections = [headers + size * n for n in range(count)]
    needed = []
    for header in sections:
        if int.from_bytes(data[header + 4:header + 8], "little") != 6:  # SHT_DYNAMIC
            continue
        link = int.from_bytes(data[header + (40 if wide else 24):][:4], "little")
        strings = word(sections[link] + (24 if wide else 16))
        offset, length = word(header + (24 if wide else 16)), word(header + (32 if wide else 20))
        entry = 16 if wide else 8
        for at in range(offset, offset + length, entry):
            tag, value = word(at), word(at + entry // 2)
            if tag == 0:
                break
            if tag == 1:  # DT_NEEDED
                needed.append(data[strings + value:data.index(b"\0", strings + value)].decode())
    return needed


def check_android(toolchain):
    """Android libraries of every architecture, needing nothing but the system's C library."""
    for arch in ("arm64", "arm32", "x86_64", "x86_32"):
        target = f"android-{arch}"
        library = WORK / "built" / zig_build.library_name(target, "template_release")
        gdnc_build(toolchain, target, "template_release", library, "--symbols", str(WORK / "symbols" / target))
        expected = (2 if arch in ("arm64", "x86_64") else 1, ELF_MACHINES[arch])
        if elf_machine(library) != expected:
            raise CheckFailed(f"android {arch}: {library.name} is ELF class/machine {elf_machine(library)}, expected {expected}")
        needed = dynamic_needed(library)
        if not needed or not set(needed) <= {"libc.so", "libm.so", "libdl.so"}:
            raise CheckFailed(f"android {arch}: {library.name} needs {needed}")
        # Android 15 and later load only 16 KB-aligned libraries on devices
        # with 16 KB pages.
        if min(load_alignments(library)) < 16384:
            raise CheckFailed(f"android {arch}: {library.name} has segments aligned to {sorted(set(load_alignments(library)))}, not 16 KB")
        print(f"PASS android {arch}", flush=True)


def load_alignments(path):
    """The alignment of each PT_LOAD segment of the ELF file at ``path``."""
    data = Path(path).read_bytes()
    wide = data[4] == 2
    phoff = struct.unpack_from("<Q" if wide else "<I", data, 0x20 if wide else 0x1C)[0]
    entry, count = struct.unpack_from("<HH", data, 0x36 if wide else 0x2A)
    return [struct.unpack_from("<Q" if wide else "<I", data, phoff + n * entry + (0x30 if wide else 0x1C))[0]
            for n in range(count) if struct.unpack_from("<I", data, phoff + n * entry)[0] == 1]


def check_xcframework(framework, platform):
    """The .xcframework at ``framework`` has a device and a simulator dylib of ``platform`` (ios, xros)."""
    info = plistlib.loads((framework / "Info.plist").read_bytes())
    found = {}
    for entry in info["AvailableLibraries"]:
        slices = mach_o_slices(framework / entry["LibraryIdentifier"] / entry["LibraryPath"])
        variant = "-simulator" if entry.get("SupportedPlatformVariant") == "simulator" else ""
        found[entry["LibraryIdentifier"]] = slices
        if slices != [(CPU_ARM64, PLATFORMS[platform + variant])]:
            raise CheckFailed(f"{framework.name}: {entry['LibraryIdentifier']} is {slices}")
    if sorted(found) != [f"{platform}-arm64", f"{platform}-arm64-simulator"]:
        raise CheckFailed(f"{framework.name}: slices {sorted(found)}")


def xcodebuild(project, sdk, derived):
    """Build the exported Xcode project for ``sdk``; return the built .app.
    Simulator builds are signed ad hoc (test_targets.SIMULATOR_SIGNING),
    device builds not at all (they cannot run here)."""
    signing = test_targets.SIMULATOR_SIGNING if sdk.endswith("simulator") else ["CODE_SIGNING_ALLOWED=NO"]
    built = subprocess.run(["xcodebuild", "-project", str(project), "-scheme", project.stem, "-sdk", sdk, "-configuration", "Debug",
                            "-derivedDataPath", str(derived), *signing, "build"], capture_output=True, text=True, timeout=1800)
    apps = list(derived.glob(f"Build/Products/Debug-{sdk}/*.app"))
    if built.returncode != 0 or not apps:
        raise CheckFailed(f"xcodebuild {project.name} for {sdk} failed\n{(built.stdout + built.stderr)[-4000:]}")
    return apps[0]


def check_apple_embedded(toolchain, name, platform, sdks, run_in_simulator):
    """An iOS or visionOS export: its library is a device-and-simulator
    .xcframework, the Xcode project builds for ``sdks``, and with
    ``run_in_simulator`` the simulator app runs."""
    directory = WORK / name
    shutil.rmtree(directory, ignore_errors=True)
    export(name, directory / "game.ipa", toolchain)
    check_xcframework(ADDON_BIN / f"libgdnc.{name.lower()}.template_debug.xcframework", platform)
    project = next(directory.glob("*.xcodeproj"))
    apps = {sdk: xcodebuild(project, sdk, directory / f"derived-{sdk}") for sdk in sdks}
    for app in apps.values():
        frameworks = list(app.glob("Frameworks/libgdnc*.framework"))
        if not frameworks:
            raise CheckFailed(f"{name}: {app.name} embeds no GDNC framework: {sorted(p.name for p in (app / 'Frameworks').glob('*'))}")
        expect_no_sources(next(app.glob("*.pck")))
    if run_in_simulator:
        device = None
        try:
            device = test_targets.test_device()
            run(["xcrun", "simctl", "install", device, str(apps["iphonesimulator"])])
            # Godot on iOS prints only to the device's log, and the app keeps
            # running after the game quits: read up to the last expected line.
            last = (PROJECT / "expected_output.txt").read_text().splitlines()[-1]
            try:
                lines, errors, code = test_targets.simulator_run(device, "org.gdnc.phase7", ["xcrun", "simctl", "launch", device, "org.gdnc.phase7", *test_targets.SIMULATOR_ARGS],
                                                         lambda lines: last in lines, 300)
            except subprocess.TimeoutExpired as timeout:
                raise CheckFailed(f"{name}: the game did not finish in the simulator in {timeout.timeout} s\n{timeout.output}\n{timeout.stderr}")
            # Godot's OpenGL renderer fails to compile one of its own shaders
            # in the simulator (test_targets.SHADER_SOURCE_LINE); that is the
            # engine's, not the game's.
            errors = [error for error in errors if "drivers/gles3/" not in error]
            game = subprocess.CompletedProcess([], code, "".join(line + "\n" for line in lines), "".join(error + "\n" for error in errors))
            expect_output(name, game, project=PROJECT)
            expect_clean(name, game)
        finally:
            if device:  # It stays booted for the next run (test_targets.test_device()).
                subprocess.run(["xcrun", "simctl", "uninstall", device, "org.gdnc.phase7"], capture_output=True)
    shutil.rmtree(directory, ignore_errors=True)
    print(f"PASS {name.lower()}", flush=True)


def web_environment(toolchain, **variables):
    """The environment of an editor started from the desktop: no emsdk variables, and no em++ on PATH."""
    env = {key: value for key, value in os.environ.items() if not key.startswith(("EMSDK", "EM_"))}
    env["PATH"] = os.pathsep.join(folder for folder in env["PATH"].split(os.pathsep) if not (Path(folder) / "em++").exists())
    return dict(env, GDNC_TOOLCHAIN=str(toolchain), **variables)


def export_linked(mode, folder, home, toolchain):
    """A release web export with Godot's own templates: the game in the
    engine itself, no library beside it, and the project left as it was."""
    out = folder / f"{mode}-linked" / "index.html"
    out.parent.mkdir(parents=True)
    before = (PROJECT / "export_presets.cfg").read_text()
    result = subprocess.run([GODOT, "--headless", "--path", str(PROJECT), "--export-release", f"Web {mode} linked", str(out)],
                            capture_output=True, text=True, timeout=1800, env=web_environment(toolchain, HOME=str(home)))
    shipped = sorted(path.name for path in out.parent.iterdir())
    if result.returncode != 0 or LINKED_LINE not in result.stdout or any(name.endswith(".wasm") and name != "index.wasm" for name in shipped):
        raise CheckFailed(f"web {mode} linked: the game is not linked into the engine; the export ships {shipped}\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}")
    # An installed web app waits for every file its worker lists.
    worker = out.parent / "index.service.worker.js"
    if worker.exists() and "side.wasm" in worker.read_text():
        raise CheckFailed(f"web {mode} linked: the service worker waits for a library the export does not ship")
    if (PROJECT / "export_presets.cfg").read_text() != before:
        raise CheckFailed(f"web {mode} linked: the export changed the project's export_presets.cfg")
    if (PROJECT / ".godot" / "gdnc" / "web_template.zip").exists():
        raise CheckFailed(f"web {mode} linked: the export left its engine in the project")
    expect_no_sources(out.with_suffix(".pck"))


def check_web_fallback(home, toolchain):
    """Beside another extension's web library, a release export ships GDNC's
    library too, with the engine that loads both."""
    other = PROJECT / "other"
    other.mkdir()
    (other / "other.wasm").write_bytes(b"\0asm\1\0\0\0")
    (other / "other.gdextension").write_text('[configuration]\n\nentry_symbol = "other_init"\ncompatibility_minimum = "4.1"\n\n[libraries]\n\nweb.release = "res://other/other.wasm"\n')
    listed = PROJECT / ".godot" / "extension_list.cfg"
    before = listed.read_text()
    listed.write_text(before.rstrip("\n") + "\nres://other/other.gdextension\n")
    out = OUT / "web-fallback" / "index.html"
    out.parent.mkdir(parents=True)
    try:
        result = subprocess.run([GODOT, "--headless", "--path", str(PROJECT), "--export-release", "Web threads linked", str(out)],
                                capture_output=True, text=True, timeout=1800, env=web_environment(toolchain, HOME=str(home)))
    finally:
        shutil.rmtree(other)
        listed.write_text(before)
    library = zig_build.library_name("web-threads", "template_release")
    shipped = sorted(path.name for path in out.parent.iterdir())
    if LINKED_LINE in result.stdout or not {library, "other.wasm", "index.side.wasm"} <= set(shipped):
        raise CheckFailed(f"web, another extension's library: the export ships {shipped}\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}")
    print("PASS web beside another extension's library", flush=True)


def check_web(toolchain):
    """Web exports run compiled in headless Chrome, and one that cannot work says why."""
    emsdk = Path(zig_build.emscripten()[-1]).parents[2]
    export_web = lambda preset, flag, path, env: subprocess.run([GODOT, "--headless", "--path", str(PROJECT), flag, preset, str(path)],
                                                                capture_output=True, text=True, timeout=1800, env=env)
    pages = test_targets.target("web", PROJECT)
    pages.work = OUT / "web"
    cases = [(mode, config) for mode in ("threads", "nothreads") for config in ("debug", "release")]
    # An editor whose settings, not its environment, name the emsdk.
    home = WORK / "home"
    data = home / "Library" / "Application Support" / "Godot"
    data.mkdir(parents=True)
    version = ".".join(godot_version.full_version().split(".")[:2])
    (data / f"editor_settings-{version}.tres").write_text(f'[gd_resource type="EditorSettings" format=3]\n\n[resource]\ngdnc/web/emscripten_path = "{emsdk}"\n')
    # ... and which has Godot's web templates installed.
    templates = data / "export_templates" / godot_version.full_version()
    templates.mkdir(parents=True)
    for template in test_targets.WEB_TEMPLATES.glob("web*.zip"):
        (templates / template.name).symlink_to(template)
    # An emsdk that then goes elsewhere, with the Python of an older release
    # in it too: the first case below builds with another, over its cache.
    moved = WORK / "moved-emsdk"
    subprocess.run(["cp", "-Rc", str(emsdk), str(moved)], check=True)
    old_python = moved / "python" / "3.9.2_64bit" / "bin" / "python3"
    old_python.parent.mkdir(parents=True)
    old_python.write_text("#!/bin/sh\nexit 1\n")
    old_python.chmod(0o755)
    out = OUT / "web-moved" / "index.html"
    out.parent.mkdir(parents=True)
    result = export_web("Web threads", "--export-debug", out, web_environment(toolchain, EMSDK=str(moved)))
    shutil.rmtree(moved)
    if result.returncode != 0 or "Couldn't open directory" in result.stdout + result.stderr:
        raise CheckFailed(f"web: the export with an emsdk of two Pythons failed, or printed errors\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}")
    for mode, config in cases:
        out = pages.work / f"{mode}-{config}" / "index.html"
        out.parent.mkdir(parents=True)
        result = export_web(f"Web {mode}", f"--export-{config}", out, web_environment(toolchain, **({"EMSDK": str(emsdk)} if mode == "threads" else {"HOME": str(home)})))
        if result.returncode != 0 or f"GDNC: compiled scripts for web-{mode}" not in result.stdout:
            raise CheckFailed(f"web {mode} {config}: export failed\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}")
        if not (out.parent / zig_build.library_name(f"web-{mode}", f"template_{config}")).exists():
            raise CheckFailed(f"web {mode} {config}: the export ships {sorted(path.name for path in out.parent.iterdir())}")
        expect_no_sources(out.with_suffix(".pck"))
    for mode in ("threads", "nothreads"):
        export_linked(mode, pages.work, home, toolchain)
        cases.append((mode, "linked"))
    check_web_fallback(home, toolchain)
    pages.browse()
    try:
        for mode, config in cases:
            label = f"web {mode} {config}"
            verbose = pages.load(label, pages.url(f"{mode}-{config}", ["--verbose"]))
            if "GDNC: bridge active" not in verbose.stdout:
                raise CheckFailed(f"{label}: the page does not run compiled\n{verbose.stdout[-2000:]}\n{verbose.stderr[-2000:]}")
            game = pages.load(label, pages.url(f"{mode}-{config}", []))
            # Godot's web builds introduce themselves before the game's first line.
            game.stdout = re.sub(r"(?m)^Build configuration: Emscripten .*\n", "", game.stdout, count=1)
            expect_output(label, game, project=PROJECT)
            expect_clean(label, game)
            print(f"PASS {label}", flush=True)
    finally:
        pages.stop()
        (PROJECT / "export_presets.cfg").write_text(presets())  # stop() removes the project's.
    # Another version: an em++.py that only reports it.
    other = WORK / "other-emsdk" / "upstream" / "emscripten"
    other.mkdir(parents=True)
    (other / "em++.py").write_text('print("emcc (Emscripten gcc/clang-like replacement + linker emulating GNU ld) 1.2.3 (0)")\n')
    version = zig_build.emscripten_version()
    refusals = [
        ("no extensions", "Web threads plain", {"EMSDK": str(emsdk)}, "needs Extensions Support"),
        ("no Emscripten", "Web threads", {}, f"need Emscripten {version}, the version Godot's web templates are built with, but none was found"),
        ("an empty emsdk", "Web threads", {"EMSDK": str(WORK)}, f"{WORK} (from the environment variable EMSDK) holds no Emscripten"),
        ("another version", "Web threads", {"EMSDK": str(other.parents[1])}, "(from the environment variable EMSDK) is version 1.2.3"),
    ]
    for label, preset, variables, message in refusals:
        out = OUT / "web-refused" / "index.html"
        out.parent.mkdir(parents=True, exist_ok=True)
        result = export_web(preset, "--export-debug", out, web_environment(toolchain, **variables))
        if result.returncode == 0 or message not in result.stderr:
            raise CheckFailed(f"web, {label}: expected a failed export saying \"{message}\", got exit code {result.returncode}\n{result.stdout[-2000:]}\n{result.stderr[-3000:]}")
    if (ADDON_BIN / zig_build.library_name("web-threads", "template_debug")).exists():
        raise CheckFailed("web: a refused export left the library of an earlier one")
    print("PASS web refusals", flush=True)


def check_templates():
    """An export is refused if its template, Godot's installed one or the
    preset's own, was not built from the editor's Godot commit. The templates
    are stand-ins, with and without the commit, and no toolchain is there, so
    an export whose template passes fails at that instead. Only packs are
    exported (release): no platform's SDK is needed."""
    home = WORK / "templates-home"
    installed = home / "Library" / "Application Support" / "Godot" / "export_templates" / godot_version.full_version()
    gradle = PROJECT / "gradle" / "build" / "libs" / "release" / "godot-lib.template_release.aar"
    own = WORK / "own template.exe"
    cases = [
        ("Linux", 'binary_format/architecture="arm64"', installed / "linux_release.arm64", None),
        ("Windows Desktop", 'binary_format/architecture="x86_64"', installed / "windows_release_x86_64.exe", None),
        ("Windows Desktop", f'binary_format/architecture="x86_64"\ncustom_template/release=" {own}"', own, None),
        ("macOS", 'binary_format/architecture="arm64"', installed / "macos.zip", "macos_template.app/Contents/MacOS/godot_macos_release.arm64"),
        ("iOS", "", installed / "ios.zip", "libgodot.ios.release.xcframework/ios-arm64/libgodot.a"),
        ("visionOS", "", installed / "visionos.zip", "libgodot.visionos.release.xcframework/xros-arm64/libgodot.a"),
        ("Android", "", installed / "android_release.apk", "lib/arm64-v8a/libgodot_android.so"),
        ("Android", 'gradle_build/use_gradle_build=true\ngradle_build/gradle_build_directory="res://gradle"', gradle, "jni/arm64-v8a/libgodot_android.so"),
        ("Web", "variant/extensions_support=true\nvariant/thread_support=true", installed / "web_dlink_release.zip", "godot.side.wasm"),
        ("Web", "variant/extensions_support=true\nvariant/thread_support=false", installed / "web_dlink_nothreads_release.zip", "godot.side.wasm"),
    ]
    (PROJECT / "export_presets.cfg").write_text("".join(PRESET.format(index=index, name=index, platform=platform, options=options)
                                                        for index, (platform, options, _, _) in enumerate(cases)))
    toolchain = WORK / "no-toolchain"
    refusal = "was not built from the same Godot commit as this editor"
    try:
        for index, (platform, _, template, member) in enumerate(cases):
            template.parent.mkdir(parents=True, exist_ok=True)
            # A template that is missing is Godot's to report.
            for state, commit in (("missing", None), ("another commit's", "0" * 40), ("right", godot_version.commit())):
                engine = b"\0" * 5000 + (commit or "").encode() + b"\0" * 5000
                if commit and member:
                    with zipfile.ZipFile(template, "w", zipfile.ZIP_DEFLATED) as archive:
                        archive.writestr("first.txt", "not the engine")
                        archive.writestr(member, engine)
                elif commit:
                    template.write_bytes(engine)
                result = subprocess.run([GODOT, "--headless", "--path", str(PROJECT), "--export-pack", str(index), str(WORK / "refused.pck")],
                                        capture_output=True, text=True, timeout=RUN_TIMEOUT_SECONDS, env=dict(os.environ, HOME=str(home), GDNC_TOOLCHAIN=str(toolchain)))
                label = f"templates: {platform}, {template.name} {state}"
                expected = f"{template.name} {refusal}" if state == "another commit's" else f"{toolchain} (from GDNC_TOOLCHAIN"
                if result.returncode == 0 or expected not in result.stderr or (refusal in result.stderr) != (state == "another commit's"):
                    raise CheckFailed(f"{label}: expected a failed export saying \"{expected}\", got exit code {result.returncode}\n{result.stdout[-2000:]}\n{result.stderr[-3000:]}")
            template.unlink()
    finally:
        (PROJECT / "export_presets.cfg").write_text(presets())
    print("PASS templates", flush=True)


def check_addon(editor_libraries):
    """Exports never touch the libraries the editor and the games it runs load
    (feature tags editor_hint, editor_runtime), and the project still plays
    interpreted from the editor with the addon's bridge loaded."""
    for path, data in editor_libraries.items():
        if path.read_bytes() != data:
            raise CheckFailed(f"addon: an export changed {path.name}")
    exports = sorted(path.name for path in ADDON_BIN.glob("libgdnc.*.template_*"))
    if not exports:
        raise CheckFailed("addon: the exports wrote no template libraries into the addon's bin/")
    verbose = run([GODOT, "--headless", "--path", str(PROJECT), "--verbose"])
    if "GDNC: bridge inactive" not in verbose.stdout:
        raise CheckFailed(f"addon: a game the editor runs did not load the addon's bridge\n{verbose.stdout[-2000:]}\n{verbose.stderr[-2000:]}")
    game = run([GODOT, "--headless", "--path", str(PROJECT)])
    expect_output("addon", game, project=PROJECT)
    expect_clean("addon", game)
    print("PASS addon", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--skip-linux", action="store_true", help="skip the Docker runs")
    parser.add_argument("--skip-apple", action="store_true", help="skip the iOS and visionOS exports")
    parser.add_argument("--only-web", action="store_true", help="only the web exports")
    args = parser.parse_args()
    try:
        toolchain = setup(args.only_web)
        check_templates()
        if args.only_web:
            check_web(toolchain)
            return 0
        editor_libraries = {path: path.read_bytes() for path in ADDON_BIN.glob("libgdnc.*.editor*")}
        check_universal(toolchain)
        check_macos_x86_64(toolchain)
        check_windows(toolchain)
        check_android(toolchain)
        check_web(toolchain)
        if not args.skip_linux:
            check_linux_32(toolchain)
        if not args.skip_apple:
            check_apple_embedded(toolchain, "iOS", "ios", ("iphonesimulator", "iphoneos"), run_in_simulator=True)
            # Godot's visionOS template has no simulator engine library (an
            # empty folder), and no visionOS simulator is installed: the
            # device build only. check_xcframework() still checks GDNC's
            # simulator slice.
            check_apple_embedded(toolchain, "visionOS", "xros", ("xros",), run_in_simulator=False)
        check_addon(editor_libraries)
    except CheckFailed as failure:
        print(f"FAIL {failure}")
        return 1
    finally:
        remove_exports(OUT)
        shutil.rmtree(WORK, ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
