#include "arisa32/confirm_dialog.h"
#include "arisa32/crm.h"
#include "arisa32/crx.h"
#include "arisa32/resource.h"
#include "arisa32/asset_input.h"
#include "dcpc_menu_canvas.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <limits>
#include <vector>

namespace dc4ui {
namespace {

constexpr int kW = dc4scene::kScreenW;
constexpr int kH = dc4scene::kScreenH;
constexpr int kDcpcButtonOffsetX = 128;
constexpr int kDcpcYesOffset = 48, kDcpcNoOffset = 88;
constexpr int kDcpcButtonW = 144, kDcpcButtonH = 32;

struct DcpcPanelPosition {
    int x, y;
};

constexpr DcpcPanelPosition dcpc_panel_position(ConfirmKind kind) {
    switch (kind) {
    case ConfirmKind::Title: return {296, 136};
    case ConfirmKind::Quit: return {320, 400};
    default: return {296, 320};
    }
}

bool dcpc_button_hit(ConfirmKind kind, int x, int y, int offset_y) {
    const auto [panel_x, panel_y] = dcpc_panel_position(kind);
    const int left = panel_x + kDcpcButtonOffsetX;
    const int top = panel_y + offset_y;
    return x >= dcpc_canvas::frame_x(left) &&
        x < dcpc_canvas::frame_x(left + kDcpcButtonW) &&
        y >= dcpc_canvas::frame_y(top) && y < dcpc_canvas::frame_y(top + kDcpcButtonH);
}

void blend_pixel(uint8_t* dst, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (a == 0) return;
    if (a == 255) {
        dst[0] = r;
        dst[1] = g;
        dst[2] = b;
        dst[3] = 255;
        return;
    }
    const int inv = 255 - a;
    dst[0] = uint8_t((int(r) * a + int(dst[0]) * inv) / 255);
    dst[1] = uint8_t((int(g) * a + int(dst[1]) * inv) / 255);
    dst[2] = uint8_t((int(b) * a + int(dst[2]) * inv) / 255);
    dst[3] = 255;
}

void blit_subimage(const dc4scene::Image& source, int sx, int sy, int width, int height,
                   int dx, int dy, std::vector<uint8_t>* dest) {
    if (source.rgba.empty() || width <= 0 || height <= 0 || !dest) return;
    for (int y = 0; y < height; ++y) {
        const int dest_y = dy + y;
        if (dest_y < 0 || dest_y >= kH) continue;
        const int src_y = sy + y;
        if (src_y < 0 || src_y >= source.h) continue;
        for (int x = 0; x < width; ++x) {
            const int dest_x = dx + x;
            if (dest_x < 0 || dest_x >= kW) continue;
            const int src_x = sx + x;
            if (src_x < 0 || src_x >= source.w) continue;
            const uint8_t* s = source.rgba.data() + (size_t(src_y) * source.w + src_x) * 4;
            uint8_t* d = dest->data() + (size_t(dest_y) * kW + dest_x) * 4;
            blend_pixel(d, s[0], s[1], s[2], s[3]);
        }
    }
}

int char_width(char16_t ch, int size) {
    return ch < 0x100 || (ch >= 0xFF61 && ch <= 0xFF9F) ? size / 2 : size;
}

int text_width(const std::u16string& text, int size) {
    int w = 0;
    for (char16_t ch : text) w += char_width(ch, size);
    return w;
}

void fill_rect(int rx, int ry, int rw, int rh, uint32_t rgb, uint8_t alpha,
               std::vector<uint8_t>* frame) {
    const uint8_t r = uint8_t(rgb >> 16);
    const uint8_t g = uint8_t(rgb >> 8);
    const uint8_t b = uint8_t(rgb);
    const int x0 = std::max(0, rx);
    const int y0 = std::max(0, ry);
    const int x1 = std::min(kW, rx + rw);
    const int y1 = std::min(kH, ry + rh);
    for (int y = y0; y < y1; ++y) {
        uint8_t* row = frame->data() + (size_t(y) * kW + x0) * 4;
        for (int x = x0; x < x1; ++x, row += 4) {
            blend_pixel(row, r, g, b, alpha);
        }
    }
}

void stroke_rect(int rx, int ry, int rw, int rh, int thick, uint32_t rgb, uint8_t alpha,
                 std::vector<uint8_t>* frame) {
    fill_rect(rx, ry, rw, thick, rgb, alpha, frame);
    fill_rect(rx, ry + rh - thick, rw, thick, rgb, alpha, frame);
    fill_rect(rx, ry + thick, thick, rh - 2 * thick, rgb, alpha, frame);
    fill_rect(rx + rw - thick, ry + thick, thick, rh - 2 * thick, rgb, alpha, frame);
}

void draw_text(const dc4scene::FontRenderer& font, const std::u16string& text,
               int x, int top, int size, uint32_t rgb,
               std::vector<uint8_t>* frame, uint32_t outline_rgb = 0) {
    if (text.empty()) return;
    int tw = font.text_width(text, float(size));
    if (tw <= 0) tw = text_width(text, size);
    tw += 32;
    const int th = size + 24;
    dc4scene::Image img;
    img.w = tw;
    img.h = th;
    img.rgba.assign(size_t(tw) * th * 4, 0);
    font.rasterize_line(text, 4, size + 2, &img.rgba, tw, th, float(size), rgb, false, outline_rgb);
    blit_subimage(img, 0, 0, tw, th, x - 4, top - 2, frame);
}

void blit_scaled_rgba(const std::vector<uint8_t>& rgba, int sw, int sh,
                      int dx, int dy, int dw, int dh, std::vector<uint8_t>* dest) {
    if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0 || !dest || rgba.size() != size_t(sw) * sh * 4) return;
    for (int y = 0; y < dh; ++y) {
        const int dest_y = dy + y;
        if (dest_y < 0 || dest_y >= kH) continue;
        const float sy = (y + 0.5f) * float(sh) / float(dh) - 0.5f;
        const int y0 = std::clamp(int(std::floor(sy)), 0, sh - 1);
        const int y1 = std::min(y0 + 1, sh - 1);
        const float wy = std::clamp(sy - y0, 0.0f, 1.0f);
        for (int x = 0; x < dw; ++x) {
            const int dest_x = dx + x;
            if (dest_x < 0 || dest_x >= kW) continue;
            const float sx = (x + 0.5f) * float(sw) / float(dw) - 0.5f;
            const int x0 = std::clamp(int(std::floor(sx)), 0, sw - 1);
            const int x1 = std::min(x0 + 1, sw - 1);
            const float wx = std::clamp(sx - x0, 0.0f, 1.0f);
            const uint8_t* p00 = &rgba[(size_t(y0) * sw + x0) * 4];
            const uint8_t* p10 = &rgba[(size_t(y0) * sw + x1) * 4];
            const uint8_t* p01 = &rgba[(size_t(y1) * sw + x0) * 4];
            const uint8_t* p11 = &rgba[(size_t(y1) * sw + x1) * 4];
            uint8_t* dst = dest->data() + (size_t(dest_y) * kW + dest_x) * 4;
            for (int c = 0; c < 3; ++c) {
                const float top = p00[c] + (p10[c] - p00[c]) * wx;
                const float bot = p01[c] + (p11[c] - p01[c]) * wx;
                dst[c] = uint8_t(std::clamp(int(std::lround(top + (bot - top) * wy)), 0, 255));
            }
            dst[3] = 255;
        }
    }
}

} // namespace

