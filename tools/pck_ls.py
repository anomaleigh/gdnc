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
PACK_FILE_REMOVAL = 1 << 1


def read(fmt, f):
    """Read one little-endian struct ``fmt`` from ``f`` and return its values."""
    return struct.unpack("<" + fmt, f.read(struct.calcsize("<" + fmt)))


def list_entries(path):
    """Return the paths stored in the PCK at ``path``, skipping removal markers."""
    with open(path, "rb") as f:
        (magic,) = read("I", f)
        if magic != PACK_HEADER_MAGIC:
            raise ValueError(f"{path}: not a standalone PCK (bad magic {magic:#x})")
        version, _major, _minor, _patch, flags = read("5I", f)
        if version not in SUPPORTED_VERSIONS:
            raise ValueError(f"{path}: unsupported PCK format version {version}")
        if flags & PACK_DIR_ENCRYPTED:
            raise ValueError(f"{path}: encrypted directories are not supported")
        _file_base, dir_offset = read("QQ", f)

        f.seek(dir_offset)
        (file_count,) = read("I", f)
        entries = []
        for _ in range(file_count):
            (length,) = read("I", f)
            # Paths are padded with NUL bytes to a 4-byte boundary.
            name = f.read(length).rstrip(b"\0").decode("utf-8")
            _offset, _size, _md5, entry_flags = read("QQ16sI", f)
            if not entry_flags & PACK_FILE_REMOVAL:
                entries.append(name)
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
