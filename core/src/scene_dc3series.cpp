#include "arisa32/scene.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <string>

namespace dc4scene {
namespace {

// DC3PP.EXE 0x7AC98: 80 Music Mode tracks mapped to AdvData/MUSIC/NNN.pcm IDs.
constexpr int kDc3ppMusicBgmIds[80] = {
    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 14, 15, 16, 17, 18, 19, 20, 21,
    22, 23, 25, 27, 28, 29, 32, 33, 34, 35, 36, 40, 80, 81, 82, 83, 84, 85, 86, 87,
    88, 89, 90, 91, 110, 111, 113, 129, 136, 138, 142, 143, 144, 148, 149, 150, 151, 152, 153, 154,
    155, 156, 158, 160, 161, 162, 163, 165, 169, 170, 171, 174, 175, 176, 177, 192, 199, 201, 202, 203
};
constexpr int kDc3ppMusicCount = 80;
constexpr int kDc3ppMusicVisible = 14;
constexpr int kDc3ppMusicMaxScroll = kDc3ppMusicCount - kDc3ppMusicVisible;

// DC3WY: 74 Music Mode tracks matching AdvData/MUSIC/NNN.pcm.
constexpr int kDc3wyMusicBgmIds[] = {
    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 14, 15, 16, 17, 18, 19, 20, 21,
    22, 23, 24, 25, 27, 29, 30, 31, 32, 33, 34, 35, 36, 40, 80, 81, 83, 84, 85, 110,
    111, 116, 129, 142, 143, 144, 149, 150, 151, 152, 153, 154, 156, 158, 159, 162, 163, 170, 174, 175,
    176, 177, 199, 260, 261, 262, 263, 264, 265, 270, 271, 272, 273, 274
};
// DC3DD: 88 Music Mode tracks matching AdvData/MUSIC/NNN.pcm.
constexpr int kDc3ddMusicBgmIds[] = {
    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 14, 15, 16, 17, 18, 19, 20, 21,
    22, 23, 27, 28, 29, 31, 32, 33, 34, 35, 36, 40, 80, 81, 82, 83, 84, 85, 109, 110,
    112, 113, 115, 116, 121, 122, 130, 131, 132, 133, 134, 136, 138, 142, 143, 144, 146, 148, 149, 150,
    151, 152, 153, 155, 156, 160, 162, 163, 173, 175, 176, 178, 184, 185, 187, 188, 191, 193, 199, 260,
    261, 262, 263, 265, 280, 281, 282, 283
};

}  // namespace

int SceneRunner::dc3_music_track_count() const {
    if (is_dc3wy_profile_) return int(std::size(kDc3wyMusicBgmIds));
    if (is_dc3dd_profile_) return int(std::size(kDc3ddMusicBgmIds));
    return 0;
}

int SceneRunner::dc3_music_visible_rows() const {
    return (is_dc3wy_profile_ || is_dc3dd_profile_) ? 8 : 0;
}

int SceneRunner::dc3_music_bgm_id(int track) const {
    if (is_dc3wy_profile_) {
        const int clamped = std::clamp(track, 0, int(std::size(kDc3wyMusicBgmIds)) - 1);
        return kDc3wyMusicBgmIds[clamped];
    }
    if (is_dc3dd_profile_) {
        const int clamped = std::clamp(track, 0, int(std::size(kDc3ddMusicBgmIds)) - 1);
        return kDc3ddMusicBgmIds[clamped];
    }
    return 0;
}

bool SceneRunner::dc3_scene_prefix_matches(const std::string& script) const {
    if (is_dc3pp_profile_) return script.rfind("dc3pp_", 0) == 0;
    if (is_dc3wy_profile_) return script.rfind("wy_", 0) == 0;
    if (is_dc3dd_profile_) return script.rfind("dd_", 0) == 0;
    return false;
}

void SceneRunner::load_dc3_sidebar() {
    const int sheet = dc3_advmenu_sheet();
    load_sheet(sheet, dc3_advmenu_asset());
    sidebar_buttons_.clear();
    ds_upper_chips_.clear();
    ds_upper_chips_.push_back(UiChip{860, 16, 0, 544, is_dc3pp_profile_ ? 164 : 168, is_dc3pp_profile_ ? 351 : 324, sheet, true});
    struct Entry { int y; int sy; const char* action; };
    static constexpr Entry kEntries[] = {
        {72, 544, ":ds"},
        {108, 580, ":dl"},
        {144, 616, ":option"},
        {180, 652, ":sidebarwin"},
        {216, 688, ":aatitle"},
        {252, 724, ":sidebarclose"},
    };
    const int sx0 = is_dc3pp_profile_ ? 164 : 169;
    const int sx1 = is_dc3pp_profile_ ? 316 : 321;
    const int sx2 = is_dc3pp_profile_ ? 468 : 473;
    const int cw = is_dc3pp_profile_ ? 152 : 151;
    const int ch = is_dc3pp_profile_ ? 36 : 35;
    for (const auto& entry : kEntries) {
        UiButton b;
        b.x = int(std::lround(872 * 1.25));
        b.y = int(std::lround(entry.y * 1.25));
        b.w = int(std::lround(152 * 1.25));
        b.h = int(std::lround(36 * 1.25));
        b.action = entry.action;
        b.state[0] = UiChip{872, entry.y, sx0, entry.sy, cw, ch, sheet, true};
        b.state[1] = UiChip{872, entry.y, sx1, entry.sy, cw, ch, sheet, true};
        b.state[2] = UiChip{872, entry.y, sx2, entry.sy, cw, ch, sheet, true};
        sidebar_buttons_.push_back(b);
    }
}

void SceneRunner::start_dc3_break(int parameter) {
    if (!animation_enabled_ || !effects_enabled_ || !visual_effects_enabled_) return;
    constexpr int atlas_tile = DsBreakTransition::tile_size;
    constexpr int ticks = DsBreakTransition::ticks;
    const char* atlas_name = is_dc3pp_profile_ ? "system/eff.crx" : "system/effbreak.crx";
    if (!load_grp_crx(atlas_name, &ds_break_.atlas, nullptr) ||
        ds_break_.atlas.w < atlas_tile * ticks || ds_break_.atlas.h < atlas_tile) return;
    if (frame_.size() != size_t(kScreenW) * kScreenH * 4) return;

    ds_break_.source = frame_;
    ds_break_.elapsed_ms = 0;
    ds_break_.parameter = parameter;
    ds_break_.pending_script.clear();
    // DC3WY/DC3DD run natively at 1024x576 (32x18 grid of 32px tiles), scaled 1.25x to 1280x720 (40px cells).
    const int cell = (is_dc3wy_profile_ || is_dc3dd_profile_) ? 40 : atlas_tile;
    ds_break_.cell_size = cell;
    const int columns = kScreenW / cell;
    const int rows = (kScreenH + cell - 1) / cell;
    ds_break_.tiles.resize(size_t(columns) * rows);
    int max_end = ticks;
    for (size_t i = 0; i < ds_break_.tiles.size(); ++i) {
        auto& tile = ds_break_.tiles[i];
        const int col = int(i % columns);
        const int row = int(i / columns);
        if (parameter == 5) {
            // Diagonal top-left to bottom-right wave matching DC3 scenario select break (0E 16, 5).
            tile.age = -(col + 2 * row) / 2;
            tile.vx = 2 - (effect_random(32768) & 8);
            tile.vy = 2 - (effect_random(32768) & 8);
            tile.life = ticks;
            max_end = std::max(max_end, -tile.age + ticks);
        } else {
            tile.age = 0;
            tile.vx = 32 - effect_random(64);
            tile.vy = 32 - (effect_random(64) & 48);
            tile.life = 16 + effect_random(32);
        }
    }
    ds_break_.total_ticks = max_end;
    script_wait_ms_ = max_end * DsBreakTransition::tick_ms;
    script_wait_pending_ = script_wait_skippable_ = true;
}

void SceneRunner::finish_dc3_break() {
    if (!ds_break_.active()) return;
    const std::string pending = std::move(ds_break_.pending_script);
    ds_break_ = {};
    script_wait_ms_ = 0;
    std::fill(frame_.begin(), frame_.end(), 0);
    for (size_t pixel = 3; pixel < frame_.size(); pixel += 4) frame_[pixel] = 255;
    scene_dirty_ = true;
    if (!pending.empty()) {
        script_wait_pending_ = false;
        if (load_script(pending)) advance_to_next_text();
    }
}

void SceneRunner::draw_dc3_break() {
    constexpr int atlas_tile = DsBreakTransition::tile_size;
    const int cell = ds_break_.cell_size > 0 ? ds_break_.cell_size : atlas_tile;
    const int columns = kScreenW / cell;
    const int tick = int(ds_break_.elapsed_ms / DsBreakTransition::tick_ms);
    const auto& atlas = ds_break_.atlas;
    std::fill(frame_.begin(), frame_.end(), 0);
    for (size_t pixel = 3; pixel < frame_.size(); pixel += 4) frame_[pixel] = 255;

    for (size_t i = 0; i < ds_break_.tiles.size(); ++i) {
        const auto& tile = ds_break_.tiles[i];
        const int local_tick = tick + tile.age;
        if (local_tick < 0) {
            const int x = int(i % columns) * cell;
            const int y = int(i / columns) * cell;
            for (int row = 0; row < std::min(cell, kScreenH - y); ++row) {
                const size_t src_off = (size_t(y + row) * kScreenW + x) * 4;
                std::copy_n(ds_break_.source.data() + src_off,
                            size_t(std::min(cell, kScreenW - x)) * 4,
                            frame_.data() + src_off);
            }
            continue;
        }
        if (local_tick >= tile.life || local_tick >= DsBreakTransition::ticks) continue;
        const double time = local_tick * 0.08;
        const int x = int(i % columns) * cell + int(4 * tile.vx * time);
        const int y = int(i / columns) * cell + int(-tile.vy * time - 3.92 * time * time);
        for (int row = std::max(0, -y); row < std::min(cell, kScreenH - y); ++row) {
            const int v = cell == atlas_tile ? row : (row * atlas_tile / cell);
            for (int col = std::max(0, -x); col < std::min(cell, kScreenW - x); ++col) {
                const int u = cell == atlas_tile ? col : (col * atlas_tile / cell);
                const size_t mask = (size_t(v) * atlas.w + local_tick * atlas_tile + u) * 4;
                if (!atlas.rgba[mask + 3]) continue;
                const size_t pixel = (size_t(y + row) * kScreenW + x + col) * 4;
                std::copy_n(ds_break_.source.data() + pixel, 3, frame_.data() + pixel);
            }
        }
    }
}

void SceneRunner::exit_dc3_replay_with_break() {
    const std::string replay_end = data_ +
        ((is_dc3wy_profile_ || is_dc3dd_profile_) ? "/MES/sce_end.mes" : "/MES/sc_end.mes");
    if (is_dc3wy_profile_ || is_dc3dd_profile_) {
        if (audio_) audio_->stop_group(dc4::AudioGroup::Bgm, 350);
        draw(-1);
        start_dc3_break(4);
        if (ds_break_.active()) {
            ds_break_.pending_script = replay_end;
            return;
        }
    }
    if (load_script(replay_end)) advance_to_next_text();
}

bool SceneRunner::handle_dacapo_action(const std::string& action) {
    if (!is_dc3_profile_) return false;
    if (ds_replay_active_) {
        if (action == ":disabled" || replay_action_disabled(action)) return true;
        if (action == ":dsreplayexit" && ds_modal_buttons_.empty()) {
            const bool uses_sce_end = is_dc3wy_profile_ || is_dc3dd_profile_;
            const int msg_id = uses_sce_end ? 13 : 8;
            if (uses_sce_end && variable(93, msg_id) != 0) {
                exit_dc3_replay_with_break();
                return true;
            }
            show_dalsegno_confirmation(292, 160, msg_id, ":dsreplayyes", ":dsreplayno");
            return true;
        }
        if (action == ":dsreplayyes" || action == ":dsreplayno") {
            if (ds_modal_buttons_.empty() || ds_modal_buttons_.front().action != ":dsreplayyes") return true;
            const bool end_replay = action == ":dsreplayyes";
            if (end_replay) commit_dalsegno_confirmation_dont_ask();
            clear_dalsegno_modal();
            ds_focus_ = -1;
            scene_dirty_ = true;
            if (end_replay) exit_dc3_replay_with_break();
            return true;
        }
    }
    if (action == ":ppviewback" || action == ":ppviewnext") {
        if (!dc3pp_pub_view_.active) return false;
        vm_.write_variable(3, 5, action == ":ppviewback" ? 1 : 0);
        dc3pp_pub_view_ = {};
        script_wait_pending_ = false;
        script_wait_ms_ = 0;
        script_wait_skippable_ = true;
        advance_to_next_text();
        scene_dirty_ = true;
        return true;
    }
    if (dc3pp_music_.active && action.compare(0, 11, ":dc3ppmusic") == 0) {
        int track = -1;
        const char* p = action.c_str() + 11;
        auto res = std::from_chars(p, action.c_str() + action.size(), track);
        if (res.ec != std::errc{} || track < 0 || track >= kDc3ppMusicCount) return false;
        vm_.write_variable(99, 246, dc3pp_music_.scroll);
        vm_.write_variable(99, 253, track);
        vm_.write_variable(99, 254, track);
        dc3pp_music_.selected = track;
        if (jump_to_label("mplay")) advance_to_next_text();
        scene_dirty_ = true;
        return true;
    }
    if (dc3dd_grid_.active && action.compare(0, 10, ":dc3ddgrid") == 0) {
        int item_index = -1;
        const char* p = action.c_str() + 10;
        auto parsed = std::from_chars(p, action.c_str() + action.size(), item_index);
        if (parsed.ec != std::errc{} || item_index < 0 || size_t(item_index) >= dc3dd_grid_.items.size())
            return false;
        const auto& item = dc3dd_grid_.items[size_t(item_index)];
        dc3dd_grid_.last_focused_item = item_index;
        vm_.write_variable(9, 60, dc3dd_grid_.scroll);
        vm_.write_variable(99, 246, dc3dd_grid_.scroll);
        vm_.write_variable(99, 253, item_index);
        vm_.write_variable(99, 254, item_index);
        if (item.action.empty() || item.action == "menu") {
            scene_dirty_ = true;
            return true;
        }
        if (ds_modal_buttons_.empty() && open_dalsegno_gallery(item.action)) return true;
        if (jump_to_label(item.action)) advance_to_next_text();
        scene_dirty_ = true;
        return true;
    }
    return false;
}

bool SceneRunner::dispatch_dc3pp_music(const dc4::MesCommand& c) {
    using K = dc4::CmdKind;
    if (c.raw_op == 0x5E && c.kind == K::Words4) {
        dc3pp_music_.active = true;
        if (dc3pp_music_.rects.size() >= kDc3ppMusicVisible) dc3pp_music_.rects.clear();
        UiButton rect;
        rect.x = int16_t(c.words[0]);
        rect.y = int16_t(c.words[1]);
        rect.w = int16_t(c.words[2]) - rect.x;
        rect.h = int16_t(c.words[3]) - rect.y;
        dc3pp_music_.rects.push_back(rect);
        return true;
    }
    if (c.raw_op == 0x5F && c.kind == K::Words4) {
        dc3pp_music_.active = true;
        dc3pp_music_.pending_id = int(c.words[0]);
        if (dc3pp_music_.titles.size() < kDc3ppMusicCount) dc3pp_music_.titles.resize(kDc3ppMusicCount);
        return true;
    }
    if (dc3pp_music_.pending_id >= 0 && c.raw_op == 0x54 && c.kind == K::Str) {
        if (dc3pp_music_.pending_id < int(dc3pp_music_.titles.size()))
            dc3pp_music_.titles[size_t(dc3pp_music_.pending_id)] = c.str;
        dc3pp_music_.pending_id = -1;
        return true;
    }
    if (c.raw_op == 0x60 && dc3pp_music_.active) return true;
    if (c.raw_op == 0x4A) return true;
    if (c.raw_op == 0x1C && c.kind == K::Param2 && (c.p1 == 11 || c.p1 == 12 || c.p1 == 212)) {
        if (c.p1 == 11) {
            if (c.p2 == 0) {
                dc3pp_music_.playing = std::clamp(variable(99, 254), 0, kDc3ppMusicCount - 1);
                dc3pp_music_.selected = dc3pp_music_.playing;
            } else if (c.p2 == 2) {
                dc3pp_music_.active = false;
            }
            return true;
        }
        if (c.p1 == 12) {
            if (c.p2 == 0) {
                const int raw_scroll = variable(99, 246);
                dc3pp_music_.scroll = raw_scroll >= 255 ? 0 : std::clamp(raw_scroll, 0, kDc3ppMusicMaxScroll);
                const int raw_sel = variable(99, 253);
                dc3pp_music_.selected = raw_sel < kDc3ppMusicCount ? raw_sel : -1;
                if (variable(3, 11) != 0) dc3pp_music_.playing = -1;
            } else if (c.p2 == 1) {
                const bool finished = variable(3, 11) == 0 && (!audio_ || !audio_->channel_playing(0));
                vm_.write_variable(99, 250, finished ? 1 : 0);
            }
            return true;
        }
        const int target = std::clamp(variable(7, 98), 0, kDc3ppMusicCount - 1);
        const int top = std::clamp(variable(99, 246), 0, kDc3ppMusicMaxScroll);
        const bool outside = target < top || target >= top + kDc3ppMusicVisible;
        vm_.write_variable(7, 92, outside ? 1 : 0);
        return true;
    }
    if (dc3pp_music_.active && c.opcode() == dc4::Opcode::PLAY_BGM_ONCE &&
        c.words[0] == 0 && (c.words[1] == 10 || c.words[1] == 11)) {
        const int track = std::clamp(variable(7, 98), 0, kDc3ppMusicCount - 1);
        dc3pp_music_.playing = track;
        dc3pp_music_.selected = track;
        dc4::MesCommand play;
        play.op = dc4::opcode_byte(dc4::Opcode::PLAY_BGM_ONCE);
        play.dc3pp = true;
        play.kind = K::Words4;
        play.words[0] = uint16_t(kDc3ppMusicBgmIds[track]);
        play.words[1] = uint16_t(c.words[1] == 11 ? 1 : 0);
        scene_audio_.dispatch(play);
        scene_dirty_ = true;
        return true;
    }
    return false;
}

void SceneRunner::update_dc3pp_music() {
    if (!dc3pp_music_.active || variable(3, 11) != 0 || !audio_ || audio_->channel_playing(0)) return;
    if (variable(9, 30) == 1) return; // 1 Repeat loops in AudioEngine
    vm_.write_variable(99, 250, 1);
    if (jump_to_label("musicchg")) advance_to_next_text();
    scene_dirty_ = true;
}

void SceneRunner::draw_dc3pp_music() {
    if (!dc3pp_music_.active || dc3pp_music_.rects.empty()) return;
    const int count = std::min<int>(int(dc3pp_music_.rects.size()), kDc3ppMusicVisible);
    const int top = std::clamp(dc3pp_music_.scroll, 0, kDc3ppMusicMaxScroll);
    const int playing = variable(3, 11) == 0 ? std::clamp(variable(7, 98), 0, kDc3ppMusicCount - 1) : -1;
    const int selected = playing >= 0 ? playing : dc3pp_music_.selected;
    for (int slot = 0; slot < count; ++slot) {
        const int track = top + slot;
        if (track >= kDc3ppMusicCount) break;
        const auto& r = dc3pp_music_.rects[size_t(slot)];
        const int sx = int(std::lround(r.x * 1.25));
        const int sy = int(std::lround(r.y * 1.25));
        const int sw = int(std::lround(r.w * 1.25));
        const int sh = int(std::lround(r.h * 1.25));
        const bool hover = !dc3pp_music_.dragging &&
            pointer_x_ >= sx && pointer_x_ < sx + sw && pointer_y_ >= sy && pointer_y_ < sy + sh;
        const bool active = track == selected;
        const int badge_state = active ? 1 : hover ? 2 : 0;
        const int pill_sy = active ? 208 : hover ? 248 : 168;
        blit_chip(UiChip{r.x, r.y, ((track / 50) * 3 + badge_state) * 48, (track % 50) * 40, 48, 40, 11, true}, 255);
        blit_chip(UiChip{r.x + 48, r.y, 600, pill_sy, 292, 40, 10, true}, 255);
        if (font_ && size_t(track) < dc3pp_music_.titles.size() && !dc3pp_music_.titles[size_t(track)].empty()) {
            std::u16string title = sjis_to_utf16(dc3pp_music_.titles[size_t(track)]);
            const int tx = int(std::lround((r.x + 56) * 1.25));
            const int ty = int(std::lround((r.y + 27) * 1.25));
            const int max_w = int(std::lround(274 * 1.25));
            float px = 19.0f;
            while (px > 12.0f && font_->text_width(title, px) > max_w) px -= 1.0f;
            font_->rasterize_line(title, tx, ty, &frame_, kScreenW, kScreenH, px, 0xFFFFFF, false, 0u);
        }
    }
    if (font_ && selected >= 0 && size_t(selected) < dc3pp_music_.titles.size()) {
        char num[16];
        std::snprintf(num, sizeof(num), "%03d : ", selected + 1);
        std::u16string lcd = sjis_to_utf16(std::string(num) + dc3pp_music_.titles[size_t(selected)]);
        const int lx = int(std::lround(680 * 1.25));
        const int ly = int(std::lround(212 * 1.25));
        const int max_w = int(std::lround(310 * 1.25));
        float px = 20.0f;
        while (px > 13.0f && font_->text_width(lcd, px) > max_w) px -= 1.0f;
        font_->rasterize_line(lcd, lx, ly, &frame_, kScreenW, kScreenH, px, 0xFFFFFF, false, 0u);
    }
}

bool SceneRunner::touch_dc3pp_music(int action, int x, int y, std::string* triggered_action) {
    if (!dc3pp_music_.active || dc3pp_music_.rects.empty()) return false;
    if (action == 3) {
        const bool was = dc3pp_music_.dragging;
        dc3pp_music_.dragging = dc3pp_music_.moved = false;
        return was;
    }
    const auto hit_slot = [&]() -> int {
        const int count = std::min<int>(int(dc3pp_music_.rects.size()), kDc3ppMusicVisible);
        for (int slot = 0; slot < count; ++slot) {
            const auto& r = dc3pp_music_.rects[size_t(slot)];
            const int sx = int(std::lround(r.x * 1.25)), sy = int(std::lround(r.y * 1.25));
            const int sw = int(std::lround(r.w * 1.25)), sh = int(std::lround(r.h * 1.25));
            if (x >= sx && x < sx + sw && y >= sy && y < sy + sh) return slot;
        }
        return -1;
    };
    if (action == 0) {
        if (x < 240 || x >= 810) return false;
        dc3pp_music_.dragging = true;
        dc3pp_music_.moved = false;
        dc3pp_music_.drag_start_y = y;
        dc3pp_music_.drag_start_scroll = dc3pp_music_.scroll;
        return true;
    }
    if (!dc3pp_music_.dragging) return false;
    if (action == 2) {
        const int dy = y - dc3pp_music_.drag_start_y;
        if (std::abs(dy) > 10) dc3pp_music_.moved = true;
        if (dc3pp_music_.moved) {
            const int next_scroll = std::clamp(dc3pp_music_.drag_start_scroll - dy / 42, 0, kDc3ppMusicMaxScroll);
            if (next_scroll != dc3pp_music_.scroll) {
                dc3pp_music_.scroll = next_scroll;
                vm_.write_variable(99, 246, dc3pp_music_.scroll);
                scene_dirty_ = true;
            }
        }
        return true;
    }
    if (action == 1) {
        const bool tap = !dc3pp_music_.moved;
        dc3pp_music_.dragging = dc3pp_music_.moved = false;
        if (tap) {
            const int slot = hit_slot();
            if (slot >= 0 && dc3pp_music_.scroll + slot < kDc3ppMusicCount && triggered_action) {
                *triggered_action = ":dc3ppmusic" + std::to_string(dc3pp_music_.scroll + slot);
            }
        }
        return true;
    }
    return false;
}

void SceneRunner::draw_dc3pp_pub_viewer() {
    const auto it = layers_.find(1);
    const int max_scroll = (it != layers_.end() && it->second.valid()) ? std::max(0, it->second.h - 576) : 0;
    const bool at_top = dc3pp_pub_view_.scroll_y <= 0.5f;
    const bool at_bottom = dc3pp_pub_view_.scroll_y >= float(max_scroll) - 0.5f;
    const int up_sy = at_top ? 48 : (dc3pp_pub_view_.arrow_dir < 0 ? 0 : 24);
    const int dn_sy = at_bottom ? 48 : (dc3pp_pub_view_.arrow_dir > 0 ? 24 : 0);
    blit_chip(UiChip{984, 0, 0, up_sy, 40, 24, 11, true}, 255);
    blit_chip(UiChip{984, 552, 40, dn_sy, 40, 24, 11, true}, 255);
}

void SceneRunner::update_dc3pp_pub_viewer(uint32_t elapsed_ms) {
    if (!dc3pp_pub_view_.active || dc3pp_pub_view_.arrow_dir == 0) return;
    const auto it = layers_.find(1);
    const float max_scroll = (it != layers_.end() && it->second.valid()) ? float(std::max(0, it->second.h - 576)) : 0.0f;
    const float next = std::clamp(dc3pp_pub_view_.scroll_y + dc3pp_pub_view_.arrow_dir * float(elapsed_ms) * 0.45f, 0.0f, max_scroll);
    if (std::abs(next - dc3pp_pub_view_.scroll_y) > 0.1f) {
        dc3pp_pub_view_.scroll_y = next;
        scene_dirty_ = true;
    }
}

bool SceneRunner::touch_dc3pp_pub_viewer(int action, int x, int y, std::string* triggered_action) {
    if (!dc3pp_pub_view_.active) return false;
    const auto it = layers_.find(1);
    const float max_scroll = (it != layers_.end() && it->second.valid()) ? float(std::max(0, it->second.h - 576)) : 0.0f;
    if (action == 3) {
        dc3pp_pub_view_.dragging = dc3pp_pub_view_.moved = false;
        dc3pp_pub_view_.arrow_dir = 0;
        return true;
    }
    if (action == 0) {
        if (x >= 1210 && y < 60) { dc3pp_pub_view_.arrow_dir = -1; return true; }
        if (x >= 1210 && y >= 660) { dc3pp_pub_view_.arrow_dir = 1; return true; }
        dc3pp_pub_view_.dragging = true;
        dc3pp_pub_view_.moved = false;
        dc3pp_pub_view_.drag_start_y = y;
        dc3pp_pub_view_.drag_start_scroll = dc3pp_pub_view_.scroll_y;
        return true;
    }
    if (action == 2 && dc3pp_pub_view_.dragging) {
        const int dy = y - dc3pp_pub_view_.drag_start_y;
        if (std::abs(dy) > 8) dc3pp_pub_view_.moved = true;
        const float next = std::clamp(dc3pp_pub_view_.drag_start_scroll - float(dy) / 1.25f, 0.0f, max_scroll);
        if (std::abs(next - dc3pp_pub_view_.scroll_y) > 0.1f) {
            dc3pp_pub_view_.scroll_y = next;
            scene_dirty_ = true;
        }
        return true;
    }
    if (action == 1) {
        if (dc3pp_pub_view_.arrow_dir != 0) {
            dc3pp_pub_view_.arrow_dir = 0;
            return true;
        }
        const bool tap = dc3pp_pub_view_.dragging && !dc3pp_pub_view_.moved;
        dc3pp_pub_view_.dragging = dc3pp_pub_view_.moved = false;
        if (tap && triggered_action) *triggered_action = ":ppviewnext";
        return true;
    }
    return true;
}

bool SceneRunner::dispatch_dc3dd_grid(const dc4::MesCommand& c) {
    using K = dc4::CmdKind;
    if (ds_music_active_) return false;
    if (c.raw_op == 0x77 && c.kind == K::Words4) {
        dc3dd_grid_ = {};
        dc3dd_grid_.active = true;
        dc3dd_grid_.building = true;
        dc3dd_grid_.track_x = int16_t(c.words[0]);
        dc3dd_grid_.track_y = int16_t(c.words[1]);
        dc3dd_grid_.track_w = std::max(1, int16_t(c.words[2]) - dc3dd_grid_.track_x);
        dc3dd_grid_.track_h = std::max(1, int16_t(c.words[3]) - dc3dd_grid_.track_y);
        dc3dd_grid_.scroll = std::max(0, variable(9, 60));
        return true;
    }
    if (!dc3dd_grid_.building) return false;
    const auto op = c.opcode();
    if (op == dc4::Opcode::CONTROL || op == dc4::Opcode::END_CONTROL ||
        op == dc4::Opcode::WAIT_INPUT || op == dc4::Opcode::WAIT_INPUT_ALT ||
        op == dc4::Opcode::CLEAR_LAYOUT || op == dc4::Opcode::TRANSFER ||
        op == dc4::Opcode::TRANSFER_ALT || op == dc4::Opcode::TRANSITION ||
        c.raw_op == 0x40 || c.raw_op == 0x6C) {
        dc3dd_grid_.building = false;
        return false;
    }
    if (op == dc4::Opcode::LIST_RECT && c.kind == K::Words4) {
        UiButton slot;
        slot.x = int16_t(c.words[0]);
        slot.y = int16_t(c.words[1]);
        slot.w = int16_t(c.words[2]) - slot.x;
        slot.h = int16_t(c.words[3]) - slot.y;
        dc3dd_grid_.slots.push_back(slot);
        return true;
    }
    if (c.raw_op == 0xA7 && c.kind == K::Words4) {
        dc3dd_grid_.columns = std::max<int>(1, c.words[0]);
        return true;
    }
    if (c.raw_op == 0x6E && c.kind == K::Words4) {
        dc3dd_grid_.pending_meta_kind = 1;
        dc3dd_grid_.pending_meta_arg = int16_t(c.words[0]);
        dc3dd_grid_.pending_chip = UiChip{0, 0, int16_t(c.words[2]), int16_t(c.words[3]), 0, 0, 0, true};
        return true;
    }
    if (c.raw_op == 0x6F && c.kind == K::Words4) {
        dc3dd_grid_.pending_meta_kind = 2;
        dc3dd_grid_.pending_chip = UiChip{int16_t(c.words[0]), int16_t(c.words[1]),
                                          int16_t(c.words[2]), int16_t(c.words[3]), 0, 0, 0, true};
        return true;
    }
    if (op == dc4::Opcode::LIST_ID && c.kind == K::Words4) {
        Dc3ddGridItem item;
        item.id = int(c.words[0]);
        dc3dd_grid_.items.push_back(std::move(item));
        dc3dd_grid_.pending_meta_kind = 3;
        dc3dd_grid_.pending_chip = UiChip{0, 0, int16_t(c.words[2]), int16_t(c.words[3]), 0, 0, 0, true};
        return true;
    }
    if (op == dc4::Opcode::CHIP && c.kind == K::Words4) {
        auto& chip = dc3dd_grid_.pending_chip;
        if (dc3dd_grid_.pending_meta_kind == 1) {
            chip.w = c.words[0]; chip.h = c.words[1]; chip.sheet = c.words[2];
            if (c.words[3] == 65535) dc3dd_grid_.thumb_chip = chip;
            else if (c.words[3] == 1) dc3dd_grid_.hover_chip = chip;
            else if (c.words[3] == 2) dc3dd_grid_.down_chip = chip;
        } else if (dc3dd_grid_.pending_meta_kind == 2 && !dc3dd_grid_.items.empty()) {
            chip.w = c.words[0]; chip.h = c.words[1]; chip.sheet = c.words[2];
            if ((c.words[3] == 99 || c.words[3] == 0) && !dc3dd_grid_.items.back().frame.valid)
                dc3dd_grid_.items.back().frame = chip;
        } else if (dc3dd_grid_.pending_meta_kind == 3 && !dc3dd_grid_.items.empty()) {
            chip.w = std::max(0, int(c.words[0]) - chip.src_x);
            chip.h = std::max(0, int(c.words[1]) - chip.src_y);
            chip.sheet = c.words[2];
            dc3dd_grid_.items.back().thumb = chip;
        }
        dc3dd_grid_.pending_meta_kind = 0;
        return true;
    }
    if (c.raw_op == 0x51 && c.kind == K::Str) {
        if (!dc3dd_grid_.items.empty()) dc3dd_grid_.items.back().action = c.str;
        return true;
    }
    if (op == dc4::Opcode::LIST_TAG && c.kind == K::Words4) {
        if (c.words[2] == 1 && (c.words[3] == 1 || c.words[3] == 2)) {
            dc3dd_grid_.pending_caption_x = int16_t(c.words[0]);
            dc3dd_grid_.pending_caption_y = int16_t(c.words[1]);
            dc3dd_grid_.has_pending_caption = true;
        }
        return true;
    }
    if (op == dc4::Opcode::CAPTION && c.kind == K::Str) {
        if (dc3dd_grid_.has_pending_caption && !dc3dd_grid_.items.empty() &&
            dc3dd_grid_.items.back().caption.empty()) {
            std::string cap = c.str;
            if (cap.compare(0, 2, "@s") == 0) cap.erase(0, 2);
            std::replace(cap.begin(), cap.end(), '$', ' ');
            dc3dd_grid_.items.back().caption = std::move(cap);
            dc3dd_grid_.items.back().caption_x = dc3dd_grid_.pending_caption_x;
            dc3dd_grid_.items.back().caption_y = dc3dd_grid_.pending_caption_y;
        }
        dc3dd_grid_.has_pending_caption = false;
        return true;
    }
    return true;
}

void SceneRunner::draw_dc3dd_grid() {
    if (!dc3dd_grid_.active || dc3dd_grid_.slots.empty() || dc3dd_grid_.items.empty()) return;
    const int visible = int(dc3dd_grid_.slots.size());
    const int max_scroll = std::max(0, int(dc3dd_grid_.items.size()) - visible);
    const int var_scroll = std::clamp(variable(9, 60), 0, max_scroll);
    if (!dc3dd_grid_.dragging && !dc3dd_grid_.swipe_dragging) dc3dd_grid_.scroll = var_scroll;
    const int top = std::clamp(dc3dd_grid_.scroll, 0, max_scroll);
    int hovered_item = -1;
    for (int i = 0; i < visible; ++i) {
        const int idx = top + i;
        if (idx >= int(dc3dd_grid_.items.size())) break;
        const auto& slot = dc3dd_grid_.slots[size_t(i)];
        const auto& item = dc3dd_grid_.items[size_t(idx)];
        const int sx = int(std::lround(slot.x * 1.25));
        const int sy = int(std::lround(slot.y * 1.25));
        const int sw = int(std::lround(slot.w * 1.25));
        const int sh = int(std::lround(slot.h * 1.25));
        const bool hover = ds_modal_buttons_.empty() && !dc3dd_grid_.dragging && !dc3dd_grid_.swipe_dragging &&
            pointer_x_ >= sx && pointer_x_ < sx + sw && pointer_y_ >= sy && pointer_y_ < sy + sh;
        if (hover) hovered_item = idx;
        if (item.thumb.valid) {
            UiChip thumb = item.thumb;
            thumb.dst_x = slot.x;
            thumb.dst_y = slot.y;
            blit_chip(thumb, 255);
        }
        if (item.frame.valid) {
            UiChip frame = item.frame;
            frame.dst_x = slot.x + item.frame.dst_x;
            frame.dst_y = slot.y + item.frame.dst_y;
            blit_chip(frame, 255);
        }
        if (hover && !item.action.empty() && item.action != "menu") {
            const UiChip& overlay = (pointer_down_ && dc3dd_grid_.down_chip.valid)
                ? dc3dd_grid_.down_chip : dc3dd_grid_.hover_chip;
            if (overlay.valid) {
                UiChip ov = overlay;
                ov.dst_x = slot.x;
                ov.dst_y = slot.y;
                blit_chip(ov, 255);
            }
        }
    }
    if (dc3dd_grid_.thumb_chip.valid && dc3dd_grid_.track_h > 0) {
        UiChip thumb = dc3dd_grid_.thumb_chip;
        thumb.dst_x = dc3dd_grid_.track_x;
        const int travel = std::max(0, dc3dd_grid_.track_h - thumb.h);
        thumb.dst_y = dc3dd_grid_.track_y + (max_scroll > 0 ? top * travel / max_scroll : 0);
        blit_chip(thumb, 255);
    }
    const int caption_item = hovered_item >= 0 ? hovered_item : dc3dd_grid_.last_focused_item;
    if (font_ && caption_item >= 0 && size_t(caption_item) < dc3dd_grid_.items.size()) {
        const auto& item = dc3dd_grid_.items[size_t(caption_item)];
        if (!item.caption.empty()) {
            std::u16string text = sjis_to_utf16(item.caption);
            bool ascii = false;
            for (char16_t ch : text)
                if ((ch >= u'A' && ch <= u'Z') || (ch >= u'a' && ch <= u'z')) { ascii = true; break; }
            if (ascii) std::replace(text.begin(), text.end(), u'_', u' ');
            const int draw_x = int(std::lround(item.caption_x * 1.25));
            const int baseline = int(std::lround((item.caption_y + 24) * 1.25));
            const int avail = std::max(120, kScreenW - 24 - draw_x);
            float px = 21.0f;
            while (px > 13.0f && font_->text_width(text, px) > avail) px -= 1.0f;
            font_->rasterize_line(text, draw_x, baseline, &frame_, kScreenW, kScreenH, px);
        }
    }
}

bool SceneRunner::touch_dc3dd_grid(int action, int x, int y, std::string* triggered_action) {
    if (!dc3dd_grid_.active || dc3dd_grid_.slots.empty() || dc3dd_grid_.items.empty()) return false;
    const int visible = int(dc3dd_grid_.slots.size());
    const int max_scroll = std::max(0, int(dc3dd_grid_.items.size()) - visible);
    const int tx0 = int(std::lround((dc3dd_grid_.track_x - 10) * 1.25));
    const int tx1 = int(std::lround((dc3dd_grid_.track_x + dc3dd_grid_.track_w + 10) * 1.25));
    const int ty0 = int(std::lround(dc3dd_grid_.track_y * 1.25));
    const int ty1 = int(std::lround((dc3dd_grid_.track_y + dc3dd_grid_.track_h) * 1.25));
    const auto set_scroll = [&](int next) {
        const int clamped = std::clamp(next, 0, max_scroll);
        if (clamped == dc3dd_grid_.scroll) return;
        dc3dd_grid_.scroll = clamped;
        vm_.write_variable(9, 60, clamped);
        vm_.write_variable(99, 246, clamped);
        scene_dirty_ = true;
    };
    const auto hit_slot = [&]() -> int {
        for (int i = 0; i < visible; ++i) {
            const auto& r = dc3dd_grid_.slots[size_t(i)];
            const int sx = int(std::lround(r.x * 1.25)), sy = int(std::lround(r.y * 1.25));
            const int sw = int(std::lround(r.w * 1.25)), sh = int(std::lround(r.h * 1.25));
            if (x >= sx && x < sx + sw && y >= sy && y < sy + sh) return i;
        }
        return -1;
    };
    if (action == 3) {
        const bool was = dc3dd_grid_.dragging || dc3dd_grid_.swipe_dragging;
        dc3dd_grid_.dragging = dc3dd_grid_.swipe_dragging = dc3dd_grid_.moved = false;
        return was;
    }
    if (action == 0) {
        if (x >= tx0 && x < tx1 && y >= ty0 - 20 && y <= ty1 + 20) {
            dc3dd_grid_.dragging = true;
            if (y < ty0) set_scroll(dc3dd_grid_.scroll - dc3dd_grid_.columns);
            else if (y > ty1) set_scroll(dc3dd_grid_.scroll + dc3dd_grid_.columns);
            else if (ty1 > ty0) set_scroll(int(std::lround(double(y - ty0) * max_scroll / double(ty1 - ty0))));
            return true;
        }
        const int slot = hit_slot();
        if (slot >= 0) {
            dc3dd_grid_.swipe_dragging = true;
            dc3dd_grid_.moved = false;
            dc3dd_grid_.drag_start_y = y;
            dc3dd_grid_.drag_start_scroll = dc3dd_grid_.scroll;
            const int item = dc3dd_grid_.scroll + slot;
            if (item >= 0 && size_t(item) < dc3dd_grid_.items.size()) {
                dc3dd_grid_.last_focused_item = item;
                scene_dirty_ = true;
            }
            return true;
        }
        return false;
    }
    if (dc3dd_grid_.dragging) {
        if (ty1 > ty0) set_scroll(int(std::lround(double(y - ty0) * max_scroll / double(ty1 - ty0))));
        if (action == 1) dc3dd_grid_.dragging = false;
        return true;
    }
    if (!dc3dd_grid_.swipe_dragging) return false;
    if (action == 2) {
        const int dy = y - dc3dd_grid_.drag_start_y;
        if (std::abs(dy) > 12) dc3dd_grid_.moved = true;
        if (dc3dd_grid_.moved) {
            const int row_delta = -dy / 110;
            set_scroll(dc3dd_grid_.drag_start_scroll + row_delta * dc3dd_grid_.columns);
        }
        return true;
    }
    if (action == 1) {
        const bool tap = !dc3dd_grid_.moved;
        dc3dd_grid_.swipe_dragging = dc3dd_grid_.moved = false;
        if (tap) {
            const int slot = hit_slot();
            const int item = slot >= 0 ? dc3dd_grid_.scroll + slot : -1;
            if (item >= 0 && size_t(item) < dc3dd_grid_.items.size() && triggered_action) {
                *triggered_action = ":dc3ddgrid" + std::to_string(item);
            }
        }
        return true;
    }
    return false;
}

}  // namespace dc4scene
