#pragma once

#include "arisa32/dc2dm_minigame.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace dc4scene {

class FontRenderer;

class DcsvCircusPartyMinigame {
public:
    enum class Game {
        JetCoaster = 1, // /1 -> MiniGameB (ms_k_0726_02, minigame04)
        ForestRun = 2,  // /2 -> MiniGameC (ms_n_0803_02, minigame05)
        HorrorDoor = 3, // /3 -> MiniGameA (ms_s_0803_05, minigame03)
    };

    struct PcmRequest {
        enum class Effect { Auto, Launch, Photo, RailJoint, Wheels, StopWheels };
        std::vector<int16_t> pcm;
        uint32_t rate = 22050;
        uint16_t channels = 1;
        bool loop = false;
        bool is_bgm = false;
        Effect effect = Effect::Auto;
    };

    struct PersistentState {
        bool cleared[3] = {false, false, false}; // [0]=/1 Jet, [1]=/2 Forest, [2]=/3 Door
        int high_score[3] = {0, 0, 0};
    };

    DcsvCircusPartyMinigame();
    ~DcsvCircusPartyMinigame();

    // Start one of the 3 Circus Party attractions (/1, /2, /3).
    // tcd_path points to AdvData/CircusPt/DATA.TCD.
    bool start(Game game, const std::string& tcd_path, const std::string& save_path,
               uint32_t seed, std::string* error = nullptr);

    void update(uint32_t elapsed_ms);
    static constexpr int kSecondaryDown = 4;
    void pointer(int action, int x, int y);
    void key(Dc2dmMinigame::Key key);
    void draw(const FontRenderer* font, std::vector<uint8_t>* frame) const;

    bool active() const;
    bool finished() const;
    bool cleared_this_run() const;
    Game game() const;
    int score() const;
    int time_remaining_ms() const;
    bool paused() const;
    bool in_gameplay() const;
    const PersistentState& persistent_state() const;

    // StopWheels is a mixer command. Other requests carry PCM from DATA.TCD.
    bool take_audio_request(PcmRequest* out);
    bool take_stop_bgm_request();

    // Load persistent clear flags & high scores without starting a game
    // (used by 0x1C (12, 0..5) before/after gameplay).
    static PersistentState load_persistent_state(const std::string& save_path);
    static void save_persistent_state(const std::string& save_path, const PersistentState& state);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace dc4scene
