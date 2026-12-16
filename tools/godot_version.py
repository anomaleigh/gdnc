#!/usr/bin/env python3
"""The pinned Godot version, derived from the submodules (requirements.md §4.4).

GDNC pins Godot by the thirdparty/godot submodule commit; every version string
GDNC needs is derived from that pin rather than written by hand:

- Godot's own version.py gives major, minor, patch and the status family
  ("beta", "rc", "stable").
- The release number (e.g. "beta2" or "rc1") is not in Godot's source; official builds pass
  it through the GODOT_VERSION_STATUS environment variable. The pinned
  godot-cpp, synced to that exact release, records it in its API JSON header.
- Until godot-cpp publishes a sync for a new release whose extension API did
  not change (a release candidate, say), godot_release.txt names the release
  instead, and godot-cpp stays on its last sync. tools/build_gdnc.py then
  proves the API unchanged: it dumps the built compiler's extension API and
  requires it to equal godot-cpp's, apart from the version header.

Usage:
    python3 tools/godot_version.py            # print the version
    python3 tools/godot_version.py --check    # also verify godot-cpp matches; exit 1 if not
    python3 tools/godot_version.py --docs     # list docs naming another Godot release; exit 1 if any
    python3 tools/godot_version.py --self-test
"""

import json
import re
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
GODOT = REPO / "thirdparty" / "godot"
GODOT_CPP = REPO / "thirdparty" / "godot-cpp"
RELEASE_FILE = REPO / "godot_release.txt"


def read_version():
    """Return {major, minor, patch, status} from the pinned Godot's version.py."""
    values = {}
    # version.py is plain assignments, maintained by the Godot project.
    exec((GODOT / "version.py").read_text(), values)
    return {key: values[key] for key in ("major", "minor", "patch", "status")}


def api_version():
    """The godot-cpp API version for the pin, e.g. "4.8"."""
    version = read_version()
    return f"{version['major']}.{version['minor']}"


def api_file():
    """The godot-cpp API JSON for the pin's minor version."""
    version = read_version()
    return GODOT_CPP / "gdextension" / f"extension_api-{version['major']}-{version['minor']}.json"


def godot_cpp_status(path=None):
    """The release godot-cpp is synced to (e.g. "rc1"), from its API header."""
    with open(path or api_file()) as f:
        return json.load(f)["header"]["version_status"]


def release_status():
    """The full release status (e.g. "rc1"): godot_release.txt if present, else godot-cpp's."""
    if RELEASE_FILE.exists():
        return RELEASE_FILE.read_text().strip()
    return godot_cpp_status()


def needs_api_check():
    """Whether godot-cpp lags the pinned release, so the build must prove the API unchanged."""
    return release_status() != godot_cpp_status()


def api_differences(dump_dir):
    """The extension API files in `dump_dir` (from --dump-extension-api and
    --dump-gdextension-interface-json) that differ from godot-cpp's, apart
    from their version headers; empty if the API is the same."""
    differences = []
    pairs = [(api_file(), Path(dump_dir) / "extension_api.json", "header"), (GODOT_CPP / "gdextension" / "gdextension_interface.json", Path(dump_dir) / "gdextension_interface.json", "_copyright")]
    for ours, dumped, ignored in pairs:
        a, b = json.loads(ours.read_text()), json.loads(dumped.read_text())
        a.pop(ignored, None)
        b.pop(ignored, None)
        # The compiler's own module (GDNCCompiler) is not part of Godot's API.
        for key in ("classes", "singletons"):
            if key in b:
                b[key] = [entry for entry in b[key] if not entry["name"].startswith("GDNC")]
        if a != b:
            differences.append(ours.name)
    return differences


def version_number():
    """The version number, e.g. "4.8" (a zero patch is omitted, as Godot does)."""
    version = read_version()
    return f"{version['major']}.{version['minor']}" + (f".{version['patch']}" if version["patch"] else "")


def full_version():
    """The version as official builds report it: <major>.<minor>[.<patch>].<status>."""
    return f"{version_number()}.{release_status()}"


def commit():
    """The pinned Godot commit, in full, as an engine built from it names itself."""
    return subprocess.run(["git", "-C", str(GODOT), "rev-parse", "HEAD"], capture_output=True, text=True, check=True).stdout.strip()


def release_tag():
    """The tag of the official build on github.com/godotengine/godot-builds: <major>.<minor>[.<patch>]-<status>."""
    return f"{version_number()}-{release_status()}"


def check_godot_cpp(path=None):
    """Return mismatches between the Godot pin and godot-cpp's API header; empty if they agree."""
    version = read_version()
    with open(path or api_file()) as f:
        header = json.load(f)["header"]
    problems = []
    for key in ("major", "minor", "patch"):
        if header[f"version_{key}"] != version[key]:
            problems.append(f"{key}: Godot {version[key]}, godot-cpp {header[f'version_{key}']}")
    status = release_status()
    if not status.startswith(version["status"]):
        problems.append(f"status: Godot {version['status']}, release {status}")
    # godot-cpp may lag the release only when godot_release.txt says so.
    if not RELEASE_FILE.exists() and header["version_status"] != status:
        problems.append(f"status: release {status}, godot-cpp {header['version_status']}")
    return problems


