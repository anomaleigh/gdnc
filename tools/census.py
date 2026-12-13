#!/usr/bin/env python3
"""Census of the generic paths in GDNC's generated code, by kind.

Compiled code is fast where it works on native values and calls compiled
code directly. Where it falls back to a generic path (a lookup or call by
name, a Variant operation, an engine call through Variants), it does what
the interpreter does, but from a GDExtension, so each such operation crosses
into the engine and often back: it can be slower than interpreted. This
tool compiles projects with `gdnc emit-all` and counts, per project, the
operations of the generated C++ that take each generic path, so the paths
to make native can be ranked by how much real code uses them.

Every op of the generated code starts with a `// <op>` comment; an op's
block (up to the next) is counted under the first kind it matches, so the
by-name fallback of a guarded direct path is not counted twice.

Projects that do not compile are listed with their first error. Godot's
demo projects (a clone of godot-demo-projects) are summed into one column.

Usage:
    python3 tools/census.py PROJECT_DIR... [--import] [--out build/census]
    python3 tools/census.py --self-test
"""

import argparse
import re
import subprocess
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from spike1_check import CLI, GDNC, GODOT  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
# (kind, pattern, generic): the first kind whose pattern an op's block holds.
KINDS = [
    # A member of a script-typed value read or written in its storage, after
    # one instance lookup (selfN) shared by the line's accesses.
    ("property, direct", r"(object_self|self\d+) = gdnc::compiled_self", False),
    ("call, direct on a script-typed value", r"callee = gdnc::compiled_self", False),
    # A native entry call may keep a guarded MethodFn call for a bad argument.
    ("compiled call, native entry", r"fn\d+_\w+_native\(", False),
    # An engine property through its getter or setter, and an engine method
    # by pointer call; either may keep a guarded call by name or by Variants.
    ("engine property, direct", r"gdnc::(get|set)_(native|indexed)_property\(", False),
    ("engine call, pointer", r"gdnc::ptrcall_method_bind\(", False),
    ("property by name", r"(\.|gdnc::)(get|set)_named(_not_member)?\(", True),
    ("call by name", r"\.callp\(", True),
    ("compiled call, Variant arguments", r"fn\d+_\w+\((nullptr|self|p_self|callee), args", True),
    ("object creation", r"gdnc::script_new\(", True),
    ("for loop, generic iteration", r"\.iter_init\(", True),
    # An int index on a typed Array, Dictionary or packed array: in place.
    ("index of a typed value", r"gdnc::((get|set)_indexed|array_element|array_get)\(|gdnc::packed_(get|set)<", False),
    # Native for Arrays and Dictionaries held in the Variant; the engine's
    # for anything else.
    ("index or key, generic", r"gdnc::(get|set)_keyed(_native)?\(", True),
    ("operator, generic", r"gdnc::evaluate(_at)?\(", True),
    ("constructor, generic", r"gdnc::construct_call\(", True),
    ("engine call, Variant arguments", r"gdnc::call_method_bind\(", True),
]
OP = re.compile(r"^\s*// [a-z_]+$", re.MULTILINE)


def emit(project, out):
    """`gdnc emit-all` of ``project`` into ``out``; returns the first error line, or ""."""
    result = subprocess.run([str(GDNC), "--headless", "--path", str(project), "--script", str(CLI), "--", "emit-all", str(out)],
                            capture_output=True, text=True, timeout=1800)
    if result.returncode == 0:
        return ""
    errors = [line for line in (result.stdout + result.stderr).splitlines() if "error" in line.lower() or line.startswith("res://")]
    return (errors or ["exit code %d" % result.returncode])[0].strip()


def count(emit_dir):
    """Ops by kind, and every op, in the generated C++ of ``emit_dir``."""
    kinds = Counter()
    ops = 0
    for cpp in Path(emit_dir).glob("script_*.cpp"):
        text = cpp.read_text()
        kinds["typed array argument checks"] += text.count("gdnc::typed_array_argument(")
        for block in OP.split(text)[1:]:
            ops += 1
            for kind, pattern, _ in KINDS:
                if re.search(pattern, block):
                    kinds[kind] += 1
                    break
    return kinds, ops


