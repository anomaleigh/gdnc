#!/usr/bin/env python3
"""Release exports of the real projects, played and timed, compiled and interpreted.

The real projects are copies in ../gdnc-testbeds/ (never the originals). Each
is exported twice through its own macOS preset, as a release: compiled by
GDNC, and interpreted (the preset's `gdnc/compile_scripts` turned off for
that export). Both exports are then played with the game's own scripted
modes, headless:

- monsters: the app hosts a short match as the Haunt while a second copy
  joins as a hunter; the match must reach its results on both;
- battle-board: a computer-against-computer match, Hard against Hard
  (`--bench-demo`, which the copy adds: the game starts its demo only from
  the menu).

Each play must report the same errors and warnings in both builds (the games
leak a little at exit, interpreted too), and battle-board's seeded balance
run the same results. Then the benchmark alternates compiled and interpreted
runs and compares medians; compiled must not be slower in any measure:

- monsters: the host's process time during a match (`--auto-cpu`, in the
  same house with `--auto-seed`; the copy's autopilot allows both flags in
  release builds). Godot's TIME_PROCESS is the slowest frame of each
  second, so this follows spikes and is noisy;
- battle-board: tools/balance.gd's seeded computer-against-computer
  matches (no scenes, as the board AI's search in a match runs on a worker
  thread, so frame times do not show it), whole and inside the board AI,
  the fight AI and the fight simulation (game/debug/bench_timers.gd). The
  copy adds `--bench-balance`, as an export has no tools/ and takes no
  `-s` script.

Usage:
    python3 tools/real_projects_check.py [--runs N] [--only monsters|battle-board]
"""

import argparse
import os
import re
import statistics
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from package_toolchain import package  # noqa: E402
from spike1_check import EXPORTS, CheckFailed, app_binary, expect_no_sources, export, remove_exports  # noqa: E402

TESTBEDS = Path(__file__).resolve().parent.parent.parent / "gdnc-testbeds"
PORT = 24711  # away from the games' own ports, so a running game is not joined
HOST_START_SECONDS = 6
BALANCE_MATCHES = 10
# Lines a run may print whatever the build: the games' leaks at exit.
EXIT_NOISE = re.compile(r"leaked at exit|still in use at exit|were leaked|run with `?--verbose`? for details")


def problems(log):
    """The errors and warnings in ``log``, without the leaks at exit."""
    return sorted({line.strip() for line in log.splitlines()
                   if re.search(r"ERROR|WARNING", line) and not EXIT_NOISE.search(line)})


def play(commands, timeout):
    """Run ``commands`` side by side (each a list) from EXPORTS; return their outputs, in order.

    With two, the second (the client) starts HOST_START_SECONDS after the first (the host).
    """
    with tempfile.TemporaryDirectory() as folder:
        logs = [Path(folder) / f"{i}.log" for i in range(len(commands))]
        processes = []
        try:
            for i, (command, log) in enumerate(zip(commands, logs)):
                with log.open("w") as out:
                    processes.append(subprocess.Popen(command, cwd=EXPORTS, stdout=out, stderr=subprocess.STDOUT))
                if i == 0 and len(commands) > 1:
                    # A release build flushes its output only at exit, so the host's readiness cannot be read.
                    time.sleep(HOST_START_SECONDS)
            for process in processes:
                process.wait(timeout=timeout)
        finally:
            for process in processes:
                if process.poll() is None:
                    process.kill()
                    process.wait()
        texts = []
        for log in logs:
            data = log.read_bytes()
            try:
                texts.append(data.decode())
            except UnicodeDecodeError as error:
                # Kept for a look: a game printing invalid UTF-8 may be a bug.
                kept = Path(tempfile.gettempdir()) / f"gdnc-invalid-utf8-{log.name}"
                kept.write_bytes(data)
                print(f"warning: {kept} is not valid UTF-8 ({error.reason} at byte {error.start})", flush=True)
                texts.append(data.decode(errors="replace"))
        return texts


