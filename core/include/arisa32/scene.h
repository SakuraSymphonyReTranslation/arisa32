// Portable scene runner for the D.C.4 reimplementation.
//
// Renders into a software RGBA framebuffer (kScreenW x kScreenH) so the same
// code runs on the desktop shell, in headless tests and on Android — the only
// platform-specific part left is presenting the finished frame.
//
// Executed graphics commands (see docs/render-progress.md for evidence/limits):
//   0x0F u8,u8   select transition mode
//   0x3C u8+str  load an image into a slot (1..3 background, 4..8 characters,
//                19..23 the same characters via the parallel path, 25..27 cuts)
//   0x8B u16x4   sprite scale + centre position
//   0x49 str     commit a background and its queued character changes
//   0x9D u16x4   scripted camera framing
// VM control flow and audio are handled by MesVm and SceneAudio.
#pragma once
#include "arisa32/audio.h"
#include "arisa32/crm.h"
#include "arisa32/crx.h"
#include "arisa32/mesfile.h"
#include "arisa32/messtream.h"
#include "arisa32/mesvm.h"
#include "arisa32/scene_audio.h"
#include "arisa32/voice.h"
#include "arisa32/dc2dm_minigame.h"
#include "arisa32/dc1_shoot_minigame.h"
#include "arisa32/dcsv_pinball_minigame.h"
#include "arisa32/dcsv_circus_party_minigame.h"

#include <cstdint>
#include <array>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace dc4scene {

enum class DcpcMenuExit { TitleLoad, SlotLoad, QuickLoad };

constexpr int kScreenW = 1280;
constexpr int kScreenH = 720;
constexpr int kDcpcCanvasW = 800;
constexpr int kDcpcCanvasH = 600;
constexpr int kDcpcViewportW = kScreenH * kDcpcCanvasW / kDcpcCanvasH;
constexpr int kDcpcViewportLeft = (kScreenW - kDcpcViewportW) / 2;
constexpr int kDcpcSaveIconCount = 18;
constexpr size_t kDcpcMaxGivenNameCharacters = 10;
constexpr size_t kDcpcMaxGivenNameBytes = 2 * kDcpcMaxGivenNameCharacters;

struct DcpcSaveMetadata {
    int character_icon = -1;
    std::u16string story_date;
    std::u16string timestamp;
};
DcpcSaveMetadata read_dcpc_save_metadata(const std::string& path);

// Decodes CP932 to UTF-16 through a host callback, Windows, or Linux iconv.
using SjisDecoder = std::u16string (*)(const std::string&);
extern SjisDecoder g_sjis_decoder;
std::u16string sjis_to_utf16(const std::string& s);

struct Image;
constexpr char16_t kInlineDash = u'\u2014';
constexpr char16_t kInlineMusicNote = u'\u266a';

// stb_truetype wrapper rasterizing one UTF-16 line into an RGBA buffer.
class FontRenderer {
public:
    FontRenderer() = default;
    ~FontRenderer();
    FontRenderer(const FontRenderer&) = delete;
    FontRenderer& operator=(const FontRenderer&) = delete;
    bool load(const std::string& path, int font_index, float pixel_size, bool native = true);
    bool load_memory(std::vector<uint8_t> data, int font_index, float pixel_size);
    bool is_pretendard_jp_bold() const { return pretendard_jp_bold_; }
    bool is_ms_gothic() const { return ms_gothic_; }
    // Renders white glyphs starting at x0 with the given baseline.
    // pixel_size overrides the font's own size (the engine uses 22px dialogue
    // and 18px names from one face). A dark outline is drawn under the glyphs.
    // output_scale maps logical coordinates and advances to output pixels;
    // glyphs are rasterized at that resolution, with a one-pixel black outline.
    // outlined=false keeps native labels that have no shadow or border plain.
    void rasterize_line(const std::u16string& text, int x0, int baseline,
                        std::vector<uint8_t>* rgba, int buf_w, int buf_h,
                        float pixel_size = 0, uint32_t rgb = 0xFFFFFF,
                        bool wide = false, uint32_t outline_rgb = 0,
                        bool fixed_grid = false, int tracking = 0,
                        float raster_size = 0, float output_scale = 1,
                        bool outlined = true, const Image* inline_dash = nullptr,
                        const Image* inline_note = nullptr) const;
    int glyph_advance(char16_t ch, float pixel_size = 0, bool wide = false,
                      bool fixed_grid = false, int tracking = 0,
                      const Image* inline_dash = nullptr, const Image* inline_note = nullptr) const;
    int text_width(const std::u16string& text, float pixel_size = 0, bool wide = false,
                   bool fixed_grid = false, int tracking = 0,
                   const Image* inline_dash = nullptr, const Image* inline_note = nullptr) const;
    std::pair<int, int> text_vertical_bounds(const std::u16string& text, float pixel_size = 0) const;

private:
    struct Glyph {
        int w = 0, h = 0, x = 0, y = 0, advance = 0;
        std::vector<uint8_t> coverage;
    };
    const Glyph& glyph(char16_t ch, int size, bool wide) const;
    mutable std::map<std::pair<int, char16_t>, Glyph> glyphs_;
    mutable std::map<int, void*> native_fonts_;
    void* native_dc_ = nullptr;
    std::u16string native_family_;
    std::vector<uint8_t> font_data_;
    void* font_ = nullptr;   // ::stbtt_fontinfo*
    float scale_ = 0;
    float pixel_size_ = 0;
    bool pretendard_jp_bold_ = false;
    bool ms_gothic_ = false;
};

struct Image {
    std::string name;
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    bool native_placement = false;
    float native_x = 0, native_y = 0, native_scale = 1;
    int native_alpha = 255;
    bool valid() const { return !rgba.empty(); }
};

void fit_gallery_image(const Image& image, int width, int height, std::vector<uint8_t>* frame);

struct SakuraSystem {
    struct Particle {
        float x = 0, y = 0, vy = 0, scale = 1, phase = 0, amplitude = 0;
        int row = 0, cell = 0, cell_ticks = 0;
        uint8_t alpha = 255;
    };
    bool active = false;
    bool vivid = false;
    bool classic_viewport = false;
    int type = 0, parameter = 0;
    double tick_remainder = 0;
    std::vector<Particle> particles;
    void initialize(uint32_t& random_state);
    void update(uint32_t elapsed_ms, uint32_t& random_state, int intensity_level = 2);
    void draw(std::vector<uint8_t>& frame, const Image& sheet, int intensity_level = 2) const;
private:
    void reset_particle(size_t index, int depth, uint32_t& random_state, bool initial = false);
};

struct FairyLightSystem {
    struct Particle {
        float x = 0, y = 0, vy = 0, phase = 0, amplitude = 0, alpha = 0;
        int drift = 0, row = 0, cell = 0, cell_ticks = 0;
        bool brightening = true;
    };
    bool active = false;
    int parameter = 0;
    double tick_remainder = 0;
    std::vector<Particle> particles;
    void initialize(uint32_t& random_state);
    void update(uint32_t elapsed_ms, uint32_t& random_state, int intensity_level = 2);
    void draw(std::vector<uint8_t>& frame, const Image& sheet, int intensity_level = 2) const;
private:
    void reset_particle(size_t index, int depth, uint32_t& random_state);
};

// One of the engine's BST sprite records.
struct BstSprite {
    std::string name;      // last script name, for "--" reuse
    std::string image;     // last resolved reference
    std::string expression; // DC2PC partial face overlay; body reference stays intact
    Image img;
    float scale = 1.0f;    // 0x8B operand 0, percent
    int x = kScreenW / 2, y = kScreenH / 2;
    // 0x8B mode-0 "current" position. The native pins the frame point (x, y)
    // at screen (cur + (x, y)): at scale 1 the canvas centre simply lands at
    // cur + (inner + size/2), and the 0x8B position acts as the zoom anchor.
    int cur_x = 0, cur_y = 0;
    // Canvas centre in the 1280-tall BST frame (inner offset + size/2).
    float frame_cx = 0, frame_cy = 0;
    int canvas_w = 0, canvas_h = 0;
    int alpha = 255;
    bool visible = false;
    int z = 0;
    int priority = 50;     // Native 0x8B mode 0x20; lower values draw first.
    struct Move {
        int from_x = 0, from_y = 0, to_x = 0, to_y = 0;
        uint32_t frames = 1, ticks = 0;
    };
    struct Wave {
        int amplitude = 0, start = 0, end = 0;
        uint32_t frames = 60, ticks = 0;
        double origin = 0;
    };
    std::deque<Move> moves;
    std::array<std::deque<Wave>, 2> waves;
    double motion_remainder = 0;
    bool relative_origin_valid = false;
    int relative_x = 0, relative_y = 0;
    bool moving() const { return !moves.empty() || !waves[0].empty() || !waves[1].empty(); }
    double position(int axis) const;
    void finish_motion();
    // 0x8C mode 0x80: the effect layer (a BST\CUT* cut-in) fades out through
    // its wipe mask; sub_447B00 queues alpha 255 -> 0 at 510/frames per frame,
    // so the sprite is fully transparent halfway through the duration.
    struct Fade {
        int start_alpha = 255, end_alpha = 0;
        double rate_per_frame = 0;
        double elapsed_frames = 0, duration_frames = 0;
        bool active() const { return duration_frames > 0 && elapsed_frames < duration_frames; }
    } fade;
};

