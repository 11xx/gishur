#ifdef __clang__
#pragma STDC FP_CONTRACT OFF
#endif

#ifdef __FAST_MATH__
#error "layout0 requires IEEE-754 floating-point arithmetic; disable -ffast-math"
#endif

#include "src/layout0_private.h"

#include <stdalign.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

static const char *const status_names[] = {
    [LYT0_OK] = "ok",
    [LYT0_ERR_INVALID_ARG] = "invalid_arg",
    [LYT0_ERR_NO_CAPACITY] = "no_capacity",
    [LYT0_ERR_OVERFLOW] = "overflow",
    [LYT0_ERR_DEPTH_LIMIT] = "depth_limit",
    [LYT0_ERR_BUDGET_EXCEEDED] = "budget_exceeded",
    [LYT0_ERR_CYCLE] = "cycle",
    [LYT0_ERR_INVALID_TREE] = "invalid_tree",
    [LYT0_ERR_TEXT_MEASURE] = "text_measure",
    [LYT0_ERR_STATE] = "state",
};
LYT0_STATIC_ASSERT(sizeof status_names / sizeof *status_names == LYT0_STATUS_COUNT, "status_names length");

static const char *const reason_names[] = {
    [LYT0_REASON_NONE] = "none",
    [LYT0_REASON_FIXED] = "fixed",
    [LYT0_REASON_FIT_CONTENT] = "fit_content",
    [LYT0_REASON_FIT_TEXT] = "fit_text",
    [LYT0_REASON_PERCENT] = "percent",
    [LYT0_REASON_GROW_WATERFILL] = "grow_waterfill",
    [LYT0_REASON_GROW_PROPORTIONAL] = "grow_proportional",
    [LYT0_REASON_SHRINK_WATERFILL] = "shrink_waterfill",
    [LYT0_REASON_SHRINK_PROPORTIONAL] = "shrink_proportional",
    [LYT0_REASON_STRETCH] = "stretch",
    [LYT0_REASON_CLAMP_MIN] = "clamp_min",
    [LYT0_REASON_CLAMP_MAX] = "clamp_max",
    [LYT0_REASON_CACHED] = "cached",
};
LYT0_STATIC_ASSERT(sizeof reason_names / sizeof *reason_names == LYT0_REASON_COUNT, "reason_names length");

LYT0_STATIC_ASSERT(alignof(lyt0_box) <= alignof(lyt0_ctx), "box align");
LYT0_STATIC_ASSERT(alignof(lyt0_reasons) <= alignof(lyt0_ctx), "reasons align");
LYT0_STATIC_ASSERT(alignof(lyt0_id) <= alignof(lyt0_ctx), "id align");
LYT0_STATIC_ASSERT(alignof(lyt0_attach) <= alignof(lyt0_ctx), "attach align");
LYT0_STATIC_ASSERT(alignof(lyt0_paragraph_entry) <= alignof(lyt0_ctx), "paragraph align");
LYT0_STATIC_ASSERT(alignof(lyt0_decl) <= alignof(lyt0_ctx), "decl align");
LYT0_STATIC_ASSERT(alignof(lyt0_cache_entry) <= alignof(lyt0_ctx), "cache entry align");

static bool limits_valid(const lyt0_limits *lim) {
    return lim != NULL && lim->max_nodes > 0U && lim->max_depth > 0U && lim->max_evals > 0U;
}

static CBASE0_SYM(storage_kind) storage_kind_to_base(lyt0_storage_kind kind) {
    switch (kind) {
    case LYT0_STORAGE_RAW_BYTES:
        return CBASE0_STORAGE_RAW_BYTES;
    case LYT0_STORAGE_ALLOCATED:
        return CBASE0_STORAGE_ALLOCATED;
    case LYT0_STORAGE_TYPED_POOL:
        return CBASE0_STORAGE_TYPED_POOL;
    }
    return CBASE0_STORAGE_RAW_BYTES;
}

