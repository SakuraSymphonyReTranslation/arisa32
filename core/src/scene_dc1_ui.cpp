#include "arisa32/scene.h"
#include "arisa32/resource.h"
#include "scene_internal.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <ctime>
#include <utility>

namespace dc4scene {

using scene_internal::blit;
using scene_internal::crop_image;
using scene_internal::kClassicSceneScale;

namespace {

constexpr int kDcpcPetalCounts[] = {0, 5, 10, 15, 30, 50};
constexpr int kDcpcPetalCells[] = {7, 7, 6, 8, 5, 8};
constexpr int kDcpcPetalFrameTicks[] = {24, 24, 24, 16, 8, 8};

}  // namespace

void SceneRunner::draw_dcpc_sidebar_date() {
    const int month = variable(9, 0), day = variable(9, 1), weekday = variable(9, 2);
    if (month <= 0) return;
    const int sheet = dc4::is_dc1_fandisk_dialect(mes_.dialect) ? 11 : 4;
    const auto chip = [&](int x, int y, int sx, int sy, int w, int h) {
        blit_chip(UiChip{x, y, sx, sy, w, h, sheet, true}, 255);
    };
    blit_chip(UiChip{24, 8, 432, 304, 192, 32, sheet, true}, 144);
    if (month <= 9) chip(64, 16, 432 + month * 16, 360, 16, 24);
    if (day >= 0 && day <= 31) {
        if (day >= 10) chip(96, 16, 432 + day / 10 * 16, 360, 16, 24);
        chip(112, 16, 432 + day % 10 * 16, 360, 16, 24);
    }
    if (weekday >= 0 && weekday <= 6) chip(160, 14, 432 + weekday * 32, 336, 32, 24);
}

void SceneRunner::set_dcas_calendar_season() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    const int month = local.tm_mon + 1;
    // Matches DCAS.exe 0x407A43: Mar-May=0, Jun-Aug=1, Sep-Nov=2, Dec-Feb=3.
    const int season = (month >= 3 && month <= 5) ? 0
        : (month >= 6 && month <= 8) ? 1
        : (month >= 9 && month <= 11) ? 2 : 3;
    vm_.write_variable(100, 31, season);
}

static const char* dcpc_petal_atlas_path(int mode, bool dcas) {
    switch (mode) {
    case 1: return "SYSTEM/sacra01.crx";
    case 3: return dcas ? "SYSTEM/yuki01.crx" : nullptr;
    case 4: return "SYSTEM/sacra02.crx";
    case 9: return dcas ? "SYSTEM/sacra03.crx" : nullptr;
    case 10: return dcas ? "SYSTEM/sacra04.crx" : nullptr;
    default: return nullptr;
    }
}

void SceneRunner::set_dcpc_petals(int mode, int density) {
    const bool dcas = mes_.dialect == dc4::MesDialect::DCAS || dc4::is_dcas_game(data_);
    if (mode == 0 || mode == 2 || (!dcas && mode == 3)) {
        dcpc_petals_ = {};
        return;
    }
    // 255 controls a separate title flag in MAIN.MES.
    const char* atlas_path = dcpc_petal_atlas_path(mode, dcas);
    if (!atlas_path) return;

    auto& petals = dcpc_petals_;
    if (petals.mode != mode) petals = {};
    petals.mode = mode;
    petals.density = std::clamp(density, 0, 5);
    petals.elapsed_ms = 0;
    petals.particles.clear();
    if (petals.density == 0) return;

    // DCAS.exe 0x4160A3/0x416180: winter snow (mode 3) and night sakura (mode 4) use row 5.
    const bool single_row = mode == 3 || mode == 4;
    if (petals.frames[5].empty()) {
        Image atlas;
        if (!load_grp_crx(atlas_path, &atlas, nullptr) ||
                atlas.w < 256 || atlas.h < 164) return;
        for (size_t row = single_row ? 5 : 0; row < petals.frames.size(); ++row) {
            for (int cell = 0; cell < kDcpcPetalCells[row]; ++cell)
                petals.frames[row].push_back(crop_image(atlas, cell * 32, int(row) * 28, 32, 24));
        }
    }
    const int count = kDcpcPetalCounts[petals.density];
    petals.particles.reserve(count);
    for (int i = 0; i < count; ++i) {
        const int row = single_row ? 5 : effect_random(6);
        const int frame_ticks = kDcpcPetalFrameTicks[row];
        DcpcPetals::Particle particle{};
        particle.x = effect_random(800);
        particle.y = -32 - effect_random(300);
        particle.row = row;
        particle.fall = single_row ? 2 + effect_random(4) : 4 + effect_random(8);
        particle.sway = 4 + effect_random(8);
        particle.phase_step = 4 + effect_random(8);
        particle.frame_ticks = frame_ticks + effect_random(frame_ticks);
        petals.particles.push_back(particle);
    }
}

