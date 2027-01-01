#include "arisa32/scene.h"
#include "arisa32/diag_trail.h"
#include "arisa32/save_paths.h"
#include "arisa32/resource.h"
#include "arisa32/asset_input.h"
#include "arisa32/mem_safe.h"
#include "arisa32/names.h"
#include "comu_text.h"
#include "dcpc_menu_canvas.h"

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include <algorithm>
#include <charconv>
#include <cctype>
#include <codecvt>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <locale>
#include <chrono>
#include <string_view>
#include <utility>
#ifdef ARISA32_USE_ICONV
#include <cerrno>
#include <iconv.h>
#endif
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
#ifdef __ANDROID__
#include <android/log.h>
#define SCENE_LOG(...) __android_log_print(ANDROID_LOG_INFO, "dc4", __VA_ARGS__)
#else
#define SCENE_LOG(...) do {} while(0)
#endif

namespace dc4scene {

using namespace dc4;

SjisDecoder g_sjis_decoder = nullptr;

#ifdef ARISA32_USE_ICONV
static bool decode_cp932(const std::string& s, std::u16string* text) {
    const auto handle = iconv_open("UTF-16LE", "CP932");
    if (handle == reinterpret_cast<iconv_t>(-1)) return false;
    struct Converter {
        iconv_t handle;
        ~Converter() { iconv_close(handle); }
    } converter{handle};
    auto* input = const_cast<char*>(s.data());
    size_t remaining = s.size();
    while (remaining) {
        char buffer[512];
        char* output = buffer;
        size_t available = sizeof(buffer);
        const auto result = iconv(handle, &input, &remaining, &output, &available);
        const int error = errno;
        const auto produced = sizeof(buffer) - available;
        if (produced % 2) return false;
        for (size_t i = 0; i < produced; i += 2) {
            const auto low = static_cast<unsigned char>(buffer[i]);
            const auto high = static_cast<unsigned char>(buffer[i + 1]);
            text->push_back(char16_t(low | (unsigned(high) << 8)));
        }
        if (result != size_t(-1)) continue;
        if (error == E2BIG) continue;
        if (error != EILSEQ && error != EINVAL) return false;
        text->push_back(u'\ufffd');
        if (error == EINVAL) break;
        ++input;
        --remaining;
    }
    return true;
}
#endif

static std::u16string decode_mes_text(const std::string& s, bool preserve_middle_dot, bool try_utf8 = true) {
    const bool latin = is_latin();
    auto normalize_spaces = [latin, preserve_middle_dot](std::u16string& text) {
        for (char16_t& ch : text) {
            // Patch spaces: DEL (Sakuramusubi MES byte 0x5F), U+3000,
            // or U+FF65 (translation placeholder byte 0xA5).
            if (ch == u'\u007f' || ch == u'\u3000' || ch == u'\uff65') ch = u' ';
            // D.C.P.C. uses U+30FB as dialogue punctuation.
            else if (latin && (ch == u'$' || (!preserve_middle_dot && ch == u'\u30fb'))) ch = u' ';
            // Translation MES files store Latin letters as fullwidth Shift-JIS.
            // Preserve ruby delimiters and commands until display_text parses them.
            else if (latin && ((ch >= u'\uff10' && ch <= u'\uff19') ||
                               (ch >= u'\uff21' && ch <= u'\uff3a') ||
                               (ch >= u'\uff41' && ch <= u'\uff5a'))) ch -= 0xFEE0;
        }
    };
    if (try_utf8 && prefers_utf8_text()) {
        std::u16string decoded;
        if (decode_utf8(s, &decoded)) {
            normalize_spaces(decoded);
            return decoded;
        }
    }
    if (g_sjis_decoder) {
        std::u16string w;
        if (s.find('\x7f') != std::string::npos) {
            // Android's CP932 decoder maps DEL to SUB before Unicode normalization.
            std::string patched = s;
            std::replace(patched.begin(), patched.end(), '\x7f', ' ');
            w = g_sjis_decoder(patched);
        } else {
            w = g_sjis_decoder(s);
        }
        normalize_spaces(w);
        return w;
    }
#ifdef _WIN32
    if (s.empty()) return std::u16string();
    int wlen = MultiByteToWideChar(932, 0, s.c_str(), int(s.size()), nullptr, 0);
    std::u16string w(size_t(wlen), 0);
    MultiByteToWideChar(932, 0, s.c_str(), int(s.size()),
                        reinterpret_cast<wchar_t*>(&w[0]), wlen);
    normalize_spaces(w);
    return w;
#else
    std::u16string w;
#ifdef ARISA32_USE_ICONV
    if (decode_cp932(s, &w)) {
        normalize_spaces(w);
        return w;
    }
    w.clear();
#endif
    // Fallback: lead byte + trail byte from the Shift-JIS table.
    w.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x80) {
            w.push_back(char16_t(c));
            ++i;
        } else if (c >= 0xA1 && c <= 0xDF) {
            w.push_back(char16_t(0xFF61 + (c - 0xA1)));  // halfwidth katakana
            ++i;
        } else if (i + 1 < s.size()) {
            unsigned char d = (unsigned char)s[i + 1];
            unsigned int code = ((c - 0x81) * 188) + (d < 0x7F ? d - 0x40
                                  : d < 0x9F ? d - 0x41 : d - 0x9E);
            // JIS X 0208 -> UTF-16 for the kana block; kanji need a table.
            if (code == 0) w.push_back(u' ');
            else if (preserve_middle_dot && c == 0x81 && d == 0x45) w.push_back(u'\u30fb');
            else if (code < 0x1E00) w.push_back(char16_t(0x3040 + code));
            else w.push_back(0x25A1);
            i += 2;
        } else {
            ++i;
        }
    }
    normalize_spaces(w);
    return w;
#endif
}

std::u16string sjis_to_utf16(const std::string& s) {
    return decode_mes_text(s, false);
}

// ---------------------------------------------------------------------------

namespace {
constexpr UiChip kDcpcWaitMarker{672, 544, 736, 224, 24, 24, 37, true};

bool dcpc_history_has_text(const std::string& line);

// OPTION.MES, init1: initial values for the game's settings bank.
constexpr std::array<std::pair<uint16_t, int>, 9> kDcpcSettings{{
    {7, 25}, {8, 25}, {9, 30}, {10, 1}, {11, 4}, {12, 1}, {13, 0}, {17, 1}, {20, 1}
}};

bool has_dc4_replay_profile(const std::string& data) {
    // A parent directory can contain "dc4" for every Android profile. Require
    // the actual game format and a named scenario, never the container path.
    dc4::MesFile main;
    if (!main.load_file(dc4::resolve_asset(data + "/MES/main.mes")) ||
        (main.version != 0xAAB6 && main.version != 0xABB6)) return false;
    for (const char* name : {"dc4_kyo20190204a1", "dc4_start",
                             "dc4_sen20181213b", "dc4_asu20190506c"}) {
        if (dc4::asset_exists(data + "/MES/" + name + ".mes")) return true;
    }
    return false;
}

bool dc4_persistence_action(const std::string& action) {
    return action == ":qs" || action == ":ql" || action == ":ds" || action == ":dl";
}

void clip_dc2pc_viewport(std::vector<uint8_t>& frame) {
    // Native DC2PC clips all layers to its 800x600 drawing surface.
    for (int y=0;y<kScreenH;++y) for (int x=0;x<160;++x) {
        for (const int at_x : {x, kScreenW-160+x}) {
            auto* pixel = frame.data()+(size_t(y)*kScreenW+at_x)*4;
            pixel[0]=pixel[1]=pixel[2]=0; pixel[3]=255;
        }
    }
}

bool read_file(const std::string& path, std::vector<uint8_t>* out) {
    return dc4::read_asset(path, out);
}

#if defined(__ARM_NEON)
inline uint8x8_t neon_div255(uint16x8_t v) {
    return vshrn_n_u16(vaddq_u16(vaddq_u16(v, vdupq_n_u16(1)), vshrq_n_u16(v, 8)), 8);
}
#endif

void blit_row_unit(uint8_t* d, const uint8_t* s, int count, int alpha) {
    const uint8_t* end = s + size_t(count) * 4;
#if defined(__ARM_NEON)
    const uint8x8_t alpha_vec = vdup_n_u8(uint8_t(alpha));
    while (end - s >= 32) {
        const uint8x8x4_t src_px = vld4_u8(s);
        const uint8x8_t sa = alpha == 255 ? src_px.val[3] : neon_div255(vmull_u8(src_px.val[3], alpha_vec));
        const uint64_t bits = vget_lane_u64(vreinterpret_u64_u8(sa), 0);
        if (bits == 0xFFFFFFFFFFFFFFFFULL) {
            std::memcpy(d, s, 32);
        } else if (bits != 0) {
            const uint8x8_t inv_sa = vmvn_u8(sa);
            uint8x8x4_t dst_px = vld4_u8(d);
            for (int c = 0; c < 3; ++c)
                dst_px.val[c] = neon_div255(vmlal_u8(vmull_u8(src_px.val[c], sa), dst_px.val[c], inv_sa));
            dst_px.val[3] = vadd_u8(sa, neon_div255(vmull_u8(dst_px.val[3], inv_sa)));
            vst4_u8(d, dst_px);
        }
        s += 32;
        d += 32;
    }
#endif
    while (s < end) {
        if (alpha == 255 && s[3] == 255) {
            const auto* begin = s;
            do { s += 4; } while (s < end && s[3] == 255);
            std::memcpy(d, begin, s - begin);
            d += s - begin;
            continue;
        }
        const int sa = int(s[3]) * alpha / 255;
        if (sa) {
            for (int k = 0; k < 3; ++k) d[k] = uint8_t((s[k] * sa + d[k] * (255 - sa)) / 255);
            d[3] = uint8_t(sa + int(d[3]) * (255 - sa) / 255);
        }
        s += 4;
        d += 4;
    }
}

// Pixel-centred bilinear sampling, matching the original D3D texture filtering.
void blit_subrect(std::vector<uint8_t>* dst, int dst_w, int dst_h, int dx, int dy,
                  const Image& src, int src_x, int src_y, int sub_w, int sub_h,
                  float scale, int alpha) {
    if (!src.valid() || alpha <= 0 || scale <= 0 || sub_w <= 0 || sub_h <= 0) return;
    if (src_x < 0 || src_y < 0 || src_x + sub_w > src.w || src_y + sub_h > src.h) return;
    const int sw = int(float(sub_w) * scale), sh = int(float(sub_h) * scale);
    if (sw <= 0 || sh <= 0) return;
    const int x0 = std::max(dx, 0), y0 = std::max(dy, 0);
    const int x1 = std::min(dx + sw, dst_w), y1 = std::min(dy + sh, dst_h);
    if (x0 >= x1 || y0 >= y1) return;
    // UI sheets and unscaled sprites need no resampling. This path is also
    // pixel-identical to the filtered path at integer, unit-scale positions.
    if (scale == 1.0f) {
        const int row_pixels = x1 - x0;
        for (int y = y0; y < y1; ++y) {
            const auto* s = src.rgba.data() + (size_t(src_y + y - dy) * src.w + src_x + x0 - dx) * 4;
            auto* d = dst->data() + (size_t(y) * dst_w + x0) * 4;
            blit_row_unit(d, s, row_pixels, alpha);
        }
        return;
    }
    const float inv = float(sub_w) / float(sw);
    const float invy = float(sub_h) / float(sh);
    for (int y = y0; y < y1; ++y) {
        uint8_t* drow = &(*dst)[size_t(y) * dst_w * 4];
        const float v = std::clamp((y - dy + 0.5f) * invy - 0.5f, 0.0f, float(sub_h - 1));
        const int iy = int(v);
        const int iy1 = std::min(iy + 1, sub_h - 1);
        const float fy = v - iy;
        const uint8_t* row0 = &src.rgba[(size_t(src_y + iy) * src.w + src_x) * 4];
        const uint8_t* row1 = &src.rgba[(size_t(src_y + iy1) * src.w + src_x) * 4];
        for (int x = x0; x < x1; ++x) {
            const float u = std::clamp((x - dx + 0.5f) * inv - 0.5f, 0.0f, float(sub_w - 1));
            const int ix = int(u);
            const int ix1 = std::min(ix + 1, sub_w - 1);
            const float fx = u - ix;
            const uint8_t* p = row0 + size_t(ix) * 4;
            const uint8_t* q = row0 + size_t(ix1) * 4;
            const uint8_t* r = row1 + size_t(ix) * 4;
            const uint8_t* t = row1 + size_t(ix1) * 4;
            const float w0 = (1 - fx) * (1 - fy);
            const float w1 = fx * (1 - fy);
            const float w2 = (1 - fx) * fy;
            const float w3 = fx * fy;
            const float a0 = w0 * p[3], a1 = w1 * q[3], a2 = w2 * r[3], a3 = w3 * t[3];
            const float a_sum = a0 + a1 + a2 + a3;
            uint8_t sa = uint8_t(int(std::lround(a_sum)) * alpha / 255);
            if (sa == 0 || a_sum <= 0.0f) continue;
            uint8_t s[3];
            for (int k = 0; k < 3; ++k)
                s[k] = uint8_t(std::clamp(int(std::lround((p[k] * a0 + q[k] * a1 + r[k] * a2 + t[k] * a3) / a_sum)), 0, 255));
            uint8_t* d = &drow[size_t(x) * 4];
            if (sa == 255) {
                d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = 255;
            } else {
                int ia = 255 - sa;
                d[0] = uint8_t((s[0] * sa + d[0] * ia) / 255);
                d[1] = uint8_t((s[1] * sa + d[1] * ia) / 255);
                d[2] = uint8_t((s[2] * sa + d[2] * ia) / 255);
                d[3] = uint8_t(sa + int(d[3]) * ia / 255);
            }
        }
    }
}

void blit(std::vector<uint8_t>* dst, int dst_w, int dst_h, int dx, int dy,
          const Image& src, float scale, int alpha) {
    blit_subrect(dst, dst_w, dst_h, dx, dy, src, 0, 0, src.w, src.h, scale, alpha);
}

constexpr float kClassicSceneScale = 1.2f;

std::string dcpc_cg_key(std::string name) {
    name = dc4::save_lower(std::move(name));
    std::replace(name.begin(), name.end(), '\\', '/');
    if (name.size() > 4 && name.compare(name.size() - 4, 4, ".crx") == 0)
        name.resize(name.size() - 4);
    return name;
}

constexpr int kDcpcPetalCounts[] = {0, 5, 10, 15, 30, 50};
constexpr int kDcpcPetalCells[] = {7, 7, 6, 8, 5, 8};
constexpr int kDcpcPetalFrameTicks[] = {24, 24, 24, 16, 8, 8};

Image scale_opaque_background(const Image& src) {
    if (!src.valid()) return {};
    for (size_t i = 3; i < src.rgba.size(); i += 4) {
        if (src.rgba[i] != 255) return {};
    }
    Image scaled;
    scaled.w = int(src.w * kClassicSceneScale);
    scaled.h = int(src.h * kClassicSceneScale);
    scaled.rgba.resize(size_t(scaled.w) * scaled.h * 4);
    blit(&scaled.rgba, scaled.w, scaled.h, 0, 0, src, kClassicSceneScale, 255);
    return scaled;
}

}  // namespace

// ---------------------------------------------------------------------------

bool FontRenderer::load_memory(std::vector<uint8_t> data, int font_index, float pixel_size) {
    pretendard_jp_bold_ = false;
    ms_gothic_ = false;
    if (data.empty()) return false;
    int offset = stbtt_GetFontOffsetForIndex(data.data(), font_index);
    if (offset < 0) return false;
    stbtt_fontinfo* f = new stbtt_fontinfo();
    if (!stbtt_InitFont(f, data.data(), offset)) {
        delete f;
        return false;
    }
    font_data_ = std::move(data);
    delete static_cast<stbtt_fontinfo*>(font_);
    font_ = f;
    int face_name_length = 0;
    const char* face_name = stbtt_GetFontNameString(f, &face_name_length,
        STBTT_PLATFORM_ID_MICROSOFT, STBTT_MS_EID_UNICODE_BMP, STBTT_MS_LANG_ENGLISH, 6);
    constexpr char pretendard_name[] = "PretendardJP-Bold";
    pretendard_jp_bold_ = face_name && stbtt_CompareUTF8toUTF16_bigendian(
        pretendard_name, sizeof(pretendard_name) - 1, face_name, face_name_length);
    constexpr char ms_gothic_name[] = "MS-Gothic";
    ms_gothic_ = face_name && stbtt_CompareUTF8toUTF16_bigendian(
        ms_gothic_name, sizeof(ms_gothic_name) - 1, face_name, face_name_length);
    glyphs_.clear();
#ifdef _WIN32
    for (auto& item : native_fonts_) DeleteObject(static_cast<HFONT>(item.second));
    native_fonts_.clear();
    if (native_dc_) DeleteDC(static_cast<HDC>(native_dc_));
    native_dc_ = nullptr;
    native_family_.clear();
#endif
    pixel_size_ = pixel_size;
    scale_ = stbtt_ScaleForPixelHeight(f, pixel_size);
    return true;
}

bool FontRenderer::load(const std::string& path, int font_index, float pixel_size, bool native) {
    pretendard_jp_bold_ = false;
    ms_gothic_ = false;
    std::vector<uint8_t> data;
    if (!read_file(path, &data) || !load_memory(std::move(data), font_index, pixel_size))
        return false;
#ifdef _WIN32
    // Use the same GDI rasterizer as DC4 for the bundled Windows MS Gothic.
    // Arbitrary caller-supplied fonts retain the portable stb path.
    std::string filename = std::filesystem::path(path).filename().string();
    for (char& ch : filename) ch = char(std::tolower((unsigned char)ch));
    if (native && filename == "msgothic.ttc") {
        native_family_ = font_index == 2 ? u"MS PGothic" :
                         font_index == 1 ? u"MS UI Gothic" : u"MS Gothic";
        native_dc_ = CreateCompatibleDC(nullptr);
    }
#endif
    (void)native;
    return true;
}

FontRenderer::~FontRenderer() {
    delete static_cast<stbtt_fontinfo*>(font_);
#ifdef _WIN32
    for (auto& item : native_fonts_) DeleteObject(static_cast<HFONT>(item.second));
    if (native_dc_) DeleteDC(static_cast<HDC>(native_dc_));
#endif
}

const FontRenderer::Glyph& FontRenderer::glyph(char16_t ch, int size, bool wide) const {
    const int font_key = size + (wide ? 65536 : 0);
    auto key = std::make_pair(font_key, ch);
    auto found = glyphs_.find(key);
    if (found != glyphs_.end()) return found->second;
    Glyph g;
#ifdef _WIN32
    if (native_dc_) {
        auto& handle = native_fonts_[font_key];
        if (!handle) handle = CreateFontW(size, wide ? size * 2 : 0, 0, 0, FW_NORMAL, 0, 0, 0,
            SHIFTJIS_CHARSET, OUT_TT_ONLY_PRECIS, CLIP_DEFAULT_PRECIS, PROOF_QUALITY,
            DEFAULT_PITCH | FF_MODERN, reinterpret_cast<const wchar_t*>(native_family_.c_str()));
        HDC dc = static_cast<HDC>(native_dc_);
        HGDIOBJ old = SelectObject(dc, handle);
        MAT2 matrix{};
        matrix.eM11.value = matrix.eM22.value = 1;
        GLYPHMETRICS metrics{};
        DWORD bytes = GetGlyphOutlineW(dc, ch, GGO_GRAY8_BITMAP, &metrics, 0, nullptr, &matrix);
        if (bytes != GDI_ERROR) g.advance = metrics.gmCellIncX;
        if (bytes != GDI_ERROR && bytes > 0) {
            std::vector<uint8_t> raw(bytes);
            GetGlyphOutlineW(dc, ch, GGO_GRAY8_BITMAP, &metrics, bytes, raw.data(), &matrix);
            g.w = int(metrics.gmBlackBoxX); g.h = int(metrics.gmBlackBoxY);
            const int cell = (ch < 0x100 || (ch >= 0xFF61 && ch <= 0xFF9F) ? size / 2 : size) * (wide ? 2 : 1);
            g.x = metrics.gmptGlyphOrigin.x +
                (ch < 0x100 && native_family_ == u"MS PGothic" ? 0 : (cell - metrics.gmCellIncX) / 2);
            g.y = -metrics.gmptGlyphOrigin.y;
            g.advance = metrics.gmCellIncX;
            g.coverage.resize(size_t(g.w) * g.h);
            const int stride = (g.w + 3) & ~3;
            if (size_t(stride) * g.h > raw.size()) { g.w = g.h = 0; g.coverage.clear(); }
            for (int y = 0; y < g.h; ++y)
                for (int x = 0; x < g.w; ++x)
                    g.coverage[size_t(y) * g.w + x] = uint8_t(std::min(255, int(raw[size_t(y) * stride + x]) * 255 / 64));
        }
        SelectObject(dc, old);
        return glyphs_.emplace(key, std::move(g)).first->second;
    }
#endif
    const auto* f = static_cast<const stbtt_fontinfo*>(font_);
    char16_t resolved = ch;
    if (stbtt_FindGlyphIndex(f, resolved) == 0) {
        switch (resolved) {
        case u'\u2500': case u'\u2501': resolved = u'\u2015'; break; // ─ / ━ -> ― (horizontal bar)
        case u'\u3007': resolved = u'\u25CB'; break;                 // 〇 -> ○ (white circle)
        case u'\u25CE': resolved = u'\u25CB'; break;                 // ◎ -> ○
        case u'\u266B': resolved = u'\u266A'; break;                 // ♫ -> ♪
        default: break;
        }
        if (resolved != ch && stbtt_FindGlyphIndex(f, resolved) == 0) {
            if (ch == u'\u2500' || ch == u'\u2501') resolved = u'\u2014';
            else resolved = ch;
        }
    }
    // Scale Latin characters by pixel height so they are never vertically elongated.
    // Full-width CJK characters retain EM scaling to match visual novel grid cells.
    const float sc = (resolved < 0x100) ? stbtt_ScaleForPixelHeight(f, float(size)) : stbtt_ScaleForMappingEmToPixels(f, float(size));
    const float sx = wide ? sc * 2 : sc;
    int x1, y1;
    stbtt_GetCodepointBitmapBox(f, resolved, sx, sc, &g.x, &g.y, &x1, &y1);
    g.w = x1 - g.x; g.h = y1 - g.y;
    if (g.w > 0 && g.h > 0) {
        g.coverage.resize(size_t(g.w) * g.h);
        stbtt_MakeCodepointBitmap(f, g.coverage.data(), g.w, g.h, g.w, sx, sc, resolved);
    }
    int adv = 0, lsb = 0;
    stbtt_GetCodepointHMetrics(f, resolved, &adv, &lsb);
    if (adv > 0) g.advance = int(std::round(adv * sx));
    return glyphs_.emplace(key, std::move(g)).first->second;
}

void FontRenderer::rasterize_line(const std::u16string& text, int x0, int baseline,
                                  std::vector<uint8_t>* rgba, int buf_w,
                                  int buf_h, float pixel_size, uint32_t rgb, bool wide,
                                  uint32_t outline_rgb, bool fixed_grid, int tracking,
                                  float raster_size, float output_scale, bool outlined,
                                  const Image* inline_dash, const Image* inline_note) const {
    if (!font_) return;
    if (!rgba || buf_w <= 0 || buf_h <= 0 || rgba->size() < size_t(buf_w) * buf_h * 4) return;
    if (!std::isfinite(output_scale) || output_scale <= 0) return;
    const int ps = int(pixel_size > 0 ? pixel_size : pixel_size_);
    const int glyph_size = std::max(1, int(std::round(int(raster_size > 0 ? raster_size : ps) * output_scale)));
    const int output_baseline = int(std::round(baseline * output_scale));
    struct GlyphPlacement { const Glyph* glyph; int x, y; };
    std::vector<GlyphPlacement> placements;
    placements.reserve(text.size());
    std::vector<std::pair<const Image*, int>> inline_images;
    int left = buf_w, top = buf_h, right = 0, bottom = 0;
    int x = x0;
    for (char16_t ch : text) {
        const Image* image = ch == kInlineDash ? inline_dash : ch == kInlineMusicNote ? inline_note : nullptr;
        if (image && image->valid()) {
            inline_images.emplace_back(image, x);
            x += image->w;
            continue;
        }
        const Glyph& g = glyph(ch, glyph_size, wide);
        const int glyph_x = int(std::round(x * output_scale)) + g.x;
        const int glyph_y = output_baseline + g.y;
        const int x1 = std::max(0, glyph_x), x2 = std::min(buf_w, glyph_x + g.w);
        const int y1 = std::max(0, glyph_y), y2 = std::min(buf_h, glyph_y + g.h);
        if (x1 < x2 && y1 < y2) {
            left = std::min(left, x1);
            top = std::min(top, y1);
            right = std::max(right, x2);
            bottom = std::max(bottom, y2);
            placements.push_back({&g, glyph_x, glyph_y});
        }
        x += glyph_advance(ch, float(ps), wide, fixed_grid, tracking);
    }
    const int r = outlined ? (outline_rgb != 0 ? 2 : 1) : 0;
    if (!placements.empty()) {
    const int first_x = std::max(0, left - r), last_x = std::min(buf_w, right + r);
    const int first_y = std::max(0, top - r), last_y = std::min(buf_h, bottom + r);
    const int stride = last_x - first_x;
    std::vector<uint8_t> mask(size_t(stride) * (last_y - first_y), 0);
    const auto index = [&](int px, int py) { return size_t(py - first_y) * stride + px - first_x; };
    for (const auto& placement : placements) {
        const auto& g = *placement.glyph;
        for (int py = std::max(top, placement.y); py < std::min(bottom, placement.y + g.h); ++py)
            for (int px = std::max(left, placement.x); px < std::min(right, placement.x + g.w); ++px) {
                auto& value = mask[index(px, py)];
                value = std::max(value, g.coverage[size_t(py - placement.y) * g.w + px - placement.x]);
            }
    }
    for (int y = first_y; y < last_y; ++y) for (int px = first_x; px < last_x; ++px) {
        const size_t i = index(px, y);
        uint8_t edge = mask[i];
        for (int dy = -r; dy <= r; ++dy) for (int dx = -r; dx <= r; ++dx) {
            if (dx * dx + dy * dy > r * r + (r > 1 ? 1 : 0)) continue;
            const int xx = px + dx, yy = y + dy;
            if (xx >= first_x && yy >= first_y && xx < last_x && yy < last_y)
                edge = std::max(edge, mask[index(xx, yy)]);
        }
        if (!edge) continue;
        uint8_t* d = &(*rgba)[(size_t(y) * buf_w + px) * 4];
        const int m = int(mask[i]);
        const int ed = int(edge);
        const int out_w = ed - m;
        const int bg_a = int(d[3]);
        const int out_a = ed + bg_a * (255 - ed) / 255;
        if (out_a > 0) {
            for (int k = 0; k < 3; ++k) {
                const int fg_chan = int((rgb >> (16 - 8 * k)) & 255);
                const int out_chan = int((outline_rgb >> (16 - 8 * k)) & 255);
                const int text_rgb_premul = fg_chan * m + out_chan * out_w;
                const int bg_rgb_premul = int(d[k]) * bg_a * (255 - ed) / 255;
                d[k] = uint8_t(std::clamp((text_rgb_premul + bg_rgb_premul) / out_a, 0, 255));
            }
            d[3] = uint8_t(std::clamp(out_a, 0, 255));
        }
    }
    }
    for (const auto& [image, image_x] : inline_images) {
        const auto& img = *image;
        const int left = int(std::round(image_x * output_scale));
        const int top = int(std::round((baseline - 18) * output_scale));
        const int width = int(img.w * output_scale), height = int(img.h * output_scale);
        if (width <= 0 || height <= 0) continue;
        for (int py = std::max(0, top); py < std::min(buf_h, top + height); ++py)
            for (int px = std::max(0, left); px < std::min(buf_w, left + width); ++px) {
                const float sx = std::clamp((px - left + .5f) * img.w / width - .5f, 0.f, float(img.w - 1));
                const float sy = std::clamp((py - top + .5f) * img.h / height - .5f, 0.f, float(img.h - 1));
                const int ix = int(sx), iy = int(sy);
                const float fx = sx - ix, fy = sy - iy;
                const auto sample = [&](int x, int y, int channel) {
                    return img.rgba[(size_t(y) * img.w + x) * 4 + channel];
                };
                uint8_t src[4];
                for (int c = 0; c < 4; ++c)
                    src[c] = uint8_t(std::lround(
                        (sample(ix, iy, c) * (1 - fx) + sample(std::min(ix + 1, img.w - 1), iy, c) * fx) * (1 - fy) +
                        (sample(ix, std::min(iy + 1, img.h - 1), c) * (1 - fx) +
                         sample(std::min(ix + 1, img.w - 1), std::min(iy + 1, img.h - 1), c) * fx) * fy));
                if (!src[3]) continue;
                uint8_t* dst = &(*rgba)[(size_t(py) * buf_w + px) * 4];
                const int background_alpha = int(dst[3]) * (255 - src[3]) / 255;
                const int alpha = src[3] + background_alpha;
                for (int c = 0; c < 3; ++c)
                    dst[c] = uint8_t((int(src[c]) * src[3] + int(dst[c]) * background_alpha) / alpha);
                dst[3] = uint8_t(alpha);
            }
    }
}

int FontRenderer::glyph_advance(char16_t ch, float pixel_size, bool wide, bool fixed_grid, int tracking,
                                const Image* inline_dash, const Image* inline_note) const {
    const Image* image = ch == kInlineDash ? inline_dash : ch == kInlineMusicNote ? inline_note : nullptr;
    if (image && image->valid()) return image->w;
    const int ps = int(pixel_size > 0 ? pixel_size : pixel_size_);
    if (!fixed_grid && font_ && ch < 0x100) {
        const Glyph& g = glyph(ch, ps, wide);
        if (g.advance > 0) return std::max(0, g.advance + tracking);
    }
    return std::max(0, (ch < 0x100 || (ch >= 0xFF61 && ch <= 0xFF9F) ? ps / 2 : ps) * (wide ? 2 : 1) + tracking);
}

int FontRenderer::text_width(const std::u16string& text, float pixel_size, bool wide, bool fixed_grid, int tracking,
                             const Image* inline_dash, const Image* inline_note) const {
    int w = 0;
    for (char16_t ch : text) w += glyph_advance(ch, pixel_size, wide, fixed_grid, tracking, inline_dash, inline_note);
    return w;
}

std::pair<int, int> FontRenderer::text_vertical_bounds(const std::u16string& text, float pixel_size) const {
    std::pair<int, int> bounds{0, 0};
    if (!font_) return bounds;
    for (char16_t ch : text) {
        const auto& g = glyph(ch, int(pixel_size > 0 ? pixel_size : pixel_size_), false);
        if (!g.h) continue;
        bounds.first = std::min(bounds.first, g.y);
        bounds.second = std::max(bounds.second, g.y + g.h);
    }
    return bounds;
}

// ---------------------------------------------------------------------------

SceneRunner::SceneRunner(const std::string& data_dir)
    : data_(data_dir),
      scene_audio_(data_dir),
      is_dc4_or_dc4ph_(dc4::is_dc4_or_dc4ph_game(data_dir)),
      dalsegno_game_version_(dc4::dalsegno_game_version(data_dir)),
      is_dalsegno_profile_(dalsegno_game_version_ != 0),
      is_dalsegno_if_profile_(dc4::is_dalsegno_if_version(dalsegno_game_version_)),
      dc3_game_version_(dc4::dc3_game_version(data_dir)),
      is_dc3_profile_(dc3_game_version_ != 0),
      is_dc3pp_profile_(dc4::is_dc3pp_version(dc3_game_version_)),
      is_dc3wy_profile_(dc4::is_dc3wy_version(dc3_game_version_)),
      is_dc3dd_profile_(dc4::is_dc3dd_version(dc3_game_version_)),
      is_dc2pc_profile_(dc4::is_dc2pc_game(data_dir)),
      dc4_replay_profile_(has_dc4_replay_profile(data_dir)) {
    vm_.set_dcpc_voice_playing_query([this] {
        return audio_ && scene_audio_.voice_playing() && audio_->master_volume() > 0 &&
               audio_->user_volume(AudioGroup::Voice) > 0;
    });
    vm_.set_bgm_playing_query([this] {
        if (dc3pp_music_.active && variable(3, 11) != 0) return true;
        return audio_ && audio_->channel_playing(0);
    });
    frame_.assign(size_t(kScreenW) * kScreenH * 4, 0);
    set_latin_mode(dc4::is_latin());
    if (is_dalsegno_profile_ || is_dc3_profile_) {
        load_grp_crx("bar.crx", &ds_inline_bar_, nullptr);
        load_grp_crx("onp.crx", &ds_inline_note_, nullptr);
    }
}

void SceneRunner::set_latin_mode(bool latin) {
    latin_mode_ = latin;
    if (dcpc_ui_) return;
    if (dc2dm_ui_) {
        const int size = dialogue_font_size_custom_ ? dialogue_font_size_ : 22;
        layout_.font_size = size;
        layout_.text_baseline = 474;
        layout_.text_w = 600;
        layout_.line_spacing = latin ? std::max(20, size + 2) : std::max(26, size + 10);
        return;
    }
    if (dc2pc_ui_) {
        const int size = dialogue_font_size_custom_ ? dialogue_font_size_ : (latin ? 18 : 22);
        layout_.font_size = size;
        layout_.text_baseline = 462 + size;
        layout_.text_w = 660;
        layout_.line_spacing = size + 10;
        return;
    }
    if (is_dc3_profile_) {
        layout_.font_size = dialogue_font_size_;
        layout_.name_font = dialogue_font_size_;
        layout_.line_spacing = dialogue_font_size_ + (latin ? 6 : 8);
        return;
    }
    const bool custom_size = is_dc4_or_dc4ph_ || dialogue_font_size_custom_;
    if (is_dc4_or_dc4ph_) layout_.name_font = dialogue_font_size_;
    if (latin) {
        const int size = custom_size ? dialogue_font_size_ : 20;
        layout_.font_size = size;
        layout_.text_w = 750;
        layout_.line_spacing = is_dc4_or_dc4ph_ ? 34 : (size + 14);
    } else {
        const int size = custom_size ? dialogue_font_size_ : 22;
        layout_.font_size = size;
        layout_.text_w = 660;
        layout_.line_spacing = is_dc4_or_dc4ph_ ? 36 : (size + 14);
    }
}

void SceneRunner::set_dialogue_font_size(int size) {
    dialogue_font_size_ = std::clamp(size, 18, 22);
    dialogue_font_size_custom_ = true;
    set_latin_mode(latin_mode_);
    scene_dirty_ = true;
}

SceneRunner::~SceneRunner() = default;

void SceneRunner::set_audio(dc4::AudioEngine* audio, dc4::VoiceArchive* voice) {
    audio_ = audio;
    voice_ = voice;
    scene_audio_.set_engine(audio, voice);
    if (audio && (is_dalsegno_profile_ || is_dc3_profile_)) {
        vm_.set_dalsegno_audio_observer([this](uint16_t bank, uint16_t index) {
            sync_dalsegno_audio_setting(bank, index);
        });
        sync_dalsegno_audio();
    }
}

bool SceneRunner::replay_voice() {
    scene_audio_.set_profile(dc4::mes_opcode_profile(mes_.dialect, mes_.version).id);
    return scene_audio_.replay_voice();
}

const std::string& SceneRunner::displayed_line() const {
    return reviewing_dialogue() ? dialogue_history_[size_t(dialogue_cursor_)].text : current_line_;
}

const std::string& SceneRunner::displayed_speaker() const {
    return reviewing_dialogue() ? dialogue_history_[size_t(dialogue_cursor_)].name : speaker_;
}

void SceneRunner::reset_dialogue_history() {
    dialogue_history_.clear();
    dialogue_cursor_ = -1;
    if (!current_line_.empty()) record_dialogue();
}

void SceneRunner::record_dialogue() {
    if (!dc2pc_ui_ && !dcpc_ui_) return;
    dialogue_cursor_ = -1;
    dialogue_history_.push_back({current_line_, speaker_});
    if (dialogue_history_.size() > 4000) dialogue_history_.pop_front();
}

bool SceneRunner::dcpc_dialogue_available() const {
    return !current_line_.empty() && !scene_end_ && !dc2pc_button_wait_ &&
        !script_wait_pending_ && !dc2pc_present_pending_ && !dc2pc_black_ &&
        !dc2pc_transition_active_;
}

bool SceneRunner::browse_dialogue(int direction) {
    if ((!dc2pc_ui_ && !dcpc_ui_) || !direction || sidebar_visible_ || waiting_for_choice() ||
        waiting_for_time() || !pending_movie_.empty()) return false;
    if (dcpc_ui_ && !dcpc_dialogue_available()) return false;

    const int latest = int(dialogue_history_.size()) - 1;
    if (latest < 1) return false;
    const int cursor = reviewing_dialogue() ? dialogue_cursor_ : latest;
    const int step = direction < 0 ? -1 : 1;
    for (int next = cursor + step; next >= 0 && next <= latest; next += step) {
        if (dcpc_ui_ && next != latest && !dcpc_history_has_text(dialogue_history_[size_t(next)].text))
            continue;
        dialogue_cursor_ = next == latest ? -1 : next;
        message_visible_ = true;
        return true;
    }
    return false;
}

