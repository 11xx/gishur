# gishur

Freestanding, deterministic C11 UI layout engine with a C11/C++26 polyglot public header (`gishur.h`). Part of the shared UI stack alongside `umber` (rendering and text shaping/measurement), `umber-shell` (host surfaces, controls, and desktop platform integration), and `ushpar` (modular editable UI SDK).

## Capability map

Public interface installs as `<includedir>/gishur.h` (`pkg-config --cflags gishur`):

| Capability | Surface in `gishur.h` |
| --- | --- |
| Flex/stack, shared-column tracks, single-span grid, anchor-relative slivers, custom procedural hooks | `GISHUR_ALGO_CORE`, `TRACKS`, `GRID`, `SLIVER`, `CUSTOM`, `gishur_axis_sizing` (`FIXED`, `FIT`, `GROW`) |
| Collision-aware popovers and sticky/scroll regions | `GISHUR_ALGO_POPOVER`, `GISHUR_POPOVER_ANCHOR_VIEWPORT`, `GISHUR_SCROLL_CLIP_{X,Y}`, `gishur_reposition_scrolls` |
| Clip-aware topmost-first hit-testing with DPI snap | `gishur_ctx_hit_test`, `gishur_hit_config` |
| Sizing provenance and layout diagnostics | `gishur_reasons`, `GISHUR_BOX_CLIPPED`, `GISHUR_BOX_OVERFLOW_{X,Y}` |
| Retained declarations and transactional frame commit | `gishur_retain_decls`, atomic `gishur_frame` publication |

## Non-obvious invariants

- **Caller-owned memory, zero hidden state:** All storage comes from the caller-supplied `gishur_mem_desc` passed to `gishur_init`. No heap allocations, no mutable globals or thread-local state, and `#pragma STDC FP_CONTRACT OFF` deterministic floats.
- **`suhush/` is private:** `suhush/` provides checked arithmetic, bump arenas, and UTF-8 helpers internally; zero `suhush/` types or symbols may leak into `include/gishur.h`.
- **Host-owned text measurement:** `gishur` stores no Unicode tables or glyph runs; text sizing enters strictly through the caller's measurement callback (`umber_measure` when paired with `umber`) returning scalar metrics and an opaque versioned paragraph token.
- **Atomic failure semantics:** Any solve or commit failure leaves the last committed `gishur_frame` intact and unmodified.
- **Polyglot and wasm32 clean:** `include/gishur.h` must remain valid C11 and C++26, and the freestanding core must compile cleanly for bare `wasm32`.
