#include "arisa32/dcsv_circus_party_minigame.h"
#include "arisa32/dc1_minigame_help.h"
#include "arisa32/resource.h"
#include "arisa32/scene.h"
#include "../core/src/dcsv_forest_fruits.h"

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

constexpr int kIntroMs = 3670;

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
        if (g != CP::Game::HorrorDoor) {
            for (int i = 0; i < kIntroMs / 10; ++i) game.update(10);
        } else {
            for (int i = 0; i < 30; ++i) game.update(50);
        }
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

using Party = dc4scene::DcsvCircusPartyMinigame;
using Key = dc4scene::Dc2dmMinigame::Key;

static std::string circus_archive() {
    if (const char* path = std::getenv("ARISA32_DCSV_TCD")) return path;
    return "E:/Games/DCSV/AdvData/CircusPt/DATA.TCD";
}

static void tap(Party& game, int x, int y) {
    game.pointer(0, x, y);
    game.pointer(1, x, y);
}

static void advance_party(Party& game, int ms) {
    while (ms > 0) {
        const int step = ms < 17 ? ms : 17;
        game.update(step);
        ms -= step;
    }
}

static void test_jet_navigation() {
    Party game;
    CHECK(game.start(Party::Game::JetCoaster, "", "", 42));
    game.key(Key::Next);
    game.key(Key::Accept);
    game.key(Key::Cancel);
    CHECK(game.active() && !game.paused());
    game.key(Key::Previous);
    game.key(Key::Accept);
    advance_party(game, kIntroMs);
    CHECK(game.in_gameplay());
    game.key(Key::Cancel);
    game.key(Key::Previous);
    game.key(Key::Accept);
    CHECK(!game.in_gameplay() && !game.paused());
    game.key(Key::Cancel);
    CHECK(game.in_gameplay());
    const auto remaining = game.time_remaining_ms();
    tap(game, 80, 660);
    advance_party(game, 500);
    tap(game, 640, 650);
    CHECK(game.in_gameplay() && game.time_remaining_ms() == remaining);
    advance_party(game, 4000);
    CHECK(game.active() && !game.in_gameplay());
    tap(game, 640, 440);
    advance_party(game, kIntroMs);
    CHECK(game.in_gameplay() && game.time_remaining_ms() == remaining);
    advance_party(game, 4000);
    game.key(Key::Next);
    game.key(Key::Accept);
    CHECK(game.finished());

    CHECK(game.start(Party::Game::JetCoaster, "", "", 42));
    tap(game, 1190, 410);
    tap(game, 1190, 500);
    game.key(Key::Cancel);
    CHECK(game.active() && !game.paused());
    tap(game, 1190, 320);
    tap(game, 1190, 500);
    advance_party(game, kIntroMs);
    CHECK(game.in_gameplay());
    advance_party(game, 4000);
    tap(game, 640, 515);
    CHECK(game.finished());
    for (int y : {590, 44}) {
        CHECK(game.start(Party::Game::JetCoaster, "", "", 42));
        tap(game, y == 590 ? 520 : 1190, y);
        CHECK(game.finished());
    }
}

static void test_jet_help_focus() {
    const auto saved = dc4::get_language();
    dc4::set_language(dc4::Language::Indonesian);
    Party game;
    CHECK(game.start(Party::Game::JetCoaster, "", "", 42));
    tap(game, 80, 660);
    std::vector<uint8_t> close(1280 * 720 * 4), language(close);
    game.draw(nullptr, &close);
    game.key(Key::Next);
    game.draw(nullptr, &language);
    CHECK(close != language);
    game.key(Key::Accept);
    game.key(Key::Previous);
    game.draw(nullptr, &language);
    CHECK(close == language);
    game.key(Key::Right);
    game.key(Key::Accept);
    game.key(Key::Accept);
    advance_party(game, kIntroMs);
    CHECK(game.in_gameplay());
    dc4::set_language(saved);
}

static void load_circus_font(dc4scene::FontRenderer& font) {
    const auto path = fs::path(__FILE__).parent_path().parent_path() /
                      "android/app/src/main/assets/fonts/PretendardJP-Bold.ttf";
    CHECK(font.load(path.string(), 0, 22.0f));
}

