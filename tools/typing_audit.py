#!/usr/bin/env python3
"""Typing audit: how typed is a project's GDScript, as Godot's compiler sees it?

GDNC generates fast native code where types are known and falls back to
Variant operations where they are not (requirements.md §6). This tool
measures the split on real projects, using the IR recorded by `gdnc dump-all`.

Usage:
    python3 tools/typing_audit.py <project_dir>... --out <report.md>
    python3 tools/typing_audit.py --self-test
"""

import argparse
import re
import subprocess
import sys
from collections import Counter
from pathlib import Path

import godot_version  # tools/godot_version.py: the pinned release

REPO = Path(__file__).resolve().parent.parent
GDNC = REPO / "build" / "bin" / "gdnc"
CLI = REPO / "compiler" / "tools" / "gdnc_cli.gd"
AUDIT_DIR = REPO / "build" / "audit"

# Value addresses and their static types, e.g. "member[2]:Variant". self,
# nil and constants are left out: self is always recorded untyped, nil is
# "no value", and constants are typed by their value.
VALUE_ADDRESS = re.compile(r"\b(?:member|local|param|temp)\[\d+\]:([^\s,\]]+)")

# Calls resolved by name at runtime, whatever the types.
DYNAMIC_CALLS = {"call", "call_async"}

# Access by name or index, and the field holding the object accessed.
BY_NAME_BASE_FIELD = {"get_named": "source", "set_named": "target", "get": "source", "set": "target"}

# Ops that only give structure and never touch a value.
STRUCTURAL = {"start_block", "end_block", "else", "endif", "endwhile", "break", "continue", "end_ternary",
              "end_jump_if_shared", "start_while_condition"}


def field_type(op_line, name):
    """Return the static type of address field ``name`` in an op line, or None.

    A field runs until the next " key=" or the end of the line, so constants
    containing spaces (e.g. `Resource("uid://...", "res://a.gd")`) stay whole;
    the type is what follows the field's last colon.
    """
    match = re.search(rf"\b{name}=(.*?)(?= \w+=|$)", op_line)
    return match.group(1).rsplit(":", 1)[-1] if match else None


def analyze_ir(text):
    """Count functions, ops, typed ops and dynamic operations in one script's IR."""
    stats = Counter()
    for line in text.splitlines():
        if line.startswith("func "):
            stats["functions"] += 1
            continue
        if not line.startswith("  L"):
            continue
        op = line.split()[1]
        stats["ops"] += 1
        stats[op] += 1
        if op in STRUCTURAL:
            continue
        types = VALUE_ADDRESS.findall(line)
        if types:
            stats["value_ops"] += 1
            if "Variant" not in types:
                stats["typed_ops"] += 1
        if op in DYNAMIC_CALLS:
            # By name in bytecode either way, but only an untyped base is
            # dynamic for GDNC; a known script or class can be resolved statically.
            stats["dynamic" if field_type(line, "base") == "Variant" else "call_known_base"] += 1
        elif op in BY_NAME_BASE_FIELD:
            if field_type(line, BY_NAME_BASE_FIELD[op]) == "Variant":
                stats["dynamic"] += 1
            elif op in ("get_named", "set_named"):
                stats["by_name_typed_base"] += 1
    return stats


def self_test():
    """Check the analysis against tests/ir/spike1/main.gd.ir, counted by hand."""
    stats = analyze_ir((REPO / "tests" / "ir" / "spike1" / "main.gd.ir").read_text())
    assert stats["functions"] == 3, stats  # _ready, _process, @implicit_new
    assert stats["ops"] == 33, stats  # Including 3 start_block/end_block pairs (debugger scopes).
    assert stats["call"] == 1, stats  # counter.add(speed)
    assert stats["dynamic"] == 1, stats  # ...which is the only dynamic operation
    assert stats["by_name_typed_base"] == 2, stats  # $Label.text set and get

    # A by-name call on a known script (`A.f()` with `class_name A`) resolves by
    # name in bytecode but is statically resolvable for GDNC: not dynamic.
    known = analyze_ir(
        "func g() -> int\n"
        '  L5 call target=temp[0]:Variant base=const[0]=Resource("res://a.gd"):GDScript function=f args=[]\n'
        "  L6 call target=temp[1]:Variant base=local[3]:res://a.gd function=f args=[]\n"
    )
    assert known["dynamic"] == 0 and known["call_known_base"] == 2, known
    print("PASS self-test")


