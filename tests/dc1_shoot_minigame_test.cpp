#include "arisa32/dc1_shoot_minigame.h"
#include "arisa32/resource.h"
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

std::vector<uint8_t> encode_bon(const std::string& plain) {
    std::vector<uint8_t> raw;
    raw.reserve(plain.size());
    for (char c : plain) {
        if (c == '\r' || c == '\n') raw.push_back(uint8_t(c));
        else raw.push_back(uint8_t(uint8_t(c) + 0x20));
    }
    return raw;
}

int test_bon_codec() {
    const std::string sample =
        "pload mg\\mchar00,0\r\n"
        "p_initpos 86,174\r\n"
        "p_gpos 0,0,0,0,64,64\r\n"
        "p_gpos 0,1,64,0,128,64\r\n"
        "p_gpos 0,6,0,272,80,368\r\n"
        "p_anitime 200\r\n"
        "p_sload mg\\mchar00,0\r\n"
        "p_retimer 280,0\r\n"
        "p_retimer 300,1\r\n"
        "p_retimer 600,2\r\n"
        "psspeed 0,16\r\n"
        "p_sgpos 0,0,0,192,32,224\r\n"
        "pspeed 8\r\n"
        "plspeed 4\r\n"
        "p_life 3\r\n"
        "p_power 100\r\n";

    const auto decoded = dc4scene::dc1_shoot_decode_bon(encode_bon(sample));
    if (decoded != sample) return fail("bon decode roundtrip mismatch");

    dc4scene::Dc1ShootBonConfig cfg;
    if (!dc4scene::dc1_shoot_parse_bon(decoded, &cfg)) return fail("bon parse failed");
    if (cfg.sprite_asset != "mg/mchar00") return fail("sprite_asset mismatch");
    if (cfg.init_x != 86 || cfg.init_y != 174) return fail("init pos mismatch");
    if (cfg.body_frames.size() != 2 || cfg.suit_frames.size() != 1) return fail("body/suit frames mismatch");
    if (cfg.weapons.size() != 3 || cfg.weapons[2].reload_ms != 600) return fail("weapons mismatch");
    if (cfg.lives != 3 || cfg.max_power != 100) return fail("lives/power mismatch");
    return 0;
}