static void test_circus_help_languages(Party::Game mode) {
    const std::string tcd = circus_archive();
    if (!fs::exists(tcd)) return;
    using Language = dc4::Language;
    const auto saved = dc4::get_language();
    dc4scene::FontRenderer font;
    load_circus_font(font);
    Party game;
    dc4::set_language(Language::Indonesian);
    CHECK(game.start(mode, tcd, "", 777));
    const auto render = [&]() {
        std::vector<uint8_t> frame(1280 * 720 * 4);
        game.draw(&font, &frame);
        return frame;
    };
    tap(game, 520, 510);
    const auto id = render();
    tap(game, 270, 60);
    const auto translated = render();
    constexpr size_t body = 1280 * 4 * 120;
    CHECK(std::memcmp(id.data() + body, translated.data() + body, body * 4) != 0);
    game.key(Key::Cancel);
    tap(game, 80, 660);
    CHECK(render() == id);
    game.key(Key::Cancel);

    for (auto language : {Language::English, Language::Japanese}) {
        dc4::set_language(language);
        tap(game, 520, 510);
        const auto page = render();
        const auto rgb = [&](int x, int y) {
            const auto* p = &page[(y * 1280 + x) * 4];
            return (p[0] << 16) | (p[1] << 8) | p[2];
        };
        if (language == Language::English) {
            CHECK(std::memcmp(page.data() + body, translated.data() + body, page.size() - body) == 0);
            CHECK(rgb(215, 50) == 0x141E3E); // No language switch on the English patch.
        } else {
            const int field = mode == Party::Game::JetCoaster ? 0x4269F7 : 0x0A8840;
            CHECK(rgb(500, 220) == 0xFFD446 && rgb(475, 335) == field);
            CHECK(rgb(640, 643) == 0x15238F && rgb(640, 660) == 0xDEA5CA);
        }
        game.key(Key::Right);
        game.key(Key::Next);
        CHECK(render() == page);
        game.key(Key::Accept);
        tap(game, 80, 660);
        CHECK(render() == page);
        game.key(Key::Cancel);
    }

    tap(game, 520, 430);
    advance_party(game, kIntroMs + 3780);
    const auto remaining = game.time_remaining_ms();
    for (auto language : {Language::Japanese, Language::English}) {
        dc4::set_language(language);
        tap(game, 80, 660);
        const auto page = render();
        advance_party(game, 1000);
        CHECK(!game.in_gameplay());
        tap(game, language == Language::Japanese ? 80 : 640, 660);
        CHECK(game.in_gameplay() && game.time_remaining_ms() == remaining);
        game.key(Key::Cancel);
        CHECK(game.paused());
        tap(game, 640, 580);
        CHECK(render() == page);
        game.key(Key::Cancel);
        CHECK(game.in_gameplay() && game.time_remaining_ms() == remaining);
    }
    dc4::set_language(saved);
}

static void test_jet_viewport_edges() {
    for (bool bottom_right : {false, true}) {
        Party game;
        CHECK(game.start(Party::Game::JetCoaster, "", "", 42));
        game.key(Key::Accept);
        advance_party(game, kIntroMs + 320);
        const int x = bottom_right ? 946 : 332;
        const int y = bottom_right ? 642 : 182;
        tap(game, x, y);
        advance_party(game, 420);
        game.pointer(Party::kSecondaryDown, x, y);
        advance_party(game, 280);
        CHECK(game.score() == 1);
        const int outside = bottom_right ? 1 : -1;
        tap(game, x + outside, y);
        game.pointer(Party::kSecondaryDown, x, y + outside);
        CHECK(game.score() == 1);
        advance_party(game, 420);
        CHECK(game.score() == 3);
    }
}

static void test_jet_thumb_controls() {
    for (bool bottom_right : {false, true}) {
        Party game;
        CHECK(game.start(Party::Game::JetCoaster, "", "", 42));
        game.key(Key::Accept);
        advance_party(game, kIntroMs + 320);
        tap(game, 1198, 524);
        advance_party(game, 420);
        tap(game, bottom_right ? 147 : 12, bottom_right ? 579 : 468);
        advance_party(game, 280);
        CHECK(game.score() == 1);
        tap(game, 1190, 390); // Former ZOOM position.
        tap(game, 80, 580);
        tap(game, 80, 633);
        CHECK(game.in_gameplay() && game.score() == 1);
        tap(game, 80, 634);
        CHECK(!game.in_gameplay());
        game.key(Key::Cancel);
        advance_party(game, 420);
        CHECK(game.score() == 3);
    }
}

