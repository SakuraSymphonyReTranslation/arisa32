#include "arisa32/save_paths.h"
// Android shell bridge. All VM, graphics, choices and audio dispatch stay in core.
#include "arisa32/audio.h"
#include "arisa32/diag_trail.h"
#include "arisa32/log_screen.h"
#include "arisa32/save_screen.h"
#include "arisa32/scenario_titles.h"
#include "arisa32/scene.h"
#include "arisa32/voice.h"
#include "arisa32/resource.h"
#include "arisa32/system_menu.h"
#include "arisa32/dc2pc_menu_transition.h"
#include "arisa32/dc2dm_title_particles.h"
#include "arisa32/movie.h"
#include "arisa32/bgm.h"
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>

#include <android/bitmap.h>
#include <android/log.h>
#include <jni.h>
extern "C" {
#include <libavcodec/jni.h>
}

#include <algorithm>
#include <chrono>
#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>
#include <string>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "dc4", __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, "dc4", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "dc4", __VA_ARGS__)

namespace {
using Clock = std::chrono::steady_clock;
constexpr const char* kOpening = "dc4_kyo20190204a1.mes";
constexpr int kCharacterMs = 40;

struct Engine {
    dc4::AudioEngine audio;
    dc4::VoiceArchive voice;
    dc4scene::FontRenderer font;
    std::unique_ptr<dc4scene::FontRenderer> textbox_font;
    std::unique_ptr<dc4scene::SceneRunner> scene;
    std::unique_ptr<dc4scene::SceneRunner> pending_scene;
    std::unique_ptr<dc4::AudioEngine> pending_audio;
    dc4ui::Dc2pcMenuTransition presentation;
    std::function<void()> presentation_commit;
    bool presentation_reveal = false;
    bool presentation_commit_due = false;
    bool presentation_wait_voice = false;
    bool dc2ty_title_exit_pending = false;
    bool quitting = false;
    std::string data_dir;
    JavaVM* vm = nullptr;
    jobject activity = nullptr;
    jmethodID decode_sjis = nullptr;
    Clock::time_point line_start = Clock::now();
    size_t text_length = 0;
    bool fully_revealed = false;
    bool pointer_down = false;
    bool pressed_widget = false;
    int pressed_choice = -1;
    std::string pressed_action;
    bool paused = false;
    Clock::time_point pause_started;
    bool pause_saved = false;
    std::string pause_file;
    // Increments on every line/choice entry; Java builds the backlog from it.
    size_t line_serial = 0;
    // Original-look Log screen state (dc4ui::LogScreen). Rows are recorded
    // natively as lines begin; dialogue_index counts text lines for jumps.
    dc4ui::LogScreen log;
    bool log_load_attempted = false;
    std::vector<dc4ui::LogRow> log_rows;
    int log_scroll = 0;
    bool log_thumbs = true;
    bool log_cursor_enabled = false;
    int log_mx = -1, log_my = -1;
    int log_drag_y = -1, log_drag_base = 0;
    bool log_drag_thumb = false, log_drag_preview = false, log_drag_moved = false;
    int dialogue_index = -1;
    dc4ui::SaveScreen save_screen;
    std::string save_screen_overlay;
    std::vector<dc4ui::SaveSlot> save_slots =
        std::vector<dc4ui::SaveSlot>(dc4ui::SaveScreen::kSlotCount);
    dc4ui::SaveSlot quick_slot, latest_slot, auto_slot;
    std::vector<uint8_t> save_frame;
    bool save_frame_visible = false;
    int save_mx = -1, save_my = -1;
    bool save_down = false;
    dc4ui::SystemMenu menu;
    dc4ui::ConfirmDialog confirm;
    std::function<std::string()> pending_confirm;
    std::vector<uint8_t> confirm_background;
    int confirm_x=-1,confirm_y=-1;
    bool confirm_down=false;
    dc4::MoviePlayer movie;
    uint64_t movie_frame_serial = UINT64_MAX;
    bool menu_open = true, in_game = false, replay = false, movie_from_scene = false;
    bool startup_movie = false, startup_title_voice_pending = false;
    bool menu_return = false, current_was_read = false;
    dc4ui::SystemMenuPage return_page = dc4ui::SystemMenuPage::Title;
    Clock::time_point tick = Clock::now();
    std::string save_dir, line_key;
    std::set<std::string> read_lines;
    int menu_x = -1, menu_y = -1, log_pressed = 0;
    bool menu_down = false;
    bool menu_music = false;
    bool movie_suspended = false;
    bool movie_playing_in_java = false;
    std::string current_bgm;
};

// Java serializes native access: input/render on its render thread, lifecycle
// only after joining that thread. The audio callback uses the core mixer lock.
Engine* g_engine = nullptr;
struct LaunchConfig {
    std::string saves, overlay, encoding = "windows-31j", font, language;
    int font_size = 22;
    int visual_effect_level = 2; // 0=Off, 1=Low, 2=Normal, 3=High
    bool visual_effects_enabled() const { return visual_effect_level > 0; }
} g_config;

std::string request_confirm(Engine* e,dc4ui::ConfirmKind kind,std::function<std::string()> accepted) {
    if(e->confirm.active())return {};
    e->confirm.set_language(dc4::get_language());
    if(!e->confirm.open(kind))return accepted();
    e->pending_confirm=std::move(accepted);e->confirm_background.clear();
    e->confirm_x=e->confirm_y=-1;e->confirm_down=false;return {};
}
std::string answer_confirm(Engine* e,bool yes) {
    e->confirm.answer(yes);auto accepted=std::move(e->pending_confirm);e->pending_confirm={};
    e->confirm_background.clear();e->confirm_down=false;e->tick=Clock::now();
    return yes&&accepted?accepted():std::string{};
}

void save_profile(Engine* e) {
    if (e->save_dir.empty()) return;
    if (e->scene && e->menu.loaded()) e->menu.sync_progress(*e->scene);
    std::error_code ec;
    std::filesystem::create_directories(e->save_dir, ec);
    if (e->scene && (dc4::is_dalsegno_version(e->scene->save_format_version()) ||
                     dc4::is_dc3_version(e->scene->save_format_version()))) {
        std::string error;
        if (!e->scene->save_dalsegno_profile(e->save_dir,&error)) LOGE("Scripted profile: %s",error.c_str());
    } else if (e->menu.loaded()) {
        e->menu.save_profile(e->save_dir + "/system-profile.dat");
        if (e->menu.is_dc2ty()) {
            const auto existing = dc4::resolve_asset(e->save_dir + "/system.dat");
            const std::string target = std::filesystem::is_regular_file(existing)
                ? existing : (e->save_dir + "/system.dat");
            e->menu.save_system_dat(target);
        }
    }
    std::ofstream out(e->save_dir + "/read-lines.txt", std::ios::binary);
    for (const auto& key : e->read_lines) out << key << '\n';
}

void sync_progress(Engine* e) {
    e->menu.sync_progress(*e->scene);
}

void apply_config(Engine* e) {
    const auto c = e->menu.config();
    e->menu.set_visual_effects_enabled(g_config.visual_effects_enabled());
    if (e->scene && (dc4::is_dalsegno_version(e->scene->save_format_version()) ||
                     dc4::is_dc3_version(e->scene->save_format_version()))) {
        e->scene->set_visual_effect_level(g_config.visual_effect_level);
        return;
    }
    e->audio.set_master_volume(c.master_enabled ? c.master_volume : 0);
    e->audio.set_user_volume(dc4::AudioGroup::Bgm, c.music_enabled ? c.music_volume : 0);
    e->audio.set_user_volume(dc4::AudioGroup::Se, c.se_enabled ? c.se_volume : 0);
    e->audio.set_user_volume(dc4::AudioGroup::Voice, c.voice_enabled ? c.voice_volume : 0);
    e->audio.set_movie_volume(c.movie_enabled ? c.movie_volume : 0);
    e->audio.set_duck_music_for_voice(c.duck_music_for_voice,e->menu.variable(99,206));
    if (e->scene) {
        e->scene->set_window_opacity(c.window_opacity);
        e->scene->set_effects_enabled(c.effects != 0);
        e->scene->set_visual_effect_level(g_config.visual_effect_level);
        e->scene->set_effect_speed(c.effect_speed);
        e->scene->set_text_speed(c.text_speed);
        if (e->menu.scene_ui_script() == "start.mes") {
            e->scene->set_variable(99,12,e->menu.variable(99,12));
            e->scene->set_variable(99,20,e->menu.variable(99,20));
        }
        const bool classic_16_actors = e->menu.is_dc2ty() || e->menu.is_dc2fl() || e->menu.is_dc2sc();
        for (size_t i = 0; i < c.character_volume.size(); ++i) {
            int vol = classic_16_actors ? c.character_volume[i]
                : (c.character_volume[i] > 0 ? c.character_volume[i] : 100);
            e->scene->set_character_volume(i, vol, c.character_muted[i]);
        }
        if (!classic_16_actors) e->scene->set_character_volume(15, 100, false);
    }
}

std::string jstr_to_std(JNIEnv* env, jstring s) {
    if (!s) return {};
    const char* p = env->GetStringUTFChars(s, nullptr);
    std::string out = p ? p : "";
    if (p) env->ReleaseStringUTFChars(s, p);
    return out;
}

std::u16string jstr_to_utf16(JNIEnv* env, jstring s, size_t limit) {
    if (!s) return {};
    const jchar* chars = env->GetStringChars(s, nullptr);
    if (!chars) return {};
    const size_t count = std::min(size_t(env->GetStringLength(s)), limit);
    std::u16string result(reinterpret_cast<const char16_t*>(chars), count);
    env->ReleaseStringChars(s, chars);
    return result;
}

std::u16string decode_sjis(const std::string& in) {
    Engine* e = g_engine;
    if (!e || !e->vm || !e->decode_sjis) return {};
    JNIEnv* env = nullptr;
    bool attached = false;
    if (e->vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        if (e->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return {};
        attached = true;
    }
    std::u16string result;
    jbyteArray arr = env->NewByteArray(jsize(in.size()));
    if (arr) {
        env->SetByteArrayRegion(arr, 0, jsize(in.size()),
                               reinterpret_cast<const jbyte*>(in.data()));
        jstring out = nullptr;
        if (!env->ExceptionCheck())
            out = static_cast<jstring>(env->CallObjectMethod(e->activity, e->decode_sjis, arr));
        if (out && !env->ExceptionCheck()) {
            const jchar* chars = env->GetStringChars(out, nullptr);
            if (chars) {
                result.assign(reinterpret_cast<const char16_t*>(chars), size_t(env->GetStringLength(out)));
                env->ReleaseStringChars(out, chars);
            }
        }
        if (out) env->DeleteLocalRef(out);
        env->DeleteLocalRef(arr);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
    }
    if (attached) e->vm->DetachCurrentThread();
    return result;
}

void destroy_engine(JNIEnv* env) {
    Engine* e = g_engine;
    if (!e) return;
    save_profile(e);
    e->movie.close();
    e->audio.shutdown();
    dc4scene::g_sjis_decoder = nullptr;
    g_engine = nullptr;
    if (e->activity) env->DeleteGlobalRef(e->activity);
    if (!e->pause_file.empty()) std::remove(e->pause_file.c_str());
    delete e;
}

void begin_line(Engine* e) {
    e->line_start = Clock::now();
    ++e->line_serial;
    // Count rendered characters, not SJIS bytes or inline control/ruby syntax.
    e->text_length = e->scene->visible_text_length();
    e->fully_revealed = false;
    e->line_key = e->scene->script_name() + ":" + std::to_string(e->scene->script_position());
    e->current_was_read = e->read_lines.count(e->line_key) != 0;
    if (e->scene->dalsegno_replay_active()) e->line_key.clear();
}

bool can_skip_dialogue(const Engine* e, bool skip_unread) {
    const bool replay = e->replay || e->scene->dalsegno_replay_active() ||
                        e->scene->variable(9, 7) != 0;
    return skip_unread || replay || e->current_was_read ||
           dc4::is_dc1_version(e->scene->save_format_version());
}

int reveal_count(Engine* e) {
    if (e->fully_revealed || e->scene->waiting_for_choice()) return -1;
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - e->line_start).count();
    static constexpr int timing[] = {120,100,80,65,50,40,30,24,18,12,6,0};
    const int speed = std::clamp(e->menu.config().text_speed,0,11);
    const auto ver = e->scene->save_format_version();
    const int interval = (dc4::is_dalsegno_version(ver) || dc4::is_dc3_version(ver))
        ? e->scene->dalsegno_playback().character_interval_ms : timing[speed];
    const size_t count = interval == 0 ? e->text_length : size_t(elapsed / interval);
    if (count >= e->text_length) { e->fully_revealed = true; return -1; }
    return int(count);
}

// Appends one Log row for the current line; also the cap + scroll reset.
void record_log_row(Engine* e, int line) {
    e->log_rows.push_back(dc4ui::capture_log_row(*e->scene, line));
    if (e->log_rows.size() > 4000)
        e->log_rows.erase(e->log_rows.begin(), e->log_rows.begin() + (e->log_rows.size() - 4000));
    size_t total = 0, snapshots = 0;
    for (auto it = e->log_rows.rbegin(); it != e->log_rows.rend(); ++it) {
        total += it->snapshot.size();
        if (++snapshots > 512 || total > 16*1024*1024) { std::vector<uint8_t>().swap(it->snapshot); }
    }
    e->log_scroll = e->log.last_scroll(e->log_rows.size());
}

bool play_row_voice(Engine* e, const std::string& name) {
    if (name.empty()) return false;
    const dc4::VoiceEntry* entry = e->voice.find(name);
    std::vector<uint8_t> blob;
    return entry && e->voice.read_entry(*entry, &blob, nullptr) &&
           e->audio.play_voice_blob(blob.data(), blob.size());
}

bool play_system_voice(Engine* e, int event_id) {
    if (!e || !e->voice.loaded()) return false;
    const auto cfg = e->menu.config();
    if (!cfg.voice_enabled || !cfg.master_enabled) return false;
    std::string asset = e->menu.system_voice(event_id);
    if (asset.empty()) return false;
    if ((e->menu.is_dc2ty() || e->menu.is_dc2fl() || e->menu.is_dc2sc()) && e->scene) e->scene->prepare_system_voice();
    e->audio.set_channel_user_volume(8, 100);
    const bool played = play_row_voice(e, asset);
    if (played) LOGI("system voice event=%d asset=%s", event_id, asset.c_str());
    return played;
}

// シーンジャンプ: rebuild the opening scene settled at the row's dialogue
// index (the same mechanism the desktop shell uses). Rows after the jump
// point are discarded; advancing re-accumulates them.
std::string jump_to_row(Engine* e, int row_index) {
    const bool is_dc3 = dc4::is_dc3_version(e->scene->save_format_version());
    const bool was_replay = e->scene->dalsegno_replay_active();
    if (was_replay && !is_dc3) return "Scene jump unavailable during scene replay";
    const int replay_route = e->scene->dalsegno_replay_route();
    const int replay_page = e->scene->dalsegno_replay_page();
    if (row_index < 0 || size_t(row_index) >= e->log_rows.size()) return "Invalid history row";
    const dc4ui::LogRow& row = e->log_rows[size_t(row_index)];
    if (row.snapshot.empty()) return "This older history row no longer has a rewind snapshot";
    std::string error;
    if (!e->scene->restore_state(row.snapshot, &error)) return "Scene jump failed: " + error;
    if (was_replay && is_dc3) e->scene->restore_dalsegno_replay_state(true, replay_route, replay_page);
    if (dc4::is_dalsegno_if_version(e->scene->save_format_version()))
        e->scene->start_dalsegno_fade_from_black(24);
    e->menu.restore_scene_progress(*e->scene);
    e->dialogue_index = row.line;
    e->log_rows.resize(size_t(row_index) + 1);
    e->log_scroll = e->log.last_scroll(e->log_rows.size());
    begin_line(e);
    e->fully_revealed = true;
    e->scene->set_message_visible(true);
    e->tick = Clock::now();
    return "";
}

bool advance_scene(Engine* e) {
    if (!e->scene->pending_movie().empty() || e->scene->waiting_for_time()) return true;
    if (!e->scene->dalsegno_replay_active() && !e->line_key.empty() && e->read_lines.size() < 100000)
        e->read_lines.insert(e->line_key);
    // Current core follows 0x4F/0x50 transfers itself, preserving scene/audio.
    // Keep the existing next_script fallback for an ended runner, checking
    // every load and preventing an unbounded no-dialogue transfer loop.
    for (int jumps = 0; jumps < 64; ++jumps) {
        if (e->scene->waiting_for_choice()) { begin_line(e); return true; }
        if (e->scene->scene_ended()) {
            return false; // Script transfers happen in core; system transfers return to the menu.
        }
        const bool line = e->scene->advance_to_next_text();
        sync_progress(e);
        // Start authored waits/transitions after synchronous scene, sprite, and mask loading.
        const uint16_t ver = uint16_t(e->scene->save_format_version() & 0xFFFF);
        if (e->scene->waiting_for_time() && (dc4::is_dalsegno_version(ver) || dc4::is_dc3_version(ver) || ver == 0x9C69 || ver == 0x3B69))
            e->tick = Clock::now();
        if (!e->scene->pending_movie().empty() || e->scene->waiting_for_time()) return true;
        if (line || e->scene->waiting_for_choice()) begin_line(e);
        if (line) {
            ++e->dialogue_index;
            record_log_row(e, e->dialogue_index);
        }
        if (line || e->scene->waiting_for_choice()) return true;
        if (e->scene->scene_ended()) return false;
    }
    LOGE("scene transfer limit reached");
    return false;
}

bool over_widget(Engine* e, int x, int y) {
    if (e->scene->credits_active() || !e->scene->pending_movie().empty())
        return false;
    if (e->scene->waiting_for_choice() && !e->scene->sidebar_visible() && e->scene->choice_at(x, y) >= 0)
        return false;
    return e->scene->hit_test(x, y) != nullptr;
}

std::string stopped_message(Engine* e) {
    if (e->scene->quit_requested()) return "quit";
    if(e->scene->last_error().empty() && !e->scene->next_script().empty()) return {};
    return e->scene->last_error().empty() ? "End of scenario" : "Scene stopped: " + e->scene->last_error();
}

const char* kFontCandidates[] = {
    "/system/fonts/NotoSerifCJK-Regular.ttc",
    "/system/fonts/NotoSerifCJKjp-Regular.otf",
    "/system/fonts/NotoSansCJK-Regular.ttc",
    "/system/fonts/NotoSansCJKjp-Regular.otf",
    "/system/fonts/NotoSansSC-Regular.otf",
    "/system/fonts/NotoSansJP-Regular.otf",
    "/system/fonts/DroidSansJapanese.ttf",
};

// Copies a scene or menu frame into an ARGB_8888 Bitmap.
bool blit_rgba(JNIEnv* env, jobject bitmap, const std::vector<uint8_t>& frame,
               int width = dc4scene::kScreenW, int height = dc4scene::kScreenH, int source_width = 0) {
    if (!source_width) source_width = width;
    if (source_width < width || frame.size() != size_t(source_width) * height * 4) return false;
    AndroidBitmapInfo info{};
    if (AndroidBitmap_getInfo(env, bitmap, &info) != ANDROID_BITMAP_RESULT_SUCCESS ||
        info.width != uint32_t(width) || info.height != uint32_t(height) ||
        info.format != ANDROID_BITMAP_FORMAT_RGBA_8888 || info.stride < info.width * 4) return false;
    void* pixels = nullptr;
    if (AndroidBitmap_lockPixels(env, bitmap, &pixels) != ANDROID_BITMAP_RESULT_SUCCESS) return false;
    // ARGB_8888 uses RGBA memory on little-endian Android. Respect row stride.
    const size_t row_bytes = size_t(width) * 4;
    const size_t source_left = size_t((source_width - width) / 2) * 4;
    for (int row = 0; row < height; ++row)
        std::memcpy(static_cast<uint8_t*>(pixels) + size_t(row) * info.stride,
                    frame.data() + size_t(row) * source_width * 4 + source_left, row_bytes);
    AndroidBitmap_unlockPixels(env, bitmap);
    return true;
}

bool blit_frame(JNIEnv* env, jobject bitmap) {
    Engine* e = g_engine;
    return e && e->scene && blit_rgba(env, bitmap, e->scene->frame());
}

bool blit_movie(JNIEnv* env, jobject bitmap, Engine* e, bool force) {
    const auto serial = e->movie.decoded_frames();
    if (!force && serial == e->movie_frame_serial) return true;
    AndroidBitmapInfo info{};
    if (AndroidBitmap_getInfo(env, bitmap, &info) != ANDROID_BITMAP_RESULT_SUCCESS ||
        info.format != ANDROID_BITMAP_FORMAT_RGBA_8888 ||
        info.width != e->movie.frame_width() || info.height != e->movie.frame_height()) return false;
    void* pixels = nullptr;
    if (AndroidBitmap_lockPixels(env, bitmap, &pixels) != ANDROID_BITMAP_RESULT_SUCCESS) return false;
    const bool copied = e->movie.copy_frame_rgba(static_cast<uint8_t*>(pixels), info.width, info.height, info.stride);
    AndroidBitmap_unlockPixels(env, bitmap);
    if (copied) e->movie_frame_serial = serial;
    return copied;
}

bool is_path_within(const std::string& candidate, const std::string& root) {
    if (candidate.empty() || root.empty()) return false;
    std::error_code ec;
    const auto c = std::filesystem::weakly_canonical(candidate, ec);
    const auto r = std::filesystem::weakly_canonical(root, ec);
    if (ec) return false;
    auto it_c = c.begin();
    for (auto it_r = r.begin(); it_r != r.end(); ++it_r, ++it_c) {
        if (it_c == c.end() || *it_c != *it_r) return false;
    }
    return true;
}

void refresh_menu_saves(Engine* e) {
    const auto version=e->scene->save_format_version();
    std::error_code ec;
    const bool latest=!dc4::latest_save(e->save_dir,version).empty();
    const bool quick=std::filesystem::is_regular_file(dc4::resolve_save(e->save_dir,version,0),ec);
    const bool automatic=std::filesystem::is_regular_file(dc4::auto_save(e->save_dir,e->scene->save_format_version()),ec);
    const bool classic_dc2 = e->menu.is_dc2pc() || e->menu.is_dc2ty() || e->menu.is_dc2fl() || e->menu.is_dc2sc();
    if (classic_dc2) {
        if (!e->save_dir.empty()) {
            const auto path = dc4::resolve_asset(e->save_dir + "/system.dat");
            if (std::filesystem::is_regular_file(path, ec)) e->menu.load_system_dat(path);
        }
        e->menu.set_save_available(latest, quick, automatic);
        return;
    }
    std::string parent_dir = std::filesystem::path(e->data_dir).parent_path().string();
    for (const auto& dir : {e->save_dir, e->data_dir, parent_dir}) {
        if (dir.empty()) continue;
        for (const auto& sub : {"/system.dat", "/SAVEDATA/system.dat", "/savedata/system.dat", "/AdvData/SaveData/system.dat"}) {
            const auto path = dir + sub;
            if (std::filesystem::exists(path)) e->menu.load_system_dat(path);
        }
    }
    e->menu.set_save_available(latest, quick, automatic);
}

bool dc2pc_menu(const Engine* e) {
    return e->menu.loaded() && e->menu.scene_ui_script() == "start.mes";
}

bool dc2dm_script(const Engine* e, const std::string& script, const char* expected) {
    auto name = std::filesystem::path(script).stem().string();
    std::transform(name.begin(),name.end(),name.begin(),[](unsigned char c){return char(std::tolower(c));});
    return e->menu.is_dc2dm() && name == expected;
}

bool is_dc3wy_or_dd(const Engine* e) {
    if (!e || !e->scene) return false;
    const auto ver = e->scene->save_format_version();
    return dc4::is_dc3wy_version(ver) || dc4::is_dc3dd_version(ver);
}

bool dc3wy_break_enabled(const Engine* e) {
    return is_dc3wy_or_dd(e) && e->scene->visual_effect_level() > 0;
}

void capture_clean_save_frame(Engine* e, std::vector<uint8_t>* frame) {
    const bool message_visible = e->scene->message_visible();
    e->scene->set_message_visible(false);
    e->scene->set_wait_marker(false);
    e->scene->draw(-1);
    e->scene->set_message_visible(message_visible);
    *frame = e->scene->frame();
    e->save_screen.draw(e->save_slots, -1, -1, false, e->font, frame);
}

void capture_presentation(Engine* e, std::vector<uint8_t>* frame, bool outgoing = false) {
    if (outgoing && e->save_frame_visible) {
        if (e->save_screen.loaded() && e->scene) capture_clean_save_frame(e, frame);
        else if (!e->save_frame.empty()) *frame = e->save_frame;
        else { e->scene->draw(reveal_count(e)); *frame = e->scene->frame(); }
    }
    else if (e->menu_open) e->menu.draw(-1,-1,false,e->font,frame);
    else if (e->menu.is_dc2dm() && (e->movie.active() || e->movie_playing_in_java))
        e->movie.draw_rgba(frame,dc4scene::kScreenW,dc4scene::kScreenH);
    else { e->scene->draw(reveal_count(e)); *frame = e->scene->frame(); }
}

void begin_dcpc_menu_exit(Engine* e, std::vector<uint8_t> outgoing, dc4scene::DcpcMenuExit effect) {
    if (!e->scene->start_dcpc_menu_exit(outgoing, effect)) return;
    e->presentation.start_custom_outgoing(std::move(outgoing), e->scene->variable(99,12), 0,
        [e](uint32_t elapsed) { return e->scene->update_classic_menu_exit(elapsed); },
        [e](std::vector<uint8_t>* pixels) { e->scene->draw_classic_menu_exit(pixels); });
    e->presentation_commit_due = e->presentation_reveal = false;
    e->presentation_commit = {};
    e->tick = Clock::now();
}

void begin_dc2pc_boundary(Engine* e, uint32_t wait_ms, bool reveal, std::function<void()> commit,
                          bool title_particles = false, int particle_param = 4) {
    std::vector<uint8_t> outgoing;
    capture_presentation(e,&outgoing,true);
    bool black = true;
    for (size_t i=0; i+3<outgoing.size(); i+=4)
        if (outgoing[i] || outgoing[i+1] || outgoing[i+2]) { black=false; break; }
    if (title_particles && (e->menu.is_dc2pc() || e->menu.is_dc2ty() || e->menu.is_dc2fl() || e->menu.is_dc2sc()) &&
        e->scene->start_dc2ty_title_exit(outgoing, particle_param))
        e->presentation.start_custom_outgoing(std::move(outgoing),e->menu.variable(99,12),wait_ms,
            [e](uint32_t elapsed) { return e->scene->update_classic_menu_exit(elapsed); },
            [e](std::vector<uint8_t>* pixels) { e->scene->draw_classic_menu_exit(pixels); });
    else if (title_particles && dc3wy_break_enabled(e)) {
        auto sheet = dc4ui::dc3wy_break_particle_sheet(e->data_dir);
        e->presentation.start_dc3wy_break(std::move(outgoing), std::move(sheet));
    }
    else if (title_particles && (e->menu.is_dc2dm() ||
             (e->scene && dc4::is_dc3pp_version(e->scene->save_format_version()))))
        e->presentation.start_dc2dm_title(std::move(outgoing),dc4ui::dc2dm_title_particle_sheet(e->data_dir));
    else e->presentation.start(std::move(outgoing),e->menu.variable(99,12),wait_ms,!black);
    e->presentation_commit = std::move(commit);
    e->presentation_reveal = reveal;
    e->presentation_commit_due = false;
    e->presentation_wait_voice = false;
    e->pointer_down = e->menu_down = false;
    e->menu.cancel_pointer();
    e->scene->set_pointer(-1,-1,false);
    e->tick = Clock::now();
}

std::string enter_scene(Engine* e, std::unique_ptr<dc4scene::SceneRunner> next, bool replay, bool retain_title_music = false) {
    e->movie.close(); e->movie_suspended = false;
    if (!retain_title_music) e->audio.stop_bgm();
    e->audio.stop_group(dc4::AudioGroup::Se);
    e->audio.stop_channel(6);
    e->audio.stop_channel(7);
    if (!retain_title_music) e->current_bgm.clear();
    next->set_audio(&e->audio, &e->voice);
    if (retain_title_music) next->seed_dc2dm_bgm(e->current_bgm);
    next->set_observer([e](const dc4::MesCommand& c, const std::string& script) { e->menu.observe(c,script); });
    next->set_auto_save_path(dc4::auto_save_target(e->save_dir,next->save_format_version()).string());
    e->scene = std::move(next);
    apply_config(e);
    e->line_key.clear(); e->log_rows.clear(); e->dialogue_index = -1;
    e->menu_open = false; e->menu_return = false; e->in_game = true; e->replay = replay;
    e->menu.set_in_game(true); e->tick = Clock::now();
    if (!advance_scene(e) && !e->scene->last_error().empty()) return e->scene->last_error();
    return {};
}

std::string start_scene(Engine* e, std::string name, const std::string& label = {}, bool replay = false) {
    auto next = std::make_unique<dc4scene::SceneRunner>(e->data_dir);
    next->set_use_system_menu(e->menu.loaded());
    next->set_font(&e->font, e->textbox_font.get());
    next->set_animation_enabled(true);
    if (std::filesystem::path(name).extension().empty()) name += ".mes";
    if (!next->load_sheets(e->data_dir + "/MES/start.mes") ||
        !next->load_ui_script(e->data_dir + "/MES/" + e->menu.scene_ui_script()) ||
        !next->show_message_window("SYSTEM/MESWIN.CRX") ||
        !next->load_script(e->data_dir + "/MES/" + name, label)) return next->last_error();
    e->menu.initialize_scene(*next,replay);
    const bool selector = dc2dm_script(e,name,"sceselect");
    if (e->menu_open && (selector || dc2dm_script(e,name,"minigame"))) {
        std::vector<uint8_t> outgoing;
        e->menu.draw(-1,-1,false,e->font,&outgoing);
        next->seed_dc2dm_presentation(outgoing);
        return enter_scene(e,std::move(next),replay,selector);
    }
    if (dc2pc_menu(e) && e->menu_open) {
        e->pending_scene = std::move(next);
        // title_*.mes waits six native 200 ms ticks before raw 0D/14.
        // Replay entries have no start announcement or title-entry delay.
        begin_dc2pc_boundary(e,replay ? 0 : 1200,false,[e,replay] {
            const auto error = enter_scene(e,std::move(e->pending_scene),replay);
            if (!error.empty()) LOGE("scene entry: %s",error.c_str());
        }, e->menu.is_dc2sc(), replay ? 9 : 4);
        return {};
    }
    return enter_scene(e,std::move(next),replay);
}

void finish_restore(Engine* e, bool prepared_audio = false) {
    e->scene->set_auto_save_path(dc4::auto_save_target(e->save_dir,e->scene->save_format_version()).string());
    e->menu.restore_scene_progress(*e->scene);
    sync_progress(e);
    e->movie.close();
    if (!prepared_audio) {
        e->audio.stop_group(dc4::AudioGroup::Se);
        e->audio.stop_channel(6);
        e->audio.stop_channel(7);
    }
    e->menu_music = false;
    e->current_bgm.clear();
    e->menu_open = e->menu_return = false; e->in_game = true; e->replay = false;
    e->save_frame_visible = false;
    if (!dc4::is_dc1_version(e->scene->save_format_version()))
        e->menu.initialize_scene(*e->scene, false);
    e->scene->set_variable(9, 7, 0);
    e->line_key.clear();
    if (e->scene->current_line().empty()) {
        advance_scene(e);
    }
    begin_line(e); e->fully_revealed = true;
    e->scene->set_message_visible(true);
    e->log_rows.clear(); e->dialogue_index = 0; record_log_row(e,0);
    e->tick = Clock::now();
}

void sync_quick_save_availability(Engine* e) {
    if (!e || !e->scene || e->save_dir.empty()) return;
    const uint32_t ver = e->scene->save_format_version();
    bool has_quick = !dc4::resolve_save(e->save_dir, ver, 0).empty();
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(e->save_dir, ec)) {
        if (has_quick) break;
        if (!entry.is_regular_file(ec)) continue;
        const std::string lower = dc4::save_lower(entry.path().filename().string());
        if (lower == "dc3pp01.dat" || lower == "dc3pp01.dat.arisa" ||
            lower == "dc3wy01.dat" || lower == "dc3wy01.dat.arisa" ||
            lower == "dc3dd02.dat" || lower == "dc3dd02.dat.arisa" ||
            lower == "quick.arisa") {
            has_quick = true;
            break;
        }
    }
    e->scene->set_quick_save_available(has_quick);
    const auto latest = dc4::latest_save(e->save_dir, ver);
    e->scene->set_latest_save_available(!latest.empty());
}

