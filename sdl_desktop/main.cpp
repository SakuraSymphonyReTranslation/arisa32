#include "arisa32/save_paths.h"
// SDL desktop frontend. Game state and native artwork are owned by dc4core.
#include "arisa32/audio.h"
#include "arisa32/bgm.h"
#include "arisa32/crx.h"
#include "arisa32/scene.h"
#include "arisa32/voice.h"
#include "arisa32/log_screen.h"
#include "arisa32/save_screen.h"
#include "arisa32/system_menu.h"
#include "arisa32/movie.h"
#include "arisa32/resource.h"
#include "arisa32/confirm_dialog.h"
#include "arisa32/dc2pc_menu_transition.h"
#include "arisa32/dc2dm_title_particles.h"
#include "../core/src/dc2ty_scenario_titles.h"
#include "ui_script.h"

#include <SDL.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
namespace fs = std::filesystem;
constexpr const char* kOpening = "dc4_kyo20190204a1.mes";
constexpr const char* kHelp =
    "Left click / Space / Enter: reveal or advance dialogue\n"
    "Right click / H: hide or show dialogue\n"
    "A: auto advance (waits for voice)   S / held Ctrl: skip\n"
    "V: replay voice   B / mouse wheel up: session backlog\n"
    "F5: quick save   F9: quick load; SAVE / LOAD: 100 numbered slots\n"
    "Save / Load: 1-9 / 0 select a slot; Left / Right change page; Tab switches mode\n"
    "Backlog: wheel / Up / Down / Page Up / Page Down; Esc to close\n"
    "Choices: click an option or press 1-9\n"
    "F11 / Alt+Enter: fullscreen   F1: this help\n"
    "Esc: close a screen, cancel auto/skip, or exit\n\n"
    "DC2PC, DC4 and Plus Harmony slots use native PC save files.\n"
    "Title, Config and Extras use the installed game's original menus.";

struct Options {
    std::string data, scene, ui, shot, font, bgm, voice, panel, overlay, movie, encoding = "windows-31j", lang;
    int line = 0, reveal = -1, hover_x = -1, hover_y = -1, wait_frame = 0, effect_ms = -1;
    int save_page = 0;
    int config_page = 0;
    int width = dc4scene::kScreenW, height = dc4scene::kScreenH;
    bool title = false, down = false, no_audio = false, test_audio = false;
    bool debug = false, help = false, choice = false, confirm = false, config = false;
    bool strict_opcodes = false;
};

void usage() {
    printf("dc4_desktop [AdvData directory] [options]\n"
           "  --scene FILE        scenario basename or path (default: %s)\n"
           "  --line N            zero-based dialogue index in the scenario\n"
           "  --movie [FILE]      play movie directly (default: DC4_OP1.mpg, or op1/op2/op3)\n"
           "  --shot FILE.bmp     deterministic screenshot; no window or audio\n"
           "  --effect-ms N       sample scene animation or menu preview after N ms\n"
           "  --reveal N          reveal N Unicode characters in a screenshot\n"
           "  --wait-frame N      fixed wait animation frame (default: 0)\n"
           "  --hover X Y --down  screenshot pointer position/button state\n"
           "  --panel PANEL       title, extras, config, gallery, music, scenes, movies, save, load, backlog\n"
           "  --save-page N       save/load screenshot page, 1-10 (default: 1)\n"
           "  --config-page N     config screenshot page, 1-7 (default: 1)\n"
           "  --overlay DIR       translated GRP/MES/MOVIE asset overlay\n"
           "  --lang <id|en|jp>   set language (auto-locates id_Data or eng_data overlay)\n"
           "  --encoding NAME     windows-31j or utf-8 for overlay scripts\n"
           "  --window-size W H   window/capture size, with 16:9 letterboxing\n"
           "  --font FILE         Japanese TrueType font or collection\n"
           "  --no-audio          run without opening an audio device\n"
           "  --strict-opcodes    fail on unrecognized executed commands/selectors (default off)\n"
           "  --title             open the original title menu (interactive default)\n"
           "  --ui FILE           title-preview widget script override\n"
           "  --bgm FILE --voice NAME   manual audio playback override\n"
           "  --testaudio         headless three-second BGM/voice test\n"
           "  --debug --help\n\n"
           "Data: explicit path, DC4_ADVDATA, or nearby DC4/AdvData.\n", kOpening);
}

bool parse_options(int argc, char** argv, Options* o, std::string* err) {
    auto value = [&](int& i, std::string* out) {
        if (i + 1 >= argc) { *err = std::string("missing value for ") + argv[i]; return false; }
        *out = argv[++i];
        return true;
    };
    auto number = [&](int& i, int* out, int low, int high) {
        std::string s;
        if (!value(i, &s)) return false;
        auto result = std::from_chars(s.data(), s.data() + s.size(), *out);
        if (result.ec != std::errc{} || result.ptr != s.data() + s.size() || *out < low || *out > high) {
            *err = "invalid number: " + s;
            return false;
        }
        return true;
    };
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--help" || a == "-h") o->help = true;
        else if (a == "--scene") { if (!value(i, &o->scene)) return false; }
        else if (a == "--ui") { if (!value(i, &o->ui)) return false; o->title = true; }
        else if (a == "--shot") { if (!value(i, &o->shot)) return false; }
        else if (a == "--panel") { if (!value(i, &o->panel)) return false; }
        else if (a == "--save-page") { if (!number(i, &o->save_page, 1, 10)) return false; }
        else if (a == "--config-page") { if (!number(i, &o->config_page, 1, 7)) return false; }
        else if (a == "--overlay") { if (!value(i, &o->overlay)) return false; }
        else if (a == "--lang") { if (!value(i, &o->lang)) return false; }
        else if (a == "--encoding") { if (!value(i, &o->encoding)) return false; }
        else if (a == "--font") { if (!value(i, &o->font)) return false; }
        else if (a == "--bgm") { if (!value(i, &o->bgm)) return false; }
        else if (a == "--voice") { if (!value(i, &o->voice)) return false; }
        else if (a == "--line") { if (!number(i, &o->line, 0, 1000000)) return false; }
        else if (a == "--effect-ms") { if (!number(i, &o->effect_ms, 0, 20000000)) return false; }
        else if (a == "--reveal") { if (!number(i, &o->reveal, -1, 1000000)) return false; }
        else if (a == "--wait-frame") { if (!number(i, &o->wait_frame, 0, 1000000)) return false; }
        else if (a == "--hover") {
            if (!number(i, &o->hover_x, -1, 32767) || !number(i, &o->hover_y, -1, 32767)) return false;
        } else if (a == "--window-size") {
            if (!number(i, &o->width, 320, 7680) || !number(i, &o->height, 180, 4320)) return false;
        } else if (a == "--title") o->title = true;
        else if (a == "--down") o->down = true;
        else if (a == "--no-audio") o->no_audio = true;
        else if (a == "--strict-opcodes") o->strict_opcodes = true;
        else if (a == "--testaudio") o->test_audio = true;
        else if (a == "--choice" || a == "--map") {
            if (o->scene.empty()) {
                o->scene = "dc4_kyo20190208c1_m0.mes";
                o->line = 60;
            }
            o->choice = true;
        } else if (a == "--confirm") o->confirm = true;
        else if (a == "--config") o->config = true;
        else if (a == "--movie") {
            std::string m = "DC4_OP1.mpg";
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                m = argv[++i];
            }
            fs::path mp(m);
            m = mp.filename().string();
            std::string lower = m;
            std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            if (lower == "1" || lower == "op1" || lower == "dc4_op1") m = "DC4_OP1.mpg";
            else if (lower == "2" || lower == "op2" || lower == "dc4_op2") m = "DC4_OP2.mpg";
            else if (lower == "3" || lower == "op3" || lower == "dc4_op3") m = "DC4_OP3.mpg";
            else if (lower == "mv1" || lower == "mv001" || lower == "dc4_mv001") m = "dc4_mv001.mpg";
            else if (lower == "kotori1" || lower == "uta1") m = "KotoRI_uta01.mpg";
            else if (lower == "kotori2" || lower == "uta2") m = "KotoRI_uta02.mpg";
            else if (!mp.has_extension()) m += ".mpg";
            o->movie = m;
        }
        else if (!a.empty() && a[0] != '-' && o->data.empty()) o->data = a;
        else { *err = "unknown option: " + a; return false; }
    }
    if (o->title && !o->scene.empty()) { *err = "--title/--ui cannot be combined with --scene"; return false; }
    if (!o->movie.empty() && !o->scene.empty()) { *err = "--movie cannot be combined with --scene"; return false; }
    if (o->shot.empty() && o->reveal >= 0) { *err = "--reveal requires --shot"; return false; }
    const std::vector<std::string> panels{"save","load","backlog","title","extras","config","gallery","music","scenes","movies"};
    if(!o->panel.empty() && o->shot.empty()){*err="--panel requires --shot";return false;}
    if (!o->panel.empty() && std::find(panels.begin(),panels.end(),o->panel)==panels.end()) {
        *err = "Unknown --panel screen"; return false;
    }
    if (o->save_page && o->panel != "save" && o->panel != "load") {
        *err = "--save-page requires --panel save or --panel load"; return false;
    }
    if (o->test_audio && (o->no_audio || !o->shot.empty())) {
        *err = "--testaudio cannot be combined with --no-audio or --shot";
        return false;
    }
    return true;
}

bool is_data(const fs::path& p) {
    std::error_code ec;
    return fs::is_directory(p / "GRP", ec) && fs::is_directory(p / "MES", ec);
}

std::string resolve_data(const std::string& requested) {
    if (!requested.empty()) {
        fs::path p(requested);
        if (!is_data(p) && is_data(p / "AdvData")) p /= "AdvData";
        return is_data(p) ? fs::absolute(p).lexically_normal().string() : "";
    }
    if (const char* env = std::getenv("DC4_ADVDATA")) if (*env) return resolve_data(env);
    std::vector<fs::path> roots{fs::current_path()};
    if (char* base = SDL_GetBasePath()) { roots.emplace_back(base); SDL_free(base); }
    for (fs::path p : roots) {
        for (int depth = 0; depth < 7 && !p.empty(); ++depth) {
            for (const fs::path& candidate : {p / "AdvData", p / "DC4" / "AdvData"})
                if (is_data(candidate)) return fs::absolute(candidate).lexically_normal().string();
            if (p == p.parent_path()) break;
            p = p.parent_path();
        }
    }
    return "";
}

std::string script_path(const std::string& data, const std::string& name) {
    fs::path p(name);
    if (!p.has_extension()) p += ".mes";
    if (!p.is_absolute() && !fs::is_regular_file(p)) p = fs::path(data) / "MES" / p;
    return p.string();
}

template<class T, void (*Free)(T*)> using SdlPtr = std::unique_ptr<T, decltype(Free)>;
using Window = SdlPtr<SDL_Window, SDL_DestroyWindow>;
using Renderer = SdlPtr<SDL_Renderer, SDL_DestroyRenderer>;
using Texture = SdlPtr<SDL_Texture, SDL_DestroyTexture>;
using Surface = SdlPtr<SDL_Surface, SDL_FreeSurface>;

