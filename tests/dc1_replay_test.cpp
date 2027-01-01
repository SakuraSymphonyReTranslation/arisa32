#include "arisa32/scene.h"
#include "arisa32/resource.h"
#include "arisa32/save_paths.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
namespace {
struct TemporaryDirectory {
    fs::path path = fs::temp_directory_path() / ("arisa32-replay-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    ~TemporaryDirectory() { std::error_code error; fs::remove_all(path, error); }
};

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

void seed_progress(dc4scene::SceneRunner& scene, int pattern) {
    for (uint16_t i = 0; i < dc4::kDcpcReplayFlagCount; ++i)
        scene.set_variable(98, i, pattern == 2 || (pattern == 1 && i % 3 == 0));
}

void render_menu(dc4scene::SceneRunner& scene) {
    scene.advance_to_next_text();
    require(scene.last_error().empty(), scene.last_error());
    scene.draw(-1);
}

void verify_script_controls(const fs::path& script, dc4scene::SceneRunner& scene, int pattern) {
    dc4::MesFile mes;
    require(mes.load_file(script.string()), "cannot load replay control reference");
    dc4::MesVm vm(mes);
    for (uint16_t i = 0; i < dc4::kDcpcReplayFlagCount; ++i)
        vm.write_variable(98, i, pattern == 2 || (pattern == 1 && i % 3 == 0));
    struct Control { int x, y, right, bottom; std::string action; };
    std::vector<Control> controls;
    Control pending{};
    bool has_rect = false, waited = false;
    dc4::MesCommand raw;
    for (size_t count = 0; count < 10000 && vm.next(&raw); ++count) {
        const auto command = dc4::mes_engine_command(raw);
        const auto op = command.opcode();
        if (op == dc4::Opcode::WAIT_INPUT || (raw.dcpc && raw.op == 0x0A)) {
            waited = true;
            break;
        }
        if (op == dc4::Opcode::CLEAR_LAYOUT || op == dc4::Opcode::END_CONTROL) {
            controls.clear();
            has_rect = false;
        }
        if (command.kind == dc4::CmdKind::Words4 && op == dc4::Opcode::CONTROL) {
            pending = {160 + int(std::lround(int16_t(command.words[0]) * 1.2f)),
                int(std::lround(int16_t(command.words[1]) * 1.2f)),
                160 + int(std::lround(int16_t(command.words[2]) * 1.2f)),
                int(std::lround(int16_t(command.words[3]) * 1.2f)), {}};
            has_rect = true;
        } else if (has_rect && command.kind == dc4::CmdKind::Str) {
            pending.action = command.str;
            controls.push_back(pending);
            has_rect = false;
        }
    }
    require(waited && vm.error().empty(), script.filename().string() +
            " replay control reference did not reach input wait: " + vm.error());
    for (int y = 20; y < 700; y += 8) {
        for (int x = 160; x < 1120; x += 8) {
            const auto expected = std::find_if(controls.begin(), controls.end(), [&](const Control& control) {
                return !control.action.empty() && x >= control.x && x < control.right &&
                    y >= control.y && y < control.bottom;
            });
            const auto* actual = scene.hit_test(x, y);
            require((actual == nullptr) == (expected == controls.end()) &&
                    (!actual || *actual == expected->action),
                    script.filename().string() + " pattern " + std::to_string(pattern) +
                    " controls differ at " + std::to_string(x) + "," + std::to_string(y) +
                    " actual " + (actual ? *actual : "none") + " expected " +
                    (expected == controls.end() ? "none" : expected->action));
        }
    }
}

fs::path patch_initial_page(const fs::path& script, const fs::path& destination,
                            uint16_t bank, uint16_t index, int page) {
    std::ifstream input(script, std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(input)), {});
    dc4::MesFile mes;
    require(mes.load(bytes.data(), bytes.size()), "cannot parse replay script");
    dc4::MesStream stream(mes);
    dc4::MesCommand command;
    bool patched = false;
    while (stream.next(&command)) {
        const auto operation = dc4::mes_engine_command(command);
        if (operation.opcode() == dc4::Opcode::WAIT_INPUT) break;
        if (operation.opcode() != dc4::Opcode::ASSIGN || command.words[0] != bank ||
            command.words[1] != index) continue;
        const auto offset = mes.code_base + command.pos + 5;
        bytes.at(offset) = uint8_t(page);
        bytes.at(offset + 1) = uint8_t(page >> 8);
        patched = true;
        break;
    }
    require(patched, script.filename().string() + " initial replay page assignment missing");
    fs::create_directories(destination.parent_path());
    std::ofstream output(destination, std::ios::binary);
    output.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    require(bool(output), "cannot create temporary replay reference");
    return destination;
}

void compare_page(dc4scene::SceneRunner& navigated, const fs::path& data,
                  const fs::path& script, const fs::path& temporary, int pattern,
                  uint16_t bank, uint16_t index, int page, dc4scene::FontRenderer& font) {
    const auto reference = patch_initial_page(script, temporary / script.filename(), bank, index, page);
    dc4scene::SceneRunner fresh(data.string());
    fresh.set_font(&font);
    fresh.set_animation_enabled(false);
    require(fresh.load_script(reference.string()), fresh.last_error());
    seed_progress(fresh, pattern);
    render_menu(fresh);
    require(fresh.variable(bank, index) == page, "reference page was reset");
    verify_script_controls(reference, fresh, pattern);
    if (navigated.frame() != fresh.frame()) {
        size_t differences = 0;
        int first_x = -1, first_y = -1;
        for (size_t i = 0; i < fresh.frame().size(); i += 4) {
            if (std::equal(fresh.frame().begin() + i, fresh.frame().begin() + i + 4,
                           navigated.frame().begin() + i)) continue;
            if (!differences++) { first_x = int(i / 4 % 1280); first_y = int(i / 4 / 1280); }
        }
        throw std::runtime_error(script.filename().string() + " pattern " +
            std::to_string(pattern) + " page " + std::to_string(page + 1) +
            " differs from fresh page at " + std::to_string(first_x) + "," +
            std::to_string(first_y) + " pixels " + std::to_string(differences));
    }
    for (int y = 20; y < 700; y += 16) {
        for (int x = 160; x < 1120; x += 16) {
            const auto* actual = navigated.hit_test(x, y);
            const auto* expected = fresh.hit_test(x, y);
            require((actual == nullptr) == (expected == nullptr) && (!actual || *actual == *expected),
                    "replay control differs from fresh page");
        }
    }
}

size_t paged_replay(const fs::path& data, const fs::path& script, const fs::path& temporary,
                    dc4scene::FontRenderer& font) {
    dc4::MesFile mes;
    require(mes.load_file(script.string()), "cannot load original replay");
    const uint16_t bank = mes.dialect == dc4::MesDialect::DCAS ? 8 : 9;
    const uint16_t index = mes.dialect == dc4::MesDialect::DCAS ? 19 : 60;
    size_t checked = 0;
    for (int pattern = 0; pattern < 3; ++pattern) {
        dc4scene::SceneRunner scene(data.string());
        scene.set_font(&font);
        scene.set_animation_enabled(false);
        require(scene.load_script(script.string()), scene.last_error());
        seed_progress(scene, pattern);
        render_menu(scene);
        compare_page(scene, data, script, temporary, pattern, bank, index, 0, font);
        ++checked;
        int last_page = 0;
        for (int page = 1; page < 32; ++page) {
            if (!scene.jump_to_label("next1")) break;
            render_menu(scene);
            if (scene.variable(bank, index) == last_page) break;
            if (scene.variable(bank, index) == 0) {
                compare_page(scene, data, script, temporary, pattern, bank, index, 0, font);
                ++checked;
                require(scene.jump_to_label("prev1"), "previous page label missing");
                render_menu(scene);
                require(scene.variable(bank, index) == last_page, "previous page did not wrap");
                compare_page(scene, data, script, temporary, pattern, bank, index, last_page, font);
                ++checked;
                break;
            }
            require(scene.variable(bank, index) == page, script.filename().string() +
                " unexpected next replay page " + std::to_string(scene.variable(bank, index)));
            compare_page(scene, data, script, temporary, pattern, bank, index, page, font);
            last_page = page;
            ++checked;
        }
        for (int page = last_page - 1; page >= 0; --page) {
            require(scene.jump_to_label("prev1"), "previous page label missing");
            render_menu(scene);
            require(scene.variable(bank, index) == page, "unexpected previous replay page");
            compare_page(scene, data, script, temporary, pattern, bank, index, page, font);
            ++checked;
        }
    }
    return checked;
}

size_t winter_replay(const fs::path& data, const fs::path& script, dc4scene::FontRenderer& font) {
    for (int pattern = 0; pattern < 3; ++pattern) {
        dc4scene::SceneRunner scene(data.string());
        scene.set_font(&font);
        scene.set_animation_enabled(false);
        require(scene.load_script(script.string()), scene.last_error());
        seed_progress(scene, pattern);
        render_menu(scene);
        verify_script_controls(script, scene, pattern);
        const auto original = scene.frame();
        require(scene.jump_to_label("recollectmenu"), "Winter replay entry missing");
        render_menu(scene);
        require(scene.frame() == original, "Winter replay changed after rebuilding");
    }
    return 3;
}
}

