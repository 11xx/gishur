#ifdef __clang__
#pragma STDC FP_CONTRACT OFF
#endif
#ifdef __FAST_MATH__
#error "gishur_oracle_impl requires deterministic IEEE-754 math (no -ffast-math)"
#endif

#include "clay_oracle.h"

#include <stdalign.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gishur.h"

enum {
    L0_ORACLE_MAX_NODES = 1024,
    L0_ORACLE_MAX_ATTACH = 256,
    L0_ORACLE_MAX_DEPTH = 128,
    L0_ORACLE_MAX_TEXTS = 128,
    L0_ORACLE_MAX_PARAS = 512,
    L0_ORACLE_MAX_LINES = 4096,
};

typedef struct wrapped_line {
    const char *chars;
    uint32_t len;
    float width;
    float height;
} wrapped_line;

typedef struct measured_para {
    uint32_t line_start;
    uint32_t line_count;
} measured_para;

typedef struct text_entry {
    uint32_t node_idx;
    const char *utf8;
    uint32_t len;
    uint16_t font_size;
    float line_height;
    oracle_wrap_mode wrap;
    uint32_t final_para;
    bool resolved;
} text_entry;

struct oracle_backend {
    void *mem_buf;
    gishur_ctx *ctx;
    gishur_frame frame;
    float viewport_w;
    float viewport_h;
    gishur_decl decls[L0_ORACLE_MAX_NODES];
    gishur_attach attachments[L0_ORACLE_MAX_ATTACH];
    const char *node_ids[L0_ORACLE_MAX_NODES];
    const char *pending_anchor_ids[L0_ORACLE_MAX_NODES];
    uint32_t decl_count;
    uint32_t attach_count;
    uint32_t open_stack[L0_ORACLE_MAX_DEPTH];
    uint32_t open_depth;
    uint32_t scroll_slots_used;
    text_entry texts[L0_ORACLE_MAX_TEXTS];
    uint32_t text_count;
    measured_para paras[L0_ORACLE_MAX_PARAS];
    uint32_t para_count;
    wrapped_line lines[L0_ORACLE_MAX_LINES];
    uint32_t line_count;
    bool failed;
    char error[256];
};

static float fixed_advance_width(const char *chars, uint32_t len, uint16_t font_size) {
    float count = 0.0f;
    for (uint32_t i = 0U; i < len; i++) {
        if (((uint8_t)chars[i] & 0xC0U) != 0x80U) {
            count += 1.0f;
        }
    }
    return count * (float)font_size * 0.5f;
}

static bool push_line(oracle_backend *b, const char *chars, uint32_t len, float w, float h) {
    if (b->line_count >= L0_ORACLE_MAX_LINES) {
        return false;
    }
    b->lines[b->line_count++] = (wrapped_line){
        .chars = chars,
        .len = len,
        .width = w,
        .height = h,
    };
    return true;
}

static float widest_word_width(const char *s, uint32_t len, uint16_t font_size) {
    float widest = 0.0f;
    uint32_t i = 0U;
    while (i < len) {
        while (i < len && (s[i] == ' ' || s[i] == '\n')) {
            i++;
        }
        uint32_t start = i;
        while (i < len && s[i] != ' ' && s[i] != '\n') {
            i++;
        }
        if (i > start) {
            float w = fixed_advance_width(s + start, i - start, font_size);
            if (w > widest) {
                widest = w;
            }
        }
    }
    return widest;
}

static bool wrap_by_newlines(oracle_backend *b, const text_entry *te, float line_h, float *out_max_w) {
    float max_w = 0.0f;
    uint32_t start = 0U;
    for (uint32_t i = 0U; i <= te->len; i++) {
        if (i == te->len || te->utf8[i] == '\n') {
            uint32_t l = i - start;
            float w = fixed_advance_width(te->utf8 + start, l, te->font_size);
            if (!push_line(b, te->utf8 + start, l, w, line_h)) {
                return false;
            }
            if (w > max_w) {
                max_w = w;
            }
            start = i + 1U;
        }
    }
    *out_max_w = max_w;
    return true;
}

