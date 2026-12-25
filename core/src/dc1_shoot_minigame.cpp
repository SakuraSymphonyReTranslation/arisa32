#include "arisa32/dc1_shoot_minigame.h"
#include "arisa32/crx.h"
#include "arisa32/dc1_minigame_help.h"
#include "arisa32/resource.h"
#include "arisa32/scene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace dc4scene {
namespace {

constexpr int kNativeW = 640;
constexpr int kNativeH = 480;
constexpr int kPlayX = 160;
constexpr int kPlayY = 0;
constexpr int kPlayW = 960;
constexpr int kPlayH = 720;
constexpr float kScale = 1.5f;
constexpr int kStageDurationMs = 99999;
constexpr int kMaxRanking = 5;

struct ScreenRect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    bool contains(int px, int py) const {
        return px >= x && py >= y && px < x + w && py < y + h;
    }
};

// Right-margin mobile/desktop controls outside the 960x720 playfield.
constexpr ScreenRect kBtnPause = {1134, 20, 132, 58};
constexpr ScreenRect kBtnSp = {1134, 140, 132, 86};
constexpr ScreenRect kBtnSuit = {1134, 248, 132, 108};
constexpr ScreenRect kBtnFire = {1134, 382, 132, 178};
constexpr ScreenRect kBtnMenuUp = {1144, 180, 112, 72};
constexpr ScreenRect kBtnMenuDown = {1144, 266, 112, 72};
constexpr ScreenRect kBtnMenuOk = {1144, 366, 112, 84};
constexpr ScreenRect kBtnMenuX = {1144, 470, 112, 72};
constexpr ScreenRect kBtnLeftBack = {14, 260, 132, 64};
constexpr ScreenRect kBtnHelpMargin = {14, 634, 132, 56};
constexpr ScreenRect kBtnHelpLang = {288, 126, 152, 46};
constexpr ScreenRect kBtnHelpClose = {546, 566, 188, 48};

// Native 640x480 bullet atlas rects in mg/tama.CRX (Shoot 1) and fallback.
constexpr Dc1ShootRect kTamaPetals[4] = {
    {0, 0, 24, 24}, {24, 0, 24, 24}, {48, 0, 24, 24}, {72, 0, 24, 24}
};
constexpr Dc1ShootRect kTamaNotes[3] = {
    {0, 44, 28, 36}, {32, 44, 28, 36}, {64, 44, 28, 36}
};
constexpr Dc1ShootRect kTamaOden[4] = {
    {96, 0, 48, 48}, {144, 0, 48, 48}, {192, 0, 48, 48}, {240, 0, 48, 48}
};
constexpr Dc1ShootRect kTamaLetter[4] = {
    {96, 48, 48, 48}, {144, 48, 48, 48}, {192, 48, 48, 48}, {240, 48, 48, 48}
};
constexpr Dc1ShootRect kTamaCan = {288, 0, 48, 48};
constexpr Dc1ShootRect kTamaLaser = {0, 310, 636, 76};

// Explosion rects in mg/fix1.CRX (Shoot 1 vs Shoot 2 row offsets).
constexpr Dc1ShootRect kSmallExp1[5] = {
    {384, 96, 64, 64}, {448, 96, 64, 64}, {512, 96, 64, 64},
    {576, 96, 64, 64}, {640, 96, 64, 64}
};
constexpr Dc1ShootRect kSmallExp2[5] = {
    {128, 96, 64, 64}, {192, 96, 64, 64}, {256, 96, 64, 64},
    {320, 96, 64, 64}, {384, 96, 64, 64}
};
constexpr Dc1ShootRect kCommonBlossoms[4] = {
    {0, 16, 24, 24}, {24, 16, 24, 24}, {48, 16, 24, 24}, {72, 16, 24, 24}
};
constexpr Dc1ShootRect kCommonOrb = {94, 0, 18, 18};
constexpr Dc1ShootRect kCommonNotes[3] = {
    {0, 44, 28, 32}, {32, 44, 28, 32}, {64, 44, 28, 32}
};
constexpr Dc1ShootRect kCommonMegaBeam = {0, 486, 636, 228};
constexpr Dc1ShootRect kBigExp[5] = {
    {0, 160, 192, 192}, {192, 160, 192, 192}, {384, 160, 192, 192},
    {576, 160, 192, 192}, {768, 160, 192, 192}
};
constexpr Dc1ShootRect kSpRings[3] = {
    {0, 512, 160, 160}, {160, 512, 160, 160}, {320, 512, 160, 160}
};

struct StageMeta {
    const char* name;
    int hp;
    int pattern;
};

constexpr std::array<StageMeta, 5> kShoot1Stages = {{
    {"Stage 1 - Nemu", 420, 0},
    {"Stage 2 - Moe", 540, 1},
    {"Stage 3 - Kotori", 660, 2},
    {"Stage 4 - Mako", 780, 3},
    {"Stage 5 - Sakura", 960, 4},
}};

constexpr std::array<StageMeta, 14> kShoot2Stages = {{
    {"Stage 01", 400, 0}, {"Stage 02", 460, 1}, {"Stage 03", 520, 2},
    {"Stage 04", 580, 3}, {"Stage 05", 640, 4}, {"Stage 06", 700, 1},
    {"Stage 07", 760, 2}, {"Stage 08", 820, 3}, {"Stage 09", 880, 4},
    {"Stage 10", 940, 2}, {"Stage 11", 1000, 3}, {"Stage 12", 1080, 4},
    {"Stage 13", 1180, 3}, {"Stage 14 - Final", 1320, 4},
}};

constexpr const char* kCharNames[3] = {"Miharu", "Izumiko", "Sakura"};
constexpr const char* kPartnerNames[3] = {"Suginami", "Koyomi", "Tomomiku"};

int to_screen_x(float gx) { return kPlayX + int(std::lround(gx * kScale)); }
int to_screen_y(float gy) { return kPlayY + int(std::lround(gy * kScale)); }
int to_screen_size(float v) { return std::max(1, int(std::lround(v * kScale))); }

std::u16string ascii_u16(const std::string& s) {
    return std::u16string(s.begin(), s.end());
}

std::string normalize_slashes(std::string path) {
    for (char& c : path) {
        if (c == '\\') c = '/';
    }
    return path;
}

std::string trim_copy(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r')) ++start;
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r')) --end;
    return s.substr(start, end - start);
}

std::vector<int> parse_ints(const std::string& args) {
    std::vector<int> values;
    std::string token;
    std::istringstream ss(args);
    while (std::getline(ss, token, ',')) {
        const std::string clean = trim_copy(token);
        if (!clean.empty()) values.push_back(std::atoi(clean.c_str()));
    }
    return values;
}