class Monsters:
    name = "monsters"
    app_name = "Monsters"

    @staticmethod
    def play(binary, cpu_seconds=None):
        """The app hosts a short match as the Haunt, a second copy joins as a hunter."""
        host = [str(binary), "--headless", "--", f"--auto-port={PORT}", "--auto-host", "--auto-role=haunt", "--auto-start",
                "--auto-report", "--auto-pick=0"]
        if cpu_seconds:
            host += [f"--auto-cpu={cpu_seconds}", "--auto-seed=1", f"--auto-quit-after={cpu_seconds + 30}"]
        else:
            host += ["--auto-match-seconds=12", "--auto-quit-after=60"]
        client = [str(binary), "--headless", "--", f"--auto-port={PORT}", "--auto-join=127.0.0.1", "--auto-role=hunter",
                  "--auto-report", f"--auto-quit-after={cpu_seconds + 28 if cpu_seconds else 58}"]
        host_log, client_log = play([host, client], timeout=120)
        return host_log, client_log

    @classmethod
    def check(cls, label, binary):
        host_log, client_log = cls.play(binary)
        for log, text in ((host_log, "AUTO results winner=The Haunt"), (client_log, "AUTO results")):
            if text not in log:
                raise CheckFailed(f"{cls.name} {label}: no '{text}'\n{log[-3000:]}")
        return problems(host_log + client_log)

    @classmethod
    def measure(cls, binary):
        """The host's slowest frame a second, in ms, through a match."""
        host_log, _ = cls.play(binary, cpu_seconds=30)
        match = re.search(r"AUTO cpu process=([\d.]+)ms", host_log)
        if not match:
            raise CheckFailed(f"{cls.name}: no AUTO cpu line\n{host_log[-3000:]}")
        return {"ms process (slowest frame a second)": float(match.group(1))}


class BattleBoard:
    name = "battle-board"
    app_name = "BattleBoard"

    @staticmethod
    def play(binary, seconds):
        """A computer-against-computer match, Hard against Hard, for ``seconds`` (the copy's --bench-demo)."""
        log = play([[str(binary), "--headless", "--", f"--bench-demo={seconds}"]], timeout=seconds + 120)[0]
        if "BENCH frames=" not in log:
            raise CheckFailed(f"battle-board: the demo did not report\n{log[-3000:]}")
        return log

    @staticmethod
    def balance(binary):
        """tools/balance.gd's seeded self-played matches (the copy's --bench-balance).

        Returns its results with the copy's timers' call counts (seeded: both
        must match between builds), and its times: the whole run, and inside it
        the board AI, the fight AI and the fight simulation (BenchTimers).
        """
        log = play([[str(binary), "--headless", "--", "--bench-balance", f"matches={BALANCE_MATCHES}", "seed=1"]], timeout=900)[0]
        total = re.search(r"BENCH balance_s=([\d.]+)", log)
        timers = re.findall(r"(\w+)_ms=([\d.]+) calls=(\d+)", log)
        if not total or len(timers) != 3:
            raise CheckFailed(f"battle-board: the balance run did not report\n{log[-3000:]}")
        results = [line for line in log.splitlines() if re.match(r"matches |first player won |attacker won ", line)]
        results += [f"{name} calls={calls}" for name, _, calls in timers]
        times = {"s for the balance matches": float(total.group(1))}
        times.update({f"ms in {name} (balance)": float(ms) for name, ms, _ in timers})
        return results, times

    @classmethod
    def check(cls, label, binary):
        """The demo's problems, and the balance run's results (seeded: they must match)."""
        return problems(cls.play(binary, 60)) + cls.balance(binary)[0]

    @classmethod
    def measure(cls, binary):
        """The balance run's seconds, and its time in the board AI, the fight AI and the fight simulation."""
        return cls.balance(binary)[1]


def exports(game):
    """Export ``game`` as compiled and interpreted releases; return their binaries."""
    project = TESTBEDS / game.name
    presets = project / "export_presets.cfg"
    original = presets.read_text()
    compiled, interpreted = EXPORTS / f"{game.app_name}.app", EXPORTS / f"{game.app_name}Interpreted.app"
    export("macOS", compiled, project=project, release=True)
    expect_no_sources(next(compiled.glob("Contents/Resources/*.pck")), main_scene=False)
    try:
        presets.write_text(interpreted_presets(original))
        export("macOS", interpreted, project=project, release=True)
    finally:
        presets.write_text(original)
    expect_sources(next(interpreted.glob("Contents/Resources/*.pck")))
    return app_binary(compiled), app_binary(interpreted)


