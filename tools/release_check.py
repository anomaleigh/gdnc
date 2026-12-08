#!/usr/bin/env python3
"""The published release read back, as a user's editor gets it.

Run by the release workflow (.github/workflows/release.yml) after it
publishes, on the packs it published. Each release it uploaded to (the
rolling release godot-<Godot version>, and a final version's own tag
release) must hold exactly those packs, each one's bytes downloaded from the
address the editor uses (RELEASES_URL in bridge/src/gdnc_toolchain.cpp)
hashing to the digest of the pack that was built, with its .sha256 the same
as the built one. As the packs were checked before publishing (one VERSION,
one bridge digest), this makes the published ones right too. The rolling
release's notes must be the tag's, and every link README.md gives into the
rolling release must name a published file.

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


def check_release(repository, tag, base, files, token):
    """Problems with the release ``tag`` of ``repository``: its files against ``files``, downloaded from ``base``."""
    release = json.loads(fetch(f"https://api.github.com/repos/{repository}/releases/tags/{tag}", token=token))
    published = {asset["name"] for asset in release["assets"]}
    problems = [f"{tag}: {name} is missing" for name in sorted(files.keys() - published)]
    problems += [f"{tag}: {name} was not built by this release" for name in sorted(published - files.keys())]
    for name in sorted(files.keys() & published):
        digest = hashlib.sha256()
        fetch(base + name, digest.update)
        if digest.hexdigest() != files[name]:
            problems.append(f"{tag}: {name} differs from the file built ({digest.hexdigest()}, built {files[name]})")
        print(f"checked {tag}/{name}")
    return problems, release


def self_test():
    assert releases_url('static const char *const RELEASES_URL = "https://github.com/o/r/releases/download/godot-";') == "https://github.com/o/r/releases/download/godot-"
    base = "https://github.com/o/r/releases/download/godot-4.8.rc2/"
    text = f"[a.zip]({base}gdnc-addon-4.8.rc2.zip) and [b]({base}x.zip) but not [c](https://github.com/o/r/releases/download/godot-4.7.stable/y.zip)"
    assert readme_links(text, base) == {"gdnc-addon-4.8.rc2.zip", "x.zip"}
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
    problems, release = check_release(repository, rolling, f"{url}{args.version}/", files, token)
    heading = f"## GDNC {args.tag.removeprefix('v')}\n"
    if not (release["body"] or "").replace("\r\n", "\n").startswith(heading):
        problems.append(f"{rolling}: the notes do not start with {heading.strip()!r}")
    for name in sorted(readme_links(README.read_text(), f"{url}{args.version}/") - files.keys()):
        problems.append(f"README.md links to {rolling}/{name}, which this release did not publish")
    # A final version is in its tag's own release too; a release candidate only in the rolling one.
    if "-rc" not in args.tag:
        problems += check_release(repository, args.tag, url.removesuffix("godot-") + args.tag + "/", files, token)[0]
    if problems:
        sys.exit("The published release is wrong:\n" + "\n".join(problems))
    print(f"PASS the published release: {len(files)} files, as built")


if __name__ == "__main__":
    main()