static void test_jet_timing_and_input() {
    const fs::path save = fs::temp_directory_path() / "arisa32_jet_timing.dat";
    fs::remove(save);
    Party game;
    CHECK(game.start(Party::Game::JetCoaster, "", save.string(), 42));
    game.pointer(0, 520, 430);
    game.pointer(1, 520, 430);
    advance_party(game, 600);
    game.key(Key::Cancel);
    CHECK(game.paused());
    game.pointer(0, 640, 580);
    game.pointer(1, 640, 580);
    advance_party(game, 5000);
    game.key(Key::Accept);
    CHECK(!game.paused() && !game.in_gameplay());
    advance_party(game, kIntroMs - 601);
    CHECK(!game.in_gameplay());
    game.update(1);
    CHECK(game.in_gameplay());
    // The short test course has white at 320..529 ms and red at 740..949 ms.
    advance_party(game, 319);
    game.key(Key::Accept);
    CHECK(game.score() == 0);
    game.update(1);
    game.pointer(Party::kSecondaryDown, 640, 360);
    game.pointer(0, 340, 200);
    game.pointer(1, 340, 200);
    game.key(Key::Cancel);
    const auto remaining = game.time_remaining_ms();
    advance_party(game, 1000);
    CHECK(game.time_remaining_ms() == remaining);
    CHECK(game.score() == 0);
    game.key(Key::Cancel);
    advance_party(game, 420);
    tap(game, 80, 524);
    advance_party(game, 279);
    CHECK(game.score() == 0);
    game.update(1);
    CHECK(game.score() == 1);
    game.pointer(0, 640, 100);
    game.pointer(Party::kSecondaryDown, 320, 360);
    CHECK(game.score() == 1);
    // A miss subtracts immediately without cancelling the pending ZOOM.
    game.key(Key::Right);
    CHECK(game.score() == 0);
    advance_party(game, 419);
    CHECK(game.score() == 0);
    game.update(1);
    CHECK(game.score() == 2);
    game.key(Key::Accept);
    CHECK(game.score() == 2);
    advance_party(game, 1000);
    CHECK(!game.in_gameplay());
    CHECK(!game.cleared_this_run());
    CHECK(Party::load_persistent_state(save.string()).high_score[0] == 2);
    fs::remove(save);
}

static void test_jet_recording() {
    const std::string tcd = circus_archive();
    if (!fs::exists(tcd)) return;
    Party game;
    CHECK(game.start(Party::Game::JetCoaster, tcd, "", 777));
    std::vector<uint8_t> frame(1280 * 720 * 4), title(frame);
    game.draw(nullptr, &title);
    for (int y : {430, 510, 590}) {
        game.pointer(2, 520, y);
        game.draw(nullptr, &frame);
        CHECK(frame != title);
        game.pointer(2, 640, 240);
        game.draw(nullptr, &frame);
        CHECK(frame == title);
    }
    game.key(Key::Accept);
    advance_party(game, kIntroMs + 2500);
    // At 30 degrees the two riders change pose 10 ms apart. Sample an opaque
    // pixel in each sprite while the offsets stay fixed through this turn.
    const auto red = [&](int x, int y) { return frame[(y * 1280 + x) * 4]; };
    game.draw(nullptr, &frame);
    CHECK(red(646, 371) > 240 && red(565, 412) > 240);
    game.update(10);
    game.draw(nullptr, &frame);
    CHECK(red(646, 371) < 10 && red(565, 412) > 240);
    game.update(10);
    game.draw(nullptr, &frame);
    CHECK(red(646, 371) < 10 && red(565, 412) < 10);

    // A plausible input sequence for the ten effects in the recording. The
    // shots at frames 634 and 815 use the last visible tick inside the target.
    int now = 2520;
    const auto shoot = [&](int ms) {
        advance_party(game, ms - now);
        now = ms;
        tap(game, 640, 360);
    };
    shoot(3610);
    CHECK(game.score() == 0);
    int points = 0;
    for (int ms : {4860, 5950, 8720, 12220, 14720, 19310}) {
        shoot(ms);
        advance_party(game, 699);
        CHECK(game.score() == points);
        game.update(1);
        now += 700;
        ++points;
        CHECK(game.score() == points);
    }
    for (int ms : {21000, 22530, 23390}) {
        shoot(ms);
        --points;
        CHECK(game.score() == points);
    }
    advance_party(game, 24900 - now);
    CHECK(game.score() == 3 && game.in_gameplay());
}

static void test_real_jet_route() {
    const std::string tcd = circus_archive();
    if (!fs::exists(tcd)) return;
    const fs::path save = fs::temp_directory_path() / "arisa32_jet_route.dat";
    fs::remove(save);
    Party game;
    CHECK(game.start(Party::Game::JetCoaster, tcd, save.string(), 777));
    game.key(Key::Accept);
    advance_party(game, kIntroMs);
    CHECK(game.in_gameplay());
    CHECK(game.time_remaining_ms() == 124400);
    advance_party(game, 3679);
    game.key(Key::Accept);
    game.update(1);
    game.pointer(0, 940, 635);
    game.pointer(1, 940, 635);
    advance_party(game, 699);
    CHECK(game.score() == 0);
    game.update(1);
    CHECK(game.score() == 1);
    advance_party(game, 4830 - 4380);
    game.pointer(0, 1190, 520);
    game.pointer(1, 1190, 520);
    game.key(Key::Accept);
    CHECK(game.score() == 0);
    advance_party(game, 700);
    CHECK(game.score() == 1);
    game.key(Key::Accept);
    CHECK(game.score() == 0);
    advance_party(game, 20880 - 5530);
    game.pointer(Party::kSecondaryDown, 640, 360);
    advance_party(game, 700);
    CHECK(game.score() == 2);
    advance_party(game, 105000);
    CHECK(!game.in_gameplay() && !game.cleared_this_run());

    fs::remove(save);
}

