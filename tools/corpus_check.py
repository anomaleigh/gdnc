#!/usr/bin/env python3
"""Godot's demo projects (or any folder of projects), compiled and run against the interpreter.

Each project under CORPUS (a folder holding a project.godot) is copied to
build/corpus/ (the corpus itself is never written to), given the bridge
(bin/gdnc.gdextension and a library built by the packaged toolchain's
`gdnc build`, as a user's project gets it), imported, and run headless for
a fixed number of frames (at a fixed frame time) twice: interpreted, then
compiled (GDNC_RUN_COMPILED=1, as the editor's Run Compiled asks: a game
that checks its own arguments would reject `-- --gdnc`).
A project passes when both runs print the same lines and report the same
script errors, errors and warnings. Projects in C# are skipped; projects
GDNC rejects or cannot build are listed with the compiler's first error.

With --release each project is exported as a release twice, compiled and
interpreted, and the two apps are run and compared instead: what players
get, with the direct calls and vectorised loops only release builds have.

With --build-only each project is compiled and not run, and one GDNC
rejects is a failure too: for a folder of real projects that all compile,
as regress.py's corpus_builds step does with everything in ../gdnc-corpus
but the demo projects.

The default CORPUS is a clone of godot-demo-projects next to this
repository (../gdnc-corpus/godot-demo-projects). Results go to
build/corpus/results.txt; the copy of a project that passed is deleted,
of one that did not, kept for a look.

Usage:
    python3 tools/corpus_check.py [CORPUS] [--only GLOB] [--leave-out GLOB] [--build-only | --release] [--frames N] [--jobs N]
"""

import argparse
import fnmatch
import os
import re
import shutil
import subprocess
import sys
import threading
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from package_toolchain import package  # noqa: E402
from real_projects_check import expect_sources  # noqa: E402
from spike1_check import EXPORTS, GODOT, app_binary, game_lines, import_project  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
DEFAULT_CORPUS = REPO.parent / "gdnc-corpus" / "godot-demo-projects"
WORK = REPO / "build" / "corpus"
# Lines a run may print whatever the build, as in real_projects_check.py:
# leaks at exit (which a game still busy at its last frame leaves different
# from run to run: ragdoll_physics, 24 to 40 interpreted), and Jolt running
# out of physics jobs while several games play at once.
NOISE = re.compile(r"leaked at exit|still in use at exit|were leaked|run with `?--verbose`? for details|Jolt Physics job system exceeded")
GDEXTENSION = REPO / "tests" / "bench" / "bin" / "gdnc.gdextension"
LIBRARY = "bin/libgdnc.macos.template_debug.dylib"
RUN_TIMEOUT_SECONDS = 120
BUILD_TIMEOUT_SECONDS = 1800
PRESET = """\
[preset.{index}]

name="{name}"
platform="macOS"
runnable=true
export_filter="all_resources"
include_filter="*.json,*.txt,*.csv"
exclude_filter=""
export_path=""

[preset.{index}.options]

binary_format/architecture="arm64"
application/bundle_identifier="org.gdnc.corpus"
codesign/codesign=1
notarization/notarization=0
gdnc/compile_scripts={compile}

"""

# Demos not exported with --release, as nothing there can be compared (debug
# runs compare them in full). The two crashes would also open macOS's crash dialog.
RELEASE_SET_ASIDE = {
    "audio/text_to_speech": "calls a method on null, which Godot's release interpreter does not report and compiled code does",
    "compute/texture": "Godot's release interpreter crashes calling an engine method on null (no rendering device headless)",
    "networking/webrtc_minimal": "Godot's release interpreter crashes calling an engine method on null (no WebRTC extension)",
}

# A problem the engine or a script reports, with its location when it has one.
PROBLEM = re.compile(r"^\s*(SCRIPT ERROR|ERROR|WARNING|USER ERROR|USER WARNING|USER SCRIPT ERROR):")
LOCATION = re.compile(r"(res://[^\s:()]+):(\d+)")


def matches(relative, globs):
    return any(fnmatch.fnmatch(relative, pattern) for pattern in globs.split(";"))


