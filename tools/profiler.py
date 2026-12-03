#!/usr/bin/env python3
"""Sampling profiler for a running game with compiled scripts (macOS).

Attaches lldb to the game, stops it every 50 ms, and records the main
thread's stack. Frames in GDNC's library are named from its dSYM (an
exported release library has no symbols of its own): the symbols folder
holds one dSYM per build, and the one whose UUID matches the library is
used. Prints where the samples were: the innermost GDNC frame ("self"),
then every GDNC function on the stack ("inclusive").

`sample` and Instruments are not used: `sample` crashes stripped GDNC
release libraries, and Instruments needs a full Xcode.

Usage:
    python3 tools/profiler.py PID LIBRARY SYMBOLS_DIR [--samples 500]
        [--stacks FILE]

LIBRARY is the exported libgdnc library (in the app's Contents/Frameworks),
SYMBOLS_DIR the project's .godot/gdnc/symbols. --stacks writes every
sample's stack, innermost first, one per line, for further digging.
"""

import argparse
import bisect
import os
import platform
import re
import subprocess
import sys
import threading
from collections import Counter
from pathlib import Path

SYSTEM_PYTHON = "/usr/bin/python3"  # The Python lldb's module is built for.


def import_lldb():
    path = subprocess.run(["lldb", "-P"], capture_output=True, text=True, check=True).stdout.strip()
    sys.path.insert(0, path)
    try:
        import lldb
    except ImportError:
        if sys.executable == SYSTEM_PYTHON:
            raise
        os.execv(SYSTEM_PYTHON, [SYSTEM_PYTHON, *sys.argv])
    return lldb


def uuid_of(path):
    """The UUIDs of ``path``'s slices, as {UUID: architecture}."""
    out = subprocess.run(["dwarfdump", "--uuid", str(path)], capture_output=True, text=True).stdout
    # "UUID: <uuid> (<arch>) <path>"
    return {line.split()[1]: line.split()[2].strip("()") for line in out.splitlines() if line.startswith("UUID:")}


def matching_dsym(library, symbols_dir):
    """The dSYM of the slice of ``library`` this Mac runs. A build's folder
    holds its dSYM, or for a universal build one folder per slice."""
    slices = uuid_of(library)
    wanted = {uuid for uuid, arch in slices.items() if arch == platform.machine()} or set(slices)
    for dsym in sorted(Path(symbols_dir).glob("*/*.dSYM")) + sorted(Path(symbols_dir).glob("*/*/*.dSYM")):
        if set(uuid_of(dsym)) & wanted:
            return dsym
    sys.exit(f"No dSYM in {symbols_dir} matches {library}.")


class Symbols:
    """Names addresses of the library from its dSYM's symbol table."""

    def __init__(self, dsym):
        dwarf = next((dsym / "Contents" / "Resources" / "DWARF").iterdir())
        rows = []
        for line in subprocess.run(["nm", "-n", str(dwarf)], capture_output=True, text=True).stdout.splitlines():
            parts = line.split()
            if len(parts) >= 3:
                rows.append((int(parts[0], 16), parts[2]))
        rows.sort()
        self.addresses = [row[0] for row in rows]
        self.names = [row[1] for row in rows]
        self.demangled = {}

    def name(self, address):
        i = bisect.bisect_right(self.addresses, address) - 1
        if i < 0:
            return "?"
        raw = self.names[i]
        if raw not in self.demangled:
            plain = subprocess.run(["c++filt", raw], capture_output=True, text=True).stdout.strip()
            self.demangled[raw] = plain.replace("(anonymous namespace)", "{anonymous}").split("(")[0]
        return self.demangled[raw]


def sample(lldb, pid, count, library_name, symbols):
    debugger = lldb.SBDebugger.Create()
    debugger.SetAsync(False)
    target = debugger.CreateTarget("")
    error = lldb.SBError()
    process = target.AttachToProcessWithID(debugger.GetListener(), pid, error)
    if not error.Success():
        sys.exit(f"Cannot attach to {pid}: {error}")
    stacks = []
    lines = []  # per sample, the address in the innermost compiled script function (for --lines)
    try:
        for _ in range(count):
            frames = []
            line = None
            for frame in list(process.GetThreadAtIndex(0))[:60]:
                module = frame.GetModule().GetFileSpec().GetFilename() or "?"
                if module == library_name:
                    address = frame.GetPCAddress().GetFileAddress()
                    frames.append(symbols.name(address))
                    if line is None and frames[-1].startswith("gdnc_script_"):
                        # A return address is the instruction after the call: step back into it.
                        line = address if frame.GetFrameID() == 0 else address - 1
                else:
                    name = frame.GetFunctionName() or frame.GetSymbol().GetName() or "?"
                    frames.append(f"{module}`{name.split('(')[0]}")
            stacks.append(frames)
            lines.append(line)
            threading.Timer(0.05, process.SendAsyncInterrupt).start()
            process.Continue()
            if process.GetState() != lldb.eStateStopped:
                break
    finally:
        if process.GetState() == lldb.eStateStopped:
            process.Detach()
    return stacks, lines


def gd_lines(dsym, addresses):
    """The `.gd` file:line of each address, from the dSYM's line table (the emitted `#line`s)."""
    dwarf = next((dsym / "Contents" / "Resources" / "DWARF").iterdir())
    unique = sorted({a for a in addresses if a is not None})
    out = subprocess.run(["atos", "-o", str(dwarf), "-l", "0x0", *[hex(a) for a in unique]], capture_output=True, text=True).stdout.splitlines()
    located = {}
    for address, text in zip(unique, out):
        match = re.search(r"\(([^()]+\.gd:\d+)\)", text)
        located[address] = match.group(1) if match else "?"
    return [located.get(a, "?") if a is not None else None for a in addresses]


def report(title, counts, total, limit=30):
    print(f"== {title}")
    for name, n in counts.most_common(limit):
        print(f"{n:5d} {100 * n / total:5.1f}%  {name[:140]}")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("pid", type=int)
    parser.add_argument("library", type=Path)
    parser.add_argument("symbols_dir", type=Path)
    parser.add_argument("--samples", type=int, default=500)
    parser.add_argument("--stacks", type=Path)
    parser.add_argument("--lines", action="store_true", help="also count samples by the .gd line of the innermost script function")
    args = parser.parse_args()

    lldb = import_lldb()
    dsym = matching_dsym(args.library, args.symbols_dir)
    symbols = Symbols(dsym)
    stacks, lines = sample(lldb, args.pid, args.samples, args.library.name, symbols)
    if not stacks:
        sys.exit("No samples.")
    located = gd_lines(dsym, lines) if args.lines else [None] * len(stacks)
    if args.stacks:
        args.stacks.write_text("".join(" <- ".join(s) + (f" @ {at}" if at else "") + "\n" for s, at in zip(stacks, located)))

    own = Counter()
    every = Counter()
    for stack in stacks:
        ours = [f for f in stack if "`" not in f]  # Other modules' frames are "module`name".
        if ours:
            own[ours[0]] += 1
        every.update(set(ours))
    print(f"{len(stacks)} samples")
    report("self (innermost GDNC frame)", own, len(stacks))
    report("inclusive (GDNC frames)", every, len(stacks))
    if args.lines:
        report("by .gd line (innermost script function, whatever it calls)", Counter(l for l in located if l), len(stacks), 50)


if __name__ == "__main__":
    main()
