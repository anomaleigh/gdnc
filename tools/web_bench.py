#!/usr/bin/env python3
"""The benchmarks (tests/bench) as web release exports, in headless Chrome, Safari or Firefox.

Exports the bench four ways per thread mode: interpreted on Godot's
standard web template (what a web game ships without GDNC), compiled and
linked into that engine (what a release export makes), and, on Godot's
template with Extensions Support, interpreted and compiled to a library
beside the engine (what an export that cannot link it in makes). Each runs
in turn, --runs times; prints the median of each benchmark, for its first
call in a page and for later ones (bench.timings()), and the speed-ups, and
fails if a result differs (docs/benchmarks.md, Web exports).

--batches compares the linked build with the same one without long loops in
batches (--split-loops; docs/UPGRADING.md, Long loops on the web).

--browser safari runs in a Safari window, which must stay visible; it needs
"Allow remote automation" in Safari's Developer settings. --browser firefox
runs it headless on Linux, in a container of FIREFOX_IMAGE (needs Docker;
the container is removed at the end, the image stays).

Needs Chrome, Node, Emscripten (zig_build.emscripten()) and Godot's web
release templates in build/web-spike/templates (web_release.zip,
web_dlink_release.zip and their nothreads variants).

Usage:
    python3 tools/web_bench.py [--runs N] [--skip-build] [--only <name part>] [--batches] [--browser safari|firefox]
    python3 tools/web_bench.py --self-test
"""

import argparse
import atexit
import functools
import http.server
import json
import re
import shutil
import socket
import statistics
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bench as desktop  # noqa: E402
import build_web_engine  # noqa: E402
import zig_build  # noqa: E402
from spike1_check import GODOT, GDNC, CLI, import_project  # noqa: E402

REPO = zig_build.REPO
WORK = REPO / "build" / "web-bench"
PROJECT = REPO / "tests" / "bench"
EXPORTS = Path(tempfile.gettempdir()) / "gdnc-exports" / "web-bench"
TEMPLATES = REPO / "build" / "web-spike" / "templates"
CHROME = "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
CONFIG = "template_release"


KINDS = ("plain", "linked", "dlink", "compiled")
BATCHES_KINDS = ("plain", "linked", "whole")  # whole: linked in, its long loops not in batches.


def emit(project, out, split_loops=True):
    """The project's generated C++, names stripped as in a release export."""
    shutil.rmtree(out, ignore_errors=True)
    result = subprocess.run([str(GDNC), "--headless", "--path", str(project), "--script", str(CLI), "--", "emit-all", "--strip-names", *(["--split-loops"] if split_loops else []), str(out)],
                            capture_output=True, text=True, timeout=900)
    if result.returncode != 0:
        sys.exit(f"emit failed\n{result.stdout[-3000:]}\n{result.stderr[-3000:]}")


PRESET = """\
[preset.{n}]

name="{name}"
platform="Web"
runnable=false
export_filter="all_resources"
include_filter=""
exclude_filter="{exclude}"
export_path=""
custom_features="{features}"

[preset.{n}.options]

custom_template/release="{template}"
variant/extensions_support={dlink}
variant/thread_support={threads}
vram_texture_compression/for_desktop=true
html/export_icon=false
"""


def linked_template(kind, target):
    """Where prepare() writes the template with the compiled bench in its engine."""
    return WORK / f"{kind}-{target}.zip"


