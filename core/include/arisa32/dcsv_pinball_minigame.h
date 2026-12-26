#pragma once

#include "arisa32/dc2dm_minigame.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace dc4scene {

class FontRenderer;

class DcsvPinballMinigame {
public:
    enum class Mode {
        Idle,
        Title,   // 0x1C (20, 0)
        Playing, // 0x1C (16, 0)
        Hanabi,  // 0x1C (20, 1)
    };

    enum class Outcome {
        None,
        StartGame,     // Title -> var(6, 3) = 1
        ExitToMenu,    // Title -> var(6, 3) = 2
        TriggerHanabi, // Playing -> var(6, 2) = 1
        RetryGame,     // Playing -> var(6, 4) = 0
        ReturnTitle,   // Playing -> var(6, 4) = 1
        HanabiDone,    // Hanabi -> resume Playing loop
    };

    struct RankingEntry {
        int score = 0;
        int hanabi_count = 0;
    };

    DcsvPinballMinigame();
    ~DcsvPinballMinigame();

    void configure(const std::string& data_dir, const std::string& rank_file_path, uint32_t seed);

    // 0x1C (15, 0): initialize a fresh pinball run (non-blocking).
    void reset_game();
    // 0x1C (20, 0): enter title screen (blocking until StartGame or ExitToMenu).
    bool enter_title();
    // 0x1C (16, 0): enter/resume pinball gameplay (blocking until TriggerHanabi/Retry/ReturnTitle).
    bool enter_play();
    // 0x1C (20, 1): enter interactive Hanabi fireworks bonus (blocking until HanabiDone).
    bool enter_hanabi();

    void update(uint32_t elapsed_ms);
    void pointer(int action, int x, int y);
    void key(Dc2dmMinigame::Key key);
    void draw(const FontRenderer* font, std::vector<uint8_t>* frame) const;

    bool active() const;
    Mode mode() const;
    Outcome outcome() const;
    int score() const;
    int balls_left() const;
    int deck() const; // 0 = lower (stage_01), 1 = upper (stage_02)
    float ball_x() const;
    float ball_y() const;
    int matsuri_gauge() const;
    int multiplier() const;
    int hanabi_bonus() const;
    bool paused() const;
    bool left_flipper_down() const;
    bool right_flipper_down() const;
    const std::vector<RankingEntry>& rankings() const;

    std::string take_se_request();
    std::string take_voice_request();
    int escape_cooldown_ms() const;
    int bomb_fuse_frame() const;
    int hook_hits() const;
    bool octopus_holding() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace dc4scene
