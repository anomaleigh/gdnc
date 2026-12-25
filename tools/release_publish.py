#!/usr/bin/env python3
"""Publish the packs a release built, with GitHub's `gh`.

Run by the release workflow (.github/workflows/release.yml). A final version
(tag v1.0.0) goes to its tag's own release, which keeps its packs, and to the
rolling release godot-<Godot version>, which every editor on that Godot
version downloads from (bridge/src/gdnc_toolchain.cpp). A release candidate
(v1.0.0-rc1) goes to the rolling release, as a pre-release, until a final
version is there; from then on only to its own tag's release, as a
pre-release, so that it never replaces the packs people's games are built with.

Run again after a failure, it finishes the work: a release already there is
filled, not created again.

Usage:
    GH_TOKEN=... python3 tools/release_publish.py --packs packs --tag v1.0.0 --version 4.8.stable --notes notes.md --commit <sha>
    python3 tools/release_publish.py --self-test
"""

import argparse
import json
import subprocess
import sys
from pathlib import Path


def releases_for(tag, version, rolling_is_final):
    """{release: whether it is a pre-release} that version tag ``tag`` publishes to, in order."""
    rolling = f"godot-{version}"
    if "-rc" not in tag:
        return {tag: False, rolling: False}
    return {tag: True} if rolling_is_final else {rolling: True}


def publish(gh, packs, tag, version, notes, commit):
    """Upload the files ``packs`` to the releases of ``tag``; ``gh`` runs one gh command and returns its output."""
    rolling = f"godot-{version}"
    there = {release["tagName"]: release["isPrerelease"] for release in json.loads(gh("release", "list", "--limit", "1000", "--json", "tagName,isPrerelease"))}
    for release, prerelease in releases_for(tag, version, there.get(rolling) is False).items():
        mark = f"--prerelease={str(prerelease).lower()}"
        # Never "latest": that is a version's own release.
        latest = ["--latest=false"] if release == rolling or prerelease else []
        if release not in there:
            title = f"GDNC for Godot {version}" if release == rolling else f"GDNC {tag} (Godot {version})"
            gh("release", "create", release, "--target", commit, "--title", title, "--notes-file", notes, mark, *latest)
        gh("release", "upload", release, *packs, "--clobber")
        # Last: a rolling release is final only once it has a final version's packs.
        gh("release", "edit", release, "--notes-file", notes, mark, *latest)
        print(f"published {len(packs)} files to {release}")


class FakeGitHub:
    """The releases a run of gh commands leaves: {tag: {"pre": bool, "files": {name: uploaded by}}}."""

    def __init__(self):
        self.releases = {}
        self.uploader = ""
        self.fail_upload_to = None

    def __call__(self, command, action, *args):
        assert command == "release"
        if action == "list":
            return json.dumps([{"tagName": tag, "isPrerelease": release["pre"]} for tag, release in self.releases.items()])
        tag, options = args[0], args[1:]
        if action == "create":
            assert tag not in self.releases, f"a release with the same tag name already exists: {tag}"
            self.releases[tag] = {"pre": None, "files": {}}
        elif action == "upload":
            if tag == self.fail_upload_to:
                raise subprocess.CalledProcessError(1, "gh")
            assert "--clobber" in options
            self.releases[tag]["files"].update({name: self.uploader for name in options if not name.startswith("--")})
            return ""
        assert ("--latest=false" in options) == (tag.startswith("godot-") or "-rc" in tag)
        self.releases[tag]["pre"] = "--prerelease=true" in options
        return ""


def self_test():
    github = FakeGitHub()

    def release(tag):
        github.uploader = tag
        publish(github, ["a.zip"], tag, "4.8.stable", "notes.md", "sha")

    def state():
        return {tag: (release["pre"], release["files"].get("a.zip")) for tag, release in github.releases.items()}

    # Candidates share the rolling release until a final version is there.
    release("v1.0.0-rc1")
    release("v1.0.0-rc2")
    assert state() == {"godot-4.8.stable": (True, "v1.0.0-rc2")}, state()
    # A final version whose upload fails, run again: finished, and no longer a pre-release.
    github.fail_upload_to = "godot-4.8.stable"
    try:
        release("v1.0.0")
        raise AssertionError("the failed upload was not reported")
    except subprocess.CalledProcessError:
        pass
    assert state() == {"godot-4.8.stable": (True, "v1.0.0-rc2"), "v1.0.0": (False, "v1.0.0")}, state()
    github.fail_upload_to = None
    release("v1.0.0")
    final = {"godot-4.8.stable": (False, "v1.0.0"), "v1.0.0": (False, "v1.0.0")}
    assert state() == final, state()
    # A later candidate leaves both alone.
    release("v1.0.1-rc1")
    assert state() == {**final, "v1.0.1-rc1": (True, "v1.0.1-rc1")}, state()
    release("v1.0.1")
    assert state()["godot-4.8.stable"] == (False, "v1.0.1") and state()["v1.0.0"] == (False, "v1.0.0"), state()
    print("release_publish: self-test passed")


def main():
    if sys.argv[1:] == ["--self-test"]:
        self_test()
        return
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--packs", type=Path, required=True, help="the folder of the files to publish")
    parser.add_argument("--tag", required=True, help="the version tag released (v1.0.0, v1.0.0-rc1)")
    parser.add_argument("--version", required=True, help="the Godot version the packs are for (4.8.stable)")
    parser.add_argument("--notes", required=True, help="the release notes' file")
    parser.add_argument("--commit", required=True, help="the commit a new release's tag is made on")
    args = parser.parse_args()
    packs = sorted(str(pack) for pack in args.packs.iterdir())
    if not packs:
        sys.exit(f"no files in {args.packs}")

    def gh(*command):
        return subprocess.run(["gh", *command], check=True, stdout=subprocess.PIPE, text=True).stdout

    publish(gh, packs, args.tag, args.version, args.notes, args.commit)


if __name__ == "__main__":
    main()
