#!/usr/bin/env python3
"""Build a game's GDNC module with the bundled zig toolchain (requirements.md §4.1 D3).

Compiles godot-cpp, the runtime bridge (bridge/src) and a project's generated
C++ (`gdnc emit` output) into one GDExtension library with `zig c++`, for any
supported target from any host. SCons is not involved: the bridge's SCons
build stays the development build, and this is the export build.

Usage:
    python3 tools/zig_build.py --target macos-arm64 --config template_debug \\
        --compiled build/emit/spike1 --out <library>
    python3 tools/zig_build.py --self-test

Object files are cached in build/zig/<target>/<config>/obj/, and all are
rebuilt when the compiler flags change.
shortcut: otherwise an object is rebuilt only when its source is newer, or
when any header is newer than it; there is no per-file dependency scan.
Delete build/zig if in doubt.
"""

import argparse
import contextlib
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.request
import xml.etree.ElementTree as ElementTree
import zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

try:
    import fcntl
except ImportError:  # Windows
    fcntl = None

sys.path.insert(0, str(Path(__file__).resolve().parent))
import godot_version  # noqa: E402
import release_notes  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
GODOT_CPP = REPO / "thirdparty" / "godot-cpp"
BRIDGE_SRC = REPO / "bridge" / "src"
ZIG_DIR = REPO / "build" / "zig"
ZIG_CACHE = REPO / "build" / "zig-cache"  # zig's own cache (prune_zig_cache())
# Every zig the tools run (they all import this module) caches here, not in
# ~/.cache/zig, where zig's copies of everything it builds pile up unseen.
for _variable in ("ZIG_GLOBAL_CACHE_DIR", "ZIG_LOCAL_CACHE_DIR"):
    os.environ.setdefault(_variable, str(ZIG_CACHE))
GEN_DIR = ZIG_DIR / "gen"

# GDNC target name -> target triple, Godot platform name, library suffix,
# and the platform defines and flags from thirdparty/godot-cpp/tools/<platform>.py,
# with the engine's own x86 instruction sets (X86_64 and X86_32 below).
# glibc 2.28 and macOS 11 are conservative floors that Godot's own
# official builds also run on; iOS 15 and visionOS 26 are Godot's own
# minimums (platform/ios/detect.py, platform/visionos/detect.py).
# The x86 instruction sets Godot itself is built with, on every platform
# (thirdparty/godot/SConstruct): compiled code may use what the engine
# already requires, and on 32-bit x86 it must do float maths in SSE as the
# engine does, not in x87 registers, whose extra precision and NaNs give
# other results.
X86_64 = ["-msse4.2", "-mpopcnt"]
X86_32 = ["-msse2", "-mfpmath=sse", "-mstackrealign"]
APPLE_EMBEDDED_DEFINES = ["IOS_ENABLED", "UNIX_ENABLED"]
VISIONOS_DEFINES = ["VISIONOS_ENABLED", "APPLE_EMBEDDED_ENABLED", "UNIX_ENABLED"]
ANDROID_DEFINES = ["ANDROID_ENABLED", "UNIX_ENABLED"]
TARGETS = {
    "macos-arm64": ("aarch64-macos.11.0", "macos", ".dylib", ["MACOS_ENABLED", "UNIX_ENABLED"], []),
    "macos-x86_64": ("x86_64-macos.11.0", "macos", ".dylib", ["MACOS_ENABLED", "UNIX_ENABLED"], X86_64),
    "linux-x86_64": ("x86_64-linux-gnu.2.28", "linux", ".x86_64.so", ["LINUX_ENABLED", "UNIX_ENABLED"], X86_64),
    "linux-arm64": ("aarch64-linux-gnu.2.28", "linux", ".arm64.so", ["LINUX_ENABLED", "UNIX_ENABLED"], []),
    "linux-x86_32": ("x86-linux-gnu.2.28", "linux", ".x86_32.so", ["LINUX_ENABLED", "UNIX_ENABLED"], ["-march=i686", *X86_32]),
    "linux-arm32": ("arm-linux-gnueabihf.2.28", "linux", ".arm32.so", ["LINUX_ENABLED", "UNIX_ENABLED"], []),
    "windows-x86_64": ("x86_64-windows-gnu", "windows", ".x86_64.dll", ["WINDOWS_ENABLED"], X86_64),
    "windows-arm64": ("aarch64-windows-gnu", "windows", ".arm64.dll", ["WINDOWS_ENABLED"], []),
    "windows-x86_32": ("x86-windows-gnu", "windows", ".x86_32.dll", ["WINDOWS_ENABLED"], ["-march=i686", *X86_32]),
    # Built with Xcode's clang (SDKS below): zig's C++ headers do not work
    # with Apple's mobile SDKs, and these exports need Xcode anyway.
    "ios-arm64": ("arm64-apple-ios15.0", "ios", ".dylib", APPLE_EMBEDDED_DEFINES, []),
    "ios-simulator-arm64": ("arm64-apple-ios15.0-simulator", "ios", ".dylib", APPLE_EMBEDDED_DEFINES, []),
    "visionos-arm64": ("arm64-apple-xros26.0", "visionos", ".dylib", VISIONOS_DEFINES, []),
    "visionos-simulator-arm64": ("arm64-apple-xros26.0-simulator", "visionos", ".dylib", VISIONOS_DEFINES + ["VISIONOS_SIMULATOR"], []),
    # Android API 24, Godot's minimum (platform/android/detect.py), against
    # the NDK's system headers and libraries (android_sysroot()).
    "android-arm64": ("aarch64-linux-android.24", "android", ".arm64.so", ANDROID_DEFINES, []),
    "android-arm32": ("arm-linux-androideabi.24", "android", ".arm32.so", ANDROID_DEFINES, ["-mcpu=generic+v7a+neon"]),
    "android-x86_64": ("x86_64-linux-android.24", "android", ".x86_64.so", ANDROID_DEFINES, X86_64),
    "android-x86_32": ("x86-linux-android.24", "android", ".x86_32.so", ANDROID_DEFINES, ["-march=i686", *X86_32]),
    # Emscripten side modules, which zig cannot build (emscripten()): one for
    # each kind of Godot web template, as code built without threads cannot
    # be linked with code built for them. SIMD as the engine is built
    # (platform/web/detect.py).
    "web-nothreads": ("wasm32-unknown-emscripten", "web", ".nothreads.wasm", ["WEB_ENABLED", "UNIX_ENABLED"], ["-msimd128"]),
    "web-threads": ("wasm32-unknown-emscripten", "web", ".threads.wasm", ["WEB_ENABLED", "UNIX_ENABLED"], ["-msimd128", "-pthread"]),
}