bool SceneRunner::set_sidebar_visible(bool visible, bool animate_close) {
    const bool dialogue_or_choice = !current_line_.empty() || waiting_for_choice();
    if (dc4::is_dalsegno_version(mes_.version) || dc4::is_dc3_version(mes_.version)) {
        if (visible && (ds_replay_active_ || dalsegno_gallery_active() || !dialogue_or_choice ||
                ds_name_pending_ || !ds_modal_buttons_.empty() || waiting_for_time())) return false;
        if (visible) {
            if (is_dc3_profile_) load_dc3_sidebar();
            else load_dalsegno_upper_menu();
        }
        sidebar_visible_ = visible;
        pointer_x_ = pointer_y_ = -1; pointer_down_ = false;
        return !visible || !sidebar_buttons_.empty();
    }
    if (visible && (credits_active() || (dc2dm_ui_ && !save_load_allowed()))) {
        sidebar_visible_ = false;
        return false;
    }
    const bool dcws_sidebar = mes_.dialect == dc4::MesDialect::DCWS;
    if (visible && dcpc_ui_ && (!pending_movie_.empty() ||
        ((!dialogue_or_choice || waiting_for_time()) && !story_button_wait()))) return false;
    if (visible && dcpc_ui_ && !dcws_sidebar && (sidebar_replay_ || !save_load_allowed())) return false;
    if (visible && (dc2pc_ui_ || dcws_sidebar) && sidebar_replay_ != !save_load_allowed())
        load_dc2pc_sidebar();
    if ((!dc2pc_ui_ && !dc2dm_ui_ && !dcpc_ui_) || (visible && sidebar_buttons_.empty())) return false;
    std::vector<uint8_t> outgoing;
    if (dcpc_ui_ && sidebar_visible_ && !visible && animate_close &&
        animation_enabled_ && effects_enabled_ && visual_effects_enabled_) {
        draw(-1);
        outgoing = frame_;
    }
    if (dcpc_ui_ && visible && !sidebar_visible_) {
        finish_dc2pc_transition();
        scene_dirty_ = true;
    }
    sidebar_visible_ = visible;
    if (!visible && dc2pc_advmenu_call_) {
        dc2pc_advmenu_call_ = false;
        script_wait_ms_ = 0;
    }
    pointer_x_ = pointer_y_ = -1;
    pointer_down_ = false;
    if (!outgoing.empty()) start_dcpc_sidebar_return(std::move(outgoing));
    return true;
}
void SceneRunner::set_quick_save_available(bool available) {
    quick_save_available_ = available;
    if (is_dc3pp_profile_) vm_.write_variable(99, 21, available ? 1 : 0);
    scene_dirty_ = true;
}
bool SceneRunner::replay_action_disabled(const std::string& action) const {
    if (dc2dm_ui_ && (action == ":voice" || action == ":torisetu"))
        return scene_audio_.last_voice_name().empty();
    if (is_dc3_profile_ && (action == ":ql" || action == ":qload") &&
        !quick_save_available_ && (!is_dc3pp_profile_ || variable(99, 21) == 0))
        return true;
    if (save_load_allowed()) return false;
    if (ds_replay_active_) {
        const bool block_config = !is_dalsegno_if_profile_ && !is_dc3_profile_ &&
            (action == ":option" || action == ":aaconfig");
        return dc4_persistence_action(action) || block_config ||
            action == ":qsave" || action == ":qload" ||
            action == ":sidebar" || action == ":aasave" || action == ":aaload" ||
            action == ":aaqsave" || action == ":aaqload" || action == ":aatitle";
    }
    if (dc4_replay_profile_) return dc4_persistence_action(action);
    if (is_dc3pp_profile_)
        return dc4_persistence_action(action) || action == ":qsave" || action == ":qload";
    return dc2dm_ui_ && (dc4_persistence_action(action) || action == ":qsave" ||
                        action == ":qload");
}
bool SceneRunner::voice_playing() const {
    if (dc4::is_dalsegno_version(mes_.version) &&
        (!dalsegno_audio_level(203, 225) || !dalsegno_audio_level(5, 9) ||
         !scene_audio_.character_voice_enabled())) return false;
    return scene_audio_.voice_playing();
}
bool SceneRunner::dc2dm_voice_audible() const {
    return audio_ && audio_->device_ready() && audio_->voice_playing() &&
           audio_->master_volume() > 0 && audio_->user_volume(AudioGroup::Voice) > 0 &&
           scene_audio_.character_voice_enabled();
}
void SceneRunner::set_window_opacity(int percent) { window_opacity_ = std::clamp(percent, 0, 100); }
void SceneRunner::set_effects_enabled(bool enabled) {
    effects_enabled_ = enabled;
    if (!enabled) finish_animations();
    scene_dirty_ = true;
}
void SceneRunner::set_effect_speed(int native_0_to_11) { effect_speed_ = std::clamp(native_0_to_11, 0, 11); }

bool SceneRunner::mes_exists(const std::string& name) const {
    return asset_exists(data_ + "/MES/" + name + ".mes");
}

void SceneRunner::load_dalsegno_catalogue() {
    if (!ds_cg_names_.empty()) return;
    std::vector<uint8_t> bytes;
    dc4::GameNames names;
    if (!read_file(resolve_asset(data_ + "/GRP/NAMES.DAT"), &bytes) ||
        !dc4::decode_game_names(bytes, &names)) return;
    const auto index_names = [](const auto& source, auto& index, size_t capacity) {
        for (size_t i = 0; i < std::min(source.size(), capacity); ++i) {
            auto name = source[i];
            if (name.empty()) continue;
            std::replace(name.begin(), name.end(), '\\', '/');
            for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
            index.emplace(std::move(name), uint16_t(i));
        }
    };
    index_names(names.cg, ds_cg_ids_, 1200);
    index_names(names.scenes, ds_scene_ids_, 650);
    ds_cg_names_ = std::move(names.cg);
}

void SceneRunner::load_dcpc_gallery_catalogue() {
    if (!dcpc_cg_names_.empty() || !dcpc_replay_ids_.empty()) return;
    std::vector<uint8_t> bytes;
    dc4::GameNames names;
    if (!read_file(dc4::resolve_original_asset(data_, "DAT/names.dat"), &bytes) ||
        !dc4::decode_game_names(bytes, &names)) return;
    names.cg.resize(std::min(names.cg.size(), dcpc_gallery_progress_.cg.size()));
    for (size_t id = 0; id < names.cg.size(); ++id) {
        if (!names.cg[id].empty()) dcpc_cg_ids_.emplace(dcpc_cg_key(names.cg[id]), uint16_t(id));
    }
    dcpc_cg_names_ = std::move(names.cg);
    const auto scene_count = std::min(names.scenes.size(), dcpc_gallery_progress_.replay.size());
    for (size_t id = 0; id < scene_count; ++id) {
        if (!names.scenes[id].empty())
            dcpc_replay_ids_.emplace(dc4::save_lower(std::move(names.scenes[id])), uint16_t(id));
    }
}

void SceneRunner::unlock_dcpc_gallery_flag(uint16_t bank, uint16_t id, uint8_t& flag) {
    flag = 1;
    if (vm_.read_variable(bank, id) != 1) vm_.write_variable(bank, id, 1);
}

void SceneRunner::merge_dcpc_replay_routes() {
    const bool playing_story = variable(9, 7) == 0;
    const bool dcas = mes_.dialect == dc4::MesDialect::DCAS;
    for (size_t i = 0; i < kDcpcReplayRouteIndices.size(); ++i) {
        const auto index = kDcpcReplayRouteIndices[i];
        // DCAS stores the 4-season title calendar (0..3) in var(100, 31), not a boolean route flag.
        if (dcas && index == 31) continue;
        auto& flag = dcpc_gallery_progress_.routes[i];
        const int value = vm_.read_variable(100, index);
        if (playing_story && value != 0) flag = 1;
        if (value != flag) vm_.write_variable(100, index, flag);
    }
}

bool SceneRunner::merge_dcpc_clear_progress() {
    const bool playing_story = variable(9, 7) == 0;
    bool changed = false;
    for (size_t i = 0; i < kDcpcClearIndices.size(); ++i) {
        const auto index = kDcpcClearIndices[i];
        if (!dcpc_tracks_clear(index)) continue;
        auto& saved = dcpc_gallery_progress_.clears[i];
        const int value = vm_.read_variable(100, index);
        if (playing_story && value > saved) {
            saved = uint8_t(value);
            changed = true;
        }
        if (value != saved) vm_.write_variable(100, index, saved);
    }
    return changed;
}

void SceneRunner::merge_dcpc_gallery_progress() {
    const bool playing_story = variable(9, 7) == 0;
    const auto sync = [&](uint16_t bank, auto& flags) {
        for (uint16_t id = 0; id < flags.size(); ++id) {
            const int value = vm_.read_variable(bank, id);
            if (playing_story && value == 1) flags[id] = 1;
            if (value != flags[id]) vm_.write_variable(bank, id, flags[id]);
        }
    };
    sync(97, dcpc_gallery_progress_.cg);
    sync(98, dcpc_gallery_progress_.replay);
    merge_dcpc_replay_routes();
    merge_dcpc_clear_progress();
}

int SceneRunner::dcpc_cg_id(const std::string& name) {
    load_dcpc_gallery_catalogue();
    const auto entry = dcpc_cg_ids_.find(dcpc_cg_key(name));
    return entry == dcpc_cg_ids_.end() ? -1 : entry->second;
}

void SceneRunner::award_dcpc_cg(const std::string& name) {
    if (dcpc_gallery_script_ || !save_load_allowed()) return;
    const int id = dcpc_cg_id(name);
    if (id >= 0) unlock_dcpc_gallery_flag(97, uint16_t(id), dcpc_gallery_progress_.cg[id]);
}

int SceneRunner::dcpc_replay_id(std::string name) {
    load_dcpc_gallery_catalogue();
    name = dc4::save_lower(std::move(name));
    if (name.size() > 4 && name.compare(name.size() - 4, 4, ".mes") == 0)
        name.resize(name.size() - 4);
    const auto entry = dcpc_replay_ids_.find(name);
    return entry == dcpc_replay_ids_.end() ? -1 : entry->second;
}

void SceneRunner::award_dcpc_replay(const std::string& script) {
    if (!save_load_allowed()) return;
    const int id = dcpc_replay_id(script);
    if (id >= 0) unlock_dcpc_gallery_flag(98, uint16_t(id), dcpc_gallery_progress_.replay[id]);
}

void SceneRunner::reset_dcpc_gallery() {
    const auto lower = dc4::save_lower(script_name_);
    const bool white_season_viewer = mes_.dialect == dc4::MesDialect::DCWS &&
        (lower == "kabew.mes" || lower == "kabeg.mes" || lower == "kabe.mes");
    dcpc_gallery_script_ = white_season_viewer || (dc4::is_dc1_dialect(mes_.dialect) &&
        (lower.rfind("cg_", 0) == 0 || lower.rfind("cgmode", 0) == 0));
    dcpc_gallery_active_ = false;
    dcpc_gallery_image_ = {};
}

void SceneRunner::load_dcpc_gallery_image(const std::string& reference) {
    if (!dcpc_gallery_script_) return;
    if (mes_.dialect == dc4::MesDialect::DCPC || mes_.dialect == dc4::MesDialect::DCAS) {
        dcpc_gallery_active_ = true;
        dc2pc_scene_buttons_.clear();
        dc2pc_button_wait_ = false;
    }
    load_dcpc_gallery_catalogue();
    unsigned id = 0;
    const auto end = reference.data() + reference.size();
    const auto parsed = std::from_chars(reference.data() + 1, end, id);
    if (parsed.ec != std::errc{} || parsed.ptr != end || id >= dcpc_cg_names_.size() ||
        vm_.read_variable(97, uint16_t(id)) != 1 || !load_layer(1, dcpc_cg_names_[id])) {
        layers_.erase(1);
    }
}

const Image* SceneRunner::dcpc_gallery_image() {
    if (!dcpc_gallery_active_ || !script_wait_pending_ || script_wait_ms_ != kDcpcGalleryClickWait)
        return nullptr;
    const auto layer = layers_.find(1);
    if (layer == layers_.end()) return nullptr;
    auto& image = dcpc_gallery_image_;
    if (dcpc_gallery_image_revision_ != dcpc_gallery_revision_) {
        image.w = dc4ui::dcpc_canvas::kWidth;
        image.h = dc4ui::dcpc_canvas::kHeight;
        image.rgba.assign(size_t(image.w) * image.h * 4, 0);
        for (size_t i = 3; i < image.rgba.size(); i += 4) image.rgba[i] = 255;
        blit(&image.rgba, image.w, image.h, dcpc_background_offset_[0], dcpc_background_offset_[1],
             layer->second, 1.0f, 255);
        dcpc_gallery_image_revision_ = dcpc_gallery_revision_;
    }
    return &image;
}

bool SceneRunner::load_grp_crx(const std::string& rel, Image* out,
                               std::string* err) const {
    std::vector<uint8_t> buf;
    std::string normalized = rel;
    std::replace(normalized.begin(), normalized.end(), '\\', '/');
    std::filesystem::path full = std::filesystem::path(data_) / "GRP";
    for (const auto& part : std::filesystem::path(normalized)) {
        const std::string resolved = find_file_ci(full.string(), part.string());
        full /= resolved.empty() ? part : std::filesystem::path(resolved);
    }
    if (!read_file(full.string(), &buf)) {
        if (normalized.size() < 4 || normalized.substr(normalized.size() - 4) != ".crx") {
            return load_grp_crx(rel + ".crx", out, err);
        }
        dc4::diag_trail_log("crx OPEN_FAIL rel=%s full=%s resolved=%s",
                            rel.c_str(), full.string().c_str(), resolve_asset(full.string()).c_str());
        if (err) *err = "open " + rel;
        return false;
    }
    CrxInfo info;
    std::vector<uint8_t> rgba;
    if (!crx_decode(buf.data(), buf.size(), &rgba, &info, err)) {
        dc4::diag_trail_log("crx DECODE_FAIL rel=%s bytes=%zu err=%s",
                            rel.c_str(), buf.size(), (err && !err->empty()) ? err->c_str() : "unknown");
        return false;
    }
    if (is_dalsegno_profile_ && info.colors == 0x102) {
        if (buf.size() < 20 + 256 * 4) {
            if (err) *err = "truncated Dal Segno BGRA palette";
            return false;
        }
        std::vector<uint8_t> pixels, palette;
        int stride = 0;
        if (!crx_decode_raw(buf.data(), buf.size(), &pixels, &info, &stride, &palette, err)) return false;
        // DSAO 0x439F60 converts BGRA palette entries to inverted-alpha ABGR.
        for (int y = 0; y < info.height; ++y) for (int x = 0; x < info.width; ++x) {
            const size_t index = 20 + size_t(pixels[size_t(y) * stride + x]) * 4;
            const size_t dst = (size_t(y) * info.width + x) * 4;
            rgba[dst] = buf[index + 2];
            rgba[dst + 1] = buf[index + 1];
            rgba[dst + 2] = buf[index];
            rgba[dst + 3] = buf[index + 3];
        }
    }
    out->name = rel;
    out->w = info.width;
    out->h = info.height;
    out->rgba = std::move(rgba);
#ifdef ARISA32_DIAG_TRAIL
    if (out->w > 0 && out->h > 0 && out->rgba.size() >= size_t(out->w) * out->h * 4) {
        const auto px = [&](int x, int y) {
            const int cx = std::clamp(x, 0, out->w - 1), cy = std::clamp(y, 0, out->h - 1);
            const size_t i = (size_t(cy) * out->w + cx) * 4;
            return (uint32_t(out->rgba[i]) << 24) | (uint32_t(out->rgba[i + 1]) << 16) |
                   (uint32_t(out->rgba[i + 2]) << 8) | uint32_t(out->rgba[i + 3]);
        };
        dc4::diag_trail_log("crx OK rel=%s bytes=%zu %dx%d bpp=%d comp=%d col=0x%X mode=%d mid=%08X c0=%08X",
                            rel.c_str(), buf.size(), out->w, out->h, info.bpp, info.compression,
                            info.colors, info.mode, px(out->w / 2, out->h / 2), px(10, 10));
    }
#endif
    return true;
}

bool SceneRunner::load_script(const std::string& mes_path, const std::string& entry_label) {
    const bool internal_dc2dm_transfer = preserving_dialogue_history_ &&
        mes_.dialect == dc4::MesDialect::ClassicDM && mes_.version == 0x9D72;
    std::string err;
    const auto resolved = resolve_asset(mes_path);
    dc4::MesFile next;
    if (!next.load_file(resolved, &err)) {
        last_error_ = err;
        printf("scene: %s\n", err.c_str());
        return false;
    }
    if (!dc4::dalsegno_script_matches(dalsegno_game_version_, next.version)) {
        last_error_ = is_dalsegno_if_profile_ ? "Dal Segno in Future requires a separate game profile"
            : is_dalsegno_profile_ ? "The script belongs to a different Dal Segno edition"
                                   : "Dal Segno game data could not be verified";
        return false;
    }
    if (!dc4::dc3_script_matches(dc3_game_version_, next.version)) {
        last_error_ = is_dc3_profile_ ? "The script belongs to a different D.C. III edition"
                                      : "D.C. III game data could not be verified";
        return false;
    }
    mes_ = std::move(next);
    mes_.dc2pc_story_controls = is_dc2pc_profile_ && mes_.dialect == dc4::MesDialect::ClassicDC2 &&
                                mes_.version == 0x9969;
    if (!vm_.bind(mes_)) { last_error_ = vm_.error(); return false; }
    if (dc4::is_dc1_dialect(mes_.dialect) && !dcpc_settings_initialized_) {
        for (const auto& setting : kDcpcSettings) vm_.write_variable(99, setting.first, setting.second);
        dcpc_settings_initialized_ = true;
    }
    sync_dalsegno_audio();
    if (!entry_label.empty() && !vm_.jump(entry_label)) { last_error_ = vm_.error(); return false; }
    scene_audio_.set_profile(dc4::mes_opcode_profile(mes_.dialect, mes_.version).id);
    if (mes_.version != 0xAAB6 && mes_.version != 0xABB6) {
        sakura_ = {}; sakura_sheet_ = {};
        if (!is_dalsegno_profile_ || !preserving_dialogue_history_) {
            fairy_lights_ = {}; fairy_light_sheet_ = {};
            ds_lens_ = {}; ds_lens_parameters_ = {};
        }
        screen_effect_.clear(); screen_effect_atlas_ = {};
        if (!is_dalsegno_profile_ || !preserving_dialogue_history_) ds_petals_ = {};
        if (!is_dalsegno_profile_ || !preserving_dialogue_history_) mask_ = {};
    }

    finish_dc2pc_transition();
    finish_dc2dm_transition();
    dcpc_pan_ = {};
    if (!dc4::is_dc1_dialect(mes_.dialect) || !preserving_dialogue_history_) dcpc_petals_ = {};
    if (!dc4::is_dc1_dialect(mes_.dialect)) dcpc_background_offset_ = {};
    finish_dalsegno_break();
    ds_keep_transition_snap_ = false;
    ds_screen_black_ = false;
    ds_fade_out_pending_ = false;
    ds_shake_ = {};
    dc2ty_draw_pending_ = false;
    const bool keep_dc2dm_black = internal_dc2dm_transfer && dc2dm_transition_.black &&
        mes_.dialect == dc4::MesDialect::ClassicDM && mes_.version == 0x9D72;
    dc2dm_transition_ = {};
    dc2dm_transition_.black = keep_dc2dm_black;
    dc2dm_transition_mask_ = {};
    if (!dc4::mes_uses_classic_dc2(mes_.dialect, mes_.version) &&
            !dc4::is_dc1_dialect(mes_.dialect)) {
        dc2pc_present_pending_ = dc2pc_black_ = false;
        dc2pc_displayed_frame_.clear(); dc2pc_transition_target_.clear();
    } else if (dc2pc_displayed_frame_.empty()) {
        // A fresh scenario begins behind the host's black boundary. The UI
        // may already be loaded, but it has not been presented by the script.
        // Seed the display before any draw can capture the empty textbox.
        dc2pc_displayed_frame_.assign(frame_.size(), 0);
        for (size_t i = 3; i < frame_.size(); i += 4) dc2pc_displayed_frame_[i] = 255;
        dc2pc_present_pending_ = true;
    }
    std::string prev_menu_name = std::filesystem::path(script_name_).stem().string();
    for (char& ch : prev_menu_name) ch = char(std::tolower((unsigned char)ch));
    script_name_ = std::filesystem::path(resolved).filename().string();
    reset_dcpc_gallery();
    dc1_confirm_ = {};
    dc1_has_pending_caption_ = false;
    if (dc4::is_dc1_dialect(mes_.dialect)) merge_dcpc_gallery_progress();
    if (dc4::is_dc1_fandisk_dialect(mes_.dialect)) award_dcpc_replay(script_name_);
    std::string menu_name = std::filesystem::path(resolved).stem().string();
    for (char& ch : menu_name) ch = char(std::tolower((unsigned char)ch));
    if (audio_ && prev_menu_name == "music" && menu_name != "music") audio_->cancel_replay();
    const bool dc3_fandisk = is_dc3wy_profile_ || is_dc3dd_profile_;
    if (is_dalsegno_profile_ || is_dc3_profile_) {
        const bool is_replay_end = menu_name == ((is_dalsegno_if_profile_ || dc3_fandisk) ? "sce_end" : "sc_end");
        if (is_replay_end || menu_name == "gotitle" || menu_name == "main") {
            scene_audio_.stop_looped_se();
        }
        if (ds_replay_active_ && is_replay_end) {
            set_variable(3, 5, ds_replay_route_);
            set_variable(3, 6, ds_replay_page_);
        }
        if (ds_replay_active_ && !is_replay_end && menu_name.rfind("sce_", 0) == 0) {
            set_variable(3, 5, ds_replay_route_);
            set_variable(3, 6, ds_replay_page_);
            if (entry_label.empty() && !vm_.jump("menu")) { last_error_ = vm_.error(); return false; }
            ds_replay_active_ = false;
            set_variable(9, 7, 0);
        }
        award_dalsegno_scene(menu_name);
    }
    const bool is_system_menu_script =
        menu_name == "main" || menu_name == "config" || menu_name == "option" ||
        menu_name == "music" || menu_name == "extra" || menu_name == "cgmode" ||
        menu_name == "scemode" || menu_name == "sceselect" || menu_name == "ppmode" ||
        menu_name.rfind("cg_", 0) == 0 || menu_name.rfind("sce_", 0) == 0 ||
        menu_name == "save" || menu_name == "load";
    const bool sibling_gallery_tab = dc3_fandisk && (
        ((prev_menu_name == "scemode" || prev_menu_name.rfind("sce_", 0) == 0) &&
         (menu_name == "scemode" || menu_name.rfind("sce_", 0) == 0)) ||
        ((prev_menu_name == "cgmode" || prev_menu_name.rfind("cg_", 0) == 0) &&
         (menu_name == "cgmode" || menu_name.rfind("cg_", 0) == 0)));
    if ((is_dalsegno_profile_ || is_dc3_profile_) && is_system_menu_script) {
        // System menus start a new graphics layout; sibling gallery/scenario tabs keep their background to avoid black flashes.
        fairy_lights_ = {}; fairy_light_sheet_ = {};
        rain_ = {};
        ds_lens_ = {}; ds_lens_parameters_ = {};
        if (!sibling_gallery_tab) layers_.clear();
        for (auto& sprite : sprites_) sprite = {};
        std::fill(pending_sprites_.begin(), pending_sprites_.end(), false);
        preserve_scene_ = false;
        reset_camera();
    }
    const bool dc1_menu_script =
        is_system_menu_script || menu_name == "start" || menu_name == "sinariomenu" ||
        menu_name == "artmenu" || menu_name == "ss_menu" || menu_name == "sc_end" ||
        menu_name == "name" || menu_name == "ssel" || menu_name == "album" ||
        menu_name == "music" || menu_name.rfind("cgmode", 0) == 0 ||
        menu_name.rfind("cg_mode", 0) == 0 || menu_name.rfind("cg_as", 0) == 0 ||
        menu_name.rfind("cg_ps", 0) == 0 || menu_name.rfind("mem_", 0) == 0 ||
        menu_name.rfind("svmem_", 0) == 0 || menu_name.rfind("recollectmenu", 0) == 0 ||
        menu_name.rfind("kabe", 0) == 0;
    if (dc4::is_dc1_dialect(mes_.dialect) && dc1_menu_script) {
        for (auto& sprite : sprites_) sprite = {};
        std::fill(pending_sprites_.begin(), pending_sprites_.end(), false);
    }
    reset_dalsegno_ui();
    last_error_.clear();
    scene_end_ = false;
    next_script_.clear();
    current_line_.clear();
    speaker_.clear();
    dialogue_actions_.clear(); dialogue_batches_ = {};
    collecting_dialogue_batch_ = false; dialogue_batch_index_ = 0;
    reset_sprite_motion_batch();
    if (!preserving_dialogue_history_) reset_dialogue_history();
    sidebar_visible_ = false;
    pending_movie_.clear();
    effect_movie_.clear();
    dc2pc_scene_buttons_.clear();
    dc2pc_back_label_.clear();
    dc2pc_button_wait_ = dc2pc_advmenu_call_ = false;
    dcpc_title_hold_ = false;
    dcpc_sheet_slot_ = -1;
    dcpc_checkpoint_ = -1;
    dcpc_history_.clear();
    dcpc_auto_native_.clear();
    dcpc_auto_snapshot_.clear();
    if (!preserving_dialogue_history_) dcpc_sprite_positions_ = {};
    if (dcpc_ui_) captured_slider_ = -1;
    minigame_.reset();
    reset_dc1_external_minigame();
    if (dc4::save_lower(script_name_) != "pin_ball.mes") dcsv_pinball_.reset();
    script_wait_pending_ = false;
    script_wait_ms_ = 0;
    script_wait_skippable_ = true;
    credits_active_ = false;
    credits_pages_.clear();
    credits_archive_.clear();
    credits_entries_.clear();
    dc2dm_ending_ = {};
    ending_ = {};
    if (!preserving_dialogue_history_) {
        dc2dm_ending_reference_valid_ = false;
        dc2dm_ending_reference_elapsed_ms_ = 0;
    }
    effect_pck_.clear();
    input_skip_label_.clear();
    if (mes_.dialect == dc4::MesDialect::ClassicDM && mes_.version == 0x9D72)
        clear_dc2dm_scene_controls();
    else if (is_dalsegno_profile_)
        buttons_.clear();
    else if (is_dc3_profile_) {
        buttons_.clear();
        scene_chips_.clear();
        if (!is_system_menu_script) buttons_ = dc3_toolbar_buttons_;
    } else
        buttons_.erase(
            std::remove_if(buttons_.begin(), buttons_.end(),
                           [&](const UiButton& b) { return b.y < ui_bar_top_; }),
            buttons_.end());
    pending_button_ = UiButton();
    pending_has_button_ = false;
    // Layer/sprite state deliberately persists: the engine keeps its graphics
    // across Mes_RunScriptByName jumps (the prologue chains a1 -> a2 -> ...).
    return true;
}

bool SceneRunner::seed_dc2dm_presentation(const std::vector<uint8_t>& rgba) {
    if (mes_.dialect != dc4::MesDialect::ClassicDM || mes_.version != 0x9D72 ||
        rgba.size() != frame_.size() || dc2dm_transition_.active) return false;
    dc2dm_transition_.initial_source = rgba;
    return true;
}

bool SceneRunner::seed_dc2dm_bgm(const std::string& asset) {
    if (mes_.dialect != dc4::MesDialect::ClassicDM || mes_.version != 0x9D72 ||
        dc2dm_transition_.initial_source.empty() || dc2dm_transition_.active) return false;
    return scene_audio_.adopt_playing_bgm(asset);
}

bool SceneRunner::handle_dc2pc_back() {
    if (dcpc_gallery_active_) {
        const std::string target = vm_.has_label("cancel_label") ? "cancel_label" : dc2pc_back_label_;
        return !target.empty() && jump_to_label(target);
    }
    if (!waiting_for_time() || sidebar_visible_) return false;
    // The location confirmation screen uses Back to return to the map.
    if (dc2pc_back_label_ != "main" && story_button_wait() && set_sidebar_visible(true)) return true;
    if (dc2pc_back_label_.empty()) return false;
    return jump_to_label(dc2pc_back_label_);
}

bool SceneRunner::open_dcpc_title() {
    dcpc_config_return_.clear();
    if (dc4::is_dcws_game(data_)) {
        return load_script(data_ + "/MES/main.mes", "maininit") ||
               load_script(data_ + "/MES/main.mes");
    }
    if (dc4::is_dcsv_game(data_) || dc4::is_dcas_game(data_)) {
        const bool ok = load_script(data_ + "/MES/MAIN.mes", "menu0") ||
                        load_script(data_ + "/MES/MAIN.mes", "open") ||
                        load_script(data_ + "/MES/MAIN.mes");
        if (ok && dc4::is_dcas_game(data_)) set_dcas_calendar_season();
        return ok;
    }
    return load_script(data_ + "/MES/main.mes", "menu0");
}

bool SceneRunner::return_to_dcpc_title() {
    draw(-1);
    auto outgoing = frame_;
    dcpc_config_return_.clear();
    if (!load_script(data_ + "/MES/advmenu.mes", "title1")) return open_dcpc_title();
    dc2pc_displayed_frame_ = std::move(outgoing);
    return true;
}

bool SceneRunner::dcpc_config_active() const {
    return dc4::is_dc1_dialect(mes_.dialect) && dc4::save_lower(script_name_) == "option.mes";
}

bool SceneRunner::open_dcpc_config() {
    if (!dc4::is_dc1_dialect(mes_.dialect) || !pending_movie_.empty()) return false;
    if (dcpc_config_active()) return true;
    const auto lower_script = dc4::save_lower(script_name_);
    if (lower_script == "main.mes" || lower_script == "sinariomenu.mes") {
        if (vm_.has_label("config")) return jump_to_label("config");
        if (vm_.has_label("option")) return jump_to_label("option");
    }
    if (current_line_.empty() || reviewing_dialogue()) return false;

    std::vector<uint8_t> state;
    if (!capture_state(&state, &last_error_)) return false;
    const std::string path = dc4::resolve_asset(data_ + "/MES/option.mes");
    dc4::MesFile option;
    if (!option.load_file(path, &last_error_) || !dc4::is_dc1_dialect(option.dialect)) return false;

    auto history = std::move(dialogue_history_);
    if (!load_script(path)) {
        const auto error = last_error_;
        restore_state(state);
        dialogue_history_ = std::move(history);
        last_error_ = error;
        return false;
    }
    dialogue_history_ = std::move(history);
    dcpc_config_return_ = std::move(state);
    vm_.write_variable(9, 19, 2);
    return true;
}

bool SceneRunner::resume_dcpc_config() {
    if (!dcpc_config_active() || dcpc_config_return_.empty()) return false;
    std::array<int, kDcpcSettings.size()> settings{};
    for (size_t i = 0; i < settings.size(); ++i)
        settings[i] = variable(99, kDcpcSettings[i].first);
    std::array<int, 18> character_mutes{};
    for (size_t i = 0; i < character_mutes.size(); ++i)
        character_mutes[i] = variable(100, uint16_t(60 + i));
    auto history = std::move(dialogue_history_);
    const bool restored = restore_state(dcpc_config_return_, &last_error_);
    dialogue_history_ = std::move(history);
    if (!restored) return false;

    dcpc_config_return_.clear();
    for (size_t i = 0; i < settings.size(); ++i)
        vm_.write_variable(99, kDcpcSettings[i].first, settings[i]);
    for (size_t i = 0; i < character_mutes.size(); ++i)
        vm_.write_variable(100, uint16_t(60 + i), character_mutes[i]);
    sync_dcpc_audio();
    return true;
}

void SceneRunner::finish_movie() {
    pending_movie_.clear();
    pending_movie_is_effect_ = false;
}

bool SceneRunner::jump_to_label(std::string label) {
    if (ds_name_pending_) return false;
    if (!vm_.has_label(label)) return false;
    const bool retain_config = dcpc_config_active() && !dc1_confirm_.active;
    ds_focus_ = -1;
    if (!ds_modal_buttons_.empty()) {
        if (std::none_of(ds_modal_buttons_.begin(), ds_modal_buttons_.end(),
                [&](const UiButton& b) { return b.action == label; })) return false;
        const bool accepted_yes = label == ds_modal_buttons_.front().action;
        if (accepted_yes) commit_dalsegno_confirmation_dont_ask();
        clear_dalsegno_modal();
        // Refresh the rendered frame before jumping so an immediate 0E 16 break
        // captures the clean menu screen without the dismissed modal dialog.
        if (accepted_yes && (is_dalsegno_profile_ || is_dc3_profile_)) draw(-1);
    }
    if ((is_dalsegno_profile_ || is_dc3_profile_) && label == "sce_set" && ds_callbacks_[0] == label) {
        ds_replay_route_ = variable(3, 5);
        ds_replay_page_ = variable(3, 6);
        ds_replay_active_ = true;
        set_variable(9, 7, 1);
        buttons_.clear();
        ds_captions_.clear();
        scene_chips_.clear();
        dc3dd_grid_ = {};
        scene_dirty_ = true;
    }
    if (!vm_.jump(label)) { last_error_ = vm_.error(); return false; }
    if (dcpc_gallery_active_) {
        finish_dc2pc_transition();
        dc2pc_back_label_.clear();
        reset_dcpc_gallery();
    }
    finish_dcpc_pan();
    dcpc_title_hold_ = false;
    dc1_confirm_.active = false;
    dc1_has_pending_caption_ = false;
    ds_keep_transition_snap_ = false;
    ds_screen_black_ = false;
    ds_fade_out_pending_ = false;
    ds_shake_ = {};
    if (dc2pc_button_wait_) {
        if (retain_config) retain_dcpc_config_controls();
        dc2pc_scene_buttons_.clear();
        dc2pc_button_wait_ = false;
        dc2pc_back_label_.clear();
        if (dcpc_ui_) captured_slider_ = -1;
    }
    minigame_.reset();
    reset_dc1_external_minigame();
    finish_dalsegno_break();
    finish_dc2dm_transition();
    dc2dm_transition_ = {};
    dialogue_cursor_ = -1;
    if (dcpc_config_return_.empty() || !dcpc_config_active()) dialogue_history_.clear();
    sidebar_visible_ = false;
    scene_end_ = false;
    pending_movie_.clear();
    script_wait_pending_ = false;
    credits_active_ = false;
    dc2dm_ending_ = {};
    ending_ = {};
    dc2dm_ending_reference_valid_ = false;
    dc2dm_ending_reference_elapsed_ms_ = 0;
    effect_pck_.clear();
    return true;
}

bool SceneRunner::minigame_active() const {
    return (minigame_ && minigame_->active()) ||
           (dc1_shoot_ && dc1_shoot_->active()) ||
           (dcsv_pinball_ && dcsv_pinball_->active()) ||
           (dcsv_circus_party_ && dcsv_circus_party_->active());
}

static constexpr int kJetWheelChannel = 2;

void SceneRunner::reset_dc1_external_minigame() {
    if (!dcsv_circus_party_ && !dc1_shoot_) return;
    if (audio_) audio_->stop_bgm();
    // A script jump can bypass the normal stop request at the end of the ride.
    if (dcsv_circus_party_ && audio_ && dcsv_circus_party_->game() == DcsvCircusPartyMinigame::Game::JetCoaster &&
        dcsv_circus_party_->in_gameplay() && !dcsv_circus_party_->paused()) {
        audio_->stop_channel(kJetWheelChannel);
    }
    dcsv_circus_party_.reset();
    dc1_shoot_.reset();
}

static void play_circus_audio(dc4::AudioEngine& audio, DcsvCircusPartyMinigame::PcmRequest& req) {
    using Effect = DcsvCircusPartyMinigame::PcmRequest::Effect;
    int channel = 0;
    // The joint sound restarts on every rail and must never cut off the shutter.
    switch (req.effect) {
    case Effect::StopWheels: audio.stop_channel(kJetWheelChannel); return;
    case Effect::Wheels: channel = kJetWheelChannel; break;
    case Effect::Launch: channel = 3; break;
    case Effect::Photo: channel = 4; break;
    case Effect::RailJoint: channel = 5; break;
    case Effect::Auto:
        if (!req.is_bgm) channel = audio.free_channel(dc4::AudioGroup::Se);
        break;
    }
    dc4::AudioPlayback opts;
    opts.loop = req.loop;
    audio.play_pcm(channel >= 0 ? channel : 3, std::move(req.pcm), req.rate, req.channels, opts);
}

