#!/usr/bin/env python3
"""Validate corpus.json and generate corpus_fixtures.h for clay_oracle.c."""

from __future__ import annotations

import json
import sys
from pathlib import Path
from typing import Any, Dict, List

SIZING_ENUM = {
    "fit": "ORACLE_SIZE_FIT",
    "grow": "ORACLE_SIZE_GROW",
    "fixed": "ORACLE_SIZE_FIXED",
    "percent": "ORACLE_SIZE_PERCENT",
    "whole": "ORACLE_SIZE_WHOLE",
    "yield": "ORACLE_SIZE_YIELD",
}

DIR_ENUM = {
    "row": "ORACLE_DIR_ROW",
    "col": "ORACLE_DIR_COL",
}

ALIGN_X_ENUM = {
    "left": "ORACLE_ALIGN_X_LEFT",
    "center": "ORACLE_ALIGN_X_CENTER",
    "right": "ORACLE_ALIGN_X_RIGHT",
}

ALIGN_Y_ENUM = {
    "top": "ORACLE_ALIGN_Y_TOP",
    "center": "ORACLE_ALIGN_Y_CENTER",
    "bottom": "ORACLE_ALIGN_Y_BOTTOM",
}

ATTACH_TO_ENUM = {
    "none": "ORACLE_ATTACH_NONE",
    "root": "ORACLE_ATTACH_ROOT",
    "parent": "ORACLE_ATTACH_PARENT",
    "id": "ORACLE_ATTACH_ID",
}

CLIP_TO_ENUM = {
    "none": "ORACLE_CLIP_TO_NONE",
    "parent": "ORACLE_CLIP_TO_PARENT",
}

ATTACH_PT_ENUM = {
    "lt": "ORACLE_PT_LEFT_TOP",
    "lc": "ORACLE_PT_LEFT_CENTER",
    "lb": "ORACLE_PT_LEFT_BOTTOM",
    "ct": "ORACLE_PT_CENTER_TOP",
    "cc": "ORACLE_PT_CENTER_CENTER",
    "cb": "ORACLE_PT_CENTER_BOTTOM",
    "rt": "ORACLE_PT_RIGHT_TOP",
    "rc": "ORACLE_PT_RIGHT_CENTER",
    "rb": "ORACLE_PT_RIGHT_BOTTOM",
}

WRAP_ENUM = {
    "words": "ORACLE_WRAP_WORDS",
    "newlines": "ORACLE_WRAP_NEWLINES",
    "none": "ORACLE_WRAP_NONE",
}


def c_string(value: str, indent: int = 12, max_chunk: int = 76) -> str:
    raw = value.encode("utf-8")
    tokens: List[str] = []
    for b in raw:
        if b == ord("\\"):
            tokens.append("\\\\")
        elif b == ord('"'):
            tokens.append('\\"')
        elif b == ord("\n"):
            tokens.append("\\n")
        elif b == ord("\r"):
            tokens.append("\\r")
        elif b == ord("\t"):
            tokens.append("\\t")
        elif 32 <= b <= 126:
            tokens.append(chr(b))
        else:
            tokens.append(f"\\x{b:02x}")
    if sum(len(t) for t in tokens) <= max_chunk:
        return '"' + "".join(tokens) + '"'
    chunks: List[str] = []
    cur: List[str] = []
    cur_len = 0
    for tok in tokens:
        if cur and cur_len + len(tok) > max_chunk:
            chunks.append('"' + "".join(cur) + '"')
            cur = [tok]
            cur_len = len(tok)
        else:
            cur.append(tok)
            cur_len += len(tok)
    if cur:
        chunks.append('"' + "".join(cur) + '"')
    joiner = "\n" + (" " * indent)
    return joiner.join(chunks)


def c_float(value: float) -> str:
    f = float(value)
    if f == int(f):
        return f"{int(f)}.0f"
    return f"{f!r}f"


def parse_axis(spec: Dict[str, Any] | None) -> Dict[str, Any]:
    if not spec:
        return {"mode": "fit", "min": 0.0, "max": 0.0, "value": 0.0}
    mode = spec["mode"]
    if mode not in SIZING_ENUM:
        raise ValueError(f"unknown sizing mode: {mode}")
    return {
        "mode": mode,
        "min": float(spec.get("min", 0.0)),
        "max": float(spec.get("max", 0.0)),
        "value": float(spec.get("value", 0.0)),
    }