def interpreted_presets(original):
    """``original`` with the macOS preset's (preset 0's) `gdnc/compile_scripts` set to false, replacing a value the project sets."""
    head, header, rest = original.partition("[preset.0.options]\n")
    options, next_header, tail = rest.partition("\n[")
    options = re.sub(r"^gdnc/compile_scripts=.*\n?", "", options, flags=re.M)
    return head + header + "gdnc/compile_scripts=false\n" + options + next_header + tail


def expect_sources(pck):
    """Fail unless the exported pack ``pck`` holds GDScript: an interpreted export left compiled would be timed against itself."""
    listing = subprocess.run([sys.executable, str(Path(__file__).resolve().parent / "pck_ls.py"), str(pck)], capture_output=True, text=True)
    if not any(entry.endswith((".gd", ".gdc")) for entry in listing.stdout.splitlines()):
        raise CheckFailed(f"the interpreted export holds no GDScript: it was compiled\n{listing.stdout}{listing.stderr}")


def symbol_folders(game):
    """The symbol folders the game's exports have written (.godot/gdnc/symbols/<fingerprint>/)."""
    root = TESTBEDS / game.name / ".godot" / "gdnc" / "symbols"
    return set(root.iterdir()) if root.is_dir() else set()


def check_game(game, runs, keep):
    """Export, play and time ``game``; the exports and their symbol folders are deleted after unless ``keep``."""
    before = symbol_folders(game)
    try:
        measure_game(game, runs)
    finally:
        if not keep:
            remove_exports(*(symbol_folders(game) - before))


def measure_game(game, runs):
    compiled, interpreted = exports(game)
    print(f"PASS {game.name} export", flush=True)
    found = {label: game.check(label, binary) for label, binary in (("compiled", compiled), ("interpreted", interpreted))}
    if found["compiled"] != found["interpreted"]:
        raise CheckFailed(f"{game.name}: the builds report different problems or results\ncompiled: {found['compiled']}\ninterpreted: {found['interpreted']}")
    print(f"PASS {game.name} play (the same problems and results in both builds: {found['compiled']})", flush=True)
    results = {"compiled": [], "interpreted": []}
    for _ in range(runs):  # alternated, so drift (heat, background work) falls on both
        results["compiled"].append(game.measure(compiled))
        results["interpreted"].append(game.measure(interpreted))
    slower = []
    for unit in results["compiled"][0]:  # every measure: lower is better
        c = statistics.median(run[unit] for run in results["compiled"])
        i = statistics.median(run[unit] for run in results["interpreted"])
        print(f"{game.name}: compiled {c:.3f}, interpreted {i:.3f} {unit} (medians of {runs}): compiled is {i / c:.2f}x "
              f"(compiled {[run[unit] for run in results['compiled']]}, interpreted {[run[unit] for run in results['interpreted']]})", flush=True)
        if i / c < 1.0:
            slower.append(f"{unit} ({i / c:.2f}x)")
    if slower:
        raise CheckFailed(f"{game.name}: compiled is slower than interpreted: {', '.join(slower)}")
    print(f"PASS {game.name} bench", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--runs", type=int, default=5)
    parser.add_argument("--only", choices=["monsters", "battle-board"])
    parser.add_argument("--keep", action="store_true", help="keep the exports and their symbols (to profile them; delete them after)")
    args = parser.parse_args()
    # The projects export universal macOS apps: both slices.
    os.environ["GDNC_TOOLCHAIN"] = str(package(link_zig=True, targets=["macos-arm64", "macos-x86_64"]))
    try:
        for game in (Monsters, BattleBoard):
            if args.only in (None, game.name):
                check_game(game, args.runs, args.keep)
    except CheckFailed as failure:
        print(f"FAIL {failure}")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
