#include "arisa32/log_screen.h"
#include "arisa32/resource.h"
#include "arisa32/asset_input.h"

#include <algorithm>
#include <cstdio>
#include <cctype>
#include <cmath>
#include <fstream>

#include "arisa32/crm.h"
#include "arisa32/crx.h"
#include "arisa32/messtream.h"

namespace dc4ui {

namespace {

constexpr int kDalSegnoBackX = 1234, kDalSegnoBackY = 672;

bool read_crx(const std::string& data_dir, const char* rel, dc4scene::Image* out,
              const char* subdir = "/SYSTEM") {
    const std::string dir = data_dir + "/GRP" + subdir;
    const std::string resolved = dc4::find_file_ci(dir, rel);
    std::vector<uint8_t> buf;
    dc4::AssetInput in(dc4::resolve_asset(resolved.empty() ? dir + "/" + rel : dir + "/" + resolved),
                     std::ios::binary);
    if (!in) return false;
    buf.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    dc4::CrxInfo info;
    std::vector<uint8_t> rgba;
    std::string err;
    if (!dc4::crx_decode(buf.data(), buf.size(), &rgba, &info, &err)) return false;
    out->name = rel;
    out->w = info.width;
    out->h = info.height;
    out->rgba = std::move(rgba);
    return true;
}

// SJIS speaker names in face-grid order (BKLOGCHIP cells, 8 columns from
// y=370). Cell 29 is the blank/silhouette face used for speakers not on the
// grid (unknown characters, nicknames); 30/31 are empty.
// Names verified against 0x6A speaker commands across all 512 MES scripts.
const struct { const char* sjis; int id; } kFaceNames[] = {
    {"\x88\xea\x93\x6f", 0},             // 0 一登
    {"\x97\x4c\x97\xa2\x90\xb2", 1},     // 1 有里栖
    {"\x97\x4c\x97\xa2\x8d\xe7", 2},     // 2 有里咲
    {"\x93\xf1\x94\x54", 3},             // 3 二乃
    {"\xe6\x7d\x8e\x71", 4},             // 4 諳子
    {"\x82\xd0\x82\xe6\x82\xe8", 5},     // 5 ひより
    {"\x8e\x8d\x96\xbc", 6},             // 6 詩名
    {"\x96\xa2\x89\x48", 7},             // 7 未羽
    {"\x82\xbf\x82\xe6\x8e\x71", 8},     // 8 ちよ子 (0x82E6, not 0x82E5)
    {"\x43\x48\x4f\x43\x4f", 9},         // 9 CHOCO (ASCII in scripts)
    {"\x90\x99\x95\xc0", 10},            // 10 杉並
    {"\x8a\x90\x95\xfb", 11},            // 11 叶方
    {"\x8c\xb3", 12},                    // 12 元
    {"\x90\xf2", 13},                    // 13 泉
    {"\x82\x6a\x82\x8f\x82\x94\x82\x8f\x82\x71\x82\x68", 14},  // 14 ＫｏｔｏＲＩ (fullwidth)
    {"\x8b\xd5\x97\xa2", 15},            // 15 琴里
    {"\x83\x41\x83\x8a\x83\x58", 16},    // 16 アリス
    {"\x82\xbf\x82\xa5\x82\xb5", 17},    // 17 ちぇし (script form)
    {"\x88\xb2", 18},                    // 18 梓
    {"\x83\x89\x83\x89", 19},            // 19 ララ
    {"\x83\x8a\x83\x8a", 20},            // 20 リリ
    {"\x83\x8b\x83\x8b", 21},            // 21 ルル
    {"\x8e\xd1\x8a\xf3", 22},            // 22 紗希
    {"\x8f\xae\x8f\x83", 23},            // 23 尚純 (script form)
    {"\x97\x4a\x8e\x9f", 24},            // 24 憂次
    {"\x8f\x5c\x98\x61\x8e\x71", 25},    // 25 十和子
    {"\x8e\x4f\x94\xfc", 26},            // 26 三美
    {"\x90\xb3\x89\xc0", 27},            // 27 正佳
    {"\x89\xc2\x94\xbf", 28},            // 28 可帆
};
// Extra script speaker names mapped onto grid cells (verified off the art
// where possible; 29 is the silhouette placeholder for anything unknown).
const struct { const char* sjis; int id; } kFaceAliases[] = {
    {"\x94\xfc\x8f\x74", 26},            // 美春 (Miu) -> 三美 cell
    {"\x89\xc2\x8f\x83", 28},            // 可純 -> 可帆 cell
    {"\x82\x67\x82\x68\x82\x6e\x82\x6e", 9},   // ＣＨＯＣＯ fullwidth -> CHOCO cell
};

int text_width(const std::u16string& text, int size) {
    int w = 0;
    for (char16_t ch : text) w += ch < 0x100 || (ch >= 0xFF61 && ch <= 0xFF9F) ? size / 2 : size;
    return w;
}

const struct { const char16_t* name; int id; } kDC2DMFaceNames[] = {
    {u"音姫",0}, {u"Otome",0}, {u"由夢",1}, {u"Yume",1},
    {u"小恋",2}, {u"Koko",2}, {u"ななか",3}, {u"Nanaka",3},
    {u"杏",4}, {u"Anzu",4}, {u"美夏",5}, {u"Minatsu",5},
    {u"エリカ",6}, {u"Erika",6}, {u"渉",7}, {u"Wataru",7},
    {u"茜",8}, {u"Akane",8}, {u"麻耶",9}, {u"Maya",9},
    {u"まゆき",10}, {u"Mayuki",10}, {u"杉並",11}, {u"Suginami",11},
    {u"さくら",12}, {u"Sakura",12}, {u"水越",13}, {u"舞佳",13},
    {u"Mizukoshi",13}, {u"Maika",13}, {u"Yuki",14}, {u"由姫",14},
    {u"Yuto",15}, {u"勇斗",15}, {u"イベール",16}, {u"Hiver",16},
    {u"Yver",16}, {u"Yvel",16}, {u"Yve",16}, {u"Ivair",16},
    {u"Ybel",16}, {u"Yvers",16}, {u"Yoshiyuki",17}, {u"義之",17},
    {u"立夏",18}, {u"森園",18}, {u"Rikka",18}, {u"Morizono",18},
    {u"桜姫",20}, {u"Yuuki",20}, {u"はりまお",24}, {u"Harimao",24}
};

bool dm_hit(int x, int y, int left, int top, int width, int height) {
    return x >= left * 5 / 4 && x < (left + width) * 5 / 4 &&
           y >= top * 5 / 4 && y < (top + height) * 5 / 4;
}

int dm_row_at(int x, int y, int scroll, size_t count) {
    for (int slot = 0; slot < 4 && scroll + slot < int(count); ++slot)
        if (scroll + slot >= 0 && dm_hit(x, y, 200, 25 + slot * 133, 680, 120))
            return scroll + slot;
    return -1;
}

}  // namespace

LogRow capture_log_row(dc4scene::SceneRunner& scene, int line) {
    LogRow row;
    row.name = dc4scene::sjis_to_utf16(scene.speaker());
    row.text = scene.visible_text();
    row.voice = scene.last_voice();
    row.script = scene.script_name();
    row.line = line;
    scene.capture_state(&row.snapshot);
    row.thumb = scene.capture_thumbnail(LogRow::kThumbW, LogRow::kThumbH);
    return row;
}

std::vector<std::u16string> LogScreen::text_lines(const std::u16string& text, bool latin, bool dc2dm,
                                              const dc4scene::FontRenderer* font,
                                              bool force_proportional, int custom_size) {
    const int size = custom_size > 0 ? custom_size : (dc2dm ? (force_proportional ? 20 : 22) : (latin ? 18 : 22));
    const bool proportional = dc2dm && font && (force_proportional || font->is_pretendard_jp_bold());
    // The Japanese MES already lays out its lines. Only wrap unusually long
    // lines at the row's right edge; 545px incorrectly split a 25-cell line.
    const int wrap = dc2dm ? 506 : (latin ? 545 : 720);
    auto space = [](char16_t ch) { return ch == u' ' || ch == u'\t' || ch == u'\u3000'; };
    auto cjk = [](char16_t ch) {
        return (ch >= 0x2E80 && ch <= 0x9FFF) || (ch >= 0xAC00 && ch <= 0xD7AF) ||
               (ch >= 0xFF00 && ch <= 0xFFEF);
    };
    std::u16string normalized;
    for (size_t i = 0; i < text.size(); ++i) {
        const char16_t ch = text[i];
        if (ch == u'\r') continue;
        if (ch == u'\n' && latin) {
            if (!normalized.empty() && !space(normalized.back()) &&
                i + 1 < text.size() && !space(text[i + 1]) &&
                text[i + 1] != u'\n' && text[i + 1] != u'\r') normalized.push_back(u' ');
        } else normalized.push_back(ch);
    }
    std::vector<std::u16string> lines;
    size_t begin = 0;
    while (begin < normalized.size()) {
        const size_t newline = normalized.find(u'\n', begin);
        const size_t end = newline == std::u16string::npos ? normalized.size() : newline;
        if (begin == end) lines.emplace_back();
        while (begin < end) {
            size_t take = begin, last_break = begin;
            int width = 0;
            while (take < end) {
                const char16_t ch = normalized[take];
                const int cell = proportional ? font->glyph_advance(ch,float(size)) :
                    (ch < 0x100 || (ch >= 0xFF61 && ch <= 0xFF9F) ? size / 2 : size) - (dc2dm ? 1 : 0);
                if (width + cell > wrap && take > begin) {
                    if (last_break > begin) take = last_break;
                    break;
                }
                width += cell;
                if (space(ch)) {
                    size_t next = take + 1;
                    while (next < end && space(normalized[next])) ++next;
                    last_break = next;
                } else if (cjk(ch) || ch == u'-' || ch == u'/' || ch == u'\\') last_break = take + 1;
                ++take;
            }
            lines.push_back(normalized.substr(begin, take - begin));
            begin = take;
        }
        if (newline == std::u16string::npos) break;
        begin = newline + 1;
    }
    return lines;
}

bool LogScreen::load(const std::string& data_dir) {
    back_={};chip_={};inline_bar_={};inline_note_={};
    dc4::MesFile main;
    const bool main_ok = main.load_file(data_dir + "/MES/main.mes");
    dc3pp_ = main_ok && dc4::is_dc3pp_version(main.version);
    dc3dd_ = main_ok && dc4::is_dc3dd_version(main.version);
    dc3wy_ = main_ok && (dc4::is_dc3wy_version(main.version) || dc3dd_);
    dc2dm_ = main_ok && (main.dialect == dc4::MesDialect::ClassicDM || dc3pp_);
    const auto ds_version = dc4::dalsegno_game_version(data_dir);
    if (!dc4::dalsegno_script_matches(ds_version, main.version)) return false;
    dalsegno_if_ = dc4::is_dalsegno_if_version(ds_version);
    dalsegno_ = ds_version != 0;
    if (dalsegno_) {
        read_crx(data_dir, "bar.CRX", &inline_bar_, "");
        read_crx(data_dir, "onp.CRX", &inline_note_, "");
    }
    dc2dm_text_rgb_ = dc3pp_ ? 0xFFFFFF : 0xC8A0DC;
    dc2dm_selected_rgb_ = 0xFFFFFF;
    dc2dm_selected_reverse_ = 0;
    if (dc2dm_ && !dc3pp_) {
        dc4::MesFile log;
        if (log.load_file(data_dir + "/MES/LOG.mes")) {
            dc4::MesStream stream(log);
            dc4::MesCommand command;
            while (stream.next(&command)) {
                if (command.op != 0x6E || command.kind != dc4::CmdKind::Words4) continue;
                const unsigned index = command.words[0], red = command.words[1],
                               green = command.words[2], blue = command.words[3];
                if (red > 255 || green > 255 || blue > 255) continue;
                const uint32_t rgb = (red << 16) | (green << 8) | blue;
                if (index == 15) dc2dm_text_rgb_ = rgb;
                if (index == 7) dc2dm_selected_rgb_ = rgb;
            }
        }
    }
    const char* back_name = (dalsegno_ || dc3wy_) ? "LOGBACK.CRX" : dc2dm_ ? "LOG_BACK.CRX" : "BKLOGBACK.CRX";
    const char* chip_name = (dalsegno_ || dc3wy_) ? "LOGCHIP.CRX" : dc2dm_ ? "LOG_CHIP.CRX" : "BKLOGCHIP.CRX";
    if (!read_crx(data_dir, back_name, &back_)) return false;
    if (!read_crx(data_dir, chip_name, &chip_)) {back_={};return false;}
    face_names_.clear();
    for (const auto& entry : kFaceNames)
        face_names_.push_back(dc4scene::sjis_to_utf16(entry.sjis));
    alias_names_.clear();
    for (const auto& entry : kFaceAliases)
        alias_names_.push_back({dc4scene::sjis_to_utf16(entry.sjis), entry.id});
    return true;
}

int LogScreen::face_id(const std::u16string& name, const std::string& script) const {
    if (name.empty()) return -1;  // narration: no face at all
    if (dc3dd_) {
        std::u16string key = name;
        for (char16_t& ch : key) {
            if (ch == u'_') ch = u' ';
            else if (ch >= u'A' && ch <= u'Z') ch = char16_t(ch - u'A' + u'a');
        }
        static const struct { const char16_t* name; int id; } kDc3ddFaces[] = {
            {u"シャルル", 0}, {u"charles", 0}, {u"suara charles", 0},
            {u"リッカ", 1}, {u"立夏", 1}, {u"rikka", 1}, {u"ricca", 1}, {u"suara rikka", 1}, {u"suara ricca", 1},
            {u"姫乃", 2}, {u"himeno", 2}, {u"suara himeno", 2},
            {u"サラ", 3}, {u"さら", 3}, {u"sara", 3}, {u"sarah", 3}, {u"suara sara", 3},
            {u"葵", 4}, {u"aoi", 4}, {u"suara aoi", 4},
            {u"さくら", 5}, {u"sakura", 5}, {u"suara sakura", 5},
            {u"すもも", 6}, {u"sumomo", 6}, {u"suara sumomo", 6},
            {u"四季", 7}, {u"shiki", 7}, {u"suara shiki", 7},
            {u"陽子", 8}, {u"洋子", 8}, {u"youko", 8}, {u"yoko", 8}, {u"suara youko", 8},
            {u"耕助", 9}, {u"kousuke", 9}, {u"kosuke", 9},
            {u"杉並", 10}, {u"suginami", 10},
            {u"美琴", 11}, {u"mikoto", 11},
            {u"音夢", 12}, {u"nemu", 12},
            {u"ことり", 13}, {u"kotori", 13},
            {u"萌", 14}, {u"moe", 14},
            {u"眞子", 15}, {u"mako", 15},
            {u"美春", 16}, {u"miharu", 16},
            {u"音姫", 17}, {u"otome", 17},
            {u"由夢", 18}, {u"yume", 18},
            {u"ななか", 19}, {u"nanaka", 19},
            {u"小恋", 20}, {u"koko", 20},
            {u"杏", 21}, {u"anzu", 21},
            {u"茜", 22}, {u"akane", 22},
            {u"アイシア", 23}, {u"aisia", 23},
            {u"美夏", 24}, {u"minatsu", 24},
            {u"小鳥遊", 25}, {u"エリザベス", 28}, {u"elizabeth", 28},
            {u"ジル", 29}, {u"jill", 29},
            {u"悠姫", 30}, {u"yuuki", 30},
        };
        for (const auto& entry : kDc3ddFaces)
            if (key == entry.name) return entry.id;
        return 31; // Silhouette cell (1, 5) in DC3DD LOGCHIP.CRX.
    }
    if (dc3wy_) {
        std::u16string key = name;
        for (char16_t& ch : key) {
            if (ch == u'_') ch = u' ';
            else if (ch >= u'A' && ch <= u'Z') ch = char16_t(ch - u'A' + u'a');
        }
        static const struct { const char16_t* name; int id; } kDc3wyFaces[] = {
            {u"リッカ", 0}, {u"立夏", 0}, {u"rikka", 0}, {u"ricca", 0}, {u"ricca greenwood", 0}, {u"suara rikka", 0}, {u"suara ricca", 0},
            {u"シャルル", 1}, {u"charles", 1}, {u"suara charles", 1},
            {u"姫乃", 2}, {u"himeno", 2}, {u"suara himeno", 2},
            {u"サラ", 3}, {u"さら", 3}, {u"sara", 3}, {u"sarah", 3}, {u"suara sara", 3}, {u"suara sarah", 3},
            {u"葵", 4}, {u"aoi", 4}, {u"suara aoi", 4},
            {u"四季", 5}, {u"shiki", 5}, {u"suara shiki", 5},
            {u"美琴", 6}, {u"mikoto", 6}, {u"suara mikoto", 6},
            {u"すもも", 7}, {u"sumomo", 7}, {u"suara sumomo", 7},
            {u"メアリー", 8}, {u"mary", 8},
            {u"エドワード", 9}, {u"edward", 9},
            {u"瑠璃香", 10}, {u"rurika", 10},
            {u"ジル", 11}, {u"jill", 11},
            {u"さくら", 12}, {u"sakura", 12},
            {u"杉並", 13}, {u"suginami", 13},
            {u"耕助", 14}, {u"kousuke", 14}, {u"kosuke", 14},
            {u"イアン", 15}, {u"ian", 15},
            {u"エト", 16}, {u"eto", 16},
            {u"巴", 17}, {u"tomoe", 17},
            {u"エリザベス", 18}, {u"elizabeth", 18},
            {u"マリカ", 20}, {u"marika", 20},
        };
        for (const auto& entry : kDc3wyFaces)
            if (key == entry.name) return entry.id;
        return 23; // Silhouette cell (5, 3) for Kiyotaka and other spoken lines.
    }
    if (dc3pp_) {
        std::u16string key = name;
        for (char16_t& ch : key) {
            if (ch == u'_') ch = u' ';
            else if (ch >= u'A' && ch <= u'Z') ch = char16_t(ch - u'A' + u'a');
        }
        static const struct { const char16_t* name; int id; } kDc3ppFaces[] = {
            {u"葵", 0}, {u"葵の声", 0}, {u"aoi", 0}, {u"suara aoi", 0},
            {u"さら", 1}, {u"さらの声", 1}, {u"sara", 1}, {u"suara sara", 1},
            {u"姫乃", 2}, {u"姫乃の声", 2}, {u"妄想の姫乃", 2}, {u"himeno", 2}, {u"suara himeno", 2},
            {u"立夏", 3}, {u"立夏の声", 3}, {u"rikka", 3}, {u"suara rikka", 3},
            {u"シャルル", 4}, {u"シャルルの声", 4}, {u"charles", 4}, {u"suara charles", 4},
            {u"杉並", 5}, {u"杉並の声", 5}, {u"suginami", 5}, {u"suara suginami", 5},
            {u"すもも", 6}, {u"すももの声", 6}, {u"sumomo", 6}, {u"suara sumomo", 6},
            {u"陽子", 7}, {u"洋子", 7}, {u"youko", 7}, {u"yoko", 7},
            {u"悠姫", 8}, {u"yuuki", 8}, {u"yuki", 8},
            {u"耕助", 9}, {u"耕助の声", 9}, {u"kousuke", 9}, {u"kosuke", 9}, {u"suara kousuke", 9}, {u"suara kosuke", 9},
            {u"さくら", 10}, {u"sakura", 10},
            {u"美琴", 11}, {u"美琴の声", 11}, {u"mikoto", 11}, {u"suara mikoto", 11},
            {u"美夏", 12}, {u"美夏の声", 12}, {u"minatsu", 12}, {u"mika", 12}, {u"suara minatsu", 12},
            {u"さらのお父さん", 13}, {u"ayah sara", 13}, {u"ayahnya sara", 13}, {u"sara's father", 13},
            {u"さらのお母さん", 14}, {u"ibu sara", 14}, {u"ibunya sara", 14}, {u"sara's mother", 14},
            {u"四季", 15}, {u"四季の声", 15}, {u"shiki", 15}, {u"suara shiki", 15},
            {u"夕陽", 16}, {u"夕陽の声", 16}, {u"yuuhi", 16}, {u"yuhi", 16}, {u"suara yuuhi", 16},
            {u"ゆず", 17}, {u"ゆずの声", 17}, {u"yuzu", 17}, {u"suara yuzu", 17},
            {u"清隆", 18}, {u"妄想の清隆", 18}, {u"kiyotaka", 18},
        };
        for (const auto& entry : kDc3ppFaces)
            if (key == entry.name) return entry.id;
        return -2;
    }
    if (dc2dm_) {
        int id = -2;
        for (const auto& entry : kDC2DMFaceNames)
            if (name == entry.name) { id = entry.id; break; }
        std::string basename = script.substr(script.find_last_of("/\\") + 1);
        const auto dot = basename.find_last_of('.');
        if (dot != std::string::npos) basename.resize(dot);
        std::string lower = basename;
        for (char& ch : lower) ch = char(std::tolower(static_cast<unsigned char>(ch)));
        const auto prefix = [&](const char* value) { return lower.rfind(value, 0) == 0; };
        if (id == 0) {
            for (const char* value : {"suc61","suc65","suc66","suc68","suc69","suc71","suc74","suc75"})
                if (prefix(value)) return 19;
            for (const char* value : {"suc60_1110_f1_otm","suc60_1121_a1_otm","suc60_1205_b1_otm",
                                     "suc60_1224_a1_otm","suc60_1231_f1_otm"})
                if (basename == value) return 19;
        } else if (id == 20) {
            for (const char* value : {"suc65","suc66","suc68","suc69"})
                if (prefix(value)) return 21;
            for (const char* value : {"suc71","suc74_0131","suc74_0201","suc74_0203",
                                     "suc74_0214","suc74_0325"})
                if (prefix(value)) return 22;
            if (prefix("suc74") || prefix("suc75")) return 23;
        }
        return id;
    }
    for (size_t i = 0; i < face_names_.size(); ++i)
        if (face_names_[i] == name) return int(i);
    for (const auto& alias : alias_names_)
        if (alias.first == name) return alias.second;
    int rom = dc4::romanized_face_id(name);
    if (rom >= 0) return rom;
    return -2;  // unknown speaker: silhouette cell 29 + dynamic name text
}

void LogScreen::blit(const dc4scene::Image& img, int sx, int sy, int sw, int sh,
                     int dx, int dy, std::vector<uint8_t>* frame) const {
    for (int y = 0; y < sh; ++y) {
        const int fy = dy + y;
        if (fy < 0 || fy >= dc4scene::kScreenH) continue;
        const int iy = sy + y;
        if (iy < 0 || iy >= img.h) continue;
        for (int x = 0; x < sw; ++x) {
            const int fx = dx + x;
            if (fx < 0 || fx >= dc4scene::kScreenW) continue;
            const int ix = sx + x;
            if (ix < 0 || ix >= img.w) continue;
            const uint8_t* src = &img.rgba[(size_t(iy) * img.w + ix) * 4];
            if (!src[3]) continue;
            uint8_t* dst = &(*frame)[(size_t(fy) * dc4scene::kScreenW + fx) * 4];
            const int a = src[3];
            for (int c = 0; c < 3; ++c)
                dst[c] = uint8_t((int(src[c]) * a + int(dst[c]) * (255 - a)) / 255);
            dst[3] = 255;
        }
    }
}

// White glyphs with the font's built-in dark outline, matching the message
// window. Rasterizes a tight bounds buffer like the shell's overlay_text.
void LogScreen::draw_text(const dc4scene::FontRenderer& font, const std::u16string& text,
                          int x, int baseline, std::vector<uint8_t>* frame, int size,
                          const dc4scene::Image* inline_dash, const dc4scene::Image* inline_note) const {
    if (text.empty()) return;
    const int measured = inline_dash || inline_note
        ? font.text_width(text, float(size), false, false, 0, inline_dash, inline_note)
        : text_width(text, size);
    const int width = std::min(measured + 8, dc4scene::kScreenW - x + 2);
    if (width <= 0) return;
    const int height = size + 16;
    std::vector<uint8_t> pixels(size_t(width) * height * 4, 0);
    font.rasterize_line(text, 2, size + 8, &pixels, width, height, float(size),
                        0xFFFFFF, false, 0, false, 0, 0, 1, true, inline_dash, inline_note);
    const int top = baseline - size - 8;
    for (int py = 0; py < height; ++py) {
        for (int px = 0; px < width; ++px) {
            const int dx = x - 2 + px, dy = top + py;
            if (dx < 0 || dy < 0 || dx >= dc4scene::kScreenW || dy >= dc4scene::kScreenH) continue;
            const uint8_t* src = &pixels[(size_t(py) * width + px) * 4];
            if (!src[3]) continue;
            uint8_t* dst = &(*frame)[(size_t(dy) * dc4scene::kScreenW + dx) * 4];
            for (int c = 0; c < 3; ++c)
                dst[c] = uint8_t((int(src[c]) * src[3] + int(dst[c]) * (255 - src[3])) / 255);
            dst[3] = 255;
        }
    }
}

// Blit a raw RGBA buffer (the captured scene thumbnail) into the frame.
void LogScreen::blit_image(const std::vector<uint8_t>& rgba, int w, int h,
                           int dx, int dy, std::vector<uint8_t>* frame) const {
    if (rgba.size() != size_t(w) * h * 4) return;
    for (int y = 0; y < h; ++y) {
        const int fy = dy + y;
        if (fy < 0 || fy >= dc4scene::kScreenH) continue;
        for (int x = 0; x < w; ++x) {
            const int fx = dx + x;
            if (fx < 0 || fx >= dc4scene::kScreenW) continue;
            const uint8_t* src = &rgba[(size_t(y) * w + x) * 4];
            if (!src[3]) continue;
            uint8_t* dst = &(*frame)[(size_t(fy) * dc4scene::kScreenW + fx) * 4];
            const int a = src[3];
            for (int c = 0; c < 3; ++c)
                dst[c] = uint8_t((int(src[c]) * a + int(dst[c]) * (255 - a)) / 255);
            dst[3] = 255;
        }
    }
}

void LogScreen::blit_scaled_image(const std::vector<uint8_t>& rgba, int sw, int sh,
                                  int dx, int dy, int dw, int dh,
                                  std::vector<uint8_t>* frame) const {
    if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0 || rgba.size() != size_t(sw) * sh * 4) return;
    for (int y = 0; y < dh; ++y) {
        const int fy = dy + y;
        if (fy < 0 || fy >= dc4scene::kScreenH) continue;
        const float sy = (y + 0.5f) * float(sh) / float(dh) - 0.5f;
        const int y0 = std::clamp(int(std::floor(sy)), 0, sh - 1);
        const int y1 = std::min(y0 + 1, sh - 1);
        const float wy = std::clamp(sy - y0, 0.0f, 1.0f);
        for (int x = 0; x < dw; ++x) {
            const int fx = dx + x;
            if (fx < 0 || fx >= dc4scene::kScreenW) continue;
            const float sx = (x + 0.5f) * float(sw) / float(dw) - 0.5f;
            const int x0 = std::clamp(int(std::floor(sx)), 0, sw - 1);
            const int x1 = std::min(x0 + 1, sw - 1);
            const float wx = std::clamp(sx - x0, 0.0f, 1.0f);
            const uint8_t* p00 = &rgba[(size_t(y0) * sw + x0) * 4];
            const uint8_t* p10 = &rgba[(size_t(y0) * sw + x1) * 4];
            const uint8_t* p01 = &rgba[(size_t(y1) * sw + x0) * 4];
            const uint8_t* p11 = &rgba[(size_t(y1) * sw + x1) * 4];
            uint8_t* dst = &(*frame)[(size_t(fy) * dc4scene::kScreenW + fx) * 4];
            for (int c = 0; c < 3; ++c) {
                const float top = p00[c] + (p10[c] - p00[c]) * wx;
                const float bot = p01[c] + (p11[c] - p01[c]) * wx;
                dst[c] = uint8_t(std::clamp(int(std::lround(top + (bot - top) * wy)), 0, 255));
            }
            dst[3] = 255;
        }
    }
}

