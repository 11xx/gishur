#include "layout0.h"

#include <math.h>
#include <stdalign.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
            exit(1);                                                                                                   \
        }                                                                                                              \
    } while (0)

#define CHECK_NEAR(actual, expected)                                                                                   \
    do {                                                                                                               \
        float act_v = (actual);                                                                                        \
        float exp_v = (expected);                                                                                      \
        if (fabsf(act_v - exp_v) > 1e-3f) {                                                                            \
            fprintf(stderr, "FAIL %s:%d: %s = %.4f, expected %.4f\n", __FILE__, __LINE__, #actual, (double)act_v,      \
                    (double)exp_v);                                                                                    \
            exit(1);                                                                                                   \
        }                                                                                                              \
    } while (0)

typedef struct stub_text_host {
    uint32_t call_count;
    uint32_t version_counter;
    bool fail_next;
} stub_text_host;

static lyt0_status stub_measure_text(void *user_data, lyt0_id node_id, const lyt0_text_spec *text,
                                     const lyt0_text_constraint *constraint, lyt0_paragraph_result *out_result) {
    stub_text_host *host = (stub_text_host *)user_data;
    host->call_count++;
    if (host->fail_next) {
        host->fail_next = false;
        return LYT0_ERR_TEXT_MEASURE;
    }

    float char_w = 10.0f;
    float line_h = 20.0f;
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
    lyt0_paragraph_result res = {
        .token =
            {
                .handle = node_id.value ^ UINT64_C(0x55AA0000),
                .version = host->version_counter,
                .flags = text->flags,
            },
        .width = width,
        .height = (float)lines * line_h,
        .first_baseline = 16.0f,
        .last_baseline = ((float)lines - 1.0f) * line_h + 16.0f,
        .min_content_width = (text->len > 0U) ? char_w : 0.0f,
        .max_content_width = full_w,
        .line_count = lines,
        .flags = 0U,
    };
    *out_result = res;
    return LYT0_OK;
}

static lyt0_ctx *alloc_ctx_with_limits(lyt0_limits limits, void **out_buf) {
    size_t bytes = lyt0_required_memory(&limits);
    CHECK(bytes > 0U);
    void *buf = malloc(bytes);
    CHECK(buf != NULL);
    lyt0_mem_desc mem = {
        .data = buf,
        .size = bytes,
        .alignment = alignof(max_align_t),
        .kind = LYT0_STORAGE_ALLOCATED,
    };
    lyt0_ctx *ctx = NULL;
    CHECK(lyt0_init(mem, &limits, &ctx) == LYT0_OK);
    CHECK(ctx != NULL);
    *out_buf = buf;
    return ctx;
}

static lyt0_solve_config make_config(float w, float h, lyt0_rev env_rev, stub_text_host *host) {
    lyt0_solve_config cfg = {
        .viewport_width = w,
        .viewport_height = h,
        .env_rev = env_rev,
        .mode_flags = LYT0_MODE_CORE,
        .text_host =
            {
                .measure = (host != NULL) ? stub_measure_text : NULL,
                .user_data = host,
            },
    };
    return cfg;
}

static void test_init_and_memory_contract(void) {
    lyt0_limits bad = lyt0_limits_default();
    bad.max_nodes = 0U;
    CHECK(lyt0_required_memory(&bad) == 0U);
    CHECK(lyt0_required_memory(NULL) == 0U);

    lyt0_limits lim = {
        .max_nodes = 16U,
        .max_attachments = 4U,
        .max_depth = 8U,
        .max_evals = 256U,
        .max_text_calls = 16U,
        .max_cache_entries = 8U,
    };
    size_t req = lyt0_required_memory(&lim);
    CHECK(req > 0U);

    void *buf = malloc(req);
    CHECK(buf != NULL);

    lyt0_ctx *ctx = (lyt0_ctx *)buf;
    lyt0_mem_desc too_small = {
        .data = buf,
        .size = req - 1U,
        .alignment = alignof(max_align_t),
        .kind = LYT0_STORAGE_ALLOCATED,
    };
    CHECK(lyt0_init(too_small, &lim, &ctx) == LYT0_ERR_NO_CAPACITY);
    CHECK(ctx == (lyt0_ctx *)buf);

    lyt0_mem_desc bad_align = {
        .data = buf,
        .size = req,
        .alignment = 1U,
        .kind = LYT0_STORAGE_ALLOCATED,
    };
    CHECK(lyt0_init(bad_align, &lim, &ctx) == LYT0_ERR_INVALID_ARG);

    lyt0_mem_desc exact = {
        .data = buf,
        .size = req,
        .alignment = alignof(max_align_t),
        .kind = LYT0_STORAGE_ALLOCATED,
    };
    ctx = NULL;
    CHECK(lyt0_init(exact, &lim, &ctx) == LYT0_OK);
    CHECK(ctx != NULL);
    CHECK(lyt0_committed_frame(ctx).sequence == 0U);
    CHECK(lyt0_committed_frame(ctx).node_count == 0U);
    free(buf);
}

