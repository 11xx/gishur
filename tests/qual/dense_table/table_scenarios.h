/* Generated from table_spec.json by gen_dense_table.py; do not edit by hand. */
#ifndef TABLE_SCENARIOS_H
#define TABLE_SCENARIOS_H

#include "table_adapter.h"

enum {
    MUZ_COL_COUNT = 9,
    MUZ_VIEWPORT_COUNT = 8,
    MUZ_RESIZE_COUNT = 4,
    MUZ_SLIVER_COUNT = 6,
    MUZ_BENCH_FRAMES = 2000,
};

static const muz_column_spec muz_columns[MUZ_COL_COUNT] = {
    {
        .logical_index = 1u,
        .drop_rank = 2u,
        .key = "track",
        .min_width = 36,
        .preferred_width = 48,
        .max_width = 72,
        .priority = MUZ_PRIO_HIDE_EARLY,
        .track_kind = MUZ_TRACK_FIXED,
        .track_weight = 0.0f,
        .responsive_absorber = false,
        .default_visible = true,
    },
    {
        .logical_index = 7u,
        .drop_rank = 6u,
        .key = "cover",
        .min_width = 20,
        .preferred_width = 36,
        .max_width = 64,
        .priority = MUZ_PRIO_NORMAL,
        .track_kind = MUZ_TRACK_FIXED,
        .track_weight = 0.0f,
        .responsive_absorber = false,
        .default_visible = true,
    },
    {
        .logical_index = 2u,
        .drop_rank = 8u,
        .key = "title",
        .min_width = 160,
        .preferred_width = 360,
        .max_width = 900,
        .priority = MUZ_PRIO_KEEP,
        .track_kind = MUZ_TRACK_GROW,
        .track_weight = 3.0f,
        .responsive_absorber = true,
        .default_visible = true,
    },
    {
        .logical_index = 3u,
        .drop_rank = 5u,
        .key = "album",
        .min_width = 80,
        .preferred_width = 180,
        .max_width = 500,
        .priority = MUZ_PRIO_NORMAL,
        .track_kind = MUZ_TRACK_GROW,
        .track_weight = 1.5f,
        .responsive_absorber = false,
        .default_visible = true,
    },
    {
        .logical_index = 4u,
        .drop_rank = 7u,
        .key = "artist",
        .min_width = 80,
        .preferred_width = 160,
        .max_width = 500,
        .priority = MUZ_PRIO_NORMAL,
        .track_kind = MUZ_TRACK_GROW,
        .track_weight = 1.5f,
        .responsive_absorber = false,
        .default_visible = true,
    },
    {
        .logical_index = 5u,
        .drop_rank = 3u,
        .key = "duration",
        .min_width = 48,
        .preferred_width = 70,
        .max_width = 96,
        .priority = MUZ_PRIO_HIDE_EARLY,
        .track_kind = MUZ_TRACK_FIXED,
        .track_weight = 0.0f,
        .responsive_absorber = false,
        .default_visible = true,
    },
    {
        .logical_index = 6u,
        .drop_rank = 1u,
        .key = "year",
        .min_width = 40,
        .preferred_width = 58,
        .max_width = 80,
        .priority = MUZ_PRIO_HIDE_EARLY,
        .track_kind = MUZ_TRACK_FIXED,
        .track_weight = 0.0f,
        .responsive_absorber = false,
        .default_visible = true,
    },
    {
        .logical_index = 8u,
        .drop_rank = 0u,
        .key = "date",
        .min_width = 60,
        .preferred_width = 96,
        .max_width = 140,
        .priority = MUZ_PRIO_HIDE_EARLY,
        .track_kind = MUZ_TRACK_FIXED,
        .track_weight = 0.0f,
        .responsive_absorber = false,
        .default_visible = false,
    },
    {
        .logical_index = 0u,
        .drop_rank = 4u,
        .key = "rating",
        .min_width = 56,
        .preferred_width = 96,
        .max_width = 120,
        .priority = MUZ_PRIO_HIDE_EARLY,
        .track_kind = MUZ_TRACK_FIXED,
        .track_weight = 0.0f,
        .responsive_absorber = false,
        .default_visible = true,
    },
};

typedef struct muz_responsive_golden {
    int32_t viewport_width;
    bool needs_hscroll;
    int32_t widths[MUZ_COL_COUNT];
    bool shown[MUZ_COL_COUNT];
} muz_responsive_golden;

