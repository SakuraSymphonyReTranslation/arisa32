#include "arisa32/dcsv_circus_party_minigame.h"
#include "arisa32/scene.h"

#include <cassert>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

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
    assert(loaded.cleared[0] == true);
    assert(loaded.cleared[1] == false);
    assert(loaded.cleared[2] == true);
    assert(loaded.high_score[0] == 2400);
    assert(loaded.high_score[1] == 950);
    assert(loaded.high_score[2] == 1850);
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
        assert(game.start(g, "", tmp.string(), 12345u));
        assert(game.active());
        game.draw(nullptr, &frame);

        // Start from Title -> Ready -> Playing
        game.key(dc4scene::Dc2dmMinigame::Key::Accept);
        for (int i = 0; i < 30; ++i) game.update(50);
        assert(game.in_gameplay());

        // Pause tap regression: DOWN then UP on Pause button (1136..1260, 20..72) must stay paused
        game.pointer(0, 1180, 44);
        assert(game.paused());
        game.pointer(2, 1180, 44);
        assert(game.paused());

        // Resume via primary modal button (470..810, 412..470)
        game.pointer(0, 640, 440);
        game.pointer(2, 640, 440);
        assert(!game.paused());

        // Exercise gameplay input & render
        game.key(dc4scene::Dc2dmMinigame::Key::Right);
        game.key(dc4scene::Dc2dmMinigame::Key::Accept);
        game.update(50);
        game.draw(nullptr, &frame);

        // Exit cleanly via Pause -> Exit Minigame
        game.pointer(0, 1180, 44);
        game.pointer(2, 1180, 44);
        game.pointer(0, 640, 515);
        game.pointer(2, 640, 515);
        assert(!game.active());
        assert(game.finished());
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
        assert(game.start(g, tcd, tmp.string(), 777u, &err));
        assert(game.active());
        game.draw(nullptr, &frame);

        // Start game and verify real BGM + SE PCM decoded from DATA.TCD
        game.key(dc4scene::Dc2dmMinigame::Key::Accept);
        int bgm_count = 0;
        int se_count = 0;
        CP::PcmRequest req;
        while (game.take_audio_request(&req)) {
            assert(!req.pcm.empty());
            assert(req.rate == 22050);
            if (req.is_bgm) ++bgm_count;
            else ++se_count;
        }
        assert(bgm_count == 1);
        assert(se_count >= 1);

        // Advance into gameplay and draw
        for (int i = 0; i < 30; ++i) game.update(50);
        assert(game.in_gameplay());
        game.draw(nullptr, &frame);
    }
    fs::remove(tmp, ec);
}

int main() {
    test_persistence_roundtrip();
    test_all_three_modes_and_pause_regression();
    test_real_dcsv_tcd2_assets();
    std::cout << "dcsv_circus_party_minigame_test passed\n";
    return 0;
}
