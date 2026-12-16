#!/usr/bin/env python3
"""Package the GDNC addon: what a project installs (requirements.md §8.1).

    addons/gdnc/
        gdnc.gdextension     loads the bridge; see below
        bin/                 the bridge for each editor host, twice:
                             libgdnc.<platform>.editor...       loaded by the editor
                             libgdnc.<platform>.editor_runtime... loaded by a game
                             the editor runs; "Run Compiled" replaces it
        LICENSE, THIRD_PARTY_NOTICES.md

The .gdextension gives the editor, a game the editor runs and an export
each their own file, picked by Godot's feature tags (editor_hint,
editor_runtime, template), so an export or a failed build never touches
the library the editor has loaded. It names the editor's libraries only:
Godot's Asset Library refuses a .gdextension naming files its download
lacks. The first compiled export adds the export libraries' lines
(gdnc::add_export_libraries(), bridge/src/gdnc_toolchain.cpp), and
exports write those files (libgdnc.<platform>.template_debug...) into bin/
as they need them; the lookup is gdnc::library_path().

The bridge libraries are built with `gdnc build` from an empty project, so
the toolchain must hold the runtimes of every editor host (EDITOR_HOSTS).

Usage:
    python3 tools/package_addon.py [--toolchain DIR] [--zip]

--toolchain defaults to the development bundle (tools/package_toolchain.py).
Writes build/addon/addons/gdnc/; --zip also writes
build/addon/gdnc-addon-<Godot version>.zip.
"""

import argparse
import configparser
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import package_toolchain  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
OUT = REPO / "build" / "addon"
RES = "res://addons/gdnc/bin/"
# A test project's .gdextension, whose [configuration] the addon's copies.
TEMPLATE_SOURCE = REPO / "tests" / "projects" / "phase3" / "bin" / "gdnc.gdextension"
# Editor hosts with a published host pack (bridge/src/gdnc_toolchain.cpp,
# host_target()): (gdnc build target, platform, architecture or None, suffix).
EDITOR_HOSTS = [
    ("macos-universal", "macos", None, ".dylib"),
    ("linux-x86_64", "linux", "x86_64", ".so"),
    ("linux-arm64", "linux", "arm64", ".so"),
    ("windows-x86_64", "windows", "x86_64", ".dll"),
    ("windows-arm64", "windows", "arm64", ".dll"),
]


def file_name(platform, role, arch, suffix):
    return f"libgdnc.{platform}.{role}{'.' + arch if arch else ''}{suffix}"


def gdextension(bridge="", godot="4.8"):
    """The addon's .gdextension text; ``bridge`` is the BRIDGE digest of the
    toolchain that builds it (package_toolchain.bridge_digest()), ``godot``
    the Godot minor version it was built for ("4.8")."""
    source = configparser.ConfigParser()
    source.optionxform = str
    source.read(TEMPLATE_SOURCE)
    lines = [
        "; The GDNC addon (tools/package_addon.py). The editor, a game the editor",
        "; runs and an export each load their own library (feature tags",
        "; editor_hint, editor_runtime, template); the first compiled export adds",
        "; the export libraries' lines. The bridge stays inert unless the game is",
        "; a GDNC export or is run with `-- --gdnc`.",
        "",
        "[configuration]",
        "",
    ]
    # GDNC mirrors one Godot release, so other minor versions refuse the
    # addon with Godot's own message (any patch release of it loads).
    configuration = {**source["configuration"], "compatibility_minimum": f'"{godot}"', "compatibility_maximum": f'"{godot}"'}
    lines += [f"{key} = {value}" for key, value in configuration.items()]
    lines += ["", "[libraries]", ""]
    for _, platform, arch, suffix in EDITOR_HOSTS:
        tail = f".{arch}" if arch else ""
        for role in ("editor_hint", "editor_runtime"):
            name = file_name(platform, "editor" if role == "editor_hint" else role, arch, suffix)
            lines.append(f'{platform}.{role}{tail} = "{RES}{name}"')
    # Not read by Godot: the editor compares it with its toolchain's.
    lines += ["", "[gdnc]", "", f'bridge = "{bridge}"']
    return "\n".join(lines) + "\n"