static const muz_responsive_golden muz_responsive_cases[MUZ_VIEWPORT_COUNT] = {
    {
        .viewport_width = 360,
        .needs_hscroll = false,
        .widths = {0, 36, 164, 0, 160, 0, 0, 0, 0},
        .shown = {false, true, true, false, true, false, false, false, false},
    },
    {
        .viewport_width = 540,
        .needs_hscroll = false,
        .widths = {0, 36, 164, 180, 160, 0, 0, 0, 0},
        .shown = {false, true, true, true, true, false, false, false, false},
    },
    {
        .viewport_width = 720,
        .needs_hscroll = false,
        .widths = {0, 36, 178, 180, 160, 70, 0, 0, 96},
        .shown = {false, true, true, true, true, true, false, false, true},
    },
    {
        .viewport_width = 960,
        .needs_hscroll = false,
        .widths = {48, 36, 312, 180, 160, 70, 58, 0, 96},
        .shown = {true, true, true, true, true, true, true, false, true},
    },
    {
        .viewport_width = 1280,
        .needs_hscroll = false,
        .widths = {48, 36, 632, 180, 160, 70, 58, 0, 96},
        .shown = {true, true, true, true, true, true, true, false, true},
    },
    {
        .viewport_width = 1920,
        .needs_hscroll = false,
        .widths = {48, 36, 1272, 180, 160, 70, 58, 0, 96},
        .shown = {true, true, true, true, true, true, true, false, true},
    },
    {
        .viewport_width = 2560,
        .needs_hscroll = false,
        .widths = {48, 36, 1912, 180, 160, 70, 58, 0, 96},
        .shown = {true, true, true, true, true, true, true, false, true},
    },
    {
        .viewport_width = 3440,
        .needs_hscroll = false,
        .widths = {48, 36, 2792, 180, 160, 70, 58, 0, 96},
        .shown = {true, true, true, true, true, true, true, false, true},
    },
};

typedef struct muz_weighted_golden {
    float viewport_width;
    float widths[MUZ_COL_COUNT];
} muz_weighted_golden;

static const muz_weighted_golden muz_weighted_cases[MUZ_VIEWPORT_COUNT] = {
    {
        .viewport_width = 360.0f,
        .widths =
            {
                48.000000f,
                36.000000f,
                160.000000f,
                80.000000f,
                80.000000f,
                70.000000f,
                58.000000f,
                0.000000f,
                96.000000f,
            },
    },
    {
        .viewport_width = 540.0f,
        .widths =
            {
                48.000000f,
                36.000000f,
                160.000000f,
                80.000000f,
                80.000000f,
                70.000000f,
                58.000000f,
                0.000000f,
                96.000000f,
            },
    },
    {
        .viewport_width = 720.0f,
        .widths =
            {
                48.000000f,
                36.000000f,
                206.000000f,
                103.000000f,
                103.000000f,
                70.000000f,
                58.000000f,
                0.000000f,
                96.000000f,
            },
    },
    {
        .viewport_width = 960.0f,
        .widths =
            {
                48.000000f,
                36.000000f,
                326.000000f,
                163.000000f,
                163.000000f,
                70.000000f,
                58.000000f,
                0.000000f,
                96.000000f,
            },
    },
    {
        .viewport_width = 1280.0f,
        .widths =
            {
                48.000000f,
                36.000000f,
                486.000000f,
                243.000000f,
                243.000000f,
                70.000000f,
                58.000000f,
                0.000000f,
                96.000000f,
            },
    },
    {
        .viewport_width = 1920.0f,
        .widths =
            {
                48.000000f,
                36.000000f,
                806.000000f,
                403.000000f,
                403.000000f,
                70.000000f,
                58.000000f,
                0.000000f,
                96.000000f,
            },
    },
    {
        .viewport_width = 2560.0f,
        .widths =
            {
                48.000000f,
                36.000000f,
                900.000000f,
                500.000000f,
                500.000000f,
                70.000000f,
                58.000000f,
                0.000000f,
                96.000000f,
            },
    },
    {
        .viewport_width = 3440.0f,
        .widths =
            {
                48.000000f,
                36.000000f,
                900.000000f,
                500.000000f,
                500.000000f,
                70.000000f,
                58.000000f,
                0.000000f,
                96.000000f,
            },
    },
};

typedef struct muz_resize_golden {
    const char *name;
    int32_t viewport_width;
    int32_t left_idx;
    int32_t right_idx;
    int32_t requested_left;
    int32_t expected_left;
    int32_t expected_right;
} muz_resize_golden;

