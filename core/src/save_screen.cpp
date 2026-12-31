#include "arisa32/save_screen.h"
#include "dcpc_menu_canvas.h"
#include "arisa32/resource.h"
#include "arisa32/asset_input.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <limits>
#include <utility>

#include "arisa32/crm.h"
#include "arisa32/crx.h"

namespace dc4ui {
namespace {

constexpr int kWidth = dc4scene::kScreenW;
constexpr int kHeight = dc4scene::kScreenH;
constexpr size_t kFrameBytes = size_t(kWidth) * kHeight * 4;
constexpr int kPageSourceX[] = {2, 44, 86, 128, 170, 211, 253, 295, 337, 378};
constexpr int kPageWidth[] = {41, 41, 41, 41, 40, 41, 41, 41, 40, 39};
constexpr int kDcpcRows = 5;
constexpr int kDcpcSpecialRows = 2;
constexpr int kDcpcSlotX = 472, kDcpcSlotY = 152, kDcpcSlotW = 288;
constexpr int kDcpcSlotH = 72, kDcpcRowStride = 80;
constexpr int kDcpcIconX = 64, kDcpcIconY = 328, kDcpcIconSize = 56;
constexpr int kDcpcIconColumns = 6, kDcpcIconStrideX = 64, kDcpcIconStrideY = 62;

struct DcpcPageButton {
    int x, width, source_x, step;
};
constexpr DcpcPageButton kDcpcPageButtons[] = {
    {152, 48, 0, -3}, {200, 40, 48, -1}, {248, 40, 96, 1}, {288, 48, 144, 3}
};

bool contains(int x, int y, int left, int top, int right, int bottom) {
    return x >= left && x < right && y >= top && y < bottom;
}

int dcpc_row_at(int x, int y) {
    if (!contains(x, y, kDcpcSlotX, kDcpcSlotY,
                  kDcpcSlotX + kDcpcSlotW, kDcpcSlotY + kDcpcRows * kDcpcRowStride)) return -1;
    const int offset = y - kDcpcSlotY;
    return offset % kDcpcRowStride < kDcpcSlotH ? offset / kDcpcRowStride : -1;
}

int dcpc_page_button_at(int x, int y) {
    for (int i = 0; i < int(std::size(kDcpcPageButtons)); ++i) {
        const auto& button = kDcpcPageButtons[i];
        if (contains(x, y, button.x, 464, button.x + button.width, 496)) return i;
    }
    return -1;
}

bool same_action(SaveAction a, SaveAction b) {
    return a.type == b.type && a.index == b.index;
}

bool valid_image(const dc4scene::Image& image) {
    return image.w > 0 && image.h > 0 &&
           size_t(image.w) <= std::numeric_limits<size_t>::max() / 4 / size_t(image.h) &&
           image.rgba.size() >= size_t(image.w) * size_t(image.h) * 4;
}

bool read_crx(const std::string& data_dir, const char* name,
              int min_width, int min_height, dc4scene::Image* image,
              std::string* error) {
    const std::string dir = data_dir + "/GRP/SYSTEM";
    const std::string resolved = dc4::find_file_ci(dir, name);
    dc4::AssetInput in(dc4::resolve_asset(dir + "/" + (resolved.empty() ? name : resolved)), std::ios::binary);
    if (!in) {
        if (error) *error = std::string("Cannot open SYSTEM/") + name;
        return false;
    }
    const std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(in),
                                     std::istreambuf_iterator<char>()};
    dc4::CrxInfo info;
    std::string decode_error;
    if (!dc4::crx_decode(bytes.data(), bytes.size(), &image->rgba, &info, &decode_error)) {
        if (error) *error = std::string("Cannot decode SYSTEM/") + name + ": " + decode_error;
        return false;
    }
    image->name = name;
    image->w = info.width;
    image->h = info.height;
    if (!valid_image(*image) || image->w < min_width || image->h < min_height) {
        if (error) *error = std::string("Invalid Save/Load artwork dimensions: SYSTEM/") + name;
        return false;
    }
    return true;
}

void blend(const uint8_t* source, uint8_t* dest) {
    const int alpha = source[3];
    for (int c = 0; c < 3; ++c)
        dest[c] = uint8_t((int(source[c]) * alpha + int(dest[c]) * (255 - alpha)) / 255);
    dest[3] = 255;
}

void blit(const dc4scene::Image& image, int sx, int sy, int width, int height,
          int dx, int dy, std::vector<uint8_t>* frame) {
    if (!valid_image(image)) return;
    const int left = std::max({0, -sx, -dx});
    const int top = std::max({0, -sy, -dy});
    const int right = std::min({width, image.w - sx, kWidth - dx});
    const int bottom = std::min({height, image.h - sy, kHeight - dy});
    if (left >= right || top >= bottom) return;
    for (int y = top; y < bottom; ++y) {
        const uint8_t* source = image.rgba.data() + (size_t(sy + y) * image.w + sx + left) * 4;
        uint8_t* dest = frame->data() + (size_t(dy + y) * kWidth + dx + left) * 4;
        for (int x = left; x < right; ++x, source += 4, dest += 4)
            blend(source, dest);
    }
}

void fill_rect(int x, int y, int width, int height, uint32_t rgb,
               std::vector<uint8_t>* frame) {
    for (int py = std::max(0, y); py < std::min(kHeight, y + height); ++py) {
        for (int px = std::max(0, x); px < std::min(kWidth, x + width); ++px) {
            uint8_t* dest = frame->data() + (size_t(py) * kWidth + px) * 4;
            dest[0] = uint8_t(rgb >> 16);
            dest[1] = uint8_t(rgb >> 8);
            dest[2] = uint8_t(rgb);
            dest[3] = 255;
        }
    }
}

int char_width(char16_t ch, int size) {
    return ch < 0x100 || (ch >= 0xFF61 && ch <= 0xFF9F) ? size / 2 : size;
}

int occupied_excerpt_size(const std::u16string& text) {
    // Native @i/@y/@r selects 18/16/12px by the chapter's SJIS length,
    // including the two-byte prefix. Host excerpts use the same thresholds.
    size_t bytes = 2;
    for (char16_t ch : text) {
        bytes += ch < 0x80 || (ch >= 0xFF61 && ch <= 0xFF9F) ? 1 : 2;
        if (bytes > 34) return 12;
    }
    return bytes > 30 ? 16 : 18;
}

// Native row text has a 270px clipping area. Flatten host excerpts into its
// single chapter line, shortening long dialogue without touching save data.
std::u16string clipped_text(const std::u16string& input, int width, int size) {
    std::u16string text;
    int used = 0;
    for (char16_t ch : input) {
        if (ch == u'\r' || ch == u'\n' || ch == u'\t') ch = u' ';
        const int advance = char_width(ch, size);
        if (used + advance > width) {
            while (!text.empty() && used + size > width) {
                used -= char_width(text.back(), size);
                text.pop_back();
            }
            text.push_back(u'\u2026');
            break;
        }
        text.push_back(ch);
        used += advance;
    }
    return text;
}

void draw_text(const dc4scene::FontRenderer& font, const std::u16string& text,
               int x, int top, int width, int size, std::vector<uint8_t>* frame,
               uint32_t rgb = 0xFFFFFF, uint32_t outline = 0) {
    if (text.empty() || width <= 0) return;
    dc4scene::Image pixels;
    pixels.w = width + 4;
    pixels.h = size + 12;
    pixels.rgba.assign(size_t(pixels.w) * pixels.h * 4, 0);
    font.rasterize_line(clipped_text(text, width, size), 2, size + 2,
                        &pixels.rgba, pixels.w, pixels.h, float(size), rgb, false, outline);
    blit(pixels, 0, 0, pixels.w, pixels.h, x - 2, top - 2, frame);
}

void draw_thumbnail(const dc4scene::Image& image, int dx, int dy,
                    std::vector<uint8_t>* frame) {
    if (!valid_image(image)) return;
    // The original saves 128x72 pixels but draws the crop (0,0)-(125,71).
    // Normalize foreign host preview sizes to 128x72 before the same crop.
    for (int y = 0; y < 71; ++y) {
        const int sy = int(int64_t(y) * image.h / 72);
        for (int x = 0; x < 125; ++x) {
            const int sx = int(int64_t(x) * image.w / 128);
            blend(image.rgba.data() + (size_t(sy) * image.w + sx) * 4,
                  frame->data() + (size_t(dy + y) * kWidth + dx + x) * 4);
        }
    }
}

void draw_scaled_thumbnail(const dc4scene::Image& image, int dx, int dy,
                           int dw, int dh, std::vector<uint8_t>* frame) {
    if (!valid_image(image) || dw <= 0 || dh <= 0) return;
    for (int y = 0; y < dh; ++y) {
        const int py = dy + y;
        if (py < 0 || py >= kHeight) continue;
        const int y0 = int(int64_t(y) * image.h / dh);
        const int y1 = std::max(y0 + 1, int(int64_t(y + 1) * image.h / dh));
        for (int x = 0; x < dw; ++x) {
            const int px = dx + x;
            if (px < 0 || px >= kWidth) continue;
            const int x0 = int(int64_t(x) * image.w / dw);
            const int x1 = std::max(x0 + 1, int(int64_t(x + 1) * image.w / dw));
            uint32_t sum[4] = {};
            uint32_t count = 0;
            for (int sy = y0; sy < y1 && sy < image.h; ++sy) {
                for (int sx = x0; sx < x1 && sx < image.w; ++sx) {
                    const uint8_t* src = image.rgba.data() + (size_t(sy) * image.w + sx) * 4;
                    for (int c = 0; c < 4; ++c) sum[c] += src[c];
                    ++count;
                }
            }
            if (!count) continue;
            uint8_t avg[4] = {
                uint8_t((sum[0] + count / 2) / count),
                uint8_t((sum[1] + count / 2) / count),
                uint8_t((sum[2] + count / 2) / count),
                uint8_t((sum[3] + count / 2) / count),
            };
            blend(avg, frame->data() + (size_t(py) * kWidth + px) * 4);
        }
    }
}

std::u16string page_label(int page) {
    const std::string text = std::to_string(page + 1);
    return std::u16string(text.begin(), text.end());
}

std::u16string dc2dm_timestamp(const std::u16string& text) {
    if (text.size() >= 16 && (text[7] == u'-' || text[7] == u'/') && text[13] == u':')
        return text.substr(0, 4) + u" " + text.substr(5, 2) + u"/" + text.substr(8, 2) +
            u" " + text.substr(11, 5);
    return text;
}

}  // namespace

