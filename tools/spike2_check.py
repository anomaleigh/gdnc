#!/usr/bin/env python3
"""End-to-end check for GDNC Spike 2.

Builds the ``gdnc`` compiler binary (headless Godot plus the gdnc module) and
checks that:

- the binary runs and reports its version;
- with the recorder idle, the patched engine runs the Spike 1 project exactly
  like stock Godot;
- `dump` records Godot's code generation for a script as text IR that matches
  the approved golden files in tests/ir/, deterministically;
- scripts with errors are reported and leave no recorder state behind;
- whole projects compile without touching freed memory (memory_check).

Usage:
    python3 tools/spike2_check.py [--skip-build]
"""

import argparse
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import godot_version  # noqa: E402
import memory_check  # noqa: E402
from spike1_check import CLI, GDNC, CheckFailed, expect_output, run, import_project  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
# The Spike 1 project; main() points this at a copy without bin/, whose
# runtime library only tools/spike1_check.py builds: the compiler must not
# depend on it, and a fresh checkout (the release workflow) has none.
SPIKE1 = REPO / "tests" / "projects" / "spike1"
IR_GOLDEN = REPO / "tests" / "ir"
ERRORS = IR_GOLDEN / "errors"
FEATURES = IR_GOLDEN / "features"
AUTOLOAD = IR_GOLDEN / "autoload"
CACHE = IR_GOLDEN / "cache"
ANALYSES = IR_GOLDEN / "analyses"

# Ops that tests/ir/features/features.gd must exercise, so the recorder is
# proven on the wider language, not only on the Spike 1 scripts.
FEATURE_OPS = {
    "lambda", "call_async", "start_for", "for", "start_while_condition", "while", "break", "continue",
    "type_test", "cast", "start_ternary", "and_left_operand", "or_left_operand", "super_call",
    "construct_typed_array", "construct_typed_dictionary", "await",
}


def gdnc_command(project, *args):
    """Run a gdnc CLI command against ``project`` and return the CompletedProcess."""
    return run([str(GDNC), "--headless", "--path", str(project), "--script", str(CLI), "--", *args])


def check_version():
    """The binary starts, loads the gdnc module and reports its version."""
    result = gdnc_command(SPIKE1, "version")
    if result.returncode != 0 or f"gdnc (Godot {godot_version.full_version()})" not in result.stdout:
        raise CheckFailed(f"version: unexpected result (exit code {result.returncode})\n{result.stdout}\n{result.stderr}")
    print("PASS version")


def godot_warnings():
    """Godot's GDScript warning names (GDScriptWarning::Code), less the
    DISABLE_DEPRECATED ones, which are never raised."""
    header = (REPO / "thirdparty" / "godot" / "modules" / "gdscript" / "gdscript_warning.h").read_text()
    codes = header[header.index("enum Code {"):header.index("WARNING_MAX,")]
    codes = re.sub(r"#ifndef DISABLE_DEPRECATED.*?#endif", "", codes, flags=re.S)
    return [code.lower() for code in re.findall(r"^\s+([A-Z_]+),", codes, re.M)]


def check_strict_project():
    """The CLI script compiles under a project that treats warnings as errors:
    the errors project's real settings, and every warning at once (which no
    one script can satisfy, as untyped_declaration and inferred_declaration
    contradict each other), so the CLI must ignore each of Godot's warnings.

    Godot exits with code 0 even when the --script fails to load, so check the
    output, not only the exit code.
    """
    warnings = godot_warnings()
    ignored = re.search(r"^@warning_ignore_start\((.*?)\)", CLI.read_text(), re.M | re.S)
    if not ignored or sorted(re.findall(r'"(\w+)"', ignored[1])) != sorted(warnings):
        raise CheckFailed(f"strict-project: gdnc_cli.gd's @warning_ignore_start is not Godot's warnings: {warnings}")
    with tempfile.TemporaryDirectory() as every:
        (Path(every) / "project.godot").write_text("config_version=5\n\n[debug]\n\n"
                                                    + "".join(f"gdscript/warnings/{name}=2\n" for name in warnings))
        for project in (ERRORS, Path(every)):
            result = gdnc_command(project, "version")
            if "gdnc (Godot " not in result.stdout or "SCRIPT ERROR" in result.stderr:
                raise CheckFailed(f"strict-project: CLI failed under strict warnings ({project})\n{result.stderr}")
        # Ignoring every warning must not hide untyped code: without the
        # list, the CLI loads with every typing warning an error.
        typed = Path(every) / "typed"
        (typed / "cli").mkdir(parents=True)
        (typed / "cli" / CLI.name).write_text(CLI.read_text().replace(ignored[0], ""))
        (typed / "project.godot").write_text("config_version=5\n\n[debug]\n\n" + "".join(
            f"gdscript/warnings/{name}=2\n" for name in warnings if name.startswith(("untyped_", "unsafe_", "inference_on_"))))
        result = run([str(GDNC), "--headless", "--path", str(typed), "--script", str(typed / "cli" / CLI.name), "--", "version"])
        if "gdnc (Godot " not in result.stdout or "SCRIPT ERROR" in result.stderr:
            raise CheckFailed(f"strict-project: gdnc_cli.gd is not fully typed\n{result.stderr}")
    print("PASS strict-project")


