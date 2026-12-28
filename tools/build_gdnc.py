#!/usr/bin/env python3
"""Build the gdnc compiler binary: headless Godot plus the gdnc module.

Steps:
1. Create (or move) a git worktree of the pinned Godot submodule at
   build/godot-src, at exactly the pinned commit, so the thirdparty/godot
   checkout itself is never modified.
2. Apply GDNC's engine patches (compiler/patches/*.patch). These are small
   hooks that only exist in this compiler build; games always run stock Godot.
3. Build the editor target with the gdnc module for this machine (macOS,
   Linux or Windows) and copy the result to build/bin/gdnc (gdnc.exe on
   Windows).

Usage:
    python3 tools/build_gdnc.py [--self-test]

SCons output goes to build/gdnc-build.log. Rebuilds are incremental.
"""

import os
import platform
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import godot_version  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
SUBMODULE = REPO / "thirdparty" / "godot"
SOURCE = REPO / "build" / "godot-src"
PATCHES = REPO / "compiler" / "patches"
LOG = REPO / "build" / "gdnc-build.log"
# Godot's name for this machine's platform and architecture.
PLATFORM = {"Darwin": "macos", "Linux": "linuxbsd", "Windows": "windows"}[platform.system()]
ARCH = "arm64" if platform.machine().lower() in ("arm64", "aarch64") else "x86_64"
EXE = ".exe" if PLATFORM == "windows" else ""
OUTPUT = REPO / "build" / "bin" / f"gdnc{EXE}"

SCONS_OPTIONS = [
    f"platform={PLATFORM}",
    f"arch={ARCH}",
    "target=editor",
    # The compiler never renders or opens a window (it always runs
    # --headless), so it needs no Vulkan SDK on macOS, on Linux no X11 or
    # Wayland development packages, and on Windows no Direct3D 12 or
    # AccessKit SDK (Godot's build stops without the first).
    "vulkan=no",
    *(["x11=no", "wayland=no"] if PLATFORM == "linuxbsd" else []),
    *(["d3d12=no", "accesskit=no"] if PLATFORM == "windows" else []),
    # Optimised for size: gdnc is downloaded by every developer, and its own
    # speed hardly matters (an export's time is spent in zig).
    "optimize=size",
    f"custom_modules={REPO / 'compiler' / 'modules'}",
]


def git(*args, cwd=REPO, check=True):
    """Run git and return the CompletedProcess; with ``check``, exit with git's own message on failure."""
    result = subprocess.run(["git", *args], cwd=cwd, capture_output=True, text=True)
    if check and result.returncode != 0:
        sys.exit(f"git {' '.join(args)} failed in {cwd}:\n{result.stderr}")
    return result


def sync_worktree(submodule, source):
    """Make ``source`` a worktree of ``submodule`` at exactly its checked-out commit.

    Creates the worktree if missing. If the pin has moved (an upgrade), checks
    out the new commit, discarding the previously applied patches so they are
    re-applied to the new source. Never builds stale engine code (§4.4).
    """
    pinned = git("rev-parse", "HEAD", cwd=submodule).stdout.strip()
    if not (source / "SConstruct").exists():
        source.parent.mkdir(parents=True, exist_ok=True)
        git("worktree", "add", "--detach", str(source), pinned, cwd=submodule)
        return
    if git("rev-parse", "HEAD", cwd=source).stdout.strip() != pinned:
        git("checkout", "--force", "--detach", pinned, cwd=source)
        print(f"moved {source} to {pinned[:12]}")


def apply_patches():
    """Apply each patch unless it is already applied, keeping rebuilds incremental."""
    for patch in sorted(PATCHES.glob("*.patch")):
        if git("apply", "--reverse", "--check", str(patch), cwd=SOURCE, check=False).returncode == 0:
            continue  # Already applied.
        git("apply", str(patch), cwd=SOURCE)
        print(f"applied {patch.name}")


def build():
    """Run SCons, logging to LOG. Returns True on success."""
    command = ["scons", f"-j{os.cpu_count()}", *SCONS_OPTIONS]
    # Report the same version as the official release (<major>.<minor>.<status>),
    # with "gdnc" as the build name instead of "custom_build".
    env = dict(os.environ, GODOT_VERSION_STATUS=godot_version.release_status(), BUILD_NAME="gdnc")
    with open(LOG, "w") as log:
        result = subprocess.run(command, cwd=SOURCE, env=env, stdout=log, stderr=subprocess.STDOUT)
    if result.returncode != 0:
        print("".join(LOG.read_text().splitlines(keepends=True)[-40:]), file=sys.stderr)
        return False
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    # A new file, not the old one written over: macOS kills a program whose
    # file changed under a signature it has already read.
    OUTPUT.unlink(missing_ok=True)
    shutil.copy2(SOURCE / "bin" / f"godot.{PLATFORM}.editor.{ARCH}{EXE}", OUTPUT)
    # Self-contained: its editor settings and caches stay in build/bin/editor_data
    # (tools/package_toolchain.py does the same in the toolchain).
    (OUTPUT.parent / "_sc_").write_text("")
    return True


def self_test():
    """Check that sync_worktree() follows the pin, on a throwaway repository."""
    import tempfile

    def commit(repo, text):
        (repo / "SConstruct").write_text(text)
        git("add", "SConstruct", cwd=repo)
        git("-c", "user.name=test", "-c", "user.email=test@example.com", "commit", "-qm", text, cwd=repo)

    with tempfile.TemporaryDirectory() as tmp:
        repo, worktree = Path(tmp) / "repo", Path(tmp) / "worktree"
        repo.mkdir()
        git("init", "-q", cwd=repo)
        commit(repo, "v1")
        sync_worktree(repo, worktree)
        assert (worktree / "SConstruct").read_text() == "v1"
        (worktree / "SConstruct").write_text("v1 patched")  # As apply_patches() would.
        commit(repo, "v2")  # The pin moves, as in an upgrade.
        sync_worktree(repo, worktree)
        assert (worktree / "SConstruct").read_text() == "v2", (worktree / "SConstruct").read_text()
    print("PASS self-test")


def main():
    if "--self-test" in sys.argv:
        self_test()
        return 0
    problems = godot_version.check_godot_cpp()
    if problems:
        print("thirdparty/godot and thirdparty/godot-cpp are pinned to different releases:", file=sys.stderr)
        for problem in problems:
            print(f"  {problem}", file=sys.stderr)
        return 1
    sync_worktree(SUBMODULE, SOURCE)
    apply_patches()
    if not build():
        print(f"gdnc build failed; full log in {LOG}", file=sys.stderr)
        return 1
    if godot_version.needs_api_check():
        # godot_release.txt names a release godot-cpp has no sync for yet:
        # compiled code is built against godot-cpp's API, so it must be the
        # release's exactly.
        import tempfile
        with tempfile.TemporaryDirectory() as dump:
            subprocess.run([str(OUTPUT), "--headless", "--dump-extension-api", "--dump-gdextension-interface-json"], cwd=dump, capture_output=True, timeout=300)
            differences = godot_version.api_differences(dump)
        if differences:
            print(f"the extension API of {godot_version.full_version()} differs from godot-cpp's ({godot_version.godot_cpp_status()}) in {', '.join(differences)}: update thirdparty/godot-cpp", file=sys.stderr)
            return 1
        print(f"extension API of {godot_version.full_version()} matches godot-cpp ({godot_version.godot_cpp_status()})")
    print(f"built {OUTPUT}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
