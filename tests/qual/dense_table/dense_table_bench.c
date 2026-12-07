#define _POSIX_C_SOURCE 199309L

#ifdef __clang__
#pragma STDC FP_CONTRACT OFF
#endif
#ifdef __FAST_MATH__
#error "muzaiten_bench requires deterministic IEEE-754 math (no -ffast-math)"
#endif

#include "table_adapter.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "gishur.h"
#include "table_scenarios.h"

enum {
    MUZ_CELL_CAP = 2048,
};

static uint64_t now_ns(void) {
    struct timespec ts = {0};
    (void)clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * UINT64_C(1000000000) + (uint64_t)ts.tv_nsec;
}

static bool verify_column_policies(const muz_table_ops *ops) {
    for (uint32_t vi = 0; vi < MUZ_VIEWPORT_COUNT; vi++) {
        const muz_responsive_golden *rg = &muz_responsive_cases[vi];
        int32_t widths[MUZ_COL_COUNT] = {0};
        bool shown[MUZ_COL_COUNT] = {0};
        bool hscroll = false;
        if (!ops->solve_responsive(muz_columns, MUZ_COL_COUNT, rg->viewport_width, widths, shown, &hscroll)) {
            return false;
        }
        if (hscroll != rg->needs_hscroll) {
            (void)fprintf(stderr, "FAIL responsive hscroll at vw=%d\n", rg->viewport_width);
            return false;
        }
        for (uint32_t c = 0; c < MUZ_COL_COUNT; c++) {
            if (shown[c] != rg->shown[c] || widths[c] != rg->widths[c]) {
                (void)fprintf(stderr, "FAIL responsive vw=%d col=%s got=(%d,%d) exp=(%d,%d)\n", rg->viewport_width,
                              muz_columns[c].key, (int)shown[c], widths[c], (int)rg->shown[c], rg->widths[c]);
                return false;
            }
        }

        const muz_weighted_golden *wg = &muz_weighted_cases[vi];
        float w_out[MUZ_COL_COUNT] = {0};
        if (!ops->solve_weighted_tracks(muz_columns, MUZ_COL_COUNT, wg->viewport_width, w_out)) {
            return false;
        }
        for (uint32_t c = 0; c < MUZ_COL_COUNT; c++) {
            double err = fabs((double)w_out[c] - (double)wg->widths[c]);
            if (err > 1e-3) {
                (void)fprintf(stderr, "FAIL weighted vw=%.0f col=%s got=%.4f exp=%.4f\n", (double)wg->viewport_width,
                              muz_columns[c].key, (double)w_out[c], (double)wg->widths[c]);
                return false;
            }
        }
    }
    return true;
}

static bool verify_neighbor_resizer(const muz_table_ops *ops) {
    for (uint32_t i = 0; i < MUZ_RESIZE_COUNT; i++) {
        const muz_resize_golden *rc = &muz_resize_cases[i];
        int32_t widths[MUZ_COL_COUNT] = {0};
        bool shown[MUZ_COL_COUNT] = {0};
        bool hscroll = false;
        if (!ops->solve_responsive(muz_columns, MUZ_COL_COUNT, rc->viewport_width, widths, shown, &hscroll)) {
            return false;
        }

        int32_t old_left = widths[rc->left_idx];
        int32_t new_left = old_left;
        int32_t new_right = 0;
        if (rc->right_idx >= 0) {
            if (gishur_tracks_resize_pair(old_left, muz_columns[rc->left_idx].min_width, widths[rc->right_idx],
                                          muz_columns[rc->right_idx].min_width, rc->requested_left, &new_left,
                                          &new_right) != GISHUR_OK) {
                return false;
            }
        }
        if (new_left != rc->expected_left || new_right != rc->expected_right) {
            (void)fprintf(stderr, "FAIL neighbor_resize %s got=(%d,%d) exp=(%d,%d)\n", rc->name, new_left, new_right,
                          rc->expected_left, rc->expected_right);
            return false;
        }
    }
    return true;
}