static bool plan_reserve(size_t *offset, size_t count, size_t elem_size, size_t elem_align) {
    if (count == 0U) {
        return true;
    }
    size_t aligned = 0U;
    size_t bytes = 0U;
    size_t next = 0U;
    if (!CBASE0_SYM(align_up)(*offset, elem_align, &aligned)) {
        return false;
    }
    if (!CBASE0_SYM(size_mul)(count, elem_size, &bytes)) {
        return false;
    }
    if (!CBASE0_SYM(size_add)(aligned, bytes, &next)) {
        return false;
    }
    *offset = next;
    return true;
}

static bool plan_slot_bytes(size_t *off, const lyt0_limits *lim) {
    size_t n = (size_t)lim->max_nodes;
    size_t a = (size_t)lim->max_attachments;
    return plan_reserve(off, n, sizeof(lyt0_box), alignof(lyt0_box)) &&
           plan_reserve(off, n, sizeof(lyt0_reasons), alignof(lyt0_reasons)) &&
           plan_reserve(off, n, sizeof(lyt0_id), alignof(lyt0_id)) &&
           plan_reserve(off, n, sizeof(lyt0_paragraph_entry), alignof(lyt0_paragraph_entry)) &&
           plan_reserve(off, a, sizeof(lyt0_attach), alignof(lyt0_attach));
}

static bool plan_scratch_bytes(size_t *off, const lyt0_limits *lim) {
    size_t n = (size_t)lim->max_nodes;
    for (uint32_t i = 0U; i < 9U; i++) {
        if (!plan_reserve(off, n, sizeof(uint32_t), alignof(uint32_t))) {
            return false;
        }
    }
    for (uint32_t i = 0U; i < 6U; i++) {
        if (!plan_reserve(off, n, sizeof(float), alignof(float))) {
            return false;
        }
    }
    for (uint32_t i = 0U; i < 4U; i++) {
        if (!plan_reserve(off, n, sizeof(uint8_t), alignof(uint8_t))) {
            return false;
        }
    }
    return true;
}

size_t lyt0_required_memory(const lyt0_limits *limits) {
    if (!limits_valid(limits)) {
        return 0U;
    }
    size_t off = 0U;
    size_t n = (size_t)limits->max_nodes;
    size_t a = (size_t)limits->max_attachments;
    size_t c = (size_t)limits->max_cache_entries;

    bool ok = plan_reserve(&off, 1U, sizeof(lyt0_ctx), alignof(lyt0_ctx)) && plan_slot_bytes(&off, limits) &&
              plan_slot_bytes(&off, limits) &&
              plan_reserve(&off, c, sizeof(lyt0_cache_entry), alignof(lyt0_cache_entry)) &&
              plan_reserve(&off, n, sizeof(lyt0_decl), alignof(lyt0_decl)) &&
              plan_reserve(&off, a, sizeof(lyt0_attach), alignof(lyt0_attach)) &&
              plan_reserve(&off, n, sizeof(lyt0_decl), alignof(lyt0_decl)) &&
              plan_reserve(&off, a, sizeof(lyt0_attach), alignof(lyt0_attach)) && plan_scratch_bytes(&off, limits);
    return ok ? off : 0U;
}

static bool alloc_output_slot(CBASE0_SYM(arena) * arena, const lyt0_limits *lim, lyt0_output_slot *slot) {
    size_t n = (size_t)lim->max_nodes;
    size_t a = (size_t)lim->max_attachments;
    slot->boxes = (lyt0_box *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(lyt0_box), alignof(lyt0_box));
    slot->reasons =
        (lyt0_reasons *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(lyt0_reasons), alignof(lyt0_reasons));
    slot->ids = (lyt0_id *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(lyt0_id), alignof(lyt0_id));
    slot->paragraphs = (lyt0_paragraph_entry *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(lyt0_paragraph_entry),
                                                                             alignof(lyt0_paragraph_entry));
    if (a > 0U) {
        slot->attachments =
            (lyt0_attach *)CBASE0_SYM(arena_alloc_array)(arena, a, sizeof(lyt0_attach), alignof(lyt0_attach));
        if (slot->attachments == NULL) {
            return false;
        }
    }
    return slot->boxes != NULL && slot->reasons != NULL && slot->ids != NULL && slot->paragraphs != NULL;
}

