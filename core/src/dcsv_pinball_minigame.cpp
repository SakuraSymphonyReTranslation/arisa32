#include "arisa32/dcsv_pinball_minigame.h"
#include "arisa32/crx.h"
#include "arisa32/dc1_minigame_help.h"
#include "arisa32/resource.h"
#include "arisa32/scene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <fstream>

namespace dc4scene {
namespace {

constexpr int kNativeW = 800;
constexpr int kNativeH = 600;
constexpr int kPlayX = 160;
constexpr int kPlayY = 0;
constexpr int kPlayW = 960;
constexpr int kPlayH = 720;
constexpr float kScale = 1.2f;
constexpr float kPi = 3.14159265f;
constexpr float kBallRadius = 11.5f;
constexpr float kCollRadius = 6.5f; // mask_01/02 corridors are pre-padded (15..21px wide)
constexpr int kMaxRanking = 5;

struct SpriteRect {
    int x = 0, y = 0, w = 0, h = 0;
};

constexpr int kMaxMultiplier = 10;
constexpr int kMaxScore = 99999900; // 0x5F5E09C in DCSV.EXE
constexpr std::array<int, 10> kMultScoreThresholds = {
    0, 100000, 300000, 600000, 1100000, 1600000, 2200000, 2900000, 3700000, 4600000
};

// Exact sprite coordinates measured from decoded PIN\*.CRX sheets
constexpr SpriteRect kHudDigitRects[10] = {
    {0, 1198, 16, 23},   {20, 1198, 11, 23},  {34, 1198, 15, 23},  {51, 1198, 15, 23},
    {68, 1198, 16, 23},  {85, 1198, 15, 23},  {102, 1198, 16, 23}, {119, 1198, 15, 23},
    {136, 1198, 15, 23}, {153, 1198, 15, 23},
};
constexpr SpriteRect kHudMultLabelRect = {272, 1198, 102, 23};
constexpr SpriteRect kTitleDigitRects[10] = {
    {316, 104, 18, 24}, {341, 104, 12, 24}, {365, 104, 16, 24}, {389, 104, 16, 24},
    {411, 104, 17, 24}, {437, 104, 16, 24}, {460, 104, 16, 24}, {483, 104, 16, 24},
    {509, 104, 16, 24}, {533, 104, 16, 24},
};

// 15 DCSV Pinball cast voices inside VOICE.DAT (PIN/<dir>/pb_<code_ch>_<nn>.pcm)
struct PinVoiceActor {
    const char* dir;
    char code;
};
constexpr std::array<PinVoiceActor, 15> kPinVoiceActors = {{
    {"nemu", 'n'},    {"sakura", 's'},  {"moe", 'e'},     {"miharu", 'w'},  {"mako", 'm'},
    {"alice", 'a'},   {"nanako", 'g'},  {"tamaki", 't'},  {"izumiko", 'b'}, {"kudo", 'd'},
    {"kanae", 'l'},   {"yoriko", 'y'},  {"misaki", 'q'},  {"kasumi", 'r'},  {"suginami", 'o'},
}};

// Exact 10-frame bomb fuse burn + explosion strip in PIN/system_02.CRX (0x417B37..0x417CE1: y=1237, step=97)
constexpr int kBombFuseFrames = 10;
constexpr int kEscapeCooldownMs = 2000;
constexpr int kFuseDetonateDurationMs = 8000;

struct ScreenRect {
    int x = 0, y = 0, w = 0, h = 0;
    bool contains(int px, int py) const {
        return px >= x && py >= y && px < x + w && py < y + h;
    }
};

// Margin arcade buttons outside the 960x720 table.
// Top-left (x=0..160, y=0..225) stays empty for Android's floating Back/Sidemenu pills.
constexpr ScreenRect kBtnLeftFlip = {14, 430, 132, 260};
constexpr ScreenRect kBtnPause = {1134, 16, 132, 52};
constexpr ScreenRect kBtnEscape = {1134, 78, 132, 54};
constexpr ScreenRect kBtnHanabi = {1134, 140, 132, 86};
constexpr ScreenRect kBtnLaunch = {1134, 248, 132, 156};
constexpr ScreenRect kBtnRightFlip = {1134, 430, 132, 260};

// Title / Ranking / GameOver right-margin pad
constexpr ScreenRect kBtnMenuUp = {1144, 180, 112, 72};
constexpr ScreenRect kBtnMenuDown = {1144, 266, 112, 72};
constexpr ScreenRect kBtnMenuOk = {1144, 366, 112, 84};
constexpr ScreenRect kBtnMenuBack = {1144, 470, 112, 72};
constexpr ScreenRect kBtnHelpMargin = {14, 634, 132, 56};
constexpr ScreenRect kBtnHelpLang = {288, 126, 152, 46};
constexpr ScreenRect kBtnHelpClose = {546, 566, 188, 48};

int to_screen_x(float gx) { return kPlayX + int(std::lround(gx * kScale)); }
int to_screen_y(float gy) { return kPlayY + int(std::lround(gy * kScale)); }
int to_screen_size(float v) { return std::max(1, int(std::lround(v * kScale))); }

std::u16string ascii_u16(const std::string& s) {
    return std::u16string(s.begin(), s.end());
}

std::string format_score(int value) {
    const std::string raw = std::to_string(std::max(0, value));
    std::string out;
    out.reserve(raw.size() + raw.size() / 3);
    for (size_t i = 0; i < raw.size(); ++i) {
        if (i > 0 && (raw.size() - i) % 3 == 0) out.push_back(',');
        out.push_back(raw[i]);
    }
    return out;
}

void fill_rect(std::vector<uint8_t>& frame, int x, int y, int w, int h,
               uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    if (w <= 0 || h <= 0 || a == 0) return;
    const int x0 = std::max(0, x), y0 = std::max(0, y);
    const int x1 = std::min(kScreenW, x + w), y1 = std::min(kScreenH, y + h);
    for (int py = y0; py < y1; ++py) {
        uint8_t* row = frame.data() + size_t(py) * kScreenW * 4;
        for (int px = x0; px < x1; ++px) {
            uint8_t* d = row + size_t(px) * 4;
            if (a == 255) {
                d[0] = r; d[1] = g; d[2] = b; d[3] = 255;
            } else {
                const int inv = 255 - a;
                d[0] = uint8_t((r * a + d[0] * inv) / 255);
                d[1] = uint8_t((g * a + d[1] * inv) / 255);
                d[2] = uint8_t((b * a + d[2] * inv) / 255);
                d[3] = 255;
            }
        }
    }
}

void stroke_rect(std::vector<uint8_t>& frame, int x, int y, int w, int h,
                 uint8_t r, uint8_t g, uint8_t b, int thickness = 2) {
    fill_rect(frame, x, y, w, thickness, r, g, b);
    fill_rect(frame, x, y + h - thickness, w, thickness, r, g, b);
    fill_rect(frame, x, y, thickness, h, r, g, b);
    fill_rect(frame, x + w - thickness, y, thickness, h, r, g, b);
}

void fill_circle(std::vector<uint8_t>& frame, int cx, int cy, int rad,
                 uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255, bool clip_playfield = true) {
    if (rad <= 0 || a == 0) return;
    const int x_min = clip_playfield ? kPlayX : 0;
    const int x_max = clip_playfield ? (kPlayX + kPlayW) : kScreenW;
    const int x0 = std::max(x_min, cx - rad), x1 = std::min(x_max, cx + rad + 1);
    const int y0 = std::max(0, cy - rad), y1 = std::min(kScreenH, cy + rad + 1);
    const int r2 = rad * rad;
    for (int py = y0; py < y1; ++py) {
        const int dy = py - cy;
        uint8_t* row = frame.data() + size_t(py) * kScreenW * 4;
        for (int px = x0; px < x1; ++px) {
            const int dx = px - cx;
            if (dx * dx + dy * dy > r2) continue;
            uint8_t* d = row + size_t(px) * 4;
            if (a == 255) {
                d[0] = r; d[1] = g; d[2] = b; d[3] = 255;
            } else {
                const int inv = 255 - a;
                d[0] = uint8_t((r * a + d[0] * inv) / 255);
                d[1] = uint8_t((g * a + d[1] * inv) / 255);
                d[2] = uint8_t((b * a + d[2] * inv) / 255);
                d[3] = 255;
            }
        }
    }
}

void draw_capsule(std::vector<uint8_t>& frame, float x0, float y0, float x1, float y1,
                  float rad, uint8_t r, uint8_t g, uint8_t b, float tip_taper = 0.72f) {
    const int sx0 = to_screen_x(x0), sy0 = to_screen_y(y0);
    const int sx1 = to_screen_x(x1), sy1 = to_screen_y(y1);
    const int sr = to_screen_size(rad);
    const int steps = std::max(12, int(std::hypot(float(sx1 - sx0), float(sy1 - sy0)) / 2.2f));
    // Two-pass capsule so dark outline never stripes across the filled body
    for (int i = 0; i <= steps; ++i) {
        const float t = float(i) / float(steps);
        const int cx = int(std::lround(sx0 + (sx1 - sx0) * t));
        const int cy = int(std::lround(sy0 + (sy1 - sy0) * t));
        const int cur_r = std::max(2, int(std::lround(sr * (1.0f - tip_taper * t))));
        fill_circle(frame, cx, cy, cur_r + 2, 30, 24, 18, 255);
    }
    for (int i = 0; i <= steps; ++i) {
        const float t = float(i) / float(steps);
        const int cx = int(std::lround(sx0 + (sx1 - sx0) * t));
        const int cy = int(std::lround(sy0 + (sy1 - sy0) * t));
        const int cur_r = std::max(1, int(std::lround(sr * (1.0f - tip_taper * t))));
        fill_circle(frame, cx, cy, cur_r, r, g, b, 255);
    }
    fill_circle(frame, sx0, sy0, std::max(3, sr / 2), 255, 255, 255, 230);
}

void blit_scaled(std::vector<uint8_t>& frame, const Image& src,
                 SpriteRect sr, int dx, int dy, int dw, int dh,
                 uint8_t alpha_mul = 255, bool clip_playfield = true) {
    if (!src.valid() || sr.w <= 0 || sr.h <= 0 || dw <= 0 || dh <= 0 || alpha_mul == 0) return;
    const int clip_x0 = clip_playfield ? kPlayX : 0;
    const int clip_x1 = clip_playfield ? (kPlayX + kPlayW) : kScreenW;
    const int x0 = std::max(clip_x0, dx), y0 = std::max(0, dy);
    const int x1 = std::min(clip_x1, dx + dw), y1 = std::min(kScreenH, dy + dh);
    if (x0 >= x1 || y0 >= y1) return;

    for (int py = y0; py < y1; ++py) {
        const int sy = sr.y + (py - dy) * sr.h / dh;
        if (sy < 0 || sy >= src.h) continue;
        const uint8_t* srow = src.rgba.data() + size_t(sy) * src.w * 4;
        uint8_t* drow = frame.data() + size_t(py) * kScreenW * 4;
        for (int px = x0; px < x1; ++px) {
            const int sx = sr.x + (px - dx) * sr.w / dw;
            if (sx < 0 || sx >= src.w) continue;
            const uint8_t* s = srow + size_t(sx) * 4;
            const int a = (int(s[3]) * alpha_mul) / 255;
            if (a == 0) continue;
            uint8_t* d = drow + size_t(px) * 4;
            if (a == 255) {
                d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = 255;
            } else {
                const int inv = 255 - a;
                d[0] = uint8_t((s[0] * a + d[0] * inv) / 255);
                d[1] = uint8_t((s[1] * a + d[1] * inv) / 255);
                d[2] = uint8_t((s[2] * a + d[2] * inv) / 255);
                d[3] = 255;
            }
        }
    }
}

void blit_native(std::vector<uint8_t>& frame, const Image& src,
                 SpriteRect sr, float gx, float gy, uint8_t alpha_mul = 255) {
    blit_scaled(frame, src, sr, to_screen_x(gx), to_screen_y(gy),
                to_screen_size(float(sr.w)), to_screen_size(float(sr.h)), alpha_mul, true);
}

// Some CRX sheets encode unused canvas regions as opaque pure white (255,255,255).
void blit_scaled_keyed(std::vector<uint8_t>& frame, const Image& src,
                       SpriteRect sr, int dx, int dy, int dw, int dh,
                       uint8_t alpha_mul = 255, bool key_white = true,
                       bool clip_playfield = true) {
    if (!src.valid() || sr.w <= 0 || sr.h <= 0 || dw <= 0 || dh <= 0 || alpha_mul == 0) return;
    const int clip_x0 = clip_playfield ? kPlayX : 0;
    const int clip_x1 = clip_playfield ? (kPlayX + kPlayW) : kScreenW;
    const int x0 = std::max(clip_x0, dx), y0 = std::max(0, dy);
    const int x1 = std::min(clip_x1, dx + dw), y1 = std::min(kScreenH, dy + dh);
    if (x0 >= x1 || y0 >= y1) return;

    for (int py = y0; py < y1; ++py) {
        const int sy = sr.y + (py - dy) * sr.h / dh;
        if (sy < 0 || sy >= src.h) continue;
        const uint8_t* srow = src.rgba.data() + size_t(sy) * src.w * 4;
        uint8_t* drow = frame.data() + size_t(py) * kScreenW * 4;
        for (int px = x0; px < x1; ++px) {
            const int sx = sr.x + (px - dx) * sr.w / dw;
            if (sx < 0 || sx >= src.w) continue;
            const uint8_t* s = srow + size_t(sx) * 4;
            if (key_white && s[0] > 250 && s[1] > 250 && s[2] > 250) continue;
            const int a = (int(s[3]) * alpha_mul) / 255;
            if (a == 0) continue;
            uint8_t* d = drow + size_t(px) * 4;
            if (a == 255) {
                d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = 255;
            } else {
                const int inv = 255 - a;
                d[0] = uint8_t((s[0] * a + d[0] * inv) / 255);
                d[1] = uint8_t((s[1] * a + d[1] * inv) / 255);
                d[2] = uint8_t((s[2] * a + d[2] * inv) / 255);
                d[3] = 255;
            }
        }
    }
}

void blit_native_keyed(std::vector<uint8_t>& frame, const Image& src,
                       SpriteRect sr, float gx, float gy, uint8_t alpha_mul = 255) {
    blit_scaled_keyed(frame, src, sr, to_screen_x(gx), to_screen_y(gy),
                      to_screen_size(float(sr.w)), to_screen_size(float(sr.h)),
                      alpha_mul, true, true);
}

void blit_native_sized(std::vector<uint8_t>& frame, const Image& src,
                       SpriteRect sr, float gx, float gy, float gw, float gh,
                       uint8_t alpha_mul = 255, bool key_white = true) {
    blit_scaled_keyed(frame, src, sr, to_screen_x(gx), to_screen_y(gy),
                      to_screen_size(gw), to_screen_size(gh),
                      alpha_mul, key_white, true);
}

// Circularly clipped sprite blit for round festival bulbs (keeps bright white center, zero square white corners!)
void blit_native_round(std::vector<uint8_t>& frame, const Image& src,
                       SpriteRect sr, float cx, float cy, float diam, uint8_t alpha_mul = 255) {
    if (!src.valid() || sr.w <= 0 || sr.h <= 0 || diam <= 0.0f || alpha_mul == 0) return;
    const int dx = to_screen_x(cx - diam * 0.5f);
    const int dy = to_screen_y(cy - diam * 0.5f);
    const int dw = to_screen_size(diam);
    const int dh = to_screen_size(diam);
    if (dw <= 0 || dh <= 0) return;
    const float rcx = float(dx) + float(dw) * 0.5f;
    const float rcy = float(dy) + float(dh) * 0.5f;
    const float rad = float(std::min(dw, dh)) * 0.47f;
    const float r2 = rad * rad;
    const int x0 = std::max(kPlayX, dx), y0 = std::max(0, dy);
    const int x1 = std::min(kPlayX + kPlayW, dx + dw), y1 = std::min(kScreenH, dy + dh);
    for (int py = y0; py < y1; ++py) {
        const float fdy = float(py) + 0.5f - rcy;
        const int sy = sr.y + (py - dy) * sr.h / dh;
        if (sy < 0 || sy >= src.h) continue;
        const uint8_t* srow = src.rgba.data() + size_t(sy) * src.w * 4;
        uint8_t* drow = frame.data() + size_t(py) * kScreenW * 4;
        for (int px = x0; px < x1; ++px) {
            const float fdx = float(px) + 0.5f - rcx;
            if (fdx * fdx + fdy * fdy > r2) continue;
            const int sx = sr.x + (px - dx) * sr.w / dw;
            if (sx < 0 || sx >= src.w) continue;
            const uint8_t* s = srow + size_t(sx) * 4;
            const int a = (int(s[3]) * alpha_mul) / 255;
            if (a == 0) continue;
            uint8_t* d = drow + size_t(px) * 4;
            const int inv = 255 - a;
            d[0] = uint8_t((s[0] * a + d[0] * inv) / 255);
            d[1] = uint8_t((s[1] * a + d[1] * inv) / 255);
            d[2] = uint8_t((s[2] * a + d[2] * inv) / 255);
            d[3] = 255;
        }
    }
}

// Transforms dark-blue arrow triangles already baked in stage_01/02 into glowing neon green IN-PLACE
// (guarantees 0-pixel alignment mismatch and exact original triangle silhouettes!)
void glow_blue_triangles_in_place(std::vector<uint8_t>& frame, const Image& bg,
                                  int gx0, int gy0, int gw, int gh,
                                  int sy_w = 0, int sx_w = 0, int p_min = 0, int p_max = 0) {
    if (!bg.valid() || gw <= 0 || gh <= 0) return;
    const int sx0 = std::max(kPlayX, to_screen_x(float(gx0)));
    const int sy0 = std::max(0, to_screen_y(float(gy0)));
    const int sx1 = std::min(kPlayX + kPlayW, to_screen_x(float(gx0 + gw)));
    const int sy1 = std::min(kScreenH, to_screen_y(float(gy0 + gh)));
    for (int py = sy0; py < sy1; ++py) {
        const int by = std::clamp(int((py - kPlayY) / kScale), 0, bg.h - 1);
        const uint8_t* srow = bg.rgba.data() + size_t(by) * bg.w * 4;
        uint8_t* drow = frame.data() + size_t(py) * kScreenW * 4;
        for (int px = sx0; px < sx1; ++px) {
            const int bx = std::clamp(int((px - kPlayX) / kScale), 0, bg.w - 1);
            if (sy_w != 0) {
                const int p = sy_w * by + sx_w * bx;
                if (p < p_min || p > p_max) continue;
            }
            const uint8_t* s = srow + size_t(bx) * 4;
            const int r = s[0], g = s[1], b = s[2];
            if (b < 102 || b * 10 <= r * 19 || b * 10 <= g * 18) continue;
            uint8_t* d = drow + size_t(px) * 4;
            const int strength = std::clamp((b - 80) * 3, 195, 255);
            d[0] = uint8_t(std::min(255, (38 * strength + d[0] * (255 - strength)) / 255));
            d[1] = uint8_t(std::min(255, (255 * strength + d[1] * (255 - strength)) / 255));
            d[2] = uint8_t(std::min(255, (148 * strength + d[2] * (255 - strength)) / 255));
            d[3] = 255;
        }
    }
}
// Gently tones down only the bright pinkish-white hook neon pixels baked in stage_02
// without creating any dark rectangular patch over the starry purple sky.
void dim_baked_hook_neon(std::vector<uint8_t>& frame, const Image& bg) {
    if (!bg.valid()) return;
    const int sx0 = std::max(kPlayX, to_screen_x(186.0f));
    const int sy0 = std::max(0, to_screen_y(3.0f));
    const int sx1 = std::min(kPlayX + kPlayW, to_screen_x(226.0f));
    const int sy1 = std::min(kScreenH, to_screen_y(66.0f));
    for (int py = sy0; py < sy1; ++py) {
        const int by = std::clamp(int((py - kPlayY) / kScale), 0, bg.h - 1);
        const int fade = (by <= 54) ? 255 : std::max(0, ((66 - by) * 255) / 12);
        if (fade == 0) continue;
        const uint8_t* srow = bg.rgba.data() + size_t(by) * bg.w * 4;
        uint8_t* drow = frame.data() + size_t(py) * kScreenW * 4;
        for (int px = sx0; px < sx1; ++px) {
            const int bx = std::clamp(int((px - kPlayX) / kScale), 0, bg.w - 1);
            const uint8_t* s = srow + size_t(bx) * 4;
            const int r = s[0], g = s[1], b = s[2];
            // Only attenuate bright magenta/white hook glow; keep dark starry sky untouched!
            if (r < 115 || b < 115) continue;
            const int excess = std::clamp(((r + b) - 210) * 2, 0, 255);
            const int mix = (excess * fade) / 255;
            if (mix <= 0) continue;
            uint8_t* d = drow + size_t(px) * 4;
            const int inv = 255 - mix;
            d[0] = uint8_t((46 * mix + d[0] * inv) / 255);
            d[1] = uint8_t((24 * mix + d[1] * inv) / 255);
            d[2] = uint8_t((72 * mix + d[2] * inv) / 255);
            d[3] = 255;
        }
    }
}

void blit_native_green_triangle(std::vector<uint8_t>& frame, const Image& src,
                                SpriteRect sr, float gx, float gy, float gw, float gh) {
    if (!src.valid() || sr.w <= 0 || sr.h <= 0) return;
    const int dx = to_screen_x(gx), dy = to_screen_y(gy);
    const int dw = to_screen_size(gw), dh = to_screen_size(gh);
    if (dw <= 0 || dh <= 0) return;
    const int x0 = std::max(kPlayX, dx), y0 = std::max(0, dy);
    const int x1 = std::min(kPlayX + kPlayW, dx + dw), y1 = std::min(kScreenH, dy + dh);
    if (x0 >= x1 || y0 >= y1) return;

    for (int py = y0; py < y1; ++py) {
        const int sy = sr.y + (py - dy) * sr.h / dh;
        if (sy < 0 || sy >= src.h) continue;
        const uint8_t* srow = src.rgba.data() + size_t(sy) * src.w * 4;
        uint8_t* drow = frame.data() + size_t(py) * kScreenW * 4;
        for (int px = x0; px < x1; ++px) {
            const int sx = sr.x + (px - dx) * sr.w / dw;
            if (sx < 0 || sx >= src.w) continue;
            const uint8_t* s = srow + size_t(sx) * 4;
            if (s[3] < 20) continue;
            const int g_excess = int(s[1]) - int(s[0]);
            if (g_excess < 18) continue; // Skip purple disc & white background completely!
            const int a = std::min(255, g_excess * 3);
            uint8_t* d = drow + size_t(px) * 4;
            const int inv = 255 - a;
            d[0] = uint8_t(std::min(255, (s[0] * a + d[0] * inv) / 255 + (s[0] * a) / 700));
            d[1] = uint8_t(std::min(255, (s[1] * a + d[1] * inv) / 255 + (s[1] * a) / 420));
            d[2] = uint8_t(std::min(255, (s[2] * a + d[2] * inv) / 255 + (s[2] * a) / 600));
            d[3] = 255;
        }
    }
}
void blit_native_neon(std::vector<uint8_t>& frame, const Image& src,
                      SpriteRect sr, float gx, float gy, float gw, float gh,
                      uint8_t boost = 155, bool key_white = false) {
    if (!src.valid() || sr.w <= 0 || sr.h <= 0 || boost == 0) return;
    const int dx = to_screen_x(gx), dy = to_screen_y(gy);
    const int dw = to_screen_size(gw), dh = to_screen_size(gh);
    if (dw <= 0 || dh <= 0) return;
    const int x0 = std::max(kPlayX, dx), y0 = std::max(0, dy);
    const int x1 = std::min(kPlayX + kPlayW, dx + dw), y1 = std::min(kScreenH, dy + dh);
    if (x0 >= x1 || y0 >= y1) return;

    for (int py = y0; py < y1; ++py) {
        const int sy = sr.y + (py - dy) * sr.h / dh;
        if (sy < 0 || sy >= src.h) continue;
        const uint8_t* srow = src.rgba.data() + size_t(sy) * src.w * 4;
        uint8_t* drow = frame.data() + size_t(py) * kScreenW * 4;
        for (int px = x0; px < x1; ++px) {
            const int sx = sr.x + (px - dx) * sr.w / dw;
            if (sx < 0 || sx >= src.w) continue;
            const uint8_t* s = srow + size_t(sx) * 4;
            if (s[3] < 20) continue;
            if (key_white && s[0] > 250 && s[1] > 250 && s[2] > 250) continue;
            const int mul = (int(s[3]) * boost) / 255;
            uint8_t* d = drow + size_t(px) * 4;
            d[0] = uint8_t(std::min(255, int(d[0]) + (int(s[0]) * mul) / 255));
            d[1] = uint8_t(std::min(255, int(d[1]) + (int(s[1]) * mul) / 255));
            d[2] = uint8_t(std::min(255, int(d[2]) + (int(s[2]) * mul) / 255));
            d[3] = 255;
        }
    }
}

void stroke_circle(std::vector<uint8_t>& frame, int cx, int cy, int rad,
                   uint8_t r, uint8_t g, uint8_t b, int thickness = 2, uint8_t a = 255) {
    if (rad <= 0 || thickness <= 0 || a == 0) return;
    const int x0 = std::max(kPlayX, cx - rad - thickness);
    const int x1 = std::min(kPlayX + kPlayW, cx + rad + thickness + 1);
    const int y0 = std::max(0, cy - rad - thickness);
    const int y1 = std::min(kScreenH, cy + rad + thickness + 1);
    const int r_in = std::max(0, rad - thickness);
    const int r2_in = r_in * r_in;
    const int r2_out = rad * rad;
    for (int py = y0; py < y1; ++py) {
        const int dy = py - cy;
        uint8_t* row = frame.data() + size_t(py) * kScreenW * 4;
        for (int px = x0; px < x1; ++px) {
            const int dx = px - cx;
            const int d2 = dx * dx + dy * dy;
            if (d2 < r2_in || d2 > r2_out) continue;
            uint8_t* d = row + size_t(px) * 4;
            if (a == 255) {
                d[0] = r; d[1] = g; d[2] = b; d[3] = 255;
            } else {
                const int inv = 255 - a;
                d[0] = uint8_t((r * a + d[0] * inv) / 255);
                d[1] = uint8_t((g * a + d[1] * inv) / 255);
                d[2] = uint8_t((b * a + d[2] * inv) / 255);
                d[3] = 255;
            }
        }
    }
}

void draw_text(const FontRenderer* font, std::vector<uint8_t>& frame,
               const std::string& str, int x, int y, float size, uint32_t color = 0xFFFFFF) {
    if (!font || str.empty()) return;
    font->rasterize_line(dc1_utf8_to_u16(str), x, y + int(std::lround(size * 0.85f)), &frame,
                         kScreenW, kScreenH, size, color, false, 0, false);
}

void draw_text_centered(const FontRenderer* font, std::vector<uint8_t>& frame,
                        const std::string& str, int cx, int y, float size, uint32_t color = 0xFFFFFF) {
    if (!font || str.empty()) return;
    const auto u16 = dc1_utf8_to_u16(str);
    const int w = font->text_width(u16, size, false, false);
    font->rasterize_line(u16, cx - w / 2, y + int(std::lround(size * 0.85f)), &frame,
                         kScreenW, kScreenH, size, color, false, 0, false);
}

void draw_text_right(const FontRenderer* font, std::vector<uint8_t>& frame,
                     const std::string& str, int right_x, int y, float size, uint32_t color = 0xFFFFFF) {
    if (!font || str.empty()) return;
    const auto u16 = dc1_utf8_to_u16(str);
    const int w = font->text_width(u16, size, false, false);
    font->rasterize_line(u16, right_x - w, y + int(std::lround(size * 0.85f)), &frame,
                         kScreenW, kScreenH, size, color, false, 0, false);
}

void draw_panel_button(const FontRenderer* font, std::vector<uint8_t>& frame,
                       ScreenRect r, const std::string& label, const std::string& sub,
                       bool highlighted, uint8_t bg_r, uint8_t bg_g, uint8_t bg_b) {
    const uint8_t mul = highlighted ? 255 : 210;
    fill_rect(frame, r.x, r.y, r.w, r.h,
              uint8_t(bg_r * mul / 255), uint8_t(bg_g * mul / 255),
              uint8_t(bg_b * mul / 255), 235);
    stroke_rect(frame, r.x, r.y, r.w, r.h,
                highlighted ? 255 : 165, highlighted ? 235 : 190,
                highlighted ? 120 : 230, highlighted ? 3 : 2);
    const int cx = r.x + r.w / 2;
    if (sub.empty()) {
        draw_text_centered(font, frame, label, cx, r.y + (r.h - 24) / 2, 23.0f, 0xFFFFFF);
    } else {
        draw_text_centered(font, frame, label, cx, r.y + (r.h / 2) - 24, 24.0f, 0xFFFFFF);
        draw_text_centered(font, frame, sub, cx, r.y + (r.h / 2) + 8, 17.0f, 0xFFE680);
    }
}

bool load_pin_crx(const std::string& data_dir, const std::string& rel, Image* out) {
    if (!out || data_dir.empty() || rel.empty()) return false;
    *out = Image{};
    const std::string full = dc4::resolve_asset(data_dir + "/GRP/" + rel);
    std::vector<uint8_t> bytes;
    if (!dc4::read_asset(full, &bytes) || bytes.empty()) return false;
    dc4::CrxInfo info;
    std::string err;
    if (!dc4::crx_decode(bytes.data(), bytes.size(), &out->rgba, &info, &err)) return false;
    out->w = info.width;
    out->h = info.height;
    return out->valid();
}

enum class MaskKind {
    Open,
    Wall,
    ChuteWall,
    OneWayGate,
    HookGate,
    BombHole,
    Slingshot,
    KickbackLeft,
    KickbackRight,
    DropTarget0,
    DropTarget1,
    DropTarget2,
    Vortex,
    BonusHole,
    Skewer0,
    Skewer1,
    Skewer2,
    Skewer3,
    Rail0,
    Rail1,
    Rail2,
    Rail3,
    Rail4,
    MultLane,
};

MaskKind classify_mask_pixel(uint8_t r, uint8_t g, uint8_t b, int deck) {
    // White open playfield, pure magenta (#ff00ff) rollover zones (fans & right oval stall lights),
    // and cyan flipper sweep zones are ALL open pass-through!
    if (r > 235 && g > 235 && b > 235) return MaskKind::Open;
    if (r > 235 && g < 20 && b > 235) return MaskKind::Open;
    if (r < 25 && g > 160 && b > 210) return MaskKind::Open;
    if (r < 25 && g < 70 && b > 70 && b < 120 && deck == 0) return MaskKind::Open;

    if (deck == 0) {
        if (r > 210 && g < 30 && b < 55) return MaskKind::Slingshot;
        // Exact DCSV.EXE left (#e10057) & right (#970038) Dog Mascot kickback outlanes
        if (r > 195 && g < 25 && b > 65 && b < 110) return MaskKind::KickbackLeft;
        if (r > 125 && r < 180 && g < 25 && b > 40 && b < 78) return MaskKind::KickbackRight;
        if (r > 125 && r < 150 && g > 190 && b > 140 && b < 175) return MaskKind::DropTarget0;
        if (r > 155 && r < 185 && g > 200 && b > 140 && b < 175) return MaskKind::DropTarget1;
        if (r > 185 && r < 215 && g > 215 && b > 140 && b < 175) return MaskKind::DropTarget2;
        if (r > 55 && r < 190 && g < 110 && b > 45 && b < 175) return MaskKind::Vortex;
        if (r > 115 && r < 190 && std::abs(int(r) - int(g)) < 8 && std::abs(int(g) - int(b)) < 8) {
            return MaskKind::BonusHole;
        }
        return MaskKind::Wall;
    }

    // Deck 1 (upper table): bumpers, secret left bomb hole & curved right plunger chute
    if (r < 20 && g < 20 && b > 230) return MaskKind::ChuteWall;         // Blue curved right plunger ramp wall
    if (r > 80 && r < 105 && g > 45 && g < 70 && b < 35) return MaskKind::OneWayGate; // Top exit gate (x=495..511)
    if (r < 20 && g > 70 && g < 100 && b > 100 && b < 130) return MaskKind::HookGate; // #005572 salmon hook gate
    if (r > 50 && r < 75 && g < 30 && b > 110 && b < 140) return MaskKind::BombHole;  // #3d117b top-left bomb hole
    if (r > 90 && r < 126 && g < 20 && b < 30) return MaskKind::BombHole;             // #6c000e top-left bomb pocket
    if (r > 90 && r < 118 && g < 24 && b > 108 && b < 138) return MaskKind::Open;     // #66097b small marker near green hole
    if (r > 215 && g > 85 && g < 120 && b < 45) return MaskKind::Open;   // Center orange bumper
    if (r > 210 && g < 30 && b > 105 && b < 150) return MaskKind::Open;  // Top-left pink bumper
    if (r > 210 && g < 30 && b > 25 && b < 60) return MaskKind::Open;    // Top-right red bumper
    if (r < 30 && g > 235 && b < 30) return MaskKind::BonusHole;         // Bottom-right green hole
    if (r > 125 && r < 165 && g > 190 && b > 225) return MaskKind::Open; // Goldfish ramp interior
    // 5 curved sauce/rail neon sensors matching exact DCSV.EXE BGR checks at 0x414D9B..0x414EB9
    if (r < 20 && g > 68 && g < 92 && b > 65 && b < 88) return MaskKind::Rail0;       // #004e4b bottom rail
    if (r < 20 && g > 64 && g < 86 && b > 34 && b < 56) return MaskKind::Rail1;       // #004b2c
    if (r < 20 && g > 74 && g < 96 && b > 14 && b < 36) return MaskKind::Rail2;       // #005418
    if (r > 46 && r < 72 && g > 84 && g < 108 && b < 24) return MaskKind::Rail3;      // #3a5f0b
    if (r > 108 && r < 138 && g > 106 && g < 134 && b < 20) return MaskKind::Rail4;   // #7a7700 top rail
    // 4 left skewer lanes matching exact DCSV.EXE BGR checks at 0x414B57..0x414CBB
    if (r > 150 && r < 185 && g > 150 && g < 178 && b < 20) return MaskKind::Skewer0; // #a8a400 Yakitori
    if (r > 235 && g > 230 && b < 20) return MaskKind::Skewer1;                       // #f9f400 Squid
    if (r > 240 && g > 230 && b > 85 && b < 120) return MaskKind::Skewer2;            // #fdf666 Corn
    if (r > 240 && g > 235 && b > 140 && b < 175) return MaskKind::Skewer3;           // #fff99d Frankfurter
    if (r > 155 && g > 150 && b < 175) return MaskKind::Open;            // Other yellow lane accents
    if (r > 230 && g > 145 && b > 145) return MaskKind::Open;            // Pink ramp gates
    return MaskKind::Wall;
}

} // namespace

struct DcsvPinballMinigame::Impl {
    struct Bumper {
        float x = 0, y = 0, radius = 30.0f;
        int points = 1000;
        int flash_ms = 0;
        int sprite_kind = 0;
    };

