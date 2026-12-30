#!/usr/bin/env python3
"""End-to-end check for GDNC Spike 3.

Checks that `gdnc emit` turns recorded IR into C++:

- the generated C++ for the Spike 1 scripts matches the reviewed golden files
  in tests/emit/spike1/, deterministically;
- unsupported features and rejected patterns (requirements.md §2.3) stop the
  compile with "path:line" and write nothing;
- `gdnc emit-all` compiles a whole project, or lists every script it cannot;
- names that are not valid C++ identifiers still produce valid C++;
- a compiled export of the semantics fixture (tests/projects/spike3) prints
  exactly what the interpreter prints, and reports runtime errors at the same
  source lines;
- tools/zig_build.py builds the bridge plus generated code for macOS arm64,
  Linux x86-64 and arm64, and Windows x86-64; the macOS build is ad-hoc signed and runs
  the Spike 1 project in debug and release exports.

Usage:
    python3 tools/spike3_check.py [--skip-build]
"""

import argparse
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from spike1_check import COMPILED_SCRIPTS as SPIKE1_SCRIPTS  # noqa: E402
from spike1_check import GDNC, EXPORTS, CheckFailed, app_binary, build_bridge, expect_output, export, generate, import_project, remove_exports, run  # noqa: E402
from spike1_check import EMIT_DIR as SPIKE1_EMIT_DIR, PROJECT as SPIKE1_PROJECT  # noqa: E402
from spike2_check import gdnc_command  # noqa: E402
import zig_build  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
SPIKE1 = REPO / "tests" / "projects" / "spike1"
EMIT_GOLDEN = REPO / "tests" / "emit"
UNSUPPORTED = EMIT_GOLDEN / "unsupported"
EMIT_OUT = REPO / "build" / "emit"
SPIKE3 = REPO / "tests" / "projects" / "spike3"

# Lines of tests/projects/spike3/semantics.gd that raise runtime errors.
SEMANTICS_ERROR_LINES = (29, 34, 59)
LEAK_MARKERS = ("leaked", "Leaked", "still in use")


def emit(project, out_dir, *paths):
    """Run `gdnc emit` into a fresh ``out_dir`` and return the CompletedProcess."""
    shutil.rmtree(out_dir, ignore_errors=True)
    return gdnc_command(project, "emit", str(out_dir), *paths)


def emitted_files(out_dir):
    """Return {file name: text} for everything `gdnc emit` wrote."""
    return {path.name: path.read_text() for path in sorted(out_dir.glob("*"))}


def prepare_spike1():
    """Give the Spike 1 project what spike1_check.py leaves in it, unless it is
    there: `gdnc emit` reads script UIDs from the project's import (without
    one it writes nullptr) and loads its bin/ library (without one it
    reports an error). A checkout that never ran spike1_check.py has neither."""
    if (SPIKE1 / ".godot").is_dir() and any((SPIKE1 / "bin").glob("libgdnc.*.dylib")):
        return
    generate(SPIKE1_PROJECT, SPIKE1_SCRIPTS, SPIKE1_EMIT_DIR)
    build_bridge(SPIKE1_EMIT_DIR)
    import_project(SPIKE1)


def check_emit_golden():
    """The generated C++ for the Spike 1 scripts equals the reviewed golden files."""
    out_dir = EMIT_OUT / "spike1"
    result = emit(SPIKE1, out_dir, *SPIKE1_SCRIPTS)
    if result.returncode != 0 or result.stderr.strip():
        raise CheckFailed(f"emit-golden: emit failed (exit code {result.returncode})\n{result.stdout}\n{result.stderr}")
    actual = emitted_files(out_dir)
    golden = emitted_files(EMIT_GOLDEN / "spike1")
    if actual != golden:
        differing = sorted(name for name in set(actual) | set(golden) if actual.get(name) != golden.get(name))
        raise CheckFailed(f"emit-golden: {differing} differ from tests/emit/spike1/ (actual output in {out_dir})")
    print("PASS emit-golden")


def emit_local_scripts(*scripts):
    with tempfile.TemporaryDirectory() as folder:
        project, out = Path(folder) / "project", Path(folder) / "out"
        project.mkdir()
        (project / "project.godot").write_text("config_version=5\n")
        for script in scripts:
            shutil.copy2(REPO / "tests" / "conformance" / "gdnc" / script, project)
        result = gdnc_command(project, "emit-all", str(out))
        if result.returncode:
            raise CheckFailed(f"local specialisation: {result.stdout}\n{result.stderr}")
        return "\n".join(path.read_text() for path in out.glob("script_*.cpp"))