# The NDK's name for each Android target's system folders.
NDK_TRIPLES = {
    "android-arm64": "aarch64-linux-android",
    "android-arm32": "arm-linux-androideabi",
    "android-x86_64": "x86_64-linux-android",
    "android-x86_32": "i686-linux-android",
}
ANDROID_API = 24
NDK_REPOSITORY = "https://dl.google.com/android/repository/"

# Apple SDK (`xcrun --sdk`) per target built with Xcode's clang.
SDKS = {
    "ios-arm64": "iphoneos",
    "ios-simulator-arm64": "iphonesimulator",
    "visionos-arm64": "xros",
    "visionos-simulator-arm64": "xrsimulator",
}

CONFIGS = ("template_debug", "template_release")
# A web release build whose code is linked into the engine itself rather than
# loaded beside it (tools/build_web_engine.py).
LINKED = "linked"


def configs(target):
    """The kinds of build ``target`` has."""
    return (*CONFIGS, LINKED) if is_web(target) else CONFIGS


def library_name(target, config):
    """The file name the project's .gdextension expects, e.g. libgdnc.linux.template_debug.arm64.so.

    Linux and Windows names carry the CPU architecture; the Apple names do not
    (a macOS library may be universal; iOS and visionOS slices go into one
    .xcframework).
    """
    _, platform, suffix, _, _ = TARGETS[target]
    return f"libgdnc.{platform}.{config}{suffix}"


def bits(target):
    """The target's word size: godot-cpp's bindings differ for 32-bit builds
    (the sizes of the engine's types, extension_api.json's builtin_class_sizes)."""
    return 32 if target.endswith(("x86_32", "arm32")) or is_web(target) else 64


def gen_dir(target):
    """Where godot-cpp's generated bindings for ``target``'s word size go."""
    return GEN_DIR if bits(target) == 64 else ZIG_DIR / "32" / "gen"


def is_mach_o(target):
    """Apple targets: Mach-O libraries, symbols with a leading underscore, dSYMs."""
    return TARGETS[target][1] in ("macos", "ios", "visionos")


def is_web(target):
    """Emscripten side modules (wasm32)."""
    return TARGETS[target][1] == "web"


def emscripten_version():
    """The Emscripten version Godot's official web templates are built with.

    A side module must be built with the same one: Emscripten keeps no
    stable ABI between versions.
    """
    workflow = (REPO / "thirdparty" / "godot" / ".github" / "workflows" / "web_builds.yml").read_text(encoding="utf-8")
    return re.search(r"EM_VERSION: ([\d.]+)", workflow).group(1)


def emscripten():
    """The command that runs em++, from the emsdk folder EMSDK names or the
    development one (build/web-spike/emsdk). Run through the emsdk's own
    Python, as compiler/tools/gdnc_cli.gd does (_emscripten_in())."""
    emsdk = Path(os.environ.get("EMSDK") or REPO / "build" / "web-spike" / "emsdk")
    script = emsdk / "upstream" / "emscripten" / "em++.py"
    if not script.exists():
        raise RuntimeError(f"no Emscripten in {emsdk}: install emsdk {emscripten_version()} there, or set EMSDK to its folder")
    version = json.loads((script.parent / "emscripten-version.txt").read_text())
    if version != emscripten_version():
        raise RuntimeError(f"{emsdk} holds Emscripten {version}; Godot's web templates need {emscripten_version()}")
    pythons = [*(emsdk / "python").glob("*/bin/python3"), *(emsdk / "python").glob("*/python.exe")]
    # The newest, by number: an updated emsdk keeps its older ones.
    python = max(pythons, key=lambda path: [int(n) for n in re.findall(r"\d+", path.relative_to(emsdk / "python").parts[0])], default=sys.executable)
    return [str(python), "-E", str(script)]


def compiler(target):
    """The C++ compiler command for ``target``: zig, Xcode's clang for its SDK, or Emscripten."""
    if is_web(target):
        return emscripten()
    return ["xcrun", "--sdk", SDKS[target], "clang++"] if target in SDKS else ["zig", "c++"]


