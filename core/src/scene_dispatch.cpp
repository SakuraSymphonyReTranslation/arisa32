#include "arisa32/scene.h"
#include "arisa32/asset_input.h"
#include "arisa32/diag_trail.h"
#include "arisa32/resource.h"
#include "arisa32/save_paths.h"
#include "scene_internal.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cctype>
#include <chrono>
#include <cmath>
#include <codecvt>
#include <cstdio>
#include <filesystem>
#include <initializer_list>
#include <iomanip>
#include <locale>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dc4scene {

using namespace dc4;
using scene_internal::blit;
using scene_internal::decode_mes_text;
using scene_internal::kClassicSceneScale;

namespace {
Image scale_opaque_background(const Image& src) {
    if (!src.valid()) return {};
    for (size_t i = 3; i < src.rgba.size(); i += 4) {
        if (src.rgba[i] != 255) return {};
    }
    Image scaled;
    scaled.w = int(src.w * kClassicSceneScale);
    scaled.h = int(src.h * kClassicSceneScale);
    scaled.rgba.resize(size_t(scaled.w) * scaled.h * 4);
    blit(&scaled.rgba, scaled.w, scaled.h, 0, 0, src, kClassicSceneScale, 255);
    return scaled;
}

}

bool SceneRunner::minigame_active() const {
    return (minigame_ && minigame_->active()) ||
           (dc1_shoot_ && dc1_shoot_->active()) ||
           (dcsv_pinball_ && dcsv_pinball_->active()) ||
           (dcsv_circus_party_ && dcsv_circus_party_->active());
}

static constexpr int kJetWheelChannel = 2;

void SceneRunner::reset_dc1_external_minigame() {
    if (!dcsv_circus_party_ && !dc1_shoot_) return;
    if (audio_) audio_->stop_bgm();
    // A script jump can bypass the normal stop request at the end of the ride.
    if (dcsv_circus_party_ && audio_ && dcsv_circus_party_->game() == DcsvCircusPartyMinigame::Game::JetCoaster &&
        dcsv_circus_party_->in_gameplay() && !dcsv_circus_party_->paused()) {
        audio_->stop_channel(kJetWheelChannel);
    }
    dcsv_circus_party_.reset();
    dc1_shoot_.reset();
}

static void play_circus_audio(dc4::AudioEngine& audio, DcsvCircusPartyMinigame::PcmRequest& req) {
    using Effect = DcsvCircusPartyMinigame::PcmRequest::Effect;
    int channel = 0;
    // The joint sound restarts on every rail and must never cut off the shutter.
    switch (req.effect) {
    case Effect::StopWheels: audio.stop_channel(kJetWheelChannel); return;
    case Effect::Wheels: channel = kJetWheelChannel; break;
    case Effect::Launch: channel = 3; break;
    case Effect::Photo: channel = 4; break;
    case Effect::RailJoint: channel = 5; break;
    case Effect::Auto:
        if (!req.is_bgm) channel = audio.free_channel(dc4::AudioGroup::Se);
        break;
    }
    dc4::AudioPlayback opts;
    opts.loop = req.loop;
    audio.play_pcm(channel >= 0 ? channel : 3, std::move(req.pcm), req.rate, req.channels, opts);
}

void SceneRunner::sync_minigame() {
    if (dcsv_circus_party_) {
        if (dcsv_circus_party_->take_stop_bgm_request() && audio_) {
            audio_->stop_bgm();
        }
        DcsvCircusPartyMinigame::PcmRequest req;
        while (dcsv_circus_party_->take_audio_request(&req)) {
            if (audio_) play_circus_audio(*audio_, req);
        }
        if (!dcsv_circus_party_->active()) {
            const int idx = int(dcsv_circus_party_->game()) - 1;
            if (idx >= 0 && idx < 3) {
                dcsv_circus_session_cleared_[idx] = dcsv_circus_party_->cleared_this_run();
            }
            reset_dc1_external_minigame();
            script_wait_ms_ = 0;
            scene_dirty_ = true;
        }
        return;
    }
    if (dcsv_pinball_ && script_wait_pending_ && !dc1_shoot_ && !minigame_) {
        for (std::string se = dcsv_pinball_->take_se_request(); !se.empty(); se = dcsv_pinball_->take_se_request()) {
            if (audio_) {
                const int ch = audio_->free_channel(dc4::AudioGroup::Se);
                audio_->play_file(ch >= 0 ? ch : 3, se);
            }
        }
        for (std::string voice = dcsv_pinball_->take_voice_request(); !voice.empty(); voice = dcsv_pinball_->take_voice_request()) {
            scene_audio_.play_system_voice(voice);
        }
        if (!dcsv_pinball_->active()) {
            using Out = DcsvPinballMinigame::Outcome;
            const auto out = dcsv_pinball_->outcome();
            if (out == Out::StartGame) {
                vm_.write_variable(6, 3, 1);
            } else if (out == Out::ExitToMenu) {
                vm_.write_variable(6, 3, 2);
            } else if (out == Out::TriggerHanabi) {
                vm_.write_variable(6, 2, 1);
                vm_.write_variable(6, 4, 2);
                vm_.write_variable(6, 5, 0);
            } else if (out == Out::RetryGame) {
                vm_.write_variable(6, 2, 0);
                vm_.write_variable(6, 4, 0);
                vm_.write_variable(6, 5, 0);
            } else if (out == Out::ReturnTitle) {
                vm_.write_variable(6, 2, 0);
                vm_.write_variable(6, 4, 1);
                vm_.write_variable(6, 5, 0);
            }
            script_wait_ms_ = 0;
            scene_dirty_ = true;
        }
        return;
    }
    if (dc1_shoot_) {
        std::string bgm_path;
        bool stop_only = false;
        if (dc1_shoot_->take_bgm_request(&bgm_path, &stop_only) && audio_) {
            if (stop_only || !audio_->play_bgm_file(bgm_path, 0, 0, true)) audio_->stop_bgm();
        }
        for (std::string se = dc1_shoot_->take_se_request(); !se.empty(); se = dc1_shoot_->take_se_request()) {
            if (audio_) {
                const int ch = audio_->free_channel(dc4::AudioGroup::Se);
                audio_->play_file(ch >= 0 ? ch : 3, se);
            }
        }
        std::vector<uint8_t> voice_blob;
        while (dc1_shoot_->take_voice_blob_request(&voice_blob)) {
            if (audio_ && !voice_blob.empty()) {
                audio_->play_voice_blob(voice_blob.data(), voice_blob.size());
            }
        }
        if (!dc1_shoot_->active()) {
            reset_dc1_external_minigame();
            script_wait_ms_ = 0;
            scene_dirty_ = true;
        }
        return;
    }
    if (!minigame_) return;
    if (minigame_->take_music_start()) {
        dc4::MesCommand music;
        music.kind = dc4::CmdKind::Words4;
        music.op = uint8_t(dc4::Opcode::PLAY_BGM);
        music.words[0] = 214;
        scene_audio_.dispatch(music);
    }
    for (int id = minigame_->take_sound_effect(); id >= 0; id = minigame_->take_sound_effect()) {
        dc4::MesCommand sound;
        sound.kind = dc4::CmdKind::Words4;
        sound.op = uint8_t(dc4::Opcode::PLAY_SE);
        sound.words[0] = uint16_t(id);
        scene_audio_.dispatch(sound);
    }
    if (!minigame_->active()) {
        // Forced scene exits discard this session; only the game's exit commits it.
        const int index = minigame_->kind() == 0 ? 16 : 18;
        set_variable(100, index, minigame_->wins());
        set_variable(100, index + 1, minigame_->losses());
        minigame_.reset();
        script_wait_ms_ = 0;
        scene_dirty_ = true;
    }
}

void SceneRunner::minigame_pointer(int action, int x, int y) {
    if (dcsv_circus_party_) {
        dcsv_circus_party_->pointer(action, x, y);
        sync_minigame();
        return;
    }
    if (dcsv_pinball_ && dcsv_pinball_->active()) {
        dcsv_pinball_->pointer(action, x, y);
        sync_minigame();
        return;
    }
    if (dc1_shoot_) {
        dc1_shoot_->pointer(action, x, y);
        sync_minigame();
        return;
    }
    if (!minigame_) return;
    minigame_->pointer(action, x, y);
    sync_minigame();
}

void SceneRunner::minigame_key(Dc2dmMinigame::Key key) {
    if (dcsv_circus_party_) {
        dcsv_circus_party_->key(key);
        sync_minigame();
        return;
    }
    if (dcsv_pinball_ && dcsv_pinball_->active()) {
        dcsv_pinball_->key(key);
        sync_minigame();
        return;
    }
    if (dc1_shoot_) {
        dc1_shoot_->key(key);
        sync_minigame();
        return;
    }
    if (!minigame_) return;
    minigame_->key(key);
    sync_minigame();
}

std::string SceneRunner::minigame_save_dir() const {
    if (dc4::bridge_path(data_) && !auto_save_path_.empty())
        return std::filesystem::u8path(auto_save_path_).parent_path().u8string() + "/";
    return data_ + "/SaveData/";
}

bool SceneRunner::launch_dc1_external_minigame(const std::string& command) {
    const std::string lower = dc4::save_lower(command);
    if (lower.find("circus.exe") != std::string::npos) {
        auto game_id = DcsvCircusPartyMinigame::Game::JetCoaster;
        if (lower.find("/2") != std::string::npos) game_id = DcsvCircusPartyMinigame::Game::ForestRun;
        else if (lower.find("/3") != std::string::npos) game_id = DcsvCircusPartyMinigame::Game::HorrorDoor;

        const std::string tcd_path = dc4::resolve_asset(data_ + "/CircusPt/DATA.TCD");
        const std::string save_path = minigame_save_dir() + "dcsv-circuspt.dat";
        auto cp = std::make_unique<DcsvCircusPartyMinigame>();
        const uint32_t seed = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
        if (!cp->start(game_id, tcd_path, save_path, seed, &last_error_)) return false;
        scene_audio_.stop_bgm();
        dcsv_circus_party_ = std::move(cp);
        sync_minigame();
        script_wait_pending_ = true;
        script_wait_ms_ = -1;
        script_wait_skippable_ = false;
        scene_dirty_ = true;
        return true;
    }
    Dc1ShootMinigame::Edition edition;
    std::string sub_dir;
    std::string rank_name;
    if (lower.find("dcshoot2.exe") != std::string::npos) {
        edition = Dc1ShootMinigame::Edition::AfterBanana2;
        sub_dir = "dcshoot2/advdata";
        rank_name = "dcshoot2-rank.dat";
    } else if (lower.find("dcshoot.exe") != std::string::npos) {
        edition = Dc1ShootMinigame::Edition::AfterBanana1;
        sub_dir = "banana/advdata";
        rank_name = "dcshoot-rank.dat";
    } else {
        return false;
    }

    const std::string root = dc4::resolve_asset(data_ + "/" + sub_dir);
    if (!dc4::asset_exists(root + "/st/init.bon") && !dc4::asset_exists(root + "/st/init00.bon")) {
        return false;
    }
    const std::string rank_path = minigame_save_dir() + rank_name;
    auto game = std::make_unique<Dc1ShootMinigame>();
    const uint32_t seed = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
    if (!game->start(edition, root, rank_path, seed, &last_error_)) return false;
    scene_audio_.stop_bgm();
    dc1_shoot_ = std::move(game);
    sync_minigame();
    script_wait_pending_ = true;
    script_wait_ms_ = -1;
    script_wait_skippable_ = false;
    scene_dirty_ = true;
    return true;
}

bool SceneRunner::handle_dcsv_pinball_opcode(uint16_t p1, uint16_t p2) {
    if (!dcsv_pinball_) {
        dcsv_pinball_ = std::make_unique<DcsvPinballMinigame>();
        const uint32_t seed = uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
        dcsv_pinball_->configure(data_, minigame_save_dir() + "dcsv-pinball-rank.dat", seed);
    }
    if (p1 == 15) {
        dcsv_pinball_->reset_game();
        return true;
    }
    bool started = false;
    if (p1 == 20 && p2 == 0) started = dcsv_pinball_->enter_title();
    else if (p1 == 20 && p2 == 1) started = dcsv_pinball_->enter_hanabi();
    else if (p1 == 16) started = dcsv_pinball_->enter_play();
    if (!started) {
        vm_.write_variable(6, 3, 2);
        return true;
    }
    script_wait_pending_ = true;
    script_wait_ms_ = -1;
    script_wait_skippable_ = false;
    scene_dirty_ = true;
    sync_minigame();
    return true;
}