static bool flush_trimmed_line(oracle_backend *b, const text_entry *te, uint32_t start, uint32_t end, float line_h,
                               float *max_w) {
    uint32_t trimmed = end;
    while (trimmed > start && te->utf8[trimmed - 1U] == ' ') {
        trimmed--;
    }
    uint32_t l = trimmed - start;
    float w = fixed_advance_width(te->utf8 + start, l, te->font_size);
    if (!push_line(b, te->utf8 + start, l, w, line_h)) {
        return false;
    }
    if (w > *max_w) {
        *max_w = w;
    }
    return true;
}

static bool wrap_by_words(oracle_backend *b, const text_entry *te, float max_width, float line_h, float *out_max_w) {
    float max_w = 0.0f;
    uint32_t line_start = 0U;
    uint32_t line_end = 0U;
    float line_w = 0.0f;
    uint32_t i = 0U;

    while (i < te->len) {
        if (te->utf8[i] == '\n') {
            if (!flush_trimmed_line(b, te, line_start, line_end, line_h, &max_w)) {
                return false;
            }
            i++;
            line_start = i;
            line_end = i;
            line_w = 0.0f;
            continue;
        }
        uint32_t tok_start = i;
        while (i < te->len && te->utf8[i] != ' ' && te->utf8[i] != '\n') {
            i++;
        }
        if (i < te->len && te->utf8[i] == ' ') {
            i++;
        }
        uint32_t tok_len = i - tok_start;
        float tok_w = fixed_advance_width(te->utf8 + tok_start, tok_len, te->font_size);

        if (line_end > line_start && line_w + tok_w > max_width) {
            if (!flush_trimmed_line(b, te, line_start, line_end, line_h, &max_w)) {
                return false;
            }
            line_start = tok_start;
            line_end = tok_start;
            line_w = 0.0f;
        }
        if (line_end == line_start && tok_w > max_width) {
            /* Single overlong token emits as-is on its own line, matching Clay 0.14. */
            if (!push_line(b, te->utf8 + tok_start, tok_len, tok_w, line_h)) {
                return false;
            }
            if (tok_w > max_w) {
                max_w = tok_w;
            }
            line_start = i;
            line_end = i;
            line_w = 0.0f;
        } else {
            line_end = i;
            line_w += tok_w;
        }
    }

    if (line_end > line_start || te->len == 0U) {
        if (!flush_trimmed_line(b, te, line_start, line_end, line_h, &max_w)) {
            return false;
        }
    }
    *out_max_w = max_w;
    return true;
}

static gishur_status oracle_measure_text(void *user_data, gishur_id node_id, const gishur_text_spec *text,
                                         const gishur_text_constraint *constraint,
                                         gishur_paragraph_result *out_result) {
    (void)node_id;
    oracle_backend *b = (oracle_backend *)user_data;
    if (text->style_id >= b->text_count || b->para_count >= L0_ORACLE_MAX_PARAS) {
        return GISHUR_ERR_TEXT_MEASURE;
    }

    const text_entry *te = &b->texts[text->style_id];
    float line_h = (te->line_height > 0.0f) ? te->line_height : ((float)te->font_size * 1.25f);
    float full_w = fixed_advance_width(te->utf8, te->len, te->font_size);
    uint32_t line_start = b->line_count;
    float max_line_w = 0.0f;
    float min_content_w = full_w;
    bool ok = false;

    if (te->wrap == ORACLE_WRAP_NONE) {
        ok = push_line(b, te->utf8, te->len, full_w, line_h);
        max_line_w = full_w;
        min_content_w = full_w;
    } else if (te->wrap == ORACLE_WRAP_NEWLINES || constraint->max_width <= 0.0f) {
        ok = wrap_by_newlines(b, te, line_h, &max_line_w);
        min_content_w =
            (te->wrap == ORACLE_WRAP_WORDS) ? widest_word_width(te->utf8, te->len, te->font_size) : max_line_w;
    } else {
        ok = wrap_by_words(b, te, constraint->max_width, line_h, &max_line_w);
        min_content_w = widest_word_width(te->utf8, te->len, te->font_size);
    }
    if (!ok) {
        return GISHUR_ERR_TEXT_MEASURE;
    }

    uint32_t para_idx = b->para_count++;
    uint32_t count = b->line_count - line_start;
    b->paras[para_idx] = (measured_para){
        .line_start = line_start,
        .line_count = count,
    };

    *out_result = (gishur_paragraph_result){
        .token =
            {
                .handle = (uint64_t)para_idx + 1U,
                .version = 1U,
                .flags = 0U,
            },
        .width = max_line_w,
        .height = (float)count * line_h,
        .first_baseline = line_h,
        .last_baseline = (float)count * line_h,
        .min_content_width = min_content_w,
        .max_content_width = full_w,
        .line_count = count,
        .flags = 0U,
    };
    return GISHUR_OK;
}

