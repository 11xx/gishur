#!/usr/bin/env python3
"""Freestanding WebAssembly binary budget, import-allowlist, and export verifier.

Pure Python (standard library only, zero external dependencies). Parses the
WebAssembly binary format directly to inspect section sizes, all import entries
(functions, tables, memories, globals, tags), and all export entries.

Designed to enforce locked invariant L8 (zero unintended env.memcpy/env.memset/
libm/libc/WASI libcalls) and strict byte ceilings for freestanding WASM modules.
"""

from __future__ import annotations

import argparse
import json
import sys
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import Dict, List, Optional, Sequence, Set, Tuple

WASM_MAGIC = b"\x00asm"
WASM_VERSION = b"\x01\x00\x00\x00"

SECTION_NAMES: Dict[int, str] = {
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
    13: "tag",
}

IMPORT_KINDS: Dict[int, str] = {
    0x00: "func",
    0x01: "table",
    0x02: "memory",
    0x03: "global",
    0x04: "tag",
}

EXPORT_KINDS: Dict[int, str] = {
    0x00: "func",
    0x01: "table",
    0x02: "memory",
    0x03: "global",
    0x04: "tag",
}

FORBIDDEN_MEM_LIBCALLS = {
    "memcpy",
    "memset",
    "memmove",
    "memcmp",
    "bcmp",
    "bzero",
    "strlen",
    "strcmp",
    "strncmp",
    "strcpy",
    "strncpy",
    "malloc",
    "calloc",
    "realloc",
    "free",
    "abort",
    "exit",
    "__assert_fail",
}

FORBIDDEN_MATH_LIBCALLS = {
    "roundf",
    "round",
    "fmaxf",
    "fmax",
    "fminf",
    "fmin",
    "floorf",
    "floor",
    "ceilf",
    "ceil",
    "truncf",
    "trunc",
    "lroundf",
    "lround",
    "fabsf",
    "fabs",
    "sqrtf",
    "sqrt",
    "hypotf",
    "sinf",
    "cosf",
    "tanf",
    "powf",
    "expf",
    "logf",
}


class WasmParseError(ValueError):
    """Raised when a WebAssembly binary is truncated or structurally invalid."""


@dataclass(frozen=True)
class WasmImport:
    module: str
    name: str
    kind: str

    @property
    def qualified(self) -> str:
        return f"{self.module}.{self.name}"


@dataclass(frozen=True)
class WasmExport:
    name: str
    kind: str
    index: int


@dataclass(frozen=True)
class WasmSectionInfo:
    section_id: int
    name: str
    payload_bytes: int
    total_bytes: int


@dataclass
class WasmModuleSummary:
    path: str
    byte_size: int
    sections: List[WasmSectionInfo]
    imports: List[WasmImport]
    exports: List[WasmExport]


def _read_u8(data: bytes, offset: int) -> Tuple[int, int]:
    if offset >= len(data):
        raise WasmParseError(f"unexpected EOF at byte {offset}")
    return data[offset], offset + 1


def _read_uleb128(data: bytes, offset: int, max_bits: int = 32) -> Tuple[int, int]:
    result = 0
    shift = 0
    while True:
        byte, offset = _read_u8(data, offset)
        result |= (byte & 0x7F) << shift
        if (byte & 0x80) == 0:
            if shift > max_bits:
                raise WasmParseError(f"LEB128 integer overflow near byte {offset}")
            return result, offset
        shift += 7
        if shift >= max_bits + 7:
            raise WasmParseError(f"unterminated LEB128 integer near byte {offset}")


def _read_name(data: bytes, offset: int) -> Tuple[str, int]:
    length, offset = _read_uleb128(data, offset)
    end = offset + length
    if end > len(data):
        raise WasmParseError(f"UTF-8 name truncated at byte {offset} (length {length})")
    try:
        text = data[offset:end].decode("utf-8")
    except UnicodeDecodeError as exc:
        raise WasmParseError(f"invalid UTF-8 name at byte {offset}: {exc}") from exc
    return text, end


