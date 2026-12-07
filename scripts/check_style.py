#!/usr/bin/env python3
"""Verify lexical style gates for C11 and C++26 sources."""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DIRS = ["include", "suhush", "src", "tests"]
EXTS = {".c", ".h", ".cpp"}
BANNER_RE = re.compile(r"(?:----|====|\*\*\*\*|####)")
FUNC_STATIC_LOCAL_RE = re.compile(r"^\s+static\s+(?!const\b)")


def check_file(path: Path) -> list[str]:
    errors: list[str] = []
    text = path.read_text(encoding="utf-8")
    rel = path.relative_to(ROOT)

    if text and not text.endswith("\n"):
        errors.append(f"{rel}: missing trailing newline")

    lines = text.splitlines()
    is_public_header = rel.parts[0] == "include"
    seen_code_or_decl = False
    opening_block_used = False
    in_block_comment = False
    comment_run = 0
    comment_run_start = 0

    brace_depth = 0
    func_start = None
    in_func = False

    for idx, line in enumerate(lines, start=1):
        if "\t" in line:
            errors.append(f"{rel}:{idx}: tab character")
        if line.endswith(" "):
            errors.append(f"{rel}:{idx}: trailing whitespace")
        if len(line) > 120:
            errors.append(f"{rel}:{idx}: line exceeds 120 columns ({len(line)})")

        stripped = line.strip()

        if is_public_header and stripped.startswith("#include"):
            if "suhush/" in stripped or "suhush.h" in stripped:
                errors.append(f"{rel}:{idx}: public header must not include suhush/")

        is_comment_only = False
        if in_block_comment:
            is_comment_only = True
            if "*/" in stripped:
                in_block_comment = False
        elif stripped.startswith("//"):
            is_comment_only = True
        elif stripped.startswith("/*"):
            is_comment_only = True
            if "*/" not in stripped[2:]:
                in_block_comment = True

        if is_comment_only:
            if BANNER_RE.search(stripped):
                errors.append(f"{rel}:{idx}: ornamental comment banner")
            if comment_run == 0:
                comment_run_start = idx
            comment_run += 1
        else:
            if comment_run > 3:
                allowed_opening = is_public_header and not seen_code_or_decl and not opening_block_used
                if allowed_opening:
                    opening_block_used = True
                else:
                    errors.append(
                        f"{rel}:{comment_run_start}: comment run of {comment_run} lines exceeds limit of 3"
                    )
            comment_run = 0
            if stripped and not stripped.startswith("#ifndef") and not stripped.startswith("#define"):
                seen_code_or_decl = True

        if rel.parts[0] in ("suhush", "src"):
            if in_func and FUNC_STATIC_LOCAL_RE.match(line):
                errors.append(f"{rel}:{idx}: writable function-local static variable")

            opens = line.count("{")
            closes = line.count("}")
            if brace_depth == 0 and opens > 0 and not stripped.startswith(("typedef", "struct", "enum", "union", "static const")) and "=" not in stripped.split("{", 1)[0]:
                if "(" in stripped or stripped.startswith(")"):
                    in_func = True
                    func_start = idx
            brace_depth += opens - closes
            if in_func and brace_depth == 0:
                func_len = idx - func_start + 1
                if func_len > 100:
                    errors.append(f"{rel}:{func_start}: function length {func_len} exceeds 100 lines")
                in_func = False
                func_start = None

    if comment_run > 3:
        errors.append(f"{rel}:{comment_run_start}: comment run of {comment_run} lines exceeds limit of 3")

    return errors


def main() -> int:
    files: list[Path] = []
    for d in DIRS:
        base = ROOT / d
        if base.exists():
            files.extend(sorted(p for p in base.rglob("*") if p.suffix in EXTS))
    unity = ROOT / "gishur_unity.c"
    if unity.exists():
        files.append(unity)

    all_errors: list[str] = []
    for path in files:
        all_errors.extend(check_file(path))

    if all_errors:
        for err in all_errors:
            print(f"STYLE ERROR: {err}", file=sys.stderr)
        return 1

    print(f"OK: lexical style gates passed ({len(files)} files)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