bool ConfirmDialog::load(const std::string& data_dir, std::string* error) {
    close(); loaded_=false; dcpc_=false; chip_={};
    if(error)error->clear();
    const bool dcpc_game = dc4::is_dc1_game(data_dir);
    const std::string dir = data_dir + "/GRP/SYSTEM";
    dc2pc_ = dc4::asset_exists(dir + "/common_load_chip00.crx");
    const bool dc2sc_yn = dc2pc_ && dc4::is_dc2sc_game(data_dir) && dc4::asset_exists(dir + "/yn_chip00.crx");
    dalsegno_if_ = dc4::is_dalsegno_in_future_game(data_dir);
    dalsegno_ = dc4::is_dalsegno_game(data_dir) || dalsegno_if_;
    dc4::MesFile main;
    const bool dc3_game = dc4::is_dc3_game(data_dir);
    dc3pp_ = dc4::is_dc3pp_game(data_dir);
    dc3wy_ = dc4::is_dc3wy_game(data_dir) || dc4::is_dc3dd_game(data_dir);
    dc2dm_ = dc3_game || (main.load_file(data_dir + "/MES/main.mes") &&
        dc4::mes_opcode_profile(main.dialect, main.version).id == dc4::MesProfileId::ClassicDM);
    const std::string name = dcpc_game ? "Messwin.CRX" : dc2sc_yn ? "yn_chip00.crx" :
        dc2pc_ ? "common_load_chip00.crx" :
        (dc2dm_ && (!dc3_game || dc3pp_)) ? "ADVMENU_CHIP.CRX" : "ADVMENUCHIP.CRX";
    const std::string resolved = dc4::find_file_ci(dir, name);
    const std::string path = dc4::resolve_asset(dir + "/" + (resolved.empty() ? name : resolved));
    dc4::AssetInput in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "Cannot open " + path;
        return false;
    }
    const std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(in),
                                     std::istreambuf_iterator<char>()};
    dc4::CrxInfo info;
    std::string decode_error;
    if (!dc4::crx_decode(bytes.data(), bytes.size(), &chip_.rgba, &info, &decode_error)) {
        if (error) *error = "Cannot decode " + name + ": " + decode_error;
        return false;
    }
    chip_.name = name;
    chip_.w = info.width;
    chip_.h = info.height;
    loaded_ = chip_.valid() && chip_.w >= (dcpc_game ? 560 : dc2pc_ ? 456 : dc2dm_ ? 748 : dalsegno_ ? 776 : kBoxW) &&
        chip_.h >= (dcpc_game ? 504 : dc2sc_yn ? 128 : dc2pc_ ? 272 : dc2dm_ ? 224 : dalsegno_ ? 369 : kBoxH);
    dcpc_ = dcpc_game && loaded_;
    if (!loaded_ && error) *error = "Incomplete confirmation atlas " + name;
    return loaded_;
}

