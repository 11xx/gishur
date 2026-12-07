/* Plug-in adapter contract for dense table qualification (tracks + sliver).
 * Coordinates in muz_cell_box are viewport-relative float(global_f64 - origin_f64).
 */

#ifndef DENSE_TABLE_ADAPTER_H
#define DENSE_TABLE_ADAPTER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum muz_col_priority {
    MUZ_PRIO_KEEP = 0,
    MUZ_PRIO_NORMAL = 1,
    MUZ_PRIO_HIDE_EARLY = 2,
} muz_col_priority;

typedef enum muz_track_kind {
    MUZ_TRACK_FIXED = 0,
    MUZ_TRACK_GROW = 1,
} muz_track_kind;

typedef struct muz_column_spec {
    uint32_t logical_index;
    uint32_t drop_rank;
    const char *key;
    int32_t min_width;
    int32_t preferred_width;
    int32_t max_width;
    muz_col_priority priority;
    muz_track_kind track_kind;
    float track_weight;
    bool responsive_absorber;
    bool default_visible;
} muz_column_spec;

typedef struct muz_sliver_request {
    uint64_t total_rows;
    double row_height;
    float viewport_w;
    float viewport_h;
    uint32_t overscan;
    double scroll_y;
} muz_sliver_request;

typedef struct muz_cell_box {
    uint64_t row_index;
    uint32_t col_index;
    float x;
    float y;
    float w;
    float h;
} muz_cell_box;

typedef struct muz_sliver_result {
    uint64_t first_row;
    uint64_t last_row;
    uint32_t rows_materialized;
    uint32_t cells_emitted;
    uint64_t work_units;
    double clamped_scroll_y;
} muz_sliver_result;

typedef struct muz_table_ops {
    bool (*solve_responsive)(const muz_column_spec *cols, uint32_t col_count, int32_t available_width,
                             int32_t *out_widths, bool *out_shown, bool *out_needs_hscroll);
    bool (*solve_weighted_tracks)(const muz_column_spec *cols, uint32_t col_count, float available_width,
                                  float *out_widths);
    bool (*layout_sliver)(const muz_column_spec *cols, uint32_t col_count, const float *col_widths,
                          const muz_sliver_request *req, muz_cell_box *out_cells, uint32_t cell_cap,
                          muz_sliver_result *out_res);
} muz_table_ops;

const muz_table_ops *layout0_dense_table_ops(void);

#ifdef __cplusplus
}
#endif

#endif