void SceneRunner::sync_minigame() {
    if (dcsv_circus_party_) {
        if (dcsv_circus_party_->take_stop_bgm_request() && audio_) {
            audio_->stop_bgm();
        }
        DcsvCircusPartyMinigame::PcmRequest req;
        while (dcsv_circus_party_->take_audio_request(&req)) {
            if (audio_) play_circus_audio(*audio_, req);
        }
        if (!dcsv_circus_party_->active()) {
            const int idx = int(dcsv_circus_party_->game()) - 1;
            if (idx >= 0 && idx < 3) {
                dcsv_circus_session_cleared_[idx] = dcsv_circus_party_->cleared_this_run();
            }
            reset_dc1_external_minigame();
            script_wait_ms_ = 0;
            scene_dirty_ = true;
        }
        return;
    }
    if (dcsv_pinball_ && script_wait_pending_ && !dc1_shoot_ && !minigame_) {
        for (std::string se = dcsv_pinball_->take_se_request(); !se.empty(); se = dcsv_pinball_->take_se_request()) {
            if (audio_) {
                const int ch = audio_->free_channel(dc4::AudioGroup::Se);
                audio_->play_file(ch >= 0 ? ch : 3, se);
            }
        }
        for (std::string voice = dcsv_pinball_->take_voice_request(); !voice.empty(); voice = dcsv_pinball_->take_voice_request()) {
            scene_audio_.play_system_voice(voice);
        }
        if (!dcsv_pinball_->active()) {
            using Out = DcsvPinballMinigame::Outcome;
            const auto out = dcsv_pinball_->outcome();
            if (out == Out::StartGame) {
                vm_.write_variable(6, 3, 1);
            } else if (out == Out::ExitToMenu) {
                vm_.write_variable(6, 3, 2);
            } else if (out == Out::TriggerHanabi) {
                vm_.write_variable(6, 2, 1);
                vm_.write_variable(6, 4, 2);
                vm_.write_variable(6, 5, 0);
            } else if (out == Out::RetryGame) {
                vm_.write_variable(6, 2, 0);
                vm_.write_variable(6, 4, 0);
                vm_.write_variable(6, 5, 0);
            } else if (out == Out::ReturnTitle) {
                vm_.write_variable(6, 2, 0);
                vm_.write_variable(6, 4, 1);
                vm_.write_variable(6, 5, 0);
            }
            script_wait_ms_ = 0;
            scene_dirty_ = true;
        }
        return;
    }
    if (dc1_shoot_) {
        std::string bgm_path;
        bool stop_only = false;
        if (dc1_shoot_->take_bgm_request(&bgm_path, &stop_only) && audio_) {
            if (stop_only || !audio_->play_bgm_file(bgm_path, 0, 0, true)) audio_->stop_bgm();
        }
        for (std::string se = dc1_shoot_->take_se_request(); !se.empty(); se = dc1_shoot_->take_se_request()) {
            if (audio_) {
                const int ch = audio_->free_channel(dc4::AudioGroup::Se);
                audio_->play_file(ch >= 0 ? ch : 3, se);
            }
        }
        std::vector<uint8_t> voice_blob;
        while (dc1_shoot_->take_voice_blob_request(&voice_blob)) {
            if (audio_ && !voice_blob.empty()) {
                audio_->play_voice_blob(voice_blob.data(), voice_blob.size());
            }
        }
        if (!dc1_shoot_->active()) {
            reset_dc1_external_minigame();
            script_wait_ms_ = 0;
            scene_dirty_ = true;
        }
        return;
    }
    if (!minigame_) return;
    if (minigame_->take_music_start()) {
        dc4::MesCommand music;
        music.kind = dc4::CmdKind::Words4;
        music.op = uint8_t(dc4::Opcode::PLAY_BGM);
        music.words[0] = 214;
        scene_audio_.dispatch(music);
    }
    for (int id = minigame_->take_sound_effect(); id >= 0; id = minigame_->take_sound_effect()) {
        dc4::MesCommand sound;
        sound.kind = dc4::CmdKind::Words4;
        sound.op = uint8_t(dc4::Opcode::PLAY_SE);
        sound.words[0] = uint16_t(id);
        scene_audio_.dispatch(sound);
    }
    if (!minigame_->active()) {
        // Forced scene exits discard this session; only the game's exit commits it.
        const int index = minigame_->kind() == 0 ? 16 : 18;
        set_variable(100, index, minigame_->wins());
        set_variable(100, index + 1, minigame_->losses());
        minigame_.reset();
        script_wait_ms_ = 0;
        scene_dirty_ = true;
    }
}

void SceneRunner::minigame_pointer(int action, int x, int y) {
    if (dcsv_circus_party_) {
        dcsv_circus_party_->pointer(action, x, y);
        sync_minigame();
        return;
    }
    if (dcsv_pinball_ && dcsv_pinball_->active()) {
        dcsv_pinball_->pointer(action, x, y);
        sync_minigame();
        return;
    }
    if (dc1_shoot_) {
        dc1_shoot_->pointer(action, x, y);
        sync_minigame();
        return;
    }
    if (!minigame_) return;
    minigame_->pointer(action, x, y);
    sync_minigame();
}

void SceneRunner::minigame_key(Dc2dmMinigame::Key key) {
    if (dcsv_circus_party_) {
        dcsv_circus_party_->key(key);
        sync_minigame();
        return;
    }
    if (dcsv_pinball_ && dcsv_pinball_->active()) {
        dcsv_pinball_->key(key);
        sync_minigame();
        return;
    }
    if (dc1_shoot_) {
        dc1_shoot_->key(key);
        sync_minigame();
        return;
    }
    if (!minigame_) return;
    minigame_->key(key);
    sync_minigame();
}

std::string SceneRunner::minigame_save_dir() const {
    if (dc4::bridge_path(data_) && !auto_save_path_.empty())
        return std::filesystem::u8path(auto_save_path_).parent_path().u8string() + "/";
    return data_ + "/SaveData/";
}

bool SceneRunner::launch_dc1_external_minigame(const std::string& command) {
    const std::string lower = dc4::save_lower(command);
    if (lower.find("circus.exe") != std::string::npos) {
        auto game_id = DcsvCircusPartyMinigame::Game::JetCoaster;
        if (lower.find("/2") != std::string::npos) game_id = DcsvCircusPartyMinigame::Game::ForestRun;
        else if (lower.find("/3") != std::string::npos) game_id = DcsvCircusPartyMinigame::Game::HorrorDoor;

        const std::string tcd_path = dc4::resolve_asset(data_ + "/CircusPt/DATA.TCD");
        const std::string save_path = minigame_save_dir() + "dcsv-circuspt.dat";
        auto cp = std::make_unique<DcsvCircusPartyMinigame>();
        const uint32_t seed = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
        if (!cp->start(game_id, tcd_path, save_path, seed, &last_error_)) return false;
        scene_audio_.stop_bgm();
        dcsv_circus_party_ = std::move(cp);
        sync_minigame();
        script_wait_pending_ = true;
        script_wait_ms_ = -1;
        script_wait_skippable_ = false;
        scene_dirty_ = true;
        return true;
    }
    Dc1ShootMinigame::Edition edition;
    std::string sub_dir;
    std::string rank_name;
    if (lower.find("dcshoot2.exe") != std::string::npos) {
        edition = Dc1ShootMinigame::Edition::AfterBanana2;
        sub_dir = "dcshoot2/advdata";
        rank_name = "dcshoot2-rank.dat";
    } else if (lower.find("dcshoot.exe") != std::string::npos) {
        edition = Dc1ShootMinigame::Edition::AfterBanana1;
        sub_dir = "banana/advdata";
        rank_name = "dcshoot-rank.dat";
    } else {
        return false;
    }

    const std::string root = dc4::resolve_asset(data_ + "/" + sub_dir);
    if (!dc4::asset_exists(root + "/st/init.bon") && !dc4::asset_exists(root + "/st/init00.bon")) {
        return false;
    }
    const std::string rank_path = minigame_save_dir() + rank_name;
    auto game = std::make_unique<Dc1ShootMinigame>();
    const uint32_t seed = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
    if (!game->start(edition, root, rank_path, seed, &last_error_)) return false;
    scene_audio_.stop_bgm();
    dc1_shoot_ = std::move(game);
    sync_minigame();
    script_wait_pending_ = true;
    script_wait_ms_ = -1;
    script_wait_skippable_ = false;
    scene_dirty_ = true;
    return true;
}

bool SceneRunner::handle_dcsv_pinball_opcode(uint16_t p1, uint16_t p2) {
    if (!dcsv_pinball_) {
        dcsv_pinball_ = std::make_unique<DcsvPinballMinigame>();
        const uint32_t seed = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
        dcsv_pinball_->configure(data_, minigame_save_dir() + "dcsv-pinball-rank.dat", seed);
    }
    if (p1 == 15) {
        dcsv_pinball_->reset_game();
        return true;
    }
    bool started = false;
    if (p1 == 20 && p2 == 0) started = dcsv_pinball_->enter_title();
    else if (p1 == 20 && p2 == 1) started = dcsv_pinball_->enter_hanabi();
    else if (p1 == 16) started = dcsv_pinball_->enter_play();
    if (!started) {
        vm_.write_variable(6, 3, 2);
        return true;
    }
    script_wait_pending_ = true;
    script_wait_ms_ = -1;
    script_wait_skippable_ = false;
    scene_dirty_ = true;
    sync_minigame();
    return true;
}

void SceneRunner::handle_dcsv_circus_status_opcode(uint16_t p2) {
    // DCSV.EXE 0x1C (12, 0..5) reads registry flags into var(7, 0):
    //   0 = MiniGameA (/3 Sakura route), 1 = MiniGameB (/1 Kotori route), 2 = MiniGameC (/2 Nemu route)
    //   3..5 = bananaA..C (After Banana 2 bonus CG flags in CG_SS.mes)
    bool cleared = false;
    if (p2 <= 2) {
        // Map p2 -> Circus Party game index: p2=1 -> /1 (idx 0), p2=2 -> /2 (idx 1), p2=0 -> /3 (idx 2)
        const int idx = (p2 == 1) ? 0 : (p2 == 2 ? 1 : 2);
        const auto persist = DcsvCircusPartyMinigame::load_persistent_state(minigame_save_dir() + "dcsv-circuspt.dat");
        cleared = dcsv_circus_session_cleared_[idx] || persist.cleared[idx];
    } else if (p2 <= 5) {
        const int idx = int(p2 - 3);
        const auto persist = DcsvCircusPartyMinigame::load_persistent_state(minigame_save_dir() + "dcsv-circuspt.dat");
        cleared = persist.cleared[idx] || dc4::asset_exists(minigame_save_dir() + "dcshoot2-rank.dat");
    }
    vm_.write_variable(7, 0, cleared ? 1 : 0);
}

void SceneRunner::finish_script_wait() {
    if (!script_wait_pending_ || !script_wait_skippable_) return;
    ds_lens_.elapsed_ms = ds_lens_.parameters.duration_ms;
    if (dc2dm_ending_.active) finish_dc2dm_ending(true);
    if (ending_.active) finish_multi_ending(true);
    finish_dcpc_pan();
    if (dc2pc_transition_active_) finish_dc2pc_transition();
    finish_dc2dm_transition();
    finish_dalsegno_break();
    if (transition_active_) finish_transition();
    screen_effect_.clear();
    if (std::exchange(dcpc_title_hold_, false)) {
        if (!vm_.jump("menu1")) last_error_ = vm_.error();
    } else if (!input_skip_label_.empty()) {
        if (!vm_.jump(input_skip_label_)) last_error_ = vm_.error();
    }
    script_wait_ms_ = 0;
    script_wait_pending_ = false;
    credits_active_ = false;
    scene_dirty_ = true;
}

bool SceneRunner::dispatch_dcpc_command(const MesCommand& c) {
    const int sheet_slot = std::exchange(dcpc_sheet_slot_, -1);
    switch (c.raw_op) {
    case 0x03:
    case 0x04:
        track_dcpc_checkpoint(c);
        return true;
    case 0x07:
    case 0x09:
        return true;
    case 0x0A:
        if (dc4::save_lower(script_name_) == "start.mes" && vm_.has_label("window")) {
            jump_to_label("window");
            scene_chips_.clear();
            scene_dirty_ = true;
            return true;
        }
        if (dcpc_config_active()) {
            sync_dcpc_audio();
            persist_dcpc_system_voice();
        }
        dc2pc_button_wait_ = !dc2pc_scene_buttons_.empty() || (c.p1 == 0 && !dc2pc_back_label_.empty());
        if (dc2pc_button_wait_) dc2pc_present_pending_ = dc2pc_black_ = false;
        script_wait_skippable_ = !dc2pc_button_wait_;
        break;
    case 0x0D:
        start_dcpc_transition(c.p1, c.p2);
        return true;
    case 0x12:
        if (dcpc_gallery_active_ && c.p1 == 0 && c.p2 == 1) {
            script_wait_ms_ = kDcpcGalleryClickWait;
            script_wait_pending_ = script_wait_skippable_ = true;
            ++dcpc_gallery_revision_;
            return true;
        }
        // main.mes waits here for the player to open the menu before replaying OP.
        if (c.p1 == 160 && dc2pc_back_label_ == "menu1" &&
            dc4::save_lower(script_name_) == "main.mes" && vm_.has_label("menu1")) {
            dcpc_title_hold_ = script_wait_pending_ = script_wait_skippable_ = true;
            script_wait_ms_ = animation_enabled_ ? 3200 : 0;
            return true;
        }
        if ((c.p2 & 4) && (!c.p1 || !dc2pc_wait_reference_valid_)) {
            dc2pc_wait_reference_ms_ = dc2pc_clock_ms_;
            dc2pc_wait_reference_valid_ = true;
            return true;
        }
        if (c.p2 & 4) {
            dc2pc_wait_reference_ms_ += double(c.p1) * 200.0;
            script_wait_ms_ = animation_enabled_ ? std::max(0.0, dc2pc_wait_reference_ms_ - dc2pc_clock_ms_) : 0;
            script_wait_skippable_ = !input_skip_label_.empty();
            script_wait_pending_ = script_wait_ms_ != 0;
            scene_dirty_ = true;
            return true;
        }
        script_wait_skippable_ = ((c.p2 & 1) != 0) || !input_skip_label_.empty();
        break;
    case 0x15:
        if (c.p1 == 4 && c.p2 == 1) write_dcpc_autosave();
        if (c.p1 == 6) dcpc_history_.clear();
        return true;
    case 0x1B:
        stage_dcpc_autosave(c);
        return true;
    case 0x1D:
        if (c.p1 == 1 && c.p2 <= 1) set_dcpc_story_date(c.p2 == 0);
        else if (c.p1 == 11 && animation_enabled_) start_dcpc_staff_ending();
        return true;
    case 0x22:
        if (c.p1 != 0 || c.p2 != 0) return false;
        scene_chips_.clear();
        pending_scene_blit_ = false;
        scene_dirty_ = true;
        return true;
    case 0x25:
    case 0x26:
        dcpc_sheet_slot_ = c.p1;
        return true;
    case 0x2B:
        set_dcpc_petals(c.p1, c.p2);
        return true;
    case 0x2F:
    case 0x30:
    case 0x31:
        load_sheet(c.raw_op - 0x2E, c.str);
        return true;
    case 0x33:
    case 0x34:
    case 0x60:
        apply_dcpc_sprite_command(c);
        return true;
    case 0x35:
        if (c.str != "-" || dc4::save_lower(script_name_) != "cv.mes") return false;
        scene_audio_.play_system_voice(c.str);
        return true;
    case 0x3C:
        dc2pc_back_label_ = c.str;
        return true;
    case 0x3E:
        if (!dc2pc_scene_buttons_.empty()) dc2pc_scene_buttons_.back().system_voice = c.str;
        return true;
    case 0x40:
        dc1_confirm_.yes_label = c.str;
        return true;
    case 0x41:
        dc1_confirm_.no_label = c.str;
        return true;
    case 0x44:
        open_dc1_confirm_prompt(c.str);
        return true;
    case 0x46:
        if (sheet_slot >= 0) load_dcpc_sheet(sheet_slot, c.str);
        return true;
    case 0x5E:
        start_dcpc_pan(c);
        return true;
    default:
        return false;
    }
    const bool voice_delay = c.raw_op == 0x0A && c.p1 == 2 && c.p2 == 1 && voice_playing();
    const bool timed = c.p1 && (animation_enabled_ || dc2pc_button_wait_ || voice_delay);
    script_wait_ms_ = timed ? c.p1 * 200.0 : dc2pc_button_wait_ ? -1 : 0;
    script_wait_pending_ = script_wait_ms_ != 0;
    scene_dirty_ = true;
    return true;
}

void SceneRunner::start_dcpc_pan(const MesCommand& c) {
    const std::array<int16_t, 2> target{int16_t(c.words[0]), int16_t(c.words[1])};
    if (c.words[2] != 0) {
        dcpc_background_offset_ = target;
        scene_dirty_ = true;
        return;
    }
    const int distance = std::max(std::abs(target[0] - dcpc_background_offset_[0]),
                                  std::abs(target[1] - dcpc_background_offset_[1]));
    if (!distance) return;
    auto& pan = dcpc_pan_;
    pan.from = dcpc_background_offset_;
    pan.to = target;
    pan.step = 2 << std::clamp(variable(99, 12), 0, 3);
    pan.blend = effects_enabled_ && visual_effects_enabled_ ? std::min(int(c.words[3]), 16) : 0;
    const int ticks = (distance + pan.step - 1) / pan.step;
    pan.duration_ms = (ticks + (pan.blend ? 17 - pan.blend : 0)) * 10;
    if (!animation_enabled_) {
        finish_dcpc_pan();
        return;
    }
    const auto background = layers_.find(1);
    if (background != layers_.end()) pan.scaled_background = scale_opaque_background(background->second);
    script_wait_ms_ = pan.duration_ms;
    script_wait_pending_ = script_wait_skippable_ = true;
}

void SceneRunner::update_dcpc_pan(uint32_t elapsed_ms) {
    auto& pan = dcpc_pan_;
    if (!pan.duration_ms) return;
    const uint32_t previous_tick = pan.elapsed_ms / 10;
    pan.elapsed_ms += std::min(elapsed_ms, pan.duration_ms - pan.elapsed_ms);
    if (pan.elapsed_ms >= pan.duration_ms) {
        finish_dcpc_pan();
        return;
    }
    const uint32_t current_tick = pan.elapsed_ms / 10;
    if (current_tick == previous_tick) return;
    const int travel = int(current_tick) * pan.step;
    for (size_t axis = 0; axis < dcpc_background_offset_.size(); ++axis) {
        const int delta = pan.to[axis] - pan.from[axis];
        dcpc_background_offset_[axis] = int16_t(pan.from[axis] + std::clamp(delta, -travel, travel));
    }
    scene_dirty_ = true;
    compose_scene();
    if (pan.blend && dc2pc_displayed_frame_.size() == scene_frame_.size()) {
        // Keep the trail's decay tied to the 10 ms clock with one composition per update.
        const int previous_weight = int(std::lround(256 * std::pow(
            1.0 - pan.blend / 16.0, current_tick - previous_tick)));
        const int current_weight = 256 - previous_weight;
        for (size_t i = 0; i < scene_frame_.size(); i += 4)
            for (size_t channel = i; channel < i + 3; ++channel) {
                auto& pixel = dc2pc_displayed_frame_[channel];
                pixel = uint8_t((pixel * previous_weight + scene_frame_[channel] * current_weight) >> 8);
            }
    } else dc2pc_displayed_frame_ = scene_frame_;
    dc2pc_black_ = false;
    dc2pc_present_pending_ = true;
}

void SceneRunner::finish_dcpc_pan() {
    if (!dcpc_pan_.duration_ms) return;
    dcpc_background_offset_ = dcpc_pan_.to;
    scene_dirty_ = true;
    compose_scene();
    dcpc_pan_ = {};
    dc2pc_displayed_frame_ = scene_frame_;
    dc2pc_black_ = false;
    dc2pc_present_pending_ = true;
    script_wait_ms_ = 0;
}

void SceneRunner::apply_dcpc_sprite_command(const MesCommand& c, bool decode) {
    if (c.raw_op == 0x60) {
        for (size_t i = 0; i < dcpc_sprite_positions_.size(); ++i)
            dcpc_sprite_positions_[i] = int16_t(c.words[i]);
        return;
    }
    const bool body = c.raw_op == 0x33;
    const std::string* refs[] = {&c.str, &c.dcpc_second_sprite};
    for (int i = 0; i < 2; ++i) {
        const int index = body ? i : i + 2;
        auto& sprite = sprites_[index];
        const auto& ref = *refs[i];
        if (ref == "-") sprite = {};
        else if (!ref.empty()) {
            if (decode) load_bst(index, ref, index + 4);
            else sprite.name = ref;
        }
        if (!body) continue;
        sprite.cur_x = dcpc_sprite_positions_[2 * i];
        sprite.cur_y = dcpc_sprite_positions_[2 * i + 1];
    }
    scene_dirty_ = true;
}

bool SceneRunner::dispatch_dc1_fandisk_command(const MesCommand& c) {
    switch (c.raw_op) {
    case 0x03:
    case 0x04:
        track_dcpc_checkpoint(c);
        return true;
    case 0x07:
    case 0x09:
    case 0x0F:
    case 0x14:
        return true;
    case 0x57:
        dc1_confirm_.x = int16_t(c.words[0]);
        dc1_confirm_.y = int16_t(c.words[1]);
        return true;
    case 0x16:
        if (c.p1 == 4 && c.p2 == 1) write_dcpc_autosave();
        if (c.p1 == 6) dcpc_history_.clear();
        return true;
    case 0x1A:
        stage_dcpc_autosave(c);
        return true;
    case 0x0A:
        if (dc4::save_lower(script_name_) == "start.mes" && vm_.has_label("window")) {
            jump_to_label("window");
            scene_chips_.clear();
            scene_dirty_ = true;
            return true;
        }
        if (dcpc_config_active()) {
            sync_dcpc_audio();
            persist_dcpc_system_voice();
        }
        dc2pc_button_wait_ = !dc2pc_scene_buttons_.empty() || (c.p1 == 0 && !dc2pc_back_label_.empty());
        if (dc2pc_button_wait_) dc2pc_present_pending_ = dc2pc_black_ = false;
        script_wait_skippable_ = !dc2pc_button_wait_;
        break;
    case 0x0D:
        start_dcpc_transition(c.p1, c.p2);
        return true;
    case 0x0E:
        ds_quit_requested_ = true;
        scene_end_ = true;
        return true;
    case 0x12:
        if (dcpc_gallery_active_ && c.p1 == 0 && c.p2 == 1) {
            script_wait_ms_ = kDcpcGalleryClickWait;
            script_wait_pending_ = script_wait_skippable_ = true;
            ++dcpc_gallery_revision_;
            return true;
        }
        if (c.p1 == 160 && dc2pc_back_label_ == "menu1" &&
            dc4::save_lower(script_name_) == "main.mes" && vm_.has_label("menu1")) {
            dcpc_title_hold_ = script_wait_pending_ = script_wait_skippable_ = true;
            script_wait_ms_ = animation_enabled_ ? 3200 : 0;
            return true;
        }
        if ((c.p2 & 4) && (!c.p1 || !dc2pc_wait_reference_valid_)) {
            dc2pc_wait_reference_ms_ = dc2pc_clock_ms_;
            dc2pc_wait_reference_valid_ = true;
            return true;
        }
        if (c.p2 & 4) {
            dc2pc_wait_reference_ms_ += double(c.p1) * 200.0;
            script_wait_ms_ = animation_enabled_ ? std::max(0.0, dc2pc_wait_reference_ms_ - dc2pc_clock_ms_) : 0;
            script_wait_skippable_ = !input_skip_label_.empty();
            script_wait_pending_ = script_wait_ms_ != 0;
            scene_dirty_ = true;
            return true;
        }
        if (c.p1 == 0 && c.p2 == 1) {
            script_wait_ms_ = -1;
            script_wait_pending_ = script_wait_skippable_ = true;
            scene_dirty_ = true;
            return true;
        }
        script_wait_skippable_ = ((c.p2 & 1) != 0) || !input_skip_label_.empty();
        break;
    case 0x13:
        if ((c.p1 & 2) && animation_enabled_ && audio_ && audio_->device_ready() && voice_playing() &&
            audio_->master_volume() > 0 && audio_->user_volume(dc4::AudioGroup::Voice) > 0) {
            script_wait_pending_ = true;
            script_wait_skippable_ = false;
            script_wait_ms_ = kDc2dmVoiceWait;
        }
        return true;
    case 0x1B:
        if (dcpc_config_active() && !dcpc_config_return_.empty()) return resume_dcpc_config();
        return true;
    case 0x1C:
        if (c.p1 == 1 && c.p2 <= 1) set_dcpc_story_date(c.p2 == 0);
        else if (c.dcas && c.p1 == 20 && c.p2 == 0) set_dcas_calendar_season();
        else if (c.dcsv && c.p1 == 12 && c.p2 <= 5) handle_dcsv_circus_status_opcode(c.p2);
        else if (c.dcsv && (c.p1 == 15 || c.p1 == 16 || c.p1 == 20)) handle_dcsv_pinball_opcode(c.p1, c.p2);
        return true;
    case 0x22:
        if (c.p1 == 0 && c.p2 == 0) {
            scene_chips_.clear();
            pending_scene_blit_ = false;
            scene_dirty_ = true;
        }
        return true;
    case 0x26:
        set_dcpc_petals(c.p1, c.p2);
        return true;
    case 0x2D:
        load_sheet(c.p1 + 11, c.str);
        if (c.p1 == 0) {
            const auto image = sheets_.find(11);
            if (image != sheets_.end()) sheets_[37] = image->second;
        }
        return true;
    case 0x2E: {
        const size_t idx = size_t(c.p1);
        if (idx < sprites_.size()) {
            if (c.str == "-") sprites_[idx] = {};
            else if (!c.str.empty()) load_bst(int(idx), c.str, int(idx + 4));
            scene_dirty_ = true;
        }
        return true;
    }
    case 0x30: {
        const auto target = dc4::save_lower(c.str);
        if (target == "advmenu") {
            set_sidebar_visible(true);
            return true;
        }
        if (target == "option") {
            const auto current = dc4::save_lower(script_name_);
            if (current == "main.mes" || current == "sinariomenu.mes") {
                const std::string path = dc4::resolve_asset(data_ + "/MES/option.mes");
                return load_script(path);
            }
            return open_dcpc_config();
        }
        return true;
    }
    case 0x34:
    case 0x35:
    case 0x36:
        load_sheet(c.raw_op - 0x34 + 6, c.str);
        return true;
    case 0x3C:
        launch_dc1_external_minigame(c.str);
        return true;
    case 0x3E:
        dc2pc_back_label_ = c.str;
        return true;
    case 0x3F:
        input_skip_label_ = c.str;
        return true;
    case 0x40:
        if (!dc2pc_scene_buttons_.empty()) dc2pc_scene_buttons_.back().system_voice = c.str;
        return true;
    case 0x42:
        dc1_confirm_.yes_label = c.str;
        return true;
    case 0x43:
        dc1_confirm_.no_label = c.str;
        return true;
    case 0x46:
        open_dc1_confirm_prompt(c.str);
        return true;
    case 0x54:
        dc1_has_pending_caption_ = true;
        dc1_pending_caption_x_ = int16_t(c.words[0]);
        dc1_pending_caption_y_ = int16_t(c.words[1]);
        dc1_pending_caption_flags_ = c.words[2];
        dc1_pending_caption_state_ = (c.words[3] == 9 || c.words[3] == 99) ? 0 : c.words[3];
        return true;
    case 0x48: {
        const bool had = std::exchange(dc1_has_pending_caption_, false);
        if (!had || dc2pc_scene_buttons_.empty()) return true;
        const int st = dc1_pending_caption_state_;
        if (st < 0 || st >= 3) return true;
        bool small_font = false;
        std::u16string text = format_dc1_caption(c.str, &small_font);
        if (text.empty()) return true;
        const int flags = dc1_pending_caption_flags_ | (small_font ? 0x1000 : 0);
        dc2pc_scene_buttons_.back().captions[size_t(st)].push_back(
            ButtonCaption{dc1_pending_caption_x_, dc1_pending_caption_y_, flags, std::move(text)});
        scene_dirty_ = true;
        return true;
    }
    case 0x64:
        scene_chip_origin_x_ = int16_t(c.words[0]);
        scene_chip_origin_y_ = int16_t(c.words[1]);
        return true;
    case 0x65:
        start_dcpc_pan(c);
        return true;
    case 0x67:
        if (c.words[2] < sprites_.size()) {
            sprites_[c.words[2]].cur_x = int16_t(c.words[0]);
            sprites_[c.words[2]].cur_y = int16_t(c.words[1]);
            scene_dirty_ = true;
        }
        return true;
    default:
        return false;
    }
    const bool voice_delay = c.raw_op == 0x0A && c.p1 == 2 && c.p2 == 1 && voice_playing();
    const bool timed = c.p1 && (animation_enabled_ || dc2pc_button_wait_ || voice_delay);
    script_wait_ms_ = timed ? c.p1 * 200.0 : dc2pc_button_wait_ ? -1 : 0;
    script_wait_pending_ = script_wait_ms_ != 0;
    scene_dirty_ = true;
    return true;
}

bool SceneRunner::dispatch_command(const MesCommand& c, size_t& transfers) {
    if (c.dcpc && dispatch_dcpc_command(c)) return true;
    if (c.dc1_fandisk() && dispatch_dc1_fandisk_command(c)) return true;
    // DSAO.exe 0x00424EB8: raw 0x35 settles sprite motions and clears [+0x15F0C].
    if (c.ds && !c.dsif && c.kind == CmdKind::Param2 && c.raw_op == 0x35) {
        for (auto& sprite : sprites_) sprite.finish_motion();
        ds_camera_locked_ = false;
        return true;
    }
    // DC2DM raw 13 tests audio groups. Bit 1 waits for the current voice before the fade.
    if (c.dc2dm && mes_.version == 0x9D72 && c.raw_op == 0x13 && (c.p1 & 2)) {
        if (animation_enabled_ && dc2dm_voice_audible()) {
            script_wait_pending_ = true;
            script_wait_skippable_ = false;
            script_wait_ms_ = kDc2dmVoiceWait;
        }
        return true;
    }
    if (mes_.dc2pc_story_controls && c.raw_op == 0x3B) {
        dc2pc_back_label_ = c.str;
        return true;
    }
    if (mes_.dc2pc_story_controls && c.raw_op == 0x2D && c.str == "advmenu" && set_sidebar_visible(true)) {
        dc2pc_advmenu_call_ = script_wait_pending_ = true;
        script_wait_skippable_ = false;
        script_wait_ms_ = -1;
        return true;
    }
    if (dispatch_dalsegno_ui(c)) return true;
    if (collect_dialogue_command(c)) return true;
    if (dispatch_dc2dm_message_face(c)) return true;
    if (dc4_message_faces() && dispatch_dc4_message_face(c)) return true;
    using Handler = bool (SceneRunner::*)(const MesCommand&);
    static const auto handlers = [] {
        std::array<std::array<Handler, 256>, 6> table{};
        const auto register_group = [&](CmdKind kind, Handler handler,
                                        std::initializer_list<Opcode> opcodes) {
            for (Opcode opcode : opcodes)
                table[size_t(kind)][opcode_byte(opcode)] = handler;
        };
        register_group(
            CmdKind::Param2, &SceneRunner::dispatch_timing_command,
            {Opcode::WAIT, Opcode::SYSTEM_SERVICE, Opcode::WAIT_INPUT, Opcode::WAIT_INPUT_ALT});
        register_group(CmdKind::Param2, &SceneRunner::dispatch_layer_command,
                       {Opcode::TRANSITION, Opcode::COMMIT_TRANSITION, Opcode::RESET_TRANSITION});
        register_group(CmdKind::Param2, &SceneRunner::dispatch_dc4_effect_command,
                       {Opcode::EFFECT_SETUP, Opcode::SCREEN_EFFECT});
        register_group(CmdKind::Words4, &SceneRunner::dispatch_dc4_effect_command,
                       {Opcode::LENS_PARAMETERS});
        register_group(CmdKind::ParamStr, &SceneRunner::dispatch_layer_command,
                       {Opcode::LOAD_SLOT, Opcode::LEGACY_LOAD_SLOT, Opcode::LOAD_SHEET});
        register_group(CmdKind::Param2, &SceneRunner::dispatch_ui_chip_command,
                       {Opcode::CLEAR_LAYOUT, Opcode::END_CONTROL});
        register_group(CmdKind::ParamStr, &SceneRunner::dispatch_sprite_command,
                       {Opcode::CHARACTER_LAYER, Opcode::EFFECT_LAYER, Opcode::FACE_LAYER});
        register_group(
            CmdKind::Str, &SceneRunner::dispatch_ui_chip_command,
            {Opcode::LOAD_SHEET, Opcode::LEGACY_JUMP, Opcode::JUMP, Opcode::LEGACY_BUTTON_TARGET});
        register_group(CmdKind::Str, &SceneRunner::dispatch_layer_command,
                       {Opcode::BACKGROUND, Opcode::LEGACY_BACKGROUND, Opcode::LEGACY_SHEET_1,
                        Opcode::LEGACY_SHEET_2, Opcode::LEGACY_SHEET_3});
        register_group(CmdKind::Words4, &SceneRunner::dispatch_ui_chip_command,
                       {Opcode::TRANSFER_ALT, Opcode::BUTTON_POSITION, Opcode::CHIP_POSITION,
                        Opcode::LEGACY_CHIP_POSITION_ALT, Opcode::LEGACY_CHIP_POSITION,
                        Opcode::CHIP, Opcode::LEGACY_CHIP, Opcode::MOVIE, Opcode::CONTROL,
                        Opcode::JUMP, Opcode::TRANSFER, Opcode::CHIP_ORIGIN});
        register_group(CmdKind::Words4, &SceneRunner::dispatch_layer_command,
                       {Opcode::COMMIT_LAYERS});
        register_group(CmdKind::Words4, &SceneRunner::dispatch_sprite_command,
                       {Opcode::SPRITE_TRANSFORM, Opcode::SPRITE_SLIDE, Opcode::SPRITE_EFFECT,
                        Opcode::PLAY_EFFECT});
        register_group(CmdKind::Words4, &SceneRunner::dispatch_camera_command,
                       {Opcode::CAMERA_DURATION, Opcode::CAMERA});
        return table;
    }();
    const bool replay_track = (c.opcode() == Opcode::PLAY_BGM || c.opcode() == Opcode::PLAY_BGM_ONCE) &&
                              dc4::save_lower(script_name_) == "music.mes";
    if (scene_audio_.dispatch(c, replay_track))
        return true;
    const auto handler = handlers[size_t(c.kind)][opcode_byte(c.opcode())];
    if (handler == &SceneRunner::dispatch_timing_command && (this->*handler)(c))
        return true;
    // Flow services consume a transfer counter; text accepts every text variant.
    switch (c.kind) {
    case CmdKind::Str:
        switch (c.opcode()) {
        case Opcode::MOVIE:
        case Opcode::TRANSFER:
        case Opcode::TRANSFER_ALT:
            return dispatch_flow_command(c, transfers);
        default:
            break;
        }
        break;
    case CmdKind::ParamStr:
        switch (c.opcode()) {
        case Opcode::INPUT_SKIP_TARGET:
        case Opcode::TRANSFER_WITH_PARAM:
            return dispatch_flow_command(c, transfers);
        default:
            break;
        }
        break;
    case CmdKind::Words4:
        if (c.opcode() == Opcode::PHONE_CHAT)
            return dispatch_flow_command(c, transfers);
        break;
    default:
        break;
    }
    const bool chip_property = c.kind == CmdKind::Words4 &&
                               (c.opcode() == Opcode::CHIP || c.opcode() == Opcode::LEGACY_CHIP ||
                                c.opcode() == Opcode::MOVIE);
    if (!chip_property)
        pending_scene_blit_ = false;
    if (c.kind == CmdKind::Text)
        return dispatch_text_command(c);
    if (handler && handler != &SceneRunner::dispatch_timing_command)
        return (this->*handler)(c);
    return false;
}