static bool verify_sliver_precision(const muz_table_ops *ops) {
    muz_cell_box cells[MUZ_CELL_CAP];
    bool saw_naive_failure = false;

    for (uint32_t i = 0; i < MUZ_SLIVER_COUNT; i++) {
        const muz_sliver_golden *sg = &muz_sliver_cases[i];
        float col_w[MUZ_COL_COUNT] = {0};
        if (!ops->solve_weighted_tracks(muz_columns, MUZ_COL_COUNT, sg->viewport_w, col_w)) {
            return false;
        }
        muz_sliver_request req = {
            .total_rows = sg->total_rows,
            .row_height = sg->row_height,
            .viewport_w = sg->viewport_w,
            .viewport_h = sg->viewport_h,
            .overscan = sg->overscan,
            .scroll_y = sg->scroll_y,
        };
        muz_sliver_result res = {0};
        if (!ops->layout_sliver(muz_columns, MUZ_COL_COUNT, col_w, &req, cells, MUZ_CELL_CAP, &res)) {
            (void)fprintf(stderr, "FAIL sliver layout %s\n", sg->name);
            return false;
        }
        uint32_t max_rows = (uint32_t)ceil((double)sg->viewport_h / sg->row_height) + 1u + 2u * sg->overscan;
        if (res.first_row != sg->expected_first_row || res.last_row != sg->expected_last_row ||
            res.rows_materialized != sg->expected_materialized || res.rows_materialized > max_rows) {
            (void)fprintf(stderr, "FAIL sliver window %s got=[%llu,%llu) exp=[%llu,%llu)\n", sg->name,
                          (unsigned long long)res.first_row, (unsigned long long)res.last_row,
                          (unsigned long long)sg->expected_first_row, (unsigned long long)sg->expected_last_row);
            return false;
        }

        double max_err = 0.0;
        double max_naive_err = 0.0;
        double max_stride_err = 0.0;
        uint32_t cols_per_row = res.rows_materialized > 0 ? res.cells_emitted / res.rows_materialized : 0u;
        for (uint32_t row_i = 0; row_i < res.rows_materialized; row_i++) {
            const muz_cell_box *cell = &cells[row_i * cols_per_row];
            double exact_y = (double)cell->row_index * sg->row_height - res.clamped_scroll_y;
            double err = fabs((double)cell->y - exact_y);
            if (err > max_err) {
                max_err = err;
            }
            float naive_y = (float)((double)cell->row_index * sg->row_height) - (float)res.clamped_scroll_y;
            double nerr = fabs((double)naive_y - exact_y);
            if (nerr > max_naive_err) {
                max_naive_err = nerr;
            }
            if (row_i > 0) {
                float prev_y = cells[(row_i - 1u) * cols_per_row].y;
                double serr = fabs((double)(cell->y - prev_y) - sg->row_height);
                if (serr > max_stride_err) {
                    max_stride_err = serr;
                }
            }
        }
        if (max_naive_err >= MUZ_GATE_MIN_NAIVE_F32_FAIL) {
            saw_naive_failure = true;
        }
        if (max_err > MUZ_GATE_MAX_COORD_ERR || max_stride_err > MUZ_GATE_MAX_COORD_ERR) {
            (void)fprintf(stderr, "FAIL coord precision %s err=%.6f stride_err=%.6f\n", sg->name, max_err,
                          max_stride_err);
            return false;
        }
        (void)printf("  [sliver] %-32s rows=%-7llu vis=%2u cells=%3u err=%.6fpx naive_f32_err=%.3fpx\n", sg->name,
                     (unsigned long long)sg->total_rows, res.rows_materialized, res.cells_emitted, max_err,
                     max_naive_err);
    }

    if (!saw_naive_failure) {
        (void)fprintf(stderr, "FAIL precision witness: naive f32 did not exceed %.1fpx failure floor\n",
                      MUZ_GATE_MIN_NAIVE_F32_FAIL);
        return false;
    }
    return true;
}

static int cmp_u64(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a;
    uint64_t y = *(const uint64_t *)b;
    return x < y ? -1 : (x > y ? 1 : 0);
}