std::string restore_save(Engine* e, const std::string& path,
                         std::optional<dc4scene::DcpcMenuExit> dcpc_exit = std::nullopt) {
    if (e->presentation.active()) return "Scene transition in progress";
    const bool dcws_replay_load = dc4::is_dcws_version(e->scene->save_format_version()) &&
                                  e->scene->variable(9, 7) == 0;
    if (!e->scene->save_load_allowed() && !dcws_replay_load)
        return "Save/Load unavailable during scene replay";
    if (dc2pc_menu(e)) {
        // Validate and decode into a silent mixer. Failed loads leave the live
        // scene/audio intact; successful loads become audible only behind black.
        auto next = std::make_unique<dc4scene::SceneRunner>(e->data_dir);
        auto audio = std::make_unique<dc4::AudioEngine>();
        next->set_use_system_menu(true);
        next->set_font(&e->font, e->textbox_font.get());
        next->set_animation_enabled(true);
        next->set_audio(audio.get(), &e->voice);
        if (!next->load_sheets(e->data_dir + "/MES/start.mes") ||
            !next->load_ui_script(e->data_dir + "/MES/" + e->menu.scene_ui_script()) ||
            !next->show_message_window("SYSTEM/MESWIN.CRX")) return "Load failed: " + next->last_error();
        if (e->menu.is_dc2dm()) e->menu.restore_scene_progress(*next);
        if (!next->load_state(path)) return "Load failed: " + next->last_error();
        e->pending_scene = std::move(next);
        e->pending_audio = std::move(audio);
        const bool particle_load = e->menu.is_dc2pc() || e->menu.is_dc2ty() || e->menu.is_dc2sc() || e->menu.is_dc2fl();
        // Play the load confirmation voice BEFORE starting the particle boundary
        // so VOICE.DAT decode latency does not spike the first transition frame,
        // and let the particle animation run smoothly alongside the voice.
        if (particle_load) play_system_voice(e, 23);
        const int load_param = (e->menu.is_dc2ty() || e->menu.is_dc2fl()) ? 4 : 5;
        begin_dc2pc_boundary(e,0,true,[e] {
            e->movie.close(); e->movie_suspended = false;
            e->audio.adopt_channels_from(*e->pending_audio);
            e->pending_scene->set_audio(&e->audio,&e->voice);
            e->pending_scene->set_observer([e](const dc4::MesCommand& c,const std::string& script) {
                e->menu.observe(c,script);
            });
            e->scene = std::move(e->pending_scene);
            e->pending_audio.reset();
            apply_config(e);
            finish_restore(e,true);
            e->menu.set_in_game(true);
        }, particle_load, load_param);
        if (e->menu.is_dc2dm()) e->presentation_wait_voice = play_system_voice(e,23);
        return {};
    }
    if (dc4::is_dc3_version(e->scene->save_format_version())) {
        auto probe = std::make_unique<dc4scene::SceneRunner>(e->data_dir);
        if (!probe->load_state(path)) return "Load failed: " + probe->last_error();
        e->audio.stop_group(dc4::AudioGroup::Bgm, 500);
        begin_dc2pc_boundary(e, 0, true, [e, path] {
            if (e->scene->load_state(path)) {
                finish_restore(e, true);
                e->save_frame_visible = false;
                sync_quick_save_availability(e);
            }
        }, true);
        return {};
    }
    std::vector<uint8_t> outgoing;
    if (dcpc_exit && dc4::is_dc1_version(e->scene->save_format_version()))
        capture_presentation(e, &outgoing, true);
    if (!e->scene->load_state(path)) return "Load failed: " + e->scene->last_error();
    finish_restore(e, dc4::is_dalsegno_version(e->scene->save_format_version()) ||
                      dc4::is_dc3_version(e->scene->save_format_version()));
    if (!outgoing.empty()) begin_dcpc_menu_exit(e, std::move(outgoing), *dcpc_exit);
    return {};
}

void menu_page_changed(Engine* e, dc4ui::SystemMenuPage before);
bool play_menu_music(Engine* e, std::string asset, bool loop, bool restart = false);

void open_menu(Engine* e, dc4ui::SystemMenuPage page) {
    if (!e->menu.loaded()) return;
    if (e->scene && e->scene->minigame_active()) e->scene->minigame_pointer(3, -1, -1);
    const auto before = e->menu.page();
    const bool was_story = e->menu.story_picker_active();
    e->menu_open = true; e->menu_down = false;
    e->menu_x = e->menu_y = -1;
    e->menu.set_in_game(e->in_game);
    refresh_menu_saves(e); e->menu.open(page); e->tick = Clock::now();
    menu_page_changed(e, before);
    if (was_story && page == dc4ui::SystemMenuPage::Title && !e->in_game) {
        e->menu_music = false;
        play_menu_music(e, e->menu.title_music(), true, false);
    }
}