static const muz_resize_golden muz_resize_cases[MUZ_RESIZE_COUNT] = {
    {
        .name = "grow_title_shrink_album",
        .viewport_width = 1280,
        .left_idx = 2,
        .right_idx = 3,
        .requested_left = 560,
        .expected_left = 560,
        .expected_right = 252,
    },
    {
        .name = "overgrow_title_clamp_album_min",
        .viewport_width = 1280,
        .left_idx = 2,
        .right_idx = 3,
        .requested_left = 900,
        .expected_left = 732,
        .expected_right = 80,
    },
    {
        .name = "shrink_title_clamp_self_min",
        .viewport_width = 1280,
        .left_idx = 2,
        .right_idx = 3,
        .requested_left = 80,
        .expected_left = 160,
        .expected_right = 652,
    },
    {
        .name = "last_visible_column_reverts",
        .viewport_width = 1280,
        .left_idx = 8,
        .right_idx = -1,
        .requested_left = 140,
        .expected_left = 96,
        .expected_right = 0,
    },
};

typedef struct muz_sliver_golden {
    const char *name;
    uint64_t total_rows;
    double row_height;
    float viewport_w;
    float viewport_h;
    uint32_t overscan;
    double scroll_y;
    uint64_t expected_first_row;
    uint64_t expected_last_row;
    uint32_t expected_materialized;
    float expected_first_y;
    float expected_last_y;
    double naive_f32_error;
} muz_sliver_golden;

static const muz_sliver_golden muz_sliver_cases[MUZ_SLIVER_COUNT] = {
    {
        .name = "rows_100k_top_default_20px",
        .total_rows = 100000ULL,
        .row_height = 20.000000,
        .viewport_w = 1280.0f,
        .viewport_h = 720.0f,
        .overscan = 4u,
        .scroll_y = 0.000000,
        .expected_first_row = 0ULL,
        .expected_last_row = 40ULL,
        .expected_materialized = 40u,
        .expected_first_y = 0.000000f,
        .expected_last_y = 780.000000f,
        .naive_f32_error = 0.000000,
    },
    {
        .name = "rows_100k_bottom_20px",
        .total_rows = 100000ULL,
        .row_height = 20.000000,
        .viewport_w = 1280.0f,
        .viewport_h = 720.0f,
        .overscan = 4u,
        .scroll_y = 1999280.250000,
        .expected_first_row = 99960ULL,
        .expected_last_row = 100000ULL,
        .expected_materialized = 40u,
        .expected_first_y = -80.000000f,
        .expected_last_y = 700.000000f,
        .naive_f32_error = 0.000000,
    },
    {
        .name = "rows_1m_past_16m_20px",
        .total_rows = 1000000ULL,
        .row_height = 20.000000,
        .viewport_w = 1280.0f,
        .viewport_h = 720.0f,
        .overscan = 4u,
        .scroll_y = 16777217.500000,
        .expected_first_row = 838856ULL,
        .expected_last_row = 838901ULL,
        .expected_materialized = 45u,
        .expected_first_y = -97.500000f,
        .expected_last_y = 782.500000f,
        .naive_f32_error = 0.500000,
    },
    {
        .name = "rows_1m_bottom_20px",
        .total_rows = 1000000ULL,
        .row_height = 20.000000,
        .viewport_w = 1280.0f,
        .viewport_h = 720.0f,
        .overscan = 4u,
        .scroll_y = 19999280.750000,
        .expected_first_row = 999960ULL,
        .expected_last_row = 1000000ULL,
        .expected_materialized = 40u,
        .expected_first_y = -80.000000f,
        .expected_last_y = 700.000000f,
        .naive_f32_error = 0.000000,
    },
    {
        .name = "rows_1m_odd_stride_23px_past_16m",
        .total_rows = 1000000ULL,
        .row_height = 23.000000,
        .viewport_w = 1920.0f,
        .viewport_h = 1080.0f,
        .overscan = 8u,
        .scroll_y = 22998900.250000,
        .expected_first_row = 999944ULL,
        .expected_last_row = 1000000ULL,
        .expected_materialized = 56u,
        .expected_first_y = -188.250000f,
        .expected_last_y = 1076.750000f,
        .naive_f32_error = 1.250000,
    },
    {
        .name = "rows_1m_tall_36px_past_33m",
        .total_rows = 1000000ULL,
        .row_height = 36.000000,
        .viewport_w = 2560.0f,
        .viewport_h = 1080.0f,
        .overscan = 8u,
        .scroll_y = 35998900.375000,
        .expected_first_row = 999961ULL,
        .expected_last_row = 1000000ULL,
        .expected_materialized = 39u,
        .expected_first_y = -304.375000f,
        .expected_last_y = 1063.625000f,
        .naive_f32_error = 0.375000,
    },
};

static const double MUZ_GATE_MAX_COORD_ERR = 0.0001;
static const double MUZ_GATE_MIN_NAIVE_F32_FAIL = 1.0;
static const double MUZ_GATE_MAX_TIME_RATIO = 1.35;
static const double MUZ_GATE_MAX_P99_US = 250.0;

#endif
