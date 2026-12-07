# layout0

`layout0` is a freestanding, deterministic C11 UI layout engine with a C11/C++26 polyglot public header (`lyt0_`) and a privately integrated minimal C11 foundation (`base/`).

## Design Properties

- **Caller-owned memory, zero globals:** Every mutable structure lives inside a caller-supplied buffer passed to `lyt0_init`. The core performs no heap allocations and holds no hidden mutable global or thread-local state.
- **Separated identity, revision, and indices:** Stable 64-bit node identities (`lyt0_id`), declaration revisions (`lyt0_rev`), and frame-local array indices (`lyt0_node_idx`) are distinct structs. Cache lookup hashes select candidate slots only; exact key equality governs reuse.
- **Pinned declarations vs. evictable cache:** Retained declarations remain recomputable independently of the bounded, freely evictable geometry cache.
- **Compact boxes and sparse attachments:** Every resolved box (`lyt0_box`) is 24 bytes with an explicit index into a sparse attachment table carrying non-conflated clip, scroll, popover, track, grid, and sliver relationships.
- **Host-owned text measurement:** The layout core stores no Unicode tables or line arrays. Text sizing flows through a caller-supplied measurement callback returning scalar metrics and an opaque versioned `lyt0_paragraph_token`.
- **Atomic frame publication:** Frame solving writes into an inactive output slot and publishes atomically on success. Any capacity, depth, cycle, or budget failure preserves the previously committed frame intact.
- **Freestanding determinism:** Compiled as strict ISO C11 with floating-point contraction disabled (`#pragma STDC FP_CONTRACT OFF`, `-ffp-contract=off`), zero libc dependencies, and zero link-time imports on bare `wasm32`.
- **Per-axis sizing reasons:** Every resolved node emits a 2-byte `lyt0_reasons` pair recording why each axis took its final size.

## Layout

- `include/layout0.h` — public C11/C++26 polyglot header (exposes zero `base/` types).
- `base/` — privately integrated freestanding C11 foundation (checked arithmetic, bump arena with savepoints, strict RFC 3629 UTF-8 decoder/validator, freestanding memory and storage-backing helpers).
- `src/` — modular C11 engine sources (`layout0.c`, `layout0_cache.c`, `layout0_solve.c`, `layout0_tracks.c`, `layout0_private.h`).
- `layout0_unity.c` — optional single-translation-unit entry point.
- `tests/` — unit tests for `base/`, core layout solver, C++26 polyglot interop, bare `wasm32` zero-import verification, and qualification suites under `tests/qual/` (`wasm_budget/`, `clay_compat/`, `dense_table/`).

## Building and Testing

Run the full verification matrix:

```sh
make check
```

Individual targets:

- `make test-c11-gcc` — GCC C11 (`-O0` and `-O2`)
- `make test-c11-clang` — Clang C11 (`-O0` and `-O2`)
- `make test-cpp26-gxx` — `g++ -std=c++26` consumer test
- `make test-cpp26-clangxx` — `clang++ -std=c++26` consumer test
- `make test-asan` — AddressSanitizer + UndefinedBehaviorSanitizer
- `make test-wasm32` — bare `wasm32` freestanding build, zero-import check, and byte-budget gate
- `make test-qual` — WASM budget probes, 19-case Clay 0.14 differential oracle, and 100k/1M-row dense table benchmark
- `make check-style` — lexical style gates (and `clang-format` when available)
