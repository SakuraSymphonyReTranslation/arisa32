#include "arisa32/scene.h"
#include "scene_internal.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace dc4scene {

using scene_internal::clip_dc2pc_viewport;

void SceneRunner::prepare_classic_transition(int mode) {
    if (!dcpc_menu_exit_) {
        compose_scene();
        if (dc4::is_dc1_dialect(mes_.dialect) && mode != 2 && mode != 14 && !dc2pc_scene_buttons_.empty()) {
            for (const auto& button : dc2pc_scene_buttons_) {
                for (const auto& chip : button.layers[0]) {
                    if (chip.sheet == 0 && chip.src_x == chip.dst_x && chip.src_y == chip.dst_y) continue;
                    blit_chip(chip, 255);
                }
                if (button.is_slider) {
                    for (const auto& chip : dcpc_slider_chips(button)) blit_chip(chip, 255);
                }
            }
            clip_dc2pc_viewport(frame_);
            dc2pc_transition_target_ = frame_;
        } else {
            dc2pc_transition_target_ = scene_frame_;
        }
        dc2ty_draw_pending_ = false;
        if (dc2pc_displayed_frame_.size() != frame_.size()) {
            dc2pc_displayed_frame_.assign(frame_.size(), 0);
            for (size_t i = 3; i < frame_.size(); i += 4) dc2pc_displayed_frame_[i] = 255;
        }
        if (mode == 2 || mode == 14)
            for (size_t i = 0; i < dc2pc_transition_target_.size(); i += 4)
                dc2pc_transition_target_[i] = dc2pc_transition_target_[i + 1] = dc2pc_transition_target_[i + 2] = 0;
        dc2pc_present_pending_ = true;
    }
    begin_classic_transition(mode);
}

void SceneRunner::begin_classic_transition(int mode) {
    dc2pc_transition_mode_ = mode;
    // 0x619CE8 is bank99[12]. The unrelated bank99[16] config value and
    // modern centre-5 effect_speed_ must not change these native 40ms ticks.
    dc2pc_transition_speed_ = std::clamp(vm_.read_variable(99, 12), 0, 3);
    dc2pc_transition_elapsed_ms_ = 0;
    dc2pc_transition_active_ = true;
}

void SceneRunner::start_dcpc_sidebar_return(std::vector<uint8_t> outgoing) {
    draw(-1);
    dc2pc_transition_target_ = frame_;
    dc2pc_displayed_frame_ = std::move(outgoing);
    begin_classic_transition(0);
    dc2pc_transition_duration_ms_ = 640.0 / (1 << dc2pc_transition_speed_);
    blend_classic_crossfade();
}

void SceneRunner::wait_for_classic_transition() {
    if (dcpc_menu_exit_) return;
    script_wait_ms_ = dc2pc_transition_duration_ms_;
    script_wait_pending_ = true;
    script_wait_skippable_ = true;
}

void SceneRunner::start_dc2pc_transition(int mode) {
    if (mode == 14) mode = 2;
    if (mode != 0 && mode != 1 && mode != 2 && mode != 5 && mode != 10 && mode != 12) return;
    prepare_classic_transition(mode);
    const bool dcpc = dc4::is_dc1_dialect(mes_.dialect);
    if (!animation_enabled_ || !effects_enabled_ || mode >= 5 ||
            (dcpc && !visual_effects_enabled_)) {
        finish_dc2pc_transition();
        return;
    }
    dc2pc_transition_duration_ms_ = 640.0 / (1 << dc2pc_transition_speed_);
    // D.C.P.C. presents its first blend before waiting the first 40 ms.
    if (dcpc && mode == 0) blend_classic_crossfade();
    wait_for_classic_transition();
}

void SceneRunner::start_dcpc_transition(int mode, int parameter) {
    switch (mode) {
    case 0: case 1: case 2: case 5:
        start_dc2pc_transition(mode);
        return;
    case 13: case 14: case 20:
        start_dc2ty_transition(mode, parameter);
        return;
    case 3: case 4: case 6:
        break;
    default:
        return;
    }
    prepare_classic_transition(mode);
    if (!animation_enabled_ || !effects_enabled_ || !visual_effects_enabled_ ||
            (mode == 3 && parameter == 0)) {
        finish_dc2pc_transition();
        return;
    }
    const int ticks = mode == 3 ? 2 * parameter : dc2pc_transition_speed_ == 3 ? 4 : 9;
    dc2pc_transition_duration_ms_ = ticks * 40;
    wait_for_classic_transition();
}

