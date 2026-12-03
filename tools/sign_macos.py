#!/usr/bin/env python3
"""Sign and notarise the macOS host pack (requirements.md §8.6).

Signs the programs in the toolchain folder (tools/package_toolchain.py),
gdnc and zig, with a Developer ID, the hardened runtime and a secure
timestamp; rewrites the host pack from the signed folder; then submits the
pack to Apple's notary service and waits for its verdict.

A notarised zip cannot be stapled (only apps, disk images and installer
packages can), so Gatekeeper confirms the notarisation online the first
time each program runs. The plugin unpacks the zip itself, which sets no
quarantine flag, so most users never see that check either way.

Reads from the environment:
    GDNC_SIGN_IDENTITY     a Developer ID Application identity in the
                           keychain, e.g. "Developer ID Application: Name (TEAMID)"
    GDNC_NOTARY_PROFILE    a notarytool keychain profile
                           (xcrun notarytool store-credentials)
    GDNC_NOTARY_KEYCHAIN   the keychain holding that profile (optional)

Without GDNC_SIGN_IDENTITY the programs are ad-hoc signed and nothing is
notarised: the packs work on the machine that unpacks them, and
docs/exporting.md says how to clear quarantine when testing a downloaded one.

Usage:
    python3 tools/sign_macos.py
"""

import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from package_toolchain import OUT_ROOT, bundle_name, write_host_pack  # noqa: E402

# gdnc is a Godot editor build: it loads the project's GDExtension libraries
# (other developers' code, signed by them or not at all), which the hardened
# runtime's library validation would refuse.
ENTITLEMENTS = """<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>com.apple.security.cs.disable-library-validation</key>
	<true/>
</dict>
</plist>
"""


def run(command):
    """Run ``command``, echoing it; stop on failure."""
    print("+ " + " ".join(command), flush=True)
    result = subprocess.run(command, capture_output=True, text=True)
    print(result.stdout + result.stderr, end="", flush=True)
    if result.returncode != 0:
        raise SystemExit(f"{command[0]} failed (exit code {result.returncode})")
    return result.stdout


def sign(program, identity, entitlements=None):
    """Sign ``program``: with ``identity``, the hardened runtime and a timestamp; or ad hoc."""
    if identity is None:
        run(["codesign", "--force", "--sign", "-", str(program)])
        return
    command = ["codesign", "--force", "--options", "runtime", "--timestamp", "--sign", identity]
    if entitlements is not None:
        command += ["--entitlements", str(entitlements)]
    run(command + [str(program)])
    run(["codesign", "--verify", "--strict", "--verbose=2", str(program)])


def notarise(pack, profile, keychain):
    """Submit ``pack`` to the notary service and wait; stop unless Apple accepts it."""
    command = ["xcrun", "notarytool", "submit", str(pack), "--keychain-profile", profile, "--wait"]
    if keychain:
        command += ["--keychain", keychain]
    output = run(command)
    if "status: Accepted" not in output:
        raise SystemExit(f"notarisation of {pack.name} was not accepted; see `xcrun notarytool log <id>` for why")


def main():
    folder = OUT_ROOT / bundle_name()
    if not (folder / "gdnc").exists():
        raise SystemExit(f"{folder} has no gdnc; run tools/package_toolchain.py first")
    if (folder / "zig").is_symlink() or (folder / "zig" / "zig").is_symlink():
        raise SystemExit("the toolchain links the installed zig (--link-zig); package it with a copy to sign it")
    zig = folder / "zig" / "zig"
    identity = os.environ.get("GDNC_SIGN_IDENTITY") or None
    profile = os.environ.get("GDNC_NOTARY_PROFILE")
    if identity is None:
        print("GDNC_SIGN_IDENTITY is not set: signing ad hoc, not notarising")
    with tempfile.TemporaryDirectory() as scratch:
        entitlements = Path(scratch) / "gdnc.entitlements"
        entitlements.write_text(ENTITLEMENTS)
        sign(folder / "gdnc", identity, entitlements)
    sign(zig, identity)
    pack = write_host_pack(folder, OUT_ROOT)
    print(f"wrote {pack}")
    if identity is not None:
        if not profile:
            raise SystemExit("GDNC_SIGN_IDENTITY is set but GDNC_NOTARY_PROFILE is not")
        notarise(pack, profile, os.environ.get("GDNC_NOTARY_KEYCHAIN"))
        print(f"notarised {pack.name}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