static bool alloc_scratch(CBASE0_SYM(arena) * arena, const lyt0_limits *lim, lyt0_scratch *sc) {
    size_t n = (size_t)lim->max_nodes;
    sc->first_child = (uint32_t *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(uint32_t), alignof(uint32_t));
    sc->last_child = (uint32_t *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(uint32_t), alignof(uint32_t));
    sc->next_sibling = (uint32_t *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(uint32_t), alignof(uint32_t));
    sc->child_count = (uint32_t *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(uint32_t), alignof(uint32_t));
    sc->depth = (uint32_t *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(uint32_t), alignof(uint32_t));
    sc->topo_order = (uint32_t *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(uint32_t), alignof(uint32_t));
    sc->box_flags = (uint32_t *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(uint32_t), alignof(uint32_t));
    sc->para_index = (uint32_t *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(uint32_t), alignof(uint32_t));
    sc->work_children = (uint32_t *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(uint32_t), alignof(uint32_t));

    sc->width = (float *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(float), alignof(float));
    sc->min_width = (float *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(float), alignof(float));
    sc->height = (float *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(float), alignof(float));
    sc->min_height = (float *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(float), alignof(float));
    sc->pos_x = (float *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(float), alignof(float));
    sc->pos_y = (float *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(float), alignof(float));

    sc->visited = (uint8_t *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(uint8_t), alignof(uint8_t));
    sc->reason_x = (uint8_t *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(uint8_t), alignof(uint8_t));
    sc->reason_y = (uint8_t *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(uint8_t), alignof(uint8_t));
    sc->work_active = (uint8_t *)CBASE0_SYM(arena_alloc_array)(arena, n, sizeof(uint8_t), alignof(uint8_t));

    return sc->first_child != NULL && sc->last_child != NULL && sc->next_sibling != NULL && sc->child_count != NULL &&
           sc->depth != NULL && sc->topo_order != NULL && sc->box_flags != NULL && sc->para_index != NULL &&
           sc->work_children != NULL && sc->width != NULL && sc->min_width != NULL && sc->height != NULL &&
           sc->min_height != NULL && sc->pos_x != NULL && sc->pos_y != NULL && sc->visited != NULL &&
           sc->reason_x != NULL && sc->reason_y != NULL && sc->work_active != NULL;
}

lyt0_status lyt0_init(lyt0_mem_desc mem, const lyt0_limits *limits, lyt0_ctx **out_ctx) {
    if (out_ctx == NULL || !limits_valid(limits)) {
        return LYT0_ERR_INVALID_ARG;
    }
    size_t required = lyt0_required_memory(limits);
    if (required == 0U) {
        return LYT0_ERR_OVERFLOW;
    }
    if (mem.alignment < alignof(lyt0_ctx)) {
        return LYT0_ERR_INVALID_ARG;
    }
    CBASE0_SYM(storage) storage;
    if (!CBASE0_SYM(storage_init)(mem.data, mem.size, mem.alignment, storage_kind_to_base(mem.kind), &storage)) {
        return LYT0_ERR_INVALID_ARG;
    }
    if (mem.size < required) {
        return LYT0_ERR_NO_CAPACITY;
    }

    CBASE0_SYM(arena) arena;
    if (!CBASE0_SYM(arena_init)(storage, &arena)) {
        return LYT0_ERR_INVALID_ARG;
    }

    lyt0_ctx *ctx = (lyt0_ctx *)CBASE0_SYM(arena_alloc_zero)(&arena, sizeof *ctx, alignof(lyt0_ctx));
    if (ctx == NULL) {
        return LYT0_ERR_NO_CAPACITY;
    }
    CBASE0_SYM(copy)(&ctx->limits, limits, sizeof ctx->limits);

    bool ok = alloc_output_slot(&arena, limits, &ctx->slots[0]) && alloc_output_slot(&arena, limits, &ctx->slots[1]);
    lyt0_cache_entry *cache_entries = NULL;
    if (ok && limits->max_cache_entries > 0U) {
        cache_entries = (lyt0_cache_entry *)CBASE0_SYM(arena_alloc_array)(
            &arena, (size_t)limits->max_cache_entries, sizeof(lyt0_cache_entry), alignof(lyt0_cache_entry));
        ok = cache_entries != NULL;
    }

    size_t n = (size_t)limits->max_nodes;
    size_t a = (size_t)limits->max_attachments;
    if (ok) {
        ctx->staged_decls =
            (lyt0_decl *)CBASE0_SYM(arena_alloc_array)(&arena, n, sizeof(lyt0_decl), alignof(lyt0_decl));
        ok = ctx->staged_decls != NULL;
    }
    if (ok && a > 0U) {
        ctx->staged_attachments =
            (lyt0_attach *)CBASE0_SYM(arena_alloc_array)(&arena, a, sizeof(lyt0_attach), alignof(lyt0_attach));
        ok = ctx->staged_attachments != NULL;
    }
    if (ok) {
        ctx->retained_decls =
            (lyt0_decl *)CBASE0_SYM(arena_alloc_array)(&arena, n, sizeof(lyt0_decl), alignof(lyt0_decl));
        ok = ctx->retained_decls != NULL;
    }
    if (ok && a > 0U) {
        ctx->retained_attachments =
            (lyt0_attach *)CBASE0_SYM(arena_alloc_array)(&arena, a, sizeof(lyt0_attach), alignof(lyt0_attach));
        ok = ctx->retained_attachments != NULL;
    }
    if (ok) {
        ok = alloc_scratch(&arena, limits, &ctx->scratch);
    }
    if (!ok) {
        return LYT0_ERR_NO_CAPACITY;
    }

    lyt0_internal_cache_init(&ctx->cache, cache_entries, limits->max_cache_entries);
    ctx->arena = arena;
    ctx->active_slot = 0U;
    ctx->next_sequence = 0U;
    *out_ctx = ctx;
    return LYT0_OK;
}

