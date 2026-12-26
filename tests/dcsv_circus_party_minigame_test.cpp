#include "arisa32/dcsv_circus_party_minigame.h"
#include "arisa32/dc1_minigame_help.h"
#include "arisa32/resource.h"
#include "arisa32/scene.h"

#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

#define CHECK(cond) do { \
    if (!(cond)) { \
        std::cerr << "CHECK failed at line " << __LINE__ << ": " #cond "\n"; \
        std::exit(1); \
    } \
} while (0)

static void test_persistence_roundtrip() {
    const fs::path tmp = fs::temp_directory_path() / "arisa32_circuspt_test.dat";
    std::error_code ec;
    fs::remove(tmp, ec);

    dc4scene::DcsvCircusPartyMinigame::PersistentState st;
    st.cleared[0] = true;
    st.cleared[2] = true;
    st.high_score[0] = 2400;
    st.high_score[1] = 950;
    st.high_score[2] = 1850;
    dc4scene::DcsvCircusPartyMinigame::save_persistent_state(tmp.string(), st);

    const auto loaded = dc4scene::DcsvCircusPartyMinigame::load_persistent_state(tmp.string());
    CHECK(loaded.cleared[0] == true);
    CHECK(loaded.cleared[1] == false);
    CHECK(loaded.cleared[2] == true);
    CHECK(loaded.high_score[0] == 2400);
    CHECK(loaded.high_score[1] == 950);
    CHECK(loaded.high_score[2] == 1850);
    fs::remove(tmp, ec);
}

static void test_all_three_modes_and_pause_regression() {
    using CP = dc4scene::DcsvCircusPartyMinigame;
    const fs::path tmp = fs::temp_directory_path() / "arisa32_circuspt_modes.dat";
    std::error_code ec;
    fs::remove(tmp, ec);

    std::vector<uint8_t> frame(1280 * 720 * 4, 0);
    for (auto g : {CP::Game::JetCoaster, CP::Game::ForestRun, CP::Game::HorrorDoor}) {
        CP game;
        CHECK(game.start(g, "", tmp.string(), 12345u));
        CHECK(game.active());
        game.draw(nullptr, &frame);

        // Start from Title -> Ready -> Playing
        game.key(dc4scene::Dc2dmMinigame::Key::Accept);
        for (int i = 0; i < 30; ++i) game.update(50);
        CHECK(game.in_gameplay());

        // Pause tap regression: DOWN (0) then UP (1) on Pause button (1136..1260, 20..72) must stay paused
        game.pointer(0, 1180, 44);
        CHECK(game.paused());
        game.pointer(1, 1180, 44);
        CHECK(game.paused());

        // Resume via primary modal button (470..810, 412..470)
        game.pointer(0, 640, 440);
        game.pointer(1, 640, 440);
        CHECK(!game.paused());

        // Exercise gameplay input & render
        game.key(dc4scene::Dc2dmMinigame::Key::Right);
        game.key(dc4scene::Dc2dmMinigame::Key::Accept);
        game.update(50);
        game.draw(nullptr, &frame);

        // Exit cleanly via Pause -> Exit Minigame
        game.pointer(0, 1180, 44);
        game.pointer(1, 1180, 44);
        game.pointer(0, 640, 515);
        game.pointer(1, 640, 515);
        CHECK(!game.active());
        CHECK(game.finished());
    }
    fs::remove(tmp, ec);
}

static void test_real_dcsv_tcd2_assets() {
    const std::string tcd = "E:/Games/DCSV/AdvData/CircusPt/DATA.TCD";
    if (!fs::exists(tcd)) {
        std::cout << "[skip] real DATA.TCD not present\n";
        return;
    }
    using CP = dc4scene::DcsvCircusPartyMinigame;
    const fs::path tmp = fs::temp_directory_path() / "arisa32_circuspt_real.dat";
    std::error_code ec;
    fs::remove(tmp, ec);

    std::vector<uint8_t> frame(1280 * 720 * 4, 0);
    for (auto g : {CP::Game::JetCoaster, CP::Game::ForestRun, CP::Game::HorrorDoor}) {
        CP game;
        std::string err;
        CHECK(game.start(g, tcd, tmp.string(), 777u, &err));
        CHECK(game.active());
        game.draw(nullptr, &frame);

        // Start game and verify real BGM + SE PCM decoded from DATA.TCD
        game.key(dc4scene::Dc2dmMinigame::Key::Accept);
        int bgm_count = 0;
        int se_count = 0;
        CP::PcmRequest req;
        while (game.take_audio_request(&req)) {
            CHECK(!req.pcm.empty());
            CHECK(req.rate == 22050);
            if (req.is_bgm) ++bgm_count;
            else ++se_count;
        }
        CHECK(bgm_count == 1);
        CHECK(se_count >= 1);

        // Advance into gameplay and draw
        for (int i = 0; i < 30; ++i) game.update(50);
        CHECK(game.in_gameplay());
        game.draw(nullptr, &frame);
    }
    fs::remove(tmp, ec);
}

