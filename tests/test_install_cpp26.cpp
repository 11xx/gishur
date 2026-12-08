#include <gishur.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

static_assert(sizeof(gishur_box) == 24);
static_assert(sizeof(gishur_reasons) == 2);

namespace {

void check(bool cond, int line) {
    if (!cond) {
        std::fprintf(stderr, "FAIL test_install_cpp26.cpp:%d\n", line);
        std::exit(1);
    }
}

void check_near(float a, float b, int line) {
    const float diff = a - b;
    if (diff < -1e-3f || diff > 1e-3f) {
        std::fprintf(stderr, "FAIL test_install_cpp26.cpp:%d (%.4f vs %.4f)\n", line, static_cast<double>(a),
                     static_cast<double>(b));
        std::exit(1);
    }
}

} // namespace

int main() {
    gishur_limits limits = gishur_limits_default();
    limits.max_nodes = 8U;
    limits.max_attachments = 4U;
    limits.max_cache_entries = 8U;

    const std::size_t req = gishur_required_memory(&limits);
    check(req > 0U, __LINE__);

    const std::size_t align = alignof(std::max_align_t);
    std::vector<std::byte> storage(req + align);
    const auto addr = reinterpret_cast<std::uintptr_t>(storage.data());
    const std::size_t offset = (align - (addr % align)) % align;

    gishur_mem_desc mem{};
    mem.data = storage.data() + offset;
    mem.size = req;
    mem.alignment = align;
    mem.kind = GISHUR_STORAGE_RAW_BYTES;

    gishur_ctx *ctx = nullptr;
    check(gishur_init(mem, &limits, &ctx) == GISHUR_OK, __LINE__);
    check(ctx != nullptr, __LINE__);

    gishur_solve_config cfg{};
    cfg.viewport_width = 400.0f;
    cfg.viewport_height = 100.0f;
    cfg.env_rev = gishur_rev_make(1U);
    cfg.mode_flags = GISHUR_MODE_CORE;

    gishur_attach scroll_att{};
    scroll_att.kind = GISHUR_ATTACH_CLIP_SCROLL;
    scroll_att.flags = GISHUR_SCROLL_CLIP_X | GISHUR_SCROLL_CLIP_Y;
    scroll_att.topology = gishur_topology_empty();

    std::array<gishur_decl, 3> decls{};
    decls[0] = gishur_decl_default(gishur_id_make(1U), gishur_node_idx_invalid());
    decls[0].width = gishur_size_fixed(300.0f);
    decls[0].height = gishur_size_fixed(40.0f);
    decls[0].gap = 10.0f;
    decls[0].attach = gishur_attach_idx_make(0U);

    decls[1] = gishur_decl_default(gishur_id_make(2U), gishur_node_idx_make(0U));
    decls[1].width = gishur_size_fixed(90.0f);
    decls[1].height = gishur_size_fixed(20.0f);

    decls[2] = gishur_decl_default(gishur_id_make(3U), gishur_node_idx_make(0U));
    decls[2].width = gishur_size_grow(0.0f, 0.0f);
    decls[2].height = gishur_size_fixed(20.0f);

    gishur_frame frame{};
    check(gishur_solve_decls(ctx, &cfg, decls.data(), 3U, &scroll_att, 1U, &frame) == GISHUR_OK, __LINE__);
    check(frame.sequence == 1U, __LINE__);
    check(frame.node_count == 3U, __LINE__);

    gishur_scroll_update upd{};
    upd.id = gishur_id_make(1U);
    upd.offset_x = 20.0f;
    upd.offset_y = 5.0f;
    check(gishur_reposition_scrolls(ctx, &upd, 1U, &frame) == GISHUR_OK, __LINE__);
    check(frame.sequence == 2U, __LINE__);

    gishur_box grow_box{};
    check(gishur_frame_find_box(&frame, gishur_id_make(3U), nullptr, &grow_box), __LINE__);
    check_near(grow_box.x, 80.0f, __LINE__);
    check_near(grow_box.y, -5.0f, __LINE__);
    check_near(grow_box.width, 200.0f, __LINE__);
    check(std::strcmp(gishur_status_name(GISHUR_OK), "ok") == 0, __LINE__);

    gishur_rect vis{};
    check(gishur_ctx_node_visible_rect(ctx, gishur_node_idx_make(2U), nullptr, &vis), __LINE__);
    check_near(vis.y, 0.0f, __LINE__);
    check_near(vis.height, 15.0f, __LINE__);
    gishur_hit_result hit{};
    const gishur_hit_config hcfg = gishur_hit_config_default();
    check(gishur_ctx_hit_test(ctx, 100.0f, 10.0f, &hcfg, &hit), __LINE__);
    check(hit.id.value == 3U, __LINE__);
    check(gishur_ctx_hit_test_all(ctx, 100.0f, 10.0f, &hcfg, nullptr, 0U) == 2U, __LINE__);

    std::array<gishur_track_spec, 2> tracks{};
    tracks[0].kind = GISHUR_TRACK_FIXED;
    tracks[0].preferred_size = 100.0f;
    tracks[0].flags = GISHUR_TRACK_VISIBLE;
    tracks[1].kind = GISHUR_TRACK_GROW;
    tracks[1].min_size = 50.0f;
    tracks[1].max_size = 400.0f;
    tracks[1].weight = 1.0f;
    tracks[1].flags = GISHUR_TRACK_VISIBLE;

    std::array<float, 2> widths{};
    check(gishur_tracks_solve_weighted(tracks.data(), 2U, 300.0f, 0.0f, widths.data()) == GISHUR_OK, __LINE__);
    check_near(widths[0], 100.0f, __LINE__);
    check_near(widths[1], 200.0f, __LINE__);

    gishur_sliver_spec sliver{};
    sliver.total_items = 10000ULL;
    sliver.item_extent = 24.0;
    sliver.viewport_origin = 2400.0;
    sliver.viewport_extent = 240.0f;
    sliver.overscan = 2U;
    gishur_sliver_window win{};
    check(gishur_sliver_compute_window(&sliver, &win) == GISHUR_OK, __LINE__);
    check(win.visible_count == 14U, __LINE__);

    std::printf("test_install_cpp26: ok\n");
    return 0;
}