void LogScreen::draw(const std::vector<LogRow>& rows, int scroll, bool thumbnails,
                     int mouse_x, int mouse_y, const dc4scene::FontRenderer& font,
                     std::vector<uint8_t>* frame) {
    if (!loaded() || !frame || frame->size()!=size_t(dc4scene::kScreenW)*dc4scene::kScreenH*4) return;
    if(dalsegno_) {draw_dalsegno(rows,scroll,thumbnails,mouse_x,mouse_y,font,frame);return;}
    if(dc3wy_) {draw_dc3wy(rows,scroll,thumbnails,mouse_x,mouse_y,font,frame);return;}
    if(dc2dm_) {draw_dc2dm(rows,scroll,mouse_x,mouse_y,font,frame);return;}
    // Opaque full-screen background: title, rules, track and arrows are baked in.
    blit(back_, 0, 0, back_.w, back_.h, 0, 0, frame);

    const int count = int(rows.size());
    for (int slot = 0; slot < kVisibleRows; ++slot) {
        const int index = scroll + slot;
        if (index < 0 || index >= count) continue;
        const LogRow& row = rows[size_t(index)];
        const int top = kTopY + slot * kRowPitch;

        // Row bar (sub_404EE0 0x4057F4: chip (0,220)-(1203,343) at (20, top+14)).
        blit(chip_, 0, 220, 1203, 123, 20, top + 14, frame);

        // Speaker face at (20, top+18); the pink name plate is baked into
        // each grid cell. Speakers not on the grid (unknown characters,
        // nicknames) use the silhouette cell 29 plus a dynamic name text.
        // Narration (empty name) shows no face, matching the original.
        const int id = face_id(row.name);
        if (id >= 0) {
            const int cx = 151 * (id % 8);
            const int cy = 121 * (id / 8) + 370;
            blit(chip_, cx, cy, 150, 120, 20, top + 18, frame);
        } else if (id == -2) {
            // Unknown speaker: silhouette placeholder (cell 29) + name text.
            blit(chip_, 151 * (29 % 8), 121 * (29 / 8) + 370, 150, 120, 20, top + 18, frame);
            int bytes = 0;
            for (char16_t ch : row.name) bytes += ch < 0x100 ? 1 : 2;
            const int x = bytes >= 20 ? 75 - 3 * bytes : 48 - 4 * bytes;
            draw_text(font, row.name, x, top + 36, frame);
        }

        // The original keeps the speaker portrait/name visible and draws a
        // separate 16:9 scene preview between it and the scene-jump button.
        if (thumbnails && jump_hit(mouse_x, mouse_y, scroll, rows.size()) == index)
            blit_image(row.thumb, LogRow::kThumbW, LogRow::kThumbH, 184, top + 38, frame);

        // Keep the Japanese script's newlines and indentation. The supplied
        // original row has 36px line spacing; translations keep their reflow.
        {
            const int font_size = latin_mode_ ? 18 : 22;
            const int line_pitch = latin_mode_ ? 24 : 36;
            int baseline = top + (latin_mode_ ? 44 : 49);
            for (const auto& line : text_lines(row.text, latin_mode_)) {
                if (baseline >= top + kRowPitch) break;
                draw_text(font, line, 480, baseline, frame, font_size);
                baseline += line_pitch;
            }
        }

        // Scene-jump button (0x405ABD): region (328,top+28)-(488,top+62),
        // art (362,52)-(488,87), hover (492,52)-(618,87).
        const bool jump_hover = jump_hit(mouse_x, mouse_y, scroll, rows.size()) == index;
        blit(chip_, jump_hover ? 492 : 362, 52, 126, 35, 328, top + 28, frame);
        // Voice-replay button (0x405B7E), only when the row has a voice.
        if (!row.voice.empty()) {
            const bool voice_hover = voice_hit(mouse_x, mouse_y, scroll, rows.size()) == index;
            blit(chip_, voice_hover ? 492 : 362, 12, 126, 34, 328, top + 68, frame);
        }
    }

    // Thumbnail checkbox (0x4058C9): box (0,6)-(29,37) at (327,44), hover
    // (31,6)-(61,37), label (76,0)-(310,38) at (356,38), check (310,0)-(341,32).
    const bool check_hover = checkbox_hit(mouse_x, mouse_y);
    blit(chip_, check_hover ? 31 : 0, 6, 29, 31, 327, 44, frame);
    blit(chip_, 76, 0, 234, 38, 356, 38, frame);
    if (thumbnails) blit(chip_, 310, 0, 31, 32, 327, 44, frame);

    // Back button (sub_4010F0): art (640,8)-(744,47) at (1100,672),
    // hover (640,47)-(744,89); region (1100,672)-(1216,712).
    blit(chip_, 640, back_hit(mouse_x, mouse_y) ? 47 : 8, 104, 39, 1100, 672, frame);

    // Scroll thumb (Backlog_InitGraphics 0x406061): art (1200,38)-(1224,68)
    // at x=1232, y = 82 + 582 * scrolled fraction over the TOTAL row count
    // (native: 582 * current / total), hidden with <= 4 rows.
    if (rows.size() > kVisibleRows)
        blit(chip_, 1200, 38, 24, 30, 1232, thumb_y(rows.size(), scroll), frame);
}

