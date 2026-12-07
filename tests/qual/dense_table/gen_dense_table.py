#!/usr/bin/env python3
"""Generate deterministic dense track-table scenarios and golden tables for C qualification."""

from __future__ import annotations

import json
import math
import struct
import sys
from pathlib import Path
from typing import Any, Dict, List, Tuple

PRIORITY_ENUM = {
    "keep": "MUZ_PRIO_KEEP",
    "normal": "MUZ_PRIO_NORMAL",
    "hide_early": "MUZ_PRIO_HIDE_EARLY",
}

TRACK_KIND_ENUM = {
    "fixed": "MUZ_TRACK_FIXED",
    "grow": "MUZ_TRACK_GROW",
}


def f32(x: float) -> float:
    return struct.unpack("<f", struct.pack("<f", x))[0]


def solve_responsive_columns(
    cols_in_drop_order: List[Dict[str, Any]],
    user_visible: set[str],
    available_width: int,
) -> Tuple[Dict[str, int], bool]:
    """Reference Python mirror of responsive priority-drop column layout."""
    visible = [i for i, c in enumerate(cols_in_drop_order) if c["key"] in user_visible]

    def fits_without_hiding(indices: List[int]) -> bool:
        if not indices:
            return True
        baseline_total = sum(cols_in_drop_order[i]["preferred_width"] for i in indices)
        min_total = sum(cols_in_drop_order[i]["min_width"] for i in indices)
        absorber_shrink = sum(
            cols_in_drop_order[i]["preferred_width"] - cols_in_drop_order[i]["min_width"]
            for i in indices
            if cols_in_drop_order[i]["responsive_absorber"]
        )
        if baseline_total - absorber_shrink <= available_width:
            return True
        for i in indices:
            if cols_in_drop_order[i]["priority"] != "keep":
                return False
        return min_total <= available_width

    droppable = [i for i in visible if cols_in_drop_order[i]["priority"] == "hide_early"] + [
        i for i in visible if cols_in_drop_order[i]["priority"] == "normal"
    ]

    while visible and not fits_without_hiding(visible):
        drop_idx = next((i for i in droppable if i in visible), None)
        if drop_idx is None:
            break
        visible.remove(drop_idx)

    baseline_total = sum(cols_in_drop_order[i]["preferred_width"] for i in visible)
    min_total = sum(cols_in_drop_order[i]["min_width"] for i in visible)
    absorber = next((i for i in visible if cols_in_drop_order[i]["responsive_absorber"]), -1)
    needs_hscroll = min_total > available_width
    target = max(available_width, min_total)

    widths: Dict[int, int] = {}
    if baseline_total <= target:
        extra = target - baseline_total
        for pos, idx in enumerate(visible):
            w = cols_in_drop_order[idx]["preferred_width"]
            if idx == absorber:
                w += extra
            elif absorber < 0 and extra > 0 and pos == len(visible) - 1:
                w += extra
            widths[idx] = max(cols_in_drop_order[idx]["min_width"], w)
    else:
        for idx in visible:
            widths[idx] = cols_in_drop_order[idx]["preferred_width"]
        cur_total = baseline_total
        if absorber >= 0:
            shrink = min(
                cur_total - target,
                cols_in_drop_order[absorber]["preferred_width"] - cols_in_drop_order[absorber]["min_width"],
            )
            if shrink > 0:
                widths[absorber] -= shrink
                cur_total -= shrink
        if cur_total > target:
            excess = cur_total - target
            total_shrinkable = sum(
                max(0, widths[idx] - cols_in_drop_order[idx]["min_width"]) for idx in visible
            )
            if total_shrinkable <= 0 or excess >= total_shrinkable:
                for idx in visible:
                    widths[idx] = cols_in_drop_order[idx]["min_width"]
            else:
                remaining = excess
                for idx in visible:
                    if remaining <= 0:
                        break
                    shrinkable = max(0, widths[idx] - cols_in_drop_order[idx]["min_width"])
                    if shrinkable <= 0:
                        continue
                    cut = min(shrinkable, (excess * shrinkable) // total_shrinkable)
                    widths[idx] -= cut
                    remaining -= cut
                for _ in range(2):
                    if remaining <= 0:
                        break
                    for idx in reversed(visible):
                        if remaining <= 0:
                            break
                        if widths[idx] > cols_in_drop_order[idx]["min_width"]:
                            widths[idx] -= 1
                            remaining -= 1

    by_key = {cols_in_drop_order[idx]["key"]: widths[idx] for idx in visible}
    return by_key, needs_hscroll


def solve_weighted_tracks(cols_visual: List[Dict[str, Any]], available_width: float) -> List[float]:
    """Multi-pass weighted grow/min/max solver for layout0's tracks column budget."""
    n = len(cols_visual)
    widths = [0.0] * n
    locked = [False] * n

    for i, c in enumerate(cols_visual):
        if not c["default_visible"]:
            widths[i] = 0.0
            locked[i] = True
        elif c["track_kind"] == "fixed":
            widths[i] = float(c["preferred_width"])
            locked[i] = True
        else:
            widths[i] = float(c["min_width"])
            locked[i] = False

    # Distribute remaining width across unlocked grow columns proportionally by weight,
    # clamping to [min_width, max_width] and re-iterating whenever a column saturates.
    for _ in range(n + 1):
        used_locked = sum(widths[i] for i in range(n) if locked[i])
        rem = available_width - used_locked
        active = [i for i in range(n) if not locked[i]]
        if not active:
            break
        if rem <= 0.0:
            for i in active:
                widths[i] = float(cols_visual[i]["min_width"])
                locked[i] = True
            break
        total_w = sum(float(cols_visual[i]["track_weight"]) for i in active)
        saturated = False
        for i in active:
            share = rem * (float(cols_visual[i]["track_weight"]) / total_w)
            lo = float(cols_visual[i]["min_width"])
            hi = float(cols_visual[i]["max_width"])
            if share < lo:
                widths[i] = lo
                locked[i] = True
                saturated = True
            elif hi > 0.0 and share > hi:
                widths[i] = hi
                locked[i] = True
                saturated = True
            else:
                widths[i] = share
        if not saturated:
            break
    return widths


def sliver_window(total_rows: int, row_height: float, viewport_h: float, overscan: int, scroll_y: float) -> Dict[str, Any]:
    total_height = float(total_rows) * row_height
    max_scroll = max(0.0, total_height - viewport_h)
    clamped_scroll = min(max(scroll_y, 0.0), max_scroll)
    first_vis = int(math.floor(clamped_scroll / row_height))
    last_vis = int(math.ceil((clamped_scroll + viewport_h) / row_height))
    first_row = max(0, first_vis - overscan)
    last_row = min(total_rows, last_vis + overscan)
    count = max(0, last_row - first_row)

    first_y = f32(float(first_row) * row_height - clamped_scroll)
    last_idx = first_row + count - 1 if count > 0 else 0
    last_y = f32(float(last_idx) * row_height - clamped_scroll) if count > 0 else 0.0

    # Compute worst naive f32 global subtraction error across the materialized window.
    max_naive_err = 0.0
    for r in range(first_row, last_row):
        exact = float(r) * row_height - clamped_scroll
        naive = f32(f32(float(r) * row_height) - f32(clamped_scroll))
        max_naive_err = max(max_naive_err, abs(exact - naive))

    return {
        "clamped_scroll": clamped_scroll,
        "first_row": first_row,
        "last_row": last_row,
        "materialized_rows": count,
        "first_row_y": first_y,
        "last_row_y": last_y,
        "max_naive_f32_error": max_naive_err,
    }


def c_str(s: str) -> str:
    return json.dumps(s)


def generate(spec_path: Path, out_header: Path, out_json: Path) -> None:
    spec = json.loads(spec_path.read_text(encoding="utf-8"))
    cols_visual = spec["columns_visual_order"]
    by_key = {c["key"]: c for c in cols_visual}
    cols_drop = [by_key[k] for k in spec["responsive_drop_order"]]
    drop_index_of_visual = [spec["responsive_drop_order"].index(c["key"]) for c in cols_visual]
    default_visible = {c["key"] for c in cols_visual if c["default_visible"]}

    viewports = [int(v) for v in spec["viewport_widths_px"]]
    responsive_golden = []
    weighted_golden = []
    for vw in viewports:
        r_widths, needs_hscroll = solve_responsive_columns(cols_drop, default_visible, vw)
        vis_widths = [r_widths.get(c["key"], 0) for c in cols_visual]
        vis_shown = [c["key"] in r_widths for c in cols_visual]
        responsive_golden.append(
            {
                "viewport_width": vw,
                "needs_hscroll": needs_hscroll,
                "widths_visual": vis_widths,
                "shown_visual": vis_shown,
            }
        )
        w_widths = solve_weighted_tracks(cols_visual, float(vw))
        weighted_golden.append(
            {
                "viewport_width": vw,
                "widths_visual": [round(x, 6) for x in w_widths],
            }
        )

    resize_golden = []
    for rc in spec["neighbor_resize_cases"]:
        vw = int(rc["viewport_width"])
        r_widths, _ = solve_responsive_columns(cols_drop, default_visible, vw)
        vis_order_shown = [c for c in cols_visual if c["key"] in r_widths]
        left_pos = next(i for i, c in enumerate(vis_order_shown) if c["key"] == rc["left_key"])
        old_left = r_widths[rc["left_key"]]
        if left_pos + 1 >= len(vis_order_shown):
            resize_golden.append(
                {
                    "name": rc["name"],
                    "viewport_width": vw,
                    "left_visual_idx": cols_visual.index(by_key[rc["left_key"]]),
                    "right_visual_idx": -1,
                    "requested_left": int(rc["requested_left_width"]),
                    "expected_left": old_left,
                    "expected_right": 0,
                }
            )
        else:
            right_col = vis_order_shown[left_pos + 1]
            old_right = r_widths[right_col["key"]]
            pair_total = old_left + old_right
            clamped = max(
                by_key[rc["left_key"]]["min_width"],
                min(int(rc["requested_left_width"]), pair_total - right_col["min_width"]),
            )
            resize_golden.append(
                {
                    "name": rc["name"],
                    "viewport_width": vw,
                    "left_visual_idx": cols_visual.index(by_key[rc["left_key"]]),
                    "right_visual_idx": cols_visual.index(right_col),
                    "requested_left": int(rc["requested_left_width"]),
                    "expected_left": clamped,
                    "expected_right": pair_total - clamped,
                }
            )

    sliver_golden = []
    for sc in spec["sliver_scenarios"]:
        win = sliver_window(
            int(sc["total_rows"]),
            float(sc["row_height"]),
            float(sc["viewport_h"]),
            int(sc["overscan"]),
            float(sc["scroll_y"]),
        )
        sliver_golden.append({**sc, **win})

    golden_doc = {
        "schema_version": 1,
        "column_count": len(cols_visual),
        "responsive_golden": responsive_golden,
        "weighted_golden": weighted_golden,
        "neighbor_resize_golden": resize_golden,
        "sliver_golden": sliver_golden,
        "gates": spec["gates"],
    }
    out_json.write_text(json.dumps(golden_doc, indent=2) + "\n", encoding="utf-8")

    # Emit strict C11 header table_scenarios.h
    lines: List[str] = [
        "/* Generated from table_spec.json by gen_dense_table.py; do not edit by hand. */",
        "#ifndef TABLE_SCENARIOS_H",
        "#define TABLE_SCENARIOS_H",
        "",
        '#include "table_adapter.h"',
        "",
        "enum {",
        f"    MUZ_COL_COUNT = {len(cols_visual)},",
        f"    MUZ_VIEWPORT_COUNT = {len(viewports)},",
        f"    MUZ_RESIZE_COUNT = {len(resize_golden)},",
        f"    MUZ_SLIVER_COUNT = {len(sliver_golden)},",
        f"    MUZ_BENCH_FRAMES = {int(spec['gates']['benchmark_frames'])},",
        "};",
        "",
        "static const muz_column_spec muz_columns[MUZ_COL_COUNT] = {",
    ]
    for i, c in enumerate(cols_visual):
        lines.append(
            "    {\n"
            f"        .logical_index = {c['logical_index']}u,\n"
            f"        .drop_rank = {drop_index_of_visual[i]}u,\n"
            f"        .key = {c_str(c['key'])},\n"
            f"        .min_width = {c['min_width']},\n"
            f"        .preferred_width = {c['preferred_width']},\n"
            f"        .max_width = {c['max_width']},\n"
            f"        .priority = {PRIORITY_ENUM[c['priority']]},\n"
            f"        .track_kind = {TRACK_KIND_ENUM[c['track_kind']]},\n"
            f"        .track_weight = {float(c['track_weight'])!r}f,\n"
            f"        .responsive_absorber = {'true' if c['responsive_absorber'] else 'false'},\n"
            f"        .default_visible = {'true' if c['default_visible'] else 'false'},\n"
            "    },"
        )
    lines.append("};")
    lines.append("")

    lines.append("typedef struct muz_responsive_golden {")
    lines.append("    int32_t viewport_width;")
    lines.append("    bool needs_hscroll;")
    lines.append("    int32_t widths[MUZ_COL_COUNT];")
    lines.append("    bool shown[MUZ_COL_COUNT];")
    lines.append("} muz_responsive_golden;")
    lines.append("")
    lines.append("static const muz_responsive_golden muz_responsive_cases[MUZ_VIEWPORT_COUNT] = {")
    for rg in responsive_golden:
        w_str = ", ".join(str(x) for x in rg["widths_visual"])
        s_str = ", ".join("true" if b else "false" for b in rg["shown_visual"])
        lines.append(
            "    {\n"
            f"        .viewport_width = {rg['viewport_width']},\n"
            f"        .needs_hscroll = {'true' if rg['needs_hscroll'] else 'false'},\n"
            f"        .widths = {{{w_str}}},\n"
            f"        .shown = {{{s_str}}},\n"
            "    },"
        )
    lines.append("};")
    lines.append("")

    lines.append("typedef struct muz_weighted_golden {")
    lines.append("    float viewport_width;")
    lines.append("    float widths[MUZ_COL_COUNT];")
    lines.append("} muz_weighted_golden;")
    lines.append("")
    lines.append("static const muz_weighted_golden muz_weighted_cases[MUZ_VIEWPORT_COUNT] = {")
    for wg in weighted_golden:
        vals = [f"{float(x):.6f}f" for x in wg["widths_visual"]]
        row1 = ", ".join(vals[:5])
        row2 = ", ".join(vals[5:])
        lines.append(
            "    {\n"
            f"        .viewport_width = {float(wg['viewport_width']):.1f}f,\n"
            "        .widths =\n"
            "            {\n"
            f"                {row1},\n"
            f"                {row2},\n"
            "            },\n"
            "    },"
        )
    lines.append("};")
    lines.append("")

    lines.append("typedef struct muz_resize_golden {")
    lines.append("    const char *name;")
    lines.append("    int32_t viewport_width;")
    lines.append("    int32_t left_idx;")
    lines.append("    int32_t right_idx;")
    lines.append("    int32_t requested_left;")
    lines.append("    int32_t expected_left;")
    lines.append("    int32_t expected_right;")
    lines.append("} muz_resize_golden;")
    lines.append("")
    lines.append("static const muz_resize_golden muz_resize_cases[MUZ_RESIZE_COUNT] = {")
    for r in resize_golden:
        lines.append(
            "    {\n"
            f"        .name = {c_str(r['name'])},\n"
            f"        .viewport_width = {r['viewport_width']},\n"
            f"        .left_idx = {r['left_visual_idx']},\n"
            f"        .right_idx = {r['right_visual_idx']},\n"
            f"        .requested_left = {r['requested_left']},\n"
            f"        .expected_left = {r['expected_left']},\n"
            f"        .expected_right = {r['expected_right']},\n"
            "    },"
        )
    lines.append("};")
    lines.append("")

    lines.append("typedef struct muz_sliver_golden {")
    lines.append("    const char *name;")
    lines.append("    uint64_t total_rows;")
    lines.append("    double row_height;")
    lines.append("    float viewport_w;")
    lines.append("    float viewport_h;")
    lines.append("    uint32_t overscan;")
    lines.append("    double scroll_y;")
    lines.append("    uint64_t expected_first_row;")
    lines.append("    uint64_t expected_last_row;")
    lines.append("    uint32_t expected_materialized;")
    lines.append("    float expected_first_y;")
    lines.append("    float expected_last_y;")
    lines.append("    double naive_f32_error;")
    lines.append("} muz_sliver_golden;")
    lines.append("")
    lines.append("static const muz_sliver_golden muz_sliver_cases[MUZ_SLIVER_COUNT] = {")
    for sg in sliver_golden:
        lines.append(
            "    {\n"
            f"        .name = {c_str(sg['name'])},\n"
            f"        .total_rows = {int(sg['total_rows'])}ULL,\n"
            f"        .row_height = {float(sg['row_height']):.6f},\n"
            f"        .viewport_w = {float(sg['viewport_w']):.1f}f,\n"
            f"        .viewport_h = {float(sg['viewport_h']):.1f}f,\n"
            f"        .overscan = {int(sg['overscan'])}u,\n"
            f"        .scroll_y = {float(sg['scroll_y']):.6f},\n"
            f"        .expected_first_row = {int(sg['first_row'])}ULL,\n"
            f"        .expected_last_row = {int(sg['last_row'])}ULL,\n"
            f"        .expected_materialized = {int(sg['materialized_rows'])}u,\n"
            f"        .expected_first_y = {float(sg['first_row_y']):.6f}f,\n"
            f"        .expected_last_y = {float(sg['last_row_y']):.6f}f,\n"
            f"        .naive_f32_error = {float(sg['max_naive_f32_error']):.6f},\n"
            "    },"
        )
    lines.append("};")
    lines.append("")

    gates = spec["gates"]
    lines.append(f"static const double MUZ_GATE_MAX_COORD_ERR = {float(gates['max_coord_error_px'])!r};")
    lines.append(f"static const double MUZ_GATE_MIN_NAIVE_F32_FAIL = {float(gates['min_naive_f32_failure_px'])!r};")
    lines.append(f"static const double MUZ_GATE_MAX_TIME_RATIO = {float(gates['max_time_ratio_1m_vs_100k'])!r};")
    lines.append(f"static const double MUZ_GATE_MAX_P99_US = {float(gates['max_p99_frame_us'])!r};")
    lines.append("")
    lines.append("#endif")
    lines.append("")

    out_header.write_text("\n".join(lines), encoding="utf-8")
    print(
        f"Generated {out_header} and {out_json} "
        f"({len(cols_visual)} cols, {len(viewports)} viewports, {len(sliver_golden)} sliver scenarios)"
    )


def main() -> int:
    here = Path(__file__).resolve().parent
    spec_path = Path(sys.argv[1]) if len(sys.argv) > 1 else here / "table_spec.json"
    out_header = Path(sys.argv[2]) if len(sys.argv) > 2 else here / "table_scenarios.h"
    out_json = Path(sys.argv[3]) if len(sys.argv) > 3 else here / "golden_table.json"
    generate(spec_path, out_header, out_json)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
