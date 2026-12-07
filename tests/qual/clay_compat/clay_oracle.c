#ifdef __clang__
#pragma STDC FP_CONTRACT OFF
#endif
#ifdef __FAST_MATH__
#error "clay_oracle requires deterministic IEEE-754 math (no -ffast-math)"
#endif

#include "clay_oracle.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "corpus_fixtures.h"

enum {
    ORACLE_MAX_DEPTH = 128,
    ORACLE_MAX_BOXES = 512,
    ORACLE_MAX_CLIPS = 64,
    ORACLE_MAX_TEXTS = 128,
    ORACLE_CLAY_ELEMENTS = 2048,
    ORACLE_CLIP_NONE = 0,
};

typedef struct open_frame {
    oracle_size_mode w_mode;
    oracle_size_mode h_mode;
    uint32_t child_clip;
    uint32_t box_index;
} open_frame;

typedef struct recorded_box {
    const char *id;
    uint32_t handle;
    uint32_t tag;
    int16_t z_index;
    uint32_t effective_clip;
    uint32_t text_count;
    uint32_t text_lines;
    oracle_rect box;
    oracle_rect clip;
    bool clipped;
} recorded_box;

typedef struct recorded_clip {
    uint32_t box_index;
    uint32_t parent_clip;
    oracle_rect rect;
} recorded_clip;

typedef struct recorded_text {
    uint32_t owner_box;
    uint32_t line_count;
} recorded_text;

typedef struct case_run {
    recorded_box boxes[ORACLE_MAX_BOXES];
    uint32_t box_count;
    recorded_clip clips[ORACLE_MAX_CLIPS];
    uint32_t clip_count;
    recorded_text texts[ORACLE_MAX_TEXTS];
    uint32_t text_count;
    uint32_t scroll_slots_used;
    bool clay_errored;
    char clay_error[256];
} case_run;

static float f32_max(float a, float b) {
    return a > b ? a : b;
}

static float f32_min(float a, float b) {
    return a < b ? a : b;
}

static oracle_rect intersect_rect(oracle_rect a, oracle_rect b) {
    float x0 = f32_max(a.x, b.x);
    float y0 = f32_max(a.y, b.y);
    float x1 = f32_min(a.x + a.w, b.x + b.w);
    float y1 = f32_min(a.y + a.h, b.y + b.h);
    return (oracle_rect){
        .x = x0,
        .y = y0,
        .w = f32_max(0.0f, x1 - x0),
        .h = f32_max(0.0f, y1 - y0),
    };
}

static float normalize_zero(float v) {
    return v == 0.0f ? 0.0f : v;
}

static void write_json_string(FILE *fp, const char *s, size_t len) {
    fputc('"', fp);
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '"') {
            fputs("\\\"", fp);
        } else if (c == '\\') {
            fputs("\\\\", fp);
        } else if (c == '\n') {
            fputs("\\n", fp);
        } else if (c == '\r') {
            fputs("\\r", fp);
        } else if (c == '\t') {
            fputs("\\t", fp);
        } else if (c < 0x20u) {
            (void)fprintf(fp, "\\u%04x", (unsigned)c);
        } else {
            fputc((int)c, fp);
        }
    }
    fputc('"', fp);
}

