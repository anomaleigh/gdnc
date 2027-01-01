#!/usr/bin/env python3
"""Where tools/conformance.py runs its tests: this machine, a Linux container,
a Windows PC, the iOS simulator, an Android emulator or headless Chrome.

Each target builds the project's GDNC library from generated C++, prepares
what runs it, and gives the command line that runs one test interpreted or
compiled (the runner's `-- <test> [--gdnc]`):

- host: the editor binary on this machine, the library built with the
  bridge's SCons build (the development build);
- linux-<arch>: the official Linux Godot of that architecture in one
  long-lived Docker container (tools/linux_check.py); x86-32 and arm32 run
  under Docker Desktop's emulation. The library is built with
  tools/zig_build.py;
- windows-<arch>: a Windows PC this machine cannot reach. The first run
  exports the project with Godot's official Windows template of that
  architecture and writes a bundle (build/windows/: the exports and
  windows_runner.py); on Windows, `python run_tests.py` in the bundle runs
  every test both ways and writes results-<arch>.json. With that file back
  in build/windows/, the next run compares it as any target's results;
- ios-simulator: the project exported with Godot's iOS template as an
  Xcode project (scripts kept, so the same app runs interpreted or
  compiled), built for the simulator and installed in a new simulator
  device. Needs Xcode, its iOS simulator, the iOS template
  (build/templates/ios.zip, extracted from Godot's export templates) and
  the arm64 simulator engine libraries (simulator_template());
- android-arm64: two Android apps (interpreted and compiled) made with
  Godot's official template, on the one device adb sees (Android);
- web, web-threads (-side: a release with its library beside the engine, as
  exports that cannot link it in): the project exported with Godot's web template
  (build/web-spike/templates/web_dlink[_nothreads]_debug.zip, from Godot's
  export templates), each run a page in one headless Chrome (Web).

Usage (through tools/conformance.py --target <name>), or
    python3 tools/test_targets.py --self-test
"""

import json
import os
import plistlib
import re
import selectors
import struct
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
import zipfile
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import godot_version  # noqa: E402
import linux_check  # noqa: E402
import build_web_engine  # noqa: E402
import zig_build  # noqa: E402
from spike1_check import EXPORTS, GODOT, CheckFailed  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
TEMPLATES = REPO / "build" / "templates"
IOS_TEMPLATE = TEMPLATES / "ios.zip"
# Godot's installed export templates for the release GDNC targets.
MACOS_TEMPLATE = Path.home() / "Library" / "Application Support" / "Godot" / "export_templates" / godot_version.full_version() / "macos.zip"
# Godot's official iOS template holds an x86-64-only simulator engine
# library, which cannot run on an Apple silicon Mac without Rosetta 2. The
# checks swap in one built from the pinned source for the arm64 simulator
# (tools/build_ios_simulator_template.py); the device library stays official.
# By their place in the template.
SIMULATOR_ENGINES = {f"libgodot.ios.{kind}.xcframework/ios-arm64_x86_64-simulator/libgodot.a": TEMPLATES / f"libgodot.ios.template_{kind}.arm64.simulator.a"
                     for kind in ("debug", "release")}
# How Godot runs in the simulator: with OpenGL, its only renderer there (no
# Metal or Vulkan), and not --headless, under which Godot on iOS crashes in
# its display code (DisplayServerAppleEmbedded::_update_hdr_output()).
SIMULATOR_ARGS = ["--rendering-driver", "opengl3"]

# The iOS target's two apps: preset name, bundle identifier, custom features.
APPS = {False: ("iOS", "org.gdnc.conformance", ""), True: ("iOS compiled", "org.gdnc.conformance.compiled", "gdnc")}


def bundle_id(compiled):
    return APPS[compiled][1]

# Signed ad hoc ("Sign to Run Locally"): Godot's export rewrites the GDNC
# library's install name when it makes it a framework, which voids the
# library's own signature; Xcode signs it again when it embeds it
# (CodeSignOnCopy). Unsigned, the simulator kills the app at launch.
SIMULATOR_SIGNING = ["CODE_SIGN_IDENTITY=-", "CODE_SIGN_STYLE=Manual", "DEVELOPMENT_TEAM="]


def simulator_template():
    """The iOS template with the arm64 simulator engine libraries in place of
    the official x86-64 ones: build/templates/ios_arm64_simulator.zip."""
    for needed, how in ((IOS_TEMPLATE, "extract templates/ios.zip from Godot's export templates there"),
                        *((engine, "run tools/build_ios_simulator_template.py") for engine in SIMULATOR_ENGINES.values())):
        if not needed.exists():
            raise CheckFailed(f"{needed} is missing: {how}")
    out = TEMPLATES / "ios_arm64_simulator.zip"
    if out.exists() and out.stat().st_mtime >= max(needed.stat().st_mtime for needed in (IOS_TEMPLATE, *SIMULATOR_ENGINES.values())):
        return out
    partial = out.with_suffix(".partial")
    with zipfile.ZipFile(IOS_TEMPLATE) as source, zipfile.ZipFile(partial, "w", zipfile.ZIP_DEFLATED) as target:
        for info in source.infolist():
            if info.filename in SIMULATOR_ENGINES:
                target.write(SIMULATOR_ENGINES[info.filename], info.filename)
            else:
                target.writestr(info, source.read(info))
    partial.replace(out)
    return out


# Printed by tests/conformance/runner.gd on iOS around a test's output: the
# app keeps running after quit(), and the engine's messages share the log.
END_MARKER = "GDNC: test done"
START_MARKER = "GDNC: test start"


def simulator_run(device, bundle, launch, done, timeout, start=None):
    """Launch an app on a booted simulator device with ``launch`` (an
    `xcrun simctl launch` command line) and collect the lines Godot logs
    (os_log, subsystem ``bundle``) until ``done(lines)`` or the app ends;
    then stop the app. Returns (lines, errors, code): the errors Godot
    logged as desktop Godot writes them (desktop_error()), and code 0 when
    ``done``, negative when the app ended first (a crash).
    Given ``start``, only the errors logged after that line count: the
    simulator's OpenGL driver fails some of the renderer's shaders at
    startup, sometimes. TimeoutExpired after ``timeout`` seconds."""
    stream = subprocess.Popen(["xcrun", "simctl", "spawn", device, "log", "stream", "--style", "ndjson", "--level", "debug",
                               "--predicate", f'subsystem == "{bundle}"'], stdout=subprocess.PIPE, bufsize=0)  # Unbuffered: select() sees only what is not read yet.
    lines, errors, code = [], [], None
    try:
        stream.stdout.readline()  # "Filtering the log data using ...": the stream is attached.
        launched = subprocess.run(launch, capture_output=True, text=True, timeout=60)
        if launched.returncode != 0:
            raise CheckFailed(f"simctl launch failed\n{launched.stderr}")
        pid = int(launched.stdout.strip().rsplit(":", 1)[1])
        deadline = time.monotonic() + timeout
        selector = selectors.DefaultSelector()
        selector.register(stream.stdout, selectors.EVENT_READ)
        while code is None:
            if time.monotonic() > deadline:
                raise subprocess.TimeoutExpired(launch, timeout, output="\n".join(lines), stderr="\n".join(errors))
            if selector.select(timeout=0.5):
                entry = stream.stdout.readline()
                if entry.startswith(b"{"):
                    event = json.loads(entry)
                    message = event.get("eventMessage", "").rstrip("\n")
                    if event.get("category", "engine") == "engine":
                        if SHADER_SOURCE_LINE.match(message):
                            continue
                        # print() logs as Info or Default, printerr() as Error.
                        if event.get("messageType") not in ("Error", "Fault"):
                            lines.extend(message.split("\n"))
                        elif start is None or start in lines:
                            errors.extend(message.split("\n"))
                    elif start is None or start in lines:
                        errors.append(desktop_error(event.get("category"), message))
                    if done(lines):
                        code = 0
            elif subprocess.run(["kill", "-0", str(pid)], capture_output=True).returncode != 0:
                code = -signal.SIGABRT  # Simulator apps are processes of this Mac.
    finally:
        subprocess.run(["xcrun", "simctl", "terminate", device, bundle], capture_output=True)
        stream.terminate()
        stream.wait()
    return lines, errors, code


