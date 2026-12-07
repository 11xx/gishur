#ifndef LAYOUT0_H
#define LAYOUT0_H

/*
 * layout0 public C11/C++26 interface.
 *
 * Standing defaults:
 * - Units: all coordinates, sizes, padding, gaps, and offsets are IEEE-754
 *   32-bit floats in caller-defined layout units.
 * - Ownership: the engine performs zero heap allocations and holds no hidden
 *   mutable global or thread-local state. All context storage comes from the
 *   caller-supplied lyt0_mem_desc passed to lyt0_init.
 * - Borrows: declaration arrays, attachment arrays, and UTF-8 text buffers
 *   passed to solve or push calls are borrowed only for the duration of the
 *   call. Declarations registered via lyt0_retain_decls are copied into pinned
 *   context storage (excluding caller text buffers, which must outlive solves
 *   that reference them).
 * - Nullability & out-parameters: pointer arguments must be non-null unless
 *   explicitly marked nullable. Out-parameters remain unchanged on failure.
 * - Threading: a lyt0_ctx is not internally synchronized; separate contexts
 *   may be used concurrently on separate threads.
 * - Sizing bounds: for lyt0_axis_sizing, max <= 0 means unbounded, min <= 0
 *   means a zero floor, and weight <= 0 defaults to 1.0. When min > max and
 *   max > 0, min takes precedence.
 * - Atomic publication: any solve or frame-commit failure leaves the last
 *   committed lyt0_frame intact and unmodified.
 */

#ifndef __cplusplus
#include <stdbool.h>
#endif
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
#define LYT0_STATIC_ASSERT(cond, msg) static_assert(cond, msg)
#else
#define LYT0_STATIC_ASSERT(cond, msg) _Static_assert(cond, msg)
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define LYT0_INVALID_NODE_VALUE UINT32_MAX
#define LYT0_INVALID_ATTACH_VALUE UINT32_MAX

#define LYT0_MODE_CORE (UINT32_C(1) << 0)
#define LYT0_MODE_TRACKS (UINT32_C(1) << 1)
#define LYT0_MODE_GRID (UINT32_C(1) << 2)
#define LYT0_MODE_SLIVER (UINT32_C(1) << 3)
#define LYT0_MODE_POPOVER (UINT32_C(1) << 4)
#define LYT0_MODE_CUSTOM (UINT32_C(1) << 5)

#define LYT0_DECL_HAS_TEXT (UINT32_C(1) << 0)
#define LYT0_DECL_CLIP (UINT32_C(1) << 1)
#define LYT0_DECL_RETAINED (UINT32_C(1) << 2)
#define LYT0_DECL_MIN_WHOLE_X (UINT32_C(1) << 3)
#define LYT0_DECL_MIN_WHOLE_Y (UINT32_C(1) << 4)
#define LYT0_DECL_MIN_ZERO_X (UINT32_C(1) << 5)
#define LYT0_DECL_MIN_ZERO_Y (UINT32_C(1) << 6)

#define LYT0_SCROLL_CLIP_X (UINT32_C(1) << 0)
#define LYT0_SCROLL_CLIP_Y (UINT32_C(1) << 1)

#define LYT0_POPOVER_ANCHOR_VIEWPORT (UINT32_C(1) << 0)

#define LYT0_TRACK_VISIBLE (UINT32_C(1) << 0)
#define LYT0_TRACK_ABSORBER (UINT32_C(1) << 1)

#define LYT0_BOX_HAS_ATTACH (UINT32_C(1) << 0)
#define LYT0_BOX_HAS_TEXT (UINT32_C(1) << 1)
#define LYT0_BOX_CLIPPED (UINT32_C(1) << 2)
#define LYT0_BOX_OVERFLOW_X (UINT32_C(1) << 3)
#define LYT0_BOX_OVERFLOW_Y (UINT32_C(1) << 4)

typedef struct lyt0_ctx lyt0_ctx;
typedef struct lyt0_cache lyt0_cache;