void lyt0_reset(lyt0_ctx *ctx) {
    if (ctx == NULL) {
        return;
    }
    for (uint32_t s = 0U; s < 2U; s++) {
        ctx->slots[s].sequence = 0U;
        ctx->slots[s].viewport_width = 0.0f;
        ctx->slots[s].viewport_height = 0.0f;
        ctx->slots[s].mode_flags = 0U;
        ctx->slots[s].node_count = 0U;
        ctx->slots[s].attach_count = 0U;
        ctx->slots[s].paragraph_count = 0U;
    }
    ctx->active_slot = 0U;
    ctx->next_sequence = 0U;
    ctx->staged_decl_count = 0U;
    ctx->staged_attach_count = 0U;
    ctx->building_frame = false;
    ctx->retained_decl_count = 0U;
    ctx->retained_attach_count = 0U;
    lyt0_internal_cache_clear(&ctx->cache);
    ctx->cache.hits = 0U;
    ctx->cache.misses = 0U;
    ctx->cache.evictions = 0U;
}

static lyt0_frame frame_from_slot(const lyt0_output_slot *slot) {
    lyt0_frame frame = {
        .sequence = slot->sequence,
        .viewport_width = slot->viewport_width,
        .viewport_height = slot->viewport_height,
        .mode_flags = slot->mode_flags,
        .node_count = slot->node_count,
        .attach_count = slot->attach_count,
        .paragraph_count = slot->paragraph_count,
        .boxes = slot->boxes,
        .reasons = slot->reasons,
        .ids = slot->ids,
        .attachments = slot->attachments,
        .paragraphs = slot->paragraphs,
    };
    return frame;
}

static lyt0_status solve_and_publish(lyt0_ctx *ctx, const lyt0_solve_config *config, const lyt0_decl *decls,
                                     uint32_t decl_count, const lyt0_attach *attachments, uint32_t attach_count,
                                     lyt0_frame *out_frame) {
    uint32_t staging = 1U - ctx->active_slot;
    lyt0_output_slot *dst = &ctx->slots[staging];
    lyt0_status status = lyt0_internal_solve_tree(ctx, config, decls, decl_count, attachments, attach_count, dst);
    if (status != LYT0_OK) {
        return status;
    }
    ctx->next_sequence++;
    dst->sequence = ctx->next_sequence;
    ctx->active_slot = staging;
    if (out_frame != NULL) {
        *out_frame = frame_from_slot(dst);
    }
    return LYT0_OK;
}

