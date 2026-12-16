#include "arisa32/scene.h"
#include "arisa32/resource.h"
#include "arisa32/names.h"
#include "arisa32/save_paths.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <filesystem>

namespace dc4scene {

bool SceneRunner::open_dalsegno_title(int reveal_chars) {
    if (!is_dalsegno_profile_) return false;
    if (ds_break_.active()) return true;
    set_sidebar_visible(false);
    set_pointer(-1, -1, false);
    draw(reveal_chars);
    return load_script(data_ + "/MES/GOTITLE.mes");
}

void SceneRunner::start_dalsegno_break(int parameter) {
    if (!animation_enabled_ || !effects_enabled_ || !visual_effects_enabled_ ||
        (!is_dc3pp_profile_ && variable(99, 10) == 0)) return;
    constexpr int tile_size = DsBreakTransition::tile_size;
    constexpr int ticks = DsBreakTransition::ticks;
    const char* atlas_name = is_dc3pp_profile_ ? "system/eff.crx" : "system/effbreak.crx";
    if (!load_grp_crx(atlas_name, &ds_break_.atlas, nullptr) ||
        ds_break_.atlas.w < tile_size * ticks || ds_break_.atlas.h < tile_size) return;

    ds_break_.source = frame_;
    ds_break_.elapsed_ms = 0;
    ds_break_.parameter = parameter;
    const int columns = kScreenW / tile_size;
    const int rows = (kScreenH + tile_size - 1) / tile_size;
    ds_break_.tiles.resize(size_t(columns) * rows);
    int max_end = ticks;
    for (size_t i = 0; i < ds_break_.tiles.size(); ++i) {
        auto& tile = ds_break_.tiles[i];
        const int col = int(i % columns);
        const int row = int(i / columns);
        if (parameter == 5) {
            // Diagonal top-left to bottom-right wave matching DC3/DS scenario select break.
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

void SceneRunner::finish_dalsegno_break() {
    if (!ds_break_.active()) return;
    ds_break_ = {};
    script_wait_ms_ = 0;
    std::fill(frame_.begin(), frame_.end(), 0);
    for (size_t pixel = 3; pixel < frame_.size(); pixel += 4) frame_[pixel] = 255;
    scene_dirty_ = true;
}

void SceneRunner::start_dalsegno_fade_from_black(int frames) {
    if (!animation_enabled_ || !effects_enabled_ || !visual_effects_enabled_ || frames <= 0) return;
    transition_snap_.assign(size_t(kScreenW) * kScreenH * 4, 0);
    for (size_t pixel = 3; pixel < transition_snap_.size(); pixel += 4) transition_snap_[pixel] = 255;
    transition_pending_ = true;
    transition_type_ = 0;
    start_transition(frames, false);
}

void SceneRunner::start_dalsegno_shake(int mode, int parameter) {
    (void)parameter;
    if (!animation_enabled_ || !effects_enabled_ || !visual_effects_enabled_ ||
        (!is_dc3pp_profile_ && variable(99, 10) == 0)) return;
    ds_shake_ = {};
    switch (mode) {
    case 3:
        ds_shake_ = {0, 200, 10.f, 8.f, 150};
        break;
    case 4:
        ds_shake_ = {0, 340, 14.f, 10.f, 0};
        break;
    case 6:
        ds_shake_ = {0, 460, 18.f, 22.f, 0};
        break;
    case 17:
        ds_shake_ = {0, 260, 0.f, 0.f, 200};
        break;
    default:
        return;
    }
    scene_dirty_ = true;
}

void SceneRunner::start_dalsegno_sprite_reaction(int mode, uint8_t mask) {
    if (!animation_enabled_ || !effects_enabled_) return;
    const size_t max_slots = is_dc3dd_profile_ ? 5 : 4;
    for (size_t slot = 0; slot < max_slots; ++slot) {
        if (!(mask & (1u << slot))) continue;
        auto& s = sprites_[slot];
        if (!s.img.valid()) continue;
        s.finish_motion();
        const int x = s.cur_x, y = s.cur_y;
        if (mode == 52) {
            queue_sprite_move(slot, x, y - 22, 4);
            queue_sprite_move(slot, x, y, 4);
            queue_sprite_move(slot, x, y - 10, 3);
            queue_sprite_move(slot, x, y, 3);
        } else if (mode == 51) {
            queue_sprite_move(slot, x + 12, y, 2);
            queue_sprite_move(slot, x - 12, y, 3);
            queue_sprite_move(slot, x + 8, y, 3);
            queue_sprite_move(slot, x - 8, y, 3);
            queue_sprite_move(slot, x + 4, y, 2);
            queue_sprite_move(slot, x, y, 2);
        }
    }
    scene_dirty_ = true;
}

void SceneRunner::draw_dalsegno_shake() {
    if (!ds_shake_.active() || frame_.size() != size_t(kScreenW) * kScreenH * 4) return;
    const double t = std::clamp(ds_shake_.elapsed_ms / ds_shake_.duration_ms, 0.0, 1.0);
    const double decay = 1.0 - t;
    const int ox = ds_shake_.amp_x > 0 ? int(std::lround(std::sin(t * 24.0) * ds_shake_.amp_x * decay)) : 0;
    const int oy = ds_shake_.amp_y > 0 ? int(std::lround(std::cos(t * 30.0) * ds_shake_.amp_y * decay)) : 0;
    if (ox != 0 || oy != 0) {
        const std::vector<uint8_t> src = frame_;
        for (int y = 0; y < kScreenH; ++y) {
            const int sy = std::clamp(y - oy, 0, kScreenH - 1);
            const uint8_t* src_row = src.data() + size_t(sy) * kScreenW * 4;
            uint8_t* dst_row = frame_.data() + size_t(y) * kScreenW * 4;
            for (int x = 0; x < kScreenW; ++x) {
                const int sx = std::clamp(x - ox, 0, kScreenW - 1);
                std::copy_n(src_row + size_t(sx) * 4, 4, dst_row + size_t(x) * 4);
            }
        }
    }
    const int flash = int(std::lround(ds_shake_.flash_alpha * decay));
    if (flash > 0) {
        for (size_t i = 0; i < frame_.size(); i += 4) {
            frame_[i] = uint8_t(frame_[i] + ((255 - frame_[i]) * flash) / 255);
            frame_[i + 1] = uint8_t(frame_[i + 1] + ((255 - frame_[i + 1]) * flash) / 255);
            frame_[i + 2] = uint8_t(frame_[i + 2] + ((255 - frame_[i + 2]) * flash) / 255);
        }
    }
}

void SceneRunner::draw_dalsegno_break() {
    constexpr int tile_size = DsBreakTransition::tile_size;
    constexpr int columns = kScreenW / tile_size;
    const int tick = int(ds_break_.elapsed_ms / DsBreakTransition::tick_ms);
    const auto& atlas = ds_break_.atlas;
    std::fill(frame_.begin(), frame_.end(), 0);
    for (size_t pixel = 3; pixel < frame_.size(); pixel += 4) frame_[pixel] = 255;

    // EFFBREAK moves an alpha mask over the stationary capture from the preceding frame.
    for (size_t i = 0; i < ds_break_.tiles.size(); ++i) {
        const auto& tile = ds_break_.tiles[i];
        const int local_tick = tick + tile.age;
        if (local_tick < 0) {
            const int x = int(i % columns) * tile_size;
            const int y = int(i / columns) * tile_size;
            for (int row = 0; row < std::min(tile_size, kScreenH - y); ++row) {
                const size_t src_off = (size_t(y + row) * kScreenW + x) * 4;
                std::copy_n(ds_break_.source.data() + src_off,
                            size_t(std::min(tile_size, kScreenW - x)) * 4,
                            frame_.data() + src_off);
            }
            continue;
        }
        if (local_tick >= tile.life || local_tick >= DsBreakTransition::ticks) continue;
        const double time = local_tick * 0.08;
        const int x = int(i % columns) * tile_size + int(4 * tile.vx * time);
        const int y = int(i / columns) * tile_size + int(-tile.vy * time - 3.92 * time * time);
        for (int row = std::max(0, -y); row < std::min(tile_size, kScreenH - y); ++row) {
            for (int col = std::max(0, -x); col < std::min(tile_size, kScreenW - x); ++col) {
                const size_t mask = (size_t(row) * atlas.w + local_tick * tile_size + col) * 4;
                if (!atlas.rgba[mask + 3]) continue;
                const size_t pixel = (size_t(y + row) * kScreenW + x + col) * 4;
                std::copy_n(ds_break_.source.data() + pixel, 3, frame_.data() + pixel);
            }
        }
    }
}

DalSegnoPlayback SceneRunner::dalsegno_playback() const {
    static constexpr int intervals[] = {120,100,80,65,50,40,30,24,18,12,6,0};
    return {intervals[std::clamp(variable(99, 26), 0, 11)],
            1000 + (20 - std::clamp(variable(99, 29), 0, 20)) * 150,
            variable(99, 28) != 0, variable(99, 209) != 0,
            variable(99, 210) != 0,
            is_dc3_profile_ ? (variable(99, 30) == 0) : (variable(99, 30) != 0)};
}

int SceneRunner::dalsegno_window_alpha() const {
    const int transparency = std::clamp(variable(100, 49), 0, 99);
    return ((99 - transparency) * 255 + 49) / 99;
}

int SceneRunner::dalsegno_audio_level(int enable_index, int volume_index) const {
    if (!variable(99, enable_index)) return 0;
    const int raw = variable(99, volume_index);
    if (is_dc3pp_profile_ && (volume_index == 7 || volume_index == 8 || volume_index == 9))
        return (std::clamp(raw, 0, 29) * 100 + 14) / 29;
    return std::clamp(raw, 0, 100);
}

float SceneRunner::dalsegno_movie_gain() const {
    return dalsegno_audio_level(203, 225) * dalsegno_audio_level(200, 207) / 10000.0f;
}

void SceneRunner::sync_dalsegno_audio_setting(uint16_t bank, uint16_t index) {
    if (!audio_) return;
    if (bank == 94 || bank == 95) {
        set_character_volume(index, variable(94, index), !variable(95, index));
        return;
    }
    if (is_dc3pp_profile_ && bank == 100 && index >= 60 && index <= 68) {
        set_character_volume(size_t(index - 60), 100, variable(100, index) != 0);
        return;
    }
    if (bank != 99) return;
    switch (index) {
    case 203: case 225:
        audio_->set_master_volume(dalsegno_audio_level(203, 225));
        break;
    case 14: case 7:
        audio_->set_user_volume(dc4::AudioGroup::Bgm, dalsegno_audio_level(14, 7));
        break;
    case 15: case 8:
        audio_->set_user_volume(dc4::AudioGroup::Se, dalsegno_audio_level(15, 8));
        break;
    case 5: case 9:
        audio_->set_user_volume(dc4::AudioGroup::Voice, dalsegno_audio_level(5, 9));
        break;
    case 200: case 207:
        audio_->set_movie_volume(dalsegno_audio_level(200, 207));
        break;
    }
}

void SceneRunner::sync_dalsegno_audio() {
    if (!audio_ || (!dc4::is_dalsegno_version(mes_.version) && !dc4::is_dc3_version(mes_.version))) return;
    for (int index : {225, 7, 8, 9, 207}) sync_dalsegno_audio_setting(99, index);
    if (is_dc3pp_profile_) {
        for (uint16_t index = 60; index <= 68; ++index) sync_dalsegno_audio_setting(100, index);
        return;
    }
    for (int index = 0; index <= 50; ++index) sync_dalsegno_audio_setting(94, index);
}

namespace {
// DSAO.exe 0x499140: Music Mode has gaps at BGM 23, 26 and 30.
constexpr int ds_bgm_ids[] = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,
    24,25,27,28,29,31,32,33,34,35,36,37,38,39,40,41,42,43,44,45};
// DSIF.EXE: Music Mode has 40 tracks matching AdvData/MUSIC/BGM*.pcm.
constexpr int dsif_bgm_ids[] = {1,2,4,5,7,8,10,11,12,13,14,16,17,18,19,20,21,22,24,25,
    27,28,31,32,33,35,36,37,39,50,51,52,53,54,55,56,57,58,59,60};

// DC3WY: 74 Music Mode tracks matching AdvData/MUSIC/NNN.pcm.
constexpr int dc3wy_bgm_ids[] = {
    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 14, 15, 16, 17, 18, 19, 20, 21,
    22, 23, 24, 25, 27, 29, 30, 31, 32, 33, 34, 35, 36, 40, 80, 81, 83, 84, 85, 110,
    111, 116, 129, 142, 143, 144, 149, 150, 151, 152, 153, 154, 156, 158, 159, 162, 163, 170, 174, 175,
    176, 177, 199, 260, 261, 262, 263, 264, 265, 270, 271, 272, 273, 274
};
// DC3DD: 88 Music Mode tracks matching AdvData/MUSIC/NNN.pcm.
constexpr int dc3dd_bgm_ids[] = {
    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 14, 15, 16, 17, 18, 19, 20, 21,
    22, 23, 27, 28, 29, 31, 32, 33, 34, 35, 36, 40, 80, 81, 82, 83, 84, 85, 109, 110,
    112, 113, 115, 116, 121, 122, 130, 131, 132, 133, 134, 136, 138, 142, 143, 144, 146, 148, 149, 150,
    151, 152, 153, 155, 156, 160, 162, 163, 173, 175, 176, 178, 184, 185, 187, 188, 191, 193, 199, 260,
    261, 262, 263, 265, 280, 281, 282, 283
};

int ds_music_track_count(bool is_dsif, bool is_dc3wy = false, bool is_dc3dd = false) {
    if (is_dc3wy) return 74;
    if (is_dc3dd) return 88;
    return is_dsif ? 40 : 42;
}
int ds_music_visible_rows(bool is_dc3wy = false, bool is_dc3dd = false) {
    return (is_dc3wy || is_dc3dd) ? 8 : 6;
}
int ds_music_max_scroll(bool is_dsif, bool is_dc3wy = false, bool is_dc3dd = false) {
    return ds_music_track_count(is_dsif, is_dc3wy, is_dc3dd) - ds_music_visible_rows(is_dc3wy, is_dc3dd);
}
int ds_music_bgm_id(bool is_dsif, int track, bool is_dc3wy = false, bool is_dc3dd = false) {
    const int clamped = std::clamp(track, 0, ds_music_track_count(is_dsif, is_dc3wy, is_dc3dd) - 1);
    if (is_dc3wy) return dc3wy_bgm_ids[clamped];
    if (is_dc3dd) return dc3dd_bgm_ids[clamped];
    return is_dsif ? dsif_bgm_ids[clamped] : ds_bgm_ids[clamped];
}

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

std::string catalogue_key(std::string name) {
    std::replace(name.begin(), name.end(), '\\', '/');
    name = dc4::save_lower(std::move(name));
    if (name.size() > 4 && name.substr(name.size() - 4) == ".mes") name.resize(name.size() - 4);
    return name;
}
}

void SceneRunner::award_dalsegno_scene(const std::string& script) {
    const bool match_prefix = is_dc3pp_profile_
        ? script.rfind("dc3pp_", 0) == 0
        : is_dc3wy_profile_
        ? script.rfind("wy_", 0) == 0
        : is_dc3dd_profile_
        ? script.rfind("dd_", 0) == 0
        : is_dalsegno_if_profile_
        ? script.rfind("fd_", 0) == 0
        : script.rfind("ds_", 0) == 0;
    if (ds_replay_active_ || !match_prefix) return;
    load_dalsegno_catalogue();
    const auto id = ds_scene_ids_.find(catalogue_key(script));
    if (id != ds_scene_ids_.end() && !variable(98, id->second)) set_variable(98, id->second, 1);
}

int SceneRunner::ds_music_repeat_var() const {
    return is_dc3dd_profile_ ? variable(100, 26) : variable(9, 30);
}

int SceneRunner::ds_music_playlist_var() const {
    return is_dc3dd_profile_ ? variable(100, 21) : variable(3, 29);
}

void SceneRunner::set_ds_music_playlist_var(int value) {
    vm_.write_variable(is_dc3dd_profile_ ? 100 : 3, is_dc3dd_profile_ ? 21 : 29, value);
}

int SceneRunner::ds_gallery_mask_slot() const {
    if (is_dc3dd_profile_) return 21;
    return is_dalsegno_if_profile_ ? 17 : 16;
}

void SceneRunner::award_dalsegno_cg(const std::string& name) {
    const auto key = catalogue_key(name);
    if (ds_replay_active_) return;
    if (!is_dc3_profile_ && key.rfind("bg/ev", 0) != 0) return;
    load_dalsegno_catalogue();
    const auto id = ds_cg_ids_.find(key);
    if (id != ds_cg_ids_.end() && !variable(97, id->second)) set_variable(97, id->second, 1);
}

void SceneRunner::start_dalsegno_wipe(int parameter) {
    const bool wipe = visual_effects_enabled_ && variable(99, 10) && mask_.valid();
    if (wipe && animation_enabled_ && effects_enabled_ && !transition_pending_ && !scene_frame_.empty()) {
        transition_snap_ = scene_frame_;
        transition_pending_ = true;
    }
    transition_type_ = 21;
    start_transition(wipe ? 12 * parameter : 0, false);
}

bool SceneRunner::open_dalsegno_gallery(const std::string& action) {
    if (catalogue_key(script_name_).rfind("cg_", 0) != 0 || action.rfind("cg", 0) != 0 ||
        action.size() <= 2 || !std::all_of(action.begin() + 2, action.end(),
            [](char ch) { return ch >= '0' && ch <= '9'; })) return false;
    const auto tile = std::find_if(buttons_.begin(), buttons_.end(), [&](const auto& button) {
        return button.action == action;
    });
    const auto grid_tile = std::find_if(dc3dd_grid_.items.begin(), dc3dd_grid_.items.end(),
        [&](const auto& item) { return item.action == action; });
    if (tile == buttons_.end() && grid_tile == dc3dd_grid_.items.end()) return true;
    load_dalsegno_catalogue();
    dc4::MesStream stream(mes_);
    dc4::MesCommand command;
    size_t start = 0;
    bool found = false;
    bool numeric_entry = false, wipe_routine = false;
    const int mask_slot = ds_gallery_mask_slot();
    // The PC's cg_next table follows the numeric display labels in script order.
    while (stream.next(&command)) {
        const auto op = dc4::mes_engine_command(command).opcode();
        if (op != dc4::Opcode::LABEL) {
            if (numeric_entry && op == dc4::Opcode::JUMP && command.str == "cg_draw2")
                ds_gallery_order_.back().wipe = true;
            if (wipe_routine && op == dc4::Opcode::LOAD_SLOT && command.p1 == mask_slot)
                ds_gallery_mask_ = command.str;
            if (wipe_routine && op == dc4::Opcode::TRANSITION && command.p1 == 21)
                ds_gallery_wipe_parameter_ = command.p2;
            continue;
        }
        numeric_entry = false;
        wipe_routine = command.str == "cg_draw2";
        if (command.str.rfind("cg", 0) != 0) continue;
        if (command.str == "cg_next") break;
        const char* end = command.str.data() + command.str.size();
        uint16_t id = 0;
        const auto parsed = std::from_chars(command.str.data() + 2, end, id);
        if (parsed.ec != std::errc{} || parsed.ptr != end || id >= ds_cg_names_.size()) continue;
        if (command.str == action) {
            start = ds_gallery_order_.size();
            found = true;
        }
        numeric_entry = true;
        ds_gallery_order_.push_back({id, false});
    }
    if (!found || !select_dalsegno_gallery_image(start, ds_gallery_order_.size()))
        close_dalsegno_gallery();
    return true;
}

bool SceneRunner::select_dalsegno_gallery_image(size_t index, size_t candidates) {
    for (size_t offset = 0; offset < candidates; ++offset) {
        const size_t position = (index + offset) % ds_gallery_order_.size();
        const auto [id, wipe] = ds_gallery_order_[position];
        if (!variable(97, id)) continue;
        Image image;
        if (!load_grp_crx(ds_cg_names_[id], &image, nullptr) || !image.valid()) continue;
        if (wipe && ds_gallery_wipe_parameter_ > 0 && visual_effects_enabled_ && variable(99, 10)) {
            snapshot_for_transition();
            load_slot(ds_gallery_mask_slot(), ds_gallery_mask_);
            start_dalsegno_wipe(ds_gallery_wipe_parameter_);
        }
        ds_gallery_index_ = position;
        ds_gallery_image_ = std::move(image);
        ++ds_gallery_revision_;
        ds_gallery_width_ = ds_gallery_height_ = 0;
        return true;
    }
    return false;
}

bool SceneRunner::advance_dalsegno_gallery() {
    if (!dalsegno_gallery_active()) return false;
    if (transition_active_) { finish_transition(); return true; }
    select_dalsegno_gallery_image(ds_gallery_index_ + 1, ds_gallery_order_.size() - 1);
    return true;
}

void SceneRunner::close_dalsegno_gallery() {
    if (dalsegno_gallery_wiping()) finish_transition();
    ds_gallery_image_ = {};
    ds_gallery_order_.clear();
    ds_gallery_mask_.clear();
    ds_gallery_wipe_parameter_ = 0;
    ds_gallery_width_ = ds_gallery_height_ = 0;
    ds_gallery_frame_.clear();
}

const std::vector<uint8_t>& SceneRunner::dalsegno_gallery_frame(int width, int height) {
    if (!dalsegno_gallery_active() || width < 1 || height < 1 || width > 8192 || height > 8192)
        return ds_gallery_frame_;
    if (width != ds_gallery_width_ || height != ds_gallery_height_) {
        fit_gallery_image(ds_gallery_image_, width, height, &ds_gallery_frame_);
        ds_gallery_width_ = width;
        ds_gallery_height_ = height;
    }
    return ds_gallery_frame_;
}

bool SceneRunner::dispatch_dalsegno_music(const dc4::MesCommand& c) {
    using K = dc4::CmdKind;
    const bool dc3_music = is_dc3wy_profile_ || is_dc3dd_profile_;
    if (c.raw_op == 0x1C && c.kind == K::Param2 && c.p1 >= 200 && c.p1 <= 202) {
        const int track_count = ds_music_track_count(is_dalsegno_if_profile_, is_dc3wy_profile_, is_dc3dd_profile_);
        const int visible = ds_music_visible_rows(is_dc3wy_profile_, is_dc3dd_profile_);
        const int max_scroll = ds_music_max_scroll(is_dalsegno_if_profile_, is_dc3wy_profile_, is_dc3dd_profile_);
        if (!ds_music_active_) {
            ds_music_active_ = true;
            ds_music_track_ = std::clamp(variable(7,98),0,track_count - 1);
            ds_music_scroll_ = std::clamp(variable(9,60),0,max_scroll);
            ds_music_repeat_ = std::clamp(ds_music_repeat_var(),0,2);
            if (ds_music_titles_.size() != size_t(track_count)) {
                ds_music_titles_.assign(size_t(track_count), {});
                dc4::MesFile music;
                const dc4::MesFile* source = nullptr;
                if (dc3_music && catalogue_key(script_name_) == "music") {
                    source = &mes_;
                } else if (music.load_file(dc4::resolve_asset(data_ + "/MES/MUSIC.mes"))) {
                    source = &music;
                }
                if (source) {
                    dc4::MesStream stream(*source); dc4::MesCommand item; int track = -1;
                    while (stream.next(&item)) {
                        const auto cmd = dc4::mes_engine_command(item);
                        const bool is_id = dc3_music ? (cmd.opcode() == dc4::Opcode::LIST_ID) : (cmd.raw_op == 0x72);
                        const bool is_cap = dc3_music ? (cmd.opcode() == dc4::Opcode::CAPTION) : (cmd.raw_op == 0x54);
                        if (is_id) track = cmd.words[0];
                        else if (is_cap && track >= 0 && track < track_count) {
                            if (ds_music_titles_[size_t(track)].empty())
                                ds_music_titles_[size_t(track)] = cmd.str;
                            track = -1;
                        }
                    }
                }
            }
            if (ds_music_titles_.size() != size_t(track_count)) {
                last_error_ = "Music Mode catalog could not be loaded";
                scene_end_ = true; return true;
            }
        }
        const auto any_music_checked = [&]() {
            return std::any_of(ds_music_checks_.begin(), ds_music_checks_.begin() + track_count,
                               [](bool check) { return check; });
        };
        if (c.p1 == 201) {
            if (c.p2 == 255 || c.p2 == 254) ds_music_checks_.fill(c.p2 == 255);
            else if (c.p2 < visible) {
                auto& checked = ds_music_checks_[size_t(ds_music_scroll_ + c.p2)]; checked = !checked;
            }
            if (!any_music_checked()) set_ds_music_playlist_var(0);
        } else if (c.p1 == 202) {
            ds_music_building_ = false;
            vm_.write_variable(3,0,c.p2 < visible && ds_music_checks_[size_t(ds_music_scroll_ + c.p2)] ? 1 : 0);
        } else if (c.p2 == 6) {
            ds_music_building_ = false;
            vm_.write_variable(3, 0, any_music_checked() ? 1 : 0);
        } else if (c.p2 == 99) {
            ds_music_building_ = false;
        } else if (c.p2 == 1 || c.p2 == 5) {
            if (c.p2 == 5) {
                ds_music_track_ = std::clamp(variable(99,254),0,track_count - 1);
                if (ds_music_playlist_var()) ds_music_checks_[size_t(ds_music_track_)] = true;
            }
            play_dalsegno_music();
        } else if (c.p2 == 2 || c.p2 == 3) {
            step_dalsegno_music(c.p2 == 2 ? 1 : -1);
        } else if (c.p2 == 0) {
            if (!any_music_checked()) set_ds_music_playlist_var(0);
            const int repeat = std::clamp(ds_music_repeat_var(),0,2);
            if (repeat != ds_music_repeat_ && variable(3,11) == 0) {
                const double position = audio_ ? audio_->channel_position(0) : 0;
                ds_music_repeat_ = repeat;
                if (play_dalsegno_music() && audio_) audio_->seek_channel(0,position);
            }
            ds_music_repeat_ = repeat;
        } else if (c.p2 == 4) {
            ds_music_building_ = false;
            if (dc3_music) {
                for (int slot = 0; slot < visible; ++slot) {
                    UiButton row{int(std::lround(406 * 1.25)), int(std::lround((192 + slot * 40) * 1.25)),
                                 int(std::lround(394 * 1.25)), int(std::lround(40 * 1.25))};
                    row.action = ":dsmusic" + std::to_string(slot);
                    buttons_.push_back(row);
                }
                UiButton up{int(std::lround(814 * 1.25)), int(std::lround(190 * 1.25)), 34, 24};
                UiButton down{int(std::lround(814 * 1.25)), int(std::lround(490 * 1.25)), 34, 24};
                up.action = ":dsmusicup"; down.action = ":dsmusicdown";
                buttons_.push_back(up); buttons_.push_back(down);
            } else {
                // The script has finished its six checkbox controls. Append row hit targets.
                for (int slot = 0; slot < 6; ++slot) {
                    UiButton row{348,248+slot*64,718,60}; row.action = ":dsmusic" + std::to_string(slot);
                    buttons_.push_back(row);
                }
                UiButton up{1118,232,30,22}, down{1118,618,30,22};
                up.action = ":dsmusicup"; down.action = ":dsmusicdown";
                buttons_.push_back(up); buttons_.push_back(down);
            }
        }
        vm_.write_variable(99,246,ds_music_scroll_);
        vm_.write_variable(99,253,ds_music_track_);
        vm_.write_variable(99,254,ds_music_track_);
        vm_.write_variable(7,98,ds_music_track_);
        scene_dirty_ = true;
        return true;
    }
    if (!ds_music_active_) return false;
    if (!dc3_music && c.raw_op == 0x70 && c.kind == K::Words4) {
        ds_music_building_ = true; return true;
    }
    if (dc3_music && (c.opcode() == dc4::Opcode::LIST_RECT || c.opcode() == dc4::Opcode::LIST_ID ||
                      c.opcode() == dc4::Opcode::LIST_TAG)) {
        ds_music_building_ = true;
        return true;
    }
    // Native list chip/caption definitions are not ordinary button layers.
    if (ds_music_building_) return true;
    return false;
}

bool SceneRunner::play_dalsegno_music() {
    dc4::MesCommand music;
    music.op = dc4::opcode_byte(dc4::Opcode::PLAY_BGM);
    music.ds = is_dalsegno_profile_;
    music.dsif = is_dalsegno_if_profile_;
    music.dc3wy = is_dc3wy_profile_;
    music.dc3dd = is_dc3dd_profile_;
    music.kind = dc4::CmdKind::Words4;
    music.words[0] = uint16_t(ds_music_bgm_id(is_dalsegno_if_profile_, ds_music_track_, is_dc3wy_profile_, is_dc3dd_profile_));
    music.words[1] = ds_music_repeat_var() == 0 ? 0 : 2;
    if (!scene_audio_.dispatch(music) || !scene_audio_.last_error().empty()) {
        last_error_ = scene_audio_.last_error(); vm_.write_variable(3,11,1); return false;
    }
    ds_music_has_title_ = true;
    vm_.write_variable(3,11,0);
    vm_.write_variable(99,189,0);
    vm_.write_variable(99,253,ds_music_track_);
    vm_.write_variable(99,254,ds_music_track_);
    vm_.write_variable(7,98,ds_music_track_);
    return true;
}

void SceneRunner::step_dalsegno_music(int direction) {
    const int track_count = ds_music_track_count(is_dalsegno_if_profile_, is_dc3wy_profile_, is_dc3dd_profile_);
    std::vector<int> tracks;
    const bool playlist = ds_music_playlist_var() != 0;
    for (int track = 0; track < track_count; ++track)
        if (!playlist || ds_music_checks_[size_t(track)]) tracks.push_back(track);
    if (tracks.empty()) { set_ds_music_playlist_var(0); for (int track = 0; track < track_count; ++track) tracks.push_back(track); }
    if (ds_music_repeat_var() == 2 && tracks.size() > 1) {
        tracks.erase(std::remove(tracks.begin(),tracks.end(),ds_music_track_),tracks.end());
        ds_music_random_ ^= ds_music_random_ << 13;
        ds_music_random_ ^= ds_music_random_ >> 17;
        ds_music_random_ ^= ds_music_random_ << 5;
        ds_music_track_ = tracks[ds_music_random_ % tracks.size()];
    } else for (int offset = 1; offset <= track_count; ++offset) {
        const int track = (ds_music_track_ + direction * offset + track_count * 2) % track_count;
        if (std::find(tracks.begin(),tracks.end(),track) != tracks.end()) { ds_music_track_ = track; break; }
    }
    vm_.write_variable(7,98,ds_music_track_);
}

void SceneRunner::refresh_dalsegno_music() {
    if (!ds_music_active_) return;
    vm_.write_variable(99,246,ds_music_scroll_);
    if (jump_to_label("reload")) advance_to_next_text();
    scene_dirty_ = true;
}

void SceneRunner::update_dalsegno_music() {
    if (!ds_music_active_ || !audio_ || !ds_music_has_title_ || !pending_movie_.empty()) return;
    if (variable(3, 11) != 0) {
        if (variable(99, 189) != 0) {
            vm_.write_variable(99, 189, 0);
            scene_dirty_ = true;
        }
        return;
    }
    if (audio_->channel_playing(0)) {
        const bool dragging_progress = captured_slider_ >= 0 &&
            size_t(captured_slider_) < buttons_.size() &&
            buttons_[size_t(captured_slider_)].slider_bank == 99 &&
            buttons_[size_t(captured_slider_)].slider_index == 189;
        if (!dragging_progress) {
            const int progress = std::clamp(int(std::lround(audio_->channel_fraction(0) * 99.0)), 0, 99);
            if (progress != variable(99, 189)) {
                vm_.write_variable(99, 189, progress);
                scene_dirty_ = true;
            }
        }
        return;
    }
    if (ds_music_repeat_var() != 0) step_dalsegno_music(1);
    play_dalsegno_music();
    refresh_dalsegno_music();
}

bool SceneRunner::touch_dalsegno_music_scroll(int action, int x, int y) {
    const bool dc3_music = is_dc3wy_profile_ || is_dc3dd_profile_;
    const int x0 = dc3_music ? 1010 : 1108, x1 = dc3_music ? 1062 : 1158;
    const int y0 = dc3_music ? 250 : 254, y1 = dc3_music ? 615 : 618;
    if (action == 0 && x >= x0 && x < x1 && y >= y0 && y <= y1) ds_music_drag_ = true;
    if (!ds_music_drag_) return false;
    if (action == 3) { ds_music_drag_ = false; return true; }
    const int max_scroll = ds_music_max_scroll(is_dalsegno_if_profile_, is_dc3wy_profile_, is_dc3dd_profile_);
    const int scroll = std::clamp(int(std::lround(double(y - y0) * max_scroll / double(y1 - y0))), 0, max_scroll);
    if (scroll != ds_music_scroll_) { ds_music_scroll_ = scroll; refresh_dalsegno_music(); }
    if (action == 1) ds_music_drag_ = false;
    return true;
}

void SceneRunner::draw_dalsegno_music() {
    const bool dc3_music = is_dc3wy_profile_ || is_dc3dd_profile_;
    const int track_count = ds_music_track_count(is_dalsegno_if_profile_, is_dc3wy_profile_, is_dc3dd_profile_);
    const int max_scroll = ds_music_max_scroll(is_dalsegno_if_profile_, is_dc3wy_profile_, is_dc3dd_profile_);
    const int music_sheet = is_dc3dd_profile_ ? 19 : is_dc3wy_profile_ ? 14 : is_dalsegno_if_profile_ ? 15 : 14;
    if (ds_music_titles_.size() != size_t(track_count)) return;
    if (dc3_music) {
        if (font_ && ds_music_has_title_) {
            const auto header = u"\u25c6" + sjis_to_utf16(ds_music_titles_[size_t(ds_music_track_)]);
            float hpx = 22.0f;
            while (hpx > 14.0f && font_->text_width(header, hpx) > 720) hpx -= 1.0f;
            font_->rasterize_line(header, 530, 62, &frame_, kScreenW, kScreenH, hpx, 0xFFFFFF, false, 0x183860u);
        }
        for (int slot = 0; slot < 8; ++slot) {
            const int track = ds_music_scroll_ + slot;
            if (track >= track_count) break;
            const int ny = 192 + slot * 40;
            const int sy_px = int(std::lround(ny * 1.25));
            const bool star_hover = pointer_x_ >= 468 && pointer_x_ < 508 && pointer_y_ >= sy_px && pointer_y_ < sy_px + 50;
            const bool hover = pointer_x_ >= 508 && pointer_x_ < 1000 && pointer_y_ >= sy_px && pointer_y_ < sy_px + 50;
            const bool focus = ds_focus_ >= 0 && size_t(ds_focus_) < buttons_.size() &&
                buttons_[size_t(ds_focus_)].action == ":dsmusic" + std::to_string(slot);
            const int row_sy = (ds_music_has_title_ && track == ds_music_track_) ? 88 : (hover || focus) ? 44 : 0;
            blit_chip(UiChip{374, ny, 0, row_sy, 426, 36, music_sheet, true}, 255);
            blit_chip(UiChip{star_hover ? 376 : 377, ny + 1, star_hover ? 426 : 458, 320, 31, 31, music_sheet, true}, 255);
            if (ds_music_checks_[size_t(track)]) {
                blit_chip(UiChip{377, ny, 534, 0, 33, 31, music_sheet, true}, 255);
            }
            if (font_) {
                const auto label = sjis_to_utf16(ds_music_titles_[size_t(track)]);
                float px = 20.0f;
                while (px > 13.0f && font_->text_width(label, px) > 474) px -= 1.0f;
                font_->rasterize_line(label, 514, int(std::lround((ny + 25) * 1.25)),
                    &frame_, kScreenW, kScreenH, px, 0xFFFFFF, false, 0x183860u);
            }
        }
        const int thumb_y = 208 + ds_music_scroll_ * 248 / std::max(1, max_scroll);
        const int thumb_sy = ds_music_drag_ ? 82
            : (pointer_x_ >= 1010 && pointer_x_ < 1062 && pointer_y_ >= 250 && pointer_y_ <= 615) ? 57 : 32;
        blit_chip(UiChip{818, thumb_y, 586, thumb_sy, 24, 24, music_sheet, true}, 255);
        return;
    }
    if (font_ && ds_music_has_title_)
        font_->rasterize_line(sjis_to_utf16(ds_music_titles_[size_t(ds_music_track_)]),428,86,
            &frame_,kScreenW,kScreenH,22,0xFFFFFF,false,0);
    for (int slot = 0; slot < 6; ++slot) {
        const int track = ds_music_scroll_ + slot, y = 248 + slot*64;
        const bool hover = pointer_x_ >= 348 && pointer_x_ < 1066 && pointer_y_ >= y && pointer_y_ < y+60;
        const bool focus = ds_focus_ >= 0 && size_t(ds_focus_) < buttons_.size() &&
            buttons_[size_t(ds_focus_)].action == ":dsmusic" + std::to_string(slot);
        if (ds_music_has_title_ && track == ds_music_track_)
            blit_chip(UiChip{356,y,0,260,710,51,music_sheet,true},255);
        else if (hover || focus) blit_chip(UiChip{356,y,0,208,710,51,music_sheet,true},255);
        if (font_) font_->rasterize_line(sjis_to_utf16(ds_music_titles_[size_t(track)]),374,y+46,
            &frame_,kScreenW,kScreenH,22,0xFFFFFF,false,0);
        if (!is_dalsegno_if_profile_ && slot < 5) {
            auto pixel = frame_.begin() + (size_t(y + 57) * kScreenW + 356) * 4;
            constexpr uint8_t cyan[] = {130, 208, 234, 255};
            for (int x = 356; x < 1066; ++x, pixel += 4) std::copy_n(cyan, 4, pixel);
        }
    }
    blit_chip(UiChip{1118,255+ds_music_scroll_*360/max_scroll-16,751,0,32,32,music_sheet,true},255);
    // Native volume controls reveal a clipped bar, with no separate thumb.
    for (int i = 0; i < 2; ++i) {
        const int value = std::clamp(variable(99,i == 0 ? 7 : 207),0,99);
        if (value) blit_chip(UiChip{i == 0 ? 398 : 794,660,236,312,235*value/99,35,music_sheet,true},255);
    }
}

void SceneRunner::reset_dalsegno_ui() {
    if (dalsegno_gallery_active()) close_dalsegno_gallery();
    ds_captions_.clear();
    ds_has_caption_ = false;
    ds_callbacks_ = {};
    clear_dalsegno_modal();
    captured_slider_ = -1;
    ds_focus_ = -1;
    ds_quit_requested_ = false;
    ds_name_pending_ = ds_name_confirming_ = false;
    ds_name_buttons_.clear();
    ds_music_active_ = ds_music_building_ = ds_music_drag_ = false;
    ds_music_has_title_ = false;
    ds_music_titles_.clear();
    dc3dd_grid_ = {};
    dc3_last_caption_button_ = -1;
    dc3pp_pub_view_ = {};
    dc3pp_music_ = {};
    dc3pp_bg_offset_x_ = dc3pp_bg_offset_y_ = 0;
    dc3_bg_pan_ = {};
}

std::string SceneRunner::dalsegno_back_action() const {
    if (!dc4::is_dalsegno_version(mes_.version) && !dc4::is_dc3_version(mes_.version)) return {};
    if (dc3pp_pub_view_.active) return ":ppviewback";
    if (ds_name_pending_) return ds_name_confirming_ ? ":nameno" : ":nameedit";
    if (dalsegno_gallery_active()) return ":dscgback";
    if (!ds_modal_buttons_.empty()) return ds_modal_buttons_.back().action;
    if (ds_replay_active_) return ":dsreplayexit";
    if (sidebar_visible_) return ":sidebarclose";
    if (!current_line_.empty()) return {};
    return ds_callbacks_[3];
}

bool SceneRunner::dalsegno_menu_active() const {
    return dalsegno_gallery_active() ||
        ((dc4::is_dalsegno_version(mes_.version) || dc4::is_dc3_version(mes_.version)) &&
         current_line_.empty() && !buttons_.empty() && !dalsegno_dialogue_controls());
}

bool SceneRunner::dalsegno_dialogue_controls() const {
    const auto& toolbar = is_dc3_profile_ ? dc3_toolbar_buttons_ : ds_dialogue_buttons_;
    if (toolbar.empty() || buttons_.size() != toolbar.size()) return false;
    for (size_t i = 0; i < buttons_.size(); ++i) {
        if (buttons_[i].action == toolbar[i].action) continue;
        const bool dc3_disabled_slot = is_dc3_profile_ && buttons_[i].action.empty() &&
            buttons_[i].x == toolbar[i].x && buttons_[i].y == toolbar[i].y &&
            (toolbar[i].action == ":qs" || toolbar[i].action == ":ql");
        if (!dc3_disabled_slot) return false;
    }
    return true;
}

bool SceneRunner::handle_dalsegno_key(UiKey key, std::string* action) {
    if (!dc4::is_dalsegno_version(mes_.version)) return false;
    if (ds_break_.active()) {
        if (action) action->clear();
        return true;
    }
    if (dalsegno_gallery_active()) {
        if (action) *action = key == UiKey::Activate ? ":dscgnext" : "";
        return true;
    }
    if (!current_line_.empty() && !sidebar_visible_ && !ds_name_pending_ && ds_modal_buttons_.empty()) return false;
    if (dalsegno_dialogue_controls() && !sidebar_visible_ && !ds_name_pending_ && ds_modal_buttons_.empty()) return false;
    if (ds_name_confirming_) {
        if (action) action->clear();
        if (key == UiKey::Next || key == UiKey::Previous) ds_focus_ = ds_focus_ == 0 ? 1 : 0;
        else if (key == UiKey::Activate && action) *action = ds_focus_ == 0 ? ":nameyes" : ":nameno";
        return true;
    }
    auto& controls = ds_name_pending_ ? ds_name_buttons_ : sidebar_visible_ ? sidebar_buttons_ :
        ds_modal_buttons_.empty() ? buttons_ : ds_modal_buttons_;
    if (controls.empty()) return false;
    if (action) action->clear();
    if (key == UiKey::Next || key == UiKey::Previous) {
        const int count = int(controls.size());
        ds_focus_ = ds_focus_ < 0 ? (key == UiKey::Next ? 0 : count - 1) :
            (ds_focus_ + (key == UiKey::Next ? 1 : count - 1)) % count;
    } else if (ds_focus_ >= 0 && size_t(ds_focus_) < controls.size()) {
        const auto& button = controls[size_t(ds_focus_)];
        if (button.is_slider && (key == UiKey::Decrease || key == UiKey::Increase)) {
            const int value = std::clamp(variable(button.slider_bank, button.slider_index) +
                (key == UiKey::Increase ? 1 : -1), 0, button.slider_count - 1);
            vm_.write_variable(button.slider_bank, button.slider_index, value);
            sync_audio_from_slider(button.slider_bank, button.slider_index, value);
        } else if (key == UiKey::Activate && action) *action = button.action;
    }
    scene_dirty_ = true;
    return true;
}

bool SceneRunner::dispatch_dalsegno_ui(const dc4::MesCommand& c) {
    if (!c.ds && !c.dc3()) return false;
    using K = dc4::CmdKind;
    if ((c.ds || c.dc3wy || c.dc3dd) && dispatch_dalsegno_music(c)) return true;
    if (c.dc3dd && dispatch_dc3dd_grid(c)) return true;
    if (c.dc3pp && dispatch_dc3pp_music(c)) return true;
    if (c.dc3() && c.raw_op == 0x79 && c.kind == K::Words4) {
        const int target_x = int16_t(c.words[0]);
        const int target_y = int16_t(c.words[1]);
        if (!c.dc3pp && c.words[2] == 0 && animation_enabled_ && effects_enabled_ &&
            (target_x != dc3pp_bg_offset_x_ || target_y != dc3pp_bg_offset_y_)) {
            dc3_bg_pan_.active = true;
            dc3_bg_pan_.from_x = float(dc3pp_bg_offset_x_);
            dc3_bg_pan_.from_y = float(dc3pp_bg_offset_y_);
            dc3_bg_pan_.to_x = float(target_x);
            dc3_bg_pan_.to_y = float(target_y);
            dc3_bg_pan_.elapsed_ms = 0;
            dc3_bg_pan_.duration_ms = std::max(1, int(c.words[3])) * 1200.0;
        } else {
            dc3_bg_pan_ = {};
            dc3pp_bg_offset_x_ = target_x;
            dc3pp_bg_offset_y_ = target_y;
        }
        scene_dirty_ = true;
        return true;
    }
    if ((c.dc3wy || c.dc3dd) && c.raw_op == 0x1C && c.kind == K::Param2 && c.p1 == 19) {
        vm_.write_variable(9, 87, latest_save_available_ ? 0 : 1);
        return true;
    }
    if (c.dc3pp && c.raw_op == 0x1C && c.kind == K::Param2 && c.p1 == 206) {
        int best_id = 0;
        int best_score = variable(5, 95);
        for (int i = 1; i < 5; ++i) {
            const int score = variable(5, 95 + i);
            if (score > best_score) {
                best_score = score;
                best_id = i;
            }
        }
        vm_.write_variable(3, 0, best_id);
        return true;
    }
    if (c.dc3pp && c.raw_op == 0x1C && c.kind == K::Param2 && c.p1 == 207) {
        vm_.write_variable(5, 25, variable(5, 26));
        return true;
    }
    if (c.dc3pp && c.raw_op == 0x1C && c.kind == K::Param2 && c.p1 == 211) {
        dc3pp_pub_view_ = {};
        dc3pp_pub_view_.active = true;
        buttons_.clear();
        ds_captions_.clear();
        scene_chips_.clear();
        script_wait_pending_ = true;
        script_wait_ms_ = -1;
        script_wait_skippable_ = false;
        scene_dirty_ = true;
        return true;
    }
    if (c.kind == K::Str && c.raw_op == 0x5C) {
        if (c.str == "-") {
            sprites_[13] = {};
            scene_dirty_ = true;
        }
        return true;
    }
    if (c.raw_op==0x1A && !auto_save_path_.empty() && save_load_allowed()) {
        if (!save_state(auto_save_path_)) return false;
        return true;
    }
    if (c.ds && c.raw_op == 0x1C && c.kind == K::Param2 && c.p1 == 51 && (!c.dsif || c.p2 == 0)) {
        if (ds_replay_active_) return true;
        // Native service 51 enters the personal-information screen (0x408608).
        ds_name_pending_ = true; ds_name_confirming_ = false;
        ds_family_name_ = vm_.family_name(); ds_given_name_ = vm_.given_name();
        load_sheet(100, "SYSTEM/NAMEBACK");
        load_sheet(101, "SYSTEM/NAMECHIP");
        load_sheet(102, "SYSTEM/NAMEMENU");
        ds_name_buttons_.clear();
        for (const auto& item : std::vector<std::pair<UiButton, std::string>>{
                {UiButton{464,164,190,47}, ":namefamily"},
                {UiButton{683,164,190,47}, ":namegiven"},
                {UiButton{544,542,90,44}, ":nameconfirm"},
                {UiButton{647,542,110,44}, ":namedefault"}}) {
            auto button = item.first; button.action = item.second; ds_name_buttons_.push_back(button);
        }
        script_wait_pending_ = true; script_wait_ms_ = -1; script_wait_skippable_ = false;
        return true;
    }
    if ((c.dsif || c.dc3()) && c.raw_op == 0x14 && c.kind == K::Param2 && (c.p1 & 2)) {
        if (animation_enabled_ && audio_ && audio_->device_ready() && voice_playing()) {
            script_wait_pending_ = true;
            script_wait_skippable_ = true;
            script_wait_ms_ = kDc2dmVoiceWait;
        }
        return true;
    }
    if (c.raw_op == 0x13 && c.kind == K::Param2 && c.p1 == 255) {
        // Native 0x4263B9 waits for chip animation, not another menu click.
        const double remaining = std::max({screen_effect_remaining_ms(),
            effect_pck_.active ? effect_pck_.duration_ms - effect_pck_.elapsed_ms : 0.0,
            transition_active_ ? transition_duration_ms_ - transition_elapsed_ms_ : 0.0});
        if (animation_enabled_ && remaining > 0) {
            script_wait_pending_ = true;
            script_wait_ms_ = remaining;
        }
        return true;
    }
    if (c.raw_op == 0x0F && c.kind == K::Param2) {
        ds_quit_requested_ = true;
        scene_end_ = true;
        return true;
    }
    if (c.kind == K::Words4 && (c.raw_op == 0x69 || c.raw_op == 0x7A)) {
        ds_pending_caption_ = {};
        ds_pending_caption_.x = int16_t(c.words[0]);
        ds_pending_caption_.y = int16_t(c.words[1]);
        if (c.raw_op == 0x69) {
            ds_pending_caption_.button = int(buttons_.size()) - 1;
            ds_pending_caption_.state = c.words[3];
        }
        ds_pending_caption_.preview = c.raw_op == 0x7A && c.words[2] > 0;
        ds_has_caption_ = true;
        return true;
    }
    if (ds_has_caption_ && (c.raw_op == 0x54 || c.raw_op == 0x62)) {
        ds_pending_caption_.text = c.str;
        if (ds_pending_caption_.text.compare(0, 2, "@s") == 0)
            ds_pending_caption_.text.erase(0, 2);
        std::replace(ds_pending_caption_.text.begin(), ds_pending_caption_.text.end(), '$', ' ');
        if (!c.str.empty()) ds_captions_.push_back(ds_pending_caption_);
        ds_has_caption_ = false;
        return true;
    }
    if (c.raw_op == 0x40 && c.kind == K::ParamStr && c.p1 < ds_callbacks_.size()) {
        ds_callbacks_[c.p1] = c.str;
        return true;
    }
    if (c.raw_op == 0x16 && c.kind == K::Param2 && c.p1 == 20) {
        vm_.reset_dalsegno_settings();
        sync_dalsegno_audio();
        scene_dirty_ = true;
        return true;
    }
    if (c.dsif && c.raw_op == 0x6E && c.kind == K::Words4) {
        if (!scene_chips_.empty()) {
            UiChip ch = scene_chips_.back();
            scene_chips_.pop_back();
            if (animation_enabled_ && effects_enabled_ && visual_effects_enabled_ && variable(99, 10) != 0) {
                ch.slide_x = c.words[2] == 1 ? 120 : -120;
                ch.anim_elapsed_ms = 0;
                ch.anim_duration_ms = 550.0;
            }
            // Native 0x23(254) title intro places each subsequent heroine behind earlier foreground chips.
            scene_chips_.insert(scene_chips_.begin(), ch);
            scene_dirty_ = true;
        }
        return true;
    }
    if (c.raw_op != 0x6C || c.kind != K::Words4) return false;
    if (ds_callbacks_[0].empty() || ds_callbacks_[1].empty()) {
        last_error_ = "Dal Segno confirmation has no Yes/No callbacks";
        scene_end_ = true;
        return true;
    }
    if ((c.dsif || c.dc3wy || c.dc3dd) && c.words[3] <= 16 && variable(93, c.words[3]) != 0) {
        if (!jump_to_label(ds_callbacks_[0])) {
            if (last_error_.empty()) last_error_ = vm_.error();
            scene_end_ = true;
        }
        return true;
    }
    show_dalsegno_confirmation(int16_t(c.words[0]), int16_t(c.words[1]), c.words[3],
        ds_callbacks_[0], ds_callbacks_[1]);
    script_wait_pending_ = true;
    script_wait_ms_ = -1;
    script_wait_skippable_ = false;
    return true;
}

void SceneRunner::clear_dalsegno_modal() {
    ds_modal_buttons_.clear();
    ds_modal_chips_.clear();
    ds_modal_checkbox_ = {};
    ds_modal_has_checkbox_ = false;
    ds_modal_dont_ask_ = false;
    ds_modal_confirm_index_ = -1;
}

void SceneRunner::commit_dalsegno_confirmation_dont_ask() {
    if ((!is_dalsegno_if_profile_ && !is_dc3wy_profile_ && !is_dc3dd_profile_) || !ds_modal_dont_ask_ ||
            ds_modal_confirm_index_ < 0 || ds_modal_confirm_index_ > 16) return;
    set_variable(93, ds_modal_confirm_index_, 1);
    if (ds_modal_confirm_index_ == 1 || ds_modal_confirm_index_ == 2) {
        set_variable(93, 1, 1);
        set_variable(93, 2, 1);
    } else if (ds_modal_confirm_index_ == 5 || ds_modal_confirm_index_ == 16) {
        set_variable(93, 5, 1);
        set_variable(93, 16, 1);
    }
}

void SceneRunner::show_dalsegno_confirmation(int x, int y, int message,
                                             const std::string& yes, const std::string& no) {
    clear_dalsegno_modal();
    const int sheet = is_dc3_profile_ ? dc3_advmenu_sheet() : (is_dalsegno_if_profile_ ? 30 : 27);
    load_sheet(sheet, is_dc3_profile_ ? dc3_advmenu_asset() : "SYSTEM/ADVMENUCHIP");
    if (is_dc3_profile_) {
        const int bx = (1024 - 440) / 2;
        const int by = (576 - 224) / 2;
        ds_modal_chips_ = {UiChip{bx, by, 0, 0, 440, 224, sheet, true}};
        if (is_dc3pp_profile_ && message >= 0 && message < 10) {
            static constexpr int pp_sx[] = {0, 0, 0, 0, 368, 368, 368, 368, 164, 0};
            static constexpr int pp_sy[] = {224, 288, 352, 416, 224, 288, 352, 416, 796, 480};
            ds_modal_chips_.push_back(UiChip{bx + 36, by + 36, pp_sx[message], pp_sy[message], 368, 64, sheet, true});
        } else if (!is_dc3pp_profile_) {
            // DC3WY/DC3DD ADVMENUCHIP 3-column message grid (368x64 cells).
            int mx = -1, my = 0;
            switch (message) {
            case 0:  mx = 0;   my = 224; break; // 終了しますか？
            case 1:  mx = 736; my = 224; break; // ウインドウモードにしますか？
            case 2:  mx = 0;   my = 288; break; // フルスクリーンモードにしますか？
            case 3:  mx = 368; my = 288; break; // タイトルに戻りますか？
            case 4:  mx = 736; my = 352; break; // ロードしますか？
            case 5:  mx = 368; my = 352; break; // セーブしますか？
            case 6:  mx = 736; my = 288; break; // 設定を保存しますか？
            case 7:  mx = 0;   my = 416; break; // 設定を初期化しますか？
            case 8:  mx = 368; my = 224; break; // ここから読み直しますか？
            case 9:  mx = 0;   my = 352; break; // シナリオ回想を終了しますか？
            case 11: mx = 368; my = 416; break; // WEBにアクセスしますか？
            case 12: mx = 0;   my = 874; break; // シナリオを読みますか？
            case 13: mx = 368; my = 874; break; // 回想から戻りますか？
            default: mx = 736; my = 874; break; // よろしいですか？
            }
            if (mx >= 0) ds_modal_chips_.push_back(UiChip{bx + 36, by + 30, mx, my, 368, 64, sheet, true});
            ds_modal_chips_.push_back(UiChip{bx + 202, by + 98, 738, 10, 37, 48, sheet, true});
            if (message >= 0 && message <= 16) {
                ds_modal_has_checkbox_ = true;
                ds_modal_confirm_index_ = message;
                const int cx = bx + 155, cy = by + 162;
                ds_modal_checkbox_ = UiButton{int(std::lround(cx * 1.25)), int(std::lround(cy * 1.25)),
                                              int(std::lround(132 * 1.25)), int(std::lround(38 * 1.25)),
                                              ":dsconfirmdontask"};
            }
        }
        for (int i = 0; i < 2; ++i) {
            UiButton button;
            const int nx = bx + (i == 0 ? 56 : 244);
            const int ny = by + (is_dc3pp_profile_ ? 124 : 92);
            button.x = int(std::lround(nx * 1.25));
            button.y = int(std::lround(ny * 1.25));
            button.w = int(std::lround(148 * 1.25));
            button.h = int(std::lround(64 * 1.25));
            button.action = i == 0 ? yes : no;
            const int sx = i == 0 ? 440 : 588;
            button.state[0] = UiChip{nx, ny, sx, 0, 148, 64, sheet, true};
            button.state[1] = UiChip{nx, ny, sx, 64, 148, 64, sheet, true};
            button.state[2] = UiChip{nx, ny, sx, 128, 148, 64, sheet, true};
            ds_modal_buttons_.push_back(button);
        }
        captured_slider_ = -1;
        ds_focus_ = -1;
        return;
    }
    const bool with_checkbox = is_dalsegno_if_profile_ && message >= 0 && message <= 16;
    const int panel_y = (!is_dalsegno_if_profile_ || with_checkbox) ? 0 : 935;
    ds_modal_chips_ = {UiChip{x, y, 0, panel_y, 700, 184, sheet, true}};
    if (is_dalsegno_if_profile_) {
        int mx = -1, my = 0;
        switch (message) {
        case 0: mx = 0; my = 249; break;
        case 1: mx = 0; my = 279; break;
        case 2: mx = 0; my = 309; break;
        case 3: mx = 0; my = 339; break;
        case 4: mx = 388; my = 279; break;
        case 5: case 16: mx = 388; my = 309; break;
        case 6: mx = 388; my = 339; break;
        case 7: mx = 388; my = 752; break;
        case 8: mx = 388; my = 249; break;
        case 9: mx = 388; my = 369; break;
        default: break;
        }
        if (mx >= 0) ds_modal_chips_.push_back(UiChip{x + 160, y + 20, mx, my, 388, 30, sheet, true});
    } else if (message >= 0 && message < 10) {
        static constexpr int message_x[] = {0, 0, 0, 0, 388, 388, 388, 0, 388, 388};
        static constexpr int message_y[] = {249, 279, 309, 339, 309, 279, 339, 369, 249, 369};
        ds_modal_chips_.push_back(UiChip{x + 160, y + 20, message_x[message],
            message_y[message], 388, 30, sheet, true});
    }
    ds_modal_chips_.push_back(UiChip{x + 336, y + 100, 700, 0, 23, 35, sheet, true});
    if (with_checkbox) {
        ds_modal_has_checkbox_ = true;
        ds_modal_confirm_index_ = message;
        ds_modal_checkbox_ = UiButton{x + 250, y + 138, 210, 38, ":dsconfirmdontask"};
    }
    for (int i = 0; i < 2; ++i) {
        UiButton button;
        button.x = x + (i == 0 ? 190 : 376); button.y = y + 80;
        button.w = 120; button.h = 64; button.action = i == 0 ? yes : no;
        button.state[0] = UiChip{button.x, button.y, i * 120, 185, 119, 64, sheet, true};
        button.state[1] = UiChip{button.x, button.y, 240 + i * 120, 185, 119, 64, sheet, true};
        button.state[2] = button.state[1];
        ds_modal_buttons_.push_back(button);
    }
    captured_slider_ = -1;
    ds_focus_ = -1;
}

bool SceneRunner::set_dalsegno_name(const std::string& family, const std::string& given) {
    if (!ds_name_pending_ || ds_name_confirming_ || family.size()>19 || given.size()>19) return false;
    dc4::MesVm validator;
    if (!validator.set_personal_names(family, given)) return false;
    ds_family_name_ = family; ds_given_name_ = given;
    scene_dirty_ = true;
    return true;
}

bool SceneRunner::handle_dalsegno_action(const std::string& action) {
    if (!dc4::is_dalsegno_version(mes_.version) && !dc4::is_dc3_version(mes_.version)) return false;
    if (dalsegno_gallery_active()) {
        if (action == ":dscgback") close_dalsegno_gallery();
        if (action == ":dscgnext") advance_dalsegno_gallery();
        return true;
    }
    if (action == ":dsconfirmdontask") {
        if (ds_modal_buttons_.empty() || !ds_modal_has_checkbox_) return false;
        ds_modal_dont_ask_ = !ds_modal_dont_ask_;
        scene_dirty_ = true;
        return true;
    }
    if (ds_replay_active_) {
        if (action == ":disabled" || replay_action_disabled(action)) return true;
        if (action == ":dsreplayexit" && ds_modal_buttons_.empty()) {
            const bool uses_sce_end = is_dalsegno_if_profile_ || is_dc3wy_profile_ || is_dc3dd_profile_;
            const int msg_id = (is_dc3wy_profile_ || is_dc3dd_profile_) ? 13 : 8;
            if (uses_sce_end && variable(93, msg_id) != 0) {
                if (load_script(data_ + "/MES/sce_end.mes")) advance_to_next_text();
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
            if (end_replay) {
                const bool uses_sce_end = is_dalsegno_if_profile_ || is_dc3wy_profile_ || is_dc3dd_profile_;
                const std::string replay_end = uses_sce_end ? "/MES/sce_end.mes" : "/MES/sc_end.mes";
                if (load_script(data_ + replay_end)) advance_to_next_text();
            }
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
    if (!is_dc3pp_profile_ && ds_modal_buttons_.empty() && open_dalsegno_gallery(action)) return true;
    if (action == ":sidebarclose") return set_sidebar_visible(false);
    if (ds_music_active_ && action.compare(0, 8, ":dsmusic") == 0) {
        const int max_scroll = ds_music_max_scroll(is_dalsegno_if_profile_, is_dc3wy_profile_, is_dc3dd_profile_);
        if (action == ":dsmusicup" || action == ":dsmusicdown") {
            ds_music_scroll_ = std::clamp(ds_music_scroll_ + (action == ":dsmusicup" ? -1 : 1), 0, max_scroll);
        } else {
            int slot = -1;
            const char* p = action.c_str() + 8;
            auto parsed = std::from_chars(p, action.c_str() + action.size(), slot);
            if (parsed.ec != std::errc{} || slot < 0 || slot >= ds_music_visible_rows(is_dc3wy_profile_, is_dc3dd_profile_)) return false;
            ds_music_track_ = ds_music_scroll_ + slot;
            vm_.write_variable(99, 254, ds_music_track_);
            vm_.write_variable(7, 98, ds_music_track_);
            if (ds_music_playlist_var()) ds_music_checks_[size_t(ds_music_track_)] = true;
            play_dalsegno_music();
        }
        refresh_dalsegno_music();
        return true;
    }
    if (!ds_name_pending_) return false;
    if (action == ":namedefault") return set_dalsegno_name("Takamura", "Atsuya");
    if (action == ":nameconfirm" && !ds_name_confirming_) {
        dc4::MesVm validator;
        if (!validator.set_personal_names(ds_family_name_, ds_given_name_)) return false;
        ds_name_confirming_ = true;
        ds_focus_ = -1;
    } else if (action == ":nameno" && ds_name_confirming_) {
        ds_name_confirming_ = false;
    } else if (action == ":nameyes" && ds_name_confirming_) {
        if (!vm_.set_personal_names(ds_family_name_, ds_given_name_)) return false;
        ds_name_pending_ = ds_name_confirming_ = false;
        ds_name_buttons_.clear();
        script_wait_pending_ = false; script_wait_ms_ = 0; script_wait_skippable_ = true;
        advance_to_next_text();
    } else return false;
    scene_dirty_ = true;
    return true;
}

bool SceneRunner::open_dalsegno_config() {
    const bool replay_blocked = ds_replay_active_ && !is_dalsegno_if_profile_ && !is_dc3_profile_;
    if ((!dc4::is_dalsegno_version(mes_.version) && !dc4::is_dc3_version(mes_.version)) ||
        replay_blocked || dalsegno_gallery_active() || ds_name_pending_ || !ds_modal_buttons_.empty()) return false;
    const std::string config_script = is_dc3pp_profile_ ? "/MES/OPTION.mes" : "/MES/config.mes";
    if (!current_line_.empty()) {
        set_sidebar_visible(false);
        std::vector<uint8_t> state;
        if (!capture_state(&state, &last_error_)) return false;
        const bool was_replay = ds_replay_active_;
        const int replay_route = ds_replay_route_;
        const int replay_page = ds_replay_page_;
        if (!load_script(dc4::resolve_asset(data_ + config_script))) return false;
        ds_replay_active_ = false;
        ds_config_return_ = std::move(state);
        ds_config_return_replay_ = was_replay;
        ds_config_return_route_ = replay_route;
        ds_config_return_page_ = replay_page;
    } else if (has_label("config")) {
        if (!jump_to_label("config")) return false;
    } else if (!load_script(dc4::resolve_asset(data_ + config_script))) return false;
    advance_to_next_text();
    return last_error_.empty();
}

bool SceneRunner::resume_dalsegno_config() {
    // Popup cancellation must stay in CONFIG; only its Back callback resumes the story.
    if (ds_config_return_.empty() || !ds_modal_buttons_.empty() || dalsegno_back_action() != "retchk") return false;
    std::map<std::pair<int, int>, int> settings;
    for (int index : {5,7,8,9,10,11,12,14,15,26,27,28,29,30,190,194,197,198,199,200,201,202,203,205,206,207,208,209,210,211,212,213,214,217,218,221,222,225,237})
        settings[{99, index}] = variable(99, index);
    for (int i = 0; i < 20; ++i) settings[{93, i}] = variable(93, i);
    for (int bank : {94, 95}) for (int i = 0; i <= 50; ++i) settings[{bank, i}] = variable(bank, i);
    settings[{100, 49}] = variable(100, 49);
    if (is_dc3pp_profile_) {
        settings[{100, 56}] = variable(100, 56);
        for (int i = 60; i <= 68; ++i) settings[{100, i}] = variable(100, i);
    } else if (is_dc3wy_profile_ || is_dc3dd_profile_) {
        for (int i : {48, 54, 55, 56}) settings[{100, i}] = variable(100, i);
    }
    const bool restore_replay = ds_config_return_replay_;
    const int replay_route = ds_config_return_route_;
    const int replay_page = ds_config_return_page_;
    if (!restore_state(ds_config_return_)) return false;
    ds_config_return_.clear();
    ds_config_return_replay_ = false;
    for (const auto& setting : settings) set_variable(setting.first.first, setting.first.second, setting.second);
    if (is_dc3_profile_) sync_dalsegno_audio();
    if (restore_replay) {
        ds_replay_active_ = true;
        ds_replay_route_ = replay_route;
        ds_replay_page_ = replay_page;
        set_variable(9, 7, 1);
    }
    return true;
}

std::string SceneRunner::dalsegno_text(const std::string& text) const {
    if (!dc4::is_dalsegno_version(mes_.version)) return text;
    if (text == "&n" || text == "$n") return vm_.given_name();
    const bool dsif = dc4::is_dalsegno_if_version(mes_.version);
    std::string result;
    for (size_t at = 0; at < text.size();) {
        const unsigned char ch = static_cast<unsigned char>(text[at]);
        if (((ch >= 0x81 && ch <= 0x9F) || (ch >= 0xE0 && ch <= 0xFC)) && at + 1 < text.size()) {
            result.push_back(text[at]);
            result.push_back(text[at + 1]);
            at += 2;
            continue;
        }
        const char* original = nullptr;
        const std::string* replacement = nullptr;
        for (const auto& item : {std::make_pair("Takamura", &vm_.family_name()), std::make_pair("Atsuya", &vm_.given_name())}) {
            const size_t length = std::char_traits<char>::length(item.first);
            const auto letter = [](unsigned char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); };
            if (text.compare(at, length, item.first) == 0 && (at == 0 || !letter(text[at-1])) &&
                (at + length == text.size() || !letter(text[at+length]))) { original = item.first; replacement = item.second; break; }
        }
        if (replacement) { result += *replacement; at += std::char_traits<char>::length(original); }
        else { result += (text[at] == '$' || (dsif && text[at] == '"')) ? ' ' : text[at]; ++at; }
    }
    return result;
}

void SceneRunner::draw_dalsegno_name() {
    blit_chip(UiChip{0,0,0,0,1280,720,100,true}, 255);
    if (font_) for (int i = 0; i < 2; ++i) {
        const auto name = sjis_to_utf16(i == 0 ? ds_family_name_ : ds_given_name_);
        const int width = font_->text_width(name, 24);
        const float size = width > 178 ? 24.f * 178 / width : 24.f;
        font_->rasterize_line(name, i == 0 ? 470 : 689, 196, &frame_, kScreenW, kScreenH, size, 0, false, 0, false, 0, 0, 1, false);
    }
    for (int i = 2; i < 4; ++i) {
        const auto& b = ds_name_buttons_[i];
        const bool hover = ds_focus_ == i || (pointer_x_ >= b.x && pointer_x_ < b.x+b.w && pointer_y_ >= b.y && pointer_y_ < b.y+b.h);
        blit_chip(UiChip{b.x,b.y,i == 2 ? 0 : 184,hover ? 44 : 0,b.w,44,101,true},255);
    }
    if (ds_name_confirming_) {
        blit_chip(UiChip{290,268,0,0,700,184,102,true},255);
        blit_chip(UiChip{450,288,0,249,388,30,102,true},255);
        for (int i = 0; i < 2; ++i) {
            const int x = 480 + i*186;
            const bool hover = ds_focus_ == i || (pointer_x_ >= x && pointer_x_ < x+120 && pointer_y_ >= 348 && pointer_y_ < 412);
            blit_chip(UiChip{x,348,i*120+(hover?240:0),185,119,64,102,true},255);
        }
    }
}

void SceneRunner::load_dalsegno_upper_menu() {
    dc4::MesFile ui;
    if (!ui.load_file(dc4::resolve_asset(data_ + "/MES/start.mes"))) return;
    const int sheet = is_dalsegno_if_profile_ ? 30 : 27;
    load_sheet(sheet, "SYSTEM/ADVMENUCHIP");
    sidebar_buttons_.clear(); ds_upper_chips_.clear();
    dc4::MesStream stream(ui);
    dc4::MesCommand raw;
    UiChip pending;
    bool active = false, button_chip = false;
    while (stream.next(&raw)) {
        const dc4::MesCommand c = dc4::mes_engine_command(raw);
        if (!active) {
            if (c.opcode() == dc4::Opcode::CHIP_POSITION && c.words[0] == 0 && c.words[1] == 0 && c.words[2] == 0 && c.words[3] == 652) active = true;
            else continue;
        }
        if (c.opcode() == dc4::Opcode::END_CONTROL && c.p1 == 15) break;
        if (c.opcode() == dc4::Opcode::CONTROL) {
            UiButton button;
            button.x = c.words[0]; button.y = c.words[1]; button.w = c.words[2]-button.x; button.h = c.words[3]-button.y;
            sidebar_buttons_.push_back(button);
        } else if (c.opcode() == dc4::Opcode::JUMP && !sidebar_buttons_.empty()) {
            static const std::map<std::string, std::string> actions{
                {"save", ":ds"}, {"load", ":dl"}, {"config", ":option"},
                {":aasave", ":ds"}, {":aaload", ":dl"}, {":aaconfig", ":option"},
                {"win_size", ":aawin_size"}, {"title", ":aatitle"}, {"return", ":sidebarclose"}};
            const auto found = actions.find(c.str);
            sidebar_buttons_.back().action = found == actions.end() ? c.str : found->second;
        }
        else if (c.opcode() == dc4::Opcode::BUTTON_POSITION || c.opcode() == dc4::Opcode::CHIP_POSITION) {
            pending = UiChip{int16_t(c.words[0]),int16_t(c.words[1]),c.words[2],c.words[3],0,0,sheet,true};
            button_chip = c.opcode() == dc4::Opcode::BUTTON_POSITION;
        } else if (c.opcode() == dc4::Opcode::CHIP && pending.valid) {
            pending.w = c.words[0]; pending.h = c.words[1]; pending.sheet = c.words[2];
            const int state = c.words[3] == 99 ? 0 : int(c.words[3]);
            if (button_chip && !sidebar_buttons_.empty() && state < 3) sidebar_buttons_.back().state[state] = pending;
            else if (!button_chip && (sidebar_buttons_.empty() || pending.dst_x == 980)) ds_upper_chips_.push_back(pending);
            pending.valid = false;
        }
    }
    UiButton back{980, 0, 237, 47};
    back.action = ":sidebarclose";
    back.state[0] = UiChip{980,0,711,460,235,46,sheet,true};
    back.state[1] = UiChip{980,0,711,508,235,46,sheet,true};
    back.state[2] = back.state[1];
    sidebar_buttons_.push_back(back);
}

void SceneRunner::draw_dalsegno_captions(int active_button, int state) {
    if (!font_) return;
    const float scale = is_dc3_profile_ ? 1.25f : 1.0f;
    for (const auto& caption : ds_captions_) {
        if (caption.state != 99 && (caption.button < 0 ||
            caption.state != (caption.button == active_button ? state : 0))) continue;
        std::u16string text = sjis_to_utf16(caption.text);
        if (is_dc3_profile_) {
            bool ascii = false;
            for (char16_t ch : text)
                if ((ch >= u'A' && ch <= u'Z') || (ch >= u'a' && ch <= u'z')) { ascii = true; break; }
            if (ascii) std::replace(text.begin(), text.end(), u'_', u' ');
        }
        if (caption.preview && animation_enabled_) {
            const auto playback = dalsegno_playback();
            const double interval = playback.character_interval_ms;
            const double reveal_time = interval * text.size();
            const double hold_time = playback.auto_delay_ms;
            const double elapsed = std::fmod(caption.elapsed_ms, reveal_time + hold_time);
            if (interval > 0 && elapsed < reveal_time) text.resize(size_t(elapsed / interval));
        }
        const int draw_x = int(std::lround(caption.x * scale));
        float font_px = is_dc3pp_profile_ ? 20.0f : (is_dc3wy_profile_ || is_dc3dd_profile_) ? 21.0f : float(caption.size) * scale;
        const int line_step = int(std::lround(32 * scale));
        int baseline = int(std::lround((caption.y + (is_dc3pp_profile_ ? 19 : (is_dc3wy_profile_ || is_dc3dd_profile_) ? 24 : 29)) * scale));
        if (is_dc3_profile_ && caption.preview) {
            const int max_w = (is_dc3wy_profile_ || is_dc3dd_profile_) ? 550 : 660;
            const float preview_px = 20.0f;
            const int preview_step = 26;
            baseline = int(std::lround((caption.y + 20) * scale));
            size_t pos = 0;
            while (pos < text.size()) {
                size_t nl = text.find(u'\n', pos);
                std::u16string seg = text.substr(pos, nl == std::u16string::npos ? nl : nl - pos);
                while (!seg.empty()) {
                    size_t take = seg.size();
                    while (take > 1 && font_->text_width(seg.substr(0, take), preview_px) > max_w) --take;
                    if (take < seg.size()) {
                        const size_t sp = seg.rfind(u' ', take);
                        if (sp != std::u16string::npos && sp > 0) take = sp;
                    }
                    font_->rasterize_line(seg.substr(0, take), draw_x, baseline, &frame_, kScreenW, kScreenH, preview_px);
                    baseline += preview_step;
                    seg.erase(0, take);
                    while (!seg.empty() && seg.front() == u' ') seg.erase(0, 1);
                }
                if (nl == std::u16string::npos) break;
                pos = nl + 1;
            }
            continue;
        }
        size_t start = 0;
        do {
            const size_t end = text.find(u'\n', start);
            const auto line = text.substr(start, end == std::u16string::npos ? end : end - start);
            float line_px = font_px;
            if ((is_dc3wy_profile_ || is_dc3dd_profile_) && draw_x < kScreenW - 40) {
                const int avail = kScreenW - 18 - draw_x;
                while (line_px > 13.0f && font_->text_width(line, line_px) > avail) line_px -= 1.0f;
            }
            font_->rasterize_line(line, draw_x, baseline, &frame_, kScreenW, kScreenH, line_px);
            if (end == std::u16string::npos) break;
            start = end + 1; baseline += line_step;
        } while (start < text.size());
    }
}

void SceneRunner::draw_dalsegno_confirmation() {
    for (const auto& chip : ds_modal_chips_) blit_chip(chip, 255);
    for (size_t i = 0; i < ds_modal_buttons_.size(); ++i) {
        const auto& b = ds_modal_buttons_[i];
        const bool hover = ds_focus_ == int(i) || (pointer_x_ >= b.x && pointer_x_ < b.x + b.w &&
            pointer_y_ >= b.y && pointer_y_ < b.y + b.h);
        blit_chip(b.state[hover ? (pointer_down_ ? 2 : 1) : 0], 255);
    }
    if (ds_modal_buttons_.empty() || !ds_modal_has_checkbox_ || ds_modal_chips_.empty()) return;
    const auto& panel = ds_modal_chips_.front();
    if (is_dc3wy_profile_ || is_dc3dd_profile_) {
        const int cx = panel.dst_x + 155;
        const int cy = panel.dst_y + 162;
        blit_chip(UiChip{cx, cy, ds_modal_dont_ask_ ? 880 : 740, 71, 130, 38, panel.sheet, true}, 255);
        return;
    }
    const int bx = panel.dst_x + 255;
    const int by = panel.dst_y + 144;
    const bool hover_chk = pointer_x_ >= ds_modal_checkbox_.x &&
        pointer_x_ < ds_modal_checkbox_.x + ds_modal_checkbox_.w &&
        pointer_y_ >= ds_modal_checkbox_.y &&
        pointer_y_ < ds_modal_checkbox_.y + ds_modal_checkbox_.h;
    if (hover_chk) blit_chip(UiChip{bx, by, 756, 0, 25, 25, panel.sheet, true}, 255);
    if (ds_modal_dont_ask_) blit_chip(UiChip{bx - 1, by - 3, 724, 0, 27, 28, panel.sheet, true}, 255);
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

} // namespace dc4scene