typedef enum lyt0_status {
    LYT0_OK = 0,
    LYT0_ERR_INVALID_ARG,
    LYT0_ERR_NO_CAPACITY,
    LYT0_ERR_OVERFLOW,
    LYT0_ERR_DEPTH_LIMIT,
    LYT0_ERR_BUDGET_EXCEEDED,
    LYT0_ERR_CYCLE,
    LYT0_ERR_INVALID_TREE,
    LYT0_ERR_TEXT_MEASURE,
    LYT0_ERR_STATE,
} lyt0_status;

enum {
    LYT0_STATUS_COUNT = LYT0_ERR_STATE + 1,
};

typedef enum lyt0_storage_kind {
    LYT0_STORAGE_RAW_BYTES = 0,
    LYT0_STORAGE_ALLOCATED,
    LYT0_STORAGE_TYPED_POOL,
} lyt0_storage_kind;

typedef enum lyt0_algo {
    LYT0_ALGO_CORE = 0,
    LYT0_ALGO_TRACKS,
    LYT0_ALGO_GRID,
    LYT0_ALGO_SLIVER,
    LYT0_ALGO_POPOVER,
    LYT0_ALGO_CUSTOM,
} lyt0_algo;

enum {
    LYT0_ALGO_COUNT = LYT0_ALGO_CUSTOM + 1,
};

typedef enum lyt0_axis {
    LYT0_AXIS_HORIZONTAL = 0,
    LYT0_AXIS_VERTICAL,
} lyt0_axis;

typedef enum lyt0_align {
    LYT0_ALIGN_START = 0,
    LYT0_ALIGN_CENTER,
    LYT0_ALIGN_END,
    LYT0_ALIGN_STRETCH,
} lyt0_align;

typedef enum lyt0_distribute_mode {
    LYT0_DISTRIBUTE_WATERFILL = 0,
    LYT0_DISTRIBUTE_PROPORTIONAL,
} lyt0_distribute_mode;

typedef enum lyt0_size_kind {
    LYT0_SIZE_FIT = 0,
    LYT0_SIZE_GROW,
    LYT0_SIZE_FIXED,
    LYT0_SIZE_PERCENT,
} lyt0_size_kind;

typedef enum lyt0_reason {
    LYT0_REASON_NONE = 0,
    LYT0_REASON_FIXED,
    LYT0_REASON_FIT_CONTENT,
    LYT0_REASON_FIT_TEXT,
    LYT0_REASON_PERCENT,
    LYT0_REASON_GROW_WATERFILL,
    LYT0_REASON_GROW_PROPORTIONAL,
    LYT0_REASON_SHRINK_WATERFILL,
    LYT0_REASON_SHRINK_PROPORTIONAL,
    LYT0_REASON_STRETCH,
    LYT0_REASON_CLAMP_MIN,
    LYT0_REASON_CLAMP_MAX,
    LYT0_REASON_CACHED,
} lyt0_reason;

enum {
    LYT0_REASON_COUNT = LYT0_REASON_CACHED + 1,
};

typedef enum lyt0_attach_kind {
    LYT0_ATTACH_NONE = 0,
    LYT0_ATTACH_CLIP_SCROLL,
    LYT0_ATTACH_POPOVER,
    LYT0_ATTACH_TRACKS,
    LYT0_ATTACH_GRID,
    LYT0_ATTACH_SLIVER,
} lyt0_attach_kind;

typedef enum lyt0_anchor_point {
    LYT0_ANCHOR_LEFT_TOP = 0,
    LYT0_ANCHOR_LEFT_CENTER,
    LYT0_ANCHOR_LEFT_BOTTOM,
    LYT0_ANCHOR_CENTER_TOP,
    LYT0_ANCHOR_CENTER_CENTER,
    LYT0_ANCHOR_CENTER_BOTTOM,
    LYT0_ANCHOR_RIGHT_TOP,
    LYT0_ANCHOR_RIGHT_CENTER,
    LYT0_ANCHOR_RIGHT_BOTTOM,
} lyt0_anchor_point;

typedef enum lyt0_track_kind {
    LYT0_TRACK_FIXED = 0,
    LYT0_TRACK_GROW,
} lyt0_track_kind;

typedef enum lyt0_track_priority {
    LYT0_TRACK_KEEP = 0,
    LYT0_TRACK_NORMAL,
    LYT0_TRACK_HIDE_EARLY,
} lyt0_track_priority;

