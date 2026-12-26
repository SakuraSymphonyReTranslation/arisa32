#include "arisa32/dc1_shoot_minigame.h"
#include "arisa32/resource.h"
#include "arisa32/scene.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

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
    if (!game.active() || game.phase() != dc4scene::Dc1ShootMinigame::Phase::Opening) {
        return fail("shoot1 expected Opening phase on start");
    }
    // Opening scroll advances and can be skipped via Accept/tap -> Title
    for (int i = 0; i < 10; ++i) game.update(33);
    game.key(dc4scene::Dc2dmMinigame::Key::Accept);
    if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::Title) {
        return fail("shoot1 expected Title phase after skipping Opening");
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

    // Start game via Accept -> DifficultySelect -> verify VeryEasy, Easy, Hard, VeryHard -> back to Normal
    game.key(dc4scene::Dc2dmMinigame::Key::Accept);
    if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::DifficultySelect) {
        return fail("shoot1 expected DifficultySelect after Title Accept");
    }
    game.key(dc4scene::Dc2dmMinigame::Key::Up); // Easy
    const float easy_dmg = game.player_damage_multiplier();
    const float easy_enm = game.enemy_multiplier();
    if (game.difficulty() != dc4scene::Dc1ShootMinigame::Difficulty::Easy ||
        easy_dmg < 1.49f || easy_enm > 0.76f) {
        return fail("shoot1 expected Easy difficulty with 1.5x player DMG & 0.75x enemy multiplier");
    }
    game.key(dc4scene::Dc2dmMinigame::Key::Up); // VeryEasy
    if (game.difficulty() != dc4scene::Dc1ShootMinigame::Difficulty::VeryEasy ||
        game.player_damage_multiplier() != easy_dmg || game.enemy_multiplier() != easy_enm) {
        return fail("shoot1 expected VeryEasy multipliers to match Easy");
    }
    game.key(dc4scene::Dc2dmMinigame::Key::Up); // Wraps to VeryHard
    const float vhard_dmg = game.player_damage_multiplier();
    const float vhard_enm = game.enemy_multiplier();
    if (game.difficulty() != dc4scene::Dc1ShootMinigame::Difficulty::VeryHard ||
        vhard_dmg > 0.81f || vhard_enm < 1.34f) {
        return fail("shoot1 expected VeryHard difficulty with 0.8x player DMG & 1.35x enemy multiplier");
    }
    game.key(dc4scene::Dc2dmMinigame::Key::Up); // Hard
    if (game.difficulty() != dc4scene::Dc1ShootMinigame::Difficulty::Hard ||
        game.player_damage_multiplier() != vhard_dmg || game.enemy_multiplier() != vhard_enm) {
        return fail("shoot1 expected VeryHard multipliers to match Hard");
    }
    game.key(dc4scene::Dc2dmMinigame::Key::Up); // Normal
    if (game.difficulty() != dc4scene::Dc1ShootMinigame::Difficulty::Normal) {
        return fail("shoot1 expected Normal difficulty");
    }
    game.key(dc4scene::Dc2dmMinigame::Key::Accept);
    if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::StageIntro) {
        return fail("shoot1 expected StageIntro after DifficultySelect Accept");
    }
    if (game.boss_max_hp() != 2500 || game.max_power() != 200 || game.power() != 100) {
        return fail("shoot1 expected authentic PC Normal stats (2500 HP, 100/200 energy)");
    }
    for (int i = 0; i < 60; ++i) game.update(45);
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

    // Trigger SP Giant Banana Shark (starts at 100 energy -> deals 500 DMG immediately!)
    game.pointer(0, 1200, 180); // kBtnSp
    game.pointer(1, 1200, 180);
    if (game.boss_hp() != initial_hp - 500 || game.accumulated_damage() < 500) {
        return fail("shoot1 expected SP Giant Banana Shark to deal 500 DMG & record damage accumulation");
    }
    for (int i = 0; i < 45; ++i) game.update(33); // Let SP finish & regen some energy

    // Toggle Manusia Pisang (Banana Suit) ON via kBtnSuit (x=1200, y=300) and verify energy drains
    for (int i = 0; i < 120; ++i) game.update(33); // Regen energy > 15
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
    const int hp_before_fire = game.boss_hp();
    game.pointer(0, 1200, 460);
    if (!game.firing()) return fail("shoot1 expected firing while FIRE held");
    for (int i = 0; i < 90; ++i) game.update(33);
    game.pointer(1, 1200, 460);
    if (game.boss_hp() >= hp_before_fire || game.score() <= 0) {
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
    if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::Opening) {
        return fail("shoot2 expected Opening phase on start");
    }

    // Opening -> Title -> DifficultySelect -> CharSelect -> PartnerSelect -> StageIntro
    game.key(dc4scene::Dc2dmMinigame::Key::Accept);
    if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::Title) {
        return fail("shoot2 expected Title after skipping Opening");
    }
    game.key(dc4scene::Dc2dmMinigame::Key::Accept);
    if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::DifficultySelect) {
        return fail("shoot2 expected DifficultySelect after Title Accept");
    }
    // Verify 5 difficulties scale multipliers identically to After Banana 1
    game.key(dc4scene::Dc2dmMinigame::Key::Up); // Easy
    if (game.difficulty() != dc4scene::Dc1ShootMinigame::Difficulty::Easy ||
        game.player_damage_multiplier() < 1.49f) {
        return fail("shoot2 expected Easy 1.50x player DMG multiplier");
    }
    game.key(dc4scene::Dc2dmMinigame::Key::Down); // Back to Normal
    game.key(dc4scene::Dc2dmMinigame::Key::Accept);
    if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::CharSelect) {
        return fail("shoot2 expected CharSelect after DifficultySelect");
    }
    // Use right-side DOWN button once -> Izumiko Mascot (1), then Left/Right -> Izumiko Human Outfit (4),
    // then DOWN -> Sakura (2)
    game.pointer(0, 1200, 300); game.pointer(1, 1200, 300);
    if (game.selected_character() != 1) return fail("shoot2 expected Izumiko Mascot (1)");
    game.key(dc4scene::Dc2dmMinigame::Key::Right);
    if (game.selected_character() != 4) return fail("shoot2 expected Izumiko Alt Outfit (4) after Right key");
    game.pointer(0, 1200, 300); game.pointer(1, 1200, 300);
    if (game.selected_character() != 2) return fail("shoot2 expected Sakura (2) selected via DOWN button");
    game.key(dc4scene::Dc2dmMinigame::Key::Accept);
    if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::PartnerSelect) {
        return fail("shoot2 expected PartnerSelect");
    }
    // Use right-side RIGHT button twice to pick Tomomiku (2)
    game.pointer(0, 1200, 300); game.pointer(1, 1200, 300);
    game.pointer(0, 1200, 300); game.pointer(1, 1200, 300);
    if (game.selected_partner() != 2) return fail("shoot2 expected Tomomiku selected via RIGHT button");
    game.key(dc4scene::Dc2dmMinigame::Key::Accept);
    if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::StageIntro) {
        return fail("shoot2 expected StageIntro");
    }
    for (int i = 0; i < 60; ++i) game.update(45);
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
            return fail("real DCWS banana expected opening BGM request");
        }
        g1.key(dc4scene::Dc2dmMinigame::Key::Accept); // Skip Opening -> Title
        g1.key(dc4scene::Dc2dmMinigame::Key::Accept); // Title -> DifficultySelect
        g1.key(dc4scene::Dc2dmMinigame::Key::Accept); // DifficultySelect -> StageIntro
        for (int i = 0; i < 60; ++i) g1.update(45);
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
        g2.key(dc4scene::Dc2dmMinigame::Key::Accept); // Skip Opening -> Title
        g2.key(dc4scene::Dc2dmMinigame::Key::Accept); // DifficultySelect
        g2.key(dc4scene::Dc2dmMinigame::Key::Accept); // CharSelect (queues Miharu voice)
        std::vector<uint8_t> vblob;
        if (!g2.take_voice_blob_request(&vblob) || vblob.empty()) {
            return fail("real DCSV dcshoot2 expected character voice blob from voice.dat");
        }
        g2.key(dc4scene::Dc2dmMinigame::Key::Accept); // PartnerSelect (queues Suginami voice)
        vblob.clear();
        if (!g2.take_voice_blob_request(&vblob) || vblob.empty()) {
            return fail("real DCSV dcshoot2 expected support partner voice blob from voice.dat");
        }
        g2.key(dc4scene::Dc2dmMinigame::Key::Right); // Koyomi voice
        vblob.clear();
        if (!g2.take_voice_blob_request(&vblob) || vblob.empty()) {
            return fail("real DCSV dcshoot2 expected Koyomi voice blob on highlight");
        }
        g2.key(dc4scene::Dc2dmMinigame::Key::Right); // Tomomiku voice
        vblob.clear();
        if (!g2.take_voice_blob_request(&vblob) || vblob.empty()) {
            return fail("real DCSV dcshoot2 expected Tomomiku voice blob on highlight");
        }
        g2.key(dc4scene::Dc2dmMinigame::Key::Accept); // Stage 1 Intro
        for (int i = 0; i < 60; ++i) g2.update(45);
        // Trigger Tomomiku Bomb -> verify bomb voice blob
        while (g2.take_voice_blob_request(&vblob)) {}
        g2.key(dc4scene::Dc2dmMinigame::Key::Next);
        vblob.clear();
        if (!g2.take_voice_blob_request(&vblob) || vblob.empty()) {
            return fail("real DCSV dcshoot2 expected support bomb voice blob");
        }
        std::vector<uint8_t> frame;
        g2.draw(nullptr, &frame);
        if (frame.size() != size_t(dc4scene::kScreenW) * dc4scene::kScreenH * 4) {
            return fail("real DCSV dcshoot2 frame size mismatch");
        }
    }
    return 0;
}