bool SceneRunner::dispatch_timing_command(const dc4::MesCommand& c) {
    using K = dc4::CmdKind;
    if (c.ds && !c.dsif && c.kind == K::Param2 &&
        (c.opcode() == dc4::Opcode::WAIT || c.opcode() == dc4::Opcode::WAIT_INPUT ||
         c.opcode() == dc4::Opcode::WAIT_INPUT_ALT)) {
        flush_dalsegno_camera();
    }
    if (c.dc2dm && c.kind == K::Param2 && c.opcode() == dc4::Opcode::SYSTEM_SERVICE) {
        if (c.p1 == 200 && c.p2 <= 1) {
            auto game = std::make_unique<Dc2dmMinigame>();
            const int index = c.p2 == 0 ? 16 : 18;
            if (!game->start(c.p2, variable(100, index), variable(100, index + 1),
                    uint32_t(std::chrono::steady_clock::now().time_since_epoch().count()),
                    [this](const std::string& name, Image* image, std::string* error) {
                        return load_grp_crx(name, image, error);
                    }, &last_error_, animation_enabled_, variable(100, 15) != 0)) {
                scene_end_ = true;
                return true;
            }
            minigame_ = std::move(game);
            sync_minigame();
            script_wait_pending_ = true;
            script_wait_ms_ = -1;
            script_wait_skippable_ = false;
            return true;
        }
        if (c.p1 == 201 && c.p2 <= 1) {
            const int index = c.p2 == 0 ? 16 : 18;
            const int wins = variable(100, index), losses = variable(100, index + 1);
            set_variable(3, 0, wins > losses ? 1 : wins < losses ? 2 : 0);
            return true;
        }
        if (c.p1 == 208) {
            dc2dm_ending_reference_valid_ = true;
            dc2dm_ending_reference_elapsed_ms_ = 0;
            return true;
        }
        if (c.p1 == 209) {
            if (animation_enabled_ && start_dc2dm_ending() && dc2dm_ending_.active) {
                script_wait_pending_ = true;
                script_wait_ms_ = dc2dm_ending_.duration_ms;
                script_wait_skippable_ = vm_.read_variable(100, 29) != 0;
            }
            return true;
        }
    }
    if (c.classic_dc2() && c.kind == K::Param2 && c.opcode() == dc4::Opcode::WAIT) {
        if (!animation_enabled_) return true;
        // Native 0x42448F: bit1 doubles the count and uses 100ms; bit3
        // then overrides that unit to 10ms. Unlike modern scripts, 254/255
        // are ordinary counts. Bit2 measures from an explicitly armed timer.
        const double count = double(c.p1) * ((c.p2 & 2) ? 2 : 1);
        const double unit = (c.p2 & 8) ? 10 : (c.p2 & 2) ? 100 : 200;
        if ((c.p2 & 4) && (!c.p1 || !dc2pc_wait_reference_valid_)) {
            dc2pc_wait_reference_ms_ = dc2pc_clock_ms_;
            dc2pc_wait_reference_valid_ = true;
            return true;
        }
        if ((c.dc2ty || c.dc2fl || c.dc2sc) && dc2ty_draw_pending_) {
            // TY 0x41DFB6 publishes authored drawing before a wait. The
            // timer-arm branch above returns without publishing anything.
            compose_scene();
            dc2pc_displayed_frame_ = scene_frame_;
            dc2pc_black_ = false;
            dc2ty_draw_pending_ = false;
        }
        script_wait_ms_ = c.p1 ? count * unit : -1;
        if (c.p2 & 4) {
            // Native 0x422501 advances the reference by the full interval,
            // so successive timer waits keep cadence even after a late tick.
            dc2pc_wait_reference_ms_ += count * unit;
            script_wait_ms_ = std::max(0.0, dc2pc_wait_reference_ms_ - dc2pc_clock_ms_);
        }
        // The native timer-reference branch precedes input/skip handling.
        script_wait_skippable_ = ((c.p2 & 1) != 0 && !(c.p2 & 4)) || !input_skip_label_.empty();
        script_wait_pending_ = script_wait_ms_ != 0;
        return true;
    }
    if (c.kind == K::Param2 && c.opcode() == dc4::Opcode::WAIT && animation_enabled_) {
        // MesVM+0x7D8 = 200*p1 milliseconds; p2 enables input checking.
        if (c.p1 == 254) {
            double remaining = std::max({screen_effect_remaining_ms(),
                effect_pck_.active ? effect_pck_.duration_ms - effect_pck_.elapsed_ms : 0.0,
                transition_active_ ? transition_duration_ms_ - transition_elapsed_ms_ : 0.0,
                dc3_bg_pan_.active ? std::max(0.0, dc3_bg_pan_.duration_ms - dc3_bg_pan_.elapsed_ms) : 0.0});
            if (c.dsif || c.dc3wy || c.dc3dd) {
                for (const BstSprite& s : sprites_) {
                    if (s.fade.active())
                        remaining = std::max(remaining, (s.fade.duration_frames - s.fade.elapsed_frames) * 1000.0 / 60.0);
                    double move_frames = 0;
                    for (const auto& m : s.moves) move_frames += std::max<double>(0.0, double(m.frames) - double(m.ticks));
                    if (move_frames > 0) remaining = std::max(remaining, move_frames * 1000.0 / 60.0);
                }
            }
            if (remaining > 0) {
                script_wait_ms_ = remaining;
                script_wait_pending_ = true;
                script_wait_skippable_ = true;
                return true;
            }
            return true; // effect/audio wait is already host-driven
        }
        // Opcode 0x15(72) is the introductory wait before Kotori's song performance
        // (EFF\KTR.PCK / KotoRI_uta01.mpg). BGM 43's acapella intro lasts exactly 12.58s
        // (72 eighth-notes at 171.7 BPM), after which the chorus beat drops.
        const double standard_wait = c.p1 == 255 || (!c.p1 && c.p2) ? -1 : 200.0 * c.p1;
        script_wait_ms_ = (c.p1 == 72 && is_dc4_or_dc4ph_) ? 12580.0 : standard_wait;
        if (script_wait_ms_ != 0) {
            script_wait_pending_ = true;
            if (c.dc3pp) script_wait_skippable_ = (c.p2 != 0) || (script_wait_ms_ < 0) || !input_skip_label_.empty();
        }
        return true;
    }
    if (c.kind == K::Param2 && c.opcode() == dc4::Opcode::SYSTEM_SERVICE && animation_enabled_) {
        if (c.dc3pp && c.p1 == 210) {
            start_dc3pp_ending();
            return true;
        }
        if (c.dc2pc && c.p1 == 11 && c.p2 >= 1 && c.p2 <= 4) {
            start_dc2pc_grand_ending(c.p2);
            return true;
        }
        if (c.dc2fl && c.p1 == 11 && c.p2 <= 1) {
            start_dc2fl_ending(c.p2);
            return true;
        }
        if (c.p1 == 9) {
            if (c.dc3wy || c.dc3dd) {
                start_dc3_fandisk_ending(c.dc3dd);
                return true;
            }
            if (c.ds) {
                start_dalsegno_ending(c.dsif, c.p2 != 0);
                return true;
            }
            // MED sets bank3[0]=125 seconds before the native ED.PCK scroller.
            const int seconds = vm_.read_variable(3, 0);
            if (seconds > 0 && seconds <= 3600 && start_credits(uint32_t(seconds) * 1000)) {
                script_wait_pending_ = true;
                script_wait_ms_ = credits_duration_ms_;
            }
            return true;
        }
    }
    if (c.kind == K::Param2 && (c.opcode() == dc4::Opcode::WAIT_INPUT_ALT || c.opcode() == dc4::Opcode::WAIT_INPUT)) {
        if (mes_.dc2pc_story_controls && c.raw_op == 0x0A && !dc2pc_scene_buttons_.empty()) {
            dc2pc_button_wait_ = script_wait_pending_ = true;
            script_wait_skippable_ = false;
            script_wait_ms_ = -1;
            dc2pc_present_pending_ = dc2pc_black_ = false;
            scene_dirty_ = true;
            return true;
        }
        if (!buttons_.empty() || c.p1 == 0) {
            script_wait_pending_ = true;
            script_wait_ms_ = -1;
            if (c.dc3pp && buttons_.empty() && c.p1 == 0) script_wait_skippable_ = true;
            scene_dirty_ = true;
        } else if (c.p1 > 0 && animation_enabled_) {
            script_wait_pending_ = true;
            script_wait_ms_ = double(c.p1) * 16.6;
        }
        return true;
    }
    return false;
}

bool SceneRunner::dispatch_flow_command(const dc4::MesCommand& c, size_t& transfers) {
    using K = dc4::CmdKind;
    if (c.kind == K::Str && c.opcode() == dc4::Opcode::MOVIE) {
        scene_audio_.stop_for_movie();
        if (c.dc2dm && mes_.version == 0x9D72) clear_dc2dm_scene_controls();
        pending_movie_ = c.str;
        pending_movie_is_effect_ = false;
        return true;
    }
    if (((c.kind == K::ParamStr && (c.p1 == 2 || c.p1 == 3)) ||
         (c.kind == K::Str && (c.ds || c.classic_dc2() || c.dcpc))) &&
        c.opcode() == dc4::Opcode::INPUT_SKIP_TARGET) {
        input_skip_label_ = c.str;
        return true;
    }
    if (c.kind == K::Words4 && c.opcode() == dc4::Opcode::PHONE_CHAT) {
        // COMU phone chat manager (MesVM case 171 at 0x430710).
        comu_command(c.words[0], c.words[1], c.words[2], c.words[3]);
        return true;
    }
    if ((c.kind == K::Str && (c.opcode() == dc4::Opcode::TRANSFER || c.opcode() == dc4::Opcode::TRANSFER_ALT)) ||
        (c.kind == K::ParamStr && c.opcode() == dc4::Opcode::TRANSFER_WITH_PARAM)) {
        if (c.str.empty() || c.str[0] == ':' ||
            static_cast<unsigned char>(c.str[0]) < 0x20 ||
            static_cast<unsigned char>(c.str[0]) >= 0x7F) {
            return true;
        }
        if (++transfers > 64) {
            last_error_ = "too many script transfers without dialogue";
            scene_end_ = true;
            return true;
        }
        if (c.dc1()) {
            if ((c.dcpc && c.raw_op == 0x36) || (c.dc1_fandisk() && c.raw_op == 0x31))
                award_dcpc_replay(script_name_);
            dcpc_clear_progress_pending_ |= merge_dcpc_clear_progress();
            if (dcpc_clear_progress_pending_ && save_load_allowed())
                dcpc_clear_progress_pending_ = !persist_dcpc_clear_progress();
        }
        std::string name = c.str;
        std::string system_name = name;
        std::transform(system_name.begin(), system_name.end(), system_name.begin(),
                       [](unsigned char ch) { return char(std::tolower(ch)); });
        if (system_name.size() > 4 && system_name.substr(system_name.size() - 4) == ".mes") {
            system_name.resize(system_name.size() - 4);
        }
        if (dcpc_config_active() && !dcpc_config_return_.empty() && system_name == "advmenu") {
            return resume_dcpc_config();
        }
        if (use_system_menu_ && (system_name == "main" || system_name == "start" ||
            system_name == "config" || system_name == "save" || system_name == "load" ||
            system_name == "cgmode" || system_name == "music" || system_name == "scemode" ||
            system_name == "sce_end" || (c.dc2dm && (system_name == "sc_end" || system_name == "option")) || (c.classic_dc2() && (system_name == "sc_end" || system_name == "option" ||
            system_name.rfind("title_",0)==0 || system_name.rfind("cg_",0)==0 ||
            (system_name.rfind("sce_",0)==0 && !(c.dc2ty && system_name == "sce_select")))))) {
            next_script_ = c.str;
            scene_end_ = true;
            return true;
        }
        if (name.size() < 4 || name.substr(name.size() - 4) != ".mes") name += ".mes";
        if (debug_) printf("scene jump -> %s\n", name.c_str());
        preserving_dialogue_history_ = true;
        const bool loaded = load_script(data_ + "/MES/" + name);
        preserving_dialogue_history_ = false;
        if (!loaded) {
            scene_end_ = true;
        }
        return true;
    }
    return false;
}

bool SceneRunner::dispatch_ui_chip_command(const dc4::MesCommand& c) {
    using K = dc4::CmdKind;
    const bool dc2pc = mes_.dc2pc_story_controls;
    const bool script_controls = dc2pc || c.dc1();
    auto& controls = script_controls ? dc2pc_scene_buttons_ : buttons_;
    if (c.ds && c.kind == K::Words4 && c.opcode() == dc4::Opcode::CHIP_ORIGIN) {
        // DSAO 0x40E4D0 stores only the destination origin.
        scene_chip_origin_x_ = int16_t(c.words[0]);
        scene_chip_origin_y_ = int16_t(c.words[1]);
        return true;
    }
    if ((c.dc2dm || c.dc3()) && c.kind == K::Words4 && c.opcode() == dc4::Opcode::CHIP_ORIGIN) {
        switch (c.words[2]) {
        case 0:
            scene_chip_origin_x_ = int16_t(c.words[0]);
            scene_chip_origin_y_ = int16_t(c.words[1]);
            break;
        case 1:
            scene_chip_origin_x_ += int16_t(c.words[0]);
            scene_chip_origin_y_ += int16_t(c.words[1]);
            break;
        case 2:
            scene_chip_source_x_ = int16_t(c.words[0]);
            scene_chip_source_y_ = int16_t(c.words[1]);
            break;
        case 3: {
            const int value = vm_.read_variable(c.words[3] >> 8, c.words[3] & 0xFF);
            scene_chip_source_x_ = int16_t(c.words[0]) * value;
            scene_chip_source_y_ = int16_t(c.words[1]) * value;
            break;
        }
        }
        return true;
    }
    if (c.kind == K::Param2) {
        if (c.opcode() == dc4::Opcode::CLEAR_LAYOUT) {
            if (script_controls) {
                controls.clear();
                // D.C.P.C. paints the Character Selection panel before resetting controls.
                if (c.dc1()) captured_slider_ = -1;
                if (!c.dcpc && (!c.dc1() || c.p1 == 0)) {
                    scene_chips_.clear();
                    pending_scene_blit_ = false;
                }
                scene_dirty_ = true;
            }
            if (c.dc2dm) {
                buttons_.resize(std::min(buttons_.size(), dc2dm_toolbar_count_));
            } else if (dc4::is_dalsegno_version(mes_.version) || dc4::is_dc3_version(mes_.version)) {
                if (c.dsif && c.p1 == 255 && !scene_chips_.empty()) {
                    for (UiChip& ch : scene_chips_) {
                        if (ch.anim_duration_ms > 0) ch.anim_elapsed_ms = ch.anim_duration_ms;
                    }
                    scene_dirty_ = true;
                    snapshot_for_transition();
                    ds_keep_transition_snap_ = transition_pending_;
                }
                buttons_.clear();
                scene_chips_.clear();
                captured_slider_ = -1;
                ds_captions_.clear();
                dc3dd_grid_ = {};
                ds_has_caption_ = false;
                ds_focus_ = -1;
                scene_dirty_ = true;
            }
            pending_button_ = UiButton{};
            pending_has_button_ = false;
            return true;
        }
        if (c.opcode() == dc4::Opcode::END_CONTROL) {
            if (dc2pc) controls.clear();
            pending_has_button_ = false;
            return true;
        }
    }
    const bool is_button_chip_pos = (c.kind == K::Words4 && (c.opcode() == dc4::Opcode::TRANSFER_ALT || c.opcode() == dc4::Opcode::BUTTON_POSITION));
    const bool is_chip_pos = (c.kind == K::Words4 && (c.opcode() == dc4::Opcode::CHIP_POSITION || c.opcode() == dc4::Opcode::LEGACY_CHIP_POSITION_ALT || c.opcode() == dc4::Opcode::LEGACY_CHIP_POSITION));
    const bool is_chip_prop = (c.kind == K::Words4 && (c.opcode() == dc4::Opcode::CHIP || c.opcode() == dc4::Opcode::LEGACY_CHIP || c.opcode() == dc4::Opcode::MOVIE));
    const bool is_button_rect = (c.kind == K::Words4 && (c.opcode() == dc4::Opcode::CONTROL || c.opcode() == dc4::Opcode::JUMP || c.opcode() == dc4::Opcode::TRANSFER));
    const bool is_button_target = (c.kind == K::Str && pending_has_button_ &&
                                   (c.opcode() == dc4::Opcode::LOAD_SHEET || c.opcode() == dc4::Opcode::LEGACY_JUMP ||
                                    c.opcode() == dc4::Opcode::JUMP || c.opcode() == dc4::Opcode::LEGACY_BUTTON_TARGET ||
                                    c.opcode() == dc4::Opcode::LABEL));

    if (pending_scene_blit_ && !is_chip_prop) {
        pending_scene_blit_ = false;
    }

    if (is_button_chip_pos) {
        int src_x = (c.opcode() == dc4::Opcode::TRANSFER_ALT) ? (int16_t(c.words[0]) - int16_t(c.words[2])) : int(c.words[2]);
        int src_y = (c.opcode() == dc4::Opcode::TRANSFER_ALT) ? (int16_t(c.words[1]) - int16_t(c.words[3])) : int(c.words[3]);
        pending_scene_chip_ = UiChip{int16_t(c.words[0]), int16_t(c.words[1]),
                                     src_x, src_y, 0, 0, 0, true};
        pending_scene_blit_ = true;
        pending_chip_is_button_ = true;
        return true;
    }
    if (is_chip_pos) {
        pending_scene_chip_ = UiChip{int16_t(c.words[0]), int16_t(c.words[1]),
                                     c.words[2], c.words[3], 0, 0, 0, true};
        if (c.ds || c.dc1_fandisk()) {
            pending_scene_chip_.dst_x += scene_chip_origin_x_;
            pending_scene_chip_.dst_y += scene_chip_origin_y_;
        }
        if (c.dc2dm || c.dc3()) {
            pending_scene_chip_.dst_x += scene_chip_origin_x_;
            pending_scene_chip_.dst_y += scene_chip_origin_y_;
            pending_scene_chip_.src_x = int16_t(c.words[2]) + scene_chip_source_x_;
            pending_scene_chip_.src_y = int16_t(c.words[3]) + scene_chip_source_y_;
        }
        pending_scene_blit_ = true;
        pending_chip_is_button_ = false;
        return true;
    }
    if (is_chip_prop && pending_scene_blit_) {
        pending_scene_chip_.w = c.words[0];
        pending_scene_chip_.h = c.words[1];
        pending_scene_chip_.sheet = c.words[2];
        if ((c.dc1() || ((c.dc2ty || dc2pc) && !(c.words[2] & 0x40))) && !pending_chip_is_button_) {
            pending_scene_chip_.w -= pending_scene_chip_.src_x;
            pending_scene_chip_.h -= pending_scene_chip_.src_y;
        }
        int state = (c.words[3] == 99 || c.words[3] == 9) ? 0 : c.words[3];
        if (c.dc1()) {
            pending_scene_chip_.sheet &= 0x7F;
            if (pending_chip_is_button_ && !controls.empty() &&
                configure_dcpc_slider(controls.back(), pending_scene_chip_, state)) {
                pending_scene_blit_ = false;
                return true;
            }
        }
        const bool is_ds_chip = dc4::is_dalsegno_version(mes_.version) || dc4::is_dc3_version(mes_.version);
        if (is_ds_chip && !buttons_.empty()) {
            if (c.words[3] == 5) {
                auto& btn = buttons_.back();
                btn.is_slider = true;
                btn.slider_left = pending_scene_chip_.dst_x;
                btn.slider_right = pending_scene_chip_.dst_y;
                btn.slider_count = pending_scene_chip_.src_x;
                btn.slider_bank = pending_scene_chip_.src_y;
                btn.slider_index = c.words[0];
                pending_scene_blit_ = false;
                return true;
            }
            if ((is_dc3pp_profile_ || (ds_music_active_ && (is_dc3wy_profile_ || is_dc3dd_profile_))) &&
                c.words[3] == 2 && buttons_.back().is_slider && pending_scene_chip_.w > 0) {
                buttons_.back().slider_fill = pending_scene_chip_;
                pending_scene_blit_ = false;
                return true;
            }
            if (c.words[3] == 6 && buttons_.back().is_slider) {
                buttons_.back().knob[0] = pending_scene_chip_;
                buttons_.back().has_knob = true;
                pending_scene_blit_ = false;
                return true;
            }
            if (c.words[3] == 8 && buttons_.back().is_slider) {
                buttons_.back().knob[1] = pending_scene_chip_;
                pending_scene_blit_ = false;
                return true;
            }
            if (c.words[3] == 10 && buttons_.back().is_slider) {
                buttons_.back().slider_caption = pending_scene_chip_;
                pending_scene_blit_ = false;
                return true;
            }
        }
        if (pending_chip_is_button_) {
            if (!controls.empty() && state >= 0 && state < 3) {
                controls.back().state[state] = pending_scene_chip_;
                if (is_ds_chip || script_controls) controls.back().layers[state].push_back(pending_scene_chip_);
            }
        } else {
            scene_chips_.push_back(pending_scene_chip_);
            if (c.dc2ty || c.dc2fl || c.dc2sc) dc2ty_draw_pending_ = true;
        }
        pending_scene_blit_ = false;
        scene_dirty_ = true;
        return true;
    }
    if (is_button_rect) {
        const float scale = script_controls ? 1.2f : (c.dc2dm || c.dc3()) ? 1.25f : 1.0f;
        pending_button_ = UiButton{};
        pending_button_.x = int(std::lround(int16_t(c.words[0]) * scale));
        pending_button_.y = int(std::lround(int16_t(c.words[1]) * scale));
        pending_button_.w = int(std::lround(int16_t(c.words[2]) * scale)) - pending_button_.x;
        pending_button_.h = int(std::lround(int16_t(c.words[3]) * scale)) - pending_button_.y;
        if (script_controls) pending_button_.x += 160;
        pending_has_button_ = true;
        return true;
    }
    if (is_button_target) {
        pending_button_.action = c.str;
        controls.push_back(pending_button_);
        pending_has_button_ = false;
        return true;
    }
    return false;
}

void SceneRunner::handle_transition_command(const dc4::MesCommand& c, bool modern_dc4) {
    if (c.ds && !c.dsif && c.p1 != 32) flush_dalsegno_camera();
    if (c.dc2dm && mes_.version == 0x9D72) {
        if (c.p1 == 16) {
            start_dc3_break(c.p2);
            scene_dirty_ = true;
            return;
        }
        if (start_dc2dm_transition(c.p1, c.p2)) return;
    }
    if (c.dc3()) {
        if (c.p1 == 32) std::fill(pending_sprites_.begin(), pending_sprites_.end(), false);
        if (c.p1 == 9) {
            draw(-1);
            Image snap;
            snap.w = kScreenW;
            snap.h = kScreenH;
            snap.name = ":capture";
            snap.rgba = frame_;
            layers_[1] = std::move(snap);
            dc3pp_bg_offset_x_ = 0;
            dc3pp_bg_offset_y_ = 0;
            scene_dirty_ = true;
            return;
        }
        if (c.p1 == 3 || c.p1 == 4 || c.p1 == 6 || (c.p1 == 17 && !(c.dc3pp && c.p2 == 1))) {
            ds_screen_black_ = false;
            if (c.dc3pp) dc2dm_transition_.black = false;
            start_dalsegno_shake(c.p1, c.p2);
            return;
        }
        if (c.p1 == 16) {
            if (c.dc3pp) dc2dm_transition_.black = false;
            start_dc3_break(c.p2);
            if (!dalsegno_dialogue_controls()) buttons_.clear();
            scene_chips_.clear();
            ds_captions_.clear();
            ds_has_caption_ = false;
            ds_focus_ = -1;
            captured_slider_ = -1;
            scene_dirty_ = true;
            return;
        }
        if (c.p1 == 51 || c.p1 == 52) { start_dalsegno_sprite_reaction(c.p1, c.p2); return; }
        if (c.dc3wy || c.dc3dd) {
            if (c.p1 == 5) {
                ds_screen_black_ = false;
                finish_transition();
                scene_dirty_ = true;
                return;
            }
            if (c.p1 == 2) {
                if (!dalsegno_dialogue_controls()) buttons_.clear();
                scene_chips_.clear();
                ds_captions_.clear();
                dc3dd_grid_ = {};
                ds_has_caption_ = false;
                ds_focus_ = -1;
                captured_slider_ = -1;
                scene_dirty_ = true;
                if (animation_enabled_ && effects_enabled_ && visual_effects_enabled_) {
                    snapshot_for_transition();
                    ds_screen_black_ = true;
                    transition_type_ = 0;
                    start_transition(20 * (int(c.p2) + 1), false);
                    if (transition_active_) {
                        script_wait_ms_ = transition_duration_ms_;
                        script_wait_pending_ = script_wait_skippable_ = true;
                    }
                }
                return;
            }
            if (c.p1 == 1) {
                if (!transition_pending_ || transition_snap_.empty()) {
                    transition_snap_.assign(frame_.size(), 0);
                    for (size_t i = 3; i < transition_snap_.size(); i += 4) transition_snap_[i] = 255;
                    transition_pending_ = true;
                }
                ds_screen_black_ = false;
                transition_type_ = 0;
                start_transition(20 * (int(c.p2) + 1), false);
                if (transition_active_) {
                    script_wait_ms_ = transition_duration_ms_;
                    script_wait_pending_ = script_wait_skippable_ = true;
                }
                return;
            }
            if (c.p1 == 0 || c.p1 == 21) {
                ds_screen_black_ = false;
                if (c.p1 == 0) {
                    const std::string cur_stem = dc4::save_lower(std::filesystem::path(script_name_).stem().string());
                    const auto bg_it = layers_.find(1);
                    const std::string bg_name = (bg_it != layers_.end() && bg_it->second.valid())
                        ? dc4::save_lower(bg_it->second.name) : std::string{};
                    const bool gallery_tab_swap = (cur_stem.rfind("sce_", 0) == 0 || cur_stem.rfind("cg_", 0) == 0) &&
                        (bg_name.find("sceback") != std::string::npos || bg_name.find("cgback") != std::string::npos);
                    if (gallery_tab_swap) {
                        finish_transition();
                        transition_pending_ = false;
                        scene_dirty_ = true;
                        return;
                    }
                }
                if (c.p1 == 21) start_dalsegno_wipe(c.p2);
                else start_transition(24 * (int(c.p2) + 1), false);
                if (transition_active_) {
                    script_wait_ms_ = transition_duration_ms_;
                    script_wait_pending_ = script_wait_skippable_ = true;
                }
                return;
            }
        }
    }
    if (c.dc3pp) {
        if (c.p1 == 2 || c.p1 == 20) {
            if (!dc2dm_transition_.pending) snapshot_dc2dm_transition();
            if (!dalsegno_dialogue_controls()) buttons_.clear();
            scene_chips_.clear();
            ds_captions_.clear();
            ds_has_caption_ = false;
            ds_focus_ = -1;
            captured_slider_ = -1;
            scene_dirty_ = true;
        }
        if (c.p1 == 5 && start_dc2dm_transition(0, 1)) return;
        if (start_dc2dm_transition(c.p1, c.p2)) return;
    }
    if (c.classic_dc2() && start_dc2ty_transition(c.p1, c.p2)) return;
    if (c.classic_dc2()) {
        start_dc2pc_transition(c.p1);
        return;
    }
    transition_type_ = c.p1;
    if (c.dsif) {
        if (c.p1 == 1) {
            if (!transition_pending_ || transition_snap_.empty()) {
                transition_snap_.assign(frame_.size(), 0);
                for (size_t i = 3; i < transition_snap_.size(); i += 4) transition_snap_[i] = 255;
                transition_pending_ = true;
            }
            transition_type_ = 0;
            start_transition(30 * (int(c.p2) + 1));
            if (transition_active_) {
                script_wait_ms_ = transition_duration_ms_;
                script_wait_pending_ = script_wait_skippable_ = true;
            }
            return;
        }
        if (c.p1 == 2) {
            buttons_.clear();
            scene_chips_.clear();
            ds_captions_.clear();
            ds_has_caption_ = false;
            ds_focus_ = -1;
            captured_slider_ = -1;
            scene_dirty_ = true;
            if (animation_enabled_ && effects_enabled_ && visual_effects_enabled_) {
                snapshot_for_transition();
                ds_fade_out_pending_ = true;
                ds_fade_out_frames_ = 24 * (int(c.p2) + 1);
            }
            return;
        }
        if (c.p1 == 3 || c.p1 == 4 || c.p1 == 6 || c.p1 == 17) {
            start_dalsegno_shake(c.p1, c.p2);
            return;
        }
        if (c.p1 == 5) {
            ds_fade_out_pending_ = false;
            finish_transition();
            scene_dirty_ = true;
            return;
        }
        if (c.p1 == 51 || c.p1 == 52) {
            start_dalsegno_sprite_reaction(c.p1, c.p2);
            return;
        }
    }
    if (c.ds && !c.dsif && c.p1 == 1) {
        if (!transition_pending_ || transition_snap_.empty()) {
            transition_snap_.assign(frame_.size(), 0);
            for (size_t i = 3; i < transition_snap_.size(); i += 4) transition_snap_[i] = 255;
            transition_pending_ = true;
        }
        transition_type_ = 0;
        start_transition(20 * (int(c.p2) + 1), false);
        if (transition_active_) {
            script_wait_ms_ = transition_duration_ms_;
            script_wait_pending_ = script_wait_skippable_ = true;
        }
        return;
    }
    if (c.ds && c.p1 == 2) {
        buttons_.clear();
        scene_chips_.clear();
        ds_captions_.clear();
        dc3dd_grid_ = {};
        ds_has_caption_ = false;
        ds_focus_ = -1;
        captured_slider_ = -1;
        scene_dirty_ = true;
        if (animation_enabled_ && effects_enabled_ && visual_effects_enabled_) {
            snapshot_for_transition();
            ds_screen_black_ = true;
            transition_type_ = 0;
            start_transition(20 * (int(c.p2) + 1), false);
            if (transition_active_) {
                script_wait_ms_ = transition_duration_ms_;
                script_wait_pending_ = script_wait_skippable_ = true;
            }
        }
        return;
    }
    if (c.ds && !c.dsif && (c.p1 == 3 || c.p1 == 4 || c.p1 == 6 || c.p1 == 17)) {
        start_dalsegno_shake(c.p1, c.p2);
        return;
    }
    if (c.ds && !c.dsif && c.p1 == 5) {
        ds_fade_out_pending_ = false;
        ds_keep_transition_snap_ = false;
        ds_screen_black_ = false;
        finish_transition();
        scene_dirty_ = true;
        return;
    }
    if (c.ds && !c.dsif && (c.p1 == 51 || c.p1 == 52)) {
        start_dalsegno_sprite_reaction(c.p1, c.p2);
        return;
    }
    if (c.ds && c.p1 == 16) {
        start_dalsegno_break();
        return;
    }
    if (c.ds && (c.p1 == 0 || c.p1 == 21)) {
        if (c.p1 == 21) start_dalsegno_wipe(c.p2);
        else start_transition(54 * (int(c.p2) + 1));
        dc4::diag_trail_log("ds_trans p1=%d p2=%d active=%d dur=%.0fms layers=%zu black=%d",
                            int(c.p1), int(c.p2), int(transition_active_), transition_duration_ms_,
                            layers_.size(), int(ds_screen_black_));
        if (transition_active_) {
            script_wait_ms_ = transition_duration_ms_;
            script_wait_pending_ = script_wait_skippable_ = true;
        }
        return;
    }
    if (transition_pending_ && (modern_dc4 ? (c.p1 == 0 || c.p1 == 1) : (c.p1 == 0 && c.p2))) {
        start_transition(20 * (int(c.p2) + 1));
    }
    if (c.p1 == 21) {
        if (!transition_pending_ || transition_snap_.empty()) snapshot_for_transition();
        start_transition(modern_dc4 ? int(c.p2) * 12 : (c.p2 ? std::max(24, int(c.p2) * 12) : 30), !modern_dc4);
    }
    if (c.p1 == 32) {
        if (ds_keep_transition_snap_) {
            ds_keep_transition_snap_ = false;
        } else {
            snapshot_for_transition();
        }
    }
}

void SceneRunner::handle_load_slot_command(const dc4::MesCommand& c, bool modern_dc4) {
    std::string up;
    up.reserve(c.str.size());
    for (char ch : c.str) up.push_back(char(std::toupper((unsigned char)ch)));

    if (((c.dc2dm && mes_.version == 0x9D72) || c.dc3pp) && c.p1 == 12
            && (up.rfind("MSK\\", 0) == 0 || up.rfind("MSK/", 0) == 0 || up == "-")) {
        dc2dm_transition_mask_ = {};
        std::string err;
        if (up != "-") load_grp_crx(c.str, &dc2dm_transition_mask_, &err);
        return;
    }
    if (modern_dc4 && c.p1 == 21 && up.rfind("MSK\\", 0) == 0) {
        Image img;
        std::string err;
        mask_ = Image{};
        if (load_grp_crx(c.str, &img, &err)) { img.name = c.str; mask_ = std::move(img); }
        return;
    }
    if (modern_dc4 && c.p1 == 22 && up.find("EFFCHANGESCREEN") != std::string::npos) {
        Image img;
        std::string err;
        screen_effect_.clear();
        screen_effect_atlas_ = Image{};
        if (load_grp_crx(c.str, &img, &err)) { img.name = c.str; screen_effect_atlas_ = std::move(img); }
        return;
    }
    if (modern_dc4 && (c.p1 == 21 || c.p1 == 22) && c.str == "-") {
        if (c.p1 == 21) mask_ = Image{};
        else { screen_effect_.clear(); screen_effect_atlas_ = Image{}; }
        return;
    }
    if (is_dc4_or_dc4ph_ && (up.find("KTR.PCK") != std::string::npos || up.find("KTR01") != std::string::npos)) {
        effect_movie_ = "KotoRI_uta01.mpg";
    } else if (is_dc4_or_dc4ph_ && (up.find("KTR02.PCK") != std::string::npos || up.find("KTR02") != std::string::npos)) {
        effect_movie_ = "KotoRI_uta02.mpg";
    }
    load_slot(c.p1, c.str);
}

void SceneRunner::clear_sprites_after_background(const dc4::MesCommand& c) {
    if (c.dc1()) return;
    if (c.classic_dc2()) {
        // DC2PC raw30 dismisses native body layers 1..4 even
        // when bodies were loaded earlier in this command batch.
        // Layer 5 and retained assets/transforms are untouched.
        for (size_t i = 0; i < 4; ++i) {
            sprites_[i].visible = false;
            if (!sprites_[i].expression.empty()) sprites_[i].img = Image{};
            sprites_[i].expression.clear();
            sprites_[i].fade = BstSprite::Fade{};
        }
        return;
    }
    if (preserve_scene_) return;
    for (size_t i = 0; i < sprites_.size(); ++i) {
        if ((c.dc2dm || c.dc3pp || dc4_message_faces()) && (i == 8 || i == 9)) continue;
        if (c.ds && i == 13) continue;
        if (pending_sprites_[i]) continue;
        if (c.dc2dm || c.dc3pp) { release_dc2dm_sprite(i); continue; }
        sprites_[i].visible = false;
        sprites_[i].fade = BstSprite::Fade{};
    }
}

void SceneRunner::handle_background_command(const dc4::MesCommand& c, bool modern_dc4) {
    if (c.str == ":n") { preserve_scene_ = true; return; }
    if (c.str == ":r") { preserve_scene_ = false; return; }
    if (c.str.empty() || c.str[0] == ':') return;
    const bool is_bg = c.opcode() == dc4::Opcode::BACKGROUND || c.opcode() == dc4::Opcode::LEGACY_BACKGROUND;
    // Native background commit calls sub_425DB0, which resets the COMU timeline.
    if (modern_dc4 && is_bg) comu_command(65535, 0, 0, 0);
    if (!c.dc1() && !(c.dc3pp && c.str.front() == '*') &&
        c.str.find('\\') == std::string::npos && c.str.find('/') == std::string::npos) return;
    if (is_bg) {
        if (c.dc3()) { dc3pp_bg_offset_x_ = 0; dc3pp_bg_offset_y_ = 0; dc3_bg_pan_ = {}; }
        if (c.ds && !c.dsif && !preserve_scene_) ds_camera_locked_ = false;
        if (c.dc1()) {
            dcpc_background_offset_ = {};
            if (c.str.front() == '*') load_dcpc_gallery_image(c.str);
            else {
                if (dcpc_gallery_active_) reset_dcpc_gallery();
                if (load_layer(1, c.str)) award_dcpc_cg(c.str);
            }
        } else if (c.dc3pp && c.str.front() == '*') {
            uint16_t id = 0;
            const char* begin = c.str.data() + 1;
            const char* end = c.str.data() + c.str.size();
            const auto parsed = std::from_chars(begin, end, id);
            load_dalsegno_catalogue();
            if (parsed.ec == std::errc{} && parsed.ptr == end && id < ds_cg_names_.size()) {
                load_layer(1, ds_cg_names_[id]);
            }
            buttons_.clear();
            ds_captions_.clear();
            ds_has_caption_ = false;
            ds_focus_ = -1;
            captured_slider_ = -1;
        } else if (load_layer(1, c.str) && (c.ds || c.dc3()) && !ds_replay_active_) {
            award_dalsegno_cg(c.str);
        }
        scene_chips_.clear();
        if (c.dc2ty || c.dc2fl || c.dc2sc) dc2ty_draw_pending_ = true;
        if (c.dc2dm || c.dc3()) {
            scene_chip_origin_x_ = scene_chip_origin_y_ = 0;
            scene_chip_source_x_ = scene_chip_source_y_ = 0;
        }
        scene_dirty_ = true;
        clear_sprites_after_background(c);
        if (c.dsif && ds_fade_out_pending_) {
            ds_fade_out_pending_ = false;
            if (animation_enabled_ && effects_enabled_ && visual_effects_enabled_) {
                transition_type_ = 0;
                start_transition(ds_fade_out_frames_, false);
                if (transition_active_) {
                    script_wait_ms_ = transition_duration_ms_;
                    script_wait_pending_ = script_wait_skippable_ = true;
                }
            }
        }
        return;
    }
    if (c.opcode() == dc4::Opcode::LEGACY_SHEET_1) load_sheet(6, c.str);
    else if (c.opcode() == dc4::Opcode::LEGACY_SHEET_2) load_sheet(7, c.str);
    else if (c.opcode() == dc4::Opcode::LEGACY_SHEET_3) load_sheet(8, c.str);
}

bool SceneRunner::dispatch_layer_command(const dc4::MesCommand& c) {
    using K = dc4::CmdKind;
    const bool modern_dc4 = is_dc4_or_dc4ph_ && !c.dc2dm && !c.classic_dc2() &&
        (mes_.version == 0xAAB6 || mes_.version == 0xABB6);
    if ((c.dc2dm || c.ds || c.dc3()) && c.kind == K::ParamStr && c.opcode() == dc4::Opcode::LOAD_SHEET) {
        const int base = c.dc3pp ? 21 : c.dc3wy ? 28 : c.dc3dd ? 36 : c.dsif ? 29 : c.ds ? 26 : 21;
        load_sheet(c.p1 + base, c.str);
        return true;
    }
    if (c.kind == K::Param2 && c.opcode() == dc4::Opcode::TRANSITION) {
        handle_transition_command(c, modern_dc4);
        return true;
    }
    if (c.kind == K::ParamStr && (c.opcode() == dc4::Opcode::LOAD_SLOT || c.opcode() == dc4::Opcode::LEGACY_LOAD_SLOT)) {
        handle_load_slot_command(c, modern_dc4);
        return true;
    }
    if (c.kind == K::Param2 && c.opcode() == dc4::Opcode::COMMIT_TRANSITION) {
        mark_transition_frame(0x36);
        return true;
    }
    if (c.kind == K::Param2 && c.opcode() == dc4::Opcode::RESET_TRANSITION) {
        mark_transition_frame(0x37);
        std::fill(pending_sprites_.begin(), pending_sprites_.end(), false);
        return true;
    }
    if (c.kind == K::Words4 && c.opcode() == dc4::Opcode::COMMIT_LAYERS) {
        mark_transition_frame(0xB4);
        std::fill(pending_sprites_.begin(), pending_sprites_.end(), false);
        return true;
    }
    if (c.kind == K::Str && (c.opcode() == dc4::Opcode::BACKGROUND || c.opcode() == dc4::Opcode::LEGACY_BACKGROUND
            || c.opcode() == dc4::Opcode::LEGACY_SHEET_1 || c.opcode() == dc4::Opcode::LEGACY_SHEET_2
            || c.opcode() == dc4::Opcode::LEGACY_SHEET_3)) {
        handle_background_command(c, modern_dc4);
        return true;
    }
    return false;
}

