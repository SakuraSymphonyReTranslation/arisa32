#include "arisa32/scene.h"
#include "arisa32/resource.h"
#include "scene_internal.h"
#include "dcpc_menu_canvas.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

#ifdef __ANDROID__
#include <android/log.h>
#define SCENE_LOG(...) __android_log_print(ANDROID_LOG_INFO, "dc4", __VA_ARGS__)
#else
#define SCENE_LOG(...) do {} while(0)
#endif

namespace dc4scene {

using namespace dc4;
using scene_internal::blit;
using scene_internal::decode_mes_text;
using scene_internal::kDcpcWaitMarker;

// The message window is the sheet's own background piece at its natural
// position plus the speaker plate above it; the bar underneath comes from the
// UI script.
namespace {
bool dc2dm_latin_text(const std::u16string& text) {
    size_t latin = 0, japanese = 0;
    bool underscores = false;
    for (char16_t ch : text) {
        if ((ch >= u'A' && ch <= u'Z') || (ch >= u'a' && ch <= u'z') ||
            (ch >= u'\uff21' && ch <= u'\uff3a') || (ch >= u'\uff41' && ch <= u'\uff5a')) ++latin;
        if ((ch >= 0x3040 && ch <= 0x30FA) || (ch >= 0x3400 && ch <= 0x9FFF) ||
            (ch >= 0xFF66 && ch <= 0xFF9F)) ++japanese;
        if (ch == u'_' || ch == u'\uff3f') underscores = true;
    }
    return latin > 0 && (japanese == 0 || (underscores && latin > japanese));
}
char16_t dc2dm_translation_character(char16_t ch) {
    if (ch >= 0xFF01 && ch <= 0xFF5E) ch -= 0xFEE0;
    switch (ch) {
    case u'_': case u'\u30fb': return u' ';
    case u'\u3001': return u',';
    case u'\u3002': return u'.';
    case u'\u2010': case u'\u2015': case u'\u2212': case u'\u30fc': return u'-';
    case u'\u2018': case u'\u2019': return u'\'';
    case u'\u201c': case u'\u201d': return u'"';
    default: return ch;
    }
}
}

void SceneRunner::draw_message_window(int reveal_chars) {
    const bool dsif = dc4::is_dalsegno_if_version(mes_.version);
    const bool ds = dc4::is_dalsegno_version(mes_.version);
    const bool dc3 = dc4::is_dc3_version(mes_.version);
    const bool narrow_viewport = dc2pc_ui_ || dcpc_ui_;
    auto win = sheets_.find(dc3 ? dc3_meswin_sheet() : dsif ? 29 : ds ? 26 : dc2dm_ui_ ? 21 : 37);
    if (win == sheets_.end()) win = sheets_.find(0);
    const Image* img = (win != sheets_.end()) ? &win->second : (meswin_.valid() ? &meswin_ : nullptr);
    static int s_win_log = 0;
    if (++s_win_log % 60 == 1) {
        SCENE_LOG("draw_message_window: win37=%d img=%p opacity=%d bg_w=%d bg_h=%d bg_x=%d bg_y=%d s_w=%d s_h=%d",
            int(sheets_.find(37) != sheets_.end()), img, window_opacity_, layout_.bg_w, layout_.bg_h, layout_.bg_x, layout_.bg_y,
            img ? img->w : 0, img ? img->h : 0);
    }
    if (img) {
        const Image& s = *img;
        if (dc2pc_ui_) {
            blit_chip(UiChip{4, 421, 0, 209, 736, 169, 37, true},
                      (window_opacity_ * 255 + 50) / 100);
        } else if (dc2dm_ui_) {
            blit_chip(UiChip{0, 416, 0, 0, 928, 155, 21, true},
                      (window_opacity_ * 255 + 50) / 100);
        } else if (dc3) {
            if (is_dc3pp_profile_) {
                const int alpha = (std::clamp(variable(99, 11), 0, 14) * 255 + 7) / 14;
                blit_chip(UiChip{0, 416, 0, 0, 928, 156, dc3_meswin_sheet(), true}, alpha);
            } else {
                blit_chip(UiChip{64, 404, 0, 607, 899, 152, dc3_meswin_sheet(), true}, dalsegno_window_alpha());
            }
        }
        Image piece;
        piece.w = layout_.bg_w;
        piece.h = layout_.bg_h;
        piece.name = "meswin_bg";
        piece.rgba.assign(size_t(piece.w) * piece.h * 4, 0);
        for (int y = 0; y < piece.h; ++y) {
            const int sy = layout_.bg_src_y + y;
            if (sy < 0 || sy >= s.h) continue;
            const int left = std::max(0, -layout_.bg_src_x);
            const int right = std::min(piece.w, s.w - layout_.bg_src_x);
            if (left >= right) continue;
            memcpy(&piece.rgba[(size_t(y) * piece.w + left) * 4],
                   &s.rgba[(size_t(sy) * s.w + layout_.bg_src_x + left) * 4],
                   size_t(right - left) * 4);
        }
        const float scale = narrow_viewport ? 1.2f : (dc2dm_ui_ || dc3) ? 1.25f : 1.0f;
        blit(&frame_, kScreenW, kScreenH,
             (narrow_viewport ? 160 : 0) + int(std::lround(layout_.bg_x * scale)),
             int(std::lround(layout_.bg_y * scale)), piece,
             scale, dc3 ? 255 : ds ? dalsegno_window_alpha() : (window_opacity_ * 255 + 50) / 100);
    }
    // Dal Segno and D.C. III static toolbar chips sit above the dialogue frame.
    if ((ds || dc3) && taskbar_visible_) for (const auto& chip : static_chips_) blit_chip(chip, 255);
    if (ds || dc3) {
        if (ds && !displayed_speaker().empty())
            blit_chip(UiChip{0,567,0,316,634,38,26,true},255);
        const auto& face = sprites_[13];
        if (!reviewing_dialogue() && face.visible && face.img.valid()) {
            const float face_scale = dc3 ? 1.25f : 1.0f;
            const int fx = dc3 ? int(std::lround(64 * 1.25f)) : ds_face_x_;
            const int fy = dc3 ? int(std::lround((576 - face.img.h) * 1.25f)) : ds_face_y_;
            blit(&frame_, kScreenW, kScreenH, fx, fy, face.img, face_scale, face.alpha);
        }
    }
    if (textbox_font_) {
        // Speaker text occupies the floral nameplate in the complete frame.
        if (!displayed_speaker().empty()) {
            auto text = sjis_to_utf16(displayed_speaker());
            const bool dm_latin = dc2dm_ui_ && dc2dm_latin_text(text);
            const bool dc3_latin = dc3 && dc2dm_latin_text(text);
            if (dm_latin || dc3_latin)
                for (auto& ch : text) ch = dc2dm_translation_character(ch);
            if (latin_mode_ || dcpc_ui_) for (auto& ch : text)
                if (ch >= 0xFF01 && ch <= 0xFF5E) ch -= 0xFEE0;
            int size = layout_.name_font;
            const int name_height = layout_.name_font;
            const int name_baseline = layout_.name_baseline;
            const bool dm_style = dc2dm_ui_ || dc3;
            const bool dm_proportional = dm_style && textbox_font_->is_pretendard_jp_bold();
            const bool dm_fixed_grid = dm_style && !dm_proportional;
            const bool fixed_grid = dm_fixed_grid;
            const int tracking = dm_fixed_grid ? -1 : 0;
            if (dc2pc_ui_) while (size > 6 && textbox_font_->text_width(text, float(size)) > 184) --size;
            int width = textbox_font_->text_width(text, float(size), false, fixed_grid, tracking);
            int name_x = layout_.name_x;
            Image name;
            if (dcpc_ui_) {
                constexpr int kNameWidth = 256;
                while (size > 14 && width > kNameWidth - 4) {
                    --size;
                    width = textbox_font_->text_width(text, float(size), false, fixed_grid, tracking);
                }
                name_x = std::max(layout_.bg_x + 16, name_x - width / 2);
                name.w = std::min(kNameWidth, width + 4);
            } else {
                if (dc2dm_ui_)
                    name_x += (5 * size - (dm_proportional ? width : int(displayed_speaker().size()) * size / 2)) / 2;
                name.w = dc2pc_ui_ ? 192 : std::max(400, width + 4);
            }
            name.h = name_height + 10;
            name.rgba.assign(size_t(name.w) * name.h * 4, 0);
            textbox_font_->rasterize_line(text, dc2pc_ui_ ? std::max(2, (name.w - width) / 2) : 0,
                                  name_height + 2, &name.rgba, name.w,
                                  name.h, float(size), 0xFFFFFF, false, 0, fixed_grid,
                                  tracking, (dm_latin || dc3_latin) && !dm_proportional ? size * 15.0f / 19.0f : 0);
            const float scale = narrow_viewport ? 1.2f : (dc2dm_ui_ || dc3) ? 1.25f : 1.0f;
            blit(&frame_, kScreenW, kScreenH, (narrow_viewport ? 160 : 0) + int(std::lround((name_x - (dc2pc_ui_ ? name.w / 2 : 0)) * scale)),
                 int(std::lround((name_baseline - name_height - 2) * scale)), name, scale,
                 255);
        }
        if (!displayed_line().empty()) draw_text_line(displayed_line(), reviewing_dialogue() ? -1 : reveal_chars);
    }
}

namespace {
struct RubyText { size_t start, count; std::u16string reading; };
struct TextStyle {
    int size = 22;
    uint32_t rgb = 0xFFFFFF;
    bool wide = false;
    bool operator==(const TextStyle& other) const {
        return size == other.size && rgb == other.rgb && wide == other.wide;
    }
};
struct DisplayText {
    std::u16string text;
    std::vector<TextStyle> styles;
    std::vector<RubyText> ruby;
};
DisplayText display_text(const std::string& sjis, int default_size = 22, bool dc2dm_translation = false,
                         bool dalsegno = false, bool dcpc = false) {
    const std::u16string raw = decode_mes_text(sjis, dcpc);
    DisplayText out;
    TextStyle style; style.size = default_size;
    auto append = [&](char16_t ch) {
        if (dc2dm_translation) ch = dc2dm_translation_character(ch);
        // Normalize printable fullwidth ASCII after parsing ruby/format tags.
        // This keeps Japanese text intact and avoids treating translated words
        // as CJK, where a line break is allowed after every character.
        if (is_latin()) {
            if (ch >= 0xFF01 && ch <= 0xFF5E) ch -= 0xFEE0;
            else if (ch == u'\u2212') ch = u'-';
            else if (dalsegno && (ch == u'\u201C' || ch == u'\u201D')) ch = u'"';
            else if (dalsegno && (ch == u'\u2018' || ch == u'\u2019')) ch = u'\'';
        }
        out.text.push_back(ch); out.styles.push_back(style);
    };
    auto digit = [](char16_t ch) { return ch >= u'0' && ch <= u'9'; };
    // Native 0x4B31B0, read through 0x43EE78/0x43EEF1. The native
    // palette call swaps its first two stored bytes; named @cr/g/b use RGB.
    constexpr uint32_t palette[14] = {
        0x000000, 0x0000FF, 0xFF0000, 0xFF00FF, 0x00FF00, 0x00FFFF,
        0xFFFF00, 0xFFFFFF, 0x854E28, 0xCCCCFF, 0x774400, 0xFF7F7F,
        0xCCCCCC, 0xAAAAFF
    };
    for (size_t i = 0; i < raw.size();) {
        if (raw[i] == u'\r') { ++i; continue; }
        if (dcpc && raw[i] == u'\\' && i + 1 < raw.size() && raw[i + 1] == u'n') {
            append(u'\n');
            i += 2;
            continue;
        }
        if (dalsegno && raw[i] == u'#' && i + 1 < raw.size()) {
            const auto control = raw[i + 1];
            if (control == u'h' || control == u'b' || control == u'o') {
                append(control == u'o' ? kInlineMusicNote : kInlineDash);
                i += 2;
                continue;
            }
        }
        if (raw[i] == u'@' && i + 1 < raw.size()) {
            // 0x41FD70 consumes these commands before glyph rendering.
            // Match longest first, so @muf and @bt1 are not font tags.
            static const std::u16string controls[] = {
                u"cmd", u"muf", u"lse", u"re1", u"re2",
                u"wb1", u"wb2", u"wb3", u"wb4", u"wb5",
                u"bi1", u"bi2", u"bi3", u"bi4", u"bi5",
                u"bo1", u"bo2", u"bo3", u"bo4", u"bo5",
                u"bt1", u"bt2", u"bt3", u"bt4", u"bt5",
                u"by1", u"by2", u"by3", u"by4", u"by5",
                u"b1", u"b2", u"b3", u"b4", u"b5",
                u"w1", u"w2", u"w3", u"w4", u"w5",
                u"bc", u"bf", u"ht", u"hy", u"mu", u"se", u"t", u"d"
            };
            bool control = false;
            for (const auto& tag : controls) {
                if (raw.compare(i + 1, tag.size(), tag) != 0) continue;
                const size_t after = i + 1 + tag.size();
                if ((tag == u"t" || tag == u"d") && (after == raw.size() || !digit(raw[after]))) continue;
                i = after;
                while (i < raw.size() && digit(raw[i])) ++i;
                control = true; break;
            }
            if (control) continue;
            const char16_t tag = raw[i + 1];
            if (tag == u'c' && i + 2 < raw.size()) {
                const char16_t value = raw[i + 2];
                if (digit(value)) {
                    int index = value - u'0'; i += 3;
                    if (i < raw.size() && digit(raw[i])) index = index * 10 + raw[i++] - u'0';
                    if (index < 14) style.rgb = palette[index];
                    continue;
                }
                if (std::u16string(u"rgbwk").find(value) != std::u16string::npos) {
                    style.rgb = value == u'r' ? 0xFF0000 : value == u'g' ? 0x00FF00 :
                        value == u'b' ? 0x0000FF : value == u'k' ? 0 : 0xFFFFFF;
                    i += 3; continue;
                }
            }
            // GDI faces recovered at 0x439BE0 and selection at 0x43EF35.
            if (std::u16string(u"mlsiryzw").find(tag) != std::u16string::npos) {
                style.size = tag == u'l' ? 32 : tag == u's' ? 20 : tag == u'i' ? 18 :
                    tag == u'r' ? 12 : tag == u'y' ? 16 : tag == u'z' ? 10 : 22;
                style.wide = tag == u'w'; i += 2; continue;
            }
        }
        if (raw[i] == u'\uff5b') {
            size_t slash = raw.find(u'\uff0f', i + 1), end = raw.find(u'\uff5d', i + 1);
            if (slash != std::u16string::npos && end != std::u16string::npos && slash < end) {
                auto body = raw.substr(slash + 1, end - slash - 1);
                out.ruby.push_back({out.text.size(), body.size(), raw.substr(i + 1, slash - i - 1)});
                for (auto ch : body) append(ch);
                i = end + 1; continue;
            }
        }
        append(raw[i++]);
    }
    return out;
}

}  // namespace

bool scene_internal::dcpc_history_has_text(const std::string& line) {
    const auto text = display_text(line, 22, false, false, true).text;
    return text.find_first_not_of(u" \t\r\n\u00A0\u3000") != std::u16string::npos;
}

namespace {

int cell_width(char16_t ch, int size) {
    return ch < 0x100 || ch == u'\u3000' || (ch >= 0xFF61 && ch <= 0xFF9F) ? size / 2 : size;
}
int text_width(const std::u16string& text, int size) {
    int width = 0;
    for (auto ch : text) width += cell_width(ch, size);
    return width;
}
bool dc2ty_choice_text(std::u16string* text) {
    std::u16string normalized;
    bool space = false, latin = false;
    for (char16_t ch : *text) {
        if ((ch >= 0x3040 && ch <= 0x30FA) || (ch >= 0x3400 && ch <= 0x9FFF) ||
            (ch >= 0xFF66 && ch <= 0xFF9F)) return false;
        if (ch >= 0xFF01 && ch <= 0xFF5E) ch -= 0xFEE0;
        if (ch == u' ' || ch == u'\t' || ch == u'\r' || ch == u'\n' || ch == 0x3000 || ch == 0xA0) {
            space = !normalized.empty();
            continue;
        }
        if (ch < 0x20) return false;
        latin |= (ch >= u'A' && ch <= u'Z') || (ch >= u'a' && ch <= u'z');
        if (space) normalized.push_back(u' ');
        normalized.push_back(ch);
        space = false;
    }
    if (!latin || normalized.size() < 2 || normalized.front() != u'\u25CB') return false;
    if (normalized[1] != u' ') normalized.insert(1, 1, u' ');
    *text = std::move(normalized);
    return true;
}
Image dc2ty_choice_label(const FontRenderer& font, const std::u16string& text, int max_width, int max_height) {
    if (max_width <= 0 || max_height <= 0) return {};
    // Match the translation patch's cropped bitmap placement while using the selected face.
    for (int size = 28; size >= 18; --size) {
        const int advance = font.text_width(text, float(size));
        if (advance <= 0 || advance > 8192 || (advance > max_width && size > 18)) continue;
        Image canvas;
        canvas.w = advance + 16; canvas.h = 64;
        canvas.rgba.assign(size_t(canvas.w) * canvas.h * 4, 0);
        font.rasterize_line(text, 8, 40, &canvas.rgba, canvas.w, canvas.h, float(size),
                            0xFFFFFF, false, 0, false, 0, 0, 1, false);
        int left = canvas.w, top = canvas.h, right = -1, bottom = -1;
        for (int y = 0; y < canvas.h; ++y) for (int x = 0; x < canvas.w; ++x) {
            if (!canvas.rgba[(size_t(y) * canvas.w + x) * 4 + 3]) continue;
            left = std::min(left, x); right = std::max(right, x);
            top = std::min(top, y); bottom = std::max(bottom, y);
        }
        const int width = right - left + 1, height = bottom - top + 1;
        if (width <= 0 || height <= 0 || height > max_height) continue;
        Image label;
        label.w = std::min(width, max_width); label.h = height;
        label.rgba.assign(size_t(label.w) * label.h * 4, 255);
        for (int y = 0; y < height; ++y) for (int x = 0; x < label.w; ++x) {
            const int begin = x * width / label.w, end = (x + 1) * width / label.w;
            int alpha = 0;
            for (int sx = begin; sx < end; ++sx)
                alpha += canvas.rgba[(size_t(top + y) * canvas.w + left + sx) * 4 + 3];
            label.rgba[(size_t(y) * label.w + x) * 4 + 3] = uint8_t((alpha + (end - begin) / 2) / (end - begin));
        }
        return label;
    }
    return {};
}
}

std::u16string SceneRunner::visible_text() const {
    const bool translated = (mes_.dialect == dc4::MesDialect::ClassicDM || dc4::is_dc3_version(mes_.version)) &&
                            dc2dm_latin_text(sjis_to_utf16(current_line_));
    return display_text(current_line_, layout_.font_size, translated, is_dalsegno_profile_,
                        dc4::is_dc1_dialect(mes_.dialect)).text;
}
size_t SceneRunner::visible_text_length() const {
    auto text = visible_text();
    return size_t(std::count_if(text.begin(), text.end(), [](char16_t ch) { return ch != u'\n'; }));
}

void SceneRunner::draw_text_line(const std::string& sjis, int reveal) {
    const bool dm_latin = dc2dm_ui_ && dc2dm_latin_text(sjis_to_utf16(sjis));
    const bool dc3_latin = is_dc3_profile_ && dc2dm_latin_text(sjis_to_utf16(sjis));
    const bool dcpc_latin = dcpc_ui_ && is_latin();
    // D.C.P.C.'s translation packs use up to 49 visible halfwidth characters per row.
    const int wrap_width = dcpc_latin ? 49 * 14 : layout_.text_w;
    const bool dm_style = dc2dm_ui_ || is_dc3_profile_;
    const bool dm_proportional = dm_style && textbox_font_->is_pretendard_jp_bold();
    const bool dm_fixed_grid = dm_style && !dm_proportional;
    const bool fixed_grid = dcpc_ui_ || dm_fixed_grid;
    const int tracking = dm_fixed_grid ? -1 : 0;
    const auto parsed = display_text(sjis, layout_.font_size, dm_latin || dc3_latin, is_dalsegno_profile_, dcpc_ui_);
    const Image* inline_dash = is_dalsegno_profile_ ? &ds_inline_bar_ : nullptr;
    const Image* inline_note = is_dalsegno_profile_ ? &ds_inline_note_ : nullptr;
    int line_spacing = (dm_latin && !dialogue_font_size_custom_) ? 24 : layout_.line_spacing;
    const int text_baseline = layout_.text_baseline;
    const int text_bottom = layout_.bg_y + layout_.bg_h - 8;
    struct Line { size_t start = 0, end = 0; int width = 0; };
    std::vector<Line> lines;
    auto advance_at = [&](size_t i) {
        const auto& style = parsed.styles[i];
        return textbox_font_->glyph_advance(parsed.text[i], float(style.size), style.wide, fixed_grid, tracking, inline_dash, inline_note);
    };

    auto is_cjk = [](char16_t ch) {
        return (ch >= 0x2E80 && ch <= 0x9FFF) ||
               (ch >= 0x3040 && ch <= 0x309F) ||
               (ch >= 0x30A0 && ch <= 0x30FF) ||
               (ch >= 0xFF00 && ch <= 0xFFEF) ||
               (ch >= 0xAC00 && ch <= 0xD7AF);
    };
    auto is_space = [](char16_t ch) {
        return ch == u' ' || ch == u'\t' || ch == u'\u3000';
    };
    auto is_opening_punctuation = [](char16_t ch) {
        switch (ch) {
        case u'(': case u'[': case u'{': case u'\u2018': case u'\u201c':
        case u'\u2329': case u'\u3008': case u'\u300a': case u'\u300c': case u'\u300e':
        case u'\u3010': case u'\u3014': case u'\u3016': case u'\u3018': case u'\u301a':
        case u'\uff08': case u'\uff3b': case u'\uff5b': case u'\uff5f': case u'\uff62':
            return true;
        default: return false;
        }
    };

    const size_t total = parsed.text.size();
    size_t i = 0;
    while (i < total) {
        if (parsed.text[i] == u'\n') {
            lines.push_back({i, i, 0});
            ++i;
            continue;
        }
        size_t line_start = i;
        size_t last_break = size_t(-1);
        int cur_w = 0;
        size_t cur_i = i;
        while (cur_i < total && parsed.text[cur_i] != u'\n') {
            char16_t ch = parsed.text[cur_i];
            int adv = advance_at(cur_i);
            if (cur_w + adv > wrap_width && cur_i > line_start) {
                if (dcpc_latin && (ch == u' ' || ch == u'\t')) {
                    const size_t end = std::min(parsed.text.find_first_not_of(u" \t", cur_i), total);
                    if (end == total || parsed.text[end] == u'\n') {
                        cur_i = end;
                        break;
                    }
                }
                size_t split = last_break != size_t(-1) && last_break > line_start ? last_break : cur_i;
                while (split > line_start && is_opening_punctuation(parsed.text[split - 1])) --split;
                if (split > line_start) {
                    cur_i = split;
                    break;
                }
            }
            cur_w += adv;
            if (is_space(ch)) {
                size_t next = cur_i + 1;
                while (next < total && is_space(parsed.text[next])) ++next;
                last_break = next;
            } else if ((is_cjk(ch) && !is_opening_punctuation(ch)) || ch == u'-' || ch == u'/' || ch == u'\\') {
                last_break = cur_i + 1;
            }
            ++cur_i;
        }
        size_t width_end = cur_i;
        if (dcpc_latin) {
            while (width_end > line_start && is_space(parsed.text[width_end - 1])) --width_end;
        }
        int line_w = 0;
        for (size_t k = line_start; k < width_end; ++k) line_w += advance_at(k);
        lines.push_back({line_start, cur_i, line_w});

        i = cur_i;
        if (i < total && parsed.text[i] == u'\n') {
            ++i;
        }
    }
    if (lines.empty()) lines.push_back({0, 0, 0});
    const int dcpc_descender = layout_.font_size / 3;
    int effective_baseline = text_baseline;
    if (dcpc_latin && lines.size() > size_t(layout_.max_lines)) {
        const int height = text_bottom - text_baseline - dcpc_descender;
        line_spacing = std::clamp(height / int(lines.size() - 1), layout_.font_size + 2, line_spacing);
    }
    if (is_dc3_profile_ && lines.size() >= 4) {
        if (speaker_.empty()) {
            const int lift = lines.size() >= 5 ? 20 : 10;
            effective_baseline = std::max(layout_.bg_y + 38, text_baseline - lift);
        } else if (lines.size() >= 5) {
            effective_baseline = std::max(layout_.name_baseline + 28, text_baseline - 4);
        }
        const int dc3_descender = std::max(6, layout_.font_size / 3);
        const int span = text_bottom - effective_baseline - dc3_descender - 2;
        if (span > 0) {
            const int min_pitch = layout_.font_size + (lines.size() >= 5 ? 1 : 2);
            line_spacing = std::clamp(span / int(lines.size() - 1), min_pitch, line_spacing);
        }
    }
    std::vector<int> line_offsets(lines.size());
    int text_top = 34;
    const int dc3_descender = std::max(6, layout_.font_size / 3);
    int text_height = is_dc3_profile_
        ? (text_top + line_spacing * int(lines.size() - 1) + dc3_descender + 2)
        : (line_spacing * int(lines.size()) + 20);
    int previous_bottom = 0;
    for (size_t n = 0; n < lines.size(); ++n) {
        line_offsets[n] = int(n) * line_spacing;
        if (!dm_proportional) continue;
        const auto& line = lines[n];
        int top = 0, bottom = 0;
        for (size_t at = line.start; at < line.end;) {
            const auto style = parsed.styles[at];
            size_t end = at + 1;
            while (end < line.end && parsed.styles[end] == style) ++end;
            const auto bounds = textbox_font_->text_vertical_bounds(parsed.text.substr(at, end - at), float(style.size));
            top = std::min(top, bounds.first);
            bottom = std::max(bottom, bounds.second);
            at = end;
        }
        for (const auto& ruby : parsed.ruby) {
            if (ruby.start < line.start || ruby.start + ruby.count > line.end) continue;
            const auto bounds = textbox_font_->text_vertical_bounds(ruby.reading, 12);
            top = std::min(top, bounds.first - parsed.styles[ruby.start].size);
        }
        // Large script styles and ruby need room for their ink and one-pixel outline.
        if (n > 0) line_offsets[n] = line_offsets[n - 1] + std::max(line_spacing, previous_bottom - top + 2);
        text_top = std::max(text_top, 1 - top - line_offsets[n]);
        text_height = std::max(text_height, text_top + line_offsets[n] + bottom + 2);
        previous_bottom = bottom;
    }
    Image text_img;
    text_img.w = wrap_width + 8;
    text_img.h = text_height;
    text_img.rgba.assign(size_t(text_img.w) * text_img.h * 4, 0);
    int remaining = reveal < 0 ? 1000000 : reveal;
    int last_x = 0, last_y = 0;
    for (size_t line_index = 0; line_index < lines.size(); ++line_index) {
        const auto& line = lines[line_index];
        const size_t shown_end = line.start + std::min(line.end - line.start, size_t(std::max(0, remaining)));
        const int baseline = text_top + line_offsets[line_index];
        int x = 0;
        for (size_t at = line.start; at < shown_end;) {
            const auto style = parsed.styles[at];
            size_t end = at + 1;
            while (end < shown_end && parsed.styles[end] == style) ++end;
            textbox_font_->rasterize_line(parsed.text.substr(at, end - at), 2 + x, baseline,
                &text_img.rgba, text_img.w, text_img.h, float(style.size), style.rgb, style.wide,
                0, fixed_grid, tracking, (dm_latin || dc3_latin) && !dm_proportional ? style.size * 15.0f / 19.0f : 0,
                1, true, inline_dash, inline_note);
            for (; at < end; ++at) x += advance_at(at);
        }
        for (const auto& ruby : parsed.ruby) {
            if (ruby.start < line.start || ruby.start + ruby.count > shown_end) continue;
            int rx = 0, rw = 0;
            for (size_t at = line.start; at < ruby.start; ++at) rx += advance_at(at);
            for (size_t at = ruby.start; at < ruby.start + ruby.count; ++at) rw += advance_at(at);
            const int reading_width = textbox_font_->text_width(ruby.reading, 12);
            const auto style = parsed.styles[ruby.start];
            textbox_font_->rasterize_line(ruby.reading, 2 + rx + (rw - reading_width) / 2,
                baseline - style.size, &text_img.rgba, text_img.w, text_img.h, 12, style.rgb);
        }
        if (shown_end > line.start) { last_x = x; last_y = line_offsets[line_index]; }
        remaining -= int(shown_end - line.start);
    }
    int y = effective_baseline - text_top;
    const bool ds_multiline = is_dalsegno_profile_ && lines.size() >= 3;
    if (ds_multiline) {
        const int first_baseline_min = layout_.name_baseline + line_spacing;
        y = std::min(y, std::max(first_baseline_min - text_top, text_bottom - text_img.h));
    }
    const bool narrow_viewport = dc2pc_ui_ || dcpc_ui_;
    const bool dc3 = dc4::is_dc3_version(mes_.version);
    const float scale = narrow_viewport ? 1.2f : (dc2dm_ui_ || dc3) ? 1.25f : 1.0f;
    const int available_height = text_bottom - y;
    float fit = (dm_proportional || is_dc3_profile_ || ds_multiline || (dc2pc_ui_ && dialogue_font_size_custom_)) &&
                text_img.h > available_height && available_height > 0 ?
        float(available_height) / text_img.h : 1.0f;
    if (dcpc_latin) {
        using dc4ui::dcpc_canvas::frame_x;
        using dc4ui::dcpc_canvas::frame_y;
        using dc4ui::dcpc_canvas::native_x;
        const auto dialogue_right = [&](int row_bottom) {
            int right = row_bottom > kDcpcWaitMarker.dst_y ? kDcpcWaitMarker.dst_x : layout_.bg_x + layout_.bg_w;
            for (const auto& button : buttons_) {
                if (button.y >= ui_bar_top_ && button.y < frame_y(row_bottom) && button.x > frame_x(layout_.text_x))
                    right = std::min(right, native_x(button.x));
            }
            return right;
        };
        fit = std::min(1.0f, float(text_bottom - text_baseline) / (line_offsets.back() + dcpc_descender));
        for (size_t n = 0; n < lines.size(); ++n) {
            const int bottom = text_baseline + int(std::ceil((line_offsets[n] + dcpc_descender) * fit));
            const int width = dialogue_right(bottom) - layout_.text_x;
            fit = std::min(fit, float(width) / (lines[n].width + 3));
        }
    }
    const float x = layout_.text_x - (dcpc_latin ? 2 * fit : 2);
    const float fitted_y = dcpc_latin ? text_baseline - text_top * fit : float(y);
    blit(&frame_, kScreenW, kScreenH, (narrow_viewport ? 160 : 0) + int(std::lround(x * scale)),
         int(std::lround(fitted_y * scale)), text_img, scale * fit, 255);
    if (!dcpc_ui_ && wait_marker_ && (reveal < 0 || size_t(reveal) >= visible_text_length())) {
        const bool dsif = dc4::is_dalsegno_if_version(mes_.version);
        const bool ds = dc4::is_dalsegno_version(mes_.version);
        UiChip gear{layout_.text_x - 2 + int(std::lround((last_x + 4) * fit)),
            y + int(std::lround((text_top + last_y) * fit)) - ((dc2dm_ui_ || dc3) ? 14 : 23),
            layout_.gear_x + (ds ? 0 : (dc2dm_ui_ || dc3) ? (wait_frame_ % 6) * 24 : (wait_frame_ % 4) * 33), layout_.gear_y,
            layout_.gear_w, layout_.gear_h, dc3 ? dc3_meswin_sheet() : dsif ? 29 : ds ? 26 : dc2dm_ui_ ? 21 : 37, true};
        blit_chip(gear, 255);
    }
}

static int dalsegno_choice_top(int count) {
    // Matches dsif/start.mes (5 choices -> y=64) and ds/start.mes (4 choices -> y=108).
    return count >= 5 ? 64 : (562 - (count * 90 - 14)) / 2;
}

int SceneRunner::choice_at(int x, int y) const {
    if (sidebar_visible_ || !waiting_for_choice()) return -1;
    const int count = int(vm_.choices().size());
    if (count <= 0) return -1;
    if (dc2pc_ui_ || dc2dm_ui_ || dcpc_ui_) {
        for (int i = 0; i < count; ++i) {
            const auto b = classic_choice_button(size_t(i));
            if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) return i;
        }
        return -1;
    }
    if (is_dc3_profile_ || dc4::is_dc3_version(mes_.version)) {
        const bool pp = is_dc3pp_profile_ || dc4::is_dc3pp_version(mes_.version);
        const int pitch = pp ? 60 : 64;
        const int top = (pp ? 214 : 240) - count * (pitch / 2);
        const int nx = pp ? 256 : 224;
        for (int i = 0; i < count; ++i) {
            const int bx = int(std::lround(nx * 1.25));
            const int by = int(std::lround((top + i * pitch) * 1.25));
            const int bw = int(std::lround(612 * 1.25));
            const int bh = int(std::lround(pitch * 1.25));
            if (x >= bx && x < bx + bw && y >= by && y < by + bh) return i;
        }
        return -1;
    }
    if (is_dalsegno_profile_ || dc4::is_dalsegno_version(mes_.version)) {
        const int top = dalsegno_choice_top(count);
        for (int i = 0; i < count; ++i) {
            const int by = top + i * 90;
            if (x >= 352 && x < 352 + 576 && y >= by && y < by + 76) return i;
        }
        return -1;
    }
    const int area_h = message_visible_ ? 480 : kScreenH;
    const int top = (area_h - count * 74) / 2;
    for (int i = 0; i < count; ++i) {
        if (x >= 260 && x < 1020 && y >= top + i * 74 - 4 && y < top + i * 74 + 72) return i;
    }
    return -1;
}

