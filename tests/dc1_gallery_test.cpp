#include "arisa32/names.h"
#include "arisa32/resource.h"
#include "arisa32/scene.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;
namespace {
void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

struct TemporaryDirectory {
    const fs::path parent = fs::weakly_canonical(fs::temp_directory_path());
    const fs::path path = parent / ("arisa32-dc1-gallery-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    TemporaryDirectory() {
        require(fs::create_directory(path), "temporary gallery directory already exists");
    }
    ~TemporaryDirectory() {
        std::error_code error;
        const auto resolved = fs::weakly_canonical(path, error);
        if (!error && resolved.parent_path() == parent) fs::remove_all(resolved, error);
    }
};

void write_bytes(const fs::path& path, const std::vector<uint8_t>& bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    output.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    require(bool(output), "cannot write gallery fixture");
}

std::vector<uint8_t> read_bytes(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    require(bool(input), "cannot read " + path.string());
    return {std::istreambuf_iterator<char>(input), {}};
}

struct Script {
    std::vector<uint8_t> bytes{0, 0, 0, 0, 0x6C, 0x65};
    void pair(uint8_t op, uint8_t first = 0, uint8_t second = 0) {
        bytes.insert(bytes.end(), {op, first, second});
    }
    void string(uint8_t op, const std::string& value) {
        bytes.push_back(op);
        bytes.insert(bytes.end(), value.begin(), value.end());
        bytes.push_back(0);
    }
    void words(uint8_t op, uint16_t a, uint16_t b, uint16_t c, uint16_t d) {
        bytes.push_back(op);
        for (const auto value : {a, b, c, d})
            bytes.insert(bytes.end(), {uint8_t(value), uint8_t(value >> 8)});
    }
};

void write_image(const fs::path& path, uint8_t color) {
    std::vector<uint8_t> bytes{'C', 'R', 'X', 'G', 0, 0, 0, 0,
        8, 0, 8, 0, 1, 0, 0, 0, 0, 0, 0, 0};
    for (int block = 0; block < 24; ++block) {
        bytes.push_back(255);
        bytes.insert(bytes.end(), 8, color);
    }
    write_bytes(path, bytes);
}

void advance(dc4scene::SceneRunner& scene) {
    scene.advance_to_next_text();
    require(scene.last_error().empty(), scene.last_error());
    require(scene.waiting_for_time(), "gallery did not wait for input");
    scene.draw(-1);
}

void check_action(dc4scene::SceneRunner& scene, int x, int y, const std::string& expected) {
    const auto* hit = scene.hit_test(x, y);
    require(hit && *hit == expected, "missing gallery control " + expected);
}

std::vector<uint8_t> image_frame(const fs::path& data, const fs::path& temporary,
                                const std::string& image) {
    Script reference;
    reference.string(0x33, image);
    reference.pair(0x0D);
    reference.pair(0x12, 0, 1);
    reference.pair(0);
    const auto path = temporary / "MES/reference.mes";
    write_bytes(path, reference.bytes);
    dc4scene::SceneRunner scene(data.string());
    scene.set_animation_enabled(false);
    require(scene.load_script(path.string()), scene.last_error());
    advance(scene);
    return scene.frame();
}

void compare_image(dc4scene::SceneRunner& scene, const std::vector<uint8_t>& expected) {
    // Native gallery controls start at y=521 on the 800x600 canvas.
    const size_t end = 620 * dc4scene::kScreenW * 4;
    require(scene.frame().size() >= end && expected.size() >= end &&
        std::equal(scene.frame().begin(), scene.frame().begin() + end, expected.begin()),
        scene.script_name() + " did not display the catalogue image");
}

bool unlocked(size_t id, int pattern) {
    return pattern == 2 || (pattern == 1 && id % 3 == 0);
}

void seed_progress(dc4scene::SceneRunner& scene, size_t count, int pattern) {
    for (size_t id = 0; id < count; ++id)
        scene.set_variable(97, uint16_t(id), unlocked(id, pattern));
}

void check_progress(const dc4scene::SceneRunner& scene, size_t count, int pattern) {
    for (size_t id = 0; id < count; ++id)
        require(scene.variable(97, uint16_t(id)) == int(unlocked(id, pattern)),
            scene.script_name() + " changed CG progress at " + std::to_string(id));
}

struct Control {
    int x, y, right, bottom;
    std::string action;
};

std::vector<Control> original_controls(const dc4::MesFile& mes, size_t count, int pattern) {
    dc4::MesVm vm(mes);
    for (size_t id = 0; id < count; ++id)
        vm.write_variable(97, uint16_t(id), unlocked(id, pattern));
    std::vector<Control> controls;
    Control pending{};
    bool has_rect = false, waited = false;
    dc4::MesCommand raw;
    for (size_t step = 0; step < 10000 && vm.next(&raw); ++step) {
        const auto command = dc4::mes_engine_command(raw);
        const auto op = command.opcode();
        if (op == dc4::Opcode::WAIT_INPUT || (raw.dc1() && raw.op == 0x0A)) {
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
            continue;
        }
        if (!has_rect || command.kind != dc4::CmdKind::Str) continue;
        pending.action = command.str;
        controls.push_back(pending);
        has_rect = false;
    }
    require(waited && vm.error().empty(), "original gallery controls did not reach input wait");
    return controls;
}

void original_gallery_menus(const fs::path& data, size_t count) {
    size_t states = 0;
    size_t story_controls[3]{};
    for (const char* name : {"cg_white1", "cg_white2", "cg_user1", "cg_user2",
                            "cg_user3", "cg_gest", "cgmode1"}) {
        const auto path = data / "MES" / (std::string(name) + ".mes");
        dc4::MesFile mes;
        require(mes.load_file(path.string()), "cannot load " + path.string());
        for (int pattern = 0; pattern < 3; ++pattern) {
            dc4scene::SceneRunner scene(data.string());
            scene.set_animation_enabled(false);
            require(scene.load_script(path.string()), scene.last_error());
            seed_progress(scene, count, pattern);
            advance(scene);
            const auto controls = original_controls(mes, count, pattern);
            if (std::string(name).rfind("cg_white", 0) == 0) {
                story_controls[pattern] += std::count_if(controls.begin(), controls.end(),
                    [](const Control& control) { return control.action.rfind("kabe", 0) == 0; });
            }
            for (int y = 20; y < 700; y += 8) {
                for (int x = 160; x < 1120; x += 8) {
                    const auto expected = std::find_if(controls.begin(), controls.end(),
                        [&](const Control& control) {
                            return !control.action.empty() && x >= control.x && x < control.right &&
                                y >= control.y && y < control.bottom;
                        });
                    const auto* actual = scene.hit_test(x, y);
                    require((actual == nullptr) == (expected == controls.end()) &&
                        (!actual || *actual == expected->action),
                        std::string(name) + " gallery controls differ for pattern " +
                        std::to_string(pattern));
                }
            }
            check_progress(scene, count, pattern);
            ++states;
        }
    }
    size_t partial = 0;
    for (size_t id = 0; id < count; ++id) partial += unlocked(id, 1);
    require(story_controls[0] == 0 && story_controls[1] == partial &&
        story_controls[2] == count, "story CG menus do not follow per-image progress");
    std::cout << "White Season original gallery menu states checked " << states << '\n';
    std::cout << "White Season story CG controls empty/partial/full " << story_controls[0] << '/'
        << story_controls[1] << '/' << story_controls[2] << '\n';
}

void original_gallery_navigation(const fs::path& data, const fs::path& temporary,
                                 const dc4::GameNames& names) {
    for (int pattern : {1, 2}) {
        dc4scene::SceneRunner scene(data.string());
        scene.set_animation_enabled(false);
        require(scene.load_script((data / "MES/kabew.mes").string(), "CG01"), scene.last_error());
        seed_progress(scene, names.cg.size(), pattern);
        advance(scene);
        const std::pair<const char*, size_t> actions[] = {
            {"prev2", pattern == 1 ? 57u : 59u}, {"next1", 0},
            {"next2", pattern == 1 ? 12u : 10u}, {"prev1", 0}};
        for (const auto& [action, expected] : actions) {
            require(scene.jump_to_label(action), std::string("missing gallery action ") + action);
            advance(scene);
            require(scene.variable(5, 0) == int(expected + 1),
                std::string(action) + " did not skip locked CGs or wrap as scripted");
            compare_image(scene, image_frame(data, temporary, names.cg.at(expected)));
            check_progress(scene, names.cg.size(), pattern);
        }
        require(scene.jump_to_label("return"), "missing gallery return action");
        advance(scene);
        require(scene.script_name() == "cg_white1.mes", "viewer returned to the wrong CG page");
        check_progress(scene, names.cg.size(), pattern);
    }
    std::cout << "White Season original viewer navigation passed for partial/full progress\n";
}

void synthetic_gallery(const fs::path& data) {
    write_image(data / "GRP/system/titleback.crx", 32);
    write_image(data / "GRP/cg/first.crx", 128);
    write_image(data / "GRP/cg/second.crx", 224);
    std::vector<uint8_t> names(784 + 2 * 128 + 4);
    names[0] = 6;
    names[780] = 2;
    const std::string first = "cg/first", second = "cg/second";
    std::copy(first.begin(), first.end(), names.begin() + 784);
    std::copy(second.begin(), second.end(), names.begin() + 912);
    write_bytes(data / "DAT/names.dat", names);

    Script script;
    script.string(0x33, "system/titleback");
    script.string(0x33, "*0");
    script.pair(0x0D);
    script.string(0x38, "kabemenu");
    script.pair(0x21);
    script.words(0x52, 370, 566, 417, 598);
    script.string(0x3D, "next1");
    script.string(0x3E, "clsmenu");
    script.pair(0x0A);
    script.string(0x38, "next1");
    script.string(0x33, "*1");
    script.pair(0x0D);
    script.string(0x3D, "kabemenu");
    script.string(0x38, "clsmenu");
    script.pair(0x21);
    script.pair(0x12, 0, 1);
    script.string(0x3D, "kabemenu");
    script.pair(0);

    require(dc4::configure_resources(data.string()), "cannot configure gallery fixture");
    const auto first_image = image_frame(data, data, first);
    const auto second_image = image_frame(data, data, second);
    for (const char* name : {"kabew.mes", "KABEG.MES", "kabe.mes", "cg_test.mes"}) {
        const auto path = data / "MES" / name;
        write_bytes(path, script.bytes);
        dc4scene::SceneRunner scene(data.string());
        scene.set_animation_enabled(false);
        require(scene.load_script(path.string()), scene.last_error());
        scene.set_variable(97, 0, 1);
        scene.set_variable(97, 1, 1);
        advance(scene);
        require(!scene.dcpc_gallery_active(), "native toolbar was replaced by a tap-through viewer");
        compare_image(scene, first_image);
        const auto first_frame = scene.frame();
        check_action(scene, 620, 690, "next1");
        require(scene.jump_to_label("next1"), "cannot activate next gallery image");
        advance(scene);
        require(scene.frame() != first_frame, "next gallery image did not change");
        compare_image(scene, second_image);
        require(scene.handle_dc2pc_back(), "cannot hide gallery toolbar");
        advance(scene);
        require(!scene.hit_test(620, 690), "hidden gallery toolbar still accepts clicks");
        scene.finish_script_wait();
        advance(scene);
        check_action(scene, 620, 690, "next1");
        require(scene.variable(97, 0) == 1 && scene.variable(97, 1) == 1,
            "gallery changed unlocked flags");
        require(scene.variable(97, 2) == 0, "gallery unlocked an unseen CG");
    }

    for (const std::string reference : {"*0", "*2", "*", "*invalid"}) {
        Script locked;
        locked.string(0x33, "system/titleback");
        locked.string(0x33, reference);
        locked.pair(0x0D);
        locked.pair(0x12, 0, 1);
        locked.pair(0);
        const auto path = data / "MES/kabew.mes";
        write_bytes(path, locked.bytes);
        dc4scene::SceneRunner scene(data.string());
        scene.set_animation_enabled(false);
        require(scene.load_script(path.string()), scene.last_error());
        advance(scene);
        require(scene.variable(97, 0) == 0, "invalid gallery reference changed progress");
        require(scene.frame() != first_image, "locked gallery image was displayed");
    }
    dc4::configure_resources("", "");
}

void original_white_season(const fs::path& data, const fs::path& temporary) {
    require(dc4::configure_resources(data.string()), "cannot configure White Season");
    dc4::GameNames names;
    require(dc4::decode_game_names(read_bytes(data / "DAT/names.dat"), &names),
        "cannot decode White Season CG catalogue");
    original_gallery_menus(data, names.cg.size());
    size_t count = 0;
    for (const char* script : {"kabew", "kabeg", "kabe"}) {
        dc4::MesFile mes;
        const auto path = data / "MES" / (std::string(script) + ".mes");
        require(mes.load_file(path.string()), "cannot load " + path.string());
        dc4::MesStream stream(mes);
        dc4::MesCommand command;
        std::string label;
        while (stream.next(&command)) {
            if (command.op == 0x38) label = command.str;
            if (command.op != 0x33 || command.str.empty() || label.rfind("CG", 0) != 0) continue;
            const bool catalogue_image = command.str.front() == '*';
            const auto id = catalogue_image ? size_t(std::stoul(command.str.substr(1))) : 0;
            require(!catalogue_image || id < names.cg.size(),
                "CG reference outside White Season catalogue");
            dc4scene::SceneRunner scene(data.string());
            scene.set_animation_enabled(false);
            require(scene.load_script(path.string(), label), scene.last_error());
            if (catalogue_image) scene.set_variable(97, uint16_t(id), 1);
            advance(scene);
            const auto expected = image_frame(data, temporary,
                catalogue_image ? names.cg[id] : command.str);
            compare_image(scene, expected);
            require(!scene.dcpc_gallery_active(), "White Season toolbar was replaced");
            check_action(scene, 620, 690, "prev1");
            check_action(scene, 770, 690, "next2");
            check_action(scene, 1000, 640, "return");
            require(scene.handle_dc2pc_back(), "cannot hide original gallery toolbar");
            advance(scene);
            compare_image(scene, expected);
            scene.finish_script_wait();
            advance(scene);
            check_action(scene, 620, 690, "prev1");
            require(scene.variable(97, uint16_t(id)) == int(catalogue_image),
                "original viewer changed CG progress");
            ++count;
        }
    }
    require(count > 0, "no White Season CG references tested");
    std::cout << "White Season original CG previews checked " << count << '\n';
    original_gallery_navigation(data, temporary, names);
    dc4::configure_resources("", "");
}
}

int main(int argc, char** argv) {
    try {
        TemporaryDirectory temporary;
        synthetic_gallery(temporary.path);
        if (argc > 1) original_white_season(argv[1], temporary.path);
        std::cout << "D.C. 1 gallery regressions passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