bool LogScreen::back_hit(int x, int y) const {
    if (dalsegno_) return x >= kDalSegnoBackX - 20 && x < dc4scene::kScreenW &&
                          y >= kDalSegnoBackY - 20 && y < dc4scene::kScreenH;
    if (dc3wy_) return dm_hit(x, y, 906, 514, 118, 60);
    if (dc2dm_) return dm_hit(x, y, 936, 504, 84, 68);
    return x >= 1100 && x < 1216 && y >= 672 && y < 712;
}

bool LogScreen::checkbox_hit(int x, int y) const {
    if (dalsegno_if_) return x >= 12 && x < 265 && y >= 62 && y < 100;
    if (dc3dd_) return dm_hit(x, y, 8, 80, 192, 36);
    if(dc2dm_ || dc3wy_ || dalsegno_)return false;
    return x >= 327 && x < 666 && y >= 38 && y < 76;
}

static int row_at(int x, int y, int scroll, size_t row_count, int dy0, int dy1) {
    if (x < 328 || x >= 488) return -1;
    for (int slot = 0; slot < LogScreen::kVisibleRows; ++slot) {
        const int index = scroll + slot;
        if (index < 0 || index >= int(row_count)) break;
        const int top = LogScreen::kTopY + slot * LogScreen::kRowPitch;
        if (y >= top + dy0 && y < top + dy1) return index;
    }
    return -1;
}

