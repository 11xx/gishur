#ifdef __clang__
#pragma STDC FP_CONTRACT OFF
#endif
#ifdef __FAST_MATH__
#error "gishur_table_impl requires deterministic IEEE-754 math (no -ffast-math)"
#endif

#include "table_adapter.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "gishur.h"

enum {
    L0_TBL_MAX_COLS = 32,
    L0_TBL_CELL_CAP = 2048,
};

static gishur_track_priority map_priority(muz_col_priority prio) {
    switch (prio) {
    case MUZ_PRIO_KEEP:
        return GISHUR_TRACK_KEEP;
    case MUZ_PRIO_NORMAL:
        return GISHUR_TRACK_NORMAL;
    case MUZ_PRIO_HIDE_EARLY:
        return GISHUR_TRACK_HIDE_EARLY;
    }
    return GISHUR_TRACK_NORMAL;
}

static bool fill_track_specs(const muz_column_spec *cols, uint32_t col_count, gishur_track_spec *out_specs) {
    if (col_count > L0_TBL_MAX_COLS) {
        return false;
    }
    for (uint32_t i = 0U; i < col_count; i++) {
        uint32_t flags = 0U;
        if (cols[i].default_visible) {
            flags |= GISHUR_TRACK_VISIBLE;
        }
        if (cols[i].responsive_absorber) {
            flags |= GISHUR_TRACK_ABSORBER;
        }
        out_specs[i] = (gishur_track_spec){
            .kind = (cols[i].track_kind == MUZ_TRACK_GROW) ? GISHUR_TRACK_GROW : GISHUR_TRACK_FIXED,
            .priority = map_priority(cols[i].priority),
            .drop_rank = cols[i].drop_rank,
            .min_size = (float)cols[i].min_width,
            .preferred_size = (float)cols[i].preferred_width,
            .max_size = (float)cols[i].max_width,
            .weight = cols[i].track_weight,
            .flags = flags,
        };
    }
    return true;
}

static bool l0_solve_responsive(const muz_column_spec *cols, uint32_t col_count, int32_t available_width,
                                int32_t *out_widths, bool *out_shown, bool *out_needs_hscroll) {
    gishur_track_spec specs[L0_TBL_MAX_COLS];
    if (!fill_track_specs(cols, col_count, specs)) {
        return false;
    }
    return gishur_tracks_solve_responsive(specs, col_count, available_width, out_widths, out_shown,
                                          out_needs_hscroll) == GISHUR_OK;
}

static bool l0_solve_weighted_tracks(const muz_column_spec *cols, uint32_t col_count, float available_width,
                                     float *out_widths) {
    gishur_track_spec specs[L0_TBL_MAX_COLS];
    if (!fill_track_specs(cols, col_count, specs)) {
        return false;
    }
    return gishur_tracks_solve_weighted(specs, col_count, available_width, 0.0f, out_widths) == GISHUR_OK;
}

static bool l0_layout_sliver(const muz_column_spec *cols, uint32_t col_count, const float *col_widths,
                             const muz_sliver_request *req, muz_cell_box *out_cells, uint32_t cell_cap,
                             muz_sliver_result *out_res) {
    (void)cols;
    if (cell_cap > L0_TBL_CELL_CAP) {
        cell_cap = L0_TBL_CELL_CAP;
    }
    gishur_sliver_spec spec = {
        .total_items = req->total_rows,
        .item_extent = req->row_height,
        .viewport_origin = req->scroll_y,
        .viewport_extent = req->viewport_h,
        .overscan = req->overscan,
    };

    gishur_sliver_cell cells[L0_TBL_CELL_CAP];
    gishur_sliver_window win = {0};
    uint32_t emitted = 0U;
    uint64_t work_units = 0U;
    if (gishur_sliver_emit_grid(&spec, col_widths, col_count, 0.0f, cells, cell_cap, &win, &emitted, &work_units) !=
        GISHUR_OK) {
        return false;
    }

    for (uint32_t i = 0U; i < emitted; i++) {
        out_cells[i] = (muz_cell_box){
            .row_index = cells[i].item_index,
            .col_index = cells[i].track_index,
            .x = cells[i].x,
            .y = cells[i].y,
            .w = cells[i].width,
            .h = cells[i].height,
        };
    }

    *out_res = (muz_sliver_result){
        .first_row = win.first_item,
        .last_row = win.last_item,
        .rows_materialized = win.visible_count,
        .cells_emitted = emitted,
        .work_units = work_units,
        .clamped_scroll_y = win.clamped_origin,
    };
    return true;
}

const muz_table_ops *gishur_dense_table_ops(void) {
    static const muz_table_ops ops = {
        .solve_responsive = l0_solve_responsive,
        .solve_weighted_tracks = l0_solve_weighted_tracks,
        .layout_sliver = l0_layout_sliver,
    };
    return &ops;
}