// PCK animation effect (AdvData\GRP\EFF\ef*.PCK)
struct EffectPck {
    std::string name;
    std::vector<uint8_t> archive;
    std::vector<std::pair<uint32_t, uint32_t>> entries;
    bool active = false;
    double elapsed_ms = 0;
    double duration_ms = 0;
    int current_frame = -1;
    Image current_img;
    int x = 0, y = 0;
    int loop = 0;

    bool valid() const { return !entries.empty() && !archive.empty(); }
    void clear() {
        name.clear();
        archive.clear();
        entries.clear();
        active = false;
        elapsed_ms = 0;
        duration_ms = 0;
        current_frame = -1;
        current_img = Image{};
        x = 0;
        y = 0;
        loop = 0;
    }
};

// A UI chip: one blit from a sheet. 0x73 queues it on a widget, 0x7A draws it
// outright; 0x77 supplies the size, the sheet id and the state (99 = normal,
// 1 = hover, 2 = pressed).
struct UiChip {
    int dst_x = 0, dst_y = 0, src_x = 0, src_y = 0;
    int w = 0, h = 0;
    int sheet = 0;
    bool valid = false;
    int slide_x = 0;
    double anim_elapsed_ms = 0;
    double anim_duration_ms = 0;
};

// One COMU phone-chat timeline entry (MesVM case 171 / text case 109).
// Bubble rows crop GRP/SYSTEM/COMUCHIP.CRX at (420, 81*contact)..(740, ...+81)
// — avatar, name plate and blank bubble in one chip; stamps crop
// GRP/SYSTEM/comustamp.CRX at (80*stamp/8, 64*stamp%8), 79x63 per cell.
struct ComuItem {
    int contact = 0;        // contact row 0..10; ignored when stamp >= 0
    int stamp = -1;         // 0-based stamp cell when >= 0
    std::string text;       // SJIS bubble text; empty for stamps
};

struct ButtonCaption {
    int x = 0, y = 0, flags = 0;
    std::u16string text;
};

// One interactive widget from the UI script (0x72 hit rect + 0x54 action).
struct UiButton {
    int x = 0, y = 0, w = 0, h = 0;
    std::string action;
    UiChip state[3];
    std::array<std::vector<UiChip>, 3> layers;
    std::array<std::vector<ButtonCaption>, 3> captions;
    bool is_slider = false;
    int slider_bank = -1;
    int slider_index = 0;
    int slider_count = 0;
    int slider_left = 0;
    int slider_right = 0;
    bool has_knob = false;
    UiChip knob[2];
    UiChip slider_fill;
    UiChip slider_caption;
    std::array<int, 4> slider_stops{};
    std::string system_voice;
};

// Message-window layout, measured against a 1:1 (1280x720) real screenshot.
//
// The speaker name is *plain outlined text*, not a plate — the cyan
// parallelogram stored in MESWIN.CRX at (338,197) is the choice-selection
// box. Default dialogue cells advance 22px (11px for halfwidth characters).
struct MesWinLayout {
    int bg_x = 0, bg_y = 540, bg_w = kScreenW, bg_h = kScreenH - 540;
    int bg_src_x = 0, bg_src_y = 540;
    int text_x = 283, text_w = 660, text_baseline = 594;
    int name_x = 283, name_baseline = 540, name_font = 18;
    int font_size = 22;
    int line_spacing = 36;
    int max_lines = 2;
    // Patched MESWIN sheet: four 32x32 frames, 33px apart, starting at (36,0).
    int gear_x = 36, gear_y = 0, gear_w = 32, gear_h = 32;
};

struct DalSegnoPlayback {
    int character_interval_ms;
    int auto_delay_ms;
    bool wait_for_voice;
    bool stop_auto_at_choice;
    bool stop_skip_at_choice;
    bool skip_unread;
};

class SceneRunner {
public:
    explicit SceneRunner(const std::string& data_dir);
    ~SceneRunner();

    void set_font(const FontRenderer* font, const FontRenderer* textbox_font = nullptr) {
        font_ = font;
        textbox_font_ = textbox_font ? textbox_font : font;
    }
    void set_debug(bool on) { debug_ = on; }
    void set_strict_opcodes(bool on) { strict_opcodes_ = on; vm_.set_strict_opcodes(on); }
    void set_audio(dc4::AudioEngine* audio, dc4::VoiceArchive* voice);

    bool load_script(const std::string& mes_path, const std::string& entry_label = {});
    bool open_dalsegno_title(int reveal_chars = -1);
    // Seed the first authored DC2DM transition after load_script, before advance.
    bool seed_dc2dm_presentation(const std::vector<uint8_t>& rgba);
    bool start_dc2ty_title_exit(const std::vector<uint8_t>& outgoing, int parameter = 4);
    bool start_dcpc_menu_exit(const std::vector<uint8_t>& outgoing, DcpcMenuExit effect);
    bool update_classic_menu_exit(uint32_t elapsed_ms);
    void draw_classic_menu_exit(std::vector<uint8_t>* outgoing);
    // After seeding presentation, adopt the title asset the host kept playing on channel 0.
    bool seed_dc2dm_bgm(const std::string& asset);
    bool jump_to_label(std::string label);
    bool has_label(const std::string& label) const { return vm_.has_label(label); }
    const std::string& script_name() const { return script_name_; }
    using CommandObserver = std::function<void(const dc4::MesCommand&, const std::string&)>;
    void set_observer(CommandObserver observer) { observer_ = std::move(observer); }
    void set_auto_save_path(std::string path) { auto_save_path_=std::move(path); }
    void set_quick_save_available(bool available);
    bool quick_save_available() const { return quick_save_available_; }
    void set_latest_save_available(bool available) { latest_save_available_ = available; }
    bool latest_save_available() const { return latest_save_available_; }
    const std::string& pending_movie() const { return pending_movie_; }
    bool is_effect_movie() const { return pending_movie_is_effect_; }
    void finish_movie();
    bool open_dcpc_title();
    bool return_to_dcpc_title();
    bool dcpc_config_active() const;
    bool open_dcpc_config();
    bool dcpc_gallery_active() const { return dcpc_gallery_active_; }
    uint32_t dcpc_gallery_revision() const { return dcpc_gallery_revision_; }
    const Image* dcpc_gallery_image();
    bool load_dcpc_gallery_progress(const std::string& directory, std::string* error = nullptr);
    void load_dcpc_system_voice(const std::string& directory);
    void load_dcpc_given_name(const std::string& directory);
    std::string dcpc_default_given_name() const;
    std::string dcpc_given_name();
    bool set_dcpc_given_name(const std::string& name);
    // Hosts keep updating while a script wait is pending, then advance once
    // script_ready() is true. Input can finish a skippable wait/credit sequence.
    bool waiting_for_time() const {
        if (!script_wait_pending_) return false;
        if (script_wait_ms_ == kDc2dmVoiceWait) {
            if (dc4::is_dalsegno_version(mes_.version) || dc4::is_dc1_dialect(mes_.dialect)) {
                return audio_ && audio_->device_ready() && voice_playing() &&
                       audio_->master_volume() > 0 && audio_->user_volume(dc4::AudioGroup::Voice) > 0;
            }
            return dc2dm_voice_audible();
        }
        return script_wait_ms_ != 0;
    }
    bool script_ready() const { return !sidebar_visible_ && !reviewing_dialogue() &&
        !dalsegno_confirmation_active() && script_wait_pending_ && !waiting_for_time(); }
    void finish_script_wait();
    bool credits_active() const { return credits_active_ || dc2dm_ending_.active || ending_.active; }
    bool effect_pck_active() const { return effect_pck_.active; }
    void set_window_opacity(int percent);
    void set_effects_enabled(bool enabled);
    void set_visual_effects_enabled(bool enabled) {
        visual_effects_enabled_ = enabled;
        if (!enabled) visual_effect_level_ = 0;
        else if (visual_effect_level_ == 0) visual_effect_level_ = 2;
        scene_dirty_ = true;
    }
    void set_visual_effect_level(int level) {
        visual_effect_level_ = std::clamp(level, 0, 3);
        visual_effects_enabled_ = visual_effect_level_ > 0;
        scene_dirty_ = true;
    }
    int visual_effect_level() const { return visual_effects_enabled_ ? visual_effect_level_ : 0; }
    void set_dialogue_font_size(int size);
    void set_effect_speed(int native_0_to_11);
    void set_text_speed(int native_0_to_11);
    void set_character_volume(size_t id, int percent, bool muted = false) { scene_audio_.set_character_volume(id, percent, muted); }
    void prepare_system_voice() { scene_audio_.prepare_system_voice(); }
    void set_latin_mode(bool latin);
    bool latin_mode() const { return latin_mode_; }
    void set_use_system_menu(bool use) { use_system_menu_ = use; }
    bool use_system_menu() const { return use_system_menu_; }
    // Advances to (and including) the next dialogue line. Speaker names
    // (0x6A) are consumed on the way and stored separately.
    bool advance_to_next_text();

