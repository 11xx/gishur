#include "gishur.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

static_assert(sizeof(gishur_box) == 24);
static_assert(sizeof(gishur_reasons) == 2);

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

gishur_status cpp_measure(void *user_data, gishur_id node_id, const gishur_text_spec *text,
                          const gishur_text_constraint *constraint, gishur_paragraph_result *out_result) {
    auto *counter = static_cast<text_counter *>(user_data);
    counter->calls++;
    float w = static_cast<float>(text->len) * 8.0f;
    if (constraint->max_width > 0.0f && w > constraint->max_width) {
        w = constraint->max_width;
    }
    gishur_paragraph_result res{};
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
    return GISHUR_OK;
}

gishur_rect cpp_snap_rect(void *user_data, gishur_rect r, float sx, float sy) {
    if (user_data != nullptr) {
        (*static_cast<uint32_t *>(user_data))++;
    }
    const float x0 = std::ceil(r.x * sx - 0.5f);
    const float y0 = std::ceil(r.y * sy - 0.5f);
    const float x1 = std::ceil((r.x + r.width) * sx - 0.5f);
    const float y1 = std::ceil((r.y + r.height) * sy - 0.5f);
    return gishur_rect{x0, y0, (x1 > x0) ? (x1 - x0) : 0.0f, (y1 > y0) ? (y1 - y0) : 0.0f};
}

} // namespace