void fill_rect(std::vector<uint8_t>& frame, int x, int y, int w, int h,
               uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    if (w <= 0 || h <= 0 || a == 0) return;
    const int x0 = std::max(0, x);
    const int y0 = std::max(0, y);
    const int x1 = std::min(kScreenW, x + w);
    const int y1 = std::min(kScreenH, y + h);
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

void blit_scaled(std::vector<uint8_t>& frame, const Image& src,
                 Dc1ShootRect sr, int dx, int dy, int dw, int dh,
                 uint8_t alpha_mul = 255, bool clip_playfield = true) {
    if (!src.valid() || sr.w <= 0 || sr.h <= 0 || dw <= 0 || dh <= 0 || alpha_mul == 0) return;
    const int clip_x0 = clip_playfield ? kPlayX : 0;
    const int clip_x1 = clip_playfield ? (kPlayX + kPlayW) : kScreenW;
    const int x0 = std::max(clip_x0, dx);
    const int y0 = std::max(0, dy);
    const int x1 = std::min(clip_x1, dx + dw);
    const int y1 = std::min(kScreenH, dy + dh);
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
                 Dc1ShootRect sr, float gx, float gy,
                 uint8_t alpha_mul = 255, bool clip_playfield = true) {
    blit_scaled(frame, src, sr, to_screen_x(gx), to_screen_y(gy),
                to_screen_size(float(sr.w)), to_screen_size(float(sr.h)),
                alpha_mul, clip_playfield);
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

void draw_text(const FontRenderer* font, std::vector<uint8_t>& frame,
               const std::string& str, int x, int y, float size,
               uint32_t color = 0xFFFFFF) {
    if (!font || str.empty()) return;
    font->rasterize_line(ascii_u16(str), x, y + int(std::lround(size * 0.85f)), &frame,
                         kScreenW, kScreenH, size, color, false, 0, false);
}

void draw_text_centered(const FontRenderer* font, std::vector<uint8_t>& frame,
                        const std::string& str, int cx, int y, float size,
                        uint32_t color = 0xFFFFFF) {
    if (!font || str.empty()) return;
    const auto u16 = ascii_u16(str);
    const int w = font->text_width(u16, size, false, false);
    font->rasterize_line(u16, cx - w / 2, y + int(std::lround(size * 0.85f)), &frame,
                         kScreenW, kScreenH, size, color, false, 0, false);
}

void draw_text_right(const FontRenderer* font, std::vector<uint8_t>& frame,
                     const std::string& str, int right_x, int y, float size,
                     uint32_t color = 0xFFFFFF) {
    if (!font || str.empty()) return;
    const auto u16 = ascii_u16(str);
    const int w = font->text_width(u16, size, false, false);
    font->rasterize_line(u16, right_x - w, y + int(std::lround(size * 0.85f)), &frame,
                         kScreenW, kScreenH, size, color, false, 0, false);
}

void draw_panel_button(const FontRenderer* font, std::vector<uint8_t>& frame,
                       ScreenRect r, const std::string& label,
                       const std::string& sub, bool highlighted,
                       uint8_t bg_r, uint8_t bg_g, uint8_t bg_b) {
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

bool load_crx_file(const std::string& root_dir, const std::string& rel, Image* out) {
    if (!out || root_dir.empty() || rel.empty()) return false;
    *out = Image{};
    std::string normalized = normalize_slashes(rel);
    if (normalized.size() < 4 ||
        (normalized.substr(normalized.size() - 4) != ".CRX" &&
         normalized.substr(normalized.size() - 4) != ".crx")) {
        normalized += ".CRX";
    }
    const std::string full = dc4::resolve_asset(root_dir + "/" + normalized);
    std::vector<uint8_t> bytes;
    if (!dc4::read_asset(full, &bytes) || bytes.empty()) return false;
    dc4::CrxInfo info;
    std::string err;
    if (!dc4::crx_decode(bytes.data(), bytes.size(), &out->rgba, &info, &err)) return false;
    out->w = info.width;
    out->h = info.height;
    return out->valid();
}

void ensure_weapon_slot(Dc1ShootBonConfig* out, int index) {
    if (index < 0 || index >= 8) return;
    if (int(out->weapons.size()) <= index) out->weapons.resize(size_t(index + 1));
}

bool parse_bon_line(const std::string& line, Dc1ShootBonConfig* out) {
    const std::string trimmed = trim_copy(line);
    if (trimmed.empty() || trimmed[0] == ';') return false;
    const size_t sp = trimmed.find_first_of(" \t");
    if (sp == std::string::npos) return false;
    const std::string key = trimmed.substr(0, sp);
    const std::string rest = trim_copy(trimmed.substr(sp + 1));
    const auto comma = rest.find(',');

    if (key == "pload") {
        out->sprite_asset = normalize_slashes(comma == std::string::npos ? rest : rest.substr(0, comma));
        return true;
    }
    if (key == "p_sload") {
        out->shot_asset = normalize_slashes(comma == std::string::npos ? rest : rest.substr(0, comma));
        return true;
    }

    const auto vals = parse_ints(rest);
    if (key == "p_initpos" && vals.size() >= 2) {
        out->init_x = vals[0];
        out->init_y = vals[1];
        return true;
    }
    if (key == "p_anitime" && !vals.empty()) { out->anim_ms = std::max(16, vals[0]); return true; }
    if (key == "p_sanitime" && !vals.empty()) { out->shot_anim_ms = std::max(16, vals[0]); return true; }
    if (key == "pspeed" && !vals.empty()) { out->fast_speed = std::max(1, vals[0]); return true; }
    if (key == "plspeed" && !vals.empty()) { out->slow_speed = std::max(1, vals[0]); return true; }
    if (key == "p_life" && !vals.empty()) { out->lives = std::clamp(vals[0], 1, 9); return true; }
    if (key == "p_power" && !vals.empty()) { out->max_power = std::clamp(vals[0], 10, 500); return true; }
    if (key == "p_gpos" && vals.size() >= 6) {
        const Dc1ShootRect r{vals[2], vals[3], vals[4] - vals[2], vals[5] - vals[3]};
        if (vals[1] >= 6) out->suit_frames.push_back(r);
        else out->body_frames.push_back(r);
        return true;
    }
    if (key == "p_retimer" && vals.size() >= 2) {
        ensure_weapon_slot(out, vals[1]);
        if (vals[1] >= 0 && vals[1] < int(out->weapons.size()))
            out->weapons[size_t(vals[1])].reload_ms = std::max(60, vals[0]);
        return true;
    }
    if (key == "psspeed" && vals.size() >= 2) {
        ensure_weapon_slot(out, vals[0]);
        if (vals[0] >= 0 && vals[0] < int(out->weapons.size()))
            out->weapons[size_t(vals[0])].speed = std::max(1, vals[1]);
        return true;
    }
    if (key == "p_skind" && vals.size() >= 2) {
        ensure_weapon_slot(out, vals[0]);
        if (vals[0] >= 0 && vals[0] < int(out->weapons.size()))
            out->weapons[size_t(vals[0])].kind = vals[1];
        return true;
    }
    if (key == "p_sgpos" && vals.size() >= 6) {
        ensure_weapon_slot(out, vals[0]);
        if (vals[0] >= 0 && vals[0] < int(out->weapons.size())) {
            out->weapons[size_t(vals[0])].frames.push_back(
                Dc1ShootRect{vals[2], vals[3], vals[4] - vals[2], vals[5] - vals[3]});
        }
        return true;
    }
    return false;
}

Dc1ShootBonConfig default_player_config() {
    Dc1ShootBonConfig cfg;
    cfg.sprite_asset = "mg/mchar00";
    cfg.shot_asset = "mg/mchar00";
    cfg.init_x = 86;
    cfg.init_y = 174;
    cfg.body_frames = {{0, 0, 64, 64}, {64, 0, 64, 64}};
    cfg.weapons.resize(3);
    cfg.weapons[0] = {280, 16, 0, {{0, 192, 32, 32}, {32, 192, 32, 32}}};
    cfg.weapons[1] = {280, 16, 0, {{0, 224, 48, 48}, {48, 224, 48, 48}}};
    cfg.weapons[2] = {360, 16, 0, {{0, 272, 48, 48}, {48, 272, 48, 48}}};
    return cfg;
}

Dc1ShootBonConfig default_ally_config() {
    Dc1ShootBonConfig cfg;
    cfg.sprite_asset = "mg/mchar00";
    cfg.shot_asset = "mg/fix1";
    cfg.init_x = 460;
    cfg.init_y = 0;
    cfg.body_frames = {{0, 128, 64, 64}};
    cfg.weapons.resize(3);
    cfg.weapons[0] = {0, 4, 0, {{0, 96, 40, 40}}};
    cfg.weapons[1] = {0, 4, 0, {{40, 96, 40, 40}}};
    cfg.weapons[2] = {0, 4, 0, {{80, 96, 40, 40}}};
    return cfg;
}

} // namespace

std::string dc1_shoot_decode_bon(const std::vector<uint8_t>& raw) {
    std::string out;
    out.reserve(raw.size());
    for (uint8_t b : raw) {
        if (b == '\r' || b == '\n') out.push_back(char(b));
        else out.push_back(char(uint8_t(b - 0x20)));
    }
    return out;
}

bool dc1_shoot_parse_bon(const std::string& decoded, Dc1ShootBonConfig* out) {
    if (!out) return false;
    Dc1ShootBonConfig parsed;
    std::istringstream ss(decoded);
    std::string line;
    int matched = 0;
    while (std::getline(ss, line)) {
        if (parse_bon_line(line, &parsed)) ++matched;
    }
    if (matched == 0) return false;
    *out = std::move(parsed);
    return true;
}

struct Dc1ShootMinigame::Impl {
    struct PlayerShot {
        float x = 0, y = 0, vx = 0, vy = 0;
        int damage = 10;
        int weapon = 0;
        int anim_ms = 0;
        bool split_done = false;
    };

    struct EnemyBullet {
        float x = 0, y = 0, vx = 0, vy = 0;
        float radius = 10.0f;
        int style = 0; // 0=petal, 1=note, 2=oden, 3=letter, 4=can, 5=laser
        int anim_ms = 0;
        int ttl_ms = 8000;
    };

    struct PickupItem {
        float x = 0, y = 0, vx = -1.6f, vy = 0;
        int kind = 0; // 0=weapon, 1=energy, 2=bonus
    };

    struct Explosion {
        float x = 0, y = 0;
        int elapsed_ms = 0;
        int duration_ms = 320;
        bool big = false;
    };

    struct StageAssets {
        Image bg;
        std::vector<Image> poses;
        std::vector<Image> masks;
        std::vector<Image> flashes;
    };

    Edition edition = Edition::AfterBanana1;
    Phase phase = Phase::Finished;
    bool help_open = false;
    bool help_from_pause = false;
    Dc1HelpLang help_lang = Dc1HelpLang::En;
    std::string root_dir;
    std::string rank_path;
    uint32_t rng = 1;

    // Selections & global run state
    int menu_cursor = 0;
    int selected_char = 0;
    int selected_partner = 0;
    int stage_index = 0;
    int score = 0;
    int lives = 3;
    int weapon_level = 0;
    int power = 100;
    int max_power = 100;
    float energy_f = 100.0f;
    int bomb_charge = 0;
    int sp_stock = 0;
    bool suit_mode = false;
    bool fire_held = false;
    int manual_fire_burst_ms = 0;
    int stage_time_ms = kStageDurationMs;
    bool time_over = false;
    int last_stage_bonus = 0;
    int last_time_bonus = 0;
    int last_life_bonus = 0;
    bool ranking_recorded = false;

    // Player & Boss entities
    Dc1ShootBonConfig player_cfg = default_player_config();
    Dc1ShootBonConfig ally_cfg = default_ally_config();
    float px = 86.0f, py = 220.0f;
    int player_anim_ms = 0;
    int player_invuln_ms = 0;
    int fire_cooldown_ms = 0;
    int sp_active_ms = 0;

    float boss_x = 640.0f, boss_y = 20.0f;
    float boss_target_x = 340.0f;
    float boss_vy = 1.4f;
    int boss_hp = 400;
    int boss_max_hp = 400;
    int boss_pose = 0;
    int boss_pose_ms = 0;
    int boss_flash_ms = 0;
    int boss_fire_ms = 900;
    int boss_wave = 0;

    bool ally_active = false;
    float ally_x = 0.0f, ally_y = 0.0f;
    int ally_spawn_ms = 7500;
    bool ally_dropped = false;

    float bg_scroll = 0.0f;
    int phase_timer_ms = 0;

    // Pointer / drag state (screen coordinates)
    bool pointer_down = false;
    bool dragging_player = false;
    int last_ptr_x = 0, last_ptr_y = 0;

    std::vector<PlayerShot> player_shots;
    std::vector<EnemyBullet> enemy_bullets;
    std::vector<PickupItem> items;
    std::vector<Explosion> explosions;
    std::vector<RankingEntry> rankings;

    // Audio queue
    bool bgm_pending = false;
    bool bgm_stop_only = false;
    std::string bgm_path;
    std::deque<std::string> se_queue;

    // Loaded shared & stage images
    Image title_bg, title_text, select_bg, select_sheet;
    Image partner_bg, partner_sheet, partner_hud;
    Image result_bg, gameover_bg, timeover_img, ending_bg;
    Image ranking_bg, ranking_faces;
    Image fix1, fix2, tama, player_sheet, shot_sheet, ally_sheet, sp_cutin;
    StageAssets stage_art;
    int items_collected = 0;

    uint32_t next_rand() {
        rng = rng * 1664525u + 1013904223u;
        return rng;
    }

    int stage_count() const {
        return edition == Edition::AfterBanana1 ? int(kShoot1Stages.size()) : int(kShoot2Stages.size());
    }

    const StageMeta& current_stage_meta() const {
        if (edition == Edition::AfterBanana1) {
            return kShoot1Stages[size_t(std::clamp(stage_index, 0, int(kShoot1Stages.size()) - 1))];
        }
        return kShoot2Stages[size_t(std::clamp(stage_index, 0, int(kShoot2Stages.size()) - 1))];
    }

    void queue_bgm(const std::string& rel) {
        if (root_dir.empty()) return;
        const std::string full = dc4::resolve_asset(root_dir + "/" + rel);
        if (!dc4::asset_exists(full)) return;
        bgm_path = full;
        bgm_stop_only = false;
        bgm_pending = true;
    }

    void queue_bgm_stop() {
        bgm_path.clear();
        bgm_stop_only = true;
        bgm_pending = true;
    }

    void queue_se(int id) {
        if (root_dir.empty()) return;
        char buf[64];
        if (edition == Edition::AfterBanana1) {
            std::snprintf(buf, sizeof(buf), "se/%03d.pcm", id);
        } else {
            std::snprintf(buf, sizeof(buf), "se/se_%02d.pcm", id);
        }
        const std::string full = dc4::resolve_asset(root_dir + "/" + buf);
        if (dc4::asset_exists(full) && se_queue.size() < 8) se_queue.push_back(full);
    }

    void load_bon_file(const std::string& rel, Dc1ShootBonConfig* dst) {
        const std::string full = dc4::resolve_asset(root_dir + "/" + rel);
        std::vector<uint8_t> bytes;
        if (!dc4::read_asset(full, &bytes) || bytes.empty()) return;
        dc1_shoot_parse_bon(dc1_shoot_decode_bon(bytes), dst);
    }

    void seed_default_rankings() {
        if (!rankings.empty()) return;
        for (int i = 0; i < kMaxRanking; ++i) {
            rankings.push_back(RankingEntry{100000 - i * 10000, 5 - i, 0, 0});
        }
    }

    void load_rankings() {
        rankings.clear();
        if (!rank_path.empty()) {
            std::ifstream in(rank_path);
            RankingEntry entry;
            while (in && (in >> entry.score >> entry.stage >> entry.character >> entry.partner)) {
                rankings.push_back(entry);
            }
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
        for (const auto& e : rankings) {
            out << e.score << ' ' << e.stage << ' ' << e.character << ' ' << e.partner << '\n';
        }
    }

    void record_ranking() {
        if (ranking_recorded || score <= 0) return;
        ranking_recorded = true;
        rankings.push_back(RankingEntry{score, stage_index + 1, selected_char, selected_partner});
        std::sort(rankings.begin(), rankings.end(),
                  [](const RankingEntry& a, const RankingEntry& b) { return a.score > b.score; });
        if (rankings.size() > kMaxRanking) rankings.resize(kMaxRanking);
        save_rankings();
    }

    void load_shared_assets() {
        load_bon_file("st/ally.bon", &ally_cfg);
        load_crx_file(root_dir, "grp/mg/fix1.CRX", &fix1);
        load_crx_file(root_dir, "grp/mg/fix2.CRX", &fix2);
        load_crx_file(root_dir, "grp/mg/mchar00.CRX", &ally_sheet);
        load_crx_file(root_dir, "grp/mg/face.CRX", &ranking_faces);

        if (edition == Edition::AfterBanana1) {
            load_crx_file(root_dir, "grp/mg/title_bg.CRX", &title_bg);
            load_crx_file(root_dir, "grp/mg/title_text.CRX", &title_text);
            load_crx_file(root_dir, "grp/mg/tama.CRX", &tama);
            load_crx_file(root_dir, "grp/mg/sp.CRX", &sp_cutin);
            load_crx_file(root_dir, "grp/mg/result.CRX", &result_bg);
            load_crx_file(root_dir, "grp/mg/gameover.CRX", &gameover_bg);
            load_crx_file(root_dir, "grp/mg/timeover.CRX", &timeover_img);
            load_crx_file(root_dir, "grp/bg/ed.CRX", &ending_bg);
            load_crx_file(root_dir, "grp/mg/ranking_bg.CRX", &ranking_bg);
            return;
        }

        load_crx_file(root_dir, "grp/mg/title/title_bg.CRX", &title_bg);
        load_crx_file(root_dir, "grp/mg/title/title_text.CRX", &title_text);
        load_crx_file(root_dir, "grp/mg/select/select_bg.CRX", &select_bg);
        load_crx_file(root_dir, "grp/mg/select/select_00.CRX", &select_sheet);
        load_crx_file(root_dir, "grp/mg/partner_select/partner_select_bg.CRX", &partner_bg);
        load_crx_file(root_dir, "grp/mg/partner_select/partner_select.CRX", &partner_sheet);
        load_crx_file(root_dir, "grp/mg/partner.CRX", &partner_hud);
        load_crx_file(root_dir, "grp/mg/stage/common.CRX", &tama);
        load_crx_file(root_dir, "grp/mg/result/result_bg1.CRX", &result_bg);
        load_crx_file(root_dir, "grp/mg/over/gameover.CRX", &gameover_bg);
        load_crx_file(root_dir, "grp/mg/timeup.CRX", &timeover_img);
        load_crx_file(root_dir, "grp/mg/ed/ed_01.CRX", &ending_bg);
        load_crx_file(root_dir, "grp/mg/ranking/ranking_bg1.CRX", &ranking_bg);
    }

    void load_player_assets() {
        player_cfg = default_player_config();
        if (edition == Edition::AfterBanana1) {
            load_bon_file("st/init.bon", &player_cfg);
            if (player_cfg.suit_frames.empty()) {
                // Authentic Banana Suit Miharu sprite at bottom-left of mg/mchar00.CRX.
                player_cfg.suit_frames.push_back({0, 320, 80, 80});
            }
        } else {
            char bon_name[32];
            std::snprintf(bon_name, sizeof(bon_name), "st/init%02d.bon", std::clamp(selected_char, 0, 2));
            load_bon_file(bon_name, &player_cfg);
            const char* sp_files[3] = {
                "grp/mg/sp/sp00_suginami.CRX",
                "grp/mg/sp/sp01_yomi.CRX",
                "grp/mg/sp/sp02_tomomiku.CRX",
            };
            load_crx_file(root_dir, sp_files[std::clamp(selected_partner, 0, 2)], &sp_cutin);
            char ed_name[32];
            std::snprintf(ed_name, sizeof(ed_name), "grp/mg/ed/ed_%02d.CRX", std::clamp(selected_char, 0, 2) + 1);
            load_crx_file(root_dir, ed_name, &ending_bg);
        }
        max_power = std::max(50, player_cfg.max_power);
        if (!player_cfg.sprite_asset.empty()) {
            load_crx_file(root_dir, "grp/" + player_cfg.sprite_asset, &player_sheet);
        }
        if (player_cfg.shot_asset == player_cfg.sprite_asset) {
            shot_sheet = player_sheet;
        } else if (!player_cfg.shot_asset.empty()) {
            load_crx_file(root_dir, "grp/" + player_cfg.shot_asset, &shot_sheet);
        }
    }

    void load_stage_assets(int idx) {
        stage_art = StageAssets{};
        const int num = idx + 1;
        char buf[96];
        if (edition == Edition::AfterBanana1) {
            std::snprintf(buf, sizeof(buf), "grp/mg/stage%d/bg_stage.CRX", num);
            load_crx_file(root_dir, buf, &stage_art.bg);
            for (int f = 0; f < 7; ++f) {
                Image pose;
                std::snprintf(buf, sizeof(buf), "grp/mg/stage%d/%02d.CRX", num, f);
                if (!load_crx_file(root_dir, buf, &pose)) break;
                Image mask, flash;
                std::snprintf(buf, sizeof(buf), "grp/mg/stage%d/%02dm.CRX", num, f);
                load_crx_file(root_dir, buf, &mask);
                std::snprintf(buf, sizeof(buf), "grp/mg/stage%d/w%02d.CRX", num, f);
                load_crx_file(root_dir, buf, &flash);
                stage_art.poses.push_back(std::move(pose));
                stage_art.masks.push_back(std::move(mask));
                stage_art.flashes.push_back(std::move(flash));
            }
            return;
        }

        const int bg_num = std::min(num, 13);
        std::snprintf(buf, sizeof(buf), "grp/mg/stage/%02d/bg_%02d.CRX", bg_num, bg_num);
        load_crx_file(root_dir, buf, &stage_art.bg);
        for (int f = 1; f <= 8; ++f) {
            Image pose;
            std::snprintf(buf, sizeof(buf), "grp/mg/stage/%02d/%02d_%02d.CRX", num, num, f);
            if (!load_crx_file(root_dir, buf, &pose)) break;
            Image mask, flash;
            std::snprintf(buf, sizeof(buf), "grp/mg/stage/%02d/%02d_%02dm.CRX", num, num, f);
            load_crx_file(root_dir, buf, &mask);
            std::snprintf(buf, sizeof(buf), "grp/mg/stage/%02d/%02d_%02dw.CRX", num, num, f);
            load_crx_file(root_dir, buf, &flash);
            stage_art.poses.push_back(std::move(pose));
            stage_art.masks.push_back(std::move(mask));
            stage_art.flashes.push_back(std::move(flash));
        }
    }

    void enter_title() {
        phase = Phase::Title;
        menu_cursor = 0;
        pointer_down = false;
        dragging_player = false;
        queue_bgm("music/05.pcm");
    }

    void start_new_run() {
        load_player_assets();
        stage_index = 0;
        score = 0;
        items_collected = 0;
        lives = player_cfg.lives;
        weapon_level = 0;
        power = max_power;
        energy_f = float(max_power);
        bomb_charge = 0;
        suit_mode = false;
        fire_held = false;
        manual_fire_burst_ms = 0;
        ranking_recorded = false;
        start_stage(0);
    }

    void start_stage(int idx) {
        stage_index = std::clamp(idx, 0, stage_count() - 1);
        load_stage_assets(stage_index);
        const auto& meta = current_stage_meta();

        px = float(player_cfg.init_x);
        py = float(std::clamp(player_cfg.init_y, 70, 390));
        player_invuln_ms = 1200;
        fire_cooldown_ms = 0;
        sp_active_ms = 0;
        suit_mode = false;
        fire_held = false;
        manual_fire_burst_ms = 0;
        energy_f = float(max_power);
        power = max_power;
        sp_stock = (edition == Edition::AfterBanana2 && selected_partner == 2) ? 3 : 0;

        boss_max_hp = meta.hp;
        boss_hp = meta.hp;
        boss_x = float(kNativeW + 10);
        const int bw = stage_art.poses.empty() ? 220 : stage_art.poses[0].w;
        boss_target_x = float(std::clamp(kNativeW - bw + 24, 290, 420));
        boss_y = 12.0f;
        boss_vy = 1.15f + 0.12f * float(stage_index % 5);
        boss_pose = 0;
        boss_pose_ms = 0;
        boss_flash_ms = 0;
        boss_fire_ms = 900;
        boss_wave = 0;

        ally_active = false;
        ally_spawn_ms = 7500;
        ally_dropped = false;
        stage_time_ms = kStageDurationMs;
        time_over = false;
        player_shots.clear();
        enemy_bullets.clear();
        items.clear();
        explosions.clear();

        phase = Phase::StageIntro;
        phase_timer_ms = 1100;
        if (stage_index + 1 == stage_count()) queue_bgm("music/19.pcm");
        else if (stage_index % 3 == 2) queue_bgm("music/14.pcm");
        else if (edition == Edition::AfterBanana2 && stage_index % 3 == 1) queue_bgm("music/01.pcm");
        else queue_bgm("music/11.pcm");
    }

    void spawn_player_shots() {
        const int wlv = std::clamp(weapon_level, 0, 2);
        const int reload = (wlv < int(player_cfg.weapons.size()))
            ? player_cfg.weapons[size_t(wlv)].reload_ms : 280;
        const float spd = (wlv < int(player_cfg.weapons.size()))
            ? float(player_cfg.weapons[size_t(wlv)].speed) * 0.65f : 10.5f;
        int dmg = 14 + wlv * 8;
        if (edition == Edition::AfterBanana2 && selected_partner == 1) dmg = (dmg * 13) / 10;

        fire_cooldown_ms = std::max(140, reload - 40);
        const float sx = px + 44.0f;
        const float sy = py + 20.0f;

        if (edition == Edition::AfterBanana2 && selected_char == 2) {
            // Sakura: 1-way -> 2-way -> 3-way pancake spread.
            if (wlv == 0) {
                player_shots.push_back({sx, sy, spd, 0.0f, dmg, wlv, 0, false});
            } else if (wlv == 1) {
                player_shots.push_back({sx, sy - 10.0f, spd, -1.8f, dmg, wlv, 0, false});
                player_shots.push_back({sx, sy + 10.0f, spd, 1.8f, dmg, wlv, 0, false});
            } else {
                player_shots.push_back({sx, sy, spd, 0.0f, dmg, wlv, 0, false});
                player_shots.push_back({sx, sy - 12.0f, spd * 0.95f, -2.5f, dmg, wlv, 0, false});
                player_shots.push_back({sx, sy + 12.0f, spd * 0.95f, 2.5f, dmg, wlv, 0, false});
            }
        } else if (wlv == 2 && edition == Edition::AfterBanana1) {
            player_shots.push_back({sx, sy - 12.0f, spd, -0.5f, dmg, wlv, 0, false});
            player_shots.push_back({sx, sy + 12.0f, spd, 0.5f, dmg, wlv, 0, false});
        } else {
            player_shots.push_back({sx, sy, spd, 0.0f, dmg, wlv, 0, false});
        }
        queue_se(1);
    }

    bool can_trigger_special() const {
        return phase == Phase::Playing && sp_active_ms <= 0 && (bomb_charge >= 100 || sp_stock > 0);
    }

    void toggle_suit_mode() {
        if (phase != Phase::Playing) return;
        if (suit_mode) {
            suit_mode = false;
            queue_se(edition == Edition::AfterBanana1 ? 4 : 3);
            return;
        }
        if (energy_f < 15.0f) return;
        suit_mode = true;
        queue_se(edition == Edition::AfterBanana1 ? 6 : 6);
    }

    void trigger_special() {
        if (!can_trigger_special()) return;
        if (sp_stock > 0) --sp_stock;
        else bomb_charge = 0;

        sp_active_ms = 1400;
        const bool is_tomomiku = (edition == Edition::AfterBanana2 && selected_partner == 2);
        player_invuln_ms = std::max(player_invuln_ms, is_tomomiku ? 3000 : 1800);

        for (const auto& b : enemy_bullets) {
            explosions.push_back({b.x, b.y, 0, 260, false});
        }
        score += int(enemy_bullets.size()) * 150;
        enemy_bullets.clear();

        int dmg = 150;
        if (edition == Edition::AfterBanana2 && selected_partner == 1) dmg = 230;
        else if (is_tomomiku) dmg = 90;
        damage_boss(dmg, boss_x + 120.0f, boss_y + 180.0f, true);
        queue_se(edition == Edition::AfterBanana1 ? 10 : 7);
    }

    void spawn_boss_attack() {
        const auto& meta = current_stage_meta();
        const float ox = boss_x + 64.0f;
        const float oy = std::clamp(boss_y + 160.0f + float((next_rand() % 140) - 70), 70.0f, 410.0f);
        const float dx = (px + 28.0f) - ox;
        const float dy = (py + 28.0f) - oy;
        const float dist = std::max(1.0f, std::hypot(dx, dy));
        const float base_spd = 3.2f + 0.18f * float(stage_index);

        ++boss_wave;
        const int pat = meta.pattern;
        if (pat == 0) {
            // Stage 1 (Nemu): alternating drifting sakura petals and telegraphed bell laser
            if (boss_wave % 3 == 0) {
                const float ly = std::clamp(boss_y + 265.0f, 160.0f, 340.0f);
                enemy_bullets.push_back({boss_x + 40.0f, ly, -base_spd * 2.1f, 0.0f, 18.0f, 5, 0, 3500});
            } else {
                for (int i = -1; i <= 1; ++i) {
                    const float ang = std::atan2(dy, dx) + float(i) * 0.24f;
                    enemy_bullets.push_back({ox, oy, std::cos(ang) * base_spd, std::sin(ang) * base_spd, 9.0f, 0, 0, 7000});
                }
            }
        } else if (pat == 1) {
            // Music note wave fan
            for (int i = -2; i <= 2; ++i) {
                const float ang = 3.14159f + float(i) * 0.24f;
                enemy_bullets.push_back({ox, oy, std::cos(ang) * base_spd, std::sin(ang) * base_spd, 11.0f, 1, 0, 7000});
            }
        } else if (pat == 2) {
            // Aimed love-letter burst + petals
            const float aim = std::atan2(dy, dx);
            for (int i = -1; i <= 1; ++i) {
                const float spd = base_spd + float(std::abs(i)) * 0.4f;
                enemy_bullets.push_back({ox, oy, std::cos(aim + float(i) * 0.16f) * spd,
                                         std::sin(aim + float(i) * 0.16f) * spd, 12.0f, 3, 0, 7000});
            }
        } else if (pat == 3) {
            // Oden skewers + fast aimed cat can
            for (int i = 0; i < 4; ++i) {
                const float by = 80.0f + float(i) * 105.0f + float((boss_wave % 2) * 35);
                enemy_bullets.push_back({ox, by, -base_spd * 0.95f, 0.0f, 13.0f, 2, 0, 7000});
            }
            enemy_bullets.push_back({ox, oy, (dx / dist) * (base_spd * 1.25f),
                                     (dy / dist) * (base_spd * 1.25f), 12.0f, 4, 0, 7000});
        } else {
            // Final pattern: alternating 5-way fan and horizontal energy beam
            if (boss_wave % 4 == 0) {
                enemy_bullets.push_back({ox, std::clamp(py + 28.0f, 90.0f, 390.0f), -base_spd * 1.9f, 0.0f, 18.0f, 5, 0, 4000});
            } else {
                const float aim = std::atan2(dy, dx);
                for (int i = -2; i <= 2; ++i) {
                    const float ang = aim + float(i) * 0.20f;
                    enemy_bullets.push_back({ox, oy, std::cos(ang) * (base_spd * 1.05f),
                                             std::sin(ang) * (base_spd * 1.05f), 10.0f, (i & 1) ? 0 : 1, 0, 7000});
                }
            }
        }

        if (!stage_art.poses.empty()) {
            boss_pose = (boss_pose + 1) % int(stage_art.poses.size());
            boss_pose_ms = 420;
        }
        const int interval = std::max(520, 1250 - stage_index * 55);
        boss_fire_ms = interval + int(next_rand() % 300);
        queue_se(3);
    }

    bool hit_boss_pixel(float sx, float sy) const {
        if (stage_art.poses.empty()) {
            return sx >= boss_x && sx <= boss_x + 220.0f && sy >= boss_y && sy <= boss_y + 380.0f;
        }
        const size_t idx = size_t(std::clamp(boss_pose, 0, int(stage_art.poses.size()) - 1));
        const Image& sprite = stage_art.poses[idx];
        const int lx = int(sx - boss_x);
        const int ly = int(sy - boss_y);
        if (lx < 0 || ly < 0 || lx >= sprite.w || ly >= sprite.h) return false;

        if (idx < stage_art.masks.size() && stage_art.masks[idx].valid()) {
            const Image& mask = stage_art.masks[idx];
            if (lx < mask.w && ly < mask.h) {
                const uint8_t* p = mask.rgba.data() + (size_t(ly) * mask.w + size_t(lx)) * 4;
                if (p[0] < 210 || p[1] < 210 || p[2] < 210) return true;
            }
        }
        const uint8_t* sp = sprite.rgba.data() + (size_t(ly) * sprite.w + size_t(lx)) * 4;
        return sp[3] > 96;
    }

    void damage_boss(int dmg, float hit_x, float hit_y, bool big_fx) {
        boss_hp = std::max(0, boss_hp - dmg);
        boss_flash_ms = 90;
        const int score_mul = (edition == Edition::AfterBanana2 && selected_partner == 0) ? 125 : 100;
        score += (dmg * 10 * score_mul) / 100;
        if (!big_fx) bomb_charge = std::min(100, bomb_charge + 4);
        explosions.push_back({hit_x, hit_y, 0, big_fx ? 460 : 260, big_fx});

        if (boss_hp > 0) return;
        for (int i = 0; i < 4; ++i) {
            explosions.push_back({
                boss_x + 60.0f + float(next_rand() % 160),
                boss_y + 80.0f + float(next_rand() % 240),
                0, 520, true
            });
        }
        enemy_bullets.clear();
        last_stage_bonus = (stage_index + 1) * 5000;
        last_time_bonus = (stage_time_ms / 1000) * 100;
        last_life_bonus = lives * 2000;
        score += last_stage_bonus + last_time_bonus + last_life_bonus;
        queue_se(edition == Edition::AfterBanana1 ? 12 : 10);
        phase = Phase::StageClear;
        phase_timer_ms = 450;
    }

    void damage_player() {
        if (player_invuln_ms > 0) return;
        --lives;
        weapon_level = std::max(0, weapon_level - 1);
        player_invuln_ms = 2200;
        explosions.push_back({px + 28.0f, py + 28.0f, 0, 380, true});
        enemy_bullets.clear();
        queue_se(edition == Edition::AfterBanana1 ? 7 : 5);
        if (lives > 0) return;
        time_over = false;
        record_ranking();
        phase = Phase::GameOver;
        phase_timer_ms = 400;
        queue_bgm_stop();
    }

    void update_playing(uint32_t dt_ms) {
        const float step = float(dt_ms) / 16.6667f;
        bg_scroll = std::fmod(bg_scroll + step * 2.2f, 800.0f);
        player_anim_ms = (player_anim_ms + int(dt_ms)) % (player_cfg.anim_ms * 2);
        if (player_invuln_ms > 0) player_invuln_ms = std::max(0, player_invuln_ms - int(dt_ms));
        if (boss_flash_ms > 0) boss_flash_ms = std::max(0, boss_flash_ms - int(dt_ms));
        if (sp_active_ms > 0) sp_active_ms = std::max(0, sp_active_ms - int(dt_ms));
        if (boss_pose_ms > 0) {
            boss_pose_ms = std::max(0, boss_pose_ms - int(dt_ms));
            if (boss_pose_ms == 0) boss_pose = 0;
        }

        stage_time_ms = std::max(0, stage_time_ms - int(dt_ms));
        if (stage_time_ms == 0) {
            time_over = true;
            record_ranking();
            phase = Phase::GameOver;
            phase_timer_ms = 400;
            queue_bgm_stop();
            return;
        }

        // Energy gauge: drains while transformed into Banana/Onigiri/Cat Suit, regenerates in normal form.
        const float dt_sec = float(dt_ms) / 1000.0f;
        if (suit_mode) {
            energy_f = std::max(0.0f, energy_f - 22.0f * dt_sec);
            if (energy_f <= 0.0f) suit_mode = false;
        } else {
            energy_f = std::min(float(max_power), energy_f + 7.5f * dt_sec);
        }
        power = int(std::lround(energy_f));

        // Manual firing only (no auto-fire!): fire when FIRE button/key is held or burst-tapped,
        // and only while in normal form (Suit mode is defensive shield).
        if (fire_cooldown_ms > 0) fire_cooldown_ms = std::max(0, fire_cooldown_ms - int(dt_ms));
        if (manual_fire_burst_ms > 0) manual_fire_burst_ms = std::max(0, manual_fire_burst_ms - int(dt_ms));
        if (!suit_mode && (fire_held || manual_fire_burst_ms > 0) && fire_cooldown_ms <= 0) {
            spawn_player_shots();
        }

        // Boss vertical patrol & attacks
        boss_y += boss_vy * step;
        if (boss_y < -40.0f) { boss_y = -40.0f; boss_vy = std::abs(boss_vy); }
        if (boss_y > 110.0f) { boss_y = 110.0f; boss_vy = -std::abs(boss_vy); }
        boss_fire_ms -= int(dt_ms);
        if (boss_fire_ms <= 0 && sp_active_ms <= 0) spawn_boss_attack();

        // Utamaru ally delivery
        if (!ally_active) {
            ally_spawn_ms -= int(dt_ms);
            if (ally_spawn_ms <= 0) {
                ally_active = true;
                ally_dropped = false;
                ally_x = float(kNativeW + 10);
                ally_y = 58.0f + float(next_rand() % 90);
            }
        } else {
            ally_x -= 3.2f * step;
            if (!ally_dropped && ally_x < 430.0f) {
                ally_dropped = true;
                const int kind = int(next_rand() % 3);
                items.push_back({ally_x, ally_y + 20.0f, -1.6f, 0.35f, kind});
            }
            if (ally_x < -80.0f) {
                ally_active = false;
                ally_spawn_ms = 11000 + int(next_rand() % 4000);
            }
        }

        // Advance player shots & check boss collision
        std::vector<PlayerShot> spawned_splits;
        for (size_t i = 0; i < player_shots.size();) {
            auto& s = player_shots[i];
            s.x += s.vx * step;
            s.y += s.vy * step;
            s.anim_ms += int(dt_ms);
            if (edition == Edition::AfterBanana2 && selected_char == 1 &&
                s.weapon == 2 && !s.split_done && s.x > 300.0f) {
                s.split_done = true;
                spawned_splits.push_back({s.x, s.y, s.vx * 0.85f, -3.0f, s.damage / 2, 1, 0, true});
                spawned_splits.push_back({s.x, s.y, s.vx * 0.85f, 3.0f, s.damage / 2, 1, 0, true});
            }
            const bool out = s.x > kNativeW + 48 || s.y < -48 || s.y > kNativeH + 48;
            if (out) {
                player_shots.erase(player_shots.begin() + ptrdiff_t(i));
                continue;
            }
            if (hit_boss_pixel(s.x + 16.0f, s.y + 16.0f)) {
                const int dmg = s.damage;
                const float hx = s.x + 16.0f, hy = s.y + 16.0f;
                player_shots.erase(player_shots.begin() + ptrdiff_t(i));
                damage_boss(dmg, hx, hy, false);
                if (phase != Phase::Playing) return;
                continue;
            }
            ++i;
        }
        for (auto& sp : spawned_splits) player_shots.push_back(sp);

        // Advance enemy bullets & check player hitbox
        const float pcx = px + 32.0f;
        const float pcy = py + 32.0f;
        for (size_t i = 0; i < enemy_bullets.size();) {
            auto& b = enemy_bullets[i];
            b.x += b.vx * step;
            b.y += b.vy * step;
            b.anim_ms += int(dt_ms);
            b.ttl_ms -= int(dt_ms);
            const bool out = b.ttl_ms <= 0 || b.x < -80 || b.x > kNativeW + 80 || b.y < -80 || b.y > kNativeH + 80;
            if (out) {
                enemy_bullets.erase(enemy_bullets.begin() + ptrdiff_t(i));
                continue;
            }
            const float hit_r = b.radius + (suit_mode ? 24.0f : 11.0f);
            if (std::hypot(b.x - pcx, b.y - pcy) <= hit_r) {
                if (suit_mode) {
                    // Banana Suit shields player and neutralizes incoming bullets!
                    explosions.push_back({b.x, b.y, 0, 200, false});
                    score += 50;
                    bomb_charge = std::min(100, bomb_charge + 2);
                    enemy_bullets.erase(enemy_bullets.begin() + ptrdiff_t(i));
                    continue;
                }
                enemy_bullets.erase(enemy_bullets.begin() + ptrdiff_t(i));
                damage_player();
                if (phase != Phase::Playing) return;
                continue;
            }
            ++i;
        }

        // Advance items & check pickup
        for (size_t i = 0; i < items.size();) {
            auto& it = items[i];
            it.x += it.vx * step;
            it.y += it.vy * step;
            if (it.y > 420.0f || it.y < 60.0f) it.vy = -it.vy;
            if (it.x < -50.0f) {
                items.erase(items.begin() + ptrdiff_t(i));
                continue;
            }
            if (std::hypot((it.x + 20.0f) - pcx, (it.y + 20.0f) - pcy) <= 36.0f) {
                apply_pickup(it.kind);
                items.erase(items.begin() + ptrdiff_t(i));
                continue;
            }
            ++i;
        }

        // Advance explosions
        for (size_t i = 0; i < explosions.size();) {
            explosions[i].elapsed_ms += int(dt_ms);
            if (explosions[i].elapsed_ms >= explosions[i].duration_ms) {
                explosions.erase(explosions.begin() + ptrdiff_t(i));
            } else {
                ++i;
            }
        }
    }

    void apply_pickup(int kind) {
        ++items_collected;
        queue_se(edition == Edition::AfterBanana1 ? 5 : 4);
        if (kind == 0) {
            if (weapon_level < 2) ++weapon_level;
            else score += 2000;
        } else if (kind == 1) {
            if (energy_f >= float(max_power) * 0.95f && lives < 5) ++lives;
            energy_f = std::min(float(max_power), energy_f + 45.0f);
            power = int(std::lround(energy_f));
            bomb_charge = std::min(100, bomb_charge + 25);
        } else {
            score += 3000;
        }
    }

    void update(uint32_t elapsed_ms) {
        if (phase == Phase::Finished || phase == Phase::Paused) return;
        const uint32_t dt = std::min<uint32_t>(elapsed_ms, 50);

        if (phase == Phase::StageIntro) {
            phase_timer_ms = std::max(0, phase_timer_ms - int(dt));
            const float t = 1.0f - float(phase_timer_ms) / 1100.0f;
            boss_x = float(kNativeW + 10) + (boss_target_x - float(kNativeW + 10)) * std::clamp(t, 0.0f, 1.0f);
            bg_scroll = std::fmod(bg_scroll + float(dt) * 0.13f, 800.0f);
            if (phase_timer_ms == 0) phase = Phase::Playing;
            return;
        }
        if (phase == Phase::Playing) {
            update_playing(dt);
            return;
        }
        if (phase_timer_ms > 0) {
            phase_timer_ms = std::max(0, phase_timer_ms - int(dt));
        }
    }

    void clamp_player() {
        px = std::clamp(px, 10.0f, 360.0f);
        py = std::clamp(py, 58.0f, float(kNativeH - 70));
    }

    int title_item_count() const {
        return edition == Edition::AfterBanana1 ? 2 : 3;
    }

    int title_hit_index(int x, int y) const {
        if (edition == Edition::AfterBanana1) {
            const ScreenRect start_r{to_screen_x(100), to_screen_y(294), to_screen_size(440), to_screen_size(74)};
            const ScreenRect exit_r{to_screen_x(100), to_screen_y(368), to_screen_size(440), to_screen_size(74)};
            if (start_r.contains(x, y)) return 0;
            if (exit_r.contains(x, y)) return 1;
            return -1;
        }
        for (int i = 0; i < 3; ++i) {
            const ScreenRect r{to_screen_x(95), to_screen_y(float(258 + i * 72)), to_screen_size(450), to_screen_size(72)};
            if (r.contains(x, y)) return i;
        }
        return -1;
    }

    void confirm_title_selection() {
        queue_se(edition == Edition::AfterBanana1 ? 2 : 1);
        if (edition == Edition::AfterBanana1) {
            if (menu_cursor == 0) start_new_run();
            else { queue_bgm_stop(); phase = Phase::Finished; }
            return;
        }
        if (menu_cursor == 0) {
            phase = Phase::CharSelect;
            menu_cursor = selected_char;
        } else if (menu_cursor == 1) {
            phase = Phase::Ranking;
        } else {
            queue_bgm_stop();
            phase = Phase::Finished;
        }
    }

    bool handle_right_menu_pad(int x, int y) {
        if (phase == Phase::Title) {
            const int count = title_item_count();
            if (kBtnMenuUp.contains(x, y)) {
                menu_cursor = (menu_cursor + count - 1) % count;
                queue_se(0);
                return true;
            }
            if (kBtnMenuDown.contains(x, y)) {
                menu_cursor = (menu_cursor + 1) % count;
                queue_se(0);
                return true;
            }
            if (kBtnMenuOk.contains(x, y)) {
                confirm_title_selection();
                return true;
            }
            if (kBtnMenuX.contains(x, y)) {
                queue_se(edition == Edition::AfterBanana1 ? 2 : 1);
                if (edition == Edition::AfterBanana1) phase = Phase::Ranking;
                else { queue_bgm_stop(); phase = Phase::Finished; }
                return true;
            }
            return false;
        }
        if (phase == Phase::Ranking && kBtnMenuX.contains(x, y)) {
            enter_title();
            return true;
        }
        if (phase == Phase::GameOver && phase_timer_ms <= 0) {
            if (kBtnMenuOk.contains(x, y)) {
                start_stage(stage_index);
                lives = player_cfg.lives;
                return true;
            }
            if (kBtnMenuX.contains(x, y)) {
                enter_title();
                return true;
            }
        }
        return false;
    }

    void handle_title_tap(int x, int y) {
        if (handle_right_menu_pad(x, y)) return;
        if (edition == Edition::AfterBanana1) {
            const ScreenRect rank_hint{to_screen_x(300), to_screen_y(442), to_screen_size(340), to_screen_size(38)};
            if (rank_hint.contains(x, y)) {
                queue_se(2);
                phase = Phase::Ranking;
                return;
            }
        }
        const int hit = title_hit_index(x, y);
        if (hit >= 0) {
            menu_cursor = hit;
            confirm_title_selection();
        }
    }

    void handle_select_tap(int x, int y) {
        if (kBtnLeftBack.contains(x, y) || kBtnMenuX.contains(x, y)) {
            if (phase == Phase::PartnerSelect) phase = Phase::CharSelect;
            else enter_title();
            return;
        }
        if (phase == Phase::CharSelect) {
            for (int i = 0; i < 3; ++i) {
                const ScreenRect r{to_screen_x(48), to_screen_y(96 + i * 116), to_screen_size(544), to_screen_size(104)};
                if (!r.contains(x, y)) continue;
                if (selected_char == i) {
                    phase = Phase::PartnerSelect;
                    queue_se(1);
                } else {
                    selected_char = i;
                    queue_se(0);
                }
                return;
            }
            if (kBtnMenuOk.contains(x, y)) {
                phase = Phase::PartnerSelect;
                queue_se(1);
            }
            return;
        }
        for (int i = 0; i < 3; ++i) {
            const ScreenRect r{to_screen_x(float(132 + i * 130)), to_screen_y(168), to_screen_size(116), to_screen_size(170)};
            if (!r.contains(x, y)) continue;
            if (selected_partner == i) {
                start_new_run();
                queue_se(1);
            } else {
                selected_partner = i;
                queue_se(0);
            }
            return;
        }
        if (kBtnMenuOk.contains(x, y)) {
            start_new_run();
            queue_se(1);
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
            queue_se(0);
            return;
        }
        if (kBtnHelpClose.contains(x, y) || kBtnLeftBack.contains(x, y) || kBtnMenuX.contains(x, y)) {
            help_open = false;
            queue_se(0);
        }
    }

    void handle_paused_tap(int x, int y) {
        const ScreenRect btns[4] = {
            {to_screen_x(190), to_screen_y(148), to_screen_size(260), to_screen_size(56)},
            {to_screen_x(190), to_screen_y(218), to_screen_size(260), to_screen_size(56)},
            {to_screen_x(190), to_screen_y(288), to_screen_size(260), to_screen_size(56)},
            {to_screen_x(190), to_screen_y(358), to_screen_size(260), to_screen_size(56)},
        };
        if (btns[0].contains(x, y) || kBtnPause.contains(x, y)) { phase = Phase::Playing; return; }
        if (btns[1].contains(x, y)) { open_help(true); return; }
        if (btns[2].contains(x, y)) { enter_title(); return; }
        if (btns[3].contains(x, y)) { queue_bgm_stop(); phase = Phase::Finished; }
    }

    void handle_end_tap(int x, int y) {
        if (phase_timer_ms > 0) return;
        if (handle_right_menu_pad(x, y)) return;
        if (phase == Phase::StageClear) {
            if (stage_index + 1 < stage_count()) {
                start_stage(stage_index + 1);
            } else {
                record_ranking();
                phase = Phase::Victory;
                phase_timer_ms = 400;
            }
            return;
        }
        if (phase == Phase::GameOver) {
            enter_title();
            return;
        }
        if (phase == Phase::Victory || phase == Phase::Ranking) {
            enter_title();
        }
    }

    void pointer(int action, int x, int y) {
        if (phase == Phase::Finished) return;
        if (action == 3) {
            pointer_down = false;
            dragging_player = false;
            fire_held = false;
            return;
        }

        if (phase == Phase::Playing || phase == Phase::StageIntro) {
            if (action == 0) {
                if (kBtnPause.contains(x, y)) {
                    pointer_down = false;
                    fire_held = false;
                    dragging_player = false;
                    phase = Phase::Paused;
                    return;
                }
                if (kBtnSp.contains(x, y)) { trigger_special(); return; }
                if (kBtnSuit.contains(x, y)) { toggle_suit_mode(); return; }
                if (kBtnFire.contains(x, y)) {
                    fire_held = true;
                    manual_fire_burst_ms = 220;
                    if (phase == Phase::Playing && !suit_mode && fire_cooldown_ms <= 0) spawn_player_shots();
                    return;
                }
                if (x >= kPlayX && x < kPlayX + kPlayW) {
                    pointer_down = true;
                    dragging_player = true;
                    last_ptr_x = x;
                    last_ptr_y = y;
                }
                return;
            }
            if (action == 2) {
                if (x >= kPlayX && x < kPlayX + kPlayW && pointer_down && dragging_player) {
                    const float partner_mul = (edition == Edition::AfterBanana2 && selected_partner == 0) ? 1.18f : 1.0f;
                    const float suit_mul = suit_mode ? 0.72f : 1.0f;
                    px += (float(x - last_ptr_x) / kScale) * partner_mul * suit_mul;
                    py += (float(y - last_ptr_y) / kScale) * partner_mul * suit_mul;
                    clamp_player();
                    last_ptr_x = x;
                    last_ptr_y = y;
                }
                return;
            }
            if (action == 1) {
                if (x >= kPlayX + kPlayW || kBtnFire.contains(x, y)) {
                    fire_held = false;
                } else {
                    pointer_down = false;
                    dragging_player = false;
                }
            }
            return;
        }

        if (action == 0) {
            pointer_down = true;
            if (!help_open && phase == Phase::Title) {
                const int hit = title_hit_index(x, y);
                if (hit >= 0) menu_cursor = hit;
            }
            return;
        }
        if (action == 2 && pointer_down && !help_open && phase == Phase::Title) {
            const int hit = title_hit_index(x, y);
            if (hit >= 0) menu_cursor = hit;
            return;
        }
        if (action != 1 || !pointer_down) return;
        pointer_down = false;

        if (help_open) { handle_help_tap(x, y); return; }
        if (phase == Phase::Title && kBtnHelpMargin.contains(x, y)) { open_help(false); return; }
        if (phase == Phase::Title) { handle_title_tap(x, y); return; }
        if (phase == Phase::CharSelect || phase == Phase::PartnerSelect) { handle_select_tap(x, y); return; }
        if (phase == Phase::Paused) { handle_paused_tap(x, y); return; }
        handle_end_tap(x, y);
    }

    void key(Dc2dmMinigame::Key k) {
        if (phase == Phase::Finished) return;
        using K = Dc2dmMinigame::Key;

        if (help_open) {
            if (k == K::Cancel || k == K::Accept) help_open = false;
            else if ((k == K::Left || k == K::Right) && dc1_help_has_toggle(false)) {
                help_lang = dc1_help_toggle_lang(help_lang, false);
            }
            return;
        }

        if (phase == Phase::Title) {
            const int count = title_item_count();
            if (k == K::Up) menu_cursor = (menu_cursor + count - 1) % count;
            else if (k == K::Down) menu_cursor = (menu_cursor + 1) % count;
            else if (k == K::Accept) confirm_title_selection();
            else if (k == K::Next && edition == Edition::AfterBanana1) phase = Phase::Ranking;
            else if (k == K::Cancel) { queue_bgm_stop(); phase = Phase::Finished; }
            return;
        }
        if (phase == Phase::CharSelect) {
            if (k == K::Up || k == K::Left) selected_char = (selected_char + 2) % 3;
            else if (k == K::Down || k == K::Right) selected_char = (selected_char + 1) % 3;
            else if (k == K::Accept) phase = Phase::PartnerSelect;
            else if (k == K::Cancel) enter_title();
            return;
        }
        if (phase == Phase::PartnerSelect) {
            if (k == K::Up || k == K::Left) selected_partner = (selected_partner + 2) % 3;
            else if (k == K::Down || k == K::Right) selected_partner = (selected_partner + 1) % 3;
            else if (k == K::Accept) start_new_run();
            else if (k == K::Cancel) phase = Phase::CharSelect;
            return;
        }
        if (phase == Phase::Playing || phase == Phase::StageIntro) {
            const float step = float(suit_mode ? player_cfg.slow_speed : player_cfg.fast_speed) * 2.5f;
            if (k == K::Left) px -= step;
            else if (k == K::Right) px += step;
            else if (k == K::Up) py -= step;
            else if (k == K::Down) py += step;
            else if (k == K::Accept) {
                manual_fire_burst_ms = 260;
                if (phase == Phase::Playing && !suit_mode && fire_cooldown_ms <= 0) spawn_player_shots();
            } else if (k == K::Previous) {
                toggle_suit_mode();
            } else if (k == K::Next) {
                if (can_trigger_special()) trigger_special();
                else toggle_suit_mode();
            } else if (k == K::Cancel) {
                fire_held = false;
                phase = Phase::Paused;
            }
            clamp_player();
            return;
        }
        if (phase == Phase::Paused) {
            if (k == K::Cancel || k == K::Accept) phase = Phase::Playing;
            return;
        }
        if (phase_timer_ms > 0) return;
        if (k == K::Cancel) { enter_title(); return; }
        if (k == K::Accept) {
            if (phase == Phase::StageClear) handle_end_tap(0, 0);
            else if (phase == Phase::GameOver) { start_stage(stage_index); lives = player_cfg.lives; }
            else enter_title();
        }
    }

    // ---- Rendering helpers ----

    void draw_side_panels(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        // Keep side pillars clean dark-black; never place text in top-left (y < 230)
        // where Android's floating menu & Back/Sidemenu pills live.
        fill_rect(frame, 0, 0, kPlayX, kScreenH, 10, 12, 22);
        fill_rect(frame, kPlayX + kPlayW, 0, kScreenW - (kPlayX + kPlayW), kScreenH, 10, 12, 22);
        fill_rect(frame, kPlayX - 2, 0, 2, kScreenH, 52, 66, 102);
        fill_rect(frame, kPlayX + kPlayW, 0, 2, kScreenH, 52, 66, 102);

        if (help_open) {
            draw_panel_button(font, frame, kBtnMenuX, "BACK", "", false, 64, 72, 118);
            return;
        }
        if (phase == Phase::Title) {
            draw_panel_button(font, frame, kBtnHelpMargin, dc1_help_margin_label(), "", false, 48, 86, 152);
            draw_panel_button(font, frame, kBtnMenuUp, "UP", "", false, 38, 48, 84);
            draw_panel_button(font, frame, kBtnMenuDown, "DOWN", "", false, 38, 48, 84);
            draw_panel_button(font, frame, kBtnMenuOk, "OK", "", true, 54, 126, 84);
            draw_panel_button(font, frame, kBtnMenuX,
                              edition == Edition::AfterBanana1 ? "RANK" : "EXIT", "", false, 64, 72, 118);
            return;
        }
        if (phase == Phase::CharSelect || phase == Phase::PartnerSelect) {
            draw_panel_button(font, frame, kBtnMenuOk,
                              phase == Phase::CharSelect ? "NEXT" : "START", "", true, 54, 126, 84);
            draw_panel_button(font, frame, kBtnMenuX, "BACK", "", false, 64, 72, 118);
            return;
        }
        if (phase == Phase::Ranking) {
            draw_panel_button(font, frame, kBtnMenuX, "BACK", "", false, 64, 72, 118);
            return;
        }
        if (phase == Phase::GameOver) {
            draw_panel_button(font, frame, kBtnMenuOk, "RETRY", "", true, 54, 126, 84);
            draw_panel_button(font, frame, kBtnMenuX, "TITLE", "", false, 116, 56, 70);
            return;
        }

        if (phase != Phase::Playing && phase != Phase::StageIntro && phase != Phase::Paused) return;
        draw_text(font, frame, "STAGE " + std::to_string(stage_index + 1) + "/" + std::to_string(stage_count()),
                  14, 248, 17.0f, 0xCFE4FF);
        if (edition == Edition::AfterBanana2) {
            draw_text(font, frame, kCharNames[selected_char], 14, 280, 17.0f, 0xFFFFFF);
            draw_text(font, frame, std::string("+ ") + kPartnerNames[selected_partner], 14, 306, 16.0f, 0xA8F0C6);
        }
        draw_text(font, frame, "WPN LV " + std::to_string(weapon_level + 1), 14, 344, 17.0f, 0xFFD27D);
        draw_text(font, frame, "Drag screen", 14, 626, 15.0f, 0x8EA3CC);
        draw_text(font, frame, "to move", 14, 650, 15.0f, 0x8EA3CC);

        draw_panel_button(font, frame, kBtnPause, "PAUSE", "", phase == Phase::Paused, 56, 70, 120);
        const bool ready = can_trigger_special();
        const std::string sp_sub = sp_stock > 0
            ? ("x" + std::to_string(sp_stock))
            : (std::to_string(bomb_charge) + "%");
        draw_panel_button(font, frame, kBtnSp, "BOMB", sp_sub, ready,
                          ready ? 196 : 58, ready ? 58 : 62, ready ? 132 : 96);

        const char* suit_label = "BANANA";
        if (edition == Edition::AfterBanana2 && selected_char == 1) suit_label = "ONIGIRI";
        else if (edition == Edition::AfterBanana2 && selected_char == 2) suit_label = "CAT";
        const int energy_pct = (power * 100) / std::max(1, max_power);
        const std::string suit_sub = suit_mode ? "GUARD ON" : (std::to_string(energy_pct) + "%");
        draw_panel_button(font, frame, kBtnSuit, suit_label, suit_sub, suit_mode,
                          suit_mode ? 204 : 68, suit_mode ? 156 : 112, suit_mode ? 24 : 58);

        const bool fire_lit = !suit_mode && (fire_held || manual_fire_burst_ms > 0);
        draw_panel_button(font, frame, kBtnFire, "FIRE", suit_mode ? "LOCKED" : "HOLD", fire_lit,
                          suit_mode ? 54 : (fire_lit ? 224 : 178),
                          suit_mode ? 58 : (fire_lit ? 96 : 64),
                          suit_mode ? 76 : (fire_lit ? 42 : 48));
    }

    void draw_digits_fix1(std::vector<uint8_t>& frame, int value, int digits,
                          float gx, float gy, bool green) const {
        if (!fix1.valid()) return;
        const bool is1 = (edition == Edition::AfterBanana1);
        const int base_x = is1 ? (green ? 520 : 200) : (green ? 432 : 104);
        const int dw = is1 ? (green ? 24 : 32) : (green ? 16 : 24);
        const int dh = is1 ? 32 : 28;
        const int step_x = is1 ? (green ? 20 : 28) : (green ? 15 : 21);
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%0*d", digits, std::max(0, value));
        for (int i = 0; buf[i] != '\0'; ++i) {
            const int d = buf[i] - '0';
            if (d < 0 || d > 9) continue;
            blit_native(frame, fix1, {base_x + d * dw, 0, dw, dh}, gx + float(i * step_x), gy);
        }
    }

    void draw_title(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        if (title_bg.valid()) {
            blit_native(frame, title_bg, {0, 0, title_bg.w, title_bg.h}, 0, 0);
        } else {
            fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 32, 48, 92);
        }

        if (title_text.valid() && edition == Edition::AfterBanana1) {
            const int row_h = title_text.h / 4;
            const Dc1ShootRect start_r{0, (menu_cursor == 0 ? 2 : 0) * row_h, title_text.w, row_h};
            const Dc1ShootRect exit_r{0, (menu_cursor == 1 ? 3 : 1) * row_h, title_text.w, row_h};
            blit_native(frame, title_text, start_r, 100, 294);
            blit_native(frame, title_text, exit_r, 100, 368);
            return;
        }
        if (title_text.valid() && edition == Edition::AfterBanana2) {
            const int row_h = title_text.h / 6;
            for (int i = 0; i < 3; ++i) {
                const int row = (menu_cursor == i) ? i : (i + 3);
                blit_native(frame, title_text, {0, row * row_h, title_text.w, row_h}, 95, float(258 + i * 72));
            }
            return;
        }

        const char* labels[3] = {"START GAME", "RANKING", "EXIT"};
        const int count = title_item_count();
        for (int i = 0; i < count; ++i) {
            const int lbl = (count == 2 && i == 1) ? 2 : i;
            const ScreenRect r{to_screen_x(160), to_screen_y(float(294 + i * 74)), to_screen_size(320), to_screen_size(56)};
            draw_panel_button(font, frame, r, labels[lbl], "", menu_cursor == i, 56, 86, 150);
        }
    }

    void draw_select(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        if (phase == Phase::CharSelect) {
            if (select_bg.valid()) blit_native(frame, select_bg, {0, 0, select_bg.w, select_bg.h}, 0, 0);
            else fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 28, 38, 72);
            for (int i = 0; i < 3; ++i) {
                const int y = 96 + i * 116;
                if (select_sheet.valid()) {
                    const int row = (selected_char == i) ? 1 : 0;
                    blit_native(frame, select_sheet, {i * 544, row * 104, 544, 104}, 48, float(y));
                } else {
                    const ScreenRect r{to_screen_x(48), to_screen_y(float(y)), to_screen_size(544), to_screen_size(104)};
                    draw_panel_button(font, frame, r, kCharNames[i], "", selected_char == i, 64, 90, 148);
                }
            }
            return;
        }

        if (partner_bg.valid()) blit_native(frame, partner_bg, {0, 0, partner_bg.w, partner_bg.h}, 0, 0);
        else fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 32, 42, 78);
        if (partner_sheet.valid()) {
            // Exact PC layout: 3 partner portraits in the middle (y=168), DATAFILE card at bottom (y=342).
            for (int i = 0; i < 3; ++i) {
                const int col = (selected_partner == i) ? (i + 3) : i;
                blit_native(frame, partner_sheet, {col * 104, 312, 104, 168}, float(132 + i * 130), 168);
            }
            blit_native(frame, partner_sheet, {0, selected_partner * 104, 544, 104}, 46, 342);
            return;
        }
        for (int i = 0; i < 3; ++i) {
            const ScreenRect r{to_screen_x(float(132 + i * 130)), to_screen_y(168), to_screen_size(116), to_screen_size(170)};
            draw_panel_button(font, frame, r, kPartnerNames[i], "", selected_partner == i, 68, 92, 148);
        }
    }

    void draw_playfield(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        // Scrolling background
        if (stage_art.bg.valid()) {
            const int bw = stage_art.bg.w;
            const int off = int(bg_scroll) % bw;
            blit_native(frame, stage_art.bg, {off, 0, bw - off, stage_art.bg.h}, 0, 0);
            if (bw - off < kNativeW) {
                blit_native(frame, stage_art.bg, {0, 0, kNativeW - (bw - off), stage_art.bg.h}, float(bw - off), 0);
            }
        } else {
            fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 42, 76, 134);
        }

        // Boss sprite (+ white hit flash)
        if (!stage_art.poses.empty()) {
            const size_t idx = size_t(std::clamp(boss_pose, 0, int(stage_art.poses.size()) - 1));
            const bool flash = boss_flash_ms > 0 && idx < stage_art.flashes.size() && stage_art.flashes[idx].valid();
            const Image& img = flash ? stage_art.flashes[idx] : stage_art.poses[idx];
            blit_native(frame, img, {0, 0, img.w, img.h}, boss_x, boss_y);
        } else {
            fill_rect(frame, to_screen_x(boss_x), to_screen_y(boss_y + 40), to_screen_size(190), to_screen_size(300),
                      boss_flash_ms > 0 ? 255 : 220, boss_flash_ms > 0 ? 255 : 96, boss_flash_ms > 0 ? 255 : 138);
        }

        // Utamaru ally
        if (ally_active) {
            const Dc1ShootRect ar = ally_cfg.body_frames.empty() ? Dc1ShootRect{0, 128, 64, 64} : ally_cfg.body_frames[0];
            if (ally_sheet.valid()) blit_native(frame, ally_sheet, ar, ally_x, ally_y);
            else fill_rect(frame, to_screen_x(ally_x), to_screen_y(ally_y), 48, 48, 255, 240, 180);
        }

        // Pickup items
        for (const auto& it : items) {
            const int k = std::clamp(it.kind, 0, 2);
            if (fix1.valid() && k < int(ally_cfg.weapons.size()) && !ally_cfg.weapons[size_t(k)].frames.empty()) {
                blit_native(frame, fix1, ally_cfg.weapons[size_t(k)].frames[0], it.x, it.y);
            } else {
                const uint8_t cr = k == 0 ? 255 : (k == 1 ? 100 : 255);
                const uint8_t cg = k == 0 ? 140 : (k == 1 ? 230 : 220);
                fill_rect(frame, to_screen_x(it.x), to_screen_y(it.y), 38, 38, cr, cg, 80);
            }
        }

        // Player shots
        for (const auto& s : player_shots) {
            const int wlv = std::clamp(s.weapon, 0, int(player_cfg.weapons.size()) - 1);
            if (shot_sheet.valid() && wlv >= 0 && !player_cfg.weapons[size_t(wlv)].frames.empty()) {
                const auto& frames = player_cfg.weapons[size_t(wlv)].frames;
                const size_t fi = size_t((s.anim_ms / player_cfg.shot_anim_ms) % int(frames.size()));
                blit_native(frame, shot_sheet, frames[fi], s.x, s.y);
            } else {
                fill_rect(frame, to_screen_x(s.x), to_screen_y(s.y), 24, 14, 255, 232, 64);
            }
        }

        // Player sprite (Banana/Onigiri/Cat Suit when transformed; blink when invulnerable)
        const bool show_suit = suit_mode || sp_active_ms > 0;
        const bool blink_hide = player_invuln_ms > 0 && !show_suit && ((player_invuln_ms / 80) % 2 == 0);
        if (!blink_hide) {
            if (show_suit && player_sheet.valid() && !player_cfg.suit_frames.empty()) {
                const size_t fi = size_t((player_anim_ms / player_cfg.anim_ms) % int(player_cfg.suit_frames.size()));
                blit_native(frame, player_sheet, player_cfg.suit_frames[fi], px - 8.0f, py - 12.0f);
            } else if (player_sheet.valid() && !player_cfg.body_frames.empty()) {
                const size_t fi = size_t((player_anim_ms / player_cfg.anim_ms) % int(player_cfg.body_frames.size()));
                blit_native(frame, player_sheet, player_cfg.body_frames[fi], px, py);
            } else {
                fill_rect(frame, to_screen_x(px), to_screen_y(py), 64, 64,
                          show_suit ? 255 : 255, show_suit ? 236 : 198, show_suit ? 32 : 70);
            }
        }

        // Enemy bullets (authentic sprites from mg/tama.CRX in Shoot 1 and mg/stage/common.CRX in Shoot 2)
        for (const auto& b : enemy_bullets) {
            if (tama.valid() && edition == Edition::AfterBanana1) {
                Dc1ShootRect sr = kTamaPetals[(b.anim_ms / 110) % 4];
                if (b.style == 1) sr = kTamaNotes[(b.anim_ms / 130) % 3];
                else if (b.style == 2) sr = kTamaOden[(b.anim_ms / 100) % 4];
                else if (b.style == 3) sr = kTamaLetter[(b.anim_ms / 120) % 4];
                else if (b.style == 4) sr = kTamaCan;
                else if (b.style == 5) sr = kTamaLaser;
                blit_native(frame, tama, sr, b.x - float(sr.w) * 0.5f, b.y - float(sr.h) * 0.5f);
            } else if (tama.valid() && edition == Edition::AfterBanana2) {
                Dc1ShootRect sr = kCommonBlossoms[(b.anim_ms / 110) % 4];
                if (b.style == 1) sr = kCommonNotes[(b.anim_ms / 130) % 3];
                else if (b.style == 2 || b.style == 3) sr = kTamaPetals[(b.anim_ms / 100) % 4];
                else if (b.style == 4) sr = kCommonOrb;
                else if (b.style == 5) sr = kTamaLaser;
                if (b.style == 5 && stage_index >= 12) sr = kCommonMegaBeam;
                blit_native(frame, tama, sr, b.x - float(sr.w) * 0.5f, b.y - float(sr.h) * 0.5f);
            } else {
                const int rad = to_screen_size(b.radius);
                const uint8_t cr = b.style == 5 ? 110 : 255;
                const uint8_t cg = b.style == 1 ? 230 : (b.style == 5 ? 210 : 120);
                const uint8_t cb = b.style == 5 ? 255 : 190;
                fill_rect(frame, to_screen_x(b.x) - rad, to_screen_y(b.y) - rad, rad * 2, rad * 2, cr, cg, cb);
                stroke_rect(frame, to_screen_x(b.x) - rad, to_screen_y(b.y) - rad, rad * 2, rad * 2, 255, 255, 255, 2);
            }
        }

        // Explosions
        for (const auto& ex : explosions) {
            const int fi = std::clamp((ex.elapsed_ms * 5) / std::max(1, ex.duration_ms), 0, 4);
            if (fix1.valid()) {
                const Dc1ShootRect* small_tbl = (edition == Edition::AfterBanana1) ? kSmallExp1 : kSmallExp2;
                const Dc1ShootRect sr = ex.big ? kBigExp[fi] : small_tbl[fi];
                blit_native(frame, fix1, sr, ex.x - float(sr.w) * 0.5f, ex.y - float(sr.h) * 0.5f);
            } else {
                const int sz = ex.big ? 96 : 36;
                fill_rect(frame, to_screen_x(ex.x) - sz / 2, to_screen_y(ex.y) - sz / 2, sz, sz, 255, 190, 64, 210);
            }
        }

        // Special Attack cut-in & purple shockwave
        if (sp_active_ms > 0) {
            const uint8_t a = uint8_t(std::clamp(sp_active_ms * 255 / 500, 40, 225));
            if (sp_cutin.valid()) {
                blit_native(frame, sp_cutin, {0, 0, sp_cutin.w, sp_cutin.h},
                            float((kNativeW - sp_cutin.w) / 2), float((kNativeH - sp_cutin.h) / 2), a);
            }
            if (fix1.valid()) {
                const int ri = std::clamp(((1400 - sp_active_ms) * 3) / 1400, 0, 2);
                blit_native(frame, fix1, kSpRings[ri], px - 48.0f, py - 48.0f, a);
            }
        }

        draw_hud(font, frame);

        if (phase == Phase::StageIntro) {
            if (edition == Edition::AfterBanana1 && fix2.valid()) {
                // Authentic PC warning: "こいつは危いぜ！ アァー、[Heroine]がやってくるよ！"
                blit_native(frame, fix2, {0, 336, 456, 160}, 92, 86);
                blit_native(frame, fix2, {0, 528, 100, 64}, 88, 268);
                blit_native(frame, fix2, {456, std::clamp(stage_index, 0, 4) * 80, 216, 80}, 182, 252);
                blit_native(frame, fix2, {288, 528, 168, 64}, 392, 268);
            } else {
                draw_text(font, frame, current_stage_meta().name, to_screen_x(184), to_screen_y(204), 32.0f, 0xFFE680);
            }
        }
    }

    void draw_hud(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        // Authentic PC layout: transparent top (no dark bar), SCORE + 10 digits top-left,
        // TIME + 5 digits top-right, Banana lives bottom-left, ENEMY + Energy gauges bottom-right.
        if (fix1.valid()) {
            const int score_w = edition == Edition::AfterBanana1 ? 116 : 96;
            blit_native(frame, fix1, {0, 0, score_w, 30}, 4, 4);
            draw_digits_fix1(frame, score, 10, edition == Edition::AfterBanana1 ? 118.0f : 104.0f, 4, false);
            if (edition == Edition::AfterBanana1) {
                blit_native(frame, fix1, {666, 64, 82, 32}, 452, 4);
                draw_digits_fix1(frame, stage_time_ms, 5, 532, 4, true);
            } else {
                blit_native(frame, fix1, {344, 0, 84, 30}, 442, 4);
                draw_digits_fix1(frame, stage_time_ms, 5, 526, 4, true);
            }
        } else {
            draw_text(font, frame, "SCORE " + std::to_string(score), to_screen_x(12), to_screen_y(8), 22.0f, 0xFFE680);
            draw_text(font, frame, "TIME " + std::to_string(stage_time_ms), to_screen_x(490), to_screen_y(8), 22.0f, 0x88FF99);
        }

        // Banana / character life icons & Shoot 2 partner portrait at bottom-left
        if (edition == Edition::AfterBanana2 && partner_hud.valid()) {
            const Dc1ShootRect p_rects[3] = {{0, 0, 96, 96}, {96, 0, 96, 96}, {192, 0, 128, 96}};
            const auto& pr = p_rects[std::clamp(selected_partner, 0, 2)];
            blit_native(frame, partner_hud, pr, 6, 384);
        }
        for (int i = 0; i < lives; ++i) {
            if (fix1.valid()) {
                const int icon_y = edition == Edition::AfterBanana1 ? 64 : 32;
                const int icon_x = (edition == Edition::AfterBanana2 ? selected_char * 32 : 0);
                const float lx = edition == Edition::AfterBanana2 ? float(104 + i * 32) : float(14 + i * 34);
                const float ly = edition == Edition::AfterBanana2 ? 406.0f : 424.0f;
                blit_native(frame, fix1, {icon_x, icon_y, 32, 32}, lx, ly);
            } else {
                fill_rect(frame, to_screen_x(float(14 + i * 28)), to_screen_y(428), 22, 22, 255, 224, 60);
            }
        }

        // Enemy HP bar at bottom-right (above power gauge)
        const int hp_x = to_screen_x(330), hp_y = to_screen_y(418), hp_w = to_screen_size(292), hp_h = to_screen_size(14);
        if (edition == Edition::AfterBanana1 && fix1.valid()) {
            blit_native(frame, fix1, {480, 610, 324, 34}, 314, 404);
            const int fill_w = (290 * boss_hp) / std::max(1, boss_max_hp);
            if (fill_w > 0) blit_native(frame, fix1, {480, 658, fill_w, 14}, 332, 421);
        } else {
            fill_rect(frame, hp_x, hp_y, hp_w, hp_h, 42, 16, 24, 215);
            const int fill_hp = (hp_w * boss_hp) / std::max(1, boss_max_hp);
            fill_rect(frame, hp_x, hp_y, fill_hp, hp_h, 255, 132, 48);
            stroke_rect(frame, hp_x, hp_y, hp_w, hp_h, 245, 245, 255, 2);
            draw_text(font, frame, "ENEMY", hp_x, hp_y - 22, 16.0f, 0xFF5A5A);
        }

        // Power / Energy gauge (Suit energy)
        if (edition == Edition::AfterBanana1 && fix1.valid()) {
            blit_native(frame, fix1, {0, 32, 248, 32}, 382, 442);
            const int pct = (power * 100) / std::max(1, max_power);
            const int blue_w = std::min(100, pct * 2);
            if (blue_w > 0) blit_native(frame, fix1, {520, 40, blue_w, 14}, 398, 454);
            if (pct > 50) {
                const int red_w = std::min(100, (pct - 50) * 2);
                blit_native(frame, fix1, {620, 32, red_w, 22}, 498, 446);
            }
        } else {
            const int pw_x = to_screen_x(104), pw_y = to_screen_y(448), pw_w = to_screen_size(240), pw_h = to_screen_size(18);
            fill_rect(frame, pw_x, pw_y, pw_w, pw_h, 24, 28, 48, 215);
            const int fill_pw = (pw_w * power) / std::max(1, max_power);
            const int gold_w = std::min(fill_pw, pw_w / 2);
            const int green_w = std::max(0, fill_pw - pw_w / 2);
            if (gold_w > 0) fill_rect(frame, pw_x, pw_y, gold_w, pw_h, 248, 188, 38);
            if (green_w > 0) fill_rect(frame, pw_x + pw_w / 2, pw_y, green_w, pw_h, 46, 232, 86);
            stroke_rect(frame, pw_x, pw_y, pw_w, pw_h, 210, 226, 255, 2);
        }
    }

    void draw_help_overlay(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 8, 12, 26, 210);
        const int card_x = 264, card_y = 104, card_w = 752, card_h = 528;
        fill_rect(frame, card_x, card_y, card_w, card_h, 22, 36, 118, 248);
        stroke_rect(frame, card_x, card_y, card_w, card_h, 180, 210, 255, 3);

        const bool is_id = (help_lang == Dc1HelpLang::Id);
        const std::string title = is_id
            ? (edition == Edition::AfterBanana1 ? "CARA MAIN: AFTER BANANA 1" : "CARA MAIN: AFTER BANANA 2")
            : (edition == Edition::AfterBanana1 ? "HOW TO PLAY: AFTER BANANA 1" : "HOW TO PLAY: AFTER BANANA 2");
        draw_text_centered(font, frame, title, kPlayX + kPlayW / 2, card_y + 28, 24.0f, 0xFFE66D);
        if (dc1_help_has_toggle(false)) {
            draw_panel_button(font, frame, kBtnHelpLang, dc1_help_toggle_label(help_lang), "", false, 36, 74, 138);
        }

        const int lx = card_x + 38;
        draw_text(font, frame, is_id ? "1. TUJUAN" : "1. GOAL", lx, card_y + 92, 20.0f, 0xFFE66D);
        draw_text(font, frame, is_id
            ? "Hindari proyektil musuh & kalahkan boss di setiap stage."
            : "Dodge enemy bullets and defeat each stage boss.", lx, card_y + 124, 18.0f, 0xFFFFFF);
        draw_text(font, frame, is_id
            ? "Ambil item untuk menaikkan level senjata & mengisi energi."
            : "Collect pickups to upgrade weapon level and restore energy.", lx, card_y + 154, 18.0f, 0x93C5FD);

        draw_text(font, frame, is_id ? "2. KONTROL SENTUH" : "2. TOUCH CONTROLS", lx, card_y + 206, 20.0f, 0xFFE66D);
        draw_text(font, frame, is_id
            ? "- Geser area tengah untuk menggerakkan karakter."
            : "- Drag anywhere on the playfield to move.", lx, card_y + 238, 18.0f, 0xFFFFFF);
        draw_text(font, frame, is_id
            ? "- Tahan FIRE untuk menembak manual."
            : "- Hold FIRE to shoot continuously.", lx, card_y + 268, 18.0f, 0xFFFFFF);
        draw_text(font, frame, is_id
            ? "- BOMB: serangan spesial saat stok tersedia / 100%."
            : "- BOMB: special attack when stock > 0 or gauge is 100%.", lx, card_y + 298, 18.0f, 0xFBBF24);
        draw_text(font, frame, is_id
            ? "- BANANA/ONIGIRI/CAT: aktifkan mode perisai (menyerap hit)."
            : "- BANANA/ONIGIRI/CAT: toggle guard suit (drains energy).", lx, card_y + 328, 18.0f, 0x7CFFB2);

        draw_text(font, frame, is_id
            ? "TIPS: Matikan mode perisai untuk kembali menembak cepat!"
            : "TIP: Turn the guard suit off to fire at full speed again!", lx, card_y + 388, 18.0f, 0x7CFFB2);

        draw_panel_button(font, frame, kBtnHelpClose, dc1_help_close_label(help_lang, help_from_pause),
                          "", false, 146, 56, 72);
    }

    void draw_overlay(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        if (help_open) {
            draw_help_overlay(font, frame);
            return;
        }
        if (phase == Phase::Paused) {
            fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 0, 0, 0, 170);
            const int cx = kPlayX + kPlayW / 2;
            draw_text_centered(font, frame, "PAUSED", cx, to_screen_y(84), 36.0f, 0xFFE680);
            const char* opts[4] = {"RESUME", dc1_help_pause_label(), "RETURN TO TITLE", "EXIT MINIGAME"};
            for (int i = 0; i < 4; ++i) {
                const ScreenRect r{to_screen_x(190), to_screen_y(float(148 + i * 70)), to_screen_size(260), to_screen_size(56)};
                draw_panel_button(font, frame, r, opts[i], "", i == 0, i == 1 ? 48 : 56, i == 1 ? 86 : 82, i == 1 ? 152 : 140);
            }
            return;
        }
        if (phase == Phase::StageClear) {
            if (result_bg.valid()) blit_native(frame, result_bg, {0, 0, result_bg.w, result_bg.h}, 0, 0);
            else fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 24, 48, 86);

            const int card_x = to_screen_x(64), card_y = to_screen_y(56);
            const int card_w = to_screen_size(512), card_h = to_screen_size(368);
            const int card_cx = card_x + card_w / 2;
            fill_rect(frame, card_x, card_y, card_w, card_h, 12, 18, 38, 220);
            stroke_rect(frame, card_x, card_y, card_w, card_h, 255, 224, 110, 3);

            const std::string hdr = "STAGE " + std::to_string(stage_index + 1) +
                                    " / " + std::to_string(stage_count()) + " CLEAR!";
            draw_text_centered(font, frame, hdr, card_cx, card_y + 24, 34.0f, 0xFFE680);
            fill_rect(frame, card_x + 32, card_y + 76, card_w - 64, 2, 110, 140, 200);

            const int base_score = std::max(0, score - last_stage_bonus - last_time_bonus - last_life_bonus);
            const int lx = card_x + 38;
            const int rx = card_x + card_w - 38;
            draw_text(font, frame, "Stage Score", lx, card_y + 100, 25.0f, 0xDCE8FF);
            draw_text_right(font, frame, format_score(base_score), rx, card_y + 100, 25.0f, 0xFFFFFF);

            draw_text(font, frame, "Clear Bonus", lx, card_y + 148, 25.0f, 0xDCE8FF);
            draw_text_right(font, frame, "+" + format_score(last_stage_bonus), rx, card_y + 148, 25.0f, 0xA8F0C6);

            draw_text(font, frame, "Time Bonus", lx, card_y + 196, 25.0f, 0xDCE8FF);
            draw_text_right(font, frame, "+" + format_score(last_time_bonus), rx, card_y + 196, 25.0f, 0xA8F0C6);

            draw_text(font, frame, "Lives Bonus (x" + std::to_string(lives) + ")", lx, card_y + 244, 25.0f, 0xDCE8FF);
            draw_text_right(font, frame, "+" + format_score(last_life_bonus), rx, card_y + 244, 25.0f, 0xA8F0C6);

            draw_text(font, frame, "Items Collected", lx, card_y + 292, 24.0f, 0xB8CBEF);
            draw_text_right(font, frame, std::to_string(items_collected), rx, card_y + 292, 24.0f, 0xFFE27A);

            fill_rect(frame, card_x + 32, card_y + 344, card_w - 64, 2, 255, 224, 110);
            draw_text(font, frame, "TOTAL SCORE", lx, card_y + 366, 30.0f, 0xFFE680);
            draw_text_right(font, frame, format_score(score), rx, card_y + 366, 30.0f, 0xFFFFFF);

            draw_text_centered(font, frame, "Tap anywhere for next stage", card_cx, card_y + card_h - 48, 22.0f, 0x9FD2FF);
            return;
        }
        if (phase == Phase::GameOver) {
            if (gameover_bg.valid()) {
                blit_native(frame, gameover_bg, {0, 0, gameover_bg.w, gameover_bg.h}, 0, 0);
                if (time_over && timeover_img.valid()) {
                    blit_native(frame, timeover_img, {0, 0, timeover_img.w, timeover_img.h},
                                float((kNativeW - timeover_img.w) / 2), 140);
                }
            } else {
                fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 52, 18, 28);
                draw_text_centered(font, frame, time_over ? "TIME OVER" : "GAME OVER",
                                   kPlayX + kPlayW / 2, to_screen_y(170), 40.0f, 0xFF8888);
            }
            const int bx = to_screen_x(92), by = to_screen_y(396);
            const int bw = to_screen_size(456), bh = to_screen_size(64);
            fill_rect(frame, bx, by, bw, bh, 12, 18, 36, 215);
            stroke_rect(frame, bx, by, bw, bh, 255, 130, 130, 2);
            const std::string status = std::string(time_over ? "TIME OVER" : "GAME OVER") +
                                       "  |  STAGE " + std::to_string(stage_index + 1);
            draw_text(font, frame, status, bx + 24, by + 12, 21.0f, 0xFFAEAE);
            draw_text(font, frame, "FINAL SCORE", bx + 24, by + 48, 25.0f, 0xFFE680);
            draw_text_right(font, frame, format_score(score), bx + bw - 24, by + 48, 26.0f, 0xFFFFFF);
            return;
        }
        if (phase == Phase::Victory) {
            if (ending_bg.valid()) blit_native(frame, ending_bg, {0, 0, ending_bg.w, ending_bg.h}, 0, 0);
            else fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 26, 62, 108);
            const int bx = to_screen_x(76), by = to_screen_y(324);
            const int bw = to_screen_size(488), bh = to_screen_size(124);
            fill_rect(frame, bx, by, bw, bh, 12, 20, 42, 220);
            stroke_rect(frame, bx, by, bw, bh, 255, 224, 110, 3);
            draw_text_centered(font, frame, "ALL STAGES CLEARED!", bx + bw / 2, by + 18, 32.0f, 0xFFE680);
            draw_text(font, frame, "FINAL SCORE", bx + 32, by + 76, 26.0f, 0xDCE8FF);
            draw_text_right(font, frame, format_score(score), bx + bw - 32, by + 76, 28.0f, 0xFFFFFF);
            draw_text_centered(font, frame, "Tap to return to title", bx + bw / 2, by + bh - 38, 20.0f, 0x9FD2FF);
            return;
        }
        if (phase == Phase::Ranking) {
            if (ranking_bg.valid()) blit_native(frame, ranking_bg, {0, 0, ranking_bg.w, ranking_bg.h}, 0, 0);
            else fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 24, 34, 68);

            const int card_x = to_screen_x(44), card_y = to_screen_y(44);
            const int card_w = to_screen_size(552), card_h = to_screen_size(396);
            const int card_cx = card_x + card_w / 2;
            fill_rect(frame, card_x, card_y, card_w, card_h, 12, 18, 38, 205);
            stroke_rect(frame, card_x, card_y, card_w, card_h, 255, 224, 110, 3);

            draw_text_centered(font, frame, "HIGH SCORE RANKING", card_cx, card_y + 20, 32.0f, 0xFFE680);
            fill_rect(frame, card_x + 28, card_y + 68, card_w - 56, 2, 110, 140, 200);

            const uint32_t rank_colors[5] = {0xFFD760, 0xE2ECFF, 0xF0B27A, 0x9FD2FF, 0x9FD2FF};
            for (size_t i = 0; i < rankings.size() && i < 5; ++i) {
                const auto& r = rankings[i];
                const int row_y = card_y + 84 + int(i) * 86;
                if (i % 2 == 0) fill_rect(frame, card_x + 24, row_y - 4, card_w - 48, 76, 26, 38, 70, 140);
                draw_text(font, frame, "#" + std::to_string(i + 1), card_x + 38, row_y + 20, 30.0f, rank_colors[i]);
                if (ranking_faces.valid()) {
                    const int fi = std::clamp(r.character, 0, 4);
                    blit_scaled(frame, ranking_faces, {0, fi * 72, 64, 72}, card_x + 104, row_y + 2, 58, 66);
                }
                const char* cname = kCharNames[std::clamp(r.character, 0, 2)];
                draw_text(font, frame, cname, card_x + 184, row_y + 12, 26.0f, 0xFFFFFF);
                draw_text(font, frame, "Stage " + std::to_string(r.stage), card_x + 184, row_y + 44, 18.0f, 0x9FBCE8);
                draw_text_right(font, frame, format_score(r.score), card_x + card_w - 38, row_y + 20, 30.0f, 0xA8F0C6);
            }
            draw_text_centered(font, frame, "Tap anywhere to return", card_cx, card_y + card_h - 40, 20.0f, 0x9FD2FF);
        }
    }

    void draw(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        if (!frame) return;
        frame->assign(size_t(kScreenW) * kScreenH * 4, 0);
        for (size_t i = 3; i < frame->size(); i += 4) (*frame)[i] = 255;

        draw_side_panels(font, *frame);
        if (help_open) {
            if (phase == Phase::Title) draw_title(font, *frame);
            else if (phase == Phase::CharSelect || phase == Phase::PartnerSelect) draw_select(font, *frame);
            else draw_playfield(font, *frame);
            draw_help_overlay(font, *frame);
            return;
        }
        if (phase == Phase::Title) { draw_title(font, *frame); return; }
        if (phase == Phase::CharSelect || phase == Phase::PartnerSelect) { draw_select(font, *frame); return; }
        if (phase == Phase::Playing || phase == Phase::StageIntro || phase == Phase::Paused) {
            draw_playfield(font, *frame);
            if (phase == Phase::Paused) draw_overlay(font, *frame);
            return;
        }
        draw_overlay(font, *frame);
    }
};