// Input trace in milliseconds from motion start. Negative times use right-click.
static int play_jet_trace(Party& game, int goal) {
    constexpr int shots[] = {
        3780,4830,5880,8670,12190,14680,19300,-20960,-23280,24670,26330,-27490,28270,-30050,
        32640,33240,-34360,35020,36060,-36740,-37450,38610,39300,39960,-41000,-41680,42790,
        -43450,44490,45170,-46280,46930,-47970,48660,49770,50420,51190,52270,52550,-52970,
        -53260,53850,-54610,59390,-60920,61610,62270,-62890,63460,-63910,-64140,66750,-68060,
        69070,72790,-74340,77720,-78080,79340,-80520,-81190,83330,83780,-84230,-84680,85270,
        85990,-86710,-87440,88020,-88470,-88920,89370,-89960,-90690,91410,-92130,92720,93190,
        93420,97410,-98020,-98610,99180,99750,-101480,-101650,102330,-102500,-103270,-104370,
        106160,-107690,-107950,108200,109650,-109840,-110360,110900,111080,112790,-114580,
        115600,-115940,-116540,117050,117480,-117990,122720,122890,-123050,123210,-123380,
        -123540,123790,-123950
    };
    int now = 0, points = 0;
    for (int shot : shots) {
        const int value = shot < 0 ? 2 : 1;
        if (points + value > goal) continue;
        advance_party(game, std::abs(shot) - now);
        now = std::abs(shot);
        CHECK(game.in_gameplay());
        game.key(shot < 0 ? Key::Right : Key::Accept);
        points += value;
    }
    CHECK(points == goal);
    return now;
}

static void test_jet_results() {
    const std::string tcd = circus_archive();
    if (!fs::exists(tcd)) return;
    const fs::path save = fs::temp_directory_path() / "arisa32_jet_results.dat";
    fs::remove(save);
    Party game;
    CHECK(game.start(Party::Game::JetCoaster, tcd, save.string(), 777));
    for (int goal : {59, 60, 119, 120, 168, 0}) {
        game.key(Key::Accept);
        advance_party(game, kIntroMs);
        const int now = play_jet_trace(game, goal);
        advance_party(game, 125000 - now);
        CHECK(game.score() == goal);
        CHECK(game.in_gameplay() == (goal >= 120));
        advance_party(game, 3800);
        CHECK(game.in_gameplay() == (goal >= 120));
        advance_party(game, 100);
        CHECK(!game.in_gameplay());
        CHECK(game.cleared_this_run() == (goal >= 60));
        const auto state = Party::load_persistent_state(save.string());
        CHECK(state.cleared[0] == (goal != 59));
        CHECK(state.high_score[0] == (goal == 0 ? 168 : goal));
        CHECK(!state.cleared[1] && !state.cleared[2]);
        Party::PcmRequest req;
        while (game.take_audio_request(&req)) CHECK(!req.pcm.empty());
    }
    fs::remove(save);
}

