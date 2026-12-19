#include "arisa32/scene.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
namespace {
int failures = 0;
#define CHECK(value) do { if (!(value)) { std::cerr << __LINE__ << ": " #value "\n"; ++failures; } } while (0)

void word(std::vector<uint8_t>& bytes, uint16_t value) {
    bytes.push_back(uint8_t(value)); bytes.push_back(uint8_t(value >> 8));
}
void dword(std::vector<uint8_t>& bytes, uint32_t value) {
    word(bytes, uint16_t(value)); word(bytes, uint16_t(value >> 16));
}
void write_file(const fs::path& path, const std::vector<uint8_t>& bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    if (!file) throw std::runtime_error("cannot write credits fixture");
}
std::vector<uint8_t> page(int height, bool blue) {
    std::vector<uint8_t> bytes{'C','R','X','G',0,0,0,0};
    word(bytes, 1280); word(bytes, uint16_t(height));
    word(bytes, 1); word(bytes, 0); word(bytes, 0); word(bytes, 0);
    const size_t size = size_t(1280) * height * 3;
    for (size_t offset = 0; offset < size; offset += 8) {
        bytes.push_back(255);
        for (size_t i = offset; i < std::min(offset + 8, size); ++i)
            bytes.push_back(i % 3 == 1 ? 40 : (i % 3 == (blue ? 0 : 2) ? 220 : 20));
    }
    return bytes;
}
void write_archive(const fs::path& root, int height) {
    const auto red = page(height, false), blue = page(height, true);
    std::vector<uint8_t> bytes;
    dword(bytes, 2); dword(bytes, 20); dword(bytes, uint32_t(red.size()));
    dword(bytes, uint32_t(20 + red.size())); dword(bytes, uint32_t(blue.size()));
    bytes.insert(bytes.end(), red.begin(), red.end());
    bytes.insert(bytes.end(), blue.begin(), blue.end());
    write_file(root / "GRP/ED/ED.PCK", bytes);
}
void write_script(const fs::path& root) {
    std::vector<uint8_t> bytes{1,0,0,0,3,0,0,0,0,0,0xB6,0xAB,0,0x82};
    word(bytes, 3); word(bytes, 0); word(bytes, 4); word(bytes, 0);
    bytes.insert(bytes.end(), {0x1E,9,0,0x6B});
    for (unsigned char c : std::string("AFTER")) bytes.push_back(uint8_t(c - 0x20));
    bytes.insert(bytes.end(), {0,0});
    write_file(root / "MES/credits.mes", bytes);
}
uint8_t channel(const dc4scene::SceneRunner& scene, int y, int c) {
    return scene.frame()[(size_t(y) * 1280 + 640) * 4 + c];
}
void fixture(const fs::path& root, int height) {
    write_archive(root, height); write_script(root);
    dc4scene::SceneRunner scene(root.string());
    scene.set_animation_enabled(true);
    CHECK(scene.load_script((root / "MES/credits.mes").string()));
    CHECK(!scene.advance_to_next_text());
    CHECK(scene.credits_active() && scene.waiting_for_time());
    if (!scene.credits_active()) return;
    scene.draw(-1); CHECK(scene.last_error().empty());
    CHECK(channel(scene, 0, 0) == 220 && channel(scene, 719, 0) == 220);
    scene.update(1000); scene.draw(-1);
    CHECK(channel(scene, 359, 0) == 220 && channel(scene, 360, 2) == 220);
    scene.update(1000); scene.draw(-1);
    CHECK(channel(scene, 0, 2) == 220 && channel(scene, 719, 2) == 220);
    scene.update(4999); CHECK(scene.credits_active());
    scene.update(1667); scene.draw(-1);
    CHECK(channel(scene, 0, 2) > 100 && channel(scene, 0, 2) < 120);
    scene.update(1668);
    CHECK(!scene.credits_active() && !scene.waiting_for_time() && scene.script_ready());
    CHECK(scene.advance_to_next_text() && scene.current_line() == "AFTER");
    CHECK(scene.load_script((root / "MES/credits.mes").string()));
    CHECK(!scene.advance_to_next_text() && scene.credits_active());
    scene.finish_script_wait();
    CHECK(!scene.credits_active() && !scene.waiting_for_time());
    CHECK(scene.advance_to_next_text() && scene.current_line() == "AFTER");
}
void capture(const dc4scene::SceneRunner& scene, const std::string& name) {
    const char* directory = std::getenv("DC4PH_CREDITS_CAPTURE_DIR");
    if (!directory || !*directory) return;
    fs::create_directories(directory);
    std::ofstream file(fs::path(directory) / (name + ".ppm"), std::ios::binary);
    file << "P6\n1280 720\n255\n";
    for (size_t i = 0; i < scene.frame().size(); i += 4)
        file.write(reinterpret_cast<const char*>(scene.frame().data() + i), 3);
    CHECK(bool(file));
}
void installed_game(const fs::path& data) {
    dc4scene::SceneRunner scene(data.string());
    scene.set_animation_enabled(true);
    scene.set_use_system_menu(true);
    CHECK(scene.load_script((data / "MES/dc4_dc99990101a.mes").string(), "end"));
    scene.set_variable(9, 7, 0);
    for (int i = 0; i < 32 && !scene.credits_active() && !scene.scene_ended(); ++i) {
        scene.advance_to_next_text();
        CHECK(scene.last_error().empty());
        if (!scene.last_error().empty() || scene.credits_active()) break;
        scene.update(10000);
    }
    CHECK(scene.credits_active() && scene.waiting_for_time());
    if (!scene.credits_active()) return;
    CHECK(scene.variable(3, 0) == 125);
    scene.draw(-1); CHECK(scene.last_error().empty());
    const auto first = scene.frame(); capture(scene, "credits-start");
    scene.update(5000); scene.draw(-1);
    CHECK(scene.last_error().empty() && scene.frame() != first);
    capture(scene, "credits-5s");
    scene.update(115000); scene.draw(-1);
    CHECK(scene.credits_active() && scene.waiting_for_time());
    CHECK(scene.last_error().empty()); capture(scene, "credits-120s");
    scene.update(8000);
    CHECK(!scene.credits_active() && !scene.waiting_for_time() && scene.script_ready());
    for (int i = 0; i < 16 && !scene.scene_ended(); ++i) {
        scene.advance_to_next_text(); scene.update(10000);
    }
    CHECK(scene.scene_ended() && scene.last_error().empty());
    CHECK(scene.next_script() == "MAIN");
}
std::vector<uint8_t> solid_crx(int width, int height, uint8_t r, uint8_t g, uint8_t b) {
    std::vector<uint8_t> bytes{'C','R','X','G',0,0,0,0};
    word(bytes, uint16_t(width)); word(bytes, uint16_t(height));
    word(bytes, 1); word(bytes, 0); word(bytes, 0); word(bytes, 0);
    const size_t size = size_t(width) * height * 3;
    for (size_t offset = 0; offset < size; offset += 8) {
        bytes.push_back(255);
        for (size_t i = offset; i < std::min(offset + 8, size); ++i)
            bytes.push_back(i % 3 == 0 ? b : (i % 3 == 1 ? g : r));
    }
    return bytes;
}
void write_pck(const fs::path& path, const std::vector<std::vector<uint8_t>>& entries) {
    std::vector<uint8_t> bytes;
    dword(bytes, uint32_t(entries.size()));
    uint32_t offset = uint32_t(4 + entries.size() * 8);
    for (const auto& e : entries) { dword(bytes, offset); dword(bytes, uint32_t(e.size())); offset += uint32_t(e.size()); }
    for (const auto& e : entries) bytes.insert(bytes.end(), e.begin(), e.end());
    write_file(path, bytes);
}
void check_var99_250_and_dc3pp(const fs::path& root) {
    // Verify DC3PP 1C 210, 0 scrolls GED.PCK and var(99, 250) reads 1 when no BGM is playing.
    write_pck(root / "GRP/ED/GED.PCK", {solid_crx(64, 600, 220, 40, 20), solid_crx(64, 600, 20, 40, 220)});
    std::vector<uint8_t> script{1,0,0,0,3,0,0,0,0,0,0x72,0x98,0,0x1C,210,0,0x50};
    for (unsigned char c : std::string("DONE")) script.push_back(uint8_t(c - 0x20));
    script.insert(script.end(), {0,0});
    write_file(root / "MES/med.mes", script);
    dc4scene::SceneRunner scene(root.string());
    scene.set_animation_enabled(true);
    CHECK(scene.load_script((root / "MES/med.mes").string()));
    CHECK(!scene.advance_to_next_text());
    CHECK(scene.credits_active() && scene.waiting_for_time());
    CHECK(scene.variable(99, 250) == 1);
    scene.draw(-1);
    CHECK(scene.last_error().empty());
    scene.update(137000); scene.draw(-1);
    CHECK(scene.credits_active());
    scene.finish_script_wait();
    CHECK(!scene.credits_active());
    CHECK(scene.advance_to_next_text() && scene.current_line() == "DONE");
}
void check_classic_dc2fl_and_dcpc(const fs::path& root) {
    // Verify DC2FL 1C 11, 0 scrolls tall ed/ged.CRX and DCPC 1D 11, 0 scrolls STAFF/staff2_01..12.CRX.
    const auto fl = root / "dc2fl";
    write_file(fl / "GRP/ED/ged.CRX", solid_crx(800, 1200, 200, 50, 30));
    std::vector<uint8_t> fl_script{0,0,0,0,0x69,0x9C,0x1C,11,0,0x4C};
    for (unsigned char c : std::string("FL_DONE")) fl_script.push_back(uint8_t(c - 0x20));
    fl_script.insert(fl_script.end(), {0,0});
    write_file(fl / "MES/ed.mes", fl_script);
    dc4scene::SceneRunner fl_scene(fl.string());
    fl_scene.set_animation_enabled(true);
    CHECK(fl_scene.load_script((fl / "MES/ed.mes").string()));
    CHECK(!fl_scene.advance_to_next_text());
    CHECK(fl_scene.credits_active() && fl_scene.waiting_for_time());
    fl_scene.draw(-1);
    CHECK(fl_scene.last_error().empty());
    fl_scene.update(15000);
    CHECK(!fl_scene.credits_active() && fl_scene.script_ready());
    CHECK(fl_scene.advance_to_next_text() && fl_scene.current_line() == "FL_DONE");

    const auto dcpc = root / "dcpc";
    for (int i = 1; i <= 12; ++i) {
        char buf[32]; std::snprintf(buf, sizeof(buf), "GRP/STAFF/staff2_%02d.CRX", i);
        write_file(dcpc / buf, solid_crx(800, i == 12 ? 600 : 1200, 30, 180, 60));
    }
    std::vector<uint8_t> dc_script{0,0,0,0,0x63,0x21,0x1D,11,0,0x4C};
    for (unsigned char c : std::string("DC_DONE")) dc_script.push_back(uint8_t(c ^ 0xFF));
    dc_script.insert(dc_script.end(), {0,0});
    write_file(dcpc / "MES/STAFF.mes", dc_script);
    dc4scene::SceneRunner dc_scene(dcpc.string());
    dc_scene.set_animation_enabled(true);
    CHECK(dc_scene.load_script((dcpc / "MES/STAFF.mes").string()));
    CHECK(!dc_scene.advance_to_next_text());
    CHECK(dc_scene.credits_active() && dc_scene.waiting_for_time());
    dc_scene.draw(-1);
    CHECK(dc_scene.last_error().empty());
    dc_scene.update(133000);
    CHECK(!dc_scene.credits_active() && dc_scene.script_ready());
    CHECK(dc_scene.advance_to_next_text() && dc_scene.current_line() == "DC_DONE");
}
}
int main() {
    const auto root = fs::temp_directory_path() / ("arisa32-credits-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try {
        fixture(root / "720", 720);
        fixture(root / "721", 721);
        check_var99_250_and_dc3pp(root / "dc3pp");
        check_classic_dc2fl_and_dcpc(root / "classic");
        if (const char* data = std::getenv("DC4PH_DATA")) installed_game(data);
        fs::remove_all(root);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n'; ++failures;
    }
    std::cout << "Credits checks: " << (failures ? "FAILED" : "passed") << '\n';
    return failures ? 1 : 0;
}