bool SaveScreen::load(const std::string& data_dir, std::string* error) {
    cancel_confirm();confirm_enabled_=true;
    const bool dcas_game = dc4::is_dcas_game(data_dir);
    const bool dcpc_game = dc4::is_dcpc_game(data_dir) || dc4::is_dcsv_game(data_dir) || dcas_game;
    const bool dcws_game = dc4::is_dcws_game(data_dir);
    confirm_dialog_.load(data_dir);
    confirm_dialog_.set_language(language_);
    loaded_ = false;
    dcpc_ = false;
    dcws_ = false;
    dcas_ = false;
    save_back_ = {};
    load_back_ = {};
    save_back_later_ = {};
    load_back_later_ = {};
    chip_ = {};
    system_goto_ = {};
    common_chip_ = {};
    if (error) error->clear();
    cancel_pointer();
    dc4scene::Image save_back, load_back, chip, system_goto;
    dc4::MesFile start;
    dc2pc_ = start.load_file(data_dir+"/MES/start.mes") &&
        dc4::mes_uses_classic_dc2(start.dialect,start.version);
    dc2ty_ = dc2pc_ && start.version == 0x5F69;
    dc2fl_ = dc2pc_ && start.version == 0x9C69;
    dc2sc_ = dc2pc_ && start.version == 0x3B69;
    dc4::MesFile main;
    const bool main_ok = main.load_file(data_dir + "/MES/main.mes");
    dc3pp_ = main_ok && dc4::is_dc3pp_version(main.version);
    dc3dd_ = main_ok && dc4::is_dc3dd_version(main.version);
    dc3wy_ = main_ok && (dc4::is_dc3wy_version(main.version) || dc3dd_);
    dc2dm_ = main_ok && main.dialect == dc4::MesDialect::ClassicDM && main.version == 0x009D72;
    const auto ds_version = dc4::dalsegno_game_version(data_dir);
    dalsegno_ = ds_version != 0;
    dalsegno_if_ = dc4::is_dalsegno_if_version(ds_version);
    if (!dc4::dalsegno_script_matches(ds_version, main.version)) {
        if (error) *error = "Dal Segno game data could not be verified";
        return false;
    }
    page_ = std::clamp(page_, 0, page_count() - 1);
    choosing_icon_=false;selected_icon_=-1;
    if (dcws_game) {
        if (!read_crx(data_dir, "saveback.CRX", 800, 600, &save_back_, error) ||
            !read_crx(data_dir, "loadback.CRX", 800, 600, &load_back_, error) ||
            !read_crx(data_dir, "savewindow.CRX", 800, 600, &chip_, error) ||
            !read_crx(data_dir, "general_chip.CRX", 800, 600, &common_chip_, error)) return false;
        save_back_later_ = save_back_;
        load_back_later_ = load_back_;
        dcpc_ = dcws_ = loaded_ = true;
        page_ = std::clamp(page_, 0, page_count() - 1);
        return true;
    }
    if (dcpc_game) {
        if (!read_crx(data_dir, "save2.CRX", 800, 600, &save_back_, error) ||
            !read_crx(data_dir, "load2.CRX", 800, 600, &load_back_, error) ||
            !read_crx(data_dir, "save.CRX", 800, 600, &save_back_later_, error) ||
            !read_crx(data_dir, "load.CRX", 800, 600, &load_back_later_, error) ||
            !read_crx(data_dir, "savechip.CRX", 696, 455, &chip_, error) ||
            !read_crx(data_dir, "saveicon.CRX", 448, 400, &system_goto_, error)) return false;
        dcpc_ = loaded_ = true;
        dcas_ = dcas_game;
        page_ = std::clamp(page_, 0, page_count() - 1);
        return true;
    }
    if(dc2pc_) {
        if(!read_crx(data_dir,"save_BG00.CRX",800,600,&save_back,error) ||
           !read_crx(data_dir,"load_BG00.CRX",800,600,&load_back,error) ||
           !read_crx(data_dir,"saveandload_chip00.CRX",576,288,&chip,error) ||
           !read_crx(data_dir,"charactericom.CRX",896,480,&system_goto,error) ||
           !read_crx(data_dir,"common_load_chip00.CRX",456,272,&common_chip_,error))return false;
        if((dc2ty_ || dc2fl_ || dc2sc_) &&
           (!read_crx(data_dir,"save_BG01.CRX",800,600,&save_back_later_,error) ||
            !read_crx(data_dir,"load_BG01.CRX",800,600,&load_back_later_,error)))return false;
        save_back_=std::move(save_back);load_back_=std::move(load_back);
        chip_=std::move(chip);system_goto_=std::move(system_goto);loaded_=true;return true;
    }
    if (dc2dm_ || dc3pp_) {
        dc4scene::Image save_back_later, load_back_later;
        const int bg_h = dc3pp_ ? 600 : 576;
        const int chip_w = dc3pp_ ? 1008 : 1340;
        if (!read_crx(data_dir, "SAVE_BACK.CRX", 1024, bg_h, &save_back, error) ||
            !read_crx(data_dir, "LOAD_BACK.CRX", 1024, bg_h, &load_back, error) ||
            !read_crx(data_dir, "SAVE_BACK02.CRX", 1024, bg_h, &save_back_later, error) ||
            !read_crx(data_dir, "LOAD_BACK02.CRX", 1024, bg_h, &load_back_later, error) ||
            !read_crx(data_dir, "SL_CHIP.CRX", chip_w, 568, &chip, error) ||
            (!dc3pp_ && !read_crx(data_dir, "GOTO.CRX", 598, 150, &system_goto, error))) return false;
        save_back_ = std::move(save_back);
        load_back_ = std::move(load_back);
        save_back_later_ = std::move(save_back_later);
        load_back_later_ = std::move(load_back_later);
        chip_ = std::move(chip);
        system_goto_ = std::move(system_goto);
        loaded_ = true;
        return true;
    }
    if (dc3wy_) {
        if (!read_crx(data_dir, "SAVEBACK.CRX", 1024, 576, &save_back, error) ||
            !read_crx(data_dir, "LOADBACK.CRX", 1024, 576, &load_back, error) ||
            !read_crx(data_dir, "SLCHIP.CRX", 960, 650, &chip, error) ||
            !read_crx(data_dir, "SYSTEMGOTO.CRX", 540, 248, &system_goto, error)) return false;
        save_back_ = std::move(save_back);
        load_back_ = std::move(load_back);
        chip_ = std::move(chip);
        system_goto_ = std::move(system_goto);
        loaded_ = true;
        return true;
    }
    if (!read_crx(data_dir, "SAVEBACK.CRX", 1280, 720, &save_back, error) ||
        !read_crx(data_dir, "LOADBACK.CRX", 1280, 720, &load_back, error) ||
        !read_crx(data_dir, dalsegno_ ? "SAVELOADCHIP.CRX" : "SLCHIP.CRX",
                  dalsegno_ ? 940 : 447, dalsegno_ ? 601 : 627, &chip, error) ||
        !read_crx(data_dir, "SYSTEMGOTO.CRX", dalsegno_ ? 472 : 530,
                  dalsegno_ ? 230 : 132, &system_goto, error)) return false;
    save_back_ = std::move(save_back);
    load_back_ = std::move(load_back);
    chip_ = std::move(chip);
    system_goto_ = std::move(system_goto);
    loaded_ = true;
    return true;
}

int SaveScreen::page_count() const {
    if (dcpc_) {
        const int native_slots = kPageCount * kDcpcRows - kDcpcSpecialRows;
        for (int index = kSlotCount - 1; index >= native_slots; --index) {
            if (occupied_[size_t(index)]) return (index + kDcpcSpecialRows) / kDcpcRows + 1;
        }
    }
    if (dc3pp_) return (occupied_[98] || occupied_[99]) ? 11 : kPageCount;
    if (dc3wy_) return occupied_[99] ? 11 : kPageCount;
    return dc2dm_ && (occupied_[97] || occupied_[98] || occupied_[99]) ? 11 : kPageCount;
}

void SaveScreen::set_mode(SaveMode mode) {
    cancel_confirm();
    mode_ = mode == SaveMode::Load ? SaveMode::Load : SaveMode::Save;
    cancel_pointer();
}

void SaveScreen::set_page(int page) {
    cancel_confirm();
    page_ = std::clamp(page, 0, page_count() - 1);
    cancel_pointer();
}

void SaveScreen::change_page(int delta) {
    const int count = page_count();
    set_page((page_ + delta % count + count) % count);
}

void SaveScreen::set_shortcuts(bool latest, bool automatic, bool quick) {
    latest_ = latest;
    automatic_ = automatic;
    quick_ = quick;
    cancel_pointer();
}

void SaveScreen::set_navigation(bool config, bool title, bool quit) {
    config_ = config;
    title_ = title;
    quit_ = quit;
    cancel_pointer();
}

void SaveScreen::set_slot_occupied(int index, bool occupied) {
    if (index < 0 || index >= slot_count()) return;
    occupied_[size_t(index)] = occupied;
    if (page_ >= page_count()) set_page(page_count() - 1);
    if (!occupied && mode_ == SaveMode::Load && pressed_.type == SaveActionType::Slot &&
        pressed_.index == index) cancel_pointer();
}

int SaveScreen::slot_index(int page, int visible_index) {
    if (page < 0 || page >= kPageCount || visible_index < 0 || visible_index >= kSlotsPerPage)
        return -1;
    return page * kSlotsPerPage + visible_index;
}

int SaveScreen::dc2pc_slot_index(int visible) const {
    const bool paged_later = dc2ty_ || dc2fl_ || dc2sc_;
    if (visible < 0 || visible >= 5 || ((!paged_later || page_ == 0) && visible < 2)) return -1;
    // TY/FL/SC reserve Quick/New only on page one: three manual rows, then nine pages of five.
    return page_ * (paged_later ? 5 : 3) + visible - 2;
}

int SaveScreen::dc2dm_slot_index(int visible) const {
    // DC2DM reserves Quick/Auto/New (3); DC3PP reserves Auto/New (2) on page 1.
    const int reserved = dc3pp_ ? 2 : 3;
    const int index = page_ * kSlotsPerPage + visible - reserved;
    return index >= 0 && index < slot_count() ? index : -1;
}

int SaveScreen::dc3wy_slot_index(int visible) const {
    // DC3DD has a dedicated QLOAD button on the left so all 10 cards on page 1 are manual slots;
    // DC3WY reserves page 1 slot 0 for Quick Save Data.
    const int offset = dc3dd_ ? 0 : 1;
    const int index = page_ * kSlotsPerPage + visible - offset;
    return visible >= 0 && visible < kSlotsPerPage && index >= 0 && index < slot_count() ? index : -1;
}

