#!/usr/bin/env python3
"""Every scene, resource and script of real projects, compiled against the interpreter.

corpus_check.py plays each project from its main scene; most of a real
project's scenes are never reached that way. Here each scene, resource and
script file of each project under CORPUS is opened in a run of its own by
tests/scenes/driver.gd: a scene is shown, its buttons, some keys and the
mouse are pressed, and the state of every node with a script is printed; a
script is instantiated and its functions that need no argument are called.

Each project is copied to build/corpus/scenes (the corpus itself is never
written to), its random numbers seeded, and exported for Linux arm64 in
debug and in release, compiled and interpreted, with the official
templates. Scripts that do not compile are left out of both, and listed: one
that GDNC refuses, not GDScript, fails the project. The exports run headless in a Docker container without a network
(real projects crash, and may write anywhere).

A file passes when the compiled run prints what an interpreted one does,
with the same errors. One that does not is run REPEATS times more each way,
as clocks, sound and threads differ from run to run: it fails when a line
is printed more often (or less often) in every compiled run than in every
interpreted one, when the compiled run fails where no interpreted one does,
or when only the compiled runs vary. A release export goes on after a
script error with whatever value it has, so a file whose debug runs report
script errors is compared in release too, but a difference there is only
listed, unless the compiled game crashes. A file on which Godot itself
crashes is set aside; "both crash" where the compiled game does too: look at
each in a release build, which should go on after an error.

Needs Docker. All of ../gdnc-corpus takes most of a day: run it before a
release, on what changed since at least; regress.py leaves it out. Results go to
build/corpus/scenes_results.txt.

Usage:
    python3 tools/scenes_check.py [CORPUS] [--only GLOB] [--leave-out GLOB] [--item REGEX] [--self-test]
"""

