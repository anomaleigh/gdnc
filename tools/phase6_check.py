#!/usr/bin/env python3
"""End-to-end check for GDNC: release builds and symbol maps.

Uses tests/projects/phase3, a copy of tests/projects/crash in build/phase6,
and the development toolchain bundle (tools/package_toolchain.py
--link-zig). Checks:

- strip: the release library of every target keeps no symbol that names
  compiled code (no `gdnc_script` or `fn<k>_`), and exports nothing but
  the entry point and the C++ runtime's operators new and delete.
- layout: a macOS library holds the scripts' code in the order of their
  generated files' names, whatever the toolchain.
- symbols: `gdnc build --symbols` writes each target's debug info (.dSYM,
  .build-id/*.debug, .pdb) and a functions.json whose addresses agree with
  nm's reading of the debug info, while the library stays stripped and
  carries the ID that matches its debug info.
- export: a macOS release export stores its symbol files under its build
  key fingerprint; the game reports a null call with its main.gd line; and
  `gdnc symbolize` resolves a backtrace frame of the game's library, found
  by --library and by the fingerprint, and under a Windows or Linux
  export's recorded name, and leaves another module's frame. (A real crash would show macOS's
  "quit unexpectedly" dialog: Godot's crash handler ends in abort(). The
  frame is built from nm's address of the function instead.)
- names: for tests/projects/phase3 and tests/projects/debugger, no name
  `gdnc report --names` lists as stripped is a string of the release
  library (other than strings the prebuilt runtime has anyway), and some are
  stripped.
- stripping: tests/projects/stripping (custom iterators, @export_storage,
  property paths and an Expression naming a method) prints the same
  interpreted and as a stripped release build, which strips something.
- computed names: tests/projects/computed_names finds members by names built
  at run time in every way a script can; `gdnc report --names` lists exactly
  those lines, and the release build prints the same as the interpreter.
- protect: with --protect-strings, phase3's release library holds none of
  its String constants, and a protected build prints the expected output.
- modding: tests/projects/modding, built as a stripped release library,
  runs its interpreted mod against the compiled game: with "Keep public
  API names" the mod's call works; without it the call fails with a script
  error and the game carries on.
- linux-crash: the crash project, built for Linux x86-64 as a release
  library, crashes in Docker under the official Linux Godot; `gdnc
  symbolize` turns its backtrace into main.gd's crash_now, and addr2line,
  given the .build-id/*.debug file, names the crash line.

Usage:
    python3 tools/phase6_check.py [--skip-linux]
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import zig_build  # noqa: E402
from linux_check import ARCHITECTURES, RUN_TIMEOUT_SECONDS, godot_binary  # noqa: E402
from package_toolchain import package  # noqa: E402
from phase3_check import PROJECT  # noqa: E402
from spike1_check import EXPORTS, GODOT, CheckFailed, app_binary, expect_output, game_lines, remove_exports, run, import_project  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
WORK = REPO / "build" / "phase6"
CRASH = WORK / "crash"  # The copy of tests/projects/crash.
OUT = EXPORTS / "phase6"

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
application/bundle_identifier="org.gdnc.phase6"
codesign/codesign=1
notarization/notarization=0
"""

# Names compiled code gives its functions and namespaces (the emitter, compiler/modules/gdnc/gdnc_emitter*.cpp).
COMPILED_NAME = re.compile(r"gdnc_script|fn\d+_")
# Global symbols a release library may define: the entry point, the C++
# runtime's operators new and delete (libc++ gives them default
# visibility), the Mach-O linker's own, and for the web the entry points
# Emscripten's loader calls and the type info of std::function<void()>.
# None names the program.
ALLOWED_GLOBALS = re.compile(r"_?gdnc_library_init|_?_Z(nw|na|dl|da)\w*|__mh_dylib_header|___dso_handle"
                             r"|__wasm_(apply_data_relocs|call_ctors)|_emscripten_tls_init|_ZT[IS]NSt3__210__function6__baseIFvvEEE")