static void test_fixed_fit_padding_gap_align(void) {
    void *buf = NULL;
    lyt0_ctx *ctx = alloc_ctx_with_limits(lyt0_limits_default(), &buf);

    lyt0_decl decls[4];
    decls[0] = lyt0_decl_default(lyt0_id_make(1U), lyt0_node_idx_invalid());
    decls[0].axis = LYT0_AXIS_HORIZONTAL;
    decls[0].main_align = LYT0_ALIGN_CENTER;
    decls[0].cross_align = LYT0_ALIGN_END;
    decls[0].width = lyt0_size_fixed(300.0f);
    decls[0].height = lyt0_size_fixed(100.0f);
    decls[0].padding = lyt0_edges_make(10.0f, 10.0f, 8.0f, 12.0f);
    decls[0].gap = 20.0f;

    decls[1] = lyt0_decl_default(lyt0_id_make(2U), lyt0_node_idx_make(0U));
    decls[1].width = lyt0_size_fixed(60.0f);
    decls[1].height = lyt0_size_fixed(30.0f);

    decls[2] = lyt0_decl_default(lyt0_id_make(3U), lyt0_node_idx_make(0U));
    decls[2].axis = LYT0_AXIS_VERTICAL;
    decls[2].width = lyt0_size_fit(0.0f, 0.0f);
    decls[2].height = lyt0_size_fit(0.0f, 0.0f);
    decls[2].padding = lyt0_edges_all(5.0f);

    decls[3] = lyt0_decl_default(lyt0_id_make(4U), lyt0_node_idx_make(2U));
    decls[3].width = lyt0_size_fixed(50.0f);
    decls[3].height = lyt0_size_fixed(40.0f);

    lyt0_solve_config cfg = make_config(800.0f, 600.0f, lyt0_rev_make(1U), NULL);
    lyt0_frame frame = {0};
    CHECK(lyt0_solve_decls(ctx, &cfg, decls, 4U, NULL, 0U, &frame) == LYT0_OK);
    CHECK(frame.sequence == 1U);
    CHECK(frame.node_count == 4U);

    CHECK_NEAR(frame.boxes[2].width, 60.0f);
    CHECK_NEAR(frame.boxes[2].height, 50.0f);
    CHECK(frame.reasons[2].x == LYT0_REASON_FIT_CONTENT);
    CHECK(frame.reasons[2].y == LYT0_REASON_FIT_CONTENT);

    /* Inner width 280, children 60 + 20 + 60 = 140, centered start = 10 + 70 = 80. */
    CHECK_NEAR(frame.boxes[1].x, 80.0f);
    CHECK_NEAR(frame.boxes[1].y, 8.0f + (80.0f - 30.0f));
    CHECK_NEAR(frame.boxes[2].x, 160.0f);
    CHECK_NEAR(frame.boxes[2].y, 8.0f + (80.0f - 50.0f));
    CHECK_NEAR(frame.boxes[3].x, 165.0f);
    CHECK_NEAR(frame.boxes[3].y, 8.0f + (80.0f - 50.0f) + 5.0f);

    lyt0_node_idx found_idx = lyt0_node_idx_invalid();
    lyt0_box found_box = {0};
    CHECK(lyt0_frame_find_box(&frame, lyt0_id_make(4U), &found_idx, &found_box));
    CHECK(found_idx.value == 3U);
    CHECK_NEAR(found_box.width, 50.0f);
    CHECK(!lyt0_frame_find_box(&frame, lyt0_id_make(999U), &found_idx, &found_box));
    free(buf);
}

static void test_percent_stretch_and_clamping(void) {
    void *buf = NULL;
    lyt0_ctx *ctx = alloc_ctx_with_limits(lyt0_limits_default(), &buf);

    lyt0_decl decls[4];
    decls[0] = lyt0_decl_default(lyt0_id_make(10U), lyt0_node_idx_invalid());
    decls[0].axis = LYT0_AXIS_HORIZONTAL;
    decls[0].cross_align = LYT0_ALIGN_STRETCH;
    decls[0].width = lyt0_size_fixed(420.0f);
    decls[0].height = lyt0_size_fixed(120.0f);
    decls[0].gap = 10.0f;

    /* Available width minus 2 gaps = 400. */
    decls[1] = lyt0_decl_default(lyt0_id_make(11U), lyt0_node_idx_make(0U));
    decls[1].width = lyt0_size_percent(0.5f, 0.0f, 0.0f);
    decls[1].height = lyt0_size_fit(0.0f, 0.0f);

    decls[2] = lyt0_decl_default(lyt0_id_make(12U), lyt0_node_idx_make(0U));
    decls[2].width = lyt0_size_percent(0.5f, 0.0f, 120.0f);
    decls[2].height = lyt0_size_fit(0.0f, 80.0f);

    /* min > max: min takes precedence. */
    decls[3] = lyt0_decl_default(lyt0_id_make(13U), lyt0_node_idx_make(0U));
    decls[3].width = lyt0_size_percent(0.1f, 70.0f, 50.0f);
    decls[3].height = lyt0_size_fixed(25.0f);

    lyt0_solve_config cfg = make_config(800.0f, 600.0f, lyt0_rev_make(1U), NULL);
    lyt0_frame frame = {0};
    CHECK(lyt0_solve_decls(ctx, &cfg, decls, 4U, NULL, 0U, &frame) == LYT0_OK);

    CHECK_NEAR(frame.boxes[1].width, 200.0f);
    CHECK_NEAR(frame.boxes[1].height, 120.0f);
    CHECK(frame.reasons[1].x == LYT0_REASON_PERCENT);
    CHECK(frame.reasons[1].y == LYT0_REASON_STRETCH);

    CHECK_NEAR(frame.boxes[2].width, 120.0f);
    CHECK_NEAR(frame.boxes[2].height, 80.0f);
    CHECK(frame.reasons[2].x == LYT0_REASON_CLAMP_MAX);
    CHECK(frame.reasons[2].y == LYT0_REASON_CLAMP_MAX);

    CHECK_NEAR(frame.boxes[3].width, 70.0f);
    CHECK_NEAR(frame.boxes[3].height, 25.0f);
    CHECK(frame.reasons[3].x == LYT0_REASON_CLAMP_MIN);
    CHECK(frame.reasons[3].y == LYT0_REASON_FIXED);
    free(buf);
}