UiButton SceneRunner::classic_choice_button(size_t index) const {
    if (index < dc2pc_choices_.size()) {
        auto button = dc2pc_choices_[index].button;
        if (dc2dm_ui_) button.y += int(std::lround((240 - int(vm_.choices().size()) * 30 - 64) * 1.25));
        return button;
    }
    if (dc2dm_ui_) {
        UiButton b;
        b.x = 320; b.y = int(std::lround((240 - int(vm_.choices().size()) * 30) * 1.25)) + int(index) * 75;
        b.w = 765; b.h = 75;
        return b;
    }
    // The default start.mes templates use native (136,200), 480x40,
    // with a 56px pitch. Keep that layout if a UI script is unavailable.
    UiButton b;
    b.x = 323; b.y = int(std::lround((200 + index * 56) * 1.2));
    b.w = dcpc_ui_ ? 624 : 576; b.h = 48;
    return b;
}

void SceneRunner::draw_classic_choices() {
    const auto& choices = vm_.choices();
    const bool dc2ty = mes_.version == 0x5F69;
    const bool dc2fl = mes_.version == 0x9C69;
    const bool dc2sc = mes_.version == 0x3B69;
    const int offset_y = dc2dm_ui_ ? 240 - int(choices.size()) * 30 - 64 : 0;
    for (size_t i = 0; i < choices.size(); ++i) {
        const auto b = classic_choice_button(i);
        const bool hover = choice_at(pointer_x_, pointer_y_) == int(i);
        const bool has_pressed_state = dcpc_ui_ || dc2dm_ui_ || dc2ty || dc2fl || dc2sc;
        const int state = hover ? (has_pressed_state && pointer_down_ ? 2 : 1) : 0;
        const ChoiceUi* ui = i < dc2pc_choices_.size() ? &dc2pc_choices_[i] : nullptr;
        if (ui && !ui->state[state].empty()) {
            for (size_t n = 0; n < ui->state[state].size(); ++n) {
                auto chip = ui->state[state][n];
                chip.dst_y += offset_y;
                blit_chip(chip, n == 0 ? 128 : 255);
            }
        } else if (dc2dm_ui_) {
            const int y = 64 + offset_y + int(i) * 60;
            blit_chip(UiChip{256, y, 0, 836 + state * 60, 612, state == 2 ? 55 : 60, 21, true}, 128);
            blit_chip(UiChip{256, y, 0, 656 + state * 60, 612, 60, 21, true}, 255);
        } else if (dcpc_ui_) {
            const int y = 200 + int(i) * 56;
            blit_chip(UiChip{136, y, 96, 224, 520, 40, 37, true}, 128);
            if (state == 1) blit_chip(UiChip{136, y, 96, 272, 520, 40, 37, true}, 255);
        } else {
            const int y = 200 + int(i) * 56;
            blit_chip(UiChip{136, y, 0, 378, 480, 40, 37, true}, 128);
            if (state == 1) blit_chip(UiChip{136, y, 0, 458, 480, 40, 37, true}, 255);
        }
        if (!font_) continue;
        const std::string raw_choice = dcpc_ui_ ? expand_dcpc_given_name(choices[i].text) : choices[i].text;
        const bool dm_latin = dc2dm_ui_ && dc2dm_latin_text(sjis_to_utf16(raw_choice));
        auto text = display_text(raw_choice, 22, dm_latin).text;
        for (char16_t& ch : text) if (ch == u'\n' || ch == u'\r') ch = u' ';
        if (dc4::is_latin()) std::replace(text.begin(), text.end(), u'\u3000', u' ');
        if (mes_.dialect == dc4::MesDialect::DCWS) {
            // Keep White Season's added marker out of the VM caption and saves.
            const auto first = text.find_first_not_of(u" \t\r\n\u00A0\u3000");
            if (first != std::u16string::npos && text[first] != u'\u25CB') text.insert(first, u"\u25CB ");
        }
        if ((dc2ty || dc2fl || dc2sc) && dc2ty_choice_text(&text)) {
            const int panel_width = int(std::lround(b.w / 1.2)), panel_height = int(std::lround(b.h / 1.2));
            auto label = dc2ty_choice_label(*font_, text, panel_width - 25, std::min(28, panel_height - 9));
            if (label.valid()) {
                const int x = int(std::lround((b.x - 160) / 1.2)) + 12;
                const int y = int(std::lround(b.y / 1.2)) + (panel_height - label.h) / 2;
                Image shadow = label;
                for (size_t at = 0; at < shadow.rgba.size(); at += 4)
                    shadow.rgba[at] = shadow.rgba[at + 1] = shadow.rgba[at + 2] = 0;
                blit(&frame_, kScreenW, kScreenH, 160 + int(std::lround((x + 1) * 1.2)),
                     int(std::lround((y + 1) * 1.2)), shadow, 1.2f, 255);
                blit(&frame_, kScreenW, kScreenH, 160 + int(std::lround(x * 1.2)),
                     int(std::lround(y * 1.2)), label, 1.2f, 255);
                continue;
            }
        }
        const int text_x = ui && ui->text_x ? ui->text_x : dc2dm_ui_ ? 312 : dcpc_ui_ ? 152 : 182;
        const int text_y = (ui && ui->text_y ? ui->text_y : dc2dm_ui_ ? 80 + int(i) * 60 : 204 + int(i) * 56) + offset_y;
        const double scale = dc2dm_ui_ ? 1.25 : 1.2;
        const int panel_left = dc2dm_ui_ ? 256 : int(std::lround((b.x - 160) / scale));
        const int width = std::max(1, int(std::lround(b.w / scale)) - std::max(0, text_x - panel_left) - 8);
        int size = dc2dm_ui_ || dcpc_ui_ ? 22 : 28;
        const bool dm_proportional = dc2dm_ui_ && font_->is_pretendard_jp_bold();
        const bool fixed_grid = dc2dm_ui_ && !dm_proportional;
        const int tracking = fixed_grid ? -1 : 0;
        while (size > 10 && (dc2dm_ui_ ? font_->text_width(text, float(size), false, fixed_grid, tracking) : text_width(text, size)) > width) --size;
        Image label;
        label.w = width; label.h = 40;
        label.rgba.assign(size_t(label.w) * label.h * 4, 0);
        // Retain the translation DLL's grid and glyph shrink for the original font.
        int baseline = dm_latin ? std::min(size, 15) : dc2dm_ui_ || dcpc_ui_ ? size : 28;
        if (dm_proportional) {
            const auto bounds = font_->text_vertical_bounds(text, float(size));
            baseline = int(std::lround((b.y + b.h / 2.0) / scale)) - text_y -
                (bounds.first + bounds.second) / 2;
        }
        font_->rasterize_line(text, 0, baseline, &label.rgba, label.w, label.h,
                             float(size), 0xFFFFFF, false, 0x000000, fixed_grid, tracking,
                             dm_latin && !dm_proportional ? size * 15.0f / 19.0f : 0);
        blit(&frame_, kScreenW, kScreenH, (dc2dm_ui_ ? 0 : 160) + int(std::lround(text_x * scale)),
             int(std::lround(text_y * scale)), label, float(scale), 255);
    }
}