int SaveScreen::dcpc_slot_index(int visible) const {
    const int index = page_ * kDcpcRows + visible - kDcpcSpecialRows;
    return visible >= 0 && visible < kDcpcRows && index >= 0 && index < slot_count() ? index : -1;
}

SaveAction SaveScreen::visible_slot_action(int visible) const {
    if (visible < 0 || visible >= kSlotsPerPage) return {};
    if (dcpc_ && page_ == 0 && visible < kDcpcSpecialRows) {
        if (mode_ != SaveMode::Load) return {};
        if (visible == 0) return automatic_ ? SaveAction{SaveActionType::AutoLoad} : SaveAction{};
        return latest_ ? SaveAction{SaveActionType::LatestLoad} : SaveAction{};
    }
    if (dalsegno_ && page_ == 0 && visible < 3) {
        if (visible == 2 && mode_ == SaveMode::Save) return {SaveActionType::QuickSave};
        if (mode_ != SaveMode::Load) return {};
        if (visible == 0) return latest_ ? SaveAction{SaveActionType::LatestLoad} : SaveAction{};
        if (visible == 1) return automatic_ ? SaveAction{SaveActionType::AutoLoad} : SaveAction{};
        return quick_ ? SaveAction{SaveActionType::QuickLoad} : SaveAction{};
    }
    if (dc3wy_ && !dc3dd_ && page_ == 0 && visible == 0) {
        if (mode_ == SaveMode::Save) return {SaveActionType::QuickSave};
        return quick_ ? SaveAction{SaveActionType::QuickLoad} : SaveAction{};
    }
    if (dc3pp_ && page_ == 0 && visible < 2) {
        if (mode_ != SaveMode::Load) return {};
        if (visible == 0) return automatic_ ? SaveAction{SaveActionType::AutoLoad} : SaveAction{};
        return latest_ ? SaveAction{SaveActionType::LatestLoad} : SaveAction{};
    }
    if ((dc2dm_ && page_ == 0 && visible < 3) ||
        (dc2pc_ && (!(dc2ty_ || dc2fl_ || dc2sc_) || page_ == 0) && visible < 2)) {
        if (visible == 0) {
            if (mode_ == SaveMode::Save) return {SaveActionType::QuickSave};
            return quick_ ? SaveAction{SaveActionType::QuickLoad} : SaveAction{};
        }
        if (mode_ != SaveMode::Load) return {};
        if (dc2dm_ && visible == 1)
            return automatic_ ? SaveAction{SaveActionType::AutoLoad} : SaveAction{};
        return latest_ ? SaveAction{SaveActionType::LatestLoad} : SaveAction{};
    }
    if (dc2pc_ && visible >= 5) return {};
    const int index = dc3wy_ ? dc3wy_slot_index(visible)
        : (dc2dm_ || dc3pp_ || dalsegno_) ? dc2dm_slot_index(visible)
        : dc2pc_ ? dc2pc_slot_index(visible)
        : dcpc_ ? dcpc_slot_index(visible) : slot_index(page_, visible);
    if (index < 0 || (mode_ == SaveMode::Load && !occupied_[size_t(index)])) return {};
    return {SaveActionType::Slot, index};
}

int SaveScreen::slot_hit(int x, int y) const {
    if (dcpc_) return dcpc_slot_index(dcpc_row_at(dcpc_canvas::native_x(x), dcpc_canvas::native_y(y)));
    if (dalsegno_) {
        for (int visible = 0; visible < kSlotsPerPage; ++visible) {
            const int left = visible < 5 ? 422 : 800, top = 80 + visible % 5 * 102;
            if (contains(x, y, left, top, left + 340, top + 88)) return dc2dm_slot_index(visible);
        }
        return -1;
    }
    if (dc3wy_) {
        if (!contains(x, y, 0, 0, kWidth, kHeight)) return -1;
        const int nx = x * 4 / 5, ny = y * 4 / 5;
        for (int visible = 0; visible < kSlotsPerPage; ++visible) {
            const int left = visible < 5 ? 248 : 584;
            const int top = 60 + (visible % 5) * 84;
            if (contains(nx, ny, left, top, left + 332, top + 75))
                return dc3wy_slot_index(visible);
        }
        return -1;
    }
    if (dc2dm_ || dc3pp_) {
        if (!contains(x, y, 0, 0, kWidth, kHeight)) return -1;
        const int nx = x * 4 / 5, ny = y * 4 / 5;
        const int top_y = dc3pp_ ? 96 : 80;
        for (int visible = 0; visible < kSlotsPerPage; ++visible) {
            const int left = visible < 5 ? 248 : 584;
            const int top = top_y + visible % 5 * 84;
            if (contains(nx, ny, left, top, left + 336, top + 84))
                return dc2dm_slot_index(visible);
        }
        return -1;
    }
    if(dc2pc_) {
        const int nx=int(std::floor((x-160)/1.2)),ny=int(std::floor(y/1.2));
        for(int row=0;row<5;++row)if(contains(nx,ny,444,97+row*85,732,169+row*85))return dc2pc_slot_index(row);
        return -1;
    }
    for (int visible = 0; visible < kSlotsPerPage; ++visible) {
        const int left = visible < 5 ? 152 : 617;
        const int top = 95 + (visible % 5) * 117;
        if (contains(x, y, left, top, left + 450, top + 106))
            return slot_index(page_, visible);
    }
    return -1;
}

SaveAction SaveScreen::dcpc_hit_test(int x, int y) const {
    const int nx = dcpc_canvas::native_x(x), ny = dcpc_canvas::native_y(y);
    if (contains(nx, ny, 280, 520, 400, 552)) return {SaveActionType::Back};
    const int button = dcpc_page_button_at(nx, ny);
    if (button < 0 || (dcws_ && (button == 0 || button == 3)))
        return visible_slot_action(dcpc_row_at(nx, ny));
    const int count = page_count(), target = page_ + kDcpcPageButtons[button].step;
    return {SaveActionType::Page, target < 0 ? count - 1 : target >= count ? 0 : target};
}

SaveAction SaveScreen::dc3wy_hit_test(int x, int y) const {
    const int nx = x * 4 / 5, ny = y * 4 / 5;
    if (!dc3dd_ && page_ == 0 && contains(nx, ny, 248, 60, 580, 135)) {
        if (mode_ == SaveMode::Save) return {SaveActionType::QuickSave};
        return quick_ ? SaveAction{SaveActionType::QuickLoad} : SaveAction{};
    }
    if (mode_ == SaveMode::Load) {
        if (dc3dd_) {
            if (latest_ && contains(nx, ny, 72, 90, 236, 146)) return {SaveActionType::LatestLoad};
            if (automatic_ && contains(nx, ny, 72, 146, 236, 202)) return {SaveActionType::AutoLoad};
            if (quick_ && contains(nx, ny, 72, 202, 236, 258)) return {SaveActionType::QuickLoad};
        } else {
            if (latest_ && contains(nx, ny, 52, 128, 126, 164)) return {SaveActionType::LatestLoad};
            if (automatic_ && contains(nx, ny, 140, 128, 214, 164)) return {SaveActionType::AutoLoad};
        }
    }
    if (contains(nx, ny, 52, 460, 131, 504))
        return {SaveActionType::Page, (page_ + page_count() - 1) % page_count()};
    if (contains(nx, ny, 160, 460, 239, 504))
        return {SaveActionType::Page, (page_ + 1) % page_count()};
    if (contains(nx, ny, 912, 518, 1022, 574)) return {SaveActionType::Back};
    for (int i = 0; i < 5; ++i) {
        if (!contains(nx, ny, 308 + i * 108, 524, 416 + i * 108, 572)) continue;
        if (i == 0) return mode_ != SaveMode::Save ? SaveAction{SaveActionType::Mode, 0} : SaveAction{};
        if (i == 1) return mode_ != SaveMode::Load ? SaveAction{SaveActionType::Mode, 1} : SaveAction{};
        if (i == 2 && config_) return {SaveActionType::Config};
        if (i == 3 && title_) return {SaveActionType::Title};
        if (i == 4 && quit_) return {SaveActionType::Quit};
    }
    return {};
}

