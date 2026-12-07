#ifdef __clang__
#pragma STDC FP_CONTRACT OFF
#endif
#ifdef __FAST_MATH__
#error "test_fuzz_invariants requires IEEE-754 arithmetic; disable -ffast-math"
#endif

#include "gishur.h"

#include <math.h>
#include <stdalign.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum {
    FUZZ_MAX_NODES = 64,
    FUZZ_MAX_ATTACH = 64,
    FUZZ_MAX_DEPTH = 16,
    FUZZ_TREE_COUNT = 600,
    FUZZ_REPOS_ROUNDS = 3,
    FUZZ_TRACK_CASES = 200,
    FUZZ_COHERENCE_TREES = 100,
    BENCH_NODES = 256,
    BENCH_ITERS = 2000,
};

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
            exit(1);                                                                                                   \
        }                                                                                                              \
    } while (0)

typedef struct rng_state {
    uint64_t s;
} rng_state;

typedef enum text_fault_mode {
    TEXT_FAULT_NONE = 0,
    TEXT_FAULT_ERR,
    TEXT_FAULT_NAN_W,
    TEXT_FAULT_INF_H,
    TEXT_FAULT_NEG_W,
    TEXT_FAULT_NEG_H,
} text_fault_mode;

typedef struct fuzz_text_host {
    uint64_t call_count;
    uint32_t version_counter;
    text_fault_mode fault;
} fuzz_text_host;

typedef struct frame_snapshot {
    uint64_t sequence;
    float viewport_width;
    float viewport_height;
    uint32_t mode_flags;
    uint32_t node_count;
    uint32_t attach_count;
    uint32_t paragraph_count;
    const gishur_box *orig_boxes;
    const gishur_reasons *orig_reasons;
    const gishur_id *orig_ids;
    const gishur_attach *orig_attachments;
    const gishur_paragraph_entry *orig_paragraphs;
    gishur_box boxes[FUZZ_MAX_NODES];
    gishur_reasons reasons[FUZZ_MAX_NODES];
    gishur_id ids[FUZZ_MAX_NODES];
    gishur_attach attachments[FUZZ_MAX_ATTACH];
    gishur_paragraph_entry paragraphs[FUZZ_MAX_NODES];
} frame_snapshot;

typedef struct fuzz_tree {
    float viewport_width;
    float viewport_height;
    gishur_decl decls[FUZZ_MAX_NODES];
    gishur_attach attachments[FUZZ_MAX_ATTACH];
    uint32_t decl_count;
    uint32_t attach_count;
    uint32_t scroll_nodes[FUZZ_MAX_NODES];
    uint32_t scroll_count;
} fuzz_tree;

static const char *const text_samples[] = {
    "a",
    "hi",
    "layout",
    "gishur engine",
    "scroll reposition",
    "multi-byte UTF-8: h\xC3\xA9llo \xE4\xB8\x96\xE7\x95\x8C",
    "long wrapping paragraph for intrinsic width and height passes",
    "",
};

static uint64_t rng_next(rng_state *r) {
    r->s += UINT64_C(0x9e3779b97f4a7c15);
    uint64_t z = r->s;
    z = (z ^ (z >> 30U)) * UINT64_C(0xbf58476d1ce4e5b9);
    z = (z ^ (z >> 27U)) * UINT64_C(0x94d049bb133111eb);
    return z ^ (z >> 31U);
}

static uint32_t rng_u32(rng_state *r, uint32_t bound) {
    return (bound > 0U) ? (uint32_t)(rng_next(r) % (uint64_t)bound) : 0U;
}

static bool rng_chance(rng_state *r, uint32_t num, uint32_t den) {
    return rng_u32(r, den) < num;
}

static float rng_float(rng_state *r, float lo, float hi) {
    uint32_t bits = (uint32_t)(rng_next(r) >> 40U);
    float t = (float)bits / 16777216.0f;
    return lo + t * (hi - lo);
}

static uint32_t f32_bits(float v) {
    uint32_t u = 0U;
    memcpy(&u, &v, sizeof u);
    return u;
}

static uint64_t f64_bits(double v) {
    uint64_t u = 0U;
    memcpy(&u, &v, sizeof u);
    return u;
}

static gishur_ctx *alloc_ctx(gishur_limits lim, void **out_buf) {
    size_t req = gishur_required_memory(&lim);
    CHECK(req > 0U);
    void *buf = malloc(req);
    CHECK(buf != NULL);
    gishur_mem_desc mem = {
        .data = buf,
        .size = req,
        .alignment = alignof(max_align_t),
        .kind = GISHUR_STORAGE_ALLOCATED,
    };
    gishur_ctx *ctx = NULL;
    CHECK(gishur_init(mem, &lim, &ctx) == GISHUR_OK);
    CHECK(ctx != NULL);
    *out_buf = buf;
    return ctx;
}

static gishur_status fuzz_measure_text(void *user_data, gishur_id node_id, const gishur_text_spec *text,
                                       const gishur_text_constraint *constraint, gishur_paragraph_result *out_result) {
    fuzz_text_host *host = (fuzz_text_host *)user_data;
    host->call_count++;
    switch (host->fault) {
    case TEXT_FAULT_ERR:
        return GISHUR_ERR_TEXT_MEASURE;
    case TEXT_FAULT_NAN_W:
        *out_result = (gishur_paragraph_result){.width = NAN, .height = 16.0f};
        return GISHUR_OK;
    case TEXT_FAULT_INF_H:
        *out_result = (gishur_paragraph_result){.width = 40.0f, .height = INFINITY};
        return GISHUR_OK;
    case TEXT_FAULT_NEG_W:
        *out_result = (gishur_paragraph_result){.width = -4.0f, .height = 16.0f};
        return GISHUR_OK;
    case TEXT_FAULT_NEG_H:
        *out_result = (gishur_paragraph_result){.width = 40.0f, .height = -2.0f};
        return GISHUR_OK;
    case TEXT_FAULT_NONE:
        break;
    }

    float char_w = 7.5f + (float)(text->style_id % 4U) * 1.25f + (float)(constraint->env_rev.value % 3U) * 0.5f;
    float line_h = 16.0f + (float)(text->style_id % 3U) * 2.0f;
    float full_w = (float)text->len * char_w;
    uint32_t lines = 1U;
    float width = full_w;
    if (constraint->max_width > 0.0f && full_w > constraint->max_width) {
        uint32_t per_line = (uint32_t)(constraint->max_width / char_w);
        if (per_line < 1U) {
            per_line = 1U;
        }
        lines = (text->len + per_line - 1U) / per_line;
        float wrapped_w = (float)per_line * char_w;
        width = (full_w < wrapped_w) ? full_w : wrapped_w;
    }

    host->version_counter++;
    *out_result = (gishur_paragraph_result){
        .token =
            {
                .handle = node_id.value ^ (constraint->env_rev.value << 32U),
                .version = host->version_counter,
                .flags = text->flags,
            },
        .width = width,
        .height = (float)lines * line_h,
        .first_baseline = line_h * 0.75f,
        .last_baseline = ((float)lines - 0.25f) * line_h,
        .min_content_width = (text->len > 0U) ? char_w : 0.0f,
        .max_content_width = full_w,
        .line_count = lines,
        .flags = text->flags,
    };
    return GISHUR_OK;
}

static void snapshot_capture(const gishur_frame *f, frame_snapshot *out) {
    CHECK(f->node_count <= FUZZ_MAX_NODES);
    CHECK(f->attach_count <= FUZZ_MAX_ATTACH);
    CHECK(f->paragraph_count <= FUZZ_MAX_NODES);
    memset(out, 0, sizeof *out);
    out->sequence = f->sequence;
    out->viewport_width = f->viewport_width;
    out->viewport_height = f->viewport_height;
    out->mode_flags = f->mode_flags;
    out->node_count = f->node_count;
    out->attach_count = f->attach_count;
    out->paragraph_count = f->paragraph_count;
    out->orig_boxes = f->boxes;
    out->orig_reasons = f->reasons;
    out->orig_ids = f->ids;
    out->orig_attachments = f->attachments;
    out->orig_paragraphs = f->paragraphs;
    if (f->node_count > 0U) {
        memcpy(out->boxes, f->boxes, (size_t)f->node_count * sizeof *out->boxes);
        memcpy(out->reasons, f->reasons, (size_t)f->node_count * sizeof *out->reasons);
        memcpy(out->ids, f->ids, (size_t)f->node_count * sizeof *out->ids);
    }
    if (f->attach_count > 0U) {
        memcpy(out->attachments, f->attachments, (size_t)f->attach_count * sizeof *out->attachments);
    }
    if (f->paragraph_count > 0U) {
        memcpy(out->paragraphs, f->paragraphs, (size_t)f->paragraph_count * sizeof *out->paragraphs);
    }
}

