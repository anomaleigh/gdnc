#!/usr/bin/env python3
"""Paired benchmark runs that can tell code placement from code changes.

Not a check. Identical machine code moves 3 to 9 % with where the linker
puts it (docs/benchmarks-history.md, "The 1.0 dip" and "Coroutine fixes,
bridge speed-ups and code placement"), so one A/B of two builds cannot say
whether a change or its placement moved a benchmark. This tool measures
tests/bench compiled for macOS arm64 in release:

- --snapshot copies the toolchain built from the current tree
  (package_toolchain.py --link-zig, macOS arm64) out of build/, with the
  revision and any uncommitted diff, so it can be a baseline later.
- --calibrate runs one exported app against itself (A/A) in pairs, AB then
  BA, and fails unless the three cases that moved on 2026-12-19 show a
  median bias under 1 % with a 95 % interval inside ±2 %. It also exports
  the same sources twice and fails unless their code is identical.
- --baseline and --candidate compare two toolchains: the production layout
  and, per seed, a layout moved by padding the harness compiles ahead of
  each generated source's functions (a wrapper around the toolchain's zig;
  nothing GDNC ships changes). Each layout's achieved offsets are read from the dSYM.
- --resume continues an interrupted run; a half pair is dropped. Each run
  exports its own copy of tests/bench, taken when it started.

Every run's raw timings go to raw.jsonl before anything is summarised. A
run whose results differ from the first one's, a missing case, a failed
export or a script left uncompiled makes the evidence invalid (exit 2).
Times are medians of the calls after the first ("settled") and the first
call, kept apart, in microseconds; a change is 100 × (after / before − 1).
Uncertainty comes from resampling whole rounds (one pair per layout), never
calls within one process. Cases under 100 µs are listed apart and left out
of the geometric mean, as in tools/bench.py.

Outputs go to build/layout-bench/<run>/: manifest.json, raw.jsonl,
builds/<label>/ (symbols.tsv, functions.tsv with offsets and loop heads,
disassembly), diff/ (normalised code differences) and report.md. Exported
apps go to the temporary exports folder (spike1_check.EXPORTS) and are
deleted when the run completes.

Usage:
    python3 tools/layout_bench.py --self-test
    python3 tools/layout_bench.py --snapshot NAME
    python3 tools/layout_bench.py --calibrate --baseline PATH [--pairs 9]
    python3 tools/layout_bench.py --baseline PATH --candidate PATH [--seeds 11,23,37,53] [--pairs 9]
    python3 tools/layout_bench.py --resume RUN_DIR
"""

import argparse
import datetime
import hashlib
import json
import math
import os
import platform
import random
import re
import shutil
import statistics
import struct
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from bench import PROJECT, RELEASE_PRESETS, timings  # noqa: E402
PROJECT_IGNORE = shutil.ignore_patterns(".godot", "*.dylib", "*.dSYM", "export_presets.cfg")
from spike1_check import EXPORTS, GODOT, CheckFailed, app_binary, import_project  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
ROOT = REPO / "build" / "layout-bench"
TARGET = "macos-arm64"
LIBRARY = "libgdnc.macos.template_release.dylib"
# The cases that moved with identical machine code on 2026-12-19
# (docs/benchmarks-history.md), which the calibration gate is about.
PRIORITY = ("game_typed_checks", "game_untyped_int_utilities", "game_match")
# Decided before any result (docs/layout-stability-spec.md): never relaxed after.
GATE_BIAS = 1.0
GATE_INTERVAL = 2.0
MIN_EFFECT = 3.0
RESOLUTION_US = 100  # tools/bench.py leaves shorter times out of its geometric mean.
BOOTSTRAP = 4000
RUN_TIMEOUT = 600
# Calls of each case in one launch (bench.gd's ++ --calls=N; tools/bench.py
# keeps its 6). Set after the 31-pair calibration on 2026-12-19 failed with
# per-launch scatter of 3.6 % on game_match from a median of 5 settled calls:
# 30 settled calls should roughly halve it if the scatter is within a launch.
BENCH_CALLS = 31
# Entry condition for each pair, decided before the runs it governs: the
# first calibration (2026-12-19) ran while other programs used 6 to 7 cores
# and its first pairs were 30 to 53 % slow. A pair waits for a quiet machine;
# no run is ever dropped after it is measured. The load average is recorded,
# not tested: it counts the benchmark's own runs, so a limit on it made each
# pair wait a minute or two for the previous one to decay.
QUIET_OTHERS = 150.0  # %CPU of all other processes over QUIET_SAMPLE s: one busy core of ten allowed.
QUIET_SAMPLE = 5
QUIET_WAIT = 600


class Invalid(Exception):
    """Evidence that cannot support a conclusion: never summarised as if it could."""


class Busy(Invalid):
    """Other programs kept the machine busy: the run pauses, its builds kept for --resume."""


# ---------------------------------------------------------------- records