    struct Flipper {
        float px = 0, py = 0, length = 96.0f;
        float rest_angle = 0.0f, active_angle = 0.0f;
        float angle = 0.0f, prev_angle = 0.0f;
        bool is_left = true;
    };

    struct PopupText {
        float x = 0, y = 0;
        int elapsed_ms = 0;
        int duration_ms = 800;
        std::string text;
        uint32_t color = 0xFFE680;
    };

    struct Spark {
        float x = 0, y = 0, vx = 0, vy = 0;
        int elapsed_ms = 0, duration_ms = 900;
        uint8_t r = 255, g = 220, b = 120;
        int size = 3;
    };

    struct Rocket {
        float x = 0, y = 0, target_y = 140.0f, vy = -8.5f;
        uint8_t r = 255, g = 180, b = 80;
    };

    std::string data_dir;
    std::string rank_path;
    uint32_t rng = 1;
    bool assets_loaded = false;

    Mode mode = Mode::Idle;
    Outcome outcome = Outcome::None;
    bool ranking_open = false;
    bool help_open = false;
    bool help_from_pause = false;
    Dc1HelpLang help_lang = Dc1HelpLang::En;
    bool paused = false;
    bool game_over = false;
    int menu_cursor = 0;

    // Gameplay state
    int score = 0;
    int balls_left = 3;
    int deck = 0; // 0 = lower (stage_01), 1 = upper (stage_02)
    int multiplier = 1;
    int matsuri_gauge = 0; // 0..100
    int wheel_lit_count = 0; // 0..14 character lights around center tomoe
    int hanabi_count = 0;
    int hanabi_bonus = 0;
    int hanabi_timer_ms = 0;
    int hanabi_auto_ms = 0;
    int title_anim_ms = 0;
    int title_firework_ms = 600;
    int anim_ms = 0;
    int banner_ms = 0;
    int banner_kind = 0; // 0 = none, 1 = READY, 2 = GO!, 3 = FAIL
    int slingshot_flash_ms = 0;
    int bomb_flash_ms = 0;
    int fuse_detonate_ms = 0;     // Counts down 4500->0 when Matsuri hits 100%, auto-detonating Hanabi!
    int fuse_tick_ms = 0;
    int bomb_exploding_ms = 0;    // 550ms explosion burst animation right before auto-Hanabi launch
    int hook_hits = 0;            // 0 = pink neon ON (closed), 1 = pink neon OFF (closed), 2 = pass-through
    int hook_cooldown_ms = 0;
    int octo_hold_ms = 0;         // 720ms octopus catch & mouth spit-out sequence on lower deck
    int octo_cooldown_ms = 0;
    bool octo_spit_fired = false;
    int poi_seq_ms = 0;           // 1350ms 3-hop goldfish poi animation on upper deck (DCSV.EXE 0x4176A2)
    int poi_seq_last_step = -1;
    int poi_restore_ms = 0;       // 1800ms progressive restore of ripped blue-star poi scoops
    int kuma_eat_ms = 0;          // 3240ms realistic roaring bear chomp -> "……" -> spit-out event (0x41DBC0)
    int kuma_eat_last_frame = -1;
    int big_bear_hits = 0;
    bool dog_left_active = false;  // Left outlane puppy kickback mascot (DCSV.EXE 0x4133C3: starts OFF!)
    bool dog_right_active = false; // Right outlane puppy kickback mascot (spawns on mult/target trigger!)
    int dog_left_jump_ms = 0;
    int dog_right_jump_ms = 0;
    int voice_cooldown_ms = 0;
    int utamaru_cooldown_ms = 0;
    int lower_bonus_side = 1;     // 0 = left koi BONUS, 1 = right koi BONUS
    int lower_top_bonus_side = 1; // 0 = top-left 3-takoyaki BONUS, 1 = top-right 3-triangle hole BONUS
    int upper_bonus_side = 0;     // 0 = top-left 4-triangle bomb/skewer BONUS, 1 = bottom-right 3-triangle cat BONUS
    bool ranking_recorded = false;

    // Ball & plunger physics
    float bx = 768.0f, by = 480.0f;
    float bvx = 0.0f, bvy = 0.0f;
    bool on_plunger = true;
    bool plunger_held = false;
    float plunger_charge = 0.0f;
    int hole_hold_ms = 0;
    float hole_eject_x = 0.0f, hole_eject_y = 0.0f;
    bool hole_use_eject_pos = false;
    float hole_eject_vx = 0.0f, hole_eject_vy = 0.0f;
    int stuck_ms = 0;
    float stuck_anchor_x = 768.0f, stuck_anchor_y = 480.0f;
    int escape_cooldown_ms = 0;
    int target_cooldown_ms = 0;
    int spinner_cooldown_ms = 0;
    int poi_cooldown_ms = 0;
    std::array<bool, 3> drop_targets = {false, false, false};
    std::array<bool, 4> fan_lit = {false, false, false, false};
    std::array<int, 4> fan_spin_ms = {0, 0, 0, 0};
    std::array<int, 4> fan_hit_cd_ms = {0, 0, 0, 0};
    std::array<bool, 3> spinner_lit = {false, false, false};
    std::array<bool, 3> poi_broken = {false, false, false};
    std::array<bool, 4> skewer_lit = {false, false, false, false};
    std::array<int, 4> skewer_sizzle_ms = {0, 0, 0, 0};
    std::array<int, 4> skewer_cooldown_ms = {0, 0, 0, 0};
    std::array<int, 5> rail_glow_ms = {0, 0, 0, 0, 0};
    std::array<int, 4> oval_glow_ms = {0, 0, 0, 0};
    std::array<int, 4> oval_hit_cd_ms = {0, 0, 0, 0};

    bool left_flip_down = false;
    bool right_flip_down = false;
    bool pointer_down = false;

    Flipper left_main{224.0f, 526.0f, 98.0f, 0.42f, -0.48f, 0.42f, 0.42f, true};
    Flipper right_main{514.0f, 526.0f, 98.0f, kPi - 0.42f, kPi + 0.48f, kPi - 0.42f, kPi - 0.42f, false};
    Flipper left_upper{216.0f, 492.0f, 92.0f, 0.08f, -0.58f, 0.08f, 0.08f, true};
    // Exact PC base value: Monaka bear bumpers = 3,000 * mult (0x4147F6 in DCSV.EXE)
    std::array<Bumper, 3> upper_bumpers = {{
        {286.0f, 226.0f, 30.0f, 3000, 0, 0},
        {424.0f, 226.0f, 28.0f, 3000, 0, 1},
        {355.0f, 356.0f, 44.0f, 3000, 0, 2},
    }};

    std::vector<PopupText> popups;
    std::vector<Spark> sparks;
    std::vector<Rocket> rockets;
    std::vector<RankingEntry> rankings;
    std::deque<std::string> se_queue;
    std::deque<std::string> voice_queue;

    Image title_bg, title_chip0, title_chip1;
    Image stage_01, stage_02, mask_01, mask_02;
    Image maturi_01, maturi_02;
    Image sys_01, sys_02, sys_03;

    uint32_t next_rand() {
        rng = rng * 1664525u + 1013904223u;
        return rng;
    }

    void queue_se(const char* name) {
        if (data_dir.empty() || !name) return;
        const std::string full = dc4::resolve_asset(data_dir + "/SE/" + name);
        if (dc4::asset_exists(full) && se_queue.size() < 8) se_queue.push_back(full);
    }

    void queue_voice_path(const std::string& rel_path, bool priority = false) {
        if (rel_path.empty()) return;
        if (!priority && voice_cooldown_ms > 0) return;
        if (voice_queue.size() >= 4) voice_queue.pop_front();
        voice_queue.push_back(rel_path);
        voice_cooldown_ms = priority ? 500 : 850;
    }

    void queue_pin_voice(int clip_a, int clip_b = -1, bool priority = false) {
        const auto& actor = kPinVoiceActors[next_rand() % kPinVoiceActors.size()];
        const int clip = (clip_b >= 0 && (next_rand() & 1)) ? clip_b : clip_a;
        char buf[64];
        std::snprintf(buf, sizeof(buf), "PIN/%s/pb_%c_%02d.pcm", actor.dir, actor.code, clip);
        queue_voice_path(buf, priority);
    }