    const std::string& current_line() const { return current_line_; }
    const std::string& speaker() const { return speaker_; }
    // The history cursor does not move the live VM.
    bool browse_dialogue(int direction);
    bool reviewing_dialogue() const { return dialogue_cursor_ >= 0; }
    void return_to_dialogue() { dialogue_cursor_ = -1; }
    const std::string& displayed_line() const;
    const std::string& displayed_speaker() const;
    bool set_sidebar_visible(bool visible, bool animate_close = true);
    bool handle_dc2pc_back();
    bool sidebar_visible() const { return sidebar_visible_; }
    bool scene_ended() const { return scene_end_; }
    const std::string& next_script() const { return next_script_; }
    const std::string& last_error() const { return last_error_; }
    bool waiting_for_choice() const { return ds_modal_buttons_.empty() && vm_.waiting_for_choice(); }
    const std::vector<dc4::MesChoice>& choices() const { return vm_.choices(); }
    bool choose(size_t index) {
        if (sidebar_visible_ || reviewing_dialogue() || !waiting_for_choice()) return false;
        bool ok = vm_.choose(index);
        if (ok) {
            if (is_dc3pp_profile_) scene_audio_.play_se(223, false);
            dc3pp_hover_choice_ = -1;
            scene_dirty_ = true;
        }
        return ok;
    }
    int choice_at(int x, int y) const;
    bool handle_slider_touch(int action, int x, int y, std::string* triggered_action = nullptr);
    enum class UiKey { Next, Previous, Activate, Decrease, Increase };
    bool handle_dalsegno_key(UiKey key, std::string* action);
    bool dalsegno_menu_active() const;
    std::string dalsegno_back_action() const;
    bool dalsegno_name_pending() const { return ds_name_pending_; }
    bool dalsegno_name_confirming() const { return ds_name_confirming_; }
    const std::string& dalsegno_family_name() const { return ds_family_name_; }
    const std::string& dalsegno_given_name() const { return ds_given_name_; }
    bool set_dalsegno_name(const std::string& family, const std::string& given);
    bool handle_dacapo_action(const std::string& action);
    bool handle_dalsegno_action(const std::string& action);
    bool dalsegno_replay_active() const { return ds_replay_active_; }
    int dalsegno_replay_route() const { return ds_replay_route_; }
    int dalsegno_replay_page() const { return ds_replay_page_; }
    void restore_dalsegno_replay_state(bool active, int route, int page) {
        if (!active) return;
        ds_replay_active_ = true;
        ds_replay_route_ = route;
        ds_replay_page_ = page;
        set_variable(9, 7, 1);
    }
    bool dalsegno_confirmation_active() const { return !ds_modal_buttons_.empty(); }
    bool dalsegno_gallery_active() const { return ds_gallery_image_.valid(); }
    bool dc3pp_gallery_active() const {
        return is_dc3pp_profile_ && current_line_.empty() && buttons_.empty() &&
               ds_callbacks_[3] == "page_chk";
    }
    bool dalsegno_gallery_wiping() const { return dalsegno_gallery_active() && transition_active_; }
    const Image& dalsegno_gallery_image() const { return ds_gallery_image_; }
    uint32_t dalsegno_gallery_revision() const { return ds_gallery_revision_; }
    bool advance_dalsegno_gallery();
    void close_dalsegno_gallery();
    const std::vector<uint8_t>& dalsegno_gallery_frame(int width, int height);
    void recover_dalsegno_progress(const std::set<std::string>& read_lines, const std::string& save_dir);
    bool open_dalsegno_config();
    bool resume_dalsegno_config();
    bool load_dalsegno_system(const std::string& path, std::string* error = nullptr);
    bool load_dalsegno_profile(const std::string& path, std::string* error = nullptr);
    bool save_dalsegno_profile(const std::string& directory, std::string* error = nullptr);
    bool quit_requested() const { return ds_quit_requested_; }
    bool dalsegno_music_active() const { return ds_music_active_; }
    int dalsegno_music_track() const { return ds_music_track_; }
    int dalsegno_music_scroll() const { return ds_music_scroll_; }
    const std::vector<std::string>& dalsegno_music_titles() const { return ds_music_titles_; }
    bool dalsegno_music_checked(int track) const { return track >= 0 && track < int(ds_music_checks_.size()) && ds_music_checks_[size_t(track)]; }
    void sync_audio_from_slider(int bank, int index, int val);
    DalSegnoPlayback dalsegno_playback() const;
    float dalsegno_movie_gain() const;
    std::u16string visible_text() const;
    size_t visible_text_length() const;
    void set_pointer(int x, int y, bool down) {
        if (x != pointer_x_ || y != pointer_y_ || down != pointer_down_) ds_focus_ = -1;
        pointer_x_ = x; pointer_y_ = y; pointer_down_ = down;
        if (is_dc3pp_profile_ && waiting_for_choice()) {
            const int hovered = choice_at(x, y);
            if (hovered >= 0 && hovered != dc3pp_hover_choice_)
                scene_audio_.play_se(224, false);
            dc3pp_hover_choice_ = hovered;
        } else {
            dc3pp_hover_choice_ = -1;
        }
    }
    bool minigame_active() const;
    void minigame_pointer(int action, int x, int y);
    void minigame_key(Dc2dmMinigame::Key key);
    const Dc2dmMinigame* minigame() const { return minigame_.get(); }
    const Dc1ShootMinigame* dc1_shoot() const { return dc1_shoot_.get(); }
    const DcsvPinballMinigame* dcsv_pinball() const { return dcsv_pinball_.get(); }
    const DcsvCircusPartyMinigame* dcsv_circus_party() const { return dcsv_circus_party_.get(); }
    void set_message_visible(bool visible) { message_visible_ = visible; scene_dirty_ = true; }
    bool message_visible() const { return message_visible_; }
    void set_taskbar_visible(bool visible) { taskbar_visible_ = visible; scene_dirty_ = true; }
    bool taskbar_visible() const { return taskbar_visible_; }
    void toggle_taskbar() { taskbar_visible_ = !taskbar_visible_; scene_dirty_ = true; }
    void set_playback_modes(bool auto_mode, bool skip_mode) {
        if (auto_mode_active_ == auto_mode && skip_mode_active_ == skip_mode) return;
        auto_mode_active_ = auto_mode;
        skip_mode_active_ = skip_mode;
        scene_dirty_ = true;
    }
    bool replay_voice();
    bool voice_playing() const;
    // Voice file attached to the current line ("" when silent), for backlog rows.
    const std::string& last_voice() const { return scene_audio_.last_voice_name(); }
    // Default/headless execution settles effects immediately. Interactive hosts
    // opt in, feed elapsed milliseconds, and may finish effects while skipping.
    void set_animation_enabled(bool enabled);
    void update(uint32_t elapsed_ms);
    void finish_animations(bool finish_screen_effect = true);
    bool animating() const;
    bool particles_active() const { return particle_effects_visible() && (sakura_.active || rain_.active || fairy_lights_.active); }
    void start_dalsegno_fade_from_black(int frames = 24);
    float camera_scale() const { return camera_scale_; }
    // Native .dat saves for supported games; snapshots for legacy/checkpoints.
    bool save_state(const std::string& path, int dcpc_save_icon = -1);
    bool load_state(const std::string& path);
    bool save_load_allowed() const;
    // Restore normal persistence when a supported replay returns to its menu.
    void finish_replay();
    bool capture_state(std::vector<uint8_t>* bytes, std::string* error = nullptr);
    bool capture_pc_save(std::vector<uint8_t>* bytes, std::string* error = nullptr);
    uint32_t save_format_version() const { return mes_.version; }
    bool restore_state(const std::vector<uint8_t>& bytes, std::string* error = nullptr);
    bool restore_pc_save(const std::vector<uint8_t>& bytes, std::string* error = nullptr);
    int variable(uint16_t bank, uint16_t index) const { return vm_.read_variable(bank, index); }
    uint32_t script_position() const { return vm_.pos(); }
    uint32_t dc4_progress_awards() const { return vm_.dc4_progress_awards(); }
    void set_variable(uint16_t bank, uint16_t index, int value) {
        vm_.write_variable(bank, index, value);
        if (dc2dm_ui_ && bank == 9 && index == 7 && value != 0) sidebar_visible_ = false;
        if (is_dalsegno_profile_ && bank == 8) scene_dirty_ = true;
    }