static void test_waterfill_grow_and_shrink(void) {
    void *buf = NULL;
    lyt0_ctx *ctx = alloc_ctx_with_limits(lyt0_limits_default(), &buf);
    lyt0_solve_config cfg = make_config(800.0f, 600.0f, lyt0_rev_make(1U), NULL);
    lyt0_frame frame = {0};

    /* Grow with unequal initial sizes (20, 80) into 300 => equalized [150, 150]. */
    lyt0_decl grow_eq[5];
    grow_eq[0] = lyt0_decl_default(lyt0_id_make(1U), lyt0_node_idx_invalid());
    grow_eq[0].width = lyt0_size_fixed(300.0f);
    grow_eq[0].height = lyt0_size_fixed(50.0f);

    grow_eq[1] = lyt0_decl_default(lyt0_id_make(2U), lyt0_node_idx_make(0U));
    grow_eq[1].width = lyt0_size_grow(0.0f, 0.0f);
    grow_eq[1].height = lyt0_size_fixed(50.0f);

    grow_eq[2] = lyt0_decl_default(lyt0_id_make(3U), lyt0_node_idx_make(1U));
    grow_eq[2].width = lyt0_size_fixed(20.0f);
    grow_eq[2].height = lyt0_size_fixed(20.0f);

    grow_eq[3] = lyt0_decl_default(lyt0_id_make(4U), lyt0_node_idx_make(0U));
    grow_eq[3].width = lyt0_size_grow(0.0f, 0.0f);
    grow_eq[3].height = lyt0_size_fixed(50.0f);

    grow_eq[4] = lyt0_decl_default(lyt0_id_make(5U), lyt0_node_idx_make(3U));
    grow_eq[4].width = lyt0_size_fixed(80.0f);
    grow_eq[4].height = lyt0_size_fixed(20.0f);

    CHECK(lyt0_solve_decls(ctx, &cfg, grow_eq, 5U, NULL, 0U, &frame) == LYT0_OK);
    CHECK_NEAR(frame.boxes[1].width, 150.0f);
    CHECK_NEAR(frame.boxes[3].width, 150.0f);
    CHECK(frame.reasons[1].x == LYT0_REASON_GROW_WATERFILL);
    CHECK(frame.reasons[3].x == LYT0_REASON_GROW_WATERFILL);

    /* Cap first GROW child at max=100 => [100 (CLAMP_MAX), 200 (GROW_WATERFILL)]. */
    grow_eq[1].width = lyt0_size_grow(0.0f, 100.0f);
    CHECK(lyt0_solve_decls(ctx, &cfg, grow_eq, 5U, NULL, 0U, &frame) == LYT0_OK);
    CHECK_NEAR(frame.boxes[1].width, 100.0f);
    CHECK_NEAR(frame.boxes[3].width, 200.0f);
    CHECK(frame.reasons[1].x == LYT0_REASON_CLAMP_MAX);
    CHECK(frame.reasons[3].x == LYT0_REASON_GROW_WATERFILL);

    /* Waterfill shrink: [120 (min 90), 80 (min 20)] in 140 => [90, 50]. */
    lyt0_decl sh[3];
    sh[0] = lyt0_decl_default(lyt0_id_make(20U), lyt0_node_idx_invalid());
    sh[0].width = lyt0_size_fixed(140.0f);
    sh[0].height = lyt0_size_fixed(40.0f);

    sh[1] = lyt0_decl_default(lyt0_id_make(21U), lyt0_node_idx_make(0U));
    sh[1].width = lyt0_size_fit(90.0f, 0.0f);
    sh[1].height = lyt0_size_fixed(40.0f);
    sh[1].flags = LYT0_DECL_HAS_TEXT;
    sh[1].text.utf8 = "123456789012";
    sh[1].text.len = 12U;

    sh[2] = lyt0_decl_default(lyt0_id_make(22U), lyt0_node_idx_make(0U));
    sh[2].width = lyt0_size_fit(20.0f, 0.0f);
    sh[2].height = lyt0_size_fixed(40.0f);
    sh[2].flags = LYT0_DECL_HAS_TEXT;
    sh[2].text.utf8 = "12345678";
    sh[2].text.len = 8U;

    stub_text_host host = {0};
    lyt0_solve_config tcfg = make_config(800.0f, 600.0f, lyt0_rev_make(1U), &host);
    CHECK(lyt0_solve_decls(ctx, &tcfg, sh, 3U, NULL, 0U, &frame) == LYT0_OK);
    CHECK_NEAR(frame.boxes[1].width, 90.0f);
    CHECK_NEAR(frame.boxes[2].width, 50.0f);
    CHECK(frame.reasons[1].x == LYT0_REASON_CLAMP_MIN);
    CHECK(frame.reasons[2].x == LYT0_REASON_SHRINK_WATERFILL);

    /* Waterfill equalizing shrink: [100 (min 20), 60 (min 20)] in 100 => [50, 50]. */
    sh[0].width = lyt0_size_fixed(100.0f);
    sh[1].width = lyt0_size_fit(20.0f, 0.0f);
    sh[1].text.utf8 = "1234567890";
    sh[1].text.len = 10U;
    sh[1].rev = lyt0_rev_make(2U);
    sh[2].text.utf8 = "123456";
    sh[2].text.len = 6U;
    sh[2].rev = lyt0_rev_make(2U);
    CHECK(lyt0_solve_decls(ctx, &tcfg, sh, 3U, NULL, 0U, &frame) == LYT0_OK);
    CHECK_NEAR(frame.boxes[1].width, 50.0f);
    CHECK_NEAR(frame.boxes[2].width, 50.0f);
    CHECK(frame.reasons[1].x == LYT0_REASON_SHRINK_WATERFILL);
    CHECK(frame.reasons[2].x == LYT0_REASON_SHRINK_WATERFILL);

    /* Shrink below combined minimums triggers OVERFLOW_X on parent. */
    sh[0].width = lyt0_size_fixed(30.0f);
    CHECK(lyt0_solve_decls(ctx, &tcfg, sh, 3U, NULL, 0U, &frame) == LYT0_OK);
    CHECK_NEAR(frame.boxes[1].width, 20.0f);
    CHECK_NEAR(frame.boxes[2].width, 20.0f);
    CHECK((frame.boxes[0].flags & LYT0_BOX_OVERFLOW_X) != 0U);
    free(buf);
}