void ConfirmDialog::set_chip(const dc4scene::Image& chip) {
    dcpc_=false;
    dc2pc_=false;
    dc2dm_=false;
    dc3pp_=false;
    dc3wy_=false;
    dalsegno_=false;
    dalsegno_if_=false;
    chip_ = chip;
    loaded_ = chip_.valid() && chip_.w >= kBoxW && chip_.h >= kBoxH;
}

void ConfirmDialog::open(const std::u16string& message,
                         const std::u16string& title,
                         const std::u16string& yes_label,
                         const std::u16string& no_label) {
    active_ = true;
    message_ = message;
    title_ = title;
    yes_text_ = yes_label;
    no_text_ = no_label;
    kind_ = ConfirmKind::Count;
    dont_confirm_ = false;
    preview_rgba_.clear();
    preview_w_ = preview_h_ = 0;
    cancel_pointer();
}

bool ConfirmDialog::open(ConfirmKind kind) {
    if(kind==ConfirmKind::Count)return false;
    const int preference = read_preference_ ? read_preference_(kind) : -1;
    if(preference > 0 || (preference < 0 && skipped_[size_t(kind)]))return false;
    static const char16_t* prompts[][3] = {
        {u"セーブしますか？",u"Save your progress?",u"Simpan kemajuan permainan?"},
        {u"上書きしてよろしいですか？",u"Overwrite this save data?",u"Timpa data simpanan ini?"},
        {u"ロードしますか？",u"Load this saved game?",u"Muat simpanan ini?"},
        {u"クイックセーブしますか？",u"Quick-save your progress?",u"Simpan cepat kemajuan permainan?"},
        {u"クイックロードしますか？",u"Load the quick save?",u"Muat simpanan cepat?"},
        {u"ゲームを開始しますか？",u"Start a new game?",u"Mulai permainan baru?"},
        {u"このシーンを再生しますか？",u"Play this scene?",u"Putar Scenario ini?"},
        {u"このシーンにジャンプしますか？",u"Return to this backlog scene?",u"Kembali ke adegan dalam riwayat ini?"},
        {u"ムービーを再生しますか？",u"Play this movie?",u"Putar video ini?"},
        {u"設定を初期化しますか？",u"Reset settings to their defaults?",u"Kembalikan pengaturan awal?"},
        {u"タイトルに戻りますか？",u"Return to title?",u"Kembali ke judul?"},
        {u"終了しますか？",u"Exit the game?",u"Keluar dari permainan?"},
        {u"鑑賞を終了しますか？",u"Finish viewing?",u"Selesai melihat?"}
    };
    const int lang=language_==dc4::Language::English?1:language_==dc4::Language::Indonesian?2:0;
    const char16_t* prompt = prompts[size_t(kind)][lang];
    if (dcpc_) {
        switch (kind) {
        case ConfirmKind::Load: prompt = u"Load Game?"; break;
        case ConfirmKind::Save:
        case ConfirmKind::Overwrite: prompt = u"Save Game?"; break;
        case ConfirmKind::Title: prompt = u"Return To Title?"; break;
        case ConfirmKind::Quit: prompt = u"End Game?"; break;
        default: break;
        }
    }
    open(prompt);kind_=kind;return true;
}

ConfirmResult ConfirmDialog::answer(bool yes) {
    if(!active_)return ConfirmResult::None;
    if(yes&&kind_!=ConfirmKind::Count&&dont_confirm_) {
        if(read_preference_ && read_preference_(kind_) >= 0 && skip_preference_)
            skip_preference_(kind_);
        else skipped_[size_t(kind_)]=true;
    }
    close();return yes?ConfirmResult::Yes:ConfirmResult::No;
}

void ConfirmDialog::set_preferences(std::function<int(ConfirmKind)> read,
                                    std::function<void(ConfirmKind)> skip) {
    read_preference_ = std::move(read);
    skip_preference_ = std::move(skip);
}

void ConfirmDialog::set_preview(std::vector<uint8_t> rgba, int w, int h) {
    if (w <= 0 || h <= 0 || rgba.size() != size_t(w) * h * 4) {
        preview_rgba_.clear();
        preview_w_ = preview_h_ = 0;
        return;
    }
    preview_rgba_ = std::move(rgba);
    preview_w_ = w;
    preview_h_ = h;
}

void ConfirmDialog::close() {
    active_ = false;
    preview_rgba_.clear();
    preview_w_ = preview_h_ = 0;
    cancel_pointer();
}

bool ConfirmDialog::hit_yes(int x, int y) const {
    if (dcpc_) return dcpc_button_hit(kind_, x, y, kDcpcYesOffset);
    if(dalsegno_)return x>=480 && x<600 && y>=dalsegno_top()+80 && y<dalsegno_top()+144;
    if (dc3wy_) return x >= 435 && x < 620 && y >= 335 && y < 415;
    if(dc2dm_)return x>=435 && x<620 && y>=355 && y<435;
    if(dc2pc_)return x>=515 && x<640 && y>=378 && y<416;
    const int bx = kBoxX + kYesRelX;
    const int by = kBoxY + kYesRelY;
    if (x >= bx && x < bx + kYesW && y >= by && y < by + kYesH) return true;
    return false;
}

