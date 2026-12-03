#!/usr/bin/env python3
"""Check that native debuggers stop on GDScript lines in compiled builds.

requirements.md §8.7 level 1: generated C++ carries #line directives
(`gdnc emit-all --line-map`) and the debug info goes into a separate file
(tools/zig_build.py `debug_info=True`). This check builds
tests/projects/phase3 that way and sets a breakpoint on a line of item.gd:

- Linux (arm64, in Docker, with gdb): the library has no debug sections
  but a build ID, its .build-id/*.debug file has them, and gdb stops at the
  item.gd line.
- macOS (lldb, on a debuggable export, through tools/lldb_stop.py): the
  same, with the dSYM the build wrote, if developer mode is on
  (`DevToolsSecurity -status`); otherwise macOS asks for an administrator
  password at every attach, so the check is skipped with that advice.

Usage:
    python3 tools/debug_check.py
"""

import shutil
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from spike1_check import EXPORTS, CheckFailed, app_binary, export, remove_exports, run  # noqa: E402
from spike2_check import gdnc_command  # noqa: E402
from linux_check import ARCHITECTURES, WORK, godot_binary  # noqa: E402
from phase3_check import PROJECT  # noqa: E402
import zig_build  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
EMIT_DIR = REPO / "build" / "emit" / "phase3-linemap"
SCRIPT = "item.gd"
LINE_TEXT = "made += 1"  # In Item._init().
DEBUG_TIMEOUT_SECONDS = 600


def breakpoint_line():
    """The line of item.gd the debuggers stop at."""
    for number, text in enumerate((PROJECT / SCRIPT).read_text().splitlines(), start=1):
        if text.strip() == LINE_TEXT:
            return number
    raise CheckFailed(f"'{LINE_TEXT}' not found in {SCRIPT}")


def emit_line_mapped():
    result = gdnc_command(PROJECT, "emit-all", "--line-map", str(EMIT_DIR))
    if result.returncode != 0:
        raise CheckFailed(f"gdnc emit-all --line-map failed\n{result.stdout}\n{result.stderr}")
    names = [line for cpp in EMIT_DIR.glob("script_*.cpp") for line in cpp.read_text().splitlines() if line.startswith("#line")]
    if not any(SCRIPT in line for line in names):
        raise CheckFailed(f"no #line directive names {SCRIPT}")


def elf_sections(path):
    """The section names of a 64-bit little-endian ELF file."""
    data = Path(path).read_bytes()
    shoff, = struct.unpack_from("<Q", data, 0x28)
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", data, 0x3A)
    strtab_offset, = struct.unpack_from("<Q", data, shoff + shstrndx * shentsize + 0x18)
    names = []
    for i in range(shnum):
        name_offset, = struct.unpack_from("<I", data, shoff + i * shentsize)
        start = strtab_offset + name_offset
        names.append(data[start:data.index(b"\0", start)].decode())
    return names


def check_linux():
    """gdb, in an arm64 container, stops at the item.gd line."""
    target = "linux-arm64"
    line = breakpoint_line()
    binary = godot_binary(target)
    project = WORK / "phase3-debug"
    shutil.rmtree(project, ignore_errors=True)
    shutil.copytree(PROJECT, project, ignore=shutil.ignore_patterns("build", "*.dylib", "*.dSYM"))
    library = project / "bin" / zig_build.library_name(target, "template_debug")
    zig_build.build(target, "template_debug", EMIT_DIR, library, debug_info=True)
    debug_files = list((library.parent / ".build-id").rglob("*.debug"))
    if any(name.startswith(".debug_info") for name in elf_sections(library)) or ".note.gnu.build-id" not in elf_sections(library):
        raise CheckFailed(f"linux: {library.name} still has debug info, or has no build ID")
    if len(debug_files) != 1 or ".debug_line" not in elf_sections(debug_files[0]):
        raise CheckFailed(f"linux: expected one .build-id/*.debug file with a line table, found {debug_files}")
    script = (f"apt-get update -qq >/dev/null && apt-get install -y -qq gdb >/dev/null && "
              f"gdb -batch -ex 'set debug-file-directory /w/{project.name}/bin' -ex 'set breakpoint pending on' -ex 'break {SCRIPT}:{line}' -ex run -ex 'bt 4' -ex kill "
              f"--args /w/{binary.name} --headless --path /w/{project.name} -- --gdnc")
    command = ["docker", "run", "--rm", "--platform", ARCHITECTURES[target][1], "--cap-add=SYS_PTRACE", "--security-opt", "seccomp=unconfined",
               "-v", f"{WORK}:/w", "ubuntu:26.04", "sh", "-c", script]
    result = subprocess.run(command, capture_output=True, text=True, timeout=DEBUG_TIMEOUT_SECONDS)
    # gdb prints "Breakpoint 1, gdnc_script_1::fn0 (...) at .../item.gd:17" on the stop.
    if f"{SCRIPT}:{line}" not in result.stdout or "Breakpoint 1," not in result.stdout:
        raise CheckFailed(f"linux: gdb did not stop at {SCRIPT}:{line}\n{result.stdout[-4000:]}\n{result.stderr[-2000:]}")
    print(f"PASS linux-gdb ({SCRIPT}:{line})")


def check_macos():
    """lldb stops at the item.gd line in a debuggable export, if macOS lets it attach."""
    status = run(["DevToolsSecurity", "-status"])
    if "enabled" not in status.stdout + status.stderr or "disabled" in status.stdout + status.stderr:
        print("SKIP macos-lldb: developer mode is off, so macOS asks for an administrator password at every attach "
              "(enable it with `sudo DevToolsSecurity -enable`, then run this check again)")
        return
    line = breakpoint_line()
    library = PROJECT / "bin" / zig_build.library_name("macos-arm64", "template_debug")
    zig_build.build("macos-arm64", "template_debug", EMIT_DIR, library, debug_info=True)
    app = EXPORTS / "Phase3Debuggable.app"
    export("macOS-gdnc-debuggable", app, project=PROJECT)
    # The export's copy of the library, with the dSYM the build wrote next to the original.
    exported = app / "Contents" / "Frameworks" / library.name
    dsym = library.parent / (library.name + ".dSYM")
    result = run([sys.executable, str(Path(__file__).resolve().parent / "lldb_stop.py"), str(app_binary(app)), str(exported), str(dsym),
                  SCRIPT, str(line), "--timeout", str(DEBUG_TIMEOUT_SECONDS // 2), "--", "--headless"], timeout=DEBUG_TIMEOUT_SECONDS)
    if f"stopped at {SCRIPT}:{line}" not in result.stdout:
        raise CheckFailed(f"macos: lldb did not stop at {SCRIPT}:{line}\n{result.stdout[-4000:]}\n{result.stderr[-2000:]}")
    print(f"PASS macos-lldb ({SCRIPT}:{line})")


def main():
    try:
        emit_line_mapped()
        check_linux()
        check_macos()
    except CheckFailed as failure:
        print(f"FAIL {failure}")
        return 1
    finally:
        remove_exports()
        shutil.rmtree(WORK / "phase3-debug", ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