def projects(corpus, only, leave_out=None):
    """The project folders under ``corpus`` (relative paths, sorted), C# ones apart."""
    found, skipped, roots = [], [], []
    for project_file in sorted(corpus.rglob("project.godot"), key=lambda f: (len(f.parts), f)):  # outer projects first
        folder = project_file.parent
        # A project inside another (a backup the outer one hides with .gdignore) is part of the outer one's copy.
        if any(folder.is_relative_to(root) for root in roots):
            continue
        roots.append(folder)
        relative = folder.relative_to(corpus).as_posix()
        if (only and not matches(relative, only)) or (leave_out and matches(relative, leave_out)):
            continue
        if any(folder.rglob("*.cs")) or "dotnet/" in project_file.read_text(errors="replace"):
            skipped.append(relative)
        else:
            found.append(relative)
    return sorted(found), sorted(skipped)


def problems(stderr):
    """The problems in ``stderr``, each as its message and the res:// location after it, sorted.

    Godot prints a problem's message, then `at: function (res://x.gd:5)`
    or an engine source location on the next line. Only locations in the
    project are compared: the compiled build's engine-side frames differ.
    The order is not compared, as threads may report in either; NOISE is
    left out.
    """
    found = []
    lines = stderr.splitlines()
    for i, line in enumerate(lines):
        if not PROBLEM.match(line) or NOISE.search(line):
            continue
        location = LOCATION.search(line) or (LOCATION.search(lines[i + 1]) if i + 1 < len(lines) else None)
        found.append((line.strip(), location.group(0) if location else ""))
    return sorted(found)


COMPILED = dict(os.environ, GDNC_RUN_COMPILED="1")


def run(command, timeout, env=None, cwd=None):
    try:
        return subprocess.run(command, capture_output=True, text=True, timeout=timeout, env=env, cwd=cwd)
    except subprocess.TimeoutExpired:
        return None


EXPORTING = threading.Lock()  # One export at a time, whatever --jobs.


def exports_of(relative):
    """Where a project's release exports go."""
    return EXPORTS / "corpus" / re.sub(r"\W+", "_", relative)


def export_releases(project, relative, toolchain):
    """Export ``project`` as a release, interpreted and compiled; ({preset: app}, the editor's output if one failed)."""
    # An arm64 macOS export needs ETC2/ASTC textures; an export leaves out
    # override.cfg, so what check() sets there goes into the project.
    settings = project / "project.godot"
    text = re.sub(r"^settings/stdout/verbose_stdout=.*\n", "", settings.read_text(), flags=re.M)
    text = re.sub(r"^textures/vram_compression/import_etc2_astc=.*\n", "", text, flags=re.M)
    # A few demos name their icon by an ID no file has, and Godot exports no app without its icon.
    text = re.sub(r"^config/icon=\"uid://.*\n", "", text, flags=re.M)
    setting = "[rendering]\n\ntextures/vram_compression/import_etc2_astc=true\n"
    settings.write_text(text.replace("[rendering]\n", setting, 1) if "\n[rendering]\n" in text else text + "\n" + setting)
    (project / "export_presets.cfg").write_text("".join(PRESET.format(index=i, name=name, compile=compile)
                                                        for i, (name, compile) in enumerate((("Interpreted", "false"), ("Compiled", "true")))))
    out = exports_of(relative)
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    apps = {}
    for name in ("Compiled", "Interpreted"):  # The compiled export makes the library both ship.
        app = out / f"{name}.app"
        with EXPORTING:
            exported = run([GODOT, "--headless", "--path", str(project), "--export-release", name, str(app)], BUILD_TIMEOUT_SECONDS, dict(os.environ, GDNC_TOOLCHAIN=str(toolchain)))
        if exported is None or exported.returncode != 0 or not app.exists():
            return None, f"the {name.lower()} export failed: " + ("timed out" if exported is None else next((line.strip() for line in exported.stderr.splitlines() if "ERROR" in line), f"exit code {exported.returncode}"))
        apps[name] = app
    if any(project.rglob("*.gd")):  # A few demos have no script.
        expect_sources(next(apps["Interpreted"].glob("Contents/Resources/*.pck")))
    return apps, ""