void SceneRunner::draw_dalsegno_choices() {
    const auto& choices = vm_.choices();
    const int count = int(choices.size());
    if (count <= 0) return;

    const bool dsif = is_dalsegno_if_profile_ || dc4::is_dalsegno_if_version(mes_.version);
    const int sheet = dsif ? 29 : 26;
    if (sheets_.find(sheet) == sheets_.end()) {
        if (!meswin_.valid()) load_grp_crx("SYSTEM/MESWIN.CRX", &meswin_, nullptr);
        if (meswin_.valid()) sheets_[sheet] = meswin_;
    }
    auto it = sheets_.find(sheet);
    const bool has_chip = it != sheets_.end() && it->second.valid() &&
                          it->second.w >= 1152 && it->second.h >= 544;

    const int top = dalsegno_choice_top(count);
    constexpr int bx = 352, bw = 576, bh = 76, pitch = 90;
    for (size_t i = 0; i < choices.size(); ++i) {
        const int by = top + int(i) * pitch;
        const bool hover = choice_at(pointer_x_, pointer_y_) == int(i);
        if (has_chip) {
            blit_chip(UiChip{bx, by, hover ? 576 : 0, 468, bw, bh, sheet, true}, 255);
        } else {
            for (int dy = 0; dy < bh; ++dy) {
                const int py = by + dy;
                if (py < 0 || py >= kScreenH) continue;
                for (int dx = 0; dx < bw; ++dx) {
                    const int px = bx + dx;
                    if (px < 0 || px >= kScreenW) continue;
                    const bool border = dx < 2 || dx >= bw - 2 || dy < 2 || dy >= bh - 2;
                    uint8_t* d = &frame_[(size_t(py) * kScreenW + px) * 4];
                    const int r = hover ? (border ? 255 : 190) : (border ? 170 : 35);
                    const int g = hover ? (border ? 210 : 75) : (border ? 215 : 85);
                    const int b = hover ? (border ? 240 : 180) : (border ? 255 : 175);
                    const int a = border ? 240 : 196;
                    d[0] = uint8_t((r * a + d[0] * (255 - a)) / 255);
                    d[1] = uint8_t((g * a + d[1] * (255 - a)) / 255);
                    d[2] = uint8_t((b * a + d[2] * (255 - a)) / 255);
                    d[3] = 255;
                }
            }
        }
        if (!font_) continue;
        std::u16string text = display_text(dalsegno_text(choices[i].text), 24, false, true).text;
        for (char16_t& ch : text) if (ch == u'\n' || ch == u'\r') ch = u' ';
        if (dc4::is_latin()) {
            while (!text.empty() && text.front() == u' ') text.erase(text.begin());
            while (!text.empty() && text.back() == u' ') text.pop_back();
        }
        const int max_w = bw - 32;
        int font_size = 24;
        while (font_size > 14 && text_width(text, font_size) > max_w) --font_size;
        Image label;
        label.w = bw;
        label.h = bh;
        label.rgba.assign(size_t(label.w) * label.h * 4, 0);
        const int baseline = (bh + font_size) / 2 - 2;
        font_->rasterize_line(text, 16, baseline, &label.rgba, label.w, label.h,
                              float(font_size), 0xFFFFFF, false, 0x000000);
        blit(&frame_, kScreenW, kScreenH, bx, by, label, 1.0f, 255);
    }
}

