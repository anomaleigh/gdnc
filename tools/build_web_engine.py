#!/usr/bin/env python3
"""Build the web engine that release exports link their game into.

Godot loads a GDExtension on the web as a separate module, and each call
between the two is slower than one inside a module. So a release export links
the game's compiled scripts and GDNC's bridge into the engine instead. That
needs the engine in a form that can be linked: this writes it, for one web
target, to a folder the target's runtime pack holds (package_toolchain.py):

    engine.a     the engine, optimised as a whole and compiled to
                 WebAssembly: what Godot's own link (link-time optimisation)
                 makes before it joins the pieces into godot.wasm
    js/          the JavaScript the engine's link reads
    engine.js    the page's loader, which follows the linked JavaScript in
                 the template's godot.js
    LINK_FLAGS   the engine's own link flags, one a line; {engine} is the
                 folder
    KEY          what the engine was built from: build() keeps a folder whose
                 key is still right

Godot's source is the pinned one, unchanged, from a clean copy, with the
official template's options plus one module of our own, which starts GDNC
(bridge/web_engine/gdnc_linked). The link takes the bridge too, last, so the
engine keeps every function of the C and C++ libraries the bridge uses, and
its own copy of every inline function both have: check_borrowed() stops the
build otherwise, as a later bridge may no longer have one.

Needs SCons and Emscripten (zig_build.emscripten()). Takes a few minutes for
each target; the build folder is deleted afterwards.

Usage:
    python3 tools/build_web_engine.py web-threads|web-nothreads <out folder>
    python3 tools/build_web_engine.py --self-test
"""

import hashlib
import os
import shlex
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import zig_build  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
MODULES = REPO / "bridge" / "web_engine"
# Defines what every game's generated code does for the bridge.
STAND_IN = zig_build.BRIDGE_SRC / "no_compiled" / "register.cpp"


# The one function of the bridge the engine calls (gdnc_linked/register_types.cpp).
ENTRY = "gdnc_library_init"


def symbols(listing):
    """(defined, undefined) global symbols in llvm-nm's output ``listing``."""
    defined, undefined = set(), set()
    for line in listing.splitlines():
        *_, kind, name = ["", "", *line.split()]
        if kind in ("U", "w", "v"):
            undefined.add(name)
        elif kind.isupper() and len(kind) == 1:
            defined.add(name)
    return defined, undefined


def check_borrowed(engine, runtime):
    """Stop where the engine, llvm-nm's output ``engine``, needs a function
    only GDNC's runtime, ``runtime``, defines, other than ENTRY."""
    defined, undefined = symbols(engine)
    borrowed = sorted((undefined - defined - {ENTRY}) & symbols(runtime)[0])
    if borrowed:
        raise RuntimeError(f"the web engine counts on GDNC's runtime for {len(borrowed)} functions: {', '.join(borrowed)}")


def engine_flags(command, source):
    """(link flags, JavaScript files) of the engine's link ``command``, the
    arguments after em++: without the inputs, the output and what
    zig_build.link_flags() sets, with ``source``'s files as {engine}/js/..."""
    flags, files = [], []
    arguments = iter(command)
    for argument in arguments:
        if argument == "-o":
            next(arguments)
        elif argument.startswith("@") or argument.endswith((".o", ".a")) or argument.startswith(("-flto", "-Wl,--lto-obj-path")) or argument in ("-Os", "-Wl,-s"):
            continue
        elif Path(argument).is_relative_to(source):
            name = str(Path(argument).relative_to(source)).replace("/", "_")
            files.append((Path(argument), name))
            flags.append(f"{{engine}}/js/{name}")
        else:
            assert str(source) not in argument, argument
            flags.append(argument)
    return flags, files


def godot_commit():
    return subprocess.run(["git", "-C", str(REPO / "thirdparty" / "godot"), "rev-parse", "HEAD"], capture_output=True, text=True, check=True).stdout


def key(target):
    """What ``target``'s engine depends on, besides the bridge: a bridge that
    starts to use another function of the C library gets it from Emscripten's."""
    digest = hashlib.sha256(f"{target}\n{godot_commit()}{zig_build.emscripten_version()}\n".encode())
    for file in sorted([Path(__file__).resolve(), *(path for path in MODULES.rglob("*") if path.is_file() and "__pycache__" not in path.parts)]):
        digest.update(file.read_bytes())
    return digest.hexdigest() + "\n"