int LogScreen::jump_hit(int x, int y, int scroll, size_t row_count) const {
    if(dalsegno_) return dalsegno_row_hit(x,y,scroll,row_count,false);
    if(dc3wy_) {
        for (int slot = 0; slot < 4 && scroll + slot < int(row_count); ++slot) {
            const int top = 18 + slot * 138;
            if (scroll + slot >= 0 && dm_hit(x, y, 200, top, 678, 124)) return scroll + slot;
        }
        return -1;
    }
    if(dc2dm_) {
        return row_count && dm_hit(x, y, 28, 66, 160, 48)
            ? std::clamp(scroll, 0, last_scroll(row_count)) : -1;
    }
    return row_at(x, y, scroll, row_count, 28, 62);
}

int LogScreen::voice_hit(int x, int y, int scroll, size_t row_count) const {
    if(dalsegno_) return dalsegno_row_hit(x,y,scroll,row_count,true);
    if(dc3wy_) {
        for (int slot = 0; slot < 4 && scroll + slot < int(row_count); ++slot) {
            const int top = 18 + slot * 138;
            if (scroll + slot >= 0 && dm_hit(x, y, 94, top + 80, 110, 40)) return scroll + slot;
        }
        return -1;
    }
    if(dc2dm_) {
        return dm_row_at(x, y, scroll, row_count);
    }
    return row_at(x, y, scroll, row_count, 68, 101);
}