def _skip_limits(data: bytes, offset: int) -> int:
    flags, offset = _read_u8(data, offset)
    # Bit 0: has max, Bit 1: shared, Bit 2: memory64 (u64 limits).
    max_bits = 64 if (flags & 0x04) else 32
    _, offset = _read_uleb128(data, offset, max_bits=max_bits)
    if flags & 0x01:
        _, offset = _read_uleb128(data, offset, max_bits=max_bits)
    return offset


def _skip_valtype(data: bytes, offset: int) -> int:
    b, offset = _read_u8(data, offset)
    # Typed reference types (0x63 / 0x64) carry a heaptype LEB128.
    if b in (0x63, 0x64):
        _, offset = _read_uleb128(data, offset)
    return offset


def _parse_import_section(data: bytes, start: int, end: int) -> List[WasmImport]:
    count, cursor = _read_uleb128(data, start)
    imports: List[WasmImport] = []
    for _ in range(count):
        module, cursor = _read_name(data, cursor)
        field, cursor = _read_name(data, cursor)
        kind_byte, cursor = _read_u8(data, cursor)
        kind = IMPORT_KINDS.get(kind_byte)
        if kind is None:
            raise WasmParseError(f"unknown import kind 0x{kind_byte:02x} for {module}.{field}")
        if kind_byte == 0x00:  # func: typeidx
            _, cursor = _read_uleb128(data, cursor)
        elif kind_byte == 0x01:  # table: reftype + limits
            cursor = _skip_valtype(data, cursor)
            cursor = _skip_limits(data, cursor)
        elif kind_byte == 0x02:  # memory: limits
            cursor = _skip_limits(data, cursor)
        elif kind_byte == 0x03:  # global: valtype + mutability
            cursor = _skip_valtype(data, cursor)
            _, cursor = _read_u8(data, cursor)
        elif kind_byte == 0x04:  # tag: attribute + typeidx
            _, cursor = _read_u8(data, cursor)
            _, cursor = _read_uleb128(data, cursor)
        imports.append(WasmImport(module=module, name=field, kind=kind))
    if cursor != end:
        raise WasmParseError(f"import section length mismatch: parsed to {cursor}, expected {end}")
    return imports


def _parse_export_section(data: bytes, start: int, end: int) -> List[WasmExport]:
    count, cursor = _read_uleb128(data, start)
    exports: List[WasmExport] = []
    for _ in range(count):
        field, cursor = _read_name(data, cursor)
        kind_byte, cursor = _read_u8(data, cursor)
        kind = EXPORT_KINDS.get(kind_byte, f"unknown_0x{kind_byte:02x}")
        idx, cursor = _read_uleb128(data, cursor)
        exports.append(WasmExport(name=field, kind=kind, index=idx))
    if cursor != end:
        raise WasmParseError(f"export section length mismatch: parsed to {cursor}, expected {end}")
    return exports


def parse_wasm(path: Path) -> WasmModuleSummary:
    data = path.read_bytes()
    if len(data) < 8 or data[:4] != WASM_MAGIC:
        raise WasmParseError(f"{path}: invalid WebAssembly magic header")
    if data[4:8] != WASM_VERSION:
        raise WasmParseError(f"{path}: unsupported WebAssembly version {data[4:8]!r}")

    cursor = 8
    sections: List[WasmSectionInfo] = []
    imports: List[WasmImport] = []
    exports: List[WasmExport] = []

    while cursor < len(data):
        sec_start = cursor
        sec_id, cursor = _read_u8(data, cursor)
        payload_len, cursor = _read_uleb128(data, cursor)
        payload_start = cursor
        payload_end = payload_start + payload_len
        if payload_end > len(data):
            raise WasmParseError(
                f"{path}: section {sec_id} truncated (declared {payload_len} bytes at offset {payload_start})"
            )

        sec_name = SECTION_NAMES.get(sec_id, f"section_{sec_id}")
        if sec_id == 0:
            custom_name, _ = _read_name(data, payload_start)
            sec_name = f"custom:{custom_name}"
        elif sec_id == 2:
            imports = _parse_import_section(data, payload_start, payload_end)
        elif sec_id == 7:
            exports = _parse_export_section(data, payload_start, payload_end)

        sections.append(
            WasmSectionInfo(
                section_id=sec_id,
                name=sec_name,
                payload_bytes=payload_len,
                total_bytes=payload_end - sec_start,
            )
        )
        cursor = payload_end

    return WasmModuleSummary(
        path=str(path),
        byte_size=len(data),
        sections=sections,
        imports=imports,
        exports=exports,
    )