    // Loads the message-window UI script (MES/win_size.mes) and the sheets it
    // blits from (0x3D registers a sheet at index slot + 37).
    bool load_sheets(const std::string& mes_path);
    bool load_ui_script(const std::string& mes_path);
    bool show_message_window(const std::string& path);

    // Renders the current state into the frame buffer (RGBA, kScreenW*kScreenH*4).
    void draw(int reveal_chars);
    // Fresh scene-only preview, before transitions/message UI. Does not advance
    // the VM or animation clocks; dimensions must fit the logical canvas.
    std::vector<uint8_t> capture_thumbnail(int width, int height);
    // Shows the next-page gear after the text while waiting for a click.
    void set_wait_marker(bool on) { wait_marker_ = on; }
    void set_wait_frame(int frame) { wait_frame_ = frame; }
    const std::vector<uint8_t>& frame() const { return frame_; }

    // Returns the action tag of the widget under (x, y), or nullptr.
    const std::string* hit_test(int x, int y) const;
    void play_dcpc_button_voice(int x, int y);

    // Test hooks.
    void dump_sprites() const;
    const BstSprite& sprite(size_t i) const { return sprites_[i]; }
    const std::vector<UiButton>& buttons() const { return buttons_; }

    bool load_grp_crx(const std::string& rel, Image* out, std::string* err) const;

private:
    bool capture_state(std::vector<uint8_t>* bytes, std::string* error, int dcpc_save_icon);
    bool mes_exists(const std::string& name) const;
    void load_slot(int slot, const std::string& raw);
    void load_bst(int idx, const std::string& name, int slot);
    bool dispatch_dc2dm_message_face(const dc4::MesCommand& command);
    bool dc4_message_faces() const;
    void release_dc4_message_face(size_t index);
    bool dispatch_dc4_message_face(const dc4::MesCommand& command);
    void draw_dc4_message_face();
    void draw_dc2dm_message_face();
    void release_dc2dm_sprite(size_t index);
    bool load_bst_expression(int idx, const std::string& name);
    void load_preload(int slot, const std::string& name);
    bool load_layer(int layer, const std::string& path);
    void load_sheet(int id, const std::string& path);
    void load_dcpc_sheet(int slot, const std::string& path);
    void set_sprite_transform(uint16_t scale_pct, uint16_t x, uint16_t y,
                              uint16_t mode);
    void draw_message_window(int reveal_chars);
    void load_dc2pc_sidebar();
    void draw_dcpc_sidebar_date();
    void load_classic_dialogue_buttons(dc4::MesStream& stream);
    bool dcpc_dialogue_available() const;
    bool story_button_wait() const;
    void reset_dialogue_history();
    void record_dialogue();
    void blit_chip(const UiChip& ch, int alpha);
    void draw_text_line(const std::string& sjis, int reveal);
    void draw_choices();
    void draw_dalsegno_choices();
    void load_dc2pc_choices(dc4::MesStream& stream);
    void draw_classic_choices();
    UiButton classic_choice_button(size_t index) const;
    struct CameraBounds {
        int min_x, max_x, min_y, max_y;
        bool contains(double x, double y) const {
            return min_x <= x && x <= max_x && min_y <= y && y <= max_y;
        }
    };
    CameraBounds camera_bounds() const {
        // DSIF allows the full half-screen offset from (512, 288), including both edges.
        const int dx = is_dalsegno_if_profile_ ? 640 : 639;
        const int dy = is_dalsegno_if_profile_ ? 360 : 359;
        return {512 - dx, 512 + dx, 288 - dy, 288 + dy};
    }
    void apply_camera(uint16_t mode, uint16_t scale_pct, uint16_t x, uint16_t y);
    void apply_dalsegno_camera(uint16_t mode, uint16_t scale_pct, uint16_t x, uint16_t y,
                               uint16_t duration_override = 0);
    void flush_dalsegno_camera();
    void update_dalsegno_camera(double elapsed_ms, bool finish = false);
    void reset_camera();
    void queue_sprite_slide(uint16_t x, uint16_t y, uint16_t target, uint16_t mode);
    void queue_sprite_move(size_t index, int x, int y, uint32_t frames);
    void queue_sprite_entrance(size_t index, uint16_t kind, uint32_t frames);
    void update_sprite_motion(double elapsed_ms);
    void reset_sprite_motion_batch();
    bool collect_dialogue_command(const dc4::MesCommand& command);
    void schedule_dialogue_actions();
    void run_dialogue_action(int kind, int index);
    void update_dialogue_actions(double elapsed_ms);
    void finish_dialogue_actions();
    // 0x8C: effect-layer fade (MesVM case 140 -> sub_447B00).
    void queue_sprite_effect(uint16_t w0, uint16_t w1, uint16_t w2, uint16_t w3);
    // COMU phone chat: 0xAB modes and 0x6D messages (MesVM case 171/109).
    bool comu_command(uint16_t w0, uint16_t w1, uint16_t w2, uint16_t w3);
    void comu_message(const std::string& str);
    void draw_comu();
    bool start_credits(uint32_t duration_ms);
    void draw_credits();
    bool start_dc2dm_ending();
    void draw_dc2dm_ending();
    void finish_dc2dm_ending(bool skipped);
    bool start_dc3pp_ending();
    bool start_dalsegno_ending(bool is_dsif, bool route_mode);
    bool start_dc3_fandisk_ending(bool is_dd);
    bool start_dc2pc_grand_ending(int variant);
    bool start_dc2fl_ending(int mode);
    bool start_dcpc_staff_ending();
    void draw_multi_ending();
    void finish_multi_ending(bool skipped);
    struct EndingArchive;
    static void draw_scrolling_pck(std::vector<uint8_t>& frame, const EndingArchive& archive,
                                   std::map<size_t, Image>& cache, double scroll_px,
                                   double x_center_or_left, bool centered, int page_h,
                                   int canvas_w, int canvas_h, std::string* error);
    static void draw_pck_slideshow(std::vector<uint8_t>& frame, const EndingArchive& archive,
                                   std::map<size_t, Image>& cache, double elapsed_ms, double slide_ms,
                                   double fade_ms, double dx, double dy,
                                   int canvas_w, int canvas_h, std::string* error);
    bool load_pck_effect(const std::string& rel);
    void start_pck_effect(uint16_t w0, uint16_t w1, uint16_t w2);
    void update_pck_effect(double elapsed_ms);
    bool decode_pck_frame(size_t index, Image* out);
    // 0xB4/0x36/0x37 transition frame markers (see docs/vm-progress.md).
    void mark_transition_frame(int kind);
    void start_transition(int frames = 30, bool scale_speed = true);
    void finish_transition();
    void start_dalsegno_wipe(int parameter);
    void snapshot_for_transition();
    void draw_transition(uint8_t* dst);
    void compose_scene();
    void prepare_classic_transition(int mode);
    void begin_classic_transition(int mode);
    void wait_for_classic_transition();
    void blend_classic_crossfade();
    void start_dc2pc_transition(int mode);
    void update_dc2pc_transition(uint32_t elapsed_ms);
    void finish_dc2pc_transition();
    void draw_dc2pc_transition();
    bool start_dc2ty_transition(int mode, int parameter);
    void tick_dc2ty_transition();
    void draw_dc2ty_circles();
    bool start_dc2dm_transition(int mode, int speed);
    void draw_dc2dm_scene_controls();
    void draw_ds_menu_overlays(bool ignore_hide = false);
    void draw_ui_button(const UiButton& b, int state);
    void draw_ds_slider(const UiButton& b, bool hover, bool captured);
    void clear_dc2dm_scene_controls();
    void snapshot_dc2dm_transition();
    void finish_dc2dm_transition();
    void draw_dc2dm_transition();
    bool particle_effects_visible() const;
    void start_dalsegno_lens(int density);
    void draw_dalsegno_lens();
    void update_sakura(uint32_t elapsed_ms);
    void draw_sakura();
    bool dispatch_dc4_effect_command(const dc4::MesCommand& c);
    bool dispatch_classic_dc2_effect(const dc4::MesCommand& c);
    bool dispatch_dc2dm_effect(const dc4::MesCommand& c);
    bool dispatch_dc3_effect(const dc4::MesCommand& c);
    void clear_particle_effects();
    void recover_script_particles(size_t up_to_pc);
    int effect_random(int range);
    void start_screen_effect(int type, int duration);
    void update_screen_effect(uint32_t elapsed_ms);
    void draw_screen_effect();
    double screen_effect_remaining_ms() const;