int LogScreen::thumb_y(size_t row_count, int scroll) {
    if (row_count <= kVisibleRows) return kTopY;
    const int y = kTopY + 582 * std::clamp(scroll, 0, int(row_count)) / int(row_count);
    return std::clamp(y, kTopY, 634);
}

bool LogScreen::thumb_hit(int x, int y, int scroll, size_t row_count) const {
    if (dalsegno_if_) return row_count > 5 && x >= 1108 && x < 1152 && y >= 90 && y < 646;
    if (dalsegno_) return row_count > 5 && x >= 1108 && x < 1152 && y >= 78 && y < 697;
    if (dc3wy_) return row_count > 4 && dm_hit(x, y, 944, 86, 44, 332);
    if (dc2dm_) return row_count > 4 && dm_hit(x, y, 944, 114, 40, 330);
    if (row_count <= kVisibleRows || x < 1222 || x >= 1266) return false;
    const int ty = thumb_y(row_count, scroll);
    return y >= ty - 4 && y < ty + 34;
}

int LogScreen::thumb_scroll(int y, size_t row_count) const {
    if (dalsegno_if_) return std::clamp(int(std::lround((y - 103) * last_scroll(row_count) / 526.0)), 0, last_scroll(row_count));
    if (dalsegno_) return std::clamp(int(std::lround((y - 93) * last_scroll(row_count) / 588.0)), 0, last_scroll(row_count));
    if (row_count <= kVisibleRows) return 0;
    if (dc3wy_) return std::clamp((y * 4 / 5 - 86) * last_scroll(row_count) / 302, 0, last_scroll(row_count));
    if (dc2dm_) return std::clamp((y * 4 / 5 - 114) * (int(row_count) - 1) / 330, 0, last_scroll(row_count));
    const int offset = (y - kTopY) * int(row_count) / 582;
    return std::clamp(offset, 0, max_scroll(row_count));
}

int LogScreen::scroll_button(int x, int y, int scroll, size_t row_count) const {
    if (dalsegno_if_) {
        if (x < 1108 || x >= 1152) return 0;
        if (y >= 44 && y < 71) return -5;
        if (y >= 71 && y < 90) return -1;
        if (y >= 646 && y < 668) return 1;
        if (y >= 668 && y < 700) return 5;
        return 0;
    }
    if (dc3wy_) {
        if (row_count <= 4) return 0;
        if (scroll > 0) {
            if (dm_hit(x, y, 940, 10, 48, 44)) return -4000;
            if (dm_hit(x, y, 940, 56, 48, 28)) return -1;
        }
        if (scroll < last_scroll(row_count)) {
            if (dm_hit(x, y, 940, 422, 48, 28)) return 1;
            if (dm_hit(x, y, 940, 452, 48, 44)) return 4000;
        }
        return 0;
    }
    if (!dc2dm_ || row_count <= 4) return 0;
    if (scroll > 0) {
        if (dm_hit(x, y, 120, 136, 72, 40)) return -4;
        if (dm_hit(x, y, 944, 88, 40, 24)) return -1;
    }
    if (scroll < last_scroll(row_count)) {
        if (dm_hit(x, y, 120, 512, 72, 40)) return 4;
        if (dm_hit(x, y, 944, 444, 40, 24)) return 1;
    }
    return 0;
}

bool LogScreen::preview_drag_hit(int x, int y, size_t row_count) const {
    if (!dc3dd_ || row_count == 0) return false;
    if (checkbox_hit(x, y)) return false;
    return dm_hit(x, y, 8, 116, 192, 460);
}

void LogScreen::select_preview_y(int y, int scroll, size_t row_count) {
    if (!dc3dd_ || row_count == 0) return;
    scroll = std::clamp(scroll, 0, last_scroll(row_count));
    const int visible = std::min(4, int(row_count) - scroll);
    if (visible <= 0) return;
    const int ny = y * 4 / 5;
    const int slot = ny < 156 ? 0 : ny < 294 ? 1 : ny < 432 ? 2 : 3;
    dc3dd_preview_row_ = scroll + std::clamp(slot, 0, visible - 1);
}

