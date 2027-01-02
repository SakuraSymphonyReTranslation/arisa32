#include "arisa32/scene.h"
#include "arisa32/resource.h"
#include "comu_text.h"
#include "scene_internal.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace dc4scene {

using namespace dc4;
using scene_internal::blit;
using scene_internal::crop_image;

// --- COMU phone chat (MesVM case 171 at 0x430710, text case 109) -------------
// The native type-2 UI (sub_458940) composes GRP/SYSTEM/COMUCHIP.CRX and
// comustamp.CRX: a bg\black dim at 0.5 alpha, the phone chip crop (0,0)-
// (372,518) at (440,16), and five message slots from (468,80) with 81px pitch.
// sub_458370 parses queued strings: "「name」text" selects the contact row by
// the 11-name table at 0x492850..0x4928A8 (unknown senders fall back to row
// 1) and "@dN" shows comustamp cell N-1 — 79x63 crops on an 80px column /
// 64px row grid.

namespace {

const char* const kComuNames[11] = {
    "\x97\x4c\x97\xa2\x90\xb2",  // 有里栖
    "\x93\xf1\x94\x54",          // 二乃
    "\xe6\x7d\x8e\x71",          // 諳子
    "\x82\xd0\x82\xe6\x82\xe8",  // ひより
    "\x8e\x8d\x96\xbc",          // 詩名
    "\x96\xa2\x89\x48",          // 未羽
    "\x82\xbf\x82\xe6\x8e\x71",  // ちよ子
    "\x97\x4c\x97\xa2\x8d\xe7",  // 有里咲
    "\x88\xea\x93\x6f",          // 一登
    "\x90\x99\x95\xc0",          // 杉並
    "\x8a\x90\x95\xfb",          // 叶方
};

// Sender table in Sakuramusubi's DC4PHDL.exe, VA 0x4ADABC.
const char* const kComuRomanizedNames[11] = {
    "Arisu", "Nino", "Sorane", "Hiyori", "Shiina", "Miu", "Chiyoko",
    "Arisa", "Ichito", "Suginami", "Kanata"
};

void blend_chat_text(const FontRenderer& font, const std::u16string& text,
                     int x, int y, std::vector<uint8_t>* frame, int size = 16,
                     bool fixed_grid = true, int first_baseline = 30, int line_pitch = 28,
                     bool padded_proportional = false) {
    if (text.empty()) return;
    Image img;
    img.w = 240;
    img.h = 62;
    img.rgba.assign(size_t(img.w) * img.h * 4, 0);
    size_t start = 0;
    for (int baseline = first_baseline; start < text.size() && baseline < img.h; baseline += line_pitch) {
        const size_t end = text.find(u'\n', start);
        auto line = text.substr(start, end == std::u16string::npos ? end : end - start);
        line.erase(std::remove(line.begin(), line.end(), u'\r'), line.end());
        if (padded_proportional) {
            // A5 padding keeps its native cells; Pretendard letters use their own advances.
            int pen = 2;
            for (size_t at = 0; at < line.size();) {
                if (line[at] == u' ') {
                    pen += size / 2;
                    ++at;
                    continue;
                }
                const size_t end = line.find(u' ', at);
                const auto word = line.substr(at, end == std::u16string::npos ? end : end - at);
                font.rasterize_line(word, pen, baseline, &img.rgba, img.w, img.h,
                                    float(size));
                pen += font.text_width(word, float(size));
                if (end == std::u16string::npos) break;
                at = end;
            }
        } else {
            font.rasterize_line(line, 2, baseline, &img.rgba, img.w, img.h,
                                float(size), 0xFFFFFF, false, 0x000000, fixed_grid);
        }
        if (end == std::u16string::npos) break;
        start = end + 1;
    }
    blit(frame, kScreenW, kScreenH, x - 2, y, img, 1.0f, 255);
}

}  // namespace

