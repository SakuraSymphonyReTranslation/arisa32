#include "arisa32/dc1_shoot_minigame.h"
#include "arisa32/crx.h"
#include "arisa32/dc1_minigame_help.h"
#include "arisa32/resource.h"
#include "arisa32/scene.h"
#include "arisa32/voice.h"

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
constexpr int kMaxRanking = 25;
constexpr int kRankingVisibleRows = 5;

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
constexpr Dc1ShootRect kTamaBlossoms[4] = {
    {0, 24, 24, 24}, {24, 24, 24, 24}, {48, 24, 24, 24}, {72, 24, 24, 24}
};
constexpr Dc1ShootRect kTamaNotes[3] = {
    {0, 48, 28, 24}, {32, 48, 28, 24}, {64, 48, 28, 24}
};
constexpr Dc1ShootRect kTamaOden[4] = {
    {96, 0, 48, 48}, {144, 0, 48, 48}, {192, 0, 48, 48}, {240, 0, 48, 48}
};
constexpr Dc1ShootRect kTamaLetter[4] = {
    {96, 48, 48, 48}, {144, 48, 48, 48}, {192, 48, 48, 48}, {240, 48, 48, 48}
};
constexpr Dc1ShootRect kTamaCan = {288, 0, 48, 48};
constexpr Dc1ShootRect kTamaLaser = {0, 308, 637, 82};
constexpr Dc1ShootRect kFix1Sakura[4] = {
    {120, 96, 32, 32}, {152, 96, 32, 32}, {184, 96, 32, 32}, {216, 96, 32, 32}
};
constexpr Dc1ShootRect kFix1Sakura2[4] = {
    {120, 32, 32, 32}, {152, 32, 32, 32}, {184, 32, 32, 32}, {216, 32, 32, 32}
};
constexpr Dc1ShootRect kFix1Impact2[2] = {
    {440, 32, 94, 96}, {536, 32, 80, 96}
};
constexpr Dc1ShootRect kFix1BombSpark2[2] = {
    {528, 520, 96, 80}, {528, 600, 96, 80}
};
constexpr Dc1ShootRect kFix1BombIcon2[2] = {
    {640, 520, 88, 72}, {640, 600, 88, 72}
};
constexpr Dc1ShootRect kFix1PartnerRing2 = {736, 520, 96, 88};
constexpr Dc1ShootRect kFix1BombFill2 = {744, 616, 88, 130};
constexpr Dc1ShootRect kFix1BombFrame2 = {840, 520, 112, 188};
constexpr Dc1ShootRect kFix1BossHpFrame2 = {0, 676, 520, 18};
constexpr Dc1ShootRect kFix1BossHpFill2 = {0, 696, 512, 10};
constexpr Dc1ShootRect kFix1PowerFill2 = {0, 706, 256, 20};
constexpr Dc1ShootRect kFix1PowerFrame2 = {0, 728, 268, 36};
constexpr Dc1ShootRect kFix2WarnMain = {0, 336, 452, 162};
constexpr Dc1ShootRect kFix2Ab2Header = {0, 32, 352, 76};
constexpr Dc1ShootRect kFix2Ab2Suffix = {176, 132, 176, 46};
constexpr Dc1ShootRect kFix2Ab2WeakHdr = {352, 0, 96, 20};
constexpr Dc1ShootRect kMiharuEatFrames[2] = {
    {0, 64, 64, 64}, {64, 64, 64, 64}
};
constexpr Dc1ShootRect kMiharuSuitRect = {0, 320, 74, 80};
constexpr Dc1ShootRect kUtamaruFrames[2] = {
    {0, 128, 64, 64}, {64, 128, 64, 64}
};

// Explosion rects in mg/fix1.CRX (Shoot 1 vs Shoot 2 row offsets).
constexpr Dc1ShootRect kSmallExp1[5] = {
    {384, 96, 64, 64}, {448, 96, 64, 64}, {512, 96, 64, 64},
    {576, 96, 64, 64}, {640, 96, 64, 64}
};
constexpr Dc1ShootRect kSmallExp2[5] = {
    {128, 96, 64, 64}, {192, 96, 64, 64}, {256, 96, 64, 64},
    {320, 96, 64, 64}, {384, 96, 64, 64}
};
constexpr Dc1ShootRect kCommonPetals[4] = {
    {0, 0, 16, 16}, {16, 0, 16, 16}, {32, 0, 16, 16}, {48, 0, 16, 16}
};
constexpr Dc1ShootRect kCommonBlossoms[4] = {
    {0, 16, 24, 24}, {24, 16, 24, 24}, {48, 16, 24, 24}, {72, 16, 24, 24}
};
constexpr Dc1ShootRect kCommonOrb = {94, 0, 18, 18};
constexpr Dc1ShootRect kCommonNotes[3] = {
    {0, 44, 28, 32}, {32, 44, 28, 32}, {64, 44, 28, 32}
};
constexpr Dc1ShootRect kCommonBlueBeam[2] = {
    {0, 308, 637, 82}, {0, 394, 637, 82}
};
constexpr Dc1ShootRect kCommonMegaBeam[2] = {
    {0, 486, 636, 228}, {0, 732, 636, 228}
};
constexpr Dc1ShootRect kCommonLightning = {638, 0, 66, 480};
constexpr Dc1ShootRect kBigExp[5] = {
    {0, 160, 192, 192}, {192, 160, 192, 192}, {384, 160, 192, 192},
    {576, 160, 192, 192}, {768, 160, 192, 192}
};
constexpr Dc1ShootRect kSpRings[3] = {
    {0, 512, 160, 160}, {160, 512, 160, 160}, {320, 512, 160, 160}
};

struct DifficultySpec {
    const char* name_jp;
    const char* name_en;
    const char* name_id;
    const char* desc_jp;
    const char* desc_en;
    const char* desc_id;
    const char* badge_jp;
    const char* badge_en;
    const char* badge_id;
    uint8_t badge_r;
    uint8_t badge_g;
    uint8_t badge_b;
    float player_dmg_mul;
    float enemy_hp_mul;
    float enemy_spd_mul;
    float rank_weight;
    int lives;
    bool infinite_lives;
    bool reset_to_stage1;
};

constexpr std::array<DifficultySpec, 5> kDifficultySpecs = {{
    {"ベリーイージー", "VERY EASY", "SANGAT MUDAH (VERY EASY)",
     "攻撃力 x1.50  |  敵 x0.75  |  残機 無限（ゲームオーバーなし）",
     "Player DMG x1.50  |  Enemy x0.75  |  Infinite Lives",
     "DMG x1.50  |  Musuh x0.75  |  Nyawa Tak Terbatas",
     "ベリーイージー", "VERY EASY", "SANGAT MUDAH",
     15, 118, 110,
     1.50f, 0.75f, 0.80f, 0.50f, 3, true, false},
    {"イージー", "EASY", "MUDAH (EASY)",
     "攻撃力 x1.50  |  敵 x0.75  |  残機 4",
     "Player DMG x1.50  |  Enemy x0.75  |  4 Lives",
     "DMG x1.50  |  Musuh x0.75  |  4 Nyawa",
     "イージー", "EASY", "MUDAH",
     4, 120, 87,
     1.50f, 0.75f, 0.80f, 0.80f, 4, false, false},
    {"ノーマル（PC標準）", "NORMAL (PC)", "NORMAL (PC)",
     "攻撃力 x1.00  |  敵 x1.00  |  残機 3",
     "Player DMG x1.00  |  Enemy x1.00  |  3 Lives",
     "DMG x1.00  |  Musuh x1.00  |  3 Nyawa",
     "ノーマル (PC)", "NORMAL (PC)", "NORMAL (PC)",
     29, 78, 216,
     1.00f, 1.00f, 1.00f, 1.00f, 3, false, false},
    {"ハード", "HARD", "SULIT (HARD)",
     "攻撃力 x0.80  |  敵 x1.35  |  残機 2",
     "Player DMG x0.80  |  Enemy x1.35  |  2 Lives",
     "DMG x0.80  |  Musuh x1.35  |  2 Nyawa",
     "ハード", "HARD", "SULIT",
     194, 65, 12,
     0.80f, 1.35f, 1.25f, 1.35f, 2, false, false},
    {"ベリーハード", "VERY HARD", "SANGAT SULIT (VERY HARD)",
     "攻撃力 x0.80  |  敵 x1.35  |  残機 2（全滅でステージ1へ）",
     "Player DMG x0.80  |  Enemy x1.35  |  2 Lives (Reset to Stage 1)",
     "DMG x0.80  |  Musuh x1.35  |  2 Nyawa (Reset ke Stage 1)",
     "ベリーハード", "VERY HARD", "SANGAT SULIT",
     185, 28, 28,
     0.80f, 1.35f, 1.25f, 1.65f, 2, false, true},
}};

constexpr int kMaxNameLen = 12;
constexpr int kKbRows = 5;
constexpr int kKbCols = 10;
constexpr int kKbTabCount = 4;

// 5x10 key tables for Raw JP (Hiragana / Katakana / Kanji / Romaji+Alnum) & EN/ID (Upper / Lower).
constexpr const char* kKbHiragana[kKbRows][kKbCols] = {
    {"あ","い","う","え","お","か","き","く","け","こ"},
    {"さ","し","す","せ","そ","た","ち","つ","て","と"},
    {"な","に","ぬ","ね","の","は","ひ","ふ","へ","ほ"},
    {"ま","み","む","め","も","や","ゆ","よ","ら","り"},
    {"る","れ","ろ","わ","を","ん","ー","゛","゜","小"},
};
constexpr const char* kKbKatakana[kKbRows][kKbCols] = {
    {"ア","イ","ウ","エ","オ","カ","キ","ク","ケ","コ"},
    {"サ","シ","ス","セ","ソ","タ","チ","ツ","テ","ト"},
    {"ナ","ニ","ヌ","ネ","ノ","ハ","ヒ","フ","ヘ","ホ"},
    {"マ","ミ","ム","メ","モ","ヤ","ユ","ヨ","ラ","リ"},
    {"ル","レ","ロ","ワ","ヲ","ン","ー","゛","゜","小"},
};
constexpr const char* kKbKanji[kKbRows][kKbCols] = {
    {"美","春","音","夢","眞","子","萌","初","島","桜"},
    {"夏","秋","冬","花","雪","月","星","空","風","光"},
    {"愛","心","希","望","虹","海","雲","雷","炎","氷"},
    {"王","神","龍","剣","魂","覇","極","真","天","零"},
    {"一","二","三","四","五","七","八","九","★","♪"},
};
constexpr const char* kKbAlphaUpper[kKbRows][kKbCols] = {
    {"1","2","3","4","5","6","7","8","9","0"},
    {"Q","W","E","R","T","Y","U","I","O","P"},
    {"A","S","D","F","G","H","J","K","L","-"},
    {"Z","X","C","V","B","N","M","_",".","!"},
    {"abc","?","/","+","*","(",")","~","★","♪"},
};
constexpr const char* kKbAlphaLower[kKbRows][kKbCols] = {
    {"1","2","3","4","5","6","7","8","9","0"},
    {"q","w","e","r","t","y","u","i","o","p"},
    {"a","s","d","f","g","h","j","k","l","-"},
    {"z","x","c","v","b","n","m","_",".","!"},
    {"ABC","?","/","+","*","(",")","~","★","♪"},
};

ScreenRect name_tab_rect(int idx, int count) {
    const int n = std::max(1, count);
    const int total_w = 814;
    const int gap = 8;
    const int w = (total_w - gap * (n - 1)) / n;
    return ScreenRect{230 + idx * (w + gap), 182, w, 38};
}

ScreenRect name_key_rect(int row, int col) {
    return ScreenRect{230 + col * 82, 230 + row * 54, 76, 48};
}

ScreenRect name_action_rect(int idx) {
    static constexpr int kX[4] = {230, 424, 618, 812};
    static constexpr int kW[4] = {186, 186, 186, 232};
    const int i = std::clamp(idx, 0, 3);
    return ScreenRect{kX[i], 512, kW[i], 58};
}

ScreenRect ranking_row_rect(int idx) {
    return ScreenRect{220, 126 + idx * 96, 840, 88};
}

size_t utf8_seq_len(const std::string& s, size_t pos) {
    if (pos >= s.size()) return 0;
    const unsigned char b0 = static_cast<unsigned char>(s[pos]);
    if (b0 < 0x80) return 1;
    size_t len = 0;
    if (b0 >= 0xC2 && b0 <= 0xDF) len = 2;
    else if (b0 >= 0xE0 && b0 <= 0xEF) len = 3;
    else if (b0 >= 0xF0 && b0 <= 0xF4) len = 4;
    else return 0;
    if (pos + len > s.size()) return 0;
    for (size_t i = 1; i < len; ++i) {
        if ((static_cast<unsigned char>(s[pos + i]) & 0xC0) != 0x80) return 0;
    }
    return len;
}

int utf8_char_count(const std::string& s) {
    int count = 0;
    for (size_t i = 0; i < s.size();) {
        const size_t len = utf8_seq_len(s, i);
        i += (len > 0) ? len : 1;
        ++count;
    }
    return count;
}

void utf8_pop_back(std::string* s) {
    if (!s || s->empty()) return;
    size_t i = s->size() - 1;
    while (i > 0 && (static_cast<unsigned char>((*s)[i]) & 0xC0) == 0x80) --i;
    s->erase(i);
}

bool apply_kana_modifier(std::string* draft, int mod) {
    if (!draft || draft->empty()) return false;
    size_t pos = draft->size() - 1;
    while (pos > 0 && (static_cast<unsigned char>((*draft)[pos]) & 0xC0) == 0x80) --pos;
    const std::string last = draft->substr(pos);

    struct KanaPair { const char* a; const char* b; };
    static constexpr KanaPair kDakuten[] = {
        {"か","が"},{"き","ぎ"},{"く","ぐ"},{"け","げ"},{"こ","ご"},
        {"さ","ざ"},{"し","じ"},{"す","ず"},{"せ","ぜ"},{"そ","ぞ"},
        {"た","だ"},{"ち","ぢ"},{"つ","づ"},{"て","で"},{"と","ど"},
        {"は","ば"},{"ひ","び"},{"ふ","ぶ"},{"へ","べ"},{"ほ","ぼ"},{"う","ゔ"},
        {"カ","ガ"},{"キ","ギ"},{"ク","グ"},{"ケ","ゲ"},{"コ","ゴ"},
        {"サ","ザ"},{"シ","ジ"},{"ス","ズ"},{"セ","ゼ"},{"ソ","ゾ"},
        {"タ","ダ"},{"チ","ヂ"},{"ツ","ヅ"},{"テ","デ"},{"ト","ド"},
        {"ハ","バ"},{"ヒ","ビ"},{"フ","ブ"},{"ヘ","ベ"},{"ホ","ボ"},{"ウ","ヴ"},
    };
    static constexpr KanaPair kHandakuten[] = {
        {"は","ぱ"},{"ひ","ぴ"},{"ふ","ぷ"},{"へ","ぺ"},{"ほ","ぽ"},
        {"ば","ぱ"},{"び","ぴ"},{"ぶ","ぷ"},{"べ","ぺ"},{"ぼ","ぽ"},
        {"ハ","パ"},{"ヒ","ピ"},{"フ","プ"},{"ヘ","ペ"},{"ホ","ポ"},
        {"バ","パ"},{"ビ","ピ"},{"ブ","プ"},{"ベ","ペ"},{"ボ","ポ"},
    };
    static constexpr KanaPair kSmallKana[] = {
        {"あ","ぁ"},{"い","ぃ"},{"う","ぅ"},{"え","ぇ"},{"お","ぉ"},
        {"つ","っ"},{"や","ゃ"},{"ゆ","ゅ"},{"よ","ょ"},{"わ","ゎ"},
        {"ア","ァ"},{"イ","ィ"},{"ウ","ゥ"},{"エ","ェ"},{"オ","ォ"},
        {"ツ","ッ"},{"ヤ","ャ"},{"ユ","ュ"},{"ヨ","ョ"},{"ワ","ヮ"},
    };

    const KanaPair* tbl = kDakuten;
    size_t count = std::size(kDakuten);
    if (mod == 1) { tbl = kHandakuten; count = std::size(kHandakuten); }
    else if (mod == 2) { tbl = kSmallKana; count = std::size(kSmallKana); }

    for (size_t i = 0; i < count; ++i) {
        if (last == tbl[i].a) { draft->replace(pos, std::string::npos, tbl[i].b); return true; }
        if (last == tbl[i].b) { draft->replace(pos, std::string::npos, tbl[i].a); return true; }
    }
    return false;
}

std::string sanitize_player_name(const std::string& raw, const std::string& fallback = "MIHARU") {
    std::string out;
    out.reserve(raw.size());
    int chars = 0;
    bool prev_space = true;
    for (size_t i = 0; i < raw.size() && chars < kMaxNameLen;) {
        const size_t len = utf8_seq_len(raw, i);
        if (len == 0) { ++i; continue; }
        if (len == 1) {
            const unsigned char c = static_cast<unsigned char>(raw[i]);
            ++i;
            if (c < 0x20 || c > 0x7E) continue;
            if (c == ' ') {
                if (prev_space || chars + 1 >= kMaxNameLen) continue;
                out.push_back(' ');
                prev_space = true;
                ++chars;
                continue;
            }
            out.push_back(char(c));
            prev_space = false;
            ++chars;
            continue;
        }
        out.append(raw, i, len);
        i += len;
        prev_space = false;
        ++chars;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out.empty() ? fallback : out;
}

int64_t ranking_priority_for(int score, int difficulty) {
    const int d = std::clamp(difficulty, 0, int(kDifficultySpecs.size()) - 1);
    const double weighted = double(std::max(0, score)) * double(kDifficultySpecs[size_t(d)].rank_weight);
    return int64_t(std::llround(weighted));
}

bool ranking_entry_better(const Dc1ShootMinigame::RankingEntry& a,
                          const Dc1ShootMinigame::RankingEntry& b) {
    const int64_t pa = ranking_priority_for(a.score, a.difficulty);
    const int64_t pb = ranking_priority_for(b.score, b.difficulty);
    if (pa != pb) return pa > pb;
    if (a.difficulty != b.difficulty) return a.difficulty > b.difficulty;
    if (a.score != b.score) return a.score > b.score;
    return a.stage > b.stage;
}

struct StageMeta {
    const char* name;
    int hp;
    int pattern;
    float hp_mul;
    float spd_mul;
    int prop_file_idx; // -1 if none; e.g. stage1/03 book, stage4/06 fist, stage5/04 branch
    int body_pose_count;
};

// Authentic DCWS dcshoot.exe baseline: 2500 HP base with logical stage escalation multipliers.
constexpr std::array<StageMeta, 5> kShoot1Stages = {{
    {"Stage 1 - Nemu Asakura",   2500, 0, 1.00f, 1.00f, 3, 3},
    {"Stage 2 - Moe Mizukoshi",  2500, 1, 1.08f, 1.06f, -1, 5},
    {"Stage 3 - Kotori Shirakawa",2500, 2, 1.16f, 1.12f, -1, 4},
    {"Stage 4 - Mako Mizukoshi", 2500, 3, 1.25f, 1.18f, 6, 6},
    {"Stage 5 - Sakura Yoshino", 2500, 4, 1.35f, 1.25f, 4, 4},
}};

struct Ab2StageExtras {
    const char* name_jp;
    const char* name_en;
    const char* name_id;
    const char* voice_prefix; // e.g. "be_n"
    Dc1ShootRect fix2_name;
    Dc1ShootRect fix2_weakpoint;
    int select_col_pair; // 0 (x=0/200) or 1 (x=400/600) in mg/stage/select/select.CRX
    int select_row;      // 0..6 (y = row * 150)
    int next_up;         // 0-based next stage_index on UP route (-1 if final stage)
    int next_down;       // 0-based next stage_index on DOWN route (-1 if final stage)
};

// Exact 32x32 cell coordinates inside root_select1..4.CRX (160x160 pyramid: col 0..4, row 0..col)
Dc1ShootRect route_pyramid_cell(int col, int row) {
    const int c = std::clamp(col, 0, 4);
    const int r = std::clamp(row, 0, c);
    return Dc1ShootRect{c * 32, (4 - c) * 16 + r * 32, 32, 32};
}

constexpr std::array<StageMeta, 14> kShoot2Stages = {{
    {"Stage 01 - Nemu Asakura",      2500, 0, 1.00f, 1.00f, 5, 3},
    {"Stage 02 - Sakura Yoshino",    2500, 1, 1.04f, 1.03f, 8, 5},
    {"Stage 03 - Kotori Shirakawa",  2500, 2, 1.08f, 1.06f, 6, 5},
    {"Stage 04 - Miharu Amakase",    2500, 3, 1.12f, 1.09f, 6, 5},
    {"Stage 05 - Moe Mizukoshi",     2500, 4, 1.16f, 1.12f, 6, 5},
    {"Stage 06 - Mako Mizukoshi",    2500, 5, 1.20f, 1.15f, 11, 6},
    {"Stage 07 - Alice Tsukishiro",  2500, 6, 1.25f, 1.18f, 9, 3},
    {"Stage 08 - Nanako Saijyou",    2500, 7, 1.30f, 1.20f, -1, 6},
    {"Stage 09 - Tamaki Konomiya",   2500, 8, 1.35f, 1.23f, 9, 7},
    {"Stage 10 - Izumiko Shiwa",     2500, 9, 1.40f, 1.26f, 4, 3},
    {"Stage 11 - Kanae Kudo",        2500, 10, 1.46f, 1.29f, 11, 6},
    {"Stage 12 - Yoriko Sagisawa",   2500, 11, 1.52f, 1.32f, -1, 6},
    {"Stage 13 - Kasumi Kiryuu",     2500, 12, 1.58f, 1.35f, -1, 6},
    {"Stage 14 - Secret Boss Nemu",  2800, 13, 1.65f, 1.40f, -1, 6},
}};

// Exact PC branching pyramid from dcshoot2.exe 0x421a88 & select.CRX (800x1050):
constexpr std::array<Ab2StageExtras, 14> kAb2StageExtras = {{
    {"ステージ 01 - 朝倉音夢",    "Stage 01 - Nemu Asakura",     "Stage 01 - Nemu Asakura",     "be_n", {176, 184, 176, 72}, {456, 27, 70, 189},  0, 2,  7,  4},
    {"最終ステージ - 芳乃さくら", "Final Stage - Sakura Yoshino","Stage Akhir - Sakura Yoshino","be_s", {176, 328, 176, 72}, {816, 27, 86, 189},  0, 1, -1, -1},
    {"ステージ 03 - 白河ことり",  "Stage 03 - Kotori Shirakawa", "Stage 03 - Kotori Shirakawa", "be_k", {176, 256, 176, 72}, {616, 27, 94, 189},  1, 1, 11, 12},
    {"最終ステージ - 天枷美春",   "Final Stage - Miharu Amakase","Stage Akhir - Miharu Amakase","be_w", {0, 184, 176, 72},   {352, 219, 88, 182}, 0, 6, -1, -1},
    {"ステージ 02 - 水越萌",      "Stage 02 - Moe Mizukoshi",    "Stage 02 - Moe Mizukoshi",    "be_e", {176, 400, 176, 72}, {528, 27, 84, 189},  0, 4,  8,  2},
    {"ステージ 03 - 水越眞子",    "Stage 03 - Mako Mizukoshi",   "Stage 03 - Mako Mizukoshi",   "be_m", {176, 472, 176, 72}, {352, 27, 100, 189}, 0, 5,  6, 10},
    {"ステージ 04 - 月城アリス",  "Stage 04 - Alice Tsukishiro", "Stage 04 - Alice Tsukishiro", "be_a", {0, 472, 176, 72},   {440, 219, 114, 182},1, 3,  9,  1},
    {"ステージ 02 - 彩珠ななこ",  "Stage 02 - Nanako Saijyou",   "Stage 02 - Nanako Saijyou",   "be_g", {0, 256, 176, 72},   {560, 219, 86, 182}, 0, 3,  5,  8},
    {"ステージ 03 - 胡ノ宮環",    "Stage 03 - Tamaki Konomiya",  "Stage 03 - Tamaki Konomiya",  "be_t", {0, 112, 176, 72},   {648, 219, 160, 182},1, 0, 10, 11},
    {"最終ステージ - 紫和泉子",   "Final Stage - Izumiko Shiwa", "Stage Akhir - Izumiko Shiwa", "be_b", {0, 328, 176, 72},   {544, 410, 178, 182},0, 0, -1, -1},
    {"ステージ 04 - 工藤叶",      "Stage 04 - Kanae Kudo",       "Stage 04 - Kanae Kudo",       "be_d", {0, 400, 176, 72},   {352, 410, 96, 182}, 1, 4,  1,  3},
    {"ステージ 04 - 鷺澤頼子",    "Stage 04 - Yoriko Sagisawa",  "Stage 04 - Yoriko Sagisawa",  "be_y", {176, 544, 176, 72}, {712, 27, 102, 189}, 1, 2,  3,  9},
    {"ステージ 04 - 霧羽香澄",    "Stage 04 - Kasumi Kiryuu",    "Stage 04 - Kasumi Kiryuu",    "be_r", {0, 544, 176, 72},   {448, 410, 96, 182}, 1, 5,  9,  3},
    {"EXステージ - ラスボス音夢", "EX Stage - Secret Boss Nemu", "EX Stage - Secret Boss Nemu", "be_n", {176, 184, 176, 72}, {456, 27, 70, 189},  0, 2, -1, -1},
}};

// Exact original Japanese opening story crawl from advdata/st/log00.bon
constexpr const char16_t* kOpeningLinesJp[] = {
    u"初音島の桜が",
    u"異常に咲き乱れるという事態が発生！",
    u"",
    u"いつも以上に桜の花びらが街中を飛び交い",
    u"いろんな人の思念が街を包み込んでしまった！",
    u"",
    u"大変だ！",
    u"このままじゃ、初音島がよくない思念に",
    u"冒されて、壊滅しちゃうよ！",
    u"",
    u"桜のエネルギーがオーバーロードして、",
    u"肝心のさくらは倒れてしまった！",
    u"",
    u"『み、美春ちゃん……この魔法のステッキで、",
    u"　悪い思念を街中から消し去って……』",
    u"",
    u"『わわぁ、そんなの自信がないですよぅ！』",
    u"",
    u"『…………。じゃあ、",
    u"　この悪い思念がバナナに変わる",
    u"　素敵なステッキで、街を救って……』",
    u"",
    u"『ＯＫ、ばっちり！",
    u"　美春に任せてくださいよ！",
    u"　街中をバナナに変えて見せますよ！』",
    u"",
    u"はたして、美春は街中をバナナに",
    u"──もとい",
    u"街中を救うことができるのでしょうか。",
};

constexpr const char16_t* kOpeningLinesEn[] = {
    u"An emergency has struck Hatsune Island!",
    u"The cherry blossoms are blooming out of control!",
    u"",
    u"Far more sakura petals than usual fill the sky,",
    u"wrapping the whole town in stray thoughts!",
    u"",
    u"This is bad!",
    u"At this rate, Hatsune Island will be overtaken",
    u"by negative thoughts and fall into chaos!",
    u"",
    u"The sakura energy has overloaded,",
    u"and Sakura herself collapsed from exhaustion!",
    u"",
    u"\"Mi... Miharu-chan... take this magic wand,",
    u"and clear the bad thoughts out of town...\"",
    u"",
    u"\"Wawaa, I don't have the confidence for that!\"",
    u"",
    u"\"...... Then how about this wonderful wand",
    u"that turns bad thoughts into BANANAS",
    u"to save the town...?\"",
    u"",
    u"\"OK, got it! Leave everything to Miharu!",
    u"I'll turn the whole town into bananas!\"",
    u"",
    u"Can Miharu really turn the whole town into bananas...",
    u"...ahem, save Hatsune Island?",
};

constexpr const char16_t* kOpeningLinesId[] = {
    u"Keadaan darurat terjadi di Pulau Hatsune!",
    u"Pohon-pohon sakura bermekaran secara tidak wajar!",
    u"",
    u"Kelopak sakura beterbangan jauh lebih banyak,",
    u"dan pikiran aneh menyelimuti seluruh kota!",
    u"",
    u"Gawat!",
    u"Jika dibiarkan, Pulau Hatsune akan dikuasai",
    u"pikiran buruk dan hancur berantakan!",
    u"",
    u"Energi sakura mengalami overload,",
    u"dan Sakura sendiri malah tumbang kelelahan!",
    u"",
    u"\"Mi... Miharu-chan... pakai tongkat sihir ini,",
    u"hapuskan pikiran buruk dari seluruh kota...\"",
    u"",
    u"\"Wawaa, aku tidak percaya diri soal itu!\"",
    u"",
    u"\"...... Kalau begitu, pakai tongkat ajaib",
    u"yang mengubah pikiran buruk menjadi PISANG",
    u"ini untuk menyelamatkan kota...\"",
    u"",
    u"\"OK, beres! Serahkan saja pada Miharu!",
    u"Akan kuubah seluruh kota menjadi pisang!\"",
    u"",
    u"Sanggupkah Miharu mengubah kota menjadi pisang...",
    u"...eh maksudnya, menyelamatkan Pulau Hatsune?",
};

// Exact original Japanese ending story crawl from advdata/st/log01.bon
constexpr const char16_t* kEndingLinesJp[] = {
    u"バナナが大好きな美春の活躍で、",
    u"街もみんなも元通りになりました。",
    u"",
    u"『みなさん、今日は美春のおごりですよ！』",
    u"",
    u"美春は、素敵なステッキで、",
    u"バナナをたくさん出しました。",
    u"",
    u"音夢も、ことりも、眞子も、",
    u"萌も、さくらも、",
    u"みんなでおいしくバナナを食べました。",
    u"",
    u"みんな、バナナは大切にね。ジャン。",
};

constexpr const char16_t* kEndingLinesEn[] = {
    u"Thanks to banana-loving Miharu's heroic efforts,",
    u"the town and everyone in it returned to normal.",
    u"",
    u"\"Everyone, today's treat is on Miharu!\"",
    u"",
    u"With her wonderful magic wand,",
    u"Miharu conjured mountains of bananas.",
    u"",
    u"Nemu, Kotori, Mako, Moe, and Sakura",
    u"all enjoyed delicious bananas together.",
    u"",
    u"Everyone, treasure your bananas! The End.",
};

constexpr const char16_t* kEndingLinesId[] = {
    u"Berkat aksi gemilang Miharu pecinta pisang,",
    u"kota dan semua orang kembali seperti semula.",
    u"",
    u"\"Semuanya, hari ini Miharu yang traktir!\"",
    u"",
    u"Dengan tongkat ajaibnya,",
    u"Miharu memunculkan segunung pisang.",
    u"",
    u"Nemu, Kotori, Mako, Moe, dan Sakura",
    u"semuanya menikmati pisang bersama dengan gembira.",
    u"",
    u"Semuanya, sayangilah pisang ya! Tamat.",
};

constexpr const char* kCharNames[3] = {"Miharu", "Izumiko", "Sakura"};
constexpr const char* kPartnerNames[3] = {"Suginami", "Koyomi", "Tomomiku"};

// Exact original Japanese opening story crawl from dcshoot2/advdata/st/log00.bon
constexpr const char16_t* kAb2OpeningLinesJp[] = {
    u"あの激闘から、幾年月が過ぎた……。",
    u"初音島の日常は、永遠に平和が続くかと思われた。",
    u"しかし──",
    u"",
    u"初音島に、再びあの驚異が迫っていた。",
    u"あの驚異ってどんな驚異？　と問われても、正直",
    u"答えづらいのだが、ともかくみんなが悪しき心に",
    u"染まりあんなことやこんなことになってしまう、",
    u"あの驚異だ。",
    u"",
    u"「美春、私達、どうなるのかな……？」",
    u"「大丈夫、友を泣かせるヤツらは、許さないから」",
    u"再び、愛と勇気と平和とバナナを守るため、勇者",
    u"が立ち上がった！",
    u"",
    u"「美春ちゃん、今回は、あなただけに任せはしな",
    u"　い。ボクも打って出る！」",
    u"「あやや、私も宇宙の科学で島を守ります！」",
    u"こうして、ここに最強の３人衆が集結した。",
    u"愛と勇気と平和とバナナとシャケおにぎりと和菓",
    u"子を守るため、彼らは闘う！",
    u"",
    u"「おっと俺を忘れてもらっては、困るな。こんな",
    u"　面白いことに参加させないとは何事だ」",
    u"「そうさ、たまにはあたしにもいいカッコさせて",
    u"　くれよ」",
    u"「私達も頑張る！　みんなの役に立ちたいの！",
    u"　ね、みっくん」",
    u"「もちろんだよ、ともちゃん！」",
    u"",
    u"前にも増して、大波乱の予感……。",
    u"はたして、天枷美春達は、初音島に再び愛と勇気",
    u"と平和とバナナとシャケおにぎりと和菓子とミス",
    u"テリと生体実験と女同士の友情を取り戻すことが",
    u"できるのだろうか……。",
};

constexpr const char16_t* kAb2OpeningLinesEn[] = {
    u"Countless days have passed since that fierce battle...",
    u"Everyone thought Hatsune Island's peace would last forever.",
    u"However...",
    u"",
    u"Once again, THAT threat approaches Hatsune Island!",
    u"If you ask \"What threat?\", it's honestly hard to explain,",
    u"except that everyone falls under an evil spell and",
    u"starts doing all sorts of ridiculous things!",
    u"",
    u"\"Miharu, what's going to happen to us...?\"",
    u"\"It's okay! I won't forgive anyone who makes my friends cry!\"",
    u"Once more, to protect love, courage, peace, and bananas,",
    u"the hero rises to action!",
    u"",
    u"\"Miharu-chan, I won't leave it all to you this time.",
    u"I'm heading out too!\"",
    u"\"Ayaya, I'll defend the island with cosmic science too!\"",
    u"Thus, the strongest trio has assembled!",
    u"They fight to protect love, courage, peace, bananas,",
    u"salmon onigiri, and Japanese sweets!",
    u"",
    u"\"Whoa, don't forget about me! Leaving me out of",
    u"something this fun is unacceptable!\"",
    u"\"Yeah! Let me look cool for once too!\"",
    u"\"We'll do our best too! Right, Mikkun?\"",
    u"\"Of course, Tomo-chan!\"",
    u"",
    u"An even bigger storm is brewing...",
    u"Can Miharu Amakase and friends restore love, courage,",
    u"peace, bananas, salmon onigiri, sweets, mysteries,",
    u"experiments, and friendship back to Hatsune Island...?",
};

constexpr const char16_t* kAb2OpeningLinesId[] = {
    u"Waktu telah berlalu sejak pertarungan sengit itu...",
    u"Semua mengira kedamaian Pulau Hatsune akan abadi.",
    u"Namun──",
    u"",
    u"Ancaman ITU kembali mendekati Pulau Hatsune!",
    u"Kalau ditanya ancaman seperti apa, sejujurnya agak",
    u"sulit dijelaskan—intinya semua orang dirasuki aura",
    u"jahat dan berbuat hal-hal aneh di seluruh pulau!",
    u"",
    u"\"Miharu, kita akan jadi bagaimana nanti...?\"",
    u"\"Tenang, aku takkan memaafkan siapa pun yang",
    u"membuat temanku menangis!\"",
    u"Sekali lagi, demi cinta, keberanian, damai, dan pisang,",
    u"sang pahlawan kembali bangkit!",
    u"",
    u"\"Miharu-chan, kali ini takkan kuserahkan padamu saja.",
    u"Aku juga ikut bertarung!\"",
    u"\"Ayaya, aku juga akan melindungi pulau dengan sains luar angkasa!\"",
    u"Maka berkumpullah trio terkuat di sini!",
    u"Demi melindungi cinta, keberanian, damai, pisang,",
    u"onigiri salmon, dan jajanan Jepang, mereka maju bertempur!",
    u"",
    u"\"Hei, jangan lupakan aku! Mana mungkin aku dilewatkan",
    u"dari kejadian seseru ini!\"",
    u"\"Betul, sekali-sekali biarkan aku tampil keren juga!\"",
    u"\"Kami juga akan berjuang membantu semuanya! Ya kan, Mikkun?\"",
    u"\"Tentu saja, Tomo-chan!\"",
    u"",
    u"Firasat kekacauan yang jauh lebih besar mulai terasa...",
    u"Mampukah Miharu Amakase dan kawan-kawan mengembalikan",
    u"cinta, keberanian, damai, pisang, onigiri salmon, jajanan,",
    u"misteri, eksperimen, dan persahabatan ke Pulau Hatsune...?",
};

// Exact original Japanese endings from dcshoot2/advdata/st/log01..03.bon
constexpr const char16_t* kAb2EndMiharuJp[] = {
    u"なんとなく、初音島は平和を取り戻したように見えた。",
    u"６人の勇者の力により、再び愛と勇気とバナナと",
    u"（以下略）が初音島に満ち溢れた。",
    u"",
    u"「これで、これからも安心してバナナの消費に",
    u"　努めることができますね」",
    u"とは、天枷美春女史の談である。",
    u"天枷女史は冷凍バナナの有用性を皆に語りながら、",
    u"夏祭りへと赴いた。",
    u"",
    u"ふと、暦先生が丸い月の浮かぶ星空を見上げ呟いた。",
    u"『──あれが最後の一匹だとは思えない』と……。",
};
constexpr const char16_t* kAb2EndMiharuEn[] = {
    u"Somehow, Hatsune Island seemed to regain its peace.",
    u"Thanks to the six heroes, love, courage, bananas,",
    u"and everything else once again filled the island.",
    u"",
    u"\"Now I can keep enjoying bananas in peace!\"",
    u"declared Miss Miharu Amakase, heading to the summer",
    u"festival while lecturing everyone on frozen bananas.",
    u"",
    u"Looking up at the moonlit sky, Koyomi murmured:",
    u"\"...I doubt that was the last of them.\"",
};
constexpr const char16_t* kAb2EndMiharuId[] = {
    u"Entah bagaimana, Pulau Hatsune kembali damai.",
    u"Berkat kekuatan 6 pahlawan, cinta, keberanian, pisang,",
    u"dan segalanya kembali memenuhi Pulau Hatsune.",
    u"",
    u"\"Dengan ini, aku bisa terus menikmati pisang dengan tenang!\"",
    u"ujar Miharu Amakase sambil pergi ke festival musim panas",
    u"dan berceramah soal manfaat pisang beku.",
    u"",
    u"Menatap langit berbintang, Koyomi bergumam pelan:",
    u"\"...Kurasa itu bukan yang terakhir.\"",
};

constexpr const char16_t* kAb2EndIzumikoJp[] = {
    u"これで島は……、いや地球は平和になった。",
    u"遙か遠い銀河の彼方から、地球へ訪れていた",
    u"紫和泉子はそう言った。",
    u"",
    u"ある時は黒髪の少女。ある時はピンクの着ぐるみ。",
    u"忘れないで欲しい。この地球を救ったのは、",
    u"すべての銀河に平和をもたらそうとした小さな戦士だ。",
    u"",
    u"そして、ある日を境にシャケおにぎりの売り上げが",
    u"伸び始めたことを……。",
};
constexpr const char16_t* kAb2EndIzumikoEn[] = {
    u"Now the island... no, the whole Earth is at peace!",
    u"So declared Izumiko Shiwa, visitor from a distant galaxy.",
    u"",
    u"Sometimes a black-haired girl, sometimes a pink bear suit.",
    u"Never forget: Earth was saved by a tiny warrior",
    u"fighting for galactic peace.",
    u"",
    u"And from that day on, salmon onigiri sales skyrocketed...",
};
constexpr const char16_t* kAb2EndIzumikoId[] = {
    u"Dengan ini pulau... bukan, seluruh Bumi telah damai!",
    u"Begitulah kata Izumiko Shiwa dari galaksi nun jauh.",
    u"",
    u"Kadang gadis berambut hitam, kadang kostum beruang pink.",
    u"Jangan lupakan: Bumi diselamatkan oleh prajurit mungil",
    u"yang memperjuangkan kedamaian galaksi.",
    u"",
    u"Dan sejak hari itu, penjualan onigiri salmon melonjak tajam...",
};

constexpr const char16_t* kAb2EndSakuraJp[] = {
    u"「たとえ、この身が滅びようとも、人間の心に悪が",
    u"　存在する限り、我が輩は何度でも復活しようぞ」",
    u"",
    u"たとえそうだとしても、さくらは信じていた。",
    u"人の心には愛と優しさと強さもあることを……。",
    u"闘いは過ぎた。",
    u"",
    u"さくらは波打ち際で夏を楽しむ少女達を見ながら、",
    u"この世界に平和が訪れたことを喜んでいた。",
    u"彼女の夏休みは、始まったばかりである……。",
};
constexpr const char16_t* kAb2EndSakuraEn[] = {
    u"\"Even if I perish, so long as evil lingers in human hearts,",
    u"I shall rise again!\"",
    u"",
    u"Even so, Sakura believed in the love, kindness, and",
    u"strength within every heart. The battle was over.",
    u"",
    u"Watching everyone enjoy summer by the shore, Sakura smiled.",
    u"Her summer vacation had only just begun...",
};
constexpr const char16_t* kAb2EndSakuraId[] = {
    u"\"Walau tubuhku musnah, selama kejahatan ada di hati",
    u"manusia, aku akan bangkit kembali!\"",
    u"",
    u"Walau begitu, Sakura tetap percaya pada cinta, kebaikan,",
    u"dan kekuatan di hati manusia. Pertarungan telah usai.",
    u"",
    u"Menyaksikan semua menikmati pantai, Sakura tersenyum.",
    u"Liburan musim panasnya baru saja dimulai...",
};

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
            if (s[0] == 0 && s[1] == 255 && s[2] == 0) continue; // Strip CRX chroma-green padding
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
    font->rasterize_line(dc1_utf8_to_u16(str), x, y + int(std::lround(size * 0.85f)), &frame,
                         kScreenW, kScreenH, size, color, false, 0, false);
}