typedef struct lyt0_id {
    uint64_t value;
} lyt0_id;

typedef struct lyt0_rev {
    uint64_t value;
} lyt0_rev;

typedef struct lyt0_node_idx {
    uint32_t value;
} lyt0_node_idx;

typedef struct lyt0_attach_idx {
    uint32_t value;
} lyt0_attach_idx;

typedef struct lyt0_mem_desc {
    void *data;
    size_t size;
    size_t alignment;
    lyt0_storage_kind kind;
} lyt0_mem_desc;

typedef struct lyt0_limits {
    uint32_t max_nodes;
    uint32_t max_attachments;
    uint32_t max_depth;
    uint32_t max_evals;
    uint32_t max_text_calls;
    uint32_t max_cache_entries;
} lyt0_limits;

typedef struct lyt0_edges {
    float left;
    float right;
    float top;
    float bottom;
} lyt0_edges;

typedef struct lyt0_axis_sizing {
    lyt0_size_kind kind;
    float value;
    float min;
    float max;
    float weight;
} lyt0_axis_sizing;

typedef struct lyt0_paragraph_token {
    uint64_t handle;
    uint32_t version;
    uint32_t flags;
} lyt0_paragraph_token;

typedef struct lyt0_paragraph_result {
    lyt0_paragraph_token token;
    float width;
    float height;
    float first_baseline;
    float last_baseline;
    float min_content_width;
    float max_content_width;
    uint32_t line_count;
    uint32_t flags;
} lyt0_paragraph_result;

typedef struct lyt0_paragraph_entry {
    lyt0_node_idx node;
    uint32_t reserved;
    lyt0_paragraph_result result;
} lyt0_paragraph_entry;

typedef struct lyt0_text_spec {
    const char *utf8;
    uint32_t len;
    uint32_t style_id;
    uint32_t flags;
} lyt0_text_spec;

/* max_width <= 0 or max_height <= 0 means unconstrained on that axis. */
typedef struct lyt0_text_constraint {
    float max_width;
    float max_height;
    lyt0_rev env_rev;
    uint32_t flags;
} lyt0_text_constraint;

typedef lyt0_status (*lyt0_text_measure_fn)(void *user_data, lyt0_id node_id, const lyt0_text_spec *text,
                                            const lyt0_text_constraint *constraint, lyt0_paragraph_result *out_result);

typedef struct lyt0_text_host {
    lyt0_text_measure_fn measure;
    void *user_data;
} lyt0_text_host;

typedef struct lyt0_topology {
    lyt0_node_idx coord_space;
    lyt0_node_idx clip_parent;
    lyt0_node_idx anchor_target;
    lyt0_node_idx sticky_region;
    lyt0_node_idx collision_boundary;
} lyt0_topology;

typedef struct lyt0_scroll_attach {
    float scroll_x;
    float scroll_y;
    float content_width;
    float content_height;
} lyt0_scroll_attach;

typedef struct lyt0_popover_attach {
    float offset_x;
    float offset_y;
    float expand_x;
    float expand_y;
    lyt0_anchor_point element_point;
    lyt0_anchor_point target_point;
    uint32_t placement_flags;
} lyt0_popover_attach;

typedef struct lyt0_tracks_attach {
    uint32_t track_count;
    float track_gap;
    float min_track_size;
} lyt0_tracks_attach;

typedef struct lyt0_grid_attach {
    uint32_t columns;
    uint32_t rows;
    float col_gap;
    float row_gap;
} lyt0_grid_attach;

typedef struct lyt0_sliver_attach {
    uint64_t item_count;
    double item_extent;
    double viewport_origin;
    uint32_t overscan;
    uint64_t first_item;
    uint64_t last_item;
    double clamped_origin;
} lyt0_sliver_attach;

typedef struct lyt0_track_spec {
    lyt0_track_kind kind;
    lyt0_track_priority priority;
    uint32_t drop_rank;
    float min_size;
    float preferred_size;
    float max_size;
    float weight;
    uint32_t flags;
} lyt0_track_spec;