void LogScreen::select_at(int x, int y, int scroll, size_t row_count) {
    if (dc3dd_) {
        if (row_count == 0) return;
        const int hit = jump_hit(x, y, scroll, row_count);
        if (hit >= 0) {
            dc3dd_preview_row_ = hit;
            return;
        }
        if (preview_drag_hit(x, y, row_count)) select_preview_y(y, scroll, row_count);
        return;
    }
    if (!dc2dm_) return;
    scroll = std::clamp(scroll, 0, last_scroll(row_count));
    const int row = dm_row_at(x, y, scroll, row_count);
    if (row >= 0)
        dc2dm_selected_reverse_ = std::min(visible_rows(), int(row_count) - scroll) - 1 - (row - scroll);
}

int LogScreen::dalsegno_row_hit(int x, int y, int scroll, size_t count, bool voice) const {
    if (x < (voice ? 208 : 0) || x >= (voice ? 272 : 148)) return -1;
    for (int slot = 0; slot < 5 && scroll + slot < int(count); ++slot) {
        const int top = 75 + slot * 125;
        if (scroll + slot >= 0 && y >= top + 32 && y < top + 82) return scroll + slot;
    }
    return -1;
}

void LogScreen::draw_dalsegno(const std::vector<LogRow>& rows, int scroll, bool thumbnails,
                              int mouse_x, int mouse_y, const dc4scene::FontRenderer& font,
                              std::vector<uint8_t>* frame) {
    scroll = std::clamp(scroll,0,last_scroll(rows.size()));
    blit(back_,0,0,back_.w,back_.h,0,0,frame);
    if (dalsegno_if_ && chip_.w >= 588) {
        if (checkbox_hit(mouse_x, mouse_y)) blit(chip_, 180, 56, 25, 25, 15, 69, frame);
        if (thumbnails) blit(chip_, 148, 50, 29, 34, 15, 63, frame);
    }
    for (int slot = 0; slot < 5 && scroll + slot < int(rows.size()); ++slot) {
        const auto& row = rows[size_t(scroll + slot)];
        const int top = 75 + slot * 125;
        draw_text(font,row.name,150,top + 26,frame,22);
        const int body_size = font_size_;
        const int line_pitch = body_size + 6;
        std::u16string line;
        int baseline = top + 34;
        int width = 0;
        const auto flush = [&] {
            draw_text(font, line, 310, baseline, frame, body_size, &inline_bar_, &inline_note_);
            line.clear();
            width = 0;
            baseline += line_pitch;
        };
        for (char16_t ch : row.text) {
            if (ch == u'\r') continue;
            if (ch == u'\n') {flush(); if (baseline > top + 105) break; continue;}
            line += ch;
            width += font.glyph_advance(ch, float(body_size), false, false, 0, &inline_bar_, &inline_note_);
            if (width > 735) {
                size_t split = line.find_last_of(u' ');
                if (split == std::u16string::npos || split == 0) split = line.size()-1;
                const auto tail = line.substr(split + (line[split] == u' ' ? 1 : 0));
                line.resize(split); flush(); line = tail;
                if (baseline > top + 105) {line.clear();break;}
                width = font.text_width(line, float(body_size), false, false, 0, &inline_bar_, &inline_note_);
            }
        }
        if (!line.empty()) flush();
        const bool jump = jump_hit(mouse_x,mouse_y,scroll,rows.size()) == scroll + slot;
        blit(chip_,0,jump ? 48 : 0,145,48,0,top + 32,frame);
        if (!row.voice.empty()) blit(chip_,148,0,64,50,208,top + 32,frame);
    }
    blit(chip_, back_hit(mouse_x, mouse_y) ? 48 : 0, 96, 46, 44,
         kDalSegnoBackX, kDalSegnoBackY, frame);
    const bool thumb_hover = thumb_hit(mouse_x, mouse_y, scroll, rows.size());
    if (dalsegno_if_) {
        // DSIF.EXE 0x00405950..0x00406245: always render the 4 scroll arrows + gear thumb.
        const int arrow_dir = scroll_button(mouse_x, mouse_y, scroll, rows.size());
        blit(chip_, arrow_dir == -5 ? 181 : 153, 96, 27, 22, 1117, 48, frame);
        blit(chip_, arrow_dir == -1 ? 125 : 97, 97, 27, 15, 1117, 73, frame);
        blit(chip_, arrow_dir == 1 ? 125 : 97, 116, 27, 15, 1117, 649, frame);
        blit(chip_, arrow_dir == 5 ? 181 : 153, 122, 27, 22, 1117, 673, frame);
        const int dst_y = rows.size() > 5
            ? 88 + int(std::lround(526.0 * scroll / last_scroll(rows.size())))
            : 84;
        blit(chip_, 216, thumb_hover ? 32 : 0, 32, 31, 1114, dst_y, frame);
    } else {
        const int center = rows.size() > 5
            ? 93 + int(588.0 * scroll / last_scroll(rows.size()))
            : 93;
        blit(chip_, 216, thumb_hover ? 32 : 0, 30, 30, 1115, center - 15, frame);
    }
    if (dalsegno_if_ && thumbnails && chip_.w >= 588 && chip_.h >= 247) {
        const int hovered = jump_hit(mouse_x, mouse_y, scroll, rows.size());
        if (hovered >= scroll && hovered < int(rows.size()) && !rows[size_t(hovered)].thumb.empty()) {
            const int slot = hovered - scroll;
            const int fx = 148;
            const int fy = std::clamp(75 + slot * 125 - 12, 62, dc4scene::kScreenH - 106);
            blit(chip_, 3, 145, 194, 102, fx, fy, frame);
            blit_scaled_image(rows[size_t(hovered)].thumb, LogRow::kThumbW, LogRow::kThumbH,
                              fx + 18, fy + 6, 160, 90, frame);
        }
    }
}

void LogScreen::select_top(int scroll, size_t row_count) {
    if (dc3dd_) {
        dc3dd_preview_row_ = -1;
        return;
    }
    if (!dc2dm_) return;
    scroll = std::clamp(scroll, 0, last_scroll(row_count));
    dc2dm_selected_reverse_ = std::max(0, std::min(visible_rows(), int(row_count) - scroll) - 1);
}