static void assert_attach_exact(const gishur_attach *a, const gishur_attach *b) {
    CHECK(a->kind == b->kind);
    CHECK(a->flags == b->flags);
    CHECK(a->topology.coord_space.value == b->topology.coord_space.value);
    CHECK(a->topology.clip_parent.value == b->topology.clip_parent.value);
    CHECK(a->topology.anchor_target.value == b->topology.anchor_target.value);
    CHECK(a->topology.sticky_region.value == b->topology.sticky_region.value);
    CHECK(a->topology.collision_boundary.value == b->topology.collision_boundary.value);
    switch (a->kind) {
    case GISHUR_ATTACH_NONE:
        break;
    case GISHUR_ATTACH_CLIP_SCROLL:
        CHECK(f32_bits(a->data.scroll.scroll_x) == f32_bits(b->data.scroll.scroll_x));
        CHECK(f32_bits(a->data.scroll.scroll_y) == f32_bits(b->data.scroll.scroll_y));
        CHECK(f32_bits(a->data.scroll.content_width) == f32_bits(b->data.scroll.content_width));
        CHECK(f32_bits(a->data.scroll.content_height) == f32_bits(b->data.scroll.content_height));
        break;
    case GISHUR_ATTACH_POPOVER:
        CHECK(f32_bits(a->data.popover.offset_x) == f32_bits(b->data.popover.offset_x));
        CHECK(f32_bits(a->data.popover.offset_y) == f32_bits(b->data.popover.offset_y));
        CHECK(f32_bits(a->data.popover.expand_x) == f32_bits(b->data.popover.expand_x));
        CHECK(f32_bits(a->data.popover.expand_y) == f32_bits(b->data.popover.expand_y));
        CHECK(a->data.popover.element_point == b->data.popover.element_point);
        CHECK(a->data.popover.target_point == b->data.popover.target_point);
        CHECK(a->data.popover.placement_flags == b->data.popover.placement_flags);
        break;
    case GISHUR_ATTACH_TRACKS:
        CHECK(a->data.tracks.track_count == b->data.tracks.track_count);
        CHECK(f32_bits(a->data.tracks.track_gap) == f32_bits(b->data.tracks.track_gap));
        CHECK(f32_bits(a->data.tracks.min_track_size) == f32_bits(b->data.tracks.min_track_size));
        break;
    case GISHUR_ATTACH_GRID:
        CHECK(a->data.grid.columns == b->data.grid.columns);
        CHECK(a->data.grid.rows == b->data.grid.rows);
        CHECK(f32_bits(a->data.grid.col_gap) == f32_bits(b->data.grid.col_gap));
        CHECK(f32_bits(a->data.grid.row_gap) == f32_bits(b->data.grid.row_gap));
        break;
    case GISHUR_ATTACH_SLIVER:
        CHECK(a->data.sliver.item_count == b->data.sliver.item_count);
        CHECK(f64_bits(a->data.sliver.item_extent) == f64_bits(b->data.sliver.item_extent));
        CHECK(f64_bits(a->data.sliver.viewport_origin) == f64_bits(b->data.sliver.viewport_origin));
        CHECK(a->data.sliver.overscan == b->data.sliver.overscan);
        CHECK(a->data.sliver.first_item == b->data.sliver.first_item);
        CHECK(a->data.sliver.last_item == b->data.sliver.last_item);
        CHECK(f64_bits(a->data.sliver.clamped_origin) == f64_bits(b->data.sliver.clamped_origin));
        break;
    }
}

static void assert_paragraph_exact(const gishur_paragraph_entry *a, const gishur_paragraph_entry *b,
                                   bool check_version) {
    CHECK(a->node.value == b->node.value);
    CHECK(a->reserved == b->reserved);
    CHECK(a->result.token.handle == b->result.token.handle);
    if (check_version) {
        CHECK(a->result.token.version == b->result.token.version);
    }
    CHECK(a->result.token.flags == b->result.token.flags);
    CHECK(f32_bits(a->result.width) == f32_bits(b->result.width));
    CHECK(f32_bits(a->result.height) == f32_bits(b->result.height));
    CHECK(f32_bits(a->result.first_baseline) == f32_bits(b->result.first_baseline));
    CHECK(f32_bits(a->result.last_baseline) == f32_bits(b->result.last_baseline));
    CHECK(f32_bits(a->result.min_content_width) == f32_bits(b->result.min_content_width));
    CHECK(f32_bits(a->result.max_content_width) == f32_bits(b->result.max_content_width));
    CHECK(a->result.line_count == b->result.line_count);
    CHECK(a->result.flags == b->result.flags);
}

static void assert_frames_bit_exact(const gishur_frame *a, const gishur_frame *b, bool check_version,
                                    float *io_max_delta) {
    CHECK(f32_bits(a->viewport_width) == f32_bits(b->viewport_width));
    CHECK(f32_bits(a->viewport_height) == f32_bits(b->viewport_height));
    CHECK(a->mode_flags == b->mode_flags);
    CHECK(a->node_count == b->node_count);
    CHECK(a->attach_count == b->attach_count);
    CHECK(a->paragraph_count == b->paragraph_count);

    for (uint32_t i = 0U; i < a->node_count; i++) {
        float dx = fabsf(a->boxes[i].x - b->boxes[i].x);
        float dy = fabsf(a->boxes[i].y - b->boxes[i].y);
        float dw = fabsf(a->boxes[i].width - b->boxes[i].width);
        float dh = fabsf(a->boxes[i].height - b->boxes[i].height);
        if (io_max_delta != NULL) {
            if (dx > *io_max_delta) {
                *io_max_delta = dx;
            }
            if (dy > *io_max_delta) {
                *io_max_delta = dy;
            }
            if (dw > *io_max_delta) {
                *io_max_delta = dw;
            }
            if (dh > *io_max_delta) {
                *io_max_delta = dh;
            }
        }
        CHECK(f32_bits(a->boxes[i].x) == f32_bits(b->boxes[i].x));
        CHECK(f32_bits(a->boxes[i].y) == f32_bits(b->boxes[i].y));
        CHECK(f32_bits(a->boxes[i].width) == f32_bits(b->boxes[i].width));
        CHECK(f32_bits(a->boxes[i].height) == f32_bits(b->boxes[i].height));
        CHECK(a->boxes[i].attach.value == b->boxes[i].attach.value);
        CHECK(a->boxes[i].flags == b->boxes[i].flags);
        CHECK(a->reasons[i].x == b->reasons[i].x);
        CHECK(a->reasons[i].y == b->reasons[i].y);
        CHECK(a->ids[i].value == b->ids[i].value);
    }
    for (uint32_t i = 0U; i < a->attach_count; i++) {
        assert_attach_exact(&a->attachments[i], &b->attachments[i]);
    }
    for (uint32_t i = 0U; i < a->paragraph_count; i++) {
        assert_paragraph_exact(&a->paragraphs[i], &b->paragraphs[i], check_version);
    }
}

static void assert_committed_intact(const gishur_ctx *ctx, const frame_snapshot *snap) {
    gishur_frame cur = gishur_committed_frame(ctx);
    CHECK(cur.sequence == snap->sequence);
    CHECK(cur.boxes == snap->orig_boxes);
    CHECK(cur.reasons == snap->orig_reasons);
    CHECK(cur.ids == snap->orig_ids);
    CHECK(cur.attachments == snap->orig_attachments);
    CHECK(cur.paragraphs == snap->orig_paragraphs);

    gishur_frame expected = {
        .sequence = snap->sequence,
        .viewport_width = snap->viewport_width,
        .viewport_height = snap->viewport_height,
        .mode_flags = snap->mode_flags,
        .node_count = snap->node_count,
        .attach_count = snap->attach_count,
        .paragraph_count = snap->paragraph_count,
        .boxes = snap->boxes,
        .reasons = snap->reasons,
        .ids = snap->ids,
        .attachments = snap->attachments,
        .paragraphs = snap->paragraphs,
    };
    assert_frames_bit_exact(&cur, &expected, true, NULL);
}

static gishur_axis_sizing gen_axis_sizing(rng_state *r) {
    gishur_size_kind kind = (gishur_size_kind)rng_u32(r, 4U);
    float min_v = rng_chance(r, 4U, 10U) ? rng_float(r, 0.0f, 90.0f) : 0.0f;
    float max_v = rng_chance(r, 4U, 10U) ? rng_float(r, 10.0f, 360.0f) : 0.0f;
    if (rng_chance(r, 2U, 10U)) {
        /* Deliberately generate min > max with max > 0 so min-precedence is stressed. */
        max_v = rng_float(r, 10.0f, 80.0f);
        min_v = max_v + rng_float(r, 5.0f, 60.0f);
    }
    float weight = rng_chance(r, 2U, 10U) ? 0.0f : rng_float(r, 0.25f, 6.0f);
    switch (kind) {
    case GISHUR_SIZE_FIT:
        return (gishur_axis_sizing){
            .kind = GISHUR_SIZE_FIT,
            .value = 0.0f,
            .min = min_v,
            .max = max_v,
            .weight = weight,
        };
    case GISHUR_SIZE_GROW:
        return (gishur_axis_sizing){
            .kind = GISHUR_SIZE_GROW,
            .value = 0.0f,
            .min = min_v,
            .max = max_v,
            .weight = weight,
        };
    case GISHUR_SIZE_FIXED:
        return (gishur_axis_sizing){
            .kind = GISHUR_SIZE_FIXED,
            .value = rng_float(r, 0.0f, 240.0f),
            .min = min_v,
            .max = max_v,
            .weight = weight,
        };
    case GISHUR_SIZE_PERCENT:
        return (gishur_axis_sizing){
            .kind = GISHUR_SIZE_PERCENT,
            .value = rng_float(r, 0.0f, 1.35f),
            .min = min_v,
            .max = max_v,
            .weight = weight,
        };
    }
    return gishur_size_fit(0.0f, 0.0f);
}