SaveAction SaveScreen::hit_test(int x, int y) const {
    if (!contains(x, y, 0, 0, kWidth, kHeight)) return {};
    if (dcpc_) return dcpc_hit_test(x, y);
    const int slot = slot_hit(x, y);
    if (slot >= 0 && (mode_ == SaveMode::Save || occupied_[size_t(slot)]))
        return {SaveActionType::Slot, slot};
    if (dc3wy_) return dc3wy_hit_test(x, y);
    if (dalsegno_) {
        if (page_ == 0) {
            for (int row = 0; row < 3; ++row)
                if (contains(x, y, 422, 80 + row * 102, 762, 168 + row * 102)) return visible_slot_action(row);
        }
        if (contains(x, y, 34, 554, 94, 610)) return {SaveActionType::Page, (page_ + 9) % 10};
        if (contains(x, y, 306, 554, 366, 610)) return {SaveActionType::Page, (page_ + 1) % 10};
        if (contains(x, y, 1234, 598, 1280, 642)) return {SaveActionType::Back};
        for (int i = 0; i < 5; ++i) {
            if (!contains(x, y, 686 + i * 119, 664, 804 + i * 119, 710)) continue;
            if (i < 2) return i != (mode_ == SaveMode::Save ? 0 : 1) ? SaveAction{SaveActionType::Mode, i} : SaveAction{};
            if (i == 2 && config_) return {SaveActionType::Config};
            if (i == 3 && title_) return {SaveActionType::Title};
            if (i == 4 && quit_) return {SaveActionType::Quit};
        }
        return {};
    }
    if (dc2dm_ || dc3pp_) {
        const int nx = x * 4 / 5, ny = y * 4 / 5;
        if (dc3pp_) {
            if (page_ == 0 && mode_ == SaveMode::Load) {
                if (automatic_ && contains(nx, ny, 248, 96, 584, 180)) return {SaveActionType::AutoLoad};
                if (latest_ && contains(nx, ny, 248, 180, 584, 264)) return {SaveActionType::LatestLoad};
            }
        } else {
            if (page_ == 0 && contains(nx, ny, 248, 80, 584, 164) &&
                (mode_ == SaveMode::Save || quick_))
                return {mode_ == SaveMode::Save ? SaveActionType::QuickSave : SaveActionType::QuickLoad};
            if (page_ == 0 && mode_ == SaveMode::Load) {
                if (automatic_ && contains(nx, ny, 248, 164, 584, 248)) return {SaveActionType::AutoLoad};
                if (latest_ && contains(nx, ny, 248, 248, 584, 332)) return {SaveActionType::LatestLoad};
            }
        }
        if (contains(nx, ny, 52, 460, 128, 504))
            return {SaveActionType::Page, (page_ + page_count() - 1) % page_count()};
        if (contains(nx, ny, 160, 460, 236, 504))
            return {SaveActionType::Page, (page_ + 1) % page_count()};
        const int back_y = dc3pp_ ? 492 : 448;
        if (contains(nx, ny, 924, back_y, 1008, back_y + 68)) return {SaveActionType::Back};
        if (dc3pp_) return {};
        if (mode_ != SaveMode::Save && contains(nx, ny, 352, 522, 472, 572))
            return {SaveActionType::Mode, 0};
        if (mode_ != SaveMode::Load && contains(nx, ny, 474, 522, 594, 572))
            return {SaveActionType::Mode, 1};
        if (config_ && contains(nx, ny, 596, 522, 716, 572)) return {SaveActionType::Config};
        if (title_ && contains(nx, ny, 718, 522, 838, 572)) return {SaveActionType::Title};
        if (quit_ && contains(nx, ny, 840, 522, 960, 572)) return {SaveActionType::Quit};
        return {};
    }
    if(dc2pc_) {
        const int nx=int(std::floor((x-160)/1.2)),ny=int(std::floor(y/1.2));
        if(contains(nx,ny,171,437,243,477))return {SaveActionType::Page,(page_+9)%10};
        if(contains(nx,ny,280,437,352,477))return {SaveActionType::Page,(page_+1)%10};
        if(contains(nx,ny,233,531,345,563))return {SaveActionType::Back};
        if(!(dc2ty_ || dc2fl_ || dc2sc_) || page_==0) {
            if(contains(nx,ny,444,97,732,169) && (mode_==SaveMode::Save || quick_))return {mode_==SaveMode::Save?SaveActionType::QuickSave:SaveActionType::QuickLoad};
            if(contains(nx,ny,444,182,732,254) && mode_==SaveMode::Load && latest_)return {SaveActionType::LatestLoad};
        }
        return {};
    }
    if (contains(x, y, 772, 28, 798, 56))
        return {SaveActionType::Page, (page_ + kPageCount - 1) % kPageCount};
    if (contains(x, y, 1234, 28, 1260, 56))
        return {SaveActionType::Page, (page_ + 1) % kPageCount};
    for (int page = 0; page < kPageCount; ++page) {
        if (page != page_ && contains(x, y, 802 + 43 * page, 20, 845 + 43 * page, 60))
            return {SaveActionType::Page, page};
    }
    if (contains(x, y, 1160, 628, 1286, 684)) return {SaveActionType::Back, -1};
    if (mode_ == SaveMode::Load) {
        if (automatic_ && contains(x, y, 348, 12, 467, 63)) return {SaveActionType::AutoLoad, -1};
        if (latest_ && contains(x, y, 476, 12, 595, 63)) return {SaveActionType::LatestLoad, -1};
        if (quick_ && contains(x, y, 604, 12, 723, 63)) return {SaveActionType::QuickLoad, -1};
    }
    if (mode_ != SaveMode::Save && contains(x, y, 724, 686, 830, 719))
        return {SaveActionType::Mode, 0};
    if (mode_ != SaveMode::Load && contains(x, y, 833, 686, 939, 719))
        return {SaveActionType::Mode, 1};
    if (config_ && contains(x, y, 942, 686, 1048, 719)) return {SaveActionType::Config, -1};
    if (title_ && contains(x, y, 1051, 686, 1157, 719)) return {SaveActionType::Title, -1};
    if (quit_ && contains(x, y, 1160, 686, 1266, 719)) return {SaveActionType::Quit, -1};
    return {};
}

int SaveScreen::control_id(int x, int y) const {
    const SaveAction action = hit_test(x, y);
    if (action.type == SaveActionType::None) return 0;
    if (action.type == SaveActionType::Slot) return 1 + action.index;
    if (action.type == SaveActionType::Page) {
        if (dcpc_) return 101 + dcpc_page_button_at(dcpc_canvas::native_x(x), dcpc_canvas::native_y(y));
        if (dalsegno_) return x < 190 ? 101 : 102;
        if (dc2dm_ || dc3pp_) return x < 160 ? 101 : 102;
        if (contains(x, y, 772, 28, 798, 56)) return 101;
        if (contains(x, y, 1234, 28, 1260, 56)) return 102;
        return 110 + action.index;
    }
    if (action.type == SaveActionType::Mode) return 130 + action.index;
    return 140 + int(action.type);
}

void SaveScreen::pointer_down(int x, int y) {
    if (confirm_dialog_.active()) {
        confirm_dialog_.pointer_down(x, y);
        return;
    }
    if(choosing_icon_){pressed_icon_=icon_hit(x,y);pressed_=hit_test(x,y);pointer_held_=true;return;}
    pressed_ = hit_test(x, y);
    pressed_control_ = control_id(x, y);
    pointer_held_ = true;
}

SaveAction SaveScreen::pointer_up(int x, int y) {
    if (confirm_dialog_.active()) {
        const ConfirmResult res = confirm_dialog_.pointer_up(x, y);
        if (res == ConfirmResult::Yes) {
            return finish_confirmation(true);
        } else if (res == ConfirmResult::No) {
            return finish_confirmation(false);
        }
        return {};
    }
    if(choosing_icon_) {
        const int icon=icon_hit(x,y);
        const bool accepted=pointer_held_ && icon>=0 && icon==pressed_icon_;
        const bool back=pointer_held_ && pressed_.type==SaveActionType::Back && hit_test(x,y).type==SaveActionType::Back;
        pointer_held_=false;pressed_icon_=-1;pressed_={};
        if(accepted) {
            selected_icon_=icon;
            const bool occupied=pending_action_.type==SaveActionType::QuickSave?quick_:occupied_[size_t(pending_action_.index)];
            const auto kind = occupied && !dcpc_ ? ConfirmKind::Overwrite : ConfirmKind::Save;
            if(!confirm_enabled_ || !confirm_dialog_.open(kind))
                return finish_confirmation(true);
        } else if(back) {
            cancel_confirm();
        }
        return {};
    }
    const SaveAction released = hit_test(x, y);
    const bool accepted = pointer_held_ && pressed_.type != SaveActionType::None &&
                          pressed_control_ == control_id(x, y) &&
                          same_action(pressed_, released);
    cancel_pointer();
    if (!accepted) return {};
    return activate(released);
}

SaveAction SaveScreen::answer_confirmation(bool yes) {
    if(!confirming())return {};
    confirm_dialog_.answer(yes);return finish_confirmation(yes);
}
SaveAction SaveScreen::finish_confirmation(bool yes) {
    auto action=pending_action_;pending_action_={};
    choosing_icon_=false;
    if(!yes){selected_icon_=-1;return {};}
    if(action.type==SaveActionType::Slot&&mode_==SaveMode::Load&&
       (action.index<0||action.index>=slot_count()||!occupied_[size_t(action.index)]))return {};
    if((action.type==SaveActionType::QuickLoad&&!quick_)||
       (action.type==SaveActionType::LatestLoad&&!latest_)||
       (action.type==SaveActionType::AutoLoad&&!automatic_))return {};
    return action;
}

SaveAction SaveScreen::activate(SaveAction released) {
    if(confirming() || choosing_icon_)return {};
    if(released.type==SaveActionType::Slot &&
       (released.index<0||released.index>=slot_count()||
        (mode_==SaveMode::Load&&!occupied_[size_t(released.index)])))return {};
    if((released.type==SaveActionType::QuickLoad&&!quick_)||
       (released.type==SaveActionType::LatestLoad&&!latest_)||
       (released.type==SaveActionType::AutoLoad&&!automatic_))return {};
    if (released.type == SaveActionType::Page) set_page(released.index);
    if (released.type == SaveActionType::Mode)
        set_mode(released.index == 1 ? SaveMode::Load : SaveMode::Save);
    if((dc2pc_ || (dcpc_ && !dcws_)) && mode_==SaveMode::Save &&
       (released.type==SaveActionType::Slot || released.type==SaveActionType::QuickSave)) {
        cancel_pointer();pending_action_=released;choosing_icon_=true;selected_icon_=-1;return {};
    }

    ConfirmKind kind=ConfirmKind::Count;
    if(released.type==SaveActionType::Slot)kind=mode_==SaveMode::Load?ConfirmKind::Load:
        occupied_[size_t(released.index)]?ConfirmKind::Overwrite:ConfirmKind::Save;
    else if(released.type==SaveActionType::QuickLoad)kind=ConfirmKind::QuickLoad;
    else if(released.type==SaveActionType::QuickSave)kind=quick_?ConfirmKind::Overwrite:ConfirmKind::Save;
    else if(released.type==SaveActionType::LatestLoad||released.type==SaveActionType::AutoLoad)kind=ConfirmKind::Load;
    else if(released.type==SaveActionType::Title)kind=ConfirmKind::Title;
    else if(released.type==SaveActionType::Quit)kind=ConfirmKind::Quit;
    if(confirm_enabled_&&kind!=ConfirmKind::Count){
        confirm_dialog_.set_language(language_);
        if(confirm_dialog_.open(kind)){pending_action_=released;return {};}
    }
    return released;
}

void SaveScreen::cancel_pointer() {
    pressed_ = {};
    pressed_control_ = 0;
    pointer_held_ = false;
    pressed_icon_=-1;
    if (!confirm_dialog_.active() && !choosing_icon_) pending_action_ = {};
    confirm_dialog_.cancel_pointer();
}

