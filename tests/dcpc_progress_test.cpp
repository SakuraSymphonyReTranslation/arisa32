#include "arisa32/scene.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;
namespace {
void require(bool value, const std::string& message) {
    if (!value) throw std::runtime_error(message);
}

struct TemporaryDirectory {
    const fs::path parent = fs::weakly_canonical(fs::temp_directory_path());
    const fs::path path = parent / ("arisa32-dcpc-progress-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    TemporaryDirectory() { require(fs::create_directory(path), "cannot create test directory"); }
    ~TemporaryDirectory() {
        std::error_code error;
        const auto resolved = fs::weakly_canonical(path, error);
        if (!error && resolved.parent_path() == parent) fs::remove_all(resolved, error);
    }
};

void write_file(const fs::path& path, const std::vector<uint8_t>& bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    output.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    require(bool(output), "cannot write fixture");
}

std::vector<uint8_t> read_file(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    require(bool(input), "cannot read " + path.string());
    return {std::istreambuf_iterator<char>(input), {}};
}

void write_checkpoint(const fs::path& data) {
    write_file(data / "MES/checkpoint.mes", {1, 0, 0, 0, 5, 0, 0, 0, 0x63, 0x21,
        0x03, 0, 0, 0x4C, uint8_t('A' ^ 0xFF), 0, 0x07, 0, 0, 0, 0, 0});
}

void verify_system(dc4scene::SceneRunner& scene, const std::vector<uint8_t>& system) {
    for (uint16_t index = 0; index <= 12; ++index)
        require(scene.variable(100, index) == system[0x70 + index], "route clear missing");
    require(scene.variable(100, 58) == system[0x70 + 58], "Interview flag missing");
    for (uint16_t index : {26, 31, 32})
        require(scene.variable(100, index) == (system[0x70 + index] != 0), "replay route missing");
    for (uint16_t index = 0; index < 512; ++index)
        require(scene.variable(97, index) == system[0xD4 + index], "CG flag changed");
    for (uint16_t index = 0; index < dc4::kDcpcReplayFlagCount; ++index)
        require(scene.variable(98, index) == system[0x2D4 + index], "replay flag changed");
    require(scene.variable(100, 13) == 0 && scene.variable(100, 59) == 0 &&
        scene.variable(100, 85) == 0, "unrelated state imported as progress");
}

void native_system_import(const fs::path& root) {
    const auto data = root / "AdvData";
    const auto saves = root / "imported";
    write_checkpoint(data);
    for (int count : {0, 1, 12, 13}) {
        std::vector<uint8_t> system(0x6D4);
        for (int index = 0; index < count; ++index) system[0x70 + index] = 1;
        if (count == 13) {
            system[0x70] = 4;
            system[0x70 + 58] = 1;
            system[0x70 + 26] = system[0x70 + 31] = system[0x70 + 32] = 1;
            system[0xD4] = system[0xD4 + 9] = 1;
            system[0x2D4] = system[0x2D4 + 722] = 1;
        }
        system[0x70 + 59] = 1;
        system[0x70 + 85] = 18;
        write_file(saves / "system.dat", system);
        dc4scene::SceneRunner scene(data.string());
        require(scene.load_script((data / "MES/checkpoint.mes").string()), "load checkpoint");
        require(scene.load_dcpc_gallery_progress(saves.string()), "load native progress");
        verify_system(scene, system);
        require(read_file(saves / "system.dat") == system, "native system file was changed");
    }
    std::vector<uint8_t> corrupt(0x6D4);
    corrupt[0x70] = corrupt[0x70 + 58] = 1;
    corrupt[0xD4] = 2;
    write_file(saves / "system.dat", corrupt);
    dc4scene::SceneRunner invalid(data.string());
    require(invalid.load_script((data / "MES/checkpoint.mes").string()), "load invalid fixture");
    require(invalid.load_dcpc_gallery_progress(saves.string()), "inspect corrupt system");
    require(invalid.variable(100, 0) == 0 && invalid.variable(100, 58) == 0,
        "invalid system unlocked extras");
    std::cout << "D.C.P.C. native system empty/partial/complete and invalid states passed\n";
}

bool menu_button(dc4::MesVm& vm, const std::string& label, int y, const std::string& target) {
    require(vm.jump(label), "menu label unavailable " + label);
    dc4::MesCommand command;
    bool found = false;
    for (size_t step = 0; step < 10000 && vm.next(&command); ++step) {
        if (command.op == 0x4F && command.words[0] == 304 && command.words[1] == y &&
                command.words[2] == 488 && command.words[3] == y + 40) {
            require(vm.next(&command) && command.op == 0x3B, "button target missing");
            found |= command.str == target;
        }
        if (command.op == 0x0A) {
            require(vm.error().empty(), "menu VM failed");
            return found;
        }
    }
    throw std::runtime_error("menu did not reach a button wait " + label + " " + vm.error());
}

void original_menus(const fs::path& data) {
    dc4::MesFile main;
    require(main.load_file((data / "MES/MAIN.mes").string()), "load original MAIN.mes");
    require(main.dialect == dc4::MesDialect::DCPC, "original MES is not D.C.P.C.");
    for (int missing = -1; missing <= 12; ++missing) {
        for (int count : {1, 2}) {
            dc4::MesVm vm(main);
            for (uint16_t index = 0; index <= 12; ++index)
                vm.write_variable(100, index, index == missing ? 0 : count);
            require(menu_button(vm, "menu0", 440, "d.c.") == (missing < 0),
                "D.C. requirement mismatch for missing " + std::to_string(missing) +
                " and clear value " + std::to_string(count));
        }
    }
    for (int interview : {0, 1, 2}) {
        dc4::MesVm vm(main);
        vm.write_variable(100, 58, interview);
        require(menu_button(vm, "extra", 400, "cv") == (interview != 0), "Interview requirement mismatch");
    }
    std::cout << "D.C.P.C. original menu D.C. and Interview conditions passed (31 states)\n";
}

void original_saves(const fs::path& data, const fs::path& source, const fs::path& destination) {
    const auto system = read_file(source / "system.dat");
    require(system.size() == 0x6D4, "unexpected native system size");
    write_file(destination / "system.dat", system);
    dc4scene::SceneRunner scene(data.string());
    require(scene.load_script((data / "MES/MAIN.mes").string(), "menu0"), "load original title");
    require(scene.load_dcpc_gallery_progress(destination.string()), "load copied original progress");
    verify_system(scene, system);
    require(scene.load_sheets((data / "MES/start.mes").string()), "load original sheets");
    require(scene.load_ui_script((data / "MES/start.mes").string()), "load original UI");
    size_t slots = 0;
    for (const auto& file : fs::directory_iterator(source)) {
        const auto name = file.path().filename().string();
        if (name.rfind("dcpc", 0) != 0 || file.path().extension() != ".dat") continue;
        const auto bytes = read_file(file.path());
        write_file(destination / name, bytes);
        require(scene.load_state((destination / name).string()), "load native PC slot " + name + " " + scene.last_error());
        require(scene.variable(100, 58) == system[0x70 + 58], "loading a PC slot removed Interview");
        require(read_file(file.path()) == bytes && read_file(destination / name) == bytes,
            "loading changed native PC slot");
        ++slots;
    }
    require(slots > 0, "no original PC slots tested");
    require(read_file(source / "system.dat") == system &&
        read_file(destination / "system.dat") == system, "original progress file was changed");
    std::cout << "D.C.P.C. original system and " << slots << " native PC slots passed\n";
}
}

int main(int argc, char** argv) {
    try {
        TemporaryDirectory temporary;
        native_system_import(temporary.path / "synthetic");
        if (argc > 1) original_menus(argv[1]);
        if (argc > 2) original_saves(argv[1], argv[2], temporary.path / "original");
        std::cout << "D.C.P.C. progress regressions passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "D.C.P.C. progress FAILED " << error.what() << '\n';
        return 1;
    }
}
