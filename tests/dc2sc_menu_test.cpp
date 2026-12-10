#include "arisa32/audio.h"
#include "arisa32/mesfile.h"
#include "arisa32/mesopcode.h"
#include "arisa32/resource.h"
#include "arisa32/save_paths.h"
#include "arisa32/save_screen.h"
#include "arisa32/scene.h"
#include "arisa32/system_menu.h"
#include "arisa32/voice.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {
namespace fs = std::filesystem;

void fail(const std::string& message, int line) {
    std::cerr << "FAIL (" << line << "): " << message << "\n";
    std::exit(1);
}

#define CHECK(cond, msg) do { if (!(cond)) fail(msg, __LINE__); } while (0)

std::string find_dc2sc_data() {
    if (const char* env = std::getenv("DC2SC_DATA")) {
        if (*env && fs::is_directory(env)) return env;
    }
    const char* candidates[] = {
        "E:/Games/DC2SC/AdvData",
        "E:\\Games\\DC2SC\\AdvData",
    };
    for (const char* path : candidates) {
        if (fs::is_directory(path)) return path;
    }
    return {};
}

int count_bright_thumb_pixels(const std::vector<uint8_t>& frame, int x0, int y0, int x1, int y1) {
    int count = 0;
    for (int y = std::max(0, y0); y < std::min(720, y1); ++y) {
        for (int x = std::max(0, x0); x < std::min(1280, x1); ++x) {
            const size_t off = (size_t(y) * 1280 + size_t(x)) * 4;
            const int r = frame[off], g = frame[off + 1], b = frame[off + 2];
            // Bright petal/cream thumb pixels from musicmode_chip00.CRX over darker track.
            if (r > 210 && g > 190 && (r - b > 20 || (r > 240 && g > 240 && b > 240))) ++count;
        }
    }
    return count;
}

int diff_region(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b,
                int x0, int y0, int x1, int y1) {
    int diff = 0;
    for (int y = std::max(0, y0); y < std::min(720, y1); ++y) {
        for (int x = std::max(0, x0); x < std::min(1280, x1); ++x) {
            const size_t off = (size_t(y) * 1280 + size_t(x)) * 4;
            if (std::abs(int(a[off]) - int(b[off])) +
                std::abs(int(a[off + 1]) - int(b[off + 1])) +
                std::abs(int(a[off + 2]) - int(b[off + 2])) > 30) {
                ++diff;
            }
        }
    }
    return diff;
}

void dump_rgba_ppm(const std::string& dir, const char* name, const std::vector<uint8_t>& rgba) {
    if (dir.empty() || rgba.size() < 1280u * 720u * 4u) return;
    fs::create_directories(dir);
    const std::string path = dir + "/" + name + ".ppm";
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    std::fprintf(f, "P6\n1280 720\n255\n");
    std::vector<uint8_t> rgb(1280u * 720u * 3u);
    for (size_t i = 0; i < 1280u * 720u; ++i) {
        rgb[i * 3 + 0] = rgba[i * 4 + 0];
        rgb[i * 3 + 1] = rgba[i * 4 + 1];
        rgb[i * 3 + 2] = rgba[i * 4 + 2];
    }
    std::fwrite(rgb.data(), 1, rgb.size(), f);
    std::fclose(f);
}