static gishur_align map_align_x(oracle_align_x align) {
    switch (align) {
    case ORACLE_ALIGN_X_LEFT:
        return GISHUR_ALIGN_START;
    case ORACLE_ALIGN_X_CENTER:
        return GISHUR_ALIGN_CENTER;
    case ORACLE_ALIGN_X_RIGHT:
        return GISHUR_ALIGN_END;
    }
    return GISHUR_ALIGN_START;
}

static gishur_align map_align_y(oracle_align_y align) {
    switch (align) {
    case ORACLE_ALIGN_Y_TOP:
        return GISHUR_ALIGN_START;
    case ORACLE_ALIGN_Y_CENTER:
        return GISHUR_ALIGN_CENTER;
    case ORACLE_ALIGN_Y_BOTTOM:
        return GISHUR_ALIGN_END;
    }
    return GISHUR_ALIGN_START;
}

static gishur_anchor_point map_attach_pt(oracle_attach_pt pt) {
    static const gishur_anchor_point map[] = {
        [ORACLE_PT_LEFT_TOP] = GISHUR_ANCHOR_LEFT_TOP,
        [ORACLE_PT_LEFT_CENTER] = GISHUR_ANCHOR_LEFT_CENTER,
        [ORACLE_PT_LEFT_BOTTOM] = GISHUR_ANCHOR_LEFT_BOTTOM,
        [ORACLE_PT_CENTER_TOP] = GISHUR_ANCHOR_CENTER_TOP,
        [ORACLE_PT_CENTER_CENTER] = GISHUR_ANCHOR_CENTER_CENTER,
        [ORACLE_PT_CENTER_BOTTOM] = GISHUR_ANCHOR_CENTER_BOTTOM,
        [ORACLE_PT_RIGHT_TOP] = GISHUR_ANCHOR_RIGHT_TOP,
        [ORACLE_PT_RIGHT_CENTER] = GISHUR_ANCHOR_RIGHT_CENTER,
        [ORACLE_PT_RIGHT_BOTTOM] = GISHUR_ANCHOR_RIGHT_BOTTOM,
    };
    return map[pt];
}

static gishur_axis_sizing map_axis_sizing(oracle_axis axis, bool is_x, uint32_t *io_flags) {
    switch (axis.mode) {
    case ORACLE_SIZE_FIT:
        return gishur_size_fit(axis.min_val, axis.max_val);
    case ORACLE_SIZE_WHOLE:
        *io_flags |= is_x ? GISHUR_DECL_MIN_WHOLE_X : GISHUR_DECL_MIN_WHOLE_Y;
        return gishur_size_fit(axis.min_val, axis.max_val);
    case ORACLE_SIZE_GROW:
        return gishur_size_grow(axis.min_val, axis.max_val);
    case ORACLE_SIZE_YIELD:
        *io_flags |= is_x ? GISHUR_DECL_MIN_ZERO_X : GISHUR_DECL_MIN_ZERO_Y;
        return gishur_size_grow(axis.min_val, axis.max_val);
    case ORACLE_SIZE_FIXED:
        return gishur_size_fixed(axis.value);
    case ORACLE_SIZE_PERCENT:
        return gishur_size_percent(axis.value, axis.min_val, axis.max_val);
    }
    return gishur_size_fit(0.0f, 0.0f);
}