bool play_menu_music(Engine* e, std::string asset, bool loop, bool restart) {
    if (asset.empty()) return false;
    std::replace(asset.begin(),asset.end(),'\\','/');
    if (std::filesystem::path(asset).extension().empty()) asset += ".pcm";
    std::string normalized = asset;
    std::transform(normalized.begin(), normalized.end(), normalized.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    if (!restart && e->current_bgm == normalized && e->audio.channel_playing(0)) return true;
    int first = 0, last = 0;
    if(e->menu.scene_ui_script() != "start.mes") dc4::bgm_loop_for(asset,&first,&last);
    e->audio.set_group_volume(dc4::AudioGroup::Bgm,100);
    const auto path = dc4::resolve_asset(e->data_dir + "/" + asset);
    const dc4::AudioPlayback options{loop, size_t(std::max(0,first)), size_t(std::max(0,last))};
    const bool ok = restart && e->menu.page() == dc4ui::SystemMenuPage::Music
        ? e->audio.play_replay_file(path, options, false) : e->audio.play_file(0, path, options);
    if (ok) e->current_bgm = normalized;
    else e->current_bgm.clear();
    return ok;
}

void return_to_title_now(Engine* e, bool dcpc_title_exit = false) {
    using P = dc4ui::SystemMenuPage;
    e->dc2ty_title_exit_pending = false;
    e->startup_movie = e->startup_title_voice_pending = false;
    e->movie.close();
    if (e->menu.is_dc2dm()) e->movie_from_scene = false;
    e->movie_suspended = false;
    e->scene->finish_movie();
    if (!e->menu.loaded() && dc4::is_dalsegno_version(e->scene->save_format_version()) &&
            e->scene->open_dalsegno_title(reveal_count(e))) {
        e->menu_open = false;
        e->in_game = true;
        advance_scene(e);
        save_profile(e);
        e->tick = Clock::now();
        return;
    }
    e->audio.stop_all();
    e->current_bgm.clear();
    save_profile(e);
    if (!e->menu.loaded()) {
        e->menu_open = false;
        e->in_game = true;
        static const char* kOpeningCandidates[] = {
            "dc4_kyo20190204a1.mes", "dc4_start.mes",
            "title_00.mes", "title_01.mes", "title_main.mes", "title.mes", "main.mes", "start.mes"
        };
        std::string opening_script;
        if (dc4::is_dc1_version(e->scene->save_format_version())) {
            const bool opened = dcpc_title_exit ? e->scene->return_to_dcpc_title() : e->scene->open_dcpc_title();
            if (opened) advance_scene(e);
            e->tick = Clock::now();
            return;
        }
        for (const char* cand : kOpeningCandidates) {
            std::string p = e->data_dir + "/MES/" + cand;
            if (dc4::asset_exists(p)) { opening_script = cand; break; }
        }
        if (opening_script.empty()) opening_script = "start.mes";
        if (dc4::is_dalsegno_version(e->scene->save_format_version()) ||
            dc4::is_dc3_version(e->scene->save_format_version())) {
            opening_script = "main.mes";
        }
        e->scene->load_script(e->data_dir + "/MES/" + opening_script);
        if (opening_script == "main.mes") {
            if (!dc4::is_dalsegno_version(e->scene->save_format_version())) {
                if (e->scene->has_label("start_main")) e->scene->jump_to_label("start_main");
                else if (e->scene->has_label("main")) e->scene->jump_to_label("main");
            }
        }
        advance_scene(e);
        return;
    }
    const bool dc2fl_replay_exit = (e->menu.is_dc2fl() || e->menu.is_dc2sc()) && (e->replay || (e->scene && e->scene->variable(9, 7) == 1));
    e->in_game = false;
    e->replay = false;
    e->scene->finish_replay();
    e->menu.set_in_game(false);
    open_menu(e, dc2fl_replay_exit ? P::Scenes : P::Title);
    if (dc2fl_replay_exit) {
        e->menu.resume_scenes();
    } else if (e->menu.is_dc2ty() || e->menu.is_dc2fl() || e->menu.is_dc2sc()) {
        e->menu.open_title_intro();
        e->startup_title_voice_pending = true;
    }
    e->menu_music = false;
    play_menu_music(e, e->menu.title_music(), true);
}

void return_to_title(Engine* e) {
    if (e->presentation.active()) return;
    if (e->in_game && dc4::is_dc1_version(e->scene->save_format_version())) {
        return_to_title_now(e, true);
        return;
    }
    if (e->in_game && dc4::is_dc3_version(e->scene->save_format_version())) {
        if (is_dc3wy_or_dd(e) && !e->save_frame_visible &&
            dc4::save_lower(e->scene->script_name()) == "main.mes") {
            return;
        }
        const bool movie = e->movie.active() || e->movie_playing_in_java || !e->scene->pending_movie().empty();
        e->audio.stop_group(dc4::AudioGroup::Bgm, 500);
        begin_dc2pc_boundary(e, 0, !is_dc3wy_or_dd(e), [e] {
            e->save_frame_visible = false;
            return_to_title_now(e);
        }, !movie);
        return;
    }
    if (e->menu.is_dc2dm() && e->in_game) {
        const bool movie = e->movie.active() || e->movie_playing_in_java || !e->scene->pending_movie().empty();
        if (!movie && dc2dm_script(e,e->scene->script_name(),"sceselect")) {
            return_to_title_now(e);
            return;
        }
        begin_dc2pc_boundary(e,0,true,[e] { return_to_title_now(e); },!movie);
        if (movie) {
            e->movie.close();
            e->movie_from_scene = false;
            e->scene->finish_movie();
            e->audio.stop_all();
            if (e->movie_playing_in_java) {
                e->movie_playing_in_java = false;
                JNIEnv* env = nullptr;
                bool attached = false;
                if (e->vm && e->vm->GetEnv(reinterpret_cast<void**>(&env),JNI_VERSION_1_6) != JNI_OK)
                    attached = e->vm->AttachCurrentThread(&env,nullptr) == JNI_OK;
                if (env && e->activity) {
                    jclass cls = env->GetObjectClass(e->activity);
                    jmethodID stop = env->GetMethodID(cls,"stopMovie","()V");
                    if (stop) env->CallVoidMethod(e->activity,stop);
                    env->DeleteLocalRef(cls);
                }
                if (attached) e->vm->DetachCurrentThread();
                e->audio.set_device_paused(false);
            }
        }
        return;
    }
    if (dc2pc_menu(e) && e->in_game) {
        // TY/FL/SC advmenu/go_title waits five 200 ms ticks before raw0D(14,4).
        const bool particle_exit = e->menu.is_dc2ty() || e->menu.is_dc2fl() || e->menu.is_dc2sc();
        const bool replay_exit = (e->menu.is_dc2fl() || e->menu.is_dc2sc()) &&
            (e->replay || (e->scene && e->scene->variable(9, 7) == 1));
        e->dc2ty_title_exit_pending = particle_exit;
        begin_dc2pc_boundary(e,1000,!particle_exit || replay_exit,[e] { return_to_title_now(e); },
            e->menu.is_dc2dm() || particle_exit, 4);
    } else return_to_title_now(e);
}

void finish_scenario_menu(Engine* e, dc4ui::SystemMenuPage page) {
    e->in_game = false; e->replay = false;
    e->scene->finish_replay();
    e->audio.stop_all(); e->menu_music = false;
    save_profile(e); open_menu(e,page);
    if (page == dc4ui::SystemMenuPage::Title && (e->menu.is_dc2ty() || e->menu.is_dc2fl() || e->menu.is_dc2sc())) {
        e->menu.open_title_intro();
        e->startup_title_voice_pending = true;
    }
    if (page == dc4ui::SystemMenuPage::Scenes) e->menu.resume_scenes();
    if (page != dc4ui::SystemMenuPage::Music) play_menu_music(e,e->menu.title_music(),true);
}

void menu_page_changed(Engine* e, dc4ui::SystemMenuPage before) {
    using P = dc4ui::SystemMenuPage;
    if (e->menu.page() == before) return;
    if (before == P::Music && e->menu.page() != P::Config) e->audio.cancel_replay();
    if (e->menu.page() == P::Music) {
        e->audio.stop_bgm();
        e->menu_music = false;
        e->current_bgm.clear();
    } else if (e->menu.page() == P::Title || e->menu.page() == P::Extras) {
        if (!e->in_game) {
            e->menu_music = false;
            play_menu_music(e, e->menu.title_music(), true);
        }
    } else if (before == P::Music && e->menu.page() != P::Config) {
        e->menu_music = false;
        if (!e->in_game) {
            play_menu_music(e, e->menu.title_music(), true);
        }
    }
    play_system_voice(e, e->menu.page_voice_event(before));
}

bool play_movie_resource(Engine* e, const std::string& asset, bool from_scene, std::string* error) {
    e->movie_from_scene = from_scene;
    std::string full_path = dc4::resolve_movie_file(e->data_dir, g_config.overlay, g_config.language, asset);
    if (full_path.empty()) {
        if (error) *error = "movie resource not found: " + asset;
        LOGE("movie resource not found: %s in %s", asset.c_str(), e->data_dir.c_str());
        return false;
    }

    const bool is_dc4 = dc4::is_dc4_or_dc4ph_game(e->data_dir);
    const bool is_kotori = is_dc4 && (dc4::is_kotori_song_movie(asset) || (e->scene && e->scene->is_effect_movie()));

    // FFmpeg probes the contents, including MP4 files shipped with .mpg names.
    {
        if (!is_kotori) {
            if (!e->audio.channel_playing(0) || from_scene) {
                e->audio.stop_group(dc4::AudioGroup::Bgm);
            }
        }
        dc4::AudioEngine* movie_audio = is_kotori ? nullptr : &e->audio;
        if (e->movie.open_file(full_path, movie_audio, error)) {
            e->movie_frame_serial = UINT64_MAX;
            LOGI("movie playing natively via FFmpeg (kotori_song=%d): %s", is_kotori, full_path.c_str());
            return true;
        }
        LOGW("native movie open failed for %s (%s), falling back to Java MediaPlayer",
             full_path.c_str(), error ? error->c_str() : "unknown");
    }

    if (e->activity && e->vm) {
        JNIEnv* env = nullptr;
        bool attached = false;
        if (e->vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
            if (e->vm->AttachCurrentThread(&env, nullptr) == JNI_OK) attached = true;
        }
        if (env) {
            jclass cls = env->GetObjectClass(e->activity);
            jmethodID play_method = env->GetMethodID(cls, "playMovie", "(Ljava/lang/String;F)V");
            if (play_method) {
                if (!is_kotori) {
                    if (!e->audio.channel_playing(0) || from_scene) {
                        e->audio.stop_group(dc4::AudioGroup::Bgm);
                    }
                    e->audio.set_device_paused(true);
                }
                jstring jpath = env->NewStringUTF(full_path.c_str());
                // Startup runs on the UI thread, where Java can complete synchronously.
                e->movie_playing_in_java = true;
                const float gain = is_kotori ? 0.0f :
                    (e->scene && (dc4::is_dalsegno_version(e->scene->save_format_version()) ||
                                  dc4::is_dc3_version(e->scene->save_format_version())))
                        ? e->scene->dalsegno_movie_gain() : 1.0f;
                env->CallVoidMethod(e->activity, play_method, jpath, jfloat(gain));
                const bool failed = env->ExceptionCheck();
                if (failed) {
                    env->ExceptionClear();
                    e->movie_playing_in_java = false;
                    e->audio.set_device_paused(false);
                    if (error) *error = "Java movie playback failed";
                }
                env->DeleteLocalRef(jpath);
                env->DeleteLocalRef(cls);
                if (attached) e->vm->DetachCurrentThread();
                if (failed) return false;
                LOGI("movie playing in Java MediaPlayer: %s", full_path.c_str());
                return true;
            }
            env->DeleteLocalRef(cls);
            if (attached) e->vm->DetachCurrentThread();
        }
    }

    dc4::AudioEngine* movie_audio = is_kotori ? nullptr : (e->audio.channel_playing(0) ? nullptr : &e->audio);
    return e->movie.open_file(full_path, movie_audio, error);
}

bool finish_movie_playback(Engine* e, bool skipped = false) {
    const bool from_scene = e->movie_from_scene;
    const double remaining = skipped ? e->movie.duration() - e->movie.time() : 0;
    e->movie.close();
    e->movie_from_scene = false;
    e->movie_playing_in_java = false;
    e->movie_suspended = false;
    if (e->startup_movie) {
        e->startup_movie = false;
        if (!e->menu.loaded()) {
            e->menu_open = false;
            e->in_game = true;
            sync_quick_save_availability(e);
            advance_scene(e);
            e->tick = Clock::now();
            return true;
        }
        e->in_game = e->replay = false;
        open_menu(e, dc4ui::SystemMenuPage::Title);
        e->menu.open_title_intro();
        e->startup_title_voice_pending = true;
        play_menu_music(e, e->menu.title_music(), true);
        e->tick = Clock::now();
        return true;
    }
    if (remaining > 0 && e->audio.channel_playing(0))
        e->audio.seek_channel_seconds(0, e->audio.channel_position_seconds(0) + remaining);
    if (from_scene) {
        e->scene->finish_movie();
        return advance_scene(e);
    }
    if (e->menu_open && e->menu.page() != dc4ui::SystemMenuPage::Music)
        play_menu_music(e, e->menu.title_music(), true);
    e->tick = Clock::now();
    return true;
}

std::string menu_action(Engine* e, const dc4ui::SystemMenuAction& action) {
    using A = dc4ui::SystemMenuActionType;
    using P = dc4ui::SystemMenuPage;
    switch (action.type) {
    case A::None: return {};
    case A::Back:
        play_system_voice(e, 11);
        if (e->in_game) { e->menu_open = false; e->tick = Clock::now(); return "close"; }
        return "quit";
    case A::Quit:
        e->quitting = e->menu.is_dc2dm() && play_system_voice(e,20);
        return e->quitting ? "quit-wait" : "quit";
    case A::NewGame: case A::StartScene: {
        if (!dc2pc_menu(e) || action.type != A::StartScene || (e->menu.is_dc2dm() && action.voice_event))
            play_system_voice(e,action.voice_event ? action.voice_event : 7);
        auto error = start_scene(e, action.asset.empty() ? kOpening : action.asset, action.label, action.type == A::StartScene);
        return error.empty() ? "start" : error;
    }
    case A::Save: case A::Load:
        if (!e->scene->save_load_allowed()) return {};
        if (action.type == A::Save && !e->in_game) return {};
        if (action.voice_event) play_system_voice(e, action.voice_event);
        // dc4SlotsOpen owns the entry announcement after Java scans the slots.
        // Starting it here too repeats the opening words after that scan.
        e->menu_return = e->menu_open; e->return_page = e->menu.page(); e->menu_open = false;
        return action.type == A::Save ? "save" : "load";
    case A::QuickLoad: case A::AutoLoad: case A::LatestLoad: {
        if (!e->scene->save_load_allowed()) return {};
        play_system_voice(e, 8);
        const auto version=e->scene->save_format_version();
        const std::string path=action.type==A::LatestLoad ? dc4::latest_save(e->save_dir,version).string() :
            action.type==A::AutoLoad ? dc4::auto_save(e->save_dir,version).string() : dc4::resolve_save(e->save_dir,version,0).string();
        if(path.empty())return "No saved game";
        auto error = restore_save(e,path); return error.empty() ? "start" : error;
    }
    case A::SettingsChanged: apply_config(e); save_profile(e); return {};
    case A::PlayVoice:
        apply_config(e);
        save_profile(e);
        if (e->menu.is_dc2sc() && e->menu.story_picker_active()) {
            const auto story_bgm = e->menu.title_music();
            if (story_bgm.empty()) {
                e->audio.stop_bgm();
                e->menu_music = false;
                e->current_bgm.clear();
            } else {
                play_menu_music(e, story_bgm, true, false);
            }
        }
        if ((e->menu.is_dc2ty() || e->menu.is_dc2fl() || e->menu.is_dc2sc()) && e->scene) e->scene->prepare_system_voice();
        e->audio.set_channel_user_volume(8, 100);
        return play_row_voice(e,action.asset) ? "" : "Voice unavailable";
    case A::PlayMusic: {
        const bool in_music_mode = e->menu.page() == dc4ui::SystemMenuPage::Music;
        const bool loop = in_music_mode ? (e->menu.variable(100,26) == 0) : true;
        e->menu_music = play_menu_music(e,action.asset,loop,in_music_mode);
        return e->menu_music ? "" : "Music unavailable: " + action.asset;
    }
    case A::StopMusic: e->audio.stop_bgm(); e->menu_music = false; e->current_bgm.clear(); return {};
    case A::Title: {
        return_to_title(e);
        return {};
    }
    case A::SeekMusic: e->audio.seek_channel_fraction(0,double(action.index)/100); return {};
    case A::PlayMovie: {
        std::string error;
        if (!play_movie_resource(e, action.asset, false, &error)) return error;
        e->tick = Clock::now(); return {};
    }
    }
    return {};
}

void tick_engine(Engine* e) {
    const auto now = Clock::now();
    const auto delta = std::chrono::duration_cast<std::chrono::milliseconds>(now-e->tick).count();
    e->tick = now;
    if (e->paused || e->quitting) return;
    const uint32_t elapsed = uint32_t(std::clamp<int64_t>(delta,0,250));
    if (e->presentation.active()) {
        const uint32_t step = std::min<uint32_t>(elapsed, 50);
        e->line_start += std::chrono::milliseconds(step);
        if (e->presentation_wait_voice) {
            if (e->audio.channel_playing(8)) return;
            e->presentation_wait_voice = false;
            e->tick = Clock::now();
            return;
        }
        if (e->presentation_commit_due) {
            e->presentation_commit_due = false;
            auto commit = std::move(e->presentation_commit);
            e->presentation_commit = {};
            if (commit) commit();
            if (e->presentation_reveal) {
                std::vector<uint8_t> incoming;
                capture_presentation(e,&incoming);
                e->presentation.reveal(std::move(incoming));
            } else e->presentation.finish(); // Scenario VM owns its authored reveal.
            e->tick = Clock::now();
        } else if (e->presentation.update(step)) e->presentation_commit_due = true;
        // Commit on the next render tick, so even an immediate-dialogue entry
        // displays one complete black frame before its destination is revealed.
        // Text reveal and VM/audio commands start only after the boundary.
        return;
    }
    if (e->movie_playing_in_java) return;
    if (!e->menu_open && !e->movie.active() && !e->scene->pending_movie().empty()) {
        std::string error;
        std::string mov = e->scene->pending_movie();
        e->menu_down = false;
        if (!play_movie_resource(e, mov, true, &error)) {
            LOGE("movie: %s", error.c_str());
            e->scene->finish_movie();
            advance_scene(e);
        }
    }
    if (e->movie.active() && !e->movie_suspended) {
        e->movie.update(elapsed);
        if (e->movie.finished()) finish_movie_playback(e);
        return;
    }
    if (e->menu_open && e->menu_music && !e->audio.channel_playing(0)) {
        e->menu_music = false;
        menu_action(e,e->menu.music_finished());
    }
    if (e->menu_open && e->menu.page() == dc4ui::SystemMenuPage::Music)
        e->menu.set_music_position(int(100*e->audio.channel_fraction(0)));
    if (e->menu_open) {
        e->menu.update(elapsed);
        if (e->startup_title_voice_pending && e->menu.title_voice_ready()) {
            e->startup_title_voice_pending = false;
            play_system_voice(e, 1);
        }
        return;
    }
    if (!e->in_game) return;
    if (e->scene->dalsegno_replay_active() && e->scene->dalsegno_confirmation_active())
        e->line_start += std::chrono::milliseconds(delta);
    const uint16_t scene_ver = uint16_t(e->scene->save_format_version() & 0xFFFF);
    const bool clamp_scene_step = scene_ver == 0x9C69 || scene_ver == 0x3B69 ||
        dc4::is_dalsegno_version(scene_ver) || dc4::is_dc3_version(scene_ver);
    const uint32_t scene_step = (clamp_scene_step &&
        (e->scene->animating() || e->scene->waiting_for_time()))
        ? std::min<uint32_t>(elapsed, 50) : elapsed;
    e->scene->update(scene_step);
    if (e->scene->script_ready()) advance_scene(e);
    if (e->scene->quit_requested()) return;
    if (e->scene->scene_ended() && e->scene->last_error().empty()) {
        auto target = e->scene->next_script();
        std::transform(target.begin(),target.end(),target.begin(),[](unsigned char c){return char(std::tolower(c));});
        if (target.size() > 4 && target.substr(target.size()-4) == ".mes") target.resize(target.size()-4);
        if (e->menu.loaded()) {
            auto page = e->replay ? dc4ui::SystemMenuPage::Scenes : dc4ui::SystemMenuPage::Title;
            if (target == "music") page = dc4ui::SystemMenuPage::Music;
            if (target == "cgmode" || target.rfind("cg_",0)==0) page = dc4ui::SystemMenuPage::Gallery;
            if (target == "scemode" || target == "sce_end" || target == "sc_end" || target.rfind("sce_",0)==0) page = dc4ui::SystemMenuPage::Scenes;
            if (target == "config" || target == "option") page = dc4ui::SystemMenuPage::Config;
            if (dc2pc_menu(e) && !dc2dm_script(e,e->scene->script_name(),"sceselect"))
                begin_dc2pc_boundary(e,target == "sc_end" ? 600 : 0,true,[e,page] { finish_scenario_menu(e,page); });
            else finish_scenario_menu(e,page);
        } else {
            if (!target.empty()) {
                std::string p = e->data_dir + "/MES/" + target + ".mes";
                if (e->scene->load_script(p)) {
                    e->in_game = true;
                    advance_scene(e);
                    begin_line(e);
                    return;
                }
            }
            if (dc4::is_dc1_version(e->scene->save_format_version())) {
                return_to_title_now(e);
                return;
            }
            std::string p = e->data_dir + "/MES/main.mes";
            if (!e->scene->load_script(p)) {
                p = e->data_dir + "/MES/start.mes";
                e->scene->load_script(p);
            }
            e->in_game = true;
            advance_scene(e);
            begin_line(e);
        }
    }
}
}  // namespace