void verify_synthetic_dc2sc_dialect() {
    std::vector<uint8_t> mes;
    auto push_u32 = [&](uint32_t v) {
        for (int i = 0; i < 4; ++i) mes.push_back(uint8_t((v >> (i * 8)) & 0xFF));
    };
    push_u32(1);
    push_u32(2);
    mes.push_back(0x69);
    mes.push_back(0x3B);
    mes.push_back(0x3D);
    const std::string voice = "VOICE\\sys\\otm_sys3";
    mes.insert(mes.end(), voice.begin(), voice.end());
    mes.push_back(0);
    mes.push_back(0x11);
    mes.push_back(0x00);
    mes.push_back(0x00);
    mes.push_back(0);

    dc4::MesFile file;
    std::string err;
    CHECK(file.load(mes.data(), mes.size(), &err), "load synthetic 0x3B69 MES: " + err);
    CHECK(file.dialect == dc4::MesDialect::ClassicDC2, "0x3B69 must parse as ClassicDC2");
    CHECK(file.version == 0x3B69, "0x3B69 version preserved");
    CHECK(dc4::mes_uses_classic_dc2(file.dialect, file.version), "0x3B69 uses classic DC2");

    dc4::MesStream stream(file);
    dc4::MesCommand cmd;
    CHECK(stream.next(&cmd), "read 0x3D command");
    CHECK(cmd.dc2sc && cmd.classic_dc2(), "MesCommand flagged as dc2sc classic");
    const auto engine = dc4::mes_engine_command(cmd);
    CHECK(engine.opcode() == dc4::Opcode::VOICE, "0x3D maps to VOICE");
    CHECK(engine.str == voice, "voice string preserved");

    CHECK(stream.next(&cmd), "read 0x11 command");
    CHECK(dc4::mes_engine_command(cmd).opcode() == dc4::Opcode::STOP_BGM, "0x11 maps to STOP_BGM for DC2SC");

    CHECK(dc4::native_save_prefix(0x3B69) == "DC2SC", "DC2SC save prefix");
    CHECK(dc4::native_save_number(0x3B69, 0) == 0, "DC2SC quick slot is 00");
    CHECK(dc4::native_save_number(0x3B69, 1) == 2, "DC2SC slot 1 is 02");
    CHECK(dc4::native_save_number(0x3B69, 4) == 8, "DC2SC slot 4 is 08");
    CHECK(dc4::save_slot_number("DC2SC01.dat", 0x3B69) == -1, "DC2SC01.dat is latest-copy, not regular slot");
    CHECK(dc4::save_slot_number("DC2SC02.dat", 0x3B69) == 1, "DC2SC02.dat maps to slot 1");
}

