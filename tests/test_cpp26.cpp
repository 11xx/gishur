#include "layout0.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

static_assert(sizeof(lyt0_box) == 24);
static_assert(sizeof(lyt0_reasons) == 2);

namespace {

void check(bool cond, int line) {
    if (!cond) {
        std::fprintf(stderr, "FAIL test_cpp26.cpp:%d\n", line);
        std::exit(1);
    }
}

void check_near(float a, float b, int line) {
    if (std::fabs(a - b) > 1e-3f) {
        std::fprintf(stderr, "FAIL test_cpp26.cpp:%d (%.4f vs %.4f)\n", line, static_cast<double>(a),
                     static_cast<double>(b));
        std::exit(1);
    }
}

struct text_counter {
    uint32_t calls = 0;
};

lyt0_status cpp_measure(void *user_data, lyt0_id node_id, const lyt0_text_spec *text,
                        const lyt0_text_constraint *constraint, lyt0_paragraph_result *out_result) {
    auto *counter = static_cast<text_counter *>(user_data);
    counter->calls++;
    float w = static_cast<float>(text->len) * 8.0f;
    if (constraint->max_width > 0.0f && w > constraint->max_width) {
        w = constraint->max_width;
    }
    lyt0_paragraph_result res{};
    res.token.handle = node_id.value;
    res.token.version = counter->calls;
    res.width = w;
    res.height = 18.0f;
    res.first_baseline = 14.0f;
    res.last_baseline = 14.0f;
    res.min_content_width = 8.0f;
    res.max_content_width = static_cast<float>(text->len) * 8.0f;
    res.line_count = 1U;
    *out_result = res;
    return LYT0_OK;
}

} // namespace

int main() {
    lyt0_limits limits = lyt0_limits_default();
    limits.max_nodes = 8U;
    limits.max_attachments = 4U;
    limits.max_cache_entries = 8U;

    const std::size_t req = lyt0_required_memory(&limits);
    check(req > 0U, __LINE__);

    alignas(std::max_align_t) std::vector<std::byte> storage(req + 16U);
    auto addr = reinterpret_cast<std::uintptr_t>(storage.data());
    const std::size_t align = alignof(std::max_align_t);
    const std::size_t offset = (align - (addr % align)) % align;

    lyt0_mem_desc mem{};
    mem.data = storage.data() + offset;
    mem.size = req;
    mem.alignment = align;
    mem.kind = LYT0_STORAGE_RAW_BYTES;

    lyt0_ctx *ctx = nullptr;
    check(lyt0_init(mem, &limits, &ctx) == LYT0_OK, __LINE__);
    check(ctx != nullptr, __LINE__);

    text_counter tc{};
    lyt0_solve_config cfg{};
    cfg.viewport_width = 320.0f;
    cfg.viewport_height = 100.0f;
    cfg.env_rev = lyt0_rev_make(1U);
    cfg.mode_flags = LYT0_MODE_CORE | LYT0_MODE_POPOVER;
    cfg.text_host.measure = cpp_measure;
    cfg.text_host.user_data = &tc;

    check(lyt0_frame_begin(ctx, &cfg) == LYT0_OK, __LINE__);

    lyt0_decl root = lyt0_decl_default(lyt0_id_make(1U), lyt0_node_idx_invalid());
    root.width = lyt0_size_fixed(300.0f);
    root.height = lyt0_size_fixed(60.0f);
    root.gap = 10.0f;
    lyt0_node_idx root_idx{};
    check(lyt0_node_push(ctx, &root, &root_idx) == LYT0_OK, __LINE__);

    lyt0_decl label = lyt0_decl_default(lyt0_id_make(2U), root_idx);
    label.flags = LYT0_DECL_HAS_TEXT;
    label.text.utf8 = "layout";
    label.text.len = 6U;
    label.height = lyt0_size_fit(0.0f, 0.0f);
    lyt0_node_idx label_idx{};
    check(lyt0_node_push(ctx, &label, &label_idx) == LYT0_OK, __LINE__);

    lyt0_decl spacer = lyt0_decl_default(lyt0_id_make(3U), root_idx);
    spacer.width = lyt0_size_grow(0.0f, 0.0f);
    spacer.height = lyt0_size_fixed(20.0f);
    lyt0_node_idx spacer_idx{};
    check(lyt0_node_push(ctx, &spacer, &spacer_idx) == LYT0_OK, __LINE__);

    lyt0_frame frame{};
    check(lyt0_frame_commit(ctx, &frame) == LYT0_OK, __LINE__);
    check(frame.sequence == 1U, __LINE__);
    check(frame.node_count == 3U, __LINE__);
    check_near(frame.boxes[label_idx.value].width, 48.0f, __LINE__);
    check_near(frame.boxes[label_idx.value].height, 18.0f, __LINE__);
    check_near(frame.boxes[spacer_idx.value].width, 242.0f, __LINE__);
    check(frame.reasons[label_idx.value].x == LYT0_REASON_FIT_TEXT, __LINE__);
    check(frame.reasons[spacer_idx.value].x == LYT0_REASON_GROW_WATERFILL, __LINE__);

    lyt0_paragraph_result pr{};
    check(lyt0_frame_find_paragraph(&frame, label_idx, &pr), __LINE__);
    check(pr.token.handle == 2U, __LINE__);

    /* Overflow on a direct solve keeps committed frame 1 intact. */
    std::array<lyt0_decl, 9> too_many{};
    for (uint32_t i = 0; i < 9U; ++i) {
        too_many[i] = lyt0_decl_default(lyt0_id_make(10U + i), lyt0_node_idx_invalid());
    }
    check(lyt0_solve_decls(ctx, &cfg, too_many.data(), 9U, nullptr, 0U, &frame) == LYT0_ERR_NO_CAPACITY, __LINE__);
    const lyt0_frame committed = lyt0_committed_frame(ctx);
    check(committed.sequence == 1U && committed.node_count == 3U, __LINE__);

    /* Verify C++26 interoperability of tracks and sliver APIs. */
    std::array<lyt0_track_spec, 2> tracks{};
    tracks[0].kind = LYT0_TRACK_FIXED;
    tracks[0].preferred_size = 100.0f;
    tracks[0].flags = LYT0_TRACK_VISIBLE;
    tracks[1].kind = LYT0_TRACK_GROW;
    tracks[1].min_size = 80.0f;
    tracks[1].max_size = 400.0f;
    tracks[1].weight = 2.0f;
    tracks[1].flags = LYT0_TRACK_VISIBLE;
    std::array<float, 2> track_widths{};
    check(lyt0_tracks_solve_weighted(tracks.data(), 2U, 300.0f, 0.0f, track_widths.data()) == LYT0_OK, __LINE__);
    check_near(track_widths[0], 100.0f, __LINE__);
    check_near(track_widths[1], 200.0f, __LINE__);

    lyt0_sliver_spec sspec{};
    sspec.total_items = 1000000ULL;
    sspec.item_extent = 23.0;
    sspec.viewport_origin = 22998900.25;
    sspec.viewport_extent = 1080.0f;
    sspec.overscan = 8U;
    lyt0_sliver_window swin{};
    check(lyt0_sliver_compute_window(&sspec, &swin) == LYT0_OK, __LINE__);
    check(swin.visible_count == 56U, __LINE__);

    std::printf("test_cpp26: all checks passed\n");
    return 0;
}