def check_idle_engine():
    """With nothing recording, the patched engine must behave like stock Godot."""
    import_project(SPIKE1, str(GDNC))
    result = run([str(GDNC), "--headless", "--path", str(SPIKE1)])
    expect_output("idle-engine", result)
    if result.stderr.strip():
        raise CheckFailed(f"idle-engine: unexpected stderr output\n{result.stderr}")
    print("PASS idle-engine")


def dump(project, *paths):
    """Run `gdnc dump` and return (exit code, IR text without the engine banner)."""
    result = gdnc_command(project, "dump", *paths)
    lines = [line for line in result.stdout.splitlines() if not line.startswith("Godot Engine v")]
    return result.returncode, "\n".join(lines).strip() + "\n", result


def function_body(ir, name):
    """Return the op lines of function ``name`` in ``ir``."""
    body, inside = [], False
    for line in ir.splitlines():
        if line.startswith(("func ", "class ")):
            inside = line.startswith(f"func {name}(")
        elif inside and line.startswith("  "):
            body.append(line.strip())
    if not inside and not body:
        raise CheckFailed(f"function {name} not found in IR:\n{ir}")
    return body


def expect(condition, label, ir):
    """Fail with the IR attached unless ``condition`` holds."""
    if not condition:
        raise CheckFailed(f"{label}\n--- IR ---\n{ir}")


def check_dump_assertions():
    """Source-level facts every correct recording must contain, whatever the details."""
    code, counter, result = dump(SPIKE1, "res://counter.gd")
    expect(code == 0, f"dump counter.gd failed\n{result.stderr}", counter)
    expect("class res://counter.gd extends RefCounted" in counter, "counter: class header", counter)
    expect(re.search(r"^member\[\d+\] total: int$", counter, re.M), "counter: member total", counter)
    expect("func add(n: int) -> int" in counter, "counter: add signature", counter)
    add = function_body(counter, "add")
    expect(any(op.split()[1] == "binary_operator" and "operator=+" in op for op in add), "counter: + in add", counter)
    expect(any(op.split()[1] == "return" for op in add), "counter: return in add", counter)

    code, main_ir, result = dump(SPIKE1, "res://main.gd")
    expect(code == 0, f"dump main.gd failed\n{result.stderr}", main_ir)
    expect("extends Node" in main_ir, "main: extends Node", main_ir)
    expect(re.search(r"^member\[\d+\] speed: int exported$", main_ir, re.M), "main: exported speed", main_ir)
    expect("func _ready() -> void" in main_ir, "main: _ready signature", main_ir)
    expect("func _process(_delta: float) -> void" in main_ir, "main: _process signature", main_ir)
    ready = function_body(main_ir, "_ready")
    expect(any(op.split()[1] == "call_utility" and "function=print" in op for op in ready), "main: print in _ready", main_ir)
    expect(any(op.split()[1] == "set_named" and "name=text" in op for op in ready), "main: .text in _ready", main_ir)
    process = function_body(main_ir, "_process")
    expect(any(op.split()[1] == "call" and "function=add" in op for op in process), "main: dynamic add()", main_ir)
    print("PASS dump-assertions")


def check_golden():
    """Recordings equal the approved golden IR."""
    for name in ("main.gd", "counter.gd"):
        _, ir, _ = dump(SPIKE1, f"res://{name}")
        golden = (IR_GOLDEN / "spike1" / f"{name}.ir").read_text()
        if ir != golden:
            raise CheckFailed(f"golden: {name} differs from tests/ir/spike1/{name}.ir\n--- actual ---\n{ir}")
    print("PASS golden")


def check_deterministic():
    """Two recordings of the same script are byte-identical."""
    first, second = dump(SPIKE1, "res://main.gd")[1], dump(SPIKE1, "res://main.gd")[1]
    expect(first == second, "deterministic: two dumps of main.gd differ", first + "\n---\n" + second)
    print("PASS deterministic")


def check_errors():
    """A script with a syntax error is reported as path:line and produces no IR."""
    code, ir, result = dump(ERRORS, "res://broken.gd")
    output = result.stdout + result.stderr
    expect(code == 1, f"errors: expected exit code 1, got {code}", output)
    expect("broken.gd:" in output, "errors: no path:line report", output)
    expect("class " not in ir, "errors: partial IR printed", output)
    print("PASS errors")


def check_no_leak():
    """A failed compile leaves nothing behind for the next one."""
    code, both, _ = dump(ERRORS, "res://broken.gd", "res://ok.gd")
    _, alone, _ = dump(ERRORS, "res://ok.gd")
    expect(code == 1, f"no-leak: expected exit code 1, got {code}", both)
    expect(both == alone, "no-leak: ok.gd IR differs after a failed compile", both + "\n---\n" + alone)
    print("PASS no-leak")