def build(toolchain, out, hosts=EDITOR_HOSTS):
    """Write the addon folder to ``out``/addons/gdnc, with the libraries of ``hosts``."""
    addon = out / "addons" / "gdnc"
    shutil.rmtree(out / "addons", ignore_errors=True)
    (addon / "bin").mkdir(parents=True)
    bridge = toolchain / "BRIDGE"
    # The toolchain's VERSION starts with its Godot version ("4.8.rc2").
    godot = ".".join((toolchain / "VERSION").read_text().split(".")[:2])
    (addon / "gdnc.gdextension").write_text(gdextension(bridge.read_text().strip() if bridge.exists() else "", godot))
    shutil.copy2(REPO / "LICENSE", addon / "LICENSE")
    shutil.copy2(REPO / "THIRD_PARTY_NOTICES.md", addon / "THIRD_PARTY_NOTICES.md")
    gdnc = toolchain / ("gdnc.exe" if sys.platform == "win32" else "gdnc")
    with tempfile.TemporaryDirectory() as empty:
        (Path(empty) / "project.godot").write_text('config_version=5\n\n[application]\n\nconfig/name="gdnc-addon"\n')
        for target, platform, arch, suffix in hosts:
            library = addon / "bin" / file_name(platform, "editor", arch, suffix)
            result = subprocess.run([str(gdnc), "--headless", "--path", empty, "--script", str(toolchain / "gdnc_cli.gd"), "--",
                                     "build", "--toolchain", str(toolchain), "--target", target, "--config", "template_debug", str(library)],
                                    capture_output=True, text=True, timeout=1800)
            if "gdnc: built" not in result.stdout:
                sys.exit(f"package_addon: building the {target} bridge failed\n{result.stdout}\n{result.stderr}")
            shutil.copy2(library, addon / "bin" / file_name(platform, "editor_runtime", arch, suffix))
            print(f"bridge {target}")
    return addon


def self_test():
    text = gdextension("0123", "4.9")
    assert 'compatibility_minimum = "4.9"' in text and 'compatibility_maximum = "4.9"' in text
    assert text.endswith('[gdnc]\n\nbridge = "0123"\n')
    assert 'macos.editor_hint = "res://addons/gdnc/bin/libgdnc.macos.editor.dylib"' in text
    assert 'linux.editor_runtime.arm64 = "res://addons/gdnc/bin/libgdnc.linux.editor_runtime.arm64.so"' in text
    assert ".template." not in text, "the Asset Library refuses a .gdextension naming files the download lacks"
    assert 'entry_symbol = "gdnc_library_init"' in text
    # A web engine with GDNC linked in has no library to load (bridge/web_engine/gdnc_linked).
    assert 'exclude_tags = ["web_noextensions"]' in text
    assert "res://bin/" not in text
    # The addon zip is written inside the folder it zips, over an earlier one.
    with tempfile.TemporaryDirectory() as folder:
        out = Path(folder)
        (out / "addons" / "gdnc").mkdir(parents=True)
        (out / "addons" / "gdnc" / "gdnc.gdextension").write_text(text)
        archive = out / "gdnc-addon-test.zip"
        archive.write_text("")
        archive.with_name(archive.name + ".sha256").write_text("")
        package_toolchain.write_zip(out, archive)
        assert zipfile.ZipFile(archive).namelist() == ["addons/gdnc/gdnc.gdextension"]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--toolchain", type=Path)
    parser.add_argument("--zip", action="store_true")
    args = parser.parse_args()
    self_test()
    # The release builds the addon without the Godot submodule: the default
    # names the development bundle, which needs it, so only when asked for.
    toolchain = (args.toolchain or package_toolchain.OUT_ROOT / package_toolchain.bundle_name()).resolve()
    addon = build(toolchain, OUT)
    print(f"wrote {addon}")
    if args.zip:
        # The Godot version the toolchain was built for: its VERSION's first line.
        version = (toolchain / "VERSION").read_text().splitlines()[0]
        path = OUT / f"gdnc-addon-{version}.zip"
        # Zipped from build/addon/, so it unpacks as addons/gdnc/ into a project.
        package_toolchain.write_zip(OUT, path)
        print(f"wrote {path}")


if __name__ == "__main__":
    main()
