#!/usr/bin/env python3
"""Package the GDNC toolchain bundle for this machine (requirements.md §8.1).

The bundle is everything the export plugin needs to compile a project, in
one self-contained folder (nothing is installed anywhere else):

    gdnc-toolchain-<Godot version>-<host>/
        gdnc                 the compiler (build/bin/gdnc, tools/build_gdnc.py)
        _sc_                 keeps gdnc's editor data in editor_data/ here
        gdnc_cli.gd          its command line (`gdnc build` is what exports run)
        zig/                 the zig toolchain (D3)
        runtime/include/     headers generated code compiles against (gen32/:
                             godot-cpp's bindings for 32-bit targets)
        runtime/<target>/<config>/libgdnc_runtime.a
                             godot-cpp and the bridge, prebuilt for every target
        runtime/web-<threads>/engine/
                             Godot's web engine in a form a release export
                             links its game into (tools/build_web_engine.py),
                             with GDNC's runtime for it in linked/
        runtime/android-<arch>/sysroot/
                             the Android NDK's system headers and libraries
                             for that target (zig_build.android_sysroot())
        runtime/flags.json   compile and link flags per target and config,
                             taken from tools/zig_build.py, with the include
                             folders and, for iOS and visionOS, the Xcode SDK
                             whose clang builds them, or for the web, the
                             Emscripten version that does
        licences/            the licences of what the bundle contains
        VERSION              Godot version and a digest of what compiled
                             code depends on (headers, flags, gdnc_cli.gd,
                             zig's version); runtime/<target>/VERSION is
                             the same for runtimes built from the same source

The export plugin finds it through GDNC_TOOLCHAIN or the editor setting
gdnc/toolchain/path, or downloads it into Godot's editor data folder
(bridge/src/gdnc_toolchain.h). A release publishes it as packs, so a first
export downloads only what it needs:

    gdnc-host-<Godot version>-<host>.zip         everything but runtime/<target>/
    gdnc-runtime-<Godot version>-<target>.zip    runtime/<target>/'s contents,
                                                 the same for every host

each with a .sha256 file beside it.

Usage:
    python3 tools/package_toolchain.py [--link-zig] [--zip] [--targets t1,t2] [--runtime-only]

--link-zig links the installed zig instead of copying it (for development:
the folder is then only usable on this machine; a pack still holds a real
copy). --zip also writes the host pack and a runtime pack per target to
build/toolchain/, the files a release publishes. --runtime-only builds and
packs only the runtimes (the release builds them once, on Linux).
"""

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_web_engine  # noqa: E402
import godot_version  # noqa: E402
import zig_build  # noqa: E402
import release_notes  # noqa: E402
from run_compiled import host_target  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
OUT_ROOT = REPO / "build" / "toolchain"
GDNC_BINARY = REPO / "build" / "bin" / ("gdnc.exe" if sys.platform == "win32" else "gdnc")
CLI = REPO / "compiler" / "tools" / "gdnc_cli.gd"


def bundle_name():
    """The development folder: gdnc-toolchain-<version>-<host>."""
    return f"gdnc-toolchain-{godot_version.full_version()}-{host_target()}"


def host_pack_name():
    """gdnc-host-<version>-<host>; the plugin derives the same name."""
    return f"gdnc-host-{godot_version.full_version()}-{host_target()}"


def runtime_pack_name(target):
    """gdnc-runtime-<version>-<target>; the plugin derives the same name."""
    return f"gdnc-runtime-{godot_version.full_version()}-{target}"


def zig_home():
    """The installed zig: (its executable, its lib directory)."""
    executable = shutil.which("zig")
    if executable is None:
        raise SystemExit("zig is not on PATH")
    executable = Path(executable).resolve()
    # Official archives keep lib/ beside the executable; Homebrew and Linux
    # packages put it in ../lib/zig.
    for lib in (executable.parent / "lib", executable.parent.parent / "lib" / "zig"):
        if (lib / "std" / "std.zig").exists():
            return executable, lib
    raise SystemExit(f"cannot find zig's lib directory next to {executable}")


def copy_zig(dest, link):
    """Put zig into ``dest``: zig/zig and zig/lib, where zig looks for its lib."""
    executable, lib = zig_home()
    dest.mkdir(parents=True)
    if link:
        (dest / executable.name).symlink_to(executable)
        (dest / "lib").symlink_to(lib)
    else:
        shutil.copy2(executable, dest / executable.name)
        shutil.copytree(lib, dest / "lib", symlinks=True)