void SceneRunner::draw_dcpc_screen_effect() {
    constexpr int left = 160, width = 960;
    const int mode = dc2pc_transition_mode_;
    const int phase = int(dc2pc_transition_elapsed_ms_ / 40);
    frame_ = dc2pc_transition_target_;
    if (mode == 3) {
        if (phase % 2 != 0) return;
        for (int y = 0; y < kScreenH; ++y) {
            auto* row = frame_.data() + (size_t(y) * kScreenW + left) * 4;
            std::fill_n(row, width * 4, uint8_t(255));
        }
        return;
    }
    static constexpr int shift[] = {-24, 24, 0};
    const int displacement = shift[phase % 3];
    if (displacement == 0 || (dc2pc_transition_speed_ == 3 && phase == 3)) return;
    const int dx = mode == 4 ? displacement : 0;
    const int dy = mode == 6 ? displacement : 0;
    for (int y = 0; y < kScreenH; ++y) {
        auto* row = frame_.data() + (size_t(y) * kScreenW + left) * 4;
        const int from_y = y - dy;
        if (from_y >= 0 && from_y < kScreenH) {
            const auto* source = dc2pc_transition_target_.data() + (size_t(from_y) * kScreenW + left) * 4;
            std::memcpy(row + 4 * std::max(0, dx), source + 4 * std::max(0, -dx),
                        size_t(width - std::abs(dx)) * 4);
        }
        const int black_start = from_y < 0 || from_y >= kScreenH || dx >= 0 ? 0 : width + dx;
        const int black_width = from_y < 0 || from_y >= kScreenH ? width : std::abs(dx);
        for (int x = black_start; x < black_start + black_width; ++x)
            row[x * 4] = row[x * 4 + 1] = row[x * 4 + 2] = 0;
    }
}

void SceneRunner::finish_dc2pc_transition() {
    if (!dc2pc_transition_active_) return;
    dc2pc_displayed_frame_ = std::move(dc2pc_transition_target_);
    dc2ty_transition_ = {};
    dc2pc_transition_active_ = false;
    dc2pc_transition_elapsed_ms_ = dc2pc_transition_duration_ms_ = 0;
    if (std::exchange(dcpc_menu_exit_, false)) return;
    dc2pc_black_ = dc2pc_transition_mode_ == 2 || dc2pc_transition_mode_ == 14;
    if (dc2pc_transition_mode_ == 14) {
        for (size_t i = 0; i < 5; ++i) {
            sprites_[i].visible = false;
            sprites_[i].fade = BstSprite::Fade{};
            pending_sprites_[i] = false;
        }
        scene_dirty_ = true;
    }
    // Only an active DC2PC effect owns this wait. Keep pending set so the
    // host sees script_ready(), including when skip settles the effect.
    script_wait_ms_ = 0;
}

void SceneRunner::draw_dc2pc_transition() {
    if (dc2pc_transition_active_ && dc2pc_transition_mode_ == 14) { draw_dc2ty_circles(); return; }
    const bool dcpc = dc4::is_dc1_dialect(mes_.dialect);
    if (dcpc && dc2pc_transition_active_ &&
            (dc2pc_transition_mode_ == 3 || dc2pc_transition_mode_ == 4 || dc2pc_transition_mode_ == 6)) {
        draw_dcpc_screen_effect();
        return;
    }
    frame_ = dc2pc_displayed_frame_;
    if (!dc2pc_transition_active_ || dc2pc_transition_mode_ == 0 || dc2pc_transition_mode_ == 13) return;
    if (dc2pc_transition_mode_ == 20) {
        const auto& effect = dc2ty_transition_;
        const int alpha = std::min(256, (int(dc2pc_transition_elapsed_ms_ / effect.tick_ms) + 1) * effect.step);
        for (size_t i = 0; i < frame_.size(); i += 4)
            for (size_t c = 0; c < 3; ++c)
                frame_[i + c] = uint8_t((int(frame_[i + c]) * (256 - alpha) +
                    int(dc2pc_transition_target_[i + c]) * alpha) >> 8);
        return;
    }
    const int step = 1 << dc2pc_transition_speed_;
    int level = std::min(16, (int(dc2pc_transition_elapsed_ms_ / 40) + (dcpc ? 1 : 0)) * step);
    if (dc2pc_transition_mode_ == 1) frame_ = dc2pc_transition_target_;
    else level = 16 - level;
    // Native 0x40DA07 multiplies RGB directly, preserving an exact black
    // endpoint rather than repeatedly blending against the previous frame.
    for (size_t i = 0; i < frame_.size(); i += 4)
        for (size_t c = 0; c < 3; ++c) frame_[i+c] = uint8_t(int(frame_[i+c]) * level / 16);
}