def check_local_specialisation():
    """Catch a changed IR that silently enables or disables a guarded path."""
    cpp = emit_local_scripts("packed_loop.gd", "local_specialisation.gd")
    for expected in ("PackedLoop<PackedByteArray>", ".try_set(", "gdnc::compiled_self(", "gdnc::to_int(for",
                     "gdnc::NativeArray<int64_t>", "gdnc::compare_string_literal("):
        if expected not in cpp:
            raise CheckFailed(f"local specialisation: missing {expected}")
    # The Int32 loop resizes its array. The second int literal is
    # shared. The second untyped list has an alias that adds a float.
    if "PackedLoop<PackedInt32Array>" in cpp or cpp.count("gdnc::NativeArray<int64_t>") != 1 or cpp.count("gdnc::to_int(for") != 1:
        raise CheckFailed("local specialisation: check resizing, aliasing and mixed element types")

    # Only the reassigned container in dynamic() needs Variant iteration.
    cpp = emit_local_scripts("packed_for_loops.gd")
    if cpp.count("gdnc::iter_init(") != 1:
        raise CheckFailed("local specialisation: check packed loop inference and reassignment")

    reused = cpp.split("// func reused(", 1)[-1].split("// func rewritten(", 1)[0]
    if "_f = for1_element;" not in reused or "_i = for2_element;" not in reused:
        raise CheckFailed("local specialisation: separate float and int iterator lifetimes")

    cpp = emit_local_scripts("inferred_operands.gd")
    agreed, _, disputed = cpp.partition("// func agreed(")[2].partition("// func disputed(")
    if "gdnc::to_float(" not in agreed or "gdnc::evaluate_at(" in agreed:
        raise CheckFailed("local specialisation: propagate numbers through assignments and agreeing branches")
    if disputed.count("gdnc::evaluate_at(Variant::OP_ADD") < 4:
        raise CheckFailed("local specialisation: preserve mixed joins and loop back edges")

    cpp = emit_local_scripts("ordered_sum.gd")
    for name, expected in (("cancellation", 3), ("feedback", 0), ("conditional", 0), ("simple", 0)):
        body = cpp.partition(f"// func {name}(")[2].partition("// func ")[0]
        if not body or body.count("const auto gather =") != expected:
            raise CheckFailed(f"local specialisation: check ordered reduction in {name}")

    cpp = emit_local_scripts("packed_wrap.gd")
    for name, expected in (("cycle_values", 2), ("reassigned", 0)):
        body = cpp.partition(f"// func {name}(")[2].partition("// func ")[0]
        if not body or body.count(" % period;") != expected:
            raise CheckFailed(f"local specialisation: check wrapped indices in {name}")

    cpp = emit_local_scripts("packed_vectors.gd")
    for array in ("PackedVector2Array", "PackedVector3Array"):
        if f"PackedLoop<{array}> span" not in cpp or f"PackedElement<{array}> item" not in cpp:
            raise CheckFailed(f"local specialisation: missing indexed or direct loop for {array}")
    if cpp.count("k < length;") != 5:
        raise CheckFailed("local specialisation: check packed vector loops")

    cpp = emit_local_scripts("packed_range.gd")
    for name, expected in (("transform", 3), ("changing_origin", 0), ("changing_index", 0)):
        body = cpp.partition(f"// func {name}(")[2].partition("// func ")[0]
        if not body or body.count(".contains(first, length)") < expected or body.count("k < length;") != expected:
            raise CheckFailed(f"local specialisation: check packed range guards in {name}")

    cpp = emit_local_scripts("string_decimal_join.gd")
    for name in ("series", "reverse", "retained", "seeded", "dynamic_separator"):
        body = cpp.partition(f"// func {name}(")[2].partition("// func ")[0]
        if not body or ("gdnc::DecimalJoin" in body) != (name in ("series", "reverse")):
            raise CheckFailed(f"local specialisation: check decimal join in {name}")

    cpp = emit_local_scripts("node_creation.gd")
    if cpp.count("gdnc::format_decimal(") != 3 or "gdnc::format_text(" not in cpp:
        raise CheckFailed("local specialisation: plain and formatted decimal labels")
    if '"set_name"' not in cpp or "const StringName direct(" not in cpp:
        raise CheckFailed("local specialisation: node name conversion")

    cpp = emit_local_scripts("await_self.gd")
    # Each direct wait has the dynamic one beside it, for a `self` freed since.
    if cpp.count("running ? gdnc::await_signal(") != 2 or cpp.count("gdnc::await_begin(") != 3:
        raise CheckFailed("local specialisation: direct and dynamic signal waits")

    cpp = emit_local_scripts("stride_updates.gd")
    for name, expected in (("mark", True), ("changing_step", False), ("negative_step", False)):
        body = cpp.partition(f"// func {name}(")[2].partition("// func ")[0]
        if not body or ("offset += 4 * stride" in body) != expected:
            raise CheckFailed(f"local specialisation: check strided store guards in {name}")
    for name, expected in (("square", True), ("rounded", True), ("changed", False)):
        body = cpp.partition(f"// func {name}(")[2].partition("// func ")[0]
        if not body or ("if (loaded" in body) != expected:
            raise CheckFailed(f"local specialisation: check read invalidation in {name}")
    counters = cpp.partition("// func counters(")[2].partition("// func ")[0]
    if counters.count("gdnc::dictionary_add(") != 3 or "gdnc::set_keyed(" not in counters:
        raise CheckFailed("local specialisation: check dictionary update keys and fallback")

    cpp = emit_local_scripts("numeric_paths.gd")
    for name, expected in (("rounds", True), ("feedback", False)):
        body = cpp.partition(f"// func {name}(")[2].partition("// func ")[0]
        if not body or ("bool all_active =" in body) != expected:
            raise CheckFailed(f"local specialisation: check integer counter independence in {name}")
    digits = cpp.partition("// func digits(")[2].partition("// func ")[0]
    if "gdnc::utility::decimal_length(" not in digits or "gdnc::utility::str(" in digits or "gdnc::utility::str(" not in cpp:
        raise CheckFailed("local specialisation: fuse only unobserved decimal strings")
    numeric, _, mixed = cpp.partition("// func numeric_result(")[2].partition("// func mixed_result(")
    if "gdnc::wrap_add(" not in numeric or "gdnc::evaluate_at(" in numeric or "gdnc::evaluate_at(" not in mixed:
        raise CheckFailed("local specialisation: check argument types propagated through helper returns")
    scan = cpp.partition("// func matches_in(")[2].partition("// func ")[0]
    if ".load(first + k)" not in scan or "gdnc::get_keyed(" not in scan or "Variant::NIL &&" not in scan:
        raise CheckFailed("local specialisation: missing guarded packed comparison or fallback")
    if "gdnc::held_object(" not in cpp or "gdnc::length_of(" not in cpp:
        raise CheckFailed("local specialisation: check reference-counted receiver and dynamic length")

    cpp = emit_local_scripts("parallel_range.gd")
    for name in ("advance", "settle", "feedback", "carried", "strided"):
        body = cpp.partition(f"// func {name}(")[2].partition("// func ")[0]
        if not body or ("bool all_active =" in body) != (name in ("advance", "settle")):
            raise CheckFailed(f"local specialisation: check independence and stride in {name}")

    cpp = emit_local_scripts("lent_arguments.gd", "native_arrays.gd")
    if "_measured_native(p_self, gdnc::lent_constant(" not in cpp or cpp.count("_edited_native(p_self, a0.get()") != 2:
        raise CheckFailed("local specialisation: lend read-only strings and copy written parameters")
    # points() and point_out_of_bounds() each own one private array.
    if cpp.count("gdnc::NativeArray<Vector2i>") != 2:
        raise CheckFailed("local specialisation: check private and shared Vector2i arrays")
    print("PASS local-specialisation")