void LogScreen::draw_dc2dm(const std::vector<LogRow>& rows, int scroll,
                          int mouse_x, int mouse_y, const dc4scene::FontRenderer& font,
                          std::vector<uint8_t>* frame) {
    constexpr int width = 1024, height = 576;
    const bool proportional = font.is_pretendard_jp_bold();
    const int body_size = font_size_;
    const int latin_raster = std::max(12, int(std::lround(body_size * 15.0 / 19.0)));
    std::vector<uint8_t> native(size_t(width) * height * 4, 0);
    struct OutputText {
        std::u16string value;
        int x, baseline, size, raster_size, top, bottom;
        uint32_t rgb;
        bool proportional = false;
        bool voice_after = false;
        int left = 0, right = 1024;
    };
    std::vector<OutputText> output_text;
    const auto native_blit = [&](const dc4scene::Image& image, int sx, int sy,
                                 int w, int h, int x, int y) {
        for (int py = 0; py < h; ++py) for (int px = 0; px < w; ++px) {
            const int ix = sx + px, iy = sy + py, dx = x + px, dy = y + py;
            if (ix < 0 || ix >= image.w || iy < 0 || iy >= image.h ||
                dx < 0 || dx >= width || dy < 0 || dy >= height) continue;
            const auto* src = &image.rgba[(size_t(iy) * image.w + ix) * 4];
            auto* dst = &native[(size_t(dy) * width + dx) * 4];
            for (int c = 0; c < 3; ++c)
                dst[c] = uint8_t((int(src[c]) * src[3] + int(dst[c]) * (255 - src[3])) / 255);
            dst[3] = 255;
        }
    };
    const auto latin_text = [&](const std::u16string& text) {
        if (latin_mode_) return true;
        bool ascii = false;
        for (char16_t ch : text) {
            if ((ch >= 0x3040 && ch <= 0x30FF) || (ch >= 0x3400 && ch <= 0x9FFF) ||
                (ch >= 0xFF61 && ch <= 0xFF9F)) return false;
            ascii |= (ch >= u'A' && ch <= u'Z') || (ch >= u'a' && ch <= u'z');
        }
        return ascii;
    };
    const auto render_text = [&](const std::u16string& value, int x, int baseline,
                                 int size, int raster_size, bool latin, uint32_t rgb,
                                 int top, int bottom) {
        if (proportional || (latin && font.is_ms_gothic())) {
            output_text.push_back({value,x,baseline,size,proportional ? size : raster_size,top,bottom,rgb,proportional});
        } else {
            font.rasterize_line(value,x,baseline,&native,width,height,
                                float(size),rgb,false,dc3pp_ ? 0x182848u : 0u,true,-1,float(raster_size));
        }
    };
    scroll = std::clamp(scroll, 0, last_scroll(rows.size()));
    const int visible = std::min(visible_rows(), int(rows.size()) - scroll);
    select_at(mouse_x, mouse_y, scroll, rows.size());
    native_blit(back_, 0, 0, back_.w, back_.h, 0, 0);
    if (rows.empty())
        render_text(latin_mode_ ? u"No dialogue history yet." : u"履歴はありません。",
                    364,41+(latin_mode_ ? 18 : 22),22,latin_mode_ ? 17 : 22,
                    latin_mode_,dc2dm_text_rgb_,29,145);
    for (int slot = 0; slot < visible_rows(); ++slot) {
        const int index = scroll + slot, top = 29 + slot * 133;
        if (index >= int(rows.size())) break;
        const auto& row = rows[size_t(index)];
        const uint32_t rgb = visible - 1 - slot == dc2dm_selected_reverse_
            ? dc2dm_selected_rgb_ : dc2dm_text_rgb_;
        native_blit(chip_, 228, 0, 680, 124, 200, top - 4);
        const int id = face_id(row.name, row.script);
        bool deferred_voice = false;
        if (id >= 0)
            native_blit(chip_, id == 24 ? 864 : 168 + id % 6 * 116,
                        id == 24 ? 480 : 132 + id / 6 * 116, 116, 116, 240, top);
        else if (!row.name.empty()) {
            int bytes = 0;
            for (char16_t ch : row.name)
                bytes += ch < 0x100 || (ch >= 0xFF61 && ch <= 0xFF9F) ? 1 : 2;
            const bool latin = latin_text(row.name);
            const int x = (bytes >= 16 ? 304 : 288) -
                (proportional ? font.text_width(row.name,16)/2 : 4 * bytes);
            render_text(row.name,x,top+15+(latin ? 13 : 16),16,latin ? 12 : 16,
                        latin,rgb,top,top+116);
            if (proportional) {
                output_text.back().left = 200;
                output_text.back().right = 364;
            }
            deferred_voice = (proportional || (latin && font.is_ms_gothic())) && !row.voice.empty();
            if (deferred_voice) output_text.back().voice_after = true;
        }
        const int body_top = top + (row.name.empty() ? 4 : 12);
        if (!row.voice.empty() && !deferred_voice)
            native_blit(chip_, 84, 120, 24, 24, 208, body_top - 4);
        const bool latin = latin_text(row.text);
        int y = body_top;
        for (const auto& line : text_lines(row.text, latin, true, &font, false, dc3pp_ ? body_size : 0)) {
            if (y + body_size > top + 116) break;
            render_text(line, 364, y + (latin ? body_size - 4 : body_size), body_size,
                        latin ? latin_raster : body_size, latin, rgb, top, top + 116);
            y += latin ? (dc3pp_ ? std::max(21, body_size + 3) : 24)
                       : (dc3pp_ ? std::max(26, body_size + 8) : 32);
        }
    }
    if (!rows.empty())
        native_blit(chip_, 0, jump_hit(mouse_x, mouse_y, scroll, rows.size()) >= 0 ? 252 : 204,
                    160, 48, 28, 66);
    native_blit(chip_, 0, back_hit(mouse_x, mouse_y) ? 68 : 0, 84, 68, 936, 504);
    const int direction = scroll_button(mouse_x, mouse_y, scroll, rows.size());
    if (scroll > 0)
        native_blit(chip_, 156, direction == -4 ? 40 : 0, 71, 40, 120, 136);
    if (scroll < last_scroll(rows.size()))
        native_blit(chip_, 84, direction == 4 ? 40 : 0, 71, 40, 120, 512);
    if (rows.size() > 4) {
        native_blit(chip_, 908, direction == -1 ? 24 : 0, 40, 24, 944, 88);
        native_blit(chip_, 948, direction == 1 ? 24 : 0, 40, 24, 944, 444);
        native_blit(chip_, 988, 0, 32, 332, 948, 112);
        native_blit(chip_, 908, 72, 32, 32, 948, 112 + scroll * 300 / last_scroll(rows.size()));
    }
    for (int y = 0; y < dc4scene::kScreenH; ++y) for (int x = 0; x < dc4scene::kScreenW; ++x) {
        const auto src = (size_t(y * 4 / 5) * width + x * 4 / 5) * 4;
        const auto dst = (size_t(y) * dc4scene::kScreenW + x) * 4;
        std::copy_n(native.data() + src, 4, frame->data() + dst);
    }
    for (const auto& run : output_text) {
        // Align the strip to four native pixels so rounding keeps the global
        // baseline, including rows whose native origins are not multiples of four.
        const int top = std::max(0,run.top/4*4);
        const int y = top*5/4;
        const int bottom = std::min(dc4scene::kScreenH,(run.bottom*5+3)/4);
        const auto begin = frame->begin()+size_t(y)*dc4scene::kScreenW*4;
        const auto end = frame->begin()+size_t(bottom)*dc4scene::kScreenW*4;
        std::vector<uint8_t> strip(begin,end);
        font.rasterize_line(run.value,run.x,run.baseline-top,&strip,dc4scene::kScreenW,
                            bottom-y,float(run.size),run.rgb,false,dc3pp_ ? 0x182848u : 0u,!run.proportional,
                            run.proportional ? 0 : -1,float(run.raster_size),1.25f);
        if (run.voice_after) {
            const int icon_top = run.top+8;
            for (int py = (icon_top*5+3)/4; py < ((icon_top+24)*5+3)/4; ++py)
                for (int px = 260; px < 290; ++px) {
                    const int sx = 84+px*4/5-208, sy = 120+py*4/5-icon_top;
                    if (sx < 0 || sx >= chip_.w || sy < 0 || sy >= chip_.h) continue;
                    const auto* src = &chip_.rgba[(size_t(sy)*chip_.w+sx)*4];
                    auto* dst = &strip[(size_t(py-y)*dc4scene::kScreenW+px)*4];
                    for (int c = 0; c < 3; ++c)
                        dst[c] = uint8_t((int(src[c])*src[3]+int(dst[c])*(255-src[3]))/255);
                    dst[3] = 255;
                }
        }
        if (run.left == 0 && run.right == width) {
            std::copy(strip.begin(),strip.end(),begin);
        } else {
            const int left = run.left*5/4, right = run.right*5/4;
            for (int row = 0; row < bottom-y; ++row) {
                const size_t offset = (size_t(row)*dc4scene::kScreenW+left)*4;
                std::copy_n(strip.begin()+offset,size_t(right-left)*4,begin+offset);
            }
        }
    }
}

