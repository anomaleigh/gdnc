#!/usr/bin/env python3
"""Benchmark compiled GDScript against the interpreter (requirements.md §6.6).

Measures what players run: tests/bench exported for macOS in release, once
interpreted (the stock release template, scripts as GDScript) and once
compiled (the GDNC export plugin). Runs both apps several times, alternating,
and reports the median time of each benchmark, called several times per
run (timings()). Every call's result must be identical in both builds.

With --template-ab, both exports are compiled instead: one on the pinned
Godot's release template, one on another release's (its macos.zip, from
that release's export templates). The same GDNC library on two engines
shows whether a slowdown after an upgrade is Godot's build or GDNC's
(docs/UPGRADING.md, step 8).

With --ab, both exports are compiled on the pinned template: one by a
toolchain folder from an earlier commit (before), one by the current
build (after), for an interleaved A/B measurement of a
change. Each row says whether the machine code the benchmark runs is the
same in both: if so, only its address moved, and the change did not slow
it (docs/benchmarks-history.md, "Code placement"). Make the earlier toolchain with `package_toolchain.py --link-zig`
on that commit and copy its folder out of build/ first.

With --debugger, both exports are debug builds run with a debugger
attached (`-d`, as Run Compiled and the editor's Play button attach
one): compiled code must not be slower than interpreted there either.

Usage:
    python3 tools/bench.py [--runs N] [--write docs/benchmarks.md]
    python3 tools/bench.py --debugger [--runs N]
    python3 tools/bench.py --template-ab <previous release>/macos.zip [--runs N]
    python3 tools/bench.py --ab <earlier toolchain folder> [--runs N] [--raw FILE]
"""

import argparse
import json
import datetime
import os
import re
import shutil
import statistics
import subprocess
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import godot_version  # noqa: E402
import zig_build  # noqa: E402
from package_toolchain import package  # noqa: E402
from spike1_check import BRIDGE, EXPORTS, GODOT, CheckFailed, app_binary, import_project  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
PROJECT = REPO / "tests" / "bench"
# Where --write puts the table in docs/benchmarks.md.
MARKER = "<!-- release results -->"


def parse(stdout):
    """{benchmark: (result, microseconds)} from the lines bench.gd prints."""
    results = {}
    for line in stdout.splitlines():
        parts = line.split()
        if len(parts) >= 3 and parts[-1].isdigit():
            results[parts[0]] = (" ".join(parts[1:-1]), int(parts[-1]))
    return results


def timings(stdout):
    """{benchmark: (result, settled, first)} from the lines of bench.gd, which
    calls every benchmark several times: the median of the later calls and
    the first call, in microseconds. The result is every call's, so builds
    are compared call by call."""
    each = {}
    for line in stdout.splitlines():
        for name, call in parse(line).items():
            each.setdefault(name, []).append(call)
    return {name: (" | ".join(result for result, _ in timed) if len({result for result, _ in timed}) > 1 else timed[0][0],
                   statistics.median([time for _, time in timed[1:] or timed]), timed[0][1]) for name, timed in each.items()}


RELEASE_WORK = REPO / "build" / "bench-release"
CODE_DIFF = REPO / "build" / "bench-code"  # --ab's comparison of the two libraries.
RELEASE_PRESETS = """\
[preset.0]

name="Compiled"
platform="macOS"
runnable=true
export_filter="all_resources"
include_filter=""
exclude_filter=""
export_path=""

[preset.0.options]

binary_format/architecture="arm64"
application/bundle_identifier="org.gdnc.bench"
codesign/codesign=1
notarization/notarization=0
gdnc/compile_scripts=true

[preset.1]

name="Interpreted"
platform="macOS"
runnable=true
export_filter="all_resources"
include_filter=""
exclude_filter=""
export_path=""

[preset.1.options]

binary_format/architecture="arm64"
application/bundle_identifier="org.gdnc.bench"
codesign/codesign=1
notarization/notarization=0
gdnc/compile_scripts=false
"""