bool SceneRunner::dcpc_petals_visible() const {
    return !dcpc_petals_.particles.empty() && particle_effects_visible() && variable(99, 20) != 0;
}

void SceneRunner::update_dcpc_petals(uint32_t elapsed_ms) {
    if (!dcpc_petals_visible()) return;
    auto& petals = dcpc_petals_;
    petals.elapsed_ms += std::min(elapsed_ms, 4000u);
    while (petals.elapsed_ms >= 40) {
        petals.elapsed_ms -= 40;
        for (auto& particle : petals.particles) {
            particle.y += particle.fall;
            particle.phase = (particle.phase + particle.phase_step) % 360;
            if (particle.y >= 600) {
                particle.x = effect_random(800);
                particle.y = -effect_random(300);
                particle.phase = 0;
            }
            if (++particle.elapsed_ticks >= particle.frame_ticks) {
                particle.elapsed_ticks = 0;
                particle.cell = (particle.cell + 1) % kDcpcPetalCells[particle.row];
            }
        }
    }
}

void SceneRunner::draw_dcpc_petals() {
    if (!dcpc_petals_visible()) return;
    constexpr float radians_per_degree = 3.14159265f / 180.f;
    const bool low_intensity = visual_effect_level() == 1;
    // DCAS.exe 0x416534 draws YUKI01 snow at 12/16 (192) alpha and petals/leaves at 8/16 (128).
    const uint8_t alpha = dcpc_petals_.mode == 3 ? 192 : 128;
    for (size_t i = 0; i < dcpc_petals_.particles.size(); ++i) {
        if (low_intensity && (i & 1u)) continue;
        const auto& particle = dcpc_petals_.particles[i];
        if (particle.y + 24 <= 0) continue;
        const float x = particle.x + particle.sway * std::sin(particle.phase * radians_per_degree);
        blit(&frame_, kScreenW, kScreenH, 160 + int(std::lround(x * kClassicSceneScale)),
             int(std::lround(particle.y * kClassicSceneScale)),
             dcpc_petals_.frames[particle.row][particle.cell], kClassicSceneScale, alpha);
    }
}

std::u16string SceneRunner::format_dc1_caption(const std::string& raw, bool* small_font) const {
    std::string expanded;
    size_t i = 0;
    if (raw.size() >= 2 && raw[0] == '@' && (raw[1] == 's' || raw[1] == 'S')) {
        if (small_font) *small_font = true;
        i = 2;
    }
    while (i < raw.size()) {
        if (raw[i] == '$' && i + 1 < raw.size() && std::isdigit(static_cast<unsigned char>(raw[i + 1]))) {
            size_t j = i + 1;
            int bank = 0;
            while (j < raw.size() && std::isdigit(static_cast<unsigned char>(raw[j])))
                bank = bank * 10 + (raw[j++] - '0');
            if (j < raw.size() && raw[j] == ',' && j + 1 < raw.size() &&
                std::isdigit(static_cast<unsigned char>(raw[j + 1]))) {
                ++j;
                int index = 0;
                while (j < raw.size() && std::isdigit(static_cast<unsigned char>(raw[j])))
                    index = index * 10 + (raw[j++] - '0');
                expanded += std::to_string(variable(bank, index));
                i = j;
                continue;
            }
        }
        expanded.push_back(raw[i++]);
    }
    return sjis_to_utf16(expanded);
}