static void test_jet_track_audio() {
    const std::string tcd = circus_archive();
    if (!fs::exists(tcd)) return;
    using Effect = Party::PcmRequest::Effect;
    Party game;
    CHECK(game.start(Party::Game::JetCoaster, tcd, "", 777));
    Party::PcmRequest req;
    CHECK(game.take_audio_request(&req) && req.is_bgm && req.loop);
    game.key(Key::Accept);
    CHECK(game.take_stop_bgm_request());
    advance_party(game, 299);
    CHECK(!game.take_audio_request(&req));
    game.update(1);
    CHECK(game.take_audio_request(&req) && !req.is_bgm && !req.loop && !req.pcm.empty());
    advance_party(game, kIntroMs - 301);
    CHECK(!game.take_audio_request(&req));
    game.update(1);
    CHECK(game.take_audio_request(&req) && req.is_bgm && req.loop);
    CHECK(game.take_audio_request(&req) && req.effect == Effect::Launch && !req.loop);
    CHECK(game.take_audio_request(&req) && req.effect == Effect::Wheels && req.loop);
    const auto low = req.pcm;
    CHECK(!low.empty() && !game.take_audio_request(&req));

    for (bool help : {false, true}) {
        if (help) tap(game, 80, 660);
        else game.key(Key::Cancel);
        CHECK(game.take_audio_request(&req) && req.effect == Effect::StopWheels);
        advance_party(game, 600);
        CHECK(!game.take_audio_request(&req));
        game.key(Key::Cancel);
        CHECK(game.take_audio_request(&req) && req.effect == Effect::Wheels && req.pcm == low);
    }

    int joints = 0;
    std::vector<int> changes;
    std::vector<int16_t> mid, high;
    for (int ms = 10; ms <= 124400; ms += 10) {
        game.update(10);
        if (ms == 3780 || ms == 4100) {
            game.key(Key::Accept);
            CHECK(game.take_audio_request(&req) && req.effect == Effect::Photo && !req.loop);
        }
        while (game.take_audio_request(&req)) {
            if (req.effect == Effect::StopWheels) {
                CHECK(ms == 124400);
                changes.push_back(ms);
                continue;
            }
            CHECK(!req.is_bgm && !req.pcm.empty());
            if (req.effect == Effect::RailJoint) {
                CHECK(!req.loop);
                if (joints == 0) CHECK(ms == 220);
                ++joints;
                continue;
            }
            CHECK(req.effect == Effect::Wheels && req.loop);
            changes.push_back(ms);
            if (ms == 14390) mid = req.pcm;
            if (ms == 97110) high = req.pcm;
            if (ms == 17380 || ms == 26330 || ms == 55850) CHECK(req.pcm == low);
            else if (ms == 97110 || ms == 110800) CHECK(req.pcm == high);
            else CHECK(req.pcm == mid);
        }
    }
    const std::vector<int> expected{14390, 17380, 22240, 26330, 27980, 55850,
                                    59860, 97110, 110140, 110800, 124400};
    CHECK(changes == expected && joints == 1015);
    CHECK(low != mid && mid != high && high != low);
    CHECK(game.take_stop_bgm_request());
}
namespace forest = dc4scene::forest;

static void test_forest_layouts() {
    int counts[13]{};
    int rivers = 0;
    for (unsigned seed = 1; seed <= 256; ++seed) {
        forest::Round f(seed);
        CHECK(f.count == 8 || f.count == 9 || f.count == 12);
        ++counts[f.count];
        int trees = 0, grass = 0, water = 0;
        for (int i = 0; i < f.count; ++i) {
            const auto& s = f.spots[i];
            CHECK(s.cell >= 0 && s.cell < 12 && f.cells[s.cell] == i);
            const int dx = s.x - (144 + 128 * (s.cell % 4));
            const int dy = s.y - (152 + 128 * (s.cell / 4));
            CHECK(dx >= 0 && dy >= 0 && dx <= 4 && dy <= 4);
            CHECK(f.hit(s.x + 64, s.y + 82) == i);
            if (s.kind < forest::LowGrass) ++trees;
            else if (s.kind < forest::River) ++grass;
            else ++water;
            if (s.kind == forest::River) {
                CHECK(dx == 0 && dy == 0 && s.cell == f.spots[0].cell + i && i < 4);
                rivers |= 1 << (s.cell / 4);
            }
        }
        CHECK(trees == 4 && grass == 4 && water == f.count - 8);
        CHECK(f.hit(120, 240) == -1 && f.hit(385, 145) == -1);
        if (f.count == 9) CHECK(f.spots[0].kind == forest::Lake);
    }
    CHECK(counts[8] && counts[9] && counts[12] && rivers == 7);
}