static bool replay_case_ops(oracle_backend *backend, const oracle_case *tc, case_run *run) {
    open_frame stack[ORACLE_MAX_DEPTH];
    uint32_t depth = 0;

    for (uint32_t i = 0; i < tc->op_count; i++) {
        const oracle_op *op = &tc->ops[i];
        if (op->kind == ORACLE_OP_OPEN) {
            if (depth >= ORACLE_MAX_DEPTH || run->box_count >= ORACLE_MAX_BOXES) {
                return false;
            }
            uint32_t parent_clip = depth > 0 ? stack[depth - 1].child_clip : ORACLE_CLIP_NONE;
            uint32_t own_clip = parent_clip;
            if (op->attach_to != ORACLE_ATTACH_NONE && op->clip_to == ORACLE_CLIP_TO_NONE) {
                own_clip = ORACLE_CLIP_NONE;
            }
            uint32_t handle = oracle_backend_open_box(backend, op);
            uint32_t bi = run->box_count++;
            run->boxes[bi] = (recorded_box){
                .id = op->id,
                .handle = handle,
                .tag = op->tag,
                .z_index = op->z_index,
                .effective_clip = own_clip,
            };

            uint32_t child_clip = own_clip;
            if (op->clip_x || op->clip_y) {
                if (run->clip_count >= ORACLE_MAX_CLIPS) {
                    return false;
                }
                uint32_t ci = run->clip_count++;
                run->clips[ci] = (recorded_clip){
                    .box_index = bi,
                    .parent_clip = own_clip,
                };
                child_clip = ci + 1u;
            }
            stack[depth++] = (open_frame){
                .w_mode = op->w.mode,
                .h_mode = op->h.mode,
                .child_clip = child_clip,
                .box_index = bi,
            };
        } else if (op->kind == ORACLE_OP_CLOSE) {
            if (depth == 0) {
                return false;
            }
            depth--;
            oracle_backend_close_box(backend, stack[depth].w_mode, stack[depth].h_mode);
        } else {
            if (depth == 0 || run->text_count >= ORACLE_MAX_TEXTS) {
                return false;
            }
            oracle_backend_emit_text(backend, op);
            run->texts[run->text_count++] = (recorded_text){
                .owner_box = stack[depth - 1].box_index,
            };
        }
    }
    return depth == 0;
}

static bool resolve_case_results(const oracle_backend *backend, const oracle_case *tc, case_run *run) {
    oracle_rect viewport = {.x = 0.0f, .y = 0.0f, .w = tc->viewport_w, .h = tc->viewport_h};

    for (uint32_t i = 0; i < run->box_count; i++) {
        if (!oracle_backend_query_box(backend, run->boxes[i].handle, &run->boxes[i].box)) {
            (void)fprintf(stderr, "error: case %s missing box %s\n", tc->name, run->boxes[i].id);
            return false;
        }
    }

    for (uint32_t ci = 0; ci < run->clip_count; ci++) {
        oracle_rect rect = run->boxes[run->clips[ci].box_index].box;
        if (run->clips[ci].parent_clip != ORACLE_CLIP_NONE) {
            rect = intersect_rect(rect, run->clips[run->clips[ci].parent_clip - 1u].rect);
        } else {
            rect = intersect_rect(rect, viewport);
        }
        run->clips[ci].rect = rect;
    }

    for (uint32_t i = 0; i < run->box_count; i++) {
        recorded_box *b = &run->boxes[i];
        if (b->effective_clip != ORACLE_CLIP_NONE) {
            b->clip = run->clips[b->effective_clip - 1u].rect;
            b->clipped = true;
        } else {
            b->clip = viewport;
            b->clipped = false;
        }
    }

    uint32_t text_count = oracle_backend_text_count(backend);
    uint32_t limit = text_count < run->text_count ? text_count : run->text_count;
    for (uint32_t ti = 0; ti < limit; ti++) {
        uint32_t lc = oracle_backend_text_line_count(backend, ti);
        run->texts[ti].line_count = lc;
        run->boxes[run->texts[ti].owner_box].text_count++;
        run->boxes[run->texts[ti].owner_box].text_lines += lc;
    }

    run->scroll_slots_used = oracle_backend_scroll_slots_used(backend);
    return true;
}

static void emit_case_tsv(FILE *fp, const oracle_case *tc, const case_run *run) {
    for (uint32_t i = 0; i < run->box_count; i++) {
        const recorded_box *b = &run->boxes[i];
        (void)fprintf(
            fp, "%s\t%s\t%u\t%d\t%.4f\t%.4f\t%.4f\t%.4f\t%.4f\t%.4f\t%.4f\t%.4f\t%u\t%u\t%u\n", tc->name, b->id, b->tag,
            (int)b->z_index, (double)normalize_zero(b->box.x), (double)normalize_zero(b->box.y),
            (double)normalize_zero(b->box.w), (double)normalize_zero(b->box.h), (double)normalize_zero(b->clip.x),
            (double)normalize_zero(b->clip.y), (double)normalize_zero(b->clip.w), (double)normalize_zero(b->clip.h),
            b->clipped ? 1u : 0u, b->text_lines, tc->clay_compat ? 1u : 0u);
    }
}