static void test_proportional_mode(void) {
    void *buf = NULL;
    lyt0_ctx *ctx = alloc_ctx_with_limits(lyt0_limits_default(), &buf);

    lyt0_decl decls[3];
    decls[0] = lyt0_decl_default(lyt0_id_make(1U), lyt0_node_idx_invalid());
    decls[0].distribute = LYT0_DISTRIBUTE_PROPORTIONAL;
    decls[0].width = lyt0_size_fixed(400.0f);
    decls[0].height = lyt0_size_fixed(60.0f);

    decls[1] = lyt0_decl_default(lyt0_id_make(2U), lyt0_node_idx_make(0U));
    decls[1].width = lyt0_size_grow_weighted(0.0f, 0.0f, 1.0f);
    decls[1].height = lyt0_size_fixed(60.0f);

    decls[2] = lyt0_decl_default(lyt0_id_make(3U), lyt0_node_idx_make(0U));
    decls[2].width = lyt0_size_grow_weighted(0.0f, 0.0f, 3.0f);
    decls[2].height = lyt0_size_fixed(60.0f);

    lyt0_solve_config cfg = make_config(800.0f, 600.0f, lyt0_rev_make(1U), NULL);
    lyt0_frame frame = {0};
    CHECK(lyt0_solve_decls(ctx, &cfg, decls, 3U, NULL, 0U, &frame) == LYT0_OK);
    CHECK_NEAR(frame.boxes[1].width, 100.0f);
    CHECK_NEAR(frame.boxes[2].width, 300.0f);
    CHECK(frame.reasons[1].x == LYT0_REASON_GROW_PROPORTIONAL);
    CHECK(frame.reasons[2].x == LYT0_REASON_GROW_PROPORTIONAL);

    /* Horizontal proportional shrink with weights 1 and 3: [120, 120] in 160 => [100, 60]. */
    stub_text_host host = {0};
    lyt0_solve_config tcfg = make_config(800.0f, 600.0f, lyt0_rev_make(1U), &host);
    lyt0_decl hshrink[3];
    hshrink[0] = lyt0_decl_default(lyt0_id_make(10U), lyt0_node_idx_invalid());
    hshrink[0].axis = LYT0_AXIS_HORIZONTAL;
    hshrink[0].distribute = LYT0_DISTRIBUTE_PROPORTIONAL;
    hshrink[0].width = lyt0_size_fixed(160.0f);
    hshrink[0].height = lyt0_size_fit(0.0f, 0.0f);

    hshrink[1] = lyt0_decl_default(lyt0_id_make(11U), lyt0_node_idx_make(0U));
    hshrink[1].width = lyt0_size_fit(20.0f, 0.0f);
    hshrink[1].width.weight = 1.0f;
    hshrink[1].flags = LYT0_DECL_HAS_TEXT;
    hshrink[1].text.utf8 = "123456789012";
    hshrink[1].text.len = 12U;

    hshrink[2] = lyt0_decl_default(lyt0_id_make(12U), lyt0_node_idx_make(0U));
    hshrink[2].width = lyt0_size_fit(20.0f, 0.0f);
    hshrink[2].width.weight = 3.0f;
    hshrink[2].flags = LYT0_DECL_HAS_TEXT;
    hshrink[2].text.utf8 = "abcdefghijkl";
    hshrink[2].text.len = 12U;

    CHECK(lyt0_solve_decls(ctx, &tcfg, hshrink, 3U, NULL, 0U, &frame) == LYT0_OK);
    CHECK_NEAR(frame.boxes[1].width, 100.0f);
    CHECK_NEAR(frame.boxes[2].width, 60.0f);
    CHECK_NEAR(frame.boxes[2].x, 100.0f);
    CHECK(frame.reasons[1].x == LYT0_REASON_SHRINK_PROPORTIONAL);
    CHECK(frame.reasons[2].x == LYT0_REASON_SHRINK_PROPORTIONAL);

    /* Vertical axis GROW waterfill with gap and cross-axis centering. */
    lyt0_decl vgrow[3];
    vgrow[0] = lyt0_decl_default(lyt0_id_make(20U), lyt0_node_idx_invalid());
    vgrow[0].axis = LYT0_AXIS_VERTICAL;
    vgrow[0].cross_align = LYT0_ALIGN_CENTER;
    vgrow[0].width = lyt0_size_fixed(200.0f);
    vgrow[0].height = lyt0_size_fixed(210.0f);
    vgrow[0].gap = 10.0f;

    vgrow[1] = lyt0_decl_default(lyt0_id_make(21U), lyt0_node_idx_make(0U));
    vgrow[1].width = lyt0_size_fixed(80.0f);
    vgrow[1].height = lyt0_size_grow(20.0f, 0.0f);

    vgrow[2] = lyt0_decl_default(lyt0_id_make(22U), lyt0_node_idx_make(0U));
    vgrow[2].width = lyt0_size_fixed(120.0f);
    vgrow[2].height = lyt0_size_grow(60.0f, 0.0f);

    CHECK(lyt0_solve_decls(ctx, &cfg, vgrow, 3U, NULL, 0U, &frame) == LYT0_OK);
    CHECK_NEAR(frame.boxes[1].height, 100.0f);
    CHECK_NEAR(frame.boxes[2].height, 100.0f);
    CHECK_NEAR(frame.boxes[1].x, 60.0f);
    CHECK_NEAR(frame.boxes[2].x, 40.0f);
    CHECK_NEAR(frame.boxes[2].y, 110.0f);
    CHECK(frame.reasons[1].y == LYT0_REASON_GROW_WATERFILL);
    CHECK(frame.reasons[2].y == LYT0_REASON_GROW_WATERFILL);
    free(buf);
}