static void gen_random_tree(rng_state *r, uint32_t seed_id, fuzz_tree *t) {
    memset(t, 0, sizeof *t);
    t->viewport_width = rng_float(r, 160.0f, 1600.0f);
    t->viewport_height = rng_float(r, 120.0f, 1200.0f);
    uint32_t n = 3U + rng_u32(r, FUZZ_MAX_NODES - 8U);
    t->decl_count = n;

    uint32_t depths[FUZZ_MAX_NODES] = {0};
    bool is_popover[FUZZ_MAX_NODES] = {false};

    for (uint32_t i = 0U; i < n; i++) {
        gishur_node_idx parent = gishur_node_idx_invalid();
        if (i > 0U) {
            uint32_t p = rng_u32(r, i);
            while (depths[p] >= FUZZ_MAX_DEPTH - 2U && p > 0U) {
                p = rng_u32(r, p);
            }
            parent = gishur_node_idx_make(p);
            depths[i] = depths[p] + 1U;
        } else {
            depths[i] = 1U;
        }

        gishur_decl d = gishur_decl_default(gishur_id_make(((uint64_t)seed_id << 16U) | (uint64_t)(i + 1U)), parent);
        d.rev = gishur_rev_make(1U + (uint64_t)rng_u32(r, 5U));
        d.axis = rng_chance(r, 1U, 2U) ? GISHUR_AXIS_HORIZONTAL : GISHUR_AXIS_VERTICAL;
        d.main_align = (gishur_align)rng_u32(r, 4U);
        d.cross_align = (gishur_align)rng_u32(r, 4U);
        d.distribute = rng_chance(r, 1U, 2U) ? GISHUR_DISTRIBUTE_WATERFILL : GISHUR_DISTRIBUTE_PROPORTIONAL;
        d.width = (i == 0U) ? gishur_size_fixed(t->viewport_width) : gen_axis_sizing(r);
        d.height = (i == 0U) ? gishur_size_fixed(t->viewport_height) : gen_axis_sizing(r);
        float pad_l = rng_chance(r, 1U, 2U) ? rng_float(r, 0.0f, 16.0f) : 0.0f;
        float pad_r = rng_chance(r, 1U, 2U) ? rng_float(r, 0.0f, 16.0f) : 0.0f;
        float pad_t = rng_chance(r, 1U, 2U) ? rng_float(r, 0.0f, 16.0f) : 0.0f;
        float pad_b = rng_chance(r, 1U, 2U) ? rng_float(r, 0.0f, 16.0f) : 0.0f;
        d.padding = gishur_edges_make(pad_l, pad_r, pad_t, pad_b);
        d.gap = rng_chance(r, 6U, 10U) ? rng_float(r, 0.0f, 18.0f) : 0.0f;

        if (rng_chance(r, 1U, 6U)) {
            d.flags |= GISHUR_DECL_MIN_WHOLE_X;
        } else if (rng_chance(r, 1U, 6U)) {
            d.flags |= GISHUR_DECL_MIN_ZERO_X;
        }
        if (rng_chance(r, 1U, 6U)) {
            d.flags |= GISHUR_DECL_MIN_WHOLE_Y;
        } else if (rng_chance(r, 1U, 6U)) {
            d.flags |= GISHUR_DECL_MIN_ZERO_Y;
        }
        if (rng_chance(r, 1U, 5U)) {
            d.flags |= GISHUR_DECL_CLIP;
        }

        if (rng_chance(r, 35U, 100U)) {
            uint32_t sample = rng_u32(r, (uint32_t)(sizeof text_samples / sizeof *text_samples));
            d.flags |= GISHUR_DECL_HAS_TEXT;
            d.text.utf8 = text_samples[sample];
            d.text.len = (uint32_t)strlen(text_samples[sample]);
            d.text.style_id = rng_u32(r, 8U);
            d.text.flags = rng_u32(r, 4U);
        }

        /* Assign layout algorithms and sparse attachments while keeping anchor graphs acyclic. */
        uint32_t roll = rng_u32(r, 100U);
        if (t->attach_count < FUZZ_MAX_ATTACH) {
            if (i == 0U || (roll < 24U)) {
                uint32_t ai = t->attach_count++;
                uint32_t clip_mode = rng_u32(r, 4U);
                uint32_t cflags = 0U;
                if (clip_mode == 1U) {
                    cflags = GISHUR_SCROLL_CLIP_X;
                } else if (clip_mode == 2U) {
                    cflags = GISHUR_SCROLL_CLIP_Y;
                } else if (clip_mode == 3U) {
                    cflags = GISHUR_SCROLL_CLIP_X | GISHUR_SCROLL_CLIP_Y;
                }
                float sx = rng_float(r, -80.0f, 320.0f);
                float sy = rng_float(r, -80.0f, 320.0f);
                t->attachments[ai] = (gishur_attach){
                    .kind = GISHUR_ATTACH_CLIP_SCROLL,
                    .flags = cflags,
                    .topology = gishur_topology_empty(),
                    .data.scroll =
                        {
                            .scroll_x = sx,
                            .scroll_y = sy,
                        },
                };
                d.attach = gishur_attach_idx_make(ai);
                t->scroll_nodes[t->scroll_count++] = i;
            } else if (i > 0U && roll < 42U) {
                uint32_t ai = t->attach_count++;
                gishur_topology topo = gishur_topology_empty();
                uint32_t pflags = rng_chance(r, 2U, 10U) ? GISHUR_POPOVER_ANCHOR_VIEWPORT : 0U;
                if (pflags == 0U && rng_chance(r, 7U, 10U)) {
                    /* Anchor to an earlier node (possibly scrolled or another popover) to stay acyclic. */
                    topo.anchor_target = gishur_node_idx_make(rng_u32(r, i));
                }
                if (rng_chance(r, 6U, 10U)) {
                    uint32_t b = rng_u32(r, i);
                    topo.collision_boundary = gishur_node_idx_make(is_popover[b] ? 0U : b);
                }
                float ox = rng_float(r, -120.0f, 120.0f);
                float oy = rng_float(r, -120.0f, 120.0f);
                float ex = rng_chance(r, 1U, 2U) ? rng_float(r, -25.0f, 25.0f) : 0.0f;
                float ey = rng_chance(r, 1U, 2U) ? rng_float(r, -25.0f, 25.0f) : 0.0f;
                gishur_anchor_point ep = (gishur_anchor_point)rng_u32(r, 9U);
                gishur_anchor_point tp = (gishur_anchor_point)rng_u32(r, 9U);
                t->attachments[ai] = (gishur_attach){
                    .kind = GISHUR_ATTACH_POPOVER,
                    .flags = 0U,
                    .topology = topo,
                    .data.popover =
                        {
                            .offset_x = ox,
                            .offset_y = oy,
                            .expand_x = ex,
                            .expand_y = ey,
                            .element_point = ep,
                            .target_point = tp,
                            .placement_flags = pflags,
                        },
                };
                d.algo = rng_chance(r, 1U, 2U) ? GISHUR_ALGO_POPOVER : GISHUR_ALGO_CORE;
                d.attach = gishur_attach_idx_make(ai);
                is_popover[i] = true;
            } else if (roll < 56U) {
                uint32_t ai = t->attach_count++;
                d.algo = GISHUR_ALGO_TRACKS;
                uint32_t tcnt = 1U + rng_u32(r, 8U);
                float tgap = rng_float(r, 0.0f, 12.0f);
                float tmin = rng_float(r, 16.0f, 80.0f);
                t->attachments[ai] = (gishur_attach){
                    .kind = GISHUR_ATTACH_TRACKS,
                    .flags = 0U,
                    .topology = gishur_topology_empty(),
                    .data.tracks =
                        {
                            .track_count = tcnt,
                            .track_gap = tgap,
                            .min_track_size = tmin,
                        },
                };
                d.attach = gishur_attach_idx_make(ai);
            } else if (roll < 68U) {
                uint32_t ai = t->attach_count++;
                d.algo = GISHUR_ALGO_SLIVER;
                uint64_t items = rng_chance(r, 1U, 2U) ? (uint64_t)(1000000ULL + rng_u32(r, 500000U))
                                                       : (uint64_t)(10U + rng_u32(r, 500U));
                double extent = 16.0 + (double)rng_u32(r, 32U);
                double origin =
                    rng_chance(r, 1U, 2U) ? (double)items * extent * 0.75 + 0.25 : (double)rng_u32(r, 4000U) + 0.5;
                t->attachments[ai] = (gishur_attach){
                    .kind = GISHUR_ATTACH_SLIVER,
                    .flags = 0U,
                    .topology = gishur_topology_empty(),
                    .data.sliver =
                        {
                            .item_count = items,
                            .item_extent = extent,
                            .viewport_origin = origin,
                            .overscan = rng_u32(r, 6U),
                        },
                };
                d.attach = gishur_attach_idx_make(ai);
            } else if (roll < 76U) {
                uint32_t ai = t->attach_count++;
                uint32_t gcols = 1U + rng_u32(r, 6U);
                uint32_t grows = 1U + rng_u32(r, 6U);
                float cgap = rng_float(r, 0.0f, 10.0f);
                float rgap = rng_float(r, 0.0f, 10.0f);
                t->attachments[ai] = (gishur_attach){
                    .kind = GISHUR_ATTACH_GRID,
                    .flags = 0U,
                    .topology = gishur_topology_empty(),
                    .data.grid =
                        {
                            .columns = gcols,
                            .rows = grows,
                            .col_gap = cgap,
                            .row_gap = rgap,
                        },
                };
                d.attach = gishur_attach_idx_make(ai);
            }
        }

        t->decls[i] = d;
    }
}

static bool node_in_popover_subtree(const fuzz_tree *t, uint32_t idx) {
    uint32_t cur = idx;
    while (cur < t->decl_count) {
        gishur_attach_idx ai = t->decls[cur].attach;
        if (gishur_attach_idx_is_valid(ai) && t->attachments[ai.value].kind == GISHUR_ATTACH_POPOVER) {
            return true;
        }
        gishur_node_idx p = t->decls[cur].parent;
        if (!gishur_node_idx_is_valid(p)) {
            break;
        }
        cur = p.value;
    }
    return false;
}

static void verify_structural_invariants(const fuzz_tree *t, const gishur_frame *f) {
    CHECK(f->node_count == t->decl_count);
    CHECK(f->attach_count == t->attach_count);

    for (uint32_t i = 0U; i < f->node_count; i++) {
        const gishur_box *b = &f->boxes[i];
        const gishur_decl *d = &t->decls[i];
        CHECK(isfinite(b->x) && isfinite(b->y) && isfinite(b->width) && isfinite(b->height));
        CHECK(b->width >= 0.0f && b->height >= 0.0f);
        CHECK(f->reasons[i].x < GISHUR_REASON_COUNT);
        CHECK(f->reasons[i].y < GISHUR_REASON_COUNT);
        CHECK(gishur_id_equal(f->ids[i], d->id));
        CHECK(b->attach.value == d->attach.value);

        bool popover =
            gishur_attach_idx_is_valid(d->attach) && t->attachments[d->attach.value].kind == GISHUR_ATTACH_POPOVER;
        if (!popover) {
            if ((d->flags & GISHUR_DECL_MIN_ZERO_X) == 0U && d->width.min > 0.0f) {
                CHECK(b->width + 1e-3f >= d->width.min);
            }
            if ((d->flags & GISHUR_DECL_MIN_ZERO_Y) == 0U && d->height.min > 0.0f) {
                CHECK(b->height + 1e-3f >= d->height.min);
            }
        } else {
            const gishur_attach *att = &f->attachments[d->attach.value];
            gishur_node_idx bound = att->topology.collision_boundary;
            if (gishur_node_idx_is_valid(bound) && !node_in_popover_subtree(t, bound.value)) {
                const gishur_box *bb = &f->boxes[bound.value];
                float max_x = fmaxf(bb->x, bb->x + bb->width - b->width);
                float max_y = fmaxf(bb->y, bb->y + bb->height - b->height);
                CHECK(b->x >= bb->x - 1e-3f && b->x <= max_x + 1e-3f);
                CHECK(b->y >= bb->y - 1e-3f && b->y <= max_y + 1e-3f);
            }
        }

        if ((d->flags & GISHUR_DECL_HAS_TEXT) != 0U) {
            CHECK((b->flags & GISHUR_BOX_HAS_TEXT) != 0U);
            gishur_paragraph_result pr = {0};
            CHECK(gishur_frame_find_paragraph(f, gishur_node_idx_make(i), &pr));
            CHECK(isfinite(pr.width) && isfinite(pr.height) && pr.width >= 0.0f && pr.height >= 0.0f);
        }
    }
}