void SceneRunner::draw_dc3_choices() {
    const auto& choices = vm_.choices();
    const int count = int(choices.size());
    if (count <= 0) return;
    const int sheet = dc3_meswin_sheet();
    if (sheets_.find(sheet) == sheets_.end()) {
        if (!meswin_.valid()) load_grp_crx("SYSTEM/MESWIN.CRX", &meswin_, nullptr);
        if (meswin_.valid()) sheets_[sheet] = meswin_;
    }
    const bool pp = is_dc3pp_profile_ || dc4::is_dc3pp_version(mes_.version);
    const int pitch = pp ? 60 : 64;
    const int top = (pp ? 214 : 240) - count * (pitch / 2);
    const int pp_bg_alpha = (std::clamp(variable(99, 11), 0, 14) * 255 + 7) / 14;
    for (size_t i = 0; i < choices.size(); ++i) {
        const int ny = top + int(i) * pitch;
        const bool hover = choice_at(pointer_x_, pointer_y_) == int(i);
        if (pp) {
            const int state = hover ? (pointer_down_ ? 2 : 1) : 0;
            const int bg_sy = state == 0 ? 836 : state == 1 ? 896 : 956;
            blit_chip(UiChip{256, ny, 0, bg_sy, 612, state == 2 ? 55 : 60, sheet, true}, pp_bg_alpha);
            blit_chip(UiChip{256, ny, 0, 656 + state * 60, 612, 60, sheet, true}, 255);
        } else {
            blit_chip(UiChip{236, ny, hover ? 618 : 0, 383, 617, 63, sheet, true}, 160);
            blit_chip(UiChip{224, ny, 432, hover ? 316 : 252, 617, 63, sheet, true}, 255);
        }
        if (!font_) continue;
        const bool dc3_latin = dc2dm_latin_text(sjis_to_utf16(choices[i].text));
        std::u16string text = display_text(choices[i].text, 22, dc3_latin, false).text;
        for (char16_t& ch : text) if (ch == u'\n' || ch == u'\r') ch = u' ';
        if (pp) {
            const int max_w = 675;
            int font_size = 25;
            while (font_size > 15 && font_->text_width(text, float(font_size), false, false) > max_w) --font_size;
            const int text_x = int(std::lround(312 * 1.25f));
            const int baseline = int(std::lround((ny + 36) * 1.25f));
            font_->rasterize_line(text, text_x, baseline, &frame_, kScreenW, kScreenH,
                                  float(font_size), 0xFFFFFF, false, 0x000000);
        } else {
            const int max_w = 675;
            int font_size = 24;
            while (font_size > 15 && font_->text_width(text, float(font_size), false, false) > max_w) --font_size;
            const int text_x = int(std::lround(284 * 1.25f));
            const int baseline = int(std::lround((ny + 38) * 1.25f));
            font_->rasterize_line(text, text_x, baseline, &frame_, kScreenW, kScreenH,
                                  float(font_size), 0xFFFFFF, false, 0x000000);
        }
    }
}