import argparse
import collections
import difflib
import os
import re
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import linux_check  # noqa: E402
from corpus_check import GDEXTENSION, LIBRARY, NOISE, PROBLEM, projects, run  # noqa: E402
from package_toolchain import package  # noqa: E402
from spike1_check import CLI, GDNC, GODOT, import_project  # noqa: E402
from test_targets import LINUX_PRESET, TEMPLATES  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
DEFAULT_CORPUS = REPO.parent / "gdnc-corpus"
DRIVER = REPO / "tests" / "scenes" / "driver.gd"
COPIES = REPO / "build" / "corpus" / "scenes"
RESULTS = REPO / "build" / "corpus" / "scenes_results.txt"
WORK = linux_check.WORK / "scenes"  # /w/scenes in the container; a folder per project.
KINDS = (".tscn", ".scn", ".tres", ".res", ".gd")
KINDS_OF_RUN = ("interpreted", "compiled")
REPEATS = 5
PROJECTS_AT_ONCE = 4  # Each has its own build cache (.godot/gdnc), so exports may overlap.
GAMES_PER_PROJECT = max(1, (os.cpu_count() or 2) // 3)
IMPORT_TIMEOUT_SECONDS = 900
BROKEN = re.compile(r"res://(.+?\.\w+)(?:::\S+)?:\d+: .*")  # An error of the compiler: a script's, or a scene's built-in one.
EXPORT_TIMEOUT_SECONDS = 1800

# One run of the project in the folder run.sh is in: BUILD KIND ITEM RUN, item
# a line number of items.txt. The driver
# stays a second after its work: Godot itself crashes in a game that quits
# just after a load on another thread. Of the errors only the messages are kept:
# with their backtraces, which differ in length, 10,000 of them met the limit.
RUNNER = """\
w=$(dirname "$0"); o=/out${w#/w}/out/$1.$2.$3.$4; h=/tmp/h/$(basename "$w")/$1.$2.$3.$4; mkdir -p $h; cd $h
GDNC_ITEM="$(sed -n "$(($3+1))p" $w/items.txt)" HOME=$h GDNC_LINGER=1 timeout 40 "$w/$1.$2/game" --headless --fixed-fps 60 >out 2>err; code=$?
head -c 12000000 out >$o.out; grep -aE '^[[:space:]]*[A-Z ]*(ERROR|WARNING):' err | head -c 12000000 >$o.err; echo $code >$o.code; cd /; rm -rf $h
"""

# Object, resource and instance IDs, addresses and the export's own folder.
IDS = re.compile(r"(#-?\d{6,}|(?<![\d.])\d{9,}(?!\d)|0x[0-9a-f]{6,}|/w/scenes/\w+/(?:debug|release)\.(?:interpreted|compiled))")
# What an export holds only when compiled, or says twice there: Godot reports
# a scene's missing resource once more for a script GDNC's loader loads.
OURS = re.compile(r"gdnc\.gdextension|libgdnc\.|ERROR: Error loading resource: ")

Run = collections.namedtuple("Run", "code lines problems")


def lines_of(stdout):
    return [IDS.sub("<id>", line) for line in stdout.splitlines() if line and not line.startswith("Godot Engine v") and not NOISE.search(line)]


def problems_of(stderr):
    """The problems reported, sorted: threads may report in any order."""
    return sorted(IDS.sub("<id>", line.strip()) for line in stderr.splitlines() if PROBLEM.match(line) and not NOISE.search(line) and not OURS.search(line))


def apart(interpreted, compiled):
    """The lines every compiled run has more often, or less often, than every interpreted run: [(line, counts, counts)]."""
    sides = [[collections.Counter(one) for one in runs] for runs in (interpreted, compiled)]
    found = []
    for line in dict.fromkeys(line for one in (*interpreted, *compiled) for line in one):
        a, c = ([one[line] for one in side] for side in sides)
        if max(a) < min(c) or max(c) < min(a):
            found.append((line, a, c))
    return found


def verdict(interpreted, compiled):
    """(status, detail lines) of a file's runs: "same", "set aside", "both crash", "varies" or "DIFF"."""
    codes = [f"exit codes interpreted {[one.code for one in interpreted]}, compiled {[one.code for one in compiled]}"]
    good, good_compiled = ([one for one in runs if not one.code] for runs in (interpreted, compiled))
    if len(good) * 2 <= len(interpreted):
        return "both crash" if any(one.code for one in compiled) else "set aside", codes
    # Godot itself hangs now and then loading on another thread: a run that
    # fails counts against the compiled game only if no interpreted one does.
    if len(good_compiled) < len(compiled) and (len(good) == len(interpreted) or not good_compiled):
        return "DIFF", codes + next(one for one in compiled if one.code).problems[:4]
    interpreted, compiled = good, good_compiled
    if all(one == interpreted[0] for one in (*interpreted, *compiled)):
        return "same", []
    if all(one == interpreted[0] for one in interpreted):
        # Nothing varies interpreted: the compiled runs must print just that, in that order.
        other = next(one for one in compiled if one != interpreted[0])
        differing = sum(one != interpreted[0] for one in compiled)
        changed = [line for a, b in ((interpreted[0].lines, other.lines), (interpreted[0].problems, other.problems))
                   for line in list(difflib.unified_diff(a, b, "interpreted", "compiled", n=0, lineterm=""))[2:]]
        return "DIFF", [f"{differing} of {len(compiled)} compiled runs differ, no interpreted one does", *changed]
    found = apart([one.lines + one.problems for one in interpreted], [one.lines + one.problems for one in compiled])
    if found:
        return "DIFF", [f"interpreted {a}, compiled {c} times: {line}" for line, a, c in found]
    return "varies", []


def after_error(status, interpreted, compiled):
    """The verdict ``status`` of a release build's file whose debug runs report script errors."""
    crashed = any(one.code for one in compiled) and (all(one.code for one in compiled) or not any(one.code for one in interpreted))
    return "differs after a script error" if status == "DIFF" and not crashed else status


def seed_everything(copy):
    """The same dice in every run of the project ``copy``."""
    (copy / "gdnc_rng.gd").write_text("class_name GdncRng\n\nstatic func make() -> RandomNumberGenerator:\n\tvar made: RandomNumberGenerator = RandomNumberGenerator.new()\n\tmade.seed = 5\n\treturn made\n", encoding="utf-8")
    (copy / "gdnc_seed.gd").write_text("extends Node\n\nfunc _init() -> void:\n\tseed(5)\n", encoding="utf-8")
    for script in copy.rglob("*.gd"):
        if script.name == "gdnc_rng.gd" or not script.is_file():  # netfox has a folder trimsock.gd
            continue
        old = script.read_text(encoding="utf-8", errors="surrogateescape")
        new = old.replace("RandomNumberGenerator.new()", "GdncRng.make()").replace(".randomize()", ".set_seed(5)")
        new = re.sub(r"(?<![\w.])randomize\(\)", "seed(5)", new)
        if new != old:
            script.write_text(new, encoding="utf-8", errors="surrogateescape")


def runs_on_linux(extension, project):
    """Whether the .gdextension file ``extension`` of ``project`` has its library for Linux arm64."""
    listed = re.findall(r'^linux([\w.]*)\s*=\s*"(.+?)"', extension.read_text(encoding="utf-8", errors="replace"), re.M)
    return any((project / library[6:] if library.startswith("res://") else extension.parent / library).exists()
               for tags, library in listed if not re.search("x86|rv64|arm32|ppc|loong", tags))


def prepare(source, copy):
    """Copy the project ``source``, with the driver as its main scene; return its files to open."""
    shutil.rmtree(copy, ignore_errors=True)
    shutil.copytree(source, copy, ignore=shutil.ignore_patterns(".godot", ".git", "export_presets.cfg"))
    ignored = [mark.parent for mark in copy.rglob(".gdignore")]
    items = sorted("res://" + file.relative_to(copy).as_posix() for file in copy.rglob("*")
                   if file.suffix in KINDS and file.is_file() and not any(file.is_relative_to(folder) for folder in ignored))
    seed_everything(copy)
    # Godot copies no library at all, GDNC's neither, after the first one it does not find.
    for extension in copy.rglob("*.gdextension"):
        if not runs_on_linux(extension, copy):
            extension.unlink()
    (copy / "bin").mkdir(exist_ok=True)
    shutil.copy2(GDEXTENSION, copy / "bin" / "gdnc.gdextension")
    shutil.copy2(REPO / "bridge" / LIBRARY, copy / "bin")
    shutil.copy2(DRIVER, copy / "gdnc_scenes.gd")
    (copy / "gdnc_scenes.tscn").write_text('[gd_scene load_steps=2 format=3]\n\n[ext_resource type="Script" path="res://gdnc_scenes.gd" id="1"]\n\n'
                                           '[node name="GdncScenes" type="Node"]\nscript = ExtResource("1")\n', encoding="utf-8")
    settings = copy / "project.godot"
    # Warnings as errors would fail the driver's scripts; phase3_check.py has them.
    text = re.sub(r"^gdscript/warnings/[^=]*=(\{.*?^\}|.*?)\n", "", settings.read_text(encoding="utf-8"), flags=re.M | re.S)
    for name in ("run/main_scene", "config/icon", "settings/stdout/verbose_stdout"):
        text = re.sub(rf"^{re.escape(name)}(\.\w+)?=.*\n", "", text, flags=re.M)
    for section, line in (("[application]", 'run/main_scene="res://gdnc_scenes.tscn"'), ("[autoload]", 'GdncSeed="*res://gdnc_seed.gd"')):
        text = text.replace(section + "\n", f"{section}\n\n{line}\n", 1) if section + "\n" in text else f"{text}\n{section}\n\n{line}\n"
    settings.write_text(text, encoding="utf-8")
    presets = []
    for build in ("debug", "release"):
        for kind in KINDS_OF_RUN:
            preset = LINUX_PRESET.format(index=len(presets), name=f"{build}.{kind}", features="", arch="arm64", template=TEMPLATES / f"linux_{build}.arm64")
            # As a new preset has them: scripts as binary tokens, every file but the library a player gets.
            preset = preset.replace("script_export_mode=0\n", "").replace("*.so,gdnc_test_addon/*", "")
            presets.append(preset.replace("compile_scripts=false", f"compile_scripts={'true' if kind == 'compiled' else 'false'}"))
    (copy / "export_presets.cfg").write_text("".join(presets), encoding="utf-8")
    return items


def leave_out_broken(copy, work):
    """Delete from ``copy`` the scripts that do not compile, each with its error, until all do; return the errors.

    A real project has some: a test broken on purpose, code for an add-on or a C# class that is not there. Any of
    them fails a compiled export (docs/exporting.md). GDNC's own errors ("gdnc:") count once nothing else fails:
    a script whose base does not compile gets them too."""
    errors = []
    while True:
        done = run([GDNC, "--headless", "--path", str(copy), "--script", str(CLI), "--", "emit-all", str(work / "emit")], EXPORT_TIMEOUT_SECONDS)
        found = done and [match for match in map(BROKEN.match, (done.stdout + done.stderr).splitlines()) if match and (copy / match[1]).exists()]
        if not found:
            return errors
        found = [match for match in found if "gdnc:" not in match[0]] or found
        errors += [match[0] for match in found]
        for match in found:
            (copy / match[1]).unlink(missing_ok=True)


def export(copy, work, build, toolchain):
    """Export ``copy`` both ways into ``work``; the reason if one failed, else None."""
    for kind in reversed(KINDS_OF_RUN):  # The compiled export makes the library both ship.
        game = work / f"{build}.{kind}" / "game"
        game.parent.mkdir(parents=True)
        done = run([GODOT, "--headless", "--path", str(copy), f"--export-{build}", f"{build}.{kind}", str(game)], EXPORT_TIMEOUT_SECONDS, dict(os.environ, GDNC_TOOLCHAIN=str(toolchain)))
        if done is None:
            return f"the {build} {kind} export timed out"
        # Godot fails an export that lacks a file (an add-on's library for Linux), and writes it all the same.
        if not game.with_suffix(".pck").exists() or "GDNC: export failed" in done.stdout + done.stderr:
            output = [line.strip() for line in (done.stdout + done.stderr).splitlines() if not NOISE.search(line)]
            reasons = [line for line in output if "Parse Error" in line] or [line for line in output if "gdnc:" in line or "ERROR" in line]
            return f"the {build} {kind} export failed (exit code {done.returncode}): {(reasons or ['no error printed'])[0]}"
    return None


def play(container, work, jobs):
    """Run ``jobs`` of the project in ``work`` ([(build, kind, item number, run number)]) in the container; their results by job."""
    (work / "jobs.txt").write_text("".join(" ".join(map(str, job)) + "\n" for job in jobs))
    played = subprocess.run(["docker", "exec", container, "sh", "-c", f"cd /w/scenes/{work.name} && xargs -P {GAMES_PER_PROJECT} -L 1 sh $PWD/run.sh < jobs.txt"], capture_output=True)
    results = {}
    for job in jobs:
        base = work / "out" / ".".join(map(str, job))
        # A missing result is the check's own fault, never a pass.
        if not Path(f"{base}.code").exists():
            free = shutil.disk_usage(work).free >> 20
            raise RuntimeError(f"no result of {base.name}: exit code {played.returncode}, {free} MB of disk free: {played.stderr[-500:].decode(errors='replace')}")
        stdout, stderr, code = (Path(f"{base}.{part}").read_text(encoding="utf-8", errors="replace") for part in ("out", "err", "code"))
        results[job] = Run(int(code), lines_of(stdout), problems_of(stderr))
    return results


def compare_build(container, work, build, items, unsure):
    """Play every item in ``build``: ({status: count}, report lines, items with script errors).

    A difference in one of the items ``unsure`` is listed, and is no failure, unless it is a crash.
    """
    bridge = subprocess.run(["docker", "exec", container, "sh", "-c", f"cd /tmp && HOME=/tmp GDNC_ITEM=res://none timeout 40 /w/scenes/{work.name}/{build}.compiled/game --headless --verbose 2>&1"], capture_output=True)
    if b"GDNC: bridge active" not in bridge.stdout:
        return collections.Counter(DIFF=1), [f"DIFF {build}: the bridge did not activate"], set()
    first = [("interpreted", 0), ("compiled", 0)]
    results = play(container, work, [(build, kind, i, n) for i in range(len(items)) for kind, n in first])
    again = [i for i in range(len(items)) if results[(build, "interpreted", i, 0)] != results[(build, "compiled", i, 0)] or results[(build, "interpreted", i, 0)].code]
    results |= play(container, work, [(build, kind, i, n) for i in again for kind in KINDS_OF_RUN for n in range(1, REPEATS + 1)])
    counts, report, failing = collections.Counter(), [], set()
    for i, item in enumerate(items):
        interpreted, compiled = ([results[(build, kind, i, n)] for n in range(REPEATS + 1 if i in again else 1)] for kind in KINDS_OF_RUN)
        if any("SCRIPT ERROR" in line for one in (*interpreted, *compiled) for line in one.problems):
            failing.add(item)
        status, detail = verdict(interpreted, compiled)
        if item in unsure:
            status = after_error(status, interpreted, compiled)
        counts[status] += 1
        if status not in ("same", "varies"):
            report.append(f"{status} {build} {item}")
            report += ["    " + line[:300] for line in detail[:20]]
    return counts, report, failing


def check(source, name, toolchain, container, wanted):
    """(status, report lines) of one project."""
    copy = COPIES / re.sub(r"\W+", "_", name)
    work = WORK / copy.name
    shutil.rmtree(work, ignore_errors=True)
    try:
        items = [item for item in prepare(source, copy) if not wanted or re.search(wanted, item)]
        # Twice: the first makes the class cache the second imports the resources with.
        import_project(copy, timeout=IMPORT_TIMEOUT_SECONDS)
        import_project(copy, timeout=IMPORT_TIMEOUT_SECONDS)
        broken = leave_out_broken(copy, work)
        if broken:
            import_project(copy, timeout=IMPORT_TIMEOUT_SECONDS)
        items = [item for item in items if (copy / item.removeprefix("res://")).exists()]
        refused = [error for error in broken if "gdnc:" in error]  # By GDNC, not by GDScript.
        for build in ("debug", "release"):
            failure = export(copy, work, build, toolchain)
            if failure:
                return "FAIL", [failure, *broken]
        shutil.rmtree(copy)  # Gigabytes, and the comparison takes long.
        (work / "out").mkdir()
        (work / "items.txt").write_text("\n".join(items) + "\n", encoding="utf-8")
        (work / "run.sh").write_text(RUNNER)
        debug, report, failing = compare_build(container, work, "debug", items, set())
        release, more, _ = compare_build(container, work, "release", items, failing)
        summary = [f"{len(items)} files; debug {dict(debug)}; release {dict(release)}"]
        summary += [f"does not compile, left out: {error}" for error in broken]
        compared = debug["same"] + debug["varies"] + release["same"] + release["varies"]
        if not compared:
            summary.insert(0, "nothing was compared")
        return ("FAIL" if refused or debug["DIFF"] or release["DIFF"] or not compared else "PASS"), summary + report + more
    finally:
        shutil.rmtree(copy, ignore_errors=True)
        shutil.rmtree(work, ignore_errors=True)


def self_test():
    def one(*lines, code=0, problems=()):
        return Run(code, list(lines), list(problems))
    a, b = one("x", "y"), one("y", "x")
    assert verdict([a], [a])[0] == "same"
    assert verdict([a, a], [b, b])[0] == "DIFF"  # The order counts where nothing varies.
    assert verdict([a, a], [a, b])[0] == "DIFF"  # Only the compiled runs vary.
    assert verdict([a, b], [b, a])[0] == "varies"
    assert verdict([one("t=1"), one("t=2")], [one("t=3"), one("t=4")])[0] == "varies"  # A clock.
    assert verdict([one("t=1", "[1, 2]"), one("t=2", "[1, 2]")], [one("t=3", "[]"), one("t=4", "[]")])[0] == "DIFF"  # A wrong value beside a clock.
    assert verdict([one("t=1"), one("t=2")], [one("t=3", problems=["ERROR: e"]), one("t=4", problems=["ERROR: e"])])[0] == "DIFF"
    assert verdict([a, a], [a, one(code=139)])[0] == "DIFF"  # One crash is enough.
    assert verdict([one(code=134)], [a])[0] == "set aside"
    assert after_error("DIFF", [a, a], [b, b]) == "differs after a script error"
    assert after_error("DIFF", [a, a], [a, one(code=139)]) == "DIFF"  # A crash is a failure, whatever came before it.
    assert after_error("DIFF", [a, one(code=139)], [one(code=139)] * 2) == "DIFF"  # Always, where Godot's crashes now and then.
    assert after_error("same", [a], [a]) == "same"
    assert verdict([one(code=134)], [one(code=139)])[0] == "both crash"
    hung = one("x", code=124)
    assert verdict([a, a, hung], [a, hung, a])[0] == "same"  # Godot's own rare hang.
    assert verdict([a, a, hung], [b, hung, b])[0] == "DIFF"
    assert verdict([a, a, hung], [hung, hung, hung])[0] == "DIFF"
    assert lines_of("Godot Engine v4\n<Node#123456789012>\n0.123456789012\n") == ["<Node<id>>", "0.123456789012"]
    print("PASS self-test")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("corpus", nargs="?", type=Path, default=DEFAULT_CORPUS)
    parser.add_argument("--only", help="only projects whose path in the corpus matches this glob (several: separated by ';')")
    parser.add_argument("--leave-out", metavar="GLOB", help="not projects whose path matches this glob (several: separated by ';')")
    parser.add_argument("--item", metavar="REGEX", help="only files whose res:// path matches")
    parser.add_argument("--self-test", action="store_true", help="test the comparison itself, without Docker")
    args = parser.parse_args()
    self_test()
    if args.self_test:
        return 0
    corpus = args.corpus.resolve()
    if not corpus.is_dir():
        print(f"{corpus} not found: pass a folder of Godot projects")
        return 1
    found, _ = projects(corpus, args.only, args.leave_out)
    if not found:
        print("no project matches")
        return 1
    toolchain = package(link_zig=True, targets=["linux-arm64"])
    linux_check.WORK.mkdir(parents=True, exist_ok=True)
    RESULTS.parent.mkdir(parents=True, exist_ok=True)
    container = subprocess.run(["docker", "run", "-d", "--rm", "--init", "--network", "none", "--platform", "linux/arm64", "-v", f"{linux_check.WORK}:/w:ro", "-v", f"{linux_check.WORK}:/out",  # Read-only: a project's script may rewrite the files beside the game.
                                linux_check.IMAGES[-1], "sleep", "infinity"], capture_output=True, text=True, check=True).stdout.strip()
    def timed(name):
        started = time.monotonic()
        try:
            status, report = check(corpus / name, name, toolchain, container, args.item)
        except Exception as error:  # One project's trouble must not hide the others' results.
            status, report = "FAIL", [f"{type(error).__name__}: {str(error)[:600]}"]
        return status, f"{status} {name} ({time.monotonic() - started:.0f} s): " + "\n    ".join(report)

    counts = collections.Counter()
    try:
        with open(RESULTS, "w", encoding="utf-8") as results, ThreadPoolExecutor(max_workers=PROJECTS_AT_ONCE) as pool:
            for done in as_completed([pool.submit(timed, name) for name in found]):
                status, text = done.result()
                counts[status] += 1
                print(text, flush=True)
                results.write(text + "\n")
                results.flush()
    finally:
        subprocess.run(["docker", "rm", "-f", container], capture_output=True)
    print(" / ".join(f"{status.lower()} {count}" for status, count in sorted(counts.items())) + f" of {len(found)}")
    return 1 if counts["FAIL"] else 0


if __name__ == "__main__":
    sys.exit(main())