def check_cache_isolation():
    """Dumping a script first must not change the IR of a script that uses it."""
    for first, second in (("res://a.gd", "res://b.gd"), ("res://h.gd", "res://p.gd")):
        code, both, result = dump(CACHE, first, second)
        _, alone, _ = dump(CACHE, second)
        expect(code == 0 and "ERROR" not in result.stderr, f"cache: dump {first} {second} failed\n{result.stderr}", both)
        second_part = both[both.index(f"class {second}"):]
        expect(second_part == alone, f"cache: {second} IR changed after dumping {first}", second_part + "\n---\n" + alone)
    print("PASS cache-isolation")


# Every IR line is one of these; anything else means a value leaked across lines.
IR_LINE = re.compile(r"^(class |member\[\d+\] |func |  local\[\d+\] |  L\d+ )")


def check_format():
    """One item per line, escaped constants, inner classes in their own section."""
    code, ir, result = dump(CACHE, "res://format.gd")
    expect(code == 0, f"format: dump failed\n{result.stderr}", ir)
    stray = [line for line in ir.splitlines() if line and not IR_LINE.match(line)]
    expect(not stray, f"format: lines outside the IR format: {stray[:3]}", ir)
    expect('"line1\\nline2 [x] ok"' in ir, "format: string constant not escaped onto one line", ir)
    expect("class res://format.gd::Inner extends RefCounted" in ir, "format: no section for the inner class", ir)
    inner = ir[ir.index("class res://format.gd::Inner"):]
    expect("member[0] v: float" in inner and "func get_v() -> float" in inner, "format: inner members/functions", ir)
    expect(ir.count("func get_v(") == 2 and "func get_v() -> int" in ir[: ir.index("class res://format.gd::Inner")],
           "format: outer and inner get_v() not separated", ir)
    expect(not re.search(r"(\]:|: )(?=[\s,\]]|$)", ir, re.M), "format: an empty type name", ir)
    print("PASS format")


def check_features():
    """A wider fixture compiles, matches its golden IR and covers FEATURE_OPS."""
    code, ir, result = dump(FEATURES, "res://features.gd")
    expect(code == 0, f"features: dump failed\n{result.stderr}", ir)
    seen = {line.split()[1] for line in ir.splitlines() if line.startswith("  L")}
    missing = FEATURE_OPS - seen
    expect(not missing, f"features: ops never recorded: {sorted(missing)}", ir)
    expect("func @static_initializer(" in ir, "features: no static initializer function", ir)
    golden = (FEATURES / "features.gd.ir").read_text()
    expect(ir == golden, "features: differs from tests/ir/features/features.gd.ir", ir)
    print("PASS features")


def check_autoload_dependency():
    """A script whose preloaded dependency uses an autoload singleton compiles."""
    code, ir, result = dump(AUTOLOAD, "res://user.gd")
    expect(code == 0, f"autoload: dump failed\n{result.stderr}", ir)
    expect("func volume() -> int" in ir, "autoload: no volume() in IR", ir)
    print("PASS autoload-dependency")


def check_analyses_freed(temp):
    """The analyses of scripts that name each other are freed: as many objects are left each time."""
    result = run([str(GDNC), "--headless", "--path", str(ANALYSES), "--script", "res://count.gd", "--", str(Path(temp) / "out" / "analyses")])
    left = re.findall(r"^objects left: (.*)$", result.stdout, re.M)
    if len(left) != 3 or not left[0].isdigit() or len(set(left)) != 1:
        raise CheckFailed(f"analyses: objects left after each emit: {left}\n{result.stderr}")
    print("PASS analyses-freed")


def check_memory(temp):
    """Whole projects compile with the system's memory checks on."""
    tour = shutil.copytree(REPO / "tests" / "projects" / "tour", Path(temp) / "tour", ignore=shutil.ignore_patterns("bin", ".godot", "build"))
    import_project(tour, godot=str(GDNC))  # For the names of its classes.
    for project in (SPIKE1, tour):
        memory_check.compile_checked(project, "emit-all", str(Path(temp) / "out" / project.name))
    print("PASS memory")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--skip-build", action="store_true", help="use the existing build/bin/gdnc")
    args = parser.parse_args()
    try:
        if not args.skip_build:
            build = subprocess.run([sys.executable, str(REPO / "tools" / "build_gdnc.py")])
            if build.returncode != 0:
                raise CheckFailed("gdnc build failed (see build/gdnc-build.log)")
        if not GDNC.exists():
            raise CheckFailed(f"{GDNC} not found; run tools/build_gdnc.py")
        global SPIKE1
        with tempfile.TemporaryDirectory(prefix="gdnc-spike2-") as temp:
            SPIKE1 = shutil.copytree(SPIKE1, Path(temp) / "spike1", ignore=shutil.ignore_patterns("bin", ".godot", "build"))
            check_version()
            check_strict_project()
            check_idle_engine()
            check_dump_assertions()
            check_golden()
            check_deterministic()
            check_errors()
            check_no_leak()
            check_cache_isolation()
            check_format()
            check_features()
            check_autoload_dependency()
            check_analyses_freed(temp)
            if sys.platform in memory_check.CHECKS:
                check_memory(temp)
    except CheckFailed as failure:
        print(f"FAIL {failure}")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
