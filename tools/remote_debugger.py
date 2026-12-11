#!/usr/bin/env python3
"""A minimal stand-in for the Godot editor's debugger, for tests.

A game run with `--remote-debug tcp://127.0.0.1:<port>` connects to the
editor and talks to it in messages: each one is a Variant Array, encoded as
in core/io/marshalls.cpp and preceded by its size (core/debugger/
remote_debugger_peer.cpp). Both sides send [name, thread id, data]
(RemoteDebugger::_put_msg() and _poll_messages()).

This module encodes and decodes the Variant types the debugger's messages
use, and DebuggerServer accepts a game's connection and exchanges messages
with it. tools/debugger_check.py uses it to stop compiled code at
breakpoints, read its stack and locals, step, and read profiler data.

Usage:
    python3 tools/remote_debugger.py --self-test
"""

import socket
import struct
import sys

# Variant::Type values (core/variant/variant.h).
NIL, BOOL, INT, FLOAT, STRING = 0, 1, 2, 3, 4
VECTOR2, VECTOR2I = 5, 6
STRING_NAME, NODE_PATH = 21, 22
OBJECT, DICTIONARY, ARRAY = 24, 27, 28
PACKED_BYTE_ARRAY, PACKED_INT32_ARRAY, PACKED_INT64_ARRAY = 29, 30, 31
PACKED_FLOAT32_ARRAY, PACKED_FLOAT64_ARRAY, PACKED_STRING_ARRAY = 32, 33, 34

FLAG_64 = 1 << 16  # INT and FLOAT: 64-bit value. OBJECT: sent as its ID.
TYPE_MASK = 0xFF


class ObjectID(int):
    """An object, which the debugger sends as its instance ID."""


class TypedArray(list):
    """An Array typed with a builtin type (Array[int]): its elements, and
    the type (a Variant.Type), which equality compares too."""

    def __init__(self, element_type, items):
        super().__init__(items)
        self.element_type = element_type

    def __eq__(self, other):
        return isinstance(other, TypedArray) and self.element_type == other.element_type and list.__eq__(self, other)

    def __ne__(self, other):
        return not self == other

    __hash__ = None

    def __repr__(self):
        return f"TypedArray({self.element_type}, {list.__repr__(self)})"


def _pad(length):
    return b"\0" * ((4 - length % 4) % 4)


def _encode_string(text):
    data = text.encode("utf-8")
    return struct.pack("<I", len(data)) + data + _pad(len(data))


def encode(value):
    """Encode ``value`` (None, bool, int, float, str, list, dict) as a Variant."""
    if value is None:
        return struct.pack("<I", NIL)
    if isinstance(value, bool):
        return struct.pack("<II", BOOL, int(value))
    if isinstance(value, int):
        if -(1 << 31) <= value < (1 << 31):
            return struct.pack("<Ii", INT, value)
        return struct.pack("<Iq", INT | FLAG_64, value)
    if isinstance(value, float):
        return struct.pack("<Id", FLOAT | FLAG_64, value)
    if isinstance(value, str):
        return struct.pack("<I", STRING) + _encode_string(value)
    if isinstance(value, (list, tuple)):
        return struct.pack("<II", ARRAY, len(value)) + b"".join(encode(item) for item in value)
    if isinstance(value, dict):
        return struct.pack("<II", DICTIONARY, len(value)) + b"".join(encode(k) + encode(v) for k, v in value.items())
    raise TypeError(f"cannot encode {type(value).__name__}")