# ShaderGLES3::_display_error_with_code() (drivers/gles3/shader_gles3.cpp)
# prints the source of a shader that failed to compile, one numbered line
# per message; Godot's OpenGL renderer does so in the simulator.
# shortcut: a game's own lines that start "<number>: " are dropped too; match
# the whole dump (lines 1..n in a row) if a test ever prints such lines.
SHADER_SOURCE_LINE = re.compile(r"\d+: ")

# OsLogLogger::log_error() (drivers/apple/os_log_logger.cpp): "<file>:<line>:
# <function>(): <message> <code>", with any script backtrace on later lines.
LOGGED_ERROR = re.compile(r"(?P<file>.+?):(?P<line>\d+):(?P<function>[^\n]*?)\(\): (?P<message>[^\n]*)(?P<backtrace>(\n.*)*)")
DESKTOP_PREFIX = {"script": "SCRIPT ERROR", "warning": "WARNING", "shader": "SHADER ERROR"}


def desktop_error(category, message):
    """An error Godot logged on iOS, as desktop Godot writes it to stderr
    (StdLogger): "<KIND>: <message>" then "   at: <function> (<file>:<line>)".
    tools/conformance.py reads errors in that form."""
    match = LOGGED_ERROR.fullmatch(message)
    if not match:
        return message
    return (f"{DESKTOP_PREFIX.get(category, 'ERROR')}: {match['message']}\n"
            f"   at: {match['function']} ({match['file']}:{match['line']}){match['backtrace']}")


def build_windows_template(triple, out):
    """A stand-in Windows export template at ``out``: a real program, as Godot's
    exporter checks its architecture, holding Godot's commit, as GDNC's does."""
    source = out.with_suffix(".c")
    source.write_text(f'#include <stdio.h>\nint main(void) {{ return puts("{godot_version.commit()}") < 0; }}\n')
    built = subprocess.run(["zig", "cc", "-target", triple, str(source), "-o", str(out)], capture_output=True, text=True)
    if built.returncode != 0:
        raise CheckFailed(f"cannot build the Windows placeholder template {out.name}\n{built.stderr}")


def write_icon(path, size=1024):
    """A plain opaque PNG of ``size`` pixels square (the App Store icon size)."""
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    rows = b"".join(b"\0" + b"\x47\x8c\xbf" * size for _ in range(size))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 2, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


class Host:
    """This Mac: the project exported with Godot's official macOS template,
    twice: as is (interpreted) and marked as a GDNC export (the "gdnc"
    feature tag; compiled). Tests run in exported games, not in the editor,
    because a few GDScript behaviours exist only in the editor
    (requirements.md, editor-only GDScript semantics), and compiled
    code follows exported games. The library is built with the bridge's
    SCons build (the development build) and ships in both apps, inert in
    the interpreted one."""

    name = "host"
    timeout = 30
    workers = 8
    caches_interpreted = True

    def __init__(self, project, config="template_debug", verify=False):
        self.project = project
        self.config = config  # template_release: both apps exported in release
        self.verify = verify  # check the compiler's proofs at run time (bridge/SConstruct)
        self.export_flag = "--export-release" if config == "template_release" else "--export-debug"
        self.apps = {}

    def reference_files(self):
        """What interpreted results depend on besides the project: the editor
        that exports and the template the apps are made from."""
        return [Path(GODOT), MACOS_TEMPLATE]

    def build(self, emit_dir):
        """Build the library from ``emit_dir``; return (ok, compiler output)."""
        build = subprocess.run(["scons", "-C", str(REPO / "bridge"), f"target={self.config}", f"compiled={emit_dir}", f"verify={int(self.verify)}", f"-j{os.cpu_count()}", "-k"],  # -k: one build names every test that does not compile
                               capture_output=True, text=True, timeout=1800)
        if build.returncode == 0:
            for library in (REPO / "bridge" / "bin").glob("libgdnc.*.dylib"):
                shutil.copy2(library, self.project / "bin" / library.name)
        return build.returncode == 0, build.stdout + build.stderr

    def start(self):
        if not MACOS_TEMPLATE.exists():
            raise CheckFailed(f"{MACOS_TEMPLATE} is missing: install Godot's export templates (docs/UPGRADING.md step 7)")
        presets = [(index, f"macOS {kind}", features) for index, (kind, features) in enumerate((("interpreted", ""), ("compiled", "gdnc")))]
        EXPORTS.mkdir(parents=True, exist_ok=True)  # macOS empties its temporary folder now and then.
        (self.project / "export_presets.cfg").write_text("".join(MACOS_PRESET.format(index=index, name=name, features=features) for index, name, features in presets))
        for (_, name, features), compiled in zip(presets, (False, True)):
            app = EXPORTS / f"Conformance-{self.config}-{'compiled' if compiled else 'interpreted'}.app"
            shutil.rmtree(app, ignore_errors=True)
            exported = subprocess.run([GODOT, "--headless", "--path", str(self.project), self.export_flag, name, str(app)],
                                      capture_output=True, text=True, timeout=600)
            binaries = list((app / "Contents" / "MacOS").glob("*"))
            if exported.returncode != 0 or not binaries:
                raise CheckFailed(f"the {name} export failed\n{exported.stdout[-3000:]}\n{exported.stderr[-3000:]}")
            self.apps[compiled] = binaries[0]

    def command(self, test, compiled, verbose=False):
        return [str(self.apps[compiled]), "--headless", *(["--verbose"] if verbose else []), "--", test]

    def run(self, test, compiled, verbose=False):
        """Run one test; return a CompletedProcess (TimeoutExpired after ``timeout``)."""
        # In the exports folder: a game started elsewhere may look in a
        # protected folder for files next to its working directory.
        return subprocess.run(self.command(test, compiled, verbose), capture_output=True, text=True, timeout=self.timeout, cwd=EXPORTS)

    def stop(self):
        for binary in self.apps.values():
            app = binary.parent.parent.parent
            shutil.rmtree(app, ignore_errors=True)
            app.with_suffix(".command").unlink(missing_ok=True)  # Debug exports' launch script.
        self.apps = {}
        (self.project / "export_presets.cfg").unlink(missing_ok=True)