bool SceneRunner::Dc2tyCircleTile::advance() {
    if (life <= 0) return false;
    if (age < 0) { ++age; return true; }
    x = origin_x + 4 * int(int64_t(vx) * time / 1024);
    const int quadratic = int((int64_t(time) * 4008 / 1024) * time / 1024);
    y = origin_y - int(int64_t(vy) * time / 1024) - quadratic;
    if (x >= 800 * 1024 || y >= 600 * 1024) life = 0;
    life = std::max(0, life - 1);
    time += 81;
    ++age;
    return life > 0;
}

bool SceneRunner::start_dc2ty_title_exit(const std::vector<uint8_t>& outgoing, int parameter) {
    if ((mes_.version != 0x9969 && mes_.version != 0x5F69 && mes_.version != 0x9C69 && mes_.version != 0x3B69) ||
        outgoing.size() != frame_.size()) return false;
    finish_dc2pc_transition();
    dc2pc_displayed_frame_ = outgoing;
    return start_dc2ty_transition(14, parameter);
}

bool SceneRunner::start_dcpc_menu_exit(const std::vector<uint8_t>& outgoing, DcpcMenuExit effect) {
    if (!dc4::is_dc1_dialect(mes_.dialect) || outgoing.size() != frame_.size() ||
        dc2pc_transition_active_ || !animation_enabled_ || !effects_enabled_ || !visual_effects_enabled_) return false;
    dcpc_menu_exit_ = true;
    // The host draws black before showing the next screen. Keep the script's
    // presented frame here so finishing the effect restores its rendering state.
    dc2pc_transition_target_ = std::move(dc2pc_displayed_frame_);
    dc2pc_displayed_frame_ = outgoing;
    if (effect == DcpcMenuExit::TitleLoad) start_dc2pc_transition(2);
    else start_dc2ty_transition(14, effect == DcpcMenuExit::QuickLoad ? 4 : 5);
    return dc2pc_transition_active_;
}

bool SceneRunner::update_classic_menu_exit(uint32_t elapsed_ms) {
    update_dc2pc_transition(elapsed_ms);
    return !dc2pc_transition_active_;
}

void SceneRunner::draw_classic_menu_exit(std::vector<uint8_t>* outgoing) {
    draw_dc2pc_transition();
    *outgoing = frame_;
}

void SceneRunner::update_dc2pc_transition(uint32_t elapsed_ms) {
    if (!dc2pc_transition_active_) return;
    const int previous_tick = int(dc2pc_transition_elapsed_ms_ / 40);
    dc2pc_transition_elapsed_ms_ += elapsed_ms;
    if (dc2pc_transition_elapsed_ms_ >= dc2pc_transition_duration_ms_) {
        finish_dc2pc_transition();
    } else if (dc2pc_transition_mode_ == 13 || dc2pc_transition_mode_ == 14) {
        for (int tick = previous_tick; tick < int(dc2pc_transition_elapsed_ms_ / 40); ++tick)
            tick_dc2ty_transition();
    } else if (dc2pc_transition_mode_ == 0) {
        for (int tick = previous_tick; tick < int(dc2pc_transition_elapsed_ms_ / 40); ++tick)
            blend_classic_crossfade();
    }
}

void SceneRunner::blend_classic_crossfade() {
    static constexpr int weights[] = {3, 6, 8, 10};
    const int weight = weights[dc2pc_transition_speed_];
    for (size_t i = 0; i < dc2pc_displayed_frame_.size(); i += 4)
        for (size_t c = 0; c < 3; ++c)
            dc2pc_displayed_frame_[i+c] = uint8_t(
                (int(dc2pc_displayed_frame_[i+c]) * (16-weight) +
                 int(dc2pc_transition_target_[i+c]) * weight) / 16);
}