def gdnc(toolchain, project, *args):
    """Run a `gdnc` command on ``project``; return the CompletedProcess."""
    return run([str(toolchain / "gdnc"), "--headless", "--path", str(project), "--script", str(toolchain / "gdnc_cli.gd"), "--", *args], timeout=900)


def gdnc_build(toolchain, target, config, out, *extra, project=PROJECT):
    """Run `gdnc build` on ``project``; return the CompletedProcess, failing if it does not build."""
    result = gdnc(toolchain, project, "build", "--target", target, "--config", config, *extra, str(out))
    if "gdnc: built" not in result.stdout:
        raise CheckFailed(f"gdnc build {target} {config} failed\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}")
    return result


def symbols(library):
    """Every symbol of ``library`` (stabs and ELF dynamic symbols included) as (type letter, name), read with nm."""
    output = ""
    for table in (["-a"], ["-D"]) if library.suffix == ".so" else (["-a"],):
        result = subprocess.run(["nm", *table, str(library)], capture_output=True, text=True)
        if result.returncode != 0 and "no symbols" not in result.stderr:
            raise CheckFailed(f"nm {library} failed: {result.stderr}")
        output += result.stdout
    rows = []
    for line in output.splitlines():
        parts = line.split()
        # "<address> <type> <name>", or "<type> <name>" for undefined symbols;
        # stabs read "<address> - <sect> <desc> <kind> [<name>]".
        if len(parts) >= 2 and parts[-2] in ("U", "w", "v"):
            continue
        if len(parts) >= 3:
            rows.append((parts[1], parts[-1]))
    return rows


def check_strip(toolchain):
    """No release library names compiled code; only the entry point and C++ operators are global."""
    for target in zig_build.TARGETS:
        library = WORK / "strip" / zig_build.library_name(target, "template_release")
        gdnc_build(toolchain, target, "template_release", library)
        rows = symbols(library)
        named = sorted({name for _, name in rows if COMPILED_NAME.search(name) or "/" in name})
        if named:
            raise CheckFailed(f"strip: {library.name} keeps {len(named)} names of compiled code or paths, e.g. {named[:5]}")
        exported = sorted({name for kind, name in rows if kind.isupper() and not ALLOWED_GLOBALS.fullmatch(name)})
        if exported:
            raise CheckFailed(f"strip: {library.name} defines unexpected global symbols {exported[:10]}")
        print(f"PASS strip {target} ({len(rows)} symbols)", flush=True)


def source_line(text):
    """The line of the crash project's main.gd that holds ``text``."""
    for number, line in enumerate((CRASH / "main.gd").read_text().splitlines(), start=1):
        if text in line:
            return number
    raise CheckFailed(f"'{text}' not found in main.gd")


def setup_crash_project(toolchain):
    """The crash project's copy, imported, with an editor library carrying the export plugin."""
    shutil.rmtree(CRASH, ignore_errors=True)
    shutil.copytree(REPO / "tests" / "projects" / "crash", CRASH)
    (CRASH / "export_presets.cfg").write_text(PRESETS)
    import_project(CRASH)
    # The editor library: the bridge, built like any compiled library.
    gdnc_build(toolchain, "macos-arm64", "template_debug", CRASH / "bin" / zig_build.library_name("macos-arm64", "template_debug"), project=CRASH)


def library_id(path):
    """The ID native tools match ``path`` with its debug info by, read independently of gdnc_cli.gd."""
    data = Path(path).read_bytes()
    if data[:4] == b"\x7fELF":
        # The --build-id note: its 20-byte SHA-1 follows "GNU\0".
        at = data.find(b"\x04\x00\x00\x00\x14\x00\x00\x00\x03\x00\x00\x00GNU\x00")
        return data[at + 16:at + 36].hex() if at >= 0 else ""
    if data[:2] == b"MZ":
        at = data.find(b"RSDS")
        return data[at + 4:at + 24].hex() if at >= 0 else ""
    uuid = run(["dwarfdump", "--uuid", str(path)]).stdout.split()
    return uuid[1].replace("-", "").lower() if len(uuid) > 1 else ""


