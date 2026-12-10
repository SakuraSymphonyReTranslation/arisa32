#include "arisa32/resource.h"
#include "arisa32/movie.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;
namespace {
int failures = 0;
void check(bool value, const char* expression, int line) {
    if (!value) { std::cerr << line << ": " << expression << '\n'; ++failures; }
}
#define CHECK(value) check(bool(value), #value, __LINE__)
void put(const fs::path& path, const std::string& contents) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary); out << contents;
    if (!out) throw std::runtime_error("cannot create resource fixture");
}
std::string get(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
void overlays(const fs::path& root) {
    const auto base = root / "Base", english = root / "English", indonesian = root / "Indonesian";
    put(base / "GRP/System/Window.CRX", "base-window");
    put(base / "MES/Opening.mes", "base-script");
    put(base / "MOVIE/Opening.MPG", "base-movie");
    put(base / "MOVIE/Ending.MPG", "base-ending");
    put(base / "GRP/BG/Fallback.CRX", "base-fallback");
    put(base / "MUSIC/Track.dat", "base-music");
    put(base / "saves/slot1.dc4sav", "base-save");
    put(english / "grp/system/window.crx", "english-window");
    put(english / "mes/opening.MES", "english-script");
    put(english / "Movie/OPENING.mpg", "english-movie");
    put(english / "Movie/ENDING.mpg", "english-ending");
    put(english / "MUSIC/Track.dat", "do-not-overlay-music");
    put(english / "saves/slot1.dc4sav", "do-not-overlay-save");
    put(indonesian / "MES/Opening.mes", "indonesian-script");
    put(root / "Base-extra/MES/Opening.mes", "outside-script");
    put(root / "save-files/slot1.dc4sav", "private-save");

    dc4::configure_resources(base.u8string(), english.u8string(), "UTF-8");
    CHECK(dc4::prefers_utf8_text());
    std::vector<uint8_t> bytes;
    CHECK(dc4::read_asset((base / "gRp/SYSTEM/WINDOW.crx").u8string(), &bytes));
    CHECK(std::string(bytes.begin(), bytes.end()) == "english-window");
    CHECK(!dc4::read_asset((base / "GRP/System/absent.crx").u8string(), &bytes));
    CHECK(bytes.empty());
    CHECK(get(dc4::resolve_asset((base / "gRp/SYSTEM/WINDOW.crx").u8string())) == "english-window");
    CHECK(get(dc4::resolve_asset((base / "mes/OPENING.MES").u8string())) == "english-script");
    // Opening movies retain the original audio; other movies use the overlay.
    CHECK(get(dc4::resolve_asset((base / "movie/opening.MPG").u8string())) == "base-movie");
    CHECK(get(dc4::resolve_asset((base / "movie/ending.MPG").u8string())) == "english-ending");
    CHECK(get(dc4::resolve_asset((base / "grp/bg/fallback.crx").u8string())) == "base-fallback");
    CHECK(get(dc4::resolve_asset((base / "music/track.DAT").u8string())) == "base-music");
    CHECK(get(dc4::resolve_asset((base / "saves/slot1.dc4sav").u8string())) == "base-save");
    CHECK(get(dc4::resolve_asset((root / "save-files/slot1.dc4sav").u8string())) == "private-save");
    CHECK(get(dc4::resolve_asset((root / "Base-extra/MES/Opening.mes").u8string())) == "outside-script");
    CHECK(dc4::asset_exists((base / "MES/opening.mes").u8string()));
    CHECK(!dc4::asset_exists((base / "MES/missing.mes").u8string()));
    CHECK(!dc4::asset_exists((base / "MES").u8string()));
    CHECK(dc4::resolve_asset("").empty());
    // Missing lookups are not cached: a subsequently imported resource appears.
    put(english / "MES/missing.mes", "new-script");
    CHECK(get(dc4::resolve_asset((base / "MES/missing.mes").u8string())) == "new-script");
    // Selecting a different language invalidates earlier cached paths.
    dc4::configure_resources(base.u8string(), indonesian.u8string(), "windows-31j");
    CHECK(!dc4::prefers_utf8_text());
    CHECK(get(dc4::resolve_asset((base / "mes/OPENING.MES").u8string())) == "indonesian-script");
    CHECK(get(dc4::resolve_asset((base / "GRP/System/Window.CRX").u8string())) == "base-window");
    dc4::configure_resources(base.u8string());
    CHECK(get(dc4::resolve_asset((base / "MES/Opening.mes").u8string())) == "base-script");
    // Prefix matching is insensitive to ASCII case, including base components.
    auto different_case = (base / "MES/Opening.mes").u8string();
    const auto at = different_case.find("Base");
    CHECK(at != std::string::npos);
    if (at != std::string::npos) different_case.replace(at, 4, "bASE");
    dc4::configure_resources(base.u8string(), english.u8string());
    CHECK(get(dc4::resolve_asset(different_case)) == "english-script");
    dc4::configure_resources({});
    CHECK(get(dc4::resolve_asset((base / "GRP/system/window.crx").u8string())) == "base-window");
}
void utf8() {
    std::u16string out = u"old";
    CHECK(dc4::decode_utf8(u8"English / Indonesia / 日本語 / 😀", &out));
    CHECK(out == u"English / Indonesia / 日本語 / \U0001F600");
    CHECK(dc4::decode_utf8("\xef\xbb\xbf" "ABC", &out)); CHECK(out == u"ABC");
    CHECK(dc4::decode_utf8("A\xef\xbb\xbf" "B", &out)); CHECK(out == u"A\ufeffB");
    CHECK(dc4::decode_utf8("", &out)); CHECK(out.empty());
    CHECK(!dc4::decode_utf8("ASCII", nullptr));
    for (const auto& bytes : std::vector<std::string>{
            "\x80", "\xc0\xaf", "\xc1\x81", "\xc2", "\xc2" "A", "\xe2\x82",
            "\xe0\x80\x80", "\xed\xa0\x80", "\xed\xbf\xbf", "\xf0\x80\x80\x80",
            "\xf0\x9f\x98", "\xf4\x90\x80\x80", "\xf5\x80\x80\x80", "\xff", "valid\xff"}) {
        out = u"unchanged"; CHECK(!dc4::decode_utf8(bytes, &out)); CHECK(out == u"unchanged");
    }
    CHECK(dc4::decode_utf8("\xf4\x8f\xbf\xbf", &out)); CHECK(out == u"\U0010ffff");
}
void movie_paths(const fs::path& root) {
    const auto game = root / "MovieGame", data = game / "AdvData", overlay = root / "MovieTranslation";
    put(data / "MOVIE/OP1.MPG", "original-one");
    put(data / "MOVIE/OP2.MPG", "original-two");
    put(overlay / "Movie/Opening01.WMV", "translated-one");
    put(game / "patch/MOVIE/OP2.wmv", "patched-two");
    put(game / "eng_Data/Movie/Ending.ASF", "english-ending");
    CHECK(get(dc4::resolve_movie_file(data.u8string(), overlay.u8string(), "en", "MOVIE/op1.mpg")) == "translated-one");
    CHECK(get(dc4::resolve_movie_file(data.u8string(), overlay.u8string(), "jp", "op1")) == "original-one");
    CHECK(get(dc4::resolve_movie_file(data.u8string(), overlay.u8string(), "en", "op2.mpg")) == "patched-two");
    CHECK(get(dc4::resolve_movie_file(data.u8string(), {}, "en", "ending.mpg")) == "english-ending");
    CHECK(dc4::resolve_movie_file(data.u8string(), {}, "jp", "stop").empty());
    CHECK(dc4::resolve_movie_file(data.u8string(), {}, "jp", "../OP1.mpg").empty());
    CHECK(dc4::resolve_movie_file(data.u8string(), {}, "jp", "C:/OP1.mpg").empty());
    CHECK(dc4::resolve_movie_file(data.u8string(), {}, "jp", "op1.exe").empty());
    // A patch copied over Movie/ is returned byte-for-byte in its new container.
    put(data / "MOVIE/OP1.MPG", "overwritten-container");
    CHECK(get(dc4::resolve_movie_file(data.u8string(), {}, "jp", "op1.mpg")) == "overwritten-container");
}
void dc2dm_movie_paths(const fs::path& root) {
    const auto game = root / "DC2DM", data = game / "AdvData", overlay = game / "eng_Data";
    put(data / "MOVIE/DC2DM_OP01.MPG", "converted-one");
    put(data / "MOVIE/DC2DM_OP01.mp5", "native-one");
    put(overlay / "Movie/DC2DM_OP01.wmv", "alternate-one");
    put(data / "MOVIE/DC2DM_OP02.mp5", "native-two");
    put(data / "MOVIE/DC2DM_OP03.mpg", "converted-three");
    put(overlay / "Movie/DC2DM_OP03.mpg", "translated-three");
    CHECK(get(dc4::resolve_movie_file(data.u8string(), overlay.u8string(), "en", "MOVIE/dc2dm_op01.mp5")) == "converted-one");
    CHECK(get(dc4::resolve_movie_file(data.u8string(), {}, "en", "DC2DM_OP01.wmv")) == "converted-one");
    CHECK(get(dc4::resolve_movie_file(data.u8string(), {}, "jp", "dc2dm_op01")) == "converted-one");
    CHECK(get(dc4::resolve_movie_file(data.u8string(), {}, "jp", "dc2dm_op02.mpg")) == "native-two");
    CHECK(get(dc4::resolve_movie_file(data.u8string(), {}, "jp", "dc2dm_op02.mp5")) == "native-two");
    CHECK(get(dc4::resolve_movie_file(data.u8string(), overlay.u8string(), "en", "dc2dm_op03")) == "translated-three");
    CHECK(get(dc4::resolve_movie_file(data.u8string(), overlay.u8string(), "jp", "dc2dm_op03")) == "converted-three");
    put(data / "MOVIE/DC2DM_Opening04.mpg", "renamed-four");
    put(overlay / "Movie/DC2DM_OP04.mp5", "native-four");
    CHECK(get(dc4::resolve_movie_file(data.u8string(), overlay.u8string(), "en", "dc2dm_op04.mp5")) == "renamed-four");
}
void dalsegno_identity(const fs::path& root) {
    const auto data = root / "My Novels/archive/Favorite Story/aDvDaTa";
    const std::string script("\0\0\0\0\x9A\x9F\0\0", 8);
    put(data / "mEs/MAIN.MES", script);
    CHECK(!dc4::is_dalsegno_game(data.u8string()));
    put(data / "mEs/DS_1129B_CM.mES", script);
    CHECK(dc4::is_dalsegno_game(data.u8string()));
    put(data / "mEs/DSIF_0101.mes", script);
    CHECK(dc4::is_dalsegno_in_future_game(data.u8string()));
    CHECK(!dc4::is_dalsegno_game(data.u8string()));
    fs::remove(data / "mEs/DSIF_0101.mes");
    put(data / "mEs/DS_1129B_CM.mES", "truncated");
    CHECK(!dc4::is_dalsegno_game(data.u8string()));
    put(data / "mEs/DS_1129B_CM.mES", script);
    put(data.parent_path() / "DSIF.exe", "exe");
    CHECK(!dc4::is_dalsegno_game(data.u8string()));
    const auto future_name = root / "Dal Segno In Future/AdvData";
    CHECK(dc4::is_dalsegno_in_future_game(future_name.u8string()));
    put(future_name / "MES/main.mes", script);
    put(future_name / "MES/DS_1129B_CM.mes", script);
    CHECK(dc4::is_dalsegno_game(future_name.u8string()));

    const auto steam = root / "Steam/AdvData", patch = root / "Steam/id_Data";
    const std::string steam_script("\0\0\0\0\x9A\xA2\0\0", 8);
    put(steam / "MES/main.mes", steam_script);
    CHECK(!dc4::is_dalsegno_game(steam.u8string()));
    put(steam / "MES/DS_1129B_CM.mes", steam_script);
    CHECK(dc4::is_dalsegno_game(steam.u8string()));
    put(patch / "MES/main.mes", steam_script);
    CHECK(dc4::configure_resources(steam.u8string(), patch.u8string()));
    CHECK(!dc4::configure_resources(future_name.u8string(), patch.u8string()));
    put(patch / "MES/extra/other.mes", script);
    CHECK(!dc4::configure_resources(steam.u8string(), patch.u8string()));

    const auto dsif = root / "Sequel/AdvData";
    put(dsif / "MES/main.mes", std::string("\0\0\0\0\xA1\xA1\0\0", 8));
    CHECK(dc4::is_dalsegno_in_future_game(dsif.u8string()));
    CHECK(dc4::configure_resources(dsif.u8string(), patch.u8string()));
}
}
int main() {
    const auto root = fs::temp_directory_path() / ("dc4-resource-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(!dc4::is_dc4_or_dc4ph_game((root / "org.dc4engine/files/games/unrelated/AdvData").u8string()));
    CHECK(!dc4::is_dc4_or_dc4ph_game((root / "D.C.4 Sweet Harmony").u8string()));
    CHECK(!dc4::is_dc4_or_dc4ph_game((root / "DC4_SH/AdvData").u8string()));
    CHECK(!dc4::is_dc4_or_dc4ph_game((root / "DC4_FD/AdvData").u8string()));
    CHECK(!dc4::is_dc4_or_dc4ph_game((root / "Da Capo 4 Fortunate Departures").u8string()));
    CHECK(!dc4::is_dc4_or_dc4ph_game((root / "DC4FD").u8string()));
    CHECK(dc4::is_dc4_or_dc4ph_game((root / "DC4PH/AdvData").u8string()));
    try { overlays(root); utf8(); movie_paths(root); dc2dm_movie_paths(root); dalsegno_identity(root); }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; ++failures; }
    dc4::configure_resources({});
    std::error_code ignored; fs::remove_all(root, ignored);
    std::cout << (failures ? "Resource regressions FAILED\n" : "Resource regressions passed\n");
    return failures ? 1 : 0;
}