void SceneRunner::load_dc1_confirm_controls(dc4::MesStream& stream) {
    dc1_confirm_controls_.clear();
    dc1_confirm_text_x_ = dc1_confirm_text_y_ = 8;
    dc4::MesCommand c;
    UiChip pending;
    int group = -1;
    while (stream.next(&c)) {
        c = dc4::mes_engine_command(c);
        if (c.raw_op == 0x04 && c.kind == dc4::CmdKind::Param2) {
            if (group == 1) break;
            group = c.p1;
            continue;
        }
        if (group != 1) continue;
        if (c.opcode() == dc4::Opcode::CONTROL) {
            UiButton button;
            button.x = int16_t(c.words[0]);
            button.y = int16_t(c.words[1]);
            button.w = int16_t(c.words[2]) - button.x;
            button.h = int16_t(c.words[3]) - button.y;
            dc1_confirm_controls_.push_back(button);
            pending = {};
            continue;
        }
        if (dc1_confirm_controls_.empty()) continue;
        auto& button = dc1_confirm_controls_.back();
        switch (c.opcode()) {
        case dc4::Opcode::JUMP:
            button.action = c.str;
            break;
        case dc4::Opcode::BUTTON_POSITION:
            pending = UiChip{int16_t(c.words[0]), int16_t(c.words[1]),
                int16_t(c.words[2]), int16_t(c.words[3]), 0, 0, 0, true};
            break;
        case dc4::Opcode::CHIP: {
            if (!pending.valid) break;
            pending.w = c.words[0];
            pending.h = c.words[1];
            pending.sheet = c.words[2];
            const int state = (c.words[3] == 9 || c.words[3] == 99) ? 0 : c.words[3];
            if (pending.w == 0 && pending.h == 0 && state == 0) {
                dc1_confirm_text_x_ = pending.dst_x;
                dc1_confirm_text_y_ = pending.dst_y;
            } else if (state >= 0 && state < 3) {
                button.layers[state].push_back(pending);
            }
            pending = {};
            break;
        }
        default:
            if ((c.opcode() == dc4::Opcode::CONTROL_CAPTION || (c.dcpc && c.raw_op == 0x51)) &&
                    (c.words[3] == 9 || c.words[3] == 99)) {
                dc1_confirm_text_x_ = int16_t(c.words[0]);
                dc1_confirm_text_y_ = int16_t(c.words[1]);
            }
            break;
        }
    }
}

void SceneRunner::open_dc1_confirm_prompt(const std::string& raw_prompt) {
    if (dc1_confirm_.yes_label.empty() && dc1_confirm_.no_label.empty()) return;
    retain_dcpc_config_controls();
    dc2pc_scene_buttons_.clear();
    dc1_confirm_.active = true;
    dc1_confirm_.prompt = dc4::translate_ui(sjis_to_utf16(raw_prompt));
    const int bx = std::clamp(dc1_confirm_.x, 40, 440);
    const int by = std::clamp(dc1_confirm_.y, 40, 420);
    dc1_confirm_.x = bx;
    dc1_confirm_.y = by;
    auto make_btn = [&](int nx, int ny, int nw, int nh, const std::string& target) {
        UiButton btn;
        btn.x = 160 + int(std::lround(nx * 1.2));
        btn.y = int(std::lround(ny * 1.2));
        btn.w = int(std::lround(nw * 1.2));
        btn.h = int(std::lround(nh * 1.2));
        btn.action = target;
        return btn;
    };
    if (!dc1_confirm_controls_.empty()) {
        for (const auto& original : dc1_confirm_controls_) {
            UiButton button = original;
            button.x = 160 + int(std::lround((bx + original.x) * 1.2));
            button.y = int(std::lround((by + original.y) * 1.2));
            button.w = int(std::lround((bx + original.x + original.w) * 1.2)) + 160 - button.x;
            button.h = int(std::lround((by + original.y + original.h) * 1.2)) - button.y;
            if (button.action == ":y") button.action = dc1_confirm_.yes_label;
            if (button.action == ":n") button.action = dc1_confirm_.no_label;
            for (auto& state : button.layers) {
                for (auto& chip : state) {
                    chip.dst_x += bx;
                    chip.dst_y += by;
                }
            }
            dc2pc_scene_buttons_.push_back(std::move(button));
        }
    } else {
        if (!dc1_confirm_.yes_label.empty())
            dc2pc_scene_buttons_.push_back(make_btn(bx + 36, by + 84, 112, 36, dc1_confirm_.yes_label));
        if (!dc1_confirm_.no_label.empty())
            dc2pc_scene_buttons_.push_back(make_btn(bx + 172, by + 84, 112, 36, dc1_confirm_.no_label));
    }
    dc2pc_back_label_ = dc1_confirm_.no_label;
    dc2pc_button_wait_ = !dc2pc_scene_buttons_.empty();
    if (dc2pc_button_wait_) dc2pc_present_pending_ = dc2pc_black_ = false;
    script_wait_pending_ = dc2pc_button_wait_;
    script_wait_ms_ = dc2pc_button_wait_ ? -1 : 0;
    script_wait_skippable_ = false;
    scene_dirty_ = true;
}