def nm_address(path, function):
    """The address nm gives the compiled function named ``function`` in the debug file ``path``.

    Its MethodFn `fn<k>_<name>` if it has one, else its native entry
    `fn<k>_<name>_native` (a stripped release build drops the MethodFn of a
    function nothing calls by name).
    """
    found = {}
    for line in run(["nm", str(path)]).stdout.splitlines():
        parts = line.split()
        match = re.search(rf"gdnc_script_\d+\d+fn\d+_{function}(_native)?E", parts[-1]) if len(parts) == 3 and parts[1] in "tT" else None
        if match:
            found[bool(match.group(1))] = int(parts[0], 16)
    if not found:
        raise CheckFailed(f"nm finds no {function} in {path}")
    return found.get(False, found.get(True))


def functions_entry(store, function):
    """``function``'s entry of the functions.json in ``store``."""
    info = json.loads((store / "functions.json").read_text())
    entries = [entry for entry in info["functions"] if entry["function"] == function]
    if not entries:
        raise CheckFailed(f"{store}/functions.json lists no {function}")
    # A function with a native entry has two ranges (it and its MethodFn),
    # with the same source and line.
    return info, entries[0]


def check_symbols(toolchain):
    """Every target's symbol files exist, agree with nm, and match a still-stripped library (the web has none: docs/exporting.md)."""
    crash_line = source_line("OS.crash(")
    for target in zig_build.TARGETS:
        if zig_build.is_web(target):
            continue
        for config in zig_build.CONFIGS:
            store = WORK / "symbols" / f"{target}-{config}"
            shutil.rmtree(store, ignore_errors=True)
            library = WORK / "built" / zig_build.library_name(target, config)
            gdnc_build(toolchain, target, config, library, "--symbols", str(store), project=CRASH)
            info, entry = functions_entry(store, "crash_now")
            debug_file = store / info["debug_file"]
            if entry["source"] != "res://main.gd" or entry["line"] != crash_line or not debug_file.exists():
                raise CheckFailed(f"symbols {target} {config}: crash_now is {entry}, debug file {debug_file} (exists: {debug_file.exists()})")
            if info["id"] != library_id(library) or not info["id"]:
                raise CheckFailed(f"symbols {target} {config}: functions.json has ID {info['id']!r}, the library {library_id(library)!r}")
            if not target.startswith("windows-"):  # nm cannot read a .pdb.
                address = nm_address(debug_file, "crash_now")
                ranges = [(e["start"], e["end"]) for e in info["functions"] if e["function"] == "crash_now"]
                if not any(start == address < end for start, end in ranges):
                    raise CheckFailed(f"symbols {target} {config}: crash_now spans {[f'{s:x}-{e:x}' for s, e in ranges]}, nm says {address:x}")
            if config == "template_release":
                named = sorted({name for _, name in symbols(library) if COMPILED_NAME.search(name) or "/" in name})
                if named:
                    raise CheckFailed(f"symbols {target}: the release library keeps names of compiled code, e.g. {named[:5]}")
            if any(path.name.endswith(".pdb") for path in library.parent.iterdir()):
                raise CheckFailed(f"symbols {target} {config}: a .pdb was left next to the library")
            print(f"PASS symbols {target} {config}", flush=True)
    check_symbols_without_apple_tools(toolchain)


def check_layout(toolchain):
    """A macOS library lays out the scripts' code in the order of their generated files' names.

    zig's Mach-O linker places objects in the order of their file names;
    named by a hash of their content and the toolchain alone, they put the
    game's code in a new order at every toolchain change, which moves
    timings of unchanged code a few per cent. The generated code starts
    on a 64-byte boundary (gdnc_register_compiled(), first by name), so a
    runtime of another size moves no game function within its cache line.
    """
    store = WORK / "symbols" / "layout"
    shutil.rmtree(store, ignore_errors=True)
    gdnc_build(toolchain, "macos-arm64", "template_release", WORK / "layout" / zig_build.library_name("macos-arm64", "template_release"), "--symbols", str(store))
    info = json.loads((store / "functions.json").read_text())
    order = []
    first = None
    for line in run(["nm", "-n", "-C", str(store / info["debug_file"])]).stdout.splitlines():
        if re.match(r"[0-9a-f]+ [tT] gdnc_register_compiled\(\)$", line) and not order:
            first = int(line.split()[0], 16)
        match = re.match(r"[0-9a-f]+ [tT] gdnc_script_(\d+)::", line)
        if match and f"script_{match.group(1)}" not in order:
            order.append(f"script_{match.group(1)}")
    if len(order) < 2 or order != sorted(order):
        raise CheckFailed(f"layout: the scripts' code is in the order {order}, not by file name")
    if first is None or first % 64:
        raise CheckFailed(f"layout: the generated code does not start on a 64-byte boundary with gdnc_register_compiled() (at {first})")
    print(f"PASS layout ({len(order)} scripts)", flush=True)