bool SceneRunner::start_dc2ty_transition(int mode, int parameter) {
    if (mode != 13 && mode != 14 && mode != 20) return false;
    const bool dcpc = dc4::is_dc1_dialect(mes_.dialect);
    const bool break_from_center = dcpc && parameter == 6;
    const bool sc_sparkle = mes_.version == 0x3B69 && parameter == 9;
    const bool has_circles = parameter == 4 || parameter == 5 || break_from_center || sc_sparkle;
    if (mode == 14 && (variable(99, 20) == 0 || !has_circles)) {
        start_dc2pc_transition(2);
        return true;
    }
    dc2ty_transition_ = {};
    prepare_classic_transition(mode);
    auto& effect = dc2ty_transition_;
    if (!animation_enabled_ || !effects_enabled_ || (dcpc && !visual_effects_enabled_)) {
        finish_dc2pc_transition();
        return true;
    }
    if (mode == 13) {
        effect.step = 1 << dc2pc_transition_speed_;
        effect.mask.resize(800 * 600);
        for (int y = 0; y < 600; ++y) for (int x = 0; x < 800; ++x)
            effect.mask[size_t(y) * 800 + x] = int16_t(parameter == 1 ? 8 - x / 4 :
                parameter == 2 ? 8 - x / 4 - y / 4 : parameter == 99 ? 4 - effect_random(64) : 0);
        int minimum = *std::min_element(effect.mask.begin(), effect.mask.end());
        int ticks = 1, progress = effect.step;
        while (minimum < 16) {
            progress += effect.step;
            minimum += progress;
            progress = std::min(progress, 16);
            ++ticks;
        }
        dc2pc_transition_duration_ms_ = ticks * 40;
        tick_dc2ty_transition();
    } else if (mode == 20) {
        effect.step = parameter == 0 ? 16 << dc2pc_transition_speed_ : 256 >> std::clamp(parameter, 1, 7);
        effect.tick_ms = parameter >= 8 ? (parameter - 7) * 40 : 40;
        dc2pc_transition_duration_ms_ = (256 / effect.step) * effect.tick_ms;
    } else {
        if (!dc2ty_eff_atlas_.valid()) {
            std::string error;
            if (!load_grp_crx("system\\eff", &dc2ty_eff_atlas_, &error) || dc2ty_eff_atlas_.w < 800 || dc2ty_eff_atlas_.h < 32) {
                dc2ty_eff_atlas_ = {};
                dc2pc_transition_active_ = false;
                dc2ty_transition_ = {};
                start_dc2pc_transition(2);
                return true;
            }
        }
        effect.atlas = dc2ty_eff_atlas_;
        effect.tiles.resize(25 * 19);
        for (size_t i = 0; i < effect.tiles.size(); ++i) {
            auto& tile = effect.tiles[i];
            tile.vx = 32 - effect_random(32);
            tile.vy = 32 + effect_random(32);
            if (effect_random(2) == 0) tile.vx = effect_random(32) - 32;
            tile.life = 16 + effect_random(32);
            tile.vx *= 1024; tile.vy *= 1024;
            tile.origin_x = tile.x = int(i % 25) * 32 * 1024;
            tile.origin_y = tile.y = int(i / 25) * 32 * 1024;
        }
        for (size_t i = 0; i < effect.tiles.size(); ++i) {
            auto& tile = effect.tiles[i];
            if (parameter == 4) {
                effect_random(32768);
                if (effect_random(2) == 0) tile.vx = (effect_random(32) - 32) * 1024;
                tile.vy = (32 - (effect_random(32768) & 0x30)) * 1024;
            } else if (break_from_center) {
                // D.C.P.C. 0x410ADD staggers the 25x19 grid outward from its center.
                tile.age = -std::abs(int(i % 25) - 12) - std::abs(int(i / 25) - 9);
                tile.vx = (4 - (effect_random(32768) & 8)) * 1024;
                tile.vy = (4 - (effect_random(32768) & 8)) * 1024;
            } else if (sc_sparkle) {
                tile.age = -effect_random(18);
                tile.life = 14 + effect_random(22);
                tile.vx = (effect_random(16) - 8) * 1024;
                tile.vy = (8 + effect_random(18)) * 1024;
            } else {
                tile.age = -int(i % 25) - 2 * int(i / 25);
                tile.vx = (2 - (effect_random(32768) & 8)) * 1024;
                tile.vy = ((effect_random(32768) & 8) - 2) * 1024;
            }
        }
        auto simulated = effect.tiles;
        int ticks = 0;
        bool active;
        do {
            active = false;
            for (auto& tile : simulated) active |= tile.advance();
            ++ticks;
        } while (active);
        dc2pc_transition_duration_ms_ = ticks * 40;
        effect.source.w = effect.canvas.w = 800;
        effect.source.h = effect.canvas.h = 600;
        effect.source.rgba.resize(800 * 600 * 4);
        effect.canvas.rgba.resize(800 * 600 * 4);
        for (int y = 0; y < 600; ++y) for (int x = 0; x < 800; ++x) {
            const size_t source = (size_t(y * 6 / 5) * kScreenW + 160 + x * 6 / 5) * 4;
            const size_t destination = (size_t(y) * 800 + x) * 4;
            std::copy_n(dc2pc_displayed_frame_.begin() + source, 4, effect.source.rgba.begin() + destination);
            auto* pixel = effect.source.rgba.data() + destination;
            if (pixel[0] == 255 && pixel[1] == 0 && pixel[2] == 255) pixel[3] = 0;
        }
        tick_dc2ty_transition();
    }
    wait_for_classic_transition();
    return true;
}