bool SceneRunner::dispatch_sprite_command(const dc4::MesCommand& c) {
    using K = dc4::CmdKind;
    if (c.ds && c.kind == K::Words4) {
        if (c.raw_op == 0x7E) {
            const size_t index = c.words[3] ? c.words[3] & 15 : c.words[2];
            if (index >= 4 || c.words[3] == 255) return true;
            if (c.words[3] & 0x80) {
                auto& body = sprites_[index];
                body.finish_motion(); body.fade = {};
                pending_sprites_[index] = pending_sprites_[index + 4] = true;
                const double frames = c.words[1] * 12.0;
                if (animation_enabled_ && effects_enabled_ && frames > 0) {
                    body.fade.start_alpha = body.alpha;
                    body.fade.rate_per_frame = -255.0 / frames;
                    body.fade.duration_frames = frames;
                } else {
                    body.visible = sprites_[index + 4].visible = false;
                    body.alpha = 255;
                }
            } else if (c.words[3] & 0x40) {
                if (c.words[0] < 4) {
                    queue_sprite_entrance(index, c.words[0] == 0 ? 1 : c.words[0] == 1 ? 2 : 0,
                                          c.words[0] == 3 ? std::max(1u, c.words[1] * 12u) : 20);
                    pending_sprites_[index] = true;
                }
            } else {
                // DSAO.exe 0x00423575..0x0042359C: while camera-locked, 0x7E
                // (mode & 0x10) is ignored unless bank 3[98] names slot + 1.
                if (!c.dsif && (c.words[3] & 0x10) && ds_camera_locked_ &&
                    variable(3, 98) != int(index + 1)) {
                    return true;
                }
                set_sprite_transform(c.words[0], c.words[1], c.words[2], c.words[3]);
            }
            scene_dirty_ = true;
            return true;
        }
        if (c.raw_op == 0x82) {
            auto& cut = sprites_[12];
            if (!c.words[0] && !c.words[1] && !c.words[2] && !c.words[3]) {
                cut.finish_motion();
                cut.fade = {};
                cut.visible = false;
                cut.alpha = 255;
            } else if (c.words[3] & 0x80) {
                cut.finish_motion();
                cut.fade = {};
                pending_sprites_[12] = true;
                const double frames = std::max(1.0, c.words[1] * 12.0);
                if (animation_enabled_ && effects_enabled_) {
                    cut.fade.start_alpha = cut.alpha;
                    cut.fade.end_alpha = 0;
                    cut.fade.rate_per_frame = -255.0 / frames;
                    cut.fade.duration_frames = frames;
                } else {
                    cut.visible = false;
                    cut.alpha = 255;
                }
            } else if (c.words[3] & 0x40) {
                const uint32_t frames = c.words[0] == 3 ? std::max(1u, c.words[1] * 12u) : 20u;
                queue_sprite_entrance(12, c.words[0] == 0 ? 1 : c.words[0] == 1 ? 2 : 0, frames);
                pending_sprites_[12] = true;
            }
            scene_dirty_ = true;
            return true;
        }
        if (c.raw_op == 0x80) {
            if (!(c.words[2] & 0x10) && c.words[2] < 4)
                queue_sprite_move(c.words[2], int16_t(c.words[0]), int16_t(c.words[1]),
                                  c.words[3] ? c.words[3] * 6u : 60);
            return true;
        }
        if (c.raw_op == 0x8E) {
            if (c.dsif) {
                apply_dalsegno_camera(c.words[0], c.words[1], c.words[2], c.words[3]);
                return true;
            }
            if (c.words[1] == 100) preserve_scene_ = false;
            ds_camera_locked_ = true;
            ds_pending_camera_ = {true, c.words[0], c.words[1], c.words[2], c.words[3], ds_pending_camera_duration_};
            ds_pending_camera_duration_ = 0;
            return true;
        }
        if (c.raw_op == 0x7C || c.raw_op == 0x90 || c.raw_op == 0x91) {
            const bool root = c.raw_op == 0x7C;
            if (!root && c.words[0] >= 3) return true;
            const int slot = root ? 1 : 16 + c.words[0];
            if (!root && !layers_.count(slot)) {
                auto sheet = sheets_.find(slot);
                if (sheet == sheets_.end()) return true;
                layers_[slot] = std::move(sheet->second);
                sheets_.erase(sheet);
            }
            auto layer = layers_.find(slot);
            if (layer == layers_.end()) return true;
            auto& image = layer->second;
            auto [entry, inserted] = ds_background_motion_.try_emplace(slot);
            auto& motion = entry->second;
            if (inserted) {
                motion.to_x = image.native_x;
                motion.to_y = image.native_y;
            }
            motion.from_x = image.native_x;
            motion.from_y = image.native_y;
            if (root || c.raw_op == 0x90) motion.to_x = int16_t(c.words[root ? 0 : 1]);
            if (root || c.raw_op == 0x91) motion.to_y = int16_t(c.words[1]);
            const unsigned frames = !root ? c.words[2] * 12u :
                c.words[2] == 0 ? 120 : c.words[2] == 99 ? c.words[3] * 12u : (c.words[3] + 4u) * 15u;
            motion.elapsed_ms = 0;
            motion.duration_ms = frames * 1000.0 / 60;
            if (!animation_enabled_ || !effects_enabled_ || (root && c.words[2] == 1) || !frames) {
                if (root || c.raw_op == 0x90) image.native_x = motion.to_x;
                if (root || c.raw_op == 0x91) image.native_y = motion.to_y;
                ds_background_motion_.erase(slot);
            }
            image.native_placement = true;
            scene_dirty_ = true;
            return true;
        }
    }
    if (c.kind == K::ParamStr && (c.opcode() == dc4::Opcode::CHARACTER_LAYER || c.opcode() == dc4::Opcode::EFFECT_LAYER || c.opcode() == dc4::Opcode::FACE_LAYER)) {
        if (c.dc2dm || c.dc3pp) {
            if (c.p1 >= 4) return true;
            const size_t index = c.p1 + (c.opcode() == dc4::Opcode::FACE_LAYER ? 4 : 0);
            if (c.str == "-") {
                release_dc2dm_sprite(index);
            } else if (c.str == "." || c.str == "--") {
                // Layer reuse cannot restore a released handle; raw 2B reloads it.
                sprites_[index].visible = sprites_[index].img.valid();
                pending_sprites_[index] = sprites_[index].visible;
            }
            scene_dirty_ = true;
            return true;
        }
        if (c.classic_dc2()) {
            if (c.opcode() == dc4::Opcode::FACE_LAYER) {
                if (c.p1 < 5) load_bst_expression(c.p1, c.str);
                scene_dirty_ = true;
                return true;
            }
            if (c.p1 < 5) {
                const size_t index = c.p1;
                if (c.str == "-") {
                    sprites_[index].visible = false;
                    if (!sprites_[index].expression.empty()) sprites_[index].img = Image{};
                    sprites_[index].expression.clear();
                    sprites_[index].fade = BstSprite::Fade{};
                } else if (!c.str.empty()) {
                    std::string name = c.str == "--" ? sprites_[index].name : c.str;
                    if (!name.empty()) load_bst(int(index), name, int(index) + 4);
                }
            } else {
                // Native raw 2B accepts a mask to dismiss several body layers.
                const unsigned masks[] = {0x10, 0x20, 0x40, 0x80, 0x08};
                for (size_t i=0;i<5;++i) if (c.p1 & masks[i]) {
                    sprites_[i].visible = false;
                    sprites_[i].fade = BstSprite::Fade{};
                }
            }
            scene_dirty_ = true;
            return true;
        }
        // Native Circus ADV32 opcode mapping:
        // 0x3F: Character layer index 0..4 (mapped to slots 4..8 -> sprite index 0..4)
        // 0x40: Cut-in / Effect layer (slot 25 -> sprite index 12 in Arisa32)
        // 0x41: Face/expression sub-layer 0..4
        const bool dc4_effect = is_dc4_or_dc4ph_ &&
            (mes_.version == 0xAAB6 || mes_.version == 0xABB6) &&
            c.opcode() == dc4::Opcode::EFFECT_LAYER;
        int idx = -1;
        if (c.opcode() == dc4::Opcode::CHARACTER_LAYER) {
            if (c.p1 < 5) idx = int(c.p1);
        } else if (c.opcode() == dc4::Opcode::EFFECT_LAYER) {
            idx = dc4_effect ? 12 :
                (effect_sprite_ >= 0 && size_t(effect_sprite_) < sprites_.size()) ? effect_sprite_ : 12;
        } else if (c.opcode() == dc4::Opcode::FACE_LAYER) {
            if (c.ds && c.p1 < 4) idx = int(c.p1) + 4;
            else if (!c.ds && c.p1 < 5) idx = int(c.p1);
        }
        if (idx >= 0 && size_t(idx) < sprites_.size()) {
            if (dc4_effect && c.str == "-n") {
                // Native 0x40 -n sets slot 25's draw flag from p1; it is not a removal.
                sprites_[size_t(idx)].visible = c.p1 != 0;
                pending_sprites_[size_t(idx)] = c.p1 != 0;
                scene_dirty_ = true;
            } else if (c.str == "-" || c.str == "-n") {
                sprites_[size_t(idx)].visible = false;
                sprites_[size_t(idx)].fade = BstSprite::Fade{};
                pending_sprites_[size_t(idx)] = false;
                scene_dirty_ = true;
            } else if (c.str == ".") {
                sprites_[size_t(idx)].visible = true;
                pending_sprites_[size_t(idx)] = true;
                scene_dirty_ = true;
            } else if (c.str == "--") {
                if (!sprites_[size_t(idx)].name.empty()) {
                    sprites_[size_t(idx)].visible = true;
                    pending_sprites_[size_t(idx)] = true;
                } else {
                    sprites_[size_t(idx)].visible = false;
                    pending_sprites_[size_t(idx)] = false;
                }
                scene_dirty_ = true;
            }
        }
        return true;
    }
    if (c.kind == K::Words4 && c.opcode() == dc4::Opcode::SPRITE_TRANSFORM) {
        if (c.classic_dc2()) {
            if (c.raw_op == 0x64) {
                if (c.words[2] < 5) {
                    auto& s = sprites_[c.words[2]];
                    s.cur_x = int16_t(c.words[0]); s.cur_y = int16_t(c.words[1]);
                    s.scale = 1;
                } else if (c.words[2] == 255) {
                    // Native swaps the body image handles and names while
                    // preserving each layer's placement and zoom anchor.
                    auto& a = sprites_[0]; auto& b = sprites_[1];
                    std::swap(a.name, b.name); std::swap(a.image, b.image);
                    std::swap(a.img, b.img); std::swap(a.expression, b.expression);
                    std::swap(a.frame_cx, b.frame_cx); std::swap(a.frame_cy, b.frame_cy);
                    std::swap(a.canvas_w, b.canvas_w); std::swap(a.canvas_h, b.canvas_h);
                    std::swap(a.visible, b.visible);
                }
            } else if (c.words[3] < 5) {
                auto& s = sprites_[c.words[3]];
                s.cur_x = int16_t(c.words[0]); s.cur_y = int16_t(c.words[1]);
            } else if (c.words[3] >= 16 && c.words[3] < 20) {
                auto& s = sprites_[c.words[3]-16];
                s.scale = c.words[0] ? float(c.words[0])/100 : 1;
                s.x = int16_t(c.words[1]); s.y = int16_t(c.words[2]);
            } else if (c.words[3] == 255) {
                if (c.words[0] != 65535) sprites_[0].scale = float(c.words[0])/100;
                if (c.words[1] != 65535) sprites_[1].scale = float(c.words[1])/100;
            }
            scene_dirty_ = true;
            return true;
        }
        set_sprite_transform(c.words[0], c.words[1], c.words[2], c.words[3]);
        return true;
    }
    if (c.kind == K::Words4 && c.opcode() == dc4::Opcode::SPRITE_SLIDE) {
        queue_sprite_slide(c.words[0], c.words[1], c.words[2], c.words[3]);
        return true;
    }
    if (c.kind == K::Words4 && c.opcode() == dc4::Opcode::SPRITE_EFFECT) {
        queue_sprite_effect(c.words[0], c.words[1], c.words[2], c.words[3]);
        return true;
    }
    if (c.kind == K::Words4 && c.opcode() == dc4::Opcode::PLAY_EFFECT) {
        if (!effect_movie_.empty()) {
            pending_movie_ = effect_movie_;
            pending_movie_is_effect_ = true;
            effect_movie_.clear();
            return true;
        }
        if (c.words[3] == 4 && effect_pck_.valid()) {
            start_pck_effect(c.words[0], c.words[1], c.words[2]);
        }
        return true;
    }
    return false;
}

bool SceneRunner::dispatch_camera_command(const dc4::MesCommand& c) {
    using K = dc4::CmdKind;
    if (c.kind == K::Words4 && c.opcode() == dc4::Opcode::CAMERA_DURATION) {
        if (c.ds && !c.dsif && c.raw_op == 0x8A) {
            ds_pending_camera_duration_ = c.words[0];
            return true;
        }
        camera_duration_ = c.words[0];
        return true;
    }
    if (c.kind == K::Words4 && c.opcode() == dc4::Opcode::CAMERA && c.words[0] < 2) {
        apply_camera(c.words[0], c.words[1], c.words[2], c.words[3]);
        return true;
    }
    return false;
}

std::string SceneRunner::expand_dcpc_given_name(std::string text) {
    constexpr std::string_view marker = kDcpcGivenNameMarker;
    size_t at = text.find(marker);
    if (at == std::string::npos) return text;

    auto name = dcpc_given_name();
    std::u16string decoded;
    if (prefers_utf8_text() && decode_utf8(text, &decoded)) {
        const auto wide_name = decode_mes_text(name, true, false);
        name = std::wstring_convert<std::codecvt_utf8_utf16<char16_t>, char16_t>{}.to_bytes(wide_name);
    }
    do {
        text.replace(at, marker.size(), name);
        at = text.find(marker, at + name.size());
    } while (at != std::string::npos);
    return text;
}

std::string SceneRunner::expand_dcpc_speaker(std::string speaker) {
    if (speaker == "n") speaker = kDcpcGivenNameMarker;
    return expand_dcpc_given_name(std::move(speaker));
}

bool SceneRunner::dispatch_text_command(const dc4::MesCommand& c) {
    using K = dc4::CmdKind;
    if (c.kind != K::Text)
        return false;
    if ((c.classic_dc2() || c.dc2dm || c.dc1()) &&
            c.opcode() != dc4::Opcode::SPEAKER && c.opcode() != dc4::Opcode::DIALOGUE)
        return false;
    std::fill(pending_sprites_.begin(), pending_sprites_.end(), false);
    // Modern: 0x6A speaker, 0x6B.. line
    // DC2PC: 0x4B speaker, 0x4C dialogue; 0x4D is a UI caption companion.
    // Other Classic DC2: 0x4A speaker, 0x4B.. line
    // Classic DM: 0x4E speaker, 0x4F dialogue.
    if (c.opcode() == dc4::Opcode::SPEAKER || c.opcode() == dc4::Opcode::LEGACY_SPEAKER ||
        c.opcode() == dc4::Opcode::VOICE_ALT) {
        speaker_ = c.dc1() ? expand_dcpc_speaker(c.str) : dalsegno_text(c.str);
        return true;
    }
    if (c.opcode() == dc4::Opcode::CHAT_TEXT) {
        if (comu_group_)
            comu_message(c.str);
        current_line_.clear();
        speaker_.clear();
        scene_dirty_ = true;
        return true;
    }
    if (c.ds && !c.dsif) flush_dalsegno_camera();
    current_line_ = c.dc1() ? expand_dcpc_given_name(c.str) : dalsegno_text(c.str);
    if (c.ds && !current_line_.empty() && !ds_dialogue_buttons_.empty())
        buttons_ = ds_dialogue_buttons_;
    if (c.dc3() && !current_line_.empty() && !dc3_toolbar_buttons_.empty())
        buttons_ = dc3_toolbar_buttons_;
    if (c.dc2dm && (variable(3, 98) == 1 || variable(3, 98) == 2)) {
        const int index = variable(3, 98) == 1 ? 16 : 18;
        current_line_ = dc2dm_minigame_score_text(current_line_, variable(100, index), variable(100, index + 1));
    }
    schedule_dialogue_actions();
    if (c.classic_dc2() || c.dc1()) dc2pc_present_pending_ = dc2pc_black_ = false;
    return true;
}

bool SceneRunner::advance_to_next_text() {
    if (ds_name_pending_ || !ds_modal_buttons_.empty() || dalsegno_gallery_active()) return false;
    if (reviewing_dialogue() || sidebar_visible_ || scene_end_ || vm_.waiting_for_choice() || !pending_movie_.empty() || waiting_for_time()) return false;
    if (dcpc_title_hold_) finish_script_wait();
    last_error_.clear();
    const bool dc2pc = dc4::mes_uses_classic_dc2(mes_.dialect, mes_.version);
    const bool dcpc = dc4::is_dc1_dialect(mes_.dialect);
    // Record the last presented dialogue even when the interactive host did
    // not request a frame between advances. Pending commands stay off screen.
    if ((dc2pc || (dcpc && !current_line_.empty())) && animation_enabled_) draw(-1);
    if (dcpc) dc2pc_button_wait_ = false;
    script_wait_pending_ = false;
    script_wait_skippable_ = true;
    finish_animations(false);
    if (mes_.dialect == dc4::MesDialect::ClassicDM && mes_.version == 0x9D72)
        snapshot_dc2dm_transition();
    reset_sprite_motion_batch();
    if (!current_line_.empty()) {
        dialogue_batches_ = {}; collecting_dialogue_batch_ = false; dialogue_batch_index_ = 0;
    }
    if (dc2pc || dcpc) dc2pc_present_pending_ = true;
    dc2ty_draw_pending_ = false;
    scene_dirty_ = true;
    std::string prev_speaker = speaker_;
    std::string prev_line = current_line_;
    // Native DC4 0x4352D7 releases slot 31 when accepting the current line.
    if (dc4_message_faces() && !current_line_.empty()) release_dc4_message_face(8);
    speaker_.clear();
    current_line_.clear();
    std::fill(pending_sprites_.begin(), pending_sprites_.end(), false);
    pending_scene_blit_ = false;
    MesCommand c;
    size_t instructions = 0, transfers = 0;
    while (vm_.next(&c)) {
        if (++instructions > 100000) {
            last_error_ = "scene instruction budget exhausted before a dialogue or choice";
            scene_end_ = true;
            return false;
        }
        if (observer_) observer_(c, script_name_);
        c = dc4::mes_engine_command(c);
        if (((c.dcpc && c.raw_op == 0x37) || (c.dc1_fandisk() && c.raw_op == 0x31)) &&
                dc4::save_lower(c.str) == "advmenu" &&
                !dcpc_config_return_.empty() && dcpc_config_active()) {
            return resume_dcpc_config();
        }
        if(c.dc2dm && c.opcode()==dc4::Opcode::CHECKPOINT && !auto_save_path_.empty() && save_load_allowed())
            save_state(auto_save_path_);
        if (dispatch_command(c, transfers)) {
            if (script_wait_pending_ || scene_end_ || !pending_movie_.empty()) {
                flush_dalsegno_camera();
                return false;
            }
            if (!current_line_.empty()) { record_dialogue(); return true; }
            continue;
        }
    }
    flush_dalsegno_camera();
    if (vm_.waiting_for_choice()) {
        speaker_ = prev_speaker;
        current_line_ = prev_line;
        if (dc2pc || dcpc) dc2pc_present_pending_ = dc2pc_black_ = false;
        return false;
    }
    last_error_ = vm_.error();
    if (ds_replay_active_ && last_error_.empty() && vm_.ended()) {
        const std::string replay_end = (is_dalsegno_if_profile_ || is_dc3wy_profile_ || is_dc3dd_profile_)
            ? "sce_end" : "sc_end";
        std::string cur_stem = std::filesystem::path(script_name_).stem().string();
        for (char& ch : cur_stem) ch = char(std::tolower((unsigned char)ch));
        if (cur_stem != replay_end) {
            if (is_dc3_profile_) {
                exit_dc3_replay_with_break();
                return !current_line_.empty();
            }
            if (load_script(data_ + "/MES/" + replay_end + ".mes"))
                return advance_to_next_text();
        }
    }
    if (!last_error_.empty()) printf("VM: %s\n", last_error_.c_str());
    scene_end_ = true;
    return false;
}

// Walks a UI script and collects its chips. Flow control is ignored: the
// widget definitions are laid out linearly in win_size.mes / main.mes. Only
// the bottom-bar widgets are kept — the right-hand drawer's chips are
// preloaded by the script but stay hidden until the player opens it.
// Reads a script's 0x3D sheet registrations. The engine registers each at
// index slot + 37 (MesVM case 61), which is what 0x77 then refers to.
bool SceneRunner::load_sheets(const std::string& mes_path) {
    dc4::MesFile ui;
    std::string err;
    if (!ui.load_file(mes_path, &err)) {
        printf("ui: %s\n", err.c_str());
        return false;
    }
    if (!dc4::dalsegno_script_matches(dalsegno_game_version_, ui.version)) return false;
    if (!dc4::dc3_script_matches(dc3_game_version_, ui.version)) return false;
    dc4::MesStream stream(ui);
    dc4::MesCommand c;
    int n = 0;
    while (stream.next(&c)) {
        if (c.dcpc && (c.op == 0x25 || c.op == 0x26)) {
            const int slot = c.p1;
            if (!stream.next(&c) || c.op != 0x46) return false;
            load_dcpc_sheet(slot, c.str);
            ++n;
            continue;
        }
        if (c.dc1_fandisk() && c.op == (c.dcas ? 0x2A : 0x2D)) {
            load_sheet(c.p1 + 11, c.str);
            if (c.p1 == 0) {
                const auto image = sheets_.find(11);
                if (image != sheets_.end()) sheets_[37] = image->second;
            }
            ++n;
            continue;
        }
        c = dc4::mes_engine_command(c);
        if (c.dc2dm && c.raw_op == 0x6C) dispatch_dc2dm_message_face(c);
        if (is_dc4_or_dc4ph_ && (ui.version == 0xAAB6 || ui.version == 0xABB6) && c.op == 0x8D)
            dispatch_dc4_message_face(c);
        if (c.kind == dc4::CmdKind::ParamStr && c.opcode() == dc4::Opcode::LOAD_SHEET) {
            Image img;
            std::string lower = c.str;
            for (char& ch : lower) ch = char(std::tolower((unsigned char)ch));
            if (load_grp_crx(lower + ".crx", &img, &err)) {
                const int base = c.dc3pp ? 21 : c.dc3wy ? 28 : c.dc3dd ? 36 : c.dsif ? 29 : c.ds ? 26 : c.dc2dm ? 21 : 37;
                sheets_[c.p1 + base] = std::move(img);
                ++n;
            } else if (debug_) {
                printf("  sheet %d: %s (%s)\n", c.p1 + 37, c.str.c_str(),
                       err.c_str());
            }
        }
    }
    printf("ui: %d sheets registered\n", n);
    return true;
}

void SceneRunner::load_dc2pc_sidebar() {
    sidebar_visible_ = false;
    sidebar_replay_ = !save_load_allowed();
    sidebar_buttons_.clear();
    sidebar_background_ = UiChip{};
    dc4::MesFile menu;
    std::string error;
    if (!menu.load_file(resolve_asset(data_ + "/MES/advmenu.mes"), &error)) return;
    Image sheet;
    const int sheet_id = dc2dm_ui_ ? 22 : 38;
    const bool dcws_menu = menu.dialect == dc4::MesDialect::DCWS;
    const bool dc1_fd_menu = dc4::is_dc1_fandisk_dialect(menu.dialect);
    const char* asset = dcws_menu ? "system/advoptchip.crx"
        : dcpc_ui_ ? "system/advchip.crx"
        : dc2dm_ui_ ? "system/advmenu_chip.crx" : "system/quickoption_chip00.crx";
    if (!load_grp_crx(asset, &sheet, &error)) return;
    sheets_[sheet_id] = std::move(sheet);
    dc4::MesStream stream(menu);
    dc4::MesCommand c;
    UiChip pending;
    bool button_chip = false;
    int control = -1;
    const std::map<std::string, std::string> actions = {
        {"screenChange", ":sidebarwin"}, {"save", ":ds"}, {"load", ":dl"},
        {"config", dc2dm_ui_ ? ":aaconfig" : ":option"}, {"win_size", ":sidebarwin"},
        {"window", ":sidebarwin"},
        {"title", ":aatitle"}, {"return", ":sidebarclose"}};
    bool found_layout = dcpc_ui_ || dc2dm_ui_ || !sidebar_replay_;
    while (stream.next(&c)) {
        c = dc4::mes_engine_command(c);
        if (!found_layout) {
            if (c.opcode() == dc4::Opcode::LABEL && c.str == "kaiso_menu") found_layout = true;
            continue;
        }
        if (c.opcode() == dc4::Opcode::ENTRY && !sidebar_buttons_.empty()) break;
        if (((dc2dm_ui_ && c.opcode() == dc4::Opcode::WAIT_INPUT) ||
             (dcpc_ui_ && c.raw_op == 0x0A)) && !sidebar_buttons_.empty()) break;
        if (c.opcode() == dc4::Opcode::CONTROL) {
            UiButton button;
            const double scale = dc2dm_ui_ ? 1.25 : 1.2;
            const int offset = dc2dm_ui_ ? 0 : 160;
            button.x = offset + int(std::lround(c.words[0] * scale));
            button.y = int(std::lround(c.words[1] * scale));
            button.w = int(std::lround(c.words[2] * scale)) + offset - button.x;
            button.h = int(std::lround(c.words[3] * scale)) - button.y;
            sidebar_buttons_.push_back(button);
            control = int(sidebar_buttons_.size()) - 1;
        } else if (c.opcode() == dc4::Opcode::JUMP && control >= 0) {
            const auto action = actions.find(c.str);
            if (action != actions.end()) sidebar_buttons_[size_t(control)].action = action->second;
        } else if (c.opcode() == dc4::Opcode::CHIP_POSITION || c.opcode() == dc4::Opcode::BUTTON_POSITION) {
            pending = UiChip{int16_t(c.words[0]), int16_t(c.words[1]),
                             c.words[2], c.words[3], 0, 0, sheet_id, true};
            button_chip = c.opcode() == dc4::Opcode::BUTTON_POSITION;
        } else if (c.opcode() == dc4::Opcode::CHIP && pending.valid) {
            pending.w = c.words[0]; pending.h = c.words[1];
            if (control < 0 && dcpc_ui_) {
                if ((c.words[2] == 1 || c.words[2] == 6) && pending.dst_x == 496 && pending.dst_y == 0)
                    sidebar_background_ = pending;
            } else if (control < 0) sidebar_background_ = pending;
            else if ((!dc2dm_ui_ && !dc1_fd_menu) || button_chip) {
                const int state = c.words[3] == 99 ? 0 : int(c.words[3]);
                if (state >= 0 && state < 3) sidebar_buttons_[size_t(control)].state[state] = pending;
            }
            pending.valid = false;
        }
    }
    // The authored fullscreen conditional defines WIN/FULL twice at the same
    // position. Keep one interactive row, with the windowed default artwork.
    for (size_t i = 0; i < sidebar_buttons_.size(); ++i)
        for (size_t j = i + 1; j < sidebar_buttons_.size();)
            if (sidebar_buttons_[i].action == sidebar_buttons_[j].action) {
                sidebar_buttons_[i] = sidebar_buttons_[j];
                sidebar_buttons_.erase(sidebar_buttons_.begin() + j);
            } else ++j;
    sidebar_buttons_.erase(std::remove_if(sidebar_buttons_.begin(), sidebar_buttons_.end(),
        [&](const UiButton& button) {
            return button.action.empty() || (dcws_menu && sidebar_replay_ && button.action == ":ds");
        }), sidebar_buttons_.end());
    // Keep the authored 800x600 coordinates. blit_chip already adds the
    // centred viewport origin; a second gutter offset clips the row labels.
}

// Walks a UI script and collects its chips. Flow control is ignored: the
// widget definitions are laid out linearly in win_size.mes / main.mes. Only
// the bottom-bar widgets are kept — the right-hand drawer's chips are
// preloaded by the script but stay hidden until the player opens it.
void SceneRunner::load_dc2pc_choices(dc4::MesStream& stream) {
    dc2pc_choices_.clear();
    dc4::MesCommand c;
    UiChip pending;
    ChoiceUi candidate;
    bool in_row = false;
    while (stream.next(&c)) {
        const uint8_t raw_opcode = c.op;
        c = dc4::mes_engine_command(c);
        if ((c.opcode() == dc4::Opcode::END_CONTROL ||
             (c.dc1() && c.opcode() == dc4::Opcode::CLEAR_LAYOUT)) && !dc2pc_choices_.empty()) break;
        if (c.opcode() == dc4::Opcode::CONTROL) {
            candidate = ChoiceUi{};
            const double scale = dc2dm_ui_ ? 1.25 : 1.2;
            const int offset = dc2dm_ui_ ? 0 : 160;
            candidate.button.x = offset + int(std::lround(c.words[0] * scale));
            candidate.button.y = int(std::lround(c.words[1] * scale));
            candidate.button.w = offset + int(std::lround(c.words[2] * scale)) - candidate.button.x;
            candidate.button.h = int(std::lround(c.words[3] * scale)) - candidate.button.y;
            in_row = false;
        } else if (c.opcode() == dc4::Opcode::JUMP) {
            if (c.str.size() == 2 && c.str[0] == ':' && c.str[1] >= '1' && c.str[1] <= (dc2dm_ui_ ? '5' : '3')) {
                candidate.button.action = c.str;
                dc2pc_choices_.push_back(candidate);
                in_row = true;
            }
        } else if (in_row && c.opcode() == dc4::Opcode::BUTTON_POSITION) {
            pending = UiChip{int16_t(c.words[0]), int16_t(c.words[1]),
                             c.words[2], c.words[3], 0, 0, dc2dm_ui_ ? 21 : 37, true};
        } else if (in_row && c.opcode() == dc4::Opcode::CHIP && pending.valid) {
            pending.w = c.words[0]; pending.h = c.words[1];
            const int state = c.words[3] == 99 ? 0 : int(c.words[3]);
            if (state >= 0 && state < 3) dc2pc_choices_.back().state[state].push_back(pending);
            pending.valid = false;
        } else if (in_row && ((!dc2dm_ui_ && raw_opcode == 0x51 && c.words[3] == (c.dcpc ? 99 : 9)) ||
                   ((dc2dm_ui_ || c.dc1_fandisk()) && c.opcode() == dc4::Opcode::CONTROL_CAPTION && c.words[3] == 99))) {
            // Raw 0x51 positions the caption. 0x44's following 0x4D supplies
            // its text at runtime, independently of the message window.
            dc2pc_choices_.back().text_x = c.words[0];
            dc2pc_choices_.back().text_y = c.words[1];
        }
    }
}

void SceneRunner::load_classic_dialogue_buttons(dc4::MesStream& stream) {
    dc4::MesCommand c;
    UiChip pending;
    open_button_ = UiButton{};
    while (stream.next(&c)) {
        c = dc4::mes_engine_command(c);
        if (c.opcode() == dc4::Opcode::END_CONTROL ||
            (c.dc1() && c.opcode() == dc4::Opcode::CLEAR_LAYOUT)) {
            if (!buttons_.empty()) break;
            continue;
        }
        if (c.opcode() == dc4::Opcode::LOAD_SHEET && c.kind == dc4::CmdKind::ParamStr) {
            Image sheet;
            if (load_grp_crx(c.str + ".crx", &sheet, nullptr)) {
                if (c.dc1_fandisk()) sheets_[c.p1 + 11] = sheet;
                if (c.p1 == 0) sheets_[37] = std::move(sheet);
            }
        } else if (c.opcode() == dc4::Opcode::CONTROL && c.kind == dc4::CmdKind::Words4) {
            UiButton button;
            button.x = 160 + int(std::lround(c.words[0] * 1.2));
            button.y = int(std::lround(c.words[1] * 1.2));
            button.w = 160 + int(std::lround(c.words[2] * 1.2)) - button.x;
            button.h = int(std::lround(c.words[3] * 1.2)) - button.y;
            buttons_.push_back(button);
        } else if (c.opcode() == dc4::Opcode::JUMP && c.kind == dc4::CmdKind::Str && !buttons_.empty()) {
            buttons_.back().action = c.str;
        } else if (c.opcode() == dc4::Opcode::BUTTON_POSITION) {
            pending = UiChip{int16_t(c.words[0]), int16_t(c.words[1]),
                             c.words[2], c.words[3], 0, 0, 37, true};
        } else if (c.opcode() == dc4::Opcode::CHIP && pending.valid && !buttons_.empty()) {
            const int state = c.words[3] == 99 ? 0 : int(c.words[3]);
            pending.w = c.words[0]; pending.h = c.words[1];
            // A second chip may be a hover caption outside the hit rectangle.
            if (state >= 0 && state < 3 && !buttons_.back().state[state].valid)
                buttons_.back().state[state] = pending;
            pending.valid = false;
        }
    }
}

