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
constexpr Dc1ShootRect kFix2WarnMain = {0, 336, 452, 162};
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

constexpr std::array<StageMeta, 14> kShoot2Stages = {{
    {"Stage 01", 400, 0, 1.0f, 1.0f, -1, 8}, {"Stage 02", 460, 1, 1.0f, 1.0f, -1, 8},
    {"Stage 03", 520, 2, 1.0f, 1.0f, -1, 8}, {"Stage 04", 580, 3, 1.0f, 1.0f, -1, 8},
    {"Stage 05", 640, 4, 1.0f, 1.0f, -1, 8}, {"Stage 06", 700, 1, 1.0f, 1.0f, -1, 8},
    {"Stage 07", 760, 2, 1.0f, 1.0f, -1, 8}, {"Stage 08", 820, 3, 1.0f, 1.0f, -1, 8},
    {"Stage 09", 880, 4, 1.0f, 1.0f, -1, 8}, {"Stage 10", 940, 2, 1.0f, 1.0f, -1, 8},
    {"Stage 11", 1000, 3, 1.0f, 1.0f, -1, 8}, {"Stage 12", 1080, 4, 1.0f, 1.0f, -1, 8},
    {"Stage 13", 1180, 3, 1.0f, 1.0f, -1, 8}, {"Stage 14 - Final", 1320, 4, 1.0f, 1.0f, -1, 8},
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
    int selected_partner = 0;
    int stage_index = 0;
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

    // Damage accumulation & stagger tracking
    int combo_dmg = 0;
    int combo_hits = 0;
    int combo_timer_ms = 0;
    int total_stage_dmg = 0;
    int stagger_dmg = 0;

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

    // Audio queue
    bool bgm_pending = false;
    bool bgm_stop_only = false;
    std::string bgm_path;
    std::deque<std::string> se_queue;

    // Loaded shared & stage images
    Image opening_bg, title_bg, title_text, select_bg, select_sheet;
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
        return edition == Edition::AfterBanana1 ? diff_spec().player_dmg_mul : 1.0f;
    }

    float enemy_hp_multiplier() const {
        const auto& meta = current_stage_meta();
        if (edition != Edition::AfterBanana1) return 1.0f;
        return diff_spec().enemy_hp_mul * meta.hp_mul;
    }

    float enemy_spd_multiplier() const {
        const auto& meta = current_stage_meta();
        if (edition != Edition::AfterBanana1) return 1.0f;
        return diff_spec().enemy_spd_mul * meta.spd_mul;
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
        static constexpr const char* kDefaultNames[5] = {"MIHARU", "SAKURA", "KOTORI", "NEMU", "MOE"};
        for (int i = 0; i < kMaxRanking; ++i) {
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
                    const char* fallback = kCharNames[std::clamp(entry.character, 0, 2)];
                    entry.name = sanitize_player_name(rest, fallback);
                } else {
                    entry.difficulty = int(Difficulty::Normal);
                    entry.name = kCharNames[std::clamp(entry.character, 0, 2)];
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
            const char* fallback = kCharNames[std::clamp(e.character, 0, 2)];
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
        const char* fallback = kCharNames[std::clamp(e.character, 0, 2)];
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
        const int diff_val = (edition == Edition::AfterBanana1) ? int(difficulty) : int(Difficulty::Normal);
        const std::string fallback = (dc4::get_language() == dc4::Language::Japanese)
            ? std::string("美春") : std::string(kCharNames[std::clamp(selected_char, 0, 2)]);
        const std::string default_name = sanitize_player_name(custom_player_name, fallback);
        const RankingEntry candidate{score, stage_index + 1, selected_char, selected_partner, diff_val, default_name};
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
        phase = Phase::Ranking;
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
            player_cfg.suit_frames.clear();
            // Exact non-clipped Banana Suit Miharu rect in mg/mchar00.CRX (zero chroma green).
            player_cfg.suit_frames.push_back(kMiharuSuitRect);
            max_power = 200; // Authentic dcshoot.exe energy cap (0..200, starts at 100)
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
            max_power = std::max(50, player_cfg.max_power);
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
        phase = Phase::Title;
        menu_cursor = 0;
        pointer_down = false;
        dragging_player = false;
        trigger_fade(260);
        queue_bgm("music/05.pcm");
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
        score = 0;
        items_collected = 0;
        lives = (edition == Edition::AfterBanana1) ? diff_spec().lives : player_cfg.lives;
        weapon_level = 0;
        power = (edition == Edition::AfterBanana1) ? 100 : max_power;
        energy_f = float(power);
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
        if (edition == Edition::AfterBanana1) {
            energy_f = std::max(energy_f, 100.0f);
            power = int(std::lround(energy_f));
        } else {
            energy_f = float(max_power);
            power = max_power;
        }
        sp_stock = (edition == Edition::AfterBanana2 && selected_partner == 2) ? 3 : 0;

        boss_max_hp = std::max(100, int(std::lround(float(meta.hp) * enemy_hp_multiplier())));
        boss_hp = boss_max_hp;
        boss_x = float(kNativeW + 10);
        const int bw = stage_art.poses.empty() ? 220 : stage_art.poses[0].w;
        boss_target_x = float(std::clamp(kNativeW - bw + 24, 285, 420));
        boss_y = 12.0f;
        boss_vy = (1.15f + 0.14f * float(stage_index % 5)) * enemy_spd_multiplier();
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
        phase_timer_ms = edition == Edition::AfterBanana1 ? 2200 : 1100;
        trigger_fade(280);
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

        // Authentic DCWS dcshoot.exe weapon damage (Lv1=6, Lv2=12, Lv3=18) x difficulty multiplier.
        int dmg = 0;
        if (edition == Edition::AfterBanana1) {
            static constexpr int kBaseWpnDmg[3] = {6, 12, 18};
            dmg = std::max(1, int(std::lround(float(kBaseWpnDmg[wlv]) * player_dmg_multiplier())));
            fire_cooldown_ms = std::max(150, reload);
        } else {
            dmg = 14 + wlv * 8;
            if (selected_partner == 1) dmg = (dmg * 13) / 10;
            fire_cooldown_ms = std::max(140, reload - 40);
        }

        const float sx = px + 44.0f;
        const float sy = py + 20.0f;

        if (edition == Edition::AfterBanana1 && wlv == 2) {
            // Authentic Lv3 Banana Bunch: 3-way spread (0x40BC9D loop 0..2)
            player_shots.push_back({sx, sy, spd, 0.0f, dmg, wlv, 0, false});
            player_shots.push_back({sx, sy - 10.0f, spd * 0.96f, -2.35f, dmg, wlv, 0, false});
            player_shots.push_back({sx, sy + 10.0f, spd * 0.96f, 2.35f, dmg, wlv, 0, false});
        } else if (edition == Edition::AfterBanana2 && selected_char == 2) {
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
        } else {
            player_shots.push_back({sx, sy, spd, 0.0f, dmg, wlv, 0, false});
        }
        queue_se(edition == Edition::AfterBanana1 ? (wlv == 1 ? 3 : 2) : 1);
    }

    bool can_trigger_special() const {
        if (phase != Phase::Playing || sp_active_ms > 0) return false;
        if (edition == Edition::AfterBanana1) return energy_f >= 100.0f;
        return bomb_charge >= 100 || sp_stock > 0;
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

        if (sp_stock > 0) --sp_stock;
        else bomb_charge = 0;
        sp_active_ms = 1400;
        const bool is_tomomiku = (selected_partner == 2);
        player_invuln_ms = std::max(player_invuln_ms, is_tomomiku ? 3000 : 1800);
        for (const auto& b : enemy_bullets) {
            explosions.push_back({b.x, b.y, 0, 260, false});
        }
        score += int(enemy_bullets.size()) * 150;
        enemy_bullets.clear();

        int dmg = 150;
        if (selected_partner == 1) dmg = 230;
        else if (is_tomomiku) dmg = 90;
        damage_boss(dmg, boss_x + 120.0f, boss_y + 180.0f, true, 2, true);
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

    void spawn_boss_attack() {
        const auto& meta = current_stage_meta();
        const float ox = boss_x + 64.0f;
        const float oy = std::clamp(boss_y + 160.0f + float((next_rand() % 140) - 70), 70.0f, 410.0f);
        const float dx = (px + 28.0f) - ox;
        const float dy = (py + 28.0f) - oy;
        const float dist = std::max(1.0f, std::hypot(dx, dy));
        const float base_spd = (3.2f + 0.16f * float(stage_index)) * enemy_spd_multiplier();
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

        // After Banana 2 fallback stage patterns
        const int pat = meta.pattern;
        if (pat == 0) {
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
            for (int i = -2; i <= 2; ++i) {
                const float ang = 3.14159f + float(i) * 0.24f;
                enemy_bullets.push_back({ox, oy, std::cos(ang) * base_spd, std::sin(ang) * base_spd, 11.0f, 1, 0, 7000});
            }
        } else if (pat == 2) {
            const float aim = std::atan2(dy, dx);
            for (int i = -1; i <= 1; ++i) {
                const float spd = base_spd + float(std::abs(i)) * 0.4f;
                enemy_bullets.push_back({ox, oy, std::cos(aim + float(i) * 0.16f) * spd,
                                         std::sin(aim + float(i) * 0.16f) * spd, 12.0f, 3, 0, 7000});
            }
        } else if (pat == 3) {
            for (int i = 0; i < 4; ++i) {
                const float by = 80.0f + float(i) * 105.0f + float((boss_wave % 2) * 35);
                enemy_bullets.push_back({ox, by, -base_spd * 0.95f, 0.0f, 13.0f, 2, 0, 7000});
            }
            enemy_bullets.push_back({ox, oy, (dx / dist) * (base_spd * 1.25f),
                                     (dy / dist) * (base_spd * 1.25f), 12.0f, 4, 0, 7000});
        } else if (boss_wave % 4 == 0) {
            enemy_bullets.push_back({ox, std::clamp(py + 28.0f, 90.0f, 390.0f), -base_spd * 1.9f, 0.0f, 18.0f, 5, 0, 4000});
        } else {
            const float aim = std::atan2(dy, dx);
            for (int i = -2; i <= 2; ++i) {
                const float ang = aim + float(i) * 0.20f;
                enemy_bullets.push_back({ox, oy, std::cos(ang) * (base_spd * 1.05f),
                                         std::sin(ang) * (base_spd * 1.05f), 10.0f, (i & 1) ? 0 : 1, 0, 7000});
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

    // Authentic dcshoot.exe 0x409130 mask zone decoder:
    // 0 = miss, 1 = normal body (0,0,0), 2 = weak point crit (128,128,128), 3 = special zone (100,100,100)
    int hit_boss_zone(float sx, float sy) const {
        if (stage_art.poses.empty()) {
            const bool inside = sx >= boss_x && sx <= boss_x + 220.0f && sy >= boss_y && sy <= boss_y + 380.0f;
            if (!inside) return 0;
            return (sy >= boss_y + 60.0f && sy <= boss_y + 160.0f) ? 2 : 1;
        }
        const size_t idx = size_t(std::clamp(boss_pose, 0, int(stage_art.poses.size()) - 1));
        const Image& sprite = stage_art.poses[idx];
        const int lx = int(sx - boss_x);
        const int ly = int(sy - boss_y);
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
        const float zone_mul = (hit_zone == 2 && !is_sp) ? 1.25f : (hit_zone == 3 ? 1.10f : 1.0f);
        const int dmg = std::max(1, int(std::lround(float(base_dmg) * zone_mul)));
        boss_hp = std::max(0, boss_hp - dmg);
        boss_flash_ms = is_sp ? 240 : 100;

        // Damage accumulation & stagger cry/hurt reaction
        combo_dmg += dmg;
        ++combo_hits;
        combo_timer_ms = 2400;
        total_stage_dmg += dmg;
        stagger_dmg += dmg;
        if (dmg_popups.size() < 24) {
            dmg_popups.push_back({hit_x, hit_y, dmg, hit_zone == 2 && !is_sp, is_sp, 0});
        }
        if (edition == Edition::AfterBanana1 && stagger_dmg >= 180 && stage_art.poses.size() > 1) {
            stagger_dmg = 0;
            boss_pose = 1; // Authentic cry/hurt pose (st1_01 Nemu cry, st2_01 Moe hurt, st3_01 Kotori shock...)
            boss_cry_ms = 900;
            boss_pose_ms = 900;
        }

        if (edition == Edition::AfterBanana1) {
            const int hit_pts = is_sp ? 500 : (hit_zone == 2 ? 50 : (hit_zone == 3 ? 20 : 10));
            score += hit_pts;
            if (!big_fx) {
                energy_f = std::min(float(max_power), energy_f + (hit_zone == 2 ? 2.2f : 1.0f));
                power = int(std::lround(energy_f));
            }
        } else {
            const int score_mul = (selected_partner == 0) ? 125 : 100;
            score += (dmg * 10 * score_mul) / 100;
            if (!big_fx) bomb_charge = std::min(100, bomb_charge + 4);
        }
        explosions.push_back({hit_x, hit_y, 0, big_fx ? 460 : 260, big_fx});
        if (!is_sp && edition == Edition::AfterBanana1) queue_se(5);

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
            // Authentic dcshoot.exe 0x40EC00 Result Bonus math
            last_stage_bonus = (stage_index + 1) * 5000;
            last_time_bonus = time_sec * 5000;
            last_life_bonus = lives * 10000;
        } else {
            last_stage_bonus = (stage_index + 1) * 5000;
            last_time_bonus = time_sec * 100;
            last_life_bonus = lives * 2000;
        }
        score += last_stage_bonus + last_time_bonus + last_life_bonus;
        queue_se(edition == Edition::AfterBanana1 ? 12 : 10);
        phase = Phase::StageClear;
        phase_timer_ms = 450;
        trigger_fade(240);
    }

    void damage_player() {
        if (player_invuln_ms > 0) return;
        const bool infinite = (edition == Edition::AfterBanana1) && diff_spec().infinite_lives;
        if (!infinite) --lives;
        weapon_level = std::max(0, weapon_level - 1);
        player_invuln_ms = 2200;
        explosions.push_back({px + 28.0f, py + 28.0f, 0, 380, true});
        enemy_bullets.clear();
        queue_se(edition == Edition::AfterBanana1 ? 7 : 5);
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
            if (edition == Edition::AfterBanana1) {
                // Authentic dcshoot.exe 0x40D020: TimeOver zip-out -> advances to next stage!
                enemy_bullets.clear();
                laser_charge_ms = 0;
                timeover_vx = -10.0f;
                phase = Phase::TimeOver;
                phase_timer_ms = 2200;
                trigger_fade(180);
                return;
            }
            record_ranking();
            phase = Phase::GameOver;
            phase_timer_ms = 400;
            queue_bgm_stop();
            return;
        }

        // Energy gauge: PC AfterBanana1 drains -10/sec (-1 per 100ms) in Banana Suit & regenerates gently.
        const float dt_sec = float(dt_ms) / 1000.0f;
        const float suit_drain = (edition == Edition::AfterBanana1) ? 10.0f : 22.0f;
        const float energy_regen = (edition == Edition::AfterBanana1) ? 4.5f : 7.5f;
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

        // Telegraphed laser release (bell laser / star-eye laser / sakura beam)
        if (laser_charge_ms > 0) {
            laser_charge_ms = std::max(0, laser_charge_ms - int(dt_ms));
            if (laser_charge_ms == 0) {
                const float lspd = 6.8f * enemy_spd_multiplier();
                enemy_bullets.push_back({boss_x + 20.0f, laser_charge_y, -lspd, 0.0f,
                                         20.0f, 5, 0, 3200, 0.0f, 0.0f, 0.0f});
                set_boss_pose_safe(laser_charge_pose, 450);
                queue_se(13);
            }
        }

        // Boss vertical patrol (pauses briefly while staggered/crying or firing laser)
        if (boss_cry_ms <= 0 && laser_charge_ms <= 0) {
            const float phase_boost = (edition == Edition::AfterBanana1 && boss_hp_phase() > 0) ? 1.2f : 1.0f;
            boss_y += boss_vy * phase_boost * step;
            if (boss_y < -40.0f) { boss_y = -40.0f; boss_vy = std::abs(boss_vy); }
            if (boss_y > 110.0f) { boss_y = 110.0f; boss_vy = -std::abs(boss_vy); }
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

        // Advance player shots & check weak-point boss collision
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
            const int zone = hit_boss_zone(s.x + 18.0f, s.y + 18.0f);
            if (zone > 0) {
                const int dmg = s.damage;
                const float hx = s.x + 18.0f, hy = s.y + 18.0f;
                player_shots.erase(player_shots.begin() + ptrdiff_t(i));
                damage_boss(dmg, hx, hy, false, zone, false);
                if (phase != Phase::Playing) return;
                continue;
            }
            ++i;
        }
        for (auto& sp : spawned_splits) player_shots.push_back(sp);

        // Advance enemy bullets (gravity arcs + sine-wave notes) & check player hitbox
        const float pcx = px + 32.0f;
        const float pcy = py + 32.0f;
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
            const float hit_r = b.radius + (suit_mode ? 24.0f : 11.0f);
            const bool hit = (b.style == 5)
                ? (std::abs(b.y - pcy) <= (suit_mode ? 34.0f : 22.0f) && pcx <= b.x + 300.0f && pcx >= b.x - 310.0f)
                : (std::hypot(b.x - pcx, b.y - pcy) <= hit_r);
            if (hit) {
                if (suit_mode) {
                    explosions.push_back({b.x, b.y, 0, 200, false});
                    score += 50;
                    if (edition == Edition::AfterBanana1) {
                        energy_f = std::min(float(max_power), energy_f + 3.0f);
                        power = int(std::lround(energy_f));
                    } else {
                        bomb_charge = std::min(100, bomb_charge + 2);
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
            if (std::hypot((it.x + 20.0f) - pcx, (it.y + 20.0f) - pcy) <= 38.0f) {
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
            scroll_y -= 0.95f * step; // Authentic dcshoot.exe -1px/frame upward scroll!
            update_sakura_petals(dt, true);
            const float total_h = float(std::size(kOpeningLinesJp)) * 38.0f + 80.0f;
            if (scroll_y < -total_h) enter_title();
            return;
        }
        if (phase == Phase::StageIntro) {
            phase_timer_ms = std::max(0, phase_timer_ms - int(dt));
            const float total_intro = edition == Edition::AfterBanana1 ? 2200.0f : 1100.0f;
            const float t = 1.0f - float(phase_timer_ms) / total_intro;
            // Smooth ease-out boss slide-in from right during the final half of StageIntro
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
                if (stage_index + 1 < stage_count()) {
                    start_stage(stage_index + 1);
                } else {
                    record_ranking();
                    scroll_y = 480.0f;
                    phase = Phase::Victory;
                    phase_timer_ms = 400;
                    trigger_fade(280);
                }
            }
            return;
        }
        if (phase == Phase::Victory && edition == Edition::AfterBanana1) {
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
            phase = Phase::CharSelect;
            menu_cursor = selected_char;
        } else if (menu_cursor == 1) {
            phase = Phase::Ranking;
        } else {
            queue_bgm_stop();
            phase = Phase::Finished;
        }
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
            queue_se(2);
            start_new_run();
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
                queue_se(2);
                start_new_run();
            } else {
                difficulty = Difficulty(i);
                queue_se(0);
            }
            return;
        }
    }

    void retry_after_gameover() {
        finalize_pending_ranking_default();
        if (edition == Edition::AfterBanana1 && diff_spec().reset_to_stage1) {
            start_new_run();
            return;
        }
        lives = (edition == Edition::AfterBanana1) ? diff_spec().lives : player_cfg.lives;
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
                scroll_y = 480.0f;
                seed_sakura_petals(20);
                phase = Phase::Victory;
                phase_timer_ms = 400;
                trigger_fade(280);
            }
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
        if (phase == Phase::Opening) {
            queue_se(2);
            enter_title();
            return;
        }
        if (phase == Phase::Title && kBtnHelpMargin.contains(x, y)) { open_help(false); return; }
        if (phase == Phase::Title) { handle_title_tap(x, y); return; }
        if (phase == Phase::DifficultySelect) { handle_difficulty_tap(x, y); return; }
        if (phase == Phase::CharSelect || phase == Phase::PartnerSelect) { handle_select_tap(x, y); return; }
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
            else if (k == K::Accept) { queue_se(2); start_new_run(); }
            else if (k == K::Cancel) enter_title();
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
        if (phase == Phase::NameEntry) {
            handle_name_entry_key(k);
            return;
        }
        if (phase == Phase::Ranking) {
            if (k == K::Cancel || k == K::Accept) enter_title();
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
            draw_panel_button(font, frame, kBtnMenuOk, dc1_ui_start(), "", true, 54, 126, 84);
            draw_panel_button(font, frame, kBtnMenuX, dc1_ui_back(), "", false, 64, 72, 118);
            return;
        }
        if (phase == Phase::CharSelect || phase == Phase::PartnerSelect) {
            draw_panel_button(font, frame, kBtnMenuOk,
                              phase == Phase::CharSelect ? dc1_ui_next() : dc1_ui_start(), "", true, 54, 126, 84);
            draw_panel_button(font, frame, kBtnMenuX, dc1_ui_back(), "", false, 64, 72, 118);
            return;
        }
        if (phase == Phase::NameEntry) {
            draw_panel_button(font, frame, kBtnMenuOk, dc1_tr("決定", "SAVE", "SIMPAN"), "", true, 36, 132, 82);
            draw_panel_button(font, frame, kBtnMenuX, dc1_ui_back(), "", false, 64, 72, 118);
            return;
        }
        if (phase == Phase::Ranking) {
            draw_panel_button(font, frame, kBtnMenuX, dc1_ui_back(), "", false, 64, 72, 118);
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
        draw_text(font, frame, "STAGE " + std::to_string(stage_index + 1) + "/" + std::to_string(stage_count()),
                  14, 244, 17.0f, 0xCFE4FF);
        if (edition == Edition::AfterBanana1) {
            static constexpr const char* kDiffTags[5] = {"V.EASY", "EASY", "NORMAL", "HARD", "V.HARD"};
            const char* diff_tag = kDiffTags[std::clamp(int(difficulty), 0, 4)];
            draw_text(font, frame, diff_tag, 14, 270, 16.0f, 0xFFE680);
            char mul_buf[32];
            std::snprintf(mul_buf, sizeof(mul_buf), "ATK x%.2f", player_dmg_multiplier());
            draw_text(font, frame, mul_buf, 14, 294, 15.0f, 0xA8F0C6);
            std::snprintf(mul_buf, sizeof(mul_buf), "ENM x%.2f", enemy_hp_multiplier());
            draw_text(font, frame, mul_buf, 14, 316, 15.0f, 0xFFAEAE);
        } else {
            draw_text(font, frame, kCharNames[selected_char], 14, 276, 17.0f, 0xFFFFFF);
            draw_text(font, frame, std::string("+ ") + kPartnerNames[selected_partner], 14, 302, 16.0f, 0xA8F0C6);
        }

        const char* wpn_names[3] = {"LV1 BANANA", "LV2 CHOCO", "LV3 BUNCH"};
        draw_text(font, frame, edition == Edition::AfterBanana1 ? wpn_names[std::clamp(weapon_level, 0, 2)]
                                                                : ("WPN LV " + std::to_string(weapon_level + 1)),
                  14, 348, 16.0f, 0xFFD27D);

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
        if (edition == Edition::AfterBanana1) {
            sp_sub = (power >= 200) ? "READY x2" : (power >= 100 ? "READY" : (std::to_string(power) + "/100"));
        } else {
            sp_sub = sp_stock > 0 ? ("x" + std::to_string(sp_stock)) : (std::to_string(bomb_charge) + "%");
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
        for (const auto& p : sakura_petals) {
            if (fix1.valid()) {
                blit_native(frame, fix1, kFix1Sakura[p.frame & 3], p.x, p.y, alpha);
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
        fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 10, 12, 26, 118);
        draw_sakura_petals(frame, 210);

        const int cx = kPlayX + kPlayW / 2;
        const dc4::Language active_lang = dc4::get_language();
        const char16_t* const* lines = kOpeningLinesJp;
        size_t line_count = std::size(kOpeningLinesJp);
        if (active_lang == dc4::Language::Indonesian) {
            lines = kOpeningLinesId;
            line_count = std::size(kOpeningLinesId);
        } else if (active_lang == dc4::Language::English) {
            lines = kOpeningLinesEn;
            line_count = std::size(kOpeningLinesEn);
        }
        for (size_t i = 0; i < line_count; ++i) {
            const float ly = scroll_y + float(i) * 38.0f;
            if (ly < -40.0f || ly > float(kNativeH) + 12.0f) continue;
            const std::u16string line(lines[i]);
            if (line.empty()) continue;
            draw_u16_centered_shadow(font, frame, line, cx, to_screen_y(ly), 26.0f, 0xFFFFFF);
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
        draw_text_centered(font, frame, dc1_tr(
                           "美春の攻撃力・敵倍率・残機ルールを選択（ステージごとに段階上昇）",
                           "Choose Player DMG, Enemy multiplier & lives rule (stages scale 1.00x - 1.35x)",
                           "Pilih multiplier DMG, musuh & aturan nyawa (tiap stage juga naik bertahap)"),
                           cx, to_screen_y(54), 16.5f, 0xCFE4FF);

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
        draw_text_centered(font, frame, dc1_tr(
                           "ステージ倍率: St1 x1.00 | St2 x1.08 | St3 x1.16 | St4 x1.25 | St5 x1.35",
                           "Stage Scaling: St1 x1.00 | St2 x1.08 | St3 x1.16 | St4 x1.25 | St5 x1.35",
                           "Stage Scaling: St1 x1.00 | St2 x1.08 | St3 x1.16 | St4 x1.25 | St5 x1.35"),
                           cx, to_screen_y(438), 16.0f, 0x9FD2FF);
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

        // Player sprite (Banana Suit / Eating Banana / Normal flying; blink when invulnerable)
        const bool show_suit = suit_mode || (sp_active_ms > 0 && edition == Edition::AfterBanana2);
        const bool blink_hide = player_invuln_ms > 0 && !show_suit && ((player_invuln_ms / 80) % 2 == 0);
        if (!blink_hide) {
            if (show_suit && player_sheet.valid() && !player_cfg.suit_frames.empty()) {
                const size_t fi = size_t((player_anim_ms / player_cfg.anim_ms) % int(player_cfg.suit_frames.size()));
                blit_native(frame, player_sheet, player_cfg.suit_frames[fi], px - 4.0f, py - 8.0f);
            } else if (edition == Edition::AfterBanana1 && miharu_eat_ms > 0 && player_sheet.valid()) {
                const size_t fi = size_t((player_anim_ms / player_cfg.anim_ms) % 2);
                blit_native(frame, player_sheet, kMiharuEatFrames[fi], px, py);
            } else if (player_sheet.valid() && !player_cfg.body_frames.empty()) {
                const size_t fi = size_t((player_anim_ms / player_cfg.anim_ms) % int(player_cfg.body_frames.size()));
                blit_native(frame, player_sheet, player_cfg.body_frames[fi], px, py);
            } else {
                fill_rect(frame, to_screen_x(px), to_screen_y(py), 64, 64,
                          show_suit ? 255 : 255, show_suit ? 236 : 198, show_suit ? 32 : 70);
            }
        }

        // Telegraphed laser aim warning line + pulsing charge ring before Bell/Star/Sakura laser fires
        if (laser_charge_ms > 0) {
            const int ly = to_screen_y(laser_charge_y);
            const uint8_t pulse = uint8_t(110 + ((anim_clock_ms / 40) % 2) * 110);
            fill_rect(frame, kPlayX, ly - 3, to_screen_x(boss_x + 40.0f) - kPlayX, 6, 130, 220, 255, pulse);
            if (fix1.valid()) {
                const int ri = (anim_clock_ms / 90) % 3;
                blit_scaled(frame, fix1, kSpRings[ri], to_screen_x(boss_x + 12.0f) - 48, ly - 48, 96, 96, pulse);
            }
        }

        // Enemy bullets (authentic unclipped sprites from tama.CRX, fix1.CRX rings, & stage giant props!)
        for (const auto& b : enemy_bullets) {
            if (edition == Edition::AfterBanana1 && b.style == 8 && stage_art.prop.valid()) {
                // Giant throwable stage prop (Dictionary Book / Giant Fist / Giant Sakura Branch)
                const float prop_scale = (stage_index == 0) ? 0.42f : 0.68f;
                const int dw = to_screen_size(float(stage_art.prop.w) * prop_scale);
                const int dh = to_screen_size(float(stage_art.prop.h) * prop_scale);
                blit_scaled(frame, stage_art.prop, {0, 0, stage_art.prop.w, stage_art.prop.h},
                            to_screen_x(b.x) - dw / 2, to_screen_y(b.y) - dh / 2, dw, dh);
            } else if (edition == Edition::AfterBanana1 && b.style == 7 && fix1.valid()) {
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

        // StageIntro: swirling sakura petals + exact unclipped PC warning banner!
        if (phase == Phase::StageIntro) {
            draw_sakura_petals(frame, 240);
            if (edition == Edition::AfterBanana1 && fix2.valid()) {
                blit_native(frame, fix2, kFix2WarnMain, 94, 78);
                blit_native(frame, fix2, {0, 528, 100, 64}, 88, 268);
                blit_native(frame, fix2, {456, std::clamp(stage_index, 0, 4) * 80, 216, 80}, 182, 252);
                blit_native(frame, fix2, {288, 528, 168, 64}, 392, 268);
            } else {
                draw_text_centered(font, frame, current_stage_meta().name,
                                   kPlayX + kPlayW / 2, to_screen_y(204), 32.0f, 0xFFE680);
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
        if (edition == Edition::AfterBanana1 && diff_spec().infinite_lives) {
            if (fix1.valid()) blit_native(frame, fix1, {0, 64, 32, 32}, 14.0f, 424.0f);
            draw_text(font, frame, dc1_tr("× 無限", "x INF", "x INF"), to_screen_x(52.0f), to_screen_y(428.0f), 24.0f, 0xFFE66D);
        } else {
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
        }

        // Enemy HP bar at bottom-right (exact verified fix1.CRX rects: y=616..642 frame, y=664..671 orange fill)
        const int hp_x = to_screen_x(330), hp_y = to_screen_y(418), hp_w = to_screen_size(292), hp_h = to_screen_size(14);
        if (edition == Edition::AfterBanana1 && fix1.valid()) {
            blit_native(frame, fix1, {480, 616, 319, 27}, 318, 408);
            const int fill_w = (290 * boss_hp) / std::max(1, boss_max_hp);
            if (fill_w > 0) blit_native(frame, fix1, {480, 664, fill_w, 8}, 336, 424);
        } else {
            fill_rect(frame, hp_x, hp_y, hp_w, hp_h, 42, 16, 24, 215);
            const int fill_hp = (hp_w * boss_hp) / std::max(1, boss_max_hp);
            fill_rect(frame, hp_x, hp_y, fill_hp, hp_h, 255, 132, 48);
            stroke_rect(frame, hp_x, hp_y, hp_w, hp_h, 245, 245, 255, 2);
            draw_text(font, frame, "ENEMY", hp_x, hp_y - 22, 16.0f, 0xFF5A5A);
        }

        // Power / Skill Energy gauge (PC 0..200: exact rows y=34..61 frame, y=41..49 blue, y=32..49 red)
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
                                       ((edition == Edition::AfterBanana1 && diff_spec().reset_to_stage1)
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
            if (edition == Edition::AfterBanana1) {
                fill_rect(frame, kPlayX, kPlayY, kPlayW, kPlayH, 8, 12, 26, 92);
                draw_sakura_petals(frame, 200);
                const int cx = kPlayX + kPlayW / 2;
                const dc4::Language active_lang = dc4::get_language();
                const char16_t* const* elines = kEndingLinesJp;
                size_t eline_count = std::size(kEndingLinesJp);
                if (active_lang == dc4::Language::Indonesian) {
                    elines = kEndingLinesId;
                    eline_count = std::size(kEndingLinesId);
                } else if (active_lang == dc4::Language::English) {
                    elines = kEndingLinesEn;
                    eline_count = std::size(kEndingLinesEn);
                }
                for (size_t i = 0; i < eline_count; ++i) {
                    const float ly = scroll_y + float(i) * 38.0f;
                    if (ly < -40.0f || ly > 315.0f) continue;
                    const std::u16string line(elines[i]);
                    if (!line.empty()) draw_u16_centered_shadow(font, frame, line, cx, to_screen_y(ly), 24.0f, 0xFFFFFF);
                }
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
            if (edition == Edition::AfterBanana1) {
                draw_difficulty_pill(font, frame, card_x + 114, info_y, 164, 28, r.difficulty);
            }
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
        if (edition == Edition::AfterBanana1) {
            draw_text_centered(font, frame,
                               dc1_tr("高難易度ほど順位倍率UP（ベリーハード x1.65 > ハード x1.35 > 標準 x1.00）",
                                      "Higher difficulty ranks higher (V.Hard x1.65 > Hard x1.35 > Normal x1.00)",
                                      "Difficulty lebih sulit diprioritaskan (V.Hard x1.65 > Hard x1.35 > Normal x1.00)"),
                               card_cx, card_y + 56, 15.5f, 0x9FD2FF);
        }
        fill_rect(frame, card_x + 28, card_y + 84, card_w - 56, 2, 110, 140, 200);

        const uint32_t rank_colors[5] = {0xFFD760, 0xE2ECFF, 0xF0B27A, 0x9FD2FF, 0x9FD2FF};
        for (size_t i = 0; i < rankings.size() && i < 5; ++i) {
            const auto& r = rankings[i];
            const ScreenRect rr = ranking_row_rect(int(i));
            const bool highlight_new = (last_recorded_rank_idx == int(i));
            fill_rect(frame, rr.x, rr.y, rr.w, rr.h,
                      highlight_new ? 40 : (i % 2 == 0 ? 24 : 18),
                      highlight_new ? 58 : (i % 2 == 0 ? 36 : 26),
                      highlight_new ? 108 : (i % 2 == 0 ? 68 : 52),
                      highlight_new ? 225 : 175);
            if (highlight_new) {
                stroke_rect(frame, rr.x, rr.y, rr.w, rr.h, 255, 224, 100, 2);
            }

            draw_text(font, frame, "#" + std::to_string(i + 1), rr.x + 14, rr.y + 24, 29.0f, rank_colors[i]);
            if (ranking_faces.valid()) {
                const int fi = std::clamp(r.character, 0, 4);
                blit_scaled(frame, ranking_faces, {0, fi * 72, 64, 72}, rr.x + 76, rr.y + 10, 56, 66);
            }

            const std::string display_name = r.name.empty()
                ? std::string(kCharNames[std::clamp(r.character, 0, 2)]) : r.name;
            draw_text(font, frame, display_name, rr.x + 150, rr.y + 10, 25.0f,
                      highlight_new ? 0xFFE66D : 0xFFFFFF);

            if (edition == Edition::AfterBanana1) {
                const int d = std::clamp(r.difficulty, 0, int(kDifficultySpecs.size()) - 1);
                const auto& sp = kDifficultySpecs[size_t(d)];
                draw_difficulty_pill(font, frame, rr.x + 150, rr.y + 48, 152, 28, d);
                char meta_buf[64];
                std::snprintf(meta_buf, sizeof(meta_buf), "St %d  |  ATK x%.2f  ENM x%.2f",
                              r.stage, sp.player_dmg_mul, sp.enemy_hp_mul);
                draw_text(font, frame, meta_buf, rr.x + 314, rr.y + 52, 15.5f, 0xB8D0F4);

                char wt_buf[32];
                std::snprintf(wt_buf, sizeof(wt_buf), "Rank x%.2f", sp.rank_weight);
                draw_text_right(font, frame, wt_buf, rr.x + rr.w - 18, rr.y + 52, 15.0f, 0x93C5FD);
            } else {
                draw_text(font, frame, "Stage " + std::to_string(r.stage), rr.x + 150, rr.y + 50, 18.0f, 0x9FBCE8);
            }
            draw_text_right(font, frame, format_score(r.score), rr.x + rr.w - 18, rr.y + 12, 29.0f, 0xA8F0C6);
        }

        draw_text_centered(font, frame,
                           dc1_tr("画面タップまたは「戻る」でタイトルへ（名前登録はクリア／ゲームオーバー時）",
                                  "Tap anywhere or press BACK to return (names are recorded on Clear / Game Over)",
                                  "Ketuk layar atau KEMBALI untuk tutup (nama diisi saat Clear / Game Over)"),
                           card_cx, card_y + card_h - 36, 15.5f, 0x9FD2FF);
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
    if (edition == Edition::AfterBanana1) impl_->enter_opening();
    else impl_->enter_title();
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
int Dc1ShootMinigame::selected_character() const { return impl_->selected_char; }
int Dc1ShootMinigame::selected_partner() const { return impl_->selected_partner; }
const std::vector<Dc1ShootMinigame::RankingEntry>& Dc1ShootMinigame::rankings() const { return impl_->rankings; }
const std::string& Dc1ShootMinigame::player_name() const { return impl_->custom_player_name; }
void Dc1ShootMinigame::set_player_name(const std::string& name) {
    impl_->custom_player_name = sanitize_player_name(name, "MIHARU");
    impl_->save_rankings();
}
void Dc1ShootMinigame::submit_ranking_entry(int score, int stage, Difficulty diff, const std::string& name) {
    const RankingEntry e{score, std::max(1, stage), impl_->selected_char, impl_->selected_partner, int(diff), name};
    const int idx = impl_->insert_ranking_entry(e);
    if (idx >= 0) impl_->last_recorded_rank_idx = idx;
}
bool Dc1ShootMinigame::begin_record_name_entry(int score, int stage, Difficulty diff) {
    const RankingEntry e{score, std::max(1, stage), impl_->selected_char, impl_->selected_partner,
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

} // namespace dc4scene
