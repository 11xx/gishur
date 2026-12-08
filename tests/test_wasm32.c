#ifdef __clang__
#pragma STDC FP_CONTRACT OFF
#endif

#ifdef __FAST_MATH__
#error "gishur requires IEEE-754 floating-point arithmetic; disable -ffast-math"
#endif

#include <stdalign.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "gishur.h"

static _Alignas(16) unsigned char wasm_backing[32768];
static float wasm_last_width = 0.0f;

static gishur_status wasm_measure_text(void *user_data, gishur_id node_id, const gishur_text_spec *text,
                                       const gishur_text_constraint *constraint, gishur_paragraph_result *out_result) {
    (void)user_data;
    float w = (float)text->len * 8.0f;
    if (constraint->max_width > 0.0f && w > constraint->max_width) {
        w = constraint->max_width;
    }
    out_result->token.handle = node_id.value;
    out_result->token.version = 1U;
    out_result->token.flags = 0U;
    out_result->width = w;
    out_result->height = 16.0f;
    out_result->first_baseline = 12.0f;
    out_result->last_baseline = 12.0f;
    out_result->min_content_width = 8.0f;
    out_result->max_content_width = (float)text->len * 8.0f;
    out_result->line_count = 1U;
    out_result->flags = 0U;
    return GISHUR_OK;
}

int32_t wasm_run_smoke(void);
float wasm_last_box_width(void);

int32_t wasm_run_smoke(void) {
    gishur_limits limits = {
        .max_nodes = 16U,
        .max_attachments = 4U,
        .max_depth = 8U,
        .max_evals = 512U,
        .max_text_calls = 16U,
        .max_cache_entries = 8U,
    };

    size_t req = gishur_required_memory(&limits);
    if (req == 0U || req > sizeof wasm_backing) {
        return 1;
    }

    gishur_mem_desc mem = {
        .data = wasm_backing,
        .size = req,
        .alignment = 16U,
        .kind = GISHUR_STORAGE_RAW_BYTES,
    };
    gishur_ctx *ctx = NULL;
    if (gishur_init(mem, &limits, &ctx) != GISHUR_OK) {
        return 2;
    }

    gishur_solve_config cfg = {
        .viewport_width = 300.0f,
        .viewport_height = 100.0f,
        .env_rev = gishur_rev_make(1U),
        .mode_flags = GISHUR_MODE_CORE,
        .text_host =
            {
                .measure = wasm_measure_text,
                .user_data = NULL,
            },
    };

    if (gishur_frame_begin(ctx, &cfg) != GISHUR_OK) {
        return 3;
    }

    gishur_decl root = gishur_decl_default(gishur_id_make(1U), gishur_node_idx_invalid());
    root.width = gishur_size_fixed(300.0f);
    root.height = gishur_size_fixed(80.0f);
    root.gap = 10.0f;
    gishur_node_idx root_idx = gishur_node_idx_invalid();
    if (gishur_node_push(ctx, &root, &root_idx) != GISHUR_OK) {
        return 4;
    }

    gishur_decl txt = gishur_decl_default(gishur_id_make(2U), root_idx);
    txt.flags = GISHUR_DECL_HAS_TEXT;
    txt.text.utf8 = "wasm";
    txt.text.len = 4U;
    gishur_node_idx txt_idx = gishur_node_idx_invalid();
    if (gishur_node_push(ctx, &txt, &txt_idx) != GISHUR_OK) {
        return 5;
    }

    gishur_decl flex = gishur_decl_default(gishur_id_make(3U), root_idx);
    flex.width = gishur_size_grow(0.0f, 0.0f);
    flex.height = gishur_size_fixed(40.0f);
    gishur_node_idx flex_idx = gishur_node_idx_invalid();
    if (gishur_node_push(ctx, &flex, &flex_idx) != GISHUR_OK) {
        return 6;
    }

    gishur_frame frame;
    if (gishur_frame_commit(ctx, &frame) != GISHUR_OK) {
        return 7;
    }
    if (frame.node_count != 3U || frame.sequence != 1U) {
        return 8;
    }

    gishur_box box;
    if (!gishur_frame_find_box(&frame, gishur_id_make(3U), NULL, &box)) {
        return 9;
    }
    wasm_last_width = box.width;

    gishur_rect vr;
    gishur_hit_result hit;
    if (!gishur_ctx_node_visible_rect(ctx, flex_idx, NULL, &vr) ||
        !gishur_ctx_hit_test(ctx, 50.0f, 10.0f, NULL, &hit) || hit.id.value != 3U ||
        gishur_ctx_hit_test_all(ctx, 50.0f, 10.0f, NULL, NULL, 0U) != 2U) {
        return 13;
    }

    /* Overflow solve preserves committed sequence 1 atomically. */
    gishur_decl too_many[17];
    for (uint32_t i = 0U; i < 17U; i++) {
        too_many[i] = gishur_decl_default(gishur_id_make(100U + i), gishur_node_idx_invalid());
    }
    if (gishur_solve_decls(ctx, &cfg, too_many, 17U, NULL, 0U, &frame) != GISHUR_ERR_NO_CAPACITY) {
        return 10;
    }
    if (gishur_committed_frame(ctx).sequence != 1U || gishur_committed_frame(ctx).node_count != 3U) {
        return 11;
    }

    gishur_cache_clear(ctx);
    gishur_reset(ctx);
    return (box.width > 257.0f && box.width < 259.0f) ? 0 : 12;
}

float wasm_last_box_width(void) {
    return wasm_last_width;
}