def check_emit_deterministic():
    """Two emits of the same scripts are byte-identical."""
    first = EMIT_OUT / "deterministic-1"
    second = EMIT_OUT / "deterministic-2"
    emit(SPIKE1, first, *SPIKE1_SCRIPTS)
    emit(SPIKE1, second, *SPIKE1_SCRIPTS)
    if not emitted_files(first) or emitted_files(first) != emitted_files(second):
        raise CheckFailed(f"emit-deterministic: {first} and {second} differ (or are empty)")
    print("PASS emit-deterministic")


def check_emit_unsupported():
    """Unsupported and rejected (requirements.md §2.3) code fails with path:line and leaves no output behind."""
    out_dir = EMIT_OUT / "unsupported"
    for script in ("missing_load.gd",):
        result = emit(UNSUPPORTED, out_dir, f"res://{script}")
        output = result.stdout + result.stderr
        if result.returncode != 1 or f"res://{script}:" not in output or ("gdnc: unsupported" not in output and "gdnc: rejected" not in output):
            raise CheckFailed(f"emit-unsupported: {script} was not rejected as expected (exit code {result.returncode})\n{output}")
        if out_dir.exists():
            raise CheckFailed(f"emit-unsupported: {script} left output in {out_dir}")

    # Constants GDNC cannot compute on the device as the interpreter would:
    # refused at their line, with what to change.
    for script, line in (("debug_check_device.gd", 7), ("uncertain_constant.gd", 12)):
        result = emit(UNSUPPORTED, out_dir, f"res://{script}")
        output = result.stdout + result.stderr
        if result.returncode != 1 or f"res://{script}:{line}: a constant GDNC cannot compute on the device" not in output:
            raise CheckFailed(f"emit-unsupported: {script} was not refused as expected (exit code {result.returncode})\n{output}")
        if out_dir.exists():
            raise CheckFailed(f"emit-unsupported: {script} left output in {out_dir}")

    # A failed emit must not touch an existing output directory either.
    out_dir.mkdir(parents=True)
    (out_dir / "script_0.cpp").write_text("// earlier output\n")
    gdnc_command(UNSUPPORTED, "emit", str(out_dir), "res://names.gd", "res://missing_load.gd")
    if sorted(path.name for path in out_dir.iterdir()) != ["script_0.cpp"] or (out_dir / "script_0.cpp").read_text() != "// earlier output\n":
        raise CheckFailed(f"emit-unsupported: a failed emit changed {out_dir}")
    print("PASS emit-unsupported")