int test_custom_ranking_and_name_entry() {
    namespace fs = std::filesystem;
    const fs::path rank_file = fs::temp_directory_path() / "arisa32_dc1_shoot_custom_rank_test.txt";
    std::error_code ec;
    fs::remove(rank_file, ec);

    {
        dc4scene::Dc1ShootMinigame game;
        if (!game.start(dc4scene::Dc1ShootMinigame::Edition::AfterBanana1, "", rank_file.string(), 42)) {
            return fail("ranking test start failed");
        }
        using D = dc4scene::Dc1ShootMinigame::Difficulty;
        // Harder difficulties with strong scores rank higher than lower difficulties
        game.submit_ranking_entry(210000, 5, D::VeryEasy, "CASUAL"); // priority 105k (> default Normal 100k)
        game.submit_ranking_entry(140000, 5, D::Easy, "EASYPRO");    // priority 112k
        game.submit_ranking_entry(130000, 5, D::Normal, "NORMAL1");  // priority 130k
        game.submit_ranking_entry(120000, 5, D::Hard, "HARDACE");    // priority 162k
        game.submit_ranking_entry(110000, 5, D::VeryHard, "GODMODE");// priority 181.5k

        const auto& r = game.rankings();
        if (r.size() != 10) return fail("ranking test expected 10 entries (5 default + 5 submitted, scrollable up to 25)");
        if (r[0].name != "GODMODE" || r[0].difficulty != int(D::VeryHard)) {
            return fail("ranking test expected VeryHard 110k at #1");
        }
        if (r[1].name != "HARDACE" || r[1].difficulty != int(D::Hard)) {
            return fail("ranking test expected Hard 120k at #2");
        }
        if (r[2].name != "NORMAL1" || r[2].difficulty != int(D::Normal)) {
            return fail("ranking test expected Normal 130k at #3");
        }
        if (r[3].name != "EASYPRO" || r[3].difficulty != int(D::Easy)) {
            return fail("ranking test expected Easy 140k at #4");
        }
        if (r[4].name != "CASUAL" || r[4].difficulty != int(D::VeryEasy)) {
            return fail("ranking test expected VeryEasy 210k at #5");
        }

        // Verify Leaderboard (Ranking) supports UP/DOWN scrolling and stays read-only on row tap!
        game.key(dc4scene::Dc2dmMinigame::Key::Accept); // Skip Opening -> Title
        game.pointer(0, 1200, 500); // RANK
        game.pointer(1, 1200, 500);
        if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::Ranking) {
            return fail("ranking test expected Ranking phase");
        }
        game.pointer(0, 1200, 300); // DOWN scroll button
        game.pointer(1, 1200, 300);
        game.pointer(0, 1200, 210); // UP scroll button
        game.pointer(1, 1200, 210);
        if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::Ranking) {
            return fail("ranking test expected to stay in Ranking after UP/DOWN scroll");
        }
        game.pointer(0, 500, 160); // Tap Row #1 -> must NOT open NameEntry; returns to Title
        game.pointer(1, 500, 160);
        if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::Title) {
            return fail("ranking test expected read-only Ranking to return to Title on tap");
        }

        auto tap = [&](int x, int y) {
            game.pointer(0, x, y);
            game.pointer(1, x, y);
        };

        // 1. Test Indonesian/English Upper + Lowercase entry on end-of-run record
        dc4::set_language(dc4::Language::Indonesian);
        if (!game.begin_record_name_entry(150000, 5, D::VeryHard)) {
            return fail("ranking test expected VeryHard 150k to qualify for NameEntry");
        }
        if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::NameEntry) {
            return fail("ranking test expected NameEntry phase");
        }
        tap(700, 540); // CLEAR (action 2: x=618..804, y=512..570)
        tap(260, 360); // 'A' (row 2 col 0: x=230..306, y=338..386)
        tap(800, 200); // Switch to lowercase tab (tab 1 of 2: x=641..1044, y=182..220)
        tap(430, 360); // 'd' (row 2 col 2)
        tap(260, 360); // 'a' (row 2 col 0)
        tap(750, 415); // 'm' (row 3 col 6: x=722..798, y=392..440)
        tap(900, 540); // SAVE (action 3: x=812..1044, y=512..570)

        if (game.phase() != dc4scene::Dc1ShootMinigame::Phase::Ranking) {
            return fail("ranking test expected Ranking phase after SAVE");
        }
        if (game.rankings()[0].name != "Adam" || game.player_name() != "Adam") {
            return fail("ranking test expected mixed-case 'Adam' saved at #1");
        }

        // 2. Test Raw Japanese Hiragana + Dakuten + Kanji + Romaji mixed entry!
        dc4::set_language(dc4::Language::Japanese);
        if (!game.begin_record_name_entry(200000, 5, D::VeryHard)) {
            return fail("ranking test expected VeryHard 200k to qualify for JP NameEntry");
        }
        tap(700, 540); // CLEAR
        tap(670, 250); // Hiragana 'か' (row 0 col 5: x=640..716, y=230..278)
        tap(835, 470); // Dakuten '゛' (row 4 col 7: x=804..880, y=446..494) -> becomes 'が'!
        tap(700, 200); // Switch to Kanji tab (tab 2 of 4: x=642..839, y=182..220)
        tap(260, 250); // '美' (row 0 col 0)
        tap(345, 250); // '春' (row 0 col 1)
        tap(920, 200); // Switch to Romaji/Alnum tab (tab 3 of 4: x=848..1045, y=182..220)
        tap(260, 360); // 'A' (row 2 col 0)
        tap(260, 470); // Toggle 'abc' lowercase (row 4 col 0: x=230..306, y=446..494)
        tap(590, 415); // 'b' (row 3 col 4: x=558..634, y=392..440)
        tap(900, 540); // SAVE

        const std::string expected_jp = "\xe3\x81\x8c\xe7\xbe\x8e\xe6\x98\xa5" "Ab"; // "が美春Ab"
        if (game.rankings()[0].name != expected_jp || game.player_name() != expected_jp) {
            return fail("ranking test expected JP+Romaji mixed name saved at #1");
        }
    }

    // Reload from disk and confirm UTF-8 Japanese + Romaji name & difficulty persisted
    {
        dc4scene::Dc1ShootMinigame reloaded;
        if (!reloaded.start(dc4scene::Dc1ShootMinigame::Edition::AfterBanana1, "", rank_file.string(), 99)) {
            return fail("ranking reload start failed");
        }
        const std::string expected_jp = "\xe3\x81\x8c\xe7\xbe\x8e\xe6\x98\xa5" "Ab";
        if (reloaded.player_name() != expected_jp ||
            reloaded.rankings()[0].name != expected_jp ||
            reloaded.rankings()[1].name != "Adam" ||
            reloaded.rankings()[0].difficulty != int(dc4scene::Dc1ShootMinigame::Difficulty::VeryHard)) {
            return fail("ranking reload did not preserve UTF-8 JP/mixed-case custom names & difficulty");
        }
    }

    dc4::set_language(dc4::Language::Japanese);
    fs::remove(rank_file, ec);
    return 0;
}