void SceneRunner::handle_dcsv_circus_status_opcode(uint16_t p2) {
    // DCSV.EXE 0x1C (12, 0..5) reads registry flags into var(7, 0):
    //   0 = MiniGameA (/3 Sakura route), 1 = MiniGameB (/1 Kotori route), 2 = MiniGameC (/2 Nemu route)
    //   3..5 = bananaA..C (After Banana 2 bonus CG flags in CG_SS.mes)
    bool cleared = false;
    if (p2 <= 2) {
        // Map p2 -> Circus Party game index: p2=1 -> /1 (idx 0), p2=2 -> /2 (idx 1), p2=0 -> /3 (idx 2)
        const int idx = (p2 == 1) ? 0 : (p2 == 2 ? 1 : 2);
        const auto persist = DcsvCircusPartyMinigame::load_persistent_state(minigame_save_dir() + "dcsv-circuspt.dat");
        cleared = dcsv_circus_session_cleared_[idx] || persist.cleared[idx];
    } else if (p2 <= 5) {
        const int idx = int(p2 - 3);
        const auto persist = DcsvCircusPartyMinigame::load_persistent_state(minigame_save_dir() + "dcsv-circuspt.dat");
        cleared = persist.cleared[idx] || dc4::asset_exists(minigame_save_dir() + "dcshoot2-rank.dat");
    }
    vm_.write_variable(7, 0, cleared ? 1 : 0);
}

void SceneRunner::finish_script_wait() {
    if (!script_wait_pending_ || !script_wait_skippable_) return;
    ds_lens_.elapsed_ms = ds_lens_.parameters.duration_ms;
    if (dc2dm_ending_.active) finish_dc2dm_ending(true);
    if (ending_.active) finish_multi_ending(true);
    finish_dcpc_pan();
    if (dc2pc_transition_active_) finish_dc2pc_transition();
    finish_dc2dm_transition();
    finish_dalsegno_break();
    if (transition_active_) finish_transition();
    screen_effect_.clear();
    if (std::exchange(dcpc_title_hold_, false)) {
        if (!vm_.jump("menu1")) last_error_ = vm_.error();
    } else if (!input_skip_label_.empty()) {
        if (!vm_.jump(input_skip_label_)) last_error_ = vm_.error();
    }
    script_wait_ms_ = 0;
    script_wait_pending_ = false;
    credits_active_ = false;
    scene_dirty_ = true;
}

bool SceneRunner::dispatch_dcpc_command(const MesCommand& c) {
    const int sheet_slot = std::exchange(dcpc_sheet_slot_, -1);
    switch (c.raw_op) {
    case 0x03:
    case 0x04:
        track_dcpc_checkpoint(c);
        return true;
    case 0x07:
    case 0x09:
        return true;
    case 0x0A:
        if (dc4::save_lower(script_name_) == "start.mes" && vm_.has_label("window")) {
            jump_to_label("window");
            scene_chips_.clear();
            scene_dirty_ = true;
            return true;
        }
        if (dcpc_config_active()) {
            sync_dcpc_audio();
            persist_dcpc_system_voice();
        }
        dc2pc_button_wait_ = !dc2pc_scene_buttons_.empty() || (c.p1 == 0 && !dc2pc_back_label_.empty());
        if (dc2pc_button_wait_) dc2pc_present_pending_ = dc2pc_black_ = false;
        script_wait_skippable_ = !dc2pc_button_wait_;
        break;
    case 0x0D:
        start_dcpc_transition(c.p1, c.p2);
        return true;
    case 0x12:
        if (dcpc_gallery_active_ && c.p1 == 0 && c.p2 == 1) {
            script_wait_ms_ = kDcpcGalleryClickWait;
            script_wait_pending_ = script_wait_skippable_ = true;
            ++dcpc_gallery_revision_;
            return true;
        }
        // main.mes waits here for the player to open the menu before replaying OP.
        if (c.p1 == 160 && dc2pc_back_label_ == "menu1" &&
            dc4::save_lower(script_name_) == "main.mes" && vm_.has_label("menu1")) {
            dcpc_title_hold_ = script_wait_pending_ = script_wait_skippable_ = true;
            script_wait_ms_ = animation_enabled_ ? 3200 : 0;
            return true;
        }
        if ((c.p2 & 4) && (!c.p1 || !dc2pc_wait_reference_valid_)) {
            dc2pc_wait_reference_ms_ = dc2pc_clock_ms_;
            dc2pc_wait_reference_valid_ = true;
            return true;
        }
        if (c.p2 & 4) {
            dc2pc_wait_reference_ms_ += double(c.p1) * 200.0;
            script_wait_ms_ = animation_enabled_ ? std::max(0.0, dc2pc_wait_reference_ms_ - dc2pc_clock_ms_) : 0;
            script_wait_skippable_ = !input_skip_label_.empty();
            script_wait_pending_ = script_wait_ms_ != 0;
            scene_dirty_ = true;
            return true;
        }
        script_wait_skippable_ = ((c.p2 & 1) != 0) || !input_skip_label_.empty();
        break;
    case 0x15:
        if (c.p1 == 4 && c.p2 == 1) write_dcpc_autosave();
        if (c.p1 == 6) dcpc_history_.clear();
        return true;
    case 0x1B:
        stage_dcpc_autosave(c);
        return true;
    case 0x1D:
        if (c.p1 == 1 && c.p2 <= 1) set_dcpc_story_date(c.p2 == 0);
        else if (c.p1 == 11) { if (animation_enabled_) start_dcpc_staff_ending(); }
        else if (reject_unknown_command(c, "system service selector")) return true;
        return true;
    case 0x22:
        if (c.p1 != 0 || c.p2 != 0) return false;
        scene_chips_.clear();
        pending_scene_blit_ = false;
        scene_dirty_ = true;
        return true;
    case 0x25:
    case 0x26:
        dcpc_sheet_slot_ = c.p1;
        return true;
    case 0x2B:
        set_dcpc_petals(c.p1, c.p2);
        return true;
    case 0x2F:
    case 0x30:
    case 0x31:
        load_sheet(c.raw_op - 0x2E, c.str);
        return true;
    case 0x33:
    case 0x34:
    case 0x60:
        apply_dcpc_sprite_command(c);
        return true;
    case 0x35:
        if (c.str != "-" || dc4::save_lower(script_name_) != "cv.mes") return false;
        scene_audio_.play_system_voice(c.str);
        return true;
    case 0x3C:
        dc2pc_back_label_ = c.str;
        return true;
    case 0x3E:
        if (!dc2pc_scene_buttons_.empty()) dc2pc_scene_buttons_.back().system_voice = c.str;
        return true;
    case 0x40:
        dc1_confirm_.yes_label = c.str;
        return true;
    case 0x41:
        dc1_confirm_.no_label = c.str;
        return true;
    case 0x44:
        open_dc1_confirm_prompt(c.str);
        return true;
    case 0x46:
        if (sheet_slot >= 0) load_dcpc_sheet(sheet_slot, c.str);
        return true;
    case 0x5E:
        start_dcpc_pan(c);
        return true;
    default:
        return false;
    }
    const bool voice_delay = c.raw_op == 0x0A && c.p1 == 2 && c.p2 == 1 && voice_playing();
    const bool timed = c.p1 && (animation_enabled_ || dc2pc_button_wait_ || voice_delay);
    script_wait_ms_ = timed ? c.p1 * 200.0 : dc2pc_button_wait_ ? -1 : 0;
    script_wait_pending_ = script_wait_ms_ != 0;
    scene_dirty_ = true;
    return true;
}

void SceneRunner::start_dcpc_pan(const MesCommand& c) {
    const std::array<int16_t, 2> target{int16_t(c.words[0]), int16_t(c.words[1])};
    if (c.words[2] != 0) {
        dcpc_background_offset_ = target;
        scene_dirty_ = true;
        return;
    }
    const int distance = std::max(std::abs(target[0] - dcpc_background_offset_[0]),
                                  std::abs(target[1] - dcpc_background_offset_[1]));
    if (!distance) return;
    auto& pan = dcpc_pan_;
    pan.from = dcpc_background_offset_;
    pan.to = target;
    pan.step = 2 << std::clamp(variable(99, 12), 0, 3);
    pan.blend = effects_enabled_ && visual_effects_enabled_ ? std::min(int(c.words[3]), 16) : 0;
    const int ticks = (distance + pan.step - 1) / pan.step;
    pan.duration_ms = (ticks + (pan.blend ? 17 - pan.blend : 0)) * 10;
    if (!animation_enabled_) {
        finish_dcpc_pan();
        return;
    }
    const auto background = layers_.find(1);
    if (background != layers_.end()) pan.scaled_background = scale_opaque_background(background->second);
    script_wait_ms_ = pan.duration_ms;
    script_wait_pending_ = script_wait_skippable_ = true;
}

void SceneRunner::update_dcpc_pan(uint32_t elapsed_ms) {
    auto& pan = dcpc_pan_;
    if (!pan.duration_ms) return;
    const uint32_t previous_tick = pan.elapsed_ms / 10;
    pan.elapsed_ms += std::min(elapsed_ms, pan.duration_ms - pan.elapsed_ms);
    if (pan.elapsed_ms >= pan.duration_ms) {
        finish_dcpc_pan();
        return;
    }
    const uint32_t current_tick = pan.elapsed_ms / 10;
    if (current_tick == previous_tick) return;
    const int travel = int(current_tick) * pan.step;
    for (size_t axis = 0; axis < dcpc_background_offset_.size(); ++axis) {
        const int delta = pan.to[axis] - pan.from[axis];
        dcpc_background_offset_[axis] = int16_t(pan.from[axis] + std::clamp(delta, -travel, travel));
    }
    scene_dirty_ = true;
    compose_scene();
    if (pan.blend && dc2pc_displayed_frame_.size() == scene_frame_.size()) {
        // Keep the trail's decay tied to the 10 ms clock with one composition per update.
        const int previous_weight = int(std::lround(256 * std::pow(
            1.0 - pan.blend / 16.0, current_tick - previous_tick)));
        const int current_weight = 256 - previous_weight;
        for (size_t i = 0; i < scene_frame_.size(); i += 4)
            for (size_t channel = i; channel < i + 3; ++channel) {
                auto& pixel = dc2pc_displayed_frame_[channel];
                pixel = uint8_t((pixel * previous_weight + scene_frame_[channel] * current_weight) >> 8);
            }
    } else dc2pc_displayed_frame_ = scene_frame_;
    dc2pc_black_ = false;
    dc2pc_present_pending_ = true;
}

void SceneRunner::finish_dcpc_pan() {
    if (!dcpc_pan_.duration_ms) return;
    dcpc_background_offset_ = dcpc_pan_.to;
    scene_dirty_ = true;
    compose_scene();
    dcpc_pan_ = {};
    dc2pc_displayed_frame_ = scene_frame_;
    dc2pc_black_ = false;
    dc2pc_present_pending_ = true;
    script_wait_ms_ = 0;
}

void SceneRunner::apply_dcpc_sprite_command(const MesCommand& c, bool decode) {
    if (c.raw_op == 0x60) {
        for (size_t i = 0; i < dcpc_sprite_positions_.size(); ++i)
            dcpc_sprite_positions_[i] = int16_t(c.words[i]);
        return;
    }
    const bool body = c.raw_op == 0x33;
    const std::string* refs[] = {&c.str, &c.dcpc_second_sprite};
    for (int i = 0; i < 2; ++i) {
        const int index = body ? i : i + 2;
        auto& sprite = sprites_[index];
        const auto& ref = *refs[i];
        if (ref == "-") sprite = {};
        else if (!ref.empty()) {
            if (decode) load_bst(index, ref, index + 4);
            else sprite.name = ref;
        }
        if (!body) continue;
        sprite.cur_x = dcpc_sprite_positions_[2 * i];
        sprite.cur_y = dcpc_sprite_positions_[2 * i + 1];
    }
    scene_dirty_ = true;
}