static void test_horror_door_hit_blow_and_history() {
    using CP = dc4scene::DcsvCircusPartyMinigame;
    const std::string tcd = "E:/Games/DCSV/AdvData/CircusPt/DATA.TCD";
    const fs::path tmp = fs::temp_directory_path() / "arisa32_circuspt_door_logic.dat";
    std::error_code ec;
    fs::remove(tmp, ec);

    CP game;
    CHECK(game.start(CP::Game::HorrorDoor, fs::exists(tcd) ? tcd : "", tmp.string(), 4242u));
    std::vector<uint8_t> frame(1280 * 720 * 4, 0);
    game.draw(nullptr, &frame);

    // Open How to Play from Title (PC 260..544, 403..449 -> screen ~520, 510)
    game.pointer(0, 520, 510);
    game.pointer(1, 520, 510);
    game.draw(nullptr, &frame);
    // Toggle language, flip page 1 <-> 2, then close back to Title
    game.pointer(0, 400, 210);
    game.pointer(1, 400, 210);
    game.pointer(0, 840, 210);
    game.pointer(1, 840, 210);
    game.pointer(0, 640, 672);
    game.pointer(1, 640, 672);

    // Start game via GAME START (PC 260..544, 336..382 -> screen ~520, 430)
    game.pointer(0, 520, 430);
    game.pointer(1, 520, 430);
    for (int i = 0; i < 30; ++i) game.update(50);
    CHECK(game.in_gameplay());
    CHECK(game.time_remaining_ms() <= 300000 && game.time_remaining_ms() > 290000);

    // Place all 4 statues via drag-and-drop (0=DOWN, 2=MOVE, 1=UP)
    auto to_sx = [](int px) { return 160 + (px * 6) / 5; };
    auto to_sy = [](int py) { return (py * 6) / 5; };
    for (int i = 0; i < 4; ++i) {
        const int fx = to_sx(152 + i * 80 + 32);
        const int fy = to_sy(392 + 32);
        const int px = to_sx(168 + i * 80 + 32);
        const int py = to_sy(168 + 32);
        game.pointer(0, fx, fy);
        game.pointer(2, px, py);
        game.pointer(1, px, py);
    }
    game.draw(nullptr, &frame);

    // Press Confirm (決定 at PC 504+32, 168+32)
    game.pointer(0, to_sx(536), to_sy(200));
    game.pointer(1, to_sx(536), to_sy(200));
    game.update(50);
    game.draw(nullptr, &frame);

    // If not already cleared on 1st try, test Full History (履歴) & Back (戻る) & Give Up (2-tap hourglass)
    if (!game.cleared_this_run()) {
        // Open Full History (履歴 at PC 576, 250)
        game.pointer(0, to_sx(576), to_sy(250));
        game.pointer(1, to_sx(576), to_sy(250));
        game.draw(nullptr, &frame);
        // Close Full History (戻る at PC 536, 200)
        game.pointer(0, to_sx(536), to_sy(200));
        game.pointer(1, to_sx(536), to_sy(200));
        game.draw(nullptr, &frame);

        // Two-tap Hourglass (PC 616, 200) to Give Up -> TIME OVER -> MISS! -> Result
        game.pointer(0, to_sx(616), to_sy(200));
        game.pointer(1, to_sx(616), to_sy(200));
        game.pointer(0, to_sx(616), to_sy(200));
        game.pointer(1, to_sx(616), to_sy(200));
        CHECK(game.time_remaining_ms() == 0);
        for (int i = 0; i < 80; ++i) game.update(50);
        CHECK(!game.in_gameplay());
        CHECK(game.active()); // Result modal open
        CHECK(!game.cleared_this_run());
    }
    fs::remove(tmp, ec);
}

static void write_ppm(const fs::path& path, const std::vector<uint8_t>& rgba) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return;
    out << "P6\n1280 720\n255\n";
    for (size_t i = 0; i < 1280u * 720u; ++i) {
        out.put(char(rgba[i * 4 + 0]));
        out.put(char(rgba[i * 4 + 1]));
        out.put(char(rgba[i * 4 + 2]));
    }
}

