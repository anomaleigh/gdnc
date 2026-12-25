#!/usr/bin/env python3
"""The published release read back, as a user's editor gets it.

Run by the release workflow (.github/workflows/release.yml) after it
publishes, on the packs it published. Each release it uploaded to
(releases_for() in tools/release_publish.py) must hold exactly those packs,
each one's bytes downloaded from the address the editor uses (RELEASES_URL in
bridge/src/gdnc_toolchain.cpp) hashing to the digest of the pack that was
built, with its .sha256 the same as the built one. As the packs were checked before publishing (one VERSION,
one bridge digest), this makes the published ones right too. Each release's
notes must be the tag's, it must be marked a pre-release or not as its
version is, and every link README.md gives into the rolling release must name
a published file.

Usage:
    python3 tools/release_check.py --packs packs --tag v1.0.0 --version 4.8.stable
    python3 tools/release_check.py --self-test

The packs folder needs only the .sha256 files: the digests come from them.
"""

import argparse
import hashlib
import json
import os
import re
import sys
import time
import urllib.request
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from release_publish import releases_for  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
TOOLCHAIN_SOURCE = REPO / "bridge" / "src" / "gdnc_toolchain.cpp"
README = REPO / "README.md"


def releases_url(source):
    """The editor's download address up to the rolling release's Godot
    version ("https://github.com/<owner>/<repo>/releases/download/godot-")."""
    return re.search(r'RELEASES_URL = "([^"]+)";', source)[1]


def expected(packs):
    """{file name: sha256} of every pack and its .sha256, from the .sha256 files in ``packs``."""
    files = {}
    for sha in sorted(packs.glob("*.sha256")):
        digest, name = sha.read_text().split()
        files[name] = digest
        files[sha.name] = hashlib.sha256(sha.read_bytes()).hexdigest()
    return files


def readme_links(text, base):
    """The file names README.md ``text`` links to under ``base`` (a release's download address)."""
    return set(re.findall(re.escape(base) + r"([^)\s/]+)\)", text))


def fetch(url, sink=None, token=None):
    """``url``'s body, fed to ``sink`` in chunks if given (else returned); network errors retried."""
    headers = {"User-Agent": "gdnc-release-check"}
    if token:
        headers["Authorization"] = "Bearer " + token
    for attempt in range(3):
        try:
            with urllib.request.urlopen(urllib.request.Request(url, headers=headers), timeout=120) as response:
                if sink is None:
                    return response.read()
                while chunk := response.read(1 << 20):
                    sink(chunk)
                return None
        except OSError as error:
            if attempt == 2:
                raise
            print(f"retrying {url}: {error}")
            time.sleep(30)


def release_info(repository, tag, token):
    """GitHub's description of the release ``tag`` of ``repository``."""
    return json.loads(fetch(f"https://api.github.com/repos/{repository}/releases/tags/{tag}", token=token))


def check_description(release, heading, prerelease):
    """Problems with a release's notes (which start with ``heading``) and its pre-release mark."""
    tag = release["tag_name"]
    problems = []
    if not (release["body"] or "").replace("\r\n", "\n").startswith(heading + "\n"):
        problems.append(f"{tag}: the notes do not start with {heading!r}")
    if release["prerelease"] != prerelease:
        problems.append(f"{tag}: {'not ' if prerelease else ''}marked as a pre-release")
    return problems


def check_files(release, base, files):
    """Problems with a release's files against ``files``, downloaded from ``base``."""
    tag = release["tag_name"]
    published = {asset["name"] for asset in release["assets"]}
    problems = [f"{tag}: {name} is missing" for name in sorted(files.keys() - published)]
    problems += [f"{tag}: {name} was not built by this release" for name in sorted(published - files.keys())]
    for name in sorted(files.keys() & published):
        digest = hashlib.sha256()
        fetch(base + name, digest.update)
        if digest.hexdigest() != files[name]:
            problems.append(f"{tag}: {name} differs from the file built ({digest.hexdigest()}, built {files[name]})")
        print(f"checked {tag}/{name}")
    return problems


def self_test():
    assert releases_url('static const char *const RELEASES_URL = "https://github.com/o/r/releases/download/godot-";') == "https://github.com/o/r/releases/download/godot-"
    base = "https://github.com/o/r/releases/download/godot-4.8.rc2/"
    text = f"[a.zip]({base}gdnc-addon-4.8.rc2.zip) and [b]({base}x.zip) but not [c](https://github.com/o/r/releases/download/godot-4.7.stable/y.zip)"
    assert readme_links(text, base) == {"gdnc-addon-4.8.rc2.zip", "x.zip"}
    release = {"tag_name": "v1", "body": "## GDNC 1.0.0\r\n\r\nNotes", "prerelease": False}
    assert check_description(release, "## GDNC 1.0.0", False) == []
    assert len(check_description(release, "## GDNC 1.0.0-rc1", True)) == 2
    print("release_check: self-test passed")


def main():
    if sys.argv[1:] == ["--self-test"]:
        self_test()
        return
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--packs", type=Path, required=True, help="the published packs' .sha256 files (the packs themselves may be there too)")
    parser.add_argument("--tag", required=True, help="the version tag released (v1.0.0, v1.0.0-rc1)")
    parser.add_argument("--version", required=True, help="the Godot version the packs are for (4.8.rc2)")
    args = parser.parse_args()
    self_test()
    token = os.environ.get("GH_TOKEN")
    files = expected(args.packs)
    if not files:
        sys.exit(f"no .sha256 files in {args.packs}")
    url = releases_url(TOOLCHAIN_SOURCE.read_text())
    repository = re.match(r"https://github\.com/([^/]+/[^/]+)/releases/download/", url)[1]
    rolling = f"godot-{args.version}"
    problems = []
    for tag, prerelease in releases_for(args.tag, args.version, not release_info(repository, rolling, token)["prerelease"]).items():
        release = release_info(repository, tag, token)
        problems += check_description(release, f"## GDNC {args.tag.removeprefix('v')}", prerelease)
        problems += check_files(release, url.removesuffix("godot-") + tag + "/", files)
    for name in sorted(readme_links(README.read_text(), f"{url}{args.version}/") - files.keys()):
        problems.append(f"README.md links to {rolling}/{name}, which this release did not publish")
    if problems:
        sys.exit("The published release is wrong:\n" + "\n".join(problems))
    print(f"PASS the published release: {len(files)} files, as built")


if __name__ == "__main__":
    main()