static void test_forest_gathering() {
    constexpr int points[] = {10, 15, 15, 10, 20, 30, 100, 50, -20, -10};
    for (int i = 0; i < 10; ++i) CHECK(forest::kPoints[i] == points[i]);
    forest::Round f(9781);
    for (int i = 0; i < forest::KindCount; ++i) {
        forest::Spot s;
        s.kind = forest::Kind(i);
        const auto& rule = forest::kRules[i];
        CHECK(!s.contains(0, rule.top - 1) && s.contains(0, rule.top));
        CHECK(s.contains(127, rule.top + rule.height - 1) && !s.contains(128, rule.top));
        CHECK(!s.contains(127, rule.top + rule.height));
        s.age = rule.check_from;
        for (int j = 0; j < 4; ++j) {
            CHECK(!s.too_fast() && !s.too_fast());
            s.age += 3;
        }
        CHECK(f.player_item(s) == (i >= forest::River ? 9 : 8));
        s.age = rule.check_from + rule.window + 3;
        CHECK(!s.too_fast());
        s.active = 1;
        s.tick(false);
        CHECK(s.frame() == 6 && s.cooldown == rule.cooldown);
        s.tick(true);
        CHECK(s.cooldown == rule.cooldown);
        for (int j = 0; j < rule.cooldown; ++j) s.tick(false);
        CHECK(!s.cooldown && s.frame() == 3);
        for (int j = 0; j < 6; ++j) s.tick(false);
        CHECK(s.frame() == 0);
    }
    f.player.current = 0;
    f.spots[0].kind = forest::FlatTree;
    f.spots[0].active = 200;
    for (int j = 0; j < 5; ++j) {
        f.ticks = j;
        f.spots[0].age = 50 + j;
        f.click(0);
        f.click(0);
        CHECK(int(f.pickups.size()) == j + 1);
        const int item = f.pickups.back().item;
        CHECK(j == 4 ? item == 8 : item == 0 || item == 7);
    }
    int sum = 0;
    for (const auto& p : f.pickups) sum += points[p.item];
    CHECK(f.score == sum);
    f.spots[0].deplete();
    ++f.ticks;
    f.click(0);
    CHECK(f.score == sum);
    f.score = 0;
    f.collect(f.spots[0], 8, false);
    CHECK(f.score == -20);
    f.collect(f.spots[0], 6, true);
    CHECK(f.rival_score == 100 && f.score == -20);
    f.miharu.move(0, f.spots[0]);
    for (int j = 0; j < 150 && !f.jam; ++j) f.tick();
    CHECK(f.jam == 30 && f.spots[0].active == 50);
}

static void tap_spot(Party& game, const forest::Spot& s) {
    tap(game, 160 + (s.x + 64) * 6 / 5, (s.y + 82) * 6 / 5);
}

static void test_forest_round() {
    const auto save = fs::temp_directory_path() / "arisa32_forest_round.dat";
    std::error_code ec;
    fs::remove(save, ec);
    constexpr unsigned seed = 7721u;
    Party game;
    CHECK(game.start(Party::Game::ForestRun, "", save.string(), seed));
    tap(game, 481, 292);
    advance_party(game, 4000);
    CHECK(!game.in_gameplay());
    tap(game, 520, 430);
    advance_party(game, kIntroMs - 1);
    CHECK(!game.in_gameplay() && game.time_remaining_ms() == 30000);
    game.update(1);
    CHECK(game.in_gameplay());
    forest::Round reference(seed);
    const auto& target = reference.spots[reference.count - 8];
    tap_spot(game, target);
    tap_spot(game, reference.spots[reference.count - 1]);
    advance_party(game, 700);
    CHECK(game.score() == 0);
    tap_spot(game, target);
    CHECK(game.score() == 10 || game.score() == 15 || game.score() == 50);
    const int first = game.score();
    tap(game, 80, 660);
    advance_party(game, 2000);
    CHECK(!game.in_gameplay() && game.time_remaining_ms() == 29300);
    game.key(Key::Cancel);
    game.update(10);
    game.key(Key::Accept);
    CHECK(game.score() > first);
    const int second = game.score();
    game.pointer(0, 1110, 600);
    advance_party(game, 800);
    game.pointer(1, 1110, 600);
    CHECK(game.score() == second);
    advance_party(game, 28489);
    CHECK(game.in_gameplay() && game.time_remaining_ms() == 10);
    game.update(1);
    CHECK(!game.in_gameplay() && game.time_remaining_ms() == 0 && !game.cleared_this_run());
    CHECK(Party::load_persistent_state(save.string()).high_score[1] == second);
    advance_party(game, 7500);
    game.key(Key::Accept);
    advance_party(game, kIntroMs);
    CHECK(game.in_gameplay() && game.score() == 0 && game.time_remaining_ms() == 30000);
    game.key(Key::Cancel);
    game.key(Key::Down);
    game.key(Key::Accept);
    CHECK(game.finished());
    fs::remove(save, ec);
}

static int pick_tree(const forest::Round& f) {
    int best = -1, value = -10000;
    for (int i = 0; i < f.count; ++i) {
        const auto& s = f.spots[i];
        if (s.kind > forest::RoundTree || s.cooldown) continue;
        if (f.player.current == i) return i;
        const int rank = (s.kind == forest::RoundTree ? 800 : 0) -
                         std::abs(s.x - f.player.x()) - std::abs(s.y - f.player.y());
        if (rank > value) { value = rank; best = i; }
    }
    return best;
}

static void play_forest_round(Party& game, unsigned seed, int period, int expected, int rival) {
    game.key(Key::Accept);
    advance_party(game, kIntroMs);
    forest::Round f(seed);
    for (int i = 0; i < forest::kTicks; ++i) {
        if (i % period == 0) {
            const int id = pick_tree(f);
            if (id >= 0) tap_spot(game, f.spots[id]);
            f.click(id);
        }
        f.tick();
        game.update(10);
    }
    CHECK(f.score == expected && f.rival_score == rival);
    CHECK(game.score() == expected && game.cleared_this_run() == (expected > rival));
}