def sha256_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as source:
        for block in iter(lambda: source.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def sha256_tree(root):
    """One digest of every file under ``root`` (paths and contents), following no symlinks."""
    digest = hashlib.sha256()
    for path in sorted(p for p in Path(root).rglob("*") if p.is_file() and not p.is_symlink()):
        digest.update(str(path.relative_to(root)).encode() + b"\0" + sha256_file(path).encode())
    return digest.hexdigest()


def output(command, **kwargs):
    return subprocess.run(command, capture_output=True, text=True, check=True, **kwargs).stdout.strip()


def fingerprint(toolchain):
    """What decides the code a toolchain builds: compiler, CLI, runtime, headers, zig."""
    toolchain = Path(toolchain)
    zig = toolchain / "zig" / ("zig.real" if (toolchain / "zig" / "zig.real").exists() else "zig")
    return {
        "gdnc": sha256_file(toolchain / "gdnc"),
        "gdnc_cli": sha256_file(toolchain / "gdnc_cli.gd"),
        "runtime": sha256_file(toolchain / "runtime" / TARGET / "template_release" / "libgdnc_runtime.a"),
        "headers": sha256_tree(toolchain / "runtime" / "include"),
        # The compile and link flags `gdnc build` reads (package_toolchain.py writes them).
        "flags": sha256_file(toolchain / "runtime" / "flags.json"),
        "version": (toolchain / "VERSION").read_text().strip() if (toolchain / "VERSION").exists() else "",
        "zig": output([str(zig), "version"]),
    }


def machine():
    sysctl = lambda key: output(["sysctl", "-n", key])  # noqa: E731
    return {"cpu": sysctl("machdep.cpu.brand_string"), "memory": sysctl("hw.memsize"), "macos": platform.mac_ver()[0],
            "godot": output([GODOT, "--version"]), "python": platform.python_version()}


def template_digest():
    version = output([GODOT, "--version"]).split(".official")[0]
    folder = Path.home() / "Library" / "Application Support" / "Godot" / "export_templates"
    for candidate in sorted(folder.glob("*")):
        if version == candidate.name and (candidate / "macos.zip").exists():
            return {"template": str(candidate / "macos.zip"), "sha256": sha256_file(candidate / "macos.zip")}
    return {"template": "not found", "sha256": ""}


# ---------------------------------------------------------------- snapshot

def snapshot(name):
    """Package the current tree's toolchain for macOS arm64 and copy it to ROOT/toolchains/``name``."""
    from package_toolchain import package
    dest = ROOT / "toolchains" / name
    if dest.exists():
        raise SystemExit(f"{dest} exists: choose another name or delete it")
    built = package(link_zig=True, targets=[TARGET])
    dest.parent.mkdir(parents=True, exist_ok=True)
    # A clone on APFS: no space until either side changes. The zig folder
    # holds symlinks to the installed zig (--link-zig), kept as they are.
    subprocess.run(["cp", "-cR", str(built), str(dest)], check=True)
    for other in (dest / "runtime").iterdir():
        if other.is_dir() and other.name not in (TARGET, "include"):
            shutil.rmtree(other)
    diff = output(["git", "diff", "HEAD"], cwd=REPO)
    (dest / "revision.json").write_text(json.dumps({
        "head": output(["git", "rev-parse", "HEAD"], cwd=REPO),
        "dirty": bool(diff), "diff_sha256": hashlib.sha256(diff.encode()).hexdigest(),
        "untracked": output(["git", "ls-files", "--others", "--exclude-standard"], cwd=REPO).splitlines(),
        "fingerprint": fingerprint(dest), "made": now()}, indent=1))
    if diff:
        (dest / "revision.diff").write_text(diff + "\n")
    print(f"toolchain {dest}")


def now():
    return datetime.datetime.now().astimezone().isoformat(timespec="seconds")


# ---------------------------------------------------------------- layouts

def padding(seed):
    """Bytes of padding ahead of each game object's functions for layout ``seed``; 0 is production.

    4 to 252 bytes, a multiple of 4 (an arm64 instruction), from a hash of
    the seed alone: no seed is chosen or dropped for the address it gives.
    """
    if seed == 0:
        return 0
    return 4 * (1 + int(hashlib.sha256(f"layout-{seed}".encode()).hexdigest(), 16) % 63)


# Padding at the link moved the game's objects in whole 64-byte steps only
# (the linker aligns each object's code to 64 bytes; 2026-12-19, every
# function kept its offset mod 64), so the padding goes at the start of each
# game object instead, ahead of its functions, which are 4-byte aligned.
WRAPPER = """#!/bin/sh
# layout_bench.py: compiles PAD ahead of each generated source's functions.
real="$(dirname "$0")/zig.real"
case " $* " in *" -include-pch "*" -c "*) ;; *) exec "$real" "$@" ;; esac
first="$1"; shift
exec "$real" "$first" -include "__PAD__" "$@"
"""

# Module-level asm comes first in the object; no_dead_strip keeps it linked.
PAD_SOURCE = """__asm__(".text\\n.p2align 2\\n.no_dead_strip _gdnc_layout_pad\\n_gdnc_layout_pad:\\n.space {size}, 0\\n");
"""


def layout_toolchain(base, seed, work):
    """``base`` itself for the production layout, else a clone of it whose zig
    compiles padding(seed) bytes ahead of the functions of each generated source."""
    if seed == 0:
        return Path(base)
    dest = work / f"toolchain-{seed}"
    work.mkdir(parents=True, exist_ok=True)
    if (dest / "zig" / "zig.real").exists():
        return dest
    shutil.rmtree(dest, ignore_errors=True)
    subprocess.run(["cp", "-cR", str(base), str(dest)], check=True)
    real = (Path(base) / "zig" / "zig").resolve()
    shutil.rmtree(dest / "zig")
    (dest / "zig").mkdir()
    (dest / "zig" / "lib").symlink_to((Path(base) / "zig" / "lib").resolve())
    (dest / "zig" / "zig.real").symlink_to(real)
    pad = dest / "zig" / "pad.h"
    pad.write_text(PAD_SOURCE.format(size=padding(seed)))
    wrapper = dest / "zig" / "zig"
    wrapper.write_text(WRAPPER.replace("__PAD__", str(pad)))
    wrapper.chmod(0o755)
    return dest


# ---------------------------------------------------------------- exports

def export(toolchain, base_toolchain, work, label, run_dir, run_name):
    """Export the run's copy of tests/bench compiled with ``toolchain`` (a project copy of
    its own in ``work``); keep its symbols and
    code tables in run_dir/builds/``label``. Returns the build record."""
    record_dir = run_dir / "builds" / label
    record_file = record_dir / "build.json"
    app = EXPORTS / "layout-bench" / run_name / f"{label}.app"
    expected = fingerprint(toolchain)
    if record_file.exists() and app.exists():
        record = json.loads(record_file.read_text())
        if record["fingerprint"] == expected:
            return record
    shutil.rmtree(record_dir, ignore_errors=True)
    record_dir.mkdir(parents=True)
    if not (work / "project.godot").exists():
        shutil.copytree(run_dir / "project", work, ignore=PROJECT_IGNORE)
        presets = RELEASE_PRESETS.split("[preset.1]")[0]
        (work / "export_presets.cfg").write_text(presets)
        import_project(work)
        # The editor library, which carries the export plugin; always the base toolchain's.
        from zig_build import library_name
        built = subprocess.run([str(Path(base_toolchain) / "gdnc"), "--headless", "--path", str(work), "--script", str(Path(base_toolchain) / "gdnc_cli.gd"), "--",
                                "build", "--target", TARGET, "--config", "template_debug", str(work / "bin" / library_name(TARGET, "template_debug"))],
                               capture_output=True, text=True, timeout=900)
        if "gdnc: built" not in built.stdout:
            raise Invalid(f"building the editor library failed\n{built.stdout[-3000:]}\n{built.stderr[-3000:]}")
    symbols_root = work / ".godot" / "gdnc" / "symbols"
    shutil.rmtree(symbols_root, ignore_errors=True)
    app.parent.mkdir(parents=True, exist_ok=True)
    (app.parent / ".gdignore").touch()
    shutil.rmtree(app, ignore_errors=True)
    exported = subprocess.run([GODOT, "--headless", "--path", str(work), "--export-release", "Compiled", str(app)],
                              capture_output=True, text=True, timeout=1800, env=dict(os.environ, GDNC_TOOLCHAIN=str(toolchain)))
    (record_dir / "export.log").write_text(exported.stdout + "\n" + exported.stderr)
    if exported.returncode != 0 or not app.exists():
        raise Invalid(f"exporting {label} failed; log in {record_dir / 'export.log'}")
    library = app / "Contents" / "Frameworks" / LIBRARY
    dsyms = sorted(symbols_root.rglob(f"{LIBRARY}.dSYM"))
    if not library.exists() or len(dsyms) != 1:
        raise Invalid(f"{label}: expected one compiled library and one dSYM, found {library.exists()} and {len(dsyms)}")
    dwarf = dsyms[0] / "Contents" / "Resources" / "DWARF" / LIBRARY
    shutil.copytree(dsyms[0], record_dir / dsyms[0].name)
    dwarf = record_dir / dsyms[0].name / "Contents" / "Resources" / "DWARF" / LIBRARY
    lib = macho(library.read_bytes())
    sym = macho(dwarf.read_bytes())
    if lib["uuid"] != sym["uuid"]:
        raise Invalid(f"{label}: the dSYM's UUID {sym['uuid']} is not the library's {lib['uuid']}")
    functions = code_table(library, dwarf, record_dir)
    if not any(f["script"] for f in functions.values()):
        raise Invalid(f"{label}: no generated script function in the library: the game was not compiled")
    record = {"label": label, "app": str(app), "library": str(library), "dwarf": str(dwarf), "uuid": lib["uuid"],
              "text_sha256": hashlib.sha256(lib["text"]).hexdigest(), "text_address": lib["text_address"],
              "text_size": len(lib["text"]), "library_size": library.stat().st_size,
              "fingerprint": expected, "toolchain": str(toolchain), "made": now()}
    record_file.write_text(json.dumps(record, indent=1))
    return record


# ---------------------------------------------------------------- Mach-O

def macho(data):
    """UUID, and __TEXT,__text's address and bytes, of a 64-bit Mach-O image."""
    magic, _, _, _, ncmds, _, _, _ = struct.unpack_from("<IiiIIIII", data, 0)
    if magic != 0xFEEDFACF:
        raise Invalid("not a 64-bit little-endian Mach-O file")
    offset, result = 32, {"uuid": None, "text": b"", "text_address": 0}
    for _ in range(ncmds):
        command, size = struct.unpack_from("<II", data, offset)
        if command == 0x1B:  # LC_UUID
            result["uuid"] = data[offset + 8:offset + 24].hex()
        elif command == 0x19:  # LC_SEGMENT_64
            nsects = struct.unpack_from("<I", data, offset + 64)[0]
            for i in range(nsects):
                section = offset + 72 + 80 * i
                name = data[section:section + 16].rstrip(b"\0").decode()
                segment = data[section + 16:section + 32].rstrip(b"\0").decode()
                address, length, file_offset = struct.unpack_from("<QQI", data, section + 32)
                if (segment, name) == ("__TEXT", "__text"):
                    result["text_address"] = address
                    result["text"] = data[file_offset:file_offset + length] if file_offset else b""
        offset += size
    return result


# ---------------------------------------------------------------- code tables

BRANCH = re.compile(r"^(b|bl|b\.\w+|cbz|cbnz|tbz|tbnz)$")
HEX = re.compile(r"0x[0-9a-f]+")


def symbols(dwarf):
    """[(address, name)] of the functions in the dSYM's symbol table, demangled, by address."""
    text = output(["nm", "-n", "--defined-only", "-C", str(dwarf)])
    table = []
    for line in text.splitlines():
        parts = line.split(" ", 2)
        if len(parts) == 3 and parts[1] in ("t", "T"):
            table.append((int(parts[0], 16), parts[2]))
    return table


def disassemble(library):
    """{address: (mnemonic, operands)} of the library's __text."""
    text = output(["objdump", "-d", "--no-show-raw-insn", "--section=__text", str(library)])
    code = {}
    for line in text.splitlines():
        match = re.match(r"^\s*([0-9a-f]+):\s+(\S+)\s*(.*)$", line)
        if match:
            # Without objdump's notes: "// =0x10" and "<symbol+0x638>" are not operands.
            operands = re.sub(r"\s*<[^>]*>", "", match.group(3).split("//")[0]).strip()
            code[int(match.group(1), 16)] = (match.group(2), operands)
    return code


def stubs(library):
    """[(address, name)] of the library's stubs (calls to imported functions,
    outside __text), from its indirect symbol table."""
    text = output(["otool", "-Iv", str(library)])
    table, inside = [], False
    for line in text.splitlines():
        if line.startswith("Indirect symbols for"):
            inside = "stubs)" in line
        elif inside:
            match = re.match(r"^0x([0-9a-f]+)\s+\S+\s+(\S+)", line)
            if match:
                table.append((int(match.group(1), 16), match.group(2)))
    return table


def script_of(name):
    """(script id, function) of a generated symbol (gdnc_script_<id>::fn<n>_<name>...), else ("", "")."""
    match = re.search(r"gdnc_script_(\d+)::(\w+)", name)
    return (match.group(1), match.group(2)) if match else ("", "")


def code_table(library, dwarf, record_dir):
    """Each function's start, size, offsets and loop heads; writes symbols.tsv,
    functions.tsv and disasm/<n>.s (generated functions only) in record_dir."""
    table = symbols(dwarf)
    code = disassemble(library)
    addresses = sorted(code)
    (record_dir / "symbols.tsv").write_text("".join(f"{a:x}\t{n}\n" for a, n in table))
    functions = {}
    starts = [a for a, _ in table]
    seen = {}
    for i, (start, name) in enumerate(table):
        if name.lstrip("_") == "gdnc_layout_pad":
            continue  # The harness's padding: it bounds the function before it, and is no function.
        end = starts[i + 1] if i + 1 < len(starts) else (addresses[-1] + 4 if addresses else start)
        insns = [(a, *code[a]) for a in addresses_between(addresses, start, end)]
        script, function = script_of(name)
        # Same-named functions (static, in several objects) by their order, not their address, which moves.
        seen[name] = seen.get(name, 0) + 1
        key = name if seen[name] == 1 else f"{name}#{seen[name]}"
        functions[key] = {"start": start, "size": end - start, "count": len(insns), "script": script, "function": function,
                          "loops": loop_heads(insns, start, end), "insns": insns}
    entries = stubs(library)
    for i, (start, name) in enumerate(entries):
        size = entries[i + 1][0] - start if i + 1 < len(entries) else 12
        functions[f"stub:{name}"] = {"start": start, "size": size, "count": 0, "script": "", "function": "", "loops": [], "insns": []}
    lines = ["name\tstart\tsize\tinstructions\tmod16\tmod32\tmod64\tloop heads (offset mod 64)"]
    for name, f in functions.items():
        loops = " ".join(f"{h - f['start']:x}({h % 64})" for h, _ in f["loops"])
        lines.append(f"{name}\t{f['start']:x}\t{f['size']}\t{f['count']}\t{f['start'] % 16}\t{f['start'] % 32}\t{f['start'] % 64}\t{loops}")
    (record_dir / "functions.tsv").write_text("\n".join(lines) + "\n")
    return functions


def addresses_between(addresses, start, end):
    import bisect
    return addresses[bisect.bisect_left(addresses, start):bisect.bisect_left(addresses, end)]


def loop_heads(insns, start, end):
    """[(head, back edge)]: targets of branches back within the function."""
    heads = []
    for address, mnemonic, operands in insns:
        if BRANCH.match(mnemonic):
            target = branch_target(operands)
            if target is not None and start <= target <= address < end:
                heads.append((target, address))
    return sorted(set(heads))


def branch_target(operands):
    found = HEX.findall(operands)
    return int(found[-1], 16) if found else None


PRINT_ERROR = "godot::_err_print_error(char const*, char const*, int, char const*, bool, bool)"


def found_name(operands):
    """The function a normalised branch reaches outside its own, or None."""
    match = re.search(r"<(.+)\+0x[0-9a-f]+>$", operands)
    return match.group(1) if match else None


def mask_line_number(lines):
    """Masks the source line (w2) passed to the _err_print_error() call that
    follows ``lines``: it moves with any edit above it in the file."""
    for i in range(len(lines) - 1, -1, -1):
        if BRANCH.match(lines[i].split(" ")[0]):
            return
        if re.match(r"mov w2, #", lines[i]):
            lines[i] = "mov w2, @line"
            return


def normalise(function, owner):
    """Instructions of ``function`` with addresses made symbolic: a branch
    within the function becomes the index of its target instruction, one
    elsewhere the name of the function it reaches plus the offset, and an
    adrp page (relocated data) "@page", and the add or load offset from a
    register holding such a page "@pageoff". Registers, constants, memory offsets
    and order stay. ``owner(address)`` gives (name, offset) or None; an
    unresolved branch target raises Invalid (fail closed)."""
    index = {a: i for i, (a, _, _) in enumerate(function["insns"])}
    lines = []
    paged = set()  # Registers holding an adrp page: their add/load offset is the low bits of a relocated address.
    for address, mnemonic, operands in function["insns"]:
        registers = re.findall(r"\b[xw]\d+\b", operands)
        written = registers[0].replace("w", "x") if registers and not mnemonic.startswith(("st", "cmp", "cmn", "tst", "b", "cb", "tb")) else None
        base = re.search(r"\[(x\d+), #-?0x[0-9a-f]+\]", operands)
        if mnemonic == "add" and len(registers) >= 2 and registers[1] in paged and re.search(r"#0x[0-9a-f]+$", operands):
            operands = re.sub(r"#0x[0-9a-f]+$", "@pageoff", operands)
        elif base and base.group(1) in paged and mnemonic.startswith(("ld", "st")):
            operands = operands.replace(base.group(0), f"[{base.group(1)}, @pageoff]")
        if BRANCH.match(mnemonic):
            target = branch_target(operands)
            if target in index:
                operands = re.sub(r"0x[0-9a-f]+$", f"L{index[target]}", operands)
            else:
                found = owner(target)
                if found is None:
                    raise Invalid(f"unresolved branch target {target:#x} at {address:#x}: {mnemonic} {operands}")
                operands = re.sub(r"0x[0-9a-f]+$", f"<{found[0]}+{found[1]:#x}>", operands)
            if found_name(operands) == PRINT_ERROR:
                mask_line_number(lines)
        elif mnemonic == "adrp":
            operands = re.sub(r"0x[0-9a-f]+$", "@page", operands)
        elif mnemonic == "adr":  # A jump table's base, or data nearby.
            target = branch_target(operands)
            found = None if target in index else owner(target)
            operands = re.sub(r"0x[0-9a-f]+$", f"L{index[target]}" if target in index else f"<{found[0]}+{found[1]:#x}>" if found else "@data", operands)
        if written:
            paged.discard(written)
            if mnemonic == "adrp":
                paged.add(written)
        lines.append(f"{mnemonic} {operands}".strip())
    return lines


def owner_lookup(functions):
    import bisect
    starts = sorted((f["start"], name, f["size"]) for name, f in functions.items())
    keys = [s[0] for s in starts]

    def owner(address):
        i = bisect.bisect_right(keys, address) - 1
        if i < 0:
            return None
        start, name, size = starts[i]
        return (name, address - start) if address < start + max(size, 4) else None
    return owner


def compare_code(before, after, out_dir):
    """Match functions by name; compare normalised code and placement apart.
    Returns {"same", "changed", "missing", "added", "moved"} and writes diffs."""
    import difflib
    out_dir.mkdir(parents=True, exist_ok=True)
    owners = owner_lookup(before), owner_lookup(after)
    result = {"same": 0, "changed": [], "missing": sorted(set(before) - set(after)), "added": sorted(set(after) - set(before)), "moved": 0}
    for name in sorted(set(before) & set(after)):
        a, b = before[name], after[name]
        if not name.startswith("stub:") and a["start"] % 64 != b["start"] % 64:
            result["moved"] += 1
        code_a, code_b = normalise(a, owners[0]), normalise(b, owners[1])
        if code_a == code_b:
            result["same"] += 1
            continue
        result["changed"].append(name)
        safe = re.sub(r"[^\w.-]", "_", name)[:120]
        (out_dir / f"{safe}.diff").write_text("\n".join(difflib.unified_diff(code_a, code_b, "before", "after", lineterm="")) + "\n")
    return result


def canonical(text):
    """``text`` without the numbers of a script's constants (name_12(), string_3()):
    one constant more or fewer renumbers the rest."""
    return re.sub(r"(::\(anonymous namespace\)::[a-z_]+?)_\d+", r"\1", text)


def shapes(functions):
    """{canonical name: {instructions}} of a build's functions, without what
    moves when only data does: offsets into memory and constants' numbers."""
    owner = owner_lookup(functions)
    result = {}
    for name, function in functions.items():
        lines = tuple(re.sub(r"\[(\w+)(?:, (?:#-?0x[0-9a-f]+|@pageoff))?\]", r"[\1]", canonical(line)) for line in normalise(function, owner))
        result.setdefault(canonical(name), set()).add(lines)
    return result


def cases_with_changed_code(before, after, cases, out_dir):
    """(changed cases, other changed functions) of two builds' code tables.
    ``cases`` gives each case's GDScript functions, {case: [name]}. A
    case is changed when its generated functions, or any function they reach
    by direct calls, differ (shapes()), or none is found. Functions reached only
    through a pointer (a callable, a method the engine calls) cannot be
    followed: the changed ones no case reaches are returned to be shown.
    Writes each changed function's diff in ``out_dir``."""
    import difflib
    before, after = shapes(before), shapes(after)
    changed = {name for name in {*before, *after} if before.get(name) != after.get(name)}
    out_dir.mkdir(parents=True, exist_ok=True)
    for name in changed:
        a, b = ([line for lines in sorted(side.get(name, ())) for line in lines] for side in (before, after))
        (out_dir / f"{re.sub(r'[^\w.-]', '_', name)[:120]}.diff").write_text("\n".join(difflib.unified_diff(a, b, "before", "after", lineterm="")) + "\n")
    calls = {name: {found_name(line) for lines in bodies for line in lines} - {None} for name, bodies in after.items()}
    cases_changed, reached = set(), set()
    for case, names in cases.items():
        wanted = re.compile(rf"fn\d+_({'|'.join(map(re.escape, names))})(_native|_body)?")
        seen = {name for name in after if wanted.fullmatch(script_of(name)[1])}
        todo = list(seen)
        while todo:
            for callee in calls.get(todo.pop(), ()):
                if callee not in seen:
                    seen.add(callee)
                    todo.append(callee)
        reached |= seen
        if not seen or seen & changed:
            cases_changed.add(case)
    return cases_changed, sorted(changed - reached)


def placement(functions, cases):
    """{case: [(function, start mod 64, loop heads mod 64)]} of the generated
    functions named after each case (bench.gd's func <case>)."""
    result = {}
    for case in cases:
        for name, f in functions.items():
            if f["script"] and re.search(rf"_{re.escape(case)}(\b|_)", f["function"] or ""):
                result.setdefault(case, []).append((name, f["start"] % 64, [h % 64 for h, _ in f["loops"]]))
    return result


# ---------------------------------------------------------------- runs

LAST_OUTPUT = ""  # The latest run's output, saved by run_pairs() when its results are wrong.


def run_app(app, calls):
    """One run of an exported app: {case: (result, settled, first)}. Raises Invalid on a failed run."""
    try:
        result = subprocess.run([str(app_binary(Path(app))), "--headless", "++", f"--calls={calls}"], stdin=subprocess.DEVNULL, capture_output=True, text=True,
                                timeout=RUN_TIMEOUT, cwd=EXPORTS)
    except subprocess.TimeoutExpired:
        raise Invalid(f"{app} timed out after {RUN_TIMEOUT} s")
    if "no compiled script" in result.stdout + result.stderr:
        raise Invalid(f"{app}: a script ran uncompiled:\n{result.stderr[-2000:]}")
    global LAST_OUTPUT
    LAST_OUTPUT = f"{app}\nexit code {result.returncode}\n--- stdout\n{result.stdout}\n--- stderr\n{result.stderr}"
    parsed = timings(result.stdout)
    if result.returncode != 0 or not parsed:
        raise Invalid(f"{app} failed (exit code {result.returncode})\n{result.stderr[-2000:]}")
    return {name: list(value) for name, value in parsed.items()}


def make_plan(layouts, pairs, seed):
    """[(round, layout, order)]: each round runs one pair per layout, the
    layouts in a seeded shuffle; a layout's pairs alternate AB and BA,
    starting each layout on a seeded side, so either order runs equally."""
    rng = random.Random(seed)
    first = {layout: rng.choice(("AB", "BA")) for layout in layouts}
    plan = []
    for round_ in range(pairs):
        order = list(layouts)
        rng.shuffle(order)
        for layout in order:
            flip = round_ % 2 == 1
            side = first[layout] if not flip else ("BA" if first[layout] == "AB" else "AB")
            plan.append((round_, layout, side))
    return plan


def load_raw(path):
    """Complete pairs from raw.jsonl; a half pair at the end is dropped."""
    samples = [json.loads(line) for line in path.read_text().splitlines() if line.strip()] if path.exists() else []
    by_pair = {}
    for sample in samples:
        by_pair.setdefault(sample["pair"], []).append(sample)
    return [s for s in samples if len(by_pair[s["pair"]]) == 2]


def check_results(samples, reference=None):
    """Every run has the same cases and results as the first (or ``reference``)."""
    reference = reference or {name: value[0] for name, value in samples[0]["timings"].items()}
    for sample in samples:
        got = sample["timings"]
        if set(got) != set(reference):
            missing = sorted(set(reference) ^ set(got))
            raise Invalid(f"pair {sample['pair']} {sample['label']}: cases differ: {missing[:10]}")
        for name, value in got.items():
            if value[0] != reference[name] or " | " in value[0]:
                raise Invalid(f"pair {sample['pair']} {sample['label']}: {name} gave {value[0]!r}, expected {reference[name]!r}")
    return reference


def others_cpu():
    """System-wide %CPU (of one core) over QUIET_SAMPLE seconds; called between pairs, so it is other programs' load."""
    # ps's %CPU is a decaying average; top's second sample is the interval's own.
    text = output(["top", "-l", "2", "-s", str(QUIET_SAMPLE), "-n", "0", "-stats", "pid"])
    usage = re.findall(r"CPU usage: ([\d.]+)% user, ([\d.]+)% sys", text)
    cores = os.cpu_count() or 1
    return (float(usage[-1][0]) + float(usage[-1][1])) * cores if usage else float("inf")


def wait_until_quiet():
    """Wait for the entry conditions; return the load seen, or raise Invalid after QUIET_WAIT s."""
    waited = 0
    while True:
        load = os.getloadavg()[0]
        busy = others_cpu()
        if busy <= QUIET_OTHERS:
            return {"load": round(load, 2), "others_cpu": round(busy, 1), "waited": waited}
        if waited >= QUIET_WAIT:
            raise Busy(f"the machine stayed busy for {QUIET_WAIT} s (load {load:.1f}, other processes {busy:.0f} % CPU): inconclusive")
        if waited == 0:
            print(f"waiting for a quiet machine (load {load:.1f}, other processes {busy:.0f} % CPU)", flush=True)
        time.sleep(15)
        waited += 15 + QUIET_SAMPLE


def run_pairs(run_dir, apps, plan, calls):
    """Run the plan's remaining pairs, appending each run to raw.jsonl as it ends."""
    raw = run_dir / "raw.jsonl"
    kept = load_raw(raw)
    raw.write_text("".join(json.dumps(s) + "\n" for s in kept))  # Drops a half pair.
    done = {s["pair"] for s in kept}
    reference = check_results(kept) if kept else None
    # One untimed launch of each app first (declared, never a measured run):
    # macOS scans a new executable at its first launch, and its files are
    # not yet in the disk cache.
    for app in sorted(set(apps.values())):
        run_app(app, calls)
    for pair, (round_, layout, order) in enumerate(plan):
        if pair in done:
            continue
        quiet = wait_until_quiet()
        for position, side in enumerate(order):
            label = f"{side}-{layout}"
            sample = {"pair": pair, "round": round_, "layout": layout, "order": order, "position": position, "side": side,
                      "label": label, "time": now(), "quiet": quiet, "load_after": round(os.getloadavg()[0], 2), "timings": run_app(apps[label], calls)}
            try:
                reference = check_results([sample], reference) if reference else check_results([sample])
            except Invalid:
                (run_dir / f"failed-{label}.txt").write_text(LAST_OUTPUT)
                raise
            with open(raw, "a") as out:
                out.write(json.dumps(sample) + "\n")
        print(f"pair {pair + 1}/{len(plan)} done (round {round_}, layout {layout}, {order})", flush=True)
    return load_raw(raw)


# ---------------------------------------------------------------- statistics

def pair_ratios(samples, case, metric):
    """[(round, layout, order, log(B/A))] for ``case``; metric 1 settled, 2 first call."""
    by_pair = {}
    for sample in samples:
        by_pair.setdefault(sample["pair"], {})[sample["side"]] = sample
    rows = []
    for pair, sides in sorted(by_pair.items()):
        a, b = sides["A"]["timings"][case][metric], sides["B"]["timings"][case][metric]
        if a <= 0 or b <= 0:
            continue
        rows.append((sides["A"]["round"], sides["A"]["layout"], sides["A"]["order"], math.log(b / a)))
    return rows


def percent(log_ratio):
    return 100 * (math.exp(log_ratio) - 1)


def summarise(samples, case, metric, seed=1):
    """Per case: medians of each side, paired change with a 95 % interval from
    resampled rounds, order bias, dispersion, and a verdict."""
    rows = pair_ratios(samples, case, metric)
    times = {side: [s["timings"][case][metric] for s in samples if s["side"] == side] for side in "AB"}
    result = {"case": case, "pairs": len(rows), "median_a": statistics.median(times["A"]), "median_b": statistics.median(times["B"])}
    result["below_resolution"] = min(result["median_a"], result["median_b"]) < RESOLUTION_US
    if not rows:
        result.update(change=0.0, low=0.0, high=0.0, bias=0.0, dispersion=0.0, verdict="no data")
        return result
    logs = [r[3] for r in rows]
    result["change"] = percent(statistics.median(logs))
    rounds = {}
    for row in rows:
        rounds.setdefault(row[0], []).append(row[3])
    keys = sorted(rounds)
    rng = random.Random(seed)
    estimates = []
    for _ in range(BOOTSTRAP):
        drawn = [v for _ in keys for v in rounds[rng.choice(keys)]]
        estimates.append(statistics.median(drawn))
    estimates.sort()
    result["low"] = percent(estimates[int(0.025 * BOOTSTRAP)])
    result["high"] = percent(estimates[int(0.975 * BOOTSTRAP) - 1])
    ab = [r[3] for r in rows if r[2] == "AB"]
    ba = [r[3] for r in rows if r[2] == "BA"]
    # A run second being slower shows as +d in AB pairs and -d in BA pairs.
    result["bias"] = percent((statistics.median(ab) - statistics.median(ba)) / 2) if ab and ba else 0.0
    centre = statistics.median(logs)
    result["dispersion"] = 100 * statistics.median(abs(v - centre) for v in logs)
    result["verdict"] = verdict(result)
    return result


def verdict(r):
    if r["below_resolution"]:
        return "below resolution"
    # The A/A calibration of 2026-12-19 (31 pairs) read 11 of 93 cases as
    # changed by under 1.1 %: a shift under MIN_EFFECT needs an independent
    # confirmation run before it decides anything.
    if r["low"] > 0:
        return "slower" if r["change"] >= MIN_EFFECT else "slower, under 3 % (confirm)"
    if r["high"] < 0:
        return "faster" if r["change"] <= -MIN_EFFECT else "faster, under 3 % (confirm)"
    if r["low"] >= -MIN_EFFECT and r["high"] <= MIN_EFFECT:
        return "no change ≥ 3 %"
    return "inconclusive"


def gate(summaries):
    """The calibration gate: [failures], empty when it passes."""
    failures = []
    for case in PRIORITY:
        r = summaries.get(case)
        if r is None:
            failures.append(f"{case}: missing")
        elif abs(r["change"]) >= GATE_BIAS or r["low"] < -GATE_INTERVAL or r["high"] > GATE_INTERVAL:
            failures.append(f"{case}: {r['change']:+.2f} % [{r['low']:+.2f}, {r['high']:+.2f}]")
    return failures


def geometric_mean(summaries):
    logs = [math.log(1 + r["change"] / 100) for r in summaries.values() if not r["below_resolution"] and r["pairs"]]
    return percent(statistics.mean(logs)) if logs else 0.0


# ---------------------------------------------------------------- report

def table(summaries, title):
    lines = [f"### {title}", "", "| Case | A (µs) | B (µs) | Change | 95 % interval | Order bias | Dispersion | Verdict |",
             "| --- | ---: | ---: | ---: | --- | ---: | ---: | --- |"]
    ordered = sorted(summaries.values(), key=lambda r: (r["case"] not in PRIORITY, -r["change"]))
    for r in ordered:
        lines.append(f"| {r['case']} | {r['median_a']:,.0f} | {r['median_b']:,.0f} | {r['change']:+.2f} % | [{r['low']:+.2f}, {r['high']:+.2f}] |"
                     f" {r['bias']:+.2f} % | {r['dispersion']:.2f} % | {r['verdict']} |")
    measurable = [r for r in summaries.values() if not r["below_resolution"]]
    lines += ["", f"Geometric mean change over {len(measurable)} cases ≥ {RESOLUTION_US} µs: {geometric_mean(summaries):+.2f} %.",
              f"Below resolution: {', '.join(sorted(r['case'] for r in summaries.values() if r['below_resolution'])) or 'none'}."]
    return "\n".join(lines)


def analyse(run_dir, samples, manifest):
    """Summaries per layout and metric, written to report.md; returns (report, gate failures)."""
    cases = sorted(samples[0]["timings"])
    layouts = sorted({s["layout"] for s in samples})
    parts = [f"# {manifest['kind']} {run_dir.name}", "", f"Made {now()}. {len(samples) // 2} pairs; layouts {layouts}; {manifest.get('calls', 6)} calls of each case per launch.", ""]
    parts += [f"- {k}: {v}" for k, v in manifest["describe"].items()] + [""]
    failures = []
    all_summaries = {}
    for metric, metric_name in ((1, "settled"), (2, "first call")):
        for layout in layouts + (["all"] if len(layouts) > 1 else []):
            chosen = samples if layout == "all" else [s for s in samples if s["layout"] == layout]
            summaries = {case: summarise(chosen, case, metric) for case in cases}
            all_summaries[f"{metric_name}/{layout}"] = summaries
            parts += [table(summaries, f"{metric_name}, layout {layout}"), ""]
    if len(layouts) > 1:
        parts += ["### Across layouts (settled)", "", "| Case | Median of layouts | Worst layout |", "| --- | ---: | ---: |"]
        for case in cases:
            per = [all_summaries[f"settled/{layout}"][case]["change"] for layout in layouts]
            parts.append(f"| {case} | {statistics.median(per):+.2f} % | {max(per):+.2f} % |")
        parts.append("")
    if manifest["kind"] == "calibration":
        failures = gate(all_summaries[f"settled/{layouts[0]}"])
        parts += ["## Calibration gate", "", f"Priority cases {', '.join(PRIORITY)}: |median| < {GATE_BIAS} % and the 95 % interval inside ±{GATE_INTERVAL} %.",
                  "", "PASS" if not failures else "FAIL: " + "; ".join(failures), ""]
    parts += manifest.get("code_report", [])
    report = "\n".join(parts) + "\n"
    (run_dir / "report.md").write_text(report)
    (run_dir / "summaries.json").write_text(json.dumps(all_summaries, indent=1))
    return report, failures


# ---------------------------------------------------------------- driving

def start(kind, baseline, candidate, seeds, pairs, plan_seed):
    run_name = datetime.datetime.now().strftime("%Y%m%d-%H%M%S") + f"-{kind}"
    run_dir = ROOT / run_name
    run_dir.mkdir(parents=True)
    manifest = {"kind": kind, "baseline": str(Path(baseline).resolve()), "candidate": str(Path(candidate).resolve()) if candidate else None,
                "seeds": seeds, "pairs": pairs, "calls": BENCH_CALLS, "plan_seed": plan_seed, "run_name": run_name, "made": now(),
                "revision": output(["git", "rev-parse", "HEAD"], cwd=REPO), "dirty": bool(output(["git", "status", "--porcelain"], cwd=REPO)),
                "machine": machine(), "template": template_digest(),
                "toolchains": {side: json.loads((Path(path) / "revision.json").read_text()) if (Path(path) / "revision.json").exists() else {"fingerprint": fingerprint(path)}
                               for side, path in (("A", baseline), ("B", candidate)) if path},
                "describe": {}}
    # The run's own copy of tests/bench: a resume must not export a later version of it.
    shutil.copytree(PROJECT, run_dir / "project", ignore=PROJECT_IGNORE)
    manifest["project_sha256"] = sha256_tree(run_dir / "project")
    (run_dir / "manifest.json").write_text(json.dumps(manifest, indent=1))
    return run_dir


def execute(run_dir):
    manifest = json.loads((run_dir / "manifest.json").read_text())
    kind, run_name = manifest["kind"], manifest["run_name"]
    baseline, candidate = Path(manifest["baseline"]), manifest["candidate"] and Path(manifest["candidate"])
    for side, path in (("A", baseline), ("B", candidate)):
        if path and fingerprint(path) != manifest["toolchains"][side]["fingerprint"]:
            raise Invalid(f"toolchain {side} at {path} changed since the run started")
    if not (run_dir / "project").is_dir() or sha256_tree(run_dir / "project") != manifest.get("project_sha256"):
        raise Invalid(f"the run's copy of tests/bench ({run_dir / 'project'}) is missing or changed since the run started")
    work = ROOT / "work" / run_name
    builds, apps = {}, {}
    try:
        if kind == "calibration":
            layouts = [0]
            first = export(baseline, baseline, work / "A", "A-0", run_dir, run_name)
            # The same sources again, in a fresh project copy: the code must not change.
            second = export(baseline, baseline, work / "A2", "A2-0", run_dir, run_name)
            builds = {"A-0": first, "A2-0": second}
            same_text = first["text_sha256"] == second["text_sha256"] and first["text_address"] == second["text_address"]
            diff = compare_code(load_functions(run_dir, "A-0", first), load_functions(run_dir, "A2-0", second), run_dir / "diff" / "A-vs-A2")
            manifest["describe"] = {"A and B": f"the same app ({first['app']})",
                                    "identical rebuild": f"{'same' if same_text else 'DIFFERENT'} __text ({first['text_size']} bytes); "
                                                         f"{diff['same']} functions same, {len(diff['changed'])} changed, {diff['moved']} moved"}
            if not same_text or diff["changed"] or diff["missing"] or diff["added"]:
                raise Invalid(f"two builds of the same sources differ: {manifest['describe']['identical rebuild']}")
            apps = {"A-0": first["app"], "B-0": first["app"]}
            # The second export is not timed: its code is the same.
            shutil.rmtree(second["app"], ignore_errors=True)
        else:
            # Sensitivity: A is always the production layout, B the same
            # sources at each seed's layout, so a change is placement alone.
            sensitivity = manifest.get("sensitivity", False)
            layouts = manifest["seeds"] if sensitivity else [0] + manifest["seeds"]
            code_report = ["## Code and placement", ""] + (["A is the production layout throughout; B is the same sources at each seed's layout.", ""] if sensitivity else [])
            if sensitivity:
                builds["A-0"] = export(baseline, baseline, work / "A-0", "A-0", run_dir, run_name)
            for layout in layouts:
                for side, path in (("A", baseline), ("B", candidate)):
                    if sensitivity and side == "A":
                        builds[f"A-{layout}"] = builds["A-0"]
                        apps[f"A-{layout}"] = builds["A-0"]["app"]
                        continue
                    # Beside the project copy, never in it: Godot would import it.
                    toolchain = layout_toolchain(path, layout, work / f"toolchains-{side}")
                    builds[f"{side}-{layout}"] = export(toolchain, path, work / f"{side}-{layout}", f"{side}-{layout}", run_dir, run_name)  # Own copy: objects are cached by source alone.
                    apps[f"{side}-{layout}"] = builds[f"{side}-{layout}"]["app"]
                a, b = (load_functions(run_dir, f"{s}-{0 if sensitivity and s == 'A' else layout}", builds[f"{s}-{layout}"]) for s in "AB")
                diff = compare_code(a, b, run_dir / "diff" / f"layout-{layout}")
                where = {s: placement(f, PRIORITY) for s, f in (("A", a), ("B", b))}
                code_report.append(f"- layout {layout} (padding {padding(layout)} bytes): {diff['same']} functions same code, "
                                   f"{len(diff['changed'])} changed, {len(diff['missing'])} only in A, {len(diff['added'])} only in B, "
                                   f"{diff['moved']} at another offset mod 64. Priority functions' offsets mod 64, A → B: "
                                   + "; ".join(f"{c} {[m for _, m, _ in where['A'].get(c, [])]} → {[m for _, m, _ in where['B'].get(c, [])]}" for c in PRIORITY))
            if len(layouts) > 1:
                moved = [builds[f"{'B' if sensitivity else 'A'}-{layout}"]["text_sha256"] for layout in layouts]
                code_report.append(f"- distinct {'B' if sensitivity else 'A'} layouts by __text: {len(set(moved))} of {len(layouts)} (a layout with no linked movement is a duplicate)")
            manifest["code_report"] = code_report + [""]
        (run_dir / "manifest.json").write_text(json.dumps(manifest, indent=1))
        if manifest.get("code_only"):
            report = "\n".join([f"# code comparison {run_dir.name}", ""] + manifest["code_report"])
            (run_dir / "report.md").write_text(report)
            print(report)
            return 0
        plan = make_plan(layouts, manifest["pairs"], manifest["plan_seed"])
        samples = run_pairs(run_dir, apps, plan, manifest.get("calls", 6))  # Runs before "calls" was recorded used 6.
        if len(samples) // 2 < len(plan):
            raise Invalid(f"only {len(samples) // 2} of {len(plan)} pairs complete")
        report, failures = analyse(run_dir, samples, manifest)
        print(report)
        if failures:
            print(f"CALIBRATION FAILED: {'; '.join(failures)}")
            return 1
        return 0
    except Busy as problem:
        print(f"PAUSED {problem}; continue with --resume {run_dir}")
        return 3
    except Invalid as problem:
        (run_dir / "invalid.txt").write_text(f"{now()} {problem}\n")
        print(f"INVALID {problem}")
        return 2
    finally:
        complete = (run_dir / "report.md").exists() or (run_dir / "invalid.txt").exists()
        if complete:
            # Hundreds of MB each; the code tables and symbols stay in run_dir.
            shutil.rmtree(EXPORTS / "layout-bench" / run_name, ignore_errors=True)
            shutil.rmtree(work, ignore_errors=True)


def load_functions(run_dir, label, record):
    """The code table of a build (from its library and dSYM)."""
    return code_table(Path(record["library"]), Path(record["dwarf"]), run_dir / "builds" / label)


# ---------------------------------------------------------------- self-test

def synthetic(pairs, layouts=(0,), slow=0.0, drift=0.0, noise=0.004, second=0.0, seed=7, below=False):
    """Samples as run_pairs() writes them, with B ``slow`` slower, a linear
    ``drift`` over the session, a ``second`` penalty for running second."""
    rng = random.Random(seed)
    samples, step = [], 0
    for pair, (round_, layout, order) in enumerate(make_plan(list(layouts), pairs, 3)):
        for position, side in enumerate(order):
            factor = (1 + slow if side == "B" else 1) * (1 + drift * step) * (1 + second * position) * math.exp(rng.gauss(0, noise))
            base = 50 if below else 10000
            samples.append({"pair": pair, "round": round_, "layout": layout, "order": order, "position": position, "side": side,
                            "label": f"{side}-{layout}", "timings": {c: ["42", base * factor * (1 + i / 10), base * 2 * factor] for i, c in enumerate(PRIORITY)}})
            step += 1
    return samples


def self_test():
    # The run's project copy: no .godot, and an edit changes its digest.
    import tempfile
    with tempfile.TemporaryDirectory() as temp:
        source, copy = Path(temp) / "source", Path(temp) / "copy"
        (source / ".godot").mkdir(parents=True)
        (source / ".godot" / "cache").write_text("x")
        (source / "bench.gd").write_text("a")
        shutil.copytree(source, copy, ignore=PROJECT_IGNORE)
        assert not (copy / ".godot").exists()
        before = sha256_tree(copy)
        (copy / "bench.gd").write_text("b")
        assert sha256_tree(copy) != before
    # Identical samples: no change, the gate passes.
    same = synthetic(9, noise=0.0)
    summaries = {c: summarise(same, c, 1) for c in PRIORITY}
    assert all(r["change"] == 0 and r["low"] == 0 and r["high"] == 0 for r in summaries.values()), summaries
    assert gate(summaries) == []
    # Noise of 0.4 % per run: the gate passes; a 5 % slowdown is detected.
    assert gate({c: summarise(synthetic(9), c, 1) for c in PRIORITY}) == []
    slow = {c: summarise(synthetic(9, slow=0.05), c, 1) for c in PRIORITY}
    assert all(r["verdict"] == "slower" and 4 < r["change"] < 6 for r in slow.values()), slow
    assert gate(slow), "a 5 % positive control must fail an A/A gate"
    small = {c: summarise(synthetic(9, slow=0.01), c, 1) for c in PRIORITY}
    assert all(r["verdict"] == "slower, under 3 % (confirm)" for r in small.values()), small
    # Drift over the session falls on both sides alike with alternating order.
    drift = summarise(synthetic(9, drift=0.002, noise=0.0), PRIORITY[0], 1)
    assert abs(drift["change"]) < 0.5, drift
    # A penalty for running second shows as order bias, not as a change.
    second = summarise(synthetic(10, second=0.02, noise=0.0), PRIORITY[0], 1)
    assert abs(second["change"]) < 0.01 and 1.9 < second["bias"] < 2.1, second
    # Below resolution: flagged and left out of the geometric mean.
    tiny = {c: summarise(synthetic(9, below=True, slow=0.5), c, 1) for c in PRIORITY}
    assert all(r["below_resolution"] and r["verdict"] == "below resolution" for r in tiny.values()) and geometric_mean(tiny) == 0.0
    # Mismatched results and missing cases are invalid.
    bad = synthetic(2)
    bad[3]["timings"][PRIORITY[0]][0] = "43"
    for broken in (bad, [dict(s, timings={k: v for k, v in s["timings"].items() if k != PRIORITY[1]}) if i == 2 else s for i, s in enumerate(synthetic(2))]):
        try:
            check_results(broken)
            raise AssertionError("invalid results accepted")
        except Invalid:
            pass
    # Plans are deterministic and balanced; a half pair is dropped on resume.
    plan = make_plan([0, 11, 23], 10, 5)
    assert plan == make_plan([0, 11, 23], 10, 5) and plan != make_plan([0, 11, 23], 10, 6)
    for layout in (0, 11, 23):
        orders = [o for _, l, o in plan if l == layout]
        assert orders.count("AB") == orders.count("BA") == 5, orders
    import tempfile
    with tempfile.TemporaryDirectory() as folder:
        raw = Path(folder) / "raw.jsonl"
        raw.write_text("".join(json.dumps(s) + "\n" for s in synthetic(2)[:3]))
        assert [s["pair"] for s in load_raw(raw)] == [0, 0]
    # Padding comes from the seed alone, in instructions, and 0 is production.
    assert padding(0) == 0 and all(padding(s) % 4 == 0 and 4 <= padding(s) <= 252 for s in range(1, 200))
    assert padding(11) == padding(11) and len({padding(s) for s in (11, 23, 37, 53)}) > 1
    # Code comparison: relocation alone is the same code; an opcode or a callee is not.
    def function(start, lines):
        return {"start": start, "size": 4 * len(lines), "insns": [(start + 4 * i, m, o) for i, (m, o) in enumerate(lines)]}
    def owners(*named):
        table = {name: f for name, f in named}
        return owner_lookup(table)
    callee_a, callee_b, other = function(0x1000, [("ret", "")]), function(0x2000, [("ret", "")]), function(0x3000, [("ret", "")])
    body = [("adrp", "x0, 0x5000"), ("ldr", "x1, [x0, #0x10]"), ("cbz", "x1, 0x{end:x}"), ("bl", "0x{callee:x}"), ("b", "0x{loop:x}"), ("ret", "")]
    def make(start, callee, opcode="ldr"):
        lines = [(m if m != "ldr" else opcode, o.format(end=start + 20, callee=callee, loop=start + 4)) for m, o in body]
        return function(start, lines)
    a = make(0x4000, 0x1000)
    b = make(0x4400, 0x2000 + 0x10000)  # Moved, callee moved too.
    callee_moved = dict(callee_a, start=0x12000, insns=[(0x12000, "ret", "")])
    base = normalise(a, owners(("callee", callee_a), ("f", a)))
    assert base == normalise(b, owners(("callee", callee_moved), ("f", b))), "relocation alone must compare equal"
    assert any(line.startswith("b L1") for line in base) and "adrp x0, @page" in base, base
    assert base != normalise(make(0x4000, 0x1000, "ldur"), owners(("callee", callee_a), ("f", make(0x4000, 0x1000, "ldur")))), "an opcode change must differ"
    c = make(0x4000, 0x3000)
    assert base != normalise(c, owners(("callee", callee_a), ("other", other), ("f", c))), "a new callee must differ"
    try:
        normalise(make(0x4000, 0x9999000), owners(("f", a)))
        raise AssertionError("an unresolved branch target was accepted")
    except Invalid:
        pass
    # Data moved: only the low bits after an adrp change, which is relocation too;
    # the same offset from a register that no longer holds the page is real.
    def paged(offset, reload=False):
        lines = [("adrp", "x0, 0x5000"), ("add", f"x2, x0, #{offset:#x}"), ("ldr", f"x1, [x0, #{offset:#x}]")]
        if reload:
            lines += [("mov", "x0, x3"), ("ldr", f"x1, [x0, #{offset:#x}]")]
        return normalise(function(0x4000, lines + [("ret", "")]), owners())
    assert paged(0x10) == paged(0x5c0), "page offsets of moved data must compare equal"
    assert paged(0x10, True) != paged(0x18, True), "an offset from a register no longer holding a page must differ"
    # A jump table's base inside the function moves with it, and so does the
    # line number of an error message; another constant is a change.
    def table(start, line, other=1):
        f = function(start, [("adr", f"x9, {start + 8:#x}"), ("mov", f"w3, #{other:#x}"), ("mov", f"w2, #{line:#x}"), ("bl", "0x1000"), ("ret", "")])
        return normalise(f, owners((PRINT_ERROR, callee_a), ("f", f)))
    assert table(0x4000, 10) == table(0x5000, 11) and table(0x4000, 10) != table(0x4000, 10, 2)
    # A case is changed by its own code or a function it reaches, not by
    # others, moved data or renumbered constants.
    def build(helper, stray, number=1, offset=0x10):
        script = "gdnc_script_1::"
        return {"help": function(0x1000, [("mov", f"w0, #{helper}"), ("ret", "")]), "stray": function(0x2000, [("mov", f"w0, #{stray}"), ("ret", "")]),
                f"{script}(anonymous namespace)::name_{number}()": function(0x2800, [("ret", "")]),
                f"{script}fn1_one_native(int)": function(0x3000, [("bl", "0x1000"), ("ret", "")]),
                f"{script}fn2_two(int)": function(0x4000, [("bl", "0x2800"), ("ldr", f"x0, [x20, #{offset:#x}]"), ("ret", "")])}
    with tempfile.TemporaryDirectory() as folder:
        cases = {name: [name] for name in ("one", "two", "none")}
        assert cases_with_changed_code(build(1, 1), build(2, 2), cases, Path(folder)) == ({"one", "none"}, ["stray"])
        assert cases_with_changed_code(build(1, 1), build(1, 1, 7, 0x20), cases, Path(folder)) == ({"none"}, [])
    loops = loop_heads(a["insns"], a["start"], a["start"] + a["size"])
    assert loops == [(0x4004, 0x4010)], loops
    print("PASS self-test")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--snapshot", metavar="NAME", help="package the current tree's toolchain into build/layout-bench/toolchains/NAME")
    parser.add_argument("--calibrate", action="store_true")
    parser.add_argument("--baseline", type=Path)
    parser.add_argument("--candidate", type=Path)
    parser.add_argument("--seeds", default="11,23,37,53", help="layout seeds besides the production layout (0)")
    parser.add_argument("--pairs", type=int, default=9)
    parser.add_argument("--plan-seed", type=int, default=20261219)
    parser.add_argument("--resume", type=Path, metavar="RUN_DIR")
    parser.add_argument("--code-only", action="store_true", help="comparison: export and compare code and placement, no timing")
    parser.add_argument("--sensitivity", action="store_true", help="time the production layout of --baseline against each seed's layout of it")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return 0
    if args.snapshot:
        snapshot(args.snapshot)
        return 0
    if args.resume:
        return execute(args.resume.resolve())
    if args.sensitivity:
        args.candidate = args.candidate or args.baseline
        if args.calibrate or args.candidate != args.baseline:
            parser.error("--sensitivity takes --baseline only")
    if not args.baseline or (not args.calibrate and not args.candidate):
        parser.error("give --calibrate --baseline, or --baseline and --candidate, or --resume")
    if args.code_only and args.calibrate:
        parser.error("--code-only is for comparisons")
    if args.pairs < 3:
        parser.error("at least three pairs")
    seeds = [int(s) for s in args.seeds.split(",") if s.strip()] if not args.calibrate else []
    if 0 in seeds:
        parser.error("seed 0 is the production layout, always included")
    run_dir = start("calibration" if args.calibrate else "comparison", args.baseline, None if args.calibrate else args.candidate, seeds, args.pairs, args.plan_seed)
    if args.code_only or args.sensitivity:
        manifest = json.loads((run_dir / "manifest.json").read_text())
        (run_dir / "manifest.json").write_text(json.dumps(dict(manifest, code_only=args.code_only, sensitivity=args.sensitivity), indent=1))
    print(f"run {run_dir}", flush=True)
    return execute(run_dir)


if __name__ == "__main__":
    sys.exit(main())