def gdnc(project, *args, timeout=None):
    """Run the gdnc binary on ``project`` and return the CompletedProcess."""
    command = [str(GDNC), "--headless", "--path", str(project)]
    if args:
        command += ["--script", str(CLI), "--", *args]
    else:
        command += ["--import"]
    return subprocess.run(command, capture_output=True, text=True, timeout=timeout)


def audit_project(project):
    """Import and dump ``project``; return per-part stats, per-file dynamic counts and failures."""
    out_dir = AUDIT_DIR / project.name
    gdnc(project)  # Import, so global classes and resources resolve.
    result = gdnc(project, "dump-all", str(out_dir))
    # Godot exits with code 0 even if the CLI script fails to load, so the
    # failures file (always written by a completed run) is the real signal.
    if result.returncode != 0 or not (out_dir / "failures.txt").exists():
        raise RuntimeError(f"dump-all failed for {project}:\n{result.stderr[-2000:]}")

    parts = {"game": Counter(), "addons": Counter()}
    per_file = Counter()
    for ir_file in sorted(out_dir.rglob("*.ir")):
        relative = ir_file.relative_to(out_dir).as_posix()[: -len(".ir")]
        stats = analyze_ir(ir_file.read_text())
        stats["scripts"] = 1
        parts["addons" if relative.startswith("addons/") else "game"].update(stats)
        per_file[relative] = stats["dynamic"]
    failures = [line for line in (out_dir / "failures.txt").read_text().splitlines() if line]
    for failure in failures:
        parts["addons" if failure.startswith("res://addons/") else "game"]["failures"] += 1
    return parts, per_file, failures


def percent(part, whole):
    return f"{100 * part / whole:.0f}%" if whole else "n/a"


def format_report(results):
    """Render the audit results as Markdown."""
    lines = ["# Typing audit", "",
             f"Generated by `tools/typing_audit.py` from IR recorded by `gdnc dump-all` (Godot {godot_version.full_version()}).", "",
             "- **Typed ops:** share of value-handling ops whose operands all have a static type, so they can compile",
             "  to native operations (§6.1). The rest go through Variant.",
             "- **Dynamic ops:** calls, property access and index access on an *untyped* value. Only these",
             "  need runtime lookup in GDNC's output.",
             "- **Calls on known types:** by-name calls (`call`, `call_async`) whose object has a static type, mostly",
             "  `ClassName.static_func()` and calls on script-typed values. Bytecode resolves these by name;",
             "  GDNC can resolve them at compile time.",
             "- **By-name on typed base:** property access by name on a typed object (for example `$Label.text` when",
             "  `$Label` is typed `Node`). This can become native once GDNC's own type inference sharpens the type.", ""]
    for project, (parts, per_file, failures) in results.items():
        lines += [f"## {project}", "",
                  "| Part | Scripts | Functions | Ops | Typed ops | Dynamic ops | Calls on known types | By-name on typed base | Compile failures |",
                  "| --- | --- | --- | --- | --- | --- | --- | --- | --- |"]
        for name, stats in parts.items():
            lines.append(f"| {name} | {stats['scripts']} | {stats['functions']} | {stats['ops']} | "
                         f"{percent(stats['typed_ops'], stats['value_ops'])} | {stats['dynamic']} | "
                         f"{stats['call_known_base']} | {stats['by_name_typed_base']} | {stats['failures']} |")
        lines += ["", "Files with the most dynamic ops:", ""]
        lines += [f"- `{path}`: {count}" for path, count in per_file.most_common(10) if count]
        if failures:
            lines += ["", f"Compile failures ({len(failures)}):", ""]
            lines += [f"- `{failure}`" for failure in failures[:20]]
            if len(failures) > 20:
                lines.append(f"- ... and {len(failures) - 20} more (see `build/audit/{project}/failures.txt`)")
        lines.append("")
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("projects", nargs="*", type=Path, help="project directories to audit")
    parser.add_argument("--out", type=Path, help="Markdown report to write")
    parser.add_argument("--self-test", action="store_true", help="check the analysis on a known IR file")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return 0
    if not args.projects or not args.out:
        parser.error("give at least one project and --out")
    results = {project.name: audit_project(project) for project in args.projects}
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(format_report(results))
    print(f"wrote {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