    int current_bomb_fuse_frame() const {
        if (bomb_exploding_ms > 0) return 8 + ((anim_ms / 95) % 2);
        if (matsuri_gauge >= 100 && fuse_detonate_ms > 0) {
            const float progress = 1.0f - (float(fuse_detonate_ms) / float(kFuseDetonateDurationMs));
            return std::clamp(4 + int(progress * 4.0f), 4, 7);
        }
        if (bomb_flash_ms > 0) return std::min(7, 3 + ((anim_ms / 90) % 3));
        if (matsuri_gauge <= 0) return 0;
        return std::clamp((matsuri_gauge * 4) / 100, 1, 4);
    }

    void spawn_sizzle_sparks(float gx, float gy, int count = 10) {
        for (int i = 0; i < count && sparks.size() < 420; ++i) {
            const float vx = (float(int(next_rand() % 40) - 20)) * 0.08f;
            const float vy = -(1.2f + float(next_rand() % 20) * 0.09f);
            const bool steam = (i % 3 == 0);
            sparks.push_back({
                gx + float(int(next_rand() % 24) - 12),
                gy + float(int(next_rand() % 16) - 8),
                vx, vy, 0, steam ? 620 : 420,
                steam ? uint8_t(245) : uint8_t(255),
                steam ? uint8_t(245) : uint8_t(196 + (next_rand() % 55)),
                steam ? uint8_t(255) : uint8_t(70),
                steam ? 4 : 3
            });
        }
    }

    void seed_default_rankings() {
        if (!rankings.empty()) return;
        for (int i = 0; i < kMaxRanking; ++i) {
            rankings.push_back({50000 - i * 8000, std::max(0, 3 - i)});
        }
    }

    void load_rankings() {
        rankings.clear();
        if (!rank_path.empty()) {
            std::ifstream in(rank_path);
            RankingEntry e;
            while (in && (in >> e.score >> e.hanabi_count)) rankings.push_back(e);
        }
        seed_default_rankings();
        std::sort(rankings.begin(), rankings.end(),
                  [](const RankingEntry& a, const RankingEntry& b) { return a.score > b.score; });
        if (rankings.size() > kMaxRanking) rankings.resize(kMaxRanking);
    }

    void save_rankings() const {
        if (rank_path.empty()) return;
        std::error_code ec;
        const std::filesystem::path p(rank_path);
        if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
        std::ofstream out(rank_path, std::ios::trunc);
        if (!out) return;
        for (const auto& e : rankings) out << e.score << ' ' << e.hanabi_count << '\n';
    }

    void record_ranking() {
        if (ranking_recorded || score <= 0) return;
        ranking_recorded = true;
        rankings.push_back({score, hanabi_count});
        std::sort(rankings.begin(), rankings.end(),
                  [](const RankingEntry& a, const RankingEntry& b) { return a.score > b.score; });
        if (rankings.size() > kMaxRanking) rankings.resize(kMaxRanking);
        save_rankings();
    }

    void ensure_assets() {
        if (assets_loaded || data_dir.empty()) return;
        assets_loaded = true;
        load_pin_crx(data_dir, "PIN/PinTitleBack.CRX", &title_bg);
        load_pin_crx(data_dir, "PIN/PinTitlechip00.CRX", &title_chip0);
        load_pin_crx(data_dir, "PIN/PinTitlechip01.CRX", &title_chip1);
        load_pin_crx(data_dir, "PIN/stage_01.CRX", &stage_01);
        load_pin_crx(data_dir, "PIN/stage_02.CRX", &stage_02);
        load_pin_crx(data_dir, "PIN/mask_01.CRX", &mask_01);
        load_pin_crx(data_dir, "PIN/mask_02.CRX", &mask_02);
        load_pin_crx(data_dir, "PIN/maturi_mode_01.CRX", &maturi_01);
        load_pin_crx(data_dir, "PIN/maturi_mode_02.CRX", &maturi_02);
        load_pin_crx(data_dir, "PIN/system_01.CRX", &sys_01);
        load_pin_crx(data_dir, "PIN/system_02.CRX", &sys_02);
        load_pin_crx(data_dir, "PIN/system_03.CRX", &sys_03);
    }

    void place_ball_on_plunger() {
        deck = 0;
        bx = 768.0f;
        by = 478.0f;
        bvx = 0.0f;
        bvy = 0.0f;
        on_plunger = true;
        plunger_held = false;
        plunger_charge = 0.0f;
        hole_hold_ms = 0;
        hole_use_eject_pos = false;
        octo_hold_ms = 0;
        octo_spit_fired = false;
        poi_seq_ms = 0;
        poi_seq_last_step = -1;
        kuma_eat_ms = 0;
        kuma_eat_last_frame = -1;
        dog_left_jump_ms = 0;
        dog_right_jump_ms = 0;
        hook_hits = 0;
        stuck_ms = 0;
        stuck_anchor_x = bx;
        stuck_anchor_y = by;
        lower_bonus_side = int(next_rand() % 2);
        lower_top_bonus_side = int(next_rand() % 2);
        upper_bonus_side = int(next_rand() % 2);
    }

    void reset_game() {
        ensure_assets();
        score = 0;
        balls_left = 3;
        multiplier = 1;
        matsuri_gauge = 0;
        wheel_lit_count = 0;
        hanabi_count = 0;
        hanabi_bonus = 0;
        paused = false;
        game_over = false;
        ranking_recorded = false;
        drop_targets = {false, false, false};
        fan_lit = {false, false, false, false};
        fan_spin_ms = {0, 0, 0, 0};
        fan_hit_cd_ms = {0, 0, 0, 0};
        spinner_lit = {false, false, false};
        poi_broken = {false, false, false};
        skewer_lit = {false, false, false, false};
        skewer_sizzle_ms = {0, 0, 0, 0};
        skewer_cooldown_ms = {0, 0, 0, 0};
        rail_glow_ms = {0, 0, 0, 0, 0};
        oval_glow_ms = {0, 0, 0, 0};
        oval_hit_cd_ms = {0, 0, 0, 0};
        spinner_cooldown_ms = 0;
        poi_cooldown_ms = 0;
        poi_seq_ms = 0;
        poi_seq_last_step = -1;
        poi_restore_ms = 0;
        kuma_eat_ms = 0;
        kuma_eat_last_frame = -1;
        big_bear_hits = 0;
        dog_left_active = false;
        dog_right_active = false;
        dog_left_jump_ms = 0;
        dog_right_jump_ms = 0;
        utamaru_cooldown_ms = 0;
        slingshot_flash_ms = 0;
        bomb_flash_ms = 0;
        fuse_detonate_ms = 0;
        fuse_tick_ms = 0;
        bomb_exploding_ms = 0;
        hook_hits = 0;
        hook_cooldown_ms = 0;
        octo_hold_ms = 0;
        octo_cooldown_ms = 0;
        octo_spit_fired = false;
        voice_cooldown_ms = 0;
        escape_cooldown_ms = 0;
        popups.clear();
        sparks.clear();
        rockets.clear();
        voice_queue.clear();
        place_ball_on_plunger();
        banner_kind = 1;
        banner_ms = 1100;
    }

    void advance_wheel(int count = 1) {
        wheel_lit_count = std::min(14, wheel_lit_count + count);
    }

    void spawn_random_dog() {
        // Exact DCSV.EXE 0x416D97..0x416DD0: randomly spawns left or right puppy (fills other side if busy)
        if ((next_rand() & 1) == 0) {
            if (!dog_left_active) dog_left_active = true;
            else dog_right_active = true;
        } else {
            if (!dog_right_active) dog_right_active = true;
            else dog_left_active = true;
        }
    }

    void boost_multiplier(int delta, float gx, float gy) {
        if (multiplier >= kMaxMultiplier) return;
        multiplier = std::min(kMaxMultiplier, multiplier + delta);
        spawn_random_dog();
        if (popups.size() < 12) {
            popups.push_back({gx, gy - 20.0f, 0, 820, "x" + std::to_string(multiplier) + "!", 0xFFD760});
        }
    }

    void check_multiplier_threshold() {
        // Matches DCSV.EXE score table [0x464520] at 0x416D5C -> also spawns outlane puppy!
        for (int i = kMaxMultiplier - 1; i >= 1; --i) {
            if (score >= kMultScoreThresholds[size_t(i)] && multiplier <= i) {
                multiplier = std::min(kMaxMultiplier, i + 1);
                spawn_random_dog();
                return;
            }
        }
    }

    void add_raw_score(int pts, float gx, float gy, const std::string& label = {}, uint32_t col = 0xFFE680) {
        score = std::min(kMaxScore, score + pts);
        check_multiplier_threshold();
        if (popups.size() < 12) {
            const std::string txt = label.empty() ? ("+" + format_score(pts)) : (label + " +" + format_score(pts));
            popups.push_back({gx, gy, 0, 820, txt, col});
        }
    }

    void add_score(int pts, float gx, float gy, const std::string& label = {}, uint32_t col = 0xFFE680) {
        add_raw_score(pts * multiplier, gx, gy, label, col);
    }

    void charge_matsuri(int delta) {
        const int prev = matsuri_gauge;
        matsuri_gauge = std::min(100, matsuri_gauge + delta);
        if (prev < 100 && matsuri_gauge >= 100 && fuse_detonate_ms == 0 && bomb_exploding_ms == 0) {
            fuse_detonate_ms = kFuseDetonateDurationMs;
            fuse_tick_ms = 250;
            queue_se("se_sv_097.pcm");
            if (popups.size() < 12) {
                popups.push_back({110.0f, 68.0f, 0, 950, "FUSE LIT!", 0xFFE66D});
            }
        }
    }

    void spawn_firework_burst(float gx, float gy, int ring_count) {
        static const uint8_t palette[6][3] = {
            {255, 96, 132}, {255, 220, 72}, {92, 232, 255},
            {156, 255, 118}, {228, 128, 255}, {255, 152, 68}
        };
        const auto& c1 = palette[next_rand() % 6];
        const auto& c2 = palette[next_rand() % 6];
        for (int ring = 0; ring < ring_count; ++ring) {
            const int count = ring == 0 ? 28 : 18;
            const float spd = ring == 0 ? 4.4f : 2.5f;
            const auto& col = ring == 0 ? c1 : c2;
            for (int i = 0; i < count; ++i) {
                const float ang = (2.0f * kPi * float(i)) / float(count) + float(ring) * 0.14f;
                const float jitter = 0.86f + 0.28f * float(next_rand() % 100) / 100.0f;
                if (sparks.size() < 420) {
                    sparks.push_back({
                        gx, gy,
                        std::cos(ang) * spd * jitter,
                        std::sin(ang) * spd * jitter,
                        0, 880 + int(next_rand() % 320),
                        col[0], col[1], col[2], ring == 0 ? 4 : 3
                    });
                }
            }
        }
        queue_se("039.pcm");
    }

    void launch_rocket(float gx, float target_y) {
        static const uint8_t cols[4][3] = {{255, 120, 160}, {255, 224, 90}, {100, 235, 255}, {190, 140, 255}};
        const auto& c = cols[next_rand() % 4];
        rockets.push_back({gx, float(kNativeH - 12), target_y, -9.2f, c[0], c[1], c[2]});
        queue_se("018.pcm");
    }

    void trigger_escape_kick(bool manual) {
        if (on_plunger || hole_hold_ms > 0 || octo_hold_ms > 0 || poi_seq_ms > 0 || kuma_eat_ms > 0 ||
            mode != Mode::Playing || game_over) return;
        if (manual && escape_cooldown_ms > 0) return;

        // Right-side upper-deck pocket (between oval stall lights & goldfish poi ramp):
        // kick firmly up-left into the open center playfield so the ball escapes immediately!
        if (deck == 1 && bx > 495.0f && by > 160.0f && by < 490.0f) {
            bx = std::max(440.0f, bx - 16.0f);
            by = std::max(90.0f, by - 10.0f);
            bvx = -11.0f;
            bvy = -10.0f;
        } else {
            const float dir_x = (bx > 400.0f) ? -1.0f : 1.0f;
            bx = std::clamp(bx + dir_x * 10.0f, 36.0f, 730.0f);
            by = std::max(28.0f, by - 8.0f);
            bvx = dir_x * 8.5f;
            bvy = -10.5f;
        }
        stuck_ms = 0;
        stuck_anchor_x = bx;
        stuck_anchor_y = by;
        if (manual) {
            escape_cooldown_ms = kEscapeCooldownMs; // 2-second cooldown per user request
            queue_se("se_sv_094.pcm");
            if (popups.size() < 12) {
                popups.push_back({bx, by - 14.0f, 0, 560, "ESCAPE!", 0xFFE680});
            }
        }
    }

    void release_plunger() {
        if (!on_plunger) return;
        const float power = std::clamp(plunger_charge, 0.40f, 1.0f);
        on_plunger = false;
        plunger_held = false;
        plunger_charge = 0.0f;
        bvx = 0.0f;
        bvy = -(25.0f + power * 19.0f); // Strong PC-like launch (-25..-44) that rockets around upper stall arch
        queue_se("se_sv_106.pcm");      // Authentic DCSV.EXE 0x416EDC plunger SE
        queue_pin_voice(3, 4, true);    // Authentic DCSV.EXE 0x416EE1 character launch voice!
    }

    void trigger_hanabi_transition() {
        if (mode != Mode::Playing || game_over) return;
        matsuri_gauge = 0;
        fuse_detonate_ms = 0;
        bomb_exploding_ms = 0;
        left_flip_down = false;
        right_flip_down = false;
        plunger_held = false;
        queue_se("se_sv_101.pcm");
        outcome = Outcome::TriggerHanabi;
        mode = Mode::Idle;
    }

    // ---- Physics helpers ----

    MaskKind sample_mask(int x, int y, int cur_deck) const {
        const Image& m = (cur_deck == 0) ? mask_01 : mask_02;
        if (!m.valid()) {
            // Synthetic table bounds for headless tests when assets are absent.
            if (x < 24 || x > kNativeW - 24) return MaskKind::Wall;
            if (cur_deck == 1 && y < 24) return MaskKind::Wall;
            return MaskKind::Open;
        }
        if (x < 0 || x >= m.w) return MaskKind::Wall;
        // Upper deck has a solid top ceiling; lower deck transitions up through y < 0.
        if (y < 0) return (cur_deck == 1) ? MaskKind::Wall : MaskKind::Open;
        if (cur_deck == 1 && y < 6) return (x >= 496) ? MaskKind::ChuteWall : MaskKind::Wall;
        if (y >= m.h) return MaskKind::Open;
        // Plunger lane on lower deck (x=750..792): ignore gate line (y=368) and spring bands (y=494..565).
        if (cur_deck == 0 && x >= 750 && x <= 792 && y < 564) return MaskKind::Open;
        // Upper deck: 3 candy-apple spinner lanes are open rollover channels (only the 2 red apples are walls!)
        if (cur_deck == 1 && y >= 74 && y <= 126) {
            if (std::abs(x - 276) <= 19 || std::abs(x - 369) <= 19 || std::abs(x - 461) <= 19) {
                return MaskKind::Open;
            }
        }
        const uint8_t* p = m.rgba.data() + (size_t(y) * m.w + size_t(x)) * 4;
        const MaskKind kind = classify_mask_pixel(p[0], p[1], p[2], cur_deck);
        // Below the top-left bomb hole (y >= 166), let ejected balls drop freely into the skewer/rail lane!
        if (cur_deck == 1 && kind == MaskKind::BombHole && y >= 166) return MaskKind::Open;
        // Yellow/green accents outside the left behind-salmon lane (x > 200) are not skewer/rail triggers
        if (cur_deck == 1 && x > 200 &&
            (kind == MaskKind::Skewer0 || kind == MaskKind::Skewer1 ||
             kind == MaskKind::Skewer2 || kind == MaskKind::Skewer3 ||
             kind == MaskKind::Rail0 || kind == MaskKind::Rail1 ||
             kind == MaskKind::Rail2 || kind == MaskKind::Rail3 ||
             kind == MaskKind::Rail4)) {
            return MaskKind::Open;
        }
        return kind;
    }

    void step_flipper(Flipper& f, bool held, float step) {
        f.prev_angle = f.angle;
        const float target = held ? f.active_angle : f.rest_angle;
        const float speed = held ? 0.34f : 0.22f;
        const float diff = target - f.angle;
        if (std::abs(diff) <= speed * step) f.angle = target;
        else f.angle += (diff > 0 ? speed : -speed) * step;
    }

    void collide_flipper(const Flipper& f) {
        const float x1 = f.px + std::cos(f.angle) * f.length;
        const float y1 = f.py + std::sin(f.angle) * f.length;
        const float dx = x1 - f.px, dy = y1 - f.py;
        const float len2 = std::max(1.0f, dx * dx + dy * dy);
        const float t = std::clamp(((bx - f.px) * dx + (by - f.py) * dy) / len2, 0.0f, 1.0f);
        const float cx = f.px + dx * t, cy = f.py + dy * t;
        const float nx_raw = bx - cx, ny_raw = by - cy;
        const float dist = std::hypot(nx_raw, ny_raw);
        const float min_d = kBallRadius + 9.0f;
        if (dist >= min_d || dist < 0.001f) return;

        const float nx = nx_raw / dist, ny = ny_raw / dist;
        bx = cx + nx * (min_d + 0.5f);
        by = cy + ny * (min_d + 0.5f);

        const float ang_vel = f.angle - f.prev_angle;
        const bool swinging_up = f.is_left ? (ang_vel < -0.02f) : (ang_vel > 0.02f);
        const float vn = bvx * nx + bvy * ny;
        if (vn < 0.0f) {
            bvx -= 1.55f * vn * nx;
            bvy -= 1.55f * vn * ny;
        }
        if (swinging_up) {
            const float kick = 12.5f + 8.5f * t;
            bvx = nx * kick * 0.68f + (f.is_left ? 2.4f : -2.4f) * (t - 0.35f);
            bvy = -std::max(13.5f, std::abs(ny) * kick + 7.0f);
            queue_se("se_sv_090.pcm");
        }
    }

    void trigger_skewer_hit(size_t idx) {
        if (idx >= 4 || skewer_cooldown_ms[idx] > 0) return;
        static constexpr float kSkewerPos[4][2] = {{38.0f, 320.0f}, {52.0f, 400.0f}, {78.0f, 474.0f}, {124.0f, 542.0f}};
        static constexpr const char* kSkewerNames[4] = {"YAKITORI!", "IKA-YAKI!", "CORN!", "FRANK!"};
        skewer_cooldown_ms[idx] = 360;
        skewer_sizzle_ms[idx] = 950;
        const bool newly_lit = !skewer_lit[idx];
        skewer_lit[idx] = true;

        // Authentic DCSV.EXE 0x414B57..0x414D8E: frying/sizzling SE (se_sv_105.pcm) + 1,500 * mult!
        queue_se("se_sv_105.pcm");
        spawn_sizzle_sparks(kSkewerPos[idx][0], kSkewerPos[idx][1], 14);
        add_score(1500, kSkewerPos[idx][0] + 24.0f, kSkewerPos[idx][1] - 10.0f, kSkewerNames[idx], 0xFFC078);
        if (upper_bonus_side == 0) {
            add_score(1500, kSkewerPos[idx][0] + 24.0f, kSkewerPos[idx][1] - 32.0f, "BONUS!", 0x7CFFB2);
            upper_bonus_side = 1;
        }
        if (newly_lit) {
            charge_matsuri(3);
            advance_wheel(1);
            queue_pin_voice(10 + int(next_rand() % 9));
        }
        if (skewer_lit[0] && skewer_lit[1] && skewer_lit[2] && skewer_lit[3]) {
            skewer_lit = {false, false, false, false};
            add_score(5000, 90.0f, 390.0f, "STALL CLEAR!", 0xFFE680);
            charge_matsuri(12);
            queue_pin_voice(20, 30, true);
        }
    }

    void trigger_octopus_catch(size_t tako_idx) {
        if (octo_hold_ms > 0 || octo_cooldown_ms > 0) return;
        if (tako_idx < 3) drop_targets[tako_idx] = true;
        octo_hold_ms = 720;
        octo_cooldown_ms = 1400;
        octo_spit_fired = false;
        bx = 68.0f;
        by = 78.0f;
        bvx = 0.0f;
        bvy = 0.0f;
        lower_top_bonus_side = 1;
        add_score(5000, 128.0f, 110.0f, "TAKO BONUS!", 0x7CFFB2);
        charge_matsuri(10);
        advance_wheel(2);
        spawn_sizzle_sparks(108.0f, 108.0f, 14);
        queue_se("se_sv_109.pcm");
        queue_pin_voice(10 + int(next_rand() % 9), -1, true);
        if (drop_targets[0] && drop_targets[1] && drop_targets[2]) {
            drop_targets = {false, false, false};
            boost_multiplier(1, 132.0f, 92.0f);
            add_score(5000, 132.0f, 84.0f, "BONUS x" + std::to_string(multiplier), 0xFFD760);
            charge_matsuri(8);
        }
    }

