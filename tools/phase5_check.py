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
- full disk: a download or unpack that runs out of space fails the export,
  saying so, and leaves nothing behind.
- in use: a cached toolchain that cannot be removed whole (a file held
  open on Windows; here a read-only folder) is set aside, so a newer
  release still replaces it, and what was left is removed once it can be.
- offline: with no connection, opening the editor warns and carries on,
  an export needing a pack fails naming it, and with the packs cached an
  export works.
- failure: a script the compiler refuses fails the export: a non-zero exit
  code, the compiler's message, and no library left behind.
- linux: exports for Linux x86-64 and arm64 ship the library as game.so,
  named after the export, run in Docker and print the expected output
  (x86-64 through Rosetta for Linux).
- build-key: two exports compile in different per-build keys, and each
  game reports (with --verbose) the key fingerprint its export logged.
- windows: an export for Windows contains the x86-64 DLL, named game.dll
  after the export, and no sources.
  (It cannot be run here.)
- stop-file: a build stopped mid-compile (the editor's Cancel) leaves no
  library, lock or broken object behind.
- cancel-by-key (--window only): Escape in the progress window cancels a Run
  Compiled that a click started;
- cancel: a compiler that does not stop after Cancel is ended, and the
  export fails as cancelled; the editor names itself as the compiler's
  --parent-pid.
- editor-gone: a compiler whose editor is killed mid-build ends at once
  with the compiles it started, leaving no library (issue #8).

Linux and Windows export templates are not installed; the Linux exports use
the official Linux Godot binary (tools/linux_check.py downloads it) as
their custom template. It runs an exported pack as a game, as the template
would. The Windows export uses a stand-in program as its template,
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
import socket
import subprocess
import sys
import tempfile
import time
import urllib.request
import threading
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import godot_version  # noqa: E402
import test_targets  # noqa: E402
import zig_build  # noqa: E402
from linux_check import ARCHITECTURES, RUN_TIMEOUT_SECONDS, godot_binary  # noqa: E402
from package_toolchain import host_pack_name, package, runtime_pack_name, write_packs, write_zip  # noqa: E402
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


def setup(with_linux, targets=zig_build.TARGETS):
    """The bundle, and the project copy with its presets and an editor library carrying the plugin."""
    toolchain = package(link_zig=True, targets=list(targets))
    shutil.rmtree(WORK, ignore_errors=True)
    shutil.copytree(PHASE3, PROJECT, ignore=shutil.ignore_patterns("build", ".godot", "*.dylib", "*.dSYM", "export_presets.cfg"))
    linux = ""
    for index, target in enumerate(LINUX_TARGETS, start=1):
        template = godot_binary(target) if with_linux else Path("/nonexistent")
        linux += LINUX_PRESET.format(index=index, arch=ARCHITECTURES[target][0], template=template)
    placeholder = WORK / "windows_template.exe"
    test_targets.build_windows_template("x86_64-windows-gnu", placeholder)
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
        check_full_disk(env, data, served)
        check_offline(env, data, cached=False)
        check_closing_editor(env, faults, fetched, data)
        check_closing_editor_unpacking(env, faults, fetched, data)
        check_proxy(env, fetched, data)
        fetched.clear()
        # The host pack and its checksum redirect, relatively, to where they are.
        faults.update({host_pack_name() + ".zip": MOVED, host_pack_name() + ".zip.sha256": MOVED})
        # Until its check for a newer release is done too: closing the editor
        # during it would leave its checksum file for the next check to remove.
        opened = open_editor_until(env, "GDNC: no newer GDNC release", verbose=True)
        expect_fetched("opening the editor", opened, [host_pack_name(), runtime_pack_name("macos-arm64")])
        expect_no_errors("download: opening the editor", opened.stdout)
        for step in ("downloading", "unpacking", "installed"):
            if f"GDNC: {step} " + runtime_pack_name("macos-arm64") not in opened.stdout.replace(f"downloading {env['GDNC_DOWNLOAD_URL']}/", "downloading "):
                raise CheckFailed(f"download: the editor did not report {step} the runtime pack\n{opened.stdout[-3000:]}")
        faults.clear()
        expect_fetched("the macOS export after opening the editor", export("macOS", app, env), [])
        if not (installed / "runtime" / "flags.json").exists() or not os.access(installed / "zig" / "zig", os.X_OK):
            raise CheckFailed("download: the host pack is not installed, or zig is not executable")
        left = list(data.glob("gdnc/**/*.zip*")) + list(data.glob("gdnc/**/*.partial"))
        if left:
            raise CheckFailed(f"download: the download left files behind: {sorted(str(path.relative_to(data)) for path in left)}")
        run_app("download", app)
        expect_fetched("the second macOS export", export("macOS", app, env), [])
        check_offline(env, data, cached=True)

        # A newer GDNC release for the same Godot version is published. The
        # Windows runtime it serves does not match the cached host pack, so
        # both are fetched again rather than mixed.
        serve_packs(toolchain, served, "release 2")
        result = export("Windows", OUT / "download-windows" / "game.exe", env, release=True)
        expect_fetched("the Windows export after a new release", result, [runtime_pack_name("windows-x86_64"), host_pack_name(), runtime_pack_name("windows-x86_64")])
        if not (installed / "VERSION").read_text().endswith("release 2\n") or (installed / "runtime" / "macos-arm64").exists():
            raise CheckFailed("download: the cache still holds release 1's packs")
        check_update(env, fetched, data, toolchain, served, expect_fetched)
        check_in_use(env, data, toolchain, served)
    finally:
        server.shutdown()
        shutil.rmtree(home, ignore_errors=True)
    print("PASS download")


def check_update(env, fetched, data, toolchain, served, expect_fetched):
    """Opening the editor checks the cached packs against the published
    checksums: with nothing newer it downloads nothing; with a newer release
    it downloads the host pack and every cached runtime into a staging
    folder of its own, moved to gdnc/update/ when complete (an old staging
    folder of another editor is removed), and the next export switches the
    cache to them. A waiting update is what later checks compare with: a
    release newer than it replaces it, so an editor that opens again before
    exporting still finds it. An addon from another
    release than the toolchain is reported, and updated when accepted
    (check_addon_update())."""
    installed = data / "gdnc" / host_pack_name()
    update = data / "gdnc" / "update" / host_pack_name()
    extension = PROJECT / "bin" / "gdnc.gdextension"
    original = extension.read_text()
    try:
        # This machine's runtime (the Windows export left only Windows's), then nothing newer.
        opened = open_editor_until(env, "GDNC: no newer GDNC release", verbose=True)
        expect_fetched("opening the editor with release 2 cached", opened, [runtime_pack_name("macos-arm64")])
        expect_no_errors("update: opening the editor", opened.stdout)
        if update.exists():
            raise CheckFailed(f"update: the editor found an update where there is none\n{opened.stdout[-3000:]}")
        fetched.clear()
        serve_packs(toolchain, served, "release 3")
        extension.write_text(original + '\n[gdnc]\n\nbridge = "from another release"\n')
        # Staging folders of other editors: one closed during its download
        # two days ago (removed, with its checksum file), one downloading now
        # (kept).
        stale = update.parent / (host_pack_name() + ".99999998")
        current = update.parent / (host_pack_name() + ".99999999")
        stale_checksum = update.parent / (host_pack_name() + ".99999998.zip.sha256")
        for folder in (stale, current):
            folder.mkdir(parents=True)
        stale_checksum.write_text("left by that editor\n")
        old = time.time() - 2 * 24 * 3600
        for path in (stale, stale_checksum):
            os.utime(path, (old, old))
        # The addon is checked last, against the update.
        opened = open_editor_until(env, "GDNC: a new version of the GDNC addon")
        staging = sorted(path.name for path in update.parent.glob(host_pack_name() + ".*"))
        shutil.rmtree(current)
        if staging != [current.name]:
            raise CheckFailed(f"update: the staging folders left are {staging}, not only the other editor's")
        zips = sorted(path for path in fetched if path.endswith(".zip"))
        if opened.returncode != 0 or zips != sorted(pack + ".zip" for pack in (host_pack_name(), runtime_pack_name("macos-arm64"), runtime_pack_name("windows-x86_64"))):
            raise CheckFailed(f"update: opening the editor fetched {zips}\n{opened.stdout[-3000:]}")
        fetched.clear()
        if not (installed / "VERSION").read_text().endswith("release 2\n") or not (update / "VERSION").read_text().endswith("release 3\n"):
            raise CheckFailed("update: the update was not kept apart from the cache until the next export")
        if "GDNC: the newer GDNC release is downloaded" not in opened.stdout:
            raise CheckFailed(f"update: the editor did not report the update\n{opened.stdout[-3000:]}")
        # Opened again before any export: nothing newer than the waiting
        # update is fetched; a newer release replaces it.
        fetched.clear()
        opened = open_editor_until(env, "GDNC: no newer GDNC release", verbose=True)
        if opened.returncode != 0 or [path for path in fetched if path.endswith(".zip")]:
            raise CheckFailed(f"update: with release 3 waiting, opening the editor fetched {sorted(fetched)}\n{opened.stdout[-3000:]}")
        serve_packs(toolchain, served, "release 3.1")
        opened = open_editor_until(env, "GDNC: the newer GDNC release is downloaded")
        if opened.returncode != 0 or not (update / "VERSION").read_text().endswith("release 3.1\n") or not (installed / "VERSION").read_text().endswith("release 2\n"):
            raise CheckFailed(f"update: release 3.1 did not replace the waiting release 3\n{opened.stdout[-3000:]}")
        fetched.clear()
        check_addon_update(env, served, extension, (update / "BRIDGE").read_text().strip())
        fetched.clear()
        extension.write_text(original)
        result = export("macOS", OUT / "Update.app", env)
        expect_fetched("the export after an update", result, [])
        if "GDNC: now using the newer GDNC release" not in result.stdout or update.exists():
            raise CheckFailed(f"update: the export did not switch to the update\n{result.stdout[-3000:]}")
        for version in (installed / "VERSION", installed / "runtime" / "macos-arm64" / "VERSION", installed / "runtime" / "windows-x86_64" / "VERSION"):
            if not version.read_text().endswith("release 3.1\n"):
                raise CheckFailed(f"update: {version} is not release 3.1's")
        run_app("update", OUT / "Update.app")
    finally:
        extension.write_text(original)
    print("PASS update")


def check_addon_update(env, served, extension, bridge):
    """An accepted addon update (GDNC_ACCEPT_ADDON_UPDATE=1 stands for the
    dialog's button) replaces the project's addon (here bin/) with the
    published one, checked to be from the toolchain's release, and leaves no
    file set aside; a published addon from another release changes
    nothing, and so does one that fails part way (a file it cannot write,
    in a read-only folder), with the folders it made removed. The editor's
    start removes a file set aside beside its replacement, and puts back
    one with none (an update whose rollback failed)."""
    outdated = extension.read_text()
    accept = dict(env, GDNC_ACCEPT_ADDON_UPDATE="1")
    folder = WORK / "addon"
    archive = served / f"gdnc-addon-{godot_version.full_version()}.zip"
    addon = extension.parent
    locked = addon / "locked"
    left_aside = {addon / "orphan.txt": "set aside, never put back\n", addon / "kept.txt": "the replacement\n"}
    try:
        shutil.rmtree(folder, ignore_errors=True)
        (folder / "addons" / "gdnc" / "fresh" / "deeper").mkdir(parents=True)
        (folder / "addons" / "gdnc" / "locked").mkdir(parents=True)
        (folder / "addons" / "gdnc" / "gdnc.gdextension").write_text(outdated.replace("from another release", bridge))
        (folder / "addons" / "gdnc" / "fresh" / "deeper" / "new.txt").write_text("new\n")
        (folder / "addons" / "gdnc" / "locked" / "new.txt").write_text("new\n")
        write_zip(folder, archive)
        locked.mkdir(exist_ok=True)
        locked.chmod(0o555)
        (addon / "orphan.txt.gdnc-replaced").write_text(left_aside[addon / "orphan.txt"])
        (addon / "kept.txt").write_text(left_aside[addon / "kept.txt"])
        (addon / "kept.txt.gdnc-replaced").write_text("the old copy\n")
        opened = open_editor_until(accept, "GDNC: could not update the addon")
        if opened.returncode != 0 or "Nothing was changed." not in opened.stdout:
            raise CheckFailed(f"addon update: a failed update was not reported as changing nothing\n{opened.stdout[-3000:]}")
        if extension.read_text() != outdated or (addon / "fresh").exists() or (locked / "new.txt").exists():
            raise CheckFailed(f"addon update: a failed update left {sorted(path.name for path in addon.rglob('*'))}")
        for path, text in left_aside.items():
            if not path.exists() or path.read_text() != text:
                raise CheckFailed(f"addon update: the editor's start did not leave {path.name} as '{text.strip()}'")
        left = [path.name for path in addon.iterdir() if path.name.endswith(".gdnc-replaced")]
        if left:
            raise CheckFailed(f"addon update: files set aside were left: {left}")
        locked.chmod(0o755)
        shutil.rmtree(locked)
        for path in left_aside:
            path.unlink()
        for published, expected in ((outdated, "GDNC: could not update the addon"), (outdated.replace("from another release", bridge), "GDNC: updated the addon")):
            shutil.rmtree(folder, ignore_errors=True)
            (folder / "addons" / "gdnc").mkdir(parents=True)
            (folder / "addons" / "gdnc" / "gdnc.gdextension").write_text(published)
            write_zip(folder, archive)
            opened = open_editor_until(accept, expected)
            if opened.returncode != 0:
                raise CheckFailed(f"addon update: the editor did not say '{expected}'\n{opened.stdout[-3000:]}")
            if extension.read_text() != (outdated if published == outdated else published):
                raise CheckFailed(f"addon update: after '{expected}', {extension} is not as it should be")
            left = [path.name for path in extension.parent.iterdir() if path.name.endswith(".gdnc-replaced")]
            if left:
                raise CheckFailed(f"addon update: files set aside were left: {left}")
    finally:
        if locked.exists():
            locked.chmod(0o755)
            shutil.rmtree(locked)
        for path in (*left_aside, addon / "orphan.txt.gdnc-replaced", addon / "kept.txt.gdnc-replaced"):
            path.unlink(missing_ok=True)
        shutil.rmtree(addon / "fresh", ignore_errors=True)
        shutil.rmtree(folder, ignore_errors=True)
        for path in (archive, archive.with_name(archive.name + ".sha256")):
            path.unlink(missing_ok=True)
    print("PASS addon update")


def expect_no_errors(label, output):
    """An editor or export that went as it should prints no engine errors."""
    errors = [line for line in output.splitlines() if line.startswith("ERROR:")]
    if errors:
        raise CheckFailed(f"{label}: printed errors\n" + "\n".join(errors[:10]))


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


def check_closing_editor_unpacking(env, faults, fetched, data):
    """Closing the editor while it unpacks a pack in the background stops the
    unpack at once too and leaves nothing behind: no pack installed, no
    half-unpacked folder, no download."""
    host = host_pack_name() + ".zip"
    # A pack of many small files, which takes far longer to unpack than the
    # editor stays open; unstopped, the editor would wait and install it.
    pack = io.BytesIO()
    with zipfile.ZipFile(pack, "w", zipfile.ZIP_STORED) as archive:
        for index in range(150_000):
            archive.writestr(f"many/{index // 1000}/{index}.txt", b"x")
    pack = pack.getvalue()
    faults.clear()
    faults.update({host: pack, host + ".sha256": hashlib.sha256(pack).hexdigest().encode()})
    fetched.clear()
    try:
        result = subprocess.run([GODOT, "--headless", "--editor", "--path", str(PROJECT), "--quit-after", "300"], capture_output=True, text=True, timeout=60, env=env)
    except subprocess.TimeoutExpired as expired:
        raise CheckFailed(f"closing editor while unpacking: the editor did not close\n{expired.stdout}") from None
    if host not in fetched or "GDNC: unpacking" not in result.stdout:
        raise CheckFailed(f"closing editor while unpacking: the editor did not unpack in the background (fetched {fetched})\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}")
    left = [path for path in (data / "gdnc").glob("*") if path.name.startswith(host_pack_name())] if (data / "gdnc").exists() else []
    if left:
        raise CheckFailed(f"closing editor while unpacking: the stopped unpack left {[path.name for path in left]}\n{result.stdout[-3000:]}")
    faults.clear()
    print("PASS closing-editor-unpacking")


def check_proxy(env, fetched, data):
    """With a proxy set in the editor settings (Network > HTTP Proxy), the
    editor downloads its packs through it, as Godot's asset library does."""
    proxied = []

    class Proxy(http.server.BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def do_GET(self):
            # A request to a proxy names the whole URL.
            proxied.append(self.path)
            with urllib.request.urlopen(self.path) as answer:
                body = answer.read()
                self.send_response(answer.status)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

    proxy = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Proxy)
    threading.Thread(target=proxy.serve_forever, daemon=True).start()
    settings = data / f"editor_settings-{godot_version.api_version()}.tres"
    settings.write_text('[gd_resource type="EditorSettings" format=3]\n\n[resource]\n'
                        f'network/http_proxy/host = "127.0.0.1"\nnetwork/http_proxy/port = {proxy.server_port}\n')
    fetched.clear()
    try:
        opened = open_editor_until(env, "GDNC: no newer GDNC release", verbose=True)
    finally:
        proxy.shutdown()
        settings.unlink(missing_ok=True)
        shutil.rmtree(data / "gdnc", ignore_errors=True)
    host = host_pack_name() + ".zip"
    if opened.returncode != 0 or not any(url.endswith("/" + host) for url in proxied) or host not in fetched:
        raise CheckFailed(f"proxy: the editor did not download through the proxy (proxied {proxied})\n{opened.stdout[-3000:]}")
    fetched.clear()
    print("PASS proxy")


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


def check_full_disk(env, data, served):
    """With the editor data's gdnc folder on a small disk: a download that
    does not fit, and a pack that fits but whose unpacked files do not, each
    fail the export saying the disk may be full, and leave nothing behind
    (a full disk can fail a write only when the file is closed)."""
    gdnc = data / "gdnc"
    host = served / (host_pack_name() + ".zip")
    cases = [
        ("download", 8 << 20, host_pack_name() + ".zip (is the disk full?)"),
        ("unpack", host.stat().st_size + (host.stat().st_size >> 2), ".partial/"),
    ]
    for label, size, message in cases:
        image = WORK / f"full-{label}.dmg"
        mount = WORK / f"full-{label}"
        mount.mkdir()
        made = run(["hdiutil", "create", "-size", f"{size // 1024}k", "-fs", "HFS+", "-volname", "GDNCFull", "-layout", "NONE", str(image)])
        attached = made.returncode == 0 and run(["hdiutil", "attach", "-nobrowse", "-noautoopen", "-noverify", "-mountpoint", str(mount), str(image)]).returncode == 0
        try:
            if not attached:
                raise CheckFailed(f"full disk ({label}): cannot make the disk image\n{made.stdout}{made.stderr}")
            shutil.rmtree(gdnc, ignore_errors=True)
            gdnc.symlink_to(mount)
            result = export("macOS", OUT / "FullDisk.app", env, release=True)
            output = result.stdout + result.stderr
            if result.returncode == 0 or "is the disk full?" not in output or message not in output:
                raise CheckFailed(f"full disk ({label}): the export did not fail saying the disk is full (exit code {result.returncode})\n{output[-3000:]}")
            if list(mount.glob("**/*.zip*")) or list(mount.glob("**/*.partial")):
                raise CheckFailed(f"full disk ({label}): files were left behind: {sorted(str(path) for path in mount.iterdir())}")
        finally:
            if gdnc.is_symlink():
                gdnc.unlink()
            if attached:
                run(["hdiutil", "detach", "-force", str(mount)])
            image.unlink(missing_ok=True)
            shutil.rmtree(mount, ignore_errors=True)
    print("PASS full-disk")


def check_in_use(env, data, toolchain, served):
    """A newer release replaces a cached toolchain even when part of it
    cannot be removed (a file held open on Windows; here a read-only
    folder): the whole folder is set aside first, so the export uses the new
    release, never a half-removed one, and the next export removes what was
    left once it can."""
    installed = data / "gdnc" / host_pack_name()
    serve_packs(toolchain, served, "release 4")
    opened = open_editor_until(env, "GDNC: the newer GDNC release is downloaded")
    if opened.returncode != 0:
        raise CheckFailed(f"in use: the editor did not download release 4\n{opened.stdout[-3000:]}")
    held = installed / "runtime" / "include"
    held.chmod(0o555)
    try:
        result = export("macOS", OUT / "InUse.app", env)
        if result.returncode != 0 or "GDNC: now using the newer GDNC release" not in result.stdout or not (installed / "VERSION").read_text().endswith("release 4\n"):
            raise CheckFailed(f"in use: the export did not switch to release 4\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}")
        left = list(installed.parent.glob(installed.name + ".old.*"))
        if len(left) != 1 or not (left[0] / "runtime" / "include").exists():
            raise CheckFailed(f"in use: the old release was not set aside whole beside the cache: {left}")
        run_app("in use", OUT / "InUse.app")
    finally:
        for folder in [held, *installed.parent.glob(installed.name + ".old.*/runtime/include")]:
            if folder.exists():
                folder.chmod(0o755)
    result = export("macOS", OUT / "InUse.app", env)
    if result.returncode != 0 or list(installed.parent.glob(installed.name + ".old.*")):
        raise CheckFailed(f"in use: the next export did not remove what was set aside\n{result.stdout[-3000:]}")
    print("PASS in-use")


def check_offline(env, data, cached):
    """With no connection (a port nothing listens on): opening the editor
    warns and carries on, an export that needs a pack fails naming it, and
    nothing is left behind; with the host pack and this machine's runtime
    cached, the update check gives up quietly and a macOS export works."""
    with socket.socket() as unused:
        unused.bind(("127.0.0.1", 0))
        port = unused.getsockname()[1]
    offline = dict(env, GDNC_DOWNLOAD_URL=f"http://127.0.0.1:{port}")
    expected = "could not check for a newer GDNC release: cannot connect" if cached else "could not download the toolchain in advance: could not download " + host_pack_name() + ".zip: cannot connect"
    opened = open_editor_until(offline, expected, verbose=True)
    if opened.returncode != 0:
        raise CheckFailed(f"offline: opening the editor did not say {expected!r}\n{opened.stdout[-3000:]}")
    if cached:
        result = export("macOS", OUT / "Offline.app", offline)
        if result.returncode != 0:
            raise CheckFailed(f"offline: the macOS export with everything cached failed\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}")
    pack = runtime_pack_name("windows-x86_64") if cached else host_pack_name()
    result = export("Windows", OUT / "offline-windows" / "game.exe", offline, release=True)
    output = result.stdout + result.stderr
    if result.returncode == 0 or f"could not download {pack}.zip: cannot connect" not in output:
        raise CheckFailed(f"offline: the Windows export did not fail naming {pack} (exit code {result.returncode})\n{output[-3000:]}")
    if list(data.glob("gdnc/**/*.zip*")) or list(data.glob("gdnc/**/*.partial")) or (data / "gdnc" / host_pack_name() / "runtime" / "windows-x86_64").exists():
        raise CheckFailed("offline: files were left behind")
    print("PASS offline" + (" (cached)" if cached else ""))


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
    # Two constants that may differ on the device, read in an order GDNC
    # cannot be certain of (tests/emit/unsupported/uncertain_constant.gd).
    broken.write_text("extends Node\n\nconst TURNED := Quaternion(Vector3(0, 2, 0), 0.5)\n\n\nfunc _ready() -> void:\n\tvar turns := {Quaternion(): Quaternion()}\n\tturns[Quaternion()] *= TURNED\n\tprint(turns)\n")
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


PRESS_RUN_COMPILED = """@tool
extends EditorPlugin
# For tools/phase5_check.py: presses GDNC's Run Compiled button once the
# editor is up, waits for the game it starts to end, then quits. First it
# changes main.gd in the script editor and leaves it unsaved: Run Compiled
# saves it, as Play does, before it compiles.


func _enter_tree() -> void:
	_press.call_deferred()


func _press() -> void:
	await get_tree().create_timer(1.0).timeout
	EditorInterface.edit_script(load("res://main.gd"))
	var code := EditorInterface.get_script_editor().get_current_editor().get_base_editor() as CodeEdit
	code.text = code.text.replace('print("main ready, gold "', 'print("main ready (unsaved edit), gold "')
	var button := _find(EditorInterface.get_base_control())
	if button == null:
		print("press-run-compiled: no Run Compiled button")
		get_tree().quit(1)
		return
	# Compiles (a headless editor does it before pressed returns), then
	# starts the game on the next frame.
	button.pressed.emit()
	await get_tree().create_timer(1.0).timeout
	while EditorInterface.is_playing_scene():
		await get_tree().create_timer(0.2).timeout
	get_tree().quit()


func _find(node: Node) -> Button:
	if node is Button and node.tooltip_text.begins_with("Run Compiled (GDNC)"):
		return node
	for child in node.get_children():
		var found := _find(child)
		if found != null:
			return found
	return null
"""


def check_run_compiled_button(toolchain, main_scene=True):
    """The editor's Run Compiled button runs the game compiled as the editor's
    Play button runs it (EditorRun, which prints the command under
    --verbose), connected to the editor's debugger, with the script edit
    left unsaved saved and compiled first. Without a main scene, where Play
    would ask for one and then run it interpreted, it says so and runs
    nothing."""
    plugin = PROJECT / "addons" / "press_run_compiled"
    settings = PROJECT / "project.godot"
    original = settings.read_text()
    main_script = PROJECT / "main.gd"
    original_main = main_script.read_text()
    plugin.mkdir(parents=True, exist_ok=True)
    (plugin / "plugin.cfg").write_text('[plugin]\n\nname="Press Run Compiled"\ndescription="For tools/phase5_check.py."\nauthor="GDNC"\nversion="1"\nscript="plugin.gd"\n')
    (plugin / "plugin.gd").write_text(PRESS_RUN_COMPILED)
    # The game the editor runs stays headless too (editor/run/main_run_args).
    changed = original.replace('enabled=PackedStringArray("res://addons/export_witness/plugin.cfg")',
                               'enabled=PackedStringArray("res://addons/export_witness/plugin.cfg", "res://addons/press_run_compiled/plugin.cfg")')
    if not main_scene:
        changed = re.sub(r'(?m)^run/main_scene="[^"]*"\n', "", changed, count=1)
        assert changed.count("run/main_scene") == 0, "the phase3 project has other main scene settings"
    settings.write_text(changed + '\n[editor]\n\nrun/main_run_args="--headless"\n')
    try:
        env = dict(os.environ, GDNC_TOOLCHAIN=str(toolchain))
        result = subprocess.run([GODOT, "--headless", "--editor", "--verbose", "--path", str(PROJECT)], capture_output=True, text=True, timeout=600, env=env)
    finally:
        settings.write_text(original)
        main_script.write_text(original_main)  # Saved with the edit.
        shutil.rmtree(plugin)
    output = result.stdout + result.stderr
    started = [line for line in output.splitlines() if line.startswith("Running: ")]
    if not main_scene:
        if started or "GDNC: compiling the project" in output or "GDNC: Run Compiled: the project has no main scene." not in output:
            raise CheckFailed(f"run-compiled-no-main-scene: Run Compiled did not refuse a project with no main scene (exit code {result.returncode})\n{output[-4000:]}")
        print("PASS run-compiled-no-main-scene")
        return
    expected = ("GDNC: running the project compiled.", "Remote Debugger: Connected!", "GDNC: bridge active", "main ready (unsaved edit), gold")
    if result.returncode != 0 or len(started) != 1 or "--remote-debug" not in started[0] or not all(text in output for text in expected):
        raise CheckFailed(f"run-compiled-button: the game did not run compiled under the editor's debugger (exit code {result.returncode})\n{output[-4000:]}")
    print("PASS run-compiled-button")


CANCEL_BY_KEY = """@tool
extends EditorPlugin
# For tools/phase5_check.py --window: clicks GDNC's Run Compiled button with
# an input event, as a person does, and presses Escape while it compiles.

var thread := Thread.new()


func _enter_tree() -> void:
	_click.call_deferred()


func _click() -> void:
	await get_tree().create_timer(2.0).timeout
	var button := _find(EditorInterface.get_base_control())
	thread.start(_escape)
	for down: bool in [true, false]:
		var click := InputEventMouseButton.new()
		click.button_index = MOUSE_BUTTON_LEFT
		click.position = button.get_global_rect().get_center()
		click.global_position = click.position
		click.pressed = down
		click.window_id = DisplayServer.MAIN_WINDOW_ID
		Input.parse_input_event(click)
	Input.flush_buffered_events()
	thread.wait_to_finish()
	await get_tree().create_timer(0.5).timeout
	get_tree().quit()


# The main thread is inside the click until the compile ends.
func _escape() -> void:
	OS.delay_msec(3000)
	print("cancel-by-key: Escape")
	for down: bool in [true, false]:
		var key := InputEventKey.new()
		key.keycode = KEY_ESCAPE
		key.pressed = down
		key.window_id = DisplayServer.MAIN_WINDOW_ID
		Input.parse_input_event(key)


func _find(node: Node) -> Button:
	if node is Button and node.tooltip_text.begins_with("Run Compiled (GDNC)"):
		return node
	for child in node.get_children():
		var found := _find(child)
		if found != null:
			return found
	return null
"""


def check_cancel_by_key(toolchain):
    """Escape in the progress window cancels a Run Compiled that a click
    started: Godot delivers no input event while it delivers another, so
    nothing pressed reached the window. It opens an editor window (--window):
    headless, the work has no window and nothing to cancel it. The button is
    read the same way, but from where the mouse is: try it by hand. `gdnc`
    is a stand-in that ends only when asked to."""
    waiting = WORK / "waiting"
    waiting.mkdir()
    for entry in toolchain.iterdir():
        if entry.name != "gdnc":
            (waiting / entry.name).symlink_to(entry)
    gdnc = waiting / "gdnc"
    gdnc.write_text(f"#!/bin/sh\nfor i in $(seq 300); do [ -e '{PROJECT}/.godot/gdnc/build.stop' ] && exit 1; sleep 0.1; done\nexit 2\n")
    gdnc.chmod(0o755)
    plugin = PROJECT / "addons" / "cancel_by_key"
    settings = PROJECT / "project.godot"
    original = settings.read_text()
    plugin.mkdir(parents=True, exist_ok=True)
    (plugin / "plugin.cfg").write_text('[plugin]\n\nname="Cancel by key"\ndescription="For tools/phase5_check.py."\nauthor="GDNC"\nversion="1"\nscript="plugin.gd"\n')
    (plugin / "plugin.gd").write_text(CANCEL_BY_KEY)
    settings.write_text(original.replace('enabled=PackedStringArray("res://addons/export_witness/plugin.cfg")',
                                         'enabled=PackedStringArray("res://addons/export_witness/plugin.cfg", "res://addons/cancel_by_key/plugin.cfg")'))
    try:
        result = subprocess.run([GODOT, "--editor", "--path", str(PROJECT)], capture_output=True, text=True, timeout=120, env=dict(os.environ, GDNC_TOOLCHAIN=str(waiting)))
    finally:
        settings.write_text(original)
        shutil.rmtree(plugin)
    output = result.stdout + result.stderr
    if "cancel-by-key: Escape" not in output or "GDNC: Run Compiled cancelled." not in output:
        raise CheckFailed(f"cancel-by-key: Escape did not cancel Run Compiled (exit code {result.returncode})\n{output[-3000:]}")
    print("PASS cancel-by-key")


def check_stop_file(toolchain):
    """`gdnc build --stop-file`, which the progress window's Cancel uses:
    the file made once compiling has begun stops the build, failing, with no
    library and no build lock left, and the objects it did compile whole, so
    the next build links from them."""
    obj = PROJECT / ".godot" / "gdnc" / "obj"
    shutil.rmtree(obj, ignore_errors=True)  # Everything compiles again.
    stop = WORK / "build.stop"
    stop.unlink(missing_ok=True)
    library = WORK / "stopped" / "libgdnc.macos.template_debug.dylib"
    command = [str(toolchain / "gdnc"), "--headless", "--path", str(PROJECT), "--script", str(toolchain / "gdnc_cli.gd"), "--",
               "build", "--target", "macos-arm64", "--config", "template_debug", "--stop-file", str(stop), str(library)]
    build = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    deadline = time.monotonic() + 300
    # The precompiled header comes first; the scripts compile after it.
    while build.poll() is None and not list(obj.rglob("*.pch")) and time.monotonic() < deadline:
        time.sleep(0.02)
    stop.touch()
    output = build.communicate(timeout=300)[0]
    stop.unlink(missing_ok=True)
    if build.returncode == 0 or "gdnc: stopped" not in output or library.exists() or (PROJECT / ".godot" / "gdnc" / "build.lock").exists():
        raise CheckFailed(f"stop-file: the build did not stop cleanly (exit code {build.returncode})\n{output[-3000:]}")
    again = run(command[:-3] + [str(library)], timeout=600)
    if "gdnc: built" not in again.stdout or not library.exists():
        raise CheckFailed(f"stop-file: the build after a stopped one failed\n{again.stdout[-3000:]}\n{again.stderr[-3000:]}")
    shutil.rmtree(library.parent)
    print("PASS stop-file")


def check_cancel(toolchain):
    """Cancel ends a compiler that does not stop (issue #7: one stuck at exit
    kept the export waiting, with Cancel doing nothing): the stop file
    first, then, after BUILD_KILL_MSEC (bridge/src/gdnc_toolchain.cpp), the
    process. Here `gdnc` is a stand-in that never ends, and
    GDNC_CANCEL_BUILD_AFTER_MSEC stands for the progress window's Cancel,
    which a headless export does not show."""
    hung = WORK / "hung"
    hung.mkdir()
    for entry in toolchain.iterdir():
        if entry.name != "gdnc":
            (hung / entry.name).symlink_to(entry)
    pid_file = hung / "pid"
    args_file = hung / "args"
    gdnc = hung / "gdnc"
    gdnc.write_text(f"#!/bin/sh\necho $$ > '{pid_file}'\necho $PPID \"$@\" > '{args_file}'\nexec sleep 600\n")
    gdnc.chmod(0o755)
    env = dict(os.environ, GDNC_TOOLCHAIN=str(hung), GDNC_CANCEL_BUILD_AFTER_MSEC="500")
    start = time.monotonic()
    result = export("macOS", OUT / "Cancelled.app", env, release=True)
    took = time.monotonic() - start
    output = result.stdout + result.stderr
    pid = int(pid_file.read_text()) if pid_file.exists() else None
    running = False
    if pid is not None:
        try:
            os.kill(pid, 0)
            running = True
            os.kill(pid, 9)
        except ProcessLookupError:
            pass
    if pid is None or running or result.returncode == 0 or "export failed: cancelled" not in output or took > 120:
        raise CheckFailed(f"cancel: the stuck compiler was not ended (started: {pid is not None}, still running: {running}, exit code {result.returncode}, {took:.0f} s)\n{output[-3000:]}")
    # Its parent is the editor, which must name itself (check_editor_gone()).
    parent, *arguments = args_file.read_text().split() if args_file.exists() else ["?"]
    if f"--parent-pid {parent}" not in " ".join(arguments):
        raise CheckFailed(f"cancel: the editor (pid {parent}) did not pass --parent-pid naming itself: {arguments}")
    print(f"PASS cancel ({took:.0f} s)")


def check_editor_gone(toolchain, parent_pid=True):
    """A compiler whose editor is killed mid-build ends at once, with the
    compiles it started (issue #8: compilers left running after the editor
    was killed held the addon's files). A stand-in editor starts `gdnc
    build --parent-pid` as the editor does (a session of its own, output
    to a file it cannot lose) and is killed once compiling has begun; the
    whole process group must be gone within seconds, with no library.
    parent_pid=False leaves the option out: the check must then fail, the
    build running on or finishing."""
    obj = PROJECT / ".godot" / "gdnc" / "obj"
    shutil.rmtree(obj, ignore_errors=True)  # A build long enough to kill.
    library = WORK / "orphan" / "libgdnc.macos.template_debug.dylib"
    log = WORK / "orphan.log"
    library.parent.mkdir(parents=True, exist_ok=True)
    command = [str(toolchain / "gdnc"), "--headless", "--path", str(PROJECT), "--script", str(toolchain / "gdnc_cli.gd"), "--",
               "build", "--target", "macos-arm64", "--config", "template_debug", str(library)]
    editor_code = (
        "import os, subprocess, sys, time\n"
        "command = sys.argv[3:]\n"
        "if sys.argv[2] == '1':\n"
        "    command[-1:-1] = ['--parent-pid', str(os.getpid())]\n"
        "with open(sys.argv[1], 'w') as log:\n"
        "    print(subprocess.Popen(command, stdout=log, stderr=subprocess.STDOUT, start_new_session=True).pid, flush=True)\n"
        "time.sleep(600)\n")
    editor = subprocess.Popen([sys.executable, "-I", "-c", editor_code, str(log), "1" if parent_pid else "0", *command],
                              stdout=subprocess.PIPE, text=True)
    compiler = int(editor.stdout.readline())
    deadline = time.monotonic() + 300
    # The precompiled header comes first; the scripts compile after it.
    while not list(obj.rglob("*.pch")) and time.monotonic() < deadline:
        time.sleep(0.02)

    def group_alive():
        try:
            os.killpg(compiler, 0)
            return True
        except ProcessLookupError:
            return False

    alive_before = group_alive()
    editor.kill()
    editor.wait()
    killed = time.monotonic()
    while group_alive() and time.monotonic() - killed < 300:
        time.sleep(0.05)
    took = time.monotonic() - killed
    if group_alive():
        os.killpg(compiler, 9)
    built = library.exists()
    shutil.rmtree(library.parent, ignore_errors=True)
    if not alive_before or took > 5 or built:
        raise CheckFailed(f"editor-gone: the compiler did not end with its editor (compiling when killed: {alive_before}, gone {took:.1f} s later, library built: {built})\n{log.read_text()[-3000:]}")
    print(f"PASS editor-gone ({took:.1f} s)")


def check_library_key(toolchain):
    """The export builds the library Godot's GDExtension export ships, picked
    from the .gdextension as Godot picks it: here a key GDNC's own .gdextension
    does not use, macos.template_release."""
    extension = PROJECT / "bin" / "gdnc.gdextension"
    original = extension.read_text()
    library = PROJECT / "bin" / "libgdnc.macos.keyed.dylib"
    extension.write_text(original.replace("macos.release = ", 'macos.template_release = "res://bin/libgdnc.macos.keyed.dylib"\nmacos.release.unused = '))
    try:
        env = dict(os.environ, GDNC_TOOLCHAIN=str(toolchain))
        result = export("macOS", OUT / "Keyed.app", env, release=True)
        if result.returncode != 0 or not library.exists() or not list((OUT / "Keyed.app").rglob(library.name)):
            raise CheckFailed(f"library-key: the export did not build and ship the library Godot picks (exit code {result.returncode})\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}")
    finally:
        extension.write_text(original)
        library.unlink(missing_ok=True)
    print("PASS library-key")


def check_linux(toolchain):
    """Linux exports for both architectures run in containers."""
    env = dict(os.environ, GDNC_TOOLCHAIN=str(toolchain))
    for target in LINUX_TARGETS:
        arch = ARCHITECTURES[target][0]
        directory = LINUX / f"phase5-{arch}"
        shutil.rmtree(directory, ignore_errors=True)
        result = export(f"Linux {arch}", directory / "game", env)
        if result.returncode != 0 or not (directory / "game.so").exists() or list(directory.glob("libgdnc*")):
            # The library ships under the export's name (issue #15), and the game below loads it.
            raise CheckFailed(f"linux {arch}: export failed or did not ship game.so\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}\n{sorted(p.name for p in directory.glob('*'))}")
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
    env.pop("GDNC_BUILD_KEY", None)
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


def linked_dlls(exe):
    """The DLLs in the import table of ``exe``, in lower case without `.dll`."""
    data = exe.read_bytes()

    def number(at, size=4):
        return int.from_bytes(data[at:at + size], "little")

    pe = number(0x3C)
    optional = pe + 24
    sections = [optional + number(pe + 20, 2) + 40 * i for i in range(number(pe + 6, 2))]

    def offset(address):
        return next(address - number(s + 12) + number(s + 20) for s in sections if 0 <= address - number(s + 12) < number(s + 16))

    names = set()
    # The import directory: after 112 bytes in a 64-bit header, 96 in a 32-bit one.
    entry = offset(number(optional + (112 if number(optional, 2) == 0x20B else 96) + 8))
    while name := number(entry + 12):
        start = offset(name)
        names.add(data[start:data.index(b"\0", start)].decode().lower().removesuffix(".dll"))
        entry += 20
    return sorted(names)


def check_windows(toolchain):
    """A Windows export holds the compiled x86-64 DLL and no sources."""
    env = dict(os.environ, GDNC_TOOLCHAIN=str(toolchain))
    directory = OUT / "windows"
    result = export("Windows", directory / "game.exe", env, release=True)
    dll = directory / "game.dll"  # Named after the export (issue #15).
    if result.returncode != 0 or not dll.exists() or list(directory.glob("libgdnc*")):
        raise CheckFailed(f"windows: export failed or has no DLL\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}\n{sorted(p.name for p in directory.glob('*'))}")
    header = dll.read_bytes()[:4096]
    pe = int.from_bytes(header[0x3C:0x40], "little")
    if header[:2] != b"MZ" or header[pe:pe + 4] != b"PE\0\0" or header[pe + 4:pe + 6] != b"\x64\x86":  # IMAGE_FILE_MACHINE_AMD64
        raise CheckFailed(f"windows: {dll.name} is not an x86-64 DLL")
    expect_no_sources(directory / "game.pck")
    # Not named as a DLL the template links: Windows could load it instead.
    listed = (REPO / "bridge" / "src" / "gdnc_export_build.cpp").read_text().split("WINDOWS_LIBRARIES[] = {")[1].split("};")[0]
    # The official templates (docs/UPGRADING.md, step 7): this export's is a stand-in.
    templates = [path for path in (REPO / "build" / "templates").glob("windows_*.exe") if "console" not in path.name]
    if not templates:
        raise CheckFailed("windows: no Windows export templates in build/templates/ (docs/UPGRADING.md, step 7)")
    linked = {name for path in templates for name in linked_dlls(path)}
    missing = sorted(name for name in linked if not name.startswith("api-ms-") and f'"{name}"' not in listed)
    if missing:
        raise CheckFailed(f"windows: the template links DLLs missing from WINDOWS_LIBRARIES (gdnc_export_build.cpp): {missing}")
    directory = OUT / "windows-system-name"
    result = export("Windows", directory / "HID.exe", env, release=True)
    if result.returncode != 0 or list(directory.glob("[Hh][Ii][Dd].dll")) or not list(directory.glob("libgdnc*.dll")):
        raise CheckFailed(f"windows: HID.exe must ship its library as libgdnc\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}\n{sorted(p.name for p in directory.glob('*'))}")
    print("PASS windows")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--skip-linux", action="store_true", help="skip the Docker runs")
    parser.add_argument("--window", action="store_true", help="only cancel-by-key, which opens an editor window for a few seconds")
    args = parser.parse_args()
    try:
        if args.window:
            check_cancel_by_key(setup(with_linux=False, targets=["macos-arm64"]))
            return 0
        toolchain = setup(with_linux=not args.skip_linux)
        check_download(toolchain)
        check_missing_runtime(toolchain)
        check_failure(toolchain)
        check_build_key(toolchain)
        check_library_key(toolchain)
        check_windows(toolchain)
        check_run_compiled_button(toolchain)
        check_run_compiled_button(toolchain, main_scene=False)
        check_stop_file(toolchain)
        check_cancel(toolchain)
        check_editor_gone(toolchain)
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