bool SceneRunner::dispatch_dc1_fandisk_command(const MesCommand& c) {
    switch (c.raw_op) {
    case 0x03:
    case 0x04:
        track_dcpc_checkpoint(c);
        return true;
    case 0x07:
    case 0x09:
    case 0x0F:
    case 0x14:
        return true;
    case 0x57:
        dc1_confirm_.x = int16_t(c.words[0]);
        dc1_confirm_.y = int16_t(c.words[1]);
        return true;
    case 0x16:
        if (c.p1 == 4 && c.p2 == 1) write_dcpc_autosave();
        if (c.p1 == 6) dcpc_history_.clear();
        return true;
    case 0x1A:
        stage_dcpc_autosave(c);
        return true;
    case 0x0A:
        if (dc4::save_lower(script_name_) == "start.mes" && vm_.has_label("window")) {
            jump_to_label("window");
            scene_chips_.clear();
            scene_dirty_ = true;
            return true;
        }
        if (dcpc_config_active()) {
            sync_dcpc_audio();
            persist_dcpc_system_voice();
        }
        dc2pc_button_wait_ = !dc2pc_scene_buttons_.empty() || (c.p1 == 0 && !dc2pc_back_label_.empty());
        if (dc2pc_button_wait_) dc2pc_present_pending_ = dc2pc_black_ = false;
        script_wait_skippable_ = !dc2pc_button_wait_;
        break;
    case 0x0D:
        start_dcpc_transition(c.p1, c.p2);
        return true;
    case 0x0E:
        ds_quit_requested_ = true;
        scene_end_ = true;
        return true;
    case 0x12:
        if (dcpc_gallery_active_ && c.p1 == 0 && c.p2 == 1) {
            script_wait_ms_ = kDcpcGalleryClickWait;
            script_wait_pending_ = script_wait_skippable_ = true;
            ++dcpc_gallery_revision_;
            return true;
        }
        if (c.p1 == 160 && dc2pc_back_label_ == "menu1" &&
            dc4::save_lower(script_name_) == "main.mes" && vm_.has_label("menu1")) {
            dcpc_title_hold_ = script_wait_pending_ = script_wait_skippable_ = true;
            script_wait_ms_ = animation_enabled_ ? 3200 : 0;
            return true;
        }
        if ((c.p2 & 4) && (!c.p1 || !dc2pc_wait_reference_valid_)) {
            dc2pc_wait_reference_ms_ = dc2pc_clock_ms_;
            dc2pc_wait_reference_valid_ = true;
            return true;
        }
        if (c.p2 & 4) {
            dc2pc_wait_reference_ms_ += double(c.p1) * 200.0;
            script_wait_ms_ = animation_enabled_ ? std::max(0.0, dc2pc_wait_reference_ms_ - dc2pc_clock_ms_) : 0;
            script_wait_skippable_ = !input_skip_label_.empty();
            script_wait_pending_ = script_wait_ms_ != 0;
            scene_dirty_ = true;
            return true;
        }
        if (c.p1 == 0 && c.p2 == 1) {
            script_wait_ms_ = -1;
            script_wait_pending_ = script_wait_skippable_ = true;
            scene_dirty_ = true;
            return true;
        }
        script_wait_skippable_ = ((c.p2 & 1) != 0) || !input_skip_label_.empty();
        break;
    case 0x13:
        if ((c.p1 & 2) && animation_enabled_ && audio_ && audio_->device_ready() && voice_playing() &&
            audio_->master_volume() > 0 && audio_->user_volume(dc4::AudioGroup::Voice) > 0) {
            script_wait_pending_ = true;
            script_wait_skippable_ = false;
            script_wait_ms_ = kDc2dmVoiceWait;
        }
        return true;
    case 0x1B:
        if (dcpc_config_active() && !dcpc_config_return_.empty()) return resume_dcpc_config();
        return true;
    case 0x1C:
        if (c.p1 == 1 && c.p2 <= 1) set_dcpc_story_date(c.p2 == 0);
        else if (c.dcas && c.p1 == 20 && c.p2 == 0) set_dcas_calendar_season();
        else if (c.dcsv && c.p1 == 12 && c.p2 <= 5) handle_dcsv_circus_status_opcode(c.p2);
        else if (c.dcsv && (c.p1 == 15 || c.p1 == 16 || c.p1 == 20)) handle_dcsv_pinball_opcode(c.p1, c.p2);
        else if (reject_unknown_command(c, "system service selector")) return true;
        return true;
    case 0x22:
        if (c.p1 == 0 && c.p2 == 0) {
            scene_chips_.clear();
            pending_scene_blit_ = false;
            scene_dirty_ = true;
        }
        return true;
    case 0x26:
        set_dcpc_petals(c.p1, c.p2);
        return true;
    case 0x2D:
        load_sheet(c.p1 + 11, c.str);
        if (c.p1 == 0) {
            const auto image = sheets_.find(11);
            if (image != sheets_.end()) sheets_[37] = image->second;
        }
        return true;
    case 0x2E: {
        const size_t idx = size_t(c.p1);
        if (idx < sprites_.size()) {
            if (c.str == "-") sprites_[idx] = {};
            else if (!c.str.empty()) load_bst(int(idx), c.str, int(idx + 4));
            scene_dirty_ = true;
        }
        return true;
    }
    case 0x30: {
        const auto target = dc4::save_lower(c.str);
        if (target == "advmenu") {
            set_sidebar_visible(true);
            return true;
        }
        if (target == "option") {
            const auto current = dc4::save_lower(script_name_);
            if (current == "main.mes" || current == "sinariomenu.mes") {
                const std::string path = dc4::resolve_asset(data_ + "/MES/option.mes");
                return load_script(path);
            }
            return open_dcpc_config();
        }
        return true;
    }
    case 0x34:
    case 0x35:
    case 0x36:
        load_sheet(c.raw_op - 0x34 + 6, c.str);
        return true;
    case 0x3C:
        launch_dc1_external_minigame(c.str);
        return true;
    case 0x3E:
        dc2pc_back_label_ = c.str;
        return true;
    case 0x3F:
        input_skip_label_ = c.str;
        return true;
    case 0x40:
        if (!dc2pc_scene_buttons_.empty()) dc2pc_scene_buttons_.back().system_voice = c.str;
        return true;
    case 0x42:
        dc1_confirm_.yes_label = c.str;
        return true;
    case 0x43:
        dc1_confirm_.no_label = c.str;
        return true;
    case 0x46:
        open_dc1_confirm_prompt(c.str);
        return true;
    case 0x54:
        dc1_has_pending_caption_ = true;
        dc1_pending_caption_x_ = int16_t(c.words[0]);
        dc1_pending_caption_y_ = int16_t(c.words[1]);
        dc1_pending_caption_flags_ = c.words[2];
        dc1_pending_caption_state_ = (c.words[3] == 9 || c.words[3] == 99) ? 0 : c.words[3];
        return true;
    case 0x48: {
        const bool had = std::exchange(dc1_has_pending_caption_, false);
        if (!had || dc2pc_scene_buttons_.empty()) return true;
        const int st = dc1_pending_caption_state_;
        if (st < 0 || st >= 3) return true;
        bool small_font = false;
        std::u16string text = format_dc1_caption(c.str, &small_font);
        if (text.empty()) return true;
        const int flags = dc1_pending_caption_flags_ | (small_font ? 0x1000 : 0);
        dc2pc_scene_buttons_.back().captions[size_t(st)].push_back(
            ButtonCaption{dc1_pending_caption_x_, dc1_pending_caption_y_, flags, std::move(text)});
        scene_dirty_ = true;
        return true;
    }
    case 0x64:
        scene_chip_origin_x_ = int16_t(c.words[0]);
        scene_chip_origin_y_ = int16_t(c.words[1]);
        return true;
    case 0x65:
        start_dcpc_pan(c);
        return true;
    case 0x67:
        if (c.words[2] < sprites_.size()) {
            sprites_[c.words[2]].cur_x = int16_t(c.words[0]);
            sprites_[c.words[2]].cur_y = int16_t(c.words[1]);
            scene_dirty_ = true;
        }
        return true;
    default:
        return false;
    }
    const bool voice_delay = c.raw_op == 0x0A && c.p1 == 2 && c.p2 == 1 && voice_playing();
    const bool timed = c.p1 && (animation_enabled_ || dc2pc_button_wait_ || voice_delay);
    script_wait_ms_ = timed ? c.p1 * 200.0 : dc2pc_button_wait_ ? -1 : 0;
    script_wait_pending_ = script_wait_ms_ != 0;
    scene_dirty_ = true;
    return true;
}

bool SceneRunner::reject_unknown_command(const MesCommand& c, const char* reason) {
    if (!strict_opcodes_) return false;
    std::ostringstream message;
    const auto raw = c.pos < mes_.code.size() ? mes_.code[c.pos] : c.op;
    message << script_name_ << " at MES PC 0x" << std::hex << c.pos
            << " opcode 0x" << std::setfill('0') << std::setw(2) << unsigned(raw)
            << " unknown " << reason;
    if (c.kind == CmdKind::Param2 || c.kind == CmdKind::ParamStr)
        message << " p1=0x" << unsigned(c.p1) << " p2=0x" << unsigned(c.p2);
    if (c.kind == CmdKind::Words4)
        for (size_t i = 0; i < 4; ++i) message << " words[" << i << "]=0x" << c.words[i];
    last_error_ = message.str();
    scene_end_ = true;
    return true;
}

bool SceneRunner::ignored_command(const MesCommand& c) const {
    if (c.kind == CmdKind::Words4)
        return c.opcode() == Opcode::CHIP || c.opcode() == Opcode::LEGACY_CHIP ||
               c.opcode() == Opcode::MOVIE;
    if (c.kind != CmdKind::Param2) return false;
    switch (c.opcode()) {
    case Opcode::CLEAR_CHOICES:
    case Opcode::CHECKPOINT:
        return true; // The VM consumed these commands before optional host handling.
    case Opcode::WAIT:
        return !animation_enabled_;
    case Opcode::SYSTEM_SERVICE:
        return !animation_enabled_ && (c.p1 == 9 || (c.dc3pp && c.p1 == 210) ||
            (c.dc2pc && c.p1 == 11 && c.p2 >= 1 && c.p2 <= 4) ||
            (c.dc2fl && c.p1 == 11 && c.p2 <= 1));
    default:
        return false;
    }
}

bool SceneRunner::dispatch_command(const MesCommand& c, size_t& transfers) {
    // Deferred batches must preserve the first fatal diagnostic.
    if (strict_opcodes_ && scene_end_ && !last_error_.empty()) return true;
    if (c.dcpc && dispatch_dcpc_command(c)) return true;
    if (c.dc1_fandisk() && dispatch_dc1_fandisk_command(c)) return true;
    // DSAO.exe 0x00424EB8: raw 0x35 settles sprite motions and clears [+0x15F0C].
    if (c.ds && !c.dsif && c.kind == CmdKind::Param2 && c.raw_op == 0x35) {
        for (auto& sprite : sprites_) sprite.finish_motion();
        ds_camera_locked_ = false;
        return true;
    }
    // DC2DM raw 13 tests audio groups. Bit 1 waits for the current voice before the fade.
    if (c.dc2dm && mes_.version == 0x9D72 && c.raw_op == 0x13 && (c.p1 & 2)) {
        if (animation_enabled_ && dc2dm_voice_audible()) {
            script_wait_pending_ = true;
            script_wait_skippable_ = false;
            script_wait_ms_ = kDc2dmVoiceWait;
        }
        return true;
    }
    if (mes_.dc2pc_story_controls && c.raw_op == 0x3B) {
        dc2pc_back_label_ = c.str;
        return true;
    }
    if (mes_.dc2pc_story_controls && c.raw_op == 0x2D && c.str == "advmenu" && set_sidebar_visible(true)) {
        dc2pc_advmenu_call_ = script_wait_pending_ = true;
        script_wait_skippable_ = false;
        script_wait_ms_ = -1;
        return true;
    }
    if (dispatch_dalsegno_ui(c)) return true;
    if (collect_dialogue_command(c)) return true;
    if (dispatch_dc2dm_message_face(c)) return true;
    if (dc4_message_faces() && dispatch_dc4_message_face(c)) return true;
    using Handler = bool (SceneRunner::*)(const MesCommand&);
    static const auto handlers = [] {
        std::array<std::array<Handler, 256>, 6> table{};
        const auto register_group = [&](CmdKind kind, Handler handler,
                                        std::initializer_list<Opcode> opcodes) {
            for (Opcode opcode : opcodes)
                table[size_t(kind)][opcode_byte(opcode)] = handler;
        };
        register_group(
            CmdKind::Param2, &SceneRunner::dispatch_timing_command,
            {Opcode::WAIT, Opcode::SYSTEM_SERVICE, Opcode::WAIT_INPUT, Opcode::WAIT_INPUT_ALT});
        register_group(CmdKind::Param2, &SceneRunner::dispatch_layer_command,
                       {Opcode::TRANSITION, Opcode::COMMIT_TRANSITION, Opcode::RESET_TRANSITION});
        register_group(CmdKind::Param2, &SceneRunner::dispatch_dc4_effect_command,
                       {Opcode::EFFECT_SETUP, Opcode::SCREEN_EFFECT});
        register_group(CmdKind::Words4, &SceneRunner::dispatch_dc4_effect_command,
                       {Opcode::LENS_PARAMETERS});
        register_group(CmdKind::ParamStr, &SceneRunner::dispatch_layer_command,
                       {Opcode::LOAD_SLOT, Opcode::LEGACY_LOAD_SLOT, Opcode::LOAD_SHEET});
        register_group(CmdKind::Param2, &SceneRunner::dispatch_ui_chip_command,
                       {Opcode::CLEAR_LAYOUT, Opcode::END_CONTROL});
        register_group(CmdKind::ParamStr, &SceneRunner::dispatch_sprite_command,
                       {Opcode::CHARACTER_LAYER, Opcode::EFFECT_LAYER, Opcode::FACE_LAYER});
        register_group(
            CmdKind::Str, &SceneRunner::dispatch_ui_chip_command,
            {Opcode::LOAD_SHEET, Opcode::LEGACY_JUMP, Opcode::JUMP, Opcode::LEGACY_BUTTON_TARGET});
        register_group(CmdKind::Str, &SceneRunner::dispatch_layer_command,
                       {Opcode::BACKGROUND, Opcode::LEGACY_BACKGROUND, Opcode::LEGACY_SHEET_1,
                        Opcode::LEGACY_SHEET_2, Opcode::LEGACY_SHEET_3});
        register_group(CmdKind::Words4, &SceneRunner::dispatch_ui_chip_command,
                       {Opcode::TRANSFER_ALT, Opcode::BUTTON_POSITION, Opcode::CHIP_POSITION,
                        Opcode::LEGACY_CHIP_POSITION_ALT, Opcode::LEGACY_CHIP_POSITION,
                        Opcode::CHIP, Opcode::LEGACY_CHIP, Opcode::MOVIE, Opcode::CONTROL,
                        Opcode::JUMP, Opcode::TRANSFER, Opcode::CHIP_ORIGIN});
        register_group(CmdKind::Words4, &SceneRunner::dispatch_layer_command,
                       {Opcode::COMMIT_LAYERS});
        register_group(CmdKind::Words4, &SceneRunner::dispatch_sprite_command,
                       {Opcode::SPRITE_TRANSFORM, Opcode::SPRITE_SLIDE, Opcode::SPRITE_EFFECT,
                        Opcode::PLAY_EFFECT});
        register_group(CmdKind::Words4, &SceneRunner::dispatch_camera_command,
                       {Opcode::CAMERA_DURATION, Opcode::CAMERA});
        return table;
    }();
    const bool replay_track = (c.opcode() == Opcode::PLAY_BGM || c.opcode() == Opcode::PLAY_BGM_ONCE) &&
                              dc4::save_lower(script_name_) == "music.mes";
    if (c.kind == CmdKind::Words4 && c.opcode() == Opcode::AUDIO_PAN && c.words[3] >= 3 &&
        reject_unknown_command(c, "audio group selector")) return true;
    if (scene_audio_.dispatch(c, replay_track))
        return true;
    const auto handler = handlers[size_t(c.kind)][opcode_byte(c.opcode())];
    if (handler == &SceneRunner::dispatch_timing_command && (this->*handler)(c))
        return true;
    // Flow services consume a transfer counter; text accepts every text variant.
    switch (c.kind) {
    case CmdKind::Str:
        switch (c.opcode()) {
        case Opcode::MOVIE:
        case Opcode::TRANSFER:
        case Opcode::TRANSFER_ALT:
            return dispatch_flow_command(c, transfers) || reject_unknown_command(c, "flow selector");
        default:
            break;
        }
        break;
    case CmdKind::ParamStr:
        switch (c.opcode()) {
        case Opcode::INPUT_SKIP_TARGET:
        case Opcode::TRANSFER_WITH_PARAM:
            return dispatch_flow_command(c, transfers) || reject_unknown_command(c, "flow selector");
        default:
            break;
        }
        break;
    case CmdKind::Words4:
        if (c.opcode() == Opcode::PHONE_CHAT)
            return dispatch_flow_command(c, transfers);
        break;
    default:
        break;
    }
    const bool chip_property = c.kind == CmdKind::Words4 &&
                               (c.opcode() == Opcode::CHIP || c.opcode() == Opcode::LEGACY_CHIP ||
                                c.opcode() == Opcode::MOVIE);
    if (!chip_property)
        pending_scene_blit_ = false;
    if (c.kind == CmdKind::Text)
        return dispatch_text_command(c) || reject_unknown_command(c, "text opcode");
    if (handler && handler != &SceneRunner::dispatch_timing_command && (this->*handler)(c))
        return true;
    if (!strict_opcodes_ || ignored_command(c)) return false;
    return reject_unknown_command(c, "opcode or selector");
}