static bool run_scaling_benchmark(const muz_table_ops *ops, uint64_t total_rows, double *out_median_us,
                                  double *out_p99_us, uint64_t *out_work_units, uint64_t *out_sink) {
    uint64_t *samples = calloc(MUZ_BENCH_FRAMES, sizeof *samples);
    if (samples == NULL) {
        return false;
    }
    muz_cell_box cells[MUZ_CELL_CAP];
    float col_w[MUZ_COL_COUNT] = {0};
    if (!ops->solve_weighted_tracks(muz_columns, MUZ_COL_COUNT, 1280.0f, col_w)) {
        free(samples);
        return false;
    }

    double max_scroll = (double)total_rows * 20.0 - 720.0;
    uint64_t sink = 0;
    uint64_t total_work = 0;
    /* Start past row 1000 so every frame exercises full 2*overscan (not clamped at row 0). */
    double min_scroll = 20000.0;
    double span = max_scroll - min_scroll - 20000.0;

    for (uint32_t f = 0; f < MUZ_BENCH_FRAMES; f++) {
        double frac = (double)((f * 2654435761u) & 0xffffu) / 65536.0;
        muz_sliver_request req = {
            .total_rows = total_rows,
            .row_height = 20.0,
            .viewport_w = 1280.0f,
            .viewport_h = 720.0f,
            .overscan = 4u,
            .scroll_y = min_scroll + frac * span + 0.25,
        };
        muz_sliver_result res = {0};
        uint64_t t0 = now_ns();
        bool ok = ops->layout_sliver(muz_columns, MUZ_COL_COUNT, col_w, &req, cells, MUZ_CELL_CAP, &res);
        uint64_t t1 = now_ns();
        if (!ok) {
            free(samples);
            return false;
        }
        samples[f] = t1 - t0;
        total_work += res.work_units;
        sink += (uint64_t)res.cells_emitted + (uint64_t)(cells[0].y > -1000.0f);
    }

    qsort(samples, MUZ_BENCH_FRAMES, sizeof *samples, cmp_u64);
    *out_median_us = (double)samples[MUZ_BENCH_FRAMES / 2] / 1000.0;
    *out_p99_us = (double)samples[(MUZ_BENCH_FRAMES * 99) / 100] / 1000.0;
    *out_work_units = total_work / MUZ_BENCH_FRAMES;
    *out_sink = sink;
    free(samples);
    return true;
}

int main(int argc, char **argv) {
    bool skip_timing_gate = argc > 1 && strcmp(argv[1], "--skip-timing") == 0;
    const muz_table_ops *ops = gishur_dense_table_ops();

    if (!verify_column_policies(ops)) {
        return 1;
    }
    (void)printf("[PASS] column policies: %u viewports (responsive + weighted tracks)\n", (unsigned)MUZ_VIEWPORT_COUNT);

    if (!verify_neighbor_resizer(ops)) {
        return 1;
    }
    (void)printf("[PASS] neighbor resizer: %u drag-trade cases\n", (unsigned)MUZ_RESIZE_COUNT);

    if (!verify_sliver_precision(ops)) {
        return 1;
    }
    (void)printf("[PASS] sliver large-coordinate precision (>16M px & >33M px, naive f32 failure witnessed)\n");

    double med_100k = 0.0, p99_100k = 0.0;
    double med_1m = 0.0, p99_1m = 0.0;
    uint64_t work_100k = 0, work_1m = 0;
    uint64_t sink_a = 0, sink_b = 0;

    if (!run_scaling_benchmark(ops, 100000ULL, &med_100k, &p99_100k, &work_100k, &sink_a) ||
        !run_scaling_benchmark(ops, 1000000ULL, &med_1m, &p99_1m, &work_1m, &sink_b)) {
        (void)fprintf(stderr, "FAIL scaling benchmark execution\n");
        return 1;
    }

    double work_ratio = work_100k > 0 ? (double)work_1m / (double)work_100k : 0.0;
    double time_ratio = med_100k > 0.0 ? med_1m / med_100k : 0.0;
    (void)printf("[bench] 100k rows: work=%llu/frame med=%.3fus p99=%.3fus (sink=%llu)\n",
                 (unsigned long long)work_100k, med_100k, p99_100k, (unsigned long long)sink_a);
    (void)printf("[bench] 1M   rows: work=%llu/frame med=%.3fus p99=%.3fus (sink=%llu)\n", (unsigned long long)work_1m,
                 med_1m, p99_1m, (unsigned long long)sink_b);
    (void)printf("[bench] scaling ratios (1M / 100k): work_ratio=%.4f time_ratio=%.4f\n", work_ratio, time_ratio);

    if (work_1m != work_100k) {
        (void)fprintf(stderr, "FAIL O(visible) work budget: 1M work (%llu) != 100k work (%llu)\n",
                      (unsigned long long)work_1m, (unsigned long long)work_100k);
        return 1;
    }
    if (!skip_timing_gate && (p99_1m > MUZ_GATE_MAX_P99_US || time_ratio > MUZ_GATE_MAX_TIME_RATIO)) {
        (void)fprintf(stderr, "FAIL O(visible) timing gate: p99=%.3fus (max %.1f) ratio=%.3f (max %.2f)\n", p99_1m,
                      MUZ_GATE_MAX_P99_US, time_ratio, MUZ_GATE_MAX_TIME_RATIO);
        return 1;
    }

    (void)printf("[PASS] O(visible) CPU work budget verified (%s)\n",
                 skip_timing_gate ? "work exact; timing skipped under sanitizer" : "work exact + timing gates");
    return 0;
}