def run_app(app, debugger=False):
    """Run an exported benchmark app once (with ``debugger``, under Godot's
    command-line debugger, which nothing stops); return its parsed results."""
    result = subprocess.run([str(app_binary(app)), "--headless"] + (["-d"] if debugger else []), stdin=subprocess.DEVNULL,
                            capture_output=True, text=True, timeout=600, cwd=EXPORTS)
    parsed = timings(result.stdout)
    if result.returncode != 0 or not parsed:
        raise CheckFailed(f"{app.name} failed (exit code {result.returncode})\n{result.stdout}\n{result.stderr}")
    return parsed


def export_apps(project, work, out_name, other_template=None, other_toolchain=None, debug=False):
    """Export ``project`` (copied to ``work``) for macOS twice, "Interpreted"
    and "Compiled", into EXPORTS/``out_name``; return {preset: app}. With
    ``other_template``, the "Interpreted" export is compiled too, on that
    release template; with ``other_toolchain``, it is compiled by that
    toolchain. ``debug`` exports with debug templates (compiled: the
    debug library; interpreted: the inert editor library)."""
    presets = RELEASE_PRESETS
    if other_toolchain:
        presets = presets.replace("gdnc/compile_scripts=false", "gdnc/compile_scripts=true")
    if other_template:
        presets = presets.replace("gdnc/compile_scripts=false", f'gdnc/compile_scripts=true\ncustom_template/release="{work / "other_template.zip"}"')
    shutil.rmtree(work, ignore_errors=True)
    shutil.copytree(project, work, ignore=shutil.ignore_patterns(".godot", "*.dylib", "*.dSYM", "export_presets.cfg"))
    (work / "export_presets.cfg").write_text(presets)
    if other_template:
        # GDNC refuses another Godot's template (bridge/src/gdnc_export_template.h),
        # so this copy names the editor's commit too.
        shutil.copy2(other_template, work / "other_template.zip")
        with zipfile.ZipFile(work / "other_template.zip", "a") as archive:
            archive.writestr("macos_template.app/Contents/Resources/godot_commit.txt", godot_version.commit())
    toolchain = package(link_zig=True, targets=["macos-arm64"])
    env = dict(os.environ, GDNC_TOOLCHAIN=str(toolchain))
    import_project(work)
    # The editor library, which carries the export plugin.
    bin_dir = work / "bin"
    built = subprocess.run([str(toolchain / "gdnc"), "--headless", "--path", str(work), "--script", str(toolchain / "gdnc_cli.gd"), "--",
                            "build", "--target", "macos-arm64", "--config", "template_debug", str(bin_dir / zig_build.library_name("macos-arm64", "template_debug"))],
                           capture_output=True, text=True, timeout=900)
    if "gdnc: built" not in built.stdout:
        raise CheckFailed(f"building the editor library failed\n{built.stdout[-3000:]}\n{built.stderr[-3000:]}")

    out = EXPORTS / out_name
    out.mkdir(parents=True, exist_ok=True)
    (out / ".gdignore").touch()
    apps = {}
    for preset in ("Compiled", "Interpreted"):
        export_env = env
        if preset == "Interpreted" and other_toolchain:
            export_env = dict(os.environ, GDNC_TOOLCHAIN=str(other_toolchain))
        elif preset == "Interpreted" and not other_template and not debug:
            # The release bridge with no compiled scripts, which the
            # project's .gdextension names: inert in an interpreted game.
            bridge = subprocess.run(["scons", "-C", str(BRIDGE), "target=template_release", f"-j{os.cpu_count()}"], capture_output=True, text=True, timeout=3600)
            if bridge.returncode != 0:
                raise CheckFailed(f"building the release bridge failed\n{bridge.stdout[-3000:]}\n{bridge.stderr[-3000:]}")
            shutil.copy2(BRIDGE / "bin" / "libgdnc.macos.template_release.dylib", bin_dir)
        app = out / f"{preset}.app"
        shutil.rmtree(app, ignore_errors=True)
        exported = subprocess.run([GODOT, "--headless", "--path", str(work), "--export-debug" if debug else "--export-release", preset, str(app)],
                                  capture_output=True, text=True, timeout=1800, env=export_env)
        if exported.returncode != 0 or not app.exists():
            raise CheckFailed(f"exporting {preset} failed\n{exported.stdout[-3000:]}\n{exported.stderr[-3000:]}")
        if other_toolchain:  # The next export deletes these; changed_code() reads them.
            shutil.copytree(work / ".godot" / "gdnc" / "symbols", out / f"{preset}-symbols", dirs_exist_ok=True)
        apps[preset] = app
    return apps