extern "C" {
JNIEXPORT void JNICALL
Java_org_dc4engine_Dc4Activity_dc4Configure(JNIEnv* env, jobject, jstring saves, jstring overlay, jstring encoding, jstring font, jstring language) {
    if (g_engine) return;
    g_config = {jstr_to_std(env,saves),jstr_to_std(env,overlay),jstr_to_std(env,encoding),jstr_to_std(env,font),language ? jstr_to_std(env,language) : ""};
    if (g_config.language == "id") dc4::set_language(dc4::Language::Indonesian);
    else if (g_config.language == "en") dc4::set_language(dc4::Language::English);
    else if (g_config.language == "jp") dc4::set_language(dc4::Language::Japanese);
}

JNIEXPORT jstring JNICALL
Java_org_dc4engine_Dc4Activity_dc4ValidateSaveFile(JNIEnv* env,jobject,jstring base,jstring overlay,jstring encoding,jstring path) {
    if (g_engine) return env->NewStringUTF("Close the running game before importing saves");
    const auto data = jstr_to_std(env,base);
    dc4::configure_resources(data,jstr_to_std(env,overlay),jstr_to_std(env,encoding));
    dc4scene::SceneRunner candidate(data);
    if (!candidate.load_state(jstr_to_std(env,path)))
        return env->NewStringUTF(candidate.last_error().c_str());
    return env->NewStringUTF("");
}

JNIEXPORT void JNICALL
Java_org_dc4engine_Arisa32Activity_dc4ConfigureDisplay(JNIEnv*, jobject, jint font_size, jint visual_effect_level) {
    g_config.visual_effect_level = std::clamp(int(visual_effect_level), 0, 3);
    const int clamped_font = std::clamp(int(font_size), 18, 22);
    if (g_engine) {
        g_engine->menu.set_visual_effects_enabled(g_config.visual_effects_enabled());
        if (g_engine->scene) {
            g_engine->scene->set_visual_effect_level(g_config.visual_effect_level);
            if (!dc4::is_dc1_version(g_engine->scene->save_format_version())) {
                g_config.font_size = clamped_font;
                g_engine->scene->set_dialogue_font_size(clamped_font);
                g_engine->log.set_font_size(clamped_font);
            }
        }
        return;
    }
    g_config.font_size = clamped_font;
}

JNIEXPORT jobjectArray JNICALL
Java_org_dc4engine_Arisa32Activity_dc4ExtractOverlayScenarioTitles(JNIEnv* env, jclass, jstring overlayDir) {
    const auto titles = dc4::extract_overlay_scenario_titles(jstr_to_std(env, overlayDir));
    if (titles.empty()) return nullptr;
    jclass byte_arr_cls = env->FindClass("[B");
    if (!byte_arr_cls) return nullptr;
    jobjectArray result = env->NewObjectArray(jsize(titles.size() * 2), byte_arr_cls, nullptr);
    env->DeleteLocalRef(byte_arr_cls);
    if (!result) return nullptr;
    jsize idx = 0;
    for (const auto& entry : titles) {
        jbyteArray key = env->NewByteArray(jsize(entry.first.size()));
        jbyteArray val = env->NewByteArray(jsize(entry.second.size()));
        if (!key || !val) {
            if (key) env->DeleteLocalRef(key);
            if (val) env->DeleteLocalRef(val);
            env->DeleteLocalRef(result);
            return nullptr;
        }
        if (!entry.first.empty())
            env->SetByteArrayRegion(key, 0, jsize(entry.first.size()), reinterpret_cast<const jbyte*>(entry.first.data()));
        if (!entry.second.empty())
            env->SetByteArrayRegion(val, 0, jsize(entry.second.size()), reinterpret_cast<const jbyte*>(entry.second.data()));
        env->SetObjectArrayElement(result, idx++, key);
        env->SetObjectArrayElement(result, idx++, val);
        env->DeleteLocalRef(key);
        env->DeleteLocalRef(val);
    }
    return result;
}

JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Dc4Activity_dc4Init(JNIEnv* env, jobject thiz, jstring data_dir) {
    if (g_engine) return JNI_TRUE;
    const auto requested_data = jstr_to_std(env, data_dir);
    dc4::MesFile requested_main;
    const auto ds_version = dc4::dalsegno_game_version(requested_data);
    const auto dc3_version = dc4::dc3_game_version(requested_data);
    if (requested_main.load_file(requested_data + "/MES/main.mes") &&
        (!dc4::dalsegno_script_matches(ds_version, requested_main.version) ||
         !dc4::dc3_script_matches(dc3_version, requested_main.version))) {
        LOGE("game requires a separate profile; cannot initialize: %s", requested_data.c_str());
        return JNI_FALSE;
    }
    // Emulate Japanese system environment (Locale Emulator)
    std::setlocale(LC_ALL, "ja_JP.UTF-8");
    setenv("LANG", "ja_JP.UTF-8", 1);
    setenv("LC_ALL", "ja_JP.UTF-8", 1);
    Engine* e = new Engine();
    g_engine = e;  // Decoder is needed during initialization/first dialogue.
    e->data_dir = jstr_to_std(env, data_dir);
    e->save_dir = g_config.saves;
    if (g_config.encoding.empty()) g_config.encoding = "windows-31j";
    if (!dc4::configure_resources(e->data_dir,g_config.overlay,g_config.encoding)) {
        LOGE("The patch belongs to a different Dal Segno edition");
        destroy_engine(env);
        return JNI_FALSE;
    }
    if (g_config.language == "id") dc4::set_language(dc4::Language::Indonesian);
    else if (g_config.language == "en") dc4::set_language(dc4::Language::English);
    else if (g_config.language == "jp") dc4::set_language(dc4::Language::Japanese);
    env->GetJavaVM(&e->vm);
    av_jni_set_java_vm(e->vm, nullptr);
    e->activity = env->NewGlobalRef(thiz);
    jclass cls = env->GetObjectClass(thiz);
    e->decode_sjis = env->GetMethodID(cls, "decodeSjis", "([B)Ljava/lang/String;");
    env->DeleteLocalRef(cls);
    if (!e->activity || !e->decode_sjis) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        LOGE("cannot initialize Java text decoder");
        destroy_engine(env);
        return JNI_FALSE;
    }
    dc4scene::g_sjis_decoder = &decode_sjis;

    std::string err;
    if (e->voice.open(e->data_dir + "/VOICE.DAT", &err))
        LOGI("VOICE.DAT: %zu entries", e->voice.entries().size());
    else LOGE("VOICE.DAT: %s", err.c_str());
    if (!e->audio.init()) LOGE("audio init failed; continuing without device output");

    const bool scripted_dcpc = dc4::is_dc1_game(e->data_dir);
    const bool menu_ok = !scripted_dcpc && e->menu.load(e->data_dir, &err);
    bool font_ok = false;
    if (!g_config.font.empty()) {
        dc4::MesFile main_script;
        const bool main_ok = main_script.load_file(dc4::resolve_asset(e->data_dir + "/MES/main.mes"));
        const bool dc2dm_or_dc3 = main_ok &&
            (main_script.dialect == dc4::MesDialect::ClassicDM || dc4::is_dc3_version(main_script.version));
        const int face_index = dc2dm_or_dc3 ? 0 : dc4::is_latin() && e->menu.scene_ui_script() == "start.mes" ? 2 : 1;
        std::vector<uint8_t> asset_font;
        if (g_config.font.rfind("asset://", 0) == 0) {
            jclass activity_cls = env->GetObjectClass(thiz);
            jmethodID read_asset = env->GetMethodID(activity_cls, "readAssetBytes", "(Ljava/lang/String;)[B");
            env->DeleteLocalRef(activity_cls);
            if (read_asset) {
                jstring asset_path = env->NewStringUTF(g_config.font.c_str() + 8);
                auto raw = static_cast<jbyteArray>(env->CallObjectMethod(thiz, read_asset, asset_path));
                env->DeleteLocalRef(asset_path);
                if (env->ExceptionCheck()) env->ExceptionClear();
                if (raw) {
                    const jsize len = env->GetArrayLength(raw);
                    if (len > 0) {
                        asset_font.resize(size_t(len));
                        env->GetByteArrayRegion(raw, 0, len, reinterpret_cast<jbyte*>(asset_font.data()));
                    }
                    env->DeleteLocalRef(raw);
                }
            }
        }
        auto load_font = [&](dc4scene::FontRenderer& target, int index) {
            if (!asset_font.empty()) return target.load_memory(asset_font, index, 22.0f);
            return target.load(g_config.font, index, 22.0f);
        };
        font_ok = load_font(e->font, face_index) || load_font(e->font, 0);
        if (font_ok) LOGI("font: %s", g_config.font.c_str());
        if (font_ok && (scripted_dcpc || dc4::is_dc4_or_dc4ph_game(e->data_dir))) {
            auto textbox_font = std::make_unique<dc4scene::FontRenderer>();
            if (load_font(*textbox_font, 0))
                e->textbox_font = std::move(textbox_font);
        }
    }
    for (const char* path : kFontCandidates) {
        if (font_ok) break;
        if (e->font.load(path, 0, 22.0f)) {
            LOGI("font: %s", path);
            font_ok = true;
            break;
        }
    }
    if (!font_ok) LOGE("no CJK font found; text will be blank");
    bool imported_pc_progress = false;
    if (!menu_ok) {
        LOGI("system menus unavailable (%s); using in-game flow", err.c_str());
        e->menu_open = false;
        e->in_game = true;
    } else {
        std::string parent_dir = std::filesystem::path(e->data_dir).parent_path().string();
        const bool classic_dc2 = e->menu.is_dc2pc() || e->menu.is_dc2ty() || e->menu.is_dc2fl() || e->menu.is_dc2sc();
        const bool has_local_profile = !e->save_dir.empty() &&
            std::filesystem::exists(e->save_dir + "/system-profile.dat");
        if (classic_dc2) {
            if (has_local_profile) e->menu.load_profile(e->save_dir + "/system-profile.dat");
        } else {
            // Retain the existing import order and discovery for other games.
            for (const auto& dir : {e->save_dir, e->data_dir, parent_dir}) {
                if (dir.empty()) continue;
                for (const auto& sub : {"/system.dat", "/SAVEDATA/system.dat", "/savedata/system.dat"})
                    if (std::filesystem::exists(dir + sub)) e->menu.load_system_dat(dir + sub);
            }
            for (const auto& dir : {e->data_dir, e->save_dir})
                if (std::filesystem::exists(dir + "/system-profile.dat"))
                    e->menu.load_profile(dir + "/system-profile.dat");
        }
        const auto child_ci = [](const std::filesystem::path& root, const std::string& name) {
            std::error_code ec;
            for (const auto& entry : std::filesystem::directory_iterator(root, ec)) {
                auto candidate = entry.path().filename().string();
                std::transform(candidate.begin(), candidate.end(), candidate.begin(),
                               [](unsigned char c) { return char(std::tolower(c)); });
                if (candidate == name) return entry.path();
            }
            return root / name;
        };
        if (classic_dc2) {
            std::vector<std::filesystem::path> folders;
            if (!e->save_dir.empty()) folders.emplace_back(e->save_dir);
            // Only probe game-folder Savegame/SaveData as a first-run fallback when saves live
            // in internal app storage (external game directory not writable) and no profile exists yet.
            const bool save_in_game_dir = is_path_within(e->save_dir, e->data_dir)
                || is_path_within(e->save_dir, parent_dir);
            if (!save_in_game_dir && !has_local_profile) {
                for (const auto& dir : {e->data_dir, parent_dir}) {
                    if (dir.empty()) continue;
                    const std::filesystem::path root(dir);
                    if (e->menu.is_dc2ty()) {
                        folders.push_back(child_ci(root, "savegame"));
                        folders.push_back(child_ci(child_ci(root, "advdata"), "savegame"));
                    }
                    folders.push_back(child_ci(root, "savedata"));
                    folders.push_back(child_ci(child_ci(root, "advdata"), "savedata"));
                }
            }
            std::set<std::string> imported_paths;
            for (const auto& folder : folders) {
                const auto path = child_ci(folder, "system.dat");
                std::string import_error;
                if (!std::filesystem::is_regular_file(path) || !imported_paths.insert(path.string()).second) continue;
                if (e->menu.load_system_dat(path.string(), &import_error)) {
                    imported_pc_progress = true;
                    LOGI("Imported PC progress: %s", path.string().c_str());
                } else LOGE("PC progress rejected: %s (%s)", path.string().c_str(), import_error.c_str());
            }
        }
    }
    const bool is_ds_family = ds_version != 0;
    const bool is_dc3_family = dc3_version != 0;
    if (menu_ok || is_ds_family || is_dc3_family || scripted_dcpc) e->confirm.load(e->data_dir);
    e->menu.bind_confirmations(e->confirm);
    e->menu.bind_confirmations(e->save_screen.confirm_dialog());
    e->menu.set_confirmation_changed_callback([e] { save_profile(e); });
    const auto load_read_lines = [&] {
        std::ifstream read_file(e->save_dir + "/read-lines.txt",std::ios::binary);
        std::string read_key;
        while (e->read_lines.size() < 100000 && std::getline(read_file,read_key))
            if (read_key.size() <= 300) e->read_lines.insert(read_key);
    };
    const bool dc2dm_read_history = e->menu.is_dc2dm();
    if (dc2dm_read_history) load_read_lines();
    if (menu_ok && !e->save_dir.empty() && (imported_pc_progress || !std::filesystem::exists(e->save_dir + "/system-profile.dat"))) {
        save_profile(e);
    }
    if (!dc2dm_read_history) load_read_lines();
    if (e->menu.profile_requires_save()) save_profile(e);

    e->scene.reset(new dc4scene::SceneRunner(e->data_dir));
    e->scene->set_use_system_menu(menu_ok);
    e->scene->set_latin_mode(dc4::is_latin());
    e->scene->set_font(&e->font, e->textbox_font.get());
    e->log.set_font_size(g_config.font_size);
    e->scene->set_visual_effect_level(g_config.visual_effect_level);
    if (!scripted_dcpc || e->audio.device_ready())
        e->scene->set_audio(&e->audio, &e->voice);
    e->scene->set_animation_enabled(true);
    e->scene->set_observer([e](const dc4::MesCommand& c,const std::string& script){e->menu.observe(c,script);});

    e->scene->load_sheets(e->data_dir + "/MES/start.mes");
    const std::string ui_script = (is_ds_family || is_dc3_family || scripted_dcpc)
        ? "start.mes"
        : e->menu.scene_ui_script();
    e->scene->load_ui_script(e->data_dir + "/MES/" + ui_script);
    if (!scripted_dcpc) e->scene->set_dialogue_font_size(g_config.font_size);
    e->scene->show_message_window("SYSTEM/MESWIN.CRX");

    static const char* kOpeningCandidates[] = {
        "dc4_kyo20190204a1.mes",
        "dc4_start.mes",
        "title_00.mes",
        "title_01.mes",
        "title_main.mes",
        "title.mes",
        "main.mes",
        "start.mes"
    };
    std::string opening_script = scripted_dcpc ? "start.mes" : "";
    for (const char* cand : kOpeningCandidates) {
        if (!opening_script.empty()) break;
        std::string p = e->data_dir + "/MES/" + cand;
        if (dc4::asset_exists(p)) {
            opening_script = cand;
            break;
        }
    }
    if (opening_script.empty()) opening_script = "start.mes";
    if (dc4::is_dalsegno_version(e->scene->save_format_version()) || is_dc3_family) {
        opening_script = "main.mes";
    }

    // START.MES joins both display-mode choices at "04", before the opening movie.
    const char* opening_entry = scripted_dcpc ? "04" : "";
    if (!e->scene->load_script(e->data_dir + "/MES/" + opening_script, opening_entry)) {
        LOGE("scene initialization failed (%s): %s", e->data_dir.c_str(), e->scene->last_error().c_str());
        destroy_engine(env);
        return JNI_FALSE;
    }
    e->scene->set_auto_save_path(dc4::auto_save_target(e->save_dir,e->scene->save_format_version()).string());
    if (scripted_dcpc) {
        e->scene->load_dcpc_given_name(e->save_dir);
        e->scene->load_dcpc_system_voice(e->save_dir);
        if (dc4::is_dc1_game(e->data_dir) && !e->scene->load_dcpc_gallery_progress(e->save_dir, &err))
            LOGE("D.C.P.C. gallery: %s", err.c_str());
    }
    if (dc4::is_dc3_version(e->scene->save_format_version())) {
        const auto parent = std::filesystem::path(e->data_dir).parent_path().string();
        for (const auto& directory : {parent, e->data_dir, e->save_dir}) {
            for (const auto& suffix : {"/savedata/system.dat", "/Savegame/system.dat", "/system.dat"}) {
                const auto path = dc4::resolve_asset(directory + suffix);
                if (std::filesystem::is_regular_file(path) && !e->scene->load_dalsegno_system(path, &err))
                    LOGE("D.C. III system: %s", err.c_str());
            }
        }
        for (const auto& directory : {e->data_dir, e->save_dir}) {
            const auto path = directory + "/system-profile.dat";
            if (std::filesystem::is_regular_file(path) && !e->scene->load_dalsegno_profile(path, &err))
                LOGE("D.C. III profile: %s", err.c_str());
        }
        e->scene->recover_dalsegno_progress(e->read_lines, e->save_dir);
        if (dc4::is_dc3wy_version(e->scene->save_format_version()) ||
            dc4::is_dc3dd_version(e->scene->save_format_version())) {
            const auto dc3_confirm_index = [](dc4ui::ConfirmKind kind) -> int {
                switch (kind) {
                case dc4ui::ConfirmKind::Quit: return 0;
                case dc4ui::ConfirmKind::Title: return 3;
                case dc4ui::ConfirmKind::Load:
                case dc4ui::ConfirmKind::QuickLoad: return 4;
                case dc4ui::ConfirmKind::Save:
                case dc4ui::ConfirmKind::Overwrite:
                case dc4ui::ConfirmKind::QuickSave: return 5;
                case dc4ui::ConfirmKind::ResetSettings: return 7;
                case dc4ui::ConfirmKind::SceneJump: return 8;
                case dc4ui::ConfirmKind::ReplayExit: return 9;
                default: return -1;
                }
            };
            auto bind_dc3_confirm = [e, dc3_confirm_index](dc4ui::ConfirmDialog& dialog) {
                dialog.set_preferences(
                    [e, dc3_confirm_index](dc4ui::ConfirmKind kind) -> int {
                        const int idx = dc3_confirm_index(kind);
                        if (idx < 0 || !e->scene) return -1;
                        return e->scene->variable(93, idx) != 0 ? 1 : 0;
                    },
                    [e, dc3_confirm_index](dc4ui::ConfirmKind kind) {
                        const int idx = dc3_confirm_index(kind);
                        if (idx < 0 || !e->scene) return;
                        e->scene->set_variable(93, idx, 1);
                        if (idx == 5) e->scene->set_variable(93, 16, 1);
                        save_profile(e);
                    });
            };
            bind_dc3_confirm(e->confirm);
            bind_dc3_confirm(e->save_screen.confirm_dialog());
        }
    }
    if (dc4::is_dalsegno_version(e->scene->save_format_version())) {
        if (ds_version == dc4::kDalSegnoAllAgeMesVersion) {
            if (!e->save_dir.empty()) {
                const auto path = dc4::resolve_original_asset(e->save_dir, "system.dat");
                if (!path.empty() && !e->scene->load_dalsegno_system(path, &err))
                    LOGE("Dal Segno All Age system: %s", err.c_str());
            }
        } else if (ds_version == dc4::kDalSegnoMesVersion) {
            const auto parent=std::filesystem::path(e->data_dir).parent_path().string();
            for (const auto& directory:{parent,e->data_dir,e->save_dir}) {
                for (const auto& suffix:{"/savedata/system.dat","/system.dat"}) {
                    const auto path=dc4::resolve_asset(directory+suffix);
                    if (std::filesystem::is_regular_file(path) && !e->scene->load_dalsegno_system(path,&err)) LOGE("Dal Segno system: %s",err.c_str());
                }
            }
        }
        for (const auto& directory:{e->data_dir,e->save_dir}) {
            if (directory == e->data_dir && ds_version == dc4::kDalSegnoAllAgeMesVersion) continue;
            const auto path=directory+"/system-profile.dat";
            if (std::filesystem::is_regular_file(path) && !e->scene->load_dalsegno_profile(path,&err)) LOGE("Dal Segno profile: %s",err.c_str());
        }
        e->scene->recover_dalsegno_progress(e->read_lines, e->save_dir);
        if (dc4::is_dalsegno_if_version(e->scene->save_format_version())) {
            const auto dsif_confirm_index = [](dc4ui::ConfirmKind kind) -> int {
                switch (kind) {
                case dc4ui::ConfirmKind::Quit: return 0;
                case dc4ui::ConfirmKind::Title: return 3;
                case dc4ui::ConfirmKind::Load:
                case dc4ui::ConfirmKind::QuickLoad: return 4;
                case dc4ui::ConfirmKind::Save:
                case dc4ui::ConfirmKind::Overwrite:
                case dc4ui::ConfirmKind::QuickSave: return 5;
                case dc4ui::ConfirmKind::ResetSettings: return 7;
                case dc4ui::ConfirmKind::ReplayExit: return 8;
                default: return -1;
                }
            };
            auto bind_dsif_confirm = [e, dsif_confirm_index](dc4ui::ConfirmDialog& dialog) {
                dialog.set_preferences(
                    [e, dsif_confirm_index](dc4ui::ConfirmKind kind) -> int {
                        const int idx = dsif_confirm_index(kind);
                        if (idx < 0 || !e->scene) return -1;
                        return e->scene->variable(93, idx) != 0 ? 1 : 0;
                    },
                    [e, dsif_confirm_index](dc4ui::ConfirmKind kind) {
                        const int idx = dsif_confirm_index(kind);
                        if (idx < 0 || !e->scene) return;
                        e->scene->set_variable(93, idx, 1);
                        if (idx == 5) e->scene->set_variable(93, 16, 1);
                        save_profile(e);
                    });
            };
            bind_dsif_confirm(e->confirm);
            bind_dsif_confirm(e->save_screen.confirm_dialog());
        }
    }
    if (menu_ok) {
        apply_config(e);
        const auto startup = e->menu.startup_movie();
        if (!startup.empty()) {
            e->startup_movie = true;
            e->menu_open = e->in_game = false;
            if (!play_movie_resource(e, startup, false, &err)) {
                LOGE("startup movie: %s", err.c_str());
                finish_movie_playback(e);
            }
            LOGI("startup opening ready");
        } else {
            open_menu(e, dc4ui::SystemMenuPage::Title);
            play_menu_music(e, e->menu.title_music(), true);
            LOGI("title ready");
        }
    } else {
        if (!dc4::is_dc3pp_version(e->scene->save_format_version())) {
            e->audio.set_master_volume(100);
            e->audio.set_user_volume(dc4::AudioGroup::Bgm, 80);
            e->audio.set_user_volume(dc4::AudioGroup::Se, 80);
            e->audio.set_user_volume(dc4::AudioGroup::Voice, 100);
            for (int i = 0; i < 51; ++i) e->scene->set_character_volume(i, 100, false);
        }
        e->menu_open = false;
        e->in_game = true;
        if (opening_script == "main.mes") {
            const uint32_t init_ver = e->scene->save_format_version();
            if (dc4::is_dalsegno_if_version(init_ver) ||
                dc4::is_dc3wy_version(init_ver) ||
                dc4::is_dc3dd_version(init_ver)) {
                if (e->scene->has_label("anime_set")) {
                    e->scene->jump_to_label("anime_set");
                    dc4::diag_trail_log("dc4Init jump anime_set ver=0x%X vfx=%d",
                                        init_ver, g_config.visual_effect_level);
                }
            } else if (!dc4::is_dalsegno_version(init_ver)) {
                if (e->scene->has_label("start_main")) {
                    e->scene->jump_to_label("start_main");
                } else if (e->scene->has_label("main")) {
                    e->scene->jump_to_label("main");
                }
            }
        }
        const uint32_t ver = e->scene->save_format_version();
        if (opening_script == "main.mes" && (dc4::is_dc3wy_version(ver) || dc4::is_dc3dd_version(ver))) {
            e->startup_movie = true;
            e->menu_open = e->in_game = false;
            if (!play_movie_resource(e, "GOP.mpg", false, &err)) {
                LOGE("dc3 startup movie: %s", err.c_str());
                finish_movie_playback(e);
            }
            LOGI("dc3 startup opening ready (ver=0x%X)", ver);
        } else {
            sync_quick_save_availability(e);
            advance_scene(e);
            dc4::diag_trail_log("dc4Init ready script=%s ds_ver=0x%X wait=%d movie=%d overlay=%s",
                                opening_script.c_str(), e->scene->save_format_version(),
                                int(e->scene->waiting_for_time()), int(!e->scene->pending_movie().empty()),
                                g_config.overlay.c_str());
            LOGI("in-game flow ready (%s)", opening_script.c_str());
        }
    }
    return JNI_TRUE;
}