int main() {
    gishur_limits limits = gishur_limits_default();
    limits.max_nodes = 8U;
    limits.max_attachments = 4U;
    limits.max_cache_entries = 8U;

    const std::size_t req = gishur_required_memory(&limits);
    check(req > 0U, __LINE__);

    alignas(std::max_align_t) std::vector<std::byte> storage(req + 16U);
    auto addr = reinterpret_cast<std::uintptr_t>(storage.data());
    const std::size_t align = alignof(std::max_align_t);
    const std::size_t offset = (align - (addr % align)) % align;

    gishur_mem_desc mem{};
    mem.data = storage.data() + offset;
    mem.size = req;
    mem.alignment = align;
    mem.kind = GISHUR_STORAGE_RAW_BYTES;

    gishur_ctx *ctx = nullptr;
    check(gishur_init(mem, &limits, &ctx) == GISHUR_OK, __LINE__);
    check(ctx != nullptr, __LINE__);

    text_counter tc{};
    gishur_solve_config cfg{};
    cfg.viewport_width = 320.0f;
    cfg.viewport_height = 100.0f;
    cfg.env_rev = gishur_rev_make(1U);
    cfg.mode_flags = GISHUR_MODE_CORE | GISHUR_MODE_POPOVER;
    cfg.text_host.measure = cpp_measure;
    cfg.text_host.user_data = &tc;

    check(gishur_frame_begin(ctx, &cfg) == GISHUR_OK, __LINE__);

    gishur_attach scroll_att{};
    scroll_att.kind = GISHUR_ATTACH_CLIP_SCROLL;
    scroll_att.flags = GISHUR_SCROLL_CLIP_X | GISHUR_SCROLL_CLIP_Y;
    scroll_att.topology = gishur_topology_empty();
    gishur_attach_idx scroll_idx{};
    check(gishur_attach_push(ctx, &scroll_att, &scroll_idx) == GISHUR_OK, __LINE__);

    gishur_decl root = gishur_decl_default(gishur_id_make(1U), gishur_node_idx_invalid());
    root.width = gishur_size_fixed(300.0f);
    root.height = gishur_size_fixed(60.0f);
    root.gap = 10.0f;
    root.attach = scroll_idx;
    gishur_node_idx root_idx{};
    check(gishur_node_push(ctx, &root, &root_idx) == GISHUR_OK, __LINE__);

    gishur_decl label = gishur_decl_default(gishur_id_make(2U), root_idx);
    label.flags = GISHUR_DECL_HAS_TEXT;
    label.text.utf8 = "layout";
    label.text.len = 6U;
    label.height = gishur_size_fit(0.0f, 0.0f);
    gishur_node_idx label_idx{};
    check(gishur_node_push(ctx, &label, &label_idx) == GISHUR_OK, __LINE__);

    gishur_decl spacer = gishur_decl_default(gishur_id_make(3U), root_idx);
    spacer.width = gishur_size_grow(0.0f, 0.0f);
    spacer.height = gishur_size_fixed(20.0f);
    gishur_node_idx spacer_idx{};
    check(gishur_node_push(ctx, &spacer, &spacer_idx) == GISHUR_OK, __LINE__);

    gishur_frame frame{};
    check(gishur_frame_commit(ctx, &frame) == GISHUR_OK, __LINE__);
    check(frame.sequence == 1U, __LINE__);
    check(frame.node_count == 3U, __LINE__);
    check_near(frame.boxes[label_idx.value].width, 48.0f, __LINE__);
    check_near(frame.boxes[label_idx.value].height, 18.0f, __LINE__);
    check_near(frame.boxes[spacer_idx.value].width, 242.0f, __LINE__);
    check(frame.reasons[label_idx.value].x == GISHUR_REASON_FIT_TEXT, __LINE__);
    check(frame.reasons[spacer_idx.value].x == GISHUR_REASON_GROW_WATERFILL, __LINE__);

    gishur_paragraph_result pr{};
    check(gishur_frame_find_paragraph(&frame, label_idx, &pr), __LINE__);
    check(pr.token.handle == 2U, __LINE__);

    /* Scroll reposition from C++26 updates child coordinates with zero text callbacks. */
    const uint32_t calls_before = tc.calls;
    gishur_scroll_update upd{};
    upd.id = gishur_id_make(1U);
    upd.offset_x = 15.0f;
    upd.offset_y = 22.5f;
    check(gishur_reposition_scrolls(ctx, &upd, 1U, &frame) == GISHUR_OK, __LINE__);
    check(tc.calls == calls_before, __LINE__);
    check(frame.sequence == 2U, __LINE__);
    check_near(frame.boxes[label_idx.value].x, -15.0f, __LINE__);
    check_near(frame.boxes[label_idx.value].y, -22.5f, __LINE__);
    check_near(frame.boxes[spacer_idx.value].x, 43.0f, __LINE__);
    check_near(frame.boxes[spacer_idx.value].y, -22.5f, __LINE__);

    gishur_scroll_update bad_upd{};
    bad_upd.id = gishur_id_make(1U);
    bad_upd.offset_x = NAN;
    bad_upd.offset_y = 0.0f;
    check(gishur_reposition_scrolls(ctx, &bad_upd, 1U, &frame) == GISHUR_ERR_INVALID_ARG, __LINE__);
    check(gishur_committed_frame(ctx).sequence == 2U, __LINE__);

    /* Overflow on a direct solve keeps committed frame 2 intact. */
    std::array<gishur_decl, 9> too_many{};
    for (uint32_t i = 0; i < 9U; ++i) {
        too_many[i] = gishur_decl_default(gishur_id_make(10U + i), gishur_node_idx_invalid());
    }
    check(gishur_solve_decls(ctx, &cfg, too_many.data(), 9U, nullptr, 0U, &frame) == GISHUR_ERR_NO_CAPACITY, __LINE__);
    const gishur_frame committed = gishur_committed_frame(ctx);
    check(committed.sequence == 2U && committed.node_count == 3U, __LINE__);

    /* Verify C++26 hit-testing: both children scrolled completely above clip y=0 miss; reposition restores hits. */
    gishur_rect vis{};
    check(!gishur_ctx_node_visible_rect(ctx, label_idx, nullptr, &vis), __LINE__);
    check(!gishur_ctx_node_visible_rect(ctx, spacer_idx, nullptr, &vis), __LINE__);
    gishur_hit_result root_hit{};
    check(gishur_ctx_hit_test(ctx, 50.0f, 1.0f, nullptr, &root_hit), __LINE__);
    check(root_hit.id.value == 1U, __LINE__);

    uint32_t snap_count = 0U;
    gishur_hit_config hcfg = gishur_hit_config_default();
    hcfg.scale_x = 1.5f;
    hcfg.scale_y = 1.5f;
    hcfg.snap = cpp_snap_rect;
    hcfg.snap_user_data = &snap_count;
    gishur_scroll_update upd_back{};
    upd_back.id = gishur_id_make(1U);
    upd_back.offset_x = 0.0f;
    upd_back.offset_y = 0.0f;
    check(gishur_reposition_scrolls(ctx, &upd_back, 1U, &frame) == GISHUR_OK, __LINE__);
    std::array<gishur_hit_result, 4> hits{};
    const uint32_t hit_n = gishur_ctx_hit_test_all(ctx, 90.0f, 10.0f, &hcfg, hits.data(), 4U);
    check(hit_n == 2U, __LINE__);
    check(hits[0].id.value == 3U && hits[1].id.value == 1U, __LINE__);
    check(snap_count > 0U, __LINE__);

    /* Verify C++26 interoperability of tracks and sliver APIs. */
    std::array<gishur_track_spec, 2> tracks{};
    tracks[0].kind = GISHUR_TRACK_FIXED;
    tracks[0].preferred_size = 100.0f;
    tracks[0].flags = GISHUR_TRACK_VISIBLE;
    tracks[1].kind = GISHUR_TRACK_GROW;
    tracks[1].min_size = 80.0f;
    tracks[1].max_size = 400.0f;
    tracks[1].weight = 2.0f;
    tracks[1].flags = GISHUR_TRACK_VISIBLE;
    std::array<float, 2> track_widths{};
    check(gishur_tracks_solve_weighted(tracks.data(), 2U, 300.0f, 0.0f, track_widths.data()) == GISHUR_OK, __LINE__);
    check_near(track_widths[0], 100.0f, __LINE__);
    check_near(track_widths[1], 200.0f, __LINE__);

    gishur_sliver_spec sspec{};
    sspec.total_items = 1000000ULL;
    sspec.item_extent = 23.0;
    sspec.viewport_origin = 22998900.25;
    sspec.viewport_extent = 1080.0f;
    sspec.overscan = 8U;
    gishur_sliver_window swin{};
    check(gishur_sliver_compute_window(&sspec, &swin) == GISHUR_OK, __LINE__);
    check(swin.visible_count == 56U, __LINE__);

    std::printf("test_cpp26: all checks passed\n");
    return 0;
}