static void test_forest_results() {
    const auto save = fs::temp_directory_path() / "arisa32_forest_results.dat";
    std::error_code ec;
    fs::remove(save, ec);
    Party game;
    CHECK(game.start(Party::Game::ForestRun, "", save.string(), 220));
    play_forest_round(game, 220, 48, 580, 550);
    auto result = Party::load_persistent_state(save.string());
    CHECK(result.cleared[1] && result.high_score[1] == 580);
    advance_party(game, 7400);
    game.key(Key::Accept);
    advance_party(game, kIntroMs);
    CHECK(game.in_gameplay());
    Party tie;
    CHECK(tie.start(Party::Game::ForestRun, "", save.string(), 104));
    play_forest_round(tie, 104, 35, 1020, 1020);
    result = Party::load_persistent_state(save.string());
    CHECK(result.cleared[1] && result.high_score[1] == 1020);
    advance_party(tie, 7100);
    tie.key(Key::Accept);
    advance_party(tie, kIntroMs);
    CHECK(tie.in_gameplay());
    fs::remove(save, ec);
}

static void test_real_dcsv_tcd2_assets() {
    const std::string tcd = circus_archive();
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

        CP::PcmRequest req;
        CHECK(game.take_audio_request(&req) && req.is_bgm && req.loop && !req.pcm.empty());
        CHECK(req.rate == 22050 && req.channels == 1);
        const auto title = std::move(req.pcm);
        CHECK(!game.take_audio_request(&req));
        game.key(Key::Down);
        game.key(Key::Accept);
        game.key(Key::Cancel);
        while (game.take_audio_request(&req)) CHECK(!req.is_bgm);
        CHECK(!game.take_stop_bgm_request());
        game.key(Key::Up);
        game.key(Key::Accept);
        CHECK(game.take_stop_bgm_request() == (g != CP::Game::HorrorDoor));
        if (g != CP::Game::HorrorDoor) advance_party(game, kIntroMs);
        int bgm_count = 0;
        int se_count = 0;
        while (game.take_audio_request(&req)) {
            CHECK(!req.pcm.empty());
            CHECK(req.rate == 22050);
            if (req.is_bgm) {
                CHECK(req.loop && req.pcm == title);
                ++bgm_count;
            } else ++se_count;
        }
        CHECK(bgm_count == 1);
        CHECK(se_count >= 1);

        // Advance into gameplay and draw
        if (g == CP::Game::HorrorDoor) {
            for (int i = 0; i < 30; ++i) game.update(50);
        }
        CHECK(game.in_gameplay());
        game.draw(nullptr, &frame);
        if (g == CP::Game::ForestRun) {
            advance_party(game, game.time_remaining_ms());
            CHECK(game.take_stop_bgm_request());
            while (game.take_audio_request(&req)) CHECK(!req.is_bgm);
            game.key(Key::Cancel);
            CHECK(game.active() && game.take_audio_request(&req));
            CHECK(req.is_bgm && req.loop && req.pcm == title);
            game.key(Key::Cancel);
            CHECK(!game.active() && game.take_stop_bgm_request());
        }
    }
    fs::remove(tmp, ec);
}