static void test_text_wrapping_cache_and_retained(void) {
    void *buf = NULL;
    lyt0_limits lim = lyt0_limits_default();
    lim.max_cache_entries = 16U;
    lyt0_ctx *ctx = alloc_ctx_with_limits(lim, &buf);
    stub_text_host host = {0};

    lyt0_decl decls[2];
    decls[0] = lyt0_decl_default(lyt0_id_make(100U), lyt0_node_idx_invalid());
    decls[0].axis = LYT0_AXIS_VERTICAL;
    decls[0].width = lyt0_size_fixed(100.0f);
    decls[0].height = lyt0_size_fit(0.0f, 0.0f);
    decls[0].padding = lyt0_edges_all(10.0f);

    /* Inner width = 80 (8 chars/line); 20 chars => 3 lines (height 60). */
    decls[1] = lyt0_decl_default(lyt0_id_make(101U), lyt0_node_idx_make(0U));
    decls[1].width = lyt0_size_grow(0.0f, 0.0f);
    decls[1].height = lyt0_size_fit(0.0f, 0.0f);
    decls[1].flags = LYT0_DECL_HAS_TEXT;
    decls[1].text.utf8 = "abcdefghijklmnopqrst";
    decls[1].text.len = 20U;

    CHECK(lyt0_retain_decls(ctx, decls, 2U, NULL, 0U) == LYT0_OK);
    CHECK(lyt0_retained_count(ctx) == 2U);

    lyt0_solve_config cfg = make_config(400.0f, 400.0f, lyt0_rev_make(1U), &host);
    lyt0_frame f1 = {0};
    CHECK(lyt0_solve_retained(ctx, &cfg, &f1) == LYT0_OK);
    CHECK_NEAR(f1.boxes[1].width, 80.0f);
    CHECK_NEAR(f1.boxes[1].height, 60.0f);
    CHECK_NEAR(f1.boxes[0].height, 80.0f);
    CHECK(f1.reasons[1].y == LYT0_REASON_FIT_TEXT);
    CHECK((f1.boxes[1].flags & LYT0_BOX_HAS_TEXT) != 0U);

    lyt0_paragraph_result pr = {0};
    CHECK(lyt0_frame_find_paragraph(&f1, lyt0_node_idx_make(1U), &pr));
    CHECK(pr.line_count == 3U);
    CHECK(pr.token.handle == (UINT64_C(101) ^ UINT64_C(0x55AA0000)));
    CHECK(pr.token.version > 0U);

    uint32_t calls_after_first = host.call_count;
    lyt0_frame f2 = {0};
    CHECK(lyt0_solve_retained(ctx, &cfg, &f2) == LYT0_OK);
    CHECK(host.call_count == calls_after_first);
    lyt0_cache_stats st = lyt0_cache_stats_of(lyt0_ctx_cache(ctx));
    CHECK(st.hits >= 2U);

    /* Evict entire geometry cache: pinned declarations remain recomputable identically. */
    lyt0_cache_clear(ctx);
    CHECK(lyt0_cache_stats_of(lyt0_ctx_cache(ctx)).entries == 0U);
    lyt0_frame f3 = {0};
    CHECK(lyt0_solve_retained(ctx, &cfg, &f3) == LYT0_OK);
    CHECK(host.call_count > calls_after_first);
    CHECK_NEAR(f3.boxes[1].width, f1.boxes[1].width);
    CHECK_NEAR(f3.boxes[1].height, f1.boxes[1].height);

    /* Environment revision change invalidates cached text metrics. */
    uint32_t calls_before_env = host.call_count;
    cfg.env_rev = lyt0_rev_make(2U);
    CHECK(lyt0_solve_retained(ctx, &cfg, &f3) == LYT0_OK);
    CHECK(host.call_count > calls_before_env);

    /* Malformed UTF-8 rejected at boundary. */
    decls[1].text.utf8 = "bad\xED\xA0\x80";
    decls[1].text.len = 6U;
    CHECK(lyt0_solve_decls(ctx, &cfg, decls, 2U, NULL, 0U, &f3) == LYT0_ERR_INVALID_ARG);
    free(buf);
}

static void test_cache_collision_key_equality(void) {
    void *buf = NULL;
    lyt0_limits lim = lyt0_limits_default();
    lim.max_cache_entries = 1U;
    lyt0_ctx *ctx = alloc_ctx_with_limits(lim, &buf);
    stub_text_host host = {0};

    lyt0_decl decls[3];
    decls[0] = lyt0_decl_default(lyt0_id_make(1U), lyt0_node_idx_invalid());
    decls[0].width = lyt0_size_fixed(400.0f);
    decls[0].height = lyt0_size_fixed(200.0f);

    decls[1] = lyt0_decl_default(lyt0_id_make(2U), lyt0_node_idx_make(0U));
    decls[1].flags = LYT0_DECL_HAS_TEXT;
    decls[1].text.utf8 = "short";
    decls[1].text.len = 5U;

    decls[2] = lyt0_decl_default(lyt0_id_make(3U), lyt0_node_idx_make(0U));
    decls[2].flags = LYT0_DECL_HAS_TEXT;
    decls[2].text.utf8 = "much_longer_text";
    decls[2].text.len = 16U;

    lyt0_solve_config cfg = make_config(400.0f, 200.0f, lyt0_rev_make(1U), &host);
    lyt0_frame frame = {0};
    CHECK(lyt0_solve_decls(ctx, &cfg, decls, 3U, NULL, 0U, &frame) == LYT0_OK);
    CHECK_NEAR(frame.boxes[1].width, 50.0f);
    CHECK_NEAR(frame.boxes[2].width, 160.0f);
    lyt0_cache_stats st = lyt0_cache_stats_of(lyt0_ctx_cache(ctx));
    CHECK(st.evictions > 0U);
    free(buf);
}

