#!/usr/bin/env python3
"""Inspect a WebAssembly binary and verify zero link-time imports."""

import sys
from pathlib import Path

SECTION_NAMES = {
    0: "custom",
    1: "type",
    2: "import",
    3: "function",
    4: "table",
    5: "memory",
    6: "global",
    7: "export",
    8: "start",
    9: "element",
    10: "code",
    11: "data",
    12: "data_count",
}

IMPORT_KINDS = {
    0: "func",
    1: "table",
    2: "memory",
    3: "global",
}


def read_uleb128(data: bytes, pos: int) -> tuple[int, int]:
    value = 0
    shift = 0
    while True:
        if pos >= len(data):
            raise ValueError("unexpected EOF in ULEB128")
        byte = data[pos]
        pos += 1
        value |= (byte & 0x7F) << shift
        if (byte & 0x80) == 0:
            return value, pos
        shift += 7
        if shift > 35:
            raise ValueError("ULEB128 overflow")


def read_name(data: bytes, pos: int) -> tuple[str, int]:
    length, pos = read_uleb128(data, pos)
    if pos + length > len(data):
        raise ValueError("unexpected EOF in name")
    raw = data[pos : pos + length]
    return raw.decode("utf-8", errors="replace"), pos + length


def skip_limits(data: bytes, pos: int) -> int:
    flags = data[pos]
    pos += 1
    _, pos = read_uleb128(data, pos)
    if flags & 0x01:
        _, pos = read_uleb128(data, pos)
    return pos


def parse_imports(payload: bytes) -> list[tuple[str, str, str]]:
    pos = 0
    count, pos = read_uleb128(payload, pos)
    imports: list[tuple[str, str, str]] = []
    for _ in range(count):
        module, pos = read_name(payload, pos)
        field, pos = read_name(payload, pos)
        kind_byte = payload[pos]
        pos += 1
        kind = IMPORT_KINDS.get(kind_byte, f"kind({kind_byte})")
        if kind_byte == 0:
            _, pos = read_uleb128(payload, pos)
        elif kind_byte == 1:
            pos += 1
            pos = skip_limits(payload, pos)
        elif kind_byte == 2:
            pos = skip_limits(payload, pos)
        elif kind_byte == 3:
            pos += 2
        else:
            raise ValueError(f"unknown import kind {kind_byte}")
        imports.append((module, field, kind))
    return imports


def parse_exports(payload: bytes) -> list[tuple[str, str]]:
    pos = 0
    count, pos = read_uleb128(payload, pos)
    exports: list[tuple[str, str]] = []
    for _ in range(count):
        name, pos = read_name(payload, pos)
        kind_byte = payload[pos]
        pos += 1
        _, pos = read_uleb128(payload, pos)
        exports.append((name, IMPORT_KINDS.get(kind_byte, f"kind({kind_byte})")))
    return exports


def main() -> int:
    if len(sys.argv) != 2:
        print(f"usage: {sys.argv[0]} <file.wasm>", file=sys.stderr)
        return 2

    path = Path(sys.argv[1])
    data = path.read_bytes()
    if len(data) < 8 or data[:4] != b"\x00asm":
        print(f"error: {path} is not a valid WebAssembly binary", file=sys.stderr)
        return 1

    version = int.from_bytes(data[4:8], "little")
    pos = 8
    imports: list[tuple[str, str, str]] = []
    exports: list[tuple[str, str]] = []
    sections: list[tuple[str, int]] = []

    while pos < len(data):
        sec_id = data[pos]
        pos += 1
        sec_len, pos = read_uleb128(data, pos)
        if pos + sec_len > len(data):
            print(f"error: truncated section {sec_id}", file=sys.stderr)
            return 1
        payload = data[pos : pos + sec_len]
        pos += sec_len
        sections.append((SECTION_NAMES.get(sec_id, f"sec({sec_id})"), sec_len))
        if sec_id == 2:
            imports.extend(parse_imports(payload))
        elif sec_id == 7:
            exports.extend(parse_exports(payload))

    print(f"wasm32 binary: {path} (version={version}, size={len(data)} bytes)")
    print("sections: " + ", ".join(f"{name}={size}B" for name, size in sections))
    print(f"imports: {len(imports)}")
    for module, field, kind in imports:
        print(f"  IMPORT {kind}: {module}.{field}")
    print(f"exports: {len(exports)} ({', '.join(name for name, _ in exports)})")

    if imports:
        print("FAIL: freestanding wasm32 binary contains unresolved imports", file=sys.stderr)
        return 1
    if not exports:
        print("FAIL: wasm32 binary exports no symbols", file=sys.stderr)
        return 1

    print("OK: zero imports verified")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