static void test_help_language_policy() {
    using L = dc4::Language;
    using HL = dc4scene::Dc1HelpLang;
    const L saved = dc4::get_language();

    // Indonesian patch: defaults to ID, allows ID <-> EN toggle
    dc4::set_language(L::Indonesian);
    CHECK(dc4scene::dc1_help_has_toggle(false) == true);
    CHECK(dc4scene::dc1_help_has_toggle(true) == true);
    CHECK(dc4scene::dc1_help_initial_lang(false) == HL::Id);
    CHECK(dc4scene::dc1_help_initial_lang(true) == HL::Id);
    CHECK(dc4scene::dc1_help_toggle_lang(HL::Id, true) == HL::En);
    CHECK(dc4scene::dc1_help_toggle_lang(HL::En, true) == HL::Id);
    CHECK(std::strcmp(dc4scene::dc1_help_margin_label(), "BANTUAN") == 0);

    // English patch: strictly English only, no toggle
    dc4::set_language(L::English);
    CHECK(dc4scene::dc1_help_has_toggle(false) == false);
    CHECK(dc4scene::dc1_help_has_toggle(true) == false);
    CHECK(dc4scene::dc1_help_initial_lang(false) == HL::En);
    CHECK(dc4scene::dc1_help_initial_lang(true) == HL::En);
    CHECK(dc4scene::dc1_help_toggle_lang(HL::En, true) == HL::En);
    CHECK(std::strcmp(dc4scene::dc1_help_margin_label(), "HELP") == 0);

    // Raw Japanese mode: strictly Japanese UI & Help (no toggle)
    dc4::set_language(L::Japanese);
    CHECK(dc4scene::dc1_help_has_toggle(false) == false);
    CHECK(dc4scene::dc1_help_has_toggle(true) == false);
    CHECK(dc4scene::dc1_help_initial_lang(false) == HL::Jp);
    CHECK(dc4scene::dc1_help_initial_lang(true) == HL::Jp);
    CHECK(dc4scene::dc1_help_toggle_lang(HL::Jp, true) == HL::Jp);
    CHECK(std::strcmp(dc4scene::dc1_help_margin_label(), "\xE9\x81\x8A\xE3\x81\xB3\xE6\x96\xB9") == 0);

    dc4::set_language(saved);
}

static void dump_horror_door_screens(const fs::path& dir) {
    using CP = dc4scene::DcsvCircusPartyMinigame;
    const std::string tcd = "E:/Games/DCSV/AdvData/CircusPt/DATA.TCD";
    if (!fs::exists(tcd)) return;
    fs::create_directories(dir);

    dc4scene::FontRenderer font;
    font.load("E:/Games/Adv32roid/android/app/src/main/assets/fonts/PretendardJP-Bold.ttf", 0, 22.0f);

    const fs::path tmp = fs::temp_directory_path() / "arisa32_circuspt_dump.dat";
    std::error_code ec;
    fs::remove(tmp, ec);

    std::vector<uint8_t> frame(1280 * 720 * 4, 0);

    // Render Indonesian patch: clean Title (no arrows!) + Help ID + toggled EN
    dc4::set_language(dc4::Language::Indonesian);
    {
        CP game;
        CHECK(game.start(CP::Game::HorrorDoor, tcd, tmp.string(), 7777u));
        game.draw(&font, &frame);
        write_ppm(dir / "01_door_title_id.ppm", frame);

        game.pointer(0, 80, 660); game.pointer(1, 80, 660); // BANTUAN
        game.draw(&font, &frame);
        write_ppm(dir / "02_door_help_id1.ppm", frame);

        game.pointer(0, 400, 210); game.pointer(1, 400, 210); // toggle to EN
        game.draw(&font, &frame);
        write_ppm(dir / "03_door_help_id_toggled_en.ppm", frame);
    }

    // Render English patch: Help EN only (no toggle button!)
    dc4::set_language(dc4::Language::English);
    {
        CP game;
        CHECK(game.start(CP::Game::HorrorDoor, tcd, tmp.string(), 7777u));
        game.pointer(0, 80, 660); game.pointer(1, 80, 660); // HELP
        game.draw(&font, &frame);
        write_ppm(dir / "04_door_help_en_only.ppm", frame);
    }
    fs::remove(tmp, ec);
}

int main(int argc, char** argv) {
    if (argc >= 3 && std::strcmp(argv[1], "--dump") == 0) {
        dump_horror_door_screens(argv[2]);
        std::cout << "dumped screens to " << argv[2] << "\n";
        return 0;
    }
    test_persistence_roundtrip();
    test_help_language_policy();
    test_all_three_modes_and_pause_regression();
    test_real_dcsv_tcd2_assets();
    test_horror_door_hit_blow_and_history();
    std::cout << "dcsv_circus_party_minigame_test passed\n";
    return 0;
}