typedef struct lyt0_sliver_spec {
    uint64_t total_items;
    double item_extent;
    double viewport_origin;
    float viewport_extent;
    uint32_t overscan;
} lyt0_sliver_spec;

typedef struct lyt0_sliver_window {
    uint64_t first_item;
    uint64_t last_item;
    uint32_t visible_count;
    uint32_t reserved;
    double clamped_origin;
    double total_extent;
} lyt0_sliver_window;

typedef struct lyt0_sliver_cell {
    uint64_t item_index;
    uint32_t track_index;
    float x;
    float y;
    float width;
    float height;
} lyt0_sliver_cell;

typedef union lyt0_attach_data {
    lyt0_scroll_attach scroll;
    lyt0_popover_attach popover;
    lyt0_tracks_attach tracks;
    lyt0_grid_attach grid;
    lyt0_sliver_attach sliver;
} lyt0_attach_data;

typedef struct lyt0_attach {
    lyt0_attach_kind kind;
    uint32_t flags;
    lyt0_topology topology;
    lyt0_attach_data data;
} lyt0_attach;

typedef struct lyt0_decl {
    lyt0_id id;
    lyt0_rev rev;
    lyt0_node_idx parent;
    lyt0_algo algo;
    lyt0_axis axis;
    lyt0_align main_align;
    lyt0_align cross_align;
    lyt0_distribute_mode distribute;
    lyt0_axis_sizing width;
    lyt0_axis_sizing height;
    lyt0_edges padding;
    float gap;
    uint32_t flags;
    lyt0_text_spec text;
    lyt0_attach_idx attach;
} lyt0_decl;

typedef struct lyt0_box {
    float x;
    float y;
    float width;
    float height;
    lyt0_attach_idx attach;
    uint32_t flags;
} lyt0_box;

LYT0_STATIC_ASSERT(sizeof(lyt0_box) == 24, "lyt0_box must remain 24 bytes");

typedef struct lyt0_reasons {
    uint8_t x;
    uint8_t y;
} lyt0_reasons;

LYT0_STATIC_ASSERT(sizeof(lyt0_reasons) == 2, "lyt0_reasons must remain 2 bytes");

typedef struct lyt0_solve_config {
    float viewport_width;
    float viewport_height;
    lyt0_rev env_rev;
    uint32_t mode_flags;
    lyt0_text_host text_host;
} lyt0_solve_config;

typedef struct lyt0_cache_stats {
    uint32_t entries;
    uint32_t capacity;
    uint64_t hits;
    uint64_t misses;
    uint64_t evictions;
} lyt0_cache_stats;

typedef struct lyt0_frame {
    uint64_t sequence;
    float viewport_width;
    float viewport_height;
    uint32_t mode_flags;
    uint32_t node_count;
    uint32_t attach_count;
    uint32_t paragraph_count;
    const lyt0_box *boxes;
    const lyt0_reasons *reasons;
    const lyt0_id *ids;
    const lyt0_attach *attachments;
    const lyt0_paragraph_entry *paragraphs;
} lyt0_frame;

/* Returns 0 if limits are invalid or required byte count overflows size_t. */
size_t lyt0_required_memory(const lyt0_limits *limits);
lyt0_status lyt0_init(lyt0_mem_desc mem, const lyt0_limits *limits, lyt0_ctx **out_ctx);
void lyt0_reset(lyt0_ctx *ctx);

/* Direct declarative solve; attachments may be NULL when attach_count == 0. */
lyt0_status lyt0_solve_decls(lyt0_ctx *ctx, const lyt0_solve_config *config, const lyt0_decl *decls,
                             uint32_t decl_count, const lyt0_attach *attachments, uint32_t attach_count,
                             lyt0_frame *out_frame);

/* Incremental staged frame builder; failed commits keep the prior frame intact. */
lyt0_status lyt0_frame_begin(lyt0_ctx *ctx, const lyt0_solve_config *config);
lyt0_status lyt0_node_push(lyt0_ctx *ctx, const lyt0_decl *decl, lyt0_node_idx *out_idx);
lyt0_status lyt0_attach_push(lyt0_ctx *ctx, const lyt0_attach *attach, lyt0_attach_idx *out_idx);
lyt0_status lyt0_frame_commit(lyt0_ctx *ctx, lyt0_frame *out_frame);
void lyt0_frame_abort(lyt0_ctx *ctx);