class Linux(Host):
    """The project exported for Linux with Godot's official template of the
    target's architecture, as is (interpreted) and marked as a GDNC export
    (compiled), as on the host; the games run in one long-lived Docker
    container (x86-32 and arm32 under Docker Desktop's emulation). The
    library is built with tools/zig_build.py."""

    timeout = 600  # Emulated architectures start Godot slowly.
    caches_interpreted = False

    def __init__(self, project, target, config="template_debug"):
        super().__init__(project, config)
        self.name = self.target = target
        self.container = None
        self.arch = linux_check.ARCHITECTURES[target][0]
        # What names this run's template and export folders.
        self.build_type = "release" if config == "template_release" else "debug"
        self.template = TEMPLATES / f"linux_{self.build_type}.{self.arch}"

    def build(self, emit_dir):
        try:
            zig_build.build(self.target, self.config, emit_dir, self.project / "bin" / zig_build.library_name(self.target, self.config))
        except RuntimeError as error:
            return False, str(error)
        return True, ""

    def export_folder(self, compiled):
        """Where an export goes: under linux_check.WORK, which the container mounts as /w."""
        return linux_check.WORK / f"conformance-{self.arch}-{self.build_type}-{'compiled' if compiled else 'interpreted'}"

    def start(self):
        if subprocess.run(["docker", "info"], capture_output=True).returncode != 0:
            raise CheckFailed("Docker is not running")
        if not self.template.exists():
            raise CheckFailed(f"{self.template} is missing: extract templates/{self.template.name} from Godot's export templates there")
        (self.project / "export_presets.cfg").write_text("".join(
            LINUX_PRESET.format(index=index, name=f"Linux {kind}", features=features, arch=self.arch, template=self.template)
            for index, (kind, features) in enumerate((("interpreted", ""), ("compiled", "gdnc")))))
        for compiled, kind in ((False, "interpreted"), (True, "compiled")):
            folder = self.export_folder(compiled)
            shutil.rmtree(folder, ignore_errors=True)
            folder.mkdir(parents=True)
            exported = subprocess.run([GODOT, "--headless", "--path", str(self.project), self.export_flag, f"Linux {kind}", str(folder / "game")],
                                      capture_output=True, text=True, timeout=600)
            if exported.returncode != 0 or not (folder / "game").exists():
                raise CheckFailed(f"the Linux {kind} export failed\n{exported.stdout[-3000:]}\n{exported.stderr[-3000:]}")
        _, platform, images = linux_check.ARCHITECTURES[self.target]
        started = subprocess.run(["docker", "run", "-d", "--rm", "--platform", platform, "-v", f"{linux_check.WORK}:/w",
                                  images[-1], "sleep", "infinity"], capture_output=True, text=True)
        if started.returncode != 0:
            raise CheckFailed(f"cannot start a {self.target} container\n{started.stderr}")
        self.container = started.stdout.strip()

    def command(self, test, compiled, verbose=False):
        # Templates find game.pck beside them; they refuse --path and --main-pack.
        return ["docker", "exec", self.container, f"/w/{self.export_folder(compiled).name}/game", "--headless", *(["--verbose"] if verbose else []), "--", test]

    def run(self, test, compiled, verbose=False):
        return subprocess.run(self.command(test, compiled, verbose), capture_output=True, text=True, timeout=self.timeout)

    def stop(self):
        if self.container:
            subprocess.run(["docker", "rm", "-f", self.container], capture_output=True)
            self.container = None
        for compiled in (False, True):
            shutil.rmtree(self.export_folder(compiled), ignore_errors=True)
        (self.project / "export_presets.cfg").unlink(missing_ok=True)


class BundleWritten(Exception):
    """A Windows run wrote its bundle; the tests run on Windows."""