void SceneRunner::draw_dc1_confirm_prompt() {
    if (!dc1_confirm_controls_.empty()) {
        if (font_ && !dc1_confirm_.prompt.empty()) {
            const int x = 160 + int(std::lround((dc1_confirm_.x + dc1_confirm_text_x_) * 1.2));
            const int y = int(std::lround((dc1_confirm_.y + dc1_confirm_text_y_) * 1.2));
            font_->rasterize_line(dc1_confirm_.prompt, x, y + 26, &frame_,
                                  kScreenW, kScreenH, 26.0f, 0xFFFFFF, false, 0x14515B);
        }
        return;
    }
    auto fill_box = [&](int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        const int x0 = std::max(0, x), y0 = std::max(0, y);
        const int x1 = std::min(kScreenW, x + w), y1 = std::min(kScreenH, y + h);
        for (int py = y0; py < y1; ++py) {
            for (int px = x0; px < x1; ++px) {
                uint8_t* dst = &frame_[(size_t(py) * kScreenW + size_t(px)) * 4];
                dst[0] = uint8_t((dst[0] * (255 - a) + r * a) / 255);
                dst[1] = uint8_t((dst[1] * (255 - a) + g * a) / 255);
                dst[2] = uint8_t((dst[2] * (255 - a) + b * a) / 255);
                dst[3] = 255;
            }
        }
    };
    const int x = 160 + int(std::lround(dc1_confirm_.x * 1.2));
    const int y = int(std::lround(dc1_confirm_.y * 1.2));
    const int w = int(std::lround(320 * 1.2));
    const int h = int(std::lround(140 * 1.2));
    fill_box(x, y, w, h, 20, 48, 84, 224);
    fill_box(x, y, w, 3, 180, 225, 255, 255);
    fill_box(x, y + h - 3, w, 3, 180, 225, 255, 255);
    fill_box(x, y, 3, h, 180, 225, 255, 255);
    fill_box(x + w - 3, y, 3, h, 180, 225, 255, 255);
    if (font_ && !dc1_confirm_.prompt.empty()) {
        const int pw = font_->text_width(dc1_confirm_.prompt, 22.0f);
        font_->rasterize_line(dc1_confirm_.prompt, x + std::max(12, (w - pw) / 2), y + 54,
                              &frame_, kScreenW, kScreenH, 22.0f, 0xFFFFFF, false, 0x000000);
    }
    const std::u16string labels[2] = {dc4::translate_ui(u"Yes"), dc4::translate_ui(u"No")};
    for (size_t i = 0; i < dc2pc_scene_buttons_.size() && i < 2; ++i) {
        const auto& btn = dc2pc_scene_buttons_[i];
        const bool hovered = pointer_x_ >= btn.x && pointer_x_ < btn.x + btn.w &&
                             pointer_y_ >= btn.y && pointer_y_ < btn.y + btn.h;
        fill_box(btn.x, btn.y, btn.w, btn.h,
                 hovered ? 70 : 38, hovered ? 148 : 96, hovered ? 210 : 156, 240);
        fill_box(btn.x, btn.y, btn.w, 2, 220, 240, 255, 255);
        fill_box(btn.x, btn.y + btn.h - 2, btn.w, 2, 220, 240, 255, 255);
        if (font_) {
            const int tw = font_->text_width(labels[i], 20.0f);
            font_->rasterize_line(labels[i], btn.x + std::max(4, (btn.w - tw) / 2),
                                  btn.y + btn.h / 2 + 7, &frame_, kScreenW, kScreenH,
                                  20.0f, 0xFFFFFF, false, 0x000000);
        }
    }
}

void SceneRunner::retain_dcpc_config_controls() {
    for (const auto& button : dc2pc_scene_buttons_) {
        for (const auto& chip : button.layers[0]) {
            if (chip.sheet == 0 && chip.src_x == chip.dst_x && chip.src_y == chip.dst_y) continue;
            scene_chips_.push_back(chip);
        }
        if (!button.is_slider) continue;
        for (const auto& chip : dcpc_slider_chips(button)) {
            if (chip.valid) scene_chips_.push_back(chip);
        }
    }
    scene_dirty_ = true;
}