void SaveScreen::draw(const std::vector<SaveSlot>& slots, int mouse_x, int mouse_y,
                      bool down, const dc4scene::FontRenderer& font,
                      std::vector<uint8_t>* frame) const {
    if (!frame) return;
    if (dcpc_) { draw_dcpc(slots, mouse_x, mouse_y, down, font, frame); return; }
    if (dalsegno_) { draw_dalsegno(slots, mouse_x, mouse_y, down, font, frame); return; }
    if (dc3wy_) { draw_dc3wy(slots, mouse_x, mouse_y, down, font, frame); return; }
    if (dc2dm_ || dc3pp_) { draw_dc2dm(slots, mouse_x, mouse_y, down, font, frame); return; }
    if(dc2pc_ && loaded_){draw_dc2pc(slots,mouse_x,mouse_y,down,font,frame);return;}
    if (frame->size() != kFrameBytes || !loaded_) {
        frame->resize(kFrameBytes);
        fill_rect(0, 0, kWidth, kHeight, 0x042344, frame);
    }
    if (loaded_) {
        const auto& background = mode_ == SaveMode::Save ? save_back_ : load_back_;
        blit(background, 0, 0, kWidth, kHeight, 0, 0, frame);
    } else {
        draw_text(font, dc4::translate_ui(mode_ == SaveMode::Save ? u"SAVE" : u"LOAD"), 12, 10, 300, 40, frame);
        draw_text(font, dc4::translate_ui(u"Save/Load artwork unavailable"), 22, 686, 660, 18, frame);
    }

    const SaveAction hovered = hit_test(mouse_x, mouse_y);
    const auto state = [&](SaveAction action) {
        if (action.type == SaveActionType::None || !same_action(action, hovered)) return 0;
        return down && (!pointer_held_ || same_action(pressed_, action)) ? 2 : 1;
    };

    const bool previous_hover = contains(mouse_x, mouse_y, 772, 28, 798, 56);
    const bool next_hover = contains(mouse_x, mouse_y, 1234, 28, 1260, 56);
    if (loaded_) {
        blit(chip_, previous_hover ? 28 : 2, 294, previous_hover ? 24 : 25, 30,
             previous_hover ? 773 : 772, 28, frame);
        blit(chip_, next_hover ? 78 : 53, 294, next_hover ? 24 : 25, 30, 1234, 28, frame);
    } else {
        draw_text(font, u"<", 773, 28, 24, 24, frame);
        draw_text(font, u">", 1234, 28, 24, 24, frame);
    }
    for (int page = 0; page < kPageCount; ++page) {
        const int x = 802 + page * 43;
        const bool selected = page == page_ || contains(mouse_x, mouse_y, x, 20, x + 43, 60);
        if (loaded_)
            blit(chip_, kPageSourceX[page], selected ? 246 : 206, kPageWidth[page],
                 selected ? 43 : 40, x, 20, frame);
        else {
            fill_rect(x, 20, 41, 40, selected ? 0xE68D12 : 0x12628D, frame);
            draw_text(font, page_label(page), x + 9, 24, 30, 26, frame);
        }
    }

    for (int visible = 0; visible < kSlotsPerPage; ++visible) {
        const int index = slot_index(page_, visible);
        const SaveSlot* slot = size_t(index) < slots.size() ? &slots[size_t(index)] : nullptr;
        const bool occupied = slot && slot->occupied;
        const bool active = (mode_ == SaveMode::Save || occupied) &&
                            state({SaveActionType::Slot, index}) != 0;
        const int x = visible < 5 ? 152 : 617;
        const int y = 95 + (visible % 5) * 117;
        if (loaded_) {
            // Native 0x40B6F0 uses the same (2,21)-(449,126) pink row for all
            // three states. SLCHIP is 447px wide, so clip its last two pixels.
            blit(chip_, 2, 21, 447, 105, x, y, frame);
            blit(chip_, active ? 148 : 16, 127, 129, 75, x + 14, y + 14, frame);
        } else {
            fill_rect(x, y, 450, 106, active ? 0x965F87 : 0x664361, frame);
            fill_rect(x + 14, y + 14, 129, 75, active ? 0x00D5EC : 0xC955A2, frame);
            fill_rect(x + 16, y + 16, 125, 71, 0x183045, frame);
        }
        if (occupied) draw_thumbnail(slot->thumbnail, x + 16, y + 16, frame);
        // sub_436280 doubles the native logical text coordinates (80,6)
        // and (80,25). Excerpts stand in for the original chapter-name table.
        const std::u16string timestamp = occupied && !slot->timestamp.empty()
            ? slot->timestamp : u"---- --/-- --:--:--";
        const std::u16string raw_excerpt = occupied
            ? (slot->excerpt.empty() ? u"Saved data" : slot->excerpt) : u"No Data";
        const std::u16string excerpt = dc4::translate_ui(raw_excerpt);
        // Native GDI text origin includes nine pixels before this font
        // renderer's baseline. Verified against the supplied LOAD capture.
        draw_text(font, timestamp, x + 160, y + 12 + 9, 270, occupied ? 18 : 20, frame);
        draw_text(font, excerpt, x + 160, y + 50 + 9, 270,
                  occupied ? occupied_excerpt_size(excerpt) : 20, frame);
    }

    const SaveActionType shortcut_types[] = {SaveActionType::AutoLoad,
        SaveActionType::LatestLoad, SaveActionType::QuickLoad};
    const bool shortcut_enabled[] = {automatic_, latest_, quick_};
    const char16_t* shortcut_labels[] = {u"AUTO", u"NEW", u"QLOAD"};
    for (int i = 0; i < 3; ++i) {
        const int x = 348 + i * 128;
        const bool enabled = mode_ == SaveMode::Load && shortcut_enabled[i];
        const int current = enabled ? state({shortcut_types[i], -1}) : 0;
        if (loaded_) {
            if (enabled)
                blit(chip_, 2 + i * 128, current ? 379 : 325, i == 2 ? 120 : 119, 53, x, 12, frame);
            else
                blit(chip_, i * 120, 576, 119, 51, x, 12, frame);
        } else {
            fill_rect(x, 12, 119, 51, !enabled ? 0x606975 : current ? 0xCA870F : 0x9A507E, frame);
            draw_text(font, dc4::translate_ui(std::u16string(shortcut_labels[i])), x + 12, 24, 100, 24, frame);
        }
    }

    const bool back_hover = state({SaveActionType::Back, -1}) != 0;
    if (loaded_)
        blit(chip_, back_hover ? 103 : 0, 431, 102, 38, 1160, 628, frame);
    else {
        fill_rect(1160, 628, 102, 38, back_hover ? 0xBE850A : 0x12628D, frame);
        draw_text(font, dc4::translate_ui(u"Back"), 1172, 631, 90, 24, frame);
    }

    const SaveAction footer_actions[] = {{SaveActionType::Mode, 0}, {SaveActionType::Mode, 1},
        {SaveActionType::Config, -1}, {SaveActionType::Title, -1}, {SaveActionType::Quit, -1}};
    const bool footer_enabled[] = {true, true, config_, title_, quit_};
    const char16_t* footer_labels[] = {u"SAVE", u"LOAD", u"CONFIG", u"TITLE", u"END"};
    for (int i = 0; i < 5; ++i) {
        const int x = 724 + i * 109;
        const bool selected = i == (mode_ == SaveMode::Save ? 0 : 1);
        const int current = state(footer_actions[i]);
        const int sy = !footer_enabled[i] ? 99 : selected ? 66 : current * 33;
        if (loaded_)
            blit(system_goto_, i * 106, sy, 106, 33, x, 686, frame);
        else {
            fill_rect(x, 686, 106, 33, !footer_enabled[i] ? 0x606975 :
                      selected || current == 2 ? 0x00AFCB : current ? 0x133E94 : 0x2767BF, frame);
            draw_text(font, dc4::translate_ui(std::u16string(footer_labels[i])), x + 10, 689, 96, 22, frame);
        }
    }

    if (confirm_dialog_.active()) {
        confirm_dialog_.draw(mouse_x, mouse_y, down, font, frame);
    }
}

void SaveScreen::draw_dalsegno(const std::vector<SaveSlot>& slots, int mx, int my, bool down,
                             const dc4scene::FontRenderer& font, std::vector<uint8_t>* frame) const {
    if (frame->size() != kFrameBytes || !loaded_) {
        frame->resize(kFrameBytes);
        fill_rect(0, 0, kWidth, kHeight, 0x052E83, frame);
    }
    if (loaded_) blit(mode_ == SaveMode::Save ? save_back_ : load_back_, 0, 0, 1280, 720, 0, 0, frame);
    const SaveAction hovered = confirming() ? SaveAction{} : hit_test(mx, my);
    const auto active = [&](SaveAction action) {
        return action.type != SaveActionType::None && same_action(action, hovered);
    };
    for (int visible = 0; visible < kSlotsPerPage; ++visible) {
        const int x = visible < 5 ? 422 : 800, y = 80 + visible % 5 * 102;
        const bool special = page_ == 0 && visible < 3;
        const int index = dc2dm_slot_index(visible);
        const SaveSlot* slot = special ? (visible == 0 ? &latest_slot_ : visible == 1 ? &auto_slot_ : &quick_slot_)
            : index >= 0 && size_t(index) < slots.size() ? &slots[size_t(index)] : nullptr;
        const bool occupied = slot && slot->occupied;
        const bool hover = active(visible_slot_action(visible));
        const bool has_preview_box = dalsegno_if_ && (!special || visible == 2);
        if (loaded_) blit(chip_, hover ? 532 : 190, special ? 185 + visible * 89 : 452, 340, 89, x, y, frame);
        else {
            fill_rect(x, y, 340, 89, hover ? 0xB600D4 : 0x063EA8, frame);
            const char16_t* labels[] = {u"Latest Save Data", u"Auto Save Data", u"Quick Save Data"};
            draw_text(font, special ? labels[visible] : u"Data", x + 8, y + 4, 320, 16, frame);
            if (has_preview_box) fill_rect(x + 7, y + 37, 64, 36, 0xFFFFFF, frame);
        }
        if (has_preview_box && occupied) {
            draw_scaled_thumbnail(slot->thumbnail, x + 7, y + 37, 64, 36, frame);
        }
        const int text_x = has_preview_box ? x + 80 : x + 48;
        const int text_w = has_preview_box ? 250 : 282;
        draw_text(font, occupied && !slot->timestamp.empty() ? slot->timestamp : u"---- --/-- --:--:--",
                  text_x, y + 36, text_w, 18, frame, 0xFFFFFF, 0x000000);
        draw_text(font, occupied ? (slot->excerpt.empty() ? dc4::translate_ui(u"Saved data") : slot->excerpt)
                  : dc4::translate_ui(u"No Data"), text_x, y + 61, text_w, 18, frame, 0xFFFFFF, 0x000000);
    }
    const bool previous = active({SaveActionType::Page, (page_ + 9) % 10});
    const bool next = active({SaveActionType::Page, (page_ + 1) % 10});
    if (loaded_) {
        blit(chip_, previous ? 310 : 190, 541, 60, 56, 34, 554, frame);
        blit(chip_, next ? 370 : 250, 541, 60, 56, 306, 554, frame);
        blit(chip_, 430 + ((page_ + 1) / 10) * 48, 541, 48, 60, 110, 468, frame);
        blit(chip_, 430 + ((page_ + 1) % 10) * 48, 541, 48, 60, 146, 468, frame);
        blit(chip_, 688, 0, 28, 36, 196, 518, frame);
        blit(chip_, 660, 0, 28, 36, 224, 518, frame);
        blit(chip_, active({SaveActionType::Back}) ? 708 : 660, 36, 48, 44, 1234, 598, frame);
    } else {
        const auto pages = (page_ < 9 ? "0" : "") + std::to_string(page_ + 1) + "/10";
        draw_text(font, std::u16string(pages.begin(), pages.end()), 110, 480, 180, 36, frame);
        draw_text(font, u"Prev.", 34, 566, 60, 18, frame);
        draw_text(font, u"Next", 306, 566, 60, 18, frame);
        draw_text(font, dc4::translate_ui(u"Back"), 1234, 608, 46, 16, frame);
    }
    const SaveAction actions[] = {{SaveActionType::Mode, 0}, {SaveActionType::Mode, 1},
        {SaveActionType::Config}, {SaveActionType::Title}, {SaveActionType::Quit}};
    const bool enabled[] = {true, true, config_, title_, quit_};
    const char16_t* names[] = {u"SAVE", u"LOAD", u"CONFIG", u"TITLE", u"END"};
    for (int i = 0; i < 5; ++i) {
        const int x = 686 + i * 119;
        const bool selected = i == (mode_ == SaveMode::Save ? 0 : 1);
        const int sx = !enabled[i] || selected && i == 0 ? 354 : selected ? 236 : active(actions[i]) ? 118 : 0;
        if (loaded_) blit(system_goto_, sx, i * 46, 118, 46, x, 664, frame);
        else {
            fill_rect(x, 664, 118, 46, !enabled[i] ? 0x606975 : selected || active(actions[i]) ? 0xE900A8 : 0xC88A00, frame);
            draw_text(font, names[i], x + 8, 675, 104, 22, frame);
        }
    }
    if (confirming()) confirm_dialog_.draw(mx, my, down, font, frame);
}