bool ConfirmDialog::hit_no(int x, int y) const {
    if (dcpc_) return dcpc_button_hit(kind_, x, y, kDcpcNoOffset);
    if(dalsegno_)return x>=666 && x<786 && y>=dalsegno_top()+80 && y<dalsegno_top()+144;
    if (dc3wy_) return x >= 670 && x < 855 && y >= 335 && y < 415;
    if(dc2dm_)return x>=670 && x<855 && y>=355 && y<435;
    if(dc2pc_)return x>=640 && x<765 && y>=378 && y<416;
    const int bx = kBoxX + kNoRelX;
    const int by = kBoxY + kNoRelY;
    if (x >= bx && x < bx + kNoW && y >= by && y < by + kNoH) return true;
    return false;
}

bool ConfirmDialog::hit_checkbox(int x, int y) const {
    if (dc3wy_) {
        if (kind_ == ConfirmKind::Count) return false;
        return x >= 558 && x < 724 && y >= 422 && y < 472;
    }
    if (dalsegno_if_) {
        if (kind_ == ConfirmKind::Count) return false;
        const int top = dalsegno_top();
        return x >= 290 + 250 && x < 290 + 460 && y >= top + 138 && y < top + 176;
    }
    if(dcpc_ || dc2pc_ || dc2dm_ || dalsegno_)return false;
    const int bx = kBoxX + kChkRelX;
    const int by = kBoxY + kChkRelY;
    return x >= bx && x < bx + kChkW && y >= by && y < by + kChkH;
}

void ConfirmDialog::pointer_down(int x, int y) {
    if (!active_) return;
    pressed_yes_ = hit_yes(x, y);
    pressed_no_ = hit_no(x, y);
    pressed_chk_ = hit_checkbox(x, y);
}

ConfirmResult ConfirmDialog::pointer_up(int x, int y) {
    if (!active_) return ConfirmResult::None;
    const bool was_yes = pressed_yes_ && hit_yes(x, y);
    const bool was_no = pressed_no_ && hit_no(x, y);
    const bool was_chk = pressed_chk_ && hit_checkbox(x, y);
    cancel_pointer();
    if (was_chk) {
        dont_confirm_ = !dont_confirm_;
        return ConfirmResult::None;
    }
    if (was_yes) {
        return answer(true);
    }
    if (was_no) {
        return answer(false);
    }
    return ConfirmResult::None;
}

void ConfirmDialog::cancel_pointer() {
    pressed_yes_ = false;
    pressed_no_ = false;
    pressed_chk_ = false;
}