static void emit_case_json(FILE *fp, const oracle_backend *backend, const oracle_case *tc, const case_run *run,
                           bool trailing_comma) {
    (void)fprintf(fp, "    {\n");
    (void)fprintf(fp, "      \"name\": ");
    write_json_string(fp, tc->name, strlen(tc->name));
    (void)fprintf(fp, ",\n      \"category\": ");
    write_json_string(fp, tc->category, strlen(tc->category));
    (void)fprintf(fp, ",\n      \"clay_compat\": %s,\n", tc->clay_compat ? "true" : "false");
    (void)fprintf(fp, "      \"divergence_reason\": ");
    write_json_string(fp, tc->divergence_reason, strlen(tc->divergence_reason));
    (void)fprintf(fp, ",\n      \"viewport\": {\"w\": %.4f, \"h\": %.4f},\n", (double)tc->viewport_w,
                  (double)tc->viewport_h);
    (void)fprintf(fp, "      \"clip_containers_declared\": %u,\n", run->clip_count);
    (void)fprintf(fp, "      \"clay_scroll_slots_used\": %u,\n", run->scroll_slots_used);
    (void)fprintf(fp, "      \"clay_errored\": %s,\n", run->clay_errored ? "true" : "false");
    (void)fprintf(fp, "      \"clay_error\": ");
    write_json_string(fp, run->clay_error, strlen(run->clay_error));
    (void)fprintf(fp, ",\n      \"boxes\": [\n");

    for (uint32_t i = 0; i < run->box_count; i++) {
        const recorded_box *b = &run->boxes[i];
        (void)fprintf(fp, "        {\"id\": ");
        write_json_string(fp, b->id, strlen(b->id));
        (void)fprintf(fp,
                      ", \"tag\": %u, \"z\": %d, \"x\": %.4f, \"y\": %.4f, \"w\": %.4f, \"h\": %.4f, "
                      "\"clip_x\": %.4f, \"clip_y\": %.4f, \"clip_w\": %.4f, \"clip_h\": %.4f, "
                      "\"clipped\": %s, \"text_lines\": %u}%s\n",
                      b->tag, (int)b->z_index, (double)normalize_zero(b->box.x), (double)normalize_zero(b->box.y),
                      (double)normalize_zero(b->box.w), (double)normalize_zero(b->box.h),
                      (double)normalize_zero(b->clip.x), (double)normalize_zero(b->clip.y),
                      (double)normalize_zero(b->clip.w), (double)normalize_zero(b->clip.h),
                      b->clipped ? "true" : "false", b->text_lines, i + 1u < run->box_count ? "," : "");
    }

    (void)fprintf(fp, "      ],\n      \"texts\": [\n");
    uint32_t text_count = oracle_backend_text_count(backend);
    uint32_t limit = text_count < run->text_count ? text_count : run->text_count;
    for (uint32_t ti = 0; ti < limit; ti++) {
        const char *owner = run->boxes[run->texts[ti].owner_box].id;
        uint32_t lc = run->texts[ti].line_count;
        (void)fprintf(fp, "        {\"owner_id\": ");
        write_json_string(fp, owner, strlen(owner));
        (void)fprintf(fp, ", \"line_count\": %u, \"lines\": [", lc);
        for (uint32_t li = 0; li < lc; li++) {
            const char *chars = NULL;
            uint32_t len = 0;
            float lw = 0.0f;
            float lh = 0.0f;
            if (oracle_backend_text_line_info(backend, ti, li, &chars, &len, &lw, &lh)) {
                (void)fprintf(fp, "%s{\"text\": ", li > 0 ? ", " : "");
                write_json_string(fp, chars, len);
                (void)fprintf(fp, ", \"w\": %.4f, \"h\": %.4f}", (double)normalize_zero(lw),
                              (double)normalize_zero(lh));
            }
        }
        (void)fprintf(fp, "]}%s\n", ti + 1u < limit ? "," : "");
    }
    (void)fprintf(fp, "      ]\n    }%s\n", trailing_comma ? "," : "");
}