void SceneRunner::tick_dc2ty_transition() {
    auto& effect = dc2ty_transition_;
    if (dc2pc_transition_mode_ == 13) {
        const bool first = effect.progress == 0;
        effect.progress += effect.step;
        if (!first) for (auto& alpha : effect.mask) alpha = int16_t(alpha + effect.progress);
        effect.progress = std::min(effect.progress, 16);
        // Native 0x4117D0 blends into the last displayed result, not a frozen source.
        static const auto x_lut = [] {
            std::array<uint16_t, 960> lut{};
            for (int i = 0; i < 960; ++i) lut[size_t(i)] = uint16_t((i * 5) / 6);
            return lut;
        }();
        for (int y = 0; y < kScreenH; ++y) {
            const int16_t* mask_row = effect.mask.data() + size_t((y * 5) / 6) * 800;
            uint8_t* dst = dc2pc_displayed_frame_.data() + (size_t(y) * kScreenW + 160) * 4;
            const uint8_t* tgt = dc2pc_transition_target_.data() + (size_t(y) * kScreenW + 160) * 4;
            for (int dx = 0; dx < 960; ++dx, dst += 4, tgt += 4) {
                const int alpha = std::clamp(int(mask_row[x_lut[size_t(dx)]]), 0, 16);
                if (alpha == 0) continue;
                if (alpha == 16) {
                    dst[0] = tgt[0]; dst[1] = tgt[1]; dst[2] = tgt[2];
                    continue;
                }
                const int inv = 16 - alpha;
                dst[0] = uint8_t((int(dst[0]) * inv + int(tgt[0]) * alpha) >> 4);
                dst[1] = uint8_t((int(dst[1]) * inv + int(tgt[1]) * alpha) >> 4);
                dst[2] = uint8_t((int(dst[2]) * inv + int(tgt[2]) * alpha) >> 4);
            }
        }
        return;
    }
    for (auto& tile : effect.tiles) {
        if (!tile.advance() || tile.age < 0 || tile.age >= 25) continue;
        const int origin_x = tile.origin_x / 1024, origin_y = tile.origin_y / 1024;
        // 0x40E6E0 burns the atlas's magenta key into the captured tile permanently.
        for (int y = 0; y < std::min(32, 600 - origin_y); ++y) for (int x = 0; x < 32; ++x) {
            const size_t mask = (size_t(y) * effect.atlas.w + tile.age * 32 + x) * 4;
            if (effect.atlas.rgba[mask + 3] == 0)
                effect.source.rgba[(size_t(origin_y + y) * 800 + origin_x + x) * 4 + 3] = 0;
        }
    }
}

