#pragma once

#include "arisa32/dc2dm_minigame.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace dc4scene {

struct Image;
class FontRenderer;

struct Dc1ShootRect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    bool valid() const { return w > 0 && h > 0; }
};

struct Dc1ShootWeaponConfig {
    int reload_ms = 300;
    int speed = 16;
    int kind = 0;
    std::vector<Dc1ShootRect> frames;
};

struct Dc1ShootBonConfig {
    std::string sprite_asset;
    std::string shot_asset;
    int init_x = 86;
    int init_y = 174;
    int anim_ms = 200;
    int shot_anim_ms = 50;
    int fast_speed = 8;
    int slow_speed = 4;
    int lives = 3;
    int max_power = 100;
    std::vector<Dc1ShootRect> body_frames;
    std::vector<Dc1ShootRect> suit_frames;
    std::vector<Dc1ShootWeaponConfig> weapons;
};

// Decodes a CIRCUS .bon script (non-CRLF bytes shifted by +0x20) into plain text.
std::string dc1_shoot_decode_bon(const std::vector<uint8_t>& raw);

// Parses decoded .bon text (init.bon, init00..05.bon, ally.bon).
bool dc1_shoot_parse_bon(const std::string& decoded, Dc1ShootBonConfig* out);

class Dc1ShootMinigame {
public:
    enum class Edition {
        AfterBanana1 = 1, // D.C. White Season (AdvData/banana)
        AfterBanana2 = 2, // D.C. Summer Vacation (AdvData/dcshoot2)
    };

    enum class Difficulty {
        VeryEasy = 0,
        Easy = 1,
        Normal = 2,
        Hard = 3,
        VeryHard = 4,
    };

    enum class Phase {
        Opening,
        Title,
        DifficultySelect,
        CharSelect,
        PartnerSelect,
        StageSelect,
        StageIntro,
        Playing,
        Paused,
        TimeOver,
        StageClear,
        GameOver,
        Victory,
        NameEntry,
        Ranking,
        Finished,
    };

    struct RankingEntry {
        int score = 0;
        int stage = 1;
        int character = 0;
        int partner = 0;
        int difficulty = 2; // 0=VeryEasy .. 4=VeryHard (default Normal)
        std::string name;   // Custom player name (max 12 chars)
    };

    Dc1ShootMinigame();
    ~Dc1ShootMinigame();

    bool start(Edition edition, const std::string& root_dir,
               const std::string& rank_file_path, uint32_t seed,
               std::string* error = nullptr);

    void update(uint32_t elapsed_ms);
    void pointer(int action, int x, int y);
    void key(Dc2dmMinigame::Key key);
    void draw(const FontRenderer* font, std::vector<uint8_t>* frame) const;

    bool active() const;
    Edition edition() const;
    Phase phase() const;
    Difficulty difficulty() const;
    void set_difficulty(Difficulty diff);
    float player_damage_multiplier() const;
    float enemy_multiplier() const;
    int stage_number() const;
    int stage_count() const;
    int score() const;
    int lives() const;
    int power() const;
    int max_power() const;
    int weapon_level() const;
    int boss_hp() const;
    int boss_max_hp() const;
    int accumulated_damage() const;
    int combo_hits() const;
    bool suit_active() const;
    bool firing() const;
    int selected_character() const;
    int selected_partner() const;
    const std::vector<RankingEntry>& rankings() const;
    const std::string& player_name() const;
    void set_player_name(const std::string& name);
    void submit_ranking_entry(int score, int stage, Difficulty diff, const std::string& name);
    bool begin_record_name_entry(int score, int stage, Difficulty diff);
    static int64_t ranking_priority_score(int score, Difficulty diff);

    // Audio notifications consumed by SceneRunner::sync_minigame().
    bool take_bgm_request(std::string* path, bool* stop_only);
    std::string take_se_request();
    bool take_voice_blob_request(std::vector<uint8_t>* out);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace dc4scene