void ConfirmDialog::draw(int mouse_x, int mouse_y, bool down,
                         const dc4scene::FontRenderer& font,
                         std::vector<uint8_t>* frame) const {
    if (!active_ || !frame || frame->size() != size_t(kW) * kH * 4) return;
    if (dcpc_) {
        const auto [left, top] = dcpc_panel_position(kind_);
        const int button_x = left + kDcpcButtonOffsetX;
        const int src_base_y = chip_.h < 512 ? 376 : 384;
        dcpc_canvas::blit(chip_, 0, src_base_y, 272, 128, left, top, frame);
        if (hit_yes(mouse_x, mouse_y))
            dcpc_canvas::blit(chip_, 272, down && pressed_yes_ ? src_base_y + 64 : src_base_y + 32,
                              kDcpcButtonW, kDcpcButtonH, button_x, top + kDcpcYesOffset, frame);
        if (hit_no(mouse_x, mouse_y))
            dcpc_canvas::blit(chip_, 416, down && pressed_no_ ? src_base_y + 64 : src_base_y + 32,
                              kDcpcButtonW, kDcpcButtonH, button_x, top + kDcpcNoOffset, frame);
        draw_text(font, message_, dcpc_canvas::frame_x(left + 8),
                  dcpc_canvas::frame_y(top + 7), 26, 0xFFFFFF, frame, 0x14515B);
        return;
    }
    if(dalsegno_) {
        const int top=dalsegno_top();
        const bool show_chk = dalsegno_if_ && kind_ != ConfirmKind::Count;
        const int panel_sy = (dalsegno_if_ && !show_chk && chip_.h >= 1119) ? 935 : 0;
        blit_subimage(chip_,0,panel_sy,700,184,290,top,frame);
        blit_subimage(chip_,700,0,23,35,626,top+100,frame);
        const bool yes=hit_yes(mouse_x,mouse_y),no=hit_no(mouse_x,mouse_y);
        blit_subimage(chip_,yes?240:0,185,119,64,480,top+80,frame);
        blit_subimage(chip_,no?360:120,185,119,64,666,top+80,frame);
        if (show_chk) {
            if (hit_checkbox(mouse_x, mouse_y)) blit_subimage(chip_, 756, 0, 25, 25, 290 + 255, top + 144, frame);
            if (dont_confirm_) blit_subimage(chip_, 724, 0, 27, 28, 290 + 254, top + 141, frame);
        }
        int sx=-1,sy=0;
        switch(kind_) {
        case ConfirmKind::Save: case ConfirmKind::Overwrite: case ConfirmKind::QuickSave:
            sx=388; sy=dalsegno_if_ ? 309 : 279; break;
        case ConfirmKind::Load: case ConfirmKind::QuickLoad:
            sx=388; sy=dalsegno_if_ ? 279 : 309; break;
        case ConfirmKind::ResetSettings:
            if (dalsegno_if_ && chip_.h >= 782) { sx=388; sy=752; } break;
        case ConfirmKind::Title: sx=0;sy=339;break;
        case ConfirmKind::Quit: sx=0;sy=249;break;
        case ConfirmKind::ReplayExit: sx=388;sy=249;break;
        case ConfirmKind::SceneJump:
            sx = dalsegno_if_ && chip_.h >= 782 ? 0 : 388;
            sy = dalsegno_if_ && chip_.h >= 782 ? 752 : 339;
            break;
        case ConfirmKind::SceneReplay:
            sx = dalsegno_if_ && chip_.h >= 812 ? 0 : 388;
            sy = dalsegno_if_ && chip_.h >= 812 ? 782 : 339;
            break;
        case ConfirmKind::NewGame: sx=388;sy=339;break;
        default: break;
        }
        if(sx>=0) blit_subimage(chip_,sx,sy,388,30,450,top+20,frame);
        else {
            const auto& prompt=message_.empty()?title_:message_;
            int size=24;
            while(size>12 && font.text_width(prompt,float(size))>570)--size;
            draw_text(font,prompt,640-font.text_width(prompt,float(size))/2,top+20,size,0xFFFFFF,frame,0x000000);
        }
        if (dalsegno_if_ && kind_ == ConfirmKind::SceneJump &&
            !preview_rgba_.empty() && preview_w_ > 0 && preview_h_ > 0) {
            constexpr int pw = 320, ph = 180;
            constexpr int px = (kW - pw) / 2;
            const int py = top + 193;
            fill_rect(px - 6, py - 6, pw + 12, ph + 12, 0x00C8FF, 255, frame);
            blit_scaled_rgba(preview_rgba_, preview_w_, preview_h_, px, py, pw, ph, frame);
        }
        return;
    }
    if (dc3wy_) {
        auto native_blit = [&](int sx, int sy, int w, int h, int x, int y) {
            dc4scene::Image scaled;
            scaled.w = w * 5 / 4; scaled.h = h * 5 / 4;
            scaled.rgba.resize(size_t(scaled.w) * scaled.h * 4);
            for (int py = 0; py < scaled.h; ++py) for (int px = 0; px < scaled.w; ++px) {
                const int ix = sx + px * 4 / 5, iy = sy + py * 4 / 5;
                if (ix >= 0 && ix < chip_.w && iy >= 0 && iy < chip_.h)
                    std::copy_n(chip_.rgba.data() + (size_t(iy) * chip_.w + ix) * 4, 4,
                                scaled.rgba.data() + (size_t(py) * scaled.w + px) * 4);
            }
            blit_subimage(scaled, 0, 0, scaled.w, scaled.h, x * 5 / 4, y * 5 / 4, frame);
        };
        constexpr int bx = 292, by = 176;
        native_blit(0, 0, 440, 224, bx, by);
        const bool yes = hit_yes(mouse_x, mouse_y), no = hit_no(mouse_x, mouse_y);
        const bool yes_down = yes && (down || pressed_yes_);
        const bool no_down = no && (down || pressed_no_);
        native_blit(440, yes ? (yes_down ? 128 : 64) : 0, 148, 64, bx + 56, by + 92);
        native_blit(738, 10, 37, 48, bx + 202, by + 98);
        native_blit(588, no ? (no_down ? 128 : 64) : 0, 148, 64, bx + 244, by + 92);
        if (kind_ != ConfirmKind::Count && chip_.w >= 1010) {
            native_blit(dont_confirm_ ? 880 : 740, 71, 130, 38, bx + 155, by + 162);
        }
        int mx = 736, my = 874;
        switch (kind_) {
        case ConfirmKind::Quit: mx = 0; my = 224; break;
        case ConfirmKind::Title: mx = 368; my = 288; break;
        case ConfirmKind::Load: case ConfirmKind::QuickLoad: mx = 736; my = 352; break;
        case ConfirmKind::Save: case ConfirmKind::Overwrite: case ConfirmKind::QuickSave: mx = 368; my = 352; break;
        case ConfirmKind::ResetSettings: mx = 0; my = 416; break;
        case ConfirmKind::SceneJump: mx = 368; my = 224; break;
        case ConfirmKind::ReplayExit: mx = 0; my = 352; break;
        default: break;
        }
        if (chip_.w >= mx + 368 && chip_.h >= my + 64) {
            native_blit(mx, my, 368, 64, bx + 36, by + 30);
        } else {
            const auto& prompt = message_.empty() ? title_ : message_;
            int size = 26;
            while (size > 12 && font.text_width(prompt, float(size)) > 450) --size;
            draw_text(font, prompt, 640 - font.text_width(prompt, float(size)) / 2, 268, size, 0xFFFFFF, frame, 0x183860u);
        }
        return;
    }
    if(dc2dm_) {
        // start.mes defines this 440x224 dialog in the 1024x576 canvas.
        auto native_blit=[&](int sx,int sy,int w,int h,int x,int y) {
            dc4scene::Image scaled;
            scaled.w=w*5/4;scaled.h=h*5/4;
            scaled.rgba.resize(size_t(scaled.w)*scaled.h*4);
            for(int py=0;py<scaled.h;++py)for(int px=0;px<scaled.w;++px) {
                const int ix=sx+px*4/5,iy=sy+py*4/5;
                if(ix>=0 && ix<chip_.w && iy>=0 && iy<chip_.h)
                    std::copy_n(chip_.rgba.data()+(size_t(iy)*chip_.w+ix)*4,4,
                                scaled.rgba.data()+(size_t(py)*scaled.w+px)*4);
            }
            blit_subimage(scaled,0,0,scaled.w,scaled.h,x*5/4,y*5/4,frame);
        };
        native_blit(0,0,440,224,292,160);
        const bool yes=hit_yes(mouse_x,mouse_y),no=hit_no(mouse_x,mouse_y);
        const bool yes_down=yes && (down || pressed_yes_);
        const bool no_down=no && (down || pressed_no_);
        native_blit(442,yes ? (yes_down ? 128 : 64) : 0,155,yes_down ? 68 : 64,348,284);
        native_blit(598,no ? (no_down ? 128 : 64) : 0,no ? 150 : 130,no_down ? 68 : 64,536,284);
        if (dc3pp_ && chip_.h >= 860 && kind_ != ConfirmKind::Count) {
            int sx = 368, sy = 352;
            switch (kind_) {
            case ConfirmKind::Save: case ConfirmKind::Overwrite: case ConfirmKind::QuickSave: sy = 288; break;
            case ConfirmKind::Load: case ConfirmKind::QuickLoad: sy = 224; break;
            case ConfirmKind::ResetSettings: sy = 416; break;
            case ConfirmKind::Title: sx = 0; sy = 416; break;
            case ConfirmKind::Quit: sx = 0; sy = 224; break;
            case ConfirmKind::ReplayExit: sx = 164; sy = 796; break;
            default: break;
            }
            native_blit(sx, sy, 368, 64, 328, 196);
            return;
        }
        if(chip_.h>=631 && kind_!=ConfirmKind::Count) {
            int sx=373,sy=365;
            switch(kind_) {
            case ConfirmKind::Save: case ConfirmKind::Overwrite: case ConfirmKind::QuickSave: sy=297;break;
            case ConfirmKind::Load: case ConfirmKind::QuickLoad: sy=229;break;
            case ConfirmKind::ResetSettings: sy=433;break;
            case ConfirmKind::Title: sx=1;sy=433;break;
            case ConfirmKind::Quit: sx=1;sy=229;break;
            case ConfirmKind::ReplayExit: sx=1;sy=569;break;
            default: break;
            }
            // The resource resolver selects the installed translation's atlas.
            native_blit(sx,sy,366,62,329,205);
            return;
        }
        const auto& prompt=message_.empty()?title_:message_;
        int size=30;
        while(size>12 && font.text_width(prompt,float(size))>450)--size;
        draw_text(font,prompt,640-font.text_width(prompt,float(size))/2,272,size,0x8C164B,frame);
        return;
    }
    if(dc2pc_) {
        auto native_blit=[&](int sx,int sy,int w,int h,int x,int y) {
            dc4scene::Image scaled;scaled.w=int(std::lround(w*1.2));scaled.h=int(std::lround(h*1.2));
            scaled.rgba.resize(size_t(scaled.w)*scaled.h*4);
            for(int py=0;py<scaled.h;++py)for(int px=0;px<scaled.w;++px) {
                const int ix=sx+std::min(w-1,int(px/1.2)),iy=sy+std::min(h-1,int(py/1.2));
                if(ix>=0 && ix<chip_.w && iy>=0 && iy<chip_.h)
                    std::copy_n(chip_.rgba.data()+(size_t(iy)*chip_.w+ix)*4,4,scaled.rgba.data()+(size_t(py)*scaled.w+px)*4);
            }
            blit_subimage(scaled,0,0,scaled.w,scaled.h,160+int(std::lround(x*1.2)),int(std::lround(y*1.2)),frame);
        };
        const int base_y = chip_.h >= 272 ? 144 : 0;
        native_blit(208,base_y,248,128,276,236);
        const bool yes=hit_yes(mouse_x,mouse_y),no=hit_no(mouse_x,mouse_y);
        native_blit(0,base_y+(yes?(down?64:32):0),104,32,296,315);
        native_blit(104,base_y+(no?(down?64:32):0),104,32,400,315);
        int size=29;
        while(size>12 && font.text_width(message_,float(size))>260)--size;
        draw_text(font,message_,640-font.text_width(message_,float(size))/2,312,size,0xFFFFFF,frame);
        return;
    }

    // 1. Draw Dialog Box Frame (431x223 from ADVMENUCHIP.CRX)
    if (chip_.valid() && chip_.w >= kBoxW && chip_.h >= kBoxH) {
        blit_subimage(chip_, 0, 0, kBoxW, kBoxH, kBoxX, kBoxY, frame);
    } else {
        fill_rect(kBoxX, kBoxY, kBoxW, kBoxH, 0xD4EFFC, 245, frame);
        stroke_rect(kBoxX, kBoxY, kBoxW, kBoxH, 3, 0x00A0E9, 255, frame);
        fill_rect(kBoxX + 4, kBoxY + 4, kBoxW - 8, 48, 0x00A0E9, 255, frame);
    }

    // 2. Prompt text inside top blue banner (centered horizontally)
    std::u16string prompt = message_;
    if (prompt.empty()) prompt = title_;
    if (prompt.empty()) prompt = u"確認";

    std::vector<std::u16string> lines;
    size_t start = 0;
    while (start < prompt.size()) {
        size_t next = prompt.find(u'\n', start);
        if (next == std::u16string::npos) {
            lines.push_back(prompt.substr(start));
            break;
        }
        lines.push_back(prompt.substr(start, next - start));
        start = next + 1;
    }
    if (lines.empty()) lines.push_back(prompt);

    int font_size = lines.size() > 1 ? 20 : 24;
    if (lines.size() == 1) {
        int tw = font.text_width(lines[0], float(font_size));
        if (tw <= 0) tw = text_width(lines[0], font_size);
        if (tw > 370) font_size = 22;
        if (tw > 410) font_size = 20;
    }
    const int line_pitch = font_size + 4;
    const int total_h = int(lines.size()) * font_size + (int(lines.size()) - 1) * 4;
    const int banner_y = kBoxY + 52 - total_h / 2;

    for (size_t li = 0; li < lines.size(); ++li) {
        int tw = font.text_width(lines[li], float(font_size));
        if (tw <= 0) tw = text_width(lines[li], font_size);
        const int tx = kBoxX + (kBoxW - tw) / 2;
        draw_text(font, lines[li], tx, banner_y + int(li) * line_pitch, font_size, 0xFFFFFF, frame, 0x0078FF);
    }

    // 3. Center buttons (YES / NO)
    const bool hover_yes = hit_yes(mouse_x, mouse_y);
    const bool down_yes = hover_yes && (down || pressed_yes_);

    const bool hover_no = hit_no(mouse_x, mouse_y);
    const bool down_no = hover_no && (down || pressed_no_);

    if (chip_.valid() && chip_.w >= 760 && chip_.h >= 210) {
        // Native YES button
        if (down_yes) {
            blit_subimage(chip_, 442, 68, 130, 46, kBoxX + 62, kBoxY + 114, frame);
        } else if (hover_yes) {
            blit_subimage(chip_, 439, 123, 137, 53, kBoxX + 58, kBoxY + 110, frame);
        } else {
            blit_subimage(chip_, 453, 12, 109, 39, kBoxX + 72, kBoxY + 117, frame);
        }

        // Native '/' slash separator: (727, 0, 30, 60) at (kBoxX + 210, kBoxY + 103)
        blit_subimage(chip_, 727, 0, 30, 60, kBoxX + 210, kBoxY + 103, frame);

        // Native NO button
        if (down_no) {
            blit_subimage(chip_, 611, 67, 89, 46, kBoxX + 267, kBoxY + 113, frame);
        } else if (hover_no) {
            blit_subimage(chip_, 608, 123, 95, 53, kBoxX + 264, kBoxY + 109, frame);
        } else {
            blit_subimage(chip_, 618, 11, 75, 39, kBoxX + 274, kBoxY + 116, frame);
        }
    } else {
        // High fidelity vector fallback
        const int yes_x = kBoxX + kYesRelX;
        const int yes_y = kBoxY + kYesRelY;
        const uint32_t bg_yes = down_yes ? 0x005E73 : hover_yes ? 0x008DA8 : 0x123652;
        fill_rect(yes_x, yes_y, kYesW, kYesH, bg_yes, 255, frame);
        stroke_rect(yes_x, yes_y, kYesW, kYesH, 2, hover_yes ? 0x00FFFF : 0x00AFCB, 255, frame);
        std::u16string ylbl = yes_text_.empty() ? u"YES" : yes_text_;
        int ytw = font.text_width(ylbl, 20.0f);
        if (ytw <= 0) ytw = text_width(ylbl, 20);
        draw_text(font, ylbl, yes_x + (kYesW - ytw) / 2, yes_y + 10, 20, 0xFFFFFF, frame);

        // Slash
        draw_text(font, u"/", kBoxX + 210, kBoxY + 117, 24, 0x0090D0, frame);

        const int no_x = kBoxX + kNoRelX;
        const int no_y = kBoxY + kNoRelY;
        const uint32_t bg_no = down_no ? 0x1C2530 : hover_no ? 0x36485E : 0x1E2937;
        fill_rect(no_x, no_y, kNoW, kNoH, bg_no, 255, frame);
        stroke_rect(no_x, no_y, kNoW, kNoH, 2, hover_no ? 0xA0C0E0 : 0x48607A, 255, frame);
        std::u16string nlbl = no_text_.empty() ? u"NO" : no_text_;
        int ntw = font.text_width(nlbl, 20.0f);
        if (ntw <= 0) ntw = text_width(nlbl, 20);
        draw_text(font, nlbl, no_x + (kNoW - ntw) / 2, no_y + 10, 20, 0xFFFFFF, frame);
    }

    // 4. Checkbox row: [ ] 確認をしない / Jangan tanya lagi / Don't ask again
    // Native DC4/DC4PH start.mes (ADVMENUCHIP.CRX):
    //   normal:    (435, 180, 151, 31) at (kBoxX + 158, kBoxY + 182)
    //   hover:     (587, 180, 151, 31) at (kBoxX + 158, kBoxY + 182)
    //   checkmark: (725,  60,  35, 29) at (kBoxX + 160, kBoxY + 178)
    const bool hover_chk = hit_checkbox(mouse_x, mouse_y);
    const int chk_sx = hover_chk ? 587 : 435;
    const int chk_x = kBoxX + kChkRelX;
    const int chk_y = kBoxY + kChkRelY;
    if (chip_.valid() && chip_.w >= 760 && chip_.h >= 211) {
        if (language_ == dc4::Language::Japanese || language_ == dc4::Language::Indonesian) {
            blit_subimage(chip_, chk_sx, 180, 151, 31, chk_x, chk_y, frame);
        } else {
            blit_subimage(chip_, chk_sx, 180, 31, 31, chk_x, chk_y, frame);
            const auto label = language_ == dc4::Language::English ? u"Don't ask again" : u"確認をしない";
            draw_text(font, label, chk_x + 34, chk_y + 4, 18, 0xFFFFFF, frame, 0x0088F9);
        }
        if (dont_confirm_) {
            blit_subimage(chip_, 725, 60, 35, 29, chk_x + 2, chk_y - 4, frame);
        }
    } else {
        fill_rect(chk_x + 4, chk_y + 4, 22, 22, hover_chk ? 0x00F0FF : 0xFFFFFF, 255, frame);
        stroke_rect(chk_x + 4, chk_y + 4, 22, 22, 2, 0x0090D0, 255, frame);
        if (dont_confirm_) {
            for (int i = 0; i < 6; ++i)
                fill_rect(chk_x + 8 + i, chk_y + 14 + i, 3, 3, 0x45C8F5, 255, frame);
            for (int i = 0; i < 12; ++i)
                fill_rect(chk_x + 13 + i, chk_y + 19 - i, 3, 3, 0x45C8F5, 255, frame);
        }
        const auto label = language_ == dc4::Language::English ? u"Don't ask again" :
                           language_ == dc4::Language::Indonesian ? u"Jangan tanya lagi" : u"確認をしない";
        draw_text(font, label, chk_x + 34, chk_y + 4, 18, 0xFFFFFF, frame, 0x0088F9);
    }
}