def flatten_node(node: Dict[str, Any], ops: List[Dict[str, Any]], seen_ids: set[str]) -> None:
    kind = node["kind"]
    if kind == "box":
        node_id = str(node["id"])
        if node_id in seen_ids:
            raise ValueError(f"duplicate box id in case: {node_id}")
        seen_ids.add(node_id)

        pad = node.get("pad", [0, 0, 0, 0])
        if len(pad) != 4:
            raise ValueError(f"pad must have 4 entries on {node_id}")
        clip = node.get("clip") or {}
        floating = node.get("floating") or {}
        attach_to = floating.get("attach_to", "none")
        if attach_to not in ATTACH_TO_ENUM:
            raise ValueError(f"unknown attach_to: {attach_to}")

        ops.append(
            {
                "kind": "ORACLE_OP_OPEN",
                "id": node_id,
                "tag": int(node.get("tag", 0)),
                "dir": DIR_ENUM[node.get("dir", "row")],
                "w": parse_axis(node.get("w")),
                "h": parse_axis(node.get("h")),
                "pad": [int(p) for p in pad],
                "gap": int(node.get("gap", 0)),
                "align_x": ALIGN_X_ENUM[node.get("align_x", "left")],
                "align_y": ALIGN_Y_ENUM[node.get("align_y", "top")],
                "clip_x": bool(clip.get("x", False)),
                "clip_y": bool(clip.get("y", False)),
                "clip_off_x": float(clip.get("offset_x", 0.0)),
                "clip_off_y": float(clip.get("offset_y", 0.0)),
                "attach_to": ATTACH_TO_ENUM[attach_to],
                "parent_id": str(floating.get("parent_id") or ""),
                "clip_to": CLIP_TO_ENUM[floating.get("clip_to", "none")],
                "z": int(floating.get("z", 0)),
                "float_x": float(floating.get("offset_x", 0.0)),
                "float_y": float(floating.get("offset_y", 0.0)),
                "attach_elem": ATTACH_PT_ENUM[floating.get("attach_elem", "lt")],
                "attach_parent": ATTACH_PT_ENUM[floating.get("attach_parent", "lt")],
                "expand_w": float(floating.get("expand_w", 0.0)),
                "expand_h": float(floating.get("expand_h", 0.0)),
            }
        )
        for child in node.get("children", []):
            flatten_node(child, ops, seen_ids)
        ops.append({"kind": "ORACLE_OP_CLOSE"})
    elif kind == "text":
        wrap = node.get("wrap", "words")
        if wrap not in WRAP_ENUM:
            raise ValueError(f"unknown text wrap mode: {wrap}")
        ops.append(
            {
                "kind": "ORACLE_OP_TEXT",
                "text": str(node["text"]),
                "font_size": int(node.get("font_size", 16)),
                "line_height": float(node.get("line_height", 0.0)),
                "wrap": WRAP_ENUM[wrap],
            }
        )
    else:
        raise ValueError(f"unknown node kind: {kind}")