bool SceneRunner::dispatch_timing_command(const dc4::MesCommand& c) {
    using K = dc4::CmdKind;
    if (c.ds && !c.dsif && c.kind == K::Param2 &&
        (c.opcode() == dc4::Opcode::WAIT || c.opcode() == dc4::Opcode::WAIT_INPUT ||
         c.opcode() == dc4::Opcode::WAIT_INPUT_ALT)) {
        flush_dalsegno_camera();
    }
    if (c.dc2dm && c.kind == K::Param2 && c.opcode() == dc4::Opcode::SYSTEM_SERVICE) {
        if (c.p1 == 200 && c.p2 <= 1) {
            auto game = std::make_unique<Dc2dmMinigame>();
            const int index = c.p2 == 0 ? 16 : 18;
            if (!game->start(c.p2, variable(100, index), variable(100, index + 1),
                    uint32_t(std::chrono::steady_clock::now().time_since_epoch().count()),
                    [this](const std::string& name, Image* image, std::string* error) {
                        return load_grp_crx(name, image, error);
                    }, &last_error_, animation_enabled_, variable(100, 15) != 0)) {
                scene_end_ = true;
                return true;
            }
            minigame_ = std::move(game);
            sync_minigame();
            script_wait_pending_ = true;
            script_wait_ms_ = -1;
            script_wait_skippable_ = false;
            return true;
        }
        if (c.p1 == 201 && c.p2 <= 1) {
            const int index = c.p2 == 0 ? 16 : 18;
            const int wins = variable(100, index), losses = variable(100, index + 1);
            set_variable(3, 0, wins > losses ? 1 : wins < losses ? 2 : 0);
            return true;
        }
        if (c.p1 == 208) {
            dc2dm_ending_reference_valid_ = true;
            dc2dm_ending_reference_elapsed_ms_ = 0;
            return true;
        }
        if (c.p1 == 209) {
            if (animation_enabled_ && start_dc2dm_ending() && dc2dm_ending_.active) {
                script_wait_pending_ = true;
                script_wait_ms_ = dc2dm_ending_.duration_ms;
                script_wait_skippable_ = vm_.read_variable(100, 29) != 0;
            }
            return true;
        }
    }
    if (c.classic_dc2() && c.kind == K::Param2 && c.opcode() == dc4::Opcode::WAIT) {
        if (!animation_enabled_) return true;
        // Native 0x42448F: bit1 doubles the count and uses 100ms; bit3
        // then overrides that unit to 10ms. Unlike modern scripts, 254/255
        // are ordinary counts. Bit2 measures from an explicitly armed timer.
        const double count = double(c.p1) * ((c.p2 & 2) ? 2 : 1);
        const double unit = (c.p2 & 8) ? 10 : (c.p2 & 2) ? 100 : 200;
        if ((c.p2 & 4) && (!c.p1 || !dc2pc_wait_reference_valid_)) {
            dc2pc_wait_reference_ms_ = dc2pc_clock_ms_;
            dc2pc_wait_reference_valid_ = true;
            return true;
        }
        if ((c.dc2ty || c.dc2fl || c.dc2sc) && dc2ty_draw_pending_) {
            // TY 0x41DFB6 publishes authored drawing before a wait. The
            // timer-arm branch above returns without publishing anything.
            compose_scene();
            dc2pc_displayed_frame_ = scene_frame_;
            dc2pc_black_ = false;
            dc2ty_draw_pending_ = false;
        }
        script_wait_ms_ = c.p1 ? count * unit : -1;
        if (c.p2 & 4) {
            // Native 0x422501 advances the reference by the full interval,
            // so successive timer waits keep cadence even after a late tick.
            dc2pc_wait_reference_ms_ += count * unit;
            script_wait_ms_ = std::max(0.0, dc2pc_wait_reference_ms_ - dc2pc_clock_ms_);
        }
        // The native timer-reference branch precedes input/skip handling.
        script_wait_skippable_ = ((c.p2 & 1) != 0 && !(c.p2 & 4)) || !input_skip_label_.empty();
        script_wait_pending_ = script_wait_ms_ != 0;
        return true;
    }
    if (c.kind == K::Param2 && c.opcode() == dc4::Opcode::WAIT && animation_enabled_) {
        // MesVM+0x7D8 = 200*p1 milliseconds; p2 enables input checking.
        if (c.p1 == 254) {
            double remaining = std::max({screen_effect_remaining_ms(),
                effect_pck_.active ? effect_pck_.duration_ms - effect_pck_.elapsed_ms : 0.0,
                transition_active_ ? transition_duration_ms_ - transition_elapsed_ms_ : 0.0,
                dc3_bg_pan_.active ? std::max(0.0, dc3_bg_pan_.duration_ms - dc3_bg_pan_.elapsed_ms) : 0.0});
            if (c.dsif || c.dc3wy || c.dc3dd) {
                for (const BstSprite& s : sprites_) {
                    if (s.fade.active())
                        remaining = std::max(remaining, (s.fade.duration_frames - s.fade.elapsed_frames) * 1000.0 / 60.0);
                    double move_frames = 0;
                    for (const auto& m : s.moves) move_frames += std::max<double>(0.0, double(m.frames) - double(m.ticks));
                    if (move_frames > 0) remaining = std::max(remaining, move_frames * 1000.0 / 60.0);
                }
            }
            if (remaining > 0) {
                script_wait_ms_ = remaining;
                script_wait_pending_ = true;
                script_wait_skippable_ = true;
                return true;
            }
            return true; // effect/audio wait is already host-driven
        }
        // Opcode 0x15(72) is the introductory wait before Kotori's song performance
        // (EFF\KTR.PCK / KotoRI_uta01.mpg). BGM 43's acapella intro lasts exactly 12.58s
        // (72 eighth-notes at 171.7 BPM), after which the chorus beat drops.
        const double standard_wait = c.p1 == 255 || (!c.p1 && c.p2) ? -1 : 200.0 * c.p1;
        script_wait_ms_ = (c.p1 == 72 && is_dc4_or_dc4ph_) ? 12580.0 : standard_wait;
        if (script_wait_ms_ != 0) {
            script_wait_pending_ = true;
            if (c.dc3pp) script_wait_skippable_ = (c.p2 != 0) || (script_wait_ms_ < 0) || !input_skip_label_.empty();
        }
        return true;
    }
    if (c.kind == K::Param2 && c.opcode() == dc4::Opcode::SYSTEM_SERVICE && animation_enabled_) {
        if (c.dc3pp && c.p1 == 210) {
            start_dc3pp_ending();
            return true;
        }
        if (c.dc2pc && c.p1 == 11 && c.p2 >= 1 && c.p2 <= 4) {
            start_dc2pc_grand_ending(c.p2);
            return true;
        }
        if (c.dc2fl && c.p1 == 11 && c.p2 <= 1) {
            start_dc2fl_ending(c.p2);
            return true;
        }
        if (c.p1 == 9) {
            if (c.dc3wy || c.dc3dd) {
                start_dc3_fandisk_ending(c.dc3dd);
                return true;
            }
            if (c.ds) {
                start_dalsegno_ending(c.dsif, c.p2 != 0);
                return true;
            }
            // MED sets bank3[0]=125 seconds before the native ED.PCK scroller.
            const int seconds = vm_.read_variable(3, 0);
            if (seconds > 0 && seconds <= 3600 && start_credits(uint32_t(seconds) * 1000)) {
                script_wait_pending_ = true;
                script_wait_ms_ = credits_duration_ms_;
            }
            return true;
        }
    }
    if (c.kind == K::Param2 && (c.opcode() == dc4::Opcode::WAIT_INPUT_ALT || c.opcode() == dc4::Opcode::WAIT_INPUT)) {
        if (mes_.dc2pc_story_controls && c.raw_op == 0x0A && !dc2pc_scene_buttons_.empty()) {
            dc2pc_button_wait_ = script_wait_pending_ = true;
            script_wait_skippable_ = false;
            script_wait_ms_ = -1;
            dc2pc_present_pending_ = dc2pc_black_ = false;
            scene_dirty_ = true;
            return true;
        }
        if (!buttons_.empty() || c.p1 == 0) {
            script_wait_pending_ = true;
            script_wait_ms_ = -1;
            if (c.dc3pp && buttons_.empty() && c.p1 == 0) script_wait_skippable_ = true;
            scene_dirty_ = true;
        } else if (c.p1 > 0 && animation_enabled_) {
            script_wait_pending_ = true;
            script_wait_ms_ = double(c.p1) * 16.6;
        }
        return true;
    }
    return false;
}