class Windows(Linux):
    """The project exported for Windows with Godot's official template of
    the target's architecture, as on Linux, run on a Windows PC by hand
    (see the module's docstring). The results are those of the commit the
    bundle was made from: another commit's are refused."""

    def __init__(self, project, target, config="template_debug", names_kept=False):
        Host.__init__(self, project, config)
        self.name = self.target = target
        self.arch = target.split("-", 1)[1]
        release = config == "template_release"
        self.template = TEMPLATES / f"windows_{'release' if release else 'debug'}_{self.arch}.exe"
        # The bundle's folder: a release run's two (names stripped, and
        # kept) beside the debug one, so one run_tests.py on Windows runs all.
        self.folder_name = self.arch + ("-release" if release else "") + ("-names" if names_kept else "")
        self.results_file = WINDOWS_BUNDLE / f"results-{self.folder_name}.json"
        self.tests = []  # Set by conformance.run_all(): what the bundle runs.
        self.recorded = None

    def start(self):
        commit = subprocess.run(["git", "-C", str(REPO), "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
        if self.results_file.exists():
            self.recorded = json.loads(self.results_file.read_text())
            if self.recorded["commit"] != commit:
                raise CheckFailed(f"{self.results_file} is from commit {self.recorded['commit'][:12]}, not {commit[:12]}: check that out, or delete the file to make a new bundle")
            return
        for template in (self.template, self.template.with_name(self.template.stem + "_console.exe")):
            if not template.exists():
                raise CheckFailed(f"{template} is missing: extract templates/{template.name} from Godot's export templates there")
        folder = WINDOWS_BUNDLE / self.folder_name
        shutil.rmtree(folder, ignore_errors=True)
        (self.project / "export_presets.cfg").write_text("".join(
            WINDOWS_PRESET.format(index=index, name=f"Windows {kind}", features=features, arch=self.arch, template=self.template)
            for index, (kind, features) in enumerate((("interpreted", ""), ("compiled", "gdnc")))))
        for kind in ("interpreted", "compiled"):
            (folder / kind).mkdir(parents=True)
            exported = subprocess.run([GODOT, "--headless", "--path", str(self.project), self.export_flag, f"Windows {kind}", str(folder / kind / "game.exe")],
                                      capture_output=True, text=True, timeout=600)
            if exported.returncode != 0 or not (folder / kind / "game.exe").exists():
                raise CheckFailed(f"the Windows {kind} export failed\n{exported.stdout[-3000:]}\n{exported.stderr[-3000:]}")
        (folder / "tests.json").write_text(json.dumps({"commit": commit, "tests": self.tests}))
        shutil.copy2(REPO / "tools" / "windows_runner.py", WINDOWS_BUNDLE / "run_tests.py")
        raise BundleWritten(f"wrote {folder}")

    def run(self, test, compiled, verbose=False):
        """The run recorded on Windows; TimeoutExpired if it timed out there."""
        key = "probe" if verbose else ("compiled" if compiled else "interpreted")
        if test not in self.recorded["results"] or key not in self.recorded["results"][test]:
            raise CheckFailed(f"{self.results_file} has no {key} run of {test}: make a new bundle")
        result = self.recorded["results"][test][key]
        if result["code"] is None:
            raise subprocess.TimeoutExpired(test, self.recorded["timeout"])
        return subprocess.CompletedProcess([], result["code"], result["stdout"], result["stderr"])

    def stop(self):
        # The bundle stays: it goes to the Windows PC.
        (self.project / "export_presets.cfg").unlink(missing_ok=True)


class Android(Host):
    """The project as two Android apps (interpreted and compiled), exported
    with Godot's official Android template, on the one device adb sees: an
    emulator, or a device where `adb root` works. Godot's activity is not
    exported, so only root can start it with a command line, and the
    launcher's drops one. Needs ANDROID_HOME (platform-tools, build-tools
    and the platform Godot's export asks for) and JAVA_HOME (a JDK)."""

    name = "android-arm64"
    timeout = 120
    workers = 1  # One app in the foreground.
    caches_interpreted = False

    def __init__(self, project, config="template_debug"):
        super().__init__(project, config)
        build_type = "release" if config == "template_release" else "debug"
        self.template = TEMPLATES / f"android_{build_type}.apk"
        self.work = REPO / "build" / f"android-conformance-{build_type}"
        self.adb = None

    def build(self, emit_dir):
        try:
            zig_build.build(self.name, self.config, emit_dir, self.project / "bin" / zig_build.library_name(self.name, self.config))
        except RuntimeError as error:
            return False, str(error)
        return True, ""

    def package(self, compiled):
        return f"org.gdnc.conformance.{'compiled' if compiled else 'interpreted'}"

    def start(self):
        sdk, java = os.environ.get("ANDROID_HOME"), os.environ.get("JAVA_HOME")
        if not sdk or not java:
            raise CheckFailed("set ANDROID_HOME and JAVA_HOME (the Android SDK and a JDK)")
        if not self.template.exists():
            raise CheckFailed(f"{self.template} is missing: extract templates/{self.template.name} from Godot's export templates there")
        self.adb = str(Path(sdk) / "platform-tools" / "adb")
        run_checked([self.adb, "root"])
        run_checked([self.adb, "wait-for-device"])
        if run_checked([self.adb, "shell", "id", "-u"]).strip() != "0":
            raise CheckFailed("adb cannot run as root on this device: use an emulator image without Google Play")
        # Android drops log lines when an app writes them faster than its log
        # service reads (inline_methods.gd has 8,000 errors): let both queue
        # more, until the device restarts. The service opens its socket anew.
        run_checked([self.adb, "shell", "echo 100000000 > /proc/sys/net/core/wmem_default && echo 1000000 > /proc/sys/net/unix/max_dgram_qlen && setprop ctl.restart logd && sleep 2"])
        run_checked([self.adb, "logcat", "-G", "64M"])
        # Godot reads the SDK's and Java's folders from the editor settings
        # only: the exports run with a home folder of their own, so the
        # developer's settings stay as they are.
        shutil.rmtree(self.work, ignore_errors=True)
        home = self.work / "home"
        settings = home / "Library" / "Application Support" / "Godot"
        settings.mkdir(parents=True)
        version = ".".join(godot_version.full_version().split(".")[:2])
        (settings / f"editor_settings-{version}.tres").write_text(
            f'[gd_resource type="EditorSettings" format=3]\n\n[resource]\nexport/android/android_sdk_path = "{sdk}"\nexport/android/java_sdk_path = "{java}"\n')
        keystore = self.work / "test.keystore"
        run_checked([str(Path(java) / "bin" / "keytool"), "-genkeypair", "-keystore", str(keystore), "-storepass", "android", "-keypass", "android",
                     "-alias", "test", "-keyalg", "RSA", "-validity", "30", "-dname", "CN=GDNC test"])
        env = {**os.environ, "HOME": str(home)}
        for kind in ("DEBUG", "RELEASE"):
            env |= {f"GODOT_ANDROID_KEYSTORE_{kind}_PATH": str(keystore), f"GODOT_ANDROID_KEYSTORE_{kind}_USER": "test", f"GODOT_ANDROID_KEYSTORE_{kind}_PASSWORD": "android"}
        (self.project / "export_presets.cfg").write_text("".join(
            ANDROID_PRESET.format(index=index, name=f"Android {kind}", features=features, template=self.template, package=self.package(compiled))
            for index, (kind, features, compiled) in enumerate((("interpreted", "", False), ("compiled", "gdnc", True)))))
        for compiled, kind in ((False, "interpreted"), (True, "compiled")):
            apk = self.work / f"{kind}.apk"
            exported = subprocess.run([GODOT, "--headless", "--path", str(self.project), self.export_flag, f"Android {kind}", str(apk)],
                                      capture_output=True, text=True, timeout=600, env=env)
            if exported.returncode != 0 or not apk.exists():
                raise CheckFailed(f"the Android {kind} export failed\n{exported.stdout[-3000:]}\n{exported.stderr[-3000:]}")
            run_checked([self.adb, "install", "-r", str(apk)])

    def command(self, test, compiled, verbose=False):
        arguments = ",".join(["--headless", *(["--verbose"] if verbose else []), "--", test])
        return [self.adb, "shell", "am", "start", "-W", "-S", "-n", f"{self.package(compiled)}/com.godot.game.GodotApp", "--esa", "command_line_params", arguments]

    def run(self, test, compiled, verbose=False):
        """The test's output from the device's log, where Godot writes what
        it prints (as information) and its errors (as errors), from the
        runner's start marker on, read once the app has ended: it ends by
        itself after quit(). There is no exit code: an app that ends before
        the end marker crashed."""
        run_checked([self.adb, "logcat", "-c"])
        launched = run_checked(self.command(test, compiled, verbose))
        if "Error" in launched:
            raise CheckFailed(f"cannot start {self.package(compiled)}\n{launched}")
        # On the device: one adb call instead of one per look. pidof fails once the app is gone.
        waited = subprocess.run([self.adb, "shell", f"for i in $(seq {self.timeout * 10}); do pidof {self.package(compiled)} > /dev/null || exit 0; sleep 0.1; done; exit 1"])
        log = subprocess.run([self.adb, "logcat", "-d", "-v", "brief", "godot:V", "*:S"], capture_output=True, text=True, errors="replace").stdout
        subprocess.run([self.adb, "shell", "am", "force-stop", self.package(compiled)], capture_output=True)
        output, errors, started, code = [], [], verbose, -signal.SIGABRT
        for match in filter(None, map(LOGCAT_LINE.match, log.split("\n"))):
            if match["text"] == START_MARKER and not verbose:
                started = True
            elif match["text"] == END_MARKER:
                code = 0
            elif started:
                (errors if match["level"] == "E" else output).append(match["text"])
        output, errors = ("".join(line + "\n" for line in lines) for lines in (output, errors))
        if waited.returncode != 0:
            raise subprocess.TimeoutExpired(test, self.timeout, output=output, stderr=errors)
        return subprocess.CompletedProcess([], code, output, errors)

    def stop(self):
        if self.adb:
            for compiled in (False, True):
                subprocess.run([self.adb, "uninstall", self.package(compiled)], capture_output=True)
        shutil.rmtree(self.work, ignore_errors=True)
        (self.project / "export_presets.cfg").unlink(missing_ok=True)


# `adb logcat -v brief`: "<level>/<tag>(<process>): <text>".
LOGCAT_LINE = re.compile(r"(?P<level>[A-Z])/godot\s*\(\s*\d+\): (?P<text>[^\r\n]*)")


class IOSSimulator(Host):
    """The project as an iOS app, in a simulator device of its own."""

    name = "ios-simulator"
    timeout = 120
    workers = 1  # One running copy of an app per device.
    # The simulator's OpenGL context comes up without a device (a maximum
    # texture size of 0), and the engine's renderer sometimes stalls freeing
    # a CanvasItem's textures ("Texture atlas texture size (4, 4 exceeds
    # (0, 0)"; the device's stored log shows the app logs nothing more),
    # interpreted or compiled. A run that times out runs again, twice at
    # most, so a test that hangs every time still fails.
    timeout_retries = 2
    caches_interpreted = False

    def __init__(self, project, config="template_debug"):
        super().__init__(project, config)
        self.work = REPO / "build" / "ios"
        self.device = None

    def build(self, emit_dir):
        slice_library = self.work / "slice" / f"libgdnc.ios.{self.config}.dylib"
        try:
            zig_build.build("ios-simulator-arm64", self.config, emit_dir, slice_library)
        except RuntimeError as error:
            return False, str(error)
        write_xcframework(self.project / "bin" / f"libgdnc.ios.{self.config}.xcframework", {"ios-arm64-simulator": slice_library})
        return True, ""

    def start(self):
        # An iOS export needs an app icon, which Godot's tests do not have
        # (conformance.make_project() enables ETC2/ASTC textures).
        self.work.mkdir(parents=True, exist_ok=True)
        write_icon(self.work / "icon.png")
        # Two apps: the compiled one is marked as a GDNC export is (the "gdnc"
        # feature tag), which is what switches the bridge on in an export;
        # `--gdnc` never does. Both keep the scripts as text, so the bridge's
        # loader can claim their .gd paths.
        presets = [(index, name, bundle, features) for index, (name, bundle, features) in enumerate(APPS.values())]
        (self.project / "export_presets.cfg").write_text("".join(
            IOS_PRESET.format(index=index, name=name, features=features, template=simulator_template(), bundle=bundle, icon=self.work / "icon.png")
            for index, name, bundle, features in presets))
        apps = []
        for _, name, _, _ in presets:
            export = self.work / name.replace(" ", "-")
            shutil.rmtree(export, ignore_errors=True)
            export.mkdir(parents=True)
            exported = subprocess.run([GODOT, "--headless", "--path", str(self.project), self.export_flag, name, str(export / "conformance.ipa")],
                                      capture_output=True, text=True, timeout=600)
            projects = list(export.glob("*.xcodeproj"))
            if not projects:
                raise CheckFailed(f"the {name} export wrote no Xcode project\n{exported.stdout[-3000:]}\n{exported.stderr[-3000:]}")
            derived = export / "derived"
            configuration = "Release" if self.config == "template_release" else "Debug"
            built = subprocess.run(["xcodebuild", "-project", str(projects[0]), "-scheme", projects[0].stem, "-sdk", "iphonesimulator",
                                    "-configuration", configuration, "-derivedDataPath", str(derived), *SIMULATOR_SIGNING, "ARCHS=arm64", "build"],
                                   capture_output=True, text=True, timeout=1800)
            built_apps = list((derived / "Build" / "Products" / f"{configuration}-iphonesimulator").glob("*.app"))
            if built.returncode != 0 or not built_apps:
                raise CheckFailed(f"xcodebuild {name} failed\n{(built.stdout + built.stderr)[-4000:]}")
            apps.append(built_apps[0])
        self.device = test_device()
        for app in apps:
            run_checked(["xcrun", "simctl", "install", self.device, str(app)])

    def command(self, test, compiled, verbose=False):
        return ["xcrun", "simctl", "launch", "--terminate-running-process", self.device, bundle_id(compiled),
                *SIMULATOR_ARGS, *(["--verbose"] if verbose else []), "--", test]

    def run(self, test, compiled, verbose=False):
        """The test's output from the device's log (Godot on iOS prints only
        there), up to the runner's end marker. An iOS app does not exit when
        the game quits, so there is no exit code and no report of what
        leaked at exit to compare; a crash ends the app, and the output with it."""
        lines, errors, code = simulator_run(self.device, bundle_id(compiled), self.command(test, compiled, verbose), lambda lines: END_MARKER in lines, self.timeout,
                                            None if verbose else START_MARKER)
        if END_MARKER in lines:
            lines = lines[:lines.index(END_MARKER)]
        # Verbose runs keep the engine's startup lines (conformance.py looks
        # for "GDNC: bridge active" there).
        if START_MARKER in lines and not verbose:
            lines = lines[lines.index(START_MARKER) + 1:]
        return subprocess.CompletedProcess([], code, "".join(line + "\n" for line in lines), "".join(error + "\n" for error in errors))

    def stop(self):
        if self.device:
            # The device stays booted for the next run (test_device()).
            for compiled in APPS:
                subprocess.run(["xcrun", "simctl", "uninstall", self.device, bundle_id(compiled)], capture_output=True)
            self.device = None
        shutil.rmtree(self.work, ignore_errors=True)
        (self.project / "export_presets.cfg").unlink(missing_ok=True)


class Web(Host):
    """The project exported for the web, as is (interpreted) and marked as a
    GDNC export (compiled), each test a page in one headless Chrome. As an
    export builds it: in debug, and for the targets ending in -side, both on
    Godot's official dlink template (the one that loads GDExtensions), with
    the library an Emscripten side module; in release, on its standard one,
    with the compiled game linked into the engine. A page shell of the
    checks' own (WEB_SHELL) passes the test's arguments and tags what the
    engine prints to stdout and stderr, and its exit code; a page that
    throws or crashes before exiting is a crash."""

    timeout = 120
    workers = 6
    caches_interpreted = False

    def __init__(self, project, target, config="template_debug"):
        super().__init__(project, config)
        self.name = target
        self.threads = target.startswith("web-threads")
        self.linked = config == "template_release" and not target.endswith("-side")
        build_type = "release" if config == "template_release" else "debug"
        self.work = EXPORTS / f"conformance-{target}-{build_type}"
        self.template = WEB_TEMPLATES / f"web{'' if self.linked else '_dlink'}{'' if self.threads else '_nothreads'}_{build_type}.zip"
        self.server = self.chrome = self.driver = None
        self.replies, self.lock, self.next_id = {}, threading.Lock(), 0

    def build(self, emit_dir):
        target = "web-threads" if self.threads else "web-nothreads"
        try:
            if self.linked:
                self.linked_template().parent.mkdir(parents=True, exist_ok=True)
                zig_build.link_web_template(target, emit_dir, build_web_engine.development_engine(target), self.template, self.linked_template())
                return True, ""
            zig_build.build(target, self.config, emit_dir, self.project / "bin" / zig_build.library_name(target, self.config))
        except RuntimeError as error:
            return False, str(error)
        return True, ""

    def linked_template(self):
        return EXPORTS / f"{self.work.name}.zip"

    def start(self):
        import web_bench
        if not self.template.exists():
            raise CheckFailed(f"{self.template} is missing: extract templates/{self.template.name} from Godot's export templates there")
        shutil.rmtree(self.work, ignore_errors=True)
        self.work.mkdir(parents=True)
        (self.work / "shell.html").write_text(WEB_SHELL)
        (self.project / "export_presets.cfg").write_text("".join(
            WEB_PRESET.format(index=index, name=f"Web {kind}", features=features, extensions=str(not self.linked).lower(),
                              template=self.linked_template() if self.linked and features else self.template,
                              threads=str(self.threads).lower(), shell=self.work / "shell.html")
            for index, (kind, features) in enumerate((("interpreted", ""), ("compiled", "gdnc")))))
        for kind in ("interpreted", "compiled"):
            (self.work / kind).mkdir()
            exported = subprocess.run([GODOT, "--headless", "--path", str(self.project), self.export_flag, f"Web {kind}", str(self.work / kind / "index.html")],
                                      capture_output=True, text=True, timeout=600)
            if exported.returncode != 0 or not (self.work / kind / "index.html").exists():
                raise CheckFailed(f"the Web {kind} export failed\n{exported.stdout[-3000:]}\n{exported.stderr[-3000:]}")
        self.browse()

    def browse(self):
        """Serve ``work`` and start the headless Chrome that loads its pages (load())."""
        import web_bench
        self.server, self.port = web_bench.serve(self.work)
        profile = self.work / "profile"
        self.chrome = subprocess.Popen([web_bench.CHROME, "--headless=new", f"--user-data-dir={profile}", "--remote-debugging-port=0", "--no-first-run",
                                        "--no-default-browser-check", "--disable-component-update", "--disable-background-timer-throttling",
                                        "--disable-renderer-backgrounding", "--disable-backgrounding-occluded-windows", "--enable-unsafe-swiftshader", "about:blank"],
                                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=self.work)
        self.driver = subprocess.Popen(["node", "-e", WEB_DRIVER, str(profile / "DevToolsActivePort")], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                       stderr=subprocess.DEVNULL, text=True, cwd=self.work)
        if json.loads(self.driver.stdout.readline() or "{}").get("ready") is not True:
            raise CheckFailed("the headless Chrome driver did not start")
        threading.Thread(target=self.read_replies, daemon=True).start()

    def read_replies(self):
        for line in self.driver.stdout:
            reply = json.loads(line)
            with self.lock:
                self.replies[reply["id"]] = reply
                self.replies[reply["id"], "done"].set()

    def command(self, test, compiled, verbose=False):
        # Headless Chrome has no audio device: Godot's web audio driver
        # throws in the page as it starts.
        return self.url("compiled" if compiled else "interpreted", [*(["--verbose"] if verbose else []), "--", test])

    def url(self, folder, args):
        """The page ``folder``/index.html of ``work``, its engine started with ``args``."""
        return f"http://127.0.0.1:{self.port}/{folder}/index.html#{urllib.parse.quote(json.dumps(['--audio-driver', 'Dummy', *args]))}"

    def run(self, test, compiled, verbose=False):
        return self.load(test, self.command(test, compiled, verbose))

    def load(self, test, url):
        """Run the page ``url`` (``test`` names it in errors) to its end."""
        done = threading.Event()
        with self.lock:
            self.next_id += 1
            request = self.next_id
            self.replies[request, "done"] = done
            self.driver.stdin.write(json.dumps({"id": request, "url": url, "timeout": self.timeout * 1000}) + "\n")
            self.driver.stdin.flush()
        if not done.wait(self.timeout + 60):
            raise CheckFailed("the headless Chrome driver stopped answering")
        with self.lock:
            reply = self.replies.pop(request)
            del self.replies[request, "done"]
        if "error" in reply:
            raise CheckFailed(f"headless Chrome: {reply['error']}")
        return web_result(test, reply["lines"], self.timeout)

    def stop(self):
        for process in (self.driver, self.chrome):
            if process:
                process.kill()
                process.wait()
        if self.server:
            self.server.shutdown()
        self.driver = self.chrome = self.server = None
        shutil.rmtree(self.work, ignore_errors=True)
        self.linked_template().unlink(missing_ok=True)
        (self.project / "export_presets.cfg").unlink(missing_ok=True)


def web_result(test, lines, timeout):
    """A web page's tagged console lines (WEB_SHELL) as a CompletedProcess:
    stdout from "O", stderr from "E", the exit code from "X"; an uncaught
    exception or a crashed page without an exit code is a crash (SIGABRT,
    as Emscripten's abort() is), and silence until the timeout times out.
    Leaves out what Godot's start-up prints in some runs, interpreted or
    compiled, when the browser's storage does not open (library_godot_os.js)."""
    stdout, stderr, code = [], [], None
    lines = [line for line in lines if not line.startswith('O"IndexedDB not available: ')]
    for line in lines:
        if line[:1] in "OE" and line[1:2] == '"':
            (stdout if line[0] == "O" else stderr).append(json.loads(line[1:]))
        elif line[:1] == "X" and line[1:].lstrip("-").isdigit():
            code = int(line[1:])
        elif line.startswith(("EXCEPTION ", "CRASHED", "F\"")):
            stderr.append(line)
            code = -6 if code is None else code
    if code is None:
        raise subprocess.TimeoutExpired(test, timeout, "".join(text + "\n" for text in stdout), "".join(text + "\n" for text in stderr))
    return subprocess.CompletedProcess([], code, "".join(text + "\n" for text in stdout), "".join(text + "\n" for text in stderr))


# The host target's macOS exports: scripts as text and Compile Scripts off
# (the conformance build supplies the library), arm64 only, signed ad hoc.
# Libraries are left out of the pack: Godot ships them in Frameworks/, and a
# copy in the pack makes it try to load that, by a relative path, and fail.
MACOS_PRESET = """[preset.{index}]

name="{name}"
platform="macOS"
runnable=false
custom_features="{features}"
export_filter="all_resources"
include_filter="*"
exclude_filter="*.dylib,gdnc_test_addon/*"
export_path=""
script_export_mode=0

[preset.{index}.options]

binary_format/architecture="arm64"
application/bundle_identifier="org.gdnc.conformance"
codesign/codesign=1
notarization/notarization=0
gdnc/compile_scripts=false

"""


# The Linux target's exports, as the host's (MACOS_PRESET).
LINUX_PRESET = """[preset.{index}]

name="{name}"
platform="Linux"
runnable=false
custom_features="{features}"
export_filter="all_resources"
include_filter="*"
exclude_filter="*.so,gdnc_test_addon/*"
export_path=""
script_export_mode=0

[preset.{index}.options]

custom_template/debug="{template}"
custom_template/release="{template}"
binary_format/architecture="{arch}"
binary_format/embed_pck=false
gdnc/compile_scripts=false

"""


# The Android target's exports, as the Linux target's.
ANDROID_PRESET = """[preset.{index}]

name="{name}"
platform="Android"
runnable=false
custom_features="{features}"
export_filter="all_resources"
include_filter="*"
exclude_filter="*.so,gdnc_test_addon/*"
export_path=""
script_export_mode=0

[preset.{index}.options]

custom_template/debug="{template}"
custom_template/release="{template}"
architectures/armeabi-v7a=false
architectures/arm64-v8a=true
architectures/x86=false
architectures/x86_64=false
package/unique_name="{package}"
gdnc/compile_scripts=false

"""


# The Windows target's exports, as the Linux target's. The console wrapper
# (game.console.exe) lets the games be run by hand in a terminal too.
WINDOWS_PRESET = """[preset.{index}]

name="{name}"
platform="Windows Desktop"
runnable=false
custom_features="{features}"
export_filter="all_resources"
include_filter="*"
exclude_filter="*.dll,gdnc_test_addon/*"
export_path=""
script_export_mode=0

[preset.{index}.options]

custom_template/debug="{template}"
custom_template/release="{template}"
binary_format/architecture="{arch}"
binary_format/embed_pck=false
application/modify_resources=false
debug/export_console_wrapper=1
gdnc/compile_scripts=false

"""


# One preset per app (APPS). The scripts ship as text (script_export_mode 0,
# Compile Scripts off); the library is built by IOSSimulator.build(). A team
# ID is required even for an Xcode project; Xcode signs ad hoc.
IOS_PRESET = """[preset.{index}]

name="{name}"
platform="iOS"
runnable=false
custom_features="{features}"
export_filter="all_resources"
include_filter="*"
exclude_filter="gdnc_test_addon/*"
export_path=""
script_export_mode=0

[preset.{index}.options]

custom_template/debug="{template}"
custom_template/release="{template}"
application/app_store_team_id="ABCDE12345"
application/bundle_identifier="{bundle}"
application/export_project_only=true
gdnc/compile_scripts=false
icons/icon_1024x1024="{icon}"

"""


# The web target's exports, as the Linux target's, with the checks' own page
# shell (WEB_SHELL); no service worker, so each page loads what was exported.
# 16 threads ready, as the browser starts none while a script waits: the tests start 8, the engine its own, and the default is 8.
WEB_PRESET = """[preset.{index}]

name="{name}"
platform="Web"
runnable=false
custom_features="{features}"
export_filter="all_resources"
include_filter="*"
exclude_filter="*.wasm,gdnc_test_addon/*"
export_path=""
script_export_mode=0

[preset.{index}.options]

custom_template/debug="{template}"
custom_template/release="{template}"
variant/extensions_support={extensions}
variant/thread_support={threads}
threads/emscripten_pool_size=16
vram_texture_compression/for_desktop=true
html/export_icon=false
html/custom_html_shell="{shell}"
progressive_web_app/enabled=false
gdnc/compile_scripts=false

"""

# The web target's page: the engine started with the arguments in the URL's
# fragment (a JSON list), each line it prints tagged O (stdout) or E
# (stderr) as a JSON string, its exit code as X<code>, and a start that
# fails as F<reason>.
WEB_SHELL = """<!DOCTYPE html>
<html><head><meta charset="utf-8"></head><body>
<canvas id="canvas"></canvas>
<script src="$GODOT_URL"></script>
<script>
const GODOT_CONFIG = $GODOT_CONFIG;
const tagged = (tag) => (...parts) => console.log(tag + JSON.stringify(parts.join(" ")));
new Engine(GODOT_CONFIG).startGame({
  args: JSON.parse(decodeURIComponent(location.hash.slice(1))),
  onPrint: tagged("O"),
  onPrintError: tagged("E"),
  onExit: (code) => console.log("X" + code),
}).catch((error) => console.log("F" + JSON.stringify(String(error))));
</script>
</body></html>
"""

# Runs pages in headless Chrome over the DevTools protocol (Node's built-in
# WebSocket), each in a window of its own so none is throttled as hidden.
# Reads {"id", "url", "timeout"} lines; writes {"id", "lines"} once the page
# prints an exit code (WEB_SHELL), fails to start, crashes, throws (a moment
# later, for what it prints after), or times out.
WEB_DRIVER = r"""
const fs = require("fs");
const readline = require("readline");
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
(async () => {
  let port;
  for (let i = 0; i < 300 && !port; i++) { try { port = fs.readFileSync(process.argv[1], "utf8").split("\n")[0]; } catch { await sleep(100); } }
  const browser = await (await fetch(`http://127.0.0.1:${port}/json/version`)).json();
  const ws = new WebSocket(browser.webSocketDebuggerUrl);
  await new Promise((r) => (ws.onopen = r));
  let next = 0;
  const pending = new Map(), pages = new Map();
  const send = (method, params = {}, sessionId) => new Promise((resolve, reject) => {
    pending.set(++next, { resolve, reject });
    ws.send(JSON.stringify({ id: next, method, params, sessionId }));
  });
  ws.onmessage = (event) => {
    const m = JSON.parse(event.data);
    if (m.id !== undefined && pending.has(m.id)) {
      const p = pending.get(m.id);
      pending.delete(m.id);
      return m.error ? p.reject(new Error(m.error.message)) : p.resolve(m.result);
    }
    const page = pages.get(m.sessionId);
    if (!page) return;
    if (m.method === "Runtime.consoleAPICalled") page.line(m.params.args.map((a) => a.value ?? a.description ?? "").join(" "));
    else if (m.method === "Runtime.exceptionThrown") page.line("EXCEPTION " + JSON.stringify(m.params.exceptionDetails).slice(0, 2000));
    else if (m.method === "Inspector.targetCrashed") page.line("CRASHED");
  };
  const run = async ({ id, url, timeout }) => {
    const lines = [];
    let finish;
    const done = new Promise((r) => (finish = r));
    const { targetId } = await send("Target.createTarget", { url: "about:blank", newWindow: true });
    const { sessionId } = await send("Target.attachToTarget", { targetId, flatten: true });
    pages.set(sessionId, { line: (text) => {
      lines.push(text);
      if (/^(X-?\d|F")/.test(text) || text === "CRASHED") finish();
      else if (text.startsWith("EXCEPTION ")) setTimeout(finish, 2000);
    } });
    const timer = setTimeout(finish, timeout);
    try {
      await send("Runtime.enable", {}, sessionId);
      await send("Inspector.enable", {}, sessionId);
      await send("Page.navigate", { url }, sessionId);
      await done;
    } finally {
      clearTimeout(timer);
      pages.delete(sessionId);
      await send("Target.closeTarget", { targetId }).catch(() => {});
    }
    process.stdout.write(JSON.stringify({ id, lines }) + "\n");
  };
  readline.createInterface({ input: process.stdin }).on("line", (line) => {
    const request = JSON.parse(line);
    run(request).catch((error) => process.stdout.write(JSON.stringify({ id: request.id, error: String(error) }) + "\n"));
  });
  process.stdout.write(JSON.stringify({ ready: true }) + "\n");
})();
"""


def run_checked(command):
    # Apple's simulator service can hang for hours; no command here needs 15 minutes.
    result = subprocess.run(command, capture_output=True, text=True, timeout=900)
    if result.returncode != 0:
        raise CheckFailed(f"{' '.join(command)} failed\n{result.stdout}{result.stderr}")
    return result.stdout


TEST_DEVICE = "gdnc-test"


def test_device():
    """The checks' simulator device, booted: one long-lived device, created
    once and left booted between runs. Booting a fresh device and shutting
    it down each run made macOS show "quit unexpectedly" for the simulated
    iOS services it killed (WidgetRenderer, intelligencetasksd...). A device
    of an older runtime is replaced. Delete it with `xcrun simctl delete
    gdnc-test` when done testing iOS."""
    runtime = newest_ios_runtime()
    devices = json.loads(run_checked(["xcrun", "simctl", "list", "devices", "--json"]))["devices"]
    udid, state = None, None
    for device_runtime, entries in devices.items():
        for entry in entries:
            if entry["name"] == TEST_DEVICE:
                if device_runtime == runtime and entry.get("isAvailable", True):
                    udid, state = entry["udid"], entry["state"]
                else:
                    subprocess.run(["xcrun", "simctl", "delete", entry["udid"]], capture_output=True)
    if udid is None:
        udid = run_checked(["xcrun", "simctl", "create", TEST_DEVICE, "com.apple.CoreSimulator.SimDeviceType.iPhone-17", runtime]).strip()
    if state != "Booted":
        run_checked(["xcrun", "simctl", "bootstatus", udid, "-b"])  # Boots it, and waits until it is ready.
    return udid


def newest_ios_runtime():
    """The identifier of the newest installed iOS simulator runtime."""
    runtimes = json.loads(run_checked(["xcrun", "simctl", "list", "runtimes", "--json"]))["runtimes"]
    ios = [runtime for runtime in runtimes if runtime.get("platform") == "iOS" and runtime.get("isAvailable")]
    if not ios:
        raise CheckFailed("no iOS simulator runtime is installed (xcodebuild -downloadPlatform iOS)")
    return max(ios, key=lambda runtime: [int(part) for part in runtime["version"].split(".")])["identifier"]


def write_xcframework(path, libraries):
    """An .xcframework at ``path`` of the dynamic libraries ``libraries``
    ({library identifier: file}), as `gdnc build --target ios` writes it."""
    shutil.rmtree(path, ignore_errors=True)
    entries = []
    for identifier, library in libraries.items():
        (path / identifier).mkdir(parents=True)
        shutil.copy2(library, path / identifier / Path(library).name)
        entry = {"BinaryPath": Path(library).name, "LibraryIdentifier": identifier, "LibraryPath": Path(library).name,
                 "SupportedArchitectures": ["arm64"], "SupportedPlatform": identifier.split("-")[0]}
        if identifier.endswith("-simulator"):
            entry["SupportedPlatformVariant"] = "simulator"
        entries.append(entry)
    with open(path / "Info.plist", "wb") as f:
        plistlib.dump({"AvailableLibraries": entries, "CFBundlePackageType": "XFWK", "XCFrameworkFormatVersion": "1.0"}, f)


TARGETS = ("host", "ios-simulator", "android-arm64", *linux_check.ARCHITECTURES, "windows-x86_64", "windows-x86_32", "web", "web-threads", "web-side", "web-threads-side")
WINDOWS_BUNDLE = REPO / "build" / "windows"
WEB_TEMPLATES = REPO / "build" / "web-spike" / "templates"


def target(name, project, release=False, verify=False, names_kept=False):
    """The target called ``name`` (one of TARGETS) for ``project``; with
    ``verify`` the host's library checks the compiler's proofs. ``names_kept``:
    conformance.py's second release run, which has a Windows bundle of its own."""
    config = "template_release" if release else "template_debug"
    if name == "host":
        return Host(project, config, verify)
    if name.startswith("windows-"):
        return Windows(project, name, config, names_kept)
    if name == "ios-simulator":
        return IOSSimulator(project, config)
    if name == "android-arm64":
        return Android(project, config)
    if name.startswith("web"):
        return Web(project, name, config)
    return Linux(project, name, config)


def self_test():
    logged = "res://runtime/x.gd:12:f(): Invalid call. Invalid call."
    assert desktop_error("script", logged) == "SCRIPT ERROR: Invalid call. Invalid call.\n   at: f (res://runtime/x.gd:12)", desktop_error("script", logged)
    assert desktop_error("error", "not an error line") == "not an error line"
    with tempfile.TemporaryDirectory() as tmp:
        library = Path(tmp) / "lib.dylib"
        library.write_bytes(b"x")
        write_xcframework(Path(tmp) / "a.xcframework", {"ios-arm64-simulator": library})
        info = plistlib.loads((Path(tmp) / "a.xcframework" / "Info.plist").read_bytes())
        assert info["AvailableLibraries"][0]["SupportedPlatform"] == "ios", info
        assert info["AvailableLibraries"][0]["SupportedPlatformVariant"] == "simulator", info
        assert (Path(tmp) / "a.xcframework" / "ios-arm64-simulator" / "lib.dylib").exists()
    linux = target("linux-arm32", Path("/p"))
    linux.container = "c"
    assert linux.command("res://t.gd", True) == ["docker", "exec", "c", "/w/conformance-arm32-debug-compiled/game", "--headless", "--", "res://t.gd"]
    assert linux.command("res://t.gd", False)[3] == "/w/conformance-arm32-debug-interpreted/game"
    released = target("linux-x86_64", Path("/p"), release=True)
    assert released.config == "template_release" and released.template.name == "linux_release.x86_64", released.template
    assert released.export_flag == "--export-release" and released.export_folder(True).name == "conformance-x86_64-release-compiled"
    android = target("android-arm64", Path("/p"), release=True)
    android.adb = "adb"
    assert android.config == "template_release" and android.template.name == "android_release.apk", android.template
    assert android.command("res://t.gd", True)[-3:] == ["--esa", "command_line_params", "--headless,--,res://t.gd"]
    match = LOGCAT_LINE.match("E/godot   ( 4711): ERROR: a: b\r")
    assert match and (match["level"], match["text"]) == ("E", "ERROR: a: b"), match
    windows = target("windows-x86_32", Path("/p"))
    assert windows.template.name == "windows_debug_x86_32.exe" and windows.results_file.name == "results-x86_32.json"
    released = target("windows-x86_64", Path("/p"), release=True)
    assert released.config == "template_release" and released.template.name == "windows_release_x86_64.exe", released.template
    assert released.folder_name == "x86_64-release" and released.results_file.name == "results-x86_64-release.json"
    assert target("windows-x86_64", Path("/p"), release=True, names_kept=True).folder_name == "x86_64-release-names"
    released = target("ios-simulator", Path("/p"), release=True)
    assert released.config == "template_release" and released.export_flag == "--export-release"
    web = target("web", Path("/p"), release=True)
    assert target("web-threads-side", Path("/p"), release=True).template.name == "web_dlink_release.zip"
    assert target("web", Path("/p"), release=False).template.name == "web_dlink_nothreads_debug.zip"
    assert web.template.name == "web_nothreads_release.zip" and web.export_flag == "--export-release", web.template
    windows.recorded = {"timeout": 60, "results": {"res://t.gd": {"interpreted": {"code": 0, "stdout": "a\n", "stderr": ""}, "compiled": {"code": None}}}}
    assert windows.run("res://t.gd", False).stdout == "a\n"
    try:
        windows.run("res://t.gd", True)
        raise AssertionError("a run that timed out on Windows must time out here")
    except subprocess.TimeoutExpired:
        pass
    try:
        windows.run("res://t.gd", True, verbose=True)
        raise AssertionError("a run missing from the results must fail")
    except CheckFailed:
        pass
    assert web_result("t", ['O"IndexedDB not available: x"', 'O"a"', 'E"ERROR: x"', 'O"b"', "X0"], 1).stdout == "a\nb\n"
    crashed = web_result("t", ['O"a"', 'F"RuntimeError: null function"'], 1)
    assert crashed.returncode == -6 and "null function" in crashed.stderr, crashed
    try:
        web_result("t", ['O"a"'], 1)
        raise AssertionError("a page that never exits must time out")
    except subprocess.TimeoutExpired:
        pass
    host = target("host", Path("/p"))
    host.apps = {False: Path("/a/I.app/Contents/MacOS/I"), True: Path("/a/C.app/Contents/MacOS/C")}
    assert host.command("res://t.gd", False, verbose=True) == ["/a/I.app/Contents/MacOS/I", "--headless", "--verbose", "--", "res://t.gd"]
    assert host.command("res://t.gd", True)[0] == "/a/C.app/Contents/MacOS/C"
    # Log lines that arrive together are all read, none left waiting for the next.
    with tempfile.TemporaryDirectory() as folder:
        xcrun = Path(folder) / "xcrun"
        entries = "".join(json.dumps({"eventMessage": text, "messageType": "Default"}) + "\\n" for text in ("one", "two"))
        xcrun.write_text(f"""#!/bin/sh
case "$*" in
*"log stream"*) echo Filtering; sleep 0.5; printf '{entries}'; exec sleep 10 ;;
*launch*) echo "app: {os.getpid()}" ;;
esac
""")
        xcrun.chmod(0o755)
        path = os.environ["PATH"]
        os.environ["PATH"] = f"{folder}:{path}"
        try:
            lines, errors, code = simulator_run("device", "app", ["xcrun", "simctl", "launch"], lambda lines: "two" in lines, 4)
        finally:
            os.environ["PATH"] = path
        assert (lines, errors, code) == (["one", "two"], [], 0), (lines, errors, code)
    print("PASS self-test")


if __name__ == "__main__":
    if sys.argv[1:] == ["--self-test"]:
        self_test()
        sys.exit(0)
    print(__doc__)
    sys.exit(1)
