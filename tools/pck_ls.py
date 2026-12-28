#!/usr/bin/env python3
"""List the file entries in a standalone Godot 4 PCK file (format v3 or v4).

GDNC uses this to prove that a compiled export contains no GDScript sources.

Usage:
    python3 tools/pck_ls.py path/to/game.pck

Only unencrypted, standalone (not embedded in an executable) packs are
supported. The layout follows PackedSourcePCK::try_open_pack() in
thirdparty/godot/core/io/file_access_pack.cpp.
"""

import struct
import sys

PACK_HEADER_MAGIC = 0x43504447  # "GDPC"
SUPPORTED_VERSIONS = (3, 4)
PACK_DIR_ENCRYPTED = 1 << 0
PACK_REL_FILEBASE = 1 << 1
PACK_FILE_REMOVAL = 1 << 1


def read(fmt, f):
    """Read one little-endian struct ``fmt`` from ``f`` and return its values."""
    return struct.unpack("<" + fmt, f.read(struct.calcsize("<" + fmt)))


# What a compiled export ships for a script (NO_SOURCE in
# bridge/src/gdnc_export_plugin.cpp).
NO_SOURCE = b"GDNC compiled this script: its source is not in the game.\n"


def script_sources(path):
    """Return the .gd and .gdc files of the PCK at ``path`` that hold a script, not NO_SOURCE."""
    with open(path, "rb") as f:
        sources = []
        for name, offset, size in list_files(path):
            f.seek(offset)
            if name.lower().endswith((".gd", ".gdc")) and f.read(size) != NO_SOURCE:
                sources.append(name)
        return sources


def list_entries(path):
    """Return the paths stored in the PCK at ``path``, skipping removal markers."""
    return [name for name, _, _ in list_files(path)]


def list_files(path):
    """Return the (path, offset, size) of each file in the PCK at ``path``, skipping removal markers."""
    with open(path, "rb") as f:
        (magic,) = read("I", f)
        if magic != PACK_HEADER_MAGIC:
            raise ValueError(f"{path}: not a standalone PCK (bad magic {magic:#x})")
        version, _major, _minor, _patch, flags = read("5I", f)
        if version not in SUPPORTED_VERSIONS:
            raise ValueError(f"{path}: unsupported PCK format version {version}")
        if flags & PACK_DIR_ENCRYPTED:
            raise ValueError(f"{path}: encrypted directories are not supported")
        file_base, dir_offset = read("QQ", f)

        f.seek(dir_offset)
        (file_count,) = read("I", f)
        entries = []
        for _ in range(file_count):
            (length,) = read("I", f)
            # Paths are padded with NUL bytes to a 4-byte boundary.
            name = f.read(length).rstrip(b"\0").decode("utf-8")
            offset, size, _md5, entry_flags = read("QQ16sI", f)
            if not entry_flags & PACK_FILE_REMOVAL:
                entries.append((name, offset + (file_base if flags & PACK_REL_FILEBASE else 0), size))
        return entries


def main():
    if len(sys.argv) != 2:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    try:
        entries = list_entries(sys.argv[1])
    except (OSError, ValueError, struct.error) as error:
        print(f"pck_ls: {error}", file=sys.stderr)
        return 1
    print("\n".join(entries))
    return 0


if __name__ == "__main__":
    sys.exit(main())