def zig_licence():
    """zig's LICENSE: beside the executable in official archives, in the
    package prefix for Homebrew."""
    executable, lib = zig_home()
    for licence in (executable.parent / "LICENSE", lib.parent.parent / "LICENSE"):
        if licence.exists():
            return licence
    raise SystemExit(f"cannot find zig's LICENSE near {executable}")


def copy_licences(dest):
    """The licences of what the host pack contains: Godot (gdnc is a Godot
    build, with Godot's own third-party code), godot-cpp (in the runtime
    headers) and zig (with LLVM, whose licence zig's covers)."""
    dest.mkdir()
    shutil.copy2(zig_build.GODOT_CPP.parent / "godot" / "LICENSE.txt", dest / "godot-LICENSE.txt")
    shutil.copy2(zig_build.GODOT_CPP.parent / "godot" / "COPYRIGHT.txt", dest / "godot-COPYRIGHT.txt")
    shutil.copy2(zig_build.GODOT_CPP / "LICENSE.md", dest / "godot-cpp-LICENSE.md")
    shutil.copy2(zig_licence(), dest / "zig-LICENSE")


def header_folders():
    """runtime/include/<folder> -> where its headers come from, generating
    godot-cpp's bindings for both word sizes first."""
    for word_bits in (64, 32):
        zig_build.generate_bindings(word_bits)
    return {
        "godot-cpp": zig_build.GODOT_CPP / "include",
        "gen": zig_build.gen_dir("linux-x86_64") / "include",
        "gen32": zig_build.gen_dir("linux-x86_32") / "include",
    }


def copy_headers(dest):
    """The headers generated code includes, in the layout `gdnc build` passes with -I."""
    for folder, source in header_folders().items():
        shutil.copytree(source, dest / folder)
    (dest / "bridge").mkdir()
    for header in zig_build.BRIDGE_SRC.glob("*.h"):
        shutil.copy2(header, dest / "bridge")


def flags(targets):
    """runtime/flags.json: compile flags without include paths (the bundle has its own), and link flags."""
    manifest = {}
    for target in targets:
        manifest[target] = {}
        for config in zig_build.configs(target):
            compile_flags = [flag for flag in zig_build.compile_flags(target, config) if not flag.startswith("-I")]
            # Linked into the engine, the engine refers to the entry point.
            link_flags = zig_build.link_flags(target, config) + ([] if config == zig_build.LINKED else zig_build.entry_link_flags(target))
            manifest[target][config] = {
                "compile": compile_flags,
                "link": link_flags,
                # Folders of runtime/include, in -I order.
                "include": ["godot-cpp", "gen" if zig_build.bits(target) == 64 else "gen32", "bridge"],
            }
            if target in zig_build.SDKS:
                manifest[target][config]["sdk"] = zig_build.SDKS[target]
            if zig_build.is_web(target):
                # The version `gdnc build` requires of the installed Emscripten.
                manifest[target][config]["emscripten"] = zig_build.emscripten_version()
            if target in zig_build.NDK_TRIPLES:
                # runtime/<target>/sysroot, the NDK release it comes from.
                manifest[target][config]["sysroot"] = {"triple": zig_build.NDK_TRIPLES[target], "ndk": zig_build.ndk_version()}
    return manifest


def package(link_zig, targets, host=True):
    """Write (or refresh) the bundle folder with the runtime for ``targets``; return its path.

    Runtimes of other targets already in the folder are kept, so a
    development bundle can be refreshed for one target in seconds. With
    ``host`` false only the runtimes are built (a release builds them once,
    for every host, on one machine).
    """
    out = OUT_ROOT / bundle_name()
    out.mkdir(parents=True, exist_ok=True)
    if host:
        package_host(out, link_zig)
    for target in targets:
        for config in zig_build.configs(target):
            print(f"runtime {target} {config}", flush=True)
            zig_build.build_runtime(target, config, out / "runtime" / target / config / "libgdnc_runtime.a")
        # The runtime is godot-cpp plus GDNC's bridge, and is linked into games.
        shutil.copy2(zig_build.GODOT_CPP / "LICENSE.md", out / "runtime" / target / "godot-cpp-LICENSE.md")
        if zig_build.is_web(target):
            print(f"engine {target}", flush=True)
            build_web_engine.build(target, out / "runtime" / target / zig_build.LINKED / "libgdnc_runtime.a", out / "runtime" / target / "engine")
            # The engine's licences, as in the host pack.
            for licence in ("LICENSE.txt", "COPYRIGHT.txt"):
                shutil.copy2(zig_build.GODOT_CPP.parent / "godot" / licence, out / "runtime" / target / f"godot-{licence}")
        if target in zig_build.NDK_TRIPLES:
            copy_sysroot(target, out / "runtime" / target)
        # The plugin installs a runtime only beside the host pack it was
        # built with (packs of different releases must never be mixed); this
        # file is written last, so it also marks a complete runtime.
        (out / "runtime" / target / "VERSION").write_text(version_text(), newline="\n")
    return out