    bool dispatch_command(const dc4::MesCommand& c, size_t& transfers);
    bool dispatch_dalsegno_ui(const dc4::MesCommand& c);
    void load_dalsegno_upper_menu();
    void load_dc3_sidebar();
    void draw_dc3_choices();
    int dc3_meswin_sheet() const { return is_dc3pp_profile_ ? 21 : is_dc3dd_profile_ ? 36 : 28; }
    int dc3_advmenu_sheet() const { return is_dc3pp_profile_ ? 22 : is_dc3dd_profile_ ? 37 : 29; }
    const char* dc3_advmenu_asset() const { return is_dc3pp_profile_ ? "SYSTEM/ADVMENU_CHIP" : "SYSTEM/ADVMENUCHIP"; }
    void draw_dalsegno_name();
    void draw_dalsegno_character_counters();
    std::string dalsegno_text(const std::string& text) const;
    void draw_dalsegno_captions(int active_button, int state);
    void draw_dalsegno_confirmation();
    void start_dalsegno_break(int parameter = 4);
    void finish_dalsegno_break();
    void draw_dalsegno_break();
    void start_dc3_break(int parameter = 4);
    void finish_dc3_break();
    void draw_dc3_break();
    void exit_dc3_replay_with_break();
    void start_dalsegno_shake(int mode, int parameter);
    void start_dalsegno_sprite_reaction(int mode, uint8_t mask);
    void draw_dalsegno_shake();
    void show_dalsegno_confirmation(int x, int y, int message, const std::string& yes, const std::string& no);
    void clear_dalsegno_modal();
    void commit_dalsegno_confirmation_dont_ask();
    void load_dalsegno_catalogue();
    void award_dalsegno_scene(const std::string& script);
    void award_dalsegno_cg(const std::string& name);
    bool open_dalsegno_gallery(const std::string& action);
    bool select_dalsegno_gallery_image(size_t index, size_t candidates);
    void reset_dalsegno_ui();
    bool dispatch_dalsegno_music(const dc4::MesCommand& c);
    bool play_dalsegno_music();
    void step_dalsegno_music(int direction);
    void refresh_dalsegno_music();
    void draw_dalsegno_music();
    int dalsegno_window_alpha() const;
    int dalsegno_audio_level(int enable_index, int volume_index) const;
    void sync_dalsegno_audio();
    void sync_dalsegno_audio_setting(uint16_t bank, uint16_t index);
    void update_dalsegno_music();
    bool touch_dalsegno_music_scroll(int action, int x, int y);
    bool restore_dc2pc_pc_save(const std::vector<uint8_t>& bytes, std::string* error,
                               bool ty = false, bool fl = false, bool sc = false);
    bool restore_dc2dm_pc_save(const std::vector<uint8_t>& bytes, std::string* error);
    bool capture_dcpc_pc_save(std::vector<uint8_t>* bytes, std::string* error,
                              int icon = -1, const dc4::MesCommand* autosave = nullptr);
    bool restore_dcpc_pc_save(const std::vector<uint8_t>& bytes, std::string* error);
    bool capture_dc1_fandisk_pc_save(std::vector<uint8_t>* bytes, std::string* error,
                                     int icon = -1, const dc4::MesCommand* autosave = nullptr);
    bool restore_dc1_fandisk_pc_save(const std::vector<uint8_t>& bytes, std::string* error);
    void set_dcpc_story_date(bool use_script_date);
    void set_dcas_calendar_season();
    void track_dcpc_checkpoint(const dc4::MesCommand& marker);
    void stage_dcpc_autosave(const dc4::MesCommand& marker);
    void write_dcpc_autosave();
    bool capture_dalsegno_pc_save(std::vector<uint8_t>* bytes, std::string* error);
    bool restore_dalsegno_pc_save(const std::vector<uint8_t>& bytes, std::string* error);
    void reset_restore_transients();
    bool dispatch_timing_command(const dc4::MesCommand& c);
    bool dispatch_dcpc_command(const dc4::MesCommand& c);
    bool dispatch_dc1_fandisk_command(const dc4::MesCommand& c);
    std::u16string format_dc1_caption(const std::string& raw, bool* small_font) const;
    void load_dc1_confirm_controls(dc4::MesStream& stream);
    void open_dc1_confirm_prompt(const std::string& raw_prompt);
    void draw_dc1_confirm_prompt();
    uint16_t dcpc_system_voice_index() const {
        return mes_.dialect == dc4::MesDialect::DCWS ? 10 : kDcpcSystemVoiceIndex;
    }
    int dcpc_last_system_voice() const {
        if (mes_.dialect == dc4::MesDialect::DCWS) return 10;
        if (mes_.dialect == dc4::MesDialect::DCSV) return 19;
        if (mes_.dialect == dc4::MesDialect::DCAS) return 17;
        return kDcpcLastSystemVoice;
    }
    static constexpr std::array<uint16_t, 3> kDcpcReplayRouteIndices{26, 31, 32};
    static constexpr std::array<uint16_t, 26> kDcpcClearIndices{
        0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12,
        13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 58
    };
    bool dcpc_tracks_clear(uint16_t index) const {
        return index <= 12 || index == 58 ||
            (mes_.dialect == dc4::MesDialect::DCSV && index >= 13 && index <= 24);
    }
    struct DcpcGalleryProgress {
        std::array<uint8_t, 512> cg{};
        std::array<uint8_t, dc4::kDcpcReplayFlagCount> replay{};
        std::array<uint8_t, kDcpcReplayRouteIndices.size()> routes{};
        std::array<uint8_t, kDcpcClearIndices.size()> clears{};

