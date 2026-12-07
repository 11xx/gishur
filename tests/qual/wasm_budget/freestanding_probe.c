#ifdef __clang__
#pragma STDC FP_CONTRACT OFF
#endif
#ifdef __FAST_MATH__
#error "freestanding_probe requires IEEE-754 deterministic math (no -ffast-math)"
#endif

#include <stddef.h>
#include <stdint.h>

enum {
    PROBE_MAX_BOXES = 64,
};

typedef struct probe_box {
    float x;
    float y;
    float width;
    float height;
} probe_box;

static probe_box placed_boxes[PROBE_MAX_BOXES];
static uint32_t placed_count;

uint32_t probe_layout_row(float viewport_w, float padding, float gap, uint32_t count);
float probe_box_x(uint32_t index);
const probe_box *probe_boxes_ptr(void);

static float clamp_nonneg(float v) {
    return v > 0.0f ? v : 0.0f;
}

static float max_f32(float a, float b) {
    return a > b ? a : b;
}

__attribute__((export_name("probe_layout_row"))) uint32_t probe_layout_row(float viewport_w, float padding, float gap,
                                                                           uint32_t count) {
    if (count > PROBE_MAX_BOXES) {
        count = PROBE_MAX_BOXES;
    }
    if (count == 0) {
        placed_count = 0;
        return 0;
    }

    float gaps = gap * (float)(count - 1);
    float inner_w = clamp_nonneg(viewport_w - 2.0f * padding - gaps);
    float cell_w = inner_w / (float)count;
    float cursor_x = padding;

    for (uint32_t i = 0; i < count; i++) {
        float h = max_f32(24.0f, cell_w * 0.25f);
        placed_boxes[i] = (probe_box){
            .x = cursor_x,
            .y = padding,
            .width = cell_w,
            .height = h,
        };
        cursor_x += cell_w + gap;
    }

    placed_count = count;
    return placed_count;
}

__attribute__((export_name("probe_box_x"))) float probe_box_x(uint32_t index) {
    if (index >= placed_count) {
        return 0.0f;
    }
    return placed_boxes[index].x;
}

__attribute__((export_name("probe_boxes_ptr"))) const probe_box *probe_boxes_ptr(void) {
    return placed_boxes;
}