static void test_atomic_publication_and_limits(void) {
    void *buf = NULL;
    lyt0_limits lim = {
        .max_nodes = 4U,
        .max_attachments = 2U,
        .max_depth = 3U,
        .max_evals = 64U,
        .max_text_calls = 1U,
        .max_cache_entries = 4U,
    };
    lyt0_ctx *ctx = alloc_ctx_with_limits(lim, &buf);
    stub_text_host host = {0};
    lyt0_solve_config cfg = make_config(400.0f, 300.0f, lyt0_rev_make(1U), &host);

    /* Commit baseline frame via incremental builder. */
    CHECK(lyt0_frame_begin(ctx, &cfg) == LYT0_OK);
    lyt0_decl root = lyt0_decl_default(lyt0_id_make(50U), lyt0_node_idx_invalid());
    root.width = lyt0_size_fixed(200.0f);
    root.height = lyt0_size_fixed(100.0f);
    lyt0_node_idx root_idx = lyt0_node_idx_invalid();
    CHECK(lyt0_node_push(ctx, &root, &root_idx) == LYT0_OK);

    lyt0_decl child = lyt0_decl_default(lyt0_id_make(51U), root_idx);
    child.width = lyt0_size_fixed(75.0f);
    child.height = lyt0_size_fixed(40.0f);
    lyt0_node_idx child_idx = lyt0_node_idx_invalid();
    CHECK(lyt0_node_push(ctx, &child, &child_idx) == LYT0_OK);

    lyt0_frame baseline = {0};
    CHECK(lyt0_frame_commit(ctx, &baseline) == LYT0_OK);
    CHECK(baseline.sequence == 1U);
    CHECK(baseline.node_count == 2U);

    /* 1. Node capacity exhaustion mid-build leaves baseline intact. */
    CHECK(lyt0_frame_begin(ctx, &cfg) == LYT0_OK);
    for (uint32_t i = 0U; i < 4U; i++) {
        lyt0_decl d = lyt0_decl_default(lyt0_id_make(100U + i), lyt0_node_idx_invalid());
        lyt0_node_idx idx = lyt0_node_idx_invalid();
        CHECK(lyt0_node_push(ctx, &d, &idx) == LYT0_OK);
    }
    lyt0_node_idx overflow_idx = lyt0_node_idx_make(77U);
    CHECK(lyt0_node_push(ctx, &root, &overflow_idx) == LYT0_ERR_NO_CAPACITY);
    CHECK(overflow_idx.value == 77U);
    lyt0_frame_abort(ctx);

    lyt0_frame cur = lyt0_committed_frame(ctx);
    CHECK(cur.sequence == 1U && cur.node_count == 2U && cur.ids[1].value == 51U);
    CHECK_NEAR(cur.boxes[1].width, 75.0f);

    /* 2. Depth limit failure (depth 4 > max_depth 3). */
    lyt0_decl deep[4];
    for (uint32_t i = 0U; i < 4U; i++) {
        deep[i] =
            lyt0_decl_default(lyt0_id_make(200U + i), (i == 0U) ? lyt0_node_idx_invalid() : lyt0_node_idx_make(i - 1U));
    }
    lyt0_frame untouched = baseline;
    CHECK(lyt0_solve_decls(ctx, &cfg, deep, 4U, NULL, 0U, &untouched) == LYT0_ERR_DEPTH_LIMIT);
    CHECK(untouched.sequence == 1U);
    CHECK(lyt0_committed_frame(ctx).sequence == 1U);

    /* 3. Parent cycle failure. */
    lyt0_decl cyc[2];
    cyc[0] = lyt0_decl_default(lyt0_id_make(300U), lyt0_node_idx_make(1U));
    cyc[1] = lyt0_decl_default(lyt0_id_make(301U), lyt0_node_idx_make(0U));
    CHECK(lyt0_solve_decls(ctx, &cfg, cyc, 2U, NULL, 0U, &untouched) == LYT0_ERR_CYCLE);
    CHECK(lyt0_committed_frame(ctx).sequence == 1U);

    /* 4. Anchor cycle failure. */
    lyt0_decl acyc[2];
    acyc[0] = lyt0_decl_default(lyt0_id_make(310U), lyt0_node_idx_invalid());
    acyc[0].attach = lyt0_attach_idx_make(0U);
    acyc[1] = lyt0_decl_default(lyt0_id_make(311U), lyt0_node_idx_make(0U));
    acyc[1].attach = lyt0_attach_idx_make(1U);
    lyt0_attach atts[2] = {
        {.kind = LYT0_ATTACH_POPOVER, .topology = lyt0_topology_empty()},
        {.kind = LYT0_ATTACH_POPOVER, .topology = lyt0_topology_empty()},
    };
    atts[0].topology.anchor_target = lyt0_node_idx_make(1U);
    atts[1].topology.anchor_target = lyt0_node_idx_make(0U);
    CHECK(lyt0_solve_decls(ctx, &cfg, acyc, 2U, atts, 2U, &untouched) == LYT0_ERR_CYCLE);
    CHECK(lyt0_committed_frame(ctx).sequence == 1U);

    /* 5. Text callback budget exhaustion (max_text_calls = 1). */
    lyt0_decl tnodes[3];
    tnodes[0] = lyt0_decl_default(lyt0_id_make(400U), lyt0_node_idx_invalid());
    tnodes[0].width = lyt0_size_fixed(200.0f);
    tnodes[0].height = lyt0_size_fixed(100.0f);
    for (uint32_t i = 1U; i <= 2U; i++) {
        tnodes[i] = lyt0_decl_default(lyt0_id_make(400U + i), lyt0_node_idx_make(0U));
        tnodes[i].flags = LYT0_DECL_HAS_TEXT;
        tnodes[i].text.utf8 = "hello";
        tnodes[i].text.len = 5U;
    }
    CHECK(lyt0_solve_decls(ctx, &cfg, tnodes, 3U, NULL, 0U, &untouched) == LYT0_ERR_BUDGET_EXCEEDED);
    CHECK(lyt0_committed_frame(ctx).sequence == 1U);
    CHECK_NEAR(lyt0_committed_frame(ctx).boxes[1].width, 75.0f);

    /* 6. Disabled mode flag, NaN viewport, and invalid parent rejected without disturbing baseline. */
    lyt0_solve_config bad_mode = cfg;
    bad_mode.mode_flags = 0U;
    CHECK(lyt0_solve_decls(ctx, &bad_mode, &root, 1U, NULL, 0U, &untouched) == LYT0_ERR_INVALID_ARG);
    CHECK(lyt0_committed_frame(ctx).sequence == 1U);

    lyt0_solve_config nan_cfg = cfg;
    nan_cfg.viewport_width = NAN;
    CHECK(lyt0_solve_decls(ctx, &nan_cfg, &root, 1U, NULL, 0U, &untouched) == LYT0_ERR_INVALID_ARG);
    CHECK(lyt0_committed_frame(ctx).sequence == 1U);

    lyt0_decl bad_parent = lyt0_decl_default(lyt0_id_make(500U), lyt0_node_idx_make(99U));
    CHECK(lyt0_solve_decls(ctx, &cfg, &bad_parent, 1U, NULL, 0U, &untouched) == LYT0_ERR_INVALID_TREE);
    CHECK(lyt0_committed_frame(ctx).sequence == 1U);

    /* 7. Attachment capacity exhaustion mid-build leaves baseline intact. */
    CHECK(lyt0_frame_begin(ctx, &cfg) == LYT0_OK);
    lyt0_attach att = {.kind = LYT0_ATTACH_CLIP_SCROLL, .topology = lyt0_topology_empty()};
    lyt0_attach_idx aidx = lyt0_attach_idx_invalid();
    CHECK(lyt0_attach_push(ctx, &att, &aidx) == LYT0_OK);
    CHECK(lyt0_attach_push(ctx, &att, &aidx) == LYT0_OK);
    CHECK(lyt0_attach_push(ctx, &att, &aidx) == LYT0_ERR_NO_CAPACITY);
    lyt0_frame_abort(ctx);
    CHECK(lyt0_committed_frame(ctx).sequence == 1U);
    free(buf);

    /* 8. Eval budget exhaustion triggers LYT0_ERR_BUDGET_EXCEEDED. */
    lyt0_limits tiny_eval = lim;
    tiny_eval.max_evals = 2U;
    void *ebuf = NULL;
    lyt0_ctx *ectx = alloc_ctx_with_limits(tiny_eval, &ebuf);
    CHECK(lyt0_solve_decls(ectx, &cfg, &root, 1U, NULL, 0U, &untouched) == LYT0_ERR_BUDGET_EXCEEDED);
    CHECK(lyt0_committed_frame(ectx).sequence == 0U);
    free(ebuf);
}