def check_symbols_without_apple_tools(toolchain):
    """Without dsymutil and strip (no xcode-select on PATH) a macOS build gets no symbol files and ships no debug info."""
    store = WORK / "symbols" / "no-apple-tools"
    shutil.rmtree(store, ignore_errors=True)
    library = WORK / "built" / "no-apple-tools" / zig_build.library_name("macos-arm64", "template_release")
    command = [str(toolchain / "gdnc"), "--headless", "--path", str(CRASH), "--script", str(toolchain / "gdnc_cli.gd"), "--",
               "build", "--target", "macos-arm64", "--config", "template_release", "--symbols", str(store), str(library)]
    result = subprocess.run(command, capture_output=True, text=True, timeout=900, env=dict(os.environ, PATH="/nonexistent"))
    if "gdnc: built" not in result.stdout:
        raise CheckFailed(f"symbols without Apple tools: the build failed\n{result.stdout[-2000:]}\n{result.stderr[-2000:]}")
    leaks = [name for _, name in symbols(library) if COMPILED_NAME.search(name) or "/" in name]
    if leaks or (store / "functions.json").exists():
        raise CheckFailed(f"symbols without Apple tools: the library ships {leaks[:5]}, or symbol files were written")
    print("PASS symbols macos-arm64 without Apple tools", flush=True)


SYMBOLS = CRASH / ".godot" / "gdnc" / "symbols"


def export_crash(toolchain, app):
    """Export the crash project for macOS in release to ``app``; return the build's fingerprint."""
    shutil.rmtree(app, ignore_errors=True)
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / ".gdignore").touch()
    env = dict(os.environ, GDNC_TOOLCHAIN=str(toolchain))
    env.pop("GDNC_BUILD_KEY", None)
    result = subprocess.run([GODOT, "--headless", "--path", str(CRASH), "--export-release", "macOS", str(app)],
                            capture_output=True, text=True, timeout=1200, env=env)
    fingerprint = re.search(r"build key ([0-9a-f]{8})", result.stdout)
    if result.returncode != 0 or fingerprint is None:
        raise CheckFailed(f"export: failed\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}")
    return fingerprint.group(1)


