#include "arisa32/dcsv_pinball_minigame.h"
#include "arisa32/crx.h"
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
constexpr int kMaxRanking = 5;

struct ScreenRect {
    int x = 0, y = 0, w = 0, h = 0;
    bool contains(int px, int py) const {
        return px >= x && py >= y && px < x + w && py < y + h;
    }
};

struct SpriteRect {
    int x = 0, y = 0, w = 0, h = 0;
};

// Margin arcade buttons outside the 960x720 table.
// Top-left (x=0..160, y=0..225) stays empty for Android's floating Back/Sidemenu pills.
constexpr ScreenRect kBtnLeftFlip = {14, 430, 132, 260};
constexpr ScreenRect kBtnPause = {1134, 20, 132, 58};
constexpr ScreenRect kBtnHanabi = {1134, 140, 132, 86};
constexpr ScreenRect kBtnLaunch = {1134, 248, 132, 156};
constexpr ScreenRect kBtnRightFlip = {1134, 430, 132, 260};

// Title / Ranking / GameOver right-margin pad
constexpr ScreenRect kBtnMenuUp = {1144, 180, 112, 72};
constexpr ScreenRect kBtnMenuDown = {1144, 266, 112, 72};
constexpr ScreenRect kBtnMenuOk = {1144, 366, 112, 84};
constexpr ScreenRect kBtnMenuBack = {1144, 470, 112, 72};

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
                  float rad, uint8_t r, uint8_t g, uint8_t b) {
    const int sx0 = to_screen_x(x0), sy0 = to_screen_y(y0);
    const int sx1 = to_screen_x(x1), sy1 = to_screen_y(y1);
    const int sr = to_screen_size(rad);
    const int steps = std::max(8, int(std::hypot(float(sx1 - sx0), float(sy1 - sy0)) / 3.0f));
    for (int i = 0; i <= steps; ++i) {
        const float t = float(i) / float(steps);
        const int cx = int(std::lround(sx0 + (sx1 - sx0) * t));
        const int cy = int(std::lround(sy0 + (sy1 - sy0) * t));
        const int cur_r = std::max(3, int(std::lround(sr * (1.0f - 0.28f * t))));
        fill_circle(frame, cx, cy, cur_r + 2, 30, 24, 18, 255);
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

void draw_text(const FontRenderer* font, std::vector<uint8_t>& frame,
               const std::string& str, int x, int y, float size, uint32_t color = 0xFFFFFF) {
    if (!font || str.empty()) return;
    font->rasterize_line(ascii_u16(str), x, y + int(std::lround(size * 0.85f)), &frame,
                         kScreenW, kScreenH, size, color, false, 0, false);
}

void draw_text_centered(const FontRenderer* font, std::vector<uint8_t>& frame,
                        const std::string& str, int cx, int y, float size, uint32_t color = 0xFFFFFF) {
    if (!font || str.empty()) return;
    const auto u16 = ascii_u16(str);
    const int w = font->text_width(u16, size, false, false);
    font->rasterize_line(u16, cx - w / 2, y + int(std::lround(size * 0.85f)), &frame,
                         kScreenW, kScreenH, size, color, false, 0, false);
}

void draw_text_right(const FontRenderer* font, std::vector<uint8_t>& frame,
                     const std::string& str, int right_x, int y, float size, uint32_t color = 0xFFFFFF) {
    if (!font || str.empty()) return;
    const auto u16 = ascii_u16(str);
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
    Slingshot,
    Kickback,
    DropTarget0,
    DropTarget1,
    DropTarget2,
    Vortex,
    BonusHole,
};

MaskKind classify_mask_pixel(uint8_t r, uint8_t g, uint8_t b, int deck) {
    // White open playfield or cyan flipper sweep zone (flippers handled analytically)
    if (r > 235 && g > 235 && b > 235) return MaskKind::Open;
    if (r < 25 && g > 160 && b > 210) return MaskKind::Open;
    if (r < 25 && g < 70 && b > 70 && b < 120 && deck == 0) return MaskKind::Open;

    if (deck == 0) {
        if (r > 210 && g < 30 && b < 55) return MaskKind::Slingshot;
        if (r > 130 && g < 30 && b > 45 && b < 100) return MaskKind::Kickback;
        if (r > 125 && r < 150 && g > 190 && b > 140 && b < 175) return MaskKind::DropTarget0;
        if (r > 155 && r < 185 && g > 200 && b > 140 && b < 175) return MaskKind::DropTarget1;
        if (r > 185 && r < 215 && g > 215 && b > 140 && b < 175) return MaskKind::DropTarget2;
        if (r > 55 && r < 190 && g < 110 && b > 45 && b < 175) return MaskKind::Vortex;
        if (r > 115 && r < 190 && std::abs(int(r) - int(g)) < 8 && std::abs(int(g) - int(b)) < 8) {
            return MaskKind::BonusHole;
        }
        return MaskKind::Wall;
    }

    // Deck 1 (upper table): bumpers & holes handled analytically so ignore bumper colors as walls
    if (r > 215 && g > 85 && g < 120 && b < 45) return MaskKind::Open;   // Center orange bumper
    if (r > 210 && g < 30 && b > 105 && b < 150) return MaskKind::Open;  // Top-left pink bumper
    if (r > 210 && g < 30 && b > 25 && b < 60) return MaskKind::Open;    // Top-right red bumper
    if (r < 30 && g > 235 && b < 30) return MaskKind::BonusHole;         // Bottom-right green hole
    if (r > 125 && r < 165 && g > 190 && b > 225) return MaskKind::Open; // Goldfish ramp interior
    if (r > 155 && g > 150 && b < 175) return MaskKind::Open;            // Left yellow bonus lanes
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
    bool paused = false;
    bool game_over = false;
    int menu_cursor = 0;

    // Gameplay state
    int score = 0;
    int balls_left = 3;
    int deck = 0; // 0 = lower (stage_01), 1 = upper (stage_02)
    int multiplier = 1;
    int matsuri_gauge = 0; // 0..100
    int hanabi_count = 0;
    int hanabi_bonus = 0;
    int hanabi_timer_ms = 0;
    int hanabi_auto_ms = 0;
    int title_anim_ms = 0;
    int title_firework_ms = 600;
    int banner_ms = 0;
    bool ranking_recorded = false;

    // Ball & plunger physics
    float bx = 768.0f, by = 480.0f;
    float bvx = 0.0f, bvy = 0.0f;
    bool on_plunger = true;
    bool plunger_held = false;
    float plunger_charge = 0.0f;
    int hole_hold_ms = 0;
    float hole_eject_vx = 0.0f, hole_eject_vy = 0.0f;
    int stuck_ms = 0;
    int target_cooldown_ms = 0;
    std::array<bool, 3> drop_targets = {false, false, false};

    bool left_flip_down = false;
    bool right_flip_down = false;
    bool pointer_down = false;

    Flipper left_main{224.0f, 526.0f, 98.0f, 0.42f, -0.48f, 0.42f, 0.42f, true};
    Flipper right_main{514.0f, 526.0f, 98.0f, kPi - 0.42f, kPi + 0.48f, kPi - 0.42f, kPi - 0.42f, false};
    Flipper left_upper{216.0f, 492.0f, 92.0f, 0.08f, -0.58f, 0.08f, 0.08f, true};
    std::array<Bumper, 3> upper_bumpers = {{
        {286.0f, 226.0f, 30.0f, 1000, 0, 0},
        {424.0f, 226.0f, 28.0f, 1000, 0, 1},
        {355.0f, 356.0f, 44.0f, 1500, 0, 2},
    }};

    std::vector<PopupText> popups;
    std::vector<Spark> sparks;
    std::vector<Rocket> rockets;
    std::vector<RankingEntry> rankings;
    std::deque<std::string> se_queue;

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
        stuck_ms = 0;
    }

    void reset_game() {
        ensure_assets();
        score = 0;
        balls_left = 3;
        multiplier = 1;
        matsuri_gauge = 0;
        hanabi_count = 0;
        hanabi_bonus = 0;
        paused = false;
        game_over = false;
        ranking_recorded = false;
        drop_targets = {false, false, false};
        popups.clear();
        sparks.clear();
        rockets.clear();
        place_ball_on_plunger();
        banner_ms = 900;
    }

    void add_score(int pts, float gx, float gy, const std::string& label = {}, uint32_t col = 0xFFE680) {
        const int total = pts * multiplier;
        score += total;
        if (popups.size() < 12) {
            const std::string txt = label.empty() ? ("+" + format_score(total)) : (label + " +" + format_score(total));
            popups.push_back({gx, gy, 0, 820, txt, col});
        }
    }

    void charge_matsuri(int delta) {
        matsuri_gauge = std::min(100, matsuri_gauge + delta);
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

    void release_plunger() {
        if (!on_plunger) return;
        const float power = std::clamp(plunger_charge, 0.35f, 1.0f);
        on_plunger = false;
        plunger_held = false;
        plunger_charge = 0.0f;
        bvx = 0.0f;
        bvy = -(22.0f + power * 14.0f); // Full charge = -36.0 (snappy launch straight up to upper deck!)
        queue_se("012.pcm");
    }

    void trigger_hanabi_transition() {
        if (mode != Mode::Playing || game_over) return;
        matsuri_gauge = 0;
        left_flip_down = false;
        right_flip_down = false;
        plunger_held = false;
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
        if (y < 0 || y >= m.h) return MaskKind::Open;
        // Plunger lane on lower deck (x=750..792): ignore gate line (y=368) and spring bands (y=494..565).
        if (cur_deck == 0 && x >= 750 && x <= 792 && y < 564) return MaskKind::Open;
        const uint8_t* p = m.rgba.data() + (size_t(y) * m.w + size_t(x)) * 4;
        return classify_mask_pixel(p[0], p[1], p[2], cur_deck);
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
            queue_se("008.pcm");
        }
    }

    void handle_special_hit(MaskKind kind) {
        if (target_cooldown_ms > 0) return;
        if (kind == MaskKind::Slingshot) {
            add_score(500, bx, by);
            charge_matsuri(5);
            target_cooldown_ms = 140;
            queue_se("011.pcm");
            return;
        }
        if (kind == MaskKind::Kickback) {
            bvy = -13.5f;
            bvx = bx < 400.0f ? 3.5f : -3.5f;
            add_score(1000, bx, by, "SAVE");
            charge_matsuri(8);
            target_cooldown_ms = 240;
            queue_se("014.pcm");
            return;
        }
        if (kind == MaskKind::DropTarget0 || kind == MaskKind::DropTarget1 || kind == MaskKind::DropTarget2) {
            const size_t idx = size_t(int(kind) - int(MaskKind::DropTarget0));
            target_cooldown_ms = 180;
            if (!drop_targets[idx]) {
                drop_targets[idx] = true;
                add_score(1500, bx, by, "TARGET", 0x9EFFA8);
                charge_matsuri(15);
                queue_se("015.pcm");
                if (drop_targets[0] && drop_targets[1] && drop_targets[2]) {
                    drop_targets = {false, false, false};
                    multiplier = std::min(5, multiplier + 1);
                    add_score(5000, bx, by - 18.0f, "BONUS x" + std::to_string(multiplier), 0xFFD760);
                    charge_matsuri(30);
                }
            }
            return;
        }
        if (kind == MaskKind::Vortex) {
            target_cooldown_ms = 320;
            add_score(1500, 370.0f, 180.0f, "MATSURI", 0xF0A8FF);
            charge_matsuri(25);
            queue_se("020.pcm");
            if (matsuri_gauge >= 100) trigger_hanabi_transition();
            return;
        }
        if (kind == MaskKind::BonusHole && !on_plunger) {
            hole_hold_ms = 360;
            hole_eject_vx = bx > 400.0f ? -6.5f : 6.5f;
            hole_eject_vy = 5.5f;
            bvx = 0.0f;
            bvy = 0.0f;
            add_score(3000, bx, by, "HOLE BONUS", 0x99EEFF);
            charge_matsuri(25);
            target_cooldown_ms = 550;
            queue_se("022.pcm");
        }
    }

    void step_ball_substep(float sub_step) {
        if (hole_hold_ms > 0) return;

        // Gravity & subtle air damping
        bvy += 0.24f * sub_step;
        bvx *= std::pow(0.9992f, sub_step);
        bvy *= std::pow(0.9992f, sub_step);

        // Keep ball inside right plunger lane while shooting upward on Lower Deck
        if (deck == 0 && bx > 744.0f && bvy < 0.0f) {
            bx = std::clamp(bx, 762.0f, 778.0f);
        }

        // Clamp max speed so ball never tunnels (higher ceiling in plunger lane for strong launch)
        const float max_spd = (deck == 0 && bx > 744.0f && bvy < 0.0f) ? 38.0f : 26.0f;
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
                // Smooth guide from right plunger lane around the upper festival stall arc
                bx = 768.0f;
                bvy = std::min(bvy, -22.0f);
            }
            return;
        }
        if (deck == 1 && by > float(kNativeH - 4) && bvy > 0.0f) {
            deck = 0;
            by = 10.0f;
            if (bx > 730.0f) bx = 700.0f;
            return;
        }

        // Upper-deck top-right stall arc guide: deflect launched ball cleanly into upper playfield
        if (deck == 1 && bx > 715.0f && by < 235.0f && bvy < 0.0f) {
            const float t = std::clamp((235.0f - by) / 160.0f, 0.0f, 1.0f);
            bvx = std::min(bvx, -(5.5f + 6.5f * t));
            if (by < 145.0f) bvy = std::max(bvy, -2.0f);
        }

        // Upper-deck 3 round festival bumpers
        if (deck == 1) {
            for (auto& bmp : upper_bumpers) {
                const float dx = bx - bmp.x, dy = by - bmp.y;
                const float dist = std::hypot(dx, dy);
                const float min_d = kBallRadius + bmp.radius;
                if (dist < min_d && dist > 0.001f) {
                    const float nx = dx / dist, ny = dy / dist;
                    bx = bmp.x + nx * (min_d + 1.0f);
                    by = bmp.y + ny * (min_d + 1.0f);
                    bvx = nx * 9.8f;
                    bvy = ny * 9.8f;
                    bmp.flash_ms = 180;
                    add_score(bmp.points, bmp.x, bmp.y - 24.0f);
                    charge_matsuri(10);
                    queue_se("010.pcm");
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
        MaskKind special = MaskKind::Open;
        constexpr int kSamples = 12;
        for (int i = 0; i < kSamples; ++i) {
            const float ang = (2.0f * kPi * float(i)) / float(kSamples);
            const int sx = int(std::lround(bx + std::cos(ang) * kBallRadius));
            const int sy = int(std::lround(by + std::sin(ang) * kBallRadius));
            const MaskKind k = sample_mask(sx, sy, deck);
            if (k == MaskKind::Open) continue;
            if (k == MaskKind::Vortex || k == MaskKind::BonusHole) {
                special = k;
                continue;
            }
            nx_sum -= std::cos(ang);
            ny_sum -= std::sin(ang);
            ++hit_walls;
            if (k != MaskKind::Wall) special = k;
        }

        if (hit_walls > 0) {
            const float nlen = std::hypot(nx_sum, ny_sum);
            if (nlen > 0.001f) {
                const float nx = nx_sum / nlen, ny = ny_sum / nlen;
                bx += nx * 2.2f;
                by += ny * 2.2f;
                const float vn = bvx * nx + bvy * ny;
                if (vn < 0.0f) {
                    const float bounce = (special == MaskKind::Slingshot) ? 1.38f : 0.64f;
                    bvx -= (1.0f + bounce) * vn * nx;
                    bvy -= (1.0f + bounce) * vn * ny;
                    if (special == MaskKind::Slingshot) {
                        bvx += nx * 3.8f;
                        bvy += ny * 3.8f;
                    }
                }
            }
        }
        if (special != MaskKind::Open) handle_special_hit(special);

        // Drain check below lower deck flippers
        if (deck == 0 && by > float(kNativeH + 18)) {
            --balls_left;
            queue_se("026.pcm");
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
        if (banner_ms > 0) banner_ms = std::max(0, banner_ms - int(dt));
        if (target_cooldown_ms > 0) target_cooldown_ms = std::max(0, target_cooldown_ms - int(dt));
        for (auto& bmp : upper_bumpers) {
            if (bmp.flash_ms > 0) bmp.flash_ms = std::max(0, bmp.flash_ms - int(dt));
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

        if (hole_hold_ms > 0) {
            hole_hold_ms = std::max(0, hole_hold_ms - int(dt));
            if (hole_hold_ms == 0) {
                bvx = hole_eject_vx;
                bvy = hole_eject_vy;
                if (matsuri_gauge >= 100) {
                    trigger_hanabi_transition();
                    return;
                }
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

        // Anti-stuck safeguard
        if (!on_plunger && mode == Mode::Playing && !game_over && std::hypot(bvx, bvy) < 0.35f) {
            stuck_ms += int(dt);
            if (stuck_ms > 2000) {
                stuck_ms = 0;
                bvx = (bx < 400.0f) ? 4.5f : -4.5f;
                bvy = -7.5f;
            }
        } else {
            stuck_ms = 0;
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

    void handle_title_pointer(int action, int x, int y) {
        if (action == 0) { pointer_down = true; return; }
        if (action != 1 || !pointer_down) return;
        pointer_down = false;

        if (ranking_open) {
            ranking_open = false;
            return;
        }
        if (kBtnMenuUp.contains(x, y)) { menu_cursor = (menu_cursor + 2) % 3; return; }
        if (kBtnMenuDown.contains(x, y)) { menu_cursor = (menu_cursor + 1) % 3; return; }
        if (kBtnMenuOk.contains(x, y)) { confirm_title_menu(); return; }
        if (kBtnMenuBack.contains(x, y)) { outcome = Outcome::ExitToMenu; mode = Mode::Idle; return; }

        for (int i = 0; i < 3; ++i) {
            const ScreenRect r{to_screen_x(250), to_screen_y(float(336 + i * 68)), to_screen_size(300), to_screen_size(54)};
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
            const ScreenRect btns[3] = {
                {to_screen_x(240), to_screen_y(210), to_screen_size(320), to_screen_size(60)},
                {to_screen_x(240), to_screen_y(286), to_screen_size(320), to_screen_size(60)},
                {to_screen_x(240), to_screen_y(362), to_screen_size(320), to_screen_size(60)},
            };
            if (btns[0].contains(x, y) || kBtnPause.contains(x, y)) { paused = false; return; }
            if (btns[1].contains(x, y)) { paused = false; outcome = Outcome::RetryGame; mode = Mode::Idle; return; }
            if (btns[2].contains(x, y)) { paused = false; outcome = Outcome::ReturnTitle; mode = Mode::Idle; return; }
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
            if (ranking_open) {
                draw_panel_button(font, frame, kBtnMenuBack, "BACK", "", false, 64, 72, 118);
                return;
            }
            draw_panel_button(font, frame, kBtnMenuUp, "UP", "", false, 38, 48, 84);
            draw_panel_button(font, frame, kBtnMenuDown, "DOWN", "", false, 38, 48, 84);
            draw_panel_button(font, frame, kBtnMenuOk, "OK", "", true, 54, 126, 84);
            draw_panel_button(font, frame, kBtnMenuBack, "EXIT", "", false, 112, 54, 72);
            return;
        }

        if (mode == Mode::Hanabi) {
            draw_text(font, frame, "HANABI", 16, 250, 20.0f, 0xFFE680);
            draw_text(font, frame, "BONUS", 16, 278, 17.0f, 0xA8F0C6);
            draw_text(font, frame, "+" + format_score(hanabi_bonus), 16, 306, 20.0f, 0xFFFFFF);
            draw_text(font, frame, "TIME " + std::to_string((hanabi_timer_ms + 999) / 1000) + "s",
                      16, 354, 18.0f, 0x99DDFF);
            draw_panel_button(font, frame, kBtnMenuBack, "SKIP", "", false, 64, 72, 118);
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
        draw_panel_button(font, frame, kBtnPause, "PAUSE", "", paused, 56, 70, 120);

        const bool hanabi_ready = matsuri_gauge >= 100;
        draw_panel_button(font, frame, kBtnHanabi, "HANABI",
                          hanabi_ready ? "READY!" : (std::to_string(matsuri_gauge) + "%"),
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

    void draw_title(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        if (title_bg.valid()) blit_native(frame, title_bg, {0, 0, title_bg.w, title_bg.h}, 0, 0);
        else fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 34, 24, 58);

        draw_fireworks(frame);

        if (title_chip1.valid()) {
            const int f = (title_anim_ms / 500) % 2;
            blit_native(frame, title_chip1, {0, f * 288, 480, 288}, 160, 22);
        }
        if (title_chip0.valid()) {
            // Animated glowing festival banner from PinTitlechip00.CRX
            const int step = (title_anim_ms / 220) % 10;
            const int col = step % 2;
            const int row = step / 2;
            blit_native(frame, title_chip0, {col * 316, 280 + row * 60, 316, 60}, 242, 232);
        }

        if (ranking_open) {
            draw_ranking_card(font, frame);
            return;
        }

        const int cx = kPlayX + kPlayW / 2;
        draw_text_centered(font, frame, "HATSUNEJIMA SUMMER PINBALL", cx, to_screen_y(296), 24.0f, 0xFFE680);
        const char* opts[3] = {"START PINBALL", "HIGH SCORE", "EXIT TO MENU"};
        for (int i = 0; i < 3; ++i) {
            const ScreenRect r{to_screen_x(250), to_screen_y(float(336 + i * 68)), to_screen_size(300), to_screen_size(54)};
            draw_panel_button(font, frame, r, opts[i], "", menu_cursor == i, 44, 62, 114);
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

    void draw_playing(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        const Image& bg = (deck == 0) ? stage_01 : stage_02;
        if (bg.valid()) blit_native(frame, bg, {0, 0, bg.w, bg.h}, 0, 0);
        else fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 32, 24, 58);

        // Draw table interactive elements
        if (deck == 0) {
            // 3 top-left drop target indicator lamps
            const float tx[3] = {132.0f, 108.0f, 82.0f};
            const float ty[3] = {66.0f, 118.0f, 168.0f};
            for (int i = 0; i < 3; ++i) {
                fill_circle(frame, to_screen_x(tx[i]), to_screen_y(ty[i]), 10,
                            drop_targets[size_t(i)] ? 120 : 60,
                            drop_targets[size_t(i)] ? 255 : 90,
                            drop_targets[size_t(i)] ? 140 : 70, 215);
            }
            // Center Matsuri vortex glow when Hanabi is ready
            if (matsuri_gauge >= 100) {
                fill_circle(frame, to_screen_x(370.0f), to_screen_y(182.0f), 42, 255, 190, 80, 120);
            }
            // Top-right native-style score & multiplier badge
            fill_rect(frame, to_screen_x(622.0f), to_screen_y(6.0f), to_screen_size(168.0f), to_screen_size(54.0f), 16, 12, 34, 185);
            stroke_rect(frame, to_screen_x(622.0f), to_screen_y(6.0f), to_screen_size(168.0f), to_screen_size(54.0f), 255, 200, 90, 2);
            draw_text_right(font, frame, format_score(score), to_screen_x(782.0f), to_screen_y(10.0f), 22.0f, 0xFFE680);
            draw_text_right(font, frame, "MULT x" + std::to_string(multiplier), to_screen_x(782.0f), to_screen_y(36.0f), 16.0f, 0xFFB8D0);

            // Plunger rod + power gauge at bottom-right lane
            const int py = to_screen_y(494.0f + plunger_charge * 52.0f);
            const uint8_t pr = uint8_t(220 + int(plunger_charge * 35.0f));
            const uint8_t pg = uint8_t(175 - int(plunger_charge * 105.0f));
            fill_rect(frame, to_screen_x(754.0f), py, to_screen_size(28.0f),
                      std::max(12, to_screen_y(592.0f) - py), pr, pg, 68);
            stroke_rect(frame, to_screen_x(754.0f), py, to_screen_size(28.0f),
                        std::max(12, to_screen_y(592.0f) - py), 255, 240, 160, 2);

            // Two main flippers (crisp cream-gold like PC flippers)
            draw_capsule(frame, left_main.px, left_main.py,
                         left_main.px + std::cos(left_main.angle) * left_main.length,
                         left_main.py + std::sin(left_main.angle) * left_main.length, 9.0f, 255, 232, 134);
            draw_capsule(frame, right_main.px, right_main.py,
                         right_main.px + std::cos(right_main.angle) * right_main.length,
                         right_main.py + std::sin(right_main.angle) * right_main.length, 9.0f, 255, 232, 134);
        } else {
            // 3 Upper-deck festival bumpers (with hit flash)
            for (const auto& bmp : upper_bumpers) {
                const bool lit = bmp.flash_ms > 0;
                const uint8_t r = lit ? 255 : (bmp.sprite_kind == 2 ? 245 : 230);
                const uint8_t g = lit ? 245 : (bmp.sprite_kind == 2 ? 120 : 62);
                const uint8_t b = lit ? 140 : (bmp.sprite_kind == 0 ? 156 : 70);
                fill_circle(frame, to_screen_x(bmp.x), to_screen_y(bmp.y), to_screen_size(bmp.radius), r, g, b, 210);
                fill_circle(frame, to_screen_x(bmp.x), to_screen_y(bmp.y), to_screen_size(bmp.radius * 0.62f),
                            255, 232, 160, lit ? 240 : 140);
            }
            // Upper-left neon salmon flipper
            draw_capsule(frame, left_upper.px, left_upper.py,
                         left_upper.px + std::cos(left_upper.angle) * left_upper.length,
                         left_upper.py + std::sin(left_upper.angle) * left_upper.length, 8.5f, 116, 255, 168);
        }

        // Clean metallic pearl pinball sphere (avoids square opaque background from system_02.CRX)
        const int br = to_screen_size(kBallRadius);
        const int bcx = to_screen_x(bx);
        const int bcy = to_screen_y(by);
        fill_circle(frame, bcx + 2, bcy + 3, br, 18, 14, 34, 150);
        fill_circle(frame, bcx, bcy, br, 218, 224, 246);
        fill_circle(frame, bcx - 2, bcy - 2, std::max(3, br - 3), 244, 246, 255);
        fill_circle(frame, bcx - 4, bcy - 4, std::max(2, br / 3), 255, 255, 255);

        // Floating score popups
        for (const auto& p : popups) {
            draw_text_centered(font, frame, p.text, to_screen_x(p.x), to_screen_y(p.y), 20.0f, p.color);
        }

        // Start banner
        if (banner_ms > 0 && maturi_02.valid()) {
            blit_native(frame, maturi_02, {0, 0, maturi_02.w, maturi_02.h}, 0, 0, 210);
        }

        // Pause overlay
        if (paused) {
            fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 0, 0, 0, 175);
            const int cx = kPlayX + kPlayW / 2;
            draw_text_centered(font, frame, "PAUSED", cx, to_screen_y(136), 36.0f, 0xFFE680);
            const char* opts[3] = {"RESUME", "RESTART GAME", "RETURN TO TITLE"};
            for (int i = 0; i < 3; ++i) {
                const ScreenRect r{to_screen_x(240), to_screen_y(float(210 + i * 76)), to_screen_size(320), to_screen_size(60)};
                draw_panel_button(font, frame, r, opts[i], "", i == 0, 56, 82, 140);
            }
            return;
        }

        // Game Over overlay (clean, universal, centered)
        if (game_over) {
            fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 0, 0, 0, 165);
            const int card_x = to_screen_x(130), card_y = to_screen_y(110);
            const int card_w = to_screen_size(540), card_h = to_screen_size(380);
            const int card_cx = card_x + card_w / 2;
            fill_rect(frame, card_x, card_y, card_w, card_h, 14, 20, 42, 232);
            stroke_rect(frame, card_x, card_y, card_w, card_h, 255, 198, 110, 3);
            draw_text_centered(font, frame, "GAME OVER", card_cx, card_y + 28, 38.0f, 0xFF9E9E);
            fill_rect(frame, card_x + 36, card_y + 84, card_w - 72, 2, 110, 140, 200);
            draw_text(font, frame, "FINAL SCORE", card_x + 48, card_y + 114, 26.0f, 0xDCE8FF);
            draw_text_right(font, frame, format_score(score), card_x + card_w - 48, card_y + 114, 28.0f, 0xFFE680);
            draw_text(font, frame, "HANABI BONUS", card_x + 48, card_y + 168, 24.0f, 0xDCE8FF);
            draw_text_right(font, frame, "x" + std::to_string(hanabi_count), card_x + card_w - 48, card_y + 168, 24.0f, 0xA8F0C6);
            draw_text(font, frame, "BEST SCORE", card_x + 48, card_y + 220, 24.0f, 0xB8CBEF);
            const int best = rankings.empty() ? score : std::max(score, rankings[0].score);
            draw_text_right(font, frame, format_score(best), card_x + card_w - 48, card_y + 220, 24.0f, 0xFFFFFF);

            draw_panel_button(font, frame, {to_screen_x(190), to_screen_y(410), to_screen_size(190), to_screen_size(60)},
                              "RETRY", "", true, 54, 134, 86);
            draw_panel_button(font, frame, {to_screen_x(420), to_screen_y(410), to_screen_size(190), to_screen_size(60)},
                              "TITLE", "", false, 116, 56, 70);
        }
    }

    void draw(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        if (!frame) return;
        frame->assign(size_t(kScreenW) * kScreenH * 4, 0);
        for (size_t i = 3; i < frame->size(); i += 4) (*frame)[i] = 255;

        draw_side_panels(font, *frame);
        if (mode == Mode::Title) { draw_title(font, *frame); return; }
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
    impl_->multiplier = std::min(5, impl_->multiplier + 1);
    impl_->hanabi_bonus = 3000;
    impl_->score += 3000;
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
int DcsvPinballMinigame::matsuri_gauge() const { return impl_->matsuri_gauge; }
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

} // namespace dc4scene