void SceneRunner::draw_dc2ty_circles() {
    auto& effect = dc2ty_transition_;
    const int current_tick = int(dc2pc_transition_elapsed_ms_ / 40);
    if (effect.last_drawn_tick == current_tick && effect.cached_frame.size() == frame_.size()) {
        frame_ = effect.cached_frame;
        return;
    }
    static constexpr uint8_t kBlackRgba[4] = {0, 0, 0, 255};
    uint32_t black_px = 0;
    std::memcpy(&black_px, kBlackRgba, 4);
    auto* canvas_px = reinterpret_cast<uint32_t*>(effect.canvas.rgba.data());
    std::fill_n(canvas_px, size_t(800) * 600, black_px);
    for (const auto& tile : effect.tiles) {
        if (tile.life <= 0) continue;
        const int left = tile.x / 1024, top = tile.y / 1024;
        const int origin_x = tile.origin_x / 1024, origin_y = tile.origin_y / 1024;
        const int opacity = std::min(16, tile.life);
        const int y_start = std::max(0, -top);
        const int y_end = std::min({32, 600 - origin_y, 600 - top});
        const int x_start = std::max(0, -left);
        const int x_end = std::min(32, 800 - left);
        if (opacity == 16) {
            for (int y = y_start; y < y_end; ++y) {
                const uint8_t* src_row = effect.source.rgba.data() + (size_t(origin_y + y) * 800 + origin_x + x_start) * 4;
                uint8_t* dst_row = effect.canvas.rgba.data() + (size_t(top + y) * 800 + left + x_start) * 4;
                for (int x = x_start; x < x_end; ++x, src_row += 4, dst_row += 4) {
                    if (src_row[3] == 0) continue;
                    dst_row[0] = src_row[0];
                    dst_row[1] = src_row[1];
                    dst_row[2] = src_row[2];
                }
            }
        } else {
            const int inv = 16 - opacity;
            for (int y = y_start; y < y_end; ++y) {
                const uint8_t* src_row = effect.source.rgba.data() + (size_t(origin_y + y) * 800 + origin_x + x_start) * 4;
                uint8_t* dst_row = effect.canvas.rgba.data() + (size_t(top + y) * 800 + left + x_start) * 4;
                for (int x = x_start; x < x_end; ++x, src_row += 4, dst_row += 4) {
                    if (src_row[3] == 0) continue;
                    dst_row[0] = uint8_t((int(dst_row[0]) * inv + int(src_row[0]) * opacity) >> 4);
                    dst_row[1] = uint8_t((int(dst_row[1]) * inv + int(src_row[1]) * opacity) >> 4);
                    dst_row[2] = uint8_t((int(dst_row[2]) * inv + int(src_row[2]) * opacity) >> 4);
                }
            }
        }
    }
    if (effect.cached_frame.size() != frame_.size()) {
        effect.cached_frame.resize(frame_.size());
        auto* cached_px = reinterpret_cast<uint32_t*>(effect.cached_frame.data());
        std::fill_n(cached_px, size_t(kScreenW) * kScreenH, black_px);
    }
    static const auto x_lut = [] {
        std::array<uint16_t, 960> lut{};
        for (int i = 0; i < 960; ++i) lut[size_t(i)] = uint16_t((i * 5) / 6);
        return lut;
    }();
    int prev_sy = -1;
    uint8_t* prev_dst = nullptr;
    for (int y = 0; y < kScreenH; ++y) {
        const int sy = (y * 5) / 6;
        uint8_t* dst_row = effect.cached_frame.data() + (size_t(y) * kScreenW + 160) * 4;
        if (sy == prev_sy && prev_dst) {
            std::memcpy(dst_row, prev_dst, size_t(960) * 4);
            continue;
        }
        const uint8_t* src_row = effect.canvas.rgba.data() + size_t(sy) * 800 * 4;
        for (int dx = 0; dx < 960; ++dx) {
            std::memcpy(dst_row + size_t(dx) * 4, src_row + size_t(x_lut[size_t(dx)]) * 4, 4);
        }
        prev_sy = sy;
        prev_dst = dst_row;
    }
    effect.last_drawn_tick = current_tick;
    frame_ = effect.cached_frame;
}