void dump_visual_frames(const std::string& dump_dir) {
    namespace fs = std::filesystem;
    const std::string dcws_root = "F:/Games/DCWS/AdvData/banana/advdata";
    if (!fs::exists(dcws_root + "/st/init.bon")) return;
    fs::create_directories(dump_dir);

    dc4scene::FontRenderer font;
    if (!font.load("C:/Windows/Fonts/meiryo.ttc", 0, 24.0f)) {
        font.load("C:/Windows/Fonts/msgothic.ttc", 0, 24.0f);
    }

    dc4scene::Dc1ShootMinigame g;
    g.start(dc4scene::Dc1ShootMinigame::Edition::AfterBanana1, dcws_root, "", 7);
    std::vector<uint8_t> frame;
    using D = dc4scene::Dc1ShootMinigame::Difficulty;

    auto tap = [&](int x, int y) {
        g.pointer(0, x, y);
        g.pointer(1, x, y);
    };

    g.submit_ranking_entry(125000, 5, D::Hard, "\xe7\xbe\x8e\xe6\x98\xa5"); // 美春
    g.submit_ranking_entry(130000, 4, D::Normal, "Sakura");
    g.submit_ranking_entry(145000, 5, D::Easy, "\xe3\x81\x93\xe3\x81\xa8\xe3\x82\x8a"); // ことり
    g.submit_ranking_entry(210000, 5, D::VeryEasy, "Nemu");

    // 1. Raw JP Hiragana keyboard
    dc4::set_language(dc4::Language::Japanese);
    g.begin_record_name_entry(180000, 5, D::VeryHard);
    tap(700, 540); // CLEAR
    tap(670, 250); // か
    tap(835, 470); // ゛ -> が
    for (int i = 0; i < 12; ++i) g.update(33);
    g.draw(&font, &frame);
    write_ppm(fs::path(dump_dir) / "09_kb_jp_hiragana.ppm", frame);

    // 2. Raw JP Kanji keyboard
    tap(700, 200); // Kanji tab
    tap(260, 250); // 美
    tap(345, 250); // 春
    g.draw(&font, &frame);
    write_ppm(fs::path(dump_dir) / "10_kb_jp_kanji.ppm", frame);

    // 3. Raw JP Romaji lowercase keyboard
    tap(920, 200); // Romaji tab
    tap(260, 470); // Toggle lowercase 'abc'
    g.draw(&font, &frame);
    write_ppm(fs::path(dump_dir) / "11_kb_jp_romaji_lower.ppm", frame);

    // Save & capture Read-Only Ranking in Raw JP!
    tap(900, 540); // SAVE -> Phase::Ranking
    for (int i = 0; i < 12; ++i) g.update(33);
    g.draw(&font, &frame);
    write_ppm(fs::path(dump_dir) / "13_ranking_readonly_jp.ppm", frame);

    // 4. Indonesian Upper/Lower toggle keyboard
    dc4::set_language(dc4::Language::Indonesian);
    g.begin_record_name_entry(250000, 5, D::VeryHard);
    tap(800, 200); // Switch to lowercase tab
    for (int i = 0; i < 12; ++i) g.update(33);
    g.draw(&font, &frame);
    write_ppm(fs::path(dump_dir) / "12_kb_id_lower.ppm", frame);
}