def self_test():
    """Each kind's pattern against the code the emitter writes today."""
    samples = [
        ("property, direct", "self4 = gdnc::compiled_self(gdnc::as_variant(l3_v)); ... valid = gdnc::get_named("),
        ("call, direct on a script-typed value", "void *callee = gdnc::compiled_self(gdnc::as_variant(l4_v));"),
        ("compiled call, native entry", "gdnc_script_1::fn1_check_eq_native(p_self, a0.get(), &ret);"),
        ("engine property, direct", "if (gdnc::get_native_property(cache, object, &direct)) {"),
        ("engine call, pointer", "if (!gdnc::ptrcall_method_bind(cache, o, args, &ret)) { ... gdnc::call_method_bind("),
        ("engine property, direct", "if (gdnc::get_indexed_property(cache, object, 1, &direct)) {"),
        ("property by name", "valid = gdnc::get_named(gdnc::as_variant(l3_v), name_7(), value);"),
        ("property by name", "valid = gdnc::get_named_not_member(gdnc::as_variant(l3_v), name_7(), value);"),
        ("index of a typed value", "if (!gdnc::get_indexed(gdnc::as_variant(l4_v), l12_i, value)) {"),
        ("index of a typed value", "if (!gdnc::array_get(gdnc::as_variant(self->m3.get()), l8_i, element)) {"),
        ("index or key, generic", "if (!gdnc::get_keyed(gdnc::as_variant(l4_v), key, value)) {"),
        ("index or key, generic", "if (!gdnc::get_keyed_native(gdnc::as_variant(l5_v), key, value)) {"),
        ("call by name", "l4_v.callp(name_57(), args, 1, ret.get(), call_error);"),
        ("operator, generic", "if (!gdnc::evaluate_at(Variant::OP_ADD, gdnc::as_variant(l5_v), b, t0_v, place)) {"),
        ("engine call, Variant arguments", "if (!gdnc::call_method_bind(cache, self->owner.object(), args, 1, ret, error)) {"),
    ]
    for kind, block in samples:
        found = next(name for name, pattern, _ in KINDS if re.search(pattern, block))
        assert found == kind, (kind, found)
    print("PASS self-test")


def main():
    if sys.argv[1:] == ["--self-test"]:
        self_test()
        return 0
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("projects", nargs="+", type=Path)
    parser.add_argument("--import", dest="do_import", action="store_true", help="import each project with Godot first")
    parser.add_argument("--out", type=Path, default=REPO / "build" / "census")
    args = parser.parse_args()
    columns = {}
    failed = {}
    for project in args.projects:
        project = project.resolve()
        # Godot's demo projects are summed into one column (a corpus, not a game).
        demo = "godot-demo-projects" in project.parts
        name = project.as_posix().split("godot-demo-projects/")[1] if demo else project.name
        if args.do_import:
            subprocess.run([GODOT, "--headless", "--path", str(project), "--import"], capture_output=True, text=True, timeout=1800)
        out = args.out / name.replace("/", "_")
        error = emit(project, out)
        if error:
            failed[name] = error
            continue
        kinds, ops = count(out)
        column = "demos" if demo else name
        previous = columns.get(column, (Counter(), 0))
        columns[column] = (previous[0] + kinds, previous[1] + ops)
        print(f"counted {name}", file=sys.stderr, flush=True)
    names = list(columns)
    width = max([len(kind) for kind, _, _ in KINDS] + [27])
    print("\t".join(["kind".ljust(width), *names, "total"]))
    for kind in [kind for kind, _, _ in KINDS] + ["typed array argument checks"]:
        values = [columns[n][0][kind] for n in names]
        print("\t".join([kind.ljust(width), *map(str, values), str(sum(values))]))
    totals = [columns[n][1] for n in names]
    print("\t".join(["every op".ljust(width), *map(str, totals), str(sum(totals))]))
    if failed:
        print(f"\nnot compiled ({len(failed)}):")
        for name, error in failed.items():
            print(f"  {name}: {error}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