void SceneRunner::snapshot_dc2dm_transition() {
    compose_scene();
    draw_dc2dm_scene_controls();
    if (is_dc3pp_profile_ && current_line_.empty() && !waiting_for_choice() && !dc2dm_transition_.black) {
        draw_ds_menu_overlays(true);
    }
    auto& effect = dc2dm_transition_;
    effect.source = effect.initial_source.empty() ? frame_ : effect.initial_source;
    if (effect.black)
        for (size_t i = 0; i < effect.source.size(); i += 4)
            effect.source[i] = effect.source[i + 1] = effect.source[i + 2] = 0;
    effect.pending = true;
}

bool SceneRunner::start_dc2dm_transition(int mode, int speed) {
    if (mode == 32) {
        snapshot_dc2dm_transition();
        return true;
    }
    if (mode != 0 && mode != 1 && mode != 2 && mode != 20 && mode != 21 && !(mode == 17 && speed == 1)) return false;
    if ((mode == 20 || mode == 21) && !dc2dm_transition_mask_.valid()) mode = mode == 20 ? 2 : 0;
    auto& effect = dc2dm_transition_;
    if (!effect.pending || effect.source.size() != frame_.size()) snapshot_dc2dm_transition();
    compose_scene();
    draw_dc2dm_scene_controls();
    if (is_dc3pp_profile_ && current_line_.empty() && !waiting_for_choice() && mode != 2 && mode != 20) {
        draw_ds_menu_overlays(true);
    }
    effect.target = frame_;
    effect.initial_source.clear();
    if (mode == 1)
        for (size_t i = 0; i < effect.source.size(); i += 4)
            effect.source[i] = effect.source[i + 1] = effect.source[i + 2] = 0;
    if (mode == 2 || mode == 20)
        for (size_t i = 0; i < effect.target.size(); i += 4)
            effect.target[i] = effect.target[i + 1] = effect.target[i + 2] = 0;
    effect.mode = mode;
    const bool masked = mode == 20 || mode == 21;
    effect.limit = masked ? 510 : 127;
    effect.tick_ms = !masked && speed >= 8 ? (speed - 7) * 34 : 34;
    const int setting = std::clamp(variable(99, 12), 0, 3);
    if (mode == 17) {
        effect.limit = 1024;
        effect.step = setting + 1;
    } else if (masked) {
        static constexpr int configured_steps[] = {2, 4, 8, 16};
        static constexpr int explicit_steps[] = {4, 8, 12, 16, 24};
        effect.step = speed == 0 ? configured_steps[setting] : explicit_steps[std::clamp(speed, 1, 5) - 1];
    } else {
        static constexpr int configured_steps[] = {4, 8, 16, 32};
        static constexpr int explicit_steps[] = {32, 16, 8, 4, 2, 1, 1};
        effect.step = speed == 0 ? configured_steps[setting] : explicit_steps[std::clamp(speed, 1, 7) - 1];
    }
    effect.elapsed_ms = 0;
    const int steps = (effect.limit + effect.step - 1) / effect.step;
    // The mask draws progress zero first; global fades increment before drawing.
    effect.duration_ms = masked ? (steps + 1) * 34 :
        mode == 0 ? steps * effect.tick_ms + 34 : (steps + (mode == 2 ? 1 : 0)) * effect.tick_ms;
    if (mode == 17) {
        int ticks = 1;
        while (2 * effect.step * ticks * (ticks + 1) < effect.limit) ++ticks;
        effect.duration_ms = ticks * 34;
    }
    effect.active = true;
    effect.pending = false;
    if (!animation_enabled_ || !effects_enabled_) {
        finish_dc2dm_transition();
        return true;
    }
    script_wait_ms_ = effect.duration_ms;
    script_wait_pending_ = true;
    script_wait_skippable_ = true;
    scene_dirty_ = true;
    return true;
}

void SceneRunner::finish_dc2dm_transition() {
    auto& effect = dc2dm_transition_;
    if (!effect.active) return;
    effect.black = effect.mode == 2 || effect.mode == 20;
    if (effect.mode == 20 || effect.mode == 21) dc2dm_transition_mask_ = {};
    effect.active = effect.pending = false;
    effect.elapsed_ms = effect.duration_ms = 0;
    effect.source.clear();
    effect.target.clear();
    script_wait_ms_ = 0;
    scene_dirty_ = true;
}