def ndk_version():
    """The NDK version Godot's own Android build uses (platform/android/detect.py)."""
    detect = (REPO / "thirdparty" / "godot" / "platform" / "android" / "detect.py").read_text()
    return re.search(r'def get_ndk_version\(\):\s*return "([\d.]+)"', detect).group(1)


def android_sysroot():
    """The NDK's system headers and libraries for Android API 24, downloaded once.

    zig has no Android C library, so Android builds compile against the
    NDK's: its headers (include/, with one folder per target) and, per
    target, the API 24 stub libraries and start files (lib/<triple>/). Only
    those are taken from the NDK archive, which is then deleted, and they
    ship in the Android runtime packs, so neither GDNC's users nor its
    builders need the NDK installed. The NDK's C++ headers are left out:
    zig compiles its own libc++, linked statically, as Godot links the
    NDK's. Files whose names differ only in case (a few Linux netfilter
    headers) are kept once, so the folder is the same on every filesystem.
    """
    version = ndk_version()
    root = ZIG_DIR.parent / "android" / f"ndk-{version}"
    if (root / "NOTICE").exists():
        return root
    with urllib.request.urlopen(NDK_REPOSITORY + "repository2-3.xml") as response:
        manifest = ElementTree.fromstring(response.read())
    package = next(p for p in manifest.iter("remotePackage") if p.get("path") == f"ndk;{version}")
    archive = next(a for a in package.iter("archive") if a.findtext("host-os") == "linux")
    name, sha1 = archive.findtext("complete/url"), archive.findtext("complete/checksum")
    shutil.rmtree(root, ignore_errors=True)
    root.mkdir(parents=True)
    download = root.parent / name
    try:
        urllib.request.urlretrieve(NDK_REPOSITORY + name, download)
        digest = hashlib.sha1()
        with open(download, "rb") as f:
            for chunk in iter(lambda: f.read(1 << 20), b""):
                digest.update(chunk)
        if digest.hexdigest() != sha1:
            raise RuntimeError(f"{name}: SHA-1 mismatch")
        sysroot = "toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/"
        seen = set()
        with zipfile.ZipFile(download) as zf:
            for entry in zf.infolist():
                path = entry.filename.split("/", 1)[1]  # Without the android-ndk-<release>/ folder.
                if path == "NOTICE":
                    target = root / "NOTICE"
                elif path.startswith(sysroot + "include/") and not path.startswith(sysroot + "include/c++/"):
                    target = root / path[len(sysroot):]
                elif any(path.startswith(f"{sysroot}lib/{triple}/{ANDROID_API}/") for triple in NDK_TRIPLES.values()):
                    triple = path[len(sysroot) + 4:].split("/")[0]
                    target = root / "lib" / triple / path.rsplit("/", 1)[1]
                else:
                    continue
                if entry.is_dir() or str(target).lower() in seen:
                    continue
                seen.add(str(target).lower())
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(zf.read(entry))
    except BaseException:
        shutil.rmtree(root, ignore_errors=True)
        raise
    finally:
        download.unlink(missing_ok=True)
    return root