def check(corpus, relative, toolchain, frames, release=False):
    """(status, detail) for one project; ``frames`` 0 builds it only."""
    if release and corpus == DEFAULT_CORPUS and relative in RELEASE_SET_ASIDE:
        return "SKIP", RELEASE_SET_ASIDE[relative] + " (set aside with --release)"
    source = corpus / relative
    project = WORK / relative
    shutil.rmtree(project, ignore_errors=True)
    shutil.copytree(source, project, ignore=shutil.ignore_patterns(".godot", ".git"))
    (project / "bin").mkdir(exist_ok=True)
    shutil.copy2(GDEXTENSION, project / "bin" / "gdnc.gdextension")
    # Without the engine's verbose log, which some projects turn on: it
    # traces resource loading, which differs as compiled scripts load
    # through GDNC's loader.
    (project / "override.cfg").write_text("[debug]\n\nsettings/stdout/verbose_stdout=false\n")

    import_project(project, timeout=600)
    gdnc = toolchain / "gdnc"
    built = run([str(gdnc), "--headless", "--path", str(project), "--script", str(toolchain / "gdnc_cli.gd"), "--",
                 "build", "--toolchain", str(toolchain), "--target", "macos-arm64", "--config", "template_debug",
                 str(project / LIBRARY)], BUILD_TIMEOUT_SECONDS)
    if built is None:
        return "BUILD-FAIL", "gdnc build timed out"
    if built.returncode != 0 or not (project / LIBRARY).exists():
        output = (built.stdout + built.stderr).splitlines()
        bugs = [line.strip() for line in output if "GDNC bug" in line]
        if bugs:
            return "BUILD-FAIL", bugs[0]
        # A script that does not parse (written for another Godot version,
        # or using a platform's plugin) cannot run interpreted either.
        parse_errors = [line.strip() for line in output if "Parse Error" in line]
        if parse_errors:
            return "SKIP", f"does not parse, interpreted either: {parse_errors[0]}"
        compiler = [line.strip() for line in output if "gdnc:" in line]
        reason = (compiler or [f"exit code {built.returncode}"])[0]
        return ("UNSUPPORTED" if "gdnc: unsupported" in reason or "gdnc: rejected" in reason else "BUILD-FAIL"), reason
    if not frames:
        return "PASS", ""
    # Again, now that the library exists, so the extension is registered.
    import_project(project, timeout=600)

    # A fixed frame time, so a game's state after `frames` frames does not
    # depend on how fast the machine runs it (several run at once).
    options = ["--headless", "--fixed-fps", "60", "--quit-after", str(frames)]
    if release:
        apps, failure = export_releases(project, relative, toolchain)
        if apps is None:
            return "BUILD-FAIL", failure
        # Run in the exports folder: a game started elsewhere may look in a protected one.
        interpreted, compiled = (run([str(app_binary(apps[name])), *options], RUN_TIMEOUT_SECONDS, cwd=EXPORTS) for name in ("Interpreted", "Compiled"))
        probe = [str(app_binary(apps["Compiled"]))]
    else:
        play = [GODOT, "--path", str(project), *options]
        interpreted = run(play, RUN_TIMEOUT_SECONDS)
        compiled = run(play, RUN_TIMEOUT_SECONDS, COMPILED)
        probe = [GODOT, "--path", str(project)]
    if interpreted is None:
        return "SKIP", "the interpreted run timed out"
    if "no main scene defined" in interpreted.stderr:
        return "SKIP", "no main scene: nothing to run (an add-on)"
    # Scripts the interpreter fails to load at run time (a preload it
    # cannot resolve): there is no reference to compare with.
    if "SCRIPT ERROR: Parse Error" in interpreted.stderr:
        return "SKIP", "does not load interpreted either: " + next(line.strip() for line in interpreted.stderr.splitlines() if "Parse Error" in line)
    if compiled is None:
        return "DIFF", "the compiled run timed out"
    if compiled.returncode < 0:
        return "DIFF", f"the compiled run crashed (signal {-compiled.returncode})"
    if "GDNC: no compiled script" in compiled.stderr:
        return "DIFF", "a script was not compiled"
    if "this is a GDNC bug" in compiled.stderr:
        return "DIFF", "GDNC reported a bug"
    if "GDNC: bridge active" not in run_verbose_probe(probe):
        return "DIFF", "the bridge did not activate"
    if played_lines(interpreted.stdout) != played_lines(compiled.stdout):
        return "DIFF", first_difference(played_lines(interpreted.stdout), played_lines(compiled.stdout))
    if problems(interpreted.stderr) != problems(compiled.stderr):
        return "DIFF", first_difference([" ".join(p) for p in problems(interpreted.stderr)], [" ".join(p) for p in problems(compiled.stderr)])
    if compiled.returncode != interpreted.returncode:
        return "DIFF", f"exit code {compiled.returncode}, interpreted {interpreted.returncode}"
    return "PASS", ""