static void test_scroll_and_popover_topology(void) {
    void *buf = NULL;
    lyt0_ctx *ctx = alloc_ctx_with_limits(lyt0_limits_default(), &buf);

    lyt0_attach atts[2];
    atts[0] = (lyt0_attach){
        .kind = LYT0_ATTACH_CLIP_SCROLL,
        .topology = lyt0_topology_empty(),
        .data.scroll = {.scroll_x = 10.0f, .scroll_y = 25.0f},
    };
    atts[1] = (lyt0_attach){
        .kind = LYT0_ATTACH_POPOVER,
        .topology = lyt0_topology_empty(),
        .data.popover = {.offset_x = 5.0f, .offset_y = 10.0f},
    };
    atts[1].topology.anchor_target = lyt0_node_idx_make(2U);
    atts[1].topology.collision_boundary = lyt0_node_idx_make(0U);

    lyt0_decl decls[4];
    decls[0] = lyt0_decl_default(lyt0_id_make(1U), lyt0_node_idx_invalid());
    decls[0].width = lyt0_size_fixed(200.0f);
    decls[0].height = lyt0_size_fixed(200.0f);

    decls[1] = lyt0_decl_default(lyt0_id_make(2U), lyt0_node_idx_make(0U));
    decls[1].axis = LYT0_AXIS_VERTICAL;
    decls[1].width = lyt0_size_fixed(150.0f);
    decls[1].height = lyt0_size_fixed(150.0f);
    decls[1].padding = lyt0_edges_make(20.0f, 0.0f, 40.0f, 0.0f);
    decls[1].attach = lyt0_attach_idx_make(0U);

    decls[2] = lyt0_decl_default(lyt0_id_make(3U), lyt0_node_idx_make(1U));
    decls[2].width = lyt0_size_fixed(60.0f);
    decls[2].height = lyt0_size_fixed(30.0f);

    decls[3] = lyt0_decl_default(lyt0_id_make(4U), lyt0_node_idx_make(1U));
    decls[3].width = lyt0_size_fixed(80.0f);
    decls[3].height = lyt0_size_fixed(40.0f);
    decls[3].attach = lyt0_attach_idx_make(1U);

    lyt0_solve_config cfg = make_config(200.0f, 200.0f, lyt0_rev_make(1U), NULL);
    lyt0_frame frame = {0};
    CHECK(lyt0_solve_decls(ctx, &cfg, decls, 4U, atts, 2U, &frame) == LYT0_OK);

    /* Button at (20 - 10, 40 - 25) = (10, 15). Popover at button + (5, 10) = (15, 25). */
    CHECK_NEAR(frame.boxes[2].x, 10.0f);
    CHECK_NEAR(frame.boxes[2].y, 15.0f);
    CHECK_NEAR(frame.boxes[3].x, 15.0f);
    CHECK_NEAR(frame.boxes[3].y, 25.0f);
    CHECK((frame.boxes[1].flags & LYT0_BOX_CLIPPED) != 0U);
    CHECK((frame.boxes[3].flags & LYT0_BOX_HAS_ATTACH) != 0U);
    CHECK_NEAR(frame.attachments[0].data.scroll.content_width, 60.0f);
    CHECK_NEAR(frame.attachments[0].data.scroll.content_height, 30.0f);

    /* Offset pushing past collision boundary clamps popover inside root [0..120, 0..160]. */
    atts[1].data.popover.offset_x = 300.0f;
    atts[1].data.popover.offset_y = 300.0f;
    CHECK(lyt0_solve_decls(ctx, &cfg, decls, 4U, atts, 2U, &frame) == LYT0_OK);
    CHECK_NEAR(frame.boxes[3].x, 120.0f);
    CHECK_NEAR(frame.boxes[3].y, 160.0f);
    free(buf);
}

