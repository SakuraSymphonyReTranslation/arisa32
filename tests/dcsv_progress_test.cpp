#include "arisa32/scene.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;
namespace {
int failures = 0;
void check(bool value, const char* expression, int line) {
    if (!value) {
        std::cerr << line << ": " << expression << '\n';
        ++failures;
    }
}
#define CHECK(value) check(bool(value), #value, __LINE__)
constexpr std::array<uint16_t, 19> kInterviewRequirements{
    0, 1, 2, 3, 4, 5, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24
};

void write_file(const fs::path& path, const std::vector<uint8_t>& bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    if (!out) throw std::runtime_error("cannot write fixture");
}

std::vector<uint8_t> read_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot read test input");
    return {std::istreambuf_iterator<char>(in), {}};
}

void write_story(const fs::path& path, uint16_t version,
                 const std::vector<uint16_t>& clears = {}) {
    std::vector<uint8_t> bytes{1, 0, 0, 0, 5, 0, 0, 0,
        uint8_t(version), uint8_t(version >> 8), 0x03, 0, 0};
    const bool dcpc = version == 0x2163;
    bytes.insert(bytes.end(), {uint8_t(dcpc ? 0x4C : 0x4F),
        uint8_t(dcpc ? ('A' ^ 0xFF) : ('A' - 0x20)), 0, 0x07, 0, 0});
    for (auto index : clears) {
        bytes.push_back(dcpc ? 0x58 : 0x5F);
        for (uint16_t word : {uint16_t(100), index, uint16_t(1), uint16_t(1)}) {
            bytes.push_back(uint8_t(word));
            bytes.push_back(uint8_t(word >> 8));
        }
    }
    if (!clears.empty()) {
        if (dcpc) bytes.push_back(0x36);
        else bytes.insert(bytes.end(), {0x31, 1});
        const std::string target = "checkpoint";
        bytes.insert(bytes.end(), target.begin(), target.end());
        bytes.push_back(0);
    }
    bytes.insert(bytes.end(), {0, 0, 0});
    write_file(path, bytes);
}

void native_system_import(const fs::path& root) {
    const auto data = root / "AdvData";
    const auto saves = data / "SaveData";
    const auto script = data / "MES/checkpoint.mes";
    write_story(script, dc4::kDcsvMesVersion);
    std::vector<uint8_t> system(0x714);
    for (auto index : kInterviewRequirements) system[0x70 + index] = 1;
    system[0x70 + 11] = 1;
    system[0x70 + 18] = 2;
    system[0x70 + 24] = 2;
    system[0x70 + 85] = 19;
    write_file(saves / "system01.dat", system);

    dc4scene::SceneRunner scene(data.string());
    CHECK(scene.load_script(script.string()));
    CHECK(scene.load_dcpc_gallery_progress(saves.string()));
    for (auto index : kInterviewRequirements)
        CHECK(scene.variable(100, index) == system[0x70 + index]);
    CHECK(scene.variable(100, 11) == 1);
    CHECK(scene.variable(97, 0) == 0 && scene.variable(98, 0) == 0);
    CHECK(scene.variable(100, 85) == 0);
    CHECK(read_file(saves / "system01.dat") == system);

    system[0x70 + 11] = 0;
    system[0x70 + 23] = 0;
    write_file(saves / "system01.dat", system);
    dc4scene::SceneRunner incomplete(data.string());
    CHECK(incomplete.load_script(script.string()));
    CHECK(incomplete.load_dcpc_gallery_progress(saves.string()));
    CHECK(incomplete.variable(100, 11) == 0 && incomplete.variable(100, 23) == 0);
    CHECK(incomplete.variable(100, 24) == 2);

    system[0xD4] = 2;
    write_file(saves / "system01.dat", system);
    dc4scene::SceneRunner invalid(data.string());
    CHECK(invalid.load_script(script.string()));
    CHECK(invalid.load_dcpc_gallery_progress(saves.string()));
    CHECK(invalid.variable(100, 0) == 0 && invalid.variable(100, 24) == 0);
}