def release_runs(runs, other_template=None, other_toolchain=None, debugger=False):
    """Export the benchmarks in release (with ``debugger``, debug builds run
    under a debugger), interpreted and compiled (export_apps()); return the
    runs of each."""
    apps = export_apps(PROJECT, RELEASE_WORK, "bench", other_template, other_toolchain, debug=debugger)
    return alternate(runs, lambda: run_app(apps["Interpreted"], debugger), lambda: run_app(apps["Compiled"], debugger))


def alternate(runs, interpreted, compiled):
    """``runs`` results of each of the two functions, called in turn, so that
    the machine's drift (heat, background work) falls on both alike."""
    results = ([], [])
    for _ in range(runs):
        results[0].append(interpreted())
        results[1].append(compiled())
    return results


def table(interpreted, compiled):
    """Markdown rows: benchmark, median interpreted ms, median compiled ms, speed-up."""
    rows = ["| Benchmark | Interpreted | Compiled | Speed-up |", "| --- | ---: | ---: | ---: |"]
    for name in interpreted[0]:
        slow = statistics.median(run[name][1] for run in interpreted) / 1000
        fast = statistics.median(run[name][1] for run in compiled) / 1000
        if fast < 0.05:  # a loop the C++ compiler reduces to a formula: show the bound, not a ratio of rounding noise
            row = f"| {name} | {slow:.1f} ms | < 0.1 ms | > {slow / 0.1:.0f}× |"
        else:
            row = f"| {name} | {slow:.1f} ms | {fast:.1f} ms | {slow / fast:.2f}× |"
        rows.append(row)
    return "\n".join(rows)


def functions_of(case):
    """The GDScript functions tests/bench/bench.gd times as ``case``."""
    if case.startswith("self_simulation"):
        return re.findall(r"^func (\w+)", (PROJECT / f"{case}.gd").read_text(), re.M)
    return [{"grit_particles": "simulate_particles", "grit_node_properties": "move_nodes", "grit_self_properties": "move_self"}.get(case, case.removeprefix("grit_"))]


def changed_code(cases):
    """The benchmarks whose machine code differs between the two apps of
    --ab, and the changed functions none of them calls directly
    (layout_bench.py's cases_with_changed_code())."""
    import layout_bench  # It imports this module.
    libraries = {}
    for preset in ("Interpreted", "Compiled"):  # Before, after.
        library = EXPORTS / "bench" / f"{preset}.app" / "Contents" / "Frameworks" / layout_bench.LIBRARY
        uuid = layout_bench.macho(library.read_bytes())["uuid"]
        dwarf = [path for path in (EXPORTS / "bench" / f"{preset}-symbols").rglob(f"*.dSYM/Contents/Resources/DWARF/{layout_bench.LIBRARY}")
                 if layout_bench.macho(path.read_bytes())["uuid"] == uuid]
        if not dwarf:
            raise CheckFailed(f"no symbols for {library}")
        record = CODE_DIFF / preset
        record.mkdir(parents=True)
        libraries[preset] = layout_bench.code_table(library, dwarf[0], record)
    return layout_bench.cases_with_changed_code(libraries["Interpreted"], libraries["Compiled"], {case: functions_of(case) for case in cases}, CODE_DIFF / "diff")