def libc_file(target, sysroot, out):
    """Write zig's libc paths file (`zig libc`) for the Android ``target``'s
    folders in ``sysroot`` (android_sysroot()'s layout) to ``out``."""
    triple = NDK_TRIPLES[target]
    lib = Path(sysroot) / "lib" / triple
    out = Path(out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(
        f"include_dir={Path(sysroot) / 'include'}\nsys_include_dir={Path(sysroot) / 'include' / triple}\n"
        f"crt_dir={lib}\ncc_dir={lib}\nmsvc_lib_dir=\nkernel32_lib_dir=\ndarwin_sdk_dir=\n"
    )
    return out


# Extra lld-link options for every Windows link (zig takes no -Wl for them;
# lld-link reads _LINK_). zig drops --gc-sections there, and lld-link removes
# unused sections whenever zig writes no .pdb (-s): that also removes the
# static constructors that register godot-cpp's engine classes, each tied to
# a variable nothing reads, so every wrapped engine object then printed
# "Cannot find instance binding callbacks". Keep in sync with WINDOWS_LINK in
# compiler/tools/gdnc_cli.gd.
WINDOWS_LINK = "/OPT:NOREF"


def environment(target):
    """The environment compiler commands for ``target`` run in: for Android,
    ZIG_LIBC names the NDK's system folders; for Windows, _LINK_ gives
    lld-link WINDOWS_LINK."""
    env = dict(os.environ)
    env.pop("_LINK_", None)
    if target.startswith("windows-"):
        env["_LINK_"] = WINDOWS_LINK
    if target in NDK_TRIPLES:
        env["ZIG_LIBC"] = str(libc_file(target, android_sysroot(), ZIG_DIR / target / "libc.txt"))
    return env


# C runtime start objects zig builds once per target (crt1.o, crti.o, Scrt1.o,
# MinGW's crt2.obj and dllcrt2.obj).
START_OBJECT = re.compile(r"^(dll|S)?crt\w*\.(o|obj)$")


def prune_zig_cache(cache=None, build_dir=None):
    """Prune zig's cache to what is slow to rebuild and does not grow with
    builds: the C and C++ runtimes zig builds once per target (archives and
    C runtime start objects such as MinGW's crt2.obj) and the versioned C
    library stubs it links against, with their manifests.
    The rest copies an object or library a build compiled or linked (its
    manifest names a file under ``build_dir``) and would pile up with every
    build. zig keeps it all, by default in ~/.cache/zig, and deletes none.
    compiler/tools/gdnc_cli.gd prunes a project's cache the same way."""
    cache = Path(cache or ZIG_CACHE)
    build_dir = str(build_dir or REPO)
    # Android's runtimes name the NDK's headers, which are not a build's.
    # Dropped for those, libunwind.a was built again, from the one object
    # whose manifest names no header and so had outlived it.
    sysroots = str(Path(build_dir) / "build" / "android") + "/"
    for manifest in (cache / "h").glob("*"):
        if build_dir in manifest.read_text(errors="replace").replace(sysroots, ""):
            manifest.unlink()
    for entry in (cache / "o").glob("*"):
        # A start object's manifest outlives a pruned entry, and zig then
        # links a file that is gone.
        if not any(file.suffix in (".a", ".lib") or re.search(r"\.so\.\d+$", file.name) or START_OBJECT.match(file.name) for file in entry.iterdir()):
            shutil.rmtree(entry, ignore_errors=True)
    shutil.rmtree(cache / "tmp", ignore_errors=True)


def include_flags(target):
    """-I flags for compiling against godot-cpp (with generated bindings) and the bridge."""
    paths = [GODOT_CPP / "include", gen_dir(target) / "include", GODOT_CPP / "gdextension", BRIDGE_SRC]
    return [f"-I{path}" for path in paths]


def compile_flags(target, config):
    """Flags matching godot-cpp's own build for ``target`` and ``config``.

    Keep these in sync with thirdparty/godot-cpp/tools/godotcpp.py (the
    CPPDEFINES block after "Configuration of build targets") and
    tools/common_compiler_flags.py on Godot upgrades (docs/UPGRADING.md).
    """
    triple, _, _, platform_defines, platform_flags = TARGETS[target]
    defines = ["GDEXTENSION", *([] if target == "web-nothreads" else ["THREADS_ENABLED"]), "NDEBUG", *platform_defines]
    if config == "template_debug":
        defines.append("DEBUG_ENABLED")
    flags = [
        # em++ has one target, and as thirdparty/godot-cpp/tools/web.py.
        *([*([] if config == LINKED else ["-sSIDE_MODULE=2"]), "-sSUPPORT_LONGJMP=wasm"] if is_web(target) else ["-target", triple]),
        "-std=c++17",
        "-fno-exceptions",
        "-fvisibility=hidden",
        "-ffunction-sections",
        "-fdata-sections",
        # zig enables UBSan by default; godot-cpp refuses it unless
        # UBSAN_ENABLED is defined, and its own builds leave it off.
        "-fno-sanitize=undefined",
        # Round every float operation separately, as Godot's own builds do
        # (platform/*/detect.py): a fused multiply-add would give compiled
        # code different results from the interpreter.
        "-ffp-contract=off",
        # No debug info, as godot-cpp's template builds (debug_symbols=no);
        # zig would otherwise emit it (a 75 MB .so, a .pdb on Windows).
        "-g0",
        "-O2" if config == "template_debug" else "-O3",
        *platform_flags,
    ]
    if not target.startswith("windows-") and config != LINKED:
        flags.append("-fPIC")
    return flags + [f"-D{define}" for define in defines] + include_flags(target)


def generate_bindings(word_bits=64):
    """Generate godot-cpp's bindings for the pinned API and ``word_bits``
    (gen_dir()), again whenever the API changes."""
    api = godot_version.api_file()
    interface = GODOT_CPP / "gdextension" / "gdextension_interface.json"
    out = GEN_DIR if word_bits == 64 else ZIG_DIR / "32" / "gen"
    # Keyed by content, not path: a beta-to-RC upgrade keeps the file name.
    digest = hashlib.sha256(api.read_bytes() + interface.read_bytes()).hexdigest()
    stamp = out / ".api"
    if stamp.exists() and stamp.read_text() == digest and (out / "src").exists():
        return
    # In a process of its own: the generator collects classes in module
    # globals, so a second run in one process would list each twice.
    script = (
        "import sys, binding_generator\n"
        "binding_generator.generate_bindings(sys.argv[1], sys.argv[2], use_template_get_node=True,"
        " bits=sys.argv[3], precision='single', output_dir=sys.argv[4])\n"
    )
    # The generator writes into <output_dir>/gen.
    subprocess.run([sys.executable, "-c", script, str(api), str(interface), str(word_bits), str(out.parent)],
                   cwd=GODOT_CPP, check=True, capture_output=True)
    stamp.write_text(digest)


def sources(target, compiled):
    """Every C++ source of the module for ``target``."""
    files = sorted((GODOT_CPP / "src").rglob("*.cpp")) + sorted((gen_dir(target) / "src").rglob("*.cpp"))
    files += sorted(BRIDGE_SRC.glob("*.cpp"))
    if compiled is not None:
        files += sorted(Path(compiled).glob("*.cpp"))
    return files


def newest_header_time(roots):
    """Modification time of the newest header under ``roots``."""
    return max((path.stat().st_mtime for root in roots for path in root.rglob("*") if path.suffix in (".h", ".hpp", ".inc")), default=0)


def is_binding_source(source, target):
    """Whether ``source`` is godot-cpp's own (its sources or generated bindings), which includes only godot-cpp."""
    source = Path(source).resolve()
    return source.is_relative_to(GODOT_CPP / "src") or source.is_relative_to(gen_dir(target).resolve() / "src")


def object_path(source, obj_dir):
    """Where the object for ``source`` goes, mirroring its path in the repository."""
    source = Path(source).resolve()
    relative = source.relative_to(REPO) if source.is_relative_to(REPO) else Path(*source.parts[1:])
    return obj_dir / relative.with_suffix(".o")


def run(command, env=None):
    """Run a command; return (ok, combined output)."""
    result = subprocess.run(command, capture_output=True, text=True, env=env)
    return result.returncode == 0, result.stdout + result.stderr


def build(target, config, compiled, out, debug_info=False):
    """Build the module for ``target`` and ``config`` from the generated code in ``compiled``, to ``out``.

    With ``debug_info``, the generated code and the bridge (not godot-cpp)
    are compiled with debug info, which then goes into a separate file next
    to the library, which itself is stripped of it (requirements.md §8.7;
    docs/debugging.md): ``<out>.dSYM`` on macOS; on Linux
    ``.build-id/<xx>/<rest>.debug`` in the library's directory, the layout
    gdb finds by the library's build ID (`set debug-file-directory <dir>`).
    Godot exports only resources and skips dot-directories, so these files
    never ship.
    shortcut: Windows .pdb files are not produced yet.
    """
    if target not in TARGETS or config not in CONFIGS:
        raise ValueError(f"unknown target or config: {target} {config}")
    if debug_info and (target.startswith("windows-") or is_web(target)):
        raise ValueError("separate debug info is not supported for Windows and the web yet")
    with build_lock():
        generate_bindings(bits(target))
        obj_dir = ZIG_DIR / target / config / ("obj-debuginfo" if debug_info else "obj")
        # Debug info for the code GDNC owns; godot-cpp stays as its own builds are.
        debug_roots = [Path(compiled).resolve(), BRIDGE_SRC.resolve()] if debug_info else []
        objects = compile_objects(target, config, sources(target, compiled), obj_dir, debug_roots)
        link(target, config, objects, obj_dir, out, debug_info)
        prune_zig_cache()


@contextlib.contextmanager
def build_lock():
    """One build() at a time, across processes: builds share the generated
    bindings and zig's cache, which each prunes when done (checks running at
    the same time: tools/regress.py). Not on Windows, where none do."""
    ZIG_DIR.mkdir(parents=True, exist_ok=True)
    with open(ZIG_DIR / "build.lock", "w") as lock:
        if fcntl is not None:
            fcntl.flock(lock, fcntl.LOCK_EX)
        yield


def compile_objects(target, config, files, obj_dir, debug_roots=()):
    """Compile ``files`` into ``obj_dir``, in parallel; return the object paths.

    Files under one of ``debug_roots`` are compiled with debug info.
    """
    # The source paths in the runtime's error macros (__FILE__) relative to
    # the repository, so games do not carry the build machine's paths. Here,
    # not in compile_flags(): flags.json, and so the toolchain's VERSION,
    # must not depend on where the toolchain was built.
    flags = [*compile_flags(target, config), f"-fmacro-prefix-map={REPO}/="]
    debug_flags = [flag if flag != "-g0" else "-g" for flag in flags]
    # The bridge's functions start on a 64-byte boundary, so code placement
    # cannot move a runtime function the game's code calls when code before
    # it grows or shrinks (identical code otherwise ran 3 to 9 % slower or
    # faster after unrelated changes; docs/benchmarks.md). Not godot-cpp's
    # or the game's: aligning every function was slower
    # (docs/benchmarks-history.md).
    bridge_flags = ["-falign-functions=64", f"-DGDNC_VERSION={release_notes.current_version()}"]
    # godot-cpp never includes the bridge's headers, so a bridge change
    # recompiles only the bridge and generated code, not godot-cpp too.
    binding_roots = [GODOT_CPP / "include", gen_dir(target) / "include", GODOT_CPP / "gdextension"]
    binding_headers = newest_header_time(binding_roots)
    headers = max(binding_headers, newest_header_time([BRIDGE_SRC]))
    # Objects built with other flags are stale, whatever their time.
    flags_file = obj_dir / "flags.txt"
    if not flags_file.exists() or flags_file.read_text() != " ".join(flags + bridge_flags):
        binding_headers = headers = float("inf")
        # Gone until every object has the new flags: a build stopped before
        # that leaves some of each.
        flags_file.unlink(missing_ok=True)

    jobs = []
    objects = []
    for source in files:
        obj = object_path(source, obj_dir)
        objects.append(obj)
        newest = binding_headers if is_binding_source(source, target) else headers
        if not obj.exists() or obj.stat().st_mtime < max(source.stat().st_mtime, newest):
            obj.parent.mkdir(parents=True, exist_ok=True)
            own = any(Path(source).resolve().is_relative_to(root) for root in debug_roots)
            bridge = bridge_flags if Path(source).resolve().is_relative_to(BRIDGE_SRC.resolve()) else []
            jobs.append([*compiler(target), *(debug_flags if own else flags), *bridge, "-c", str(source), "-o", str(obj)])
    with ThreadPoolExecutor(max_workers=os.cpu_count()) as pool:
        env = environment(target)
        for job, (ok, output) in zip(jobs, pool.map(lambda job: run(job, env), jobs)):
            if not ok:
                # The compiler may leave an empty object, newer than its
                # source: the next build would take it as up to date.
                Path(job[-1]).unlink(missing_ok=True)
                raise RuntimeError(f"compile failed:\n{output[-4000:]}")
    obj_dir.mkdir(parents=True, exist_ok=True)
    flags_file.write_text(" ".join(flags + bridge_flags))
    return objects


def link_flags(target, config, strip=True):
    """Flags for linking the module for ``target`` and ``config`` (without -o and inputs).

    `gdnc build` reads these from the toolchain bundle (tools/package_toolchain.py).
    """
    if config == LINKED:
        # The rest are the engine's own, which its pieces bring
        # (tools/build_web_engine.py, LINK_FLAGS). -Os as the engine is
        # linked: at -O3 binaryen would work on the whole engine again.
        return ["-Os", "-Wl,-s"]
    if is_web(target):
        # Godot's own side module exports as little (SIDE_MODULE=2: only what
        # entry_link_flags() names). The output's kind is given, as em++ would
        # guess it from the name, which an export ends in .new. em++ leaves
        # out the symbol names unless -g asks for them. Debug links at the
        # level debug code is compiled at: -O3 takes 7 s more on a real game.
        return ["-sSIDE_MODULE=2", "-sSUPPORT_LONGJMP=wasm", "--oformat=wasm", "-O2" if config == "template_debug" else "-O3",
                *(["-pthread"] if target == "web-threads" else [])]
    flags = ["-target", TARGETS[target][0], "-shared"]
    if is_mach_o(target):
        flags += ["-Wl,-dead_strip"]
        if config == "template_release" and strip:
            # No local symbols, which name every compiled function (zig's
            # Mach-O linker does not take -s; -x leaves only global symbols),
            # and no debug stabs, which name object files by their path on
            # the build machine (zig's cache, in the home folder).
            flags += ["-Wl,-x", "-Wl,-S"]
    else:
        flags += ["-Wl,--gc-sections"]
        if target.startswith(("linux-", "android-")):
            # Never unmap the library: Godot dlclose()s extensions at shutdown,
            # but the static C++ runtime zig links in registers exit handlers
            # that glibc then calls from exit(), after the unmap (a crash at
            # exit, found by tools/linux_check.py).
            flags += ["-Wl,-z,nodelete"]
            if target.startswith("android-"):
                # Android 15 and later run on devices with 16 KB pages, which
                # load only libraries aligned to them (Google Play requires
                # it); zig's linker aligns x86 to 4 KB by default.
                flags += ["-Wl,-z,max-page-size=16384"]
        if strip and (config == "template_release" or target.startswith("windows-")):
            # Strip symbols. A DLL holds none: without -s zig writes them to
            # a .pdb beside it, which debug builds left in the project (and
            # in the add-on); `gdnc build --symbols` writes one on purpose.
            flags += ["-s"]
    return flags


def entry_link_flags(target):
    """Link flags that keep the bridge's entry point when it comes from the runtime archive.

    Nothing references gdnc_library_init (the engine finds it by name), so
    the linker would leave its archive member out. Mach-O and x86-32 PE
    symbols carry a leading underscore; ELF and other PE symbols do not.
    """
    if is_web(target):
        return ["-sEXPORTED_FUNCTIONS=_gdnc_library_init"]
    symbol = "_gdnc_library_init" if is_mach_o(target) or target == "windows-x86_32" else "gdnc_library_init"
    return [f"-Wl,-u,{symbol}"]


def link(target, config, objects, obj_dir, out, debug_info=False):
    """Link ``objects`` into the module ``out``, splitting debug info off if asked."""
    out = Path(out)
    out.parent.mkdir(parents=True, exist_ok=True)
    link = [*compiler(target), *link_flags(target, config, strip=not debug_info), "-o", str(out)]
    if is_web(target):
        link += entry_link_flags(target)  # Also what exports it there.
    if target.startswith("windows-"):
        # Name the import library after the DLL; zig would name it after an object file.
        link += [f"-Wl,--out-implib,{out.with_suffix('.lib')}"]
    # A response file keeps the command line short with a thousand objects.
    response = obj_dir / "objects.rsp"
    response.write_text("\n".join(str(obj) for obj in objects))
    objects_arg = [f"@{response}"]
    if debug_info and target.startswith("linux-"):
        # zig objcopy cannot split this ELF, so link twice with one explicit
        # build ID: once with debug info, as the debug file, once without.
        build_id = hashlib.sha1("\n".join(f"{obj}:{obj.stat().st_mtime_ns}" for obj in objects).encode()).hexdigest()
        debug = out.parent / ".build-id" / build_id[:2] / f"{build_id[2:]}.debug"
        debug.parent.mkdir(parents=True, exist_ok=True)
        link += [f"-Wl,--build-id=0x{build_id}"]
        ok, output = run([str(debug) if arg == str(out) else arg for arg in link] + objects_arg, environment(target))
        if not ok:
            raise RuntimeError(f"link (debug file) failed:\n{output[-4000:]}")
        link += ["-Wl,--strip-debug"]
    ok, output = run(link + objects_arg, environment(target))
    if not ok:
        raise RuntimeError(f"link failed:\n{output[-4000:]}")

    if debug_info and is_mach_o(target):
        split_debug_info(out)
    if is_mach_o(target):
        ensure_adhoc_signature(out)


def link_web_template(target, compiled, engine, template, out):
    """Link the code in ``compiled`` and the module into the web engine in the
    folder ``engine`` (tools/build_web_engine.py), and write ``out``: the
    standard web template ``template`` with that engine in place of its own.
    As `gdnc build --web-template` does (compiler/tools/gdnc_cli.gd)."""
    engine = Path(engine).resolve()
    with build_lock(), tempfile.TemporaryDirectory(prefix="gdnc-web-link-") as folder:
        generate_bindings(bits(target))
        obj_dir = ZIG_DIR / target / LINKED / "obj"
        objects = compile_objects(target, LINKED, sources(target, compiled), obj_dir)
        response = obj_dir / "objects.rsp"
        response.write_text("\n".join(str(obj) for obj in objects))
        flags = [flag.replace("{engine}", str(engine)) for flag in (engine / "LINK_FLAGS").read_text().splitlines()]
        ok, output = run([*compiler(target), *link_flags(target, LINKED), f"@{response}", "-Wl,--whole-archive", str(engine / "engine.a"), "-Wl,--no-whole-archive",
                          *flags, "-o", f"{folder}/godot.js"], environment(target))
        if not ok:
            raise RuntimeError(f"link failed:\n{output[-4000:]}")
        linked = {"godot.js": (Path(folder) / "godot.js").read_bytes() + b"\n" + (engine / "engine.js").read_bytes(),
                  "godot.wasm": (Path(folder) / "godot.wasm").read_bytes()}
    with zipfile.ZipFile(template) as source, zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as made:
        for name in source.namelist():
            made.writestr(name, linked.get(name) or source.read(name))


def runtime_sources(target):
    """The sources of the prebuilt runtime: godot-cpp and the bridge, without any generated code."""
    return sources(target, None)


def build_runtime(target, config, out):
    """Archive godot-cpp and the bridge for ``target`` and ``config`` into the static library ``out``.

    The toolchain bundle ships one per target and config (tools/package_toolchain.py),
    so an export only compiles the project's generated code. The bridge's
    entry point is in the archive; `gdnc build` keeps it with -u (it is
    referenced by nothing else).
    """
    with build_lock():
        generate_bindings(bits(target))
        obj_dir = ZIG_DIR / target / config / "obj"
        objects = compile_objects(target, config, runtime_sources(target), obj_dir)
        out = Path(out)
        out.parent.mkdir(parents=True, exist_ok=True)
        out.unlink(missing_ok=True)  # `ar r` would add to an old archive.
        response = obj_dir / "runtime.rsp"
        response.write_text("\n".join(str(obj) for obj in objects))
        ok, output = run(["zig", "ar", "rcs", str(out), f"@{response}"], environment(target))
        prune_zig_cache()
        if not ok:
            raise RuntimeError(f"zig ar failed:\n{output[-4000:]}")


def split_debug_info(library):
    """macOS: move ``library``'s debug info into ``<library>.dSYM`` and strip the library."""
    library = Path(library)
    dsym = library.with_name(library.name + ".dSYM")
    shutil.rmtree(dsym, ignore_errors=True)
    # strip invalidates the signature; sign again.
    for command in (["dsymutil", str(library), "-o", str(dsym)], ["strip", "-S", str(library)], ["codesign", "--force", "-s", "-", str(library)]):
        ok, output = run(command)
        if not ok:
            raise RuntimeError(f"{command[0]} failed for {library}:\n{output}")


def ensure_adhoc_signature(library):
    """Apple Silicon only loads signed code; sign ad hoc if the linker did not."""
    ok, output = run(["codesign", "-dv", str(library)])
    if ok and "adhoc" in output:
        return
    ok, output = run(["codesign", "--force", "-s", "-", str(library)])
    if not ok:
        raise RuntimeError(f"codesign failed for {library}:\n{output}")


def self_test():
    """Check the target table and the include paths that exist before any build."""
    assert set(SDKS) <= set(TARGETS), SDKS
    assert {target.split("-")[0] for target in TARGETS} == {"macos", "linux", "windows", "ios", "visionos", "android", "web"}, TARGETS
    assert set(NDK_TRIPLES) == {target for target in TARGETS if target.startswith("android-")}
    assert re.fullmatch(r"\d+\.\d+\.\d+", ndk_version()), ndk_version()
    libc = libc_file("android-arm32", "/sysroot", ZIG_DIR / "self-test-libc.txt").read_text().replace("\\", "/")
    (ZIG_DIR / "self-test-libc.txt").unlink()
    assert "sys_include_dir=/sysroot/include/arm-linux-androideabi\n" in libc and "crt_dir=/sysroot/lib/arm-linux-androideabi\n" in libc, libc
    assert library_name("android-x86_32", "template_debug") == "libgdnc.android.template_debug.x86_32.so"
    assert library_name("macos-arm64", "template_debug") == "libgdnc.macos.template_debug.dylib"
    assert library_name("linux-x86_64", "template_release") == "libgdnc.linux.template_release.x86_64.so"
    assert library_name("linux-arm64", "template_debug") == "libgdnc.linux.template_debug.arm64.so"
    assert library_name("windows-x86_64", "template_release") == "libgdnc.windows.template_release.x86_64.dll"
    assert library_name("linux-arm32", "template_debug") == "libgdnc.linux.template_debug.arm32.so"
    assert library_name("windows-x86_32", "template_release") == "libgdnc.windows.template_release.x86_32.dll"
    assert library_name("macos-x86_64", "template_debug") == library_name("macos-arm64", "template_debug")
    for target in TARGETS:
        for flag in include_flags(target):
            path = Path(flag[2:])
            assert path == gen_dir(target) / "include" or path.is_dir(), path
    assert gen_dir("linux-x86_32") != gen_dir("linux-x86_64") and gen_dir("windows-arm64") == GEN_DIR
    assert compiler("ios-simulator-arm64")[:3] == ["xcrun", "--sdk", "iphonesimulator"] and compiler("linux-arm32") == ["zig", "c++"]
    assert "-fPIC" not in compile_flags("windows-arm64", "template_debug")
    assert re.fullmatch(r"\d+\.\d+\.\d+", emscripten_version()), emscripten_version()
    # Windows reads text in its own code page unless told otherwise, which fails on Godot's UTF-8 files.
    subprocess.run([sys.executable, "-X", "utf8=0", "-c", "import package_toolchain, zig_build; package_toolchain.flags(zig_build.TARGETS)"],
                   cwd=REPO / "tools", env={**os.environ, "LC_ALL": "en_US.US-ASCII"}, check=True)
    assert "-DTHREADS_ENABLED" in compile_flags("web-threads", "template_debug") and "-DTHREADS_ENABLED" not in compile_flags("web-nothreads", "template_debug")
    assert "-target" not in compile_flags("web-threads", "template_release") and bits("web-nothreads") == 32
    linked = compile_flags("web-nothreads", LINKED)
    assert "-fPIC" not in linked and "-sSIDE_MODULE=2" not in linked and "-O3" in linked, linked
    assert configs("web-threads")[-1] == LINKED and configs("macos-arm64") == CONFIGS
    assert "-O2" in link_flags("web-threads", "template_debug") and "-O3" in link_flags("web-threads", "template_release")
    assert entry_link_flags("ios-arm64") == entry_link_flags("windows-x86_32") == ["-Wl,-u,_gdnc_library_init"]
    assert entry_link_flags("windows-arm64") == ["-Wl,-u,gdnc_library_init"]
    debug = compile_flags("linux-x86_64", "template_debug")
    assert "-DDEBUG_ENABLED" in debug and "-DNDEBUG" in debug and "-fPIC" in debug, debug
    assert "-DDEBUG_ENABLED" not in compile_flags("windows-x86_64", "template_release")
    assert "-ffp-contract=off" in debug, debug
    assert "-mfpmath=sse" in compile_flags("windows-x86_32", "template_debug") and "-msse4.2" in compile_flags("macos-x86_64", "template_debug")
    assert "-Wl,-x" in link_flags("macos-arm64", "template_release"), "macOS release libraries must drop local symbols"
    assert "-Wl,-x" not in link_flags("macos-arm64", "template_debug")
    assert "-s" in link_flags("windows-x86_64", "template_debug") and "-s" not in link_flags("linux-x86_64", "template_debug")
    assert environment("windows-x86_32")["_LINK_"] == WINDOWS_LINK and "_LINK_" not in environment("linux-x86_64")
    # A failed compile leaves no object (an empty one, newer than its
    # source, would be linked by the next build as up to date).
    objects = ZIG_DIR / "self-test-objects"
    shutil.rmtree(objects, ignore_errors=True)
    objects.mkdir(parents=True)
    broken = objects / "broken.cpp"
    broken.write_text("int broken(\n")
    try:
        compile_objects("macos-arm64", "template_debug", [broken], objects)  # zig leaves an empty object there
        raise AssertionError("a source that does not compile compiled")
    except RuntimeError:
        pass
    assert not object_path(broken, objects).exists(), "a failed compile left its object"
    # Objects a stopped build made with other flags are not up to date for
    # the flags of the build before it.
    good = objects / "good.cpp"
    good.write_text("#ifdef DEBUG_ENABLED\nint debug_build() { return 1; }\n#else\nint release_build() { return 2; }\n#endif\n")
    (release,) = compile_objects("macos-arm64", "template_release", [good], objects)
    made = release.read_bytes()
    try:
        compile_objects("macos-arm64", "template_debug", [good, broken], objects)
    except RuntimeError:
        pass
    assert release.read_bytes() != made, "the stopped build did not reach the object"
    compile_objects("macos-arm64", "template_release", [good], objects)
    assert release.read_bytes() == made, "an object made with other flags was taken as up to date"
    shutil.rmtree(objects)
    # Pruning drops a build's manifests, not those of Android's runtimes.
    with tempfile.TemporaryDirectory() as cache:
        for folder in ("h", "o"):
            (Path(cache) / folder).mkdir()
        (Path(cache) / "h" / "runtime").write_text("/repo/build/android/ndk-1/include/stdint.h")
        (Path(cache) / "h" / "build").write_text("/repo/build/android/ndk-1/include/stdint.h\n/repo/bridge/src/a.cpp")
        prune_zig_cache(cache, "/repo")
        assert [manifest.name for manifest in (Path(cache) / "h").iterdir()] == ["runtime"]
    print("PASS self-test")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--target", choices=sorted(TARGETS))
    parser.add_argument("--config", choices=CONFIGS)
    parser.add_argument("--compiled", type=Path, help="directory of generated C++ (`gdnc emit` output)")
    parser.add_argument("--out", type=Path, help="library to write")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return 0
    if not (args.target and args.config and args.compiled and args.out):
        parser.error("give --target, --config, --compiled and --out")
    try:
        build(args.target, args.config, args.compiled, args.out)
    except RuntimeError as error:
        print(error, file=sys.stderr)
        return 1
    print(f"wrote {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