bool SceneRunner::dispatch_flow_command(const dc4::MesCommand& c, size_t& transfers) {
    using K = dc4::CmdKind;
    if (c.kind == K::Str && c.opcode() == dc4::Opcode::MOVIE) {
        scene_audio_.stop_for_movie();
        if (c.dc2dm && mes_.version == 0x9D72) clear_dc2dm_scene_controls();
        pending_movie_ = c.str;
        pending_movie_is_effect_ = false;
        return true;
    }
    if (((c.kind == K::ParamStr && (c.p1 == 2 || c.p1 == 3)) ||
         (c.kind == K::Str && (c.ds || c.classic_dc2() || c.dcpc))) &&
        c.opcode() == dc4::Opcode::INPUT_SKIP_TARGET) {
        input_skip_label_ = c.str;
        return true;
    }
    if (c.kind == K::Words4 && c.opcode() == dc4::Opcode::PHONE_CHAT) {
        // COMU phone chat manager (MesVM case 171 at 0x430710).
        if (!comu_command(c.words[0], c.words[1], c.words[2], c.words[3]))
            reject_unknown_command(c, "COMU selector");
        return true;
    }
    if ((c.kind == K::Str && (c.opcode() == dc4::Opcode::TRANSFER || c.opcode() == dc4::Opcode::TRANSFER_ALT)) ||
        (c.kind == K::ParamStr && c.opcode() == dc4::Opcode::TRANSFER_WITH_PARAM)) {
        if (c.str.empty() || c.str[0] == ':' ||
            static_cast<unsigned char>(c.str[0]) < 0x20 ||
            static_cast<unsigned char>(c.str[0]) >= 0x7F) {
            return true;
        }
        if (++transfers > 64) {
            last_error_ = "too many script transfers without dialogue";
            scene_end_ = true;
            return true;
        }
        if (c.dc1()) {
            if ((c.dcpc && c.raw_op == 0x36) || (c.dc1_fandisk() && c.raw_op == 0x31))
                award_dcpc_replay(script_name_);
            dcpc_clear_progress_pending_ |= merge_dcpc_clear_progress();
            if (dcpc_clear_progress_pending_ && save_load_allowed())
                dcpc_clear_progress_pending_ = !persist_dcpc_clear_progress();
        }
        std::string name = c.str;
        std::string system_name = name;
        std::transform(system_name.begin(), system_name.end(), system_name.begin(),
                       [](unsigned char ch) { return char(std::tolower(ch)); });
        if (system_name.size() > 4 && system_name.substr(system_name.size() - 4) == ".mes") {
            system_name.resize(system_name.size() - 4);
        }
        if (dcpc_config_active() && !dcpc_config_return_.empty() && system_name == "advmenu") {
            return resume_dcpc_config();
        }
        if (use_system_menu_ && (system_name == "main" || system_name == "start" ||
            system_name == "config" || system_name == "save" || system_name == "load" ||
            system_name == "cgmode" || system_name == "music" || system_name == "scemode" ||
            system_name == "sce_end" || (c.dc2dm && (system_name == "sc_end" || system_name == "option")) || (c.classic_dc2() && (system_name == "sc_end" || system_name == "option" ||
            system_name.rfind("title_",0)==0 || system_name.rfind("cg_",0)==0 ||
            (system_name.rfind("sce_",0)==0 && !(c.dc2ty && system_name == "sce_select")))))) {
            next_script_ = c.str;
            scene_end_ = true;
            return true;
        }
        if (name.size() < 4 || name.substr(name.size() - 4) != ".mes") name += ".mes";
        if (debug_) printf("scene jump -> %s\n", name.c_str());
        preserving_dialogue_history_ = true;
        const bool loaded = load_script(data_ + "/MES/" + name);
        preserving_dialogue_history_ = false;
        if (!loaded) {
            scene_end_ = true;
        }
        return true;
    }
    return false;
}

bool SceneRunner::dispatch_ui_chip_command(const dc4::MesCommand& c) {
    using K = dc4::CmdKind;
    const bool dc2pc = mes_.dc2pc_story_controls;
    const bool script_controls = dc2pc || c.dc1();
    auto& controls = script_controls ? dc2pc_scene_buttons_ : buttons_;
    if (c.ds && c.kind == K::Words4 && c.opcode() == dc4::Opcode::CHIP_ORIGIN) {
        // DSAO 0x40E4D0 stores only the destination origin.
        scene_chip_origin_x_ = int16_t(c.words[0]);
        scene_chip_origin_y_ = int16_t(c.words[1]);
        return true;
    }
    if ((c.dc2dm || c.dc3()) && c.kind == K::Words4 && c.opcode() == dc4::Opcode::CHIP_ORIGIN) {
        switch (c.words[2]) {
        case 0:
            scene_chip_origin_x_ = int16_t(c.words[0]);
            scene_chip_origin_y_ = int16_t(c.words[1]);
            break;
        case 1:
            scene_chip_origin_x_ += int16_t(c.words[0]);
            scene_chip_origin_y_ += int16_t(c.words[1]);
            break;
        case 2:
            scene_chip_source_x_ = int16_t(c.words[0]);
            scene_chip_source_y_ = int16_t(c.words[1]);
            break;
        case 3: {
            const int value = vm_.read_variable(c.words[3] >> 8, c.words[3] & 0xFF);
            scene_chip_source_x_ = int16_t(c.words[0]) * value;
            scene_chip_source_y_ = int16_t(c.words[1]) * value;
            break;
        }
        default:
            if (reject_unknown_command(c, "chip origin selector")) return true;
        }
        return true;
    }
    if (c.kind == K::Param2) {
        if (c.opcode() == dc4::Opcode::CLEAR_LAYOUT) {
            if (script_controls) {
                controls.clear();
                // D.C.P.C. paints the Character Selection panel before resetting controls.
                if (c.dc1()) captured_slider_ = -1;
                if (!c.dcpc && (!c.dc1() || c.p1 == 0)) {
                    scene_chips_.clear();
                    pending_scene_blit_ = false;
                }
                scene_dirty_ = true;
            }
            if (c.dc2dm) {
                buttons_.resize(std::min(buttons_.size(), dc2dm_toolbar_count_));
            } else if (dc4::is_dalsegno_version(mes_.version) || dc4::is_dc3_version(mes_.version)) {
                if (c.dsif && c.p1 == 255 && !scene_chips_.empty()) {
                    for (UiChip& ch : scene_chips_) {
                        if (ch.anim_duration_ms > 0) ch.anim_elapsed_ms = ch.anim_duration_ms;
                    }
                    scene_dirty_ = true;
                    snapshot_for_transition();
                    ds_keep_transition_snap_ = transition_pending_;
                }
                buttons_.clear();
                scene_chips_.clear();
                captured_slider_ = -1;
                ds_captions_.clear();
                dc3dd_grid_ = {};
                ds_has_caption_ = false;
                ds_focus_ = -1;
                scene_dirty_ = true;
            }
            pending_button_ = UiButton{};
            pending_has_button_ = false;
            return true;
        }
        if (c.opcode() == dc4::Opcode::END_CONTROL) {
            if (dc2pc) controls.clear();
            pending_has_button_ = false;
            return true;
        }
    }
    const bool is_button_chip_pos = (c.kind == K::Words4 && (c.opcode() == dc4::Opcode::TRANSFER_ALT || c.opcode() == dc4::Opcode::BUTTON_POSITION));
    const bool is_chip_pos = (c.kind == K::Words4 && (c.opcode() == dc4::Opcode::CHIP_POSITION || c.opcode() == dc4::Opcode::LEGACY_CHIP_POSITION_ALT || c.opcode() == dc4::Opcode::LEGACY_CHIP_POSITION));
    const bool is_chip_prop = (c.kind == K::Words4 && (c.opcode() == dc4::Opcode::CHIP || c.opcode() == dc4::Opcode::LEGACY_CHIP || c.opcode() == dc4::Opcode::MOVIE));
    const bool is_button_rect = (c.kind == K::Words4 && (c.opcode() == dc4::Opcode::CONTROL || c.opcode() == dc4::Opcode::JUMP || c.opcode() == dc4::Opcode::TRANSFER));
    const bool is_button_target = (c.kind == K::Str && pending_has_button_ &&
                                   (c.opcode() == dc4::Opcode::LOAD_SHEET || c.opcode() == dc4::Opcode::LEGACY_JUMP ||
                                    c.opcode() == dc4::Opcode::JUMP || c.opcode() == dc4::Opcode::LEGACY_BUTTON_TARGET ||
                                    c.opcode() == dc4::Opcode::LABEL));

    if (pending_scene_blit_ && !is_chip_prop) {
        pending_scene_blit_ = false;
    }

    if (is_button_chip_pos) {
        int src_x = (c.opcode() == dc4::Opcode::TRANSFER_ALT) ? (int16_t(c.words[0]) - int16_t(c.words[2])) : int(c.words[2]);
        int src_y = (c.opcode() == dc4::Opcode::TRANSFER_ALT) ? (int16_t(c.words[1]) - int16_t(c.words[3])) : int(c.words[3]);
        pending_scene_chip_ = UiChip{int16_t(c.words[0]), int16_t(c.words[1]),
                                     src_x, src_y, 0, 0, 0, true};
        pending_scene_blit_ = true;
        pending_chip_is_button_ = true;
        return true;
    }
    if (is_chip_pos) {
        pending_scene_chip_ = UiChip{int16_t(c.words[0]), int16_t(c.words[1]),
                                     c.words[2], c.words[3], 0, 0, 0, true};
        if (c.ds || c.dc1_fandisk()) {
            pending_scene_chip_.dst_x += scene_chip_origin_x_;
            pending_scene_chip_.dst_y += scene_chip_origin_y_;
        }
        if (c.dc2dm || c.dc3()) {
            pending_scene_chip_.dst_x += scene_chip_origin_x_;
            pending_scene_chip_.dst_y += scene_chip_origin_y_;
            pending_scene_chip_.src_x = int16_t(c.words[2]) + scene_chip_source_x_;
            pending_scene_chip_.src_y = int16_t(c.words[3]) + scene_chip_source_y_;
        }
        pending_scene_blit_ = true;
        pending_chip_is_button_ = false;
        return true;
    }
    if (is_chip_prop && pending_scene_blit_) {
        pending_scene_chip_.w = c.words[0];
        pending_scene_chip_.h = c.words[1];
        pending_scene_chip_.sheet = c.words[2];
        if ((c.dc1() || ((c.dc2ty || dc2pc) && !(c.words[2] & 0x40))) && !pending_chip_is_button_) {
            pending_scene_chip_.w -= pending_scene_chip_.src_x;
            pending_scene_chip_.h -= pending_scene_chip_.src_y;
        }
        int state = (c.words[3] == 99 || c.words[3] == 9) ? 0 : c.words[3];
        if (c.dc1()) {
            pending_scene_chip_.sheet &= 0x7F;
            if (pending_chip_is_button_ && !controls.empty() &&
                configure_dcpc_slider(controls.back(), pending_scene_chip_, state)) {
                pending_scene_blit_ = false;
                return true;
            }
        }
        const bool is_ds_chip = dc4::is_dalsegno_version(mes_.version) || dc4::is_dc3_version(mes_.version);
        if (is_ds_chip && !buttons_.empty()) {
            if (c.words[3] == 5) {
                auto& btn = buttons_.back();
                btn.is_slider = true;
                btn.slider_left = pending_scene_chip_.dst_x;
                btn.slider_right = pending_scene_chip_.dst_y;
                btn.slider_count = pending_scene_chip_.src_x;
                btn.slider_bank = pending_scene_chip_.src_y;
                btn.slider_index = c.words[0];
                pending_scene_blit_ = false;
                return true;
            }
            if ((is_dc3pp_profile_ || (ds_music_active_ && (is_dc3wy_profile_ || is_dc3dd_profile_))) &&
                c.words[3] == 2 && buttons_.back().is_slider && pending_scene_chip_.w > 0) {
                buttons_.back().slider_fill = pending_scene_chip_;
                pending_scene_blit_ = false;
                return true;
            }
            if (c.words[3] == 6 && buttons_.back().is_slider) {
                buttons_.back().knob[0] = pending_scene_chip_;
                buttons_.back().has_knob = true;
                pending_scene_blit_ = false;
                return true;
            }
            if (c.words[3] == 8 && buttons_.back().is_slider) {
                buttons_.back().knob[1] = pending_scene_chip_;
                pending_scene_blit_ = false;
                return true;
            }
            if (c.words[3] == 10 && buttons_.back().is_slider) {
                buttons_.back().slider_caption = pending_scene_chip_;
                pending_scene_blit_ = false;
                return true;
            }
        }
        if (pending_chip_is_button_) {
            if (!controls.empty() && state >= 0 && state < 3) {
                controls.back().state[state] = pending_scene_chip_;
                if (is_ds_chip || script_controls) controls.back().layers[state].push_back(pending_scene_chip_);
            }
        } else {
            scene_chips_.push_back(pending_scene_chip_);
            if (c.dc2ty || c.dc2fl || c.dc2sc) dc2ty_draw_pending_ = true;
        }
        pending_scene_blit_ = false;
        scene_dirty_ = true;
        return true;
    }
    if (is_button_rect) {
        const float scale = script_controls ? 1.2f : (c.dc2dm || c.dc3()) ? 1.25f : 1.0f;
        pending_button_ = UiButton{};
        pending_button_.x = int(std::lround(int16_t(c.words[0]) * scale));
        pending_button_.y = int(std::lround(int16_t(c.words[1]) * scale));
        pending_button_.w = int(std::lround(int16_t(c.words[2]) * scale)) - pending_button_.x;
        pending_button_.h = int(std::lround(int16_t(c.words[3]) * scale)) - pending_button_.y;
        if (script_controls) pending_button_.x += 160;
        pending_has_button_ = true;
        return true;
    }
    if (is_button_target) {
        pending_button_.action = c.str;
        controls.push_back(pending_button_);
        pending_has_button_ = false;
        return true;
    }
    return false;
}

