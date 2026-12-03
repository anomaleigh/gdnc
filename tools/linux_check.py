#!/usr/bin/env python3
"""Run a zig-built Linux module under the official Linux Godot, in Docker.

Builds a test project's module for Linux arm64 and x86-64 with
tools/zig_build.py, then runs the project with the official Godot 4.8 Linux
build of each architecture inside Linux containers: once interpreted (the reference) and once compiled
(`-- --gdnc`). Both must print the project's expected_output.txt. The
project is tests/projects/spike1, or tests/projects/phase3 with
`--project phase3`.

The 64-bit builds run on the oldest and the newest distributions a game
supports. The official Godot Linux build needs glibc 2.34 (the module itself
only 2.28, see tools/zig_build.py), and AlmaLinux 9 ships exactly glibc 2.34.
Neither has 32-bit images, so x86-32 and arm32 run on Debian 12 (glibc 2.36).

Needs Docker. On Apple Silicon, arm64 runs natively, x86-64 through Docker
Desktop's Rosetta for Linux and the 32-bit builds through its QEMU
emulation (slow: several minutes per run).

Usage:
    python3 tools/linux_check.py [--project spike1|phase3] [--targets t1,t2]
"""

import argparse
import shutil
import subprocess
import sys
import urllib.request
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import godot_version  # noqa: E402
import zig_build  # noqa: E402
from spike1_check import COMPILED_SCRIPTS, EMIT_DIR, GODOT, CheckFailed, expect_output, generate, import_project  # noqa: E402
from spike1_check import PROJECT as SPIKE1  # noqa: E402
from phase3_check import EMIT_DIR as PHASE3_EMIT_DIR, PROJECT as PHASE3, emit_all  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
WORK = REPO / "build" / "linux"
# The oldest glibc Godot runs on (2.34), and the newest Ubuntu.
IMAGES = ("almalinux:9", "ubuntu:26.04")
IMAGES_32 = ("debian:12",)
RUN_TIMEOUT_SECONDS = 900  # x86-64 under Rosetta for Linux is slow.


# zig_build target -> (Godot's Linux build suffix, Docker platform, images).
ARCHITECTURES = {
    "linux-arm64": ("arm64", "linux/arm64", IMAGES),
    "linux-x86_64": ("x86_64", "linux/amd64", IMAGES),
    "linux-x86_32": ("x86_32", "linux/386", IMAGES_32),
    "linux-arm32": ("arm32", "linux/arm/v7", IMAGES_32),
}


def godot_binary(target):
    """The official Linux Godot for the pinned version and ``target``, downloaded once into build/linux."""
    tag = godot_version.release_tag()
    name = f"Godot_v{tag}_linux.{ARCHITECTURES[target][0]}"
    binary = WORK / name
    if binary.exists():
        return binary
    WORK.mkdir(parents=True, exist_ok=True)
    archive = WORK / f"{name}.zip"
    url = f"https://github.com/godotengine/godot-builds/releases/download/{tag}/{name}.zip"
    # shortcut: trusts TLS and GitHub, no checksum; pin a SHA-512 from the
    # release's SHA512-SUMS.txt if this ever runs in CI.
    print(f"downloading {url}")
    urllib.request.urlretrieve(url, archive)
    with zipfile.ZipFile(archive) as zipped:
        zipped.extract(name, WORK)
    binary.chmod(0o755)
    archive.unlink()
    return binary


def copy_project(source, targets):
    """A copy of project ``source`` with the Linux module, without build output.

    The copy keeps .godot/, imported on the host (it is platform-independent),
    so the containers need no import step.
    """
    import_project(source)
    project = WORK / source.name
    shutil.rmtree(project, ignore_errors=True)
    shutil.copytree(source, project, ignore=shutil.ignore_patterns("build", "*.dylib"))
    if source == SPIKE1:
        generate(SPIKE1, COMPILED_SCRIPTS, EMIT_DIR)
        emit_dir = EMIT_DIR
    else:
        emit_all(source, PHASE3_EMIT_DIR)
        emit_dir = PHASE3_EMIT_DIR
    for target in targets:
        zig_build.build(target, "template_debug", emit_dir, project / "bin" / zig_build.library_name(target, "template_debug"))
    return project


def docker_godot(target, image, binary, project, *args):
    """Run the Linux Godot on ``project`` in a ``target`` container of ``image``, with build/linux mounted at /w."""
    command = [
        "docker", "run", "--rm", "--platform", ARCHITECTURES[target][1], "-v", f"{WORK}:/w", image,
        f"/w/{binary.name}", "--headless", "--path", f"/w/{project.name}", *args,
    ]
    return subprocess.run(command, capture_output=True, text=True, timeout=RUN_TIMEOUT_SECONDS)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--project", choices=("spike1", "phase3"), default="spike1")
    parser.add_argument("--targets", default=",".join(ARCHITECTURES), help="comma-separated targets (default: all)")
    args = parser.parse_args()
    targets = args.targets.split(",")
    if not set(targets) <= set(ARCHITECTURES):
        parser.error(f"unknown targets: {', '.join(sorted(set(targets) - set(ARCHITECTURES)))}")
    try:
        if subprocess.run(["docker", "info"], capture_output=True).returncode != 0:
            raise CheckFailed("Docker is not running")
        project = copy_project(SPIKE1 if args.project == "spike1" else PHASE3, targets)
        for target in targets:
            binary = godot_binary(target)
            for image in ARCHITECTURES[target][2]:
                label = f"{target} ({image})"
                expect_output(f"{label} interpreted", docker_godot(target, image, binary, project), project=project)
                compiled = docker_godot(target, image, binary, project, "--verbose", "--", "--gdnc")
                if "GDNC: bridge active" not in compiled.stdout:
                    raise CheckFailed(f"{label}: the bridge did not activate\n{compiled.stdout[-3000:]}\n{compiled.stderr[-3000:]}")
                compiled = docker_godot(target, image, binary, project, "--", "--gdnc")
                expect_output(label, compiled, project=project)
                if any(marker in compiled.stderr for marker in ("ERROR", "WARNING", "leaked", "Leaked")):
                    raise CheckFailed(f"{label}: errors, warnings or leaks reported\n{compiled.stderr}")
                print(f"PASS {label}", flush=True)
    except CheckFailed as failure:
        print(f"FAIL {failure}")
        return 1
    finally:
        # The project copy; the Godot binaries stay, for the next run.
        shutil.rmtree(WORK / (SPIKE1 if args.project == "spike1" else PHASE3).name, ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
