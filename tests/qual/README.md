# `layout0` Qualification Suite (`tests/qual/`)

Portable qualification harnesses validating `layout0` against locked invariants **L1–L10**:

- `wasm_budget/`: Pure-Python WebAssembly binary parser (`check_wasm_budget.py`) enforcing zero freestanding link-time imports and strict byte budgets (`profiles/layout0_standalone.json` at `<= 36,659 B`, plus positive and negative freestanding `wasm32` probes).
- `clay_compat/`: 19-case, 161-box Clay 0.14 differential oracle (`clay_oracle.c` + `layout0_oracle_impl.c` + `diff_oracle.py`), checking all 142 `clay_compat=1` golden boxes against `golden.tsv` and verifying the 19-box `scroll_12_regions_past_clay_cap` witness against `layout0_divergent_expected.tsv`.
- `dense_table/`: 9-column dense table qualification benchmark (`dense_table_bench.c` + `layout0_table_impl.c`) checking 8 viewport widths (responsive priority drop + weighted `tracks` column budgets), 4 pair-trading resizer drags, subpixel precision past `2^24` and `2^25` px (`100k` and `1M` rows), and O(visible) `sliver` CPU scaling.

Run all qualification checks through `make test-qual` (included in `make check`).
