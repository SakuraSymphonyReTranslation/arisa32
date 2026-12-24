#include "arisa32/dcsv_circus_party_minigame.h"

#include "arisa32/scene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace dc4scene {

namespace {

constexpr int kPlayX = 160; // Centered 4:3 (960x720) inside 1280x720
constexpr int kPlayW = 960;
constexpr int kPlayH = 720;
constexpr float kPi = 3.14159265f;

constexpr uint32_t kSaveMagic = 0x31504344u; // "DCP1"

struct Sprite {
    int w = 0;
    int h = 0;
    std::vector<uint8_t> rgba;
    bool valid() const { return w > 0 && h > 0 && !rgba.empty(); }
};

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    bool contains(int px, int py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};

uint16_t read_u16(const uint8_t* p) {
    return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
}

uint32_t read_u32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) |
           (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

// ---------------------------------------------------------------------------
// TCD2 archive & SPD8 image / PCM audio decoder
// ---------------------------------------------------------------------------
class Tcd2Archive {
public:
    struct Entry {
        uint32_t offset = 0;
        uint32_t size = 0;
    };

    bool open(const std::string& path, std::string* error) {
        entries_.clear();
        path_ = path;
        std::ifstream f(path, std::ios::binary);
        if (!f) {
            if (error) *error = "Failed to open DATA.TCD: " + path;
            return false;
        }
        uint8_t hdr[168] = {};
        f.read(reinterpret_cast<char*>(hdr), sizeof(hdr));
        if (!f || std::memcmp(hdr, "TCD2", 4) != 0) {
            if (error) *error = "Invalid TCD2 header: " + path;
            return false;
        }
        for (int s = 0; s < 5; ++s) {
            const uint8_t* sh = hdr + 8 + s * 32;
            const uint32_t fcnt = read_u32(sh + 4);
            const uint32_t dcnt = read_u32(sh + 8);
            const uint32_t name_off = read_u32(sh + 12);
            const uint32_t dlen = read_u32(sh + 16);
            const uint32_t flen = read_u32(sh + 20);
            if (fcnt == 0 || dcnt == 0 || dlen == 0 || flen == 0) continue;
            parse_slot(f, fcnt, dcnt, name_off, dlen, flen);
        }
        return !entries_.empty();
    }

    bool read_raw(const std::string& key, std::vector<uint8_t>* out) const {
        auto it = entries_.find(key);
        if (it == entries_.end() || it->second.size == 0) return false;
        std::ifstream f(path_, std::ios::binary);
        if (!f) return false;
        f.seekg(it->second.offset);
        out->resize(it->second.size);
        f.read(reinterpret_cast<char*>(out->data()), it->second.size);
        return bool(f);
    }

    bool decode_spd8(const std::string& name, Sprite* out, bool key_transparent = false) const {
        std::vector<uint8_t> raw;
        if (!read_raw("GD/" + name, &raw) || raw.size() < 20) return false;

        const uint32_t f4 = read_u32(raw.data() + 4);
        const uint32_t f8 = read_u32(raw.data() + 8);
        const uint32_t fC = read_u32(raw.data() + 12);
        const uint32_t f10 = read_u32(raw.data() + 16);

        const uint32_t df4 = f4 - ((f10 << 4) & 0xFFFFu);
        const uint32_t w = f8 - ((f10 & 0x4DFu) << 2);
        const uint32_t h = fC - ((f10 >> 2) & 0xF731u);
        const uint32_t bpp = df4 >> 16;
        if (w == 0 || h == 0 || w > 2048 || h > 2048 || (bpp != 24 && bpp != 32)) return false;

        const size_t bytes_per_px = bpp / 8;
        const size_t raw_sz = size_t(w) * size_t(h) * bytes_per_px;
        std::vector<uint8_t> dec(raw_sz, 0);
        lzss_decompress(raw.data() + 20, raw.size() - 20, dec.data(), raw_sz);

        // Top-left corner color is colorkey when key_transparent is enabled
        const uint8_t kb = dec[0];
        const uint8_t kg = dec[1];
        const uint8_t kr = dec[2];
        const bool key_is_magenta = (kr > 235 && kg < 20 && kb > 235);
        const bool key_is_black = (kr < 12 && kg < 12 && kb < 12);
        const bool key_is_green = (kr < 20 && kg > 235 && kb < 20);

        out->w = int(w);
        out->h = int(h);
        out->rgba.resize(size_t(w) * size_t(h) * 4);
        const size_t count = size_t(w) * size_t(h);
        for (size_t i = 0; i < count; ++i) {
            const uint8_t b = dec[i * bytes_per_px + 0];
            const uint8_t g = dec[i * bytes_per_px + 1];
            const uint8_t r = dec[i * bytes_per_px + 2];
            uint8_t a = (bytes_per_px == 4) ? dec[i * bytes_per_px + 3] : 255;
            if (key_transparent) {
                if ((key_is_black && r < 12 && g < 12 && b < 12) ||
                    (key_is_magenta && r > 235 && g < 20 && b > 235) ||
                    (key_is_green && r < 20 && g > 235 && b < 20) ||
                    (std::abs(int(r) - int(kr)) <= 6 && std::abs(int(g) - int(kg)) <= 6 &&
                     std::abs(int(b) - int(kb)) <= 6 && (key_is_black || key_is_magenta || key_is_green))) {
                    a = 0;
                }
            }
            out->rgba[i * 4 + 0] = r;
            out->rgba[i * 4 + 1] = g;
            out->rgba[i * 4 + 2] = b;
            out->rgba[i * 4 + 3] = a;
        }
        return true;
    }

    bool decode_se(const std::string& name, DcsvCircusPartyMinigame::PcmRequest* out,
                   bool loop, bool is_bgm) const {
        std::vector<uint8_t> raw;
        if (!read_raw("SE/" + name, &raw) || raw.size() <= 12) return false;
        const uint32_t pcm_bytes = read_u32(raw.data() + 0);
        const uint32_t rate = read_u32(raw.data() + 4);
        const uint16_t ch = read_u16(raw.data() + 8);
        const uint16_t bits = read_u16(raw.data() + 10);
        if (bits != 16 || ch == 0 || ch > 2 || rate < 8000 || rate > 96000) return false;
        const size_t avail = std::min<size_t>(pcm_bytes, raw.size() - 12);
        const size_t samples = avail / 2;
        if (samples == 0) return false;
        out->pcm.resize(samples);
        std::memcpy(out->pcm.data(), raw.data() + 12, samples * 2);
        out->rate = rate;
        out->channels = ch;
        out->loop = loop;
        out->is_bgm = is_bgm;
        return true;
    }

private:
    static void lzss_decompress(const uint8_t* src, size_t src_sz, uint8_t* dst, size_t dst_sz) {
        size_t si = 0, di = 0;
        while (di < dst_sz && si < src_sz) {
            uint8_t flags = src[si++];
            for (int bit = 0; bit < 8 && di < dst_sz && si < src_sz; ++bit) {
                if (flags & 1u) {
                    dst[di++] = src[si++];
                } else {
                    if (si + 1 >= src_sz) return;
                    const uint16_t pair = uint16_t(src[si]) | (uint16_t(src[si + 1]) << 8);
                    si += 2;
                    const size_t dist = pair >> 4;
                    const size_t len = (pair & 0xFu) + 3;
                    for (size_t k = 0; k < len && di < dst_sz; ++k) {
                        dst[di] = (dist > 0 && dist <= di) ? dst[di - dist] : 0;
                        ++di;
                    }
                }
                flags >>= 1;
            }
        }
    }

    bool parse_slot(std::ifstream& f, uint32_t fcnt, uint32_t dcnt,
                    uint32_t name_off, uint32_t dlen, uint32_t flen) {
        const size_t dbytes = size_t(dcnt) * size_t(dlen);
        std::vector<uint8_t> dbuf(dbytes);
        f.seekg(name_off);
        f.read(reinterpret_cast<char*>(dbuf.data()), dbytes);
        if (!f) return false;

        const uint8_t dkey = dbuf[dlen - 1];
        for (uint8_t& b : dbuf) b = uint8_t(b - dkey);
        std::string dir_name;
        for (size_t i = 0; i < dlen && dbuf[i] != 0; ++i) dir_name.push_back(char(dbuf[i]));

        const size_t fnames_off = size_t(name_off) + dbytes + size_t(dcnt) * 16;
        std::vector<uint8_t> fbuf(flen);
        f.seekg(fnames_off);
        f.read(reinterpret_cast<char*>(fbuf.data()), flen);
        if (!f) return false;

        const uint8_t fkey = fbuf[flen - 1];
        for (uint8_t& b : fbuf) b = uint8_t(b - fkey);

        std::vector<std::string> names;
        names.reserve(fcnt);
        std::string cur;
        for (uint8_t b : fbuf) {
            if (b == 0) {
                if (!cur.empty()) {
                    names.push_back(cur);
                    cur.clear();
                }
            } else {
                cur.push_back(char(b));
            }
        }
        if (names.size() < fcnt) return false;

        std::vector<uint8_t> obuf((fcnt + 1) * 4);
        f.read(reinterpret_cast<char*>(obuf.data()), obuf.size());
        if (!f) return false;

        for (uint32_t i = 0; i < fcnt; ++i) {
            const uint32_t o0 = read_u32(obuf.data() + i * 4);
            const uint32_t o1 = read_u32(obuf.data() + (i + 1) * 4);
            if (o1 >= o0) entries_[dir_name + "/" + names[i]] = Entry{o0, o1 - o0};
        }
        return true;
    }

    std::string path_;
    std::unordered_map<std::string, Entry> entries_;
};

// ---------------------------------------------------------------------------
// Drawing helpers
// ---------------------------------------------------------------------------
std::u16string to_u16(const std::string& s) {
    std::u16string out;
    out.reserve(s.size());
    for (unsigned char c : s) out.push_back(char16_t(c));
    return out;
}

std::string format_number(int value) {
    const bool neg = value < 0;
    std::string digits = std::to_string(neg ? -value : value);
    std::string out;
    int count = 0;
    for (int i = int(digits.size()) - 1; i >= 0; --i) {
        if (count > 0 && count % 3 == 0) out.push_back(',');
        out.push_back(digits[i]);
        ++count;
    }
    if (neg) out.push_back('-');
    std::reverse(out.begin(), out.end());
    return out;
}

void fill_rect(std::vector<uint8_t>* frame, int x, int y, int w, int h,
               uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (!frame || a == 0 || w <= 0 || h <= 0) return;
    const int x0 = std::max(0, x);
    const int y0 = std::max(0, y);
    const int x1 = std::min(kScreenW, x + w);
    const int y1 = std::min(kScreenH, y + h);
    for (int py = y0; py < y1; ++py) {
        uint8_t* row = frame->data() + size_t(py) * kScreenW * 4;
        for (int px = x0; px < x1; ++px) {
            uint8_t* p = row + size_t(px) * 4;
            if (a == 255) {
                p[0] = r; p[1] = g; p[2] = b; p[3] = 255;
            } else {
                const int inv = 255 - a;
                p[0] = uint8_t((r * a + p[0] * inv) / 255);
                p[1] = uint8_t((g * a + p[1] * inv) / 255);
                p[2] = uint8_t((b * a + p[2] * inv) / 255);
                p[3] = 255;
            }
        }
    }
}

void stroke_rect(std::vector<uint8_t>* frame, int x, int y, int w, int h, int t,
                 uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    fill_rect(frame, x, y, w, t, r, g, b, a);
    fill_rect(frame, x, y + h - t, w, t, r, g, b, a);
    fill_rect(frame, x, y + t, t, h - 2 * t, r, g, b, a);
    fill_rect(frame, x + w - t, y + t, t, h - 2 * t, r, g, b, a);
}

void fill_circle(std::vector<uint8_t>* frame, int cx, int cy, int rad,
                 uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (!frame || rad <= 0 || a == 0) return;
    const int x0 = std::max(0, cx - rad);
    const int y0 = std::max(0, cy - rad);
    const int x1 = std::min(kScreenW - 1, cx + rad);
    const int y1 = std::min(kScreenH - 1, cy + rad);
    const int r2 = rad * rad;
    for (int py = y0; py <= y1; ++py) {
        const int dy = py - cy;
        uint8_t* row = frame->data() + size_t(py) * kScreenW * 4;
        for (int px = x0; px <= x1; ++px) {
            const int dx = px - cx;
            if (dx * dx + dy * dy > r2) continue;
            uint8_t* p = row + size_t(px) * 4;
            const int inv = 255 - a;
            p[0] = uint8_t((r * a + p[0] * inv) / 255);
            p[1] = uint8_t((g * a + p[1] * inv) / 255);
            p[2] = uint8_t((b * a + p[2] * inv) / 255);
            p[3] = 255;
        }
    }
}

void draw_line(std::vector<uint8_t>* frame, int x0, int y0, int x1, int y1,
               int thick, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    const int steps = std::max(1, std::max(std::abs(x1 - x0), std::abs(y1 - y0)));
    const int half = std::max(1, thick / 2);
    for (int i = 0; i <= steps; ++i) {
        const int px = x0 + ((x1 - x0) * i) / steps;
        const int py = y0 + ((y1 - y0) * i) / steps;
        fill_rect(frame, px - half, py - half, thick, thick, r, g, b, a);
    }
}

void blit_sprite_scaled(std::vector<uint8_t>* frame, const Sprite& sp,
                        int dx, int dy, int dw, int dh, uint8_t alpha = 255,
                        bool flip_x = false) {
    if (!frame || !sp.valid() || dw <= 0 || dh <= 0 || alpha == 0) return;
    const int x0 = std::max(0, dx);
    const int y0 = std::max(0, dy);
    const int x1 = std::min(kScreenW, dx + dw);
    const int y1 = std::min(kScreenH, dy + dh);
    for (int py = y0; py < y1; ++py) {
        const int sy = std::min(sp.h - 1, ((py - dy) * sp.h) / dh);
        const uint8_t* srow = sp.rgba.data() + size_t(sy) * sp.w * 4;
        uint8_t* drow = frame->data() + size_t(py) * kScreenW * 4;
        for (int px = x0; px < x1; ++px) {
            int sx = std::min(sp.w - 1, ((px - dx) * sp.w) / dw);
            if (flip_x) sx = sp.w - 1 - sx;
            const uint8_t* s = srow + size_t(sx) * 4;
            const int a = (int(s[3]) * alpha) / 255;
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

void draw_text_centered(const FontRenderer* font, std::vector<uint8_t>* frame,
                        const std::string& text, int cx, int baseline,
                        float size, uint32_t rgb, uint32_t outline = 0x101828) {
    if (!font || !frame || text.empty()) return;
    const std::u16string u = to_u16(text);
    const int w = font->text_width(u, size, false, false, 0);
    font->rasterize_line(u, cx - w / 2, baseline, frame, kScreenW, kScreenH,
                         size, rgb, false, outline, false, 0);
}

void draw_button(const FontRenderer* font, std::vector<uint8_t>* frame,
                 const Rect& r, const std::string& label, bool active,
                 uint8_t bg_r, uint8_t bg_g, uint8_t bg_b, float font_sz = 20.0f) {
    const uint8_t ar = active ? uint8_t(std::min(255, bg_r + 36)) : bg_r;
    const uint8_t ag = active ? uint8_t(std::min(255, bg_g + 36)) : bg_g;
    const uint8_t ab = active ? uint8_t(std::min(255, bg_b + 36)) : bg_b;
    fill_rect(frame, r.x, r.y, r.w, r.h, ar, ag, ab, 232);
    stroke_rect(frame, r.x, r.y, r.w, r.h, 2,
                active ? 255 : 210, active ? 245 : 225, active ? 180 : 245, 255);
    draw_text_centered(font, frame, label, r.x + r.w / 2,
                       r.y + r.h / 2 + int(font_sz * 0.36f), font_sz, 0xFFFFFF);
}

int game_index(DcsvCircusPartyMinigame::Game g) {
    switch (g) {
    case DcsvCircusPartyMinigame::Game::JetCoaster: return 0;
    case DcsvCircusPartyMinigame::Game::ForestRun: return 1;
    case DcsvCircusPartyMinigame::Game::HorrorDoor: return 2;
    }
    return 0;
}

const char* game_title(DcsvCircusPartyMinigame::Game g) {
    switch (g) {
    case DcsvCircusPartyMinigame::Game::JetCoaster: return "CIRCUS COASTER";
    case DcsvCircusPartyMinigame::Game::ForestRun: return "FOREST FRUITS";
    case DcsvCircusPartyMinigame::Game::HorrorDoor: return "HAUNTED DOORS";
    }
    return "CIRCUS PARTY";
}

const char* game_subtitle(DcsvCircusPartyMinigame::Game g) {
    switch (g) {
    case DcsvCircusPartyMinigame::Game::JetCoaster: return "Track the coaster car & snap Kotori when she smiles!";
    case DcsvCircusPartyMinigame::Game::ForestRun: return "Shake trees & bushes to grab more fruits than Nemu!";
    case DcsvCircusPartyMinigame::Game::HorrorDoor: return "Count fast! Match the target number of Utamaru ghosts!";
    }
    return "";
}

int clear_target_score(DcsvCircusPartyMinigame::Game g) {
    switch (g) {
    case DcsvCircusPartyMinigame::Game::JetCoaster: return 1000;
    case DcsvCircusPartyMinigame::Game::ForestRun: return 600;
    case DcsvCircusPartyMinigame::Game::HorrorDoor: return 5; // 5 rounds cleared
    }
    return 1000;
}

} // namespace

struct DcsvCircusPartyMinigame::Impl {
    enum class Phase {
        Idle,
        Title,
        HowToPlay,
        Ready,
        Playing,
        Result,
    };

    Tcd2Archive tcd;
    bool tcd_loaded = false;
    std::string save_path;
    PersistentState persist;

    Game cur_game = Game::JetCoaster;
    Phase phase = Phase::Idle;
    bool paused = false;
    bool finished = false;
    bool cleared_run = false;

    uint32_t rng = 0xC12C05u;
    uint32_t phase_ms = 0;
    uint32_t total_ms = 0;
    int time_left_ms = 45000;
    int score = 0;
    int cpu_score = 0; // Rival Nemu score in Forest Fruits
    int combo = 0;
    int best_combo = 0;
    int hits = 0;
    int misses = 0;

    std::string popup_text;
    uint32_t popup_color = 0xFFE66D;
    int popup_ms = 0;

    // Input state
    bool pointer_down = false;
    bool btn_left = false;
    bool btn_right = false;
    bool btn_up = false;
    bool btn_down = false;
    bool btn_action = false;

    // Audio queue
    std::vector<PcmRequest> audio_queue;
    bool stop_bgm_pending = false;

    // Loaded sprites
    Sprite sp_title;
    Sprite sp_h2p[2];
    int h2p_page = 0;
    Sprite sp_bg[2];
    Sprite sp_frame_overlay;

    // Game 1 (/1 Jet Coaster) sprites
    std::array<Sprite, 12> jet_course;    // JET_COURSE000..330
    std::array<Sprite, 6> jet_kotori;     // JET_CHRA00_00..05 (smiling/posing)
    std::array<Sprite, 6> jet_junichi;    // JET_CHRE00_00..05 (blurry/facing away)
    std::array<Sprite, 6> jet_ride;       // JET_RIDE01_00..05 (coaster car)
    std::array<Sprite, 4> jet_hana;       // JET_HANAP01..04 (sparkle petals)
    Sprite sp_jet_joint;

    // Game 2 (/2 Forest Fruits) sprites
    std::array<Sprite, 5> ara_miharu;     // ARA_CHRA01..05 (player)
    std::array<Sprite, 5> ara_nemu;       // ARA_CHRB01..05 (rival CPU)
    std::array<Sprite, 2> ara_tree;       // ARA_TREE01..02
    std::array<Sprite, 2> ara_grass;      // ARA_GRASS01..02
    Sprite ara_lake;                      // ARA_LAKE01
    std::array<Sprite, 6> ara_fruits;     // ARA_FOODB03..08
    std::array<Sprite, 2> ara_jama;       // ARA_JAMA01..02 (trap/bug)

    // Game 3 (/3 Haunted Doors - Utamaru Counting!) sprites
    std::array<Sprite, 8> door_uta_a;     // DOOR_UTA01..08 (standing/dancing)
    std::array<Sprite, 8> door_uta_b;     // DOOR_UTAB01..08 (walking/peeking)
    std::array<Sprite, 8> door_uta_c;     // DOOR_UTAC01..08 (pop-out!)
    std::array<Sprite, 3> door_panels;    // DOOR_FLAME01..03

    // --- Game 1: Jet Coaster Rail Photo Shoot (/1) ---
    float jet_cam_x = 640.0f;
    float jet_cam_y = 360.0f;
    float jet_coaster_t = 0.0f;  // parametric position along rollercoaster loop
    float jet_car_x = 640.0f;
    float jet_car_y = 360.0f;
    float jet_car_speed = 0.55f;
    bool jet_kotori_posing = true;
    int jet_pose_timer_ms = 2000;
    bool jet_zoom = false;
    int jet_flash_ms = 0;
    int jet_cooldown_ms = 0;
    int jet_film_left = 12;
    int jet_sparkle_ms = 0;

    // --- Game 2: Forest Fruits vs Nemu (/2) ---
    struct ForestSpot {
        float x = 0, y = 0;
        int kind = 0; // 0=tree, 1=grass, 2=lake
        int fruit_idx = 0;
        bool has_item = false;
        bool is_trap = false;
        int respawn_ms = 0;
        int shake_ms = 0;
    };
    struct FallingFruit {
        float x = 0, y = 0, vx = 0, vy = 0;
        int fruit_idx = 0;
        int life_ms = 0;
        bool for_player = true;
    };
    float ara_x = 460.0f, ara_y = 430.0f;
    int ara_facing = 0;
    int ara_anim_ms = 0;
    int ara_stun_ms = 0;
    int ara_action_ms = 0;
    // Rival CPU (Nemu)
    float nemu_x = 820.0f, nemu_y = 430.0f;
    int nemu_facing = 1;
    int nemu_anim_ms = 0;
    int nemu_target_spot = -1;
    int nemu_action_cd_ms = 800;
    std::vector<ForestSpot> ara_spots;
    std::vector<FallingFruit> ara_drops;

    // --- Game 3: Haunted Doors — Utamaru Counting (/3) ---
    struct UtamaruGhost {
        float x = 0, y = 0;
        float vx = 0, vy = 0;
        int style = 0;     // 0=UTA, 1=UTAB, 2=UTAC
        int anim_offset = 0;
        int room_slot = 0;
        bool visible = true;
    };
    int door_round = 1;
    int door_clears = 0;
    int door_lives = 3;
    int door_actual_count = 5;
    int door_guess = 5;
    int door_round_ms = 0;
    int door_round_limit_ms = 8000;
    int door_reveal_ms = 0;
    bool door_last_ok = false;
    std::vector<UtamaruGhost> door_ghosts;

    // Touch button rects (top-left x<160, y<230 stays clear of Android pills!)
    Rect rc_pause{1136, 20, 124, 52};
    Rect rc_title_start{460, 560, 190, 58};
    Rect rc_title_h2p{670, 560, 190, 58};
    Rect rc_title_exit{1136, 20, 124, 52};
    Rect rc_h2p_next{540, 628, 200, 56};

    Rect rc_modal_primary{470, 412, 340, 58};
    Rect rc_modal_secondary{470, 486, 340, 58};

    // Left D-pad (below y=350, clear of top-left Android pills)
    Rect rc_pad_up{48, 360, 68, 68};
    Rect rc_pad_down{48, 504, 68, 68};
    Rect rc_pad_left{8, 432, 68, 68};
    Rect rc_pad_right{88, 432, 68, 68};
    // Right action buttons
    Rect rc_act_primary{1130, 468, 136, 112};
    Rect rc_act_secondary{1130, 342, 136, 102};

    // Game 3 bottom counter bar buttons (inside playfield bottom)
    Rect rc_door_minus{kPlayX + 180, 616, 120, 66};
    Rect rc_door_plus{kPlayX + 430, 616, 120, 66};
    Rect rc_door_enter{kPlayX + 600, 616, 210, 66};

    uint32_t next_rand() {
        rng = rng * 1664525u + 1013904223u;
        return rng;
    }

    int rand_range(int lo, int hi) {
        if (hi <= lo) return lo;
        return lo + int(next_rand() % uint32_t(hi - lo + 1));
    }

    void queue_se(const std::string& name, bool loop = false, bool is_bgm = false) {
        if (!tcd_loaded) return;
        PcmRequest req;
        if (tcd.decode_se(name, &req, loop, is_bgm)) {
            audio_queue.push_back(std::move(req));
        }
    }

    void show_popup(const std::string& text, uint32_t color, int ms = 900) {
        popup_text = text;
        popup_color = color;
        popup_ms = ms;
    }

    static std::string fmt2(const char* prefix, int n) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%s%02d", prefix, n);
        return std::string(buf);
    }

    void load_game_assets() {
        sp_title = {};
        sp_h2p[0] = {};
        sp_h2p[1] = {};
        sp_bg[0] = {};
        sp_bg[1] = {};
        sp_frame_overlay = {};
        if (!tcd_loaded) return;

        switch (cur_game) {
        case Game::JetCoaster:
            tcd.decode_spd8("TITLE01", &sp_title);
            tcd.decode_spd8("H2P01", &sp_h2p[0]);
            tcd.decode_spd8("JET_BG", &sp_bg[0]);
            tcd.decode_spd8("JET_BG2", &sp_bg[1]);
            tcd.decode_spd8("JET_FLAME", &sp_frame_overlay, true);
            tcd.decode_spd8("JET_JOINT", &sp_jet_joint, true);
            for (int i = 0; i < 12; ++i) {
                char nm[32];
                std::snprintf(nm, sizeof(nm), "JET_COURSE%03d", i * 30);
                tcd.decode_spd8(nm, &jet_course[i], true);
            }
            for (int i = 0; i < 6; ++i) {
                tcd.decode_spd8(fmt2("JET_CHRA00_", i), &jet_kotori[i], true);
                tcd.decode_spd8(fmt2("JET_CHRE00_", i), &jet_junichi[i], true);
                tcd.decode_spd8(fmt2("JET_RIDE01_", i), &jet_ride[i], true);
            }
            for (int i = 0; i < 4; ++i) {
                tcd.decode_spd8(fmt2("JET_HANAP", i + 1), &jet_hana[i], true);
            }
            break;

        case Game::ForestRun:
            tcd.decode_spd8("TITLE02", &sp_title);
            tcd.decode_spd8("H2P02", &sp_h2p[0]);
            tcd.decode_spd8("ARA_FLAME", &sp_bg[0]);
            tcd.decode_spd8("ARA_FLAME2", &sp_frame_overlay, true);
            for (int i = 0; i < 5; ++i) {
                tcd.decode_spd8(fmt2("ARA_CHRA", i + 1), &ara_miharu[i], true);
                tcd.decode_spd8(fmt2("ARA_CHRB", i + 1), &ara_nemu[i], true);
            }
            tcd.decode_spd8("ARA_TREE01", &ara_tree[0], true);
            tcd.decode_spd8("ARA_TREE02", &ara_tree[1], true);
            tcd.decode_spd8("ARA_GRASS01", &ara_grass[0], true);
            tcd.decode_spd8("ARA_GRASS02", &ara_grass[1], true);
            tcd.decode_spd8("ARA_LAKE01", &ara_lake, true);
            for (int i = 0; i < 6; ++i) {
                tcd.decode_spd8(fmt2("ARA_FOODB", i + 3), &ara_fruits[i], true);
            }
            tcd.decode_spd8("ARA_JAMA01", &ara_jama[0], true);
            tcd.decode_spd8("ARA_JAMA02", &ara_jama[1], true);
            break;

        case Game::HorrorDoor:
            tcd.decode_spd8("TITLE03", &sp_title);
            tcd.decode_spd8("H2P03", &sp_h2p[0]);
            tcd.decode_spd8("H2P04", &sp_h2p[1]);
            tcd.decode_spd8("DOOR_FLAME", &sp_bg[0]);
            tcd.decode_spd8("DOOR_FLAME01", &door_panels[0], true);
            tcd.decode_spd8("DOOR_FLAME02", &door_panels[1], true);
            tcd.decode_spd8("DOOR_FLAME03", &door_panels[2], true);
            for (int i = 0; i < 8; ++i) {
                tcd.decode_spd8(fmt2("DOOR_UTA", i + 1), &door_uta_a[i], true);
                tcd.decode_spd8(fmt2("DOOR_UTAB", i + 1), &door_uta_b[i], true);
                tcd.decode_spd8(fmt2("DOOR_UTAC", i + 1), &door_uta_c[i], true);
            }
            break;
        }
    }

    void begin_gameplay() {
        phase = Phase::Ready;
        phase_ms = 0;
        paused = false;
        score = 0;
        cpu_score = 0;
        combo = 0;
        best_combo = 0;
        hits = 0;
        misses = 0;
        popup_ms = 0;
        cleared_run = false;
        btn_left = btn_right = btn_up = btn_down = btn_action = false;

        switch (cur_game) {
        case Game::JetCoaster:
            time_left_ms = 45000;
            jet_cam_x = float(kPlayX + kPlayW / 2);
            jet_cam_y = float(kPlayH / 2);
            jet_coaster_t = 0.0f;
            jet_car_speed = 0.62f;
            jet_kotori_posing = true;
            jet_pose_timer_ms = 2200;
            jet_zoom = false;
            jet_flash_ms = 0;
            jet_cooldown_ms = 0;
            jet_film_left = 12;
            jet_sparkle_ms = 0;
            update_jet_car_pos();
            queue_se("0X_BGM_COURSE", true, true);
            queue_se("01_START_SPEED");
            break;

        case Game::ForestRun:
            time_left_ms = 45000;
            ara_x = float(kPlayX + 260);
            ara_y = 430.0f;
            ara_facing = 0;
            ara_stun_ms = 0;
            ara_action_ms = 0;
            nemu_x = float(kPlayX + kPlayW - 260);
            nemu_y = 430.0f;
            nemu_facing = 1;
            nemu_target_spot = -1;
            nemu_action_cd_ms = 900;
            ara_drops.clear();
            init_forest_spots();
            queue_se("0X_BGM_FOREST", true, true);
            break;

        case Game::HorrorDoor:
            time_left_ms = 60000;
            door_round = 1;
            door_clears = 0;
            door_lives = 3;
            door_reveal_ms = 0;
            setup_door_round();
            queue_se("0X_BGM_HORROR", true, true);
            break;
        }
        queue_se("0X_GAMESTART");
    }

    void finish_gameplay() {
        phase = Phase::Result;
        phase_ms = 0;
        paused = false;
        stop_bgm_pending = true;

        const int target = clear_target_score(cur_game);
        bool ok = false;
        if (cur_game == Game::HorrorDoor) {
            ok = (door_clears >= target);
        } else if (cur_game == Game::ForestRun) {
            ok = (score >= target && score >= cpu_score);
        } else {
            ok = (score >= target);
        }
        cleared_run = ok;

        const int idx = game_index(cur_game);
        if (ok) {
            persist.cleared[idx] = true;
            queue_se("17_GAMECLEAR");
        } else {
            queue_se("0X_GAMEOVER");
        }
        if (score > persist.high_score[idx]) {
            persist.high_score[idx] = score;
        }
        save_persistent_state(save_path, persist);
    }

    // -----------------------------------------------------------------------
    // Game 1 (/1): Jet Coaster Rail Photo Shoot
    // -----------------------------------------------------------------------
    void update_jet_car_pos() {
        // Figure-8 / looping amusement park coaster path inside the 960x720 viewport
        const float cx = float(kPlayX + kPlayW / 2);
        const float cy = 370.0f;
        jet_car_x = cx + std::sin(jet_coaster_t) * 340.0f;
        jet_car_y = cy + std::sin(jet_coaster_t * 2.0f) * 145.0f - std::cos(jet_coaster_t) * 55.0f;
    }

    void snap_jet_photo() {
        if (jet_cooldown_ms > 0 || jet_film_left <= 0) return;
        jet_cooldown_ms = 320;
        jet_flash_ms = 160;
        --jet_film_left;
        queue_se("06_SHOT_01");

        const float rx = jet_zoom ? 90.0f : 128.0f;
        const float ry = jet_zoom ? 76.0f : 108.0f;
        const float dx = std::fabs(jet_car_x - jet_cam_x);
        const float dy = std::fabs(jet_car_y - jet_cam_y);
        if (dx > rx || dy > ry) {
            combo = 0;
            ++misses;
            queue_se("08_MISS");
            show_popup("OUT OF FRAME!", 0xFF7B7B, 750);
        } else if (!jet_kotori_posing) {
            combo = 0;
            ++misses;
            score = std::max(0, score - 50);
            queue_se("0X_BAD");
            show_popup("NOT SMILING! -50", 0xFFB86C, 800);
        } else {
            ++hits;
            ++combo;
            best_combo = std::max(best_combo, combo);
            const float center_acc = 1.0f - std::clamp((dx / rx + dy / ry) * 0.5f, 0.0f, 1.0f);
            const int pts = int((jet_zoom ? 320 : 200) + center_acc * 160.0f) + std::min(combo - 1, 5) * 40;
            score += pts;
            jet_sparkle_ms = 700;
            queue_se("07_SUCCESS");
            show_popup((center_acc > 0.65f ? "PERFECT SMILE! +" : "NICE SHOT! +") + std::to_string(pts),
                       0x7CFFB2, 900);
        }

        if (jet_film_left <= 0) {
            finish_gameplay();
        }
    }

    void update_jet(uint32_t dt_ms) {
        const float dt = float(dt_ms) / 1000.0f;
        if (jet_flash_ms > 0) jet_flash_ms = std::max(0, jet_flash_ms - int(dt_ms));
        if (jet_cooldown_ms > 0) jet_cooldown_ms = std::max(0, jet_cooldown_ms - int(dt_ms));
        if (jet_sparkle_ms > 0) jet_sparkle_ms = std::max(0, jet_sparkle_ms - int(dt_ms));

        // Coaster speeds up gently over time
        const float elapsed_ratio = 1.0f - float(time_left_ms) / 45000.0f;
        jet_car_speed = 0.60f + elapsed_ratio * 0.48f;
        jet_coaster_t += jet_car_speed * dt;
        update_jet_car_pos();

        // Toggle Kotori smiling vs ducking/turning away
        jet_pose_timer_ms -= int(dt_ms);
        if (jet_pose_timer_ms <= 0) {
            jet_kotori_posing = !jet_kotori_posing;
            jet_pose_timer_ms = jet_kotori_posing ? rand_range(2200, 3400) : rand_range(950, 1550);
        }

        const float speed = jet_zoom ? 320.0f : 440.0f;
        if (btn_left) jet_cam_x -= speed * dt;
        if (btn_right) jet_cam_x += speed * dt;
        if (btn_up) jet_cam_y -= speed * dt;
        if (btn_down) jet_cam_y += speed * dt;
        jet_cam_x = std::clamp(jet_cam_x, float(kPlayX + 90), float(kPlayX + kPlayW - 90));
        jet_cam_y = std::clamp(jet_cam_y, 120.0f, float(kPlayH - 90));
    }

    // -----------------------------------------------------------------------
    // Game 2 (/2): Forest Fruits vs Nemu
    // -----------------------------------------------------------------------
    void init_forest_spots() {
        ara_spots.clear();
        const struct { float x; float y; int kind; } layout[] = {
            {290, 210, 0}, {500, 185, 0}, {740, 190, 0}, {970, 215, 0},
            {340, 405, 1}, {640, 375, 2}, {940, 415, 1},
            {310, 585, 1}, {590, 595, 0}, {890, 585, 1},
        };
        for (const auto& p : layout) {
            ForestSpot s;
            s.x = p.x;
            s.y = p.y;
            s.kind = p.kind;
            roll_forest_spot(&s);
            ara_spots.push_back(s);
        }
    }

    void roll_forest_spot(ForestSpot* s) {
        s->has_item = true;
        s->is_trap = (next_rand() % 5u) == 0;
        s->fruit_idx = int(next_rand() % 6u);
        s->respawn_ms = 0;
        s->shake_ms = 0;
    }

    void trigger_forest_search() {
        if (ara_stun_ms > 0) return;
        ara_action_ms = 240;
        int best = -1;
        float best_d = 128.0f;
        for (int i = 0; i < int(ara_spots.size()); ++i) {
            const float dx = ara_spots[i].x - ara_x;
            const float dy = ara_spots[i].y - ara_y;
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d < best_d) {
                best_d = d;
                best = i;
            }
        }
        if (best < 0) {
            queue_se("11_GRASS_ATTACK_01");
            return;
        }
        auto& sp = ara_spots[best];
        sp.shake_ms = 340;
        queue_se(sp.kind == 0 ? "10_WOOD_ATTACK_01" : (sp.kind == 2 ? "12_WATER" : "11_GRASS_ATTACK_01"));
        if (!sp.has_item) {
            show_popup("EMPTY...", 0xCBD5E1, 550);
            return;
        }
        sp.has_item = false;
        sp.respawn_ms = rand_range(2600, 4200);
        if (sp.is_trap) {
            combo = 0;
            ++misses;
            ara_stun_ms = 750;
            score = std::max(0, score - 80);
            queue_se("0X_JAM");
            show_popup("BUG TRAP! -80", 0xFF7B7B, 850);
            return;
        }
        ++hits;
        ++combo;
        best_combo = std::max(best_combo, combo);
        const int pts = 110 + (sp.fruit_idx % 3) * 35 + std::min(combo - 1, 5) * 25;
        score += pts;
        ara_drops.push_back({sp.x, sp.y - 44.0f, float(rand_range(-50, 50)), -130.0f, sp.fruit_idx, 560, true});
        queue_se("0X_FRUIT_GET");
        show_popup("FRUIT! +" + std::to_string(pts), 0xFFE66D, 800);
    }

    void update_forest(uint32_t dt_ms) {
        const float dt = float(dt_ms) / 1000.0f;
        if (ara_stun_ms > 0) ara_stun_ms = std::max(0, ara_stun_ms - int(dt_ms));
        if (ara_action_ms > 0) ara_action_ms = std::max(0, ara_action_ms - int(dt_ms));

        bool moved = false;
        if (ara_stun_ms == 0) {
            const float speed = 350.0f;
            if (btn_left) { ara_x -= speed * dt; ara_facing = 1; moved = true; }
            if (btn_right) { ara_x += speed * dt; ara_facing = 0; moved = true; }
            if (btn_up) { ara_y -= speed * dt; moved = true; }
            if (btn_down) { ara_y += speed * dt; moved = true; }
            ara_x = std::clamp(ara_x, float(kPlayX + 64), float(kPlayX + kPlayW - 64));
            ara_y = std::clamp(ara_y, 145.0f, float(kPlayH - 64));
        }
        if (moved) ara_anim_ms += int(dt_ms);

        // Rival Nemu AI gently roaming & harvesting fruits
        nemu_action_cd_ms = std::max(0, nemu_action_cd_ms - int(dt_ms));
        if (nemu_target_spot < 0 || nemu_target_spot >= int(ara_spots.size()) ||
            !ara_spots[nemu_target_spot].has_item) {
            nemu_target_spot = -1;
            float best_d = 1e9f;
            for (int i = 0; i < int(ara_spots.size()); ++i) {
                if (!ara_spots[i].has_item || ara_spots[i].is_trap) continue;
                const float d = std::hypot(ara_spots[i].x - nemu_x, ara_spots[i].y - nemu_y);
                if (d < best_d) { best_d = d; nemu_target_spot = i; }
            }
        }
        if (nemu_target_spot >= 0) {
            auto& sp = ara_spots[nemu_target_spot];
            const float dx = sp.x - nemu_x;
            const float dy = sp.y - nemu_y;
            const float dist = std::hypot(dx, dy);
            if (dist > 46.0f) {
                const float nspd = 175.0f;
                nemu_x += (dx / dist) * nspd * dt;
                nemu_y += (dy / dist) * nspd * dt;
                nemu_facing = (dx < 0) ? 1 : 0;
                nemu_anim_ms += int(dt_ms);
            } else if (nemu_action_cd_ms == 0) {
                sp.shake_ms = 280;
                sp.has_item = false;
                sp.respawn_ms = rand_range(2800, 4400);
                cpu_score += 95;
                ara_drops.push_back({sp.x, sp.y - 44.0f, float(rand_range(-40, 40)), -110.0f, sp.fruit_idx, 520, false});
                nemu_action_cd_ms = 1400;
                nemu_target_spot = -1;
            }
        }

        for (auto& sp : ara_spots) {
            if (sp.shake_ms > 0) sp.shake_ms = std::max(0, sp.shake_ms - int(dt_ms));
            if (!sp.has_item) {
                sp.respawn_ms -= int(dt_ms);
                if (sp.respawn_ms <= 0) roll_forest_spot(&sp);
            }
        }
        for (auto& d : ara_drops) {
            d.x += d.vx * dt;
            d.y += d.vy * dt;
            d.vy += 380.0f * dt;
            d.life_ms -= int(dt_ms);
        }
        ara_drops.erase(
            std::remove_if(ara_drops.begin(), ara_drops.end(), [](const FallingFruit& d) {
                return d.life_ms <= 0;
            }),
            ara_drops.end());
    }

    // -----------------------------------------------------------------------
    // Game 3 (/3): Haunted Doors — Utamaru Ghost Counting!
    // Matches the PC gameplay in dc1svminigame.mp4: animated Utamaru ghosts
    // pop out, walk, and dance around the haunted hall; player adjusts the
    // counter (- / +) and presses ENTER before the candle timer runs out!
    // -----------------------------------------------------------------------
    void setup_door_round() {
        door_ghosts.clear();
        const int min_g = std::min(3 + door_round / 2, 7);
        const int max_g = std::min(6 + door_round, 14);
        door_actual_count = rand_range(min_g, max_g);
        door_guess = std::clamp(door_actual_count + rand_range(-2, 2), 1, 20);
        door_round_ms = 0;
        door_round_limit_ms = std::max(5500, 10500 - (door_round - 1) * 450);
        door_reveal_ms = 0;

        for (int i = 0; i < door_actual_count; ++i) {
            UtamaruGhost g;
            g.style = int(next_rand() % 3u);
            g.anim_offset = int(next_rand() % 800u);
            g.room_slot = i % 3;
            g.x = float(kPlayX + 110 + rand_range(0, kPlayW - 220));
            g.y = float(190 + rand_range(0, 310));
            g.vx = float(rand_range(-85, 85));
            if (std::fabs(g.vx) < 28.0f) g.vx = (i % 2 == 0) ? 45.0f : -45.0f;
            g.vy = float(rand_range(-35, 35));
            g.visible = true;
            door_ghosts.push_back(g);
        }
    }

    void submit_door_answer() {
        if (door_reveal_ms > 0) return;
        door_reveal_ms = 1150;
        if (door_guess == door_actual_count) {
            door_last_ok = true;
            ++door_clears;
            ++hits;
            ++combo;
            best_combo = std::max(best_combo, combo);
            const int speed_bonus = std::max(0, (door_round_limit_ms - door_round_ms) / 25);
            const int pts = 300 + speed_bonus + (combo - 1) * 60;
            score += pts;
            queue_se("15_PIC_01");
            show_popup("EXACT COUNT (" + std::to_string(door_actual_count) + ")! +" + std::to_string(pts),
                       0x7CFFB2, 1050);
        } else {
            door_last_ok = false;
            combo = 0;
            ++misses;
            --door_lives;
            queue_se("16_DOWN_01");
            show_popup("WRONG! ACTUAL: " + std::to_string(door_actual_count), 0xFF6B6B, 1050);
        }
    }

    void update_door(uint32_t dt_ms) {
        const float dt = float(dt_ms) / 1000.0f;
        for (auto& g : door_ghosts) {
            g.x += g.vx * dt;
            g.y += g.vy * dt + std::sin(float(total_ms + g.anim_offset) * 0.005f) * 28.0f * dt;
            if (g.x < float(kPlayX + 72) || g.x > float(kPlayX + kPlayW - 72)) g.vx = -g.vx;
            if (g.y < 168.0f || g.y > 518.0f) g.vy = -g.vy;
            g.x = std::clamp(g.x, float(kPlayX + 72), float(kPlayX + kPlayW - 72));
            g.y = std::clamp(g.y, 168.0f, 518.0f);
        }

        if (door_reveal_ms > 0) {
            door_reveal_ms -= int(dt_ms);
            if (door_reveal_ms <= 0) {
                if (door_lives <= 0 || door_round >= 8) {
                    finish_gameplay();
                    return;
                }
                ++door_round;
                setup_door_round();
            }
            return;
        }
        door_round_ms += int(dt_ms);
        if (door_round_ms >= door_round_limit_ms) {
            submit_door_answer();
        }
    }

    // -----------------------------------------------------------------------
    // Pointer / Key routing
    // -----------------------------------------------------------------------
    void handle_pointer_down(int x, int y) {
        if (phase == Phase::Title) {
            if (rc_title_exit.contains(x, y)) {
                stop_bgm_pending = true;
                finished = true;
                phase = Phase::Idle;
                return;
            }
            if (rc_title_h2p.contains(x, y)) {
                phase = Phase::HowToPlay;
                h2p_page = 0;
                queue_se("14_GET");
                return;
            }
            if (rc_title_start.contains(x, y) || (x >= kPlayX && x < kPlayX + kPlayW && y > 160)) {
                begin_gameplay();
                return;
            }
            return;
        }

        if (phase == Phase::HowToPlay) {
            if (sp_h2p[1].valid() && h2p_page == 0) {
                h2p_page = 1;
                queue_se("14_GET");
            } else {
                phase = Phase::Title;
                queue_se("14_GET");
            }
            return;
        }

        if (phase == Phase::Result) {
            if (rc_modal_primary.contains(x, y)) {
                begin_gameplay();
                return;
            }
            if (rc_modal_secondary.contains(x, y)) {
                stop_bgm_pending = true;
                finished = true;
                phase = Phase::Idle;
                return;
            }
            return;
        }

        if (phase == Phase::Playing || phase == Phase::Ready) {
            if (paused) {
                if (rc_modal_primary.contains(x, y)) { paused = false; return; }
                if (rc_modal_secondary.contains(x, y)) {
                    stop_bgm_pending = true;
                    finished = true;
                    phase = Phase::Idle;
                    return;
                }
                return;
            }
            if (rc_pause.contains(x, y)) {
                paused = true;
                pointer_down = false;
                btn_left = btn_right = btn_up = btn_down = btn_action = false;
                return;
            }
            if (phase != Phase::Playing) return;

            if (cur_game == Game::HorrorDoor) {
                if (rc_door_minus.contains(x, y) || rc_pad_left.contains(x, y) || rc_pad_down.contains(x, y)) {
                    door_guess = std::max(0, door_guess - 1);
                    queue_se("14_GET");
                    return;
                }
                if (rc_door_plus.contains(x, y) || rc_pad_right.contains(x, y) || rc_pad_up.contains(x, y)) {
                    door_guess = std::min(25, door_guess + 1);
                    queue_se("14_GET");
                    return;
                }
                if (rc_door_enter.contains(x, y) || rc_act_primary.contains(x, y)) {
                    submit_door_answer();
                    return;
                }
                return;
            }

            if (rc_act_primary.contains(x, y)) {
                btn_action = true;
                if (cur_game == Game::JetCoaster) snap_jet_photo();
                else if (cur_game == Game::ForestRun) trigger_forest_search();
                return;
            }
            if (cur_game == Game::JetCoaster && rc_act_secondary.contains(x, y)) {
                jet_zoom = !jet_zoom;
                queue_se("14_GET");
                return;
            }
            if (update_dpad(x, y)) return;

            if (x >= kPlayX && x < kPlayX + kPlayW) {
                if (cur_game == Game::JetCoaster) {
                    jet_cam_x = std::clamp(float(x), float(kPlayX + 90), float(kPlayX + kPlayW - 90));
                    jet_cam_y = std::clamp(float(y), 120.0f, float(kPlayH - 90));
                    snap_jet_photo();
                } else if (cur_game == Game::ForestRun) {
                    const float dx = float(x) - ara_x;
                    const float dy = float(y) - ara_y;
                    if (dx * dx + dy * dy < 105.0f * 105.0f) {
                        trigger_forest_search();
                    } else {
                        btn_left = dx < -24.0f;
                        btn_right = dx > 24.0f;
                        btn_up = dy < -24.0f;
                        btn_down = dy > 24.0f;
                    }
                }
            }
        }
    }

    bool update_dpad(int x, int y) {
        if (x >= kPlayX) return false;
        btn_left = rc_pad_left.contains(x, y);
        btn_right = rc_pad_right.contains(x, y);
        btn_up = rc_pad_up.contains(x, y);
        btn_down = rc_pad_down.contains(x, y);
        return btn_left || btn_right || btn_up || btn_down;
    }

    // -----------------------------------------------------------------------
    // Drawing
    // -----------------------------------------------------------------------
    void draw_side_margins(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        fill_rect(frame, 0, 0, kPlayX, kScreenH, 16, 22, 36, 255);
        fill_rect(frame, kPlayX + kPlayW, 0, kScreenW - (kPlayX + kPlayW), kScreenH, 16, 22, 36, 255);
        stroke_rect(frame, kPlayX - 2, 0, kPlayW + 4, kScreenH, 2, 90, 120, 165, 255);

        if (phase != Phase::Playing && phase != Phase::Ready) return;

        draw_button(font, frame, rc_pause, "PAUSE", paused, 42, 62, 102, 18.0f);

        const int rx = kPlayX + kPlayW + 80;
        draw_text_centered(font, frame, "SCORE", rx, 114, 16.0f, 0x94A3B8);
        draw_text_centered(font, frame, format_number(score), rx, 142, 22.0f, 0xFFE66D);

        draw_text_centered(font, frame, "TIME", rx, 186, 16.0f, 0x94A3B8);
        const int secs = std::max(0, (time_left_ms + 999) / 1000);
        draw_text_centered(font, frame, std::to_string(secs) + "s", rx, 214, 23.0f,
                           secs <= 10 ? 0xFF7B7B : 0xFFFFFF);

        if (cur_game == Game::JetCoaster) {
            draw_text_centered(font, frame, "FILM LEFT", rx, 258, 15.0f, 0x94A3B8);
            draw_text_centered(font, frame, std::to_string(jet_film_left), rx, 286, 22.0f, 0x7CFFB2);
        } else if (cur_game == Game::ForestRun) {
            draw_text_centered(font, frame, "NEMU", rx, 258, 15.0f, 0xFFAECC);
            draw_text_centered(font, frame, format_number(cpu_score), rx, 286, 20.0f, 0xFFAECC);
        } else {
            draw_text_centered(font, frame, "CLEARED", rx, 258, 15.0f, 0x94A3B8);
            draw_text_centered(font, frame, std::to_string(door_clears) + " / 5", rx, 286, 21.0f, 0x7CFFB2);
        }

        // Left-side D-pad (clear of top-left Android pills y < 230)
        draw_button(font, frame, rc_pad_up, "^", btn_up, 44, 62, 92, 24.0f);
        draw_button(font, frame, rc_pad_down, "v", btn_down, 44, 62, 92, 24.0f);
        draw_button(font, frame, rc_pad_left, "<", btn_left, 44, 62, 92, 24.0f);
        draw_button(font, frame, rc_pad_right, ">", btn_right, 44, 62, 92, 24.0f);

        if (cur_game == Game::JetCoaster) {
            draw_button(font, frame, rc_act_secondary, jet_zoom ? "ZOOM ON" : "ZOOM",
                        jet_zoom, 52, 82, 130, 18.0f);
            draw_button(font, frame, rc_act_primary, "SNAP", btn_action, 196, 68, 92, 24.0f);
        } else if (cur_game == Game::ForestRun) {
            draw_button(font, frame, rc_act_primary, "SEARCH", btn_action, 56, 142, 78, 22.0f);
        } else {
            draw_button(font, frame, rc_act_primary, "ENTER", btn_action, 128, 66, 156, 22.0f);
        }
    }

    void draw_title(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        if (sp_title.valid()) {
            blit_sprite_scaled(frame, sp_title, kPlayX, 0, kPlayW, kPlayH);
        } else {
            fill_rect(frame, kPlayX, 0, kPlayW, kPlayH, 24, 34, 62, 255);
        }
        fill_rect(frame, kPlayX + 60, 520, kPlayW - 120, 168, 12, 18, 34, 215);
        stroke_rect(frame, kPlayX + 60, 520, kPlayW - 120, 168, 2, 255, 220, 120, 235);

        const int idx = game_index(cur_game);
        draw_text_centered(font, frame, game_title(cur_game), kScreenW / 2, 548, 22.0f, 0xFFE66D);
        draw_button(font, frame, rc_title_start, "START", false, 44, 138, 86, 22.0f);
        draw_button(font, frame, rc_title_h2p, "HOW TO PLAY", false, 52, 92, 158, 18.0f);
        draw_button(font, frame, rc_title_exit, "EXIT", false, 146, 52, 64, 18.0f);

        const std::string status = std::string(persist.cleared[idx] ? "CLEARED  |  " : "") +
                                   "BEST: " + format_number(persist.high_score[idx]);
        draw_text_centered(font, frame, status, kScreenW / 2, 660, 18.0f,
                           persist.cleared[idx] ? 0x7CFFB2 : 0xE2E8F0);
    }

    void draw_how_to_play(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        const Sprite& sp = (h2p_page == 1 && sp_h2p[1].valid()) ? sp_h2p[1] : sp_h2p[0];
        if (sp.valid()) blit_sprite_scaled(frame, sp, kPlayX, 0, kPlayW, kPlayH);
        else fill_rect(frame, kPlayX, 0, kPlayW, kPlayH, 22, 30, 52, 255);

        fill_rect(frame, kPlayX + 56, 544, kPlayW - 112, 152, 12, 18, 34, 222);
        stroke_rect(frame, kPlayX + 56, 544, kPlayW - 112, 152, 2, 140, 190, 255, 235);
        draw_text_centered(font, frame, game_subtitle(cur_game), kScreenW / 2, 588, 20.0f, 0xFFFFFF);
        const bool has_next = (h2p_page == 0 && sp_h2p[1].valid());
        draw_button(font, frame, rc_h2p_next, has_next ? "NEXT PAGE" : "BACK", false, 52, 98, 168, 20.0f);
    }

    void draw_jet_gameplay(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        if (sp_bg[0].valid()) blit_sprite_scaled(frame, sp_bg[0], kPlayX, 0, kPlayW, kPlayH);
        else fill_rect(frame, kPlayX, 0, kPlayW, kPlayH, 52, 128, 210, 255);

        // Draw rollercoaster track loop using real JET_COURSE* segments / rail curve
        const float cx = float(kPlayX + kPlayW / 2);
        const float cy = 370.0f;
        int prev_x = int(cx + std::sin(0.0f) * 340.0f);
        int prev_y = int(cy + std::sin(0.0f) * 145.0f - std::cos(0.0f) * 55.0f) + 46;
        for (int s = 1; s <= 48; ++s) {
            const float a = (2.0f * kPi * float(s)) / 48.0f;
            const int nx = int(cx + std::sin(a) * 340.0f);
            const int ny = int(cy + std::sin(a) * 145.0f - std::cos(a) * 55.0f) + 46;
            draw_line(frame, prev_x, prev_y, nx, ny, 7, 230, 240, 255, 210);
            draw_line(frame, prev_x, prev_y + 12, nx, ny + 12, 4, 140, 175, 215, 190);
            prev_x = nx;
            prev_y = ny;
        }

        // Animated coaster car + rider (Kotori smiling vs Junichi/turning away)
        const int anim_i = int((total_ms / 140) % 6);
        const bool moving_left = (std::cos(jet_coaster_t) < 0.0f);
        const int car_sz = jet_zoom ? 172 : 138;
        const Sprite& ride_sp = jet_ride[anim_i];
        if (ride_sp.valid()) {
            blit_sprite_scaled(frame, ride_sp, int(jet_car_x) - car_sz / 2, int(jet_car_y) - car_sz / 2 + 24,
                               car_sz, car_sz, 255, moving_left);
        }
        const Sprite& rider_sp = jet_kotori_posing ? jet_kotori[anim_i] : jet_junichi[anim_i];
        const int rsz = jet_zoom ? 156 : 124;
        if (rider_sp.valid()) {
            blit_sprite_scaled(frame, rider_sp, int(jet_car_x) - rsz / 2, int(jet_car_y) - rsz / 2 - 14,
                               rsz, rsz, 255, moving_left);
        } else {
            fill_circle(frame, int(jet_car_x), int(jet_car_y), 40,
                        jet_kotori_posing ? 90 : 210, jet_kotori_posing ? 220 : 120, 140, 255);
        }

        // Pose indicator badge above coaster
        draw_text_centered(font, frame, jet_kotori_posing ? "SMILE!" : "...",
                           int(jet_car_x), int(jet_car_y) - rsz / 2 - 18, 20.0f,
                           jet_kotori_posing ? 0x7CFFB2 : 0xCBD5E1);

        // Sparkle burst on good photo
        if (jet_sparkle_ms > 0) {
            const Sprite& hsp = jet_hana[(total_ms / 80) % 4];
            if (hsp.valid()) {
                blit_sprite_scaled(frame, hsp, int(jet_cam_x) - 64, int(jet_cam_y) - 64, 128, 128, 220);
            }
        }

        // Camera viewfinder reticle
        const int fw = jet_zoom ? 180 : 256;
        const int fh = jet_zoom ? 152 : 216;
        const int fx = int(jet_cam_x) - fw / 2;
        const int fy = int(jet_cam_y) - fh / 2;
        stroke_rect(frame, fx, fy, fw, fh, 3, 255, 240, 120, 240);
        fill_rect(frame, int(jet_cam_x) - 14, int(jet_cam_y) - 1, 28, 3, 255, 90, 90, 220);
        fill_rect(frame, int(jet_cam_x) - 1, int(jet_cam_y) - 14, 3, 28, 255, 90, 90, 220);

        if (jet_flash_ms > 0) {
            const uint8_t fa = uint8_t(std::min(210, (jet_flash_ms * 210) / 160));
            fill_rect(frame, kPlayX, 0, kPlayW, kPlayH, 255, 255, 255, fa);
        }
    }

    void draw_forest_gameplay(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        fill_rect(frame, kPlayX, 0, kPlayW, kPlayH, 46, 114, 58, 255);
        if (sp_bg[0].valid()) blit_sprite_scaled(frame, sp_bg[0], kPlayX, 0, kPlayW, kPlayH, 165);
        fill_rect(frame, kPlayX + 36, 98, kPlayW - 72, kPlayH - 124, 62, 136, 70, 125);

        for (const auto& sp : ara_spots) {
            const int shake = (sp.shake_ms > 0) ? ((sp.shake_ms / 40) % 2 == 0 ? -7 : 7) : 0;
            const Sprite& base_sp = (sp.kind == 0) ? ara_tree[0] : (sp.kind == 2 ? ara_lake : ara_grass[0]);
            if (base_sp.valid()) {
                blit_sprite_scaled(frame, base_sp, int(sp.x) - 58 + shake, int(sp.y) - 58, 116, 116);
            } else {
                fill_circle(frame, int(sp.x) + shake, int(sp.y), 44, 32, 92, 44, 255);
            }
            if (sp.has_item) {
                const Sprite& isp = sp.is_trap ? ara_jama[(total_ms / 180) % 2] : ara_fruits[sp.fruit_idx % 6];
                if (isp.valid()) {
                    blit_sprite_scaled(frame, isp, int(sp.x) - 24 + shake, int(sp.y) - 68, 48, 48);
                } else {
                    fill_circle(frame, int(sp.x) + shake, int(sp.y) - 42, 14,
                                sp.is_trap ? 220 : 255, sp.is_trap ? 60 : 210, 60, 255);
                }
            }
        }

        // Falling harvested fruits
        for (const auto& d : ara_drops) {
            const Sprite& fsp = ara_fruits[d.fruit_idx % 6];
            if (fsp.valid()) blit_sprite_scaled(frame, fsp, int(d.x) - 20, int(d.y) - 20, 40, 40);
        }

        // Rival Nemu (ARA_CHRB01..05)
        const Sprite& nsp = ara_nemu[(nemu_anim_ms / 140) % 5];
        if (nsp.valid()) {
            blit_sprite_scaled(frame, nsp, int(nemu_x) - 48, int(nemu_y) - 56, 96, 96, 255, nemu_facing == 1);
        } else {
            fill_circle(frame, int(nemu_x), int(nemu_y), 28, 255, 140, 180, 255);
        }
        draw_text_centered(font, frame, "NEMU", int(nemu_x), int(nemu_y) - 60, 15.0f, 0xFFAECC);

        // Player Miharu (ARA_CHRA01..05)
        const Sprite& psp = ara_miharu[(ara_anim_ms / 130) % 5];
        if (psp.valid()) {
            blit_sprite_scaled(frame, psp, int(ara_x) - 48, int(ara_y) - 56, 96, 96,
                               ara_stun_ms > 0 ? 150 : 255, ara_facing == 1);
        } else {
            fill_circle(frame, int(ara_x), int(ara_y), 30, 255, 220, 120, 255);
        }
        draw_text_centered(font, frame, "YOU", int(ara_x), int(ara_y) - 60, 15.0f, 0x7CFFB2);
        if (ara_action_ms > 0) {
            stroke_rect(frame, int(ara_x) - 64, int(ara_y) - 64, 128, 128, 3, 255, 240, 120, 200);
        }
        if (ara_stun_ms > 0) {
            draw_text_centered(font, frame, "STUNNED!", int(ara_x), int(ara_y) - 82, 18.0f, 0xFF7B7B);
        }
    }

    void draw_door_gameplay(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        fill_rect(frame, kPlayX, 0, kPlayW, kPlayH, 22, 16, 34, 255);
        if (sp_bg[0].valid()) blit_sprite_scaled(frame, sp_bg[0], kPlayX, 0, kPlayW, kPlayH, 185);

        // Top HUD bar inside playfield
        fill_rect(frame, kPlayX + 44, 18, kPlayW - 88, 92, 14, 10, 26, 226);
        stroke_rect(frame, kPlayX + 44, 18, kPlayW - 88, 92, 2, 186, 130, 255, 240);
        draw_text_centered(font, frame,
                           "ROUND " + std::to_string(door_round) + " / 8   |   LIVES: " + std::to_string(door_lives),
                           kScreenW / 2, 54, 21.0f, 0xFFE66D);
        draw_text_centered(font, frame, "HOW MANY UTAMARU GHOSTS ARE IN THE ROOM?",
                           kScreenW / 2, 92, 19.0f, 0xE2E8F0);

        // Round timer bar
        const float ratio = 1.0f - std::clamp(float(door_round_ms) / float(door_round_limit_ms), 0.0f, 1.0f);
        fill_rect(frame, kPlayX + 80, 122, kPlayW - 160, 14, 42, 34, 62, 255);
        fill_rect(frame, kPlayX + 80, 122, int((kPlayW - 160) * ratio), 14,
                  ratio < 0.3f ? 240 : 120, ratio < 0.3f ? 80 : 220, 150, 255);

        // Haunted hall doors backdrop
        for (int i = 0; i < 3; ++i) {
            const Rect dr{kPlayX + 66 + i * 292, 152, 244, 388};
            fill_rect(frame, dr.x, dr.y, dr.w, dr.h, 36, 26, 56, 170);
            if (door_panels[i].valid()) {
                blit_sprite_scaled(frame, door_panels[i], dr.x + 8, dr.y + 8, dr.w - 16, dr.h - 16, 165);
            }
            stroke_rect(frame, dr.x, dr.y, dr.w, dr.h, 2, 130, 108, 178, 195);
        }

        // Animated Utamaru ghosts (DOOR_UTA01..08, DOOR_UTAB01..08, DOOR_UTAC01..08)
        for (const auto& g : door_ghosts) {
            const int fi = int(((total_ms + g.anim_offset) / 130) % 8);
            const Sprite& gsp = (g.style == 0) ? door_uta_a[fi] : (g.style == 1 ? door_uta_b[fi] : door_uta_c[fi]);
            if (gsp.valid()) {
                blit_sprite_scaled(frame, gsp, int(g.x) - 52, int(g.y) - 52, 104, 104, 255, g.vx < 0);
            } else {
                fill_circle(frame, int(g.x), int(g.y), 28, 255, 224, 120, 255);
            }
        }

        // Bottom answer counter panel (- [N] + [ENTER])
        fill_rect(frame, kPlayX + 96, 598, kPlayW - 192, 100, 14, 12, 28, 232);
        stroke_rect(frame, kPlayX + 96, 598, kPlayW - 192, 100, 2, 255, 220, 120, 235);
        draw_button(font, frame, rc_door_minus, "- 1", false, 146, 56, 74, 24.0f);
        draw_text_centered(font, frame, std::to_string(door_guess), kPlayX + 365, 662, 38.0f, 0xFFE66D);
        draw_button(font, frame, rc_door_plus, "+ 1", false, 52, 134, 86, 24.0f);
        draw_button(font, frame, rc_door_enter, "ENTER", false, 118, 68, 168, 24.0f);
    }

    void draw_overlay_modal(const FontRenderer* font, std::vector<uint8_t>* frame,
                            const std::string& title, uint32_t title_color,
                            const std::string& line1, const std::string& line2,
                            const std::string& primary_btn, const std::string& secondary_btn) const {
        fill_rect(frame, 0, 0, kScreenW, kScreenH, 8, 12, 22, 175);
        const Rect card{360, 150, 560, 424};
        fill_rect(frame, card.x, card.y, card.w, card.h, 20, 28, 48, 248);
        stroke_rect(frame, card.x, card.y, card.w, card.h, 3, 255, 220, 130, 255);

        draw_text_centered(font, frame, title, kScreenW / 2, 224, 34.0f, title_color);
        draw_text_centered(font, frame, line1, kScreenW / 2, 294, 21.0f, 0xFFFFFF);
        draw_text_centered(font, frame, line2, kScreenW / 2, 340, 19.0f, 0xCBD5E1);

        draw_button(font, frame, rc_modal_primary, primary_btn, false, 44, 136, 86, 22.0f);
        draw_button(font, frame, rc_modal_secondary, secondary_btn, false, 146, 54, 68, 22.0f);
    }
};

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------
DcsvCircusPartyMinigame::DcsvCircusPartyMinigame() : impl_(std::make_unique<Impl>()) {}
DcsvCircusPartyMinigame::~DcsvCircusPartyMinigame() = default;

bool DcsvCircusPartyMinigame::start(Game game, const std::string& tcd_path,
                                    const std::string& save_path, uint32_t seed,
                                    std::string* error) {
    impl_->cur_game = game;
    impl_->save_path = save_path;
    impl_->rng = seed ? seed : 0xC12C05u;
    impl_->persist = load_persistent_state(save_path);
    impl_->audio_queue.clear();
    impl_->stop_bgm_pending = false;
    impl_->finished = false;
    impl_->cleared_run = false;
    impl_->paused = false;

    std::string tcd_err;
    impl_->tcd_loaded = !tcd_path.empty() && impl_->tcd.open(tcd_path, &tcd_err);
    if (!impl_->tcd_loaded && error) *error = tcd_err;
    impl_->load_game_assets();

    impl_->phase = Impl::Phase::Title;
    impl_->phase_ms = 0;
    return true;
}

void DcsvCircusPartyMinigame::update(uint32_t elapsed_ms) {
    if (!active() || impl_->paused) return;
    const uint32_t dt = std::min<uint32_t>(elapsed_ms, 50u);
    impl_->total_ms += dt;
    impl_->phase_ms += dt;

    if (impl_->popup_ms > 0) {
        impl_->popup_ms = std::max(0, impl_->popup_ms - int(dt));
    }

    if (impl_->phase == Impl::Phase::Ready) {
        if (impl_->phase_ms >= 1100) {
            impl_->phase = Impl::Phase::Playing;
            impl_->phase_ms = 0;
        }
        return;
    }
    if (impl_->phase != Impl::Phase::Playing) return;

    impl_->time_left_ms -= int(dt);
    if (impl_->time_left_ms <= 0) {
        impl_->time_left_ms = 0;
        impl_->finish_gameplay();
        return;
    }

    switch (impl_->cur_game) {
    case Game::JetCoaster: impl_->update_jet(dt); break;
    case Game::ForestRun:  impl_->update_forest(dt); break;
    case Game::HorrorDoor: impl_->update_door(dt); break;
    }
}

void DcsvCircusPartyMinigame::pointer(int action, int x, int y) {
    if (!active()) return;
    if (action == 0) {
        impl_->pointer_down = true;
        impl_->handle_pointer_down(x, y);
        return;
    }
    if (action == 1) {
        if (!impl_->pointer_down || impl_->paused || impl_->phase != Impl::Phase::Playing) return;
        impl_->update_dpad(x, y);
        return;
    }
    if (action == 2) {
        impl_->pointer_down = false;
        impl_->btn_left = impl_->btn_right = impl_->btn_up = impl_->btn_down = false;
        impl_->btn_action = false;
    }
}

void DcsvCircusPartyMinigame::key(Dc2dmMinigame::Key key) {
    if (!active()) return;
    using K = Dc2dmMinigame::Key;

    if (key == K::Cancel) {
        if (impl_->phase == Impl::Phase::Title || impl_->phase == Impl::Phase::Result) {
            impl_->stop_bgm_pending = true;
            impl_->finished = true;
            impl_->phase = Impl::Phase::Idle;
        } else if (impl_->phase == Impl::Phase::HowToPlay) {
            impl_->phase = Impl::Phase::Title;
        } else {
            impl_->paused = !impl_->paused;
        }
        return;
    }

    if (impl_->paused) {
        if (key == K::Accept) impl_->paused = false;
        return;
    }
    if (impl_->phase == Impl::Phase::Title && key == K::Accept) { impl_->begin_gameplay(); return; }
    if (impl_->phase == Impl::Phase::HowToPlay && key == K::Accept) { impl_->phase = Impl::Phase::Title; return; }
    if (impl_->phase == Impl::Phase::Result && key == K::Accept) { impl_->begin_gameplay(); return; }
    if (impl_->phase != Impl::Phase::Playing) return;

    if (impl_->cur_game == Game::HorrorDoor) {
        if (key == K::Left || key == K::Down) impl_->door_guess = std::max(0, impl_->door_guess - 1);
        else if (key == K::Right || key == K::Up) impl_->door_guess = std::min(25, impl_->door_guess + 1);
        else if (key == K::Accept) impl_->submit_door_answer();
        return;
    }

    if (key == K::Left) {
        if (impl_->cur_game == Game::JetCoaster) impl_->jet_cam_x -= 40.0f;
        else { impl_->ara_x -= 36.0f; impl_->ara_facing = 1; }
    } else if (key == K::Right) {
        if (impl_->cur_game == Game::JetCoaster) impl_->jet_cam_x += 40.0f;
        else { impl_->ara_x += 36.0f; impl_->ara_facing = 0; }
    } else if (key == K::Up) {
        if (impl_->cur_game == Game::JetCoaster) impl_->jet_cam_y -= 40.0f;
        else impl_->ara_y -= 36.0f;
    } else if (key == K::Down) {
        if (impl_->cur_game == Game::JetCoaster) impl_->jet_cam_y += 40.0f;
        else impl_->ara_y += 36.0f;
    } else if (key == K::Accept) {
        if (impl_->cur_game == Game::JetCoaster) impl_->snap_jet_photo();
        else if (impl_->cur_game == Game::ForestRun) impl_->trigger_forest_search();
    }
}

void DcsvCircusPartyMinigame::draw(const FontRenderer* font, std::vector<uint8_t>* frame) const {
    if (!frame || frame->size() < size_t(kScreenW) * kScreenH * 4) return;
    impl_->draw_side_margins(font, frame);

    if (impl_->phase == Impl::Phase::Title) { impl_->draw_title(font, frame); return; }
    if (impl_->phase == Impl::Phase::HowToPlay) { impl_->draw_how_to_play(font, frame); return; }

    switch (impl_->cur_game) {
    case Game::JetCoaster: impl_->draw_jet_gameplay(font, frame); break;
    case Game::ForestRun:  impl_->draw_forest_gameplay(font, frame); break;
    case Game::HorrorDoor: impl_->draw_door_gameplay(font, frame); break;
    }

    if (impl_->phase == Impl::Phase::Ready) {
        fill_rect(frame, kPlayX + 220, 290, kPlayW - 440, 124, 14, 20, 38, 228);
        stroke_rect(frame, kPlayX + 220, 290, kPlayW - 440, 124, 3, 255, 220, 120, 255);
        draw_text_centered(font, frame, (impl_->phase_ms < 750) ? "READY..." : "GO!",
                           kScreenW / 2, 368, 42.0f, 0xFFE66D);
    }

    if (impl_->popup_ms > 0 && !impl_->popup_text.empty()) {
        draw_text_centered(font, frame, impl_->popup_text, kScreenW / 2, 168, 26.0f, impl_->popup_color);
    }

    if (impl_->paused) {
        impl_->draw_overlay_modal(
            font, frame, "PAUSED", 0xFFE66D,
            game_title(impl_->cur_game),
            "SCORE: " + format_number(impl_->score),
            "RESUME", "EXIT MINIGAME");
    } else if (impl_->phase == Impl::Phase::Result) {
        const int idx = game_index(impl_->cur_game);
        const std::string sub = (impl_->cur_game == Game::ForestRun)
            ? ("YOU: " + format_number(impl_->score) + "   |   NEMU: " + format_number(impl_->cpu_score))
            : ("HITS: " + std::to_string(impl_->hits) + "   |   MAX COMBO: " + std::to_string(impl_->best_combo));
        impl_->draw_overlay_modal(
            font, frame,
            impl_->cleared_run ? "STAGE CLEAR!" : "TIME UP!",
            impl_->cleared_run ? 0x7CFFB2 : 0xFF9E7D,
            "SCORE: " + format_number(impl_->score) + "   |   BEST: " + format_number(impl_->persist.high_score[idx]),
            sub, "PLAY AGAIN", "EXIT TO STORY");
    }
}

bool DcsvCircusPartyMinigame::active() const { return impl_->phase != Impl::Phase::Idle && !impl_->finished; }
bool DcsvCircusPartyMinigame::finished() const { return impl_->finished; }
bool DcsvCircusPartyMinigame::cleared_this_run() const { return impl_->cleared_run; }
DcsvCircusPartyMinigame::Game DcsvCircusPartyMinigame::game() const { return impl_->cur_game; }
int DcsvCircusPartyMinigame::score() const { return impl_->score; }
int DcsvCircusPartyMinigame::time_remaining_ms() const { return impl_->time_left_ms; }
bool DcsvCircusPartyMinigame::paused() const { return impl_->paused; }
bool DcsvCircusPartyMinigame::in_gameplay() const { return impl_->phase == Impl::Phase::Playing; }
const DcsvCircusPartyMinigame::PersistentState& DcsvCircusPartyMinigame::persistent_state() const {
    return impl_->persist;
}

bool DcsvCircusPartyMinigame::take_audio_request(PcmRequest* out) {
    if (!out || impl_->audio_queue.empty()) return false;
    *out = std::move(impl_->audio_queue.front());
    impl_->audio_queue.erase(impl_->audio_queue.begin());
    return true;
}

bool DcsvCircusPartyMinigame::take_stop_bgm_request() {
    if (!impl_->stop_bgm_pending) return false;
    impl_->stop_bgm_pending = false;
    return true;
}

DcsvCircusPartyMinigame::PersistentState
DcsvCircusPartyMinigame::load_persistent_state(const std::string& save_path) {
    PersistentState st;
    if (save_path.empty()) return st;
    std::ifstream f(save_path, std::ios::binary);
    if (!f) return st;
    uint8_t buf[24] = {};
    f.read(reinterpret_cast<char*>(buf), sizeof(buf));
    if (!f || read_u32(buf) != kSaveMagic) return st;
    const uint32_t mask = read_u32(buf + 4);
    for (int i = 0; i < 3; ++i) {
        st.cleared[i] = ((mask >> i) & 1u) != 0;
        st.high_score[i] = int(read_u32(buf + 8 + i * 4));
    }
    return st;
}

void DcsvCircusPartyMinigame::save_persistent_state(const std::string& save_path,
                                                    const PersistentState& state) {
    if (save_path.empty()) return;
    std::ofstream f(save_path, std::ios::binary | std::ios::trunc);
    if (!f) return;
    uint32_t mask = 0;
    for (int i = 0; i < 3; ++i) {
        if (state.cleared[i]) mask |= (1u << i);
    }
    uint32_t words[6] = {
        kSaveMagic,
        mask,
        uint32_t(std::max(0, state.high_score[0])),
        uint32_t(std::max(0, state.high_score[1])),
        uint32_t(std::max(0, state.high_score[2])),
        0u,
    };
    f.write(reinterpret_cast<const char*>(words), sizeof(words));
}

} // namespace dc4scene