def classify_unintended_import(imp: WasmImport) -> Optional[str]:
    """Return a targeted L8 diagnostic when an import looks like a compiler/libc/WASI leak."""
    if imp.module.startswith("wasi"):
        return f"WASI import {imp.qualified} ({imp.kind}): module is not freestanding"
    if imp.module == "env":
        if imp.name in FORBIDDEN_MEM_LIBCALLS:
            return (
                f"unintended libc/memory import {imp.qualified}: "
                "compile with -mbulk-memory or provide host mem* definitions"
            )
        if imp.name in FORBIDDEN_MATH_LIBCALLS:
            return (
                f"unintended libm libcall {imp.qualified}: "
                "banned on freestanding wasm32 per L8 (avoid roundf/fmaxf/etc.)"
            )
        return f"unintended env import {imp.qualified} ({imp.kind}): unresolved freestanding symbol"
    return None


def verify_module(
    summary: WasmModuleSummary,
    max_bytes: Optional[int],
    allowed_imports: Set[str],
    import_mode: str,
    allowed_import_kinds: Set[str],
    expected_exports: Optional[Set[str]],
    export_mode: str,
) -> List[str]:
    failures: List[str] = []

    if max_bytes is not None and summary.byte_size > max_bytes:
        over = summary.byte_size - max_bytes
        failures.append(
            f"byte budget exceeded: {summary.byte_size} B > {max_bytes} B (+{over} B over limit)"
        )

    actual_imports = {imp.qualified for imp in summary.imports}
    for imp in summary.imports:
        if imp.kind not in allowed_import_kinds:
            failures.append(
                f"disallowed import kind for {imp.qualified}: got {imp.kind}, "
                f"allowed {sorted(allowed_import_kinds)}"
            )
        if imp.qualified not in allowed_imports:
            diag = classify_unintended_import(imp)
            if diag is not None:
                failures.append(diag)
            else:
                failures.append(f"disallowed import: {imp.qualified} ({imp.kind})")

    if import_mode == "exact":
        missing = sorted(allowed_imports - actual_imports)
        if missing:
            failures.append(f"missing required imports: {', '.join(missing)}")

    if expected_exports is not None and export_mode != "any":
        actual_exports = {exp.name for exp in summary.exports}
        if export_mode == "exact":
            extra = sorted(actual_exports - expected_exports)
            missing = sorted(expected_exports - actual_exports)
            if extra:
                failures.append(f"unexpected exports: {', '.join(extra)}")
            if missing:
                failures.append(f"missing required exports: {', '.join(missing)}")
        elif export_mode == "superset":
            missing = sorted(expected_exports - actual_exports)
            if missing:
                failures.append(f"missing required exports: {', '.join(missing)}")

    return failures


def build_arg_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Verify freestanding WASM byte budget, exact import allowlist, and exports."
    )
    parser.add_argument("wasm", type=Path, help="Path to compiled .wasm binary")
    parser.add_argument(
        "--profile",
        type=Path,
        default=None,
        help="JSON profile specifying max_bytes, allowed_imports, import_mode, and exports",
    )
    parser.add_argument(
        "--max-bytes",
        type=int,
        default=None,
        help="Strict upper bound on .wasm file size in bytes (overrides profile)",
    )
    parser.add_argument(
        "--allow-import",
        action="append",
        default=None,
        metavar="MODULE.NAME",
        help="Allowed import in module.name form (repeatable; overrides profile)",
    )
    parser.add_argument(
        "--zero-imports",
        action="store_true",
        help="Require strictly zero imports (standalone freestanding core)",
    )
    parser.add_argument(
        "--import-mode",
        choices=("exact", "subset"),
        default=None,
        help="exact: imports must match allowlist exactly; subset: imports must be <= allowlist",
    )
    parser.add_argument(
        "--export-mode",
        choices=("any", "exact", "superset"),
        default=None,
        help="Export verification mode",
    )
    parser.add_argument(
        "--expect-export",
        action="append",
        default=None,
        metavar="NAME",
        help="Expected export name (repeatable; overrides profile)",
    )
    parser.add_argument(
        "--json",
        action="store_true",
        help="Emit machine-readable JSON report to stdout",
    )
    return parser


