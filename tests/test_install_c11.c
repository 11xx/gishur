#include <gishur.h>

#include <stdalign.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void check(bool cond, int line) {
    if (!cond) {
        fprintf(stderr, "FAIL test_install_c11.c:%d\n", line);
        exit(1);
    }
}

static void check_near(float a, float b, int line) {
    float diff = a - b;
    if (diff < -1e-3f || diff > 1e-3f) {
        fprintf(stderr, "FAIL test_install_c11.c:%d (%.4f vs %.4f)\n", line, (double)a, (double)b);
        exit(1);
    }
}

static gishur_status measure_text(void *user_data, gishur_id node_id, const gishur_text_spec *text,
                                  const gishur_text_constraint *constraint, gishur_paragraph_result *out_result) {
    uint32_t *calls = (uint32_t *)user_data;
    (*calls)++;
    float width = (float)text->len * 8.0f;
    if (constraint->max_width > 0.0f && width > constraint->max_width) {
        width = constraint->max_width;
    }
    gishur_paragraph_result res = {
        .token =
            {
                .handle = node_id.value,
                .version = *calls,
                .flags = 0U,
            },
        .width = width,
        .height = 16.0f,
        .first_baseline = 12.0f,
        .last_baseline = 12.0f,
        .min_content_width = 8.0f,
        .max_content_width = (float)text->len * 8.0f,
        .line_count = 1U,
        .flags = 0U,
    };
    *out_result = res;
    return GISHUR_OK;
}

int main(void) {
    gishur_limits limits = gishur_limits_default();
    limits.max_nodes = 8U;
    limits.max_attachments = 4U;
    limits.max_cache_entries = 8U;

    size_t req = gishur_required_memory(&limits);
    check(req > 0U, __LINE__);

    size_t align = alignof(max_align_t);
    unsigned char *raw = malloc(req + align);
    check(raw != NULL, __LINE__);

    uintptr_t addr = (uintptr_t)raw;
    size_t offset = (align - (addr % align)) % align;
    gishur_mem_desc mem = {
        .data = raw + offset,
        .size = req,
        .alignment = align,
        .kind = GISHUR_STORAGE_ALLOCATED,
    };

    gishur_ctx *ctx = NULL;
    check(gishur_init(mem, &limits, &ctx) == GISHUR_OK, __LINE__);
    check(ctx != NULL, __LINE__);

    uint32_t text_calls = 0U;
    gishur_solve_config cfg = {
        .viewport_width = 320.0f,
        .viewport_height = 120.0f,
        .env_rev = gishur_rev_make(1U),
        .mode_flags = GISHUR_MODE_CORE,
        .text_host =
            {
                .measure = measure_text,
                .user_data = &text_calls,
            },
    };

    gishur_attach scroll_att = {
        .kind = GISHUR_ATTACH_CLIP_SCROLL,
        .flags = GISHUR_SCROLL_CLIP_X | GISHUR_SCROLL_CLIP_Y,
        .topology = gishur_topology_empty(),
    };

    gishur_decl decls[3];
    decls[0] = gishur_decl_default(gishur_id_make(1U), gishur_node_idx_invalid());
    decls[0].width = gishur_size_fixed(300.0f);
    decls[0].height = gishur_size_fixed(50.0f);
    decls[0].gap = 10.0f;
    decls[0].attach = gishur_attach_idx_make(0U);

    decls[1] = gishur_decl_default(gishur_id_make(2U), gishur_node_idx_make(0U));
    decls[1].flags = GISHUR_DECL_HAS_TEXT;
    decls[1].text.utf8 = "gishur";
    decls[1].text.len = 6U;

    decls[2] = gishur_decl_default(gishur_id_make(3U), gishur_node_idx_make(0U));
    decls[2].width = gishur_size_grow(0.0f, 0.0f);
    decls[2].height = gishur_size_fixed(20.0f);

    gishur_frame frame = {0};
    check(gishur_solve_decls(ctx, &cfg, decls, 3U, &scroll_att, 1U, &frame) == GISHUR_OK, __LINE__);
    check(frame.sequence == 1U, __LINE__);
    check(frame.node_count == 3U, __LINE__);
    check(text_calls > 0U, __LINE__);

    uint32_t calls_after_first = text_calls;
    check(gishur_solve_decls(ctx, &cfg, decls, 3U, &scroll_att, 1U, &frame) == GISHUR_OK, __LINE__);
    check(frame.sequence == 2U, __LINE__);
    check(text_calls == calls_after_first, __LINE__);

    gishur_scroll_update upd = {.id = gishur_id_make(1U), .offset_x = 12.0f, .offset_y = 6.0f};
    check(gishur_reposition_scrolls(ctx, &upd, 1U, &frame) == GISHUR_OK, __LINE__);
    check(frame.sequence == 3U, __LINE__);
    check(text_calls == calls_after_first, __LINE__);

    gishur_box spacer = {0};
    check(gishur_frame_find_box(&frame, gishur_id_make(3U), NULL, &spacer), __LINE__);
    check_near(spacer.x, 46.0f, __LINE__);
    check_near(spacer.y, -6.0f, __LINE__);
    check_near(spacer.width, 242.0f, __LINE__);
    check(strcmp(gishur_status_name(GISHUR_OK), "ok") == 0, __LINE__);

    gishur_rect spacer_vis = {0};
    check(gishur_ctx_node_visible_rect(ctx, gishur_node_idx_make(2U), NULL, &spacer_vis), __LINE__);
    check_near(spacer_vis.x, 46.0f, __LINE__);
    check_near(spacer_vis.y, 0.0f, __LINE__);
    check_near(spacer_vis.height, 14.0f, __LINE__);
    gishur_hit_result hit = {0};
    check(gishur_ctx_hit_test(ctx, 60.0f, 5.0f, NULL, &hit), __LINE__);
    check(hit.id.value == 3U, __LINE__);
    check(gishur_ctx_hit_test_all(ctx, 60.0f, 5.0f, NULL, NULL, 0U) == 2U, __LINE__);

    gishur_track_spec tracks[2] = {
        {
            .kind = GISHUR_TRACK_FIXED,
            .preferred_size = 80.0f,
            .flags = GISHUR_TRACK_VISIBLE,
        },
        {
            .kind = GISHUR_TRACK_GROW,
            .min_size = 40.0f,
            .max_size = 300.0f,
            .weight = 1.0f,
            .flags = GISHUR_TRACK_VISIBLE,
        },
    };
    float widths[2] = {0};
    check(gishur_tracks_solve_weighted(tracks, 2U, 200.0f, 0.0f, widths) == GISHUR_OK, __LINE__);
    check_near(widths[0], 80.0f, __LINE__);
    check_near(widths[1], 120.0f, __LINE__);

    gishur_sliver_spec sliver = {
        .total_items = 10000ULL,
        .item_extent = 24.0,
        .viewport_origin = 2400.0,
        .viewport_extent = 240.0f,
        .overscan = 2U,
    };
    gishur_sliver_window win = {0};
    check(gishur_sliver_compute_window(&sliver, &win) == GISHUR_OK, __LINE__);
    check(win.visible_count == 14U, __LINE__);

    free(raw);
    printf("test_install_c11: ok\n");
    return 0;
}