    void handle_special_hit(MaskKind kind) {
        if (target_cooldown_ms > 0) return;
        if (kind == MaskKind::Slingshot) {
            // Exact PC value: Goldfish slingshots = 3,000 * mult (0x415D34..0x415E95)
            add_score(3000, bx, by);
            charge_matsuri(2);
            const int hit_side = (bx < 370.0f) ? 0 : 1;
            if (hit_side == lower_bonus_side) {
                add_score(3000, bx, by - 20.0f, "BONUS!", 0x7CFFB2);
                charge_matsuri(4);
                advance_wheel(1);
                lower_bonus_side = 1 - lower_bonus_side;
                queue_pin_voice(10 + int(next_rand() % 9));
            }
            slingshot_flash_ms = 180;
            target_cooldown_ms = 140;
            queue_se("se_sv_102.pcm");
            return;
        }
        if (kind == MaskKind::KickbackLeft || kind == MaskKind::KickbackRight) {
            const bool is_left = (kind == MaskKind::KickbackLeft);
            bool& dog_on = is_left ? dog_left_active : dog_right_active;
            int& dog_jump = is_left ? dog_left_jump_ms : dog_right_jump_ms;
            if (!dog_on) return;
            // Puppy jumps up & kicks the ball back into play (DCSV.EXE 0x41B01D..0x41B293)!
            dog_jump = 380;
            bvy = -16.5f;
            bvx = is_left ? 2.6f : -2.6f;
            by = std::min(by, 412.0f);
            add_score(1000, is_left ? 34.0f : 708.0f, 398.0f, "WAN! SAVE!", 0xFFE680);
            charge_matsuri(2);
            target_cooldown_ms = 320;
            spawn_sizzle_sparks(is_left ? 26.0f : 714.0f, 418.0f, 10);
            queue_se("se_sv_094.pcm");
            return;
        }
        if (kind == MaskKind::DropTarget0 || kind == MaskKind::DropTarget1 || kind == MaskKind::DropTarget2) {
            const size_t idx = size_t(int(kind) - int(MaskKind::DropTarget0));
            if (lower_top_bonus_side == 0 && octo_cooldown_ms == 0 && octo_hold_ms == 0) {
                trigger_octopus_catch(idx);
                return;
            }
            target_cooldown_ms = 180;
            if (drop_targets[idx]) return;
            drop_targets[idx] = true;
            add_score(2000, bx, by, "TAKOYAKI", 0x9EFFA8);
            charge_matsuri(4);
            advance_wheel(1);
            queue_se("se_sv_096.pcm");
            if (drop_targets[0] && drop_targets[1] && drop_targets[2]) {
                drop_targets = {false, false, false};
                boost_multiplier(1, bx, by);
                add_score(5000, bx, by - 18.0f, "BONUS x" + std::to_string(multiplier), 0xFFD760);
                charge_matsuri(8);
            }
            return;
        }
        if (kind == MaskKind::Skewer0 || kind == MaskKind::Skewer1 ||
            kind == MaskKind::Skewer2 || kind == MaskKind::Skewer3) {
            trigger_skewer_hit(size_t(int(kind) - int(MaskKind::Skewer0)));
            return;
        }
        if (kind == MaskKind::Vortex) {
            target_cooldown_ms = 320;
            add_score(3000, 370.0f, 180.0f, "MATSURI", 0xF0A8FF);
            charge_matsuri(6);
            advance_wheel(2);
            // Re-arm one missing guard dog on Vortex hit!
            if (!dog_left_active) dog_left_active = true;
            else if (!dog_right_active) dog_right_active = true;
            queue_se("se_sv_109.pcm");
            return;
        }
        if (kind == MaskKind::BombHole && !on_plunger) {
            // Top-left bomb bonus hole behind salmon -> lights fuse & drops cleanly down the 4 sizzling skewers!
            hole_hold_ms = 380;
            bomb_flash_ms = 650;
            hole_use_eject_pos = true;
            hole_eject_x = 44.0f;
            hole_eject_y = 188.0f;
            hole_eject_vx = -0.6f;
            hole_eject_vy = 9.4f;
            bx = 46.0f;
            by = 104.0f;
            bvx = 0.0f;
            bvy = 0.0f;
            const int base = (upper_bonus_side == 0) ? 5000 : 3000;
            add_score(base, 64.0f, 108.0f, "BOMB BONUS!", 0x7CFFB2);
            if (upper_bonus_side == 0) upper_bonus_side = 1;
            charge_matsuri(18);
            advance_wheel(2);
            target_cooldown_ms = 650;
            spawn_sizzle_sparks(54.0f, 44.0f, 18);
            queue_se("se_sv_097.pcm");
            queue_pin_voice(5, 21, true);
            return;
        }
        if (kind == MaskKind::BonusHole && !on_plunger) {
            if (deck == 1 && poi_seq_ms == 0) {
                // Upper-deck bottom-right hole below the water pool -> authentic 3-hop Goldfish Poi sequence!
                poi_seq_ms = 1350;
                poi_seq_last_step = -1;
                poi_restore_ms = 0;
                poi_broken = {false, false, false};
                bx = 592.0f;
                by = 476.0f;
                bvx = 0.0f;
                bvy = 0.0f;
                const bool cat_bonus = (upper_bonus_side == 1);
                add_score(cat_bonus ? 5000 : 1000, 580.0f, 464.0f,
                          cat_bonus ? "POI BONUS!" : "POI HOLE!", 0x7CFFB2);
                if (cat_bonus) upper_bonus_side = 0;
                charge_matsuri(12);
                advance_wheel(2);
                target_cooldown_ms = 700;
                queue_se("se_sv_109.pcm");
                queue_voice_path("PIN/utamaru/pb_u_05.pcm", true);
                return;
            }
            hole_hold_ms = 360;
            hole_use_eject_pos = false;
            hole_eject_vx = bx > 400.0f ? -6.5f : 6.5f;
            hole_eject_vy = 5.5f;
            bvx = 0.0f;
            bvy = 0.0f;
            const bool lower_hole_bonus = (deck == 0 && lower_top_bonus_side == 1);
            const int base = lower_hole_bonus ? 5000 : (matsuri_gauge >= 50 ? 1000 : 500);
            add_score(base, bx, by, lower_hole_bonus ? "HOLE BONUS!" : "HOLE", 0x7CFFB2);
            if (lower_hole_bonus) {
                lower_top_bonus_side = 0;
                queue_pin_voice(10 + int(next_rand() % 9));
            }
            charge_matsuri(8);
            advance_wheel(1);
            target_cooldown_ms = 550;
            queue_se("se_sv_109.pcm");
        }
    }

    void check_rollover_zones() {
        if (deck == 0) {
            // 4 lower-deck 祭 fan return lanes (inner 1,2 = RED spinning fans; pass-through when already lit!)
            static constexpr float kFanX[4] = {26.0f, 92.0f, 652.0f, 712.0f};
            for (size_t i = 0; i < 4; ++i) {
                if (fan_hit_cd_ms[i] > 0) continue;
                if (std::hypot(bx - kFanX[i], by - 332.0f) >= 26.0f) continue;
                fan_hit_cd_ms[i] = 360;
                const bool is_red_fan = (i == 1 || i == 2);
                if (!fan_lit[i]) {
                    fan_lit[i] = true;
                    fan_spin_ms[i] = 950;
                    boost_multiplier(1, kFanX[i], 320.0f);
                    charge_matsuri(3);
                    advance_wheel(1);
                    queue_se("se_sv_094.pcm");
                    if (is_red_fan && bvy > 1.5f) {
                        // First hit on unlit red fan lights it up & spins it with a light bounce
                        bvy = -std::clamp(bvy * 0.55f, 4.5f, 9.0f);
                    }
                } else {
                    // Already lit fan: ball passes smoothly right through while fan spins top-to-bottom!
                    fan_spin_ms[i] = 1150;
                    add_score(1000, kFanX[i], 320.0f, "MATSURI", 0xFFD2E4);
                    queue_se("se_sv_094.pcm");
                }
                if (fan_lit[0] && fan_lit[1] && fan_lit[2] && fan_lit[3]) {
                    fan_lit = {false, false, false, false};
                    dog_left_active = true;
                    dog_right_active = true;
                    add_score(5000, 370.0f, 280.0f, "FAN BONUS", 0xFFE680);
                    charge_matsuri(8);
                }
                return;
            }
            return;
        }

        // Upper deck: 4 behind-the-salmon food skewers (Yakitori, Squid, Corn, Frankfurter)
        static constexpr float kSkewerPos[4][2] = {{38.0f, 320.0f}, {52.0f, 400.0f}, {78.0f, 474.0f}, {124.0f, 542.0f}};
        for (size_t i = 0; i < 4; ++i) {
            if (skewer_cooldown_ms[i] == 0 && std::hypot(bx - kSkewerPos[i][0], by - kSkewerPos[i][1]) < 32.0f) {
                trigger_skewer_hit(i);
                return;
            }
        }

        // Upper deck: 4 right-side oval stall lights along the curved lane (pass-through rollovers!)
        static constexpr float kOvalPos[4][2] = {{598.0f, 214.0f}, {642.0f, 272.0f}, {664.0f, 336.0f}, {656.0f, 402.0f}};
        for (size_t i = 0; i < 4; ++i) {
            if (oval_hit_cd_ms[i] == 0 && std::hypot(bx - kOvalPos[i][0], by - kOvalPos[i][1]) < 28.0f) {
                oval_hit_cd_ms[i] = 420;
                oval_glow_ms[i] = 900;
                add_score(1000, kOvalPos[i][0] - 10.0f, kOvalPos[i][1] - 10.0f, "STALL", 0xFFE08C);
                charge_matsuri(2);
                queue_se("se_sv_092.pcm");
            }
        }

        // Upper deck: 3 candy-apple spinner circles (1,500 * mult each, 0x414B6F..0x414C52)
        if (spinner_cooldown_ms == 0) {
            static constexpr float kSpinX[3] = {276.5f, 369.5f, 461.5f};
            for (size_t i = 0; i < 3; ++i) {
                if (std::hypot(bx - kSpinX[i], by - 105.5f) < 24.0f) {
                    spinner_cooldown_ms = 320;
                    spinner_lit[i] = true;
                    add_score(1500, kSpinX[i], 96.0f, "SPIN", 0xFF9E9E);
                    charge_matsuri(2);
                    queue_se("se_sv_092.pcm");
                    if (spinner_lit[0] && spinner_lit[1] && spinner_lit[2]) {
                        spinner_lit = {false, false, false};
                        add_score(5000, 370.0f, 82.0f, "APPLE BONUS", 0xFFE680);
                        advance_wheel(2);
                        charge_matsuri(8);
                    }
                    return;
                }
            }
        }

        // Upper deck: 3 goldfish poi drop targets (exact DCSV.EXE scoop centers: bottom, middle, top)
        if (poi_cooldown_ms == 0 && poi_seq_ms == 0) {
            static constexpr float kPoiX[3] = {616.0f, 602.0f, 544.0f};
            static constexpr float kPoiY[3] = {445.0f, 346.0f, 268.0f};
            for (size_t i = 0; i < 3; ++i) {
                if (!poi_broken[i] && std::hypot(bx - kPoiX[i], by - kPoiY[i]) < 26.0f) {
                    poi_cooldown_ms = 300;
                    poi_broken[i] = true;
                    add_score(2000, kPoiX[i], kPoiY[i], "POI", 0x99EEFF);
                    charge_matsuri(3);
                    advance_wheel(1);
                    queue_se("se_sv_096.pcm");
                    if (poi_broken[0] && poi_broken[1] && poi_broken[2]) {
                        poi_restore_ms = 1600;
                        add_score(5000, 560.0f, 320.0f, "GOLDFISH!", 0xFFE680);
                        charge_matsuri(8);
                        queue_voice_path("PIN/utamaru/pb_u_05.pcm");
                    }
                    return;
                }
            }
        }

        // Upper deck: Utamaru stall target (random 500..2,000 matching DCSV.EXE 0x41740E)
        if (utamaru_cooldown_ms == 0 && std::hypot(bx - 524.0f, by - 462.0f) < 28.0f) {
            static constexpr int kStallPrizes[6] = {500, 750, 1000, 1250, 1500, 2000};
            utamaru_cooldown_ms = 420;
            const int prize = kStallPrizes[next_rand() % 6];
            add_raw_score(prize, 524.0f, 444.0f, "UTAMARU", 0xF4B8FF);
            if (upper_bonus_side == 1) {
                add_score(1500, 524.0f, 422.0f, "BONUS!", 0x7CFFB2);
                upper_bonus_side = 0;
            }
            charge_matsuri(2);
            queue_se("se_sv_109.pcm");
            queue_voice_path("PIN/utamaru/pb_u_05.pcm");
        }
    }

    void step_ball_substep(float sub_step) {
        if (hole_hold_ms > 0 || octo_hold_ms > 0 || poi_seq_ms > 0 || kuma_eat_ms > 0) return;

        // Gravity & subtle air damping
        bvy += 0.24f * sub_step;
        bvx *= std::pow(0.9992f, sub_step);
        bvy *= std::pow(0.9992f, sub_step);

        // Keep ball inside right plunger lane while shooting upward on Lower Deck
        if (deck == 0 && bx > 744.0f && bvy < 0.0f) {
            bx = std::clamp(bx, 762.0f, 778.0f);
        }

        // Upper deck right kiosk/oval-light curved lane: ensure smooth downward roll and
        // clean down-left exit out of the bottom stall pocket (never wedges at bottom kiosk!)
        if (deck == 1 && bx > 578.0f && bx < 736.0f && by > 180.0f && by < 535.0f) {
            if (by > 442.0f && bx > 625.0f) {
                bvx -= 0.85f * sub_step;
                bvy += 0.55f * sub_step;
                if (std::hypot(bvx, bvy) < 6.5f) {
                    bvx = std::min(bvx, -5.2f);
                    bvy = std::max(bvy, 4.2f);
                }
            } else if (std::hypot(bvx, bvy) < 4.0f) {
                bvy += 0.45f * sub_step;
                bvx += (by > 350.0f ? -0.35f : 0.15f) * sub_step;
            }
        }

        // Clamp max speed so ball never tunnels (higher ceiling in plunger lane/chute for full PC power)
        const bool in_launch_chute = (deck == 0 && bx > 744.0f && bvy < 0.0f) ||
                                     (deck == 1 && bx > 490.0f && by < 360.0f && bvy < 4.0f);
        const float max_spd = in_launch_chute ? 46.0f : 26.0f;
        const float spd = std::hypot(bvx, bvy);
        if (spd > max_spd) {
            bvx = (bvx / spd) * max_spd;
            bvy = (bvy / spd) * max_spd;
        }
        bx += bvx * sub_step;
        by += bvy * sub_step;

        // Seamless two-deck vertical transitions (stage_01 <-> stage_02)
        if (deck == 0 && by < 6.0f && bvy < 0.0f) {
            deck = 1;
            by = float(kNativeH - 14);
            if (bx > 736.0f) {
                // Smooth guide from right plunger lane into upper stall chute preserving full speed
                bx = 768.0f;
                bvy = std::min(bvy, -24.0f);
            }
            return;
        }
        if (deck == 1 && by > float(kNativeH - 4) && bvy > 0.0f) {
            deck = 0;
            by = 10.0f;
            if (bx > 730.0f) bx = 700.0f;
            return;
        }

        // Keep ball cleanly below the upper deck ceiling so fast launches curve left through the exit gate
        if (deck == 1 && by < kBallRadius + 4.0f) {
            by = kBallRadius + 4.0f;
            if (bvy < 0.0f) {
                if (bx > 495.0f) {
                    const float spd_top = std::hypot(bvx, bvy);
                    bvx = -std::max(12.0f, spd_top * 0.92f);
                    bvy = 1.2f;
                } else {
                    bvy = -bvy * 0.5f;
                }
            }
        }

        // Upper-deck 3 round festival bumpers (big center bear can trigger the Real Kuma eat easter egg!)
        if (deck == 1) {
            for (auto& bmp : upper_bumpers) {
                const float dx = bx - bmp.x, dy = by - bmp.y;
                const float dist = std::hypot(dx, dy);
                const float min_d = kBallRadius + bmp.radius;
                if (dist < min_d && dist > 0.001f) {
                    if (bmp.sprite_kind == 2 && kuma_eat_ms == 0) {
                        ++big_bear_hits;
                        if (big_bear_hits >= 6 || (big_bear_hits >= 3 && (next_rand() % 10) == 0)) {
                            // Trigger iconic Real Kuma eat -> "……" -> "ガァ……？" -> spit-out event!
                            big_bear_hits = 0;
                            kuma_eat_ms = 3240; // 27 frames x 120ms matching DCSV.EXE 0x41DBC0..0x41DEC8
                            kuma_eat_last_frame = -1;
                            bx = 358.0f;
                            by = 360.0f;
                            bvx = 0.0f;
                            bvy = 0.0f;
                            queue_se("se_sv_092.pcm");
                            queue_pin_voice(5, 21, true);
                            return;
                        }
                    }
                    const float nx = dx / dist, ny = dy / dist;
                    bx = bmp.x + nx * (min_d + 1.0f);
                    by = bmp.y + ny * (min_d + 1.0f);
                    bvx = nx * 9.8f;
                    bvy = ny * 9.8f;
                    bmp.flash_ms = 180;
                    add_score(bmp.points, bmp.x, bmp.y - 24.0f);
                    charge_matsuri(2);
                    queue_se("se_sv_092.pcm");
                }
            }
        }

        // Flipper collisions
        if (deck == 0) {
            collide_flipper(left_main);
            collide_flipper(right_main);
        } else {
            collide_flipper(left_upper);
        }

        // Mask perimeter sampling for accurate wall & target collision
        float nx_sum = 0.0f, ny_sum = 0.0f;
        int hit_walls = 0;
        bool hit_chute = false;
        MaskKind special = MaskKind::Open;
        constexpr int kSamples = 12;
        for (int i = 0; i < kSamples; ++i) {
            const float ang = (2.0f * kPi * float(i)) / float(kSamples);
            const int sx = int(std::lround(bx + std::cos(ang) * kCollRadius));
            const int sy = int(std::lround(by + std::sin(ang) * kCollRadius));
            const MaskKind k = sample_mask(sx, sy, deck);
            if (k == MaskKind::Open) continue;
            // Top-right one-way exit gate on upper deck: let ball launching left pass freely!
            if (k == MaskKind::OneWayGate && bvx < 0.0f) continue;
            // Fishing hook gate (#005572) at top of salmon (matching PC DCSV.EXE 0x41D40E):
            // Hit #1 turns the pink neon OFF (in place, bouncing ball back); Hit #2 lets ball pass right through!
            if (k == MaskKind::HookGate) {
                if (hook_hits >= 2) {
                    if (bvx < 0.0f) bvx = std::min(bvx, -5.5f);
                    continue;
                }
                if (hook_hits == 1 && hook_cooldown_ms == 0) {
                    hook_hits = 2;
                    hook_cooldown_ms = 500;
                    queue_se("se_sv_099.pcm");
                    add_score(2000, 196.0f, 52.0f, "HOOK OPEN!", 0x99F6FF);
                    spawn_sizzle_sparks(198.0f, 36.0f, 10);
                    charge_matsuri(5);
                    if (bvx < 0.0f) {
                        bvx = std::min(bvx, -6.5f);
                        bvy = std::clamp(bvy, 1.8f, 5.2f);
                    }
                    continue;
                }
                if (hook_hits == 0 && hook_cooldown_ms == 0) {
                    hook_hits = 1;
                    hook_cooldown_ms = 360;
                    queue_se("se_sv_099.pcm");
                    add_score(1000, 196.0f, 52.0f, "HOOK 1/2!", 0xFFB0E0);
                    spawn_sizzle_sparks(198.0f, 46.0f, 8);
                }
                nx_sum -= std::cos(ang);
                ny_sum -= std::sin(ang);
                ++hit_walls;
                continue;
            }
            // Behind-salmon 5 sauce rail sensors & 4 food skewers are PASS-THROUGH (both top->bottom & bottom->top!)
            if (k == MaskKind::Rail0 || k == MaskKind::Rail1 || k == MaskKind::Rail2 ||
                k == MaskKind::Rail3 || k == MaskKind::Rail4) {
                const size_t ridx = size_t(int(k) - int(MaskKind::Rail0));
                rail_glow_ms[ridx] = 520;
                continue;
            }
            if (k == MaskKind::Skewer0 || k == MaskKind::Skewer1 ||
                k == MaskKind::Skewer2 || k == MaskKind::Skewer3) {
                special = k;
                continue;
            }
            // Lower-deck Takoyaki tray when BONUS neon is lit -> swallow ball cleanly into the Octopus!
            if (deck == 0 && lower_top_bonus_side == 0 && octo_cooldown_ms == 0 &&
                (k == MaskKind::DropTarget0 || k == MaskKind::DropTarget1 || k == MaskKind::DropTarget2)) {
                special = k;
                continue;
            }
            // Outlane dog kickback zones: pass-through when dog is gone; triggers dog jump kick when active!
            if (k == MaskKind::KickbackLeft || k == MaskKind::KickbackRight) {
                const bool active = (k == MaskKind::KickbackLeft) ? dog_left_active : dog_right_active;
                if (active) special = k;
                continue;
            }
            if (k == MaskKind::Vortex || k == MaskKind::BonusHole || k == MaskKind::BombHole) {
                special = k;
                continue;
            }
            nx_sum -= std::cos(ang);
            ny_sum -= std::sin(ang);
            ++hit_walls;
            if (k == MaskKind::ChuteWall) hit_chute = true;
            else if (k != MaskKind::Wall && k != MaskKind::OneWayGate && k != MaskKind::HookGate) special = k;
        }

        if (hit_walls > 0) {
            const float nlen = std::hypot(nx_sum, ny_sum);
            if (nlen > 0.001f) {
                const float nx = nx_sum / nlen, ny = ny_sum / nlen;
                bx += nx * 2.2f;
                by += ny * 2.2f;
                const float vn = bvx * nx + bvy * ny;
                if (vn < 0.0f) {
                    const float prev_spd = std::hypot(bvx, bvy);
                    const float bounce = (special == MaskKind::Slingshot) ? 1.38f : (hit_chute ? 0.12f : 0.64f);
                    bvx -= (1.0f + bounce) * vn * nx;
                    bvy -= (1.0f + bounce) * vn * ny;
                    if (hit_chute && prev_spd > 4.0f) {
                        // Preserve tangential momentum smoothly around the curved wooden stall arch!
                        const float cur_spd = std::hypot(bvx, bvy);
                        if (cur_spd > 0.1f) {
                            const float target_spd = prev_spd * 0.992f;
                            bvx = (bvx / cur_spd) * target_spd;
                            bvy = (bvy / cur_spd) * target_spd;
                        }
                    } else if (special == MaskKind::Slingshot) {
                        bvx += nx * 3.8f;
                        bvy += ny * 3.8f;
                    }
                }
            }
        }
        if (special != MaskKind::Open) handle_special_hit(special);
        check_rollover_zones();

        // Drain check below lower deck flippers
        if (deck == 0 && by > float(kNativeH + 18)) {
            --balls_left;
            queue_se("se_sv_095.pcm");
            queue_pin_voice(9, 48, true);
            banner_kind = 3; // Pink PC FAIL banner
            banner_ms = 1350;
            if (balls_left > 0) {
                place_ball_on_plunger();
            } else {
                game_over = true;
                record_ranking();
            }
        }
    }