void SceneRunner::handle_transition_command(const dc4::MesCommand& c, bool modern_dc4) {
    if (c.ds && !c.dsif && c.p1 != 32) flush_dalsegno_camera();
    if (c.dc2dm && mes_.version == 0x9D72) {
        if (c.p1 == 16) {
            start_dc3_break(c.p2);
            scene_dirty_ = true;
            return;
        }
        if (start_dc2dm_transition(c.p1, c.p2)) return;
    }
    if (c.dc3()) {
        if (c.p1 == 32) std::fill(pending_sprites_.begin(), pending_sprites_.end(), false);
        if (c.p1 == 9) {
            draw(-1);
            Image snap;
            snap.w = kScreenW;
            snap.h = kScreenH;
            snap.name = ":capture";
            snap.rgba = frame_;
            layers_[1] = std::move(snap);
            dc3pp_bg_offset_x_ = 0;
            dc3pp_bg_offset_y_ = 0;
            scene_dirty_ = true;
            return;
        }
        if (c.p1 == 3 || c.p1 == 4 || c.p1 == 6 || (c.p1 == 17 && !(c.dc3pp && c.p2 == 1))) {
            ds_screen_black_ = false;
            if (c.dc3pp) dc2dm_transition_.black = false;
            start_dalsegno_shake(c.p1, c.p2);
            return;
        }
        if (c.p1 == 16) {
            if (c.dc3pp) dc2dm_transition_.black = false;
            start_dc3_break(c.p2);
            if (!dalsegno_dialogue_controls()) buttons_.clear();
            scene_chips_.clear();
            ds_captions_.clear();
            ds_has_caption_ = false;
            ds_focus_ = -1;
            captured_slider_ = -1;
            scene_dirty_ = true;
            return;
        }
        if (c.p1 == 51 || c.p1 == 52) { start_dalsegno_sprite_reaction(c.p1, c.p2); return; }
        if (c.dc3wy || c.dc3dd) {
            if (c.p1 == 5) {
                ds_screen_black_ = false;
                finish_transition();
                scene_dirty_ = true;
                return;
            }
            if (c.p1 == 2) {
                if (!dalsegno_dialogue_controls()) buttons_.clear();
                scene_chips_.clear();
                ds_captions_.clear();
                dc3dd_grid_ = {};
                ds_has_caption_ = false;
                ds_focus_ = -1;
                captured_slider_ = -1;
                scene_dirty_ = true;
                if (animation_enabled_ && effects_enabled_ && visual_effects_enabled_) {
                    snapshot_for_transition();
                    ds_screen_black_ = true;
                    transition_type_ = 0;
                    start_transition(20 * (int(c.p2) + 1), false);
                    if (transition_active_) {
                        script_wait_ms_ = transition_duration_ms_;
                        script_wait_pending_ = script_wait_skippable_ = true;
                    }
                }
                return;
            }
            if (c.p1 == 1) {
                if (!transition_pending_ || transition_snap_.empty()) {
                    transition_snap_.assign(frame_.size(), 0);
                    for (size_t i = 3; i < transition_snap_.size(); i += 4) transition_snap_[i] = 255;
                    transition_pending_ = true;
                }
                ds_screen_black_ = false;
                transition_type_ = 0;
                start_transition(20 * (int(c.p2) + 1), false);
                if (transition_active_) {
                    script_wait_ms_ = transition_duration_ms_;
                    script_wait_pending_ = script_wait_skippable_ = true;
                }
                return;
            }
            if (c.p1 == 0 || c.p1 == 21) {
                ds_screen_black_ = false;
                if (c.p1 == 0) {
                    const std::string cur_stem = dc4::save_lower(std::filesystem::path(script_name_).stem().string());
                    const auto bg_it = layers_.find(1);
                    const std::string bg_name = (bg_it != layers_.end() && bg_it->second.valid())
                        ? dc4::save_lower(bg_it->second.name) : std::string{};
                    const bool gallery_tab_swap = (cur_stem.rfind("sce_", 0) == 0 || cur_stem.rfind("cg_", 0) == 0) &&
                        (bg_name.find("sceback") != std::string::npos || bg_name.find("cgback") != std::string::npos);
                    if (gallery_tab_swap) {
                        finish_transition();
                        transition_pending_ = false;
                        scene_dirty_ = true;
                        return;
                    }
                }
                if (c.p1 == 21) start_dalsegno_wipe(c.p2);
                else start_transition(24 * (int(c.p2) + 1), false);
                if (transition_active_) {
                    script_wait_ms_ = transition_duration_ms_;
                    script_wait_pending_ = script_wait_skippable_ = true;
                }
                return;
            }
        }
    }
    if (c.dc3pp) {
        if (c.p1 == 2 || c.p1 == 20) {
            if (!dc2dm_transition_.pending) snapshot_dc2dm_transition();
            if (!dalsegno_dialogue_controls()) buttons_.clear();
            scene_chips_.clear();
            ds_captions_.clear();
            ds_has_caption_ = false;
            ds_focus_ = -1;
            captured_slider_ = -1;
            scene_dirty_ = true;
        }
        if (c.p1 == 5 && start_dc2dm_transition(0, 1)) return;
        if (start_dc2dm_transition(c.p1, c.p2)) return;
    }
    if (c.classic_dc2() && start_dc2ty_transition(c.p1, c.p2)) return;
    if (c.classic_dc2()) {
        start_dc2pc_transition(c.p1);
        return;
    }
    transition_type_ = c.p1;
    if (c.dsif) {
        if (c.p1 == 1) {
            if (!transition_pending_ || transition_snap_.empty()) {
                transition_snap_.assign(frame_.size(), 0);
                for (size_t i = 3; i < transition_snap_.size(); i += 4) transition_snap_[i] = 255;
                transition_pending_ = true;
            }
            transition_type_ = 0;
            start_transition(30 * (int(c.p2) + 1));
            if (transition_active_) {
                script_wait_ms_ = transition_duration_ms_;
                script_wait_pending_ = script_wait_skippable_ = true;
            }
            return;
        }
        if (c.p1 == 2) {
            buttons_.clear();
            scene_chips_.clear();
            ds_captions_.clear();
            ds_has_caption_ = false;
            ds_focus_ = -1;
            captured_slider_ = -1;
            scene_dirty_ = true;
            if (animation_enabled_ && effects_enabled_ && visual_effects_enabled_) {
                snapshot_for_transition();
                ds_fade_out_pending_ = true;
                ds_fade_out_frames_ = 24 * (int(c.p2) + 1);
            }
            return;
        }
        if (c.p1 == 3 || c.p1 == 4 || c.p1 == 6 || c.p1 == 17) {
            start_dalsegno_shake(c.p1, c.p2);
            return;
        }
        if (c.p1 == 5) {
            ds_fade_out_pending_ = false;
            finish_transition();
            scene_dirty_ = true;
            return;
        }
        if (c.p1 == 51 || c.p1 == 52) {
            start_dalsegno_sprite_reaction(c.p1, c.p2);
            return;
        }
    }
    if (c.ds && !c.dsif && c.p1 == 1) {
        if (!transition_pending_ || transition_snap_.empty()) {
            transition_snap_.assign(frame_.size(), 0);
            for (size_t i = 3; i < transition_snap_.size(); i += 4) transition_snap_[i] = 255;
            transition_pending_ = true;
        }
        transition_type_ = 0;
        start_transition(20 * (int(c.p2) + 1), false);
        if (transition_active_) {
            script_wait_ms_ = transition_duration_ms_;
            script_wait_pending_ = script_wait_skippable_ = true;
        }
        return;
    }
    if (c.ds && c.p1 == 2) {
        buttons_.clear();
        scene_chips_.clear();
        ds_captions_.clear();
        dc3dd_grid_ = {};
        ds_has_caption_ = false;
        ds_focus_ = -1;
        captured_slider_ = -1;
        scene_dirty_ = true;
        if (animation_enabled_ && effects_enabled_ && visual_effects_enabled_) {
            snapshot_for_transition();
            ds_screen_black_ = true;
            transition_type_ = 0;
            start_transition(20 * (int(c.p2) + 1), false);
            if (transition_active_) {
                script_wait_ms_ = transition_duration_ms_;
                script_wait_pending_ = script_wait_skippable_ = true;
            }
        }
        return;
    }
    if (c.ds && !c.dsif && (c.p1 == 3 || c.p1 == 4 || c.p1 == 6 || c.p1 == 17)) {
        start_dalsegno_shake(c.p1, c.p2);
        return;
    }
    if (c.ds && !c.dsif && c.p1 == 5) {
        ds_fade_out_pending_ = false;
        ds_keep_transition_snap_ = false;
        ds_screen_black_ = false;
        finish_transition();
        scene_dirty_ = true;
        return;
    }
    if (c.ds && !c.dsif && (c.p1 == 51 || c.p1 == 52)) {
        start_dalsegno_sprite_reaction(c.p1, c.p2);
        return;
    }
    if (c.ds && c.p1 == 16) {
        start_dalsegno_break();
        return;
    }
    if (c.ds && (c.p1 == 0 || c.p1 == 21)) {
        if (c.p1 == 21) start_dalsegno_wipe(c.p2);
        else start_transition(54 * (int(c.p2) + 1));
        dc4::diag_trail_log("ds_trans p1=%d p2=%d active=%d dur=%.0fms layers=%zu black=%d",
                            int(c.p1), int(c.p2), int(transition_active_), transition_duration_ms_,
                            layers_.size(), int(ds_screen_black_));
        if (transition_active_) {
            script_wait_ms_ = transition_duration_ms_;
            script_wait_pending_ = script_wait_skippable_ = true;
        }
        return;
    }
    if (transition_pending_ && (modern_dc4 ? (c.p1 == 0 || c.p1 == 1) : (c.p1 == 0 && c.p2))) {
        start_transition(20 * (int(c.p2) + 1));
    }
    if (c.p1 == 21) {
        if (!transition_pending_ || transition_snap_.empty()) snapshot_for_transition();
        start_transition(modern_dc4 ? int(c.p2) * 12 : (c.p2 ? std::max(24, int(c.p2) * 12) : 30), !modern_dc4);
    }
    if (c.p1 == 32) {
        if (ds_keep_transition_snap_) {
            ds_keep_transition_snap_ = false;
        } else {
            snapshot_for_transition();
        }
    }
}

void SceneRunner::handle_load_slot_command(const dc4::MesCommand& c, bool modern_dc4) {
    std::string up;
    up.reserve(c.str.size());
    for (char ch : c.str) up.push_back(char(std::toupper((unsigned char)ch)));

    if (((c.dc2dm && mes_.version == 0x9D72) || c.dc3pp) && c.p1 == 12
            && (up.rfind("MSK\\", 0) == 0 || up.rfind("MSK/", 0) == 0 || up == "-")) {
        dc2dm_transition_mask_ = {};
        std::string err;
        if (up != "-") load_grp_crx(c.str, &dc2dm_transition_mask_, &err);
        return;
    }
    if (modern_dc4 && c.p1 == 21 && up.rfind("MSK\\", 0) == 0) {
        Image img;
        std::string err;
        mask_ = Image{};
        if (load_grp_crx(c.str, &img, &err)) { img.name = c.str; mask_ = std::move(img); }
        return;
    }
    if (modern_dc4 && c.p1 == 22 && up.find("EFFCHANGESCREEN") != std::string::npos) {
        Image img;
        std::string err;
        screen_effect_.clear();
        screen_effect_atlas_ = Image{};
        if (load_grp_crx(c.str, &img, &err)) { img.name = c.str; screen_effect_atlas_ = std::move(img); }
        return;
    }
    if (modern_dc4 && (c.p1 == 21 || c.p1 == 22) && c.str == "-") {
        if (c.p1 == 21) mask_ = Image{};
        else { screen_effect_.clear(); screen_effect_atlas_ = Image{}; }
        return;
    }
    if (is_dc4_or_dc4ph_ && (up.find("KTR.PCK") != std::string::npos || up.find("KTR01") != std::string::npos)) {
        effect_movie_ = "KotoRI_uta01.mpg";
    } else if (is_dc4_or_dc4ph_ && (up.find("KTR02.PCK") != std::string::npos || up.find("KTR02") != std::string::npos)) {
        effect_movie_ = "KotoRI_uta02.mpg";
    }
    load_slot(c.p1, c.str);
}

void SceneRunner::clear_sprites_after_background(const dc4::MesCommand& c) {
    if (c.dc1()) return;
    if (c.classic_dc2()) {
        // DC2PC raw30 dismisses native body layers 1..4 even
        // when bodies were loaded earlier in this command batch.
        // Layer 5 and retained assets/transforms are untouched.
        for (size_t i = 0; i < 4; ++i) {
            sprites_[i].visible = false;
            if (!sprites_[i].expression.empty()) sprites_[i].img = Image{};
            sprites_[i].expression.clear();
            sprites_[i].fade = BstSprite::Fade{};
        }
        return;
    }
    if (preserve_scene_) return;
    for (size_t i = 0; i < sprites_.size(); ++i) {
        if ((c.dc2dm || c.dc3pp || dc4_message_faces()) && (i == 8 || i == 9)) continue;
        if (c.ds && i == 13) continue;
        if (pending_sprites_[i]) continue;
        if (c.dc2dm || c.dc3pp) { release_dc2dm_sprite(i); continue; }
        sprites_[i].visible = false;
        sprites_[i].fade = BstSprite::Fade{};
    }
}