int main(int argc, char** argv) {
    try {
        const bool ctest = argc == 4 && std::string(argv[1]) == "--ctest" &&
            std::string(argv[2]) == "--font";
        require(ctest || (argc > 3 && std::string(argv[1]) == "--font"),
                "Usage: dc1_replay_test --font FONT ADV_DATA [ADV_DATA ...]\n"
                "       dc1_replay_test --ctest --font FONT");
        std::vector<fs::path> data_paths;
        if (ctest) {
            for (const char* name : {"DCPC_DATA", "DCWS_DATA", "DCSV_DATA", "DCAS_DATA"}) {
                const char* value = std::getenv(name);
                if (!value) continue;
                require(*value != '\0', std::string(name) + " is empty");
                data_paths.emplace_back(value);
            }
            if (data_paths.empty()) {
                std::cout << "SKIP: set DCPC_DATA, DCWS_DATA, DCSV_DATA or DCAS_DATA "
                             "to an original AdvData directory to test replay scripts\n";
                return 77;
            }
        } else {
            for (int i = 3; i < argc; ++i) data_paths.emplace_back(argv[i]);
        }
        dc4scene::FontRenderer font;
        require(font.load(argv[ctest ? 3 : 2], 0, 22), "cannot load replay reference font");
        TemporaryDirectory temporary;
        size_t scripts = 0, pages = 0;
        for (const auto& data : data_paths) {
            require(fs::is_directory(data / "MES"), "replay MES directory missing: " + data.string());
            dc4::configure_resources(data.string());
            std::vector<fs::path> replay;
            for (const auto& file : fs::directory_iterator(data / "MES")) {
                const auto stem = dc4::save_lower(file.path().stem().string());
                if (stem.rfind("mem_", 0) == 0 || stem.rfind("svmem_", 0) == 0 ||
                    (stem.rfind("recollectmenu", 0) == 0 && stem.size() <= 14)) replay.push_back(file.path());
            }
            std::sort(replay.begin(), replay.end());
            require(!replay.empty(), "no original replay scripts found");
            for (const auto& script : replay) {
                const auto stem = dc4::save_lower(script.stem().string());
                const size_t count = stem.rfind("recollectmenu", 0) == 0
                    ? winter_replay(data, script, font) : paged_replay(data, script, temporary.path, font);
                ++scripts;
                pages += count;
                std::cout << script.filename().string() << " passed " << count << " page states" << std::endl;
            }
        }
        dc4::configure_resources("", "");
        std::cout << "D.C. 1 replay passed " << scripts << " scripts, " << pages << " page states\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
