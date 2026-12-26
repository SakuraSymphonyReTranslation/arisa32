#include "arisa32/dcsv_pinball_minigame.h"
#include "arisa32/resource.h"
#include "arisa32/scene.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

int fail(const char* msg) {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    return 1;
}

void write_ppm(const std::filesystem::path& path, const std::vector<uint8_t>& rgba) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return;
    out << "P6\n" << dc4scene::kScreenW << " " << dc4scene::kScreenH << "\n255\n";
    for (size_t i = 0; i < rgba.size(); i += 4) {
        out.put(char(rgba[i]));
        out.put(char(rgba[i + 1]));
        out.put(char(rgba[i + 2]));
    }
}

void dump_visual_frames(const std::string& dump_dir) {
    namespace fs = std::filesystem;
    const std::string data_dir = "E:/Games/DCSV/AdvData";
    if (!fs::exists(data_dir + "/GRP/PIN/stage_01.CRX")) return;
    fs::create_directories(dump_dir);

    dc4scene::FontRenderer font;
    font.load("C:/Windows/Fonts/arial.ttf", 0, 22.0f);
    dc4::set_language(dc4::Language::Indonesian);

    dc4scene::DcsvPinballMinigame game;
    game.configure(data_dir, "", 123);
    game.enter_title();
    for (int i = 0; i < 18; ++i) game.update(33);
    std::vector<uint8_t> frame;
    game.draw(&font, &frame);
    write_ppm(fs::path(dump_dir) / "title.ppm", frame);

    // Help overlay (Indonesian patch default)
    game.pointer(0, 80, 660);
    game.pointer(1, 80, 660);
    game.draw(&font, &frame);
    write_ppm(fs::path(dump_dir) / "help_id.ppm", frame);
    game.pointer(0, 640, 590);
    game.pointer(1, 640, 590);

    // Lower deck active (also dump a seed where top-left Takoyaki BONUS is lit to verify 6-triangle neon!)
    game.reset_game();
    game.enter_play();
    game.update(16);
    game.draw(&font, &frame);
    write_ppm(fs::path(dump_dir) / "lower_ready.ppm", frame);

    dc4scene::DcsvPinballMinigame tako_game;
    tako_game.configure(data_dir, "", 124);
    tako_game.reset_game();
    tako_game.enter_play();
    tako_game.update(16);
    tako_game.draw(&font, &frame);
    write_ppm(fs::path(dump_dir) / "lower_tako_bonus.ppm", frame);

    // Launch to upper deck
    game.pointer(0, 1200, 320);
    for (int i = 0; i < 25; ++i) game.update(25);
    game.pointer(1, 1200, 320);
    for (int i = 0; i < 180; ++i) {
        game.update(16);
        if (game.deck() == 1 && i > 40) break;
    }
    game.draw(&font, &frame);
    write_ppm(fs::path(dump_dir) / "upper_play.ppm", frame);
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

    // Hold LAUNCH (kBtnLaunch: x=1200, y=320) -> charge -> release -> emits launch voice & enters upper deck!
    game.pointer(0, 1200, 320);
    for (int i = 0; i < 20; ++i) game.update(33);
    game.pointer(1, 1200, 320);
    const std::string launch_voice = game.take_voice_request();
    if (launch_voice.rfind("PIN/", 0) != 0 || launch_voice.find("pb_") == std::string::npos) {
        return fail("expected character launch voice request from VOICE.DAT on plunger release");
    }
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

    // Test ESCAPE button (kBtnEscape: x=1200, y=104) nudges ball & enforces 2-second cooldown
    const float before_esc_x = game.ball_x();
    const float before_esc_y = game.ball_y();
    game.pointer(0, 1200, 104);
    game.pointer(1, 1200, 104);
    if (game.paused()) return fail("ESCAPE tap must not pause the game");
    if (game.ball_x() == before_esc_x && game.ball_y() == before_esc_y) {
        return fail("ESCAPE tap did not nudge ball in play");
    }
    if (game.escape_cooldown_ms() != 2000) {
        return fail("expected ESCAPE cooldown to be 2000ms (2 seconds)");
    }
    // Tap again after 500ms -> must still be on cooldown!
    for (int i = 0; i < 10; ++i) game.update(50);
    if (game.escape_cooldown_ms() <= 1000) {
        return fail("expected ESCAPE cooldown still > 1000ms after 500ms");
    }

    // Test PAUSE tap DOWN+UP stays Paused (regression check)
    game.pointer(0, 1200, 48);
    game.pointer(1, 1200, 48);
    if (!game.paused()) return fail("expected game to remain paused after PAUSE tap DOWN+UP");
    game.pointer(0, 1200, 48);
    game.pointer(1, 1200, 48);
    if (game.paused()) return fail("expected second PAUSE tap to resume");

    // Test Hanabi multiplier boost (up to x10 cap matching DCSV.EXE)
    game.reset_game();
    game.enter_play();
    for (int i = 0; i < 12; ++i) {
        game.enter_hanabi();
        game.pointer(0, 1200, 500);
    }
    if (game.multiplier() != 10) {
        return fail("expected multiplier capped at x10 matching DCSV.EXE");
    }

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
    // Hold LAUNCH -> release -> verify ball clears mask_01 plunger lane, passes mask_02 one-way gate,
    // and actually scores in the upper playfield (spinners/bumpers)!
    game.pointer(0, 1200, 320);
    for (int i = 0; i < 30; ++i) game.update(25);
    game.pointer(1, 1200, 320);
    bool reached_upper_real = false;
    bool passed_gate_real = false;
    bool scored_after_launch = false;
    float min_upper_x = 999.0f;
    for (int i = 0; i < 240; ++i) {
        game.update(16);
        if (game.deck() == 1) {
            reached_upper_real = true;
            if (game.ball_x() < min_upper_x) min_upper_x = game.ball_x();
            if (game.ball_x() < 480.0f) passed_gate_real = true;
        }
        if (game.score() > 0) scored_after_launch = true;
    }
    if (!reached_upper_real) {
        return fail("real DCSV pinball launched ball did not clear plunger lane into upper deck");
    }
    if (!passed_gate_real || !scored_after_launch) {
        return fail("real DCSV pinball launched ball failed to pass upper one-way gate into playfield");
    }
    game.draw(nullptr, &frame);
    if (frame.size() != size_t(dc4scene::kScreenW) * dc4scene::kScreenH * 4) {
        return fail("real DCSV pinball play frame size mismatch");
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc >= 3 && std::strcmp(argv[1], "--dump") == 0) {
        dump_visual_frames(argv[2]);
        return 0;
    }
    if (int rc = test_title_and_ranking_flow()) return rc;
    if (int rc = test_play_flippers_pause_and_hanabi()) return rc;
    if (int rc = test_real_dcsv_assets_smoke()) return rc;
    std::printf("dcsv_pinball_minigame_test: OK\n");
    return 0;
}