    void update_particles(uint32_t dt_ms) {
        const float step = float(dt_ms) / 16.6667f;
        for (size_t i = 0; i < popups.size();) {
            popups[i].elapsed_ms += int(dt_ms);
            popups[i].y -= 0.7f * step;
            if (popups[i].elapsed_ms >= popups[i].duration_ms) popups.erase(popups.begin() + ptrdiff_t(i));
            else ++i;
        }
        for (size_t i = 0; i < rockets.size();) {
            rockets[i].y += rockets[i].vy * step;
            if (rockets[i].y <= rockets[i].target_y) {
                const float rx = rockets[i].x, ry = rockets[i].y;
                rockets.erase(rockets.begin() + ptrdiff_t(i));
                spawn_firework_burst(rx, ry, 2);
                continue;
            }
            ++i;
        }
        for (size_t i = 0; i < sparks.size();) {
            auto& s = sparks[i];
            s.x += s.vx * step;
            s.y += s.vy * step;
            s.vy += 0.055f * step;
            s.vx *= 0.985f;
            s.elapsed_ms += int(dt_ms);
            if (s.elapsed_ms >= s.duration_ms) sparks.erase(sparks.begin() + ptrdiff_t(i));
            else ++i;
        }
    }

    void update(uint32_t elapsed_ms) {
        if (mode == Mode::Idle) return;
        const uint32_t dt = std::min<uint32_t>(elapsed_ms, 50);

        if (mode == Mode::Title) {
            title_anim_ms = (title_anim_ms + int(dt)) % 4000;
            title_firework_ms -= int(dt);
            if (title_firework_ms <= 0) {
                title_firework_ms = 1100 + int(next_rand() % 900);
                launch_rocket(120.0f + float(next_rand() % 560), 90.0f + float(next_rand() % 200));
            }
            update_particles(dt);
            return;
        }

        if (mode == Mode::Hanabi) {
            hanabi_timer_ms = std::max(0, hanabi_timer_ms - int(dt));
            hanabi_auto_ms -= int(dt);
            if (hanabi_auto_ms <= 0 && hanabi_timer_ms > 1500) {
                hanabi_auto_ms = 650 + int(next_rand() % 450);
                launch_rocket(110.0f + float(next_rand() % 580), 80.0f + float(next_rand() % 220));
                hanabi_bonus += 500;
                score += 500;
            }
            update_particles(dt);
            if (hanabi_timer_ms == 0) {
                outcome = Outcome::HanabiDone;
                mode = Mode::Idle;
            }
            return;
        }

        // Playing mode
        if (paused || game_over) return;
        anim_ms = (anim_ms + int(dt)) % 60000;
        if (banner_ms > 0) banner_ms = std::max(0, banner_ms - int(dt));
        if (target_cooldown_ms > 0) target_cooldown_ms = std::max(0, target_cooldown_ms - int(dt));
        for (size_t i = 0; i < 4; ++i) {
            if (fan_spin_ms[i] > 0) fan_spin_ms[i] = std::max(0, fan_spin_ms[i] - int(dt));
            if (fan_hit_cd_ms[i] > 0) fan_hit_cd_ms[i] = std::max(0, fan_hit_cd_ms[i] - int(dt));
            if (oval_glow_ms[i] > 0) oval_glow_ms[i] = std::max(0, oval_glow_ms[i] - int(dt));
            if (oval_hit_cd_ms[i] > 0) oval_hit_cd_ms[i] = std::max(0, oval_hit_cd_ms[i] - int(dt));
        }
        if (dog_left_jump_ms > 0) {
            dog_left_jump_ms = std::max(0, dog_left_jump_ms - int(dt));
            if (dog_left_jump_ms == 0) dog_left_active = false;
        }
        if (dog_right_jump_ms > 0) {
            dog_right_jump_ms = std::max(0, dog_right_jump_ms - int(dt));
            if (dog_right_jump_ms == 0) dog_right_active = false;
        }
        if (spinner_cooldown_ms > 0) spinner_cooldown_ms = std::max(0, spinner_cooldown_ms - int(dt));
        if (poi_cooldown_ms > 0) poi_cooldown_ms = std::max(0, poi_cooldown_ms - int(dt));
        if (utamaru_cooldown_ms > 0) utamaru_cooldown_ms = std::max(0, utamaru_cooldown_ms - int(dt));
        if (slingshot_flash_ms > 0) slingshot_flash_ms = std::max(0, slingshot_flash_ms - int(dt));
        if (bomb_flash_ms > 0) bomb_flash_ms = std::max(0, bomb_flash_ms - int(dt));
        if (hook_cooldown_ms > 0) hook_cooldown_ms = std::max(0, hook_cooldown_ms - int(dt));
        if (octo_cooldown_ms > 0) octo_cooldown_ms = std::max(0, octo_cooldown_ms - int(dt));
        if (voice_cooldown_ms > 0) voice_cooldown_ms = std::max(0, voice_cooldown_ms - int(dt));
        if (escape_cooldown_ms > 0) escape_cooldown_ms = std::max(0, escape_cooldown_ms - int(dt));
        for (int& rg : rail_glow_ms) {
            if (rg > 0) rg = std::max(0, rg - int(dt));
        }
        if (poi_restore_ms > 0) {
            poi_restore_ms = std::max(0, poi_restore_ms - int(dt));
            if (poi_restore_ms <= 1200) poi_broken[0] = false;
            if (poi_restore_ms <= 600) poi_broken[1] = false;
            if (poi_restore_ms == 0) poi_broken[2] = false;
        }
        static constexpr float kSkewerPosTick[4][2] = {{38.0f, 320.0f}, {52.0f, 400.0f}, {78.0f, 474.0f}, {124.0f, 542.0f}};
        for (size_t i = 0; i < 4; ++i) {
            if (skewer_cooldown_ms[i] > 0) skewer_cooldown_ms[i] = std::max(0, skewer_cooldown_ms[i] - int(dt));
            if (skewer_sizzle_ms[i] > 0) {
                const int prev_bucket = skewer_sizzle_ms[i] / 140;
                skewer_sizzle_ms[i] = std::max(0, skewer_sizzle_ms[i] - int(dt));
                if (deck == 1 && skewer_sizzle_ms[i] / 140 != prev_bucket) {
                    spawn_sizzle_sparks(kSkewerPosTick[i][0], kSkewerPosTick[i][1], 3);
                }
            }
        }
        for (auto& bmp : upper_bumpers) {
            if (bmp.flash_ms > 0) bmp.flash_ms = std::max(0, bmp.flash_ms - int(dt));
        }

        // Bomb fuse countdown & automatic Hanabi detonation when fuse reaches the bomb!
        if (bomb_exploding_ms > 0) {
            bomb_exploding_ms = std::max(0, bomb_exploding_ms - int(dt));
            update_particles(dt);
            if (bomb_exploding_ms == 0) {
                trigger_hanabi_transition();
            }
            return;
        }
        if (matsuri_gauge >= 100 && fuse_detonate_ms > 0) {
            fuse_detonate_ms = std::max(0, fuse_detonate_ms - int(dt));
            fuse_tick_ms -= int(dt);
            if (fuse_tick_ms <= 0 && fuse_detonate_ms > 0) {
                fuse_tick_ms = 620;
                queue_se("se_sv_097.pcm");
                if (deck == 1) {
                    const float frac = float(fuse_detonate_ms) / float(kFuseDetonateDurationMs);
                    spawn_sizzle_sparks(48.0f + frac * 34.0f, 22.0f + (1.0f - frac) * 14.0f, 6);
                }
            }
            if (fuse_detonate_ms == 0) {
                // Fuse reached the firework shell -> automatic explosion & Hanabi!
                bomb_exploding_ms = 550;
                bomb_flash_ms = 550;
                queue_se("se_sv_100.pcm");
                queue_pin_voice(5, 21, true);
                spawn_firework_burst(50.0f, 40.0f, 2);
                if (popups.size() < 12) {
                    popups.push_back({130.0f, 64.0f, 0, 550, "HANABI BOOM!", 0xFFE66D});
                }
                return;
            }
        }

        const float step = float(dt) / 16.6667f;
        step_flipper(left_main, left_flip_down, step);
        step_flipper(right_main, right_flip_down, step);
        step_flipper(left_upper, left_flip_down, step);

        if (on_plunger) {
            if (plunger_held) plunger_charge = std::min(1.0f, plunger_charge + 0.032f * step);
            by = 478.0f + plunger_charge * 52.0f;
            update_particles(dt);
            return;
        }
        if (banner_kind == 1 && banner_ms == 0) {
            banner_kind = 2;
            banner_ms = 650;
        }

        if (octo_hold_ms > 0) {
            octo_hold_ms = std::max(0, octo_hold_ms - int(dt));
            if (octo_hold_ms > 140) {
                bx = 68.0f;
                by = 78.0f;
            } else {
                if (!octo_spit_fired) {
                    octo_spit_fired = true;
                    queue_se("se_sv_094.pcm");
                    spawn_sizzle_sparks(74.0f, 80.0f, 16);
                }
                const float t = 1.0f - (float(octo_hold_ms) / 140.0f);
                bx = 68.0f + t * 98.0f;
                by = 78.0f + t * 64.0f;
                if (octo_hold_ms == 0) {
                    bx = 166.0f;
                    by = 142.0f;
                    bvx = 11.8f;
                    bvy = 6.8f;
                }
            }
            update_particles(dt);
            return;
        }

        if (kuma_eat_ms > 0) {
            // 27-frame Realistic Bear chomp -> "……" pause -> "ガァ……？" -> head-shake -> broken teeth -> spit!
            kuma_eat_ms = std::max(0, kuma_eat_ms - int(dt));
            const int frame_idx = std::clamp((3240 - kuma_eat_ms) / 120, 0, 26);
            if (frame_idx != kuma_eat_last_frame) {
                kuma_eat_last_frame = frame_idx;
                if (frame_idx == 13 || frame_idx == 16 || frame_idx == 19) queue_se("se_sv_096.pcm");
                else if (frame_idx == 22) {
                    queue_se("se_sv_100.pcm");
                    spawn_sizzle_sparks(358.0f, 362.0f, 16);
                }
            }
            if (kuma_eat_ms == 0) {
                bx = 358.0f;
                by = 412.0f;
                bvx = ((next_rand() & 1) ? 5.8f : -5.8f);
                bvy = 8.6f;
                add_score(10000, 358.0f, 340.0f, "KUMA BONUS!", 0xFFE680);
                charge_matsuri(10);
                advance_wheel(2);
                spawn_sizzle_sparks(358.0f, 398.0f, 18);
                queue_se("se_sv_094.pcm");
                queue_pin_voice(10 + int(next_rand() % 9), -1, true);
            }
            update_particles(dt);
            return;
        }

        if (poi_seq_ms > 0) {
            // Authentic 3-hop Goldfish Poi sequence (DCSV.EXE 0x4176A2..0x4179CF: 9 steps x 150ms)
            poi_seq_ms = std::max(0, poi_seq_ms - int(dt));
            const int step = std::clamp((1350 - poi_seq_ms) / 150, 0, 8);
            if (step != poi_seq_last_step) {
                poi_seq_last_step = step;
                if (step == 1) {
                    poi_broken[0] = true;
                    add_score(2000, 616.0f, 435.0f, "POI 1!", 0x99EEFF);
                    spawn_sizzle_sparks(616.0f, 445.0f, 10);
                    queue_se("se_sv_096.pcm");
                } else if (step == 3) {
                    poi_broken[1] = true;
                    add_score(2000, 602.0f, 336.0f, "POI 2!", 0x99EEFF);
                    spawn_sizzle_sparks(602.0f, 346.0f, 10);
                    queue_se("se_sv_096.pcm");
                } else if (step == 5) {
                    poi_broken[2] = true;
                    add_score(2000, 544.0f, 258.0f, "GOLDFISH!", 0xFFE680);
                    spawn_sizzle_sparks(544.0f, 268.0f, 14);
                    queue_se("se_sv_096.pcm");
                }
            }
            if (poi_seq_ms == 0) {
                poi_restore_ms = 1800;
                bx = 576.0f;
                by = 476.0f;
                bvx = -7.8f;
                bvy = 4.6f;
                queue_se("se_sv_094.pcm");
            }
            update_particles(dt);
            return;
        }

        if (hole_hold_ms > 0) {
            hole_hold_ms = std::max(0, hole_hold_ms - int(dt));
            if (hole_hold_ms == 0) {
                if (hole_use_eject_pos) {
                    bx = hole_eject_x;
                    by = hole_eject_y;
                    hole_use_eject_pos = false;
                }
                bvx = hole_eject_vx;
                bvy = hole_eject_vy;
            }
            update_particles(dt);
            return;
        }

        constexpr int kSubSteps = 6;
        const float sub = step / float(kSubSteps);
        for (int s = 0; s < kSubSteps; ++s) {
            step_ball_substep(sub);
            if (mode != Mode::Playing || game_over || on_plunger) break;
        }

        // Position-based anti-stuck safeguard: frees wedged/jittering balls within 0.75s
        if (!on_plunger && hole_hold_ms == 0 && octo_hold_ms == 0 && poi_seq_ms == 0 && kuma_eat_ms == 0 &&
            mode == Mode::Playing && !game_over) {
            if (std::hypot(bx - stuck_anchor_x, by - stuck_anchor_y) < 14.0f) {
                stuck_ms += int(dt);
                if (stuck_ms > 750) trigger_escape_kick(false);
            } else {
                stuck_ms = 0;
                stuck_anchor_x = bx;
                stuck_anchor_y = by;
            }
        } else {
            stuck_ms = 0;
            stuck_anchor_x = bx;
            stuck_anchor_y = by;
        }
        update_particles(dt);
    }

    // ---- Input handlers ----

    void confirm_title_menu() {
        queue_se("002.pcm");
        if (menu_cursor == 0) {
            outcome = Outcome::StartGame;
            mode = Mode::Idle;
        } else if (menu_cursor == 1) {
            ranking_open = true;
        } else {
            outcome = Outcome::ExitToMenu;
            mode = Mode::Idle;
        }
    }

    void open_help(bool from_pause) {
        help_from_pause = from_pause;
        help_lang = dc1_help_initial_lang(false);
        help_open = true;
    }

    void handle_help_tap(int x, int y) {
        if (dc1_help_has_toggle(false) && kBtnHelpLang.contains(x, y)) {
            help_lang = dc1_help_toggle_lang(help_lang, false);
            return;
        }
        if (kBtnHelpClose.contains(x, y) || kBtnMenuBack.contains(x, y)) {
            help_open = false;
        }
    }

    void handle_title_pointer(int action, int x, int y) {
        if (action == 0) { pointer_down = true; return; }
        if (action != 1 || !pointer_down) return;
        pointer_down = false;

        if (help_open) { handle_help_tap(x, y); return; }
        if (ranking_open) {
            ranking_open = false;
            return;
        }
        if (kBtnHelpMargin.contains(x, y)) { open_help(false); return; }
        if (kBtnMenuUp.contains(x, y)) { menu_cursor = (menu_cursor + 2) % 3; return; }
        if (kBtnMenuDown.contains(x, y)) { menu_cursor = (menu_cursor + 1) % 3; return; }
        if (kBtnMenuOk.contains(x, y)) { confirm_title_menu(); return; }
        if (kBtnMenuBack.contains(x, y)) { outcome = Outcome::ExitToMenu; mode = Mode::Idle; return; }

        for (int i = 0; i < 3; ++i) {
            const ScreenRect r{to_screen_x(266), to_screen_y(float(328 + i * 50)), to_screen_size(268), to_screen_size(42)};
            if (r.contains(x, y)) {
                menu_cursor = i;
                confirm_title_menu();
                return;
            }
        }
    }

    void handle_hanabi_pointer(int action, int x, int y) {
        if (action == 0) {
            pointer_down = true;
            if (kBtnMenuBack.contains(x, y) || kBtnPause.contains(x, y)) {
                pointer_down = false;
                outcome = Outcome::HanabiDone;
                mode = Mode::Idle;
                return;
            }
            if (x >= kPlayX && x < kPlayX + kPlayW) {
                const float gx = float(x - kPlayX) / kScale;
                const float gy = std::clamp(float(y - kPlayY) / kScale, 60.0f, 360.0f);
                spawn_firework_burst(gx, gy, 2);
                hanabi_bonus += 1000;
                score += 1000;
                if (popups.size() < 12) popups.push_back({gx, gy - 16.0f, 0, 700, "+1,000", 0xFFE680});
            }
            return;
        }
        if (action == 1) pointer_down = false;
    }

    void handle_playing_pointer(int action, int x, int y) {
        if (paused) {
            if (action == 0) { pointer_down = true; return; }
            if (action != 1 || !pointer_down) return;
            pointer_down = false;
            if (help_open) { handle_help_tap(x, y); return; }
            const ScreenRect btns[4] = {
                {to_screen_x(240), to_screen_y(176), to_screen_size(320), to_screen_size(58)},
                {to_screen_x(240), to_screen_y(248), to_screen_size(320), to_screen_size(58)},
                {to_screen_x(240), to_screen_y(320), to_screen_size(320), to_screen_size(58)},
                {to_screen_x(240), to_screen_y(392), to_screen_size(320), to_screen_size(58)},
            };
            if (btns[0].contains(x, y) || kBtnPause.contains(x, y)) { paused = false; return; }
            if (btns[1].contains(x, y)) { open_help(true); return; }
            if (btns[2].contains(x, y)) { paused = false; outcome = Outcome::RetryGame; mode = Mode::Idle; return; }
            if (btns[3].contains(x, y)) { paused = false; outcome = Outcome::ReturnTitle; mode = Mode::Idle; return; }
            return;
        }

        if (game_over) {
            if (action == 0) { pointer_down = true; return; }
            if (action != 1 || !pointer_down) return;
            pointer_down = false;
            const ScreenRect retry_r{to_screen_x(190), to_screen_y(410), to_screen_size(190), to_screen_size(60)};
            const ScreenRect title_r{to_screen_x(420), to_screen_y(410), to_screen_size(190), to_screen_size(60)};
            if (retry_r.contains(x, y) || kBtnMenuOk.contains(x, y)) {
                outcome = Outcome::RetryGame;
                mode = Mode::Idle;
            } else if (title_r.contains(x, y) || kBtnMenuBack.contains(x, y)) {
                outcome = Outcome::ReturnTitle;
                mode = Mode::Idle;
            }
            return;
        }

        if (action == 0) {
            if (kBtnPause.contains(x, y)) {
                pointer_down = false;
                left_flip_down = false;
                right_flip_down = false;
                plunger_held = false;
                paused = true;
                return;
            }
            if (kBtnEscape.contains(x, y)) {
                trigger_escape_kick(true);
                return;
            }
            if (kBtnHanabi.contains(x, y) && matsuri_gauge >= 100) {
                trigger_hanabi_transition();
                return;
            }
            if (kBtnLaunch.contains(x, y)) {
                if (on_plunger) plunger_held = true;
                return;
            }
            if (kBtnLeftFlip.contains(x, y) || (x >= kPlayX && x < kPlayX + kPlayW / 2)) {
                left_flip_down = true;
                return;
            }
            if (kBtnRightFlip.contains(x, y) || (x >= kPlayX + kPlayW / 2 && x < kPlayX + kPlayW)) {
                right_flip_down = true;
                return;
            }
            return;
        }
        if (action == 1) {
            if (plunger_held && (x >= kScreenW / 2 || kBtnLaunch.contains(x, y))) {
                release_plunger();
                return;
            }
            if (x < kScreenW / 2) left_flip_down = false;
            else right_flip_down = false;
        }
    }

    void pointer(int action, int x, int y) {
        if (mode == Mode::Idle) return;
        if (action == 3) {
            pointer_down = false;
            left_flip_down = false;
            right_flip_down = false;
            plunger_held = false;
            return;
        }
        if (mode == Mode::Title) { handle_title_pointer(action, x, y); return; }
        if (mode == Mode::Hanabi) { handle_hanabi_pointer(action, x, y); return; }
        handle_playing_pointer(action, x, y);
    }