def check_export(toolchain):
    """A macOS release export keeps its symbol files by fingerprint; its frames symbolize; release errors name main.gd lines."""
    app = OUT / "Crash.app"
    fingerprint = export_crash(toolchain, app)
    store = SYMBOLS / fingerprint
    info, entry = functions_entry(store, "crash_now")
    library = next(app.glob("Contents/Frameworks/libgdnc*.dylib"))
    if info["fingerprint"] != fingerprint or info["id"] != library_id(library):
        raise CheckFailed(f"export: the store does not match the export ({info['fingerprint']}, {info['id']}; library {library_id(library)})")
    named = sorted({name for _, name in symbols(library) if COMPILED_NAME.search(name) or "/" in name})
    if named:
        raise CheckFailed(f"export: the exported library keeps names of compiled code, e.g. {named[:5]}")

    game = run([str(app_binary(app)), "--headless", "--", "--null-call"])
    null_line = source_line("target.queue_free()")
    if f"res://main.gd:{null_line}" not in game.stdout + game.stderr:
        raise CheckFailed(f"export: the release game's null-call error does not name res://main.gd:{null_line}\n{game.stdout[-2000:]}\n{game.stderr[-2000:]}")

    # A frame inside crash_now, as Godot's crash handler prints it (a return
    # address, after the call).
    address = nm_address(store / info["debug_file"], "crash_now") + 4
    frame = f"[4] 1043{address:06x} ({library.name}+{address:x}) - ???"
    expected = f"res://main.gd:{source_line('OS.crash(')} in crash_now"
    for label, text, args in (("--library", frame, ["--library", str(library)]), ("fingerprint", f"GDNC: build key {fingerprint}\n{frame}", [])):
        crash = WORK / "crash.txt"
        crash.write_text(text + "\n")
        output = gdnc(toolchain, CRASH, "symbolize", *args, str(crash))
        if f"[4] {expected}" not in output.stdout:
            raise CheckFailed(f"export: symbolize by {label} did not print '{expected}'\n{output.stdout[-2000:]}\n{output.stderr[-2000:]}")
    # A Windows or Linux export ships the library under the game's name and
    # records it (library=); that name may hold parentheses. Another module's
    # frame at the same offset stays as it is.
    export_record = store / "export.txt"
    kept = export_record.read_text()
    export_record.write_text(kept + "library=Crash (3D).x86_64.so\n")
    try:
        other = f"[5] 1043{address:06x} (libc.so.6+{address:x}) - ???"
        crash = WORK / "crash.txt"
        crash.write_text(f"GDNC: build key {fingerprint}\n{frame.replace(library.name, 'Crash (3D).x86_64.so')}\n{other}\n")
        output = gdnc(toolchain, CRASH, "symbolize", str(crash))
        if f"[4] {expected}" not in output.stdout or other not in output.stdout:
            raise CheckFailed(f"export: symbolize of a library shipped as 'Crash (3D).x86_64.so' did not print '{expected}' and keep the libc frame\n{output.stdout[-2000:]}\n{output.stderr[-2000:]}")
    finally:
        export_record.write_text(kept)
    print("PASS export", flush=True)
    check_symbol_retention(toolchain, fingerprint)


def record(fingerprint):
    """The export record (export.txt) of a build's symbol folder, as a dict."""
    lines = (SYMBOLS / fingerprint / "export.txt").read_text().splitlines()
    return dict(line.split("=", 1) for line in lines if "=" in line and not line.startswith("#"))


def check_symbol_retention(toolchain, first):
    """Only exports marked as shipped (the preset's Keep Symbols) keep their symbol files once the next export is made.

    Exports of the same target and configuration replace each other's
    unmarked symbol folders; a marked one stays, as does a folder written
    before export records existed.
    """
    app = OUT / "Crash.app"
    legacy = SYMBOLS / "legacy00"
    legacy.mkdir(parents=True, exist_ok=True)
    (legacy / "functions.json").write_text("{}")
    presets = CRASH / "export_presets.cfg"
    original = presets.read_text()
    shipped = None
    try:
        second = export_crash(toolchain, app)
        if (SYMBOLS / first).exists() or record(second).get("shipped") != "false" or record(second).get("config") != "template_release":
            raise CheckFailed(f"symbol retention: an unmarked export did not replace the previous one's folder ({sorted(p.name for p in SYMBOLS.iterdir())})")
        # Linux and Android debug files are in a hidden folder, as any a file manager adds to.
        hidden = SYMBOLS / second / ".build-id" / "ab" / "cd.debug"
        hidden.parent.mkdir(parents=True)
        hidden.touch()
        presets.write_text(original.replace("[preset.0.options]\n", "[preset.0.options]\n\ngdnc/keep_symbols=true\n", 1))
        shipped = export_crash(toolchain, app)
        presets.write_text(original)
        if (SYMBOLS / second).exists() or record(shipped).get("shipped") != "true":
            raise CheckFailed(f"symbol retention: a marked export was not recorded as shipped, or left the unmarked folder ({sorted(p.name for p in SYMBOLS.iterdir())})")
        after = export_crash(toolchain, app)
        if not (SYMBOLS / shipped).exists() or not (SYMBOLS / after).exists() or not legacy.exists():
            raise CheckFailed(f"symbol retention: a later export deleted a shipped build's or a record-less folder ({sorted(p.name for p in SYMBOLS.iterdir())})")
    finally:
        presets.write_text(original)
        shutil.rmtree(legacy, ignore_errors=True)
        if shipped is not None:
            shutil.rmtree(SYMBOLS / shipped, ignore_errors=True)  # Made by this check: not kept.
    print("PASS symbol retention", flush=True)