def main(argv: Optional[Sequence[str]] = None) -> int:
    args = build_arg_parser().parse_args(argv)

    max_bytes: Optional[int] = None
    allowed_imports: Set[str] = set()
    import_mode = "exact"
    allowed_import_kinds: Set[str] = {"func"}
    expected_exports: Optional[Set[str]] = None
    export_mode = "any"
    profile_name = "custom"

    if args.profile is not None:
        profile = json.loads(args.profile.read_text(encoding="utf-8"))
        profile_name = str(profile.get("name", args.profile.stem))
        if profile.get("max_bytes") is not None:
            max_bytes = int(profile["max_bytes"])
        allowed_imports = set(profile.get("allowed_imports", []))
        import_mode = str(profile.get("import_mode", "exact"))
        allowed_import_kinds = set(profile.get("allowed_import_kinds", ["func"]))
        export_mode = str(profile.get("export_mode", "any"))
        if "expected_exports" in profile:
            expected_exports = set(profile["expected_exports"])

    if args.max_bytes is not None:
        max_bytes = args.max_bytes
    if args.zero_imports:
        allowed_imports = set()
        import_mode = "exact"
    elif args.allow_import is not None:
        allowed_imports = set(args.allow_import)
    if args.import_mode is not None:
        import_mode = args.import_mode
    if args.expect_export is not None:
        expected_exports = set(args.expect_export)
    if args.export_mode is not None:
        export_mode = args.export_mode

    try:
        summary = parse_wasm(args.wasm)
    except (OSError, WasmParseError) as exc:
        if args.json:
            print(json.dumps({"ok": False, "error": str(exc)}, indent=2))
        else:
            print(f"FAIL: {exc}", file=sys.stderr)
        return 2

    failures = verify_module(
        summary=summary,
        max_bytes=max_bytes,
        allowed_imports=allowed_imports,
        import_mode=import_mode,
        allowed_import_kinds=allowed_import_kinds,
        expected_exports=expected_exports,
        export_mode=export_mode,
    )

    ok = len(failures) == 0
    headroom = (max_bytes - summary.byte_size) if max_bytes is not None else None

    if args.json:
        report = {
            "ok": ok,
            "profile": profile_name,
            "path": summary.path,
            "byte_size": summary.byte_size,
            "max_bytes": max_bytes,
            "headroom_bytes": headroom,
            "import_mode": import_mode,
            "allowed_imports": sorted(allowed_imports),
            "imports": [asdict(imp) for imp in summary.imports],
            "exports": [asdict(exp) for exp in summary.exports],
            "sections": [asdict(sec) for sec in summary.sections],
            "failures": failures,
        }
        print(json.dumps(report, indent=2))
    else:
        status = "PASS" if ok else "FAIL"
        budget_str = (
            f"{summary.byte_size} / {max_bytes} B (headroom {headroom:+d} B)"
            if max_bytes is not None
            else f"{summary.byte_size} B (no limit)"
        )
        print(f"[{status}] {summary.path} (profile={profile_name})")
        print(f"  size:    {budget_str}")
        imp_list = ", ".join(f"{i.qualified}({i.kind})" for i in summary.imports) or "<none>"
        print(f"  imports: {len(summary.imports)} -> {imp_list}")
        exp_list = ", ".join(f"{e.name}({e.kind})" for e in summary.exports) or "<none>"
        print(f"  exports: {len(summary.exports)} -> {exp_list}")
        sec_parts = ", ".join(f"{s.name}={s.total_bytes}B" for s in summary.sections)
        print(f"  sections: {sec_parts}")
        for msg in failures:
            print(f"  ERROR: {msg}")

    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
