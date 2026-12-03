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
    python3 tools/godot_version.py --self-test
"""

import json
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


def self_test():
    """Check the derivation on the real pin, and the mismatch check on a doctored copy."""
    import tempfile

    # The formats, not the values: the pin changes with every upgrade.
    import re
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
    print("PASS self-test")


def main():
    if "--self-test" in sys.argv:
        self_test()
        return 0
    print(full_version())
    if "--check" in sys.argv:
        problems = check_godot_cpp()
        for problem in problems:
            print(f"mismatch: {problem}", file=sys.stderr)
        return 1 if problems else 0
    return 0


if __name__ == "__main__":
    sys.exit(main())