static void run_fuzz_random_trees(rng_state *r) {
    gishur_limits lim = {
        .max_nodes = FUZZ_MAX_NODES,
        .max_attachments = FUZZ_MAX_ATTACH,
        .max_depth = FUZZ_MAX_DEPTH,
        .max_evals = 65536U,
        .max_text_calls = 4096U,
        .max_cache_entries = 64U,
    };
    void *fast_buf = NULL;
    void *ref_buf = NULL;
    gishur_ctx *fast_ctx = alloc_ctx(lim, &fast_buf);
    gishur_ctx *ref_ctx = alloc_ctx(lim, &ref_buf);

    uint64_t total_nodes = 0U;
    uint64_t total_repos = 0U;
    uint64_t repos_text_calls = 0U;
    float max_delta = 0.0f;

    for (uint32_t tree_idx = 0U; tree_idx < FUZZ_TREE_COUNT; tree_idx++) {
        fuzz_tree t;
        gen_random_tree(r, tree_idx + 1U, &t);
        total_nodes += (uint64_t)t.decl_count;

        gishur_reset(fast_ctx);
        gishur_reset(ref_ctx);
        fuzz_text_host fast_host = {0};
        fuzz_text_host ref_host = {0};
        uint32_t modes = GISHUR_MODE_CORE | GISHUR_MODE_TRACKS | GISHUR_MODE_SLIVER | GISHUR_MODE_POPOVER;
        gishur_solve_config fast_cfg = {
            .viewport_width = t.viewport_width,
            .viewport_height = t.viewport_height,
            .env_rev = gishur_rev_make(1U + (uint64_t)(tree_idx % 4U)),
            .mode_flags = modes,
            .text_host = {.measure = fuzz_measure_text, .user_data = &fast_host},
        };
        gishur_solve_config ref_cfg = fast_cfg;
        ref_cfg.text_host.user_data = &ref_host;

        gishur_frame fast_frame = {0};
        CHECK(gishur_solve_decls(fast_ctx, &fast_cfg, t.decls, t.decl_count, t.attachments, t.attach_count,
                                 &fast_frame) == GISHUR_OK);
        verify_structural_invariants(&t, &fast_frame);

        gishur_attach oracle_atts[FUZZ_MAX_ATTACH];
        if (t.attach_count > 0U) {
            memcpy(oracle_atts, t.attachments, (size_t)t.attach_count * sizeof *oracle_atts);
        }

        for (uint32_t round = 0U; round < FUZZ_REPOS_ROUNDS; round++) {
            gishur_scroll_update updates[FUZZ_MAX_NODES + 2U];
            uint32_t update_count = 0U;

            if (t.scroll_count > 0U) {
                if (round == 0U) {
                    for (uint32_t s = 0U; s < t.scroll_count; s++) {
                        uint32_t ni = t.scroll_nodes[s];
                        float ox = rng_float(r, -250.0f, 800.0f);
                        float oy = rng_float(r, -250.0f, 800.0f);
                        updates[update_count++] = (gishur_scroll_update){
                            .id = t.decls[ni].id,
                            .offset_x = ox,
                            .offset_y = oy,
                        };
                        uint32_t ai = t.decls[ni].attach.value;
                        oracle_atts[ai].data.scroll.scroll_x = ox;
                        oracle_atts[ai].data.scroll.scroll_y = oy;
                    }
                } else if (round == 1U) {
                    /* Partial subset plus duplicate target to verify last-write-wins and retention. */
                    uint32_t picks = 1U + rng_u32(r, t.scroll_count);
                    for (uint32_t k = 0U; k < picks; k++) {
                        uint32_t ni = t.scroll_nodes[rng_u32(r, t.scroll_count)];
                        float ox = rng_float(r, -400.0f, 1200.0f);
                        float oy = rng_float(r, -400.0f, 1200.0f);
                        updates[update_count++] = (gishur_scroll_update){
                            .id = t.decls[ni].id,
                            .offset_x = ox,
                            .offset_y = oy,
                        };
                        uint32_t ai = t.decls[ni].attach.value;
                        oracle_atts[ai].data.scroll.scroll_x = ox;
                        oracle_atts[ai].data.scroll.scroll_y = oy;
                    }
                } else if (rng_chance(r, 1U, 2U)) {
                    uint32_t ni = t.scroll_nodes[rng_u32(r, t.scroll_count)];
                    float ox = rng_float(r, -50.0f, 50.0f);
                    float oy = rng_float(r, -50.0f, 50.0f);
                    updates[update_count++] = (gishur_scroll_update){
                        .id = t.decls[ni].id,
                        .offset_x = ox,
                        .offset_y = oy,
                    };
                    uint32_t ai = t.decls[ni].attach.value;
                    oracle_atts[ai].data.scroll.scroll_x = ox;
                    oracle_atts[ai].data.scroll.scroll_y = oy;
                }
            }

            uint64_t calls_before = fast_host.call_count;
            const gishur_scroll_update *upd_ptr = (update_count > 0U) ? updates : NULL;
            CHECK(gishur_reposition_scrolls(fast_ctx, upd_ptr, update_count, &fast_frame) == GISHUR_OK);
            repos_text_calls += (fast_host.call_count - calls_before);
            CHECK(fast_host.call_count == calls_before);

            gishur_frame oracle_frame = {0};
            CHECK(gishur_solve_decls(ref_ctx, &ref_cfg, t.decls, t.decl_count, oracle_atts, t.attach_count,
                                     &oracle_frame) == GISHUR_OK);
            assert_frames_bit_exact(&fast_frame, &oracle_frame, false, &max_delta);
            total_repos++;
        }
    }

    CHECK(max_delta == 0.0f);
    CHECK(repos_text_calls == 0U);
    printf("  [fuzz-trees] trees=%u nodes=%llu repositions=%llu repos_text_calls=%llu max_delta=%.4fpx\n",
           (unsigned)FUZZ_TREE_COUNT, (unsigned long long)total_nodes, (unsigned long long)total_repos,
           (unsigned long long)repos_text_calls, (double)max_delta);

    free(ref_buf);
    free(fast_buf);
}

static void build_baseline_tree(gishur_decl *decls, gishur_attach *atts) {
    atts[0] = (gishur_attach){
        .kind = GISHUR_ATTACH_CLIP_SCROLL,
        .flags = GISHUR_SCROLL_CLIP_X | GISHUR_SCROLL_CLIP_Y,
        .topology = gishur_topology_empty(),
        .data.scroll = {.scroll_x = 14.0f, .scroll_y = 22.0f},
    };
    atts[1] = (gishur_attach){
        .kind = GISHUR_ATTACH_POPOVER,
        .topology = gishur_topology_empty(),
        .data.popover = {.offset_x = 8.0f, .offset_y = 6.0f, .expand_x = 4.0f, .expand_y = 2.0f},
    };
    atts[1].topology.anchor_target = gishur_node_idx_make(1U);
    atts[1].topology.collision_boundary = gishur_node_idx_make(0U);

    decls[0] = gishur_decl_default(gishur_id_make(10U), gishur_node_idx_invalid());
    decls[0].width = gishur_size_fixed(300.0f);
    decls[0].height = gishur_size_fixed(200.0f);
    decls[0].padding = gishur_edges_all(8.0f);
    decls[0].attach = gishur_attach_idx_make(0U);

    decls[1] = gishur_decl_default(gishur_id_make(11U), gishur_node_idx_make(0U));
    decls[1].width = gishur_size_fit(20.0f, 180.0f);
    decls[1].height = gishur_size_fit(0.0f, 0.0f);
    decls[1].flags = GISHUR_DECL_HAS_TEXT;
    decls[1].text.utf8 = "baseline text";
    decls[1].text.len = 13U;

    decls[2] = gishur_decl_default(gishur_id_make(12U), gishur_node_idx_make(0U));
    decls[2].width = gishur_size_fixed(60.0f);
    decls[2].height = gishur_size_fixed(30.0f);
    decls[2].attach = gishur_attach_idx_make(1U);
}