void LogScreen::draw_dc3wy(const std::vector<LogRow>& rows, int scroll, bool thumbnails,
                           int mouse_x, int mouse_y, const dc4scene::FontRenderer& font,
                           std::vector<uint8_t>* frame) {
    constexpr int width = 1024, height = 576;
    std::vector<uint8_t> native(size_t(width) * height * 4, 0);
    const auto native_blit = [&](const dc4scene::Image& image, int sx, int sy,
                                 int w, int h, int x, int y) {
        for (int py = 0; py < h; ++py) {
            const int iy = sy + py, dy = y + py;
            if (iy < 0 || iy >= image.h || dy < 0 || dy >= height) continue;
            for (int px = 0; px < w; ++px) {
                const int ix = sx + px, dx = x + px;
                if (ix < 0 || ix >= image.w || dx < 0 || dx >= width) continue;
                const auto* src = &image.rgba[(size_t(iy) * image.w + ix) * 4];
                auto* dst = &native[(size_t(dy) * width + dx) * 4];
                for (int c = 0; c < 3; ++c)
                    dst[c] = uint8_t((int(src[c]) * src[3] + int(dst[c]) * (255 - src[3])) / 255);
                dst[3] = 255;
            }
        }
    };
    const auto latin_text = [&](const std::u16string& text) {
        if (latin_mode_) return true;
        bool ascii = false;
        for (char16_t ch : text) {
            if ((ch >= 0x3040 && ch <= 0x30FF) || (ch >= 0x3400 && ch <= 0x9FFF) ||
                (ch >= 0xFF61 && ch <= 0xFF9F)) return false;
            ascii |= (ch >= u'A' && ch <= u'Z') || (ch >= u'a' && ch <= u'z');
        }
        return ascii;
    };

    scroll = std::clamp(scroll, 0, last_scroll(rows.size()));
    native_blit(back_, 0, 0, back_.w, back_.h, 0, 0);

    const int hovered_voice = voice_hit(mouse_x, mouse_y, scroll, rows.size());
    const bool proportional = font.is_pretendard_jp_bold();
    const int body_size = font_size_;
    struct TextRun { std::u16string text; int nx; int baseline; int size; float raster_size; };
    std::vector<TextRun> text_runs;

    if (rows.empty()) {
        const float empty_raster = (!proportional && latin_mode_) ? float(body_size) * 15.0f / 19.0f : float(body_size);
        text_runs.push_back({latin_mode_ ? u"No dialogue history yet." : u"履歴はありません。",
                             362, 50, body_size, empty_raster});
    }

    for (int slot = 0; slot < 4; ++slot) {
        const int index = scroll + slot;
        if (index >= int(rows.size())) break;
        const auto& row = rows[size_t(index)];
        const int top = 18 + slot * 138;
        native_blit(chip_, 0, 0, 678, 124, 200, top);

        const int id = face_id(row.name, row.script);
        if (id >= 0) {
            const int fx = (id % 6) * 116;
            const int fy = 132 + (id / 6) * 116;
            native_blit(chip_, fx, fy, 116, 116, 220, top + 4);
        }

        if (!row.voice.empty()) {
            const bool vhover = hovered_voice == index;
            if (vhover) native_blit(chip_, 690, 164, 106, 34, 94, top + 84);
            else native_blit(chip_, 697, 132, 99, 33, 98, top + 84);
        }

        const bool latin = latin_text(row.text);
        const float raster_size = (!proportional && latin) ? float(body_size) * 15.0f / 19.0f : float(body_size);
        const int line_pitch = latin ? std::max(21, body_size + 4) : std::max(26, body_size + 7);
        int ny = top + 12;
        for (const auto& line : text_lines(row.text, latin, true, &font, false, body_size)) {
            if (ny + body_size > top + 118) break;
            text_runs.push_back({line, 362, ny + (latin ? body_size - 2 : body_size), body_size, raster_size});
            ny += line_pitch;
        }
    }

    const int dir = scroll_button(mouse_x, mouse_y, scroll, rows.size());
    if (rows.size() > 4) {
        const bool can_up = scroll > 0;
        const bool can_dn = scroll < last_scroll(rows.size());
        native_blit(chip_, 697, dir < -1 ? 268 : 228, 41, 40, 944, 12);
        native_blit(chip_, 680, !can_up ? 48 : dir == -1 ? 24 : 0, 39, 24, 945, 56);
        native_blit(chip_, 821, 5, 31, 332, 949, 86);
        const int max_s = std::max(1, last_scroll(rows.size()));
        const int ty = 88 + scroll * 298 / max_s;
        native_blit(chip_, 680, 73, 31, 30, 949, ty);
        native_blit(chip_, 718, !can_dn ? 49 : dir == 1 ? 25 : 1, 41, 23, 944, 424);
        native_blit(chip_, 735, dir > 1 ? 268 : 229, 40, 40, 944, 452);
    }

    if (dc3dd_ && chip_.h >= 840) {
        const bool cb_active = thumbnails || checkbox_hit(mouse_x, mouse_y);
        native_blit(chip_, 696, cb_active ? 775 : 806, 186, 30, 10, 83);
        if (thumbnails) native_blit(chip_, 885, 776, 23, 22, 14, 86);
    }

    if (dc3dd_ && chip_.h >= 535) {
        if (back_hit(mouse_x, mouse_y)) native_blit(chip_, 696, 422, 109, 51, 906, 519);
        else native_blit(chip_, 697, 373, 92, 49, 918, 520);
    } else if (back_hit(mouse_x, mouse_y)) {
        native_blit(chip_, 110, 597, 120, 52, 906, 519);
    } else {
        native_blit(chip_, 1, 595, 92, 54, 918, 518);
    }

    // Upscale 1024x576 artwork cleanly to 1280x720, then rasterize crisp text directly at 1280x720.
    for (int y = 0; y < dc4scene::kScreenH; ++y) {
        const int sy = y * 4 / 5;
        for (int x = 0; x < dc4scene::kScreenW; ++x) {
            const auto src = (size_t(sy) * width + x * 4 / 5) * 4;
            const auto dst = (size_t(y) * dc4scene::kScreenW + x) * 4;
            std::copy_n(native.data() + src, 4, frame->data() + dst);
        }
    }
    if (dc3dd_ && thumbnails && chip_.h >= 625) {
        int preview_row = jump_hit(mouse_x, mouse_y, scroll, rows.size());
        if (preview_row >= 0) {
            dc3dd_preview_row_ = preview_row;
        } else if (dc3dd_preview_row_ >= scroll && dc3dd_preview_row_ < scroll + 4 &&
                   dc3dd_preview_row_ < int(rows.size()) &&
                   !rows[size_t(dc3dd_preview_row_)].thumb.empty()) {
            preview_row = dc3dd_preview_row_;
        } else {
            for (int slot = 3; slot >= 0; --slot) {
                const int idx = scroll + slot;
                if (idx >= 0 && idx < int(rows.size()) && !rows[size_t(idx)].thumb.empty()) {
                    preview_row = idx;
                    dc3dd_preview_row_ = idx;
                    break;
                }
            }
        }
        if (preview_row >= scroll && preview_row < scroll + 4 && preview_row < int(rows.size()) &&
            !rows[size_t(preview_row)].thumb.empty()) {
            const int slot = preview_row - scroll;
            const int bx = 42;
            const int by = std::clamp(18 + slot * 138 + 4, 118, 576 - 100);
            const int dx = int(std::lround(bx * 1.25f));
            const int dy = int(std::lround(by * 1.25f));
            const int dw = int(std::lround(150 * 1.25f));
            const int dh = int(std::lround(86 * 1.25f));
            // Cyan-bordered speech bubble pointing right to the active backlog row.
            for (int py = 0; py < dh; ++py) {
                const int fy = dy + py;
                if (fy < 0 || fy >= dc4scene::kScreenH) continue;
                const int sy = 532 + py * 86 / dh;
                for (int px = 0; px < dw; ++px) {
                    const int fx = dx + px;
                    if (fx < 0 || fx >= dc4scene::kScreenW) continue;
                    const int sx = 696 + px * 158 / dw;
                    if (sx >= chip_.w || sy >= chip_.h) continue;
                    const auto* s = &chip_.rgba[(size_t(sy) * chip_.w + sx) * 4];
                    if (!s[3]) continue;
                    auto* d = &(*frame)[(size_t(fy) * dc4scene::kScreenW + fx) * 4];
                    for (int c = 0; c < 3; ++c)
                        d[c] = uint8_t((int(s[c]) * s[3] + int(d[c]) * (255 - s[3])) / 255);
                    d[3] = 255;
                }
            }
            blit_scaled_image(rows[size_t(preview_row)].thumb, LogRow::kThumbW, LogRow::kThumbH,
                              dx + 6, dy + 6, dw - 24, dh - 14, frame);
        }
    }
    for (const auto& run : text_runs) {
        font.rasterize_line(run.text, run.nx, run.baseline, frame, dc4scene::kScreenW,
                            dc4scene::kScreenH, float(run.size), 0xFFFFFF, false, 0x182848u,
                            !proportional, proportional ? 0 : -1, run.raster_size, 1.25f);
    }
}

}  // namespace dc4ui