void SceneRunner::handle_background_command(const dc4::MesCommand& c, bool modern_dc4) {
    if (c.str == ":n") { preserve_scene_ = true; return; }
    if (c.str == ":r") { preserve_scene_ = false; return; }
    if (c.str.empty() || c.str[0] == ':') return;
    const bool is_bg = c.opcode() == dc4::Opcode::BACKGROUND || c.opcode() == dc4::Opcode::LEGACY_BACKGROUND;
    // Native background commit calls sub_425DB0, which resets the COMU timeline.
    if (modern_dc4 && is_bg) comu_command(65535, 0, 0, 0);
    if (!c.dc1() && !(c.dc3pp && c.str.front() == '*') &&
        c.str.find('\\') == std::string::npos && c.str.find('/') == std::string::npos) return;
    if (is_bg) {
        if (c.dc3()) { dc3pp_bg_offset_x_ = 0; dc3pp_bg_offset_y_ = 0; dc3_bg_pan_ = {}; }
        if (c.ds && !c.dsif && !preserve_scene_) ds_camera_locked_ = false;
        if (c.dc1()) {
            dcpc_background_offset_ = {};
            if (c.str.front() == '*') load_dcpc_gallery_image(c.str);
            else {
                if (dcpc_gallery_active_) reset_dcpc_gallery();
                if (load_layer(1, c.str)) award_dcpc_cg(c.str);
            }
        } else if (c.dc3pp && c.str.front() == '*') {
            uint16_t id = 0;
            const char* begin = c.str.data() + 1;
            const char* end = c.str.data() + c.str.size();
            const auto parsed = std::from_chars(begin, end, id);
            load_dalsegno_catalogue();
            if (parsed.ec == std::errc{} && parsed.ptr == end && id < ds_cg_names_.size()) {
                load_layer(1, ds_cg_names_[id]);
            }
            buttons_.clear();
            ds_captions_.clear();
            ds_has_caption_ = false;
            ds_focus_ = -1;
            captured_slider_ = -1;
        } else if (load_layer(1, c.str) && (c.ds || c.dc3()) && !ds_replay_active_) {
            award_dalsegno_cg(c.str);
        }
        scene_chips_.clear();
        if (c.dc2ty || c.dc2fl || c.dc2sc) dc2ty_draw_pending_ = true;
        if (c.dc2dm || c.dc3()) {
            scene_chip_origin_x_ = scene_chip_origin_y_ = 0;
            scene_chip_source_x_ = scene_chip_source_y_ = 0;
        }
        scene_dirty_ = true;
        clear_sprites_after_background(c);
        if (c.dsif && ds_fade_out_pending_) {
            ds_fade_out_pending_ = false;
            if (animation_enabled_ && effects_enabled_ && visual_effects_enabled_) {
                transition_type_ = 0;
                start_transition(ds_fade_out_frames_, false);
                if (transition_active_) {
                    script_wait_ms_ = transition_duration_ms_;
                    script_wait_pending_ = script_wait_skippable_ = true;
                }
            }
        }
        return;
    }
    if (c.opcode() == dc4::Opcode::LEGACY_SHEET_1) load_sheet(6, c.str);
    else if (c.opcode() == dc4::Opcode::LEGACY_SHEET_2) load_sheet(7, c.str);
    else if (c.opcode() == dc4::Opcode::LEGACY_SHEET_3) load_sheet(8, c.str);
}

bool SceneRunner::dispatch_layer_command(const dc4::MesCommand& c) {
    using K = dc4::CmdKind;
    const bool modern_dc4 = is_dc4_or_dc4ph_ && !c.dc2dm && !c.classic_dc2() &&
        (mes_.version == 0xAAB6 || mes_.version == 0xABB6);
    if ((c.dc2dm || c.ds || c.dc3()) && c.kind == K::ParamStr && c.opcode() == dc4::Opcode::LOAD_SHEET) {
        const int base = c.dc3pp ? 21 : c.dc3wy ? 28 : c.dc3dd ? 36 : c.dsif ? 29 : c.ds ? 26 : 21;
        load_sheet(c.p1 + base, c.str);
        return true;
    }
    if (c.kind == K::Param2 && c.opcode() == dc4::Opcode::TRANSITION) {
        handle_transition_command(c, modern_dc4);
        return true;
    }
    if (c.kind == K::ParamStr && (c.opcode() == dc4::Opcode::LOAD_SLOT || c.opcode() == dc4::Opcode::LEGACY_LOAD_SLOT)) {
        handle_load_slot_command(c, modern_dc4);
        return true;
    }
    if (c.kind == K::Param2 && c.opcode() == dc4::Opcode::COMMIT_TRANSITION) {
        mark_transition_frame(0x36);
        return true;
    }
    if (c.kind == K::Param2 && c.opcode() == dc4::Opcode::RESET_TRANSITION) {
        mark_transition_frame(0x37);
        std::fill(pending_sprites_.begin(), pending_sprites_.end(), false);
        return true;
    }
    if (c.kind == K::Words4 && c.opcode() == dc4::Opcode::COMMIT_LAYERS) {
        mark_transition_frame(0xB4);
        std::fill(pending_sprites_.begin(), pending_sprites_.end(), false);
        return true;
    }
    if (c.kind == K::Str && (c.opcode() == dc4::Opcode::BACKGROUND || c.opcode() == dc4::Opcode::LEGACY_BACKGROUND
            || c.opcode() == dc4::Opcode::LEGACY_SHEET_1 || c.opcode() == dc4::Opcode::LEGACY_SHEET_2
            || c.opcode() == dc4::Opcode::LEGACY_SHEET_3)) {
        handle_background_command(c, modern_dc4);
        return true;
    }
    return false;
}

bool SceneRunner::dispatch_sprite_command(const dc4::MesCommand& c) {
    using K = dc4::CmdKind;
    if (c.ds && c.kind == K::Words4) {
        if (c.raw_op == 0x7E) {
            const size_t index = c.words[3] ? c.words[3] & 15 : c.words[2];
            if (index >= 4 || c.words[3] == 255) return true;
            if (c.words[3] & 0x80) {
                auto& body = sprites_[index];
                body.finish_motion(); body.fade = {};
                pending_sprites_[index] = pending_sprites_[index + 4] = true;
                const double frames = c.words[1] * 12.0;
                if (animation_enabled_ && effects_enabled_ && frames > 0) {
                    body.fade.start_alpha = body.alpha;
                    body.fade.rate_per_frame = -255.0 / frames;
                    body.fade.duration_frames = frames;
                } else {
                    body.visible = sprites_[index + 4].visible = false;
                    body.alpha = 255;
                }
            } else if (c.words[3] & 0x40) {
                if (c.words[0] < 4) {
                    queue_sprite_entrance(index, c.words[0] == 0 ? 1 : c.words[0] == 1 ? 2 : 0,
                                          c.words[0] == 3 ? std::max(1u, c.words[1] * 12u) : 20);
                    pending_sprites_[index] = true;
                }
            } else {
                // DSAO.exe 0x00423575..0x0042359C: while camera-locked, 0x7E
                // (mode & 0x10) is ignored unless bank 3[98] names slot + 1.
                if (!c.dsif && (c.words[3] & 0x10) && ds_camera_locked_ &&
                    variable(3, 98) != int(index + 1)) {
                    return true;
                }
                set_sprite_transform(c.words[0], c.words[1], c.words[2], c.words[3]);
            }
            scene_dirty_ = true;
            return true;
        }
        if (c.raw_op == 0x82) {
            auto& cut = sprites_[12];
            if (!c.words[0] && !c.words[1] && !c.words[2] && !c.words[3]) {
                cut.finish_motion();
                cut.fade = {};
                cut.visible = false;
                cut.alpha = 255;
            } else if (c.words[3] & 0x80) {
                cut.finish_motion();
                cut.fade = {};
                pending_sprites_[12] = true;
                const double frames = std::max(1.0, c.words[1] * 12.0);
                if (animation_enabled_ && effects_enabled_) {
                    cut.fade.start_alpha = cut.alpha;
                    cut.fade.end_alpha = 0;
                    cut.fade.rate_per_frame = -255.0 / frames;
                    cut.fade.duration_frames = frames;
                } else {
                    cut.visible = false;
                    cut.alpha = 255;
                }
            } else if (c.words[3] & 0x40) {
                const uint32_t frames = c.words[0] == 3 ? std::max(1u, c.words[1] * 12u) : 20u;
                queue_sprite_entrance(12, c.words[0] == 0 ? 1 : c.words[0] == 1 ? 2 : 0, frames);
                pending_sprites_[12] = true;
            }
            scene_dirty_ = true;
            return true;
        }
        if (c.raw_op == 0x80) {
            if (!(c.words[2] & 0x10) && c.words[2] < 4)
                queue_sprite_move(c.words[2], int16_t(c.words[0]), int16_t(c.words[1]),
                                  c.words[3] ? c.words[3] * 6u : 60);
            return true;
        }
        if (c.raw_op == 0x8E) {
            if (c.dsif) {
                apply_dalsegno_camera(c.words[0], c.words[1], c.words[2], c.words[3]);
                return true;
            }
            if (c.words[1] == 100) preserve_scene_ = false;
            ds_camera_locked_ = true;
            ds_pending_camera_ = {true, c.words[0], c.words[1], c.words[2], c.words[3], ds_pending_camera_duration_};
            ds_pending_camera_duration_ = 0;
            return true;
        }
        if (c.raw_op == 0x7C || c.raw_op == 0x90 || c.raw_op == 0x91) {
            const bool root = c.raw_op == 0x7C;
            if (!root && c.words[0] >= 3) return true;
            const int slot = root ? 1 : 16 + c.words[0];
            if (!root && !layers_.count(slot)) {
                auto sheet = sheets_.find(slot);
                if (sheet == sheets_.end()) return true;
                layers_[slot] = std::move(sheet->second);
                sheets_.erase(sheet);
            }
            auto layer = layers_.find(slot);
            if (layer == layers_.end()) return true;
            auto& image = layer->second;
            auto [entry, inserted] = ds_background_motion_.try_emplace(slot);
            auto& motion = entry->second;
            if (inserted) {
                motion.to_x = image.native_x;
                motion.to_y = image.native_y;
            }
            motion.from_x = image.native_x;
            motion.from_y = image.native_y;
            if (root || c.raw_op == 0x90) motion.to_x = int16_t(c.words[root ? 0 : 1]);
            if (root || c.raw_op == 0x91) motion.to_y = int16_t(c.words[1]);
            const unsigned frames = !root ? c.words[2] * 12u :
                c.words[2] == 0 ? 120 : c.words[2] == 99 ? c.words[3] * 12u : (c.words[3] + 4u) * 15u;
            motion.elapsed_ms = 0;
            motion.duration_ms = frames * 1000.0 / 60;
            if (!animation_enabled_ || !effects_enabled_ || (root && c.words[2] == 1) || !frames) {
                if (root || c.raw_op == 0x90) image.native_x = motion.to_x;
                if (root || c.raw_op == 0x91) image.native_y = motion.to_y;
                ds_background_motion_.erase(slot);
            }
            image.native_placement = true;
            scene_dirty_ = true;
            return true;
        }
    }
    if (c.kind == K::ParamStr && (c.opcode() == dc4::Opcode::CHARACTER_LAYER || c.opcode() == dc4::Opcode::EFFECT_LAYER || c.opcode() == dc4::Opcode::FACE_LAYER)) {
        if (c.dc2dm || c.dc3pp) {
            if (c.p1 >= 4) return true;
            const size_t index = c.p1 + (c.opcode() == dc4::Opcode::FACE_LAYER ? 4 : 0);
            if (c.str == "-") {
                release_dc2dm_sprite(index);
            } else if (c.str == "." || c.str == "--") {
                // Layer reuse cannot restore a released handle; raw 2B reloads it.
                sprites_[index].visible = sprites_[index].img.valid();
                pending_sprites_[index] = sprites_[index].visible;
            }
            scene_dirty_ = true;
            return true;
        }
        if (c.classic_dc2()) {
            if (c.opcode() == dc4::Opcode::FACE_LAYER) {
                if (c.p1 < 5) load_bst_expression(c.p1, c.str);
                scene_dirty_ = true;
                return true;
            }
            if (c.p1 < 5) {
                const size_t index = c.p1;
                if (c.str == "-") {
                    sprites_[index].visible = false;
                    if (!sprites_[index].expression.empty()) sprites_[index].img = Image{};
                    sprites_[index].expression.clear();
                    sprites_[index].fade = BstSprite::Fade{};
                } else if (!c.str.empty()) {
                    std::string name = c.str == "--" ? sprites_[index].name : c.str;
                    if (!name.empty()) load_bst(int(index), name, int(index) + 4);
                }
            } else {
                // Native raw 2B accepts a mask to dismiss several body layers.
                const unsigned masks[] = {0x10, 0x20, 0x40, 0x80, 0x08};
                for (size_t i=0;i<5;++i) if (c.p1 & masks[i]) {
                    sprites_[i].visible = false;
                    sprites_[i].fade = BstSprite::Fade{};
                }
            }
            scene_dirty_ = true;
            return true;
        }
        // Native Circus ADV32 opcode mapping:
        // 0x3F: Character layer index 0..4 (mapped to slots 4..8 -> sprite index 0..4)
        // 0x40: Cut-in / Effect layer (slot 25 -> sprite index 12 in Arisa32)
        // 0x41: Face/expression sub-layer 0..4
        const bool dc4_effect = is_dc4_or_dc4ph_ &&
            (mes_.version == 0xAAB6 || mes_.version == 0xABB6) &&
            c.opcode() == dc4::Opcode::EFFECT_LAYER;
        int idx = -1;
        if (c.opcode() == dc4::Opcode::CHARACTER_LAYER) {
            if (c.p1 < 5) idx = int(c.p1);
        } else if (c.opcode() == dc4::Opcode::EFFECT_LAYER) {
            idx = dc4_effect ? 12 :
                (effect_sprite_ >= 0 && size_t(effect_sprite_) < sprites_.size()) ? effect_sprite_ : 12;
        } else if (c.opcode() == dc4::Opcode::FACE_LAYER) {
            if (c.ds && c.p1 < 4) idx = int(c.p1) + 4;
            else if (!c.ds && c.p1 < 5) idx = int(c.p1);
        }
        if (idx >= 0 && size_t(idx) < sprites_.size()) {
            if (dc4_effect && c.str == "-n") {
                // Native 0x40 -n sets slot 25's draw flag from p1; it is not a removal.
                sprites_[size_t(idx)].visible = c.p1 != 0;
                pending_sprites_[size_t(idx)] = c.p1 != 0;
                scene_dirty_ = true;
            } else if (c.str == "-" || c.str == "-n") {
                sprites_[size_t(idx)].visible = false;
                sprites_[size_t(idx)].fade = BstSprite::Fade{};
                pending_sprites_[size_t(idx)] = false;
                scene_dirty_ = true;
            } else if (c.str == ".") {
                sprites_[size_t(idx)].visible = true;
                pending_sprites_[size_t(idx)] = true;
                scene_dirty_ = true;
            } else if (c.str == "--") {
                if (!sprites_[size_t(idx)].name.empty()) {
                    sprites_[size_t(idx)].visible = true;
                    pending_sprites_[size_t(idx)] = true;
                } else {
                    sprites_[size_t(idx)].visible = false;
                    pending_sprites_[size_t(idx)] = false;
                }
                scene_dirty_ = true;
            }
        }
        return true;
    }
    if (c.kind == K::Words4 && c.opcode() == dc4::Opcode::SPRITE_TRANSFORM) {
        if (c.classic_dc2()) {
            if (c.raw_op == 0x64) {
                if (c.words[2] < 5) {
                    auto& s = sprites_[c.words[2]];
                    s.cur_x = int16_t(c.words[0]); s.cur_y = int16_t(c.words[1]);
                    s.scale = 1;
                } else if (c.words[2] == 255) {
                    // Native swaps the body image handles and names while
                    // preserving each layer's placement and zoom anchor.
                    auto& a = sprites_[0]; auto& b = sprites_[1];
                    std::swap(a.name, b.name); std::swap(a.image, b.image);
                    std::swap(a.img, b.img); std::swap(a.expression, b.expression);
                    std::swap(a.frame_cx, b.frame_cx); std::swap(a.frame_cy, b.frame_cy);
                    std::swap(a.canvas_w, b.canvas_w); std::swap(a.canvas_h, b.canvas_h);
                    std::swap(a.visible, b.visible);
                }
            } else if (c.words[3] < 5) {
                auto& s = sprites_[c.words[3]];
                s.cur_x = int16_t(c.words[0]); s.cur_y = int16_t(c.words[1]);
            } else if (c.words[3] >= 16 && c.words[3] < 20) {
                auto& s = sprites_[c.words[3]-16];
                s.scale = c.words[0] ? float(c.words[0])/100 : 1;
                s.x = int16_t(c.words[1]); s.y = int16_t(c.words[2]);
            } else if (c.words[3] == 255) {
                if (c.words[0] != 65535) sprites_[0].scale = float(c.words[0])/100;
                if (c.words[1] != 65535) sprites_[1].scale = float(c.words[1])/100;
            }
            scene_dirty_ = true;
            return true;
        }
        set_sprite_transform(c.words[0], c.words[1], c.words[2], c.words[3]);
        return true;
    }
    if (c.kind == K::Words4 && c.opcode() == dc4::Opcode::SPRITE_SLIDE) {
        queue_sprite_slide(c.words[0], c.words[1], c.words[2], c.words[3]);
        return true;
    }
    if (c.kind == K::Words4 && c.opcode() == dc4::Opcode::SPRITE_EFFECT) {
        queue_sprite_effect(c.words[0], c.words[1], c.words[2], c.words[3]);
        return true;
    }
    if (c.kind == K::Words4 && c.opcode() == dc4::Opcode::PLAY_EFFECT) {
        if (!effect_movie_.empty()) {
            pending_movie_ = effect_movie_;
            pending_movie_is_effect_ = true;
            effect_movie_.clear();
            return true;
        }
        if (c.words[3] == 4 && effect_pck_.valid()) {
            start_pck_effect(c.words[0], c.words[1], c.words[2]);
        }
        return true;
    }
    return false;
}