JNIEXPORT void JNICALL
Java_org_dc4engine_Dc4Activity_dc4Quit(JNIEnv* env, jobject) {
    destroy_engine(env);
}

static bool resume_dalsegno_config(Engine* e) {
    if (!e || !e->scene || !e->scene->resume_dalsegno_config()) return false;
    save_profile(e);
    sync_quick_save_availability(e);
    begin_line(e); e->tick = Clock::now();
    return true;
}
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Dc4Activity_dc4OpenMenu(JNIEnv* env,jobject,jstring name) {
    Engine* e = g_engine;
    if (!e) return env->NewStringUTF("Engine is not running");
    if (e->presentation.active()) return env->NewStringUTF("");
    const auto page = jstr_to_std(env,name);
    if (e->scene && e->scene->dc3pp_gallery_active() && page == "back") {
        e->pointer_down = false;
        e->scene->set_pointer(-1, -1, false);
        if (e->scene->jump_to_label("page_chk")) {
            advance_scene(e);
            e->tick = Clock::now();
        }
        return env->NewStringUTF(e->scene->last_error().c_str());
    }
    if (e->scene && e->scene->dalsegno_gallery_active() && page == "back") {
        e->scene->close_dalsegno_gallery();
        return env->NewStringUTF("");
    }
    if (e->scene && e->scene->dcpc_gallery_active() && page == "back") {
        e->pointer_down = false;
        e->scene->set_pointer(-1, -1, false);
        if (e->scene->handle_dc2pc_back()) {
            advance_scene(e);
            e->tick = Clock::now();
        }
        return env->NewStringUTF(e->scene->last_error().c_str());
    }
    if (e->scene && e->scene->dalsegno_replay_active() && page == "title") {
        if (dc4::is_dc3_version(e->scene->save_format_version()))
            e->scene->handle_dacapo_action(":dsreplayexit");
        return env->NewStringUTF("");
    }
    if (e->scene && dc4::is_dc1_version(e->scene->save_format_version()) && page == "config") {
        if (!e->scene->open_dcpc_config()) return env->NewStringUTF(e->scene->last_error().c_str());
        advance_scene(e);
        e->tick = Clock::now();
        return env->NewStringUTF(e->scene->last_error().c_str());
    }
    if (e->scene && (dc4::is_dalsegno_version(e->scene->save_format_version()) ||
                     dc4::is_dc3_version(e->scene->save_format_version())) && page == "config") {
        if (!e->scene->open_dalsegno_config()) return env->NewStringUTF(e->scene->last_error().c_str());
        begin_line(e);
        return env->NewStringUTF("");
    }
    if (page == "back" && e->confirm.active()) {
        answer_confirm(e, false);
        return env->NewStringUTF("");
    }
    if (page == "back" && e->in_game && !e->menu_open && e->scene && e->scene->minigame_active()) {
        e->scene->minigame_key(dc4scene::Dc2dmMinigame::Key::Cancel);
        return env->NewStringUTF("");
    }
    if (page == "quit-voice") {
        e->quitting = e->menu.is_dc2dm() && play_system_voice(e,20);
        return env->NewStringUTF(e->quitting ? "quit-wait" : "quit");
    }
    if (page == "quit-poll")
        return env->NewStringUTF(e->menu.is_dc2dm() && e->audio.channel_playing(8) ? "quit-wait" : "quit");
    if (page == "title") {
        return_to_title(e);
        return env->NewStringUTF("");
    }
    if (!e->menu.loaded()) return env->NewStringUTF("");
    if (page == "resume") {
        if (e->menu_return) { open_menu(e,e->return_page); e->menu_return = false; }
        e->tick = Clock::now(); return env->NewStringUTF("");
    }
    if (page == "back") {
        const auto before = e->menu.page();
        const auto result = menu_action(e,e->menu.back());
        if (e->menu_open) menu_page_changed(e,before);
        return env->NewStringUTF(result.c_str());
    }
    using P = dc4ui::SystemMenuPage;
    if (e->movie.active()) { e->movie_suspended = true; e->movie.set_paused(true); }
    open_menu(e,page == "gallery" ? P::Gallery : page == "music" ? P::Music :
        page == "scenes" ? P::Scenes : page == "extras" ? P::Extras : P::Config);
    return env->NewStringUTF("");
}

JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Dc4Activity_dc4MenuActive(JNIEnv*,jobject) {
    return g_engine && (g_engine->presentation.active() || g_engine->menu_open || g_engine->movie.active() || g_engine->movie_playing_in_java);
}

JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Dc4Activity_dc4MenuFrame(JNIEnv* env,jobject,jobject bitmap) {
    Engine* e = g_engine;
    if (!e || e->paused) return JNI_FALSE;
    tick_engine(e);
    std::vector<uint8_t> frame;
    if (e->presentation.draw(&frame)) return blit_rgba(env,bitmap,frame);
    e->save_frame_visible = false;
    // Java obtains the movie bitmap separately at its original dimensions.
    if (e->movie.active() && !e->movie_suspended) return JNI_TRUE;
    else if (e->menu_open) e->menu.draw(e->menu_x,e->menu_y,e->menu_down,e->font,&frame);
    else { e->scene->draw(reveal_count(e)); frame = e->scene->frame(); }
    return blit_rgba(env,bitmap,frame);
}

JNIEXPORT jstring JNICALL
Java_org_dc4engine_Dc4Activity_dc4MenuTouch(JNIEnv* env,jobject,jint action,jint x,jint y) {
    Engine* e = g_engine;
    if (!e || e->paused || e->presentation.active()) return env->NewStringUTF("");
    e->menu_x = x; e->menu_y = y;
    if (e->movie.active() && !e->movie_suspended) {
        if (action == 0) e->menu_down = true;
        else if (action == 3) e->menu_down = false;
        else if (action == 1 && e->menu_down) {
            e->menu_down = false;
            // Prevent accidental instant skip from the touch-up of the previous dialog/button.
            // Require at least 1.0 second of playback before allowing touch-to-skip.
            if (e->movie.time() >= 1.0) {
                finish_movie_playback(e, true);
            }
        }
        return env->NewStringUTF("");
    }
    std::string result;
    const auto before = e->menu.page();
    if (action == 0) {e->menu_down = true; e->menu.pointer_down(x,y);}
    else if (action == 2 && e->menu_down) result = menu_action(e,e->menu.pointer_move(x,y));
    else if (action == 1) {e->menu_down = false; e->menu_x = e->menu_y = -1; result = menu_action(e,e->menu.pointer_up(x,y));}
    else if (action == 3) {e->menu_down = false; e->menu_x = e->menu_y = -1; e->menu.cancel_pointer();}
    if (e->menu_open) menu_page_changed(e,before);
    if (e->movie_suspended && (!e->menu_open || e->menu.page() != dc4ui::SystemMenuPage::Config)) {
        e->movie_suspended = false; e->movie.set_paused(false); e->movie_frame_serial = UINT64_MAX; e->tick = Clock::now();
    }
    return env->NewStringUTF(result.c_str());
}

JNIEXPORT jstring JNICALL
Java_org_dc4engine_Dc4Activity_dc4RequestConfirm(JNIEnv* env,jobject,jstring requested) {
    Engine* e=g_engine;if(!e||e->paused||e->presentation.active())return env->NewStringUTF("");
    const auto action=jstr_to_std(env,requested);
    if (action == "title" && e->scene->dalsegno_replay_active()) {
        if (dc4::is_dc3_version(e->scene->save_format_version()))
            e->scene->handle_dacapo_action(":dsreplayexit");
        return env->NewStringUTF("");
    }
    if ((action=="quick-save" || action=="quick-load") && !e->scene->save_load_allowed())
        return env->NewStringUTF("");
    dc4ui::ConfirmKind kind;
    if(action=="quick-save"){
        if(!e->in_game)return env->NewStringUTF("Start a game before saving");
        kind=dc4ui::ConfirmKind::QuickSave;
    }else if(action=="quick-load"){
        if(!std::filesystem::is_regular_file(dc4::resolve_save(e->save_dir,e->scene->save_format_version(),0)))return env->NewStringUTF("No quick save");
        kind=dc4ui::ConfirmKind::QuickLoad;
    }else if(action=="title"){
        if(e->scene->save_format_version()==0x9D72 && e->scene->variable(9,7)!=0)
            return env->NewStringUTF(request_confirm(e,dc4ui::ConfirmKind::ReplayExit,[e]{
                e->audio.stop_group(dc4::AudioGroup::Bgm, 350);
                begin_dc2pc_boundary(e, 0, true, [e] {
                    finish_scenario_menu(e, dc4ui::SystemMenuPage::Scenes);
                }, true);
                return std::string(":close");
            }).c_str());
        kind=dc4ui::ConfirmKind::Title;
    }
    else if(action=="quit")kind=dc4ui::ConfirmKind::Quit;
    else return env->NewStringUTF("");
    return env->NewStringUTF(request_confirm(e,kind,[action]{return action+"-confirmed";}).c_str());
}

JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Dc4Activity_dc4ConfirmActive(JNIEnv*,jobject) {
    return g_engine&&g_engine->confirm.active();
}

JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Dc4Activity_dc4CancelConfirmation(JNIEnv*,jobject) {
    Engine* e=g_engine;if(!e)return JNI_FALSE;
    if(e->confirm.active()){answer_confirm(e,false);return JNI_TRUE;}
    if(e->menu.confirming()){e->menu.answer_confirmation(false);return JNI_TRUE;}
    if(e->save_screen.confirming() || e->save_screen.choosing_icon()){e->save_screen.cancel_confirm();return JNI_TRUE;}
    return JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_org_dc4engine_Dc4Activity_dc4ConfirmFrame(JNIEnv* env,jobject,jobject bitmap) {
    Engine* e=g_engine;if(!e||!e->confirm.active())return;
    if(e->confirm_background.empty()){
        AndroidBitmapInfo info{};void* pixels=nullptr;
        if(AndroidBitmap_getInfo(env,bitmap,&info)!=ANDROID_BITMAP_RESULT_SUCCESS||info.width!=1280||info.height!=720||
           info.format!=ANDROID_BITMAP_FORMAT_RGBA_8888||info.stride<1280*4||
           AndroidBitmap_lockPixels(env,bitmap,&pixels)!=ANDROID_BITMAP_RESULT_SUCCESS)return;
        e->confirm_background.resize(1280*720*4);
        for(int y=0;y<720;++y)std::memcpy(e->confirm_background.data()+size_t(y)*1280*4,
            static_cast<const uint8_t*>(pixels)+size_t(y)*info.stride,1280*4);
        AndroidBitmap_unlockPixels(env,bitmap);
    }
    auto frame=e->confirm_background;
    e->confirm.draw(e->confirm_x,e->confirm_y,e->confirm_down,e->font,&frame);blit_rgba(env,bitmap,frame);
}

JNIEXPORT jstring JNICALL
Java_org_dc4engine_Dc4Activity_dc4ConfirmTouch(JNIEnv* env,jobject,jint action,jint x,jint y) {
    Engine* e=g_engine;if(!e||e->paused||!e->confirm.active())return env->NewStringUTF("");
    e->confirm_x=x;e->confirm_y=y;
    if(action==0){e->confirm_down=true;e->confirm.pointer_down(x,y);}
    else if(action==3){e->confirm_down=false;e->confirm_x=e->confirm_y=-1;e->confirm.cancel_pointer();}
    else if(action==1){
        e->confirm_down=false;e->confirm_x=e->confirm_y=-1;auto result=e->confirm.pointer_up(x,y);
        if(result!=dc4ui::ConfirmResult::None)return env->NewStringUTF(answer_confirm(e,result==dc4ui::ConfirmResult::Yes).c_str());
    }
    return env->NewStringUTF("");
}

JNIEXPORT jstring JNICALL
Java_org_dc4engine_Dc4Activity_dc4PlaybackSettings(JNIEnv* env,jobject) {
    Engine* e = g_engine;
    if (!e) return env->NewStringUTF("");
    const auto c = e->menu.config();
    const bool ds = dc4::is_dalsegno_version(e->scene->save_format_version()) ||
                    dc4::is_dc3_version(e->scene->save_format_version());
    const auto playback = ds ? e->scene->dalsegno_playback() : dc4scene::DalSegnoPlayback{
        0, (21-std::clamp(c.auto_wait,0,20))*100 + int(e->text_length)*(12-std::clamp(c.auto_speed,0,11))*8,
        c.wait_for_voice, c.stop_auto_at_choice, c.stop_skip_at_choice, c.skip_unread};
    const std::string result = std::to_string(playback.auto_delay_ms) + ";" +
        (playback.wait_for_voice ? "1" : "0") + ";" + (playback.stop_auto_at_choice ? "1" : "0") + ";" +
        (playback.stop_skip_at_choice ? "1" : "0") + ";" +
        (can_skip_dialogue(e, playback.skip_unread) ? "1" : "0") + ";" +
        ((!ds && c.skip_fast) ? "1" : "0");
    return env->NewStringUTF(result.c_str());
}

// Tap dialogue once to finish revealing it, then again to advance.
JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Dc4Activity_dc4Advance(JNIEnv*, jobject) {
    Engine* e = g_engine;
    if (!e || !e->scene || e->paused || e->menu_open || e->presentation.active()) return JNI_FALSE;
    if (e->scene->dalsegno_confirmation_active() || e->scene->dalsegno_gallery_active()) return JNI_TRUE;
    if (e->scene->dcpc_gallery_active()) {
        e->scene->finish_script_wait();
        return advance_scene(e);
    }
    if (e->scene->sidebar_visible()) { e->scene->set_sidebar_visible(false); return JNI_TRUE; }
    if (e->scene->reviewing_dialogue()) { e->scene->return_to_dialogue(); return JNI_TRUE; }
    if (e->movie.active()) {
        return finish_movie_playback(e, true);
    }
    if (e->scene->waiting_for_time()) {
        if (e->scene->effect_pck_active()) {
            return JNI_TRUE;
        }
        e->scene->finish_script_wait(); return advance_scene(e);
    }
    if (!e->scene->message_visible()) {
        e->scene->set_message_visible(true);
        return JNI_TRUE;
    }
    if (e->scene->waiting_for_choice()) return JNI_TRUE;
    if (reveal_count(e) >= 0) { e->fully_revealed = true; return JNI_TRUE; }
    if (e->menu.config().stop_voice_on_advance) e->audio.stop_group(dc4::AudioGroup::Voice);
    return advance_scene(e) ? JNI_TRUE : JNI_FALSE;
}

static void clear_pressed(Engine* e) {
    e->pressed_action.clear();
    e->pressed_widget = false;
    e->pressed_choice = -1;
}

static bool is_scripted_title_load(const Engine* e, const std::string& tag) {
    const auto version = e->scene->save_format_version();
    if ((dc4::is_dalsegno_version(version) || dc4::is_dc3wy_version(version) || dc4::is_dc3dd_version(version)) &&
        tag == "gomenu02") return true;
    const auto script = dc4::save_lower(e->scene->script_name());
    if (dc4::is_dc1_version(version) && tag == "load" &&
        (script == "main.mes" || script == "sinariomenu.mes")) return true;
    return (dc4::is_dalsegno_version(version) || dc4::is_dc3_version(version)) &&
        tag == "load" && script == "main.mes";
}

static bool is_java_shell_action(const std::string& tag) {
    static const char* const kActions[] = {
        ":auto", ":rapid", ":skip", ":backlog", ":qs", ":ql", ":ds", ":dl",
        ":option", ":aaconfig", ":aatitle", ":aaload", ":aasave", ":aaqload",
        ":aaqsave", ":aaskip", ":qsave", ":full", ":menu", ":sidebarclose",
        ":sidebarwin", ":up", ":down", ":aalog", ":aawin_size", ":namegiven",
        ":namefamily", ":nameedit"
    };
    for (const char* action : kActions) {
        if (tag == action) return true;
    }
    return false;
}

static bool dcpc_title_active(const Engine* e) {
    if (!e || !e->scene || e->paused || !dc4::is_dc1_version(e->scene->save_format_version())) return false;
    const auto script = dc4::save_lower(e->scene->script_name());
    return script == "main.mes" || script == "sinariomenu.mes";
}

static std::string dispatch_touch_tag(Engine* e, const std::string& tag, bool* return_immediate) {
    if (tag == ":disabled") return {};
    if (is_scripted_title_load(e, tag)) return ":dl";
    if ((dc4::is_dc3wy_version(e->scene->save_format_version()) ||
         dc4::is_dc3dd_version(e->scene->save_format_version())) &&
        tag == "gomenu01" && e->in_game && e->scene->save_load_allowed()) {
        return ":ds";
    }
    if (dcpc_title_active(e)) {
        if (tag == "config" || tag == "option") return ":aaconfig";
        if (tag == "name") {
            e->scene->set_pointer(-1, -1, false);
            return ":dcpcname";
        }
        if (tag == "exit" || tag == "endgame") {
            return request_confirm(e, dc4ui::ConfirmKind::Quit, [] { return std::string("quit"); });
        }
    }
    if (e->scene->handle_dacapo_action(tag) || e->scene->handle_dalsegno_action(tag)) {
        if (e->pressed_action != ":dsreplayno" && tag != ":dsconfirmdontask") begin_line(e);
        e->tick = Clock::now();
        return {};
    }
    if (tag == ":voice" || tag == ":torisetu" || tag == ":t") {
        return e->scene->replay_voice() ? ":voice" : "No voice on this line";
    }
    if (tag == ":sidebar") {
        e->scene->set_sidebar_visible(!e->scene->sidebar_visible());
        return {};
    }
    if (tag == ":n") {
        e->scene->toggle_taskbar();
        return {};
    }
    if (tag == ":off" || tag == ":close" || tag == ":clear" || tag == ":change") {
        e->scene->set_message_visible(!e->scene->message_visible());
        return {};
    }
    if (is_java_shell_action(tag)) {
        *return_immediate = true;
        return tag;
    }
    if (tag.empty() || tag[0] == ':') return "Not available on Android: " + tag;
    if ((tag == "end" || tag == "quit") &&
        !dc4::is_dalsegno_version(e->scene->save_format_version()) &&
        !dc4::is_dc3_version(e->scene->save_format_version())) {
        *return_immediate = true;
        return "quit";
    }
    if (tag == e->scene->dalsegno_back_action() && resume_dalsegno_config(e)) return {};
    if (e->scene->has_label(tag)) {
        const std::string target = tag;
        return (e->scene->jump_to_label(target) && !advance_scene(e)) ? stopped_message(e) : std::string{};
    }
    const std::string path = e->data_dir + "/MES/" + tag + ".mes";
    if (e->scene->load_script(path)) advance_scene(e);
    return {};
}

static std::string save_pause_checkpoint(Engine* e, const std::string& path) {
    if (path.empty()) return {};
    if (!e->dc2ty_title_exit_pending && !e->scene->save_load_allowed()) return {};
    if (!e->in_game || e->dc2ty_title_exit_pending || e->scene->scene_ended()) {
        std::error_code ec;
        std::filesystem::remove(path, ec);
        return {};
    }
    if (e->scene->save_state(path)) return {};
    std::error_code ec;
    std::filesystem::remove(path, ec);
    return "Cannot keep paused session: " + e->scene->last_error();
}

// Android MotionEvent action values: DOWN=0, UP=1, MOVE=2, CANCEL=3.
// Coordinates have already been inverse-mapped from the letterboxed viewport.
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Dc4Activity_dc4Touch(JNIEnv* env, jobject thiz, jint action, jint x, jint y) {
    Engine* e = g_engine;
    if (!e || !e->scene || e->paused || e->presentation.active()) return env->NewStringUTF("");
    if (e->scene->dcpc_gallery_active()) {
        const bool inside = x >= 0 && x < dc4scene::kScreenW && y >= 0 && y < dc4scene::kScreenH;
        const bool tapped = action == 1 && e->pointer_down && inside;
        e->pointer_down = action == 0 ? inside : action == 2 && e->pointer_down;
        if (tapped && !Java_org_dc4engine_Dc4Activity_dc4Advance(env, thiz))
            return env->NewStringUTF(stopped_message(e).c_str());
        return env->NewStringUTF("");
    }
    if (e->scene->minigame_active()) {
        if (!e->in_game || e->menu_open || e->confirm.active()) return env->NewStringUTF("");
        e->pointer_down = false;
        clear_pressed(e);
        e->scene->minigame_pointer(action, x, y);
        sync_progress(e);
        return env->NewStringUTF("");
    }
    e->scene->set_pointer(x, y, action == 0 || (action == 2 && e->pointer_down));
    if (action == 0) e->pointer_down = true;
    std::string slider_action;
    if (e->scene->handle_slider_touch(action, x, y, &slider_action)) {
        if (action == 1 || action == 3) {
            e->pointer_down = false;
            e->scene->set_pointer(-1, -1, false);
        }
        if (!slider_action.empty()) {
            if (!e->scene->handle_dacapo_action(slider_action) &&
                !e->scene->handle_dalsegno_action(slider_action) &&
                e->scene->has_label(slider_action)) {
                e->scene->jump_to_label(slider_action);
                advance_scene(e);
            }
        }
        if (action == 1 && (dc4::is_dalsegno_version(e->scene->save_format_version()) ||
                            dc4::is_dc3_version(e->scene->save_format_version()))) save_profile(e);
        clear_pressed(e);
        return env->NewStringUTF("");
    }
    if (action == 0) {
        e->pointer_down = true;
        e->pressed_choice = e->scene->choice_at(x, y);
        const auto* tag = e->scene->hit_test(x, y);
        e->pressed_action = tag ? *tag : "";
        e->pressed_widget = (tag != nullptr) || over_widget(e, x, y);
        return env->NewStringUTF("");
    }
    if (action == 2) {
        if (e->scene->waiting_for_choice()) e->scene->set_pointer(x, y, e->pointer_down);
        return env->NewStringUTF("");
    }
    const bool was_down = e->pointer_down;
    e->pointer_down = false;
    if (action != 1 || !was_down) {
        if (action == 3) e->scene->set_pointer(-1, -1, false);
        clear_pressed(e);
        return env->NewStringUTF("");
    }
    std::string message;
    const bool choice_mode = e->scene->waiting_for_choice() && !e->scene->sidebar_visible();
    const int choice = (choice_mode && e->scene->message_visible()) ? e->scene->choice_at(x, y) : -1;
    if (choice_mode && !e->scene->message_visible()) {
        if (x >= 0 && x < dc4scene::kScreenW && y >= 0 && y < dc4scene::kScreenH)
            e->scene->set_message_visible(true);
    } else if (choice >= 0) {
        if ((e->pressed_choice < 0 || choice == e->pressed_choice) && e->scene->choose(size_t(choice))) {
            e->pressed_choice = -1;
            if (!advance_scene(e)) message = stopped_message(e);
        }
    } else if (!e->pressed_action.empty() || e->pressed_widget || over_widget(e, x, y)) {
        const auto* tag = e->scene->hit_test(x, y);
        if (tag && *tag == e->pressed_action) {
            e->scene->play_dcpc_button_voice(x, y);
            bool return_immediate = false;
            message = dispatch_touch_tag(e, *tag, &return_immediate);
            if (return_immediate) {
                clear_pressed(e);
                if (dc4::is_dalsegno_version(e->scene->save_format_version()) ||
                    dc4::is_dc3_version(e->scene->save_format_version())) {
                    e->scene->set_pointer(-1, -1, false);
                }
                return env->NewStringUTF(message.c_str());
            }
        }
    } else if (!choice_mode && x >= 0 && x < dc4scene::kScreenW && y >= 0 && y < dc4scene::kScreenH) {
        if (!e->scene->dalsegno_menu_active() && !Java_org_dc4engine_Dc4Activity_dc4Advance(env, thiz)) {
            message = stopped_message(e);
        }
    }
    clear_pressed(e);
    if (dc4::is_dalsegno_version(e->scene->save_format_version()) ||
        dc4::is_dc3_version(e->scene->save_format_version())) {
        e->scene->set_pointer(-1, -1, false);
        save_profile(e);
    }
    return env->NewStringUTF(message.c_str());
}

// Pause the audio device while retaining mixer and decoder state in memory.
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Dc4Activity_dc4SetPaused(JNIEnv* env, jobject, jboolean paused, jstring checkpoint) {
    Engine* e = g_engine;
    if (!e || !e->scene || e->paused == bool(paused)) return env->NewStringUTF("");
    std::string message;
    e->pointer_down = false;
    clear_pressed(e);
    e->scene->set_pointer(-1, -1, false);
    e->scene->minigame_pointer(3, -1, -1);
    e->scene->handle_slider_touch(3, -1, -1);
    e->menu.cancel_pointer(); e->menu_down = false;
    e->save_screen.cancel_pointer(); e->save_down = false;
    if (paused) { answer_confirm(e, false); e->menu.answer_confirmation(false); e->save_screen.cancel_confirm(); }
    const auto now = Clock::now();
    if (paused) e->pause_started = now;
    else e->line_start += now - e->pause_started;
    e->movie.set_paused(paused || e->movie_suspended);
    if (!e->audio.set_device_paused(paused)) message = "Audio device pause/resume failed";
    e->paused = paused; e->tick = Clock::now();
    if (paused) {
        save_profile(e);
        const std::string checkpoint_err = save_pause_checkpoint(e, jstr_to_std(env, checkpoint));
        if (!checkpoint_err.empty()) message = checkpoint_err;
    }
    if (!message.empty()) LOGE("%s", message.c_str());
    return env->NewStringUTF(message.c_str());
}

static void render_scene_frame(JNIEnv* env, jobject bitmap, bool skipping) {
    Engine* e = g_engine;
    if (!e || !e->scene || e->paused) return;
    tick_engine(e);
    std::vector<uint8_t> presentation_frame;
    if (e->presentation.draw(&presentation_frame)) {
        blit_rgba(env,bitmap,presentation_frame); return;
    }
    e->save_frame_visible = false;
    if (e->movie.active() || e->menu_open) {
        std::vector<uint8_t> frame;
        if (e->movie.active() && !e->movie_suspended) return;
        else e->menu.draw(e->menu_x,e->menu_y,e->menu_down,e->font,&frame);
        blit_rgba(env,bitmap,frame); return;
    }
    const auto render_ver = e->scene->save_format_version();
    const bool skip_unread = (dc4::is_dalsegno_version(render_ver) || dc4::is_dc3_version(render_ver))
        ? e->scene->dalsegno_playback().skip_unread : e->menu.config().skip_unread;
    if (skipping && can_skip_dialogue(e, skip_unread) &&
            e->scene->message_visible() && !e->scene->waiting_for_choice() &&
            !e->scene->sidebar_visible() && !e->scene->reviewing_dialogue()) {
        e->fully_revealed = true;
    }
    const int reveal = reveal_count(e);
    e->scene->set_wait_marker(reveal < 0 && !e->scene->waiting_for_choice() && !e->scene->scene_ended());
    const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
    const int marker_frames = e->scene->save_format_version() == 0x2163 ? 8 : 4;
    e->scene->set_wait_frame(int((now / 120) % marker_frames));
    e->scene->draw(reveal);
    blit_frame(env, bitmap);
}

JNIEXPORT void JNICALL
Java_org_dc4engine_Dc4Activity_dc4Render(JNIEnv* env, jobject, jobject bitmap) {
    render_scene_frame(env, bitmap, false);
}

JNIEXPORT jstring JNICALL
Java_org_dc4engine_Dc4Activity_dc4CurrentLine(JNIEnv* env, jobject) {
    Engine* e = g_engine;
    if (!e || !e->scene) return env->NewStringUTF("");
    // Never feed Shift-JIS bytes to NewStringUTF (which expects modified UTF-8).
    const auto text = e->scene->visible_text();
    return env->NewString(reinterpret_cast<const jchar*>(text.data()), jsize(text.size()));
}

// "line;waitingChoice;voicePlaying;animating;revealed;messageVisible;ended"
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Dc4Activity_dc4Status(JNIEnv* env, jobject) {
    Engine* e = g_engine;
    if (!e || !e->scene) return env->NewStringUTF("0;0;0;0;1;0;1");
    char buf[96];
    std::snprintf(buf, sizeof(buf), "%zu;%d;%d;%d;%d;%d;%d;%d;%d;%d",
                  e->line_serial,
                  e->scene->waiting_for_choice() ? 1 : 0,
                  e->scene->voice_playing() ? 1 : 0,
                  (e->presentation.active() || e->scene->animating() || e->scene->waiting_for_time() || e->movie.active() || e->movie_playing_in_java) ? 1 : 0,
                  (e->fully_revealed || reveal_count(e) < 0) ? 1 : 0,
                  e->scene->message_visible() ? 1 : 0,
                  e->scene->scene_ended() ? 1 : 0,
                  e->scene->reviewing_dialogue() ? 1 : 0,
                  e->scene->sidebar_visible() ? 1 : 0,
                  e->scene->quit_requested() ? 1 : 0);
    return env->NewStringUTF(buf);
}

JNIEXPORT jstring JNICALL
Java_org_dc4engine_Dc4Activity_dc4Speaker(JNIEnv* env, jobject) {
    Engine* e = g_engine;
    if (!e || !e->scene) return env->NewStringUTF("");
    const auto name = dc4scene::sjis_to_utf16(e->scene->speaker());
    return env->NewString(reinterpret_cast<const jchar*>(name.data()), jsize(name.size()));
}

JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Dc4Activity_dc4SkipAdvance(JNIEnv*, jobject) {
    Engine* e = g_engine;
    if (!e || !e->scene || e->paused || e->presentation.active()) return JNI_FALSE;
    if (e->scene->sidebar_visible() || e->scene->reviewing_dialogue()) return JNI_TRUE;
    if (e->menu_open || e->movie.active() || e->scene->dcpc_gallery_active() ||
        e->scene->dalsegno_menu_active() || e->scene->dalsegno_confirmation_active() ||
        e->scene->dalsegno_gallery_active())
        return JNI_TRUE;
    if (e->scene->waiting_for_time()) {
        if (e->scene->effect_pck_active()) return JNI_TRUE;
        e->scene->finish_script_wait();
        e->scene->finish_animations();
        if (e->scene->waiting_for_time()) return JNI_TRUE;
        return advance_scene(e) ? JNI_TRUE : JNI_FALSE;
    }
    const bool skip_unread = (dc4::is_dalsegno_version(e->scene->save_format_version()) ||
                              dc4::is_dc3_version(e->scene->save_format_version()))
        ? e->scene->dalsegno_playback().skip_unread : e->menu.config().skip_unread;
    if (!can_skip_dialogue(e, skip_unread)) return JNI_FALSE;
    if (e->scene->scene_ended()) return JNI_FALSE;
    if (!e->scene->message_visible()) {
        e->scene->set_message_visible(true);
        return JNI_TRUE;
    }
    if (e->scene->waiting_for_choice()) return JNI_TRUE;
    e->fully_revealed = true;
    e->scene->finish_animations();
    return advance_scene(e) ? JNI_TRUE : JNI_FALSE;
}

static jstring save_with_icon(JNIEnv* env, jstring path, int icon) {
    Engine* e = g_engine;
    if (!e || !e->scene || e->paused || !e->in_game) return env->NewStringUTF("Start a game before saving");
    if (e->presentation.active()) return env->NewStringUTF("Scene transition in progress");
    const auto version = e->scene->save_format_version();
    const bool native_icon = (version == 0x9969 || version == 0x5F69 || version == 0x9C69 || version == 0x3B69) && icon >= 0 && icon < 16;
    const int previous_icon = e->scene->variable(9,20);
    if (native_icon) e->scene->set_variable(9,20,icon);
    if (!e->scene->save_state(jstr_to_std(env, path), icon)) {
        if (native_icon) e->scene->set_variable(9,20,previous_icon);
        return env->NewStringUTF(("Save failed: " + e->scene->last_error()).c_str());
    }
    sync_progress(e); save_profile(e); sync_quick_save_availability(e);
    if (e->menu.is_dc2dm() || e->menu.is_dc2ty() || e->menu.is_dc2fl() || e->menu.is_dc2sc()) play_system_voice(e,22);
    return env->NewStringUTF("");
}

JNIEXPORT jstring JNICALL
Java_org_dc4engine_Dc4Activity_dc4Save(JNIEnv* env, jobject, jstring path) {
    return save_with_icon(env,path,-1);
}

JNIEXPORT jstring JNICALL
Java_org_dc4engine_Dc4Activity_dc4Load(JNIEnv* env, jobject, jstring path) {
    Engine* e = g_engine;
    if (!e || !e->scene || e->paused) return env->NewStringUTF("Engine is not running");
    const auto error = restore_save(e,jstr_to_std(env,path));
    if (error.empty()) sync_quick_save_availability(e);
    return env->NewStringUTF(error.c_str());
}

// Renders one clean frame (message window hidden) for the save thumbnail.
JNIEXPORT void JNICALL
Java_org_dc4engine_Dc4Activity_dc4RenderPreview(JNIEnv* env, jobject, jobject bitmap) {
    Engine* e = g_engine;
    if (!e || !e->scene || e->paused) return;
    const bool visible = e->scene->message_visible();
    e->scene->set_message_visible(false);
    e->scene->set_wait_marker(false);
    e->scene->draw(-1);
    e->scene->set_message_visible(visible);
    blit_frame(env, bitmap);
}

// ------------------------------------------------------ Save/Load screen

JNIEXPORT jstring JNICALL
Java_org_dc4engine_Dc4Activity_dc4SlotsOpen(JNIEnv* env, jobject, jboolean loading,
                                          jboolean latest, jboolean quick) {
    Engine* e = g_engine;
    if (!e || !e->scene || e->paused) return env->NewStringUTF("Engine is not running");
    if (e->presentation.active()) return env->NewStringUTF("Scene transition in progress");
    const bool dcws_replay_load = loading && dc4::is_dcws_version(e->scene->save_format_version()) &&
                                  e->scene->variable(9, 7) == 0;
    if (!e->scene->save_load_allowed() && !dcws_replay_load)
        return env->NewStringUTF("Save/Load unavailable during scene replay");
    std::string error;
    if ((!e->save_screen.loaded() || e->save_screen_overlay != g_config.overlay) &&
        !e->save_screen.load(e->data_dir, &error))
        LOGE("save screen artwork: %s", error.c_str());
    e->save_screen_overlay = g_config.overlay;
    e->save_screen.set_language(dc4::get_language());
    e->save_screen.set_mode(loading ? dc4ui::SaveMode::Load : dc4ui::SaveMode::Save);
    e->save_screen.set_shortcuts(latest, e->auto_slot.occupied, quick);
    e->scene->set_quick_save_available(bool(quick));
    e->save_screen.set_special_slots(e->quick_slot,e->latest_slot,e->auto_slot);
    const bool can_save = (!dc4::is_dalsegno_version(e->scene->save_format_version()) &&
                           !dc4::is_dc3_version(e->scene->save_format_version())) ||
                          !e->scene->current_line().empty() || e->scene->waiting_for_choice();
    e->save_screen.set_navigation(can_save,true,true);
    if (e->menu_open) { e->menu_return = true; e->return_page = e->menu.page(); }
    e->menu_open = false;
    e->save_screen.cancel_pointer();
    e->save_frame_visible = false;
    e->save_mx = e->save_my = -1;
    e->save_down = false;
    play_system_voice(e, loading ? 13 : 12);
    if (loading && dc4::is_dc1_version(e->scene->save_format_version()) &&
            (dc4::save_lower(e->scene->script_name()) == "main.mes" ||
             dc4::save_lower(e->scene->script_name()) == "sinariomenu.mes")) {
        std::vector<uint8_t> outgoing;
        capture_presentation(e, &outgoing);
        begin_dcpc_menu_exit(e, std::move(outgoing), dc4scene::DcpcMenuExit::TitleLoad);
    }
    // A missing sheet uses the core's functional fallback layout.
    return env->NewStringUTF(error.empty() ? "" : "Save/Load artwork unavailable; using fallback layout");
}

// Java owns emulator save paths and PNG decoding; only bounded metadata and
// thumbnail pixels cross into the shared renderer, never native game saves.
static bool copy_thumbnail_bitmap(JNIEnv* env, jobject thumbnail, dc4scene::Image* out_thumb) {
    if (!env || !thumbnail || !out_thumb) return false;
    AndroidBitmapInfo info{};
    if (AndroidBitmap_getInfo(env, thumbnail, &info) != ANDROID_BITMAP_RESULT_SUCCESS ||
        info.width == 0 || info.height == 0) return false;
    void* pixels = nullptr;
    if (AndroidBitmap_lockPixels(env, thumbnail, &pixels) != ANDROID_BITMAP_RESULT_SUCCESS) return false;

    out_thumb->w = 128;
    out_thumb->h = 72;
    out_thumb->rgba.resize(128 * 72 * 4, 255);
    uint8_t* dst = out_thumb->rgba.data();

    if (info.format == ANDROID_BITMAP_FORMAT_RGBA_8888) {
        for (int y = 0; y < 72; ++y) {
            const uint32_t sy = uint32_t(y * info.height / 72);
            const uint8_t* src_row = static_cast<const uint8_t*>(pixels) + size_t(sy) * info.stride;
            for (int x = 0; x < 128; ++x) {
                const uint32_t sx = uint32_t(x * info.width / 128);
                const uint8_t* p = src_row + sx * 4;
                uint8_t* d = dst + (y * 128 + x) * 4;
                d[0] = p[0]; d[1] = p[1]; d[2] = p[2]; d[3] = p[3];
            }
        }
    } else if (info.format == ANDROID_BITMAP_FORMAT_RGB_565) {
        for (int y = 0; y < 72; ++y) {
            const uint32_t sy = uint32_t(y * info.height / 72);
            const uint16_t* src_row = reinterpret_cast<const uint16_t*>(
                static_cast<const uint8_t*>(pixels) + size_t(sy) * info.stride);
            for (int x = 0; x < 128; ++x) {
                const uint32_t sx = uint32_t(x * info.width / 128);
                const uint16_t p = src_row[sx];
                uint8_t* d = dst + (y * 128 + x) * 4;
                d[0] = uint8_t(((p >> 11) & 0x1F) * 255 / 31);
                d[1] = uint8_t(((p >> 5) & 0x3F) * 255 / 63);
                d[2] = uint8_t((p & 0x1F) * 255 / 31);
                d[3] = 255;
            }
        }
    }

    AndroidBitmap_unlockPixels(env, thumbnail);
    return true;
}

JNIEXPORT void JNICALL
Java_org_dc4engine_Dc4Activity_dc4SlotInfo(JNIEnv* env, jobject, jint index,
                                          jboolean occupied, jstring timestamp,
                                          jstring excerpt, jobject thumbnail) {
    Engine* e = g_engine;
    if (!e || index < 0 || index >= dc4ui::SaveScreen::kSlotCount) return;
    dc4ui::SaveSlot slot;
    slot.occupied = occupied;
    slot.timestamp = jstr_to_utf16(env, timestamp, 64);
    slot.excerpt = jstr_to_utf16(env, excerpt, 256);
    if (occupied && thumbnail) {
        copy_thumbnail_bitmap(env, thumbnail, &slot.thumbnail);
    }
    e->save_screen.set_slot_occupied(index, occupied);
    e->save_slots[size_t(index)] = std::move(slot);
}

JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Dc4Activity_dc4SlotsFrame(JNIEnv* env, jobject, jobject bitmap) {
    Engine* e = g_engine;
    if (!e || !e->scene || e->paused) return JNI_FALSE;
    if (e->presentation.active()) {
        tick_engine(e);
        std::vector<uint8_t> frame;
        if (e->presentation.draw(&frame)) return blit_rgba(env, bitmap, frame) ? JNI_TRUE : JNI_FALSE;
    }
    e->tick = Clock::now();
    // LOADBACK/SAVEBACK are translucent. Start from the scene every frame;
    // reusing the already composed menu would darken it on each redraw.
    const bool message_visible = e->scene->message_visible();
    e->scene->set_message_visible(false);
    e->scene->set_wait_marker(false);
    e->scene->draw(-1);
    e->scene->set_message_visible(message_visible);
    e->save_frame = e->scene->frame();
    e->save_screen.draw(e->save_slots, e->save_mx, e->save_my, e->save_down,
                        e->font, &e->save_frame);
    e->save_frame_visible = true;
    return blit_rgba(env, bitmap, e->save_frame) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jstring JNICALL
Java_org_dc4engine_Dc4Activity_dc4SlotsTouch(JNIEnv* env, jobject, jint action, jint x, jint y) {
    Engine* e = g_engine;
    if (!e || e->paused || e->presentation.active()) return env->NewStringUTF("");
    e->save_mx = x; e->save_my = y;
    if (action == 0) {
        e->save_down = true;
        e->save_screen.pointer_down(x, y);
    } else if (action == 3) {
        e->save_down = false;
        e->save_mx = e->save_my = -1;
        e->save_screen.cancel_pointer();
    } else if (action == 1) {
        e->save_down = false;
        e->save_mx = e->save_my = -1;
        const auto selected = e->save_screen.pointer_up(x, y);
        using Action = dc4ui::SaveActionType;
        switch (selected.type) {
        case Action::Slot:
            return env->NewStringUTF(("slot:" + std::to_string(selected.index)).c_str());
        case Action::Mode:
            return env->NewStringUTF(selected.index == 1 ? "load" : "save");
        case Action::Back:
            e->save_frame_visible = false;
            play_system_voice(e, 11);
            return env->NewStringUTF("close");
        case Action::LatestLoad: return env->NewStringUTF("latest");
        case Action::AutoLoad: return env->NewStringUTF("automatic");
        case Action::QuickLoad: return env->NewStringUTF("quick");
        case Action::QuickSave: return env->NewStringUTF("quicksave");
        case Action::Config: return env->NewStringUTF("config");
        case Action::Title: return env->NewStringUTF("title");
        case Action::Quit: return env->NewStringUTF("quit");
        default: break;  // Page changes are applied by the shared controller.
        }
    }
    return env->NewStringUTF("");
}

// ------------------------------------------------------------ Log screen

static bool ensure_log_artwork(Engine* e) {
    if (!e->log_load_attempted) {
        e->log_load_attempted = true;
        if (!e->log.load(e->data_dir)) LOGE("log screen artwork unavailable");
        e->log.set_latin_mode(dc4::is_latin());
    }
    return e->log.loaded();
}

JNIEXPORT void JNICALL
Java_org_dc4engine_Dc4Activity_dc4LogSetCursorEnabled(JNIEnv*, jobject, jboolean enabled) {
    Engine* e = g_engine;
    if (!e || e->log_cursor_enabled == bool(enabled)) return;
    e->log_cursor_enabled = bool(enabled);
    e->log_mx = e->log_my = -1;
    e->log_drag_y = -1;
    e->log_drag_moved = e->log_drag_thumb = e->log_drag_preview = false;
    e->log_pressed = 0;
}

// Opens the Log screen: scroll snaps to the newest row (native behavior).
JNIEXPORT void JNICALL
Java_org_dc4engine_Dc4Activity_dc4LogOpen(JNIEnv*, jobject) {
    Engine* e = g_engine;
    if (!e || !ensure_log_artwork(e)) return;
    e->log_scroll = e->log.last_scroll(e->log_rows.size());
    if (!e->log_cursor_enabled) e->log.select_top(e->log_scroll, e->log_rows.size());
    e->log_mx = e->log_my = -1;
    e->log_drag_y = -1;
    e->log_drag_moved = e->log_drag_thumb = e->log_drag_preview = false;
    e->log_pressed = 0;
    e->tick = Clock::now();
}

// Drops all rows (used after loading a save).
JNIEXPORT void JNICALL
Java_org_dc4engine_Dc4Activity_dc4LogClear(JNIEnv*, jobject) {
    Engine* e = g_engine;
    if (!e) return;
    e->log_rows.clear();
    e->log_scroll = 0;
    if (e->in_game && !e->scene->current_line().empty()) record_log_row(e,e->dialogue_index);
}

// Renders the current scene frame with the Log screen composed over it.
JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Dc4Activity_dc4LogFrame(JNIEnv* env, jobject, jobject bitmap) {
    Engine* e = g_engine;
    if (!e || !e->scene || !ensure_log_artwork(e)) return JNI_FALSE;
    e->save_frame_visible = false;
    e->tick = Clock::now();
    const bool visible = e->scene->message_visible();
    e->scene->set_message_visible(false);
    e->scene->set_wait_marker(false);
    e->scene->draw(-1);
    e->scene->set_message_visible(visible);
    AndroidBitmapInfo info{};
    if (AndroidBitmap_getInfo(env, bitmap, &info) != ANDROID_BITMAP_RESULT_SUCCESS ||
        info.width != dc4scene::kScreenW || info.height != dc4scene::kScreenH ||
        info.format != ANDROID_BITMAP_FORMAT_RGBA_8888 || info.stride < info.width * 4) return JNI_FALSE;
    void* pixels = nullptr;
    if (AndroidBitmap_lockPixels(env, bitmap, &pixels) != ANDROID_BITMAP_RESULT_SUCCESS) return JNI_FALSE;
    const size_t row_bytes = size_t(dc4scene::kScreenW) * 4;
    std::vector<uint8_t> overlay(e->scene->frame().begin(), e->scene->frame().end());
    e->log.set_latin_mode(dc4::is_latin());
    e->log.set_font_size(g_config.font_size);
    e->log.draw(e->log_rows, e->log_scroll, e->log_thumbs, e->log_mx, e->log_my, e->font, &overlay);
    for (int row = 0; row < dc4scene::kScreenH; ++row)
        std::memcpy(static_cast<uint8_t*>(pixels) + size_t(row) * info.stride,
                    overlay.data() + size_t(row) * row_bytes, row_bytes);
    AndroidBitmap_unlockPixels(env, bitmap);
    return JNI_TRUE;
}

// Log screen input. Returns "" (nothing to do), "close", "check", "jump",
// "voice", or an error message to notify. Drag scrolling is handled here.
// Android MotionEvent action values: DOWN=0, UP=1, MOVE=2, CANCEL=3.
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Dc4Activity_dc4LogTouch(JNIEnv* env, jobject, jint action, jint x, jint y) {
    Engine* e = g_engine;
    if (!e || !ensure_log_artwork(e)) return env->NewStringUTF("");
    e->log_mx = x;
    e->log_my = y;
    const size_t count = e->log_rows.size();
    const auto control_at = [&](int px,int py) {
        if (e->log.back_hit(px,py)) return 1;
        if (e->log.checkbox_hit(px,py)) return 2;
        if (const int direction = e->log.scroll_button(px,py,e->log_scroll,count)) return 10 + direction;
        const int jump = e->log.jump_hit(px,py,e->log_scroll,count);
        if (jump >= 0) return 1000+jump;
        const int voice = e->log.voice_hit(px,py,e->log_scroll,count);
        return voice >= 0 ? 10000+voice : 0;
    };
    if (action == 0) {
        const int vh = e->log.voice_hit(x, y, e->log_scroll, count);
        const bool on_voice = vh >= 0 && size_t(vh) < count && !e->log_rows[size_t(vh)].voice.empty();
        e->log_drag_preview = e->log_thumbs && !on_voice && e->log.preview_drag_hit(x, y, count);
        if (e->log_drag_preview) e->log.select_preview_y(y, e->log_scroll, count);
        else e->log.select_at(x, y, e->log_scroll, count);
        e->log_pressed = e->log_drag_preview ? 0 : control_at(x,y);
        e->log_drag_y = y;
        e->log_drag_base = e->log_scroll;
        e->log_drag_moved = false;
        e->log_drag_thumb = !e->log_drag_preview && e->log.thumb_hit(x, y, e->log_scroll, count);
        if (e->log_drag_thumb) e->log_scroll = e->log.thumb_scroll(y, count);
        return env->NewStringUTF("");
    }
    if (action == 2) {
        if (e->log_drag_y < 0) {
            e->log.select_at(x, y, e->log_scroll, count);
            return env->NewStringUTF("");
        }
        if (e->log_drag_preview) {
            if (std::abs(y - e->log_drag_y) > 12) e->log_drag_moved = true;
            e->log.select_preview_y(y, e->log_scroll, count);
            return env->NewStringUTF("");
        }
        if (std::abs(y - e->log_drag_y) > 12) e->log_drag_moved = true;
        if (e->log_drag_thumb) {
            e->log_scroll = e->log.thumb_scroll(y, count);
        } else {
            // Swipe: drag down shows newer rows (top index decreases).
            const int delta = (y - e->log_drag_y) / e->log.row_pitch();
            e->log_scroll = std::clamp(e->log_drag_base - delta, 0, e->log.last_scroll(count));
        }
        e->log.select_at(x, y, e->log_scroll, count);
        return env->NewStringUTF("");
    }
    const bool had_press = e->log_drag_y >= 0;
    const bool was_preview_drag = e->log_drag_preview;
    if (action == 1 && had_press) {
        if (was_preview_drag) e->log.select_preview_y(y, e->log_scroll, count);
        else e->log.select_at(x, y, e->log_scroll, count);
    }
    e->log_drag_y = -1;
    e->log_drag_preview = false;
    e->log_mx = e->log_my = -1;
    if (was_preview_drag) {
        e->log_drag_thumb = false;
        e->log_pressed = 0;
        return env->NewStringUTF("");
    }
    if (action != 1 || !e->log_drag_moved) {
        e->log_drag_thumb = false;
        if (action != 1) {
            e->log_pressed = 0;
            return env->NewStringUTF("");
        }
    } else {
        e->log_drag_thumb = false;
        e->log_pressed = 0;
        return env->NewStringUTF("");
    }
    const int pressed = e->log_pressed;
    e->log_pressed = 0;
    if (!had_press || pressed == 0 || control_at(x,y) != pressed) return env->NewStringUTF("");
    if (e->log.back_hit(x, y)) return env->NewStringUTF("close");
    if (const int direction = e->log.scroll_button(x,y,e->log_scroll,count)) {
        e->log_scroll = std::clamp(e->log_scroll + direction, 0, e->log.last_scroll(count));
        return env->NewStringUTF("");
    }
    if (e->log.checkbox_hit(x, y)) {
        e->log_thumbs = !e->log_thumbs;
        return env->NewStringUTF("check");
    }
    const int jump = e->log.jump_hit(x, y, e->log_scroll, count);
    if (jump >= 0) {
        e->log.select_top(e->log_scroll, count);
        const std::string res = request_confirm(e, dc4ui::ConfirmKind::SceneJump, [e, jump] {
            const auto error = jump_to_row(e, jump);
            return error.empty() ? std::string("jump") : error;
        });
        if (e->confirm.active() && e->log_thumbs && size_t(jump) < e->log_rows.size() &&
            !e->log_rows[size_t(jump)].thumb.empty()) {
            e->confirm.set_preview(e->log_rows[size_t(jump)].thumb,
                                   dc4ui::LogRow::kThumbW, dc4ui::LogRow::kThumbH);
        }
        return env->NewStringUTF(res.c_str());
    }
    const int voice = e->log.voice_hit(x, y, e->log_scroll, count);
    if (voice >= 0) {
        if (e->scene && (e->scene->save_format_version() == 0x9D72 ||
                         dc4::is_dc3wy_version(e->scene->save_format_version()) ||
                         dc4::is_dc3dd_version(e->scene->save_format_version())) &&
            e->log_rows[size_t(voice)].voice.empty()) return env->NewStringUTF("");
        if (!play_row_voice(e, e->log_rows[size_t(voice)].voice))
            return env->NewStringUTF("No voice on this row");
        return env->NewStringUTF("voice");
    }
    return env->NewStringUTF("");
}

// Forwarding exports for Arisa32Activity
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Arisa32Activity_dc4MigrateDcpcSaves(JNIEnv* env, jclass, jstring data, jstring target, jstring internal) {
    try {
        dc4::migrate_dcpc_saves(std::filesystem::u8path(jstr_to_std(env, data)),
                               std::filesystem::u8path(jstr_to_std(env, target)),
                               std::filesystem::u8path(jstr_to_std(env, internal)));
        return env->NewStringUTF("");
    } catch (const std::exception& error) {
        LOGE("D.C.P.C. save migration: %s", error.what());
        return env->NewStringUTF("Cannot migrate old saves.");
    }
}

JNIEXPORT void JNICALL
Java_org_dc4engine_Arisa32Activity_dc4SetDiagLogPath(JNIEnv* env, jclass, jstring path) {
    dc4::diag_trail_set_path(jstr_to_std(env, path));
}

JNIEXPORT void JNICALL
Java_org_dc4engine_Arisa32Activity_dc4Configure(JNIEnv* env, jobject thiz, jstring saves, jstring overlay, jstring encoding, jstring font, jstring language) {
    Java_org_dc4engine_Dc4Activity_dc4Configure(env, thiz, saves, overlay, encoding, font, language);
}
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Arisa32Activity_dc4ValidateSaveFile(JNIEnv* env, jobject thiz, jstring base, jstring overlay, jstring encoding, jstring path) {
    return Java_org_dc4engine_Dc4Activity_dc4ValidateSaveFile(env, thiz, base, overlay, encoding, path);
}
JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Arisa32Activity_dc4Init(JNIEnv* env, jobject thiz, jstring data_dir) {
    return Java_org_dc4engine_Dc4Activity_dc4Init(env, thiz, data_dir);
}
JNIEXPORT void JNICALL
Java_org_dc4engine_Arisa32Activity_dc4Quit(JNIEnv* env, jobject thiz) {
    Java_org_dc4engine_Dc4Activity_dc4Quit(env, thiz);
}
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Arisa32Activity_dc4OpenMenu(JNIEnv* env, jobject thiz, jstring name) {
    return Java_org_dc4engine_Dc4Activity_dc4OpenMenu(env, thiz, name);
}
JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Arisa32Activity_dc4ReplayFailed(JNIEnv*, jobject) {
    return g_engine && g_engine->audio.take_replay_failure();
}

JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Arisa32Activity_dc4MenuActive(JNIEnv* env, jobject thiz) {
    return Java_org_dc4engine_Dc4Activity_dc4MenuActive(env, thiz);
}
JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Arisa32Activity_dc4GalleryPreviewActive(JNIEnv*, jobject) {
    Engine* e = g_engine;
    return e && !e->paused && !e->presentation.active() &&
        ((e->scene && (e->scene->dalsegno_gallery_active() ||
                       e->scene->dcpc_gallery_active() ||
                       e->scene->dc3pp_gallery_active())) ||
            (e->menu_open && !e->menu.confirming() && e->menu.gallery_preview_active()));
}
JNIEXPORT jlong JNICALL
Java_org_dc4engine_Arisa32Activity_dc4DalSegnoGalleryFrameInfo(JNIEnv* env, jobject thiz) {
    Engine* e = g_engine;
    if (!Java_org_dc4engine_Arisa32Activity_dc4GalleryPreviewActive(env, thiz) ||
        !e->scene || !e->scene->dalsegno_gallery_active()) return 0;
    tick_engine(e);
    if (e->scene->dalsegno_gallery_wiping()) return 0;
    const auto& image = e->scene->dalsegno_gallery_image();
    if (!image.valid() || image.w < 1 || image.h < 1 || image.w > 8192 || image.h > 8192) return 0;
    return jlong(uint64_t(e->scene->dalsegno_gallery_revision()) << 32 |
                 uint64_t(image.w) << 16 | uint64_t(image.h));
}
JNIEXPORT jlong JNICALL
Java_org_dc4engine_Arisa32Activity_dc4NativeGalleryFrameInfo(JNIEnv* env, jobject thiz) {
    Engine* e = g_engine;
    if (!Java_org_dc4engine_Arisa32Activity_dc4GalleryPreviewActive(env, thiz) || !e->scene) return 0;
    if (e->scene->dalsegno_gallery_active())
        return Java_org_dc4engine_Arisa32Activity_dc4DalSegnoGalleryFrameInfo(env, thiz);
    if (!e->scene->dcpc_gallery_active()) return 0;
    tick_engine(e);
    const auto* image = e->scene->dcpc_gallery_image();
    if (!image) return 0;
    return jlong(uint64_t(e->scene->dcpc_gallery_revision()) << 32 |
                 uint64_t(image->w) << 16 | uint64_t(image->h));
}

JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Arisa32Activity_dc4GalleryFrame(JNIEnv* env, jobject thiz, jobject bitmap) {
    if (!Java_org_dc4engine_Arisa32Activity_dc4GalleryPreviewActive(env, thiz)) return JNI_FALSE;
    AndroidBitmapInfo info{};
    if (AndroidBitmap_getInfo(env, bitmap, &info) != ANDROID_BITMAP_RESULT_SUCCESS ||
        info.format != ANDROID_BITMAP_FORMAT_RGBA_8888) return JNI_FALSE;
    Engine* e = g_engine;
    if (e->scene && e->scene->dc3pp_gallery_active()) return JNI_FALSE;
    if (e->scene && e->scene->dcpc_gallery_active()) {
        e->save_frame_visible = false;
        if (info.width == dc4scene::kDcpcViewportW && info.height == dc4scene::kScreenH) {
            e->scene->draw(-1);
            return blit_rgba(env, bitmap, e->scene->frame(), dc4scene::kDcpcViewportW,
                            dc4scene::kScreenH, dc4scene::kScreenW);
        }
        const auto* image = e->scene->dcpc_gallery_image();
        return image && blit_rgba(env, bitmap, image->rgba, image->w, image->h);
    }
    tick_engine(e);
    if (e->scene && e->scene->dalsegno_gallery_active()) {
        if (e->scene->dalsegno_gallery_wiping()) return JNI_FALSE;
        const auto& frame = e->scene->dalsegno_gallery_frame(info.width, info.height);
        e->save_frame_visible = false;
        return blit_rgba(env, bitmap, frame, info.width, info.height);
    }
    std::vector<uint8_t> frame;
    if (!e->menu.draw_gallery(info.width, info.height, &frame)) return JNI_FALSE;
    e->save_frame_visible = false;
    return blit_rgba(env, bitmap, frame, info.width, info.height);
}
JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Arisa32Activity_dc4MenuFrame(JNIEnv* env, jobject thiz, jobject bitmap) {
    return Java_org_dc4engine_Dc4Activity_dc4MenuFrame(env, thiz, bitmap);
}
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Arisa32Activity_dc4MenuTouch(JNIEnv* env, jobject thiz, jint action, jint x, jint y) {
    return Java_org_dc4engine_Dc4Activity_dc4MenuTouch(env, thiz, action, x, y);
}
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Arisa32Activity_dc4RequestConfirm(JNIEnv* env, jobject thiz, jstring requested) {
    return Java_org_dc4engine_Dc4Activity_dc4RequestConfirm(env, thiz, requested);
}
JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Arisa32Activity_dc4ConfirmActive(JNIEnv* env, jobject thiz) {
    return Java_org_dc4engine_Dc4Activity_dc4ConfirmActive(env, thiz);
}
JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Arisa32Activity_dc4CancelConfirmation(JNIEnv* env, jobject thiz) {
    return Java_org_dc4engine_Dc4Activity_dc4CancelConfirmation(env, thiz);
}
JNIEXPORT void JNICALL
Java_org_dc4engine_Arisa32Activity_dc4ConfirmFrame(JNIEnv* env, jobject thiz, jobject bitmap) {
    Java_org_dc4engine_Dc4Activity_dc4ConfirmFrame(env, thiz, bitmap);
}
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Arisa32Activity_dc4ConfirmTouch(JNIEnv* env, jobject thiz, jint action, jint x, jint y) {
    return Java_org_dc4engine_Dc4Activity_dc4ConfirmTouch(env, thiz, action, x, y);
}
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Arisa32Activity_dc4PlaybackSettings(JNIEnv* env, jobject thiz) {
    return Java_org_dc4engine_Dc4Activity_dc4PlaybackSettings(env, thiz);
}
JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Arisa32Activity_dc4Advance(JNIEnv* env, jobject thiz) {
    return Java_org_dc4engine_Dc4Activity_dc4Advance(env, thiz);
}
JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Arisa32Activity_dc4BrowseDialogue(JNIEnv*, jobject, jint direction) {
    Engine* e = g_engine;
    if (!e || !e->scene || e->paused || e->menu_open || e->presentation.active()) return JNI_FALSE;
    if (!e->scene->browse_dialogue(direction)) return JNI_FALSE;
    if (dc4::is_dc1_version(e->scene->save_format_version())) e->fully_revealed = true;
    return JNI_TRUE;
}
JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Arisa32Activity_dc4SetSidebarVisible(JNIEnv*, jobject, jboolean visible) {
    Engine* e = g_engine;
    return e && e->scene && !e->paused && e->in_game && !e->menu_open && !e->presentation.active() &&
        !e->movie.active() && e->scene->set_sidebar_visible(visible);
}
JNIEXPORT void JNICALL
Java_org_dc4engine_Arisa32Activity_dc4CloseSidebarImmediately(JNIEnv*, jobject) {
    Engine* e = g_engine;
    if (e && e->scene && !e->paused && e->in_game && !e->menu_open && !e->presentation.active() &&
        !e->movie.active()) e->scene->set_sidebar_visible(false, false);
}
JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Arisa32Activity_dc4SidebarVisible(JNIEnv*, jobject) {
    Engine* e = g_engine;
    return e && e->scene && e->scene->sidebar_visible();
}
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Arisa32Activity_dc4BackOrSidemenu(JNIEnv* env, jobject thiz, jboolean slots, jboolean backlog) {
    Engine* e = g_engine;
    if (!e || !e->scene || e->paused || e->presentation.active()) return env->NewStringUTF("");
    if (Java_org_dc4engine_Arisa32Activity_dc4CancelConfirmation(env, thiz)) return env->NewStringUTF("");
    if (slots) {
        if (e->save_screen.choosing_icon()) { e->save_screen.cancel_confirm(); return env->NewStringUTF(""); }
        e->save_frame_visible = false;
        if (e->menu_return) { open_menu(e,e->return_page); e->menu_return=false; }
        e->tick=Clock::now(); return env->NewStringUTF("close");
    }
    if (backlog) { e->tick=Clock::now(); return env->NewStringUTF("close"); }
    const auto ds_back = e->scene->dalsegno_back_action();
    if (!ds_back.empty()) {
        if (resume_dalsegno_config(e)) return env->NewStringUTF("");
        if (e->scene->handle_dacapo_action(ds_back) || e->scene->handle_dalsegno_action(ds_back)) {
            e->pointer_down = false;
            e->pressed_action.clear(); e->pressed_widget = false; e->pressed_choice = -1;
            e->scene->set_pointer(-1, -1, false);
            save_profile(e);
            e->tick = Clock::now();
            return env->NewStringUTF("");
        }
        if (ds_back == ":nameedit") return env->NewStringUTF(":nameedit");
        e->pointer_down = false;
        e->scene->handle_slider_touch(3, -1, -1);
        e->scene->set_pointer(-1, -1, false);
        if (e->scene->jump_to_label(ds_back)) advance_scene(e);
        return env->NewStringUTF("");
    }
    if (e->menu_open) {
        const auto before = e->menu.page();
        const auto result = menu_action(e,e->menu.back());
        if (e->menu_open) menu_page_changed(e,before);
        return env->NewStringUTF(result.c_str());
    }
    if (e->in_game && e->scene->minigame_active()) {
        e->scene->minigame_key(dc4scene::Dc2dmMinigame::Key::Cancel);
        return env->NewStringUTF("");
    }
    if (e->in_game && !e->movie.active() && !e->movie_playing_in_java) {
        e->scene->return_to_dialogue();
        if (e->scene->handle_dc2pc_back()) advance_scene(e);
        else e->scene->set_sidebar_visible(!e->scene->sidebar_visible());
    }
    return env->NewStringUTF("");
}
JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Arisa32Activity_dc4NamePending(JNIEnv*, jobject) {
    Engine* e = g_engine;
    return e && e->scene && !e->paused && e->scene->dalsegno_name_pending() && !e->scene->dalsegno_name_confirming();
}
JNIEXPORT jobjectArray JNICALL
Java_org_dc4engine_Arisa32Activity_dc4NameValues(JNIEnv* env, jobject) {
    Engine* e = g_engine;
    if (!e || !e->scene || !e->scene->dalsegno_name_pending()) return nullptr;
    jclass string_class = env->FindClass("java/lang/String");
    jobjectArray result = env->NewObjectArray(2, string_class, nullptr);
    env->DeleteLocalRef(string_class);
    int index = 0;
    for (const auto* value : {&e->scene->dalsegno_family_name(), &e->scene->dalsegno_given_name()}) {
        const auto text = dc4scene::sjis_to_utf16(*value);
        jstring field = env->NewString(reinterpret_cast<const jchar*>(text.data()), jsize(text.size()));
        env->SetObjectArrayElement(result, index++, field); env->DeleteLocalRef(field);
    }
    return result;
}
JNIEXPORT jobjectArray JNICALL
Java_org_dc4engine_Arisa32Activity_dc4DcpcNameValues(JNIEnv* env, jobject) {
    Engine* e = g_engine;
    if (!dcpc_title_active(e)) return nullptr;
    jclass string_class = env->FindClass("java/lang/String");
    if (!string_class) return nullptr;
    jobjectArray result = env->NewObjectArray(2, string_class, nullptr);
    env->DeleteLocalRef(string_class);
    if (!result) return nullptr;

    jsize index = 0;
    for (const auto& value : {e->scene->dcpc_given_name(), e->scene->dcpc_default_given_name()}) {
        const auto text = decode_sjis(value);
        jstring field = env->NewString(reinterpret_cast<const jchar*>(text.data()), jsize(text.size()));
        env->SetObjectArrayElement(result, index++, field);
        env->DeleteLocalRef(field);
    }
    return result;
}

static std::string personal_name_bytes(JNIEnv* env, jbyteArray array, jsize limit = 19) {
    if (!array) return {};
    const jsize size = env->GetArrayLength(array);
    if (size < 1 || size > limit) return {};
    std::string result(size, '\0');
    env->GetByteArrayRegion(array, 0, size, reinterpret_cast<jbyte*>(result.data()));
    return result;
}

JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Arisa32Activity_dc4SetDcpcName(JNIEnv* env, jobject, jbyteArray name) {
    Engine* e = g_engine;
    return dcpc_title_active(e) &&
        e->scene->set_dcpc_given_name(personal_name_bytes(env, name, dc4scene::kDcpcMaxGivenNameBytes));
}

JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Arisa32Activity_dc4SetName(JNIEnv* env, jobject, jbyteArray family, jbyteArray given, jboolean confirm) {
    Engine* e = g_engine;
    if (!e || !e->scene || !family || !given) return false;
    if (!e->scene->set_dalsegno_name(personal_name_bytes(env, family), personal_name_bytes(env, given))) return false;
    const bool accepted=!confirm || e->scene->handle_dalsegno_action(":nameconfirm");
    if (accepted) save_profile(e);
    return accepted;
}
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Arisa32Activity_dc4Touch(JNIEnv* env, jobject thiz, jint action, jint x, jint y) {
    return Java_org_dc4engine_Dc4Activity_dc4Touch(env, thiz, action, x, y);
}
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Arisa32Activity_dc4SetPaused(JNIEnv* env, jobject thiz, jboolean paused, jstring checkpoint) {
    return Java_org_dc4engine_Dc4Activity_dc4SetPaused(env, thiz, paused, checkpoint);
}
JNIEXPORT void JNICALL
Java_org_dc4engine_Arisa32Activity_dc4Render(JNIEnv* env, jobject thiz, jobject bitmap) {
    Java_org_dc4engine_Dc4Activity_dc4Render(env, thiz, bitmap);
}

JNIEXPORT void JNICALL
Java_org_dc4engine_Arisa32Activity_dc4RenderScene(JNIEnv* env, jobject, jobject bitmap, jboolean skipping) {
    render_scene_frame(env, bitmap, skipping == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_org_dc4engine_Arisa32Activity_dc4SetPlaybackModes(JNIEnv*, jobject, jboolean auto_mode, jboolean skip_mode) {
    Engine* e = g_engine;
    if (e && e->scene) e->scene->set_playback_modes(auto_mode == JNI_TRUE, skip_mode == JNI_TRUE);
}

JNIEXPORT jint JNICALL
Java_org_dc4engine_Arisa32Activity_dc4MovieFrameSize(JNIEnv*, jobject) {
    Engine* e = g_engine;
    if (!e || e->presentation.active() || !e->movie.active() || e->movie_suspended) return 0;
    return (e->movie.frame_width() << 16) | e->movie.frame_height();
}

JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Arisa32Activity_dc4MovieFrame(JNIEnv* env, jobject, jobject bitmap, jboolean force) {
    Engine* e = g_engine;
    return e && !e->presentation.active() && e->movie.active() && !e->movie_suspended && blit_movie(env, bitmap, e, force);
}
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Arisa32Activity_dc4CurrentLine(JNIEnv* env, jobject thiz) {
    return Java_org_dc4engine_Dc4Activity_dc4CurrentLine(env, thiz);
}
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Arisa32Activity_dc4Status(JNIEnv* env, jobject thiz) {
    return Java_org_dc4engine_Dc4Activity_dc4Status(env, thiz);
}
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Arisa32Activity_dc4Speaker(JNIEnv* env, jobject thiz) {
    return Java_org_dc4engine_Dc4Activity_dc4Speaker(env, thiz);
}
JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Arisa32Activity_dc4SkipAdvance(JNIEnv* env, jobject thiz) {
    return Java_org_dc4engine_Dc4Activity_dc4SkipAdvance(env, thiz);
}
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Arisa32Activity_dc4Save(JNIEnv* env, jobject thiz, jstring path) {
    return Java_org_dc4engine_Dc4Activity_dc4Save(env, thiz, path);
}
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Arisa32Activity_dc4SaveWithIcon(JNIEnv* env, jobject, jstring path, jint icon) {
    return save_with_icon(env,path,icon);
}
JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Arisa32Activity_dc4SaveLoadAllowed(JNIEnv*, jobject) {
    return g_engine && g_engine->scene && !g_engine->presentation.active() && g_engine->scene->save_load_allowed() ? JNI_TRUE : JNI_FALSE;
}
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Arisa32Activity_dc4Load(JNIEnv* env, jobject thiz, jstring path) {
    return Java_org_dc4engine_Dc4Activity_dc4Load(env, thiz, path);
}

JNIEXPORT jstring JNICALL
Java_org_dc4engine_Arisa32Activity_dc4LoadSlot(JNIEnv* env, jobject, jstring path, jboolean quick) {
    Engine* e = g_engine;
    if (!e || !e->scene || e->paused) return env->NewStringUTF("Engine is not running");
    const auto effect = quick ? dc4scene::DcpcMenuExit::QuickLoad : dc4scene::DcpcMenuExit::SlotLoad;
    const auto error = restore_save(e, jstr_to_std(env, path), effect);
    if (error.empty()) sync_quick_save_availability(e);
    return env->NewStringUTF(error.c_str());
}
JNIEXPORT void JNICALL
Java_org_dc4engine_Arisa32Activity_dc4RenderPreview(JNIEnv* env, jobject thiz, jobject bitmap) {
    Java_org_dc4engine_Dc4Activity_dc4RenderPreview(env, thiz, bitmap);
}
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Arisa32Activity_dc4SlotsOpen(JNIEnv* env, jobject thiz, jboolean loading, jboolean latest, jboolean quick) {
    return Java_org_dc4engine_Dc4Activity_dc4SlotsOpen(env, thiz, loading, latest, quick);
}
JNIEXPORT void JNICALL
Java_org_dc4engine_Arisa32Activity_dc4SlotInfo(JNIEnv* env, jobject, jint index, jboolean occupied,
                                              jstring timestamp, jstring excerpt, jobject thumbnail,
                                              jint icon, jstring dcpc_save_path) {
    Engine* e = g_engine;
    if (!e || index < -3 || index >= dc4ui::SaveScreen::kSlotCount) return;
    dc4ui::SaveSlot slot;
    slot.occupied = occupied;
    slot.timestamp = jstr_to_utf16(env, timestamp, 64);
    slot.excerpt = jstr_to_utf16(env, excerpt, 256);
    if (occupied && thumbnail) copy_thumbnail_bitmap(env, thumbnail, &slot.thumbnail);
    const int icon_count = dcpc_save_path ? dc4scene::kDcpcSaveIconCount : 16;
    if (icon >= 0 && icon < icon_count) slot.character_icon = icon;
    if (occupied && dcpc_save_path) {
        auto metadata = dc4scene::read_dcpc_save_metadata(jstr_to_std(env, dcpc_save_path));
        if (metadata.character_icon >= 0) slot.character_icon = metadata.character_icon;
        slot.story_date = std::move(metadata.story_date);
        if (!metadata.timestamp.empty()) slot.timestamp = std::move(metadata.timestamp);
    }
    if (index >= 0) {
        e->save_screen.set_slot_occupied(index, occupied);
        e->save_slots[size_t(index)] = std::move(slot);
        return;
    }
    auto& special = index == -1 ? e->quick_slot : index == -2 ? e->latest_slot : e->auto_slot;
    special = std::move(slot);
    e->save_screen.set_special_slots(e->quick_slot, e->latest_slot, e->auto_slot);
}
JNIEXPORT jint JNICALL
Java_org_dc4engine_Arisa32Activity_dc4SelectedSaveIcon(JNIEnv*, jobject) {
    if (!g_engine) return -1;
    const auto& screen = g_engine->save_screen;
    return screen.dc2pc() || screen.dcpc() ? screen.selected_icon() : -1;
}
JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Arisa32Activity_dc4SlotsFrame(JNIEnv* env, jobject thiz, jobject bitmap) {
    return Java_org_dc4engine_Dc4Activity_dc4SlotsFrame(env, thiz, bitmap);
}
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Arisa32Activity_dc4SlotsTouch(JNIEnv* env, jobject thiz, jint action, jint x, jint y) {
    return Java_org_dc4engine_Dc4Activity_dc4SlotsTouch(env, thiz, action, x, y);
}
JNIEXPORT void JNICALL
Java_org_dc4engine_Arisa32Activity_dc4LogOpen(JNIEnv* env, jobject thiz) {
    Java_org_dc4engine_Dc4Activity_dc4LogOpen(env, thiz);
}

JNIEXPORT void JNICALL
Java_org_dc4engine_Arisa32Activity_dc4LogSetCursorEnabled(JNIEnv* env, jobject thiz, jboolean enabled) {
    Java_org_dc4engine_Dc4Activity_dc4LogSetCursorEnabled(env, thiz, enabled);
}
JNIEXPORT void JNICALL
Java_org_dc4engine_Arisa32Activity_dc4LogClear(JNIEnv* env, jobject thiz) {
    Java_org_dc4engine_Dc4Activity_dc4LogClear(env, thiz);
}
JNIEXPORT jboolean JNICALL
Java_org_dc4engine_Arisa32Activity_dc4LogFrame(JNIEnv* env, jobject thiz, jobject bitmap) {
    return Java_org_dc4engine_Dc4Activity_dc4LogFrame(env, thiz, bitmap);
}
JNIEXPORT jstring JNICALL
Java_org_dc4engine_Arisa32Activity_dc4LogTouch(JNIEnv* env, jobject thiz, jint action, jint x, jint y) {
    return Java_org_dc4engine_Dc4Activity_dc4LogTouch(env, thiz, action, x, y);
}
JNIEXPORT void JNICALL
Java_org_dc4engine_Dc4Activity_dc4MovieCompleted(JNIEnv*, jobject) {
    Engine* e = g_engine;
    if (!e) return;
    if (!e->movie_playing_in_java) return;
    e->audio.set_device_paused(false);
    finish_movie_playback(e);
}
JNIEXPORT void JNICALL
Java_org_dc4engine_Arisa32Activity_dc4MovieCompleted(JNIEnv* env, jobject thiz) {
    Java_org_dc4engine_Dc4Activity_dc4MovieCompleted(env, thiz);
}
}  // extern "C"
