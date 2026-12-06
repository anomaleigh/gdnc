#!/usr/bin/env python3
"""End-to-end check for GDNC: one-click export.

Works on a copy of tests/projects/phase3 in build/phase5, with its own
export presets, and the development toolchain bundle
(tools/package_toolchain.py --link-zig). Checks:

- download: with no local toolchain, opening the editor downloads the
  bundle's zip from a local HTTP server in the background, checks its
  SHA-256 and unpacks it into the editor data folder, which here is a
  temporary HOME; closing the editor during a download stops it at once.
  An export then runs correctly and downloads nothing.
- failure: a script the compiler refuses fails the export: a non-zero exit
  code, the compiler's message, and no library left behind.
- linux: exports for Linux x86-64 and arm64 run in Docker and print the
  expected output (x86-64 through Rosetta for Linux).
- build-key: two exports compile in different per-build keys, and each
  game reports (with --verbose) the key fingerprint its export logged.
- windows: an export for Windows contains the x86-64 DLL and no sources.
  (It cannot be run here.)

Linux and Windows export templates are not installed; the Linux exports use
the official Linux Godot binary (tools/linux_check.py downloads it) as
their custom template. It runs an exported pack as a game, as the template
would. The Windows export uses an empty Windows program as its template,
since only its files are checked.

Usage:
    python3 tools/phase5_check.py [--skip-linux]
"""

import argparse
import functools
import hashlib
import http.server
import io
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import threading
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import zig_build  # noqa: E402
from linux_check import ARCHITECTURES, RUN_TIMEOUT_SECONDS, godot_binary  # noqa: E402
from package_toolchain import host_pack_name, package, runtime_pack_name, write_packs  # noqa: E402
from phase3_check import PROJECT as PHASE3, expect_clean  # noqa: E402
from spike1_check import EXPORTS, GODOT, CheckFailed, app_binary, expect_no_sources, expect_output, remove_exports, run, import_project  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
WORK = REPO / "build" / "phase5"
PROJECT = WORK / "phase3"
OUT = EXPORTS / "phase5"
# A served file that stalls (check_bad_downloads()), for longer than the
# plugin waits without progress (STALL_MSEC in bridge/src/gdnc_toolchain.cpp).
STALL = object()
STALL_SECONDS = 40
# A served file whose connection closes after a few bytes of its announced length.
CUT = object()
# A served file answered with a redirect to a path on the same server
# ("/moved/<name>"), as a relative reference.
MOVED = object()
LINUX = REPO / "build" / "linux"  # Where linux_check keeps the Linux Godot.
# The 32-bit Linux exports are tools/phase7_check.py's.
LINUX_TARGETS = ("linux-x86_64", "linux-arm64")

PRESETS = """\
[preset.0]

name="macOS"
platform="macOS"
runnable=true
export_filter="all_resources"
include_filter=""
exclude_filter=""
export_path=""

[preset.0.options]

binary_format/architecture="arm64"
application/bundle_identifier="org.gdnc.phase5"
codesign/codesign=1
notarization/notarization=0
{linux}
[preset.3]

name="Windows"
platform="Windows Desktop"
runnable=true
export_filter="all_resources"
include_filter=""
exclude_filter=""
export_path=""

[preset.3.options]

custom_template/debug="{windows_template}"
custom_template/release="{windows_template}"
binary_format/architecture="x86_64"
application/modify_resources=false
application/export_angle=2
application/export_d3d12=2
"""

LINUX_PRESET = """
[preset.{index}]

name="Linux {arch}"
platform="Linux"
runnable=false
export_filter="all_resources"
include_filter=""
exclude_filter=""
export_path=""

[preset.{index}.options]

custom_template/debug="{template}"
custom_template/release="{template}"
binary_format/architecture="{arch}"
"""