void blit_scaled_rgba(const std::vector<uint8_t>& rgba, int sw, int sh,
                      int dx, int dy, int dw, int dh, std::vector<uint8_t>* dest) {
    if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0 || !dest || rgba.size() != size_t(sw) * sh * 4) return;
    for (int y = 0; y < dh; ++y) {
        const int dest_y = dy + y;
        if (dest_y < 0 || dest_y >= kH) continue;
        const float sy = (y + 0.5f) * float(sh) / float(dh) - 0.5f;
        const int y0 = std::clamp(int(std::floor(sy)), 0, sh - 1);
        const int y1 = std::min(y0 + 1, sh - 1);
        const float wy = std::clamp(sy - y0, 0.0f, 1.0f);
        for (int x = 0; x < dw; ++x) {
            const int dest_x = dx + x;
            if (dest_x < 0 || dest_x >= kW) continue;
            const float sx = (x + 0.5f) * float(sw) / float(dw) - 0.5f;
            const int x0 = std::clamp(int(std::floor(sx)), 0, sw - 1);
            const int x1 = std::min(x0 + 1, sw - 1);
            const float wx = std::clamp(sx - x0, 0.0f, 1.0f);
            const uint8_t* p00 = &rgba[(size_t(y0) * sw + x0) * 4];
            const uint8_t* p10 = &rgba[(size_t(y0) * sw + x1) * 4];
            const uint8_t* p01 = &rgba[(size_t(y1) * sw + x0) * 4];
            const uint8_t* p11 = &rgba[(size_t(y1) * sw + x1) * 4];
            uint8_t* dst = dest->data() + (size_t(dest_y) * kW + dest_x) * 4;
            for (int c = 0; c < 3; ++c) {
                const float top = p00[c] + (p10[c] - p00[c]) * wx;
                const float bot = p01[c] + (p11[c] - p01[c]) * wx;
                dst[c] = uint8_t(std::clamp(int(std::lround(top + (bot - top) * wy)), 0, 255));
            }
            dst[3] = 255;
        }
    }
}

} // namespace dc4ui