def changes(before, after, changed=None):
    """Lines: benchmark, median ms on each side, and the change in per cent
    (none for a time below 0.1 ms, a loop reduced to a formula); with
    ``changed`` (changed_code()), whether its code differs."""
    lines = []
    for name in after[0]:
        a = statistics.median(run[name][1] for run in before) / 1000
        b = statistics.median(run[name][1] for run in after) / 1000
        change = f"{100 * (b - a) / a:+6.1f}%" if min(a, b) >= 0.1 else "     —"
        lines.append(f"{name:24} {a:8.1f} ms {b:8.1f} ms {change}" + ("" if changed is None else "  CODE CHANGED" if name in changed else "  same code"))
    return lines


def slower(interpreted, compiled):
    """The benchmarks whose median compiled time is above the interpreted one.

    Compiled code must never be slower than the interpreter, on any
    benchmark: "about the same" is a failure.
    """
    return [name for name in interpreted[0]
            if statistics.median(run[name][1] for run in compiled) > statistics.median(run[name][1] for run in interpreted)]


def stamp(document, marker, version, date):
    """``document`` with the "Godot <version>, measured <date and time>." line just
    above ``marker`` (the table just written) brought up to date (derived,
    never typed). Only the first, the one replace_table() writes: a table
    moved to the history keeps its own date."""
    return re.sub(rf"(?m)^(Machine: .*?\.) Godot \S+, measured [^\n]*?\.(\n\n{re.escape(marker)})", rf"\1 Godot {version}, measured {date}.\2", document, count=1)


def replace_table(document, marker, table):
    """``document`` with the Markdown table right after ``marker`` replaced by ``table``; nothing else changes."""
    before, found, after = document.partition(marker)
    if not found:
        raise CheckFailed(f"{marker} not found")
    lines = after.lstrip("\n").splitlines(keepends=True)
    while lines and lines[0].startswith("|"):
        lines.pop(0)
    return before + marker + "\n\n" + table + "\n" + "".join(lines)