oracle_backend *oracle_backend_open(uint32_t max_elements) {
    (void)max_elements;
    oracle_backend *b = calloc(1, sizeof *b);
    if (b == NULL) {
        return NULL;
    }

    gishur_limits lim = {
        .max_nodes = L0_ORACLE_MAX_NODES,
        .max_attachments = L0_ORACLE_MAX_ATTACH,
        .max_depth = L0_ORACLE_MAX_DEPTH,
        .max_evals = 65536U,
        .max_text_calls = 1024U,
        .max_cache_entries = 256U,
    };
    size_t req = gishur_required_memory(&lim);
    if (req == 0U) {
        free(b);
        return NULL;
    }
    b->mem_buf = malloc(req);
    if (b->mem_buf == NULL) {
        free(b);
        return NULL;
    }

    gishur_mem_desc mem = {
        .data = b->mem_buf,
        .size = req,
        .alignment = alignof(max_align_t),
        .kind = GISHUR_STORAGE_ALLOCATED,
    };
    if (gishur_init(mem, &lim, &b->ctx) != GISHUR_OK) {
        free(b->mem_buf);
        free(b);
        return NULL;
    }
    return b;
}

void oracle_backend_close(oracle_backend *backend) {
    if (backend == NULL) {
        return;
    }
    free(backend->mem_buf);
    free(backend);
}

bool oracle_backend_begin_case(oracle_backend *backend, float viewport_w, float viewport_h) {
    gishur_reset(backend->ctx);
    backend->frame = (gishur_frame){0};
    backend->viewport_w = viewport_w;
    backend->viewport_h = viewport_h;
    backend->decl_count = 0U;
    backend->attach_count = 0U;
    backend->open_depth = 0U;
    backend->scroll_slots_used = 0U;
    backend->text_count = 0U;
    backend->para_count = 0U;
    backend->line_count = 0U;
    backend->failed = false;
    backend->error[0] = '\0';
    return true;
}