lyt0_status lyt0_solve_decls(lyt0_ctx *ctx, const lyt0_solve_config *config, const lyt0_decl *decls,
                             uint32_t decl_count, const lyt0_attach *attachments, uint32_t attach_count,
                             lyt0_frame *out_frame) {
    if (ctx == NULL || config == NULL) {
        return LYT0_ERR_INVALID_ARG;
    }
    if (decl_count > 0U && decls == NULL) {
        return LYT0_ERR_INVALID_ARG;
    }
    if (ctx->building_frame) {
        return LYT0_ERR_STATE;
    }
    return solve_and_publish(ctx, config, decls, decl_count, attachments, attach_count, out_frame);
}

lyt0_status lyt0_frame_begin(lyt0_ctx *ctx, const lyt0_solve_config *config) {
    if (ctx == NULL || config == NULL) {
        return LYT0_ERR_INVALID_ARG;
    }
    if (ctx->building_frame) {
        return LYT0_ERR_STATE;
    }
    CBASE0_SYM(copy)(&ctx->staged_config, config, sizeof ctx->staged_config);
    ctx->staged_decl_count = 0U;
    ctx->staged_attach_count = 0U;
    ctx->building_frame = true;
    return LYT0_OK;
}

lyt0_status lyt0_node_push(lyt0_ctx *ctx, const lyt0_decl *decl, lyt0_node_idx *out_idx) {
    if (ctx == NULL || decl == NULL || out_idx == NULL) {
        return LYT0_ERR_INVALID_ARG;
    }
    if (!ctx->building_frame) {
        return LYT0_ERR_STATE;
    }
    if (ctx->staged_decl_count >= ctx->limits.max_nodes) {
        return LYT0_ERR_NO_CAPACITY;
    }
    uint32_t idx = ctx->staged_decl_count++;
    CBASE0_SYM(copy)(&ctx->staged_decls[idx], decl, sizeof *decl);
    *out_idx = lyt0_node_idx_make(idx);
    return LYT0_OK;
}

lyt0_status lyt0_attach_push(lyt0_ctx *ctx, const lyt0_attach *attach, lyt0_attach_idx *out_idx) {
    if (ctx == NULL || attach == NULL || out_idx == NULL) {
        return LYT0_ERR_INVALID_ARG;
    }
    if (!ctx->building_frame) {
        return LYT0_ERR_STATE;
    }
    if (ctx->staged_attach_count >= ctx->limits.max_attachments) {
        return LYT0_ERR_NO_CAPACITY;
    }
    uint32_t idx = ctx->staged_attach_count++;
    CBASE0_SYM(copy)(&ctx->staged_attachments[idx], attach, sizeof *attach);
    *out_idx = lyt0_attach_idx_make(idx);
    return LYT0_OK;
}

lyt0_status lyt0_frame_commit(lyt0_ctx *ctx, lyt0_frame *out_frame) {
    if (ctx == NULL) {
        return LYT0_ERR_INVALID_ARG;
    }
    if (!ctx->building_frame) {
        return LYT0_ERR_STATE;
    }
    lyt0_status status = solve_and_publish(ctx, &ctx->staged_config, ctx->staged_decls, ctx->staged_decl_count,
                                           ctx->staged_attachments, ctx->staged_attach_count, out_frame);
    ctx->building_frame = false;
    ctx->staged_decl_count = 0U;
    ctx->staged_attach_count = 0U;
    return status;
}

void lyt0_frame_abort(lyt0_ctx *ctx) {
    if (ctx == NULL) {
        return;
    }
    ctx->building_frame = false;
    ctx->staged_decl_count = 0U;
    ctx->staged_attach_count = 0U;
}

