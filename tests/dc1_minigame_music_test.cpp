#include "arisa32/resource.h"
#include "arisa32/scene.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <iterator>

namespace {
namespace fs = std::filesystem;
using Key = dc4scene::Dc2dmMinigame::Key;
using Scene = dc4scene::SceneRunner;

#define CHECK(value) do { if (!(value)) { \
    std::cerr << "Failed at " << __LINE__ << ": " #value "\n"; std::exit(1); \
} } while (0)

double duration(const fs::path& file) {
    dc4::AudioEngine reference;
    CHECK(reference.play_bgm_file(dc4::resolve_asset(file.string())));
    return reference.channel_duration_seconds(0);
}

void check_loop(dc4::AudioEngine& mixer, double seconds) {
    std::cout << "BGM " << mixer.channel_duration_seconds(0) << " s, expected " << seconds << " s\n";
    CHECK(mixer.channel_playing(0));
    CHECK(std::abs(mixer.channel_duration_seconds(0) - seconds) < 0.001);
    int16_t buffer[2048]{};
    CHECK(mixer.seek_channel_seconds(0, 1.0));
    mixer.render_pcm(buffer, 1024);
    CHECK(std::any_of(std::begin(buffer), std::end(buffer), [](int16_t sample) { return sample != 0; }));
    CHECK(mixer.seek_channel_seconds(0, seconds - 0.005));
    mixer.render_pcm(buffer, 1024);
    CHECK(mixer.channel_playing(0) && mixer.channel_position_seconds(0) < 0.1);
}

void advance(Scene& scene) {
    for (int i = 0; i < 12 && !scene.minigame_active(); ++i) {
        scene.advance_to_next_text();
        if (!scene.last_error().empty()) std::cerr << scene.last_error() << '\n';
        CHECK(scene.last_error().empty());
        if (!scene.waiting_for_time() || scene.minigame_active()) break;
        scene.update(1000);
        if (!scene.script_ready()) break;
    }
}

void check_menu(const fs::path& root, bool summer) {
    CHECK(dc4::configure_resources(root.string()));
    const auto parent = duration(root / (summer ? "MUSIC/38.pcm" : "MUSIC/15.pcm"));
    const auto banana = duration(root / (summer ? "dcshoot2/advdata/music/05.pcm" : "banana/advdata/music/05.pcm"));
    const char* menu = summer ? "minigame" : "mainmenu";
    dc4::AudioEngine mixer;
    mixer.set_user_volume(dc4::AudioGroup::Se, 0);
    mixer.set_user_volume(dc4::AudioGroup::Voice, 0);
    Scene scene(root.string());
    scene.set_audio(&mixer, nullptr);
    scene.set_animation_enabled(false);
    scene.set_effects_enabled(false);
    CHECK(scene.load_script((root / "MES/MAIN.mes").string(), menu));
    advance(scene);
    check_loop(mixer, parent);
    struct Minigame {
        const char* label;
        double seconds;
        bool has_opening;
    };
    // The three Circus Party tracks in DATA.TCD contain mono 16-bit PCM at 22050 Hz.
    constexpr auto bytes_per_second = 22050.0 * sizeof(int16_t);
    const Minigame games[] = {
        {summer ? "minigame01" : "shoting", banana, true},
        {"minigame03", 5218302 / bytes_per_second, false},
        {"minigame04", 2249022 / bytes_per_second, false},
        {"minigame05", 1764014 / bytes_per_second, false},
    };
    for (const auto& game : games) {
        std::cout << game.label << '\n';
        CHECK(scene.jump_to_label(game.label));
        scene.set_variable(99, 249, 1);
        advance(scene);
        CHECK(scene.minigame_active() && !mixer.channel_playing(1));
        check_loop(mixer, game.seconds);
        if (game.has_opening) {
            const double before = mixer.channel_position(0);
            scene.minigame_key(Key::Accept);
            CHECK(mixer.channel_playing(0) && mixer.channel_position(0) == before);
        }
        scene.minigame_key(Key::Cancel);
        CHECK(!scene.minigame_active() && !mixer.group_playing(dc4::AudioGroup::Bgm));
        advance(scene);
        check_loop(mixer, parent);
        if (!summer) return;
    }
    CHECK(scene.jump_to_label("minigame02"));
    advance(scene);
    CHECK(scene.minigame_active());
    check_loop(mixer, duration(root / "MUSIC/40.pcm"));
    scene.minigame_key(Key::Accept);
    advance(scene);
    CHECK(scene.minigame_active());
    check_loop(mixer, duration(root / "MUSIC/31.pcm"));
}
} // namespace

int main() {
    const char* ws = std::getenv("DCWS_DATA");
    const char* sv = std::getenv("DCSV_DATA");
    if (!ws && !sv) return 77;
    if (ws) check_menu(ws, false);
    if (sv) check_menu(sv, true);
    return 0;
}