int test_shoot1_lifecycle() {
    namespace fs = std::filesystem;
    const fs::path rank_file = fs::temp_directory_path() / "arisa32_dc1_shoot1_rank_test.dat";
    std::error_code ec;
    fs::remove(rank_file, ec);

    dc4scene::Dc1ShootMinigame game;
    if (!game.start(dc4scene::Dc1ShootMinigame::Edition::AfterBanana1, "", rank_file.string(), 42)) {
        return fail("shoot1 start failed");
    }
    if (!game.active() || game.phase() != dc4scene::Dc1ShootMinigame::Phase::Title) {
        return fail("shoot1 expected Title phase");
    }
    if (game.stage_count() != 5) return fail("shoot1 expected 5 stages");
    if (game.rankings().size() != 5 || game.rankings()[0].score != 100000) {
        return fail("shoot1 expected default PC leaderboard 100000..60000");
    }

    // Move title cursor down/up with right-side UP/DOWN pad, then tap bottom-right ranking hint & back
    game.pointer(0, 1200, 300); // DOWN
    game.pointer(1, 1200, 300);
    game.pointer(0, 1200, 210); // UP back to Start
    game.pointer(1, 1200, 210);
    game.pointer(0, 1200, 500); // RANK
    game.pointer(1, 1200, 500);
    if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::Ranking) {
        return fail("shoot1 expected Ranking after RANK tap");
    }
    game.pointer(0, 1200, 500); // BACK
    game.pointer(1, 1200, 500);
    if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::Title) {
        return fail("shoot1 expected Title after Ranking BACK");
    }

    // Start game via Accept key -> StageIntro -> Playing
    game.key(dc4scene::Dc2dmMinigame::Key::Accept);
    if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::StageIntro) {
        return fail("shoot1 expected StageIntro after Accept");
    }
    for (int i = 0; i < 30; ++i) game.update(45);
    if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::Playing) {
        return fail("shoot1 expected Playing after StageIntro");
    }

    // Verify NO auto-fire when player does not press FIRE:
    const int initial_hp = game.boss_hp();
    std::vector<uint8_t> frame;
    game.draw(nullptr, &frame);
    if (frame.size() != size_t(dc4scene::kScreenW) * dc4scene::kScreenH * 4) {
        return fail("shoot1 draw frame size mismatch");
    }
    for (int i = 0; i < 40; ++i) game.update(33);
    if (game.boss_hp() != initial_hp || game.score() != 0) {
        return fail("shoot1 should NOT auto-fire when FIRE button is not pressed");
    }

    // Toggle Manusia Pisang (Banana Suit) ON via kBtnSuit (x=1200, y=300) and verify energy drains
    const int energy_before = game.power();
    game.pointer(0, 1200, 300);
    game.pointer(1, 1200, 300);
    if (!game.suit_active()) return fail("shoot1 expected Banana Suit active after SUIT tap");
    for (int i = 0; i < 30; ++i) game.update(33);
    if (game.power() >= energy_before) return fail("shoot1 expected energy to drain in Banana Suit");
    // Toggle Banana Suit OFF so we can shoot manually
    game.pointer(0, 1200, 300);
    game.pointer(1, 1200, 300);
    if (game.suit_active()) return fail("shoot1 expected Banana Suit OFF after second SUIT tap");

    // Hold manual FIRE button (kBtnFire: x=1200, y=460) and verify boss takes damage & score rises
    game.pointer(0, 1200, 460);
    if (!game.firing()) return fail("shoot1 expected firing while FIRE held");
    for (int i = 0; i < 90; ++i) game.update(33);
    game.pointer(1, 1200, 460);
    if (game.boss_hp() >= initial_hp || game.score() <= 0) {
        return fail("shoot1 expected boss damage and positive score from manual FIRE");
    }

    // Tap PAUSE button (DOWN + UP on kBtnPause) and verify it stays Paused (no instant unpause on UP!)
    game.pointer(0, 1200, 48);
    game.pointer(1, 1200, 48);
    if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::Paused) {
        return fail("shoot1 expected to stay Paused after PAUSE tap DOWN+UP");
    }
    // Tap PAUSE button again -> resumes to Playing
    game.pointer(0, 1200, 48);
    game.pointer(1, 1200, 48);
    if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::Playing) {
        return fail("shoot1 expected Playing after second PAUSE tap");
    }

    // Pause and resume via Cancel key
    game.key(dc4scene::Dc2dmMinigame::Key::Cancel);
    if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::Paused) {
        return fail("shoot1 expected Paused on Cancel");
    }
    game.key(dc4scene::Dc2dmMinigame::Key::Cancel);
    if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::Playing) {
        return fail("shoot1 expected Playing after resume");
    }

    // Exit from Pause menu -> Finished
    game.key(dc4scene::Dc2dmMinigame::Key::Cancel);
    // Tap EXIT MINIGAME button (native y=358..414 -> screen y=537..621, native x=190..450 -> screen x=445..835)
    game.pointer(0, 640, 575);
    game.pointer(1, 640, 575);
    if (game.active()) return fail("shoot1 expected inactive after Exit tap");

    fs::remove(rank_file, ec);
    return 0;
}