void SaveScreen::draw_dc2dm(const std::vector<SaveSlot>& slots, int mx, int my, bool down,
                          const dc4scene::FontRenderer& font, std::vector<uint8_t>* frame) const {
    if (frame->size() != kFrameBytes || !loaded_) {
        frame->resize(kFrameBytes);
        fill_rect(0, 0, kWidth, kHeight, 0xFFEAF0, frame);
    }
    const auto scale = [](int value) { return (value * 5 + 2) / 4; };
    const auto native_blit = [&](const dc4scene::Image& image, int sx, int sy,
                                 int width, int height, int x, int y) {
        if (!valid_image(image)) return;
        const int dx = scale(x), dy = scale(y);
        for (int py = 0; py < scale(height); ++py) for (int px = 0; px < scale(width); ++px) {
            const int ix = sx + px * 4 / 5, iy = sy + py * 4 / 5;
            if (ix < image.w && iy < image.h && dx + px < kWidth && dy + py < kHeight)
                blend(image.rgba.data() + (size_t(iy) * image.w + ix) * 4,
                      frame->data() + (size_t(dy + py) * kWidth + dx + px) * 4);
        }
    };
    const auto label = [&](const std::u16string& text, int x, int y, int width, int size) {
        draw_text(font, text, scale(x), scale(y), scale(width), scale(size), frame, 0xAE244F, 0xFFFFFF);
    };
    if (loaded_) {
        const auto& background = mode_ == SaveMode::Save
            ? (page_ == 0 ? save_back_ : save_back_later_)
            : (page_ == 0 ? load_back_ : load_back_later_);
        native_blit(background, 0, 0, 1024, 576, 0, 0);
    } else {
        label(dc4::translate_ui(mode_ == SaveMode::Save ? u"SAVE" : u"LOAD"), 32, 24, 220, 32);
        label(dc4::translate_ui(u"Save/Load artwork unavailable"), 24, 546, 312, 14);
    }
    const SaveAction hovered = confirming() ? SaveAction{} : hit_test(mx, my);
    const auto state = [&](SaveAction action) {
        if (action.type == SaveActionType::None || !same_action(action, hovered)) return 0;
        return down && (!pointer_held_ || (same_action(pressed_, action) &&
            pressed_control_ == control_id(mx, my))) ? 2 : 1;
    };
    const int special_count = dc3pp_ ? 2 : 3;
    const int top_y = dc3pp_ ? 96 : 80;
    for (int visible = 0; visible < kSlotsPerPage; ++visible) {
        const bool special = page_ == 0 && visible < special_count;
        const int index = dc2dm_slot_index(visible);
        if (!special && index < 0) continue;
        const int x = visible < 5 ? 248 : 584, y = top_y + visible % 5 * 84;
        const SaveSlot* slot = special
            ? (dc3pp_ ? (visible == 0 ? &auto_slot_ : &latest_slot_)
                      : (visible == 0 ? &quick_slot_ : visible == 2 ? &latest_slot_ : &auto_slot_))
            : size_t(index) < slots.size() ? &slots[size_t(index)] : nullptr;
        const bool occupied = slot && slot->occupied;
        const SaveAction action = !special ? SaveAction{SaveActionType::Slot, index}
            : dc3pp_ ? SaveAction{visible == 0 ? SaveActionType::AutoLoad : SaveActionType::LatestLoad}
            : visible == 0 ? SaveAction{mode_ == SaveMode::Save ? SaveActionType::QuickSave : SaveActionType::QuickLoad}
            : SaveAction{visible == 1 ? SaveActionType::AutoLoad : SaveActionType::LatestLoad};
        const bool row_hover = !confirming() && contains(mx, my, scale(x), scale(y),
            scale(x + 336), scale(y + 84)) && (!special || (!dc3pp_ && visible == 0) || mode_ == SaveMode::Load);
        const int current = row_hover ? std::max(1, state(action)) : 0;
        if (loaded_) {
            if (!dc3pp_ && special && visible == 0)
                native_blit(chip_, 1008, current * 84, 332, 84, x, y);
            else {
                const int row = special ? (dc3pp_ ? visible : visible - 1) : 2;
                const int sy = (dc3pp_ && mode_ == SaveMode::Load && current > 0 ? row + 3 : row) * 84;
                native_blit(chip_, current * 336, sy, 336, 84, x, y);
            }
        } else {
            fill_rect(scale(x + 8), scale(y + 6), scale(320), scale(72),
                      current ? 0xFFB2C8 : 0xFFFFFF, frame);
        }
        if (!special) {
            const std::string raw_num = std::to_string(index + 1);
            const std::string number = dc3pp_
                ? std::string(raw_num.size() < 3 ? 3 - raw_num.size() : 0, '0') + raw_num
                : (index < 9 ? "0" : "") + raw_num;
            const int left = x + (dc3pp_ ? 72 : 68) - int(number.size()) * 8;
            if (loaded_) {
                for (size_t digit = 0; digit < number.size(); ++digit)
                    native_blit(chip_, 336 + (number[digit] - '0') * 16, 504, 16, 28,
                                left + int(digit) * 16, y + 25);
            } else label(std::u16string(number.begin(), number.end()), left, y + 27, 48, 24);
        } else if (!loaded_) {
            const char16_t* names[] = {u"Quick", u"Auto", u"New"};
            label(names[dc3pp_ ? visible + 1 : visible], x + 24, y + 27, 78, 18);
        }
        draw_text(font, occupied && !slot->timestamp.empty() ? dc2dm_timestamp(slot->timestamp)
                  : u"---- --/-- --:--", scale(x + 112), scale(y + 9), scale(206), scale(14), frame);
        if (occupied) {
            auto excerpt = slot->excerpt.empty() ? dc4::translate_ui(u"Saved data") : slot->excerpt;
            if (language_ != dc4::Language::Japanese)
                std::replace(excerpt.begin(), excerpt.end(), u'_', u' ');
            draw_text(font, excerpt, scale(x + 112), scale(y + 41), scale(206), scale(14), frame);
        }
    }
    const int previous = state({SaveActionType::Page, (page_ + page_count() - 1) % page_count()});
    const int next = state({SaveActionType::Page, (page_ + 1) % page_count()});
    const int back = state({SaveActionType::Back});
    const int back_y = dc3pp_ ? 492 : 448;
    if (loaded_) {
        native_blit(chip_, 0, 364 + previous * 44, 76, 44, 52, 460);
        native_blit(chip_, 76, 364 + next * 44, 76, 44, 160, 460);
        native_blit(chip_, 152, 364 + back * 68, 84, 68, 924, back_y);
        native_blit(chip_, ((page_ + 1) / 10) * 32, 252, 32, 64, 92, 336);
        native_blit(chip_, ((page_ + 1) % 10) * 32, 252, 32, 64, 124, 336);
        native_blit(chip_, (page_count() / 10) * 24, 316, 24, 48, 136, 416);
        native_blit(chip_, (page_count() % 10) * 24, 316, 24, 48, 160, 416);
    } else {
        label(u"<", 68, 466, 44, 28);
        label(u">", 176, 466, 44, 28);
        label(dc4::translate_ui(u"Back"), 934, 470, 72, 20);
        const auto pages = std::to_string(page_ + 1) + "/" + std::to_string(page_count());
        label(std::u16string(pages.begin(), pages.end()), 96, 356, 120, 28);
    }
    if (!dc3pp_) {
        const SaveAction actions[] = {{SaveActionType::Mode, 0}, {SaveActionType::Mode, 1},
            {SaveActionType::Config}, {SaveActionType::Title}, {SaveActionType::Quit}};
        const bool enabled[] = {true, true, config_, title_, quit_};
        const char16_t* names[] = {u"SAVE", u"LOAD", u"CONFIG", u"TITLE", u"END"};
        for (int i = 0; i < 5; ++i) {
            const int x = 352 + i * 122;
            const bool selected = i == (mode_ == SaveMode::Save ? 0 : 1);
            const int current = !enabled[i] || selected ? 2 : state(actions[i]);
            if (loaded_)
                native_blit(system_goto_, i * 120, current * 50, i == 4 ? 118 : 119, 50, x, 522);
            else {
                fill_rect(scale(x), scale(522), scale(119), scale(50),
                          !enabled[i] ? 0xE7CAD3 : current ? 0xFFB2C8 : 0xFFFFFF, frame);
                label(dc4::translate_ui(names[i]), x + 10, 537, 102, 18);
            }
        }
    }
    if (confirming()) confirm_dialog_.draw(mx, my, down, font, frame);
}