static void test_horror_door_hit_blow_and_history() {
    using CP = dc4scene::DcsvCircusPartyMinigame;
    const std::string tcd = circus_archive();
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

static void dump_circus_screens(const fs::path& dir) {
    using CP = dc4scene::DcsvCircusPartyMinigame;
    const std::string tcd = circus_archive();
    if (!fs::exists(tcd)) return;
    fs::create_directories(dir);

    dc4scene::FontRenderer font;
    load_circus_font(font);

    const fs::path tmp = fs::temp_directory_path() / "arisa32_circuspt_dump.dat";
    std::error_code ec;
    fs::remove(tmp, ec);

    std::vector<uint8_t> frame(1280 * 720 * 4, 0);

    dc4::set_language(dc4::Language::Indonesian);
    {
        Party game;
        CHECK(game.start(Party::Game::JetCoaster, tcd, tmp.string(), 7777u));
        const auto capture = [&](const char* name) {
            game.draw(&font, &frame);
            write_ppm(dir / name, frame);
        };
        capture("jet_title.ppm");
        game.pointer(2, 520, 430);
        capture("jet_start.ppm");
        game.pointer(0, 520, 510);
        game.pointer(1, 520, 510);
        capture("jet_help_id.ppm");
        tap(game, 270, 60);
        capture("jet_help_en.ppm");
        game.key(Key::Cancel);
        dc4::set_language(dc4::Language::English);
        tap(game, 80, 660);
        capture("jet_help_en_only.ppm");
        game.key(Key::Cancel);
        dc4::set_language(dc4::Language::Japanese);
        tap(game, 520, 510);
        capture("jet_help_jp.ppm");
        game.key(Key::Cancel);
        dc4::set_language(dc4::Language::Indonesian);
        game.pointer(0, 520, 430);
        game.pointer(1, 520, 430);
        advance_party(game, 900);
        capture("jet_ready.ppm");
        advance_party(game, 1900);
        capture("jet_go.ppm");
        advance_party(game, kIntroMs - 2800);
        int now = 0;
        const auto at = [&](int when, const char* name) {
            advance_party(game, when - now);
            now = when;
            capture(name);
        };
        at(100, "jet_flat.ppm");
        game.key(Key::Cancel);
        capture("jet_pause.ppm");
        game.key(Key::Accept);
        at(2270, "jet_turn.ppm");
        at(3780, "jet_white.ppm");
        game.key(Key::Accept);
        at(3890, "jet_nice.ppm");
        at(4280, "jet_nice_score.ppm");
        at(20880, "jet_zoom.ppm");
        game.key(Key::Accept);
        at(20960, "jet_miss.ppm");
        game.key(Key::Right);
        at(27490, "jet_inverted.ppm");
        at(125100, "jet_result.ppm");
        game.key(Key::Accept);
        advance_party(game, kIntroMs);
        now = play_jet_trace(game, 168);
        at(125400, "jet_fireworks.ppm");
        at(129000, "jet_best.ppm");
    }
    {
        Party game;
        constexpr unsigned seed = 7721;
        CHECK(game.start(Party::Game::ForestRun, tcd, tmp.string(), seed));
        const auto capture = [&](const char* name) {
            game.draw(&font, &frame);
            write_ppm(dir / name, frame);
        };
        capture("forest_title.ppm");
        game.pointer(2, 520, 510);
        capture("forest_hover.ppm");
        for (auto language : {dc4::Language::Indonesian, dc4::Language::English, dc4::Language::Japanese}) {
            dc4::set_language(language);
            tap(game, 520, 510);
            capture(language == dc4::Language::Japanese ? "forest_help_jp.ppm" :
                    language == dc4::Language::English ? "forest_help_en.ppm" : "forest_help_id.ppm");
            game.key(Key::Cancel);
        }
        dc4::set_language(dc4::Language::Indonesian);
        tap(game, 520, 430);
        advance_party(game, 950);
        capture("forest_ready.ppm");
        advance_party(game, 1900);
        capture("forest_go.ppm");
        advance_party(game, kIntroMs - 2850);
        capture("forest_field.ppm");
        forest::Round board(seed);
        const auto& target = board.spots[board.count - 8];
        tap_spot(game, target);
        advance_party(game, 180);
        capture("forest_run.ppm");
        advance_party(game, 520);
        tap_spot(game, target);
        advance_party(game, 120);
        capture("forest_get.ppm");
        advance_party(game, 30000 - 820 + 1350);
        capture("forest_time_over.ppm");
        advance_party(game, 2900);
        capture("forest_result.ppm");
        advance_party(game, 3500);
        capture("forest_return.ppm");
    }
    for (const bool tie : {false, true}) {
        Party game;
        const unsigned seed = tie ? 104 : 220;
        CHECK(game.start(Party::Game::ForestRun, tcd, tmp.string(), seed));
        if (tie) play_forest_round(game, seed, 35, 1020, 1020);
        else play_forest_round(game, seed, 48, 580, 550);
        advance_party(game, 4500);
        game.draw(&font, &frame);
        write_ppm(dir / (tie ? "forest_draw.ppm" : "forest_win.ppm"), frame);
    }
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
        dump_circus_screens(argv[2]);
        std::cout << "dumped screens to " << argv[2] << "\n";
        return 0;
    }
    test_persistence_roundtrip();
    test_help_language_policy();
    test_all_three_modes_and_pause_regression();
    test_jet_navigation();
    test_jet_help_focus();
    test_circus_help_languages(Party::Game::JetCoaster);
    test_circus_help_languages(Party::Game::ForestRun);
    test_forest_layouts();
    test_forest_gathering();
    test_forest_round();
    test_forest_results();
    test_jet_viewport_edges();
    test_jet_thumb_controls();
    test_jet_timing_and_input();
    test_jet_recording();
    test_real_jet_route();
    test_jet_results();
    test_jet_track_audio();
    test_real_dcsv_tcd2_assets();
    test_horror_door_hit_blow_and_history();
    std::cout << "dcsv_circus_party_minigame_test passed\n";
    return 0;
}