def stale_mentions(text, version):
    """[(line number, mention)] for each Godot release ``text`` names other
    than ``version`` (as full_version() writes it). Releases are written
    "<major>.<minor>[.<patch>]" then " ", "." or "-", then the status
    ("rc2", "rc 2", "stable"), as in "Godot_v<version>_win64.exe". Sections
    whose heading ends in a date, "(YYYY-MM-DD)", are history and skipped,
    with their subsections."""
    major = version.split(".")[0]
    release = re.compile(rf"(?<![\d.]){major}\.\d+(?:\.\d+)?[ .-](?:(?:dev|alpha|beta|rc) ?\d+|stable)(?!\d)")
    found, history_level = [], None
    for number, line in enumerate(text.splitlines(), start=1):
        heading = re.match(r"(#+) ", line)
        if heading:
            level = len(heading.group(1))
            if history_level is None or level <= history_level:
                history_level = level if re.search(r"\(\d{4}-\d{2}-\d{2}\)\s*$", line) else None
        if history_level is not None:
            continue
        for mention in release.findall(line):
            if re.sub(r"[ -]", ".", re.sub(r"(?<=[a-z]) (?=\d)", "", mention)) != version:
                found.append((number, mention))
    return found


def stale_docs():
    """["file:line: mention"] for every Markdown file in the repository that names another Godot release."""
    files = subprocess.run(["git", "-C", str(REPO), "ls-files", "*.md"], capture_output=True, text=True, check=True).stdout.split()
    version = full_version()
    return [f"{name}:{number}: {mention}" for name in files for number, mention in stale_mentions((REPO / name).read_text(), version)]


def self_test():
    """Check the derivation on the real pin, and the mismatch check on a doctored copy."""
    import tempfile

    # The formats, not the values: the pin changes with every upgrade.
    status = release_status()
    assert re.fullmatch(r"(dev|alpha|beta|rc)\d+|stable", status), status
    assert re.fullmatch(r"\d+\.\d+", api_version()), api_version()
    assert full_version() == f"{version_number()}.{status}" and version_number().startswith(api_version()), full_version()
    assert release_tag() == f"{version_number()}-{status}", release_tag()
    assert check_godot_cpp() == [], check_godot_cpp()

    api = json.loads(api_file().read_text())
    api["header"]["version_patch"] = 1  # Godot's version.py says 0.
    with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False) as doctored:
        json.dump(api, doctored)
    problems = check_godot_cpp(Path(doctored.name))
    Path(doctored.name).unlink()
    assert problems and "patch" in problems[0], problems

    # Built from the pin: an older status of the same version is "another release".
    number, major = version_number(), version_number().split(".")[0]
    current, other = full_version(), f"{number}.beta99"
    text = "\n".join([
        f"Targets Godot {number} {status}.",                       # 1: current, prose
        f"Download Godot_v{number}-beta99_win64.exe.zip.",           # 2: other, file name
        f"gdnc-addon-{number}.beta 99.zip",                          # 3: other, spaced number
        f"GDNC v1.0.0-beta99 and {major}{number} rc 1 aren't Godot.",  # 4: not a release
        "## Something older (2026-01-01)",
        f"Measured on Godot {number}.beta99.",                       # 6: history
        "### Its details",
        f"Still {number}-beta99.",                                   # 8: history, subsection
        "## Latest",
        f"Measured on Godot {number}.beta99.",                       # 10: other
        f"Stable: {number}-stable.",                                 # 11: other, unless the pin is stable
        f"Also {number}-{re.sub(r'(?<=[a-z])(?=[0-9])', ' ', status)}.",  # 12: current, spaced number
    ])
    expected = [2, 3, 10] + ([] if status == "stable" else [11])
    assert [line for line, _ in stale_mentions(text, current)] == expected, stale_mentions(text, current)
    assert stale_mentions(text, other)[0][0] == 1, stale_mentions(text, other)
    print("PASS self-test")


def main():
    if "--self-test" in sys.argv:
        self_test()
        return 0
    if "--docs" in sys.argv:
        stale = stale_docs()
        for mention in stale:
            print(f"names another Godot release than {full_version()}: {mention}", file=sys.stderr)
        return 1 if stale else 0
    print(full_version())
    if "--check" in sys.argv:
        problems = check_godot_cpp()
        for problem in problems:
            print(f"mismatch: {problem}", file=sys.stderr)
        return 1 if problems else 0
    return 0


if __name__ == "__main__":
    sys.exit(main())