lyt0_status lyt0_retain_decls(lyt0_ctx *ctx, const lyt0_decl *decls, uint32_t decl_count,
                              const lyt0_attach *attachments, uint32_t attach_count) {
    if (ctx == NULL) {
        return LYT0_ERR_INVALID_ARG;
    }
    if ((decl_count > 0U && decls == NULL) || (attach_count > 0U && attachments == NULL)) {
        return LYT0_ERR_INVALID_ARG;
    }
    if (decl_count > ctx->limits.max_nodes || attach_count > ctx->limits.max_attachments) {
        return LYT0_ERR_NO_CAPACITY;
    }
    if (decl_count > 0U) {
        CBASE0_SYM(copy)(ctx->retained_decls, decls, (size_t)decl_count * sizeof *decls);
    }
    if (attach_count > 0U) {
        CBASE0_SYM(copy)(ctx->retained_attachments, attachments, (size_t)attach_count * sizeof *attachments);
    }
    ctx->retained_decl_count = decl_count;
    ctx->retained_attach_count = attach_count;
    return LYT0_OK;
}

lyt0_status lyt0_solve_retained(lyt0_ctx *ctx, const lyt0_solve_config *config, lyt0_frame *out_frame) {
    if (ctx == NULL || config == NULL) {
        return LYT0_ERR_INVALID_ARG;
    }
    if (ctx->building_frame) {
        return LYT0_ERR_STATE;
    }
    return solve_and_publish(ctx, config, ctx->retained_decls, ctx->retained_decl_count, ctx->retained_attachments,
                             ctx->retained_attach_count, out_frame);
}

uint32_t lyt0_retained_count(const lyt0_ctx *ctx) {
    return (ctx != NULL) ? ctx->retained_decl_count : 0U;
}

lyt0_frame lyt0_committed_frame(const lyt0_ctx *ctx) {
    if (ctx == NULL) {
        lyt0_frame empty;
        CBASE0_SYM(zero)(&empty, sizeof empty);
        return empty;
    }
    return frame_from_slot(&ctx->slots[ctx->active_slot]);
}

const lyt0_cache *lyt0_ctx_cache(const lyt0_ctx *ctx) {
    return (ctx != NULL) ? &ctx->cache : NULL;
}

lyt0_cache_stats lyt0_cache_stats_of(const lyt0_cache *cache) {
    lyt0_cache_stats stats = {0};
    if (cache == NULL) {
        return stats;
    }
    stats.entries = cache->count;
    stats.capacity = cache->capacity;
    stats.hits = cache->hits;
    stats.misses = cache->misses;
    stats.evictions = cache->evictions;
    return stats;
}

void lyt0_cache_clear(lyt0_ctx *ctx) {
    if (ctx == NULL) {
        return;
    }
    lyt0_internal_cache_clear(&ctx->cache);
}

bool lyt0_frame_find_box(const lyt0_frame *frame, lyt0_id id, lyt0_node_idx *out_idx, lyt0_box *out_box) {
    if (frame == NULL || frame->ids == NULL || frame->boxes == NULL) {
        return false;
    }
    for (uint32_t i = 0U; i < frame->node_count; i++) {
        if (lyt0_id_equal(frame->ids[i], id)) {
            if (out_idx != NULL) {
                *out_idx = lyt0_node_idx_make(i);
            }
            if (out_box != NULL) {
                CBASE0_SYM(copy)(out_box, &frame->boxes[i], sizeof *out_box);
            }
            return true;
        }
    }
    return false;
}

bool lyt0_frame_find_paragraph(const lyt0_frame *frame, lyt0_node_idx node, lyt0_paragraph_result *out_result) {
    if (frame == NULL || out_result == NULL || frame->paragraphs == NULL) {
        return false;
    }
    for (uint32_t i = 0U; i < frame->paragraph_count; i++) {
        if (frame->paragraphs[i].node.value == node.value) {
            CBASE0_SYM(copy)(out_result, &frame->paragraphs[i].result, sizeof *out_result);
            return true;
        }
    }
    return false;
}

const char *lyt0_status_name(lyt0_status status) {
    size_t idx = (size_t)status;
    if (idx >= (sizeof status_names / sizeof *status_names)) {
        return "unknown";
    }
    return status_names[idx];
}

const char *lyt0_reason_name(lyt0_reason reason) {
    size_t idx = (size_t)reason;
    if (idx >= (sizeof reason_names / sizeof *reason_names)) {
        return "unknown";
    }
    return reason_names[idx];
}
