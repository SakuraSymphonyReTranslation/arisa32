#include "arisa32/dcsv_pinball_minigame.h"
#include "arisa32/scene.h"

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace {

int fail(const char* msg) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    return 1;
}

int test_title_and_ranking_flow() {
    namespace fs = std::filesystem;
    const fs::path rank_file = fs::temp_directory_path() / "arisa32_dcsv_pinball_rank_test.dat";
    std::error_code ec;
    fs::remove(rank_file, ec);

    dc4scene::DcsvPinballMinigame game;
    game.configure("", rank_file.string(), 42);
    if (game.rankings().size() != 5 || game.rankings()[0].score != 50000) {
        return fail("expected default pinball leaderboard");
    }

    if (!game.enter_title() || !game.active() || game.mode() != dc4scene::DcsvPinballMinigame::Mode::Title) {
        return fail("expected Title mode");
    }

    // Move down to High Score, open, close, move up to Start, confirm
    game.key(dc4scene::Dc2dmMinigame::Key::Down);
    game.key(dc4scene::Dc2dmMinigame::Key::Accept);
    std::vector<uint8_t> frame;
    game.draw(nullptr, &frame);
    if (frame.size() != size_t(dc4scene::kScreenW) * dc4scene::kScreenH * 4) {
        return fail("ranking draw frame size mismatch");
    }
    game.key(dc4scene::Dc2dmMinigame::Key::Cancel); // close ranking
    game.key(dc4scene::Dc2dmMinigame::Key::Up);
    game.key(dc4scene::Dc2dmMinigame::Key::Accept);
    if (game.active() || game.outcome() != dc4scene::DcsvPinballMinigame::Outcome::StartGame) {
        return fail("expected StartGame outcome from Title");
    }

    // Re-enter title and test Exit
    game.enter_title();
    game.key(dc4scene::Dc2dmMinigame::Key::Cancel);
    if (game.active() || game.outcome() != dc4scene::DcsvPinballMinigame::Outcome::ExitToMenu) {
        return fail("expected ExitToMenu outcome on Cancel");
    }

    fs::remove(rank_file, ec);
    return 0;
}

int test_play_flippers_pause_and_hanabi() {
    dc4scene::DcsvPinballMinigame game;
    game.configure("", "", 77);
    game.reset_game();
    if (!game.enter_play() || game.balls_left() != 3 || game.deck() != 0) {
        return fail("expected Playing mode on deck 0 with 3 balls");
    }

    // Hold LAUNCH (kBtnLaunch: x=1200, y=320) -> charge -> release -> ball launches into upper deck!
    game.pointer(0, 1200, 320);
    for (int i = 0; i < 20; ++i) game.update(33);
    game.pointer(1, 1200, 320);
    bool reached_upper = false;
    for (int i = 0; i < 80; ++i) {
        game.update(16);
        if (game.deck() == 1) reached_upper = true;
    }
    if (!reached_upper) return fail("expected launched ball to enter upper deck (stage_02)");

    // Test simultaneous 2-finger left & right flipper holds
    game.pointer(0, 80, 560);   // L-FLIP DOWN
    game.pointer(0, 1200, 560); // R-FLIP DOWN
    if (!game.left_flipper_down() || !game.right_flipper_down()) {
        return fail("expected both flippers active simultaneously");
    }
    game.pointer(1, 80, 560);   // L-FLIP UP
    game.pointer(1, 1200, 560); // R-FLIP UP
    if (game.left_flipper_down() || game.right_flipper_down()) {
        return fail("expected both flippers released");
    }

    // Test PAUSE tap DOWN+UP stays Paused (regression check)
    game.pointer(0, 1200, 48);
    game.pointer(1, 1200, 48);
    if (!game.paused()) return fail("expected game to remain paused after PAUSE tap DOWN+UP");
    game.pointer(0, 1200, 48);
    game.pointer(1, 1200, 48);
    if (game.paused()) return fail("expected second PAUSE tap to resume");

    // Test Hanabi interactive bonus mode (1C 20, 1)
    const int before_score = game.score();
    if (!game.enter_hanabi() || game.mode() != dc4scene::DcsvPinballMinigame::Mode::Hanabi) {
        return fail("expected Hanabi mode");
    }
    // Tap sky to launch extra firework -> +1,000 bonus
    game.pointer(0, 640, 240);
    game.pointer(1, 640, 240);
    if (game.score() <= before_score + 3000) {
        return fail("expected Hanabi entry bonus + tap firework bonus");
    }
    std::vector<uint8_t> frame;
    game.draw(nullptr, &frame);
    if (frame.size() != size_t(dc4scene::kScreenW) * dc4scene::kScreenH * 4) {
        return fail("hanabi draw frame size mismatch");
    }
    // Tap SKIP (right margin) -> HanabiDone
    game.pointer(0, 1200, 500);
    if (game.active() || game.outcome() != dc4scene::DcsvPinballMinigame::Outcome::HanabiDone) {
        return fail("expected HanabiDone after SKIP tap");
    }
    return 0;
}

int test_real_dcsv_assets_smoke() {
    namespace fs = std::filesystem;
    const std::string data_dir = "E:/Games/DCSV/AdvData";
    if (!fs::exists(data_dir + "/GRP/PIN/stage_01.CRX")) return 0;

    dc4scene::DcsvPinballMinigame game;
    game.configure(data_dir, "", 123);
    game.enter_title();
    game.update(33);
    std::vector<uint8_t> frame;
    game.draw(nullptr, &frame);
    if (frame.size() != size_t(dc4scene::kScreenW) * dc4scene::kScreenH * 4) {
        return fail("real DCSV pinball title frame size mismatch");
    }

    game.reset_game();
    game.enter_play();
    // Hold LAUNCH -> release -> verify ball clears mask_01 plunger lane and enters upper deck (stage_02)!
    game.pointer(0, 1200, 320);
    for (int i = 0; i < 20; ++i) game.update(25);
    game.pointer(1, 1200, 320);
    bool reached_upper_real = false;
    for (int i = 0; i < 120; ++i) {
        game.update(16);
        if (game.deck() == 1) reached_upper_real = true;
    }
    if (!reached_upper_real) {
        return fail("real DCSV pinball launched ball did not clear plunger lane into upper deck");
    }
    game.draw(nullptr, &frame);
    if (frame.size() != size_t(dc4scene::kScreenW) * dc4scene::kScreenH * 4) {
        return fail("real DCSV pinball play frame size mismatch");
    }
    return 0;
}

} // namespace

int main() {
    if (int rc = test_title_and_ranking_flow()) return rc;
    if (int rc = test_play_flippers_pause_and_hanabi()) return rc;
    if (int rc = test_real_dcsv_assets_smoke()) return rc;
    std::printf("dcsv_pinball_minigame_test: OK\n");
    return 0;
}