static void run_fuzz_hostile_floats(void) {
    gishur_limits lim = {
        .max_nodes = 16U,
        .max_attachments = 8U,
        .max_depth = 8U,
        .max_evals = 2048U,
        .max_text_calls = 64U,
        .max_cache_entries = 16U,
    };
    void *buf = NULL;
    gishur_ctx *ctx = alloc_ctx(lim, &buf);
    fuzz_text_host host = {0};

    gishur_decl base_decls[3];
    gishur_attach base_atts[2];
    build_baseline_tree(base_decls, base_atts);

    gishur_solve_config base_cfg = {
        .viewport_width = 400.0f,
        .viewport_height = 300.0f,
        .env_rev = gishur_rev_make(1U),
        .mode_flags = GISHUR_MODE_CORE | GISHUR_MODE_POPOVER,
        .text_host = {.measure = fuzz_measure_text, .user_data = &host},
    };
    gishur_frame baseline = {0};
    CHECK(gishur_solve_decls(ctx, &base_cfg, base_decls, 3U, base_atts, 2U, &baseline) == GISHUR_OK);
    frame_snapshot snap;
    snapshot_capture(&baseline, &snap);

    static const float bad_floats[] = {NAN, -NAN, INFINITY, -INFINITY, -0.001f, -1e6f};
    static const float nonfinite_floats[] = {NAN, -NAN, INFINITY, -INFINITY};
    uint32_t hostile_cases = 0U;

    for (size_t i = 0U; i < sizeof bad_floats / sizeof *bad_floats; i++) {
        float bf = bad_floats[i];
        gishur_frame out = baseline;

        gishur_solve_config cfg = base_cfg;
        cfg.viewport_width = bf;
        CHECK(gishur_solve_decls(ctx, &cfg, base_decls, 3U, base_atts, 2U, &out) == GISHUR_ERR_INVALID_ARG);
        assert_committed_intact(ctx, &snap);
        hostile_cases++;

        cfg = base_cfg;
        cfg.viewport_height = bf;
        CHECK(gishur_solve_decls(ctx, &cfg, base_decls, 3U, base_atts, 2U, &out) == GISHUR_ERR_INVALID_ARG);
        assert_committed_intact(ctx, &snap);
        hostile_cases++;

        /* Inject bad float into every sizing, padding, and gap field. */
        for (uint32_t field = 0U; field < 13U; field++) {
            gishur_decl decls[3];
            memcpy(decls, base_decls, sizeof decls);
            switch (field) {
            case 0U:
                decls[0].width.value = bf;
                break;
            case 1U:
                decls[1].width.min = bf;
                break;
            case 2U:
                decls[1].width.max = bf;
                break;
            case 3U:
                decls[1].width.weight = bf;
                break;
            case 4U:
                decls[0].height.value = bf;
                break;
            case 5U:
                decls[1].height.min = bf;
                break;
            case 6U:
                decls[1].height.max = bf;
                break;
            case 7U:
                decls[1].height.weight = bf;
                break;
            case 8U:
                decls[0].padding.left = bf;
                break;
            case 9U:
                decls[0].padding.right = bf;
                break;
            case 10U:
                decls[0].padding.top = bf;
                break;
            case 11U:
                decls[0].padding.bottom = bf;
                break;
            case 12U:
                decls[0].gap = bf;
                break;
            }
            CHECK(gishur_solve_decls(ctx, &base_cfg, decls, 3U, base_atts, 2U, &out) == GISHUR_ERR_INVALID_ARG);
            CHECK(out.sequence == baseline.sequence);
            assert_committed_intact(ctx, &snap);
            hostile_cases++;
        }

        /* PERCENT negative or non-finite ratio rejected. */
        gishur_decl pct_decls[3];
        memcpy(pct_decls, base_decls, sizeof pct_decls);
        pct_decls[1].width = gishur_size_percent(bf, 0.0f, 0.0f);
        CHECK(gishur_solve_decls(ctx, &base_cfg, pct_decls, 3U, base_atts, 2U, &out) == GISHUR_ERR_INVALID_ARG);
        assert_committed_intact(ctx, &snap);
        hostile_cases++;

        /* Stateless track & sliver APIs reject hostile floats without mutating out-params. */
        gishur_track_spec tr = {.kind = GISHUR_TRACK_GROW, .min_size = bf, .flags = GISHUR_TRACK_VISIBLE};
        float tr_out = 77.0f;
        CHECK(gishur_tracks_solve_weighted(&tr, 1U, 200.0f, 0.0f, &tr_out) == GISHUR_ERR_INVALID_ARG);
        CHECK(tr_out == 77.0f);
        CHECK(gishur_tracks_solve_weighted(&tr, 0U, bf, 0.0f, &tr_out) == GISHUR_ERR_INVALID_ARG);
        CHECK(gishur_tracks_solve_weighted(&tr, 0U, 100.0f, bf, &tr_out) == GISHUR_ERR_INVALID_ARG);
        int32_t rw = 123;
        bool shown = true;
        bool hscroll = true;
        CHECK(gishur_tracks_solve_responsive(&tr, 1U, 200, &rw, &shown, &hscroll) == GISHUR_ERR_INVALID_ARG);
        CHECK(rw == 123);

        gishur_sliver_spec sl = {.total_items = 100U, .item_extent = (double)bf, .viewport_extent = 100.0f};
        gishur_sliver_window sw = {.visible_count = 55U};
        CHECK(gishur_sliver_compute_window(&sl, &sw) == GISHUR_ERR_INVALID_ARG);
        CHECK(sw.visible_count == 55U);
        hostile_cases += 5U;
    }

    for (size_t i = 0U; i < sizeof nonfinite_floats / sizeof *nonfinite_floats; i++) {
        float nf = nonfinite_floats[i];
        gishur_frame out = baseline;

        for (uint32_t field = 0U; field < 6U; field++) {
            gishur_attach atts[2];
            memcpy(atts, base_atts, sizeof atts);
            switch (field) {
            case 0U:
                atts[0].data.scroll.scroll_x = nf;
                break;
            case 1U:
                atts[0].data.scroll.scroll_y = nf;
                break;
            case 2U:
                atts[1].data.popover.offset_x = nf;
                break;
            case 3U:
                atts[1].data.popover.offset_y = nf;
                break;
            case 4U:
                atts[1].data.popover.expand_x = nf;
                break;
            case 5U:
                atts[1].data.popover.expand_y = nf;
                break;
            }
            CHECK(gishur_solve_decls(ctx, &base_cfg, base_decls, 3U, atts, 2U, &out) == GISHUR_ERR_INVALID_ARG);
            assert_committed_intact(ctx, &snap);
            hostile_cases++;
        }

        gishur_scroll_update u_x = {.id = gishur_id_make(10U), .offset_x = nf, .offset_y = 0.0f};
        CHECK(gishur_reposition_scrolls(ctx, &u_x, 1U, &out) == GISHUR_ERR_INVALID_ARG);
        assert_committed_intact(ctx, &snap);
        gishur_scroll_update u_y = {.id = gishur_id_make(10U), .offset_x = 0.0f, .offset_y = nf};
        CHECK(gishur_reposition_scrolls(ctx, &u_y, 1U, &out) == GISHUR_ERR_INVALID_ARG);
        assert_committed_intact(ctx, &snap);

        gishur_decl fit_nf[3];
        memcpy(fit_nf, base_decls, sizeof fit_nf);
        fit_nf[1].width.value = nf;
        CHECK(gishur_solve_decls(ctx, &base_cfg, fit_nf, 3U, base_atts, 2U, &out) == GISHUR_ERR_INVALID_ARG);
        assert_committed_intact(ctx, &snap);
        hostile_cases += 3U;
    }

    /* Hostile metrics returned by text measurement callback. */
    static const text_fault_mode faults[] = {
        TEXT_FAULT_ERR, TEXT_FAULT_NAN_W, TEXT_FAULT_INF_H, TEXT_FAULT_NEG_W, TEXT_FAULT_NEG_H,
    };
    for (size_t i = 0U; i < sizeof faults / sizeof *faults; i++) {
        gishur_solve_config fcfg = base_cfg;
        fcfg.env_rev = gishur_rev_make(100U + (uint64_t)i);
        host.fault = faults[i];
        gishur_frame out = baseline;
        CHECK(gishur_solve_decls(ctx, &fcfg, base_decls, 3U, base_atts, 2U, &out) == GISHUR_ERR_TEXT_MEASURE);
        CHECK(out.sequence == baseline.sequence);
        assert_committed_intact(ctx, &snap);
        hostile_cases++;
    }
    host.fault = TEXT_FAULT_NONE;

    printf("  [hostile-floats] cases=%u all rejected cleanly with committed frame intact\n", (unsigned)hostile_cases);
    free(buf);
}

static void run_fuzz_tracks_and_grid_slivers(rng_state *r) {
    for (uint32_t c = 0U; c < FUZZ_TRACK_CASES; c++) {
        uint32_t tc = 1U + rng_u32(r, 12U);
        gishur_track_spec specs[12];
        float widths[12] = {0};
        int32_t rwidths[12] = {0};
        bool shown[12] = {false};

        for (uint32_t i = 0U; i < tc; i++) {
            float min_s = rng_float(r, 10.0f, 80.0f);
            float pref_s = min_s + rng_float(r, 0.0f, 120.0f);
            float max_s = rng_chance(r, 1U, 2U) ? (pref_s + rng_float(r, 0.0f, 200.0f)) : 0.0f;
            gishur_track_kind tk = rng_chance(r, 1U, 3U) ? GISHUR_TRACK_FIXED : GISHUR_TRACK_GROW;
            gishur_track_priority tp = (gishur_track_priority)rng_u32(r, 3U);
            uint32_t dr = rng_u32(r, 8U);
            float tw = rng_chance(r, 1U, 5U) ? 0.0f : rng_float(r, 0.5f, 5.0f);
            uint32_t tflags = rng_chance(r, 8U, 10U) ? GISHUR_TRACK_VISIBLE : 0U;
            if (rng_chance(r, 2U, 10U)) {
                tflags |= GISHUR_TRACK_ABSORBER;
            }
            specs[i] = (gishur_track_spec){
                .kind = tk,
                .priority = tp,
                .drop_rank = dr,
                .min_size = min_s,
                .preferred_size = pref_s,
                .max_size = max_s,
                .weight = tw,
                .flags = tflags,
            };
        }

        float avail = rng_float(r, 0.0f, 1600.0f);
        float gap = rng_float(r, 0.0f, 12.0f);
        CHECK(gishur_tracks_solve_weighted(specs, tc, avail, gap, widths) == GISHUR_OK);
        for (uint32_t i = 0U; i < tc; i++) {
            CHECK(isfinite(widths[i]) && widths[i] >= 0.0f);
            if ((specs[i].flags & GISHUR_TRACK_VISIBLE) == 0U) {
                CHECK(widths[i] == 0.0f);
            } else if (specs[i].kind == GISHUR_TRACK_FIXED) {
                CHECK(f32_bits(widths[i]) == f32_bits(specs[i].preferred_size));
            } else {
                CHECK(widths[i] + 1e-3f >= specs[i].min_size);
                if (specs[i].max_size > 0.0f && specs[i].max_size >= specs[i].min_size) {
                    CHECK(widths[i] <= specs[i].max_size + 1e-3f);
                }
            }
        }

        int32_t iavail = (int32_t)rng_u32(r, 1600U);
        bool needs_hscroll = false;
        CHECK(gishur_tracks_solve_responsive(specs, tc, iavail, rwidths, shown, &needs_hscroll) == GISHUR_OK);
        int64_t sum_w = 0;
        int64_t sum_min = 0;
        uint32_t vis_cnt = 0U;
        for (uint32_t i = 0U; i < tc; i++) {
            if (!shown[i]) {
                CHECK(rwidths[i] == 0);
            } else {
                vis_cnt++;
                CHECK(rwidths[i] >= (int32_t)specs[i].min_size);
                sum_w += (int64_t)rwidths[i];
                sum_min += (int64_t)(int32_t)specs[i].min_size;
            }
        }
        CHECK(needs_hscroll == (sum_min > (int64_t)iavail));
        if (vis_cnt > 0U) {
            int64_t expected_total = ((int64_t)iavail > sum_min) ? (int64_t)iavail : sum_min;
            CHECK(sum_w == expected_total);
        }

        /* Pair resize conservation invariant. */
        int32_t lw = (int32_t)(40U + rng_u32(r, 400U));
        int32_t rw = (int32_t)(40U + rng_u32(r, 400U));
        int32_t lmin = (int32_t)rng_u32(r, (uint32_t)lw + 1U);
        int32_t rmin = (int32_t)rng_u32(r, (uint32_t)rw + 1U);
        int32_t req_l = (int32_t)rng_u32(r, (uint32_t)(lw + rw + 200)) - 100;
        int32_t out_l = 0;
        int32_t out_r = 0;
        CHECK(gishur_tracks_resize_pair(lw, lmin, rw, rmin, req_l, &out_l, &out_r) == GISHUR_OK);
        CHECK(out_l + out_r == lw + rw);
        CHECK(out_l >= lmin);
        CHECK(out_r >= rmin || out_l == lmin);

        /* Grid sliver virtualization past 2^24 px. */
        uint64_t total_rows = rng_chance(r, 1U, 2U) ? 1000000ULL : (uint64_t)(50U + rng_u32(r, 5000U));
        double row_h = 18.0 + (double)rng_u32(r, 24U);
        double max_origin = (double)total_rows * row_h;
        double origin = rng_chance(r, 1U, 2U) ? (max_origin - 1400.25) : ((double)rng_u32(r, 20000U) + 0.375);
        float vp_ext = 320.0f + rng_float(r, 0.0f, 600.0f);
        uint32_t os = rng_u32(r, 5U);
        gishur_sliver_spec sl = {
            .total_items = total_rows,
            .item_extent = row_h,
            .viewport_origin = origin,
            .viewport_extent = vp_ext,
            .overscan = os,
        };
        gishur_sliver_cell cells[1024];
        gishur_sliver_window win = {0};
        uint32_t cell_count = 0U;
        uint64_t work_units = 0U;
        CHECK(gishur_sliver_emit_grid(&sl, widths, tc, gap, cells, 1024U, &win, &cell_count, &work_units) == GISHUR_OK);
        CHECK(win.last_item >= win.first_item);
        CHECK(win.visible_count == (uint32_t)(win.last_item - win.first_item));
        for (uint32_t ci = 0U; ci < cell_count; ci++) {
            float exact_y = (float)((double)cells[ci].item_index * row_h - win.clamped_origin);
            CHECK(f32_bits(cells[ci].y) == f32_bits(exact_y));
            CHECK(isfinite(cells[ci].x) && cells[ci].width > 0.0f && cells[ci].height > 0.0f);
        }
        if (cell_count > 0U) {
            gishur_sliver_window saved_win = win;
            uint32_t saved_cnt = cell_count;
            CHECK(gishur_sliver_emit_grid(&sl, widths, tc, gap, cells, cell_count - 1U, &saved_win, &saved_cnt,
                                          &work_units) == GISHUR_ERR_NO_CAPACITY);
            CHECK(saved_cnt == cell_count);
        }
    }
    printf("  [tracks-grid-sliver] cases=%u all properties verified\n", (unsigned)FUZZ_TRACK_CASES);
}