uint32_t oracle_backend_open_box(oracle_backend *backend, const oracle_op *op) {
    if (backend->decl_count >= L0_ORACLE_MAX_NODES || backend->open_depth >= L0_ORACLE_MAX_DEPTH) {
        backend->failed = true;
        (void)snprintf(backend->error, sizeof backend->error, "gishur oracle node/depth capacity exceeded");
        return UINT32_MAX;
    }

    uint32_t idx = backend->decl_count++;
    gishur_node_idx parent = (backend->open_depth > 0U)
                                 ? gishur_node_idx_make(backend->open_stack[backend->open_depth - 1U])
                                 : gishur_node_idx_invalid();
    gishur_decl d = gishur_decl_default(gishur_id_make((uint64_t)idx + 1U), parent);
    d.axis = (op->dir == ORACLE_DIR_COL) ? GISHUR_AXIS_VERTICAL : GISHUR_AXIS_HORIZONTAL;
    if (op->dir == ORACLE_DIR_COL) {
        d.main_align = map_align_y(op->align_y);
        d.cross_align = map_align_x(op->align_x);
    } else {
        d.main_align = map_align_x(op->align_x);
        d.cross_align = map_align_y(op->align_y);
    }
    d.width = map_axis_sizing(op->w, true, &d.flags);
    d.height = map_axis_sizing(op->h, false, &d.flags);
    d.padding = gishur_edges_make((float)op->pad_left, (float)op->pad_right, (float)op->pad_top, (float)op->pad_bottom);
    d.gap = (float)op->gap;

    backend->pending_anchor_ids[idx] = NULL;
    if (op->attach_to != ORACLE_ATTACH_NONE) {
        if (backend->attach_count >= L0_ORACLE_MAX_ATTACH) {
            backend->failed = true;
            (void)snprintf(backend->error, sizeof backend->error, "gishur oracle attachment capacity exceeded");
            return UINT32_MAX;
        }
        uint32_t ai = backend->attach_count++;
        gishur_attach att = {
            .kind = GISHUR_ATTACH_POPOVER,
            .flags = 0U,
            .topology = gishur_topology_empty(),
            .data.popover =
                {
                    .offset_x = op->float_x,
                    .offset_y = op->float_y,
                    .expand_x = op->expand_w,
                    .expand_y = op->expand_h,
                    .element_point = map_attach_pt(op->attach_elem),
                    .target_point = map_attach_pt(op->attach_parent),
                    .placement_flags = (op->attach_to == ORACLE_ATTACH_ROOT) ? GISHUR_POPOVER_ANCHOR_VIEWPORT : 0U,
                },
        };
        if (op->attach_to == ORACLE_ATTACH_ID) {
            backend->pending_anchor_ids[idx] = op->parent_id;
        }
        backend->attachments[ai] = att;
        d.attach = gishur_attach_idx_make(ai);
    } else if (op->clip_x || op->clip_y) {
        if (backend->attach_count >= L0_ORACLE_MAX_ATTACH) {
            backend->failed = true;
            (void)snprintf(backend->error, sizeof backend->error, "gishur oracle attachment capacity exceeded");
            return UINT32_MAX;
        }
        uint32_t ai = backend->attach_count++;
        uint32_t cflags = (op->clip_x ? GISHUR_SCROLL_CLIP_X : 0U) | (op->clip_y ? GISHUR_SCROLL_CLIP_Y : 0U);
        backend->attachments[ai] = (gishur_attach){
            .kind = GISHUR_ATTACH_CLIP_SCROLL,
            .flags = cflags,
            .topology = gishur_topology_empty(),
            .data.scroll =
                {
                    .scroll_x = -op->clip_off_x,
                    .scroll_y = -op->clip_off_y,
                },
        };
        d.attach = gishur_attach_idx_make(ai);
        backend->scroll_slots_used++;
    }

    backend->decls[idx] = d;
    backend->node_ids[idx] = op->id;
    backend->open_stack[backend->open_depth++] = idx;
    return idx;
}

void oracle_backend_close_box(oracle_backend *backend, oracle_size_mode w_mode, oracle_size_mode h_mode) {
    (void)w_mode;
    (void)h_mode;
    if (backend->open_depth > 0U) {
        backend->open_depth--;
    }
}

void oracle_backend_emit_text(oracle_backend *backend, const oracle_op *op) {
    if (backend->open_depth == 0U || backend->text_count >= L0_ORACLE_MAX_TEXTS) {
        backend->failed = true;
        (void)snprintf(backend->error, sizeof backend->error, "gishur oracle text capacity exceeded");
        return;
    }
    uint32_t owner = backend->open_stack[backend->open_depth - 1U];
    uint32_t ti = backend->text_count++;
    uint32_t target = owner;

    if ((backend->decls[owner].flags & GISHUR_DECL_HAS_TEXT) != 0U) {
        if (backend->decl_count >= L0_ORACLE_MAX_NODES) {
            backend->failed = true;
            (void)snprintf(backend->error, sizeof backend->error, "gishur oracle text node capacity exceeded");
            return;
        }
        target = backend->decl_count++;
        backend->decls[target] =
            gishur_decl_default(gishur_id_make((uint64_t)target + 1U), gishur_node_idx_make(owner));
        backend->node_ids[target] = NULL;
        backend->pending_anchor_ids[target] = NULL;
    }

    backend->decls[target].flags |= GISHUR_DECL_HAS_TEXT;
    backend->decls[target].text = (gishur_text_spec){
        .utf8 = op->text,
        .len = op->text_len,
        .style_id = ti,
        .flags = (uint32_t)op->wrap,
    };

    backend->texts[ti] = (text_entry){
        .node_idx = target,
        .utf8 = op->text,
        .len = op->text_len,
        .font_size = op->font_size,
        .line_height = op->line_height,
        .wrap = op->wrap,
        .final_para = 0U,
        .resolved = false,
    };
}