void SceneRunner::draw_choices() {
    const auto& choices = vm_.choices();
    const int count = int(choices.size());
    if (count <= 0) return;
    if (dc2pc_ui_ || dc2dm_ui_ || dcpc_ui_) { draw_classic_choices(); return; }
    if (is_dc3_profile_ || dc4::is_dc3_version(mes_.version)) {
        draw_dc3_choices();
        return;
    }
    if (is_dalsegno_profile_ || dc4::is_dalsegno_version(mes_.version)) {
        draw_dalsegno_choices();
        return;
    }
    const int area_h = message_visible_ ? 480 : kScreenH;
    const int top = (area_h - count * 74) / 2;

    if (sheets_.find(37) == sheets_.end() && meswin_.valid()) {
        sheets_[37] = meswin_;
    }

    for (size_t i = 0; i < choices.size(); ++i) {
        const bool hover = choice_at(pointer_x_, pointer_y_) == int(i);
        const int bx = 312, by = top + int(i) * 74, bw = 638, bh = 68;

        // Try blitting the button chip from sheet 37 (MESWIN)
        bool drawn_chip = false;
        auto it = sheets_.find(37);
        if (it != sheets_.end() && it->second.valid()) {
            UiChip chip{bx, by, 312, hover ? 245 : 171, bw, bh, 37, true};
            blit_chip(chip, 255);
            drawn_chip = true;
        }

        // Draw fallback styled button box if sheet 37 was not available
        if (!drawn_chip) {
            for (int dy = 0; dy < bh; ++dy) {
                int py = by + dy;
                if (py < 0 || py >= kScreenH) continue;
                for (int dx = 0; dx < bw; ++dx) {
                    int px = bx + dx;
                    if (px < 0 || px >= kScreenW) continue;
                    bool border = (dx < 2 || dx >= bw - 2 || dy < 2 || dy >= bh - 2);
                    uint8_t* d = &frame_[(size_t(py) * kScreenW + px) * 4];
                    int r = hover ? (border ? 255 : 45) : (border ? 180 : 25);
                    int g = hover ? (border ? 220 : 50) : (border ? 200 : 30);
                    int b = hover ? (border ? 120 : 75) : (border ? 240 : 55);
                    int a = border ? 240 : 200;
                    for (int c = 0; c < 3; ++c) {
                        int comp = (c == 0 ? r : c == 1 ? g : b);
                        d[c] = uint8_t((comp * a + d[c] * (255 - a)) / 255);
                    }
                    d[3] = 255;
                }
            }
        }

        if (font_) {
            const auto text = display_text(dalsegno_text(choices[i].text)).text;
            const int font_size = dc4::is_latin() ? 20 : 22;
            Image label;
            label.w = bw; label.h = bh; label.rgba.assign(size_t(label.w) * label.h * 4, 0);
            const int tw = text_width(text, font_size);
            font_->rasterize_line(text, std::max(8, (label.w - tw) / 2),
                43, &label.rgba, label.w, label.h, float(font_size),
                hover ? 0xFFEE88 : 0xFFFFFF, false, 0x000000);
            blit(&frame_, kScreenW, kScreenH, bx, by, label, 1.0f, 255);
        }
    }
}

