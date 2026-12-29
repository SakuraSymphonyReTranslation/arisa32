// Evidence-backed audio subset of the adv32 MES dispatcher.
#pragma once
#include "arisa32/audio.h"
#include "arisa32/messtream.h"
#include "arisa32/voice.h"
#include <string>
#include <vector>

namespace dc4 {

struct SceneLoopedSeSnapshot {
    int32_t id = -1;
    int32_t channel = 2;
    double position_frames = 0;
};

// Versioned logical state for this emulator's saves, not native adv32 saves.
// Positions are fractional source-rate frames. No PCM/blob data is serialized.
struct SceneAudioSnapshot {
    uint32_t version = 1;
    int32_t bgm_id = -1;
    int32_t bgm_mode = 0;
    bool bgm_alternate = false;
    bool bgm_playing = false;
    double bgm_position_frames = 0;
    std::vector<SceneLoopedSeSnapshot> looped_se;
    std::string last_voice_name;
    int32_t bgm_volume = 100;
    int32_t saved_bgm_volume = -1;
    std::array<SceneAudioGroupSnapshot, 3> groups;
};

class SceneAudio {
public:
    explicit SceneAudio(const std::string& data_dir);
    void set_engine(AudioEngine* engine, VoiceArchive* voices) {
        audio_ = engine;
        voices_ = voices;
    }
    // True means this is a supported audio instruction, including no-audio mode.
    bool dispatch(const MesCommand& command, bool music_replay = false);
    bool play_system_voice(const std::string& name);
    bool replay_voice();
    bool voice_playing() const { return audio_ && audio_->voice_playing(); }
    bool character_voice_enabled() const {
        return voice_character_ >= character_volume_.size() || character_volume_[voice_character_] > 0;
    }
    void reset_state();
    void stop_bgm();
    void stop_looped_se();
    // MES 0x52 stops BGM/SE/voice, leaving native system SE channels 6/7.
    void stop_for_movie();
    void set_profile(MesProfileId profile) {
        dc2ty_ = profile == MesProfileId::DC2TY;
        dc2fl_ = profile == MesProfileId::DC2FL;
        dc2sc_ = profile == MesProfileId::DC2SC;
        dc3pp_ = profile == MesProfileId::DC3PP;
        dc3wy_ = profile == MesProfileId::DC3WY || profile == MesProfileId::DC3DD;
        if (dc3pp_ || dc3wy_) dc3_ = true;
        if (profile == MesProfileId::DalSegnoInFuture) dsif_ = true;
    }
    void set_character_volume(size_t id, int percent, bool muted = false);
    // Host menu voices share channels 8..11 but bypass dialogue actor controls.
    void prepare_system_voice();
    bool play_se(int id, bool loop = false);
    SceneAudioSnapshot capture_snapshot() const;
    bool restore_snapshot(const SceneAudioSnapshot& snapshot, bool replay_voice = false,
                           std::string* error = nullptr);

    // NAMES.DAT metadata, also useful to a future sound gallery.
    bool load_names(std::string* error = nullptr);
    // The host must identify the asset already playing on channel 0; playback is untouched.
    bool adopt_playing_bgm(const std::string& asset);
    const std::vector<std::string>& bgm_names() const { return bgm_names_; }
    const std::vector<std::string>& se_names() const { return se_names_; }
    const std::string& last_error() const { return last_error_; }
    int current_bgm() const { return state_.bgm_id; }
    // Voice entry attached to the current line ("" when silent).
    const std::string& last_voice_name() const { return state_.last_voice_name; }

private:
    std::string data_, last_error_;
    AudioEngine* audio_ = nullptr;
    VoiceArchive* voices_ = nullptr;
    std::vector<std::string> bgm_names_, se_names_;
    std::vector<uint8_t> last_voice_;
    SceneAudioSnapshot state_;
    bool pending_bgm_fade_ = false;
    bool legacy_names_ = false;
    bool dc2ty_ = false;
    bool dc2fl_ = false;
    bool dc2sc_ = false;
    bool dc3pp_ = false;
    bool dc3wy_ = false;
    bool dc3_ = false;
    bool dsif_ = false;
    std::array<int, 51> character_volume_ = [] { std::array<int, 51> values{}; values.fill(100); return values; }();
    size_t voice_character_ = 15;
    void apply_character_volume(const std::string& name);
    bool play_bgm(int id, int mode, bool alternate, bool music_replay);
    bool play_voice(const std::string& name, bool system_voice = false);
    bool read_voice(const std::string& name, std::vector<uint8_t>* bytes) const;
    void fail(const std::string& message);
};
}  // namespace dc4