    void key(Dc2dmMinigame::Key k) {
        if (mode == Mode::Idle) return;
        using K = Dc2dmMinigame::Key;

        if (help_open) {
            if (k == K::Cancel || k == K::Accept) help_open = false;
            else if ((k == K::Left || k == K::Right) && dc1_help_has_toggle(false)) {
                help_lang = dc1_help_toggle_lang(help_lang, false);
            }
            return;
        }

        if (mode == Mode::Title) {
            if (ranking_open) { ranking_open = false; return; }
            if (k == K::Up) menu_cursor = (menu_cursor + 2) % 3;
            else if (k == K::Down) menu_cursor = (menu_cursor + 1) % 3;
            else if (k == K::Accept) confirm_title_menu();
            else if (k == K::Cancel) { outcome = Outcome::ExitToMenu; mode = Mode::Idle; }
            return;
        }
        if (mode == Mode::Hanabi) {
            if (k == K::Cancel) {
                outcome = Outcome::HanabiDone;
                mode = Mode::Idle;
            } else if (k == K::Accept) {
                spawn_firework_burst(180.0f + float(next_rand() % 440), 110.0f + float(next_rand() % 180), 2);
                hanabi_bonus += 1000;
                score += 1000;
            }
            return;
        }

        if (paused) {
            if (k == K::Cancel || k == K::Accept) paused = false;
            return;
        }
        if (game_over) {
            if (k == K::Accept) { outcome = Outcome::RetryGame; mode = Mode::Idle; }
            else if (k == K::Cancel) { outcome = Outcome::ReturnTitle; mode = Mode::Idle; }
            return;
        }
        if (k == K::Cancel) {
            left_flip_down = false;
            right_flip_down = false;
            paused = true;
        } else if (k == K::Left) {
            left_flip_down = !left_flip_down;
        } else if (k == K::Right) {
            right_flip_down = !right_flip_down;
        } else if (k == K::Accept) {
            if (on_plunger) {
                plunger_charge = 0.85f;
                release_plunger();
            } else {
                left_flip_down = true;
                right_flip_down = true;
            }
        } else if (k == K::Next && matsuri_gauge >= 100) {
            trigger_hanabi_transition();
        }
    }

    // ---- Rendering ----

    void draw_side_panels(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        fill_rect(frame, 0, 0, kPlayX, kScreenH, 10, 12, 24);
        fill_rect(frame, kPlayX + kPlayW, 0, kScreenW - (kPlayX + kPlayW), kScreenH, 10, 12, 24);
        fill_rect(frame, kPlayX - 2, 0, 2, kScreenH, 68, 86, 134);
        fill_rect(frame, kPlayX + kPlayW, 0, 2, kScreenH, 68, 86, 134);

        if (mode == Mode::Title) {
            if (help_open || ranking_open) {
                draw_panel_button(font, frame, kBtnMenuBack, dc1_ui_back(), "", false, 64, 72, 118);
                return;
            }
            draw_panel_button(font, frame, kBtnHelpMargin, dc1_help_margin_label(), "", false, 48, 86, 152);
            draw_panel_button(font, frame, kBtnMenuUp, "UP", "", false, 38, 48, 84);
            draw_panel_button(font, frame, kBtnMenuDown, "DOWN", "", false, 38, 48, 84);
            draw_panel_button(font, frame, kBtnMenuOk, "OK", "", true, 54, 126, 84);
            draw_panel_button(font, frame, kBtnMenuBack, dc1_tr("終了", "EXIT", "KELUAR"), "", false, 112, 54, 72);
            return;
        }

        if (mode == Mode::Hanabi) {
            draw_text(font, frame, "HANABI", 16, 250, 20.0f, 0xFFE680);
            draw_text(font, frame, "BONUS", 16, 278, 17.0f, 0xA8F0C6);
            draw_text(font, frame, "+" + format_score(hanabi_bonus), 16, 306, 20.0f, 0xFFFFFF);
            draw_text(font, frame, "TIME " + std::to_string((hanabi_timer_ms + 999) / 1000) + "s",
                      16, 354, 18.0f, 0x99DDFF);
            draw_panel_button(font, frame, kBtnMenuBack, dc1_ui_skip(), "", false, 64, 72, 118);
            return;
        }

        // Playing mode: keep top-left (y < 230) completely clear for Android Back/Sidemenu pills.
        draw_text(font, frame, "SCORE", 16, 240, 16.0f, 0x99B4E8);
        draw_text(font, frame, format_score(score), 16, 264, 20.0f, 0xFFFFFF);
        draw_text(font, frame, "BALL " + std::to_string(balls_left), 16, 304, 18.0f, 0xFFD27D);
        draw_text(font, frame, deck == 0 ? "LOWER" : "UPPER", 16, 334, 17.0f, 0xA8F0C6);
        draw_text(font, frame, "MULT x" + std::to_string(multiplier), 16, 362, 17.0f, 0xFFAECC);

        // Matsuri / Hanabi gauge bar on left panel
        fill_rect(frame, 16, 394, 128, 16, 24, 30, 54);
        fill_rect(frame, 16, 394, (128 * matsuri_gauge) / 100, 16,
                  matsuri_gauge >= 100 ? 255 : 230, matsuri_gauge >= 100 ? 105 : 178, 72);
        stroke_rect(frame, 16, 394, 128, 16, 180, 200, 240, 1);

        draw_panel_button(font, frame, kBtnLeftFlip, "L-FLIP", "", left_flip_down,
                          left_flip_down ? 44 : 46, left_flip_down ? 174 : 84, left_flip_down ? 228 : 148);
        draw_panel_button(font, frame, kBtnPause, dc1_ui_pause_btn(), "", paused, 56, 70, 120);

        const bool escape_ready = !on_plunger && hole_hold_ms == 0 && octo_hold_ms == 0 &&
                                  poi_seq_ms == 0 && kuma_eat_ms == 0 && escape_cooldown_ms == 0;
        const std::string esc_sub = (escape_cooldown_ms > 0)
            ? (std::to_string((escape_cooldown_ms + 999) / 1000) + "s") : "";
        draw_panel_button(font, frame, kBtnEscape, "ESCAPE", esc_sub, escape_ready,
                          escape_ready ? 186 : 48, escape_ready ? 114 : 54, escape_ready ? 36 : 74);

        const bool hanabi_ready = matsuri_gauge >= 100;
        std::string hanabi_sub = std::to_string(matsuri_gauge) + "%";
        if (bomb_exploding_ms > 0) hanabi_sub = "BOOM!";
        else if (hanabi_ready && fuse_detonate_ms > 0) {
            hanabi_sub = "AUTO " + std::to_string((fuse_detonate_ms + 999) / 1000) + "s";
        } else if (hanabi_ready) {
            hanabi_sub = "READY!";
        }
        draw_panel_button(font, frame, kBtnHanabi, "HANABI", hanabi_sub,
                          hanabi_ready, hanabi_ready ? 210 : 54, hanabi_ready ? 72 : 58, hanabi_ready ? 140 : 92);

        const std::string launch_sub = on_plunger
            ? (plunger_held ? (std::to_string(int(plunger_charge * 100)) + "%") : "HOLD")
            : "IN PLAY";
        draw_panel_button(font, frame, kBtnLaunch, "LAUNCH", launch_sub, on_plunger,
                          on_plunger ? 54 : 44, on_plunger ? 152 : 52, on_plunger ? 88 : 76);

        draw_panel_button(font, frame, kBtnRightFlip, "R-FLIP", "", right_flip_down,
                          right_flip_down ? 44 : 46, right_flip_down ? 174 : 84, right_flip_down ? 228 : 148);
    }

    void draw_fireworks(std::vector<uint8_t>& frame) const {
        for (const auto& r : rockets) {
            fill_circle(frame, to_screen_x(r.x), to_screen_y(r.y), 4, r.r, r.g, r.b);
            fill_circle(frame, to_screen_x(r.x), to_screen_y(r.y + 8.0f), 3, 255, 240, 180, 180);
        }
        for (const auto& s : sparks) {
            const float life = 1.0f - float(s.elapsed_ms) / float(std::max(1, s.duration_ms));
            const uint8_t a = uint8_t(std::clamp(int(life * 255.0f), 0, 255));
            fill_circle(frame, to_screen_x(s.x), to_screen_y(s.y), s.size, s.r, s.g, s.b, a);
        }
    }

    void draw_orange_number(std::vector<uint8_t>& frame, const Image& sheet,
                            const SpriteRect* digits, int value, int min_digits,
                            float right_gx, float gy, float scale_mul = 1.0f) const {
        if (!sheet.valid()) return;
        std::string s = std::to_string(std::clamp(value, 0, kMaxScore));
        while (int(s.size()) < min_digits) s.insert(s.begin(), '0');
        float cur_x = right_gx;
        for (int i = int(s.size()) - 1; i >= 0; --i) {
            const int d = s[size_t(i)] - '0';
            if (d < 0 || d > 9) continue;
            const SpriteRect sr = digits[d];
            const float dw = float(sr.w) * scale_mul;
            const float dh = float(sr.h) * scale_mul;
            cur_x -= dw;
            blit_native_sized(frame, sheet, sr, cur_x, gy, dw, dh, 255, true);
            cur_x -= 1.0f * scale_mul;
        }
    }

    void draw_title_marquee_border(std::vector<uint8_t>& frame) const {
        // Animated rainbow tube marquee framing the 800x600 table (matches p_001.png)
        static const uint8_t kCols[6][3] = {
            {255, 224, 96}, {120, 240, 255}, {255, 130, 210},
            {140, 255, 130}, {255, 175, 85}, {185, 145, 255}
        };
        const int phase = (title_anim_ms / 180) % 6;
        const int bar = to_screen_size(12.0f);
        fill_rect(frame, kPlayX, kPlayY, kPlayW, bar, 34, 24, 48, 240);
        fill_rect(frame, kPlayX, kPlayY + kPlayH - bar, kPlayW, bar, 34, 24, 48, 240);
        fill_rect(frame, kPlayX, kPlayY, bar, kPlayH, 34, 24, 48, 240);
        fill_rect(frame, kPlayX + kPlayW - bar, kPlayY, bar, kPlayH, 34, 24, 48, 240);

        for (int i = 0; i < 24; ++i) {
            const auto& ct = kCols[(i + phase) % 6];
            const auto& cb = kCols[(i + 6 - phase) % 6];
            const int x = to_screen_x(float(i) * (800.0f / 24.0f) + 16.0f);
            fill_circle(frame, x, to_screen_y(6.0f), 6, ct[0], ct[1], ct[2], 240);
            fill_circle(frame, x, to_screen_y(594.0f), 6, cb[0], cb[1], cb[2], 240);
        }
        for (int i = 1; i < 17; ++i) {
            const auto& cl = kCols[(i + phase) % 6];
            const auto& cr = kCols[(i + 6 - phase) % 6];
            const int y = to_screen_y(float(i) * (600.0f / 17.0f) + 4.0f);
            fill_circle(frame, to_screen_x(6.0f), y, 6, cl[0], cl[1], cl[2], 240);
            fill_circle(frame, to_screen_x(794.0f), y, 6, cr[0], cr[1], cr[2], 240);
        }
    }

    void draw_title_firework_burst(std::vector<uint8_t>& frame, float cx, float cy) const {
        // Stylized concentric dot-ring firework matching the PC title screen top-right burst
        static const uint8_t kRingCols[5][3] = {
            {90, 96, 255}, {255, 86, 86}, {255, 198, 60}, {86, 230, 100}, {244, 96, 230}
        };
        const int pulse = (title_anim_ms / 240) % 5;
        for (int ring = 1; ring <= 5; ++ring) {
            const int count = ring * 6;
            const float rad = float(ring) * 18.0f + float((title_anim_ms / 60) % 4);
            const auto& c = kRingCols[(ring + pulse) % 5];
            const uint8_t a = uint8_t(ring == 5 ? 240 : 210);
            for (int i = 0; i < count; ++i) {
                const float ang = (2.0f * kPi * float(i)) / float(count);
                fill_circle(frame, to_screen_x(cx + std::cos(ang) * rad),
                            to_screen_y(cy + std::sin(ang) * rad), 8, c[0], c[1], c[2], a);
                fill_circle(frame, to_screen_x(cx + std::cos(ang) * rad),
                            to_screen_y(cy + std::sin(ang) * rad), 4, 255, 248, 220, uint8_t(a / 2));
            }
        }
    }

    void draw_title_bottom_boxes(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        // Bottom-left double-bordered Top-3 high score panel (PC parity)
        const int lx = to_screen_x(12), ly = to_screen_y(482);
        const int lw = to_screen_size(374), lh = to_screen_size(104);
        fill_rect(frame, lx, ly, lw, lh, 0, 0, 0, 255);
        stroke_rect(frame, lx, ly, lw, lh, 185, 198, 235, 3);
        stroke_rect(frame, lx + 5, ly + 5, lw - 10, lh - 10, 120, 134, 175, 2);

        for (int i = 0; i < 3; ++i) {
            const float ry = 493.0f + float(i) * 29.0f;
            const int sc = (size_t(i) < rankings.size()) ? rankings[size_t(i)].score : 0;
            if (title_chip0.valid()) {
                // Draw glowing orange rank "1:", "2:", "3:" matching PC PinTitlechip00.CRX
                draw_orange_number(frame, title_chip0, kTitleDigitRects, i + 1, 1, 46.0f, ry, 0.90f);
                blit_native_sized(frame, title_chip0, {552, 104, 14, 24}, 48.0f, ry, 13.0f, 22.0f, 255, true);
                draw_orange_number(frame, title_chip0, kTitleDigitRects, sc, 1, 368.0f, ry, 0.90f);
            } else {
                draw_text(font, frame, std::to_string(i + 1) + ":",
                          to_screen_x(30), to_screen_y(ry + 2.0f), 20.0f, 0xFFAE34);
                draw_text_right(font, frame, format_score(sc), to_screen_x(368), to_screen_y(ry + 2.0f), 20.0f, 0xFFAE34);
            }
        }

        // Bottom-right double-bordered PC key legend panel (opaque to cover baked JP legend cleanly)
        const int rx = to_screen_x(384), ry = to_screen_y(482);
        const int rw = to_screen_size(404), rh = to_screen_size(104);
        fill_rect(frame, rx, ry, rw, rh, 22, 12, 22, 255);
        stroke_rect(frame, rx, ry, rw, rh, 240, 220, 175, 3);
        stroke_rect(frame, rx + 5, ry + 5, rw - 10, rh - 10, 210, 74, 74, 2);

        auto draw_key_cap = [&](float gx, float gy, float gw, const char* key, const char* lbl) {
            const int kx = to_screen_x(gx), ky = to_screen_y(gy);
            const int kw = to_screen_size(gw), kh = to_screen_size(26);
            fill_rect(frame, kx, ky, kw, kh, 242, 244, 250, 255);
            stroke_rect(frame, kx, ky, kw, kh, 90, 96, 120, 2);
            draw_text_centered(font, frame, key, kx + kw / 2, ky + 4, 15.0f, 0x161822);
            draw_text(font, frame, lbl, kx + kw + 8, ky + 5, 15.0f, 0xFFAE42);
        };
        draw_key_cap(410, 498, 62, "Enter", "START");
        draw_key_cap(596, 498, 68, "Space", "LAUNCH");
        draw_key_cap(410, 540, 32, "Z", "L-FLIP");
        draw_key_cap(530, 540, 32, "?", "R-FLIP");
        draw_key_cap(652, 540, 46, "Esc", "EXIT");
    }

    void draw_title(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        if (title_bg.valid()) blit_native(frame, title_bg, {0, 0, title_bg.w, title_bg.h}, 0, 0);
        else fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 34, 24, 58);

        if (title_chip1.valid()) {
            const int f = (title_anim_ms / 500) % 2;
            blit_native(frame, title_chip1, {0, f * 288, 480, 288}, 160, 198);
        }

        // Draw firework burst AFTER PinTitlechip01 so it is never clipped by the chibi sprite box!
        draw_title_firework_burst(frame, 626.0f, 146.0f);
        draw_fireworks(frame);

        if (title_chip0.valid()) {
            // Top-left striped festival banner (do NOT white-key stripes!)
            blit_native_sized(frame, title_chip0, {0, 0, 312, 155}, 14.0f, 12.0f, 312.0f, 155.0f, 255, false);
            // Animated 21-frame marquee balls strip inside banner
            const int step = (title_anim_ms / 130) % 21;
            const int col = step % 2;
            const int row = step / 2;
            blit_native_sized(frame, title_chip0, {col * 316, 280 + row * 60, 312, 56},
                              14.0f, 80.0f, 312.0f, 56.0f, 255, false);
            // Lit green individual logo glyphs (avoids grey off-state duplicates in sheet!)
            static constexpr SpriteRect kLogoGlyphs[7] = {
                {64, 218, 58, 58},  {128, 218, 26, 58}, {214, 218, 60, 58},
                {336, 218, 62, 58}, {446, 218, 22, 58}, {472, 218, 22, 58}, {520, 218, 22, 58},
            };
            float lx = 22.0f;
            for (const auto& g : kLogoGlyphs) {
                const float dw = float(g.w) * 0.86f;
                blit_native_sized(frame, title_chip0, g, lx, 22.0f, dw, 52.0f, 255, true);
                lx += dw + 1.5f;
            }
            // Hanging 氷 shaved-ice sign with gentle breeze sway (cropped cleanly to exclude bottom speck)
            const float sway = std::sin(float(title_anim_ms) * 0.0045f) * 2.5f;
            blit_native_keyed(frame, title_chip0, {4, 154, 60, 62}, 18.0f + sway, 168.0f);
        }

        draw_title_marquee_border(frame);

        if (ranking_open) {
            draw_ranking_card(font, frame);
            return;
        }

        draw_title_bottom_boxes(font, frame);

        const char* opts[3] = {"START PINBALL", "HIGH SCORE", "EXIT TO MENU"};
        for (int i = 0; i < 3; ++i) {
            const ScreenRect r{to_screen_x(266), to_screen_y(float(328 + i * 50)), to_screen_size(268), to_screen_size(42)};
            const bool sel = (menu_cursor == i);
            fill_rect(frame, r.x, r.y, r.w, r.h, sel ? 48 : 18, sel ? 96 : 26, sel ? 156 : 58, sel ? 228 : 196);
            stroke_rect(frame, r.x, r.y, r.w, r.h, sel ? 255 : 155, sel ? 228 : 185, sel ? 96 : 230, sel ? 3 : 2);
            draw_text_centered(font, frame, opts[i], r.x + r.w / 2, r.y + (r.h - 21) / 2, 20.0f,
                               sel ? 0xFFF4B8 : 0xFFFFFF);
        }
    }

    void draw_ranking_card(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        const int card_x = to_screen_x(110), card_y = to_screen_y(72);
        const int card_w = to_screen_size(580), card_h = to_screen_size(456);
        const int card_cx = card_x + card_w / 2;
        fill_rect(frame, card_x, card_y, card_w, card_h, 12, 18, 38, 225);
        stroke_rect(frame, card_x, card_y, card_w, card_h, 255, 224, 110, 3);
        draw_text_centered(font, frame, "PINBALL HIGH SCORE", card_cx, card_y + 22, 32.0f, 0xFFE680);
        fill_rect(frame, card_x + 32, card_y + 70, card_w - 64, 2, 110, 140, 200);

        const uint32_t cols[5] = {0xFFD760, 0xE2ECFF, 0xF0B27A, 0x9FD2FF, 0x9FD2FF};
        for (size_t i = 0; i < rankings.size() && i < 5; ++i) {
            const int ry = card_y + 90 + int(i) * 76;
            if (i % 2 == 0) fill_rect(frame, card_x + 28, ry - 4, card_w - 56, 66, 26, 38, 70, 140);
            draw_text(font, frame, "#" + std::to_string(i + 1), card_x + 44, ry + 14, 28.0f, cols[i]);
            draw_text(font, frame, "Hanabi x" + std::to_string(rankings[i].hanabi_count),
                      card_x + 148, ry + 18, 22.0f, 0xCFE4FF);
            draw_text_right(font, frame, format_score(rankings[i].score),
                            card_x + card_w - 44, ry + 14, 28.0f, 0xA8F0C6);
        }
        draw_text_centered(font, frame, "Tap anywhere to return", card_cx, card_y + card_h - 46, 20.0f, 0x9FD2FF);
    }

    void draw_hanabi(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        if (title_bg.valid()) blit_native(frame, title_bg, {0, 0, title_bg.w, title_bg.h}, 0, 0);
        else fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 16, 12, 36);

        draw_fireworks(frame);

        if (hanabi_timer_ms > 8200 && maturi_01.valid()) {
            blit_native(frame, maturi_01, {0, 0, maturi_01.w, maturi_01.h}, 0, 0, 210);
        }

        const int cx = kPlayX + kPlayW / 2;
        fill_rect(frame, to_screen_x(140), to_screen_y(20), to_screen_size(520), to_screen_size(64), 12, 16, 36, 195);
        stroke_rect(frame, to_screen_x(140), to_screen_y(20), to_screen_size(520), to_screen_size(64), 255, 220, 110, 2);
        draw_text_centered(font, frame, "HANABI FESTIVAL BONUS!  +" + format_score(hanabi_bonus),
                           cx, to_screen_y(30), 25.0f, 0xFFE680);
        draw_text_centered(font, frame, "Tap the sky to launch fireworks!",
                           cx, to_screen_y(54), 17.0f, 0xB8E0FF);