const UiButton* SceneRunner::dc2pc_button_at(int x, int y) const {
    for (const auto& button : dc2pc_scene_buttons_)
        if (!button.action.empty() && x >= button.x && x < button.x + button.w &&
                y >= button.y && y < button.y + button.h) return &button;
    return nullptr;
}

void SceneRunner::play_dcpc_button_voice(int x, int y) {
    if (!dc4::is_dc1_dialect(mes_.dialect) || !dc2pc_button_wait_ || sidebar_visible_) return;
    const auto* button = dc2pc_button_at(x, y);
    if (button && !button->system_voice.empty()) scene_audio_.play_system_voice(button->system_voice);
}

const std::string* SceneRunner::hit_test(int x, int y) const {
    if (dcpc_gallery_active_) return nullptr;
    if (script_wait_pending_ && script_wait_ms_ == kDc2dmVoiceWait) return nullptr;
    if (is_dalsegno_profile_ || is_dc3_profile_) {
        if (ds_break_.active()) return nullptr;
        if (is_dc3pp_profile_ && (dc2dm_transition_.active || (dc2dm_transition_.black && current_line_.empty()) || ds_quit_requested_))
            return nullptr;
        if (dalsegno_gallery_active()) {
            static const std::string next = ":dscgnext";
            return &next;
        }
        if (ds_name_pending_ && ds_name_confirming_) {
            static const std::string yes = ":nameyes", no = ":nameno";
            if (y >= 348 && y < 412) {
                if (x >= 480 && x < 600) return &yes;
                if (x >= 666 && x < 786) return &no;
            }
            return nullptr;
        }
        if ((dalsegno_dialogue_controls() || !current_line_.empty()) &&
                !ds_name_pending_ && !sidebar_visible_ && ds_modal_buttons_.empty()) {
            if (current_line_.empty() || !message_visible_ || script_wait_pending_ ||
                effect_pck_.active || !pending_movie_.empty()) return nullptr;
            if (!taskbar_visible_) {
                if (x >= open_button_.x && x < open_button_.x + open_button_.w &&
                    y >= open_button_.y && y < open_button_.y + open_button_.h)
                    return &open_button_.action;
                return nullptr;
            }
        }
        if (!ds_modal_buttons_.empty() && ds_modal_has_checkbox_ &&
                x >= ds_modal_checkbox_.x && x < ds_modal_checkbox_.x + ds_modal_checkbox_.w &&
                y >= ds_modal_checkbox_.y && y < ds_modal_checkbox_.y + ds_modal_checkbox_.h) {
            return &ds_modal_checkbox_.action;
        }
        const auto& controls = ds_name_pending_ ? ds_name_buttons_ : sidebar_visible_ ? sidebar_buttons_ :
            ds_modal_buttons_.empty() ? buttons_ : ds_modal_buttons_;
        for (const auto& b : controls) {
            if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h && !b.action.empty()) {
                static const std::string disabled = ":disabled";
                if (replay_action_disabled(b.action)) return &disabled;
                return &b.action;
            }
        }
        return nullptr;
    }
    if (sidebar_visible_) {
        for (const auto& b : sidebar_buttons_)
            if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h)
                return &b.action;
        return nullptr;
    }
    if (vm_.waiting_for_choice()) {
        const bool allow_choice_toolbar = is_dc4_or_dc4ph_ || mes_.version == 0xAAB6 || mes_.version == 0xABB6;
        if (!allow_choice_toolbar || choice_at(x, y) >= 0) return nullptr;
    }
    if (dc2pc_button_wait_) {
        const auto* button = dc2pc_button_at(x, y);
        return button ? &button->action : nullptr;
    }
    if (dcpc_ui_ && !dcpc_dialogue_available()) return nullptr;
    if (dc2pc_ui_) {
        if (!message_visible_ || script_wait_pending_ || dc2pc_present_pending_ ||
            dc2pc_black_ || dc2pc_transition_active_) return nullptr;
        for (const auto& b : buttons_)
            if ((save_load_allowed() || (b.action != ":qsave" && b.action != ":qload")) &&
                x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h && !b.action.empty())
                return &b.action;
        return nullptr;
    }
    if (!message_visible_ || (dc2dm_ui_ && current_line_.empty())) {
        for (const UiButton& b : buttons_) {
            if (b.y < ui_bar_top_ && x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h && !b.action.empty()) {
                if (replay_action_disabled(b.action)) {
                    static const std::string disabled = ":disabled";
                    return &disabled;
                }
                return &b.action;
            }
        }
        return nullptr;
    }
    if (!taskbar_visible_) {
        if (!open_button_.action.empty()) {
            if ((x >= open_button_.x && x < open_button_.x + open_button_.w &&
                 y >= open_button_.y && y < open_button_.y + open_button_.h) ||
                (!dc2dm_ui_ && x >= 1220 && x <= kScreenW && y >= 685 && y <= kScreenH)) {
                return &open_button_.action;
            }
        } else if (!dc2dm_ui_ && x >= 1220 && x <= kScreenW && y >= 685 && y <= kScreenH) {
            static const std::string s_n = ":n";
            return &s_n;
        }
        return nullptr;
    }
    for (const UiButton& b : buttons_) {
        if (b.y < ui_bar_top_) continue;
        if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h && !b.action.empty()) {
            if (replay_action_disabled(b.action)) {
                // Consume the click; an absent target would advance dialogue.
                static const std::string disabled = ":disabled";
                return &disabled;
            }
            return &b.action;
        }
    }
    if (!dc2dm_ui_ && x >= 1234 && x <= kScreenW && y >= 690 && y <= kScreenH) {
        static const std::string s_n = ":n";
        return &s_n;
    }
    return nullptr;
}

}  // namespace dc4scene
