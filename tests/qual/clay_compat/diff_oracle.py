#!/usr/bin/env python3
"""Differential comparator for layout0 vs Clay 0.14 golden TSV bounding boxes.

Separates Clay-compatible cases (clay_compat=1, must match within --tol, default
0.0 for bit-exact or e.g. 0.01 for subpixel tolerance) from intentional
divergence witness cases (clay_compat=0, such as >10 scroll containers where
Clay 0.14 hardcodes a 10-container cap).
"""

from __future__ import annotations

import argparse
import csv
import math
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, List, Tuple

BOX_FIELDS = ("x", "y", "w", "h", "clip_x", "clip_y", "clip_w", "clip_h")


@dataclass(frozen=True)
class BoxRow:
    case: str
    box_id: str
    tag: int
    z: int
    vals: Tuple[float, ...]
    clipped: int
    lines: int
    clay_compat: int


def load_tsv(path: Path) -> Dict[Tuple[str, str], BoxRow]:
    rows: Dict[Tuple[str, str], BoxRow] = {}
    with path.open("r", encoding="utf-8", newline="") as fp:
        reader = csv.DictReader(fp, delimiter="\t")
        for rec in reader:
            key = (rec["case"], rec["id"])
            if key in rows:
                raise ValueError(f"{path}: duplicate (case, id) entry {key}")
            rows[key] = BoxRow(
                case=rec["case"],
                box_id=rec["id"],
                tag=int(rec["tag"]),
                z=int(rec["z"]),
                vals=tuple(float(rec[f]) for f in BOX_FIELDS),
                clipped=int(rec["clipped"]),
                lines=int(rec["lines"]),
                clay_compat=int(rec["clay_compat"]),
            )
    return rows


def main() -> int:
    parser = argparse.ArgumentParser(description="Diff candidate layout TSV against Clay golden TSV.")
    parser.add_argument("golden", type=Path, help="Reference golden.tsv emitted by clay_oracle")
    parser.add_argument("candidate", type=Path, help="Candidate TSV emitted by layout0")
    parser.add_argument(
        "--tol",
        type=float,
        default=0.0,
        help="Maximum absolute coordinate delta allowed (0.0 = bit-exact to 4 decimal places)",
    )
    parser.add_argument(
        "--include-divergent",
        action="store_true",
        help="Also enforce equality on clay_compat=0 witness cases against Clay golden",
    )
    parser.add_argument(
        "--divergent-expected",
        type=Path,
        default=None,
        help="Optional TSV of analytical layout0 target boxes for clay_compat=0 witness cases",
    )
    args = parser.parse_args()

    golden = load_tsv(args.golden)
    candidate = load_tsv(args.candidate)
    divergent_expected = load_tsv(args.divergent_expected) if args.divergent_expected else {}

    missing = sorted(set(golden) - set(candidate))
    extra = sorted(set(candidate) - set(golden))

    compat_checked = 0
    compat_mismatches: List[str] = []
    divergent_checked = 0
    divergent_diffs: List[str] = []
    max_delta = 0.0

    for key, g_row in golden.items():
        c_row = candidate.get(key)
        if c_row is None:
            continue
        diffs: List[str] = []
        for idx, field in enumerate(BOX_FIELDS):
            delta = abs(g_row.vals[idx] - c_row.vals[idx])
            if not math.isfinite(delta) or delta > args.tol:
                diffs.append(f"{field}: golden={g_row.vals[idx]:.4f} cand={c_row.vals[idx]:.4f} (d={delta:.4f})")
            if g_row.clay_compat == 1 and math.isfinite(delta):
                max_delta = max(max_delta, delta)
        if g_row.clipped != c_row.clipped:
            diffs.append(f"clipped: golden={g_row.clipped} cand={c_row.clipped}")
        if g_row.lines != c_row.lines:
            diffs.append(f"lines: golden={g_row.lines} cand={c_row.lines}")

        if g_row.clay_compat == 1 or args.include_divergent:
            compat_checked += 1
            if diffs:
                compat_mismatches.append(f"  {key[0]}::{key[1]} -> " + "; ".join(diffs))
        else:
            divergent_checked += 1
            if key in divergent_expected:
                exp_row = divergent_expected[key]
                exp_diffs: List[str] = []
                for idx, field in enumerate(BOX_FIELDS):
                    delta = abs(exp_row.vals[idx] - c_row.vals[idx])
                    if not math.isfinite(delta) or delta > args.tol:
                        exp_diffs.append(
                            f"{field}: expected={exp_row.vals[idx]:.4f} cand={c_row.vals[idx]:.4f} (d={delta:.4f})"
                        )
                if exp_row.clipped != c_row.clipped:
                    exp_diffs.append(f"clipped: expected={exp_row.clipped} cand={c_row.clipped}")
                if exp_diffs:
                    compat_mismatches.append(f"  [divergent-target] {key[0]}::{key[1]} -> " + "; ".join(exp_diffs))
            elif diffs:
                divergent_diffs.append(f"  [divergent-witness] {key[0]}::{key[1]} -> " + "; ".join(diffs))

    ok = not missing and not extra and not compat_mismatches
    status = "PASS" if ok else "FAIL"
    print(
        f"[{status}] checked {compat_checked} clay_compat boxes (tol={args.tol}), "
        f"max_delta={max_delta:.6f}, divergent_witness_boxes={divergent_checked}"
    )
    if missing:
        print(f"  MISSING ({len(missing)}): {missing[:10]}")
    if extra:
        print(f"  EXTRA ({len(extra)}): {extra[:10]}")
    for msg in compat_mismatches[:40]:
        print(msg)
    if divergent_diffs:
        print(f"  Intentional-divergence witness deltas ({len(divergent_diffs)} boxes):")
        for msg in divergent_diffs[:12]:
            print(msg)

    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