void clear_persistence(const fs::path& root) {
    const auto data = root / "AdvData";
    const auto saves = data / "SaveData";
    const auto script = data / "MES/checkpoint.mes";
    const auto ending = data / "MES/ending.mes";
    const auto replay = data / "MES/replay.mes";
    const auto autosave = saves / "dcsv00.dat";
    const auto slot = saves / "dcsv03.dat";
    write_story(script, dc4::kDcsvMesVersion);
    write_story(ending, dc4::kDcsvMesVersion, {0, 11, 12, 18, 23});
    write_story(replay, dc4::kDcsvMesVersion, {24});
    const auto play = [](dc4scene::SceneRunner& scene, const fs::path& path) {
        CHECK(scene.load_script(path.string()));
        CHECK(scene.advance_to_next_text() && scene.current_line() == "A");
        CHECK(scene.advance_to_next_text() && scene.current_line() == "A");
        CHECK(scene.script_name() == "checkpoint.mes");
    };
    dc4scene::SceneRunner scene(data.string());
    scene.set_auto_save_path(autosave.string());
    CHECK(scene.load_script(script.string()));
    CHECK(scene.advance_to_next_text());
    CHECK(scene.save_state(slot.string()));
    CHECK(scene.save_state(autosave.string()));
    const auto native = read_file(autosave);
    CHECK(native.size() == 0x292C);
    CHECK(fs::remove(autosave.string() + ".arisa"));
    play(scene, ending);
    CHECK(fs::exists(autosave.string() + ".arisa"));
    play(scene, ending);
    CHECK(scene.variable(100, 18) == 2 && scene.variable(100, 23) == 2);
    scene.set_variable(9, 7, 1);
    play(scene, replay);
    CHECK(scene.variable(100, 24) == 0);
    scene.finish_replay();
    CHECK(read_file(autosave) == native);

    dc4scene::SceneRunner restarted(data.string());
    CHECK(restarted.load_script(script.string()));
    CHECK(restarted.load_dcpc_gallery_progress(saves.string()));
    CHECK(restarted.variable(100, 0) == 2 && restarted.variable(100, 11) == 2);
    CHECK(restarted.variable(100, 18) == 2 && restarted.variable(100, 23) == 2);
    CHECK(restarted.variable(100, 24) == 0);
    CHECK(restarted.load_state(slot.string()));
    CHECK(restarted.variable(100, 18) == 2 && restarted.variable(100, 23) == 2);
}

void other_dialects(const fs::path& root) {
    for (uint32_t version : {0x2163u, dc4::kDcwsMesVersion, dc4::kDcasMesVersion}) {
        const auto data = root / std::to_string(version);
        const auto script = data / "MES/checkpoint.mes";
        const auto next = data / "MES/next.mes";
        write_story(script, version);
        write_story(next, version);
        dc4scene::SceneRunner scene(data.string());
        CHECK(scene.load_script(script.string()));
        for (uint16_t index = 13; index <= 24; ++index) scene.set_variable(100, index, index);
        CHECK(scene.load_script(next.string()));
        for (uint16_t index = 13; index <= 24; ++index)
            CHECK(scene.variable(100, index) == index);
    }
}

bool run_menu(dc4::MesVm& vm) {
    dc4::MesCommand command;
    for (size_t count = 0; count < 10000 && vm.next(&command); ++count)
        if (command.op == 0x0A) return true;
    CHECK(vm.error().empty());
    return false;
}

void original_pc_script(const fs::path& data) {
    dc4::MesFile main;
    CHECK(main.load_file((data / "MES/MAIN.mes").string()));
    CHECK(main.dialect == dc4::MesDialect::DCSV);
    const auto exercise = [&](int missing, int count, bool already_open) {
        dc4::MesVm vm(main);
        for (auto index : kInterviewRequirements)
            if (index != missing) vm.write_variable(100, index, count);
        vm.write_variable(100, 11, already_open ? 1 : 0);
        CHECK(vm.jump("menu0"));
        CHECK(run_menu(vm));
        const bool unlocked = already_open || (missing < 0 && count != 0);
        CHECK((vm.read_variable(100, 11) != 0) == unlocked);
        CHECK(vm.read_variable(97, 0) == 0 && vm.read_variable(98, 0) == 0);
        CHECK(vm.jump("extra"));
        bool interview_hitbox = false;
        dc4::MesCommand command;
        for (size_t n = 0; n < 10000 && vm.next(&command); ++n) {
            if (command.op == 0x52 && command.words[0] == 200 && command.words[1] == 460 &&
                command.words[2] == 600 && command.words[3] == 516) interview_hitbox = true;
            if (command.op == 0x0A) break;
        }
        CHECK(vm.error().empty());
        CHECK(interview_hitbox == unlocked);
    };
    exercise(-1, 0, false);
    for (auto index : kInterviewRequirements) exercise(index, 1, false);
    exercise(-1, 1, false);
    exercise(-1, 2, false);
    exercise(-1, 0, true);
    std::cout << "Original MAIN.mes unlock conditions and Extra hitbox passed\n";
}
}

int main(int argc, char** argv) {
    try {
        const auto root = fs::current_path() / "dcsv-progress-test-data" /
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        native_system_import(root / "native");
        clear_persistence(root / "persistence");
        other_dialects(root / "other-dialects");
        if (argc > 1) original_pc_script(argv[1]);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        ++failures;
    }
    std::cout << (failures ? "DCSV progress FAILED\n" : "DCSV progress passed\n");
    return failures ? 1 : 0;
}