def build(target, runtime, out):
    """Write the engine for ``target`` to the folder ``out``, unless it is
    there already; ``runtime`` is GDNC's runtime library of its "linked" build."""
    threads = target == "web-threads"
    out = Path(out)
    if (out / "KEY").exists() and (out / "KEY").read_text() == key(target):
        return
    em = zig_build.emscripten()
    with tempfile.TemporaryDirectory(prefix="gdnc-web-engine-") as folder:
        work = Path(folder).resolve()
        source = work / "godot"
        source.mkdir()
        archive = subprocess.Popen(["git", "-C", str(REPO / "thirdparty" / "godot"), "archive", "HEAD"], stdout=subprocess.PIPE)
        subprocess.run(["tar", "-x", "-C", str(source)], stdin=archive.stdout, check=True)
        if archive.wait() != 0:
            raise RuntimeError("git archive of thirdparty/godot failed")
        # SCons compiles modules where they are: a copy keeps the repository clean.
        shutil.copytree(MODULES, work / "modules", ignore=shutil.ignore_patterns("__pycache__"))
        subprocess.run([*em, *zig_build.compile_flags(target, zig_build.LINKED), "-c", str(STAND_IN), "-o", str(work / "stand_in.o")], check=True)
        pieces = work / "pieces"
        pieces.mkdir()
        inputs = work / "gdnc.rsp"
        inputs.write_text(f'"{work / "stand_in.o"}"\n-Wl,--whole-archive\n"{Path(runtime).resolve()}"\n-Wl,--no-whole-archive\n')
        # The engine names the commit it was built from, as the official ones
        # do: what Godot's build reads for it (methods.get_git_info()), which
        # a source archive lacks.
        (source / ".git").mkdir()
        (source / ".git" / "HEAD").write_text(godot_commit())
        env = {**os.environ, "PATH": os.pathsep.join([str(Path(em[-1]).parent), os.environ["PATH"]]), "EMSDK_PYTHON": em[0], "GDNC_LINK_LAST": f"@{inputs}"}
        scons = ["scons", "platform=web", "target=template_release", "production=yes", f"threads={'yes' if threads else 'no'}", "verbose=yes",
                 f"custom_modules={work / 'modules'}", f"linkflags=-Wl,--lto-obj-path={pieces}/engine.o", f"-j{os.cpu_count()}"]
        built = subprocess.run(scons, cwd=source, env=env, capture_output=True, text=True)
        if built.returncode != 0:
            raise RuntimeError(f"Godot's web build failed:\n{built.stdout[-3000:]}\n{built.stderr[-3000:]}")
        link = next(line for line in built.stdout.splitlines() if " -o bin/godot.web." in line and "lto-obj-path" in line)
        link_flags, files = engine_flags(shlex.split(link)[1:], source)
        shutil.rmtree(out, ignore_errors=True)
        (out / "js").mkdir(parents=True)
        for file, name in files:
            shutil.copy2(file, out / "js" / name)
        # engine.o, engine.o1...: the empty ones held only what others took in.
        numbered = {int(piece.name.removeprefix("engine.o") or 0): piece for piece in pieces.iterdir() if piece.stat().st_size}
        names = [piece.rename(pieces / f"{number:05}.o").name for number, piece in sorted(numbered.items())]
        (work / "pieces.rsp").write_text("\n".join(names))
        subprocess.run([*em[:-1], str(Path(em[-1]).with_name("emar.py")), "rcs", str(out.resolve() / "engine.a"), f"@{work / 'pieces.rsp'}"], cwd=pieces, check=True)
        listings = [subprocess.run([str(Path(em[-1]).parent.parent / "bin" / "llvm-nm"), str(library)], capture_output=True, text=True, check=True).stdout
                    for library in (out.resolve() / "engine.a", Path(runtime).resolve())]
        check_borrowed(*listings)
        (loader,) = (source / "bin").glob("godot.web.*.engine.js")
        shutil.copy2(loader, out / "engine.js")
        (out / "LINK_FLAGS").write_text("\n".join(link_flags) + "\n", newline="\n")
        (out / "KEY").write_text(key(target), newline="\n")  # Last: it marks a complete folder.


def development_engine(target):
    """The engine of this checkout's toolchain folder, built if it is missing or out of date."""
    from package_toolchain import OUT_ROOT, bundle_name
    runtime = OUT_ROOT / bundle_name() / "runtime" / target
    if not (runtime / "engine" / "KEY").exists() or (runtime / "engine" / "KEY").read_text() != key(target):
        library = runtime / zig_build.LINKED / "libgdnc_runtime.a"
        zig_build.build_runtime(target, zig_build.LINKED, library)
        build(target, library, runtime / "engine")
    return runtime / "engine"


def self_test():
    flags, files = engine_flags(shlex.split("-o bin/a.js -flto=thin -Os @/w/g.rsp -sX=1 --js-library /s/platform/web/a.js bin/b.o bin/c.a -Wl,--lto-obj-path=/w/e.o \"-sE=['_free', '_main']\""), Path("/s"))
    assert flags == ["-sX=1", "--js-library", "{engine}/js/platform_web_a.js", "-sE=['_free', '_main']"], flags
    assert files == [(Path("/s/platform/web/a.js"), "platform_web_a.js")], files
    runtime = f"b.o:\n00000001 T {ENTRY}\n00000002 W inline\n00000003 t local\n"
    check_borrowed(f"a.o:\n         U {ENTRY}\n         U inline\n         U local\n         U malloc\nc.o:\n00000001 W inline\n", runtime)
    try:
        check_borrowed("a.o:\n         U inline\n", runtime)
    except RuntimeError as error:
        assert "inline" in str(error), error
    else:
        raise AssertionError("a borrowed function passed")


if __name__ == "__main__":
    if sys.argv[1:] == ["--self-test"]:
        self_test()
        print("PASS build_web_engine self-test")
    elif len(sys.argv) == 3 and sys.argv[1] in zig_build.TARGETS and zig_build.is_web(sys.argv[1]):
        library = zig_build.ZIG_DIR / sys.argv[1] / zig_build.LINKED / "libgdnc_runtime.a"
        zig_build.build_runtime(sys.argv[1], zig_build.LINKED, library)
        build(sys.argv[1], library, sys.argv[2])
        print(f"wrote {sys.argv[2]}")
    else:
        sys.exit(__doc__)
