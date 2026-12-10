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

std::string find_dc2fl_data() {
    if (const char* env = std::getenv("DC2FL_DATA")) {
        if (*env && fs::is_directory(env)) return env;
    }
    const char* candidates[] = {
        "E:/Games/DC2FL/AdvData",
        "E:\\Games\\DC2FL\\AdvData",
    };
    for (const char* path : candidates) {
        if (fs::is_directory(path)) return path;
    }
    return {};
}

int count_yellow_thumb_pixels(const std::vector<uint8_t>& frame, int x0, int y0, int x1, int y1) {
    int count = 0;
    for (int y = std::max(0, y0); y < std::min(720, y1); ++y) {
        for (int x = std::max(0, x0); x < std::min(1280, x1); ++x) {
            const size_t off = (size_t(y) * 1280 + size_t(x)) * 4;
            const int r = frame[off], g = frame[off + 1], b = frame[off + 2];
            // Warm cream-yellow thumb pixels from music_chip.CRX (255, 240, 195) vs blue track (54, 136, 177).
            if (r > 230 && g > 220 && b >= 170 && b <= 215) ++count;
        }
    }
    return count;
}

void verify_synthetic_dc2fl_dialect() {
    // 1-label ClassicDC2 script with 0x9C69 version and a VOICE (0x3D) command.
    std::vector<uint8_t> mes;
    auto push_u32 = [&](uint32_t v) {
        for (int i = 0; i < 4; ++i) mes.push_back(uint8_t((v >> (i * 8)) & 0xFF));
    };
    push_u32(1);
    push_u32(2);
    mes.push_back(0x69);
    mes.push_back(0x9C);
    mes.push_back(0x3D);
    const std::string voice = "VOICE\\system\\otm_sys3";
    mes.insert(mes.end(), voice.begin(), voice.end());
    mes.push_back(0);
    mes.push_back(0);

    dc4::MesFile file;
    std::string err;
    CHECK(file.load(mes.data(), mes.size(), &err), "load synthetic 0x9C69 MES: " + err);
    CHECK(file.dialect == dc4::MesDialect::ClassicDC2, "0x9C69 must parse as ClassicDC2");
    CHECK(file.version == 0x9C69, "0x9C69 version preserved");
    CHECK(dc4::mes_uses_classic_dc2(file.dialect, file.version), "0x9C69 uses classic DC2");

    dc4::MesStream stream(file);
    dc4::MesCommand cmd;
    CHECK(stream.next(&cmd), "read 0x3D command");
    CHECK(cmd.dc2fl && cmd.classic_dc2(), "MesCommand flagged as dc2fl classic");
    const auto engine = dc4::mes_engine_command(cmd);
    CHECK(engine.opcode() == dc4::Opcode::VOICE, "0x3D must map to VOICE, not JUMP");
    CHECK(engine.str == voice, "voice string preserved");

    CHECK(dc4::native_save_prefix(0x9C69) == "DC2FL", "DC2FL save prefix");
    CHECK(dc4::native_save_number(0x9C69, 0) == 0, "DC2FL quick slot is 00");
    CHECK(dc4::native_save_number(0x9C69, 1) == 2, "DC2FL slot 1 is 02");
    CHECK(dc4::native_save_number(0x9C69, 4) == 8, "DC2FL slot 4 is 08");
    CHECK(dc4::save_slot_number("DC2FL01.dat", 0x9C69) == -1, "DC2FL01.dat is latest-copy, not regular slot");
    CHECK(dc4::save_slot_number("DC2FL02.dat", 0x9C69) == 1, "DC2FL02.dat maps to slot 1");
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

void verify_real_dc2fl(const std::string& data_dir, const std::string& font_path, const std::string& dump_dir) {
    CHECK(dc4::is_dc2fl_game(data_dir), "is_dc2fl_game recognizes real DC2FL AdvData");

    dc4::VoiceArchive voices;
    std::string err;
    CHECK(voices.open(data_dir + "/VOICE.DAT", &err), "open DC2FL VOICE.DAT: " + err);
    CHECK(voices.entries().size() == 21611, "DC2FL VOICE.DAT has 21611 entries");
    const auto* sys3 = voices.find("VOICE\\system\\otm_sys3");
    CHECK(sys3 != nullptr, "find VOICE\\system\\otm_sys3");
    std::vector<uint8_t> raw_voice;
    CHECK(voices.read_entry(*sys3, &raw_voice, &err), "read otm_sys3: " + err);
    std::vector<int16_t> pcm;
    uint32_t rate = 0;
    uint16_t channels = 0;
    CHECK(dc4::decode_xpcm_pcm(raw_voice.data(), raw_voice.size(), &pcm, &rate, &channels),
          "decode CircusVq 0x303 voice");
    CHECK(rate == 44100 && channels == 1 && !pcm.empty(), "decoded voice PCM valid");

    dc4ui::SystemMenu menu;
    CHECK(menu.load(data_dir, &err), "SystemMenu::load DC2FL: " + err);
    CHECK(menu.is_dc2fl() && !menu.is_dc2pc() && !menu.is_dc2ty() && !menu.is_dc2dm(),
          "menu identity strictly dc2fl");
    CHECK(menu.startup_movie().find("fl_gop_mov") != std::string::npos,
          "startup movie is fl_gop_mov.mpg");
    CHECK(menu.system_voice(1) == "VOICE/system/otm_sys2",
          "startup title voice after vertical pan plays *_sys2 (D.C. II Fall in Love), not *_sys1 (Circus)");

    const std::string sys_dat = data_dir + "/SaveData/system.dat";
    if (fs::is_regular_file(sys_dat)) {
        CHECK(menu.load_system_dat(sys_dat, &err), "load DC2FL system.dat: " + err);
        CHECK(menu.cg_seen("bg\\ev_af_akn01a"), "system.dat imports CG unlocks");
        CHECK(menu.scene_seen("aft_0000_c1_erk"), "system.dat imports scene unlocks");
    }

    dc4scene::FontRenderer font;
    if (!font_path.empty() && fs::is_regular_file(font_path)) {
        CHECK(font.load(font_path, 0, 22.0f), "load test font");
    }

    // 1. Start -> 3-category sce_sel -> sce_sel01..03 2-click flow
    std::vector<uint8_t> snap;
    if (!dump_dir.empty()) {
        menu.update(5000);
        menu.draw(-1, -1, false, font, &snap);
        dump_rgba_ppm(dump_dir, "01_title", snap);
    }
    const auto start_act = menu.activate("start");
    if (!dump_dir.empty()) {
        menu.draw(-1, -1, false, font, &snap);
        dump_rgba_ppm(dump_dir, "02_start_cat", snap);
    }
    CHECK(menu.story_picker_active(), "START opens 3-category scenario selector");
    CHECK(start_act.type == dc4ui::SystemMenuActionType::PlayVoice &&
          start_act.asset.find("VOICE/system/") == 0, "START plays DC2FL system voice");

    menu.activate("sce01");
    if (!dump_dir.empty()) {
        menu.draw(-1, -1, false, font, &snap);
        dump_rgba_ppm(dump_dir, "03_start_after", snap);
    }
    CHECK(menu.story_picker_active(), "sce01 opens After Stories");
    menu.activate("sce01_set");
    const auto aft = menu.activate("sce01");
    CHECK(aft.type == dc4ui::SystemMenuActionType::NewGame && aft.asset == "aft_1122_a0_akn",
          "After Stories slot 1 launches aft_1122_a0_akn");

    menu.open(dc4ui::SystemMenuPage::Title);
    menu.activate("start");
    menu.activate("sce02");
    menu.activate("sce02_set");
    const auto drm = menu.activate("sce02");
    CHECK(drm.type == dc4ui::SystemMenuActionType::NewGame && drm.asset == "drm_pro_mya",
          "Drama Club slot 2 launches drm_pro_mya");

    menu.open(dc4ui::SystemMenuPage::Title);
    menu.activate("start");
    menu.activate("sce03");
    menu.activate("sce05_set");
    const auto ult = menu.activate("sce05");
    CHECK(ult.type == dc4ui::SystemMenuActionType::NewGame && ult.asset == "ask_1228_e1_com",
          "Ultimate Battle slot 5 launches ask_1228_e1_com");

    menu.open(dc4ui::SystemMenuPage::Title);
    menu.activate("start");
    menu.activate("sce03");
    menu.back();
    CHECK(menu.story_picker_active(), "back from sce_sel03 returns to sce_sel");
    menu.back();
    CHECK(!menu.story_picker_active() && menu.page() == dc4ui::SystemMenuPage::Title,
          "back from sce_sel returns to Title");

    // 2. Config + 16-char System Voice popup + Voice Config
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
    const auto sv = menu.activate("mya");
    CHECK(menu.variable(100, 56) == 7, "System Voice changed to Maya (7)");
    CHECK(sv.type == dc4ui::SystemMenuActionType::PlayVoice &&
          sv.asset.find("mya_sys16") != std::string::npos, "Maya sys16 voice played");
    menu.activate("sysVoice");
    menu.activate("otm");
    CHECK(menu.variable(100, 56) == 0, "System Voice restored to Otome (0)");

    menu.activate("voiceSet");
    const int before_mute = menu.variable(100, 60);
    menu.activate("chara_01");
    CHECK(menu.variable(100, 60) != before_mute, "chara_01 toggles mute variable 100[60]");
    CHECK(menu.config().character_muted[0] == (menu.variable(100, 60) != 0),
          "SystemConfig reflects character_muted[0]");
    menu.activate("all_off");
    CHECK(menu.variable(100, 60) == 0 && menu.variable(100, 75) == 0, "all_off unmutes all 16");
    menu.activate("vreturn");

    // 3. Extra: CG Mode, Scene Replay, Music Mode + rendered draggable scrollbar
    menu.open(dc4ui::SystemMenuPage::Extras);
    menu.activate("cg");
    if (!dump_dir.empty()) {
        menu.draw(-1, -1, false, font, &snap);
        dump_rgba_ppm(dump_dir, "06_cg_mode", snap);
    }
    CHECK(menu.page() == dc4ui::SystemMenuPage::Gallery, "Extra -> CG Mode");
    menu.open(dc4ui::SystemMenuPage::Extras);
    menu.activate("scene");
    if (!dump_dir.empty()) {
        menu.draw(-1, -1, false, font, &snap);
        dump_rgba_ppm(dump_dir, "07_scene_replay", snap);
    }
    CHECK(menu.page() == dc4ui::SystemMenuPage::Scenes, "Extra -> Scene Replay");
    menu.scroll(1);

    menu.open(dc4ui::SystemMenuPage::Extras);
    menu.activate("bgm");
    CHECK(menu.page() == dc4ui::SystemMenuPage::Music, "Extra -> Music Mode");
    bool has_scroll = false;
    dc4ui::SystemMenu::Control scroll_ctl{};
    for (const auto& c : menu.controls()) {
        if (c.tag == "#catalogue:scroll") { has_scroll = true; scroll_ctl = c; break; }
    }
    CHECK(has_scroll && scroll_ctl.w > 0 && scroll_ctl.h > 100,
          "Music Mode exposes interactive vertical scrollbar widget");

    std::vector<uint8_t> frame_top, frame_bot;
    menu.draw(-1, -1, false, font, &frame_top);
    dump_rgba_ppm(dump_dir, "08_music_top", frame_top);
    // Track maps from 800x600 (742..758, 162..482) to 1280x720 (x=1050..1070, y=194..578).
    const int top_yellow_before = count_yellow_thumb_pixels(frame_top, 1045, 190, 1075, 240);
    CHECK(top_yellow_before > 40, "Music scrollbar yellow thumb rendered at top");

    const int sx = scroll_ctl.x + scroll_ctl.w / 2;
    const int sy_top = scroll_ctl.y + 8;
    const int sy_bot = scroll_ctl.y + scroll_ctl.h - 20;
    menu.pointer_down(sx, sy_top);
    menu.pointer_move(sx, sy_bot);
    menu.pointer_up(sx, sy_bot);
    CHECK(menu.variable(3, 25) > 20, "Dragging Music scrollbar updates scroll offset 3[25]");
    CHECK(menu.variable(99, 246) == menu.variable(3, 25),
          "Dragging Music scrollbar syncs 99[246]");
    menu.draw(-1, -1, false, font, &frame_bot);
    dump_rgba_ppm(dump_dir, "09_music_bot", frame_bot);
    const int bot_yellow_after = count_yellow_thumb_pixels(frame_bot, 1045, 520, 1075, 585);
    CHECK(bot_yellow_after > 40, "Music scrollbar yellow thumb visibly moves to bottom");

    const auto play_act = menu.activate("music4");
    CHECK(play_act.type == dc4ui::SystemMenuActionType::PlayMusic, "Selecting track 5 plays BGM");

    // 4. SaveScreen + real PC SaveData/DC2FL01.dat load
    dc4ui::SaveScreen save_screen;
    CHECK(save_screen.load(data_dir, &err), "SaveScreen::load DC2FL: " + err);
    CHECK(save_screen.dc2fl(), "SaveScreen identifies DC2FL");

    const std::string pc_save = data_dir + "/SaveData/DC2FL01.dat";
    if (fs::is_regular_file(pc_save)) {
        dc4scene::SceneRunner runner(data_dir);
        runner.set_animation_enabled(true);
        CHECK(runner.load_state(pc_save), "SceneRunner loads real PC save DC2FL01.dat: " + runner.last_error());
        CHECK(runner.script_name() == "aft_1009_c1_erk.mes", "Restored script is aft_1009_c1_erk.mes");
        runner.set_variable(99, 20, 1);
        runner.draw(-1);
        const std::vector<uint8_t> outgoing = runner.frame();
        for (int param : {4, 5}) {
            CHECK(runner.start_dc2ty_title_exit(outgoing, param),
                  "DC2FL transition 0x0D(14," + std::to_string(param) + ") starts");
            runner.update_classic_menu_exit(400);
            std::vector<uint8_t> mid;
            runner.draw_classic_menu_exit(&mid);
            CHECK(mid != outgoing, "DC2FL transition 0x0D(14," + std::to_string(param) + ") visibly animates frame");
            runner.update_classic_menu_exit(5000);
        }
    }

    // 5. Story script execution + VOICE.DAT playback
    dc4scene::SceneRunner story(data_dir);
    story.set_audio(nullptr, &voices);
    std::string observed_voice;
    story.set_observer([&](const dc4::MesCommand& raw, const std::string&) {
        const auto c = dc4::mes_engine_command(raw);
        if (c.opcode() == dc4::Opcode::VOICE && !c.str.empty() && c.str != "-" && observed_voice.empty()) {
            observed_voice = c.str;
        }
    });
    CHECK(story.load_ui_script(data_dir + "/MES/" + menu.scene_ui_script()),
          "load story UI script start.mes: " + story.last_error());
    CHECK(story.load_script(data_dir + "/MES/aft_0000_a1_ais.mes"),
          "load story aft_0000_a1_ais.mes: " + story.last_error());
    for (int step = 0; step < 120 && !story.scene_ended() && observed_voice.empty(); ++step) {
        if (!story.pending_movie().empty()) story.finish_movie();
        if (story.waiting_for_time()) story.finish_script_wait();
        story.advance_to_next_text();
    }
    CHECK(!observed_voice.empty() && voices.find(observed_voice) != nullptr,
          "story script triggers VOICE.DAT voice line: " + observed_voice);

    // 6. Native in-game Back / Sidemenu (advmenu.mes): normal (with Save/Load) vs Scene Replay (without Save/Load)
    story.set_font(&font);
    CHECK(story.save_load_allowed(), "normal gameplay allows Save/Load");
    CHECK(story.set_sidebar_visible(true), "normal gameplay opens native advmenu sidebar");
    auto hit_sidebar = [&](int x800, int y600) -> std::string {
        const std::string* h = story.hit_test(160 + int(x800 * 1.2), int(y600 * 1.2));
        return h ? *h : std::string{};
    };
    CHECK(hit_sidebar(674, 89) == ":sidebarwin", "normal sidebar row 1 is Win/Full");
    CHECK(hit_sidebar(674, 119) == ":ds", "normal sidebar row 2 is Save");
    CHECK(hit_sidebar(674, 149) == ":dl", "normal sidebar row 3 is Load");
    CHECK(hit_sidebar(674, 179) == ":option", "normal sidebar row 4 is Config");
    CHECK(hit_sidebar(674, 209) == ":aatitle", "normal sidebar row 5 is Title");
    CHECK(hit_sidebar(674, 238) == ":sidebarclose", "normal sidebar row 6 is Return");
    if (!dump_dir.empty()) {
        story.draw(-1);
        dump_rgba_ppm(dump_dir, "10_sidebar_normal", story.frame());
    }
    story.set_sidebar_visible(false);

    // Switch to Scene Replay (9[7] = 1) -> sidebar must switch to kaiso_menu without Save/Load
    menu.initialize_scene(story, true);
    CHECK(!story.save_load_allowed(), "Scene Replay disables Save/Load");
    CHECK(story.set_sidebar_visible(true), "Scene Replay opens kaiso_menu sidebar");
    CHECK(hit_sidebar(674, 89) == ":sidebarwin", "replay sidebar row 1 is Win/Full");
    CHECK(hit_sidebar(674, 119) == ":option", "replay sidebar row 2 is Config (no Save/Load)");
    CHECK(hit_sidebar(674, 149) == ":aatitle", "replay sidebar row 3 is Title");
    CHECK(hit_sidebar(674, 179) == ":sidebarclose", "replay sidebar row 4 is Return");
    CHECK(hit_sidebar(674, 209).empty() && hit_sidebar(674, 238).empty(),
          "replay sidebar has no Save/Load rows below Return");
    if (!dump_dir.empty()) {
        story.draw(-1);
        dump_rgba_ppm(dump_dir, "11_sidebar_replay", story.frame());
    }
    story.set_sidebar_visible(false);
}
} // namespace

int main(int argc, char** argv) {
    verify_synthetic_dc2fl_dialect();
    const std::string data_dir = find_dc2fl_data();
    if (data_dir.empty()) {
        std::cout << "PASS: synthetic DC2FL checks (set DC2FL_DATA for real-asset checks)\n";
        return 0;
    }
    const std::string font_path = argc > 1 ? argv[1] : "";
    const std::string dump_dir = argc > 2 ? argv[2] : "";
    verify_real_dc2fl(data_dir, font_path, dump_dir);
    std::cout << "PASS: DC2FL menu, scrollbar, VOICE.DAT, and save checks\n";
    return 0;
}