def emit_op(op: Dict[str, Any]) -> str:
    if op["kind"] == "ORACLE_OP_CLOSE":
        return "    {.kind = ORACLE_OP_CLOSE},"
    if op["kind"] == "ORACLE_OP_TEXT":
        text_bytes = op["text"].encode("utf-8")
        return (
            "    {\n"
            "        .kind = ORACLE_OP_TEXT,\n"
            f"        .text = {c_string(op['text'], indent=16, max_chunk=72)},\n"
            f"        .text_len = {len(text_bytes)}u,\n"
            f"        .font_size = {op['font_size']}u,\n"
            f"        .line_height = {c_float(op['line_height'])},\n"
            f"        .wrap = {op['wrap']},\n"
            "    },"
        )
    w = op["w"]
    h = op["h"]
    pad = op["pad"]
    parent_id = c_string(op["parent_id"]) if op["parent_id"] else "NULL"
    return (
        "    {\n"
        "        .kind = ORACLE_OP_OPEN,\n"
        f"        .id = {c_string(op['id'])},\n"
        f"        .tag = {op['tag']}u,\n"
        f"        .dir = {op['dir']},\n"
        f"        .w = {{{SIZING_ENUM[w['mode']]}, {c_float(w['min'])}, {c_float(w['max'])}, {c_float(w['value'])}}},\n"
        f"        .h = {{{SIZING_ENUM[h['mode']]}, {c_float(h['min'])}, {c_float(h['max'])}, {c_float(h['value'])}}},\n"
        f"        .pad_left = {pad[0]}u,\n"
        f"        .pad_right = {pad[1]}u,\n"
        f"        .pad_top = {pad[2]}u,\n"
        f"        .pad_bottom = {pad[3]}u,\n"
        f"        .gap = {op['gap']}u,\n"
        f"        .align_x = {op['align_x']},\n"
        f"        .align_y = {op['align_y']},\n"
        f"        .clip_x = {'true' if op['clip_x'] else 'false'},\n"
        f"        .clip_y = {'true' if op['clip_y'] else 'false'},\n"
        f"        .clip_off_x = {c_float(op['clip_off_x'])},\n"
        f"        .clip_off_y = {c_float(op['clip_off_y'])},\n"
        f"        .attach_to = {op['attach_to']},\n"
        f"        .parent_id = {parent_id},\n"
        f"        .clip_to = {op['clip_to']},\n"
        f"        .z_index = {op['z']},\n"
        f"        .float_x = {c_float(op['float_x'])},\n"
        f"        .float_y = {c_float(op['float_y'])},\n"
        f"        .attach_elem = {op['attach_elem']},\n"
        f"        .attach_parent = {op['attach_parent']},\n"
        f"        .expand_w = {c_float(op['expand_w'])},\n"
        f"        .expand_h = {c_float(op['expand_h'])},\n"
        "    },"
    )


def generate(corpus_path: Path, out_header: Path) -> None:
    data = json.loads(corpus_path.read_text(encoding="utf-8"))
    cases = data["cases"]

    lines: List[str] = [
        "/* Generated from corpus.json by corpus_gen.py; do not edit by hand. */",
        "#ifndef CORPUS_FIXTURES_H",
        "#define CORPUS_FIXTURES_H",
        "",
        '#include "clay_oracle.h"',
        "",
    ]

    case_entries: List[str] = []
    seen_case_names: set[str] = set()
    total_boxes = 0

    for idx, case in enumerate(cases):
        name = str(case["name"])
        if name in seen_case_names:
            raise ValueError(f"duplicate case name: {name}")
        seen_case_names.add(name)

        ops: List[Dict[str, Any]] = []
        seen_ids: set[str] = set()
        flatten_node(case["root"], ops, seen_ids)
        total_boxes += len(seen_ids)

        arr_name = f"oracle_case_ops_{idx}"
        lines.append(f"static const oracle_op {arr_name}[] = {{")
        for op in ops:
            lines.append(emit_op(op))
        lines.append("};")
        lines.append("")

        vp = case["viewport"]
        case_entries.append(
            "    {\n"
            f"        .name = {c_string(name)},\n"
            f"        .category = {c_string(str(case['category']))},\n"
            f"        .clay_compat = {'true' if case['clay_compat'] else 'false'},\n"
            f"        .divergence_reason = {c_string(str(case.get('divergence_reason', '')), indent=12, max_chunk=72)},\n"
            f"        .viewport_w = {c_float(vp['width'])},\n"
            f"        .viewport_h = {c_float(vp['height'])},\n"
            f"        .ops = {arr_name},\n"
            f"        .op_count = (uint32_t)(sizeof {arr_name} / sizeof *{arr_name}),\n"
            "    },"
        )

    lines.append("static const oracle_case oracle_corpus_cases[] = {")
    lines.extend(case_entries)
    lines.append("};")
    lines.append("")
    lines.append("enum {")
    lines.append(f"    ORACLE_CORPUS_CASE_COUNT = {len(cases)},")
    lines.append("};")
    lines.append("")
    lines.append("#endif")
    lines.append("")

    out_header.write_text("\n".join(lines), encoding="utf-8")
    print(f"Generated {out_header} ({len(cases)} cases, {total_boxes} named boxes)")


def main() -> int:
    here = Path(__file__).resolve().parent
    corpus_path = Path(sys.argv[1]) if len(sys.argv) > 1 else here / "corpus.json"
    out_header = Path(sys.argv[2]) if len(sys.argv) > 2 else here / "corpus_fixtures.h"
    generate(corpus_path, out_header)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