void draw_text_centered(const FontRenderer* font, std::vector<uint8_t>& frame,
                        const std::string& str, int cx, int y, float size,
                        uint32_t color = 0xFFFFFF) {
    if (!font || str.empty()) return;
    const auto u16 = dc1_utf8_to_u16(str);
    const int w = font->text_width(u16, size, false, false);
    font->rasterize_line(u16, cx - w / 2, y + int(std::lround(size * 0.85f)), &frame,
                         kScreenW, kScreenH, size, color, false, 0, false);
}

void draw_u16_centered_shadow(const FontRenderer* font, std::vector<uint8_t>& frame,
                              const std::u16string& u16, int cx, int y, float size,
                              uint32_t color = 0xFFFFFF) {
    if (!font || u16.empty()) return;
    const int w = font->text_width(u16, size, false, false);
    const int x = cx - w / 2;
    const int base = y + int(std::lround(size * 0.85f));
    font->rasterize_line(u16, x + 2, base + 2, &frame, kScreenW, kScreenH, size, 0x000000, false, 0, false);
    font->rasterize_line(u16, x, base, &frame, kScreenW, kScreenH, size, color, false, 0x101428, false);
}

void draw_text_right(const FontRenderer* font, std::vector<uint8_t>& frame,
                     const std::string& str, int right_x, int y, float size,
                     uint32_t color = 0xFFFFFF) {
    if (!font || str.empty()) return;
    const auto u16 = dc1_utf8_to_u16(str);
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
        int damage = 6;
        int weapon = 0;
        int anim_ms = 0;
        bool split_done = false;
    };

    struct EnemyBullet {
        float x = 0, y = 0, vx = 0, vy = 0;
        float radius = 10.0f;
        // 0=petal, 1=note, 2=oden, 3=letter, 4=can, 5=laser, 6=blossom, 7=ring, 8=stage_prop
        int style = 0;
        int anim_ms = 0;
        int ttl_ms = 8000;
        float gravity = 0.0f;
        float wave_amp = 0.0f;
        float wave_phase = 0.0f;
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

    struct SakuraPetal {
        float x = 0, y = 0, vx = -1.5f, vy = 1.2f;
        float sway = 0.0f;
        int frame = 0;
        int anim_ms = 0;
    };

    struct DamagePopup {
        float x = 0, y = 0;
        int amount = 0;
        bool crit = false;
        bool special = false;
        int elapsed_ms = 0;
    };

    struct StageAssets {
        Image bg;
        std::vector<Image> poses;
        std::vector<Image> masks;
        std::vector<Image> flashes;
        Image prop; // Giant throwable prop (stage1 book, stage4 fist, stage5 branch)
    };

    Edition edition = Edition::AfterBanana1;
    Difficulty difficulty = Difficulty::Normal;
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
    bool selected_alt_costume[3] = {false, false, false};
    int selected_partner = 0;
    int stage_index = 0;
    int route_col = 0;       // 0..4 column in After Banana 2 Darius branching pyramid
    int route_row = 0;       // 0..route_col row in pyramid
    int route_cursor = 0;    // 0=UP branch, 1=DOWN branch on Phase::StageSelect
    int route_path_rows[5] = {0, 0, 0, 0, 0};
    uint32_t cleared_stages_mask = 0;
    int score = 0;
    int lives = 3;
    int weapon_level = 0;
    int power = 100;
    int max_power = 200;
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

    // Damage accumulation & PC Boss Stagger Bomb gauge (0x637dd0: 0..160)
    int combo_dmg = 0;
    int combo_hits = 0;
    int combo_timer_ms = 0;
    int total_stage_dmg = 0;
    int stagger_dmg = 0;
    float boss_bomb_gauge = 0.0f; // 0.0 .. 160.0 (fills on weakpoint hits; at 160 detonates & clears bullets!)
    bool boss_bomb_detonated = false;
    int boss_bomb_drain_ms = 0;
    int partner_flash_ms = 0;
    int atk_bonus_level = 0;
    int hyper_fire_ms = 0;
    int impact_burst_ms = 0;
    float impact_burst_x = 0.0f, impact_burst_y = 0.0f;
    bool laser_mega = false;
    bool laser_lightning = false;
    float laser_lightning_x = 240.0f;

    // Opening / Ending scroll & fade transitions
    float scroll_y = 480.0f;
    dc4::Language story_lang = dc4::Language::Japanese;
    int fade_ms = 0;
    int anim_clock_ms = 0;
    int miharu_eat_ms = 0;
    float timeover_vx = -10.0f;

    // Player & Boss entities
    Dc1ShootBonConfig player_cfg = default_player_config();
    Dc1ShootBonConfig ally_cfg = default_ally_config();
    float px = 86.0f, py = 220.0f;
    int player_anim_ms = 0;
    int player_invuln_ms = 0;
    int fire_cooldown_ms = 0;
    int sp_active_ms = 0;
    float sp_shark_x = -520.0f;

    float boss_x = 640.0f, boss_y = 20.0f;
    float boss_target_x = 340.0f;
    float boss_vy = 1.4f;
    int boss_hp = 2500;
    int boss_max_hp = 2500;
    int boss_pose = 0;
    int boss_pose_ms = 0;
    int boss_cry_ms = 0;
    int boss_flash_ms = 0;
    int boss_fire_ms = 900;
    int boss_wave = 0;
    int laser_charge_ms = 0;
    float laser_charge_y = 240.0f;
    int laser_charge_pose = 2;

    // Utamaru ally arc-orbit delivery
    bool ally_active = false;
    int ally_state = 0; // 0=swoop in, 1=hover drop, 2=fly out
    float ally_angle = 180.0f;
    float ally_origin_x = 480.0f;
    float ally_origin_y = 60.0f;
    float ally_x = 0.0f, ally_y = 0.0f;
    int ally_hover_ms = 0;
    int ally_spawn_ms = 6500;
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
    std::vector<SakuraPetal> sakura_petals;
    std::vector<DamagePopup> dmg_popups;
    std::vector<RankingEntry> rankings;

    // Custom player name & arcade name-entry state (triggered only on Clear / GameOver Top-5 record)
    std::string custom_player_name = "MIHARU";
    std::string name_draft;
    RankingEntry pending_rank_entry;
    bool pending_rank_active = false;
    int pending_rank_pos = -1;
    Phase name_return_phase = Phase::GameOver;
    int name_kb_tab = 3; // 0=Hiragana, 1=Katakana, 2=Kanji, 3=Alpha/Romaji
    bool name_kb_lower = false;
    int name_kb_row = 1;
    int name_kb_col = 0;
    int last_recorded_rank_idx = -1;
    int ranking_scroll = 0;

    // Audio queue & After Banana 2 voice archive (dcshoot2/advdata/voice.dat)
    bool bgm_pending = false;
    bool bgm_stop_only = false;
    std::string bgm_path;
    std::deque<std::string> se_queue;
    dc4::VoiceArchive voice_archive;
    std::deque<std::vector<uint8_t>> voice_queue;

    // Loaded shared & stage images
    Image opening_bg, title_bg, title_text, select_bg, select_sheet, select_arrows;
    Image stage_sel_bgs[3], stage_sel_cards, root_sel_base, root_sel_hi, root_sel_red;
    Image opening_cgs[8];
    Image partner_bg, partner_sheet, partner_hud;
    Image result_bg, gameover_bg, timeover_img, ending_bg;
    Image ranking_bg, ranking_faces;
    Image fix1, fix2, tama, mhit_mask, player_sheet, shot_sheet, ally_sheet, sp_cutin;
    StageAssets stage_art;
    int items_collected = 0;

    uint32_t next_rand() {
        rng = rng * 1664525u + 1013904223u;
        return rng;
    }

    const DifficultySpec& diff_spec() const {
        return kDifficultySpecs[size_t(std::clamp(int(difficulty), 0, int(kDifficultySpecs.size()) - 1))];
    }

    Dc1ShootRect pickup_item_rect(int kind) const {
        const int k = std::clamp(kind, 0, 2);
        if (k < int(ally_cfg.weapons.size()) && !ally_cfg.weapons[size_t(k)].frames.empty()) {
            return ally_cfg.weapons[size_t(k)].frames[0];
        }
        // ally.bon in both AfterBanana1 & AfterBanana2 declares all 3 pickup rects under p_sgpos 0,0,...
        if (!ally_cfg.weapons.empty() && k < int(ally_cfg.weapons[0].frames.size())) {
            return ally_cfg.weapons[0].frames[size_t(k)];
        }
        const int y = (edition == Edition::AfterBanana1) ? 96 : 64;
        return Dc1ShootRect{k * 40, y, 40, 40};
    }

    float player_dmg_multiplier() const {
        return diff_spec().player_dmg_mul;
    }

    float enemy_hp_multiplier() const {
        return diff_spec().enemy_hp_mul * current_stage_meta().hp_mul;
    }

    float enemy_spd_multiplier() const {
        return diff_spec().enemy_spd_mul * current_stage_meta().spd_mul;
    }

    void trigger_fade(int duration_ms = 280) {
        fade_ms = duration_ms;
    }

    void seed_sakura_petals(int count) {
        sakura_petals.clear();
        sakura_petals.reserve(size_t(count));
        for (int i = 0; i < count; ++i) {
            SakuraPetal p;
            p.x = float(next_rand() % (kNativeW + 200));
            p.y = float(next_rand() % kNativeH) - 60.0f;
            p.vx = -(1.4f + float(next_rand() % 18) * 0.12f);
            p.vy = 1.0f + float(next_rand() % 16) * 0.11f;
            p.sway = float(next_rand() % 628) * 0.01f;
            p.frame = int(next_rand() % 4);
            p.anim_ms = int(next_rand() % 400);
            sakura_petals.push_back(p);
        }
    }

    void update_sakura_petals(uint32_t dt_ms, bool respawn) {
        const float step = float(dt_ms) / 16.6667f;
        for (auto& p : sakura_petals) {
            p.sway += 0.055f * step;
            p.x += (p.vx + std::sin(p.sway) * 0.55f) * step;
            p.y += p.vy * step;
            p.anim_ms += int(dt_ms);
            if (p.anim_ms >= 130) {
                p.anim_ms -= 130;
                p.frame = (p.frame + 1) % 4;
            }
            if (respawn && (p.x < -36.0f || p.y > kNativeH + 36.0f)) {
                p.x = float(120 + (next_rand() % (kNativeW + 80)));
                p.y = -24.0f - float(next_rand() % 80);
            }
        }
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
        if (!dc4::asset_exists(full)) return queue_bgm_stop();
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

    void queue_voice_key(const std::string& name) {
        if (edition != Edition::AfterBanana2 || !voice_archive.loaded() || name.empty()) return;
        const auto* entry = voice_archive.find(name);
        if (!entry) return;
        std::vector<uint8_t> blob;
        if (!voice_archive.read_entry(*entry, &blob) || blob.empty()) return;
        if (voice_queue.size() >= 4) voice_queue.pop_front();
        voice_queue.push_back(std::move(blob));
    }

    void queue_char_voice(int ch, int clip_idx) {
        static constexpr const char* kPrefix[3] = {"bp_w", "bp_b", "bp_s"};
        char key[32];
        std::snprintf(key, sizeof(key), "%s_%02d", kPrefix[std::clamp(ch, 0, 2)], std::clamp(clip_idx, 1, 22));
        queue_voice_key(key);
    }

    void queue_partner_voice(int partner, bool is_bomb) {
        const int p = std::clamp(partner, 0, 2);
        const int idx = is_bomb ? 2 : 1;
        if (p == 0) { queue_voice_key(idx == 1 ? "bb_o_01" : "bb_o_02"); return; }
        if (p == 1) { queue_voice_key(idx == 1 ? "bb_c_01" : "bb_c_02"); return; }
        // Tomomiku alternates Tomo-chan (bb_v) and Mikkun (bb_x) just like dcshoot2.exe 0x40379d / 0x423f86
        const bool mikkun = ((next_rand() & 1u) != 0u);
        if (idx == 1) queue_voice_key(mikkun ? "bb_x_01" : "bb_v_01");
        else queue_voice_key(mikkun ? "bb_x_02" : "bb_v_02");
    }

    void queue_boss_voice(int st_idx, int clip_idx) {
        const auto& ex = kAb2StageExtras[size_t(std::clamp(st_idx, 0, int(kAb2StageExtras.size()) - 1))];
        if (!ex.voice_prefix || ex.voice_prefix[0] == '\0') return;
        char key[32];
        std::snprintf(key, sizeof(key), "%s_%02d", ex.voice_prefix, std::clamp(clip_idx, 1, 9));
        queue_voice_key(key);
    }

    void load_bon_file(const std::string& rel, Dc1ShootBonConfig* dst) {
        const std::string full = dc4::resolve_asset(root_dir + "/" + rel);
        std::vector<uint8_t> bytes;
        if (!dc4::read_asset(full, &bytes) || bytes.empty()) return;
        dc1_shoot_parse_bon(dc1_shoot_decode_bon(bytes), dst);
    }

    int current_char_variant() const {
        const int c = std::clamp(selected_char, 0, 2);
        return (edition == Edition::AfterBanana2 && selected_alt_costume[c]) ? (c + 3) : c;
    }

    const char* char_display_name(int variant) const {
        static constexpr const char* kNames[6] = {
            "Miharu", "Izumiko", "Sakura",
            "Miharu EX", "Izumiko EX", "Sakura EX",
        };
        return kNames[std::clamp(variant, 0, 5)];
    }

    void seed_default_rankings() {
        if (!rankings.empty()) return;
        if (edition == Edition::AfterBanana2) {
            static constexpr const char* kAb2Names[5] = {"MIHARU", "IZUMIKO", "SAKURA", "IZUMIKO", "MIHARU"};
            static constexpr int kAb2Chars[5] = {0, 1, 2, 4, 3};
            for (int i = 0; i < 5; ++i) {
                rankings.push_back(RankingEntry{100000 - i * 10000, 14 - i * 2, kAb2Chars[i], i % 3,
                                                int(Difficulty::Normal), kAb2Names[i]});
            }
            return;
        }
        static constexpr const char* kDefaultNames[5] = {"MIHARU", "SAKURA", "KOTORI", "NEMU", "MOE"};
        for (int i = 0; i < 5; ++i) {
            rankings.push_back(RankingEntry{100000 - i * 10000, 5 - i, 0, 0, int(Difficulty::Normal), kDefaultNames[i]});
        }
    }

    void load_rankings() {
        rankings.clear();
        if (!rank_path.empty()) {
            std::ifstream in(rank_path);
            std::string line;
            while (std::getline(in, line)) {
                const std::string trimmed = trim_copy(line);
                if (trimmed.empty()) continue;
                if (trimmed.rfind("#PLAYER ", 0) == 0) {
                    custom_player_name = sanitize_player_name(trimmed.substr(8), "MIHARU");
                    continue;
                }
                std::istringstream ss(trimmed);
                RankingEntry entry;
                if (!(ss >> entry.score >> entry.stage >> entry.character >> entry.partner)) continue;
                int diff = int(Difficulty::Normal);
                if (ss >> diff) {
                    entry.difficulty = std::clamp(diff, 0, int(kDifficultySpecs.size()) - 1);
                    std::string rest;
                    std::getline(ss, rest);
                    const char* fallback = kCharNames[std::clamp(entry.character % 3, 0, 2)];
                    entry.name = sanitize_player_name(rest, fallback);
                } else {
                    entry.difficulty = int(Difficulty::Normal);
                    entry.name = kCharNames[std::clamp(entry.character % 3, 0, 2)];
                }
                rankings.push_back(std::move(entry));
            }
        }
        seed_default_rankings();
        std::sort(rankings.begin(), rankings.end(), ranking_entry_better);
        if (rankings.size() > kMaxRanking) rankings.resize(kMaxRanking);
    }

    void save_rankings() const {
        if (rank_path.empty()) return;
        std::error_code ec;
        const std::filesystem::path p(rank_path);
        if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
        std::ofstream out(rank_path, std::ios::trunc);
        if (!out) return;
        out << "#PLAYER " << sanitize_player_name(custom_player_name, "MIHARU") << '\n';
        for (const auto& e : rankings) {
            const char* fallback = kCharNames[std::clamp(e.character % 3, 0, 2)];
            const std::string clean_name = sanitize_player_name(e.name, fallback);
            out << e.score << ' ' << e.stage << ' ' << e.character << ' ' << e.partner
                << ' ' << std::clamp(e.difficulty, 0, int(kDifficultySpecs.size()) - 1)
                << ' ' << clean_name << '\n';
        }
    }

    int predict_ranking_index(const RankingEntry& raw_entry) const {
        if (raw_entry.score <= 0) return -1;
        auto pos = std::upper_bound(rankings.begin(), rankings.end(), raw_entry, ranking_entry_better);
        const int idx = int(pos - rankings.begin());
        return (idx < kMaxRanking) ? idx : -1;
    }

    int insert_ranking_entry(const RankingEntry& raw_entry) {
        if (raw_entry.score <= 0) return -1;
        RankingEntry e = raw_entry;
        e.difficulty = std::clamp(e.difficulty, 0, int(kDifficultySpecs.size()) - 1);
        const char* fallback = kCharNames[std::clamp(e.character % 3, 0, 2)];
        e.name = sanitize_player_name(e.name, fallback);

        auto pos = std::upper_bound(rankings.begin(), rankings.end(), e, ranking_entry_better);
        const int idx = int(pos - rankings.begin());
        if (idx >= kMaxRanking) return -1;
        rankings.insert(pos, std::move(e));
        if (rankings.size() > kMaxRanking) rankings.resize(kMaxRanking);
        save_rankings();
        return idx;
    }

    void record_ranking() {
        if (ranking_recorded || score <= 0) return;
        ranking_recorded = true;
        const int diff_val = int(difficulty);
        const std::string fallback = (dc4::get_language() == dc4::Language::Japanese)
            ? std::string("美春") : std::string(kCharNames[std::clamp(selected_char, 0, 2)]);
        const std::string default_name = sanitize_player_name(custom_player_name, fallback);
        const RankingEntry candidate{score, stage_index + 1, current_char_variant(), selected_partner, diff_val, default_name};
        pending_rank_pos = predict_ranking_index(candidate);
        pending_rank_active = (pending_rank_pos >= 0);
        if (pending_rank_active) pending_rank_entry = candidate;
    }

    void finalize_pending_ranking_default() {
        if (!pending_rank_active) return;
        last_recorded_rank_idx = insert_ranking_entry(pending_rank_entry);
        pending_rank_active = false;
        pending_rank_pos = -1;
    }

    void open_record_name_entry(Phase back_phase) {
        if (!pending_rank_active) return;
        name_return_phase = back_phase;
        const bool is_jp = (dc4::get_language() == dc4::Language::Japanese);
        const std::string fallback = is_jp ? std::string("美春") : std::string("MIHARU");
        name_draft = sanitize_player_name(custom_player_name, fallback);
        name_kb_tab = is_jp ? 0 : 3;
        name_kb_lower = false;
        name_kb_row = 0;
        name_kb_col = 0;
        phase = Phase::NameEntry;
        trigger_fade(180);
    }

    void open_ranking_view(int focus_idx = 0) {
        const int max_scroll = std::max(0, int(rankings.size()) - kRankingVisibleRows);
        ranking_scroll = std::clamp(focus_idx, 0, max_scroll);
        phase = Phase::Ranking;
    }

    void scroll_ranking(int delta) {
        const int max_scroll = std::max(0, int(rankings.size()) - kRankingVisibleRows);
        if (max_scroll <= 0) return;
        const int next = std::clamp(ranking_scroll + delta, 0, max_scroll);
        if (next != ranking_scroll) {
            ranking_scroll = next;
            queue_se(0);
        }
    }

    void commit_name_entry() {
        const std::string fallback = (dc4::get_language() == dc4::Language::Japanese)
            ? std::string("美春") : std::string("MIHARU");
        const std::string clean = sanitize_player_name(name_draft, fallback);
        custom_player_name = clean;
        if (pending_rank_active) {
            pending_rank_entry.name = clean;
            last_recorded_rank_idx = insert_ranking_entry(pending_rank_entry);
            pending_rank_active = false;
            pending_rank_pos = -1;
        }
        save_rankings();
        queue_se(edition == Edition::AfterBanana1 ? 2 : 1);
        const int focus_top = (last_recorded_rank_idx >= kRankingVisibleRows)
            ? (last_recorded_rank_idx - kRankingVisibleRows + 1) : 0;
        open_ranking_view(focus_top);
        trigger_fade(180);
    }

    void load_shared_assets() {
        load_bon_file("st/ally.bon", &ally_cfg);
        load_crx_file(root_dir, "grp/mg/fix1.CRX", &fix1);
        load_crx_file(root_dir, "grp/mg/fix2.CRX", &fix2);
        load_crx_file(root_dir, "grp/mg/mchar00.CRX", &ally_sheet);
        load_crx_file(root_dir, "grp/mg/face.CRX", &ranking_faces);

        if (edition == Edition::AfterBanana1) {
            load_crx_file(root_dir, "grp/mg/stage1/bg_stage.CRX", &opening_bg);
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

        load_crx_file(root_dir, "grp/mg/demo/opening_bg.CRX", &opening_bg);
        static constexpr const char* kOpCgs[8] = {
            "grp/mg/demo/opening_op1.CRX", "grp/mg/demo/opening_op2.CRX",
            "grp/mg/demo/opening_op3_1.CRX", "grp/mg/demo/opening_op3_2.CRX", "grp/mg/demo/opening_op3_3.CRX",
            "grp/mg/demo/opening_op4_1.CRX", "grp/mg/demo/opening_op4_2.CRX", "grp/mg/demo/opening_op4_3.CRX",
        };
        for (int i = 0; i < 8; ++i) load_crx_file(root_dir, kOpCgs[i], &opening_cgs[i]);
        load_crx_file(root_dir, "grp/mg/mhit.CRX", &mhit_mask);
        load_crx_file(root_dir, "grp/mg/title/title_bg.CRX", &title_bg);
        load_crx_file(root_dir, "grp/mg/title/title_text.CRX", &title_text);
        load_crx_file(root_dir, "grp/mg/select/select_bg.CRX", &select_bg);
        load_crx_file(root_dir, "grp/mg/select/select_00.CRX", &select_sheet);
        load_crx_file(root_dir, "grp/mg/select/select_ex.CRX", &select_arrows);
        load_crx_file(root_dir, "grp/mg/stage/select/stage_select_bg1.CRX", &stage_sel_bgs[0]);
        load_crx_file(root_dir, "grp/mg/stage/select/stage_select_bg2.CRX", &stage_sel_bgs[1]);
        load_crx_file(root_dir, "grp/mg/stage/select/stage_select_bg3.CRX", &stage_sel_bgs[2]);
        load_crx_file(root_dir, "grp/mg/stage/select/select.CRX", &stage_sel_cards);
        load_crx_file(root_dir, "grp/mg/stage/select/root_select1.CRX", &root_sel_base);
        load_crx_file(root_dir, "grp/mg/stage/select/root_select2.CRX", &root_sel_hi);
        load_crx_file(root_dir, "grp/mg/stage/select/root_select4.CRX", &root_sel_red);
        load_crx_file(root_dir, "grp/mg/partner_select/partner_select_bg.CRX", &partner_bg);
        load_crx_file(root_dir, "grp/mg/partner_select/partner_select.CRX", &partner_sheet);
        load_crx_file(root_dir, "grp/mg/partner.CRX", &partner_hud);
        load_crx_file(root_dir, "grp/mg/stage/common.CRX", &tama);
        load_crx_file(root_dir, "grp/mg/result/result_bg1.CRX", &result_bg);
        load_crx_file(root_dir, "grp/mg/over/gameover.CRX", &gameover_bg);
        load_crx_file(root_dir, "grp/mg/timeup.CRX", &timeover_img);
        load_crx_file(root_dir, "grp/mg/ed/ed_01.CRX", &ending_bg);
        load_crx_file(root_dir, "grp/mg/ranking/ranking_bg2.CRX", &ranking_bg);
        if (!ranking_bg.valid()) load_crx_file(root_dir, "grp/mg/ranking/ranking_bg1.CRX", &ranking_bg);
        load_crx_file(root_dir, "grp/mg/ranking/ranking_face.CRX", &ranking_faces);
        const std::string voice_path = dc4::resolve_asset(root_dir + "/voice.dat");
        if (dc4::asset_exists(voice_path)) voice_archive.open(voice_path);
    }

    void load_player_assets() {
        player_cfg = default_player_config();
        if (edition == Edition::AfterBanana1) {
            load_bon_file("st/init.bon", &player_cfg);
            player_cfg.suit_frames.clear();
            // Exact non-clipped Banana Suit Miharu rect in mg/mchar00.CRX (zero chroma green).
            player_cfg.suit_frames.push_back(kMiharuSuitRect);
            max_power = 200; // Authentic dcshoot.exe energy cap (0..200, starts at 100)
        } else {
            char bon_name[32];
            std::snprintf(bon_name, sizeof(bon_name), "st/init%02d.bon", current_char_variant());
            load_bon_file(bon_name, &player_cfg);
            // In init00..05.bon, p_gpos 0,6 is the actual shield suit sprite while 0,7 is only the curved flash arc.
            if (player_cfg.suit_frames.size() > 1) player_cfg.suit_frames.resize(1);
            const char* sp_files[3] = {
                "grp/mg/sp/sp00_suginami.CRX",
                "grp/mg/sp/sp01_yomi.CRX",
                "grp/mg/sp/sp02_tomomiku.CRX",
            };
            load_crx_file(root_dir, sp_files[std::clamp(selected_partner, 0, 2)], &sp_cutin);
            char ed_name[32];
            std::snprintf(ed_name, sizeof(ed_name), "grp/mg/ed/ed_%02d.CRX", std::clamp(selected_char, 0, 2) + 1);
            load_crx_file(root_dir, ed_name, &ending_bg);
            max_power = 200; // Authentic dcshoot2.exe 0x407814 unified Power/Bomb bar cap (0..200)
        }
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
            const auto& meta = current_stage_meta();
            std::snprintf(buf, sizeof(buf), "grp/mg/stage%d/bg_stage.CRX", num);
            load_crx_file(root_dir, buf, &stage_art.bg);
            for (int f = 0; f < meta.body_pose_count; ++f) {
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
            if (meta.prop_file_idx >= 0) {
                std::snprintf(buf, sizeof(buf), "grp/mg/stage%d/%02d.CRX", num, meta.prop_file_idx);
                load_crx_file(root_dir, buf, &stage_art.prop);
            }
            return;
        }

        const auto& meta = current_stage_meta();
        const int bg_num = std::min(num, 13);
        std::snprintf(buf, sizeof(buf), "grp/mg/stage/%02d/bg_%02d.CRX", bg_num, bg_num);
        load_crx_file(root_dir, buf, &stage_art.bg);
        for (int f = 1; f <= meta.body_pose_count; ++f) {
            Image pose, mask, flash;
            std::snprintf(buf, sizeof(buf), "grp/mg/stage/%02d/%02d_%02d.CRX", num, num, f);
            if (!load_crx_file(root_dir, buf, &pose)) break;
            std::snprintf(buf, sizeof(buf), "grp/mg/stage/%02d/%02d_%02dm.CRX", num, num, f);
            if (!load_crx_file(root_dir, buf, &mask)) continue;
            std::snprintf(buf, sizeof(buf), "grp/mg/stage/%02d/%02d_%02dw.CRX", num, num, f);
            load_crx_file(root_dir, buf, &flash);
            stage_art.poses.push_back(std::move(pose));
            stage_art.masks.push_back(std::move(mask));
            stage_art.flashes.push_back(std::move(flash));
        }
        if (meta.prop_file_idx > 0) {
            std::snprintf(buf, sizeof(buf), "grp/mg/stage/%02d/%02d_%02d.CRX", num, num, meta.prop_file_idx);
            load_crx_file(root_dir, buf, &stage_art.prop);
        }
    }

    void enter_opening() {
        phase = Phase::Opening;
        scroll_y = 480.0f;
        story_lang = dc4::get_language();
        pointer_down = false;
        dragging_player = false;
        seed_sakura_petals(22);
        trigger_fade(320);
        queue_bgm("music/05.pcm");
    }

    void enter_title() {
        if (phase != Phase::Opening) queue_bgm("music/05.pcm");
        phase = Phase::Title;
        menu_cursor = 0;
        pointer_down = false;
        dragging_player = false;
        trigger_fade(260);
    }

    void enter_difficulty_select() {
        phase = Phase::DifficultySelect;
        menu_cursor = int(difficulty);
        pointer_down = false;
        trigger_fade(200);
    }

    void start_new_run() {
        load_player_assets();
        stage_index = 0;
        route_col = 0;
        route_row = 0;
        route_cursor = 0;
        route_path_rows[0] = 0;
        score = 0;
        items_collected = 0;
        lives = diff_spec().lives;
        weapon_level = 0;
        atk_bonus_level = 0;
        hyper_fire_ms = 0;
        power = 100;
        energy_f = 100.0f;
        bomb_charge = 0;
        suit_mode = false;
        fire_held = false;
        manual_fire_burst_ms = 0;
        ranking_recorded = false;
        last_recorded_rank_idx = -1;
        pending_rank_active = false;
        pending_rank_pos = -1;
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
        sp_shark_x = -520.0f;
        suit_mode = false;
        fire_held = false;
        manual_fire_burst_ms = 0;
        miharu_eat_ms = 0;
        hyper_fire_ms = 0;
        impact_burst_ms = 0;
        boss_bomb_gauge = 0.0f;
        boss_bomb_detonated = false;
        boss_bomb_drain_ms = 0;
        partner_flash_ms = 0;
        laser_mega = false;
        laser_lightning = false;
        energy_f = std::max(energy_f, 100.0f);
        power = int(std::lround(energy_f));
        sp_stock = (edition == Edition::AfterBanana2 && selected_partner == 2) ? 3 : 0;

        // Authentic PC dcshoot2.exe 0x413569 boss base HP: (7 - partner) * 500 -> 3500 / 3000 / 2500
        int base_hp = meta.hp;
        if (edition == Edition::AfterBanana2) {
            base_hp = (7 - std::clamp(selected_partner, 0, 2)) * 500;
            if (stage_index == 13) base_hp += 500;
        }
        boss_max_hp = std::max(100, int(std::lround(float(base_hp) * enemy_hp_multiplier())));
        boss_hp = boss_max_hp;
        boss_x = float(kNativeW + 10);
        const int bw = stage_art.poses.empty() ? 220 : stage_art.poses[0].w;
        boss_target_x = float(std::clamp(kNativeW - bw + 20, 275, 420));
        boss_y = (edition == Edition::AfterBanana2) ? 0.0f : 12.0f;
        boss_vy = ((edition == Edition::AfterBanana2 ? 0.72f : 1.15f) + 0.08f * float(route_col)) * enemy_spd_multiplier();
        boss_pose = 0;
        boss_pose_ms = 0;
        boss_cry_ms = 0;
        boss_flash_ms = 0;
        boss_fire_ms = 1000;
        boss_wave = 0;
        laser_charge_ms = 0;

        combo_dmg = 0;
        combo_hits = 0;
        combo_timer_ms = 0;
        total_stage_dmg = 0;
        stagger_dmg = 0;

        ally_active = false;
        ally_state = 0;
        ally_spawn_ms = 6500;
        ally_dropped = false;
        stage_time_ms = kStageDurationMs;
        time_over = false;
        player_shots.clear();
        enemy_bullets.clear();
        items.clear();
        explosions.clear();
        dmg_popups.clear();
        seed_sakura_petals(32);

        phase = Phase::StageIntro;
        phase_timer_ms = 2100;
        trigger_fade(280);
        if (edition == Edition::AfterBanana2) {
            queue_boss_voice(stage_index, 1);
            queue_se(10);
        }
        if (stage_index + 1 == stage_count()) queue_bgm("music/19.pcm");
        else if (stage_index % 3 == 2) queue_bgm("music/14.pcm");
        else if (edition == Edition::AfterBanana2 && stage_index % 3 == 1) queue_bgm("music/01.pcm");
        else queue_bgm("music/11.pcm");
    }

    void spawn_player_shots() {
        const int wlv = std::clamp(weapon_level, 0, 2);
        const int reload = (wlv < int(player_cfg.weapons.size()))
            ? player_cfg.weapons[size_t(wlv)].reload_ms : 300;
        const float spd = (wlv < int(player_cfg.weapons.size()))
            ? float(player_cfg.weapons[size_t(wlv)].speed) * 0.65f : 10.5f;

        int dmg = 0;
        if (edition == Edition::AfterBanana1) {
            static constexpr int kBaseWpnDmg[3] = {6, 12, 18};
            dmg = std::max(1, int(std::lround(float(kBaseWpnDmg[wlv]) * player_dmg_multiplier())));
            fire_cooldown_ms = std::max(150, reload);
        } else {
            // Authentic dcshoot2.exe 0x4047f6: (weapon_base + atk_bonus_level) * 3, scaled by partner & difficulty
            static constexpr int kAb2Base[3] = {5, 8, 11};
            int raw_dmg = (kAb2Base[wlv] + atk_bonus_level) * 3;
            if (selected_partner == 1) raw_dmg = (raw_dmg * 13) / 10; // Koyomi +30% ATK passive
            dmg = std::max(1, int(std::lround(float(raw_dmg) * player_dmg_multiplier())));
            int cd = std::max(130, reload - 30);
            if (hyper_fire_ms > 0) cd = std::max(90, (cd * 65) / 100);
            fire_cooldown_ms = cd;
        }

        const float sx = px + 44.0f;
        const float sy = py + 20.0f;

        if (edition == Edition::AfterBanana1 && wlv == 2) {
            player_shots.push_back({sx, sy, spd, 0.0f, dmg, wlv, 0, false});
            player_shots.push_back({sx, sy - 10.0f, spd * 0.96f, -2.35f, dmg, wlv, 0, false});
            player_shots.push_back({sx, sy + 10.0f, spd * 0.96f, 2.35f, dmg, wlv, 0, false});
        } else if (edition == Edition::AfterBanana2 && selected_char == 0 && wlv == 2) {
            // Miharu Lv3 Banana Bunch: 3-way spread
            player_shots.push_back({sx, sy, spd, 0.0f, dmg, wlv, 0, false});
            player_shots.push_back({sx, sy - 10.0f, spd * 0.95f, -2.3f, dmg, wlv, 0, false});
            player_shots.push_back({sx, sy + 10.0f, spd * 0.95f, 2.3f, dmg, wlv, 0, false});
        } else if (edition == Edition::AfterBanana2 && selected_char == 1) {
            // Izumiko: Lv1 twin salmon roe, Lv2 giant salmon (high dmg), Lv3 splitting onigiri
            if (wlv == 0) {
                player_shots.push_back({sx, sy - 6.0f, spd * 1.1f, -0.5f, dmg, wlv, 0, false});
                player_shots.push_back({sx, sy + 10.0f, spd * 1.1f, 0.5f, dmg, wlv, 0, false});
            } else if (wlv == 1) {
                player_shots.push_back({sx, sy - 14.0f, spd * 0.92f, 0.0f, (dmg * 15) / 10, wlv, 0, false});
            } else {
                player_shots.push_back({sx, sy - 6.0f, spd * 0.95f, 0.0f, (dmg * 12) / 10, wlv, 0, false});
            }
        } else if (edition == Edition::AfterBanana2 && selected_char == 2) {
            // Sakura: Lv1 fast mochi, Lv2 2-way senbei, Lv3 3-way dorayaki
            if (wlv == 0) {
                player_shots.push_back({sx, sy, spd * 1.08f, 0.0f, dmg, wlv, 0, false});
            } else if (wlv == 1) {
                player_shots.push_back({sx, sy - 10.0f, spd, -1.75f, dmg, wlv, 0, false});
                player_shots.push_back({sx, sy + 10.0f, spd, 1.75f, dmg, wlv, 0, false});
            } else {
                player_shots.push_back({sx, sy, spd, 0.0f, dmg, wlv, 0, false});
                player_shots.push_back({sx, sy - 12.0f, spd * 0.95f, -2.5f, dmg, wlv, 0, false});
                player_shots.push_back({sx, sy + 12.0f, spd * 0.95f, 2.5f, dmg, wlv, 0, false});
            }
        } else {
            player_shots.push_back({sx, sy, spd, 0.0f, dmg, wlv, 0, false});
        }
        queue_se(edition == Edition::AfterBanana1 ? (wlv == 1 ? 3 : 2) : (wlv == 2 ? 2 : 1));
    }

    bool can_trigger_special() const {
        if (phase != Phase::Playing || sp_active_ms > 0) return false;
        if (edition == Edition::AfterBanana1) return energy_f >= 100.0f;
        if (selected_partner == 2) return sp_stock > 0; // Tomomiku uses 3 free stage bombs
        return energy_f >= 100.0f; // Authentic dcshoot2.exe 0x403968: Suginami/Koyomi bomb costs 100 Power (max 200)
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
        queue_se(6);
    }

    void trigger_special() {
        if (!can_trigger_special()) return;
        if (edition == Edition::AfterBanana1) {
            energy_f = std::max(0.0f, energy_f - 100.0f);
            power = int(std::lround(energy_f));
            sp_active_ms = 1250;
            sp_shark_x = -(sp_cutin.valid() ? float(sp_cutin.w) : 518.0f);
            player_invuln_ms = std::max(player_invuln_ms, 1800);
            laser_charge_ms = 0;

            for (size_t i = 0; i < enemy_bullets.size(); ++i) {
                if (i % 3 == 0) explosions.push_back({enemy_bullets[i].x, enemy_bullets[i].y, 0, 260, false});
            }
            score += int(enemy_bullets.size()) * 10;
            enemy_bullets.clear();

            const int sp_dmg = std::max(100, int(std::lround(500.0f * player_dmg_multiplier())));
            damage_boss(sp_dmg, boss_x + 120.0f, boss_y + 180.0f, true, 2, true);
            queue_se(14);
            return;
        }

        if (selected_partner == 2) {
            --sp_stock;
            partner_flash_ms = 1500; // Authentic dcshoot2.exe 0x4079b0 (0x5dc ms cheering frame)
        } else {
            energy_f = std::max(0.0f, energy_f - 100.0f);
            power = int(std::lround(energy_f));
        }
        sp_active_ms = 1400;
        laser_charge_ms = 0;
        const bool is_suginami = (selected_partner == 0);
        const bool is_koyomi = (selected_partner == 1);
        const bool is_tomomiku = (selected_partner == 2);
        player_invuln_ms = std::max(player_invuln_ms, is_tomomiku ? 3200 : 1800);
        for (const auto& b : enemy_bullets) {
            explosions.push_back({b.x, b.y, 0, 260, false});
        }
        const int clear_pts = is_suginami ? 250 : 150;
        score += int(enemy_bullets.size()) * clear_pts;
        enemy_bullets.clear();

        // Authentic dcshoot2.exe 0x4037c9 & 0x403923 partner skill effects:
        // 0=Suginami: fills Top-Right Boss Bomb gauge straight to 160 (instant Boss Stagger Detonation!) + score burst
        // 1=Koyomi: +1 permanent ATK level (up to 10) + heavy direct boss strike
        // 2=Tomomiku: 3 free bombs/stage + 3.2s invuln + 4.5s hyper-fire overdrive
        if (is_suginami) {
            boss_bomb_gauge = 160.0f;
            boss_bomb_detonated = true;
            boss_bomb_drain_ms = 0;
            if (stage_art.poses.size() > 1) { boss_pose = 1; boss_cry_ms = 1200; boss_pose_ms = 1200; }
        } else if (is_koyomi) {
            atk_bonus_level = std::min(10, atk_bonus_level + 1);
        } else if (is_tomomiku) {
            hyper_fire_ms = 4500;
        }
        const float base_sp_dmg = is_koyomi ? 620.0f : (is_tomomiku ? 320.0f : 480.0f);
        const int dmg = std::max(100, int(std::lround(base_sp_dmg * player_dmg_multiplier())));
        damage_boss(dmg, boss_x + 120.0f, boss_y + 180.0f, true, 2, true);
        queue_partner_voice(selected_partner, true);
        queue_se(7);
    }

    int boss_hp_phase() const {
        if (boss_max_hp <= 0) return 0;
        const int pct = (boss_hp * 100) / boss_max_hp;
        if (stage_index == 1) return pct > 66 ? 0 : (pct > 33 ? 1 : 2);
        return pct < 50 ? 1 : 0;
    }

    void set_boss_pose_safe(int pose, int duration_ms) {
        if (stage_art.poses.empty() || boss_cry_ms > 0) return;
        boss_pose = std::clamp(pose, 0, int(stage_art.poses.size()) - 1);
        boss_pose_ms = duration_ms;
    }

    void spawn_nemu_attack(float ox, float oy, float dx, float dy, float base_spd, int hp_phase) {
        const int slot = boss_wave % 5;
        if (slot == 1) {
            // Telegraphed Bell Laser from neck bell
            laser_charge_ms = 620;
            laser_charge_y = std::clamp(boss_y + 260.0f, 140.0f, 360.0f);
            laser_charge_pose = 2;
            set_boss_pose_safe(2, 1100);
            queue_se(12);
            return;
        }
        if (slot == 2) {
            // Giant Green Dictionary Book lobbed across the arena (stage1/03.CRX!)
            const float throw_vx = -base_spd * 1.15f;
            const float throw_vy = -5.2f;
            enemy_bullets.push_back({ox - 10.0f, oy - 20.0f, throw_vx, throw_vy, 42.0f, 8, 0, 7500, 0.16f, 0.0f, 0.0f});
            set_boss_pose_safe(2, 700);
            queue_se(15);
            return;
        }
        if (slot == 3) {
            // Expanding purple energy ring burst (fix1 rings!)
            const float aim = std::atan2(dy, dx);
            const int count = hp_phase > 0 ? 3 : 2;
            for (int i = 0; i < count; ++i) {
                const float ang = aim + float(i - count / 2) * 0.28f;
                enemy_bullets.push_back({ox, oy, std::cos(ang) * base_spd * 1.1f, std::sin(ang) * base_spd * 1.1f,
                                         20.0f, 7, 0, 6500, 0.0f, 0.0f, 0.0f});
            }
            set_boss_pose_safe(2, 550);
            queue_se(11);
            return;
        }
        // Aimed sakura petal fan (denser in Phase 2)
        const int half = hp_phase > 0 ? 2 : 1;
        const float aim = std::atan2(dy, dx);
        for (int i = -half; i <= half; ++i) {
            const float ang = aim + float(i) * 0.22f;
            enemy_bullets.push_back({ox, oy, std::cos(ang) * base_spd, std::sin(ang) * base_spd,
                                     9.0f, 0, 0, 7000, 0.0f, 0.0f, 0.0f});
        }
        set_boss_pose_safe(2, 480);
        queue_se(10);
    }

    void spawn_moe_attack(float ox, float oy, float dx, float dy, float base_spd, int hp_phase) {
        const int slot = boss_wave % 4;
        if (slot == 1) {
            // Sleep bubble pose (04.CRX): drifting notes & soft blossoms
            set_boss_pose_safe(4, 1500);
            const int cnt = 4 + hp_phase * 2;
            for (int i = 0; i < cnt; ++i) {
                const float ang = 2.4f + float(i) * (1.5f / float(std::max(1, cnt - 1)));
                enemy_bullets.push_back({ox, oy, std::cos(ang) * base_spd * 0.85f, std::sin(ang) * base_spd * 0.85f,
                                         10.0f, (i & 1) ? 1 : 6, 0, 7500, 0.0f, 1.4f, float(i) * 0.9f});
            }
            queue_se(11);
            return;
        }
        // Mokugyo drumming (poses 2 <-> 3): spinning Oden skewers & music notes
        set_boss_pose_safe((boss_wave & 1) ? 2 : 3, 620);
        const int count = 3 + hp_phase;
        const float aim = std::atan2(dy, dx);
        for (int i = 0; i < count; ++i) {
            const float spread = (float(i) - float(count - 1) * 0.5f) * 0.24f;
            const int st = (slot == 2) ? 1 : 2; // Oden skewers or notes
            enemy_bullets.push_back({ox, oy, std::cos(aim + spread) * base_spd, std::sin(aim + spread) * base_spd,
                                     13.0f, st, 0, 7000, 0.0f, 0.0f, 0.0f});
        }
        queue_se(10);
    }

    void spawn_kotori_attack(float ox, float oy, float dx, float dy, float base_spd, int hp_phase) {
        const int slot = boss_wave % 4;
        if (slot == 2) {
            // Buried in Love Letters (pose 3): radial love-letter burst!
            set_boss_pose_safe(3, 1200);
            const int cnt = hp_phase > 0 ? 7 : 5;
            for (int i = 0; i < cnt; ++i) {
                const float ang = 2.15f + float(i) * (2.0f / float(cnt - 1));
                enemy_bullets.push_back({ox, oy, std::cos(ang) * base_spd * 0.95f, std::sin(ang) * base_spd * 0.95f,
                                         12.0f, 3, 0, 7200, 0.0f, 0.0f, 0.0f});
            }
            queue_se(11);
            return;
        }
        // Singing pose (pose 2): sweeping sine-wave golden music notes + aimed letters
        set_boss_pose_safe(2, 650);
        const float aim = std::atan2(dy, dx);
        const int half = hp_phase > 0 ? 2 : 1;
        for (int i = -half; i <= half; ++i) {
            const float ang = aim + float(i) * 0.18f;
            const int st = (slot == 0) ? 1 : 3;
            enemy_bullets.push_back({ox, oy, std::cos(ang) * base_spd * 1.05f, std::sin(ang) * base_spd * 1.05f,
                                     11.0f, st, 0, 7000, 0.0f, st == 1 ? 1.8f : 0.0f, float(i) * 1.1f});
        }
        queue_se(10);
    }

    void spawn_mako_attack(float ox, float oy, float dx, float dy, float base_spd, int hp_phase) {
        const int slot = boss_wave % 4;
        if (slot == 1) {
            // Star-Eye Charge (pose 3) -> Horizontal Laser!
            laser_charge_ms = 600;
            laser_charge_y = std::clamp(py + 28.0f, 95.0f, 385.0f);
            laser_charge_pose = 3;
            set_boss_pose_safe(3, 1050);
            queue_se(12);
            return;
        }
        if (slot == 2) {
            // Furious Punch (poses 4/5) -> Giant Flying Fist (stage4/06.CRX)!
            set_boss_pose_safe(hp_phase > 0 ? 5 : 4, 750);
            const float fy = std::clamp(py + 24.0f, 80.0f, 390.0f);
            enemy_bullets.push_back({ox - 20.0f, fy, -base_spd * 2.15f, 0.0f, 36.0f, 8, 0, 5000, 0.0f, 0.0f, 0.0f});
            queue_se(15);
            return;
        }
        if (slot == 3) {
            // Flute Solo (pose 2) -> Rapid Music Note wave!
            set_boss_pose_safe(2, 700);
            const float aim = std::atan2(dy, dx);
            const int half = hp_phase > 0 ? 2 : 1;
            for (int i = -half; i <= half; ++i) {
                const float ang = aim + float(i) * 0.16f;
                enemy_bullets.push_back({ox, oy, std::cos(ang) * base_spd * 1.15f, std::sin(ang) * base_spd * 1.15f,
                                         11.0f, 1, 0, 6800, 0.0f, 1.3f, float(i)});
            }
            queue_se(10);
            return;
        }
        // Arcing gravity Cat-Food Cans
        set_boss_pose_safe(0, 520);
        const int cnt = hp_phase > 0 ? 4 : 3;
        for (int i = 0; i < cnt; ++i) {
            enemy_bullets.push_back({ox, oy - 30.0f, -base_spd * (0.75f + 0.22f * float(i)), -4.2f - float(i) * 0.6f,
                                     13.0f, 4, 0, 7200, 0.17f, 0.0f, 0.0f});
        }
        queue_se(11);
    }

    void spawn_sakura_attack(float ox, float oy, float dx, float dy, float base_spd, int hp_phase) {
        const int slot = boss_wave % 5;
        if (slot == 1) {
            // Gravity arc barrage (0x40839D: upward toss with gravity pull!)
            set_boss_pose_safe(2, 750);
            const int cnt = hp_phase > 0 ? 5 : 4;
            for (int i = 0; i < cnt; ++i) {
                enemy_bullets.push_back({ox, oy - 20.0f, -(2.4f + float(i) * 1.1f) * enemy_spd_multiplier(),
                                         -5.5f - float(i) * 0.45f, 12.0f, (i & 1) ? 4 : 6, 0, 7500, 0.19f, 0.0f, 0.0f});
            }
            queue_se(12);
            return;
        }
        if (slot == 2) {
            // Giant Sakura Tree Branch throw (stage5/04.CRX)!
            set_boss_pose_safe(2, 800);
            const float by = std::clamp(py + 22.0f, 85.0f, 385.0f);
            enemy_bullets.push_back({ox - 16.0f, by, -base_spd * 1.85f, 0.0f, 34.0f, 8, 0, 5500, 0.0f, 0.0f, 0.0f});
            queue_se(15);
            return;
        }
        if (slot == 3) {
            // Miniature Sakura teleport (pose 3) + dense blossom spiral!
            set_boss_pose_safe(3, 1300);
            const int cnt = hp_phase > 0 ? 8 : 6;
            for (int i = 0; i < cnt; ++i) {
                const float ang = 2.0f + float(i) * (2.3f / float(cnt - 1));
                enemy_bullets.push_back({ox, oy, std::cos(ang) * base_spd * 1.05f, std::sin(ang) * base_spd * 1.05f,
                                         10.0f, 6, 0, 7200, 0.0f, 0.0f, 0.0f});
            }
            queue_se(11);
            return;
        }
        if (slot == 4 && hp_phase > 0) {
            // Phase 2 Sakura Magic Beam!
            laser_charge_ms = 560;
            laser_charge_y = std::clamp(py + 28.0f, 95.0f, 385.0f);
            laser_charge_pose = 2;
            set_boss_pose_safe(2, 1000);
            queue_se(12);
            return;
        }
        // Blossom + petal aimed crossfire
        set_boss_pose_safe(2, 600);
        const float aim = std::atan2(dy, dx);
        const int half = hp_phase > 0 ? 2 : 1;
        for (int i = -half; i <= half; ++i) {
            const float ang = aim + float(i) * 0.20f;
            enemy_bullets.push_back({ox, oy, std::cos(ang) * base_spd * 1.1f, std::sin(ang) * base_spd * 1.1f,
                                     10.0f, (i & 1) ? 0 : 6, 0, 7000, 0.0f, 0.0f, 0.0f});
        }
        queue_se(10);
    }

    void spawn_ab2_boss_attack(float ox, float oy, float dx, float dy, float base_spd, int hp_phase) {
        const float aim = std::atan2(dy, dx);
        const int pose_cnt = int(stage_art.poses.size());
        const auto attack_pose = [&](int want) {
            return pose_cnt > 2 ? std::clamp(want, 2, pose_cnt - 1) : 0;
        };

        // Authentic dcshoot2.exe 0x414d30: Top-Right Boss Bomb Enrage ([0x637dd4]) switches Boss
        // from Normal Attacks (0..2) into Angry Super Attacks (3..4: beams, lightning, heavy spirals)!
        if (boss_bomb_detonated) {
            const int angry_slot = boss_wave % 2;
            if (angry_slot == 0) {
                const bool is_final = (stage_index == 1 || stage_index == 3 || stage_index == 9 || stage_index >= 12);
                const bool use_lightning = (stage_index == 12 || stage_index == 8 || stage_index == 6);
                laser_charge_ms = std::max(440, 620 - route_col * 30);
                laser_mega = is_final;
                laser_lightning = use_lightning && !is_final;
                laser_charge_y = std::clamp(py + 28.0f, 100.0f, 380.0f);
                laser_lightning_x = std::clamp(px + 32.0f, 44.0f, 360.0f);
                laser_charge_pose = attack_pose(2);
                set_boss_pose_safe(laser_charge_pose, 1100);
                queue_se(8);
                return;
            }
            // Angry dense ring + blossom spiral + prop throw
            const int cnt = 5 + hp_phase * 2;
            for (int i = 0; i < cnt; ++i) {
                const float ang = 2.1f + float(i) * (2.1f / float(std::max(1, cnt - 1)));
                enemy_bullets.push_back({ox, oy, std::cos(ang) * base_spd * 1.12f, std::sin(ang) * base_spd * 1.12f,
                                         9.5f, (i & 1) ? 6 : 7, 0, 7000, 0.0f, 0.0f, 0.0f});
            }
            if (stage_art.prop.valid()) {
                enemy_bullets.push_back({ox - 16.0f, std::clamp(py + 24.0f, 85.0f, 380.0f),
                                         -base_spd * 1.35f, -3.2f, 32.0f, 8, 0, 6800, 0.14f, 0.0f, 0.0f});
            }
            set_boss_pose_safe(attack_pose(3), 850);
            queue_se(7);
            return;
        }

        // Normal Mode (0..2): Readable, character-authentic patterns matching PC video & dcshoot2.exe!
        const int slot = boss_wave % 3;
        if (stage_index == 4 || stage_index == 2 || stage_index == 5) {
            // Moe (Mokugyo drumming!), Kotori (Singing), Mako (Flute): rhythmic golden music notes + stage prop
            if (slot == 2 && stage_art.prop.valid()) {
                const float vy = (stage_index == 5) ? 0.0f : -3.8f;
                const float grav = (stage_index == 5) ? 0.0f : 0.14f;
                enemy_bullets.push_back({ox - 12.0f, std::clamp(py + 20.0f, 90.0f, 360.0f),
                                         -base_spd * (stage_index == 5 ? 1.85f : 1.15f), vy, 30.0f, 8, 0, 6500, grav, 0.0f, 0.0f});
                set_boss_pose_safe(attack_pose(4), 850);
                queue_se(7);
                return;
            }
            const int cnt = (slot == 0) ? 3 : (4 + hp_phase);
            for (int i = 0; i < cnt; ++i) {
                const float spread = (float(i) - float(cnt - 1) * 0.5f) * 0.24f;
                const int st = (slot == 0 || stage_index == 4) ? 1 : 6; // Golden music notes / blossoms
                enemy_bullets.push_back({ox, oy, std::cos(aim + spread) * base_spd * 0.92f,
                                         std::sin(aim + spread) * base_spd * 0.92f,
                                         10.0f, st, 0, 7500, 0.0f, st == 1 ? 1.55f : 0.0f, float(i) * 0.85f});
            }
            set_boss_pose_safe(attack_pose((boss_wave & 1) ? 2 : 3), 850);
            queue_se(10);
            return;
        }
        if (slot == 1 && stage_art.prop.valid()) {
            // Signature throwable stage prop (Nemu's Dictionary, Sakura's Branch, Izumiko's Bear prop, etc.)
            enemy_bullets.push_back({ox - 10.0f, oy - 20.0f, -base_spd * 1.18f, -4.4f,
                                     34.0f, 8, 0, 7200, 0.15f, 0.0f, 0.0f});
            set_boss_pose_safe(attack_pose(2), 820);
            queue_se(7);
            return;
        }
        if (slot == 2) {
            // Expanding purple energy rings OR arcing gravity orbs
            const bool rings = (stage_index == 0 || stage_index == 3 || stage_index == 8 || stage_index == 9);
            if (rings) {
                const int cnt = 2 + hp_phase;
                for (int i = 0; i < cnt; ++i) {
                    const float ang = aim + (float(i) - float(cnt - 1) * 0.5f) * 0.28f;
                    enemy_bullets.push_back({ox, oy, std::cos(ang) * base_spd * 1.05f, std::sin(ang) * base_spd * 1.05f,
                                             17.0f, 7, 0, 6800, 0.0f, 0.0f, 0.0f});
                }
            } else {
                const int cnt = 3 + hp_phase * 2;
                for (int i = 0; i < cnt; ++i) {
                    enemy_bullets.push_back({ox, oy - 16.0f, -(2.2f + float(i) * 0.8f) * enemy_spd_multiplier(),
                                             -4.4f - float(i) * 0.35f, 7.5f, 4, 0, 7500, 0.15f, 0.0f, 0.0f});
                }
            }
            set_boss_pose_safe(attack_pose(3), 760);
            queue_se(10);
            return;
        }
        // Clean aimed Sakura Petal / Blossom fan
        const int half = (hp_phase > 0 || route_col >= 3) ? 2 : 1;
        for (int i = -half; i <= half; ++i) {
            const float ang = aim + float(i) * 0.22f;
            const int style = (i & 1) ? 0 : 6;
            enemy_bullets.push_back({ox, oy, std::cos(ang) * base_spd, std::sin(ang) * base_spd,
                                     style == 0 ? 6.0f : 9.0f, style, 0, 7200, 0.0f, 0.0f, 0.0f});
        }
        set_boss_pose_safe(attack_pose(2), 720);
        queue_se(3);
    }

    void spawn_boss_attack() {
        const auto& meta = current_stage_meta();
        const float ox = boss_x + 64.0f;
        const float oy = std::clamp(boss_y + 160.0f + float((next_rand() % 140) - 70), 70.0f, 410.0f);
        const float dx = (px + 32.0f) - ox;
        const float dy = (py + 32.0f) - oy;
        const float base_spd = (3.1f + 0.18f * float(edition == Edition::AfterBanana2 ? route_col : stage_index)) * enemy_spd_multiplier();
        const int hp_phase = boss_hp_phase();

        ++boss_wave;
        if (edition == Edition::AfterBanana1) {
            switch (meta.pattern) {
            case 0: spawn_nemu_attack(ox, oy, dx, dy, base_spd, hp_phase); break;
            case 1: spawn_moe_attack(ox, oy, dx, dy, base_spd, hp_phase); break;
            case 2: spawn_kotori_attack(ox, oy, dx, dy, base_spd, hp_phase); break;
            case 3: spawn_mako_attack(ox, oy, dx, dy, base_spd, hp_phase); break;
            default: spawn_sakura_attack(ox, oy, dx, dy, base_spd, hp_phase); break;
            }
            const int base_iv = std::max(640, int(1280.0f / enemy_spd_multiplier()) - hp_phase * 140);
            boss_fire_ms = base_iv + int(next_rand() % 320);
            return;
        }

        spawn_ab2_boss_attack(ox, oy, dx, dy, base_spd, hp_phase);
        const int pace = boss_bomb_detonated ? 980 : 1380;
        const int base_iv = std::max(580, int(float(pace) / enemy_spd_multiplier()) - hp_phase * 120);
        boss_fire_ms = base_iv + int(next_rand() % 280);
    }

    // Exact PC mhit.CRX pixel hitbox (64x64 mask: black pixels x=22..45, y=20..46)
    bool player_mhit_pixel(int lx, int ly) const {
        if (lx < 0 || ly < 0 || lx >= 64 || ly >= 64) return false;
        if (mhit_mask.valid() && lx < mhit_mask.w && ly < mhit_mask.h) {
            const uint8_t* p = mhit_mask.rgba.data() + (size_t(ly) * mhit_mask.w + size_t(lx)) * 4;
            return p[0] < 240 || p[1] < 240 || p[2] < 240;
        }
        return lx >= 22 && lx <= 45 && ly >= 20 && ly <= 46;
    }

    bool player_hits_circle(float cx, float cy, float radius) const {
        if (suit_mode) {
            return std::hypot(cx - (px + 32.0f), cy - (py + 32.0f)) <= (radius + 26.0f);
        }
        // Tight AABB early-out against mhit core (x=22..45, y=20..46)
        const float min_x = px + 22.0f, max_x = px + 45.0f;
        const float min_y = py + 20.0f, max_y = py + 46.0f;
        const float near_x = std::clamp(cx, min_x, max_x);
        const float near_y = std::clamp(cy, min_y, max_y);
        if (std::hypot(cx - near_x, cy - near_y) > radius) return false;
        if (edition != Edition::AfterBanana2 || !mhit_mask.valid()) return true;
        // Sample the nearest mask pixel inside mhit.CRX for pixel-true PC edge feel
        const int lx = std::clamp(int(std::lround(near_x - px)), 0, 63);
        const int ly = std::clamp(int(std::lround(near_y - py)), 0, 63);
        return player_mhit_pixel(lx, ly) || player_mhit_pixel(33, 33);
    }

    bool player_hits_rect(float rx0, float ry0, float rx1, float ry1) const {
        const float px0 = suit_mode ? (px + 6.0f) : (px + 22.0f);
        const float px1 = suit_mode ? (px + 58.0f) : (px + 45.0f);
        const float py0 = suit_mode ? (py + 6.0f) : (py + 20.0f);
        const float py1 = suit_mode ? (py + 58.0f) : (py + 46.0f);
        return px0 <= rx1 && px1 >= rx0 && py0 <= ry1 && py1 >= ry0;
    }

    bool player_touches_boss() const {
        if (edition != Edition::AfterBanana2 || suit_mode || stage_art.poses.empty()) return false;
        const size_t idx = size_t(std::clamp(boss_pose, 0, int(stage_art.poses.size()) - 1));
        if (idx >= stage_art.masks.size() || !stage_art.masks[idx].valid()) return false;
        const Image& mask = stage_art.masks[idx];
        const int x0 = std::max(0, int(px + 22.0f - boss_x));
        const int y0 = std::max(0, int(py + 20.0f - boss_y));
        const int x1 = std::min(mask.w - 1, int(px + 45.0f - boss_x));
        const int y1 = std::min(mask.h - 1, int(py + 46.0f - boss_y));
        if (x0 > x1 || y0 > y1) return false;
        // Exact dcshoot2.exe 0x41df50: non-0xFF in boss mask overlapping black pixel in mhit.CRX
        for (int my = y0; my <= y1; my += 3) {
            for (int mx = x0; mx <= x1; mx += 3) {
                const int lx = int(boss_x + float(mx) - px);
                const int ly = int(boss_y + float(my) - py);
                if (!player_mhit_pixel(lx, ly)) continue;
                const uint8_t* bp = mask.rgba.data() + (size_t(my) * mask.w + size_t(mx)) * 4;
                if (bp[0] < 245 || bp[1] < 245 || bp[2] < 245) return true;
            }
        }
        return false;
    }

    // Authentic PC boss mask decoder:
    // AfterBanana1 (dcshoot.exe 0x409130): 0=miss, 1=body(0,0,0), 2=crit(128,128,128), 3=special(100,100,100)
    // AfterBanana2 (dcshoot2.exe 0x41de90): scans full shot bbox; 2=red weakpoint(128,128,128),
    // 1=green face weakpoint(0,0,0); gray body (200,200,200) lets shots pass to weakpoints!
    int hit_boss_zone(float sx, float sy, float sw = 24.0f, float sh = 24.0f) const {
        if (stage_art.poses.empty()) {
            const float cx = sx + sw * 0.5f, cy = sy + sh * 0.5f;
            const bool inside = cx >= boss_x && cx <= boss_x + 220.0f && cy >= boss_y && cy <= boss_y + 380.0f;
            if (!inside) return 0;
            return (cy >= boss_y + 60.0f && cy <= boss_y + 160.0f) ? 2 : 1;
        }
        const size_t idx = size_t(std::clamp(boss_pose, 0, int(stage_art.poses.size()) - 1));
        const Image& sprite = stage_art.poses[idx];

        if (edition == Edition::AfterBanana2 && idx < stage_art.masks.size() && stage_art.masks[idx].valid()) {
            const Image& mask = stage_art.masks[idx];
            const int x0 = std::max(0, int(sx + 2.0f - boss_x));
            const int y0 = std::max(0, int(sy + 2.0f - boss_y));
            const int x1 = std::min(mask.w - 1, int(sx + sw - 2.0f - boss_x));
            const int y1 = std::min(mask.h - 1, int(sy + sh - 2.0f - boss_y));
            if (x0 > x1 || y0 > y1) return 0;
            int found = 0;
            for (int my = y0; my <= y1; my += 3) {
                for (int mx = x0; mx <= x1; mx += 3) {
                    const uint8_t* p = mask.rgba.data() + (size_t(my) * mask.w + size_t(mx)) * 4;
                    if (p[0] == 128 && p[1] == 128 && p[2] == 128) return 2;
                    if (p[0] < 20 && p[1] < 20 && p[2] < 20) found = 1;
                }
            }
            return found;
        }

        const int lx = int(sx + sw * 0.5f - boss_x);
        const int ly = int(sy + sh * 0.5f - boss_y);
        if (lx < 0 || ly < 0 || lx >= sprite.w || ly >= sprite.h) return 0;
        if (idx < stage_art.masks.size() && stage_art.masks[idx].valid()) {
            const Image& mask = stage_art.masks[idx];
            if (lx < mask.w && ly < mask.h) {
                const uint8_t* p = mask.rgba.data() + (size_t(ly) * mask.w + size_t(lx)) * 4;
                if (p[0] == 128 && p[1] == 128 && p[2] == 128) return 2;
                if (p[0] == 100 && p[1] == 100 && p[2] == 100) return 3;
                if (p[0] < 20 && p[1] < 20 && p[2] < 20) return 1;
                if (p[0] < 210 || p[1] < 210 || p[2] < 210) return 1;
                return 0;
            }
        }
        const uint8_t* sp = sprite.rgba.data() + (size_t(ly) * sprite.w + size_t(lx)) * 4;
        return sp[3] > 96 ? 1 : 0;
    }

    void damage_boss(int base_dmg, float hit_x, float hit_y, bool big_fx, int hit_zone = 1, bool is_sp = false) {
        const float crit_mul = (edition == Edition::AfterBanana2) ? 1.50f : 1.25f;
        const float zone_mul = (hit_zone == 2 && !is_sp) ? crit_mul : (hit_zone == 3 ? 1.10f : 1.0f);
        const int dmg = std::max(1, int(std::lround(float(base_dmg) * zone_mul)));
        boss_hp = std::max(0, boss_hp - dmg);
        boss_flash_ms = is_sp ? 240 : 100;

        combo_dmg += dmg;
        ++combo_hits;
        combo_timer_ms = 2400;
        total_stage_dmg += dmg;
        stagger_dmg += (hit_zone == 2 ? dmg * 2 : dmg);
        if (dmg_popups.size() < 24) {
            dmg_popups.push_back({hit_x, hit_y, dmg, hit_zone == 2 && !is_sp, is_sp, 0});
        }
        if (edition == Edition::AfterBanana2 && (hit_zone == 2 || is_sp)) {
            impact_burst_ms = 260;
            impact_burst_x = hit_x;
            impact_burst_y = hit_y;
        }
        if (edition == Edition::AfterBanana1) {
            if (stagger_dmg >= 180 && stage_art.poses.size() > 1) {
                stagger_dmg = 0;
                boss_pose = 1;
                boss_cry_ms = 900;
                boss_pose_ms = 900;
            }
            const int hit_pts = is_sp ? 500 : (hit_zone == 2 ? 50 : (hit_zone == 3 ? 20 : 10));
            score += hit_pts;
            if (!big_fx) {
                energy_f = std::min(float(max_power), energy_f + (hit_zone == 2 ? 2.2f : 1.0f));
                power = int(std::lround(energy_f));
            }
        } else {
            // Authentic dcshoot2.exe 0x404633..0x40479b Boss Bomb Stagger Gauge (0..160):
            // Builds on weakpoint hits (Lv1 +2.5, Lv2 +5.0, Lv3 +12.4 on Red Super-Weakpoint; +1.5 on Face).
            // Reaching 160 detonates the top-right Bomb, clears all enemy bullets & staggers boss!
            if (!is_sp && !boss_bomb_detonated) {
                static constexpr float kRedAdd[3] = {2.5f, 5.0f, 12.4f};
                const int wl = std::clamp(weapon_level, 0, 2);
                const float add = (hit_zone == 2) ? kRedAdd[wl] : 1.5f;
                boss_bomb_gauge = std::min(160.0f, boss_bomb_gauge + add);
                if (boss_bomb_gauge >= 160.0f) {
                    boss_bomb_detonated = true;
                    boss_bomb_drain_ms = 0;
                    enemy_bullets.clear();
                    laser_charge_ms = 0;
                    if (stage_art.poses.size() > 1) {
                        boss_pose = 1;
                        boss_cry_ms = 1400;
                        boss_pose_ms = 1400;
                    }
                    queue_boss_voice(stage_index, 2);
                    queue_se(7);
                }
            }
            const int score_mul = (selected_partner == 0) ? 125 : 100;
            const int base_pts = is_sp ? 500 : (hit_zone == 2 ? 120 : 40);
            score += ((dmg * 10 + base_pts) * score_mul) / 100;
            if (!big_fx) {
                energy_f = std::min(float(max_power), energy_f + (hit_zone == 2 ? 2.5f : 1.2f));
                power = int(std::lround(energy_f));
            }
        }
        explosions.push_back({hit_x, hit_y, 0, big_fx ? 460 : 260, big_fx});
        if (!is_sp) queue_se(edition == Edition::AfterBanana1 ? 5 : (hit_zone == 2 ? 6 : 4));

        if (boss_hp > 0) return;
        for (int i = 0; i < 4; ++i) {
            explosions.push_back({
                boss_x + 60.0f + float(next_rand() % 160),
                boss_y + 80.0f + float(next_rand() % 240),
                0, 520, true
            });
        }
        enemy_bullets.clear();
        laser_charge_ms = 0;
        const int time_sec = std::min(99, stage_time_ms / 1000);
        if (edition == Edition::AfterBanana1) {
            last_stage_bonus = (stage_index + 1) * 5000;
            last_time_bonus = time_sec * 5000;
            last_life_bonus = lives * 10000;
        } else {
            last_stage_bonus = (stage_index + 1) * 5000;
            last_time_bonus = time_sec * 1000;
            last_life_bonus = lives * 5000;
            queue_boss_voice(stage_index, 3);
        }
        score += last_stage_bonus + last_time_bonus + last_life_bonus;
        queue_se(edition == Edition::AfterBanana1 ? 12 : 11);
        phase = Phase::StageClear;
        phase_timer_ms = 450;
        trigger_fade(240);
    }

    void damage_player() {
        if (player_invuln_ms > 0) return;
        const bool infinite = diff_spec().infinite_lives;
        if (!infinite) --lives;
        weapon_level = std::max(0, weapon_level - 1);
        player_invuln_ms = 2200;
        explosions.push_back({px + 28.0f, py + 28.0f, 0, 380, true});
        enemy_bullets.clear();
        queue_se(edition == Edition::AfterBanana1 ? 7 : 5);
        if (edition == Edition::AfterBanana2) queue_char_voice(selected_char, 4);
        if (infinite || lives > 0) return;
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
        if (boss_cry_ms > 0) {
            boss_cry_ms = std::max(0, boss_cry_ms - int(dt_ms));
            if (boss_cry_ms == 0 && boss_pose == 1) boss_pose = 0;
        }
        if (boss_pose_ms > 0) {
            boss_pose_ms = std::max(0, boss_pose_ms - int(dt_ms));
            if (boss_pose_ms == 0 && boss_cry_ms == 0) boss_pose = 0;
        }
        if (miharu_eat_ms > 0) miharu_eat_ms = std::max(0, miharu_eat_ms - int(dt_ms));
        if (hyper_fire_ms > 0) hyper_fire_ms = std::max(0, hyper_fire_ms - int(dt_ms));
        if (impact_burst_ms > 0) impact_burst_ms = std::max(0, impact_burst_ms - int(dt_ms));
        if (partner_flash_ms > 0) partner_flash_ms = std::max(0, partner_flash_ms - int(dt_ms));
        // Authentic dcshoot2.exe 0x415a2e..0x415a62: detonated Boss Bomb drains -10.0 every 2000ms until 0
        if (edition == Edition::AfterBanana2 && boss_bomb_detonated) {
            boss_bomb_drain_ms += int(dt_ms);
            if (boss_bomb_drain_ms >= 2000) {
                boss_bomb_drain_ms -= 2000;
                boss_bomb_gauge = std::max(0.0f, boss_bomb_gauge - 10.0f);
                if (boss_bomb_gauge <= 0.0f) boss_bomb_detonated = false;
            }
        }
        if (combo_timer_ms > 0) {
            combo_timer_ms = std::max(0, combo_timer_ms - int(dt_ms));
            if (combo_timer_ms == 0) { combo_dmg = 0; combo_hits = 0; }
        }
        if (sp_active_ms > 0 && edition == Edition::AfterBanana1) {
            sp_shark_x += 16.0f * step; // Authentic dcshoot.exe +16px/frame Giant Banana Shark rush!
        }

        stage_time_ms = std::max(0, stage_time_ms - int(dt_ms));
        if (stage_time_ms == 0) {
            time_over = true;
            enemy_bullets.clear();
            laser_charge_ms = 0;
            timeover_vx = -10.0f;
            phase = Phase::TimeOver;
            phase_timer_ms = 2200;
            trigger_fade(180);
            return;
        }

        // Energy gauge: PC 0..200 drains -10/sec (-1 per 100ms, 0x4077cc) in Guard Suit & regenerates gently.
        const float dt_sec = float(dt_ms) / 1000.0f;
        const float suit_drain = 10.0f;
        const float energy_regen = 4.5f;
        if (suit_mode) {
            energy_f = std::max(0.0f, energy_f - suit_drain * dt_sec);
            if (energy_f <= 0.0f) suit_mode = false;
        } else {
            energy_f = std::min(float(max_power), energy_f + energy_regen * dt_sec);
        }
        power = int(std::lround(energy_f));

        // Manual firing only (no auto-fire!): fire when FIRE button/key is held or burst-tapped,
        // and only while in normal form (Suit mode is defensive shield).
        if (fire_cooldown_ms > 0) fire_cooldown_ms = std::max(0, fire_cooldown_ms - int(dt_ms));
        if (manual_fire_burst_ms > 0) manual_fire_burst_ms = std::max(0, manual_fire_burst_ms - int(dt_ms));
        if (!suit_mode && (fire_held || manual_fire_burst_ms > 0) && fire_cooldown_ms <= 0) {
            spawn_player_shots();
        }

        // Telegraphed laser / mega-beam / vertical lightning release
        if (laser_charge_ms > 0) {
            laser_charge_ms = std::max(0, laser_charge_ms - int(dt_ms));
            if (laser_charge_ms == 0) {
                if (edition == Edition::AfterBanana2 && laser_lightning) {
                    enemy_bullets.push_back({laser_lightning_x, 240.0f, 0.0f, 0.0f,
                                             22.0f, 9, 0, 900, 0.0f, 0.0f, 0.0f});
                    queue_se(9);
                } else {
                    const float lspd = 6.8f * enemy_spd_multiplier();
                    const int st = (edition == Edition::AfterBanana2 && laser_mega) ? 10 : 5;
                    enemy_bullets.push_back({boss_x + 20.0f, laser_charge_y, -lspd, 0.0f,
                                             st == 10 ? 68.0f : 22.0f, st, 0, 3200, 0.0f, 0.0f, 0.0f});
                    queue_se(edition == Edition::AfterBanana1 ? 13 : 9);
                }
                set_boss_pose_safe(laser_charge_pose, 450);
            }
        }

        // Boss vertical patrol (pauses briefly while staggered/crying or firing laser)
        if (boss_cry_ms <= 0 && laser_charge_ms <= 0) {
            const float phase_boost = (edition == Edition::AfterBanana1 && boss_hp_phase() > 0) ? 1.2f : 1.0f;
            boss_y += boss_vy * phase_boost * step;
            const float min_y = (edition == Edition::AfterBanana2) ? -22.0f : -40.0f;
            const float max_y = (edition == Edition::AfterBanana2) ? 26.0f : 110.0f;
            if (boss_y < min_y) { boss_y = min_y; boss_vy = std::abs(boss_vy); }
            if (boss_y > max_y) { boss_y = max_y; boss_vy = -std::abs(boss_vy); }
        }
        boss_fire_ms -= int(dt_ms);
        if (boss_fire_ms <= 0 && sp_active_ms <= 0 && laser_charge_ms <= 0) spawn_boss_attack();

        // Utamaru ally delivery (authentic arc-orbit swoop + 2s hover drop from 0x40CA50!)
        if (!ally_active) {
            ally_spawn_ms -= int(dt_ms);
            if (ally_spawn_ms <= 0) {
                ally_active = true;
                ally_state = 0;
                ally_dropped = false;
                ally_angle = 180.0f;
                ally_origin_x = 420.0f + float(next_rand() % 60);
                ally_origin_y = 90.0f + float(next_rand() % 70);
                ally_x = ally_origin_x;
                ally_y = -64.0f;
                ally_hover_ms = 0;
            }
        } else if (ally_state == 0) {
            ally_angle = std::min(360.0f, ally_angle + 4.0f * step);
            const float rad = ally_angle * 3.14159265f / 180.0f;
            ally_x = ally_origin_x + std::sin(rad) * 90.0f;
            ally_y = ally_origin_y + std::cos(rad) * 75.0f;
            if (ally_angle >= 360.0f) { ally_state = 1; ally_hover_ms = 1400; }
        } else if (ally_state == 1) {
            ally_hover_ms -= int(dt_ms);
            ally_y = ally_origin_y + 75.0f + std::sin(float(anim_clock_ms) * 0.008f) * 6.0f;
            if (!ally_dropped && ally_hover_ms <= 600) {
                ally_dropped = true;
                const int kind = int(next_rand() % 3);
                items.push_back({ally_x - 8.0f, ally_y + 24.0f, -1.75f, 0.35f, kind});
            }
            if (ally_hover_ms <= 0) ally_state = 2;
        } else {
            ally_x -= 4.2f * step;
            ally_y -= 1.2f * step;
            if (ally_x < -80.0f || ally_y < -80.0f) {
                ally_active = false;
                ally_spawn_ms = 9500 + int(next_rand() % 3500);
            }
        }

        // Advance player shots & check exact PC weak-point boss collision
        std::vector<PlayerShot> spawned_splits;
        for (size_t i = 0; i < player_shots.size();) {
            auto& s = player_shots[i];
            s.x += s.vx * step;
            s.y += s.vy * step;
            s.anim_ms += int(dt_ms);
            if (edition == Edition::AfterBanana2 && selected_char == 1 &&
                s.weapon == 2 && !s.split_done && s.x > 290.0f) {
                s.split_done = true;
                spawned_splits.push_back({s.x, s.y, s.vx * 0.9f, -3.2f, (s.damage * 6) / 10, 0, 0, true});
                spawned_splits.push_back({s.x, s.y, s.vx * 0.9f, -1.2f, (s.damage * 6) / 10, 0, 0, true});
                spawned_splits.push_back({s.x, s.y, s.vx * 0.9f, 1.2f, (s.damage * 6) / 10, 0, 0, true});
                spawned_splits.push_back({s.x, s.y, s.vx * 0.9f, 3.2f, (s.damage * 6) / 10, 0, 0, true});
            }
            const bool out = s.x > kNativeW + 64 || s.y < -64 || s.y > kNativeH + 64;
            if (out) {
                player_shots.erase(player_shots.begin() + ptrdiff_t(i));
                continue;
            }
            float sw = 32.0f, sh = 32.0f;
            const int wlv = std::clamp(s.weapon, 0, int(player_cfg.weapons.size()) - 1);
            if (wlv >= 0 && !player_cfg.weapons[size_t(wlv)].frames.empty()) {
                sw = float(player_cfg.weapons[size_t(wlv)].frames[0].w);
                sh = float(player_cfg.weapons[size_t(wlv)].frames[0].h);
            }
            const int zone = hit_boss_zone(s.x, s.y, sw, sh);
            if (zone > 0) {
                const int dmg = s.damage;
                const float hx = s.x + sw * 0.5f, hy = s.y + sh * 0.5f;
                player_shots.erase(player_shots.begin() + ptrdiff_t(i));
                damage_boss(dmg, hx, hy, false, zone, false);
                if (phase != Phase::Playing) return;
                continue;
            }
            ++i;
        }
        for (auto& sp : spawned_splits) player_shots.push_back(sp);

        // Exact PC mhit.CRX boss body contact check (dcshoot2.exe 0x41df50)
        if (player_touches_boss()) {
            damage_player();
            if (phase != Phase::Playing) return;
        }

        // Advance enemy bullets & check exact PC mhit.CRX player hitbox
        for (size_t i = 0; i < enemy_bullets.size();) {
            auto& b = enemy_bullets[i];
            b.vy += b.gravity * step;
            b.x += b.vx * step;
            b.y += b.vy * step;
            if (b.wave_amp > 0.0f) {
                b.wave_phase += 0.12f * step;
                b.y += std::sin(b.wave_phase) * b.wave_amp * step;
            }
            b.anim_ms += int(dt_ms);
            b.ttl_ms -= int(dt_ms);
            const bool out = b.ttl_ms <= 0 || b.x < -160 || b.x > kNativeW + 160 || b.y < -160 || b.y > kNativeH + 160;
            if (out) {
                enemy_bullets.erase(enemy_bullets.begin() + ptrdiff_t(i));
                continue;
            }
            bool hit = false;
            if (b.style == 5) {
                hit = player_hits_rect(b.x - 310.0f, b.y - 24.0f, b.x + 300.0f, b.y + 24.0f);
            } else if (b.style == 10) {
                hit = player_hits_rect(b.x - 310.0f, b.y - 72.0f, b.x + 300.0f, b.y + 72.0f);
            } else if (b.style == 9) {
                hit = player_hits_rect(b.x - 20.0f, 0.0f, b.x + 20.0f, float(kNativeH));
            } else {
                hit = player_hits_circle(b.x, b.y, b.radius);
            }
            if (hit) {
                if (suit_mode) {
                    explosions.push_back({b.x, b.y, 0, 200, false});
                    score += 50;
                    if (edition == Edition::AfterBanana1) {
                        energy_f = std::min(float(max_power), energy_f + 3.0f);
                        power = int(std::lround(energy_f));
                    } else {
                        bomb_charge = std::min(100, bomb_charge + 3);
                    }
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

        // Advance items & check exact 64x64 player vs 40x40 item pickup rect (ihit.CRX)
        for (size_t i = 0; i < items.size();) {
            auto& it = items[i];
            it.x += it.vx * step;
            it.y += it.vy * step;
            if (it.y > 420.0f || it.y < 60.0f) it.vy = -it.vy;
            if (it.x < -50.0f) {
                items.erase(items.begin() + ptrdiff_t(i));
                continue;
            }
            const bool picked = (it.x <= px + 60.0f && it.x + 40.0f >= px + 4.0f &&
                                 it.y <= py + 60.0f && it.y + 40.0f >= py + 4.0f);
            if (picked) {
                apply_pickup(it.kind);
                items.erase(items.begin() + ptrdiff_t(i));
                continue;
            }
            ++i;
        }

        // Advance explosions & floating damage popups
        for (size_t i = 0; i < explosions.size();) {
            explosions[i].elapsed_ms += int(dt_ms);
            if (explosions[i].elapsed_ms >= explosions[i].duration_ms) {
                explosions.erase(explosions.begin() + ptrdiff_t(i));
            } else {
                ++i;
            }
        }
        for (size_t i = 0; i < dmg_popups.size();) {
            dmg_popups[i].elapsed_ms += int(dt_ms);
            dmg_popups[i].y -= 0.75f * step;
            if (dmg_popups[i].elapsed_ms >= 680) {
                dmg_popups.erase(dmg_popups.begin() + ptrdiff_t(i));
            } else {
                ++i;
            }
        }
    }

    void apply_pickup(int kind) {
        ++items_collected;
        miharu_eat_ms = 750;
        queue_se(edition == Edition::AfterBanana1 ? 5 : 4);
        if (edition == Edition::AfterBanana2) queue_char_voice(selected_char, 2);
        if (kind == 0) {
            if (weapon_level < 2) ++weapon_level;
            else score += 3000;
        } else if (kind == 1) {
            if (energy_f >= float(max_power) * 0.95f && lives < 5) ++lives;
            energy_f = std::min(float(max_power), energy_f + 50.0f);
            power = int(std::lround(energy_f));
            bomb_charge = std::min(100, bomb_charge + 25);
        } else {
            score += 5000;
        }
    }

    void update(uint32_t elapsed_ms) {
        if (phase == Phase::Finished || phase == Phase::Paused) return;
        const uint32_t dt = std::min<uint32_t>(elapsed_ms, 50);
        anim_clock_ms += int(dt);
        if (fade_ms > 0) fade_ms = std::max(0, fade_ms - int(dt));

        if (phase == Phase::Opening) {
            const float step = float(dt) / 16.6667f;
            scroll_y -= 0.95f * step;
            update_sakura_petals(dt, true);
            const size_t line_cnt = (edition == Edition::AfterBanana1)
                ? std::size(kOpeningLinesJp) : std::size(kAb2OpeningLinesJp);
            const float total_h = float(line_cnt) * 38.0f + 80.0f;
            if (scroll_y < -total_h) enter_title();
            return;
        }
        if (phase == Phase::StageIntro) {
            phase_timer_ms = std::max(0, phase_timer_ms - int(dt));
            const float total_intro = 2100.0f;
            const float t = 1.0f - float(phase_timer_ms) / total_intro;
            const float slide_t = std::clamp((t - 0.35f) / 0.65f, 0.0f, 1.0f);
            const float ease = 1.0f - (1.0f - slide_t) * (1.0f - slide_t);
            boss_x = float(kNativeW + 10) + (boss_target_x - float(kNativeW + 10)) * ease;
            bg_scroll = std::fmod(bg_scroll + float(dt) * 0.13f, 800.0f);
            update_sakura_petals(dt, true);
            if (phase_timer_ms == 0) phase = Phase::Playing;
            return;
        }
        if (phase == Phase::TimeOver) {
            const float step = float(dt) / 16.6667f;
            px += timeover_vx * step;
            timeover_vx += 0.55f * step;
            phase_timer_ms = std::max(0, phase_timer_ms - int(dt));
            if (phase_timer_ms == 0 || px > float(kNativeW + 80)) {
                advance_after_stage_finish();
            }
            return;
        }
        if (phase == Phase::Victory) {
            const float step = float(dt) / 16.6667f;
            scroll_y = std::max(-480.0f, scroll_y - 0.85f * step);
            update_sakura_petals(dt, true);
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
            if (menu_cursor == 0) enter_difficulty_select();
            else { queue_bgm_stop(); phase = Phase::Finished; }
            return;
        }
        if (menu_cursor == 0) {
            enter_difficulty_select();
        } else if (menu_cursor == 1) {
            open_ranking_view(0);
        } else {
            queue_bgm_stop();
            phase = Phase::Finished;
        }
    }

    void advance_from_difficulty() {
        queue_se(edition == Edition::AfterBanana1 ? 2 : 1);
        if (edition == Edition::AfterBanana1) {
            start_new_run();
            return;
        }
        phase = Phase::CharSelect;
        menu_cursor = selected_char;
        trigger_fade(180);
        queue_char_voice(selected_char, 1);
    }

    void handle_difficulty_tap(int x, int y) {
        constexpr int kDiffCount = int(kDifficultySpecs.size());
        if (kBtnMenuUp.contains(x, y)) {
            difficulty = Difficulty((int(difficulty) + kDiffCount - 1) % kDiffCount);
            queue_se(0);
            return;
        }
        if (kBtnMenuDown.contains(x, y)) {
            difficulty = Difficulty((int(difficulty) + 1) % kDiffCount);
            queue_se(0);
            return;
        }
        if (kBtnMenuOk.contains(x, y)) {
            advance_from_difficulty();
            return;
        }
        if (kBtnMenuX.contains(x, y) || kBtnLeftBack.contains(x, y)) {
            queue_se(0);
            enter_title();
            return;
        }
        for (int i = 0; i < kDiffCount; ++i) {
            const ScreenRect r{to_screen_x(56), to_screen_y(float(86 + i * 68)), to_screen_size(528), to_screen_size(58)};
            if (!r.contains(x, y)) continue;
            if (int(difficulty) == i) {
                advance_from_difficulty();
            } else {
                difficulty = Difficulty(i);
                queue_se(0);
            }
            return;
        }
    }

    void retry_after_gameover() {
        finalize_pending_ranking_default();
        if (diff_spec().reset_to_stage1) {
            start_new_run();
            return;
        }
        lives = diff_spec().lives;
        start_stage(stage_index);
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
                if (edition == Edition::AfterBanana1) open_ranking_view(0);
                else { queue_bgm_stop(); phase = Phase::Finished; }
                return true;
            }
            return false;
        }
        if (phase == Phase::Ranking) {
            if (kBtnMenuUp.contains(x, y)) { scroll_ranking(-1); return true; }
            if (kBtnMenuDown.contains(x, y)) { scroll_ranking(1); return true; }
            if (kBtnMenuX.contains(x, y) || kBtnLeftBack.contains(x, y)) {
                enter_title();
                return true;
            }
            return false;
        }
        if (phase == Phase::GameOver && phase_timer_ms <= 0) {
            if (pending_rank_active && kBtnMenuDown.contains(x, y)) {
                open_record_name_entry(Phase::GameOver);
                return true;
            }
            if (kBtnMenuOk.contains(x, y)) {
                retry_after_gameover();
                return true;
            }
            if (kBtnMenuX.contains(x, y)) {
                finalize_pending_ranking_default();
                enter_title();
                return true;
            }
        }
        if (phase == Phase::Victory && phase_timer_ms <= 0 && pending_rank_active && kBtnMenuOk.contains(x, y)) {
            open_record_name_entry(Phase::Victory);
            return true;
        }
        return false;
    }

    const char* current_kb_label(int row, int col) const {
        const int r = std::clamp(row, 0, kKbRows - 1);
        const int c = std::clamp(col, 0, kKbCols - 1);
        const bool is_jp = (dc4::get_language() == dc4::Language::Japanese);
        const int tab = is_jp ? std::clamp(name_kb_tab, 0, kKbTabCount - 1) : 3;
        if (tab == 0) return kKbHiragana[r][c];
        if (tab == 1) return kKbKatakana[r][c];
        if (tab == 2) return kKbKanji[r][c];
        return name_kb_lower ? kKbAlphaLower[r][c] : kKbAlphaUpper[r][c];
    }

    void press_name_key(int row, int col) {
        const bool is_jp = (dc4::get_language() == dc4::Language::Japanese);
        const int tab = is_jp ? std::clamp(name_kb_tab, 0, kKbTabCount - 1) : 3;
        if (tab == 3 && row == 4 && col == 0) {
            name_kb_lower = !name_kb_lower;
            queue_se(0);
            return;
        }
        if ((tab == 0 || tab == 1) && row == 4 && col >= 7) {
            if (apply_kana_modifier(&name_draft, col - 7)) queue_se(0);
            return;
        }
        append_name_token(current_kb_label(row, col));
    }

    void append_name_token(const char* token) {
        if (!token || token[0] == '\0') return;
        if (utf8_char_count(name_draft) >= kMaxNameLen) return;
        if (token[0] == ' ' && token[1] == '\0' && (name_draft.empty() || name_draft.back() == ' ')) return;
        name_draft.append(token);
        queue_se(0);
    }

    void handle_name_entry_tap(int x, int y) {
        if (kBtnMenuOk.contains(x, y)) { commit_name_entry(); return; }
        if (kBtnMenuX.contains(x, y) || kBtnLeftBack.contains(x, y)) {
            queue_se(0);
            phase = name_return_phase;
            return;
        }
        const bool is_jp = (dc4::get_language() == dc4::Language::Japanese);
        const int tab_count = is_jp ? kKbTabCount : 2;
        for (int t = 0; t < tab_count; ++t) {
            if (!name_tab_rect(t, tab_count).contains(x, y)) continue;
            if (is_jp) name_kb_tab = t;
            else name_kb_lower = (t == 1);
            queue_se(0);
            return;
        }
        for (int r = 0; r < kKbRows; ++r) {
            for (int c = 0; c < kKbCols; ++c) {
                if (!name_key_rect(r, c).contains(x, y)) continue;
                name_kb_row = r;
                name_kb_col = c;
                press_name_key(r, c);
                return;
            }
        }
        for (int a = 0; a < 4; ++a) {
            if (!name_action_rect(a).contains(x, y)) continue;
            name_kb_row = kKbRows;
            name_kb_col = a;
            if (a == 0) append_name_token(" ");
            else if (a == 1 && !name_draft.empty()) { utf8_pop_back(&name_draft); queue_se(0); }
            else if (a == 2) { name_draft.clear(); queue_se(0); }
            else if (a == 3) commit_name_entry();
            return;
        }
    }

    void handle_name_entry_key(Dc2dmMinigame::Key k) {
        using K = Dc2dmMinigame::Key;
        const bool is_jp = (dc4::get_language() == dc4::Language::Japanese);
        if (k == K::Previous || k == K::Next) {
            if (is_jp) {
                const int step = (k == K::Next) ? 1 : (kKbTabCount - 1);
                name_kb_tab = (name_kb_tab + step) % kKbTabCount;
            } else {
                name_kb_lower = !name_kb_lower;
            }
            queue_se(0);
            return;
        }
        const int cols = (name_kb_row < kKbRows) ? kKbCols : 4;
        if (k == K::Left) { name_kb_col = (name_kb_col + cols - 1) % cols; queue_se(0); return; }
        if (k == K::Right) { name_kb_col = (name_kb_col + 1) % cols; queue_se(0); return; }
        if (k == K::Up) {
            name_kb_row = (name_kb_row + kKbRows) % (kKbRows + 1);
            name_kb_col = std::min(name_kb_col, (name_kb_row < kKbRows ? kKbCols : 4) - 1);
            queue_se(0);
            return;
        }
        if (k == K::Down) {
            name_kb_row = (name_kb_row + 1) % (kKbRows + 1);
            name_kb_col = std::min(name_kb_col, (name_kb_row < kKbRows ? kKbCols : 4) - 1);
            queue_se(0);
            return;
        }
        if (k == K::Cancel) {
            if (!name_draft.empty()) { utf8_pop_back(&name_draft); queue_se(0); }
            else { phase = name_return_phase; }
            return;
        }
        if (k != K::Accept) return;
        if (name_kb_row < kKbRows) {
            press_name_key(name_kb_row, name_kb_col);
            return;
        }
        if (name_kb_col == 0) append_name_token(" ");
        else if (name_kb_col == 1 && !name_draft.empty()) { utf8_pop_back(&name_draft); queue_se(0); }
        else if (name_kb_col == 2) { name_draft.clear(); queue_se(0); }
        else commit_name_entry();
    }

    void handle_title_tap(int x, int y) {
        if (handle_right_menu_pad(x, y)) return;
        if (edition == Edition::AfterBanana1) {
            const ScreenRect rank_hint{to_screen_x(300), to_screen_y(442), to_screen_size(340), to_screen_size(38)};
            if (rank_hint.contains(x, y)) {
                queue_se(2);
                open_ranking_view(0);
                return;
            }
        }
        const int hit = title_hit_index(x, y);
        if (hit >= 0) {
            menu_cursor = hit;
            confirm_title_selection();
        }
    }

    void select_character(int idx) {
        selected_char = (idx % 3 + 3) % 3;
        queue_se(0);
        queue_char_voice(selected_char, 1);
    }

    void enter_partner_select() {
        phase = Phase::PartnerSelect;
        trigger_fade(180);
        queue_se(1);
        queue_partner_voice(selected_partner, false);
    }

    void select_partner(int idx) {
        selected_partner = (idx % 3 + 3) % 3;
        queue_se(0);
        queue_partner_voice(selected_partner, false);
    }

    void confirm_partner_select() {
        queue_se(1);
        queue_partner_voice(selected_partner, false);
        start_new_run();
    }

    void toggle_char_costume() {
        const int c = std::clamp(selected_char, 0, 2);
        selected_alt_costume[c] = !selected_alt_costume[c];
        queue_se(0);
        queue_char_voice(c, selected_alt_costume[c] ? 3 : 1);
    }

    void handle_select_tap(int x, int y) {
        if (kBtnMenuX.contains(x, y)) {
            queue_se(0);
            if (phase == Phase::PartnerSelect) {
                phase = Phase::CharSelect;
                queue_char_voice(selected_char, 1);
            } else {
                enter_difficulty_select();
            }
            return;
        }
        if (phase == Phase::CharSelect) {
            if (kBtnLeftBack.contains(x, y)) { toggle_char_costume(); return; }
            if (kBtnMenuUp.contains(x, y)) { select_character(selected_char + 2); return; }
            if (kBtnMenuDown.contains(x, y)) { select_character(selected_char + 1); return; }
            if (kBtnMenuOk.contains(x, y)) { enter_partner_select(); return; }
            // Authentic PC yellow arrow tap (left arrow when Costume 0, right arrow when Costume 1)
            const int sel_y = 84 + selected_char * 114;
            const ScreenRect arrow_l{to_screen_x(2), to_screen_y(float(sel_y + 16)), to_screen_size(46), to_screen_size(72)};
            const ScreenRect arrow_r{to_screen_x(592), to_screen_y(float(sel_y + 16)), to_screen_size(46), to_screen_size(72)};
            if ((!selected_alt_costume[selected_char] && arrow_l.contains(x, y)) ||
                (selected_alt_costume[selected_char] && arrow_r.contains(x, y))) {
                toggle_char_costume();
                return;
            }
            for (int i = 0; i < 3; ++i) {
                const ScreenRect r{to_screen_x(48), to_screen_y(float(84 + i * 114)), to_screen_size(544), to_screen_size(104)};
                if (!r.contains(x, y)) continue;
                if (selected_char == i) enter_partner_select();
                else select_character(i);
                return;
            }
            return;
        }
        if (kBtnLeftBack.contains(x, y)) {
            queue_se(0);
            phase = Phase::CharSelect;
            queue_char_voice(selected_char, 1);
            return;
        }
        if (kBtnMenuUp.contains(x, y)) { select_partner(selected_partner + 2); return; }
        if (kBtnMenuDown.contains(x, y)) { select_partner(selected_partner + 1); return; }
        if (kBtnMenuOk.contains(x, y)) { confirm_partner_select(); return; }
        for (int i = 0; i < 3; ++i) {
            const ScreenRect r{to_screen_x(float(132 + i * 130)), to_screen_y(146), to_screen_size(116), to_screen_size(170)};
            if (!r.contains(x, y)) continue;
            if (selected_partner == i) confirm_partner_select();
            else select_partner(i);
            return;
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

    void enter_stage_select() {
        route_cursor = 0;
        phase = Phase::StageSelect;
        phase_timer_ms = 0;
        trigger_fade(200);
        queue_bgm("music/05.pcm");
    }

    void confirm_stage_select() {
        const auto& ex = kAb2StageExtras[size_t(std::clamp(stage_index, 0, 13))];
        const int next_st = (route_cursor == 0) ? ex.next_up : ex.next_down;
        if (next_st < 0) {
            advance_after_stage_finish();
            return;
        }
        route_col = std::min(4, route_col + 1);
        route_row = std::clamp(route_row + (route_cursor == 0 ? 0 : 1), 0, route_col);
        route_path_rows[route_col] = route_row;
        queue_se(1);
        start_stage(next_st);
    }

    void advance_after_stage_finish() {
        cleared_stages_mask |= (1u << std::clamp(stage_index, 0, 13));
        if (edition == Edition::AfterBanana2) {
            const auto& ex = kAb2StageExtras[size_t(std::clamp(stage_index, 0, 13))];
            if (ex.next_up >= 0 && ex.next_down >= 0 && route_col < 4) {
                enter_stage_select();
                return;
            }
        } else if (stage_index + 1 < stage_count()) {
            start_stage(stage_index + 1);
            return;
        }
        record_ranking();
        scroll_y = 480.0f;
        seed_sakura_petals(20);
        phase = Phase::Victory;
        phase_timer_ms = 400;
        trigger_fade(280);
    }

    void handle_stage_select_tap(int x, int y) {
        if (kBtnMenuUp.contains(x, y)) { route_cursor = 0; queue_se(0); return; }
        if (kBtnMenuDown.contains(x, y)) { route_cursor = 1; queue_se(0); return; }
        if (kBtnMenuOk.contains(x, y)) { confirm_stage_select(); return; }
        const ScreenRect up_r{to_screen_x(416), to_screen_y(76), to_screen_size(216), to_screen_size(164)};
        const ScreenRect dn_r{to_screen_x(416), to_screen_y(282), to_screen_size(216), to_screen_size(164)};
        if (up_r.contains(x, y)) {
            if (route_cursor == 0) confirm_stage_select();
            else { route_cursor = 0; queue_se(0); }
            return;
        }
        if (dn_r.contains(x, y)) {
            if (route_cursor == 1) confirm_stage_select();
            else { route_cursor = 1; queue_se(0); }
        }
    }

    void handle_end_tap(int x, int y) {
        if (phase_timer_ms > 0) return;
        if (handle_right_menu_pad(x, y)) return;
        if (phase == Phase::StageClear) {
            advance_after_stage_finish();
            return;
        }
        if (phase == Phase::GameOver) {
            if (pending_rank_active) {
                open_record_name_entry(Phase::GameOver);
                return;
            }
            enter_title();
            return;
        }
        if (phase == Phase::Victory) {
            if (pending_rank_active) {
                open_record_name_entry(Phase::Victory);
                return;
            }
            enter_title();
            return;
        }
        if (phase == Phase::Ranking) {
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
                    const float partner_mul = (edition == Edition::AfterBanana2 && selected_partner == 0) ? 1.50f : 1.0f;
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
        if (phase == Phase::Opening) {
            queue_se(2);
            enter_title();
            return;
        }
        if (phase == Phase::Title && kBtnHelpMargin.contains(x, y)) { open_help(false); return; }
        if (phase == Phase::Title) { handle_title_tap(x, y); return; }
        if (phase == Phase::DifficultySelect) { handle_difficulty_tap(x, y); return; }
        if (phase == Phase::CharSelect || phase == Phase::PartnerSelect) { handle_select_tap(x, y); return; }
        if (phase == Phase::StageSelect) { handle_stage_select_tap(x, y); return; }
        if (phase == Phase::Paused) { handle_paused_tap(x, y); return; }
        if (phase == Phase::NameEntry) { handle_name_entry_tap(x, y); return; }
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

        if (phase == Phase::Opening) {
            if (k == K::Accept || k == K::Cancel || k == K::Next) {
                queue_se(2);
                enter_title();
            }
            return;
        }

        if (phase == Phase::DifficultySelect) {
            constexpr int kDiffCount = int(kDifficultySpecs.size());
            if (k == K::Up || k == K::Left) difficulty = Difficulty((int(difficulty) + kDiffCount - 1) % kDiffCount);
            else if (k == K::Down || k == K::Right) difficulty = Difficulty((int(difficulty) + 1) % kDiffCount);
            else if (k == K::Accept) advance_from_difficulty();
            else if (k == K::Cancel) enter_title();
            return;
        }

        if (phase == Phase::Title) {
            const int count = title_item_count();
            if (k == K::Up) menu_cursor = (menu_cursor + count - 1) % count;
            else if (k == K::Down) menu_cursor = (menu_cursor + 1) % count;
            else if (k == K::Accept) confirm_title_selection();
            else if (k == K::Next && edition == Edition::AfterBanana1) open_ranking_view(0);
            else if (k == K::Cancel) { queue_bgm_stop(); phase = Phase::Finished; }
            return;
        }
        if (phase == Phase::CharSelect) {
            if (k == K::Up) select_character(selected_char + 2);
            else if (k == K::Down) select_character(selected_char + 1);
            else if (k == K::Left || k == K::Right) toggle_char_costume();
            else if (k == K::Accept) enter_partner_select();
            else if (k == K::Cancel) enter_difficulty_select();
            return;
        }
        if (phase == Phase::PartnerSelect) {
            if (k == K::Up || k == K::Left) select_partner(selected_partner + 2);
            else if (k == K::Down || k == K::Right) select_partner(selected_partner + 1);
            else if (k == K::Accept) confirm_partner_select();
            else if (k == K::Cancel) { phase = Phase::CharSelect; queue_char_voice(selected_char, 1); }
            return;
        }
        if (phase == Phase::StageSelect) {
            if (k == K::Up || k == K::Left) { route_cursor = 0; queue_se(0); }
            else if (k == K::Down || k == K::Right) { route_cursor = 1; queue_se(0); }
            else if (k == K::Accept) confirm_stage_select();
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
        if (phase == Phase::NameEntry) {
            handle_name_entry_key(k);
            return;
        }
        if (phase == Phase::Ranking) {
            if (k == K::Up) scroll_ranking(-1);
            else if (k == K::Down) scroll_ranking(1);
            else if (k == K::Previous) scroll_ranking(-kRankingVisibleRows);
            else if (k == K::Next) scroll_ranking(kRankingVisibleRows);
            else if (k == K::Cancel || k == K::Accept) enter_title();
            return;
        }
        if (phase_timer_ms > 0) return;
        if (k == K::Cancel) {
            finalize_pending_ranking_default();
            enter_title();
            return;
        }
        if (k == K::Accept) {
            if (phase == Phase::StageClear) handle_end_tap(0, 0);
            else if (phase == Phase::GameOver) {
                if (pending_rank_active) open_record_name_entry(Phase::GameOver);
                else retry_after_gameover();
            } else if (phase == Phase::Victory && pending_rank_active) {
                open_record_name_entry(Phase::Victory);
            } else {
                enter_title();
            }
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
            draw_panel_button(font, frame, kBtnMenuX, dc1_ui_back(), "", false, 64, 72, 118);
            return;
        }
        if (phase == Phase::Opening) {
            draw_panel_button(font, frame, kBtnMenuOk, dc1_ui_skip(), "", true, 54, 126, 84);
            return;
        }
        if (phase == Phase::Title) {
            draw_panel_button(font, frame, kBtnHelpMargin, dc1_help_margin_label(), "", false, 48, 86, 152);
            draw_panel_button(font, frame, kBtnMenuUp, "UP", "", false, 38, 48, 84);
            draw_panel_button(font, frame, kBtnMenuDown, "DOWN", "", false, 38, 48, 84);
            draw_panel_button(font, frame, kBtnMenuOk, "OK", "", true, 54, 126, 84);
            draw_panel_button(font, frame, kBtnMenuX,
                              edition == Edition::AfterBanana1 ? dc1_tr("ランク", "RANK", "PERINGKAT") : dc1_tr("終了", "EXIT", "KELUAR"),
                              "", false, 64, 72, 118);
            return;
        }
        if (phase == Phase::DifficultySelect) {
            draw_panel_button(font, frame, kBtnMenuUp, "UP", "", false, 38, 48, 84);
            draw_panel_button(font, frame, kBtnMenuDown, "DOWN", "", false, 38, 48, 84);
            draw_panel_button(font, frame, kBtnMenuOk,
                              edition == Edition::AfterBanana1 ? dc1_ui_start() : dc1_ui_next(), "", true, 54, 126, 84);
            draw_panel_button(font, frame, kBtnMenuX, dc1_ui_back(), "", false, 64, 72, 118);
            return;
        }
        if (phase == Phase::CharSelect || phase == Phase::PartnerSelect) {
            const bool is_partner = (phase == Phase::PartnerSelect);
            if (!is_partner) {
                const bool alt = selected_alt_costume[std::clamp(selected_char, 0, 2)];
                draw_panel_button(font, frame, kBtnLeftBack,
                                  dc1_tr("衣装切替", "OUTFIT", "KOSTUM"),
                                  alt ? dc1_tr("別衣装", "ALT", "ASLI/ALT") : dc1_tr("通常", "NORMAL", "NORMAL"),
                                  alt, 168, 112, 26);
            }
            draw_panel_button(font, frame, kBtnMenuUp, is_partner ? "LEFT" : "UP", "", false, 38, 48, 84);
            draw_panel_button(font, frame, kBtnMenuDown, is_partner ? "RIGHT" : "DOWN", "", false, 38, 48, 84);
            draw_panel_button(font, frame, kBtnMenuOk,
                              is_partner ? dc1_ui_start() : dc1_ui_next(), "", true, 54, 126, 84);
            draw_panel_button(font, frame, kBtnMenuX, dc1_ui_back(), "", false, 64, 72, 118);
            return;
        }
        if (phase == Phase::StageSelect) {
            draw_panel_button(font, frame, kBtnMenuUp, "UP", "", route_cursor == 0, 38, 66, 128);
            draw_panel_button(font, frame, kBtnMenuDown, "DOWN", "", route_cursor == 1, 38, 66, 128);
            draw_panel_button(font, frame, kBtnMenuOk, dc1_ui_start(), "", true, 54, 126, 84);
            return;
        }
        if (phase == Phase::NameEntry) {
            draw_panel_button(font, frame, kBtnMenuOk, dc1_tr("決定", "SAVE", "SIMPAN"), "", true, 36, 132, 82);
            draw_panel_button(font, frame, kBtnMenuX, dc1_ui_back(), "", false, 64, 72, 118);
            return;
        }
        if (phase == Phase::Ranking) {
            const int total = int(rankings.size());
            const int max_scroll = std::max(0, total - kRankingVisibleRows);
            const bool can_up = (ranking_scroll > 0);
            const bool can_down = (ranking_scroll < max_scroll);
            draw_panel_button(font, frame, kBtnMenuUp, "UP", "", can_up,
                              can_up ? 48 : 28, can_up ? 86 : 34, can_up ? 156 : 56);
            draw_panel_button(font, frame, kBtnMenuDown, "DOWN", "", can_down,
                              can_down ? 48 : 28, can_down ? 86 : 34, can_down ? 156 : 56);
            draw_panel_button(font, frame, kBtnMenuX, dc1_ui_back(), "", false, 64, 72, 118);
            const int first_row = total > 0 ? (ranking_scroll + 1) : 0;
            const int last_row = std::min(total, ranking_scroll + kRankingVisibleRows);
            draw_text_centered(font, frame,
                               "#" + std::to_string(first_row) + "-" + std::to_string(last_row) + " / " + std::to_string(total),
                               kBtnMenuUp.x + kBtnMenuUp.w / 2, kBtnMenuOk.y + 24, 17.0f, 0xFFE680);
            return;
        }
        if (phase == Phase::GameOver) {
            if (pending_rank_active) {
                draw_panel_button(font, frame, kBtnMenuDown, dc1_tr("名前登録", "SET NAME", "ISI NAMA"),
                                  "#" + std::to_string(pending_rank_pos + 1), true, 186, 124, 24);
            }
            draw_panel_button(font, frame, kBtnMenuOk, dc1_ui_retry(), "", true, 54, 126, 84);
            draw_panel_button(font, frame, kBtnMenuX, dc1_ui_title(), "", false, 116, 56, 70);
            return;
        }
        if (phase == Phase::Victory && pending_rank_active) {
            draw_panel_button(font, frame, kBtnMenuOk, dc1_tr("名前登録", "SET NAME", "ISI NAMA"),
                              "#" + std::to_string(pending_rank_pos + 1), true, 186, 124, 24);
            return;
        }

        if (phase != Phase::Playing && phase != Phase::StageIntro &&
            phase != Phase::Paused && phase != Phase::TimeOver) return;
        const std::string st_lbl = (edition == Edition::AfterBanana2)
            ? ("STAGE " + std::to_string(route_col + 1) + "/5")
            : ("STAGE " + std::to_string(stage_index + 1) + "/" + std::to_string(stage_count()));
        draw_text(font, frame, st_lbl, 14, 240, 17.0f, 0xCFE4FF);
        static constexpr const char* kDiffTags[5] = {"V.EASY", "EASY", "NORMAL", "HARD", "V.HARD"};
        const char* diff_tag = kDiffTags[std::clamp(int(difficulty), 0, 4)];
        draw_text(font, frame, diff_tag, 14, 264, 15.5f, 0xFFE680);
        char mul_buf[32];
        std::snprintf(mul_buf, sizeof(mul_buf), "ATK x%.2f", player_dmg_multiplier());
        draw_text(font, frame, mul_buf, 14, 286, 14.5f, 0xA8F0C6);
        std::snprintf(mul_buf, sizeof(mul_buf), "ENM x%.2f", enemy_hp_multiplier());
        draw_text(font, frame, mul_buf, 14, 306, 14.5f, 0xFFAEAE);
        if (edition == Edition::AfterBanana2) {
            draw_text(font, frame, std::string(kCharNames[selected_char]) + "+" + kPartnerNames[selected_partner],
                      14, 326, 13.5f, 0xDCE8FF);
        }

        const char* wpn_names[3] = {"LV1 BANANA", "LV2 CHOCO", "LV3 BUNCH"};
        const char* ab2_wpn[3][3] = {
            {"LV1 BANANA", "LV2 CHOCO", "LV3 BUNCH"},
            {"LV1 IKURA", "LV2 SALMON", "LV3 ONIGIRI"},
            {"LV1 MOCHI", "LV2 SENBEI", "LV3 DORAYAKI"},
        };
        const int wl = std::clamp(weapon_level, 0, 2);
        const char* wlbl = (edition == Edition::AfterBanana1)
            ? wpn_names[wl] : ab2_wpn[std::clamp(selected_char, 0, 2)][wl];
        draw_text(font, frame, wlbl, 14, 348, 15.5f, 0xFFD27D);

        // Live damage accumulation readout (left panel)
        fill_rect(frame, 10, 384, 140, 108, 18, 24, 46, 235);
        stroke_rect(frame, 10, 384, 140, 108, combo_dmg > 0 ? 255 : 72, combo_dmg > 0 ? 214 : 90, combo_dmg > 0 ? 96 : 138, 2);
        draw_text(font, frame, "DMG ACCUM", 18, 392, 14.0f, 0x9FD2FF);
        draw_text(font, frame, format_score(combo_dmg > 0 ? combo_dmg : total_stage_dmg),
                  18, 414, 22.0f, combo_dmg > 0 ? 0xFFE66D : 0xFFFFFF);
        draw_text(font, frame, combo_hits > 0 ? (std::to_string(combo_hits) + " HIT CHAIN")
                                              : ("TOTAL " + format_score(total_stage_dmg)),
                  18, 448, 13.0f, combo_hits > 0 ? 0x7CFFB2 : 0x8EA3CC);
        draw_text(font, frame, "HP " + std::to_string(boss_hp), 18, 468, 13.0f, 0xFFAEAE);

        draw_text(font, frame, dc1_tr("画面ドラッグ", "Drag screen", "Geser layar"), 14, 626, 15.0f, 0x8EA3CC);
        draw_text(font, frame, dc1_tr("で移動", "to move", "untuk gerak"), 14, 650, 15.0f, 0x8EA3CC);

        // Right-side Skill UI controls
        draw_panel_button(font, frame, kBtnPause, dc1_ui_pause_btn(), "", phase == Phase::Paused, 56, 70, 120);
        const bool ready = can_trigger_special();
        std::string sp_sub;
        if (edition == Edition::AfterBanana1 || selected_partner != 2) {
            sp_sub = (power >= 200) ? "READY x2" : (power >= 100 ? "READY" : (std::to_string(power) + "/100"));
        } else {
            sp_sub = "x" + std::to_string(sp_stock);
        }
        draw_panel_button(font, frame, kBtnSp, edition == Edition::AfterBanana1 ? "SP SHARK" : "BOMB",
                          sp_sub, ready, ready ? 196 : 58, ready ? 58 : 62, ready ? 132 : 96);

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

    void draw_sakura_petals(std::vector<uint8_t>& frame, uint8_t alpha = 235) const {
        const Dc1ShootRect* tbl = (edition == Edition::AfterBanana1) ? kFix1Sakura : kFix1Sakura2;
        for (const auto& p : sakura_petals) {
            if (fix1.valid()) {
                blit_native(frame, fix1, tbl[p.frame & 3], p.x, p.y, alpha);
            } else {
                fill_rect(frame, to_screen_x(p.x), to_screen_y(p.y), 14, 14, 255, 175, 205, alpha);
            }
        }
    }

    void draw_opening(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        if (opening_bg.valid()) {
            blit_native(frame, opening_bg, {0, 0, opening_bg.w, opening_bg.h}, 0, 0);
        } else if (title_bg.valid()) {
            blit_native(frame, title_bg, {0, 0, title_bg.w, title_bg.h}, 0, 0);
        } else {
            fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 28, 38, 72);
        }

        // Authentic After Banana 2 log00.bon multi-CG progression synced to story scroll!
        if (edition == Edition::AfterBanana2) {
            const float prog = std::clamp((480.0f - scroll_y) / 1380.0f, 0.0f, 1.0f);
            if (prog < 0.16f) {
                if (opening_cgs[0].valid()) blit_native(frame, opening_cgs[0], {0, 0, opening_cgs[0].w, opening_cgs[0].h}, 0, 82, 235);
            } else if (prog < 0.34f) {
                if (opening_cgs[1].valid()) blit_native(frame, opening_cgs[1], {0, 0, opening_cgs[1].w, opening_cgs[1].h}, 0, 82, 235);
            } else if (prog < 0.66f) {
                if (opening_cgs[2].valid()) blit_native(frame, opening_cgs[2], {0, 0, opening_cgs[2].w, opening_cgs[2].h}, 0, 82, 235);
                if (prog >= 0.44f && opening_cgs[3].valid()) blit_native(frame, opening_cgs[3], {0, 0, opening_cgs[3].w, opening_cgs[3].h}, 0, 82, 240);
                if (prog >= 0.54f && opening_cgs[4].valid()) blit_native(frame, opening_cgs[4], {0, 0, opening_cgs[4].w, opening_cgs[4].h}, 438, 82, 240);
            } else {
                if (opening_cgs[5].valid()) blit_native(frame, opening_cgs[5], {0, 0, opening_cgs[5].w, opening_cgs[5].h}, 0, 82, 235);
                if (prog >= 0.74f && opening_cgs[6].valid()) blit_native(frame, opening_cgs[6], {0, 0, opening_cgs[6].w, opening_cgs[6].h}, 0, 82, 240);
                if (prog >= 0.82f && opening_cgs[7].valid()) blit_native(frame, opening_cgs[7], {0, 0, opening_cgs[7].w, opening_cgs[7].h}, 320, 82, 240);
            }
        }

        fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 10, 12, 26, 122);
        draw_sakura_petals(frame, 210);

        const int cx = kPlayX + kPlayW / 2;
        const dc4::Language active_lang = dc4::get_language();
        const char16_t* const* lines = (edition == Edition::AfterBanana1) ? kOpeningLinesJp : kAb2OpeningLinesJp;
        size_t line_count = (edition == Edition::AfterBanana1) ? std::size(kOpeningLinesJp) : std::size(kAb2OpeningLinesJp);
        if (active_lang == dc4::Language::Indonesian) {
            lines = (edition == Edition::AfterBanana1) ? kOpeningLinesId : kAb2OpeningLinesId;
            line_count = (edition == Edition::AfterBanana1) ? std::size(kOpeningLinesId) : std::size(kAb2OpeningLinesId);
        } else if (active_lang == dc4::Language::English) {
            lines = (edition == Edition::AfterBanana1) ? kOpeningLinesEn : kAb2OpeningLinesEn;
            line_count = (edition == Edition::AfterBanana1) ? std::size(kOpeningLinesEn) : std::size(kAb2OpeningLinesEn);
        }
        for (size_t i = 0; i < line_count; ++i) {
            const float ly = scroll_y + float(i) * 38.0f;
            if (ly < -40.0f || ly > float(kNativeH) + 12.0f) continue;
            const std::u16string line(lines[i]);
            if (line.empty()) continue;
            draw_u16_centered_shadow(font, frame, line, cx, to_screen_y(ly), 25.0f, 0xFFFFFF);
        }
        fill_rect(frame, kPlayX, kScreenH - 42, kPlayW, 42, 8, 12, 24, 185);
        draw_text_centered(font, frame, dc1_tr("画面タップまたはスキップでタイトルへ",
                                               "Tap screen or press SKIP to continue",
                                               "Ketuk layar atau tekan LEWATI untuk lanjut"),
                           cx, kScreenH - 32, 18.0f, 0xFFE680);
    }

    void draw_difficulty_select(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        if (title_bg.valid()) blit_native(frame, title_bg, {0, 0, title_bg.w, title_bg.h}, 0, 0);
        else fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 28, 42, 82);
        fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 8, 12, 26, 195);

        const int cx = kPlayX + kPlayW / 2;
        draw_text_centered(font, frame, dc1_tr("難易度選択", "SELECT DIFFICULTY", "PILIH TINGKAT KESULITAN"),
                           cx, to_screen_y(18), 30.0f, 0xFFE66D);
        const std::string sub = (edition == Edition::AfterBanana1)
            ? dc1_tr("美春の攻撃力・敵倍率・残機ルールを選択（ステージごとに段階上昇）",
                     "Choose Player DMG, Enemy multiplier & lives rule (stages scale 1.00x - 1.35x)",
                     "Pilih multiplier DMG, musuh & aturan nyawa (tiap stage juga naik bertahap)")
            : dc1_tr("攻撃力・敵倍率・残機ルールを選択（全14ステージ：x1.00〜x1.65上昇）",
                     "Choose Player DMG, Enemy multiplier & lives rule (14 stages scale 1.00x - 1.65x)",
                     "Pilih multiplier DMG, musuh & aturan nyawa (14 stage naik 1.00x - 1.65x)");
        draw_text_centered(font, frame, sub, cx, to_screen_y(54), 16.5f, 0xCFE4FF);

        for (int i = 0; i < int(kDifficultySpecs.size()); ++i) {
            const auto& sp = kDifficultySpecs[size_t(i)];
            const bool sel = (int(difficulty) == i);
            const ScreenRect r{to_screen_x(56), to_screen_y(float(86 + i * 68)),
                               to_screen_size(528), to_screen_size(58)};
            const uint8_t br = sel ? (i >= 3 ? 124 : (i <= 1 ? 34 : 44)) : 22;
            const uint8_t bg = sel ? (i >= 3 ? 40 : (i <= 1 ? 104 : 74)) : 32;
            const uint8_t bb = sel ? (i >= 3 ? 56 : (i <= 1 ? 66 : 138)) : 62;
            fill_rect(frame, r.x, r.y, r.w, r.h, br, bg, bb, 240);
            stroke_rect(frame, r.x, r.y, r.w, r.h,
                        sel ? 255 : 118, sel ? 228 : 138, sel ? 110 : 186, sel ? 3 : 2);
            draw_text(font, frame, dc1_tr(sp.name_jp, sp.name_en, sp.name_id), r.x + 22, r.y + 10, 23.0f,
                      sel ? 0xFFE66D : 0xFFFFFF);
            draw_text(font, frame, dc1_tr(sp.desc_jp, sp.desc_en, sp.desc_id), r.x + 22, r.y + 48, 16.5f,
                      sel ? 0xE6F4FF : 0xA8C0E6);
            if (sel) {
                draw_text_right(font, frame, dc1_tr("選択中", "SELECTED", "TERPILIH"),
                                r.x + r.w - 20, r.y + 14, 17.0f, 0x7CFFB2);
            }
        }
        const std::string foot = (edition == Edition::AfterBanana1)
            ? dc1_tr("ステージ倍率: St1 x1.00 | St2 x1.08 | St3 x1.16 | St4 x1.25 | St5 x1.35",
                     "Stage Scaling: St1 x1.00 | St2 x1.08 | St3 x1.16 | St4 x1.25 | St5 x1.35",
                     "Stage Scaling: St1 x1.00 | St2 x1.08 | St3 x1.16 | St4 x1.25 | St5 x1.35")
            : dc1_tr("ステージ倍率: St01 x1.00 -> St07 x1.25 -> St14 ラスボス x1.65",
                     "Stage Scaling: St01 x1.00 -> St07 x1.25 -> St14 Final Boss x1.65",
                     "Stage Scaling: St01 x1.00 -> St07 x1.25 -> St14 Final Boss x1.65");
        draw_text_centered(font, frame, foot, cx, to_screen_y(438), 16.0f, 0x9FD2FF);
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
            const float bounce = std::sin(float(anim_clock_ms) * 0.012f) * 2.5f;
            for (int i = 0; i < 3; ++i) {
                const bool sel = (menu_cursor == i);
                const int row = sel ? i : (i + 3);
                const float by = float(252 + i * 72) + (sel ? bounce : 0.0f);
                blit_native(frame, title_text, {0, row * row_h, title_text.w, row_h}, 95, by);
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
        const int cx = kPlayX + kPlayW / 2;
        if (phase == Phase::CharSelect) {
            if (select_bg.valid()) blit_native(frame, select_bg, {0, 0, select_bg.w, select_bg.h}, 0, 0);
            else fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 28, 38, 72);
            const int anim_off = ((anim_clock_ms / 260) % 2 == 0) ? 0 : 1;
            for (int i = 0; i < 3; ++i) {
                const int y = 84 + i * 114;
                const bool sel = (selected_char == i);
                const bool alt = selected_alt_costume[i];
                if (select_sheet.valid()) {
                    // select_00.CRX: row 0=unselected, rows 1..2=Normal costume, rows 3..4=Alt outfit (init03..05.bon)!
                    const int row = sel ? ((alt ? 3 : 1) + anim_off) : 0;
                    blit_native(frame, select_sheet, {i * 544, row * 104, 544, 104}, 48, float(y));
                } else {
                    const ScreenRect r{to_screen_x(48), to_screen_y(float(y)), to_screen_size(544), to_screen_size(104)};
                    draw_panel_button(font, frame, r, kCharNames[i], alt ? "ALT" : "", sel, 64, 90, 148);
                }
                if (sel && select_arrows.valid()) {
                    // Authentic PC yellow arrow from select_ex.CRX (64x43): left half=◀ (Costume 0), right half=▶ (Costume 1)
                    const float bob = std::sin(float(anim_clock_ms) * 0.014f) * 3.0f;
                    if (!alt) blit_native(frame, select_arrows, {0, 0, 32, 43}, 8.0f + bob, float(y + 30));
                    else blit_native(frame, select_arrows, {32, 0, 32, 43}, 598.0f - bob, float(y + 30));
                }
            }
            static constexpr const char* kCharDescJp[6] = {
                "天枷美春（白バンド）：Lv1 バナナ -> Lv2 チョコ -> Lv3 3方向バナナ  [◀▶衣装切替]",
                "紫和泉子（着ぐるみ）：Lv1 イクラ連射 -> Lv2 巨大シャケ -> Lv3 4方向おにぎり  [◀▶衣装切替]",
                "芳乃さくら（マント）：Lv1 高速モチ -> Lv2 2方向せんべい -> Lv3 3方向どら焼き  [◀▶衣装切替]",
                "天枷美春（緑バンド）：Lv1 バナナ -> Lv2 チョコ -> Lv3 3方向バナナ  [◀▶衣装切替]",
                "紫和泉子（私服衣装）：Lv1 イクラ連射 -> Lv2 巨大シャケ -> Lv3 4方向おにぎり  [◀▶衣装切替]",
                "芳乃さくら（制服）：Lv1 高速モチ -> Lv2 2方向せんべい -> Lv3 3方向どら焼き  [◀▶衣装切替]",
            };
            static constexpr const char* kCharDescEn[6] = {
                "Miharu (White Band): Banana -> Choco -> 3-Way Bunch  [Tap arrow / OUTFIT to switch]",
                "Izumiko (Bear Mascot): Twin Roe -> Giant Salmon -> 4-Way Onigiri  [Tap arrow / OUTFIT]",
                "Sakura (Magic Cape): Fast Mochi -> 2-Way Senbei -> 3-Way Dorayaki  [Tap arrow / OUTFIT]",
                "Miharu (Green Band): Banana -> Choco -> 3-Way Bunch  [Tap arrow / OUTFIT to switch]",
                "Izumiko (Original Outfit): Twin Roe -> Giant Salmon -> 4-Way Onigiri  [Tap arrow / OUTFIT]",
                "Sakura (School Uniform): Fast Mochi -> 2-Way Senbei -> 3-Way Dorayaki  [Tap arrow / OUTFIT]",
            };
            static constexpr const char* kCharDescId[6] = {
                "Miharu (Bando Putih): Pisang -> Choco -> 3-Arah  [Ketuk panah / KOSTUM untuk ganti]",
                "Izumiko (Maskot Beruang): Telur Salmon -> Salmon -> Onigiri 4-Arah  [Ketuk panah / KOSTUM]",
                "Sakura (Jubah Sihir): Mochi -> Senbei 2-Arah -> Dorayaki 3-Arah  [Ketuk panah / KOSTUM]",
                "Miharu (Bando Hijau): Pisang -> Choco -> 3-Arah  [Ketuk panah / KOSTUM untuk ganti]",
                "Izumiko (Outfit Asli): Telur Salmon -> Salmon -> Onigiri 4-Arah  [Ketuk panah / KOSTUM]",
                "Sakura (Seragam): Mochi -> Senbei 2-Arah -> Dorayaki 3-Arah  [Ketuk panah / KOSTUM]",
            };
            const int cv = current_char_variant();
            fill_rect(frame, kPlayX + 20, kScreenH - 66, kPlayW - 40, 52, 12, 18, 40, 224);
            stroke_rect(frame, kPlayX + 20, kScreenH - 66, kPlayW - 40, 52, 255, 224, 110, 2);
            draw_text_centered(font, frame, dc1_tr(kCharDescJp[cv], kCharDescEn[cv], kCharDescId[cv]),
                               cx, kScreenH - 52, 17.5f, 0xFFE680);
            return;
        }

        if (partner_bg.valid()) blit_native(frame, partner_bg, {0, 0, partner_bg.w, partner_bg.h}, 0, 0);
        else fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 32, 42, 78);
        if (partner_sheet.valid()) {
            for (int i = 0; i < 3; ++i) {
                const int col = (selected_partner == i) ? (i + 3) : i;
                blit_native(frame, partner_sheet, {col * 104, 312, 104, 168}, float(132 + i * 130), 146);
            }
            blit_native(frame, partner_sheet, {0, selected_partner * 104, 544, 104}, 46, 322);
        } else {
            for (int i = 0; i < 3; ++i) {
                const ScreenRect r{to_screen_x(float(132 + i * 130)), to_screen_y(146), to_screen_size(116), to_screen_size(170)};
                draw_panel_button(font, frame, r, kPartnerNames[i], "", selected_partner == i, 68, 92, 148);
            }
        }
        static constexpr const char* kPartnerDescJp[3] = {
            "杉並：移動速度 +50% ＆ スコア +25%  |  BOMB：全弾消去＋大スコアボム",
            "暦先生：攻撃力 +30%  |  BOMB：永続攻撃力UP(+1)＋ボス特大ダメージ",
            "ともちゃん＆みっくん：各ステージBOMB3個  |  BOMB：3秒無敵＋超連射モード",
        };
        static constexpr const char* kPartnerDescEn[3] = {
            "Suginami: +50% Speed & +25% Score  |  BOMB: Full Bullet Clear + Score Burst",
            "Koyomi: +30% ATK Passive  |  BOMB: Permanent +1 ATK Boost & Heavy Boss Strike",
            "Tomomiku: 3 Bombs/Stage  |  BOMB: Bullet Clear + 3.2s Invincibility + Hyper Fire",
        };
        static constexpr const char* kPartnerDescId[3] = {
            "Suginami: Speed +50% & Skor +25%  |  BOMB: Hapus Peluru + Bonus Skor Besar",
            "Koyomi: Pasif ATK +30%  |  BOMB: Buff ATK Permanen (+1) & Damage Boss Besar",
            "Tomomiku: 3 Bomb/Stage  |  BOMB: Hapus Peluru + Kebal 3,2 dtk + Tembakan Cepat",
        };
        const int sp = std::clamp(selected_partner, 0, 2);
        fill_rect(frame, kPlayX + 20, kScreenH - 64, kPlayW - 40, 50, 12, 18, 40, 226);
        stroke_rect(frame, kPlayX + 20, kScreenH - 64, kPlayW - 40, 50, 126, 232, 178, 2);
        draw_text_centered(font, frame, dc1_tr(kPartnerDescJp[sp], kPartnerDescEn[sp], kPartnerDescId[sp]),
                           cx, kScreenH - 50, 17.5f, 0xA8F0C6);
    }

    void draw_stage_select(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        const int sc = std::clamp(selected_char, 0, 2);
        if (stage_sel_bgs[sc].valid()) {
            blit_native(frame, stage_sel_bgs[sc], {0, 0, stage_sel_bgs[sc].w, stage_sel_bgs[sc].h}, 0, 0);
        } else {
            fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 28, 42, 82);
        }

        // Top-left flying character sprite (just like PC f_016.png!)
        if (player_sheet.valid() && !player_cfg.body_frames.empty()) {
            const int fly_cnt = std::min(2, int(player_cfg.body_frames.size()));
            const size_t fi = size_t((anim_clock_ms / 200) % fly_cnt);
            const float bob = std::sin(float(anim_clock_ms) * 0.008f) * 4.0f;
            blit_native(frame, player_sheet, player_cfg.body_frames[fi], 64.0f, 96.0f + bob);
        }

        const auto draw_stage_card = [&](int st_idx, float gx, float gy, bool silhouette, bool dimmed) {
            const auto& ex = kAb2StageExtras[size_t(std::clamp(st_idx, 0, 13))];
            if (stage_sel_cards.valid()) {
                const int sx = ex.select_col_pair * 400 + (silhouette ? 200 : 0);
                const int sy = ex.select_row * 150;
                blit_native(frame, stage_sel_cards, {sx, sy, 200, 150}, gx, gy);
                if (dimmed) blit_native(frame, stage_sel_cards, {600, 900, 200, 150}, gx, gy, 155);
                blit_native(frame, stage_sel_cards, {400, 900, 200, 150}, gx, gy);
            } else {
                const ScreenRect r{to_screen_x(gx), to_screen_y(gy), to_screen_size(200), to_screen_size(150)};
                draw_panel_button(font, frame, r, dc1_tr(ex.name_jp, ex.name_en, ex.name_id), "", !dimmed, 48, 72, 132);
            }
        };

        // Mid-left: Current cleared stage card (full color!)
        draw_stage_card(stage_index, 32.0f, 192.0f, false, false);

        // Center: Darius-style Pyramid Route Map (root_select1 base + root_select4 red path + root_select2 white choice!)
        const float map_x = 248.0f, map_y = 184.0f;
        if (root_sel_base.valid()) blit_native(frame, root_sel_base, {0, 0, 160, 160}, map_x, map_y);
        if (root_sel_red.valid()) {
            for (int c = 0; c <= route_col; ++c) {
                const Dc1ShootRect cell = route_pyramid_cell(c, route_path_rows[c]);
                blit_native(frame, root_sel_red, cell, map_x + float(cell.x), map_y + float(cell.y));
            }
        }
        if (root_sel_hi.valid() && route_col < 4) {
            const int next_r = std::clamp(route_row + (route_cursor == 0 ? 0 : 1), 0, route_col + 1);
            const Dc1ShootRect cell = route_pyramid_cell(route_col + 1, next_r);
            blit_native(frame, root_sel_hi, cell, map_x + float(cell.x), map_y + float(cell.y));
        }

        // Right: UP & DOWN branching preview cards (active card slides left & bright, inactive slides right & dimmed!)
        const auto& cur_ex = kAb2StageExtras[size_t(std::clamp(stage_index, 0, 13))];
        const int branches[2] = {cur_ex.next_up, cur_ex.next_down};
        const float card_y[2] = {80.0f, 286.0f};
        for (int b = 0; b < 2; ++b) {
            if (branches[b] < 0) continue;
            const bool active = (route_cursor == b);
            const bool seen = ((cleared_stages_mask & (1u << branches[b])) != 0u);
            const float gx = active ? 420.0f : 514.0f;
            draw_stage_card(branches[b], gx, card_y[b], !seen, !active);
            const auto& bex = kAb2StageExtras[size_t(branches[b])];
            if (active) {
                fill_rect(frame, to_screen_x(gx), to_screen_y(card_y[b] + 152.0f), to_screen_size(200), 30, 12, 18, 40, 224);
                stroke_rect(frame, to_screen_x(gx), to_screen_y(card_y[b] + 152.0f), to_screen_size(200), 30, 255, 224, 110, 2);
                draw_text_centered(font, frame, dc1_tr(bex.name_jp, bex.name_en, bex.name_id),
                                   to_screen_x(gx + 100.0f), to_screen_y(card_y[b] + 155.0f), 15.0f, 0xFFE680);
            }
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

        // Boss sprite (+ semi-transparent PC white hit flash over normal pose!)
        if (!stage_art.poses.empty()) {
            const size_t idx = size_t(std::clamp(boss_pose, 0, int(stage_art.poses.size()) - 1));
            const Image& base_img = stage_art.poses[idx];
            blit_native(frame, base_img, {0, 0, base_img.w, base_img.h}, boss_x, boss_y);
            if (boss_flash_ms > 0 && idx < stage_art.flashes.size() && stage_art.flashes[idx].valid()) {
                const Image& flash_img = stage_art.flashes[idx];
                blit_native(frame, flash_img, {0, 0, flash_img.w, flash_img.h}, boss_x, boss_y, 145);
            }
        } else {
            fill_rect(frame, to_screen_x(boss_x), to_screen_y(boss_y + 40), to_screen_size(190), to_screen_size(300),
                      boss_flash_ms > 0 ? 255 : 220, boss_flash_ms > 0 ? 255 : 96, boss_flash_ms > 0 ? 255 : 138);
        }

        // Utamaru ally (basket before drop, banana in mouth after drop)
        if (ally_active) {
            const Dc1ShootRect ar = (edition == Edition::AfterBanana1)
                ? kUtamaruFrames[ally_dropped ? 1 : 0]
                : (ally_cfg.body_frames.empty() ? Dc1ShootRect{0, 128, 64, 64} : ally_cfg.body_frames[0]);
            if (ally_sheet.valid()) blit_native(frame, ally_sheet, ar, ally_x, ally_y);
            else fill_rect(frame, to_screen_x(ally_x), to_screen_y(ally_y), 48, 48, 255, 240, 180);
        }

        // Pickup items (authentic fix1.CRX sprites: Weapon crepe / Energy milk / Bonus green bananas)
        for (const auto& it : items) {
            const int k = std::clamp(it.kind, 0, 2);
            if (fix1.valid()) {
                blit_native(frame, fix1, pickup_item_rect(k), it.x, it.y);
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

        // Player sprite (Shield Suit / Eating Item / Normal flying; blink when invulnerable)
        const bool show_suit = suit_mode || (sp_active_ms > 0 && edition == Edition::AfterBanana2);
        const bool blink_hide = player_invuln_ms > 0 && !show_suit && ((player_invuln_ms / 80) % 2 == 0);
        if (!blink_hide) {
            if (show_suit && player_sheet.valid() && !player_cfg.suit_frames.empty()) {
                const size_t fi = size_t((player_anim_ms / player_cfg.anim_ms) % int(player_cfg.suit_frames.size()));
                blit_native(frame, player_sheet, player_cfg.suit_frames[fi], px - 4.0f, py - 8.0f);
            } else if (edition == Edition::AfterBanana1 && miharu_eat_ms > 0 && player_sheet.valid()) {
                const size_t fi = size_t((player_anim_ms / player_cfg.anim_ms) % 2);
                blit_native(frame, player_sheet, kMiharuEatFrames[fi], px, py);
            } else if (edition == Edition::AfterBanana2 && miharu_eat_ms > 0 &&
                       player_sheet.valid() && player_cfg.body_frames.size() >= 4) {
                // init00..05.bon stores fly frames in indices 0..1 and eating frames in indices 2..3 (p_gpos 0,3..0,4)
                const size_t fi = 2u + size_t((player_anim_ms / player_cfg.anim_ms) % 2);
                blit_native(frame, player_sheet, player_cfg.body_frames[fi], px, py);
            } else if (player_sheet.valid() && !player_cfg.body_frames.empty()) {
                const int fly_count = (edition == Edition::AfterBanana2 && player_cfg.body_frames.size() >= 2)
                    ? 2 : int(player_cfg.body_frames.size());
                const size_t fi = size_t((player_anim_ms / player_cfg.anim_ms) % fly_count);
                blit_native(frame, player_sheet, player_cfg.body_frames[fi], px, py);
            } else {
                fill_rect(frame, to_screen_x(px), to_screen_y(py), 64, 64,
                          show_suit ? 255 : 255, show_suit ? 236 : 198, show_suit ? 32 : 70);
            }
        }

        // Telegraphed laser / mega-beam / vertical lightning aim warning line
        if (laser_charge_ms > 0) {
            const uint8_t pulse = uint8_t(110 + ((anim_clock_ms / 40) % 2) * 110);
            if (edition == Edition::AfterBanana2 && laser_lightning) {
                const int lx = to_screen_x(laser_lightning_x);
                fill_rect(frame, lx - 14, 0, 28, kPlayH, 120, 255, 160, pulse / 2);
                fill_rect(frame, lx - 3, 0, 6, kPlayH, 210, 255, 220, pulse);
            } else {
                const int ly = to_screen_y(laser_charge_y);
                const int half_h = (edition == Edition::AfterBanana2 && laser_mega) ? 18 : 3;
                const uint8_t cr = (edition == Edition::AfterBanana2 && laser_mega) ? 255 : 130;
                const uint8_t cg = (edition == Edition::AfterBanana2 && laser_mega) ? 150 : 220;
                fill_rect(frame, kPlayX, ly - half_h, to_screen_x(boss_x + 40.0f) - kPlayX, half_h * 2, cr, cg, 255, pulse);
                if (fix1.valid()) {
                    const int ri = (anim_clock_ms / 90) % 3;
                    blit_scaled(frame, fix1, kSpRings[ri], to_screen_x(boss_x + 12.0f) - 48, ly - 48, 96, 96, pulse);
                }
            }
        }

        // Enemy bullets (authentic unclipped sprites from tama.CRX / stage/common.CRX, fix1.CRX rings & stage props!)
        for (const auto& b : enemy_bullets) {
            if (b.style == 8 && stage_art.prop.valid()) {
                const float prop_scale = (edition == Edition::AfterBanana1 && stage_index == 0) ? 0.42f : 0.62f;
                const int dw = to_screen_size(float(stage_art.prop.w) * prop_scale);
                const int dh = to_screen_size(float(stage_art.prop.h) * prop_scale);
                blit_scaled(frame, stage_art.prop, {0, 0, stage_art.prop.w, stage_art.prop.h},
                            to_screen_x(b.x) - dw / 2, to_screen_y(b.y) - dh / 2, dw, dh);
            } else if (b.style == 7 && fix1.valid()) {
                const Dc1ShootRect sr = kSpRings[(b.anim_ms / 110) % 3];
                const int sz = to_screen_size(52.0f);
                blit_scaled(frame, fix1, sr, to_screen_x(b.x) - sz / 2, to_screen_y(b.y) - sz / 2, sz, sz);
            } else if (tama.valid() && edition == Edition::AfterBanana1) {
                Dc1ShootRect sr = kTamaPetals[(b.anim_ms / 110) % 4];
                if (b.style == 1) sr = kTamaNotes[(b.anim_ms / 130) % 3];
                else if (b.style == 2) sr = kTamaOden[(b.anim_ms / 100) % 4];
                else if (b.style == 3) sr = kTamaLetter[(b.anim_ms / 120) % 4];
                else if (b.style == 4) sr = kTamaCan;
                else if (b.style == 5) sr = kTamaLaser;
                else if (b.style == 6) sr = kTamaBlossoms[(b.anim_ms / 110) % 4];
                blit_native(frame, tama, sr, b.x - float(sr.w) * 0.5f, b.y - float(sr.h) * 0.5f);
            } else if (tama.valid() && edition == Edition::AfterBanana2) {
                Dc1ShootRect sr = kCommonPetals[(b.anim_ms / 110) % 4];
                if (b.style == 1) sr = kCommonNotes[(b.anim_ms / 130) % 3];
                else if (b.style == 4) sr = kCommonOrb;
                else if (b.style == 5) sr = kCommonBlueBeam[(b.anim_ms / 70) % 2];
                else if (b.style == 6) sr = kCommonBlossoms[(b.anim_ms / 110) % 4];
                else if (b.style == 9) sr = kCommonLightning;
                else if (b.style == 10) sr = kCommonMegaBeam[(b.anim_ms / 80) % 2];
                blit_native(frame, tama, sr, b.x - float(sr.w) * 0.5f, b.y - float(sr.h) * 0.5f);
            } else {
                const int rad = to_screen_size(b.radius);
                const uint8_t cr = (b.style == 5 || b.style == 9) ? 110 : 255;
                const uint8_t cg = b.style == 1 ? 230 : (b.style == 9 ? 255 : (b.style == 5 ? 210 : 120));
                const uint8_t cb = (b.style == 5 || b.style == 10) ? 255 : 190;
                fill_rect(frame, to_screen_x(b.x) - rad, to_screen_y(b.y) - rad, rad * 2, rad * 2, cr, cg, cb);
                stroke_rect(frame, to_screen_x(b.x) - rad, to_screen_y(b.y) - rad, rad * 2, rad * 2, 255, 255, 255, 2);
            }
        }

        // Explosions & After Banana 2 comic impact burst ("ガン!") on weakpoint crits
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
        if (edition == Edition::AfterBanana2 && impact_burst_ms > 0 && fix1.valid()) {
            const Dc1ShootRect ir = kFix1Impact2[(impact_burst_ms / 90) % 2];
            blit_native(frame, fix1, ir, impact_burst_x - float(ir.w) * 0.5f, impact_burst_y - float(ir.h) * 0.5f, 240);
        }

        // Floating damage popups (shows exact hit/crit/SP damage calculation in real time)
        for (const auto& dp : dmg_popups) {
            const std::string lbl = dp.special ? ("SP -" + std::to_string(dp.amount) + "!")
                                  : (dp.crit ? ("CRIT -" + std::to_string(dp.amount))
                                             : ("-" + std::to_string(dp.amount)));
            const uint32_t col = dp.special ? 0xFFE66D : (dp.crit ? 0xFF7B9C : 0xFFFFFF);
            const float sz = dp.special ? 26.0f : (dp.crit ? 20.0f : 16.0f);
            draw_text_centered(font, frame, lbl, to_screen_x(dp.x), to_screen_y(dp.y), sz, col);
        }

        // Special Attack: Giant Banana Shark rushing left->right (AfterBanana1) or cut-in (AfterBanana2)
        if (sp_active_ms > 0) {
            if (edition == Edition::AfterBanana1 && sp_cutin.valid()) {
                const float sy = float((kNativeH - sp_cutin.h) / 2);
                blit_native(frame, sp_cutin, {0, 0, sp_cutin.w, sp_cutin.h}, sp_shark_x, sy, 255);
            } else {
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
        }

        // StageIntro: swirling sakura petals + exact unclipped PC warning banner (+ WEAKPOINT diagram!)
        if (phase == Phase::StageIntro) {
            draw_sakura_petals(frame, 240);
            if (edition == Edition::AfterBanana1 && fix2.valid()) {
                blit_native(frame, fix2, kFix2WarnMain, 94, 78);
                blit_native(frame, fix2, {0, 528, 100, 64}, 88, 268);
                blit_native(frame, fix2, {456, std::clamp(stage_index, 0, 4) * 80, 216, 80}, 182, 252);
                blit_native(frame, fix2, {288, 528, 168, 64}, 392, 268);
            } else if (edition == Edition::AfterBanana2 && fix2.valid()) {
                const auto& ex = kAb2StageExtras[size_t(std::clamp(stage_index, 0, 13))];
                blit_native(frame, fix2, kFix2Ab2Header, 44, 118);
                blit_native(frame, fix2, ex.fix2_name, 52, 206);
                blit_native(frame, fix2, kFix2Ab2Suffix, 232, 224);
                // Authentic PC transparent WEAKPOINT diagram on the right (matching PC f_024.png!)
                blit_native(frame, fix2, kFix2Ab2WeakHdr, 472, 126, 225);
                const float ws = std::min(156.0f / float(ex.fix2_weakpoint.w), 178.0f / float(ex.fix2_weakpoint.h));
                const int dw = to_screen_size(float(ex.fix2_weakpoint.w) * ws);
                const int dh = to_screen_size(float(ex.fix2_weakpoint.h) * ws);
                blit_scaled(frame, fix2, ex.fix2_weakpoint,
                            to_screen_x(521) - dw / 2, to_screen_y(246) - dh / 2, dw, dh, 210);
                draw_text_centered(font, frame, dc1_tr(ex.name_jp, ex.name_en, ex.name_id),
                                   kPlayX + kPlayW / 2, to_screen_y(366), 24.0f, 0xFFE680);
            } else {
                const auto& ex = kAb2StageExtras[size_t(std::clamp(stage_index, 0, 13))];
                const std::string lbl = (edition == Edition::AfterBanana2)
                    ? dc1_tr(ex.name_jp, ex.name_en, ex.name_id) : std::string(current_stage_meta().name);
                draw_text_centered(font, frame, lbl, kPlayX + kPlayW / 2, to_screen_y(204), 30.0f, 0xFFE680);
            }
        }

        // TimeOver banner overlay on live playfield (authentic dcshoot.exe 0x40D154)
        if (phase == Phase::TimeOver) {
            if (timeover_img.valid()) {
                blit_native(frame, timeover_img, {0, 0, timeover_img.w, timeover_img.h},
                            float((kNativeW - timeover_img.w) / 2), 168);
            } else {
                draw_text_centered(font, frame, "TIME OVER!", kPlayX + kPlayW / 2, to_screen_y(180), 40.0f, 0xFFE66D);
            }
        }

        draw_hud(font, frame);
    }

    void draw_hud(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        // Authentic PC layout: transparent top (no dark bar), SCORE + 10 digits top-left,
        // TIME + 5 digits top-right, Banana lives bottom-left, ENEMY + Energy gauges bottom-right.
        if (fix1.valid()) {
            const int score_w = edition == Edition::AfterBanana1 ? 116 : 96;
            blit_native(frame, fix1, {0, 0, score_w, 30}, 4, 4);
            draw_digits_fix1(frame, score, 10, edition == Edition::AfterBanana1 ? 118.0f : 104.0f, 4, false);
            if (edition == Edition::AfterBanana1) {
                blit_native(frame, fix1, {668, 64, 72, 32}, 456, 4);
                draw_digits_fix1(frame, stage_time_ms, 5, 532, 4, true);
            } else {
                blit_native(frame, fix1, {344, 0, 84, 30}, 372, 4);
                draw_digits_fix1(frame, stage_time_ms, 5, 458, 4, true);
            }
        } else {
            draw_text(font, frame, "SCORE " + std::to_string(score), to_screen_x(12), to_screen_y(8), 22.0f, 0xFFE680);
            draw_text(font, frame, "TIME " + std::to_string(stage_time_ms), to_screen_x(490), to_screen_y(8), 22.0f, 0x88FF99);
        }

        // Banana / character life icons & Shoot 2 green partner ring + unclipped partner.CRX portrait
        if (edition == Edition::AfterBanana2) {
            if (fix1.valid()) blit_native(frame, fix1, kFix1PartnerRing2, 0, 392);
            if (partner_hud.valid()) {
                // Exact PC dcshoot2.exe 0x407966..0x4079f0: (0,384), 88x96; Tomomiku cheering frame at col 3 (x=264)
                const int col = (selected_partner == 2 && partner_flash_ms > 0) ? 3 : std::clamp(selected_partner, 0, 2);
                blit_native(frame, partner_hud, {col * 88, 0, 88, 96}, 0, 384);
            }
        }
        if (diff_spec().infinite_lives) {
            const int icon_y = edition == Edition::AfterBanana1 ? 64 : 32;
            const int icon_x = (edition == Edition::AfterBanana2 ? selected_char * 32 : 0);
            const float lx = edition == Edition::AfterBanana2 ? 104.0f : 14.0f;
            const float ly = edition == Edition::AfterBanana2 ? 398.0f : 424.0f;
            if (fix1.valid()) blit_native(frame, fix1, {icon_x, icon_y, 32, 32}, lx, ly);
            draw_text(font, frame, dc1_tr("× 無限", "x INF", "x INF"), to_screen_x(lx + 38.0f), to_screen_y(ly + 4.0f), 22.0f, 0xFFE66D);
        } else {
            for (int i = 0; i < lives; ++i) {
                if (fix1.valid()) {
                    const int icon_y = edition == Edition::AfterBanana1 ? 64 : 32;
                    const int icon_x = (edition == Edition::AfterBanana2 ? selected_char * 32 : 0);
                    const float lx = edition == Edition::AfterBanana2 ? float(104 + i * 32) : float(14 + i * 34);
                    const float ly = edition == Edition::AfterBanana2 ? 398.0f : 424.0f;
                    blit_native(frame, fix1, {icon_x, icon_y, 32, 32}, lx, ly);
                } else {
                    fill_rect(frame, to_screen_x(float(14 + i * 28)), to_screen_y(428), 22, 22, 255, 224, 60);
                }
            }
        }

        // Enemy HP bar & Top-Right PC Boss Bomb Stagger Gauge (exact dcshoot2.exe 0x4075b5..0x40779c coordinates!)
        if (edition == Edition::AfterBanana1 && fix1.valid()) {
            blit_native(frame, fix1, {480, 616, 319, 27}, 318, 408);
            const int fill_w = (290 * boss_hp) / std::max(1, boss_max_hp);
            if (fill_w > 0) blit_native(frame, fix1, {480, 664, fill_w, 8}, 336, 424);
        } else if (edition == Edition::AfterBanana2 && fix1.valid()) {
            // Exact PC alignment (dcshoot2.exe & PC screenshot): Boss HP bar & Top-Right Boss Bomb Gauge
            // appear once combat starts (hidden during StageIntro!), with BombFrame at y=10 so its left arm
            // (y=10+26=36) joins Boss HP frame (y=36) 100% flush and Bomb icon sits tucked at top-right (y=-6)!
            if (phase != Phase::StageIntro) {
                blit_native(frame, fix1, kFix1BossHpFrame2, 8, 36);
                const int fill_w = (512 * boss_hp) / std::max(1, boss_max_hp);
                if (fill_w > 0) blit_native(frame, fix1, {0, 696, fill_w, 10}, 12, 40);

                const float bomb_frac = std::clamp(boss_bomb_gauge / 160.0f, 0.0f, 1.0f);
                const int fill_h = int(std::lround(float(kFix1BombFill2.h) * bomb_frac));
                if (fill_h > 0) {
                    const int sy = kFix1BombFill2.y + (kFix1BombFill2.h - fill_h);
                    blit_native(frame, fix1, {kFix1BombFill2.x, sy, 84, fill_h},
                                536.0f, float(46 + (kFix1BombFill2.h - fill_h)));
                }
                blit_native(frame, fix1, kFix1BombFrame2, 528, 10);
                const int bf = (anim_clock_ms / 100) % 2;
                blit_native(frame, fix1, kFix1BombIcon2[bf], 552, -6);
                if (boss_bomb_detonated) {
                    blit_native(frame, fix1, kFix1BombSpark2[bf], 536, -6, 235);
                }
            }
        } else {
            const int hp_x = to_screen_x(330), hp_y = to_screen_y(418), hp_w = to_screen_size(292), hp_h = to_screen_size(14);
            fill_rect(frame, hp_x, hp_y, hp_w, hp_h, 42, 16, 24, 215);
            const int fill_hp = (hp_w * boss_hp) / std::max(1, boss_max_hp);
            fill_rect(frame, hp_x, hp_y, fill_hp, hp_h, 255, 132, 48);
            stroke_rect(frame, hp_x, hp_y, hp_w, hp_h, 245, 245, 255, 2);
            draw_text(font, frame, "ENEMY", hp_x, hp_y - 22, 16.0f, 0xFF5A5A);
        }

        // Power / Support Bomb Energy gauge (exact dcshoot2.exe 0x40786b..0x40794f: x=96, y=432, 0..200)
        if (edition == Edition::AfterBanana1 && fix1.valid()) {
            blit_native(frame, fix1, {0, 34, 248, 28}, 382, 442);
            const int clamped_pw = std::clamp(power, 0, 200);
            const bool max_blink_red = (clamped_pw >= 200) && ((anim_clock_ms / 500) % 2 == 0);
            const int blue_w = std::min(100, clamped_pw);
            if (blue_w > 0) {
                const int src_x = max_blink_red ? 620 : 520;
                const int src_y = max_blink_red ? 32 : 41;
                const int src_h = max_blink_red ? 18 : 9;
                const float dst_y = max_blink_red ? 447.0f : 456.0f;
                blit_native(frame, fix1, {src_x, src_y, blue_w, src_h}, 398.0f, dst_y);
            }
            if (clamped_pw > 100) {
                const int red_w = std::min(100, clamped_pw - 100);
                blit_native(frame, fix1, {620, 32, red_w, 18}, 498.0f, 447.0f);
            }
        } else if (edition == Edition::AfterBanana2 && fix1.valid()) {
            // Exact PC Shoot 2 Power Frame {0,728,268,36} at (96,432) + yellow-green fill {0,706,256,20} (0..200)
            const int clamped_pw = std::clamp(power, 0, 200);
            const bool max_blink = (clamped_pw >= 200) && ((anim_clock_ms / 500) % 2 == 0);
            const int fill_pw = (248 * clamped_pw) / 200;
            if (fill_pw > 0) {
                blit_native(frame, fix1, {0, 706, fill_pw, 18}, 98, 444, max_blink ? 185 : 255);
            }
            blit_native(frame, fix1, kFix1PowerFrame2, 96, 432);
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

        const std::string title = (edition == Edition::AfterBanana1)
            ? dc1_help_tr(help_lang, "遊び方：AFTER BANANA 1", "HOW TO PLAY: AFTER BANANA 1", "CARA MAIN: AFTER BANANA 1")
            : dc1_help_tr(help_lang, "遊び方：AFTER BANANA 2", "HOW TO PLAY: AFTER BANANA 2", "CARA MAIN: AFTER BANANA 2");
        draw_text_centered(font, frame, title, kPlayX + kPlayW / 2, card_y + 28, 24.0f, 0xFFE66D);
        if (dc1_help_has_toggle(false)) {
            draw_panel_button(font, frame, kBtnHelpLang, dc1_help_toggle_label(help_lang), "", false, 36, 74, 138);
        }

        const int lx = card_x + 38;
        if (edition == Edition::AfterBanana1) {
            draw_text(font, frame, dc1_help_tr(help_lang, "1. 目的と武器", "1. GOAL & WEAPONS", "1. TUJUAN & SENJATA"),
                      lx, card_y + 92, 20.0f, 0xFFE66D);
            draw_text(font, frame, dc1_help_tr(help_lang,
                "全5ステージのボスを撃破しよう。弱点を狙うと高スコア＆クリティカル！",
                "Defeat all 5 bosses (Nemu, Moe, Kotori, Mako, Sakura). Hit weak spots!",
                "Kalahkan 5 boss (Nemu, Moe, Kotori, Mako, Sakura). Bidik titik lemah!"),
                lx, card_y + 124, 17.0f, 0xFFFFFF);
            draw_text(font, frame, dc1_help_tr(help_lang,
                "武器：Lv1 バナナ -> Lv2 チョコバナナ -> Lv3 3方向バナナ（うたまるから入手）",
                "Weapons: Lv1 Banana -> Lv2 Choco-Banana -> Lv3 3-Way Bunch (from Utamaru).",
                "Senjata: Lv1 Pisang -> Lv2 Choco-Banana -> Lv3 Pisang 3-Arah (dari Utamaru)."),
                lx, card_y + 154, 17.0f, 0x93C5FD);

            draw_text(font, frame, dc1_help_tr(help_lang, "2. 操作とスキルUI", "2. CONTROLS & SKILL UI", "2. KONTROL & SKILL UI"),
                      lx, card_y + 204, 20.0f, 0xFFE66D);
            draw_text(font, frame, dc1_help_tr(help_lang,
                "・画面ドラッグで移動、FIRE長押しでマニュアル連射。",
                "- Drag the playfield to move; hold FIRE to shoot manually.",
                "- Geser layar tengah untuk bergerak; tahan FIRE untuk menembak manual."),
                lx, card_y + 236, 17.0f, 0xFFFFFF);
            draw_text(font, frame, dc1_help_tr(help_lang,
                "・SP SHARK：エネルギー100消費（最大200）で弾消し＆500x大ダメージ！",
                "- SP SHARK: costs 100 energy (max 200), clears bullets & deals 500x DMG!",
                "- SP SHARK: butuh 100 energi (maks 200), hapus peluru & 500x DMG!"),
                lx, card_y + 266, 17.0f, 0xFBBF24);
            draw_text(font, frame, dc1_help_tr(help_lang,
                "・BANANA：バナナ着ぐるみ変身（敵弾ガード・毎秒10エネルギー消費）。",
                "- BANANA: guard suit (blocks bullets, drains 10 energy/sec).",
                "- BANANA: kostum perisai (tangkis peluru, kuras 10 energi/detik)."),
                lx, card_y + 296, 17.0f, 0x7CFFB2);
            draw_text(font, frame, dc1_help_tr(help_lang,
                "・難易度（ベリーイージー〜ベリーハード）とステージごとに倍率が変化します。",
                "- 5 Difficulties (Very Easy - Very Hard) & each stage scale DMG/enemy rates.",
                "- 5 Difficulty (Sangat Mudah - Sangat Sulit) & stage mengubah multiplier."),
                lx, card_y + 326, 17.0f, 0xCFE4FF);
            draw_text(font, frame, dc1_help_tr(help_lang,
                "ヒント：ダメージを連続蓄積するとボスが怯んで泣きポーズになります！",
                "TIP: High accumulated DMG staggers the boss into their flinch pose!",
                "TIPS: Akumulasi DMG tinggi membuat boss menangis/terhenti sejenak!"),
                lx, card_y + 382, 17.0f, 0x7CFFB2);
        } else {
            draw_text(font, frame, dc1_help_tr(help_lang, "1. 全14ステージ＆弱点システム", "1. 14 STAGES & WEAKPOINTS", "1. 14 STAGE & TITIK LEMAH"),
                      lx, card_y + 92, 20.0f, 0xFFE66D);
            draw_text(font, frame, dc1_help_tr(help_lang,
                "美春・泉子・さくらから選択！開始前のWEAKPOINT図（緑=顔、赤=急所）を狙おう。",
                "Pick Miharu, Izumiko, or Sakura! Aim for the WEAKPOINT (Green=Face, Red=Crit).",
                "Pilih Miharu, Izumiko, atau Sakura! Bidik WEAKPOINT (Hijau=Wajah, Merah=Crit)."),
                lx, card_y + 124, 16.5f, 0xFFFFFF);
            draw_text(font, frame, dc1_help_tr(help_lang,
                "うたまるが落とすアイテム：ウエポン(武器LvUP) / エネルギー / ボーナス(+5000)",
                "Utamaru drops: Weapon (LvUP) / Energy (Power+Bomb) / Bonus (+5,000 pts).",
                "Item Utamaru: Senjata (LvUP) / Energi (Power+Bomb) / Bonus (+5.000 poin)."),
                lx, card_y + 154, 16.5f, 0x93C5FD);

            draw_text(font, frame, dc1_help_tr(help_lang, "2. サポート＆BOMBスキル", "2. SUPPORT PARTNERS & BOMB", "2. SUPPORT & SKILL BOMB"),
                      lx, card_y + 204, 20.0f, 0xFFE66D);
            draw_text(font, frame, dc1_help_tr(help_lang,
                "・杉並：移動+50%＆スコア+25%  |  暦先生：攻撃+30%＆BOMBで永続ATK強化",
                "- Suginami: +50% Speed & +25% Score  |  Koyomi: +30% ATK & perm +1 ATK Bomb",
                "- Suginami: Speed+50% & Skor+25%  |  Koyomi: ATK+30% & Bomb naikkan ATK permanen"),
                lx, card_y + 236, 16.5f, 0xFBBF24);
            draw_text(font, frame, dc1_help_tr(help_lang,
                "・ともみく：各ステージBOMB3個＋無敵＆超連射！右側BOMBボタンで発動。",
                "- Tomomiku: 3 Bombs/stage + Invincibility & Hyper Fire! Tap BOMB to activate.",
                "- Tomomiku: 3 Bomb/stage + Kebal & Tembak Cepat! Tekan tombol BOMB di kanan."),
                lx, card_y + 266, 16.5f, 0x7CFFB2);
            draw_text(font, frame, dc1_help_tr(help_lang,
                "・画面ドラッグで移動、FIRE長押しで連射、変身ボタンで着ぐるみガード。",
                "- Drag playfield to move, hold FIRE to shoot, tap Suit button for guard.",
                "- Geser layar untuk gerak, tahan FIRE untuk tembak, tombol Kostum untuk guard."),
                lx, card_y + 296, 16.5f, 0xFFFFFF);
            draw_text(font, frame, dc1_help_tr(help_lang,
                "・5段階の難易度＆カスタム名ランキングに対応（高難易度ほど順位UP）！",
                "- 5 Difficulties & custom-name weighted ranking (higher difficulty ranks higher)!",
                "- 5 Difficulty & leaderboard nama custom (difficulty lebih sulit diprioritaskan)!"),
                lx, card_y + 326, 16.5f, 0xCFE4FF);
            draw_text(font, frame, dc1_help_tr(help_lang,
                "ヒント：赤い急所を狙い続けるとボスが怯んで敵弾が全消去されます！",
                "TIP: Hitting the Red weakpoint builds stagger fast and clears all enemy bullets!",
                "TIPS: Menembak titik lemah Merah memicu stagger dan menghapus peluru musuh!"),
                lx, card_y + 382, 16.5f, 0x7CFFB2);
        }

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
            draw_text_centered(font, frame, dc1_ui_paused(), cx, to_screen_y(84), 36.0f, 0xFFE680);
            const char* opts[4] = {dc1_ui_resume(), dc1_help_pause_label(), dc1_ui_return_title(), dc1_ui_exit()};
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
            if (pending_rank_active) {
                const ScreenRect np{to_screen_x(92), to_screen_y(344), to_screen_size(456), to_screen_size(44)};
                fill_rect(frame, np.x, np.y, np.w, np.h, 168, 108, 18, 240);
                stroke_rect(frame, np.x, np.y, np.w, np.h, 255, 232, 120, 2);
                const std::string prompt = "#" + std::to_string(pending_rank_pos + 1) + "  " +
                    dc1_tr("ランクイン！タップして名前を登録",
                           "NEW RECORD! Tap to enter your name",
                           "REKOR BARU! Ketuk untuk isi nama rekor");
                draw_text_centered(font, frame, prompt, np.x + np.w / 2, np.y + 18, 20.0f, 0xFFF7D6);
            }
            const int bx = to_screen_x(92), by = to_screen_y(396);
            const int bw = to_screen_size(456), bh = to_screen_size(64);
            fill_rect(frame, bx, by, bw, bh, 12, 18, 36, 215);
            stroke_rect(frame, bx, by, bw, bh, 255, 130, 130, 2);
            const std::string status = std::string(time_over ? "TIME OVER" : "GAME OVER") +
                                       "  |  STAGE " + std::to_string(stage_index + 1) +
                                       (diff_spec().reset_to_stage1
                                            ? dc1_tr("  (リトライでSt1へ)", "  (RETRY -> STAGE 1)", "  (ULANG DARI STAGE 1)")
                                            : "");
            draw_text(font, frame, status, bx + 24, by + 12, 21.0f, 0xFFAEAE);
            draw_text(font, frame, "FINAL SCORE", bx + 24, by + 48, 25.0f, 0xFFE680);
            draw_text_right(font, frame, format_score(score), bx + bw - 24, by + 48, 26.0f, 0xFFFFFF);
            return;
        }
        if (phase == Phase::Victory) {
            if (ending_bg.valid()) blit_native(frame, ending_bg, {0, 0, ending_bg.w, ending_bg.h}, 0, 0);
            else fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 26, 62, 108);
            fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 8, 12, 26, 92);
            draw_sakura_petals(frame, 200);
            const int cx = kPlayX + kPlayW / 2;
            const dc4::Language active_lang = dc4::get_language();
            const char16_t* const* elines = kEndingLinesJp;
            size_t eline_count = std::size(kEndingLinesJp);
            if (edition == Edition::AfterBanana1) {
                if (active_lang == dc4::Language::Indonesian) { elines = kEndingLinesId; eline_count = std::size(kEndingLinesId); }
                else if (active_lang == dc4::Language::English) { elines = kEndingLinesEn; eline_count = std::size(kEndingLinesEn); }
            } else {
                const int sc = std::clamp(selected_char, 0, 2);
                if (sc == 0) {
                    elines = active_lang == dc4::Language::Indonesian ? kAb2EndMiharuId
                           : (active_lang == dc4::Language::English ? kAb2EndMiharuEn : kAb2EndMiharuJp);
                    eline_count = active_lang == dc4::Language::Indonesian ? std::size(kAb2EndMiharuId)
                                : (active_lang == dc4::Language::English ? std::size(kAb2EndMiharuEn) : std::size(kAb2EndMiharuJp));
                } else if (sc == 1) {
                    elines = active_lang == dc4::Language::Indonesian ? kAb2EndIzumikoId
                           : (active_lang == dc4::Language::English ? kAb2EndIzumikoEn : kAb2EndIzumikoJp);
                    eline_count = active_lang == dc4::Language::Indonesian ? std::size(kAb2EndIzumikoId)
                                : (active_lang == dc4::Language::English ? std::size(kAb2EndIzumikoEn) : std::size(kAb2EndIzumikoJp));
                } else {
                    elines = active_lang == dc4::Language::Indonesian ? kAb2EndSakuraId
                           : (active_lang == dc4::Language::English ? kAb2EndSakuraEn : kAb2EndSakuraJp);
                    eline_count = active_lang == dc4::Language::Indonesian ? std::size(kAb2EndSakuraId)
                                : (active_lang == dc4::Language::English ? std::size(kAb2EndSakuraEn) : std::size(kAb2EndSakuraJp));
                }
            }
            for (size_t i = 0; i < eline_count; ++i) {
                const float ly = scroll_y + float(i) * 38.0f;
                if (ly < -40.0f || ly > 315.0f) continue;
                const std::u16string line(elines[i]);
                if (!line.empty()) draw_u16_centered_shadow(font, frame, line, cx, to_screen_y(ly), 24.0f, 0xFFFFFF);
            }
            const int bx = to_screen_x(76), by = to_screen_y(332);
            const int bw = to_screen_size(488), bh = to_screen_size(124);
            fill_rect(frame, bx, by, bw, bh, 12, 20, 42, 220);
            stroke_rect(frame, bx, by, bw, bh, 255, 224, 110, 3);
            draw_text_centered(font, frame, "ALL STAGES CLEARED!", bx + bw / 2, by + 18, 32.0f, 0xFFE680);
            draw_text(font, frame, "FINAL SCORE", bx + 32, by + 76, 26.0f, 0xDCE8FF);
            draw_text_right(font, frame, format_score(score), bx + bw - 32, by + 76, 28.0f, 0xFFFFFF);
            const std::string footer = pending_rank_active
                ? dc1_tr("タップしてランキングに名前を登録！",
                         "Tap to enter your custom ranking name!",
                         "Ketuk untuk isi nama custom di peringkat!")
                : dc1_tr("タップしてタイトルへ戻る", "Tap to return to title", "Ketuk untuk kembali ke judul");
            draw_text_centered(font, frame, footer, bx + bw / 2, by + bh - 38, 20.0f,
                               pending_rank_active ? 0xFFE66D : 0x9FD2FF);
            return;
        }
        if (phase == Phase::StageSelect) {
            draw_panel_button(font, frame, kBtnMenuUp, "UP", "", route_cursor == 0, 38, 66, 128);
            draw_panel_button(font, frame, kBtnMenuDown, "DOWN", "", route_cursor == 1, 38, 66, 128);
            draw_panel_button(font, frame, kBtnMenuOk, dc1_ui_start(), "", true, 54, 126, 84);
            return;
        }
        if (phase == Phase::NameEntry) {
            draw_name_entry(font, frame);
            return;
        }
        if (phase == Phase::Ranking) {
            draw_ranking(font, frame);
        }
    }

    void draw_difficulty_pill(const FontRenderer* font, std::vector<uint8_t>& frame,
                              int x, int y, int w, int h, int diff_idx) const {
        const auto& sp = kDifficultySpecs[size_t(std::clamp(diff_idx, 0, int(kDifficultySpecs.size()) - 1))];
        fill_rect(frame, x, y, w, h, sp.badge_r, sp.badge_g, sp.badge_b, 245);
        stroke_rect(frame, x, y, w, h, 255, 255, 255, 1);
        draw_text_centered(font, frame, dc1_tr(sp.badge_jp, sp.badge_en, sp.badge_id),
                           x + w / 2, y + (h - 16) / 2, 15.0f, 0xFFFFFF);
    }

    void draw_name_entry(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        if (ranking_bg.valid()) blit_native(frame, ranking_bg, {0, 0, ranking_bg.w, ranking_bg.h}, 0, 0);
        else fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 20, 30, 62);
        fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 8, 12, 26, 175);

        const int cx = kPlayX + kPlayW / 2;
        const int card_x = 198, card_y = 20, card_w = 884, card_h = 680;
        fill_rect(frame, card_x, card_y, card_w, card_h, 14, 22, 46, 238);
        stroke_rect(frame, card_x, card_y, card_w, card_h, 255, 224, 110, 3);

        draw_text_centered(font, frame,
                           dc1_tr("ランクイン！名前を登録",
                                  "NEW HIGH SCORE! ENTER NAME",
                                  "REKOR BARU! MASUKKAN NAMA"),
                           cx, card_y + 14, 28.0f, 0xFFE66D);

        if (pending_rank_active) {
            const auto& r = pending_rank_entry;
            const int info_y = card_y + 56;
            draw_text(font, frame, "#" + std::to_string(pending_rank_pos + 1), card_x + 48, info_y + 2, 24.0f, 0xFFE66D);
            draw_difficulty_pill(font, frame, card_x + 114, info_y, 164, 28, r.difficulty);
            draw_text(font, frame, "Stage " + std::to_string(r.stage), card_x + 296, info_y + 4, 19.0f, 0xCFE4FF);
            draw_text_right(font, frame, format_score(r.score), card_x + card_w - 48, info_y + 2, 24.0f, 0xA8F0C6);
        }

        // Input box with blinking caret & UTF-8 character count readout
        const int box_x = 230, box_y = 114, box_w = 814, box_h = 58;
        fill_rect(frame, box_x, box_y, box_w, box_h, 10, 14, 30, 250);
        stroke_rect(frame, box_x, box_y, box_w, box_h, 255, 224, 110, 3);
        const int char_cnt = utf8_char_count(name_draft);
        const bool blink = ((anim_clock_ms / 420) % 2) == 0;
        const std::string shown = name_draft + (blink && char_cnt < kMaxNameLen ? "_" : "");
        draw_text(font, frame, shown.empty() ? "_" : shown, box_x + 24, box_y + 13, 30.0f, 0xFFFFFF);
        draw_text_right(font, frame, std::to_string(char_cnt) + "/" + std::to_string(kMaxNameLen),
                        box_x + box_w - 20, box_y + 18, 18.0f, 0x9FD2FF);

        // Mode tabs: Raw JP has Hiragana / Katakana / Kanji / Romaji(ABC); EN/ID has Upper / Lower toggle
        const bool is_jp = (dc4::get_language() == dc4::Language::Japanese);
        const int tab_count = is_jp ? kKbTabCount : 2;
        static constexpr const char* kJpTabs[4] = {"ひらがな", "カタカナ", "漢字", "英数 / ABC"};
        for (int t = 0; t < tab_count; ++t) {
            const ScreenRect tr = name_tab_rect(t, tab_count);
            const bool active = is_jp ? (name_kb_tab == t) : ((t == 1) == name_kb_lower);
            fill_rect(frame, tr.x, tr.y, tr.w, tr.h,
                      active ? 48 : 24, active ? 96 : 34, active ? 174 : 66, 245);
            stroke_rect(frame, tr.x, tr.y, tr.w, tr.h,
                        active ? 255 : 104, active ? 228 : 128, active ? 110 : 176, active ? 2 : 1);
            const char* lbl = is_jp ? kJpTabs[t]
                : (t == 0 ? dc1_tr("ABC", "ABC (UPPERCASE)", "ABC (HURUF BESAR)")
                          : dc1_tr("abc", "abc (lowercase)", "abc (huruf kecil)"));
            draw_text_centered(font, frame, lbl, tr.x + tr.w / 2, tr.y + 9, 18.0f,
                               active ? 0xFFE66D : 0xC8DCF8);
        }

        // Touch-friendly 5x10 arcade keyboard
        const int active_tab = is_jp ? std::clamp(name_kb_tab, 0, kKbTabCount - 1) : 3;
        for (int r = 0; r < kKbRows; ++r) {
            for (int c = 0; c < kKbCols; ++c) {
                const ScreenRect kr = name_key_rect(r, c);
                const bool sel = (name_kb_row == r && name_kb_col == c);
                const bool is_mod = ((active_tab == 0 || active_tab == 1) && r == 4 && c >= 7) ||
                                    (active_tab == 3 && r == 4 && c == 0);
                const uint8_t br = sel ? 66 : (is_mod ? 44 : 28);
                const uint8_t bg = sel ? 102 : (is_mod ? 72 : 40);
                const uint8_t bb = sel ? 176 : (is_mod ? 128 : 78);
                fill_rect(frame, kr.x, kr.y, kr.w, kr.h, br, bg, bb, 245);
                stroke_rect(frame, kr.x, kr.y, kr.w, kr.h,
                            sel ? 255 : (is_mod ? 156 : 110),
                            sel ? 228 : (is_mod ? 196 : 136),
                            sel ? 110 : (is_mod ? 248 : 184), sel ? 3 : 2);
                const char* lbl = current_kb_label(r, c);
                const float fsz = (active_tab == 3 && r == 4 && c == 0) ? 18.0f : 22.0f;
                draw_text_centered(font, frame, lbl, kr.x + kr.w / 2, kr.y + 12, fsz,
                                   sel ? 0xFFE66D : (is_mod ? 0x93E6FF : 0xFFFFFF));
            }
        }

        const char* act_labels[4] = {
            dc1_tr("空白", "SPACE", "SPASI"),
            dc1_tr("1文字消", "DEL", "HAPUS"),
            dc1_tr("全消去", "CLEAR", "BERSIH"),
            dc1_tr("決定・保存", "SAVE", "SIMPAN"),
        };
        for (int a = 0; a < 4; ++a) {
            const ScreenRect ar = name_action_rect(a);
            const bool sel = (name_kb_row == kKbRows && name_kb_col == a);
            const bool is_save = (a == 3);
            const uint8_t br = is_save ? (sel ? 46 : 30) : (sel ? 78 : 42);
            const uint8_t bg = is_save ? (sel ? 162 : 124) : (sel ? 98 : 54);
            const uint8_t bb = is_save ? (sel ? 98 : 74) : (sel ? 164 : 96);
            fill_rect(frame, ar.x, ar.y, ar.w, ar.h, br, bg, bb, 248);
            stroke_rect(frame, ar.x, ar.y, ar.w, ar.h,
                        sel ? 255 : (is_save ? 130 : 118),
                        sel ? 228 : (is_save ? 245 : 140),
                        sel ? 110 : (is_save ? 170 : 192), sel ? 3 : 2);
            draw_text_centered(font, frame, act_labels[a], ar.x + ar.w / 2, ar.y + 16, 20.0f, 0xFFFFFF);
        }

        draw_text_centered(font, frame,
                           dc1_tr("かな・漢字・英数(大/小文字)を自由に組み合わせて「決定・保存」",
                                  "Type your custom name (UPPER/lower supported), then tap SAVE",
                                  "Isi nama rekor (huruf BESAR/kecil tersedia), lalu tekan SIMPAN"),
                           cx, card_y + card_h - 36, 16.5f, 0xA8C6EE);
    }

    void draw_ranking(const FontRenderer* font, std::vector<uint8_t>& frame) const {
        if (ranking_bg.valid()) blit_native(frame, ranking_bg, {0, 0, ranking_bg.w, ranking_bg.h}, 0, 0);
        else fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 24, 34, 68);

        const int card_x = 196, card_y = 26, card_w = 888, card_h = 668;
        const int card_cx = card_x + card_w / 2;
        fill_rect(frame, card_x, card_y, card_w, card_h, 12, 18, 38, 224);
        stroke_rect(frame, card_x, card_y, card_w, card_h, 255, 224, 110, 3);

        draw_text_centered(font, frame,
                           dc1_tr("ハイスコアランキング", "HIGH SCORE RANKING", "PERINGKAT SKOR TERTINGGI"),
                           card_cx, card_y + 16, 30.0f, 0xFFE680);
        draw_text_centered(font, frame,
                           dc1_tr("高難易度ほど順位倍率UP（ベリーハード x1.65 > ハード x1.35 > 標準 x1.00）",
                                  "Higher difficulty ranks higher (V.Hard x1.65 > Hard x1.35 > Normal x1.00)",
                                  "Difficulty lebih sulit diprioritaskan (V.Hard x1.65 > Hard x1.35 > Normal x1.00)"),
                           card_cx, card_y + 56, 15.5f, 0x9FD2FF);
        fill_rect(frame, card_x + 28, card_y + 84, card_w - 56, 2, 110, 140, 200);

        const uint32_t rank_colors[5] = {0xFFD760, 0xE2ECFF, 0xF0B27A, 0x9FD2FF, 0x9FD2FF};
        const int total = int(rankings.size());
        const int max_scroll = std::max(0, total - kRankingVisibleRows);
        const int start_idx = std::clamp(ranking_scroll, 0, max_scroll);
        const int visible = std::min(kRankingVisibleRows, std::max(0, total - start_idx));
        for (int row_i = 0; row_i < visible; ++row_i) {
            const int rank_idx = start_idx + row_i;
            const auto& r = rankings[size_t(rank_idx)];
            const ScreenRect rr = ranking_row_rect(row_i);
            const bool highlight_new = (last_recorded_rank_idx == rank_idx);
            fill_rect(frame, rr.x, rr.y, rr.w, rr.h,
                      highlight_new ? 40 : (row_i % 2 == 0 ? 24 : 18),
                      highlight_new ? 58 : (row_i % 2 == 0 ? 36 : 26),
                      highlight_new ? 108 : (row_i % 2 == 0 ? 68 : 52),
                      highlight_new ? 225 : 175);
            if (highlight_new) {
                stroke_rect(frame, rr.x, rr.y, rr.w, rr.h, 255, 224, 100, 2);
            }

            const uint32_t rcol = rank_idx < 3 ? rank_colors[rank_idx] : 0x9FD2FF;
            draw_text(font, frame, "#" + std::to_string(rank_idx + 1), rr.x + 12, rr.y + 24, 27.0f, rcol);
            if (ranking_faces.valid()) {
                if (edition == Edition::AfterBanana2) {
                    // Exact PC ranking_face.CRX (168x112): 3 cols x 2 rows of 56x56 framed icons (0..5: normal & alt!)
                    const int cv = std::clamp(r.character, 0, 5);
                    const int col = cv % 3;
                    const int row = cv / 3;
                    blit_scaled(frame, ranking_faces, {col * 56, row * 56, 56, 56},
                                rr.x + 74, rr.y + 10, 68, 68);
                } else {
                    const int fi = std::clamp(r.character, 0, 4);
                    blit_scaled(frame, ranking_faces, {0, fi * 72, 64, 72},
                                rr.x + 76, rr.y + 10, 56, 66);
                }
            }

            const std::string display_name = r.name.empty()
                ? std::string(char_display_name(r.character)) : r.name;
            draw_text(font, frame, display_name, rr.x + 154, rr.y + 10, 25.0f,
                      highlight_new ? 0xFFE66D : 0xFFFFFF);

            const int d = std::clamp(r.difficulty, 0, int(kDifficultySpecs.size()) - 1);
            const auto& sp = kDifficultySpecs[size_t(d)];
            draw_difficulty_pill(font, frame, rr.x + 154, rr.y + 48, 152, 28, d);
            char meta_buf[80];
            if (edition == Edition::AfterBanana2) {
                std::snprintf(meta_buf, sizeof(meta_buf), "St %d  |  %s+%s  ATK x%.2f",
                              r.stage, char_display_name(r.character),
                              kPartnerNames[std::clamp(r.partner, 0, 2)], sp.player_dmg_mul);
            } else {
                std::snprintf(meta_buf, sizeof(meta_buf), "St %d  |  ATK x%.2f  ENM x%.2f",
                              r.stage, sp.player_dmg_mul, sp.enemy_hp_mul);
            }
            draw_text(font, frame, meta_buf, rr.x + 318, rr.y + 52, 15.0f, 0xB8D0F4);

            char wt_buf[32];
            std::snprintf(wt_buf, sizeof(wt_buf), "Rank x%.2f", sp.rank_weight);
            draw_text_right(font, frame, wt_buf, rr.x + rr.w - 18, rr.y + 52, 15.0f, 0x93C5FD);
            draw_text_right(font, frame, format_score(r.score), rr.x + rr.w - 18, rr.y + 12, 29.0f, 0xA8F0C6);
        }

        // Scroll indicator bar on right edge of ranking card when > 5 entries exist
        if (total > kRankingVisibleRows) {
            const int track_x = card_x + card_w - 14, track_y = 128, track_h = 470;
            fill_rect(frame, track_x, track_y, 6, track_h, 30, 44, 78, 220);
            const int thumb_h = std::max(44, (track_h * kRankingVisibleRows) / total);
            const int thumb_y = track_y + ((track_h - thumb_h) * start_idx) / std::max(1, max_scroll);
            fill_rect(frame, track_x, thumb_y, 6, thumb_h, 255, 224, 110, 245);
        }

        const std::string footer = (total > kRankingVisibleRows)
            ? dc1_tr("UP/DOWNで上下スクロール  |  画面タップまたは「戻る」でタイトルへ",
                     "Use UP/DOWN to scroll ranks  |  Tap or press BACK to return",
                     "Pakai UP/DOWN untuk geser peringkat  |  Ketuk atau KEMBALI untuk tutup")
            : dc1_tr("画面タップまたは「戻る」でタイトルへ（名前登録はクリア／ゲームオーバー時）",
                     "Tap anywhere or press BACK to return (names are recorded on Clear / Game Over)",
                     "Ketuk layar atau KEMBALI untuk tutup (nama diisi saat Clear / Game Over)");
        draw_text_centered(font, frame, footer, card_cx, card_y + card_h - 36, 15.5f, 0x9FD2FF);
    }

    void draw(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        if (!frame) return;
        frame->assign(size_t(kScreenW) * kScreenH * 4, 0);
        for (size_t i = 3; i < frame->size(); i += 4) (*frame)[i] = 255;

        draw_side_panels(font, *frame);
        if (help_open) {
            if (phase == Phase::Title) draw_title(font, *frame);
            else if (phase == Phase::DifficultySelect) draw_difficulty_select(font, *frame);
            else if (phase == Phase::CharSelect || phase == Phase::PartnerSelect) draw_select(font, *frame);
            else draw_playfield(font, *frame);
            draw_help_overlay(font, *frame);
            return;
        }
        if (phase == Phase::Opening) { draw_opening(font, *frame); }
        else if (phase == Phase::Title) { draw_title(font, *frame); }
        else if (phase == Phase::DifficultySelect) { draw_difficulty_select(font, *frame); }
        else if (phase == Phase::CharSelect || phase == Phase::PartnerSelect) { draw_select(font, *frame); }
        else if (phase == Phase::StageSelect) { draw_stage_select(font, *frame); }
        else if (phase == Phase::Playing || phase == Phase::StageIntro ||
                 phase == Phase::Paused || phase == Phase::TimeOver) {
            draw_playfield(font, *frame);
            if (phase == Phase::Paused) draw_overlay(font, *frame);
        } else {
            draw_overlay(font, *frame);
        }

        // Smooth fade-in transition across phase changes (Opening -> Title -> StageIntro -> Clear)
        if (fade_ms > 0) {
            const uint8_t fa = uint8_t(std::clamp((fade_ms * 220) / 300, 0, 220));
            fill_rect(*frame, kPlayX, kPlayY, kPlayW, kPlayH, 0, 0, 0, fa);
        }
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
    impl_->enter_opening();
    return true;
}

void Dc1ShootMinigame::update(uint32_t elapsed_ms) { impl_->update(elapsed_ms); }
void Dc1ShootMinigame::pointer(int action, int x, int y) { impl_->pointer(action, x, y); }
void Dc1ShootMinigame::key(Dc2dmMinigame::Key k) { impl_->key(k); }
void Dc1ShootMinigame::draw(const FontRenderer* font, std::vector<uint8_t>* frame) const { impl_->draw(font, frame); }

bool Dc1ShootMinigame::active() const { return impl_->phase != Phase::Finished; }
Dc1ShootMinigame::Edition Dc1ShootMinigame::edition() const { return impl_->edition; }
Dc1ShootMinigame::Phase Dc1ShootMinigame::phase() const { return impl_->phase; }
Dc1ShootMinigame::Difficulty Dc1ShootMinigame::difficulty() const { return impl_->difficulty; }
void Dc1ShootMinigame::set_difficulty(Difficulty diff) { impl_->difficulty = diff; }
float Dc1ShootMinigame::player_damage_multiplier() const { return impl_->player_dmg_multiplier(); }
float Dc1ShootMinigame::enemy_multiplier() const { return impl_->enemy_hp_multiplier(); }
int Dc1ShootMinigame::stage_number() const { return impl_->stage_index + 1; }
int Dc1ShootMinigame::stage_count() const { return impl_->stage_count(); }
int Dc1ShootMinigame::score() const { return impl_->score; }
int Dc1ShootMinigame::lives() const { return impl_->lives; }
int Dc1ShootMinigame::power() const { return impl_->power; }
int Dc1ShootMinigame::max_power() const { return impl_->max_power; }
int Dc1ShootMinigame::weapon_level() const { return impl_->weapon_level; }
int Dc1ShootMinigame::boss_hp() const { return impl_->boss_hp; }
int Dc1ShootMinigame::boss_max_hp() const { return impl_->boss_max_hp; }
int Dc1ShootMinigame::accumulated_damage() const { return impl_->combo_dmg > 0 ? impl_->combo_dmg : impl_->total_stage_dmg; }
int Dc1ShootMinigame::combo_hits() const { return impl_->combo_hits; }
bool Dc1ShootMinigame::suit_active() const { return impl_->suit_mode; }
bool Dc1ShootMinigame::firing() const { return impl_->fire_held || impl_->manual_fire_burst_ms > 0; }
int Dc1ShootMinigame::selected_character() const { return impl_->current_char_variant(); }
int Dc1ShootMinigame::selected_partner() const { return impl_->selected_partner; }
const std::vector<Dc1ShootMinigame::RankingEntry>& Dc1ShootMinigame::rankings() const { return impl_->rankings; }
const std::string& Dc1ShootMinigame::player_name() const { return impl_->custom_player_name; }
void Dc1ShootMinigame::set_player_name(const std::string& name) {
    impl_->custom_player_name = sanitize_player_name(name, "MIHARU");
    impl_->save_rankings();
}
void Dc1ShootMinigame::submit_ranking_entry(int score, int stage, Difficulty diff, const std::string& name) {
    const RankingEntry e{score, std::max(1, stage), impl_->current_char_variant(), impl_->selected_partner, int(diff), name};
    const int idx = impl_->insert_ranking_entry(e);
    if (idx >= 0) impl_->last_recorded_rank_idx = idx;
}
bool Dc1ShootMinigame::begin_record_name_entry(int score, int stage, Difficulty diff) {
    const RankingEntry e{score, std::max(1, stage), impl_->current_char_variant(), impl_->selected_partner,
                         int(diff), impl_->custom_player_name};
    const int idx = impl_->predict_ranking_index(e);
    if (idx < 0) return false;
    impl_->pending_rank_entry = e;
    impl_->pending_rank_pos = idx;
    impl_->pending_rank_active = true;
    impl_->open_record_name_entry(Phase::GameOver);
    return true;
}
int64_t Dc1ShootMinigame::ranking_priority_score(int score, Difficulty diff) {
    return ranking_priority_for(score, int(diff));
}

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

bool Dc1ShootMinigame::take_voice_blob_request(std::vector<uint8_t>* out) {
    if (!out || impl_->voice_queue.empty()) return false;
    *out = std::move(impl_->voice_queue.front());
    impl_->voice_queue.pop_front();
    return true;
}

} // namespace dc4scene