bool SceneRunner::comu_command(uint16_t w0, uint16_t w1, uint16_t, uint16_t) {
    (void)w1;
    switch (w0) {
        case 1:
        case 7:  // show / begin a message group (sub_4581B0(1))
            if (!comu_chips_.valid()) {
                load_grp_crx("SYSTEM/COMUCHIP.CRX", &comu_chips_, nullptr);
                load_grp_crx("SYSTEM/comustamp.CRX", &comu_stamps_, nullptr);
            }
            comu_visible_ = true;
            comu_group_ = true;
            scene_dirty_ = true;
            break;
        case 0:  // group end: the queued messages commit (sub_458CC0)
            comu_group_ = false;
            break;
        case 98:  // hide (sub_4581B0(0)); the timeline persists
            comu_visible_ = false;
            comu_group_ = false;
            scene_dirty_ = true;
            break;
        case 65535:  // destroy (sub_4581F0) at scenario start
            comu_visible_ = false;
            comu_group_ = false;
            comu_items_.clear();
            scene_dirty_ = true;
            break;
        default:
            return false;
    }
    return true;
}

void SceneRunner::comu_message(const std::string& str) {
    ComuItem item;
    if (str.size() >= 4 && str.compare(0, 2, "\x81\x75", 2) == 0) {
        const size_t close = str.find("\x81\x76", 2);
        if (close != std::string::npos) {
            const std::string name = str.substr(2, close - 2);
            item.contact = 1;  // native fallback for unknown senders
            for (int i = 0; i < 11; ++i)
                if (name == kComuNames[i] || name == kComuRomanizedNames[i]) {
                    item.contact = i; break;
                }
            item.text = str.substr(close + 2);
        } else {
            item.text = str;
        }
    } else if (str.size() >= 3 && str.compare(0, 2, "@d", 2) == 0) {
        item.stamp = std::atoi(str.c_str() + 2) - 1;
        if (item.stamp < 0) return;
        item.contact = -1;
    } else {
        item.contact = 1;
        item.text = str;
    }
    comu_items_.push_back(std::move(item));
    scene_dirty_ = true;
}

void SceneRunner::draw_comu() {
    if (!comu_chips_.valid()) return;
    // Dim the scene (the native bg\black layer at 0.5 alpha).
    static const Image* black = [] {
        static Image img;
        img.w = img.h = 1;
        img.rgba = {0, 0, 0, 255};
        return &img;
    }();
    blit(&frame_, kScreenW, kScreenH, 0, 0, *black, 1280.0f, 128);
    const Image phone = crop_image(comu_chips_, 0, 0, 372, 518);
    blit(&frame_, kScreenW, kScreenH, 440, 16, phone, 1.0f, 255);
    // The five visible slots show the newest timeline entries.
    const size_t count = comu_items_.size();
    const size_t first = count > 5 ? count - 5 : 0;
    for (size_t slot = 0; slot < 5; ++slot) {
        const size_t index = first + slot;
        if (index >= count) break;
        const ComuItem& item = comu_items_[index];
        const int y = 80 + 81 * int(slot);
        if (item.stamp >= 0) {
            const Image stamp = crop_image(comu_stamps_,
                                           80 * (item.stamp / 8), 64 * (item.stamp % 8), 79, 63);
            // Stamps sit at (480, 96+81*slot) — sub_4587A0's constants — one
            // step right and down from the bubble rows.
            if (stamp.valid()) blit(&frame_, kScreenW, kScreenH, 480, 96 + 81 * int(slot),
                                    stamp, 1.0f, 255);
            continue;
        }
        if (item.contact < 0 || item.contact > 10) continue;
        const Image row = crop_image(comu_chips_, 420, 81 * item.contact, 320, 81);
        if (row.valid()) blit(&frame_, kScreenW, kScreenH, 468, y, row, 1.0f, 255);
        if (item.text.empty() || !textbox_font_) continue;
        std::u16string decoded;
        const bool utf8 = prefers_utf8_text() && decode_utf8(item.text, &decoded);
        if (comu_prose_text(item.text)) {
            const auto layout = comu_prose_layout(sjis_to_utf16(item.text), *textbox_font_);
            blend_chat_text(*textbox_font_, layout.text, 552, y + 14, &frame_, layout.size,
                            layout.fixed_grid, layout.baseline(), layout.line_pitch());
        } else {
            const auto text = sjis_to_utf16(comu_line_break(item.text, utf8));
            const bool padded_proportional = textbox_font_->is_pretendard_jp_bold() &&
                                             comu_padded_latin_text(item.text);
            blend_chat_text(*textbox_font_, text, 540, y + 14, &frame_, 16, true, 30, 28,
                            padded_proportional);
        }
    }
}

}  // namespace dc4scene