def self_test():
    one = "Machine: M. Godot 0.9, measured d0.\n\n<!-- release results -->\n"
    stamped = stamp(one, MARKER, "2.0", "d2")
    assert stamped == one.replace("Godot 0.9, measured d0", "Godot 2.0, measured d2"), stamped
    timed = stamp(stamped, MARKER, "2.1", "2026-11-29 14:32 GMT")
    assert timed == one.replace("Godot 0.9, measured d0", "Godot 2.1, measured 2026-11-29 14:32 GMT") and stamp(timed, MARKER, "2.2", "d3").count("measured d3") == 1, timed
    assert stamp(one + "\n" + one, MARKER, "2.0", "d2") == stamped + "\n" + one
    parsed = parse("Godot Engine v4.8\nready\ntyped_int -33 25534\nvector_math 1.5 6\n")
    assert parsed == {"typed_int": ("-33", 25534), "vector_math": ("1.5", 6)}, parsed
    assert timings("ready\na 1 90\nb x y 7\na 1 30\na 1 10\na 1 20\n") == {"a": ("1", 20, 90), "b": ("x y", 7, 7)}
    assert timings("a 1 90\na 2 30\n")["a"][0] == "1 | 2"
    runs = [{"a": ("1", 4000)}, {"a": ("1", 2000)}, {"a": ("1", 3000)}]
    assert table(runs, [{"a": ("1", 1000)}] * 3).splitlines()[2] == "| a | 3.0 ms | 1.0 ms | 3.00× |"
    assert table(runs, [{"a": ("1", 0)}] * 3).splitlines()[2] == "| a | 3.0 ms | < 0.1 ms | > 30× |"
    document = "# T\n\n<!-- m -->\n\n| old |\n| --- |\n\nprose\n\n## Later\n\n<!-- n -->\n"
    assert replace_table(document, "<!-- m -->", "| new |") == "# T\n\n<!-- m -->\n\n| new |\n\nprose\n\n## Later\n\n<!-- n -->\n"
    assert slower(runs, [{"a": ("1", 3500)}] * 3) == ["a"] and slower(runs, [{"a": ("1", 3000)}] * 3) == []
    assert changes([{"a": ("1", 2000)}], [{"a": ("1", 2200)}]) == ["a                             2.0 ms      2.2 ms  +10.0%"]
    assert [changes([{"a": ("1", 2000)}], [{"a": ("1", 2200)}], c)[0].split("%  ")[1] for c in ({"a"}, set())] == ["CODE CHANGED", "same code"]
    assert changes([{"a": ("1", 0)}], [{"a": ("1", 10)}])[0].endswith("—")
    calls = []
    assert alternate(2, lambda: calls.append("i") or "i", lambda: calls.append("c") or "c") == (["i", "i"], ["c", "c"]) and calls == ["i", "c", "i", "c"], calls
    print("PASS self-test")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--runs", type=int, default=5)
    parser.add_argument("--write", type=Path, help="also write the table to this Markdown file")
    parser.add_argument("--raw", type=Path, help="also write every run's microseconds to this JSON file (for A/B comparisons: the table rounds to 0.1 ms)")
    parser.add_argument("--template-ab", type=Path, metavar="MACOS_ZIP", help="compare the compiled benchmarks on another release's macOS template (before) with the pinned one (after)")
    parser.add_argument("--ab", type=Path, metavar="TOOLCHAIN", help="compare the benchmarks compiled by an earlier toolchain folder (before) with the current build (after)")
    parser.add_argument("--debugger", action="store_true", help="debug builds run with a debugger attached, as from the editor (no --write)")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.debugger and (args.write or args.ab or args.template_ab):
        parser.error("--debugger measures debug builds: not with --write, --ab or --template-ab")
    if args.self_test:
        self_test()
        return 0
    try:
        try:
            interpreted, compiled = release_runs(args.runs, args.template_ab and args.template_ab.resolve(), args.ab and args.ab.resolve(), args.debugger)
            if args.ab:
                shutil.rmtree(CODE_DIFF, ignore_errors=True)
                changed, others = changed_code(interpreted[0])
        finally:
            # Hundreds of MB, and nothing reuses them.
            shutil.rmtree(EXPORTS / "bench", ignore_errors=True)
            shutil.rmtree(RELEASE_WORK, ignore_errors=True)
        for name, (value, *_) in interpreted[0].items():
            if compiled[0].get(name, (None,))[0] != value:
                raise CheckFailed(f"{name}: compiled result {compiled[0].get(name)} differs from interpreted {value}")
    except CheckFailed as failure:
        print(f"FAIL {failure}")
        return 1
    if args.raw:
        args.raw.write_text(json.dumps({name: {"interpreted": [run[name][1] for run in interpreted], "compiled": [run[name][1] for run in compiled]}
                                        for name in interpreted[0]}, indent=1))
    if args.ab:
        print(f"{'':24} {'before':>11} {'after':>11}")
        print("\n".join(changes(interpreted, compiled, changed)))
        print(f"differences in {CODE_DIFF / 'diff'}")
        if others:
            print("changed, but called directly by no benchmark (perhaps through a callable or the engine):\n  " + "\n  ".join(others))
        return 0
    if args.template_ab:
        print(f"{'':24} {args.template_ab.parent.name:>11} {godot_version.full_version():>11}")
        print("\n".join(changes(interpreted, compiled)))
        return 0
    text = table(interpreted, compiled)
    print(text)
    for which, label in ((1, "settled"), (2, "first call")):
        ratios = [statistics.median(run[name][which] for run in interpreted) / statistics.median(run[name][which] for run in compiled)
                  for name in interpreted[0] if min(statistics.median(run[name][which] for run in side) for side in (interpreted, compiled)) >= 100]
        print(f"Geometric mean, {label}: {statistics.geometric_mean(ratios):.2f}×")
    if behind := slower(interpreted, compiled):
        print(f"FAIL compiled code is slower than the interpreter: {', '.join(behind)}")
        return 1
    if args.write:
        document = replace_table(args.write.read_text(), MARKER, text)
        args.write.write_text(stamp(document, MARKER, godot_version.full_version(), datetime.datetime.now().astimezone().strftime("%Y-%m-%d %H:%M %Z")))
    return 0


if __name__ == "__main__":
    sys.exit(main())