def setup(with_linux):
    """The bundle, and the project copy with its presets and an editor library carrying the plugin."""
    toolchain = package(link_zig=True, targets=list(zig_build.TARGETS))
    shutil.rmtree(WORK, ignore_errors=True)
    shutil.copytree(PHASE3, PROJECT, ignore=shutil.ignore_patterns("build", ".godot", "*.dylib", "*.dSYM", "export_presets.cfg"))
    linux = ""
    for index, target in enumerate(LINUX_TARGETS, start=1):
        template = godot_binary(target) if with_linux else Path("/nonexistent")
        linux += LINUX_PRESET.format(index=index, arch=ARCHITECTURES[target][0], template=template)
    # The exporter checks the template's architecture, so the placeholder is
    # a real (empty) x86-64 Windows program.
    placeholder = WORK / "windows_template.exe"
    (WORK / "empty.c").write_text("int main(void) { return 0; }\n")
    built = run(["zig", "cc", "-target", "x86_64-windows-gnu", str(WORK / "empty.c"), "-o", str(placeholder)])
    if built.returncode != 0:
        raise CheckFailed(f"setup: cannot build the Windows placeholder template\n{built.stderr}")
    (PROJECT / "export_presets.cfg").write_text(PRESETS.format(linux=linux, windows_template=placeholder))
    import_project(PROJECT)
    # The editor library: the bridge, built like any compiled library. In a
    # released addon it comes prebuilt.
    library = PROJECT / "bin" / zig_build.library_name("macos-arm64", "template_debug")
    result = run([str(toolchain / "gdnc"), "--headless", "--path", str(PROJECT), "--script", str(toolchain / "gdnc_cli.gd"), "--",
                  "build", "--target", "macos-arm64", "--config", "template_debug", str(library)], timeout=600)
    if "gdnc: built" not in result.stdout:
        raise CheckFailed(f"setup: gdnc build failed\n{result.stdout}\n{result.stderr}")
    return toolchain


def export(preset, path, env, release=False):
    """Export ``preset`` of the project copy to ``path``; return the CompletedProcess."""
    path.parent.mkdir(parents=True, exist_ok=True)
    mode = "--export-release" if release else "--export-debug"
    return subprocess.run([GODOT, "--headless", "--path", str(PROJECT), mode, preset, str(path)],
                          capture_output=True, text=True, timeout=1200, env=env)


def serve_packs(toolchain, served, release):
    """Write the host pack and the macOS and Windows runtime packs of
    ``toolchain`` into ``served``, as GDNC release ``release`` (its name goes
    into every VERSION, as a real release's digest would)."""
    folder = WORK / "packed"
    shutil.rmtree(folder, ignore_errors=True)
    shutil.copytree(toolchain, folder, symlinks=True, ignore=lambda directory, names: [name for name in names if Path(directory).name == "runtime" and name in zig_build.TARGETS and name not in ("macos-arm64", "windows-x86_64")])
    for version in [folder / "VERSION", *folder.glob("runtime/*/VERSION")]:
        version.write_text(version.read_text() + release + "\n")
    write_packs(folder, served)
    shutil.rmtree(folder)