def check_dynamic_names():
    """`report --names` names each place a method name is built at run time, so a stripped build keeps every name."""
    project = EMIT_OUT / "dynamic_names"
    shutil.rmtree(project, ignore_errors=True)
    project.mkdir(parents=True)
    (project / "project.godot").write_text('[application]\n\nconfig/name="dynamic_names"\n')
    (project / "main.gd").write_text(
        "extends Node\n\n\nfunc target() -> void:\n\tpass\n\n\nfunc _ready() -> void:\n"
        "\tvar name := \"tar\" + str(get_child_count())\n"
        "\tCallable(self, name).call()\n"
        "\tCallable.create(self, name).call()\n")
    report = gdnc_command(project, "report", "--names").stdout
    shutil.rmtree(project, ignore_errors=True)
    for line, what in ((10, "Callable()"), (11, "Callable.create()")):
        if f"res://main.gd:{line}: {what} with a method name computed at run time" not in report:
            raise CheckFailed(f"dynamic-names: no warning for {what} at res://main.gd:{line}\n{report[-2000:]}")
    print("PASS dynamic-names")


def check_emit_all():
    """`gdnc emit-all` compiles a whole project, or reports every script it cannot compile and writes nothing."""
    out_dir = EMIT_OUT / "all"
    shutil.rmtree(out_dir, ignore_errors=True)
    result = gdnc_command(UNSUPPORTED, "emit-all", str(out_dir))
    output = result.stdout + result.stderr
    rejected = ("missing_load.gd",)
    missing = [script for script in rejected if f"res://{script}:" not in output]
    if result.returncode != 1 or missing or out_dir.exists():
        raise CheckFailed(f"emit-all: expected every unsupported script reported and nothing written; missing {missing} (exit code {result.returncode})\n{output}")
    result = gdnc_command(SPIKE1, "emit-all", str(out_dir))
    scripts = sorted(path.name for path in SPIKE1.glob("*.gd"))
    written = sorted(path.name for path in out_dir.glob("*.cpp"))
    if result.returncode != 0 or len(written) != len(scripts) + 2 or "register.cpp" not in written or "build_key.cpp" not in written:
        raise CheckFailed(f"emit-all: expected {len(scripts)} scripts, register.cpp and build_key.cpp from {SPIKE1}, got {written} (exit code {result.returncode})\n{result.stderr}")
    # Again, over an earlier emit: what GDNC wrote goes, another's files stay, and are never written over.
    (out_dir / "script_1.cpp").write_text("// Generated by gdnc from res://deleted.gd.\n")
    kept = {name: f"// Not GDNC's: {name}\n" for name in ("mine.cpp", "mine.h", "notes.txt")}
    for name, text in kept.items():
        (out_dir / name).write_text(text)
    result = gdnc_command(SPIKE1, "emit-all", str(out_dir))
    if result.returncode != 0 or (out_dir / "script_1.cpp").exists() or any(not (out_dir / name).exists() or (out_dir / name).read_text() != text for name, text in kept.items()):
        raise CheckFailed(f"emit-all: an emit over an earlier one left {sorted(path.name for path in out_dir.iterdir())} (exit code {result.returncode})\n{result.stderr}")
    (out_dir / "register.cpp").write_text("// Not GDNC's.\n")
    before = sorted(path.name for path in out_dir.iterdir())
    result = gdnc_command(SPIKE1, "emit-all", str(out_dir))
    if result.returncode != 1 or "register.cpp" not in result.stderr or (out_dir / "register.cpp").read_text() != "// Not GDNC's.\n" or sorted(path.name for path in out_dir.iterdir()) != before:
        raise CheckFailed(f"emit-all: another's register.cpp was not refused untouched (exit code {result.returncode})\n{result.stderr}")
    # A project never opened, so without .godot/, with a built-in script.
    with tempfile.TemporaryDirectory() as folder:
        project = Path(folder) / "project"
        project.mkdir()
        (project / "project.godot").write_text("config_version=5\n")
        (project / "scene.tscn").write_text('[gd_scene format=3]\n\n[sub_resource type="GDScript" id="a"]\nscript/source = "extends Node\n"\n\n[node name="Scene" type="Node"]\nscript = SubResource("a")\n')
        result = gdnc_command(project, "emit-all", str(Path(folder) / "out"))
        if result.returncode != 0 or not (project / ".godot" / "gdnc" / "builtin_scripts.pck").exists():
            raise CheckFailed(f"emit-all: a project without .godot/ failed (exit code {result.returncode})\n{result.stderr}")
    print("PASS emit-all")