bool SceneRunner::load_ui_script(const std::string& mes_path) {
    dc4::MesFile ui;
    std::string err;
    if (!ui.load_file(mes_path, &err)) {
        printf("ui: %s\n", err.c_str());
        return false;
    }
    if (!dc4::dalsegno_script_matches(dalsegno_game_version_, ui.version)) return false;
    if (!dc4::dc3_script_matches(dc3_game_version_, ui.version)) return false;
    dc4::MesStream stream(ui);
    dc4::MesCommand c;
    UiChip pending;
    bool from_widget = false;   // 0x73 belongs to a widget, 0x7A draws outright
    bool saw_rect = false;
    int ds_control_group = 0;
    static_chips_.clear();
    buttons_.clear();
    dc2pc_choices_.clear();
    dc1_confirm_controls_.clear();
    dc2dm_toolbar_.clear();
    dcpc_ui_ = dc4::is_dc1_dialect(ui.dialect);
    dc2pc_ui_ = dc4::mes_uses_classic_dc2(ui.dialect, ui.version);
    dc2dm_ui_ = ui.dialect == dc4::MesDialect::ClassicDM;
    dc2dm_toolbar_count_ = 0;
    ui_bar_top_ = dc2pc_ui_ ? 458 : dc2dm_ui_ ? 520 : 690;
    layout_ = MesWinLayout{};
    set_latin_mode(latin_mode_);
    if (dcpc_ui_) {
        const bool compact_window = ui.dialect == dc4::MesDialect::DCWS || ui.dialect == dc4::MesDialect::DCAS;
        ui_bar_top_ = 528;
        layout_.bg_x = 16;
        layout_.bg_y = compact_window ? 384 : 376;
        layout_.bg_w = 760;
        layout_.bg_h = compact_window ? 216 : 224;
        layout_.bg_src_y = 0;
        layout_.text_x = 56;
        layout_.text_w = 636;
        layout_.text_baseline = 465;
        layout_.font_size = 28;
        layout_.line_spacing = 39;
        layout_.max_lines = 4;
        layout_.name_x = 148;
        layout_.name_baseline = 415;
        layout_.name_font = 28;
        static_chips_.push_back(UiChip{696, 440, 0, compact_window ? 216 : 224, 96, 160, 37, true});
        load_classic_dialogue_buttons(stream);
        load_dc2pc_choices(stream);
        load_sheets(mes_path);
        dc4::MesStream confirm_stream(ui);
        load_dc1_confirm_controls(confirm_stream);
        load_dc2pc_sidebar();
        return true;
    }
    if (dc4::is_dc3_version(ui.version)) {
        const int meswin_sheet = dc3_meswin_sheet();
        const bool pp = dc4::is_dc3pp_version(ui.version);
        if (pp) {
            layout_.bg_x = 0; layout_.bg_y = 416;
            layout_.bg_w = 952; layout_.bg_h = 156;
            layout_.bg_src_x = 0; layout_.bg_src_y = 156;
            layout_.text_x = 312; layout_.text_w = 600;
            layout_.text_baseline = 478;
            layout_.name_x = 264; layout_.name_baseline = 446;
            ui_bar_top_ = 510;
            layout_.gear_x = 48; layout_.gear_y = 628;
            static_chips_.push_back(UiChip{616, 416, 632, 632, 328, 36, meswin_sheet, true});
        } else {
            layout_.bg_x = 64; layout_.bg_y = 404;
            layout_.bg_w = 899; layout_.bg_h = 159;
            layout_.bg_src_x = 0; layout_.bg_src_y = 447;
            layout_.text_x = 312; layout_.text_w = 600;
            layout_.text_baseline = 470;
            layout_.name_x = 264; layout_.name_baseline = 438;
            ui_bar_top_ = 480;
            layout_.gear_x = 902; layout_.gear_y = 447;
        }
        layout_.name_font = dialogue_font_size_;
        layout_.font_size = dialogue_font_size_;
        layout_.line_spacing = dialogue_font_size_ + (latin_mode_ ? 6 : 8);
        layout_.max_lines = 4;
        layout_.gear_w = layout_.gear_h = 24;
        open_button_ = UiButton{};
        dc3_toolbar_buttons_.clear();
        int group = 0;
        while (stream.next(&c)) {
            c = dc4::mes_engine_command(c);
            if (c.opcode() == dc4::Opcode::LOAD_SHEET && c.kind == dc4::CmdKind::ParamStr) {
                load_sheet(c.p1 + meswin_sheet, c.str);
            } else if (c.raw_op == 0x04 && c.kind == dc4::CmdKind::Param2) {
                group = c.p1;
                if (group > 2) break;
            } else if (group == 1 || group == 2) {
                if (c.opcode() == dc4::Opcode::END_CONTROL) {
                    if (group == 1 && !buttons_.empty() && buttons_.front().action == ":n") {
                        open_button_ = buttons_.front();
                        buttons_.clear();
                    } else if (group == 2 && !buttons_.empty()) {
                        dc3_toolbar_buttons_ = buttons_;
                        break;
                    }
                } else if (c.opcode() == dc4::Opcode::CONTROL && c.kind == dc4::CmdKind::Words4) {
                    UiButton button;
                    button.x = int(std::lround(int16_t(c.words[0]) * 1.25));
                    button.y = int(std::lround(int16_t(c.words[1]) * 1.25));
                    button.w = int(std::lround(int16_t(c.words[2]) * 1.25)) - button.x;
                    button.h = int(std::lround(int16_t(c.words[3]) * 1.25)) - button.y;
                    buttons_.push_back(button);
                } else if (c.opcode() == dc4::Opcode::JUMP && c.kind == dc4::CmdKind::Str && !buttons_.empty()) {
                    buttons_.back().action = c.str;
                } else if (c.opcode() == dc4::Opcode::BUTTON_POSITION || c.opcode() == dc4::Opcode::CHIP_POSITION) {
                    from_widget = (c.opcode() == dc4::Opcode::BUTTON_POSITION);
                    pending = UiChip{int16_t(c.words[0]), int16_t(c.words[1]),
                                     c.words[2], c.words[3], 0, 0, meswin_sheet, true};
                } else if (c.opcode() == dc4::Opcode::CHIP && pending.valid) {
                    pending.w = c.words[0]; pending.h = c.words[1]; pending.sheet = c.words[2];
                    const int state = c.words[3] == 99 ? 0 : int(c.words[3]);
                    if (from_widget && !buttons_.empty() && state >= 0 && state < 3) {
                        auto& button = buttons_.back();
                        const int px = int(std::lround(pending.dst_x * 1.25));
                        const int py = int(std::lround(pending.dst_y * 1.25));
                        const bool inside = px >= button.x - 4 && px < button.x + button.w + 4 &&
                            py >= button.y - 4 && py < button.y + button.h + 4;
                        if (inside) button.state[state] = pending;
                        if (pp && (inside || (state > 0 && pending.w == 328 && pending.h == 80))) {
                            button.layers[state].push_back(pending);
                        }
                    } else if (!from_widget && group == 2) {
                        static_chips_.push_back(pending);
                    }
                    pending.valid = false;
                }
            }
        }
        return true;
    }
    if (dc4::is_dalsegno_version(ui.version)) {
        layout_.bg_x = 0;
        layout_.bg_y = 567;
        layout_.bg_w = 1280;
        layout_.bg_h = 153;
        layout_.bg_src_x = 0;
        layout_.bg_src_y = 0;
        layout_.text_x = 390;
        layout_.text_w = 800;
        layout_.text_baseline = 656;
        layout_.name_x = 300;
        layout_.name_baseline = 597;
        layout_.name_font = 20;
        layout_.font_size = 22;
        layout_.line_spacing = 32;
        layout_.max_lines = 3;
        layout_.gear_x = 282; layout_.gear_y = 279;
        layout_.gear_w = 21; layout_.gear_h = 19;
        ui_bar_top_ = 540;
    }
    if (dc2dm_ui_) {
        layout_.bg_x = 0; layout_.bg_y = 416;
        layout_.bg_w = 952; layout_.bg_h = 155;
        layout_.bg_src_x = 0; layout_.bg_src_y = 156;
        layout_.text_x = 312;
        layout_.name_x = 264; layout_.name_baseline = 442;
        layout_.name_font = 22;
        layout_.max_lines = 4;
        layout_.gear_x = 72; layout_.gear_y = 628;
        layout_.gear_w = layout_.gear_h = 24;
        open_button_ = UiButton{};
        while (stream.next(&c)) {
            c = dc4::mes_engine_command(c);
            if (c.opcode() == dc4::Opcode::END_CONTROL && !buttons_.empty()) {
                if (buttons_.size() == 1 && buttons_.front().action == ":n") {
                    open_button_ = buttons_.front();
                    buttons_.clear();
                    dc2dm_toolbar_.clear();
                    continue;
                }
                break;
            }
            if (c.opcode() == dc4::Opcode::LOAD_SHEET && c.kind == dc4::CmdKind::ParamStr) {
                load_sheet(c.p1 + 21, c.str);
            } else if (c.opcode() == dc4::Opcode::CONTROL && c.kind == dc4::CmdKind::Words4) {
                UiButton button;
                button.x = int(std::lround(int16_t(c.words[0]) * 1.25));
                button.y = int(std::lround(int16_t(c.words[1]) * 1.25));
                button.w = int(std::lround(int16_t(c.words[2]) * 1.25)) - button.x;
                button.h = int(std::lround(int16_t(c.words[3]) * 1.25)) - button.y;
                buttons_.push_back(button);
                dc2dm_toolbar_.emplace_back();
            } else if (c.opcode() == dc4::Opcode::JUMP && c.kind == dc4::CmdKind::Str && !buttons_.empty()) {
                buttons_.back().action = c.str;
            } else if (c.opcode() == dc4::Opcode::BUTTON_POSITION) {
                pending = UiChip{int16_t(c.words[0]), int16_t(c.words[1]),
                                 c.words[2], c.words[3], 0, 0, 21, true};
            } else if (c.opcode() == dc4::Opcode::CHIP && pending.valid && !buttons_.empty()) {
                const int state = c.words[3] == 99 ? 0 : int(c.words[3]);
                pending.w = c.words[0]; pending.h = c.words[1]; pending.sheet = c.words[2];
                if (state >= 0 && state < 3) dc2dm_toolbar_.back().state[state].push_back(pending);
                auto& button = buttons_.back();
                const int x = int(std::lround(pending.dst_x * 1.25));
                const int y = int(std::lround(pending.dst_y * 1.25));
                if (state >= 0 && state < 3 && x >= button.x && x < button.x + button.w &&
                    y >= button.y && y < button.y + button.h)
                    button.state[state] = pending;
                pending.valid = false;
            }
        }
        dc2dm_toolbar_count_ = buttons_.size();
        load_dc2pc_choices(stream);
        load_dc2pc_sidebar();
        return true;
    }
    if (dc2pc_ui_) {
        // start.mes first control group is the right-hand dialogue toolbar.
        // Later groups define a second window style, confirmations and choices.
        // The flowers cross the nameplate/body boundary. Keep the complete
        // frame for narration too; only the speaker text is conditional.
        layout_.bg_x = 5; layout_.bg_y = 382;
        layout_.bg_w = 736; layout_.bg_h = 208;
        layout_.bg_src_x = 0; layout_.bg_src_y = 0;
        layout_.text_x = 44;
        layout_.name_x = 137; layout_.name_baseline = 408;
        layout_.max_lines = 4;
        layout_.gear_w = layout_.gear_h = 0;
        load_classic_dialogue_buttons(stream);
        printf("ui: %s dialogue toolbar: %zu buttons\n", dc4::mes_opcode_profile(ui.dialect, ui.version).name, buttons_.size());
        load_dc2pc_choices(stream);
        load_dc2pc_sidebar();
        return true;
    }
    while (stream.next(&c)) {
        c = dc4::mes_engine_command(c);
        using K = dc4::CmdKind;
        if (c.ds && c.raw_op == 0x7F && c.kind == K::Words4) {
            ds_face_x_ = int16_t(c.words[0]);
            ds_face_y_ = int16_t(c.words[1]);
            continue;
        }
        if (c.ds && c.raw_op == 0x04 && c.kind == K::Param2)
            ds_control_group = c.p1;
        if (c.kind == K::ParamStr && (c.opcode() == dc4::Opcode::LOAD_SHEET ||
                                      c.opcode() == dc4::Opcode::LEGACY_LOAD_SHEET ||
                                      c.opcode() == dc4::Opcode::LEGACY_LOAD_SLOT ||
                                      c.opcode() == dc4::Opcode::TRANSFER_WITH_PARAM)) {
            Image img;
            std::string lower = c.str;
            for (char& ch : lower)
                ch = char(std::tolower((unsigned char)ch));
            if (load_grp_crx(lower + ".crx", &img, &err))
                sheets_[c.p1 + (c.dsif ? 29 : c.ds ? 26 : 37)] = std::move(img);
            continue;
        }
        if (c.kind == K::Words4 &&
            (c.opcode() == dc4::Opcode::CONTROL || c.opcode() == dc4::Opcode::JUMP)) {
            // Hit rect: only widgets in the bottom bar band are always on.
            const int min_y = dc4::is_dalsegno_version(ui.version) ? 540 : 690;
            saw_rect = int16_t(c.words[1]) >= min_y && int16_t(c.words[1]) < kScreenH;
            if (saw_rect) {
                UiButton b;
                b.x = c.words[0];
                b.y = c.words[1];
                b.w = c.words[2] - c.words[0];
                b.h = c.words[3] - c.words[1];
                buttons_.push_back(b);
            }
            pending = UiChip();
            continue;
        }
        if (c.kind == K::Str &&
            (c.opcode() == dc4::Opcode::JUMP || c.opcode() == dc4::Opcode::LOAD_SHEET ||
             c.opcode() == dc4::Opcode::LEGACY_JUMP ||
             c.opcode() == dc4::Opcode::LEGACY_BUTTON_TARGET ||
             c.opcode() == dc4::Opcode::INPUT_SKIP_TARGET)) {
            if (saw_rect && !buttons_.empty() && buttons_.back().action.empty())
                buttons_.back().action = c.str;
            continue;
        }
        if (c.kind == K::Words4 && (c.opcode() == dc4::Opcode::BUTTON_POSITION ||
                                    c.opcode() == dc4::Opcode::CHIP_POSITION ||
                                    c.opcode() == dc4::Opcode::LEGACY_CHIP_POSITION_ALT ||
                                    c.opcode() == dc4::Opcode::LEGACY_CHIP_POSITION)) {
            pending = UiChip{
                int16_t(c.words[0]), int16_t(c.words[1]), c.words[2], c.words[3], 0, 0, 0, true};
            from_widget = (c.opcode() == dc4::Opcode::BUTTON_POSITION ||
                           c.opcode() == dc4::Opcode::LEGACY_CHIP_POSITION_ALT ||
                           c.opcode() == dc4::Opcode::LEGACY_CHIP_POSITION);
            continue;
        }
        if (c.kind == K::Words4 &&
            (c.opcode() == dc4::Opcode::CHIP || c.opcode() == dc4::Opcode::LEGACY_CHIP ||
             c.opcode() == dc4::Opcode::MOVIE) &&
            pending.valid) {
            pending.w = c.words[0];
            pending.h = c.words[1];
            pending.sheet = c.words[2];
            int state = c.words[3] == 99 ? 0 : c.words[3] == 1 ? 1 : c.words[3] == 2 ? 2 : -1;
            const int min_y = dc4::is_dalsegno_version(ui.version) ? 540 : 690;
            if ((pending.dst_y >= min_y || (c.ds && from_widget && saw_rect && pending.dst_y >= 510)) && pending.dst_y < kScreenH) {
                if (from_widget && state >= 0) {
                    if (!buttons_.empty()) {
                        buttons_.back().state[state] = pending;
                        if (dc4::is_dalsegno_version(ui.version))
                            buttons_.back().layers[state].push_back(pending);
                    }
                } else {
                    // Group 2 is the expanded toolbar; other groups draw dialogs and nameplates.
                    if (!c.ds || ds_control_group == 2)
                        static_chips_.push_back(pending);
                }
            }
            pending.valid = false;
        }
    }
    // Conditional branches contain repeated definitions of disabled buttons.
    // In win_size.mes, the first :n button is the "Open" button (shown when taskbar is collapsed),
    // and the second :n button is the "Close" button on the taskbar.
    open_button_ = UiButton();
    std::vector<UiButton> unique;
    for (const auto& button : buttons_) {
        if (button.action.empty())
            continue;
        if (button.action == ":n" && open_button_.action.empty()) {
            open_button_ = button;
            if (open_button_.w < 47)
                open_button_.w = 47;
            if (open_button_.h < 25)
                open_button_.h = 25;
            continue;
        }
        auto old = std::find_if(unique.begin(), unique.end(), [&](const UiButton& b) { return b.action == button.action; });
        if (old == unique.end()) unique.push_back(button);
        else *old = button;
    }
    buttons_ = std::move(unique);
    if (dc4::is_dalsegno_version(ui.version)) ds_dialogue_buttons_ = buttons_;
    if (open_button_.action.empty()) {
        open_button_.x = 1233;
        open_button_.y = 695;
        open_button_.w = 47;
        open_button_.h = 25;
        open_button_.action = ":n";
        open_button_.state[0] = UiChip{1233, 695, 1186, 367, 47, 25, 37, true};
        open_button_.state[1] = UiChip{1233, 695, 1233, 367, 47, 25, 37, true};
        open_button_.state[2] = UiChip{1233, 695, 1233, 367, 47, 25, 37, true};
    }
    printf("ui: %zu buttons, %zu static chips, %zu sheets\n", buttons_.size(),
           static_chips_.size(), sheets_.size());
    return true;
}

bool SceneRunner::show_message_window(const std::string& path) {
    std::string err;
    if (load_grp_crx(path, &meswin_, &err)) {
        if (sheets_.find(37) == sheets_.end()) sheets_[37] = meswin_;
        return true;
    }
    for (const char* alt : {"SYSTEM/Messwin.CRX", "SYSTEM/Wintype.CRX", "SYSTEM/meswin.crx", "SYSTEM/messwin.crx"}) {
        if (load_grp_crx(alt, &meswin_, &err)) {
            if (sheets_.find(37) == sheets_.end()) sheets_[37] = meswin_;
            return true;
        }
    }
    printf("meswin: %s\n", err.c_str());
    return false;
}

bool SceneRunner::load_layer(int layer, const std::string& path) {
    if (path.empty()) return false;
    std::string lower = path;
    for (char& c : lower) c = char(std::tolower((unsigned char)c));
    if (lower.size() <= 4 || lower.compare(lower.size() - 4, 4, ".crx") != 0) lower += ".crx";
    Image img;
    std::string err;
    if (!load_grp_crx(lower, &img, &err)) {
        dc4::diag_trail_log("load_layer FAIL layer=%d path=%s err=%s", layer, path.c_str(), err.c_str());
        if (debug_) printf("  bg: %s (%s)\n", path.c_str(), err.c_str());
        return false;
    }
    img.name = path;
    if (dc4::is_dalsegno_version(mes_.version)) {
        img.native_placement = true;
        if (layer == 1) {
            ds_screen_black_ = false;
            const auto existing = layers_.find(1);
            const bool keep_camera = preserve_scene_ && existing != layers_.end() &&
                existing->second.native_placement &&
                existing->second.w == img.w && existing->second.h == img.h;
            if (keep_camera) {
                img.native_x = existing->second.native_x;
                img.native_y = existing->second.native_y;
                img.native_scale = existing->second.native_scale;
            } else {
                std::replace(lower.begin(), lower.end(), '\\', '/');
                img.native_x = float((1280 - img.w) / 2);
                img.native_y = lower == "bg/bg062b" ? 0.f : float((720 - img.h) / 2);
                img.native_scale = 1;
                for (int slot = 16; slot <= 18; ++slot) layers_.erase(slot);
                ds_background_motion_.clear();
            }
        } else {
            img.native_scale = 1;
        }
    } else if (layer == 1 && (is_dc3wy_profile_ || is_dc3dd_profile_)) {
        ds_screen_black_ = false;
    }
    layers_[layer] = std::move(img);
    dc4::diag_trail_log("load_layer OK layer=%d path=%s size=%dx%d native=%d alpha=%d layers=%zu",
                        layer, path.c_str(), layers_[layer].w, layers_[layer].h,
                        int(layers_[layer].native_placement), layers_[layer].native_alpha, layers_.size());
    return true;
}

void SceneRunner::load_slot(int slot, const std::string& raw) {
    const int petal_slot = is_dalsegno_if_profile_ ? 18 : 17;
    const int mask_slot = is_dc3pp_profile_ ? 12 : is_dc3wy_profile_ ? 16 : is_dc3dd_profile_ ? 21 : is_dalsegno_if_profile_ ? 17 : 16;
    if (is_dalsegno_profile_ && slot == petal_slot && raw != "--") {
        std::string path = dc4::save_lower(raw);
        std::replace(path.begin(), path.end(), '\\', '/');
        if (path == "system/effchangescreen" || path == "system/effchangescreen.crx") {
            if (!ds_petals_.alpha.empty()) return;
            sheets_.erase(slot);
            Image image;
            if (load_grp_crx(raw, &image, nullptr) && ds_petals_.load(image)) ds_petals_.name = raw;
            return;
        }
        ds_petals_ = {};
        screen_effect_.clear();
    }
    if ((is_dalsegno_profile_ || is_dc3_profile_) && slot == mask_slot && raw != "--") {
        mask_ = {};
        const auto dir = dc4::save_lower(raw.substr(0, 4));
        if (dir == "msk\\" || dir == "msk/") {
            sheets_.erase(slot);
            if (load_grp_crx(raw, &mask_, nullptr)) mask_.name = raw;
            return;
        }
    }
    if (raw.empty()) return;
    if (dc4_message_faces() && (slot == 31 || slot == 32)) {
        const int index = slot - 23;
        if (raw == "-") release_dc4_message_face(index);
        else {
            const std::string name = raw == "--" ? sprites_[index].name : raw;
            if (name.empty()) return;
            load_bst(index, name, slot);
            auto& face = sprites_[index];
            face.x = 0;
            face.y = slot == 31 ? 225 - (face.canvas_h > 0 ? face.canvas_h : face.img.h) : sprites_[8].y;
            if (slot == 32) {
                face.cur_x = sprites_[8].cur_x;
                face.cur_y = sprites_[8].cur_y;
            }
        }
        return;
    }
    const bool dc2dm = mes_.dialect == dc4::MesDialect::ClassicDM;
    const bool dsif = dc4::is_dalsegno_if_version(mes_.version);
    const bool ds = dc4::is_dalsegno_version(mes_.version);
    const bool dc3pp = dc4::is_dc3pp_version(mes_.version);
    const bool dc3wy = dc4::is_dc3wy_version(mes_.version);
    const bool dc3dd = dc4::is_dc3dd_version(mes_.version);
    const bool dc3 = dc3pp || dc3wy || dc3dd;
    if ((dc2dm || dc3pp) && slot == 0) return;
    if ((dc2dm || dc3pp) && (slot == 18 || slot == 19)) {
        if (raw != "-") {
            load_bst(slot - 10, raw, slot);
            if (dc3pp && sprites_[8].cur_x == 0 && sprites_[8].cur_y == 0) {
                sprites_[8].cur_y = sprites_[9].cur_y = 320;
            }
        }
        return;
    }
    bool is_dash = raw.size() >= 2 && raw[0] == '-' && raw[1] == '-';
    int idx = -1;
    if (dc3pp) {
        if (slot >= 2 && slot <= 9) idx = slot - 2;
    } else if (dc3wy) {
        if (slot >= 2 && slot <= 5) idx = slot - 2;
        else if (slot == 25) idx = 13;
    } else if (dc3dd) {
        if (slot >= 4 && slot <= 9) idx = slot - 4;
        else if (slot == 30) idx = 13;
    } else if (dsif) {
        if (slot >= 3 && slot <= 10) idx = slot - 3;
        else if (slot == 20) idx = 12;
        else if (slot == 26) idx = 13;
    } else if (dc2dm || ds) {
        if (slot >= 2 && slot <= 9) idx = slot - 2;
        else if (ds && slot == 19) idx = 12;
        else if (ds && slot == 23) idx = 13;
    } else {
        if (slot >= 4 && slot <= 8) idx = slot - 4;
        else if (slot >= 25 && slot <= 27) idx = 12 + (slot - 25);
    }
    // Slots 19-23 are preload scratch in the native sheet-handle table: a BST
    // registered there is not bound to a character layer until a text blink
    // tag swaps it into the character's current slot, so it never renders as
    // a sprite of its own.
    const bool preload = (!dc2dm && !ds && !dc3 && slot >= 19 && slot <= 23) ||
        (dc3wy && (slot == 14 || slot == 15)) ||
        (dc3dd && (slot >= 19 && slot <= 21));

    if (raw == "-") {
        if (preload) { sheets_.erase(slot); return; }
        // Native raw 2B ignores empty body/accessory loads; raw 2E/2F removes them.
        if ((dc2dm || dc3pp) && idx >= 0 && idx < 8) return;
        if (idx >= 0) { sprites_[idx].visible = false; pending_sprites_[idx] = true; }
        else { layers_.erase(slot); sheets_.erase(slot); ds_background_motion_.erase(slot); }
        return;
    }

    std::string name = raw;
    while (!name.empty() && ((unsigned char)name.front() < 0x20 || name.front() == '!')) {
        name.erase(name.begin());
    }
    if (is_dash) {
        if (preload) {
            auto it = sheets_.find(slot);
            if (it == sheets_.end()) return;
            name = it->second.name;
        } else if (idx >= 0 && !sprites_[idx].name.empty()) {
            name = sprites_[idx].name;
        } else {
            return;
        }
    }
    std::string up = name;
    for (char& c : up) c = char(std::toupper((unsigned char)c));
    if (up.find(".PCK") != std::string::npos) {
        if (!is_dc4_or_dc4ph_ || up.find("KTR") == std::string::npos) {
            load_pck_effect(name);
        }
        return;
    }
    if (up.find("EFFCHANGESCREEN") != std::string::npos) {
        return;
    }
    const bool is_face_slot = (ds && slot == (dsif ? 26 : 23)) || (dc3 && slot == (dc3wy ? 25 : 30));
    if (up.rfind("BST\\", 0) == 0 || up.rfind("CUT", 0) == 0 ||
        (is_face_slot && (up.rfind("FACE\\", 0) == 0 || up.rfind("FACE/", 0) == 0))) {
        if (preload) load_preload(slot, name);
        else if (idx >= 0) { load_bst(idx, name, slot); pending_sprites_[idx] = true; }
        return;
    }
    if (is_dash) return;
    if (up == "BG\\BLACK" || up == "BG\\WHITE") preserve_scene_ = false;
    // The :n/:r flag governs background preparation, not commit cleanup.
    // Native MES case 60 resets camera state when preparing slot 1 unless :n
    // is active; case 73 still releases old, unqueued character resources.
    if (slot <= 1 && !preserve_scene_) {
        if (ds) {
            // A new background may reuse both actors without repeating their 0x7E positions.
            for (const auto& [index, camera] : ds_camera_layers_) {
                if (index < 0) continue;
                auto& actor = sprites_[index];
                actor.cur_x = int(std::lround(camera.base_x));
                actor.cur_y = int(std::lround(camera.base_y));
                actor.scale = camera.base_scale;
            }
        }
        reset_camera();
        effect_pck_.clear();
        for (size_t i = 0; i < sprites_.size(); ++i) {
            if ((dc2dm || dc3pp || dc4_message_faces()) && (i == 8 || i == 9)) continue;
            if ((ds || dc3) && i == 13) continue;
            if (!pending_sprites_[i]) {
                if (dc2dm || dc3pp) { release_dc2dm_sprite(i); continue; }
                sprites_[i].visible = false;
                sprites_[i].fade = BstSprite::Fade{};
            }
        }
    }
    if (slot > 1) {
        // Non-background images load into the sheet registry under their raw
        // slot id (the native sheet-handle table at VM+0x634).
        load_sheet(slot, name);
        return;
    }
    load_layer(1, name);
}

// Decodes an image and registers it for 0x77 chip blits under the raw id.
void SceneRunner::load_sheet(int id, const std::string& path) {
    if (path.empty()) return;
    std::string lower = path;
    for (char& c : lower) c = char(std::tolower((unsigned char)c));
    Image img;
    std::string err;
    if (!load_grp_crx(lower + ".crx", &img, &err)) {
        if (debug_) printf("  sheet %d: %s (%s)\n", id, path.c_str(), err.c_str());
        return;
    }
    img.name = path;
    scene_chips_.erase(
        std::remove_if(scene_chips_.begin(), scene_chips_.end(),
                       [id](const UiChip& c) { return c.sheet == id; }),
        scene_chips_.end());
    sheets_[id] = std::move(img);
}

void SceneRunner::load_dcpc_sheet(int slot, const std::string& path) {
    load_sheet(slot + 4, path);
    if (slot != 0) return;
    const auto image = sheets_.find(4);
    if (image != sheets_.end()) sheets_[37] = image->second;
}

void SceneRunner::release_dc2dm_sprite(size_t index) {
    auto& sprite = sprites_[index];
    sprite.visible = false;
    sprite.image.clear();
    sprite.img = Image{};
    sprite.expression.clear();
    sprite.fade = BstSprite::Fade{};
    pending_sprites_[index] = false;
    if (index < 4) release_dc2dm_sprite(index + 4);
}

bool SceneRunner::dc4_message_faces() const {
    return is_dc4_or_dc4ph_ && (mes_.version == 0xAAB6 || mes_.version == 0xABB6);
}

void SceneRunner::release_dc4_message_face(size_t index) {
    release_dc2dm_sprite(index);
    sprites_[index].name.clear();
}

bool SceneRunner::dispatch_dc4_message_face(const dc4::MesCommand& c) {
    if (!is_dc4_or_dc4ph_ || c.dc2dm || c.classic_dc2()) return false;
    if (c.op == 0x8D && c.kind == dc4::CmdKind::Words4) {
        sprites_[8].cur_x = int16_t(c.words[0]);
        sprites_[8].cur_y = int16_t(c.words[1]);
        return true;
    }
    if (c.op == 0x64 && c.kind == dc4::CmdKind::Str) {
        if (c.str == "-") for (size_t i : {8u, 9u}) release_dc4_message_face(i);
        return true;
    }
    return false;
}

void SceneRunner::draw_dc4_message_face() {
    if (vm_.read_variable(99, 234) != 0) return;
    for (size_t i : {8u, 9u}) {
        const auto& face = sprites_[i];
        if (!face.visible || !face.img.valid()) continue;
        const int left = face.cur_x + face.x + int(face.frame_cx - face.img.w / 2.f);
        const int top = face.cur_y + face.y + int(face.frame_cy - face.img.h / 2.f);
        blit(&frame_, kScreenW, kScreenH, left, top, face.img, 1, face.alpha);
    }
}

bool SceneRunner::dispatch_dc2dm_message_face(const dc4::MesCommand& c) {
    if (!c.dc2dm && !c.dc3pp) return false;
    // Native slots 18/19 share a clipped message-window canvas. Records 8/9
    // are unused by DC2DM's body/accessory layers and retain these in saves.
    if (((c.dc2dm && c.raw_op == 0x6C) || (c.dc3pp && c.raw_op == 0x8F)) && c.kind == dc4::CmdKind::Words4) {
        if (c.words[3] == 0) for (size_t i : {8u, 9u}) {
            sprites_[i].cur_x = int16_t(c.words[0]);
            sprites_[i].cur_y = int16_t(c.words[1]);
        }
        return true;
    }
    if (c.raw_op == 0x4C && c.kind == dc4::CmdKind::Str) {
        if (c.str.empty() || c.str == "-") for (size_t i : {8u, 9u}) {
            release_dc2dm_sprite(i);
            sprites_[i].name.clear();
        }
        return true;
    }
    return false;
}

void SceneRunner::draw_dc2dm_message_face() {
    if (!sprites_[8].visible || !sprites_[8].img.valid()) return;
    Image canvas;
    canvas.w = 248; canvas.h = is_dc3pp_profile_ ? 256 : 247;
    canvas.rgba.assign(size_t(canvas.w) * canvas.h * 4, 0);
    for (size_t i : {8u, 9u}) {
        const auto& face = sprites_[i];
        if (!face.visible || !face.img.valid()) continue;
        const int left = int(face.frame_cx - face.img.w / 2.f);
        const int top = int(face.frame_cy - face.img.h / 2.f);
        for (int y = std::max(0, top); y < std::min(canvas.h, top + face.img.h); ++y)
            for (int x = std::max(0, left); x < std::min(canvas.w, left + face.img.w); ++x) {
                const auto* src = &face.img.rgba[(size_t(y - top) * face.img.w + x - left) * 4];
                auto* dst = &canvas.rgba[(size_t(y) * canvas.w + x) * 4];
                const int alpha = src[3] * 255 + dst[3] * (255 - src[3]);
                if (!alpha) continue;
                for (int c = 0; c < 3; ++c)
                    dst[c] = uint8_t((src[c] * src[3] * 255 + dst[c] * dst[3] * (255 - src[3])) / alpha);
                dst[3] = uint8_t((alpha + 127) / 255);
            }
    }
    blit(&frame_, kScreenW, kScreenH, int(std::lround(sprites_[8].cur_x * 1.25f)),
         int(std::lround(sprites_[8].cur_y * 1.25f)), canvas, 1.25f, 255);
}

void SceneRunner::load_bst(int idx, const std::string& name, int slot) {
    BstSprite& s = sprites_[size_t(idx)];
    if (dc4::is_dc1_dialect(mes_.dialect)) {
        s.name = name;
        if (s.image != name || !s.img.valid()) {
            s.img = {};
            char marker = 0;
            std::string asset = name;
            s.visible = load_grp_crx(asset, &s.img, nullptr);
            if (!s.visible && dc4::is_dc1_fandisk_dialect(mes_.dialect) &&
                !asset.empty() && (asset.back() == '@' || asset.back() == '*')) {
                marker = asset.back();
                asset.pop_back();
                s.visible = load_grp_crx(asset, &s.img, nullptr);
            }
            if (s.visible && marker) {
                for (size_t i = 0; i < s.img.rgba.size(); i += 4) {
                    if (!s.img.rgba[i + 3]) continue;
                    if (marker == '@') {
                        for (int ch = 0; ch < 3; ++ch) s.img.rgba[i + ch] = uint8_t(s.img.rgba[i + ch] * 3 / 4);
                        s.img.rgba[i + 2] = uint8_t(std::min(255, int(s.img.rgba[i + 2]) + 16));
                    } else if (marker == '*') {
                        for (int ch = 0; ch < 3; ++ch) s.img.rgba[i + ch] = uint8_t(s.img.rgba[i + ch] * 7 / 8);
                    }
                }
            }
            s.image = s.visible ? name : std::string{};
        } else {
            s.visible = true;
        }
        return;
    }
    if (slot >= 25 && slot <= 27) effect_sprite_ = idx;
    s.name = name;
    // The native sheet-handle table holds whatever slot last loaded, so a BST
    // load replaces any chip sheet registered under the same raw slot id.
    sheets_.erase(slot);
    // A fresh (or re-shown) layer starts opaque; a stale 0x8C fade must not
    // leave a newly loaded cut-in invisible.
    s.alpha = 255;
    s.fade = BstSprite::Fade{};
    if (s.image == name && s.img.valid() && s.expression.empty()) { s.visible = true; return; }
    s.expression.clear();
    CrxInfo info;
    std::string err;
    const bool dc2pc = dc4::mes_uses_classic_dc2(mes_.dialect, mes_.version);
    const bool dsif = dc4::is_dalsegno_if_version(mes_.version);
    const bool ds = dc4::is_dalsegno_version(mes_.version);
    const bool dc3wy = dc4::is_dc3wy_version(mes_.version);
    const bool dc3dd = dc4::is_dc3dd_version(mes_.version);
    const bool message_face = (ds && slot == (dsif ? 26 : 23)) ||
        (dc3wy && slot == 25) || (dc3dd && slot == 30) ||
        ((mes_.dialect == dc4::MesDialect::ClassicDM || dc4::is_dc3pp_version(mes_.version) || dc4_message_faces()) && (idx == 8 || idx == 9));
    s.visible = false;
    s.img = Image{};
    const bool preserve_variant = ds || dc4::is_dc3_version(mes_.version);
    if (!bst_load(data_ + (message_face ? "/GRP/FACE" : "/GRP/BST"), name, &s.img.rgba, &info, &err, dc2pc, preserve_variant) &&
        (message_face || !bst_load(data_ + "/GRP/FACE", name, &s.img.rgba, &info, &err, dc2pc, preserve_variant))) {
        if (debug_) printf("  bst: %s\n", err.c_str());
        return;
    }
    s.img.name = name;
    s.img.w = info.width;
    s.img.h = info.height;
    // The canvas sits at (inner, inner+size) inside a 1280-tall registration
    // frame; its centre is what the placement math anchors around.
    const int shift_x = (!ds && !message_face && info.canvas_width > 1024) ? int(info.canvas_width - 1024) / 2 : 0;
    const int shift_y = (!ds && !message_face && info.canvas_height > 2048) ? int(info.canvas_height - 2048) / 2 : 0;
    s.frame_cx = (info.offset_x - shift_x) + float(info.width) / 2;
    s.frame_cy = (info.offset_y - shift_y) + float(info.height) / 2;
    s.canvas_w = info.canvas_width; s.canvas_h = info.canvas_height;
    if (dc2pc) {
        // Native classic DC2 uses bitmap dimensions for loose CRX close-ups.
        if (!s.canvas_w) s.canvas_w = info.width;
        if (!s.canvas_h) s.canvas_h = info.height;
        const auto ref = dc4::bst_parse_name(name, true);
        for (size_t i = 0; i < s.img.rgba.size(); i += 4) {
            if (!s.img.rgba[i+3]) continue;
            if (ref.marker == '@') {
                for (int c=0;c<3;++c) s.img.rgba[i+c] = uint8_t(s.img.rgba[i+c]*3/4);
                s.img.rgba[i+2] = uint8_t(s.img.rgba[i+2]+16);
            } else if (ref.marker == '*') {
                for (int c=0;c<3;++c) s.img.rgba[i+c] = uint8_t(s.img.rgba[i+c]*7/8);
            }
        }
    }
    s.image = name;
    s.visible = true;
    s.z = ds ? (slot == 19 || slot == 23 ? 2 : 0)
        : (dc3wy && (slot == 14 || slot == 15)) || (dc3dd && (slot == 19 || slot == 20 || slot == 21)) ? 1
        : (slot >= 25) ? 2 : (slot >= 19 ? 1 : 0);
    if (debug_)
        printf("  3C slot %d -> sprite %d: %s %dx%d frame_c(%.1f,%.1f)\n", slot,
               idx, name.c_str(), s.img.w, s.img.h, s.frame_cx, s.frame_cy);
}

bool SceneRunner::load_bst_expression(int idx, const std::string& requested) {
    auto& s = sprites_[size_t(idx)];
    if (!s.img.valid() || s.image.empty() || requested.empty()) return false;
    std::string name = requested == "--" ? s.expression : requested;
    if (name.empty()) return false;
    if (name != "-") {
        const auto suffix = name.find_first_of("*@");
        const char marker = suffix == std::string::npos ? dc4::bst_parse_name(s.name, true).marker : name[suffix];
        if (suffix != std::string::npos) name.resize(suffix);
        std::string up = name;
        for (char& ch : up) ch = char(std::toupper((unsigned char)ch));
        const bool has_closeup = up.size() >= 2 && up.substr(up.size()-2) == "_B";
        const bool closeup = s.canvas_w > 882 && s.canvas_h > 756;
        if (has_closeup && !closeup) name.resize(name.size()-2);
        else if (!has_closeup && closeup) name += "_b";
        if (marker == '*' || marker == '@') name += marker;
    }
    // Decode before touching the body, so a missing face keeps the current image.
    Image face;
    CrxInfo info;
    std::string error;
    if (name != "-" && !bst_load(data_ + "/GRP/BST", name, &face.rgba, &info, &error, true) &&
        !bst_load(data_ + "/GRP/FACE", name, &face.rgba, &info, &error, true)) {
        if (debug_) printf("  expression: %s\n", error.c_str());
        return false;
    }
    const bool visible = s.visible;
    const int alpha = s.alpha, z = s.z;
    const std::string body = s.image, stored_name = s.name;
    // Native 0x2C restores the clean body before applying each partial face.
    s.image.clear();
    load_bst(idx, body, idx + 4);
    s.name = stored_name; s.visible = visible; s.alpha = alpha; s.z = z;
    if (!s.img.valid()) return false;
    if (name == "-") return true;
    const int shift_x = (info.canvas_width > 1024) ? int(info.canvas_width - 1024) / 2 : 0;
    const int shift_y = (info.canvas_height > 2048) ? int(info.canvas_height - 2048) / 2 : 0;
    const int dx = (info.offset_x - shift_x) - int(std::lround(s.frame_cx - float(s.img.w)/2));
    const int dy = (info.offset_y - shift_y) - int(std::lround(s.frame_cy - float(s.img.h)/2));
    const char marker = dc4::bst_parse_name(name, true).marker;
    for (int y = 0; y < info.height; ++y) for (int x = 0; x < info.width; ++x) {
        if (x+dx < 0 || x+dx >= s.img.w || y+dy < 0 || y+dy >= s.img.h) continue;
        const size_t src = (size_t(y)*info.width+x)*4;
        const size_t dst = (size_t(y+dy)*s.img.w+x+dx)*4;
        const int a = face.rgba[src+3];
        for (int c=0;c<3;++c) {
            int v = face.rgba[src+c];
            if (marker == '@') v = v*3/4 + (c == 2 ? 16 : 0);
            else if (marker == '*') v = v*7/8;
            // Both images use straight alpha, including clipped transparent edges.
            const int out_a = a*255 + s.img.rgba[dst+3]*(255-a);
            s.img.rgba[dst+c] = out_a ? uint8_t((v*a*255 + s.img.rgba[dst+c]*s.img.rgba[dst+3]*(255-a))/out_a) : 0;
        }
        s.img.rgba[dst+3] = uint8_t(a + s.img.rgba[dst+3]*(255-a)/255);
    }
    s.expression = name;
    return true;
}