        for (const auto& p : popups) {
            draw_text_centered(font, frame, p.text, to_screen_x(p.x), to_screen_y(p.y), 22.0f, p.color);
        }
    }

    void draw_help_overlay(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 8, 12, 26, 210);
        const int card_x = 264, card_y = 104, card_w = 752, card_h = 528;
        fill_rect(frame, card_x, card_y, card_w, card_h, 22, 36, 118, 248);
        stroke_rect(frame, card_x, card_y, card_w, card_h, 180, 210, 255, 3);

        draw_text_centered(font, frame,
                           dc1_help_tr(help_lang, "遊び方：ピンボール＆花火", "HOW TO PLAY: PINBALL & HANABI", "CARA MAIN: PINBALL & HANABI"),
                           kPlayX + kPlayW / 2, card_y + 28, 24.0f, 0xFFE66D);
        if (dc1_help_has_toggle(false)) {
            draw_panel_button(font, frame, kBtnHelpLang, dc1_help_toggle_label(help_lang), "", false, 36, 74, 138);
        }

        const int lx = card_x + 38;
        draw_text(font, frame, dc1_help_tr(help_lang, "1. 目的", "1. GOAL", "1. TUJUAN"), lx, card_y + 92, 20.0f, 0xFFE66D);
        draw_text(font, frame, dc1_help_tr(help_lang,
            "下段・上段の台でボールを弾き、ハイスコアを目指そう。",
            "Keep the ball in play on lower & upper decks for high scores.",
            "Jaga bola tetap bermain di meja bawah & atas untuk skor tinggi."), lx, card_y + 124, 18.0f, 0xFFFFFF);
        draw_text(font, frame, dc1_help_tr(help_lang,
            "祭りゲージ100%で花火発動！うちわ点灯で倍率アップ（最大x10）。",
            "Fill Matsuri to 100% -> HANABI! Matsuri fans boost mult (up to x10).",
            "Isi gauge Matsuri 100% -> HANABI! Kipas Matsuri naikkan pengali (x10)."), lx, card_y + 154, 18.0f, 0x93C5FD);

        draw_text(font, frame, dc1_help_tr(help_lang, "2. タッチ操作", "2. TOUCH CONTROLS", "2. KONTROL SENTUH"), lx, card_y + 206, 20.0f, 0xFFE66D);
        draw_text(font, frame, dc1_help_tr(help_lang,
            "・LAUNCH長押し＆離してボールを発射。",
            "- Hold & release LAUNCH to shoot the ball from the lane.",
            "- Tahan & lepas LAUNCH untuk meluncurkan bola dari jalur."), lx, card_y + 238, 18.0f, 0xFFFFFF);
        draw_text(font, frame, dc1_help_tr(help_lang,
            "・L-FLIP / R-FLIP（または左右タップ）でフリッパー操作。",
            "- L-FLIP / R-FLIP (or left/right side tap) for flippers.",
            "- L-FLIP / R-FLIP (atau tap sisi kiri/kanan) untuk flipper."), lx, card_y + 268, 18.0f, 0xFFFFFF);
        draw_text(font, frame, dc1_help_tr(help_lang,
            "・得点：クマ/金魚3000、ポイ2000、リンゴ飴/串1500（×倍率）。",
            "- Scoring: Bear/Slingshot 3000, Poi 2000, Apple/Skewer 1500 (xMult).",
            "- Atas: Beruang 3000, Poi 2000, Apel/Sate 1500, Slingshot 3000."), lx, card_y + 298, 18.0f, 0xFBBF24);

        draw_text(font, frame, dc1_help_tr(help_lang,
            "ヒント：LAUNCHはフルチャージ推奨。隅に挟まったらESCAPE！",
            "TIP: Hold LAUNCH fully; tap ESCAPE if the ball gets cornered!",
            "TIPS: Tahan LAUNCH penuh; pakai ESCAPE jika bola terjepit di sudut!"), lx, card_y + 362, 18.0f, 0x7CFFB2);

        draw_panel_button(font, frame, kBtnHelpClose, dc1_help_close_label(help_lang, help_from_pause),
                          "", false, 146, 56, 72);
    }

    void draw_score_hud(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        // Top-right PC-style glowing orange 8-digit score + multiplier badge
        fill_rect(frame, to_screen_x(622.0f), to_screen_y(4.0f), to_screen_size(170.0f), to_screen_size(56.0f),
                  14, 10, 32, 195);
        stroke_rect(frame, to_screen_x(622.0f), to_screen_y(4.0f), to_screen_size(170.0f), to_screen_size(56.0f),
                    255, 204, 96, 2);
        if (sys_01.valid()) {
            draw_orange_number(frame, sys_01, kHudDigitRects, score, 8, 784.0f, 8.0f, 0.96f);
            blit_native_sized(frame, sys_01, kHudMultLabelRect, 646.0f, 34.0f, 102.0f, 22.0f, 255, true);
            draw_orange_number(frame, sys_01, kHudDigitRects, multiplier, 1, 784.0f, 34.0f, 0.92f);
        } else {
            draw_text_right(font, frame, format_score(score), to_screen_x(782.0f), to_screen_y(10.0f), 22.0f, 0xFFE680);
            draw_text_right(font, frame, "MULT x" + std::to_string(multiplier), to_screen_x(782.0f), to_screen_y(36.0f), 16.0f, 0xFFB8D0);
        }
    }

    void draw_lower_deck_sprites(std::vector<uint8_t>& frame) const {
        // 14-character wheel around center purple tomoe (matches p_005.png)
        if (sys_01.valid()) {
            const float cx = 370.0f, cy = 180.0f, rad = 122.0f;
            const int pulse = (anim_ms / 180) % 14;
            for (int i = 0; i < 14; ++i) {
                const float ang = -kPi * 0.5f + (2.0f * kPi * float(i)) / 14.0f;
                const float ix = cx + std::cos(ang) * rad - 24.0f;
                const float iy = cy + std::sin(ang) * rad - 24.0f;
                int row = 0;
                if (i < wheel_lit_count) row = (i == pulse && matsuri_gauge >= 75) ? 2 : 1;
                blit_native_keyed(frame, sys_01, {i * 49, row * 49, 48, 48}, ix, iy);
            }
            // Animated red octopus at top-left takoyaki chute (puffs & animates rapidly when holding/spitting ball!)
            const int oct_f = (octo_hold_ms > 0) ? ((anim_ms / 85) % 3) : ((anim_ms / 240) % 3);
            const int oct_x[3] = {383, 505, 627};
            const float puff = (octo_hold_ms > 0 && octo_hold_ms <= 260) ? 1.06f : 1.0f;
            const float ow = 112.0f * puff, oh = 165.0f * puff;
            blit_native_sized(frame, sys_01, {oct_x[oct_f], 272, 118, 174},
                              -4.0f - (ow - 112.0f) * 0.4f, -(oh - 165.0f) * 0.3f, ow, oh, 255, true);
            if (octo_hold_ms > 0) {
                const int mrad = (octo_hold_ms <= 160) ? 18 : (11 + ((anim_ms / 70) % 5));
                stroke_circle(frame, to_screen_x(68.0f), to_screen_y(78.0f), mrad, 255, 224, 108, 3, 220);
            }
        }

        // Glowing lane chase bulbs & corner foliage bulbs + active BONUS glow (drawn UNDER goldfish!)
        if (sys_03.valid()) {
            const int lane_phase = (anim_ms / 200) % 4;
            static constexpr float kLeftBulbs[4][2] = {{64.0f, 284.0f}, {118.0f, 276.0f}, {166.0f, 262.0f}, {204.0f, 224.0f}};
            static constexpr float kRightBulbs[4][2] = {{684.0f, 284.0f}, {630.0f, 276.0f}, {584.0f, 262.0f}, {548.0f, 224.0f}};
            for (int i = 0; i < 4; ++i) {
                const bool on = (i == lane_phase || ((i + 2) % 4) == lane_phase);
                const SpriteRect bsr = on ? SpriteRect{108, 948, 26, 26} : SpriteRect{0, 948, 26, 26};
                blit_native_round(frame, sys_03, bsr, kLeftBulbs[i][0], kLeftBulbs[i][1], 26.0f);
                blit_native_round(frame, sys_03, bsr, kRightBulbs[i][0], kRightBulbs[i][1], 26.0f);
            }

            const int corner_phase = (anim_ms / 280) % 3;
            static constexpr float kCornerBulbs[6][2] = {
                {22.0f, 520.0f}, {80.0f, 554.0f}, {138.0f, 582.0f},
                {712.0f, 520.0f}, {654.0f, 554.0f}, {596.0f, 582.0f},
            };
            for (int i = 0; i < 6; ++i) {
                const bool on = ((i % 3) != corner_phase);
                const SpriteRect csr = on ? SpriteRect{168, 906, 38, 38} : SpriteRect{1, 906, 38, 38};
                blit_native_round(frame, sys_03, csr, kCornerBulbs[i][0], kCornerBulbs[i][1], 38.0f);
            }

            // Pixel-locked active BONUS indicators on Lower Deck:
            // 1) Top-Left Takoyaki (3 kue makanan) vs Top-Right Bonus Hole (3 triangles) — exact DCSV.EXE 0x419040 rects!
            // Both slanted sets separate cleanly with ZERO corner bleed along diagonal plane p = y - x!
            const int top_chase = (anim_ms / 240) % 3;
            if (lower_top_bonus_side == 0) {
                // Top-left Takoyaki BONUS: exact system_03 {188, 1198, 100, 140} at (149, 104)
                // Widened box (104, 80, 118, 148) covers 100% of all 6 blue triangles (x=107..217, y=85..223)!
                static constexpr int kTakoTriBand[3][2] = {{44, 96}, {-46, 6}, {-124, -72}};
                const auto& b = kTakoTriBand[top_chase];
                glow_blue_triangles_in_place(frame, stage_01, 104, 80, 118, 148, 1, -1, b[0], b[1]);
                blit_native_sized(frame, sys_03, {188, 1198, 100, 140}, 149.0f, 104.0f, 100.0f, 140.0f, 255, true);
                blit_native_neon(frame, sys_03, {188, 1198, 100, 140}, 149.0f, 104.0f, 100.0f, 140.0f, 165, true);
            } else {
                // Top-right Hole 3-triangle BONUS: exact system_03 {71, 1228, 54, 44} at (552, 187) + 3 clean diagonal triangles!
                static constexpr int kHoleTriBand[3][2] = {{-436, -393}, {-484, -437}, {-542, -485}};
                const auto& b = kHoleTriBand[top_chase];
                glow_blue_triangles_in_place(frame, stage_01, 570, 96, 90, 114, 1, -1, b[0], b[1]);
                blit_native_sized(frame, sys_03, {71, 1228, 54, 44}, 552.0f, 187.0f, 54.0f, 44.0f, 255, true);
                blit_native_neon(frame, sys_03, {71, 1228, 54, 44}, 552.0f, 187.0f, 54.0f, 44.0f, 175, true);
            }

            // 2) Bottom-Left / Bottom-Right Koi BONUS (1:1 native pixel-locked)
            const bool blink_on = ((anim_ms / 450) % 2 == 0);
            if (lower_bonus_side == 0) {
                if (blink_on) {
                    glow_blue_triangles_in_place(frame, stage_01, 186, 422, 70, 72);
                }
                blit_native_sized(frame, sys_03, {131, 1242, 54, 40}, 205.0f, 471.0f, 54.0f, 40.0f, 255, true);
                blit_native_neon(frame, sys_03, {131, 1242, 54, 40}, 205.0f, 471.0f, 54.0f, 40.0f, 170, true);
            } else {
                if (blink_on) {
                    glow_blue_triangles_in_place(frame, stage_01, 490, 422, 70, 72);
                }
                blit_native_sized(frame, sys_03, {131, 1199, 56, 39}, 481.0f, 473.0f, 56.0f, 39.0f, 255, true);
                blit_native_neon(frame, sys_03, {131, 1199, 56, 39}, 481.0f, 473.0f, 56.0f, 39.0f, 170, true);
            }
        }

        // 4 lower-deck 祭 fan lights (PC parity: BLUE outer [0,3], RED inner [1,2] with top-to-bottom flip-spin!)
        if (sys_02.valid()) {
            static constexpr float kFanX[4] = {4.0f, 68.0f, 628.0f, 688.0f};
            for (size_t i = 0; i < 4; ++i) {
                const int fy = (i == 1 || i == 2) ? 237 : 190; // Inner 2 fans RED, outer 2 fans BLUE!
                if (fan_spin_ms[i] > 0) {
                    const float cos_v = std::cos(float(fan_spin_ms[i]) * 0.022f);
                    const float draw_h = std::max(4.0f, 48.0f * std::abs(cos_v));
                    const float draw_y = 308.0f + (48.0f - draw_h) * 0.5f;
                    const int fx = (cos_v >= 0.0f) ? 49 : 0;
                    blit_native_sized(frame, sys_02, {fx, fy, 48, 48}, kFanX[i], draw_y, 48.0f, draw_h, 255, false);
                } else {
                    const int fx = fan_lit[i] ? 49 : 0;
                    blit_native_keyed(frame, sys_02, {fx, fy, 48, 48}, kFanX[i], 308.0f);
                }
            }
            // 2 Goldfish slingshots (drawn OVER BONUS glow, full 98px height + real A=0 alpha!)
            const SpriteRect gf_l = (slingshot_flash_ms > 0)
                ? SpriteRect{106, 453, 98, 90} : SpriteRect{9, 449, 89, 98};
            const SpriteRect gf_r = (slingshot_flash_ms > 0)
                ? SpriteRect{310, 445, 98, 98} : SpriteRect{210, 449, 89, 98};
            blit_native_sized(frame, sys_02, gf_l, 116.0f, 336.0f, float(gf_l.w), float(gf_l.h), 255, false);
            blit_native_sized(frame, sys_02, gf_r, 534.0f, 336.0f, float(gf_r.w), float(gf_r.h), 255, false);

            // 3 Takoyaki balls inside top-left wooden boat tray (normal vs lit when hit!)
            static constexpr float kTakoPos[3][2] = {{111.0f, 47.0f}, {85.0f, 95.0f}, {59.0f, 143.0f}};
            for (int i = 0; i < 3; ++i) {
                const int tx = drop_targets[size_t(i)] ? 253 : 196;
                blit_native_sized(frame, sys_02, {tx, 41, 49, 49},
                                  kTakoPos[i][0], kTakoPos[i][1], 49.0f, 49.0f, 255, false);
            }

            // 3 red torii gates in plunger lane = remaining balls indicator (balls_left: 3 -> 2 -> 1, matching PC!)
            const int torii_count = std::clamp(balls_left, 0, 3);
            for (int t = 0; t < torii_count; ++t) {
                const float ty = 278.0f - float(t) * 52.0f;
                blit_native_sized(frame, sys_02, {196, 218, 56, 44}, 742.0f, ty, 56.0f, 44.0f, 255, true);
            }

            // Left & Right outlane puppy kickback mascots (exact DCSV.EXE 0x41B01D..0x41B293 sprites!)
            auto draw_dog = [&](bool active, int jump_ms, float gx) {
                if (!active) return;
                const int df = (jump_ms > 0) ? 2 : ((anim_ms / 240) % 2);
                static constexpr int kDogSrcX[3] = {696, 745, 794};
                const float lift = (jump_ms > 0) ? (-10.0f * std::sin(float(jump_ms) / 380.0f * kPi)) : 0.0f;
                blit_native_sized(frame, sys_02, {kDogSrcX[df], 1132, 48, 54},
                                  gx, 408.0f + lift, 48.0f, 54.0f, 255, false);
            };
            draw_dog(dog_left_active, dog_left_jump_ms, 1.0f);
            draw_dog(dog_right_active, dog_right_jump_ms, 690.0f);
        }

        // Center Matsuri vortex outer halo ring when Hanabi is ready (keeps purple tomoe crisp!)
        if (matsuri_gauge >= 100) {
            const int pulse_r = 72 + int(std::sin(float(anim_ms) * 0.012f) * 5.0f);
            stroke_circle(frame, to_screen_x(370.0f), to_screen_y(180.0f), pulse_r, 255, 210, 90, 5, 200);
        }

        // Animated plunger rod / Monaka bear spring at bottom-right lane (hugs cleanly under ball!)
        const float py_f = 488.0f + plunger_charge * 52.0f;
        const int py = to_screen_y(py_f);
        if (sys_02.valid()) {
            const int bear_f = (plunger_charge > 0.65f) ? 2 : (plunger_charge > 0.25f ? 1 : 0);
            blit_native_sized(frame, sys_02, {410 + bear_f * 48, 912, 44, 92},
                              748.0f, py_f, 44.0f, std::max(34.0f, 594.0f - py_f), 255, true);
        } else {
            const uint8_t pr = uint8_t(220 + int(plunger_charge * 35.0f));
            const uint8_t pg = uint8_t(175 - int(plunger_charge * 105.0f));
            fill_rect(frame, to_screen_x(754.0f), py, to_screen_size(28.0f),
                      std::max(12, to_screen_y(592.0f) - py), pr, pg, 68);
        }

        // Two main flippers (sharp tapered cream-gold matching PC flippers!)
        draw_capsule(frame, left_main.px, left_main.py,
                     left_main.px + std::cos(left_main.angle) * left_main.length,
                     left_main.py + std::sin(left_main.angle) * left_main.length, 9.0f, 255, 236, 144, 0.78f);
        draw_capsule(frame, right_main.px, right_main.py,
                     right_main.px + std::cos(right_main.angle) * right_main.length,
                     right_main.py + std::sin(right_main.angle) * right_main.length, 9.0f, 255, 236, 144, 0.78f);
    }

    void draw_upper_deck_sprites(std::vector<uint8_t>& frame) const {
        if (sys_02.valid()) {
            // 3 Candy-apple rollover spinner dots (centered on stage_02 yellow glow rings!)
            static constexpr float kSpinX[3] = {276.5f, 369.5f, 461.5f};
            for (size_t i = 0; i < 3; ++i) {
                const int sx = spinner_lit[i] ? 57 : 7;
                blit_native_keyed(frame, sys_02, {sx, 49, 32, 32}, kSpinX[i] - 16.0f, 89.5f);
            }

            // 3 Monaka bear bumpers (transform into Realistic Roaring Bears during kuma_eat_ms!)
            if (kuma_eat_ms > 0 && sys_01.valid()) {
                // Upper 2 bears become sparkling-eye roaring grizzlies (DCSV.EXE 0x41DE25..0x41DE8B)
                blit_native_sized(frame, sys_01, {120, 1787, 120, 100}, 226.0f, 178.0f, 120.0f, 100.0f, 255, false);
                blit_native_sized(frame, sys_01, {120, 1787, 120, 100}, 366.0f, 178.0f, 120.0f, 100.0f, 255, false);
                // Center big bear plays the full 27-frame chomp -> "……" -> "ガァ……？" -> broken teeth -> spit!
                const int idx = std::clamp((3240 - kuma_eat_ms) / 120, 0, 26);
                const int sheet_idx = idx + 2; // Start at (240, 1787) chomp through (480, 2187) blue spit!
                const int col = sheet_idx % 6;
                const int row = sheet_idx / 6;
                blit_native_sized(frame, sys_01, {col * 120, 1787 + row * 100, 120, 100},
                                  298.0f, 307.0f, 120.0f, 100.0f, 255, false);
            } else {
                for (const auto& bmp : upper_bumpers) {
                    const bool lit = bmp.flash_ms > 0;
                    const bool big = (bmp.sprite_kind == 2);
                    const SpriteRect sr = big
                        ? (lit ? SpriteRect{117, 346, 116, 74} : SpriteRect{0, 346, 116, 74})
                        : (lit ? SpriteRect{92, 288, 90, 57} : SpriteRect{0, 288, 90, 57});
                    const float draw_w = bmp.radius * 2.4f;
                    const float draw_h = draw_w * (float(sr.h) / float(sr.w));
                    blit_native_sized(frame, sys_02, sr,
                                      bmp.x - draw_w * 0.5f, bmp.y - draw_h * 0.48f, draw_w, draw_h, 255, true);
                }
            }

            // Top-left Hanabi bomb: exact 10-frame fuse burn -> explosion strip from DCSV.EXE 0x417B37..0x417CE1!
            const int fuse_frame = std::clamp(current_bomb_fuse_frame(), 0, kBombFuseFrames - 1);
            const SpriteRect msr{fuse_frame * 97, 1237, 96, 70};
            blit_native_sized(frame, sys_02, msr, 0.0f, 0.0f, 96.0f, 70.0f, 255, false);

            // Real fishing hook sprite from system_02.CRX (DCSV.EXE 0x41D40E):
            // hit 0 = glowing pink neon ON; hit >= 1 = pink neon OFF in place ({630,1132,32,64}, no dark box!)
            if (hook_hits >= 1) {
                dim_baked_hook_neon(frame, stage_02);
                blit_native_sized(frame, sys_02, {630, 1132, 32, 64}, 191.0f, 7.0f, 32.0f, 64.0f, 255, false);
            }

            // 4 golden bamboo posts standing around the green bonus hole right below the mortar tube
            static constexpr float kPostPos[4][2] = {{16.0f, 94.0f}, {32.0f, 114.0f}, {60.0f, 114.0f}, {74.0f, 92.0f}};
            for (int i = 0; i < 4; ++i) {
                blit_native_sized(frame, sys_02, {276, 1154, 14, 22}, kPostPos[i][0], kPostPos[i][1], 11.0f, 20.0f, 255, true);
            }

            // Bottom-right Utamaru holding red/white target (real A=0 alpha -> keep white fur!)
            const SpriteRect ut_sr = (utamaru_cooldown_ms > 0)
                ? SpriteRect{82, 1132, 67, 104}
                : SpriteRect{0, 1132, 70, 104};
            blit_native_sized(frame, sys_02, ut_sr, 486.0f, 404.0f, 70.0f, 102.0f, 255, false);

            // 4 full oval stall lights along right lane (chase + bright lit glow when ball rolls over them!)
            const int chase = (anim_ms / 220) % 4;
            static constexpr float kOvalPos[4][2] = {{598.0f, 214.0f}, {642.0f, 272.0f}, {664.0f, 336.0f}, {656.0f, 402.0f}};
            for (int i = 0; i < 4; ++i) {
                const bool on = (i == chase) || (oval_glow_ms[size_t(i)] > 0);
                const SpriteRect osr = on ? SpriteRect{49, 90, 48, 48} : SpriteRect{0, 90, 48, 48};
                blit_native_sized(frame, sys_02, osr,
                                  kOvalPos[i][0] - 20.0f, kOvalPos[i][1] - 24.0f, 40.0f, 46.0f, on ? 255 : 220, false);
            }

            // 5 glowing curved red/gold "saus" rail neon segments behind the 4 food skewers (DCSV.EXE 0x41CAB4..0x41CE50)
            struct RailNeonSpec {
                SpriteRect bright_src;
                SpriteRect dim_src;
                float dst_x, dst_y;
            };
            static constexpr RailNeonSpec kRailNeon[5] = {
                {{714, 331, 55, 50}, {643, 319, 54, 50}, 132.0f, 521.0f}, // Rail0 (bottom)
                {{714, 260, 69, 70}, {643, 248, 70, 70},  76.0f, 465.0f}, // Rail1
                {{714, 196, 56, 63}, {643, 188, 54, 59},  41.0f, 404.0f}, // Rail2
                {{714, 138, 55, 57}, {643, 132, 55, 55},  20.0f, 335.0f}, // Rail3
                {{714, 106, 48, 31}, {643, 106, 47, 24},  22.0f, 269.0f}, // Rail4 (top)
            };
            for (size_t i = 0; i < 5; ++i) {
                if (rail_glow_ms[i] <= 0) continue;
                const SpriteRect& rsr = (rail_glow_ms[i] > 220) ? kRailNeon[i].bright_src : kRailNeon[i].dim_src;
                blit_native_sized(frame, sys_02, rsr, kRailNeon[i].dst_x, kRailNeon[i].dst_y,
                                  float(rsr.w), float(rsr.h), 255, false);
            }

            // 4 Left festival skewers along the red rails (Yakitori, Squid, Corn, Sausage — sizzling anim!)
            static constexpr SpriteRect kSkewerOff[4] = {
                {0, 955, 82, 66}, {0, 854, 90, 71}, {9, 772, 69, 65}, {10, 678, 73, 71}
            };
            static constexpr SpriteRect kSkewerOn[4] = {
                {92, 955, 80, 66}, {92, 854, 89, 71}, {100, 772, 69, 65}, {101, 678, 73, 71}
            };
            static constexpr float kSkewerDraw[4][2] = {{-2.0f, 286.0f}, {-2.0f, 366.0f}, {38.0f, 444.0f}, {82.0f, 512.0f}};
            for (size_t i = 0; i < 4; ++i) {
                const bool sizzling = (skewer_sizzle_ms[i] > 0);
                const bool lit = sizzling ? ((anim_ms / 75) % 2 == 0) : skewer_lit[i];
                const float jx = sizzling ? (((anim_ms / 60) % 2 == 0) ? 2.5f : -2.5f) : 0.0f;
                const float jy = sizzling ? (((anim_ms / 90) % 2 == 0) ? -2.0f : 1.5f) : 0.0f;
                const SpriteRect sr = lit ? kSkewerOn[i] : kSkewerOff[i];
                blit_native_sized(frame, sys_02, sr, kSkewerDraw[i][0] + jx, kSkewerDraw[i][1] + jy,
                                  float(sr.w), float(sr.h), 255, false);
            }

            // Glowing neon "荒巻鮭" kanji + blinking round salmon eye (exact DCSV.EXE 0x41C85D..0x41C9F9!)
            static constexpr SpriteRect kKanjiOff[3] = {
                {432, 671, 44, 56}, {416, 739, 44, 65}, {420, 825, 44, 56}
            };
            static constexpr SpriteRect kKanjiOn[3] = {
                {502, 671, 44, 56}, {486, 739, 44, 65}, {490, 825, 44, 56}
            };
            static constexpr float kKanjiDraw[3][2] = {{130.0f, 200.0f}, {126.0f, 268.0f}, {126.0f, 344.0f}};
            const bool salmon_blink_on = ((anim_ms / 500) % 2 == 0) || (hook_cooldown_ms > 0) ||
                                         (skewer_sizzle_ms[0] > 0 || skewer_sizzle_ms[1] > 0 ||
                                          skewer_sizzle_ms[2] > 0 || skewer_sizzle_ms[3] > 0);
            const int lit_kanji = (matsuri_gauge >= 75) ? 3 : (matsuri_gauge >= 40 ? 2 : (matsuri_gauge >= 15 ? 1 : 0));
            for (int i = 0; i < 3; ++i) {
                const bool on = salmon_blink_on || (i < lit_kanji);
                const SpriteRect sr = on ? kKanjiOn[i] : kKanjiOff[i];
                blit_native_sized(frame, sys_02, sr, kKanjiDraw[i][0], kKanjiDraw[i][1],
                                  float(sr.w), float(sr.h), 255, false);
            }
            if (salmon_blink_on) {
                // Exact salmon glowing yellow/blue round eye in system_02.CRX: {609, 1132, 20, 20} at (173, 109)!
                blit_native_sized(frame, sys_02, {609, 1132, 20, 20}, 173.0f, 109.0f, 20.0f, 20.0f, 255, false);
            }
        }

        // Top-right arch & bottom-right foliage glowing bulbs from system_03.CRX (matches f_012/f_016!)
        if (sys_03.valid()) {
            const int arch_phase = (anim_ms / 240) % 3;
            static constexpr float kArchBulbs[3][2] = {{626.0f, 24.0f}, {736.0f, 96.0f}, {778.0f, 174.0f}};
            static constexpr float kBotBulbs[3][2] = {{628.0f, 582.0f}, {666.0f, 558.0f}, {706.0f, 540.0f}};
            for (int i = 0; i < 3; ++i) {
                const bool on_a = (i != arch_phase);
                const SpriteRect asr = on_a ? SpriteRect{168, 906, 38, 38} : SpriteRect{1, 906, 38, 38};
                blit_native_round(frame, sys_03, asr, kArchBulbs[i][0], kArchBulbs[i][1], 38.0f);
                const bool on_b = (i == arch_phase || ((i + 1) % 3) == arch_phase);
                const SpriteRect bsr = on_b ? SpriteRect{108, 948, 26, 26} : SpriteRect{0, 948, 26, 26};
                blit_native_round(frame, sys_03, bsr, kBotBulbs[i][0], kBotBulbs[i][1], 26.0f);
            }
            // Vivid neon BONUS text (1:1 native pixel-locked) & exact slanted 1-by-1 triangle chase!
            const int cascade4 = (anim_ms / 240) % 4;
            const int cascade3 = (anim_ms / 240) % 3;
            if (upper_bonus_side == 0) {
                blit_native_sized(frame, sys_03, {2, 1199, 67, 68}, 99.0f, 46.0f, 67.0f, 68.0f, 255, true);
                blit_native_neon(frame, sys_03, {2, 1199, 67, 68}, 99.0f, 46.0f, 67.0f, 68.0f, 180, true);
                // 4 slanted triangles separated cleanly along 5*y - 2*x (zero neighbor corner bleed!)
                static constexpr int kLeftTriRange[4][2] = {
                    {978, 1185}, {788, 977}, {598, 787}, {405, 597}
                };
                const auto& r = kLeftTriRange[cascade4];
                glow_blue_triangles_in_place(frame, stage_02, 38, 114, 68, 143, 5, -2, r[0], r[1]);
            } else {
                // Clean height 29 (y=1198..1226; rows 1227..1228 empty) at exact 1:1 native position!
                blit_native_sized(frame, sys_03, {71, 1198, 58, 29}, 480.0f, 563.0f, 58.0f, 29.0f, 255, true);
                blit_native_neon(frame, sys_03, {71, 1198, 58, 29}, 480.0f, 563.0f, 58.0f, 29.0f, 180, true);
                // 3 Utamaru triangles separated cleanly along 5*y - x (bottom -> top, 1 at a time!)
                static constexpr int kBotTriRange[3][2] = {
                    {2196, 2320}, {2078, 2195}, {1950, 2077}
                };
                const auto& r = kBotTriRange[cascade3];
                glow_blue_triangles_in_place(frame, stage_02, 495, 495, 48, 76, 5, -1, r[0], r[1]);
            }
        }

        // 3 Goldfish poi scoops (real broken blue-star textures + 3-hop jumping goldfish from DCSV.EXE 0x4176A2!)
        if (sys_02.valid()) {
            static constexpr float kPoiDraw[3][2] = {{592.0f, 421.0f}, {578.0f, 322.0f}, {520.0f, 244.0f}};
            static constexpr int kPoiBrokenSrcX[3] = {392, 441, 490};
            for (size_t i = 0; i < 3; ++i) {
                if (!poi_broken[i]) continue;
                blit_native_sized(frame, sys_02, {kPoiBrokenSrcX[i], 1083, 48, 48},
                                  kPoiDraw[i][0], kPoiDraw[i][1], 48.0f, 48.0f, 255, false);
            }
            if (poi_seq_ms > 0) {
                struct PoiHopFrame { int src_x; float dx, dy; };
                static constexpr PoiHopFrame kHopFrames[8] = {
                    {  0, 592.0f, 421.0f}, { 49, 592.0f, 373.0f},
                    { 98, 578.0f, 322.0f}, {147, 578.0f, 322.0f},
                    {196, 520.0f, 244.0f}, {245, 520.0f, 244.0f},
                    {294, 520.0f, 244.0f}, {343, 520.0f, 244.0f},
                };
                const int step = std::clamp((1350 - poi_seq_ms) / 150, 0, 8);
                if (step < 8) {
                    const auto& hf = kHopFrames[step];
                    blit_native_sized(frame, sys_02, {hf.src_x, 1083, 48, 48},
                                      hf.dx, hf.dy, 48.0f, 48.0f, 255, false);
                }
            }
        }

        // 4 Left skewer lane lit indicators
        static constexpr float kSkewerPos[4][2] = {{38.0f, 320.0f}, {52.0f, 400.0f}, {78.0f, 474.0f}, {124.0f, 542.0f}};
        for (size_t i = 0; i < 4; ++i) {
            if (!skewer_lit[i]) continue;
            fill_circle(frame, to_screen_x(kSkewerPos[i][0]), to_screen_y(kSkewerPos[i][1]), 16, 255, 206, 90, 150);
        }

        // Upper-left neon salmon flipper
        draw_capsule(frame, left_upper.px, left_upper.py,
                     left_upper.px + std::cos(left_upper.angle) * left_upper.length,
                     left_upper.py + std::sin(left_upper.angle) * left_upper.length, 8.5f, 116, 255, 168);
    }

    void draw_playing(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        const Image& bg = (deck == 0) ? stage_01 : stage_02;
        if (bg.valid()) blit_native(frame, bg, {0, 0, bg.w, bg.h}, 0, 0);
        else fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 32, 24, 58);

        if (deck == 0) draw_lower_deck_sprites(frame);
        else draw_upper_deck_sprites(frame);

        draw_score_hud(font, frame);

        // Clean metallic pearl pinball sphere (hidden while swallowed inside Octopus, 3-hop poi, or Real Kuma!)
        if (octo_hold_ms <= 140 && poi_seq_ms == 0 && kuma_eat_ms == 0) {
            const int br = to_screen_size(kBallRadius);
            const int bcx = to_screen_x(bx);
            const int bcy = to_screen_y(by);
            fill_circle(frame, bcx + 2, bcy + 3, br, 18, 14, 34, 150);
            fill_circle(frame, bcx, bcy, br, 218, 224, 246);
            fill_circle(frame, bcx - 2, bcy - 2, std::max(3, br - 3), 244, 246, 255);
            fill_circle(frame, bcx - 4, bcy - 4, std::max(2, br / 3), 255, 255, 255);
        }

        // Live sizzling steam, hook glint, bomb fuse sparks & detonation burst on playfield
        draw_fireworks(frame);

        // Floating score popups (with comic starburst bubble from system_03.CRX matching f_014!)
        for (const auto& p : popups) {
            if (sys_03.valid()) {
                const float bw = (p.text.size() > 8) ? 116.0f : 86.0f;
                blit_native_sized(frame, sys_03, {356, 954, 58, 36}, p.x - bw * 0.5f, p.y - 8.0f, bw, 36.0f, 232, false);
            }
            draw_text_centered(font, frame, p.text, to_screen_x(p.x), to_screen_y(p.y), 18.0f,
                               sys_03.valid() ? 0x3A1666 : p.color);
        }

        // Native READY / GO! / FAIL banners (all 3 directly from PIN/system_03.CRX!)
        if (banner_ms > 0) {
            const uint8_t alpha = uint8_t(std::clamp((banner_ms * 255) / 350, 0, 235));
            if (sys_03.valid() && banner_kind == 1) {
                blit_native_sized(frame, sys_03, {0, 0, 336, 108}, 232.0f, 260.0f, 336.0f, 108.0f, alpha, true);
            } else if (sys_03.valid() && banner_kind == 2) {
                blit_native_sized(frame, sys_03, {0, 110, 222, 110}, 289.0f, 264.0f, 222.0f, 110.0f, alpha, true);
            } else if (sys_03.valid() && banner_kind == 3) {
                // Exact glossy magenta FAIL texture in PIN/system_03.CRX: x=0..248, y=335..443 (row 334 empty!)
                blit_native_sized(frame, sys_03, {0, 335, 249, 109}, 275.0f, 256.0f, 249.0f, 109.0f, alpha, false);
            } else if (banner_kind == 3) {
                draw_text_centered(font, frame, "FAIL", kPlayX + kPlayW / 2, to_screen_y(284.0f), 54.0f, 0xFF6BC8);
            } else if (maturi_02.valid()) {
                blit_native(frame, maturi_02, {0, 0, maturi_02.w, maturi_02.h}, 0, 0, alpha);
            }
        }

        // Pause overlay
        if (paused) {
            if (help_open) { draw_help_overlay(font, frame); return; }
            fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 0, 0, 0, 175);
            const int cx = kPlayX + kPlayW / 2;
            draw_text_centered(font, frame, dc1_ui_paused(), cx, to_screen_y(112), 36.0f, 0xFFE680);
            const char* opts[4] = {dc1_ui_resume(), dc1_help_pause_label(), dc1_ui_restart(), dc1_ui_return_title()};
            for (int i = 0; i < 4; ++i) {
                const ScreenRect r{to_screen_x(240), to_screen_y(float(176 + i * 72)), to_screen_size(320), to_screen_size(58)};
                draw_panel_button(font, frame, r, opts[i], "", i == 0, i == 1 ? 48 : 56, i == 1 ? 86 : 82, i == 1 ? 152 : 140);
            }
            return;
        }

        // Game Over overlay (clean, universal, centered)
        if (game_over) {
            fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 0, 0, 0, 165);
            if (sys_03.valid()) {
                blit_native_sized(frame, sys_03, {0, 222, 444, 112}, 178.0f, 32.0f, 444.0f, 102.0f, 255, true);
            }
            const int card_x = to_screen_x(130), card_y = to_screen_y(144);
            const int card_w = to_screen_size(540), card_h = to_screen_size(348);
            const int card_cx = card_x + card_w / 2;
            fill_rect(frame, card_x, card_y, card_w, card_h, 14, 20, 42, 232);
            stroke_rect(frame, card_x, card_y, card_w, card_h, 255, 198, 110, 3);
            if (!sys_03.valid()) {
                draw_text_centered(font, frame, "GAME OVER", card_cx, card_y + 18, 34.0f, 0xFF9E9E);
            }
            draw_text(font, frame, "FINAL SCORE", card_x + 48, card_y + 72, 26.0f, 0xDCE8FF);
            draw_text_right(font, frame, format_score(score), card_x + card_w - 48, card_y + 72, 28.0f, 0xFFE680);
            draw_text(font, frame, "HANABI BONUS", card_x + 48, card_y + 128, 24.0f, 0xDCE8FF);
            draw_text_right(font, frame, "x" + std::to_string(hanabi_count), card_x + card_w - 48, card_y + 128, 24.0f, 0xA8F0C6);
            draw_text(font, frame, "BEST SCORE", card_x + 48, card_y + 184, 24.0f, 0xB8CBEF);
            const int best = rankings.empty() ? score : std::max(score, rankings[0].score);
            draw_text_right(font, frame, format_score(best), card_x + card_w - 48, card_y + 184, 24.0f, 0xFFFFFF);

            draw_panel_button(font, frame, {to_screen_x(190), to_screen_y(410), to_screen_size(190), to_screen_size(60)},
                              dc1_ui_retry(), "", true, 54, 134, 86);
            draw_panel_button(font, frame, {to_screen_x(420), to_screen_y(410), to_screen_size(190), to_screen_size(60)},
                              dc1_ui_title(), "", false, 116, 56, 70);
        }
    }

    void draw(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        if (!frame) return;
        frame->assign(size_t(kScreenW) * kScreenH * 4, 0);
        for (size_t i = 3; i < frame->size(); i += 4) (*frame)[i] = 255;

        draw_side_panels(font, *frame);
        if (mode == Mode::Title) {
            draw_title(font, *frame);
            if (help_open) draw_help_overlay(font, *frame);
            return;
        }
        if (mode == Mode::Hanabi) { draw_hanabi(font, *frame); return; }
        draw_playing(font, *frame);
    }
};