Dc1ShootMinigame::Dc1ShootMinigame() : impl_(std::make_unique<Impl>()) {}
Dc1ShootMinigame::~Dc1ShootMinigame() = default;

bool Dc1ShootMinigame::start(Edition edition, const std::string& root_dir,
                             const std::string& rank_file_path, uint32_t seed,
                             std::string* error) {
    (void)error;
    impl_ = std::make_unique<Impl>();
    impl_->edition = edition;
    impl_->root_dir = normalize_slashes(root_dir);
    impl_->rank_path = normalize_slashes(rank_file_path);
    impl_->rng = seed ? seed : 1u;
    impl_->load_rankings();
    if (!impl_->root_dir.empty()) {
        impl_->load_shared_assets();
    }
    impl_->enter_title();
    return true;
}

void Dc1ShootMinigame::update(uint32_t elapsed_ms) { impl_->update(elapsed_ms); }
void Dc1ShootMinigame::pointer(int action, int x, int y) { impl_->pointer(action, x, y); }
void Dc1ShootMinigame::key(Dc2dmMinigame::Key k) { impl_->key(k); }
void Dc1ShootMinigame::draw(const FontRenderer* font, std::vector<uint8_t>* frame) const { impl_->draw(font, frame); }

bool Dc1ShootMinigame::active() const { return impl_->phase != Phase::Finished; }
Dc1ShootMinigame::Edition Dc1ShootMinigame::edition() const { return impl_->edition; }
Dc1ShootMinigame::Phase Dc1ShootMinigame::phase() const { return impl_->phase; }
int Dc1ShootMinigame::stage_number() const { return impl_->stage_index + 1; }
int Dc1ShootMinigame::stage_count() const { return impl_->stage_count(); }
int Dc1ShootMinigame::score() const { return impl_->score; }
int Dc1ShootMinigame::lives() const { return impl_->lives; }
int Dc1ShootMinigame::power() const { return impl_->power; }
int Dc1ShootMinigame::max_power() const { return impl_->max_power; }
int Dc1ShootMinigame::weapon_level() const { return impl_->weapon_level; }
int Dc1ShootMinigame::boss_hp() const { return impl_->boss_hp; }
int Dc1ShootMinigame::boss_max_hp() const { return impl_->boss_max_hp; }
bool Dc1ShootMinigame::suit_active() const { return impl_->suit_mode; }
bool Dc1ShootMinigame::firing() const { return impl_->fire_held || impl_->manual_fire_burst_ms > 0; }
int Dc1ShootMinigame::selected_character() const { return impl_->selected_char; }
int Dc1ShootMinigame::selected_partner() const { return impl_->selected_partner; }
const std::vector<Dc1ShootMinigame::RankingEntry>& Dc1ShootMinigame::rankings() const { return impl_->rankings; }

bool Dc1ShootMinigame::take_bgm_request(std::string* path, bool* stop_only) {
    if (!impl_->bgm_pending) return false;
    impl_->bgm_pending = false;
    if (path) *path = impl_->bgm_path;
    if (stop_only) *stop_only = impl_->bgm_stop_only;
    return true;
}

std::string Dc1ShootMinigame::take_se_request() {
    if (impl_->se_queue.empty()) return {};
    std::string out = std::move(impl_->se_queue.front());
    impl_->se_queue.pop_front();
    return out;
}

} // namespace dc4scene