bool oracle_backend_end_case(oracle_backend *backend) {
    if (backend->failed) {
        return false;
    }

    for (uint32_t i = 0U; i < backend->decl_count; i++) {
        const char *target_id = backend->pending_anchor_ids[i];
        if (target_id == NULL) {
            continue;
        }
        bool found = false;
        for (uint32_t j = 0U; j < backend->decl_count; j++) {
            if (backend->node_ids[j] != NULL && strcmp(backend->node_ids[j], target_id) == 0) {
                gishur_attach_idx ai = backend->decls[i].attach;
                backend->attachments[ai.value].topology.anchor_target = gishur_node_idx_make(j);
                found = true;
                break;
            }
        }
        if (!found) {
            backend->failed = true;
            (void)snprintf(backend->error, sizeof backend->error, "unresolved anchor id: %s", target_id);
            return false;
        }
    }

    gishur_solve_config cfg = {
        .viewport_width = backend->viewport_w,
        .viewport_height = backend->viewport_h,
        .env_rev = gishur_rev_make(1U),
        .mode_flags = GISHUR_MODE_CORE | GISHUR_MODE_POPOVER,
        .text_host =
            {
                .measure = oracle_measure_text,
                .user_data = backend,
            },
    };
    gishur_status status = gishur_solve_decls(backend->ctx, &cfg, backend->decls, backend->decl_count,
                                              backend->attachments, backend->attach_count, &backend->frame);
    if (status != GISHUR_OK) {
        backend->failed = true;
        (void)snprintf(backend->error, sizeof backend->error, "gishur: %s", gishur_status_name(status));
        return false;
    }

    for (uint32_t ti = 0U; ti < backend->text_count; ti++) {
        gishur_paragraph_result pr = {0};
        if (gishur_frame_find_paragraph(&backend->frame, gishur_node_idx_make(backend->texts[ti].node_idx), &pr) &&
            pr.token.handle > 0U && pr.token.handle <= (uint64_t)backend->para_count) {
            backend->texts[ti].final_para = (uint32_t)(pr.token.handle - 1U);
            backend->texts[ti].resolved = true;
        }
    }
    return true;
}

bool oracle_backend_query_box(const oracle_backend *backend, uint32_t handle, oracle_rect *out) {
    if (handle >= backend->frame.node_count) {
        return false;
    }
    const gishur_box *b = &backend->frame.boxes[handle];
    *out = (oracle_rect){
        .x = b->x,
        .y = b->y,
        .w = b->width,
        .h = b->height,
    };
    return true;
}

uint32_t oracle_backend_scroll_slots_used(const oracle_backend *backend) {
    return backend->scroll_slots_used;
}

uint32_t oracle_backend_text_count(const oracle_backend *backend) {
    return backend->text_count;
}

uint32_t oracle_backend_text_line_count(const oracle_backend *backend, uint32_t text_index) {
    if (text_index >= backend->text_count || !backend->texts[text_index].resolved) {
        return 0U;
    }
    return backend->paras[backend->texts[text_index].final_para].line_count;
}

bool oracle_backend_text_line_info(const oracle_backend *backend, uint32_t text_index, uint32_t line_index,
                                   const char **out_chars, uint32_t *out_len, float *out_w, float *out_h) {
    if (text_index >= backend->text_count || !backend->texts[text_index].resolved) {
        return false;
    }
    const measured_para *p = &backend->paras[backend->texts[text_index].final_para];
    if (line_index >= p->line_count) {
        return false;
    }
    const wrapped_line *ln = &backend->lines[p->line_start + line_index];
    *out_chars = ln->chars;
    *out_len = ln->len;
    *out_w = ln->width;
    *out_h = ln->height;
    return true;
}

const char *oracle_backend_error(const oracle_backend *backend) {
    return backend->error;
}