def check_linux_crash(toolchain):
    """A real crash in compiled code, in Docker: symbolize and addr2line name main.gd.

    x86-64, through Rosetta for Linux: OS.crash() traps, which is SIGILL on
    x86-64 but SIGTRAP on arm64, and Godot's Linux crash handler catches
    only SIGSEGV, SIGFPE and SIGILL (platform/linuxbsd/crash_handler_linuxbsd.cpp).
    """
    target = "linux-x86_64"
    binary = godot_binary(target)
    store = WORK / "linux-symbols"
    shutil.rmtree(store, ignore_errors=True)
    # The official editor binary loads the debug library; the release one is
    # put in its place, since no Linux release template is installed here.
    library = CRASH / "bin" / zig_build.library_name(target, "template_debug")
    gdnc_build(toolchain, target, "template_release", library, "--symbols", str(store), project=CRASH)
    docker = ["docker", "run", "--rm", "--platform", ARCHITECTURES[target][1], "-v", f"{binary.parent}:/g", "-v", f"{WORK}:/w", "ubuntu:26.04"]
    # Godot's Linux crash handler runs addr2line on the engine's frames, and
    # crashes itself (then hangs) if it is missing, so install binutils.
    game = subprocess.run(docker + ["sh", "-c", "apt-get update -qq >/dev/null && apt-get install -y -qq binutils >/dev/null && "
                                    f"/g/{binary.name} --headless --path /w/crash -- --gdnc"],
                          capture_output=True, text=True, timeout=RUN_TIMEOUT_SECONDS)
    log = game.stdout + game.stderr
    if "Program crashed" not in log:
        raise CheckFailed(f"linux-crash: the game did not crash\n{log[-3000:]}")
    crash = WORK / "linux-crash.txt"
    crash.write_text(log)
    crash_line = source_line("OS.crash(")
    output = gdnc(toolchain, CRASH, "symbolize", "--symbols", str(store), str(crash))
    if f"res://main.gd:{crash_line} in crash_now" not in output.stdout:
        raise CheckFailed(f"linux-crash: symbolize did not name crash_now\n{output.stdout[-3000:]}\n{output.stderr[-2000:]}")

    offsets = re.findall(rf"\({re.escape(library.name)}\+([0-9a-f]+)\)", log)
    info = json.loads((store / "functions.json").read_text())
    # In a native arm64 container, with binutils for x86-64 (fast, unlike Rosetta).
    # With inlined frames (-i), as `symbolize` asks: the crash's frame is inside
    # the runtime's inline engine-call helper, which -i names main.gd's line under.
    script = ("apt-get update -qq >/dev/null && apt-get install -y -qq binutils-x86-64-linux-gnu >/dev/null && "
              f"x86_64-linux-gnu-addr2line -i -e /w/{store.name}/{info['debug_file']} " + " ".join(f"0x{int(offset, 16) - 1:x}" for offset in offsets))
    native = ["docker", "run", "--rm", "--platform", "linux/arm64", "-v", f"{WORK}:/w", "ubuntu:26.04"]
    lines = subprocess.run(native + ["sh", "-c", script], capture_output=True, text=True, timeout=RUN_TIMEOUT_SECONDS)
    if f"main.gd:{crash_line}" not in lines.stdout:
        raise CheckFailed(f"linux-crash: addr2line did not name main.gd:{crash_line}\n{lines.stdout[-2000:]}\n{lines.stderr[-2000:]}")
    print("PASS linux-crash", flush=True)