def presets(kinds):
    """Interpreted and linked in (with and without loops in batches) on the
    standard template, interpreted and compiled on the one with Extensions
    Support (dlink): those in ``kinds``, each with and without threads."""
    text, names = "", []
    for threads in (True, False):
        suffix = "" if threads else "_nothreads"
        target = f"web-{'threads' if threads else 'nothreads'}"
        for name, template, dlink, compiled in (("plain", f"web{suffix}_release.zip", False, False),
                                                 ("linked", linked_template("linked", target), False, True),
                                                 ("whole", linked_template("whole", target), False, True),
                                                 ("dlink", f"web_dlink{suffix}_release.zip", True, False),
                                                 ("compiled", f"web_dlink{suffix}_release.zip", True, True)):
            if name not in kinds:
                continue
            full = f"{name}-{'threads' if threads else 'nothreads'}"
            # Compiled: the scripts are left out and the bridge serves
            # them (the export plugin's job in a real export).
            exclude = "*.gd" if compiled else "bin/*"
            text += PRESET.format(n=len(names), name=full, exclude=exclude, features="gdnc" if compiled else "",
                                  template=TEMPLATES / template, dlink=str(dlink).lower(), threads=str(threads).lower()) + "\n"
            names.append(full)
    return text, names


class Handler(http.server.SimpleHTTPRequestHandler):
    """Cross-origin isolated, as Godot's threaded web builds need (SharedArrayBuffer)."""

    def end_headers(self):
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def log_message(self, *args):
        pass


def serve(root):
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), lambda *a: Handler(*a, directory=str(root)))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server, server.server_port


LAST = "finished"  # What bench.gd prints at its end.

# Reads the page's console over the DevTools protocol (Node's built-in
# WebSocket): headless Chrome does not log it. Prints each message, and
# "EXCEPTION ..." for an uncaught error.
DRIVER = r"""
const [portFile, url] = process.argv.slice(1);
const fs = require("fs");
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
(async () => {
  let port;
  for (let i = 0; i < 100 && !port; i++) { try { port = fs.readFileSync(portFile, "utf8").split("\n")[0]; } catch { await sleep(100); } }
  const pages = await (await fetch(`http://127.0.0.1:${port}/json/list`)).json();
  const ws = new WebSocket(pages.find((p) => p.type === "page").webSocketDebuggerUrl);
  let id = 0;
  const send = (method, params = {}) => ws.send(JSON.stringify({ id: ++id, method, params }));
  ws.onmessage = (event) => {
    const m = JSON.parse(event.data);
    if (m.method === "Runtime.consoleAPICalled") console.log(m.params.args.map((a) => a.value ?? a.description ?? "").join(" ").replace(/\n/g, "\\n"));
    if (m.method === "Runtime.exceptionThrown") console.log("EXCEPTION " + JSON.stringify(m.params.exceptionDetails).slice(0, 2000));
  };
  ws.onopen = () => { send("Runtime.enable"); send("Page.navigate", { url }); };
})();
"""


def run_page(url, timeout=900, stall=120):
    """Open ``url`` in headless Chrome; return the console lines, once
    LAST has printed (bench.gd's quit() does not close a page). Gives up after ``stall`` seconds without a new line."""
    profile = Path(tempfile.mkdtemp(prefix="gdnc-chrome-"))
    chrome = subprocess.Popen([CHROME, "--headless=new", f"--user-data-dir={profile}", "--remote-debugging-port=0", "--no-first-run",
                               "--no-default-browser-check", "--disable-component-update", "--disable-background-timer-throttling",
                               "--enable-unsafe-swiftshader", "about:blank"],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=tempfile.gettempdir())
    log = profile / "console.log"
    driver = subprocess.Popen(["node", "-e", DRIVER, str(profile / "DevToolsActivePort"), url], stdout=open(log, "w"),
                              stderr=subprocess.STDOUT, cwd=tempfile.gettempdir())
    try:
        deadline, last_change, seen = time.time() + timeout, time.time(), 0
        while time.time() < deadline and time.time() - last_change < stall:
            time.sleep(1)
            lines = log.read_text(errors="replace").splitlines()
            if len(lines) != seen:
                seen, last_change = len(lines), time.time()
            if LAST in lines or driver.poll() is not None or chrome.poll() is not None:
                break
        return lines
    finally:
        for process in (driver, chrome):
            process.kill()
            process.wait()
        shutil.rmtree(profile, ignore_errors=True)