int test_shoot2_char_partner_flow() {
    dc4scene::Dc1ShootMinigame game;
    if (!game.start(dc4scene::Dc1ShootMinigame::Edition::AfterBanana2, "", "", 99)) {
        return fail("shoot2 start failed");
    }
    if (game.stage_count() != 14) return fail("shoot2 expected 14 stages");

    // Title -> CharSelect -> pick Sakura (2) -> PartnerSelect -> pick Tomomiku (2) -> StageIntro
    game.key(dc4scene::Dc2dmMinigame::Key::Accept);
    if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::CharSelect) {
        return fail("shoot2 expected CharSelect");
    }
    game.key(dc4scene::Dc2dmMinigame::Key::Down);
    game.key(dc4scene::Dc2dmMinigame::Key::Down);
    if (game.selected_character() != 2) return fail("shoot2 expected Sakura selected");
    game.key(dc4scene::Dc2dmMinigame::Key::Accept);
    if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::PartnerSelect) {
        return fail("shoot2 expected PartnerSelect");
    }
    game.key(dc4scene::Dc2dmMinigame::Key::Right);
    game.key(dc4scene::Dc2dmMinigame::Key::Right);
    if (game.selected_partner() != 2) return fail("shoot2 expected Tomomiku selected");
    game.key(dc4scene::Dc2dmMinigame::Key::Accept);
    if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::StageIntro) {
        return fail("shoot2 expected StageIntro");
    }
    for (int i = 0; i < 30; ++i) game.update(45);
    if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::Playing) {
        return fail("shoot2 expected Playing");
    }

    // Tomomiku starts with 3 bonus bombs -> triggering Special via Key::Next immediately damages boss!
    const int hp_before = game.boss_hp();
    game.key(dc4scene::Dc2dmMinigame::Key::Next);
    if (game.boss_hp() >= hp_before) {
        return fail("shoot2 expected Tomomiku bomb to damage boss");
    }
    return 0;
}

int test_real_assets_smoke() {
    namespace fs = std::filesystem;
    const std::string dcws_root = "F:/Games/DCWS/AdvData/banana/advdata";
    if (fs::exists(dcws_root + "/st/init.bon")) {
        dc4scene::Dc1ShootMinigame g1;
        if (!g1.start(dc4scene::Dc1ShootMinigame::Edition::AfterBanana1, dcws_root, "", 7)) {
            return fail("real DCWS banana start failed");
        }
        std::string bgm;
        bool stop_only = false;
        if (!g1.take_bgm_request(&bgm, &stop_only) || stop_only || bgm.empty()) {
            return fail("real DCWS banana expected title BGM request");
        }
        g1.key(dc4scene::Dc2dmMinigame::Key::Accept);
        for (int i = 0; i < 35; ++i) g1.update(40);
        std::vector<uint8_t> frame;
        g1.draw(nullptr, &frame);
        if (frame.size() != size_t(dc4scene::kScreenW) * dc4scene::kScreenH * 4) {
            return fail("real DCWS banana frame size mismatch");
        }
    }

    const std::string dcsv_root = "E:/Games/DCSV/AdvData/dcshoot2/advdata";
    if (fs::exists(dcsv_root + "/st/init00.bon")) {
        dc4scene::Dc1ShootMinigame g2;
        if (!g2.start(dc4scene::Dc1ShootMinigame::Edition::AfterBanana2, dcsv_root, "", 11)) {
            return fail("real DCSV dcshoot2 start failed");
        }
        g2.key(dc4scene::Dc2dmMinigame::Key::Accept); // CharSelect
        g2.key(dc4scene::Dc2dmMinigame::Key::Accept); // PartnerSelect
        g2.key(dc4scene::Dc2dmMinigame::Key::Accept); // Stage 1
        for (int i = 0; i < 35; ++i) g2.update(40);
        std::vector<uint8_t> frame;
        g2.draw(nullptr, &frame);
        if (frame.size() != size_t(dc4scene::kScreenW) * dc4scene::kScreenH * 4) {
            return fail("real DCSV dcshoot2 frame size mismatch");
        }
    }
    return 0;
}

} // namespace

int main() {
    if (int rc = test_bon_codec()) return rc;
    if (int rc = test_shoot1_lifecycle()) return rc;
    if (int rc = test_shoot2_char_partner_flow()) return rc;
    if (int rc = test_real_assets_smoke()) return rc;
    std::printf("dc1_shoot_minigame_test: OK\n");
    return 0;
}