void verify_real_dc2sc(const std::string& data_dir, const std::string& font_path, const std::string& dump_dir) {
    CHECK(dc4::is_dc2sc_game(data_dir), "is_dc2sc_game recognizes real DC2SC AdvData");

    dc4::VoiceArchive voices;
    std::string err;
    CHECK(voices.open(data_dir + "/VOICE.DAT", &err), "open DC2SC VOICE.DAT: " + err);
    CHECK(voices.entries().size() == 17413, "DC2SC VOICE.DAT has 17413 entries");
    for (const char* sample : {"VOICE\\sys\\otm_sys2", "VOICE\\sys\\sys_hrm2", "VOICE\\sys\\otm_sys7"}) {
        const auto* entry = voices.find(sample);
        CHECK(entry != nullptr, std::string("find ") + sample);
        std::vector<uint8_t> raw_voice;
        CHECK(voices.read_entry(*entry, &raw_voice, &err), std::string("read ") + sample + ": " + err);
        std::vector<int16_t> pcm;
        uint32_t rate = 0;
        uint16_t channels = 0;
        CHECK(dc4::decode_xpcm_pcm(raw_voice.data(), raw_voice.size(), &pcm, &rate, &channels),
              std::string("decode CircusVq 0x303 ") + sample);
        CHECK(rate == 44100 && channels == 1 && !pcm.empty(), "decoded voice PCM valid");
    }

    dc4ui::SystemMenu menu;
    CHECK(menu.load(data_dir, &err), "SystemMenu::load DC2SC: " + err);
    CHECK(menu.is_dc2sc() && !menu.is_dc2pc() && !menu.is_dc2ty() && !menu.is_dc2fl() && !menu.is_dc2dm(),
          "menu identity strictly dc2sc");
    CHECK(menu.startup_movie().find("op_grd") != std::string::npos,
          "startup movie is op_grd.mpg");
    CHECK(menu.system_voice(1) == "VOICE/sys/otm_sys2",
          "startup title voice after vertical pan plays *_sys2 (D.C. II Spring Celebration), not *_sys1 (Circus)");

    const std::string sys_dat = data_dir + "/SaveData/system.dat";
    if (fs::is_regular_file(sys_dat)) {
        CHECK(menu.load_system_dat(sys_dat, &err), "load DC2SC system.dat: " + err);
        CHECK(menu.cg_seen("bg\\ev_af_otm01a"), "system.dat imports CG unlocks");
        CHECK(menu.scene_seen("aft_0314_a1_otm"), "system.dat imports scene unlocks");
    }

    dc4scene::FontRenderer font;
    if (!font_path.empty() && fs::is_regular_file(font_path)) {
        CHECK(font.load(font_path, 0, 22.0f), "load test font");
    }

    // 1. Title + 3-category story_select.mes (After / Drama / Ultimate)
    std::vector<uint8_t> snap;
    if (!dump_dir.empty()) {
        menu.open_title_intro();
        menu.update(2500);
        menu.draw(-1, -1, false, font, &snap);
        dump_rgba_ppm(dump_dir, "00_title_pan", snap);
        menu.update(6000);
        menu.draw(-1, -1, false, font, &snap);
        dump_rgba_ppm(dump_dir, "01_title", snap);
    }
    const auto start_act = menu.activate("start");
    if (!dump_dir.empty()) {
        menu.draw(-1, -1, false, font, &snap);
        dump_rgba_ppm(dump_dir, "02_start_cat", snap);
    }
    CHECK(menu.story_picker_active(), "START opens 3-category story_select");
    CHECK(start_act.type == dc4ui::SystemMenuActionType::PlayVoice &&
          start_act.asset.find("VOICE/sys/") == 0, "START plays DC2SC system voice");

    const auto af_act = menu.activate("after_story");
    CHECK(menu.story_picker_active(), "after_story opens After Stories picker");
    CHECK(af_act.type == dc4ui::SystemMenuActionType::PlayVoice &&
          af_act.asset.find("_sys4") != std::string::npos, "after_story plays *_sys4 voice");
    if (!dump_dir.empty()) {
        menu.draw(-1, -1, false, font, &snap);
        dump_rgba_ppm(dump_dir, "03_start_after", snap);
    }
    menu.activate("after_yme");
    const auto aft = menu.activate("read_after");
    CHECK(aft.type == dc4ui::SystemMenuActionType::NewGame && aft.asset == "aft_0314_e1_yme" && aft.voice_event == 24,
          "After Stories Yume launches aft_0314_e1_yme with sys7 event 24");

    menu.open(dc4ui::SystemMenuPage::Title);
    menu.activate("start");
    const auto dk_act = menu.activate("geki_story");
    CHECK(dk_act.type == dc4ui::SystemMenuActionType::PlayVoice &&
          dk_act.asset.find("_sys5") != std::string::npos, "geki_story plays *_sys5 voice");
    menu.activate("geki_kko");
    const auto drm = menu.activate("read_geki");
    CHECK(drm.type == dc4ui::SystemMenuActionType::NewGame && drm.asset == "drm_pro_kko",
          "Drama Club Koko launches drm_pro_kko");

    menu.open(dc4ui::SystemMenuPage::Title);
    menu.activate("start");
    const auto ul_act = menu.activate("ultimate_story");
    CHECK(ul_act.type == dc4ui::SystemMenuActionType::PlayVoice &&
          ul_act.asset.find("_sys6") != std::string::npos, "ultimate_story plays *_sys6 voice");
    menu.activate("ultimate_kun");
    const auto ult = menu.activate("read_ultimate");
    CHECK(ult.type == dc4ui::SystemMenuActionType::NewGame && ult.asset == "knp_0526_a1_avn",
          "Ultimate Pre-Stories Kunpei launches knp_0526_a1_avn");

    const std::string main_title_bgm = menu.title_music();
    CHECK(!main_title_bgm.empty(), "Title screen has main title BGM");
    menu.open(dc4ui::SystemMenuPage::Title);
    menu.activate("start");
    CHECK(menu.title_music().empty(), "3-category story_select main stops BGM");
    menu.activate("ultimate_story");
    CHECK(!menu.title_music().empty() && menu.title_music() != main_title_bgm,
          "ultimate_story has its own category BGM");
    const auto back_to_cat = menu.back();
    CHECK(menu.story_picker_active() && back_to_cat.type == dc4ui::SystemMenuActionType::StopMusic,
          "back from ultimate_story returns to story_select main and emits StopMusic");
    const auto back_to_title = menu.back();
    CHECK(!menu.story_picker_active() && menu.page() == dc4ui::SystemMenuPage::Title &&
          back_to_title.type == dc4ui::SystemMenuActionType::PlayMusic &&
          back_to_title.asset == main_title_bgm,
          "back from story_select main returns to Title and resumes main Title BGM");

    // 2. Config + 16-char System Voice (100[10] including hrm -> sys_hrm*) + Voice Config (100[60..75])
    menu.open(dc4ui::SystemMenuPage::Config);
    if (!dump_dir.empty()) {
        menu.draw(-1, -1, false, font, &snap);
        dump_rgba_ppm(dump_dir, "04_config", snap);
    }
    CHECK(menu.activate("tr_off").type == dc4ui::SystemMenuActionType::SettingsChanged, "tr_off changes setting");
    CHECK(menu.variable(99, 10) == 0, "Transparent Effect OFF");
    menu.activate("tr_on");
    CHECK(menu.variable(99, 10) == 1, "Transparent Effect ON");
    menu.activate("scr_off");
    CHECK(menu.variable(99, 20) == 0, "Screen Effect OFF");
    menu.activate("scr_on");
    CHECK(menu.variable(99, 20) == 1, "Screen Effect ON");

    menu.activate("sysVoice");
    if (!dump_dir.empty()) {
        menu.draw(-1, -1, false, font, &snap);
        dump_rgba_ppm(dump_dir, "05_sysvoice", snap);
    }
    const auto sv_hrm = menu.activate("hrm");
    CHECK(menu.variable(100, 10) == 15, "System Voice changed to Harimao (15) in 100[10]");
    CHECK(sv_hrm.type == dc4ui::SystemMenuActionType::PlayVoice &&
          sv_hrm.asset.find("sys_hrm16") != std::string::npos, "Harimao sys_hrm16 voice played");
    CHECK(menu.system_voice(1) == "VOICE/sys/sys_hrm2", "Harimao startup voice uses sys_hrm2");
    menu.activate("sysVoice");
    menu.activate("otm");
    CHECK(menu.variable(100, 10) == 0, "System Voice restored to Otome (0)");

    menu.activate("voiceSet");
    const int before_mute = menu.variable(100, 60);
    menu.activate("chara_01");
    CHECK(menu.variable(100, 60) != before_mute, "chara_01 toggles mute variable 100[60]");
    CHECK(menu.config().character_muted[0] == (menu.variable(100, 60) != 0),
          "SystemConfig reflects character_muted[0]");
    menu.activate("all_on");
    CHECK(menu.variable(100, 60) == 1 && menu.variable(100, 75) == 1, "all_on sets mute flag for all 16 voices");
    menu.activate("all_off");
    CHECK(menu.variable(100, 60) == 0 && menu.variable(100, 75) == 0, "all_off unmutes all 16 voices");
    menu.activate("return2");

    // 3. Extra: CG Mode, Scene Replay, Music Mode + visibly rendered draggable scrollbar
    menu.open(dc4ui::SystemMenuPage::Extras);
    if (!dump_dir.empty()) {
        menu.draw(-1, -1, false, font, &snap);
        dump_rgba_ppm(dump_dir, "05b_extra", snap);
    }
    menu.activate("cg");
    if (!dump_dir.empty()) {
        menu.draw(-1, -1, false, font, &snap);
        dump_rgba_ppm(dump_dir, "06_cg_mode", snap);
    }
    CHECK(menu.page() == dc4ui::SystemMenuPage::Gallery, "Extra -> CG Mode");
    if (menu.cg_seen("bg\\ev_af_otm01a")) {
        menu.activate("cg1_a");
        CHECK(menu.gallery_preview_active(), "cg1_a opens full CG viewer");
        menu.back();
        CHECK(!menu.gallery_preview_active(), "back closes full CG viewer");
    }

    menu.open(dc4ui::SystemMenuPage::Extras);
    menu.activate("scene");
    if (!dump_dir.empty()) {
        menu.draw(-1, -1, false, font, &snap);
        dump_rgba_ppm(dump_dir, "07_scene_replay", snap);
    }
    CHECK(menu.page() == dc4ui::SystemMenuPage::Scenes, "Extra -> Scene Replay");
    menu.scroll(1);

    menu.open(dc4ui::SystemMenuPage::Extras);
    std::vector<uint8_t> frame_extra_before;
    menu.draw(-1, -1, false, font, &frame_extra_before);
    menu.activate("bgm");
    CHECK(menu.page() == dc4ui::SystemMenuPage::Music, "Extra -> Music Mode");
    CHECK(menu.variable(7, 96) == 1, "Music scrollbar starts at row 1 (7[96] == 1)");

    std::vector<uint8_t> frame_top, frame_bot;
    menu.draw(-1, -1, false, font, &frame_top);
    dump_rgba_ppm(dump_dir, "08_music_top", frame_top);

    // Drag scrollbar vertically from bar_01 (native 751,169 -> screen 1061,203) to bar_19 (native 751,457 -> screen 1061,548).
    const int sx = 160 + int(751 * 1.2);
    const int sy_top = int(169 * 1.2);
    const int sy_bot = int(457 * 1.2);
    menu.pointer_down(sx, sy_top);
    menu.pointer_move(sx, sy_bot);
    menu.pointer_up(sx, sy_bot);
    CHECK(menu.variable(7, 96) == 19, "Dragging Music scrollbar vertically reaches bar_19 (7[96] == 19)");
    menu.draw(-1, -1, false, font, &frame_bot);
    dump_rgba_ppm(dump_dir, "09_music_bot", frame_bot);
    CHECK(diff_region(frame_top, frame_bot, 1045, 185, 1080, 580) > 80,
          "Music scrollbar thumb visibly moves along track on drag");
    CHECK(count_bright_thumb_pixels(frame_bot, 1045, 520, 1080, 580) > 20,
          "Music scrollbar thumb visibly rendered at bottom");

    const auto play_act = menu.activate("bgm_select_04");
    CHECK(play_act.type == dc4ui::SystemMenuActionType::PlayMusic, "Selecting track 5 plays BGM");
    std::vector<uint8_t> frame_song5, frame_song10, frame_stopped;
    menu.draw(-1, -1, false, font, &frame_song5);
    const auto play_act2 = menu.activate("bgm_select_09");
    CHECK(play_act2.type == dc4ui::SystemMenuActionType::PlayMusic, "Selecting track 10 plays BGM");
    menu.draw(-1, -1, false, font, &frame_song10);
    dump_rgba_ppm(dump_dir, "08b_music_song10", frame_song10);
    // Switching from track 5 ("I love your smile") to shorter track 10 ("静かな過去") must clear the right half of the title box.
    CHECK(diff_region(frame_top, frame_song10, 420, 118, 660, 150) == 0,
          "Switching BGM clears previous Now Playing caption without overlap");
    const auto stop_act = menu.activate("stop");
    CHECK(stop_act.type == dc4ui::SystemMenuActionType::StopMusic, "STOP button emits StopMusic");
    menu.activate("bgm_select_04");
    menu.activate("return");
    CHECK(menu.page() == dc4ui::SystemMenuPage::Extras, "return from Music Mode opens Extras");
    std::vector<uint8_t> frame_extra_after;
    menu.draw(-1, -1, false, font, &frame_extra_after);
    CHECK(diff_region(frame_extra_before, frame_extra_after, 200, 100, 660, 170) == 0,
          "returning from Music Mode clears captions without leaking onto Extras");

    // 4. SaveScreen + real PC SaveData/DC2SC01.dat load
    dc4ui::SaveScreen save_screen;
    CHECK(save_screen.load(data_dir, &err), "SaveScreen::load DC2SC: " + err);
    CHECK(save_screen.dc2sc(), "SaveScreen identifies DC2SC");

    const std::string pc_save = data_dir + "/SaveData/DC2SC01.dat";
    if (fs::is_regular_file(pc_save)) {
        dc4scene::SceneRunner runner(data_dir);
        runner.set_font(&font);
        CHECK(runner.load_sheets(data_dir + "/MES/start.mes"), "load sheets before DC2SC01.dat");
        CHECK(runner.load_ui_script(data_dir + "/MES/start.mes"), "load UI before DC2SC01.dat");
        CHECK(runner.show_message_window("SYSTEM/MESSWIN.CRX"), "load MESSWIN before DC2SC01.dat");
        CHECK(runner.load_state(pc_save), "SceneRunner loads real PC save DC2SC01.dat: " + runner.last_error());
        CHECK(runner.script_name() == "aft_0314_e5_otm.mes", "Restored DC2SC script is aft_0314_e5_otm.mes");
        runner.draw(-1);
        dump_rgba_ppm(dump_dir, "13_dc2sc01_loaded", runner.frame());
        // Verify Otome's 1260x1080 sprite is NOT shifted -184px off the left edge:
        // compare against bg-only region at x=300..440, y=140..320 (Otome's hair/face/uniform).
        int dark_hair_pixels = 0;
        const auto& f = runner.frame();
        for (int y = 140; y < 320; ++y) {
            for (int x = 300; x < 440; ++x) {
                const size_t off = (size_t(y) * 1280 + size_t(x)) * 4;
                if (f[off] < 130 && f[off + 1] < 95 && f[off + 2] < 95) ++dark_hair_pixels;
            }
        }
        CHECK(dark_hair_pixels > 1500, "DC2SC01.dat Otome 1260x1080 sprite positioned in left-center, not clipped off left edge");

        // Verify route branching & choices in aft_0327_f20_kko.mes (2 branches: f21 vs f22).
        dc4scene::SceneRunner branch(data_dir);
        branch.set_font(&font);
        branch.set_audio(nullptr, &voices);
        CHECK(branch.load_script(data_dir + "/MES/aft_0327_f20_kko.mes"), "load branching script aft_0327_f20_kko.mes");
        for (int step = 0; step < 300 && !branch.waiting_for_choice(); ++step) {
            if (branch.waiting_for_time()) { branch.finish_script_wait(); branch.update(10000); }
            if (!branch.advance_to_next_text() && !branch.waiting_for_time() && !branch.waiting_for_choice()) break;
        }
        CHECK(branch.waiting_for_choice() && branch.choices().size() == 2,
              "aft_0327_f20_kko reaches 2-way choice");
        CHECK(branch.choose(1), "Select second branch choice");
        for (int step = 0; step < 300 && branch.script_name() == "aft_0327_f20_kko.mes"; ++step) {
            if (branch.waiting_for_time()) { branch.finish_script_wait(); branch.update(10000); }
            if (!branch.advance_to_next_text() && !branch.waiting_for_time()) break;
        }
        CHECK(branch.script_name() == "aft_0327_f22_kko.mes",
              "Choice 2 transfers cleanly to aft_0327_f22_kko.mes (got: " + branch.script_name() + ")");
    }

    // 5. Normal gameplay vs Scene Replay sidebar (advmenu.mes) + transitions (14,4)/(14,5)/(14,9)
    dc4scene::SceneRunner story(data_dir);
    story.set_font(&font);
    story.set_audio(nullptr, &voices);
    story.set_animation_enabled(true);
    std::string observed_voice;
    story.set_observer([&](const dc4::MesCommand& raw, const std::string&) {
        const auto c = dc4::mes_engine_command(raw);
        if (c.opcode() == dc4::Opcode::VOICE && observed_voice.empty()) observed_voice = c.str;
    });
    CHECK(story.load_sheets(data_dir + "/MES/start.mes"), "load DC2SC start.mes sheets");
    CHECK(story.load_ui_script(data_dir + "/MES/start.mes"), "load DC2SC start.mes UI");
    CHECK(story.show_message_window("SYSTEM/MESSWIN.CRX"), "load DC2SC MESSWIN.CRX");
    CHECK(story.load_script(data_dir + "/MES/aft_0314_a1_otm.mes"), "load aft_0314_a1_otm.mes");
    menu.initialize_scene(story, false);
    for (int step = 0; step < 80 && observed_voice.empty(); ++step) {
        if (story.waiting_for_time()) {
            story.finish_script_wait();
            story.update(10000);
        }
        if (!story.advance_to_next_text() && !story.waiting_for_time()) break;
    }
    CHECK(story.last_error().empty(), "No runtime MES error in DC2SC story: " + story.last_error());
    CHECK(!observed_voice.empty() && voices.find(observed_voice) != nullptr,
          "Story voice resolves in DC2SC VOICE.DAT: " + observed_voice);

    // Normal sidebar has SAVE and LOAD
    CHECK(story.set_sidebar_visible(true), "Normal gameplay opens advmenu.mes sidebar");
    story.draw(-1);
    dump_rgba_ppm(dump_dir, "10_sidebar_normal", story.frame());
    CHECK(story.sidebar_visible(), "Normal sidebar active");
    story.set_sidebar_visible(false);

    // Test DC2SC particle/sparkle transitions (14,4), (14,5), (14,9)
    story.set_variable(99, 20, 1);
    std::vector<uint8_t> outgoing = story.frame();
    for (int param : {4, 5, 9}) {
        CHECK(story.start_dc2ty_title_exit(outgoing, param),
              "DC2SC transition 0x0D(14," + std::to_string(param) + ") starts");
        story.update_classic_menu_exit(400);
        std::vector<uint8_t> mid;
        story.draw_classic_menu_exit(&mid);
        if (!dump_dir.empty()) {
            const std::string tag = "12_trans_14_" + std::to_string(param);
            dump_rgba_ppm(dump_dir, tag.c_str(), mid);
        }
        CHECK(diff_region(outgoing, mid, 160, 0, 1120, 720) > 1000,
              "DC2SC transition 0x0D(14," + std::to_string(param) + ") visibly animates frame");
        story.update_classic_menu_exit(5000);
    }

    // Scene Replay sidebar (kaiso_menu) omits SAVE and LOAD
    dc4scene::SceneRunner replay(data_dir);
    replay.set_font(&font);
    replay.set_audio(nullptr, &voices);
    CHECK(replay.load_sheets(data_dir + "/MES/start.mes"), "load DC2SC replay sheets");
    CHECK(replay.load_ui_script(data_dir + "/MES/start.mes"), "load DC2SC replay UI");
    CHECK(replay.show_message_window("SYSTEM/MESSWIN.CRX"), "load DC2SC replay MESSWIN.CRX");
    CHECK(replay.load_script(data_dir + "/MES/aft_0314_a1_otm.mes"), "load replay script");
    menu.initialize_scene(replay, true);
    CHECK(!replay.save_load_allowed(), "Scene Replay disables Save/Load");
    CHECK(replay.advance_to_next_text(), "Advance replay to first line");
    CHECK(replay.set_sidebar_visible(true), "Scene Replay opens kaiso_menu sidebar");
    replay.draw(-1);
    dump_rgba_ppm(dump_dir, "11_sidebar_replay", replay.frame());
    CHECK(replay.sidebar_visible(), "Replay sidebar active");
}

}  // namespace

int main(int argc, char** argv) {
    verify_synthetic_dc2sc_dialect();
    const std::string data_dir = find_dc2sc_data();
    const std::string font_path = argc > 1 ? argv[1] : "";
    const std::string dump_dir = std::getenv("DC2SC_DUMP_DIR") ? std::getenv("DC2SC_DUMP_DIR") : "";
    if (data_dir.empty()) {
        std::cout << "dc2sc_menu_test: synthetic checks passed (set DC2SC_DATA for full game verification)\n";
        return 0;
    }
    verify_real_dc2sc(data_dir, font_path, dump_dir);
    std::cout << "dc2sc_menu_test: ALL CHECKS PASSED\n";
    return 0;
}