def syntax_check_flags():
    """Compiler flags to compile generated code against godot-cpp and the bridge."""
    godot_cpp = REPO / "thirdparty" / "godot-cpp"
    includes = [godot_cpp / "include", godot_cpp / "gen" / "include", godot_cpp / "gdextension", REPO / "bridge" / "src"]
    # zig enables UBSan by default in debug builds; godot-cpp refuses that
    # unless UBSAN_ENABLED is defined, and godot-cpp's own builds leave it off.
    return ["-std=c++17", "-fno-sanitize=undefined", "-DGDEXTENSION", "-DDEBUG_ENABLED", "-DTHREADS_ENABLED"] + [f"-I{path}" for path in includes]


def check_emit_names():
    """Keywords and non-ASCII names, typeof() and a lone CR in a comment still give valid C++."""
    out_dir = EMIT_OUT / "names"
    result = emit(UNSUPPORTED, out_dir, "res://names.gd", "res://cr_comment.gd")
    if result.returncode != 0:
        raise CheckFailed(f"emit-names: emit failed (exit code {result.returncode})\n{result.stdout}\n{result.stderr}")
    script = next(cpp for cpp in out_dir.glob("script_*.cpp") if "from res://names.gd." in cpp.read_text().split("\n", 1)[0])
    if '"caf\\303\\251"' not in script.read_text():
        raise CheckFailed(f"emit-names: the name café is not an escaped string literal in {script}")
    # A real compile rather than -fsyntax-only, which zig's cache mishandles.
    for cpp in sorted(out_dir.glob("script_*.cpp")):
        compile_result = run(["zig", "c++", "-c", *syntax_check_flags(), str(cpp), "-o", str(cpp.with_suffix(".o"))], timeout=600)
        if compile_result.returncode != 0:
            raise CheckFailed(f"emit-names: generated C++ for {cpp.name} does not compile\n{compile_result.stderr[-4000:]}")
    print("PASS emit-names")


def check_semantics():
    """The compiled semantics fixture matches the interpreter, errors included."""
    out_dir = EMIT_OUT / "spike3"
    generate(SPIKE3, ["res://semantics.gd"], out_dir)
    build_bridge(out_dir, project=SPIKE3)
    app = EXPORTS / "Spike3.app"
    export("macOS-gdnc", app, project=SPIKE3)
    result = run([str(app_binary(app)), "--headless"])
    expect_output("semantics", result, project=SPIKE3)
    for line in SEMANTICS_ERROR_LINES:
        if f"res://semantics.gd:{line}" not in result.stderr:
            raise CheckFailed(f"semantics: no runtime error reported at res://semantics.gd:{line}\n{result.stderr}")
    if any(marker in result.stderr for marker in LEAK_MARKERS):
        raise CheckFailed(f"semantics: leaks reported\n{result.stderr}")
    print("PASS semantics")