void SaveScreen::draw_dcpc(const std::vector<SaveSlot>& slots, int mx, int my, bool down,
                           const dc4scene::FontRenderer& font, std::vector<uint8_t>* frame) const {
    using dcpc_canvas::frame_x;
    using dcpc_canvas::frame_y;
    using dcpc_canvas::blit;
    frame->resize(kFrameBytes);
    fill_rect(0, 0, dcpc_canvas::kLeft, kHeight, 0, frame);
    fill_rect(frame_x(dcpc_canvas::kWidth), 0, dcpc_canvas::kLeft, kHeight, 0, frame);
    const bool first_page = page_ == 0;
    const auto& back = mode_ == SaveMode::Save
        ? (first_page ? save_back_ : save_back_later_)
        : (first_page ? load_back_ : load_back_later_);
    blit(back, 0, 0, dcpc_canvas::kWidth, dcpc_canvas::kHeight, 0, 0, frame);
    const bool modal = confirming() || choosing_icon_;
    const auto hovered = modal ? SaveAction{} : hit_test(mx, my);
    const int nx = dcpc_canvas::native_x(mx), ny = dcpc_canvas::native_y(my);
    const auto text = [&](const std::u16string& value, int x, int y, int width, int size,
                          uint32_t outline = 0) {
        draw_text(font, value, frame_x(x), frame_y(y), frame_y(width), size, frame, 0xFFFFFF, outline);
    };
    for (int row = 0; row < kDcpcRows; ++row) {
        const int index = dcpc_slot_index(row), y = kDcpcSlotY + row * kDcpcRowStride;
        const bool special = first_page && row < kDcpcSpecialRows;
        const SaveSlot* slot = special ? (row == 0 ? &auto_slot_ : &latest_slot_)
            : size_t(index) < slots.size() ? &slots[size_t(index)] : nullptr;
        const auto action = visible_slot_action(row);
        const bool highlight = action.type != SaveActionType::None &&
            (same_action(hovered, action) || same_action(pending_action_, action));
        if (dcws_) {
            const int sx = (special && row == 0) ? kDcpcSlotW
                : (special && row == 1) ? (highlight ? kDcpcSlotW : 0) : 0;
            const int sy = (special && row == 1) ? (kDcpcSlotH * 2)
                : (highlight ? kDcpcSlotH : 0);
            blit(chip_, sx, sy, kDcpcSlotW, kDcpcSlotH, kDcpcSlotX, y, frame);
        } else {
            blit(chip_, 0, highlight ? kDcpcSlotH : 0, kDcpcSlotW, kDcpcSlotH, kDcpcSlotX, y, frame);
        }
        if (special && !dcws_ && (dcas_ || (slot && slot->occupied)))
            text(row == 0 ? u"自動" : u"最新", 481, y + 8, 48, 25, dcas_ ? 0 : 0x14515B);
        if (!slot || !slot->occupied) continue;
        const int icon = slot->character_icon;
        if (dcws_ && !special && icon >= 0 && icon <= 16) {
            blit(chip_, 288 + (icon % 6) * 64, 144 + (icon / 6) * 64,
                 56, 56, kDcpcSlotX + 8, y + 8, frame);
        } else if (!dcws_ && !special && icon >= 0 && icon < dc4scene::kDcpcSaveIconCount) {
            blit(system_goto_, icon % kDcpcIconColumns * kDcpcIconSize,
                 icon / kDcpcIconColumns * kDcpcIconSize, kDcpcIconSize, kDcpcIconSize,
                 kDcpcSlotX, y + 8, frame);
        }
        if (slot->story_date.empty())
            text(slot->excerpt, dcws_ ? 546 : 538, y + 9, 211, 22);
        else
            text(slot->story_date, dcws_ ? 546 : 538, y + 5, 211, 28);
        std::u16string stamp = slot->timestamp;
        if (stamp.size() >= 16 && stamp[4] == u' ' && stamp[13] == u':') {
            if (dcws_) {
                auto strip_zero = [](char16_t tens, char16_t ones) {
                    std::u16string s;
                    s += (tens == u'0' ? u' ' : tens);
                    s += ones;
                    return s;
                };
                stamp = stamp.substr(0, 4) + u"年" + strip_zero(stamp[5], stamp[6]) + u"月" +
                        strip_zero(stamp[8], stamp[9]) + u"日 " +
                        strip_zero(stamp[11], stamp[12]) + u"時" +
                        strip_zero(stamp[14], stamp[15]) + u"分";
            } else if (dcas_) {
                // DCAS.exe 0x442F10 formats timestamps as 【%4d%2d/%2d %02d:%02d】.
                std::u16string mmdd = stamp.substr(5, 11);
                if (mmdd[0] == u'0') mmdd[0] = u' ';
                if (mmdd[3] == u'0') mmdd[3] = u' ';
                stamp = u"【" + stamp.substr(0, 4) + mmdd + u"】";
            } else {
                stamp = stamp.substr(5, 11);
                if (stamp[0] == u'0') stamp[0] = u' ';
                if (stamp[3] == u'0') stamp[3] = u' ';
                stamp = u"【" + stamp + u"】";
            }
        }
        if (dcws_) text(stamp, 546, y + 46, 208, 17);
        else if (dcas_) text(stamp, 542, y + 39, 208, 24);
        else text(stamp, 582, y + 40, 157, 22);
    }
    const int hovered_button = modal ? -1 : dcpc_page_button_at(nx, ny);
    if (dcws_) {
        const int prev_state = hovered_button == 1 ? (down ? 2 : 1) : 0;
        const int next_state = hovered_button == 2 ? (down ? 2 : 1) : 0;
        blit(common_chip_, 568, 2 + prev_state * 32, 40, 32, 200, 464, frame);
        blit(common_chip_, 608, 2 + next_state * 32, 40, 32, 248, 464, frame);
        const bool over_back = !confirming() && contains(nx, ny, 280, 520, 400, 552);
        blit(common_chip_, 0, over_back ? (down ? 64 : 32) : 0, 120, 32, 280, 520, frame);

        const auto digits = std::to_string(page_ + 1);
        int digit_x = 392 - int(digits.size()) * 16;
        for (const char digit : digits) {
            blit(common_chip_, 521 + (digit - '0') * 16, 130, 16, 31, digit_x, 436, frame);
            digit_x += 16;
        }
        blit(common_chip_, 681, 130, 15, 31, 392, 440, frame);
        const auto total = std::to_string(page_count());
        text(std::u16string(total.begin(), total.end()), 408, 444, 48, 24);
        if (confirming()) confirm_dialog_.draw(mx, my, down, font, frame);
        return;
    }
    for (int i = 0; i < int(std::size(kDcpcPageButtons)); ++i) {
        const auto& button = kDcpcPageButtons[i];
        const int state = hovered_button == i ? (down ? 2 : 1) : 0;
        blit(chip_, button.source_x + state * 192, 423, button.width, 32, button.x, 464, frame);
    }
    const bool over_back = !confirming() && contains(nx, ny, 280, 520, 400, 552);
    blit(chip_, over_back ? (down ? 240 : 120) : 0, 391, 120, 32, 280, 520, frame);

    const auto digits = std::to_string(page_ + 1);
    int digit_x = 368 - int(digits.size()) * 16;
    for (const char digit : digits) {
        blit(chip_, 520 + (digit - '0') * 16, 391, 16, 32, digit_x, 440, frame);
        digit_x += 16;
    }
    blit(chip_, 680, 391, 16, 32, 368, 444, frame);
    if (page_count() == kPageCount) {
        blit(chip_, 379, 391, 9, 24, 387, 444, frame);
        blit(chip_, 362, 391, 12, 24, 402, 444, frame);
    } else {
        const auto total = std::to_string(page_count());
        text(std::u16string(total.begin(), total.end()), 386, 444, 48, 24);
    }

    if (choosing_icon_) {
        blit(system_goto_, 0, 168, 448, 232, 0, 280, frame);
        const int marked = confirming() ? selected_icon_ : icon_hit(mx, my);
        for (int icon = 0; icon < dc4scene::kDcpcSaveIconCount; ++icon) {
            const int column = icon % kDcpcIconColumns, row = icon / kDcpcIconColumns;
            const int x = kDcpcIconX + column * kDcpcIconStrideX, y = kDcpcIconY + row * kDcpcIconStrideY;
            blit(system_goto_, column * kDcpcIconSize, row * kDcpcIconSize,
                 kDcpcIconSize, kDcpcIconSize, x, y, frame);
            if (marked == icon) blit(system_goto_, 392, 0, 56, 62, x, y - 6, frame);
        }
    }
    if (confirming()) confirm_dialog_.draw(mx, my, down, font, frame);
}

int SaveScreen::icon_hit(int x,int y) const {
    if (dcpc_) {
        const int nx = dcpc_canvas::native_x(x), ny = dcpc_canvas::native_y(y);
        for (int icon = 0; icon < dc4scene::kDcpcSaveIconCount; ++icon) {
            const int left = kDcpcIconX + icon % kDcpcIconColumns * kDcpcIconStrideX;
            const int top = kDcpcIconY + icon / kDcpcIconColumns * kDcpcIconStrideY;
            if (contains(nx, ny, left, top, left + kDcpcIconSize, top + kDcpcIconSize)) return icon;
        }
        return -1;
    }
    const int nx=int(std::floor((x-160)/1.2)),ny=int(std::floor(y/1.2));
    for(int i=0;i<16;++i)if(contains(nx,ny,80+(i%4)*64,191+(i/4)*64,136+(i%4)*64,247+(i/4)*64))return i;
    return -1;
}