void SceneRunner::draw_dc2dm_transition() {
    const auto& effect = dc2dm_transition_;
    if (!effect.active) {
        if (effect.black)
            for (size_t i = 0; i < frame_.size(); i += 4)
                frame_[i] = frame_[i + 1] = frame_[i + 2] = 0;
        return;
    }
    if (effect.mode == 17) {
        // Native 0x40A800 starts at n=1 and accelerates a 64px feathered edge.
        const int tick = int(effect.elapsed_ms / 34) + 1;
        const int boundary = std::min(1024, 2 * effect.step * tick * (tick + 1));
        for (int y = 0; y < kScreenH; ++y)
            for (int x = 0; x < kScreenW; ++x) {
                const int native_x = x * 1024 / kScreenW;
                const int alpha = native_x < boundary ? 255 : std::clamp(252 - 4 * (native_x - boundary), 0, 255);
                const size_t offset = (size_t(y) * kScreenW + x) * 4;
                for (int channel = 0; channel < 3; ++channel)
                    frame_[offset + channel] = uint8_t((int(effect.source[offset + channel]) * (255 - alpha) +
                        int(effect.target[offset + channel]) * alpha) / 255);
            }
        return;
    }
    const int progress = std::min(effect.limit, (int(effect.elapsed_ms / effect.tick_ms) + (effect.mode <= 2 ? 1 : 0)) * effect.step);
    if (progress >= effect.limit) { frame_ = effect.target; return; }
    if (effect.mode <= 2) {
        for (size_t i = 0; i < frame_.size(); i += 4)
            for (size_t channel = 0; channel < 3; ++channel)
                frame_[i + channel] = uint8_t((int(effect.source[i + channel]) * (127 - progress) +
                    int(effect.target[i + channel]) * progress) / 127);
        return;
    }
    const Image& mask = dc2dm_transition_mask_;
    const int mask_width = std::min(mask.w, 1024);
    const int mask_height = std::min(mask.h, 576);
    for (int y = 0; y < kScreenH; ++y) {
        const int my = y * mask_height / kScreenH;
        for (int x = 0; x < kScreenW; ++x) {
            const int mx = x * mask_width / kScreenW;
            const int alpha = int(mask.rgba[(size_t(my) * mask.w + mx) * 4 + 2]) - progress + 255;
            const size_t offset = (size_t(y) * kScreenW + x) * 4;
            for (int channel = 0; channel < 3; ++channel) {
                const int old_pixel = effect.source[offset + channel];
                const int new_pixel = effect.target[offset + channel];
                frame_[offset + channel] = uint8_t(alpha <= 0 ? new_pixel : alpha >= 255 ? old_pixel :
                    (old_pixel * alpha + new_pixel * (255 - alpha)) >> 8);
            }
        }
    }
}

void SceneRunner::snapshot_for_transition() {
    if (!animation_enabled_ || !effects_enabled_) return;
    // Compose layers only: the message window and UI chips must not be part
    // of the fade source.
    const bool visible = message_visible_;
    message_visible_ = false;
    draw(-1);
    message_visible_ = visible;
    transition_snap_ = frame_;
    transition_pending_ = true;
}

// 0xB4/0x36/0x37. Corpus evidence: every background swap is
// 0x0F(32) 0x3C bg 0x37 0x49 bg [sprites] 0xB4 — 0x37 commits slot 1 early
// (matching native 0x4227E0 redrawing all layers), and 0xB4 after the
// commit starts the crossfade the 0x0F selector chose.
void SceneRunner::mark_transition_frame(int kind) {
    if (kind == 0x37) {
        auto it = layers_.find(1);
        if (it != layers_.end() && it->second.valid()) {
            load_layer(1, it->second.name);
            for (size_t i = 0; i < sprites_.size(); ++i) {
                if (!pending_sprites_[i]) {
                    sprites_[i].visible = false;
                    sprites_[i].fade = BstSprite::Fade{};
                }
            }
        }
        return;
    }
    if (kind == 0xB4) {
        if (!preserve_scene_) {
            for (size_t i = 0; i < sprites_.size(); ++i) {
                if (!pending_sprites_[i]) {
                    sprites_[i].visible = false;
                    sprites_[i].fade = BstSprite::Fade{};
                }
            }
        }
        if (!is_dc4_or_dc4ph_) {
            start_transition();
        }
        return;
    }
    // 0x36 precedes new character batches: redraw boundary only.
}

}  // namespace dc4scene