// Decodes a preloaded BST into the sheet-handle table under its raw slot id
// (19-23). The image stays invisible until a text tag swaps it into a
// character's current slot; the native blink preload works the same way.
void SceneRunner::load_preload(int slot, const std::string& name) {
    Image img;
    CrxInfo info;
    std::string err;
    const bool dc2pc = dc4::mes_uses_classic_dc2(mes_.dialect, mes_.version);
    const bool ds = dc4::is_dalsegno_version(mes_.version);
    const bool preserve_variant = ds || dc4::is_dc3_version(mes_.version);
    if (!bst_load(data_ + "/GRP/BST", name, &img.rgba, &info, &err, dc2pc, preserve_variant) &&
        !bst_load(data_ + "/GRP/FACE", name, &img.rgba, &info, &err, dc2pc, preserve_variant)) {
        if (debug_) printf("  preload bst: %s\n", err.c_str());
        return;
    }
    img.w = info.width;
    img.h = info.height;
    img.name = name;
    sheets_[slot] = std::move(img);
}

void SceneRunner::set_sprite_transform(uint16_t scale_pct, uint16_t x, uint16_t y,
                                       uint16_t mode) {
    if (mes_.dialect == dc4::MesDialect::ClassicDM || dc4::is_dc3pp_version(mes_.version)) {
        if (mode == 0 && y < 4) {
            auto& sprite = sprites_[y];
            sprite.finish_motion();
            sprite.relative_origin_valid = false;
            sprite.cur_x = int16_t(scale_pct); sprite.cur_y = int16_t(x);
            sprite.scale = 1;
            sprite.x = sprite.y = 0;
        } else if (mode >= 16 && mode < 20) {
            auto& sprite = sprites_[mode - 16];
            sprite.scale = scale_pct ? float(scale_pct) / 100.0f : 1.0f;
            sprite.x = int16_t(x); sprite.y = int16_t(y);
        }
        scene_dirty_ = true;
        return;
    }
    if ((mode & 0xFF) == 0xFF) return;
    if ((dc4_message_faces() || is_dc3wy_profile_ || is_dc3dd_profile_) && (mode & 0xC0) == 0x40) {
        const size_t index = mode & 15;
        if (index >= sprites_.size()) return;
        if (is_dc3wy_profile_ || is_dc3dd_profile_) {
            if (scale_pct < 4) {
                queue_sprite_entrance(index, scale_pct == 0 ? 1 : scale_pct == 1 ? 2 : 0,
                                      scale_pct == 3 ? std::max(1u, uint32_t(x) * 12u) : 20u);
                pending_sprites_[index] = true;
            }
        } else if (scale_pct < 3) {
            queue_sprite_entrance(index, scale_pct, 12);
        }
        return;
    }
    if (mode & 0x80) {
        const size_t index = mode & 0x0F;
        if (index < sprites_.size()) {
            auto& s = sprites_[index];
            s.finish_motion();
            s.fade = BstSprite::Fade{};
            pending_sprites_[index] = true;
            const double frames = (is_dc3wy_profile_ || is_dc3dd_profile_) ? double(x) * 12.0 : 0.0;
            if (animation_enabled_ && effects_enabled_ && frames > 0) {
                s.fade.start_alpha = s.alpha;
                s.fade.end_alpha = 0;
                s.fade.rate_per_frame = -255.0 / frames;
                s.fade.duration_frames = frames;
            } else {
                s.visible = false;
                s.alpha = 255;
            }
            scene_dirty_ = true;
        }
        return;
    }
    if (mode == 0) {
        // Native case 139 mode 0: sub_401040 -> sub_444260 stores the CURRENT
        // position (p0, p1) on the character body layer 10*(p2+1) and
        // snapshots it. This is what actually moves a sprite at scale 1.
        if (y < sprites_.size()) {
            BstSprite& s = sprites_[y];
            s.finish_motion(); s.relative_origin_valid = false;
            scene_dirty_ = true;
            s.cur_x = int(int16_t(scale_pct));
            s.cur_y = int(int16_t(x));
            if (debug_)
                printf("  8B mode0 -> sprite %zu: cur (%d,%d)\n",
                       size_t(y), s.cur_x, s.cur_y);
        }
        return;
    }
    if (mode & 0x20) {
        const size_t index = mode & 0x0F;
        if (index < sprites_.size()) sprites_[index].priority = std::min(int(scale_pct), 100);
        scene_dirty_ = true;
        return;
    }
    if ((mode & 0x10) == 0) return;
    int idx = mode & 0xF;
    if (idx < 0 || idx >= int(sprites_.size())) return;
    BstSprite& s = sprites_[size_t(idx)];
    s.scale = scale_pct ? float(scale_pct) / 100.0f : 1.0f;
    s.x = int(int16_t(x));
    s.y = int(int16_t(y));
    s.visible = true;
    if (debug_)
        printf("  8B -> sprite %d: scale %.2f tgt (%d,%d) [%s]\n", idx, s.scale,
               s.x, s.y, s.image.c_str());
}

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

void SceneRunner::draw_dc2dm_scene_controls() {
    if (sidebar_visible_ || (message_visible_ && !current_line_.empty())) return;
    if (is_dc3_profile_ && dalsegno_dialogue_controls()) return;
    for (size_t i = dc2dm_toolbar_count_; i < buttons_.size(); ++i) {
        const auto& button = buttons_[i];
        const bool hover = !replay_action_disabled(button.action) &&
            pointer_x_ >= button.x && pointer_x_ < button.x + button.w &&
            pointer_y_ >= button.y && pointer_y_ < button.y + button.h;
        const int state = hover ? (pointer_down_ ? 2 : 1) : 0;
        if (is_dc3_profile_ && !button.layers[state].empty()) {
            for (const auto& chip : button.layers[state]) blit_chip(chip, 255);
            continue;
        }
        const auto& chip = button.state[state].valid ? button.state[state] : button.state[0];
        if (chip.valid) blit_chip(chip, 255);
    }
}

void SceneRunner::clear_dc2dm_scene_controls() {
    buttons_.resize(std::min(buttons_.size(), dc2dm_toolbar_count_));
    pending_button_ = UiButton{};
    pending_has_button_ = false;
    scene_dirty_ = true;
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

// 0x8C (MesVM case 140 at 0x42D6CF): mode 0x80 fades the effect layer — the
// BST\CUT* cut-in whose sheet the script loaded last (native VM+0x688) — out
// through its wipe mask. sub_447B00 queues alpha 255 -> 0 at 510/(w1*12)
// per frame, so the sprite is fully transparent halfway through; the skip
// path (VM_VarRead) removes the layer outright instead of animating.
void SceneRunner::queue_sprite_effect(uint16_t w0, uint16_t w1, uint16_t w2,
                                      uint16_t w3) {
    (void)w2;
    if (dc4_message_faces()) {
        if (w3 == 0) {
            auto& s = sprites_[12];
            s.finish_motion(); s.relative_origin_valid = false;
            s.cur_x = int16_t(w0); s.cur_y = int16_t(w1);
            scene_dirty_ = true;
            return;
        }
        if ((w3 & 0xC0) == 0x40 && w0 < 3) {
            queue_sprite_entrance(12, w0, w0 ? 6 : 20);
            return;
        }
    }
    if ((w3 & 0x80) == 0) return;
    const int index = dc4_message_faces() ? 12 : effect_sprite_;
    if (index < 0 || index >= int(sprites_.size())) return;
    BstSprite& s = sprites_[size_t(index)];
    const double frames = double(w1) * 12.0;
    if (!animation_enabled_ || !effects_enabled_ || frames <= 0) {
        s.fade = BstSprite::Fade{};
        s.alpha = 255;
        s.visible = false;
        scene_dirty_ = true;
        return;
    }
    s.fade = BstSprite::Fade{};
    s.fade.rate_per_frame = -510.0 / frames;
    s.fade.elapsed_frames = 0;
    s.fade.duration_frames = frames;
    s.alpha = 255;
    scene_dirty_ = true;
}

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

Image crop_image(const Image& src, int rx, int ry, int rw, int rh) {
    Image out;
    if (!src.valid()) return out;
    rw = std::min(rw, src.w - rx);
    rh = std::min(rh, src.h - ry);
    if (rw <= 0 || rh <= 0) return out;
    out.w = rw;
    out.h = rh;
    out.rgba.resize(size_t(rw) * rh * 4);
    for (int y = 0; y < rh; ++y)
        std::memcpy(out.rgba.data() + size_t(y) * rw * 4,
                    src.rgba.data() + (size_t(ry + y) * src.w + rx) * 4,
                    size_t(rw) * 4);
    return out;
}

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

void SceneRunner::comu_command(uint16_t w0, uint16_t w1, uint16_t, uint16_t) {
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
            break;
    }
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

void SceneRunner::set_animation_enabled(bool enabled) {
    animation_enabled_ = enabled;
    if (!enabled) finish_animations();
    scene_dirty_ = true;
}

void SceneRunner::reset_camera() {
    camera_motion_.clear();
    ds_background_motion_.clear();
    ds_camera_layers_.clear();
    ds_camera_locked_ = false;
    ds_pending_camera_ = {};
    ds_pending_camera_duration_ = 0;
    camera_scale_ = 1; camera_x_ = 512; camera_y_ = 288;
    scene_dirty_ = true;
}

void SceneRunner::apply_camera(uint16_t mode, uint16_t scale_pct, uint16_t x, uint16_t y) {
    // 0x42CF23 -> 0x425530 -> 0x423AA0. Mode 0 assigns; mode 1
    // queues sub_448210, using 12 * the 0x99 duration (default 5).
    CameraMotion motion;
    motion.from_scale = camera_scale_; motion.from_x = camera_x_; motion.from_y = camera_y_;
    if (!camera_motion_.empty()) {
        const auto& last = camera_motion_.back();
        motion.from_scale = last.to_scale; motion.from_x = last.to_x; motion.from_y = last.to_y;
    }
    motion.to_scale = std::max(1.0f, float(scale_pct) / 100.0f);
    const auto bounds = camera_bounds();
    motion.to_x = float(std::clamp(512 + int16_t(x), bounds.min_x, bounds.max_x));
    motion.to_y = float(std::clamp(288 + int16_t(y), bounds.min_y, bounds.max_y));
    motion.duration_ms = double(camera_duration_) * 12.0 * 1000.0 / 60.0;
    if (is_dalsegno_if_profile_ && mode == 1 && !camera_motion_.empty()) {
        const auto& active = camera_motion_.back();
        if (active.to_scale == motion.to_scale && active.to_x == motion.to_x && active.to_y == motion.to_y)
            return;
        camera_motion_.clear();
        motion.from_scale = camera_scale_;
        motion.from_x = camera_x_;
        motion.from_y = camera_y_;
    }
    // Native sub_448210 does not move the pivot when returning to 100%.
    // Leaving 100% establishes the new pivot before the zoom starts.
    if (mode == 1) {
        if (motion.to_scale == 1) {
            motion.to_x = motion.from_x; motion.to_y = motion.from_y;
        } else if (motion.from_scale == 1) {
            motion.from_x = motion.to_x; motion.from_y = motion.to_y;
        }
    }
    if (!animation_enabled_ || !effects_enabled_ || mode == 0 || !camera_duration_) {
        camera_motion_.clear();
        camera_scale_ = motion.to_scale; camera_x_ = motion.to_x; camera_y_ = motion.to_y;
    } else {
        if (camera_motion_.size() >= 10) return; // matches native 0x9D queue cap
        if (camera_motion_.empty()) {
            camera_x_ = motion.from_x; camera_y_ = motion.from_y;
        }
        camera_motion_.push_back(motion);
    }
    scene_dirty_ = true;
}

namespace {
constexpr unsigned kDsCounterFrameCount = 9;
constexpr unsigned kDsCounterFrameTicks = 500;  // Ten 60 Hz ticks, in thirds of a millisecond.
constexpr unsigned kDsCounterLoopTicks = kDsCounterFrameCount * kDsCounterFrameTicks;
}

void SceneRunner::draw_dalsegno_character_counters() {
    if (!variable(8, 99)) return;
    const auto sheet = sheets_.find(29);  // start.mes sheet 3 + 26
    constexpr int tile = 32;
    if (sheet == sheets_.end() || sheet->second.w < 10 * tile ||
        sheet->second.h < int(kDsCounterFrameCount) * tile) return;

    struct Character { std::string_view prefix; int index; int baseline; };
    static constexpr Character characters[] = {
        {"HM_", 0, 248}, {"HD_", 1, 240}, {"IO_", 2, 308}, {"NE_", 3, 272},
        {"ME_", 5, 240}, {"YM_", 6, 192}, {"PR_", 8, 224}, {"CH_", 9, 192},
    };
    const int row = int(ds_counter_ticks_ / kDsCounterFrameTicks) * tile;
    for (size_t i = 0; i < 4; ++i) {
        const auto& sprite = sprites_[i];
        if (!sprite.visible || !sprite.img.valid() || sprite.alpha == 0) continue;
        std::string_view ref(sprite.image);
        const auto slash = ref.find_first_of("/\\");
        if (slash != ref.npos) ref.remove_prefix(slash + 1);
        const auto character = std::find_if(std::begin(characters), std::end(characters), [&](const Character& item) {
            return ref.size() >= item.prefix.size() && std::equal(item.prefix.begin(), item.prefix.end(), ref.begin(),
                [](char a, unsigned char b) { return a == std::toupper(b); });
        });
        if (character == std::end(characters)) continue;
        const int value = variable(8, uint16_t(character->index));
        if (value < 0 || value > 999) continue;

        const auto suffix = ref.find_first_of(",*@");
        const bool close_up = suffix != ref.npos && suffix >= 2 && ref[suffix] == ',' &&
            ref[suffix - 2] == '_' && std::toupper(static_cast<unsigned char>(ref[suffix - 1])) == 'B';
        const int scale_percent = int(sprite.scale * (close_up ? 115 : 100));
        const int spacing = tile * scale_percent / 100;
        const int width = sprite.canvas_w > 0 ? sprite.canvas_w : sprite.img.w;
        const int y = int(sprite.position(1)) + character->baseline - int(160 * sprite.scale)
                    + (tile - spacing) / 2;
        const auto digits = std::to_string(value);
        int x = int(sprite.position(0) + width / 2 - (spacing * (int(digits.size()) - 1)) / 2)
              + (tile - spacing) / 2;
        for (char digit : digits) {
            const Image image = crop_image(sheet->second, (digit - '0') * tile, row, tile, tile);
            blit(&frame_, kScreenW, kScreenH, x, y, image, scale_percent / 100.f, sprite.alpha);
            x += spacing;
        }
    }
}

void SceneRunner::update(uint32_t elapsed_ms) {
    if (ds_replay_active_ && dalsegno_confirmation_active()) return;
    update_dalsegno_music();
    update_dc3pp_music();
    update_dc3pp_pub_viewer(elapsed_ms);
    if (ds_modal_buttons_.empty())
        for (auto& caption : ds_captions_) caption.elapsed_ms += elapsed_ms;
    if (sidebar_visible_) return;
    if (reviewing_dialogue() || !pending_movie_.empty()) return;
    if (dcsv_circus_party_) {
        dcsv_circus_party_->update(elapsed_ms);
        sync_minigame();
        return;
    }
    if (dcsv_pinball_ && dcsv_pinball_->active()) {
        dcsv_pinball_->update(elapsed_ms);
        sync_minigame();
        return;
    }
    if (dc1_shoot_) {
        dc1_shoot_->update(elapsed_ms);
        sync_minigame();
        return;
    }
    if (minigame_) {
        minigame_->update(elapsed_ms);
        sync_minigame();
        return;
    }
    dc2pc_clock_ms_ += elapsed_ms;
    if (is_dalsegno_profile_ && animation_enabled_ && variable(8, 99)) {
        const auto previous = ds_counter_ticks_ / kDsCounterFrameTicks;
        ds_counter_ticks_ = (ds_counter_ticks_ + elapsed_ms % (kDsCounterLoopTicks / 3) * 3) % kDsCounterLoopTicks;
        if (previous != ds_counter_ticks_ / kDsCounterFrameTicks &&
            std::any_of(sprites_.begin(), sprites_.begin() + 4, [](const BstSprite& s) {
                return s.visible && s.img.valid() && s.alpha != 0;
            })) scene_dirty_ = true;
    }
    if (dc2dm_ending_reference_valid_)
        dc2dm_ending_reference_elapsed_ms_ = std::min(500000.0, dc2dm_ending_reference_elapsed_ms_ + elapsed_ms);
    if (script_wait_pending_ && script_wait_ms_ > 0)
        script_wait_ms_ = std::max(0.0, script_wait_ms_ - elapsed_ms);
    if (ds_break_.active()) {
        ds_break_.elapsed_ms += elapsed_ms;
        if (ds_break_.elapsed_ms >= ds_break_.total_ticks * DsBreakTransition::tick_ms) {
            if (is_dc3_profile_ || dc2dm_ui_) finish_dc3_break();
            else finish_dalsegno_break();
        }
    }
    if (dc3_bg_pan_.active) {
        dc3_bg_pan_.elapsed_ms = std::min(dc3_bg_pan_.duration_ms, dc3_bg_pan_.elapsed_ms + elapsed_ms);
        const double t = dc3_bg_pan_.duration_ms > 0 ? dc3_bg_pan_.elapsed_ms / dc3_bg_pan_.duration_ms : 1.0;
        const double ease = t * t * (3.0 - 2.0 * t);
        dc3pp_bg_offset_x_ = int(std::lround(dc3_bg_pan_.from_x + (dc3_bg_pan_.to_x - dc3_bg_pan_.from_x) * ease));
        dc3pp_bg_offset_y_ = int(std::lround(dc3_bg_pan_.from_y + (dc3_bg_pan_.to_y - dc3_bg_pan_.from_y) * ease));
        if (t >= 1.0) dc3_bg_pan_.active = false;
        scene_dirty_ = true;
    }
    if (ds_shake_.active()) {
        ds_shake_.elapsed_ms += elapsed_ms;
        scene_dirty_ = true;
        if (!ds_shake_.active()) ds_shake_ = {};
    }
    if (credits_active_) {
        credits_elapsed_ms_ = std::min(credits_duration_ms_, credits_elapsed_ms_ + elapsed_ms);
        scene_dirty_ = true;
        if (credits_elapsed_ms_ >= credits_duration_ms_) credits_active_ = false;
    }
    if (dc2dm_ending_.active) {
        dc2dm_ending_.elapsed_ms = std::min(dc2dm_ending_.duration_ms, dc2dm_ending_.elapsed_ms + elapsed_ms);
        scene_dirty_ = true;
        if (dc2dm_ending_.elapsed_ms >= dc2dm_ending_.duration_ms) finish_dc2dm_ending(false);
    }
    if (ending_.active) {
        ending_.elapsed_ms = std::min(ending_.duration_ms, ending_.elapsed_ms + elapsed_ms);
        scene_dirty_ = true;
        if (ending_.elapsed_ms >= ending_.duration_ms) finish_multi_ending(false);
    }
    double remaining = elapsed_ms;
    update_dalsegno_camera(elapsed_ms);
    for (auto it = ds_background_motion_.begin(); it != ds_background_motion_.end();) {
        auto& motion = it->second;
        motion.elapsed_ms = std::min(motion.duration_ms, motion.elapsed_ms + elapsed_ms);
        const double t = motion.elapsed_ms / motion.duration_ms;
        auto layer = layers_.find(it->first);
        if (layer != layers_.end()) {
            layer->second.native_x = float(motion.from_x + (motion.to_x - motion.from_x) * t);
            layer->second.native_y = float(motion.from_y + (motion.to_y - motion.from_y) * t);
        }
        scene_dirty_ = true;
        if (t >= 1 || layer == layers_.end()) it = ds_background_motion_.erase(it);
        else ++it;
    }
    update_dc2pc_transition(elapsed_ms);
    update_dcpc_pan(elapsed_ms);
    if (dc2dm_transition_.active) {
        dc2dm_transition_.elapsed_ms += elapsed_ms;
        if (dc2dm_transition_.elapsed_ms >= dc2dm_transition_.duration_ms) finish_dc2dm_transition();
        scene_dirty_ = true;
    }
    update_dialogue_actions(elapsed_ms);
    update_dcpc_petals(elapsed_ms);
    update_sakura(elapsed_ms);
    ds_lens_.elapsed_ms += std::min(elapsed_ms, ds_lens_.parameters.duration_ms - ds_lens_.elapsed_ms);
    update_screen_effect(elapsed_ms);
    if (transition_active_) {
        transition_elapsed_ms_ += remaining;
        if (transition_elapsed_ms_ >= transition_duration_ms_) finish_transition();
        if (!is_dalsegno_profile_) scene_dirty_ = true;
    }
    for (UiChip& ch : scene_chips_) {
        if (ch.anim_duration_ms <= 0 || ch.anim_elapsed_ms >= ch.anim_duration_ms) continue;
        ch.anim_elapsed_ms = std::min(ch.anim_duration_ms, ch.anim_elapsed_ms + elapsed_ms);
        scene_dirty_ = true;
    }
    while (!camera_motion_.empty()) {
        auto& motion = camera_motion_.front();
        const double step = std::min(remaining, motion.duration_ms - motion.elapsed_ms);
        motion.elapsed_ms += step; remaining -= step;
        const double t = std::min(1.0, motion.elapsed_ms / motion.duration_ms);
        auto interpolate = [t](float a, float b) { return float(a + (b - a) * t); };
        camera_scale_ = interpolate(motion.from_scale, motion.to_scale);
        camera_x_ = interpolate(motion.from_x, motion.to_x);
        camera_y_ = interpolate(motion.from_y, motion.to_y);
        scene_dirty_ = true;
        if (t < 1) break;
        camera_motion_.erase(camera_motion_.begin());
        if (!remaining) break;
    }
    if (effect_pck_.active) {
        update_pck_effect(double(elapsed_ms));
    }
}

void SceneRunner::finish_animations(bool finish_screen_effect) {
    if (!is_dalsegno_profile_ || finish_screen_effect)
        update_dalsegno_camera(0, true);
    if (finish_screen_effect) {
        ds_lens_.elapsed_ms = ds_lens_.parameters.duration_ms;
        finish_dalsegno_break();
        ds_shake_ = {};
        if (dc3_bg_pan_.active) {
            dc3pp_bg_offset_x_ = int(std::lround(dc3_bg_pan_.to_x));
            dc3pp_bg_offset_y_ = int(std::lround(dc3_bg_pan_.to_y));
            dc3_bg_pan_.active = false;
        }
        ds_fade_out_pending_ = false;
        for (const auto& [slot, motion] : ds_background_motion_) {
            auto layer = layers_.find(slot);
            if (layer == layers_.end()) continue;
            layer->second.native_x = motion.to_x;
            layer->second.native_y = motion.to_y;
        }
        ds_background_motion_.clear();
    }
    // Script resumption may precede the last small petal's fade by 400ms.
    if (finish_screen_effect) screen_effect_.clear();
    scene_dirty_ = true;
    finish_dc2pc_transition();
    finish_dcpc_pan();
    finish_dc2dm_transition();
    finish_dialogue_actions();
    for (BstSprite& s : sprites_) {
        s.finish_motion();
        if (s.fade.active()) {
            s.visible = s.fade.end_alpha != 0;
            s.alpha = 255;
            s.fade = BstSprite::Fade{};
        }
    }
    for (UiChip& ch : scene_chips_) {
        if (ch.anim_duration_ms > 0) ch.anim_elapsed_ms = ch.anim_duration_ms;
    }
    if (transition_active_ || transition_pending_) finish_transition();
    if (is_dalsegno_if_profile_ && !finish_screen_effect) return;
    if (camera_motion_.empty()) return;
    const auto& motion = camera_motion_.back();
    camera_scale_ = motion.to_scale; camera_x_ = motion.to_x; camera_y_ = motion.to_y;
    camera_motion_.clear(); scene_dirty_ = true;
}

void SceneRunner::compose_scene() {
    if (scene_dirty_) {
    const bool dcpc = dc4::is_dc1_dialect(mes_.dialect);
    std::fill(frame_.begin(), frame_.end(), 0);
    for (size_t i = 3; i < frame_.size(); i += 4) frame_[i] = 255;
    if (ds_screen_black_) {
        scene_frame_ = frame_;
        scene_dirty_ = false;
        return;
    }
    for (auto& kv : layers_) {
        Image& l = kv.second;
        if (l.name.find("EFF") != std::string::npos) continue;  // particles
        if (!l.valid()) continue;
        if (dc4::is_dalsegno_version(mes_.version) && l.native_placement) {
            if (dc4::is_dalsegno_if_version(mes_.version) && kv.first == 1 && camera_scale_ != 1.0f) {
                const float sc = l.native_scale * camera_scale_;
                int dx = int(std::lround(l.native_x * camera_scale_ - (camera_scale_ - 1.0f) * camera_x_));
                int dy = int(std::lround(l.native_y * camera_scale_ - (camera_scale_ - 1.0f) * camera_y_));
                const int scaled_w = int(std::lround(l.w * sc));
                const int scaled_h = int(std::lround(l.h * sc));
                if (scaled_w >= kScreenW) dx = std::clamp(dx, kScreenW - scaled_w, 0);
                if (scaled_h >= kScreenH) dy = std::clamp(dy, kScreenH - scaled_h, 0);
                blit(&frame_, kScreenW, kScreenH, dx, dy, l, sc, l.native_alpha);
            } else {
                blit(&frame_, kScreenW, kScreenH, int(std::lround(l.native_x)), int(std::lround(l.native_y)),
                     l, l.native_scale, l.native_alpha);
            }
            continue;
        }
        if (dc4::mes_uses_classic_dc2(mes_.dialect, mes_.version) || dcpc) {
            const bool pan_background = dcpc && kv.first == 1;
            const int dx = pan_background ? int(std::lround(dcpc_background_offset_[0] * kClassicSceneScale)) : 0;
            const int dy = pan_background ? int(std::lround(dcpc_background_offset_[1] * kClassicSceneScale)) : 0;
            const auto& scaled = dcpc_pan_.scaled_background;
            const bool use_scaled = pan_background && scaled.valid();
            blit(&frame_, kScreenW, kScreenH, 160 + dx, dy,
                 use_scaled ? scaled : l, use_scaled ? 1.0f : kClassicSceneScale, 255);
            continue;
        }
        if (is_dc3_profile_ && kv.first == 1 && l.name == ":capture" && l.w == kScreenW && l.h == kScreenH) {
            blit(&frame_, kScreenW, kScreenH, 0, 0, l, 1.0f, 255);
            continue;
        }
        if (is_dc3_profile_ && kv.first == 1 &&
            (dc3pp_pub_view_.active || dc3pp_bg_offset_x_ != 0 || dc3pp_bg_offset_y_ != 0 || l.h > 600 || l.w > 1024)) {
            const float sc = 1.25f * camera_scale_;
            const int sw = int(std::lround(l.w * sc));
            const int sh = int(std::lround(l.h * sc));
            int dx = int(std::lround(dc3pp_bg_offset_x_ * 1.25f));
            int dy = int(std::lround((dc3pp_pub_view_.active ? -dc3pp_pub_view_.scroll_y : float(dc3pp_bg_offset_y_)) * 1.25f));
            if (sw >= kScreenW) dx = std::clamp(dx, kScreenW - sw, 0);
            if (sh >= kScreenH) dy = std::clamp(dy, kScreenH - sh, 0);
            blit(&frame_, kScreenW, kScreenH, dx, dy, l, sc, 255);
            continue;
        }
        // Background art is authored at 1280x720 / 1600x900 / 1920x1080.
        float sx = float(kScreenW) / l.w, sy = float(kScreenH) / l.h;
        float sc = (sx > sy ? sx : sy) * camera_scale_;
        // Scale around the pivot selected by MES rather than permanently
        // zooming the image. 0x9D(...,100,...) returns to the unzoomed frame.
        const int dx = int(std::lround(-(camera_scale_ - 1) * camera_x_));
        const int dy = int(std::lround(-(camera_scale_ - 1) * camera_y_));
        blit(&frame_, kScreenW, kScreenH, dx, dy, l,
             sc, 255);
    }
    if (dcpc && sidebar_visible_) dcpc_sidebar_background_ = frame_;
    const bool dc2dm = mes_.dialect == dc4::MesDialect::ClassicDM;
    const bool dc3 = dc4::is_dc3_version(mes_.version);
    const bool ds = dc4::is_dalsegno_version(mes_.version);
    const bool split_accessories = dc2dm || ds || dc4::is_dc3pp_version(mes_.version);
    std::array<size_t, 16> draw_order{};
    for (size_t i = 0; i < draw_order.size(); ++i)
        draw_order[i] = split_accessories && i < 8 ? i / 2 + (i % 2) * 4 : i;
    std::stable_sort(draw_order.begin(), draw_order.end(), [&](size_t a, size_t b) {
        return sprites_[a].priority < sprites_[b].priority;
    });
    for (int pass = 0; pass < 3; ++pass) {
        for (size_t layer = 0; layer < sprites_.size(); ++layer) {
            // DC2DM draws each accessory immediately after its parent body.
            const size_t index = draw_order[layer];
            if ((ds || dc3) && index == 13) continue;
            if ((dc2dm || dc4::is_dc3pp_version(mes_.version) || dc4_message_faces()) && (index == 8 || index == 9)) continue;
            const BstSprite& s = sprites_[index];
            if (!s.visible || !s.img.valid() || s.z != pass) continue;
            if (dcpc) {
                blit(&frame_, kScreenW, kScreenH,
                     160 + int(std::lround(s.cur_x * 1.2f)), int(std::lround(s.cur_y * 1.2f)),
                     s.img, 1.2f, s.alpha);
                continue;
            }
            if (dc2dm || ds || dc3) {
                const auto& transform = sprites_[(split_accessories && index >= 4 && index < 8) ? index - 4 : index];
                if ((ds || dc3) && !transform.visible) continue;
                const float scale = transform.scale;
                const float left = float(transform.position(0)) + transform.x * (1 - scale)
                                 + (s.frame_cx - s.img.w / 2.f) * scale;
                const float top = float(transform.position(1)) + transform.y * (1 - scale)
                                + (s.frame_cy - s.img.h / 2.f) * scale;
                const float output_scale = (dc2dm || dc3) ? 1.25f : 1.0f;
                float dx = left * output_scale;
                float dy = top * output_scale;
                float draw_scale = scale * output_scale;
                if ((dc4::is_dalsegno_if_version(mes_.version) || dc3) && index < 8 && camera_scale_ != 1.0f) {
                    const float pivot_x = (512.f + (camera_x_ - 512.f) * 0.8f) * output_scale;
                    const float pivot_y = (288.f + (camera_y_ - 288.f) * 0.8f) * output_scale;
                    dx = pivot_x + (dx - pivot_x) * camera_scale_;
                    dy = pivot_y + (dy - pivot_y) * camera_scale_;
                    draw_scale *= camera_scale_;
                }
                blit(&frame_, kScreenW, kScreenH, int(std::lround(dx)), int(std::lround(dy)),
                     s.img, draw_scale, (ds || dc3) ? transform.alpha : s.alpha);
                continue;
            }
            // 0x423AA0 -> 0x41F540: characters use 80% of the camera
            // offset, then compose their own scale/position with the zoom.
            const int pivot_x = 512 + int((camera_x_ - 512) * 80 / 100);
            const int pivot_y = 288 + int((camera_y_ - 288) * 80 / 100);
            // Native placement: the frame point (tgt) sits at screen
            // (cur + tgt); the canvas centre then lands at
            // cur + tgt*(1-s) + frame_centre*s. At scale 1 the 0x8B target
            // cancels and the mode-0 position alone moves the sprite.
            // DC4/DC4PH loose CRX: zero selects the crop midpoint per axis
            // (native DC4 0x443616, DC4PH 0x4433F6), before camera scaling.
            const bool implicit_pivot = is_dc4_or_dc4ph_ &&
                (mes_.version == 0xAAB6 || mes_.version == 0xABB6) &&
                !s.canvas_w && !s.canvas_h;
            const float anchor_x = implicit_pivot && s.x == 0 ? s.img.w / 2.f : float(s.x);
            const float anchor_y = implicit_pivot && s.y == 0 ? s.img.h / 2.f : float(s.y);
            const float centre_x = float(s.position(0))
                                 + anchor_x * (1.0f - s.scale)
                                 + s.frame_cx * s.scale;
            const float centre_y = float(s.position(1))
                                 + anchor_y * (1.0f - s.scale)
                                 + s.frame_cy * s.scale;
            const int base_x = int(std::lround(centre_x - float(s.img.w) * s.scale / 2));
            const int base_y = int(std::lround(centre_y - float(s.img.h) * s.scale / 2));
            if (dc4::mes_uses_classic_dc2(mes_.dialect, mes_.version)) {
                int dx = base_x, dy = base_y;
                if (s.scale == 1 && mes_.version != 0x3B69) {
                    if (s.canvas_w > 882) dx += s.x - (s.canvas_w*100/882)*s.x/100;
                    if (s.canvas_h > 756) dy += s.y - (s.canvas_h*100/756)*s.y/100;
                }
                blit(&frame_, kScreenW, kScreenH,
                     160 + int(std::lround(dx * 1.2f)), int(std::lround(dy * 1.2f)),
                     s.img, s.scale * 1.2f, s.alpha);
                continue;
            }
            const int dx = int(std::lround(pivot_x + (base_x - pivot_x) * camera_scale_));
            const int dy = int(std::lround(pivot_y + (base_y - pivot_y) * camera_scale_));
            blit(&frame_, kScreenW, kScreenH, dx, dy, s.img,
                 s.scale * camera_scale_, s.alpha);
        }
    }
    if (ds) draw_dalsegno_character_counters();
    // Retained 0x7A chip blits (the script-driven date HUD). The native draws
    // them top-left anchored at dst + the 0x88 offset, 1:1 from the sheet.
    for (const UiChip& ch : scene_chips_) {
        UiChip chip = ch;
        int alpha = 255;
        if (is_dc3pp_profile_ && (chip.sheet & 0x80)) {
            chip.sheet &= 0x7F;
            alpha = std::clamp(variable(99, 11), 0, 14) * 255 / 14;
        }
        if (chip.anim_duration_ms > 0 && chip.anim_elapsed_ms < chip.anim_duration_ms) {
            const double t = std::clamp(chip.anim_elapsed_ms / chip.anim_duration_ms, 0.0, 1.0);
            const double ease = 1.0 - (1.0 - t) * (1.0 - t);
            chip.dst_x += int(std::lround(chip.slide_x * (1.0 - ease)));
            blit_chip(chip, int(std::lround(alpha * t)));
        } else {
            blit_chip(chip, alpha);
        }
    }
    if (dc4::mes_uses_classic_dc2(mes_.dialect, mes_.version) || dc4::is_dc1_dialect(mes_.dialect))
        clip_dc2pc_viewport(frame_);
    scene_frame_ = frame_;
    scene_dirty_ = false;
    } else {
        frame_ = scene_frame_;
    }
    if (ds_screen_black_) return;
    // Particles and COMU overlay onto frame_ without invalidating the static scene cache.
    draw_sakura();
    if (comu_visible_) draw_comu();
}

void SceneRunner::draw_ds_slider(const UiButton& b, bool hover, bool captured) {
    if (!b.is_slider || (!b.has_knob && !b.slider_fill.valid)) return;
    const int count = std::max(b.slider_count - 1, 1);
    const int value = std::clamp(variable(b.slider_bank, b.slider_index), 0, count);
    if (is_dc3pp_profile_ && b.slider_fill.valid && b.has_knob && b.slider_fill.w > 6) {
        if (value == 0) {
            if ((hover || captured) && b.slider_caption.valid) blit_chip(b.slider_caption, 255);
            return;
        }
        if (value >= count) {
            blit_chip(b.slider_fill, 255);
        } else {
            const int inner_w = b.slider_fill.w - 6;
            const int edge_x = b.slider_fill.dst_x + 3 + (inner_w * value + count / 2) / count;
            UiChip fill = b.slider_fill;
            fill.w = std::clamp(edge_x - fill.dst_x, 3, b.slider_fill.w - 3);
            blit_chip(fill, 255);
            UiChip knob = (hover || captured) && b.knob[1].valid ? b.knob[1] : b.knob[0];
            knob.dst_x = edge_x;
            blit_chip(knob, 255);
        }
        if ((hover || captured) && b.slider_caption.valid) blit_chip(b.slider_caption, 255);
        return;
    }
    if (b.slider_fill.valid && value > 0) {
        UiChip fill = b.slider_fill;
        fill.w = std::max(1, fill.w * value / count);
        blit_chip(fill, 255);
    }
    if (b.has_knob) {
        UiChip knob = (hover || captured) && b.knob[1].valid ? b.knob[1] : b.knob[0];
        knob.dst_x = b.slider_left + value * (b.slider_right - b.slider_left) / count - knob.w / 2;
        blit_chip(knob, 255);
    }
    if ((hover || captured) && b.slider_caption.valid) blit_chip(b.slider_caption, 255);
}

void SceneRunner::draw_ui_button(const UiButton& b, int state) {
    const bool ds = dc4::is_dalsegno_version(mes_.version) || dc4::is_dc3_version(mes_.version);
    if (ds && !b.layers[state].empty()) {
        for (const auto& chip : b.layers[state]) {
            if (ds_music_active_ && b.is_slider && chip.src_x == 236 && chip.src_y == 312) continue;
            blit_chip(chip, 255);
        }
    } else if (ds && !b.layers[0].empty()) {
        for (const auto& chip : b.layers[0]) blit_chip(chip, 255);
    } else {
        blit_chip(b.state[state].valid ? b.state[state] : b.state[0], 255);
    }
}

void SceneRunner::draw_ds_menu_overlays(bool ignore_hide) {
    const bool dc3_fandisk = is_dc3wy_profile_ || is_dc3dd_profile_;
    const bool hide_menu = !ignore_hide && ((is_dc3pp_profile_ &&
        (dc2dm_transition_.active || dc2dm_transition_.black || ds_quit_requested_)) ||
        (dc3_fandisk && ds_screen_black_));
    if (hide_menu) return;
    int active_button = -1;
    if (!ignore_hide && ds_modal_buttons_.empty()) {
        active_button = ds_focus_;
        if (active_button < 0) {
            const auto hit = std::find_if(buttons_.begin(), buttons_.end(), [&](const UiButton& b) {
                return pointer_x_ >= b.x && pointer_x_ < b.x + b.w &&
                       pointer_y_ >= b.y && pointer_y_ < b.y + b.h;
            });
            if (hit != buttons_.end()) active_button = int(hit - buttons_.begin());
        }
    }
    if (!dalsegno_dialogue_controls()) {
        for (size_t i = 0; i < buttons_.size(); ++i) {
            const auto& b = buttons_[i];
            const bool hover = active_button == int(i);
            const bool captured = captured_slider_ == int(i);
            draw_ui_button(b, hover ? (pointer_down_ ? 2 : 1) : 0);
            draw_ds_slider(b, hover, captured);
        }
    }
    if (dc3dd_grid_.active) draw_dc3dd_grid();
    const int caption_btn = (active_button >= 0) ? active_button
        : (dc3_fandisk ? dc3_last_caption_button_ : -1);
    const int caption_state = (active_button >= 0) ? (pointer_down_ ? 2 : 1) : 1;
    draw_dalsegno_captions(caption_btn, caption_state);
    if (ds_music_active_) draw_dalsegno_music();
    if (dc3pp_music_.active) draw_dc3pp_music();
    if (dc3pp_pub_view_.active) draw_dc3pp_pub_viewer();
}

void SceneRunner::draw(int reveal_chars) {
    if (ds_break_.active()) {
        if (is_dc3_profile_ || dc2dm_ui_) draw_dc3_break();
        else draw_dalsegno_break();
        return;
    }
    if (dalsegno_gallery_active()) {
        frame_ = dalsegno_gallery_frame(kScreenW, kScreenH);
        if (transition_active_) draw_transition(frame_.data());
        return;
    }
    if (ds_name_pending_) { draw_dalsegno_name(); return; }
    if (dcsv_circus_party_ && dcsv_circus_party_->active()) { dcsv_circus_party_->draw(font_, &frame_); return; }
    if (dcsv_pinball_ && dcsv_pinball_->active()) { dcsv_pinball_->draw(font_, &frame_); return; }
    if (dc1_shoot_ && dc1_shoot_->active()) { dc1_shoot_->draw(font_, &frame_); return; }
    if (minigame_active()) { minigame_->draw(font_, &frame_); return; }
    if (dc2dm_ending_.active) { draw_dc2dm_ending(); return; }
    if (ending_.active) { draw_multi_ending(); return; }
    if (credits_active_) { draw_credits(); return; }
    compose_scene();
    const bool dc2pc = dc4::mes_uses_classic_dc2(mes_.dialect, mes_.version);
    const bool classic_presentation = dc2pc || dc4::is_dc1_dialect(mes_.dialect);
    const bool dc2dm = mes_.dialect == dc4::MesDialect::ClassicDM && mes_.version == 0x9D72;
    const bool dc2dm_trans = dc2dm || is_dc3pp_profile_ || dc4::is_dc3pp_version(mes_.version);
    if (dc2dm) draw_dc2dm_scene_controls();
    const bool classic_held = classic_presentation && (dc2pc_present_pending_ || dc2pc_black_ || dc2pc_transition_active_) &&
        dc2pc_displayed_frame_.size() == frame_.size();
    if (classic_held) {
        draw_dc2pc_transition();
        if (!dc2pc_black_ && !dc2pc_transition_active_ && !sidebar_visible_) {
            draw_sakura();
            clip_dc2pc_viewport(frame_);
        }
        if (!sidebar_visible_) return;
    }
    if (!sidebar_visible_) draw_dcpc_petals();
    if (dc2pc_button_wait_ && !sidebar_visible_) {
        for (const auto& button : dc2pc_scene_buttons_) {
            for (const auto& chip : button.layers[0]) {
                // A same-position sheet 0 blit restores the area under a highlight.
                // compose_scene() already restored it, including the static panel.
                if (chip.sheet == 0 && chip.src_x == chip.dst_x && chip.src_y == chip.dst_y) continue;
                blit_chip(chip, 255);
            }
            const bool hovered = pointer_x_ >= button.x && pointer_x_ < button.x + button.w &&
                                 pointer_y_ >= button.y && pointer_y_ < button.y + button.h;
            if (hovered) {
                const auto& pressed = button.layers[2];
                const auto& chips = pointer_down_ && !pressed.empty() ? pressed : button.layers[1];
                for (const auto& chip : chips) blit_chip(chip, 255);
            }
            if (dcpc_ui_ && button.is_slider) {
                for (const auto& chip : dcpc_slider_chips(button)) blit_chip(chip, 255);
            }
            if (font_) {
                const auto& caps = hovered
                    ? (pointer_down_ && !button.captions[2].empty() ? button.captions[2]
                       : !button.captions[1].empty() ? button.captions[1] : button.captions[0])
                    : button.captions[0];
                for (const auto& cap : caps) {
                    const float size = (cap.flags & 0x1000) ? 16.0f : 20.0f;
                    const int dx = 160 + int(std::lround(cap.x * 1.2));
                    const int dy = int(std::lround(cap.y * 1.2)) + int(std::lround(size));
                    font_->rasterize_line(cap.text, dx, dy, &frame_, kScreenW, kScreenH,
                                          size, 0xFFFFFF, false, 0x000000);
                }
            }
        }
        if (dc1_confirm_.active) draw_dc1_confirm_prompt();
        clip_dc2pc_viewport(frame_);
        if (classic_presentation) dc2pc_displayed_frame_ = frame_;
        return;
    }
    draw_dalsegno_lens();
    const bool ds = dc4::is_dalsegno_version(mes_.version) || dc4::is_dc3_version(mes_.version);
    const bool ds_menu_mode = ds && current_line_.empty() && !waiting_for_choice();
    const bool dc3_fandisk = is_dc3wy_profile_ || is_dc3dd_profile_;
    const auto draw_ds_menu = [&]() { draw_ds_menu_overlays(false); };
    // For DC3WY/DC3DD menus fading in from black, compose menu UI into the incoming
    // frame before draw_transition so background and buttons fade in together.
    const bool fade_menu_with_bg = ds_menu_mode && dc3_fandisk && transition_active_ && !ds_screen_black_;
    if (fade_menu_with_bg) draw_ds_menu();
    if (transition_active_) draw_transition(frame_.data());
    if (dc2dm_trans) draw_dc2dm_transition();
    draw_screen_effect();
    draw_dalsegno_shake();
#ifdef ARISA32_DIAG_TRAIL
    {
        static auto s_last_probe = std::chrono::steady_clock::time_point{};
        const auto now = std::chrono::steady_clock::now();
        if (s_last_probe.time_since_epoch().count() == 0 ||
            std::chrono::duration_cast<std::chrono::milliseconds>(now - s_last_probe).count() >= 500) {
            s_last_probe = now;
            const auto fpx = [&](int x, int y) {
                const size_t i = (size_t(std::clamp(y, 0, kScreenH - 1)) * kScreenW + std::clamp(x, 0, kScreenW - 1)) * 4;
                if (i + 3 >= frame_.size()) return uint32_t(0);
                return (uint32_t(frame_[i]) << 24) | (uint32_t(frame_[i + 1]) << 16) |
                       (uint32_t(frame_[i + 2]) << 8) | uint32_t(frame_[i + 3]);
            };
            const auto l1 = layers_.find(1);
            const char* l1_name = (l1 != layers_.end() && l1->second.valid()) ? l1->second.name.c_str() : "NONE";
            const int l1_alpha = (l1 != layers_.end() && l1->second.valid()) ? l1->second.native_alpha : -1;
            dc4::diag_trail_log("frame script=%s l1=%s(a=%d) chips=%zu btns=%zu blk=%d tr=%d(%.0f/%.0f) wait=%d(%.0f) px sky=%08X mid=%08X hm=%08X bar=%08X",
                                script_name_.c_str(), l1_name, l1_alpha, scene_chips_.size(), buttons_.size(),
                                int(ds_screen_black_), int(transition_active_), transition_elapsed_ms_, transition_duration_ms_,
                                int(script_wait_pending_), script_wait_ms_,
                                fpx(640, 80), fpx(640, 360), fpx(420, 560), fpx(640, 700));
        }
    }
#endif
    if (ds_menu_mode) {
        if (!fade_menu_with_bg) draw_ds_menu();
        draw_dalsegno_confirmation();
        return;
    }
    // Effect animation overlay (AdvData\GRP\EFF\ef*.PCK)
    if (effect_pck_.active && effect_pck_.current_img.valid()) {
        blit(&frame_, kScreenW, kScreenH, effect_pck_.x, effect_pck_.y,
             effect_pck_.current_img, 1.0f, 255);
    }
    static int s_log_count = 0;
    if (++s_log_count % 60 == 1) {
        SCENE_LOG("SceneRunner::draw: msg_vis=%d wait=%d eff=%d movie=%d sheets=%zu buttons=%zu static_chips=%zu win37=%d",
            message_visible_, script_wait_pending_, effect_pck_.active, !pending_movie_.empty(),
            sheets_.size(), buttons_.size(), static_chips_.size(), int(sheets_.find(37) != sheets_.end()));
    }
    if (dc2dm_ui_ && !sidebar_visible_ && vm_.waiting_for_choice()) {
        for (size_t pixel = 0; pixel < frame_.size(); pixel += 4)
            for (int channel = 0; channel < 3; ++channel) frame_[pixel + channel] /= 2;
    }
    if ((!sidebar_visible_ || ds) && message_visible_ &&
        (!(dc2dm_ui_ || dcpc_ui_ || is_dc3_profile_) || !current_line_.empty()) &&
        !script_wait_pending_ && !effect_pck_.active && pending_movie_.empty()) {
        draw_message_window(reveal_chars);
        if (dcpc_ui_ && wait_marker_ && !reviewing_dialogue() && !waiting_for_choice() &&
            (reveal_chars < 0 || size_t(reveal_chars) >= visible_text_length())) {
            const int frame_idx = std::max(0, wait_frame_) % 8;
            UiChip marker = kDcpcWaitMarker;
            if (mes_.dialect == dc4::MesDialect::DCWS || mes_.dialect == dc4::MesDialect::DCAS) {
                marker.src_x = 552 + frame_idx * marker.w;
                marker.src_y = 216;
            } else {
                marker.src_y += frame_idx * marker.h;
            }
            blit_chip(marker, 255);
        }
        if (dc2dm_ui_ || is_dc3pp_profile_) draw_dc2dm_message_face();
        if (dc4_message_faces()) draw_dc4_message_face();
        if (taskbar_visible_) {
            if (!ds || is_dc3pp_profile_) for (const UiChip& ch : static_chips_) blit_chip(ch, 255);
            for (const UiButton& b : buttons_) {
                if (!dc2dm_ui_ && !is_dc3pp_profile_ && !save_load_allowed() && (b.action == ":qsave" || b.action == ":qload")) continue;
                if (b.y >= ui_bar_top_) {
                    const bool disabled = replay_action_disabled(b.action);
                    if (is_dalsegno_profile_ && ds_replay_active_ && disabled) {
                        int source_x = -1;
                        if (b.action == ":qs") source_x = 701;
                        else if (b.action == ":ql") source_x = 730;
                        else if (b.action == ":ds") source_x = 788;
                        else if (b.action == ":dl") source_x = 817;
                        const int sheet = is_dalsegno_if_profile_ ? 29 : 26;
                        if (source_x >= 0) blit_chip(UiChip{b.x, b.y, source_x, 182, 28, 27, sheet, true}, 255);
                        continue;
                    }
                    if ((is_dc3wy_profile_ || is_dc3dd_profile_) && disabled) {
                        if (b.state[2].valid) blit_chip(b.state[2], 255);
                        else if (b.state[0].valid) blit_chip(b.state[0], 115);
                        continue;
                    }
                    if ((dc2dm_ui_ || is_dc3pp_profile_) && disabled &&
                        (dc4_persistence_action(b.action) || b.action == ":qsave" || b.action == ":qload" ||
                         b.action == ":torisetu" || b.action == ":voice") && b.state[2].valid) {
                        // DC2DM / DC3PP disabled buttons reuse the dimmed state[2] icon without hover tooltips.
                        blit_chip(b.state[2], 255);
                        continue;
                    }
                    bool hover = !disabled && pointer_x_ >= b.x && pointer_x_ < b.x + b.w && pointer_y_ >= b.y && pointer_y_ < b.y + b.h;
                    const bool dc4_mode_lit = !ds && !dc2dm_ui_ && !dc2pc_ui_ && !dcpc_ui_ && !disabled &&
                        ((b.action == ":auto" && auto_mode_active_) ||
                         ((b.action == ":rapid" || b.action == ":skip") && skip_mode_active_));
                    int state = hover ? (pointer_down_ ? 2 : 1) : (dc4_mode_lit ? 1 : 0);
                    const size_t index = size_t(&b - buttons_.data());
                    if (dc2dm_ui_ && index < dc2dm_toolbar_.size()) {
                        const auto& chips = dc2dm_toolbar_[index].state[state].empty()
                            ? dc2dm_toolbar_[index].state[0] : dc2dm_toolbar_[index].state[state];
                        for (const auto& chip : chips) blit_chip(chip, 255);
                        continue;
                    }
                    draw_ui_button(b, state);
                }
            }
        } else {
            const UiButton& b = open_button_;
            bool hover = pointer_x_ >= b.x && pointer_x_ < b.x + b.w && pointer_y_ >= b.y && pointer_y_ < b.y + b.h;
            int state = hover ? (pointer_down_ ? 2 : 1) : 0;
            const UiChip* ch = b.state[state].valid ? &b.state[state] : (b.state[0].valid ? &b.state[0] : nullptr);
            if (ch && ch->valid) {
                blit_chip(*ch, 255);
            } else if (sheets_.find(37) != sheets_.end()) {
                UiChip fallback_chip;
                fallback_chip.dst_x = 1233;
                fallback_chip.dst_y = 695;
                fallback_chip.src_x = (state > 0) ? 1233 : 1186;
                fallback_chip.src_y = 367;
                fallback_chip.w = 47;
                fallback_chip.h = 25;
                fallback_chip.sheet = 37;
                fallback_chip.valid = true;
                blit_chip(fallback_chip, 255);
            }
        }
    }
    if (!dc2dm && !sidebar_visible_ && (!message_visible_ || (dc2dm_ui_ && current_line_.empty()))) {
        for (const UiButton& b : buttons_) {
            if (b.y < ui_bar_top_) {
                bool hover = !replay_action_disabled(b.action) && pointer_x_ >= b.x && pointer_x_ < b.x + b.w && pointer_y_ >= b.y && pointer_y_ < b.y + b.h;
                int state = hover ? (pointer_down_ ? 2 : 1) : 0;
                const UiChip* ch = b.state[state].valid ? &b.state[state] : &b.state[0];
                if (ch && ch->valid) blit_chip(*ch, 255);
            }
        }
    }
    if (sidebar_visible_) {
        if (dcpc_ui_ && dcpc_sidebar_background_.size() == frame_.size()) {
            frame_ = dcpc_sidebar_background_;
            if (variable(99, 10) != 0) {
                for (size_t i = 0; i < frame_.size(); i += 4)
                    for (int c = 0; c < 3; ++c) frame_[i + c] = uint8_t(3 * frame_[i + c] / 4);
            }
        }
        if (ds) for (const auto& chip : ds_upper_chips_) blit_chip(chip, 255);
        else blit_chip(sidebar_background_, 255);
        if (dcpc_ui_ && mes_.dialect != dc4::MesDialect::DCWS) draw_dcpc_sidebar_date();
        for (const auto& b : sidebar_buttons_) {
            const bool hover = pointer_x_ >= b.x && pointer_x_ < b.x + b.w &&
                               pointer_y_ >= b.y && pointer_y_ < b.y + b.h;
            const int state = hover ? (pointer_down_ ? 2 : 1) : 0;
            blit_chip(b.state[state].valid ? b.state[state] : b.state[0], 255);
        }
    } else if (waiting_for_choice() &&
               (message_visible_ || (!is_dc4_or_dc4ph_ && mes_.version != 0xAAB6 && mes_.version != 0xABB6))) {
        draw_choices();
    }
    if (ds && !current_line_.empty()) draw_dalsegno_confirmation();
    if (dc2pc || dcpc_ui_)
        clip_dc2pc_viewport(frame_);
    if (classic_presentation && !classic_held && !sidebar_visible_ && !reviewing_dialogue())
        dc2pc_displayed_frame_ = frame_;
}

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

std::vector<uint8_t> SceneRunner::capture_thumbnail(int width, int height) {
    if (width <= 0 || height <= 0 || width > kScreenW || height > kScreenH) return {};
    // draw refreshes scene_frame_ before applying the crossfade and message UI.
    // In particular, do not sample frame_ left over from the preceding dialogue.
    draw(0);
    if (scene_frame_.size() != size_t(kScreenW) * kScreenH * 4) return {};
    std::vector<uint8_t> thumb(size_t(width) * height * 4, 255);
    for (int y = 0; y < height; ++y) {
        const int y0 = y * kScreenH / height, y1 = (y + 1) * kScreenH / height;
        for (int x = 0; x < width; ++x) {
            const int x0 = x * kScreenW / width, x1 = (x + 1) * kScreenW / width;
            uint32_t sum[3] = {};
            for (int sy = y0; sy < y1; ++sy) for (int sx = x0; sx < x1; ++sx) {
                const auto* pixel = &scene_frame_[(size_t(sy) * kScreenW + sx) * 4];
                for (int c = 0; c < 3; ++c) sum[c] += pixel[c];
            }
            const uint32_t count = uint32_t((x1 - x0) * (y1 - y0));
            for (int c = 0; c < 3; ++c)
                thumb[(size_t(y) * width + x) * 4 + c] = uint8_t((sum[c] + count / 2) / count);
        }
    }
    return thumb;
}

bool SceneRunner::start_credits(uint32_t duration_ms) {
    credits_pages_.clear();
    credits_entries_.clear();
    credits_archive_.clear();
    const std::string path = resolve_asset(data_ + "/GRP/ED/ED.PCK");
    std::error_code error;
    const auto length = dc4::asset_length(path, error);
    if (error || length > 64 * 1024 * 1024 || length < 12 || !read_file(path, &credits_archive_)) {
        last_error_ = "missing or invalid ending credits ED.PCK";
        return false;
    }
    auto u32 = [&](size_t at) {
        const auto* p = credits_archive_.data() + at;
        return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
    };
    const uint32_t count = u32(0);
    if (!count || count > 512 || 4ull + uint64_t(count) * 8 > credits_archive_.size()) {
        last_error_ = "invalid ending credits page table";
        credits_archive_.clear();
        return false;
    }
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t offset = u32(4 + i * 8), size = u32(8 + i * 8);
        if (offset < 4 + count * 8 || offset > credits_archive_.size() || size < 20 || size > credits_archive_.size() - offset) {
            last_error_ = "ending credits page exceeds archive";
            credits_archive_.clear(); credits_entries_.clear();
            return false;
        }
        const auto* page = credits_archive_.data() + offset;
        const int width = page[8] | (page[9] << 8), height = page[10] | (page[11] << 8);
        if (std::memcmp(page, "CRXG", 4) || width != 1280 || (height != 720 && height != 721)) {
            last_error_ = "ending credits page must be a 1280x720 or 1280x721 CRX image";
            credits_archive_.clear(); credits_entries_.clear();
            return false;
        }
        credits_entries_.push_back({offset, size});
    }
    credits_elapsed_ms_ = 0;
    credits_scroll_ms_ = duration_ms;
    credits_duration_ms_ = duration_ms * (double(count - 1) / count) + 5000 + 200 * 1000.0 / 60;
    credits_active_ = true;
    return true;
}