static void run_atomic_failure_suite(void) {
    gishur_limits lim = {
        .max_nodes = 6U,
        .max_attachments = 4U,
        .max_depth = 3U,
        .max_evals = 256U,
        .max_text_calls = 2U,
        .max_cache_entries = 8U,
    };
    void *buf = NULL;
    gishur_ctx *ctx = alloc_ctx(lim, &buf);
    fuzz_text_host host = {0};

    /* Reposition before any committed frame must fail with GISHUR_ERR_STATE. */
    gishur_frame dummy = {.sequence = 42U};
    CHECK(gishur_reposition_scrolls(ctx, NULL, 0U, &dummy) == GISHUR_ERR_STATE);
    CHECK(dummy.sequence == 42U);

    gishur_decl base_decls[3];
    gishur_attach base_atts[2];
    build_baseline_tree(base_decls, base_atts);
    gishur_solve_config cfg = {
        .viewport_width = 400.0f,
        .viewport_height = 300.0f,
        .env_rev = gishur_rev_make(1U),
        .mode_flags = GISHUR_MODE_CORE | GISHUR_MODE_POPOVER,
        .text_host = {.measure = fuzz_measure_text, .user_data = &host},
    };
    gishur_frame baseline = {0};
    CHECK(gishur_solve_decls(ctx, &cfg, base_decls, 3U, base_atts, 2U, &baseline) == GISHUR_OK);
    frame_snapshot snap;
    snapshot_capture(&baseline, &snap);

    /* 1. NO_CAPACITY: direct nodes, direct attachments, and staged pushes. */
    gishur_decl too_many[7];
    for (uint32_t i = 0U; i < 7U; i++) {
        too_many[i] = gishur_decl_default(gishur_id_make(100U + i), gishur_node_idx_invalid());
    }
    gishur_frame out = baseline;
    CHECK(gishur_solve_decls(ctx, &cfg, too_many, 7U, NULL, 0U, &out) == GISHUR_ERR_NO_CAPACITY);
    assert_committed_intact(ctx, &snap);

    gishur_attach too_many_atts[5];
    memset(too_many_atts, 0, sizeof too_many_atts);
    for (uint32_t i = 0U; i < 5U; i++) {
        too_many_atts[i].topology = gishur_topology_empty();
    }
    CHECK(gishur_solve_decls(ctx, &cfg, base_decls, 1U, too_many_atts, 5U, &out) == GISHUR_ERR_NO_CAPACITY);
    assert_committed_intact(ctx, &snap);

    CHECK(gishur_frame_begin(ctx, &cfg) == GISHUR_OK);
    for (uint32_t i = 0U; i < lim.max_nodes; i++) {
        gishur_node_idx idx = gishur_node_idx_invalid();
        CHECK(gishur_node_push(ctx, &too_many[i], &idx) == GISHUR_OK);
    }
    gishur_node_idx sentinel_node = gishur_node_idx_make(88U);
    CHECK(gishur_node_push(ctx, &too_many[0], &sentinel_node) == GISHUR_ERR_NO_CAPACITY);
    CHECK(sentinel_node.value == 88U);
    for (uint32_t i = 0U; i < lim.max_attachments; i++) {
        gishur_attach_idx aidx = gishur_attach_idx_invalid();
        CHECK(gishur_attach_push(ctx, &too_many_atts[i], &aidx) == GISHUR_OK);
    }
    gishur_attach_idx sentinel_att = gishur_attach_idx_make(99U);
    CHECK(gishur_attach_push(ctx, &too_many_atts[0], &sentinel_att) == GISHUR_ERR_NO_CAPACITY);
    CHECK(sentinel_att.value == 99U);
    gishur_frame_abort(ctx);
    assert_committed_intact(ctx, &snap);

    /* 2. DEPTH_LIMIT (depth 4 > max_depth 3). */
    gishur_decl deep[4];
    for (uint32_t i = 0U; i < 4U; i++) {
        deep[i] = gishur_decl_default(gishur_id_make(200U + i),
                                      (i == 0U) ? gishur_node_idx_invalid() : gishur_node_idx_make(i - 1U));
    }
    CHECK(gishur_solve_decls(ctx, &cfg, deep, 4U, NULL, 0U, &out) == GISHUR_ERR_DEPTH_LIMIT);
    assert_committed_intact(ctx, &snap);

    /* 3. BUDGET_EXCEEDED: text call budget (max_text_calls = 2). */
    gishur_decl text_heavy[4];
    text_heavy[0] = gishur_decl_default(gishur_id_make(300U), gishur_node_idx_invalid());
    text_heavy[0].width = gishur_size_fixed(300.0f);
    text_heavy[0].height = gishur_size_fixed(100.0f);
    for (uint32_t i = 1U; i < 4U; i++) {
        text_heavy[i] = gishur_decl_default(gishur_id_make(300U + i), gishur_node_idx_make(0U));
        text_heavy[i].flags = GISHUR_DECL_HAS_TEXT;
        text_heavy[i].text.utf8 = "budget";
        text_heavy[i].text.len = 6U;
    }
    CHECK(gishur_solve_decls(ctx, &cfg, text_heavy, 4U, NULL, 0U, &out) == GISHUR_ERR_BUDGET_EXCEEDED);
    assert_committed_intact(ctx, &snap);

    /* 4. BUDGET_EXCEEDED: eval budget on a separate tight-eval context with a committed frame. */
    gishur_limits tight_eval = lim;
    tight_eval.max_evals = 8U;
    void *ebuf = NULL;
    gishur_ctx *ectx = alloc_ctx(tight_eval, &ebuf);
    gishur_decl single = gishur_decl_default(gishur_id_make(400U), gishur_node_idx_invalid());
    single.width = gishur_size_fixed(50.0f);
    single.height = gishur_size_fixed(50.0f);
    gishur_frame ebase = {0};
    CHECK(gishur_solve_decls(ectx, &cfg, &single, 1U, NULL, 0U, &ebase) == GISHUR_OK);
    frame_snapshot esnap;
    snapshot_capture(&ebase, &esnap);
    CHECK(gishur_solve_decls(ectx, &cfg, base_decls, 3U, base_atts, 2U, &out) == GISHUR_ERR_BUDGET_EXCEEDED);
    assert_committed_intact(ectx, &esnap);
    free(ebuf);

    /* 5. CYCLE: self-parent, 2-node parent cycle, anchor cycle, and popover anchored to own child. */
    gishur_decl self_cyc = gishur_decl_default(gishur_id_make(500U), gishur_node_idx_make(0U));
    CHECK(gishur_solve_decls(ctx, &cfg, &self_cyc, 1U, NULL, 0U, &out) == GISHUR_ERR_CYCLE);
    assert_committed_intact(ctx, &snap);

    gishur_decl pcyc[2];
    pcyc[0] = gishur_decl_default(gishur_id_make(501U), gishur_node_idx_make(1U));
    pcyc[1] = gishur_decl_default(gishur_id_make(502U), gishur_node_idx_make(0U));
    CHECK(gishur_solve_decls(ctx, &cfg, pcyc, 2U, NULL, 0U, &out) == GISHUR_ERR_CYCLE);
    assert_committed_intact(ctx, &snap);

    gishur_decl acyc[2];
    acyc[0] = gishur_decl_default(gishur_id_make(510U), gishur_node_idx_invalid());
    acyc[0].attach = gishur_attach_idx_make(0U);
    acyc[1] = gishur_decl_default(gishur_id_make(511U), gishur_node_idx_make(0U));
    acyc[1].attach = gishur_attach_idx_make(1U);
    gishur_attach acyc_atts[2] = {
        {.kind = GISHUR_ATTACH_POPOVER, .topology = gishur_topology_empty()},
        {.kind = GISHUR_ATTACH_POPOVER, .topology = gishur_topology_empty()},
    };
    acyc_atts[0].topology.anchor_target = gishur_node_idx_make(1U);
    acyc_atts[1].topology.anchor_target = gishur_node_idx_make(0U);
    CHECK(gishur_solve_decls(ctx, &cfg, acyc, 2U, acyc_atts, 2U, &out) == GISHUR_ERR_CYCLE);
    assert_committed_intact(ctx, &snap);

    /* Popover anchored to its own descendant creates an unresolvable dependency cycle. */
    gishur_decl desc_cyc[3];
    desc_cyc[0] = gishur_decl_default(gishur_id_make(520U), gishur_node_idx_invalid());
    desc_cyc[1] = gishur_decl_default(gishur_id_make(521U), gishur_node_idx_make(0U));
    desc_cyc[1].attach = gishur_attach_idx_make(0U);
    desc_cyc[2] = gishur_decl_default(gishur_id_make(522U), gishur_node_idx_make(1U));
    gishur_attach desc_att = {.kind = GISHUR_ATTACH_POPOVER, .topology = gishur_topology_empty()};
    desc_att.topology.anchor_target = gishur_node_idx_make(2U);
    CHECK(gishur_solve_decls(ctx, &cfg, desc_cyc, 3U, &desc_att, 1U, &out) == GISHUR_ERR_CYCLE);
    assert_committed_intact(ctx, &snap);

    /* 6. TEXT_MEASURE: NULL callback and callback error. */
    gishur_solve_config no_host_cfg = cfg;
    no_host_cfg.env_rev = gishur_rev_make(99U);
    no_host_cfg.text_host.measure = NULL;
    CHECK(gishur_solve_decls(ctx, &no_host_cfg, base_decls, 3U, base_atts, 2U, &out) == GISHUR_ERR_TEXT_MEASURE);
    assert_committed_intact(ctx, &snap);

    /* 7. Unsupported algo (GRID/CUSTOM) and invalid reposition batches preserve baseline. */
    gishur_decl grid_decl = gishur_decl_default(gishur_id_make(600U), gishur_node_idx_invalid());
    grid_decl.algo = GISHUR_ALGO_GRID;
    gishur_solve_config gcfg = cfg;
    gcfg.mode_flags |= GISHUR_MODE_GRID;
    CHECK(gishur_solve_decls(ctx, &gcfg, &grid_decl, 1U, NULL, 0U, &out) == GISHUR_ERR_INVALID_ARG);
    assert_committed_intact(ctx, &snap);

    gishur_scroll_update partial_bad[2] = {
        {.id = gishur_id_make(10U), .offset_x = 99.0f, .offset_y = 99.0f},
        {.id = gishur_id_make(12U), .offset_x = 1.0f, .offset_y = 1.0f},
    };
    CHECK(gishur_reposition_scrolls(ctx, partial_bad, 2U, &out) == GISHUR_ERR_INVALID_ARG);
    assert_committed_intact(ctx, &snap);

    CHECK(gishur_frame_begin(ctx, &cfg) == GISHUR_OK);
    gishur_scroll_update valid_upd = {.id = gishur_id_make(10U), .offset_x = 5.0f, .offset_y = 5.0f};
    CHECK(gishur_reposition_scrolls(ctx, &valid_upd, 1U, &out) == GISHUR_ERR_STATE);
    gishur_frame_abort(ctx);
    assert_committed_intact(ctx, &snap);

    gishur_reset(ctx);
    CHECK(gishur_reposition_scrolls(ctx, NULL, 0U, &out) == GISHUR_ERR_STATE);

    printf("  [atomic-failures] NO_CAPACITY/DEPTH_LIMIT/BUDGET_EXCEEDED/CYCLE/TEXT_MEASURE/STATE verified intact\n");
    free(buf);
}