def check_download(toolchain):
    """The plugin downloads, verifies and unpacks the packs an export needs
    into the editor data folder of a fresh HOME, and nothing more, following
    redirects (here relative ones); and never mixes packs from different
    releases."""
    served = WORK / "served"
    served.mkdir()
    serve_packs(toolchain, served, "release 1")
    fetched = []
    # Files served in place of the real ones (bytes, STALL: headers and a few
    # bytes, then silence for longer than the plugin waits, or CUT: headers
    # and a few bytes, then the connection closes).
    faults = {}

    class Handler(http.server.SimpleHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def do_GET(self):
            if self.path.startswith("/moved/"):
                self.path = self.path.removeprefix("/moved")  # A redirect's target: the file itself.
                super().do_GET()
                return
            name = self.path.lstrip("/")
            fetched.append(name)
            fault = faults.get(name)
            if fault is None:
                super().do_GET()
                return
            if fault is MOVED:
                self.send_response(302)
                self.send_header("Location", "/moved/" + name)
                self.end_headers()
                return
            partial = fault is STALL or fault is CUT
            self.send_response(200)
            self.send_header("Content-Length", str(1 << 20 if partial else len(fault)))
            self.end_headers()
            self.wfile.write(b"PK" if partial else fault)
            self.wfile.flush()
            if fault is STALL:
                time.sleep(STALL_SECONDS)
            self.close_connection = fault is CUT

    handler = functools.partial(Handler, directory=str(served))
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    home = Path(tempfile.mkdtemp(prefix="gdnc-home-"))
    try:
        data = home / "Library" / "Application Support" / "Godot"
        data.mkdir(parents=True)
        # The real export templates; everything else in this HOME is fresh.
        (data / "export_templates").symlink_to(Path.home() / "Library" / "Application Support" / "Godot" / "export_templates")
        env = {key: value for key, value in os.environ.items() if key != "GDNC_TOOLCHAIN"}
        env.update(HOME=str(home), GDNC_DOWNLOAD_URL=f"http://127.0.0.1:{server.server_port}")

        def expect_fetched(label, result, packs):
            zips = [path for path in fetched if path.endswith(".zip")]
            if result.returncode != 0 or zips != [pack + ".zip" for pack in packs]:
                raise CheckFailed(f"download: {label} fetched {zips}, expected {packs}\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}")
            fetched.clear()

        app = OUT / "Download.app"
        installed = data / "gdnc" / host_pack_name()
        check_bad_downloads(env, faults, data)
        check_closing_editor(env, faults, fetched, data)
        fetched.clear()
        # The host pack and its checksum redirect, relatively, to where they are.
        faults.update({host_pack_name() + ".zip": MOVED, host_pack_name() + ".zip.sha256": MOVED})
        opened = open_editor_until(env, "GDNC: installed " + runtime_pack_name("macos-arm64"))
        expect_fetched("opening the editor", opened, [host_pack_name(), runtime_pack_name("macos-arm64")])
        for step in ("downloading", "unpacking", "installed"):
            if f"GDNC: {step} " + runtime_pack_name("macos-arm64") not in opened.stdout.replace(f"downloading {env['GDNC_DOWNLOAD_URL']}/", "downloading "):
                raise CheckFailed(f"download: the editor did not report {step} the runtime pack\n{opened.stdout[-3000:]}")
        faults.clear()
        expect_fetched("the macOS export after opening the editor", export("macOS", app, env), [])
        if not (installed / "runtime" / "flags.json").exists() or not os.access(installed / "zig" / "zig", os.X_OK):
            raise CheckFailed("download: the host pack is not installed, or zig is not executable")
        if list(data.glob("gdnc/**/*.zip*")) or list(data.glob("gdnc/**/*.partial")):
            raise CheckFailed("download: the download left files behind")
        run_app("download", app)
        expect_fetched("the second macOS export", export("macOS", app, env), [])

        # A newer GDNC release for the same Godot version is published. The
        # Windows runtime it serves does not match the cached host pack, so
        # both are fetched again rather than mixed.
        serve_packs(toolchain, served, "release 2")
        result = export("Windows", OUT / "download-windows" / "game.exe", env, release=True)
        expect_fetched("the Windows export after a new release", result, [runtime_pack_name("windows-x86_64"), host_pack_name(), runtime_pack_name("windows-x86_64")])
        if not (installed / "VERSION").read_text().endswith("release 2\n") or (installed / "runtime" / "macos-arm64").exists():
            raise CheckFailed("download: the cache still holds release 1's packs")
        check_update(env, fetched, data, toolchain, served, expect_fetched)
    finally:
        server.shutdown()
        shutil.rmtree(home, ignore_errors=True)
    print("PASS download")


def check_update(env, fetched, data, toolchain, served, expect_fetched):
    """Opening the editor checks the cached packs against the published
    checksums: with nothing newer it downloads nothing; with a newer release
    it downloads the host pack and every cached runtime into gdnc/update/,
    and the next export switches the cache to them. An addon from another
    release than the toolchain is reported."""
    installed = data / "gdnc" / host_pack_name()
    update = data / "gdnc" / "update" / host_pack_name()
    extension = PROJECT / "bin" / "gdnc.gdextension"
    original = extension.read_text()
    try:
        # This machine's runtime (the Windows export left only Windows's), then nothing newer.
        opened = open_editor_until(env, "GDNC: no newer GDNC release", verbose=True)
        expect_fetched("opening the editor with release 2 cached", opened, [runtime_pack_name("macos-arm64")])
        if update.exists():
            raise CheckFailed(f"update: the editor found an update where there is none\n{opened.stdout[-3000:]}")
        fetched.clear()
        serve_packs(toolchain, served, "release 3")
        extension.write_text(original + '\n[gdnc]\n\nbridge = "from another release"\n')
        # The addon is checked last, against the update.
        opened = open_editor_until(env, "GDNC: this project's GDNC addon")
        zips = sorted(path for path in fetched if path.endswith(".zip"))
        if opened.returncode != 0 or zips != sorted(pack + ".zip" for pack in (host_pack_name(), runtime_pack_name("macos-arm64"), runtime_pack_name("windows-x86_64"))):
            raise CheckFailed(f"update: opening the editor fetched {zips}\n{opened.stdout[-3000:]}")
        fetched.clear()
        if not (installed / "VERSION").read_text().endswith("release 2\n") or not (update / "VERSION").read_text().endswith("release 3\n"):
            raise CheckFailed("update: the update was not kept apart from the cache until the next export")
        if "GDNC: the newer GDNC release is downloaded" not in opened.stdout:
            raise CheckFailed(f"update: the editor did not report the update\n{opened.stdout[-3000:]}")
        extension.write_text(original)
        result = export("macOS", OUT / "Update.app", env)
        expect_fetched("the export after an update", result, [])
        if "GDNC: now using the newer GDNC release" not in result.stdout or update.exists():
            raise CheckFailed(f"update: the export did not switch to the update\n{result.stdout[-3000:]}")
        for version in (installed / "VERSION", installed / "runtime" / "macos-arm64" / "VERSION", installed / "runtime" / "windows-x86_64" / "VERSION"):
            if not version.read_text().endswith("release 3\n"):
                raise CheckFailed(f"update: {version} is not release 3's")
        run_app("update", OUT / "Update.app")
    finally:
        extension.write_text(original)
    print("PASS update")


def open_editor_until(env, text, verbose=False):
    """Open the project in a headless editor (with ``verbose``, --verbose)
    until it prints ``text``, then kill it; return the editor's
    CompletedProcess (exit code 0 if ``text`` came in time)."""
    log = WORK / "editor.log"
    with log.open("w") as output:
        editor = subprocess.Popen([GODOT, "--headless", "--editor", "--path", str(PROJECT), *(["--verbose"] if verbose else [])], stdout=output, stderr=subprocess.STDOUT, env=env)
        try:
            deadline = time.monotonic() + 300
            while text not in log.read_text() and editor.poll() is None and time.monotonic() < deadline:
                time.sleep(0.2)
        finally:
            editor.kill()
            editor.wait()
    output = log.read_text()
    return subprocess.CompletedProcess(editor.args, 0 if text in output else 1, output, "")


def check_closing_editor(env, faults, fetched, data):
    """Closing the editor while it downloads in the background stops the
    download at once and leaves nothing behind."""
    host = host_pack_name() + ".zip"
    faults.clear()
    faults[host] = STALL
    fetched.clear()
    try:
        # A few seconds of frames; without the stop, the stalled download
        # would hold the editor open for STALL_MSEC.
        result = subprocess.run([GODOT, "--headless", "--editor", "--path", str(PROJECT), "--quit-after", "300"], capture_output=True, text=True, timeout=20, env=env)
    except subprocess.TimeoutExpired as expired:
        raise CheckFailed(f"closing editor: the editor did not close during a download\n{expired.stdout}") from None
    if host not in fetched:
        raise CheckFailed(f"closing editor: the editor did not download in the background (fetched {fetched})\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}")
    if list(data.glob("gdnc/**/*.zip*")) or list(data.glob("gdnc/**/*.partial")):
        raise CheckFailed("closing editor: the stopped download left files behind")
    faults.clear()
    print("PASS closing-editor")


def check_bad_downloads(env, faults, data):
    """A pack with a path leaving its folder, a pack whose checksum does not
    match, a server that stops sending, and a connection that closes early
    each fail the export, saying why, and leave nothing behind."""
    host = host_pack_name() + ".zip"
    unsafe = io.BytesIO()
    with zipfile.ZipFile(unsafe, "w") as archive:
        archive.writestr("../escaped.txt", "outside the pack")
    unsafe = unsafe.getvalue()
    cases = [
        ("unsafe path", {host: unsafe, host + ".sha256": hashlib.sha256(unsafe).hexdigest().encode()}, "unsafe path in toolchain archive"),
        ("checksum", {host + ".sha256": b"0" * 64}, "SHA-256 mismatch"),
        ("stall", {host: STALL}, "stalled"),
        ("cut off", {host: CUT}, "was cut off"),
    ]
    for label, served, message in cases:
        faults.clear()
        faults.update(served)
        # Release: a failed export removes its library, and the debug one is
        # the editor's own, which carries the plugin.
        result = export("macOS", OUT / "BadDownload.app", env, release=True)
        output = result.stdout + result.stderr
        if result.returncode == 0 or message not in output:
            raise CheckFailed(f"bad download ({label}): the export did not fail saying {message!r} (exit code {result.returncode})\n{output[-3000:]}")
        if list(data.rglob("escaped.txt")) or list(data.glob("gdnc/**/*.zip*")) or list(data.glob("gdnc/**/*.partial")):
            raise CheckFailed(f"bad download ({label}): files were left behind")
    faults.clear()
    print("PASS bad-downloads")


def check_missing_runtime(toolchain):
    """A local toolchain without a target's runtime, or with one from another
    release, fails that export and says so."""
    local = WORK / "local"
    (local / "runtime" / "windows-x86_64").mkdir(parents=True)
    for name in ("gdnc", "gdnc_cli.gd", "zig", "VERSION", "runtime/include", "runtime/flags.json"):
        (local / name).symlink_to(toolchain / name)
    env = dict(os.environ, GDNC_TOOLCHAIN=str(local))
    result = export("Windows", OUT / "missing-runtime" / "game.exe", env, release=True)
    if result.returncode == 0 or runtime_pack_name("windows-x86_64") + ".zip" not in result.stdout + result.stderr:
        raise CheckFailed(f"missing runtime: the export did not fail naming the pack (exit code {result.returncode})\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}")
    for config in zig_build.CONFIGS:
        (local / "runtime" / "windows-x86_64" / config).symlink_to(toolchain / "runtime" / "windows-x86_64" / config)
    (local / "runtime" / "windows-x86_64" / "VERSION").write_text("another release\n")
    result = export("Windows", OUT / "missing-runtime" / "game.exe", env, release=True)
    if result.returncode == 0 or "from a different GDNC release" not in result.stdout + result.stderr:
        raise CheckFailed(f"mismatched runtime: the export did not fail as it should (exit code {result.returncode})\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}")
    print("PASS missing-runtime")


def run_app(label, app):
    """Run the exported macOS app; it must print the expected output, cleanly."""
    expect_no_sources(next(app.glob("Contents/Resources/*.pck")))
    result = run([str(app_binary(app)), "--headless"])
    expect_output(label, result, project=PROJECT)
    expect_clean(label, result)


def check_failure(toolchain):
    """A script the compiler refuses fails the export and leaves no library."""
    broken = PROJECT / "broken.gd"
    broken.write_text("extends Node\n\n\nfunc _ready() -> void:\n\tvar script = load(\"res://not_in_the_project.gd\")\n\tprint(script)\n")
    try:
        env = dict(os.environ, GDNC_TOOLCHAIN=str(toolchain))
        result = export("macOS", OUT / "Broken.app", env, release=True)
        library = PROJECT / "bin" / zig_build.library_name("macos-arm64", "template_release")
        output = result.stdout + result.stderr
        if result.returncode == 0 or "res://broken.gd" not in output or library.exists():
            raise CheckFailed(f"failure: the export did not fail as it should (exit code {result.returncode}, library left: {library.exists()})\n{output[-3000:]}")
    finally:
        broken.unlink()
    print("PASS failure")


def check_linux(toolchain):
    """Linux exports for both architectures run in containers."""
    env = dict(os.environ, GDNC_TOOLCHAIN=str(toolchain))
    for target in LINUX_TARGETS:
        arch = ARCHITECTURES[target][0]
        directory = LINUX / f"phase5-{arch}"
        shutil.rmtree(directory, ignore_errors=True)
        result = export(f"Linux {arch}", directory / "game", env)
        if result.returncode != 0 or not (directory / zig_build.library_name(target, "template_debug")).exists():
            raise CheckFailed(f"linux {arch}: export failed\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}")
        expect_no_sources(directory / "game.pck")
        command = ["docker", "run", "--rm", "--platform", ARCHITECTURES[target][1], "-v", f"{LINUX}:/w", "ubuntu:26.04",
                   f"/w/{directory.name}/game", "--headless", "--main-pack", f"/w/{directory.name}/game.pck"]
        game = subprocess.run(command, capture_output=True, text=True, timeout=RUN_TIMEOUT_SECONDS)
        expect_output(f"linux {arch}", game, project=PROJECT)
        expect_clean(f"linux {arch}", game)
        print(f"PASS linux {arch}", flush=True)


def check_build_key(toolchain):
    """Each export compiles in a new key: the game reports the fingerprint its export logged."""
    env = dict(os.environ, GDNC_TOOLCHAIN=str(toolchain))
    fingerprints = []
    for name in ("KeyA.app", "KeyB.app"):
        app = OUT / name
        result = export("macOS", app, env)
        match = re.search(r"GDNC: compiling scripts for .*, build key ([0-9a-f]{8})", result.stdout)
        if result.returncode != 0 or match is None:
            raise CheckFailed(f"build key: export failed or logged no fingerprint\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}")
        game = run([str(app_binary(app)), "--headless", "--verbose"])
        if f"GDNC: build key {match.group(1)}" not in game.stdout:
            raise CheckFailed(f"build key: {name} does not carry the key its export made ({match.group(1)})\n{game.stdout[-3000:]}")
        fingerprints.append(match.group(1))
    if fingerprints[0] == fingerprints[1] or key_fingerprint(bytes(32)) in fingerprints:
        raise CheckFailed(f"build key: exports did not get fresh keys ({fingerprints})")
    print("PASS build-key")


def key_fingerprint(key):
    """gdnc::key_fingerprint() (bridge/src/class_info.h): the start of the SHA-256 of the key's hex form."""
    return hashlib.sha256(key.hex().encode()).hexdigest()[:8]


def check_windows(toolchain):
    """A Windows export holds the compiled x86-64 DLL and no sources."""
    env = dict(os.environ, GDNC_TOOLCHAIN=str(toolchain))
    directory = OUT / "windows"
    result = export("Windows", directory / "game.exe", env, release=True)
    dll = directory / zig_build.library_name("windows-x86_64", "template_release")
    if result.returncode != 0 or not dll.exists():
        raise CheckFailed(f"windows: export failed or has no DLL\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}\n{sorted(p.name for p in directory.glob('*'))}")
    header = dll.read_bytes()[:4096]
    pe = int.from_bytes(header[0x3C:0x40], "little")
    if header[:2] != b"MZ" or header[pe:pe + 4] != b"PE\0\0" or header[pe + 4:pe + 6] != b"\x64\x86":  # IMAGE_FILE_MACHINE_AMD64
        raise CheckFailed(f"windows: {dll.name} is not an x86-64 DLL")
    expect_no_sources(directory / "game.pck")
    print("PASS windows")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--skip-linux", action="store_true", help="skip the Docker runs")
    args = parser.parse_args()
    try:
        toolchain = setup(with_linux=not args.skip_linux)
        check_download(toolchain)
        check_missing_runtime(toolchain)
        check_failure(toolchain)
        check_build_key(toolchain)
        check_windows(toolchain)
        if not args.skip_linux:
            check_linux(toolchain)
    except CheckFailed as failure:
        print(f"FAIL {failure}")
        return 1
    finally:
        remove_exports(OUT)
        shutil.rmtree(WORK, ignore_errors=True)
        for copy in LINUX.glob("phase5-*"):
            shutil.rmtree(copy, ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