def check_and_clean(corpus, relative, toolchain, frames, release=False):
    """check(), then delete the project's copy (its import cache and library are large) unless it differs or failed to build, for a look."""
    try:
        status, detail = check(corpus, relative, toolchain, frames, release)
    finally:
        shutil.rmtree(exports_of(relative), ignore_errors=True)
    if status in ("PASS", "SKIP", "UNSUPPORTED"):
        shutil.rmtree(WORK / relative, ignore_errors=True)
        for parent in (WORK / relative).parents:  # Its category folder (2d/...), once empty.
            if parent == WORK:
                break
            try:
                parent.rmdir()
            except OSError:  # Not empty (or another job removed it): done.
                break
    return status, detail


def run_verbose_probe(command):
    """The verbose output of a one-frame compiled run of ``command``, which says whether the bridge activated."""
    probe = run([*command, "--headless", "--verbose", "--quit-after", "1"], RUN_TIMEOUT_SECONDS, COMPILED, cwd=EXPORTS)
    return "" if probe is None else probe.stdout + probe.stderr


# A duration a game prints (how long it took to load), which differs from run
# to run whatever the build: compared as <time>.
DURATION = re.compile(r"\b\d+(\.\d+)?\s?(ms|msec|usec|µs|us|s|seconds)\b")


def played_lines(stdout):
    """game_lines() without NOISE, durations masked."""
    return [DURATION.sub("<time>", line) for line in game_lines(stdout) if not NOISE.search(line)]


def first_difference(interpreted, compiled):
    for i, (a, b) in enumerate(zip(interpreted, compiled)):
        if a != b:
            return f"line {i + 1}: interpreted {a!r}, compiled {b!r}"
    if len(interpreted) != len(compiled):
        extra = interpreted[len(compiled)] if len(interpreted) > len(compiled) else compiled[len(interpreted)]
        return f"{len(interpreted)} lines interpreted, {len(compiled)} compiled; first extra: {extra!r}"
    return "differs"


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("corpus", nargs="?", type=Path, default=DEFAULT_CORPUS)
    parser.add_argument("--only", help="only projects whose path in the corpus matches this glob, e.g. '2d/*' (several: separated by ';')")
    parser.add_argument("--leave-out", metavar="GLOB", help="not projects whose path matches this glob (several: separated by ';')")
    parser.add_argument("--frames", type=int, default=300)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--build-only", action="store_true", help="compile each project, without running it")
    mode.add_argument("--release", action="store_true", help="export each project as a release, and compare the apps")
    parser.add_argument("--jobs", type=int, default=3)
    args = parser.parse_args()
    corpus = args.corpus.resolve()
    if not corpus.is_dir():
        print(f"{corpus} not found: clone https://github.com/godotengine/godot-demo-projects there, or pass another folder")
        return 1

    found, skipped = projects(corpus, args.only, args.leave_out)
    toolchain = package(link_zig=True, targets=["macos-arm64"])
    WORK.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        results = dict(zip(found, pool.map(lambda relative: check_and_clean(corpus, relative, toolchain, 0 if args.build_only else args.frames, args.release), found)))

    lines = [f"SKIP {relative} — C#" for relative in skipped]
    lines += [f"{status} {relative}" + (f" — {detail}" if detail else "") for relative, (status, detail) in results.items()]
    (WORK / "results.txt").write_text("\n".join(sorted(lines, key=lambda line: line.split(" ", 1)[1])) + "\n")
    for line in lines:
        if not line.startswith("PASS"):
            print(line)
    counts = {}
    for status, _ in results.values():
        counts[status] = counts.get(status, 0) + 1
    print(" / ".join(f"{status.lower()} {count}" for status, count in sorted(counts.items())) + f" / skip (C#) {len(skipped)} of {len(found) + len(skipped)}")
    failures = ["DIFF", "BUILD-FAIL"] + (["UNSUPPORTED"] if args.build_only else [])
    return 1 if any(counts.get(status) for status in failures) else 0


if __name__ == "__main__":
    sys.exit(main())