def decode(data, offset=0):
    """Decode one Variant from ``data`` at ``offset``; return (value, next offset)."""
    (header,) = struct.unpack_from("<I", data, offset)
    offset += 4
    kind = header & TYPE_MASK
    if kind == NIL:
        return None, offset
    if kind == BOOL:
        return bool(struct.unpack_from("<I", data, offset)[0]), offset + 4
    if kind == INT:
        if header & FLAG_64:
            return struct.unpack_from("<q", data, offset)[0], offset + 8
        return struct.unpack_from("<i", data, offset)[0], offset + 4
    if kind == FLOAT:
        if header & FLAG_64:
            return struct.unpack_from("<d", data, offset)[0], offset + 8
        return struct.unpack_from("<f", data, offset)[0], offset + 4
    if kind in (STRING, STRING_NAME):
        (length,) = struct.unpack_from("<I", data, offset)
        offset += 4
        return data[offset:offset + length].decode("utf-8"), offset + length + len(_pad(length))
    if kind == NODE_PATH:
        # The new format (marshalls.cpp): name and subname counts, flags (1:
        # absolute), then each name as a string; returned as its text.
        names, subnames, flags = struct.unpack_from("<III", data, offset)
        offset += 12
        parts = []
        for _ in range((names & 0x7FFFFFFF) + subnames + (1 if flags & 2 else 0)):
            (length,) = struct.unpack_from("<I", data, offset)
            offset += 4
            parts.append(data[offset:offset + length].decode("utf-8"))
            offset += length + len(_pad(length))
        count = names & 0x7FFFFFFF
        text = "/".join(parts[:count]) + "".join(":" + part for part in parts[count:])
        return ("/" if flags & 1 else "") + text, offset
    if kind == VECTOR2:
        return struct.unpack_from("<ff", data, offset), offset + 8
    if kind == VECTOR2I:
        return struct.unpack_from("<ii", data, offset), offset + 8
    if kind == OBJECT:
        if header & FLAG_64:
            return ObjectID(struct.unpack_from("<Q", data, offset)[0]), offset + 8
        raise ValueError("full objects are not supported; the debugger sends objects as IDs")
    if kind == ARRAY:
        # A builtin element type (Array[int]) comes first (_decode_container_type()).
        typed = (header >> 16) & 0b11
        if typed > 1:
            raise ValueError("arrays typed with a class or script are not supported")
        element_type = None
        if typed:
            (element_type,) = struct.unpack_from("<i", data, offset)
            offset += 4
        (count,) = struct.unpack_from("<I", data, offset)
        offset += 4
        items = []
        for _ in range(count & 0x7FFFFFFF):
            item, offset = decode(data, offset)
            items.append(item)
        return (items if element_type is None else TypedArray(element_type, items)), offset
    if kind == DICTIONARY:
        (count,) = struct.unpack_from("<I", data, offset)
        offset += 4
        if header & (0b1111 << 16):
            raise ValueError("typed dictionaries are not supported")
        result = {}
        for _ in range(count & 0x7FFFFFFF):
            key, offset = decode(data, offset)
            value, offset = decode(data, offset)
            result[key if not isinstance(key, list) else tuple(key)] = value
        return result, offset
    if kind == PACKED_STRING_ARRAY:
        (count,) = struct.unpack_from("<I", data, offset)
        offset += 4
        items = []
        for _ in range(count):
            (length,) = struct.unpack_from("<I", data, offset)
            offset += 4
            items.append(data[offset:offset + length].decode("utf-8"))
            offset += length + len(_pad(length))
        return items, offset
    if kind in (PACKED_BYTE_ARRAY, PACKED_INT32_ARRAY, PACKED_INT64_ARRAY, PACKED_FLOAT32_ARRAY, PACKED_FLOAT64_ARRAY):
        (count,) = struct.unpack_from("<I", data, offset)
        offset += 4
        size, fmt = {PACKED_BYTE_ARRAY: (1, "B"), PACKED_INT32_ARRAY: (4, "i"), PACKED_INT64_ARRAY: (8, "q"),
                     PACKED_FLOAT32_ARRAY: (4, "f"), PACKED_FLOAT64_ARRAY: (8, "d")}[kind]
        items = list(struct.unpack_from(f"<{count}{fmt}", data, offset))
        return items, offset + count * size + len(_pad(count * size))
    raise ValueError(f"unsupported Variant type {kind}")


class DebuggerServer:
    """Listens on a local port; accept() waits for the game's connection."""

    def __init__(self):
        self.listener = socket.create_server(("127.0.0.1", 0))
        self.port = self.listener.getsockname()[1]
        self.connection = None
        self.buffer = b""

    def accept(self, timeout):
        self.listener.settimeout(timeout)
        self.connection, _ = self.listener.accept()

    def send(self, command, data=(), thread=1):
        """Send ``command`` with the Array ``data`` to the game's thread ``thread`` (1: the main thread)."""
        payload = encode([command, thread, list(data)])
        self.connection.sendall(struct.pack("<I", len(payload)) + payload)

    def receive(self, timeout):
        """The next message from the game, as (name, data); None once it disconnects."""
        self.connection.settimeout(timeout)
        while True:
            if len(self.buffer) >= 4:
                (size,) = struct.unpack_from("<I", self.buffer)
                if len(self.buffer) >= 4 + size:
                    message, _ = decode(self.buffer[4:4 + size])
                    self.buffer = self.buffer[4 + size:]
                    return message[0], message[2]
            chunk = self.connection.recv(1 << 16)
            if not chunk:
                return None
            self.buffer += chunk

    def wait_for(self, name, timeout):
        """Skip messages until one called ``name``; return its data, or None if the game disconnects first."""
        while True:
            message = self.receive(timeout)
            if message is None:
                return None
            if message[0] == name:
                return message[1]

    def close(self):
        if self.connection is not None:
            self.connection.close()
        self.listener.close()


def self_test():
    """Round-trip the types the debugger's messages use, and a known engine encoding."""
    for value in (None, True, 7, -3, 1 << 40, 2.5, "héllo", [1, "a", [None]], {"k": [1, 2]}):
        decoded, end = decode(encode(value))
        assert decoded == value, (value, decoded)
        assert end == len(encode(value))
    # ["stack_dump", 1, [3, "res://a.gd", 4, "f"]] as Godot encodes it: 32-bit ints, padded strings.
    engine = encode(["stack_dump", 1, [3, "res://a.gd", 4, "f"]])
    assert engine[:8] == struct.pack("<II", ARRAY, 3)
    assert decode(struct.pack("<IQ", OBJECT | FLAG_64, 99))[0] == 99
    # Array[int] [5, 6]: builtin element type (1 << 16), the type, then the count.
    typed = decode(struct.pack("<IiIIiIi", ARRAY | (1 << 16), INT, 2, INT, 5, INT, 6))[0]
    assert typed == TypedArray(INT, [5, 6]) and typed != [5, 6] and typed != TypedArray(BOOL, [5, 6]), typed
    print("PASS self-test")


if __name__ == "__main__":
    if "--self-test" in sys.argv:
        self_test()
    sys.exit(0)
