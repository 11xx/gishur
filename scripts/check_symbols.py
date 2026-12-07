#!/usr/bin/env python3
"""Verify exported symbol hygiene and report external imports for libgishur.a."""

import os
import subprocess
import sys
from pathlib import Path


def run_nm(nm_bin: str, args: list[str], archive: Path) -> str:
    proc = subprocess.run(
        [nm_bin, *args, str(archive)],
        capture_output=True,
        text=True,
        check=False,
    )
    if proc.returncode != 0:
        print(f"FAIL: {nm_bin} {' '.join(args)} {archive} failed:\n{proc.stderr}", file=sys.stderr)
        raise SystemExit(1)
    return proc.stdout


def main() -> int:
    if len(sys.argv) != 2:
        print(f"usage: {sys.argv[0]} <archive.a>", file=sys.stderr)
        return 2

    archive = Path(sys.argv[1])
    if not archive.is_file():
        print(f"FAIL: archive not found: {archive}", file=sys.stderr)
        return 1

    nm_bin = os.environ.get("NM", "nm")
    defined_out = run_nm(nm_bin, ["-g", "--defined-only"], archive)

    defined: list[tuple[str, str, str]] = []
    current_obj = ""
    for raw_line in defined_out.splitlines():
        line = raw_line.strip()
        if not line:
            continue
        if line.endswith(":"):
            current_obj = line[:-1]
            continue
        parts = line.split()
        if len(parts) != 3:
            print(f"FAIL: unexpected nm output line: {raw_line!r}", file=sys.stderr)
            return 1
        _, sym_type, sym_name = parts
        defined.append((current_obj, sym_type, sym_name))

    if not defined:
        print(f"FAIL: {archive} exports zero defined global symbols", file=sys.stderr)
        return 1

    defined_names = {name for _, _, name in defined}
    if "gishur_init" not in defined_names:
        print(f"FAIL: {archive} does not export gishur_init", file=sys.stderr)
        return 1

    bad: list[tuple[str, str, str]] = []
    public_count = 0
    internal_count = 0
    base_count = 0

    for obj, sym_type, name in defined:
        if name.startswith("gishur_base_"):
            base_count += 1
        elif name.startswith("gishur_internal_"):
            internal_count += 1
        elif name.startswith("gishur_"):
            public_count += 1
        else:
            bad.append((obj, sym_type, name))

    if bad:
        print(f"FAIL: {archive} exports disallowed global symbols:", file=sys.stderr)
        for obj, sym_type, name in bad:
            print(f"  {obj}: {sym_type} {name}", file=sys.stderr)
        return 1

    undef_out = run_nm(nm_bin, ["-u"], archive)
    ext_undef: set[str] = set()
    for raw_line in undef_out.splitlines():
        line = raw_line.strip()
        if not line or line.endswith(":"):
            continue
        parts = line.split()
        if len(parts) >= 2 and parts[0] in ("U", "w"):
            sym_name = parts[1]
            if sym_name not in defined_names:
                ext_undef.add(sym_name)

    ext_summary = ", ".join(sorted(ext_undef)) if ext_undef else "none"
    print(
        f"OK: {archive} exports {len(defined)} globals "
        f"({public_count} gishur_*, {internal_count} gishur_internal_*, {base_count} gishur_base_*; "
        f"external undefined: {ext_summary})"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