bool SceneRunner::configure_dcpc_slider(UiButton& button, const UiChip& chip, int kind) {
    if (dc4::is_dc1_fandisk_dialect(mes_.dialect)) {
        switch (kind) {
        case 20: kind = 5; break;
        case 21: kind = 7; break;
        case 22: kind = 2; break;
        case 23: kind = 6; break;
        case 24: button.layers[0].push_back(chip); return true;
        case 25: kind = 4; break;
        case 26: kind = 3; break;
        default: break;
        }
    }
    if (kind == 3 || kind == 4) {
        button.layers[kind - 2].push_back(chip);
        return true;
    }
    if (kind == 5) {
        button.slider_left = chip.dst_x;
        button.slider_right = chip.dst_y;
        button.slider_count = uint16_t(chip.dst_x - chip.src_x);
        button.slider_bank = uint16_t(chip.dst_y - chip.src_y);
        button.slider_index = chip.w;
        button.is_slider = button.slider_count > 1 && button.slider_right > button.slider_left;
        return true;
    }
    if (kind == 6 && button.is_slider) {
        button.knob[0] = chip;
        button.has_knob = true;
        return true;
    }
    if (kind == 7 && button.is_slider && button.slider_count == int(button.slider_stops.size())) {
        button.slider_stops = {chip.dst_x, chip.dst_y, uint16_t(chip.dst_x - chip.src_x),
                               uint16_t(chip.dst_y - chip.src_y)};
        return true;
    }
    if (kind == 2 && button.is_slider && button.slider_stops.back() == 0) {
        button.slider_caption = chip;
        return true;
    }
    return false;
}

bool SceneRunner::touch_dcpc_slider(int action, int x, int y) {
    if (action == 3) return std::exchange(captured_slider_, -1) >= 0;
    if (!dc2pc_button_wait_) return false;
    if (action == 0) {
        const auto hit = std::find_if(dc2pc_scene_buttons_.begin(), dc2pc_scene_buttons_.end(),
            [&](const UiButton& b) {
                return b.is_slider && x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h;
            });
        if (hit == dc2pc_scene_buttons_.end()) return false;
        captured_slider_ = int(hit - dc2pc_scene_buttons_.begin());
    }
    if (captured_slider_ < 0 || size_t(captured_slider_) >= dc2pc_scene_buttons_.size()) return false;
    const auto& button = dc2pc_scene_buttons_[size_t(captured_slider_)];
    const double game_x = (x - 160) / 1.2;
    int value = std::clamp(int(std::lround((game_x - button.slider_left) * (button.slider_count - 1) /
                               (button.slider_right - button.slider_left))), 0, button.slider_count - 1);
    if (button.slider_stops.back() > 0) {
        const auto nearest = std::min_element(button.slider_stops.begin(), button.slider_stops.end(),
            [&](int a, int b) { return std::abs(game_x - a) < std::abs(game_x - b); });
        value = int(nearest - button.slider_stops.begin());
    }
    vm_.write_variable(button.slider_bank, button.slider_index, value);
    sync_dcpc_audio();
    if (action == 1) {
        captured_slider_ = -1;
        if (!button.system_voice.empty()) scene_audio_.play_system_voice(button.system_voice);
    }
    scene_dirty_ = true;
    return true;
}

std::array<UiChip, 2> SceneRunner::dcpc_slider_chips(const UiButton& button) const {
    std::array<UiChip, 2> chips{};
    const int value = std::clamp(variable(button.slider_bank, button.slider_index), 0, button.slider_count - 1);
    const int x = button.slider_left + int(std::lround(double(button.slider_right - button.slider_left) *
                                                      value / (button.slider_count - 1)));
    if (button.has_knob) {
        UiChip bar = button.slider_caption;
        bar.w = std::clamp(x - bar.dst_x, 0, bar.w);
        if (bar.w > 0) chips[0] = bar;
        UiChip knob = button.knob[0];
        knob.dst_x += x - button.slider_left;
        chips[1] = knob;
    } else if (button.slider_stops.back() > 0 && !button.layers[2].empty()) {
        UiChip mark = button.layers[2].back();
        const int offset = button.slider_stops[size_t(value)] - mark.dst_x;
        mark.dst_x += offset;
        mark.src_x += offset;
        mark.w = std::min(32, mark.w - offset);
        if (mark.w > 0) chips[0] = mark;
    }
    return chips;
}

void SceneRunner::sync_dcpc_audio() {
    for (uint16_t index : {7, 8, 9}) {
        const int value = std::clamp(variable(99, index), 0, 30);
        sync_audio_from_slider(99, index, (value * 100 + 15) / 30);
    }
}

}  // namespace dc4scene
