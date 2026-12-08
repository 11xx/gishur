#include "gishur.h"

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

static gishur_status stub_measure_text(void *user_data, gishur_id node_id, const gishur_text_spec *text,
                                       const gishur_text_constraint *constraint, gishur_paragraph_result *out_result) {
    stub_text_host *host = (stub_text_host *)user_data;
    host->call_count++;
    if (host->fail_next) {
        host->fail_next = false;
        return GISHUR_ERR_TEXT_MEASURE;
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
    gishur_paragraph_result res = {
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
    return GISHUR_OK;
}

static gishur_ctx *alloc_ctx_with_limits(gishur_limits limits, void **out_buf) {
    size_t bytes = gishur_required_memory(&limits);
    CHECK(bytes > 0U);
    void *buf = malloc(bytes);
    CHECK(buf != NULL);
    gishur_mem_desc mem = {
        .data = buf,
        .size = bytes,
        .alignment = alignof(max_align_t),
        .kind = GISHUR_STORAGE_ALLOCATED,
    };
    gishur_ctx *ctx = NULL;
    CHECK(gishur_init(mem, &limits, &ctx) == GISHUR_OK);
    CHECK(ctx != NULL);
    *out_buf = buf;
    return ctx;
}

static gishur_solve_config make_config(float w, float h, gishur_rev env_rev, stub_text_host *host) {
    gishur_solve_config cfg = {
        .viewport_width = w,
        .viewport_height = h,
        .env_rev = env_rev,
        .mode_flags = GISHUR_MODE_CORE,
        .text_host =
            {
                .measure = (host != NULL) ? stub_measure_text : NULL,
                .user_data = host,
            },
    };
    return cfg;
}

static void test_init_and_memory_contract(void) {
    gishur_limits bad = gishur_limits_default();
    bad.max_nodes = 0U;
    CHECK(gishur_required_memory(&bad) == 0U);
    CHECK(gishur_required_memory(NULL) == 0U);

    gishur_limits lim = {
        .max_nodes = 16U,
        .max_attachments = 4U,
        .max_depth = 8U,
        .max_evals = 256U,
        .max_text_calls = 16U,
        .max_cache_entries = 8U,
    };
    size_t req = gishur_required_memory(&lim);
    CHECK(req > 0U);

    void *buf = malloc(req);
    CHECK(buf != NULL);

    gishur_ctx *ctx = (gishur_ctx *)buf;
    gishur_mem_desc too_small = {
        .data = buf,
        .size = req - 1U,
        .alignment = alignof(max_align_t),
        .kind = GISHUR_STORAGE_ALLOCATED,
    };
    CHECK(gishur_init(too_small, &lim, &ctx) == GISHUR_ERR_NO_CAPACITY);
    CHECK(ctx == (gishur_ctx *)buf);

    gishur_mem_desc bad_align = {
        .data = buf,
        .size = req,
        .alignment = 1U,
        .kind = GISHUR_STORAGE_ALLOCATED,
    };
    CHECK(gishur_init(bad_align, &lim, &ctx) == GISHUR_ERR_INVALID_ARG);

    gishur_mem_desc exact = {
        .data = buf,
        .size = req,
        .alignment = alignof(max_align_t),
        .kind = GISHUR_STORAGE_ALLOCATED,
    };
    ctx = NULL;
    CHECK(gishur_init(exact, &lim, &ctx) == GISHUR_OK);
    CHECK(ctx != NULL);
    CHECK(gishur_committed_frame(ctx).sequence == 0U);
    CHECK(gishur_committed_frame(ctx).node_count == 0U);
    free(buf);
}

static void test_fixed_fit_padding_gap_align(void) {
    void *buf = NULL;
    gishur_ctx *ctx = alloc_ctx_with_limits(gishur_limits_default(), &buf);

    gishur_decl decls[4];
    decls[0] = gishur_decl_default(gishur_id_make(1U), gishur_node_idx_invalid());
    decls[0].axis = GISHUR_AXIS_HORIZONTAL;
    decls[0].main_align = GISHUR_ALIGN_CENTER;
    decls[0].cross_align = GISHUR_ALIGN_END;
    decls[0].width = gishur_size_fixed(300.0f);
    decls[0].height = gishur_size_fixed(100.0f);
    decls[0].padding = gishur_edges_make(10.0f, 10.0f, 8.0f, 12.0f);
    decls[0].gap = 20.0f;

    decls[1] = gishur_decl_default(gishur_id_make(2U), gishur_node_idx_make(0U));
    decls[1].width = gishur_size_fixed(60.0f);
    decls[1].height = gishur_size_fixed(30.0f);

    decls[2] = gishur_decl_default(gishur_id_make(3U), gishur_node_idx_make(0U));
    decls[2].axis = GISHUR_AXIS_VERTICAL;
    decls[2].width = gishur_size_fit(0.0f, 0.0f);
    decls[2].height = gishur_size_fit(0.0f, 0.0f);
    decls[2].padding = gishur_edges_all(5.0f);

    decls[3] = gishur_decl_default(gishur_id_make(4U), gishur_node_idx_make(2U));
    decls[3].width = gishur_size_fixed(50.0f);
    decls[3].height = gishur_size_fixed(40.0f);

    gishur_solve_config cfg = make_config(800.0f, 600.0f, gishur_rev_make(1U), NULL);
    gishur_frame frame = {0};
    CHECK(gishur_solve_decls(ctx, &cfg, decls, 4U, NULL, 0U, &frame) == GISHUR_OK);
    CHECK(frame.sequence == 1U);
    CHECK(frame.node_count == 4U);

    CHECK_NEAR(frame.boxes[2].width, 60.0f);
    CHECK_NEAR(frame.boxes[2].height, 50.0f);
    CHECK(frame.reasons[2].x == GISHUR_REASON_FIT_CONTENT);
    CHECK(frame.reasons[2].y == GISHUR_REASON_FIT_CONTENT);

    /* Inner width 280, children 60 + 20 + 60 = 140, centered start = 10 + 70 = 80. */
    CHECK_NEAR(frame.boxes[1].x, 80.0f);
    CHECK_NEAR(frame.boxes[1].y, 8.0f + (80.0f - 30.0f));
    CHECK_NEAR(frame.boxes[2].x, 160.0f);
    CHECK_NEAR(frame.boxes[2].y, 8.0f + (80.0f - 50.0f));
    CHECK_NEAR(frame.boxes[3].x, 165.0f);
    CHECK_NEAR(frame.boxes[3].y, 8.0f + (80.0f - 50.0f) + 5.0f);

    gishur_node_idx found_idx = gishur_node_idx_invalid();
    gishur_box found_box = {0};
    CHECK(gishur_frame_find_box(&frame, gishur_id_make(4U), &found_idx, &found_box));
    CHECK(found_idx.value == 3U);
    CHECK_NEAR(found_box.width, 50.0f);
    CHECK(!gishur_frame_find_box(&frame, gishur_id_make(999U), &found_idx, &found_box));
    free(buf);
}

static void test_percent_stretch_and_clamping(void) {
    void *buf = NULL;
    gishur_ctx *ctx = alloc_ctx_with_limits(gishur_limits_default(), &buf);

    gishur_decl decls[4];
    decls[0] = gishur_decl_default(gishur_id_make(10U), gishur_node_idx_invalid());
    decls[0].axis = GISHUR_AXIS_HORIZONTAL;
    decls[0].cross_align = GISHUR_ALIGN_STRETCH;
    decls[0].width = gishur_size_fixed(420.0f);
    decls[0].height = gishur_size_fixed(120.0f);
    decls[0].gap = 10.0f;

    /* Available width minus 2 gaps = 400. */
    decls[1] = gishur_decl_default(gishur_id_make(11U), gishur_node_idx_make(0U));
    decls[1].width = gishur_size_percent(0.5f, 0.0f, 0.0f);
    decls[1].height = gishur_size_fit(0.0f, 0.0f);

    decls[2] = gishur_decl_default(gishur_id_make(12U), gishur_node_idx_make(0U));
    decls[2].width = gishur_size_percent(0.5f, 0.0f, 120.0f);
    decls[2].height = gishur_size_fit(0.0f, 80.0f);

    /* min > max: min takes precedence. */
    decls[3] = gishur_decl_default(gishur_id_make(13U), gishur_node_idx_make(0U));
    decls[3].width = gishur_size_percent(0.1f, 70.0f, 50.0f);
    decls[3].height = gishur_size_fixed(25.0f);

    gishur_solve_config cfg = make_config(800.0f, 600.0f, gishur_rev_make(1U), NULL);
    gishur_frame frame = {0};
    CHECK(gishur_solve_decls(ctx, &cfg, decls, 4U, NULL, 0U, &frame) == GISHUR_OK);

    CHECK_NEAR(frame.boxes[1].width, 200.0f);
    CHECK_NEAR(frame.boxes[1].height, 120.0f);
    CHECK(frame.reasons[1].x == GISHUR_REASON_PERCENT);
    CHECK(frame.reasons[1].y == GISHUR_REASON_STRETCH);

    CHECK_NEAR(frame.boxes[2].width, 120.0f);
    CHECK_NEAR(frame.boxes[2].height, 80.0f);
    CHECK(frame.reasons[2].x == GISHUR_REASON_CLAMP_MAX);
    CHECK(frame.reasons[2].y == GISHUR_REASON_CLAMP_MAX);

    CHECK_NEAR(frame.boxes[3].width, 70.0f);
    CHECK_NEAR(frame.boxes[3].height, 25.0f);
    CHECK(frame.reasons[3].x == GISHUR_REASON_CLAMP_MIN);
    CHECK(frame.reasons[3].y == GISHUR_REASON_FIXED);
    free(buf);
}

static void test_waterfill_grow_and_shrink(void) {
    void *buf = NULL;
    gishur_ctx *ctx = alloc_ctx_with_limits(gishur_limits_default(), &buf);
    gishur_solve_config cfg = make_config(800.0f, 600.0f, gishur_rev_make(1U), NULL);
    gishur_frame frame = {0};

    /* Grow with unequal initial sizes (20, 80) into 300 => equalized [150, 150]. */
    gishur_decl grow_eq[5];
    grow_eq[0] = gishur_decl_default(gishur_id_make(1U), gishur_node_idx_invalid());
    grow_eq[0].width = gishur_size_fixed(300.0f);
    grow_eq[0].height = gishur_size_fixed(50.0f);

    grow_eq[1] = gishur_decl_default(gishur_id_make(2U), gishur_node_idx_make(0U));
    grow_eq[1].width = gishur_size_grow(0.0f, 0.0f);
    grow_eq[1].height = gishur_size_fixed(50.0f);

    grow_eq[2] = gishur_decl_default(gishur_id_make(3U), gishur_node_idx_make(1U));
    grow_eq[2].width = gishur_size_fixed(20.0f);
    grow_eq[2].height = gishur_size_fixed(20.0f);

    grow_eq[3] = gishur_decl_default(gishur_id_make(4U), gishur_node_idx_make(0U));
    grow_eq[3].width = gishur_size_grow(0.0f, 0.0f);
    grow_eq[3].height = gishur_size_fixed(50.0f);

    grow_eq[4] = gishur_decl_default(gishur_id_make(5U), gishur_node_idx_make(3U));
    grow_eq[4].width = gishur_size_fixed(80.0f);
    grow_eq[4].height = gishur_size_fixed(20.0f);

    CHECK(gishur_solve_decls(ctx, &cfg, grow_eq, 5U, NULL, 0U, &frame) == GISHUR_OK);
    CHECK_NEAR(frame.boxes[1].width, 150.0f);
    CHECK_NEAR(frame.boxes[3].width, 150.0f);
    CHECK(frame.reasons[1].x == GISHUR_REASON_GROW_WATERFILL);
    CHECK(frame.reasons[3].x == GISHUR_REASON_GROW_WATERFILL);

    /* Cap first GROW child at max=100 => [100 (CLAMP_MAX), 200 (GROW_WATERFILL)]. */
    grow_eq[1].width = gishur_size_grow(0.0f, 100.0f);
    CHECK(gishur_solve_decls(ctx, &cfg, grow_eq, 5U, NULL, 0U, &frame) == GISHUR_OK);
    CHECK_NEAR(frame.boxes[1].width, 100.0f);
    CHECK_NEAR(frame.boxes[3].width, 200.0f);
    CHECK(frame.reasons[1].x == GISHUR_REASON_CLAMP_MAX);
    CHECK(frame.reasons[3].x == GISHUR_REASON_GROW_WATERFILL);

    /* Waterfill shrink: [120 (min 90), 80 (min 20)] in 140 => [90, 50]. */
    gishur_decl sh[3];
    sh[0] = gishur_decl_default(gishur_id_make(20U), gishur_node_idx_invalid());
    sh[0].width = gishur_size_fixed(140.0f);
    sh[0].height = gishur_size_fixed(40.0f);

    sh[1] = gishur_decl_default(gishur_id_make(21U), gishur_node_idx_make(0U));
    sh[1].width = gishur_size_fit(90.0f, 0.0f);
    sh[1].height = gishur_size_fixed(40.0f);
    sh[1].flags = GISHUR_DECL_HAS_TEXT;
    sh[1].text.utf8 = "123456789012";
    sh[1].text.len = 12U;

    sh[2] = gishur_decl_default(gishur_id_make(22U), gishur_node_idx_make(0U));
    sh[2].width = gishur_size_fit(20.0f, 0.0f);
    sh[2].height = gishur_size_fixed(40.0f);
    sh[2].flags = GISHUR_DECL_HAS_TEXT;
    sh[2].text.utf8 = "12345678";
    sh[2].text.len = 8U;

    stub_text_host host = {0};
    gishur_solve_config tcfg = make_config(800.0f, 600.0f, gishur_rev_make(1U), &host);
    CHECK(gishur_solve_decls(ctx, &tcfg, sh, 3U, NULL, 0U, &frame) == GISHUR_OK);
    CHECK_NEAR(frame.boxes[1].width, 90.0f);
    CHECK_NEAR(frame.boxes[2].width, 50.0f);
    CHECK(frame.reasons[1].x == GISHUR_REASON_CLAMP_MIN);
    CHECK(frame.reasons[2].x == GISHUR_REASON_SHRINK_WATERFILL);

    /* Waterfill equalizing shrink: [100 (min 20), 60 (min 20)] in 100 => [50, 50]. */
    sh[0].width = gishur_size_fixed(100.0f);
    sh[1].width = gishur_size_fit(20.0f, 0.0f);
    sh[1].text.utf8 = "1234567890";
    sh[1].text.len = 10U;
    sh[1].rev = gishur_rev_make(2U);
    sh[2].text.utf8 = "123456";
    sh[2].text.len = 6U;
    sh[2].rev = gishur_rev_make(2U);
    CHECK(gishur_solve_decls(ctx, &tcfg, sh, 3U, NULL, 0U, &frame) == GISHUR_OK);
    CHECK_NEAR(frame.boxes[1].width, 50.0f);
    CHECK_NEAR(frame.boxes[2].width, 50.0f);
    CHECK(frame.reasons[1].x == GISHUR_REASON_SHRINK_WATERFILL);
    CHECK(frame.reasons[2].x == GISHUR_REASON_SHRINK_WATERFILL);

    /* Shrink below combined minimums triggers OVERFLOW_X on parent. */
    sh[0].width = gishur_size_fixed(30.0f);
    CHECK(gishur_solve_decls(ctx, &tcfg, sh, 3U, NULL, 0U, &frame) == GISHUR_OK);
    CHECK_NEAR(frame.boxes[1].width, 20.0f);
    CHECK_NEAR(frame.boxes[2].width, 20.0f);
    CHECK((frame.boxes[0].flags & GISHUR_BOX_OVERFLOW_X) != 0U);
    free(buf);
}

static void test_proportional_mode(void) {
    void *buf = NULL;
    gishur_ctx *ctx = alloc_ctx_with_limits(gishur_limits_default(), &buf);

    gishur_decl decls[3];
    decls[0] = gishur_decl_default(gishur_id_make(1U), gishur_node_idx_invalid());
    decls[0].distribute = GISHUR_DISTRIBUTE_PROPORTIONAL;
    decls[0].width = gishur_size_fixed(400.0f);
    decls[0].height = gishur_size_fixed(60.0f);

    decls[1] = gishur_decl_default(gishur_id_make(2U), gishur_node_idx_make(0U));
    decls[1].width = gishur_size_grow_weighted(0.0f, 0.0f, 1.0f);
    decls[1].height = gishur_size_fixed(60.0f);

    decls[2] = gishur_decl_default(gishur_id_make(3U), gishur_node_idx_make(0U));
    decls[2].width = gishur_size_grow_weighted(0.0f, 0.0f, 3.0f);
    decls[2].height = gishur_size_fixed(60.0f);

    gishur_solve_config cfg = make_config(800.0f, 600.0f, gishur_rev_make(1U), NULL);
    gishur_frame frame = {0};
    CHECK(gishur_solve_decls(ctx, &cfg, decls, 3U, NULL, 0U, &frame) == GISHUR_OK);
    CHECK_NEAR(frame.boxes[1].width, 100.0f);
    CHECK_NEAR(frame.boxes[2].width, 300.0f);
    CHECK(frame.reasons[1].x == GISHUR_REASON_GROW_PROPORTIONAL);
    CHECK(frame.reasons[2].x == GISHUR_REASON_GROW_PROPORTIONAL);

    /* Horizontal proportional shrink with weights 1 and 3: [120, 120] in 160 => [100, 60]. */
    stub_text_host host = {0};
    gishur_solve_config tcfg = make_config(800.0f, 600.0f, gishur_rev_make(1U), &host);
    gishur_decl hshrink[3];
    hshrink[0] = gishur_decl_default(gishur_id_make(10U), gishur_node_idx_invalid());
    hshrink[0].axis = GISHUR_AXIS_HORIZONTAL;
    hshrink[0].distribute = GISHUR_DISTRIBUTE_PROPORTIONAL;
    hshrink[0].width = gishur_size_fixed(160.0f);
    hshrink[0].height = gishur_size_fit(0.0f, 0.0f);

    hshrink[1] = gishur_decl_default(gishur_id_make(11U), gishur_node_idx_make(0U));
    hshrink[1].width = gishur_size_fit(20.0f, 0.0f);
    hshrink[1].width.weight = 1.0f;
    hshrink[1].flags = GISHUR_DECL_HAS_TEXT;
    hshrink[1].text.utf8 = "123456789012";
    hshrink[1].text.len = 12U;

    hshrink[2] = gishur_decl_default(gishur_id_make(12U), gishur_node_idx_make(0U));
    hshrink[2].width = gishur_size_fit(20.0f, 0.0f);
    hshrink[2].width.weight = 3.0f;
    hshrink[2].flags = GISHUR_DECL_HAS_TEXT;
    hshrink[2].text.utf8 = "abcdefghijkl";
    hshrink[2].text.len = 12U;

    CHECK(gishur_solve_decls(ctx, &tcfg, hshrink, 3U, NULL, 0U, &frame) == GISHUR_OK);
    CHECK_NEAR(frame.boxes[1].width, 100.0f);
    CHECK_NEAR(frame.boxes[2].width, 60.0f);
    CHECK_NEAR(frame.boxes[2].x, 100.0f);
    CHECK(frame.reasons[1].x == GISHUR_REASON_SHRINK_PROPORTIONAL);
    CHECK(frame.reasons[2].x == GISHUR_REASON_SHRINK_PROPORTIONAL);

    /* Vertical axis GROW waterfill with gap and cross-axis centering. */
    gishur_decl vgrow[3];
    vgrow[0] = gishur_decl_default(gishur_id_make(20U), gishur_node_idx_invalid());
    vgrow[0].axis = GISHUR_AXIS_VERTICAL;
    vgrow[0].cross_align = GISHUR_ALIGN_CENTER;
    vgrow[0].width = gishur_size_fixed(200.0f);
    vgrow[0].height = gishur_size_fixed(210.0f);
    vgrow[0].gap = 10.0f;

    vgrow[1] = gishur_decl_default(gishur_id_make(21U), gishur_node_idx_make(0U));
    vgrow[1].width = gishur_size_fixed(80.0f);
    vgrow[1].height = gishur_size_grow(20.0f, 0.0f);

    vgrow[2] = gishur_decl_default(gishur_id_make(22U), gishur_node_idx_make(0U));
    vgrow[2].width = gishur_size_fixed(120.0f);
    vgrow[2].height = gishur_size_grow(60.0f, 0.0f);

    CHECK(gishur_solve_decls(ctx, &cfg, vgrow, 3U, NULL, 0U, &frame) == GISHUR_OK);
    CHECK_NEAR(frame.boxes[1].height, 100.0f);
    CHECK_NEAR(frame.boxes[2].height, 100.0f);
    CHECK_NEAR(frame.boxes[1].x, 60.0f);
    CHECK_NEAR(frame.boxes[2].x, 40.0f);
    CHECK_NEAR(frame.boxes[2].y, 110.0f);
    CHECK(frame.reasons[1].y == GISHUR_REASON_GROW_WATERFILL);
    CHECK(frame.reasons[2].y == GISHUR_REASON_GROW_WATERFILL);
    free(buf);
}

static void test_text_wrapping_cache_and_retained(void) {
    void *buf = NULL;
    gishur_limits lim = gishur_limits_default();
    lim.max_cache_entries = 16U;
    gishur_ctx *ctx = alloc_ctx_with_limits(lim, &buf);
    stub_text_host host = {0};

    gishur_decl decls[2];
    decls[0] = gishur_decl_default(gishur_id_make(100U), gishur_node_idx_invalid());
    decls[0].axis = GISHUR_AXIS_VERTICAL;
    decls[0].width = gishur_size_fixed(100.0f);
    decls[0].height = gishur_size_fit(0.0f, 0.0f);
    decls[0].padding = gishur_edges_all(10.0f);

    /* Inner width = 80 (8 chars/line); 20 chars => 3 lines (height 60). */
    decls[1] = gishur_decl_default(gishur_id_make(101U), gishur_node_idx_make(0U));
    decls[1].width = gishur_size_grow(0.0f, 0.0f);
    decls[1].height = gishur_size_fit(0.0f, 0.0f);
    decls[1].flags = GISHUR_DECL_HAS_TEXT;
    decls[1].text.utf8 = "abcdefghijklmnopqrst";
    decls[1].text.len = 20U;

    CHECK(gishur_retain_decls(ctx, decls, 2U, NULL, 0U) == GISHUR_OK);
    CHECK(gishur_retained_count(ctx) == 2U);

    gishur_solve_config cfg = make_config(400.0f, 400.0f, gishur_rev_make(1U), &host);
    gishur_frame f1 = {0};
    CHECK(gishur_solve_retained(ctx, &cfg, &f1) == GISHUR_OK);
    CHECK_NEAR(f1.boxes[1].width, 80.0f);
    CHECK_NEAR(f1.boxes[1].height, 60.0f);
    CHECK_NEAR(f1.boxes[0].height, 80.0f);
    CHECK(f1.reasons[1].y == GISHUR_REASON_FIT_TEXT);
    CHECK((f1.boxes[1].flags & GISHUR_BOX_HAS_TEXT) != 0U);

    gishur_paragraph_result pr = {0};
    CHECK(gishur_frame_find_paragraph(&f1, gishur_node_idx_make(1U), &pr));
    CHECK(pr.line_count == 3U);
    CHECK(pr.token.handle == (UINT64_C(101) ^ UINT64_C(0x55AA0000)));
    CHECK(pr.token.version > 0U);

    uint32_t calls_after_first = host.call_count;
    gishur_frame f2 = {0};
    CHECK(gishur_solve_retained(ctx, &cfg, &f2) == GISHUR_OK);
    CHECK(host.call_count == calls_after_first);
    gishur_cache_stats st = gishur_cache_stats_of(gishur_ctx_cache(ctx));
    CHECK(st.hits >= 2U);

    /* Evict entire geometry cache: pinned declarations remain recomputable identically. */
    gishur_cache_clear(ctx);
    CHECK(gishur_cache_stats_of(gishur_ctx_cache(ctx)).entries == 0U);
    gishur_frame f3 = {0};
    CHECK(gishur_solve_retained(ctx, &cfg, &f3) == GISHUR_OK);
    CHECK(host.call_count > calls_after_first);
    CHECK_NEAR(f3.boxes[1].width, f1.boxes[1].width);
    CHECK_NEAR(f3.boxes[1].height, f1.boxes[1].height);

    /* Environment revision change invalidates cached text metrics. */
    uint32_t calls_before_env = host.call_count;
    cfg.env_rev = gishur_rev_make(2U);
    CHECK(gishur_solve_retained(ctx, &cfg, &f3) == GISHUR_OK);
    CHECK(host.call_count > calls_before_env);

    /* Malformed UTF-8 rejected at boundary. */
    decls[1].text.utf8 = "bad\xED\xA0\x80";
    decls[1].text.len = 6U;
    CHECK(gishur_solve_decls(ctx, &cfg, decls, 2U, NULL, 0U, &f3) == GISHUR_ERR_INVALID_ARG);
    free(buf);
}

static void test_cache_collision_key_equality(void) {
    void *buf = NULL;
    gishur_limits lim = gishur_limits_default();
    lim.max_cache_entries = 1U;
    gishur_ctx *ctx = alloc_ctx_with_limits(lim, &buf);
    stub_text_host host = {0};

    gishur_decl decls[3];
    decls[0] = gishur_decl_default(gishur_id_make(1U), gishur_node_idx_invalid());
    decls[0].width = gishur_size_fixed(400.0f);
    decls[0].height = gishur_size_fixed(200.0f);

    decls[1] = gishur_decl_default(gishur_id_make(2U), gishur_node_idx_make(0U));
    decls[1].flags = GISHUR_DECL_HAS_TEXT;
    decls[1].text.utf8 = "short";
    decls[1].text.len = 5U;

    decls[2] = gishur_decl_default(gishur_id_make(3U), gishur_node_idx_make(0U));
    decls[2].flags = GISHUR_DECL_HAS_TEXT;
    decls[2].text.utf8 = "much_longer_text";
    decls[2].text.len = 16U;

    gishur_solve_config cfg = make_config(400.0f, 200.0f, gishur_rev_make(1U), &host);
    gishur_frame frame = {0};
    CHECK(gishur_solve_decls(ctx, &cfg, decls, 3U, NULL, 0U, &frame) == GISHUR_OK);
    CHECK_NEAR(frame.boxes[1].width, 50.0f);
    CHECK_NEAR(frame.boxes[2].width, 160.0f);
    gishur_cache_stats st = gishur_cache_stats_of(gishur_ctx_cache(ctx));
    CHECK(st.evictions > 0U);
    free(buf);
}

static void test_atomic_publication_and_limits(void) {
    void *buf = NULL;
    gishur_limits lim = {
        .max_nodes = 4U,
        .max_attachments = 2U,
        .max_depth = 3U,
        .max_evals = 64U,
        .max_text_calls = 1U,
        .max_cache_entries = 4U,
    };
    gishur_ctx *ctx = alloc_ctx_with_limits(lim, &buf);
    stub_text_host host = {0};
    gishur_solve_config cfg = make_config(400.0f, 300.0f, gishur_rev_make(1U), &host);

    /* Commit baseline frame via incremental builder. */
    CHECK(gishur_frame_begin(ctx, &cfg) == GISHUR_OK);
    gishur_decl root = gishur_decl_default(gishur_id_make(50U), gishur_node_idx_invalid());
    root.width = gishur_size_fixed(200.0f);
    root.height = gishur_size_fixed(100.0f);
    gishur_node_idx root_idx = gishur_node_idx_invalid();
    CHECK(gishur_node_push(ctx, &root, &root_idx) == GISHUR_OK);

    gishur_decl child = gishur_decl_default(gishur_id_make(51U), root_idx);
    child.width = gishur_size_fixed(75.0f);
    child.height = gishur_size_fixed(40.0f);
    gishur_node_idx child_idx = gishur_node_idx_invalid();
    CHECK(gishur_node_push(ctx, &child, &child_idx) == GISHUR_OK);

    gishur_frame baseline = {0};
    CHECK(gishur_frame_commit(ctx, &baseline) == GISHUR_OK);
    CHECK(baseline.sequence == 1U);
    CHECK(baseline.node_count == 2U);

    /* 1. Node capacity exhaustion mid-build leaves baseline intact. */
    CHECK(gishur_frame_begin(ctx, &cfg) == GISHUR_OK);
    for (uint32_t i = 0U; i < 4U; i++) {
        gishur_decl d = gishur_decl_default(gishur_id_make(100U + i), gishur_node_idx_invalid());
        gishur_node_idx idx = gishur_node_idx_invalid();
        CHECK(gishur_node_push(ctx, &d, &idx) == GISHUR_OK);
    }
    gishur_node_idx overflow_idx = gishur_node_idx_make(77U);
    CHECK(gishur_node_push(ctx, &root, &overflow_idx) == GISHUR_ERR_NO_CAPACITY);
    CHECK(overflow_idx.value == 77U);
    gishur_frame_abort(ctx);

    gishur_frame cur = gishur_committed_frame(ctx);
    CHECK(cur.sequence == 1U && cur.node_count == 2U && cur.ids[1].value == 51U);
    CHECK_NEAR(cur.boxes[1].width, 75.0f);

    /* 2. Depth limit failure (depth 4 > max_depth 3). */
    gishur_decl deep[4];
    for (uint32_t i = 0U; i < 4U; i++) {
        deep[i] = gishur_decl_default(gishur_id_make(200U + i),
                                      (i == 0U) ? gishur_node_idx_invalid() : gishur_node_idx_make(i - 1U));
    }
    gishur_frame untouched = baseline;
    CHECK(gishur_solve_decls(ctx, &cfg, deep, 4U, NULL, 0U, &untouched) == GISHUR_ERR_DEPTH_LIMIT);
    CHECK(untouched.sequence == 1U);
    CHECK(gishur_committed_frame(ctx).sequence == 1U);

    /* 3. Parent cycle failure. */
    gishur_decl cyc[2];
    cyc[0] = gishur_decl_default(gishur_id_make(300U), gishur_node_idx_make(1U));
    cyc[1] = gishur_decl_default(gishur_id_make(301U), gishur_node_idx_make(0U));
    CHECK(gishur_solve_decls(ctx, &cfg, cyc, 2U, NULL, 0U, &untouched) == GISHUR_ERR_CYCLE);
    CHECK(gishur_committed_frame(ctx).sequence == 1U);

    /* 4. Anchor cycle failure. */
    gishur_decl acyc[2];
    acyc[0] = gishur_decl_default(gishur_id_make(310U), gishur_node_idx_invalid());
    acyc[0].attach = gishur_attach_idx_make(0U);
    acyc[1] = gishur_decl_default(gishur_id_make(311U), gishur_node_idx_make(0U));
    acyc[1].attach = gishur_attach_idx_make(1U);
    gishur_attach atts[2] = {
        {.kind = GISHUR_ATTACH_POPOVER, .topology = gishur_topology_empty()},
        {.kind = GISHUR_ATTACH_POPOVER, .topology = gishur_topology_empty()},
    };
    atts[0].topology.anchor_target = gishur_node_idx_make(1U);
    atts[1].topology.anchor_target = gishur_node_idx_make(0U);
    CHECK(gishur_solve_decls(ctx, &cfg, acyc, 2U, atts, 2U, &untouched) == GISHUR_ERR_CYCLE);
    CHECK(gishur_committed_frame(ctx).sequence == 1U);

    /* 5. Text callback budget exhaustion (max_text_calls = 1). */
    gishur_decl tnodes[3];
    tnodes[0] = gishur_decl_default(gishur_id_make(400U), gishur_node_idx_invalid());
    tnodes[0].width = gishur_size_fixed(200.0f);
    tnodes[0].height = gishur_size_fixed(100.0f);
    for (uint32_t i = 1U; i <= 2U; i++) {
        tnodes[i] = gishur_decl_default(gishur_id_make(400U + i), gishur_node_idx_make(0U));
        tnodes[i].flags = GISHUR_DECL_HAS_TEXT;
        tnodes[i].text.utf8 = "hello";
        tnodes[i].text.len = 5U;
    }
    CHECK(gishur_solve_decls(ctx, &cfg, tnodes, 3U, NULL, 0U, &untouched) == GISHUR_ERR_BUDGET_EXCEEDED);
    CHECK(gishur_committed_frame(ctx).sequence == 1U);
    CHECK_NEAR(gishur_committed_frame(ctx).boxes[1].width, 75.0f);

    /* 6. Disabled mode flag, NaN viewport, and invalid parent rejected without disturbing baseline. */
    gishur_solve_config bad_mode = cfg;
    bad_mode.mode_flags = 0U;
    CHECK(gishur_solve_decls(ctx, &bad_mode, &root, 1U, NULL, 0U, &untouched) == GISHUR_ERR_INVALID_ARG);
    CHECK(gishur_committed_frame(ctx).sequence == 1U);

    gishur_solve_config nan_cfg = cfg;
    nan_cfg.viewport_width = NAN;
    CHECK(gishur_solve_decls(ctx, &nan_cfg, &root, 1U, NULL, 0U, &untouched) == GISHUR_ERR_INVALID_ARG);
    CHECK(gishur_committed_frame(ctx).sequence == 1U);

    gishur_decl bad_parent = gishur_decl_default(gishur_id_make(500U), gishur_node_idx_make(99U));
    CHECK(gishur_solve_decls(ctx, &cfg, &bad_parent, 1U, NULL, 0U, &untouched) == GISHUR_ERR_INVALID_TREE);
    CHECK(gishur_committed_frame(ctx).sequence == 1U);

    /* 7. Attachment capacity exhaustion mid-build leaves baseline intact. */
    CHECK(gishur_frame_begin(ctx, &cfg) == GISHUR_OK);
    gishur_attach att = {.kind = GISHUR_ATTACH_CLIP_SCROLL, .topology = gishur_topology_empty()};
    gishur_attach_idx aidx = gishur_attach_idx_invalid();
    CHECK(gishur_attach_push(ctx, &att, &aidx) == GISHUR_OK);
    CHECK(gishur_attach_push(ctx, &att, &aidx) == GISHUR_OK);
    CHECK(gishur_attach_push(ctx, &att, &aidx) == GISHUR_ERR_NO_CAPACITY);
    gishur_frame_abort(ctx);
    CHECK(gishur_committed_frame(ctx).sequence == 1U);
    free(buf);

    /* 8. Eval budget exhaustion triggers GISHUR_ERR_BUDGET_EXCEEDED. */
    gishur_limits tiny_eval = lim;
    tiny_eval.max_evals = 2U;
    void *ebuf = NULL;
    gishur_ctx *ectx = alloc_ctx_with_limits(tiny_eval, &ebuf);
    CHECK(gishur_solve_decls(ectx, &cfg, &root, 1U, NULL, 0U, &untouched) == GISHUR_ERR_BUDGET_EXCEEDED);
    CHECK(gishur_committed_frame(ectx).sequence == 0U);
    free(ebuf);
}

static void test_scroll_and_popover_topology(void) {
    void *buf = NULL;
    gishur_ctx *ctx = alloc_ctx_with_limits(gishur_limits_default(), &buf);

    gishur_attach atts[2];
    atts[0] = (gishur_attach){
        .kind = GISHUR_ATTACH_CLIP_SCROLL,
        .topology = gishur_topology_empty(),
        .data.scroll = {.scroll_x = 10.0f, .scroll_y = 25.0f},
    };
    atts[1] = (gishur_attach){
        .kind = GISHUR_ATTACH_POPOVER,
        .topology = gishur_topology_empty(),
        .data.popover = {.offset_x = 5.0f, .offset_y = 10.0f},
    };
    atts[1].topology.anchor_target = gishur_node_idx_make(2U);
    atts[1].topology.collision_boundary = gishur_node_idx_make(0U);

    gishur_decl decls[4];
    decls[0] = gishur_decl_default(gishur_id_make(1U), gishur_node_idx_invalid());
    decls[0].width = gishur_size_fixed(200.0f);
    decls[0].height = gishur_size_fixed(200.0f);

    decls[1] = gishur_decl_default(gishur_id_make(2U), gishur_node_idx_make(0U));
    decls[1].axis = GISHUR_AXIS_VERTICAL;
    decls[1].width = gishur_size_fixed(150.0f);
    decls[1].height = gishur_size_fixed(150.0f);
    decls[1].padding = gishur_edges_make(20.0f, 0.0f, 40.0f, 0.0f);
    decls[1].attach = gishur_attach_idx_make(0U);

    decls[2] = gishur_decl_default(gishur_id_make(3U), gishur_node_idx_make(1U));
    decls[2].width = gishur_size_fixed(60.0f);
    decls[2].height = gishur_size_fixed(30.0f);

    decls[3] = gishur_decl_default(gishur_id_make(4U), gishur_node_idx_make(1U));
    decls[3].width = gishur_size_fixed(80.0f);
    decls[3].height = gishur_size_fixed(40.0f);
    decls[3].attach = gishur_attach_idx_make(1U);

    gishur_solve_config cfg = make_config(200.0f, 200.0f, gishur_rev_make(1U), NULL);
    gishur_frame frame = {0};
    CHECK(gishur_solve_decls(ctx, &cfg, decls, 4U, atts, 2U, &frame) == GISHUR_OK);

    /* Button at (20 - 10, 40 - 25) = (10, 15). Popover at button + (5, 10) = (15, 25). */
    CHECK_NEAR(frame.boxes[2].x, 10.0f);
    CHECK_NEAR(frame.boxes[2].y, 15.0f);
    CHECK_NEAR(frame.boxes[3].x, 15.0f);
    CHECK_NEAR(frame.boxes[3].y, 25.0f);
    CHECK((frame.boxes[1].flags & GISHUR_BOX_CLIPPED) != 0U);
    CHECK((frame.boxes[3].flags & GISHUR_BOX_HAS_ATTACH) != 0U);
    CHECK_NEAR(frame.attachments[0].data.scroll.content_width, 60.0f);
    CHECK_NEAR(frame.attachments[0].data.scroll.content_height, 30.0f);

    /* Offset pushing past collision boundary clamps popover inside root [0..120, 0..160]. */
    atts[1].data.popover.offset_x = 300.0f;
    atts[1].data.popover.offset_y = 300.0f;
    CHECK(gishur_solve_decls(ctx, &cfg, decls, 4U, atts, 2U, &frame) == GISHUR_OK);
    CHECK_NEAR(frame.boxes[3].x, 120.0f);
    CHECK_NEAR(frame.boxes[3].y, 160.0f);
    free(buf);
}

static void test_reposition_scrolls(void) {
    void *buf = NULL;
    void *ref_buf = NULL;
    gishur_ctx *ctx = alloc_ctx_with_limits(gishur_limits_default(), &buf);
    gishur_ctx *ref = alloc_ctx_with_limits(gishur_limits_default(), &ref_buf);
    stub_text_host host = {0};
    stub_text_host ref_host = {0};

    /* Calling reposition before any committed frame fails with GISHUR_ERR_STATE. */
    gishur_frame untouched = {.sequence = 99U};
    CHECK(gishur_reposition_scrolls(ctx, NULL, 0U, &untouched) == GISHUR_ERR_STATE);
    CHECK(untouched.sequence == 99U);

    gishur_attach atts[4];
    atts[0] = (gishur_attach){
        .kind = GISHUR_ATTACH_CLIP_SCROLL,
        .flags = GISHUR_SCROLL_CLIP_X | GISHUR_SCROLL_CLIP_Y,
        .topology = gishur_topology_empty(),
        .data.scroll = {.scroll_x = 12.0f, .scroll_y = 18.0f},
    };
    atts[1] = (gishur_attach){
        .kind = GISHUR_ATTACH_CLIP_SCROLL,
        .flags = GISHUR_SCROLL_CLIP_Y,
        .topology = gishur_topology_empty(),
        .data.scroll = {.scroll_x = 99.0f, .scroll_y = 24.0f},
    };
    atts[2] = (gishur_attach){
        .kind = GISHUR_ATTACH_POPOVER,
        .topology = gishur_topology_empty(),
        .data.popover =
            {
                .offset_x = 6.0f,
                .offset_y = -4.0f,
                .expand_x = 5.0f,
                .expand_y = 3.0f,
                .element_point = GISHUR_ANCHOR_CENTER_TOP,
                .target_point = GISHUR_ANCHOR_RIGHT_BOTTOM,
            },
    };
    atts[2].topology.anchor_target = gishur_node_idx_make(3U);
    atts[2].topology.collision_boundary = gishur_node_idx_make(0U);
    atts[3] = (gishur_attach){
        .kind = GISHUR_ATTACH_POPOVER,
        .topology = gishur_topology_empty(),
        .data.popover =
            {
                .offset_x = 4.0f,
                .offset_y = 8.0f,
                .expand_x = -2.0f,
                .expand_y = 2.0f,
                .element_point = GISHUR_ANCHOR_LEFT_TOP,
                .target_point = GISHUR_ANCHOR_LEFT_BOTTOM,
            },
    };
    atts[3].topology.anchor_target = gishur_node_idx_make(4U);

    gishur_decl decls[6];
    decls[0] = gishur_decl_default(gishur_id_make(1U), gishur_node_idx_invalid());
    decls[0].width = gishur_size_fixed(320.0f);
    decls[0].height = gishur_size_fixed(240.0f);

    decls[1] = gishur_decl_default(gishur_id_make(2U), gishur_node_idx_make(0U));
    decls[1].axis = GISHUR_AXIS_VERTICAL;
    decls[1].width = gishur_size_fixed(260.0f);
    decls[1].height = gishur_size_fixed(200.0f);
    decls[1].padding = gishur_edges_make(10.0f, 8.0f, 14.0f, 6.0f);
    decls[1].attach = gishur_attach_idx_make(0U);

    decls[2] = gishur_decl_default(gishur_id_make(3U), gishur_node_idx_make(1U));
    decls[2].axis = GISHUR_AXIS_VERTICAL;
    decls[2].width = gishur_size_fixed(200.0f);
    decls[2].height = gishur_size_fixed(140.0f);
    decls[2].padding = gishur_edges_all(6.0f);
    decls[2].attach = gishur_attach_idx_make(1U);

    decls[3] = gishur_decl_default(gishur_id_make(4U), gishur_node_idx_make(2U));
    decls[3].width = gishur_size_fit(0.0f, 0.0f);
    decls[3].height = gishur_size_fit(0.0f, 0.0f);
    decls[3].flags = GISHUR_DECL_HAS_TEXT;
    decls[3].text.utf8 = "anchor-item";
    decls[3].text.len = 11U;

    decls[4] = gishur_decl_default(gishur_id_make(5U), gishur_node_idx_make(0U));
    decls[4].width = gishur_size_fixed(90.0f);
    decls[4].height = gishur_size_fixed(36.0f);
    decls[4].attach = gishur_attach_idx_make(2U);

    decls[5] = gishur_decl_default(gishur_id_make(6U), gishur_node_idx_make(0U));
    decls[5].width = gishur_size_fixed(50.0f);
    decls[5].height = gishur_size_fixed(22.0f);
    decls[5].attach = gishur_attach_idx_make(3U);

    gishur_solve_config cfg = make_config(320.0f, 240.0f, gishur_rev_make(1U), &host);
    cfg.mode_flags = GISHUR_MODE_CORE | GISHUR_MODE_POPOVER;
    gishur_solve_config ref_cfg = make_config(320.0f, 240.0f, gishur_rev_make(1U), &ref_host);
    ref_cfg.mode_flags = cfg.mode_flags;

    gishur_frame fast = {0};
    gishur_frame full = {0};
    CHECK(gishur_solve_decls(ctx, &cfg, decls, 6U, atts, 4U, &fast) == GISHUR_OK);
    CHECK(fast.sequence == 1U);
    CHECK(host.call_count > 0U);

    /* Chained reposition updates must trigger zero text callbacks and match full solve bit-for-bit. */
    uint32_t calls_before = host.call_count;
    gishur_scroll_update u1[2] = {
        {.id = gishur_id_make(2U), .offset_x = 35.5f, .offset_y = -10.25f},
        {.id = gishur_id_make(3U), .offset_x = 77.0f, .offset_y = 61.75f},
    };
    CHECK(gishur_reposition_scrolls(ctx, u1, 2U, &fast) == GISHUR_OK);
    CHECK(host.call_count == calls_before);
    CHECK(fast.sequence == 2U);

    atts[0].data.scroll.scroll_x = 35.5f;
    atts[0].data.scroll.scroll_y = -10.25f;
    atts[1].data.scroll.scroll_x = 77.0f;
    atts[1].data.scroll.scroll_y = 61.75f;
    CHECK(gishur_solve_decls(ref, &ref_cfg, decls, 6U, atts, 4U, &full) == GISHUR_OK);
    for (uint32_t i = 0U; i < 6U; i++) {
        CHECK(fast.boxes[i].x == full.boxes[i].x);
        CHECK(fast.boxes[i].y == full.boxes[i].y);
        CHECK(fast.boxes[i].width == full.boxes[i].width);
        CHECK(fast.boxes[i].height == full.boxes[i].height);
        CHECK(fast.boxes[i].flags == full.boxes[i].flags);
    }

    /* Second chained update modifies only outer container; inner preserves 61.75f. */
    gishur_scroll_update u2 = {.id = gishur_id_make(2U), .offset_x = 0.0f, .offset_y = 140.0f};
    CHECK(gishur_reposition_scrolls(ctx, &u2, 1U, &fast) == GISHUR_OK);
    CHECK(host.call_count == calls_before);
    CHECK(fast.sequence == 3U);

    atts[0].data.scroll.scroll_x = 0.0f;
    atts[0].data.scroll.scroll_y = 140.0f;
    CHECK(gishur_solve_decls(ref, &ref_cfg, decls, 6U, atts, 4U, &full) == GISHUR_OK);
    for (uint32_t i = 0U; i < 6U; i++) {
        CHECK(fast.boxes[i].x == full.boxes[i].x);
        CHECK(fast.boxes[i].y == full.boxes[i].y);
        CHECK(fast.boxes[i].width == full.boxes[i].width);
        CHECK(fast.boxes[i].height == full.boxes[i].height);
    }

    /* Errors preserve committed frame sequence 3 atomically. */
    gishur_scroll_update bad_nan[2] = {
        {.id = gishur_id_make(2U), .offset_x = 1.0f, .offset_y = 2.0f},
        {.id = gishur_id_make(3U), .offset_x = NAN, .offset_y = 0.0f},
    };
    untouched = fast;
    CHECK(gishur_reposition_scrolls(ctx, bad_nan, 2U, &untouched) == GISHUR_ERR_INVALID_ARG);
    CHECK(untouched.sequence == 3U);
    CHECK(gishur_committed_frame(ctx).sequence == 3U);
    CHECK(gishur_committed_frame(ctx).attachments[0].data.scroll.scroll_y == 140.0f);

    gishur_scroll_update bad_id = {.id = gishur_id_make(999U), .offset_x = 1.0f, .offset_y = 2.0f};
    CHECK(gishur_reposition_scrolls(ctx, &bad_id, 1U, &untouched) == GISHUR_ERR_INVALID_ARG);
    gishur_scroll_update non_scroll = {.id = gishur_id_make(4U), .offset_x = 1.0f, .offset_y = 2.0f};
    CHECK(gishur_reposition_scrolls(ctx, &non_scroll, 1U, &untouched) == GISHUR_ERR_INVALID_ARG);
    CHECK(gishur_reposition_scrolls(ctx, NULL, 1U, &untouched) == GISHUR_ERR_INVALID_ARG);
    CHECK(gishur_reposition_scrolls(NULL, NULL, 0U, &untouched) == GISHUR_ERR_INVALID_ARG);

    CHECK(gishur_frame_begin(ctx, &cfg) == GISHUR_OK);
    CHECK(gishur_reposition_scrolls(ctx, &u2, 1U, &untouched) == GISHUR_ERR_STATE);
    gishur_frame_abort(ctx);
    CHECK(gishur_committed_frame(ctx).sequence == 3U);

    /* Non-finite scroll offset rejected consistently by gishur_solve_decls. */
    atts[0].data.scroll.scroll_x = INFINITY;
    CHECK(gishur_solve_decls(ctx, &cfg, decls, 6U, atts, 4U, &untouched) == GISHUR_ERR_INVALID_ARG);
    CHECK(gishur_committed_frame(ctx).sequence == 3U);

    /* Failed full solve after reposition must preserve committed topology, paragraphs, and positions. */
    atts[0].data.scroll.scroll_x = 0.0f;
    gishur_paragraph_result before_pr = {0};
    gishur_frame cur_before = gishur_committed_frame(ctx);
    CHECK(gishur_frame_find_paragraph(&cur_before, gishur_node_idx_make(3U), &before_pr));

    gishur_solve_config fail_cfg = cfg;
    fail_cfg.env_rev = gishur_rev_make(99U);
    host.fail_next = true;
    CHECK(gishur_solve_decls(ctx, &fail_cfg, decls, 6U, atts, 4U, &untouched) == GISHUR_ERR_TEXT_MEASURE);
    gishur_frame cur_after = gishur_committed_frame(ctx);
    CHECK(cur_after.sequence == 3U);
    CHECK(cur_after.boxes == cur_before.boxes);
    CHECK(cur_after.paragraphs == cur_before.paragraphs);
    CHECK(cur_after.attachments[0].data.scroll.scroll_y == 140.0f);
    gishur_paragraph_result after_pr = {0};
    CHECK(gishur_frame_find_paragraph(&cur_after, gishur_node_idx_make(3U), &after_pr));
    CHECK(after_pr.token.handle == before_pr.token.handle);
    CHECK(after_pr.width == before_pr.width);

    free(ref_buf);
    free(buf);
}

static void test_popover_anchor_sizing_and_fit_lock(void) {
    void *buf = NULL;
    gishur_ctx *ctx = alloc_ctx_with_limits(gishur_limits_default(), &buf);

    gishur_attach atts[6];
    /* 0: Explicit anchor_target GROW x GROW. */
    atts[0] = (gishur_attach){
        .kind = GISHUR_ATTACH_POPOVER,
        .topology = gishur_topology_empty(),
    };
    atts[0].topology.anchor_target = gishur_node_idx_make(1U);
    /* 1: Implicit parent anchor GROW x GROW. */
    atts[1] = (gishur_attach){
        .kind = GISHUR_ATTACH_POPOVER,
        .topology = gishur_topology_empty(),
    };
    /* 2: Anchor-relative PERCENT x PERCENT. */
    atts[2] = (gishur_attach){
        .kind = GISHUR_ATTACH_POPOVER,
        .topology = gishur_topology_empty(),
    };
    atts[2].topology.anchor_target = gishur_node_idx_make(1U);
    /* 3: Viewport-anchored GROW x GROW control. */
    atts[3] = (gishur_attach){
        .kind = GISHUR_ATTACH_POPOVER,
        .topology = gishur_topology_empty(),
        .data.popover = {.placement_flags = GISHUR_POPOVER_ANCHOR_VIEWPORT},
    };
    /* 4: Anchor-relative FIT x FIT menu wider and taller than 90x30 anchor button. */
    atts[4] = (gishur_attach){
        .kind = GISHUR_ATTACH_POPOVER,
        .topology = gishur_topology_empty(),
        .data.popover = {.offset_y = 34.0f},
    };
    atts[4].topology.anchor_target = gishur_node_idx_make(6U);
    /* 5: Out-of-BFS-order anchor (depth-2 popover anchored to depth-3 node). */
    atts[5] = (gishur_attach){
        .kind = GISHUR_ATTACH_POPOVER,
        .topology = gishur_topology_empty(),
    };
    atts[5].topology.anchor_target = gishur_node_idx_make(11U);

    gishur_decl decls[13];
    decls[0] = gishur_decl_default(gishur_id_make(1U), gishur_node_idx_invalid());
    decls[0].width = gishur_size_fixed(640.0f);
    decls[0].height = gishur_size_fixed(480.0f);

    decls[1] = gishur_decl_default(gishur_id_make(2U), gishur_node_idx_make(0U));
    decls[1].width = gishur_size_fixed(120.0f);
    decls[1].height = gishur_size_fixed(36.0f);

    decls[2] = gishur_decl_default(gishur_id_make(3U), gishur_node_idx_make(1U));
    decls[2].width = gishur_size_grow(0.0f, 0.0f);
    decls[2].height = gishur_size_grow(0.0f, 0.0f);
    decls[2].attach = gishur_attach_idx_make(0U);

    decls[3] = gishur_decl_default(gishur_id_make(4U), gishur_node_idx_make(1U));
    decls[3].width = gishur_size_grow(0.0f, 0.0f);
    decls[3].height = gishur_size_grow(0.0f, 0.0f);
    decls[3].attach = gishur_attach_idx_make(1U);

    decls[4] = gishur_decl_default(gishur_id_make(5U), gishur_node_idx_make(1U));
    decls[4].width = gishur_size_percent(0.5f, 0.0f, 0.0f);
    decls[4].height = gishur_size_percent(0.25f, 0.0f, 0.0f);
    decls[4].attach = gishur_attach_idx_make(2U);

    decls[5] = gishur_decl_default(gishur_id_make(6U), gishur_node_idx_make(1U));
    decls[5].width = gishur_size_grow(0.0f, 0.0f);
    decls[5].height = gishur_size_grow(0.0f, 0.0f);
    decls[5].attach = gishur_attach_idx_make(3U);

    decls[6] = gishur_decl_default(gishur_id_make(7U), gishur_node_idx_make(0U));
    decls[6].width = gishur_size_fixed(90.0f);
    decls[6].height = gishur_size_fixed(30.0f);

    decls[7] = gishur_decl_default(gishur_id_make(8U), gishur_node_idx_make(6U));
    decls[7].axis = GISHUR_AXIS_VERTICAL;
    decls[7].width = gishur_size_fit(0.0f, 0.0f);
    decls[7].height = gishur_size_fit(0.0f, 0.0f);
    decls[7].padding = gishur_edges_xy(10.0f, 8.0f);
    decls[7].gap = 6.0f;
    decls[7].attach = gishur_attach_idx_make(4U);

    decls[8] = gishur_decl_default(gishur_id_make(9U), gishur_node_idx_make(7U));
    decls[8].width = gishur_size_fixed(220.0f);
    decls[8].height = gishur_size_fixed(28.0f);

    decls[9] = gishur_decl_default(gishur_id_make(10U), gishur_node_idx_make(7U));
    decls[9].width = gishur_size_fixed(220.0f);
    decls[9].height = gishur_size_fixed(28.0f);

    /* Depth-2 container holding depth-3 GROW anchor (180x44), plus depth-2 popover anchored to it. */
    decls[10] = gishur_decl_default(gishur_id_make(11U), gishur_node_idx_make(0U));
    decls[10].width = gishur_size_fixed(180.0f);
    decls[10].height = gishur_size_fixed(44.0f);

    decls[11] = gishur_decl_default(gishur_id_make(12U), gishur_node_idx_make(10U));
    decls[11].width = gishur_size_grow(0.0f, 0.0f);
    decls[11].height = gishur_size_grow(0.0f, 0.0f);

    decls[12] = gishur_decl_default(gishur_id_make(13U), gishur_node_idx_make(0U));
    decls[12].width = gishur_size_grow(0.0f, 0.0f);
    decls[12].height = gishur_size_grow(0.0f, 0.0f);
    decls[12].attach = gishur_attach_idx_make(5U);

    gishur_solve_config cfg = make_config(640.0f, 480.0f, gishur_rev_make(1U), NULL);
    cfg.mode_flags = GISHUR_MODE_CORE | GISHUR_MODE_POPOVER;
    gishur_frame frame = {0};
    CHECK(gishur_solve_decls(ctx, &cfg, decls, 13U, atts, 6U, &frame) == GISHUR_OK);

    CHECK_NEAR(frame.boxes[2].width, 120.0f);
    CHECK_NEAR(frame.boxes[2].height, 36.0f);
    CHECK_NEAR(frame.boxes[3].width, 120.0f);
    CHECK_NEAR(frame.boxes[3].height, 36.0f);
    CHECK_NEAR(frame.boxes[4].width, 60.0f);
    CHECK_NEAR(frame.boxes[4].height, 9.0f);
    CHECK_NEAR(frame.boxes[5].width, 640.0f);
    CHECK_NEAR(frame.boxes[5].height, 480.0f);
    /* Anchor-relative FIT x FIT menu retains natural 240x78 size instead of shrinking to 90x30 button. */
    CHECK_NEAR(frame.boxes[7].width, 240.0f);
    CHECK_NEAR(frame.boxes[7].height, 78.0f);
    /* Out-of-BFS-order anchor resolves to depth-3 anchor's finalized 180x44 size. */
    CHECK_NEAR(frame.boxes[12].width, 180.0f);
    CHECK_NEAR(frame.boxes[12].height, 44.0f);

    free(buf);
}

static void test_scroll_clip_reach_and_cross_axis(void) {
    void *buf = NULL;
    gishur_ctx *ctx = alloc_ctx_with_limits(gishur_limits_default(), &buf);
    gishur_solve_config cfg = make_config(640.0f, 480.0f, gishur_rev_make(1U), NULL);
    gishur_frame frame = {0};

    /* ClipY vertical scroll container preserves full main-axis reach for YIELD children. */
    gishur_attach clip_y = {
        .kind = GISHUR_ATTACH_CLIP_SCROLL,
        .flags = GISHUR_SCROLL_CLIP_Y,
        .topology = gishur_topology_empty(),
    };
    gishur_decl g2[11];
    g2[0] = gishur_decl_default(gishur_id_make(1U), gishur_node_idx_invalid());
    g2[0].axis = GISHUR_AXIS_VERTICAL;
    g2[0].width = gishur_size_fixed(300.0f);
    g2[0].height = gishur_size_fixed(100.0f);
    g2[0].attach = gishur_attach_idx_make(0U);
    for (uint32_t i = 0U; i < 5U; i++) {
        uint32_t item = 1U + i * 2U;
        uint32_t leaf = item + 1U;
        g2[item] = gishur_decl_default(gishur_id_make((uint64_t)item + 1U), gishur_node_idx_make(0U));
        g2[item].axis = GISHUR_AXIS_VERTICAL;
        g2[item].width = gishur_size_grow(0.0f, 0.0f);
        g2[item].height = gishur_size_grow(0.0f, 0.0f);
        g2[item].flags = GISHUR_DECL_MIN_ZERO_Y;
        g2[leaf] = gishur_decl_default(gishur_id_make((uint64_t)leaf + 1U), gishur_node_idx_make(item));
        g2[leaf].width = gishur_size_fixed(260.0f);
        g2[leaf].height = gishur_size_fixed(50.0f);
    }

    CHECK(gishur_solve_decls(ctx, &cfg, g2, 11U, &clip_y, 1U, &frame) == GISHUR_OK);
    CHECK_NEAR(frame.attachments[0].data.scroll.content_height, 250.0f);
    CHECK((frame.boxes[0].flags & GISHUR_BOX_OVERFLOW_Y) != 0U);
    for (uint32_t i = 0U; i < 5U; i++) {
        uint32_t item = 1U + i * 2U;
        CHECK_NEAR(frame.boxes[item].height, 50.0f);
        CHECK_NEAR(frame.boxes[item].y, (float)i * 50.0f);
    }

    /* Non-clipping control: removing scroll attach compresses YIELD items to fit 100px (20px each). */
    g2[0].attach = gishur_attach_idx_invalid();
    CHECK(gishur_solve_decls(ctx, &cfg, g2, 11U, NULL, 0U, &frame) == GISHUR_OK);
    for (uint32_t i = 0U; i < 5U; i++) {
        CHECK_NEAR(frame.boxes[1U + i * 2U].height, 20.0f);
    }

    /* ClipY horizontal container preserves tall cross-axis YIELD child reach (140 > 80) and grows siblings. */
    gishur_decl g3[5];
    g3[0] = gishur_decl_default(gishur_id_make(20U), gishur_node_idx_invalid());
    g3[0].axis = GISHUR_AXIS_HORIZONTAL;
    g3[0].width = gishur_size_fixed(200.0f);
    g3[0].height = gishur_size_fixed(80.0f);
    g3[0].attach = gishur_attach_idx_make(0U);

    g3[1] = gishur_decl_default(gishur_id_make(21U), gishur_node_idx_make(0U));
    g3[1].axis = GISHUR_AXIS_VERTICAL;
    g3[1].width = gishur_size_fixed(100.0f);
    g3[1].height = gishur_size_grow(0.0f, 0.0f);
    g3[1].flags = GISHUR_DECL_MIN_ZERO_Y;

    g3[2] = gishur_decl_default(gishur_id_make(22U), gishur_node_idx_make(1U));
    g3[2].width = gishur_size_fixed(100.0f);
    g3[2].height = gishur_size_fixed(140.0f);

    g3[3] = gishur_decl_default(gishur_id_make(23U), gishur_node_idx_make(0U));
    g3[3].width = gishur_size_fixed(60.0f);
    g3[3].height = gishur_size_grow(0.0f, 0.0f);

    g3[4] = gishur_decl_default(gishur_id_make(24U), gishur_node_idx_make(3U));
    g3[4].width = gishur_size_fixed(60.0f);
    g3[4].height = gishur_size_fixed(30.0f);

    CHECK(gishur_solve_decls(ctx, &cfg, g3, 5U, &clip_y, 1U, &frame) == GISHUR_OK);
    CHECK_NEAR(frame.boxes[1].height, 140.0f);
    CHECK_NEAR(frame.boxes[3].height, 140.0f);
    CHECK_NEAR(frame.attachments[0].data.scroll.content_height, 140.0f);
    CHECK((frame.boxes[0].flags & GISHUR_BOX_OVERFLOW_Y) != 0U);

    /* Non-clipped cross axis (X on ClipY vertical container) still clamps YIELD child to inner width. */
    gishur_decl unclipped_x[3];
    unclipped_x[0] = gishur_decl_default(gishur_id_make(30U), gishur_node_idx_invalid());
    unclipped_x[0].axis = GISHUR_AXIS_VERTICAL;
    unclipped_x[0].width = gishur_size_fixed(120.0f);
    unclipped_x[0].height = gishur_size_fixed(80.0f);
    unclipped_x[0].attach = gishur_attach_idx_make(0U);

    unclipped_x[1] = gishur_decl_default(gishur_id_make(31U), gishur_node_idx_make(0U));
    unclipped_x[1].width = gishur_size_grow(0.0f, 0.0f);
    unclipped_x[1].height = gishur_size_fixed(30.0f);
    unclipped_x[1].flags = GISHUR_DECL_MIN_ZERO_X;

    unclipped_x[2] = gishur_decl_default(gishur_id_make(32U), gishur_node_idx_make(1U));
    unclipped_x[2].width = gishur_size_fixed(250.0f);
    unclipped_x[2].height = gishur_size_fixed(30.0f);

    CHECK(gishur_solve_decls(ctx, &cfg, unclipped_x, 3U, &clip_y, 1U, &frame) == GISHUR_OK);
    CHECK_NEAR(frame.boxes[1].width, 120.0f);

    free(buf);
}

static void test_tracks_sliver_and_extended_popovers(void) {
    void *buf = NULL;
    gishur_ctx *ctx = alloc_ctx_with_limits(gishur_limits_default(), &buf);

    /* Tree-integrated GISHUR_ALGO_TRACKS: fixed 100 + weighted grow (3.0 max 250, 1.0) in 500. */
    gishur_decl tdecls[4];
    tdecls[0] = gishur_decl_default(gishur_id_make(1U), gishur_node_idx_invalid());
    tdecls[0].algo = GISHUR_ALGO_TRACKS;
    tdecls[0].width = gishur_size_fixed(500.0f);
    tdecls[0].height = gishur_size_fixed(40.0f);

    tdecls[1] = gishur_decl_default(gishur_id_make(2U), gishur_node_idx_make(0U));
    tdecls[1].width = gishur_size_fixed(100.0f);
    tdecls[1].height = gishur_size_fixed(40.0f);

    tdecls[2] = gishur_decl_default(gishur_id_make(3U), gishur_node_idx_make(0U));
    tdecls[2].width = gishur_size_grow_weighted(50.0f, 250.0f, 3.0f);
    tdecls[2].height = gishur_size_fixed(40.0f);

    tdecls[3] = gishur_decl_default(gishur_id_make(4U), gishur_node_idx_make(0U));
    tdecls[3].width = gishur_size_grow_weighted(50.0f, 0.0f, 1.0f);
    tdecls[3].height = gishur_size_fixed(40.0f);

    gishur_solve_config tcfg = make_config(600.0f, 200.0f, gishur_rev_make(1U), NULL);
    tcfg.mode_flags = GISHUR_MODE_CORE | GISHUR_MODE_TRACKS | GISHUR_MODE_SLIVER;
    gishur_frame frame = {0};
    CHECK(gishur_solve_decls(ctx, &tcfg, tdecls, 4U, NULL, 0U, &frame) == GISHUR_OK);
    /* Remaining 400 split 3:1 -> 300 > 250 saturates track 2 at 250; track 3 receives 150. */
    CHECK_NEAR(frame.boxes[1].width, 100.0f);
    CHECK_NEAR(frame.boxes[2].width, 250.0f);
    CHECK_NEAR(frame.boxes[3].width, 150.0f);
    CHECK(frame.reasons[2].x == GISHUR_REASON_CLAMP_MAX);

    /* Tree-integrated GISHUR_ALGO_SLIVER past 2^24 px preserves exact local offset. */
    gishur_attach sv_att = {
        .kind = GISHUR_ATTACH_SLIVER,
        .topology = gishur_topology_empty(),
        .data.sliver =
            {
                .item_count = 1000000ULL,
                .item_extent = 23.0,
                .viewport_origin = 22998900.25,
                .overscan = 4U,
            },
    };
    gishur_decl sdecls[2];
    sdecls[0] = gishur_decl_default(gishur_id_make(10U), gishur_node_idx_invalid());
    sdecls[0].algo = GISHUR_ALGO_SLIVER;
    sdecls[0].axis = GISHUR_AXIS_VERTICAL;
    sdecls[0].width = gishur_size_fixed(400.0f);
    sdecls[0].height = gishur_size_fixed(230.0f);
    sdecls[0].attach = gishur_attach_idx_make(0U);

    sdecls[1] = gishur_decl_default(gishur_id_make(11U), gishur_node_idx_make(0U));
    sdecls[1].width = gishur_size_fixed(400.0f);
    sdecls[1].height = gishur_size_fixed(23.0f);

    CHECK(gishur_solve_decls(ctx, &tcfg, sdecls, 2U, &sv_att, 1U, &frame) == GISHUR_OK);
    uint64_t first = frame.attachments[0].data.sliver.first_item;
    double expected_y = (double)first * 23.0 - frame.attachments[0].data.sliver.clamped_origin;
    CHECK_NEAR(frame.boxes[1].y, (float)expected_y);

    /* Stateless API boundary checks preserve out-params on failure. */
    gishur_sliver_window untouched_win = {.visible_count = 77U};
    gishur_sliver_spec bad_spec = {.total_items = 10U, .item_extent = 0.0, .viewport_extent = 100.0f};
    CHECK(gishur_sliver_compute_window(&bad_spec, &untouched_win) == GISHUR_ERR_INVALID_ARG);
    CHECK(untouched_win.visible_count == 77U);

    int32_t out_l = 11;
    int32_t out_r = 22;
    CHECK(gishur_tracks_resize_pair(-1, 10, 100, 10, 50, &out_l, &out_r) == GISHUR_ERR_INVALID_ARG);
    CHECK(out_l == 11 && out_r == 22);
    CHECK(gishur_tracks_resize_pair(200, 50, 200, 50, 380, &out_l, &out_r) == GISHUR_OK);
    CHECK(out_l == 350 && out_r == 50);

    free(buf);
}

static void test_names_and_reset(void) {
    CHECK(gishur_status_name(GISHUR_OK)[0] == 'o');
    CHECK(gishur_status_name((gishur_status)999)[0] == 'u');
    CHECK(gishur_reason_name(GISHUR_REASON_GROW_WATERFILL)[0] == 'g');
    CHECK(gishur_reason_name((gishur_reason)999)[0] == 'u');

    void *buf = NULL;
    gishur_ctx *ctx = alloc_ctx_with_limits(gishur_limits_default(), &buf);
    gishur_decl root = gishur_decl_default(gishur_id_make(1U), gishur_node_idx_invalid());
    gishur_solve_config cfg = make_config(100.0f, 100.0f, gishur_rev_make(1U), NULL);
    CHECK(gishur_solve_decls(ctx, &cfg, NULL, 0U, NULL, 0U, NULL) == GISHUR_OK);
    CHECK(gishur_committed_frame(ctx).sequence == 1U);
    CHECK(gishur_committed_frame(ctx).node_count == 0U);
    CHECK(gishur_solve_decls(ctx, &cfg, &root, 1U, NULL, 0U, NULL) == GISHUR_OK);
    CHECK(gishur_committed_frame(ctx).sequence == 2U);
    gishur_reset(ctx);
    CHECK(gishur_committed_frame(ctx).sequence == 0U);
    CHECK(gishur_committed_frame(ctx).node_count == 0U);
    free(buf);
}

static float test_ceilf(float v) {
    int32_t i = (int32_t)v;
    return ((float)i < v) ? (float)(i + 1) : (float)i;
}

static gishur_rect test_edge_snap_rect(void *user_data, gishur_rect r, float sx, float sy) {
    uint32_t *calls = (uint32_t *)user_data;
    if (calls != NULL) {
        (*calls)++;
    }
    float x0 = test_ceilf(r.x * sx - 0.5f);
    float y0 = test_ceilf(r.y * sy - 0.5f);
    float x1 = test_ceilf((r.x + r.width) * sx - 0.5f);
    float y1 = test_ceilf((r.y + r.height) * sy - 0.5f);
    gishur_rect out = {
        .x = x0,
        .y = y0,
        .width = (x1 > x0) ? (x1 - x0) : 0.0f,
        .height = (y1 > y0) ? (y1 - y0) : 0.0f,
    };
    return out;
}

static void test_hit_defensive_and_half_open(void) {
    void *buf = NULL;
    gishur_ctx *ctx = alloc_ctx_with_limits(gishur_limits_default(), &buf);

    gishur_rect untouched_rect = {7.0f, 8.0f, 9.0f, 10.0f};
    gishur_hit_result untouched_hit = {
        .node = gishur_node_idx_make(42U),
        .id = gishur_id_make(99U),
        .visible_rect = {1.0f, 2.0f, 3.0f, 4.0f},
    };

    /* NULL ctx and empty uncommitted frame safely fail without modifying out-params. */
    CHECK(!gishur_ctx_node_visible_rect(NULL, gishur_node_idx_make(0U), NULL, &untouched_rect));
    CHECK(!gishur_ctx_hit_test(NULL, 5.0f, 5.0f, NULL, &untouched_hit));
    CHECK(gishur_ctx_hit_test_all(NULL, 5.0f, 5.0f, NULL, &untouched_hit, 1U) == 0U);
    CHECK(!gishur_ctx_node_visible_rect(ctx, gishur_node_idx_make(0U), NULL, &untouched_rect));
    CHECK(!gishur_ctx_hit_test(ctx, 5.0f, 5.0f, NULL, &untouched_hit));
    CHECK(gishur_ctx_hit_test_all(ctx, 5.0f, 5.0f, NULL, &untouched_hit, 1U) == 0U);
    CHECK(untouched_rect.x == 7.0f && untouched_hit.id.value == 99U);

    /* 2x2 grid via two rows of two adjacent fixed siblings (no gaps). */
    gishur_decl decls[7];
    decls[0] = gishur_decl_default(gishur_id_make(1U), gishur_node_idx_invalid());
    decls[0].axis = GISHUR_AXIS_VERTICAL;
    decls[0].width = gishur_size_fixed(100.0f);
    decls[0].height = gishur_size_fixed(60.0f);

    decls[1] = gishur_decl_default(gishur_id_make(2U), gishur_node_idx_make(0U));
    decls[1].axis = GISHUR_AXIS_HORIZONTAL;
    decls[1].width = gishur_size_fixed(100.0f);
    decls[1].height = gishur_size_fixed(30.0f);

    decls[2] = gishur_decl_default(gishur_id_make(10U), gishur_node_idx_make(1U));
    decls[2].width = gishur_size_fixed(50.0f);
    decls[2].height = gishur_size_fixed(30.0f);

    decls[3] = gishur_decl_default(gishur_id_make(11U), gishur_node_idx_make(1U));
    decls[3].width = gishur_size_fixed(50.0f);
    decls[3].height = gishur_size_fixed(30.0f);

    decls[4] = gishur_decl_default(gishur_id_make(3U), gishur_node_idx_make(0U));
    decls[4].axis = GISHUR_AXIS_HORIZONTAL;
    decls[4].width = gishur_size_fixed(100.0f);
    decls[4].height = gishur_size_fixed(30.0f);

    decls[5] = gishur_decl_default(gishur_id_make(12U), gishur_node_idx_make(4U));
    decls[5].width = gishur_size_fixed(50.0f);
    decls[5].height = gishur_size_fixed(30.0f);

    decls[6] = gishur_decl_default(gishur_id_make(13U), gishur_node_idx_make(4U));
    decls[6].width = gishur_size_fixed(50.0f);
    decls[6].height = gishur_size_fixed(30.0f);

    gishur_solve_config cfg = make_config(200.0f, 200.0f, gishur_rev_make(1U), NULL);
    CHECK(gishur_solve_decls(ctx, &cfg, decls, 7U, NULL, 0U, NULL) == GISHUR_OK);

    /* Invalid flags, non-finite inputs, and out-of-range node index leave out-params intact. */
    gishur_hit_config bad_flags = gishur_hit_config_default();
    bad_flags.flags = 1U;
    CHECK(!gishur_ctx_hit_test(ctx, 10.0f, 10.0f, &bad_flags, &untouched_hit));
    CHECK(!gishur_ctx_node_visible_rect(ctx, gishur_node_idx_make(0U), &bad_flags, &untouched_rect));
    CHECK(!gishur_ctx_node_visible_rect(ctx, gishur_node_idx_make(7U), NULL, &untouched_rect));
    CHECK(!gishur_ctx_node_visible_rect(ctx, gishur_node_idx_invalid(), NULL, &untouched_rect));
    CHECK(!gishur_ctx_hit_test(ctx, NAN, 10.0f, NULL, &untouched_hit));
    CHECK(!gishur_ctx_hit_test(ctx, 10.0f, INFINITY, NULL, &untouched_hit));
    CHECK(gishur_ctx_hit_test_all(ctx, -INFINITY, 10.0f, NULL, &untouched_hit, 1U) == 0U);
    gishur_hit_config bad_scale = gishur_hit_config_default();
    bad_scale.scale_x = NAN;
    CHECK(!gishur_ctx_hit_test(ctx, 10.0f, 10.0f, &bad_scale, &untouched_hit));
    CHECK(untouched_rect.x == 7.0f && untouched_hit.id.value == 99U);

    /* Half-open 4-edge checks: [0, 50) x [0, 30), [50, 100) x [0, 30), etc. */
    gishur_hit_result hit = {0};
    CHECK(gishur_ctx_hit_test(ctx, 0.0f, 0.0f, NULL, &hit) && hit.id.value == 10U);
    CHECK(gishur_ctx_hit_test(ctx, 49.999f, 29.999f, NULL, &hit) && hit.id.value == 10U);
    /* Shared vertical edge x=50 hits right sibling only (zero double-hit, zero gap). */
    gishur_hit_result all[8];
    uint32_t cnt = gishur_ctx_hit_test_all(ctx, 50.0f, 15.0f, NULL, all, 8U);
    CHECK(cnt == 3U && all[0].id.value == 11U && all[1].id.value == 2U && all[2].id.value == 1U);
    /* Shared horizontal edge y=30 hits bottom row only. */
    cnt = gishur_ctx_hit_test_all(ctx, 25.0f, 30.0f, NULL, all, 8U);
    CHECK(cnt == 3U && all[0].id.value == 12U && all[1].id.value == 3U && all[2].id.value == 1U);
    /* Shared corner (50, 30) hits bottom-right cell only. */
    cnt = gishur_ctx_hit_test_all(ctx, 50.0f, 30.0f, NULL, all, 8U);
    CHECK(cnt == 3U && all[0].id.value == 13U && all[1].id.value == 3U && all[2].id.value == 1U);
    /* Right/bottom outer edges x=100 or y=60 and negative coords miss completely. */
    CHECK(!gishur_ctx_hit_test(ctx, 100.0f, 15.0f, NULL, &untouched_hit));
    CHECK(!gishur_ctx_hit_test(ctx, 15.0f, 60.0f, NULL, &untouched_hit));
    CHECK(!gishur_ctx_hit_test(ctx, -0.001f, 15.0f, NULL, &untouched_hit));
    CHECK(untouched_hit.id.value == 99U);

    /* Non-positive scales default to 1.0f. */
    gishur_hit_config zero_scale = {0.0f, -2.0f, NULL, NULL, 0U};
    CHECK(gishur_ctx_hit_test(ctx, 50.0f, 30.0f, &zero_scale, &hit) && hit.id.value == 13U);

    free(buf);
}

static void test_hit_scroll_clip_and_reposition(void) {
    void *buf = NULL;
    gishur_ctx *ctx = alloc_ctx_with_limits(gishur_limits_default(), &buf);

    /* Root (200x200) -> top bar (y=0..40) + vertical scroll viewport (y=40..120, h=80) + footer (y=120..200). */
    gishur_attach scroll_att = {
        .kind = GISHUR_ATTACH_CLIP_SCROLL,
        .flags = GISHUR_SCROLL_CLIP_X | GISHUR_SCROLL_CLIP_Y,
        .topology = gishur_topology_empty(),
        .data.scroll = {.scroll_x = 0.0f, .scroll_y = 0.0f},
    };
    gishur_decl decls[9];
    decls[0] = gishur_decl_default(gishur_id_make(1U), gishur_node_idx_invalid());
    decls[0].axis = GISHUR_AXIS_VERTICAL;
    decls[0].width = gishur_size_fixed(200.0f);
    decls[0].height = gishur_size_fixed(200.0f);

    decls[1] = gishur_decl_default(gishur_id_make(2U), gishur_node_idx_make(0U));
    decls[1].width = gishur_size_fixed(200.0f);
    decls[1].height = gishur_size_fixed(40.0f);

    decls[2] = gishur_decl_default(gishur_id_make(3U), gishur_node_idx_make(0U));
    decls[2].axis = GISHUR_AXIS_VERTICAL;
    decls[2].width = gishur_size_fixed(200.0f);
    decls[2].height = gishur_size_fixed(80.0f);
    decls[2].attach = gishur_attach_idx_make(0U);

    /* 5 rows of height 30 inside 80px scroll viewport (total 150px). */
    for (uint32_t i = 0U; i < 5U; i++) {
        decls[3U + i] = gishur_decl_default(gishur_id_make(100U + i), gishur_node_idx_make(2U));
        decls[3U + i].width = gishur_size_fixed(200.0f);
        decls[3U + i].height = gishur_size_fixed(30.0f);
    }

    decls[8] = gishur_decl_default(gishur_id_make(4U), gishur_node_idx_make(0U));
    decls[8].width = gishur_size_fixed(200.0f);
    decls[8].height = gishur_size_fixed(80.0f);

    gishur_solve_config cfg = make_config(200.0f, 200.0f, gishur_rev_make(1U), NULL);
    CHECK(gishur_solve_decls(ctx, &cfg, decls, 9U, &scroll_att, 1U, NULL) == GISHUR_OK);

    /* At scroll_y=0: rows 0 (40..70), 1 (70..100), 2 (100..120 clipped from 100..130); rows 3,4 invisible. */
    gishur_rect vr = {0};
    CHECK(gishur_ctx_node_visible_rect(ctx, gishur_node_idx_make(5U), NULL, &vr));
    CHECK_NEAR(vr.y, 100.0f);
    CHECK_NEAR(vr.height, 20.0f);
    CHECK(!gishur_ctx_node_visible_rect(ctx, gishur_node_idx_make(6U), NULL, &vr));
    CHECK(!gishur_ctx_node_visible_rect(ctx, gishur_node_idx_make(7U), NULL, &vr));

    gishur_hit_result hit = {0};
    CHECK(gishur_ctx_hit_test(ctx, 50.0f, 119.5f, NULL, &hit) && hit.id.value == 102U);
    CHECK_NEAR(hit.visible_rect.height, 20.0f);
    /* y=125 is in footer (node 8), NOT stolen by clipped overflow of row 2 or row 3. */
    CHECK(gishur_ctx_hit_test(ctx, 50.0f, 125.0f, NULL, &hit) && hit.id.value == 4U);

    /* Reposition scroll_y=45: row 0 (-5..25 -> y=35..65? Wait: 40-45=-5..25 clipped out!), row 1 (25..55 -> 40..55). */
    gishur_scroll_update upd = {.id = gishur_id_make(3U), .offset_x = 0.0f, .offset_y = 45.0f};
    CHECK(gishur_reposition_scrolls(ctx, &upd, 1U, NULL) == GISHUR_OK);

    /* Row 0 is at [-5, 25) -> completely above viewport [40, 120): never visible, never steals header hits! */
    CHECK(!gishur_ctx_node_visible_rect(ctx, gishur_node_idx_make(3U), NULL, &vr));
    CHECK(gishur_ctx_hit_test(ctx, 50.0f, 20.0f, NULL, &hit) && hit.id.value == 2U);
    /* Row 1 is at [25, 55) -> clipped to [40, 55): header owns y=39.5, row 1 owns y=40.0..54.9. */
    CHECK(gishur_ctx_node_visible_rect(ctx, gishur_node_idx_make(4U), NULL, &vr));
    CHECK_NEAR(vr.y, 40.0f);
    CHECK_NEAR(vr.height, 15.0f);
    CHECK(gishur_ctx_hit_test(ctx, 50.0f, 39.5f, NULL, &hit) && hit.id.value == 2U);
    CHECK(gishur_ctx_hit_test(ctx, 50.0f, 40.0f, NULL, &hit) && hit.id.value == 101U);
    /* Row 4 is at [115, 145) -> clipped to [115, 120). */
    CHECK(gishur_ctx_node_visible_rect(ctx, gishur_node_idx_make(7U), NULL, &vr));
    CHECK_NEAR(vr.y, 115.0f);
    CHECK_NEAR(vr.height, 5.0f);
    CHECK(gishur_ctx_hit_test(ctx, 50.0f, 118.0f, NULL, &hit) && hit.id.value == 104U);
    CHECK(gishur_ctx_hit_test(ctx, 50.0f, 120.0f, NULL, &hit) && hit.id.value == 4U);

    free(buf);
}

static void test_hit_single_axis_decl_clip_and_nested(void) {
    void *buf = NULL;
    gishur_ctx *ctx = alloc_ctx_with_limits(gishur_limits_default(), &buf);
    gishur_solve_config cfg = make_config(300.0f, 300.0f, gishur_rev_make(1U), NULL);

    /* Single-axis X-only scroll clip: overflows in Y still hit, overflows in X are clipped. */
    gishur_attach clip_x_only = {
        .kind = GISHUR_ATTACH_CLIP_SCROLL,
        .flags = GISHUR_SCROLL_CLIP_X,
        .topology = gishur_topology_empty(),
    };
    gishur_decl dx[2];
    dx[0] = gishur_decl_default(gishur_id_make(1U), gishur_node_idx_invalid());
    dx[0].width = gishur_size_fixed(100.0f);
    dx[0].height = gishur_size_fixed(50.0f);
    dx[0].attach = gishur_attach_idx_make(0U);

    dx[1] = gishur_decl_default(gishur_id_make(2U), gishur_node_idx_make(0U));
    dx[1].width = gishur_size_fixed(180.0f);
    dx[1].height = gishur_size_fixed(120.0f);

    CHECK(gishur_solve_decls(ctx, &cfg, dx, 2U, &clip_x_only, 1U, NULL) == GISHUR_OK);
    gishur_rect vr = {0};
    CHECK(gishur_ctx_node_visible_rect(ctx, gishur_node_idx_make(1U), NULL, &vr));
    CHECK_NEAR(vr.width, 100.0f);
    CHECK_NEAR(vr.height, 120.0f);
    gishur_hit_result hit = {0};
    CHECK(gishur_ctx_hit_test(ctx, 50.0f, 100.0f, NULL, &hit) && hit.id.value == 2U);
    CHECK(!gishur_ctx_hit_test(ctx, 110.0f, 25.0f, NULL, &hit));

    /* Single-axis Y-only scroll clip: overflows in X still hit, overflows in Y are clipped. */
    gishur_attach clip_y_only = clip_x_only;
    clip_y_only.flags = GISHUR_SCROLL_CLIP_Y;
    CHECK(gishur_solve_decls(ctx, &cfg, dx, 2U, &clip_y_only, 1U, NULL) == GISHUR_OK);
    CHECK(gishur_ctx_node_visible_rect(ctx, gishur_node_idx_make(1U), NULL, &vr));
    CHECK_NEAR(vr.width, 180.0f);
    CHECK_NEAR(vr.height, 50.0f);
    CHECK(gishur_ctx_hit_test(ctx, 150.0f, 25.0f, NULL, &hit) && hit.id.value == 2U);
    CHECK(!gishur_ctx_hit_test(ctx, 50.0f, 80.0f, NULL, &hit));

    /* GISHUR_DECL_CLIP non-scroll grandparent + nested clipped parent intersection. */
    gishur_decl nested[3];
    nested[0] = gishur_decl_default(gishur_id_make(10U), gishur_node_idx_invalid());
    nested[0].width = gishur_size_fixed(100.0f);
    nested[0].height = gishur_size_fixed(80.0f);
    nested[0].padding = gishur_edges_make(20.0f, 0.0f, 10.0f, 0.0f);
    nested[0].flags = GISHUR_DECL_CLIP;

    /* Parent starts at (20, 10), width=120 extends past grandparent right=100, height=50 ends at 60 < 80. */
    nested[1] = gishur_decl_default(gishur_id_make(11U), gishur_node_idx_make(0U));
    nested[1].width = gishur_size_fixed(120.0f);
    nested[1].height = gishur_size_fixed(50.0f);
    nested[1].flags = GISHUR_DECL_CLIP;

    /* Leaf starts at (20, 10), size 200x200 -> clipped by parent to [20,140)x[10,60), by gp to [20,100)x[10,60). */
    nested[2] = gishur_decl_default(gishur_id_make(12U), gishur_node_idx_make(1U));
    nested[2].width = gishur_size_fixed(200.0f);
    nested[2].height = gishur_size_fixed(200.0f);

    CHECK(gishur_solve_decls(ctx, &cfg, nested, 3U, NULL, 0U, NULL) == GISHUR_OK);
    CHECK(gishur_ctx_node_visible_rect(ctx, gishur_node_idx_make(2U), NULL, &vr));
    CHECK_NEAR(vr.x, 20.0f);
    CHECK_NEAR(vr.y, 10.0f);
    CHECK_NEAR(vr.width, 80.0f);
    CHECK_NEAR(vr.height, 50.0f);
    CHECK(gishur_ctx_hit_test(ctx, 99.0f, 59.0f, NULL, &hit) && hit.id.value == 12U);
    CHECK(!gishur_ctx_hit_test(ctx, 100.0f, 30.0f, NULL, &hit));
    /* Inside grandparent [0,100)x[0,80) but below parent [10,60): hits grandparent only. */
    CHECK(gishur_ctx_hit_test(ctx, 50.0f, 65.0f, NULL, &hit) && hit.id.value == 10U);

    free(buf);
}

static void test_hit_popovers_stacking_and_clip_parent(void) {
    void *buf = NULL;
    gishur_ctx *ctx = alloc_ctx_with_limits(gishur_limits_default(), &buf);

    /* Scroll list (0..100 x 0..60) with row 0 (0..30) and row 1 (30..60); popover P1 escapes scroll clip,
     * popover P2 overlaps P1 (later wins), popover P3 has explicit clip_parent=scroll so it IS clipped. */
    gishur_attach atts[4];
    atts[0] = (gishur_attach){
        .kind = GISHUR_ATTACH_CLIP_SCROLL,
        .flags = GISHUR_SCROLL_CLIP_X | GISHUR_SCROLL_CLIP_Y,
        .topology = gishur_topology_empty(),
    };
    atts[1] = (gishur_attach){
        .kind = GISHUR_ATTACH_POPOVER,
        .topology = gishur_topology_empty(),
        .data.popover = {.offset_x = 10.0f, .offset_y = 20.0f},
    };
    atts[1].topology.anchor_target = gishur_node_idx_make(2U);

    atts[2] = (gishur_attach){
        .kind = GISHUR_ATTACH_POPOVER,
        .topology = gishur_topology_empty(),
        .data.popover = {.offset_x = 40.0f, .offset_y = 40.0f, .placement_flags = GISHUR_POPOVER_ANCHOR_VIEWPORT},
    };

    atts[3] = (gishur_attach){
        .kind = GISHUR_ATTACH_POPOVER,
        .topology = gishur_topology_empty(),
        .data.popover = {.offset_x = 5.0f, .offset_y = 40.0f},
    };
    atts[3].topology.anchor_target = gishur_node_idx_make(2U);
    atts[3].topology.clip_parent = gishur_node_idx_make(1U);

    gishur_decl decls[8];
    decls[0] = gishur_decl_default(gishur_id_make(1U), gishur_node_idx_invalid());
    decls[0].width = gishur_size_fixed(200.0f);
    decls[0].height = gishur_size_fixed(200.0f);

    decls[1] = gishur_decl_default(gishur_id_make(2U), gishur_node_idx_make(0U));
    decls[1].axis = GISHUR_AXIS_VERTICAL;
    decls[1].width = gishur_size_fixed(100.0f);
    decls[1].height = gishur_size_fixed(60.0f);
    decls[1].attach = gishur_attach_idx_make(0U);

    decls[2] = gishur_decl_default(gishur_id_make(10U), gishur_node_idx_make(1U));
    decls[2].width = gishur_size_fixed(100.0f);
    decls[2].height = gishur_size_fixed(30.0f);

    /* P1 (child of row 0 inside scroll): box at (10, 20) size 120x80 => extends to (130, 100) outside scroll. */
    decls[3] = gishur_decl_default(gishur_id_make(20U), gishur_node_idx_make(2U));
    decls[3].width = gishur_size_fixed(120.0f);
    decls[3].height = gishur_size_fixed(80.0f);
    decls[3].attach = gishur_attach_idx_make(1U);

    /* P1 child at (10, 20) size 60x70 => also escapes scroll clip. */
    decls[4] = gishur_decl_default(gishur_id_make(21U), gishur_node_idx_make(3U));
    decls[4].width = gishur_size_fixed(60.0f);
    decls[4].height = gishur_size_fixed(70.0f);

    /* Row 1 (normal flow sibling AFTER row 0): box at (0, 30) size 100x30. */
    decls[5] = gishur_decl_default(gishur_id_make(11U), gishur_node_idx_make(1U));
    decls[5].width = gishur_size_fixed(100.0f);
    decls[5].height = gishur_size_fixed(30.0f);

    /* P2 (later popover): box at (40, 40) size 50x50 -> overlaps P1 and P1 child at (45, 50). */
    decls[6] = gishur_decl_default(gishur_id_make(30U), gishur_node_idx_make(0U));
    decls[6].width = gishur_size_fixed(50.0f);
    decls[6].height = gishur_size_fixed(50.0f);
    decls[6].attach = gishur_attach_idx_make(2U);

    /* P3 (explicit clip_parent=scroll): box at (5, 40) size 15x60 -> clipped to y=[40, 60). */
    decls[7] = gishur_decl_default(gishur_id_make(40U), gishur_node_idx_make(0U));
    decls[7].width = gishur_size_fixed(15.0f);
    decls[7].height = gishur_size_fixed(60.0f);
    decls[7].attach = gishur_attach_idx_make(3U);

    gishur_solve_config cfg = make_config(200.0f, 200.0f, gishur_rev_make(1U), NULL);
    cfg.mode_flags = GISHUR_MODE_CORE | GISHUR_MODE_POPOVER;
    CHECK(gishur_solve_decls(ctx, &cfg, decls, 8U, atts, 4U, NULL) == GISHUR_OK);

    gishur_hit_result hit = {0};
    /* P1 escapes parent scroll clip at (120, 90) (outside scroll 100x60). */
    CHECK(gishur_ctx_hit_test(ctx, 120.0f, 90.0f, NULL, &hit) && hit.id.value == 20U);
    /* P1 child escapes parent scroll clip at (25, 80) and wins over P1. */
    CHECK(gishur_ctx_hit_test(ctx, 25.0f, 80.0f, NULL, &hit) && hit.id.value == 21U);
    /* P1 child at (25, 45) wins topmost over row 1 (even though row 1 is a later sibling in normal flow). */
    CHECK(gishur_ctx_hit_test(ctx, 25.0f, 45.0f, NULL, &hit) && hit.id.value == 21U);
    /* At (50, 50), P2 (later popover) > P1 child > P1 > row 1 > scroll > root. */
    gishur_hit_result stack[8];
    uint32_t cnt = gishur_ctx_hit_test_all(ctx, 50.0f, 50.0f, NULL, stack, 8U);
    CHECK(cnt == 6U);
    CHECK(stack[0].id.value == 30U);
    CHECK(stack[1].id.value == 21U);
    CHECK(stack[2].id.value == 20U);
    CHECK(stack[3].id.value == 11U);
    CHECK(stack[4].id.value == 2U);
    CHECK(stack[5].id.value == 1U);
    /* Click outside all popovers at (2, 10) hits underlying row 0. */
    CHECK(gishur_ctx_hit_test(ctx, 2.0f, 10.0f, NULL, &hit) && hit.id.value == 10U);
    /* P3 respects explicit clip_parent=scroll: hits at (7, 50), clipped out at (7, 70) -> hits root. */
    gishur_rect vr = {0};
    CHECK(gishur_ctx_node_visible_rect(ctx, gishur_node_idx_make(7U), NULL, &vr));
    CHECK_NEAR(vr.y, 40.0f);
    CHECK_NEAR(vr.height, 20.0f);
    CHECK(gishur_ctx_hit_test(ctx, 7.0f, 50.0f, NULL, &hit) && hit.id.value == 40U);
    CHECK(gishur_ctx_hit_test(ctx, 7.0f, 70.0f, NULL, &hit) && hit.id.value == 1U);

    /* out_cap truncation writes exactly out_cap items and returns full hit count. */
    gishur_hit_result small[2];
    CHECK(gishur_ctx_hit_test_all(ctx, 50.0f, 50.0f, NULL, small, 2U) == 6U);
    CHECK(small[0].id.value == 30U && small[1].id.value == 21U);
    CHECK(gishur_ctx_hit_test_all(ctx, 50.0f, 50.0f, NULL, NULL, 0U) == 6U);

    free(buf);
}

static void test_hit_snapping_multiscale(void) {
    void *buf = NULL;
    gishur_ctx *ctx = alloc_ctx_with_limits(gishur_limits_default(), &buf);

    /* 3 equal grow siblings inside a 100px clipped container => fractional 33.333... widths! */
    gishur_decl decls[4];
    decls[0] = gishur_decl_default(gishur_id_make(1U), gishur_node_idx_invalid());
    decls[0].axis = GISHUR_AXIS_HORIZONTAL;
    decls[0].width = gishur_size_fixed(100.0f);
    decls[0].height = gishur_size_fixed(41.0f);
    decls[0].flags = GISHUR_DECL_CLIP;

    for (uint32_t i = 0U; i < 3U; i++) {
        decls[1U + i] = gishur_decl_default(gishur_id_make(10U + i), gishur_node_idx_make(0U));
        decls[1U + i].width = gishur_size_grow(0.0f, 0.0f);
        decls[1U + i].height = gishur_size_fixed(41.0f);
    }

    gishur_solve_config cfg = make_config(200.0f, 200.0f, gishur_rev_make(1U), NULL);
    gishur_frame frame = {0};
    CHECK(gishur_solve_decls(ctx, &cfg, decls, 4U, NULL, 0U, &frame) == GISHUR_OK);

    static const float scales[][2] = {
        {1.0f, 1.0f}, {1.25f, 1.25f}, {1.5f, 1.5f}, {2.0f, 2.0f}, {1199.0f / 800.0f, 653.0f / 435.0f},
    };
    for (size_t s = 0U; s < sizeof scales / sizeof scales[0]; s++) {
        uint32_t snap_calls = 0U;
        gishur_hit_config hcfg = {
            .scale_x = scales[s][0],
            .scale_y = scales[s][1],
            .snap = test_edge_snap_rect,
            .snap_user_data = &snap_calls,
            .flags = 0U,
        };
        gishur_rect painted[3];
        for (uint32_t i = 0U; i < 3U; i++) {
            gishur_rect lb = {frame.boxes[1U + i].x, frame.boxes[1U + i].y, frame.boxes[1U + i].width,
                              frame.boxes[1U + i].height};
            painted[i] = test_edge_snap_rect(NULL, lb, hcfg.scale_x, hcfg.scale_y);
            gishur_rect vis = {0};
            CHECK(gishur_ctx_node_visible_rect(ctx, gishur_node_idx_make(1U + i), &hcfg, &vis));
            CHECK(vis.x == painted[i].x && vis.y == painted[i].y && vis.width == painted[i].width &&
                  vis.height == painted[i].height);
        }
        /* Every single integer device pixel across the row hits exactly one sibling (0 px error, 0 gaps). */
        int32_t x_start = (int32_t)painted[0].x;
        int32_t x_end = (int32_t)(painted[2].x + painted[2].width);
        float mid_y = painted[0].y + 1.0f;
        for (int32_t px = x_start; px < x_end; px++) {
            gishur_hit_result all[4];
            uint32_t cnt = gishur_ctx_hit_test_all(ctx, (float)px, mid_y, &hcfg, all, 4U);
            CHECK(cnt == 2U);
            CHECK(all[1].id.value == 1U);
            uint32_t expected_sib = 0U;
            for (uint32_t i = 0U; i < 3U; i++) {
                if ((float)px >= painted[i].x && (float)px < painted[i].x + painted[i].width) {
                    expected_sib = 10U + i;
                }
            }
            CHECK(all[0].id.value == expected_sib);
        }
        CHECK(!gishur_ctx_hit_test(ctx, (float)x_end, mid_y, &hcfg, NULL));
        CHECK(snap_calls > 0U);
    }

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
    test_reposition_scrolls();
    test_popover_anchor_sizing_and_fit_lock();
    test_scroll_clip_reach_and_cross_axis();
    test_tracks_sliver_and_extended_popovers();
    test_names_and_reset();
    test_hit_defensive_and_half_open();
    test_hit_scroll_clip_and_reposition();
    test_hit_single_axis_decl_clip_and_nested();
    test_hit_popovers_stacking_and_clip_parent();
    test_hit_snapping_multiscale();
    printf("test_core: all checks passed\n");
    return 0;
}