bool SceneRunner::dispatch_camera_command(const dc4::MesCommand& c) {
    using K = dc4::CmdKind;
    if (c.kind == K::Words4 && c.opcode() == dc4::Opcode::CAMERA_DURATION) {
        if (c.ds && !c.dsif && c.raw_op == 0x8A) {
            ds_pending_camera_duration_ = c.words[0];
            return true;
        }
        camera_duration_ = c.words[0];
        return true;
    }
    if (c.kind == K::Words4 && c.opcode() == dc4::Opcode::CAMERA && c.words[0] < 2) {
        apply_camera(c.words[0], c.words[1], c.words[2], c.words[3]);
        return true;
    }
    return false;
}

std::string SceneRunner::expand_dcpc_given_name(std::string text) {
    constexpr std::string_view marker = kDcpcGivenNameMarker;
    size_t at = text.find(marker);
    if (at == std::string::npos) return text;

    auto name = dcpc_given_name();
    std::u16string decoded;
    if (prefers_utf8_text() && decode_utf8(text, &decoded)) {
        const auto wide_name = decode_mes_text(name, true, false);
        name = std::wstring_convert<std::codecvt_utf8_utf16<char16_t>, char16_t>{}.to_bytes(wide_name);
    }
    do {
        text.replace(at, marker.size(), name);
        at = text.find(marker, at + name.size());
    } while (at != std::string::npos);
    return text;
}

std::string SceneRunner::expand_dcpc_speaker(std::string speaker) {
    if (speaker == "n") speaker = kDcpcGivenNameMarker;
    return expand_dcpc_given_name(std::move(speaker));
}

bool SceneRunner::dispatch_text_command(const dc4::MesCommand& c) {
    using K = dc4::CmdKind;
    if (c.kind != K::Text)
        return false;
    if ((c.classic_dc2() || c.dc2dm || c.dc1()) &&
            c.opcode() != dc4::Opcode::SPEAKER && c.opcode() != dc4::Opcode::DIALOGUE)
        return false;
    std::fill(pending_sprites_.begin(), pending_sprites_.end(), false);
    // Modern: 0x6A speaker, 0x6B.. line
    // DC2PC: 0x4B speaker, 0x4C dialogue; 0x4D is a UI caption companion.
    // Other Classic DC2: 0x4A speaker, 0x4B.. line
    // Classic DM: 0x4E speaker, 0x4F dialogue.
    if (c.opcode() == dc4::Opcode::SPEAKER || c.opcode() == dc4::Opcode::LEGACY_SPEAKER ||
        c.opcode() == dc4::Opcode::VOICE_ALT) {
        speaker_ = c.dc1() ? expand_dcpc_speaker(c.str) : dalsegno_text(c.str);
        return true;
    }
    if (c.opcode() == dc4::Opcode::CHAT_TEXT) {
        if (comu_group_)
            comu_message(c.str);
        current_line_.clear();
        speaker_.clear();
        scene_dirty_ = true;
        return true;
    }
    if (c.ds && !c.dsif) flush_dalsegno_camera();
    current_line_ = c.dc1() ? expand_dcpc_given_name(c.str) : dalsegno_text(c.str);
    if (c.ds && !current_line_.empty() && !ds_dialogue_buttons_.empty())
        buttons_ = ds_dialogue_buttons_;
    if (c.dc3() && !current_line_.empty() && !dc3_toolbar_buttons_.empty())
        buttons_ = dc3_toolbar_buttons_;
    if (c.dc2dm && (variable(3, 98) == 1 || variable(3, 98) == 2)) {
        const int index = variable(3, 98) == 1 ? 16 : 18;
        current_line_ = dc2dm_minigame_score_text(current_line_, variable(100, index), variable(100, index + 1));
    }
    schedule_dialogue_actions();
    if (c.classic_dc2() || c.dc1()) dc2pc_present_pending_ = dc2pc_black_ = false;
    return true;
}

bool SceneRunner::advance_to_next_text() {
    if (ds_name_pending_ || !ds_modal_buttons_.empty() || dalsegno_gallery_active()) return false;
    if (reviewing_dialogue() || sidebar_visible_ || scene_end_ || vm_.waiting_for_choice() || !pending_movie_.empty() || waiting_for_time()) return false;
    if (dcpc_title_hold_) finish_script_wait();
    last_error_.clear();
    const bool dc2pc = dc4::mes_uses_classic_dc2(mes_.dialect, mes_.version);
    const bool dcpc = dc4::is_dc1_dialect(mes_.dialect);
    // Record the last presented dialogue even when the interactive host did
    // not request a frame between advances. Pending commands stay off screen.
    if ((dc2pc || (dcpc && !current_line_.empty())) && animation_enabled_) draw(-1);
    if (dcpc) dc2pc_button_wait_ = false;
    script_wait_pending_ = false;
    script_wait_skippable_ = true;
    finish_animations(false);
    if (mes_.dialect == dc4::MesDialect::ClassicDM && mes_.version == 0x9D72)
        snapshot_dc2dm_transition();
    reset_sprite_motion_batch();
    if (!current_line_.empty()) {
        dialogue_batches_ = {}; collecting_dialogue_batch_ = false; dialogue_batch_index_ = 0;
    }
    if (dc2pc || dcpc) dc2pc_present_pending_ = true;
    dc2ty_draw_pending_ = false;
    scene_dirty_ = true;
    std::string prev_speaker = speaker_;
    std::string prev_line = current_line_;
    // Native DC4 0x4352D7 releases slot 31 when accepting the current line.
    if (dc4_message_faces() && !current_line_.empty()) release_dc4_message_face(8);
    speaker_.clear();
    current_line_.clear();
    std::fill(pending_sprites_.begin(), pending_sprites_.end(), false);
    pending_scene_blit_ = false;
    MesCommand c;
    size_t instructions = 0, transfers = 0;
    while (vm_.next(&c)) {
        if (++instructions > 100000) {
            last_error_ = "scene instruction budget exhausted before a dialogue or choice";
            scene_end_ = true;
            return false;
        }
        if (observer_) observer_(c, script_name_);
        c = dc4::mes_engine_command(c);
        if (((c.dcpc && c.raw_op == 0x37) || (c.dc1_fandisk() && c.raw_op == 0x31)) &&
                dc4::save_lower(c.str) == "advmenu" &&
                !dcpc_config_return_.empty() && dcpc_config_active()) {
            return resume_dcpc_config();
        }
        if(c.dc2dm && c.opcode()==dc4::Opcode::CHECKPOINT && !auto_save_path_.empty() && save_load_allowed())
            save_state(auto_save_path_);
        if (dispatch_command(c, transfers)) {
            if (script_wait_pending_ || scene_end_ || !pending_movie_.empty()) {
                flush_dalsegno_camera();
                return false;
            }
            if (!current_line_.empty()) { record_dialogue(); return true; }
            continue;
        }
    }
    flush_dalsegno_camera();
    if (vm_.waiting_for_choice()) {
        speaker_ = prev_speaker;
        current_line_ = prev_line;
        if (dc2pc || dcpc) dc2pc_present_pending_ = dc2pc_black_ = false;
        return false;
    }
    last_error_ = vm_.error();
    if (strict_opcodes_ && !last_error_.empty()) last_error_ = script_name_ + " " + last_error_;
    if (ds_replay_active_ && last_error_.empty() && vm_.ended()) {
        const std::string replay_end = (is_dalsegno_if_profile_ || is_dc3wy_profile_ || is_dc3dd_profile_)
            ? "sce_end" : "sc_end";
        std::string cur_stem = std::filesystem::path(script_name_).stem().string();
        for (char& ch : cur_stem) ch = char(std::tolower((unsigned char)ch));
        if (cur_stem != replay_end) {
            if (is_dc3_profile_) {
                exit_dc3_replay_with_break();
                return !current_line_.empty();
            }
            if (load_script(data_ + "/MES/" + replay_end + ".mes"))
                return advance_to_next_text();
        }
    }
    if (!last_error_.empty()) printf("VM: %s\n", last_error_.c_str());
    scene_end_ = true;
    return false;
}

}