def binary_format(path):
    """Return the zig_build target ("macos-arm64", "linux-arm64", ...) a binary's header matches, or None."""
    data = path.read_bytes()
    if data[:4] == b"\xcf\xfa\xed\xfe" and struct.unpack_from("<I", data, 4)[0] == 0x0100000C:
        return "macos-arm64"  # Mach-O 64-bit, CPU_TYPE_ARM64.
    if data[:4] == b"\x7fELF" and data[4] == 2 and struct.unpack_from("<H", data, 18)[0] == 62:
        return "linux-x86_64"  # ELF64, EM_X86_64.
    if data[:4] == b"\x7fELF" and data[4] == 2 and struct.unpack_from("<H", data, 18)[0] == 183:
        return "linux-arm64"  # ELF64, EM_AARCH64.
    if data[:2] == b"MZ":
        pe = struct.unpack_from("<I", data, 0x3C)[0]
        if data[pe:pe + 4] == b"PE\0\0" and struct.unpack_from("<H", data, pe + 4)[0] == 0x8664:
            return "windows-x86_64"  # PE, IMAGE_FILE_MACHINE_AMD64.
    return None


def zig_library(target, config):
    """Where check_cross_build puts the library for ``target`` and ``config``."""
    return REPO / "build" / "zig" / "out" / zig_build.library_name(target, config)


# Spike 3's targets; tools/phase7_check.py checks the rest of zig_build.TARGETS.
CROSS_TARGETS = ("macos-arm64", "linux-x86_64", "linux-arm64", "windows-x86_64")


def check_cross_build():
    """zig builds the Spike 1 module for Spike 3's targets, in the right formats."""
    generate(SPIKE1_PROJECT, SPIKE1_SCRIPTS, SPIKE1_EMIT_DIR)
    for target in CROSS_TARGETS:
        library = zig_library(target, "template_release")
        zig_build.build(target, "template_release", SPIKE1_EMIT_DIR, library)
        if binary_format(library) != target:
            raise CheckFailed(f"cross-build: {library} is not a {target} binary")
        # shortcut: a byte search, not an export-table parse; upgrade when a
        # real symbol check is needed.
        if b"gdnc_library_init" not in library.read_bytes():
            raise CheckFailed(f"cross-build: {library} does not contain the entry symbol gdnc_library_init")
    print("PASS cross-build")


def check_macos_signature():
    """The macOS library carries a valid ad-hoc signature (needed on Apple Silicon)."""
    library = zig_library("macos-arm64", "template_release")
    verify = run(["codesign", "-v", str(library)])
    details = run(["codesign", "-dv", str(library)])
    if verify.returncode != 0 or "adhoc" not in details.stderr:
        raise CheckFailed(f"macos-signature: {library} is not validly ad-hoc signed\n{verify.stderr}\n{details.stderr}")
    print("PASS macos-signature")


def check_zig_export(release):
    """A stock-template export with the zig-built library runs Spike 1 correctly."""
    config = "template_release" if release else "template_debug"
    label = "zig-export-release" if release else "zig-export-debug"
    generate(SPIKE1_PROJECT, SPIKE1_SCRIPTS, SPIKE1_EMIT_DIR)
    zig_build.build("macos-arm64", config, SPIKE1_EMIT_DIR, SPIKE1_PROJECT / "bin" / zig_build.library_name("macos-arm64", config))
    app = EXPORTS / ("ZigRelease.app" if release else "ZigDebug.app")
    export("macOS-gdnc", app, release=release)
    result = run([str(app_binary(app)), "--headless"])
    expect_output(label, result)
    if any(marker in result.stderr for marker in ("ERROR", "WARNING", *LEAK_MARKERS)):
        raise CheckFailed(f"{label}: errors, warnings or leaks reported\n{result.stderr}")
    print(f"PASS {label}")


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
        prepare_spike1()
        check_emit_golden()
        check_local_specialisation()
        check_emit_deterministic()
        check_emit_unsupported()
        check_emit_names()
        check_dynamic_names()
        check_emit_all()
        check_semantics()
        check_cross_build()
        check_macos_signature()
        check_zig_export(release=False)
        check_zig_export(release=True)
    except CheckFailed as failure:
        print(f"FAIL {failure}")
        return 1
    finally:
        remove_exports()
    return 0


if __name__ == "__main__":
    sys.exit(main())