def copy_sysroot(target, runtime):
    """The NDK system folders the Android ``target`` compiles and links
    against, into ``runtime``/sysroot: the shared headers, the target's own
    header and library folders, and the NDK's licence notice."""
    sysroot = zig_build.android_sysroot()
    triple = zig_build.NDK_TRIPLES[target]
    dest = runtime / "sysroot"
    shutil.rmtree(dest, ignore_errors=True)
    others = [f"include/{other}" for other in zig_build.NDK_TRIPLES.values() if other != triple]
    shutil.copytree(sysroot / "include", dest / "include", ignore=lambda folder, names: [
        name for name in names if (Path(folder) / name).relative_to(sysroot).as_posix() in others])
    shutil.copytree(sysroot / "lib" / triple, dest / "lib" / triple)
    shutil.copy2(sysroot / "NOTICE", runtime / "android-ndk-NOTICE")


def version_text():
    """VERSION: the Godot version, and a digest of everything compiled code
    depends on besides its own source.

    `gdnc build` keys its object cache by it, so objects are never reused
    across a change to the headers, the flags, the code generator
    (gdnc_cli.gd) or the compiler (zig). It is computed from the sources,
    not a packed folder, so a host pack and the runtime packs built on
    another machine from the same commit get the same digest.
    """
    folders = header_folders()
    executable, _ = zig_home()
    zig_version = subprocess.run([str(executable), "version"], capture_output=True, text=True, check=True).stdout
    manifest = json.dumps(flags(zig_build.TARGETS), indent="\t")
    digest = hashlib.sha256((manifest + zig_version).encode() + CLI.read_bytes())
    # The headers as copy_headers() lays them out in runtime/include.
    sources = [(prefix, source, "**/*") for prefix, source in folders.items()] + [("bridge", zig_build.BRIDGE_SRC, "*.h")]
    for prefix, source, pattern in sources:
        # Sorted by the path's text: Windows sorts Path objects ignoring
        # case (godot-cpp's README.md moved), and every host must agree.
        for header in sorted(source.glob(pattern), key=lambda path: path.relative_to(source).as_posix()):
            if header.is_file():
                digest.update(f"{prefix}/{header.relative_to(source).as_posix()}".encode())
                # Line endings as git stores them: godot-cpp's generated
                # headers get CRLF on Windows, and every host must agree.
                digest.update(header.read_bytes().replace(b"\r\n", b"\n"))
    return f"{godot_version.full_version()}\n{digest.hexdigest()}\n"


def package_host(out, link_zig):
    """Everything in the bundle folder ``out`` except the runtimes."""
    if not GDNC_BINARY.exists():
        raise SystemExit(f"{GDNC_BINARY} is missing; run tools/build_gdnc.py first")
    for stale in (GDNC_BINARY.name, "gdnc_cli.gd", "zig", "licences", "runtime/include"):
        path = out / stale
        if path.is_dir() and not path.is_symlink():
            shutil.rmtree(path)
        elif path.exists() or path.is_symlink():
            path.unlink()
    shutil.copy2(GDNC_BINARY, out / GDNC_BINARY.name)
    # Godot's self-contained mode: gdnc keeps its editor settings and caches
    # in editor_data/ here, apart from the machine's own Godot editor, which
    # would otherwise share them (they then invalidated each other's
    # documentation cache, a crash risk on a quick exit).
    (out / "_sc_").write_text("")
    shutil.copy2(CLI, out / "gdnc_cli.gd")
    copy_zig(out / "zig", link_zig)
    copy_licences(out / "licences")
    copy_headers(out / "runtime" / "include")
    # Flags for every target, whether or not its runtime is in this folder:
    # `gdnc build` names the missing archive if one is asked for.
    manifest = json.dumps(flags(zig_build.TARGETS), indent="\t")
    (out / "runtime" / "flags.json").write_text(manifest + "\n")
    # "\n" on Windows too: the editor compares VERSION files byte for byte
    # across packs built on different hosts.
    (out / "VERSION").write_text(version_text(), newline="\n")
    (out / "BRIDGE").write_text(bridge_digest() + "\n", newline="\n")