int main(int argc, char **argv) {
    const char *tsv_path = argc > 1 ? argv[1] : "golden.tsv";
    const char *json_path = argc > 2 ? argv[2] : "golden.json";

    oracle_backend *backend = oracle_backend_open(ORACLE_CLAY_ELEMENTS);
    if (backend == NULL) {
        (void)fprintf(stderr, "error: failed to initialize Clay backend\n");
        return 1;
    }

    FILE *tsv_fp = fopen(tsv_path, "wb");
    if (tsv_fp == NULL) {
        (void)fprintf(stderr, "error: failed to open %s\n", tsv_path);
        oracle_backend_close(backend);
        return 1;
    }
    FILE *json_fp = fopen(json_path, "wb");
    if (json_fp == NULL) {
        (void)fprintf(stderr, "error: failed to open %s\n", json_path);
        (void)fclose(tsv_fp);
        oracle_backend_close(backend);
        return 1;
    }

    (void)fprintf(tsv_fp,
                  "case\tid\ttag\tz\tx\ty\tw\th\tclip_x\tclip_y\tclip_w\tclip_h\tclipped\tlines\tclay_compat\n");
    (void)fprintf(json_fp, "{\n  \"oracle\": \"layout0\",\n  \"case_count\": %u,\n  \"cases\": [\n",
                  (unsigned)ORACLE_CORPUS_CASE_COUNT);

    uint32_t total_boxes = 0;
    uint32_t total_texts = 0;
    int exit_code = 0;

    for (uint32_t idx = 0; idx < (uint32_t)ORACLE_CORPUS_CASE_COUNT; idx++) {
        const oracle_case *tc = &oracle_corpus_cases[idx];
        case_run run = {0};

        if (!oracle_backend_begin_case(backend, tc->viewport_w, tc->viewport_h) ||
            !replay_case_ops(backend, tc, &run)) {
            (void)fprintf(stderr, "error: case %s replay failed (%s)\n", tc->name, oracle_backend_error(backend));
            exit_code = 1;
            break;
        }
        bool ended_ok = oracle_backend_end_case(backend);
        if (!ended_ok) {
            run.clay_errored = true;
            const char *err = oracle_backend_error(backend);
            (void)snprintf(run.clay_error, sizeof run.clay_error, "%s", err != NULL ? err : "unknown");
            if (tc->clay_compat) {
                (void)fprintf(stderr, "error: clay_compat case %s failed (%s)\n", tc->name, run.clay_error);
                exit_code = 1;
                break;
            }
        }
        if (!resolve_case_results(backend, tc, &run)) {
            (void)fprintf(stderr, "error: case %s box resolution failed\n", tc->name);
            exit_code = 1;
            break;
        }

        emit_case_tsv(tsv_fp, tc, &run);
        emit_case_json(json_fp, backend, tc, &run, idx + 1u < (uint32_t)ORACLE_CORPUS_CASE_COUNT);
        total_boxes += run.box_count;
        total_texts += run.text_count;
    }

    (void)fprintf(json_fp, "  ]\n}\n");
    (void)fclose(json_fp);
    (void)fclose(tsv_fp);
    oracle_backend_close(backend);

    if (exit_code == 0) {
        (void)printf("clay_oracle: %u cases, %u golden boxes, %u text blocks -> %s, %s\n",
                     (unsigned)ORACLE_CORPUS_CASE_COUNT, total_boxes, total_texts, tsv_path, json_path);
    }
    return exit_code;
}
