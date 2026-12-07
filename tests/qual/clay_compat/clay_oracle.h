/* Clay-compat differential oracle replay model and backend boundary.
 * Static UTF-8 strings live for process lifetime; out-parameters stay unchanged on failure.
 */

#ifndef CLAY_ORACLE_H
#define CLAY_ORACLE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum oracle_op_kind {
    ORACLE_OP_OPEN = 0,
    ORACLE_OP_CLOSE = 1,
    ORACLE_OP_TEXT = 2,
} oracle_op_kind;

typedef enum oracle_size_mode {
    ORACLE_SIZE_FIT = 0,
    ORACLE_SIZE_GROW = 1,
    ORACLE_SIZE_FIXED = 2,
    ORACLE_SIZE_PERCENT = 3,
    ORACLE_SIZE_WHOLE = 4,
    ORACLE_SIZE_YIELD = 5,
} oracle_size_mode;

typedef enum oracle_dir {
    ORACLE_DIR_ROW = 0,
    ORACLE_DIR_COL = 1,
} oracle_dir;

typedef enum oracle_align_x {
    ORACLE_ALIGN_X_LEFT = 0,
    ORACLE_ALIGN_X_CENTER = 1,
    ORACLE_ALIGN_X_RIGHT = 2,
} oracle_align_x;

typedef enum oracle_align_y {
    ORACLE_ALIGN_Y_TOP = 0,
    ORACLE_ALIGN_Y_CENTER = 1,
    ORACLE_ALIGN_Y_BOTTOM = 2,
} oracle_align_y;

typedef enum oracle_attach_to {
    ORACLE_ATTACH_NONE = 0,
    ORACLE_ATTACH_ROOT = 1,
    ORACLE_ATTACH_PARENT = 2,
    ORACLE_ATTACH_ID = 3,
} oracle_attach_to;

typedef enum oracle_clip_to {
    ORACLE_CLIP_TO_NONE = 0,
    ORACLE_CLIP_TO_PARENT = 1,
} oracle_clip_to;

typedef enum oracle_attach_pt {
    ORACLE_PT_LEFT_TOP = 0,
    ORACLE_PT_LEFT_CENTER = 1,
    ORACLE_PT_LEFT_BOTTOM = 2,
    ORACLE_PT_CENTER_TOP = 3,
    ORACLE_PT_CENTER_CENTER = 4,
    ORACLE_PT_CENTER_BOTTOM = 5,
    ORACLE_PT_RIGHT_TOP = 6,
    ORACLE_PT_RIGHT_CENTER = 7,
    ORACLE_PT_RIGHT_BOTTOM = 8,
} oracle_attach_pt;

typedef enum oracle_wrap_mode {
    ORACLE_WRAP_WORDS = 0,
    ORACLE_WRAP_NEWLINES = 1,
    ORACLE_WRAP_NONE = 2,
} oracle_wrap_mode;

typedef struct oracle_axis {
    oracle_size_mode mode;
    float min_val;
    float max_val;
    float value;
} oracle_axis;

typedef struct oracle_op {
    oracle_op_kind kind;
    const char *id;
    uint32_t tag;
    oracle_dir dir;
    oracle_axis w;
    oracle_axis h;
    uint16_t pad_left;
    uint16_t pad_right;
    uint16_t pad_top;
    uint16_t pad_bottom;
    uint16_t gap;
    oracle_align_x align_x;
    oracle_align_y align_y;
    bool clip_x;
    bool clip_y;
    float clip_off_x;
    float clip_off_y;
    oracle_attach_to attach_to;
    const char *parent_id;
    oracle_clip_to clip_to;
    int16_t z_index;
    float float_x;
    float float_y;
    oracle_attach_pt attach_elem;
    oracle_attach_pt attach_parent;
    float expand_w;
    float expand_h;
    const char *text;
    uint32_t text_len;
    uint16_t font_size;
    float line_height;
    oracle_wrap_mode wrap;
} oracle_op;

typedef struct oracle_case {
    const char *name;
    const char *category;
    bool clay_compat;
    const char *divergence_reason;
    float viewport_w;
    float viewport_h;
    const oracle_op *ops;
    uint32_t op_count;
} oracle_case;

typedef struct oracle_rect {
    float x;
    float y;
    float w;
    float h;
} oracle_rect;

typedef struct oracle_backend oracle_backend;

oracle_backend *oracle_backend_open(uint32_t max_elements);
void oracle_backend_close(oracle_backend *backend);
bool oracle_backend_begin_case(oracle_backend *backend, float viewport_w, float viewport_h);
uint32_t oracle_backend_open_box(oracle_backend *backend, const oracle_op *op);
void oracle_backend_close_box(oracle_backend *backend, oracle_size_mode w_mode, oracle_size_mode h_mode);
void oracle_backend_emit_text(oracle_backend *backend, const oracle_op *op);
bool oracle_backend_end_case(oracle_backend *backend);
bool oracle_backend_query_box(const oracle_backend *backend, uint32_t handle, oracle_rect *out);
uint32_t oracle_backend_scroll_slots_used(const oracle_backend *backend);
uint32_t oracle_backend_text_count(const oracle_backend *backend);
uint32_t oracle_backend_text_line_count(const oracle_backend *backend, uint32_t text_index);
bool oracle_backend_text_line_info(const oracle_backend *backend, uint32_t text_index, uint32_t line_index,
                                   const char **out_chars, uint32_t *out_len, float *out_w, float *out_h);
const char *oracle_backend_error(const oracle_backend *backend);

#ifdef __cplusplus
}
#endif

#endif