Texture texture_from_rgba(SDL_Renderer* ren, const std::vector<uint8_t>& rgba, int w, int h) {
    Surface surface(SDL_CreateRGBSurfaceWithFormatFrom(const_cast<uint8_t*>(rgba.data()),
        w, h, 32, w * 4, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
    Texture t(surface ? SDL_CreateTextureFromSurface(ren, surface.get()) : nullptr, SDL_DestroyTexture);
    if (t) SDL_SetTextureBlendMode(t.get(), SDL_BLENDMODE_BLEND);
    return t;
}

Texture load_texture(SDL_Renderer* ren, const std::string& path, std::string* err) {
    std::ifstream in(dc4::resolve_asset(path), std::ios::binary);
    if (!in) { *err = "cannot open " + path; return Texture(nullptr, SDL_DestroyTexture); }
    std::vector<uint8_t> raw((std::istreambuf_iterator<char>(in)), {}), rgba;
    dc4::CrxInfo info;
    if (!dc4::crx_decode(raw.data(), raw.size(), &rgba, &info, err)) return Texture(nullptr, SDL_DestroyTexture);
    Texture t = texture_from_rgba(ren, rgba, info.width, info.height);
    if (!t) *err = SDL_GetError();
    return t;
}

struct SdlLifetime { ~SdlLifetime() { SDL_Quit(); } };
struct AudioLifetime {
    dc4::AudioEngine engine;
    ~AudioLifetime() { engine.shutdown(); }
};

bool play_voice(dc4::AudioEngine& audio, dc4::VoiceArchive& archive, const std::string& name) {
    const dc4::VoiceEntry* entry = archive.find(name);
    std::vector<uint8_t> blob;
    return entry && archive.read_entry(*entry, &blob, nullptr) && audio.play_voice_blob(blob.data(), blob.size());
}

bool load_font(dc4scene::FontRenderer* font, const std::string& requested, const std::string& data) {
    if (!requested.empty()) return font->load(requested, 0, 21.0f);
    if (const char* env = std::getenv("DC4_FONT")) if (font->load(env, 0, 21.0f)) return true;
    if (!data.empty()) {
        const fs::path bundled = fs::path(data) / "GRP" / "mplus-1c-heavy.ttf";
        std::error_code ec;
        if (fs::is_regular_file(bundled, ec) && font->load(bundled.string(), 0, 21.0f)) return true;
    }
    const char* windir = std::getenv("WINDIR");
    const fs::path fonts = fs::path(windir ? windir : "C:/Windows") / "Fonts";
    dc4::MesFile main_script;
    const bool dc2pc_latin = dc4::is_latin() && main_script.load_file(data + "/MES/main.mes") &&
        main_script.dialect == dc4::MesDialect::ClassicDC2 && (main_script.version & 0xFFFF) == 0x9969;
    for (const char* face : {"msgothic.ttc", "meiryo.ttc", "YuGothR.ttc"})
        if (font->load((fonts / face).string(),
                       dc2pc_latin && !strcmp(face, "msgothic.ttc") ? 2 : 0, 21.0f)) return true;
    return false;
}

const char* save_directory_override() {
    const char* env = std::getenv("DC4_SAVE_DIR");
    return env && *env ? env : nullptr;
}

fs::path dcpc_save_directory(const fs::path& data) {
    const auto name = dc4::save_lower(data.filename().u8string());
    const auto game = name == "advdata" || name == "eng_data" || name == "id_data" ? data.parent_path() : data;
    const auto original = fs::u8path(dc4::resolve_original_asset(game.u8string(), "AdvData"));
    const auto& base = fs::is_directory(original) ? original : data;
    for (const auto& entry : fs::directory_iterator(base)) {
        if (dc4::save_lower(entry.path().filename().u8string()) == "savedata" && entry.is_directory())
            return entry.path();
    }
    const auto target = base / "SaveData";
    fs::create_directory(target);
    return target;
}

fs::path save_directory(const std::string& data, const std::string& overlay = {}) {
    if (const char* env = save_directory_override()) return fs::absolute(env);
    if (!data.empty()) {
        const fs::path data_path(data);
        if (dc4::is_dc1_game(data)) return dcpc_save_directory(data_path);
        if (dc4::dalsegno_game_version(data) == dc4::kDalSegnoAllAgeMesVersion) {
            const auto patch = fs::u8path(overlay);
            const bool local_patch = !patch.empty() &&
                fs::weakly_canonical(patch).parent_path() == fs::weakly_canonical(data_path).parent_path();
            const auto& save_data = local_patch ? patch : data_path;
            const auto existing = dc4::resolve_original_asset(save_data.u8string(), "savedata");
            const auto target = existing.empty() ? save_data / "savedata" : fs::u8path(existing);
            fs::create_directories(target);
            return target;
        }
        dc4::MesFile main_script;
        const bool native_saves = main_script.load_file(dc4::resolve_asset((data_path / "MES/main.mes").string())) &&
            !dc4::native_save_prefix(main_script.version).empty();
        if (native_saves) {
            for (const auto& root : {data_path, data_path.parent_path()}) {
                std::error_code ec;
                for (fs::directory_iterator it(root, ec), end; it != end && !ec; it.increment(ec)) {
                    std::string name = it->path().filename().string();
                    for (char& ch : name) ch = char(std::tolower(static_cast<unsigned char>(ch)));
                    if ((name == "savedata" || name == "savegame") && it->is_directory(ec))
                        return it->path();
                }
            }
            std::error_code ec;
            const fs::path preferred = data_path / (main_script.version == 0x5F69 ? "Savegame" : "SaveData");
            if (fs::create_directories(preferred, ec) || fs::is_directory(preferred, ec)) return preferred;
        }
        const std::vector<fs::path> candidates = {
            data_path / "savegame",
            data_path / "Savegame",
            data_path / "SAVEGAME",
            data_path / "savedata",
            data_path / "Savedata",
            data_path / "SAVEDATA",
            data_path.parent_path() / "savegame",
            data_path.parent_path() / "Savegame",
            data_path.parent_path() / "SAVEGAME",
            data_path.parent_path() / "savedata",
            data_path.parent_path() / "Savedata",
            data_path.parent_path() / "SAVEDATA",
            data_path / "AdvData" / "savegame",
            data_path / "AdvData" / "Savegame",
            data_path / "AdvData" / "SAVEGAME",
        };
        for (const auto& c : candidates) {
            std::error_code ec;
            if (fs::is_directory(c, ec)) return c;
        }
        std::error_code ec;
        fs::path created = data_path / "savegame";
        if (fs::create_directories(created, ec) || fs::is_directory(created, ec)) {
            return created;
        }
    }
    if (char* base = SDL_GetBasePath()) {
        fs::path path = fs::path(base) / "saves";
        SDL_free(base);
        return path;
    }
    throw std::runtime_error("Cannot locate the executable directory for saves");
}

bool is_original_save_directory(const fs::path& directory, const std::string& data) {
    auto normalized = [](const fs::path& path) {
        std::string result = fs::weakly_canonical(path).generic_string();
#ifdef _WIN32
        for (char& ch : result) ch = char(std::tolower(static_cast<unsigned char>(ch)));
#endif
        while (result.size() > 1 && result.back() == '/') result.pop_back();
        return result;
    };
    const std::string actual = normalized(directory);
    const fs::path data_path(data);
    for (const auto& path : {data_path / "savedata", data_path.parent_path() / "savedata"}) {
        const std::string original = normalized(path);
        if (actual == original || actual.compare(0, original.size() + 1, original + '/') == 0)
            return true;
    }
    return false;
}

bool engine_save_directory_allowed(const fs::path& directory, const std::string& data) {
    if (!is_original_save_directory(directory, data)) return true;
    if (dc4::is_dc1_game(data)) return true;
    dc4::MesFile main_script;
    return main_script.load_file(dc4::resolve_asset((fs::path(data) / "MES/main.mes").string())) &&
        !dc4::native_save_prefix(main_script.version).empty();
}

std::string save_fingerprint(const fs::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file || file.tellg() > 4 * 1024 * 1024) return "";
    file.seekg(0);
    uint64_t hash = 14695981039346656037ull;
    char buffer[4096];
    while (file.read(buffer, sizeof(buffer)) || file.gcount())
        for (std::streamsize i = 0; i < file.gcount(); ++i) { hash ^= uint8_t(buffer[i]); hash *= 1099511628211ull; }
    if (!file.eof()) return "";
    std::ostringstream result; result << std::hex << hash;
    return result.str();
}

std::string to_utf8(const std::u16string& text) {
    std::string result;
    for (size_t i = 0; i < text.size(); ++i) {
        uint32_t ch = text[i];
        if (ch >= 0xD800 && ch <= 0xDBFF && i + 1 < text.size() && text[i + 1] >= 0xDC00 && text[i + 1] <= 0xDFFF)
            ch = 0x10000 + ((ch - 0xD800) << 10) + (text[++i] - 0xDC00);
        else if (ch >= 0xD800 && ch <= 0xDFFF) ch = 0xFFFD;
        if (ch < 0x80) result.push_back(char(ch));
        else if (ch < 0x800) { result.push_back(char(0xC0 | (ch >> 6))); result.push_back(char(0x80 | (ch & 63))); }
        else if (ch < 0x10000) {
            result.push_back(char(0xE0 | (ch >> 12))); result.push_back(char(0x80 | ((ch >> 6) & 63))); result.push_back(char(0x80 | (ch & 63)));
        } else {
            result.push_back(char(0xF0 | (ch >> 18))); result.push_back(char(0x80 | ((ch >> 12) & 63)));
            result.push_back(char(0x80 | ((ch >> 6) & 63))); result.push_back(char(0x80 | (ch & 63)));
        }
    }
    return result;
}

std::u16string from_utf8(const std::string& text) {
    std::u16string result;
    for (size_t i = 0; i < text.size();) {
        const uint8_t lead = uint8_t(text[i++]);
        uint32_t ch = lead;
        int count = lead < 0x80 ? 0 : (lead & 0xE0) == 0xC0 ? 1 : (lead & 0xF0) == 0xE0 ? 2 : (lead & 0xF8) == 0xF0 ? 3 : -1;
        if (count < 0 || i + size_t(count) > text.size()) return {};
        if (count) ch = lead & ((1u << (6 - count)) - 1);
        for (int n = 0; n < count; ++n) { const uint8_t c = uint8_t(text[i++]); if ((c & 0xC0) != 0x80) return {}; ch = (ch << 6) | (c & 63); }
        if ((count == 1 && ch < 0x80) || (count == 2 && ch < 0x800) || (count == 3 && ch < 0x10000) ||
            ch > 0x10FFFF || (ch >= 0xD800 && ch <= 0xDFFF)) return {};
        if (ch <= 0xFFFF) result.push_back(char16_t(ch));
        else { ch -= 0x10000; result.push_back(char16_t(0xD800 + (ch >> 10))); result.push_back(char16_t(0xDC00 + (ch & 1023))); }
    }
    return result;
}

bool write_save_preview(dc4scene::SceneRunner& scene, const fs::path& save) {
    const fs::path image_path = save.string() + ".preview.bmp";
    const fs::path text_path = save.string() + ".preview.txt";
    const fs::path temporary = text_path.string() + ".tmp";
    auto clear = [&]() {
        std::error_code ec;
        fs::remove(text_path, ec); ec.clear(); fs::remove(image_path, ec); ec.clear(); fs::remove(temporary, ec);
    };
    // The fingerprint prevents a retained old sidecar from being shown even
    // when the OS refuses removal, or when someone replaces a save externally.
    clear();
    struct RestoreMessage {
        dc4scene::SceneRunner& scene;
        bool visible;
        ~RestoreMessage() { scene.set_message_visible(visible); }
    } restore{scene, scene.message_visible()};
    try {
        const std::string fingerprint = save_fingerprint(save);
        if (fingerprint.empty()) return false;
        scene.set_message_visible(false);
        scene.draw(-1);
        Surface full(SDL_CreateRGBSurfaceWithFormatFrom(const_cast<uint8_t*>(scene.frame().data()),
            1280, 720, 32, 1280 * 4, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
        Surface thumbnail(SDL_CreateRGBSurfaceWithFormat(0, 128, 72, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
        if (!full || !thumbnail) return false;
        SDL_SetSurfaceBlendMode(full.get(), SDL_BLENDMODE_NONE);
        if (SDL_BlitScaled(full.get(), nullptr, thumbnail.get(), nullptr) < 0 || SDL_SaveBMP(thumbnail.get(), image_path.string().c_str()) < 0) {
            clear(); return false;
        }
        auto excerpt = scene.visible_text();
        if (scene.save_format_version() == 0x5F69) {
            const auto title = dc4scene::detail::dc2ty_scenario_title(scene.script_name());
            excerpt = dc4scene::sjis_to_utf16(std::string(title.empty() ? std::string_view(scene.script_name()) : title));
        } else if (!scene.speaker().empty()) excerpt = dc4scene::sjis_to_utf16(scene.speaker()) + u": " + excerpt;
        for (char16_t& ch : excerpt) if (ch == u'\n' || ch == u'\r') ch = u' ';
        if (excerpt.size() > 256) excerpt.resize(256);
        std::ofstream text(temporary, std::ios::binary | std::ios::trunc);
        text << "DC4PREVIEW1 " << fingerprint << '\n' << to_utf8(excerpt);
        text.close();
        if (!text) { clear(); return false; }
        fs::rename(temporary, text_path);
        return true;
    } catch (...) { clear(); return false; }
}

// Session history with exact scene snapshots and original-style row previews.
struct Backlog {
    std::vector<dc4ui::LogRow> rows;
    int visible_rows = dc4ui::LogScreen::kVisibleRows;
    int scroll = 0;  // oldest visible row index
    bool open = false;
    void add(dc4scene::SceneRunner& scene, int line) {
        rows.push_back(dc4ui::capture_log_row(scene, line));
        if (rows.size() > 4000) rows.erase(rows.begin(), rows.begin() + (rows.size() - 4000));
        size_t snapshot_bytes = 0, snapshot_count = 0;
        for (size_t i = rows.size(); i > 0; --i) {
            auto& bytes = rows[i-1].snapshot;
            if (bytes.empty()) continue;
            if (++snapshot_count > 512 || snapshot_bytes + bytes.size() > 16 * 1024 * 1024) bytes.clear();
            else snapshot_bytes += bytes.size();
        }
        scroll = max_scroll();
    }
    int max_scroll() const { return std::max(0, int(rows.size()) - visible_rows); }
    void move(int amount) { scroll = std::clamp(scroll + amount, 0, max_scroll()); }
};

// Save IO stays in the desktop host; the shared screen receives slot metadata.
struct SaveSlots {
    bool open = false;
    int latest_slot = -1;  // Most recent numbered save, or -1 when none exist.
    fs::path latest_path;
    std::vector<dc4ui::SaveSlot> entries{dc4ui::SaveScreen::kSlotCount};

    static void read_ty_metadata(const fs::path& path, dc4ui::SaveSlot* entry) {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        const auto size = file.tellg();
        if (size < 28 || size > 4 * 1024 * 1024) return;
        file.seekg(0);
        std::vector<uint8_t> bytes(size_t(std::min<std::streamoff>(size, 0x2944)), 0);
        if (!file.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(bytes.size()))) return;
        auto word = [&](size_t at) {
            return uint32_t(bytes[at]) | uint32_t(bytes[at + 1]) << 8 |
                uint32_t(bytes[at + 2]) << 16 | uint32_t(bytes[at + 3]) << 24;
        };
        const bool native = size == 0x2944 && word(0) == 1;
        const bool snapshot = std::memcmp(bytes.data(), "DC4SAVE\0", 8) == 0;
        if (!native && !snapshot) return;
        const size_t offset = native ? 4 : 28, capacity = native ? 128 : word(24);
        if (capacity == 0 || capacity > 255 || offset + capacity > bytes.size()) return;
        size_t end = offset;
        while (end < offset + capacity && bytes[end]) ++end;
        if (native && end == offset + capacity) return;
        const std::string script(reinterpret_cast<const char*>(bytes.data() + offset), end - offset);
        const auto title = dc4scene::detail::dc2ty_scenario_title(script);
        if (!title.empty()) entry->excerpt = dc4scene::sjis_to_utf16(std::string(title));
        if (!native) return;
        if (bytes[0x1388] < 16) entry->character_icon = bytes[0x1388];
        std::tm date{};
        date.tm_year = 100 + bytes[0x138D]; date.tm_mon = int(bytes[0x1389]) - 1;
        date.tm_mday = bytes[0x138A]; date.tm_hour = bytes[0x138B]; date.tm_min = bytes[0x138C];
        date.tm_isdst = -1;
        const auto expected = date;
        if (std::mktime(&date) == std::time_t(-1) || date.tm_year != expected.tm_year ||
            date.tm_mon != expected.tm_mon || date.tm_mday != expected.tm_mday ||
            date.tm_hour != expected.tm_hour || date.tm_min != expected.tm_min) return;
        char formatted[64]{};
        std::strftime(formatted, sizeof(formatted), "%Y %m/%d %H:%M:%S", &date);
        entry->timestamp.assign(formatted, formatted + std::strlen(formatted));
    }

    static dc4ui::SaveSlot read(const fs::path& path, uint32_t version = 0) {
        dc4ui::SaveSlot entry;
        std::error_code ec;
        entry.occupied = fs::is_regular_file(path, ec);
        if (!entry.occupied) return entry;
        entry.timestamp = u"Saved snapshot";
        const auto modified = fs::last_write_time(path, ec);
        if (!ec) {
            const auto time = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                modified - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
            const auto stamp = std::chrono::system_clock::to_time_t(time);
            if (const auto* local = std::localtime(&stamp)) {
                char formatted[64]{};
                std::strftime(formatted, sizeof(formatted), "%Y %m/%d %H:%M:%S", local);
                entry.timestamp.assign(formatted, formatted + std::strlen(formatted));
            }
        }
        if (version == 0x5F69) read_ty_metadata(path, &entry);
        const bool dcpc = dc4::is_dc1_version(version);
        if (dcpc) {
            auto metadata = dc4scene::read_dcpc_save_metadata(path.string());
            entry.character_icon = metadata.character_icon;
            entry.story_date = std::move(metadata.story_date);
            if (!metadata.timestamp.empty()) entry.timestamp = std::move(metadata.timestamp);
        }
        const int icon_count = dcpc ? dc4scene::kDcpcSaveIconCount : 16;
        std::ifstream icon_file(path.string()+".icon");
        std::string icon_marker; std::getline(icon_file,icon_marker);
        int icon=-1;
        if(entry.character_icon<0 && icon_marker=="DC4ICON1 "+save_fingerprint(path) && icon_file>>icon && icon>=0 && icon<icon_count)
            entry.character_icon=icon;
        const fs::path preview_text = path.string() + ".preview.txt";
        const auto text_size = fs::file_size(preview_text, ec);
        if (ec || text_size > 4096) return entry;
        std::ifstream preview(preview_text, std::ios::binary);
        std::string marker; std::getline(preview, marker);
        const auto fingerprint = save_fingerprint(path);
        if (fingerprint.empty() || marker != "DC4PREVIEW1 " + fingerprint) return entry;
        std::string excerpt((std::istreambuf_iterator<char>(preview)), {});
        if (entry.excerpt.empty()) entry.excerpt = from_utf8(excerpt);
        const fs::path preview_image = path.string() + ".preview.bmp";
        if (fs::file_size(preview_image, ec) > 100000 || ec) return entry;
        std::ifstream bmp_header(preview_image, std::ios::binary);
        uint8_t header[26]{};
        if (!bmp_header.read(reinterpret_cast<char*>(header), sizeof(header)) || header[0] != 'B' || header[1] != 'M') return entry;
        auto dimension = [&](size_t offset) {
            return uint32_t(header[offset]) | (uint32_t(header[offset + 1]) << 8) |
                (uint32_t(header[offset + 2]) << 16) | (uint32_t(header[offset + 3]) << 24);
        };
        if (dimension(18) != 128 || dimension(22) != 72) return entry;
        Surface loaded(SDL_LoadBMP(preview_image.string().c_str()), SDL_FreeSurface);
        if (!loaded || loaded->w != 128 || loaded->h != 72) return entry;
        Surface rgba(SDL_ConvertSurfaceFormat(loaded.get(), SDL_PIXELFORMAT_RGBA32, 0), SDL_FreeSurface);
        if (!rgba) return entry;
        entry.thumbnail.w = 128;
        entry.thumbnail.h = 72;
        entry.thumbnail.rgba.resize(128 * 72 * 4);
        for (int y = 0; y < 72; ++y) std::memcpy(entry.thumbnail.rgba.data() + y * 128 * 4,
            static_cast<const uint8_t*>(rgba->pixels) + y * rgba->pitch, 128 * 4);
        return entry;
    }

    void refresh(const fs::path& directory, dc4ui::SaveScreen* screen, uint32_t version) {
        latest_slot = -1;
        fs::file_time_type latest_time = fs::file_time_type::min();
        auto consider_latest = [&](const fs::path& path, int slot) {
            std::error_code ec;
            const auto modified = fs::last_write_time(path, ec);
            if (!ec && (latest_slot < 0 || modified > latest_time)) {
                latest_time = modified;
                latest_slot = slot;
            }
        };
        for (int i = 0; i < dc4ui::SaveScreen::kSlotCount; ++i) {
            const auto path=dc4::resolve_save(directory,version,i+1);
            entries[size_t(i)]=read(path,version);
            screen->set_slot_occupied(i,entries[size_t(i)].occupied);
            if(entries[size_t(i)].occupied)consider_latest(path,i);
        }
        std::error_code ec;
        const fs::path quicksave = dc4::resolve_save(directory,version,0);
        const bool quick = fs::is_regular_file(quicksave, ec);
        latest_path=dc4::latest_save(directory,version);
        const auto automatic=dc4::auto_save(directory,version);
        screen->set_shortcuts(!latest_path.empty(), fs::is_regular_file(automatic,ec), quick);
        screen->set_special_slots(read(quicksave,version),latest_path.empty()?dc4ui::SaveSlot{}:read(latest_path,version),read(automatic,version));
    }
};

int run(const Options& o) {
    const std::string data = resolve_data(o.data);
    if (data.empty()) {
        fprintf(stderr, "Game data not found. Pass the AdvData directory or set DC4_ADVDATA.\n");
        return 1;
    }
    std::string overlay = o.overlay;
    if (overlay.empty() && !o.lang.empty()) {
        std::string l = o.lang;
        std::transform(l.begin(), l.end(), l.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        std::string target_folder = (l == "id" || l == "indonesian") ? "id_Data" :
                                    (l == "en" || l == "english") ? "eng_data" : "";
        if (!target_folder.empty()) {
            for (const auto& root : {fs::path(data).parent_path(), fs::path(data).parent_path().parent_path()}) {
                std::error_code ec;
                if (fs::is_directory(root / target_folder, ec)) {
                    overlay = (root / target_folder).string();
                    break;
                }
            }
        }
    }
    printf("AdvData: %s\n", data.c_str());
    if (!dc4::configure_resources(data, overlay, o.encoding)) {
        fprintf(stderr, "Ignoring a patch from a different Dal Segno edition: %s\n", overlay.c_str());
        overlay.clear();
    }
    if (!overlay.empty()) printf("Overlay: %s\n", overlay.c_str());
    if (!o.lang.empty()) {
        std::string l = o.lang;
        std::transform(l.begin(), l.end(), l.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (l == "id" || l == "indonesian") dc4::set_language(dc4::Language::Indonesian);
        else if (l == "en" || l == "english") dc4::set_language(dc4::Language::English);
        else if (l == "jp" || l == "japanese") dc4::set_language(dc4::Language::Japanese);
    }
    AudioLifetime audio;
    dc4::VoiceArchive voices;
    std::string err;
    const bool wants_audio = o.shot.empty() && !o.no_audio;
    bool audio_ready = false;
    if (wants_audio) {
        if (voices.open(data + "/VOICE.DAT", &err)) printf("VOICE.DAT: %zu entries\n", voices.entries().size());
        else fprintf(stderr, "VOICE.DAT: %s\n", err.c_str());
        audio_ready = audio.engine.init();
        if (!audio_ready) fprintf(stderr, "Audio device unavailable; continuing silently.\n");
    }
    if (o.test_audio) {
        if (!audio_ready) return 1;
        int begin = 0, end = 0;
        dc4::bgm_loop_for("001.pcm", &begin, &end);
        bool ok = audio.engine.play_bgm_file(data + "/MUSIC/001.pcm", size_t(std::max(0, begin)));
        ok = play_voice(audio.engine, voices, "VOICE\\system\\system_asa011") && ok;
        if (ok) { printf("Playing BGM 001 and system voice for three seconds.\n"); SDL_Delay(3000); }
        else fprintf(stderr, "Audio playback test failed.\n");
        return ok ? 0 : 1;
    }
    SDL_SetMainReady();
    // Screenshots use an offscreen software renderer: no desktop dependency,
    // device initialization, GPU readback-after-present, or animation race.
    if (SDL_Init(o.shot.empty() ? SDL_INIT_VIDEO | SDL_INIT_TIMER : SDL_INIT_TIMER) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return 1;
    }
    SdlLifetime sdl;
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    Window window(nullptr, SDL_DestroyWindow);
    Surface offscreen(nullptr, SDL_FreeSurface);
    Renderer renderer(nullptr, SDL_DestroyRenderer);
    if (!o.shot.empty()) {
        offscreen.reset(SDL_CreateRGBSurfaceWithFormat(0, o.width, o.height, 32, SDL_PIXELFORMAT_RGBA32));
        if (offscreen) renderer.reset(SDL_CreateSoftwareRenderer(offscreen.get()));
    } else {
        window.reset(SDL_CreateWindow("D.C.4 - dc4engine", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
            o.width, o.height, SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI));
        if (window) {
            SDL_SetWindowMinimumSize(window.get(), 640, 360);
            renderer.reset(SDL_CreateRenderer(window.get(), -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC));
            if (!renderer) renderer.reset(SDL_CreateRenderer(window.get(), -1, SDL_RENDERER_SOFTWARE));
        }
    }
    if (!renderer) { fprintf(stderr, "SDL window/renderer: %s\n", SDL_GetError()); return 1; }
    SDL_Renderer* ren = renderer.get();
    if (SDL_RenderSetLogicalSize(ren, dc4scene::kScreenW, dc4scene::kScreenH) < 0) {
        fprintf(stderr, "SDL logical size: %s\n", SDL_GetError()); return 1;
    }

    dc4scene::FontRenderer font;
    std::unique_ptr<dc4scene::SceneRunner> scene;
    Texture background(nullptr, SDL_DestroyTexture), sheet(nullptr, SDL_DestroyTexture);
    Texture frame_texture(nullptr, SDL_DestroyTexture);
    Texture gallery_texture(nullptr, SDL_DestroyTexture);
    int gallery_width=0, gallery_height=0;
    uint32_t dcpc_gallery_revision = 0;
    dc4ui::ScriptUi ui;
    dc4ui::LogScreen log_screen;
    dc4ui::SaveScreen save_screen;
    dc4ui::SystemMenu system_menu;
    dc4ui::ConfirmDialog global_confirm;
    dc4::MoviePlayer movie;
    bool movie_from_scene = false;
    bool startup_movie = false, startup_title_voice_pending = false;
    bool music_running = false;
    bool menu_open = false, slots_from_menu = false, slots_from_sidebar = false;
    bool current_line_read = false;
    bool profile_dirty = false;
    if (!load_font(&font, o.font, data)) {
        fprintf(stderr, "A Japanese font is required. Install MS Gothic or pass --font FILE.\n"); return 1;
    }
    const bool scripted_dalsegno = dc4::is_dalsegno_game(data) || dc4::is_dalsegno_in_future_game(data) || dc4::is_dc3_game(data);
    const bool scripted_dcpc = dc4::is_dc1_game(data);
    if (!scripted_dcpc && !system_menu.load(data, &err) && !scripted_dalsegno) {
        fprintf(stderr, "System menus: %s\n", err.c_str()); return 1;
    }
    auto active_save_version = [&]() -> uint32_t {
        if (system_menu.is_dc2ty()) return 0x5F69;
        return scene ? scene->save_format_version() : 0;
    };
    fs::path profile_dir;
    try {
        profile_dir = save_directory(data, overlay);
        if (dc4::is_dcpc_game(data) && o.shot.empty() && !save_directory_override())
            dc4::migrate_dcpc_saves(fs::u8path(data), profile_dir);
    } catch (const std::exception& failure) {
        fprintf(stderr, "Save directory: %s\n", failure.what());
        return 1;
    }
    const bool profile_allowed = engine_save_directory_allowed(profile_dir,data);
    if (system_menu.loaded() && profile_allowed && fs::is_regular_file(profile_dir / "profile.dc4profile"))
        if (!system_menu.load_profile((profile_dir / "profile.dc4profile").string(), &err))
            fprintf(stderr,"Profile: %s\n",err.c_str());
    if (system_menu.is_dc2ty()) {
        const auto active_sys = dc4::resolve_asset((profile_dir / "system.dat").string());
        if (fs::is_regular_file(active_sys)) {
            if (system_menu.load_system_dat(active_sys, &err)) profile_dirty = true;
            else fprintf(stderr, "PC progress: %s (%s)\n", active_sys.c_str(), err.c_str());
        }
    }
    auto flush_profile = [&]() {
        if (!o.shot.empty() || !profile_allowed) return;
        if (!system_menu.loaded() || !profile_dirty) return;
        try {
            fs::create_directories(profile_dir);
            if (system_menu.save_profile((profile_dir / "profile.dc4profile").string(),&err)) {
                if (system_menu.is_dc2ty()) {
                    const auto existing = dc4::resolve_asset((profile_dir / "system.dat").string());
                    const auto target = fs::is_regular_file(existing)
                        ? existing : (profile_dir / "system.dat").string();
                    system_menu.save_system_dat(target);
                }
                profile_dirty = false;
            }
            else fprintf(stderr,"Profile: %s\n",err.c_str());
        } catch(const std::exception& e) { fprintf(stderr,"Profile: %s\n",e.what()); }
    };
    profile_dirty=system_menu.profile_requires_save()||profile_dirty;
    flush_profile();
    system_menu.bind_confirmations(global_confirm);
    system_menu.bind_confirmations(save_screen.confirm_dialog());
    system_menu.set_confirmation_changed_callback([&] { profile_dirty=true; flush_profile(); });
    auto sync_progress = [&]() {
        if (!scene) return;
        if (system_menu.sync_progress(*scene)) profile_dirty=true;
    };
    auto observe = [&](const dc4::MesCommand& c,const std::string& script) {
        if (!system_menu.loaded()) return;
        system_menu.observe(c,script); profile_dirty=true;
    };
    auto apply_settings = [&]() {
        if (scripted_dalsegno) return;
        const auto cfg=system_menu.config();
        audio.engine.set_master_volume(cfg.master_enabled?cfg.master_volume:0);
        audio.engine.set_user_volume(dc4::AudioGroup::Bgm,cfg.music_enabled?cfg.music_volume:0);
        audio.engine.set_user_volume(dc4::AudioGroup::Se,cfg.se_enabled?cfg.se_volume:0);
        audio.engine.set_user_volume(dc4::AudioGroup::Voice,cfg.voice_enabled?cfg.voice_volume:0);
        audio.engine.set_movie_volume(cfg.movie_enabled?cfg.movie_volume:0);
        audio.engine.set_duck_music_for_voice(cfg.duck_music_for_voice,system_menu.variable(99,206));
        if (scene) {
            scene->set_window_opacity(cfg.window_opacity);
            scene->set_effects_enabled(cfg.effects!=0);
            scene->set_effect_speed(cfg.effect_speed);
            scene->set_text_speed(cfg.text_speed);
            if (system_menu.is_dc2ty()) {
                scene->set_variable(99,12,system_menu.variable(99,12));
                scene->set_variable(99,20,system_menu.variable(99,20));
            }
            for(size_t i=0;i<cfg.character_volume.size();++i)
                scene->set_character_volume(i,cfg.character_volume[i],cfg.character_muted[i]);
        }
        if(window) {
            bool full=(SDL_GetWindowFlags(window.get())&SDL_WINDOW_FULLSCREEN_DESKTOP)!=0;
            if(full!=cfg.fullscreen) SDL_SetWindowFullscreen(window.get(),cfg.fullscreen?SDL_WINDOW_FULLSCREEN_DESKTOP:0);
        }
    };
    auto title_music = [&]() {
        if(!audio_ready)return;
        const auto asset=system_menu.title_music();
        int begin=0,end=0;if(system_menu.scene_ui_script()!="start.mes")dc4::bgm_loop_for(asset,&begin,&end);
        audio.engine.play_bgm_file(dc4::resolve_asset(data+"/"+asset),size_t(std::max(begin,0)),size_t(std::max(end,0)),true);
    };
    Backlog backlog;
    bool thumbnails_on = true;
    bool thumb_drag = false;
    SaveSlots slots;
    // Builds a fresh SceneRunner settled up to a dialogue index. Shared by
    // startup and the Log screen's scene-jump button. `history` (when given)
    // collects every settled line with its dialogue index.
    auto build_scene = [&](const std::string& scene_name, int line,
                           bool animate_last, Backlog* history, const std::string& entry = {}, bool replay = false,
                           const std::vector<uint8_t>& presentation = {},
                           bool retain_title_music = false) -> std::unique_ptr<dc4scene::SceneRunner> {
        auto rebuilt = std::make_unique<dc4scene::SceneRunner>(data);
        rebuilt->set_use_system_menu(system_menu.loaded());
        rebuilt->set_debug(o.debug || std::getenv("DC4_DEBUG"));
        rebuilt->set_strict_opcodes(o.strict_opcodes);
        rebuilt->set_font(&font);
        rebuilt->set_observer(observe);
        if (audio_ready) rebuilt->set_audio(&audio.engine, &voices);
        if (!rebuilt->load_sheets(data + "/MES/start.mes") ||
            !rebuilt->load_ui_script(data + "/MES/" +
                ((scripted_dalsegno || scripted_dcpc) ? "start.mes" : system_menu.scene_ui_script())) ||
            !rebuilt->load_script(script_path(data, scene_name), entry)) {
            fprintf(stderr, "Scene initialization failed: %s\n", rebuilt->last_error().c_str());
            return nullptr;
        }
        if (dc4::is_dc3pp_version(rebuilt->save_format_version())) {
            for (const auto& root : {fs::path(data), fs::path(data).parent_path()}) {
                for (const char* rel : {"SaveData/system.dat", "savedata/system.dat", "system.dat"}) {
                    const auto path = dc4::resolve_asset((root / rel).string());
                    if (fs::is_regular_file(path)) rebuilt->load_dalsegno_system(path);
                }
            }
        }
        if (scripted_dcpc) {
            const std::string directory = profile_allowed ? profile_dir.u8string() : "";
            rebuilt->load_dcpc_given_name(directory);
            rebuilt->load_dcpc_system_voice(directory);
            if (dc4::is_dcpc_game(data) && !rebuilt->load_dcpc_gallery_progress(directory, &err))
                fprintf(stderr, "D.C.P.C. gallery: %s\n", err.c_str());
        }
        if (system_menu.loaded()) system_menu.initialize_scene(*rebuilt,replay);
        if ((scripted_dalsegno || scripted_dcpc) && line == 0) {
            rebuilt->set_animation_enabled(animate_last);
            rebuilt->advance_to_next_text();
            if (!rebuilt->last_error().empty()) {
                fprintf(stderr, "Scene initialization failed: %s\n", rebuilt->last_error().c_str());
                return nullptr;
            }
            return rebuilt;
        }
        if (!presentation.empty() && rebuilt->seed_dc2dm_presentation(presentation))
            rebuilt->set_variable(99,12,system_menu.variable(99,12));
        if (retain_title_music) rebuilt->seed_dc2dm_bgm(system_menu.title_music());
        if(line==0)rebuilt->set_auto_save_path(dc4::auto_save_target(profile_dir,rebuilt->save_format_version()).string());
        for (int i = 0; i <= line; ++i) {
            // Settle earlier dialogue indices; animate only the requested line.
            rebuilt->set_animation_enabled(i == line ? animate_last : false);
            while (rebuilt->waiting_for_time()) rebuilt->finish_script_wait();
            while (!rebuilt->advance_to_next_text()) {
                if (rebuilt->waiting_for_time()) {
                    if (!presentation.empty() && i == line && animate_last) break;
                    rebuilt->finish_script_wait();
                    continue;
                }
                if (rebuilt->waiting_for_choice() && i == line) break;
                if (i == line && !rebuilt->pending_movie().empty()) break;
                fprintf(stderr, "Cannot reach dialogue %d (stopped at %d): %s\n", line, i, rebuilt->last_error().c_str());
                return nullptr;
            }
            rebuilt->set_message_visible(true);
            if (history) history->add(*rebuilt, i);
        }
        return rebuilt;
    };
    const bool system_panel = !o.panel.empty() && o.panel!="save" && o.panel!="load" && o.panel!="backlog";
    const bool start_title = o.title || o.config || system_panel || (o.scene.empty() && o.shot.empty() && o.panel.empty() && o.movie.empty());
    if (!o.movie.empty()) {
        movie_from_scene = false;
        if (!movie.open(data, o.movie, audio_ready ? &audio.engine : nullptr, &err)) {
            fprintf(stderr, "Cannot open movie '%s': %s\n", o.movie.c_str(), err.c_str());
            return 1;
        }
    } else if (scripted_dalsegno || scripted_dcpc) {
        const bool direct_menu = scripted_dcpc && o.scene.empty() && (!o.shot.empty() || o.config);
        const std::string initial = o.scene.empty()
            ? ((scripted_dcpc && !direct_menu) ? "start.mes" : "main.mes") : o.scene;
        const char* direct_entry = dc4::is_dcws_game(data) ? "maininit" : "menu0";
        scene = build_scene(initial, o.line, o.shot.empty() || o.effect_ms >= 0, &backlog,
                            direct_menu ? direct_entry : "");
        if (!scene) return 1;
        if (o.config || o.panel == "config") {
            const bool opened = scripted_dcpc ? scene->open_dcpc_config() : scene->jump_to_label("config");
            if (!opened) return 1;
            scene->advance_to_next_text();
        }
        if (!o.shot.empty() && o.effect_ms >= 0) scene->update(uint32_t(o.effect_ms));
        if (o.scene.empty() && o.shot.empty() && !o.config && o.panel.empty() &&
            (dc4::is_dc3wy_game(data) || dc4::is_dc3dd_game(data))) {
            const std::string lang = dc4::get_language() == dc4::Language::Indonesian ? "id"
                : dc4::get_language() == dc4::Language::English ? "en" : "jp";
            const auto opening = dc4::resolve_movie_file(data, o.overlay, lang, "GOP.mpg");
            if (!opening.empty() && movie.open_file(opening, audio_ready ? &audio.engine : nullptr, &err)) {
                if (audio_ready) audio.engine.stop_group(dc4::AudioGroup::Bgm);
                startup_movie = true;
                movie_from_scene = false;
            }
        }
    } else if (!start_title) {
        std::string initial_scene=o.scene;
        if(initial_scene.empty()) {
            dc4::MesFile main_script;
            initial_scene=main_script.load_file(data+"/MES/main.mes") &&
                main_script.dialect==dc4::MesDialect::ClassicDM ? "SCESELECT.mes" : kOpening;
        }
        scene = build_scene(initial_scene, o.line,
                            o.shot.empty() || o.effect_ms >= 0, &backlog);
        if (!scene) return 1;
        if (o.choice && !scene->waiting_for_choice()) {
            scene->advance_to_next_text();
        }
        if (!o.shot.empty() && o.effect_ms >= 0) scene->update(uint32_t(o.effect_ms));
        current_line_read=system_menu.scene_seen(scene->script_name(),"@"+std::to_string(scene->script_position()));
    } else {
        menu_open=true;
        dc4ui::SystemMenuPage page=dc4ui::SystemMenuPage::Title;
        if(o.panel=="extras")page=dc4ui::SystemMenuPage::Extras;
        else if(o.panel=="config" || o.config)page=dc4ui::SystemMenuPage::Config;
        else if(o.panel=="gallery")page=dc4ui::SystemMenuPage::Gallery;
        else if(o.panel=="music" || o.panel=="movies")page=dc4ui::SystemMenuPage::Music;
        else if(o.panel=="scenes")page=dc4ui::SystemMenuPage::Scenes;
        system_menu.open(page);
        if(o.config_page)system_menu.set_config_page(o.config_page-1);
        if(o.panel=="movies")system_menu.activate("selmovie");
        const auto opening = page == dc4ui::SystemMenuPage::Title && o.shot.empty()
            ? system_menu.startup_movie() : std::string{};
        if (!opening.empty()) {
            startup_movie = true;
            menu_open = false;
            if (!movie.open(data, opening, audio_ready ? &audio.engine : nullptr, &err)) {
                fprintf(stderr, "Startup movie: %s\n", err.c_str());
                startup_movie = false;
                menu_open = true;
                system_menu.open_title_intro();
                startup_title_voice_pending = true;
                title_music();
            }
        } else if(page==dc4ui::SystemMenuPage::Title || page==dc4ui::SystemMenuPage::Extras)title_music();
    }
    flush_profile();
    if (!log_screen.load(data)) fprintf(stderr, "Log screen artwork unavailable\n");
    backlog.visible_rows = log_screen.visible_rows();
    log_screen.set_latin_mode(dc4::is_latin());
    if (!save_screen.load(data, &err)) fprintf(stderr, "Save/Load screen artwork unavailable: %s\n", err.c_str());
    save_screen.set_language(dc4::get_language());
    save_screen.set_navigation(true,true,true);
    if (!global_confirm.load(data, &err)) fprintf(stderr, "Confirm dialog artwork unavailable: %s\n", err.c_str());
    global_confirm.set_language(dc4::get_language());
    frame_texture.reset(SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32,
        SDL_TEXTUREACCESS_STREAMING, dc4scene::kScreenW, dc4scene::kScreenH));
    if (!frame_texture) { fprintf(stderr, "Frame texture: %s\n", SDL_GetError()); return 1; }
    SDL_SetTextureBlendMode(frame_texture.get(), SDL_BLENDMODE_NONE);
    if(profile_allowed) {
        const auto save_version = active_save_version();
        slots.refresh(profile_dir,&save_screen,save_version);
        system_menu.set_save_available(!slots.latest_path.empty(),fs::is_regular_file(dc4::resolve_save(profile_dir,save_version,0)),fs::is_regular_file(dc4::auto_save(profile_dir,save_version)));
    }
    apply_settings();
    if (audio_ready && !o.bgm.empty()) {
        int begin = 0, end = 0;
        dc4::bgm_loop_for(o.bgm, &begin, &end);
        if (!audio.engine.play_bgm_file((fs::path(data) / "MUSIC" / o.bgm).string(), size_t(std::max(0, begin))))
            fprintf(stderr, "Cannot play BGM: %s\n", o.bgm.c_str());
    }
    if (audio_ready && !o.voice.empty() && !play_voice(audio.engine, voices, o.voice))
        fprintf(stderr, "Cannot play voice: %s\n", o.voice.c_str());

    bool line_done = !o.shot.empty(), auto_mode = false, skip_mode = false, run_loop = true;
    int mx = o.hover_x, my = o.hover_y;
    int dialogue_index = o.line;  // scene-jump target for newly added backlog rows
    bool mouse_down = o.down;
    Uint32 line_start = SDL_GetTicks(), line_finished = line_start, last_skip = line_start;
    Uint32 animation_tick = line_start;
    dc4ui::Dc2pcMenuTransition menu_transition;
    bool menu_commit_due = false;
    bool quit_after_voice = false;
    std::string status;
    auto update_title = [&]() {
        if (!window) return;
        std::string title = "D.C.4 - dc4engine";
        if (movie.active()) {
            title += " | Movie";
        } else if (menu_open) {
            static const char* names[]={"Title","Extras","Config","Gallery","Music","Scenes","Interview"};
            title += std::string(" | ")+names[int(system_menu.page())];
        } else if (slots.open) {
            title += save_screen.mode() == dc4ui::SaveMode::Load ? " | Load" : " | Save";
            title += " - page " + std::to_string(save_screen.page() + 1);
        }
        else if (backlog.open) title += " | Backlog";
        else if (auto_mode) title += " | Auto";
        else if (skip_mode) title += " | Skip";
        if (!status.empty()) title += " | " + status;
        else title += " | F1: controls";
        SDL_SetWindowTitle(window.get(), title.c_str());
    };
    auto notify = [&](const std::string& text) { status = text; printf("%s\n", text.c_str()); update_title(); };
    auto reset_line = [&]() {
        line_start = SDL_GetTicks(); line_finished = line_start; line_done = false;
        ++dialogue_index;
        backlog.add(*scene, dialogue_index);
        current_line_read=system_menu.scene_seen(scene->script_name(),"@"+std::to_string(scene->script_position()));
        sync_progress();flush_profile();
        status.clear(); update_title();
    };
    auto mark_read = [&]() {
        if(!scene || scene->current_line().empty())return;
        system_menu.mark_scene_seen(scene->script_name(),"@"+std::to_string(scene->script_position()));
        profile_dirty=true;
    };
    auto movie_audio_engine = [&](const std::string& mov) -> dc4::AudioEngine* {
        if (!audio_ready) return nullptr;
        const bool is_dc4 = dc4::is_dc4_or_dc4ph_game(data);
        const bool is_kotori = is_dc4 && (dc4::is_kotori_song_movie(mov) || (scene && scene->is_effect_movie()));
        return is_kotori ? nullptr : &audio.engine;
    };
    std::function<void()> advance_script;
    advance_script = [&]() {
        if(!scene)return;
        if(scene->advance_to_next_text()){reset_line();return;}
        if (o.strict_opcodes && !scene->last_error().empty())
            throw std::runtime_error(scene->last_error());
        if (scene->dcpc_gallery_active()) auto_mode = skip_mode = false;
        sync_progress();flush_profile();
        if (scene->quit_requested()) { run_loop = false; return; }
        if(!scene->pending_movie().empty()) {
            movie_from_scene=true;
            if(!movie.open(data,scene->pending_movie(),movie_audio_engine(scene->pending_movie()),&err)) {
                notify("Movie: "+err);scene->finish_movie();movie_from_scene=false;
                if (scripted_dcpc) advance_script();
            }
        } else if(scene->waiting_for_time())return;
        else if(scene->waiting_for_choice())notify("Choose an option");
        else if(scene->scene_ended() && scene->last_error().empty()) {
            if (scripted_dcpc) {
                auto_mode = skip_mode = false;
                if (scene->open_dcpc_title()) advance_script();
                else notify(scene->last_error());
                return;
            }
            auto_mode=skip_mode=false;menu_open=true;system_menu.set_in_game(false);
            if(scene->variable(9,7))system_menu.resume_scenes();
            else {
                system_menu.open(dc4ui::SystemMenuPage::Title);
                if (system_menu.is_dc2ty()) {
                    system_menu.open_title_intro();
                    startup_title_voice_pending = true;
                }
            }
            scene->finish_replay();
            audio.engine.stop_all();title_music();update_title();
        } else if(!scene->last_error().empty())notify(scene->last_error());
    };
    auto advance = [&]() {
        if (!scene || menu_open || backlog.open || slots.open) return;
        if (scene->dcpc_gallery_active()) {
            scene->finish_script_wait();
            advance_script();
            return;
        }
        if (scene->sidebar_visible()) { scene->set_sidebar_visible(false); return; }
        if (scene->reviewing_dialogue()) { scene->return_to_dialogue(); return; }
        if (scene->waiting_for_choice()) return;
        if (scene->waiting_for_time()) {
            if (scene->effect_pck_active()) return;
            scene->finish_script_wait();
            advance_script();
            return;
        }
        if (!scene->message_visible()) { scene->set_message_visible(true); return; }
        if (!line_done) { line_done = true; line_finished = SDL_GetTicks(); return; }
        mark_read();
        if(system_menu.config().stop_voice_on_advance)audio.engine.stop_group(dc4::AudioGroup::Voice);
        advance_script();
    };
    auto advance_skip = [&](Uint32 now) {
        advance();
        scene->finish_animations();
        last_skip = now;
    };
    auto select_choice = [&](size_t index) {
        if (!scene || !scene->waiting_for_choice() || index >= scene->choices().size()) return;
        if(system_menu.config().stop_auto_at_choice)auto_mode=false;
        if(system_menu.config().stop_skip_at_choice)skip_mode=false;
        if (!scene->choose(index)) { notify(scene->last_error()); return; }
        advance_script();
    };
    auto browse_dialogue = [&](int direction) {
        if (!scene || menu_open) return;
        auto_mode = skip_mode = false;
        if (scene->browse_dialogue(direction) && scripted_dcpc && !line_done) {
            line_done = true;
            line_finished = SDL_GetTicks();
        }
    };
    auto toggle_backlog = [&]() {
        if (!scene || menu_open) return;
        if (scripted_dcpc) {
            browse_dialogue(-1);
        } else {
            auto_mode = skip_mode = false;
            backlog.open = !backlog.open;
            backlog.scroll = backlog.max_scroll();
        }
        status.clear(); update_title();
    };
    // シーンジャンプ: rebuild the opening scene settled at the row's dialogue.
    // History restarts at the jump point; advancing re-accumulates the rest.
    auto jump_to_row = [&](int row_index) {
        if (!scene) return;
        if(row_index<0 || size_t(row_index)>=backlog.rows.size())return;
        const dc4ui::LogRow row = backlog.rows[size_t(row_index)];
        if (row.snapshot.empty()) { notify("This older log row has no retained scene snapshot"); return; }
        const bool is_dc3 = dc4::is_dc3_version(scene->save_format_version());
        const bool was_replay = scene->dalsegno_replay_active();
        const int replay_route = scene->dalsegno_replay_route();
        const int replay_page = scene->dalsegno_replay_page();
        if(!scene->restore_state(row.snapshot,&err)){notify("Scene jump failed: "+err);return;}
        if (was_replay && is_dc3) scene->restore_dalsegno_replay_state(true, replay_route, replay_page);
        if (dc4::is_dalsegno_if_version(scene->save_format_version()))
            scene->start_dalsegno_fade_from_black(24);
        system_menu.restore_scene_progress(*scene);
        backlog.rows.erase(backlog.rows.begin() + size_t(row_index)+1, backlog.rows.end());
        backlog.scroll = backlog.max_scroll();
        dialogue_index = row.line;
        line_done = true;
        line_start = line_finished = SDL_GetTicks();
        backlog.open = false;
        apply_settings();
        notify("Scene jump: line " + std::to_string(row.line + 1));
        update_title();
    };
    auto play_row_voice = [&](const dc4ui::LogRow& row) {
        if (row.voice.empty()) return;
        if (!play_voice(audio.engine, voices, row.voice)) notify("Voice not found: " + row.voice);
    };
    auto close_slots = [&]() {
        slots.open = false;
        menu_open = slots_from_menu;
        if (slots_from_sidebar && scene) scene->set_sidebar_visible(true);
        slots_from_menu = slots_from_sidebar = false;
        save_screen.cancel_confirm();
        save_screen.cancel_pointer();
        mouse_down = false;
        status.clear(); update_title();
    };
    auto play_sys_voice = [&](int event_id) {
        if (!audio_ready || !voices.loaded()) return;
        const auto cfg = system_menu.config();
        if (!cfg.voice_enabled || !cfg.master_enabled) return;
        const auto asset = system_menu.system_voice(event_id);
        if (asset.empty()) return;
        if (system_menu.is_dc2ty()) {
            if (scene) scene->prepare_system_voice();
            audio.engine.set_channel_user_volume(8,100);
        }
        play_voice(audio.engine, voices, asset);
    };
    auto capture_dcpc_presentation = [&] {
        const bool visible = scene->message_visible();
        if (slots.open) scene->set_message_visible(false);
        scene->draw(-1);
        scene->set_message_visible(visible);
        auto outgoing = scene->frame();
        if (slots.open) save_screen.draw(slots.entries, mx, my, mouse_down, font, &outgoing);
        return outgoing;
    };
    auto start_dcpc_menu_exit = [&](std::vector<uint8_t> outgoing, dc4scene::DcpcMenuExit effect) {
        if (!scene->start_dcpc_menu_exit(outgoing, effect)) return;
        menu_transition.start_custom_outgoing(std::move(outgoing), scene->variable(99, 12), 0,
            [&](uint32_t elapsed) { return scene->update_classic_menu_exit(elapsed); },
            [&](std::vector<uint8_t>* pixels) { scene->draw_classic_menu_exit(pixels); });
        menu_commit_due = false;
        animation_tick = SDL_GetTicks();
    };
    auto persist_state = [&](bool load, int slot, int character_icon=-1) {
        if (!scene || slot < -3 || slot >= dc4ui::SaveScreen::kSlotCount || (slot <= -2 && !load)) return;
        if (!scene->save_load_allowed()) return;
        auto_mode = skip_mode = false;
        mouse_down = false;
        save_screen.cancel_pointer();
        const std::string operation = slot == -3 ? "Auto load" : slot == -2 ? "Latest load" : slot == -1 ? (load ? "Quick load" : "Quick save") :
            std::string(load ? "Load" : "Save") + " - slot " + std::to_string(slot + 1);
        bool preview_ok = true;
        try {
            const fs::path directory = save_directory(data, overlay);
            if (!engine_save_directory_allowed(directory, data)) {
                notify("Set DC4_SAVE_DIR to a separate directory for emulator saves"); return;
            }
            const auto version = active_save_version();
            fs::path path;
            if (!load) path = dc4::save_target(directory, version, slot + 1);
            else if (slot == -3) path = dc4::auto_save(directory, version);
            else if (slot == -2) path = slots.latest_path;
            else path = dc4::resolve_save(directory, version, slot + 1);
            // Empty Load rows are inert, including when a file disappears
            // after the screen was opened. Quick-load failures still report.
            if (slot >= 0) {
                const bool occupied = fs::is_regular_file(path);
                if (load && !occupied) return;
            }
            if (load) {
                auto outgoing = scripted_dcpc ? capture_dcpc_presentation() : std::vector<uint8_t>{};
                if (!scene->load_state(path.string())) { notify(operation + " failed: " + scene->last_error()); return; }
                if (scripted_dcpc) flush_profile();
                scene->set_auto_save_path(dc4::auto_save_target(directory,scene->save_format_version()).string());
                system_menu.restore_scene_progress(*scene);
                backlog = Backlog{};
                backlog.add(*scene, dialogue_index);
                line_done = true;
                line_start = line_finished = SDL_GetTicks();
                scene->set_message_visible(true);
                if (scripted_dcpc) scene->set_sidebar_visible(false);
                menu_open = slots_from_menu = slots_from_sidebar = false;
                apply_settings();
                current_line_read=system_menu.scene_seen(scene->script_name(),"@"+std::to_string(scene->script_position()));
                if (scripted_dcpc) start_dcpc_menu_exit(std::move(outgoing),
                    slot == -1 ? dc4scene::DcpcMenuExit::QuickLoad : dc4scene::DcpcMenuExit::SlotLoad);
            } else {
                fs::create_directories(directory);
                const bool native_icon = (version == 0x9969 || version == 0x5F69) && character_icon >= 0 && character_icon < 16;
                const int previous_icon = scene->variable(9,20);
                if (native_icon) scene->set_variable(9,20,character_icon);
                if (!scene->save_state(path.string(), character_icon)) {
                    if (native_icon) scene->set_variable(9,20,previous_icon);
                    notify(operation + " failed: " + scene->last_error()); return;
                }
                std::ofstream icon_file(path.string()+".icon",std::ios::trunc);
                icon_file << "DC4ICON1 " << save_fingerprint(path) << '\n' << character_icon;
                preview_ok = write_save_preview(*scene, path) && bool(icon_file);
            }
            if (load) slots.open = false;
            backlog.open = false;
            slots.refresh(directory,&save_screen,scene->save_format_version());
            system_menu.set_save_available(!slots.latest_path.empty(),fs::is_regular_file(dc4::resolve_save(directory,scene->save_format_version(),0)),fs::is_regular_file(dc4::auto_save(directory,scene->save_format_version())));
            if (system_menu.is_dc2dm() || system_menu.is_dc2ty()) play_sys_voice(load ? 23 : 22);
            notify(operation + (load ? " restored" : " written") + (preview_ok ? "" : " (preview unavailable)"));
        } catch (const std::exception& e) {
            notify(operation + " failed: " + e.what());
        }
    };
    auto open_slots = [&](bool load, bool from_dcpc_title = false) {
        if (scene && !scene->save_load_allowed()) return;
        if (!scene) {
            if(!load)return;
            scene=std::make_unique<dc4scene::SceneRunner>(data);scene->set_font(&font);scene->set_observer(observe);
            scene->set_strict_opcodes(o.strict_opcodes);
            if(audio_ready)scene->set_audio(&audio.engine,&voices);
            scene->load_sheets(data+"/MES/start.mes");scene->load_ui_script(data+"/MES/"+system_menu.scene_ui_script());
        }
        auto_mode = skip_mode = false;
        backlog.open = false;
        save_screen.set_mode(load ? dc4ui::SaveMode::Load : dc4ui::SaveMode::Save);
        save_screen.cancel_pointer();
        try {
            const fs::path directory = save_directory(data, overlay);
            if (!engine_save_directory_allowed(directory, data)) {
                notify("Set DC4_SAVE_DIR to a separate directory for emulator saves"); return;
            }
            slots.refresh(directory, &save_screen,active_save_version());
        }
        catch (const std::exception& e) { notify(e.what()); return; }
        if (from_dcpc_title)
            start_dcpc_menu_exit(capture_dcpc_presentation(), dc4scene::DcpcMenuExit::TitleLoad);
        slots_from_menu = menu_open;
        slots_from_sidebar = scripted_dcpc && scene->sidebar_visible();
        if (slots_from_sidebar) scene->set_sidebar_visible(false, false);
        menu_open = false;
        slots.open = true;
        status.clear(); update_title();
    };
    auto select_slot = [&](int index) {
        if (index < 0 || index >= dc4ui::SaveScreen::kSlotCount) return;
        const bool load = save_screen.mode() == dc4ui::SaveMode::Load;
        if (load && !slots.entries[size_t(index)].occupied) return;
        persist_state(load, index, save_screen.selected_icon());
    };
    std::function<void()> pending_confirm;
    auto prompt = [&](dc4ui::ConfirmKind kind,std::function<void()> accepted) {
        auto_mode=skip_mode=false;mouse_down=false;
        global_confirm.set_language(dc4::get_language());
        if(global_confirm.open(kind))pending_confirm=std::move(accepted);
        else accepted();
    };
    auto finish_confirm = [&](bool yes) {
        global_confirm.answer(yes);auto accepted=std::move(pending_confirm);pending_confirm={};
        mouse_down=false;animation_tick=SDL_GetTicks();
        if(yes&&accepted)accepted();
    };
    auto quit = [&]() {
        if (system_menu.is_dc2dm()) { play_sys_voice(20); quit_after_voice = true; }
        else run_loop = false;
    };
    auto prompt_quit = [&]() {prompt(dc4ui::ConfirmKind::Quit,quit);};
    auto open_system = [&](dc4ui::SystemMenuPage page) {
        const auto before = system_menu.page();
        const bool from_scene=!menu_open && scene && !scene->script_name().empty();
        auto_mode=skip_mode=false;slots.open=false;backlog.open=false;mouse_down=false;
        system_menu.set_in_game(page==dc4ui::SystemMenuPage::Config && from_scene);
        if (page==dc4ui::SystemMenuPage::Title && scene) scene->finish_replay();
        system_menu.open(page);menu_open=true;
        if (page==dc4ui::SystemMenuPage::Title && system_menu.is_dc2ty()) {
            system_menu.open_title_intro();
            startup_title_voice_pending = true;
            animation_tick = SDL_GetTicks();
        }
        if(page==dc4ui::SystemMenuPage::Title || page==dc4ui::SystemMenuPage::Extras)title_music();
        else if(page==dc4ui::SystemMenuPage::Music)audio.engine.stop_bgm();
        play_sys_voice(system_menu.page_voice_event(before));
        status.clear();update_title();
    };
    auto return_title = [&]() {
        if (scripted_dcpc && scene) {
            auto_mode = skip_mode = mouse_down = false;
            movie.close(); movie_from_scene = false;
            audio.engine.stop_all();
            if (scene->return_to_dcpc_title()) advance_script();
            else notify(scene->last_error());
            animation_tick = SDL_GetTicks();
        } else if (scripted_dalsegno && scene) {
            auto_mode = skip_mode = mouse_down = false;
            if (scene->open_dalsegno_title()) {
                movie.close(); movie_from_scene = false;
                advance_script();
                animation_tick = SDL_GetTicks();
            } else notify(scene->last_error());
        } else if (system_menu.is_dc2ty() && scene && !scene->script_name().empty()) {
            std::vector<uint8_t> outgoing;
            if (menu_open) system_menu.draw(-1,-1,false,font,&outgoing);
            else if (movie.active()) movie.draw_rgba(&outgoing,dc4scene::kScreenW,dc4scene::kScreenH);
            else { scene->draw(-1); outgoing = scene->frame(); }
            if (!scene->start_dc2ty_title_exit(outgoing)) {
                open_system(dc4ui::SystemMenuPage::Title);
                return;
            }
            menu_transition.start_custom_outgoing(std::move(outgoing),system_menu.variable(99,12),1000,
                [&](uint32_t elapsed) { return scene->update_classic_menu_exit(elapsed); },
                [&](std::vector<uint8_t>* pixels) { scene->draw_classic_menu_exit(pixels); });
            menu_commit_due = false;
            auto_mode = skip_mode = mouse_down = false;
            system_menu.cancel_pointer();
            scene->set_pointer(-1,-1,false);
            animation_tick = SDL_GetTicks();
        } else if (system_menu.is_dc2dm() && scene && !scene->script_name().empty()) {
            const bool opening = movie.active() || !scene->pending_movie().empty();
            auto script = fs::path(scene->script_name()).stem().string();
            std::transform(script.begin(),script.end(),script.begin(),[](unsigned char c){return char(std::tolower(c));});
            if (!opening && script == "sceselect") {
                open_system(dc4ui::SystemMenuPage::Title);
                return;
            }
            std::vector<uint8_t> outgoing;
            if (menu_open) system_menu.draw(-1,-1,false,font,&outgoing);
            else if (movie.active()) movie.draw_rgba(&outgoing,dc4scene::kScreenW,dc4scene::kScreenH);
            else { scene->draw(-1); outgoing = scene->frame(); }
            if (opening) {
                menu_transition.start(std::move(outgoing),system_menu.variable(99,12));
                movie.close(); movie_from_scene = false;
                scene->finish_movie();
                audio.engine.stop_all();
            } else menu_transition.start_dc2dm_title(std::move(outgoing),dc4ui::dc2dm_title_particle_sheet(data));
            menu_commit_due = false;
            auto_mode = skip_mode = mouse_down = false;
            system_menu.cancel_pointer();
            scene->set_pointer(-1,-1,false);
            animation_tick = SDL_GetTicks();
        } else open_system(dc4ui::SystemMenuPage::Title);
    };
    auto prompt_title = [&]() {
        const bool replay=scene && scene->save_format_version()==0x9D72 && !scene->save_load_allowed();
        prompt(replay?dc4ui::ConfirmKind::ReplayExit:dc4ui::ConfirmKind::Title,[&,replay]{
            if(replay) {
                audio.engine.stop_all();
                scene->finish_replay();
                open_system(dc4ui::SystemMenuPage::Scenes);
                system_menu.resume_scenes();
                title_music();
            } else return_title();
        });
    };
    auto prompt_quick = [&](bool load) {
        if (scene && !scene->save_load_allowed()) return;
        if(load&&!fs::is_regular_file(dc4::resolve_save(profile_dir,active_save_version(),0))){notify("No quick save");return;}
        prompt(load?dc4ui::ConfirmKind::QuickLoad:dc4ui::ConfirmKind::QuickSave,[&,load]{persist_state(load,-1);});
    };
    auto start_scene = [&](const dc4ui::SystemMenuAction& selected) {
        auto script = fs::path(selected.asset).stem().string();
        std::transform(script.begin(),script.end(),script.begin(),[](unsigned char c){return char(std::tolower(c));});
        const bool selector = system_menu.is_dc2dm() && menu_open && script == "sceselect";
        const bool minigame = system_menu.is_dc2dm() && menu_open && script == "minigame";
        std::vector<uint8_t> presentation;
        if (selector || minigame) system_menu.draw(-1,-1,false,font,&presentation);
        if (!selector) audio.engine.stop_bgm();
        audio.engine.stop_group(dc4::AudioGroup::Se);
        audio.engine.stop_channel(6);
        audio.engine.stop_channel(7);
        Backlog history;
        auto started=build_scene(selected.asset,0,true,&history,selected.label,
                                 selected.type==dc4ui::SystemMenuActionType::StartScene,presentation,selector);
        if(!started){notify("Cannot start "+selected.asset);return;}
        scene=std::move(started);backlog=std::move(history);dialogue_index=0;
        menu_open=slots.open=backlog.open=false;auto_mode=skip_mode=false;
        line_done=false;line_start=line_finished=SDL_GetTicks();
        current_line_read=system_menu.scene_seen(scene->script_name(),"@"+std::to_string(scene->script_position()));
        apply_settings();sync_progress();flush_profile();update_title();
        if (selector || minigame) animation_tick=SDL_GetTicks();
    };
    auto finish_movie = [&]() {
        const bool resume=movie_from_scene;
        movie.close();movie_from_scene=false;
        if (startup_movie) {
            startup_movie = false;
            if (!system_menu.loaded()) {
                animation_tick = SDL_GetTicks();
                update_title();
                return;
            }
            menu_open = true;
            system_menu.set_in_game(false);
            system_menu.open_title_intro();
            startup_title_voice_pending = true;
            title_music();
            animation_tick = SDL_GetTicks();
            update_title();
        } else if(resume && scene){scene->finish_movie();advance_script();}
        else if(!o.movie.empty() && !o.title) run_loop = false;
    };
    auto menu_action = [&](const dc4ui::SystemMenuAction& selected) {
        using T=dc4ui::SystemMenuActionType;
        switch(selected.type) {
        case T::Back:
            play_sys_voice(11);
            if(scene && !scene->script_name().empty()){menu_open=false;scene->set_message_visible(true);}
            break;
        case T::NewGame:case T::StartScene:
            if (system_menu.scene_ui_script() != "start.mes" || selected.type != T::StartScene || (system_menu.is_dc2dm() && selected.voice_event))
                play_sys_voice(selected.voice_event ? selected.voice_event : 7);
            start_scene(selected);break;
        case T::Load:play_sys_voice(selected.voice_event ? selected.voice_event : 13);open_slots(true);break;
        case T::Save:play_sys_voice(12);open_slots(false);break;
        case T::LatestLoad:
            play_sys_voice(8);
            open_slots(true);if(!slots.latest_path.empty())persist_state(true,-2);break;
        case T::QuickLoad:play_sys_voice(8);open_slots(true);persist_state(true,-1);break;
        case T::AutoLoad:
            play_sys_voice(8);
            open_slots(true);
            if(scene&&scene->load_state(dc4::auto_save(profile_dir,scene->save_format_version()).string())){
                scene->set_auto_save_path(dc4::auto_save_target(profile_dir,scene->save_format_version()).string());
                system_menu.restore_scene_progress(*scene);
                if(scene->current_line().empty())scene->advance_to_next_text();
                menu_open=slots.open=false;apply_settings();
                if(system_menu.is_dc2dm())play_sys_voice(23);
            }
            break;
        case T::Quit:quit();break; // Already confirmed by SystemMenu.
        case T::Title:
            if (system_menu.is_dc2dm() || system_menu.is_dc2ty()) { return_title(); break; }
            audio.engine.stop_all();
            if(scene) scene->finish_replay();
            system_menu.set_in_game(false);
            system_menu.open(dc4ui::SystemMenuPage::Title);
            title_music();
            update_title();
            break;
        case T::PlayMusic: {
            std::string name=selected.asset;std::replace(name.begin(),name.end(),'\\','/');
            if(fs::path(name).extension().empty())name+=".pcm";
            int begin=0,end=0;if(system_menu.scene_ui_script()!="start.mes")dc4::bgm_loop_for(fs::path(name).filename().string(),&begin,&end);
            if(audio_ready&&!audio.engine.play_bgm_file((fs::path(data)/name).string(),size_t(std::max(0,begin)),size_t(std::max(0,end)),system_menu.variable(100,26)==0))
                notify("Cannot play "+name);
            music_running=audio_ready&&audio.engine.channel_playing(0);
            break;
        }
        case T::StopMusic:audio.engine.stop_bgm();music_running=false;break;
        case T::SeekMusic:audio.engine.seek_channel_fraction(0,double(selected.index)/100);break;
        case T::PlayVoice:
            if (audio_ready) {
                if (system_menu.is_dc2ty()) {
                    if (scene) scene->prepare_system_voice();
                    audio.engine.set_channel_user_volume(8,100);
                }
                play_voice(audio.engine,voices,selected.asset);
            }
            break;
        case T::PlayMovie:
            movie_from_scene=false;
            if(!movie.open(data,selected.asset,audio_ready?&audio.engine:nullptr,&err))notify("Movie: "+err);
            break;
        default:break;
        }
        profile_dirty=true;apply_settings();flush_profile();update_title();
    };
    auto menu_page_changed = [&](dc4ui::SystemMenuPage before) {
        if(menu_open&&before!=system_menu.page()){
            if(system_menu.page()==dc4ui::SystemMenuPage::Music){
                audio.engine.stop_bgm();
                music_running=false;
            }
            else if(system_menu.page()==dc4ui::SystemMenuPage::Title||system_menu.page()==dc4ui::SystemMenuPage::Extras){
                title_music();
                music_running=false;
            }
            play_sys_voice(system_menu.page_voice_event(before));
        }
    };
    auto save_action = [&](const dc4ui::SaveAction& selected) {
        switch (selected.type) {
        case dc4ui::SaveActionType::Back: play_sys_voice(11); close_slots(); break;
        case dc4ui::SaveActionType::Slot: select_slot(selected.index); break;
        case dc4ui::SaveActionType::Page:
        case dc4ui::SaveActionType::Mode:
            play_sys_voice(selected.index == 1 ? 13 : 12);
            status.clear(); update_title(); break;
        case dc4ui::SaveActionType::LatestLoad:
            if (!slots.latest_path.empty()) persist_state(true, -2);
            break;
        case dc4ui::SaveActionType::AutoLoad: persist_state(true, -3); break;
        case dc4ui::SaveActionType::QuickLoad: persist_state(true, -1); break;
        case dc4ui::SaveActionType::QuickSave: persist_state(false, -1, save_screen.selected_icon()); break;
        case dc4ui::SaveActionType::Config:open_system(dc4ui::SystemMenuPage::Config);break;
        case dc4ui::SaveActionType::Title:
            if (scripted_dcpc) return_title();
            else open_system(dc4ui::SystemMenuPage::Title);
            break;
        case dc4ui::SaveActionType::Quit:run_loop=false;break;
        default: break;
        }
    };
    auto action = [&](const std::string& tag) {
        if (!scene) return;
        if (scene->handle_dacapo_action(tag) || scene->handle_dalsegno_action(tag)) return;
        if (!tag.empty() && tag[0] != ':') {
            const std::string target = tag;
            const auto lower_script = dc4::save_lower(scene->script_name());
            if (scripted_dcpc && (lower_script == "main.mes" || lower_script == "sinariomenu.mes")) {
                if (target == "load") { open_slots(true, true); return; }
                if (target == "exit" || target == "endgame") { prompt_quit(); return; }
            }
            if (target == scene->dalsegno_back_action() && scene->resume_dalsegno_config()) { reset_line(); return; }
            if (scene->has_label(target)) {
                if (scene->jump_to_label(target)) advance_script();
            } else if (scene->load_script(script_path(data, target))) advance_script();
            else notify(scene->last_error());
            return;
        }
        if (tag == ":voice" || tag == ":torisetu" || tag == ":t") {
            if (!scene->replay_voice()) notify("No voice on this line");
        } else if (tag == ":auto") {
            auto_mode = !scene->waiting_for_choice() && !auto_mode; skip_mode = false; status.clear();
        } else if (tag == ":rapid" || tag == ":skip") {
            skip_mode = !scene->waiting_for_choice() && !skip_mode; auto_mode = false; status.clear();
        }
        else if (tag == ":backlog" || tag==":aalog") toggle_backlog();
        else if (tag == ":up" || tag == ":down") browse_dialogue(tag == ":up" ? -1 : 1);
        else if (tag == ":sidebar") {
            auto_mode = skip_mode = false;
            scene->set_sidebar_visible(!scene->sidebar_visible());
        }
        else if (tag == ":sidebarclose") scene->set_sidebar_visible(false);
        else if (tag == ":sidebarwin" || tag == ":full") {
            scene->set_sidebar_visible(false, false); auto_mode = skip_mode = false;
            const bool full = (SDL_GetWindowFlags(window.get()) & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0;
            if (SDL_SetWindowFullscreen(window.get(), full ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP) < 0) notify(SDL_GetError());
        }
        else if (tag == ":n") {
            scene->toggle_taskbar();
        } else if (tag == ":off" || tag == ":close" || tag == ":clear" || tag == ":change") {
            scene->set_message_visible(!scene->message_visible()); auto_mode = skip_mode = false;
        } else if (tag == ":qs" || tag==":aaqsave" || tag==":qsave") prompt_quick(false);
        else if (tag == ":ql" || tag==":aaqload") prompt_quick(true);
        else if (tag == ":ds" || tag == ":aasave" || tag == ":dl" || tag == ":aaload") {
            const bool load = tag == ":dl" || tag == ":aaload";
            if (!scripted_dcpc) scene->set_sidebar_visible(false);
            if (system_menu.is_dc2dm()) play_sys_voice(load ? 13 : 12);
            open_slots(load);
        }
        else if (tag == ":aawin_size" && scripted_dalsegno) {
            const bool full = (SDL_GetWindowFlags(window.get()) & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0;
            SDL_SetWindowFullscreen(window.get(), full ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
        }
        else if (tag == ":option" || tag==":aaconfig" || tag==":aawin_size" || tag==":menu") {
            scene->set_sidebar_visible(false, false);
            if (scripted_dcpc) {
                auto_mode = skip_mode = false;
                if (scene->open_dcpc_config()) advance_script();
                else notify(scene->last_error());
            } else if (scripted_dalsegno) { scene->open_dalsegno_config(); reset_line(); }
            else open_system(dc4ui::SystemMenuPage::Config);
        }
        else if (tag == ":aatitle") {
            if (!scripted_dcpc && scene->save_format_version() != 0x9D72) scene->set_sidebar_visible(false);
            prompt_title();
        }
        else if(tag==":aaskip"){skip_mode=!skip_mode;auto_mode=false;}
        update_title();
    };
    auto draw = [&]() {
        Uint32 tick = SDL_GetTicks();
        if (menu_transition.active()) {
            const Uint32 elapsed = tick - animation_tick;
            animation_tick = tick;
            if (SDL_GetWindowFlags(window.get()) & SDL_WINDOW_INPUT_FOCUS) {
                line_start += elapsed;
                if (!menu_commit_due) {
                    menu_commit_due = menu_transition.update(elapsed);
                } else if (scripted_dcpc) {
                    menu_commit_due = false;
                    menu_transition.finish();
                } else {
                    menu_commit_due = false;
                    audio.engine.stop_all();
                    if (system_menu.is_dc2ty()) { movie.close(); movie_from_scene = false; scene->finish_movie(); }
                    open_system(dc4ui::SystemMenuPage::Title);
                    if (system_menu.is_dc2ty()) menu_transition.finish();
                    else {
                        std::vector<uint8_t> incoming;
                        system_menu.draw(-1,-1,false,font,&incoming);
                        menu_transition.reveal(std::move(incoming));
                    }
                    tick = animation_tick = SDL_GetTicks();
                }
            }
            std::vector<uint8_t> pixels;
            if (menu_transition.draw(&pixels)) {
                SDL_SetRenderDrawColor(ren,0,0,0,255);
                return SDL_RenderClear(ren) == 0 &&
                    SDL_UpdateTexture(frame_texture.get(),nullptr,pixels.data(),dc4scene::kScreenW*4) == 0 &&
                    SDL_RenderCopy(ren,frame_texture.get(),nullptr,nullptr) == 0;
            }
        }
        if (scene && !quit_after_voice && !menu_open && !movie.active() && !scene->pending_movie().empty()) {
            movie_from_scene = true;
            if (!movie.open(data, scene->pending_movie(), movie_audio_engine(scene->pending_movie()), &err)) {
                notify("Movie: " + err); scene->finish_movie();
            }
        }
        if (scene && o.shot.empty()) {
            if (!quit_after_voice && !menu_open && !global_confirm.active() && !movie.active() && !backlog.open && !slots.open && (SDL_GetWindowFlags(window.get()) & SDL_WINDOW_INPUT_FOCUS))
                scene->update(tick - animation_tick);
        }
        if(movie.active() && o.shot.empty()){
            movie.update(tick-animation_tick);
            if(movie.finished()) {
                finish_movie();
                animation_tick=tick;
            }
        }
        if (menu_open && o.shot.empty() && !movie.active() && !global_confirm.active() &&
            (SDL_GetWindowFlags(window.get()) & SDL_WINDOW_INPUT_FOCUS))
            system_menu.update(tick-animation_tick);
        if (startup_title_voice_pending && system_menu.title_voice_ready()) {
            startup_title_voice_pending = false;
            play_sys_voice(1);
        }
        animation_tick=tick;
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        if (SDL_RenderClear(ren) < 0) return false;
        const dc4scene::Image* dcpc_cg = scene && !menu_open && !movie.active() && !global_confirm.active() &&
            !backlog.open && !slots.open ? scene->dcpc_gallery_image() : nullptr;
        if (dcpc_cg) {
            if (!gallery_texture || gallery_width != dcpc_cg->w || gallery_height != dcpc_cg->h) {
                gallery_width = dcpc_cg->w;
                gallery_height = dcpc_cg->h;
                gallery_texture.reset(SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32,
                    SDL_TEXTUREACCESS_STREAMING, gallery_width, gallery_height));
                if (!gallery_texture) return false;
                SDL_SetTextureBlendMode(gallery_texture.get(), SDL_BLENDMODE_NONE);
                dcpc_gallery_revision = 0;
            }
            const auto revision = scene->dcpc_gallery_revision();
            if (revision != dcpc_gallery_revision) {
                if (SDL_UpdateTexture(gallery_texture.get(), nullptr, dcpc_cg->rgba.data(), gallery_width * 4) < 0)
                    return false;
                dcpc_gallery_revision = revision;
            }
            const SDL_Rect dest{dc4scene::kDcpcViewportLeft, 0, dc4scene::kDcpcViewportW, dc4scene::kScreenH};
            return SDL_RenderCopy(ren, gallery_texture.get(), nullptr, &dest) == 0;
        }
        dcpc_gallery_revision = 0;
        if(menu_open || movie.active()) {
            std::vector<uint8_t> pixels;
            SDL_Texture* output_texture=frame_texture.get();
            int output_width=dc4scene::kScreenW, output_height=dc4scene::kScreenH;
            bool gallery_drawn=false;
            if (!movie.active() && !global_confirm.active() && (system_menu.is_dc2pc() || system_menu.is_dc2ty()) &&
                system_menu.gallery_preview_active()) {
                int physical_width=0, physical_height=0;
                if (SDL_GetRendererOutputSize(ren,&physical_width,&physical_height)==0 &&
                    physical_width>0 && physical_height>0) {
                    const int units=std::clamp(int(std::ceil(std::min(physical_width/16.0,physical_height/9.0))),1,240);
                    const int width=units*16, height=units*9;
                    if (!gallery_texture || gallery_width!=width || gallery_height!=height) {
                        gallery_texture.reset(SDL_CreateTexture(ren,SDL_PIXELFORMAT_RGBA32,
                            SDL_TEXTUREACCESS_STREAMING,width,height));
                        gallery_width=width; gallery_height=height;
                        if (gallery_texture) SDL_SetTextureBlendMode(gallery_texture.get(),SDL_BLENDMODE_NONE);
                    }
                    if (gallery_texture && system_menu.draw_gallery(width,height,&pixels)) {
                        gallery_drawn=true;
                        output_texture=gallery_texture.get(); output_width=width; output_height=height;
                    }
                }
            }
            if (!gallery_drawn) {
                if(movie.active())movie.draw_rgba(&pixels,dc4scene::kScreenW,dc4scene::kScreenH);
                else system_menu.draw(mx,my,mouse_down,font,&pixels);
            }
            if(pixels.size()!=size_t(output_width)*output_height*4)return false;
            if (global_confirm.active()) {
                global_confirm.draw(mx, my, mouse_down, font, &pixels);
            }
            if(SDL_UpdateTexture(output_texture,nullptr,pixels.data(),output_width*4)<0)return false;
            if(SDL_RenderCopy(ren,output_texture,nullptr,nullptr)<0)return false;
        } else if (scene) {
            int reveal = o.shot.empty() ? -1 : o.reveal;
            if (o.shot.empty() && !line_done) {
                const int speed=std::clamp(system_menu.config().text_speed,0,11);
                const int ms_per_character[] = {120,100,80,65,50,40,30,24,18,12,6,0};
                reveal = speed==11 ? -1 : int((SDL_GetTicks() - line_start)/ms_per_character[speed]);
                if(speed==11){line_done=true;line_finished=SDL_GetTicks();}
                if (reveal >= int(scene->visible_text_length())) {
                    reveal = -1; line_done = true; line_finished = SDL_GetTicks();
                }
            }
            scene->set_pointer(mx, my, mouse_down);
            if(system_menu.config().effects==0)scene->finish_animations();
            const bool fully_revealed = reveal < 0 || reveal >= int(scene->visible_text_length());
            scene->set_wait_marker(fully_revealed && !scene->waiting_for_choice());
            scene->set_wait_frame(o.shot.empty() ? int(SDL_GetTicks() / 120) : o.wait_frame);
            const bool message_visible = scene->message_visible();
            if (backlog.open || slots.open) scene->set_message_visible(false);
            scene->draw(reveal);
            scene->set_message_visible(message_visible);
            const std::vector<uint8_t>* pixels = &scene->frame();
            std::vector<uint8_t> overlay;
            if (backlog.open) { overlay = *pixels; log_screen.draw(backlog.rows, backlog.scroll, thumbnails_on, mx, my, font, &overlay); pixels = &overlay; }
            else if (slots.open) {
                overlay = *pixels;
                save_screen.draw(slots.entries, mx, my, mouse_down, font, &overlay);
                pixels = &overlay;
            }
            if (global_confirm.active()) {
                overlay = *pixels;
                global_confirm.draw(mx, my, mouse_down, font, &overlay);
                pixels = &overlay;
            }
            if (SDL_UpdateTexture(frame_texture.get(), nullptr, pixels->data(), dc4scene::kScreenW * 4) < 0) return false;
            if (SDL_RenderCopy(ren, frame_texture.get(), nullptr, nullptr) < 0) return false;
        }
        return true;
    };

    if (o.confirm) {
        prompt_quit();
    }

    if (!o.shot.empty()) {
        if (scene && !scene->pending_movie().empty() && !movie.active()) {
            movie_from_scene = true;
            movie.open(data, scene->pending_movie(), movie_audio_engine(scene->pending_movie()), &err);
        }
        if (movie.active()) {
            const uint32_t target_ms = o.effect_ms >= 0 ? uint32_t(o.effect_ms) :
                                       (o.wait_frame > 0 ? uint32_t(o.wait_frame * 33) : 1500);
            for (uint32_t ms = 0; ms < target_ms && movie.active(); ms += 33) {
                movie.update(33);
            }
        }
        if (o.panel == "backlog") backlog.open = true;
        else if (o.panel == "save" || o.panel == "load") {
            open_slots(o.panel == "load");
            if (!slots.open) return 1;
            if (o.save_page) save_screen.set_page(o.save_page - 1);
            if (o.down) save_screen.pointer_down(mx, my);
        }
        if (menu_open && o.effect_ms >= 0) system_menu.update(uint32_t(o.effect_ms));
        if (o.strict_opcodes && scene && !scene->last_error().empty()) {
            fprintf(stderr, "%s\n", scene->last_error().c_str()); return 1;
        }
        if (!draw()) { fprintf(stderr, "Render failed: %s\n", SDL_GetError()); return 1; }
        // The software target owns the pixels; Present only flushes SDL's queue.
        SDL_RenderPresent(ren);
        if (SDL_SaveBMP(offscreen.get(), o.shot.c_str()) < 0) {
            fprintf(stderr, "Cannot save screenshot %s: %s\n", o.shot.c_str(), SDL_GetError()); return 1;
        }
        if (o.hover_x >= 0) {
            if (slots.open) {
                const auto hit = save_screen.hit_test(mx, my);
                if (hit.type == dc4ui::SaveActionType::Slot)
                    printf("Pointer (%d,%d): slot %d\n", mx, my, hit.index + 1);
                else printf("Pointer (%d,%d): save/load control %d\n", mx, my, int(hit.type));
            }
            else if(menu_open) {
                for(const auto& control:system_menu.controls())if(mx>=control.x&&mx<control.x+control.w&&my>=control.y&&my<control.y+control.h)
                    printf("Pointer (%d,%d): %s%s\n",mx,my,control.tag.c_str(),control.enabled?"":" (disabled)");
            } else {
                const std::string* tag = scene ? scene->hit_test(mx, my) : ui.hit_test(mx, my);
                printf("Pointer (%d,%d): %s\n", mx, my, tag ? tag->c_str() : "(no button)");
            }
        }
        if (scene && (o.debug || std::getenv("DC4_DEBUG"))) scene->dump_sprites();
        printf("Screenshot saved: %s (%dx%d)\n", o.shot.c_str(), o.width, o.height);
        return 0;
    }
    printf("%s\n", kHelp);
    update_title();
    std::string pressed_action;
    bool pressed_widget = false;
    while (run_loop) {
        const Uint32 frame_start = SDL_GetTicks();
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (menu_transition.active() || quit_after_voice) {
                if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
                    audio.engine.set_device_paused(true);
                if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
                    audio.engine.set_device_paused(false); animation_tick = SDL_GetTicks();
                }
                continue;
            }
            if (global_confirm.active()) {
                if (event.type == SDL_MOUSEMOTION) {
                    mx = event.motion.x; my = event.motion.y;
                } else if (event.type == SDL_MOUSEBUTTONDOWN) {
                    mx=event.button.x;my=event.button.y;
                    if (event.button.button == SDL_BUTTON_LEFT) {
                        mouse_down = true;
                        global_confirm.pointer_down(mx, my);
                    } else if (event.button.button == SDL_BUTTON_RIGHT) {
                        finish_confirm(false);
                    }
                } else if (event.type == SDL_MOUSEBUTTONUP) {
                    mx=event.button.x;my=event.button.y;
                    if (event.button.button == SDL_BUTTON_LEFT) {
                        mouse_down = false;
                        const auto res = global_confirm.pointer_up(mx, my);
                        if(res!=dc4ui::ConfirmResult::None)finish_confirm(res==dc4ui::ConfirmResult::Yes);
                    }
                } else if (event.type == SDL_KEYDOWN && !event.key.repeat) {
                    const auto sym = event.key.keysym.sym;
                    if (sym == SDLK_ESCAPE || sym == SDLK_n) {
                        finish_confirm(false);
                    } else if (sym == SDLK_y || sym == SDLK_RETURN) {
                        finish_confirm(true);
                    }
                }
                if(event.type==SDL_WINDOWEVENT&&event.window.event==SDL_WINDOWEVENT_FOCUS_LOST){
                    global_confirm.cancel_pointer();mouse_down=false;audio.engine.set_device_paused(true);movie.set_paused(true);
                }
                if(event.type==SDL_WINDOWEVENT&&event.window.event==SDL_WINDOWEVENT_FOCUS_GAINED){
                    audio.engine.set_device_paused(false);movie.set_paused(false);animation_tick=SDL_GetTicks();
                }
                continue;
            }
            if((menu_open&&system_menu.confirming())||(slots.open&&save_screen.confirming())) {
                const bool in_menu=menu_open&&system_menu.confirming();
                auto answer=[&](bool yes){if(in_menu)menu_action(system_menu.answer_confirmation(yes));else save_action(save_screen.answer_confirmation(yes));mouse_down=false;};
                if(event.type==SDL_MOUSEMOTION){mx=event.motion.x;my=event.motion.y;}
                else if(event.type==SDL_MOUSEBUTTONDOWN||event.type==SDL_MOUSEBUTTONUP){
                    mx=event.button.x;my=event.button.y;
                    if(event.button.button==SDL_BUTTON_RIGHT&&event.type==SDL_MOUSEBUTTONDOWN)answer(false);
                    else if(event.button.button==SDL_BUTTON_LEFT){
                        mouse_down=event.type==SDL_MOUSEBUTTONDOWN;
                        if(mouse_down){if(in_menu)system_menu.pointer_down(mx,my);else save_screen.pointer_down(mx,my);}
                        else {if(in_menu)menu_action(system_menu.pointer_up(mx,my));else save_action(save_screen.pointer_up(mx,my));}
                    }
                }else if(event.type==SDL_KEYDOWN&&!event.key.repeat){
                    auto key=event.key.keysym.sym;
                    if(key==SDLK_ESCAPE||key==SDLK_n)answer(false);
                    else if(key==SDLK_RETURN||key==SDLK_y)answer(true);
                }else if(event.type==SDL_QUIT){answer(false);prompt_quit();}
                else if(event.type==SDL_WINDOWEVENT){
                    if(event.window.event==SDL_WINDOWEVENT_FOCUS_LOST){system_menu.cancel_pointer();save_screen.cancel_pointer();mouse_down=false;audio.engine.set_device_paused(true);movie.set_paused(true);}
                    if(event.window.event==SDL_WINDOWEVENT_FOCUS_GAINED){audio.engine.set_device_paused(false);movie.set_paused(false);animation_tick=SDL_GetTicks();}
                }
                continue;
            }
            if (event.type == SDL_QUIT) { prompt_quit(); continue; }
            if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                mouse_down = false; pressed_action.clear(); pressed_widget = false;
                if (scene) scene->handle_slider_touch(3, -1, -1);
                if (scene && scene->minigame_active()) {
                    scene->minigame_pointer(3, -1, -1);
                    sync_progress(); flush_profile();
                }
                save_screen.cancel_pointer();
                system_menu.cancel_pointer();movie.set_paused(true);audio.engine.set_device_paused(true);
                auto_mode = skip_mode = false; update_title();
            }
            if(event.type==SDL_WINDOWEVENT && event.window.event==SDL_WINDOWEVENT_FOCUS_GAINED){movie.set_paused(false);audio.engine.set_device_paused(false);animation_tick=SDL_GetTicks();}
            if (event.type == SDL_MOUSEMOTION) {
                mx = event.motion.x; my = event.motion.y;
                if (scene && !menu_open && !slots.open && !backlog.open && !movie.active()) {
                    scene->set_pointer(mx, my, mouse_down);
                    scene->handle_slider_touch(2, mx, my);
                }
                if (thumb_drag && backlog.open)
                    backlog.scroll = log_screen.thumb_scroll(my, backlog.rows.size());
                if(menu_open && mouse_down) {
                    auto changed=system_menu.pointer_move(mx,my);
                    if(changed.type!=dc4ui::SystemMenuActionType::None)menu_action(changed);
                }
            }
            if(movie.active()) {
                if((event.type==SDL_MOUSEBUTTONUP && event.button.button==SDL_BUTTON_LEFT) ||
                    (event.type==SDL_KEYDOWN && !event.key.repeat && (event.key.keysym.sym==SDLK_ESCAPE || event.key.keysym.sym==SDLK_SPACE || event.key.keysym.sym==SDLK_RETURN)))finish_movie();
                continue;
            }
            if (scene && scene->minigame_active() && !menu_open) {
                using Key = dc4scene::Dc2dmMinigame::Key;
                if (event.type == SDL_MOUSEMOTION)
                    scene->minigame_pointer(2, event.motion.x, event.motion.y);
                if (event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP) {
                    if (event.button.button == SDL_BUTTON_LEFT)
                        scene->minigame_pointer(event.type == SDL_MOUSEBUTTONDOWN ? 0 : 1, event.button.x, event.button.y);
                    else if (event.button.button == SDL_BUTTON_RIGHT && event.type == SDL_MOUSEBUTTONDOWN) {
                        using Party = dc4scene::DcsvCircusPartyMinigame;
                        const auto* party = scene->dcsv_circus_party();
                        if (party && party->game() == Party::Game::JetCoaster && party->in_gameplay() && !party->paused())
                            scene->minigame_pointer(Party::kSecondaryDown, event.button.x, event.button.y);
                        else
                            scene->minigame_key(Key::Cancel);
                    }
                }
                if (event.type == SDL_KEYDOWN && !event.key.repeat) {
                    switch (event.key.keysym.sym) {
                    case SDLK_LEFT: scene->minigame_key(Key::Left); break;
                    case SDLK_RIGHT: scene->minigame_key(Key::Right); break;
                    case SDLK_UP: scene->minigame_key(Key::Up); break;
                    case SDLK_DOWN: scene->minigame_key(Key::Down); break;
                    case SDLK_TAB: scene->minigame_key((event.key.keysym.mod & KMOD_SHIFT) ? Key::Previous : Key::Next); break;
                    case SDLK_RETURN: case SDLK_SPACE: scene->minigame_key(Key::Accept); break;
                    case SDLK_ESCAPE: scene->minigame_key(Key::Cancel); break;
                    }
                }
                auto_mode = skip_mode = mouse_down = false;
                sync_progress();
                continue;
            }
            if (scene && scene->dcpc_gallery_active()) {
                if ((event.type == SDL_KEYDOWN && !event.key.repeat && event.key.keysym.sym == SDLK_ESCAPE) ||
                    (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_RIGHT)) {
                    mouse_down = false;
                    if (scene->handle_dc2pc_back()) advance_script();
                    continue;
                }
                if ((event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP) &&
                    event.button.button == SDL_BUTTON_LEFT) {
                    const int x = event.button.x, y = event.button.y;
                    const int left = dc4scene::kDcpcViewportLeft;
                    const bool inside = x >= left && x < left + dc4scene::kDcpcViewportW &&
                        y >= 0 && y < dc4scene::kScreenH;
                    const bool tapped = event.type == SDL_MOUSEBUTTONUP && mouse_down && inside;
                    mouse_down = event.type == SDL_MOUSEBUTTONDOWN && inside;
                    if (tapped) advance();
                    continue;
                }
                if (event.type != SDL_KEYDOWN) continue;
                const auto key = event.key.keysym.sym;
                if (key != SDLK_SPACE && key != SDLK_RETURN && key != SDLK_F1 && key != SDLK_F8 && key != SDLK_F11)
                    continue;
            }
            if (event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP) {
                // SDL_RenderSetLogicalSize translates event coordinates, including
                // high-DPI scale and letterboxing; do not scale these a second time.
                mx = event.button.x; my = event.button.y;
                if(menu_open) {
                    const auto before=system_menu.page();
                    if(event.button.button==SDL_BUTTON_RIGHT && event.type==SDL_MOUSEBUTTONDOWN)menu_action(system_menu.back());
                    else if(event.button.button==SDL_BUTTON_LEFT) {
                        if(event.type==SDL_MOUSEBUTTONDOWN){mouse_down=true;system_menu.pointer_down(mx,my);}
                        else {mouse_down=false;menu_action(system_menu.pointer_up(mx,my));}
                    }
                    menu_page_changed(before);
                    continue;
                }
                if (slots.open) {
                    if (event.button.button == SDL_BUTTON_RIGHT && event.type == SDL_MOUSEBUTTONDOWN) {
                        close_slots();
                    } else if (event.button.button == SDL_BUTTON_LEFT) {
                        if (event.type == SDL_MOUSEBUTTONDOWN) {
                            mouse_down = true;
                            save_screen.pointer_down(mx, my);
                        } else {
                            mouse_down = false;
                            save_action(save_screen.pointer_up(mx, my));
                        }
                    }
                    continue;
                }
                if (backlog.open) {
                    if (event.button.button == SDL_BUTTON_RIGHT && event.type == SDL_MOUSEBUTTONDOWN) {
                        toggle_backlog();
                    } else if (event.button.button == SDL_BUTTON_LEFT) {
                        if (event.type == SDL_MOUSEBUTTONDOWN) {
                            mouse_down = true;
                            thumb_drag = log_screen.thumb_hit(mx, my, backlog.scroll, backlog.rows.size());
                        } else {
                            mouse_down = false;
                            if (thumb_drag) thumb_drag = false;
                            else if (log_screen.back_hit(mx, my)) toggle_backlog();
                            else if (log_screen.checkbox_hit(mx, my)) thumbnails_on = !thumbnails_on;
                            else if (const int direction = log_screen.scroll_button(mx, my, backlog.scroll, backlog.rows.size())) backlog.move(direction);
                            else {
                                const int jump = log_screen.jump_hit(mx, my, backlog.scroll, backlog.rows.size());
                                if (jump >= 0) {
                                    prompt(dc4ui::ConfirmKind::SceneJump,[&,jump]{jump_to_row(jump);});
                                    if (global_confirm.active() && thumbnails_on &&
                                        size_t(jump) < backlog.rows.size() && !backlog.rows[size_t(jump)].thumb.empty()) {
                                        global_confirm.set_preview(backlog.rows[size_t(jump)].thumb,
                                                                   dc4ui::LogRow::kThumbW, dc4ui::LogRow::kThumbH);
                                    }
                                }
                                else {
                                    const int voice = log_screen.voice_hit(mx, my, backlog.scroll, backlog.rows.size());
                                    if (voice >= 0) play_row_voice(backlog.rows[size_t(voice)]);
                                }
                            }
                        }
                    }
                    continue;
                }
                if (event.button.button == SDL_BUTTON_RIGHT && event.type == SDL_MOUSEBUTTONDOWN) {
                    if (scene) {
                        if (scene->handle_dc2pc_back()) { advance_script(); continue; }
                        const auto back = scene->dalsegno_back_action();
                        if (!back.empty()) { action(back); continue; }
                        const auto version = scene->save_format_version();
                        const bool classic_choice = scene->waiting_for_choice() &&
                            (scripted_dcpc || dc4::is_classic_dc2_version(version));
                        if (scene->sidebar_visible()) scene->set_sidebar_visible(false);
                        else if (version == 0x9D72 || scripted_dalsegno || classic_choice)
                            scene->set_sidebar_visible(true);
                        else scene->set_message_visible(!scene->message_visible());
                        auto_mode = skip_mode = false; update_title();
                    }
                }
                if (event.button.button != SDL_BUTTON_LEFT) continue;
                if (scene) {
                    const int touch = event.type == SDL_MOUSEBUTTONDOWN ? 0 : 1;
                    scene->set_pointer(mx, my, touch == 0);
                    std::string release;
                    if (scene->handle_slider_touch(touch, mx, my, &release)) {
                        mouse_down = touch == 0;
                        pressed_action.clear(); pressed_widget = false;
                        if (!release.empty()) action(release);
                        continue;
                    }
                }
                const std::string* tag = scene ?
                    (scene->message_visible() || scene->sidebar_visible() ? scene->hit_test(mx, my) : nullptr) : ui.hit_test(mx, my);
                bool over_widget = tag != nullptr;
                if (scene && scene->message_visible() && !scripted_dcpc)
                    for (const auto& button : scene->buttons())
                        if (mx >= button.x && mx < button.x + button.w && my >= button.y && my < button.y + button.h)
                            over_widget = true;
                if (event.type == SDL_MOUSEBUTTONDOWN) {
                    mouse_down = true; pressed_action = tag ? *tag : ""; pressed_widget = over_widget;
                    continue;
                }
                const bool was_down = mouse_down;
                mouse_down = false;
                if (!was_down) continue;
                if (tag && *tag == pressed_action) {
                    if (scene) scene->play_dcpc_button_voice(mx, my);
                    action(*tag);
                }
                else if (pressed_widget || over_widget) {
                    if (pressed_widget && over_widget && !tag) notify("This menu item is not available yet");
                } else if (mx >= 0 && mx < dc4scene::kScreenW && my >= 0 && my < dc4scene::kScreenH) {
                    auto_mode = skip_mode = false;
                    if (scene && scene->sidebar_visible()) scene->set_sidebar_visible(false);
                    else if (scene && scene->waiting_for_choice()) {
                        const int choice = scene->choice_at(mx, my);
                        if (choice >= 0) select_choice(size_t(choice));
                    } else if (!scene || !dc4::is_dalsegno_base_version(scene->save_format_version()) ||
                               !scene->current_line().empty() || scene->buttons().empty()) advance();
                    update_title();
                }
                pressed_action.clear(); pressed_widget = false;
            }
            if (event.type == SDL_MOUSEWHEEL) {
                int delta = event.wheel.y;
                if (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) delta = -delta;
                if(menu_open){system_menu.scroll(-delta);continue;}
                if (slots.open) continue;
                if (scripted_dcpc && delta < 0) action(":down");
                else if (!backlog.open && delta > 0) toggle_backlog();
                else if (backlog.open) backlog.move(-delta);
            }
            if (event.type != SDL_KEYDOWN) continue;
            const auto key = event.key.keysym.sym;
            if(!event.key.repeat && (key==SDLK_F11 || (key==SDLK_RETURN && (event.key.keysym.mod&KMOD_ALT)))) {
                system_menu.set_variable(99,1,!system_menu.config().fullscreen);profile_dirty=true;apply_settings();flush_profile();continue;
            }
            if(menu_open) {
                if(event.key.repeat)continue;
                const auto before=system_menu.page();
                if(key==SDLK_ESCAPE) {
                    if (system_menu.page() == dc4ui::SystemMenuPage::Title &&
                        !system_menu.story_picker_active() && !system_menu.title_intro_active()) prompt_quit();
                    else menu_action(system_menu.back());
                }
                else if(key==SDLK_LEFT || key==SDLK_PAGEUP || (key==SDLK_UP && system_menu.story_picker_active()))system_menu.scroll(-1);
                else if(key==SDLK_RIGHT || key==SDLK_PAGEDOWN || (key==SDLK_DOWN && system_menu.story_picker_active()))system_menu.scroll(1);
                else if(key==SDLK_SPACE || key==SDLK_RETURN) {
                    if(system_menu.story_picker_active())menu_action(system_menu.activate("#ty:story:accept"));
                    else if(system_menu.page()==dc4ui::SystemMenuPage::Title)menu_action(system_menu.activate(system_menu.is_dc2ty()?"start":"prologue"));
                    else {system_menu.pointer_down(mx,my);menu_action(system_menu.pointer_up(mx,my));}
                } else if(key>=SDLK_1&&key<=SDLK_7 && system_menu.page()==dc4ui::SystemMenuPage::Config)system_menu.set_config_page(int(key-SDLK_1));
                else if(key==SDLK_F1)SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION,"dc4engine controls",kHelp,window.get());
                else if(key==SDLK_F8)prompt_quit();
                menu_page_changed(before);
                continue;
            }
            if ((key == SDLK_F5 || key == SDLK_F9) && !event.key.repeat) {
                prompt_quick(key == SDLK_F9); continue;
            }
            if (slots.open) {
                if (event.key.repeat) continue;
                save_screen.cancel_pointer();
                mouse_down = false;
                if (key == SDLK_ESCAPE) {
                    if (save_screen.choosing_icon()) save_screen.cancel_confirm();
                    else close_slots();
                }
                else if (key >= SDLK_1 && key <= SDLK_9)
                    save_action(save_screen.activate(save_screen.visible_slot_action(int(key - SDLK_1))));
                else if (key == SDLK_0) save_action(save_screen.activate(save_screen.visible_slot_action(9)));
                else if (key == SDLK_LEFT || key == SDLK_PAGEUP || key == SDLK_RIGHT || key == SDLK_PAGEDOWN) {
                    save_screen.change_page(key == SDLK_LEFT || key == SDLK_PAGEUP ? -1 : 1);
                    status.clear(); update_title();
                } else if (key == SDLK_TAB) {
                    save_screen.set_mode(save_screen.mode() == dc4ui::SaveMode::Save ? dc4ui::SaveMode::Load : dc4ui::SaveMode::Save);
                    status.clear(); update_title();
                }
                continue;
            }
            if (backlog.open) {
                if (key == SDLK_UP || key == SDLK_PAGEUP) backlog.move(key == SDLK_UP ? -1 : -backlog.visible_rows);
                else if (key == SDLK_DOWN || key == SDLK_PAGEDOWN) backlog.move(key == SDLK_DOWN ? 1 : backlog.visible_rows);
                else if (key == SDLK_ESCAPE || key == SDLK_b || key == SDLK_SPACE || key == SDLK_RETURN) toggle_backlog();
                continue;
            }
            if (event.key.repeat) continue;
            if (scene && dc4::is_dalsegno_base_version(scene->save_format_version())) {
                const auto back = scene->dalsegno_back_action();
                if (key == SDLK_ESCAPE && !back.empty()) { action(back); continue; }
                using UiKey = dc4scene::SceneRunner::UiKey;
                std::string selected;
                if ((key == SDLK_TAB && scene->handle_dalsegno_key(
                         event.key.keysym.mod & KMOD_SHIFT ? UiKey::Previous : UiKey::Next, &selected)) ||
                    ((key == SDLK_RETURN || key == SDLK_SPACE) && scene->handle_dalsegno_key(UiKey::Activate, &selected)) ||
                    (key == SDLK_LEFT && scene->handle_dalsegno_key(UiKey::Decrease, &selected)) ||
                    (key == SDLK_RIGHT && scene->handle_dalsegno_key(UiKey::Increase, &selected))) {
                    if (!selected.empty()) action(selected);
                    continue;
                }
            }
            if (key == SDLK_F11 || (key == SDLK_RETURN && (event.key.keysym.mod & KMOD_ALT))) {
                const bool full = (SDL_GetWindowFlags(window.get()) & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0;
                if (SDL_SetWindowFullscreen(window.get(), full ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP) < 0) notify(SDL_GetError());
            } else if (key == SDLK_ESCAPE) {
                if (scene && scene->sidebar_visible()) scene->set_sidebar_visible(false);
                else if (scene && scene->handle_dc2pc_back()) advance_script();
                else if (scene && scene->reviewing_dialogue()) scene->return_to_dialogue();
                else if (auto_mode || skip_mode) { auto_mode = skip_mode = false; update_title(); }
                else prompt_quit();
            } else if (key == SDLK_F8) prompt_quit();
            else if (key == SDLK_F1) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "dc4engine controls", kHelp, window.get());
            else if (key == SDLK_b) toggle_backlog();
            else if (key == SDLK_UP) action(":up");
            else if (key == SDLK_DOWN) action(":down");
            else if (key == SDLK_TAB) action(":sidebar");
            else if (scene && scene->waiting_for_choice() && key >= SDLK_1 && key <= SDLK_9) select_choice(size_t(key - SDLK_1));
            else if (key == SDLK_SPACE || key == SDLK_RETURN) { auto_mode = skip_mode = false; advance(); update_title(); }
            else if (key == SDLK_a) action(":auto");
            else if (key == SDLK_s) action(":rapid");
            else if (key == SDLK_v) action(":voice");
            else if (key == SDLK_h) action(":off");
        }
        if (!run_loop) break;
        // Refresh the pointer after a resize, when no motion event is required.
        int wx = 0, wy = 0;
        SDL_GetMouseState(&wx, &wy);
        float lx = 0, ly = 0;
        SDL_RenderWindowToLogical(ren, wx, wy, &lx, &ly);
        mx = int(lx); my = int(ly);
        if (!(SDL_GetWindowFlags(window.get()) & SDL_WINDOW_MOUSE_FOCUS)) mx = my = -1;
        if(quit_after_voice && !audio.engine.channel_playing(8)) run_loop = false;
        if(scene && !menu_transition.active() && !quit_after_voice && !global_confirm.active() && !menu_open && !backlog.open && !slots.open && !movie.active()) {
            if(!scene->pending_movie().empty()){
                movie_from_scene=true;
                if(!movie.open(data,scene->pending_movie(),movie_audio_engine(scene->pending_movie()),&err)){notify("Movie: "+err);scene->finish_movie();advance_script();}
            } else if(scene->script_ready())advance_script();
        }
        if(menu_open && system_menu.page()==dc4ui::SystemMenuPage::Music && !movie.active()) {
            system_menu.set_music_position(int(audio.engine.channel_fraction(0)*100));
            if(music_running&&!audio.engine.channel_playing(0)){music_running=false;menu_action(system_menu.music_finished());}
        }
        bool pending_skip = false;
        if (scene && !scene->dcpc_gallery_active() && !menu_transition.active() && !quit_after_voice && !global_confirm.active() && !menu_open && !movie.active() && !backlog.open && !slots.open && !scene->sidebar_visible() && !scene->reviewing_dialogue() && scene->message_visible() && !scene->waiting_for_choice() && !scene->waiting_for_time() && !scene->scene_ended()) {
            const Uint32 now = SDL_GetTicks();
            const bool focused = (SDL_GetWindowFlags(window.get()) & SDL_WINDOW_INPUT_FOCUS) != 0;
            const bool skip = focused && (skip_mode || (SDL_GetModState() & KMOD_CTRL));
            const auto cfg=system_menu.config();
            const bool is_ds_or_dc3 = dc4::is_dalsegno_version(scene->save_format_version()) ||
                                      dc4::is_dc3_version(scene->save_format_version());
            const bool skip_unread = is_ds_or_dc3 ? scene->dalsegno_playback().skip_unread : cfg.skip_unread;
            const bool replay = !scene->save_load_allowed();
            if (skip && !scripted_dcpc && !skip_unread && !replay && !current_line_read) {
                skip_mode = false;
            } else if (skip) {
                pending_skip = true;
                if (!line_done) {
                    line_done = true;
                    line_finished = now;
                }
            }
            const Uint32 auto_delay=Uint32(std::max(0,21-cfg.auto_wait)*100 + scene->visible_text_length()*std::max(0,12-cfg.auto_speed)*8);
            if (auto_mode && focused && line_done && now - line_finished >= auto_delay && (!cfg.wait_for_voice || !scene->voice_playing()) && !scene->animating()) advance();
        }
        if (o.strict_opcodes && scene && !scene->last_error().empty()) {
            fprintf(stderr, "%s\n", scene->last_error().c_str()); return 1;
        }
        if (!draw()) { fprintf(stderr, "Render failed: %s\n", SDL_GetError()); return 1; }
        SDL_RenderPresent(ren);
        const Uint32 presented_at = SDL_GetTicks();
        if (scene) scene->set_playback_modes(auto_mode, skip_mode);
        const Uint32 skip_interval = scene && !dc4::is_dalsegno_version(scene->save_format_version()) &&
            !dc4::is_dc3_version(scene->save_format_version()) && system_menu.config().skip_fast ? 30 : 100;
        if (pending_skip && presented_at - last_skip >= skip_interval) advance_skip(presented_at);
        const Uint32 elapsed = SDL_GetTicks() - frame_start;
        if (elapsed < 16) SDL_Delay(16 - elapsed);
    }
    mark_read();flush_profile();movie.close();
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    Options options;
    std::string error;
    if (!parse_options(argc, argv, &options, &error)) {
        fprintf(stderr, "%s\n", error.c_str()); usage(); return 2;
    }
    if (options.help) { usage(); return 0; }
#ifdef _WIN32
    if (!options.shot.empty() || options.test_audio)
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
#endif
    if (options.debug || std::getenv("DC4_DEBUG")) std::setvbuf(stdout, nullptr, _IONBF, 0);
    try { return run(options); }
    catch (const std::exception& e) { fprintf(stderr, "dc4engine: %s\n", e.what()); return 1; }
}