void dump_ab2_visual_frames(const std::string& dump_dir) {
    namespace fs = std::filesystem;
    const std::string dcsv_root = "E:/Games/DCSV/AdvData/dcshoot2/advdata";
    if (!fs::exists(dcsv_root + "/st/init00.bon")) return;
    fs::create_directories(dump_dir);

    dc4scene::FontRenderer font;
    if (!font.load("C:/Windows/Fonts/meiryo.ttc", 0, 24.0f)) {
        font.load("C:/Windows/Fonts/msgothic.ttc", 0, 24.0f);
    }

    dc4::set_language(dc4::Language::Indonesian);
    dc4scene::Dc1ShootMinigame g;
    g.start(dc4scene::Dc1ShootMinigame::Edition::AfterBanana2, dcsv_root, "", 11);
    std::vector<uint8_t> frame;

    // 1. Opening crawl with multi-CG
    for (int i = 0; i < 180; ++i) g.update(33);
    g.draw(&font, &frame);
    write_ppm(fs::path(dump_dir) / "01_ab2_opening.ppm", frame);

    // 2. Title menu
    g.key(dc4scene::Dc2dmMinigame::Key::Accept);
    for (int i = 0; i < 12; ++i) g.update(33);
    g.draw(&font, &frame);
    write_ppm(fs::path(dump_dir) / "02_ab2_title.ppm", frame);

    // 3. Difficulty Select (pick VeryEasy so dump run stays alive to capture StageSelect!)
    g.key(dc4scene::Dc2dmMinigame::Key::Accept);
    g.key(dc4scene::Dc2dmMinigame::Key::Up); // Easy
    g.key(dc4scene::Dc2dmMinigame::Key::Up); // VeryEasy (infinite lives)
    for (int i = 0; i < 12; ++i) g.update(33);
    g.draw(&font, &frame);
    write_ppm(fs::path(dump_dir) / "03_ab2_difficulty.ppm", frame);

    // 4. Character Select: Izumiko Mascot (◀) & Izumiko Human Outfit (▶)
    g.key(dc4scene::Dc2dmMinigame::Key::Accept); // CharSelect (Miharu)
    g.key(dc4scene::Dc2dmMinigame::Key::Down);   // Izumiko Mascot (1)
    for (int i = 0; i < 12; ++i) g.update(33);
    g.draw(&font, &frame);
    write_ppm(fs::path(dump_dir) / "04a_ab2_izumiko_mascot.ppm", frame);

    g.key(dc4scene::Dc2dmMinigame::Key::Right);  // Izumiko Human Outfit (4)
    for (int i = 0; i < 12; ++i) g.update(33);
    g.draw(&font, &frame);
    write_ppm(fs::path(dump_dir) / "04b_ab2_izumiko_human.ppm", frame);

    // 5. Partner Select (Tomomiku)
    g.key(dc4scene::Dc2dmMinigame::Key::Accept);
    g.key(dc4scene::Dc2dmMinigame::Key::Right);
    g.key(dc4scene::Dc2dmMinigame::Key::Right);
    for (int i = 0; i < 12; ++i) g.update(33);
    g.draw(&font, &frame);
    write_ppm(fs::path(dump_dir) / "05_ab2_partner_select.ppm", frame);

    // 6. Stage 1 Intro (WEAKPOINT + calligraphy)
    g.key(dc4scene::Dc2dmMinigame::Key::Accept);
    for (int i = 0; i < 20; ++i) g.update(33);
    g.draw(&font, &frame);
    write_ppm(fs::path(dump_dir) / "06_ab2_stage_intro.ppm", frame);

    // 7. Gameplay HUD with Izumiko Human Outfit + Flush Top-Right PC Bomb Gauge!
    for (int i = 0; i < 55; ++i) g.update(45);
    g.pointer(0, 1200, 460); // Hold FIRE
    for (int i = 0; i < 40; ++i) g.update(33);
    g.draw(&font, &frame);
    write_ppm(fs::path(dump_dir) / "07_ab2_gameplay.ppm", frame);
    g.pointer(1, 1200, 460);

    // Trigger Stage 1 Clear -> verify StageSelect screen (Node 1 red, Node 3 Moe white!)
    for (int i = 0; i < 3; ++i) {
        g.key(dc4scene::Dc2dmMinigame::Key::Next); // Use Tomomiku bombs
        for (int j = 0; j < 45; ++j) g.update(33);
    }
    // Let stage time run out to trigger TimeOver -> StageSelect cleanly if boss still alive
    for (int i = 0; i < 2600 && g.phase() == dc4scene::Dc1ShootMinigame::Phase::Playing; ++i) g.update(45);
    for (int i = 0; i < 80 && g.phase() == dc4scene::Dc1ShootMinigame::Phase::TimeOver; ++i) g.update(45);
    if (g.phase() == dc4scene::Dc1ShootMinigame::Phase::StageClear) {
        for (int i = 0; i < 20; ++i) g.update(33);
        g.key(dc4scene::Dc2dmMinigame::Key::Accept);
    }
    if (g.phase() == dc4scene::Dc1ShootMinigame::Phase::StageSelect) {
        g.key(dc4scene::Dc2dmMinigame::Key::Down); // Highlight Node 3 (Moe!)
        for (int i = 0; i < 12; ++i) g.update(33);
        g.draw(&font, &frame);
        write_ppm(fs::path(dump_dir) / "09_ab2_stage_select.ppm", frame);
        g.key(dc4scene::Dc2dmMinigame::Key::Accept); // Enter Stage 5 (Moe!)
    }

    // 8. Scrollable Leaderboard with 6 character icons & UP/DOWN buttons
    using D = dc4scene::Dc1ShootMinigame::Difficulty;
    g.submit_ranking_entry(150000, 14, D::VeryHard, "IzumikoEX");
    g.submit_ranking_entry(120000, 12, D::Hard, "SakuraPro");
    g.key(dc4scene::Dc2dmMinigame::Key::Cancel); // Pause
    g.pointer(0, 640, 470); g.pointer(1, 640, 470); // Return Title
    g.key(dc4scene::Dc2dmMinigame::Key::Down); // Ranking option
    g.key(dc4scene::Dc2dmMinigame::Key::Accept); // Open Ranking
    for (int i = 0; i < 12; ++i) g.update(33);
    g.draw(&font, &frame);
    write_ppm(fs::path(dump_dir) / "08_ab2_ranking_scroll.ppm", frame);
}

} // namespace

int main(int argc, char** argv) {
    if (argc >= 3 && std::strcmp(argv[1], "--dump") == 0) {
        dump_visual_frames(argv[2]);
        return 0;
    }
    if (argc >= 3 && std::strcmp(argv[1], "--dump-ab2") == 0) {
        dump_ab2_visual_frames(argv[2]);
        return 0;
    }
    if (int rc = test_bon_codec()) return rc;
    if (int rc = test_shoot1_lifecycle()) return rc;
    if (int rc = test_shoot2_char_partner_flow()) return rc;
    if (int rc = test_custom_ranking_and_name_entry()) return rc;
    if (int rc = test_real_assets_smoke()) return rc;
    std::printf("dc1_shoot_minigame_test: OK\n");
    return 0;
}