static void run_retained_cache_coherence_suite(rng_state *r) {
    static const uint32_t capacities[] = {0U, 1U, 2U, 4U, 8U, 32U};
    uint64_t total_evictions = 0U;
    uint64_t total_hits = 0U;
    float max_delta = 0.0f;

    for (size_t ci = 0U; ci < sizeof capacities / sizeof *capacities; ci++) {
        gishur_limits ret_lim = {
            .max_nodes = FUZZ_MAX_NODES,
            .max_attachments = FUZZ_MAX_ATTACH,
            .max_depth = FUZZ_MAX_DEPTH,
            .max_evals = 65536U,
            .max_text_calls = 4096U,
            .max_cache_entries = capacities[ci],
        };
        gishur_limits imm_lim = ret_lim;
        imm_lim.max_cache_entries = 0U;

        void *rbuf = NULL;
        void *ibuf = NULL;
        gishur_ctx *rctx = alloc_ctx(ret_lim, &rbuf);
        gishur_ctx *ictx = alloc_ctx(imm_lim, &ibuf);

        uint32_t trees_per_cap = (FUZZ_COHERENCE_TREES / (uint32_t)(sizeof capacities / sizeof *capacities)) + 1U;
        for (uint32_t ti = 0U; ti < trees_per_cap; ti++) {
            fuzz_tree main_tree;
            fuzz_tree noise_tree;
            gen_random_tree(r, 10000U + (uint32_t)ci * 1000U + ti, &main_tree);
            gen_random_tree(r, 20000U + (uint32_t)ci * 1000U + ti, &noise_tree);

            fuzz_text_host rhost = {0};
            fuzz_text_host ihost = {0};
            uint32_t modes = GISHUR_MODE_CORE | GISHUR_MODE_TRACKS | GISHUR_MODE_SLIVER | GISHUR_MODE_POPOVER;
            gishur_solve_config rcfg = {
                .viewport_width = main_tree.viewport_width,
                .viewport_height = main_tree.viewport_height,
                .env_rev = gishur_rev_make(1U),
                .mode_flags = modes,
                .text_host = {.measure = fuzz_measure_text, .user_data = &rhost},
            };
            gishur_solve_config icfg = rcfg;
            icfg.text_host.user_data = &ihost;

            CHECK(gishur_retain_decls(rctx, main_tree.decls, main_tree.decl_count, main_tree.attachments,
                                      main_tree.attach_count) == GISHUR_OK);
            CHECK(gishur_retained_count(rctx) == main_tree.decl_count);

            gishur_frame rf1 = {0};
            gishur_frame if1 = {0};
            CHECK(gishur_solve_retained(rctx, &rcfg, &rf1) == GISHUR_OK);
            CHECK(gishur_solve_decls(ictx, &icfg, main_tree.decls, main_tree.decl_count, main_tree.attachments,
                                     main_tree.attach_count, &if1) == GISHUR_OK);
            assert_frames_bit_exact(&rf1, &if1, false, &max_delta);

            /* Repeated solve hits cache when capacity > 0 and still matches immediate solve bit-for-bit. */
            gishur_frame rf2 = {0};
            CHECK(gishur_solve_retained(rctx, &rcfg, &rf2) == GISHUR_OK);
            assert_frames_bit_exact(&rf2, &if1, false, &max_delta);

            /* Eviction pressure via an unrelated immediate solve, then re-solve retained declarations. */
            gishur_solve_config ncfg = rcfg;
            ncfg.viewport_width = noise_tree.viewport_width;
            ncfg.viewport_height = noise_tree.viewport_height;
            gishur_frame nf = {0};
            CHECK(gishur_solve_decls(rctx, &ncfg, noise_tree.decls, noise_tree.decl_count, noise_tree.attachments,
                                     noise_tree.attach_count, &nf) == GISHUR_OK);

            gishur_frame rf3 = {0};
            CHECK(gishur_solve_retained(rctx, &rcfg, &rf3) == GISHUR_OK);
            assert_frames_bit_exact(&rf3, &if1, false, &max_delta);

            /* Reposition committed retained frame (0 text calls), then re-solve retained restores original scroll. */
            if (main_tree.scroll_count > 0U) {
                uint32_t sni = main_tree.scroll_nodes[0];
                gishur_scroll_update upd = {
                    .id = main_tree.decls[sni].id,
                    .offset_x = 123.5f,
                    .offset_y = -45.25f,
                };
                uint64_t calls_before = rhost.call_count;
                gishur_frame rf_scroll = {0};
                CHECK(gishur_reposition_scrolls(rctx, &upd, 1U, &rf_scroll) == GISHUR_OK);
                CHECK(rhost.call_count == calls_before);

                gishur_attach mod_atts[FUZZ_MAX_ATTACH];
                memcpy(mod_atts, main_tree.attachments, (size_t)main_tree.attach_count * sizeof *mod_atts);
                uint32_t ai = main_tree.decls[sni].attach.value;
                mod_atts[ai].data.scroll.scroll_x = 123.5f;
                mod_atts[ai].data.scroll.scroll_y = -45.25f;
                gishur_frame if_scroll = {0};
                CHECK(gishur_solve_decls(ictx, &icfg, main_tree.decls, main_tree.decl_count, mod_atts,
                                         main_tree.attach_count, &if_scroll) == GISHUR_OK);
                assert_frames_bit_exact(&rf_scroll, &if_scroll, false, &max_delta);

                gishur_frame rf_restored = {0};
                CHECK(gishur_solve_retained(rctx, &rcfg, &rf_restored) == GISHUR_OK);
                assert_frames_bit_exact(&rf_restored, &if1, false, &max_delta);
            }

            /* Clear cache and bump env_rev: retained declarations remain recomputable identically. */
            gishur_cache_clear(rctx);
            rcfg.env_rev = gishur_rev_make(2U);
            icfg.env_rev = gishur_rev_make(2U);
            gishur_frame rf4 = {0};
            gishur_frame if4 = {0};
            CHECK(gishur_solve_retained(rctx, &rcfg, &rf4) == GISHUR_OK);
            CHECK(gishur_solve_decls(ictx, &icfg, main_tree.decls, main_tree.decl_count, main_tree.attachments,
                                     main_tree.attach_count, &if4) == GISHUR_OK);
            assert_frames_bit_exact(&rf4, &if4, false, &max_delta);
        }

        gishur_cache_stats st = gishur_cache_stats_of(gishur_ctx_cache(rctx));
        total_evictions += st.evictions;
        total_hits += st.hits;
        if (capacities[ci] == 1U || capacities[ci] == 2U) {
            CHECK(st.evictions > 0U);
        }
        if (capacities[ci] >= 8U) {
            CHECK(st.hits > 0U);
        }

        free(ibuf);
        free(rbuf);
    }

    CHECK(max_delta == 0.0f);
    printf("  [cache-coherence] hits=%llu evictions=%llu max_delta=%.4fpx\n", (unsigned long long)total_hits,
           (unsigned long long)total_evictions, (double)max_delta);
}