static void test_tracks_sliver_and_extended_popovers(void) {
    void *buf = NULL;
    lyt0_ctx *ctx = alloc_ctx_with_limits(lyt0_limits_default(), &buf);

    /* Tree-integrated LYT0_ALGO_TRACKS: fixed 100 + weighted grow (3.0 max 250, 1.0) in 500. */
    lyt0_decl tdecls[4];
    tdecls[0] = lyt0_decl_default(lyt0_id_make(1U), lyt0_node_idx_invalid());
    tdecls[0].algo = LYT0_ALGO_TRACKS;
    tdecls[0].width = lyt0_size_fixed(500.0f);
    tdecls[0].height = lyt0_size_fixed(40.0f);

    tdecls[1] = lyt0_decl_default(lyt0_id_make(2U), lyt0_node_idx_make(0U));
    tdecls[1].width = lyt0_size_fixed(100.0f);
    tdecls[1].height = lyt0_size_fixed(40.0f);

    tdecls[2] = lyt0_decl_default(lyt0_id_make(3U), lyt0_node_idx_make(0U));
    tdecls[2].width = lyt0_size_grow_weighted(50.0f, 250.0f, 3.0f);
    tdecls[2].height = lyt0_size_fixed(40.0f);

    tdecls[3] = lyt0_decl_default(lyt0_id_make(4U), lyt0_node_idx_make(0U));
    tdecls[3].width = lyt0_size_grow_weighted(50.0f, 0.0f, 1.0f);
    tdecls[3].height = lyt0_size_fixed(40.0f);

    lyt0_solve_config tcfg = make_config(600.0f, 200.0f, lyt0_rev_make(1U), NULL);
    tcfg.mode_flags = LYT0_MODE_CORE | LYT0_MODE_TRACKS | LYT0_MODE_SLIVER;
    lyt0_frame frame = {0};
    CHECK(lyt0_solve_decls(ctx, &tcfg, tdecls, 4U, NULL, 0U, &frame) == LYT0_OK);
    /* Remaining 400 split 3:1 -> 300 > 250 saturates track 2 at 250; track 3 receives 150. */
    CHECK_NEAR(frame.boxes[1].width, 100.0f);
    CHECK_NEAR(frame.boxes[2].width, 250.0f);
    CHECK_NEAR(frame.boxes[3].width, 150.0f);
    CHECK(frame.reasons[2].x == LYT0_REASON_CLAMP_MAX);

    /* Tree-integrated LYT0_ALGO_SLIVER past 2^24 px preserves exact local offset. */
    lyt0_attach sv_att = {
        .kind = LYT0_ATTACH_SLIVER,
        .topology = lyt0_topology_empty(),
        .data.sliver =
            {
                .item_count = 1000000ULL,
                .item_extent = 23.0,
                .viewport_origin = 22998900.25,
                .overscan = 4U,
            },
    };
    lyt0_decl sdecls[2];
    sdecls[0] = lyt0_decl_default(lyt0_id_make(10U), lyt0_node_idx_invalid());
    sdecls[0].algo = LYT0_ALGO_SLIVER;
    sdecls[0].axis = LYT0_AXIS_VERTICAL;
    sdecls[0].width = lyt0_size_fixed(400.0f);
    sdecls[0].height = lyt0_size_fixed(230.0f);
    sdecls[0].attach = lyt0_attach_idx_make(0U);

    sdecls[1] = lyt0_decl_default(lyt0_id_make(11U), lyt0_node_idx_make(0U));
    sdecls[1].width = lyt0_size_fixed(400.0f);
    sdecls[1].height = lyt0_size_fixed(23.0f);

    CHECK(lyt0_solve_decls(ctx, &tcfg, sdecls, 2U, &sv_att, 1U, &frame) == LYT0_OK);
    uint64_t first = frame.attachments[0].data.sliver.first_item;
    double expected_y = (double)first * 23.0 - frame.attachments[0].data.sliver.clamped_origin;
    CHECK_NEAR(frame.boxes[1].y, (float)expected_y);

    /* Stateless API boundary checks preserve out-params on failure. */
    lyt0_sliver_window untouched_win = {.visible_count = 77U};
    lyt0_sliver_spec bad_spec = {.total_items = 10U, .item_extent = 0.0, .viewport_extent = 100.0f};
    CHECK(lyt0_sliver_compute_window(&bad_spec, &untouched_win) == LYT0_ERR_INVALID_ARG);
    CHECK(untouched_win.visible_count == 77U);

    int32_t out_l = 11;
    int32_t out_r = 22;
    CHECK(lyt0_tracks_resize_pair(-1, 10, 100, 10, 50, &out_l, &out_r) == LYT0_ERR_INVALID_ARG);
    CHECK(out_l == 11 && out_r == 22);
    CHECK(lyt0_tracks_resize_pair(200, 50, 200, 50, 380, &out_l, &out_r) == LYT0_OK);
    CHECK(out_l == 350 && out_r == 50);

    free(buf);
}

static void test_names_and_reset(void) {
    CHECK(lyt0_status_name(LYT0_OK)[0] == 'o');
    CHECK(lyt0_status_name((lyt0_status)999)[0] == 'u');
    CHECK(lyt0_reason_name(LYT0_REASON_GROW_WATERFILL)[0] == 'g');
    CHECK(lyt0_reason_name((lyt0_reason)999)[0] == 'u');

    void *buf = NULL;
    lyt0_ctx *ctx = alloc_ctx_with_limits(lyt0_limits_default(), &buf);
    lyt0_decl root = lyt0_decl_default(lyt0_id_make(1U), lyt0_node_idx_invalid());
    lyt0_solve_config cfg = make_config(100.0f, 100.0f, lyt0_rev_make(1U), NULL);
    CHECK(lyt0_solve_decls(ctx, &cfg, NULL, 0U, NULL, 0U, NULL) == LYT0_OK);
    CHECK(lyt0_committed_frame(ctx).sequence == 1U);
    CHECK(lyt0_committed_frame(ctx).node_count == 0U);
    CHECK(lyt0_solve_decls(ctx, &cfg, &root, 1U, NULL, 0U, NULL) == LYT0_OK);
    CHECK(lyt0_committed_frame(ctx).sequence == 2U);
    lyt0_reset(ctx);
    CHECK(lyt0_committed_frame(ctx).sequence == 0U);
    CHECK(lyt0_committed_frame(ctx).node_count == 0U);
    free(buf);
}

int main(void) {
    test_init_and_memory_contract();
    test_fixed_fit_padding_gap_align();
    test_percent_stretch_and_clamping();
    test_waterfill_grow_and_shrink();
    test_proportional_mode();
    test_text_wrapping_cache_and_retained();
    test_cache_collision_key_equality();
    test_atomic_publication_and_limits();
    test_scroll_and_popover_topology();
    test_tracks_sliver_and_extended_popovers();
    test_names_and_reset();
    printf("test_core: all checks passed\n");
    return 0;
}
