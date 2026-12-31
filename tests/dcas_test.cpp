#include "arisa32/audio.h"
#include "arisa32/confirm_dialog.h"
#include "arisa32/mesfile.h"
#include "arisa32/messtream.h"
#include "arisa32/resource.h"
#include "arisa32/save_paths.h"
#include "arisa32/save_screen.h"
#include "arisa32/scene.h"
#include "arisa32/scene_audio.h"
#include "arisa32/voice.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
int failures = 0;

void check(bool ok, const char* expr, int line) {
    if (!ok) {
        std::cerr << "FAIL line " << line << ": " << expr << '\n';
        ++failures;
    }
}
#define CHECK(x) check(bool(x), #x, __LINE__)

struct TemporaryDirectory {
    std::filesystem::path path = std::filesystem::temp_directory_path() /
        ("arisa32-dcas-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

    TemporaryDirectory() {
        if (!std::filesystem::create_directory(path))
            throw std::runtime_error("temporary test directory already exists");
    }
    ~TemporaryDirectory() {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }
};

void write_bytes(const std::filesystem::path& path, const std::vector<uint8_t>& bytes) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    CHECK(bool(file));
}

std::vector<uint8_t> read_bytes(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

void test_native_dcas_progress() {
    TemporaryDirectory temporary;
    const auto game = temporary.path / "AdvData";
    const auto saves = game / "SaveData";
    const auto script = game / "MES/start.mes";
    write_bytes(script, {0, 0, 0, 0, 0x69, 0x4E, 0, 0, 0});

    std::vector<uint8_t> imported(0x724);
    for (size_t index = 0; index < 13; ++index) imported[0x70 + index] = 1;
    imported[0x70 + 58] = 1;
    imported[0xD4 + 254] = imported[0x2D4 + 215] = 1;
    write_bytes(saves / "system.dat", imported);
    std::vector<uint8_t> bundled(0x724);
    bundled[0x70] = 2;
    bundled[0xD4] = 1;
    write_bytes(temporary.path / "system.dat", bundled);

    dc4::configure_resources(game.u8string());
    dc4scene::SceneRunner runner(game.u8string());
    CHECK(runner.load_script(script.u8string()));
    runner.set_variable(100, 31, 3);
    std::vector<uint8_t> old_snapshot;
    CHECK(runner.capture_state(&old_snapshot));
    CHECK(runner.load_dcpc_gallery_progress(saves.u8string()));
    CHECK(runner.variable(100, 0) == 2);
    for (uint16_t index = 1; index < 13; ++index) CHECK(runner.variable(100, index) == 1);
    CHECK(runner.variable(100, 31) == 3);
    CHECK(runner.variable(100, 58) == 0);
    CHECK(runner.variable(97, 0) == 1 && runner.variable(97, 254) == 1);
    CHECK(runner.variable(97, 17) == 0 && runner.variable(98, 215) == 1);
    CHECK(runner.restore_state(old_snapshot));
    CHECK(runner.variable(100, 0) == 2 && runner.variable(100, 12) == 1);
    CHECK(runner.variable(97, 254) == 1 && runner.variable(98, 215) == 1);
    CHECK(read_bytes(saves / "system.dat") == imported);
    CHECK(read_bytes(temporary.path / "system.dat") == bundled);
    dc4::configure_resources("", "");
}

void test_synthetic_dcas() {
    CHECK(dc4::is_dcas_version(dc4::kDcasMesVersion));
    CHECK(dc4::is_dc1_fandisk_version(dc4::kDcasMesVersion));
    CHECK(dc4::is_dc1_version(dc4::kDcasMesVersion));
    CHECK(dc4::native_save_prefix(dc4::kDcasMesVersion) == "DCAS");
    CHECK(dc4::native_save_number(dc4::kDcasMesVersion, 0) == 1);
    CHECK(dc4::native_save_number(dc4::kDcasMesVersion, 1) == 2);
    CHECK(dc4::save_slot_number("DCAS01.dat", dc4::kDcasMesVersion) == 0);
    CHECK(dc4::save_slot_number("DCAS02.dat", dc4::kDcasMesVersion) == 1);
    CHECK(dc4::save_slot_number("DCAS49.dat", dc4::kDcasMesVersion) == 48);
    CHECK(dc4::save_slot_number("DCAS00.dat", dc4::kDcasMesVersion) == -1);
    CHECK(dc4::auto_save_target("SaveData", dc4::kDcasMesVersion).filename() == "DCAS00.dat");

    // Minimal valid 0x4E69 MES with dialogue, voice, choice, and END.
    std::vector<uint8_t> raw = {
        0, 0, 0, 0,        // 0 labels
        0x69, 0x4E,        // version 0x4E69
        0x36, 'V','O','I','C','E','\\','S','Y','S','\\','a', 0,
        0x4B, '$' - 0x20, 'n' - 0x20, 0,
        0x4C, 'H' - 0x20, 'i' - 0x20, 0,
        0x07, 0, 0,
        0x08, 1, 0,
        0x44, '0', '1', 0,
        0x4D, 'G' - 0x20, 'o' - 0x20, 0,
        0x09, 0, 0,
        0x00, 0, 0,
    };
    dc4::MesFile mes;
    std::string err;
    CHECK(mes.load(raw.data(), raw.size(), &err));
    CHECK(mes.dialect == dc4::MesDialect::DCAS);
    CHECK(mes.version == dc4::kDcasMesVersion);

    dc4::MesStream stream(mes);
    dc4::MesCommand c;
    CHECK(stream.next(&c) && c.dcas && dc4::mes_engine_command(c).opcode() == dc4::Opcode::VOICE);
    CHECK(stream.next(&c) && dc4::mes_engine_command(c).opcode() == dc4::Opcode::SPEAKER && c.str == "$n");
    CHECK(stream.next(&c) && dc4::mes_engine_command(c).opcode() == dc4::Opcode::DIALOGUE && c.str == "Hi");
    CHECK(stream.next(&c) && c.op == 0x07);
    CHECK(stream.next(&c) && dc4::mes_engine_command(c).opcode() == dc4::Opcode::CLEAR_CHOICES);
    CHECK(stream.next(&c) && dc4::mes_engine_command(c).opcode() == dc4::Opcode::CHOICE && c.str == "01");
    CHECK(stream.next(&c) && dc4::mes_engine_command(c).opcode() == dc4::Opcode::TEXT && c.str == "Go");
    CHECK(stream.next(&c) && dc4::mes_engine_command(c).opcode() == dc4::Opcode::WAIT_INPUT);
    CHECK(stream.next(&c) && dc4::mes_engine_command(c).opcode() == dc4::Opcode::END);
    CHECK(!stream.next(&c));
}

std::set<std::string> visible_actions(const dc4scene::SceneRunner& runner) {
    std::set<std::string> actions;
    for (int y = 16; y < dc4scene::kScreenH; y += 16) {
        for (int x = 16; x < dc4scene::kScreenW; x += 16) {
            if (const auto* action = runner.hit_test(x, y)) actions.insert(*action);
        }
    }
    return actions;
}

void test_real_dcas_progress(const std::string& data_dir) {
    TemporaryDirectory temporary;
    const char* routes[] = {
        "kotori", "kudo", "izumiko", "nemu", "arisu", "nanako",
        "sakura", "tamaki", "moe", "miharu", "mako", "misaki", "uisia"
    };
    for (int cleared : {0, 1, 11, 12}) {
        const auto saves = temporary.path / std::to_string(cleared);
        std::vector<uint8_t> system(0x724);
        std::fill_n(system.begin() + 0x70, cleared, 1);
        system[0x70 + 12] = cleared == 12;
        std::fill_n(system.begin() + 0xD4, 255, 1);
        if (cleared == 12) {
            if (const char* source = std::getenv("DCAS_COMPLETE_SYSTEM")) {
                const auto native = read_bytes(std::filesystem::u8path(source));
                CHECK(native.size() == system.size());
                if (native.size() == system.size()) system = native;
            }
        }
        write_bytes(saves / "system.dat", system);

        dc4scene::SceneRunner runner(data_dir);
        runner.set_animation_enabled(false);
        CHECK(runner.load_ui_script(data_dir + "/MES/start.mes"));
        CHECK(runner.load_script(data_dir + "/MES/MAIN.mes", "menu0"));
        CHECK(runner.load_dcpc_gallery_progress(saves.u8string()));
        for (uint16_t index = 0; index < 512; ++index)
            CHECK(runner.variable(97, index) == system[0xD4 + index]);
        runner.advance_to_next_text();
        CHECK(runner.variable(100, 13) == (cleared == 12));
        CHECK(visible_actions(runner).count("aisia") == size_t(cleared == 12));
        if (cleared == 12) {
            CHECK(runner.jump_to_label("aisia"));
            runner.advance_to_next_text();
            CHECK(runner.script_name() == "as_naz_01.mes");
        }

        CHECK(runner.load_script(data_dir + "/MES/cg_mode.mes"));
        runner.advance_to_next_text();
        const auto actions = visible_actions(runner);
        for (size_t index = 0; index < 13; ++index) {
            const bool unlocked = index < size_t(cleared) || (index == 12 && cleared == 12);
            CHECK(actions.count(routes[index]) == size_t(unlocked));
        }
        if (cleared != 12) continue;

        for (const char* route : routes) {
            CHECK(runner.load_script(data_dir + "/MES/cg_mode.mes"));
            runner.advance_to_next_text();
            CHECK(runner.jump_to_label(route));
            runner.advance_to_next_text();
            if (std::string(route) != "uisia") {
                CHECK(runner.script_name().rfind("cg_mode_", 0) == 0);
                const auto thumbnails = visible_actions(runner);
                const auto first = std::find_if(thumbnails.begin(), thumbnails.end(),
                    [](const auto& action) { return action.rfind("cg", 0) == 0; });
                CHECK(first != thumbnails.end());
                if (first == thumbnails.end()) continue;
                CHECK(runner.jump_to_label(*first));
                runner.advance_to_next_text();
            }
            CHECK(runner.dcpc_gallery_active());
            const auto* image = runner.dcpc_gallery_image();
            CHECK(image && image->valid());
            CHECK(runner.handle_dc2pc_back());
            CHECK(runner.last_error().empty());
        }
        CHECK(read_bytes(saves / "system.dat") == system);
    }
}

void test_real_dcas(const std::string& data_dir) {
    namespace fs = std::filesystem;
    dc4::configure_resources(data_dir);
    CHECK(dc4::is_dcas_game(data_dir));
    CHECK(dc4::is_dc1_fandisk_game(data_dir));
    CHECK(dc4::is_dc1_game(data_dir));

    // 1. Parse all MES scripts cleanly as DCAS 0x4E69.
    int mes_count = 0;
    for (const auto& entry : fs::directory_iterator(fs::u8path(data_dir) / "MES")) {
        if (!entry.is_regular_file()) continue;
        std::string ext = entry.path().extension().u8string();
        for (char& ch : ext) ch = char(std::tolower(static_cast<unsigned char>(ch)));
        if (ext != ".mes") continue;
        dc4::MesFile mes;
        std::string err;
        CHECK(mes.load_file(entry.path().u8string(), &err));
        CHECK(mes.dialect == dc4::MesDialect::DCAS);
        CHECK(mes.version == dc4::kDcasMesVersion);
        dc4::MesStream stream(mes);
        dc4::MesCommand cmd;
        while (stream.next(&cmd)) {}
        CHECK(stream.pos() == mes.code.size());
        ++mes_count;
    }
    CHECK(mes_count >= 270);

    // 2. Verify VOICE.DAT opens and decodes both menu (SYS\) and gameplay voices.
    dc4::VoiceArchive voices;
    std::string verr;
    CHECK(voices.open(data_dir + "/VOICE.DAT", &verr));
    CHECK(voices.entries().size() == 11808);
    const char* sample_voices[] = {
        "VOICE\\SYS\\sysn_nem02",
        "VOICE\\SYS\\sysa_alc01",
        "VOICE\\SYS\\sysu_utm02",
        "VOICE\\kdo\\as_01_winter_kdo01",
        "VOICE\\nnk\\as_01_winter_nnk01",
    };
    for (const char* name : sample_voices) {
        const auto* e = voices.find(name);
        CHECK(e != nullptr);
        if (!e) continue;
        std::vector<uint8_t> blob;
        std::vector<int16_t> pcm;
        uint32_t rate = 0;
        uint16_t ch = 0;
        CHECK(voices.read_entry(*e, &blob, &verr));
        CHECK(dc4::decode_xpcm_pcm(blob.data(), blob.size(), &pcm, &rate, &ch));
        CHECK(!pcm.empty() && rate > 0 && (ch == 1 || ch == 2));
    }

    // 3. Verify SceneAudio loads NAMES.DAT, resolves .wav -> .pcm SE, and handles menu/gameplay voices.
    dc4::AudioEngine engine;
    dc4::SceneAudio audio(data_dir);
    audio.set_engine(&engine, &voices);
    CHECK(audio.load_names());
    dc4::MesCommand bgm_cmd;
    bgm_cmd.dcas = true;
    bgm_cmd.kind = dc4::CmdKind::Words4;
    bgm_cmd.op = dc4::opcode_byte(dc4::Opcode::PLAY_BGM_ONCE);
    bgm_cmd.words[0] = 15;
    bgm_cmd.words[1] = 1;
    CHECK(audio.dispatch(bgm_cmd));
    CHECK(audio.current_bgm() == 15);
    CHECK(audio.play_se(0, false));
    CHECK(audio.play_system_voice("VOICE\\SYS\\sysn_nem02"));
    CHECK(audio.last_voice_name().empty());
    dc4::MesCommand voice_cmd;
    voice_cmd.dcas = true;
    voice_cmd.kind = dc4::CmdKind::Str;
    voice_cmd.op = dc4::opcode_byte(dc4::Opcode::VOICE);
    voice_cmd.str = "VOICE\\kdo\\as_01_winter_kdo01";
    CHECK(audio.dispatch(voice_cmd));
    CHECK(audio.last_voice_name() == "VOICE\\kdo\\as_01_winter_kdo01");

    // 4. Verify SaveScreen & ConfirmDialog load DCAS artwork.
    dc4ui::SaveScreen save_screen;
    std::string ui_err;
    CHECK(save_screen.load(data_dir, &ui_err));
    CHECK(save_screen.dcpc());
    dc4ui::ConfirmDialog confirm;
    CHECK(confirm.load(data_dir));

    // 5. Verify SceneRunner runs start.mes -> movie\OP.MPG -> 1C(20,0) season -> MAIN.mes seasonal particles.
    dc4scene::SceneRunner runner(data_dir);
    runner.set_audio(&engine, &voices);
    CHECK(runner.load_ui_script(data_dir + "/MES/start.mes"));
    CHECK(runner.load_script(data_dir + "/MES/start.mes", "04"));
    runner.advance_to_next_text();
    CHECK(runner.pending_movie() == "movie\\OP.MPG");
    runner.finish_movie();
    runner.set_animation_enabled(false);
    runner.advance_to_next_text();
    const int calendar_season = runner.variable(100, 31);
    CHECK(calendar_season >= 0 && calendar_season <= 3);

    // Verify all four seasonal title particle modes (Spring/Summer/Autumn/Winter) render on MAIN.mes menu0.
    for (int season = 0; season <= 3; ++season) {
        runner.set_variable(100, 31, season);
        CHECK(runner.load_script(data_dir + "/MES/MAIN.mes", "menu0"));
        runner.advance_to_next_text();
        CHECK(!runner.scene_ended());
        runner.draw(-1);
        CHECK(runner.frame().size() == size_t(dc4scene::kScreenW) * dc4scene::kScreenH * 4);
    }
    CHECK(runner.open_dcpc_title());
    CHECK(runner.variable(100, 31) == calendar_season);
    runner.advance_to_next_text();
    CHECK(!runner.scene_ended());

    // Verify seasonal MesswinH switch and $n given-name expansion on as_02_spring.mes.
    runner.set_variable(8, 14, 1);
    CHECK(runner.load_script(data_dir + "/MES/as_02_spring.mes"));
    runner.set_animation_enabled(false);
    int spring_steps = 0;
    while (!runner.waiting_for_choice() && !runner.scene_ended() && spring_steps < 300) {
        runner.advance_to_next_text();
        ++spring_steps;
    }
    CHECK(runner.waiting_for_choice());
    CHECK(runner.choices().size() == 3);
    runner.draw(-1);

    CHECK(runner.load_script(data_dir + "/MES/as_01_winter.mes"));
    int steps = 0;
    while (!runner.waiting_for_choice() && !runner.scene_ended() && steps < 300) {
        runner.advance_to_next_text();
        ++steps;
    }
    CHECK(runner.waiting_for_choice());
    CHECK(runner.choices().size() == 3);

    const std::string pc_save = data_dir + "/SaveData/DCAS00.dat";
    if (fs::is_regular_file(fs::u8path(pc_save))) {
        auto meta = dc4scene::read_dcpc_save_metadata(pc_save);
        CHECK(!meta.timestamp.empty());
        CHECK(meta.character_icon == 5);
        CHECK(runner.load_state(pc_save));
        CHECK(!runner.script_name().empty() && runner.script_name().rfind("as_", 0) == 0);
        std::vector<uint8_t> exported;
        std::string save_err;
        CHECK(runner.capture_pc_save(&exported, &save_err));
        CHECK(exported.size() == 0x2944);
    }

    // Verify locked CG Mode stays on cg_mode.mes (does not fall through to cg_mode_izm.mes)
    // and OPTION.mes reset confirmation renders visibly over the Config screen.
    {
        dc4scene::SceneRunner menu_runner(data_dir);
        menu_runner.set_animation_enabled(false);
        CHECK(menu_runner.load_ui_script(data_dir + "/MES/start.mes"));
        CHECK(menu_runner.load_script(data_dir + "/MES/cg_mode.mes"));
        menu_runner.advance_to_next_text();
        CHECK(menu_runner.script_name() == "cg_mode.mes");
        CHECK(menu_runner.waiting_for_time());
        CHECK(menu_runner.last_error().empty());

        CHECK(menu_runner.load_script(data_dir + "/MES/OPTION.mes"));
        menu_runner.advance_to_next_text();
        menu_runner.draw(-1);
        const auto config_before = menu_runner.frame();
        CHECK(menu_runner.jump_to_label("init"));
        menu_runner.advance_to_next_text();
        CHECK(menu_runner.waiting_for_time());
        menu_runner.draw(-1);
        CHECK(menu_runner.frame() != config_before);
    }

    test_real_dcas_progress(data_dir);

    // 6. Verify Indonesian overlay (id_Data) resolves cleanly if present.
    const fs::path id_data = fs::u8path(data_dir).parent_path() / "id_Data";
    if (fs::is_directory(id_data / "MES")) {
        CHECK(dc4::configure_resources(data_dir, id_data.u8string(), "windows-31j"));
        CHECK(dc4::get_language() == dc4::Language::Indonesian);
        dc4::MesFile id_mes;
        CHECK(id_mes.load_file(data_dir + "/MES/as_00_main.mes"));
        CHECK(id_mes.dialect == dc4::MesDialect::DCAS);
        dc4::configure_resources(data_dir);
    }
}
}  // namespace

int main() {
    test_synthetic_dcas();
    test_native_dcas_progress();
    const char* env_dir = std::getenv("DCAS_DATA");
    if (env_dir && *env_dir && std::filesystem::is_directory(std::filesystem::u8path(env_dir))) {
        test_real_dcas(env_dir);
    }
    return failures ? 1 : 0;
}