FIREFOX_IMAGE = "selenium/standalone-firefox"  # Firefox and its WebDriver.

# Put first in the page for WebDriver, which cannot read the console.
CONSOLE = """<script>
window.benchLines = [];
for (const kind of ["log", "warn", "error"]) {
  const original = console[kind];
  console[kind] = (...args) => { benchLines.push(args.join(" ").replace(/\\n/g, "\\\\n")); original.apply(console, args); };
}
addEventListener("error", (e) => benchLines.push("EXCEPTION " + e.message));
addEventListener("unhandledrejection", (e) => benchLines.push("EXCEPTION " + e.reason));
const hidden = () => { if (document.hidden) benchLines.push("HIDDEN"); };
addEventListener("visibilitychange", hidden);
hidden();
</script>"""


@functools.cache
def safaridriver():
    """The port of a safaridriver that runs until this script ends: killed
    after each page, it left Safari paired with a session that was gone."""
    with socket.socket() as free:
        free.bind(("127.0.0.1", 0))
        port = free.getsockname()[1]
    atexit.register(subprocess.Popen(["safaridriver", "-p", str(port)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).terminate)
    for _ in range(50):
        try:
            socket.create_connection(("127.0.0.1", port)).close()
            break
        except ConnectionRefusedError:
            time.sleep(0.1)
    return port


@functools.cache
def firefox_driver():
    """The port of Firefox's WebDriver in a container that runs until this script ends."""
    container = subprocess.run(["docker", "run", "--rm", "-d", "--shm-size=2g", "-p", "127.0.0.1::4444", "-e", "SE_NODE_SESSION_TIMEOUT=1000", FIREFOX_IMAGE],
                               capture_output=True, text=True, check=True).stdout.strip()
    atexit.register(subprocess.run, ["docker", "rm", "-f", container], stdout=subprocess.DEVNULL)
    port = int(subprocess.run(["docker", "port", container, "4444"], capture_output=True, text=True, check=True).stdout.rsplit(":", 1)[1])
    for _ in range(60):
        try:
            with urllib.request.urlopen(f"http://127.0.0.1:{port}/status") as response:
                if json.load(response)["value"]["ready"]:
                    break
        except OSError:
            pass
        time.sleep(1)
    return port


# How to reach each browser's WebDriver, and what to ask it for.
WEBDRIVERS = {
    "safari": (safaridriver, {"browserName": "safari"}),
    # The page comes from this machine, by a name Firefox must trust as it
    # does localhost, or it gives the page no threads.
    "firefox": (firefox_driver, {"browserName": "firefox", "moz:firefoxOptions": {
        "args": ["-headless"], "prefs": {"dom.securecontext.allowlist": "host.docker.internal", "webgl.force-enabled": True}}}),
}


def run_page_webdriver(browser, url, timeout=900):
    """run_page() in a window of its own of ``browser``, over WebDriver. Stops
    early, with HIDDEN in the lines, if the window is covered: that slows a page."""
    driver, capabilities = WEBDRIVERS[browser]
    port = driver()
    capabilities = {**capabilities, "pageLoadStrategy": "none", "timeouts": {"script": timeout * 1000}}

    def call(method, path, body=None):
        request = urllib.request.Request(f"http://127.0.0.1:{port}{path}", method=method, headers={"Content-Type": "application/json"},
                                         data=None if body is None else json.dumps(body).encode())
        try:
            with urllib.request.urlopen(request, timeout=timeout) as response:
                return json.load(response)["value"]
        except urllib.error.HTTPError as error:
            sys.exit(f"{browser}: {json.load(error)['value']['message']}")

    session = "/session/" + call("POST", "/session", {"capabilities": {"alwaysMatch": capabilities}})["sessionId"]
    try:
        call("POST", f"{session}/url", {"url": url})
        deadline, lines = time.time() + timeout, []
        while time.time() < deadline and LAST not in lines and "HIDDEN" not in lines:
            time.sleep(1)
            lines = call("POST", f"{session}/execute/sync", {"script": "return window.benchLines || []", "args": []})
        return lines
    finally:
        call("DELETE", session)


def results_of(lines):
    """bench.timings() of the page's console lines, less any the engine or the browser printed."""
    return desktop.timings("\n".join(line for line in lines if re.match(r"[a-z][a-z0-9_]* ", line)))


def prepare(work, kinds):
    """The bench copy with web presets for ``kinds``, imported, and its
    compiled libraries; returns the preset names."""
    shutil.rmtree(work, ignore_errors=True)
    shutil.copytree(PROJECT, work, ignore=shutil.ignore_patterns(".godot", "*.dylib", "*.dSYM", "*.so", "*.dll", "*.wasm", "export_presets.cfg"))
    text, names = presets(kinds)
    (work / "export_presets.cfg").write_text(text)
    import_project(work)
    emit(work, WORK / "emit")
    if "whole" in kinds:
        emit(work, WORK / "emit-whole", split_loops=False)
    for target in ("web-threads", "web-nothreads"):
        if "compiled" in kinds:
            zig_build.build(target, CONFIG, WORK / "emit", work / "bin" / zig_build.library_name(target, CONFIG))
        for kind, emitted in (("linked", "emit"), ("whole", "emit-whole")):
            if kind in kinds:
                zig_build.link_web_template(target, WORK / emitted, build_web_engine.development_engine(target),
                                            TEMPLATES / f"web{'' if target == 'web-threads' else '_nothreads'}_release.zip", linked_template(kind, target))
    return names


def export(work, preset, folder):
    """Export ``preset`` of ``work`` to ``folder``/index.html."""
    out = folder / "index.html"
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    exported = subprocess.run([GODOT, "--headless", "--path", str(work), "--export-release", preset, str(out)],
                              capture_output=True, text=True, timeout=1800)
    if exported.returncode != 0 or not out.exists():
        sys.exit(f"exporting {preset} failed\n{exported.stdout[-3000:]}\n{exported.stderr[-3000:]}")


def print_batches(median, benches, mode, runs):
    """The table of --batches for ``mode``: first and later calls with long loops whole and in batches."""
    print(f"\n## {mode} (median of {runs}; gain = whole / in batches)\n")
    print("| Benchmark | First call, whole | In batches | Gain | Later calls, whole | In batches | Gain |")
    print("| --- | ---: | ---: | ---: | ---: | ---: | ---: |")
    gains, speedups = {2: [], 1: []}, {(kind, which): [] for kind in ("whole", "linked") for which in (2, 1)}
    for bench in benches:
        cells = []
        for which in (2, 1):
            plain, whole, linked = (median(f"{kind}-{mode}", bench, which) for kind in ("plain", "whole", "linked"))
            cells.append(f"{whole:.1f} ms | {linked:.1f} ms | {whole / max(linked, 0.05):.2f}×")
            if min(whole, linked) >= 0.1:
                gains[which].append(whole / linked)
                speedups["whole", which].append(plain / whole)
                speedups["linked", which].append(plain / linked)
        print(f"| {bench} | {' | '.join(cells)} |")
    for which, label in ((2, "first call"), (1, "later calls")):
        mean = statistics.geometric_mean
        print(f"\nGeometric means, {label}: gain {mean(gains[which]):.3f}×; against interpreted, "
              f"whole {mean(speedups['whole', which]):.2f}×, in batches {mean(speedups['linked', which]):.2f}×")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--runs", type=int, default=5)
    parser.add_argument("--skip-build", action="store_true", help="run the exports already made")
    parser.add_argument("--only", help="run only exports whose name contains this")
    parser.add_argument("--batches", action="store_true", help="compare long loops in batches with the same build without")
    parser.add_argument("--browser", choices=("chrome", *WEBDRIVERS), default="chrome")
    args = parser.parse_args()
    kinds = BATCHES_KINDS if args.batches else KINDS
    if args.self_test:
        got = results_of(["game_await 42 1500", "grit_particles [1, 2]\\n(3) 900", "GDNC: bridge active", "EXCEPTION 1 2", "game_await 42 500", LAST])
        assert got == {"game_await": ("42", 500, 1500), "grit_particles": ("[1, 2]\\n(3)", 900, 900)}, got
        print("PASS self-test")
        return 0
    if not args.skip_build:
        names = prepare(WORK / "bench", kinds)
        shutil.rmtree(EXPORTS, ignore_errors=True)
        for name in names:
            export(WORK / "bench", name, EXPORTS / name)
            page = EXPORTS / name / "index.html"
            (EXPORTS / name / "webdriver.html").write_text(page.read_text().replace("<head>", "<head>" + CONSOLE, 1))
    names = sorted(p.name for p in EXPORTS.iterdir() if args.only is None or args.only in p.name)

    server, port = serve(EXPORTS)
    try:
        runs = {name: [] for name in names}
        for n in range(args.runs):
            for name in names:  # alternating, as tools/bench.py does
                for _ in range(10):
                    if args.browser == "chrome":
                        lines = run_page(f"http://127.0.0.1:{port}/{name}/index.html")
                    else:
                        host = "host.docker.internal" if args.browser == "firefox" else "127.0.0.1"
                        lines = run_page_webdriver(args.browser, f"http://{host}:{port}/{name}/webdriver.html")
                    if "HIDDEN" not in lines:
                        break
                    print(f"{name}: the window was covered, running it again", flush=True)
                results = results_of(lines)
                if LAST not in lines:
                    print(f"{name}: incomplete\n" + "\n".join(lines[-60:]))
                    return 1
                runs[name].append(results)
                print(f"run {n + 1} {name}: {len(results)} benchmarks", flush=True)
    finally:
        server.shutdown()
    median = lambda name, bench, which: statistics.median(r[bench][which] for r in runs[name]) / 1000
    differ = []
    for mode in ("threads", "nothreads"):
        if any(f"{kind}-{mode}" not in runs for kind in kinds):
            continue
        for bench in runs[f"plain-{mode}"][0]:
            # Every call's result must match the interpreted one, as tools/bench.py demands.
            if len({r[bench][0] for kind in kinds for r in runs[f"{kind}-{mode}"]}) != 1:
                differ.append(f"{bench} ({mode})")
        if args.batches:
            print_batches(median, runs[f"plain-{mode}"][0], mode, args.runs)
            continue
        for which, label in ((2, "first call"), (1, "later calls")):
            print(f"\n## {mode}, {label} (median of {args.runs}; speed-up = interpreted / compiled)\n")
            print("| Benchmark | Interpreted | Compiled, linked in | Speed-up | Interpreted, extensions | Compiled, beside | Speed-up (standard) |")
            print("| --- | ---: | ---: | ---: | ---: | ---: | ---: |")
            ratios = []
            for bench in runs[f"plain-{mode}"][0]:
                plain, linked, dlink, compiled = (median(f"{kind}-{mode}", bench, which) for kind in kinds)
                print(f"| {bench} | {plain:.1f} ms | {linked:.1f} ms | {plain / max(linked, 0.05):.2f}× | {dlink:.1f} ms | {compiled:.1f} ms | {plain / max(compiled, 0.05):.2f}× |")
                if min(linked, compiled) >= 0.1:  # A browser's clock tick: below it (grit_sum_to) there is no speed-up to give.
                    ratios.append((plain / linked, plain / compiled))
            print("\nGeometric means: " + ", ".join(f"{name} {statistics.geometric_mean(values):.2f}×" for name, values in zip(("linked in", "beside"), zip(*ratios))))
    if differ:
        print(f"FAIL results differ: {', '.join(differ)}")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