def bridge_digest():
    """BRIDGE: a digest of everything the runtime bridge is built from, which
    the addon built with this toolchain records too (package_addon.py), so
    the editor can tell an addon older than its toolchain
    (gdnc_toolchain.cpp)."""
    digest = hashlib.sha256(version_text().encode())
    digest.update(release_notes.current_version().encode())
    # Sources only: scons leaves its objects (.os) beside them, which would
    # make the digest depend on what was built in this checkout.
    for source in sorted(zig_build.BRIDGE_SRC.iterdir(), key=lambda path: path.name):
        if source.is_file() and source.suffix in (".cpp", ".h"):
            digest.update(source.name.encode())
            digest.update(source.read_bytes())
    return digest.hexdigest()


def write_zip(folder, archive, skip=()):
    """Zip ``folder``'s contents (no top-level folder), leaving out the
    folders in ``skip``, and write the zip's SHA-256 beside it. A zip
    written inside ``folder`` leaves out itself and its checksum."""
    own = {archive, archive.parent / (archive.name + ".sha256")}
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as zf:
        # Following symlinks, so a --link-zig folder zips a real zig.
        for root, directories, files in os.walk(folder, followlinks=True):
            directories[:] = sorted(name for name in directories if Path(root) / name not in skip)
            for name in sorted(files):
                path = Path(root) / name
                if path not in own:
                    zf.write(path, path.relative_to(folder).as_posix())
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    (archive.parent / (archive.name + ".sha256")).write_text(f"{digest}  {archive.name}\n")
    return archive


# zig's libc headers and sources for systems GDNC does not target: they are
# most of zig's size. Header folders are named <arch>-<os>-<abi>
# (zig/lib/libc/include); the targets need these architectures, systems and
# ABIs (zig_build.TARGETS: glibc Linux, mingw Windows, macOS).
ZIG_ARCHES = {"any", "generic", "x86", "x86_64", "aarch64", "arm"}
ZIG_SYSTEMS = {"linux", "windows", "darwin", "glibc"}
ZIG_ABIS = {"any", "gnu", "glibc"}
ZIG_UNUSED_SOURCES = ("freebsd", "netbsd", "openbsd", "musl", "wasi")


def unused_zig(folder):
    """The folders of ``folder``/zig/lib/libc that no GDNC target needs."""
    libc = folder / "zig" / "lib" / "libc"
    unused = {libc / name for name in ZIG_UNUSED_SOURCES}
    for headers in (libc / "include").iterdir():
        arch, system, abi = (headers.name.split("-") + ["any"])[:3]
        if arch not in ZIG_ARCHES or system not in ZIG_SYSTEMS or abi not in ZIG_ABIS:
            unused.add(headers)
    return unused


def runtimes(folder):
    """The runtime/<target> folders in ``folder``."""
    return sorted(path for path in (folder / "runtime").iterdir() if path.name in zig_build.TARGETS)


def write_host_pack(folder, directory):
    """Write the host pack of ``folder`` into ``directory``; return its path."""
    return write_zip(folder, directory / (host_pack_name() + ".zip"), skip=set(runtimes(folder)) | unused_zig(folder))


def write_packs(folder, directory, host=True):
    """Write the host pack (unless ``host`` is false) and a runtime pack per
    target in ``folder`` into ``directory``; return their paths."""
    packs = [write_host_pack(folder, directory)] if host else []
    for runtime in runtimes(folder):
        packs.append(write_zip(runtime, directory / (runtime_pack_name(runtime.name) + ".zip")))
    return packs


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--link-zig", action="store_true", help="link the installed zig instead of copying it")
    parser.add_argument("--zip", action="store_true", help="also write the release packs and their .sha256 files")
    parser.add_argument("--targets", default=",".join(zig_build.TARGETS), help="comma-separated targets (default: all; empty: none)")
    parser.add_argument("--runtime-only", action="store_true", help="build and pack only the runtimes, not the host's tools")
    args = parser.parse_args()
    targets = [target for target in args.targets.split(",") if target]
    unknown = set(targets) - set(zig_build.TARGETS)
    if unknown:
        parser.error(f"unknown targets: {', '.join(sorted(unknown))}")
    folder = package(args.link_zig, targets, host=not args.runtime_only)
    print(f"wrote {folder}")
    if args.zip:
        for pack in write_packs(folder, OUT_ROOT, host=not args.runtime_only):
            print(f"wrote {pack} ({pack.stat().st_size / 1e6:.0f} MB)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