void SaveScreen::draw_dc2pc(const std::vector<SaveSlot>& slots,int mx,int my,bool down,
                          const dc4scene::FontRenderer& font,std::vector<uint8_t>* frame) const {
    frame->resize(kFrameBytes);fill_rect(0,0,kWidth,kHeight,0,frame);
    auto native_blit=[&](const dc4scene::Image& image,int sx,int sy,int w,int h,int x,int y) {
        const int dx=160+int(std::lround(x*1.2)),dy=int(std::lround(y*1.2));
        const int dw=int(std::lround(w*1.2)),dh=int(std::lround(h*1.2));
        for(int py=0;py<dh;++py)for(int px=0;px<dw;++px) {
            const int ix=sx+std::min(w-1,int(px/1.2)),iy=sy+std::min(h-1,int(py/1.2));
            if(ix>=0 && iy>=0 && ix<image.w && iy<image.h && dx+px>=0 && dx+px<kWidth && dy+py>=0 && dy+py<kHeight)
                blend(image.rgba.data()+(size_t(iy)*image.w+ix)*4,frame->data()+(size_t(dy+py)*kWidth+dx+px)*4);
        }
    };
    const bool special_rows = !(dc2ty_ || dc2fl_ || dc2sc_) || page_ == 0;
    const auto& background = mode_ == SaveMode::Save
        ? (special_rows ? save_back_ : save_back_later_)
        : (special_rows ? load_back_ : load_back_later_);
    native_blit(background,0,0,800,600,0,0);
    const auto hover=confirming()||choosing_icon_?SaveAction{}:hit_test(mx,my);
    const auto active=[&](SaveAction a){return same_action(hover,a) && a.type!=SaveActionType::None;};
    for(int row=0;row<5;++row) {
        const int index=dc2pc_slot_index(row),y=97+row*85;
        const SaveSlot* slot=special_rows&&row==0?&quick_slot_:special_rows&&row==1?&latest_slot_:
            size_t(index)<slots.size()?&slots[size_t(index)]:nullptr;
        const bool occupied=slot && slot->occupied;
        const SaveAction action=visible_slot_action(row);
        const int sy=special_rows&&row<2?row*72:144;
        native_blit(chip_,active(action)?288:0,sy,288,72,444,y);
        if(occupied && slot->character_icon>=0 && slot->character_icon<16)
            native_blit(system_goto_,slot->character_icon*56,312,56,56,454,y+8);
        const std::u16string title=occupied?(slot->excerpt.empty()?dc4::translate_ui(u"Saved data"):slot->excerpt):dc4::translate_ui(u"No Data");
        draw_text(font,title,160+int(518*1.2),int((y+7)*1.2),250,19,frame,0xFFFFFF);
        if(occupied)draw_text(font,slot->timestamp,160+int(518*1.2),int((y+47)*1.2),250,17,frame,0xFFFFFF);
    }
    const int nx=int(std::floor((mx-160)/1.2)),ny=int(std::floor(my/1.2));
    const bool prev=!confirming()&&!choosing_icon_&&contains(nx,ny,171,437,243,477);
    const bool next=!confirming()&&!choosing_icon_&&contains(nx,ny,280,437,352,477);
    const bool back=!confirming()&&contains(nx,ny,233,531,345,563);
    native_blit(common_chip_,112,prev?(down?80:40):0,72,40,171,437);
    native_blit(common_chip_,184,next?(down?80:40):0,72,40,280,437);
    native_blit(common_chip_,0,back?(down?64:32):0,112,32,233,531);
    // The authored page label uses a 16x24 digit atlas.
    const std::string label=std::to_string(page_+1);
    for(size_t i=0;i<label.size();++i)native_blit(common_chip_,(label[i]-'0')*16,120,16,24,235+int(i)*16,422);
    native_blit(common_chip_,160,120,16,24,251+int(label.size()-1)*16,422);
    native_blit(common_chip_,16,120,16,24,267+int(label.size()-1)*16,422);
    native_blit(common_chip_,0,120,16,24,283+int(label.size()-1)*16,422);
    if(choosing_icon_) {
        native_blit(system_goto_,0,0,312,312,48,160);
        const int hovered=confirming()?-1:icon_hit(mx,my);
        for(int i=0;i<16;++i)native_blit(system_goto_,i*56,312+(i==hovered?(down?112:56):0),56,56,80+(i%4)*64,191+(i/4)*64);
    }
    if(confirming())confirm_dialog_.draw(mx,my,down,font,frame);
}

void SaveScreen::draw_dc3wy(const std::vector<SaveSlot>& slots, int mx, int my, bool down,
                            const dc4scene::FontRenderer& font, std::vector<uint8_t>* frame) const {
    if (frame->size() != kFrameBytes || !loaded_) {
        frame->resize(kFrameBytes);
        fill_rect(0, 0, kWidth, kHeight, 0x052E83, frame);
    }
    const auto scale = [](int v) { return (v * 5 + 2) / 4; };
    const auto native_blit = [&](const dc4scene::Image& image, int sx, int sy,
                                 int w, int h, int x, int y) {
        if (!valid_image(image)) return;
        const int dx = scale(x), dy = scale(y);
        const int dw = scale(w), dh = scale(h);
        for (int py = 0; py < dh; ++py) {
            const int iy = sy + py * 4 / 5;
            if (iy < 0 || iy >= image.h || dy + py < 0 || dy + py >= kHeight) continue;
            for (int px = 0; px < dw; ++px) {
                const int ix = sx + px * 4 / 5;
                if (ix < 0 || ix >= image.w || dx + px < 0 || dx + px >= kWidth) continue;
                blend(image.rgba.data() + (size_t(iy) * image.w + ix) * 4,
                      frame->data() + (size_t(dy + py) * kWidth + dx + px) * 4);
            }
        }
    };
    const auto& bg = mode_ == SaveMode::Save ? save_back_ : load_back_;
    if (loaded_) native_blit(bg, 0, 0, 1024, 576, 0, 0);

    const SaveAction hovered = confirming() ? SaveAction{} : hit_test(mx, my);
    const auto state = [&](SaveAction action) {
        if (action.type == SaveActionType::None || !same_action(action, hovered)) return 0;
        return down && (!pointer_held_ || same_action(pressed_, action)) ? 2 : 1;
    };

    const bool dd_atlas = dc3dd_ || chip_.w < 1000;
    // 2x5 = 10 slots matching LOAD.mes / SAVE.mes exact coordinates.
    for (int visible = 0; visible < kSlotsPerPage; ++visible) {
        const int nx = visible < 5 ? 248 : 584;
        const int ny = 60 + (visible % 5) * 84;
        const bool is_quick = !dd_atlas && page_ == 0 && visible == 0;
        const int index = dc3wy_slot_index(visible);
        const SaveSlot* slot = is_quick ? &quick_slot_
            : (index >= 0 && size_t(index) < slots.size() ? &slots[size_t(index)] : nullptr);
        const bool occupied = slot && slot->occupied;
        const SaveAction action = visible_slot_action(visible);
        const int st = state(action);
        const int col = st == 2 ? 2 : st == 1 ? 1 : 0;
        const int row_y = is_quick ? 4 : 88;
        if (loaded_) {
            if (dd_atlas) native_blit(chip_, 0, 4 + col * 84, 332, 75, nx, ny);
            else native_blit(chip_, col * 336, row_y, 332, 75, nx, ny);
        }
        if (dd_atlas && occupied && valid_image(slot->thumbnail)) {
            draw_scaled_thumbnail(slot->thumbnail, scale(nx + 6), scale(ny + 25), 80, 45, frame);
        }
        const std::u16string ts = occupied && !slot->timestamp.empty()
            ? dc2dm_timestamp(slot->timestamp) : u"---- --/-- --:--:--";
        const std::u16string excerpt = occupied
            ? (slot->excerpt.empty() ? dc4::translate_ui(u"Saved data") : slot->excerpt)
            : dc4::translate_ui(u"No Data");
        const int tx = scale(nx + (dd_atlas ? 76 : 42));
        const int tw = scale(dd_atlas ? 246 : 280);
        draw_text(font, ts, tx, scale(ny + 17), tw, 18, frame,
                  occupied ? 0xFFFFFF : 0x6E89B4, occupied ? 0x0A1C3A : 0x000000);
        draw_text(font, excerpt, tx, scale(ny + 49), tw,
                  occupied ? occupied_excerpt_size(excerpt) : 18, frame, 0xFFFFFF, 0x0A1C3A);
    }

    // Left column: NEW / AUTO / QLOAD shortcuts (LOAD mode only, disabled chips in SAVE mode).
    const bool new_en = mode_ == SaveMode::Load && latest_;
    const bool auto_en = mode_ == SaveMode::Load && automatic_;
    const bool quick_en = mode_ == SaveMode::Load && quick_;
    const int new_st = new_en ? state({SaveActionType::LatestLoad}) : -1;
    const int auto_st = auto_en ? state({SaveActionType::AutoLoad}) : -1;
    const int quick_st = quick_en ? state({SaveActionType::QuickLoad}) : -1;
    if (loaded_) {
        if (dd_atlas) {
            native_blit(chip_, (new_en ? new_st : 3) * 164, 252, 163, 71, 72, 90);
            native_blit(chip_, (auto_en ? auto_st : 3) * 164, 324, 163, 71, 72, 146);
            native_blit(chip_, (quick_en ? quick_st : 3) * 164, 396, 163, 71, 72, 202);
            // DC3DD LOAD.mes: page 1..9 at (96,340) pitch 64, page 10 at (92,340) src 640; "10p" is baked in LOADBACK.
            const int cur_page = std::clamp(page_ + 1, 1, 10);
            const int digit_x = cur_page == 10 ? 92 : 96;
            const int digit_w = cur_page == 10 ? 71 : 63;
            native_blit(chip_, cur_page * 64, 684, digit_w, 64, digit_x, 340);
            const int prev_st = state({SaveActionType::Page, (page_ + page_count() - 1) % page_count()});
            const int next_st = state({SaveActionType::Page, (page_ + 1) % page_count()});
            native_blit(chip_, 658 + prev_st * 79, 252, 78, 44, 52, 460);
            native_blit(chip_, 658 + next_st * 79, 296, 78, 44, 160, 460);
        } else {
            if (new_en) native_blit(chip_, 492 + new_st * 74, 540, 73, 35, 52, 128);
            else native_blit(chip_, 492, 468, 73, 35, 52, 128);
            if (auto_en) native_blit(chip_, 492 + auto_st * 74, 504, 73, 35, 140, 128);
            else native_blit(chip_, 566, 468, 73, 35, 140, 128);

            // Page indicator digits: current (page_+1) at (92, 340), total 10 at (128, 404).
            const int cur_page = std::clamp(page_ + 1, 1, 10);
            const int digit_w = cur_page == 10 ? 58 : 55;
            native_blit(chip_, cur_page * 56, 592, digit_w, 56, 92, 340);
            native_blit(chip_, 560, 592, 58, 56, 128, 404);

            // Page Prev / Next buttons.
            const int prev_st = state({SaveActionType::Page, (page_ + page_count() - 1) % page_count()});
            const int next_st = state({SaveActionType::Page, (page_ + 1) % page_count()});
            native_blit(chip_, 714 + prev_st * 80, 504, 79, 44, 52, 460);
            native_blit(chip_, 714 + next_st * 80, 548, 79, 44, 160, 460);
        }

        // Bottom SYSTEMGOTO bar: SAVE, LOAD, CONFIG, TITLE, END + Back.
        const SaveAction footer[] = {
            {SaveActionType::Mode, 0}, {SaveActionType::Mode, 1},
            {SaveActionType::Config}, {SaveActionType::Title}, {SaveActionType::Quit}
        };
        const bool enabled[] = {true, true, config_, title_, quit_};
        for (int i = 0; i < 5; ++i) {
            const bool selected = i == (mode_ == SaveMode::Save ? 0 : 1);
            const int st = state(footer[i]);
            const int sy = !enabled[i] ? 144 : selected ? 96 : st * 48;
            native_blit(system_goto_, i * 108, sy, 108, 48, 308 + i * 108, 524);
        }
        const int back_st = state({SaveActionType::Back});
        native_blit(system_goto_, back_st * 114, 192, 114, 56, 912, 518);
    }

    if (confirming()) confirm_dialog_.draw(mx, my, down, font, frame);
}

}  // namespace dc4ui