def check_names(toolchain):
    """Release libraries hold none of the names `report --names` strips."""
    runtime = toolchain / "runtime" / "macos-arm64" / "template_release" / "libgdnc_runtime.a"
    baseline = set(run(["strings", "-a", str(runtime)]).stdout.splitlines())
    for project in (PROJECT, REPO / "tests" / "projects" / "debugger"):
        report = gdnc(toolchain, project, "report", "--names").stdout
        if "stripped names:" not in report:
            raise CheckFailed(f"names {project.name}: no report\n{report[-2000:]}")
        listed = report.split("stripped names:\n")[1].split("\n")
        stripped = {line.strip() for line in listed if line.startswith("  ")}
        if not stripped or "every name is kept" in report:
            raise CheckFailed(f"names {project.name}: nothing is stripped\n{report[-3000:]}")
        library = WORK / "names" / project.name / zig_build.library_name("macos-arm64", "template_release")
        gdnc_build(toolchain, "macos-arm64", "template_release", library, project=project)
        found = (set(run(["strings", "-a", str(library)]).stdout.splitlines()) - baseline) & stripped
        if found:
            raise CheckFailed(f"names {project.name}: the release library still holds stripped names {sorted(found)}")
        print(f"PASS names {project.name} ({len(stripped)} stripped)", flush=True)


def check_protect(toolchain):
    """--protect-strings hides String constants and changes nothing else."""
    emitted = WORK / "protect" / "emit"
    gdnc(toolchain, PROJECT, "emit-all", str(emitted))
    constants = {bytes(text, "utf-8").decode("unicode_escape") for cpp in emitted.glob("script_*.cpp")
                 for text in re.findall(r'gdnc::intern_string\("((?:[^"\\]|\\.)*)"\)', cpp.read_text())}
    # `strings` lists runs of 4 or more; script paths stay readable (they
    # name the compiled scripts, and the pack lists them anyway).
    constants = {text for text in constants if len(text) >= 4 and not text.startswith("res://")}
    # A constant that is also a class_name stays readable as the class's name.
    constants -= {name for cpp in emitted.glob("script_*.cpp")
                  for name in re.findall(r'/\* global_name \*/ "([^"]*)"', cpp.read_text())}
    if not constants:
        raise CheckFailed("protect: found no string constants in phase3")
    runtime = toolchain / "runtime" / "macos-arm64" / "template_release" / "libgdnc_runtime.a"
    baseline = set(run(["strings", "-a", str(runtime)]).stdout.splitlines())
    library = WORK / "protect" / zig_build.library_name("macos-arm64", "template_release")
    gdnc_build(toolchain, "macos-arm64", "template_release", library, "--protect-strings", "--key", "ab" * 32)
    found = (set(run(["strings", "-a", str(library)]).stdout.splitlines()) - baseline) & constants
    if found:
        raise CheckFailed(f"protect: the library still holds string constants {sorted(found)[:10]}")

    # Run from source with a protected debug library: the output is unchanged.
    copy = WORK / "protect" / "phase3"
    shutil.rmtree(copy, ignore_errors=True)
    shutil.copytree(PROJECT, copy, ignore=shutil.ignore_patterns("build", ".godot", "*.dylib", "*.dSYM", "export_presets.cfg"))
    import_project(copy)
    gdnc_build(toolchain, "macos-arm64", "template_debug", copy / "bin" / zig_build.library_name("macos-arm64", "template_debug"),
               "--protect-strings", "--key", "cd" * 32, project=copy)
    expect_output("protect", run([GODOT, "--headless", "--path", str(copy), "--", "--gdnc"]), project=PROJECT)
    print(f"PASS protect ({len(constants)} constants)", flush=True)


def check_modding(toolchain):
    """A mod reaches the compiled game by name only with --keep-public-names."""
    source = REPO / "tests" / "projects" / "modding"
    copy = WORK / "modding"
    shutil.rmtree(copy, ignore_errors=True)
    shutil.copytree(source, copy)
    # Mods live outside the project, as user://mods would.
    mods = WORK / "modding-mods"
    shutil.rmtree(mods, ignore_errors=True)
    shutil.move(copy / "mods", mods)
    import_project(copy)
    # The editor binary loads the debug library; the stripped release build
    # takes its place (no release template runs projects from source).
    library = copy / "bin" / zig_build.library_name("macos-arm64", "template_debug")
    for keep, expected in ((True, ["gold 15", "final gold 15"]), (False, ["final gold 10"])):
        library.unlink(missing_ok=True)
        gdnc_build(toolchain, "macos-arm64", "template_release", library, *(["--keep-public-names"] if keep else []), project=copy)
        game = run([GODOT, "--headless", "--path", str(copy), "--", "--gdnc", "--mods", str(mods)])
        lines = [line for line in game.stdout.splitlines() if "gold" in line]
        if game.returncode != 0 or lines != expected or (not keep and "add_gold" not in game.stderr):
            raise CheckFailed(f"modding (keep public names: {keep}): expected {expected}, got {lines}, exit {game.returncode}\n{game.stdout[-2000:]}\n{game.stderr[-2000:]}")
    print("PASS modding", flush=True)