/* Pinned immutable declarations remain recomputable across geometry cache eviction. */
lyt0_status lyt0_retain_decls(lyt0_ctx *ctx, const lyt0_decl *decls, uint32_t decl_count,
                              const lyt0_attach *attachments, uint32_t attach_count);
lyt0_status lyt0_solve_retained(lyt0_ctx *ctx, const lyt0_solve_config *config, lyt0_frame *out_frame);
uint32_t lyt0_retained_count(const lyt0_ctx *ctx);

lyt0_frame lyt0_committed_frame(const lyt0_ctx *ctx);
const lyt0_cache *lyt0_ctx_cache(const lyt0_ctx *ctx);
lyt0_cache_stats lyt0_cache_stats_of(const lyt0_cache *cache);
void lyt0_cache_clear(lyt0_ctx *ctx);

/* out_idx and out_box are nullable; populated only when returning true. */
bool lyt0_frame_find_box(const lyt0_frame *frame, lyt0_id id, lyt0_node_idx *out_idx, lyt0_box *out_box);
bool lyt0_frame_find_paragraph(const lyt0_frame *frame, lyt0_node_idx node, lyt0_paragraph_result *out_result);

const char *lyt0_status_name(lyt0_status status);
const char *lyt0_reason_name(lyt0_reason reason);

/* Stateless weighted track-budget and responsive column policies. */
lyt0_status lyt0_tracks_solve_weighted(const lyt0_track_spec *tracks, uint32_t track_count, float available_size,
                                       float gap, float *out_sizes);
lyt0_status lyt0_tracks_solve_responsive(const lyt0_track_spec *tracks, uint32_t track_count, int32_t available_width,
                                         int32_t *out_widths, bool *out_shown, bool *out_needs_hscroll);
lyt0_status lyt0_tracks_resize_pair(int32_t left_width, int32_t left_min, int32_t right_width, int32_t right_min,
                                    int32_t requested_left, int32_t *out_left, int32_t *out_right);

/* O(visible) virtual viewport window and large-coordinate sliver emission. */
lyt0_status lyt0_sliver_compute_window(const lyt0_sliver_spec *spec, lyt0_sliver_window *out_window);
float lyt0_sliver_item_offset(uint64_t item_index, double item_extent, double clamped_origin);
lyt0_status lyt0_sliver_emit_grid(const lyt0_sliver_spec *spec, const float *track_sizes, uint32_t track_count,
                                  float track_gap, lyt0_sliver_cell *out_cells, uint32_t cell_cap,
                                  lyt0_sliver_window *out_window, uint32_t *out_cell_count, uint64_t *out_work_units);

static inline lyt0_id lyt0_id_make(uint64_t value) {
    lyt0_id id;
    id.value = value;
    return id;
}

static inline bool lyt0_id_equal(lyt0_id a, lyt0_id b) {
    return a.value == b.value;
}

static inline lyt0_rev lyt0_rev_make(uint64_t value) {
    lyt0_rev rev;
    rev.value = value;
    return rev;
}

static inline bool lyt0_rev_equal(lyt0_rev a, lyt0_rev b) {
    return a.value == b.value;
}

static inline lyt0_node_idx lyt0_node_idx_make(uint32_t value) {
    lyt0_node_idx idx;
    idx.value = value;
    return idx;
}

static inline lyt0_node_idx lyt0_node_idx_invalid(void) {
    return lyt0_node_idx_make(LYT0_INVALID_NODE_VALUE);
}

static inline bool lyt0_node_idx_is_valid(lyt0_node_idx idx) {
    return idx.value != LYT0_INVALID_NODE_VALUE;
}

static inline lyt0_attach_idx lyt0_attach_idx_make(uint32_t value) {
    lyt0_attach_idx idx;
    idx.value = value;
    return idx;
}

static inline lyt0_attach_idx lyt0_attach_idx_invalid(void) {
    return lyt0_attach_idx_make(LYT0_INVALID_ATTACH_VALUE);
}