DcsvPinballMinigame::DcsvPinballMinigame() : impl_(std::make_unique<Impl>()) {}
DcsvPinballMinigame::~DcsvPinballMinigame() = default;

void DcsvPinballMinigame::configure(const std::string& data_dir,
                                    const std::string& rank_file_path, uint32_t seed) {
    impl_->data_dir = data_dir;
    impl_->rank_path = rank_file_path;
    impl_->rng = seed ? seed : 1u;
    impl_->assets_loaded = false;
    impl_->load_rankings();
    impl_->ensure_assets();
}

void DcsvPinballMinigame::reset_game() {
    impl_->reset_game();
}

bool DcsvPinballMinigame::enter_title() {
    impl_->ensure_assets();
    impl_->mode = Mode::Title;
    impl_->outcome = Outcome::None;
    impl_->ranking_open = false;
    impl_->menu_cursor = 0;
    impl_->pointer_down = false;
    impl_->sparks.clear();
    impl_->rockets.clear();
    impl_->title_firework_ms = 250;
    return true;
}

bool DcsvPinballMinigame::enter_play() {
    impl_->ensure_assets();
    impl_->mode = Mode::Playing;
    impl_->outcome = Outcome::None;
    impl_->paused = false;
    impl_->pointer_down = false;
    impl_->left_flip_down = false;
    impl_->right_flip_down = false;
    return true;
}

bool DcsvPinballMinigame::enter_hanabi() {
    impl_->ensure_assets();
    impl_->mode = Mode::Hanabi;
    impl_->outcome = Outcome::None;
    impl_->pointer_down = false;
    ++impl_->hanabi_count;
    impl_->multiplier = std::min(kMaxMultiplier, impl_->multiplier + 1);
    impl_->hanabi_bonus = 3000;
    impl_->score = std::min(kMaxScore, impl_->score + 3000);
    impl_->hanabi_timer_ms = 9500;
    impl_->hanabi_auto_ms = 250;
    impl_->sparks.clear();
    impl_->rockets.clear();
    impl_->popups.clear();
    impl_->launch_rocket(240.0f, 150.0f);
    impl_->launch_rocket(560.0f, 140.0f);
    return true;
}

void DcsvPinballMinigame::update(uint32_t elapsed_ms) { impl_->update(elapsed_ms); }
void DcsvPinballMinigame::pointer(int action, int x, int y) { impl_->pointer(action, x, y); }
void DcsvPinballMinigame::key(Dc2dmMinigame::Key k) { impl_->key(k); }
void DcsvPinballMinigame::draw(const FontRenderer* font, std::vector<uint8_t>* frame) const { impl_->draw(font, frame); }

bool DcsvPinballMinigame::active() const { return impl_->mode != Mode::Idle; }
DcsvPinballMinigame::Mode DcsvPinballMinigame::mode() const { return impl_->mode; }
DcsvPinballMinigame::Outcome DcsvPinballMinigame::outcome() const { return impl_->outcome; }
int DcsvPinballMinigame::score() const { return impl_->score; }
int DcsvPinballMinigame::balls_left() const { return impl_->balls_left; }
int DcsvPinballMinigame::deck() const { return impl_->deck; }
float DcsvPinballMinigame::ball_x() const { return impl_->bx; }
float DcsvPinballMinigame::ball_y() const { return impl_->by; }
int DcsvPinballMinigame::matsuri_gauge() const { return impl_->matsuri_gauge; }
int DcsvPinballMinigame::multiplier() const { return impl_->multiplier; }
int DcsvPinballMinigame::hanabi_bonus() const { return impl_->hanabi_bonus; }
bool DcsvPinballMinigame::paused() const { return impl_->paused; }
bool DcsvPinballMinigame::left_flipper_down() const { return impl_->left_flip_down; }
bool DcsvPinballMinigame::right_flipper_down() const { return impl_->right_flip_down; }
const std::vector<DcsvPinballMinigame::RankingEntry>& DcsvPinballMinigame::rankings() const { return impl_->rankings; }

std::string DcsvPinballMinigame::take_se_request() {
    if (impl_->se_queue.empty()) return {};
    std::string out = std::move(impl_->se_queue.front());
    impl_->se_queue.pop_front();
    return out;
}

std::string DcsvPinballMinigame::take_voice_request() {
    if (impl_->voice_queue.empty()) return {};
    std::string out = std::move(impl_->voice_queue.front());
    impl_->voice_queue.pop_front();
    return out;
}

int DcsvPinballMinigame::escape_cooldown_ms() const { return impl_->escape_cooldown_ms; }
int DcsvPinballMinigame::bomb_fuse_frame() const { return impl_->current_bomb_fuse_frame(); }
int DcsvPinballMinigame::hook_hits() const { return impl_->hook_hits; }
bool DcsvPinballMinigame::octopus_holding() const { return impl_->octo_hold_ms > 0; }

} // namespace dc4scene
