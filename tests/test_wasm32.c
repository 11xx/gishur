#ifdef __clang__
#pragma STDC FP_CONTRACT OFF
#endif

#ifdef __FAST_MATH__
#error "layout0 requires IEEE-754 floating-point arithmetic; disable -ffast-math"
#endif

#include <stdalign.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "layout0.h"

static _Alignas(16) unsigned char wasm_backing[32768];
static float wasm_last_width = 0.0f;

static lyt0_status wasm_measure_text(void *user_data, lyt0_id node_id, const lyt0_text_spec *text,
                                     const lyt0_text_constraint *constraint, lyt0_paragraph_result *out_result) {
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
    return LYT0_OK;
}

int32_t wasm_run_smoke(void);
float wasm_last_box_width(void);

int32_t wasm_run_smoke(void) {
    lyt0_limits limits = {
        .max_nodes = 16U,
        .max_attachments = 4U,
        .max_depth = 8U,
        .max_evals = 512U,
        .max_text_calls = 16U,
        .max_cache_entries = 8U,
    };

    size_t req = lyt0_required_memory(&limits);
    if (req == 0U || req > sizeof wasm_backing) {
        return 1;
    }

    lyt0_mem_desc mem = {
        .data = wasm_backing,
        .size = req,
        .alignment = 16U,
        .kind = LYT0_STORAGE_RAW_BYTES,
    };
    lyt0_ctx *ctx = NULL;
    if (lyt0_init(mem, &limits, &ctx) != LYT0_OK) {
        return 2;
    }

    lyt0_solve_config cfg = {
        .viewport_width = 300.0f,
        .viewport_height = 100.0f,
        .env_rev = lyt0_rev_make(1U),
        .mode_flags = LYT0_MODE_CORE,
        .text_host =
            {
                .measure = wasm_measure_text,
                .user_data = NULL,
            },
    };

    if (lyt0_frame_begin(ctx, &cfg) != LYT0_OK) {
        return 3;
    }

    lyt0_decl root = lyt0_decl_default(lyt0_id_make(1U), lyt0_node_idx_invalid());
    root.width = lyt0_size_fixed(300.0f);
    root.height = lyt0_size_fixed(80.0f);
    root.gap = 10.0f;
    lyt0_node_idx root_idx = lyt0_node_idx_invalid();
    if (lyt0_node_push(ctx, &root, &root_idx) != LYT0_OK) {
        return 4;
    }

    lyt0_decl txt = lyt0_decl_default(lyt0_id_make(2U), root_idx);
    txt.flags = LYT0_DECL_HAS_TEXT;
    txt.text.utf8 = "wasm";
    txt.text.len = 4U;
    lyt0_node_idx txt_idx = lyt0_node_idx_invalid();
    if (lyt0_node_push(ctx, &txt, &txt_idx) != LYT0_OK) {
        return 5;
    }

    lyt0_decl flex = lyt0_decl_default(lyt0_id_make(3U), root_idx);
    flex.width = lyt0_size_grow(0.0f, 0.0f);
    flex.height = lyt0_size_fixed(40.0f);
    lyt0_node_idx flex_idx = lyt0_node_idx_invalid();
    if (lyt0_node_push(ctx, &flex, &flex_idx) != LYT0_OK) {
        return 6;
    }

    lyt0_frame frame;
    if (lyt0_frame_commit(ctx, &frame) != LYT0_OK) {
        return 7;
    }
    if (frame.node_count != 3U || frame.sequence != 1U) {
        return 8;
    }

    lyt0_box box;
    if (!lyt0_frame_find_box(&frame, lyt0_id_make(3U), NULL, &box)) {
        return 9;
    }
    wasm_last_width = box.width;

    /* Overflow solve preserves committed sequence 1 atomically. */
    lyt0_decl too_many[17];
    for (uint32_t i = 0U; i < 17U; i++) {
        too_many[i] = lyt0_decl_default(lyt0_id_make(100U + i), lyt0_node_idx_invalid());
    }
    if (lyt0_solve_decls(ctx, &cfg, too_many, 17U, NULL, 0U, &frame) != LYT0_ERR_NO_CAPACITY) {
        return 10;
    }
    if (lyt0_committed_frame(ctx).sequence != 1U || lyt0_committed_frame(ctx).node_count != 3U) {
        return 11;
    }

    lyt0_cache_clear(ctx);
    lyt0_reset(ctx);
    return (box.width > 257.0f && box.width < 259.0f) ? 0 : 12;
}

float wasm_last_box_width(void) {
    return wasm_last_width;
}