static inline bool lyt0_attach_idx_is_valid(lyt0_attach_idx idx) {
    return idx.value != LYT0_INVALID_ATTACH_VALUE;
}

static inline lyt0_edges lyt0_edges_make(float left, float right, float top, float bottom) {
    lyt0_edges edges;
    edges.left = left;
    edges.right = right;
    edges.top = top;
    edges.bottom = bottom;
    return edges;
}

static inline lyt0_edges lyt0_edges_all(float value) {
    return lyt0_edges_make(value, value, value, value);
}

static inline lyt0_edges lyt0_edges_xy(float horizontal, float vertical) {
    return lyt0_edges_make(horizontal, horizontal, vertical, vertical);
}

static inline lyt0_axis_sizing lyt0_size_fit(float min_val, float max_val) {
    lyt0_axis_sizing s;
    s.kind = LYT0_SIZE_FIT;
    s.value = 0.0f;
    s.min = min_val;
    s.max = max_val;
    s.weight = 1.0f;
    return s;
}

static inline lyt0_axis_sizing lyt0_size_fixed(float value) {
    lyt0_axis_sizing s;
    s.kind = LYT0_SIZE_FIXED;
    s.value = value;
    s.min = 0.0f;
    s.max = 0.0f;
    s.weight = 1.0f;
    return s;
}

static inline lyt0_axis_sizing lyt0_size_grow(float min_val, float max_val) {
    lyt0_axis_sizing s;
    s.kind = LYT0_SIZE_GROW;
    s.value = 0.0f;
    s.min = min_val;
    s.max = max_val;
    s.weight = 1.0f;
    return s;
}

static inline lyt0_axis_sizing lyt0_size_grow_weighted(float min_val, float max_val, float weight) {
    lyt0_axis_sizing s;
    s.kind = LYT0_SIZE_GROW;
    s.value = 0.0f;
    s.min = min_val;
    s.max = max_val;
    s.weight = weight;
    return s;
}

static inline lyt0_axis_sizing lyt0_size_percent(float ratio, float min_val, float max_val) {
    lyt0_axis_sizing s;
    s.kind = LYT0_SIZE_PERCENT;
    s.value = ratio;
    s.min = min_val;
    s.max = max_val;
    s.weight = 1.0f;
    return s;
}

static inline lyt0_topology lyt0_topology_empty(void) {
    lyt0_topology topo;
    topo.coord_space = lyt0_node_idx_invalid();
    topo.clip_parent = lyt0_node_idx_invalid();
    topo.anchor_target = lyt0_node_idx_invalid();
    topo.sticky_region = lyt0_node_idx_invalid();
    topo.collision_boundary = lyt0_node_idx_invalid();
    return topo;
}

static inline lyt0_limits lyt0_limits_default(void) {
    lyt0_limits lim;
    lim.max_nodes = 256U;
    lim.max_attachments = 64U;
    lim.max_depth = 64U;
    lim.max_evals = 8192U;
    lim.max_text_calls = 256U;
    lim.max_cache_entries = 128U;
    return lim;
}

static inline lyt0_decl lyt0_decl_default(lyt0_id id, lyt0_node_idx parent) {
    lyt0_decl d;
    d.id = id;
    d.rev = lyt0_rev_make(1U);
    d.parent = parent;
    d.algo = LYT0_ALGO_CORE;
    d.axis = LYT0_AXIS_HORIZONTAL;
    d.main_align = LYT0_ALIGN_START;
    d.cross_align = LYT0_ALIGN_START;
    d.distribute = LYT0_DISTRIBUTE_WATERFILL;
    d.width = lyt0_size_fit(0.0f, 0.0f);
    d.height = lyt0_size_fit(0.0f, 0.0f);
    d.padding = lyt0_edges_all(0.0f);
    d.gap = 0.0f;
    d.flags = 0U;
    d.text.utf8 = NULL;
    d.text.len = 0U;
    d.text.style_id = 0U;
    d.text.flags = 0U;
    d.attach = lyt0_attach_idx_invalid();
    return d;
}

#ifdef __cplusplus
}
#endif

#endif