void SceneRunner::draw_credits() {
    std::fill(frame_.begin(), frame_.end(), 0);
    for (size_t i = 3; i < frame_.size(); i += 4) frame_[i] = 255;
    // sub_459850: 720*page_count/duration pixels per millisecond, using
    // two adjacent 1280x720 pages. Only those two pages stay decoded.
    const double scroll_end = credits_scroll_ms_ * (double(credits_entries_.size() - 1) / credits_entries_.size());
    const double scroll = std::min(credits_elapsed_ms_, scroll_end) * (720.0 * credits_entries_.size()) / credits_scroll_ms_;
    const size_t first = size_t(scroll / 720);
    for (auto i = credits_pages_.begin(); i != credits_pages_.end();) {
        if (i->first < first || i->first > first + 1) i = credits_pages_.erase(i);
        else ++i;
    }
    for (size_t page = first; page <= first + 1 && page < credits_entries_.size(); ++page) {
        auto found = credits_pages_.find(page);
        if (found == credits_pages_.end()) {
            const auto entry = credits_entries_[page];
            Image decoded;
            CrxInfo info;
            if (!crx_decode(credits_archive_.data() + entry.first, entry.second, &decoded.rgba, &info, &last_error_)) continue;
            decoded.w = info.width; decoded.h = info.height;
            decoded.name = "ending credits";
            found = credits_pages_.emplace(page, std::move(decoded)).first;
        }
        const auto& image = found->second;
        blit(&frame_, kScreenW, kScreenH, 0, int(std::lround(double(page) * 720 - scroll)),
             image, float(kScreenW) / image.w, 255);
    }
    if (credits_elapsed_ms_ > scroll_end + 5000) {
        const double brightness = std::clamp(1.0 - (credits_elapsed_ms_ - scroll_end - 5000) / (200 * 1000.0 / 60), 0.0, 1.0);
        for (size_t i = 0; i < frame_.size(); i += 4)
            for (size_t c = 0; c < 3; ++c) frame_[i+c] = uint8_t(frame_[i+c] * brightness);
    }
}

bool SceneRunner::load_pck_effect(const std::string& rel) {
    effect_pck_.clear();
    std::string normalized = rel;
    std::replace(normalized.begin(), normalized.end(), '\\', '/');
    std::filesystem::path full = std::filesystem::path(data_) / "GRP";
    for (const auto& part : std::filesystem::path(normalized)) {
        const std::string resolved = find_file_ci(full.string(), part.string());
        full /= resolved.empty() ? part : std::filesystem::path(resolved);
    }
    if (!read_file(full.string(), &effect_pck_.archive)) {
        full = std::filesystem::path(data_);
        for (const auto& part : std::filesystem::path(normalized)) {
            const std::string resolved = find_file_ci(full.string(), part.string());
            full /= resolved.empty() ? part : std::filesystem::path(resolved);
        }
        if (!read_file(full.string(), &effect_pck_.archive)) {
            last_error_ = "cannot load effect pck: " + rel;
            return false;
        }
    }

    auto u32 = [&](size_t at) -> uint32_t {
        if (at + 4 > effect_pck_.archive.size()) return 0;
        const auto* p = effect_pck_.archive.data() + at;
        return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
    };

    const uint32_t count = u32(0);
    if (!count || count > 2000 || 4ull + uint64_t(count) * 8 > effect_pck_.archive.size()) {
        last_error_ = "invalid effect pck header";
        effect_pck_.clear();
        return false;
    }

    effect_pck_.entries.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t off = u32(4 + i * 8);
        uint32_t sz = u32(8 + i * 8);
        if (off + sz > effect_pck_.archive.size()) {
            last_error_ = "effect pck entry exceeds archive";
            effect_pck_.clear();
            return false;
        }
        effect_pck_.entries.emplace_back(off, sz);
    }
    effect_pck_.name = rel;
#ifdef __ANDROID__
    __android_log_print(ANDROID_LOG_INFO, "dc4_eff", "Loaded PCK effect: %s (%zu frames)", rel.c_str(), effect_pck_.entries.size());
#else
    printf("Loaded PCK effect: %s (%zu frames)\n", rel.c_str(), effect_pck_.entries.size());
#endif
    return true;
}

bool SceneRunner::decode_pck_frame(size_t index, Image* out) {
    if (index >= effect_pck_.entries.size()) return false;
    const auto& entry = effect_pck_.entries[index];
    if (entry.first + entry.second > effect_pck_.archive.size()) return false;
    const uint8_t* ptr = effect_pck_.archive.data() + entry.first;
    const size_t sz = entry.second;
    if (sz < 4) return false;

    if (std::memcmp(ptr, "CRXG", 4) == 0) {
        CrxInfo info;
        std::vector<uint8_t> rgba;
        std::string err;
        if (!crx_decode(ptr, sz, &rgba, &info, &err)) {
            return false;
        }
        out->w = info.width;
        out->h = info.height;
        out->rgba = std::move(rgba);
        out->name = effect_pck_.name;
        return true;
    }

    int w = 0, h = 0, channels = 0;
    stbi_uc* data = stbi_load_from_memory(ptr, int(sz), &w, &h, &channels, 4);
    if (!data) return false;

    out->w = w;
    out->h = h;
    out->rgba.resize(size_t(w) * h * 4);
    std::memcpy(out->rgba.data(), data, size_t(w) * h * 4);
    stbi_image_free(data);

    if (channels == 3) {
        for (size_t i = 0; i < out->rgba.size(); i += 4) {
            uint8_t r = out->rgba[i];
            uint8_t g = out->rgba[i + 1];
            uint8_t b = out->rgba[i + 2];
            out->rgba[i + 3] = std::max({r, g, b});
        }
    }
    out->name = effect_pck_.name;
    return true;
}

void SceneRunner::start_pck_effect(uint16_t w0, uint16_t w1, uint16_t w2) {
    if (!effect_pck_.valid() || !effects_enabled_) return;
    effect_pck_.active = true;
    effect_pck_.elapsed_ms = 0;
    effect_pck_.duration_ms = double(effect_pck_.entries.size()) * (1000.0 / 60.0);
    effect_pck_.current_frame = -1;
    effect_pck_.current_img = Image{};
    effect_pck_.x = int(int16_t(w0));
    effect_pck_.y = int(int16_t(w1));
    effect_pck_.loop = (is_dc4_or_dc4ph_ || w2 <= 2) ? 0 : int(w2);
    if (decode_pck_frame(0, &effect_pck_.current_img)) {
        effect_pck_.current_frame = 0;
        if (effect_pck_.current_img.w == kScreenW && effect_pck_.current_img.h == kScreenH) {
            effect_pck_.x = 0;
            effect_pck_.y = 0;
        }
    }
    scene_dirty_ = true;
#ifdef __ANDROID__
    __android_log_print(ANDROID_LOG_INFO, "dc4_eff", "Started PCK effect: %s (%zu frames, duration=%.1fms, loop=%d)",
                        effect_pck_.name.c_str(), effect_pck_.entries.size(), effect_pck_.duration_ms, effect_pck_.loop);
#else
    printf("Started PCK effect: %s (%zu frames, duration=%.1fms, loop=%d)\n",
           effect_pck_.name.c_str(), effect_pck_.entries.size(), effect_pck_.duration_ms, effect_pck_.loop);
#endif
}

void SceneRunner::update_pck_effect(double elapsed_ms) {
    if (!effect_pck_.active || !effect_pck_.valid()) return;
    effect_pck_.elapsed_ms += elapsed_ms;
    const size_t count = effect_pck_.entries.size();
    if (!count) {
        effect_pck_.active = false;
        return;
    }
    size_t target_frame = size_t(effect_pck_.elapsed_ms * 60.0 / 1000.0);
    if (target_frame >= count) {
        if (effect_pck_.loop > 1) {
            effect_pck_.loop--;
            effect_pck_.elapsed_ms -= double(count) * (1000.0 / 60.0);
            target_frame = size_t(effect_pck_.elapsed_ms * 60.0 / 1000.0) % count;
        } else {
            effect_pck_.active = false;
            effect_pck_.current_frame = -1;
            effect_pck_.current_img = Image{};
            scene_dirty_ = true;
            return;
        }
    }
    if (int(target_frame) != effect_pck_.current_frame) {
        if (decode_pck_frame(target_frame, &effect_pck_.current_img)) {
            effect_pck_.current_frame = int(target_frame);
            scene_dirty_ = true;
        }
    }
}

// Copies one chip out of its sheet and blits it at full alpha.
void SceneRunner::blit_chip(const UiChip& ch, int alpha) {
    const bool dc3_alpha = (dc4::is_dc3wy_version(mes_.version) || dc4::is_dc3dd_version(mes_.version)) &&
                           ch.sheet >= 128 && ch.sheet < 256;
    const bool ds_alpha = (dc4::is_dalsegno_version(mes_.version) && ch.sheet >= 128 && ch.sheet < 256) || dc3_alpha;
    const bool background = (mes_.dc2pc_story_controls || dc4::is_dc1_fandisk_dialect(mes_.dialect)) && ch.sheet == 0;
    const auto& images = background ? layers_ : sheets_;
    const int base_sheet = ds_alpha ? (ch.sheet & 127) : ch.sheet;
    auto it = images.find(background ? 1 : base_sheet);
    if (ds_alpha) {
        // DC3WY/DC3DD draw BG\BLACK at slot 144 (0x80|16) as a 50% dim scrim behind popups,
        // and CONFIGCHIP01 at slot 142 (0x80|14) as the live window-opacity preview box.
        const int chip_alpha = (dc3_alpha && base_sheet == 16) ? 128 : dalsegno_window_alpha();
        alpha = alpha * chip_alpha / 255;
    }
    if (it == images.end() || ch.w <= 0 || ch.h <= 0 || alpha <= 0) return;
    const Image& s = it->second;
    const bool narrow_viewport = dc2pc_ui_ || mes_.dc2pc_story_controls || dc4::is_dc1_dialect(mes_.dialect);
    const float scale = narrow_viewport ? 1.2f
        : (dc2dm_ui_ || mes_.dialect == dc4::MesDialect::ClassicDM || dc4::is_dc3_version(mes_.version)) ? 1.25f : 1.0f;
    const int dst_x = (narrow_viewport ? 160 : 0) + int(std::lround(ch.dst_x * scale));
    const int dst_y = int(std::lround(ch.dst_y * scale));
    if (ch.src_x >= 0 && ch.src_y >= 0 && ch.src_x + ch.w <= s.w && ch.src_y + ch.h <= s.h) {
        blit_subrect(&frame_, kScreenW, kScreenH, dst_x, dst_y, s, ch.src_x, ch.src_y, ch.w, ch.h, scale, alpha);
        return;
    }
    Image piece;
    piece.w = ch.w;
    piece.h = ch.h;
    piece.name = "chip";
    piece.rgba.assign(size_t(ch.w) * ch.h * 4, 0);
    for (int y = 0; y < ch.h; ++y) {
        if (ch.src_y + y < 0 || ch.src_y + y >= s.h) continue;
        const int left = std::max(0, -ch.src_x), right = std::min(ch.w, s.w - ch.src_x);
        if (left >= right) continue;
        memcpy(&piece.rgba[(size_t(y) * ch.w + left) * 4],
               &s.rgba[(size_t(ch.src_y + y) * s.w + ch.src_x + left) * 4], size_t(right - left) * 4);
    }
    blit(&frame_, kScreenW, kScreenH, dst_x, dst_y, piece, scale, alpha);
}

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

bool dcpc_history_has_text(const std::string& line) {
    const auto text = display_text(line, 22, false, false, true).text;
    return text.find_first_not_of(u" \t\r\n\u00A0\u3000") != std::u16string::npos;
}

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

void SceneRunner::dump_sprites() const {
    for (size_t i = 0; i < sprites_.size(); ++i) {
        const BstSprite& s = sprites_[i];
        if (!s.img.valid() && !s.visible) continue;
        printf("sprite %2zu %-28s %4dx%-4d scale %.2f cur(%d,%d) tgt(%d,%d) frame_c(%.0f,%.0f) z=%d %s\n",
               i, s.image.c_str(), s.img.w, s.img.h, s.scale, s.cur_x, s.cur_y,
               s.x, s.y, s.frame_cx, s.frame_cy, s.z, s.visible ? "" : "(hidden)");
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

bool SceneRunner::handle_slider_touch(int action, int x, int y, std::string* triggered_action) {
    if (dcpc_config_active()) return touch_dcpc_slider(action, x, y);
    if (!dc4::is_dalsegno_version(mes_.version) && !dc4::is_dc3_version(mes_.version)) return false;
    if (!ds_modal_buttons_.empty()) return false;
    if (dc3pp_pub_view_.active) return touch_dc3pp_pub_viewer(action, x, y, triggered_action);
    if (dc3pp_music_.active && touch_dc3pp_music(action, x, y, triggered_action)) return true;
    if (dc3dd_grid_.active && touch_dc3dd_grid(action, x, y, triggered_action)) return true;
    if (ds_music_active_ && touch_dalsegno_music_scroll(action, x, y)) return true;
    if (action == 3) {
        const bool captured = captured_slider_ >= 0;
        captured_slider_ = -1;
        scene_dirty_ = true;
        return captured;
    }
    const double slider_scale = is_dc3_profile_ ? 1.25 : 1.0;
    const auto slider_value_for = [&](const UiButton& b) {
        const int max_val = std::max(b.slider_count - 1, 1);
        const bool pp_bar = is_dc3pp_profile_ && b.slider_fill.valid && b.slider_fill.w > 6;
        const double left = (pp_bar ? b.slider_fill.dst_x + 3 : b.slider_left) * slider_scale;
        const double right = (pp_bar ? b.slider_fill.dst_x + b.slider_fill.w - 3 : b.slider_right) * slider_scale;
        return std::clamp(int(std::lround((double(x) - left) * max_val / (right - left))), 0, max_val);
    };
    if (action == 0) { // ACTION_DOWN
        if (is_dc3wy_profile_ || is_dc3dd_profile_) {
            for (size_t i = 0; i < buttons_.size(); ++i) {
                const auto& b = buttons_[i];
                if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) {
                    const bool has_caption = std::any_of(ds_captions_.begin(), ds_captions_.end(),
                        [&](const auto& cap) { return cap.button == int(i); });
                    if (has_caption) {
                        dc3_last_caption_button_ = int(i);
                        scene_dirty_ = true;
                    }
                    break;
                }
            }
        }
        for (size_t i = 0; i < buttons_.size(); ++i) {
            auto& b = buttons_[i];
            if (!b.is_slider || b.slider_right <= b.slider_left) continue;
            if (x >= b.x && x < b.x + b.w && y >= b.y - 12 && y < b.y + b.h + 12) {
                captured_slider_ = int(i);
                const int val = slider_value_for(b);
                vm_.write_variable(b.slider_bank, b.slider_index, val);
                if (b.slider_bank == 3 && b.slider_index == 41)
                    vm_.write_variable(94, vm_.read_variable(100, 55), val);
                sync_audio_from_slider(b.slider_bank, b.slider_index, val);
                scene_dirty_ = true;
                return true;
            }
        }
    } else if (action == 2) { // ACTION_MOVE
        if (captured_slider_ >= 0 && size_t(captured_slider_) < buttons_.size()) {
            auto& b = buttons_[size_t(captured_slider_)];
            const int val = slider_value_for(b);
            if (val != vm_.read_variable(b.slider_bank, b.slider_index)) {
                vm_.write_variable(b.slider_bank, b.slider_index, val);
                if (b.slider_bank == 3 && b.slider_index == 41)
                    vm_.write_variable(94, vm_.read_variable(100, 55), val);
                sync_audio_from_slider(b.slider_bank, b.slider_index, val);
                scene_dirty_ = true;
            }
            return true;
        }
    } else if (action == 1) { // ACTION_UP
        if (captured_slider_ >= 0 && size_t(captured_slider_) < buttons_.size()) {
            auto& b = buttons_[size_t(captured_slider_)];
            const int val = slider_value_for(b);
            vm_.write_variable(b.slider_bank, b.slider_index, val);
            if (b.slider_bank == 3 && b.slider_index == 41)
                vm_.write_variable(94, vm_.read_variable(100, 55), val);
            sync_audio_from_slider(b.slider_bank, b.slider_index, val);
            if (is_dc3pp_profile_ && !b.system_voice.empty()) {
                scene_audio_.play_system_voice(b.system_voice);
            }
            if (triggered_action && !b.action.empty()) {
                *triggered_action = b.action;
            }
            captured_slider_ = -1;
            scene_dirty_ = true;
            return true;
        }
    }
    return false;
}

void SceneRunner::sync_audio_from_slider(int bank, int index, int val) {
    if (!audio_) return;
    if (ds_music_active_ && bank == 99 && index == 189) {
        if (ds_music_has_title_ && variable(3, 11) == 0 && audio_->channel_playing(0)) {
            audio_->seek_channel_fraction(0, std::clamp(val / 99.0, 0.0, 0.995));
        }
        return;
    }
    if (dc4::is_dalsegno_version(mes_.version)) return;
    if (bank == 99) {
        const int scaled = is_dc3pp_profile_ ? (std::clamp(val, 0, 29) * 100 + 14) / 29 : val;
        if (index == 225) audio_->set_master_volume(val);
        else if (index == 7) audio_->set_user_volume(dc4::AudioGroup::Bgm, scaled);
        else if (index == 8) audio_->set_user_volume(dc4::AudioGroup::Se, scaled);
        else if (index == 9) audio_->set_user_volume(dc4::AudioGroup::Voice, scaled);
        else if (index == 207) audio_->set_movie_volume(val);
    }
}
}  // namespace dc4scene