static double now_ns(void) {
    struct timespec ts;
    CHECK(timespec_get(&ts, TIME_UTC) == TIME_UTC);
    return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    return (da < db) ? -1 : (da > db);
}

static void run_reposition_benchmark(void) {
    gishur_limits lim = {
        .max_nodes = BENCH_NODES,
        .max_attachments = 32U,
        .max_depth = 16U,
        .max_evals = 65536U,
        .max_text_calls = 4096U,
        .max_cache_entries = 256U,
    };
    void *fast_buf = NULL;
    void *ref_buf = NULL;
    gishur_ctx *fast_ctx = alloc_ctx(lim, &fast_buf);
    gishur_ctx *ref_ctx = alloc_ctx(lim, &ref_buf);

    gishur_decl decls[BENCH_NODES];
    gishur_attach atts[32];
    uint32_t decl_count = 0U;
    uint32_t attach_count = 0U;

    /* Root viewport -> 4 nested scroll panes -> rows with text + tracks + 4 anchored popovers. */
    uint32_t root_att = attach_count++;
    atts[root_att] = (gishur_attach){
        .kind = GISHUR_ATTACH_CLIP_SCROLL,
        .flags = GISHUR_SCROLL_CLIP_X | GISHUR_SCROLL_CLIP_Y,
        .topology = gishur_topology_empty(),
    };
    decls[decl_count] = gishur_decl_default(gishur_id_make(1U), gishur_node_idx_invalid());
    decls[decl_count].axis = GISHUR_AXIS_HORIZONTAL;
    decls[decl_count].width = gishur_size_fixed(1280.0f);
    decls[decl_count].height = gishur_size_fixed(800.0f);
    decls[decl_count].padding = gishur_edges_all(8.0f);
    decls[decl_count].gap = 8.0f;
    decls[decl_count].attach = gishur_attach_idx_make(root_att);
    uint32_t root_idx = decl_count++;

    uint32_t scroll_ids[4] = {0};
    uint32_t scroll_atts[4] = {0};
    uint32_t anchor_nodes[4] = {0};

    for (uint32_t p = 0U; p < 4U; p++) {
        uint32_t ai = attach_count++;
        atts[ai] = (gishur_attach){
            .kind = GISHUR_ATTACH_CLIP_SCROLL,
            .flags = GISHUR_SCROLL_CLIP_X | GISHUR_SCROLL_CLIP_Y,
            .topology = gishur_topology_empty(),
        };
        uint32_t pi = decl_count++;
        decls[pi] = gishur_decl_default(gishur_id_make(10U + p), gishur_node_idx_make(root_idx));
        decls[pi].axis = GISHUR_AXIS_VERTICAL;
        decls[pi].width = gishur_size_grow(180.0f, 0.0f);
        decls[pi].height = gishur_size_grow(200.0f, 0.0f);
        decls[pi].padding = gishur_edges_all(6.0f);
        decls[pi].gap = 4.0f;
        decls[pi].attach = gishur_attach_idx_make(ai);
        scroll_ids[p] = 10U + p;
        scroll_atts[p] = ai;

        for (uint32_t r = 0U; r < 14U; r++) {
            uint32_t ri = decl_count++;
            decls[ri] = gishur_decl_default(gishur_id_make(100U + p * 100U + r), gishur_node_idx_make(pi));
            decls[ri].algo = GISHUR_ALGO_TRACKS;
            decls[ri].axis = GISHUR_AXIS_HORIZONTAL;
            decls[ri].width = gishur_size_grow(0.0f, 0.0f);
            decls[ri].height = gishur_size_fit(24.0f, 0.0f);
            decls[ri].gap = 6.0f;
            if (r == 5U) {
                anchor_nodes[p] = ri;
            }
            for (uint32_t col = 0U; col < 3U; col++) {
                uint32_t ci = decl_count++;
                decls[ci] =
                    gishur_decl_default(gishur_id_make(1000U + p * 100U + r * 4U + col), gishur_node_idx_make(ri));
                decls[ci].width = (col == 0U) ? gishur_size_fixed(64.0f) : gishur_size_grow_weighted(40.0f, 0.0f, 1.0f);
                decls[ci].height = gishur_size_fit(20.0f, 0.0f);
                if (col == 1U) {
                    decls[ci].flags = GISHUR_DECL_HAS_TEXT;
                    decls[ci].text.utf8 = "scrollable row label";
                    decls[ci].text.len = 20U;
                    decls[ci].text.style_id = r % 4U;
                }
            }
        }
    }

    for (uint32_t p = 0U; p < 4U; p++) {
        uint32_t ai = attach_count++;
        atts[ai] = (gishur_attach){
            .kind = GISHUR_ATTACH_POPOVER,
            .topology = gishur_topology_empty(),
            .data.popover =
                {
                    .offset_x = 6.0f,
                    .offset_y = 4.0f,
                    .expand_x = 4.0f,
                    .expand_y = 2.0f,
                    .element_point = GISHUR_ANCHOR_LEFT_TOP,
                    .target_point = GISHUR_ANCHOR_RIGHT_CENTER,
                },
        };
        atts[ai].topology.anchor_target = gishur_node_idx_make(anchor_nodes[p]);
        atts[ai].topology.collision_boundary = gishur_node_idx_make(root_idx);
        uint32_t pop_i = decl_count++;
        decls[pop_i] = gishur_decl_default(gishur_id_make(9000U + p), gishur_node_idx_make(root_idx));
        decls[pop_i].algo = GISHUR_ALGO_POPOVER;
        decls[pop_i].width = gishur_size_fixed(140.0f);
        decls[pop_i].height = gishur_size_fixed(36.0f);
        decls[pop_i].attach = gishur_attach_idx_make(ai);
    }

    fuzz_text_host fast_host = {0};
    fuzz_text_host ref_host = {0};
    gishur_solve_config fast_cfg = {
        .viewport_width = 1280.0f,
        .viewport_height = 800.0f,
        .env_rev = gishur_rev_make(1U),
        .mode_flags = GISHUR_MODE_CORE | GISHUR_MODE_TRACKS | GISHUR_MODE_POPOVER,
        .text_host = {.measure = fuzz_measure_text, .user_data = &fast_host},
    };
    gishur_solve_config ref_cfg = fast_cfg;
    ref_cfg.text_host.user_data = &ref_host;

    gishur_frame fast_f = {0};
    gishur_frame ref_f = {0};
    CHECK(gishur_solve_decls(fast_ctx, &fast_cfg, decls, decl_count, atts, attach_count, &fast_f) == GISHUR_OK);
    CHECK(gishur_solve_decls(ref_ctx, &ref_cfg, decls, decl_count, atts, attach_count, &ref_f) == GISHUR_OK);

    double t_repos[BENCH_ITERS];
    double t_warm[BENCH_ITERS];
    double t_cold[BENCH_ITERS];
    uint64_t calls_before = fast_host.call_count;
    float max_delta = 0.0f;

    for (uint32_t it = 0U; it < BENCH_ITERS; it++) {
        float off = (float)(it % 400U) * 1.25f;
        gishur_scroll_update updates[4];
        for (uint32_t p = 0U; p < 4U; p++) {
            updates[p] = (gishur_scroll_update){
                .id = gishur_id_make(scroll_ids[p]),
                .offset_x = off * 0.25f,
                .offset_y = off + (float)p * 12.0f,
            };
            atts[scroll_atts[p]].data.scroll.scroll_x = updates[p].offset_x;
            atts[scroll_atts[p]].data.scroll.scroll_y = updates[p].offset_y;
        }

        double s0 = now_ns();
        CHECK(gishur_reposition_scrolls(fast_ctx, updates, 4U, &fast_f) == GISHUR_OK);
        t_repos[it] = (now_ns() - s0) * 1e-3;

        double s1 = now_ns();
        CHECK(gishur_solve_decls(ref_ctx, &ref_cfg, decls, decl_count, atts, attach_count, &ref_f) == GISHUR_OK);
        t_warm[it] = (now_ns() - s1) * 1e-3;

        if (it % 100U == 0U) {
            assert_frames_bit_exact(&fast_f, &ref_f, false, &max_delta);
        }

        gishur_cache_clear(ref_ctx);
        double s2 = now_ns();
        CHECK(gishur_solve_decls(ref_ctx, &ref_cfg, decls, decl_count, atts, attach_count, &ref_f) == GISHUR_OK);
        t_cold[it] = (now_ns() - s2) * 1e-3;
    }
    CHECK(fast_host.call_count == calls_before);
    CHECK(max_delta == 0.0f);

    qsort(t_repos, BENCH_ITERS, sizeof *t_repos, cmp_double);
    qsort(t_warm, BENCH_ITERS, sizeof *t_warm, cmp_double);
    qsort(t_cold, BENCH_ITERS, sizeof *t_cold, cmp_double);

    size_t mid = BENCH_ITERS / 2U;
    size_t p99 = (BENCH_ITERS * 99U) / 100U;
    printf("  [bench] nodes=%u iters=%u max_delta=%.4fpx repos_text_calls=0\n", (unsigned)decl_count,
           (unsigned)BENCH_ITERS, (double)max_delta);
    printf("    reposition_scrolls: med=%.3fus p99=%.3fus\n", t_repos[mid], t_repos[p99]);
    printf("    full_solve (warm):  med=%.3fus p99=%.3fus (%.2fx faster)\n", t_warm[mid], t_warm[p99],
           t_warm[mid] / t_repos[mid]);
    printf("    full_solve (cold):  med=%.3fus p99=%.3fus (%.2fx faster)\n", t_cold[mid], t_cold[p99],
           t_cold[mid] / t_repos[mid]);

    free(ref_buf);
    free(fast_buf);
}

int main(int argc, char **argv) {
    bool do_bench = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--bench") == 0) {
            do_bench = true;
        }
    }

    rng_state rng = {.s = UINT64_C(0x6769736875725f66)};
    run_fuzz_random_trees(&rng);
    run_fuzz_hostile_floats();
    run_fuzz_tracks_and_grid_slivers(&rng);
    run_atomic_failure_suite();
    run_retained_cache_coherence_suite(&rng);
    if (do_bench) {
        run_reposition_benchmark();
    }
    printf("test_fuzz_invariants: all checks passed\n");
    return 0;
}