        bool merge(const DcpcGalleryProgress& source);
    };
    void reset_dcpc_gallery();
    void load_dcpc_gallery_catalogue();
    void load_dcpc_gallery_image(const std::string& reference);
    int dcpc_cg_id(const std::string& name);
    void award_dcpc_cg(const std::string& name);
    int dcpc_replay_id(std::string name);
    void award_dcpc_replay(const std::string& script);
    void unlock_dcpc_gallery_flag(uint16_t bank, uint16_t id, uint8_t& flag);
    void merge_dcpc_replay_routes();
    bool merge_dcpc_clear_progress();
    bool persist_dcpc_clear_progress();
    bool update_dcpc_clear_save(const std::filesystem::path& path);
    void merge_dcpc_gallery_progress();
    void clear_dcpc_legacy_gallery_flags(dc4::MesVmSnapshot& vm) const;
    DcpcGalleryProgress read_dcpc_gallery_system(const std::string& path) const;
    void set_dcpc_petals(int mode, int density);
    bool dcpc_petals_visible() const;
    void update_dcpc_petals(uint32_t elapsed_ms);
    void draw_dcpc_petals();
    void start_dcpc_sidebar_return(std::vector<uint8_t> outgoing);
    void start_dcpc_transition(int mode, int parameter);
    void draw_dcpc_screen_effect();
    void start_dcpc_pan(const dc4::MesCommand& c);
    void update_dcpc_pan(uint32_t elapsed_ms);
    void finish_dcpc_pan();
    void apply_dcpc_sprite_command(const dc4::MesCommand& c, bool decode = true);
    bool resume_dcpc_config();
    void retain_dcpc_config_controls();
    bool configure_dcpc_slider(UiButton& button, const UiChip& chip, int kind);
    bool touch_dcpc_slider(int action, int x, int y);
    const UiButton* dc2pc_button_at(int x, int y) const;
    void persist_dcpc_system_voice();
    std::array<UiChip, 2> dcpc_slider_chips(const UiButton& button) const;
    void sync_dcpc_audio();
    void reset_dc1_external_minigame();
    void sync_minigame();
    std::string minigame_save_dir() const;
    bool launch_dc1_external_minigame(const std::string& command);
    bool handle_dcsv_pinball_opcode(uint16_t p1, uint16_t p2);
    void handle_dcsv_circus_status_opcode(uint16_t p2);
    bool dispatch_flow_command(const dc4::MesCommand& c, size_t& transfers);
    bool reject_unknown_command(const dc4::MesCommand& c, const char* reason);
    bool ignored_command(const dc4::MesCommand& c) const;
    bool dispatch_ui_chip_command(const dc4::MesCommand& c);
    bool dispatch_layer_command(const dc4::MesCommand& c);
    friend struct StateRestore;
    void handle_transition_command(const dc4::MesCommand& c, bool modern_dc4);
    void handle_load_slot_command(const dc4::MesCommand& c, bool modern_dc4);
    void handle_background_command(const dc4::MesCommand& c, bool modern_dc4);
    void clear_sprites_after_background(const dc4::MesCommand& c);
    bool dispatch_sprite_command(const dc4::MesCommand& c);
    bool dispatch_camera_command(const dc4::MesCommand& c);
    bool dispatch_text_command(const dc4::MesCommand& c);
    static constexpr const char* kDcpcGivenNameMarker = "$n";
    std::string dcpc_inherited_given_name();
    std::string expand_dcpc_given_name(std::string text);
    std::string expand_dcpc_speaker(std::string speaker);
    bool dispatch_dc3pp_music(const dc4::MesCommand& c);
    void update_dc3pp_music();
    void draw_dc3pp_music();
    bool touch_dc3pp_music(int action, int x, int y, std::string* triggered_action);
    bool dispatch_dc3dd_grid(const dc4::MesCommand& c);
    void draw_dc3dd_grid();
    bool touch_dc3dd_grid(int action, int x, int y, std::string* triggered_action);
    int ds_music_repeat_var() const;
    int ds_music_playlist_var() const;
    void set_ds_music_playlist_var(int value);
    int ds_gallery_mask_slot() const;
    int dc3_music_track_count() const;
    int dc3_music_visible_rows() const;
    int dc3_music_bgm_id(int track) const;
    bool dc3_scene_prefix_matches(const std::string& script) const;
    void draw_dc3pp_pub_viewer();
    bool touch_dc3pp_pub_viewer(int action, int x, int y, std::string* triggered_action);
    void update_dc3pp_pub_viewer(uint32_t elapsed_ms);
    bool replay_action_disabled(const std::string& action) const;