def run_stripped(toolchain, name):
    """tests/projects/``name`` run interpreted, then as a stripped release
    build; return (interpreted lines, compiled run, the build's output)."""
    copy = WORK / name
    shutil.rmtree(copy, ignore_errors=True)
    shutil.copytree(REPO / "tests" / "projects" / name, copy)
    import_project(copy)
    interpreted = game_lines(run([GODOT, "--headless", "--path", str(copy)]).stdout)
    # As in check_modding: the release build in the debug library's place.
    library = copy / "bin" / zig_build.library_name("macos-arm64", "template_debug")
    built = gdnc_build(toolchain, "macos-arm64", "template_release", library, project=copy)
    return interpreted, run([GODOT, "--headless", "--path", str(copy), "--", "--gdnc"]), built.stdout


def check_stripping(toolchain):
    """Engine features that look names up still work in a stripped release build."""
    interpreted, compiled, built = run_stripped(toolchain, "stripping")
    if not re.search(r"gdnc: names: \d+ kept, [1-9]\d* stripped", built):
        raise CheckFailed(f"stripping: the build stripped nothing\n{built[-2000:]}")
    if game_lines(compiled.stdout) != interpreted or len(interpreted) != 6:
        raise CheckFailed(f"stripping: interpreted {interpreted}, stripped {game_lines(compiled.stdout)}\n{compiled.stderr[-2000:]}")
    print("PASS stripping", flush=True)


def check_computed_names(toolchain):
    """Every place that finds a member by a name built at run time is reported, and no other; the release build finds them all."""
    project = REPO / "tests" / "projects" / "computed_names"
    marked = [number for number, line in enumerate((project / "main.gd").read_text().splitlines(), 1) if line.endswith("# computed")]
    report = gdnc(toolchain, project, "report", "--names").stdout
    reported = sorted({int(number) for number in re.findall(r"^  res://main\.gd:(\d+): ", report, re.MULTILINE)})
    if reported != marked:
        raise CheckFailed(f"computed names: lines {sorted(set(marked) - set(reported))} not reported, {sorted(set(reported) - set(marked))} reported wrongly\n{report[-2000:]}")
    interpreted, compiled, _ = run_stripped(toolchain, "computed_names")
    if game_lines(compiled.stdout) != interpreted or len(interpreted) < 15:
        raise CheckFailed(f"computed names: interpreted {interpreted}, stripped {game_lines(compiled.stdout)}\n{compiled.stderr[-2000:]}")
    print("PASS computed names", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--skip-linux", action="store_true", help="skip the Docker run")
    args = parser.parse_args()
    # `gdnc build` looks for Emscripten where EMSDK says; the tools also know the development one.
    os.environ.setdefault("EMSDK", str(REPO / "build" / "web-spike" / "emsdk"))
    try:
        toolchain = package(link_zig=True, targets=list(zig_build.TARGETS))
        check_strip(toolchain)
        check_layout(toolchain)
        check_names(toolchain)
        check_stripping(toolchain)
        check_computed_names(toolchain)
        check_protect(toolchain)
        check_modding(toolchain)
        setup_crash_project(toolchain)
        check_symbols(toolchain)
        check_export(toolchain)
        if not args.skip_linux:
            check_linux_crash(toolchain)
    except CheckFailed as failure:
        print(f"FAIL {failure}")
        return 1
    finally:
        remove_exports(OUT)
        shutil.rmtree(WORK, ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