    using SakuraParticle = SakuraSystem::Particle;
    struct RainParticle {
        float x = 0, y = 0, vy = 0, length = 0;
        uint8_t alpha = 0;
        int width = 1;
    };
    struct RainSystem {
        bool active = false;
        bool classic_viewport = false;
        int density = 0;
        double tick_remainder = 0;
        std::vector<RainParticle> drops;
        void initialize(uint32_t& random_state);
        void update(uint32_t elapsed_ms, uint32_t& random_state, int intensity_level = 2);
        void draw(std::vector<uint8_t>& frame, int intensity_level = 2) const;
    };
    SakuraSystem sakura_;
    Image sakura_sheet_;
    RainSystem rain_;
    FairyLightSystem fairy_lights_;
    Image fairy_light_sheet_;
    struct LensParameters {
        int x = 0, y = 0;
        int start_angle = 0, end_angle = -1;
        uint32_t duration_ms = 0;
    } ds_lens_parameters_;
    struct LensReflection {
        int radius_x, radius_y, source_x, size;
        float scale, alpha;
    };
    struct {
        LensParameters parameters;
        uint32_t elapsed_ms = 0;
        Image sheet;
        std::vector<LensReflection> reflections;
    } ds_lens_;
    uint32_t effect_random_state_ = 1;
    struct ScreenEffectSprite {
        float from_x = 0, to_x = 0, y = 0;
        float pivot_x = 0, pivot_y = 0, scale = 1, alpha = 1;
        int sx = 0, sy = 0, width = 0, height = 0;
        double elapsed_ms = 0, duration_ms = 0;
        double scale_phase_ms = 0;
        bool fade = false;
    };
    std::vector<ScreenEffectSprite> screen_effect_;
    struct DsPetalAtlas {
        static constexpr int width = 499, height = 360;
        std::string name;
        std::vector<uint8_t> alpha, coverage;
        bool load(const Image& image);
        void stamp(const ScreenEffectSprite& sprite, float progress);
        void composite(std::vector<uint8_t>& frame) const;
    } ds_petals_;
    EffectPck effect_pck_;
    std::string data_;
    std::string script_name_;
    CommandObserver observer_;
    std::string auto_save_path_;
    std::string pending_movie_, input_skip_label_;
    bool pending_movie_is_effect_ = false;
    bool is_dc4_or_dc4ph_ = false;
    uint32_t dalsegno_game_version_ = 0;
    bool is_dalsegno_profile_ = false;
    bool is_dalsegno_if_profile_ = false;
    uint32_t dc3_game_version_ = 0;
    bool is_dc3_profile_ = false;
    bool is_dc3pp_profile_ = false;
    bool is_dc3wy_profile_ = false;
    bool is_dc3dd_profile_ = false;
    bool is_dc2pc_profile_ = false;
    bool visual_effects_enabled_ = true;
    int visual_effect_level_ = 2;
    int dialogue_font_size_ = 22;
    bool dialogue_font_size_custom_ = false;
    bool dc4_replay_profile_ = false;
    static constexpr double kDc2dmVoiceWait = -2;
    static constexpr double kDcpcGalleryClickWait = -3;
    bool dc2dm_voice_audible() const;
    double script_wait_ms_ = 0;
    std::unique_ptr<Dc2dmMinigame> minigame_;
    std::unique_ptr<Dc1ShootMinigame> dc1_shoot_;
    std::unique_ptr<DcsvPinballMinigame> dcsv_pinball_;
    std::unique_ptr<DcsvCircusPartyMinigame> dcsv_circus_party_;
    std::array<bool, 3> dcsv_circus_session_cleared_ = {false, false, false};
    bool script_wait_pending_ = false;
    bool script_wait_skippable_ = true;
    double dc2pc_clock_ms_ = 0, dc2pc_wait_reference_ms_ = 0;
    bool dc2pc_wait_reference_valid_ = false;
    bool credits_active_ = false;
    double credits_elapsed_ms_ = 0, credits_duration_ms_ = 0, credits_scroll_ms_ = 0;
    std::vector<uint8_t> credits_archive_;
    std::vector<std::pair<uint32_t, uint32_t>> credits_entries_;
    std::map<size_t, Image> credits_pages_;
    struct EndingArchive {
        std::string path;
        std::vector<std::pair<uint32_t, uint32_t>> entries;
        bool open(const std::string& name, size_t max_entries, int width, int height, std::string* error);
        bool decode(size_t index, Image* image, std::string* error) const;
    };
    struct EndingCard {
        EndingArchive animation;
        Image image;
        int frame = -1;
    };
    struct Dc2dmEnding {
        bool active = false;
        double elapsed_ms = 0, duration_ms = 0, card_ms = 0;
        int credits_speed = 0;
        EndingArchive credits, montage;
        std::map<size_t, Image> pages;
        std::map<size_t, EndingCard> cards;
        Image photo;
    } dc2dm_ending_;
    struct MultiEnding {
        enum class Kind {
            None, Dc3ppGed, DalsegnoGrand, DalsegnoRoute, DsifGrand, DsifRoute,
            Dc3wy, Dc3dd, ClassicCrxScroll, ClassicTallScroll, ClassicCrxSlideshow
        } kind = Kind::None;
        bool active = false;
        double elapsed_ms = 0, duration_ms = 0, slide_ms = 0, scroll_px_per_ms = 0;
        int canvas_w = 1280, canvas_h = 720, page_h = 720;
        double credits_x = 0;
        bool credits_centered = false;
        EndingArchive credits, montage, montage2;
        std::vector<Image> bgs;
        Image final_image, tall_image;
        std::vector<std::string> crx_files;
        std::map<size_t, Image> credit_pages, montage_pages, montage2_pages;
    } ending_;
    bool dc2dm_ending_reference_valid_ = false;
    double dc2dm_ending_reference_elapsed_ms_ = 0;
    dc4::MesFile mes_;
    dc4::MesVm vm_;
    dc4::SceneAudio scene_audio_;
    std::vector<BstSprite> sprites_ = std::vector<BstSprite>(16);
    // The native effect layer (VM+0x688): the last BST\CUT* sprite loaded,
    // which 0x8C mode 0x80 fades out.
    int effect_sprite_ = 12;
    // COMU phone chat state. The timeline persists across AB 98 (session end)
    // and is cleared by AB 65535 at every scenario start (sub_4581F0).
    bool comu_visible_ = false, comu_group_ = false;
    std::vector<ComuItem> comu_items_;
    Image comu_chips_, comu_stamps_;
    std::map<int, Image> layers_;
    std::map<int, Image> sheets_;          // 0x3D slot + 37, and 0x3C slot raw
    std::vector<UiChip> static_chips_;     // 0x7A blits (the bar capsule)
    std::vector<UiChip> scene_chips_;      // 0x7A blits executed by the scene
    int scene_chip_origin_x_ = 0, scene_chip_origin_y_ = 0;
    int scene_chip_source_x_ = 0, scene_chip_source_y_ = 0;
    UiChip pending_scene_chip_;
    bool pending_scene_blit_ = false;
    bool pending_chip_is_button_ = false;
    std::vector<UiButton> buttons_;        // 0x72/0x54/0x73/0x77 widgets
    std::vector<UiButton> ds_dialogue_buttons_;
    bool dalsegno_dialogue_controls() const;
    UiButton pending_button_;
    bool pending_has_button_ = false;
    struct DalSegnoCaption {
        int x = 0, y = 0, size = 20;
        int button = -1, state = 99;
        bool preview = false;
        std::string text;
        double elapsed_ms = 0;
    };
    DalSegnoCaption ds_pending_caption_;
    bool ds_has_caption_ = false;
    std::vector<DalSegnoCaption> ds_captions_;
    std::array<std::string, 16> ds_callbacks_;
    std::vector<UiButton> ds_modal_buttons_;
    std::vector<UiChip> ds_modal_chips_;
    UiButton ds_modal_checkbox_;
    bool ds_modal_has_checkbox_ = false;
    bool ds_modal_dont_ask_ = false;
    int ds_modal_confirm_index_ = -1;
    int ds_focus_ = -1;
    bool ds_quit_requested_ = false;
    bool ds_name_pending_ = false, ds_name_confirming_ = false;
    std::string ds_family_name_ = "Takamura", ds_given_name_ = "Atsuya";
    std::vector<UiButton> ds_name_buttons_;
    std::vector<UiChip> ds_upper_chips_;
    std::vector<uint8_t> ds_config_return_;
    bool ds_config_return_replay_ = false;
    int ds_config_return_route_ = 0, ds_config_return_page_ = 0;
    bool ds_music_active_ = false, ds_music_building_ = false, ds_music_drag_ = false;
    bool ds_music_has_title_ = false;
    int ds_music_track_ = 0, ds_music_scroll_ = 0, ds_music_repeat_ = 0;
    std::vector<std::string> ds_music_titles_;
    std::array<bool, 96> ds_music_checks_{};
    uint32_t ds_music_random_ = 0xD5A032;
    std::vector<uint8_t> ds_system_template_;
    std::vector<std::string> ds_cg_names_;
    std::map<std::string, uint16_t> ds_cg_ids_, ds_scene_ids_;
    bool ds_replay_active_ = false;
    int ds_replay_route_ = 0, ds_replay_page_ = 0;
    struct DsGalleryEntry { uint16_t id; bool wipe; };
    std::vector<DsGalleryEntry> ds_gallery_order_;
    std::string ds_gallery_mask_;
    int ds_gallery_wipe_parameter_ = 0;
    size_t ds_gallery_index_ = 0;
    uint32_t ds_gallery_revision_ = 0;
    Image ds_gallery_image_;
    int ds_gallery_width_ = 0, ds_gallery_height_ = 0;
    std::vector<uint8_t> ds_gallery_frame_;
    Image ds_inline_bar_, ds_inline_note_;
    int ds_face_x_ = 4, ds_face_y_ = 567;
    unsigned ds_counter_ticks_ = 0;
    MesWinLayout layout_;
    bool dc2pc_ui_ = false;
    bool dcpc_ui_ = false;
    bool dc1_has_pending_caption_ = false;
    int dc1_pending_caption_x_ = 0, dc1_pending_caption_y_ = 0;
    int dc1_pending_caption_flags_ = 0, dc1_pending_caption_state_ = 0;
    struct Dc1ConfirmPrompt {
        bool active = false;
        int x = 300, y = 200;
        std::string yes_label, no_label;
        std::u16string prompt;
    } dc1_confirm_;
    std::vector<UiButton> dc1_confirm_controls_;
    int dc1_confirm_text_x_ = 8, dc1_confirm_text_y_ = 8;
    bool dcpc_gallery_script_ = false;
    bool dcpc_gallery_active_ = false;
    uint32_t dcpc_gallery_revision_ = 0, dcpc_gallery_image_revision_ = 0;
    Image dcpc_gallery_image_;
    DcpcGalleryProgress dcpc_gallery_progress_;
    DcpcGalleryProgress dcpc_legacy_gallery_flags_;
    bool dcpc_clear_progress_pending_ = false;
    std::vector<std::string> dcpc_cg_names_;
    std::map<std::string, uint16_t> dcpc_cg_ids_;
    std::map<std::string, uint16_t> dcpc_replay_ids_;
    std::filesystem::path dcpc_given_name_path_;
    std::string dcpc_native_given_name_, dcpc_given_name_override_;
    bool dcpc_native_given_name_loaded_ = false;
    std::array<int16_t, 4> dcpc_sprite_positions_{};
    std::array<int16_t, 2> dcpc_background_offset_{};
    struct DcpcPan {
        Image scaled_background;
        std::array<int16_t, 2> from{}, to{};
        int step = 0, blend = 0;
        uint32_t elapsed_ms = 0, duration_ms = 0;
    } dcpc_pan_;
    struct DcpcPetals {
        struct Particle {
            int x, y, fall, sway, phase, phase_step;
            int row, cell = 0, frame_ticks, elapsed_ticks = 0;
        };
        int mode = 0, density = 0;
        uint32_t elapsed_ms = 0;
        std::array<std::vector<Image>, 6> frames;
        std::vector<Particle> particles;
    } dcpc_petals_;
    bool dcpc_title_hold_ = false;
    int dcpc_sheet_slot_ = -1;
    int dcpc_checkpoint_ = -1;
    std::vector<uint16_t> dcpc_history_;
    std::vector<uint8_t> dcpc_auto_native_, dcpc_auto_snapshot_;
    bool dcpc_settings_initialized_ = false;
    static constexpr uint16_t kDcpcSystemVoiceIndex = 85;
    static constexpr int kDcpcLastSystemVoice = 18;
    std::filesystem::path dcpc_system_voice_path_;
    int dcpc_saved_system_voice_ = 0;
    std::vector<uint8_t> dcpc_config_return_;
    std::vector<UiButton> dc2pc_scene_buttons_;
    std::string dc2pc_back_label_;
    bool dc2pc_button_wait_ = false;
    bool dc2pc_advmenu_call_ = false;
    bool dc2dm_ui_ = false;
    size_t dc2dm_toolbar_count_ = 0;
    bool sidebar_visible_ = false;
    bool sidebar_replay_ = false;
    std::vector<uint8_t> dcpc_sidebar_background_;
    UiChip sidebar_background_;
    std::vector<UiButton> sidebar_buttons_;
    struct ChoiceUi {
        UiButton button;
        std::vector<UiChip> state[3];
        int text_x = 0, text_y = 0;
    };
    std::vector<ChoiceUi> dc2pc_choices_;
    std::vector<ChoiceUi> dc2dm_toolbar_;
    std::vector<UiButton> dc3_toolbar_buttons_;
    int ui_bar_top_ = 690;
    Image meswin_;
    Image mask_;           // Wipe texture in Dal Segno slot 16 or DC4/PH slot 21.
    Image screen_effect_atlas_; // 0x3C slot 22, animated by 0x38.
    std::vector<uint8_t> frame_;
    std::vector<uint8_t> scene_frame_;
    bool scene_dirty_ = true;
    int transition_type_ = 0;
    bool preserve_scene_ = false;
    std::vector<bool> pending_sprites_ = std::vector<bool>(16, false);
    float camera_scale_ = 1.0f;
    float camera_x_ = 512, camera_y_ = 288;
    struct CameraMotion {
        float from_scale = 1, to_scale = 1;
        float from_x = 512, from_y = 288, to_x = 512, to_y = 288;
        double elapsed_ms = 0, duration_ms = 0;
    };
    std::vector<CameraMotion> camera_motion_;
    std::map<int, CameraMotion> ds_background_motion_;
    struct DsCameraLayer {
        float base_x = 0, base_y = 0, base_scale = 1;
        CameraMotion motion;
    };
    std::map<int, DsCameraLayer> ds_camera_layers_;
    // DSAO.exe [+0x15F0C]: 0x8E locks subsequent 0x7E (mode & 0x10) scale writes
    // until a non-preserved 0x42 background or 0x35 reset, and defers camera
    // application until the end of the current command batch.
    bool ds_camera_locked_ = false;
    struct DsPendingCamera {
        bool active = false;
        uint16_t mode = 0, scale_pct = 0, x = 0, y = 0, duration = 0;
    } ds_pending_camera_;
    uint16_t ds_pending_camera_duration_ = 0;
    uint16_t camera_duration_ = 5; // MES 0x99, native default 5 * 12 updates
    bool animation_enabled_ = false;
    bool auto_mode_active_ = false;
    bool skip_mode_active_ = false;
    bool quick_save_available_ = false;
    bool latest_save_available_ = false;
    bool effects_enabled_ = true;
    int effect_speed_ = 5;
    int text_speed_ = 5;
    uint32_t sprite_wave_frames_ = 60;
    int sprite_wave_axis_ = 0;
    struct DialogueAction { int kind = 0, index = 0; double due_ms = 0; };
    std::vector<DialogueAction> dialogue_actions_;
    double dialogue_action_ms_ = 0;
    std::array<std::vector<dc4::MesCommand>, 10> dialogue_batches_;
    bool collecting_dialogue_batch_ = false;
    size_t dialogue_batch_index_ = 0;
    // Scene transition: 0x0F(32) snapshots the composed frame and selects the
    // effect; 0xB4 after the layer commit starts a crossfade to the new scene.
    std::vector<uint8_t> transition_snap_;
    int transition_kind_ = 0;
    bool transition_active_ = false;
    bool transition_pending_ = false;
    bool ds_keep_transition_snap_ = false;
    bool ds_screen_black_ = false;
    bool ds_fade_out_pending_ = false;
    int ds_fade_out_frames_ = 24;
    struct DsScreenShake {
        double elapsed_ms = 0, duration_ms = 0;
        float amp_x = 0, amp_y = 0;
        int flash_alpha = 0;
        bool active() const { return duration_ms > 0 && elapsed_ms < duration_ms; }
    } ds_shake_;
    double transition_elapsed_ms_ = 0, transition_duration_ms_ = 0;
    struct DsBreakTile {
        int vx = 0, vy = 0, life = 0, age = 0;
    };
    struct DsBreakTransition {
        static constexpr int tile_size = 32, ticks = 24;
        static constexpr double tick_ms = 1000.0 / 60;
        std::vector<uint8_t> source;
        std::vector<DsBreakTile> tiles;
        Image atlas;
        double elapsed_ms = 0;
        int cell_size = tile_size;
        int total_ticks = ticks;
        int parameter = 4;
        std::string pending_script;
        bool active() const { return !source.empty(); }
    } ds_break_;
    // DC2PC raw0D presents a pending composition. Keep the displayed pixels
    // separately: raw30 must not replace the source of an outgoing fade.
    std::vector<uint8_t> dc2pc_displayed_frame_, dc2pc_transition_target_;
    bool dc2pc_present_pending_ = false, dc2pc_black_ = false;
    bool dc2ty_draw_pending_ = false;
    bool dc2pc_transition_active_ = false;
    bool dcpc_menu_exit_ = false;
    int dc2pc_transition_mode_ = 0, dc2pc_transition_speed_ = 0;
    double dc2pc_transition_elapsed_ms_ = 0, dc2pc_transition_duration_ms_ = 0;
    struct Dc2tyCircleTile {
        int origin_x = 0, origin_y = 0, x = 0, y = 0;
        int vx = 0, vy = 0, life = 0, age = 0, time = 0;
        bool advance();
    };
    struct Dc2tyTransition {
        int step = 1, progress = 0, tick_ms = 40, last_drawn_tick = -1;
        std::vector<int16_t> mask;
        std::vector<Dc2tyCircleTile> tiles;
        Image source, atlas, canvas;
        std::vector<uint8_t> cached_frame;
    } dc2ty_transition_;
    Image dc2ty_eff_atlas_;
    struct Dc2dmTransition {
        std::vector<uint8_t> source, target, initial_source;
        bool active = false, pending = false, black = false;
        int mode = 0, step = 1, limit = 510, tick_ms = 34;
        double elapsed_ms = 0, duration_ms = 0;
    } dc2dm_transition_;
    Image dc2dm_transition_mask_;
    struct Dc3ppPubViewer {
        bool active = false;
        float scroll_y = 0.0f;
        bool dragging = false;
        bool moved = false;
        int drag_start_y = 0;
        float drag_start_scroll = 0.0f;
        int arrow_dir = 0;
    } dc3pp_pub_view_;
    struct Dc3ppMusicState {
        bool active = false;
        int scroll = 0;
        int selected = -1;
        int playing = -1;
        int pending_id = -1;
        bool dragging = false;
        bool moved = false;
        int drag_start_y = 0;
        int drag_start_scroll = 0;
        std::vector<UiButton> rects;
        std::vector<std::string> titles;
    } dc3pp_music_;
    struct Dc3ddGridItem {
        int id = -1;
        UiChip thumb;
        UiChip frame;
        std::string action;
        int caption_x = 0, caption_y = 0;
        std::string caption;
    };
    struct Dc3ddGridState {
        bool active = false;
        bool building = false;
        bool dragging = false;
        bool swipe_dragging = false;
        bool moved = false;
        int drag_start_y = 0;
        int drag_start_scroll = 0;
        int track_x = 0, track_y = 0, track_w = 0, track_h = 0;
        int columns = 4;
        int scroll = 0;
        int hovered_slot = -1;
        int last_focused_item = -1;
        int pending_meta_kind = 0; // 1=hover/down/thumb (0x6E), 2=item frame (0x6F), 3=item thumb (0x79)
        int pending_meta_arg = 0;
        UiChip pending_chip;
        int pending_caption_x = 0, pending_caption_y = 0;
        bool has_pending_caption = false;
        UiChip hover_chip;
        UiChip down_chip;
        UiChip thumb_chip;
        std::vector<UiButton> slots;
        std::vector<Dc3ddGridItem> items;
    } dc3dd_grid_;
    int dc3_last_caption_button_ = -1;
    int dc3pp_bg_offset_x_ = 0;
    int dc3pp_bg_offset_y_ = 0;
    struct Dc3BgPan {
        bool active = false;
        float from_x = 0, from_y = 0, to_x = 0, to_y = 0;
        double elapsed_ms = 0, duration_ms = 0;
    } dc3_bg_pan_;
    int dc3pp_hover_choice_ = -1;
    std::string current_line_;
    std::string speaker_;
    struct Dialogue { std::string text, name; };
    std::deque<Dialogue> dialogue_history_;
    int dialogue_cursor_ = -1;
    bool preserving_dialogue_history_ = false;
    std::string effect_movie_;
    bool scene_end_ = false;
    std::string next_script_;
    std::string last_error_;
    const FontRenderer* font_ = nullptr;
    const FontRenderer* textbox_font_ = nullptr;
    dc4::AudioEngine* audio_ = nullptr;
    dc4::VoiceArchive* voice_ = nullptr;
    bool debug_ = false;
    bool strict_opcodes_ = false;
    bool wait_marker_ = false;
    int wait_frame_ = 0;
    int pointer_x_ = -1, pointer_y_ = -1;
    bool pointer_down_ = false;
    bool message_visible_ = true;
    bool taskbar_visible_ = true;
    UiButton open_button_;
    int window_opacity_ = 50;
    bool latin_mode_ = false;
    bool use_system_menu_ = true;
    int captured_slider_ = -1;
};

}  // namespace dc4scene
